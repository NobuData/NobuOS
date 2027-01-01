#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The NobuOS Authors
"""Generate build/tables.inc: the boot fonts and the pixel-doubling table;
build/keys.inc: the keyboard; build/patterns.inc: the VDI fill patterns.

Colour screens use font8x8.txt, mono screens font8x16.txt, as on the ST.
See NOTICE for where the glyphs come from.
"""
import pathlib
root = pathlib.Path(__file__).resolve().parent.parent
out = []
for name, height in (("font6x6", 6), ("font8x8", 8), ("font8x16", 16)):
    out.append(f"{name}:")
    for line in (root / f"tools/{name}.txt").read_text().splitlines():
        row = line.split("|")[0].split()
        assert len(row) == height, line
        out.append("        .byte   " + ",".join("0x" + b for b in row))
out.append("doubled:")
def dbl(n):
    return sum(3 << (2 * b) for b in range(8) if n >> b & 1)
for i in range(0, 256, 8):
    out.append("        .word   " + ",".join(f"0x{dbl(n):04X}" for n in range(i, i + 8)))
# US keyboard, by scan code: plain, shifted, caps lock
def keys(text, start, table):
    for i, ch in enumerate(text):
        table[start + i] = ord(ch)
plain, shifted = [0] * 128, [0] * 128
for start, a, b in ((0x01, "\x1b", "\x1b"), (0x02, "1234567890-=", "!@#$%^&*()_+"),
                    (0x0E, "\b\t", "\b\t"), (0x10, "qwertyuiop[]\r", "QWERTYUIOP{}\r"),
                    (0x1E, "asdfghjkl;'`", 'ASDFGHJKL:"~'), (0x2B, "\\zxcvbnm,./", "|ZXCVBNM<>?"),
                    (0x39, " ", " "), (0x4A, "-", "-"), (0x4E, "+", "+"), (0x53, "\x7f", "\x7f"),
                    (0x60, "\\", "|"), (0x63, "()/*789456123", "()/*789456123"),
                    (0x71, ".\r", ".\r")):
    keys(a, start, plain)
    keys(b, start, shifted)
for scan, ch in ((0x47, "7"), (0x48, "8"), (0x4B, "4"), (0x4D, "6"), (0x50, "2"), (0x52, "0")):
    shifted[scan] = ord(ch)
keys("0", 0x70, plain)
keys("0", 0x70, shifted)
caps = [c - 32 if 97 <= c <= 122 else c for c in plain]
out2 = []
for name, table in (("keys_plain", plain), ("keys_shifted", shifted), ("keys_caps", caps)):
    out2.append(f"{name}:")
    out2 += ["        .byte   " + ",".join(map(str, table[i:i + 16])) for i in range(0, 128, 16)]
(root / "build").mkdir(exist_ok=True)
(root / "build/tables.inc").write_text("\n".join(out) + "\n")
(root / "build/keys.inc").write_text("\n".join(out2) + "\n")

# VDI fill patterns, 16 x 16, drawn for NobuOS.  Patterns 1-8 are shades up to
# solid, the others textures; hatches are lines.
BAYER = ((0, 8, 2, 10), (12, 4, 14, 6), (3, 11, 1, 9), (15, 7, 13, 5))
def shade(k):
    return lambda x, y: BAYER[y % 4][x % 4] < 2 * k
patterns = [shade(k) for k in range(1, 9)] + [
    lambda x, y: y % 8 == 0 or x % 16 == (0 if y % 16 < 8 else 8),              # bricks
    lambda x, y: (x + y) % 8 == 0 or ((x - y) % 16 == 0 and (x + y) % 16 < 8),  # slanted bricks
    lambda x, y: (x % 8, y % 8) in ((0, 0), (1, 1), (2, 2), (4, 0), (3, 1), (6, 5)),            # grass
    lambda x, y: (x % 8, y % 4) in ((0, 0), (1, 1), (2, 1), (3, 0), (4, 0), (5, 1), (6, 1), (7, 0)),  # waves
    lambda x, y: (x % 8, y % 8) in ((1, 1), (1, 2), (5, 5), (5, 6)),            # rain
    lambda x, y: (x % 8 < 4) != (y % 8 < 4),                                    # checks
    lambda x, y: x % 4 == 0 and y % 4 == 0,                                     # dots
    lambda x, y: (x % 8 < 2 and y % 8 < 2) or (x % 8 in (4, 5) and y % 8 in (4, 5)),            # large dots
    lambda x, y: (x + y) % 8 == 0 or (x - y) % 8 == 0,                          # diamonds
    lambda x, y: (x % 8 - 3.5) ** 2 + (y % 8 - 3.5) ** 2 < 9,                   # balls
    lambda x, y: (x % 8 == 0 and y % 8 < 5) or (y % 8 == 0 and x % 8 < 5),      # corners
    lambda x, y: x % 8 + y % 8 < 7 and x % 8 > 0 and y % 8 > 0,                 # triangles
    lambda x, y: (x // 2 + y // 2) % 4 == 0 or ((x // 2 - y // 2) % 4 == 0 and y % 4 < 2),      # weave
    lambda x, y: x % 2 == 0 if y % 8 < 4 else y % 2 == 0,                       # basket
    lambda x, y: abs(x % 16 - 8) == y % 8,                                      # zigzag
    lambda x, y: x % 8 == 0 or y % 8 == 0 or (x % 8 == 4 and y % 8 == 4),       # tiles
]
hatches = [
    lambda x, y: (x + y) % 4 == 0,
    lambda x, y: (x + y) % 8 < 2,
    lambda x, y: (x + y) % 8 == 0 or (x - y) % 8 == 0,
    lambda x, y: x % 4 == 0,
    lambda x, y: y % 4 == 0,
    lambda x, y: x % 4 == 0 or y % 4 == 0,
    lambda x, y: (x + y) % 8 == 0,
    lambda x, y: (x + y) % 16 < 3,
    lambda x, y: (x + y) % 16 == 0 or (x - y) % 16 == 0,
    lambda x, y: x % 8 == 0,
    lambda x, y: y % 8 == 0,
    lambda x, y: x % 8 == 0 or y % 8 == 0,
]
assert len(patterns) == 24 and len(hatches) == 12
out3 = []
for name, group in (("patterns", patterns), ("hatches", hatches)):
    out3.append(f"{name}:")
    for f in group:
        rows = [sum(0x8000 >> x for x in range(16) if f(x, y)) for y in range(16)]
        out3.append("        .word   " + ",".join(f"0x{r:04X}" for r in rows))

# The mouse pointer: an arrow, filled, with an outline one pixel wide around it.
outline = [(1, 1), (1, 12.4), (3.8, 9.8), (5.8, 14.4), (7.9, 13.5), (5.9, 8.9), (9.7, 8.9)]
def inside(x, y):
    hit = False
    for (x1, y1), (x2, y2) in zip(outline, outline[1:] + outline[:1]):
        if (y1 > y) != (y2 > y) and x < (x2 - x1) * (y - y1) / (y2 - y1) + x1:
            hit = not hit
    return hit
data = [[inside(x + 0.01, y + 0.01) for x in range(16)] for y in range(16)]
mask = [[any(data[j][i] for j in range(max(0, y - 1), min(16, y + 2)) for i in range(max(0, x - 1), min(16, x + 2)))
         for x in range(16)] for y in range(16)]
def words(rows):
    return "        .word   " + ",".join(f"0x{sum(0x8000 >> x for x in range(16) if r[x]):04X}" for r in rows)
pointer = [".globl arrow,pointers", "pointers:", "arrow:  .word   1,1,1,0,1", words(mask), words(data)]
rows, spot = [], None
for line in (root / "tools/mouse.txt").read_text().splitlines():
    if line.startswith("# "):
        continue
    if set(line) - set(".#o"):
        name, *spot = line.split()
        continue
    rows.append(line)
    if len(rows) == 16:
        assert all(len(r) == 16 for r in rows), name
        assert "#" not in rows[0] + rows[15] + "".join(r[0] + r[15] for r in rows), f"{name}: no room for its edge"
        near = lambda x, y: any(rows[j][i] == "#" for j in range(max(0, y - 1), min(16, y + 2))
                                for i in range(max(0, x - 1), min(16, x + 2)))
        pointer += [f"        .word   {spot[0]},{spot[1]},1,0,1        | {name}",
                    words([[r != "." or near(x, y) for x, r in enumerate(row)] for y, row in enumerate(rows)]),
                    words([[r == "#" for r in row] for row in rows])]
        rows = []
# The logo in the menu bar: the badge, then what is white in it
rows = {}
for line in (root / "tools/logo.txt").read_text().splitlines():
    if line.startswith("#"):
        continue
    if line in ("small", "tall"):
        rows[line] = now = []
    else:
        assert len(line) == 16 and not set(line) - set("BW."), line
        now.append(line)
assert len(rows["small"]) == 9 and len(rows["tall"]) == 16, "logo.txt"
for name, r in rows.items():
    pointer += [f".globl logo_{name}", f"logo_{name}:"] + [words([[c in keep for c in line] for line in r]) for keep in ("BW", "W")]
# The pictures in alerts: the shape, then the sign in it
rows = [l for l in (root / "tools/alerts.txt").read_text().splitlines() if len(l) == 32 and not set(l) - set("#W.")]
assert len(rows) == 5 * 32, "alerts.txt"
def longs(lines, keep):
    return "        .long   " + ",".join(f"0x{sum(0x80000000 >> x for x in range(32) if l[x] in keep):08X}" for l in lines)
pointer += [".globl alert_pictures", "alert_pictures:"]
pointer += [longs(rows[i:i + 32], keep) for i in range(0, 160, 32) for keep in ("#W", "W")]
(root / "build/patterns.inc").write_text("\n".join(out3 + pointer) + "\n")
# The sine of every tenth of a degree up to 90, for arcs: 32767 is one
import math
(root / "build/sines.inc").write_text("\n".join(
    "        .word   " + ",".join(str(round(32767 * math.sin(math.radians(k / 10)))) for k in range(i, min(i + 10, 901)))
    for i in range(0, 901, 10)) + "\n")
