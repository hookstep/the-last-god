#!/usr/bin/env python3
# Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
"""Puts the game's own phone rules into the list of rules that your Unreal Engine brings along.

  python3 Tools/merge_phone_rules.py <engine folder>              the folder that holds "Engine" (or set LG_UE_DIR)
  python3 Tools/merge_phone_rules.py <engine folder> --out FILE   writes FILE. Without it: LastGod/Config/Android/AndroidDeviceProfiles.ini

Unreal looks at a phone's graphics chip and memory and takes the first rule that fits. The engine's own rules are Epic's text,
so they are not in this repository. LastGod/Config/DefaultDeviceProfiles.ini holds only ours, and lines that say where each of
them belongs in the engine's list:

  ;@before NAME [n]   the rules below go in front of the engine's rule for the profile NAME (the n-th one, when there are more)
  ;@take NAME         the engine's rule for NAME moves here
  ;@drop NAME         the engine's rule for NAME is left out
  ;@end               the rules below go behind the engine's last one

The file this writes has the whole list. Unreal reads it after DefaultDeviceProfiles.ini when it runs on Android. Git ignores it:
please do not send it in, because most of it is Epic's. Run this again when a rule or your engine changes.
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OURS = os.path.join(ROOT, "LastGod", "Config", "DefaultDeviceProfiles.ini")
TARGET = os.path.join(ROOT, "LastGod", "Config", "Android", "AndroidDeviceProfiles.ini")
SECTION = "[/Script/AndroidDeviceProfileSelector.AndroidDeviceProfileMatchingRules]"
RULE = re.compile(r'^[+.]?MatchProfile=\(Profile="([^"]+)"')


class Wrong(Exception):
    pass


def section(text):
    """the lines of the rules' section"""
    lines, inside = [], False
    for line in text.replace("\r\n", "\n").split("\n"):
        line = line.strip()
        if line.startswith("["):
            inside = line == SECTION
        elif inside and line:
            lines.append(line)
    return lines


def engine_rules(text):
    """[(profile, rule)] in the engine's order"""
    found = []
    for line in section(text):
        m = RULE.match(line)
        if m:
            found.append((m.group(1), "+" + line.lstrip("+.")))
    if not found:
        raise Wrong("the engine's file has no phone rules")
    return found


def merge(ours, engine):
    """the whole list, from the two files' texts"""
    rules = engine_rules(engine)

    def place(name, n=1):
        at = [i for i, (profile, _) in enumerate(rules) if profile == name]
        if len(at) < n:
            raise Wrong("your engine has no rule for %s%s: look at the lines that begin with ;@ in %s" % (name, " number %d" % n if n > 1 else "", os.path.relpath(OURS, ROOT)))
        return at[n - 1]

    before, gone, spot = {}, set(), None
    for line in section(ours):
        words = line[2:].split() if line.startswith(";@") else []
        if words[:1] == ["before"] and len(words) in (2, 3):
            spot = place(words[1], int(words[2]) if len(words) == 3 else 1)
        elif words == ["end"]:
            spot = len(rules)
        elif words[:1] == ["take"] and len(words) == 2 and spot is not None:
            i = place(words[1])
            gone.add(i)
            before.setdefault(spot, []).append(rules[i][1])
        elif words[:1] == ["drop"] and len(words) == 2:
            gone.add(place(words[1]))
        elif words:
            raise Wrong("not understood: " + line)
        elif RULE.match(line):
            if spot is None:
                raise Wrong("a rule stands before the first ;@ line: " + line[:80])
            before.setdefault(spot, []).append(line)
    whole = []
    for i in range(len(rules) + 1):
        whole += before.get(i, [])
        if i < len(rules) and i not in gone:
            whole.append(rules[i][1])
    return whole


def main(args):
    out, folder = TARGET, os.environ.get("LG_UE_DIR", "")
    if "--out" in args:
        i = args.index("--out")
        if i + 1 == len(args):
            sys.exit(__doc__)
        out = args[i + 1]
        del args[i:i + 2]
    if len(args) > 1 or (args and args[0].startswith("-")):
        sys.exit(__doc__)
    if args:
        folder = args[0]
    if not folder:
        sys.exit(__doc__)
    path = os.path.join(folder, "Engine", "Config", "BaseDeviceProfiles.ini")
    if not os.path.isfile(path):
        sys.exit("no Unreal Engine there: " + path + " is missing")
    with open(path, encoding="utf-8-sig") as f:
        engine = f.read()
    with open(OURS, encoding="utf-8") as f:
        ours = f.read()
    try:
        whole = merge(ours, engine)
    except Wrong as e:
        sys.exit(str(e))
    with open(out, "w", encoding="utf-8", newline="\n") as f:
        f.write("; Written by Tools/merge_phone_rules.py from your engine's rules and ours. Do not send this file in.\n")
        f.write(SECTION + "\n!MatchProfile=ClearArray\n" + "\n".join(whole) + "\n")
    print("%d rules, written to %s" % (len(whole), out))


if __name__ == "__main__":
    main(sys.argv[1:])
