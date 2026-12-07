/* Included in front of every ft2-clone file (-include): what glibc pulls in through other headers. */
#pragma once
#include <stdint.h>
#include <math.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#ifndef SA_RESETHAND
#define SA_RESETHAND 0
#endif
#include <unistd.h>
/* sleeping goes to the platform (modelled time in the ISS) */
#define usleep kg_usleep
int kg_usleep(useconds_t us);
/* karabas hooks patched into ft2-clone (src/tools/prep.py), see kg_plat.h */
#include <stddef.h>
void kg_frame_hook(void);
extern int kg_wfail_pending;             /* syscalls.c: a file write failed, no message yet */
void kg_busy_hide(void);                /* kg_busy.c: the progress window off (an okBox on top) */
const char *kg_fs_why(void);            /* kg_fs.c: why the SD2 card is not mounted, 0 if it is */
uint32_t *kg_fb_alloc(size_t bytes);
void kg_pat_begin(void);                /* kg_pat.c: writePattern into a shadow, then one copy */
void kg_pat_end(void);
void kg_pat_raise(int y0);              /* the paged area starts lower (leaving the extended pattern editor) */
void kg_stop_voice(int32_t i);   /* kg_drv.c: stop channel i and its fade-out voice at once */
