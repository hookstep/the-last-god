// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGSandboxGameMode.h"

#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "LGAttackTokenSubsystem.h"
#include "LGCharacter.h"
#include "LGComboComponent.h"
#include "LGData.h"
#include "LGEnemy.h"
#include "LGHealthComponent.h"
#include "LGSandboxBody.h"

namespace
{
	const TCHAR* InWords(ELGFoeState S)
	{
		switch (S)
		{
		case ELGFoeState::Idle: return TEXT("waits");
		case ELGFoeState::Chase: return TEXT("walks");
		case ELGFoeState::Windup: return TEXT("WINDS UP");
		case ELGFoeState::Strike: return TEXT("STRIKES");
		case ELGFoeState::Recover: return TEXT("open");
		case ELGFoeState::Stagger: return TEXT("staggered");
		case ELGFoeState::Air: return TEXT("in the air");
		case ELGFoeState::Down: return TEXT("down");
		case ELGFoeState::Getup: return TEXT("gets up");
		case ELGFoeState::Held: return TEXT("held");
		default: return TEXT("dead");
		}
	}

	FString Name(const std::string& S) { return S.empty() || S == "None" ? FString(TEXT("-")) : FString(UTF8_TO_TCHAR(S.c_str())); }
}

void ALGSandboxHUD::Line(const FString& Text, const FLinearColor& Colour)
{
	UFont* F = GEngine->GetMediumFont();
	DrawText(Text, FLinearColor(0.f, 0.f, 0.f, 0.8f), X + 1.5f, Y + 1.5f, F, Size);
	DrawText(Text, Colour, X, Y, F, Size);
	float W = 0.f, H = 0.f;
	GetTextSize(Text, W, H, F, Size);
	Y += H * 1.12f;
}

void ALGSandboxHUD::DrawHUD()
{
	Super::DrawHUD();
	const ALGSandboxGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ALGSandboxGameMode>() : nullptr;
	if (!Mode || !Canvas) return;
	Size = FMath::Clamp(Canvas->ClipY / 560.f, 0.9f, 3.f);
	X = 18.f * Size;
	Y = 14.f * Size;
	const FLinearColor Head(1.f, 0.62f, 0.2f), Quiet(0.7f, 0.72f, 0.76f);

	Line(FString::Printf(TEXT("SANDBOX   round %d"), Mode->Round()), Head);
	Line(Mode->DataLine(), Mode->DataIsBad() ? FLinearColor(1.f, 0.2f, 0.15f) : Quiet);
	if (Mode->DataIsBad()) Line(TEXT("Mend the file and save it again: the round starts by itself."), Quiet);
	Y += 8.f * Size;

	const ALGCharacter* A = Mode->Hero();
	const ULGComboComponent* C = A ? A->GetCombo() : nullptr;
	if (A && C && A->GetHealth())
	{
		Line(TEXT("HERO"), Head);
		if (const LGCore::MoveSpec* M = C->GetCurrentMove())
		{
			Line(FString::Printf(TEXT("move  %s  %s   %.2f of %.2f s"), *Name(M->Id), *Name(M->Name), C->GetMoveTime(), M->Total), FLinearColor(1.f, 0.95f, 0.5f));
			Line(FString::Printf(TEXT("next  light: %s   heavy: %s   press from %.2f s, it starts at %.2f s"), *Name(M->NextL), *Name(M->NextH), M->ChainOpen, M->ChainAt));
		}
		else
		{
			Line(TEXT("move  none"));
			Line(TEXT("next  a light or a heavy blow begins a string"), Quiet);
		}
		Line(FString::Printf(TEXT("combo %d   fury %.0f%s   health %.0f   stamina %.0f"), C->GetComboCount(), C->GetFury(), C->IsFuryActive() ? TEXT(" (burning)") : TEXT(""), A->GetHealth()->GetHealth(), A->GetStamina()));
		Line(FString::Printf(TEXT("%s   %s%s"), A->IsGrounded() ? TEXT("on the ground") : *FString::Printf(TEXT("in the air, %.1f m up"), A->GetHeightAboveGround()), A->IsHammerOut() ? TEXT("the hammer") : TEXT("the chains"),
			A->IsDodging() ? TEXT("   rolling") : A->IsGuarding() ? TEXT("   on guard") : TEXT("")));
		Y += 8.f * Size;
	}

	const ULGAttackTokenSubsystem* Turns = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>();
	if (Turns)
	{
		Line(TEXT("FOES"), Head);
		const double Now = Turns->GetGameTime();
		for (const ALGEnemy* E : Mode->Foes())
		{
			if (!IsValid(E) || !E->GetHealth()) continue;
			// the first blow this foe has in the book: when it lands, and whether it has begun
			const LGCore::FoeBrain::StrikeBook::Entry* Next = nullptr;
			for (int I = 0; I < Turns->Book.N; ++I)
				if (Turns->Book.E[I].Foe == E->GetFoeId() && (!Next || Turns->Book.E[I].At < Next->At)) Next = &Turns->Book.E[I];
			FString T = FString::Printf(TEXT("%d %s   %.0f   %s"), E->GetFoeId(), *StaticEnum<ELGFoeKind>()->GetNameStringByValue(static_cast<int64>(E->GetKind())), E->GetHealth()->GetHealth(), InWords(E->GetFoeState()));
			if (E->GetStateTimer() > 0.f && !E->IsDead()) T += FString::Printf(TEXT(" %.2f s"), E->GetStateTimer());
			if (E->IsPressing()) T += FString::Printf(TEXT("  (%s)"), E->GetKindAttack().IsNone() ? TEXT("blow") : *E->GetKindAttack().ToString());
			if (Next && Next->bStarted && !E->IsPressing()) Next = nullptr; // (his blow has landed)
			if (Next && !E->IsDead()) T += Next->bStarted ? FString::Printf(TEXT("   HAS THE TURN, lands in %.2f s"), FMath::Max(0.0, Next->At - Now)) : FString::Printf(TEXT("   turn booked, lands in %.2f s"), FMath::Max(0.0, Next->At - Now));
			else if (!ULGAttackTokenSubsystem::Unleashed() && Turns->HoldsToken(E) && !E->IsDead()) T += TEXT("   HOLDS THE TOKEN");
			Line(T, E->IsDead() ? Quiet * 0.6f : ULGSandboxBody::StateColour(E).Desaturate(0.25f) + FLinearColor(0.2f, 0.2f, 0.2f, 1.f));

			// the same words over his head
			const FVector P = Project(E->GetActorLocation() + FVector(0.f, 0.f, 135.f));
			if (P.Z > 0.f && !E->IsDead()) DrawText(FString::Printf(TEXT("%d %s"), E->GetFoeId(), InWords(E->GetFoeState())), FLinearColor::White, P.X - 30.f * Size, P.Y, GEngine->GetMediumFont(), Size * 0.9f);
		}
		Line(FString::Printf(TEXT("turns  %s, %.2f s between two groups of blows, at most %d in one group"), ULGAttackTokenSubsystem::Unleashed() ? TEXT("everybody asks the book of blows") : TEXT("only the holder of the token may strike"), Turns->ClearGap(), Turns->GroupCap()), Quiet);
	}

	const TCHAR* Keys[] = {
		TEXT("W A S D  move     mouse  look     J or left button  light     K or right button  heavy     Space  jump, twice in the air"),
		TEXT("L  roll     Shift  run, tap to roll     Q  guard     E  pull     F  fire     R  fury     X  chains or hammer     Tab  lock on"),
		TEXT("Save Content/Data/Moveset.csv, Tuning.csv or Plugins/Sandbox/Data/Sandbox.json: the round starts again with the new numbers") };
	float W = 0.f, H = 0.f;
	GetTextSize(Keys[0], W, H, GEngine->GetMediumFont(), Size * 0.85f);
	Y = Canvas->ClipY - 3.f * H * 1.12f - 14.f * Size;
	const float Was = Size;
	Size *= 0.85f;
	for (const TCHAR* K : Keys) Line(K, Quiet);
	Size = Was;
}
