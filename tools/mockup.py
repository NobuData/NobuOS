#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The NobuOS Authors
"""Draw the mockups in docs/desktop, not the real thing yet: every pixel as the Atari would show it, with the
fonts of the ROM and no more colors than the resolution has.

    python3 tools/mockup.py docs/desktop
"""
import pathlib, sys
from PIL import Image, ImageDraw
ROOT = pathlib.Path(__file__).resolve().parent.parent
def load(name):
    return {int(l.split("|")[1], 16): [int(b, 16) for b in l.split("|")[0].split()]
            for l in (ROOT / "tools" / name).read_text().splitlines() if "|" in l}
FONTS = {8: load("font8x8.txt"), 16: load("font8x16.txt")}
rgb = lambda c: tuple((c >> s & 15) * 17 for s in (8, 4, 0))


class Screen:
    """u, v: how many pixels one step of the design is wide and high"""
    def __init__(self, mode):
        self.mode = mode
        self.w, self.h, self.u, self.v, self.ch = {"low": (320, 200, 1, 1, 8), "medium": (640, 200, 2, 1, 8),
                                                   "high": (640, 400, 2, 2, 16)}[mode]
        self.im = Image.new("RGB", (self.w, self.h))
        self.d = ImageDraw.Draw(self.im)
        names = {"white": 0xFFF, "black": 0x000}
        if mode == "low":
            names |= {"accent": 0x36C, "light": 0xCCC, "mid": 0x777, "folder": 0xEB3, "disk": 0x9BF, "soft": 0xCCC}
        elif mode == "medium":
            names |= {"accent": 0x36C, "light": 0xCCC, "mid": 0x36C, "folder": 0xCCC, "disk": 0xCCC, "soft": 0xCCC}
        else:
            names |= {"accent": 0x000, "folder": 0xFFF, "disk": 0xFFF, "mid": 0x000, "soft": 0xFFF}
        self.c = {k: rgb(v) for k, v in names.items()}

    def fill(self, x0, y0, x1, y1, color):
        if self.mode == "high" and color == "light":        # a shade instead
            for y in range(y0, y1 + 1):
                for x in range(x0, x1 + 1):
                    self.im.putpixel((x, y), (0, 0, 0) if (x + 2 * (y & 1)) % 4 == 0 and y % 2 == 0 or (x + 2) % 4 == 0 and y % 4 == 2 else (255,) * 3)
        else:
            self.d.rectangle((x0, y0, x1, y1), fill=self.c[color])

    def frame(self, x0, y0, x1, y1, color="black", fill=None, round=False):
        if fill:
            self.fill(x0, y0, x1, y1, fill)
        t = self.u if self.mode == "medium" else 1          # upright lines as heavy as level ones
        k = self.c[color]
        self.d.rectangle((x0, y0, x1, y0), fill=k), self.d.rectangle((x0, y1, x1, y1), fill=k)
        self.d.rectangle((x0, y0, x0 + t - 1, y1), fill=k), self.d.rectangle((x1 - t + 1, y0, x1, y1), fill=k)

    def text(self, x, y, s, color="black"):
        for i, ch in enumerate(s):
            for r, bits in enumerate(FONTS[self.ch][ord(ch)]):
                for b in range(8):
                    if bits >> (7 - b) & 1 and 0 <= x + i * 8 + b < self.w and 0 <= y + r < self.h:
                        self.im.putpixel((x + i * 8 + b, y + r), self.c[color])

    def poly(self, x, y, points, fill, line="black"):
        p = [(x + a * self.u, y + b * self.v) for a, b in points]
        self.d.polygon(p, fill=self.c[fill], outline=self.c[line])
        if self.u == 2:
            self.d.line([(a + 1, b) for a, b in p + p[:1]], fill=self.c[line])

    # ------------------------------------------------------------- icons, 24 x 18
    def folder(self, x, y, on=False):
        f = "accent" if on else "folder"
        self.poly(x, y, [(1, 3), (3, 1), (9, 1), (11, 3), (22, 3), (22, 16), (1, 16)], f)
        self.poly(x, y, [(1, 6), (22, 6), (22, 16), (1, 16)], f)

    def trash(self, x, y):
        self.poly(x, y, [(5, 5), (18, 5), (17, 17), (6, 17)], "soft")
        self.poly(x, y, [(3, 3), (20, 3), (20, 5), (3, 5)], "soft")
        self.poly(x, y, [(9, 1), (14, 1), (14, 3), (9, 3)], "soft")
        for a in 9, 14:
            self.d.rectangle((x + a * self.u, y + 7 * self.v, x + a * self.u + self.u - 1, y + 15 * self.v), fill=self.c["black"])

    def floppy(self, x, y):
        self.poly(x, y, [(3, 1), (18, 1), (20, 3), (20, 17), (3, 17)], "disk")
        self.poly(x, y, [(7, 1), (16, 1), (16, 6), (7, 6)], "white")
        self.poly(x, y, [(6, 9), (17, 9), (17, 17), (6, 17)], "white")

    def harddisk(self, x, y):
        self.poly(x, y, [(4, 4), (19, 4), (22, 10), (1, 10)], "soft")
        self.poly(x, y, [(1, 10), (22, 10), (22, 16), (1, 16)], "soft")
        self.d.rectangle((x + 17 * self.u, y + 13 * self.v, x + 19 * self.u, y + 13 * self.v), fill=self.c["accent"])

    def program(self, x, y):
        self.poly(x, y, [(2, 2), (21, 2), (21, 16), (2, 16)], "white")
        self.d.rectangle((x + 2 * self.u, y + 2 * self.v, x + 21 * self.u, y + 5 * self.v), fill=self.c["accent"])

    def document(self, x, y):
        self.poly(x, y, [(5, 1), (15, 1), (19, 5), (19, 17), (5, 17)], "white")
        self.d.line([(x + a * self.u, y + b * self.v) for a, b in ((15, 1), (15, 5), (19, 5))], fill=self.c["black"])
        for b in 8, 11, 14:
            self.d.rectangle((x + 8 * self.u, y + b * self.v, x + 16 * self.u, y + b * self.v), fill=self.c["black"])

    def icon(self, kind, cx, y, label, on=False):
        getattr(self, kind)(cx - 12 * self.u, y, *([on] if kind == "folder" else []))
        w, ty = len(label) * 8, y + 19 * self.v
        if on:
            self.fill(cx - w // 2 - 2, ty - 1, cx + w // 2 + 1, ty + self.ch, "accent")
        self.text(cx - w // 2, ty, label, "white" if on else "black")

    # ---------------------------------------------------------------- the AES
    @property
    def bar(self): return self.ch + 3 * self.v

    def menu(self, titles, down=None):
        """The bar: the N, then the titles.  Returns where each begins."""
        self.fill(0, 0, self.w - 1, self.bar - 1, "white")
        self.fill(0, self.bar, self.w - 1, self.bar, "black")
        at = {}
        x = 4 * self.u
        self.fill(x, 1, x + 15, self.bar - 2, "accent")
        for a in x, x + 15:
            for b in 1, self.bar - 2:
                self.im.putpixel((a, b), self.c["white"])
        self.text(x + 4, 1 + self.v, "N", "white")
        at["N"] = x
        x += 16 + 12
        for t in titles:
            if t == down:
                self.fill(x - 8, 0, x + len(t) * 8 + 7, self.bar - 1, "accent")
            self.text(x, 1 + self.v, t, "white" if t == down else "black")
            at[t] = x - 8
            x += len(t) * 8 + 16
        return at

    def drop(self, x, items, on=None):
        w = max(len(i) for i in items) * 8 + 16
        h = sum(self.ch + 2 * self.v for _ in items) + 2 + 2 * self.v
        y = self.bar
        self.fill(x + 2 * self.u, y + h, x + w + 2 * self.u - 1, y + h + 2 * self.v - 1, "black")   # shadow
        self.fill(x + w, y + 2 * self.v, x + w + 2 * self.u - 1, y + h + 2 * self.v - 1, "black")
        self.frame(x, y, x + w - 1, y + h - 1, fill="white")
        y += 1 + self.v
        for i in items:
            row = self.ch + 2 * self.v
            if i == "-":
                self.fill(x + 1, y + row // 2, x + w - 2, y + row // 2, "mid")
            else:
                if i == on:
                    self.fill(x + self.u, y, x + w - 1 - self.u, y + row - 1, "accent")
                gray = i.startswith("~")
                self.text(x + 8, y + self.v, i.lstrip("~"), "white" if i == on else "mid" if gray and self.mode == "low" else "black")
                if gray and self.mode != "low":     # no gray to spare: every second pixel
                    for b in range(y, y + row):
                        for a in range(x + 8, x + w - 8):
                            if a + b & 1:
                                self.im.putpixel((a, b), self.c["white"])
            y += row

    def window(self, x, y, w, h, title, info=None, active=True, bars=False):
        """Returns the inside: x, y, w, h."""
        x1, y1 = x + w - 1, y + h - 1
        self.frame(x, y, x1, y1, fill="white")
        b = self.bar
        if active:
            self.fill(x + self.u, y + 1, x1 - self.u, y + b - 1, "accent")
        ink = "white" if active else "mid" if self.mode == "low" else "black"
        self.fill(x, y + b, x1, y + b, "black")
        s = b - 5 * self.v
        if active:                          # close, and full size
            self.frame(x + 4 * self.u, y + 3 * self.v, x + 4 * self.u + s * self.u // self.v - 1, y + 3 * self.v + s - 1, "white")
            fx = x1 - 4 * self.u - s * self.u // self.v + 1
            self.frame(fx, y + 3 * self.v, fx + s * self.u // self.v - 1, y + 3 * self.v + s - 1, "white")
            self.fill(fx, y + 3 * self.v, fx + s * self.u // self.v - 1, y + 3 * self.v + self.v, "white")
        self.text(x + (w - len(title) * 8) // 2, y + 1 + self.v, title, ink)
        top = y + b + 1
        if info:
            self.fill(x + self.u, top, x1 - self.u, top + self.ch + self.v, "soft" if self.mode != "high" else "white")
            self.text(x + 4 * self.u, top + self.v, info)
            top += self.ch + self.v + 1
            self.fill(x, top, x1, top, "black")
            top += 1
        if bars:                            # only when there is more to see
            t = 7 * self.u
            self.fill(x1 - t, top, x1 - t, y1, "black")
            self.fill(x1 - t + 1, top, x1 - self.u, y1 - 1, "light")
            self.frame(x1 - t, top - 1, x1, top + (y1 - top) // 2, fill="white")
        return x, top, w, y1 - top

    def dock(self, over=None):
        w, h = 74 * self.u, 24 * self.v
        x, y = (self.w - w) // 2, self.h - h - 3 * self.v
        self.frame(x, y, x + w - 1, y + h - 1, fill="white")
        for a in (x, x + w - 1):            # rounded
            for b in (y, y + h - 1):
                self.im.putpixel((a, b), self.c["black"])
        self.folder(x + 7 * self.u, y + 3 * self.v, over == "folder")
        self.fill(x + 37 * self.u - self.u // 2, y + 4 * self.v, x + 37 * self.u - self.u // 2 + self.u - 1, y + h - 1 - 4 * self.v, "mid")
        self.trash(x + 44 * self.u, y + 3 * self.v)
        return x, y

    def pointer(self, x, y):
        shape = ["X", "XX", "X.X", "X..X", "X...X", "X....X", "X.....X", "X......X", "X.......X", "X....XXXXX", "X..X..X",
                 "X.X X..X", "XX  X..X", "X    X..X", "     XXX"]
        for r, row in enumerate(shape):
            for k, p in enumerate(row):
                if p != " ":
                    self.im.putpixel((min(x + k, self.w - 1), min(y + r, self.h - 1)), self.c["black" if p == "X" else "white"])


TITLES = ["File", "View", "Options"]


def desktop(mode, scene):
    s = Screen(mode)
    s.fill(0, 0, s.w - 1, s.h - 1, "light")
    at = s.menu(TITLES, {"file": "File"}.get(scene))
    U, V, wide = s.u, s.v, s.mode != "low"
    if scene in ("windows", "file", "trash"):
        x, y, w, h = s.window(10 * U, 20 * V, 152 * U, 70 * V, "Drives", active=False)
        for i, (k, n) in enumerate((("floppy", "A"), ("harddisk", "C"), ("harddisk", "D"))):
            s.icon(k, x + (28 + 48 * i) * U, y + 8 * V, n + (" Games" if n == "D" and wide else " Disk" if wide else ""))
        x, y, w, h = s.window(72 * U, 52 * V, 238 * U, 112 * V, "C:\\", "6 items, 21.4 MB free", bars=True)
        items = [("folder", "AUTO"), ("folder", "GAMES"), ("folder", "TEXT"),
                 ("program", "NOTES.PRG"), ("document", "NOTES.TXT"), ("program", "BENCH.PRG")]
        for i, (k, n) in enumerate(items):
            s.icon(k, x + (40 + 76 * (i % 3)) * U, y + (5 + 38 * (i // 3)) * V, n, on=n == "GAMES" and scene != "trash" or scene == "trash" and n == "NOTES.TXT")
    s.dock()
    if scene == "N":
        s.drop(at["N"], ["About NobuOS...", "-", "Calculator", "Clock", "Control Panel", "Notepad"], "Clock")
        s.pointer(at["N"] + 90, s.bar + 4 * (s.ch + 2 * V) - 4 * V)
    if scene == "file":
        s.drop(at["File"], ["Open             ^O", "Get info         ^I", "New folder       ^N", "-", "Move to trash   Del",
                            "~Empty trash", "-", "Format..."], "New folder       ^N")
        s.pointer(at["File"] + 100, s.bar + 3 * (s.ch + 2 * V) - 5 * V)
    return s.im


if __name__ == "__main__":
    out = pathlib.Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    for mode in "low", "medium", "high":
        for scene in "windows", "N", "file":
            im = desktop(mode, scene)
            k = {"low": (3, 3), "medium": (2, 4), "high": (2, 2)}[mode]
            im.resize((im.width * k[0], im.height * k[1]), Image.NEAREST).save(out / f"{mode}-{scene.lower()}.png")
