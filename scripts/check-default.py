#!/usr/bin/env python3
# "Auf Standard" in the menu must make the same PC as the image has: compares
# core/default_cfg.h with image/pidos.cfg. With "write" the header is made new.
import os, re, sys
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
cfg = open(os.path.join(root, 'image/pidos.cfg')).read().splitlines()
h = os.path.join(root, 'core/default_cfg.h')
text = ('/* the PC as it comes, made from image/pidos.cfg by scripts/check-default.py write */\n'
        'static const char default_cfg[] =\n' + ''.join('    "%s\\n"\n' % l.replace('\\', '\\\\').replace('"', '\\"') for l in cfg) + ';\n')
if sys.argv[1:] == ['write']: open(h, 'w').write(text)
elif open(h).read() != text: sys.exit('core/default_cfg.h differs from image/pidos.cfg: scripts/check-default.py write')
