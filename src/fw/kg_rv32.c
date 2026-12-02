/* The rv32 platform: the board (src/rtl/ft2_soc.v) and the ISS have the same MMIO (mmio.h). */
#include <stdio.h>
#include <unistd.h>
#include "kg_plat.h"
#include "mmio.h"
#include "ft2_video.h"

char *kg_argv[] = { "ft2", 0 };

uint64_t kg_time_us(void)
{   /* LO latches HI: no interrupt between (its tick reads the time too) */
    uint32_t m;
    __asm__ volatile ("csrrci %0, mstatus, 8" : "=r"(m));
    const uint32_t lo = MMIO_US_LO, hi = MMIO_US_HI;
    if (m & 8) __asm__ volatile ("csrsi mstatus, 8");
    return ((uint64_t)hi << 32) | lo;
}
/* IDLE and FRAME_WAIT stall the bus: the SoC acks them early when the voice engine raises its interrupt (it is
   taken after the store), so both are loops */
void kg_idle_us(uint32_t us)
{
    const uint64_t end = kg_time_us() + us;
    for (;;) { const uint64_t t = kg_time_us(); if (t >= end) break; MMIO_IDLE = (uint32_t)(end - t); }
}
int kg_usleep(useconds_t us) { kg_idle_us(us); return 0; }

void kg_vsync(void)   /* to the end of the next picture */
{
    const uint32_t f = MMIO_FRAMES;
    do MMIO_FRAME = 1; while (MMIO_FRAMES == f);
}
uint32_t *kg_fb_alloc(size_t bytes) { (void)bytes; return (uint32_t *)FB_ADDR; }
/* the palette of the video (and of the frame window reads): the entries ft2-clone changed since the last frame;
   0xFD the truecolor logo of About, 0xFE its stars, 0xFF the background key (black) */
void kg_present(const uint32_t *fb)
{
    static uint32_t shadow[256];
    static int inited;
    (void)fb;
    if (!inited)
    {
        inited = 1;
        MMIO_PAL(0xFD) = shadow[0xFD] = 0xC0C0C0;
        MMIO_PAL(0xFE) = shadow[0xFE] = 0xFFFFFF;
        MMIO_PAL(0xFF) = shadow[0xFF] = 0x000000;
        for (int i = 0; i < PAL_NUM; i++) MMIO_PAL(i) = shadow[i] = video.palette[i] & 0xFFFFFF;
    }
    for (int i = 0; i < PAL_NUM; i++)
        if ((video.palette[i] & 0xFFFFFF) != shadow[i]) MMIO_PAL(i) = shadow[i] = video.palette[i] & 0xFFFFFF;

    kg_cursor_update();
}
/* the hardware cursor: its image when it changes, its top left = the mouse position - the hot spot */
void kg_cursor_update(void)
{
    static uint32_t last_gen = 0xFFFFFFFFu;
    int hx = 0, hy = 0, mx, my;
    uint32_t gen;
    const uint32_t *bits = kgsdl_cursor(&hx, &hy, &gen);
    if (bits && gen != last_gen) { for (int i = 0; i < 64; i++) MMIO_CUR(i) = bits[i]; last_gen = gen; }
    SDL_GetMouseState(&mx, &my);
    MMIO_CURSOR = (bits ? 0x80000000u : 0) | ((uint32_t)((my - hy) & 0x7FF) << 16) | ((uint32_t)(mx - hx) & 0x7FF);
}
void kg_shot(const char *name) { MMIO_SHOT = (uint32_t)(uintptr_t)name; }
void kg_mark(uint32_t id) { MMIO_MARK = id; }
void kg_exit(int code) { fflush(stdout); MMIO_EXIT = (uint32_t)code; for (;;) ; }

int ft2_main(int argc, char *argv[]);
int main(int argc, char *argv[]) { return ft2_main(argc, argv); }

/* the USB MIDI keyboard (ft2_soc MIDI_IN: the FIFO of kg_mcu2 PORT 2; the ISS: none) */
int kg_midi_in(void)
{
    const uint32_t v = MMIO_MIDI_IN;
    return v == 0xffffffffu ? -1 : (int)(v & 0xffu);
}
