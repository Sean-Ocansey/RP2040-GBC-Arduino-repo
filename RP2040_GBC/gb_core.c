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
