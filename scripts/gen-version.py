#!/usr/bin/env python3
"""version.h of 86Box without CMake: gen-version.py version.h.in version.h"""
import re, sys
v = {'CMAKE_PROJECT_NAME': '86Box', 'CMAKE_PROJECT_VERSION': '7.0', 'CMAKE_PROJECT_VERSION_MAJOR': '7',
     'CMAKE_PROJECT_VERSION_MINOR': '0', 'CMAKE_PROJECT_VERSION_PATCH': '0', 'EMU_BUILD_NUM': '0',
     'EMU_COPYRIGHT_YEAR': '2026'}
t = open(sys.argv[1]).read()
t = re.sub(r'#cmakedefine (\w+).*', r'/* \1 */', t)
open(sys.argv[2], 'w').write(re.sub(r'@(\w+)@', lambda m: v.get(m.group(1), ''), t))
