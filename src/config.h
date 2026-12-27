/*
 * SPDX-License-Identifier: MIT
 *
 * Board wiring and options for U206 (ATmega88, 8 MHz) on the A4000TX.
 *
 * NOT YET CONFIRMED BY MULTIMETER. The pins come from the original U206 hex and
 * match the project it was derived from. See PLAN.md before flashing.
 */
#ifndef CONFIG_H
#define CONFIG_H

#include <avr/io.h>

/* All four signals are on port D and are only ever driven low or released. */
#define PS2_CLK   PD2   /* INT0 */
#define AMI_KCLK  PD3
#define PS2_DAT   PD4
#define AMI_KDAT  PD5   /* PCINT21 */

#define PIN_LOW(p)      (DDRD |= _BV(p))    /* PORTD bit is always 0 */
#define PIN_RELEASE(p)  (DDRD &= (uint8_t)~_BV(p))
#define PIN_IS_HIGH(p)  (PIND & _BV(p))

#endif
