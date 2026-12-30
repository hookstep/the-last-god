#!/usr/bin/env python3
# Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
"""Keeps this repository what it is meant to be: code without the art, without anybody's private things. No engine needed.

  python3 Tools/check_public_tree.py             returns 1 and says why when something is wrong
  python3 Tools/check_public_tree.py --missing   lists the files that comments name and that are not here (never a failure)

What it checks:
  - no art, no built file and no key: the only binary files are the ones listed in BINARIES
  - our own source files begin with the licence note, and the third-party plugin's files do not
  - every #include "LG..." finds its file
  - every JSON file can be read
  - every link from one document to a file finds its file
  - no home folder, home network address or key that looks real stands in a text file
"""
import json
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PLUGIN = "LastGod/Plugins/KawaiiPhysics/"
BINARIES = {PLUGIN + "Resources/Icon128.png", "LastGod/Content/Data/Fonts/Mukta-SemiBold.ttf"}
# the moving pictures of the README
CLIPS = {"docs/media/%s.webp" % n for n in ("mardun", "raid", "hammer")}
# the pictures of the sandbox, made in it: boxes, balls and a grey floor
SANDBOX_PICTURES = {"docs/media/sandbox.jpg"}
NEVER = (".uasset", ".umap", ".wav", ".mp3", ".ogg", ".mp4", ".mov", ".fbx", ".blend", ".obj", ".psd", ".jpg", ".jpeg", ".png", ".tga", ".exr",
         ".a", ".o", ".so", ".dll", ".dylib", ".lib", ".aab", ".apk", ".ipa", ".keystore", ".jks", ".p8", ".p12", ".pem", ".mobileprovision")
SOURCE = (".h", ".cpp", ".mm", ".cs", ".py", ".sh", ".ini", ".xml")
NOTE = "SPDX-License-Identifier: MPL-2.0"
PRIVATE = (
    ("a home folder", re.compile(r"/(?:Users|home)/(?!Shared\b)[A-Za-z][\w.-]*/")),
    ("a home network address", re.compile(r"\b(?:192\.168|10\.\d{1,3})\.\d{1,3}\.\d{1,3}\b")),
    ("a private key", re.compile(r"-----BEGIN [A-Z ]*PRIVATE KEY-----")),
    ("a Google key", re.compile(r"\bAIza[\w-]{35}\b")),
    ("a GitHub token", re.compile(r"\bgh[pousr]_\w{36,}\b")),
    ("an Amazon key", re.compile(r"\bAKIA[0-9A-Z]{16}\b")),
)
# files a comment may name: a path with one of the project's own folders in front
NAMED = re.compile(r"\b((?:Scripts|Tools|Tests|Docs|Server|SourceAssets|Content/Data)/[\w./-]*\w\.(?:py|sh|mjs|cpp|h|md|json|csv|txt|jsonl))\b")


def files():
    """what git knows here, or every file when this is not a git folder"""
    r = subprocess.run(["git", "-C", ROOT, "ls-files", "-co", "--exclude-standard", "-z"], capture_output=True, text=True)
    if r.returncode == 0 and r.stdout:
        return sorted(p for p in r.stdout.split("\0") if p and os.path.isfile(os.path.join(ROOT, p)))
    found = []
    for folder, _, names in os.walk(ROOT):
        if ".git" not in folder.split(os.sep):
            found += [os.path.relpath(os.path.join(folder, n), ROOT) for n in names]
    return sorted(found)


def main():
    every = files()
    here = set(every)
    texts, wrong = {}, []
    for p in every:
        if p in SANDBOX_PICTURES:
            continue
        with open(os.path.join(ROOT, p), "rb") as f:
            raw = f.read()
        if p in BINARIES | CLIPS or (p.startswith("Tests/saves/") and p.endswith(".sav")):
            continue
        if p.lower().endswith(NEVER):
            wrong.append(p + ": art, a built file or a key does not belong here")
            continue
        try:
            texts[p] = raw.decode("utf-8-sig")
        except UnicodeDecodeError:
            wrong.append(p + ": not a text file")

    if "--missing" in sys.argv[1:]:
        lost = {}
        for p, t in texts.items():
            if p.startswith("docs/"):
                continue
            for name in set(NAMED.findall(t)):
                if name not in here and "LastGod/" + name not in here:
                    lost.setdefault(p, []).append(name)
        for p in sorted(lost):
            print(p + ": " + ", ".join(sorted(lost[p])))
        print("%d files name %d files that are not here" % (len(lost), len({n for v in lost.values() for n in v})))
        return 0

    headers = {os.path.basename(p) for p in every if p.endswith(".h")}
    for p, t in texts.items():
        if p.endswith(SOURCE) and not p.startswith("Tests/saves/"):
            noted = NOTE in t[:600]
            if p.startswith(PLUGIN) and noted:
                wrong.append(p + ": the plugin keeps its own licence, not ours")
            if not p.startswith(PLUGIN) and not noted:
                wrong.append(p + ": the licence note is missing at the top. Copy the four lines from the file next to it")
        if p.endswith((".h", ".cpp", ".mm")) and not p.startswith((PLUGIN, "Tests/saves/")):
            for name in re.findall(r'^\s*#include "(?:LGCore/)?(LG\w+\.h)"', t, re.M):
                if name not in headers:
                    wrong.append(p + ": includes " + name + ", which is not here")
        if p.endswith(".json"):
            try:
                json.loads(t)
            except ValueError as e:
                wrong.append(p + ": " + str(e))
        if p.endswith(".md") and not p.startswith(PLUGIN):
            for link in re.findall(r'\]\(([^)\s]+)\)|(?:src|href)="([^"]+)"', t):
                link = (link[0] or link[1]).split("#")[0]
                if not link or re.match(r"[a-z]+:", link):
                    continue
                if not os.path.exists(os.path.join(ROOT, os.path.dirname(p), link)):
                    wrong.append(p + ": the link to " + link + " finds nothing")
        for what, rx in PRIVATE:
            m = rx.search(t)
            if m:
                wrong.append("%s:%d: %s" % (p, t.count("\n", 0, m.start()) + 1, what))

    for w in wrong:
        print("FAIL " + w)
    print("%d files looked at, %d things wrong" % (len(every), len(wrong)))
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())
