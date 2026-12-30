#!/usr/bin/env python3
# Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
"""Builds the rules of the game and runs their tests. You need Python 3 and a C++ compiler, and no Unreal Engine.

  python3 try.py fight              five foes round one hero, printed as text ("fight story" and "fight godslayer" too)
  python3 try.py combo              what a few presses of a button become: the moves and when each one hits
  python3 try.py fights             hundreds of whole fights played by three kinds of player, as a table of who wins
  python3 try.py                    every test
  python3 try.py FoeStrings Pit     only Tests/LGFoeStringsTests.cpp and Tests/LGPitTests.cpp
  python3 try.py --python           only the checks written in Python
  python3 try.py --list             the names of all tests
  python3 try.py --clean            forget what was built before, then go on

On Windows write "py try.py" where it says "python3 try.py" here.

The first run builds everything. After that only what you changed is built again, so a second run takes seconds.
What it builds lies in your system's temporary folder, never in this repository.

Settings, as environment variables:
  CXX=g++         another compiler (without it: clang++, else g++, else c++)
  JOBS=4          how many files are compiled at one time (without it: one for each processor)
  LG_UE_DIR=...   a folder with Unreal Engine 5.8, the one that holds "Engine". The tests of the phone rules then read the
                  engine's own rules too. Without it they leave those checks out

It returns 0 only when everything passed.
"""
import hashlib
import os
import re
import shlex
import shutil
import stat
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.abspath(__file__))
PUBLIC = "LastGod/Source/LastGod/Public"
RULES = "LastGod/Source/LastGod/Private/LGCore"
WINDOWS = os.name == "nt"
EXE = ".exe" if WINDOWS else ""

# tests that are compiled or started in a way of their own
OPTIONS = {"FoeFight": ["-O2"]}
ARGUMENTS = {"FoeFight": ["100"]}  # how many fights are played for each kind of foe
# the examples, and the rule files that each of them needs
EXAMPLES = {"fight": ("FiveFoes", ("LGDifficulty.cpp", "LGFoeBrain.cpp")),
            "combo": ("Combo", ("LGComboCore.cpp", "LGMovePath.cpp", "LGMoveTable.cpp"))}
# the checks in Python: every Tests/*_test.py, given the repository's folder, and these
MORE_PYTHON = [("Tests/relocation_audit.py", [ROOT]), ("Tools/shipping_strip_gate.py", ["source"]), ("Tools/check_public_tree.py", [])]

NO_COMPILER = """
No C++ compiler was found. Install one, open a new terminal and run this again:

  macOS             xcode-select --install
  Ubuntu, Debian    sudo apt install clang
  Fedora            sudo dnf install clang
  Arch              sudo pacman -S clang
  Windows           winget install BrechtSanders.WinLibs.POSIX.UCRT

If you have one in an unusual place, name it:  CXX=/path/to/clang++ python3 try.py
"""


def say(text=""):
    print(text, flush=True)


def run(command, **more):
    return subprocess.run(command, cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, **more)


def words(raw):
    return raw.decode("utf-8", "replace").replace("\r\n", "\n")


# ---------------- the compiler ----------------
def candidates():
    named = os.environ.get("CXX", "").strip()
    if named:
        if shutil.which(named) or os.path.isfile(named):
            return [[named]]
        return [shlex.split(named, posix=not WINDOWS)]
    found = [shutil.which(n) for n in ("clang++", "g++", "c++")]
    if WINDOWS:
        # the usual places that are often not in the path
        for base in (os.environ.get("ProgramFiles", r"C:\Program Files"),):
            found.append(os.path.join(base, "LLVM", "bin", "clang++.exe"))
        for folder in ("ucrt64", "mingw64", "clang64"):
            found += [os.path.join(r"C:\msys64", folder, "bin", n) for n in ("g++.exe", "clang++.exe")]
    return [[f] for f in found if f and os.path.isfile(f)]


class Compiler:
    def __init__(self, command):
        self.command = command
        self.name = words(run(command + ["--version"]).stdout).split("\n")[0].strip()
        self.flags = ["-std=c++17", "-O1", "-Wall", "-Wextra"]
        self.link = []
        target = words(run(command + ["-dumpmachine"]).stdout).strip()
        if "msvc" in target:
            self.flags += ["-D_CRT_SECURE_NO_WARNINGS", "-D_USE_MATH_DEFINES"]
            self.link = ["-Wl,/STACK:8388608"]  # as much room as a program has on a Mac or on Linux
        elif WINDOWS or "mingw" in target:
            self.flags += ["-Wa,-mbig-obj"] if "clang" not in self.name else []
            self.link = ["-static", "-Wl,--stack,8388608"]


def find_compiler(folder):
    """the first one that really builds a program (a new Mac has a clang++ that only asks you to install it)"""
    trial, last = os.path.join(folder, "trial.cpp"), ""
    with open(trial, "w", encoding="utf-8") as f:
        f.write("#include <string>\nint main() { std::string S(\"ok\"); return S.size() == 2 ? 0 : 1; }\n")
    for command in candidates():
        try:
            c = Compiler(command)
            r = run(c.command + c.flags + [trial, "-o", os.path.join(folder, "trial" + EXE)] + c.link)
        except OSError as e:
            last = str(e)
            continue
        if r.returncode == 0:
            return c
        last = " ".join(command) + " could not build a small program:\n" + words(r.stdout)[-1500:]
    if last:
        say(last)
    sys.exit(NO_COMPILER)


# ---------------- building only what changed ----------------
def written(path):
    try:
        return os.stat(path).st_mtime_ns
    except OSError:
        return -1


def parts(note):
    """the files a compiler says it read (its .d file)"""
    try:
        with open(note, encoding="utf-8", errors="surrogateescape") as f:
            text = f.read().replace("\\\r\n", " ").replace("\\\n", " ")
    except OSError:
        return None
    text = text.split(": ", 1)[-1]
    return [p.replace("\\ ", " ") for p in re.findall(r"(?:\\ |[^\s])+", text)]


def fresh(target, command, more=()):
    made = written(target)
    if made < 0:
        return False
    try:
        with open(target + ".how", encoding="utf-8") as f:
            if f.read() != "\n".join(command):
                return False
    except OSError:
        return False
    read = parts(target + ".d")
    if read is None:
        return False
    return all(0 <= written(os.path.join(ROOT, p)) <= made for p in read) and all(written(p) <= made for p in more)


def build(target, command, more=(), warnings=say):
    """returns "" when target is there and up to date, else what the compiler said"""
    if fresh(target, command, more):
        return ""
    for old in (target, target + ".how"):
        if os.path.exists(old):
            os.remove(old)
    r = run(command)
    if r.returncode != 0 or not os.path.isfile(target):
        return words(r.stdout) or "the compiler ended with %d and said nothing" % r.returncode
    if r.stdout.strip():
        warnings(words(r.stdout).rstrip())
    with open(target + ".how", "w", encoding="utf-8") as f:
        f.write("\n".join(command))
    return ""


class Bench:
    """a folder with everything that was built with one compiler for this copy of the repository"""

    def __init__(self, clean):
        who = hashlib.sha1((ROOT + str(getattr(os, "getuid", lambda: "")())).encode("utf-8", "surrogateescape")).hexdigest()[:10]
        base = os.path.join(tempfile.gettempdir(), "lastgod-" + who)
        if clean and os.path.isdir(base):
            shutil.rmtree(base)
        os.makedirs(base, mode=0o700, exist_ok=True)
        if hasattr(os, "getuid"):  # the temp folder is shared on Linux: build only in a folder that is really ours
            seen = os.lstat(base)
            if not stat.S_ISDIR(seen.st_mode) or seen.st_uid != os.getuid() or seen.st_mode & 0o022:
                sys.exit("Not used: " + base + " belongs to somebody else or others may write to it. Please remove it and try again.")
        self.cxx = find_compiler(base)
        self.folder = os.path.join(base, hashlib.sha1(" ".join(self.cxx.command + [self.cxx.name]).encode("utf-8", "surrogateescape")).hexdigest()[:10])
        os.makedirs(self.folder, exist_ok=True)
        self.jobs = max(1, int(os.environ.get("JOBS") or os.cpu_count() or 2))
        self.objects = []

    def path(self, name):
        return os.path.join(self.folder, name)

    def many(self, work, things):
        with ThreadPoolExecutor(self.jobs) as pool:
            return list(pool.map(work, things))

    def rules(self, files=()):
        files = files or sorted(f for f in os.listdir(os.path.join(ROOT, RULES)) if f.endswith(".cpp"))
        targets = [self.path(f[:-4] + ".o") for f in files]

        def one(pair):
            f, target = pair
            return build(target, self.cxx.command + self.cxx.flags + ["-I" + PUBLIC, "-MMD", "-MF", target + ".d", "-c", RULES + "/" + f, "-o", target])

        wrong = [(f, w) for f, w in zip(files, self.many(one, list(zip(files, targets)))) if w]
        if wrong:
            for f, w in wrong[:5]:
                say("%s/%s does not compile:\n%s" % (RULES, f, w[-3000:]))
            say("%d of the rule files do not compile, so nothing was tested." % len(wrong))
            sys.exit(1)
        self.objects = targets

    def program(self, name, source, options=(), warnings=say):
        target = self.path(name + EXE)
        command = self.cxx.command + self.cxx.flags + list(options) + ["-I" + PUBLIC, "-ITests", "-MMD", "-MF", target + ".d", source]
        return target, build(target, command + self.objects + ["-o", target] + self.cxx.link, self.objects, warnings)


# ---------------- the tests ----------------
def every_test():
    return sorted(f[2:-len("Tests.cpp")] for f in os.listdir(os.path.join(ROOT, "Tests")) if re.fullmatch(r"LG\w+Tests\.cpp", f))


def show_failure(name, text, log):
    say("FAILED        " + name)
    lines = [l for l in text.split("\n") if "fail" in l.lower()] or text.strip().split("\n")[-20:]
    for l in lines[:20]:
        say("              " + l.strip())
    say("              everything it said: " + log)


def phone_rules(bench):
    """with an engine folder: its phone rules and ours in one list, for the tests that read them (LG_PHONE_RULES)"""
    env, engine, tool = dict(os.environ), os.environ.get("LG_UE_DIR"), "Tools/merge_phone_rules.py"
    if engine and os.path.isfile(os.path.join(ROOT, tool)):
        joined = bench.path("phone-rules.ini")
        r = run([sys.executable, tool, engine, "--out", joined])
        if r.returncode != 0:
            sys.exit("The phone rules of LG_UE_DIR could not be read:\n" + words(r.stdout))
        env["LG_PHONE_RULES"] = joined
    return env


def run_tests(bench, names, chosen):
    say("Building the rules and %d %s with %s ..." % (len(names), "test" if len(names) == 1 else "tests", bench.cxx.name))
    bench.rules()
    env = phone_rules(bench)

    def one(name):
        log, notes = bench.path(name + ".log"), []
        program, wrong = bench.program(name, "Tests/LG%sTests.cpp" % name, OPTIONS.get(name, ()), notes.append)
        if notes:
            with open(bench.path(name + ".warnings.log"), "w", encoding="utf-8") as f:
                f.write("\n".join(notes))
            if chosen:
                say("              Tests/LG%sTests.cpp has compiler warnings: %s" % (name, bench.path(name + ".warnings.log")))
        if wrong:
            text, state = wrong, "BUILD"
        else:
            arguments = [ROOT.replace("\\", "/")] + ARGUMENTS.get(name, [])
            if name == "TierRules" and os.environ.get("LG_UE_DIR"):
                arguments.append(os.environ["LG_UE_DIR"] + "/Engine/Config/BaseDeviceProfiles.ini")
            r = run([program] + arguments, env=env)
            text, state = words(r.stdout), "ok" if r.returncode == 0 else "FAILED"
            if r.returncode not in (0, 1):
                text += "\nfailed: the program ended with %d" % r.returncode
        with open(log, "w", encoding="utf-8") as f:
            f.write(text)
        return name, state, text, log

    passed, failed = 0, []
    with ThreadPoolExecutor(bench.jobs) as pool:
        for name, state, text, log in pool.map(one, names):
            if state == "ok":
                passed += 1
                say("ok            %s: %s" % (name, (text.strip().split("\n") or [""])[-1]))
                continue
            failed.append(name)
            if state == "BUILD":
                say("BUILD FAILED  %s\n%s" % (name, "\n".join(text.split("\n")[:20])))
            else:
                show_failure(name, text, log)
    return passed, failed


def whole_fights(bench):
    """Tests/LGFoeFightTests.cpp plays them. Here is what it prints before its checks: the table"""
    say("Building the rules with %s. Then more than ten thousand fights, that takes a moment ..." % bench.cxx.name)
    bench.rules()
    program, wrong = bench.program("FoeFight", "Tests/LGFoeFightTests.cpp", OPTIONS["FoeFight"])
    if wrong:
        sys.exit("Tests/LGFoeFightTests.cpp does not compile:\n" + wrong)
    r = run([program, ROOT.replace("\\", "/")] + ARGUMENTS["FoeFight"])
    say(words(r.stdout).rstrip())
    return r.returncode


def run_python(folder):
    passed, failed = 0, []
    own = sorted(f for f in os.listdir(os.path.join(ROOT, "Tests")) if f.endswith("_test.py"))
    for script, arguments in [("Tests/" + f, [ROOT]) for f in own] + MORE_PYTHON:
        name = os.path.basename(script)
        r = run([sys.executable, script] + arguments, env=dict(os.environ, PYTHONUTF8="1", PYTHONDONTWRITEBYTECODE="1"))
        if r.returncode == 0:
            passed += 1
            say("ok            " + name)
        else:
            failed.append(name)
            log = os.path.join(folder, name + ".log")
            with open(log, "wb") as f:
                f.write(r.stdout)
            show_failure(name, words(r.stdout), log)
    return passed, failed


def main():
    wanted = sys.argv[1:]
    if "-h" in wanted or "--help" in wanted:
        say(__doc__)
        return 0
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(errors="replace")
    clean = "--clean" in wanted
    wanted = [w for w in wanted if w != "--clean"]
    tests = every_test()
    if wanted == ["--list"]:
        say("\n".join(tests))
        return 0
    if wanted[:1] == ["fight"] and wanted[1:] not in ([], ["story"], ["warrior"], ["godslayer"]):
        say("python3 try.py fight, or with one of these behind it: story, warrior, godslayer")
        return 2
    if wanted[:1] == ["combo"] and not re.fullmatch(r"[LHlh]*", "".join(wanted[1:])):
        say("python3 try.py combo LLH: L is the light button, H the heavy one")
        return 2
    if wanted[:1] and wanted[0] in EXAMPLES:
        name, files = EXAMPLES[wanted[0]]
        bench = Bench(clean)
        # (it needs two or three of the rule files only, so it is there in seconds)
        bench.rules(files)
        program, wrong = bench.program(name, "Examples/" + name + ".cpp")
        if wrong:
            sys.exit("Examples/%s.cpp does not compile:\n%s" % (name, wrong))
        r = run([program] + wanted[1:])
        say(words(r.stdout).rstrip())
        return r.returncode
    if wanted == ["fights"]:
        return whole_fights(Bench(clean))

    only_python = wanted == ["--python"]
    names = []
    for w in [] if only_python else wanted:
        plain = re.sub(r"^LG|\.cpp$", "", os.path.basename(w))
        plain = re.sub(r"Tests$", "", plain)
        same = [t for t in tests if t.lower() == plain.lower()]
        if not same:
            near = [t for t in tests if plain.lower() in t.lower()]
            say("There is no test Tests/LG%sTests.cpp.%s" % (plain, " Did you mean " + ", ".join(near) + "?" if near else " All names: python3 try.py --list"))
            return 2
        names += same

    began, passed, failed = time.time(), 0, []
    folder = tempfile.gettempdir()
    if not only_python:
        bench = Bench(clean)
        folder = bench.folder
        passed, failed = run_tests(bench, names or tests, bool(names))
    if not names:
        p, f = run_python(folder)
        passed, failed = passed + p, failed + f
    took = int(time.time() - began)
    say()
    say("%d passed, %s   (%d min %02d s)" % (passed, "failed: " + " ".join(failed) if failed else "none failed", took // 60, took % 60))
    return 1 if failed else 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except KeyboardInterrupt:
        sys.exit("\nstopped")
