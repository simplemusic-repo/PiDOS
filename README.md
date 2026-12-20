# PiDOS

**Ein PC ohne Betriebssystem auf dem Raspberry Pi 4 / 400.** Der Pi startet direkt in
einen PC der 486er-Klasse, ohne Linux darunter. Der PC selbst kommt von
[86Box](https://github.com/86Box/86Box), der Zugriff auf den Pi von
[Circle](https://github.com/rsta2/circle).

> Früher Entwicklungsstand (v0.18). Zum Ausprobieren, noch nicht zum Benutzen.

## Was schon da ist

- 486DX2-66 mit 64 MB RAM (im Menü änderbar), Recompiler (JIT) für ARM64
- freies BIOS ([SeaBIOS](https://www.seabios.org)): startet ohne weitere ROMs
- Diskette, Festplatte und CD als Image-Datei
- USB-Tastatur und USB-Maus (im PC als PS/2)
- Sound Blaster 16, Ton über HDMI, USB oder Klinke
- eigene Benchmarks: `PDBENCH` für den PC, `VDBENCH` für die Voodoo
- Das Bild wird auf 4:3 skaliert, der Rest der Karte beim ersten Start eingerichtet

## Tasten

| Taste | Wirkung |
|---|---|
| **Strg+Esc**, Himbeere+Esc oder Strg+F11 | Einstellungen |
| **Strg+Tab**, Himbeere+Tab oder Strg+F12 | Disketten und CDs wechseln |
| **Druck** | Bildschirmfoto in den Ordner `scr`, ohne Menü und Anzeigen. Mit Strg, Alt oder Umschalt geht die Taste an den PC |

Strg+Esc, Strg+Tab und Druck lassen sich im Menü abschalten, wenn ein Programm sie selbst braucht.

## 3dfx Voodoo

Menü, Bild, *Voodoo*: An, dann *Übernehmen*. Die Karte (Voodoo 1 oder 2, in ihren Einstellungen
wählbar) rechnet auf zwei eigenen Kernen des Pi. Reicht deren Tempo nicht, zeigt das Spiel weniger
Bilder, aber PC und Ton laufen normal weiter. `VDBENCH` in DOS zeigt, ob sie geht und wie schnell.
DOS-Spiele brauchen ihre eigene 3dfx-Version. Quake gibt es dafür als
[QDOS](https://github.com/maraakate/qdos) (braucht 64 MB RAM). Mit EMM386 (Startmenü 2) läuft `VDBENCH` nicht.

## Bildfrequenz

Menü, Bild: 50, 60, 70 oder 75 Hz. Standard sind 70 Hz wie bei VGA und DOS, soweit der Monitor
sie meldet. *Frequenz folgt PC* stellt den Monitor im Betrieb auf die Frequenz, die der PC gerade
nutzt (nur nach unten, HDMI-Buchse 0 des Pi 4 / 400). Beim ersten Mal fragt PiDOS, ob das Bild in
Ordnung ist, ohne Antwort geht es zurück.

## Controller

USB-Controller anstecken, fertig. PS4- und Switch-Pro-Controller gehen auch über das Bluetooth
des Pi: Menü, Controller, *Controller suchen*, den gefundenen mit Enter koppeln. Danach verbindet
er sich von selbst.

Der PC sieht einen Joystick mit vier Knöpfen. Im Menü läßt sich stattdessen die Tastatur wählen
(Pfeiltasten) und jede Taste des Controllers frei belegen: Joystick-Knopf, Dauerfeuer oder eine
Taste der Tastatur. Die PS- oder Home-Taste öffnet das Menü.

## Netzwerk

Menü, Netzwerk: WLAN einschalten, Netz wählen, Kennwort eingeben (WPA2). Danach ist die Karte im
Heimnetz:

- Windows: `\\PIDOS\pidos`, Mac: `smb://pidos.local/pidos`. Benutzername beliebig, Kennwort `pidos`, im Menü änderbar
- Im Browser unter der Adresse aus dem Menü, zum Hochladen, Herunterladen und Löschen. Diese Seite hat kein Kennwort, also nur im eigenen Netz benutzen

Zu sehen sind `fdd`, `hdd`, `cd`, `roms`, `scr` und von `sys` nur `log.txt`. Was der PC gerade benutzt, läßt sich lesen, aber
nicht ändern. In einen Ordner, der als Festplatte eingebaut ist, können neue Dateien hinein. DOS sieht
sie nach dem nächsten Start des PCs.

Das Kennwort des WLANs steht lesbar in `sys/wlan.txt` auf der Karte.

## Echte Boards und Karten

Das [ROM-Paket von 86Box](https://github.com/86Box/roms/releases) in den Ordner `roms`
der Karte entpacken. Dann stehen rund 300 Boards vom 286 bis zum Pentium und
viele Grafik- und Soundkarten im Menü, jeweils mit ihren eigenen Einstellungen. Was der
Pi nicht in voller Geschwindigkeit schafft (486 über 100 MHz, Pentium über 75 MHz), fehlt in
der Liste.

Menü, System, *Fertige PCs*: 286, 386DX, 486DX2, 486DX4 und Pentium, fertig eingerichtet.

Fragt das BIOS eines Boards beim ersten Start nach der leeren Batterie, drückt PiDOS die
Taste selbst und speichert das Setup. Findet es die Festplatte nicht, hilft ein Zusatz-BIOS
aus dem ROM-Paket (XT-IDE), dafür startet der PC einmal neu.

## Ordner als Festplatte

Menü, Laufwerke, Platte 2: einen Ordner aus `hdd` mit Enter einbauen oder einen neuen
anlegen. Der PC sieht ihn als Festplatte (FAT16, 500 MB, mit mehr Inhalt 2 GB). Auf der
Karte bleiben es normale Dateien: Was am PC hineinkopiert wird, ist nach dem nächsten
Start in DOS da, und was DOS speichert, liegt kurz darauf im Ordner. Starten kann der PC
von so einer Platte nicht, dafür ist Platte 1 da. Wird sie in DOS formatiert, kommen die
Dateien in einen Ordner daneben (`...-alt1`).

## Turbo

Menü, PC, Turbo:

- **Aus**: Tempo wie beim eingestellten Prozessor
- **1: eingestellter Takt**: jeder Befehl braucht nur einen Takt, der Grafikspeicher bremst nicht
- **2: so schnell es geht** (Standard): wie 1, dazu steigt der Takt so weit, wie der Pi es schafft (bis 400 MHz)

Beide halten den PC auf 100 % Echtzeit: Wird es dem Pi zu viel, nimmt sich der Turbo so weit
zurück wie nötig und geht danach von selbst wieder hoch.

Musik, Ton und Uhr behalten ihr Tempo. Alte Programme, die mit Warteschleifen arbeiten,
können mit Turbo zu schnell laufen oder mit "Runtime error 200" abbrechen: dann Aus wählen.

*Pi-Tempo zeigen* (Menü, Bild) blendet ein: PC = Tempo des PCs (soll 100 %),
Pi = so viel seiner Zeit braucht der Pi dafür, mit Turbo auch den Takt und einen echten
Prozessor, der in Doom etwa gleich schnell wäre.

## Alles auf Anfang

Menü, System, *Auf Standard*: setzt alle Einstellungen samt BIOS zurück und startet den Pi
neu. Dateien und die Sprache bleiben. Kommt das Menü nicht mehr: `pidos.cfg` auf dem
Laufwerk PIDOS am PC durch die Datei `data/pidos.cfg` von PIDOSBOOT ersetzen.

## Geplant

Mehr Tempo, vor allem für die Voodoo.

## Die Karte

**Achtung:** Wird das Image neu auf die Karte geschrieben, löscht PiDOS beim ersten Start
alles, was vorher auf dem Laufwerk PIDOS lag.

Nach dem ersten Start hat die Karte ein Laufwerk **PIDOS**:

| Ordner | Inhalt |
|---|---|
| `fdd` | Disketten (`.img`) |
| `hdd` | Festplatten (`.img`) und Ordner, die der PC als Festplatte sieht |
| `cd` | CDs (`.iso`, `.cue`) |
| `roms` | ROM-Paket von 86Box, auf Wunsch |
| `scr` | Bildschirmfotos |
| `sys` | leere Datei `log.txt` anlegen, dann schreibt PiDOS ein Protokoll, siehe *Protokoll* |

`pidos.cfg` beschreibt den PC, im Format von 86Box. Das Menü schreibt diese Datei.

## Protokoll

Liegt beim Start eine Datei `sys/log.txt` auf dem Laufwerk PIDOS (leer genügt), schreibt PiDOS dort
mit: was beim Start passiert, und im Betrieb alle 10 Sekunden Tempo, Takt, Voodoo, das laufende
Programm und die Stellen, an denen die Kerne ihre Zeit verbringen. Jeder Start beginnt die Datei neu.
Sie ist auch über das Netzwerk und im Browser zu holen. `tools/profile.py` zeigt die Namen der Stellen.

## Bauen

Unter Linux (x86_64) mit git, curl, make, gcc, python3, mtools, parted und nasm:

```
scripts/setup.sh            # Compiler, Circle, 86Box, SeaBIOS, Firmware
scripts/build-kernel.sh
scripts/make-freedos.py FD14LITE.img work/freedos/freedos.img   # auf Wunsch
scripts/make-image.sh       # work/out/PiDOSv0.08.img
```

`FD14LITE.img` ist das LiteUSB-Image von [FreeDOS 1.4](https://www.freedos.org/download/).

## Lizenz

GPL 3, siehe [LICENSE](LICENSE). Firmware für Bluetooth und WLAN:
Cypress, siehe `image/bt/LICENCE.cypress.txt` und `image/wlan/LICENCE.txt`. Netzwerk: [lwIP](https://savannah.nongnu.org/projects/lwip/) (BSD). 86Box: GPL 2 oder neuer. Circle: GPL 3.
SeaBIOS: LGPL 3. FreeDOS: überwiegend GPL, die Angaben und Quellen der einzelnen
Programme stehen auf der FreeDOS-Platte in `C:\FREEDOS\APPINFO` und `DOC`.
