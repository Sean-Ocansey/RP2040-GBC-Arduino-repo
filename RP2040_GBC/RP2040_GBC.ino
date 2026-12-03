/*
 * RP2040_GBC — Game Boy Color emulator for the Raspberry Pi Pico (Arduino).
 *
 * All implementation lives in game.cpp. It is kept in a .cpp (not this .ino)
 * so the Arduino sketch preprocessor does not inject auto-generated function
 * prototypes into the emulator's extern "C" glue, which would break the build.
 *
 * See README.md for wiring, flash settings, and controls.
 */
