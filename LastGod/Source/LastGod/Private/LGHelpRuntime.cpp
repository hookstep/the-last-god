// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGHelpRuntime.h"

#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "LGEventsRuntime.h"
#include "LGGameMode.h"
#include "LGSave.h"
#include "LastGod.h"

static TAutoConsoleVariable<int32> CVarQuietHelp(TEXT("lg.QuietHelp"), 1, TEXT("1.0.50: the quiet help after a defeat (LGCore/LGHelp.h); 0: none, the defeats are still counted"));
static TAutoConsoleVariable<int32> CVarDodgeCalls(TEXT("lg.DodgeCalls"), 1, TEXT("1.0.50: DODGE always answers: a press while Arin reels is kept, and a fight or a lesson may light DODGE (0: 1.0.49)"));

namespace
{
	namespace Hp = LGCore::Help;

	Hp::Counts& HelpCounts() { static Hp::Counts C; return C; }

	struct FHelpAt
	{
		std::string Place;
		Hp::EKind Kind = Hp::EKind::None;
		Hp::EFor For = Hp::EFor::None;
		int Defeats = 0;
	};
	// the place now; false in a world without a game mode (or before a part's first beat)
	bool HelpAt(const UObject* Ctx, FHelpAt& Out)
	{
		const UWorld* W = Ctx ? Ctx->GetWorld() : nullptr;
		const ALGGameMode* Mode = W ? W->GetAuthGameMode<ALGGameMode>() : nullptr;
		if (!Mode) return false;
		Out.Place = TCHAR_TO_UTF8(*Mode->HelpPlace());
		if (Out.Place.empty()) return false;
		Out.Kind = CVarQuietHelp.GetValueOnGameThread() != 0 ? Mode->HelpKind() : Hp::EKind::None;
		Out.For = LGHelp::For(Ctx);
		Out.Defeats = HelpCounts().At(Out.Place);
		return true;
	}
	int HelpLevel(const FHelpAt& At, int Defeats) { return At.Kind == Hp::EKind::None ? 0 : Hp::Level(At.For, Defeats); }
}

namespace LGHelp
{
	Hp::EFor For(const UObject* Ctx) { return Hp::For(ULGSaveSubsystem::Difficulty(Ctx), ULGSaveSubsystem::DifficultyChosen(Ctx)); }

	void Fell(const UObject* Ctx)
	{
		FHelpAt At;
		if (!HelpAt(Ctx, At)) return;
		const int Now = HelpCounts().Fell(At.Place), Lv = HelpLevel(At, Now);
		UE_LOG(LogLastGod, Log, TEXT("Help: defeat %d at %s, level %d"), Now, UTF8_TO_TCHAR(At.Place.c_str()), Lv);
		if (Lv <= HelpLevel(At, At.Defeats)) return;
		if (const ALGGameMode* Mode = Ctx->GetWorld()->GetAuthGameMode<ALGGameMode>())
			LGEventsRuntime::MomentReached(Mode->GetChapter(), UTF8_TO_TCHAR(Hp::EventKey(At.Place, Lv).c_str()));
	}

	void Won(const FString& Place)
	{
		const std::string P = TCHAR_TO_UTF8(*Place);
		if (const int N = HelpCounts().At(P)) UE_LOG(LogLastGod, Log, TEXT("Help: %s won after %d defeats"), *Place, N);
		HelpCounts().Won(P);
	}

	FString Place(int32 Part, const FString& Name, bool bSecondHalf) { return Name.IsEmpty() ? FString() : FString::Printf(TEXT("%d:%s%s"), Part, *Name, bSecondHalf ? TEXT("+") : TEXT("")); }

	void Forget() { HelpCounts().Clear(); }

	int32 Defeats(const UObject* Ctx) { FHelpAt At; return HelpAt(Ctx, At) ? At.Defeats : 0; }

	int32 Level(const UObject* Ctx) { FHelpAt At; return HelpAt(Ctx, At) ? HelpLevel(At, At.Defeats) : 0; }

	float Blow(const UObject* Ctx, float Amount, float Health, float MaxHealth)
	{
		FHelpAt At;
		if (!HelpAt(Ctx, At)) return Amount;
		const float Out = Hp::Blow(At.Kind, At.For, At.Defeats, Amount, Health, MaxHealth);
#if !UE_BUILD_SHIPPING
		if (Out < Amount) UE_LOG(LogLastGod, Log, TEXT("Help: a blow of %.1f counts %.0f (%s, level %d, health %.0f of %.0f)"), Amount, Out, UTF8_TO_TCHAR(At.Place.c_str()), HelpLevel(At, At.Defeats), Health, MaxHealth);
#endif
		return Out;
	}

	Hp::FPace Pace(const UObject* Ctx, int32 Strikers, float Gap)
	{
		const Hp::FPace Own{ Strikers, Gap };
		FHelpAt At;
		return HelpAt(Ctx, At) && At.Kind == Hp::EKind::Group ? Hp::Pace(Own, At.For, At.Defeats) : Own;
	}

	bool TurnsAfter(const UObject* Ctx) { FHelpAt At; return HelpAt(Ctx, At) && Hp::TurnsAfter(At.Kind, At.For, At.Defeats); }

	float LimitMore(const UObject* Ctx) { FHelpAt At; return HelpAt(Ctx, At) ? Hp::LimitMore(At.Kind, At.For, At.Defeats) : 0.f; }

	bool DodgeCalls() { return CVarDodgeCalls.GetValueOnGameThread() != 0; }
}
