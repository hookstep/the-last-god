#!/usr/bin/env python3
# Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
"""A scene of a later part: the young Warden has his father's face and is not Arin to look at.

The pictures: the young head is the father's with Arin's dark hair, brows, skin and long beard on it, on the body
father and son share: the man of "(line)" was Arin. The long beard is what Arin is known by; the young
Warden wears none.
  - MakeYoung (LGChapter.cpp) does not draw the head's long beard, by the beard's own sections, and says so in the log;
  - a switch gives the look of 1.0.52 back (lg.YoungBeard 1), for a before and after;
  - Arin himself and the old father keep theirs: nobody else calls it.

  python3 Tests/young_warden_test.py [<ue5>]"""
import os, re, sys

ue5 = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
checks = failed = 0


def check(ok, what):
    global checks, failed
    checks += 1
    if not ok:
        failed += 1
        print('FAIL: ' + what)


text = open(os.path.join(ue5, 'LastGod', 'Source', 'LastGod', 'Private', 'LGChapter.cpp'), encoding='utf-8').read()
start = text.find('static void MakeYoung(USkeletalMeshComponent* Body, USkeletalMeshComponent* Head)')
check(start >= 0, 'LGChapter.cpp has MakeYoung')
body = text[start:text.find('\n}\n', start)] if start >= 0 else ''
check('TEXT("lg.YoungBeard"), 0,' in text, 'lg.YoungBeard is 0 as shipped: no long beard on the young Warden')
check('CVarYoungBeard.GetValueOnGameThread() == 0' in body, 'the switch is asked inside MakeYoung')
check(re.search(r'StartsWith\(TEXT\("M_Arin_Beard"\)\)', body) is not None and 'LG::ShowSlots(Head, LongBeard, false)' in body, 'the head\'s beard sections are not drawn')
check(body.find('TEXT("Beard")') < body.find('LG::ShowSlots(Head, LongBeard, false)'), 'the beard is taken off after the young materials are put on')
check('the young Warden wears no long beard' in body, 'the log says it, with the count of sections')
check(text.count('MakeYoung(') == 2, 'MakeYoung is called in one place: for a father\'s person with "young": true')
check(re.search(r'P->TryGetBoolField\(TEXT\("young"\), bYoung\)', text) is not None, 'only "young": true asks for it')

print(f'The young Warden: {checks} checks, {failed} failed')
sys.exit(1 if failed else 0)
