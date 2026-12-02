/* The bench scenario: a text file of commands, run by the frame hook (one frame = one pass of ft2-clone's main
   loop, 60 Hz). Lines (# comments):
     wait N            frames
     load FILE         load a module (ft2-clone loadMusic; the file is loaded at once, no thread)
     play | stop       song play from row 0 / stop
     key NAME [MODS]   key down this frame, up the next (NAME: a..z 0..9 f1..f12 space return escape tab
                       left right up down pgup pgdn home end insert delete backspace rctrl ralt; MODS: shift ctrl alt)
     move X Y          the mouse
     click X Y         left button down at X Y, up the next frame
     drag X0 Y0 X1 Y1 N   left button held while moving in N frames
     show NAME         the screens: smped insted diskop patted config about
     instr N           the current instrument (sample 0)
     interp N          the interpolation of the reference mixer (2 = linear)
     mem               print the heap in use (rv32)
     mark ID           measurement mark (ISS: counters since the last mark)
     shot NAME         the frame as NAME.ppm
     quit
   The scenario file: argv[2] on the host, "scen.txt" in the file table on rv32. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL2/SDL.h>
#include "ft2_header.h"
#include "ft2_replayer.h"
#include "ft2_module_loader.h"
#include "ft2_module_saver.h"
#include <strings.h>
#include "ft2_sample_ed.h"
#include "ft2_inst_ed.h"
#include "ft2_diskop.h"
#include "ft2_pattern_ed.h"
#include "ft2_config.h"
#include "ft2_about.h"
#include "ft2_nibbles.h"
#include "ft2_structs.h"
#include "ft2_audio.h"
#include "ft2_events.h"
#include "kg_plat.h"

void kg_scopes_poll(void);   /* ft2_scopes.c (prep.py) */
void kg_wfail_poll(void);    /* syscalls.c: the message of a failed file write */
void updateNewInstrument(void);   /* ft2_inst_ed.c */
const char *kg_scen_path = "scen.txt";

static FILE *scen;
static uint32_t frame, resume_at;
static int key_up_sc = -1, key_up_sym, btn_up;
static int drag_n, drag_i, drag_x0, drag_y0, drag_x1, drag_y1;
static int mx, my;

static const struct { const char *n; int sc, sym; } keys[] = {
    { "space", SDL_SCANCODE_SPACE, SDLK_SPACE }, { "return", SDL_SCANCODE_RETURN, SDLK_RETURN },
    { "escape", SDL_SCANCODE_ESCAPE, SDLK_ESCAPE }, { "tab", SDL_SCANCODE_TAB, SDLK_TAB },
    { "backspace", SDL_SCANCODE_BACKSPACE, SDLK_BACKSPACE }, { "left", SDL_SCANCODE_LEFT, SDLK_LEFT },
    { "right", SDL_SCANCODE_RIGHT, SDLK_RIGHT }, { "up", SDL_SCANCODE_UP, SDLK_UP }, { "down", SDL_SCANCODE_DOWN, SDLK_DOWN },
    { "pgup", SDL_SCANCODE_PAGEUP, SDLK_PAGEUP }, { "pgdn", SDL_SCANCODE_PAGEDOWN, SDLK_PAGEDOWN },
    { "home", SDL_SCANCODE_HOME, SDLK_HOME }, { "end", SDL_SCANCODE_END, SDLK_END },
    { "insert", SDL_SCANCODE_INSERT, SDLK_INSERT }, { "delete", SDL_SCANCODE_DELETE, SDLK_DELETE },
    { "rctrl", SDL_SCANCODE_RCTRL, SDLK_RCTRL }, { "ralt", SDL_SCANCODE_RALT, SDLK_RALT },
};

static int key_lookup(const char *n, int *sc, int *sym)
{
    if (n[0] >= 'a' && n[0] <= 'z' && !n[1]) { *sc = SDL_SCANCODE_A + (n[0] - 'a'); *sym = n[0]; return 1; }
    if (n[0] >= '1' && n[0] <= '9' && !n[1]) { *sc = SDL_SCANCODE_1 + (n[0] - '1'); *sym = n[0]; return 1; }
    if (n[0] == '0' && !n[1]) { *sc = SDL_SCANCODE_0; *sym = '0'; return 1; }
    if (n[0] == 'f' && n[1] >= '1' && n[1] <= '9') { int k = atoi(n + 1); if (k >= 1 && k <= 12) { *sc = SDL_SCANCODE_F1 + k - 1; *sym = SDLK_F1 + k - 1; return 1; } }
    for (unsigned i = 0; i < sizeof keys / sizeof keys[0]; i++)
        if (!strcmp(n, keys[i].n)) { *sc = keys[i].sc; *sym = keys[i].sym; return 1; }
    return 0;
}

static void ev_key(Uint32 type, int sc, int sym)
{
    SDL_Event e; memset(&e, 0, sizeof e);
    e.type = type; e.key.keysym.scancode = (SDL_Scancode)sc; e.key.keysym.sym = sym;
    kgsdl_push(&e);
}

static void ev_button(Uint32 type, int x, int y)
{
    SDL_Event e; memset(&e, 0, sizeof e);
    e.type = type; e.button.button = SDL_BUTTON_LEFT; e.button.x = x; e.button.y = y;
    kgsdl_push(&e);
}

static void command(char *line)
{
    char a[64] = "", b[64] = "";
    int x0, y0, x1, y1, n;
    if (sscanf(line, "%63s", a) != 1 || a[0] == '#') return;
    if (!strcmp(a, "wait") && sscanf(line, "%*s %d", &n) == 1) resume_at = frame + (uint32_t)n;
    else if (!strcmp(a, "load") && sscanf(line, "%*s %63s", b) == 1)
    {
        /* relative to the scenario's directory (ft2-clone changes the current one) */
        static char path[256];
        const char *sl = strrchr(kg_scen_path, '/');
        if (b[0] != '/' && sl) snprintf(path, sizeof path, "%.*s/%s", (int)(sl - kg_scen_path), kg_scen_path, b);
        else snprintf(path, sizeof path, "%s", b);
        editor.loadMusicEvent = EVENT_LOADMUSIC_DISKOP;   /* as a Disk Op load: set up, not started */
        loadMusic(path);
    }
    else if (!strcmp(a, "cd") && sscanf(line, "%*s %63s", b) == 1)
    {
        if (chdir(b) == 0) editor.diskOpReadDir = true;   /* Disk Op: as a click on a directory */
        else printf("scen: cd %s failed\n", b);
    }
    else if (!strcmp(a, "parent")) diskOpGoParent();
    else if (!strcmp(a, "save") && sscanf(line, "%*s %63s", b) == 1)   /* the song as XM (.mod: MOD), as Disk Op */
    {
        size_t l = strlen(b);
        editor.moduleSaveMode = (l > 4 && !strcasecmp(b + l - 4, ".mod")) ? 0 : 1;
        saveMusic(b);
    }
    else if (!strcmp(a, "nibbles")) nibblesPlay();    /* the Play button of Nibbles */
    else if (!strcmp(a, "ptn") && sscanf(line, "%*s %63s", b) == 1)   /* pattern editor layouts (Config, Add / Sub) */
    {
        if (!strcmp(b, "frm")) cbConfigFramework();
        else if (!strcmp(b, "stretch")) cbConfigPattStretch();
        else if (!strcmp(b, "vol")) cbConfigShowVolCol();
        else if (!strcmp(b, "chnnums")) cbConfigChanNums();
        else if (!strcmp(b, "ch4")) rbConfigPatt4Chans();
        else if (!strcmp(b, "ch6")) rbConfigPatt6Chans();
        else if (!strcmp(b, "ch8")) rbConfigPatt8Chans();
        else if (!strcmp(b, "ch12")) rbConfigPatt12Chans();
        else if (!strcmp(b, "add")) pbAddChan();
        else if (!strcmp(b, "sub")) pbSubChan();
        else printf("scen: ptn %s?\n", b);
    }
    else if (!strcmp(a, "play")) startPlaying(PLAYMODE_SONG, 0);
    else if (!strcmp(a, "stop")) stopPlaying();
    else if (!strcmp(a, "key") && sscanf(line, "%*s %63s", b) == 1)
    {
        int sc, sym; char m[64] = "";
        if (!key_lookup(b, &sc, &sym)) { printf("scen: key %s?\n", b); return; }
        sscanf(line, "%*s %*s %63s", m);
        kgsdl_mods((uint16_t)((strstr(m, "shift") ? KMOD_LSHIFT : 0) | (strstr(m, "ctrl") ? KMOD_LCTRL : 0) | (strstr(m, "alt") ? KMOD_LALT : 0)));
        ev_key(SDL_KEYDOWN, sc, sym);
        key_up_sc = sc; key_up_sym = sym;
        resume_at = frame + 1;
    }
    else if (!strcmp(a, "move") && sscanf(line, "%*s %d %d", &x0, &y0) == 2) { mx = x0; my = y0; kgsdl_mouse(mx, my, 0); }
    else if (!strcmp(a, "text"))   /* the rest of the line as typed text (UTF-8: one event a character) */
    {
        const char *t = strstr(line, "text") + 4;
        if (*t == ' ') t++;
        while (*t && *t != '\n' && *t != '\r')
        {
            SDL_Event e; memset(&e, 0, sizeof e);
            e.type = SDL_TEXTINPUT;
            int k = 0;
            do e.text.text[k++] = *t++; while ((*t & 0xC0) == 0x80 && k < 4);
            kgsdl_push(&e);
        }
    }
    else if (!strcmp(a, "click") && sscanf(line, "%*s %d %d", &x0, &y0) == 2)
    {
        mx = x0; my = y0; kgsdl_mouse(mx, my, SDL_BUTTON_LMASK);
        ev_button(SDL_MOUSEBUTTONDOWN, mx, my);
        btn_up = 1; resume_at = frame + 1;
    }
    else if (!strcmp(a, "drag") && sscanf(line, "%*s %d %d %d %d %d", &x0, &y0, &x1, &y1, &n) == 5 && n > 0)
    {
        drag_x0 = x0; drag_y0 = y0; drag_x1 = x1; drag_y1 = y1; drag_n = n; drag_i = 0;
        mx = x0; my = y0; kgsdl_mouse(mx, my, SDL_BUTTON_LMASK);
        ev_button(SDL_MOUSEBUTTONDOWN, mx, my);
        resume_at = frame + (uint32_t)n + 1;
    }
    else if (!strcmp(a, "show") && sscanf(line, "%*s %63s", b) == 1)
    {
        if (!strcmp(b, "smped")) showSampleEditor();
        else if (!strcmp(b, "insted")) showInstEditor();
        else if (!strcmp(b, "diskop")) showDiskOpScreen();
        else if (!strcmp(b, "patted")) {   /* back to the pattern editor (the Exit buttons; hide* left it unshown) */
            if (ui.sampleEditorShown) exitSampleEditor();
            if (ui.instEditorShown) exitInstEditor();
        }
        else if (!strcmp(b, "config")) showConfigScreen();
        else if (!strcmp(b, "about")) showAboutScreen();
        else if (!strcmp(b, "nibbles")) showNibblesScreen();
        else if (!strcmp(b, "extpat")) togglePatternEditorExtended();   /* the extended pattern editor on / off */
        else printf("scen: show %s?\n", b);
    }
    else if (!strcmp(a, "instr") && sscanf(line, "%*s %d", &n) == 1)
    {
        editor.curInstr = (uint8_t)n; editor.curSmp = 0;
        updateNewInstrument();
    }
    else if (!strcmp(a, "interp") && sscanf(line, "%*s %d", &n) == 1)
    {   /* 0 none, 2 linear (ft2_mix.h); the reference WAV is compared with linear */
        config.interpolation = (uint8_t)n;
        audioSetInterpolationType((uint8_t)n);
    }
    else if (!strcmp(a, "midi"))   /* the rest of the line: MIDI bytes in hex (the USB keyboard), e.g. midi 90 3c 64 */
    {
        const char *p = line + 4;
        unsigned v; int k;
        while (sscanf(p, "%x%n", &v, &k) == 1) { kg_midi_inject((uint8_t)v); p += k; }
    }
    else if (!strcmp(a, "notes") && sscanf(line, "%*s %d", &n) == 1)   /* rows 0..n-1: the first note of each (/ch if not 0) */
    {
        printf("notes:");
        const note_t *p = pattern[editor.editPattern];
        for (int r = 0; r < n && r < patternNumRows[editor.editPattern]; r++)
        {
            int c = 0;
            while (p && c < song.numChannels - 1 && p[r * MAX_CHANNELS + c].note == 0) c++;
            const int v = p ? p[r * MAX_CHANNELS + c].note : 0;
            if (v && c) printf(" %d/%d", v, c); else printf(" %d", v);
        }
        printf("\n");
    }
    else if (!strcmp(a, "mem")) printf("mem: heap %u KB\n", (unsigned)(kg_heap_used() / 1024));
    else if (!strcmp(a, "mark") && sscanf(line, "%*s %d", &n) == 1) kg_mark((uint32_t)n);
    else if (!strcmp(a, "shot") && sscanf(line, "%*s %63s", b) == 1) kg_shot(b);
    else if (!strcmp(a, "quit")) kg_exit(0);
    else printf("scen: %s?\n", line);
}

void kg_frame_hook(void)
{
    frame++;
    kg_audio_poll();
    kg_midi_poll();
    kg_scopes_poll();
    kg_wfail_poll();

    if (key_up_sc >= 0 && frame >= resume_at) { ev_key(SDL_KEYUP, key_up_sc, key_up_sym); key_up_sc = -1; kgsdl_mods(0); }
    if (btn_up && frame >= resume_at) { kgsdl_mouse(mx, my, 0); ev_button(SDL_MOUSEBUTTONUP, mx, my); btn_up = 0; }
    if (drag_n)
    {
        drag_i++;
        mx = drag_x0 + (drag_x1 - drag_x0) * drag_i / drag_n;
        my = drag_y0 + (drag_y1 - drag_y0) * drag_i / drag_n;
        if (drag_i >= drag_n) { kgsdl_mouse(mx, my, 0); ev_button(SDL_MOUSEBUTTONUP, mx, my); drag_n = 0; }
        else kgsdl_mouse(mx, my, SDL_BUTTON_LMASK);
    }

    if (!kg_bench()) { kg_board_input(); return; }
    if (!scen)
    {
        scen = fopen(kg_scen_path, "r");
        if (!scen) { printf("scen: no %s\n", kg_scen_path); kg_exit(2); }
    }
    char line[160];
    while (frame >= resume_at && fgets(line, sizeof line, scen))
    {
        line[strcspn(line, "\r\n")] = 0;
        command(line);
    }
    if (frame >= resume_at && feof(scen)) kg_exit(0);
}
