#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The NobuOS Authors
"""Make a resource file:  mkrsc.py OUT.rsc

Resource collects trees and writes the file; at the end of this file is what
programs/show.c loads.  Positions and sizes are in letters; add(..., dx=3)
moves something by single pixels.
"""
import pathlib, struct, sys
ROOT = pathlib.Path(__file__).resolve().parent
(BOX, TEXT, BOXTEXT, IMAGE, USERDEF, IBOX, BUTTON, BOXCHAR, STRING, FTEXT, FBOXTEXT, ICON, TITLE, CICON) = range(20, 34)
SELECTABLE, DEFAULT, EXIT, EDITABLE, RBUTTON, LASTOB, TOUCHEXIT, HIDETREE = (1 << i for i in range(8))
SELECTED, CROSSED, CHECKED, DISABLED, OUTLINED, SHADOWED = (1 << i for i in range(6))
# the value on the screen for each letter of tools/icons.txt; see set_palette in system.c
# and with only four colors: white, blue, light gray, black
MEDIUM = {".": 0, "W": 0, "K": 3, "Y": 2, "B": 1, "S": 2, "L": 2, "M": 1}
VALUE = {".": 0, "W": 0, "K": 15, "Y": 3, "B": 4, "S": 12, "L": 7, "M": 8}


def colors(border=1, text=1, opaque=0, pattern=0, inside=0):
    return border << 12 | text << 8 | opaque << 7 | pattern << 4 | inside


def pictures():
    """tools/icons.txt as {name: [rows]}"""
    out, name = {}, None
    for line in (ROOT / "icons.txt").read_text().splitlines():
        if line.startswith("#"):
            continue
        if len(line) == 32:
            out[name].append(line)
        else:
            name = line
            out[name] = []
    return out


def plane(rows, on):
    """One plane of a picture: the pixels for which on() is true"""
    return b"".join(sum(0x8000 >> x for x in range(16) if on(r[i + x])).to_bytes(2, "big")
                    for r in rows for i in range(0, len(r), 16))


class Resource:
    def __init__(self):
        self.trees, self.objects, self.texts, self.icons = [], [], [], []
        self.old, self.images, self.free_images = [], [], []
        self.text, self.free, self.bits = bytearray(), [], bytearray()

    def string(self, s, room=0):
        """Store a string, return its place among the strings"""
        at = len(self.text)
        self.text += s.encode("latin1").ljust(room, b"\0") + b"\0"
        return at

    def tree(self, *args, **more):
        """Begin a tree with its root"""
        self.trees.append(len(self.objects))
        self.first = len(self.objects)
        return self.add(None, *args, **more)

    def add(self, parent, kind, x, y, w, h, spec=0, flags=0, state=0, dx=0, dy=0, dw=0, dh=0):
        """Add an object; spec is a number, or ("s", text), ("t", text number), ("i", icon number)"""
        n = len(self.objects) - self.first
        pack = lambda a, b: a & 255 | (b & 255) << 8
        self.objects.append([-1, -1, -1, kind, flags, state, spec, pack(x, dx), pack(y, dy), pack(w, dw), pack(h, dh)])
        if parent is not None:
            p = self.objects[self.first + parent]
            if p[1] < 0:
                p[1] = n
            else:
                self.objects[self.first + p[2]][0] = n
            p[2] = n
            self.objects[-1][0] = parent
        return n

    def info(self, text, form="", valid="", length=0, font=3, justify=0, color=colors(), thick=0):
        """A text with its attributes, for spec ("t", ...)"""
        self.texts.append((self.string(text, length), self.string(form), self.string(valid), font, justify, color, thick,
                           max(length, len(text)) + 1, len(form) + 1))
        return "t", len(self.texts) - 1

    def color_icon(self, rows, label="", box=(0, 0, 0, 0), dark=None, at=(0, 0), medium=False):
        """An icon in 16 colors and in black and white, and in 4 colors if `medium`.
        rows: letters of icons.txt"""
        self.icons.append((rows, label, box, dark, at, medium))
        return "i", len(self.icons) - 1

    def picture(self, data):
        """Store bits of a picture, return their place"""
        at = len(self.bits)
        self.bits += data
        return at

    def icon(self, rows, label="", box=(0, 0, 0, 0), letter=0, letter_at=(0, 0), at=(0, 0)):
        """An icon in black and white"""
        self.old.append((self.picture(plane(rows, lambda c: c != ".")), self.picture(plane(rows, lambda c: c == "K")),
                         self.string(label), 0x1000 | letter, *letter_at, *at, len(rows[0]), len(rows), *box))
        return "o", len(self.old) - 1

    def image(self, rows, color=1):
        """A picture in one color"""
        self.images.append((self.picture(plane(rows, lambda c: c == "K")), len(rows[0]) // 8, len(rows), 0, 0, color))
        return "b", len(self.images) - 1

    def menu(self, titles):
        """A menu tree, laid out as resource editors do it.  titles: [(title, [entry])]; an
        entry is a text, None for a line, or (text, state).  Returns {title or entry: object}."""
        number = {}
        self.tree(IBOX, 0, 0, 80, 25)
        bar = self.add(0, BOX, 0, 0, 80, 1, 0x00001100, dh=2)
        active = self.add(bar, IBOX, 2, 0, sum(len(t) + 2 for t, _ in titles), 1, dh=3)
        screen = self.add(0, IBOX, 0, 1, 80, 19, dy=3)
        x = 0
        for title, entries in titles:
            number[title] = self.add(active, TITLE, x, 0, len(title) + 2, 1, ("s", self.string(f" {title} ")), dh=3)
            wide = max(len(e if isinstance(e, str) else e[0]) for e in entries if e) + 3
            box = self.add(screen, BOX, x + 2, 0, wide, len(entries), 0x00FF1100)
            for y, e in enumerate(entries):
                text, state = e if isinstance(e, tuple) else (e, 0) if e else ("-" * wide, DISABLED)
                n = self.add(box, STRING, 0, y, wide, 1, ("s", self.string(text if not e else "  " + text, wide)), 0, state)
                if e:
                    number[text] = n
            x += len(title) + 2
        self.objects[-1][4] |= LASTOB
        return number

    def file(self):
        head = 36
        objects = head
        texts = objects + 24 * len(self.objects)
        icons = texts + 28 * len(self.texts)
        images = icons + 34 * len(self.old)
        bits = images + 14 * len(self.images)
        strings = bits + len(self.bits)
        size = strings + len(self.text)
        size += size & 1
        trees = size
        table = trees + 4 * len(self.trees)
        image_table = table + 4 * len(self.free)
        size = image_table + 4 * len(self.free_images)
        out = bytearray()
        for o in self.objects:
            spec = o[6]
            if isinstance(spec, tuple):
                start, each = {"s": (strings, 1), "t": (texts, 28), "i": (0, 1), "o": (icons, 34), "b": (images, 14)}[spec[0]]
                spec = start + spec[1] * each
            out += struct.pack(">hhhHHHIHHHH", *o[:6], spec, *o[7:])
        for t in self.texts:
            out += struct.pack(">IIIhhhHhhhh", *(strings + s for s in t[:3]), t[3], 0, t[4], t[5], 0, t[6], t[7], t[8])
        for i in self.old:
            out += struct.pack(">IIIH10h", bits + i[0], bits + i[1], strings + i[2], *i[3:])
        for i in self.images:
            out += struct.pack(">I5h", bits + i[0], *i[1:])
        out += self.bits + self.text
        out += bytes(trees - head - len(out))
        out += b"".join(struct.pack(">I", objects + 24 * t) for t in self.trees)
        out += b"".join(struct.pack(">I", strings + s) for s in self.free)
        out += b"".join(struct.pack(">I", images + 14 * i) for i in self.free_images)
        assert head + len(out) == size
        header = struct.pack(">18H", 4 if self.icons else 0, objects, texts, icons, images, table, strings, bits, image_table,
                             trees, len(self.objects), len(self.trees), len(self.texts), len(self.old), len(self.images),
                             len(self.free), len(self.free_images), size)
        body = header + bytes(out)
        if not self.icons:
            return body
        more = b""
        for rows, label, box, dark, at, medium in self.icons:
            w, h = len(rows[0]), len(rows)
            mask = plane(rows, lambda c: c != ".")
            more += struct.pack(">IIIHhhhhhhhhhh", 0, 0, 0, 0x1000, 0, 0, *at, w, h, *box) + struct.pack(">I", 2 if medium else 1)
            more += plane(rows, lambda c: c == "K") + mask + label.encode().ljust(12, b"\0")
            for planes, table in ((4, VALUE), (2, MEDIUM))[:2 if medium else 1]:
                value = lambda c: c if isinstance(c, int) else table[c]
                deep = lambda r: b"".join(plane(r, lambda c, p=p: value(c) >> p & 1) for p in range(planes))
                more += struct.pack(">hIIIII", planes, 0, 0, 1 if dark else 0, 0, 0) + deep(rows) + mask
                if dark:
                    more += deep(dark) + plane(dark, lambda c: c != ".")
        list_at = size + 12
        total = list_at + 4 * (len(self.icons) + 1) + len(more)
        return body + struct.pack(">III", total, list_at, 0) + bytes(4 * len(self.icons)) + b"\xff" * 4 + more


def show():
    """What programs/show.c shows: a panel and the dock"""
    r, p = Resource(), pictures()
    r.tree(BOX, 2, 1, 36, 16, 0x00011100, 0, OUTLINED)
    r.add(0, BOXTEXT, 0, 0, 36, 1, r.info("Objects", color=colors(4, 0, 0, 7, 4), justify=2), dh=3)
    r.add(0, STRING, 2, 3, 6, 1, ("s", r.string("Size:")))
    group = r.add(0, IBOX, 9, 3, 25, 1, 0)
    for i, s in enumerate(("Small", "Medium", "Large")):
        r.add(group, BUTTON, i * 8, 0, 7, 1, ("s", r.string(s)), SELECTABLE | RBUTTON, SELECTED if i == 1 else 0)
    r.add(0, FTEXT, 2, 5, 24, 1, r.info("", "Name: __________________", "X", 18, color=colors(1, 1, 1)), EDITABLE)
    r.add(0, BUTTON, 2, 7, 10, 1, ("s", r.string("Sound")), SELECTABLE, SELECTED)
    r.add(0, BUTTON, 14, 7, 10, 1, ("s", r.string("Color")), SELECTABLE)
    r.add(0, BUTTON, 26, 7, 8, 1, ("s", r.string("Turbo")), SELECTABLE, DISABLED)
    for i in range(8):
        r.add(0, BOX, 2 + i * 4, 9, 4, 1, 0x00011000 | i << 4 | 4, dh=4)
    r.add(0, TEXT, 2, 11, 32, 1, r.info("Small letters go under icons", font=5))
    r.add(0, BUTTON, 14, 13, 9, 1, ("s", r.string("Cancel")), SELECTABLE | EXIT, dh=4)
    r.add(0, BUTTON, 25, 13, 9, 1, ("s", r.string("OK")), SELECTABLE | EXIT | DEFAULT, dh=4)
    r.objects[-1][4] |= LASTOB

    r.tree(BOX, 14, 21, 11, 3, 0x00011100)
    blue = lambda rows: ["".join({"Y": "B", "L": "S"}.get(c, c) for c in row) for row in rows]
    r.add(0, CICON, 1, 0, 4, 3, r.color_icon(p["folder"], dark=blue(p["folder"])), SELECTABLE, dy=2)
    r.add(0, BOX, 5, 0, 0, 0, 0x00001078, dx=4, dw=1, dy=4, dh=16)
    r.add(0, CICON, 6, 0, 4, 3, r.color_icon(p["trash"], dark=blue(p["trash"])), SELECTABLE | LASTOB, dy=2)
    return r


def menus():
    """What programs/menus.c loads; it knows the numbers of the objects"""
    r = Resource()
    number = r.menu([("Desk", ["About this program..."]),
                     ("File", ["Open...   ^O", "New folder...", None, ("Empty trash", DISABLED), None, "Quit      ^Q"]),
                     ("View", [("Light", CHECKED), "Medium", "Dark"]),
                     ("Options", ["Allow emptying", "Busy bee", "Menus on hover"])])
    r.tree(BOX, 4, 8, 32, 7, 0x00011100, 0, SHADOWED)
    r.add(0, TEXT, 1, 1, 30, 1, r.info("Choose something from the menu", justify=2))
    r.add(0, TEXT, 1, 4, 30, 1, r.info("", length=30, justify=2), LASTOB)
    return r, number


def dialogs():
    """What programs/dialogs.c loads; it knows the numbers of the objects"""
    r = Resource()
    number = r.menu([("Desk", ["About this program..."]),
                     ("File", ["Open...", "Settings...", None, "Quit"]),
                     ("Alerts", ["Attention", "Question", "Stop", "Information", "Disk"])])
    r.tree(BOX, 0, 0, 34, 14, 0x00011100, 0, OUTLINED)
    r.add(0, BOXTEXT, 0, 0, 34, 1, r.info("Settings", color=colors(4, 0, 0, 7, 4), justify=2), dh=3)
    r.add(0, STRING, 2, 2, 6, 1, ("s", r.string("Speed:")), dy=4)
    group = r.add(0, IBOX, 9, 2, 23, 1, 0, dy=2, dh=4)
    for i, s in enumerate(("Slow", "Normal", "Fast")):
        r.add(group, BUTTON, i * 8, 0, 7, 1, ("s", r.string(s)), SELECTABLE | RBUTTON, SELECTED if i == 1 else 0, dh=4)
    r.add(0, FTEXT, 2, 5, 28, 1, r.info("", "Name:  ____________________", "X", 20, color=colors(1, 1, 1)), EDITABLE)
    r.add(0, FTEXT, 2, 7, 28, 1, r.info("", "Date:  __/__/____", "9", 8, color=colors(1, 1, 1)), EDITABLE)
    r.add(0, BUTTON, 2, 9, 12, 1, ("s", r.string("Clicks")), SELECTABLE, SELECTED, dh=4)
    r.add(0, BUTTON, 16, 9, 12, 1, ("s", r.string("Music")), SELECTABLE, dh=4)
    r.add(0, BUTTON, 12, 11, 9, 1, ("s", r.string("Cancel")), SELECTABLE | EXIT, dh=4, dy=5)
    r.add(0, BUTTON, 23, 11, 9, 1, ("s", r.string("OK")), SELECTABLE | EXIT | DEFAULT | LASTOB, dh=4, dy=5)
    return r, number


def panes():
    """What programs/panes.c loads"""
    r = Resource()
    return r, r.menu([("Desk", ["About windows..."]),
                      ("Window", ["New text", "New drawing", "Close", None, "Quit"])])


def desktop():
    """What programs/desktop.c has inside"""
    r, p = Resource(), pictures()
    number = r.menu([("Desk", ["About NobuOS..."]),
                     ("File", ["Open           ^O", "Close          ^W", "Folder up", "Select all     ^A", None, "Drives         ^D", None,
                               "New folder     ^N", "Rename         F2", "Get info...    ^I", "Format...", None,
                               ("Move to trash Del", DISABLED), ("Empty trash", DISABLED)]),
                     ("View", [("By name", CHECKED), "By kind", "By size", "By date"]),
                     ("Options", ["Menus on hover"])])
    blue = lambda rows: ["".join({"Y": "B", "L": "S", "W": "S"}.get(c, c) for c in row) for row in rows]
    r.tree(IBOX, 0, 0, 40, 10)
    for name in "folder", "trash", "floppy", "harddisk", "program", "document", "full trash":
        r.add(0, CICON, 0, 0, 4, 3, r.color_icon(p[name], dark=blue(p[name]), medium=True), SELECTABLE)
    r.objects[-1][4] |= LASTOB
    r.tree(BOX, 0, 0, 36, 9, 0x00011100, 0, OUTLINED)
    r.add(0, BOXTEXT, 0, 0, 36, 1, r.info("", length=20, color=colors(1, 0, 0, 7, 1), justify=2), dh=3)
    r.add(0, STRING, 2, 2, 11, 1, ("s", r.string("Parameters:")), dy=2)
    r.add(0, FTEXT, 2, 4, 32, 1, r.info("", "________________________________", "X", 32, color=colors(1, 1, 1)), EDITABLE)
    r.add(0, BUTTON, 12, 6, 9, 1, ("s", r.string("Cancel")), SELECTABLE | EXIT, dh=4, dy=5)
    r.add(0, BUTTON, 23, 6, 9, 1, ("s", r.string("OK")), SELECTABLE | EXIT | DEFAULT | LASTOB, dh=4, dy=5)
    # Copying: title, name, how many, percent, frame of the bar, the bar, Cancel
    r.tree(BOX, 0, 0, 32, 8, 0x00011100, 0, OUTLINED)
    r.add(0, BOXTEXT, 0, 0, 32, 1, r.info("", length=20, color=colors(1, 0, 0, 7, 1), justify=2), dh=3)
    r.add(0, STRING, 2, 2, 12, 1, ("s", r.string("", 20)), dy=-1)
    r.add(0, STRING, 16, 2, 14, 1, ("s", r.string("", 20)), dy=-1)
    r.add(0, STRING, 26, 3, 4, 1, ("s", r.string("", 8)), dy=2)
    r.add(0, BOX, 2, 3, 23, 1, 0x00011100, dy=1, dh=2)
    r.add(0, BOX, 2, 3, 23, 1, 0x00001170, dy=1, dh=2)
    r.add(0, BUTTON, 11, 5, 10, 1, ("s", r.string("Cancel")), SELECTABLE | EXIT | LASTOB, dh=4, dy=5)
    # A question about one of several: title, three lines, a box to check with its label, three answers
    r.tree(BOX, 0, 0, 34, 9, 0x00011100, 0, OUTLINED)
    r.add(0, BOXTEXT, 0, 0, 34, 1, r.info("", length=20, color=colors(1, 0, 0, 7, 1), justify=2), dh=3)
    for y in 2, 3, 4:
        r.add(0, STRING, 2, y, 30, 1, ("s", r.string("")), dy=y + (y < 4) - 5)
    r.add(0, BOX, 2, 5, 2, 1, 0x00011100, TOUCHEXIT, dy=2, dh=2)
    r.add(0, STRING, 4, 5, 13, 1, ("s", r.string(" Apply to All")), TOUCHEXIT, dy=2, dh=2)
    for i in range(3):
        r.add(0, BUTTON, 2 + i * 10, 7, 9, 1, ("s", r.string("Cancel")), SELECTABLE | EXIT | (LASTOB if i == 2 else 0), dx=i * 4, dh=4)
    # Formatting: title, a line, two formats, Cancel and Format
    r.tree(BOX, 0, 0, 34, 9, 0x00011100, 0, OUTLINED)
    r.add(0, BOXTEXT, 0, 0, 34, 1, r.info("", length=20, color=colors(1, 0, 0, 7, 1), justify=2), dh=3)
    r.add(0, STRING, 2, 2, 30, 1, ("s", r.string("Everything on the disk is lost.")), dy=-1)
    for i, s in enumerate(("720 KB, 2 sides", "360 KB, 1 side")):
        r.add(0, BUTTON, 2 + i * 15, 4, 15, 1, ("s", r.string(s)), SELECTABLE | RBUTTON, SELECTED if not i else 0, dh=4)
    r.add(0, BUTTON, 12, 7, 9, 1, ("s", r.string("Cancel")), SELECTABLE | EXIT | DEFAULT, dh=4)
    r.add(0, BUTTON, 23, 7, 9, 1, ("s", r.string("Format")), SELECTABLE | EXIT | LASTOB, dh=4)
    # The right button on the trash
    r.tree(BOX, 0, 0, 14, 1, 0x00FF1100)
    r.add(0, STRING, 0, 0, 14, 1, ("s", r.string("  Empty Trash")), LASTOB)
    return r, number


if __name__ == "__main__":
    out = pathlib.Path(sys.argv[1])
    makers = {"menus": menus, "dialogs": dialogs, "panes": panes, "desktop": desktop}
    if out.stem in makers:
        r, number = makers[out.stem]()
        for name, n in number.items():
            print(f"{n:3} {name}")
    else:
        r = show()
    out.write_bytes(r.file())
