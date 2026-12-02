/* Ф0 bench MMIO (../sim/iss.cpp). SRAM 4 MB at 0x00000000, SDRAM 32 MB at 0x10000000, MMIO at 0x80000000 (uncached). */
#pragma once
#include <stdint.h>
#define MMIO_REG(o) (*(volatile uint32_t *)(0x80000000u + (o)))
#define MMIO_UART     MMIO_REG(0x00) /* W: console byte */
#define MMIO_MARK     MMIO_REG(0x04) /* W: mark id: the sim prints its counters since the last mark */
#define MMIO_EXIT     MMIO_REG(0x08) /* W: stop with this code */
#define MMIO_CYCLES   MMIO_REG(0x0c) /* R: modelled busy cycles, low 32 bits */
#define MMIO_US_LO    MMIO_REG(0x40) /* R: microseconds (time incl. idle), low; latches the high word */
#define MMIO_US_HI    MMIO_REG(0x44) /* R: the high word latched by the last MMIO_US_LO read */
#define MMIO_IDLE     MMIO_REG(0x48) /* W: the CPU idles this many microseconds */
#define MMIO_SHOT     MMIO_REG(0x4c) /* W: address of a name: the frame buffer -> name.ppm */
#define MMIO_FRAME    MMIO_REG(0x50) /* W: a frame ends (frame statistics) */
#define FB_ADDR       0x00010000u    /* the frame buffer of ft2-clone (632 x 400 x 4 bytes) in SRAM (not 0: NULL) */
#define FTAB_ADDR     0x11f00000u    /* the file table of the sim: 64 x { char name[56]; uint32 addr, size } */
