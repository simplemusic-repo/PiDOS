#!/usr/bin/env bash
# The update next to the full image: work/out/PiDOSvX.XX-update.zip
#
#   scripts/make-update.sh [image]          default: work/out/PiDOSvX.XX.img
#   scripts/make-update.sh --new-base IMAGE
#
# One package for all ways: System > Update in the menu loads it from the release
# (kernel/net/update.c), or takes it from the drive PIDOS when there is no WLAN,
# or it is unpacked on a PC and copied over the drives. Attach it to the release
# under exactly this name.
#
# In it: both kernels (Pi 4 / 400 and Pi 5 / 500), every other file of PIDOSBOOT that differs from the BASE (the
# version in scripts/update-base/from.txt, so a card may skip versions back to that
# one), and what belongs to PiDOS on the drive PIDOS: the free BIOS and the firmware
# of the radio. Not in it: the FreeDOS disk, it belongs to the user.
#
# config.txt, hdmi.txt and cmdline.txt hold the user's settings and are never
# replaced. If they differ from the base, there is no package: that release needs the
# full image, and the menu says so. Afterwards --new-base.
# Unless scripts/update-base/config-ok.txt lists the new config.txt: then a card with the
# old one runs with the new version too, and only a new card gets the new config.txt.
#
# If the settings are useless after a version: SETTINGS_RESET=1 here, and this line in
# releases/vX.XX.md: <!-- pidos-update: settings=reset -->
set -euo pipefail
. "$(dirname "$0")/env.sh"
OUT=$WORK/out; BASE=$PD_ROOT/scripts/update-base; OWN="config.txt hdmi.txt cmdline.txt"
die() { echo "make-update: $*" >&2; exit 1; }
NEWBASE=; [[ ${1:-} == --new-base ]] && { NEWBASE=1; shift; }
IMG=${1:-$OUT/PiDOS$VERSION.img}; [[ -f $IMG ]] || die "$IMG is missing (scripts/make-image.sh first)"
W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
mkdir "$W/new"; mcopy -s -n -i "$IMG@@1M" '::*' "$W/new/"; rm -rf "$W/new/data/hdd"/*
if [[ -n $NEWBASE ]]; then
	mkdir -p "$BASE"
	(cd "$W/new" && find . -type f -printf '%P\0' | sort -z | xargs -0 sha256sum) > "$BASE/files.txt"
	for f in $OWN; do cp "$W/new/$f" "$BASE/"; done
	basename "$IMG" .img | sed 's/^PiDOSv//' > "$BASE/from.txt"; echo "base: v$(cat "$BASE/from.txt")"; exit 0
fi
V=${VERSION#v}; FROM=$(cat "$BASE/from.txt"); PKG=$OUT/PiDOS$VERSION-update.zip; rm -f "$PKG"
for f in $OWN; do
	if ! cmp -s "$W/new/$f" "$BASE/$f"; then
		if grep -q "^$(sha256sum "$W/new/$f" | cut -d' ' -f1)  $f\b" "$BASE/config-ok.txt" 2>/dev/null; then
			echo "$f is new, the old one is fine too (config-ok.txt)"; continue
		fi
		diff -u "$BASE/$f" "$W/new/$f" || true
		echo "make-update: $f differs from v$FROM: NO update package, this release needs the full image; then --new-base"; exit 0
	fi
done
B=$W/pkg/PIDOSBOOT; D=$W/pkg/PIDOS; mkdir -p "$B" "$D"
KERNELS="kernel8-rpi4.img kernel_2712.img"
for k in $KERNELS; do
	grep -qa "PiDOS $VERSION" "$W/new/$k" || die "$k in the image is not $VERSION"
	cp "$W/new/$k" "$B/"
done
while IFS= read -r -d '' f; do
	case " $OWN $KERNELS " in *" $f "*) continue;; esac
	grep -qxF "$(sha256sum "$W/new/$f" | cut -d' ' -f1)  $f" "$BASE/files.txt" && continue
	case $f in bcm2712*|overlays/*) continue;; esac		# a Pi 5 needs config.txt too: the full image once
	mkdir -p "$B/$(dirname "$f")"; cp "$W/new/$f" "$B/$f"; echo "changed: $f"
done < <(cd "$W/new" && find . -type f -printf '%P\0' | sort -z)
for d in roms/pidos roms/video/bochs sys/bt sys/wlan; do mkdir -p "$D/$d"; cp "$W/new/data/$d"/* "$D/$d/"; done
sed 's/$/\r/' > "$W/pkg/UPDATE.txt" <<TEXT
PiDOS $VERSION, update for a card with PiDOS v$FROM or later
Your settings, disks, games and ROMs stay as they are.

From v0.46 on, in the menu (Ctrl+Esc): System, Update.
With WLAN PiDOS loads the update itself. Without WLAN: copy this zip file, as it is,
to the drive PIDOS of the card, then choose Update in the menu.

From an older version, on a computer:
1. Unpack this zip file, switch the Pi off, put its SD card into the computer
2. Copy what is IN the folder PIDOSBOOT onto the drive PIDOSBOOT, replace the files there
3. Copy what is IN the folder PIDOS onto the drive PIDOS, replace the files there
4. Eject the card, put it back into the Pi and switch it on

The FreeDOS disk (hdd/freedos.img) is yours and stays as it is. A newer one comes only
with the full image.
TEXT
{ echo "version=$V"; echo "from=$FROM"; [[ -z ${SETTINGS_RESET:-} ]] || echo "settings=reset"; } | sed 's/$/\r/' > "$W/pkg/update.ini"
if [[ -n ${SETTINGS_RESET:-} ]]; then grep -q '<!-- pidos-update: settings=reset -->' "$PD_ROOT/releases/$VERSION.md" || die "releases/$VERSION.md does not have the line about the settings"; fi
(cd "$W/pkg" && python3 -c "
import os,zipfile
z=zipfile.ZipFile('$PKG','w',zipfile.ZIP_DEFLATED,compresslevel=9)
for n in ['update.ini','UPDATE.txt']: z.write(n)
for t in ['PIDOSBOOT','PIDOS']:
    for r,ds,fs in os.walk(t):
        ds.sort()
        for f in sorted(fs): z.write(os.path.join(r,f))
")
ls -l "$PKG"
