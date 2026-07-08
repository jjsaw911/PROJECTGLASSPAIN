CC      := clang --target=aarch64-none-elf
LD      := $(shell brew --prefix lld)/bin/ld.lld
CFLAGS  := -ffreestanding -nostdlib -O2 -Wall -Wextra -mgeneral-regs-only
BUILD   := build

OBJS := $(BUILD)/start.o $(BUILD)/main.o

all: $(BUILD)/vgic-test.elf

$(BUILD):
	mkdir -p $@

$(BUILD)/%.o: guest/%.S | $(BUILD)
	$(CC) $(CFLAGS) -c -o $@ $<

$(BUILD)/%.o: guest/%.c | $(BUILD)
	$(CC) $(CFLAGS) -c -o $@ $<

$(BUILD)/vgic-test.elf: $(OBJS) guest/linker.ld
	$(LD) -T guest/linker.ld -o $@ $(OBJS)

clean:
	rm -rf $(BUILD)

.PHONY: all clean
