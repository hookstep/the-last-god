#!/usr/bin/env python3
# Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
"""Shipping-strip gate: store builds carry no debug or test weight.

  shipping_strip_gate.py source            every file writer in Source/ is compiled out of Shipping, or allowlisted
  shipping_strip_gate.py binary <file>...  no test/bench strings in a Shipping binary (.so, the iOS Mach-O)
  shipping_strip_gate.py size <file>       a store artifact (.aab, .ipa) under its size budget
  shipping_strip_gate.py symbols <file>    a Shipping .so or Mach-O carries no debug sections / local symbols

Exit 0 pass, 1 fail. the design notes, "Shipping strip".
"""
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "LastGod", "Source")

# The game reads its launch switches through LGLaunch::Line() alone (LastGod.h), which is empty in a store build.
LAUNCH_LINE = re.compile(r"\bFCommandLine\b")
LAUNCH_LINE_HOME = "LastGod.cpp"

WRITERS = re.compile(r"SaveStringToFile|SaveArrayToFile|SaveStringArrayToFile|CreateFileWriter")

# Writers a player's build needs, each with the reason. Anything else must sit under #if !UE_BUILD_SHIPPING.
ALLOW = {
    "LGSave.cpp": "the player's save",
    "LGEventsRuntime.cpp": "the analytics event queue (privacy-labelled)",
    "LGPacks.cpp": "the downloaded chapter-pack manifest",
    "LGSaveCheck.cpp": "the save repair backup",
    # The device frame-time gate measures the store binary itself, so these three stay in Shipping. Each writes only after
    # its trigger file is pushed by adb/devicectl into the app's own folder (Benchmark.txt, PerfLog.on); a player's game
    # never has one, and a Shipping build reads no command line.
    "LGBenchmark.cpp": "the store-binary frame-time bench (Benchmark.txt trigger only)",
    "LGPerf.cpp": "the store-binary perf log (PerfLog.on trigger only)",
    # the hitch probe beside the perf log (Perf-hitches.csv, Perf-probe.csv, Perf-gc.txt, Perf-syncloads.txt), on with the same PerfLog.on
    "LGFrameGuard.cpp": "the store-binary hitch probe (PerfLog.on trigger only)",
}

# Allowed for one file of the player's only: every writer in it must name that file, anything else it writes still fails.
# (None now: the version before's graphics choice, Saved/GraphicsPreset.txt, is written by LGSave.cpp alone.)
ALLOW_ONLY = {}

# Strings that only test code writes (the trigger-file benches above are declared, so their strings are not listed). One of these in a Shipping binary means a test path shipped.
TEST_STRINGS = [
    "ChapterBot", "devChapterBot", "MoveBot", "LGMoveBot", "DeathE2E", "LGChaos", "chaos.json", "incidents.json",
    "LGQABot", "devArmQA", "WalkProbe", "LGMandirWalk", "MandirWalk:",
    "devCaptureAlive", "devCaptureCam", "devNoHUD", "devNoMarks", "FoeDefence:", "FuryOn:", "first every-frame shot", "moments.txt",
    "devPeek=", "StartFather.on",
    "AudioTap", "LookTour:", "devPitScan", "PitScan:", "devBotFallAt", "forced fall", "LGNameSpell", "NameSpell:",
]

# Store artifact budgets in bytes (AAB 1.43 GB, IPA 387 MB). A build over budget fails until the cause is known.
BUDGET = {".aab": 1_550_000_000, ".ipa": 420_000_000, ".apk": 200_000_000}

COND = re.compile(r"^\s*#\s*(if|ifdef|ifndef|elif|else|endif)\b(.*)$")


def dev_only(cond: str, negated: bool) -> bool:
    """True when this branch of a preprocessor condition is compiled out of Shipping."""
    c = re.sub(r"\s+", "", cond)
    says_not_ship = "!UE_BUILD_SHIPPING" in c or "UE_BUILD_SHIPPING==0" in c or "WITH_EDITOR" == c or c.startswith("WITH_EDITOR&&")
    says_ship = ("UE_BUILD_SHIPPING" in c and not says_not_ship)
    if "||" in c:
        return False
    return says_ship if negated else says_not_ship


def scan_file(path: str, what=WRITERS):
    """Yields (line number, text, wrapped) for every file writer in path."""
    stack = []  # each: [cond, in_else]
    with open(path, encoding="utf-8", errors="replace") as f:
        for n, line in enumerate(f, 1):
            m = COND.match(line)
            if m:
                kw, rest = m.group(1), m.group(2).split("//")[0].strip()
                if kw in ("if", "ifdef", "ifndef"):
                    stack.append([rest if kw != "ifndef" else "!" + rest, False])
                elif kw in ("elif", "else") and stack:
                    stack[-1] = [stack[-1][0], True] if kw == "else" else [rest, False]
                elif kw == "endif" and stack:
                    stack.pop()
                continue
            if what.search(line) and not line.strip().startswith("//"):
                wrapped = any(dev_only(c, neg) for c, neg in stack)
                yield n, line.strip(), wrapped


def gate_source() -> int:
    bad = 0
    for d, _, files in os.walk(SRC):
        if os.sep + "Tests" in d or "LastGodEditor" in d:
            continue
        for fn in sorted(files):
            if not fn.endswith((".cpp", ".h")):
                continue
            for n, text, wrapped in scan_file(os.path.join(d, fn)):
                rel = os.path.relpath(os.path.join(d, fn), ROOT)
                if wrapped:
                    print(f"ok    {rel}:{n} (compiled out of Shipping)")
                elif fn in ALLOW:
                    print(f"ok    {rel}:{n} (allowed: {ALLOW[fn]})")
                elif fn in ALLOW_ONLY and ALLOW_ONLY[fn][0] in text:
                    print(f"ok    {rel}:{n} (allowed: {ALLOW_ONLY[fn][1]})")
                else:
                    print(f"FAIL  {rel}:{n} writes a file in Shipping: {text[:110]}")
                    bad += 1
            for n, text, wrapped in scan_file(os.path.join(d, fn), LAUNCH_LINE):
                if fn == LAUNCH_LINE_HOME and wrapped:
                    continue
                print(f"FAIL  {os.path.relpath(os.path.join(d, fn), ROOT)}:{n} reads the engine's command line (use LGLaunch::Line): {text[:110]}")
                bad += 1
    print(f"shipping strip (source): {'FAIL, ' + str(bad) + ' writer(s) reach Shipping' if bad else 'pass'}")
    return 1 if bad else 0


def gate_binary(paths) -> int:
    """Searches the raw bytes in every encoding a TCHAR literal can take: UTF-8, UTF-16LE (Android) and UTF-32LE (Apple)."""
    bad = 0
    for p in paths:
        data = open(p, "rb").read()
        hits = sorted({s for s in TEST_STRINGS if any(s.encode(e) in data for e in ("utf-8", "utf-16-le", "utf-32-le"))})
        print(f"{'FAIL' if hits else 'ok  '}  {p}: {', '.join(hits) if hits else 'no test strings'}")
        bad += bool(hits)
    return 1 if bad else 0


def gate_size(path: str) -> int:
    ext = os.path.splitext(path)[1].lower()
    size = os.path.getsize(path)
    cap = BUDGET.get(ext)
    if cap is None:
        print(f"no budget for {ext}")
        return 1
    ok = size <= cap
    print(f"{'ok  ' if ok else 'FAIL'}  {path}: {size / 1e6:.0f} MB (budget {cap / 1e6:.0f} MB)")
    return 0 if ok else 1


def gate_symbols(path: str) -> int:
    """A stripped ELF has no .debug_* sections and no .symtab; a stripped Mach-O has no DWARF and few local symbols."""
    head = open(path, "rb").read(4)
    if head == b"\x7fELF":
        import glob
        tools = sorted(glob.glob(os.path.expanduser("~/Library/Android/sdk/ndk/*/toolchains/llvm/prebuilt/*/bin/llvm-readelf")))
        out = subprocess.run([tools[-1] if tools else "readelf", "-S", path], capture_output=True, text=True).stdout
        bad = [s for s in (".debug_info", ".debug_line", ".symtab") if s in out]
    else:
        out = subprocess.run(["otool", "-l", path], capture_output=True, text=True).stdout
        bad = ["__DWARF"] if "__DWARF" in out else []
        nm = subprocess.run(["nm", "-a", path], capture_output=True, text=True).stdout.splitlines()
        local = sum(1 for l in nm if re.search(r" [tdbs] ", l))
        if local > 5000:
            bad.append(f"{local} local symbols")
    print(f"{'FAIL' if bad else 'ok  '}  {path}: {', '.join(bad) if bad else 'stripped'}")
    return 1 if bad else 0


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(2)
    cmd, args = sys.argv[1], sys.argv[2:]
    if cmd == "source":
        sys.exit(gate_source())
    if cmd == "binary":
        sys.exit(gate_binary(args))
    if cmd == "size":
        sys.exit(max(gate_size(a) for a in args))
    if cmd == "symbols":
        sys.exit(max(gate_symbols(a) for a in args))
    print(__doc__)
    sys.exit(2)
