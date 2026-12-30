#!/bin/bash
# Circle's xHCI endpoint code against a small model of the controller: failed transfers must not stop a device.
# Needs aarch64-linux-gnu-g++ and qemu-aarch64 (QEMU=...); Circle comes from work/circle4 (scripts/setup.sh)
set -e
cd "$(dirname "$0")/../../work/circle4"
O=$(mktemp)
aarch64-linux-gnu-g++ -O1 -w -fpermissive -static -DNDEBUG -DAARCH=64 -DRASPPI=4 -DNEW -Iinclude -o "$O" \
	../../tests/usb/halted.cpp lib/usb/xhciendpoint.cpp lib/usb/xhciring.cpp lib/usb/xhcicommandmanager.cpp
"${QEMU:-qemu-aarch64}" "$O"
rm -f "$O"
