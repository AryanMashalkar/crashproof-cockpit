# Cross-compile with the QNX SDP 8.0 toolchain. First: source ~/qnx800/qnxsdp-env.sh
# ARCH=x86_64 for the stock QEMU image, ARCH=aarch64le for Raspberry Pi 4B.
ARCH ?= x86_64
CC = qcc -Vgcc_nto$(ARCH)
CFLAGS = -Wall -O2
BIN = build/$(ARCH)

all: $(BIN)/vehicle_speed $(BIN)/cluster $(BIN)/hog $(BIN)/ham_guard $(BIN)/bridge $(BIN)/rogue $(BIN)/sensor

$(BIN)/ham_guard: LDLIBS = -lham

$(BIN)/%: src/%.c kit/guard.h
	@mkdir -p $(BIN)
	$(CC) $(CFLAGS) -o $@ $< $(LDLIBS)

$(BIN)/sensor: examples/sensor.c kit/guard.h
	@mkdir -p $(BIN)
	$(CC) $(CFLAGS) -o $@ $<

clean:
	rm -rf build
