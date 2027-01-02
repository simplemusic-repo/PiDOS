<p align="center">
<a href="https://www.youtube.com/watch?v=HccKX6JLves"><img src="docs/video.jpg" width="720" alt="Watch the PiDOS video on YouTube"></a><br>
<sub><b>Watch the video</b> on YouTube (5 minutes)</sub>
</p>

<h3 align="center">A bare-metal 486 PC for the Raspberry Pi 4 / 400<br>and, as a beta, for the Pi 5 / 500 and the Pi 3</h3>
<p align="center"><i>DOS games, Sound Blaster 16 and a 3dfx Voodoo – no Linux underneath</i></p>

<p align="center">
<a href="https://github.com/simplemusic-repo/PiDOS/releases/latest"><img src="https://img.shields.io/badge/version-v0.50-2b6cb0" alt="v0.50"></a>
<img src="https://img.shields.io/badge/Raspberry%20Pi-4%20%2F%20400-c51a4a" alt="Raspberry Pi 4 / 400">
<img src="https://img.shields.io/badge/Raspberry%20Pi-5%20%2F%20500%20beta-e0912f" alt="Raspberry Pi 5 / 500: beta">
<img src="https://img.shields.io/badge/Raspberry%20Pi-3%20beta-e0912f" alt="Raspberry Pi 3: beta">
<img src="https://img.shields.io/badge/CPU-486DX2--66%20%2B%20Turbo-555" alt="486DX2-66">
<img src="https://img.shields.io/badge/3dfx-Voodoo-6b46c1" alt="Voodoo">
<a href="LICENSE"><img src="https://img.shields.io/badge/license-GPL%203-3c873a" alt="GPL 3"></a>
</p>

The Pi starts straight into a PC of the 486 class, without an operating system underneath: write the
card, switch on, and a few seconds later FreeDOS is ready. The PC itself comes from
[86Box](https://github.com/86Box/86Box), the access to the Pi's hardware from [Circle](https://github.com/rsta2/circle).

> Early stage of development (v0.50). For trying out, not yet for daily use.

> **Raspberry Pi 5 and 500: beta.** New. It starts on a real Pi 5, where it also stopped with an error soon after; v0.50 tries to go on. I do not own either.
> With v0.47, cards that had only been updated did not start there. v0.48 should change that.
> If you have one, please tell me in an [issue](https://github.com/simplemusic-repo/PiDOS/issues) whether it
> starts and what works, see [Pi 5 / 500](#raspberry-pi-5--500-beta).
>
> **Raspberry Pi 3: beta**, new in v0.49. It runs on a real 3B+, but it is much slower, see [Pi 3](#raspberry-pi-3-beta).

<table>
<tr>
<td width="33%"><img src="docs/screens/quakefx.png" alt="Quake with a 3dfx Voodoo (QDOS)"><br><sub><b>Quake</b> with a 3dfx Voodoo (QDOS)</sub></td>
<td width="33%"><img src="docs/screens/tomb.png" alt="Tomb Raider (3dfx demo)"><br><sub><b>Tomb Raider</b> (3dfx demo)</sub></td>
<td width="33%"><img src="docs/screens/cc.png" alt="Command &amp; Conquer (German demo)"><br><sub><b>Command &amp; Conquer</b> (German demo)</sub></td>
</tr>
<tr>
<td width="33%"><img src="docs/screens/duke.png" alt="Duke Nukem 3D (shareware)"><br><sub><b>Duke Nukem 3D</b> (shareware)</sub></td>
<td width="33%"><img src="docs/screens/doom.png" alt="Doom"><br><sub><b>Doom</b></sub></td>
<td width="33%"><img src="docs/screens/turrican.png" alt="Turrican II (demo)"><br><sub><b>Turrican II</b> (demo)</sub></td>
</tr>
<tr>
<td width="33%"><img src="docs/screens/vdbench.png" alt="VDBENCH: PiDOS"><br><sub><b>VDBENCH</b>: PiDOS's own benchmark for the Voodoo</sub></td>
<td width="33%"><img src="docs/screens/dos.png" alt="FreeDOS 1.4 with games and benchmarks"><br><sub>FreeDOS 1.4 with games and benchmarks</sub></td>
<td width="33%"><img src="docs/screens/menu.png" alt="The menu (Ctrl+Esc), in English or German"><br><sub>The menu (<b>Ctrl+Esc</b>), in English or German</sub></td>
</tr>
</table>

## Quick start

1. **[Download the latest image](https://github.com/simplemusic-repo/PiDOS/releases/latest)** (`PiDOSvX.XX.zip`), unpack it and write the `.img` to an SD card, for example with the Raspberry Pi Imager. This erases the whole card. What is new in each version is in [releases](releases)
2. Put the card into the Pi 4 / 400 (or 5 / 500 or 3, beta), connect a monitor to HDMI 0 and a USB keyboard and mouse, switch on
3. At the first start the Pi sets up the drive **PIDOS**, then FreeDOS starts
4. Start a game: `CC` (Command & Conquer, German demo), `DOOM`, `DUKE`, `QUAKE`, `QUAKEFX`, `TOMB`, `TURRICAN`. Measure the speed: `PDBENCH`, `VDBENCH`, `QFXBENCH`, `BENCH`

The menu and FreeDOS are in English with a US keyboard. The menu switches its language under System, *Language*.
The keyboard in DOS is the line `KEYB` in `C:\FDAUTO.BAT` (German: delete the `REM` before `LH KEYB GR`).

## What is there already

- 486DX2-66 with 64 MB of RAM (changeable in the menu), its own recompiler (JIT) for ARM64, turbo up to 400 MHz
- 3dfx Voodoo 1 / 2 on two cores of the Pi of its own
- Sound Blaster 16, sound over HDMI, USB or the jack. General MIDI with SoundFonts, or a real synthesizer on a USB-MIDI cable
- a network card for the PC, through the WLAN of the Pi
- a free BIOS ([SeaBIOS](https://www.seabios.org)): starts without any other ROMs; with the ROM set of 86Box (not included) all its boards, from the IBM PC of 1981 to the Pentium III
- floppy, hard disk and CD as image files, a folder as a hard disk; new ones are made in the menu
- USB keyboards and mice (speed of the mouse from 10 to 200 % in the menu), also several keyboards at once and those that send reports of their own (8BitDo, made with an Arduino)
- controllers over USB and Bluetooth, also Xbox controllers over Bluetooth LE
- update from the menu, over WLAN or with a file copied to the card. Settings, disks and games stay
- WLAN: the card as a network drive in your home network and in the browser
- its own benchmarks: `PDBENCH` for the PC, `VDBENCH` for the Voodoo
- screenshots with the *Print* key

## Keys

| Key | What it does |
|---|---|
| **Ctrl+Esc**, Raspberry+Esc or Ctrl+F11 | settings |
| **Ctrl+Tab**, Raspberry+Tab or Ctrl+F12 | change floppies and CDs |
| **Print** | screenshot into the folder `scr`, without the menu and displays. With Ctrl, Alt or Shift the key goes to the PC |

Ctrl+Esc, Ctrl+Tab and Print can be switched off in the menu when a program needs them itself.

In the menu the arrows, Enter and Esc are enough. The last line shows what the function keys do there:

| Key | In the menu |
|---|---|
| **F1** | help |
| **F2** | save the changes and restart the PC with them |
| **F3** | the list for the row |
| **F4** | new folder as a hard disk |
| **F5** | new empty image, a floppy under *Floppies, CD* |
| **F7** | reset the PC |
| **F9** | restart the Raspberry Pi |
| **F10** | back, and out of the menu |

## 3dfx Voodoo

On from the start (menu, Graphics, *Voodoo*). The card (Voodoo 1 or 2, chosen in its options) runs on two
cores of the Pi of its own. If they are not fast enough, the game shows fewer pictures, but the PC and the
sound go on normally. `VDBENCH` in DOS shows whether it works and how fast. DOS games need their own 3dfx
version. For Quake that is [QDOS](https://github.com/maraakate/qdos) (needs 64 MB of RAM). With EMM386
(start menu 2) `VDBENCH` does not run.

## Picture rate

Menu, Graphics: 50, 60, 70 or 75 Hz. The default is 70 Hz as with VGA and DOS, as far as the monitor
reports it. *Rate follows PC* sets the monitor to the rate the PC uses at the moment, while it runs (only
downwards, HDMI socket 0 of the Pi 4 / 400). While the monitor changes it, the picture stays black. No
picture after changing the rate in the menu: switch the Pi off within 20 seconds, the next start goes back to Auto.

## Controllers

Menu, Controller:

1. Plug in a USB controller, or pair one with the Pi's own Bluetooth: put it into pairing mode, *search*, and press
   Enter on the one found. After that it connects by itself. This is made for PS4 and Switch Pro controllers and their
   clones, 8BitDo controllers in every mode, and Xbox controllers with Bluetooth, also those that only speak
   Bluetooth LE
2. Choose it in the row *Controller* with left and right. The PC uses a controller only when it is chosen,
   *nothing* takes it away again without unplugging it
3. Set it up, nothing is assigned from the start: go to a row (joystick buttons 1 to 4, the directions,
   autofire, Esc, PiDOS menu), press Enter and then the button on the controller

The PC sees a joystick with four buttons, or the controller works as a keyboard (arrow keys, Ctrl, Alt, Space,
Enter): row *works as*. Atari / Commodore joysticks straight on the GPIO pins work too, wired like
BMC64's GPIO Config 1: row *Atari via GPIO*. Switch the Pi off before connecting one, 3.3 V only, and leave the
supply pin of the joystick socket unconnected.

## Network

Menu, Network: switch WLAN on, choose a network, type the password (WPA2). Then the card is in your home network:

- Windows: `\\PIDOS\pidos`, Mac: `smb://pidos.local/pidos`. Any user name, password `pidos`, changeable in the menu
- In the browser at the address shown in the menu, to upload, download and delete. This page has no password, so only use it in your own network

Visible are `fdd`, `hdd`, `cd`, `roms`, `scr`, `soundfonts` and of `sys` only `log.txt`. What the PC uses at the moment
can be read but not changed. New files can go into a folder that is a hard disk of the PC; DOS sees them
after the next start of the PC.

The WLAN password is stored readable in `sys/wlan.txt` on the card.

### A network card for the PC

Menu, Network, *Card in the PC*: choose *NE2000 Compatible*, *Save*. The WLAN has to be connected. Two ways, row *the PC is*:

- **behind the Pi** (default): the PC gets its address from PiDOS (DHCP, 10.0.2.15) and reaches everything through the Pi, nobody reaches the PC
- **in the home network**: the PC gets an address of its own from your router, for network games and for servers on the PC

In DOS type `NET`: it loads the driver, gets the address and gives you `PING` and `HTGET` ([mTCP](http://www.brutman.com/mTCP/)). On an 8088 or 8086
choose *NE2000 Compatible 8-bit* and type `NET XT`. Windows 95 and 98 have drivers for the NE2000 and, on a PC with PCI, the *Realtek RTL8139C+* of their own or on the
disks of the cards.

`NET` is on the FreeDOS disk of a new card. For a DOS disk from before v0.51: copy `tools.img` from `roms/pidos` into the folder `fdd` of the card,
insert it as A: and type `A:\INSTALL`.

## MIDI

Menu, Sound, *MIDI*:

- **SoundFont**: PiDOS plays General MIDI itself. A small SoundFont comes with it. Others (`.sf2`) go into the folder `soundfonts` of the card and are chosen in the row below. *Volume* under it makes the music louder or quieter than the other sounds
- **USB-MIDI**: everything goes to a synthesizer on a USB-MIDI cable, for example a Roland SC-55 or an MT32-Pi

In the setup of the game choose *General MIDI*, *Roland MPU-401* or *Sound Canvas*, port 330. The Sound Blaster 16 has such a port, with other sound cards
PiDOS adds an MPU-401 card by itself.

## Picture filter

Menu, Graphics, *Picture filter*: **Sharp** (default) or **Smooth**. *Tube effect* makes the picture look like an old monitor, with either filter: **Scanlines**, **CRT mask** or both. The menu shows your choice at once.

## Real boards and cards

Unpack the [ROM set of 86Box](https://github.com/86Box/roms/releases) into the folder `roms` of the card.
PiDOS does not come with these ROMs, everyone gets them there. The folders have to be right: `roms/machines`,
`roms/video`, `roms/sound` and so on. Then all boards of 86Box are in the menu, close to 600 from the first IBM PC
of 1981 to the Pentium III, with many video and sound cards, each with its own options. A board or card whose ROM is
missing is not in the list.

Nothing is left out for being too fast: what the Pi cannot run at full speed has the remark *Pi too slow*. It can
still be chosen. The games then run slower, but sound, music and the clock keep their speed.

Some BIOSes measure times at the start and do not get along with the turbo. If the screen stays black for 12
seconds, PiDOS starts such a board again, and from then on it has the turbo only after its BIOS. Still black: take
another processor. Old boards with the micro channel bus (IBM PS/2) do not see the hard disks of
PiDOS.

Menu, System, *Ready-made PCs*: 8088 with CGA and 8086 with VGA (both with an AdLib, for the games that run too fast
anywhere else), 286, 386DX, 486DX2, 486DX4 and Pentium, all set up.

**BASIC games:** GW-BASIC runs on any of them. `BASICA.COM` of PC-DOS needs the BASIC in the ROM of an original IBM: the ready-made
8088 is an IBM PC XT with it. Neither program comes with PiDOS.

If the BIOS of a board asks about the empty battery at its first start, PiDOS presses the key itself and
saves the setup. If it does not find the hard disk, an extra BIOS from the ROM set helps (XT-IDE); the PC
starts once more for that.

## Hard disks and floppies

Menu, *Hard disks*: up to three, each an image or a folder.

- **New folder**: makes a folder in `hdd` and uses it as a hard disk (FAT16, 500 MB, with more in it 2 GB).
  On the card they stay normal files: what is copied in on a computer is there in DOS after the next start,
  and what DOS saves is in the folder shortly after. The PC cannot start from such a disk. If DOS formats it,
  the files go into a folder next to it (`...-alt1`)
- **New image**: makes an empty hard disk of 20 to 2000 MB in `hdd`, partitioned and formatted. Put the
  system on it (`SYS D:`), and it also works as Disk 1

Both go into the first empty disk, *Save* puts them into the PC. What is there already is chosen with Enter
at Disk 1 to 3.

Menu, *Floppies, CD*: insert images, or make an empty floppy with **New floppy** (360 KB to 1.44 MB).
Ctrl+Tab does the same while the PC runs.

**D: for the CD drive:** DOS gives the letters to the hard disks first, so with a second hard disk the CD drive
becomes E:. Many games expect it at D:. With *CD is always D:* in the menu under *Floppies, CD* (off at first,
valid from the next start of the PC) the CD drive keeps D:, and the hard disks from D: on move up one letter.
Programs that were installed on D: may then have to be told the new letter. The FreeDOS disk of a new card has
the program for this, `CDFIRST`. A DOS disk from before v0.50 needs it once:

1. Copy `CDFIRST.COM` from the folder `roms/pidos` on the drive PIDOS into a folder that is a hard disk of the PC
2. In DOS: `copy d:\cdfirst.com c:\freedos\bin`
3. `edit c:\fdauto.bat`, and add a line `CDFIRST` above the line with `SHSUCDX`

With MS-DOS it belongs into `AUTOEXEC.BAT` above `MSCDEX`; that has not been tried yet.

## Turbo

Menu, PC, Turbo:

- **Off**: the speed of the processor set
- **1: at the clock set**: every instruction takes one clock only, the video memory does not slow it down
- **2: as fast as it goes** (default): like 1, and the clock goes up as far as the Pi manages (up to 400 MHz)

Both keep the PC at 100 % real time: when it gets too much for the Pi, the turbo steps back as far as
needed and goes up again by itself afterwards.

Music, sound and the clock keep their speed. Old programs that time things with loops can run too fast
with the turbo or stop with "Runtime error 200": then choose Off.

*Show Pi speed* (menu, Graphics) shows: PC = the speed of the PC (should be 100 %), Pi = how much of its
time the Pi needs for that; with the turbo also the clock and a real processor that would be about as fast in Doom.

## Update

Each version has two files in the [releases](https://github.com/simplemusic-repo/PiDOS/releases):

| File | For |
|---|---|
| `PiDOSvX.XX.zip` | the full image, for a new card. Writing it erases the card |
| `PiDOSvX.XX-update.zip` | the update, for a card that has PiDOS already. Settings, disks, games and ROMs stay |

- **With WLAN** (from v0.46 on): menu, System, *Update*. PiDOS asks GitHub, shows what is new and installs it after Enter. It asks only then, never by itself
- **Without WLAN** (from v0.46 on): copy `PiDOSvX.XX-update.zip`, as it is, to the drive PIDOS, then menu, System, *Update*
- **From an older version**: unpack the update on a computer and copy what is in its two folders onto the drives PIDOSBOOT and PIDOS, as `UPDATE.txt` in it says

If the power goes off in the middle, the Pi still starts, and the next start finishes the update. *Version
before* in the same menu goes back to the version that was there. The FreeDOS disk `freedos.img` belongs to you and is not changed by an
update: newer games or tools on it come only with the full image.

## Back to the start

Menu, System, *Set to defaults*: resets all settings including the BIOS and restarts the Pi. Files and
the language stay. If the menu does not come any more: on a computer, replace `pidos.cfg` on the drive
PIDOS with the file `data/pidos.cfg` of PIDOSBOOT.

## Raspberry Pi 5 / 500 (beta)

The same image starts on a Pi 3, 4, 400, 5 and 500, each with its own kernel. From v0.48 on
a card that has only been updated is meant to run on both, too: the update carries what a Pi 5 / 500 needs,
and PiDOS adds the missing lines to `config.txt` at its first start (the file before stays as `config.old`).

Built in: picture (also on a 4K monitor), USB, sound over HDMI and USB, SD card, WLAN, Bluetooth, and the
fan on the socket of the Pi 5. The parts for the Pi 500 come from [Pi4000](https://github.com/simplemusic-repo/Pi4000),
where **hrwath** wrote them and tried them on a real Pi 500. In PiDOS they have been tried in a simulation, and the start on a real Pi 5.

Different from the Pi 4 / 400:

- the start is always with the rate the monitor likes best; the other picture rates cannot be chosen. While it runs, the monitor follows the rate of the PC as on the Pi 4, if it can
- no headphone socket: sound over HDMI or a USB sound card
- how fast it is, nobody has measured yet

**Please report** with the file `sys/log.txt` (see [Log](#log)): the model, whether there is a picture, and
whether keyboard, sound and WLAN work.

## Raspberry Pi 3 (beta)

The same image and the same update also start a **Pi 3B and 3B+** (1 GB of memory). The 3A+ and the Zero 2 W have
only 512 MB, that is too little: PiDOS says so and stops.

**Do not expect too much of it.** A Pi 3 is roughly a third as fast as a Pi 400 (an estimate, not measured). DOS programs
and older games should be fine, and Doom is playable on a 3B+ with the details turned down. In full screen the Doom
benchmark shows 40 pictures a second with low details and 19.7 with high details. Quake with the Voodoo
starts and runs there, but too slowly to play: roughly 6 to 10 pictures a second (counted in a video). Turbo 2 (*as fast as it goes*) is the right setting, as it is from the start.

Different from the Pi 4 / 400:

- 128 MB of memory for the PC at most
- sound over HDMI or the headphone socket, no USB sound cards. *Auto* takes HDMI if the monitor says it can play sound; for headphones choose menu, Sound, *Output*: Headphones
- the picture is drawn with 1280x720 on a Full HD monitor, and the monitor does not follow the rate of the PC

Tried on a real Pi 3B+, not on a 3B yet. WLAN and Bluetooth come from
[Pi4000](https://github.com/simplemusic-repo/Pi4000), which runs on the Pi 3; in PiDOS they have not been tried on it yet.

## Planned

More speed, above all for the Voodoo.

## The card

**Warning:** when the image is written to the card again, PiDOS erases everything that was on the drive
PIDOS at the first start.

After the first start the card has a drive **PIDOS**:

| Folder | Contents |
|---|---|
| `fdd` | floppies (`.img`) |
| `hdd` | hard disks (`.img`) and folders the PC sees as hard disks |
| `cd` | CDs (`.iso`, `.cue`) |
| `roms` | ROM set of 86Box, if you like |
| `scr` | screenshots |
| `sys` | settings; `log.txt`, if you create it: the log, see *Log* |

`pidos.cfg` describes the PC, in the format of 86Box. The menu writes this file.

## Log

The log is off, and then nothing is measured either. To switch it on: menu (Ctrl+Esc), System,
*Log file*. It is then `sys/log.txt` on the drive PIDOS and stays on after a restart, too. Switched off, the
file is called `sys/log-old.txt`.

Without the menu: create an empty file `log.txt` in the folder `sys` of the drive PIDOS and start again; to
switch it off, delete the file.

PiDOS then writes into it what happens at the start, and while it runs every 10 seconds the speed, the
clock, the Voodoo, the program running and the places where the cores spend their time. Every start begins
the file anew. It can also be fetched over the network and in the browser. `tools/profile.py` shows the names
of the places.

**Problems?** Switch the log on, restart the Pi, reproduce the problem and post the file `sys/log.txt` in an [issue](https://github.com/simplemusic-repo/PiDOS/issues).

## Building

On Linux (x86_64) with git, curl, make, gcc, python3, mtools, parted, device-tree-compiler and nasm:

```
scripts/setup.sh            # compiler, Circle, 86Box, SeaBIOS, firmware
scripts/build-kernel.sh
scripts/make-freedos.py FD14LITE.img work/freedos/freedos.img   # if you like
scripts/make-image.sh       # work/out/PiDOSvX.XX.img
scripts/make-update.sh      # work/out/PiDOSvX.XX-update.zip
```

`FD14LITE.img` is the LiteUSB image of [FreeDOS 1.4](https://www.freedos.org/download/).

`tests/pi5` has a stand-in for a Pi 5 for QEMU, in which the kernel for the Pi 5 / 500 starts on a PC.

## License

GPL 3, see [LICENSE](LICENSE). Firmware for Bluetooth and WLAN: Cypress, see
`image/bt/LICENCE.cypress.txt` and `image/wlan/LICENCE.txt`. Network: [lwIP](https://savannah.nongnu.org/projects/lwip/) (BSD),
[Mbed TLS](https://github.com/Mbed-TLS/mbedtls) (Apache 2.0), [miniz](https://github.com/richgel999/miniz) (MIT), certificates: Mozilla (MPL 2.0).
SoundFont player: [TinySoundFont](https://github.com/schellingb/TinySoundFont) (MIT), the SoundFont: TimGM6mb by Tim Brechbill (GPL 2).
Network for DOS: packet drivers of Crynwr (GPL) and [mTCP](http://www.brutman.com/mTCP/) by Michael Brutman (GPL 3), both with their sources in
[MicroWeb](https://github.com/jhhoward/MicroWeb).
86Box: GPL 2 or later. Circle: GPL 3. SeaBIOS: LGPL 3. FreeDOS: mostly GPL, the details and sources of the
single programs are on the FreeDOS disk in `C:\FREEDOS\APPINFO` and `DOC`.
