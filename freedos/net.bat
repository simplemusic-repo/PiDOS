@echo off
REM The network for DOS programs. In the menu of PiDOS (Ctrl+Esc): Network, Card in the PC,
REM NE2000 (any of the ISA ones). On an 8088 or 8086 take an 8 bit one and type NET XT.
SET MTCPCFG=C:\NET\MTCP.CFG
IF "%1"=="XT" GOTO XT
IF "%1"=="xt" GOTO XT
C:\NET\NE2000 0x60 10 0x300
GOTO ON
:XT
C:\NET\NE2000XT 0x60 3 0x320
:ON
IF ERRORLEVEL 1 GOTO END
C:\NET\DHCP
SET PATH=%PATH%;C:\NET
ECHO.
ECHO PING, HTGET (fetches a file: HTGET -o FILE http://...), DHCP
:END
