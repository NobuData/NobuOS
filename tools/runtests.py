#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The NobuOS Authors
"""Boot the TESTS=1 ROM headless in several machines and report the results.

    make B=build/test TESTS=1 && python3 tools/runtests.py

Needs hatari and Xvfb.  Exits non-zero if a test fails or a run never ends.
"""
import os, pathlib, subprocess, sys, tempfile
root = pathlib.Path(__file__).resolve().parent.parent
rom, elf = root / "build/test/nobuos.img", root / "build/test/nobuos.elf"
RUNS = {
    "STE 4 MB": ["--machine", "ste", "--memsize", "4"],
    "STE 512 KB": ["--machine", "ste", "--memsize", "512"],
    "STE mono": ["--machine", "ste", "--memsize", "1", "--monitor", "mono"],
    "Mega STE": ["--machine", "megaste", "--memsize", "4"],
    "STE 68010": ["--machine", "ste", "--memsize", "1", "--cpulevel", "1"],
    "STE 68030": ["--machine", "ste", "--memsize", "1", "--cpulevel", "3"],
}
nm = subprocess.run(["m68k-linux-gnu-nm", elf], check=True, capture_output=True, text=True).stdout
log = next(int(l.split()[0], 16) for l in nm.splitlines() if l.split()[-1] == "test_log")
bad = 0
with tempfile.TemporaryDirectory() as d:
    env = dict(os.environ, HOME=d, SDL_AUDIODRIVER="dummy", DISPLAY=":93")
    x = subprocess.Popen(["Xvfb", ":93", "-screen", "0", "800x600x24"], stderr=subprocess.DEVNULL)
    try:
        subprocess.run(["sleep", "1"])
        for name, options in RUNS.items():
            dump, act, cmd = (pathlib.Path(d) / f for f in ("dump", "act", "cmd"))
            dump.unlink(missing_ok=True)
            act.write_text(f"savebin {dump} ${log:x} $a0a\n")
            cmd.write_text(f"b (${log:x}).l = $54455354 :once :trace :file {act}\n")
            subprocess.run(["hatari", *options, "--tos", rom, "--patch-tos", "off", "--fast-boot", "off",
                            "--sound", "off", "--fast-forward", "on", "--confirm-quit", "off",
                            "--run-vbls", "2200", "--parse", cmd], env=env, timeout=120,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            if not dump.exists():
                print(f"{name:12} DID NOT FINISH")
                bad += 1
                continue
            raw = dump.read_bytes()
            n, ok, failed = (int.from_bytes(raw[i:i + 2], "big") for i in (4, 6, 8))
            lines = raw[10:10 + n].decode().split("\r\n")
            print(f"{name:12} {ok} passed, {failed} failed")
            for l in lines:
                if l.startswith("FAIL") or "-v" in sys.argv:
                    print("   ", l)
            bad += failed
    finally:
        x.terminate()
sys.exit(bool(bad))
