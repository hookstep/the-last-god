// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// a boss is seen as his fight begins. His first power move was due in the frame the fight began (State::PowerReady is 4
// s of the world's clock, and the world is older than that), and for the later bosses it is the vanish: the first
// picture of four gods was an empty ring. His signature shot needs him on his feet for 0.6 s, so it came after that, or
// filmed him gone.
//   HoldsMoves   his power moves wait until his signature shot has been tried, WaitForShotS of free play at the longest; he
//                walks and strikes meanwhile, and a beating is still answered
//   HoldsVanish  a boss without that shot (his scene has just shown him, or it is a second try) stays in sight for StandsS; every
//                other move of his is his own
// The seconds are those of free play: not under the ground, not rising, no scene. Engine-free: Tests/LGBossSeenTests.cpp.
#pragma once

namespace LGCore::BossSeen
{
	constexpr float WaitForShotS = 2.f, StandsS = 3.f;

	inline bool HoldsMoves(bool bOn, bool bHasShot, bool bShotTried, float FreeS)
	{
		return bOn && bHasShot && !bShotTried && FreeS < WaitForShotS;
	}

	inline bool HoldsVanish(bool bOn, bool bShotSeen, float FreeS)
	{
		return bOn && !bShotSeen && FreeS < StandsS;
	}
}
