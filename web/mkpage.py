#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The NobuOS Authors
"""Put the page together:  mkpage.py OUT ROM.img DISK.st HARD.img HATARI.js HATARI.wasm COMMIT

OUT is a folder for a web server, or a name that ends in .html for one page with everything
inside, which works without a server.  The folder also gets the downloads: nobuos.img and
nobuos-hard.zip, the hard disk image.  The single page links to those of the published one.
"""
PUBLISHED = "https://nobudata.github.io/NobuOS/"
import base64, gzip, hashlib, pathlib, sys, zipfile


def main(out, rom, disk, hard, js, wasm, commit):
    out = pathlib.Path(out)
    data = {name: gzip.compress(pathlib.Path(f).read_bytes(), 9, mtime=0)
            for name, f in dict(rom=rom, disk=disk, hard=hard, js=js, wasm=wasm).items()}
    page = (pathlib.Path(__file__).resolve().parent / "index.html").read_text()
    inside, files = "", PUBLISHED
    if out.suffix == ".html":
        for name, d in data.items():
            inside += f'<script type="text/plain" id="data-{name}">{base64.b64encode(d).decode()}</script>\n'
    else:
        out.mkdir(parents=True, exist_ok=True)
        for name, d in data.items():
            (out / f"{name}.bin").write_bytes(d)
        files = ""
        (out / "nobuos.img").write_bytes(pathlib.Path(rom).read_bytes())
        with zipfile.ZipFile(out / "nobuos-hard.zip", "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
            z.writestr(zipfile.ZipInfo("nobuos-hard.img", (2026, 1, 1, 0, 0, 0)), pathlib.Path(hard).read_bytes(),
                       zipfile.ZIP_DEFLATED, 9)
        out = out / "index.html"
    version = hashlib.sha256(b"".join(data.values())).hexdigest()[:12]      # browsers keep old files
    for key, value in dict(VERSION=version, COMMIT=commit, SHORT=commit[:7], INSIDE=inside, FILES=files).items():
        assert f"@{key}@" in page, key
        page = page.replace(f"@{key}@", value)
    out.write_text(page)


if __name__ == "__main__":
    main(*sys.argv[1:])
