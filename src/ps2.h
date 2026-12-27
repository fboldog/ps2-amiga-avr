/*
 * SPDX-License-Identifier: MIT
 *
 * PS/2 host side for AVR. Behaviour (parity check, FE resend, FA/FE command
 * states) follows ps2in.c and ps2in.pio of ps2x2pico:
 * Copyright (c) 2024 No0ne (https://github.com/No0ne)
 * Full licence text: LICENSE.MIT
 */
#ifndef PS2_H
#define PS2_H

#include <stdbool.h>
#include <stdint.h>

void ps2_init(void);

/* Next received byte, if any. */
bool ps2_read(uint8_t *byte);

/* Housekeeping: finishes sends, answers bad frames with FE. Call often. */
void ps2_task(void);

/* Start sending a command byte. False if the bus is busy: try again later. */
bool ps2_send(uint8_t byte);

typedef enum { PS2_TX_BUSY, PS2_TX_OK, PS2_TX_FAILED } ps2_tx_t;
ps2_tx_t ps2_tx_status(void);

#endif
