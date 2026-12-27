/* SPDX-License-Identifier: MIT */
/*
 * Runs the real firmware in simavr against a model of a PS/2 keyboard and of the
 * Amiga's keyboard port. All four lines are open collector with pull-ups; the
 * test fails if the firmware ever drives one high.
 */
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "avr_ioport.h"
#include "sim_avr.h"
#include "sim_elf.h"

enum { PCLK = 2, KCLK = 3, PDAT = 4, KDAT = 5 };
#define US(n) ((n) * 8ull)
#define DDRD 0x2A
#define PORTD 0x2B

static const char *elf;
static avr_t *avr;
static int failures;
static bool line[8], ext_low[8];
static unsigned driven_high, crashed, bad_timing, collisions;    /* all runs */

/* ---- PS/2 keyboard ---- */
static struct {
    uint8_t q[64]; int n;           /* bytes to send */
    enum { K_IDLE, K_SEND, K_RECV } st;
    int step; uint64_t at, high_since, sent_at;
    uint16_t frame, rx; uint8_t last;
    uint8_t host[256]; int nhost;   /* bytes received from the firmware */
    bool want_mask; uint8_t leds;
    bool mute, refuse;              /* never answer; answer FE */
    int corrupt;                    /* flip parity of the n-th next byte */
    int cut;                        /* stop after n clocks, once, and forget the byte */
    int half;                       /* half clock period, us */
    int aborted, bad_rx;
} kb;

static void kb_put(int n, ...)
{
    va_list a; va_start(a, n);
    while (n--) kb.q[kb.n++] = va_arg(a, int);
    va_end(a);
}
static void kb_front(uint8_t b)
{
    memmove(kb.q + 1, kb.q, kb.n++); kb.q[0] = b;
}
static uint16_t mkframe(uint8_t b)
{
    return b << 1 | (__builtin_parity(b) ? 0 : 1 << 9) | 1 << 10;
}
static void kb_command(uint8_t b)
{
    kb.host[kb.nhost++ & 255] = b;
    if (kb.mute) return;
    if (b == 0xFE) { kb_front(kb.last); return; }
    if (kb.refuse) { kb_front(0xFE); return; }
    if (kb.want_mask && b < 0x80) { kb.leds = b; kb.want_mask = false; }
    else kb.want_mask = b == 0xED;
    if (b == 0xF2) { kb_front(0x83); kb_front(0xAB); }   /* keyboard ID */
    kb_front(0xFA);
}
static void kb_run(uint64_t t)
{
    if (!line[PCLK] || ext_low[PCLK]) kb.high_since = t;
    if (t < kb.at) return;
    switch (kb.st) {
    case K_IDLE:
        if (!line[PCLK] || t - kb.high_since < US(50)) break;
        if (!line[PDAT]) { kb.st = K_RECV; kb.step = 0; kb.rx = 0; break; }
        if (!kb.n) break;
        kb.st = K_SEND; kb.step = 0; kb.frame = mkframe(kb.q[0]);
        if (kb.corrupt && !--kb.corrupt) kb.frame ^= 1 << 9;
        break;
    case K_SEND:                    /* 3 phases per bit: data, clock low, clock high */
        if (kb.step % 3 < 2 && !ext_low[PCLK] && !line[PCLK]) {
            ext_low[PDAT] = false; kb.st = K_IDLE; kb.aborted++; break;
        }
        if (kb.step % 3 == 0) { ext_low[PDAT] = !(kb.frame >> (kb.step / 3) & 1); kb.at = t + US(kb.half / 2); }
        if (kb.step % 3 == 1) { ext_low[PCLK] = true; kb.at = t + US(kb.half); }
        if (kb.step % 3 == 2) { ext_low[PCLK] = false; kb.at = t + US(kb.half / 2); }
        kb.step++;
        if (kb.step == 33 || (kb.cut && kb.step == 3 * kb.cut)) {
            ext_low[PDAT] = false; kb.cut = 0;
            kb.last = kb.q[0]; memmove(kb.q, kb.q + 1, --kb.n);
            kb.st = K_IDLE; kb.sent_at = t; kb.at = t + US(200);
        }
        break;
    case K_RECV:                    /* 11 clocks; the firmware changes data while low */
        if (kb.step % 2 == 0) {
            if (kb.step == 20) ext_low[PDAT] = true;
            ext_low[PCLK] = true;
        } else {
            if (kb.step < 20) kb.rx |= line[PDAT] << (kb.step / 2);
            ext_low[PCLK] = false;
        }
        kb.at = t + US(kb.half);
        if (++kb.step == 22) {
            uint8_t b = kb.rx;
            ext_low[PDAT] = false; kb.st = K_IDLE; kb.at = t + US(1000);
            if (kb.rx >> 9 != 1 || (__builtin_popcount(kb.rx & 0x1FF) & 1) == 0) kb.bad_rx++;
            else kb_command(b);
        }
        break;
    }
}

/* ---- Amiga ---- */
static struct {
    uint8_t got[1024]; int n;
    int bits; uint8_t sh;
    bool deaf; int skip_ack; int ack_us, delay_us;
    uint64_t ack_at, ack_end, fell, data_at;
    unsigned clocks, resets; double reset_ms;
    bool pk, pd;
} am;

static void am_run(uint64_t t)
{
    if (line[KDAT] != am.pd) { am.pd = line[KDAT]; am.data_at = t; }
    if (am.pk && !line[KCLK]) {
        am.fell = t; am.clocks++;
        if (ext_low[KDAT]) collisions++;
        if (t - am.data_at < US(18)) bad_timing++;
    }
    if (!am.pk && line[KCLK]) {
        if (t - am.fell > US(100000)) { am.resets++; am.reset_ms = (t - am.fell) / 8e3; am.bits = 0; }
        else {
            if (t - am.fell < US(18) || t - am.data_at < US(36)) bad_timing++;
            if (!am.deaf) {
                am.sh = am.sh << 1 | !line[KDAT];
                if (++am.bits == 8) {
                    am.bits = 0;
                    am.got[am.n++ & 1023] = am.sh >> 1 | am.sh << 7;
                    if (am.skip_ack) am.skip_ack--;
                    else { am.ack_at = t + US(am.delay_us); am.ack_end = am.ack_at + US(am.ack_us); }
                }
            }
        }
    }
    am.pk = line[KCLK];
    ext_low[KDAT] = t >= am.ack_at && t < am.ack_end;
}

/* ---- harness ---- */
static void run_ms(double ms)
{
    uint64_t end = avr->cycle + (uint64_t)(ms * 8000);
    while (avr->cycle < end) {
        int s = avr_run(avr);
        if (s == cpu_Done || s == cpu_Crashed) { crashed++; return; }
        uint8_t ddr = avr->data[DDRD], port = avr->data[PORTD];
        if (ddr & port) driven_high++;
        for (int pass = 0; pass < 2; pass++) {
            for (int p = PCLK; p <= KDAT; p++) {
                bool v = !((ddr & ~port) >> p & 1) && !ext_low[p];
                if (v != line[p]) {
                    line[p] = v;
                    avr_raise_irq(avr_io_getirq(avr, AVR_IOCTL_IOPORT_GETIRQ('D'), p), v);
                }
            }
            if (!pass) { kb_run(avr->cycle); am_run(avr->cycle); }
        }
    }
}
static void boot(void)
{
    static elf_firmware_t f;
    memset(&f, 0, sizeof f);
    if (elf_read_firmware(elf, &f)) {
        fprintf(stderr, "cannot load %s (was simavr built with libelf?)\n", elf);
        exit(2);
    }
    avr = avr_make_mcu_by_name("atmega88");
    avr_init(avr);
    f.frequency = 8000000;
    avr_load_firmware(avr, &f);
    avr->log = 0;
    memset(&kb, 0, sizeof kb); memset(&am, 0, sizeof am); memset(ext_low, 0, sizeof ext_low);
    kb.half = 40; am.ack_us = 85; am.delay_us = 30; am.pk = am.pd = true;
    for (int p = PCLK; p <= KDAT; p++) {
        line[p] = true;
        avr_raise_irq(avr_io_getirq(avr, AVR_IOCTL_IOPORT_GETIRQ('D'), p), 1);
    }
}
static void check(const char *name, bool ok)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    failures += !ok;
}
static void expect(const char *name, int n, ...)
{
    bool ok = n == am.n;
    va_list a; va_start(a, n);
    for (int i = 0; i < n; i++) ok &= am.got[i] == va_arg(a, int);
    va_end(a);
    check(name, ok);
    if (!ok) { printf("     got:"); for (int i = 0; i < am.n; i++) printf(" %02x", am.got[i]); puts(""); }
    am.n = 0;
}
static void start(void)     /* normal power-up, ready to type */
{
    boot(); run_ms(300); kb_put(1, 0xAA); run_ms(1500); am.n = 0; kb.nhost = 0;
}

static void quiet(avr_t *a, const int level, const char *f, va_list ap) { (void)a; (void)level; (void)f; (void)ap; }

int main(int argc, char **argv)
{
    elf = argv[1];
    avr_global_logger_set(quiet);

    boot(); run_ms(3000);
    check("silent until a PS/2 keyboard is heard", !am.clocks && !kb.nhost);
    kb_put(1, 0xAA); run_ms(1500);
    /* 8 sync clocks make one garbage FF, then the power-up stream */
    expect("power-up: sync, FD, FE", 3, 0xFF, 0xFD, 0xFE);
    check("LEDs set to off", kb.nhost == 2 && kb.host[0] == 0xED && kb.host[1] == 0 && !kb.bad_rx);

    start(); kb_put(3, 0x1C, 0xF0, 0x1C); run_ms(50);
    expect("A press and release", 2, 0x20, 0xA0);
    kb_put(9, 0x83, 0xF0, 0x83, 0xE0, 0x75, 0xE0, 0xF0, 0x75, 0x1C); run_ms(100);
    expect("F7, cursor up, A", 5, 0x56, 0xD6, 0x4C, 0xCC, 0x20);

    start(); kb_put(1, 0x58); run_ms(60); kb_put(4, 0x58, 0x58, 0xF0, 0x58); run_ms(60);
    expect("Caps held: one code", 1, 0x62);
    check("Caps LED on", kb.leds == 4);
    kb_put(3, 0x58, 0xF0, 0x58); run_ms(80);
    expect("Caps off", 1, 0xE2);
    check("Caps LED off", kb.leds == 0);

    start(); bool seq = true;
    for (int i = 0; i < 50; i++) {
        /* release lands at varying times around the LED command */
        kb_put(1, 0x58); run_ms(18 + i * 0.37); kb_put(2, 0xF0, 0x58); run_ms(25);
        kb_put(3, 0x1C, 0xF0, 0x1C); run_ms(15);
    }
    run_ms(200);
    for (int i = 0; i < 50; i++)
        seq &= am.got[3*i] == (i & 1 ? 0xE2 : 0x62) && am.got[3*i+1] == 0x20 && am.got[3*i+2] == 0xA0;
    check("50 rapid Caps presses with typing", seq && am.n == 150 && kb.leds == 0);

    start(); kb.corrupt = 3; kb_put(6, 0x1C, 0xF0, 0x1C, 0x32, 0xF0, 0x32); run_ms(100);
    expect("parity error is resent", 4, 0x20, 0xA0, 0x35, 0xB5);
    check("one FE sent", kb.nhost == 1 && kb.host[0] == 0xFE);

    start(); kb.cut = 4; kb_put(1, 0x1C); run_ms(20); kb_put(3, 0x1C, 0xF0, 0x1C); run_ms(50);
    expect("recovers after a 4-bit fragment", 2, 0x20, 0xA0);

    start(); kb.mute = true; kb_put(3, 0x58, 0xF0, 0x58); run_ms(1000); kb_put(2, 0x1C, 0x32); run_ms(50);
    expect("keyboard ignores LED commands", 3, 0x62, 0x20, 0x35);
    start(); kb.refuse = true; kb_put(3, 0x58, 0xF0, 0x58); run_ms(1000); kb_put(2, 0x1C, 0x32); run_ms(50);
    expect("keyboard refuses LED commands", 3, 0x62, 0x20, 0x35);

    start(); kb_put(2, 0x12, 0x1C); run_ms(50); kb_put(1, 0xAA); run_ms(300); kb_put(1, 0x32); run_ms(50);
    expect("replug releases held keys", 5, 0x60, 0x20, 0xA0, 0xE0, 0x35);

    start(); am.ack_us = 2; am.delay_us = 60; kb_put(3, 0x1C, 0xF0, 0x1C); run_ms(50);
    expect("2 us acknowledge is seen", 2, 0x20, 0xA0);
    start(); am.ack_us = 9000; kb_put(3, 0x1C, 0xF0, 0x1C); run_ms(100);
    expect("waits for a long acknowledge", 2, 0x20, 0xA0);

    /* Out of step, the Amiga acknowledges in mid-byte. That one collision is ours. */
    unsigned before = collisions;
    start(); am.bits = 3; kb_put(3, 0x1C, 0xF0, 0x1C); run_ms(2500);
    check("lost sync: only the forced collision", collisions - before <= 1);
    collisions = before;
    check("lost sync: garbage is a release", am.n == 5 && am.got[0] != 0x20 && (am.got[1] & 0x80));
    check("lost sync: F9, then the lost code", am.got[am.n-3] == 0xF9 && am.got[am.n-2] == 0x20 && am.got[am.n-1] == 0xA0);

    start(); am.deaf = true;
    static const uint8_t keys[] = {0x1c,0x32,0x21,0x23,0x24,0x2b,0x34,0x33,0x43,0x3b,0x42,0x4b,0x3a,0x31,0x44,0x4d,0x15,0x2d,0x1b,0x2c};
    for (int i = 0; i < 20; i++) { kb_put(3, keys[i], 0xF0, keys[i]); run_ms(10); }
    kb_put(1, 0x16); run_ms(100);
    am.deaf = false; am.bits = 0; run_ms(3000);
    bool down[128] = {0}; int held = 0;
    for (int i = 0; i < am.n; i++) if (am.got[i] < 0xF9) down[am.got[i] & 127] = !(am.got[i] & 128);
    for (int i = 0; i < 128; i++) held += down[i];
    check("hung Amiga: no stuck keys afterwards", held == 1 && down[1]);
    am.deaf = true; kb_put(5, 0x14, 0xE0, 0x1F, 0xE0, 0x27); run_ms(300);
    check("hung Amiga can still be reset", !line[KCLK]);

    start(); kb_put(3, 0x58, 0xF0, 0x58); run_ms(80); am.n = 0;
    kb_put(5, 0x14, 0xE0, 0x1F, 0xE0, 0x27); run_ms(50);
    kb_put(3, 0xE0, 0xF0, 0x27); run_ms(2500);
    check("reset: KCLK low for 500 ms or more", am.resets == 1 && am.reset_ms >= 500 && am.reset_ms < 510);
    check("reset: Caps LED off", kb.leds == 0);
    expect("reset: power-up stream with held keys", 7, 0x63, 0x66, 0xFF, 0xFD, 0x63, 0x66, 0xFE);
    kb_put(5, 0xF0, 0x14, 0xE0, 0xF0, 0x1F); run_ms(50);
    expect("reset: later releases", 2, 0xE3, 0xE6);
    kb_put(5, 0x14, 0xE0, 0x1F, 0xE0, 0x27); run_ms(1500);
    check("reset held while chord is held", !line[KCLK]);

    /* burst faster than the Amiga takes them: clock must be held, nothing lost */
    start(); am.ack_us = 20000;
    for (int i = 0; i < 9; i++) kb_put(3, keys[i], 0xF0, keys[i]);
    run_ms(1000);
    check("27-byte burst with a slow Amiga", am.n == 18);

    for (int h = 30; h <= 50; h += 10) {
        start(); kb.half = h; kb_put(1, 0x58); run_ms(100); kb_put(4, 0xF0, 0x58, 0x1C, 0x32); run_ms(100);
        char s[64]; snprintf(s, sizeof s, "PS/2 half clock %d us, both directions", h);
        expect(s, 3, 0x62, 0x20, 0x35); check("  LED command understood", kb.leds == 4 && !kb.bad_rx);
    }

    check("no line ever driven high", !driven_high);
    check("KCLK/KDAT timing, and never sending during an acknowledge", !bad_timing && !collisions);
    check("no crash", !crashed);
    printf(failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures != 0;
}
