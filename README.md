# PiDOS

**Ein PC ohne Betriebssystem auf dem Raspberry Pi 4 / 400.** Der Pi startet direkt in
einen PC der 486er-Klasse, ohne Linux darunter. Der PC selbst kommt von
[86Box](https://github.com/86Box/86Box), der Zugriff auf den Pi von
[Circle](https://github.com/rsta2/circle).

> Früher Entwicklungsstand (v0.03). Zum Ausprobieren, noch nicht zum Benutzen.

## Was schon da ist

- 486DX2-66 mit 16 MB RAM, Recompiler (JIT) für ARM64
- freies BIOS ([SeaBIOS](https://www.seabios.org)): startet ohne weitere ROMs
- Diskette, Festplatte und CD als Image-Datei
- USB-Tastatur und USB-Maus (im PC als PS/2)
- Sound Blaster 16, Ton über HDMI, USB oder Klinke
- eigener Benchmark: `PDBENCH`
- Das Bild wird auf 4:3 skaliert, der Rest der Karte beim ersten Start eingerichtet

## Tasten

| Taste | Wirkung |
|---|---|
| **Strg+Esc**, Himbeere+Esc oder Strg+F11 | Einstellungen |
| **Strg+Tab**, Himbeere+Tab oder Strg+F12 | Disketten und CDs wechseln |

Strg+Esc und Strg+Tab lassen sich im Menü abschalten, wenn ein Programm sie selbst braucht.

## Echte Boards und Karten

Das [ROM-Paket von 86Box](https://github.com/86Box/roms/releases) in den Ordner `roms`
der Karte entpacken. Dann stehen fast 300 Boards vom 386DX bis zum Super Socket 7 und
viele Grafik- und Soundkarten im Menü, jeweils mit ihren eigenen Einstellungen.

## Geplant

Ordner als Festplatte, zwei Turbo-Modi, mehr Tempo.

## Die Karte

Nach dem ersten Start hat die Karte ein Laufwerk **PIDOS**:

| Ordner | Inhalt |
|---|---|
| `fdd` | Disketten (`.img`) |
| `hdd` | Festplatten (`.img`) |
| `cd` | CDs (`.iso`, `.cue`) |
| `roms` | ROM-Paket von 86Box, auf Wunsch |
| `sys` | leere Datei `log.txt` anlegen, dann schreibt PiDOS ein Protokoll |

`pidos.cfg` beschreibt den PC, im Format von 86Box. Das Menü schreibt diese Datei.

## Bauen

Unter Linux (x86_64) mit git, curl, make, gcc, python3, mtools, parted und nasm:

```
scripts/setup.sh            # Compiler, Circle, 86Box, SeaBIOS, Firmware
scripts/build-kernel.sh
scripts/make-freedos.py FD14LITE.img work/freedos/freedos.img   # auf Wunsch
scripts/make-image.sh       # work/out/PiDOSv0.03.img
```

`FD14LITE.img` ist das LiteUSB-Image von [FreeDOS 1.4](https://www.freedos.org/download/).

## Lizenz

GPL 3, siehe [LICENSE](LICENSE). 86Box: GPL 2 oder neuer. Circle: GPL 3.
SeaBIOS: LGPL 3. FreeDOS: überwiegend GPL, die Angaben und Quellen der einzelnen
Programme stehen auf der FreeDOS-Platte in `C:\FREEDOS\APPINFO` und `DOC`.
