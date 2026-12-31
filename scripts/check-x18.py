#!/usr/bin/env python3
"""X18 holds where the PC's memory is seen (core/fastmem.c). No function of the
kernel may change it, apart from those that put it back (the wrappers in
core/stubs_pi.c and what they wrap, the exception stubs) and some that never run
on the PC's core. Usage: check-x18.py objdump kernel.elf"""
import re, subprocess, sys
ALLOWED = {'__wrap__svfprintf_r', '__wrap__vfprintf_r', '__wrap___multf3', '_svfprintf_r', '_vfprintf_r', '__multf3',
           'PiDOSSynchronousStub', 'IRQStub', 'FIQStub',
           '__hexnan'}                 # strtod("nan(...)"): settings, on the first core
out = subprocess.run([sys.argv[1], '-d', sys.argv[2]], capture_output=True, text=True).stdout
bad, f = set(), ''
for l in out.splitlines():
    m = re.match(r'^[0-9a-f]+ <(.*)>:', l)
    if m:
        f = m.group(1)
    elif re.search(r'\b[xw]18\b', l) and f not in ALLOWED:
        bad.add(f)
    # Pi 3: the linker moves single instructions out of a function; the jump back names it
    elif f.startswith('__erratum_') and f in bad and (m := re.search(r'\bb\t[0-9a-f]+ <([^+>]+)', l)) and m.group(1) in ALLOWED:
        bad.discard(f)
if bad:
    print('X18 used by:', ' '.join(sorted(bad)))
    sys.exit(1)
