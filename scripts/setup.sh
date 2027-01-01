#!/usr/bin/env bash
# Fetch compiler, Circle and the Pi firmware (pinned) into work/ and build
# Circle for the Pi 3, the Pi 4/400 and the Pi 5/500. Re-running skips what is there.
# Needs: git, curl, make, python3, mtools, parted on an x86_64 Linux host.
set -euo pipefail
. "$(dirname "$0")/env.sh"
CIRCLE_REV=7a81e1b480fe7d19fc1fc695b89bff0a0848f44b
FW_REV=0641c5bf25d185d5bf25d8dcafd1da6dc8fdbf68
mkdir -p "$WORK/toolchain"

if [[ ! -x $TOOLCHAIN/bin/aarch64-none-elf-gcc ]]; then
	curl -fsSL "https://github.com/xpack-dev-tools/aarch64-none-elf-gcc-xpack/releases/download/v$XPACK_VER/xpack-aarch64-none-elf-gcc-$XPACK_VER-linux-x64.tar.gz" \
		| tar xz -C "$WORK/toolchain"
fi

for r in 3 4 5; do
	C=$WORK/circle$r
	if [[ ! -d $C ]]; then
		git clone -q https://github.com/rsta2/circle.git "$C.tmp"
		git -C "$C.tmp" -c advice.detachedHead=false checkout -q "$CIRCLE_REV"
		for p in "$PD_ROOT"/patches/circle/*.patch; do git -C "$C.tmp" apply "$p"; done
		mv "$C.tmp" "$C"
	fi
	(cd "$C" && ./configure -f -r "$r" -p aarch64-none-elf- --kernel-max-size 192 -d ARM_ALLOW_MULTI_CORE >/dev/null)
	# X18 belongs to the PC's memory (core/fastmem.c)
	echo 'ARCH += -ffixed-x18' >> "$C/Config.mk"
	if [[ ! -f $C/.fixed-x18 ]]; then
		for d in lib lib/usb lib/input lib/fs lib/fs/fat lib/sound lib/sched addon/SDCard addon/fatfs; do make -s -C "$C/$d" clean; done
		touch "$C/.fixed-x18"
	fi
	for d in lib lib/usb lib/input lib/fs lib/fs/fat lib/sound lib/sched addon/SDCard addon/fatfs; do
		make -s -j"$(nproc)" -C "$C/$d"
	done
done

# 86Box: the emulator core
BOX_REV=f9369e6e233d06ea69371b8c3ee970bd775c8777
if [[ ! -d $WORK/86Box ]]; then
	rm -rf "$WORK/86Box.tmp"; git init -q "$WORK/86Box.tmp"
	git -C "$WORK/86Box.tmp" remote add origin https://github.com/86Box/86Box.git
	git -C "$WORK/86Box.tmp" fetch -q --depth 1 origin "$BOX_REV"
	git -C "$WORK/86Box.tmp" -c advice.detachedHead=false checkout -q FETCH_HEAD
	for p in "$PD_ROOT"/patches/86box/*.patch; do git -C "$WORK/86Box.tmp" apply "$p"; done
	python3 "$PD_ROOT/scripts/slim-config.py" "$WORK/86Box.tmp/src"
	mv "$WORK/86Box.tmp" "$WORK/86Box"
fi

# SeaBIOS: the free BIOS of the PiDOS PC and its VGA card
SEA_REV=28aa46349b97ef0ebf742ae4fb9f9fad03578670
if [[ ! -f $WORK/bios/vgabios.bin ]]; then
	S=$WORK/seabios; rm -rf "$S"; git init -q "$S"
	git -C "$S" remote add origin https://github.com/coreboot/seabios.git
	git -C "$S" fetch -q --depth 1 origin "$SEA_REV"
	git -C "$S" -c advice.detachedHead=false checkout -q FETCH_HEAD
	for p in "$PD_ROOT"/patches/seabios/*.patch; do git -C "$S" apply "$p"; done
	mkdir -p "$WORK/bios"
	for n in bios vgabios; do
		cp "$PD_ROOT/patches/seabios/$n.config" "$S/.config"
		(cd "$S" && rm -rf out && make olddefconfig && make EXTRAVERSION=-PiDOS out/$n.bin) >/dev/null 2>&1
		cp "$S/out/$n.bin" "$WORK/bios/"
	done
	truncate -s 65536 "$WORK/bios/vgabios.bin"
fi

if [[ ! -f $WORK/firmware/start4.elf || ! -f $WORK/firmware/bcm2712-rpi-500.dtb ]]; then
	rm -rf "$WORK/fwrepo"
	git init -q "$WORK/fwrepo"
	git -C "$WORK/fwrepo" remote add origin https://github.com/raspberrypi/firmware.git
	git -C "$WORK/fwrepo" config core.sparseCheckout true
	printf '%s\n' boot/bootcode.bin boot/start.elf boot/fixup.dat boot/start4.elf boot/fixup4.dat \
		boot/LICENCE.broadcom boot/COPYING.linux boot/bcm2710-rpi-3-b.dtb boot/bcm2710-rpi-3-b-plus.dtb \
		boot/bcm2711-rpi-4-b.dtb boot/bcm2711-rpi-400.dtb boot/bcm2711-rpi-cm4.dtb \
		boot/bcm2712-rpi-5-b.dtb boot/bcm2712d0-rpi-5-b.dtb boot/bcm2712-rpi-500.dtb boot/overlays/bcm2712d0.dtbo \
		> "$WORK/fwrepo/.git/info/sparse-checkout"
	git -C "$WORK/fwrepo" fetch -q --depth 1 --filter=blob:none origin "$FW_REV"
	git -C "$WORK/fwrepo" checkout -q FETCH_HEAD
	mkdir -p "$WORK/firmware"
	cp "$WORK/fwrepo/boot/"*.* "$WORK/fwrepo/boot/overlays/"*.dtbo "$WORK/firmware/"
	rm -rf "$WORK/fwrepo"
fi

# the SoundFont that comes with PiDOS (GPL 2) and, for DOS, the packet drivers of Crynwr (GPL) with mTCP (GPL 3)
if [[ ! -f $WORK/soundfont/gm.sf2 ]]; then
	S=$WORK/soundfont; rm -rf "$S"; mkdir -p "$S/x"
	curl -sSfL -o "$S/x/f.deb" http://archive.ubuntu.com/ubuntu/pool/universe/t/timgm6mb-soundfont/timgm6mb-soundfont_1.3-5_all.deb
	echo "b70bc29b8f27adef8f92a2d9c1e26cee977b84c68110f0dd4326d97730a7c3ed  $S/x/f.deb" | sha256sum -c --quiet
	(cd "$S/x" && ar x f.deb && tar xf data.tar.*); mv "$S/x/usr/share/sounds/sf2/TimGM6mb.sf2" "$S/gm.sf2"; rm -rf "$S/x"
fi
if [[ ! -f $WORK/dosnet/NE2000.COM ]]; then
	S=$WORK/dosnet.tmp; rm -rf "$S"; git init -q "$S"
	git -C "$S" remote add origin https://github.com/jhhoward/MicroWeb.git
	git -C "$S" fetch -q --depth 1 origin fdab490bcb3d859b027bf197b44d46d11ffe3024
	git -C "$S" -c advice.detachedHead=false checkout -q FETCH_HEAD
	mkdir -p "$WORK/dosnet"
	for f in NE2000.COM NE2000XT.COM 8029PKT.COM 8139PKT.COM pcntpk.com dhcp.exe ping.exe htget.exe; do cp "$S/net/$f" "$WORK/dosnet/${f^^}"; done
	rm -rf "$S"
fi
echo "setup done"
