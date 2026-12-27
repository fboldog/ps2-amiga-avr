/*
 * SPDX-License-Identifier: MIT
 *
 * PS/2 host side for AVR. Behaviour (parity check, FE resend, FA/FE command
 * states) follows ps2in.c and ps2in.pio of ps2x2pico:
 * Copyright (c) 2024 No0ne (https://github.com/No0ne)
 * Full licence text: LICENSE.MIT
 */
#include "ps2.h"

#include <avr/interrupt.h>
#include <avr/io.h>
#include <util/atomic.h>
#include <util/delay.h>

#include "config.h"
#include "timer.h"

#define RING_SIZE     16u   /* power of two */
#define RING_HIGH     12u   /* hold the clock low from here... */
#define RING_LOW      4u    /* ...until drained to here */
#define FRAME_GAP_MS  2u    /* longer than this between clocks: new frame */
#define TX_TIMEOUT_MS 30u
#define MAX_RESENDS   3u

enum { RX, TX, TX_DONE, TX_NAK };

static volatile uint8_t ring[RING_SIZE];
static volatile uint8_t head, tail;
static volatile uint8_t mode = RX;
static volatile uint8_t bits;       /* clock edges seen in this frame */
static volatile uint16_t last_edge;
static volatile bool held;          /* clock held low because the ring is full */
static volatile bool bad_frame;     /* clock held low until FE is sent */
static volatile bool got_good;      /* set by every valid frame */

static uint16_t tx_frame;           /* data, parity, stop; LSB first */
static uint16_t tx_start;
static ps2_tx_t tx_result = PS2_TX_OK;
static bool tx_is_resend;
static uint8_t resends;

static inline uint8_t ring_count(void)
{
    return (uint8_t)(head - tail) & (RING_SIZE - 1);
}

/* PS/2 clock falling edge. */
ISR(INT0_vect)
{
    static uint8_t shift, parity;
    bool data = PIN_IS_HIGH(PS2_DAT);
    uint16_t now = ticks_isr();

    if (PIN_IS_HIGH(PS2_CLK))
        return;                     /* glitch, not a clock */

    if (mode == TX) {
        last_edge = now;
        if (bits < 10) {
            if (tx_frame & 1)
                PIN_RELEASE(PS2_DAT);
            else
                PIN_LOW(PS2_DAT);
            tx_frame >>= 1;
            bits++;
        } else {
            mode = data ? TX_NAK : TX_DONE;
            bits = 0;
        }
        return;
    }

    /* A partial frame that went quiet must not shift the next one. */
    if ((uint16_t)(now - last_edge) >= FRAME_GAP_MS)
        bits = 0;
    last_edge = now;

    if (bits == 0) {
        if (!data) {                /* start bit */
            parity = 0;
            bits = 1;
        }
        return;
    }
    if (bits <= 8) {
        shift >>= 1;
        if (data) {
            shift |= 0x80;
            parity ^= 1;
        }
        bits++;
        return;
    }
    if (bits == 9) {
        if (data)
            parity ^= 1;
        bits++;
        return;
    }

    bits = 0;
    if (!data || !parity) {         /* bad stop bit or parity */
        bad_frame = true;
        PIN_LOW(PS2_CLK);           /* nothing may overtake the resend */
        return;
    }
    ring[head] = shift;
    head = (head + 1) & (RING_SIZE - 1);
    got_good = true;
    if (ring_count() >= RING_HIGH) {
        held = true;
        PIN_LOW(PS2_CLK);
    }
}

void ps2_init(void)
{
    EICRA = _BV(ISC01);             /* INT0 on falling edge */
    EIFR = _BV(INTF0);
    EIMSK = _BV(INT0);
}

bool ps2_read(uint8_t *byte)
{
    bool got = false;

    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        if (head != tail) {
            *byte = ring[tail];
            tail = (tail + 1) & (RING_SIZE - 1);
            got = true;
        }
        if (held && ring_count() <= RING_LOW) {
            held = false;
            if (!bad_frame && mode == RX)
                PIN_RELEASE(PS2_CLK);
        }
    }
    return got;
}

static void begin_tx(uint8_t byte)
{
    uint8_t p = byte;

    p ^= p >> 4;
    p ^= p >> 2;
    p ^= p >> 1;

    /* Hold the clock for over 100 us, with its interrupt off as we cause the edge. */
    EIMSK &= (uint8_t)~_BV(INT0);
    PIN_LOW(PS2_CLK);
    _delay_us(120);

    tx_frame = 0x200 | byte | ((p & 1) ? 0 : 0x100);
    bits = 0;
    mode = TX;
    held = false;
    bad_frame = false;
    tx_start = ticks();
    tx_result = PS2_TX_BUSY;

    PIN_LOW(PS2_DAT);               /* start bit */
    _delay_us(5);
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        EIFR = _BV(INTF0);
        PIN_RELEASE(PS2_CLK);
        EIMSK |= _BV(INT0);
    }
}

bool ps2_send(uint8_t byte)
{
    bool idle;

    if (tx_result == PS2_TX_BUSY)
        return false;
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        idle = mode == RX && head == tail && !bad_frame && !held &&
               PIN_IS_HIGH(PS2_CLK) && PIN_IS_HIGH(PS2_DAT) &&
               (uint16_t)(ticks_isr() - last_edge) >= FRAME_GAP_MS;
    }
    if (!idle)
        return false;
    tx_is_resend = false;
    begin_tx(byte);
    return true;
}

ps2_tx_t ps2_tx_status(void)
{
    /* An FE we send on our own must not look like the caller's command. */
    return tx_is_resend ? PS2_TX_OK : tx_result;
}

void ps2_task(void)
{
    static bool heard;
    uint8_t m = mode;

    if (tx_result == PS2_TX_BUSY) {
        if (m == TX_DONE) {
            tx_result = PS2_TX_OK;
            mode = RX;
        } else if (m == TX_NAK || (uint16_t)(ticks() - tx_start) > TX_TIMEOUT_MS) {
            /* Abort: release data and hold the clock so the keyboard gives up too. */
            EIMSK &= (uint8_t)~_BV(INT0);
            PIN_RELEASE(PS2_DAT);
            PIN_LOW(PS2_CLK);
            _delay_us(120);
            bits = 0;
            mode = RX;
            ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
                EIFR = _BV(INTF0);
                PIN_RELEASE(PS2_CLK);
                EIMSK |= _BV(INT0);
            }
            tx_result = PS2_TX_FAILED;
        }
        return;
    }

    if (got_good) {
        got_good = false;
        heard = true;
        resends = 0;
    }

    if (bad_frame) {
        /* Never talk to a bus that has not yet delivered a valid frame. */
        if (heard && resends < MAX_RESENDS) {
            resends++;
            tx_is_resend = true;
            begin_tx(0xFE);
        } else {
            bad_frame = false;
            if (!held)
                PIN_RELEASE(PS2_CLK);
        }
    }
}
