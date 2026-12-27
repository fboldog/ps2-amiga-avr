# ps2amiga-avr

Replacement firmware for **U206**, the ATmega88 on the A4000TX (an ATX-format Amiga
4000D board). It lets you use a PS/2 keyboard as the Amiga keyboard.

> [!WARNING]
> **Not yet tested on real hardware.** It passes its tests in a simulator, but the pin
> connections and pull-ups have not been measured on a board. See
> [PLAN.md](PLAN.md) before flashing.

## Why

In the simulator, the original firmware can lock up after Caps Lock is pressed: it
misses a clock pulse from the keyboard and never gets back in step. Whether it happens
depends on the keyboard's clock speed. This firmware also:

- checks parity and asks the keyboard to resend damaged bytes
- recovers from partial bytes and from replugging the keyboard
- ignores auto-repeat, so holding Caps Lock does not toggle it
- follows the Amiga keyboard protocol: power-up codes, acknowledge, lost-sync recovery
- never drives a line high, only low or released
- stays silent until it hears a PS/2 keyboard

## Wiring

ATmega88 in TQFP-32, 8 MHz crystal. Pins are set in [src/config.h](src/config.h).

| Pin | Port | Signal |
|---|---|---|
| 32 | PD2 | PS/2 clock |
| 2 | PD4 | PS/2 data |
| 1 | PD3 | Amiga KCLK |
| 9 | PD5 | Amiga KDAT |

All four lines need external pull-ups; the internal ones are off.

## Special keys

| PS/2 key | Amiga key |
|---|---|
| Left Windows | Left Amiga |
| Right Windows, Menu, right Ctrl | Right Amiga |
| F12 | Help |
| Num Lock / Scroll Lock | Keypad `(` / `)` |
| Insert, End, Page Down, Home, Page Up | Keypad 0, 1, 3, 7, 9 |
| ISO key next to left Shift | The same key (0x30) |
| F11 | ISO key next to Return (0x2B) |

Pause and Print Screen do nothing. **Ctrl + left Amiga + right Amiga** resets the
Amiga for as long as you hold it, and at least 500 ms.

## Build

Needs `avr-gcc`, `avr-libc` and `make`; the tests also need a PC C compiler.

```sh
make          # build/ps2amiga.hex
make test     # decoder and key logic, on the PC
```

`make simtest` runs the real firmware against a simulated keyboard and Amiga. It needs
a built [simavr](https://github.com/buserror/simavr) source tree and libelf:

```sh
make simtest SIMAVR=/path/to/simavr
```

GitHub Actions runs all three and keeps the hex as a build artifact.

## Flashing

There is no flash target yet, on purpose. Measure the board first, and back up the
chip; [PLAN.md](PLAN.md) has the checks and the backup command. Keep the board's low
fuse at `0xE6` (external crystal).

## Credits and licences

- PS/2 side: based on [ps2x2pico](https://github.com/No0ne/ps2x2pico) by No0ne, MIT
  ([LICENSE.MIT](LICENSE.MIT))
- Amiga side: based on [amigahid-pico](https://github.com/borb/amigahid-pico) by nine,
  EPL-2.0 ([LICENSE.EPL-2.0](LICENSE.EPL-2.0))

Each source file names its licence. The original firmware and
[a500kbd](https://github.com/jtsiomb/a500kbd), which it derives from, were used only to
learn the wiring and behaviour. `PLAN.md` refers to vendor files in `original/`; they
have no stated licence and are not included.
