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
mcopy -i "$P" "$PD_ROOT"/image/{config.txt,hdmi.txt,cmdline.txt,README.txt} ::
[[ -f $WORK/build/rpi4/kernel8-rpi4.img ]] && mcopy -i "$P" "$WORK/build/rpi4/kernel8-rpi4.img" ::
for d in data data/fdd data/hdd data/cd data/sys data/sys/bt data/sys/wlan data/scr data/roms data/roms/pidos data/roms/video data/roms/video/bochs; do mmd -i "$P" ::$d; done
mcopy -i "$P" "$PD_ROOT/image/pidos.cfg" "$PD_ROOT/image/README.txt" ::data/
mcopy -i "$P" "$PD_ROOT"/image/bt/* ::data/sys/bt/
mcopy -i "$P" "$PD_ROOT"/image/wlan/* ::data/sys/wlan/
mcopy -i "$P" "$WORK/bios/bios.bin" ::data/roms/pidos/
mcopy -i "$P" "$WORK/bios/vgabios.bin" ::data/roms/video/bochs/VGABIOS-lgpl-latest.bin
mcopy -i "$P" /dev/null ::data/sys/log.txt		# the log is on as long as this file is there
# FreeDOS hard disk, if it was made (scripts/make-freedos.py)
# the batch and text files of freedos/ always as they are now, also on a disk made earlier
if [[ -f $WORK/freedos/freedos.img ]]; then
	FI="$WORK/freedos/freedos.img@@$((63 * 512))"; FT=$(mktemp -d)
	sed 's/\r$//; s/$/\r/' "$PD_ROOT/freedos/fdauto.bat" > "$FT/FDAUTO.BAT"; mcopy -o -i "$FI" "$FT/FDAUTO.BAT" ::/FDAUTO.BAT
	sed 's/\r$//; s/$/\r/' "$PD_ROOT/freedos/fdconfig.sys" > "$FT/FDCONFIG.SYS"; mcopy -o -i "$FI" "$FT/FDCONFIG.SYS" ::/FDCONFIG.SYS
	for f in bench:/BENCH.BAT doom:/GAMES/DOOM.BAT quake:/GAMES/QUAKE.BAT duke:/GAMES/DUKE.BAT turrican:/GAMES/TURRICAN.BAT \
		 tomb:/GAMES/TOMB.BAT quakefx:/GAMES/QUAKEFX.BAT qfx512:/GAMES/QFX512.BAT qfxbench:/GAMES/QFXBENCH.BAT cc:/GAMES/CC.BAT; do
		mdir -i "$FI" "::${f#*:}" >/dev/null 2>&1 && mcopy -o -i "$FI" "$PD_ROOT/freedos/${f%%:*}.bat" "::${f#*:}"
	done
	mdir -i "$FI" ::/GAMES/QUAKEFX >/dev/null 2>&1 && mcopy -o -i "$FI" "$PD_ROOT/freedos/qfxbench.cfg" ::/GAMES/QUAKEFX/QFXBENCH.CFG \
		&& mcopy -o -i "$FI" "$PD_ROOT/freedos/qfxown.bat" ::/GAMES/QUAKEFX/QFXOWN.BAT
	nasm -f bin -o "$FT/PDBENCH.COM" "$PD_ROOT/dos/pdbench.asm" && mcopy -o -i "$FI" "$FT/PDBENCH.COM" ::/FREEDOS/BIN/PDBENCH.COM
	bash "$PD_ROOT/dos/voodoo/build.sh" "$FT/VDBENCH.COM" && mcopy -o -i "$FI" "$FT/VDBENCH.COM" ::/FREEDOS/BIN/VDBENCH.COM
	rm -rf "$FT"
	mcopy -i "$P" "$WORK/freedos/freedos.img" ::data/hdd/
fi
# for tests: TESTFLOPPY=file, TESTCFG=file
if [[ -n ${TESTFLOPPY:-} ]]; then mcopy -i "$P" "$TESTFLOPPY" ::data/fdd/disk1.img; fi
if [[ -n ${TESTCFG:-} ]]; then mcopy -o -i "$P" "$TESTCFG" ::data/pidos.cfg; fi
(cd "$OUT" && python3 -c "import zipfile; zipfile.ZipFile('$NAME.zip','w',zipfile.ZIP_DEFLATED,compresslevel=9).write('$NAME.img')")
ls -l "$IMG" "$OUT/$NAME.zip"
