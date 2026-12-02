/* The voice engine (RTL, Ф3) as the CPU sees it: a block of registers per voice, written during a replayer
   tick and taken by the engine at the next tick boundary (the boundary is counted by the engine itself in
   output samples, so the sound does not depend on when the CPU runs).

   Ф0 draft (docs/PLAN.md "Микшер"): 64 voices = 32 channels + 32 fade-out voices (ft2-clone: a voice that is
   re-triggered while it sounds is copied into slot ch + 32 and ramped to 0 in 5 ms; the engine makes the copy
   itself, at the boundary, from its own running state: VF_FORK). */
#pragma once
#include <stdint.h>

#define KG_VOICES   32           /* channels; the engine has 2 x this */

/* flags: what the boundary applies */
#define VF_TRIGGER  0x0001u      /* start: base, end, loop, pos, format; position fraction 0 */
#define VF_16BIT    0x0002u      /* sample format (with VF_TRIGGER) */
#define VF_LOOP_FWD 0x0004u
#define VF_LOOP_PP  0x0008u
#define VF_DELTA    0x0010u      /* new step */
#define VF_GAIN     0x0020u      /* new gains: the ramp from gain0 by dgain a sample for ramp samples, then the target */
#define VF_STOP     0x0040u      /* the voice goes off */
#define VF_FORK     0x0080u      /* before the trigger: copy the running voice to slot + 32, ramp it to 0 by fdgain */

typedef struct {
    uint32_t flags;
#if defined(KG_RV32) || defined(KG_VMODEL_ISS)
    uint32_t base;               /* address of sample point 0 (bytes): the layout of the board (18 words) */
#else
    uintptr_t base;              /* the host model: a pointer */
#endif
    int32_t  end;                /* loop end, or the length without a loop (samples) */
    int32_t  loop_start, loop_len;
    int32_t  pos;                /* start position (samples) */
    uint32_t delta_hi, delta_lo; /* step 32.32 (ft2-clone MIXER_FRAC_BITS = 32) */
    uint32_t gain_l, gain_r;     /* target gains, 1.0 = 65536 (volume x FT2 sqrt pan table, both 16-bit) */
    uint32_t gain0_l, gain0_r;   /* the start of the ramp (the previous target, 0 on a trigger) */
    int32_t  dgain_l, dgain_r;   /* change per sample, 16.16 of the gain unit */
    uint32_t ramp;               /* samples of the ramp (0 = jump to the target) */
    int32_t  fdgain_l, fdgain_r; /* VF_FORK: the change per sample of the fade-out copy (16.16, its gain goes to 0) */
    uint32_t framp;              /* VF_FORK: its samples (ft2-clone quickVolRampSamples) */
} kg_vreg_t;

/* The control registers (Ф3, docs/PLAN.md "Ф3 — ход работ"): offsets in the window, after the voice blocks.
   The tick: the engine counts the samples of a tick itself. COMMIT (W: the samples of the tick whose registers
   were just written) marks the blocks pending; at the next boundary the engine applies them (the voices of the
   channels first go to their targets, as ft2-clone resetRampVolumes), starts a tick of that many samples and
   raises the interrupt "compute the next tick" (the level = running and nothing pending; COMMIT drops it). The
   CPU is one tick ahead. No commit at a boundary: the voices play on, LATE counts the samples, the boundary
   moves to the commit (the next sample). The blocks are written only while the interrupt is up (in its handler).
   STOP (W: the channel): immediate stop of the voice and of its fade-out copy (ft2-clone stopVoice: stop, song
   load, sample free / edit; the sample memory may be freed right after the write); the CPU clears the flags of
   that block itself. CTRL bit 0: run (0: no samples, no ticks, the output 0: SDL pause). */
#define KG_VSTOP_OFS   0xF00u
#define KG_VCOMMIT_OFS 0xF04u
#define KG_VCTRL_OFS   0xF08u
#define KG_VLATE_OFS   0xF0Cu    /* R: samples played at a boundary without a commit (after the first tick of a run) */
#define KG_VSMP_OFS    0xF10u    /* R: samples made since the start */
#define KG_VSTAT_OFS   0xF14u    /* R: bit 0 the interrupt, bit 1 a commit pending, bit 2 run */

/* the registers */
#ifdef KG_RV32
#define KG_VREGS ((volatile kg_vreg_t *)0x80001000u)
#define KG_VCTL(o) (*(volatile uint32_t *)(0x80001000u + (o)))
#else
extern volatile kg_vreg_t kg_vregs_host[KG_VOICES];
#define KG_VREGS kg_vregs_host
#endif

/* the model of the engine (kg_vmodel.c): host, ISS (KG_VMODEL_ISS: the board layout, the memory by
   kg_vmodel_mem) and the RTL bench run the same source */
void kg_vmodel_write(uint32_t ofs, uint32_t v);   /* a CPU write into the window (ISS, bench; host: controls) */
uint32_t kg_vmodel_read(uint32_t ofs);
void kg_vmodel_strobe(void);                      /* one sample clock */
void kg_vmodel_out(int16_t *l, int16_t *r);       /* the last sample made */
int kg_vmodel_irq(void);
uint32_t kg_vmodel_to_irq(void);                  /* sample clocks until the interrupt rises (0: up, ~0: never) */
void kg_vmodel_wav(const char *path);
void kg_vmodel_config(int line_bits);
void kg_vmodel_report(void);
