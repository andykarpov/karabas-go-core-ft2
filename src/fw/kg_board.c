/* The input of the board (rv32, no scenario: kg_scen.c calls this once a frame):
   - the keyboard: the USB boot report of kg_mcu2 (MMIO_KBD0 / KBD1; a new one when the count in KBD1 bits
     31..24 changes). The keys pressed / released since the last report -> SDL_KEYDOWN / SDL_KEYUP (the USB
     usage = the SDL scancode; the keycode as SDL makes it for the US layout), the modifier bits -> the key
     events of the modifier keys (FT2: right Ctrl plays the song, right Alt the pattern) and SDL_GetModState.
     A printable key (no Ctrl / Alt / GUI) also gives SDL_TEXTINPUT (the text boxes of ft2-clone). The last
     key held repeats as SDL does (repeat = 1): after REP_DELAY_US, every REP_RATE_US.
   - the mouse: the sums of MMIO_MOUSE (USB convention: dy > 0 = down) -> the position, clamped to the
     picture of 632 x 400 (ft2-clone reads it with SDL_GetMouseState); the buttons -> SDL_MOUSEBUTTONDOWN / UP; the wheel -> SDL_MOUSEWHEEL. */
#include <string.h>
#include <SDL2/SDL.h>
#include "kg_plat.h"
#include "mmio.h"

#define SCREEN_W 632
#define SCREEN_H 400
#define REP_DELAY_US 500000u
#define REP_RATE_US 40000u
#define K_SHIFT (KMOD_LSHIFT | KMOD_RSHIFT)
#define K_CMD (KMOD_LCTRL | KMOD_RCTRL | KMOD_LALT | KMOD_RALT | KMOD_LGUI | KMOD_RGUI)

/* the US layout of the usages 0x04..0x38: unshifted, shifted (0: not a character) */
static const char us_lo[] = "abcdefghijklmnopqrstuvwxyz1234567890\r\x1b\b\t -=[]\\#;'`,./";
static const char us_hi[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$%^&*()\r\x1b\b\t _+{}|~:\"~<>?";

/* the modifier bits of the report -> SDL: the key of bit b is usage 0xE0 + b */
static const uint16_t mod_kmod[8] = { KMOD_LCTRL, KMOD_LSHIFT, KMOD_LALT, KMOD_LGUI,
                                      KMOD_RCTRL, KMOD_RSHIFT, KMOD_RALT, KMOD_RGUI };

static uint8_t last_rep[7];
static uint32_t last_n = 0xffffffffu;
static uint16_t kmod;
static int rep_sc;                       /* the key that repeats (0: none) */
static uint64_t rep_at;
static int mx = SCREEN_W / 2, my = SCREEN_H / 2;
static uint32_t mb;

static SDL_Keycode keycode(int sc)
{
    if (sc >= 0x04 && sc <= 0x38) return (SDL_Keycode)(uint8_t)us_lo[sc - 0x04];
    return SDL_SCANCODE_TO_KEYCODE(sc);
}

static void key_ev(Uint32 type, int sc, int repeat)
{
    SDL_Event e; memset(&e, 0, sizeof e);
    e.type = type;
    e.key.state = type == SDL_KEYDOWN;
    e.key.repeat = (Uint8)repeat;
    e.key.keysym.scancode = (SDL_Scancode)sc;
    e.key.keysym.sym = keycode(sc);
    e.key.keysym.mod = kmod;
    kgsdl_push(&e);
    if (type == SDL_KEYDOWN && sc >= 0x04 && sc <= 0x38 && !(kmod & K_CMD))
    {
        const char c = (kmod & K_SHIFT) ? us_hi[sc - 0x04] : us_lo[sc - 0x04];
        if (c >= ' ' && c < 0x7f)
        {
            SDL_Event t; memset(&t, 0, sizeof t);
            t.type = SDL_TEXTINPUT;
            t.text.text[0] = c;
            kgsdl_push(&t);
        }
    }
}

static int has(const uint8_t *r, uint8_t u)
{
    for (int i = 1; i < 7; i++) if (r[i] == u) return 1;
    return 0;
}

static void keyboard(void)
{
    const uint32_t k1 = MMIO_KBD1, n = k1 >> 24;
    const uint64_t now = kg_time_us();
    if (n != last_n)
    {
        const uint32_t k0 = MMIO_KBD0;
        const uint8_t rep[7] = { (uint8_t)k0, (uint8_t)(k0 >> 8), (uint8_t)(k0 >> 16), (uint8_t)(k0 >> 24),
                                 (uint8_t)k1, (uint8_t)(k1 >> 8), (uint8_t)(k1 >> 16) };
        if (last_n == 0xffffffffu) memset(last_rep, 0, sizeof last_rep);
        last_n = n;
        /* the modifiers first: the keys below see the new state */
        for (int b = 0; b < 8; b++)
        {
            const int was = (last_rep[0] >> b) & 1, now_b = (rep[0] >> b) & 1;
            if (was == now_b) continue;
            if (now_b) kmod |= mod_kmod[b]; else kmod &= (uint16_t)~mod_kmod[b];
            kgsdl_mods(kmod);
            key_ev(now_b ? SDL_KEYDOWN : SDL_KEYUP, 0xE0 + b, 0);
        }
        /* usages 0..3: none / the error codes of a rollover */
        if (rep[1] > 3 || rep[1] == 0)
        {
            for (int i = 1; i < 7; i++)
                if (last_rep[i] > 3 && !has(rep, last_rep[i]))
                {
                    key_ev(SDL_KEYUP, last_rep[i], 0);
                    if (rep_sc == last_rep[i]) rep_sc = 0;
                }
            for (int i = 1; i < 7; i++)
                if (rep[i] > 3 && !has(last_rep, rep[i]))
                {
                    key_ev(SDL_KEYDOWN, rep[i], 0);
                    rep_sc = rep[i];
                    rep_at = now + REP_DELAY_US;
                }
            memcpy(last_rep, rep, sizeof rep);
        }
        else
            last_rep[0] = rep[0];
    }
    if (rep_sc && now >= rep_at)
    {
        key_ev(SDL_KEYDOWN, rep_sc, 1);
        rep_at = now + REP_RATE_US;
    }
}

static void mouse(void)
{
    const uint32_t m = MMIO_MOUSE;
    const int dx = (int32_t)(m << 20) >> 20, dy = (int32_t)(m << 8) >> 20;
    const int dz = (int32_t)(MMIO_WHEEL << 20) >> 20;
    const uint32_t b = (m >> 24) & 7;   /* USB: bit 0 left, 1 right, 2 middle */
    if (dx || dy)
    {
        mx += dx; my += dy;
        if (mx < 0) mx = 0; else if (mx >= SCREEN_W) mx = SCREEN_W - 1;
        if (my < 0) my = 0; else if (my >= SCREEN_H) my = SCREEN_H - 1;
    }
    const uint32_t sdl_b = ((b & 1) ? SDL_BUTTON_LMASK : 0) | ((b & 2) ? SDL_BUTTON_RMASK : 0) | ((b & 4) ? SDL_BUTTON(SDL_BUTTON_MIDDLE) : 0);
    kgsdl_mouse(mx, my, sdl_b);
    static const uint8_t btn[3] = { SDL_BUTTON_LEFT, SDL_BUTTON_RIGHT, SDL_BUTTON_MIDDLE };
    for (int i = 0; i < 3; i++)
        if (((b ^ mb) >> i) & 1)
        {
            SDL_Event e; memset(&e, 0, sizeof e);
            e.type = ((b >> i) & 1) ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
            e.button.button = btn[i];
            e.button.state = (b >> i) & 1;
            e.button.x = mx; e.button.y = my;
            kgsdl_push(&e);
        }
    mb = b;
    if (dz)
    {
        SDL_Event e; memset(&e, 0, sizeof e);
        e.type = SDL_MOUSEWHEEL; e.wheel.y = dz;
        kgsdl_push(&e);
    }
}

/* a long file operation (kg_busy.c): the cursor follows the mouse; the buttons are left for mouse() at the next
   frame (their state, not their events: mb unchanged) */
void kg_board_mouse_move(void)
{
    const uint32_t m = MMIO_MOUSE;
    const int dx = (int32_t)(m << 20) >> 20, dy = (int32_t)(m << 8) >> 20;
    if (!dx && !dy) return;
    mx += dx; my += dy;
    if (mx < 0) mx = 0; else if (mx >= SCREEN_W) mx = SCREEN_W - 1;
    if (my < 0) my = 0; else if (my >= SCREEN_H) my = SCREEN_H - 1;
    kgsdl_mouse(mx, my, ((mb & 1) ? SDL_BUTTON_LMASK : 0) | ((mb & 2) ? SDL_BUTTON_RMASK : 0) | ((mb & 4) ? SDL_BUTTON(SDL_BUTTON_MIDDLE) : 0));
}

void kg_board_input(void)
{
    keyboard();
    mouse();
}
