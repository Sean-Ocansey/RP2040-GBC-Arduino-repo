/**
 * gb_config.h
 *
 * Central compile-time configuration for the Peanut-GB core.
 *
 * IMPORTANT: These #defines change the memory layout of `struct gb_s`
 * (for example PEANUT_FULL_GBC_SUPPORT adds the whole `cgb` sub-struct).
 * The C side (gb_core.c) and the C++ side (the .ino, via gb_core.h) MUST
 * see identical values, otherwise the two translation units will disagree
 * about the size and field offsets of the emulator context and you will get
 * silent memory corruption. Keeping them in this one header guarantees they
 * match. Do not set these anywhere else.
 */

#ifndef GB_CONFIG_H
#define GB_CONFIG_H

/* Draw the LCD. Always on for a handheld. */
#define ENABLE_LCD                   1

/* Audio through the I2S amplifier (on since v10). Set to 0 (see the audio
 * section of the README) to build without the sound path. This value is read
 * by BOTH the Peanut-GB sound hooks and the sketch, so flip it here only. */
#ifndef ENABLE_SOUND
#define ENABLE_SOUND                 1
#endif

/* Full Game Boy Color support (CGB palettes, double-speed, VRAM/WRAM banks).
 * This is the whole point of the project, so leave it on. */
#define PEANUT_FULL_GBC_SUPPORT      1

/* More cycle-accurate LCD rendering. Costs a little speed, looks correct. */
#define PEANUT_GB_HIGH_LCD_ACCURACY  1

/* 15-bit colour output in the pixel data (needed for CGB and palettes). */
#define PEANUT_GB_12_COLOUR          1

/* We are little-endian on RP2040/RP2350. */
#define PEANUT_GB_IS_LITTLE_ENDIAN   1

/* No boot ROM. */
#define PEANUT_GB_USE_BIOS           0

/* Game Boy Color colour modes. In a GBC game, SELECT + LEFT/RIGHT switches
 * between them (in an original Game Boy game those buttons change palette).
 * Read by both the core (gb_core.c) and the sketch. */
#define GB_CGB_COLOUR_EXACT          0   /* exactly the colours the game sets */
#define GB_CGB_COLOUR_GBC_LCD        1   /* softer, like the original GBC screen */
#define GB_CGB_COLOUR_MODES          2
#define GB_CGB_COLOUR_DEFAULT        GB_CGB_COLOUR_EXACT   /* mode at power-up */

#endif /* GB_CONFIG_H */
