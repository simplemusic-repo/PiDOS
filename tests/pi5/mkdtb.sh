#!/usr/bin/env bash
# mkdtb.sh in.dtb out.dtb width height bits [nofb]: what the Pi 5's firmware adds to the device tree
set -e
cp "$1" "$2"
fdtput -t s "$2" "$(fdtget -t s "$2" /__symbols__ fb)" status disabled
[ "${6:-}" = nofb ] && exit 0
B=$(( $5 / 8 )); A=3f800000; [ $4 = 2160 ] && A=3e800000; N=/chosen/framebuffer@$A
fdtput -c "$2" $N
fdtput -t x "$2" $N reg 0 $A $(printf %x $(( $3 * $4 * B )))
fdtput -t i "$2" $N width "$3"; fdtput -t i "$2" $N height "$4"; fdtput -t i "$2" $N stride $(( $3 * B ))
[ $B = 2 ] && F=r5g6b5 || F=a8r8g8b8
fdtput -t s "$2" $N format $F; fdtput -t s "$2" $N compatible simple-framebuffer
