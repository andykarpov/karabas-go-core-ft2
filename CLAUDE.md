# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Overview

A FastTracker II core for the Karabas Go, Mini and Mini G boards (Xilinx Spartan-6 XC6SLX25, ISE 14.7, XST):
ft2-clone (8bitbubsy) on a VexRiscv SoC, the sound by an RTL voice engine. Docs, in Russian: `docs/PLAN.md`
(decisions, Ф0 measurements, phases). Follow the phases; record a changed decision in PLAN.md.

## Layout

- `upstream/ft2-clone`: submodule (BSD-3; its graphics are CC BY-NC-SA 4.0). Never edited: `src/tools/prep.py`
  copies `src/` into `build/ft2src` and applies the karabas edits (each must match exactly once, or prep fails).
- `src/fw/`: the port. `sdl/SDL2/*.h` + `kgsdl.c` = the SDL2 subset ft2-clone uses; `kg_plat.h` = the platform
  (host `kg_host.c`, ISS `kg_rv32.c` + `syscalls.c` + `crt0.S` + `link.ld`); `kg_pat.c` = the pattern editor in the hidden SRAM page (no flicker); `kg_scope_fx.h` = the scope macros in fixed point (after the original header); `kg_busy.c` = the progress window of long file operations; `kg_midi.c` + `compat/rtmidi/rtmidi_c.h` = the rtmidi of ft2-clone (HAS_MIDI): the USB MIDI keyboard (MIDI_IN of the SoC), `src/sim/test_midi.sh`; `kg_drv.c` = the replayer tick in the
  interrupt of the voice engine (Ф3: one tick ahead, COMMIT) and `updateVoices` -> its registers (`kg_vmix.h`); `kg_vmodel.c` = the C model of
  the voice engine, bit exact to the RTL (host, ISS and the RTL bench; WAV + SDRAM read statistics); `kg_scen.c` = the bench scenario (frame hook);
  `compat/kg_port.h` is included in front of every ft2-clone file. Files: `syscalls.c` -> the FAT of the SD2 card
  (`kg_fs.c` + `fatfs/` + `kg_diskio.c` + `kg_sd.c`, SPI of xdemax; writes since Ф2: CRC both ways + read back, `src/sim/test_sdwrite.sh` / `test_sdcut.sh`), else the file table of the sims.
  `make host | ref | rv32` (nice, -j 3) -> `build/{host,ref,rv32}`; `ref` = the original float mixer (reference WAV).
  Full newlib for rv32 (`NANO=0` default: nano memset is byte-wise, it took 69 % of the playback time).
- `src/sim/`: `iss` (RV32IM, cache + time model of core-doom / core-maximite, idle = vsync waits not counted as
  busy, frame statistics, file table in SDRAM, `--sd img` = SD card model `sdcard.h`, also in `tb_rtl`; Ф3: CSRs + the
  external interrupt, the voice engine model, `--wav` / `--vtrace` / `--vmem`), `prof.py` (flat profile of `--prof`), `f0.txt` (the Ф0 scenario),
  `run_f0.sh` (all Ф0 numbers, ~80 s; modules not in git).
- `src/tools/`: `prep.py`, `wavcmp.py` (model WAV vs reference: one gain, correlation, SNR).

## Rules of the core

The rules of the other karabas-go cores apply: standard video timing with syncs always present (640x480 frame,
DE height 480), `FT_CLK_OUT` about 8 MHz on Mini / Mini G, Go `FDC_*` outputs 0 when unused, Mini / Mini G drive
T3 (`FLASH_CS_N`) = 0, OSD switch index = item position unless `"index"`, an OSD value shows 10 characters at
most, FL slots 0..7 only, Verilog-2001 for XST, imported code marked `karabas:`. Code taken from xdemax's player
core (MIT) keeps its notice.

- **Ask the user before every check on the board** (and the HDMI capture). Ask before a firmware flash.
- One branch per phase of `docs/PLAN.md`, one PR at its end.
- Heavy builds: Mini G only while working on one feature, all boards for a release; map with cost table 2 first.
- Tests and sims run in seconds; longer runs only after asking. Builds with nice -n 19, -j 3.
- The host bench sets HOME to the scenario's directory: it never reads or writes the user's ft2-clone config.

## Memory

The Claude Code memory of this repo is shared with all karabas-go repos: `~/.claude/projects/<this project>/memory`
is a symlink to `../karabas-go-notes` (private repo `andykarpov/karabas-go-notes`). Its `MEMORY.md` is split by
repo; commit and push it after every memory change.
