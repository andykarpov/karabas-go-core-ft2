/* Host model of the voice engine (Ф0): takes the registers of kg_vmix.h as the RTL will, mixes 64 voices at 48 kHz
   (linear interpolation, ft2-clone loop semantics incl. ping-pong, gain ramps, fork to the fade-out slot) and
   counts the SDRAM reads a per-voice line buffer would make.
   Output: a 16-bit stereo WAV (compare with the reference of the float mixer, linear interpolation) and the read
   statistics (kg_vmodel_report). Ф3: the arithmetic is the one of the RTL (docs/PLAN.md "Ф3 — ход работ"), bit
   for bit: no division, no multiplication of a step by a length (the CPU gives the starts and the steps), the loop
   wrap by subtraction; the RTL bench compares its PCM with this model byte by byte. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "kg_vmix.h"

#define NV (2 * KG_VOICES)
typedef struct {
    int on, is16, loop, back;        /* loop: 0 none, 1 forward, 2 ping-pong */
    uintptr_t base;
    int32_t end, ls, ll, pos;
    uint32_t frac;
    uint64_t delta;
    int64_t gl, gr, dgl, dgr;         /* gains 16.16 of the unit 65536 */
    uint32_t tl, tr, ramp;
    uint32_t line_tag;                /* the line buffer: address >> LINE_BITS of the line it holds (+1, 0 = empty) */
} mvoice_t;

static mvoice_t mv[NV];
static int line_bits = 4;             /* 16-byte bursts: 8 16-bit words */
static uint64_t n_stops, n_trig16, n_trigpp, n_trig, n_out, n_fetch, n_voice_smp, win_fetch, win_max, win_n, active_max;
static FILE *wav;
static uint32_t wav_bytes;

void kg_vmodel_config(int lbits) { line_bits = lbits; }

static void wav_hdr(void)
{
    uint8_t h[44] = "RIFF\0\0\0\0WAVEfmt \x10\0\0\0\x01\0\x02\0\x80\xbb\0\0\0\xee\x02\0\x04\0\x10\0data";
    uint32_t a = 36 + wav_bytes, b = wav_bytes;
    memcpy(&h[4], &a, 4); memcpy(&h[40], &b, 4);
    fseek(wav, 0, SEEK_SET); fwrite(h, 1, 44, wav); fseek(wav, 0, SEEK_END);
}
void kg_vmodel_wav(const char *path) { wav = fopen(path, "wb"); wav_bytes = 0; if (wav) wav_hdr(); }

/* the boundary: apply the registers written for this tick */
void kg_vmodel_apply(void)
{
    /* ft2-clone resetRampVolumes: the voices of the channels are at their targets at the start of a tick (a ramp
       ends there at the latest); the fade-out voices go on */
    for (int i = 0; i < KG_VOICES; i++)
    {
        mvoice_t *v = &mv[i];
        v->gl = (int64_t)v->tl << 16; v->gr = (int64_t)v->tr << 16; v->dgl = v->dgr = 0; v->ramp = 0;
    }
    for (int i = 0; i < KG_VOICES; i++)
    {
        volatile kg_vreg_t *r = &KG_VREGS[i];
        uint32_t f = r->flags;
        if (!f) continue;
        mvoice_t *v = &mv[i];
        if ((f & VF_FORK) && v->on)
        {   /* the old sound goes on in slot i + 32, ramped to 0 in 5 ms */
            mvoice_t *o = &mv[KG_VOICES + i];
            *o = *v;
            o->tl = o->tr = 0; o->ramp = r->framp;
            o->dgl = r->fdgain_l; o->dgr = r->fdgain_r;
            if (!o->ramp) o->on = 0;
        }
        if (f & VF_STOP) v->on = 0;
        if (f & VF_TRIGGER)
        {
            n_trig++; n_trig16 += !!(f & VF_16BIT); n_trigpp += !!(f & VF_LOOP_PP);
            v->on = 1; v->is16 = !!(f & VF_16BIT); v->loop = (f & VF_LOOP_FWD) ? 1 : (f & VF_LOOP_PP) ? 2 : 0;
            v->back = 0; v->base = r->base; v->end = r->end; v->ls = r->loop_start; v->ll = r->loop_len;
            v->pos = r->pos; v->frac = 0; v->line_tag = 0;
        }
        if (f & VF_DELTA) v->delta = ((uint64_t)r->delta_hi << 32) | r->delta_lo;
        if (f & VF_GAIN)
        {
            v->tl = r->gain_l; v->tr = r->gain_r; v->ramp = r->ramp;
            if (v->ramp) { v->dgl = r->dgain_l; v->dgr = r->dgain_r;
                           v->gl = (int64_t)r->gain0_l << 16; v->gr = (int64_t)r->gain0_r << 16; }
            else { v->gl = (int64_t)r->gain_l << 16; v->gr = (int64_t)r->gain_r << 16; v->dgl = v->dgr = 0; }
        }
        r->flags = 0;
    }
}

void kg_vmodel_stop(int32_t i)
{
    mv[i].on = mv[KG_VOICES + i].on = 0;
    n_stops++;
}

static inline int32_t tap(const mvoice_t *v, int32_t idx)
{
    if (v->is16) return ((const int16_t *)(uintptr_t)v->base)[idx];
    return ((const int8_t *)(uintptr_t)v->base)[idx] * 256;
}

static inline void fetch(mvoice_t *v, int32_t idx)
{   /* the bytes of tap idx and idx+1 must be in the line buffer */
    uint32_t sz = v->is16 ? 2 : 1;
    uint32_t a0 = (uint32_t)v->base + (uint32_t)idx * sz, a1 = a0 + 2 * sz - 1;
    uint32_t t0 = (a0 >> line_bits) + 1, t1 = (a1 >> line_bits) + 1;
    if (v->line_tag != t0 && v->line_tag != t1) { n_fetch++; win_fetch++; }
    if (t0 != t1) { n_fetch++; win_fetch++; }   /* a pair across two lines: the second line too */
    v->line_tag = t1;
}

static void advance(mvoice_t *v)
{   /* one output sample, ft2-clone updateSamplingPosition semantics */
    uint64_t f = (uint64_t)v->frac + (uint32_t)v->delta;
    uint32_t p = (uint32_t)v->pos + (uint32_t)(v->delta >> 32) + (uint32_t)(f >> 32);
    v->frac = (uint32_t)f;
    if (p < (uint32_t)v->end) { v->pos = (int32_t)p; return; }
    if (v->loop == 0) { v->on = 0; return; }
    if (v->ll < 2) p = (uint32_t)v->ls;
    else do {   /* = ls + (p - end) % ll; ping-pong: the direction flips at each wrap (the RTL loops the same way) */
        p -= (uint32_t)v->ll;
        if (v->loop == 2) v->back ^= 1;
    } while (p >= (uint32_t)v->end);
    v->pos = (int32_t)p;
}

void kg_vmodel_render(uint32_t n)
{
    static int16_t out[2 * 1024];
    while (n)
    {
        uint32_t k = n > 1024 ? 1024 : n;
        for (uint32_t s = 0; s < k; s++)
        {
            int64_t L = 0, R = 0;
            uint32_t act = 0;
            for (int i = 0; i < NV; i++)
            {
                mvoice_t *v = &mv[i];
                if (!v->on) continue;
                act++;
                /* ping-pong backwards: ft2-clone reads the mirrored base (loopStart + loopEnd - pos) */
                int32_t i0 = v->back ? v->ls + v->end - v->pos : v->pos;
                int32_t i1 = v->back ? i0 - 1 : i0 + 1;
                fetch(v, v->back ? i1 : i0);
                const int32_t s0 = tap(v, i0), s1 = tap(v, i1);
                const int32_t smp = s0 + (int32_t)(((int64_t)(s1 - s0) * (v->frac >> 16)) >> 16);
                L += ((int64_t)smp * (v->gl >> 16)) >> 16;
                R += ((int64_t)smp * (v->gr >> 16)) >> 16;
                n_voice_smp++;
                if (v->ramp) { v->gl += v->dgl; v->gr += v->dgr; if (--v->ramp == 0) { v->gl = (int64_t)v->tl << 16; v->gr = (int64_t)v->tr << 16; } }
                if (i >= KG_VOICES && v->ramp == 0) { v->on = 0; continue; }   /* a fade-out voice ends with its ramp */
                advance(v);
            }
            if (act > active_max) active_max = act;
            /* 1 ms windows: the worst read rate */
            if (++win_n == 48) { if (win_fetch > win_max) win_max = win_fetch; win_fetch = 0; win_n = 0; }
            L >>= 2; R >>= 2;   /* headroom for 32 voices (the level is compared by correlation) */
            out[2 * s] = (int16_t)(L > 32767 ? 32767 : L < -32768 ? -32768 : L);
            out[2 * s + 1] = (int16_t)(R > 32767 ? 32767 : R < -32768 ? -32768 : R);
            n_out++;
        }
        if (wav) { fwrite(out, 4, k, wav); wav_bytes += k * 4; }
        n -= k;
    }
}

void kg_vmodel_report(void)
{
    if (wav) { wav_hdr(); fclose(wav); wav = 0; }
    if (!n_out) return;
    printf("VMODEL %.2f s: line %d B, voice-samples/out %.2f, reads/out avg %.3f, worst 1 ms %.3f (%llu reads), active max %llu\n",
           n_out / 48000.0, 1 << line_bits, (double)n_voice_smp / n_out, (double)n_fetch / n_out, win_max / 48.0,
           (unsigned long long)win_max, (unsigned long long)active_max);
    printf("VMODEL triggers %llu: 16-bit %llu, ping-pong %llu; immediate stops %llu\n", (unsigned long long)n_trig,
           (unsigned long long)n_trig16, (unsigned long long)n_trigpp, (unsigned long long)n_stops);
}
