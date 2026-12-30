// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// anonymous usage events, the glue for LGCore/LGEvents.h (the rules, tested). What is sent, and what never is,
// is listed there. This keeps the queue in Saved/Events.txt (outside Saved/SaveGames, so no device backup carries the
// install id to another phone), ticks once a second on the game thread, and posts a batch to the events service when
// there is one and the phone is online. Nothing here waits on the network: a request that fails is tried again later.
//   Init      once per launch (ULGSaveSubsystem::Initialize): the saved queue, the install id (made on the first
//             launch), session_start. bShare is Settings > Share anonymous usage
//   Off       sharing switched off, a desktop run, a bot run, or a Development / Test build without the QA switch:
//             every call below does nothing
// QA (never in Shipping): -devEventsQA=send, or EventsQA.txt holding "send" in Saved/ or the persistent download dir,
// sends from a Development / Test build, marked as test data; -devEventsUrl= points it at another address. A Shipping
// copy that Google Play did not install (adb, a test lab), or that runs against the App Store's sandbox (TestFlight,
// App Review), is marked as test data too: the counts leave test data out unless asked for it.
#pragma once

#include "CoreMinimal.h"
#include "LGCore/LGEvents.h"

namespace LGEventsRuntime
{
	void Init(bool bShare, bool bAutomatedRun);
	// Settings > Share anonymous usage (the row saves the choice itself)
	void SetEnabled(bool bOn);

	void ChapterReached(int32 Part);
	void PaidGateSeen(const TCHAR* From);
	void ShopOpened(const TCHAR* From);
	void PurchaseStarted(const FString& Sku);
	void PurchaseCompleted(const FString& Sku, bool bTestStore);
	void PurchaseFailed(const FString& Sku, const std::string& Reason);
	void PurchaseCancelled(const FString& Sku, const std::string& Reason);
	void RestoreCompleted(int32 Items);
	// a step reached inside a part (once per launch for each part and step) and a death there
	void StageReached(int32 Part, const FString& Stage);
	// a scene seen to its end ("saw_..."); the step the player is at (the heartbeat's) stays the one it was
	void SceneSeen(int32 Part, const FString& Key);
	// a moment beside the story's steps (LGCore::Flow::FirstLookKey): it goes out like one, once per launch, but the
	// step the player is at stays what it was (the heartbeat and the session end name it)
	void MomentReached(int32 Part, const FString& Key);
	void PlayerDied(int32 Part, const FString& Stage);
}
