#!/usr/bin/env python3
# Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
"""name_border_test.py [<ue5 folder>]: no rule is handed the raw text of a name.

An FName compares without regard to case, but its text in a packaged game is the first spelling that anybody gave the name
("Wave" for our "wave"), while the engine-free rules (LGCore) compare letter by letter. The editor keeps every spelling, so a
rule that is asked with FName::ToString() works at a desk and silently does nothing on a phone. So
every such word goes through LG::RuleWord or LG::RuleWordUpper (LGRuleName.h). This scan reads the
game's code for the text of a name (ToString(), GetName(), a map's or a cut's name) that is turned into the rules' kind of
text, or compared letter by letter, in one step or by way of a variable, and fails on each that is not in SAFE below.

Mended how? Hand over LG::RuleWord(Name) and write the rule's own word in small letters (RuleWordUpper: in capitals). Is the
rule's word written in both? Then compare with LGCore::SameWord inside the rule, add the rule to SAFE and to
Tests/LGRuleWordTests.cpp, which asks each of them in several spellings."""
import pathlib, re, sys

# what may be handed the raw text, and why
SAFE = {
    # rules that take any spelling themselves (LGRuleWordTests.cpp asks each of them in several)
    "ButtonFor": "any spelling", "TapIsHeavy": "any spelling", "DiscShowsAction": "any spelling", "IsInteract": "any spelling", "BodyFor": "any spelling", "Recommend": "any spelling",
    "SeeKind": "any spelling", "SeeSoft": "any spelling", "SolidSoft": "any spelling", "SolidThing": "any spelling", "IsDoorArch": "any spelling", "IsGround": "any spelling", "OwnBoxes": "any spelling", "KindOf": "any spelling", "IsSnowMound": "any spelling", "BlocksBodies": "any spelling", "SoftOccluder": "any spelling", "SkipKey": "any spelling",
    "HelmEyesFor": "any spelling", "HelmEyesUnder": "any spelling",
    "ChapterOfMap": "any spelling", "PartOf": "any spelling",
    # not a word of ours
    "LGKeyNames.cpp:Out": "a key's name as it is shown, a text and no name",
    "LGData.cpp:Fields": "the row's columns: a map that does not regard case (LGMoveTable.h)",
    "LGData.cpp:Id": "the move's id, given its own spelling back from the CSV just above",
    "LGMardunRuntime.cpp:Frame": "what the feet's probe writes into its log line",
    "LGDarshanRuntime.cpp:ResultJson": "the device's own words, written into a test's result",
    "LastGod.cpp:bVulkan": "the renderer's name is a text of the engine, no FName",
}
HERE = pathlib.Path(__file__).resolve()
NAME = re.compile(r"\.\s*ToString\s*\(\s*\)|(?:->|\.)\s*Get(?:Name|FName|MapName|CutName|PlainNameString|FNameString)\s*\(\s*\)|\bGetNameSafe\s*\(")
TURNS = re.compile(r"\b(?:TCHAR_TO_UTF8|TCHAR_TO_ANSI|TCHAR_TO_UTF8_BUF|StringCast\s*<\s*\w+\s*>|ToStd|(?:FTCHARToUTF8|FTCHARToANSI)(?:\s+\w+)?|(?:(?:FCString|FCStringAnsi|FPlatformString|std)\s*::\s*)[Ss]trn?cmp)\s*\(")
SPELLED = re.compile(r"\bRuleWord(?:Upper)?\s*\(|\.\s*To(?:Lower|Upper)\s*\(\s*\)")


def bare(text):
    """the code without its comments, strings emptied; every letter stays at its place"""
    def cut(m):
        s = m[0]
        return s[0] + " " * (len(s) - 2) + s[0] if s[0] in "\"'" else re.sub(r"[^\n]", " ", s)
    return re.sub(r'"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])+\'|//[^\n]*|/\*.*?\*/', cut, text, flags=re.S)


def closing(t, i):
    """the place after the bracket that closes the one at t[i]"""
    d = 0
    for k in range(i, len(t)):
        d += (t[k] in "([{") - (t[k] in ")]}")
        if d == 0: return k + 1
    return len(t)


def asked(t, i):
    """who gets the word that is made at t[i]: the function whose bracket is open there, else the variable it is put into"""
    d, k, stop = 0, i - 1, max(0, i - 1500)
    while k > stop:
        c = t[k]
        if c in ")]}": d += 1
        elif c in "([{":
            if d == 0:
                m = re.search(r"([A-Za-z_]\w*)\s*(?:<[\w\s:]*>)?\s*$", t[max(0, k - 90):k])
                if c == "[" and m: return m[1]
                if c == "(" and m and m[1] not in ("if", "while", "for", "switch", "return", "string", "FString"): return m[1]
                if c != "(": break
            else: d -= 1
        elif c == ";" and d == 0: break
        k -= 1
    m = re.search(r"([A-Za-z_]\w*)\s*(?:\[[^;]*\]\s*)?(?:\+?=(?!=)[^;]*|\(\s*)$", t[k:i], re.S) or re.search(r"([A-Za-z_]\w*)\s*(?:\(|\{)?\s*$", t[max(0, k - 60):i])
    return m[1] if m else "?"


def raw(t, i, word):
    """is this expression, written at t[i], the raw text of a name? Looks one step back when it is a variable"""
    if SPELLED.search(word) or re.search(r"Get\w*Text\s*\(\s*\)\s*\.\s*ToString\s*\(\s*\)\s*$", word): return False   # (words on a screen are a text, not a name)
    if NAME.search(word): return True
    m = re.fullmatch(r"\s*\*?\s*([A-Za-z_]\w*)\s*(?:,.*)?", word, re.S)
    if not m: return False
    before = t[max(0, i - 6000):i]
    f = before.rfind("\n}\n")                                             # (not over the head of its function)
    before = before[f + 1:]
    sets = list(re.finditer(r"\b(?:FString|auto|const\s+FString)\s*&?\s+" + m[1] + r"\s*(?:=|\()|(?<![\w.>])" + m[1] + r"\s*=(?!=)", before))
    if not sets: return False
    s = before[sets[-1].end():]
    e = s.find(";")
    s = s[:e if e >= 0 else None]
    return bool(NAME.search(s)) and not SPELLED.search(s)


def scan(text, file):
    """[(line, who is asked, the code)] of one file's text"""
    t, out = bare(text), []
    for m in TURNS.finditer(t):
        e = closing(t, m.end() - 1)
        word = t[m.end():e - 1]
        parts = [word]
        if re.search(r"cmp\s*\($", m[0]): parts = word.split(",")
        if not any(raw(t, m.start(), p) for p in parts): continue
        who = asked(t, m.start())
        if re.match(r"FTCHARTo\w+\s+\w+", m[0]):                              # (FTCHARToUTF8 Name(...): who reads Name.Get()?)
            v = m[0].rstrip("( ").split()[-1]
            u = re.search(r"\b" + v + r"\s*\.\s*Get\s*\(", t[e:e + 1500])
            who = asked(t, e + u.start()) if u else v
        else:
            v = re.search(r"\bstd\s*::\s*string\s+(\w+)\s*(?:=|\()\s*$", t[max(0, m.start() - 80):m.start()])
            if v:                                                             # (std::string Name = ...: who reads Name?)
                u = [asked(t, e + x.start()) for x in re.finditer(r"\b" + v[1] + r"\b", t[e:e + 2500])]
                bad = [x for x in u if not (x in SAFE or f"{file}:{x}" in SAFE)]
                if u and not bad: continue
                who = bad[0] if bad else v[1]
        if who in SAFE or f"{file}:{who}" in SAFE: continue
        out.append((t.count("\n", 0, m.start()) + 1, who, " ".join(text[m.start():e].split())[:110]))
    for m in re.finditer(r"\bMark(?:Puzzle|Secret)\s*\(", t):                # (the ids that go into a save)
        word = t[m.end():closing(t, m.end() - 1) - 1].split(",")[0]
        if raw(t, m.start(), word): out.append((t.count("\n", 0, m.start()) + 1, "the save", " ".join(text[m.start():closing(t, m.end() - 1)].split())[:110]))
    for m in re.finditer(r"\.\s*Equals\s*\(|ESearchCase\s*::\s*CaseSensitive", t):   # (FString's own way of comparing letter by letter)
        a = t.rfind(";", 0, m.start()) + 1
        s = t[a:t.find(";", m.start()) + 1]
        if m[0].startswith("."): 
            if "IgnoreCase" in s or not re.search(r"\.\s*ToString\s*\(\s*\)\s*$|Get\w*Name\s*\(\s*\)\s*$", t[a:m.start()]): continue
            if re.search(r"Get(?:Text|\w*Text)\s*\(\s*\)\s*\.\s*ToString\s*\(\s*\)\s*$", t[a:m.start()]): continue
        elif not re.search(r"(?<!Text\(\))\.\s*ToString\s*\(\s*\)", s) or re.search(r"\bText\b", s): continue
        out.append((t.count("\n", 0, m.start()) + 1, "a comparison letter by letter", " ".join(s.split())[:110]))
    return out


def selftest():
    bad = {
        "a blow": "void F() { const std::string W = TCHAR_TO_UTF8(*What.ToString()); if (!MF::Lands(W, D)) return; }",
        "straight in": "void F() { int N = FS::Blows(Phase, TCHAR_TO_UTF8(*What.ToString())) - 1; }",
        "over a line's end": "void F() { K = X ? A() : MF::ReachFor(TCHAR_TO_UTF8(\n\t*Foe->GetKindAttack()\n\t.ToString())) + 0.3f; }",
        "by way of a text": "void F() { const FString S = Word.ToString();\n\tMF::Lands(TCHAR_TO_UTF8(*S), D); }",
        "a converter": "void F() { const FTCHARToUTF8 Name(*Key.ToString()); if (Rule(Name.Get())) return; }",
        "a cast": "void F() { Rule(StringCast<ANSICHAR>(*Key.ToString()).Get()); }",
        "letter by letter": "void F() { if (FCString::Strcmp(*Id.ToString(), TEXT(\"HMS\")) == 0) return; }",
        "FString's Equals": "void F() { if (Id.ToString().Equals(TEXT(\"HMS\"))) return; }",
        "the old helper": "void F() { Rule(LG::ToStd(Id)); return Id.ToString(); }".replace("LG::ToStd(Id)", "LG::ToStd(FName(*Id.ToString()))"),
        "a save's id": "void F() { S->MarkPuzzle(Id.ToString(), Seconds, Level); }",
        "an object's name": "void F() { Rule(TCHAR_TO_UTF8(*Mesh->GetName())); }",
    }
    good = {
        "the helper": "void F() { const std::string W = LG::RuleWord(What); MF::Lands(W, D); }",
        "lowered": "void F() { Rule(TCHAR_TO_UTF8(*Name.ToString().ToLower())); }",
        "a rule for any spelling": "void F() { Cue = Db::ButtonFor(TCHAR_TO_UTF8(*W.ToString())); }",
        "a text": "void F(const FString& Where) { Rule(TCHAR_TO_UTF8(*Where)); }",
        "words on a screen": "void F() { Rule(TCHAR_TO_UTF8(*Row->GetText().ToString())); }",
        "a comment": "void F() { // Rule(TCHAR_TO_UTF8(*Name.ToString()))\n}",
        "a log": "void F() { UE_LOG(LogLastGod, Log, TEXT(\"%s\"), *What.ToString()); }",
        "names compared": "void F() { if (KindAttack == TEXT(\"wave\")) return; }",
        "a vector": "void F() { if (P.Equals(Q, 0.1f)) return; }",
    }
    wrong = [f"not seen: {k}" for k, s in bad.items() if not scan(s, "X.cpp")] + [f"seen wrongly: {k}: {scan(s, 'X.cpp')}" for k, s in good.items() if scan(s, "X.cpp")]
    return wrong


def main():
    ue5 = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else HERE.parent.parent
    src = ue5 / "LastGod/Source/LastGod"
    fails = [f"the scan itself: {w}" for w in selftest()]
    files = [p for p in sorted(src.rglob("*")) if p.suffix in (".cpp", ".h", ".mm") and "LGCore" not in p.parts and p.name not in ("LGRuleName.h", "LGNameSpell.cpp")]
    if len(files) < 100: fails.append(f"only {len(files)} files under {src}")
    for p in files:
        for line, who, code in scan(p.read_text(encoding="utf-8", errors="replace"), p.name):
            fails.append(f"{p.relative_to(ue5)}:{line}: {who} gets the raw text of a name: {code}  (LG::RuleWord, LGRuleName.h)")
    for f in fails: print("FAIL:", f)
    print(f"name border: {len(files)} files, {len(fails)} failed")
    return 1 if fails else 0


if __name__ == "__main__": sys.exit(main())
