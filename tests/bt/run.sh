#!/usr/bin/env bash
# bluetooth.c on Linux with made-up radios and controllers (the tests are Pi4000's), with the sanitizers
set -euo pipefail
H=$(cd "$(dirname "$0")" && pwd); K=$H/../../kernel; W=$(mktemp -d); bad=0
sed 's/__asm__ volatile(/ASMSTUB(/g; s/^static uint64_t now_ms(void) .*/static uint64_t now_ms_real(void) { return bt_micros() \/ 1000; }/; s/^static int tx(const uint8_t \*b, int n)$/static int tx_real(const uint8_t *b, int n)/' "$K/bluetooth.c" > "$W/bluetooth_host.c"
for t in ${1:-crc pieces place switch waits btpad pair btle lecrypt}; do
	gcc -std=gnu11 -g -O1 -w -fsanitize=address,undefined '-DASMSTUB(...)=((void)0)' -DRASPPI=4 -include stdlib.h -I"$W" -I"$H" -I"$K" -ffunction-sections -Wl,--gc-sections -o "$W/$t" "$H/$t.c" "$K/net/crypto.c"
	"$W/$t" 2>&1 | tail -${LINES_:-3} && [[ ${PIPESTATUS[0]} = 0 ]] || { echo "FAILED $t"; bad=1; }
done
rm -rf "$W"; exit $bad
