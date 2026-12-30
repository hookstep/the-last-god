// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the first raid's first moments. One raider stands a few steps from Arin as the scene ends, and began his blow 0.4 s after
// the controls were the player's. Nobody begins a blow or a shot in the first Seconds of his, on every difficulty, with the lessons or
// without, the scene played or skipped, and after a defeat: they walk round him meanwhile, as in the first lesson.
// ALGGameMode::TickRaidGrace asks this once a picture. No engine here (Tests/LGRaidGraceTests.cpp)
#pragma once

namespace LGCore
{
	struct RaidGrace
	{
		static constexpr float Seconds = 2.5f; // from the first picture in which he can do something
		static constexpr float Until = 0.5f;   // before that, asked again every picture: none may begin between two askings
		bool bDue = false;
		void Begin() { bDue = true; }
		// how long nobody may begin from now on (0: nothing to say). bHis: the controls are the player's
		float Step(bool bHis)
		{
			if (!bDue) return 0.f;
			bDue = !bHis;
			return bHis ? Seconds : Until;
		}
	};
}
