#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The NobuOS Authors
"""Make the disks that test/files.c reads:  testdisk.py OUT.st CHILD.PRG GUEST.ACC
or only the resource file on them:  testdisk.py TEST.RSC

OUT.st.2.st is a second one, for changing disks, and OUT.st.3.st one to write to.

Everything a used disk has: files in many pieces, folders over several clusters,
deleted entries, long names, a label, and a damaged program.
"""
import pathlib, sys
import mkrsc
from mkdisk import Disk, entry


def pattern(n, seed):
    """The same bytes as pattern() in test/files.c"""
    return bytes((i * 7 + (i >> 8) * 13 + seed) & 255 for i in range(n))


def resource():
    """A resource file with everything one can hold, for test/trees.c"""
    r = mkrsc.Resource()
    drawn = lambda test, other: ["".join("K" if test(x, y) else other(x, y) for x in range(32)) for y in range(16)]
    r.tree(mkrsc.BOX, 2, 1, 80, 10, 0x00011100)
    r.add(0, mkrsc.FBOXTEXT, 1, 2, 10, 1, r.info("12", "No. ____", "9", 4), mkrsc.EDITABLE, dx=3, dy=-4, dh=1)
    r.add(0, mkrsc.BUTTON, 0, 0, 1, 1, ("s", r.string("A button")), dw=-1)
    r.add(0, mkrsc.ICON, 1, 1, 4, 3, r.icon(drawn(lambda x, y: x == y, lambda x, y: "W" if x > y else "."), "OLD"))
    r.add(0, mkrsc.IMAGE, 6, 1, 4, 2, r.image(drawn(lambda x, y: x + y == 20, lambda x, y: ".")), mkrsc.LASTOB)
    # pixel x, y has the value x + y
    light = [[(x + y) & 15 for x in range(32)] for y in range(16)]
    dark = [[15 - v for v in row] for row in light]
    r.tree(mkrsc.CICON, 0, 0, 4, 2, r.color_icon(light, "TEST", (0, 16, 32, 8), dark), mkrsc.LASTOB)
    r.free = [r.string("A free string"), r.string("The second")]
    r.free_images = [0]
    return r.file()


if sys.argv[1].lower().endswith(".rsc"):    # only that file, for the test suite:  testdisk.py TEST.RSC
    pathlib.Path(sys.argv[1]).write_bytes(resource())
    sys.exit()

d = Disk()
r = d.root
child = pathlib.Path(sys.argv[2]).read_bytes()
assert len(child) <= 3072, "test/programs.c keeps a copy in TEST_BUFFER"
r.append(entry(b"NOBUOS TEST", 0x08))
d.file(r, "SMALL.TXT", b"Hello, disk.\r\n")
r.append(b"\xE5" + entry("GONE.TXT", 0, 5, 100)[1:])
r.append(entry(b"Al\0o\0n\0g\0 \0", 0x0F))
d.file(r, "BIG.BIN", pattern(100000, 1), step=7)
d.file(r, "WHOLE.BIN", pattern(60000, 2))
d.file(r, "EMPTY.DAT", b"")
d.file(r, "EXACT.BIN", pattern(2048, 3))
d.file(r, "SECRET.TXT", b"hidden", 0x02)
d.file(r, "READONLY.TXT", b"protected", 0x01)
inside, c = d.folder(r, "FOLDER", entries=64, step=5)
deep, c2 = d.folder(inside, "DEEP", c)
deeper, c3 = d.folder(deep, "DEEPER", c2)
d.file(deeper, "LAST.TXT", b"found me")
d.file(deeper, "GUEST.ACC", pathlib.Path(sys.argv[3]).read_bytes())
d.file(deeper, "BROKEN.ACC", b"not a program at all, but long enough")
for i in (n * 17 % 40 for n in range(40)):     # not in the order of the alphabet
    d.file(inside, f"NAME{i:02}.DAT", pattern(i * 10, i))
d.file(r, "CHILD.PRG", child, step=3)
d.file(r, "BAD.PRG", child[:600])
# 5000 longwords holding their number; 1001 of them get the program's address added
places = [4 * i for i in range(1, 4000, 4)] + [4 * 4900]
gaps = b""
for a, b in zip(places, places[1:]):
    n = b - a
    gaps += b"\x01" * ((n - 1) // 254) + bytes([n - (n - 1) // 254 * 254])
large = (b"\x60\x1a" + (20000).to_bytes(4, "big") + bytes(4) + (1000).to_bytes(4, "big") + bytes(12) + b"\0\0" +
         b"".join(i.to_bytes(4, "big") for i in range(5000)) + places[0].to_bytes(4, "big") + gaps + b"\0")
d.file(r, "LARGE.PRG", large, step=2)
d.file(r, "NOPRG.PRG", b"This is only text, much longer than a header.")
d.file(inside, "TEST.RSC", resource())
pathlib.Path(sys.argv[1]).write_bytes(d.image())

d = Disk(serial=0x654321)
d.file(d.root, "SMALL.TXT", b"Other one")
d.file(d.root, "NEW.TXT", b"new")
pathlib.Path(sys.argv[1] + ".2.st").write_bytes(d.image())

# Files and gaps all over it, so that new files are scattered too
d = Disk(serial=0x777777)
d.root.append(entry(b"OLD LABEL  ", 0x08))
d.file(d.root, "SCATTER.BIN", pattern(100000, 1), step=3)
d.file(d.root, "LOCKED.TXT", b"protected", 0x01)
d.file(d.root, "CHILD.PRG", child, step=2)
inside, c = d.folder(d.root, "OLD", entries=32)
d.file(inside, "INSIDE.TXT", b"inside")
# What was never used in a folder may hold anything behind the first 0
image = bytearray(d.image())
at = (11 + 7) * 512 - 32 * (112 - len(d.root) - 1)
image[at:18 * 512] = b"\x55" * (18 * 512 - at)
pathlib.Path(sys.argv[1] + ".3.st").write_bytes(image)
