/*
 * SPDX-License-Identifier: EPL-2.0
 *
 * Amiga keyboard serial interface.
 * Derived from amigahid-pico, (c) 2021 just nine <nine@aphlor.org>,
 * https://github.com/borb/amigahid-pico
 * Licence text: https://spdx.org/licenses/EPL-2.0
 */
#ifndef AMIGA_SERIAL_H
#define AMIGA_SERIAL_H

/* The lines stay released until amiga_start(), called when a PS/2 keyboard has
 * been heard. With J200=AMIGA an original keyboard may own them. */
void amiga_init(void);
void amiga_start(void);
void amiga_task(void);

#endif
