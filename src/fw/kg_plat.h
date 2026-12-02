/* The karabas platform under kgsdl: the host bench (kg_host.c), the rv32 bench in the ISS (kg_rv32.c),
   later the board. Everything ft2-clone needs from SDL goes through these. */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

uint64_t kg_time_us(void);            /* monotonic microseconds (ISS: modelled time) */
void kg_idle_us(uint32_t us);         /* sleep: time passes, the CPU is idle (ISS: not counted as busy) */
void kg_vsync(void);                  /* wait for the next 60 Hz frame */
uint32_t *kg_fb_alloc(size_t bytes);  /* the frame buffer of ft2-clone (632 x 400 ARGB, palette index in bits 31..24) */
void kg_present(const uint32_t *fb);  /* a frame is complete (host: kept for shots; board: nothing) */
void kg_shot(const char *name);       /* save the frame as PPM */
void kg_mark(uint32_t id);            /* measurement mark: the ISS prints its counters since the last mark */
void kg_exit(int code);
size_t kg_heap_used(void);            /* rv32: the sbrk break above the heap start; host: 0 */

/* kgsdl input (kgsdl.c): the scenario / the board push events and the mouse here */
typedef union SDL_Event SDL_Event;
void kgsdl_push(const SDL_Event *e);
void kgsdl_mouse(int x, int y, uint32_t buttons);
void kgsdl_mods(uint16_t mods);
const uint32_t *kgsdl_cursor(int *hx, int *hy, uint32_t *gen);   /* the hardware cursor (0 = hidden) */

/* the frame hook in the main loop of ft2-clone (patched in by src/tools/prep.py) */
void kg_frame_hook(void);
/* the bench (a scenario file) or the board (kg_board.c: the keyboard and the mouse of kg_mcu2) */
int kg_bench(void);
void kg_board_input(void);
void kg_board_mouse_move(void);       /* the board: only the position (a long file operation, kg_busy.c) */
void kg_cursor_update(void);          /* rv32: the hardware cursor to the mouse position (kg_present does it) */
/* the progress window of the long file operations (kg_busy.c, rv32: syscalls.c calls it) */
void kg_busy_open(int id, const char *path, int writing, uint32_t size);
void kg_busy_step(int id, uint32_t pos);
void kg_busy_close(int id);
void kg_busy_hide(void);
/* the audio driver (kg_drv.c): run the replayer ticks that are due by now */
void kg_audio_poll(void);
/* MIDI input (kg_midi.c): the next byte of the USB MIDI keyboard or -1 (rv32: MMIO_MIDI_IN; host: none);
   the bytes to ft2-clone's MIDI callback each frame; the bench scenario's bytes */
int kg_midi_in(void);
void kg_midi_poll(void);
void kg_midi_inject(uint8_t b);
