#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The NobuOS Authors
"""Generate build/tables.inc: the boot fonts and the pixel-doubling table.

Colour screens use font8x8.txt, mono screens font8x16.txt, as on the ST.
See NOTICE for where the glyphs come from.
"""
import pathlib
root = pathlib.Path(__file__).resolve().parent.parent
out = []
for name, height in (("font8x8", 8), ("font8x16", 16)):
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
(root / "build").mkdir(exist_ok=True)
(root / "build/tables.inc").write_text("\n".join(out) + "\n")
