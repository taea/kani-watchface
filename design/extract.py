#!/usr/bin/env python3
"""Extract design elements from raw SVG into C-ready data."""
import re

svg = open('/Users/taea/projects/kani-watchface/design/design_raw.svg').read()
artwork = svg.split('<g id="artwork">')[1].split('<g id="grid"')[0]

rects = []
for m in re.finditer(r'<rect([^>]*)/>', artwork):
    a = m.group(1)
    def g(k, d='0'):
        mm = re.search(k + r'="([^"]*)"', a)
        return mm.group(1) if mm else d
    rects.append(dict(x=float(g('x')), y=float(g('y')), w=float(g('width')),
                      h=float(g('height')), cls=g('class', '')))

# ---- 1. Bubble frame pieces (thin long rects + small corner rects, y 130..230)
print("=== BUBBLE PIECES (2x coords) ===")
for r in rects:
    if 125 < r['y'] < 235 and not (6 < r['w'] < 8 and 6 < r['h'] < 8):
        print(f"  x={r['x']:7.2f} y={r['y']:7.2f} w={r['w']:7.2f} h={r['h']:6.2f} cls={r['cls']}")

# ---- 2. Crab dots: ~6.5 px black dots in y 200..300
crab = [r for r in rects if 195 < r['y'] < 300 and 5.5 < r['w'] < 7.5 and r['cls'] in ('', 'st10', 'st4')
        and r['x'] > 60 and r['x'] < 220]
print(f"\n=== CRAB: {len(crab)} dots ===")
xs = sorted(set(round(r['x'], 1) for r in crab))
ys = sorted(set(round(r['y'], 1) for r in crab))
x0, y0 = min(xs), min(ys)
pitch = 6.545  # from observed 6.55/6.44
def snap(v, o, p):
    return round((v - o) / p)
cols = max(snap(r['x'], x0, pitch) for r in crab) + 1
rows = max(snap(r['y'], y0, 6.44) for r in crab) + 1
print(f"origin=({x0},{y0}) grid={cols}x{rows}")
gridm = [[0]*cols for _ in range(rows)]
for r in crab:
    gridm[snap(r['y'], y0, 6.44)][snap(r['x'], x0, pitch)] = 1
for row in gridm:
    print('  ' + ''.join('#' if v else '.' for v in row))
print("C rows (hex, bit msb=left):")
for row in gridm:
    v = 0
    for c in row:
        v = (v << 1) | c
    print(f"  0x{v:0{(cols+3)//4}X},")

# ---- 3. Bottom bar ragged edge: 6.5 dots at y 285..296
edge = [r for r in rects if 283 < r['y'] < 297 and 5.5 < r['w'] < 7.5]
print(f"\n=== EDGE: {len(edge)} blocks ===")
edge.sort(key=lambda r: r['x'])
for r in edge:
    print(f"  x={r['x']:7.2f} y={r['y']:6.2f} cls={r['cls'] or 'BLACK'}")

# ---- 4. Robot icon: dots in bottom bar y > 296, sizes ~7 or st12/st16
icon = [r for r in rects if r['y'] > 296 and (6.5 < r['w'] < 7.7 or r['cls'] in ('st12', 'st16'))]
print(f"\n=== ICON: {len(icon)} dots ===")
if icon:
    ix0 = min(r['x'] for r in icon); iy0 = min(r['y'] for r in icon)
    p = 7.06
    ic = max(snap(r['x'], ix0, p) for r in icon) + 1
    ir = max(snap(r['y'], iy0, p) for r in icon) + 1
    print(f"origin=({ix0},{iy0}) grid={ic}x{ir}")
    im = [['.']*ic for _ in range(ir)]
    for r in icon:
        ch = {'st12': '+', 'st16': '+', 'st5': '5'}.get(r['cls'], '#')
        im[snap(r['y'], iy0, p)][snap(r['x'], ix0, p)] = ch
    for row in im:
        print('  ' + ''.join(row))

# ---- 5. battery path & misc top rects
print("\n=== TOP AREA rects (y<40) ===")
for r in rects:
    if r['y'] < 40:
        print(f"  x={r['x']:7.2f} y={r['y']:6.2f} w={r['w']:6.2f} h={r['h']:6.2f} cls={r['cls']}")

# ---- 6. big background rects (bottom bar bg etc)
print("\n=== LARGE rects ===")
for r in rects:
    if r['w'] > 20 and r['h'] > 8:
        print(f"  x={r['x']:7.2f} y={r['y']:7.2f} w={r['w']:7.2f} h={r['h']:6.2f} cls={r['cls']}")
