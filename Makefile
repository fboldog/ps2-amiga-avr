# PS/2 to Amiga keyboard firmware for U206 (ATmega88) on the A4000TX.
# There is deliberately no flash target yet: see PLAN.md, step 2.
MCU   := atmega88
F_CPU := 8000000UL
CFLAGS := -std=gnu11 -Os -g -Wall -Wextra -Werror -ffunction-sections -fdata-sections
SRC := $(wildcard src/*.c)
HDR := $(wildcard src/*.h)
B := build

all: $(B)/ps2amiga.hex size

$(B)/ps2amiga.elf: $(SRC) $(HDR) Makefile | $(B)
	avr-gcc -mmcu=$(MCU) -DF_CPU=$(F_CPU) $(CFLAGS) -flto -Wl,--gc-sections -o $@ $(SRC)

$(B)/ps2amiga.hex: $(B)/ps2amiga.elf
	avr-objcopy -j .text -j .data -O ihex $< $@

size: $(B)/ps2amiga.elf
	avr-size -A $< | grep -E '\.(text|data|bss)'

# Decoder and key logic, on the PC
test: $(B)/test_keys
	$<

$(B)/test_keys: test/test_keys.c src/decode.c src/keys.c $(HDR) | $(B)
	$(CC) -std=gnu11 -g -Wall -Wextra -Isrc -fsanitize=address,undefined -o $@ $(filter %.c,$^)

# Whole firmware against simulated keyboard and Amiga.
# Needs a built simavr tree: make simtest SIMAVR=/path/to/simavr
SIMLIB = $(firstword $(wildcard $(SIMAVR)/simavr/obj-*/libsimavr.a))
simtest: $(B)/test_sim $(B)/ps2amiga.elf
	$(B)/test_sim $(B)/ps2amiga.elf

$(B)/test_sim: test/test_sim.c | $(B)
	$(CC) -std=gnu11 -g -O2 -Wall -I$(SIMAVR)/simavr/sim -o $@ $< $(SIMLIB) -lelf -lm

$(B):
	mkdir -p $@

clean:
	rm -rf $(B)

.PHONY: all size test simtest clean
