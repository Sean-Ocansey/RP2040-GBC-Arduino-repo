/**
 * gb_core.c
 *
 * This is the ONE place the Peanut-GB emulator and the colour-palette tables
 * are actually *compiled* (their function bodies live here). It is a plain .c
 * file, so the Arduino toolchain builds it with the C compiler -- which is
 * exactly what this ~4300-line header expects. The rest of the project (the
 * .ino) only ever sees the *declarations*, through gb_core.h, so there is no
 * duplicate-definition problem and no "compile C as C++" breakage.
 *
 * Do not include peanut_gb.h or gbcolors.h from any other file with their
 * bodies enabled -- go through gb_core.h instead.
 */

#include "gb_config.h"

/* Peanut-GB's sound hooks (audio_read / audio_write) are resolved against
 * minigb_apu when ENABLE_SOUND is on. Declaring them here keeps the C
 * compiler happy regardless of the audio setting. */
#include "minigb_apu.h"

/* Full emulator: this pulls in every function body because
 * PEANUT_GB_HEADER_ONLY is NOT defined in this translation unit. */
#include "peanut_gb.h"

/* Automatic + manual Game Boy Color palette selection tables and helpers. */
#include "gbcolors.h"

#if PEANUT_FULL_GBC_SUPPORT
/* ---- Game Boy Color colour modes ----
 *
 * A Game Boy Color palette colour is 15-bit BGR555: red in bits 0-4, green in
 * bits 5-9, blue in bits 10-14. The ILI9225 takes RGB565 (red 11-15, green
 * 5-10, blue 0-4). Up to v11 the colours were packed as RGB555 instead, which
 * the LCD showed with red at half strength and green garbled: a blue cast.
 *
 * GB_CGB_COLOUR_EXACT    the colours exactly as the game sets them.
 * GB_CGB_COLOUR_GBC_LCD  the softer look of the real GBC screen, using the
 *                        widely used colour matrix from near's (byuu's)
 *                        "Color emulation" article, scaled so that full white
 *                        stays full white on this LCD.
 *
 * Conversion happens only when a game writes a palette colour (or the mode
 * changes), never per pixel, so neither mode costs any frame time.
 */
static uint8_t cgb_colour_mode = GB_CGB_COLOUR_DEFAULT;

uint16_t __not_in_flash_func(gb_cgb_colour)(uint16_t bgr555)
{
	const unsigned r = bgr555 & 0x1F;
	const unsigned g = (bgr555 >> 5) & 0x1F;
	const unsigned b = (bgr555 >> 10) & 0x1F;

	if (cgb_colour_mode == GB_CGB_COLOUR_GBC_LCD) {
		unsigned R = 26 * r +  4 * g +  2 * b;   /* each 0..992 */
		unsigned G =           24 * g +  8 * b;
		unsigned B =  6 * r +  4 * g + 22 * b;
		if (R > 960) R = 960;
		if (G > 960) G = 960;
		if (B > 960) B = 960;
		return (uint16_t)((((R * 31 + 480) / 960) << 11) |
		                  (((G * 63 + 480) / 960) << 5) |
		                   ((B * 31 + 480) / 960));
	}

	/* Exact: move each channel to its RGB565 place, copying green's top bit
	 * into the sixth green bit so that full green (31) becomes 63. */
	return (uint16_t)((r << 11) | (g << 6) | ((g >> 4) << 5) | b);
}

void gb_set_cgb_colour_mode(struct gb_s *gb, uint8_t mode)
{
	cgb_colour_mode = mode < GB_CGB_COLOUR_MODES ? mode : GB_CGB_COLOUR_DEFAULT;
	if (gb == NULL)
		return;

	/* Recompute the 32 background and 32 sprite colours already set. */
	for (unsigned i = 0; i < 0x20; i++) {
		gb->cgb.fixPalette[i] = gb_cgb_colour((uint16_t)
			(gb->cgb.BGPalette[2 * i] | (gb->cgb.BGPalette[2 * i + 1] << 8)));
		gb->cgb.fixPalette[0x20 + i] = gb_cgb_colour((uint16_t)
			(gb->cgb.OAMPalette[2 * i] | (gb->cgb.OAMPalette[2 * i + 1] << 8)));
	}
}

uint8_t gb_get_cgb_colour_mode(void)
{
	return cgb_colour_mode;
}
#endif /* PEANUT_FULL_GBC_SUPPORT */
