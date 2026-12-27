/* SPDX-License-Identifier: MIT */
#ifndef TIMER_H
#define TIMER_H

#include <stdint.h>

void timer_init(void);
uint16_t ticks(void);       /* milliseconds, wraps */
uint16_t ticks_isr(void);   /* same, only with interrupts off */

#endif
