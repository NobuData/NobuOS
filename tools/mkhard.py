#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The NobuOS Authors
"""Make two hard disk images for the tests:  mkhard.py OUT0.img OUT1.img

The first has an Atari partition table: a GEM partition, and an extended one with a
BGM partition (sectors of 1024 bytes) and two small GEM ones, of which the last has a
FAT that is too short.  The second has a PC's: a FAT16 partition of 400 MB whose first
36838 clusters are in use, and a logical one that lies beyond 1 GB.  The files are
sparse.
"""
import struct, sys
from mkdisk import entry
MB = 2048                                   # sectors


def pattern(n, seed):
    """The same bytes as pattern() in test/files.c"""
    return bytes((i * 7 + (i >> 8) * 13 + seed) & 255 for i in range(n))


def partition(f, start, sectors, size=512, per=2, huge=0, short=0):
    """Format a partition: `size` bytes in a sector, `per` sectors in a cluster, and a
    file of `huge` clusters at its beginning."""
    total, root = sectors * 512 // size, 512 * 32 // size
    fat_size = ((total // per + 2) * 2 + size - 1) // size - short
    data = 1 + 2 * fat_size + root
    last = min((total - data) // per + 1, fat_size * size // 2 - 1)
    boot = bytearray(512)
    struct.pack_into("<HBHBHHBHHHII", boot, 11, size, per, 1, 2, 512, total if total < 65536 else 0, 0xF8,
                     fat_size, 32, 64, 0, total if total > 65535 else 0)
    fat = [0] * (fat_size * size // 2)
    fat[0], fat[1] = 0xFFF8, 0xFFFF
    entries, contents = [entry(f"DISK{start}", 8)], {}

    def store(name, clusters, length, content=None):
        for a, b in zip(clusters, clusters[1:] + [0xFFFF]):
            fat[a] = b
        entries.append(entry(name, 0x20, clusters[0], length))
        for i, c in enumerate(clusters if content else []):
            contents[c] = content[i * size * per:(i + 1) * size * per]

    count = -(-5000 // (size * per))
    store("FAR.BIN", list(range(last, last - count, -1)), 5000, pattern(5000, 9))   # backwards, too
    if huge:
        store("HUGE.BIN", list(range(2, 2 + huge)), huge * size * per)
    base = start * 512
    f.seek(base)
    f.write(boot)
    for i in 0, 1:
        f.seek(base + (1 + i * fat_size) * size)
        f.write(struct.pack(f"<{len(fat)}H", *fat))
    f.write(b"".join(entries))
    for c, d in contents.items():
        f.seek(base + (data + (c - 2) * per) * size)
        f.write(d)


def table(f, at, atari=(), pc=()):
    f.seek(at * 512 + 0x1BE)
    if pc:
        f.write(b"".join(struct.pack("<B3sB3sII", 0, b"", kind, b"", a, n) for kind, a, n in pc).ljust(64, b"\0") + b"\x55\xAA")
    else:
        f.seek(at * 512 + 0x1C6)
        f.write(b"".join(struct.pack(">B3sII", 1, kind, a, n) for kind, a, n in atari).ljust(48, b"\0"))


with open(sys.argv[1], "wb") as f:
    table(f, 0, [(b"GEM", 2, 16 * MB), (b"XGM", 16 * MB + 2, 51 * MB)])
    x = 16 * MB + 2
    table(f, x, [(b"BGM", 1, 40 * MB), (b"XGM", 40 * MB + 1, 5 * MB + 1)])
    table(f, x + 40 * MB + 1, [(b"GEM", 1, 5 * MB), (b"XGM", 45 * MB + 2, 5 * MB + 1)])
    table(f, x + 45 * MB + 2, [(b"GEM", 1, 5 * MB)])
    partition(f, 2, 16 * MB)
    partition(f, x + 1, 40 * MB, size=1024)
    partition(f, x + 40 * MB + 2, 5 * MB)
    partition(f, x + 45 * MB + 3, 5 * MB, short=2)
    f.truncate(68 * MB * 512)
with open(sys.argv[2], "wb") as f:
    x = 1040 * MB
    table(f, 0, pc=[(6, 63, 400 * MB), (15, x, 21 * MB)])
    table(f, x, pc=[(4, 63, 20 * MB)])
    partition(f, 63, 400 * MB, per=16, huge=36838)   # sectors 65536 cache pieces behind the FAT come next
    partition(f, x + 63, 20 * MB)
    f.truncate(1062 * MB * 512)
