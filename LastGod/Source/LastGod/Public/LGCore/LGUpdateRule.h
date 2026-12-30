// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// which Google Play in-app update flow the game asks for, engine-free so Tests/run-tests.sh checks it.
// Play reports an update's availability, the priority the release was given (0-5, set per release through the Play
// Developer API's inAppUpdatePriority) and which flows it allows. The flexible flow (a download in the background, the
// install when the game is closed or put away) is the default; a release of priority 4 or 5 asks for the immediate flow
// (a full-screen update before play). When the flow the rule wants is not allowed, the other one is used if it is.
#pragma once

namespace LGCore
{
	struct UpdateRule
	{
		enum class EFlow { None = 0, Flexible = 1, Immediate = 2 };
		// Play's UpdateAvailability values
		static constexpr int Unknown = 0, NotAvailable = 1, Available = 2, InProgress = 3;
		static constexpr int ImmediatePriority = 4;
		// Availability: Play's UpdateAvailability. Priority: 0-5. bFlexibleOk / bImmediateOk: Play's isUpdateTypeAllowed.
		static EFlow Choose(int Availability, int Priority, bool bFlexibleOk, bool bImmediateOk);
		// a flexible download refused this session is not asked again for this many launches (Play's guidance: do not nag)
		static constexpr int FlexibleSnoozeLaunches = 3;
		static bool AskFlexibleAgain(int LaunchesSinceDeclined) { return LaunchesSinceDeclined < 0 || LaunchesSinceDeclined >= FlexibleSnoozeLaunches; }
	};
}
