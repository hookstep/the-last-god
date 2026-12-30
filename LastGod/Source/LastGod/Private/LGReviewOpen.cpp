// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
//
// The open stand-in for the rating card (Public/LGReview.h). The shipped game's file, with its rule for when to ask, is not in
// this repository. Here no store is ever asked for a rating, and nothing is counted or kept. The menu's row still opens the
// game's page in the store. What a phone needs to ask is still here, and nothing calls it: LGApple::RequestReview on iOS and
// AndroidThunkJava_LGRequestReview in LastGod_UPL.xml.
#include "LGReview.h"
#include "HAL/PlatformProcess.h"
#include "LGCore/LGStore.h"

namespace LGReview
{
	const TCHAR* StoreUrl = TEXT("https://play.google.com/store/apps/details?id=com.example.lastgod");

	void CountSession() {}
	void GoodMoment(UWorld*, const TCHAR*, bool, bool, double) {}
	void Tick(ALGGameMode*) {}
	bool IsPending() { return false; }
	double SecondsSinceAsk() { return 1.0e9; }
	double SecondsSinceMoment() { return 1.0e9; }

	void OpenStorePage()
	{
#if PLATFORM_IOS
		FPlatformProcess::LaunchURL(UTF8_TO_TCHAR(LGCore::Store::AppStoreReviewUrl), nullptr, nullptr);
#else
		FPlatformProcess::LaunchURL(StoreUrl, nullptr, nullptr);
#endif
	}
}
