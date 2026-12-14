# Changelog

Newest first. Frame rates were measured on a stock 2 MB Raspberry Pi Pico with the serial `b`
command. The Game Boy runs at 59.73 fps.

## v13: Saves fixed, autosave (latest release)

Confirmed on hardware: Pokémon Red's save and Link's Awakening's save menu (A + B + SELECT +
START) both work, the saves are written to the SD card automatically, and they load again after a
power-off. The sound carried over from v10 and the cartridge clock from v11 are not yet confirmed.
The last test build showed "v14" at boot; it was renamed v13 for release, and the two differ only
in that version text.

- Fixed saves for MBC3 and MBC5 games with more than one bank of save memory: Pokémon Red, Blue
  and Yellow, and many Game Boy Color games. The emulator core wrote every save byte into the
  first 8 KB bank while reading from the right one, so the game found a scrambled save and started
  fresh. Writes now pick the bank the same way reads do, as in current upstream Peanut-GB
  (`peanut_gb.h`). MBC3 games with a clock (Pokémon Gold, Silver and Crystal) mostly escaped,
  because reading the clock happened to switch banking on. Save files that affected games wrote
  under v12 or earlier are unusable: save again in the game.
- Autosave. About a second after a game stops writing to its save memory, the save goes to the SD
  card in 2 KB pieces, one per frame, so the game doesn't pause. If the game writes again
  meanwhile, the half-written copy is dropped and saving starts over once it's quiet. A game that
  never leaves its save memory alone is saved every ~5 minutes. X, SELECT + B and exiting still
  save at once.
- Save files are now `<ROM title>.sav`, with characters FAT can't store replaced by `_`. Each save
  goes to `<title>.sav.tmp` and then replaces the `.sav` file, so a power cut mid-save keeps the
  previous save, and a complete `.tmp` left by a power cut during the swap is loaded. Saves from
  v12 and earlier (no extension) still load, and are removed once the game is saved under the new
  name.
- A game without a save starts with blank save memory, instead of whatever the previous game left
  there (two games with the same save layout could pick up each other's save).
- Save-memory accesses beyond the 32 KB buffer are ignored instead of overwriting other memory
  (cartridges with 64 or 128 KB of save RAM).
- SELECT hotkeys now act when the buttons are let go, and only when SELECT was held with exactly
  one other button. Up to v12 a hotkey acted as soon as its second button went down, so a game's
  own combination with SELECT never reached the game intact: A + B + SELECT + START (the soft
  reset in many games, and the save menu in Link's Awakening) exited to the ROM menu, and could
  also save and toggle fast-forward on the way. SELECT held with two or more other buttons now
  goes to the game and triggers nothing, whatever order they are pressed in. Every hotkey keeps
  its combination; the dedicated X, Y and USER buttons still act as soon as they are pressed.
- Serial: `d` lists the SD card's files and sizes, in the ROM menu too, and `s` saves at once. Load
  and save messages name the file and its size, and errors say what failed.
- Tested on the host with the firmware's own save code driving the real emulator core: save-memory
  banking for MBC1, MBC3 and MBC5; file names; loading with each fallback; autosave timing, the
  chunked writes, a change mid-autosave, X during an autosave, a full SD card, a power cut
  mid-autosave, and a game that never stops writing; the clock footer; switching games. Five
  deliberately broken versions of the code were each caught. The hotkeys were tested with
  frame-by-frame button sequences, including A + B + SELECT + START pressed in five different
  orders. The 24 earlier flash and ROM-loading checks still pass.

## v12: Correct colours

Confirmed on hardware: Game Boy Color games show the right colours, with no blue cast. The sound
carried over from v10 and the cartridge clock from v11 are not yet confirmed.

- Fixed the blue cast in every Game Boy Color game. The GBC stores each colour as 15-bit BGR555
  (red in the low bits). The emulator core swapped red and blue into RGB555, a layout meant for a
  PC window, but the ILI9225 reads RGB565. So red showed at half strength, red's lowest bit landed
  in green's top bit, and only blue was right: white came out pale cyan (`#7BFFFF`) and pure red
  dark olive. Colours are now converted to RGB565, and all 32,768 come out exact. Original Game Boy
  games were not affected: their palettes were already RGB565. The bug came from the upstream
  `peanut_gb.h` and was in every earlier version.
- New colour mode for Game Boy Color games. SELECT + RIGHT gives the softer look of the original
  GBC screen, using the widely used colour matrix from near's (byuu's) "Color emulation" article,
  scaled so white stays full white on this LCD. SELECT + LEFT goes back to exact colours. In
  original Game Boy games the same buttons still change palette. The mode starts as exact colours
  (`GB_CGB_COLOUR_DEFAULT` in `gb_config.h`) and lasts until power-off. Colours are converted only
  when a game writes a palette or the mode changes, so neither mode costs frame time.
- Palette table for original Game Boy games, checked against the Game Boy Color boot ROM's table as
  reproduced by SameBoy, for all 256 title checksums with every possible 4th letter:
  - Yakuman now gets its boot-ROM palette. A "Donkey Kong Land (Japan)" branch had made its line
    unreachable and given every other title with that checksum another palette.
  - When several titles share a checksum, the boot ROM also checks the 4th letter of the title. Now
    the firmware does too: a title whose letter isn't one the boot ROM lists gets the default
    palette, as an unknown game does. Before, the last branch caught it, so Rockman World, for
    example, got Kirby's Dream Land 2's palette.
  - The title is read into a zeroed buffer, so a title shorter than four characters no longer
    supplies a stray 4th letter.
  - Kept on purpose: unknown games still get the green DMG palette rather than the GBC's default;
    manual palette "B + Left" stays a Game Boy Pocket–style grey; and three games the boot ROM
    doesn't colour keep the palettes the original table gave them (Batman: The Animated Series,
    Mega Man V, Castlevania II).
  - Colour values: 50 of the table's 51 palette combinations match the boot ROM exactly; the other
    is that Pocket-style grey.
- SELECT + LEFT / RIGHT now print the new palette number or colour mode on the serial monitor.
- Releases: publishing a release now runs a GitHub Actions workflow
  (`.github/workflows/release-uf2.yml`) that builds the UF2 with the documented settings and
  attaches it to the release, so every release has a ready-to-flash file without a manual upload.
- Tested on the host with the real emulator core: both colour modes for all 32,768 colours; palette
  writes through the GBC palette registers, and switching modes in both directions; the palette
  table for all 16,640 checksum and letter combinations against the boot ROM's lookup. The 24 v11
  checks still pass.

## v11: Larger ROMs (pre-release)

Confirmed on hardware with a 4 MB flash chip: 2 MB games load and run. The cartridge clock, and
the sound carried over from v10, are not yet confirmed.

- The ROM space now follows the flash chip. At boot the firmware reads the chip's JEDEC ID, and the
  space runs from the 1 MB offset to the end of the chip: 1 MB on a 2 MB chip, 3 MB on a 4 MB chip
  (enough for 2 MB games such as Pokémon Gold, Silver and Crystal), 7 MB on an 8 MB chip. An
  unrecognised ID keeps 2 MB.
- One build covers every chip size, with Flash Size left on "2MB (no FS)". Recent Pico SDKs refuse
  flash writes beyond the configured flash size, but disassembly shows the core's precompiled
  flash routines are built with a 16 MB limit, so the menu setting doesn't restrict the ROM space.
- The size check, the "ROM too big" message and the serial loading line use the detected size. The
  loading line also shows the chip's JEDEC ID.
- Faster loading: each 64 KB block is erased with one block-erase command, instead of sixteen 4 KB
  sector erases. At typical datasheet timings that cuts the erase time by about three quarters
  (for a 2 MB ROM on a W25Q32JV, from about 23 s to about 5 s).
- Cartridge clock: games with an MBC3 timer (cartridge types 0Fh and 10h, such as Pokémon Gold,
  Silver and Crystal) now have a running clock, advanced once per second of real time. It is saved
  with the game, as a 9-byte footer after the cartridge RAM, and continues from there next time;
  it pauses while the console is off or in the menu. Saves from earlier versions load unchanged,
  with the clock starting from zero, and saves of games without a clock are unchanged.
- Fixed a one-byte stack overflow: a ROM title can be 16 characters plus its terminator, but the
  buffers holding it were 16 bytes. It affected original Game Boy games with 16-character titles.
- Tested on the host against a simulated flash chip and SD card: 24 checks covering detection for
  nine chip IDs, ROMs from 32 KB to 4 MB, and the clock footer. The simulation fails on any erase
  or write that touches the firmware, passes the end of the chip, lands on un-erased flash, or
  runs without core 1 parked and interrupts off.

## v10: Sound (pre-release, awaiting hardware test)

- Sound is on by default (`ENABLE_SOUND 1` in `gb_config.h`): all four Game Boy channels through
  minigb_apu, 44.1 kHz 16-bit stereo, over I2S to a MAX98357A (DIN GP26, BCLK GP27, LRC GP28).
- The audio output now paces emulation: writing samples blocks while the I2S buffers are full,
  as in the original firmware. The frame limiter is off in sound builds, because two timers would
  drift apart and cause periodic glitches. The serial `l` key explains this.
- I2S buffering raised to 6 × 256 samples, about 35 ms. The library default (6 × 64, about 9 ms)
  is shorter than one 16.7 ms frame, so any frame-time jitter would cause a dropout.
- The sound emulation's per-sample code runs from RAM.
- The `b` report adds audio time per frame: *gen* (synthesis) and *wait* (spare time spent
  blocked on I2S). A wait near zero means no headroom.
- Fast-forward mutes audio and runs uncapped.

## v9: Dedicated buttons (current stable baseline)

- Three optional buttons, active on press and OR'ed with the existing SELECT combinations:
  X (GP10) saves, Y (GP11) toggles fast-forward, USER (GP1) saves and returns to the menu.
- Each has a 200 ms lockout so contact bounce can't fire it twice. This matters most for the
  fast-forward toggle, where a bounce would switch it straight back off.
- A board without these buttons needs no change, because an unconnected pin reads as not pressed.
  If it uses one of the GPIOs for something else, set that pin to `-1`.
- The firmware version is printed at boot and on the `b` line.
- Corrected a code comment that said hotkeys act on release; they act on press.

## v8: Menu orientation

- The ROM menu, loading screen and error messages are drawn rotated 180° to match the game
  screen. The display driver gained a rotation mode for its rectangle, pixel, image and text
  drawing. It is switched on for the menu and off before the game takes over the screen, so the
  game's own drawing path is unchanged.
- Confirmed working on hardware.

## v7: Fix for The Legend of Zelda: Oracle of Ages freezing after the CAPCOM logo

- **Root cause:** with sound compiled out, reading the sound status register NR52 (0xFF26)
  returned the last value the game wrote. On real hardware its low four bits are read-only flags
  showing which channels are playing. Oracle of Ages switches off channel 3, then waits for bit 2
  to clear. It had written 0x8F, so the bit stayed set and the loop never ended. The v6 state dump
  showed the game stuck in that loop at 0x49C9–0x49D1.
- **Fix:** with sound off, NR52 reports every channel stopped. The table that masks the other
  sound registers was also indexed from 0xFF00 instead of 0xFF10, so those registers read back
  wrong too. That is fixed as well.
- The original firmware has sound on, so its audio emulation reports channel status correctly and
  never hit this. The port exposed it by building without sound.

## v6: Debug state dump

- New serial `p` command: emulated CPU registers, interrupt and display registers, ROM bank,
  Game Boy Color state (work RAM and video RAM banks, double speed, HDMA), and the code bytes
  around the program counter.

## v5: Full Game Boy Color work RAM

- **Root cause:** upstream cut the Color work RAM from 32 KB to 28 KB to save memory, with a
  comment to restore it on a bigger chip. Color games switch between eight 4 KB banks, so with
  28 KB, using the eighth bank read and wrote past the end of the array into video RAM.
- **Fix:** `WRAM_SIZE` restored to 0x8000 (32 KB). The port has RAM to spare. This alone did not
  fix Oracle of Ages; see v7.

## v4: Display SPI clock and frame limiter

- **Root cause of the ~47 fps limit:** arduino-pico leaves the peripheral clock on the 48 MHz
  USB clock, which caps SPI at 24 MHz. Sending a 160×144 frame at 24 MHz takes 15.4 ms of the
  16.7 ms frame time. The original firmware ran the peripheral clock from the CPU clock, which
  put its display SPI at about 44 MHz.
- **Fix:** the peripheral clock now follows the CPU clock. The true frequency is registered with
  the SDK, so the SD card's SPI speed is still calculated correctly. The display SPI runs at
  41.7 MHz at 250 MHz and 46 MHz at 276 MHz.
- Added a 59.73 Hz frame limiter, because with sound off nothing else paced the emulator.
  Fast-forward bypasses it, and the serial `l` key toggles it.
- The `b` report now shows the CPU clock, the display SPI clock and the limiter state.
- **Result:** 58.8 fps at 250 MHz (limiter on) and 78.1 fps at 276 MHz (limiter off), so 276 MHz
  became the recommended build.

## v3: Hot code moved to RAM

- The CPU core, memory access, line rendering, emulator callbacks and display write path run
  from RAM instead of flash.
- **Result:** 47 fps against 46–47 before, so fetching code from flash was not the bottleneck.
  The change was kept because it leaves the flash cache free for ROM data.
- Built at 250 MHz and 276 MHz.

## v2: Fix for freezing when a game is selected

- **Root cause:** when a sketch uses `setup1()`/`loop1()`, arduino-pico splits an 8 KB stack
  area into 4 KB per core, with core 1's stack directly below core 0's. The ROM menu kept a 5.6 KB
  filename table on core 0's stack, which overflowed into core 1's stack and killed core 1. When a
  game was selected, the flash copy called `rp2040.idleOtherCore()` and waited forever for core 1
  to respond. The original firmware only started core 1 after the menu, so it never hit this.
- **Fix:** the table is now a static variable, and `core1_separate_stack = true` gives core 1 its
  own 8 KB stack. The largest stack frame on the menu path is now 360 bytes; the table alone had
  been 5.6 KB.
- ROMs larger than 1 MB are refused with a message. Copying them would run past the end of a
  2 MB chip and overwrite the firmware.
- Loading progress shown on screen and over serial.
- **Result:** games load and run, at 46–47 fps.

## v1: First Arduino build for a 2 MB Pico

- Ported the integration layer (the original `src/main.c`) to the Earle Philhower arduino-pico
  core: `setup()` and `loop()`, core 1 through `loop1()` and `rp2040.fifo`, flash programming with
  `rp2040.idleOtherCore()`, the Arduino SD library on SPI1, and `Serial` in place of stdio.
- The emulator is compiled as C in one file (`gb_core.c`) behind an `extern "C"` bridge
  (`gb_core.h`). The feature switches live in `gb_config.h`, shared by both sides.
- The sketch code lives in `game.cpp`. In the `.ino`, the Arduino IDE's generated prototypes
  corrupted the `extern "C"` glue.
- ROM staged at a 1 MB offset, with Flash Size set to "2MB (no FS)". The first draft of the port
  assumed a 4 MB offset and a board with more flash.
- Button map: UP GP3, DOWN GP5, LEFT GP4, RIGHT GP2.
- Compiled with arduino-cli and arduino-pico 6.0.0.

## Pico SDK builds (before the Arduino port)

Rebuilds of the original peterk268/RP2040-GBC firmware with Pico SDK 1.5.1 and ARM GCC 13.2:

- `RP2040-GBC-remapped.uf2`: UP GP5, DOWN GP2, LEFT GP4, RIGHT GP3.
- `RP2040-GBC-buttons-v2.uf2`: UP GP3, DOWN GP5, LEFT GP4, RIGHT GP2. This mapping carried over
  to the Arduino port.
- In both, the ROM staging offset changed from a fixed 4 MB to the flash size minus 1 MB (1 MB on
  a 2 MB Pico). On a 2 MB chip the 4 MB offset is past the end of flash, and flash chips
  typically wrap such addresses back to the start, so the ROM copy could overwrite the firmware.
- Built at -O2: that firmware copies all its code into RAM at boot (`copy_to_ram`), and the -O3
  build overflowed RAM by about 5 KB.
