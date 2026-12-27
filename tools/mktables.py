#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The NobuOS Authors
"""Generate build/tables.inc: the 8x8 boot font and the pixel-doubling table.

The glyphs in font8x8.txt come from Daniel Hepper's public-domain font8x8.
"""
import pathlib
root = pathlib.Path(__file__).resolve().parent.parent
rows = [l.split("|")[0].split() for l in (root / "tools/font8x8.txt").read_text().splitlines()]
out = ["font:"]
out += ["        .byte   " + ",".join("0x" + b for b in r) for r in rows]
out.append("doubled:")
def dbl(n):
    return sum(3 << (2 * b) for b in range(8) if n >> b & 1)
for i in range(0, 256, 8):
    out.append("        .word   " + ",".join(f"0x{dbl(n):04X}" for n in range(i, i + 8)))
(root / "build").mkdir(exist_ok=True)
(root / "build/tables.inc").write_text("\n".join(out) + "\n")
