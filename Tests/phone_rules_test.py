#!/usr/bin/env python3
# Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
"""Tools/merge_phone_rules.py, tried on a small made-up engine list, and the ;@ lines of our own settings file. No engine needed."""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "Tools"))
sys.dont_write_bytecode = True
import merge_phone_rules as M  # noqa: E402

checks, failed = 0, 0


def check(ok, what):
    global checks, failed
    checks += 1
    if not ok:
        failed += 1
        print("  FAIL " + what)


def ini(*lines):
    return "[Other]\n+MatchProfile=(Profile=\"NotARule\")\n" + M.SECTION + "\n" + "\n".join(lines) + "\n[Next]\n+MatchProfile=(Profile=\"NorThis\")\n"


def rule(name, why=""):
    return '+MatchProfile=(Profile="%s",Match=(%s))' % (name, why)


def names(rules):
    return " ".join(re.search(r'Profile="([^"]+)"', r).group(1) for r in rules)


ENGINE = ini("; a note", rule("A"), rule("B", "first"), rule("C"), rule("B", "second"), rule("D"))


def refused(ours, engine=ENGINE):
    try:
        M.merge(ours, engine)
    except M.Wrong:
        return True
    return False


check(names(M.merge(ini(), ENGINE)) == "A B C B D", "without rules of our own the engine's list stays as it is")
check(names(M.merge(ini(";@before C", "; why", rule("X"), rule("Y"), ";@end", rule("Z")), ENGINE)) == "A B X Y C B D Z", "before a rule, and behind the last one")
check(names(M.merge(ini(";@before B 2", rule("X")), ENGINE)) == "A B C X B D", "the second rule of the same name")
check(names(M.merge(ini(";@before A", ";@take D", rule("X")), ENGINE)) == "D X A B C B", "a rule of the engine moves, once")
check(names(M.merge(ini(";@drop C"), ENGINE)) == "A B B D", "a rule of the engine is left out")
check(refused(ini(";@before Q", rule("X"))) and refused(ini(";@take Q")) and refused(ini(";@before B 3", rule("X"))), "a name the engine does not have stops it")
check(refused(ini(rule("X"))) and refused(ini(";@befor A", rule("X"))) and refused(ini(";@take A")), "a rule without a place, a word it does not know")
check(refused(ini(), "[Other]\nnothing=1\n"), "an engine file without rules")

with open(M.OURS, encoding="utf-8") as f:
    text = f.read()
own = [m.group(1) for m in map(M.RULE.match, M.section(text)) if m]
declared = re.findall(r"^\+DeviceProfileNameAndTypes=(\w+),Android$", text, re.M)
marks = [line.split() for line in M.section(text) if line.startswith(";@")]
check(len(own) >= 10 and set(own) <= set(declared), "every rule here is for a profile of our own, the engine's are not copied")
check(set(own) == set(declared), "and each of our profiles has a rule")
check("ClearArray" not in "\n".join(M.section(text)), "our file alone never empties the engine's list")
# (an engine list made of the names our lines ask for: every place is found and none of our rules is lost)
wanted = []
for m in marks:
    if m[0] == ";@before":
        need = int(m[2]) if len(m) == 3 else 1
        wanted += [m[1]] * (need - wanted.count(m[1]))
    elif m[0] in (";@take", ";@drop") and m[1] not in wanted:
        wanted.append(m[1])
whole = M.merge(text, ini(*[rule(n) for n in wanted]))
check(sum(1 for r in whole if r in M.section(text)) == len(own), "each of our rules is in the merged list once")

print("phone rules: %d checks, %d failed" % (checks, failed))
sys.exit(1 if failed else 0)
