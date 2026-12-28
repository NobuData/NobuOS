#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The NobuOS Authors
"""Make a 720 KB floppy image:  mkdisk.py OUT.st [FILE | FOLDER/=FILE ...]

FILE goes into the root folder, FOLDER/=FILE into a folder of it, as in
"AUTO/=driver.prg".  Names are cut to 8.3 characters.
"""
import pathlib, sys

SECTOR, SPT, SIDES, TRACKS = 512, 9, 2, 80
FAT_SECTORS, ROOT_ENTRIES, CLUSTER = 5, 112, 2
SECTORS = SPT * SIDES * TRACKS
ROOT = 1 + 2 * FAT_SECTORS
DATA = ROOT + ROOT_ENTRIES * 32 // SECTOR
CLUSTERS = (SECTORS - DATA) // CLUSTER
SIZE = CLUSTER * SECTOR
TIME, DATE = 12 << 11 | 34 << 5 | 56 >> 1, (2026 - 1980) << 9 | 12 << 5 | 27


def short(name):
    """A file name as the 11 bytes of a folder entry"""
    if name in (".", ".."):
        return name.encode().ljust(11)
    base, _, ext = name.upper().partition(".")
    return base[:8].ljust(8).encode() + ext[:3].ljust(3).encode()


def entry(name, attributes=0, cluster=0, length=0):
    return ((name if isinstance(name, bytes) else short(name)) + bytes([attributes]) + bytes(10) +
            TIME.to_bytes(2, "little") + DATE.to_bytes(2, "little") +
            cluster.to_bytes(2, "little") + length.to_bytes(4, "little"))


class Disk:
    """A FAT12 disk.  `step` is the distance from one cluster of a file to the next:
    1 keeps files in one piece, more scatters them."""

    def __init__(self, serial=0x123456):
        self.fat = [0xFF9, 0xFFF] + [0] * CLUSTERS
        self.data = {}
        self.root = []
        self.serial = serial

    def store(self, content, step=1):
        """Store bytes, return the first cluster"""
        count, at, chain = -(-len(content) // SIZE), 2, []
        while len(chain) < count:
            while self.fat[at] or at in chain:
                at = at + 1 if at + 1 < len(self.fat) else 2
            chain.append(at)
            at = at + step if at + step < len(self.fat) else 2
        for i, c in enumerate(chain):
            self.fat[c] = chain[i + 1] if i + 1 < count else 0xFFF
            self.data[c] = content[i * SIZE:(i + 1) * SIZE].ljust(SIZE, b"\0")
        return chain[0] if chain else 0

    def file(self, folder, name, content, attributes=0x20, step=1):
        folder.append(entry(name, attributes, self.store(content, step), len(content)))

    def folder(self, parent, name, parent_cluster=0, entries=64, step=1):
        """Add a folder with room for `entries`; returns (its entries, its cluster)"""
        cluster = self.store(b"\0" * (entries * 32), step)
        parent.append(entry(name, 0x10, cluster))
        inside = [entry(".", 0x10, cluster), entry("..", 0x10, parent_cluster)]
        self.open = getattr(self, "open", []) + [(cluster, inside)]
        return inside, cluster

    def image(self):
        for cluster, inside in getattr(self, "open", []):
            content, at = b"".join(inside), cluster
            for i in range(0, len(content), SIZE):
                assert at < 0xFF8, "folder is full"
                self.data[at] = content[i:i + SIZE].ljust(SIZE, b"\0")
                at = self.fat[at]
        w = lambda v, n=2: v.to_bytes(n, "little")
        boot = (b"\x60\x38" + b"NobuOS" + w(self.serial, 3) + w(SECTOR) + bytes([CLUSTER]) + w(1) + b"\x02" +
                w(ROOT_ENTRIES) + w(SECTORS) + b"\xF9" + w(FAT_SECTORS) + w(SPT) + w(SIDES) + w(0)).ljust(SECTOR, b"\0")
        fat = bytearray()
        for a, b in zip(self.fat[::2], self.fat[1::2] + [0]):
            fat += bytes([a & 255, a >> 8 | (b & 15) << 4, b >> 4])
        fat = bytes(fat).ljust(FAT_SECTORS * SECTOR, b"\0")
        assert len(self.root) <= ROOT_ENTRIES
        out = bytearray(boot + fat + fat + b"".join(self.root).ljust((DATA - ROOT) * SECTOR, b"\0"))
        out += bytes(SECTORS * SECTOR - len(out))
        for c, d in self.data.items():
            at = (DATA + (c - 2) * CLUSTER) * SECTOR
            out[at:at + SIZE] = d
        return bytes(out)


if __name__ == "__main__":
    disk, folders = Disk(), {}
    for a in sys.argv[2:]:
        where, _, path = a.rpartition("=")
        path, where = pathlib.Path(path), where.strip("/")
        if where and where not in folders:
            folders[where] = disk.folder(disk.root, where)[0]
        disk.file(folders[where] if where else disk.root, path.name, path.read_bytes())
    pathlib.Path(sys.argv[1]).write_bytes(disk.image())
