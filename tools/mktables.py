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
