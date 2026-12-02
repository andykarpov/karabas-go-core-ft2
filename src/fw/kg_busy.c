/* Ф2: the progress window of the long file operations. ft2-clone loads and saves in a thread and keeps drawing
   frames (a busy mouse); the board runs it synchronously: no frame, the cursor stood still for the 10-20 s of a
   big module. syscalls.c calls kg_busy_open / step / close for a file of the SD card; once it has been open for
   SHOW_US the window is drawn where ft2-clone puts its own system requests (okBox) and redrawn every STEP_US:
   "Loading" / "Saving", the name, a bar (loading: the position in the file; saving, the size unknown: a block
   that moves), the bytes, the speed, the retries of the card if any. Each step also moves the cursor with the
   mouse (kg_board_mouse_move: the buttons wait for the next frame). The pixels under the window are saved first
   and put back at close; an okBox of ft2-clone (an error, a warning) on top of it hides it first (prep). */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "ft2_header.h"
#include "ft2_gui.h"
#include "ft2_video.h"
#include "ft2_palette.h"
#include "ft2_structs.h"
#include "kg_plat.h"
#include "kg_sd.h"

#define SHOW_US 300000u
#define STEP_US 50000u
#define BW 300
#define BH 80                 /* okBox: 67; + the line of the diagnostics (Ф2, the speed on the board) */

static struct {
    int id;                 /* the file followed (0: none) */
    int writing, shown;
    uint32_t size, pos, retries0, t0sd[4];
    uint64_t t0, last;
    uint16_t x, y;
    char name[40];
} b;
static uint32_t under[BW * BH];

static void save_under(void)
{
    b.x = (SCREEN_W - BW) / 2;
    b.y = ui.extendedPatternEditor ? 91 : 249;      /* as okBox (ft2_sysreqs.c) */
    for (int j = 0; j < BH; j++)
        memcpy(&under[j * BW], &video.frameBuffer[(b.y + j) * SCREEN_W + b.x], BW * 4);
}

static void put_under(void)
{
    for (int j = 0; j < BH; j++)
        memcpy(&video.frameBuffer[(b.y + j) * SCREEN_W + b.x], &under[j * BW], BW * 4);
}

static void text_c(uint16_t y, const char *s)     /* centred in the window */
{
    textOutShadow(b.x + (BW - textWidth(s)) / 2, y, PAL_FORGRND, PAL_BUTTON2, s);
}

static void mb(char *o, size_t n, uint32_t v)    /* bytes as KB below 1 MB, else MB with one decimal */
{
    if (v < 1024u * 1024u) snprintf(o, n, "%u KB", (unsigned)(v / 1024u));
    else snprintf(o, n, "%u.%u MB", (unsigned)(v / 1048576u), (unsigned)(v % 1048576u * 10u / 1048576u));
}

static void draw(uint64_t now)
{
    const uint16_t x = b.x, y = b.y, w = BW, h = BH;
    /* the frame of okBox (drawWindow in ft2_sysreqs.c) */
    fillRect(x + 1, y + 1, w - 2, h - 2, PAL_BUTTONS);
    vLine(x, y, h - 1, PAL_BUTTON1);         hLine(x + 1, y, w - 2, PAL_BUTTON1);
    vLine(x + w - 1, y, h, PAL_BUTTON2);     hLine(x, y + h - 1, w - 1, PAL_BUTTON2);
    vLine(x + 2, y + 2, h - 5, PAL_BUTTON2); hLine(x + 3, y + 2, w - 6, PAL_BUTTON2);
    vLine(x + w - 3, y + 2, h - 4, PAL_BUTTON1); hLine(x + 2, y + h - 3, w - 4, PAL_BUTTON1);
    hLine(x + 3, y + 16, w - 6, PAL_BUTTON2); hLine(x + 3, y + 17, w - 6, PAL_BUTTON1);

    text_c(y + 4, b.writing ? "Saving" : "Loading");
    text_c(y + 21, b.name);

    /* the bar: a sunken frame, the done part (loading) or a moving block (saving) */
    const uint16_t bx = x + 10, by = y + 34, bw = w - 20, bh = 9;
    hLine(bx, by, bw, PAL_BUTTON2); vLine(bx, by, bh, PAL_BUTTON2);
    hLine(bx, by + bh - 1, bw, PAL_BUTTON1); vLine(bx + bw - 1, by, bh, PAL_BUTTON1);
    fillRect(bx + 1, by + 1, bw - 2, bh - 2, PAL_BCKGRND);
    const uint16_t iw = bw - 2;
    if (!b.writing && b.size) {
        uint32_t f = (uint32_t)((uint64_t)(b.pos > b.size ? b.size : b.pos) * iw / b.size);
        if (f) fillRect(bx + 1, by + 1, (uint16_t)f, bh - 2, PAL_PATTEXT);
    } else {
        const uint16_t blk = 40, span = iw - blk;
        uint32_t t = (uint32_t)((now - b.t0) / 8000u) % (2u * span);   /* 125 pixels a second, there and back */
        fillRect(bx + 1 + (uint16_t)(t < span ? t : 2u * span - t), by + 1, blk, bh - 2, PAL_PATTEXT);
    }

    char s[80], p[16], t[16];
    mb(p, sizeof p, b.pos);
    const uint32_t ms = (uint32_t)((now - b.t0) / 1000u);
    const uint32_t kbs = ms ? (uint32_t)((uint64_t)b.pos * 1000u / 1024u / ms) : 0;
    if (!b.writing && b.size) { mb(t, sizeof t, b.size); snprintf(s, sizeof s, "%s of %s, %u KB/s", p, t, (unsigned)kbs); }
    else snprintf(s, sizeof s, "%s, %u KB/s", p, (unsigned)kbs);
    const uint32_t rt = sd_retries() - b.retries0;
    if (rt) { size_t l = strlen(s); snprintf(s + l, sizeof s - l, ", retries %u", (unsigned)rt); }
    text_c(y + 50, s);

    /* the diagnostics: the shares of the time in the card driver (the rest: the CPU, ft2-clone, FatFs) */
    uint32_t sd[4];
    sd_times(sd);
    const uint32_t us = (uint32_t)(now - b.t0) ? (uint32_t)(now - b.t0) : 1;
#define PC(i) ((unsigned)((uint64_t)(sd[i] - b.t0sd[i]) * 100u / us))
    if (b.writing) snprintf(s, sizeof s, "card %u%%: busy %u%%, read back %u%%", PC(2), PC(3), PC(0));
    else snprintf(s, sizeof s, "card %u%%: data wait %u%%", PC(0), PC(1));
#undef PC
    text_c(y + 63, s);
}

void kg_busy_open(int id, const char *path, int writing, uint32_t size)
{
    if (b.id) return;                               /* one file at a time: the first one */
    const char *n = strrchr(path, '/');
    n = n ? n + 1 : path;
    size_t l = strlen(n);
    if (l < sizeof b.name) memcpy(b.name, n, l + 1);
    else { memcpy(b.name, n, sizeof b.name - 4); strcpy(b.name + sizeof b.name - 4, "..."); }
    while (textWidth(b.name) > BW - 16) { l = strlen(b.name); if (l < 5) break; strcpy(b.name + l - 4, "..."); }
    b.id = id; b.writing = writing; b.size = size; b.pos = 0; b.shown = 0;
    b.retries0 = sd_retries();
    sd_times(b.t0sd);
    b.t0 = b.last = kg_time_us();
}

void kg_busy_step(int id, uint32_t pos)
{
    if (id != b.id || !id) return;
    b.pos = pos;
    const uint64_t now = kg_time_us();
    if (now - b.t0 < SHOW_US || now - b.last < STEP_US) return;
    b.last = now;
    if (!kg_bench()) { kg_board_mouse_move(); kg_cursor_update(); }
    if (!b.shown) { save_under(); b.shown = 1; }
    draw(now);
#ifdef KG_BUSY_SHOT
    { static int k; char nm[16]; if (k < 8 && (now - b.t0) / 1000000u >= (uint64_t)k) { snprintf(nm, sizeof nm, "busy%d", k++); kg_shot(nm); } }
#endif
}

void kg_busy_hide(void)   /* an okBox of ft2-clone: the window off (drawn again at the next step) */
{
    if (b.shown) { put_under(); b.shown = 0; }
}

void kg_busy_close(int id)
{
    if (id != b.id || !id) return;
    kg_busy_hide();
    b.id = 0;
}
