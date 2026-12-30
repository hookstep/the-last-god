// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The open stand-in for the shop (Public/LGShopRuntime.h, LGCore/LGShop.h). There is no store here: nothing is owned, nothing
// can be bought, no price is shown, and Chapter One plays.
#include "LGShopRuntime.h"
#include "LGAccountRuntime.h"

namespace LGShopRuntime
{
	using LGCore::Shop;
	namespace
	{
		const Shop::Owned GOpenOwned{};   // nothing, for good
		const Shop::Equipped GOpenWorn{}; // the default blade, trail and outfit
		const Shop::FTry GOpenTry{};
		Shop::EFlow GOpenFlow = Shop::EFlow::Idle;
		FString GOpenFlowId;
	}

	void Init(UObject*) {}
	void Tick(UObject* Ctx) { LGAccountRuntime::Tick(Ctx); }
	Shop::EBuild Build() { return Shop::EBuild::Open; }
	bool StoreAvailable() { return false; }
	bool InstalledByStore() { return false; }

	bool Owns(const FString& Id) { return GOpenOwned.Has(TCHAR_TO_UTF8(*Id)); }
	bool CanPlay(int32 Part) { return Shop::CanPlay(Part); }
	const Shop::Owned& Owned() { return GOpenOwned; }
	const Shop::Equipped& Equipped() { return GOpenWorn; }
	void Equip(UObject*, const FString&) {}
	FString Price(const FString&) { return FString(); }

	std::vector<Shop::FRow> ShopRows(const FString&) { return { { "Back", Shop::ERow::Back, "" } }; }
	bool ShowsBefore() { return false; }
	bool CanTry(const FString&) { return false; }
	void TryOn(UObject*, const FString&) {}
	const Shop::FTry& TryState() { return GOpenTry; }
	bool TakeTryOffer(FString&) { return false; }
	void DropTryOffer() {}

	// a purchase asked for here ends at once: there is no store to answer it
	void Buy(const FString& Id)
	{
		GOpenFlowId = Id;
		GOpenFlow = Shop::EFlow::Failed;
	}
	void Restore()
	{
		GOpenFlowId.Reset();
		GOpenFlow = Shop::EFlow::NothingToRestore;
	}
	Shop::EFlow Flow() { return GOpenFlow; }
	FString FlowProduct() { return GOpenFlowId; }
	void ClearFlow()
	{
		GOpenFlow = Shop::EFlow::Idle;
		GOpenFlowId.Reset();
	}

	bool BladeTint(FLinearColor&) { return false; }
	bool BladeLook(LGCore::BladeSkin&) { return false; }
	bool TrailTint(FLinearColor&) { return false; }
	bool OutfitTint(FLinearColor&) { return false; }
}
