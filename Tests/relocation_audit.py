#!/usr/bin/env python3
# Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
# every move of Arin's that game code
# makes, rather than his own walking (CharacterMovement sweeps that), is swept or set down where his body stands clear:
# LGSolid::SweepTo, LGSolid::Place, or SetActorLocation with its sweep on. This reads every source file and fails on a bare
# relocation of Arin (a SetActorLocation / SetActorLocationAndRotation / TeleportTo with no sweep) that is not on the list
# below with its reason. Then the fixed places are checked to go through LGSolid.
# Run by Tests/run-tests.sh: relocation_audit.py <ue5>.
import os, re, sys

ue5 = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), '..')
src = os.path.join(ue5, 'LastGod', 'Source', 'LastGod', 'Private')
checks = failed = 0

def check(ok, what):
    global checks, failed
    checks += 1
    if not ok:
        failed += 1
        print('FAIL: ' + what)

# QA drivers: they set Arin where a probe needs him (not in a player's game: each is a -LG... command-line run)
QA_FILES = {'LGArmQA.cpp', 'LGChaos.cpp', 'LGChapterBot.cpp', 'LGPitScan.cpp', 'LGMoveBot.cpp', 'LGQABot.cpp', 'LGBenchmark.cpp', 'LGCameraQA.cpp'}
# bare moves that are not Arin's, or are QA, each with why (file, a piece of the line)
ALLOWED = [
    ('LGTouch.cpp', 'A->SetActorLocationAndRotation(To, FRotator(0.f, (-Dir).Rotation().Yaw', 'QA: TouchUxQA.cmd "face_wall"'),
    ('LGTouch.cpp', 'A->SetActorLocation(From + Away * Cm', 'QA: TouchUxQA.cmd probe step'),
    ('LGTouch.cpp', 'A->SetActorLocation(C + Along * 400.f', 'QA: TouchUxQA.cmd place'),
    ('LGTouch.cpp', 'A->SetActorLocation(TF.GetLocation() + X * 200.f', 'QA: TouchUxQA.cmd place'),
    ('LGTouch.cpp', 'A->SetActorLocation(K->HeartAt()', 'QA: TouchUxQA.cmd place'),
    ('LGTouch.cpp', 'A->SetActorLocation(C + Out * 700.f', 'QA: TouchUxQA.cmd place'),
    ('LGLookTour.cpp', 'A->TeleportTo(On, A->GetActorRotation(), false, true)', 'QA: the look tour (-devLookTour) begins a beat of part 12 on the boat\'s deck, as the beats before it would have left him'),
    ('LGChapter.cpp', 'Who->SetActorLocation(Now);', 'a scene person the cutscene spawned (never Arin), keyed by the sequence; one with "groundAll" set down on the ground under him'),
    ('LGSolid.cpp', 'Who->SetActorLocation(P, false', 'LGSolid itself: PushOut moves only out of a shape, to a place it measured'),
    ('LGSolid.cpp', 'Who->SetActorLocationAndRotation(P, *Rot, false', 'LGSolid itself: Place / SweepTo, after measuring the place clear'),
    ('LGSolid.cpp', 'Who->SetActorLocation(P, false, nullptr, ETeleportType::TeleportPhysics);\n\t};', 'LGSolid itself'),
]
ARIN = r'(?:\b(?:A|Arin|Hero|Rider|C|Who|Player)\s*->\s*)'
CALL = re.compile(r'(' + ARIN + r'|(?<![\w>.]))(SetActorLocation|SetActorLocationAndRotation|TeleportTo)\s*\(')
FUNC = re.compile(r'^[A-Za-z].*?\b(\w+)::(~?\w+)\s*\(')

def args_of(text, at):
    depth, i = 0, at
    while i < len(text):
        c = text[i]
        if c == '(':
            depth += 1
        elif c == ')':
            depth -= 1
            if depth == 0:
                return text[at + 1:i]
        i += 1
    return ''

def split_args(a):
    out, depth, cur = [], 0, ''
    for c in a:
        if c in '([{':
            depth += 1
        elif c in ')]}':
            depth -= 1
        if c == ',' and depth == 0:
            out.append(cur.strip()); cur = ''
        else:
            cur += c
    if cur.strip():
        out.append(cur.strip())
    return out

bare = []
for name in sorted(os.listdir(src)):
    if not name.endswith('.cpp'):
        continue
    text = open(os.path.join(src, name), encoding='utf-8', errors='replace').read()
    lines = text.split('\n')
    offs, o = [], 0
    for l in lines:
        offs.append(o); o += len(l) + 1
    for m in CALL.finditer(text):
        recv = m.group(1)
        line_no = text.count('\n', 0, m.start())
        # the function the call is in
        cls = ''
        for k in range(line_no, -1, -1):
            fm = FUNC.match(lines[k])
            if fm:
                cls = fm.group(1)
                break
        member = recv == ''
        if member and cls != 'ALGCharacter':
            continue  # another actor moving itself (a foe, a camera, a prop)
        a = split_args(args_of(text, text.index('(', m.end() - 1)))
        fn = m.group(2)
        sweep_ix = 2 if fn == 'SetActorLocationAndRotation' else 1
        swept = len(a) > sweep_ix and a[sweep_ix] == 'true' and fn != 'TeleportTo'
        if swept:
            continue
        snippet = text[m.start():m.start() + 160]
        if name in QA_FILES:
            continue
        if any(f == name and s in snippet + text[m.start():m.start() + 400] for f, s, _ in ALLOWED):
            continue
        bare.append('%s:%d: %s' % (name, line_no + 1, lines[line_no].strip()[:140]))

check(not bare, 'every relocation of Arin is swept or validated (LGSolid::Place / SweepTo); bare ones:\n  ' + '\n  '.join(bare))

def has(name, needle):
    return needle in open(os.path.join(src, name), encoding='utf-8', errors='replace').read()

# the places that moved him bare in 1.0.48, each through LGSolid now
for name, needle, what in [
    ('LGPuzzle.cpp', 'LGSolid::SweepTo(A, P, &Face, this)', 'the chain swing is swept each step'),
    ('LGPuzzle.cpp', 'LGSolid::PathClear(Arin, ArcAt(static_cast<float>(K) / Chords), ArcAt(static_cast<float>(K + 1) / Chords), bOwnBody ? LGCore::Swing::PathSkinCm(K) : LGCore::Swing::StartSkinCm, this)', 'the swing\'s arc is checked clear (and lifted) before it starts, past the first chord with his own body (LGCore::Swing::PathSkinCm)'),
    ('LGBossMovesRuntime.cpp', 'LGSolid::Place(this, At, &Face, 60.f, &Was)', 'a grab sets him down only where he stands clear'),
    ('LGCharacter.cpp', 'LGSolid::Place(this, LastSafe + FVector(0.f, 0.f, 20.f));', 'the fall back and the rescue to the last safe ground are validated'),
    ('LGCharacter.cpp', 'LGSolid::Place(this, At, &Face, 240.f);', 'the respawn is validated'),
    ('LGCharacter.cpp', 'LGSolid::Place(this, (bFallTrap ? FallSafe : LastSafe)', 'the pit\'s way out is validated'),
    ('LGGameMode.cpp', 'LGSolid::Place(A, At + FVector(0, 0, 100.f), nullptr, 240.f);', 'PlaceArinJs is validated'),
    ('LGGameMode.cpp', 'LGSolid::Place(A, At, nullptr, 240.f);', 'PlaceArin is validated'),
    ('LGPlayBounds.cpp', 'LGSolid::Place(C, In, nullptr, 170.f)', 'the play area\'s pull back is validated'),
    ('LGChapter.cpp', 'LGSolid::Place(Hero, Start, nullptr, 0.f);', 'a scene\'s walk-in mark is validated'),
    ('LGHammerV3Runtime.cpp', 'LGSolid::SweepTo(A, At, nullptr, this);', 'the finisher\'s pair mark is swept'),
    ('LGMardunRuntime.cpp', 'LGSolid::SweepTo(A, P, &Face, this);', 'Mardun\'s beatdown stand mark is swept'),
    ('LGMardunRuntime.cpp', 'LGSolid::Place(A, bStandFloor ? StandFloor : FVector(Stand.X, Stand.Y, P.Z), &Face, 150.f);', 'and where the sweep is blocked he is set down on it clear'),
    ('LGMandirRuntime.cpp', 'LGSolid::SweepTo(A, FVector(-Z2 * 100.0, L.Y, L.Z));', 'the mandir\'s line is swept'),
    # (the same family: a foe Arin grabs, carries and slams is set down only where its body stands clear, never in a rock)
    ('LGMovesV07.cpp', 'LGSolid::Place(E, Put, nullptr, 150.f);', 'a slammed foe is set down clear'),
    ('LGMovesV07.cpp', 'LGSolid::Place(E, At, nullptr, 0.f, &Was);', 'a carried foe never goes into a rock'),
]:
    check(has(name, needle), '%s: %s' % (name, what))

# LGSolid's own rules: Place measures before it moves; SweepTo lets bodies through and stops at scenery
solid = open(os.path.join(src, 'LGSolid.cpp'), encoding='utf-8').read()
check('if (!Blocked(Who, To)) return Put(To);' in solid, 'Place sets down at To only when the capsule there is clear')
check('if (Fallback && !Blocked(Who, *Fallback))' in solid, 'Place falls back only to a clear place')
check('RP.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);' in solid, 'the sweeps let other bodies through (they step aside)')
check('if (!Blocked(Who, To)) { Put(To); return 1.f; }' in solid, 'a sweep that starts overlapping moves only when it ends clear')

print('relocation audit: %d checks, %d failed' % (checks, failed))
sys.exit(1 if failed else 0)
