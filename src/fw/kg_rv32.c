/* The rv32 bench platform in the ISS: modelled time, idle accounting, the frame buffer in SRAM. */
#include <stdio.h>
#include <unistd.h>
#include "kg_plat.h"
#include "mmio.h"

char *kg_argv[] = { "ft2", 0 };

uint64_t kg_time_us(void) { uint32_t lo = MMIO_US_LO; return ((uint64_t)MMIO_US_HI << 32) | lo; }
void kg_idle_us(uint32_t us) { MMIO_IDLE = us; }
int kg_usleep(useconds_t us) { MMIO_IDLE = us; return 0; }

static uint64_t next_frame;
void kg_vsync(void)
{
    MMIO_FRAME = 1;
    const uint64_t t = kg_time_us(), per = 16667;
    if (next_frame == 0) next_frame = t;
    next_frame += per;
    if (next_frame <= t) next_frame = t + per - (t - next_frame) % per;   /* late: the next boundary */
    MMIO_IDLE = (uint32_t)(next_frame - t);
}
uint32_t *kg_fb_alloc(size_t bytes) { (void)bytes; return (uint32_t *)FB_ADDR; }
void kg_present(const uint32_t *fb) { (void)fb; }
void kg_shot(const char *name) { MMIO_SHOT = (uint32_t)(uintptr_t)name; }
void kg_mark(uint32_t id) { MMIO_MARK = id; }
void kg_exit(int code) { fflush(stdout); MMIO_EXIT = (uint32_t)code; for (;;) ; }

int ft2_main(int argc, char *argv[]);
int main(int argc, char *argv[]) { return ft2_main(argc, argv); }
