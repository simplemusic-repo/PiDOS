#!/usr/bin/env python3
"""Cut the big device tables of 86Box down to what PiDOS offers.
   Everything that is in no table any more is left out by the linker.
   gen-tables.py <86Box/src> <output folder>"""
import os, re, sys
src, out = sys.argv[1], sys.argv[2]
os.makedirs(out, exist_ok=True)

# boards: everything from the 286 to Super Socket 7 that has an ISA bus
TYPES = '286 386SX 386DX 386DX_486 486 486_S2 486_S3 486_S3_PCI SOCKET1 SOCKET2 SOCKET3 SOCKET3_PCI SOCKET4 SOCKET5 SOCKET7_3V SOCKET7 SOCKETS7'.split()
NOT_MACHINES = {'vaxmate'}
# cards that are left out: other buses (MCA, EISA, C-Bus, AGP) and chips whose code is not built in
NOT_VIDEO = r'mca|eisa|agp|verite|creative_ct6240|voodoo_(banshee|3)|rage|xpert128|aiw128|mach64gt|millennium|mystique|mga|productiva|savage|trio3d|velocity|hd44780|im1024|pgc|genius|sigma|wy700|iskra|jega|ogc|nga|cga|mda|ega|hercules|incolor|colorplus|quadcolor|v6355|gb1024|compaq|et2000|inmos'
NOT_SOUND = r'mca|pc98|ct2720|ac97|ad1881|cs4297a|si3036|usb|opl2board|imfc|speech|ssi2001|soundmaster|voicemaster|reply|mcv|chipchat|acpa|ncr|entertainer|pssj|tndy|saaym|mmb|vortex2|sscape'

def read(p): return open(os.path.join(src, p), encoding='utf-8', errors='replace').read()
def write(p, t):
    p = os.path.join(out, p)
    if not os.path.exists(p) or open(p).read() != t: open(p, 'w').write(t)

# machines: entries are "    {" ... "    }," blocks
t = read('machine/machine_table.c')
a = t.index('machine_t machines[] = {') + len('machine_t machines[] = {')
b = t.index('\n};', a)
found = {}
for e in re.findall(r'^    \{\n.*?^    \},?\n', t[a:b] + '\n', re.M | re.S):
    m = re.search(r'\.internal_name\s*=\s*"([^"]+)"', e)
    if m: found[m.group(1)] = e
    elif 'NULL' in e: end = e
free = open(os.path.join(os.path.dirname(__file__), '../core/machine_entry.inc')).read()
MACHINES = [n for n, e in found.items() if re.search(r'\.type\s*=\s*MACHINE_TYPE_(%s),' % '|'.join(TYPES), e) and n not in NOT_MACHINES
            and not re.search(r'MACHINE_(PS2_MCA|MCA|BUS_MCA)', e)]
write("machine_table.c", t[:a].replace("#include <86box/machine.h>", "#include <86box/machine.h>\n\nextern int machine_pidos_init(const machine_t *);") + '\n' + free + ''.join(found[m].rstrip().rstrip(',') + ',\n' for m in MACHINES) + end + t[b:])

def cut(path, name, marker, drop, field):
    t = read(path)
    a = t.index(marker) + len(marker)
    b = t.index('\n};', a)
    rows = [l for l in t[a:b].split('\n') if not ((m := re.search(field, l)) and re.search(drop, m.group(1)))]
    t = t[:a] + '\n'.join(rows) + t[b:]
    write(name, t)

t = read('video/vid_table.c')
cut('video/vid_table.c', 'vid_table.c', 'video_cards[] = {', NOT_VIDEO, r'\.device = &(\w+)')
p = os.path.join(out, 'vid_table.c'); t = open(p).read()                  # cards of old settings files
a = t.index('video_cards_migrate[] = {') + 25; b = t.index('\n};', a)
t = t[:a] + '\n'.join(l for l in t[a:b].split('\n') if not ((m := re.search(r'\.device = &(\w+)', l)) and re.search(NOT_VIDEO, m.group(1)))) + t[b:]
open(p, 'w').write(t)
cut('sound/sound.c', 'sound.c', 'sound_cards[] = {', NOT_SOUND, r'\{\s*&(\w+)')
