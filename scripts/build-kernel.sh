#!/usr/bin/env bash
# Build kernel8-rpi4.img (Pi 4 / 400), kernel_2712.img (Pi 5 / 500) and kernel8.img (Pi 3, for tests in QEMU).
set -euo pipefail
. "$(dirname "$0")/env.sh"
for r in ${MODELS:-4 5 3}; do
	B=$WORK/build/rpi$r; mkdir -p "$B/core"
	case $r in 4) CPU=cortex-a72;; 5) CPU=cortex-a76;; *) CPU=cortex-a53;; esac
	make -s -j"$(nproc)" -C "$B/core" -f "$PD_ROOT/core/Makefile" ROOT="$PD_ROOT" BOX="$WORK/86Box" \
		PREFIX=aarch64-none-elf- CPU=$CPU VERSION="$VERSION" core.o
	rm -f "$B/kernel.o"		# the version is compiled in
	make -s -j"$(nproc)" -C "$B" -f "$PD_ROOT/kernel/Makefile" SRC="$PD_ROOT/kernel" \
		CIRCLEHOME="$WORK/circle$r" CORE="$B/core/core.o" VERSION="$VERSION"
done
for e in "$WORK"/build/rpi*/kernel{8,_}*.elf; do python3 "$PD_ROOT/scripts/check-x18.py" "$TOOLCHAIN/bin/aarch64-none-elf-objdump" "$e"; done
ls -l "$WORK"/build/rpi*/kernel{8,_}*.img
