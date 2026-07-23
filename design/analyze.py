#!/usr/bin/env python3
"""Downsample 2x design PNG to 1x (144x168), quantize to white/gray/black, find bands."""
from PIL import Image

img = Image.open('/Users/taea/projects/kani-watchface/design/design_2x.png').convert('RGB')
W, H = 144, 168

def quantize(rgb):
    r, g, b = rgb
    lum = (r + g + b) / 3
    if lum < 100:
        return 0  # black
    elif lum < 230:
        return 1  # gray
    return 2  # white

# 1x grid: average each 2x2 block then quantize
grid = []
px = img.load()
for y in range(H):
    row = []
    for x in range(W):
        rs = gs = bs = 0
        for dy in range(2):
            for dx in range(2):
                r, g, b = px[x*2+dx, y*2+dy]
                rs += r; gs += g; bs += b
        row.append(quantize((rs/4, gs/4, bs/4)))
    grid.append(row)

# Row profile: count black/gray per row
print("=== row profile (y: black, gray) — only rows with content ===")
prev = None
for y in range(H):
    nb = grid[y].count(0)
    ng = grid[y].count(1)
    cur = (nb > 0, ng > 0)
    if cur != prev:
        print(f"y={y:3d}: black={nb:3d} gray={ng:3d}  <-- change")
        prev = cur

# Save quantized 1x preview scaled x3 for viewing
out = Image.new('RGB', (W, H))
pal = {0: (0,0,0), 1: (170,170,170), 2: (255,255,255)}
opx = out.load()
for y in range(H):
    for x in range(W):
        opx[x, y] = pal[grid[y][x]]
out.resize((W*3, H*3), Image.NEAREST).save('/Users/taea/projects/kani-watchface/design/quant_1x.png')
print("saved quant_1x.png")

# Save grid as text for later use
with open('/Users/taea/projects/kani-watchface/design/grid.txt', 'w') as f:
    for y in range(H):
        f.write(''.join({0:'#',1:'+',2:'.'}[v] for v in grid[y]) + '\n')
print("saved grid.txt")
