/*
 * SPDX-License-Identifier: EPL-2.0
 *
 * PS/2 scan code set 2 to Amiga keycodes.
 * Derived from amigahid-pico, (c) 2021 just nine <nine@aphlor.org>,
 * https://github.com/borb/amigahid-pico
 * Licence text: https://spdx.org/licenses/EPL-2.0
 */
#include "decode.h"

#include "amiga_keys.h"

#ifdef __AVR__
#include <avr/pgmspace.h>
#else
#define PROGMEM
#define pgm_read_byte(p) (*(p))
#endif

/*
 * Tables combine hid2ps2_2 from ps2x2pico (MIT, (c) 2024 No0ne, (c) 2023 Dustin
 * Hoffman, (c) 2024 Bernd Strobel, see LICENSE.MIT) with mapHidToAmiga from
 * amigahid-pico. The keys with a comment are choices made for this board.
 *
 * Entries are stored inverted, so that a missing one (0) reads as AMIGA_UNKNOWN.
 */
#define K(code) ((uint8_t)~(code))

static const uint8_t base_map[] PROGMEM = {
    [0x01] = K(AMIGA_F9),
    [0x03] = K(AMIGA_F5),
    [0x04] = K(AMIGA_F3),
    [0x05] = K(AMIGA_F1),
    [0x06] = K(AMIGA_F2),
    [0x07] = K(AMIGA_HELP), // F12
    [0x09] = K(AMIGA_F10),
    [0x0a] = K(AMIGA_F8),
    [0x0b] = K(AMIGA_F6),
    [0x0c] = K(AMIGA_F4),
    [0x0d] = K(AMIGA_TAB),
    [0x0e] = K(AMIGA_BACKTICK),
    [0x11] = K(AMIGA_LALT),
    [0x12] = K(AMIGA_LSHIFT),
    [0x14] = K(AMIGA_CTRL),
    [0x15] = K(AMIGA_Q),
    [0x16] = K(AMIGA_ONE),
    [0x1a] = K(AMIGA_Z),
    [0x1b] = K(AMIGA_S),
    [0x1c] = K(AMIGA_A),
    [0x1d] = K(AMIGA_W),
    [0x1e] = K(AMIGA_TWO),
    [0x21] = K(AMIGA_C),
    [0x22] = K(AMIGA_X),
    [0x23] = K(AMIGA_D),
    [0x24] = K(AMIGA_E),
    [0x25] = K(AMIGA_FOUR),
    [0x26] = K(AMIGA_THREE),
    [0x29] = K(AMIGA_SPACE),
    [0x2a] = K(AMIGA_V),
    [0x2b] = K(AMIGA_F),
    [0x2c] = K(AMIGA_T),
    [0x2d] = K(AMIGA_R),
    [0x2e] = K(AMIGA_FIVE),
    [0x31] = K(AMIGA_N),
    [0x32] = K(AMIGA_B),
    [0x33] = K(AMIGA_H),
    [0x34] = K(AMIGA_G),
    [0x35] = K(AMIGA_Y),
    [0x36] = K(AMIGA_SIX),
    [0x3a] = K(AMIGA_M),
    [0x3b] = K(AMIGA_J),
    [0x3c] = K(AMIGA_U),
    [0x3d] = K(AMIGA_SEVEN),
    [0x3e] = K(AMIGA_EIGHT),
    [0x41] = K(AMIGA_COMMA),
    [0x42] = K(AMIGA_K),
    [0x43] = K(AMIGA_I),
    [0x44] = K(AMIGA_O),
    [0x45] = K(AMIGA_ZERO),
    [0x46] = K(AMIGA_NINE),
    [0x49] = K(AMIGA_PERIOD),
    [0x4a] = K(AMIGA_SLASH),
    [0x4b] = K(AMIGA_L),
    [0x4c] = K(AMIGA_SEMICOLON),
    [0x4d] = K(AMIGA_P),
    [0x4e] = K(AMIGA_DASH),
    [0x52] = K(AMIGA_QUOTE),
    [0x54] = K(AMIGA_OSQPARENS),
    [0x55] = K(AMIGA_EQUALS),
    [0x58] = K(AMIGA_CAPSLOCK),
    [0x59] = K(AMIGA_RSHIFT),
    [0x5a] = K(AMIGA_RETURN),
    [0x5b] = K(AMIGA_CSQPARENS),
    [0x5d] = K(AMIGA_BACKSLASH),
    [0x61] = K(AMIGA_INTLSHIFT), // ISO key next to left Shift
    [0x66] = K(AMIGA_BACKSP),
    [0x69] = K(AMIGA_KPONE),
    [0x6b] = K(AMIGA_KPFOUR),
    [0x6c] = K(AMIGA_KPSEVEN),
    [0x70] = K(AMIGA_KPZERO),
    [0x71] = K(AMIGA_KPPERIOD),
    [0x72] = K(AMIGA_KPTWO),
    [0x73] = K(AMIGA_KPFIVE),
    [0x74] = K(AMIGA_KPSIX),
    [0x75] = K(AMIGA_KPEIGHT),
    [0x76] = K(AMIGA_ESC),
    [0x77] = K(AMIGA_KPOPAREN), // Num Lock
    [0x78] = K(AMIGA_INTLRET), // F11: Amiga ISO key next to Return
    [0x79] = K(AMIGA_KPPLUS),
    [0x7a] = K(AMIGA_KPTHREE),
    [0x7b] = K(AMIGA_KPDASH),
    [0x7c] = K(AMIGA_KPAST),
    [0x7d] = K(AMIGA_KPNINE),
    [0x7e] = K(AMIGA_KPCPAREN), // Scroll Lock
    [0x83] = K(AMIGA_F7), // F7
};

static const uint8_t ext_map[] PROGMEM = {   // after E0
    [0x11] = K(AMIGA_RALT),
    [0x14] = K(AMIGA_RAMIGA), // right Ctrl, for keyboards without right GUI or Menu
    [0x1f] = K(AMIGA_LAMIGA), // left GUI
    [0x27] = K(AMIGA_RAMIGA), // right GUI
    [0x2f] = K(AMIGA_RAMIGA), // Menu
    [0x4a] = K(AMIGA_KPSLASH),
    [0x5a] = K(AMIGA_KPENTER),
    [0x69] = K(AMIGA_KPONE), // End
    [0x6b] = K(AMIGA_LEFT),
    [0x6c] = K(AMIGA_KPSEVEN), // Home
    [0x70] = K(AMIGA_KPZERO), // Insert
    [0x71] = K(AMIGA_DELETE),
    [0x72] = K(AMIGA_DOWN),
    [0x74] = K(AMIGA_RIGHT),
    [0x75] = K(AMIGA_UP),
    [0x7a] = K(AMIGA_KPTHREE), // Page Down
    [0x7d] = K(AMIGA_KPNINE), // Page Up
};

static bool is_ext, is_break;
static uint8_t skip;    // bytes left in the E1 (Pause) sequence

void decode_reset(void)
{
    is_ext = is_break = false;
    skip = 0;
}

bool decode_pending(void)
{
    return is_ext || is_break || skip;
}

bool decode_byte(uint8_t byte, uint8_t *amiga_code, bool *up)
{
    uint8_t code = AMIGA_UNKNOWN;

    switch (byte) {
    case 0xe0:
        is_ext = true;
        return false;
    case 0xf0:
        is_break = true;
        return false;
    case 0xe1:              // Pause: E1 14 77, E1 F0 14 F0 77
        decode_reset();
        skip = 2;
        return false;
    }

    if (skip) {
        skip--;
        is_break = false;
        return false;
    }

    if (is_ext) {
        if (byte < sizeof(ext_map))
            code = (uint8_t)~pgm_read_byte(&ext_map[byte]);
    } else if (byte < sizeof(base_map)) {
        code = (uint8_t)~pgm_read_byte(&base_map[byte]);
    }

    *amiga_code = code;
    *up = is_break;
    decode_reset();
    return code != AMIGA_UNKNOWN;
}
