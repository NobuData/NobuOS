#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The NobuOS Authors
"""Look for damage on a floppy or hard disk image:  checkdisk.py DISK

Lists its files and everything that is wrong: FATs that differ, clusters that are
shared, lost or out of range, lengths that do not fit, folders that do not lead back.
Shares no code with the ROM or with mkdisk.py, so that a mistake there shows here.
"""
import hashlib, mmap, struct, sys


def partitions(image):
    """The first byte of every partition of a hard disk; [] for a floppy"""
    out, at, first = [], 0, 0
    if len(image) < 4 << 20:
        return out
    while True:
        after = None
        atari = [struct.unpack_from(">B3sII", image, at * 512 + 0x1C6 + i * 12) for i in range(4)]
        if any(flag & 1 and kind in (b"GEM", b"BGM", b"XGM") for flag, kind, _, _ in atari):
            for flag, kind, start, _ in atari:
                if flag & 1 and kind == b"XGM":
                    after = first + start
                elif flag & 1 and kind in (b"GEM", b"BGM"):
                    out.append((at + start) * 512)
        else:
            for i in range(4):
                kind, start = struct.unpack_from("<B3xI", image, at * 512 + 0x1BE + i * 16 + 4)
                if kind in (5, 15):
                    after = first + start
                elif kind in (4, 6, 14):
                    out.append((at + start) * 512)
        if after is None:
            return out
        at, first = after, first or after


def check(image, base=0):
    """Return (files, folders, problems) of the floppy, or of the partition that begins
    at byte `base`: {path: bytes}, [paths], [text]."""
    wide = base > 0
    size, per, reserved, fats, entries, sectors, _, length = struct.unpack_from("<HBHBHHBH", image, base + 11)
    sectors = sectors or struct.unpack_from("<I", image, base + 32)[0]
    bad, files, folders, owner = [], {}, [], {}
    copies = [image[base + (reserved + i * length) * size:base + (reserved + (i + 1) * length) * size] for i in range(fats)]
    if len(set(copies)) != 1:
        bad.append("the copies of the FAT differ")
    fat, root = copies[0], reserved + fats * length
    data = root + entries * 32 // size
    last = min((sectors - data) // per + 1, length * size * 8 // (16 if wide else 12) - 1)
    ends = 0xFFF8 if wide else 0xFF8

    def value(c):
        if wide:
            return int.from_bytes(fat[c * 2:c * 2 + 2], "little")
        pair = int.from_bytes(fat[c * 3 // 2:c * 3 // 2 + 2], "little")
        return pair >> 4 if c & 1 else pair & 0xFFF

    def chain(c, path):
        """The clusters of a file, each claimed for it"""
        out = []
        while c < ends:
            if not 2 <= c <= last:
                bad.append(f"{path}: cluster {c} does not exist")
                break
            if c in owner:
                bad.append(f"{path}: cluster {c} also belongs to {owner[c]}")
                break
            owner[c] = path
            out.append(c)
            c = value(c)
        return out

    def content(clusters):
        if len(clusters) * per * size > 16 << 20:       # too much to keep: only its sum
            sum = hashlib.sha1()
            for c in clusters:
                sum.update(image[base + (data + (c - 2) * per) * size:base + (data + (c - 1) * per) * size])
            return sum.digest()
        return b"".join(image[base + (data + (c - 2) * per) * size:base + (data + (c - 1) * per) * size] for c in clusters)

    def folder(raw, path, own, parent):
        names, ended = set(), False
        for at in range(0, len(raw), 32):
            e = raw[at:at + 32]
            if e[0] == 0:
                ended = True
            if ended or e[0] == 0xE5 or e[11] == 0x0F:
                continue                    # behind the end anything may lie
            name = e[:8].decode("latin1").rstrip() + ("." + e[8:11].decode("latin1").rstrip()).rstrip(".")
            first, n = struct.unpack_from("<HI", e, 26)
            full = f"{path}/{name}"
            if e[0] == 0x2E:
                want = own if e[1] == 0x20 else parent
                if first != want or not e[11] & 0x10 or at != (0 if e[1] == 0x20 else 32):
                    bad.append(f"{path}: wrong entry {name!r}")
                continue
            if path and at < 64:
                bad.append(f"{path}: does not begin with . and ..")
            if name in names:
                bad.append(f"{full}: there twice")
            names.add(name)
            month, day, hour, minute, second = (struct.unpack_from("<H", e, 24)[0] >> 5 & 15, e[24] & 31, e[23] >> 3,
                                                struct.unpack_from("<H", e, 22)[0] >> 5 & 63, e[22] & 31)
            if not (1 <= month <= 12 and 1 <= day and hour < 24 and minute < 60 and second < 30):
                bad.append(f"{full}: impossible date or time")
            if e[11] & 8:
                if first or n:
                    bad.append(f"{full}: a label with contents")
                continue
            clusters = chain(first, full) if first else []
            if e[11] & 0x10:
                folders.append(full)
                if n:
                    bad.append(f"{full}: a folder with a length")
                folder(content(clusters), full, first, own)
            else:
                if len(clusters) != -(-n // (per * size)):
                    bad.append(f"{full}: {n} bytes in {len(clusters)} clusters")
                files[full] = content(clusters)[:n]

    folder(image[base + root * size:base + data * size], "", 0, 0)
    lost = [c for c in range(2, last + 1) if value(c) and value(c) != ends - 1 and c not in owner]
    if lost:
        bad.append(f"{len(lost)} clusters are lost: {lost[:8]}")
    return files, folders, bad


if __name__ == "__main__":
    damaged = False
    with open(sys.argv[1], "rb") as file, mmap.mmap(file.fileno(), 0, access=mmap.ACCESS_READ) as raw:
        for base in partitions(raw) or [0]:
            if base:
                print(f"partition at sector {base // 512}")
            files, folders, bad = check(raw, base)
            for f in folders:
                print(f"{'folder':>8}  {f}")
            for f, d in sorted(files.items()):
                print(f"{len(d):8}  {f}")
            print("\n".join(bad) or "no damage")
            damaged |= bool(bad)
    sys.exit(damaged)
