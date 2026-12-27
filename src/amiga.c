/*
 * SPDX-License-Identifier: EPL-2.0
 *
 * Amiga keyboard serial interface.
 * Derived from amigahid-pico, (c) 2021 just nine <nine@aphlor.org>,
 * https://github.com/borb/amigahid-pico
 * Licence text: https://spdx.org/licenses/EPL-2.0
 */
#include "amiga.h"

#include <stdbool.h>
#include <stdint.h>

#include <avr/io.h>
#include <util/delay.h>

#include "amiga_keys.h"
#include "config.h"
#include "keys.h"
#include "timer.h"

/* Amiga Hardware Reference Manual, appendix G. One is added to each time as a
 * tick may be almost over when it is read. */
#define ACK_TIMEOUT_MS (143 + 1)
#define RESET_HOLD_MS  (500 + 1)

static enum { OFF, SYNC, SYNC_ACK, READY, CODE_ACK, RESET } state;
static enum { SEND_INIT, SEND_HELD, RUNNING } phase;

static uint16_t since;
static uint8_t code;            /* being sent; kept until acknowledged */
static bool have_code;
static bool lost_sync;          /* F9 must go out before anything else */

static void send_bit(bool one)
{
    if (one)
        PIN_LOW(AMI_KDAT);      /* active low */
    else
        PIN_RELEASE(AMI_KDAT);
    _delay_us(20);
    PIN_LOW(AMI_KCLK);
    _delay_us(20);
    PIN_RELEASE(AMI_KCLK);
    _delay_us(20);
}

/* Release KDAT and arm the pin change flag, which latches pulses far shorter
 * than our polling interval. Its interrupt stays disabled. */
static void await_ack(void)
{
    PIN_RELEASE(AMI_KDAT);
    _delay_us(5);
    PCIFR = _BV(PCIF2);
    since = ticks();
}

static bool acked(void)
{
    return (PCIFR & _BV(PCIF2)) || !PIN_IS_HIGH(AMI_KDAT);
}

static void send_code(uint8_t c)
{
    /* Order 6-5-4-3-2-1-0-7 */
    uint8_t rotated = (uint8_t)(c << 1) | (c >> 7);

    for (uint8_t i = 0; i < 8; i++) {
        send_bit(rotated & 0x80);
        rotated <<= 1;
    }
    await_ack();
}

static void restart(void)
{
    keys_restart();
    phase = SEND_INIT;
    have_code = false;
    lost_sync = false;
}

static bool next_code(void)
{
    switch (phase) {
    case SEND_INIT:
        code = AMIGA_INITPOWER;
        phase = SEND_HELD;
        return true;
    case SEND_HELD:
        if (!keys_pop(&code)) {
            code = AMIGA_TERMPOWER;
            phase = RUNNING;
        }
        return true;
    default:
        return keys_pop(&code);
    }
}

void amiga_init(void)
{
    PCMSK2 = _BV(AMI_KDAT);     /* PCINT16..23 are PD0..7 */
}

void amiga_start(void)
{
    if (state != OFF)
        return;
    restart();
    state = SYNC;
}

void amiga_task(void)
{
    uint16_t elapsed = ticks() - since;

    if (state == OFF)
        return;

    if (state != RESET && keys_reset_chord()) {
        PIN_RELEASE(AMI_KDAT);
        PIN_LOW(AMI_KCLK);
        since = ticks();
        restart();
        state = RESET;
        return;
    }

    switch (state) {
    case SYNC:
        if (!PIN_IS_HIGH(AMI_KDAT))
            break;
        send_bit(true);
        await_ack();
        state = SYNC_ACK;
        break;

    case SYNC_ACK:
        if (acked())
            state = READY;
        else if (elapsed >= ACK_TIMEOUT_MS)
            state = SYNC;
        break;

    case READY:
        if (!PIN_IS_HIGH(AMI_KDAT))
            break;              /* the Amiga is still acknowledging */
        if (lost_sync) {
            send_code(AMIGA_LOSTSYNC);
        } else {
            if (!have_code && !(have_code = next_code()))
                break;
            send_code(code);
        }
        state = CODE_ACK;
        break;

    case CODE_ACK:
        if (acked()) {
            if (lost_sync)
                lost_sync = false;
            else
                have_code = false;
            state = READY;
        } else if (elapsed >= ACK_TIMEOUT_MS) {
            lost_sync = true;
            state = SYNC;
        }
        break;

    case RESET:
        if (elapsed >= RESET_HOLD_MS && !keys_reset_chord()) {
            PIN_RELEASE(AMI_KCLK);
            restart();
            state = SYNC;
        }
        break;

    default:
        break;
    }
}
