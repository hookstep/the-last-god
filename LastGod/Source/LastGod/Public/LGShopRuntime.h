// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The menu's and the saves' way to a shop. This repository has an open stand-in (Private/LGShopRuntimeOpen.cpp) with no
// store: nothing is owned, nothing can be bought, Chapter One plays. The part of the game that sells and checks purchases is
// not here. What the names mean stands in LGCore/LGShop.h.
//   Init         once per launch
//   Tick         on the game thread, every frame
//   Build        which build this is: here always the open one
//   Buy, Restore a shop would open its sheet here; the stand-in answers that there is no store
//   TryOn        one fight with a blade not owned; nothing here
#pragma once

#include "CoreMinimal.h"
#include "LGCore/LGBladeSkin.h"
#include "LGCore/LGShop.h"

namespace LGShopRuntime
{
	void Init(UObject* WorldContext);
	void Tick(UObject* WorldContext);

	bool Owns(const FString& Id);
	bool CanPlay(int32 Part);
	const LGCore::Shop::Owned& Owned();
	const LGCore::Shop::Equipped& Equipped();
	void Equip(UObject* WorldContext, const FString& Id);

	// the price as text ("" here)
	FString Price(const FString& Id);

	// the Shop page's rows, and a fight with a blade not owned: the stand-in has the way back and nothing else
	std::vector<LGCore::Shop::FRow> ShopRows(const FString& Marked = FString());
	bool ShowsBefore();
	bool CanTry(const FString& Id);
	void TryOn(UObject* WorldContext, const FString& Id);
	const LGCore::Shop::FTry& TryState();
	bool TakeTryOffer(FString& OutId);
	void DropTryOffer();

	void Buy(const FString& Id);
	void Restore();
	LGCore::Shop::EFlow Flow();
	FString FlowProduct();       // the product the flow is about
	void ClearFlow();
	// Android: Google Play installed this copy (an adb install, a test lab: false). False where there is no such answer
	bool InstalledByStore();
	// false: this build does not sell
	bool StoreAvailable();
	// LGCore::Shop::EBuild::Open, for good
	LGCore::Shop::EBuild Build();

	// the colours the look code reads (false: the default look)
	bool BladeTint(FLinearColor& Out);
	bool BladeLook(LGCore::BladeSkin& Out); // the worn blade's own colours (false: his own blade)
	bool TrailTint(FLinearColor& Out);
	bool OutfitTint(FLinearColor& Out);
}
