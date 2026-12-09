#include <Arduino.h>

/**
 * RP2040_GBC.ino
 *
 * A Game Boy / Game Boy Color emulator for the RP2040, as an Arduino sketch.
 *
 * This is an Arduino-IDE port of peterk268/RP2040-GBC (which itself is built on
 * Mahyar Koshkouei's Peanut-GB core). The emulator core, the ILI9225 LCD driver
 * and the audio APU are unchanged C; this file is the integration layer that was
 * originally src/main.c, rewritten for the Earle Philhower arduino-pico core.
 *
 * What changed versus the original main.c:
 *   - Entry point: main()  ->  setup() (runs once, then loops forever) + loop() (idle).
 *   - Second core: multicore_launch_core1()/multicore_reset_core1() are gone. On the
 *     arduino-pico core, core1 auto-starts and runs loop1(); the raw hardware FIFO is
 *     reserved by the core, so inter-core messages go through rp2040.fifo.push()/pop().
 *   - Flash programming parks core1 with rp2040.idleOtherCore()/resumeOtherCore()
 *     around save_and_disable_interrupts() + flash_range_erase/program().
 *   - SD access uses the bundled Arduino SD library on SPI1 instead of no-OS-FatFS.
 *   - Audio uses the bundled I2S library instead of the project's PIO I2S.
 *   - stdio/getchar are replaced by Serial.
 *
 * Overclocking is NOT done in code (that would desync Arduino's timing). Select an
 * overclocked speed in Tools > CPU Speed instead. See the README.
 *
 * Feature switches (LCD/sound/GBC accuracy) live in gb_config.h so the C core and
 * this C++ file always agree on the layout of struct gb_s.
 *
 * Derived from RP2040-GB src/main.c, Copyright (C) 2022 Mahyar Koshkouei (0BSD),
 * via the Pico-GB and peterk268/RP2040-GBC forks (MIT). The Peanut-GB core is
 * MIT-licensed (see peanut_gb.h). See THIRD_PARTY_NOTICES.md in the repository.
 */

#include <SPI.h>
#include <SD.h>

/* The arduino-pico core exposes the full Pico SDK C API inside the Arduino IDE. */
#include <pico/stdlib.h>      /* sleep_ms, time_us_64, tight_loop_contents */
#include <hardware/gpio.h>
#include <hardware/spi.h>
#include <hardware/sync.h>
#include <hardware/flash.h>
#include <hardware/pwm.h>
#include <hardware/clocks.h>

#include <ctype.h>

/* Project bridge + drivers. gb_core.h gives us the emulator's types and prototypes
 * (declarations only); the bodies are compiled once, as C, in gb_core.c. */
#include "gb_config.h"
#include "gb_core.h"
#include "mk_ili9225.h"

#if ENABLE_SOUND
#include <I2S.h>
#include "minigb_apu.h"
#endif

/* ------------------------------------------------------------------------- */
/*  Pin map (matches the original board).                                     */
/* ------------------------------------------------------------------------- */
#define GPIO_UP        3
#define GPIO_DOWN      5
#define GPIO_LEFT      4
#define GPIO_RIGHT     2
#define GPIO_A         6
#define GPIO_B         7
#define GPIO_SELECT    8
#define GPIO_START     9

/* Optional dedicated buttons. Each does the same job as its SELECT combo, and
 * the combos always keep working (the two are OR'ed). Set a pin to -1 if a
 * future PCB doesn't have that button, or uses the GPIO for something else. */
#define GPIO_X_SAVE    10   /* X:    save to SD           (= SELECT + B)     */
#define GPIO_Y_FFWD    11   /* Y:    toggle fast-forward  (= SELECT + A)     */
#define GPIO_USER_EXIT  1   /* USER: save + exit to menu  (= SELECT + START) */

#define FW_VERSION "v12"     /* shown on the serial 'b' line and at boot */

/* ILI9225 LCD on spi0. */
#define GPIO_CS        17
#define GPIO_CLK       18   /* spi0 SCK */
#define GPIO_SDA       19   /* spi0 TX  */
#define GPIO_RS        20
#define GPIO_RST       21
#define GPIO_LED       22   /* backlight, PWM */

/* micro-SD on spi1. */
#define GPIO_SD_MISO   12
#define GPIO_SD_CS     13
#define GPIO_SD_SCK    14
#define GPIO_SD_MOSI   15

/* MAX98357A I2S amplifier (only used when ENABLE_SOUND). LRCLK is BCLK+1. */
#define GPIO_I2S_DIN   26
#define GPIO_I2S_BCLK  27
/* GPIO 28 = LRCLK, assigned automatically by the I2S library. */

/* ------------------------------------------------------------------------- */
/*  ROM staging in flash.                                                     */
/*  The selected .gb/.gbc file is copied from the SD card into flash starting */
/*  1 MB in, and run in place through the XIP window at rom[]. The ROM area   */
/*  runs to the end of the flash chip, whose size detect_flash_size() reads   */
/*  from the chip at boot: 1 MB of ROM space on a 2 MB chip, 3 MB on 4 MB,    */
/*  7 MB on 8 MB. The Tools > Flash Size setting doesn't limit this: build    */
/*  with "2MB (no FS)" and the same firmware uses a larger chip's space (the  */
/*  core's flash routines accept addresses up to 16 MB).                      */
/* ------------------------------------------------------------------------- */
#define FLASH_TARGET_OFFSET (1 * 1024 * 1024)
#define FLASH_DEFAULT_BYTES (2 * 1024 * 1024)   /* assumed if the chip's ID isn't recognised */
static uint32_t flash_size_bytes = FLASH_DEFAULT_BYTES;
static uint32_t rom_area_bytes   = FLASH_DEFAULT_BYTES - FLASH_TARGET_OFFSET;
static uint8_t  flash_jedec_id[3];          /* manufacturer, memory type, capacity */
static const uint8_t *rom = (const uint8_t *)(XIP_BASE + FLASH_TARGET_OFFSET);
static unsigned char rom_bank0[65536];

static uint8_t ram[32768];
static volatile int lcd_line_busy = 0;
static palette_t palette;                 /* active colour palette (DMG games) */
static uint8_t manual_palette_selected = 0;

static struct {
	unsigned a      : 1;
	unsigned b      : 1;
	unsigned select : 1;
	unsigned start  : 1;
	unsigned right  : 1;
	unsigned left   : 1;
	unsigned up     : 1;
	unsigned down   : 1;
} prev_joypad_bits;

/* Inter-core command word passed over rp2040.fifo. */
#define CORE_CMD_NOP      0
#define CORE_CMD_LCD_LINE 1
#define CORE_CMD_IDLE_SET 2
#define CORE_CMD_SET_PIXEL 3
union core_cmd {
	struct {
		uint8_t cmd;
		uint8_t unused1;
		uint8_t unused2;
		uint8_t data;
	};
	uint32_t full;
};

/* One scanline of Peanut-GB pixel data, shared core0 -> core1. */
static uint8_t pixels_buffer[LCD_WIDTH];
static struct gb_s *gbc;

/* Backlight PWM state (file-global so the in-game hotkeys can dim/brighten). */
static uint    led_slice;
static uint8_t led_pwm_duty_cycle = 64;   /* 0 = brightest, 255 = dimmest */
static uint32_t lcd_spi_hz = 0;           /* actual display SPI clock, for the 'b' report */
static bool frame_limiter = true;         /* hold to Game Boy speed when sound is off */
#define GB_FRAME_US 16743                 /* 70224 cycles / 4.194304 MHz = 59.73 Hz */

/* arduino-pico: give core1 its own 8 KB stack (from the heap). Without this the
 * two cores share 8 KB split 4 KB each, and core0's menu overflowed into core1's
 * stack, killing core1 so the flash copy waited forever for it. */
bool core1_separate_stack = true;

#if ENABLE_SOUND
static int16_t *stream = NULL;            /* one frame of interleaved L,R samples */
static uint32_t audio_gen_us = 0;         /* time generating audio, for 'b' */
static uint32_t audio_wait_us = 0;        /* time blocked on I2S = pacing slack */
static uint32_t audio_frames = 0;
static I2S i2s(OUTPUT);
#endif

/* ========================================================================= */
/*  C-linkage section.                                                        */
/*  These are either driver glue the C LCD driver calls, or Peanut-GB          */
/*  callbacks passed by address into the C core. Giving them C linkage makes   */
/*  their types match the C-side prototypes exactly. (extern "C" only affects  */
/*  linkage; the bodies may still freely use C++ features and objects.)        */
/* ========================================================================= */
extern "C" {

/* ---- ILI9225 hardware glue ------------------------------------------------ */
void mk_ili9225_set_rst(bool state) { gpio_put(GPIO_RST, state); }
void __not_in_flash_func(mk_ili9225_set_rs)(bool state)  { gpio_put(GPIO_RS,  state); }
void __not_in_flash_func(mk_ili9225_set_cs)(bool state)  { gpio_put(GPIO_CS,  state); }
void mk_ili9225_set_led(bool state) { gpio_put(GPIO_LED, state); }

void __not_in_flash_func(mk_ili9225_spi_write16)(const uint16_t *halfwords, size_t len)
{
	spi_write16_blocking(spi0, halfwords, len);
}

void mk_ili9225_delay_ms(unsigned ms) { sleep_ms(ms); }

/* ---- Peanut-GB memory callbacks ------------------------------------------- */
uint8_t __not_in_flash_func(gb_rom_read)(struct gb_s *gb, const uint_fast32_t addr)
{
	(void)gb;
	if (addr < sizeof(rom_bank0))
		return rom_bank0[addr];
	return rom[addr];
}

uint8_t __not_in_flash_func(gb_cart_ram_read)(struct gb_s *gb, const uint_fast32_t addr)
{
	(void)gb;
	return ram[addr];
}

void __not_in_flash_func(gb_cart_ram_write)(struct gb_s *gb, const uint_fast32_t addr, const uint8_t val)
{
	(void)gb;
	ram[addr] = val;
}

void gb_error(struct gb_s *gb, const enum gb_error_e gb_err, const uint16_t addr)
{
	(void)gb;
	static const char *const gb_err_str[4] = {
		"UNKNOWN", "INVALID OPCODE", "INVALID READ", "INVALID WRITE"
	};
	Serial.printf("Error %d occurred: %s at %04X\n",
	              (int)gb_err, gb_err_str[gb_err], addr);
}

#if ENABLE_LCD
/* Runs on core1: turn one line of Peanut-GB pixels into RGB565 and push it out.
 * The panel is physically rotated, so line N is drawn at (LCD_HEIGHT-1-N)+16. */
void __not_in_flash_func(core1_lcd_draw_line)(const uint_fast8_t line)
{
	static uint16_t fb[LCD_WIDTH];

#if PEANUT_FULL_GBC_SUPPORT
	if (gbc->cgb.cgbMode) {
		for (unsigned int x = 0; x < LCD_WIDTH; x++)
			fb[x] = gbc->cgb.fixPalette[pixels_buffer[x]];
	} else {
#endif
		for (unsigned int x = 0; x < LCD_WIDTH; x++)
			fb[x] = palette[(pixels_buffer[x] & LCD_PALETTE_ALL) >> 4]
			               [pixels_buffer[x] & 3];
#if PEANUT_FULL_GBC_SUPPORT
	}
#endif

	uint_fast8_t rotated_line = LCD_HEIGHT - line - 1;
	mk_ili9225_set_x(rotated_line + 16);
	mk_ili9225_write_pixels(fb, LCD_WIDTH);
	__atomic_store_n(&lcd_line_busy, 0, __ATOMIC_SEQ_CST);
}

/* Runs on core0 (Peanut-GB LCD callback): hand a finished line to core1. */
void __not_in_flash_func(lcd_draw_line)(struct gb_s *gb, const uint8_t pixels[LCD_WIDTH],
                   const uint_fast8_t line)
{
	union core_cmd cmd;

	/* Wait until core1 has finished the previous line. */
	while (__atomic_load_n(&lcd_line_busy, __ATOMIC_SEQ_CST))
		tight_loop_contents();

	/* Panel is mirrored horizontally: reverse the pixels. */
	uint8_t reversed_pixels[LCD_WIDTH];
	for (unsigned int i = 0; i < LCD_WIDTH; ++i)
		reversed_pixels[i] = pixels[LCD_WIDTH - 1 - i];

	memcpy(pixels_buffer, reversed_pixels, LCD_WIDTH);
	gbc = gb;

	cmd.cmd  = CORE_CMD_LCD_LINE;
	cmd.data = line;

	__atomic_store_n(&lcd_line_busy, 1, __ATOMIC_SEQ_CST);
	rp2040.fifo.push(cmd.full);
}
#endif /* ENABLE_LCD */

} /* extern "C" */

/* Press-edge detect for the dedicated buttons (active low, internal pull-up).
 * A 200 ms lockout stops contact bounce double-firing, which matters for the
 * fast-forward toggle. Returns false for a disabled pin (-1). */
static bool extra_button_pressed(int pin, unsigned idx)
{
	static bool     prev[3]    = { false, false, false };
	static uint64_t last_us[3] = { 0, 0, 0 };
	if (pin < 0 || idx >= 3)
		return false;
	bool down = !gpio_get((uint)pin);
	bool edge = down && !prev[idx];
	prev[idx] = down;
	if (!edge)
		return false;
	uint64_t now = time_us_64();
	if (now - last_us[idx] < 200000)
		return false;
	last_us[idx] = now;
	return true;
}

/* SELECT + LEFT / RIGHT: change how the game is coloured. In an original
 * Game Boy game this steps through the 13 manual palettes; in a Game Boy Color
 * game it steps through the colour modes (GB_CGB_COLOUR_* in gb_config.h). */
static void step_colours(struct gb_s *gb, int step)
{
#if PEANUT_FULL_GBC_SUPPORT
	if (gb->cgb.cgbMode) {
		static_assert(GB_CGB_COLOUR_MODES == 2, "give each colour mode a name");
		static const char *const name[GB_CGB_COLOUR_MODES] = { "exact", "GBC screen" };
		int mode = (int)gb_get_cgb_colour_mode() + step;
		if (mode < 0 || mode >= GB_CGB_COLOUR_MODES)
			return;
		gb_set_cgb_colour_mode(gb, (uint8_t)mode);
		Serial.printf("I colour mode: %s\n", name[mode]);
		return;
	}
#endif
	int sel = (int)manual_palette_selected + step;
	if (sel < 0 || sel > 12)
		return;
	manual_palette_selected = (uint8_t)sel;
	manual_assign_palette(palette, manual_palette_selected);
	Serial.printf("I palette %d\n", sel);
}

/* ========================================================================= */
/*  SD helpers (plain C++ / Arduino SD API).                                  */
/* ========================================================================= */
static bool ends_with_ci(const char *s, const char *suffix)
{
	size_t ls = strlen(s), lf = strlen(suffix);
	if (ls < lf)
		return false;
	for (size_t i = 0; i < lf; i++)
		if (tolower((unsigned char)s[ls - lf + i]) != tolower((unsigned char)suffix[i]))
			return false;
	return true;
}

static bool is_gb_rom(const char *name)
{
	return ends_with_ci(name, ".gb") || ends_with_ci(name, ".gbc");
}

/* Cartridges with a real-time clock (MBC3 + timer: cartridge types 0Fh and
 * 10h, e.g. Pokemon Gold, Silver and Crystal) also keep the clock in the save
 * file, after the cartridge RAM: "RTC1", then seconds, minutes, hours, day
 * (low 8 bits) and the day-high/halt/carry byte. A save without it still
 * loads, with the clock starting from zero. The clock runs while the game
 * runs and is paused while the console is off or in the menu. */
static bool cart_has_rtc = false;
static const char rtc_magic[4] = { 'R', 'T', 'C', '1' };

/* Load the battery-backed save for the running game, if one exists on the SD. */
static void read_cart_ram_file(struct gb_s *gb)
{
	char filename[17];   /* title: up to 16 characters + NUL */
	gb_get_rom_name(gb, filename);
	uint_fast32_t save_size = gb_get_save_size(gb);

	if (save_size == 0 && !cart_has_rtc) {
		Serial.printf("I no cart RAM for %s\n", filename);
		return;
	}

	File f = SD.open(filename, FILE_READ);
	if (!f) {
		Serial.printf("I no save file %s yet (new game)\n", filename);
		return;
	}
	if (save_size)
		f.read(ram, save_size);
	if (cart_has_rtc) {
		uint8_t footer[sizeof rtc_magic + 5];
		if ((size_t)f.read(footer, sizeof footer) == sizeof footer &&
		    memcmp(footer, rtc_magic, sizeof rtc_magic) == 0 &&
		    footer[4] < 60 && footer[5] < 60 && footer[6] < 24) {
			memcpy(gb->cart_rtc, footer + sizeof rtc_magic, 5);
			Serial.printf("I clock restored: day %u, %02u:%02u:%02u\n",
			              (unsigned)(gb->cart_rtc[3] | ((gb->cart_rtc[4] & 1) << 8)),
			              gb->cart_rtc[2], gb->cart_rtc[1], gb->cart_rtc[0]);
		}
	}
	f.close();
	Serial.printf("I read_cart_ram_file(%s) %lu bytes\n",
	              filename, (unsigned long)save_size);
}

/* Write the battery-backed save for the running game to the SD. */
static void write_cart_ram_file(struct gb_s *gb)
{
	char filename[17];   /* title: up to 16 characters + NUL */
	gb_get_rom_name(gb, filename);
	uint_fast32_t save_size = gb_get_save_size(gb);

	if (save_size == 0 && !cart_has_rtc)
		return;

	if (SD.exists(filename))
		SD.remove(filename);

	File f = SD.open(filename, FILE_WRITE);
	if (f) {
		if (save_size)
			f.write(ram, save_size);
		if (cart_has_rtc) {
			f.write((const uint8_t *)rtc_magic, sizeof rtc_magic);
			f.write(gb->cart_rtc, 5);
		}
		f.close();
		Serial.printf("I write_cart_ram_file(%s) %lu bytes\n",
		              filename, (unsigned long)save_size);
	} else {
		Serial.printf("E cannot open %s for writing\n", filename);
	}
}

/* Read the flash chip's JEDEC ID (command 9Fh) to find its size. The third ID
 * byte is the capacity as a power of two on Winbond, GigaDevice and most other
 * QSPI flash: 15h = 2 MB, 16h = 4 MB, 17h = 8 MB, 18h = 16 MB (the RP2040's
 * XIP window). An unrecognised ID keeps the stock Pico's 2 MB. The flash
 * can't be read while the command runs, so core1 is parked and interrupts are
 * off, as when programming it. */
static void detect_flash_size(void)
{
	uint8_t tx[4] = { 0x9F, 0, 0, 0 };
	uint8_t rx[4] = { 0, 0, 0, 0 };

	rp2040.idleOtherCore();
	uint32_t ints = save_and_disable_interrupts();
	flash_do_cmd(tx, rx, sizeof tx);
	restore_interrupts(ints);
	rp2040.resumeOtherCore();

	memcpy(flash_jedec_id, &rx[1], sizeof flash_jedec_id);
	uint8_t capacity = rx[3];
	if (capacity >= 0x14 && capacity <= 0x18)    /* 1 MB .. 16 MB */
		flash_size_bytes = 1u << capacity;
	else
		flash_size_bytes = FLASH_DEFAULT_BYTES;
	rom_area_bytes = flash_size_bytes > FLASH_TARGET_OFFSET ?
	                 flash_size_bytes - FLASH_TARGET_OFFSET : 0;
}

/* Copy a .gb/.gbc image from the SD into the flash staging area. Each flash
 * operation runs with core1 parked and interrupts disabled; the SD reads in
 * between run with interrupts on. Each 64 KB block is erased with a single
 * block-erase command when the copy reaches it, about four times faster than
 * sixteen 4 KB sector erases at typical datasheet timings, then programmed
 * 4 KB at a time.
 * The staging area starts and ends on 64 KB boundaries, so a block erase
 * never reaches outside it. */
static bool load_cart_rom_file(const char *filename)
{
	File f = SD.open(filename, FILE_READ);
	if (!f) {
		Serial.printf("E cannot open ROM %s\n", filename);
		return false;
	}

	uint32_t fsize = (uint32_t)f.size();
	if (fsize == 0 || fsize > rom_area_bytes) {
		f.close();
		Serial.printf("E %s is %lu KB; this flash has room for %lu KB\n", filename,
		              (unsigned long)(fsize / 1024), (unsigned long)(rom_area_bytes / 1024));
#if ENABLE_LCD
		char msg[28];
		mk_ili9225_fill(0x0000);
		mk_ili9225_text((char *)"ROM too big for this flash", 0, 0, 0xFFFF, 0x0000);
		snprintf(msg, sizeof msg, "(max %lu MB)", (unsigned long)(rom_area_bytes >> 20));
		mk_ili9225_text(msg, 0, 8, 0xFFFF, 0x0000);
		sleep_ms(2000);
#endif
		return false;
	}

	static uint8_t buffer[FLASH_SECTOR_SIZE];   /* 4096 bytes */
	uint32_t offset = FLASH_TARGET_OFFSET;
	uint32_t total  = 0;
	uint32_t sector = 0;

	Serial.printf("I flashing %s (%lu KB; flash %lu KB, JEDEC ID %02X %02X %02X, ROM space %lu KB) ...\n",
	              filename, (unsigned long)(fsize / 1024), (unsigned long)(flash_size_bytes / 1024),
	              flash_jedec_id[0], flash_jedec_id[1], flash_jedec_id[2],
	              (unsigned long)(rom_area_bytes / 1024));
#if ENABLE_LCD
	mk_ili9225_fill(0x0000);
	mk_ili9225_text((char *)"Loading ROM...", 0, 0, 0xFFFF, 0x0000);
#endif

	for (;;) {
		int br = f.read(buffer, FLASH_SECTOR_SIZE);
		if (br <= 0)
			break;                              /* end of file */
		if (br < (int)FLASH_SECTOR_SIZE)
			memset(buffer + br, 0xFF, FLASH_SECTOR_SIZE - br);

		/* Erase the 64 KB block on reaching it, then program this 4 KB. */
		bool block_start = (offset % FLASH_BLOCK_SIZE) == 0;
		rp2040.idleOtherCore();
		uint32_t ints = save_and_disable_interrupts();
		if (block_start)
			flash_range_erase(offset, FLASH_BLOCK_SIZE);
		flash_range_program(offset, buffer, FLASH_SECTOR_SIZE);
		restore_interrupts(ints);
		rp2040.resumeOtherCore();

		offset += FLASH_SECTOR_SIZE;
		total  += (uint32_t)br;

		/* Progress every 64 KB, so a long copy doesn't look frozen. */
		if ((sector++ % 16) == 0) {
			unsigned pct = (unsigned)(((uint64_t)total * 100) / fsize);
			Serial.printf("I sector %lu (%u%%)\n", (unsigned long)(sector - 1), pct);
#if ENABLE_LCD
			char msg[24];
			snprintf(msg, sizeof msg, "%3u%%", pct);
			mk_ili9225_text(msg, 0, 8, 0xFFFF, 0x0000);
#endif
		}
	}
	f.close();

	Serial.printf("I load_cart_rom_file(%s) COMPLETE (%lu bytes)\n",
	              filename, (unsigned long)total);
	return true;
}

#if ENABLE_LCD
/* Fill filename[][] with up to 22 ROM names for the given page and draw them.
 * Returns the number of ROMs on this page. */
static uint16_t rom_file_selector_display_page(char filename[22][256], uint16_t num_page)
{
	for (uint8_t i = 0; i < 22; i++)
		filename[i][0] = '\0';

	File root = SD.open("/");
	if (!root) {
		Serial.printf("E cannot open SD root\n");
		return 0;
	}

	const uint16_t skip = num_page * 22;
	uint16_t seen = 0;
	uint16_t num_file = 0;

	for (File entry = root.openNextFile(); entry; entry = root.openNextFile()) {
		if (!entry.isDirectory()) {
			const char *nm = entry.name();
			if (nm && nm[0] != '.' && is_gb_rom(nm)) {
				if (seen >= skip && num_file < 22) {
					strncpy(filename[num_file], nm, 255);
					filename[num_file][255] = '\0';
					num_file++;
				}
				seen++;
			}
		}
		entry.close();
		if (num_file >= 22)
			break;
	}
	root.close();

	/* Draw this page. */
	mk_ili9225_fill(0x0000);
	for (uint8_t i = 0; i < num_file; i++)
		mk_ili9225_text(filename[i], 0, i * 8, 0xFFFF, 0x0000);

	return num_file;
}

/* On-screen menu: browse pages of up to 22 ROMs and pick one.
 *   A / B      : load the highlighted ROM into flash and start it
 *   START      : re-run whatever is already in flash (no reflash)
 *   UP / DOWN  : move the highlight
 *   RIGHT/LEFT : next / previous page
 * Put your .gb / .gbc files in the SD card root. */
static void rom_file_selector(void)
{
	uint16_t num_page = 0;
	static char filename[22][256];   /* 5.6 KB: keep off the stack */
	uint16_t num_file = rom_file_selector_display_page(filename, num_page);

	/* If the card has no ROMs, say so and keep polling until one appears. */
	while (num_file == 0) {
		mk_ili9225_fill(0x0000);
		mk_ili9225_text((char *)"No .gb/.gbc files found.", 0, 0, 0xFFFF, 0x0000);
		mk_ili9225_text((char *)"Add ROMs to SD root.",     0, 8, 0xFFFF, 0x0000);
		sleep_ms(750);
		num_file = rom_file_selector_display_page(filename, num_page);
	}

	uint8_t selected = 0;
	mk_ili9225_text(filename[selected], 0, selected * 8, 0xFFFF, 0xF800);

	while (true) {
		bool up    = gpio_get(GPIO_UP);
		bool down  = gpio_get(GPIO_DOWN);
		bool left  = gpio_get(GPIO_LEFT);
		bool right = gpio_get(GPIO_RIGHT);
		bool a     = gpio_get(GPIO_A);
		bool b     = gpio_get(GPIO_B);
		bool start = gpio_get(GPIO_START);

		if (!start) {
			/* Re-start the last game (flash already holds a ROM). */
			break;
		}
		if (!a || !b) {
			/* Copy the ROM from SD to flash and start it. */
			if (load_cart_rom_file(filename[selected]))
				break;
			num_file = rom_file_selector_display_page(filename, num_page);
			if (selected >= num_file)
				selected = 0;
			mk_ili9225_text(filename[selected], 0, selected * 8, 0xFFFF, 0xF800);
			while (!gpio_get(GPIO_A) || !gpio_get(GPIO_B))
				tight_loop_contents();   /* wait for release */
			continue;
		}
		if (!down) {
			mk_ili9225_text(filename[selected], 0, selected * 8, 0xFFFF, 0x0000);
			selected++;
			if (selected >= num_file)
				selected = 0;
			mk_ili9225_text(filename[selected], 0, selected * 8, 0xFFFF, 0xF800);
			sleep_ms(150);
		}
		if (!up) {
			mk_ili9225_text(filename[selected], 0, selected * 8, 0xFFFF, 0x0000);
			if (selected == 0)
				selected = num_file - 1;
			else
				selected--;
			mk_ili9225_text(filename[selected], 0, selected * 8, 0xFFFF, 0xF800);
			sleep_ms(150);
		}
		if (!right) {
			num_page++;
			num_file = rom_file_selector_display_page(filename, num_page);
			if (num_file == 0) {
				num_page--;
				num_file = rom_file_selector_display_page(filename, num_page);
			}
			selected = 0;
			mk_ili9225_text(filename[selected], 0, selected * 8, 0xFFFF, 0xF800);
			sleep_ms(150);
		}
		if (!left && num_page > 0) {
			num_page--;
			num_file = rom_file_selector_display_page(filename, num_page);
			selected = 0;
			mk_ili9225_text(filename[selected], 0, selected * 8, 0xFFFF, 0xF800);
			sleep_ms(150);
		}
		tight_loop_contents();
	}
}
#endif /* ENABLE_LCD */

/* ========================================================================= */
/*  Core1 entry (arduino-pico auto-starts this).                              */
/*  Core1 never touches the LCD on its own; core0 owns the panel during the    */
/*  menu, and hands scanlines to core1 during gameplay via the FIFO.           */
/* ========================================================================= */
void setup1(void)
{
	/* Nothing to set up here: core1 just services FIFO commands in loop1(). */
}

void loop1(void)
{
#if ENABLE_LCD
	union core_cmd cmd;
	cmd.full = rp2040.fifo.pop();   /* blocks until core0 pushes work */

	switch (cmd.cmd) {
	case CORE_CMD_LCD_LINE:
		core1_lcd_draw_line(cmd.data);
		break;
	case CORE_CMD_IDLE_SET:
		mk_ili9225_display_control(true, (ili9225_color_mode_e)cmd.data);
		break;
	case CORE_CMD_NOP:
	default:
		break;
	}
#endif
}

/* ========================================================================= */
/*  Core0 entry.                                                              */
/*  setup() does the one-time hardware init, then runs the menu -> game loop   */
/*  forever (like the original main()). loop() stays empty.                    */
/* ========================================================================= */
void setup(void)
{
	Serial.begin(115200);
	/* Deliberately do not wait for the USB host: the handheld runs headless. */

	/* ---- Buttons + LCD control pins (raw SDK, as the driver expects). ---- */
	const uint8_t sio_in[] = {
		GPIO_UP, GPIO_DOWN, GPIO_LEFT, GPIO_RIGHT,
		GPIO_A,  GPIO_B,    GPIO_SELECT, GPIO_START
	};
	for (unsigned i = 0; i < sizeof(sio_in); i++) {
		gpio_set_function(sio_in[i], GPIO_FUNC_SIO);
		gpio_set_dir(sio_in[i], false);
		gpio_pull_up(sio_in[i]);
	}

	{
		const int extra[] = { GPIO_X_SAVE, GPIO_Y_FFWD, GPIO_USER_EXIT };
		for (unsigned i = 0; i < 3; i++) {
			if (extra[i] < 0)
				continue;
			gpio_set_function((uint)extra[i], GPIO_FUNC_SIO);
			gpio_set_dir((uint)extra[i], false);
			gpio_pull_up((uint)extra[i]);
		}
	}

	gpio_set_function(GPIO_CS,  GPIO_FUNC_SIO); gpio_set_dir(GPIO_CS,  true);
	gpio_set_function(GPIO_RS,  GPIO_FUNC_SIO); gpio_set_dir(GPIO_RS,  true);
	gpio_set_function(GPIO_RST, GPIO_FUNC_SIO); gpio_set_dir(GPIO_RST, true);
	gpio_set_function(GPIO_CLK, GPIO_FUNC_SPI);
	gpio_set_function(GPIO_SDA, GPIO_FUNC_SPI);
	gpio_set_function(GPIO_LED, GPIO_FUNC_PWM);

	/* ---- Backlight PWM. ---- */
	led_slice = pwm_gpio_to_slice_num(GPIO_LED);
	pwm_set_wrap(led_slice, 255);
	pwm_set_chan_level(led_slice, PWM_CHAN_A, led_pwm_duty_cycle);
	pwm_set_enabled(led_slice, true);

	/* ---- Peripheral clock = system clock. ----
	 * arduino-pico leaves clk_peri on the 48 MHz USB PLL, which caps SPI at 24 MHz.
	 * The original firmware ran clk_peri from clk_sys (its display SPI ended up at
	 * ~44 MHz). Do the same, but register the true frequency so the SD card's SPI1
	 * divider is still computed correctly. Must happen before any SPI is set up. */
	clock_configure(clk_peri, 0, CLOCKS_CLK_PERI_CTRL_AUXSRC_VALUE_CLK_SYS,
	                clock_get_hz(clk_sys), clock_get_hz(clk_sys));

	/* ---- Display SPI (spi0), 16-bit frames. Asking for 50 MHz gives the fastest
	 * divider at or below it: ~41.7 MHz at 250 MHz CPU, 46 MHz at 276 MHz. ---- */
	gpio_set_slew_rate(GPIO_CLK, GPIO_SLEW_RATE_FAST);
	gpio_set_slew_rate(GPIO_SDA, GPIO_SLEW_RATE_FAST);
	lcd_spi_hz = spi_init(spi0, 50 * 1000 * 1000);
	spi_set_format(spi0, 16, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);

	/* ---- SD card on spi1. ---- */
	SPI1.setRX(GPIO_SD_MISO);
	SPI1.setTX(GPIO_SD_MOSI);
	SPI1.setSCK(GPIO_SD_SCK);
	SPI1.setCS(GPIO_SD_CS);
	if (!SD.begin(GPIO_SD_CS, SPI1))
		Serial.printf("E SD.begin failed - check card and wiring\n");

	/* ---- Flash chip size, which sets the room for ROMs. ---- */
	detect_flash_size();

	/* ---- Hold SELECT at power-on to jump to the USB bootloader (reflash). ---- */
	if (!gpio_get(GPIO_SELECT))
		rp2040.rebootToBootloader();

#if ENABLE_SOUND
	stream = (int16_t *)malloc(AUDIO_BUFFER_SIZE_BYTES);
	if (stream != NULL)
		memset(stream, 0, AUDIO_BUFFER_SIZE_BYTES);
	else
		Serial.printf("E could not allocate audio buffer\n");

	i2s.setBCLK(GPIO_I2S_BCLK);        /* LRCLK is GPIO_I2S_BCLK + 1 */
	i2s.setDATA(GPIO_I2S_DIN);
	i2s.setBitsPerSample(16);
	i2s.setFrequency(AUDIO_SAMPLE_RATE);
	/* 6 x 256 stereo samples = ~35 ms (about 2 frames) of output buffering.
	 * The library default (6 x 64, ~9 ms) is less than one frame, so any
	 * frame-time jitter would underrun. */
	i2s.setBuffers(6, 256);
	if (!i2s.begin())
		Serial.printf("E I2S start failed\n");
#endif

	static struct gb_s gb;
	enum gb_init_error_e ret;

	Serial.printf("INIT: RP2040_GBC " FW_VERSION " ready (flash %lu KB, JEDEC ID %02X %02X %02X, ROM space %lu KB)\n",
	              (unsigned long)(flash_size_bytes / 1024),
	              flash_jedec_id[0], flash_jedec_id[1], flash_jedec_id[2],
	              (unsigned long)(rom_area_bytes / 1024));

	while (true) {
		/* Ensure core1 has finished its last scanline before core0 takes the
		 * panel back for the menu (replaces the old multicore_reset_core1). */
		while (__atomic_load_n(&lcd_line_busy, __ATOMIC_SEQ_CST))
			tight_loop_contents();

#if ENABLE_LCD
		/* ---- ROM selector (core0 drives the LCD here). ---- */
		mk_ili9225_init();
		mk_ili9225_set_rotate180(true);   /* menu was upside down relative to games */
		mk_ili9225_fill(0x0000);
		rom_file_selector();
#endif

		/* ---- Initialise the emulator from the staged ROM. ---- */
		memcpy(rom_bank0, rom, sizeof(rom_bank0));
		ret = gb_init(&gb, &gb_rom_read, &gb_cart_ram_read,
		              &gb_cart_ram_write, &gb_error, NULL);
		if (ret != GB_INIT_NO_ERROR) {
			Serial.printf("Error: gb_init returned %d\n", (int)ret);
			sleep_ms(1000);
			continue;   /* back to the menu */
		}

		/* Pick a colour palette automatically for this title. */
		char rom_title[17] = { 0 };  /* up to 16 characters + NUL; zeroed so a
		                              * short title gives no stray 4th letter */
		auto_assign_palette(palette, gb_colour_hash(&gb),
		                    gb_get_rom_name(&gb, rom_title));
		manual_palette_selected = 0;
		Serial.printf("GB %s\n", rom_title);

#if ENABLE_LCD
		gb_init_lcd(&gb, &lcd_draw_line);
		mk_ili9225_set_rotate180(false);  /* game rendering keeps its own orientation */
		/* Set up the DMG-sized window; the original did this on core1 at launch. */
		mk_ili9225_fill(0x0000);
		mk_ili9225_fill_rect(31, 16, LCD_WIDTH, LCD_HEIGHT, 0x0000);
#endif

#if ENABLE_SOUND
		audio_init();
#endif

		/* Cartridge clock: start at zero; read_cart_ram_file() restores it
		 * from the save file if one holds it. */
		cart_has_rtc = (rom_bank0[0x147] == 0x0F || rom_bank0[0x147] == 0x10);
		memset(gb.cart_rtc, 0, sizeof gb.cart_rtc);

		read_cart_ram_file(&gb);

		/* ---- Frame loop. ---- */
		uint_fast32_t frames = 0;
		uint64_t start_time  = time_us_64();
		uint64_t rtc_next_us = time_us_64() + 1000000;
		uint64_t next_frame  = time_us_64();
		bool quit_to_menu    = false;

		while (!quit_to_menu) {
			gb.gb_frame = 0;
			do {
				__gb_step_cpu(&gb);
				tight_loop_contents();
			} while (gb.gb_frame == 0);

			frames++;

			/* Advance the cartridge clock once per second of real time, whatever
			 * the emulation speed (a real cartridge's clock has its own crystal). */
			if (cart_has_rtc && (int64_t)(time_us_64() - rtc_next_us) >= 0) {
				gb_tick_rtc(&gb);
				rtc_next_us += 1000000;
			}

#if !ENABLE_SOUND
			/* No audio to pace us, so hold to the Game Boy's 59.73 Hz. Skipped while
			 * fast-forwarding (SELECT+A) or when turned off with 'l' on serial. */
			if (frame_limiter && !gb.direct.frame_skip) {
				next_frame += GB_FRAME_US;
				int64_t wait = (int64_t)(next_frame - time_us_64());
				if (wait > 0)
					busy_wait_us((uint64_t)wait);
				else if (wait < -(int64_t)GB_FRAME_US)
					next_frame = time_us_64();   /* fell behind: don't try to catch up */
			} else {
				next_frame = time_us_64();
			}
#endif

#if ENABLE_SOUND
			/* One frame of audio (738 stereo samples at 44.1 kHz). write16 blocks
			 * when the I2S buffers are full, so the audio clock paces emulation to
			 * real time, as in the original firmware. Skipped in fast-forward. */
			if (!gb.direct.frame_skip && stream != NULL) {
				uint64_t t0 = time_us_64();
				audio_callback(NULL, stream, AUDIO_BUFFER_SIZE_BYTES);
				uint64_t t1 = time_us_64();
				for (unsigned i = 0; i < AUDIO_SAMPLES; i++)
					i2s.write16(stream[2 * i], stream[2 * i + 1]);
				audio_gen_us  += (uint32_t)(t1 - t0);
				audio_wait_us += (uint32_t)(time_us_64() - t1);
				audio_frames++;
			}
#endif

			/* Latch previous button state, then sample the pad (active-low). */
			prev_joypad_bits.up     = gb.direct.joypad_bits.up;
			prev_joypad_bits.down   = gb.direct.joypad_bits.down;
			prev_joypad_bits.left   = gb.direct.joypad_bits.left;
			prev_joypad_bits.right  = gb.direct.joypad_bits.right;
			prev_joypad_bits.a      = gb.direct.joypad_bits.a;
			prev_joypad_bits.b      = gb.direct.joypad_bits.b;
			prev_joypad_bits.select = gb.direct.joypad_bits.select;
			prev_joypad_bits.start  = gb.direct.joypad_bits.start;

			gb.direct.joypad_bits.up     = gpio_get(GPIO_UP);
			gb.direct.joypad_bits.down   = gpio_get(GPIO_DOWN);
			gb.direct.joypad_bits.left   = gpio_get(GPIO_LEFT);
			gb.direct.joypad_bits.right  = gpio_get(GPIO_RIGHT);
			gb.direct.joypad_bits.a      = gpio_get(GPIO_A);
			gb.direct.joypad_bits.b      = gpio_get(GPIO_B);
			gb.direct.joypad_bits.select = gpio_get(GPIO_SELECT);
			gb.direct.joypad_bits.start  = gpio_get(GPIO_START);

			/* ---- Hotkeys. Act when the second button goes down while SELECT
			 * is held. Save / fast-forward / exit can also come from the dedicated
			 * X / Y / USER buttons; the two sources are OR'ed. ---- */
			bool do_save = false, do_ffwd = false, do_exit = false;
			if (!gb.direct.joypad_bits.select) {
				if (!gb.direct.joypad_bits.up && prev_joypad_bits.up) {
					/* brighter backlight */
					if (led_pwm_duty_cycle >= 32)
						led_pwm_duty_cycle -= 32;
					else
						led_pwm_duty_cycle = 0;
					pwm_set_chan_level(led_slice, PWM_CHAN_A, led_pwm_duty_cycle);
				}
				if (!gb.direct.joypad_bits.down && prev_joypad_bits.down) {
					/* dimmer backlight */
					if (led_pwm_duty_cycle <= (255 - 32))
						led_pwm_duty_cycle += 32;
					else
						led_pwm_duty_cycle = 255;
					pwm_set_chan_level(led_slice, PWM_CHAN_A, led_pwm_duty_cycle);
				}
				if (!gb.direct.joypad_bits.right && prev_joypad_bits.right)
					step_colours(&gb, +1);   /* next palette / colour mode */
				if (!gb.direct.joypad_bits.left && prev_joypad_bits.left)
					step_colours(&gb, -1);   /* previous palette / colour mode */
				if (!gb.direct.joypad_bits.start && prev_joypad_bits.start)
					do_exit = true;      /* SELECT + START */
				if (!gb.direct.joypad_bits.a && prev_joypad_bits.a)
					do_ffwd = true;      /* SELECT + A */
				if (!gb.direct.joypad_bits.b && prev_joypad_bits.b)
					do_save = true;      /* SELECT + B */
			}
			if (extra_button_pressed(GPIO_X_SAVE, 0))    do_save = true;
			if (extra_button_pressed(GPIO_Y_FFWD, 1))    do_ffwd = true;
			if (extra_button_pressed(GPIO_USER_EXIT, 2)) do_exit = true;

			if (do_ffwd) {
				gb.direct.frame_skip = !gb.direct.frame_skip;
				Serial.printf("I fast-forward %s\n", gb.direct.frame_skip ? "on" : "off");
			}
			if (do_save || do_exit) {
				write_cart_ram_file(&gb);   /* game's own battery save -> SD */
				Serial.printf("I saved\n");
			}
			if (do_exit)
				quit_to_menu = true;

			/* ---- Optional serial-monitor controls (for debugging). ---- */
			if (Serial.available()) {
				int input = Serial.read();
				switch (input) {
				case 'c': {
					static ili9225_color_mode_e mode = ILI9225_COLOR_MODE_FULL;
					union core_cmd cmd;
					mode = (ili9225_color_mode_e)(!mode);
					cmd.cmd  = CORE_CMD_IDLE_SET;
					cmd.data = (uint8_t)mode;
					rp2040.fifo.push(cmd.full);
					break;
				}
				case 'i':
					gb.direct.interlace = !gb.direct.interlace;
					break;
				case 'f':
					gb.direct.frame_skip = !gb.direct.frame_skip;
					break;
				case 'p': {
					/* Debug: dump emulated CPU/IO state to find where a game is stuck. */
					uint16_t pc = gb.cpu_reg.pc.reg;
					Serial.printf("PC=%04X SP=%04X A=%02X F=%c%c%c%c BC=%04X DE=%04X HL=%04X IME=%u HALT=%u\n",
					              pc, gb.cpu_reg.sp.reg, gb.cpu_reg.a,
					              gb.cpu_reg.f_bits.z ? 'Z' : '-', gb.cpu_reg.f_bits.n ? 'N' : '-',
					              gb.cpu_reg.f_bits.h ? 'H' : '-', gb.cpu_reg.f_bits.c ? 'C' : '-',
					              gb.cpu_reg.bc.reg, gb.cpu_reg.de.reg, gb.cpu_reg.hl.reg,
					              (unsigned)gb.gb_ime, (unsigned)gb.gb_halt);
					Serial.printf("IE=%02X IF=%02X LCDC=%02X STAT=%02X LY=%02X ROMbank=%u frames=%lu\n",
					              gb.hram_io[0xFF], gb.hram_io[0x0F], gb.hram_io[0x40],
					              gb.hram_io[0x41], gb.hram_io[0x44],
					              (unsigned)gb.selected_rom_bank, (unsigned long)frames);
#if PEANUT_FULL_GBC_SUPPORT
					Serial.printf("CGB=%u WRAMbank=%u VRAMbank=%u 2xSpeed=%u prep=%u HDMA idle=%u mode=%u size=%u src=%04X dst=%04X\n",
					              (unsigned)gb.cgb.cgbMode, (unsigned)gb.cgb.wramBank, (unsigned)gb.cgb.vramBank,
					              (unsigned)gb.cgb.doubleSpeed, (unsigned)gb.cgb.doubleSpeedPrep,
					              (unsigned)gb.cgb.dmaActive, (unsigned)gb.cgb.dmaMode, (unsigned)gb.cgb.dmaSize,
					              gb.cgb.dmaSource, gb.cgb.dmaDest);
#endif
					Serial.printf("code PC-4..PC+11:");
					for (int i = -4; i < 12; i++)
						Serial.printf(" %02X", __gb_read(&gb, (uint16_t)(pc + i)));
					Serial.printf("\n\n");
					break;
				}
				case 'l':
#if ENABLE_SOUND
					Serial.printf("I no frame limiter with sound on: audio output paces emulation\n");
#else
					frame_limiter = !frame_limiter;
					Serial.printf("I frame limiter %s\n", frame_limiter ? "on" : "off");
#endif
					break;
				case 'b': {
					uint64_t end_time = time_us_64();
					uint32_t diff = (uint32_t)(end_time - start_time);
					uint32_t fps  = diff ? (uint32_t)(((uint64_t)frames * 1000000ULL) / diff) : 0;
					Serial.printf("Frames: %lu  Time: %lu us  FPS: %lu  (CPU %lu MHz, LCD SPI %lu.%lu MHz, %s, " FW_VERSION ")\n",
					              (unsigned long)frames, (unsigned long)diff,
					              (unsigned long)fps,
					              (unsigned long)(clock_get_hz(clk_sys) / 1000000),
					              (unsigned long)(lcd_spi_hz / 1000000),
					              (unsigned long)((lcd_spi_hz / 100000) % 10),
#if ENABLE_SOUND
					              "paced by audio");
					if (audio_frames) {
						/* gen = cost of making the sound; wait = time spent blocked on
						 * I2S, i.e. spare time. wait near 0 means running below full speed. */
						Serial.printf("Audio per frame: gen %lu us, wait %lu us\n",
						              (unsigned long)(audio_gen_us / audio_frames),
						              (unsigned long)(audio_wait_us / audio_frames));
					}
					audio_gen_us = audio_wait_us = audio_frames = 0;
#else
					              frame_limiter ? "limiter on" : "limiter off");
#endif
					Serial.flush();
					frames = 0;
					start_time = time_us_64();
					break;
				}
				case '\n':
				case '\r': gb.direct.joypad_bits.start  = 0; break;
				case '\b': gb.direct.joypad_bits.select = 0; break;
				case '8':  gb.direct.joypad_bits.up     = 0; break;
				case '2':  gb.direct.joypad_bits.down   = 0; break;
				case '4':  gb.direct.joypad_bits.left   = 0; break;
				case '6':  gb.direct.joypad_bits.right  = 0; break;
				case 'z':
				case 'w':  gb.direct.joypad_bits.a      = 0; break;
				case 'x':  gb.direct.joypad_bits.b      = 0; break;
				case 'q':  quit_to_menu = true;              break;
				default: break;
				}
			}
		} /* frame loop */

		Serial.printf("\nEmulation ended - returning to menu\n");
		/* core1 is still alive running loop1(); it simply blocks on the FIFO
		 * again until the next game starts. Nothing to tear down. */
	} /* while(true) */
}

void loop(void)
{
	/* Everything runs from setup() on core0 and loop1() on core1. */
}
