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
import mmap, os, pathlib, shutil, subprocess, sys, tempfile, time
from concurrent.futures import ThreadPoolExecutor
from checkdisk import check, partitions
root = pathlib.Path(__file__).resolve().parent.parent
rom, elf = root / "build/test/nobuos.img", root / "build/test/nobuos.elf"
RUNS = {
    "STE 4 MB": ["--machine", "ste", "--memsize", "4"],
    "STE 512 KB": ["--machine", "ste", "--memsize", "512"],
    "STE mono": ["--machine", "ste", "--memsize", "1", "--monitor", "mono"],
    "Mega STE": ["--machine", "megaste", "--memsize", "4", "--drive-b", "off"],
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
# the disk, and whether it is write protected.  3 is a fresh one in each resolution, and
# 4 one that was never formatted.
SWAPS = [(2, 0), (1, 0), (3, 0), (3, 1), (3, 0), (2, 0), (3, 0), (2, 0), (3, 0), (2, 0), (1, 0), (4, 0), (4, 1), (1, 0)]


def as_named(name, content):
    """LEFT in test/files.c: the name of a file says its length and pattern"""
    n, seed = int(name[2:9], 16), int(name[11:13], 16)
    return content == bytes((i * 7 + (i >> 8) * 13 + seed) & 255 for i in range(n))


def damage(d, rounds):
    """What is wrong with the disks in folder d after the tests?"""
    out = []
    if (d / "disk2.st").read_bytes() != pathlib.Path(f"{disk}.2.st").read_bytes():
        out.append("FAIL disk 2 was written to")
    # The desktop has copied and moved on this one, and everything went back to its place.
    before, after = check(pathlib.Path(disk).read_bytes()), check((d / "disk1.st").read_bytes())
    if after[:2] != before[:2] or after[2]:
        out.append(f"FAIL disk 1 is not as it was: {', '.join(after[2]) or 'other files'}")
    before = check(pathlib.Path(f"{disk}.3.st").read_bytes())[0]
    for r in range(rounds):
        files, folders, bad = check((d / f"disk3-{r}.st").read_bytes())
        left = [f for f in files if f.startswith("/L0")]
        bad += [f"{f} has wrong contents" for f in left if not as_named(f, files[f])]
        if not left:
            bad.append("no files are left")
        if files.get("/CHILD.OUT") != b"written by another program":
            bad.append("/CHILD.OUT has wrong contents")
        bad += [f"{f} was damaged" for f in before if files.get(f) != before[f]]
        if sorted(folders) != ["/NEW", "/OLD"]:
            bad.append("the folders are not as they should be")
        out += [f"FAIL written disk {r}: {b}" for b in bad]
        image = (d / f"disk4-{r}.st").read_bytes()
        if image[:2] == b"\x11\x11":        # Hatari without web/hatari.patch
            continue
        files, folders, bad = check(image)
        if files != {"/FOLDER/TWO.TXT": b"formatted"} or sorted(folders) != ["/FOLDER"]:
            bad.append("not the files that should be there")
        if image[:3] != b"\xeb<\x90" or image[510:512] != b"\x55\xaa" or image[21] != 0xF9:
            bad.append("no boot sector for PCs")
        out += [f"FAIL formatted disk {r}: {b}" for b in bad]
    for i in 0, 1:
        with open(f"{disk}.h{i}", "rb") as a, open(d / f"hard{i}", "rb") as b:
            old = mmap.mmap(a.fileno(), 0, access=mmap.ACCESS_READ)
            new = mmap.mmap(b.fileno(), 0, access=mmap.ACCESS_READ)
            places = partitions(old)
            bad = [] if len(places) == 4 - 2 * i and partitions(new) == places else ["the partitions are gone"]
            for p in places:
                before, (files, folders, wrong) = check(old, p)[0], check(new, p)
                left = [f for f in files if f not in before]
                wrong += [f"{f} was damaged" for f in before if files.get(f) != before[f]]
                wrong += [f"{f} has wrong contents" for f in left if not as_named(f, files[f])]
                if not left or folders:
                    wrong.append("not the files that should be left")
                if new[p - 512:p] != old[p - 512:p]:
                    wrong.append("the sector before it was written to")
                bad += [f"partition at {p // 512}: {w}" for w in wrong]
            out += [f"FAIL hard disk {i}: {b}" for b in bad]
    return out


def run(item):
    """Boot one machine; return its line of output and the number of failures."""
    name, options = item
    d = pathlib.Path(tempfile.mkdtemp(dir=work))
    env = dict(os.environ, HOME=str(d), SDL_AUDIODRIVER="dummy", DISPLAY=":93")
    dump, act, cmd, midi = (d / f for f in ("dump", "act", "cmd", "midi"))
    act.write_text(f"savebin {dump} ${log:x} $a0a\n")
    rounds = 1 if "mono" in name else 2
    shutil.copy(disk, d / "disk1.st")
    shutil.copy(f"{disk}.2.st", d / "disk2.st")
    for i in 0, 1:
        subprocess.run(["cp", "--sparse=always", f"{disk}.h{i}", d / f"hard{i}"], check=True)
    # Hatari looks at each of these after every instruction, so there are only two at a time:
    # each change of disks sets the next one.
    def watch(n):
        return f"b (${swap:x}).l = {n + 1} :once :trace :file {d}/swap{n}\n" if n < rounds * len(SWAPS) else ""

    breaks = f"b (${log:x}).l = $54455354 :once :trace :file {act}\n" + watch(0)
    for n in range(rounds * len(SWAPS)):
        r, (number, protect) = n // len(SWAPS), SWAPS[n % len(SWAPS)]
        image = d / (f"disk{number}.st" if number < 3 else f"disk{number}-{r}.st")
        if not image.exists() and number == 3:
            shutil.copy(f"{disk}.3.st", image)
        elif not image.exists():
            image.write_bytes(b"\x11" * 737280)
        (d / f"swap{n}").write_text(f"setopt --protect-floppy {'on' if protect else 'off'}\n"
                                    f"setopt --disk-a {image}\n" + watch(n + 1))
    cmd.write_text(breaks)
    h = subprocess.Popen([os.environ.get("HATARI", "hatari"), *options, "--tos", rom, "--disk-a", d / "disk1.st",
                          "--acsi", f"0={d}/hard0", "--acsi", f"1={d}/hard1", "--patch-tos", "off", "--fast-boot", "off",
                          "--sound", "off", "--midi-in", "/dev/null", "--midi-out", midi, "--fast-forward", "on", "--confirm-quit", "off",
                          "--run-vbls", "1500000", "--parse", cmd], env=env,
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    while h.poll() is None and not (dump.exists() and dump.stat().st_size >= 0xA0A):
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
