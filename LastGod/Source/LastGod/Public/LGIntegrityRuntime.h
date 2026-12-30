// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Is this copy the store's own? The interface only: this repository has an open stand-in (Private/LGIntegrityRuntimeOpen.cpp)
// whose answer is always Unknown. The rules of the shipped game's check are not here either.
#pragma once

#include "CoreMinimal.h"
#include "LGCore/LGIntegrity.h"
#include "LGCore/LGShop.h"

namespace LGIntegrityRuntime
{
	void Init(UObject* WorldContext);
	// StoreOwned: what the store confirmed; bStoreAnswered: it answered in this launch
	void Tick(UObject* WorldContext, const LGCore::Shop::Owned& StoreOwned, bool bStoreAnswered);
	LGCore::Integrity::EVerdict Verdict();
	// the menu shows BlockedMessage
	bool Blocked();
	FString BlockedMessage();
	// the answer changed since the last call
	bool TakeChanged();

	// from the platform glue (any thread)
	void NoteToken(const FString& Token, const FString& Error);
	void NoteVerdict(LGCore::Integrity::EVerdict V, const FString& Reason);

	FString ServiceUrl();
}
