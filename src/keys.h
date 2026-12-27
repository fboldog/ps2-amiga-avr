/*
 * SPDX-License-Identifier: EPL-2.0
 *
 * Key state, Caps Lock, reset chord and the queue towards the Amiga.
 * Derived from amigahid-pico, (c) 2021 just nine <nine@aphlor.org>,
 * https://github.com/borb/amigahid-pico
 * Licence text: https://spdx.org/licenses/EPL-2.0
 */
#ifndef KEYS_H
#define KEYS_H

#include <stdbool.h>
#include <stdint.h>

/* A decoded key event. Repeats of a held key are ignored. */
void keys_event(uint8_t code, bool up);

/* The keyboard was replugged or lost events: nothing is held any more. */
void keys_release_all(void);

/* Next code for the Amiga, with AMIGA_KEY_UP on release. */
bool keys_pop(uint8_t *code);

/* The Amiga restarts: forget what it was told, Caps Lock off, and queue the
 * keys that are still held. */
void keys_restart(void);

bool keys_caps_lock(void);
bool keys_reset_chord(void);

#endif
