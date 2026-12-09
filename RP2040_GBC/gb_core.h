/**
 * gb_core.h
 *
 * The bridge between the C++ Arduino sketch and the C emulator core.
 *
 * Including this gives the sketch the emulator's *types* (struct gb_s, the
 * enums, etc.) and *function prototypes* -- but none of the bodies, because we
 * define PEANUT_GB_HEADER_ONLY before pulling peanut_gb.h in. Everything is
 * wrapped in extern "C" so the prototypes get C linkage and therefore match
 * the symbols compiled by gb_core.c.
 *
 * The system headers that peanut_gb.h needs are included first, OUTSIDE the
 * extern "C" block, so that their C++-aware include guards do the right thing
 * (you must never pull a C++ standard header in from inside extern "C").
 */

#ifndef GB_CORE_H
#define GB_CORE_H

#include "gb_config.h"

#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Declarations-only view of the emulator. */
#ifndef PEANUT_GB_HEADER_ONLY
#define PEANUT_GB_HEADER_ONLY
#endif
#include "peanut_gb.h"
/* Debug: read emulated memory (defined in gb_core.c). */
uint8_t __gb_read(struct gb_s *gb, uint16_t addr);

/* ---- Palette API (bodies compiled in gb_core.c via gbcolors.h) ----
 * gbcolors.h itself is NOT included here to avoid pulling its function
 * bodies into a second translation unit, so we restate the small public
 * surface. These signatures must match gbcolors.h exactly. */
typedef uint16_t palette_t[3][4];

void get_colour_palette(palette_t selected_palette,
                        uint8_t table_entry,
                        uint8_t shuffling_flags);

void auto_assign_palette(uint16_t palette[3][4],
                        uint8_t game_checksum,
                        const char *game_title);

void manual_assign_palette(palette_t palette, uint8_t selection);

#if PEANUT_FULL_GBC_SUPPORT
/* ---- Game Boy Color colour modes (bodies in gb_core.c) ----
 * mode is one of the GB_CGB_COLOUR_* values in gb_config.h. Setting it also
 * recomputes the current game's palettes, so the change shows at once. */
uint16_t gb_cgb_colour(uint16_t bgr555);
void gb_set_cgb_colour_mode(struct gb_s *gb, uint8_t mode);
uint8_t gb_get_cgb_colour_mode(void);
#endif

#ifdef __cplusplus
}
#endif

#endif /* GB_CORE_H */
