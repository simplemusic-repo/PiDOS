#!/usr/bin/env python3
"""Cut the big device tables of 86Box down to what PiDOS offers.
   Everything that is in no table any more is left out by the linker.
   gen-tables.py <86Box/src> <output folder>"""
import os, re, sys
src, out = sys.argv[1], sys.argv[2]
os.makedirs(out, exist_ok=True)

MACHINES = ['ami471', 'vli486sv2g', '486sp3c', 'ls486e', '486sp3g']
VIDEO = '''device_none device_internal vga_device et4000_isa_device
 s3_86c805_vlb_device et4000w32p_vlb_device gd5428_vlb_device
 s3_trio64_pci_device s3_virge_pci_device gd5446_pci_device bochs_svga_device'''.split()
SOUND = '''device_none device_internal adlib_device sb_1_device sb_2_device sb_pro_v2_device
 sb_16_device sb_awe32_device gus_device'''.split()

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
missing = [m for m in MACHINES if m not in found]
assert not missing, missing
free = open(os.path.join(os.path.dirname(__file__), '../core/machine_entry.inc')).read()
write("machine_table.c", t[:a].replace("#include <86box/machine.h>", "#include <86box/machine.h>\n\nextern int machine_pidos_init(const machine_t *);") + '\n' + free + ''.join(found[m].rstrip().rstrip(',') + ',\n' for m in MACHINES) + end + t[b:])

def cut(path, name, marker, keep, field):
    t = read(path)
    a = t.index(marker) + len(marker)
    b = t.index('\n};', a)
    rows, seen = [], set()
    for l in t[a:b].split('\n'):
        m = re.search(field, l)
        if m and m.group(1) in keep and m.group(1) not in seen and not l.strip().startswith('/*'):
            rows.append(l); seen.add(m.group(1))
        elif re.search(r'NULL', l) and not m: rows.append(l)
    assert seen == set(keep), set(keep) - seen
    t = t[:a] + '\n' + '\n'.join(rows) + t[b:]
    write(name, t)
    return t

t = cut('video/vid_table.c', 'vid_table.c', 'video_cards[] = {', VIDEO, r'\.device = &(\w+)')
cut('sound/sound.c', 'sound.c', 'sound_cards[] = {', SOUND, r'\{\s*&(\w+)')
