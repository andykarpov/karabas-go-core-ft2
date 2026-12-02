/* kgsdl: the SDL2 subset of ft2-clone on the karabas platform (see SDL2/SDL.h). */
#include <SDL2/SDL.h>
#include <SDL2/SDL_syswm.h>
#include "kg_plat.h"

/* ---- misc ---- */
void SDL_GetVersion(SDL_version *v) { SDL_VERSION(v); }
int SDL_Init(Uint32 flags) { (void)flags; return 0; }
void SDL_Quit(void) {}
const char *SDL_GetError(void) { return "kgsdl"; }
int SDL_SetHint(const char *n, const char *v) { (void)n; (void)v; return 1; }
int SDL_setenv(const char *n, const char *v, int o) { (void)n; (void)v; (void)o; return 0; }
void SDL_free(void *p) { free(p); }
SDL_bool SDL_HasSSE(void) { return SDL_FALSE; }
SDL_bool SDL_HasSSE2(void) { return SDL_FALSE; }

/* ---- timing: the performance counter counts microseconds ---- */
Uint32 SDL_GetTicks(void) { return (Uint32)(kg_time_us() / 1000u); }
Uint64 SDL_GetPerformanceCounter(void) { return kg_time_us(); }
Uint64 SDL_GetPerformanceFrequency(void) { return 1000000u; }
void SDL_Delay(Uint32 ms) { kg_idle_us(ms * 1000u); }

/* ---- threads: the work threads of ft2-clone (load, save, sample effects, the directory reader) run to the end
   in the caller; ft2-clone then sees a thread that has already finished. */
struct SDL_Thread { int status; };
static struct SDL_Thread done_thread;
SDL_Thread *SDL_CreateThread(SDL_ThreadFunction fn, const char *name, void *data)
{
    (void)name;
    done_thread.status = fn(data);
    return &done_thread;
}
void SDL_DetachThread(SDL_Thread *t) { (void)t; }
void SDL_WaitThread(SDL_Thread *t, int *status) { if (status) *status = t ? t->status : 0; }
int SDL_SetThreadPriority(SDL_ThreadPriority p) { (void)p; return 0; }

/* ---- video: one fixed 632 x 400 screen; the texture update is the frame ---- */
struct SDL_Window { int w, h; Uint32 flags; };
struct SDL_Renderer { int dummy; };
struct SDL_Texture { int dummy; };
/* a cursor of ft2-clone's "Hardware mouse": 32 x 32, 2 bits a pixel (0 transparent, 1 black, 2 white), as the
   cursor RAM of the video takes it (64 words of 16 pixels, pixel 0 in bits 1..0) */
struct SDL_Cursor { uint32_t bits[64]; int hx, hy; };
static struct SDL_Window the_window;
static struct SDL_Renderer the_renderer;
static struct SDL_Texture the_texture;
static struct SDL_Cursor the_cursor;
static SDL_PixelFormat argb = { SDL_PIXELFORMAT_ARGB8888 };

SDL_Window *SDL_CreateWindow(const char *t, int x, int y, int w, int h, Uint32 f)
{ (void)t; (void)x; (void)y; the_window.w = w; the_window.h = h; the_window.flags = (f & ~SDL_WINDOW_HIDDEN) | SDL_WINDOW_INPUT_FOCUS; return &the_window; }
void SDL_DestroyWindow(SDL_Window *w) { (void)w; }
void SDL_SetWindowTitle(SDL_Window *w, const char *t) { (void)w; (void)t; }
void SDL_SetWindowSize(SDL_Window *w, int ww, int hh) { w->w = ww; w->h = hh; }
void SDL_GetWindowSize(SDL_Window *w, int *ww, int *hh) { if (ww) *ww = w ? w->w : 632; if (hh) *hh = w ? w->h : 400; }
void SDL_SetWindowPosition(SDL_Window *w, int x, int y) { (void)w; (void)x; (void)y; }
void SDL_GetWindowPosition(SDL_Window *w, int *x, int *y) { (void)w; if (x) *x = 0; if (y) *y = 0; }
int SDL_SetWindowFullscreen(SDL_Window *w, Uint32 f) { (void)w; (void)f; return 0; }
Uint32 SDL_GetWindowFlags(SDL_Window *w) { return w ? w->flags : SDL_WINDOW_INPUT_FOCUS; }
int SDL_GetWindowDisplayIndex(SDL_Window *w) { (void)w; return 0; }
void SDL_ShowWindow(SDL_Window *w) { (void)w; }
void SDL_RaiseWindow(SDL_Window *w) { (void)w; }
void SDL_RestoreWindow(SDL_Window *w) { (void)w; }
int SDL_GetDesktopDisplayMode(int i, SDL_DisplayMode *m)
{ (void)i; m->format = SDL_PIXELFORMAT_ARGB8888; m->w = 632; m->h = 400; m->refresh_rate = 60; m->driverdata = 0; return 0; }
void SDL_GL_GetDrawableSize(SDL_Window *w, int *ww, int *hh) { SDL_GetWindowSize(w, ww, hh); }
void SDL_EnableScreenSaver(void) {}
SDL_Renderer *SDL_CreateRenderer(SDL_Window *w, int i, Uint32 f) { (void)w; (void)i; (void)f; return &the_renderer; }
void SDL_DestroyRenderer(SDL_Renderer *r) { (void)r; }
int SDL_SetRenderDrawColor(SDL_Renderer *r, Uint8 a, Uint8 b, Uint8 c, Uint8 d) { (void)r; (void)a; (void)b; (void)c; (void)d; return 0; }
int SDL_SetRenderDrawBlendMode(SDL_Renderer *r, SDL_BlendMode m) { (void)r; (void)m; return 0; }
int SDL_RenderClear(SDL_Renderer *r) { (void)r; return 0; }
int SDL_RenderCopy(SDL_Renderer *r, SDL_Texture *t, const SDL_Rect *s, const SDL_Rect *d) { (void)r; (void)t; (void)s; (void)d; return 0; }
void SDL_RenderPresent(SDL_Renderer *r) { (void)r; kg_vsync(); }   /* "vsync present": the frame pacing */
SDL_Texture *SDL_CreateTexture(SDL_Renderer *r, Uint32 f, int a, int w, int h) { (void)r; (void)f; (void)a; (void)w; (void)h; return &the_texture; }
void SDL_DestroyTexture(SDL_Texture *t) { (void)t; }
int SDL_SetTextureBlendMode(SDL_Texture *t, SDL_BlendMode m) { (void)t; (void)m; return 0; }
int SDL_UpdateTexture(SDL_Texture *t, const SDL_Rect *r, const void *px, int pitch) { (void)t; (void)r; (void)pitch; kg_present((const uint32_t *)px); return 0; }
SDL_Surface *SDL_CreateRGBSurface(Uint32 f, int w, int h, int d, Uint32 rm, Uint32 gm, Uint32 bm, Uint32 am)
{
    (void)f; (void)d; (void)rm; (void)gm; (void)bm; (void)am;
    SDL_Surface *s = calloc(1, sizeof *s);
    if (!s) return 0;
    s->format = &argb; s->w = w; s->h = h; s->pitch = w * 4;
    s->pixels = calloc((size_t)w * h, 4);
    if (!s->pixels) { free(s); return 0; }
    return s;
}
void SDL_FreeSurface(SDL_Surface *s) { if (s) { free(s->pixels); free(s); } }
int SDL_LockSurface(SDL_Surface *s) { (void)s; return 0; }
void SDL_UnlockSurface(SDL_Surface *s) { (void)s; }
int SDL_SetColorKey(SDL_Surface *s, int f, Uint32 k) { (void)s; (void)f; (void)k; return 0; }
int SDL_SetSurfaceRLE(SDL_Surface *s, int f) { (void)s; (void)f; return 0; }
int SDL_SetSurfaceBlendMode(SDL_Surface *s, SDL_BlendMode m) { (void)s; (void)m; return 0; }
Uint32 SDL_MapRGB(const SDL_PixelFormat *f, Uint8 r, Uint8 g, Uint8 b) { (void)f; return 0xff000000u | ((Uint32)r << 16) | ((Uint32)g << 8) | b; }
/* the mouse pointer: ft2-clone draws its own sprite pointer when the hardware cursor fails ("software mouse") */
SDL_Cursor *SDL_CreateColorCursor(SDL_Surface *s, int hx, int hy)
{
    SDL_Cursor *c = calloc(1, sizeof *c);
    if (!c) return 0;
    const uint32_t *p = s->pixels;
    for (int y = 0; y < s->h && y < 32; y++)
        for (int x = 0; x < s->w && x < 32; x++)
        {
            const uint32_t v = p[y * s->w + x] & 0xFFFFFF;
            const uint32_t code = v == 0x000000 ? 1 : v == 0xFFFFFF ? 2 : 0;   /* 0x00FF00 = the colour key */
            c->bits[y * 2 + (x >> 4)] |= code << ((x & 15) * 2);
        }
    c->hx = hx; c->hy = hy;
    return c;
}
static SDL_Cursor *cur_cursor;
static int cur_shown;
static uint32_t cur_gen;
SDL_Cursor *SDL_GetDefaultCursor(void) { return &the_cursor; }
void SDL_SetCursor(SDL_Cursor *c) { if (c && c != cur_cursor) { cur_cursor = c; cur_gen++; } }
void SDL_FreeCursor(SDL_Cursor *c) { if (c == cur_cursor) { cur_cursor = 0; cur_gen++; } if (c && c != &the_cursor) free(c); }
int SDL_ShowCursor(int t) { if (t >= 0) cur_shown = t; return cur_shown; }
/* for the platform: the cursor to show (0 = none), its image generation (changes with SDL_SetCursor) */
const uint32_t *kgsdl_cursor(int *hx, int *hy, uint32_t *gen)
{
    *gen = cur_gen;
    if (!cur_shown || !cur_cursor || cur_cursor == &the_cursor) return 0;
    *hx = cur_cursor->hx; *hy = cur_cursor->hy;
    return cur_cursor->bits;
}
int SDL_ShowSimpleMessageBox(Uint32 f, const char *t, const char *m, SDL_Window *w) { (void)f; (void)w; printf("[%s] %s\n", t, m); return 0; }
static char *clip;
char *SDL_GetClipboardText(void) { const char *c = clip ? clip : ""; char *r = malloc(strlen(c) + 1); if (r) strcpy(r, c); return r; }
int SDL_SetClipboardText(const char *t) { free(clip); clip = malloc(strlen(t) + 1); if (clip) strcpy(clip, t); return 0; }
SDL_bool SDL_HasClipboardText(void) { return clip && *clip ? SDL_TRUE : SDL_FALSE; }
void SDL_StartTextInput(void) {}
void SDL_StopTextInput(void) {}
SDL_bool SDL_GetWindowWMInfo(SDL_Window *w, SDL_SysWMinfo *i) { (void)w; (void)i; return SDL_FALSE; }

/* ---- mouse and keyboard state ---- */
static int mouse_x, mouse_y;
static Uint32 mouse_b;
static Uint16 mod_state;
void kgsdl_mouse(int x, int y, uint32_t b) { mouse_x = x; mouse_y = y; mouse_b = b; }
void kgsdl_mods(uint16_t m) { mod_state = m; }
Uint32 SDL_GetMouseState(int *x, int *y) { if (x) *x = mouse_x; if (y) *y = mouse_y; return mouse_b; }
Uint32 SDL_GetGlobalMouseState(int *x, int *y) { return SDL_GetMouseState(x, y); }
void SDL_WarpMouseInWindow(SDL_Window *w, int x, int y) { (void)w; mouse_x = x; mouse_y = y; }
SDL_Keymod SDL_GetModState(void) { return (SDL_Keymod)mod_state; }

/* ---- the event queue ---- */
#define EVQ 64
static SDL_Event evq[EVQ];
static unsigned ev_r, ev_w;
void kgsdl_push(const SDL_Event *e) { if (ev_w - ev_r < EVQ) evq[ev_w++ % EVQ] = *e; }
int SDL_PushEvent(SDL_Event *e) { kgsdl_push(e); return 1; }
int SDL_PollEvent(SDL_Event *e)
{
    if (ev_r == ev_w) return 0;
    if (e) *e = evq[ev_r % EVQ];
    ev_r++;
    return 1;
}
void SDL_PumpEvents(void) {}
Uint8 SDL_EventState(Uint32 t, int s) { (void)t; (void)s; return 1; }

/* ---- audio: the device opens at the asked format; nothing calls the callback (kg_drv.c runs the ticks by the
   interrupt of the voice engine; lock = its mask, pause = its run bit) ---- */
void kg_audio_lock(int on);
void kg_audio_pause(int p);
static SDL_AudioCallback audio_cb;
static void *audio_ud;
int SDL_GetNumAudioDrivers(void) { return 1; }
const char *SDL_GetAudioDriver(int i) { (void)i; return "karabas"; }
int SDL_GetNumAudioDevices(int c) { return c ? 0 : 1; }
const char *SDL_GetAudioDeviceName(int i, int c) { (void)i; (void)c; return "karabas"; }
SDL_AudioDeviceID SDL_OpenAudioDevice(const char *d, int c, const SDL_AudioSpec *want, SDL_AudioSpec *have, int allowed)
{
    (void)d; (void)allowed;
    if (c) return 0;   /* no sampling input yet */
    *have = *want;
    have->freq = 48000;
    have->channels = 2;
    have->format = AUDIO_S16;   /* the host reference writes 16-bit WAV */
    audio_cb = want->callback; audio_ud = want->userdata;
    return 1;
}
void kgsdl_audio_callback(Uint8 *stream, int len) { if (audio_cb) audio_cb(audio_ud, stream, len); }
void SDL_CloseAudioDevice(SDL_AudioDeviceID d) { (void)d; kg_audio_pause(1); }
void SDL_PauseAudioDevice(SDL_AudioDeviceID d, int p) { (void)d; kg_audio_pause(p); }
void SDL_LockAudioDevice(SDL_AudioDeviceID d) { (void)d; kg_audio_lock(1); }
void SDL_UnlockAudioDevice(SDL_AudioDeviceID d) { (void)d; kg_audio_lock(0); }
