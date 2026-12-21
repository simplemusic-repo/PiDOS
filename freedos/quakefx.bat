@ECHO OFF
C:
CD \GAMES\QUAKEFX
CALL QFXOWN.BAT
@ECHO OFF
SET FX_GLIDE_SWAPINTERVAL=0
QDOSFX.EXE -nocdaudio %1 %2 %3 %4 %5 %6
SET FX_GLIDE_SWAPINTERVAL=
CD \
ECHO.
ECHO  No picture? Ctrl+Esc: switch the Voodoo on (Picture) and 64 MB of memory (PC)
