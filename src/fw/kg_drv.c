/* The audio driver: runs the replayer ticks when the voice engine asks for them (kg_vmix.h: its interrupt "compute
   the next tick", the CPU one tick ahead), as ft2-clone's audio callback does, and hands the voices to the engine
   instead of the float mixer. rv32: kg_audio_tick runs in the interrupt (kg_trap.c), SDL_LockAudioDevice masks it
   (nested), SDL_PauseAudioDevice = the engine's run bit. Host: kg_audio_poll steps the model sample by sample and
   runs the tick when its interrupt is up.
   KG_REF (host only): the original callback runs instead (float mixer = the reference sound, out to a WAV). */
#include <stdio.h>
#include "ft2_header.h"
#include "ft2_audio.h"
#include "ft2_replayer.h"
#include "ft2_structs.h"
#include "kg_plat.h"
#include "kg_vmix.h"

#define OUT_HZ 48000u

extern voice_t voice[MAX_CHANNELS * 2];   /* ft2_audio.c (not static, prep.py) */
void ft2_updateVoices(void);
void fillVisualsSyncBuffer(void);

#ifndef KG_RV32
volatile kg_vreg_t kg_vregs_host[KG_VOICES];
#endif

static inline void vctl(uint32_t ofs, uint32_t v)
{
#ifdef KG_RV32
    KG_VCTL(ofs) = v;
#elif defined(KG_VMODEL)
    kg_vmodel_write(ofs, v);
#else
    (void)ofs; (void)v;
#endif
}

static uint32_t pan_q16[257];             /* FT2 sqrt pan table, 65536 = 1.0 */
static uint32_t cur_l[KG_VOICES], cur_r[KG_VOICES];   /* gains at the tick boundary (= previous targets) */
static int inited;

static void vmix_init(void)
{
    for (int i = 0; i <= 256; i++)   /* bit-accurate to FT2, as ft2_audio.c calcPanningTable */
        pan_q16[i] = (uint32_t)(int32_t)round(65536.0 * sqrt(i * (1.0 / 256.0)));
    inited = 1;
}

/* the replacement of ft2-clone's updateVoices (renamed ft2_updateVoices): same channel status handling */
void kg_stop_voice(int32_t i)
{
    if (i < 0 || i >= KG_VOICES) return;
    cur_l[i] = cur_r[i] = 0;
    KG_VREGS[i].flags = 0;
    vctl(KG_VSTOP_OFS, (uint32_t)i);
}

void updateVoices(void)
{
    if (!inited) vmix_init();
    channel_t *ch = channel;
    for (int32_t i = 0; i < song.numChannels; i++, ch++)
    {
        const uint8_t status = ch->status;
        if (status == 0)
            continue;
#ifndef KG_REF
        ch->tmpStatus = status;
        ch->status = 0;
#endif
        if (ch->dontRenderThisChannel)
            continue;

        volatile kg_vreg_t *r = &KG_VREGS[i];
        uint32_t fl = 0;

        if (status & CS_UPDATE_VOL)
            voice[i].scopeVolume = (uint16_t)(int32_t)((ch->fFinalVol * 32768.0f) + 0.5f);

        if (status & (CS_UPDATE_VOL + CS_UPDATE_PAN))
        {
            const uint32_t vol = (uint32_t)(int32_t)(ch->fFinalVol * 65536.0f);
            const uint32_t tl = (uint32_t)(((uint64_t)vol * pan_q16[256 - ch->finalPan]) >> 16);
            const uint32_t tr = (uint32_t)(((uint64_t)vol * pan_q16[ch->finalPan]) >> 16);
            uint32_t l0 = cur_l[i], r0 = cur_r[i], len = 0;
            if (audio.volumeRampingFlag)
            {
                if (status & CS_TRIGGER_VOICE)
                {
                    if (l0 | r0)
                    {   /* the engine ramps the old sound out in 5 ms: its gain at the boundary = the last target */
                        const int32_t q = audio.quickVolRampSamples;
                        fl |= VF_FORK;
                        r->framp = (uint32_t)q;
                        r->fdgain_l = q ? (int32_t)(-((int64_t)l0 << 16) / q) : 0;
                        r->fdgain_r = q ? (int32_t)(-((int64_t)r0 << 16) / q) : 0;
                    }
                    l0 = r0 = 0;                  /* the new one fades in from 0 */
                }
                if ((status & CS_TRIGGER_VOICE) || tl != l0 || tr != r0)
                    len = (status & CS_USE_QUICK_VOLRAMP) ? audio.quickVolRampSamples : audio.samplesPerTickInt;
            }
            r->gain_l = tl; r->gain_r = tr;
            r->gain0_l = l0; r->gain0_r = r0;
            r->ramp = len;
            r->dgain_l = len ? (int32_t)(((int64_t)((int32_t)tl - (int32_t)l0) << 16) / (int32_t)len) : 0;
            r->dgain_r = len ? (int32_t)(((int64_t)((int32_t)tr - (int32_t)r0) << 16) / (int32_t)len) : 0;
            cur_l[i] = tl; cur_r[i] = tr;
            fl |= VF_GAIN;
        }

        if (status & CF_UPDATE_PERIOD)
        {
            const uint64_t d = (uint64_t)period2VoiceDelta(ch->finalPeriod);
            r->delta_hi = (uint32_t)(d >> 32);
            r->delta_lo = (uint32_t)d;
            fl |= VF_DELTA;
        }

        if (status & CS_TRIGGER_VOICE)
        {
            const sample_t *s = ch->smpPtr;
            int32_t loopType = GET_LOOPTYPE(s->flags), length = s->length;
            if (s->loopLength < 1) loopType = 0;
            if (s->dataPtr == NULL || length < 1)
                fl |= VF_STOP;
            else if ((s->flags & SAMPLE_16BIT) && ((uintptr_t)s->dataPtr & 1))
                fl |= VF_STOP;   /* the engine reads 16-bit samples as halfwords: never odd (prep SMP_DAT_OFFSET) */
            else
            {
                const int32_t end = loopType ? s->loopStart + s->loopLength : length;
                if (ch->smpStartPos >= end)
                    fl |= VF_STOP;   /* 9xx past the end */
                else
                {
                    r->base = (uintptr_t)s->dataPtr;
                    r->end = end;
                    r->loop_start = s->loopStart;
                    r->loop_len = s->loopLength;
                    r->pos = ch->smpStartPos;
                    fl |= VF_TRIGGER | ((s->flags & SAMPLE_16BIT) ? VF_16BIT : 0)
                        | (loopType == LOOP_FORWARD ? VF_LOOP_FWD : 0) | (loopType == LOOP_PINGPONG ? VF_LOOP_PP : 0);
                }
            }
            if (fl & VF_STOP) { cur_l[i] = cur_r[i] = 0; }
        }
        r->flags = fl;
    }
#ifdef KG_REF
    ft2_updateVoices();   /* the float voices of the reference mixer (it also clears the statuses) */
#endif
}

#ifdef KG_REF
/* host reference: the original audio callback (ticks + float mixer), 16-bit stereo into the WAV */
void kgsdl_audio_callback(Uint8 *stream, int len);
static FILE *wav;
static uint32_t wav_bytes;
static void wav_hdr(void)
{
    uint8_t h[44] = "RIFF\0\0\0\0WAVEfmt \x10\0\0\0\x01\0\x02\0\x80\xbb\0\0\0\xee\x02\0\x04\0\x10\0data";
    uint32_t a = 36 + wav_bytes, b = wav_bytes;
    memcpy(&h[4], &a, 4); memcpy(&h[40], &b, 4);
    fseek(wav, 0, SEEK_SET); fwrite(h, 1, 44, wav); fseek(wav, 0, SEEK_END);
}
void kg_ref_wav(const char *path) { wav = fopen(path, "wb"); wav_bytes = 0; if (wav) wav_hdr(); }
void kg_ref_wav_close(void) { if (wav) { wav_hdr(); fclose(wav); wav = 0; } }
#endif

/* one replayer tick, as audioCallback (the length of the tick: as its tickSampleCounter), then COMMIT */
void kg_audio_tick(void)
{
    replayerBusy = true;
    if (!musicPaused)
    {
        if (audio.volumeRampingFlag)
            resetRampVolumes();
        tickReplayer();
        updateVoices();
        if (audio.samplesPerTickInt != 0)
            fillVisualsSyncBuffer();
    }
    replayerBusy = false;
    uint32_t len = (uint32_t)audio.samplesPerTickInt;
    audio.tickSampleCounterFrac += audio.samplesPerTickFrac;
    if (audio.tickSampleCounterFrac >= BPM_FRAC_SCALE)
    {
        audio.tickSampleCounterFrac &= BPM_FRAC_MASK;
        len++;
    }
    if (len == 0) len = OUT_HZ / 50u;   /* no tempo yet: 20 ms (an interrupt per sample otherwise) */
    audio.tickSampleCounter = (int32_t)len;
    vctl(KG_VCOMMIT_OFS, len);
}

/* SDL_LockAudioDevice / Unlock (nested) and SDL_PauseAudioDevice */
static int lock_n, irq_on;
#ifdef KG_RV32
static void irq_update(void)
{   /* mie.MEIE: the external interrupt (the engine) */
    if (irq_on && lock_n == 0) __asm__ volatile ("csrs mie, %0" :: "r"(0x800u));
    else __asm__ volatile ("csrc mie, %0" :: "r"(0x800u));
}
void kg_audio_irq(void)   /* kg_trap.c: the external interrupt */
{
    if (KG_VCTL(KG_VSTAT_OFS) & 1u) kg_audio_tick();   /* the level may lag the COMMIT by a clock: no second tick */
}
#else
static void irq_update(void) {}
#endif
void kg_audio_lock(int on)
{
    if (on) lock_n++;
    else if (lock_n) lock_n--;
    irq_update();
}
void kg_audio_pause(int p)
{
#ifdef KG_RV32
    if (!irq_on)
    {   /* the first start: the engine's input of the VexRiscv interrupt mask (CSR 0xBC0), mstatus.MIE */
        irq_on = 1;
        __asm__ volatile ("csrw 0xBC0, %0" :: "r"(1u));
        __asm__ volatile ("csrsi mstatus, 8");
        irq_update();
    }
#else
    irq_on = 1;
#endif
    vctl(KG_VCTRL_OFS, p ? 0u : 1u);
}
uint32_t kg_audio_late(void)
{
#ifdef KG_RV32
    return KG_VCTL(KG_VLATE_OFS);
#elif defined(KG_VMODEL)
    return kg_vmodel_read(KG_VLATE_OFS);
#else
    return 0;
#endif
}

static uint64_t smp_done;

void kg_audio_poll(void)
{
    const uint64_t now = kg_time_us() * (OUT_HZ / 1000u) / 1000u;
    if (smp_done == 0 || now < smp_done) smp_done = now;   /* start, or the clock was reset */
#ifdef KG_REF
    static int16_t buf[2 * 1024];
    while (smp_done < now)
    {
        uint32_t n = (uint32_t)(now - smp_done);
        if (n > 1024) n = 1024;
        kgsdl_audio_callback((Uint8 *)buf, (int)(n * 4));
        if (wav) { fwrite(buf, 4, n, wav); wav_bytes += n * 4; }
        smp_done += n;
    }
#elif defined(KG_VMODEL)
    /* the host: the engine model by its sample clock; its interrupt runs the tick at once (no lateness) */
    for (; smp_done < now; smp_done++)
    {
        if (kg_vmodel_irq()) kg_audio_tick();
        kg_vmodel_strobe();
    }
#else
    smp_done = now;   /* rv32: the engine runs the ticks by its interrupt */
#endif
}
