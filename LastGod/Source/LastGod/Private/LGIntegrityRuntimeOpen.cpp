// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
//
// The open stand-in for the check that a copy is the store's own (Public/LGIntegrityRuntime.h). The shipped game's file asks
// the platform and a service of ours and is not in this repository. The answer here is always Unknown, and there
// is no service address, so the optional player record (LGAccountRuntime) is never sent.
#include "LGIntegrityRuntime.h"

namespace LGIntegrityRuntime
{
	void Init(UObject*) {}
	void Tick(UObject*, const LGCore::Shop::Owned&, bool) {}
	LGCore::Integrity::EVerdict Verdict() { return LGCore::Integrity::EVerdict::Unknown; }
	bool Blocked() { return false; }
	FString BlockedMessage() { return FString(); }
	bool TakeChanged() { return false; }
	void NoteToken(const FString&, const FString&) {}
	void NoteVerdict(LGCore::Integrity::EVerdict, const FString&) {}
	FString ServiceUrl() { return FString(); }
}
