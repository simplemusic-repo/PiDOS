#!/usr/bin/env python3
"""make-freedos.py FD14LITE.img out.img [bench [duke [turrican [tomb [quakefx [cc]]]]]] -- a hard disk with FreeDOS, ready to start,
   made from the FreeDOS 1.4 "LiteUSB" image. Needs mtools and nasm.
   bench: unpacked DOSBench, goes to C:\\BENCH; its Doom shareware to C:\\GAMES.
   duke: unpacked DN3DSW13.SHR of the Duke Nukem 3D shareware, turrican: unpacked demo
   of Turrican II, tomb: unpacked 3dfx demo of Tomb Raider, cc: WESTWOOD/DEMO/INSTALL and
   DEMOM.MIX of the Command & Conquer demo in one folder,
   quakefx: QDOS for the Voodoo with ID1\\PAK0.PAK of the Quake shareware, all go to C:\\GAMES."""
import os, struct, subprocess, sys, tempfile, zipfile
src, out = sys.argv[1], sys.argv[2]
here = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'freedos')
SPT, HEADS, CYLS, START = 63, 16, 260, 63       # 127 MB
total = SPT * HEADS * CYLS
d = tempfile.mkdtemp()
def run(*a): subprocess.run(a, check=True, stdout=subprocess.DEVNULL)
old = open(src, 'rb').read()
off = struct.unpack_from('<I', old, 446 + 8)[0] * 512
run('mcopy', '-s', '-n', '-i', f'{src}@@{off}', '::/packages', '::/KERNEL.SYS', '::/COMMAND.COM', d)

with open(out, 'wb') as f: f.truncate(total * 512)
run('mformat', '-i', f'{out}@@{START * 512}', '-h', str(HEADS), '-s', str(SPT),
    '-H', str(START), '-T', str(total - START), '-v', 'FREEDOS', '::')
with open(out, 'r+b') as f:
    # start code of FreeDOS, our own sizes
    mbr = bytearray(old[:446]) + bytearray(66)
    end = CYLS - 1
    mbr[446:462] = struct.pack('<BBBBBBBBII', 0x80, 1, 1, 0, 6, HEADS - 1, SPT | (end >> 2 & 0xC0), end & 255,
                               START, total - START)
    mbr[510:512] = b'\x55\xaa'
    f.write(mbr)
    f.seek(START * 512); new = bytearray(f.read(512)); boot = old[off:off + 512]
    new[0:3] = boot[0:3]; new[3:11] = boot[3:11]; new[62:] = boot[62:]
    new[36] = 0x80
    f.seek(START * 512); f.write(new)

t = os.path.join(d, 'c'); fd = os.path.join(t, 'FREEDOS')
for s in ('BIN', 'NLS', 'DOC', 'APPINFO'): os.makedirs(os.path.join(fd, s))
os.makedirs(os.path.join(t, 'TEMP'))
for root, _, files in os.walk(os.path.join(d, 'packages')):
    for n in files:
        if not n.lower().endswith('.zip'): continue
        z = zipfile.ZipFile(os.path.join(root, n))
        for i in z.infolist():
            p = i.filename.upper().split('/')
            if i.is_dir() or p[0] not in ('BIN', 'NLS', 'DOC', 'APPINFO'): continue
            if p[0] == 'APPINFO' and not p[-1].endswith('.LSM'): continue
            if p[0] == 'DOC' and not any(w in p[-1] for w in ('COPYING', 'LICENSE', 'LICENCE')): continue
            o = os.path.join(fd, *p); os.makedirs(os.path.dirname(o), exist_ok=True)
            open(o, 'wb').write(z.read(i))
for n in ('fdconfig.sys', 'fdauto.bat'):
    open(os.path.join(t, n.upper()), 'wb').write(open(os.path.join(here, n), 'rb').read().replace(b'\r', b'').replace(b'\n', b'\r\n'))
run('nasm', '-f', 'bin', '-o', os.path.join(fd, 'BIN', 'PDBENCH.COM'), os.path.join(here, '..', 'dos', 'pdbench.asm'))
run('nasm', '-f', 'bin', '-o', os.path.join(fd, 'BIN', 'CDFIRST.COM'), os.path.join(here, '..', 'dos', 'cdfirst.asm'))
run('bash', os.path.join(here, '..', 'dos', 'voodoo', 'build.sh'), os.path.join(fd, 'BIN', 'VDBENCH.COM'))
img = f'{out}@@{START * 512}'
# the kernel for every PC from the 8086 on; the one in the root of the image needs a 386
run('mcopy', '-i', img, os.path.join(fd, 'BIN', 'KERNL86.SYS'), '::/KERNEL.SYS')
run('mcopy', '-i', img, os.path.join(d, 'COMMAND.COM'), '::/')
run('mcopy', '-s', '-i', img, *[os.path.join(t, n) for n in sorted(os.listdir(t))], '::/')
def args(n): return sys.argv[n] if len(sys.argv) > n else ''
def put(where, *f): run('mcopy', '-i', img, *f, '::' + where)
def folder(where, src):
    run('mmd', '-i', img, '::' + where)
    run('mcopy', '-s', '-Q', '-i', img, *[os.path.join(src, n) for n in sorted(os.listdir(src))], '::' + where + '/')
bench, duke, turrican, tomb, quakefx, cc = args(3), args(4), args(5), args(6), args(7), args(8)
run('mmd', '-i', img, '::/GAMES')
if bench:
    put('/BENCH.BAT', os.path.join(here, 'bench.bat'))
    folder('/BENCH', bench)
    doom = os.path.join(bench, 'MARKS', 'DOOMS')
    if os.path.exists(os.path.join(doom, 'DOOM1.WAD')):     # the shareware episode, set up for the Sound Blaster
        run('mmd', '-i', img, '::/GAMES/DOOM')
        put('/GAMES/DOOM/', *[os.path.join(doom, n) for n in ('DOOM.EXE', 'DOOM1.WAD', 'SETUP.EXE', 'HELPME.TXT', 'ORDER.FRM')],
            os.path.join(here, 'default.cfg'))
        put('/GAMES/DOOM.BAT', os.path.join(here, 'doom.bat'))
    if os.path.exists(os.path.join(bench, 'MARKS', 'QUAKES', 'QUAKE.EXE')):     # stays where the benchmark wants it
        put('/GAMES/QUAKE.BAT', os.path.join(here, 'quake.bat'))
if duke:                                                    # unpacked DN3DSW13.SHR, set up for the Sound Blaster
    folder('/GAMES/DUKE3D', duke)
    put('/GAMES/DUKE.BAT', os.path.join(here, 'duke.bat'))
    cfg = os.path.join(here, 'duke3d.cfg')
    if os.path.exists(cfg): put('/GAMES/DUKE3D/DUKE3D.CFG', cfg)
if turrican:                                                # the demo of Turrican II; does not run with EMM386
    folder('/GAMES/TURRICAN', turrican)
    put('/GAMES/TURRICAN.BAT', os.path.join(here, 'turrican.bat'))
if cc:                                                      # the demo of Command & Conquer, set up for the Sound Blaster 16
    folder('/GAMES/CC', cc)
    put('/GAMES/CC.BAT', os.path.join(here, 'cc.bat'))
    put('/GAMES/CC/CONQUER.INI', os.path.join(here, 'conquer.ini'))
if tomb:                                                    # the 3dfx demo of Tomb Raider, set up for the Sound Blaster
    folder('/GAMES/TOMB', tomb)
    put('/GAMES/TOMB.BAT', os.path.join(here, 'tomb.bat'))
    put('/GAMES/TOMB/HMISET.CFG', os.path.join(here, 'hmiset.cfg'))
if quakefx:                                                 # Quake on the Voodoo: qdosfx.exe, CWSDPMI.EXE, gl.dxe (fxmesa), glide3x.dxe (sst1), ID1
    folder('/GAMES/QUAKEFX', quakefx)
    put('/GAMES/QUAKEFX.BAT', os.path.join(here, 'quakefx.bat'))
    put('/GAMES/QFX512.BAT', os.path.join(here, 'qfx512.bat'))
    put('/GAMES/QFXBENCH.BAT', os.path.join(here, 'qfxbench.bat'))
    put('/GAMES/QUAKEFX/QFXBENCH.CFG', os.path.join(here, 'qfxbench.cfg'))
    put('/GAMES/QUAKEFX/QFXOWN.BAT', os.path.join(here, 'qfxown.bat'))
run('mdir', '-i', img, '::/')
print(f'{out}: {total * 512 // 1024 // 1024} MB, geometry {SPT} {HEADS} {CYLS}')
