// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGKeyNames.h"
#include "LGSave.h"
#include "LGTouch.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Framework/Application/SlateApplication.h"

namespace LGKeyNames
{
	LGCore::Wire::EInput Input()
	{
		if (LGTouch::IsOn()) return LGCore::Wire::EInput::Touch;
		// (the HUD's move rows choose the pad's glyphs by the same test: ULGHudWidget::RebuildMenuMoves)
		if (FSlateApplication::IsInitialized() && FSlateApplication::Get().IsGamepadAttached()) return LGCore::Wire::EInput::Gamepad;
		return LGCore::Wire::EInput::Keys;
	}

	LGCore::Wire::KeyNames Now(const UObject* WorldContext)
	{
		if (Input() == LGCore::Wire::EInput::Gamepad) return LGCore::Wire::PadNames();
		LGCore::Wire::KeyNames K;
		const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
		const UGameInstance* GI = W ? W->GetGameInstance() : nullptr;
		const ULGSaveSubsystem* S = GI ? GI->GetSubsystem<ULGSaveSubsystem>() : nullptr;
		const ULGSettingsSave* Set = S ? S->GetSettings() : nullptr;
		if (!Set) return K;
		auto Take = [Set](const TCHAR* Action, std::string& Out)
		{
			if (const FKey* Key = Set->Keys.Find(FName(Action)); Key && Key->IsValid()) Out = TCHAR_TO_UTF8(*Key->GetDisplayName(false).ToString());
		};
		Take(TEXT("IA_Light"), K.Light); Take(TEXT("IA_Heavy"), K.Heavy); Take(TEXT("IA_Roll"), K.Roll); Take(TEXT("IA_Pull"), K.Pull);
		Take(TEXT("IA_Guard"), K.Guard); Take(TEXT("IA_Surge"), K.Surge); Take(TEXT("IA_Fury"), K.Fury); Take(TEXT("IA_Jump"), K.Jump); Take(TEXT("IA_Lock"), K.Lock);
		return K;
	}
}
