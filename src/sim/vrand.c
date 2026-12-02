/* Ф3: a random trace for the RTL bench (tb_voice), in the domain of kg_vmix.h: the protocol of the driver (the
   blocks written only while the interrupt is up, then COMMIT; sometimes late, past the boundary), every flag
   combination, loops of 1 and 2 points, ping-pong, steps up to 2^15 (the divider of the wrap), fades with framp 0,
   immediate STOPs (also while a commit is pending), pauses, 8- and 16-bit samples, taps before the start.
   The model runs alongside to know when its interrupt is up. Writes trace.bin + sdram.bin (random sample memory).
   usage: vrand trace.bin sdram.bin [seed] [samples] */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#define KG_VMODEL_ISS
#include "../fw/kg_vmix.h"

#define SD (32u << 20)
#define AREA 0x10100000u           /* the samples: 1 MB of random bytes */
#define AREA_LEN (1u << 20)
static uint8_t *sdram;
static const uint8_t zero8[2];
const uint8_t *kg_vmodel_mem(uint32_t a) { a -= 0x10000000u; return a < SD ? &sdram[a] : zero8; }

static uint32_t rng;
static uint32_t rnd(uint32_t n) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return n ? rng % n : 0; }
static FILE *tr;
static uint32_t clk;
static void wr(uint32_t ofs, uint32_t v)
{
    uint32_t w[3] = { clk, ofs, v };
    fwrite(w, 4, 3, tr);
    kg_vmodel_write(ofs, v);
}
#define BLK(i, f) ((uint32_t)(i) * 128u + (uint32_t)offsetof(kg_vreg_t, f))

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "usage: %s trace.bin sdram.bin [seed] [samples]\n", argv[0]); return 2; }
    rng = argc > 3 ? (uint32_t)atoi(argv[3]) * 2654435761u + 1 : 1;
    const uint32_t total = argc > 4 ? (uint32_t)atoi(argv[4]) : 200000;
    sdram = calloc(SD, 1);
    for (uint32_t i = 0; i < AREA_LEN + 4096; i++) sdram[AREA - 0x10000000u - 2048 + i] = (uint8_t)rnd(256);
    tr = fopen(argv[1], "wb");
    kg_vmodel_config(5);

    uint32_t cur_l[KG_VOICES] = { 0 }, cur_r[KG_VOICES] = { 0 }, ticklen = 300;
    int wait = 0, paused = 0;
    wr(KG_VCTRL_OFS, 1);
    for (clk = 0; clk < total; )
    {
        /* the CPU: a tick when the interrupt is up (after a random delay, sometimes past the boundary) */
        if (kg_vmodel_irq() && wait-- <= 0)
        {
            ticklen = rnd(8) == 0 ? 1 + rnd(40) : 60 + rnd(900);
            const uint32_t density = rnd(4);   /* 0: few channels, 3: all */
            for (int i = 0; i < KG_VOICES; i++)
            {
                if (rnd(4) > density) continue;
                uint32_t fl = 0;
                const int trig = rnd(3) == 0, stop = rnd(16) == 0;
                if (trig)
                {
                    const int is16 = rnd(2), lt = rnd(3);
                    uint32_t len = 2 + rnd(rnd(4) == 0 ? 60000 : 3000);
                    uint32_t ls = 0, ll = 0, end = len;
                    if (lt) { ll = rnd(4) == 0 ? 1 + rnd(3) : 1 + rnd(len); ls = rnd(len); end = ls + ll; }
                    uint32_t base = AREA + rnd(AREA_LEN - (end + 4) * 2);
                    if (is16) base &= ~1u;
                    wr(BLK(i, base), base); wr(BLK(i, end), end); wr(BLK(i, loop_start), ls); wr(BLK(i, loop_len), ll);
                    wr(BLK(i, pos), rnd(end));
                    fl |= VF_TRIGGER | (is16 ? VF_16BIT : 0) | (lt == 1 ? VF_LOOP_FWD : lt == 2 ? VF_LOOP_PP : 0);
                    if ((cur_l[i] | cur_r[i]) && rnd(4))
                    {   /* the fork: the gain at the boundary = the last target */
                        const uint32_t q = rnd(5) == 0 ? 0 : 1 + rnd(240);
                        fl |= VF_FORK;
                        wr(BLK(i, framp), q);
                        wr(BLK(i, fdgain_l), q ? (uint32_t)(int32_t)(-((int64_t)cur_l[i] << 16) / q) : 0);
                        wr(BLK(i, fdgain_r), q ? (uint32_t)(int32_t)(-((int64_t)cur_r[i] << 16) / q) : 0);
                    }
                }
                if (trig || rnd(3) == 0)
                {
                    const uint32_t dhi = rnd(16) == 0 ? rnd(32768) : rnd(8) == 0 ? rnd(40) : rnd(3);
                    wr(BLK(i, delta_hi), dhi); wr(BLK(i, delta_lo), rnd(0xFFFFFFFFu));
                    fl |= VF_DELTA;
                }
                if (trig || rnd(2))
                {
                    const uint32_t tl = rnd(65537), tr_ = rnd(65537);
                    const uint32_t l0 = trig ? 0 : cur_l[i], r0 = trig ? 0 : cur_r[i];
                    const uint32_t len = rnd(3) == 0 ? 0 : 1 + rnd(ticklen);
                    wr(BLK(i, gain_l), tl); wr(BLK(i, gain_r), tr_); wr(BLK(i, gain0_l), l0); wr(BLK(i, gain0_r), r0);
                    wr(BLK(i, ramp), len);
                    wr(BLK(i, dgain_l), len ? (uint32_t)(int32_t)(((int64_t)((int32_t)tl - (int32_t)l0) << 16) / (int32_t)len) : 0);
                    wr(BLK(i, dgain_r), len ? (uint32_t)(int32_t)(((int64_t)((int32_t)tr_ - (int32_t)r0) << 16) / (int32_t)len) : 0);
                    cur_l[i] = tl; cur_r[i] = tr_;
                    fl |= VF_GAIN;
                }
                if (stop) { fl |= VF_STOP; cur_l[i] = cur_r[i] = 0; }
                if (fl) wr(BLK(i, flags), fl);
            }
            wr(KG_VCOMMIT_OFS, ticklen);
            wait = rnd(10) == 0 ? (int)rnd(2 * ticklen + 2) : (int)rnd(4);
        }
        /* the main loop: immediate stops (the flags of the block cleared, as kg_stop_voice), pauses */
        if (rnd(3000) == 0)
        {
            const uint32_t i = rnd(KG_VOICES);
            cur_l[i] = cur_r[i] = 0;
            wr(BLK(i, flags), 0); wr(KG_VSTOP_OFS, i);
        }
        if (!paused && rnd(40000) == 0) { wr(KG_VCTRL_OFS, 0); paused = 1 + rnd(300); }
        else if (paused && --paused == 0) wr(KG_VCTRL_OFS, 1);
        kg_vmodel_strobe();
        clk++;
    }
    uint32_t w[3] = { clk, 0xffffffffu, 0 };
    fwrite(w, 4, 3, tr);
    fclose(tr);
    FILE *m = fopen(argv[2], "wb");
    fwrite(sdram, 1, SD, m);
    fclose(m);
    kg_vmodel_report();
    return 0;
}
