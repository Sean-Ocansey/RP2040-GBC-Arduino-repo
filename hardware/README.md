# Hardware

PCB design files for the RP2040 GBC Console, designed by [Sean Ocansey](https://github.com/Sean-Ocansey)
in EasyEDA, plus his compact RP2040 Multi-PCB board.

| Board | Folder | Size | Layers |
|---|---|---|---|
| RP2040 GBC Console | [`RP2040-GBC-Console/`](RP2040-GBC-Console) | 97.5 × 38.5 mm | 2 |
| RP2040 Multi-PCB, revision 5 | [`RP2040-Multi-PCB/`](RP2040-Multi-PCB) | 35.7 × 17.8 mm | 2 |

The board images are rendered from the Gerber files.

> [!WARNING]
> **Battery charger voltage.** U5 is an **MCP73831T-3ACI/OT**, which charges to **4.35 V**. That is
> only safe for a 4.35 V ("LiHV") cell. A standard 3.7 V LiPo or Li-ion cell must stop at 4.20 V:
> for one of those, fit an **MCP73831T-2ACI/OT** (4.20 V, same SOT-23-5 package) instead.

## RP2040 GBC Console

![Front of the revised console PCB: D-pad, A/B/X/Y, SELECT and START around the ILI9225 screen footprint](RP2040-GBC-Console/images/console-revised-front.png)

![Back of the revised console PCB: RP2040, flash, USB-C, power, audio amplifier and micro-SD socket](RP2040-GBC-Console/images/console-revised-back.png)

A handheld built around a bare RP2040. The screen and buttons are on the PCB's bottom layer, which
is the front of the console. The electronics are on the top layer, the back.

### Files

| File | Contents |
|---|---|
| [`Schematic_RP2040-GBC-Console_2026-12-03.pdf`](RP2040-GBC-Console/Schematic_RP2040-GBC-Console_2026-12-03.pdf) | Schematic, three sheets: Peripherals, Main MCU, Power Control |
| [`gerber/…_RP2040-with-screen-new_2026-12-03.zip`](RP2040-GBC-Console/gerber/Gerber_RP2040-GBC-Console_PCB_RP2040-with-screen-new_2026-12-03.zip) | Revised layout (pictured). Adds the SWT1 power slide switch |
| [`gerber/…_RP2040-with-screen_2026-12-03.zip`](RP2040-GBC-Console/gerber/Gerber_RP2040-GBC-Console_PCB_RP2040-with-screen_2026-12-03.zip) | Previous layout, without the power switch |
| [`easyeda/`](RP2040-GBC-Console/easyeda) | EasyEDA source for the schematic and both layouts |

To order boards, upload a Gerber zip unchanged to your PCB fab. To edit the design, open a `.json`
file in EasyEDA with **File → Open → EasyEDA…**, then save it into a project.

### Main parts

| Ref | Part | Function |
|---|---|---|
| U1 | RP2040 | Microcontroller, 12 MHz crystal (X1) |
| U2 | GD25Q16CNIGR | 2 MB QSPI flash. A larger chip in the same package gives more ROM space; the firmware detects its size (v11) |
| U3 | AP2112K-3.3 | 3.3 V regulator |
| U4 | MAX98357A | I2S audio amplifier, speaker on J3 |
| U5 | MCP73831T-3ACI/OT | Li-ion charger, battery on J4. Charges to 4.35 V: see the warning above. R9 = 10 kΩ sets 100 mA |
| U6 | ILI9225 2.0" 176×220 panel | Display, soldered to the board. CN1, an 8-pin 1.27 mm header, carries the same display signals |
| Q1 | DMN6140L-7 | Backlight switch |
| CARD1 | Micro-SD push socket | ROMs and saves |
| USB1 | USB-C (GT-USB-7010E) | Power, charging and programming |
| SWT1 | MK-12C02G1.5-W | Power slide switch (revised layout only) |
| H1 | 1×5 1.27 mm header | SWD debug |
| SW1, SW2 | Push buttons | RESET and BOOTSEL |

### GPIO map

As wired in both layouts here, traced from the design source:

| Function | GPIO | Switch / part | Printed label |
|---|---|---|---|
| D-pad up | GP2 | SW7 | UP |
| D-pad down | GP3 | SW6 | DOWN |
| D-pad left | GP4 | SW5 | LEFT |
| D-pad right | GP5 | SW4 | RIGHT |
| A | GP6 | SW10 | A_BTN |
| B | GP7 | SW11 | B_BTN |
| SELECT | GP8 | SW13 | SELECT |
| START | GP9 | SW12 | START |
| Extra button | GP10 | SW9 | Y_BTN |
| Extra button | GP11 | SW8 | X_BTN |
| Extra button | GP1 | SW3 | USER |
| Micro-SD (SPI1) | GP12 MISO, GP13 CS, GP14 SCK, GP15 MOSI | CARD1 | |
| RGB LED | GP16 | LED2 (WS2812B-2020) | |
| Display (SPI0) | GP17 CS, GP18 SCK, GP19 MOSI, GP20 RS, GP21 RST, GP22 backlight | U6, CN1 | |
| Status LED | GP25 | LED1 | |
| Audio (I2S) | GP26 DIN, GP27 BCLK, GP28 LRC | U4 | |

The firmware doesn't use the RGB LED or the status LED.

### Firmware settings for these boards

Check three things before running the firmware (`RP2040_GBC/game.cpp`) on a board made from the
Gerbers in this folder.

**D-pad.** The May 2023 layout wired the D-pad to UP GP3, DOWN GP5, LEFT GP4, RIGHT GP2, which is
what the firmware uses. Both layouts here are wired UP GP2, DOWN GP3, LEFT GP4, RIGHT GP5. For a
board made from these Gerbers, change those four lines in `game.cpp` to:

```c
#define GPIO_UP        2
#define GPIO_DOWN      3
#define GPIO_LEFT      4
#define GPIO_RIGHT     5
```

**Extra buttons.** The firmware saves on GP10 and toggles fast-forward on GP11. On this PCB, the
switch printed **Y_BTN** is on GP10 and the one printed **X_BTN** is on GP11, in every layout. To
put save on the button printed X, swap the numbers on the `GPIO_X_SAVE` and `GPIO_Y_FFWD` lines.

**Flash speed.** The console's GD25Q16C flash is rated 104 MHz for the quad reads the RP2040 boots
with, or 120 MHz in a high-performance mode the boot code doesn't enable. At the recommended
276 MHz CPU clock the flash runs at 138 MHz, which works on the development unit but is well over
its rating. To keep it within spec, build with **Board: Generic RP2040**, **Flash Size: 2MB (no
FS)** and **Boot Stage 2: W25Q080 QSPI /4**. That runs the flash at 69 MHz, which may cost some frame
rate, so check it with the serial `b` command.

## RP2040 Multi-PCB (revision 5)

![Top of the RP2040 Multi-PCB rev 5: RP2040, flash, crystal, micro-USB, regulator, push buttons and SWD header, with edge pins on three sides](RP2040-Multi-PCB/images/multi-pcb-rev5-top.png)

A compact RP2040 board with QSPI flash, a 3.3 V regulator, micro-USB, two push buttons (one
labelled RST), a 2×5 SWD header and pins along three edges.

| File | Contents |
|---|---|
| [`gerber/Gerber_RP2040-Multi-PCB-rev5.zip`](RP2040-Multi-PCB/gerber/Gerber_RP2040-Multi-PCB-rev5.zip) | Gerbers for revision 5 |
| [`easyeda/PCB_RP2040-Multi-PCB-rev5.json`](RP2040-Multi-PCB/easyeda/PCB_RP2040-Multi-PCB-rev5.json) | EasyEDA PCB source |

## Licence

See [LICENSE](../LICENSE) at the repository root.
