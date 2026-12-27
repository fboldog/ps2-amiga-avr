/*
 * SPDX-License-Identifier: EPL-2.0
 *
 * PS/2 scan code set 2 to Amiga keycodes.
 * Derived from amigahid-pico, (c) 2021 just nine <nine@aphlor.org>,
 * https://github.com/borb/amigahid-pico
 * Licence text: https://spdx.org/licenses/EPL-2.0
 */
#ifndef DECODE_H
#define DECODE_H

#include <stdbool.h>
#include <stdint.h>

/* Feed one scan code byte. True when it completes a mapped key event. */
bool decode_byte(uint8_t byte, uint8_t *amiga_code, bool *up);

/* True while in the middle of a multi-byte sequence. */
bool decode_pending(void);
void decode_reset(void);

#endif
