/* Ф2: the pattern editor without flicker. writePattern (ft2_pattern_draw.c) erases its whole area
   (drawPatternBorders) and draws the text over it; with one frame in the SRAM (~3 clocks a pixel) the beam
   catches the erased area. The board keeps two SRAM pages of the area (rows from y0 to the bottom; ft2_sram /
   ft2_video, MMIO PAGE_W / PAGE_V): writePattern draws into the hidden page, then the video shows it. No copy:
   writePattern paints every pixel of its area (KG_PAT_CHECK on the host checks it with a sentinel), and outside
   writePattern the CPU writes the shown page, so dialogs, sprites and the sample editor land where they are seen.
   The area: y0 = 173, or 68 in the extended pattern editor. A lower y0 is taken by the next begin / end pair
   (rows y0.. are all drawn by writePattern); a higher one at once, before ft2-clone draws the top screens there
   (kg_pat_raise, prep.py: exitPatternEditorExtended). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ft2_header.h"
#include "ft2_video.h"
#include "ft2_structs.h"

#define W SCREEN_W
#define H SCREEN_H
static int area_top(void) { return ui.extendedPatternEditor ? 68 : 173; }

#ifdef KG_RV32
#include "mmio.h"
static uint32_t vpage, row = H;                   /* the shown page and the first row of the area */
static uint32_t wr_row;

static void set_w(uint32_t page, uint32_t r) { MMIO_PAGE_W = page << 31 | (FB_ADDR + r * W * 4); }

void kg_pat_begin(void)
{
    wr_row = (uint32_t)area_top();
    set_w(vpage ^ 1, wr_row);                     /* writePattern -> the hidden page */
}

void kg_pat_end(void)
{
    vpage ^= 1;
    row = wr_row;
    MMIO_PAGE_V = vpage << 31 | row;              /* show it; the CPU writes it from now on (PAGE_W above) */
}

void kg_pat_raise(int y0)
{
    if ((uint32_t)y0 <= row) return;
    row = (uint32_t)y0;
    set_w(vpage, row);
    MMIO_PAGE_V = vpage << 31 | row;
}

#else   /* the host: one frame buffer; KG_PAT_CHECK: the pixels of the area writePattern leaves */
#ifdef KG_PAT_CHECK
static uint32_t *shadow, *real;
#endif

void kg_pat_begin(void)
{
#ifdef KG_PAT_CHECK
    if (!shadow) shadow = (uint32_t *)malloc((size_t)W * H * 4);
    real = video.frameBuffer;
    for (int i = area_top() * W; i < H * W; i++) shadow[i] = 0x00000001u;
    memcpy(shadow, real, (size_t)area_top() * W * 4);
    video.frameBuffer = shadow;
#endif
}

void kg_pat_end(void)
{
#ifdef KG_PAT_CHECK
    video.frameBuffer = real;
    const int y0 = area_top();
    int miss = 0, mx = -1, my = -1;
    for (int i = y0 * W; i < H * W; i++)
        if (shadow[i] == 0x00000001u) { if (!miss) { mx = i % W; my = i / W; } miss++; }
    if (miss) printf("kg_pat: %d pixels not drawn, first at %d,%d\n", miss, mx, my);
    memcpy(real + y0 * W, shadow + y0 * W, (size_t)(H - y0) * W * 4);
#endif
}

void kg_pat_raise(int y0) { (void)y0; }
#endif
