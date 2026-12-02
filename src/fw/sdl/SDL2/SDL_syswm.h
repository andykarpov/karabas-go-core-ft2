/* kgsdl: no window manager on the karabas platform. */
#pragma once
#include "SDL.h"
typedef enum { SDL_SYSWM_UNKNOWN, SDL_SYSWM_WINDOWS } SDL_SYSWM_TYPE;
typedef struct SDL_SysWMinfo { SDL_version version; SDL_SYSWM_TYPE subsystem; } SDL_SysWMinfo;
struct SDL_SysWMmsg { SDL_version version; SDL_SYSWM_TYPE subsystem; };
SDL_bool SDL_GetWindowWMInfo(SDL_Window *w, SDL_SysWMinfo *info);
