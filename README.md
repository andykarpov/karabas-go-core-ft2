# FastTracker II core for Karabas Go / Mini / Mini G

Work in progress (phase Ф0: measurements). The plan, in Russian: [docs/PLAN.md](docs/PLAN.md).

[ft2-clone](https://github.com/8bitbubsy/ft2-clone) by Olav Sørensen on a VexRiscv soft CPU, with an RTL voice
engine for the sound. Nothing runs on a board yet.

## Licences

- This repository: BSD 3-Clause (LICENSE).
- ft2-clone (submodule `upstream/ft2-clone`): source code BSD 3-Clause, Copyright (c) 2016-2026 Olav Sørensen;
  big parts ported from the original FT2 source with permission. Its graphics are by
  Magnus "Vogue" Högdahl, CC BY-NC-SA 4.0 (except midiLogo.bmp and ft2AboutLogo.bmp, BSD 3-Clause): a build that contains them is non-commercial and shared under the same terms.
- Code taken from [karabas-go-core-player](https://github.com/xdemax/karabas-go-core-player) (MIT) keeps its notice: `LICENSE.player-MIT` (SPI master, SD driver). FatFs (ChaN, BSD-1-like licence in `src/fw/fatfs/ff.c`).
