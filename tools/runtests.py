#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The NobuOS Authors
"""Boot the TESTS=1 ROM headless in several machines and report the results.

Every resolution is covered: color machines run the system call tests in low and
in medium, mono machines in high, and each run draws in all three formats.

    make B=build/test TESTS=1 && python3 tools/runtests.py

Needs hatari and Xvfb.  Exits non-zero if a test fails or a run never ends.
"""
import os, pathlib, subprocess, sys, tempfile, time
from concurrent.futures import ThreadPoolExecutor
root = pathlib.Path(__file__).resolve().parent.parent
rom, elf = root / "build/test/nobuos.img", root / "build/test/nobuos.elf"
RUNS = {
    "STE 4 MB": ["--machine", "ste", "--memsize", "4"],
    "STE 512 KB": ["--machine", "ste", "--memsize", "512"],
    "STE mono": ["--machine", "ste", "--memsize", "1", "--monitor", "mono"],
    "Mega STE": ["--machine", "megaste", "--memsize", "4"],
    "Mega STE mono": ["--machine", "megaste", "--memsize", "4", "--monitor", "mono"],
    "STE 68010": ["--machine", "ste", "--memsize", "1", "--cpulevel", "1"],
    "STE 68030": ["--machine", "ste", "--memsize", "1", "--cpulevel", "3"],
    "68030 mono": ["--machine", "ste", "--memsize", "1", "--cpulevel", "3", "--monitor", "mono"],
}
nm = subprocess.run(["m68k-linux-gnu-nm", elf], check=True, capture_output=True, text=True).stdout
disk = root / "build/test/test.st"
symbols = {l.split()[-1]: int(l.split()[0], 16) for l in nm.splitlines()}
log, swap = symbols["test_log"], symbols["test_disk"]


def run(item):
    """Boot one machine; return its line of output and the number of failures."""
    name, options = item
    d = pathlib.Path(tempfile.mkdtemp(dir=work))
    env = dict(os.environ, HOME=str(d), SDL_AUDIODRIVER="dummy", DISPLAY=":93")
    dump, act, cmd, midi = (d / f for f in ("dump", "act", "cmd", "midi"))
    act.write_text(f"savebin {dump} ${log:x} $200a\n")
    # the test asks for the other disk, then for the first one, in each resolution
    (d / "disk1").write_text(f"setopt --disk-a {disk}.2.st\n")
    (d / "disk0").write_text(f"setopt --disk-a {disk}\n")
    cmd.write_text(f"b (${log:x}).l = $54455354 :once :trace :file {act}\n" + "".join(
        f"b (${swap:x}).l = {i} :once :trace :file {d}/disk{i % 2}\n" for i in range(1, 5)))
    h = subprocess.Popen(["hatari", *options, "--tos", rom, "--disk-a", disk, "--patch-tos", "off", "--fast-boot", "off",
                          "--sound", "off", "--midi-in", "/dev/null", "--midi-out", midi, "--fast-forward", "on", "--confirm-quit", "off",
                          "--run-vbls", "200000", "--parse", cmd], env=env,
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    while h.poll() is None and not (dump.exists() and dump.stat().st_size >= 0x200A):
        time.sleep(0.2)
    h.terminate()               # lets Hatari write out the MIDI file
    try:
        h.wait(10)
    except subprocess.TimeoutExpired:
        h.kill()
        h.wait()
    if not dump.exists():
        return f"{name:14} DID NOT FINISH", 1
    raw = dump.read_bytes()
    n, ok, failed = (int.from_bytes(raw[i:i + 2], "big") for i in (4, 6, 8))
    lines = [l for l in raw[10:10 + n].decode().split("\r\n")
             if l.startswith("FAIL") or l and "-v" in sys.argv]
    sent = midi.read_bytes() if midi.exists() else b""
    if sent != b"NobuOS!" * (1 if "mono" in name else 2):   # once in each resolution
        failed += 1
        lines.append(f"FAIL MIDI port sent {sent!r}")
    return "\n    ".join([f"{name:14} {ok} passed, {failed} failed", *lines]), failed


# machines may be named: runtests.py "STE mono"
names = [a for a in sys.argv[1:] if not a.startswith("-")]
chosen = [(k, v) for k, v in RUNS.items() if not names or k in names]
bad = 0
with tempfile.TemporaryDirectory() as work:
    x = subprocess.Popen(["Xvfb", ":93", "-screen", "0", "800x600x24"], stderr=subprocess.DEVNULL)
    try:
        time.sleep(1)
        with ThreadPoolExecutor(os.cpu_count()) as pool:
            for text, failed in pool.map(run, chosen):
                print(text, flush=True)
                bad += failed
    finally:
        x.terminate()
sys.exit(bool(bad))
