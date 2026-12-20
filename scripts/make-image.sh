#!/usr/bin/env bash
# Build the SD card image: one small FAT32 boot partition. The data partition
# is made by the Pi at the first start, over the whole card.
set -euo pipefail
. "$(dirname "$0")/env.sh"
NAME=PiDOS${VERSION}
OUT=$WORK/out; IMG=$OUT/$NAME.img; FW=$WORK/firmware
for k in "$WORK"/build/rpi4/kernel8-rpi4.img; do	# no old kernel under a new name
	grep -qa "PiDOS $VERSION" "$k" || { echo "$k is not $VERSION: build it first" >&2; exit 1; }
done
python3 "$PD_ROOT/scripts/check-default.py"
mkdir -p "$OUT"; rm -f "$IMG" "$OUT/$NAME.zip"
truncate -s 260M "$IMG"
parted -s "$IMG" mklabel msdos mkpart primary fat32 1MiB 100% set 1 boot on
P="$IMG@@1M"
mformat -i "$P" -F -v PIDOSBOOT ::
mcopy -i "$P" "$FW"/{start4.elf,fixup4.dat,LICENCE.broadcom,COPYING.linux} "$FW"/bcm2711*.dtb ::
mcopy -i "$P" "$PD_ROOT"/image/{config.txt,hdmi.txt,cmdline.txt,LIESMICH.txt} ::
[[ -f $WORK/build/rpi4/kernel8-rpi4.img ]] && mcopy -i "$P" "$WORK/build/rpi4/kernel8-rpi4.img" ::
for d in data data/fdd data/hdd data/cd data/sys data/sys/bt data/sys/wlan data/scr data/roms data/roms/pidos data/roms/video data/roms/video/bochs; do mmd -i "$P" ::$d; done
mcopy -i "$P" "$PD_ROOT/image/pidos.cfg" "$PD_ROOT/image/LIESMICH.txt" ::data/
mcopy -i "$P" "$PD_ROOT"/image/bt/* ::data/sys/bt/
mcopy -i "$P" "$PD_ROOT"/image/wlan/* ::data/sys/wlan/
mcopy -i "$P" "$WORK/bios/bios.bin" ::data/roms/pidos/
mcopy -i "$P" "$WORK/bios/vgabios.bin" ::data/roms/video/bochs/VGABIOS-lgpl-latest.bin
mcopy -i "$P" /dev/null ::data/sys/log.txt		# the log is on as long as this file is there
# FreeDOS hard disk, if it was made (scripts/make-freedos.py)
[[ -f $WORK/freedos/freedos.img ]] && mcopy -i "$P" "$WORK/freedos/freedos.img" ::data/hdd/
# for tests: TESTFLOPPY=file, TESTCFG=file
if [[ -n ${TESTFLOPPY:-} ]]; then mcopy -i "$P" "$TESTFLOPPY" ::data/fdd/disk1.img; fi
if [[ -n ${TESTCFG:-} ]]; then mcopy -o -i "$P" "$TESTCFG" ::data/pidos.cfg; fi
(cd "$OUT" && python3 -c "import zipfile; zipfile.ZipFile('$NAME.zip','w',zipfile.ZIP_DEFLATED,compresslevel=9).write('$NAME.img')")
ls -l "$IMG" "$OUT/$NAME.zip"
