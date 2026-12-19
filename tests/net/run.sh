#!/usr/bin/env bash
# The network of PiDOS on Linux: lwIP, SMB, the web page and FatFs, with the sanitizers. Needs root,
# smbclient, dnsmasq, mkfs.exfat. run.sh WORKDIR
set -euo pipefail
H=$(cd "$(dirname "$0")" && pwd); R=$H/../..; W=$1; mkdir -p "$W/o"; N=$R/kernel/net; F=$R/work/circle4/addon
mkdir -p "$W/inc"; ln -sfn "$F/fatfs" "$W/inc/fatfs"
I="-I$H -I$W/inc -I$N/port -I$N/lwip/include -I$N"; O="-g -O1 -fsanitize=address,undefined -DBM_NET_HOST_TEST -DRASPPI=4 -w"
for f in $N/{net,netsvc,smb,crypto}.c $N/lwip/core/*.c $N/lwip/core/ipv4/*.c $N/lwip/netif/ethernet.c $N/lwip/apps/*/*.c $F/fatfs/ff.c $F/fatfs/ffunicode.c; do
	o=$W/o/$(echo "${f#$R/}" | tr / _).o; [[ $o -nt $f ]] || gcc $O $I -c "$f" -o "$o" &
	while (( $(jobs -r | wc -l) >= 4 )); do sleep 0.05; done
done; wait
g++ -std=gnu++17 -fpermissive $O $I "$N/fat.cpp" "$H/hostnet.cpp" "$W"/o/*.o -o "$W/hostnet"
