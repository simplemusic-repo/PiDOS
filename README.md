# PiDOS

**Ein PC ohne Betriebssystem auf dem Raspberry Pi 4 / 400.** Der Pi startet direkt in
einen PC der 486er-Klasse, ohne Linux darunter. Der PC selbst kommt von
[86Box](https://github.com/86Box/86Box), der Zugriff auf den Pi von
[Circle](https://github.com/rsta2/circle).

> Früher Entwicklungsstand (v0.01). Zum Ausprobieren, noch nicht zum Benutzen.

## Was schon da ist

- 486DX2-66 mit 16 MB RAM, Recompiler (JIT) für ARM64
- freies BIOS ([SeaBIOS](https://www.seabios.org)): startet ohne weitere ROMs
- Diskette, Festplatte und CD als Image-Datei
- USB-Tastatur und USB-Maus (im PC als PS/2)
- Sound Blaster 16, Ton über HDMI, USB oder Klinke
- eigener Benchmark: `PDBENCH`
- Das Bild wird auf 4:3 skaliert, der Rest der Karte beim ersten Start eingerichtet

## Geplant

Menü auf dem Bildschirm (Deutsch/Englisch), Ordner als Festplatte, echte Boards mit
den ROMs von 86Box, zwei Turbo-Modi, Voodoo.

## Die Karte

Nach dem ersten Start hat die Karte ein Laufwerk **PIDOS**:

| Ordner | Inhalt |
|---|---|
| `fdd` | Disketten (`.img`) |
| `hdd` | Festplatten (`.img`) |
| `cd` | CDs (`.iso`, `.cue`) |
| `roms` | ROM-Paket von 86Box, auf Wunsch |
| `sys` | leere Datei `log.txt` anlegen, dann schreibt PiDOS ein Protokoll |

`pidos.cfg` beschreibt den PC, im Format von 86Box. Wohin der Ton geht, steht in
`cmdline.txt` auf dem kleinen Laufwerk: `sounddev=sndhdmi`, `usb`, `sndpwm` (Klinke)
oder `none`.

## Bauen

Unter Linux (x86_64) mit git, curl, make, gcc, python3, mtools, parted und nasm:

```
scripts/setup.sh            # Compiler, Circle, 86Box, SeaBIOS, Firmware
scripts/build-kernel.sh
scripts/make-freedos.py FD14LITE.img work/freedos/freedos.img   # auf Wunsch
scripts/make-image.sh       # work/out/PiDOSv0.01.img
```

`FD14LITE.img` ist das LiteUSB-Image von [FreeDOS 1.4](https://www.freedos.org/download/).

## Lizenz

GPL 3, siehe [LICENSE](LICENSE). 86Box: GPL 2 oder neuer. Circle: GPL 3.
SeaBIOS: LGPL 3. FreeDOS: überwiegend GPL, die Angaben und Quellen der einzelnen
Programme stehen auf der FreeDOS-Platte in `C:\FREEDOS\APPINFO` und `DOC`.
