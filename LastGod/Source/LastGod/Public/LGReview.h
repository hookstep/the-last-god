// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The stores' own rating card and the menu's "Rate ..." row. The interface only: the shipped game's rule for when it asks is
// not in this repository, and the open stand-in (Private/LGReviewOpen.cpp) never asks.
//   CountSession   once per launch (ALGGameMode::StartPlay)
//   GoodMoment     something went well: a boss is down, a part is won
//   Tick           every frame of play (ALGGameMode::Tick)
//   OpenStorePage  the game's page in the store
#pragma once

#include "CoreMinimal.h"

class ALGGameMode;

namespace LGReview
{
	extern const TCHAR* StoreUrl;
	void CountSession();
	// bAfterMap: only once the next map is open. AfterSeconds: real seconds that have to pass first
	void GoodMoment(UWorld* World, const TCHAR* Why, bool bAfterMap, bool bBossDown = false, double AfterSeconds = 6.0);
	void Tick(ALGGameMode* Mode);
	void OpenStorePage();
	// real seconds since the card was last asked for in this launch (a large number when never)
	double SecondsSinceAsk();
	// a moment is noted and waits, and the real seconds since then: the one-time cards, a scene and the story reminder's
	// question keep clear of it (LGCore::Flow, ULGGuideSubsystem::Card, LGReminder)
	bool IsPending();
	double SecondsSinceMoment();
}
