#!/usr/bin/env bash
# VDBENCH.COM with the gcc of a PC Linux: build.sh OUT.COM
set -e
D=$(cd "$(dirname "$0")" && pwd); T=$(mktemp -d)
gcc -m16 -march=i486 -Os -ffreestanding -fno-pic -fno-pie -fno-stack-protector -fno-asynchronous-unwind-tables -mpreferred-stack-boundary=2 -ffast-math -Wall -c "$D/vdbench.c" -o "$T/v.o"
ld -m elf_i386 -T "$D/com.ld" -e _start "$T/v.o" -o "$T/v.elf"
objcopy -O binary "$T/v.elf" "$1"; rm -r "$T"; ls -l "$1"
