// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the quiet help after a defeat, the game's side of LGCore/LGHelp.h (the rule and its numbers, tested there).
// It asks the place Arin fights at (ALGGameMode::HelpPlace, HelpKind): in part 1 only Veyr's stage asks for help, in a
// directed part a beat that says "help": "boss" or "group", or has a "pace". Everywhere else defeats are counted and nothing
// changes. Never shown: no text, no sound, no sign; only an event when it begins or grows, and lines in the QA log.
//   lg.QuietHelp 0    no help anywhere (the count goes on: the page after a defeat asks for it)
//   lg.MawKindRings 0 the Wreckmaw's rings close as at the first try, whatever he lost (LGWreckmawRuntime.cpp)
//   lg.DodgeCalls 0   no DODGE kept while he reels, no DODGE lit on call
//   -devChose=0|1      QA: a player who never chose his difficulty, or did
#pragma once

#include "CoreMinimal.h"
#include "LGCore/LGHelp.h"

namespace LGHelp
{
	// how early this player gets help (the switch does not change it)
	LASTGOD_API LGCore::Help::EFor For(const UObject* Ctx);
	// a lost fight, a blow and not a fall (ALGCharacter::Defeated)
	LASTGOD_API void Fell(const UObject* Ctx);
	// this place is won: forgotten. "1:Boss", "2:ambush", "2:ambush+" (LGHelp::Place writes one)
	LASTGOD_API void Won(const FString& Place);
	LASTGOD_API FString Place(int32 Part, const FString& Name, bool bSecondHalf = false);
	// a New Game forgets every place
	LASTGOD_API void Forget();
	// the defeats at the place he is at now, whether it asks for help or not
	LASTGOD_API int32 Defeats(const UObject* Ctx);
	// 0, 1 or 2; 0 where the fight does not ask for help
	LASTGOD_API int32 Level(const UObject* Ctx);
	LASTGOD_API float Blow(const UObject* Ctx, float Amount, float Health, float MaxHealth);
	// the turns of a group's fight; as given where the fight is no group's
	LASTGOD_API LGCore::Help::FPace Pace(const UObject* Ctx, int32 Strikers, float Gap);
	// a group's fight that has no turns of its own (part 12): it has them now, after a lost try
	LASTGOD_API bool TurnsAfter(const UObject* Ctx);
	// the seconds a fight against a clock gets on top of its own, after a lost try
	LASTGOD_API float LimitMore(const UObject* Ctx);
	LASTGOD_API bool DodgeCalls();
}
