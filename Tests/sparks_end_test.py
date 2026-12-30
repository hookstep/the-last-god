#!/usr/bin/env python3
# Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
"""sparks_end_test.py: what flies off a blow burns out, the blades in his hands or put away (LGTetherComponent.cpp).
, the film of Veyr's hammer: the last blow before the finisher left its sparks standing in the air for ten seconds, a golden
star before the gate, and one ember near the lens as a flat brown disc: the tick went home early once the blades were away."""
import re, sys
from pathlib import Path

s = (Path(__file__).resolve().parent.parent / 'LastGod/Source/LastGod/Private/LGTetherComponent.cpp').read_text(encoding='utf-8')
bad = 0


def body(head):
    i = s.index(head); return s[i:s.index('\n}\n', i)]


def check(ok, what):
    global bad
    bad += not ok; print(('ok    ' if ok else 'FAIL  ') + what)


tick, left, draw = body('void ULGTetherComponent::TickComponent('), body('void ULGTetherComponent::TickLeftSparks('), body('void ULGTetherComponent::DrawSparks(')
away = tick[tick.index('\n\tif (!bVisible)\n'):]; away = away[:away.index('\n\t\treturn;')]
check('TickLeftSparks(Dt);' in away, 'the blades put away: the sparks in the air go on before the tick goes home')
check(tick.count('TickLeftSparks(Dt);') == 2, 'and in his hands')
check('StepSparks(Dt);' in left and 'DrawSparks();' in left and 'HitLights[K]->SetVisibility(false)' in left, 'they fly, they are drawn, and the light of the blow goes out')
check(re.search(r'if \(Sparks\.Num\(\) == 0\) \{ ClearShape', draw) and 'bVisible' not in draw, 'they do not vanish either as the blades go')
sys.exit(1 if bad else 0)
