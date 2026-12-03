# Third-party notices

The code written for this port (`game.cpp`, `gb_core.c`, `gb_core.h`, `gb_config.h` and
`RP2040_GBC.ino`) is released under the MIT licence in [LICENSE](LICENSE). The components below
come from other projects and keep their own licences. Their copyright and licence notices are
retained in the file headers.

| Component | Files | Copyright | Licence |
|---|---|---|---|
| [Peanut-GB](https://github.com/deltabeard/Peanut-GB) emulator core | `peanut_gb.h` | 2018–2023 Mahyar Koshkouei | MIT |
| Colour palettes from [Pico-GB](https://github.com/YouMakeTech/Pico-GB), based on Peanut-GB | `gbcolors.h` | 2022 Vincent Mistler; 2018 Mahyar Koshkouei | MIT |
| minigb_apu sound emulation, based on [MiniGBS](https://github.com/baines/MiniGBS) | `minigb_apu.c`, `minigb_apu.h` | 2017 Alex Baines; 2019 Mahyar Koshkouei | MIT, full text in [licenses/minigb_apu-LICENSE](licenses/minigb_apu-LICENSE) |
| ILI9225 display driver from [RP2040-GB](https://github.com/deltabeard/RP2040-GB) | `mk_ili9225.c`, `mk_ili9225.h` | 2019–2022 Mahyar Koshkouei | 0BSD |
| RP2040-GB `src/main.c`, the basis of `game.cpp` | `game.cpp` | 2022 Mahyar Koshkouei | 0BSD |
| Changes from Pico-GB and [peterk268/RP2040-GBC](https://github.com/peterk268/RP2040-GBC), carried into `game.cpp` | `game.cpp` | YouMakeTech; peterk268 | MIT, as declared in those repositories |
| [Hedley](https://nemequ.github.io/hedley) | `hedley.h` | Evan Nemerson | CC0-1.0 |

The minigb_apu source files say they are "released under the terms listed within the LICENSE
file"; that file is [licenses/minigb_apu-LICENSE](licenses/minigb_apu-LICENSE), copied unchanged
from the upstream repository.

## Build dependency (not included)

The sketch is built with the [arduino-pico](https://github.com/earlephilhower/arduino-pico) core
by Earle F. Philhower, III, which brings the Raspberry Pi Pico SDK and the Arduino SD, SPI and I2S
libraries. None of its code is in this repository; see that project for its licences.
