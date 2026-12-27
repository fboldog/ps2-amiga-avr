# A4000TX U206 replacement keyboard firmware: plan and handoff

Written 2026-12-27, carried over from a conversation in `~/source/repos/ps2x2pico`.
Status: **new firmware written and passing in simulation. Never run on hardware; pins not
yet confirmed by multimeter, so do not flash it.**

## Goal

Write new firmware for **U206**, the ATmega88 (ATmega88-20AU, 8 KB flash, 1 KB
SRAM, 512 B EEPROM) already fitted on the A4000TX, an ATX-format Amiga 4000D
board. It converts a PS/2 keyboard to the Amiga keyboard protocol. No new
hardware is intended.

- Approach: PS/2 input logic based on `ps2x2pico`, Amiga output logic based on
  `amigahid-pico`, rewritten for AVR.
- Keyboard only. The PS/2 mouse is handled by a separate chip (U976, PIC16F84).
- USB is out of scope: the ATmega88 has no USB hardware.
- J200=AMIGA (original Amiga keyboard) must keep working.

## Next step

Step 2: confirm the pin map below with a multimeter **before flashing anything**.
A wrong pin could make two outputs drive each other.

Power off, ATX PSU unplugged, continuity mode. Pin numbers are TQFP-32, from memory.

| Check | From | Expected to reach |
|---|---|---|
| PS/2 clock | U206 pin 32 (PD2) | CN175 keyboard clock (mini-DIN pin 5), via U207 and/or ER175/176 |
| PS/2 data | U206 pin 2 (PD4) | CN175 keyboard data (mini-DIN pin 1), same route |
| KCLK | U206 pin 1 (PD3) | CIA U300 CNT, possibly via U207 |
| KDAT | U206 pin 9 (PD5) | CIA U300 SP, possibly via U207 |
| Pull-ups | R202 (4k7 network) | +5V on one side, the four signals above on the other |
| J200 | centre pin | U207 control pins 5, 6, 12, 13; also check U206 pin 29 (reset) |

U207 is an analogue switch, open when unpowered: also check each side of it
separately (switch pairs 1-2, 3-4, 8-9, 10-11; pin 7 GND, pin 14 +5V).

## Needed from the user

- [x] Original `.hex` file: `original/a4000tx_data/Logic/U206_ATMEGA88.hex`
- [ ] Multimeter results for the table above
- [ ] Marking on Y206 (BOM and firmware timing both say 8 MHz)
- [ ] Board revision (the supplied files are for rev 1.1), and any faults seen
- [ ] Optional read-only backup from the chip (change `usbasp` if needed):

```sh
avrdude -c usbasp -p m88 -B 125kHz -U flash:r:u206_flash.hex:i -U eeprom:r:u206_eeprom.hex:i -U lfuse:r:-:h -U hfuse:r:-:h -U efuse:r:-:h -U lock:r:-:h
```

If lock bits are set, the flash readback is not valid. In that case do not
erase the chip unless a known-good hex is available.

## Original firmware analysis (2026-12-27)

File: `U206_ATMEGA88.hex`, 2062 bytes, avr-gcc style code, SHA-256 `584dad8f...5f64d9`.
Static disassembly only; nothing was run on hardware. Addresses are byte addresses.

### Origin

Derived from [jtsiomb/a500kbd](https://github.com/jtsiomb/a500kbd) (John Tsiombikas,
GPL-3.0-or-later; compared with commit `bf892d8`, found by the user). The main loop,
key state flags, buffer, PS/2 and Amiga routines and timings match. Its `defs.h`
gives the same pins: D2 PS/2 clock, D3 Amiga clock, D4 PS/2 data, D5 Amiga data.

A4000TX changes seen in the hex: 8 MHz instead of 14.7456 MHz, reset by holding KCLK
instead of using D6, no drive LED (D7), no serial output, startup wait and F2 added,
resync no longer called, different key map.

**Source for the A4000TX variant:** [reinauer/a500kbd](https://github.com/reinauer/a500kbd)
(commit `8c37208`, build with `make -C fw HESE=1`, GPL). Compared with the shipped hex:
- Same pins, startup (wait for a byte, F2, LEDs), 100 ms KCLK reset, unused resync and
  missing FD/FE as found in the disassembly. Its two key tables are byte-identical.
- Built with avr-gcc 16.2.0 it is not the same binary. In the simulator it survives
  Caps taps at 10-12.5 kHz but locks up at 16.7 kHz (12/12). The shipped hex already
  fails at 11.1 kHz. So the race is in the source, and its margin depends on the compiler.
- Held Caps Lock sent 8 codes for 10 repeats, confirming defect 2.
- Its Makefile sets low fuse **0xE2 (internal oscillator)**. The board notes say 0xE6 for
  the 8 MHz crystal. **Keep 0xE6** and do not run its `make fuses`.
- It has no A4000TX schematic, so J200/U207 and the pull-ups are still unknown.

**Decision (user, 2026-12-27): stay with ps2x2pico and amigahid-pico as the code base.**
Use a500kbd only as evidence for wiring and behaviour; do not copy its GPL code.

### Pins and clock

| Pin | Function | Evidence |
|---|---|---|
| PD2 / INT0 | PS/2 clock | falling-edge ISR at 0x368 collects 11-bit frames; held low 100 us before sending |
| PD4 | PS/2 data | sampled in that ISR; driven with ED/F2 command bits |
| PD3 / INT1 | KCLK | 20 us low pulse per bit; held low for the reset chord |
| PD5 | KDAT | set before each KCLK pulse; polled for the Amiga's acknowledge |

- No other port pin is read or driven. There is no separate reset or LED output.
- Clock is 8 MHz: Timer0 is clk/256 and the ms conversion divides by 122
  (8 MHz / 65536 = 122.07 Hz). BOM: Y206 8 MHz, C208/C209 22 pF.
- Internal pull-ups are globally disabled (PUD), so the lines depend on external
  pull-ups. Probably R202; not confirmed.

### J200

The firmware **never reads J200**; it behaves the same in both positions. U207, a
74HCT4066 quad analogue switch, sits directly opposite U206, with J200 beside it.
Hypothesis: J200 controls U207, connecting CN175 either to U206 or straight to the
Amiga lines. Whether U206 is isolated or held in reset in AMIGA mode is not known.
Until measured, new firmware must leave all four lines released when idle.

### Startup

1. All port D pins inputs; timer and both interrupts on.
2. Waits **forever** for one byte from the keyboard (normally AA). Sends no reset.
3. Sends F2 (identify) and reads two bytes, then sends ED 00 (LEDs off).
4. Main loop. It **never sends FD/FE** or a sync pulse to the Amiga. A sync routine
   exists at 0xE8 but nothing calls it.

### Amiga side

- Bits 6..0 then up/down, KDAT low = 1. 20 us setup, 20 us KCLK low, 20 us high.
- An extra 20 us KDAT low pulse plus 100 us gap comes before each byte.
- Reset chord: KCLK low for about **100 ms** with interrupts off, then keys are
  discarded for 1 s. Our design uses 500 ms or more.
- Reset chord is Ctrl + left GUI + right GUI. Right Ctrl also acts as right Amiga.

### Defects found

1. **PS/2 framing never recovers.** The bit counter (0x20B) has no timeout and is not
   cleared when a command is sent. One glitch, or an LED update that interrupts a
   byte, shifts every later byte. Modelled on the PC: after a 4-bit fragment,
   `1C F0 1C` decodes as `C4 04 C7`. It normally lasts until power-off.
2. **Caps Lock auto-repeat is not filtered.** Holding it toggles Caps and sends an
   ED command on every repeat, which gives defect 1 many chances.
3. **LED replies are mixed with key data.** The next byte is taken as the reply, so
   a queued F0 can be lost, turning a release into a press (stuck key).
4. Parity is calculated but never checked; no resend (FE); ring overflow not checked.
5. Amiga acknowledge is polled about every 90 us (estimate), so short pulses can be
   missed. After the 143 ms timeout the key is lost: no resync, no F9.
6. KCLK/KDAT are driven **high** as well as low. The next byte can start while the
   Amiga still holds KDAT low, so both drive the line.
7. No watchdog.

**Caps Lock crash, reproduced in simulation (simavr, original hex).** While sending an
LED command the original polls with a slow loop (32-bit divide; about 90 us by
estimate). If the keyboard's clock period is shorter than that, it misses the final
acknowledge clock and counts it as the start of a new byte. By defect 1 it then never
recovers. Repeated Caps taps, 12 runs of up to 10 taps per clock speed:

| Keyboard clock | Original locked up | New firmware |
|---|---|---|
| 12.5, 14.3, 16.7 kHz | 12/12, on the first tap | 0/12 |
| 11.1 kHz | 8/12, after 1-10 taps | 0/12 |
| 10.0 kHz | 0/12 | 0/12 |

This fits both the "5-8 presses" report and the keyboard-dependent behaviour. Only a
power-off clears it. The hex contains **no SPM instruction and no EEPROM access**, so
flash corruption is unlikely.

The original also gives correct codes in the simulator with the pin map above.

### Key map differences in the original

- Not mapped: ISO key 0x61 (Amiga 0x30), F11, Scroll Lock, Menu (E0 2F), Print Screen.
- F12 = Help; Num Lock = keypad `(` (0x5A); Page Down/Up, Home, End, Insert = keypad
  3/9/7/1/0. Pause also produces 0x5A, as a side effect.
- Amiga 0x2B (ISO key next to Return) and keypad `)` (0x5B) cannot be typed.

## Unknown

- Copper connections: the pin map above comes from code, not from the board
- J200/U207 wiring, and the state of U206 when J200=AMIGA
- Which lines have pull-ups, and their values
- What PD6 and PD7 connect to (reset and drive LED upstream; unused in this hex).
  Keep them as inputs.

The supplied PCB Explorer has component positions and silkscreen only, no nets.
No A4000TX schematic was found. The forum says the design started from the
A4000CR, whose schematic is at
<https://www.amigawiki.org/dnl/schematics/A4000CR_Rd.pdf> (not read; may not match).

## Reported on the forum (not checked on hardware)

Working programming command from one user (**this erases and writes the chip**):

```sh
avrdude -v -c usbasp -p m88 -B 125kHz -e -U flash:w:U206_ATMEGA88.hex -U lfuse:w:0xe6:m -U hfuse:w:0xdf:m -U efuse:w:0xf9:m
```

| Fuse | Value | Meaning (decoded from memory; check the datasheet) |
|---|---|---|
| low | 0xE6 | Full-swing oscillator, divide-by-8 off. Start-up setting looks like "ceramic resonator, BOD enabled" with no extra delay, although BOD is off |
| high | 0xDF | SPI programming on, reset pin on, watchdog not forced, **brown-out detection off** |
| extended | 0xF9 (notes file: 0x01, same three used bits) | Reset vector at address 0 (no bootloader start) |

`-B 125kHz` is the programmer speed, not the MCU clock.

- **Caps Lock:** 5-8 presses in a row crashed the chip for one user, who then had
  to reprogram it. See "Defects found" for the likely cause.
- **Compatibility:** Cherry RS 6000 M did not work with J200=PC; Siemens and
  Toshiba keyboards behaved strangely; IBM worked. Page 24 has a longer table.
- **Stuck keys:** repeated or stuck keys were reported.
- **Connector:** some PS/2 plugs do not seat fully because of 3D-printed I/O
  shields, so rule that out before blaming firmware.

AmiBay thread: <https://www.amibay.com/threads/a4000tx-atx-amiga-motherboard.104099/>
(p. 22 fuses and Caps Lock, p. 24 J200 and compatibility, p. 25 A4000CR origin,
p. 31 mouse PIC). Only pages 1, 3, 10, 18, 22, 24, 25, 26 and 31 were read.

## Source material

### `~/source/repos/ps2x2pico` (MIT)

- `src/ps2in.c`: PS/2 host logic: parity, resend, command/ACK states, reset
- `src/ps2in.pio`: bit-level receive/send; becomes a clock-edge interrupt
- `src/scancodes.c`: `hid2ps2_2`, `mod2ps2_2`, `ext_code_keys_1_2`,
  `ext_code_modifier_keys_1_2`, `pause_make_2`, `prt_scn_*_2`

`ps2in.c` passes keyboard bytes through and does **not** decode scancodes.

### `~/source/repos/amigahid-pico` (EPL-2.0)

- `src/platform/amiga/keyboard.h`: Amiga keycodes, `mapHidToAmiga`, `mapHidModToAmiga`
- `src/platform/amiga/keyboard_serial_io.c`: bit timing, startup, Caps Lock, reset
- `doc/hardware.md`: big-box Amigas reset by holding KCLK low, with no reset line

Known gaps there: it does not check the Amiga's acknowledge pulse, waits a fixed
5 ms per key, and sleeps 500 ms during reset.

### Licensing

Keep both copyright notices. Code derived from amigahid-pico stays EPL-2.0. Use the
original U206 firmware only to learn wiring and behaviour; do not copy its code.

## Design

**PS/2 input**
- Interrupt on PS/2 clock falling edge, 11-bit frames, parity check, frame timeout;
  clear the bit counter whenever we inhibit the clock or send
- Small ring buffer; hold PS/2 clock low when it is nearly full
- Host-to-keyboard sending for reset (FF), LEDs (ED) and resend (FE)
- Tolerate slow startup, missing replies and hot-plug (AA at any time)

**Decoder (scan code set 2)**
- Handle E0, F0 and the E1 Pause sequence; ignore fake shifts (E0 12, E0 59)
- One PROGMEM table from set 2 to Amiga codes, plus a short E0 list. F7 is 0x83,
  outside a 0x00-0x7F table.
- 16-byte key-state map to drop PS/2 auto-repeat: the Amiga does its own repeat,
  and repeated Caps Lock would otherwise toggle

**Amiga output** (timer-driven, no long blocking waits)
- Open-collector style: PORT bit 0, switch DDR only
- Send order: bits 6,5,4,3,2,1,0, then up/down; KDAT low means 1
- Per bit, from amigahid-pico: 20 us data setup, 20 us KCLK low, 50 us high
- After each byte release KDAT and wait for the Amiga to pull it low. From the
  Hardware Reference Manual, from memory, so verify: detect pulses of 1 us or
  more; 143 ms timeout; then clock out single 1 bits until acknowledged, send
  F9 (lost sync) and repeat the lost code. Latch the pulse with an interrupt.
- Startup: FD (init power), then FE (end power-up)

**Special keys**
- Caps Lock: send down when turning on, up when turning off; ignore the key's own
  release; update the PS/2 LED
- Ctrl + left Amiga + right Amiga: hold KCLK low for at least 500 ms using a timer,
  release once the chord is released. Clear queued keys and Caps Lock state.
- Right Amiga is right GUI (E0 27) or Menu (E0 2F), as in amigahid-pico

**Robustness**
- Watchdog on, no EEPROM writes, no self-programming (SPM) code
- Consider brown-out detection and a longer crystal start-up time (low fuse 0xF7,
  check the datasheet), after confirming clock and supply. Treat this as a separate, explicit fuse change.
- Keep the board's external clock source; do not switch to the internal oscillator

**Size estimate, not measured:** 2-3 KB flash, under 200 B RAM.

## Implementation (2026-12-27)

| File | Content | Licence |
|---|---|---|
| `src/config.h` | Pins (unconfirmed) | MIT |
| `src/ps2.c` | PS/2 receive/send, parity, FE resend; after ps2x2pico | MIT |
| `src/main.c` | Main loop, LED command, hot-plug | MIT |
| `src/decode.c`, `src/amiga_keys.h` | Set 2 to Amiga table, from both projects | EPL-2.0 |
| `src/keys.c` | Key state, Caps Lock, chord, queue | EPL-2.0 |
| `src/amiga.c` | Amiga serial, acknowledge, resync, reset | EPL-2.0 |

Size: 2958 B flash (36%), 123 B static RAM (12%).

Choices made:
- **Silent until a valid PS/2 byte arrives**, on all four lines, because J200/U207 is
  not measured. An original keyboard should therefore be left alone with J200=AMIGA.
- Right Ctrl, right GUI and Menu are all right Amiga. Right Ctrl keeps the original
  board behaviour, for keyboards without the others (amigahid-pico uses Ctrl).
- F12 = Help, Num Lock = keypad `(`, Page/Home/End/Insert = keypad, as the original.
- New: Scroll Lock = keypad `)`, ISO key next to left Shift = 0x30, F11 = 0x2B.
- Pause and Print Screen do nothing.
- If the Amiga stops listening and the queue fills, the final key state is sent
  afterwards, so no key stays stuck. The reset chord still works then.
- Reset warning (0x78) is not implemented; the manual says some A1000/A2000 only.
- Amiga timings checked against the Hardware Reference Manual, appendix G.

Build and test:

```sh
make                                  # build/ps2amiga.hex
make test                             # decoder and key logic on the PC
make simtest SIMAVR=/path/to/simavr   # needs a built simavr source tree
```

`simtest` runs the real hex against modelled keyboard and Amiga. It cannot show wiring
mistakes, pull-up strength, noise or quirks of real keyboards.

## Steps

1. [x] Analyse the original hex; record pins, clock and J200 behaviour here
2. [ ] User confirms the pin map by multimeter
3. [x] Makefile and pin header (`-mmcu=atmega88`)
4. [x] Decoder and key table, with tests that run on the PC
5. [x] PS/2 receive/send (simulated only)
6. [x] Amiga send, acknowledge, resync, startup and reset (simulated only)
7. [x] Build; check size against 8 KB / 1 KB
8. [ ] Back up the chip, flash, test on the board

Hardware tests: every key, held keys, 50 rapid Caps Lock presses, reset chord, cold
start, keyboard hot-plug, a known-problem keyboard, and J200=AMIGA.

Tools: `avr-gcc` 16.2.0, `avr-size` and `avrdude` are installed; `simavr` is not
(it was built from source in a temporary directory for the tests).
