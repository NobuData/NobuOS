#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The NobuOS Authors
#
# Build the page that runs NobuOS in a browser:
#   build/web/site/         for a web server
#   build/web/nobuos.html   the same in one file, which can be opened without a server
#
# Needs what the ROM needs, and git, cmake and emscripten.  On Ubuntu 24.04:
#   sudo apt install gcc-14-m68k-linux-gnu emscripten cmake
set -eu
HATARI=7deb4ff4c41bfafcf0cd5f0da0281d5e10269ef1

cd "$(dirname "$0")/.."
root=$PWD
work=$root/build/web
emulator=$work/emulator
mkdir -p "$work"

programs="panes dialogs menus show watch notes bench"
files=""
for p in $programs; do files="$files build/$p.prg"; done
files="$files build/panes.rsc build/dialogs.rsc build/menus.rsc build/show.rsc"
make build/nobuos.img
make $files
python3 tools/mkdisk.py "$work/disk.st" $files

# The emulator takes two minutes, so it is only built when something about it changes.
key="$HATARI $(cat web/hatari.patch web/hatari.js web/build.sh | sha256sum | cut -d' ' -f1)"
if [ "$(cat "$emulator/built" 2>/dev/null || true)" != "$key" ]; then
    rm -rf "$emulator" "$work/hatari"
    mkdir -p "$emulator" "$work/hatari/build"
    git -C "$work/hatari" init -q source
    git -C "$work/hatari/source" fetch -q --depth 1 https://github.com/hatari/hatari "$HATARI"
    git -C "$work/hatari/source" checkout -q FETCH_HEAD
    git -C "$work/hatari/source" apply "$root/web/hatari.patch"
    # Ubuntu's emscripten cannot keep the libraries it builds where it is installed.
    config=$(dirname "$(readlink -f "$(command -v emcc)")")/.emscripten
    if grep -qs '^FROZEN_CACHE = True' "$config"; then
        cp -r "$(dirname "$config")/cache" "$work/hatari/cache"
        { cat "$config"; printf "\nFROZEN_CACHE = False\nCACHE = '%s'\n" "$work/hatari/cache"; } > "$work/hatari/config"
        export EM_CONFIG="$work/hatari/config"
    fi
    cd "$work/hatari/build"
    emcmake cmake ../source -DCMAKE_BUILD_TYPE=Release -DENABLE_TRACING=0 -DNOBUOS_WEB="$root/web"
    cmake --build . --target hatari -j"$(nproc)"
    cp src/hatari.js src/hatari.wasm "$emulator"
    cd "$root"
    echo "$key" > "$emulator/built"
fi

for out in "$work/site" "$work/nobuos.html"; do
    python3 web/mkpage.py "$out" build/nobuos.img "$work/disk.st" "$emulator/hatari.js" "$emulator/hatari.wasm" "$HATARI"
done
ls -l "$work/site" "$work/nobuos.html"
