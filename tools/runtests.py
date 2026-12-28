#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The NobuOS Authors
"""Boot the TESTS=1 ROM headless in several machines and report the results.

The tests also write to a floppy.  Each disk is looked at afterwards, from outside.

Every resolution is covered: color machines run the system call tests in low and
in medium, mono machines in high, and each run draws in all three formats.

    make B=build/test TESTS=1 && python3 tools/runtests.py

Needs hatari and Xvfb.  Exits non-zero if a test fails or a run never ends.
"""
import os, pathlib, shutil, subprocess, sys, tempfile, time
from concurrent.futures import ThreadPoolExecutor
from checkdisk import check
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
# What the tests ask for in each resolution, by counting `test_disk` up: the number of
# the disk, and whether it is write protected.  3 is a fresh one in each resolution.
SWAPS = [(2, 0), (1, 0), (3, 0), (3, 1), (3, 0), (2, 0), (3, 0), (2, 0), (1, 0)]


def damage(d, rounds):
    """What is wrong with the disks in folder d after the tests?"""
    out = []
    for name, original in ("1", disk), ("2", f"{disk}.2.st"):
        if (d / f"disk{name}.st").read_bytes() != pathlib.Path(original).read_bytes():
            out.append(f"FAIL disk {name} was written to")
    before = check(pathlib.Path(f"{disk}.3.st").read_bytes())[0]
    for r in range(rounds):
        files, folders, bad = check((d / f"disk3-{r}.st").read_bytes())
        left = [f for f in files if f.startswith("/L0")]
        for f in left:                      # LEFT in test/files.c: length and pattern
            n, seed = int(f[2:9], 16), int(f[11:13], 16)
            if files[f] != bytes((i * 7 + (i >> 8) * 13 + seed) & 255 for i in range(n)):
                bad.append(f"{f} has wrong contents")
        if not left:
            bad.append("no files are left")
        if files.get("/CHILD.OUT") != b"written by another program":
            bad.append("/CHILD.OUT has wrong contents")
        bad += [f"{f} was damaged" for f in before if files.get(f) != before[f]]
        if sorted(folders) != ["/NEW", "/OLD"]:
            bad.append("the folders are not as they should be")
        out += [f"FAIL written disk {r}: {b}" for b in bad]
    return out


def run(item):
    """Boot one machine; return its line of output and the number of failures."""
    name, options = item
    d = pathlib.Path(tempfile.mkdtemp(dir=work))
    env = dict(os.environ, HOME=str(d), SDL_AUDIODRIVER="dummy", DISPLAY=":93")
    dump, act, cmd, midi = (d / f for f in ("dump", "act", "cmd", "midi"))
    act.write_text(f"savebin {dump} ${log:x} $200a\n")
    rounds = 1 if "mono" in name else 2
    shutil.copy(disk, d / "disk1.st")
    shutil.copy(f"{disk}.2.st", d / "disk2.st")
    breaks = f"b (${log:x}).l = $54455354 :once :trace :file {act}\n"
    for n in range(rounds * len(SWAPS)):
        r, (number, protect) = n // len(SWAPS), SWAPS[n % len(SWAPS)]
        image = d / (f"disk{number}.st" if number < 3 else f"disk3-{r}.st")
        if not image.exists():
            shutil.copy(f"{disk}.3.st", image)
        (d / f"swap{n}").write_text(f"setopt --protect-floppy {'on' if protect else 'off'}\n"
                                    f"setopt --disk-a {image}\n")
        breaks += f"b (${swap:x}).l = {n + 1} :once :trace :file {d}/swap{n}\n"
    cmd.write_text(breaks)
    h = subprocess.Popen(["hatari", *options, "--tos", rom, "--disk-a", d / "disk1.st", "--patch-tos", "off", "--fast-boot", "off",
                          "--sound", "off", "--midi-in", "/dev/null", "--midi-out", midi, "--fast-forward", "on", "--confirm-quit", "off",
                          "--run-vbls", "400000", "--parse", cmd], env=env,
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
    if sent != b"NobuOS!" * rounds:   # once in each resolution
        failed += 1
        lines.append(f"FAIL MIDI port sent {sent!r}")
    wrong = damage(d, rounds)
    failed += len(wrong)
    lines += wrong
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
