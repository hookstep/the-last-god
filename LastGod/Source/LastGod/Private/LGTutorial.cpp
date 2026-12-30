// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGTutorial.h"
#include "LGDarshanTestLoop.h"
#include "LGCore/LGFlow.h"
#include "LGKeyNames.h"
#include "LGEventsRuntime.h"
#include "Components/CapsuleComponent.h"
#include "LGCore/LGPhone.h"
#include "LastGod.h"
#include "LGAttackTokenSubsystem.h"
#include "LGCharacter.h"
#include "LGComboComponent.h"
#include "LGEnemy.h"
#include "LGGameplay.h"
#include "LGHUD.h"
#include "LGHealthComponent.h"
#include "LGSave.h"
#include "LGTouch.h"
#include "LGGameMode.h"
#include "LGPuzzle.h"
#include "LGChapter.h"
#include "LGCore/LGGuides.h"
#include "LGCore/LGReviewRule.h"
#include "LGReview.h"
#include "LGHelpRuntime.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"

// (the first hard moment for a new player): one raider strikes while a button is taught, DODGE is lit in its own colour and
// answers every press, the steps are short, the last raider can fall and no line of the story lies over a lesson
static TAutoConsoleVariable<int32> CVarLessonPace(TEXT("lg.LessonPace"), 1, TEXT("1.0.50: the first raid teaches at a pace: one raider strikes, short steps, DODGE lit and always answering (0: 1.0.49)"));

namespace
{
	bool ShortLessons() { return CVarLessonPace.GetValueOnGameThread() != 0; }
	const FLinearColor LessonColor(1.f, 0.74f, 0.46f, 1.f);
	int32 Count(const ALGCharacter* A, const TCHAR* Id) { return A ? A->GetActionCounts().FindRef(Id) : 0; }
}

TStatId ULGTutorialSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULGTutorialSubsystem, STATGROUP_Tickables);
}

bool ULGTutorialSubsystem::IsAutomatedRun()
{
	// the darshan's test loop (no lessons, no first-launch pages; LGDarshanTestLoop.h), every build
	if (LGDarshanTestLoop::Active()) return true;
#if !UE_BUILD_SHIPPING // store builds carry no test writers (Tools/shipping_strip_gate.py)
	const TCHAR* C = LGLaunch::Line();
	FString Dir;
	for (const TCHAR* Key : { TEXT("devBot="), TEXT("devChapterBot="), TEXT("devPeek="), TEXT("devQA="), TEXT("devMusicQA="), TEXT("devTouchBot="), TEXT("devSaveCheck="), TEXT("devBenchmark="), TEXT("devStartTour="), TEXT("devAirTour="), TEXT("devLookTour="), TEXT("devEyeTour="), TEXT("devAirPose="), TEXT("devSolidSweep="), TEXT("devFallTour="), TEXT("devCamSolidTour=") })
		if (FParse::Value(C, Key, Dir)) return true;
	return FParse::Param(C, TEXT("devShots"));
#else
	// (a store build's only automated run: the benchmark, its Benchmark.txt trigger appended to the command line)
	FString Dir;
	return FParse::Value(LGLaunch::Line(), TEXT("devBenchmark="), Dir);
#endif
}

bool ULGTutorialSubsystem::Wanted(const UWorld* World)
{
	const TCHAR* C = LGLaunch::Line();
	if (FParse::Param(C, TEXT("devTutorial"))) return true;
	// the bots play from a clean slate and must not wait on a lesson
#if !UE_BUILD_SHIPPING // store builds carry no test writers (Tools/shipping_strip_gate.py)
	FString Dir;
	for (const TCHAR* Key : { TEXT("devBot="), TEXT("devChapterBot="), TEXT("devPeek="), TEXT("devQA="), TEXT("devMusicQA="), TEXT("devTouchBot="), TEXT("devSaveCheck="), TEXT("devBenchmark="), TEXT("devStartTour="), TEXT("devAirTour="), TEXT("devLookTour="), TEXT("devEyeTour="), TEXT("devAirPose="), TEXT("devSolidSweep="), TEXT("devFallTour="), TEXT("devCamSolidTour=") })
		if (FParse::Value(C, Key, Dir)) return false;
	if (FParse::Param(C, TEXT("devShots")) || FParse::Param(C, TEXT("devNoTutorial"))) return false;
#else
	if (IsAutomatedRun()) return false;
#endif
	const UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	const ULGSaveSubsystem* S = GI ? GI->GetSubsystem<ULGSaveSubsystem>() : nullptr;
	return !(S && S->GetSettings() && S->GetSettings()->bTutorialDone);
}

ALGCharacter* ULGTutorialSubsystem::Arin() const
{
	return Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
}

void ULGTutorialSubsystem::Highlight(FName Action) const
{
	const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
	if (ULGTouchWidget* T = Hud ? Hud->GetTouch() : nullptr) T->SetHighlight(Action);
}

void ULGTutorialSubsystem::BeginWalk()
{
	if (!Wanted(GetWorld()) || Lesson != ELGLesson::None) return;
	// Simple: the practice's first step (the stick only on screen)
	if (SimpleWanted()) { bSimpleRun = true; Lesson = ELGLesson::Simple; GoStep(LGCore::Controls::EStep::Move); return; }
	Go(ELGLesson::Walk);
}

void ULGTutorialSubsystem::BeginRaid()
{
	if (!Wanted(GetWorld())) return;
	if (bSimpleRun || SimpleWanted())
	{
		bSimpleRun = true;
		Lesson = ELGLesson::Simple;
		bPacedRaid = ShortLessons() && ULGSaveSubsystem::Difficulty(this) != LGCore::Difficulty::EMode::Godslayer;
		GoStep(LGCore::Controls::EStep::Attack);
		Pause = 0.8f; // (the raid's cutscene hands over first)
		return;
	}
	Go(ELGLesson::Wait);
}

bool ULGTutorialSubsystem::HoldsLastRaider() const
{
	return IsTeaching() && (Lesson != ELGLesson::Simple || LGCore::Controls::FatherWaits(Step, bRetried, ShortLessons()));
}

void ULGTutorialSubsystem::RaidWon()
{
	if (Lesson != ELGLesson::Simple || !IsTeaching()) return;
	if (ULGSaveSubsystem* S = GetWorld()->GetGameInstance()->GetSubsystem<ULGSaveSubsystem>())
		if (S->GetSettings()) { S->GetSettings()->bTutorialDone = true; S->GetSettings()->bSimplePracticeDone = true; S->SaveSettings(); }
	UE_LOG(LogLastGod, Log, TEXT("Tutorial: the raid is won in the middle of a lesson: the practice is done"));
}

void ULGTutorialSubsystem::Abort()
{
	if (ALGCharacter* A = Arin()) A->SetPreferPull(false);
	if (bSlowed) UGameplayStatics::SetGlobalTimeDilation(this, 1.f);
	bSlowed = false;
	// (a defeat, the raid won, another stage: all come through here, and the turns go with the practice)
	if (bPacedRaid)
		if (ULGAttackTokenSubsystem* Foes = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>()) Foes->ClearPace();
	bPacedRaid = false;
	if (Lesson != ELGLesson::None && Lesson != ELGLesson::Done) UE_LOG(LogLastGod, Log, TEXT("Tutorial: stopped at lesson %d"), static_cast<int32>(Lesson));
	Lesson = ELGLesson::None;
	// (Simple: a practice cut short shows every button: nothing stays hidden after the raid)
	Step = LGCore::Controls::EStep::Done;
	Highlight(NAME_None);
	if (ALGHUD* Hud = Cast<ALGHUD>(UGameplayStatics::GetPlayerController(this, 0) ? UGameplayStatics::GetPlayerController(this, 0)->GetHUD() : nullptr))
		if (ULGTouchWidget* T = Hud->GetTouch()) T->SetGhost(false);
}

void ULGTutorialSubsystem::Go(ELGLesson Next)
{
	ALGCharacter* A = Arin();
	ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>();
	const bool bPhone = LGTouch::IsOn();
	if (IsTeaching()) ++Finished;
	Lesson = Next;
	{
		static const TCHAR* const LessonKeys[] = { nullptr, TEXT("tut_walk"), TEXT("tut_wait"), TEXT("tut_combo"), TEXT("tut_pull"), TEXT("tut_dodge"), TEXT("tut_done"), nullptr };
		const int32 I = static_cast<int32>(Next);
		if (I >= 0 && I < UE_ARRAY_COUNT(LessonKeys) && LessonKeys[I]) LGEventsRuntime::StageReached(1, LessonKeys[I]);
	}
	LessonTime = 0.f;
	Pause = 0.f;
	bTooLate = false;
	UE_LOG(LogLastGod, Log, TEXT("Tutorial: lesson %d"), static_cast<int32>(Next));
	switch (Next)
	{
	case ELGLesson::Walk:
		WalkFrom = A ? A->GetActorLocation() : FVector::ZeroVector;
		WalkYaw = A && A->GetController() ? static_cast<float>(A->GetControlRotation().Yaw) : 0.f;
		WalkTurned = 0.f;
		Highlight(TEXT("Stick"));
		if (P) P->Toast(bPhone ? TEXT("Drag on the left side to walk · drag on the right side to look around") : TEXT("W A S D to walk · move the mouse to look around"), LessonColor, 6.f);
		break;
	case ELGLesson::Combo:
		Highlight(TEXT("IA_Light"));
		if (P) P->Toast(TEXT("Practice 1 of 3: the combo"), LessonColor, 3.f);
		break;
	case ELGLesson::Pull:
		PullsAt = A ? A->GetPullsLanded() : 0;
		Highlight(TEXT("IA_Pull"));
		if (A) A->SetPreferPull(true);
		BringRaiderIntoOpen();
		if (P) P->Toast(TEXT("Practice 2 of 3: the Tether Pull"), LessonColor, 3.f);
		break;
	case ELGLesson::Dodge:
		if (A) A->SetPreferPull(false);
		SlipsAt = Count(A, TEXT("slip"));
		RollsAt = Count(A, TEXT("roll")) + Count(A, TEXT("sidestep"));
		HurtAt = Count(A, TEXT("hurt"));
		Highlight(TEXT("IA_Roll"));
		if (P) P->Toast(TEXT("Practice 3 of 3: dodge timing"), LessonColor, 3.f);
		break;
	case ELGLesson::Done:
		Highlight(NAME_None);
		if (A) A->SetPreferPull(false);
		if (bSlowed) { UGameplayStatics::SetGlobalTimeDilation(this, 1.f); bSlowed = false; }
		if (P) P->Toast(TEXT("You are ready. Defend the village!"), LessonColor, 3.5f);
		if (ULGSaveSubsystem* S = GetWorld()->GetGameInstance()->GetSubsystem<ULGSaveSubsystem>())
			if (S->GetSettings()) { S->GetSettings()->bTutorialDone = true; S->SaveSettings(); }
		break;
	default:
		Highlight(NAME_None);
		break;
	}
}

FText ULGTutorialSubsystem::GetLine() const
{
	const bool bPhone = LGTouch::IsOn();
	// Simple: one short line per step (LGControlsWire::StepLine), English or Hinglish
	if (Lesson == ELGLesson::Simple)
	{
		const UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
		const ULGSaveSubsystem* S = GI ? GI->GetSubsystem<ULGSaveSubsystem>() : nullptr;
		const bool bHinglish = S && S->GetSettings() && S->GetSettings()->PracticeLanguage == 1;
		return FText::FromString(UTF8_TO_TCHAR(LGCore::Wire::StepLine(Step, bHinglish, bRetried).c_str()));
	}
	// the key named is the key bound (it named the L key for the light blow: L is the roll, light is J)
	const LGCore::Wire::EInput In = bPhone ? LGCore::Wire::EInput::Touch : LGKeyNames::Input();
	const LGCore::Wire::KeyNames Keys = LGKeyNames::Now(this);
	auto Line = [&](LGCore::Wire::EPractice P) { return FText::FromString(UTF8_TO_TCHAR(LGCore::Wire::PracticeLine(P, In, Keys).c_str())); };
	switch (Lesson)
	{
	case ELGLesson::Combo:
		return Line(LGCore::Wire::EPractice::Combo);
	case ELGLesson::Pull:
		return Line(LGCore::Wire::EPractice::Pull);
	case ELGLesson::Dodge:
		if (bTooLate) return FText::FromString(TEXT("Too late: watch the raider's swing and try again"));
		if (bSlowed) return Line(LGCore::Wire::EPractice::DodgeNow);
		return FText::FromString(TEXT("Practice 3/3 · A raider will strike: dodge just before the blow lands"));
	default:
		return FText::GetEmpty();
	}
}

void ULGTutorialSubsystem::Tick(float DeltaTime)
{
	// (Godslayer chosen in the pause menu: no turns from now on, also when the lessons are over and the raid goes on)
	if (bPacedRaid && ULGSaveSubsystem::Difficulty(this) == LGCore::Difficulty::EMode::Godslayer)
	{
		if (ULGAttackTokenSubsystem* Turns = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>()) Turns->ClearPace();
		bPacedRaid = false;
	}
	if (Lesson == ELGLesson::None || Lesson == ELGLesson::Done) return;
	ALGCharacter* A = Arin();
	ULGAttackTokenSubsystem* Foes = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>();
	if (!A || !Foes) return;
	if (Lesson == ELGLesson::Simple) { TickSimple(DeltaTime, A, Foes->GetAlive()); return; }
	// (time slowed for the dodge: the lesson's own clock runs on real seconds)
	const float Dt = bSlowed ? DeltaTime / FMath::Max(0.05f, UGameplayStatics::GetGlobalTimeDilation(this)) : DeltaTime;
	LessonTime += Dt;
	if (A->IsCinematic() && Lesson != ELGLesson::Walk) return;
	const TArray<ALGEnemy*> Alive = Foes->GetAlive();
	if (Lesson != ELGLesson::Walk && Lesson != ELGLesson::Wait && Alive.Num() == 0) { Go(ELGLesson::Done); return; }
	// the raiders hold back while a lesson that is not about them is on
	if (Lesson == ELGLesson::Wait || Lesson == ELGLesson::Combo || Lesson == ELGLesson::Pull) Foes->HoldBack(0.6f);
	// and the last raider is kept on its feet until the dodge has been practised (a raid won mid-lesson ended it untaught)
	if (IsTeaching() && Alive.Num() == 1)
		if (ULGHealthComponent* H = Alive[0]->GetHealth(); H && !H->IsDead() && H->GetHealth() < H->GetMaxHealth() * 0.5f) H->Heal(H->GetMaxHealth() * 0.5f - H->GetHealth());
	if (Pause > 0.f) { Pause -= Dt; return; }
	// (the lessons' rules: LGCore::NextLesson, checked by the engine-free tests)
	LGCore::LessonState State;
	State.ComboCount = A->GetCombo() ? A->GetCombo()->GetComboCount() : 0;
	State.PullsLanded = A->GetPullsLanded();
	State.PullsAt = PullsAt;
	State.Slips = Count(A, TEXT("slip"));
	State.SlipsAt = SlipsAt;
	State.Rolls = Count(A, TEXT("roll")) + Count(A, TEXT("sidestep"));
	State.RollsAt = RollsAt;
	State.bSlowed = bSlowed;
	State.FoesAlive = Alive.Num();
	State.Time = LessonTime;
	switch (Lesson)
	{
	case ELGLesson::Walk:
	{
		// a hint, nothing waits: it goes once Arin has walked 3 m and the view has turned 40 degrees (or after 25 s)
		const float Yaw = A->GetController() ? static_cast<float>(A->GetControlRotation().Yaw) : WalkYaw;
		WalkTurned += FMath::Abs(FMath::FindDeltaAngleDegrees(WalkYaw, Yaw));
		WalkYaw = Yaw;
		if ((FVector::Dist2D(A->GetActorLocation(), WalkFrom) > 300.f && WalkTurned > 40.f) || LessonTime > 25.f)
		{
			Lesson = ELGLesson::None;
			Highlight(NAME_None);
		}
		break;
	}
	case ELGLesson::Wait:
		if (LessonTime > 0.8f && Alive.Num() > 0) Go(ELGLesson::Combo);
		break;
	case ELGLesson::Combo:
		if (LGCore::NextLesson(LGCore::ELesson::Combo, State) == LGCore::ELesson::Pull || LessonTime > LGCore::LessonTimeout(LGCore::ELesson::Combo))
		{
			if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>()) P->Toast(TEXT("A combo!"), LessonColor, 1.6f);
			Go(ELGLesson::Pull);
			Pause = 1.2f;
		}
		break;
	case ELGLesson::Pull:
		if (LGCore::NextLesson(LGCore::ELesson::Pull, State) == LGCore::ELesson::Dodge || LessonTime > LGCore::LessonTimeout(LGCore::ELesson::Pull))
		{
			if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>()) P->Toast(TEXT("Pulled in!"), LessonColor, 1.6f);
			Go(ELGLesson::Dodge);
			Pause = 1.2f;
		}
		break;
	case ELGLesson::Dodge:
	{
		// a raider's blow coming at Arin: time slows to a crawl until he dodges (or the blow lands)
		const ALGEnemy* Swing = nullptr;
		for (const ALGEnemy* E : Alive)
			if ((E->GetFoeState() == ELGFoeState::Windup || (E->GetFoeState() == ELGFoeState::Strike && E->GetAttackTime() < 0.06f)) && FVector::Dist2D(E->GetActorLocation(), A->GetActorLocation()) < 420.f) { Swing = E; break; }
		const bool bLate = Swing && (Swing->GetFoeState() == ELGFoeState::Strike || Swing->GetStateTimer() < 0.35f);
		if (bLate && !bSlowed) { UGameplayStatics::SetGlobalTimeDilation(this, 0.12f); bSlowed = true; bTooLate = false; }
		else if (!Swing && bSlowed) { UGameplayStatics::SetGlobalTimeDilation(this, 1.f); bSlowed = false; }
		const int32 Slips = Count(A, TEXT("slip")), Rolls = Count(A, TEXT("roll")) + Count(A, TEXT("sidestep")), Hurt = Count(A, TEXT("hurt"));
		State.Slips = Slips; State.Rolls = Rolls; State.bSlowed = bSlowed;
		if (LGCore::NextLesson(LGCore::ELesson::Dodge, State) == LGCore::ELesson::Done || LessonTime > LGCore::LessonTimeout(LGCore::ELesson::Dodge))
		{
			if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>()) P->Toast(Slips > SlipsAt ? TEXT("A perfect dodge: the raider is open") : TEXT("Dodged!"), LessonColor, 2.f);
			Go(ELGLesson::Done);
		}
		else if (Hurt > HurtAt)
		{
			// the blow landed: try again with the next one
			HurtAt = Hurt;
			RollsAt = Rolls;
			bTooLate = true;
			if (bSlowed) { UGameplayStatics::SetGlobalTimeDilation(this, 1.f); bSlowed = false; }
		}
		else if (Rolls > RollsAt) RollsAt = Rolls; // a roll with no blow coming teaches nothing: wait for the swing
		break;
	}
	default:
		break;
	}
}

// (the Tether Pull practice wedged the player in a hut's corner for 45 s): the nearest raider is set
// down in open ground 8 m ahead of Arin along his view, so the chain has a clear line to it
void ULGTutorialSubsystem::BringRaiderIntoOpen()
{
	ALGCharacter* A = Arin();
	const ULGAttackTokenSubsystem* Foes = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>();
	ALGEnemy* E = A ? A->NearestFoe(4000.f) : nullptr;
	if (!A || !E || !Foes) return;
	const FRotator Yaw(0.f, A->GetControlRotation().Yaw, 0.f);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LGTutorialOpen), true);
	Q.AddIgnoredActor(A);
	Q.AddIgnoredActor(E);
	// the first of a few headings with 8 m clear in a line from Arin and ground under the spot
	for (const float Turn : { 0.f, 30.f, -30.f, 60.f, -60.f, 90.f, -90.f, 180.f })
	{
		const FVector Dir = (Yaw + FRotator(0.f, Turn, 0.f)).Vector();
		const FVector From = A->GetActorLocation() + FVector(0.f, 0.f, 60.f);
		const FVector To = From + Dir * 800.f;
		// (nor through the father, whom no sweep sees)
		if (const ALGGameMode* Mode = GetWorld()->GetAuthGameMode<ALGGameMode>(); Mode && Mode->FatherInWay(From, To)) continue;
		FHitResult Block;
		if (GetWorld()->SweepSingleByChannel(Block, From, To, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(60.f), Q)) continue;
		FHitResult Ground;
		if (!GetWorld()->LineTraceSingleByChannel(Ground, To + FVector(0.f, 0.f, 400.f), To - FVector(0.f, 0.f, 1500.f), ECC_Pawn, Q)) continue;
		const float Half = E->GetCapsuleComponent() ? E->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
		const float Rad = E->GetCapsuleComponent() ? E->GetCapsuleComponent()->GetScaledCapsuleRadius() : 40.f;
		// (and the spot itself clear of carts, barrels and walls, with a hand's width to spare)
		if (GetWorld()->OverlapAnyTestByChannel(Ground.ImpactPoint + FVector(0.f, 0.f, Half + 8.f), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(Rad + 25.f, Half), Q)) continue;
		E->SetActorLocation(Ground.ImpactPoint + FVector(0.f, 0.f, Half + 5.f), false, nullptr, ETeleportType::TeleportPhysics);
		E->SetActorRotation(FRotator(0.f, (A->GetActorLocation() - E->GetActorLocation()).Rotation().Yaw, 0.f));
		UE_LOG(LogLastGod, Log, TEXT("Tutorial: a raider set down 8 m out in the open (heading %+.0f) for the Tether Pull"), Turn);
		return;
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// 1.0.31 Simple practice (spec section 6): the steps, their timeouts and the buttons each one shows are
// LGCore::Controls::NextStep / StepTimeout / TaughtMask; the lines are LGCore::Wire::StepLine

bool ULGTutorialSubsystem::SimpleWanted() const
{
	return LGTouch::IsSimple();
}

unsigned ULGTutorialSubsystem::GetTaughtMask() const
{
	// the practice hides no button: a hidden one could be the only way on (USE at a prompt). It teaches by the
	// highlight and the ghost thumb; every button the player owns is always on screen
	return ~0u;
}

int32 ULGTutorialSubsystem::Lights(const ALGCharacter* A, bool bHeavy) const
{
	// the light (or heavy) blows struck so far: the combo's use counts, by each move's last press (LGControlsWire)
	const ULGComboComponent* Combo = A ? A->GetCombo() : nullptr;
	if (!Combo) return 0;
	const int Want = static_cast<int>(bHeavy ? LGCore::Guides::EMove::Heavy : LGCore::Guides::EMove::Attack);
	int32 N = 0;
	for (const TPair<FString, int32>& It : Combo->GetUseCounts())
		if (const LGCore::MoveSpec* M = Combo->GetTable().Find(TCHAR_TO_UTF8(*It.Key)))
			if (LGCore::Wire::MoveOfInput(M->Input) == Want) N += It.Value;
	return N;
}

void ULGTutorialSubsystem::HighlightStep()
{
	// (the touch layer's Simple control names, in LGCore::Controls::ETouch order)
	static const TCHAR* Names[] = { TEXT("Attack"), TEXT("Dodge"), TEXT("Fire"), TEXT("Context"), TEXT("Fury"), TEXT("Pause"), TEXT("Heavy"), TEXT("Block"), TEXT("Jump"), TEXT("Pull"), TEXT("Use"), TEXT("Look"), TEXT("Weapon") };
	static_assert(UE_ARRAY_COUNT(Names) == static_cast<int32>(LGCore::Controls::ETouch::Count), "a name per Simple button");
	const int32 B = LGCore::Wire::StepButton(Step);
	// (DODGE is lit by AskDodge, TickSimple, in its own cool colour and not in ATTACK's: no other light may be on)
	if (Step == LGCore::Controls::EStep::Dodge && ShortLessons() && LGHelp::DodgeCalls()) { Highlight(NAME_None); return; }
	Highlight(B == -1 ? FName(TEXT("Stick")) : B >= 0 && B < UE_ARRAY_COUNT(Names) ? FName(Names[B]) : NAME_None);
}

bool ULGTutorialSubsystem::QuietsStory() const
{
	return Lesson == ELGLesson::Simple && IsTeaching() && ShortLessons() && LGTouch::IsOn();
}

int32 ULGTutorialSubsystem::LessonButton() const
{
	return Lesson == ELGLesson::Simple && IsTeaching() ? FMath::Max(-1, static_cast<int32>(LGCore::Wire::StepButton(Step))) : -1;
}

// whose turn it is to strike in the first raid, by the step now taught
void ULGTutorialSubsystem::TakeTurns()
{
	ULGAttackTokenSubsystem* Foes = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>();
	if (!bPacedRaid || !Foes) return;
	const LGCore::Controls::LessonTurns T = LGCore::Controls::PracticeTurns(Step, false);
	// (DODGE goes on with ATTACK's turns: a pace set anew would forget when the last blow began)
	if (Step != LGCore::Controls::EStep::Dodge) Foes->SetPace(T.Strikers, T.Gap);
	if (T.Hold > 0.f) Foes->HoldPace(T.Hold);
}

void ULGTutorialSubsystem::GoStep(LGCore::Controls::EStep Next)
{
	using LGCore::Controls::EStep;
	ALGCharacter* A = Arin();
	if (Step != EStep::Done && Step != EStep::Move && Next != Step) ++Finished;
	Step = Next;
	// which practice steps players reach (anonymous; tells a quit in the practice from a quit after it)
	{
		static const TCHAR* const StepKeys[] = { TEXT("tut_move"), TEXT("tut_attack"), TEXT("tut_heavy"), TEXT("tut_dodge"), TEXT("tut_guard"), TEXT("tut_pull"), TEXT("tut_target"), TEXT("tut_done") };
		const int32 I = static_cast<int32>(Next);
		if (I >= 0 && I < UE_ARRAY_COUNT(StepKeys)) LGEventsRuntime::StageReached(1, StepKeys[I]);
	}
	LessonTime = 0.f;
	bRetried = false;
	if (const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
		if (const ALGHUD* Hud = Cast<ALGHUD>(PC->GetHUD()))
			if (ULGTouchWidget* T = Hud->GetTouch())
			{
				// (the thumb shows on DODGE and PULL at once, not 15 s later)
				T->SetGhost(ShortLessons() && (Next == EStep::Dodge || Next == EStep::Context));
				At.Picks = T->TapPicks;
			}
	TakeTurns();
	At.Lights = Lights(A, false);
	At.Heavies = Lights(A, true);
	At.Rolls = Count(A, TEXT("roll")) + Count(A, TEXT("sidestep")) + Count(A, TEXT("slip"));
	At.Guards = Count(A, TEXT("block")) + Count(A, TEXT("parry"));
	// a PULL that starts on the raider teaches the button, whether or not the hook bites
	At.Pulls = A ? A->GetPullsStarted() + A->GetPracticePullPresses() : 0;
	StepFrom = A ? A->GetActorLocation() : FVector::ZeroVector;
	UE_LOG(LogLastGod, Log, TEXT("Tutorial: simple step %d"), static_cast<int32>(Next));
	// the PULL step: PULL always pulls and a raider stands in the open (round 24's fix, kept)
	if (A) A->SetPreferPull(Next == EStep::Context);
	if (Next == EStep::Context) BringRaiderIntoOpen();
	if (Next == EStep::Done)
	{
		Lesson = ELGLesson::Done;
		Highlight(NAME_None);
		const ULGSaveSubsystem* S0 = GetWorld()->GetGameInstance()->GetSubsystem<ULGSaveSubsystem>();
		const bool bHinglish = S0 && S0->GetSettings() && S0->GetSettings()->PracticeLanguage == 1;
		if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>()) P->Toast(UTF8_TO_TCHAR(LGCore::Wire::StepLine(EStep::Done, bHinglish, false).c_str()), LessonColor, 3.5f);
		if (ULGSaveSubsystem* S = GetWorld()->GetGameInstance()->GetSubsystem<ULGSaveSubsystem>())
			if (S->GetSettings()) { S->GetSettings()->bTutorialDone = true; S->GetSettings()->bSimplePracticeDone = true; S->SaveSettings(); }
		return;
	}
	HighlightStep();
}

#if !UE_BUILD_SHIPPING
// QA: does DODGE answer a slow thumb with the stick at rest? One press on the real button through the touch layer
void ULGTutorialSubsystem::PressForQA(float Dt, const ALGCharacter* A, ULGTouchWidget* Touch)
{
	if (PressHold < 0.f)
	{
		PressHold = 0.f;
		FParse::Value(LGLaunch::Line(), TEXT("devLessonPress="), PressHold);
		FParse::Value(LGLaunch::Line(), TEXT("devLessonPressAt="), PressAt);
	}
	if (PressHold <= 0.f || !Touch || bPressDone) return;
	const int32 Btn = Touch->FindControl(TEXT("Dodge"));
	auto Send = [&](int32 Phase)
	{
		const FGeometry& G = Touch->GetLastGeometry();
		const FVector2D At = G.LocalToAbsolute(Touch->ControlCentre(Btn));
		Touch->HandleTouch(Phase, G, FPointerEvent(0u, 7u, At, At, 1.f, Phase != 2, false, false));
	};
	const int32 Rolls = Count(A, TEXT("roll"));
	if (PressAge < 0.f)
	{
		if (Step != LGCore::Controls::EStep::Dodge || LessonTime < PressAt || Btn < 0) return;
		PressRolls = Rolls;
		PressAge = 0.f;
		bPressDown = true;
		Send(0);
		UE_LOG(LogLastGod, Log, TEXT("LessonPress: the thumb comes down on DODGE %.2f s into its lesson"), LessonTime);
		return;
	}
	PressAge += Dt;
	if (bPressDown && PressAge >= PressHold - 0.001f) { Send(2); bPressDown = false; }
	if (Rolls > PressRolls || PressAge > 2.f)
	{
		if (bPressDown) return; // (the thumb goes up first)
		bPressDone = true;
		UE_LOG(LogLastGod, Log, TEXT("LessonPress: held %.2f s, %s"), PressHold, Rolls > PressRolls ? TEXT("he rolled") : TEXT("NO roll"));
	}
}
#endif

void ULGTutorialSubsystem::TickSimple(float Dt, ALGCharacter* A, const TArray<ALGEnemy*>& Alive)
{
	using namespace LGCore::Controls;
	ULGAttackTokenSubsystem* Foes = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>();
	if (Step == EStep::Done) return;
	if (A->IsCinematic() && Step != EStep::Move) return;
	LessonTime += Dt;
	// the raiders hold back while a step is learnt (PracticeHolds; 1.0.39 build 148: they come in for 3 s after each step
	// the player has done; not held while the block is taught, it needs a blow); the last one stays on his feet
	const bool bShort = ShortLessons();
	if (Foes && PracticeHolds(Step, LessonTime, bRetried, bShort)) Foes->HoldBack(0.5f);
	// (and the practice never kills him: a new player is kept at a quarter of his health or more until it ends)
	if (Step != EStep::Move)
		if (ULGHealthComponent* H = A->GetHealth(); H && !H->IsDead() && H->GetHealth() < H->GetMaxHealth() * 0.25f) H->Heal(H->GetMaxHealth() * 0.25f - H->GetHealth());
	// (and only while DODGE and PULL are first shown, LastRaiderStays)
	if (LastRaiderStays(Step, bRetried, bShort) && Alive.Num() == 1)
		if (ULGHealthComponent* H = Alive[0]->GetHealth(); H && !H->IsDead() && H->GetHealth() < H->GetMaxHealth() * 0.5f) H->Heal(H->GetMaxHealth() * 0.5f - H->GetHealth());
	ULGTouchWidget* Touch = nullptr;
	if (const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
		if (const ALGHUD* Hud = Cast<ALGHUD>(PC->GetHUD())) Touch = Hud->GetTouch();
	if (Step == EStep::Dodge && bShort)
	{
		// "DODGE is wanted now": lit, and every press rolls as the thumb comes down, however long it stays
		if (Touch) Touch->AskDodge();
		if (A->GetStamina() < DodgeStamina) A->SetStamina(DodgeStamina);
	}
#if !UE_BUILD_SHIPPING
	PressForQA(Dt, A, Touch);
#endif
	if (Pause > 0.f) { Pause -= Dt; return; }
	StepIn In;
	In.Moved = static_cast<float>(FVector::Dist2D(A->GetActorLocation(), StepFrom) / 100.0);
	In.Lights = Lights(A, false) - At.Lights;
	In.Heavies = Lights(A, true) - At.Heavies;
	In.Rolls = Count(A, TEXT("roll")) + Count(A, TEXT("sidestep")) + Count(A, TEXT("slip")) - At.Rolls;
	In.Guards = Count(A, TEXT("block")) + Count(A, TEXT("parry")) - At.Guards;
	In.Pulls = A->GetPullsStarted() + A->GetPracticePullPresses() - At.Pulls;
	if (bPacedRaid && Foes && SwingsWait(Step, In.Lights, LessonTime)) Foes->HoldPace(0.3f);
	In.Picks = Touch ? Touch->TapPicks - At.Picks : 0;
	In.Foes = Step == EStep::Move ? 1 : Alive.Num();
	In.Time = LessonTime;
	In.bRetried = bRetried;
	In.bShort = bShort;
	const EStep Next = NextStep(Step, In);
	if (Next == Step)
	{
		// the first timeout: once more, with a ghost thumb on the button (the second moves on: NextStep)
		if (LessonTime >= StepTimeout(Step, bShort) && !bRetried)
		{
			bRetried = true;
			LessonTime = 0.f;
			if (Touch) Touch->SetGhost(true);
			UE_LOG(LogLastGod, Log, TEXT("Tutorial: simple step %d timed out once: again, with the ghost thumb"), static_cast<int32>(Step));
		}
		return;
	}
	// run out, undone, and not shown again: which button was not found
	const bool bUndone = LessonTime >= StepTimeout(Step, bShort) || (Step == EStep::Dodge && In.Rolls < 1);
	if (const char* Late = LateKey(Step); Late && In.Foes > 0 && bUndone) LGEventsRuntime::MomentReached(1, UTF8_TO_TCHAR(Late));
	// the walk done before the raid: the stick stays the only control until the raid begins
	if (Step == EStep::Move && Alive.Num() == 0)
	{
		Lesson = ELGLesson::None;
		Highlight(NAME_None);
		if (Touch) Touch->SetGhost(false);
		return;
	}
	if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>(); P && !bUndone && Next != EStep::Done && Step != EStep::Move) P->Toast(TEXT("Good!"), LessonColor, 1.2f);
	GoStep(Next);
	Pause = 0.6f;
}

// ---------------------------------------------------------------------------------------------------------------------
// 1.0.31 guides after the practice: struggle hints (LGControlsWire::HintTracker over LGGuides), one-time cards, death tips

TStatId ULGGuideSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULGGuideSubsystem, STATGROUP_Tickables);
}

void ULGGuideSubsystem::Card(LGCore::Wire::ECard C, ULGSettingsSave* Set)
{
	const int32 Bit = 1 << static_cast<int32>(C);
	if (!Set || (Set->CardsSeen & Bit)) return;
	// not under a store's own card: one of ours that is due then waits (it is not marked seen)
	if (!LGCore::ReviewRule::CardClearOfAsk(LGReview::SecondsSinceAsk())) return;
	// nor in the way of a good moment that waits (the first raid's win: LGCore::Flow::CardsWaitForAsk)
	if (LGCore::Flow::CardsWaitForAsk(LGReview::IsPending(), LGReview::SecondsSinceMoment())) return;
	Set->CardsSeen |= Bit;
	if (ULGSaveSubsystem* S = GetWorld()->GetGameInstance()->GetSubsystem<ULGSaveSubsystem>()) S->SaveSettings();
	if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>())
		P->Toast(UTF8_TO_TCHAR(LGCore::Wire::CardLine(C, Set->PracticeLanguage == 1).c_str()), LessonColor, 5.f);
	++CardsShown;
	LastCardAt = GetWorld()->GetTimeSeconds();
	UE_LOG(LogLastGod, Log, TEXT("Guides: card %d"), static_cast<int32>(C));
}

void ULGGuideSubsystem::Tick(float DeltaTime)
{
	using LGCore::Guides::EMove;
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld() || ULGTutorialSubsystem::IsAutomatedRun()) return;
	ALGCharacter* A = Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	ULGSaveSubsystem* Saves = World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
	ULGSettingsSave* Set = Saves ? Saves->GetSettings() : nullptr;
	DeathAge += FMath::Min(static_cast<float>(FApp::GetDeltaTime()), 0.1f);
	if (!A || !Set || !A->GetHealth()) return;
	const ALGGameMode* Mode = World->GetAuthGameMode<ALGGameMode>();
	if (Mode && Mode->IsMenuBackdrop()) return;
	const bool bTouch = LGTouch::IsOn();
	const bool bHinglish = Set->PracticeLanguage == 1;
	if (!bInit)
	{
		bInit = true;
		Tracker.St.Learned = static_cast<unsigned>(Set->HintsLearned);
		NotesSeen = A->GetActionCounts();
		if (const ULGComboComponent* C0 = A->GetCombo()) UseSeen = C0->GetUseCounts();
		Seed = FMath::Rand();
	}
	// the moves used since the last frame: Arin's own notes ("roll", "parry", "fury_r") and the combo's moves by input
	unsigned Used = 0;
	for (const TPair<FString, int32>& It : A->GetActionCounts())
		if (It.Value > NotesSeen.FindRef(It.Key))
			if (const int M = LGCore::Wire::MoveOfNote(TCHAR_TO_UTF8(*It.Key)); M >= 0) Used |= 1u << M;
	NotesSeen = A->GetActionCounts();
	if (const ULGComboComponent* Combo = A->GetCombo())
	{
		for (const TPair<FString, int32>& It : Combo->GetUseCounts())
		{
			if (It.Value > UseSeen.FindRef(It.Key))
				if (const LGCore::MoveSpec* M = Combo->GetTable().Find(TCHAR_TO_UTF8(*It.Key)))
					if (const int Mv = LGCore::Wire::MoveOfInput(M->Input); Mv >= 0) Used |= 1u << Mv;
			UseSeen.Add(It.Key, It.Value);
		}
	}
	// USE: a prompt that went away while Arin stood at it (he used it; walking off is not a use)
	const FString PromptNow = Mode ? Mode->GetPrompt().ToString() : FString();
	const bool bPrompt = !PromptNow.IsEmpty();
	// (on a phone only a prompt whose button reads USE: "PULL the ring" brought the card "Tap USE", the wrong button)
	const bool bUsePrompt = bPrompt && (!bTouch || LGCore::PhoneButtonForE(TCHAR_TO_UTF8(*PromptNow.ToLower())) == "USE");
	PromptCalm = A->GetVelocity().Size2D() < 120.f ? PromptCalm + DeltaTime : 0.f;
	if (bWasPrompt && !bUsePrompt && PromptCalm > 0.2f) Used |= LGCore::Wire::Bit(EMove::Use);
	bWasPrompt = bUsePrompt;
	const bool bDead = A->GetHealth()->IsDead();
	const ULGTutorialSubsystem* Tut = World->GetSubsystem<ULGTutorialSubsystem>();
	const bool bBusy = A->IsCinematic() || A->IsMenuOpen() || UGameplayStatics::IsGamePaused(this) || (Mode && Mode->GetDirector() && (Mode->GetDirector()->InCutscene() || Mode->GetDirector()->IsHoldingNext())) || (Tut && Tut->IsTeaching());
	const ULGComboComponent* Combo = A->GetCombo();
	const bool bFuryFull = Combo && Combo->GetFury() >= 100.f && !Combo->IsFuryActive();
	const ALGEnemy* Near = A->NearestFoe(1500.f);
	LGCore::Wire::Frame F;
	F.Dt = DeltaTime;
	F.bAlive = !bDead;
	F.bInFight = Near != nullptr;
	F.HealthFrac = A->GetHealth()->GetMaxHealth() > 0.f ? A->GetHealth()->GetHealth() / A->GetHealth()->GetMaxHealth() : 1.f;
	F.bPromptUp = bUsePrompt;
	F.bFarMarkedFoe = A->HasTethers() && Near && FVector::Dist2D(Near->GetActorLocation(), A->GetActorLocation()) >= 500.f && FVector::Dist2D(Near->GetActorLocation(), A->GetActorLocation()) < 1200.f;
	F.bFuryFull = bFuryFull;
	F.bHasFire = A->HasFire();
	F.bHasTethers = A->HasTethers();
	F.bBusy = bBusy;
	Tracker.Tick(F, Used);
	if (static_cast<int32>(Tracker.Learned()) != Set->HintsLearned) { Set->HintsLearned = static_cast<int32>(Tracker.Learned()); Saves->SaveSettings(); }
	// a guard broken just before a defeat: the blow was one to dodge, not to block
	const int32 Breaks = A->GetActionCounts().FindRef(TEXT("guard_break"));
	if (Breaks > GuardBreaksAt) GuardBrokeAt = World->GetTimeSeconds();
	GuardBreaksAt = Breaks;
	if (bDead && !bWasDead)
	{
		int32 FoesNear = 0;
		bool bBoss = false;
		if (const ULGAttackTokenSubsystem* Foes = World->GetSubsystem<ULGAttackTokenSubsystem>())
			for (const ALGEnemy* E : Foes->GetAlive())
			{
				const float D = static_cast<float>(FVector::Dist2D(E->GetActorLocation(), A->GetActorLocation()));
				if (D < 600.f) ++FoesNear;
				if (D < 1000.f && E->IsBoss()) bBoss = true;
			}
		const bool bHadBlow = A->NearestFoe(800.f) != nullptr;
		const bool bUnblockable = World->GetTimeSeconds() - GuardBrokeAt < 3.0 || A->IsGuarding();
		const LGCore::Guides::EDeath Cause = LGCore::Guides::DeathCause(!bHadBlow && A->GetVelocity().Z < -600.f, bBoss, bUnblockable, FoesNear, bHadBlow);
		Tracker.OnDeath(Cause);
		DeathTip = UTF8_TO_TCHAR(LGCore::Guides::DeathTip(Cause, Seed++, bTouch, Tracker.Learned()).c_str());
		DeathAge = 0.f;
		UE_LOG(LogLastGod, Log, TEXT("Guides: defeat (cause %d): %s"), static_cast<int32>(Cause), *DeathTip);
	}
	bWasDead = bDead;
	if (bDead || bBusy) return;
	// a hint, only when the player struggles with a move never used
	const LGCore::Guides::EHint H = Tracker.Poll(World->GetTimeSeconds());
	if (H != LGCore::Guides::EHint::None)
	{
		LastHint = UTF8_TO_TCHAR(LGCore::Guides::HintLine(H, bTouch, bHinglish && bTouch).c_str());
		if (ULGProgressSubsystem* P = World->GetSubsystem<ULGProgressSubsystem>()) P->Toast(LastHint, LessonColor, 5.f);
		++HintsShown;
		UE_LOG(LogLastGod, Log, TEXT("Guides: hint %d: %s"), static_cast<int32>(H), *LastHint);
	}
	// the in-world one-time cards (the phone's Simple buttons)
	if (!LGTouch::IsSimple()) return;
	// no card while the chain hangs in the mountain gate's ring or the gate burns open: the one order there is FIRE (they come later)
	if (Mode && Mode->GetStage() == ELGStage::Gate)
		if (const ALGBellwardSeal* Seal = ALGBellwardSeal::Find(World); Seal && (Seal->IsDone() || !Seal->IsFree())) return;
	const double Now = World->GetTimeSeconds();
	if (bUsePrompt) Card(LGCore::Wire::ECard::Use, Set);
	if (A->HasFire()) Card(LGCore::Wire::ECard::Fire, Set);
	if (bFuryFull) Card(LGCore::Wire::ECard::Fury, Set);
	if (A->HasFire() && Near && (Set->CardsSeen & (1 << static_cast<int32>(LGCore::Wire::ECard::Fire))) && Now > 40.0) Card(LGCore::Wire::ECard::Powers, Set);
	// JUMP: once the practice is over, out of a fight, while the context button reads JUMP
	if (!Near && !bPrompt && (!Tut || Tut->GetStep() == LGCore::Controls::EStep::Done) && Now > 25.0) Card(LGCore::Wire::ECard::Jump, Set);
	// EYE (free look) comes onto a new player's screen with its own card, after JUMP's (LGCore::Wire::LookCardDue)
	if (LGCore::Wire::LookCardDue(Set->HudLessons, Set->CardsSeen, Near != nullptr, bPrompt, !Tut || Tut->GetStep() == LGCore::Controls::EStep::Done, Now, LastCardAt)) Card(LGCore::Wire::ECard::Look, Set);
	// one-time cards for the two touch assist gestures, for a player who would use them: auto-run after 60 m on foot with
	// no foe near, auto-attack after eight light blows in fights (and only when the setting is on)
	{
		const FVector P = A->GetActorLocation();
		if (bWalkInit) WalkedCm += FMath::Min(FVector::Dist2D(P, LastWalkPos), 400.0);
		LastWalkPos = P;
		bWalkInit = true;
		int32 Lights = 0;
		if (const ULGComboComponent* Cb = A->GetCombo()) for (const TPair<FString, int32>& It : Cb->GetUseCounts()) if (It.Key.StartsWith(TEXT("L"))) Lights += It.Value;
		const bool bAnyTutorial = Tut && Tut->GetStep() != LGCore::Controls::EStep::Done;
		if (Set->bAutoRun && !Near && !bPrompt && !bAnyTutorial && WalkedCm > 6000.0) Card(LGCore::Wire::ECard::AutoRun, Set);
		if (Set->bAutoAttack && Near && !bAnyTutorial && Lights >= 8) Card(LGCore::Wire::ECard::AutoAttack, Set);
	}
}
