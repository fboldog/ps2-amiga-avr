/*
 * SPDX-License-Identifier: EPL-2.0
 *
 * Key state, Caps Lock, reset chord and the queue towards the Amiga.
 * Derived from amigahid-pico, (c) 2021 just nine <nine@aphlor.org>,
 * https://github.com/borb/amigahid-pico
 * Licence text: https://spdx.org/licenses/EPL-2.0
 */
#include "keys.h"

#include <string.h>

#include "amiga_keys.h"

#define QUEUE_SIZE 32u      /* power of two */
#define MAP_BYTES  ((AMIGA_KEY_COUNT + 7) / 8)

static uint8_t queue[QUEUE_SIZE];
static uint8_t head, tail;

/* Caps Lock's bit here means "locked"; every other bit means "held". */
static uint8_t down[MAP_BYTES];     /* what the keyboard says */
static uint8_t sent[MAP_BYTES];     /* what has been queued for the Amiga */
static bool caps_held;

/* Set when the queue could not follow. Once it has drained, the differences
 * between the maps are sent, so a lost release cannot leave a key stuck. */
static bool resync;

static bool get(const uint8_t *map, uint8_t code)
{
    return map[code >> 3] & (1 << (code & 7));
}

static void put(uint8_t *map, uint8_t code, bool on)
{
    uint8_t mask = 1 << (code & 7);

    if (on)
        map[code >> 3] |= mask;
    else
        map[code >> 3] &= (uint8_t)~mask;
}

static void change(uint8_t code, bool on)
{
    uint8_t next = (head + 1) & (QUEUE_SIZE - 1);

    put(down, code, on);
    if (resync)
        return;
    if (next == tail) {
        resync = true;
        return;
    }
    queue[head] = on ? code : code | AMIGA_KEY_UP;
    head = next;
    put(sent, code, on);
}

void keys_event(uint8_t code, bool up)
{
    if (code >= AMIGA_KEY_COUNT)
        return;

    if (code == AMIGA_CAPSLOCK) {
        /* Down when the lock turns on, up when it turns off, nothing on release. */
        if (!up && !caps_held)
            change(code, !get(down, code));
        caps_held = !up;
        return;
    }

    if (get(down, code) == up)
        change(code, !up);
}

void keys_release_all(void)
{
    caps_held = false;
    for (uint8_t code = 0; code < AMIGA_KEY_COUNT; code++)
        if (code != AMIGA_CAPSLOCK && get(down, code))
            change(code, false);
}

bool keys_pop(uint8_t *code)
{
    if (head == tail && resync) {
        resync = false;
        for (uint8_t c = 0; c < AMIGA_KEY_COUNT && !resync; c++)
            if (get(down, c) != get(sent, c))
                change(c, get(down, c));
    }
    if (head == tail)
        return false;
    *code = queue[tail];
    tail = (tail + 1) & (QUEUE_SIZE - 1);
    return true;
}

void keys_restart(void)
{
    head = tail = 0;
    memset(sent, 0, sizeof(sent));
    put(down, AMIGA_CAPSLOCK, false);
    resync = true;
}

bool keys_caps_lock(void)
{
    return get(down, AMIGA_CAPSLOCK);
}

bool keys_reset_chord(void)
{
    return get(down, AMIGA_CTRL) && get(down, AMIGA_LAMIGA) && get(down, AMIGA_RAMIGA);
}
