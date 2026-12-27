# ps2amiga-avr

Replacement firmware for **U206**, the ATmega88 on the A4000TX (an ATX-format Amiga
4000D board). It lets you use a PS/2 keyboard as the Amiga keyboard.

> [!WARNING]
> **Not yet tested on real hardware.** It passes its tests in a simulator, but the pin
> connections and pull-ups have not been measured on a board. See
> [PLAN.md](PLAN.md) before flashing.

## Problems fixed from the original firmware

"Tested" means in the simulator only. Nothing has run on a real board yet.

### Likely causes of the reported faults

| Original problem | What you would see | This firmware | Tested |
|---|---|---|---|
| Can miss the keyboard's last clock pulse after an LED command | Keyboard locks up after Caps Lock until power-off | Handled in the clock interrupt, so it is not missed | Yes, 10-16.7 kHz keyboards |
| Never gets back in step after a partial byte | Every later key is wrong or missing | Starts afresh after a 2 ms gap | Yes |
| Holding Caps Lock counts as repeated presses | Caps Lock flips on and off | Counts as one press | Yes |
| Can mistake key data for the reply to an LED command | Stuck or lost keys | Replies and keys are kept apart | Yes |

### PS/2 side

- **Damaged bytes:** parity errors were ignored. Now the keyboard is asked to resend.
  *Tested.*
- **Fast typing or a slow Amiga:** the buffer could overflow. Now the keyboard is
  paused, and if the Amiga stops listening, the final key states are sent afterwards so
  no key sticks. *Tested.*
- **Replugging the keyboard:** held keys are released and the LEDs are set again.
  *Key release tested.*

### Amiga side

- **Lost keys:** a key was dropped if the Amiga did not acknowledge it. Now the
  firmware gets back in sync and resends it. *Tested.*
- **Short acknowledges:** these were checked for only about every 90 us (estimated) and
  could be missed. Now a 2 us pulse is caught. *Tested.*
- **Power-up codes:** never sent before. Now sent, including any keys held at the time.
  *Tested.*
- **Reset:** held for at least 500 ms, as the Amiga manual requires, instead of about
  100 ms. *Tested.*
- **Line driving:** lines were driven high and could fight the Amiga over KDAT. Now they
  are only pulled low or released. *Tested, but relies on the board's pull-ups, which
  have not been measured.*

### Other changes

- A watchdog restarts the chip if the firmware hangs. *Not tested.*
- Added keys: the ISO key next to left Shift, F11, Scroll Lock as keypad `)`, and Menu
  as right Amiga.
- Pause no longer types a stray keypad `(`.
- The firmware stays silent until it hears a PS/2 keyboard. *Tested.*

### Not proven yet

- **Keyboard compatibility:** the clock problem may explain why some keyboards
  misbehaved, but the reported models, such as the Cherry RS 6000 M, are untested.
- **Real-world lockups:** the simulated lockup fits the reported "5-8 presses", but has
  not been confirmed on a board.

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
