/* The host bench platform: virtual time (frames of 1/60 s, sleeps add their time), shots as PPM.
   usage: ft2 [scenario] [out.wav] [line bits of the voice model]   (the current directory holds the files of the scenario) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kg_plat.h"

static uint64_t now_us;
static uint32_t frames;
static const uint32_t *fb_last;
static const char *shot_dir = ".";
extern const char *kg_scen_path;
#ifdef KG_REF
void kg_ref_wav(const char *path);
void kg_ref_wav_close(void);
#else
void kg_vmodel_wav(const char *path);
void kg_vmodel_report(void);
void kg_vmodel_config(int lbits);
#endif

uint64_t kg_time_us(void) { return now_us; }
void kg_idle_us(uint32_t us) { now_us += us; }
int kg_usleep(useconds_t us) { now_us += us; return 0; }
void kg_vsync(void) { frames++; now_us = (uint64_t)frames * 1000000u / 60u; if (now_us < (uint64_t)frames * 1000000u / 60u) now_us = (uint64_t)frames * 1000000u / 60u; }
uint32_t *kg_fb_alloc(size_t bytes) { return calloc(1, bytes); }
void kg_present(const uint32_t *fb) { fb_last = fb; }
size_t kg_heap_used(void) { return 0; }
int kg_bench(void) { return 1; }
const char *kg_fs_why(void) { return 0; }
void kg_board_input(void) {}
int kg_midi_in(void) { return -1; }
void kg_mark(uint32_t id) { printf("mark %u at frame %u (%.3f s)\n", id, frames, now_us / 1e6); }

void kg_shot(const char *name)
{
    if (!fb_last) return;
    char p[4200];
    snprintf(p, sizeof p, "%s/%s.ppm", shot_dir, name);
    FILE *f = fopen(p, "wb");
    if (!f) return;
    fprintf(f, "P6\n632 400\n255\n");
    for (int i = 0; i < 632 * 400; i++) { uint32_t c = fb_last[i]; fputc((c >> 16) & 255, f); fputc((c >> 8) & 255, f); fputc(c & 255, f); }
    fclose(f);
    printf("shot %s\n", p);
}

void kg_exit(int code)
{
#ifdef KG_REF
    kg_ref_wav_close();
#else
    kg_vmodel_report();
#endif
    printf("exit %d at frame %u\n", code, frames);
    exit(code);
}

int ft2_main(int argc, char *argv[]);
int main(int argc, char *argv[])
{
    static char abs_scen[4096];   /* PATH_MAX */
    if (argc > 1) kg_scen_path = realpath(argv[1], abs_scen) ? abs_scen : argv[1];
    /* the bench never sees the user's ft2-clone config: HOME = the scenario's directory */
    static char dir[4096];
    snprintf(dir, sizeof dir, "%s", kg_scen_path);
    char *sl = strrchr(dir, '/');
    if (sl) *sl = 0; else strcpy(dir, ".");
    setenv("HOME", dir, 1);
    setenv("XDG_CONFIG_HOME", dir, 1);
    shot_dir = dir;
#ifdef KG_REF
    if (argc > 2) kg_ref_wav(argv[2]);
#else
    if (argc > 2) kg_vmodel_wav(argv[2]);
    if (argc > 3) kg_vmodel_config(atoi(argv[3]));
#endif
    char *args[] = { "ft2", 0 };
    return ft2_main(1, args);
}

/* the host writes its files through the C library: no failed SD write to report (syscalls.c on the board) */
int kg_wfail_pending;
void kg_wfail_poll(void) { }
void kg_busy_hide(void) { }   /* the host: no progress window */
