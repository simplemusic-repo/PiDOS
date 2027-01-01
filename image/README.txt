PiDOS - a PC without an operating system on the Raspberry Pi 4 / 400
and, as a beta, on the Pi 5 / 500 and the Pi 3 (3B, 3B+)

At the first start the Pi sets up the drive PIDOS on the card.
Then FreeDOS starts. Menu: Ctrl+Esc, floppies and CDs: Ctrl+Tab.

Copy your own files to the drive PIDOS:

  fdd, hdd, cd    floppies, hard disks and CDs (image files)
  hdd/<folder>    a folder as a hard disk: add it in the menu under Hard disks
  soundfonts      SoundFonts (.sf2) for MIDI: menu, Sound
  roms            if you like, the ROM set of 86Box: the folders machines,
                  video, sound ... go straight into roms. Then the menu
                  offers real boards and cards.

Problems: menu, System, Log file: On, and restart. Then look into sys/log.txt.
No picture? Create the empty file sys/log.txt on a computer instead.

Warning: when the image is written again, the first start erases everything
on the drive PIDOS. Save your own files first.
