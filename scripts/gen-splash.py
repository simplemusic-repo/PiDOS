#!/usr/bin/env python3
# Draws the start picture: art/splash.svg and kernel/splash.bin (256 colours
# RGBx, then 960 x 720 bytes). Needs cairosvg and pillow; the results are kept
# in the repository, so a build does not need this.
import io, os, re
import cairosvg
from PIL import Image
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
W, H = 960, 720
SCALE = 0.4         # kernel/display.cpp: the dots and the status line go with it
src = open(os.path.join(root, 'core/font8x16.c'), encoding='latin-1').read()
body = re.sub(r'/\*.*?\*/', '', src[src.index('{', src.index('pidos_font')):], flags=re.S)
font = [int(v, 0) for v in re.findall(r'0x[0-9A-Fa-f]+|\b\d+\b', body)]
assert len(font) >= 4096
def text(chars, x, y, s, fill, gap=0):
    d = ''
    for c in chars:
        for r in range(16):
            for b in range(8):
                if font[c * 16 + r] & 0x80 >> b: d += f'M{x + b * s} {y + r * s}h{s}v{s}h-{s}z'
        x += 8 * s + gap
    return f'<path d="{d}" fill="{fill}" shape-rendering="crispEdges"/>'
o = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}">', '''<defs>
<linearGradient id="case" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#efe6cf"/><stop offset="1" stop-color="#c9bd9f"/></linearGradient>
<linearGradient id="side" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#d8cdb2"/><stop offset="1" stop-color="#a99d80"/></linearGradient>
<radialGradient id="tube" cx=".5" cy=".42" r=".75"><stop offset="0" stop-color="#1c4f9c"/><stop offset="1" stop-color="#06183a"/></radialGradient>
<radialGradient id="back" cx=".5" cy=".4" r=".75"><stop offset="0" stop-color="#1b2a44"/><stop offset="1" stop-color="#000"/></radialGradient>
</defs>''', f'<rect width="{W}" height="{H}" fill="url(#back)"/>',
     f'<g transform="translate({W / 2} {H / 2}) scale({SCALE}) translate({-W / 2} {-H / 2})">']   # the picture at 40 %
# monitor
o.append('<ellipse cx="480" cy="494" rx="300" ry="16" fill="#03060c" opacity=".65"/>')
o.append('<rect x="310" y="72" width="340" height="262" rx="20" fill="url(#case)"/>')
o.append('<rect x="336" y="96" width="288" height="206" rx="16" fill="#3b372d"/>')
o.append('<rect x="344" y="104" width="272" height="190" rx="22" fill="url(#tube)"/>')
o.append(text([0xE3, 0x3A, 0x5C, 0x3E], 372, 148, 6, '#ffc24a'))          # pi : \ >
o.append('<rect x="566" y="226" width="30" height="8" fill="#ffc24a"/>')
o.append('<path d="M362 116Q480 104 598 116L590 132Q480 121 370 132z" fill="#fff" opacity=".10"/>')
o.append('<rect x="604" y="314" width="22" height="8" rx="2" fill="#57c95a"/>')
o.append('<path d="M420 334h120l16 24h-152z" fill="url(#side)"/>')
# desktop case
o.append('<rect x="210" y="358" width="540" height="126" rx="12" fill="url(#case)"/>')
o.append('<rect x="210" y="470" width="540" height="14" rx="7" fill="#a99d80"/>')
for y in (376, 418):
    o.append(f'<rect x="530" y="{y}" width="190" height="34" rx="4" fill="#b8ac8d"/>')
    o.append(f'<rect x="542" y="{y + 12}" width="166" height="7" rx="2" fill="#2b2822"/>')
    o.append(f'<rect x="690" y="{y + 23}" width="18" height="6" rx="1" fill="#8d8268"/>')
    o.append(f'<rect x="544" y="{y + 24}" width="9" height="5" fill="#57c95a"/>')
for i in range(9): o.append(f'<rect x="240" y="{380 + i * 8}" width="150" height="3.5" rx="1.5" fill="#9b8f72"/>')
o.append('<rect x="436" y="384" width="42" height="24" rx="4" fill="#8d8268"/><rect x="436" y="420" width="42" height="24" rx="4" fill="#8d8268"/>')
# name
word = [ord(c) for c in 'PiDOS']
o.append(text(word, 324, 512, 8, '#03060c')); o.append(text(word, 320, 508, 8, '#f4ecd8'))
o.append('</g></svg>')
svg = '\n'.join(o)
open(os.path.join(root, 'art/splash.svg'), 'w').write(svg)
im = Image.open(io.BytesIO(cairosvg.svg2png(svg.encode(), output_width=W, output_height=H))).convert('RGB')
q = im.quantize(256, dither=Image.Dither.FLOYDSTEINBERG)
pal = (q.getpalette() + [0] * 768)[:768]
with open(os.path.join(root, 'kernel/splash.bin'), 'wb') as f:
    for i in range(256): f.write(bytes((pal[i * 3 + 2], pal[i * 3 + 1], pal[i * 3], 0)))   # as u32: 0xRRGGBB
    f.write(q.tobytes())
q.convert('RGB').save('/tmp/splash.png')
