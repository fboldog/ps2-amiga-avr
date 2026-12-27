/* SPDX-License-Identifier: MIT */
#include "timer.h"

#include <avr/interrupt.h>
#include <avr/io.h>
#include <util/atomic.h>

static volatile uint16_t ms;

#if F_CPU / 64 / 1000 != 125
#error "Timer0 setup assumes an 8 MHz clock"
#endif

ISR(TIMER0_COMPA_vect)
{
    ms++;
}

void timer_init(void)
{
    TCCR0A = _BV(WGM01);                /* CTC */
    OCR0A = F_CPU / 64 / 1000 - 1;
    TCCR0B = _BV(CS01) | _BV(CS00);     /* clk/64 */
    TIMSK0 = _BV(OCIE0A);
}

uint16_t ticks_isr(void)
{
    return ms;
}

uint16_t ticks(void)
{
    uint16_t t;

    ATOMIC_BLOCK(ATOMIC_RESTORESTATE)
        t = ms;
    return t;
}
