/* kgsdl: the part of the SDL2 API that ft2-clone uses, on the karabas platform (own code, not SDL).
   Scancodes = USB HID usage codes (as SDL2); keycodes = ASCII or scancode | (1 << 30) (as SDL2).
   Video: the frame buffer of ft2-clone is shown directly (kg_plat.h); audio: no callback, the voice engine
   (kg_vmix) takes the voices; threads run synchronously. */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef uint8_t Uint8; typedef int8_t Sint8; typedef uint16_t Uint16; typedef int16_t Sint16;
typedef uint32_t Uint32; typedef int32_t Sint32; typedef uint64_t Uint64; typedef int64_t Sint64;
typedef enum { SDL_FALSE = 0, SDL_TRUE = 1 } SDL_bool;

#define SDL_MAJOR_VERSION 2
#define SDL_MINOR_VERSION 0
#define SDL_PATCHLEVEL 22
typedef struct SDL_version { Uint8 major, minor, patch; } SDL_version;
#define SDL_VERSION(x) do { (x)->major = 2; (x)->minor = 0; (x)->patch = 22; } while (0)
void SDL_GetVersion(SDL_version *v);

#define SDL_INIT_AUDIO 0x10u
#define SDL_INIT_VIDEO 0x20u
#define SDL_INIT_JOYSTICK 0x200u
int SDL_Init(Uint32 flags);
void SDL_Quit(void);
const char *SDL_GetError(void);
int SDL_SetHint(const char *name, const char *value);
int SDL_setenv(const char *name, const char *value, int overwrite);
void SDL_free(void *p);
SDL_bool SDL_HasSSE(void);
SDL_bool SDL_HasSSE2(void);
#define SDL_HINT_VIDEO_X11_NET_WM_BYPASS_COMPOSITOR "SDL_VIDEO_X11_NET_WM_BYPASS_COMPOSITOR"
#define SDL_HINT_RENDER_SCALE_QUALITY "SDL_RENDER_SCALE_QUALITY"
#define SDL_RENDER_SCALE_QUALITY SDL_HINT_RENDER_SCALE_QUALITY
#define SDL_VIDEO_X11_NET_WM_BYPASS_COMPOSITOR SDL_HINT_VIDEO_X11_NET_WM_BYPASS_COMPOSITOR
#define SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH "SDL_MOUSE_FOCUS_CLICKTHROUGH"
#define SDL_MOUSE_FOCUS_CLICKTHROUGH SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH
#define SDL_HINT_WINDOWS_NO_CLOSE_ON_ALT_F4 "SDL_WINDOWS_NO_CLOSE_ON_ALT_F4"
#define SDL_WINDOWS_NO_CLOSE_ON_ALT_F4 SDL_HINT_WINDOWS_NO_CLOSE_ON_ALT_F4
#define SDL_AUDIODRIVER "SDL_AUDIODRIVER"

/* ---- timing ---- */
Uint32 SDL_GetTicks(void);
Uint64 SDL_GetPerformanceCounter(void);
Uint64 SDL_GetPerformanceFrequency(void);
void SDL_Delay(Uint32 ms);

/* ---- threads: run at once, in the caller ---- */
typedef struct SDL_Thread SDL_Thread;
typedef int (*SDL_ThreadFunction)(void *data);
typedef enum { SDL_THREAD_PRIORITY_LOW, SDL_THREAD_PRIORITY_NORMAL, SDL_THREAD_PRIORITY_HIGH } SDL_ThreadPriority;
SDL_Thread *SDL_CreateThread(SDL_ThreadFunction fn, const char *name, void *data);
void SDL_DetachThread(SDL_Thread *t);
void SDL_WaitThread(SDL_Thread *t, int *status);
int SDL_SetThreadPriority(SDL_ThreadPriority p);

/* ---- video ---- */
typedef struct SDL_Rect { int x, y, w, h; } SDL_Rect;
typedef struct SDL_Window SDL_Window;
typedef struct SDL_Renderer SDL_Renderer;
typedef struct SDL_Texture SDL_Texture;
typedef struct SDL_Cursor SDL_Cursor;
typedef struct SDL_PixelFormat { Uint32 format; } SDL_PixelFormat;
typedef struct SDL_Surface { Uint32 flags; SDL_PixelFormat *format; int w, h, pitch; void *pixels; } SDL_Surface;
typedef struct SDL_DisplayMode { Uint32 format; int w, h, refresh_rate; void *driverdata; } SDL_DisplayMode;
#define SDL_WINDOWPOS_CENTERED 0x2FFF0000
#define SDL_WINDOW_FULLSCREEN_DESKTOP 0x1001u
#define SDL_WINDOW_HIDDEN 0x8u
#define SDL_WINDOW_MINIMIZED 0x40u
#define SDL_WINDOW_INPUT_FOCUS 0x200u
#define SDL_WINDOW_ALLOW_HIGHDPI 0x2000u
#define SDL_RENDERER_PRESENTVSYNC 0x4u
#define SDL_PIXELFORMAT_ARGB8888 0x16362004u
#define SDL_TEXTUREACCESS_STREAMING 1
#define SDL_ALPHA_OPAQUE 255
typedef enum { SDL_BLENDMODE_NONE = 0 } SDL_BlendMode;
SDL_Window *SDL_CreateWindow(const char *title, int x, int y, int w, int h, Uint32 flags);
void SDL_DestroyWindow(SDL_Window *w);
void SDL_SetWindowTitle(SDL_Window *w, const char *t);
void SDL_SetWindowSize(SDL_Window *w, int ww, int hh);
void SDL_GetWindowSize(SDL_Window *w, int *ww, int *hh);
void SDL_SetWindowPosition(SDL_Window *w, int x, int y);
void SDL_GetWindowPosition(SDL_Window *w, int *x, int *y);
int SDL_SetWindowFullscreen(SDL_Window *w, Uint32 flags);
Uint32 SDL_GetWindowFlags(SDL_Window *w);
int SDL_GetWindowDisplayIndex(SDL_Window *w);
void SDL_ShowWindow(SDL_Window *w);
void SDL_RaiseWindow(SDL_Window *w);
void SDL_RestoreWindow(SDL_Window *w);
int SDL_GetDesktopDisplayMode(int i, SDL_DisplayMode *m);
void SDL_GL_GetDrawableSize(SDL_Window *w, int *ww, int *hh);
void SDL_EnableScreenSaver(void);
SDL_Renderer *SDL_CreateRenderer(SDL_Window *w, int index, Uint32 flags);
void SDL_DestroyRenderer(SDL_Renderer *r);
int SDL_SetRenderDrawColor(SDL_Renderer *r, Uint8 cr, Uint8 cg, Uint8 cb, Uint8 ca);
int SDL_SetRenderDrawBlendMode(SDL_Renderer *r, SDL_BlendMode m);
int SDL_RenderClear(SDL_Renderer *r);
int SDL_RenderCopy(SDL_Renderer *r, SDL_Texture *t, const SDL_Rect *s, const SDL_Rect *d);
void SDL_RenderPresent(SDL_Renderer *r);
SDL_Texture *SDL_CreateTexture(SDL_Renderer *r, Uint32 format, int access, int w, int h);
void SDL_DestroyTexture(SDL_Texture *t);
int SDL_SetTextureBlendMode(SDL_Texture *t, SDL_BlendMode m);
int SDL_UpdateTexture(SDL_Texture *t, const SDL_Rect *rect, const void *pixels, int pitch);
SDL_Surface *SDL_CreateRGBSurface(Uint32 flags, int w, int h, int depth, Uint32 rm, Uint32 gm, Uint32 bm, Uint32 am);
void SDL_FreeSurface(SDL_Surface *s);
int SDL_LockSurface(SDL_Surface *s);
void SDL_UnlockSurface(SDL_Surface *s);
int SDL_SetColorKey(SDL_Surface *s, int flag, Uint32 key);
int SDL_SetSurfaceRLE(SDL_Surface *s, int flag);
int SDL_SetSurfaceBlendMode(SDL_Surface *s, SDL_BlendMode m);
Uint32 SDL_MapRGB(const SDL_PixelFormat *f, Uint8 r, Uint8 g, Uint8 b);
SDL_Cursor *SDL_CreateColorCursor(SDL_Surface *s, int hx, int hy);
SDL_Cursor *SDL_GetDefaultCursor(void);
void SDL_SetCursor(SDL_Cursor *c);
void SDL_FreeCursor(SDL_Cursor *c);
int SDL_ShowCursor(int toggle);
#define SDL_ENABLE 1
#define SDL_DISABLE 0
#define SDL_MESSAGEBOX_ERROR 0x10u
int SDL_ShowSimpleMessageBox(Uint32 flags, const char *title, const char *msg, SDL_Window *w);
char *SDL_GetClipboardText(void);
int SDL_SetClipboardText(const char *t);
SDL_bool SDL_HasClipboardText(void);
void SDL_StartTextInput(void);
void SDL_StopTextInput(void);

/* ---- mouse ---- */
#define SDL_BUTTON_LEFT 1
#define SDL_BUTTON_MIDDLE 2
#define SDL_BUTTON_RIGHT 3
#define SDL_BUTTON(x) (1u << ((x) - 1))
#define SDL_BUTTON_LMASK SDL_BUTTON(SDL_BUTTON_LEFT)
#define SDL_BUTTON_RMASK SDL_BUTTON(SDL_BUTTON_RIGHT)
Uint32 SDL_GetMouseState(int *x, int *y);
Uint32 SDL_GetGlobalMouseState(int *x, int *y);
void SDL_WarpMouseInWindow(SDL_Window *w, int x, int y);

/* ---- keyboard ---- */
typedef enum {
    SDL_SCANCODE_UNKNOWN = 0,
    SDL_SCANCODE_A = 4, SDL_SCANCODE_B = 5, SDL_SCANCODE_D = 7, SDL_SCANCODE_S = 22, SDL_SCANCODE_W = 26,
    SDL_SCANCODE_1 = 30, SDL_SCANCODE_0 = 39,
    SDL_SCANCODE_RETURN = 40, SDL_SCANCODE_ESCAPE = 41, SDL_SCANCODE_BACKSPACE = 42, SDL_SCANCODE_TAB = 43,
    SDL_SCANCODE_SPACE = 44, SDL_SCANCODE_MINUS = 45, SDL_SCANCODE_EQUALS = 46, SDL_SCANCODE_LEFTBRACKET = 47,
    SDL_SCANCODE_RIGHTBRACKET = 48, SDL_SCANCODE_BACKSLASH = 49, SDL_SCANCODE_SEMICOLON = 51,
    SDL_SCANCODE_APOSTROPHE = 52, SDL_SCANCODE_GRAVE = 53, SDL_SCANCODE_COMMA = 54, SDL_SCANCODE_PERIOD = 55,
    SDL_SCANCODE_SLASH = 56, SDL_SCANCODE_CAPSLOCK = 57,
    SDL_SCANCODE_F1 = 58, SDL_SCANCODE_F12 = 69, SDL_SCANCODE_PRINTSCREEN = 70,
    SDL_SCANCODE_INSERT = 73, SDL_SCANCODE_HOME = 74, SDL_SCANCODE_PAGEUP = 75, SDL_SCANCODE_DELETE = 76,
    SDL_SCANCODE_END = 77, SDL_SCANCODE_PAGEDOWN = 78, SDL_SCANCODE_RIGHT = 79, SDL_SCANCODE_LEFT = 80,
    SDL_SCANCODE_DOWN = 81, SDL_SCANCODE_UP = 82, SDL_SCANCODE_NUMLOCKCLEAR = 83,
    SDL_SCANCODE_KP_DIVIDE = 84, SDL_SCANCODE_KP_MULTIPLY = 85, SDL_SCANCODE_KP_MINUS = 86,
    SDL_SCANCODE_KP_PLUS = 87, SDL_SCANCODE_KP_ENTER = 88, SDL_SCANCODE_KP_1 = 89, SDL_SCANCODE_KP_2 = 90,
    SDL_SCANCODE_KP_3 = 91, SDL_SCANCODE_KP_4 = 92, SDL_SCANCODE_KP_5 = 93, SDL_SCANCODE_KP_6 = 94,
    SDL_SCANCODE_KP_7 = 95, SDL_SCANCODE_KP_8 = 96, SDL_SCANCODE_KP_9 = 97, SDL_SCANCODE_KP_0 = 98,
    SDL_SCANCODE_KP_PERIOD = 99, SDL_SCANCODE_NONUSBACKSLASH = 100,
    SDL_SCANCODE_MUTE = 127, SDL_SCANCODE_VOLUMEUP = 128, SDL_SCANCODE_VOLUMEDOWN = 129,
    SDL_SCANCODE_LCTRL = 224, SDL_SCANCODE_LSHIFT = 225, SDL_SCANCODE_LALT = 226, SDL_SCANCODE_LGUI = 227,
    SDL_SCANCODE_RCTRL = 228, SDL_SCANCODE_RSHIFT = 229, SDL_SCANCODE_RALT = 230, SDL_SCANCODE_RGUI = 231,
    SDL_SCANCODE_MODE = 257, SDL_SCANCODE_AUDIOMUTE = 262,
    SDL_NUM_SCANCODES = 512
} SDL_Scancode;
#define SDLK_SCANCODE_MASK (1 << 30)
#define SDL_SCANCODE_TO_KEYCODE(x) ((x) | SDLK_SCANCODE_MASK)
typedef Sint32 SDL_Keycode;
enum {
    SDLK_UNKNOWN = 0, SDLK_RETURN = '\r', SDLK_ESCAPE = 27, SDLK_BACKSPACE = 8, SDLK_TAB = '\t', SDLK_SPACE = ' ',
    SDLK_PLUS = '+', SDLK_MINUS = '-', SDLK_DELETE = 127,
    SDLK_0 = '0', SDLK_1, SDLK_2, SDLK_3, SDLK_4, SDLK_5, SDLK_6, SDLK_7, SDLK_8, SDLK_9,
    SDLK_a = 'a', SDLK_b, SDLK_c, SDLK_d, SDLK_e, SDLK_f, SDLK_g, SDLK_h, SDLK_i, SDLK_j, SDLK_k, SDLK_l, SDLK_m,
    SDLK_n, SDLK_o, SDLK_p, SDLK_q, SDLK_r, SDLK_s, SDLK_t, SDLK_u, SDLK_v, SDLK_w, SDLK_x, SDLK_y, SDLK_z,
    SDLK_CAPSLOCK = SDL_SCANCODE_TO_KEYCODE(SDL_SCANCODE_CAPSLOCK),
    SDLK_F1 = SDL_SCANCODE_TO_KEYCODE(58), SDLK_F2, SDLK_F3, SDLK_F4, SDLK_F5, SDLK_F6, SDLK_F7, SDLK_F8,
    SDLK_F9, SDLK_F10, SDLK_F11, SDLK_F12,
    SDLK_PRINTSCREEN = SDL_SCANCODE_TO_KEYCODE(70),
    SDLK_INSERT = SDL_SCANCODE_TO_KEYCODE(73), SDLK_HOME, SDLK_PAGEUP,
    SDLK_END = SDL_SCANCODE_TO_KEYCODE(77), SDLK_PAGEDOWN, SDLK_RIGHT, SDLK_LEFT, SDLK_DOWN, SDLK_UP,
    SDLK_KP_ENTER = SDL_SCANCODE_TO_KEYCODE(88),
    SDLK_RCTRL = SDL_SCANCODE_TO_KEYCODE(228), SDLK_RSHIFT, SDLK_RALT, SDLK_RGUI,
    SDLK_MODE = SDL_SCANCODE_TO_KEYCODE(257)
};
typedef enum {
    KMOD_NONE = 0, KMOD_LSHIFT = 0x1, KMOD_RSHIFT = 0x2, KMOD_LCTRL = 0x40, KMOD_RCTRL = 0x80,
    KMOD_LALT = 0x100, KMOD_RALT = 0x200, KMOD_LGUI = 0x400, KMOD_RGUI = 0x800
} SDL_Keymod;
typedef struct SDL_Keysym { SDL_Scancode scancode; SDL_Keycode sym; Uint16 mod; Uint32 unused; } SDL_Keysym;
SDL_Keymod SDL_GetModState(void);

/* ---- events ---- */
typedef enum {
    SDL_QUIT = 0x100, SDL_WINDOWEVENT = 0x200, SDL_SYSWMEVENT,
    SDL_KEYDOWN = 0x300, SDL_KEYUP, SDL_TEXTEDITING, SDL_TEXTINPUT,
    SDL_MOUSEMOTION = 0x400, SDL_MOUSEBUTTONDOWN, SDL_MOUSEBUTTONUP, SDL_MOUSEWHEEL,
    SDL_DROPFILE = 0x1000
} SDL_EventType;
enum { SDL_WINDOWEVENT_SHOWN = 1, SDL_WINDOWEVENT_HIDDEN = 2, SDL_WINDOWEVENT_MINIMIZED = 7, SDL_WINDOWEVENT_FOCUS_LOST = 13 };
typedef struct SDL_SysWMmsg SDL_SysWMmsg;
typedef struct { Uint32 type, timestamp, windowID; Uint8 event, p1, p2, p3; Sint32 data1, data2; } SDL_WindowEvent;
typedef struct { Uint32 type, timestamp, windowID; Uint8 state, repeat, p2, p3; SDL_Keysym keysym; } SDL_KeyboardEvent;
typedef struct { Uint32 type, timestamp, windowID; char text[32]; } SDL_TextInputEvent;
typedef struct { Uint32 type, timestamp, windowID, which; Uint8 button, state, clicks, p1; Sint32 x, y; } SDL_MouseButtonEvent;
typedef struct { Uint32 type, timestamp, windowID, which; Sint32 x, y; Uint32 direction; } SDL_MouseWheelEvent;
typedef struct { Uint32 type, timestamp; char *file; Uint32 windowID; } SDL_DropEvent;
typedef struct { Uint32 type, timestamp; SDL_SysWMmsg *msg; } SDL_SysWMEvent;
typedef union SDL_Event {
    Uint32 type;
    SDL_WindowEvent window;
    SDL_KeyboardEvent key;
    SDL_TextInputEvent text;
    SDL_MouseButtonEvent button;
    SDL_MouseWheelEvent wheel;
    SDL_DropEvent drop;
    SDL_SysWMEvent syswm;
    Uint8 padding[56];
} SDL_Event;
int SDL_PollEvent(SDL_Event *e);
int SDL_PushEvent(SDL_Event *e);
void SDL_PumpEvents(void);
Uint8 SDL_EventState(Uint32 type, int state);

/* ---- audio: opened for the formats only; the mixing is the voice engine's ---- */
typedef Uint32 SDL_AudioDeviceID;
typedef Uint16 SDL_AudioFormat;
typedef void (*SDL_AudioCallback)(void *userdata, Uint8 *stream, int len);
typedef struct SDL_AudioSpec {
    int freq; SDL_AudioFormat format; Uint8 channels, silence; Uint16 samples, padding; Uint32 size;
    SDL_AudioCallback callback; void *userdata;
} SDL_AudioSpec;
#define AUDIO_S16 0x8010
#define AUDIO_F32 0x8120
#define SDL_AUDIO_ALLOW_FREQUENCY_CHANGE 1
int SDL_GetNumAudioDrivers(void);
const char *SDL_GetAudioDriver(int i);
int SDL_GetNumAudioDevices(int iscapture);
const char *SDL_GetAudioDeviceName(int i, int iscapture);
SDL_AudioDeviceID SDL_OpenAudioDevice(const char *dev, int iscapture, const SDL_AudioSpec *want, SDL_AudioSpec *have, int allowed);
void SDL_CloseAudioDevice(SDL_AudioDeviceID d);
void SDL_PauseAudioDevice(SDL_AudioDeviceID d, int pause);
void SDL_LockAudioDevice(SDL_AudioDeviceID d);
void SDL_UnlockAudioDevice(SDL_AudioDeviceID d);
