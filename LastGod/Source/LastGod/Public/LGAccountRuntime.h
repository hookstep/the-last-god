// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the optional account, glue for LGCore/LGAccount.h (tested). Android: Play Games Services v2 (automatic, silent
// sign-in; Saved Games). iOS: Game Center (automatic; GameKit saved games), compiled in only with LG_IOS_GAMECENTER
// ([/Script/LastGod.LGAccount] bIosGameCenter in DefaultGame.ini, once the App ID has the Game Center and iCloud
// capabilities). Nothing here ever blocks play: offline or signed out the game plays as before.
//   Tick     from LGShopRuntime::Tick: applies what the platform answered, sends the player record once per launch (and after
//            a purchase), decides the cloud save (LGCore::Account::Choose), uploads new progress at most every 5 minutes
#pragma once

#include "CoreMinimal.h"
#include "LGCore/LGAccount.h"

namespace LGAccountRuntime
{
	void Init(UObject* WorldContext);
	void Tick(UObject* WorldContext);

	LGCore::Account::EState State();
	// the Settings row was picked: sign in (Play Games may show its own sheet when the player asks; never at launch)
	void SignIn();
	// a further cloud save is waiting for the player's choice (Settings shows OfferRow and the keep row)
	bool HasOffer();
	FString OfferRow();
	FString OfferLine();
	// the offer row: the first pick asks to confirm, the second replaces this device's progress and goes to the title
	void PickOffer(UObject* WorldContext);
	// the row beside it: keep this device's progress (the offer goes, uploads resume and replace the cloud copy)
	FString KeepRow();
	void KeepLocal();

	void NotePurchasesChanged();
	// "1.0.39": the installed version as the player record and the anonymous events name it
	FString AppVersion();

	// from the platform glue (any thread). State: 0 off, 1 signing in, 2 signed in, 3 not available
	void NotePlayer(const FString& PlayerId, int32 State);
	void NoteCloudLoaded(const TArray<uint8>& Data, const FString& Description, bool bFound, bool bOk);
	void NoteCloudSaved(bool bOk);
	// the sign-in proof for the player record ({"kind":...} JSON from LGCore::Account::PlayGamesAuthJson / GameCenterAuthJson;
	// "" when the platform refused): the record goes to the service only with it
	void NoteAuth(const FString& AuthJson);
}
