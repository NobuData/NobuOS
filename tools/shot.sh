#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The NobuOS Authors
# Boot an image headless, optionally press a key, save a screenshot.
#   shot.sh IMAGE OUT.png WAIT_SECONDS [key KEYSYM AT_SECONDS] [-- hatari options]
img=$1; out=$2; wait=$3; shift 3
key=; at=
if [ "$1" = key ]; then key=$2; at=$3; shift 3; fi
[ "$1" = -- ] && shift
d=$(mktemp -d); export HOME=$d SDL_AUDIODRIVER=dummy
n=$((100 + RANDOM % 800)); Xvfb :$n -screen 0 1024x768x24 >/dev/null 2>&1 & x=$!
export DISPLAY=:$n; sleep 1
mkdir -p $d/s
hatari --machine ste --memsize 4 --tos "$img" --patch-tos off --fast-boot off --confirm-quit off \
  --statusbar off --drive-led off --sound off --borders off --screenshot-dir $d/s --cmd-fifo $d/fifo "$@" >$d/log 2>&1 &
h=$!; s=$(date +%s.%N)
until_t() { sleep $(python3 -c "import time;print(max(0,$s+$1-time.time()))"); }
if [ -n "$key" ]; then until_t $at; xdotool keydown $key; sleep .15; xdotool keyup $key; fi
until_t $wait
if [ -n "$WARM" ]; then echo "hatari-shortcut warmreset" > $d/fifo & sleep $WARM; fi
echo "hatari-shortcut screenshot" > $d/fifo & sleep .7
kill $h; sleep .2; kill $x 2>/dev/null
f=$(ls $d/s/* 2>/dev/null | head -1)
[ -n "$f" ] && convert "$f" "$out" || { echo "no screenshot"; tail -5 $d/log; }
rm -rf $d
