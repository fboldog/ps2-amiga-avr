/* SPDX-License-Identifier: EPL-2.0 */
/* PC tests for decode.c and keys.c */
#include <stdio.h>
#include <string.h>

#include "amiga_keys.h"
#include "decode.h"
#include "keys.h"

static int failures;

static void feed(const uint8_t *b, size_t n)
{
    uint8_t code;
    bool up;
    while (n--)
        if (decode_byte(*b++, &code, &up))
            keys_event(code, up);
}

static void expect(const char *name, const uint8_t *want, size_t n)
{
    uint8_t got[256], c;
    size_t m = 0;
    while (m < sizeof got && keys_pop(&c))
        got[m++] = c;
    bool ok = m == n && (!n || !memcmp(got, want, n));
    printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    if (!ok) {
        failures++;
        printf("     got:");
        for (size_t i = 0; i < m; i++) printf(" %02x", got[i]);
        printf("\n");
    }
}
#define B(...) (const uint8_t[]){__VA_ARGS__}, sizeof((const uint8_t[]){__VA_ARGS__})
#define CHECK(name, cond) do { bool o = (cond); printf("%s %s\n", o ? "ok  " : "FAIL", name); failures += !o; } while (0)

int main(void)
{
    feed(B(0x1c, 0xf0, 0x1c));               expect("A press, release", B(0x20, 0xa0));
    feed(B(0x1c, 0x1c, 0x1c, 0xf0, 0x1c));   expect("auto-repeat dropped", B(0x20, 0xa0));
    feed(B(0x83, 0xf0, 0x83));               expect("F7", B(0x56, 0xd6));
    feed(B(0x0e, 0xf0, 0x0e));               expect("backtick is code 0", B(0x00, 0x80));
    feed(B(0xe0, 0x75, 0xe0, 0xf0, 0x75));   expect("cursor up", B(0x4c, 0xcc));
    feed(B(0xe0, 0x12, 0xe0, 0x75, 0xe0, 0xf0, 0x75, 0xe0, 0xf0, 0x12));
                                             expect("fake shift ignored", B(0x4c, 0xcc));
    feed(B(0xe0, 0x12, 0xe0, 0x7c, 0xe0, 0xf0, 0x7c, 0xe0, 0xf0, 0x12));
                                             expect("Print Screen silent", NULL, 0);
    feed(B(0xe1, 0x14, 0x77, 0xe1, 0xf0, 0x14, 0xf0, 0x77, 0x1c, 0xf0, 0x1c));
                                             expect("Pause silent, next key intact", B(0x20, 0xa0));
    feed(B(0x58, 0x58, 0x58, 0xf0, 0x58));   expect("Caps held: one down", B(0x62));
    CHECK("Caps on", keys_caps_lock());
    feed(B(0x58, 0xf0, 0x58));               expect("Caps again: up", B(0xe2));
    CHECK("Caps off", !keys_caps_lock());
    for (int i = 0; i < 50; i++) {
        uint8_t c;
        feed(B(0x58, 0xf0, 0x58));
        CHECK("Caps x50 step", keys_pop(&c) && c == (i & 1 ? 0xe2 : 0x62));
    }

    feed(B(0x14, 0xe0, 0x1f));               CHECK("no chord yet", !keys_reset_chord());
    feed(B(0xe0, 0x2f));                     CHECK("chord with Menu", keys_reset_chord());
    feed(B(0xe0, 0xf0, 0x2f));               CHECK("chord released", !keys_reset_chord());
    feed(B(0x58, 0xf0, 0x58));
    keys_restart();
    CHECK("restart clears Caps", !keys_caps_lock());
    expect("restart resends held keys", B(0x63, 0x66));
    feed(B(0xf0, 0x14, 0xe0, 0xf0, 0x1f));   expect("then their releases", B(0xe3, 0xe6));

    /* Amiga not listening: 40 keys go down, all but A come up again */
    static const uint8_t many[] = {0x1c,0x32,0x21,0x23,0x24,0x2b,0x34,0x33,0x43,0x3b,0x42,0x4b,0x3a,0x31,0x44,0x4d,0x15,0x2d,0x1b,0x2c};
    for (int i = 0; i < 20; i++) feed(&many[i], 1);
    for (int i = 1; i < 20; i++) feed(B(0xf0, many[i]));
    uint8_t c, state[128] = {0}; int n = 0;
    while (keys_pop(&c)) { state[c & 0x7f] = !(c & 0x80); n++; }
    int stuck = 0;
    for (int i = 0; i < 128; i++) stuck += state[i];
    CHECK("overflow leaves only A down", stuck == 1 && state[0x20] && n > 31);
    feed(B(0x24)); keys_release_all();
    expect("replug releases everything", B(0x12, 0x92, 0xa0));

    /* No byte may map outside the Amiga's key range */
    bool ok = true;
    for (int e = 0; e < 2; e++) for (int b = 0; b < 256; b++) {
        uint8_t code; bool up;
        decode_reset();
        if (e) decode_byte(0xe0, &code, &up);
        if (decode_byte(b, &code, &up)) ok &= code < AMIGA_KEY_COUNT;
    }
    CHECK("all mapped codes valid", ok);
    printf(failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures != 0;
}
