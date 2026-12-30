#!/bin/bash
# halted: Circle's xHCI endpoint code against a small model of the controller: failed transfers must not stop a device.
# keyboard: Circle's keyboard class with made-up keyboards that do not keep to the boot protocol, and a DragonRise pad.
# Needs aarch64-linux-gnu-g++ and qemu-aarch64 (QEMU=...); Circle comes from work/circle4 (scripts/setup.sh)
set -e
cd "$(dirname "$0")/../../work/circle4"
O=$(mktemp)
aarch64-linux-gnu-g++ -O1 -w -fpermissive -static -DNDEBUG -DAARCH=64 -DRASPPI=4 -DNEW -Iinclude -o "$O" \
	../../tests/usb/halted.cpp lib/usb/xhciendpoint.cpp lib/usb/xhciring.cpp lib/usb/xhcicommandmanager.cpp
"${QEMU:-qemu-aarch64}" "$O"
aarch64-linux-gnu-g++ -O1 -w -fpermissive -static -DNDEBUG -DAARCH=64 -DRASPPI=4 -Iinclude -ffunction-sections -Wl,--gc-sections -o "$O" \
	../../tests/usb/keyboard.cpp lib/usb/{usbkeyboard,usbkeyboard8bitdo,usbhiddevice,usbfunction,usbdevicefactory,usbgamepadstandard,usbgamepad,usbmouse,usbrequest}.cpp \
	lib/{device,numberpool,string,ptrlist}.cpp lib/input/mouse.cpp
"${QEMU:-qemu-aarch64}" "$O"
rm -f "$O"
mkdir -p "$O.d/circle/usb" && cp include/circle/usb/usbkeyboardreport.h "$O.d/circle/usb"
gcc -O1 -g -w -fsanitize=address,undefined -I"$O.d" -o "$O" ../../tests/usb/report.c
"$O"
rm -rf "$O" "$O.d"
