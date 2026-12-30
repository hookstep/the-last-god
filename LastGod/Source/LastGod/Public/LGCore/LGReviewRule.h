// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The open stand-in for the rule that says when the game asks a store for its rating card. The shipped game's rule is not in
// this repository; here nothing is ever asked (Private/LGReviewOpen.cpp). Only what other files need from it is kept.
#pragma once

namespace LGCore
{
	struct ReviewRule
	{
		static constexpr const char* RaidWon = "the raid is won"; // the name of a moment (LGReview::GoodMoment)
		// a one-time card may come up now, for all the store's card has to say (SinceAsk: seconds since it was asked for)
		static bool CardClearOfAsk(double SinceAsk) { return SinceAsk > 0.0; }
	};
}
