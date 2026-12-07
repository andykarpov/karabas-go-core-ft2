#!/usr/bin/env python3
"""Copy ft2-clone (upstream/ft2-clone/src) into the build tree and apply the karabas edits.

Every edit names one exact piece of upstream text; it must occur exactly once, or prep fails (so an upstream
change is noticed, not silently skipped). The edited files keep their names; each edit is marked karabas:.
usage: prep.py <upstream src dir> <out dir>
"""
import os, shutil, sys

EDITS = {
    "ft2_main.c": [
        # no float mixer on the board: the sinc tables (~500 M instructions of soft double at start) are not built
        ("if (!setupExecutablePath() || !loadBMPs() || !setupWindowedSincTables())",
         "if (!setupExecutablePath() || !loadBMPs()) // karabas: no setupWindowedSincTables (the RTL mixer interpolates)"),
    ],
    # the frame hook (scenario / board input, the replayer ticks, the scopes: no threads on the board), and the
    # frame buffer where the video hardware reads it
    "ft2_video.c": [
        # the hook once per shown frame: at the end of flipFrame, so the modal loops (okBox, inputBox, quitBox,
        # sample editor ranges) get it too, not only the main loop (else a dialog on the board takes no keys /
        # mouse and the replayer stops)
        ("\teditor.framesPassed++;\n",
         "\tkg_frame_hook(); // karabas:\n\teditor.framesPassed++;\n"),
        ("video.frameBuffer = (uint32_t *)malloc(SCREEN_W * SCREEN_H * sizeof (uint32_t));",
         "video.frameBuffer = kg_fb_alloc(SCREEN_W * SCREEN_H * sizeof (uint32_t)); // karabas:"),
        # the pattern editor drawn into a shadow in the SDRAM and copied in one pass (kg_pat.c: no flicker)
        ("\t\tif (ui.patternEditorShown)\n\t\t\twritePattern(editor.row, editor.editPattern);\n",
         "\t\tif (ui.patternEditorShown)\n\t\t{ // karabas: kg_pat.c\n\t\t\tkg_pat_begin();\n"
         "\t\t\twritePattern(editor.row, editor.editPattern);\n\t\t\tkg_pat_end();\n\t\t}\n"),
    ],
    # WAV export: the float mixer of ft2-clone in software (no FPU, the board mixes in RTL): a song would take tens
    # of minutes with the screen frozen; refused with a message
    "ft2_wav_renderer.c": [
        ("void pbWavRender(void)\n{\n",
         "void pbWavRender(void)\n{\n"
         "\tokBox(0, \"System message\", \"WAV export is not available on this board.\", NULL); return; // karabas\n"),
    ],
    # the "threads" of ft2-clone (load / save) run in the main loop here: okBoxThreadSafe would wait for the main
    # loop to show its box forever (a save error hung the board); show it at once
    "ft2_sysreqs.c": [
        # a message of ft2-clone itself: the one of a failed file write (syscalls.c) is not shown on top of it
        ("int16_t okBox(int16_t type, const char *headline, const char *text, void (*checkBoxCallback)(void))\n{\n",
         "int16_t okBox(int16_t type, const char *headline, const char *text, void (*checkBoxCallback)(void))\n{\n"
         "\tkg_wfail_pending = 0; // karabas: syscalls.c\n\tkg_busy_hide(); // karabas: the progress window (kg_busy.c) off\n"),
        ("int16_t okBoxThreadSafe(int16_t type, const char *headline, const char *text, void (*checkBoxCallback)(void))\n{\n",
         "int16_t okBoxThreadSafe(int16_t type, const char *headline, const char *text, void (*checkBoxCallback)(void))\n{\n"
         "\treturn okBox(type, headline, text, checkBoxCallback); // karabas: no threads\n"),
    ],
    # leaving the extended pattern editor: the paged area of kg_pat.c shrinks before the top screens are drawn
    "ft2_pattern_ed.c": [
        ("void exitPatternEditorExtended(void)\n{\n",
         "void exitPatternEditorExtended(void)\n{\n\tkg_pat_raise(173); // karabas: kg_pat.c\n"),
    ],
    # the scopes are updated from the frame hook (kg_scopes_poll) instead of their own 64 Hz thread
    "scopes/ft2_scopes.c": [
        ("bool initScopes(void)\n{",
         "static int32_t kg_scope_stub(void *p) { (void)p; return true; } // karabas:\n"
         "void kg_scopes_poll(void) // karabas: called by the frame hook\n{\n"
         "\tstatic bool started;\n"
         "\tif (!started) { hpc_SetDurationInHz(&scopeHpc, SCOPE_HZ); hpc_ResetCounters(&scopeHpc); started = true; }\n"
         "\twhile (SDL_GetPerformanceCounter() >= scopeHpc.endTimeInt)\n\t{\n"
         "\t\teditor.scopeThreadBusy = true;\n\t\tupdateScopes();\n\t\teditor.scopeThreadBusy = false;\n"
         "\t\tscopeHpc.endTimeInt += scopeHpc.durationInt; // 64 Hz = 15625 us: no fraction with the us counter\n"
         "\t}\n}\n\nbool initScopes(void)\n{"),
        ("SDL_CreateThread(scopeThreadFunc, \"scope thread\", NULL);",
         "SDL_CreateThread(kg_scope_stub, \"scope thread\", NULL); // karabas:"),
    ],
    # the voice engine takes the voices (kg_drv.c updateVoices); the float voices stay for the host reference
    # the scope samples in fixed point (Ф2): kg_scope_fx.h replaces the float macros of ft2_scope_macros.h
    "scopes/ft2_scopedraw.c": [
        ('#include "ft2_scope_macros.h"\n',
         '#include "ft2_scope_macros.h"\n#include "kg_scope_fx.h" // karabas: the scope samples in fixed point\n'),
    ],
    "ft2_audio.c": [
        ("static voice_t voice[MAX_CHANNELS * 2];", "voice_t voice[MAX_CHANNELS * 2]; // karabas: not static (scope volume)"),
        ("void updateVoices(void)\n{", "void ft2_updateVoices(void) // karabas: renamed, kg_drv.c has updateVoices\n{"),
        # stopVoice() clears the voices directly (stop, song load, sample free, audio reset): the engine stops at once
        ("\tv = &voice[i];\n\tmemset(v, 0, sizeof (voice_t));\n\tv->panning = 128;\n\n\t// clear \"fade out\" voice too",
         "\tkg_stop_voice(i); // karabas: immediate, not at the tick boundary\n"
         "\tv = &voice[i];\n\tmemset(v, 0, sizeof (voice_t));\n\tv->panning = 128;\n\n\t// clear \"fade out\" voice too"),
        ("static void fillVisualsSyncBuffer(void)", "void fillVisualsSyncBuffer(void) // karabas: not static"),
        ("static void doChannelMixing(int32_t bufferPosition, int32_t samplesToMix)",
         "void doChannelMixing(int32_t bufferPosition, int32_t samplesToMix) // karabas: not static"),
    ],
    # the board has a hardware cursor (ft2_video): the default config uses ft2-clone's "Hardware mouse" path
    "ft2_config.c": [
        ("\tmemcpy(configBuffer, defConfigData, CONFIG_FILE_SIZE);\n\tloadConfigFromBuffer(true);\n",
         "\tmemcpy(configBuffer, defConfigData, CONFIG_FILE_SIZE);\n\tloadConfigFromBuffer(true);\n"
         "\tconfig.specialFlags2 |= HARDWARE_MOUSE; // karabas: the cursor overlay of the video\n"),
        # a FT2.CFG from a PC (the config on the card, Ф2) may ask for the software mouse: the board keeps its cursor
        ("\tsetMouseShape(config.mouseType);\n\tchangeLogoType(config.id_FastLogo);",
         "\tconfig.specialFlags2 |= HARDWARE_MOUSE; // karabas: the cursor overlay of the video, always\n"
         "\tsetMouseShape(config.mouseType);\n\tchangeLogoType(config.id_FastLogo);"),
        ("void cbSoftwareMouse(void)\n{\n\tconfig.specialFlags2 ^= HARDWARE_MOUSE;",
         "void cbSoftwareMouse(void)\n{\n\tconfig.specialFlags2 &= ~HARDWARE_MOUSE; // karabas: on again below, always\n"
         "\tconfig.specialFlags2 ^= HARDWARE_MOUSE;"),
    ],
    # sync queues of 256 ticks (4096 took 2.7 MB; our audio latency is one tick)
    # the sample data at an even address: 15 put every 16-bit sample at an odd one, and VexRiscv traps on each
    # misaligned access (kg_trap.c, ~250 clocks): a 6 MB module of 16-bit samples loaded in 19 s instead of 3
    # (delta2Samp), saves, scopes and the sample editor alike. 16: left 14 bytes (7 taps of 16 bit), right 16.
    "ft2_header.h": [
        ("#define SMP_DAT_OFFSET ((MAX_LEFT_TAPS*2)+1)",
         "#define SMP_DAT_OFFSET ((MAX_LEFT_TAPS*2)+2) // karabas: even (was +1: odd 16-bit samples trap on rv32)"),
    ],
    # Disk Op: an empty listing because the SD2 card is not mounted says why (kg_fs_why); before, the user saw
    # no folders and no files and no reason (a report of 2026-12-07)
    "ft2_diskop.c": [
        ("\t\t// access denied or out of memory - create parent directory link\n",
         "\t\t// access denied or out of memory - create parent directory link\n"
         "\t\tif (kg_fs_why() != NULL) okBoxThreadSafe(0, \"System message\", kg_fs_why(), NULL); // karabas: kg_fs.c\n"),
    ],
    "ft2_audio.h": [
        ("#define SYNC_QUEUE_LEN 4095", "#define SYNC_QUEUE_LEN 255 // karabas: was 4095"),
    ],
}


def main():
    src, out = sys.argv[1], sys.argv[2]
    if os.path.isdir(out):
        shutil.rmtree(out)
    shutil.copytree(src, out, ignore=shutil.ignore_patterns("rtmidi", "*.exe", "*.rc", "*.bat"))
    for name, edits in EDITS.items():
        path = os.path.join(out, name)
        with open(path, encoding="latin-1") as f:
            text = f.read()
        for old, new in edits:
            n = text.count(old)
            if n != 1:
                sys.exit(f"prep: {name}: expected 1 match, found {n}: {old[:60]!r}")
            text = text.replace(old, new)
        with open(path, "w", encoding="latin-1") as f:
            f.write(text)
    print(f"prep: {out} ({sum(len(e) for e in EDITS.values())} edits)")


if __name__ == "__main__":
    main()
