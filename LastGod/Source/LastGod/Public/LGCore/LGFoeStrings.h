// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// LGCore: no Unreal types; unit-tested by Tests/LGFoeStringsTests.cpp.
#pragma once

#include "LGCore/LGVeyr.h"

namespace LGCore
{
	// the foes that carry the Hollow's
	// hammer (Veyr in Chapter I) swing it in strings of 2-3 blows, not one blow and a rest. Each
	// blow after the first shows its own short wind-up (StringWindup, the follow-up's 0.55 s: room to roll between), and
	// the big moves (the feint, the sweep, the howl) stay single. lg.FoeStrings 0 plays 1.0.48's.
	struct FoeStrings
	{
		static constexpr float StringWindup = 0.55f;
		// the blows Veyr's attack strings: the plain strike 2 (3 in his last phase), the follow-up 2 (3 from phase 2)
		// (bFair, Story and Warrior: one blow at a time in phases 1 and 2, two at most in phase 3: one mistake cost 60 of
		// Arin's 100 health)
		static int VeyrBlows(int Phase, VeyrFight::EAttack A, bool bFair = false);
		// the blow after What in a hammer string: a sweep comes back as the overhead slam, a slam as the sweep
		static const char* Next(const char* What);
	};
}
