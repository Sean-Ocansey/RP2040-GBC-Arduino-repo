# RP2040_GBC

**A Game Boy and Game Boy Color emulator for the RP2040, built in the Arduino IDE, with its own
handheld PCB.**

![The RP2040 GBC Console PCB](hardware/RP2040-GBC-Console/images/console-revised-front.png)

RP2040_GBC is an Arduino port of [peterk268/RP2040-GBC](https://github.com/peterk268/RP2040-GBC),
itself a Game Boy Color fork of the [Pico-GB](https://github.com/YouMakeTech/Pico-GB) and
[RP2040-GB](https://github.com/deltabeard/RP2040-GB) projects, all built on the
[Peanut-GB](https://github.com/deltabeard/Peanut-GB) emulator core. It runs on the **RP2040 GBC
Console** PCB, whose design files are in [`hardware/`](hardware), or on a **stock 2 MB Raspberry Pi
Pico** with an ILI9225 SPI LCD, a micro-SD card for ROMs and saves, and a MAX98357A I2S amplifier
for sound.

| Release | Status | What it adds |
|---|---|---|
| **v13** | Latest release: saves, autosave, colours and 2 MB games confirmed on hardware; sound and clock not yet tested | Saves fixed for MBC3 and MBC5 games (Pokémon Red, Blue and Yellow among them), autosave, safer save files, games' own SELECT combinations (A + B + SELECT + START) reach the game, SD card listing over serial |
| **v12** | Superseded by v13 | Correct Game Boy Color colours (fixes a blue cast in every GBC game), a colour mode with the original GBC screen's look, palette-table fixes |
| **v11** | Superseded by v12 | ROM space sized to the flash chip (2 MB games on a 4 MB chip), cartridge clock, faster loading |
| **v10** | Superseded by v11 | Sound (all four Game Boy channels, 44.1 kHz stereo over I2S) |
| **v9** | Last release without sound | Dedicated save / fast-forward / exit buttons; no sound |

The full history, including the root cause of every bug fixed during the port, is in
[CHANGELOG.md](CHANGELOG.md).

## Features

- Runs original Game Boy and Game Boy Color games (Peanut-GB with full Color support).
- Original Game Boy games run at full speed at 276 MHz (78 fps measured with the limiter off).
- ROM menu on screen: pick a game from the SD card and it is copied into flash and run from there.
- ROM space set by the flash chip, detected at boot: 1 MB ROMs on a stock 2 MB Pico, 2 MB games
  such as Pokémon Gold, Silver and Crystal on a 4 MB chip (v11).
- Battery saves kept on the SD card as `<title>.sav`, written automatically shortly after the game
  saves (v13), with the cartridge clock for games that have one (v11).
- Both cores used: core 0 emulates, core 1 drives the display.
- Sound through a MAX98357A, paced by the audio clock (v10).
- Game Boy Color games in exactly the colours the game sets, or with the softer look of the
  original GBC screen (v12). Original Game Boy games get the palette a Game Boy Color would give
  them, or one of 13 manual palettes.
- Fast-forward and PWM backlight control.
- USB serial diagnostics: frame rate and clock report, and an emulated-CPU state dump.

## Quick start

1. Download a UF2 from [Releases](../../releases): every release has its
   `RP2040_GBC-<version>-276MHz.uf2` under **Assets**, built and attached automatically when the
   release is published. The latest is v13; v9 is the last build without sound.
2. Hold **BOOTSEL**, plug the Pico into USB, and copy the UF2 onto the **RPI-RP2** drive.
3. Format a micro-SD card as **FAT32** and put your own `.gb` / `.gbc` ROMs in its **root** folder.

No ROMs are included. Use only games you own.

## Hardware

The **RP2040 GBC Console** PCB puts everything on one 97.5 × 38.5 mm board: RP2040, 2 MB flash,
2.0" ILI9225 screen, micro-SD, MAX98357A amplifier, USB-C and battery charging. Its schematic,
Gerbers and EasyEDA source are in [`hardware/`](hardware). Read
[hardware/README.md](hardware/README.md) before building one: it covers the battery charger's
voltage, the D-pad wiring of the current layouts and the flash speed.

To build one from parts instead:

| Part | Notes |
|---|---|
| Raspberry Pi Pico (RP2040, 2 MB flash) | Stock board; larger flash raises the ROM size limit |
| ILI9225 176×220 SPI display | 2.2" modules usually include a micro-SD slot |
| micro-SD card | FAT32, ROMs in the root folder |
| 8 push buttons, plus 3 optional | Each switches its GPIO to GND (internal pull-ups) |
| MAX98357A I2S amplifier and speaker | Needed for sound (v10); gain set by its GAIN pin |

### Wiring

The D-pad pins below are the firmware defaults, which match the console's May 2023 layout. Consoles
made from the Gerbers in `hardware/` wire the D-pad as UP GP2, DOWN GP3, LEFT GP4, RIGHT GP5; see
[hardware/README.md](hardware/README.md#firmware-settings-for-these-boards).

| Button | GPIO | | Display (ILI9225) | GPIO | | SD card | GPIO |
|---|---|---|---|---|---|---|---|
| UP | GP3 | | CS | GP17 | | MISO (SPI1 RX) | GP12 |
| DOWN | GP5 | | CLK (SPI0 SCK) | GP18 | | CS | GP13 |
| LEFT | GP4 | | SDI (SPI0 TX) | GP19 | | SCK | GP14 |
| RIGHT | GP2 | | RS / DC | GP20 | | MOSI (SPI1 TX) | GP15 |
| A | GP6 | | RST | GP21 | | | |
| B | GP7 | | LED (backlight, PWM) | GP22 | | **Audio (MAX98357A)** | **GPIO** |
| SELECT | GP8 | | | | | DIN | GP26 |
| START | GP9 | | | | | BCLK | GP27 |
| X (save, optional) | GP10 | | | | | LRC | GP28 |
| Y (fast-forward, optional) | GP11 | | | | | | |
| USER (exit, optional) | GP1 | | | | | | |

## Building from source

1. In the Arduino IDE, open **File → Preferences** and add this to *Additional boards manager URLs*:
   ```
   https://github.com/earlephilhower/arduino-pico/releases/download/global/package_rp2040_index.json
   ```
2. In **Tools → Board → Boards Manager**, install **Raspberry Pi Pico/RP2040/RP2350** by
   Earle F. Philhower, III. Releases are built with version 6.0.0.
3. Set the **Tools** menu:

   | Setting | Value | Why |
   |---|---|---|
   | Board | Raspberry Pi Pico | |
   | Flash Size | **2MB (no FS)** | The ROM is staged where the filesystem would otherwise go |
   | CPU Speed | **276 MHz (Overclock)** | Needed for full speed; use 250 MHz if your board is unstable |
   | Optimize | Optimize More (-O2) | |
   | Debug Port | **Disabled** | GP1 is used by the USER button |

4. Open `RP2040_GBC/RP2040_GBC.ino` and click **Upload**. Hold BOOTSEL for the first upload.

This needs the **Earle Philhower arduino-pico core**. The Arduino Mbed OS RP2040 core is not
supported: it has no second-core `setup1()`/`loop1()` support and doesn't expose the Pico SDK
hardware APIs the emulator relies on.

### Release builds

Publishing a release on GitHub runs the **Release UF2** workflow
([`.github/workflows/release-uf2.yml`](.github/workflows/release-uf2.yml)). It builds the tagged
source with the settings above (core 6.0.0, 276 MHz) using arduino-cli and attaches
`RP2040_GBC-<tag>-276MHz.uf2` to the release, usually within a few minutes. A UF2 already attached
under that name is left as it is. To add a UF2 to an existing release, open the **Actions** tab,
choose **Release UF2 → Run workflow** and enter the release's tag.

Version numbers go up only with releases. Builds made for testing before a release are labelled
`vN-test1`, `vN-test2` and so on in `FW_VERSION` (shown at boot), and the release itself is plain
`vN`, matching its tag and UF2 name. v10 never had a release of its own, so the releases run v9,
v11, v12, v13.

## Controls

**ROM menu**

| Input | Action |
|---|---|
| UP / DOWN | Move the highlight |
| LEFT / RIGHT | Previous / next page (22 ROMs per page) |
| A or B | Copy the highlighted ROM to flash and start it |
| START | Restart the ROM already in flash, without copying |

**In game**, the D-pad, A, B, SELECT and START are the Game Boy's buttons. A hotkey is SELECT
plus one other button, and it acts when you let go (v13). SELECT held with two or more other
buttons does nothing here and goes to the game, so games' own combinations work, such as
A + B + SELECT + START: the soft reset in many games and the save menu in Link's Awakening. The
dedicated buttons do the same jobs as soon as they are pressed, and the two are OR'ed, so the
combinations always work.

| Action | Combination | Dedicated button |
|---|---|---|
| Write the game's save to the SD card now (it also happens automatically) | SELECT + B | X |
| Toggle fast-forward | SELECT + A | Y |
| Save, then return to the ROM menu | SELECT + START | USER |
| Previous / next manual palette (original Game Boy games) | SELECT + LEFT / RIGHT | |
| Exact colours / GBC screen look (Game Boy Color games) | SELECT + LEFT / RIGHT | |
| Backlight brighter / dimmer | SELECT + UP / DOWN | |

The colour mode starts as exact colours at power-on and then stays as you set it for every Game
Boy Color game until power-off. The serial monitor reports each palette or mode change.

X and Y here mean the buttons on GP10 and GP11. On the console PCB those switches are printed
Y_BTN and X_BTN respectively; [hardware/README.md](hardware/README.md#firmware-settings-for-these-boards)
shows how to swap them.

Hold **SELECT at power-on** to reboot into the USB bootloader for reflashing.

### Saves

Saving works like a cartridge's battery memory: use the game's own save, and the emulator copies
the game's save memory to the SD card as `<ROM title>.sav`, for example `POKEMON RED.sav`. It
stores what the game saved, not a save state: X copies the game's last save to the card, but
doesn't record where you are, so save in the game first. Each game decides where you carry on
from; Link's Awakening, for example, puts you back at the last doorway you came through.

- **Automatically**, about a second after the game stops writing to its save memory (v13). The
  file goes out in 2 KB pieces, one per frame, so the game doesn't pause. Some games also use their
  save memory as scratch space (Pokémon Red and Blue do whenever a Pokémon picture appears), so
  autosaves happen more often than the game saves; that does no harm.
- **At once** with X or SELECT + B, and on the way back to the menu with USER or SELECT + START.

Each save is written to `<title>.sav.tmp` first and then replaces `<title>.sav`, so switching off
mid-save keeps the previous save. Saves from v12 and earlier, named just `<ROM title>`, still load,
and are replaced by the `.sav` file the next time the game saves. Up to v12, MBC3 and MBC5 games
with more than one bank of save memory (Pokémon Red, Blue and Yellow among them) lost their saves,
and the files they left are unusable: save again in the game. The serial monitor shows each load
and save, and `d` lists the files on the card.

### Serial monitor

USB serial at 115200 baud. Set the line ending to **No line ending**, because Enter is read as START.

| Key | Action |
|---|---|
| `b` | Report frame rate, CPU clock, display SPI clock, pacing and firmware version. With sound on, also audio time per frame: *gen* is synthesis time, *wait* is spare time |
| `p` | Dump the emulated CPU and IO registers, Game Boy Color state and the code bytes around PC |
| `l` | Frame limiter on/off (builds without sound) |
| `f` | Toggle fast-forward |
| `d` | List the files on the SD card with their sizes; works in the ROM menu too |
| `s` | Save to the SD card now, like X |
| `q` | Return to the menu without saving |
| `8` `2` `4` `6`, `z`, `x` | Press UP, DOWN, LEFT, RIGHT, A, B |

## Configuration

| Setting | File | Default | Notes |
|---|---|---|---|
| `ENABLE_SOUND` | `gb_config.h` | `1` (since v10) | `0` builds without sound and uses the 59.73 Hz frame limiter |
| `GPIO_*` pin numbers | `game.cpp` | See wiring | Set `GPIO_X_SAVE`, `GPIO_Y_FFWD` or `GPIO_USER_EXIT` to `-1` if your board uses that pin for something else |
| `FLASH_TARGET_OFFSET` | `game.cpp` | 1 MB | Where in flash the ROM is staged; the ROM space runs from there to the end of the chip |
| `FLASH_DEFAULT_BYTES` | `game.cpp` | 2 MB | Flash size assumed when the chip's ID isn't recognised |
| `GB_CGB_COLOUR_DEFAULT` | `gb_config.h` | `GB_CGB_COLOUR_EXACT` | Colour mode for Game Boy Color games at power-on; `GB_CGB_COLOUR_GBC_LCD` starts with the GBC screen look |
| `AUTOSAVE_QUIET_FRAMES` | `game.cpp` | `60` | Frames (about a second) the game must leave its save memory alone before an autosave; `0` turns autosave off |
| `FW_VERSION` | `game.cpp` | `"v13"` | Shown at boot and on the `b` line |

### ROM size and flash layout

The selected ROM is copied from the SD card into flash at a **1 MB offset** and executed in place.
At boot the firmware reads the flash chip's JEDEC ID to find its size, and the ROM space runs from
1 MB to the end of the chip:

| Flash chip | ROM space | Largest Game Boy ROM that fits |
|---|---|---|
| 2 MB (stock Pico) | 1 MB | 1 MB |
| 4 MB | 3 MB | 2 MB, such as Pokémon Gold, Silver and Crystal |
| 8 MB | 7 MB | 4 MB |
| 16 MB | 15 MB | 8 MB, the largest Game Boy ROM size |

Game Boy ROMs come in power-of-two sizes, hence the last column. Larger ROMs are refused with a
message, because writing them would run past the end of the chip and overwrite the firmware. One
build works on every size: keep **Flash Size** on **2MB (no FS)**, which doesn't limit the ROM
space. If the chip's ID isn't recognised, the firmware assumes 2 MB. The serial line printed when
a ROM loads shows the detected size and the chip's ID.

## Performance

Measured on a stock Pico during development:

| Build | CPU | Display SPI | Frame rate |
|---|---|---|---|
| v2 | 250 MHz | 24 MHz | 46–47 fps |
| v3 (hot code moved to RAM) | 250 MHz | 24 MHz | 47 fps |
| v4 (display clock fixed) | 250 MHz | 41.7 MHz | 58.8 fps (limiter on) |
| v4 | 276 MHz | 46 MHz | 78.1 fps (limiter off) |

The Game Boy runs at 59.73 fps. Game Boy Color games that switch the CPU into double-speed mode
need roughly twice the emulation work per frame: *The Legend of Zelda: Oracle of Ages* runs at
41–43 fps (about 70% speed) at 276 MHz.

## Known limitations

- Double-speed Game Boy Color games run below full speed, and with sound on their audio has gaps.
- The flash chip sets the largest ROM: 1 MB on a stock 2 MB Pico (see
  [ROM size and flash layout](#rom-size-and-flash-layout)).
- The cartridge clock pauses while the console is off or in the menu, because the board has no
  battery-backed clock.
- Parts run above their ratings at 276 MHz: the flash at 138 MHz and the ILI9225 at 46 MHz SPI. A
  Pico's flash is rated 133 MHz, and the console PCB's GD25Q16C 104 MHz. Both work on the
  development board. If you see glitches or crashes, use 250 MHz; on the console PCB you can also
  slow the flash, as described in [hardware/README.md](hardware/README.md#firmware-settings-for-these-boards).
- Sound (v10 onwards) and the cartridge clock (v11) have not yet been verified on hardware, and
  there is no software volume control.
- Cartridges with more than 32 KB of save memory (rare) keep only the first 32 KB.
- ROMs are read from the SD card's root folder only.

## How it works

```mermaid
flowchart LR
    SD["micro-SD (FAT32)"] -->|"ROM copied in 4 KB sectors"| FL["Flash, 1 MB offset"]
    FL -->|"XIP reads"| C0["Core 0: Peanut-GB"]
    C0 <-->|"battery saves"| SD
    BTN["Buttons"] --> C0
    C0 -->|"scanlines via rp2040.fifo"| C1["Core 1: line renderer"]
    C1 -->|"SPI0"| LCD["ILI9225 LCD"]
    C0 -->|"minigb_apu samples, I2S"| AMP["MAX98357A"]
```

- **C core, C++ sketch.** The emulator is compiled as C in one file (`gb_core.c`). The sketch
  sees only its declarations, through an `extern "C"` bridge (`gb_core.h`). `gb_config.h` holds
  the feature switches that both sides must agree on, because they change the layout of the
  emulator's main structure.
- **Code lives in `game.cpp`.** The Arduino IDE inserts its own function prototypes into `.ino`
  files, and that broke the `extern "C"` glue, so the `.ino` is only a stub.
- **Second core.** arduino-pico starts core 1 itself and runs `loop1()`. The cores talk through
  `rp2040.fifo`, because the hardware FIFO is reserved by the core. Core 1 has its own 8 KB stack.
- **Flash programming.** Each 64 KB block is erased with one command when the copy reaches it,
  then written 4 KB at a time, with core 1 parked (`rp2040.idleOtherCore()`) and interrupts off
  for each operation. The SD reads in between run normally.
- **Speed.** The CPU core, memory access, line rendering, display path and sound synthesis run from
  RAM, leaving the flash cache to ROM data. The peripheral clock follows the CPU clock, as in the
  original firmware, so the display SPI isn't capped at 24 MHz.
- **Pacing.** With sound on, writing audio blocks while the I2S buffers are full, which holds the
  emulator to real time. Without sound, a frame limiter does the same job.

## Repository layout

```
.
├── .github/workflows/     release-uf2.yml: builds the UF2 and attaches it to each release
├── RP2040_GBC/            Arduino sketch: open RP2040_GBC.ino
│   ├── RP2040_GBC.ino     Stub required by the Arduino IDE
│   ├── game.cpp           Setup, ROM menu, frame loop, hotkeys, hardware glue
│   ├── gb_config.h        Feature switches shared by the C and C++ sides
│   ├── gb_core.c/.h       Emulator compiled as C, and the C++ bridge
│   ├── peanut_gb.h        Peanut-GB emulator core
│   ├── gbcolors.h         Colour palettes for original Game Boy games
│   ├── minigb_apu.c/.h    Sound emulation
│   ├── mk_ili9225.c/.h    ILI9225 display driver
│   └── hedley.h           Compiler macro helpers
├── hardware/              PCB design files
│   ├── RP2040-GBC-Console/   Schematic, Gerbers and EasyEDA source for the console
│   └── RP2040-Multi-PCB/     Gerbers and EasyEDA source for the Multi-PCB rev 5
├── licenses/              Licence texts that third-party code refers to
├── CHANGELOG.md
├── LICENSE
└── THIRD_PARTY_NOTICES.md
```

## Roadmap

- Verify sound and the cartridge clock on hardware, and add a volume control.
- Speed up double-speed Game Boy Color games.
- A firmware option to select the console PCB layout, so the D-pad pins don't need editing.
- Move to an ST7789 display: a 1.9" 170×320 panel fits the 160×144 picture at 1:1.

## Credits and licence

The code written for this port is released under the [MIT licence](LICENSE). The emulator, sound
and display code come from other projects and keep their own licences (MIT, 0BSD and CC0), as
listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

The RP2040 GBC Console and Multi-PCB hardware is designed by
[Sean Ocansey](https://github.com/Sean-Ocansey).

Thanks to Mahyar Koshkouei (Peanut-GB, RP2040-GB, ILI9225 driver), Alex Baines (minigb_apu),
Vincent Mistler / YouMakeTech (Pico-GB), peterk268 (RP2040-GBC) and Earle F. Philhower, III
(arduino-pico).

Use at your own risk. Overclocking and running parts beyond their ratings can shorten their life.
