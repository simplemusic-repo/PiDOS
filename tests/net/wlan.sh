#!/usr/bin/env bash
# the WLAN driver against a made-up chip: flow control, a chip that stops, the search, 2.4 GHz with Bluetooth
set -euo pipefail
H=$(cd "$(dirname "$0")" && pwd); N=$H/../../kernel/net; W=$(mktemp -d)
sed 's/__asm__ volatile(/ASMSTUB(/g; s/^static uint64_t us_now(void)$/static uint64_t us_now_real(void)/; s/^static int cmd53(int fn, int write, uint32_t addr, int incr, uint8_t \*buf, uint32_t len)$/static int cmd53_real(int fn, int write, uint32_t addr, int incr, uint8_t *buf, uint32_t len)/; s/^static int cmd52(int fn, int write, uint32_t addr, uint8_t in, uint8_t \*out)$/static int cmd52_real(int fn, int write, uint32_t addr, uint8_t in, uint8_t *out)/' "$N/wlan.c" > "$W/wlan_host.c"
gcc -O1 -w '-DASMSTUB(...)=((void)0)' -DBM_NET_HOST_TEST -DRASPPI=4 -I"$W" -I"$N" -o "$W/t" "$H/wlanhang.c" "$N/crypto.c"
"$W/t"; rm -rf "$W"
