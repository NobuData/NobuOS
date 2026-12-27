#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The NobuOS Authors
"""Link objects into a TOS program:  mkprg.py CROSS OUT.PRG OBJECTS...

A TOS program carries a list of the longwords to relocate.  Linking twice, at
two addresses, shows where they are: every longword that differs.  The program
flags ask for a fast load: only the bss needs clearing.
"""
import pathlib, subprocess, sys, tempfile
cross, out, *objs = sys.argv[1:]
A, B = 0x10000, 0x7A0000

def link(base, d):
    elf = f"{d}/{base}.elf"
    subprocess.run([cross + "ld", "--no-warn-rwx-segments", "-z", "noexecstack", "-N", "-e", "_start",
                    f"-Ttext={base:#x}", "-o", elf, *objs], check=True)
    subprocess.run([cross + "objcopy", "-O", "binary", "-R", ".bss", "-R", ".comment",
                    "-R", ".note*", "-R", ".eh_frame", elf, elf + ".bin"], check=True)
    nm = subprocess.run([cross + "nm", elf], check=True, capture_output=True, text=True).stdout
    symbols = {l.split()[-1]: int(l.split()[0], 16) for l in nm.splitlines() if len(l.split()) == 3}
    end = symbols["_end"]
    assert symbols["_start"] == base, "_start must come first: programs are entered there"
    return pathlib.Path(elf + ".bin").read_bytes(), end - base

with tempfile.TemporaryDirectory() as d:
    a, total = link(A, d)
    b, _ = link(B, d)
assert len(a) == len(b)
if len(a) & 1:
    a, b = a + b"\0", b + b"\0"
image, fixups, i = bytearray(a), [], 0
while i < len(a) - 3:
    if a[i:i + 4] != b[i:i + 4]:
        x, y = (int.from_bytes(v[i:i + 4], "big") for v in (a, b))
        if y - x == B - A:
            image[i:i + 4] = (x - A).to_bytes(4, "big")
            fixups.append(i)
            i += 4
            continue
        # the difference may start inside a longword whose top byte is equal
    i += 2
rest = bytearray(a)
for f in fixups:
    rest[f:f + 4] = b[f:f + 4]
bad = [hex(i) for i in range(len(b)) if rest[i] != b[i]]
assert not bad, f"relocations that are not longwords, at {bad[:4]}"
rel = bytearray()
if fixups:
    rel += fixups[0].to_bytes(4, "big")
    at = fixups[0]
    for f in fixups[1:]:
        while f - at > 254:
            rel.append(1)
            at += 254
        rel.append(f - at)
        at = f
    rel.append(0)
else:
    rel += bytes(4)
head = b"\x60\x1a" + b"".join(n.to_bytes(4, "big") for n in (len(image), 0, max(0, total - len(image)), 0, 0, 1)) + b"\0\0"
pathlib.Path(out).write_bytes(head + image + rel)
print(f"{out}: {len(image)} bytes, {len(fixups)} relocations")
