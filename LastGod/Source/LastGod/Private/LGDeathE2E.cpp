// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGDeathE2E.h"

#if !UE_BUILD_SHIPPING
#include "LGGameMode.h"
#include "LGChapter.h"
#include "LGCharacter.h"
#include "LGHealthComponent.h"
#include "LGHUD.h"
#include "LGMenu.h"
#include "LGSave.h"
#include "LastGod.h"
#include "LGCore/LGDeath.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

namespace
{
	enum class EStep { Open, Settle, Kill1, Page1, Retry, Kill2, Page2, Chooser, Reload, Done };

	// -devDeathPart=1 with -devStart=boss: Arin falls three times at Veyr, in his phases 1, 2 and 3
	struct FVeyrRun { int32 Falls = 0; bool bDown = false, bRowsSeen = false, bTapped = false; double At = -1.0, Calm = 0.0; };

	struct FRun
	{
		FString Dir, Lines;
		int32 Part = 2, Pass = 0, Fail = 0;
		FString From = TEXT("pull"), First, Before;
		EStep Step = EStep::Open;
		double Clock = 0.0, StepAt = 0.0, KillAt = -1.0;
		bool bShot05 = false, bShot15 = false, bOpened = false;
		TWeakObjectPtr<UWorld> LastWorld;
		FVeyrRun V;

		void Check(bool bOk, const FString& What)
		{
			Lines += FString::Printf(TEXT("%s %s\n"), bOk ? TEXT("pass") : TEXT("FAIL"), *What);
			(bOk ? Pass : Fail)++;
			FFileHelper::SaveStringToFile(Lines, *FPaths::Combine(Dir, TEXT("death-checks.txt")));
			UE_LOG(LogLastGod, Log, TEXT("DeathE2E: %s %s"), bOk ? TEXT("pass") : TEXT("FAIL"), *What);
		}
		void Shot(const FString& Name) { FScreenshotRequest::RequestScreenshot(FPaths::Combine(Dir, Name + TEXT(".png")), true, false); }
		void Go(EStep S) { Step = S; StepAt = Clock; }
		double InStep() const { return Clock - StepAt; }
		void Finish()
		{
			Lines += FString::Printf(TEXT("== %d passed, %d failed\n"), Pass, Fail);
			FFileHelper::SaveStringToFile(Lines, *FPaths::Combine(Dir, TEXT("death-checks.txt")));
			Step = EStep::Done;
			FGenericPlatformMisc::RequestExit(false);
		}
	};

	UWorld* GameWorld()
	{
		if (!GEngine) return nullptr;
		for (const FWorldContext& C : GEngine->GetWorldContexts())
			if ((C.WorldType == EWorldType::Game || C.WorldType == EWorldType::PIE) && C.World()) return C.World();
		return nullptr;
	}

	ULGMenuWidget* MenuOf(UWorld* W)
	{
		const APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
		const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
		return Hud ? Hud->GetMenus() : nullptr;
	}

	bool TapRow(ULGMenuWidget* Menu, const FString& StartsWith)
	{
		const int32 Row = Menu ? Menu->FindRow(StartsWith) : -1;
		if (Row < 0) return false;
		Menu->TouchTap(Menu->RowTapPoint(Row));
		return true;
	}

	FString CurrentOf(const ALGGameMode* M)
	{
		TArray<TPair<FString, FString>> L;
		FString Cur;
		if (M) M->FallenCheckpoints(L, Cur);
		return Cur;
	}

	// the page after a defeat by Veyr: the first two times one button and one line, a tap anywhere is the next try; the
	// third time all rows
	bool TickVeyr(FRun& R, float Dt, ALGGameMode* M, ALGCharacter* A, ULGMenuWidget* Menu)
	{
		FVeyrRun& V = R.V;
		if (!M || !A || M->GetStage() != ELGStage::Boss) return true;
		if (V.At < 0.0)
		{
			// (a busy Mac: the loading card still up. Struck down under it he gets no page)
			const APlayerController* PC = Cast<APlayerController>(A->GetController());
			if (const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr; Hud && Hud->IsLoadingGateUp()) { V.Calm = 0.0; return true; }
			// (a fresh user folder: the "New controls" card would hold the world still)
			if (ULGSaveSubsystem* S = A->GetGameInstance() ? A->GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr; S && S->GetSettings()) S->GetSettings()->bNewControlsSeen = true;
			if (Menu && Menu->IsOpen()) { Menu->Close(); V.Calm = 0.0; return true; }
			// (his scene begins a moment after the map, and his show of force 0.6 s after that: 3 s of play in one piece)
			if (A->IsCinematic()) { M->SkipCinematic(); V.Calm = 0.0; return true; }
			if ((V.Calm += Dt) < 3.0) return true;
			V.At = R.Clock;
			return true;
		}
		const double T = R.Clock - V.At;
		const FString Tag = FString::Printf(TEXT("veyr%d"), V.Falls + 1);
		if (!V.bDown)
		{
			if (V.Falls > 0 && T > 0.8 && !R.bShot05) { R.bShot05 = true; R.Shot(FString::Printf(TEXT("veyr%d-next-try"), V.Falls)); }
			if (T < 3.0) return true;
			if (V.Falls > 0) M->NoteVeyrPhase(V.Falls + 1);
			R.bShot05 = false;
			V.bDown = true;
			V.At = R.Clock;
			if (!M->IsDefeatShowing()) A->DefeatForQA();
			return true;
		}
		const bool bUp = Menu && Menu->IsOpen() && Menu->GetPage() == ELGMenuPage::Fallen;
		if (!bUp)
		{
			if (T > 6.0) { R.Check(false, Tag + TEXT(": the page within 6 s of the fall")); R.Finish(); return false; }
			return true;
		}
		if (!V.bRowsSeen)
		{
			V.bRowsSeen = true;
			R.Check(T >= 1.4 && T <= 2.6, FString::Printf(TEXT("%s: the page %.2f s after the blow"), *Tag, T));
			V.At = R.Clock;
			return true;
		}
		if (T < 1.0) return true;
		const bool bAll = V.Falls >= 2;
		const FString Text = Menu->PageText();
		if (!V.bTapped)
		{
			V.bTapped = true;
			R.Shot(Tag + TEXT("-page"));
			R.Check(Menu->FindRow(UTF8_TO_TCHAR(LGCore::Death::RowRetry)) == 0, Tag + TEXT(": Try again is the first row"));
			R.Check((Menu->FindRow(UTF8_TO_TCHAR(LGCore::Death::RowTitle)) >= 0) == bAll, Tag + (bAll ? TEXT(": the way out is offered") : TEXT(": the only one")));
			UE_LOG(LogLastGod, Log, TEXT("DeathE2E: %s says: %s"), *Tag, *Text.Replace(TEXT("\n"), TEXT(" / ")));
			return true;
		}
		if (T < 1.6) return true; // (the picture first)
		Menu->TouchTap(FVector2D(5000.0, 5000.0));
		R.Check(!Menu->IsOpen() && !M->IsDefeatShowing(), Tag + TEXT(": a tap beside the rows starts the next try"));
		++V.Falls;
		V.bDown = V.bRowsSeen = V.bTapped = false;
		V.At = R.Clock;
		if (V.Falls >= 3) { R.Finish(); return false; }
		return true;
	}

	bool Tick(FRun& R, float Dt)
	{
		R.Clock += Dt;
		UWorld* W = GameWorld();
		ALGGameMode* M = W ? W->GetAuthGameMode<ALGGameMode>() : nullptr;
		ALGCharacter* A = W ? Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(W, 0)) : nullptr;
		ULGMenuWidget* Menu = MenuOf(W);
		ULGSaveSubsystem* Saves = W && W->GetGameInstance() ? W->GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
		if (R.Clock > 300.0 && R.Step != EStep::Done) { R.Check(false, TEXT("finished within 300 s")); R.Finish(); return false; }
		if (R.Part == 1) return R.Step != EStep::Done && TickVeyr(R, Dt, M, A, Menu);
		switch (R.Step)
		{
		case EStep::Open:
			// (from the title screen or any map: the part asked for, at its checkpoint)
			if (!M || !Saves || R.Clock < 3.0) return true;
			if (!R.bOpened)
			{
				R.bOpened = true;
				if (Menu && Menu->IsOpen()) Menu->Close();
				if (!Saves->HasSave()) Saves->NewGame();
				R.LastWorld = W;
				Saves->OpenChapter(W, R.Part, R.From);
				return true;
			}
			if (W != R.LastWorld.Get() && M->IsDirected()) R.Go(EStep::Settle);
			return true;
		case EStep::Settle:
			if (!M || !A) return true;
			if (A->IsCinematic()) { M->SkipCinematic(); return true; }
			if (R.InStep() < 4.0) return true;
			if (M->GetDirector())
			{
				const TArray<TPair<FString, FString>> All = M->GetDirector()->CheckpointList();
				R.Check(All.Num() >= 2, FString::Printf(TEXT("part %d has %d checkpoints"), R.Part, All.Num()));
				if (All.Num()) { R.First = All[0].Key; Saves->NoteCheckpointSeen(R.Part, R.First); }
			}
			R.Before = CurrentOf(M);
			R.Check(R.Before == R.From, FString::Printf(TEXT("started at checkpoint '%s' (asked '%s')"), *R.Before, *R.From));
			R.Go(EStep::Kill1);
			return true;
		case EStep::Kill1:
		case EStep::Kill2:
		{
			if (!A || !M) return true;
			if (R.KillAt < 0.0)
			{
				R.KillAt = R.Clock;
				R.bShot05 = R.bShot15 = false;
				if (!M->IsDefeatShowing()) A->DefeatForQA();
				R.Check(M->IsFallenMoment(), TEXT("the fall starts the death moment (not the bots' automatic respawn)"));
			}
			const double T = R.Clock - R.KillAt;
			const TCHAR* Tag = R.Step == EStep::Kill1 ? TEXT("1") : TEXT("2");
			if (T >= 0.5 && !R.bShot05) { R.bShot05 = true; R.Shot(FString::Printf(TEXT("death%s-moment-0.5s"), Tag)); R.Check(UGameplayStatics::GetGlobalTimeDilation(W) < 0.5f, TEXT("slow motion under the blow")); }
			if (T >= 1.5 && !R.bShot15) { R.bShot15 = true; R.Shot(FString::Printf(TEXT("death%s-moment-1.5s"), Tag)); }
			if (T >= 1.6) { R.KillAt = -1.0; R.Go(R.Step == EStep::Kill1 ? EStep::Page1 : EStep::Page2); }
			return true;
		}
		case EStep::Page1:
		case EStep::Page2:
		{
			const bool bUp = Menu && Menu->IsOpen() && Menu->GetPage() == ELGMenuPage::Fallen;
			if (!bUp)
			{
				if (R.InStep() > 5.0) { R.Check(false, TEXT("the YOU FELL page within 5 s of the fall")); R.Finish(); return false; }
				return true;
			}
			if (R.InStep() < 1.2) return true; // (past the page's 0.6 s tap guard, and a frame for the shot)
			const FString Text = Menu->PageText();
			if (R.Step == EStep::Page1)
			{
				R.Shot(TEXT("fallen-page"));
				R.Check(Text.StartsWith(UTF8_TO_TCHAR(LGCore::Death::Title)), TEXT("the page says YOU FELL"));
				R.Check(Menu->FindRow(UTF8_TO_TCHAR(LGCore::Death::RowRetry)) == 0, TEXT("Try again is the first row"));
				R.Check(Menu->FindRow(UTF8_TO_TCHAR(LGCore::Death::RowChoose)) == 1, TEXT("Choose checkpoint is offered (two checkpoints reached)"));
				R.Check(Menu->FindRow(UTF8_TO_TCHAR(LGCore::Death::RowTitle)) >= 1, TEXT("Title is offered"));
				Menu->TouchTap(FVector2D(5000.0, 5000.0)); // off the list
				R.Check(!Menu->IsOpen(), TEXT("a tap beside the rows is the next try (1.0.50)"));
				R.Go(EStep::Retry);
			}
			else
			{
				R.Check(TapRow(Menu, UTF8_TO_TCHAR(LGCore::Death::RowChoose)), TEXT("tapped Choose checkpoint"));
				R.Go(EStep::Chooser);
			}
			return true;
		}
		case EStep::Retry:
			if (R.InStep() < 2.0) return true;
			R.Shot(TEXT("after-retry"));
			R.Check(!(Menu && Menu->IsOpen()), TEXT("Retry closes the page"));
			R.Check(M && !M->IsDefeatShowing(), TEXT("Retry ends the death moment"));
			R.Check(A && A->GetHealth() && A->GetHealth()->GetFraction() > 0.99f, TEXT("Arin back on his feet, whole"));
			R.Check(W && FMath::IsNearlyEqual(UGameplayStatics::GetGlobalTimeDilation(W), 1.f), TEXT("the world at full speed"));
			R.Check(CurrentOf(M) == R.Before, FString::Printf(TEXT("Retry keeps the last checkpoint ('%s')"), *CurrentOf(M)));
			R.Go(EStep::Kill2);
			return true;
		case EStep::Chooser:
		{
			const bool bUp = Menu && Menu->IsOpen() && Menu->GetPage() == ELGMenuPage::FallenCheckpoints;
			if (!bUp)
			{
				if (R.InStep() > 3.0) { R.Check(false, TEXT("the chooser opens")); R.Finish(); return false; }
				return true;
			}
			if (R.InStep() < 0.6) return true;
			R.Shot(TEXT("chooser"));
			TArray<TPair<FString, FString>> List;
			FString Cur;
			M->FallenCheckpoints(List, Cur);
			R.Check(List.Num() == 2, FString::Printf(TEXT("the chooser lists only the %d reached checkpoints (the part has more)"), List.Num()));
			R.Check(List.Num() > 0 && List[0].Key == R.First, FString::Printf(TEXT("the earliest reached first ('%s')"), List.Num() ? *List[0].Key : TEXT("")));
			R.Check(Menu->FindRow(UTF8_TO_TCHAR(LGCore::Death::RowBack)) == List.Num(), TEXT("Back is the last row"));
			R.LastWorld = W;
			Menu->TouchTap(Menu->RowTapPoint(0));
			R.Go(EStep::Reload);
			return true;
		}
		case EStep::Reload:
			if (W == R.LastWorld.Get() || !M || !M->IsDirected() || !A)
			{
				if (R.InStep() > 60.0) { R.Check(false, TEXT("the part opens again within 60 s")); R.Finish(); return false; }
				return true;
			}
			if (A->IsCinematic()) { M->SkipCinematic(); return true; }
			if (R.InStep() < 3.0) return true;
			R.Shot(TEXT("after-earlier-checkpoint"));
			R.Check(CurrentOf(M) == R.First, FString::Printf(TEXT("the part opened again at the earlier checkpoint ('%s', wanted '%s')"), *CurrentOf(M), *R.First));
			R.Check(!M->IsDefeatShowing() && A->GetHealth() && A->GetHealth()->GetFraction() > 0.99f, TEXT("Arin whole at the earlier checkpoint"));
			R.Finish();
			return false;
		case EStep::Done:
			return false;
		}
		return true;
	}
}

void LGDeathE2E::Maybe(ALGGameMode* Mode)
{
	static bool bStarted = false;
	FString Dir;
#if !UE_BUILD_SHIPPING // store builds carry no test writers (Tools/shipping_strip_gate.py)
	if (bStarted || !Mode || !FParse::Value(LGLaunch::Line(), TEXT("devDeathE2E="), Dir)) return;
#else
	return;
#endif
	bStarted = true;
	TSharedRef<FRun> R = MakeShared<FRun>();
	R->Dir = Dir;
	IFileManager::Get().MakeDirectory(*Dir, true);
	FParse::Value(LGLaunch::Line(), TEXT("devDeathPart="), R->Part);
	FParse::Value(LGLaunch::Line(), TEXT("devDeathFrom="), R->From);
	UE_LOG(LogLastGod, Log, TEXT("DeathE2E: part %d from '%s' -> %s"), R->Part, *R->From, *Dir);
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([R](float Dt) { return Tick(*R, Dt); }), 0.f);
}
#else
void LGDeathE2E::Maybe(ALGGameMode*) {}
#endif
