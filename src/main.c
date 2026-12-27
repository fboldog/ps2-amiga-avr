/*
 * SPDX-License-Identifier: MIT
 *
 * PS/2 host side for AVR. Behaviour (parity check, FE resend, FA/FE command
 * states) follows ps2in.c and ps2in.pio of ps2x2pico:
 * Copyright (c) 2024 No0ne (https://github.com/No0ne)
 * Full licence text: LICENSE.MIT
 */
#include <stdbool.h>
#include <stdint.h>

#include <avr/interrupt.h>
#include <avr/io.h>
#include <avr/wdt.h>

#include "amiga.h"
#include "decode.h"
#include "keys.h"
#include "ps2.h"
#include "timer.h"

#define REPLY_TIMEOUT_MS  100u
#define COMMAND_TRIES     3u
#define PREFIX_TIMEOUT_MS 100u
#define SETTLE_MS         20u   /* pause after the keyboard's self-test */

#define PS2_LED_CAPS 0x04

/* LED command: ED, FA, mask, FA */
static enum { IDLE, ED_TX, ED_REPLY, MASK_READY, MASK_TX, MASK_REPLY } led_state;
static uint8_t led_mask;        /* being sent */
static uint8_t led_shown = 0xFF;
static uint8_t led_tries;
static uint16_t led_since;

static bool online;
static uint16_t last_byte;

static void led_failed(void)
{
    led_state = IDLE;
    if (++led_tries >= COMMAND_TRIES) {
        led_shown = led_mask;   /* give up until the next change */
        led_tries = 0;
    }
}

static void led_restart(void)
{
    led_state = IDLE;
    led_shown = 0xFF;
    led_tries = 0;
}

static void led_task(void)
{
    uint8_t wanted = keys_caps_lock() ? PS2_LED_CAPS : 0;
    uint16_t now = ticks();
    ps2_tx_t tx = ps2_tx_status();

    switch (led_state) {
    case IDLE:
        if (wanted == led_shown || decode_pending() ||
            (uint16_t)(now - last_byte) < SETTLE_MS)
            break;
        led_mask = wanted;
        if (ps2_send(0xED))
            led_state = ED_TX;
        break;
    case MASK_READY:
        if (ps2_send(led_mask))
            led_state = MASK_TX;
        else if ((uint16_t)(now - led_since) > REPLY_TIMEOUT_MS)
            led_failed();
        break;
    case ED_TX:
    case MASK_TX:
        if (tx == PS2_TX_FAILED) {
            led_failed();
        } else if (tx == PS2_TX_OK) {
            led_since = now;
            led_state++;
        }
        break;
    case ED_REPLY:
    case MASK_REPLY:
        if ((uint16_t)(now - led_since) > REPLY_TIMEOUT_MS)
            led_failed();
        break;
    }
}

/* True if the byte belonged to the LED command. FA and FE are never keys. */
static bool led_reply(uint8_t byte)
{
    if (byte != 0xFA && byte != 0xFE)
        return false;
    if (byte == 0xFE) {
        if (led_state != IDLE)
            led_failed();
    } else if (led_state == ED_REPLY || led_state == ED_TX) {
        led_since = ticks();
        led_state = MASK_READY;
    } else if (led_state == MASK_REPLY || led_state == MASK_TX) {
        led_shown = led_mask;
        led_tries = 0;
        led_state = IDLE;
    }
    return true;
}

static void keyboard_byte(uint8_t byte)
{
    uint8_t code;
    bool up;

    if (!online) {
        online = true;
        amiga_start();
    }

    if (led_reply(byte))
        return;

    switch (byte) {
    case 0xAA:                  /* self-test passed: just plugged in or reset */
        decode_reset();
        keys_release_all();
        led_restart();
        return;
    case 0x00:                  /* keyboard overrun: events were lost */
    case 0xFF:
        decode_reset();
        keys_release_all();
        return;
    }

    if (decode_byte(byte, &code, &up))
        keys_event(code, up);
}

int main(void)
{
    uint8_t byte;

    MCUSR = 0;
    wdt_enable(WDTO_250MS);

    /* Every line released, and no internal pull-ups, as in the original. */
    DDRD = 0;
    PORTD = 0;
    MCUCR |= _BV(PUD);

    timer_init();
    amiga_init();
    ps2_init();
    sei();

    for (;;) {
        wdt_reset();
        ps2_task();
        while (ps2_read(&byte)) {
            last_byte = ticks();
            keyboard_byte(byte);
        }
        if (decode_pending() && (uint16_t)(ticks() - last_byte) > PREFIX_TIMEOUT_MS)
            decode_reset();
        if (online)             /* never talk first: see amiga.h */
            led_task();
        amiga_task();
    }
}
