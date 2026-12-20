@ECHO OFF
C:
CD \GAMES\QUAKEFX
SET FX_GLIDE_SWAPINTERVAL=0
QDOSFX.EXE -nocdaudio %1 %2 %3 %4 %5 %6
SET FX_GLIDE_SWAPINTERVAL=
CD \
ECHO.
ECHO  Kein Bild? Dann Strg+Esc: Voodoo einschalten (Bild) und 64 MB Speicher (PC)
