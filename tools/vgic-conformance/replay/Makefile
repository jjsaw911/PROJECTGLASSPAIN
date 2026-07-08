# Host build of hv_vgic.c + replay driver.
#
# hv_vgic.c is copied into build/ so its quote-includes miss the real m1n1
# headers sitting next to it in the vendor tree and resolve to shim-include/
# instead. -O0: hv_vgic.c has a known falling-off-non-void path (do_iar1 with
# an out-of-range LR) that -O2 could turn into a trap.

VENDOR := ../../../vendor/m1n1_windows/src
BUILD  := build

CC     := clang
CFLAGS := -O0 -g -Wall -I shim-include -I $(BUILD) -DENABLE_VGIC_MODULE \
          -Wno-unused-parameter -Wno-unused-variable -Wno-unused-but-set-variable

all: $(BUILD)/replay

$(BUILD):
	mkdir -p $@

$(BUILD)/hv_vgic.c: $(VENDOR)/hv_vgic.c | $(BUILD)
	cp $< $@

$(BUILD)/hv_vgic.h: $(VENDOR)/hv_vgic.h | $(BUILD)
	cp $< $@

$(BUILD)/hv_vgic.o: $(BUILD)/hv_vgic.c $(BUILD)/hv_vgic.h
	$(CC) $(CFLAGS) -Wno-format -Wno-c23-extensions -Wno-parentheses \
	    -Wno-tautological-constant-out-of-range-compare -c -o $@ $<

$(BUILD)/%.o: %.c | $(BUILD)
	$(CC) $(CFLAGS) -c -o $@ $<

$(BUILD)/replay: $(BUILD)/replay.o $(BUILD)/shim.o $(BUILD)/hv_vgic.o
	$(CC) -o $@ $^

clean:
	rm -rf $(BUILD)

.PHONY: all clean
