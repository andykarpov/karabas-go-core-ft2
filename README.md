# FastTracker II core for Karabas Go / Mini / Mini G

[Русская версия](README.ru.md)

FastTracker II for the Karabas Go board family (Xilinx Spartan-6 XC6SLX25):
[ft2-clone](https://github.com/8bitbubsy/ft2-clone) by Olav Sørensen runs on a VexRiscv soft CPU (RV32IM, 75 MHz), and an RTL voice engine plays the sound. The engine has 64 voices with linear interpolation, volume ramps and loops. It is bit exact to a C model of the engine, and that model plays the same as the mixer of ft2-clone.

| Board | Video | Sound |
|---|---|---|
| Karabas Go | VGA | I2S DAC (PCM5102) |
| Karabas Mini | HDMI | HDMI, analog output (sigma-delta) |
| Karabas Mini G | HDMI | HDMI, I2S DAC (PCM5102) |

The core file `src/ft2.kg` is one file for all three boards (also attached to the GitHub releases).

Status: checked on Mini G (the editor, loading and saving on the SD card, playback, a USB MIDI keyboard). The Go and Mini builds have not been run on a board yet.

## Getting started

1. Copy `ft2.kg` to the root of the SD card of the board.
2. Put modules (XM, MOD, S3M, …), instruments and samples on a FAT card in the **SD2** slot: that card is the disk of FastTracker II (Disk Op).
3. Choose FastTracker II in the core menu. A USB mouse is needed (the wheel works), and a USB keyboard for editing.

The FastTracker II manual applies; ft2-clone's help (the Help button) is inside.

## Files

- Disk Op works on the SD2 card: folders, loading and saving modules, instruments, samples, patterns and tracks, Make dir, Rename and Delete (files). Saves are checked by reading them back. Cards partitioned MBR or GPT; if the card cannot be used, Disk Op says why.
- Long loads and saves show a progress window.
- **Save config** writes `FT2.CFG` (and `audiodev.ini`) to the root of the SD2 card, and ft2-clone reads it from there at start. A `FT2.CFG` from a PC works too.

## Sound

The voice engine plays at 48 kHz to HDMI and to the DAC of the board (Mini: the analog output). The line in of the board (the ADC) is not mixed in: it added a hum. The interpolation setting of ft2-clone changes only the scopes: the engine always uses linear interpolation.

After Play the song starts one or two ticks (up to ~40 ms) later than in ft2-clone on a PC. The CPU computes each tick one tick ahead.

## MIDI keyboard

A USB MIDI keyboard on the board is the MIDI input of ft2-clone ("USB MIDI" in Config → MIDI input). Notes play the current instrument, and in edit mode they are recorded with the velocity as the volume. The pitch bend and modulation wheels also work. The settings are in Config → Miscellaneous: enable, channel, transpose, velocity. The notes are not sent to the synth chip of the board.

## Keys and OSD

The keys are those of FastTracker II. OSD: **Reset**.

## What is not there

- WAV export (Disk Op → render to WAV): it says "not available" (it is on the list for later).
- Sampling from the audio input.
- Sinc and cubic interpolation of the sound (only the scopes use them).

## How the core works

- **The CPU.** ft2-clone runs on VexRiscv (16 KB 2-way caches) out of the SDRAM. The source is not changed: `src/tools/prep.py` copies it and applies small edits.
- **The SDL2 layer.** A subset of SDL2 is made for the board (`src/fw/sdl`, `src/fw/kgsdl.c`).
- **The video.** The 632 × 400 screen with a palette is kept in the SRAM. A hardware cursor and the OSD are drawn over it; the output is 640 × 480.
- **The sound.** The replayer tick runs in the interrupt of the voice engine (`src/rtl/ft2_voice.v`). The CPU computes it one tick ahead and gives it to the engine. The engine reads the samples from the SDRAM itself.
- **The design plan,** in Russian: [docs/PLAN.md](docs/PLAN.md).

## Building

- ISE 14.7: `make -C src minig` (or `go`, `mini`, `all`); the firmware ROM first with `make -C src rom`.
- The firmware needs the xPack RISC-V GCC (`src/fw/Makefile`).
- Benches:
  - the ISS: `src/sim/iss`;
  - Verilator: the SoC `src/sim/tb_rtl`, the voice engine against its model `src/sim/tb_voice`;
  - tests: `src/sim/test_midi.sh`, `test_sdwrite.sh`.
- The Go and Mini tops are made from the Mini G top by `src/tools/mktops.py`.

## Licences

- This repository: BSD 3-Clause (LICENSE).
- ft2-clone (submodule `upstream/ft2-clone`):
  - source code BSD 3-Clause, Copyright (c) 2016-2026 Olav Sørensen; big parts ported from the original FT2 source with permission;
  - its graphics are by Magnus "Vogue" Högdahl, CC BY-NC-SA 4.0 (except midiLogo.bmp and ft2AboutLogo.bmp, BSD 3-Clause). The core file contains them, so it is non-commercial and shared under the same terms.
- Code taken from [karabas-go-core-player](https://github.com/xdemax/karabas-go-core-player) (MIT) keeps its notice: `LICENSE.player-MIT` (SPI master, SD driver).
- FatFs: ChaN, a BSD-1-like licence in `src/fw/fatfs/ff.c`.
