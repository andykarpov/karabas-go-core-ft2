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
    uintptr_t base;              /* address of sample point 0 (bytes); taps past the loop end are prepared by the CPU
                                    (32 bits on the board; pointer-wide only for the host model) */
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

/* immediate stop (not latched to the tick boundary): write the channel number; the engine silences the channel
   and its fade-out voice and drops the flags pending for it. ft2-clone stopVoice(): stop, song load, sample
   free / edit, audio reset; the sample memory may be freed right after the write. */
#define KG_VSTOP_OFS 0x800u

/* the registers: Ф0 = a memory array (the ISS counts the writes as uncached stores) */
#ifdef KG_RV32
#define KG_VREGS ((volatile kg_vreg_t *)0x80001000u)
#else
extern volatile kg_vreg_t kg_vregs_host[KG_VOICES];
#define KG_VREGS kg_vregs_host
#endif
