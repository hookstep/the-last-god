// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The iPhone's taps. An Android phone runs a motor for so many milliseconds at so much strength. An iPhone has three
// taps instead: light, medium and heavy. Here: which of them a
// buzz is, and how soon the next may follow. Engine-free (Tests/LGHapticsTests.cpp); LGTouch::Buzz asks for every buzz
#pragma once

#include <algorithm>

namespace LGCore
{
	namespace Haptics
	{
		enum class ETap { None, Light, Medium, Heavy };

		// what a buzz weighs: its strength over the time a motor would run (Android's limits: 8 to 120 ms). A light blow is 9, a
		// heavy one 34, a kill 70 (LGPhone.h PhoneHit); a row that answers a thumb 8 to 16, the bell of the Bellward 108
		constexpr float MediumFrom = 20.f, HeavyFrom = 50.f;
		inline ETap TapFor(int Milliseconds, float Strength)
		{
			if (Milliseconds <= 0 || !(Strength > 0.f)) return ETap::None;
			const float Weight = static_cast<float>(std::min(120, std::max(8, Milliseconds))) * std::min(1.f, Strength);
			return Weight >= HeavyFrom ? ETap::Heavy : Weight >= MediumFrom ? ETap::Medium : ETap::Light;
		}

		// at most 12 taps a second on an iPhone (closer together they run into one rattle); an Android motor's own gap stays
		constexpr int TapsASecond = 12;
		constexpr double GapIos = 1.0 / TapsASecond, GapAndroid = 0.06;
		inline bool MayFollow(double Now, double Last, bool bIos) { return Last < 0.0 || Now - Last >= (bIos ? GapIos : GapAndroid); }
	}
}
