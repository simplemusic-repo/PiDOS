#!/usr/bin/env python3
"""Names for the "profile" lines of sys/log.txt: profile.py log.txt kernel.elf [from-second [to-second]]
kernel.elf must be the one of the same version and Pi (work/out/PiDOSvX.XX-pi4.elf)."""
import bisect, re, subprocess, sys
from collections import Counter

log, elf = sys.argv[1], sys.argv[2]
since, until = [float(a) for a in sys.argv[3:5]] + [0, 1e9][len(sys.argv) - 3:]
syms = []
for line in subprocess.run(['nm', '-C', elf], capture_output=True, text=True).stdout.splitlines():
    p = line.split(None, 2)
    if len(p) == 3 and p[1] in 'tTwW' and not p[2].startswith('$'):
        syms.append((int(p[0], 16), p[2]))
syms.sort()
at = [a for a, _ in syms]
total, where = Counter(), {}
for line in open(log, errors='replace'):
    t = re.match(r'(?:\x1b\[[\d;]*m)?(\d+):(\d+):([\d.]+)', line)
    s = int(t[1]) * 3600 + int(t[2]) * 60 + float(t[3]) if t else 0
    if not since <= s <= until: continue
    if ' speed: ' in line: print(line.strip())
    m = re.search(r'profile: core (\d): (\d+), compiled (\d+)(.*)', line)
    if not m: continue
    c = where.setdefault(m[1], Counter())
    total[m[1]] += int(m[2])
    c['compiled code'] += int(m[3])
    for a, n in re.findall(r' ([0-9a-f]+):(\d+)', m[4]):
        a = int(a, 16)
        names = {syms[k][1] for k in range(max(bisect.bisect_right(at, a) - 1, 0), bisect.bisect_left(at, a + 64))}
        c[' / '.join(sorted(names)[:3])] += int(n)
for core in sorted(where):
    print(f'\ncore {core}, {total[core]} samples')
    for name, n in where[core].most_common(25): print(f'  {100 * n / max(total[core], 1):5.1f} %  {name}')
