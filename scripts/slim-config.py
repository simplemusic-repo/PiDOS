#!/usr/bin/env python3
"""slim-config.py 86Box/src: every setting of every card in 86Box carries a table of 32 BIOSes,
nearly always empty. That is 10 MB of zeros in each kernel, to be loaded at every start and
to be kept on the card up to six times. Here the table becomes a pointer to one of its own
length. Run by setup.sh after the patches, once."""
import os, re, sys
src = sys.argv[1]
h = src + '/include/86box/device.h'
t = open(h, encoding='latin-1').read()
old = '    const device_config_bios_t       bios[32];\n'
if old not in t: sys.exit('slim-config: done already' if 'device_no_bios' in t else 'slim-config: device.h is not as expected')
def skip(s, i):                             # the end of the brace that opens at i
    depth = 0
    while True:
        c = s[i]
        if c == '"':
            i += 1
            while s[i] != '"': i += 2 if s[i] == '\\' else 1
        elif s.startswith('/*', i): i = s.index('*/', i) + 1
        elif s.startswith('//', i): i = s.index('\n', i)
        elif c == "'":
            i += 1
            while s[i] != "'": i += 2 if s[i] == '\\' else 1
        elif c == '{': depth += 1
        elif c == '}':
            depth -= 1
            if not depth: return i + 1
        i += 1
n = m = 0
for d, _, fs in os.walk(src):
    for f in fs:
        if not f.endswith(('.c', '.h', '.cpp')): continue
        p = os.path.join(d, f); s = open(p, encoding='latin-1', newline='').read(); o = []; at = 0
        for x in re.finditer(r'\.bios\s*=\s*(?=\{)', s):
            if x.start() < at: sys.exit('slim-config: nested in ' + p)
            e = skip(s, x.end()); body = s[x.end():e]
            o.append(s[at:x.end()])
            if re.fullmatch(r'\{\s*(\{\s*(0|NULL)?\s*\}\s*,?\s*)?\}', body): o.append('device_no_bios'); n += 1
            else: o.append('(const device_config_bios_t[]) ' + body[:-1].rstrip().rstrip(',') + ', { 0 } }'); m += 1
            at = e
        if at: open(p, 'w', encoding='latin-1', newline='').write(''.join(o) + s[at:])
t = open(h, encoding='latin-1').read().replace(old, '    const device_config_bios_t      *bios;\n')
t = t.replace('typedef struct _device_config_ {', 'extern const device_config_bios_t device_no_bios[];\n\ntypedef struct _device_config_ {', 1)
open(h, 'w', encoding='latin-1').write(t)
p = src + '/device.c'; s = open(p, encoding='latin-1').read()
i = s.index('\n', s.rindex('#include <86box/')) + 1
open(p, 'w', encoding='latin-1').write(s[:i] + '\nconst device_config_bios_t device_no_bios[1] = { { 0 } };\n' + s[i:])
print(f'slim-config: {n} empty tables, {m} filled ones')
