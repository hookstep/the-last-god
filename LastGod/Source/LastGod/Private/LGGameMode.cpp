// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGGameMode.h"
#include "LGCore/LGFall.h"
#include "LGSolid.h"
#include "LGEventsRuntime.h"
#include "LGHelpRuntime.h"
#include "LGChaos.h"
#include "LGShopRuntime.h"
#include "Misc/CoreDelegates.h"
#include "ContentStreaming.h"
#include "Containers/Ticker.h"
#include "LGCameraManager.h"
#include "LGTutorial.h"
#include "LGCore/LGStage.h"
#include "LGCore/LGRules.h"
#include "LGCore/LGDeath.h"
#include "LGCore/LGFlow.h"
#include "LGCore/LGItems.h"
#include "LGLaterOpen.h"
#include "LGCore/LGControlsWire.h"
#include "Engine/DecalActor.h"
#include "Dom/JsonObject.h"
#include "LGFootsteps.h"
#include "Misc/ConfigCacheIni.h"
#if PLATFORM_ANDROID
#include "Android/AndroidApplication.h"
#include "Android/AndroidJNI.h"
#endif
#if PLATFORM_IOS
#include "IOS/IOSAppDelegate.h"
#endif

#include "LGReminderRuntime.h"
#include "LGReview.h"
#include "LGCore/LGReviewRule.h"
#include "LGDeathE2E.h"
#include "LGUpdate.h"
#include "LGPlayBounds.h"
#include "Engine/StaticMesh.h"
#include "Components/LightComponent.h"
#include "Engine/PointLight.h"
#include "Engine/StaticMeshActor.h"
#include "LGAttackTokenSubsystem.h"
#include "LGChapterBot.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "LGMenu.h"
#include "LGFatherRuntime.h"
#include "LGForgeRuntime.h"
#include "LGLivingFireRuntime.h"
#include "LGWalkProbe.h"
#include "LGChapter.h"
#include "LGPuzzle.h"
#include "LGSave.h"
#include "LGDarshanRuntime.h"
#include "LGMandirRuntime.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/SkeletalMeshActor.h"
#include "LastGod.h"
#include "LGCameraRig.h"
#include "LGCameraGuard.h"
#include "LGCharacter.h"
#include "LGComboComponent.h"
#include "LGEnemy.h"
#include "LGCore/LGBossStage.h"
#include "LGFaceComponent.h"
#include "LGGameplay.h"
#include "LGHealthComponent.h"
#include "LGHUD.h"
#include "LGTouch.h"
#include "LGLookSubsystem.h"
#include "LGAudio.h"
#include "LGMusic.h"
#include "Components/AudioComponent.h"
#include "LGAnim.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "LGFX.h"
#include "EngineUtils.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "EngineUtils.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PipelineStateCache.h"
#include "NiagaraFunctionLibrary.h"
#include "LGSurgeFX.h"
#include "LGCore/LGFXCap.h"
#include "Components/DecalComponent.h"
#include "LGBossLook.h"

namespace
{
	// the objective line of each stage
	FText ObjectiveOf(ELGStage S)
	{
		switch (S)
		{
		case ELGStage::Arrival: return NSLOCTEXT("LastGod", "Arrival", "Find your father beside the village well");
		case ELGStage::Attack: return NSLOCTEXT("LastGod", "Attack", "Defend the village · Defeat the Ashbound");
		case ELGStage::Father: return NSLOCTEXT("LastGod", "Father", "Return to your father");
		case ELGStage::Awakening: return NSLOCTEXT("LastGod", "Awakening", "The ember remembers");
		case ELGStage::Trial: return ALGEnemy::R36Combat() ? NSLOCTEXT("LastGod", "TrialEye", "Break the Wickeye's glass eye · PULL") : NSLOCTEXT("LastGod", "Trial", "Use your awakened fire against the hunter");
		// (lg.R37Puzzles): the Bellward Seal's objective says what to achieve, never how
		case ELGStage::Gate: return ALGBellwardSeal::On() ? NSLOCTEXT("LastGod", "GateR37", "Open the mountain gate") : NSLOCTEXT("LastGod", "Gate", "Burn the thorn seal at the mountain gate · F");
		case ELGStage::Ascent: return NSLOCTEXT("LastGod", "Ascent", "Follow the stone path to the old shrine");
		case ELGStage::Boss: return NSLOCTEXT("LastGod", "Boss", "Defeat Veyr, the Hollow Warden");
		case ELGStage::Altar: return NSLOCTEXT("LastGod", "Altar", "Approach the shrine and touch the ember · E");
		case ELGStage::Complete: return NSLOCTEXT("LastGod", "Complete", "Chapter I complete");
		}
		return FText::GetEmpty();
	}

	// the village well (the father stands beside it) and the shrine's ember, JS metres
	const FVector2D Well(0.0, 16.0), Altar(0.0, -33.0), Gate(0.0, -5.0);

	double JsZOf(const FVector& V) { return -V.X / 100.0; }
	double JsXOf(const FVector& V) { return V.Y / 100.0; }
	double JsDist(const FVector& V, const FVector2D& P) { return FMath::Sqrt(FMath::Square(JsXOf(V) - P.X) + FMath::Square(JsZOf(V) - P.Y)); }

	// LGCore::Flow's Chapter One stages are ELGStage's, one for one (the checkpoint words map through them)
	using FlowStage = LGCore::Flow::EStage;
	static_assert(static_cast<int>(ELGStage::Arrival) == static_cast<int>(FlowStage::Arrival) && static_cast<int>(ELGStage::Attack) == static_cast<int>(FlowStage::Attack)
		&& static_cast<int>(ELGStage::Father) == static_cast<int>(FlowStage::Father) && static_cast<int>(ELGStage::Awakening) == static_cast<int>(FlowStage::Awakening)
		&& static_cast<int>(ELGStage::Trial) == static_cast<int>(FlowStage::Trial) && static_cast<int>(ELGStage::Gate) == static_cast<int>(FlowStage::Gate)
		&& static_cast<int>(ELGStage::Ascent) == static_cast<int>(FlowStage::Ascent) && static_cast<int>(ELGStage::Boss) == static_cast<int>(FlowStage::Boss)
		&& static_cast<int>(ELGStage::Altar) == static_cast<int>(FlowStage::Altar) && static_cast<int>(ELGStage::Complete) == static_cast<int>(FlowStage::Complete)
		&& static_cast<int>(ELGStage::Directed) == LGCore::Flow::StageCount, "LGCore::Flow::EStage follows ELGStage");
	FlowStage ToFlow(ELGStage S) { return static_cast<FlowStage>(static_cast<int>(S)); }
	ELGStage FromFlow(FlowStage S) { return static_cast<ELGStage>(static_cast<int>(S)); }

	FAutoConsoleCommandWithWorldAndArgs StartCommand(TEXT("lg.Start"), TEXT("Jump to a Chapter I stage: arrival, attack, father, trial, gate, boss, altar"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ALGGameMode* Mode = World ? World->GetAuthGameMode<ALGGameMode>() : nullptr;
			if (!Mode || Args.Num() == 0) return;
			Mode->OpenCheckpoint(Args[0]);
		}));

#if !UE_BUILD_SHIPPING
	// a test build only: the next-part card on screen as a part's end opens it (lg.NextCard <ended part> <next part>
	// [checkpoint]), to look at it on a phone's screen without playing the part through. Continue opens that part
	FAutoConsoleCommandWithWorldAndArgs NextCardCommand(TEXT("lg.NextCard"), TEXT("1.0.45 test builds: show the next-part card (ended part, next part, checkpoint)"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const APlayerController* PC = World ? UGameplayStatics::GetPlayerController(World, 0) : nullptr;
			const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
			ULGMenuWidget* M = Hud ? Hud->GetMenus() : nullptr;
			if (!M) return;
			const int32 Ended = Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 1;
			const int32 Next = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : Ended + 1;
			M->OpenNextPart(Ended, Next, Args.Num() > 2 ? Args[2] : FString(TEXT("dawn")));
		}));
#endif
}

// (LGCore/LGFlow.h): a new install's first play reaches its first fight in about 20 s. 0 brings back the arrival at
// 27 m and the whole raid scene for everyone
static TAutoConsoleVariable<int32> CVarFirstFightFast(TEXT("lg.FirstFightFast"), 1, TEXT("1.0.45: a new install's first play starts 2 m short of the well and opens the raid's scene at the chains (0: the walk from 27 m and the whole scene)"));
static TAutoConsoleVariable<int32> CVarRaidWonAsk(TEXT("lg.RaidWonAsk"), 0, TEXT("1.0.45: the first raid's win is noted as a good moment (LGReview), 2 s after it at the earliest, the one-time cards waiting for it. 0, since 1.0.50: it is noted when the father's scene ends"));
static TAutoConsoleVariable<int32> CVarFireSpeaks(TEXT("lg.FireSpeaks"), 1, TEXT("1.0.50: Chapter One's ending lets the fire say its line, voice and words, also when the temple's voice said it a minute earlier (0: left out then, as 1.0.49: the narrator announces a voice and nothing follows)"));
static TAutoConsoleVariable<int32> CVarFirstRaidGuard(TEXT("lg.FirstRaidGuard"), 1, TEXT("1.0.45: a player's first raid keeps him at a quarter of his health or more until it is won, as its practice does while it teaches; the raiders are unchanged (0: the floor ends with the practice, as before)"));
static TAutoConsoleVariable<int32> CVarRaidWonFlow(TEXT("lg.RaidWonFlow"), 1, TEXT("1.0.45: the raid won writes a checkpoint (Continue opens on the father) and his scene starts by itself 3 s later (0: no checkpoint there, the walk back to him, as before)"));
static TAutoConsoleVariable<int32> CVarNextPartCard(TEXT("lg.NextPartCard"), 1, TEXT("1.0.45: the end of a Book One part shows the next part's card (its name, its line, a still; Continue first). 0: the next part opens at once, as in 1.0.44"));
static TAutoConsoleVariable<float> CVarFirstRaidFrom(TEXT("lg.FirstRaidFrom"), LGCore::Flow::FirstRaidFrom, TEXT("1.0.45: the time the first play's raid scene opens at, seconds into LS_C1_Attack (1.0.47: 0, the scene's own opening at the bell, 20.67; a later time opens a first play later, 28.26 the father's 'Take the blade')"));
// (LGCore/LGFlow.h, "Cold open"): a new install's first play opens on the raid's scene (the bell, "(line)")
// with no walk before it, and the fight is the player's about 15 s after launch
static TAutoConsoleVariable<int32> CVarColdOpen(TEXT("lg.ColdOpen"), 1, TEXT("1.0.47: a new install's first play opens on the raid's scene at the raid's spot, no walk to the well before it (0: the 1.0.45 arrival 2 m short of USE, the walk and USE)"));
// (LGCore/LGFlow.h, "Father taken"): the awakening's narrator says the ash takes him up the mountain, still breathing,
// and his body is gone from the next shot on, and from every later stage of Chapter One
static TAutoConsoleVariable<int32> CVarFatherTaken(TEXT("lg.FatherTaken"), 1, TEXT("1.0.47: the father is taken in the awakening: from the scene's end he is gone, and from every later stage of Chapter One (0: he lies by the well to the end of Chapter One, as before)"));
// (the words said a cloud lifts him while he lay there to the last picture. 2: the embers of 1.0.47, which the phone draws as
// brown columns, with lg.FatherTakenAshFx to try another system)
static TAutoConsoleVariable<int32> CVarFatherTakenAsh(TEXT("lg.FatherTakenAsh"), 1, TEXT("1.0.50: a cloud of black ash closes over the father during the awakening's narration, lifts and leaves an empty place (2: 1.0.47's embers, lg.FatherTakenAshFx; 0: none, he is simply gone from the next shot)"));
static TAutoConsoleVariable<float> CVarAshDensity(TEXT("lg.AshDensity"), 1.3f, TEXT("1.0.50: how thick the black ash is that takes the father (lg.FatherTakenAsh 1)"));
static TAutoConsoleVariable<FString> CVarFatherTakenAshFx(TEXT("lg.FatherTakenAshFx"), TEXT("/Game/VFX/NS_CoreEmbers.NS_CoreEmbers"), TEXT("1.0.47: the Niagara system lg.FatherTakenAsh spawns at the father's body"));

ALGGameMode::ALGGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	DefaultPawnClass = ALGCharacter::StaticClass();
	HUDClass = ALGHUD::StaticClass();
	// (the camera manager that has the last word on the view)
	PlayerControllerClass = ALGPlayerController::StaticClass();
	EnemyClass = ALGEnemy::StaticClass();
}

ALGCharacter* ALGGameMode::GetArin() const
{
	return Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
}

FText ALGGameMode::GetObjective() const
{
	// a practice of the opening takes the objective's place while it waits for the player
	if (const ULGTutorialSubsystem* T = GetWorld()->GetSubsystem<ULGTutorialSubsystem>(); T && T->IsTeaching())
	{
		// (on a phone its words stand over the button they name, ULGTouchWidget::SayLesson; with keys they stay here)
		const APlayerController* PC = LGTouch::IsOn() ? UGameplayStatics::GetPlayerController(this, 0) : nullptr;
		const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
		return Hud && Hud->GetTouch() && Hud->GetTouch()->SaysLesson() ? FText::GetEmpty() : T->GetLine();
	}
	if (IsDirected()) return Director->GetObjective();
	// Veyr's fight shows one rule per phase
	if (Stage == ELGStage::Boss && ALGEnemy::VeyrPhased() && VeyrPhase > 1) return FText::FromString(UTF8_TO_TCHAR(LGCore::VeyrFight::Objective(VeyrPhase)));
	// (lg.GateGoal): right before the thorns, outside Mahadev's court, the gate's own line
	if (Stage == ELGStage::Gate && ALGBellwardSeal::GateGoal())
	{
		FString Line;
		FVector At;
		if (const ALGBellwardSeal* Seal = ALGBellwardSeal::Find(GetWorld()); Seal && Seal->Goal(GetArin(), Line, At)) return FText::FromString(Line);
		// (the thorns burn, the stage changes a moment later: already the way up, no third order in between)
		else if (Seal && !Seal->IsActive() && !Seal->IsWallClosed()) return ObjectiveOf(ELGStage::Ascent);
	}
	// at the gate, the Mahadev sthan first (its bell, then the bow) while it is not bowed in this save
	if (Stage == ELGStage::Gate && Mandir)
	{
		FText Line;
		if (Mandir->SthanObjective(Line)) return Line;
	}
	// the mandir after Veyr: its own line for each part of the scene
	if (Stage == ELGStage::Altar && Mandir)
	{
		FText Line;
		if (Mandir->Objective(Line)) return Line;
	}
	return ObjectiveOf(Stage);
}

bool ALGGameMode::GetObjectiveTarget(FVector& Out) const
{
	const ALGCharacter* A = GetArin();
	if (!A || A->IsCinematic()) return false;
	if (IsDirected())
	{
		FString Kind;
		return Director->GetGoal(Out, Kind) && Kind != TEXT("fight") && Kind != TEXT("wait") && Director->MarkGoal(Out, Kind);
	}
	if (Stage == ELGStage::Altar && Mandir && Mandir->HasMandir()) return Mandir->ObjectiveTarget(Out);
	if (Stage == ELGStage::Gate && ALGBellwardSeal::GateGoal())
	{
		FString Line;
		if (const ALGBellwardSeal* Seal = ALGBellwardSeal::Find(GetWorld()); Seal && Seal->Goal(A, Line, Out)) return true;
		else if (Seal && !Seal->IsActive() && !Seal->IsWallClosed()) // (as its line in GetObjective)
		{
			Out = LG::FromJs(Altar.X, 0.0, Altar.Y);
			Out.Z = A->GetActorLocation().Z;
			return true;
		}
	}
	if (Stage == ELGStage::Gate && Mandir && Mandir->SthanObjectiveTarget(Out)) return true;
	FVector2D P;
	switch (Stage)
	{
	// (to the father himself, who walks from the raid to where he goes down, 3 m short of the well)
	case ELGStage::Father: P = FatherRaid ? FVector2D(FatherRaid->GetPlan().At.X, FatherRaid->GetPlan().At.Z) : Well; break;
	case ELGStage::Arrival: P = Well; break;
	case ELGStage::Gate: P = Gate; break;
	case ELGStage::Ascent: case ELGStage::Altar: P = Altar; break;
	default: return false;
	}
	Out = LG::FromJs(P.X, 0.0, P.Y);
	Out.Z = A->GetActorLocation().Z;
	return true;
}

// (LGCore::Stage: nothing said where to go): the objective
// marker hid 6 m short of every goal, the door to knock on included, whose use reach is 3 m: 3 m of the way to it with
// nothing on the screen. A goal to use keeps its marker until Arin is within reach of using it (less half a metre).
float ALGGameMode::GetObjectiveHideCm() const
{
	if (IsDirected()) return Director->GoalHideMetres() * 100.f;
	// (Chapter I: the well is used, its reach 3 m; the gate and the altar are reached)
	const bool bUse = Stage == ELGStage::Arrival || Stage == ELGStage::Father;
	return LGCore::Stage::MarkerHideMetres(bUse, 3.0) * 100.f;
}

bool ALGGameMode::AnyFoeAlive(float WithinCm) const
{
	const ALGCharacter* A = GetArin();
	for (TActorIterator<ALGEnemy> It(GetWorld()); It; ++It)
		if (!It->IsDead() && !It->IsDummy() && (!A || FVector::Dist2D(It->GetActorLocation(), A->GetActorLocation()) < WithinCm)) return true;
	return false;
}

bool ALGGameMode::GreatFightOn(const UWorld* World)
{
	// (each of them comes into the map with its own beat, and says itself when it is over)
	if (!World) return false;
	const ALGDrakeFight* Drake = ALGDrakeFight::Get(World);
	const ALGDrumback* Yard = ALGDrumback::Find(World);
	const ALGWreckmaw* Maw = ALGWreckmaw::Find(World);
	const ALGQessal* Qessal = ALGQessal::Find(World);
	return (Drake && !Drake->IsDone()) || (Yard && !Yard->IsDone()) || (Maw && !Maw->IsDone()) || (Qessal && !Qessal->IsDone());
}

FVector ALGGameMode::GetWellWorld() const
{
	FVector Out = LG::FromJs(Well.X, 0.0, Well.Y);
	if (const ALGCharacter* A = GetArin()) Out.Z = A->GetActorLocation().Z;
	return Out;
}

FText ALGGameMode::GetPrompt() const
{
	const ALGCharacter* A = GetArin();
	if (!A) return FText::GetEmpty();
	if (DefeatTimer >= 0.f || A->IsMenuOpen()) return FText::GetEmpty();
	// the drake yard's fight speaks for itself
	if (LGDrakeYard::Active(GetWorld())) return LGDrakeYard::Prompt(GetWorld());
	if (const ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>())
	{
		FString Text;
		if (P->NearestInteractable(A, &Text)) return FText::FromString(Text);
	}
	// a puzzle piece in reach, then the chapter's own prompt
	if (const ALGPuzzleActor* Piece = ALGPuzzleActor::FindUsable(A)) return FText::FromString(Piece->PromptText());
	// a grab or the finisher in reach
	{
		FString Verb;
		if (A->GetCombo() && A->GetCombo()->GrabCandidate(&Verb)) return FText::FromString(TEXT("E · ") + Verb);
	}
	if (IsDirected()) return Director->GetPrompt();
	const FVector P = A->GetActorLocation();
	if (Stage == ELGStage::Arrival && JsDist(P, Well) < 3.0) return NSLOCTEXT("LastGod", "Speak", "E · Speak to Father");
	if (FatherStillUp()) return FText::GetEmpty(); // (he is on his way back to the well; his scene begins when he lies there)
	if (Stage == ELGStage::Father && JsDist(P, Well) < 3.0 && !AnyFoeAlive(3000.f)) return NSLOCTEXT("LastGod", "Reach", "E · Reach your father");
	// (the mandir's scene draws a mark where the next tap is, and no words)
	if (Stage == ELGStage::Altar && Mandir && Mandir->OwnsPrompt()) return FText::GetEmpty();
	if (Stage == ELGStage::Altar && JsDist(P, Altar) < 3.3) return NSLOCTEXT("LastGod", "Touch", "E · Touch the ember");
	// (70 s at the thorn seal with no prompt): in the FIRE's reach of the seal, the button to press
	// (lg.R37Puzzles: not at the Bellward Seal, whose prompts are its hints)
	if (Stage == ELGStage::Gate && JsDist(P, Gate) < 10.0 && !ALGBellwardSeal::On()) return NSLOCTEXT("LastGod", "Burn", "F · Burn the thorn seal");
	return FText::GetEmpty();
}

void ALGGameMode::EndPlay(const EEndPlayReason::Type Reason)
{
	FCoreDelegates::ApplicationHasEnteredForegroundDelegate.Remove(ResumeHandle);
	ReturnAt = -1.0; // (a return still held ends with its map: TickReturn)
	LGChaos::Stop();
	// (the world drawn again and the HUD back if the map ends mid-film: the viewport outlives the map)
	if (Darshan) Darshan->Shutdown();
	if (Mandir) Mandir->Shutdown();
	Super::EndPlay(Reason);
}

void ALGGameMode::StartPlay()
{
#if PLATFORM_IOS
	// The engine opens the audio session as Ambient, which the
	// ring/silent switch mutes, and most phones sit on silent. A game plays through it: the Playback category (mixed with
	// other apps' audio, the volume buttons and calls as ever). Not background audio: nothing plays once the game is left.
	{
		static bool bAudioSessionSet = false;
		if (!bAudioSessionSet)
		{
			bAudioSessionSet = true;
			dispatch_async(dispatch_get_main_queue(), ^{ [[IOSAppDelegate GetDelegate] SetFeature:EAudioFeature::Playback Active:true]; });
			UE_LOG(LogLastGod, Log, TEXT("Audio: iOS session asked for Playback (plays with the silent switch on)"));
		}
	}
#endif
	Super::StartPlay();
	LGDeathE2E::Maybe(this); // QA (-devDeathE2E=, not in Shipping)
	LGReview::CountSession();
	// held production on it: after a phone call or app switch, Arin came back untextured white for a few seconds while
	// Android had dropped his textures): back in the foreground the frame holds black while the streamer brings every
	// texture back (up to 1.2 s; the game no longer stands still for it, HoldOnReturn), then fades in over 0.6 s
	if (ALGEnemy::R37Scenes())
	{
		TWeakObjectPtr<ALGGameMode> Self(this);
		ResumeHandle = FCoreDelegates::ApplicationHasEnteredForegroundDelegate.AddLambda([Self]()
		{
			if (!Self.IsValid()) return;
			Self->HoldOnReturn();
			// and play waits on the pause page (on the next tick; a game that stood on a page keeps it)
			if (!UGameplayStatics::IsGamePaused(Self.Get()))
				Self->GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(Self.Get(), &ALGGameMode::PauseOnReturn));
		});
	}
#if !UE_BUILD_SHIPPING
	// QA: -devReviewQA marks a good moment as the map starts
	if (FParse::Param(LGLaunch::Line(), TEXT("devReviewQA"))) LGReview::GoodMoment(GetWorld(), TEXT("QA"), false);
#endif
	FString Start;
	bool bStartHeld = false;
	FParse::Value(LGLaunch::Line(), TEXT("devStart="), Start);
	FParse::Value(LGLaunch::Line(), TEXT("devShots="), ShotsDir);
	if (!ShotsDir.IsEmpty())
	{
		// the look loop's shot types, staged by the move bot in shot mode
		IFileManager::Get().MakeDirectory(*ShotsDir, true);
		MoveBot = MakeUnique<FLGMoveBot>(this, ShotsDir, true);
		if (Start.IsEmpty()) Start = TEXT("attack");
	}
	FString BotReport;
	if (FParse::Value(LGLaunch::Line(), TEXT("devBot="), BotReport) && !BotReport.IsEmpty())
	{
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(BotReport), true);
		MoveBot = MakeUnique<FLGMoveBot>(this, BotReport);
		if (Start.IsEmpty()) Start = TEXT("attack");
	}
	// QA: bounds probes, deaths of every body, cutscene sway (LGQABot.h)
	FString QADir, QAMode;
	if (FParse::Value(LGLaunch::Line(), TEXT("devQA="), QADir) && !QADir.IsEmpty() && !MoveBot)
	{
		FParse::Value(LGLaunch::Line(), TEXT("devQAMode="), QAMode);
		if (QAMode.IsEmpty()) QAMode = TEXT("bounds");
		QABot = MakeUnique<FLGQABot>(this, QADir, QAMode);
	}
	// QA: the save files of -devSaveCheck=<dir>, the first adopted before this map restores anything
	FString SaveCheckDir;
	if (FParse::Value(LGLaunch::Line(), TEXT("devSaveCheck="), SaveCheckDir) && !SaveCheckDir.IsEmpty() && !MoveBot && !QABot)
	{
		SaveCheck = MakeUnique<FLGSaveCheck>(this, SaveCheckDir);
		SaveCheck->Begin();
	}
	// QA: -devChaos=<dir> (the careless player) or -devIncidents=<dir> (the watch over whoever plays)
	LGChaos::Start(this);
	// the map's play area, its walls and barrier props
	{
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		PlayBounds = GetWorld()->SpawnActor<ALGPlayBounds>(FVector::ZeroVector, FRotator::ZeroRotator, SP);
		if (PlayBounds && !PlayBounds->Build()) { PlayBounds->Destroy(); PlayBounds = nullptr; }
	}
	// the moves the stones sell start locked in play, and all open for the move bot and the shot tour (the 39-move
	// check and the look loop). (props: the urns, caches, marked chests, burned stones and cairns on
	// Chapter I's path are placed below, once the chapter this map plays is known)
	if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>())
	{
		if (MoveBot) P->UnlockAll();
		else P->LockStartingMoves();
	}
	// which chapter this map plays (the map option ?devChapter= from a chapter change, the menu or a bot run, else the map's own); Chapters II-III run on the director
	{
		const FString Map = GetWorld()->GetMapName();
		FString Opt = UGameplayStatics::ParseOption(OptionsString, TEXT("devChapter")), Cp = UGameplayStatics::ParseOption(OptionsString, TEXT("devCheckpoint"));
#if !UE_BUILD_SHIPPING // store builds carry no test writers (Tools/shipping_strip_gate.py)
		bChapterBot = FParse::Param(LGLaunch::Line(), TEXT("devChapterBot"));
		if (FParse::Value(LGLaunch::Line(), TEXT("devPeek="), PeekDir)) { IFileManager::Get().MakeDirectory(*PeekDir, true); bChapterBot = true; }
#endif
		FString BotDir;
#if !UE_BUILD_SHIPPING // store builds carry no test writers (Tools/shipping_strip_gate.py)
		if (FParse::Value(LGLaunch::Line(), TEXT("devChapterBot="), BotDir) && !MoveBot) bChapterBot = true;
#endif
		Chapter = FMath::Max(1, LGCore::ChapterOfMap(TCHAR_TO_UTF8(*Map)));
		if (!Opt.IsEmpty() && !MoveBot) Chapter = FMath::Clamp(FCString::Atoi(*Opt), 1, LGCore::BookTwoLastChapter);
#if !UE_BUILD_SHIPPING // a part that is still being made opens by its launch option before it is in the books (never in a store build)
		if (const int32 Made = FCString::Atoi(*Opt); Made == LGCore::BookTwoLastChapter + 1 && !MoveBot && FPaths::FileExists(FPaths::ProjectContentDir() / FString::Printf(TEXT("Data/Chapters/chapter%d.json"), Made))) Chapter = Made;
#endif
		// A part that is not here is never started from outside the menus: the title opens over Chapter One instead
		// (LGCore::Shop::StartPart); on another part's map the game travels back to Chapter One's
		if (LGCore::Shop::StartHeld(LGShopRuntime::Build(), Chapter))
		{
			UE_LOG(LogLastGod, Log, TEXT("Part %d is not in this build, opening the title instead"), Chapter);
			Chapter = LGCore::Shop::StartPart(LGShopRuntime::Build(), Chapter);
			Cp.Reset();
			Start.Reset();
			bStartHeld = true;
			if (LGCore::ChapterOfMap(TCHAR_TO_UTF8(*Map)) > LGCore::Shop::LastPartHere)
				UGameplayStatics::OpenLevel(this, FName(*ULGSaveSubsystem::MapOfChapter(Chapter)), true, TEXT("devMenu"));
		}
		// the first launch of an install plays this first map as the arrival itself. It was loaded once as the
		// title's backdrop and then again as Chapter One (the same map twice before the first step); now the quick start
		// is taken here, where a plain start would become the title, and the checkpoint is the one New Game opens
		FString TouchBot;
		if (Chapter == 1 && Opt.IsEmpty() && Cp.IsEmpty() && Start.IsEmpty() && !UGameplayStatics::HasOption(OptionsString, TEXT("devMenu"))
			&& !IsAutomated() && ShotsDir.IsEmpty() && !SaveCheck && !MoveBot && !FParse::Value(LGLaunch::Line(), TEXT("devTouchBot="), TouchBot)
			&& ULGMenuWidget::QuickStartFirstLaunch(GetWorld()))
		{
			Cp = TEXT("arrival");
			LGEventsRuntime::ChapterReached(1);
			UE_LOG(LogLastGod, Log, TEXT("Quick start: this map is the arrival (no title backdrop)"));
		}
		// Chapter I's urns, caches, marked chests, burned stones and cairns (Content/Data/Gameplay.json), not for the move
		// bot (its systems scenarios stage their own urns, chests, stone and cairn). only where
		// Chapter I plays on its own map (LGCore/LGItems.h). 1.0.48 placed them with the locks above, before the chapter was
		// known, so every map had them: Chapter I's cairn, urns and marked chest over the Undernight's road, two of its urns
		// where the village's other parts place their own two; each part places its own (ALGChapterDirector::PlaceItems)
		if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>(); P && (!MoveBot || !ShotsDir.IsEmpty()))
		{
			if (LGCore::Items::PlacesChapterOneItems(LGCore::ChapterOfMap(TCHAR_TO_UTF8(*Map)), Chapter)) P->PlaceFromData();
			else UE_LOG(LogLastGod, Log, TEXT("Gameplay: Gameplay.json is Chapter I's, not placed for chapter %d on %s"), Chapter, *Map);
		}
		if (Chapter >= 2)
		{
			// (the QA bounds and deaths runs keep the chapter's beats from placing Arin or spawning waves)
			// (nor a benchmark flythrough: the map with its look, no waves, no scenes; LGBenchmark.cpp applies the look)
			// (nor the chaos run: the whole play area open, no story; LGChaos.h)
			if ((!QABot || QAMode == TEXT("scenes")) && !LGBench::HoldsDirector() && !LGChaos::Driving() && !LGDrakeYard::Holds()) StartDirected(Cp);
			Start = TEXT("directed");
		}
		else if (!Cp.IsEmpty() && Start.IsEmpty()) Start = Cp;
		// Chapter I keeps what Arin carries too. Only StartDirected restored it, so a Continue inside Chapter I
		// or a replay of it from Chapter Select began with no sap, no upgrades and the starting locks, and its first
		// checkpoint wrote that over the save
		if (Chapter == 1 && !MoveBot && ShotsDir.IsEmpty()) RestoreCarried();
	}
	// a briar wall grown from the ground takes its place and holds the gate until it burns
	if (GetWorld()->GetMapName().Contains(TEXT("Chapter1")))
	{
		// the fire on the old shrine's altar burns from the start: Veyr's talk looks at it through the arch
		ULGLivingFire::KindleShrine(GetWorld());
		const FVector GateUE = LG::FromJs(Gate.X, 0.0, Gate.Y);
		for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
		{
			const UStaticMeshComponent* C = It->GetStaticMeshComponent();
			if (C && C->GetStaticMesh() && C->GetStaticMesh()->GetName().Contains(TEXT("dry_branches_medium")) && FVector::Dist2D(It->GetActorLocation(), GateUE) < 700.f) It->Destroy();
		}
		for (TActorIterator<APointLight> It(GetWorld()); It; ++It)
			if (FVector::Dist2D(It->GetActorLocation(), GateUE) < 300.f) It->Destroy();
		if (Chapter == 1)
		{
			FVector At = GateUE;
			FHitResult Hit;
			// (traced from under the lintel)
			if (GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 250.f), At - FVector(0, 0, 1000.f), ECC_WorldStatic, FCollisionQueryParams(SCENE_QUERY_STAT(LGGateSeal), true))) At.Z = Hit.ImpactPoint.Z;
			FActorSpawnParameters SP;
			SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			GateSeal = GetWorld()->SpawnActor<ALGThornSeal>(At, FRotator::ZeroRotator, SP);
			if (GateSeal) GateSeal->Build(9.4f);
			// (lg.R37Puzzles): the Bellward Seal over the wall (LGPuzzle.cpp; nothing when the switch is 0)
			if (GateSeal) ALGBellwardSeal::PlaceAtGate(GateSeal);
		}
	}
	// Chapter I's story scenes (its lines and cutscenes) through a director that does not run the flow; not in
	// the shot tour or the bots (no letterbox or subtitles in their frames)
	if (Chapter == 1 && !Director && !MoveBot && ShotsDir.IsEmpty() && PeekDir.IsEmpty() && !LGChaos::Driving())
	{
		Director = GetWorld()->SpawnActor<ALGChapterDirector>();
		if (Director) Director->Begin(1, TEXT("chapter1"), FString());
	}
	// the player's settings, and the main menu when the game starts plainly (no chapter or checkpoint asked for)
	// (nor the touch bot, which must not write the player's settings; round 13: nor the save check)
	FString TouchBotDir;
	if (!IsAutomated() && ShotsDir.IsEmpty() && !SaveCheck && !FParse::Value(LGLaunch::Line(), TEXT("devTouchBot="), TouchBotDir))
	{
		if (ULGSaveSubsystem* Save = GetGameInstance()->GetSubsystem<ULGSaveSubsystem>()) Save->ApplySettings(GetWorld());
		const bool bAsked = !bStartHeld && (!UGameplayStatics::ParseOption(OptionsString, TEXT("devChapter")).IsEmpty() || !UGameplayStatics::ParseOption(OptionsString, TEXT("devCheckpoint")).IsEmpty());
		const bool bMenu = UGameplayStatics::HasOption(OptionsString, TEXT("devMenu")) || (!bAsked && !FParse::Param(LGLaunch::Line(), TEXT("devNoMenu")) && Start.IsEmpty());
		bMenuBackdrop = bMenu && Chapter == 1;
		if (bMenuBackdrop)
		{
			SpawnMenuCamera();
			if (const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
				if (const ALGHUD* Hud = Cast<ALGHUD>(PC->GetHUD()); Hud && Hud->GetMenus()) Hud->GetMenus()->Open(ELGMenuPage::Main);
			// the title theme (it crossfades into the chapter New Game or Continue opens)
			if (ULGMusicSubsystem* M = ULGMusicSubsystem::Get(this)) M->Title();
		}
	}
	{
		FString BotDir;
#if !UE_BUILD_SHIPPING // store builds carry no test writers (Tools/shipping_strip_gate.py)
		// (the bare flag now plays too, reporting under Saved/ChapterBot)
		if (!FParse::Value(LGLaunch::Line(), TEXT("devChapterBot="), BotDir) && FParse::Param(LGLaunch::Line(), TEXT("devChapterBot")))
		{
			BotDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("ChapterBot"));
			IFileManager::Get().MakeDirectory(*BotDir, true);
		}
		if (!BotDir.IsEmpty() && !MoveBot && PeekDir.IsEmpty()) ChapterBot = MakeUnique<FLGChapterBot>(this, BotDir);
#endif
	}
	FString S = Start.ToLower();
	// (QA, never in a store build: a StartFather.on file in Saved starts Chapter I after the raid is won, so the walk to the
	// well and the scene there can be tested by hand)
#if !UE_BUILD_SHIPPING
	const bool bQAFather = S != TEXT("directed") && FPaths::FileExists(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("StartFather.on")));
#else
	const bool bQAFather = false;
#endif
	// (the save's word through LGCore::Flow::StageOfCheckpoint, "altar" too: the shrine after Veyr)
	if (S != TEXT("directed"))
		OpenCheckpoint(bQAFather ? FString(UTF8_TO_TCHAR(LGCore::Flow::FatherCheckpoint)) : S);
	UE_LOG(LogLastGod, Log, TEXT("Chapter I: stage %d%s"), static_cast<int32>(Stage), ShotsDir.IsEmpty() ? TEXT("") : TEXT(" (screenshot tour)"));
	if (ULGLookSubsystem* Look = GetWorld()->GetSubsystem<ULGLookSubsystem>(); Look && !(Director && Director->HasOwnLook())) Look->Apply();
	if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Load();
	TrimForPhone();
	// (the loading gate dresses the foe bodies once the map's own pipelines are compiled, ALGHUD::TickLoadingGate; with no
	// gate, at once)
	if (const APlayerController* WPC = GetWorld()->GetFirstPlayerController())
		if (const ALGHUD* Hud = Cast<ALGHUD>(WPC->GetHUD()); !Hud || !Hud->IsLoadingGateUp()) WarmFoeBodiesUnderGate();
	// the air of the place: gusting wind everywhere, a crackling roar at each fire pit (lowered under the music)
	// round 14: the place's own bed and spot sounds (Content/Data/Audio.json "places"); the old wind loop where none is named
	StartAmbience();
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		if (UNiagaraComponent* N = It->FindComponentByClass<UNiagaraComponent>())
			if (N->GetAsset() && N->GetAsset()->GetName() == TEXT("NS_Fire")) AmbienceLoops.Add({ LGAudio::Loop(this, N, TEXT("fire_loop"), 0.7f, 1400.f), 0.7f });
	// the drake yard's test fight (-devDrakeYard=<dir>; LGDrakeFightActor.h)
	LGDrakeYard::Start(this);
}

void ALGGameMode::TickColdOpen()
{
	// (LGCore::Flow::ColdOpen): the arrival hands straight to the raid once the map is on screen (the loading gate
	// pauses the game, so this waits for it) and Arin is not in a scene
	if (!bColdOpenPending) return;
	if (Stage != ELGStage::Arrival) { bColdOpenPending = false; return; }
	const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
	const ALGCharacter* A = GetArin();
	if (!A || !Hud || Hud->IsLoadingGateUp() || A->IsCinematic() || (Director && Director->InCutscene())) return;
	bColdOpenPending = false;
	UE_LOG(LogLastGod, Log, TEXT("Cold open: the raid's scene %.1f s after launch"), FPlatformTime::Seconds() - GStartTime);
	LGEventsRuntime::StageReached(Chapter, UTF8_TO_TCHAR(LGCore::Flow::ColdOpenKey));
	BeginStage(ELGStage::Attack);
}

bool ALGGameMode::ToldOnCard() const
{
	const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
	return Hud && Hud->ToldOnCard();
}

void ALGGameMode::TickFirstFight()
{
	// the raid's scene has handed over: the first fight begins (the practice's first step follows 0.8 s later)
	if (!bFirstFightPending || Stage != ELGStage::Attack) return;
	const ALGCharacter* A = GetArin();
	if (!A || A->IsCinematic() || (Director && Director->InCutscene())) return;
	bFirstFightPending = false;
	if (ALGEnemy* Raider = RaiderAfterScene.Get()) Raider->SetActorHiddenInGame(false);
	const double Now = FPlatformTime::Seconds();
	UE_LOG(LogLastGod, Log, TEXT("First fight: %.1f s after launch, %.1f s after the arrival began%s"), Now - GStartTime, Now - ArrivalAt, bFirstPlay ? TEXT(" (first play)") : TEXT(""));
	LGEventsRuntime::StageReached(Chapter, TEXT("raid_fight"));
}

// nobody strikes in the first moments of the raid (LGCore/LGRaidGrace.h): not before the controls are his, nor in the 2.5 s after
void ALGGameMode::TickRaidGrace()
{
	if (Stage != ELGStage::Attack) { RaidGrace.bDue = false; return; }
	const ALGCharacter* A = GetArin();
	const bool bHis = A && !A->IsCinematic() && DefeatTimer < 0.f && !(Director && Director->InCutscene());
	const float Hold = RaidGrace.Step(bHis);
	if (Hold <= 0.f) return;
	if (ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>()) Tokens->HoldBack(Hold);
	if (bHis) UE_LOG(LogLastGod, Log, TEXT("First raid: nobody begins a blow for %.1f s"), Hold);
}

void ALGGameMode::TickFirstMoments()
{
	if (!bFirstPlay || FirstMoment > 2) return;
	const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
	const ALGCharacter* A = GetArin();
	if (!A || !Hud || Hud->IsLoadingGateUp() || Hud->ShowsWaitStory() || bColdOpenPending) return;
	const ULGTouchWidget* Touch = LGTouch::IsOn() ? Hud->GetTouch() : nullptr;
	const double Now = FPlatformTime::Seconds();
	FString Key;
	if (FirstMoment == 0) Key = UTF8_TO_TCHAR(LGCore::Flow::FirstLookKey);
	else if (FirstMoment == 1)
	{
		// (what he does from here on is his own: the scene has handed over, a finger already down is not a new one)
		if (A->IsCinematic() || (Director && Director->InCutscene())) return;
		FirstFingers = Touch ? Touch->FingersDown : 0;
		FirstHandsAt = Now;
	}
	else
	{
		bool bHis = Touch ? Touch->FingersDown > FirstFingers : !A->GetMoveInput().IsNearlyZero();
		if (!Touch) for (const TPair<FName, double>& Pressed : A->GetActionPressedAt()) bHis |= Pressed.Value > FirstHandsAt;
		if (!bHis) return;
		Key = UTF8_TO_TCHAR(LGCore::Flow::FirstTouchKey);
	}
	++FirstMoment;
	if (Key.IsEmpty()) return;
	UE_LOG(LogLastGod, Log, TEXT("First play: %s %.1f s after launch"), *Key, Now - GStartTime);
	LGEventsRuntime::MomentReached(Chapter, Key);
}

void ALGGameMode::TrimForPhone()
{
#if UE_BUILD_SHIPPING
	// (a player build draws no engine text: no stat line, no on-screen debug message)
	if (GEngine) GEngine->bEnableOnScreenDebugMessages = false;
	GAreScreenMessagesEnabled = false;
#endif
	UWorld* World = GetWorld();
	if (!World || !(World->GetFeatureLevel() <= ERHIFeatureLevel::ES3_1 || FParse::Param(LGLaunch::Line(), TEXT("devPhoneTrim")))) return;
	int32 Decals = 0, Plumes = 0;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		// the burned-floor patches, the footprints and litter laid as decals: 2 m boxes the mobile renderer drew as dark
		// squares with hard, dotted edges over the snow (the Cinderwood's 143 round the kiln; 670 in the village)
		if (It->IsA<ADecalActor>()) { It->SetActorHiddenInGame(true); It->SetActorTickEnabled(false); ++Decals; continue; }
		// the smoke plumes standing over the dead wood: lit sprites the phone drew as brown slabs hanging in the air
		if (UNiagaraComponent* N = It->FindComponentByClass<UNiagaraComponent>())
			// (and the ember drifts along the way, which drew as tall bark-brown columns hanging over the wood)
			if (N->GetAsset() && (N->GetAsset()->GetName() == TEXT("NS_Smoke_Plume") || N->GetAsset()->GetName() == TEXT("NS_EmberDrift")))
			{
				N->Deactivate();
				It->SetActorHiddenInGame(true);
				++Plumes;
			}
	}
	UE_LOG(LogLastGod, Log, TEXT("Phone trim: %d decals and %d smoke plumes hidden"), Decals, Plumes);
}

ULGMusicSubsystem* ALGGameMode::Music() const
{
	return bMenuBackdrop ? nullptr : ULGMusicSubsystem::Get(this);
}

void ALGGameMode::SpawnMenuCamera()
{
	// behind the paused main menu the play camera had never run and sat inside Arin's cloak ("a black, unreadable
	// frame"). The title screen has its own shot: from behind and above Arin's start, down the lane past the well to
	// the gate, Arin on the right third, the menu's dark band over the cabins on the left; it drifts slowly
	FVector Eye = LG::FromJs(-1.5, 0.0, 35.0);
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByChannel(Hit, Eye + FVector(0, 0, 5000.f), Eye - FVector(0, 0, 5000.f), ECC_Visibility)) Eye.Z = Hit.ImpactPoint.Z;
	Eye.Z += 340.f;
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	MenuCamera = GetWorld()->SpawnActor<ACameraActor>(Eye, FRotator(-8.f, -2.4f, 0.f), SP);
	if (!MenuCamera) return;
	MenuCamBase = Eye;
	MenuCamera->GetCameraComponent()->SetFieldOfView(70.f);
	MenuCamera->GetCameraComponent()->bConstrainAspectRatio = false;
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0)) PC->SetViewTarget(MenuCamera);
}

void ALGGameMode::StartDirected(const FString& FromCheckpoint)
{
	Stage = ELGStage::Directed;
	ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>();
	RestoreCarried();
	if (P && bChapterBot) P->UnlockAll();
	// the gorge's posts and both bosses need Tether Pull, whether or not a stone sold it in Chapter I
	if (P) P->Grant(TEXT("pull"));
	// Part 2: a chapter after a later boss's spire has the Galehook, however it was opened (Chapter Select too)
	if (Chapter >= 5)
		if (ULGSaveSubsystem* Saves = GetGameInstance()->GetSubsystem<ULGSaveSubsystem>()) Saves->bGalehook = true;
	// part 12: the wall of shields can be torn open with Undertow, however the part was opened (part 11's end card, Continue,
	// Chapter Select, a save that never finished Book One). Parts 1 to 11 keep what their save says
	if (LGCore::Sea::Plays(Chapter))
		if (ULGSaveSubsystem* Saves = GetGameInstance()->GetSubsystem<ULGSaveSubsystem>()) Saves->bUndertow = true;
	// a chapter after Veyr has the Warden's hammer, however it was opened (Chapter Select too)
	if (ULGSaveSubsystem* Saves = GetGameInstance()->GetSubsystem<ULGSaveSubsystem>())
	{
		// (Book Two opens with Arin's hatchet only: the hammer stays on Book One's road)
		if (Chapter >= 2 && !LGCore::IsBookTwo(Chapter)) Saves->bHammer = true;
		if (Saves->bHammer && !LGCore::IsBookTwo(Chapter)) if (ALGCharacter* A = GetArin()) A->GrantHammer(false);
	}
	if (ALGCharacter* A = GetArin()) { A->UnlockTethers(); A->UnlockFire(); }
	const FString Map = GetWorld()->GetMapName();
	const FString Part = UTF8_TO_TCHAR(LGCore::PartOf(TCHAR_TO_UTF8(*Map), Chapter >= 2 ? Chapter : 2).c_str());
	// dawn in the ruins: nobody is left in the village (the father and the villagers are gone)
	// (Part 2: Chapter X comes home to the same emptied village, rebuilt by the chapter's own people)
	// 1.0.34 Book Two Chapter I: the village in first snow, its people home; the old seal hangs dead at the gate
	// (on the village map only: part 12 plays on the Rimegorge, where that spot is somebody else's light)
	if (LGCore::IsBookTwo(Chapter) && Map.Contains(TEXT("Chapter1"))) { bGateOpen = true; BurnGateSeal(); }
	if (Part == TEXT("chapter2_dawn") || Part == TEXT("chapter10"))
	{
		for (TActorIterator<ASkeletalMeshActor> It(GetWorld()); It; ++It) It->SetActorHiddenInGame(true);
		// and the seal Arin burned last night is gone from the gate
		bGateOpen = true;
		BurnGateSeal();
	}
	// (c11-14: the map's own father still stood by the well while the chapter's Edrun spoke: two of him)
	if (Part == TEXT("chapter11")) TakeFather(false);
	FActorSpawnParameters SP;
	Director = GetWorld()->SpawnActor<ALGChapterDirector>(SP);
	if (Director) Director->Begin(Chapter, Part, FromCheckpoint);
	UE_LOG(LogLastGod, Log, TEXT("Chapter %d (%s) from %s"), Chapter, *Part, *FromCheckpoint);
}

void ALGGameMode::RestoreCarried()
{
	ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>();
	if (!P) return;
	// (the bots have no save: LGSave.cpp IsBotRun; the chapter bot plays with every move open)
	if (ULGSaveSubsystem* Save = GetGameInstance()->GetSubsystem<ULGSaveSubsystem>(); Save && Save->HasSave() && !bChapterBot) Save->Restore(P);
	// the bound Heartwood counts from the first step on a new map: a chapter change or a Continue showed a 100-point
	// bar again until the first defeat's respawn applied it
	if (ALGCharacter* A = GetArin(); A && A->GetHealth()) A->GetHealth()->ResetHealth(P->MaxHealth());
}

void ALGGameMode::SaveChapterOne(ELGStage At)
{
	// (behind the main menu every launch wrote "chapter 1, arrival" over the save, so Continue never survived a relaunch)
	if (IsAutomated() || !ShotsDir.IsEmpty() || bMenuBackdrop) return;
	static const TCHAR* Names[] = { TEXT("arrival"), TEXT("attack"), TEXT("father"), TEXT("awakening"), TEXT("trial"), TEXT("gate"), TEXT("ascent"), TEXT("boss"), TEXT("altar"), TEXT("complete") };
	if (ULGSaveSubsystem* Save = GetGameInstance()->GetSubsystem<ULGSaveSubsystem>())
		Save->Checkpoint(1, Names[FMath::Clamp(static_cast<int32>(At), 0, 9)], GetWorld()->GetSubsystem<ULGProgressSubsystem>());
}

void ALGGameMode::OpenCheckpoint(const FString& Name)
{
	const FlowStage S = LGCore::Flow::StageOfCheckpoint(TCHAR_TO_UTF8(*Name.ToLower()));
	bLoadingCheckpoint = true;
	BeginStage(FromFlow(S));
	bLoadingCheckpoint = false;
}

void ALGGameMode::PlaceAtCheckpoint(ELGStage At)
{
	using F = LGCore::Flow;
	if (!F::PlacesOnLoad(ToFlow(At))) return;
	ALGCharacter* A = GetArin();
	if (A) { A->UnlockTethers(); A->UnlockFire(); }
	if (At == ELGStage::Altar)
	{
		// Veyr fell before this checkpoint was written: nothing is spawned, the gate behind is open (the Bellward Seal opens
		// itself for any stage past the gate), and Arin carries the hammer he took from him
		ClearFoes();
		bGateOpen = true;
		BurnGateSeal();
		if (const ULGSaveSubsystem* Saves = GetGameInstance()->GetSubsystem<ULGSaveSubsystem>(); Saves && Saves->bHammer && A) A->GrantHammer(false);
		if (ULGMusicSubsystem* M = Music()) { M->SetTrial(false); M->SetHomeMix(TEXT("mountain")); M->Explore(TEXT("mountain"), TEXT("the shrine, from its checkpoint")); }
	}
	// on the ground there (the UE-3 ground pick), facing on up the path
	PlaceArinJs(0.0, F::LoadZ(ToFlow(At)), LG::YawFromJs(PI), true);
	UE_LOG(LogLastGod, Log, TEXT("Chapter I: opened at the %s checkpoint, Arin at JS (0, %.1f) facing up the path"), UTF8_TO_TCHAR(F::StageName(ToFlow(At))), F::LoadZ(ToFlow(At)));
}

float ALGGameMode::GroundNear(const FVector& At, const AActor* Who) const
{
	// every surface straight down through the spot, top first; the one nearest the height Arin stands at when he
	// is within 40 m (r4 took the first from 50 m up: the Saska scene put him on the rock arch 30 m over the huts, and
	// her talk with him played to an empty floor), else the top one, as before
	TArray<float> Hits;
	// (from 100 m up to 100 m down: the gorge floor at the huts is 50 m below the map's zero)
	FVector From = At + FVector(0, 0, 10000.f);
	// (complex: a trace restarted just under a surface starts inside a simple hull and never gets out of it)
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LGGroundNear), true, Who);
	for (int32 N = 0; N < 10; ++N)
	{
		FHitResult Hit;
		if (!GetWorld()->LineTraceSingleByChannel(Hit, From, At - FVector(0, 0, 10000.f), ECC_Visibility, Q)) break;
		if (Hit.bStartPenetrating) { From.Z -= 100.f; continue; }
		if (Hit.ImpactNormal.Z > 0.5f) Hits.Add(Hit.ImpactPoint.Z);
		From = Hit.ImpactPoint - FVector(0, 0, 5.f);
	}
	if (!Hits.Num()) return At.Z;
	if (!Who || FVector::Dist2D(Who->GetActorLocation(), At) > 4000.f) return Hits[0];
	const float Feet = Who->GetActorLocation().Z - 96.f;
	float Best = Hits[0];
	for (float H : Hits) if (FMath::Abs(H - Feet) < FMath::Abs(Best - Feet)) Best = H;
	return Best;
}

void ALGGameMode::PlaceArinJs(double X, double Z, double YawDeg, bool bNearArin, double OwnY)
{
	ALGCharacter* A = GetArin();
	if (!A) return;
	FVector At = LG::FromJs(X, 0.0, Z);
	FHitResult Hit;
	if (LGUE3::On() && bNearArin) At.Z = GroundNear(At, A);
	// (ch6road): a mark with a height of its own is looked for from just over that height (LGCore::Fall::MarkFromUpM),
	// never from the sky.
	else if (OwnY > TNumericLimits<double>::Lowest())
	{
		const FVector Mark(At.X, At.Y, OwnY * 100.0);
		if (GetWorld()->LineTraceSingleByChannel(Hit, Mark + FVector(0, 0, LGCore::Fall::MarkFromUpM * 100.f), Mark - FVector(0, 0, LGCore::Fall::MarkLookDownM * 100.f), ECC_WorldStatic, FCollisionQueryParams(SCENE_QUERY_STAT(LGPlaceArin), true, A)))
		{
			At.Z = Hit.ImpactPoint.Z;
			UE_LOG(LogLastGod, Log, TEXT("PlaceArin: at JS (%.0f, %.0f) on its own height %.2f m: the ground met at %.2f m"), X, Z, OwnY, Hit.ImpactPoint.Z / 100.f);
		}
		else
		{
			At.Z = Mark.Z;
			UE_LOG(LogLastGod, Warning, TEXT("PlaceArin: at JS (%.0f, %.0f) on its own height %.2f m: no ground met, set at that height"), X, Z, OwnY);
		}
	}
	// (Part 2: from 90 m on Chapter IV's spire, as SpawnFoe)
	else if (GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, Chapter >= 4 ? 9000.f : 5000.f), At - FVector(0, 0, 5000.f), ECC_WorldStatic, FCollisionQueryParams(SCENE_QUERY_STAT(LGPlaceArin), true, A))) At.Z = Hit.ImpactPoint.Z;
	// Chapter II's glasswater lies 57 m down, under that trace's floor, so the lantern line's checkpoint, and a start
	// at Mardun from his retry mark, set Arin at sea level, 56 m over the ice. By 1.0.49's falls a landing from there
	// is a death in play (LGCore/LGFall.h, 13 m), and under the bots' rescue it emptied his health with no defeat. A
	// miss looks on down from the same top, as SpawnFoe does for a foe
	else if (GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, Chapter >= 4 ? 9000.f : 5000.f), At - FVector(0, 0, 15000.f), ECC_WorldStatic, FCollisionQueryParams(SCENE_QUERY_STAT(LGPlaceArin), true, A)))
	{
		UE_LOG(LogLastGod, Log, TEXT("PlaceArin: at JS (%.0f, %.0f) the ground is %.1f m down, under the first trace"), X, Z, -Hit.ImpactPoint.Z / 100.f);
		At.Z = Hit.ImpactPoint.Z;
	}
	// (only where his body stands clear, LGSolid::Place)
	LGSolid::Place(A, At + FVector(0, 0, 100.f), nullptr, 240.f);
	// (moved while falling, the old height still counted: a short drop after it read as a deadly one)
	A->FallFromHere();
	// held until the ground under him has collision (a trace that missed left him at sea level, under the terrain)
	A->AwaitGround();
	A->SetActorRotation(FRotator(0.f, static_cast<float>(YawDeg), 0.f));
	if (AController* C = A->GetController()) C->SetControlRotation(FRotator(-6.f, static_cast<float>(YawDeg), 0.f));
}

void ALGGameMode::EndBookTwoChapter()
{
	EndTimer = 0.f;
	if (ULGMusicSubsystem* M = Music()) M->Scored(ELGCue::Ending, 16.69f, 1.5f, TEXT("Book Two chapter's closing card"));
}

bool ALGGameMode::OpenNextPartCard(int32 EndedPart, int32 NextPart, const FString& PartCheckpoint)
{
	const bool bAutomated = IsAutomated() || ULGTutorialSubsystem::IsAutomatedRun() || !ShotsDir.IsEmpty();
	if (!LGCore::Flow::ShowsNextCard(CVarNextPartCard.GetValueOnGameThread() != 0, bAutomated, EndedPart, NextPart, LGShopRuntime::CanPlay(NextPart))) return false;
	const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
	ULGMenuWidget* M = Hud ? Hud->GetMenus() : nullptr;
	if (!M) return false;
	M->OpenNextPart(EndedPart, NextPart, PartCheckpoint);
	return true;
}

void ALGGameMode::EndPart1()
{
	EndTimer = 0.f;
	// the closing card takes the ending's full statement (the ember motif resolved)
	if (ULGMusicSubsystem* M = Music()) M->Scored(ELGCue::Ending, 16.69f, 1.5f, TEXT("Part 1's closing card"));
	if (ULGSaveSubsystem* Save = GetGameInstance()->GetSubsystem<ULGSaveSubsystem>())
		Save->Checkpoint(FMath::Max(3, Chapter), TEXT("complete"), GetWorld()->GetSubsystem<ULGProgressSubsystem>());
}

void ALGGameMode::PauseOnReturn()
{
	const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
	const ULGMenuWidget* M = Hud ? Hud->GetMenus() : nullptr;
	const ALGCharacter* A = PC ? Cast<ALGCharacter>(PC->GetPawn()) : nullptr;
	LGCore::Controls::ReturnIn In;
	In.bAutomated = IsAutomated() || !ShotsDir.IsEmpty();
	In.bTitle = IsMenuBackdrop();
	In.bDefeat = IsDefeatShowing();
	In.bLoading = !Hud || Hud->IsLoadingGateUp();
	In.bPaused = UGameplayStatics::IsGamePaused(this);
	In.bScene = !A || A->IsCinematic() || (GetDirector() && GetDirector()->InCutscene());
	In.bPage = !M || M->IsOpen() || (A && A->IsMenuOpen());
	if (!LGCore::Controls::ReturnPauses(In) || !OnPausePressed()) return;
	bReturnPause = true;
	// (a paused game does not fade in: the picture stands clear behind the page at once, or, while its textures are still on their
	// way, as soon as they are in: TickReturn)
	if (PC->PlayerCameraManager && !IsReturnHeld()) PC->PlayerCameraManager->StopCameraFade();
	UE_LOG(LogLastGod, Log, TEXT("Resume: play waits on the pause page"));
}

// when the player comes back to the game its textures are asked for, and the game goes on. It must not wait here: when
// the app is left again in such a moment, Android's thread for its windows and touches waits for the game
void ALGGameMode::HoldOnReturn()
{
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (PC && PC->PlayerCameraManager) PC->PlayerCameraManager->SetManualCameraFade(1.f, FLinearColor::Black, false);
	IStreamingManager::Get().UpdateResourceStreaming(0.f, true);
	const bool bAsks = IsReturnHeld(); // (away and back while the last return was still held)
	ReturnAt = FPlatformTime::Seconds();
	// (the engine's own ticker: it goes on while the game is paused)
	if (TickReturn() && !bAsks) FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this](float) { return TickReturn(); }));
}

bool ALGGameMode::TickReturn()
{
	if (!IsReturnHeld()) return false;
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
	// (given no time to wait, the textures' manager only counts what is still on its way. It alone is asked: all of them together would
	// also call off every sound that is being loaded, as StreamAllResources did)
	const FStreamingManagerCollection& Streaming = IStreamingManager::Get();
	const int32 Coming = Streaming.IsTextureStreamingEnabled() ? Streaming.GetRenderAssetStreamingManager().BlockTillAllRequestsFinished(-1.f) : 0;
	const double Since = FPlatformTime::Seconds() - ReturnAt;
	if (!LGCore::Controls::ReturnShows(Since, Coming, Hud && Hud->IsLoadingGateUp())) return true;
	ReturnAt = -1.0;
	if (ALGCameraManager* Lens = PC ? Cast<ALGCameraManager>(PC->PlayerCameraManager) : nullptr; Lens && Lens->IsHeldBlack())
	{
		if (bReturnPause) Lens->StopCameraFade(); // (the return's own page is open: the picture stands clear behind it)
		else Lens->StartCameraFade(1.f, 0.f, 0.6f, FLinearColor::Black, false, false);
	}
	UE_LOG(LogLastGod, Log, TEXT("Resume: textures streamed back behind black after %.2f s, %d still on their way"), Since, Coming);
	return false;
}

void ALGGameMode::OnPageClosed()
{
	if (!bReturnPause) return;
	bReturnPause = false;
	if (ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>()) Tokens->DelayAttacks(LGCore::Controls::ReturnGrace);
	if (ALGCharacter* A = Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(this, 0))) A->SetImmune(LGCore::Controls::ReturnGrace);
	UE_LOG(LogLastGod, Log, TEXT("Resume: no foe lands a blow for %.1f s"), LGCore::Controls::ReturnGrace);
}

bool ALGGameMode::OnPausePressed()
{
	if (IsAutomated() || !ShotsDir.IsEmpty()) return false;
	// no pause menu over the death moment (the "YOU FELL" page follows it and asks)
	if (IsDefeatShowing()) return true;
	const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
	ULGMenuWidget* M = Hud ? Hud->GetMenus() : nullptr;
	if (!M) return false;
	if (!M->IsOpen()) M->Open(ELGMenuPage::Pause);
	return true;
}

ALGThornSeal* ALGGameMode::RaiseGateSeal(bool bSunk)
{
	if (GateSeal && !GateSeal->IsDone()) return nullptr;
	FVector At = LG::FromJs(Gate.X, 0.0, Gate.Y);
	FHitResult Hit;
	// (traced from under the lintel, as Chapter I's wall)
	if (GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 250.f), At - FVector(0, 0, 1000.f), ECC_WorldStatic, FCollisionQueryParams(SCENE_QUERY_STAT(LGGateSeal2), true))) At.Z = Hit.ImpactPoint.Z;
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	GateSeal = GetWorld()->SpawnActor<ALGThornSeal>(At, FRotator::ZeroRotator, SP);
	if (!GateSeal) return nullptr;
	GateSeal->Build(9.4f);
	GateSeal->SetGuarded(true); // (his own FIRE does not burn it open while he fights the Captain in front of it)
	if (bSunk) GateSeal->StartSunk();
	return GateSeal;
}

void ALGGameMode::BurnGateSeal()
{
	// the seal across the mountain gate burns away when the gate opens (the grown briar wall, ALGThornSeal)
	if (GateSeal) GateSeal->Open();
	const FVector At = LG::FromJs(Gate.X, 0.0, Gate.Y);
	for (TActorIterator<APointLight> It(GetWorld()); It; ++It)
		if (FVector::Dist2D(It->GetActorLocation(), At) < 300.f) It->GetLightComponent()->SetIntensity(0.f);
}

void ALGGameMode::SkipCinematic()
{
	const bool bWasScene = Director && Director->InCutscene();
	// which scenes players skip (anonymous, once per launch for each; "skip_c1_awakening")
	if (bWasScene) LGEventsRuntime::StageReached(Chapter, UTF8_TO_TCHAR(LGCore::Flow::SkipKey(TCHAR_TO_UTF8(*Director->GetCutName())).c_str()));
	if (Director) Director->SkipCutscene();
	// the stage's own wait for that scene ends with it (LGCore::StageClockAfterSkip)
	if (bWasScene && !Director->InCutscene())
	{
		if (Stage == ELGStage::Attack) LGFirstRaid::LetIn(Foes); // (the raiders who waited for it, in the picture he skips to)
		if (Stage == ELGStage::Awakening) CinematicLeft = LGCore::StageClockAfterSkip(CinematicLeft, LGCore::AwakeningSkipTail);
		else if (Stage == ELGStage::Complete && CompleteTimer > 0.f) CompleteTimer = LGCore::StageClockAfterSkip(CompleteTimer, LGCore::EndingSkipTail);
	}
}

FName ALGGameMode::AwakeningKneel()
{
	return LGUE3::R11On() && LGAnim::NumMapped() > 0 ? FName(TEXT("kneelR11")) : FName(TEXT("kneel"));
}

void ALGGameMode::StageAwakening()
{
	// here (not at a later stage's start) he falls rather than being found lying
	// 1.0.50 (lg.FatherRaid): the raid has seen him fall, here or a few steps short of it: he lies here, and breathes. Also when it has not (his
	// scene came sooner than he could): the cut lays him, and nobody falls in the scene with no blow and nobody near him
	bFatherFalls = !FatherRaid;
	EndCarry();
	CarriedClip = CVarFatherTaken.GetValueOnGameThread() != 0 && CVarFatherTakenAsh.GetValueOnGameThread() == 1 ? ULGForge::TakenClip() : nullptr;
	if (Director) Director->SetFatherCarried(CarriedClip != nullptr);
	if (FatherRaid) FatherRaid->HandOver();
	LayFather();
	bFatherFalls = false;
	PlaceArin(0.9, 14.9, -PI * 0.5);
	// (shots 1-3, 21 s: Arin knelt by him; the roar moved to the ash-rising shot)
	// (crouched at his side, face up, hands low: the head-down "fixing" kneel bowed his face out of his own line
	// and raised his forearm, coil and all, across Father's face when it held)
	if (ALGCharacter* A = GetArin())
	{
		// (down over 1.0.46's 21 s, then held through the father's four lines: the hold below)
		// (at once, not blended out of whatever the raid left him in: the scene cuts to him)
		const float Rate = LGAnim::Play(A, AwakeningKneel(), LGCore::Flow::AwakeningKneelDown, 0.f, 0.f);
		UE_LOG(LogLastGod, Log, TEXT("Awakening: Arin %s, rate %.3f"), *AwakeningKneel().ToString(), Rate);
	}
	// (out of black, LGCore::Flow::AwakeningBlack: nobody sees the two being posed. The fade ends by itself, whatever is skipped)
	if (const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0); PC && PC->PlayerCameraManager)
		PC->PlayerCameraManager->StartCameraFade(LGCore::Flow::AwakeningFadeFrom, 0.f, LGCore::Flow::AwakeningFadeIn, FLinearColor::Black, false, false);
}

static TAutoConsoleVariable<float> CVarFatherPropT(TEXT("lg.FatherPropT"), 0.55f, TEXT("1.0.29: the get-up clip's time the dying father is held at (0.46 reclined, 0.62 sitting up)"));
float ALGGameMode::FatherPropT() { return CVarFatherPropT.GetValueOnGameThread(); }

void ALGGameMode::LayFather()
{
	if (bFatherLaid) return;
	const FVector Stand = LG::FromJs(-0.8, 0.0, 16.0);
	for (TActorIterator<ASkeletalMeshActor> It(GetWorld()); It; ++It)
	{
		// (the one who fought in the raid, wherever it left him; else the one at the map's marker)
		if (FatherBody.IsValid() ? *It != FatherBody.Get() : FVector::Dist2D(It->GetActorLocation(), Stand) > 150.f) continue;
		// on his back, head toward the well (JS +z), his feet 1.75 m south of where the shots find his face (0.05, 14.8)
		const FRotator R0 = It->GetActorRotation();
		const FVector LocalFront = R0.UnrotateVector(LG::FromJs(0.0, 0.0, 1.0).GetSafeNormal()), LocalUp = FVector::UpVector;
		const FVector LocalSide = FVector::CrossProduct(LocalUp, LocalFront);
		const FVector HeadDir = LG::FromJs(0.0, 0.0, 1.0).GetSafeNormal(), WorldUp = FVector::UpVector;
		const FVector WorldSide = FVector::CrossProduct(HeadDir, WorldUp);
		const FMatrix A(LocalFront, LocalSide, LocalUp, FVector::ZeroVector), B(WorldUp, WorldSide, HeadDir, FVector::ZeroVector);
		FVector At = LG::FromJs(0.1, 0.0, 13.05);
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LGFatherGround), false, *It);
		if (GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 3000.f), At - FVector(0, 0, 3000.f), ECC_Visibility, Q)) At.Z = Hit.ImpactPoint.Z;
		if (USkeletalMeshComponent* Body = It->GetSkeletalMeshComponent()) Body->SetCollisionEnabled(ECollisionEnabled::NoCollision); // (the trial places Arin at his feet)
		// (22 cm up, not 10: at 10 the back of his head and his shoulders sank into the ground and half his face with
		// them) 1.0.29 (held production on it: "his shoulder fills the frame, Arin's boot in the corner, his face small
		// at the edge"): flat on his back no lens could give an eye-level close-up: from above it showed his shoulder
		// and crown, from his side Arin's fur. He now lies propped on his hands, raising himself to speak to his son
		// (the get-up clip's beat at 0.55 s: pelvis down, chest up, head 60 cm off the ground), facing the way he
		// stood, so the scene's lens meets his face at its own height
		if (ALGEnemy::R37Scenes())
			if (USkeletalMeshComponent* Body = It->GetSkeletalMeshComponent())
				if (UAnimSequenceBase* Prop = LoadObject<UAnimSequenceBase>(nullptr, TEXT("/Game/Characters/Anims/Retargeted/UAL2_Standard_Armature_LayToIdle.UAL2_Standard_Armature_LayToIdle"), nullptr, LOAD_NoWarn | LOAD_Quiet))
				{
					It->SetActorLocationAndRotation(At, FRotator(0.f, R0.Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
					// at the scene's start he falls there first (TickFatherFall raises him onto his hands after)
					static IConsoleVariable* FallVar = IConsoleManager::Get().FindConsoleVariable(TEXT("lg.R39FatherFall"));
					UAnimSequenceBase* Fall = bFatherFalls && (!FallVar || FallVar->GetInt() != 0) ? LoadObject<UAnimSequenceBase>(nullptr, TEXT("/Game/Characters/Anims/Retargeted/UAL1_Standard_Anim_Armature_Death01.UAL1_Standard_Anim_Armature_Death01"), nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr;
					if (Fall)
					{
						Body->SetAnimationMode(EAnimationMode::AnimationSingleNode);
						Body->PlayAnimation(Fall, false);
						Body->SetPlayRate(1.f);
						FatherBody = *It;
						FatherFallT = 0.f;
						FatherFallLen = FMath::Clamp(Fall->GetPlayLength(), 0.6f, 2.4f);
						It->Tags.AddUnique(TEXT("LGFatherPropped"));
						UE_LOG(LogLastGod, Log, TEXT("Father falls by the well at %s (%s, %.2f s), then props himself up"), *It->GetActorLocation().ToCompactString(), *Fall->GetName(), FatherFallLen);
						bFatherLaid = true;
						break;
					}
					Body->SetAnimationMode(EAnimationMode::AnimationSingleNode);
					Body->PlayAnimation(Prop, false);
					Body->SetPosition(FatherPropT(), false);
					Body->SetPlayRate(0.f);
					It->Tags.AddUnique(TEXT("LGFatherPropped"));
					UE_LOG(LogLastGod, Log, TEXT("Father propped on his hands by the well at %s (%s at %.2f s)"), *It->GetActorLocation().ToCompactString(), *Prop->GetName(), FatherPropT());
					bFatherLaid = true;
					break;
				}
		It->SetActorLocationAndRotation(At + FVector(0.f, 0.f, LGUE3::R8On() ? 22.f : 10.f), (A.GetTransposed() * B).Rotator(), false, nullptr, ETeleportType::TeleportPhysics);
		// he stood at the marker with his arms folded, and was laid down still folded: in every one of his dying
		// lines a forearm lay across his chin and mouth, whatever the lens did (396 lens tries, none both facing
		// him and clear of the arm). Laid, he holds the plain idle's first beat: arms at his sides
		if (ALGEnemy::R36Combat())
			if (USkeletalMeshComponent* Body = It->GetSkeletalMeshComponent())
				if (UAnimSequenceBase* Rest = LoadObject<UAnimSequenceBase>(nullptr, TEXT("/Game/Characters/Anims/Retargeted/UAL1_Standard_Anim_Armature_Idle_Loop.UAL1_Standard_Anim_Armature_Idle_Loop"), nullptr, LOAD_NoWarn | LOAD_Quiet))
				{
					Body->SetAnimationMode(EAnimationMode::AnimationSingleNode);
					Body->PlayAnimation(Rest, false);
					Body->SetPosition(0.2f, false);
					Body->SetPlayRate(0.f);
					UE_LOG(LogLastGod, Log, TEXT("Father laid with his arms at his sides (%s)"), *Rest->GetName());
				}
		// (probe, -devFatherProbe=<anim path>: the clip's bones in component space every 0.1 s, then the clip plays slowly)
		{
			FString ProbePath;
			if (FParse::Value(LGLaunch::Line(), TEXT("devFatherProbe="), ProbePath))
				if (USkeletalMeshComponent* Body = It->GetSkeletalMeshComponent())
					if (UAnimSequenceBase* Clip = LoadObject<UAnimSequenceBase>(nullptr, *ProbePath, nullptr, LOAD_NoWarn | LOAD_Quiet))
					{
						It->SetActorLocationAndRotation(At, FRotator(0.f, R0.Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
						UE_LOG(LogLastGod, Log, TEXT("FatherProbe actor at %s yaw %.1f"), *At.ToCompactString(), R0.Yaw);
						Body->SetAnimationMode(EAnimationMode::AnimationSingleNode);
						Body->PlayAnimation(Clip, false);
						const float Len = Clip->GetPlayLength();
						for (float T = 0.f; T <= Len + 0.01f; T += 0.1f)
						{
							Body->SetPosition(T, false);
							Body->TickAnimation(0.f, false);
							Body->RefreshBoneTransforms();
							auto P = [Body](const TCHAR* B) { return Body->GetBoneIndex(B) == INDEX_NONE ? FVector::ZeroVector : Body->GetSocketTransform(B, RTS_Component).GetLocation(); };
							UE_LOG(LogLastGod, Log, TEXT("FatherProbe %s t %.2f/%.2f head %s pelvis %s handL %s handR %s footL %s footR %s spine3 %s"), *Clip->GetName(), T, Len,
								*P(TEXT("head")).ToCompactString(), *P(TEXT("pelvis")).ToCompactString(), *P(TEXT("hand_l")).ToCompactString(), *P(TEXT("hand_r")).ToCompactString(),
								*P(TEXT("foot_l")).ToCompactString(), *P(TEXT("foot_r")).ToCompactString(), *P(TEXT("spine_03")).ToCompactString());
						}
						// a hold sweep: each pose held 4 s, from the first scene frame
						static TArray<float> Holds = { 0.30f, 0.38f, 0.46f, 0.54f, 0.62f, 0.70f, 0.78f, 0.86f };
						Body->SetPosition(Holds[0], false);
						Body->SetPlayRate(0.f);
						TWeakObjectPtr<USkeletalMeshComponent> WB = Body;
						static int32 HoldIx = 0;
						FTimerHandle Th;
						GetWorldTimerManager().SetTimer(Th, FTimerDelegate::CreateLambda([WB]()
						{
							if (!WB.IsValid()) return;
							HoldIx = (HoldIx + 1) % Holds.Num();
							WB->SetPosition(Holds[HoldIx], false);
							UE_LOG(LogLastGod, Log, TEXT("FatherProbe hold %.2f"), Holds[HoldIx]);
						}), 4.f, true);
					}
		}
		UE_LOG(LogLastGod, Log, TEXT("Father laid by the well at %s"), *It->GetActorLocation().ToCompactString());
		bFatherLaid = true;
		break;
	}
}

void ALGGameMode::PlaceArin(double JsX, double JsZ, double JsYaw)
{
	ALGCharacter* A = GetArin();
	if (!A) return;
	FVector At = LG::FromJs(JsX, 0.0, JsZ);
	FHitResult Hit;
	// (Part 2: from 90 m on Chapter IV's spire, as SpawnFoe; round 24: the ground's own channel, complex, never Arin: the
	// visibility trace missed Chapter I's terrain at the raid and left him at sea level, 1.2 m inside the ground)
	if (GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, Chapter >= 4 ? 9000.f : 5000.f), At - FVector(0, 0, 5000.f), ECC_WorldStatic, FCollisionQueryParams(SCENE_QUERY_STAT(LGPlaceArin), true, A))) At.Z = Hit.ImpactPoint.Z;
	At.Z += 100.f;
	LGSolid::Place(A, At, nullptr, 240.f);
	A->AwaitGround();
	A->SetActorRotation(FRotator(0.f, LG::YawFromJs(JsYaw), 0.f));
	if (AController* C = A->GetController()) C->SetControlRotation(FRotator(-6.f, LG::YawFromJs(JsYaw), 0.f));
}

ALGEnemy* ALGGameMode::SpawnFoe(ELGFoeKind Kind, double JsX, double JsZ, float FoeHealth, const FString& LookKey)
{
	TickHelp(); // (the next beat's foes stand up without the last one's help)
	FVector At = LG::FromJs(JsX, 0.0, JsZ);
	FHitResult Hit;
	// Part 2: the Stormteeth climb to 58 m, above the trace's 50 m start: the court's wave and a later boss spawned
	// under the bridge and fell into the drop (the boss lens pitched straight down after her). From Chapter IV the trace
	// runs from 90 m down to the drop's floor; Part 1's chapters keep theirs (on the ground's own channel, complex:
	// the visibility trace missed Chapter I's terrain and left Arin at sea level inside it)
	const float Top = Chapter >= 4 ? 9000.f : 5000.f, Bottom = Chapter >= 4 ? 9500.f : 5000.f;
	if (GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, Top), At - FVector(0, 0, Bottom), ECC_WorldStatic, FCollisionQueryParams(SCENE_QUERY_STAT(LGSpawnFoe), true))) At.Z = Hit.ImpactPoint.Z;
	// Chapter II's glasswater lies 57 m down, under the trace's floor: Mardun came into his fight at sea
	// level, high over the gorge, and fell 57 m in front of the player. A miss looks on down from the same top; a miss there too is logged
	else if (GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, Top), At - FVector(0, 0, 15000.f), ECC_WorldStatic, FCollisionQueryParams(SCENE_QUERY_STAT(LGSpawnFoe), true)))
	{
		UE_LOG(LogLastGod, Log, TEXT("SpawnFoe: kind %d at (%.0f, %.0f): the ground is %.1f m down, under the first trace"), static_cast<int32>(Kind), JsX, JsZ, -Hit.ImpactPoint.Z / 100.f);
		At.Z = Hit.ImpactPoint.Z;
	}
	else UE_LOG(LogLastGod, Warning, TEXT("SpawnFoe: kind %d at (%.0f, %.0f): no ground under it, spawned at %.0f"), static_cast<int32>(Kind), JsX, JsZ, At.Z);
	const FRotator Facing(0.f, LG::YawFromJs(0.0), 0.f);
	// configured before it finishes spawning, so its BeginPlay dresses the right kind (configured after
	// BeginPlay had run, and every Part 1 foe and boss came out as a plain raider); stood on the ground at its scale
	ALGEnemy* E = GetWorld()->SpawnActorDeferred<ALGEnemy>(EnemyClass ? EnemyClass.Get() : ALGEnemy::StaticClass(), FTransform(Facing, At), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	if (E)
	{
		E->LookOverride = LookKey; // (before Configure, which sizes a boss by its look)
		E->Configure(Kind, FoeHealth);
		At.Z += 100.f * E->GetActorScale3D().Z + 2.f;
		// (at unit scale: FinishSpawning composes the actor's own transform, which Configure already scaled, with this
		// one; v0.5 S1-loop 11 passed the scale again and every boss came out squared: Mardun 7.3x Arin, not 2.7x)
		E->FinishSpawning(FTransform(Facing, At));
		Foes.Add(E);
	}
	return E;
}

void ALGGameMode::ClearFoes()
{
	for (ALGEnemy* E : Foes)
		if (IsValid(E)) E->Destroy();
	Foes.Reset();
}

void ALGGameMode::BeginStage(ELGStage NewStage)
{
	ALGCharacter* A = GetArin();
	// a darshan still running ends with its stage; the next stage may try it again
	if (Darshan) { Darshan->Abort(); Darshan->bTried = false; }
	DarshanEmberAt = -1.f;
	Stage = NewStage;
	StageTime = 0.f;
	// the mandir's scene ends with its stage; the sthan's bow is offered at the gate and on the ascent
	if (ULGMandir* M = GetMandir()) M->StageChanged();
	// where players get to in Chapter One (anonymous, once per launch for each stage; a bot run sends nothing)
	if (NewStage != ELGStage::Directed) LGEventsRuntime::StageReached(Chapter, StaticEnum<ELGStage>()->GetNameStringByValue(static_cast<int64>(NewStage)));
	ULGTutorialSubsystem* Tutorial = GetWorld()->GetSubsystem<ULGTutorialSubsystem>();
	if (Tutorial && NewStage == ELGStage::Father) Tutorial->RaidWon();
	if (Tutorial && NewStage != ELGStage::Attack) Tutorial->Abort();
	// the first raid's floor (LGCore::Flow::GuardsFirstRaid) is the raid's alone
	if (A && A->GetHealth() && NewStage != ELGStage::Attack) A->GetHealth()->SetFloor(0.f);
	if (NewStage >= ELGStage::Awakening && NewStage != ELGStage::Awakening) LayFather();
	// (LGCore::Flow::FatherGone): taken in the awakening, he is not by the well at any later stage (a skipped scene,
	// a load at a later checkpoint)
	if (Chapter == 1 && NewStage != ELGStage::Directed && LGCore::Flow::FatherGone(CVarFatherTaken.GetValueOnGameThread() != 0, static_cast<LGCore::Flow::EStage>(static_cast<int>(NewStage)), 0.f)) TakeFather(false);
	if (NewStage != ELGStage::Awakening) { EndAsh(); EndCarry(); }
	DressFatherArms();
	FaceFather();
	StageFatherRaid(NewStage); // (LGFatherRuntime.cpp, lg.FatherRaid): his own part in the raid
	switch (NewStage)
	{
	case ELGStage::Arrival:
	{
		Checkpoint = ELGStage::Arrival;
		SaveChapterOne(ELGStage::Arrival);
		ClearFoes();
		bGateOpen = false;
		// (LGCore::Flow::FirstPlay): a new install's first arrival starts 2 m short of USE's reach of the well
		const ULGSaveSubsystem* FirstSave = GetGameInstance()->GetSubsystem<ULGSaveSubsystem>();
		const ULGSettingsSave* FirstSet = FirstSave ? FirstSave->GetSettings() : nullptr;
		bFirstPlay = LGCore::Flow::FirstPlay(CVarFirstFightFast.GetValueOnGameThread() != 0, IsAutomated() || ULGTutorialSubsystem::IsAutomatedRun() || !ShotsDir.IsEmpty(), bMenuBackdrop,
			FirstSet ? FirstSet->HudLessons : LGCore::Wire::HudUndecided, FirstSet && FirstSet->bTutorialDone, bRestartingFight);
		ArrivalAt = FPlatformTime::Seconds();
		// (LGCore::Flow::ColdOpen): a first play goes straight into the raid's scene at the raid's spot once the loading
		// gate is down (TickColdOpen), with no walk and no USE before it
		bColdOpenPending = LGCore::Flow::ColdOpen(CVarColdOpen.GetValueOnGameThread() != 0, bFirstPlay);
		if (bFirstPlay) UE_LOG(LogLastGod, Log, TEXT("First play: %s, the raid scene from %.2f s (%.1f s after launch)"),
			bColdOpenPending ? TEXT("the cold open at the raid's spot") : *FString::Printf(TEXT("the arrival %.0f m from the well"), LGCore::Flow::ArrivalStartZ(true) - LGCore::Flow::WellZ),
			FMath::Max(CVarFirstRaidFrom.GetValueOnGameThread(), LGCore::Flow::ColdOpenFrom), ArrivalAt - GStartTime);
		PlaceArin(0.0, bColdOpenPending ? LGCore::Flow::ColdOpenZ : LGCore::Flow::ArrivalStartZ(bFirstPlay), PI);
		if (Tutorial && !bColdOpenPending) Tutorial->BeginWalk();
		if (ULGMusicSubsystem* M = Music()) { M->SetTrial(false); M->SetHomeMix(TEXT("village")); M->Explore(TEXT("village"), TEXT("Chapter I: arrival")); }
		break;
	}
	case ELGStage::Attack:
		// the raiders break in from two sides (between the houses on the left, and two abreast down the lane), so Arin is
		// flanked at once instead of meeting a single file
		if (Checkpoint == ELGStage::Arrival && StageTime == 0.f && Foes.Num() == 0 && A && JsDist(A->GetActorLocation(), Well) > 6.0) PlaceArin(0.0, 19.0, PI);
		// (and from beside the well too, behind the scene's first picture: his father brings him the sword there)
		else if (FatherRaid && Director && !bRestartingFight && A) PlaceArin(LGCore::FatherRaid::Son.X, LGCore::FatherRaid::Son.Z, PI);
		ClearFoes();
		// no sword combat: "Take the blade" and the blade answers as the Cinder Tethers (the fire waits for the
		// awakening)
		if (A) A->UnlockTethers();
		if (Director) Director->SetForgeShown(FatherRaid && !bRestartingFight && FatherRaid->EmptyHands(A, Director)); // (he is given the sword in the scene, the chains come as it ends)
		// UE-2: the raid's cutscene keeps the village bed (its bell brings the drums in, chapter1.json); a retry, or no
		// cutscene, goes straight to the fight
		if (ULGMusicSubsystem* M = Music())
		{
			M->SetTrial(false);
			M->SetHomeMix(TEXT("village"));
			if (bRestartingFight || !Director) M->Combat(TEXT("the raid again"), true);
		}
		// a first play opens the scene at the chains (lg.FirstRaidFrom); a replay, a retry and the bots see all of it.
		// 1.0.50: on the father, where the narrator has said the bell's line on the loading card (LGWaitStory.h)
		if (Director && !bRestartingFight) Director->RunScene(TEXT("attack"), bFirstPlay ? LGCore::Flow::RaidOpens(CVarFirstRaidFrom.GetValueOnGameThread(), ToldOnCard()) : 0.f);
		bFirstFightPending = !bRestartingFight;
		// (LGCore::Flow::FirstRaid): decided before the practice begins (it marks itself finished mid-raid)
		{
			const ULGSaveSubsystem* RaidSave = GetGameInstance()->GetSubsystem<ULGSaveSubsystem>();
			const ULGSettingsSave* RaidSet = RaidSave ? RaidSave->GetSettings() : nullptr;
			bFirstRaid = LGCore::Flow::FirstRaid(IsAutomated() || ULGTutorialSubsystem::IsAutomatedRun() || !ShotsDir.IsEmpty(), !RaidSet || RaidSet->bTutorialDone);
		}
		// and the first raid keeps the practice's floor to its end (the practice's own ends with its last step)
		if (A && A->GetHealth()) A->GetHealth()->SetFloor(LGCore::Flow::GuardsFirstRaid(CVarFirstRaidGuard.GetValueOnGameThread() != 0, bFirstRaid) ? A->GetHealth()->GetMaxHealth() * LGCore::Flow::FirstRaidFloor : 0.f);
		// the practice (combo, Tether Pull, dodge timing) the first time the raid starts, not on a retry
		if (Tutorial) { if (bRestartingFight) Tutorial->Abort(); else Tutorial->BeginRaid(); }
		// (he stood still between the two men while the father brings the sword, in the first moving picture of a first
		// play that has heard the bell on its loading card: he is there when play begins)
		RaiderAfterScene = SpawnFoe(ELGFoeKind::Raider, -4.5, 14.5, 75.f);
		if (RaiderAfterScene.IsValid() && bFirstFightPending && Director && Director->InCutscene()) RaiderAfterScene->SetActorHiddenInGame(true);
		// (up the lane beside the third. He stood at (5.0, 24.0), behind the lens: he came past it, and his axe and
		// shield filled the picture's right side in the first seconds of play)
		SpawnFoe(ELGFoeKind::Raider, 2.0, 5.0, 75.f);
		SpawnFoe(ELGFoeKind::Raider, 0.5, 7.0, 60.f);
		RaidGrace.Begin(); // (also when it starts again after a defeat)
		// 1.0.50 (LGFatherRuntime.cpp, lg.RaidersWait): nobody stands about in the scene. They are there as it ends
		if (Director && Director->InCutscene() && !bRestartingFight) LGFirstRaid::KeepOut(Foes);
		break;
	case ELGStage::Awakening:
		// the dying-line shots look at the ground by the well (the father lying there, Arin knelt at his side);
		// he stood at the well and Arin stayed wherever E was pressed, so for ~7 s the shot showed only snow and Arin's hand
		StageAwakening();
		if (ULGMusicSubsystem* M = Music()) M->Scored(ELGCue::Awakening, 0.f, 0.05f, TEXT("Chapter I: the awakening"));
		CinematicLeft = FMath::Max(2.5f, Director ? Director->RunScene(TEXT("awakening")) : 0.f);
		break;
	case ELGStage::Trial:
		Checkpoint = ELGStage::Trial;
		SaveChapterOne(ELGStage::Trial);
		ClearFoes();
		if (A)
		{
			A->UnlockTethers();
			A->UnlockFire();
			A->GetHealth()->ResetHealth();
			A->SetStamina(100.f);
		}
		PlaceArin(0.0, 13.0, PI);
		SpawnFoe(ELGFoeKind::Hunter, 0.0, 4.0, 104.f);
		// the awakening rings out into the hunter's fight: drums and ostinato, the choir for its first 4 bars
		if (ULGMusicSubsystem* M = Music())
		{
			const bool bFromScene = M->GetCue() == ELGCue::Awakening;
			M->EndScored(false);
			M->SetTrial(true, true);
			M->Combat(bFromScene ? TEXT("the awakening ends") : TEXT("the trial again"), true);
		}
		break;
	case ELGStage::Gate:
		if (A) { A->UnlockTethers(); A->UnlockFire(); }
		if (ULGMusicSubsystem* M = Music()) { M->SetTrial(false); M->SetHomeMix(TEXT("mountain")); M->EndCombat(TEXT("mountain"), TEXT("the hunter falls")); }
		// (lg.GateHintEarly): a checkpoint here, so a quit at the seal
		// comes back to the seal, not to the hunter's trial
		if (ALGBellwardSeal::EarlyHelp())
		{
			Checkpoint = ELGStage::Gate;
			SaveChapterOne(ELGStage::Gate);
		}
		// opened from its checkpoint (or lg.Start gate), Arin stands on the trial ground facing the seal (he stood
		// wherever the map started him)
		if (bLoadingCheckpoint) PlaceAtCheckpoint(ELGStage::Gate);
		break;
	case ELGStage::Ascent:
		if (ULGMusicSubsystem* M = Music()) { M->SetHomeMix(TEXT("mountain")); M->Explore(TEXT("mountain"), TEXT("the gate burns open")); }
		break;
	case ELGStage::Father:
		if (ULGMusicSubsystem* M = Music()) { M->SetTrial(false); M->SetHomeMix(TEXT("grief")); M->EndCombat(TEXT("grief"), TEXT("the raid is won")); }
		// (LGCore::Flow, "Raid won"): a checkpoint here (a quit no longer replays the raid and its practice); his
		// scene follows by itself (Tick)
		FatherCalm = 0.f;
		if (CVarRaidWonFlow.GetValueOnGameThread() != 0) SaveChapterOne(ELGStage::Father);
		// the first raid won is a good moment (LGReview), 2 s on at the earliest; the one-time cards wait for it. Noted
		// once: the flag goes with it
		if (LGCore::Flow::AsksAtRaidWon(CVarRaidWonAsk.GetValueOnGameThread() != 0, bFirstRaid))
			LGReview::GoodMoment(GetWorld(), UTF8_TO_TCHAR(LGCore::ReviewRule::RaidWon), false, false, LGCore::Flow::RaidAskDelay);
		bFirstRaid = false;
		break;
	case ELGStage::Altar:
		if (ULGMusicSubsystem* M = Music()) M->BossDown();
		TameShrineEmber();
		// Veyr down, a checkpoint at the shrine (a quit here no longer means his fight again; a defeat here, a fall,
		// comes back here too). Opened from it, Arin stands on the stone path before the ember
		Checkpoint = ELGStage::Altar;
		SaveChapterOne(ELGStage::Altar);
		if (bLoadingCheckpoint) PlaceAtCheckpoint(ELGStage::Altar);
		// the mandir behind the shrine, as the save left it (it replaces the darshan's film)
		// (a save from before the mandir that had already gone past it finds the scene done, LGCore::Mandir::PastItBefore)
		if (ULGMandir* M = GetMandir(); M && M->HasMandir())
		{
			const bool bDoneBefore = MandirDoneBefore();
			M->BeginAltar(bDoneBefore ? LGCore::Mandir::DoneBefore() : SavedMandir(), bLoadingCheckpoint, bDoneBefore);
		}
		break;
	case ELGStage::Boss:
		Checkpoint = ELGStage::Boss;
		SaveChapterOne(ELGStage::Boss);
		bGateOpen = true;
		BurnGateSeal();
		ClearFoes();
		if (A)
		{
			A->UnlockTethers();
			A->UnlockFire();
			A->GetHealth()->ResetHealth();
			A->SetStamina(100.f);
		}
		PlaceArin(0.0, -15.0, PI);
		// a retry after a defeat starts at the phase reached (Veyr at that phase's health, Arin whole); a fresh
		// fight at phase 1
		if (!bRestartingFight)
		{
			VeyrPhaseReached = 1;
			// (who fights him: a player who never chose his difficulty, or on which one)
			using EM = LGCore::Difficulty::EMode;
			const EM Level = ULGSaveSubsystem::Difficulty(this);
			LGEventsRuntime::MomentReached(Chapter, !ULGSaveSubsystem::DifficultyChosen(this) ? TEXT("boss_new") : Level == EM::Story ? TEXT("boss_story") : Level == EM::Godslayer ? TEXT("boss_god") : TEXT("boss_warrior"));
		}
		else LGEventsRuntime::MomentReached(Chapter, TEXT("boss_again")); // (he fell to him and stands before him again)
		VeyrPhase = VeyrPhaseReached;
		if (ALGEnemy* Veyr = SpawnFoe(ELGFoeKind::Veyr, 0.0, -24.0, 330.f); Veyr && bRestartingFight && VeyrPhaseReached > 1) Veyr->StartVeyrPhase(VeyrPhaseReached);
		// the boss loop behind its low-pass under Veyr's lines, opened when the cutscene ends; a retry unfiltered
		if (ULGMusicSubsystem* M = Music())
		{
			M->SetTrial(false);
			M->SetHomeMix(TEXT("mountain"));
			if (Director && !bRestartingFight) M->BossIntro();
			else M->BossFight(TEXT("Veyr again"));
		}
		if (Director && !bRestartingFight) Director->RunScene(TEXT("boss"));
		break;
	case ELGStage::Complete:
		// the shrine's ember shows the road east: Chapter II after the closing lines
		if (ULGMusicSubsystem* M = Music()) M->Scored(ELGCue::Ending, 0.f, 0.05f, TEXT("Chapter I: the ending"));
		// the line was said in the mandir (Vishnu's take, the same words): the ending leaves out its own take of
		// them, the fire's (heard once)
		// 1.0.50 (lg.FireSpeaks): the fire says its line whatever was heard before.
		if (CVarFireSpeaks.GetValueOnGameThread() == 0)
			if (Director && Mandir && Mandir->LineHeard()) Director->DropVoice(ULGMandir::EndingVoiceName());
		CompleteTimer = 3.f + (Director ? Director->RunScene(TEXT("ending")) : 6.f);
		break;
	default:
		break;
	}
}

bool ALGGameMode::Interact(ALGCharacter* Arin)
{
	if (!Arin) return false;
	// in the drake yard CONTEXT is the fight's (PULL, RUN UP, the climb); the chains never fly on their own
	if (LGDrakeYard::Interact(GetWorld())) return true;
	if (IsDirected()) return Director->Interact(Arin);
	// the sthan's court, any stage of Chapter One: its bell, the cow (LGCourtRuntime.cpp)
	if (Mandir && Mandir->TapSthan()) return true;
	const FVector P = Arin->GetActorLocation();
	if (Stage == ELGStage::Arrival && JsDist(P, Well) < 3.0) { BeginStage(ELGStage::Attack); return true; }
	if (FatherStillUp()) return false; // (not while he is still on his feet)
	if (Stage == ELGStage::Father && JsDist(P, Well) < 3.0 && !AnyFoeAlive(3000.f)) { BeginStage(ELGStage::Awakening); return true; }
	// the mandir: the fire, a lamp, the bell, the blades (the bow is a hold: BowHoldTakes); the ember ends the chapter (the
	// block below, whose darshan stands down while the mandir is in the map) only once the scene is done and his blades are
	// his again
	if (Stage == ELGStage::Altar && Mandir && Mandir->HasMandir())
	{
		if (Mandir->Tap()) return true;
		// (nor while the way out waits for Mahadev's court: E there would end the chapter without him, 9 s at most)
		if (Mandir->Scene.Stage != LGCore::Mandir::EStage::BladesTaken || !Mandir->ShivaComing().WayReady()) return false;
	}
	if (Stage == ELGStage::Altar && JsDist(P, Altar) < 3.3)
	{
		// (lg.Darshan): the darshan first, if it has not been seen (a player who runs straight to the ember); the
		// next E at the ember ends the chapter
		bool bWaits = false;
		if (TickDarshan(true, &bWaits)) return true;
		// (E while a blow still recovers, in the air or under the hammer's card: the darshan begins the first calm frame at
		// the ember instead of the chapter ending without it; only a second E EmberWaitSeconds later ends it without)
		if (bWaits && (DarshanEmberAt < 0.f || StageTime - DarshanEmberAt < LGCore::Darshan::EmberWaitSeconds))
		{
			if (DarshanEmberAt < 0.f) DarshanEmberAt = StageTime;
			return true;
		}
		BeginStage(ELGStage::Complete);
		return true;
	}
	return false;
}

bool ALGGameMode::DarshanHolds() const
{
	return (Darshan && Darshan->IsActive()) || (Mandir && Mandir->Holds());
}

void ALGGameMode::DarshanHold(bool bDown)
{
	// (the mandir's settle and voice line, the sthan's settle: the same skip by holding)
	if (Mandir && Mandir->Holds()) { Mandir->Hold(bDown); return; }
	if (Darshan) Darshan->Hold(bDown);
}

bool ALGGameMode::IsDarshanSeen() const
{
	if (bDarshanSeenHere) return true;
	const ULGSaveSubsystem* Saves = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
	return Saves && Saves->IsDarshanSeen();
}

void ALGGameMode::MarkDarshanSeen()
{
	bDarshanSeenHere = true;
	// (as SaveChapterOne: never from a bot's run, the screenshot tour or the title's backdrop)
	if (IsAutomated() || !ShotsDir.IsEmpty() || bMenuBackdrop) return;
	if (ULGSaveSubsystem* Saves = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr) Saves->MarkDarshanSeen(true);
}

void ALGGameMode::MarkDarshanAttempted()
{
	ULGSaveSubsystem* Saves = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
	if (!Saves) return;
	// (as MarkDarshanSeen: never written from a bot's run, the screenshot tour or the title's backdrop)
	if (IsAutomated() || !ShotsDir.IsEmpty() || bMenuBackdrop) { Saves->bDarshanAttemptedThisLaunch = true; return; }
	Saves->MarkDarshanAttempted(true);
}

bool ALGGameMode::IsDarshanHeldAfterCrash() const
{
	const ULGSaveSubsystem* Saves = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
	return Saves && LGCore::Darshan::HeldAfterCrash(Saves->IsDarshanAttempted(), IsDarshanSeen(), Saves->bDarshanAttemptedThisLaunch);
}

bool ALGGameMode::TickDarshan(bool bTouchedEmber, bool* bOutWaits)
{
	namespace D = LGCore::Darshan;
	if (bOutWaits) *bOutWaits = false;
	if (Chapter != 1 || Stage != ELGStage::Altar || bMenuBackdrop || !ULGDarshan::SwitchOn()) return false;
	// the mandir is played there now: the film never starts while its pieces are in the map (lg.Mandir 0 brings it back)
	if (ULGMandir* M = GetMandir(); M && M->HasMandir()) return false;
	if (Darshan && (Darshan->IsActive() || Darshan->bTried)) return false;
	ALGCharacter* A = GetArin();
	if (!A) return false;
	D::FWorld W;
	W.bAtShrine = true;
	W.StageSeconds = StageTime;
	W.EmberM = static_cast<float>(JsDist(A->GetActorLocation(), Altar));
	if (!bTouchedEmber && W.EmberM > D::ThresholdM) return false;
	W.bSeen = IsDarshanSeen();
	if (W.bSeen) return false;
	// crash guard: a film begun in an earlier launch that never finished is not started again
	W.bCrashHeld = IsDarshanHeldAfterCrash();
	if (W.bCrashHeld)
	{
		if (!bDarshanHeldNoted)
		{
			bDarshanHeldNoted = true;
			UE_LOG(LogLastGod, Log, TEXT("Darshan: begun in an earlier launch and never finished: not started again (the ember ends the chapter)"));
			LGEventsRuntime::StageReached(1, TEXT("darshan_held"));
		}
		return false;
	}
	W.bAutomated = IsAutomated() || !ShotsDir.IsEmpty();
	// never in a fight: the nearest living foe (a practice dummy is no foe), on the ground's plane as AnyFoeAlive measures
	for (TActorIterator<ALGEnemy> It(GetWorld()); It; ++It)
		if (!It->IsDead() && !It->IsDummy()) W.NearestFoeM = FMath::Min(W.NearestFoeM, static_cast<float>(FVector::Dist2D(It->GetActorLocation(), A->GetActorLocation()) / 100.0));
	const UCharacterMovementComponent* Move = A->GetCharacterMovement();
	W.bBusy = A->IsCinematic() || A->IsMenuOpen() || DefeatTimer >= 0.f || (Director && Director->InCutscene()) || A->GetFinisherFoe() != nullptr
		|| (A->HammerCardT >= 0.f && !bTouchedEmber) || (Move && Move->IsFalling()) || (A->GetCombo() && A->GetCombo()->IsAttacking())
		|| (A->GetHealth() && A->GetHealth()->IsDead());
	W.bTouchedEmber = bTouchedEmber;
	if (!D::Due(W))
	{
		if (bOutWaits) *bOutWaits = D::WaitsForCalm(W);
		return false;
	}
	if (!Darshan)
	{
		Darshan = NewObject<ULGDarshan>(this, TEXT("Darshan"));
		Darshan->Init(this);
	}
	return Darshan->TryStart(W);
}

void ALGGameMode::SurgeAt(const FVector& From, float Yaw)
{
	if (IsDirected()) { Director->OnSurge(From, Yaw); return; }
	// (lg.R37Puzzles): the Bellward Seal takes the gate's FIRE and opens the gate itself (LGPuzzle.cpp)
	if (Stage == ELGStage::Gate && ALGBellwardSeal::Route(GetWorld(), From, Yaw)) return;
	if (Stage != ELGStage::Gate) return;
	// the wall's nearest point, not the gate's middle (the wall is 9.4 m across: beside it, the middle was out of the cone)
	FVector GateUE = LG::FromJs(Gate.X, 0.0, Gate.Y);
	if (GateSeal) GateSeal->BurnPoint(From, GateUE);
	const FVector ToGate = (GateUE - From) * FVector(1, 1, 0);
	const float Off = ToGate.SizeSquared() < 25.f ? 0.f : FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, ToGate.Rotation().Yaw));
	if (LGCore::BurnAim::InReach(static_cast<float>(ToGate.Size()) / 100.f, Off))
	{
		bGateOpen = true;
		BurnGateSeal();
		BeginStage(ELGStage::Ascent);
	}
}

void ALGGameMode::OnFoeKilled(ALGEnemy* Foe)
{
	if (ULGMusicSubsystem* M = Music()) M->OnFoeKilled(this);
	if (IsDirected()) { Director->OnFoeKilled(Foe); return; }
	int32 Alive = 0;
	for (ALGEnemy* E : Foes)
		if (IsValid(E) && !E->IsDead()) ++Alive;
	if (Alive > 0) return;
	if (Stage == ELGStage::Boss) LGHelp::Won(HelpPlace()); // (his defeats at Veyr are forgotten)
	// round 33 (the father's death scene began mid-raid, "Practice 2 of 3" still up, raiders on the screen):
	// the raid is over only when no raider is alive anywhere (the practice's raiders are not all in the wave's list)
	if (Stage == ELGStage::Attack && !AnyFoeAlive(4000.f)) BeginStage(ELGStage::Father);
	else if (Stage == ELGStage::Trial) BeginStage(ELGStage::Gate);
	else if (Stage == ELGStage::Boss) BeginStage(ELGStage::Altar);
	if (ALGCharacter* A = GetArin())
		if (ULGCameraRig* Rig = A->GetCameraRig()) Rig->SetLockTarget(nullptr);
	(void)Foe;
}

// the hunter's trial never stands still. Its end hangs on one foe's death being told (OnFoeKilled); if he is dead or gone
// from the world without it, the gate would sleep for good. Nobody alive for LGCore::Flow::TrialEmptyFor: on to the gate
void ALGGameMode::TickTrial(float Dt)
{
	const ALGCharacter* A = GetArin();
	bool bHolds = Stage != ELGStage::Trial || IsDirected() || Foes.Num() == 0 || DefeatTimer >= 0.f || !A || A->IsCinematic() || A->GetFinisherFoe() != nullptr;
	for (const TObjectPtr<ALGEnemy>& E : Foes) bHolds |= IsValid(E) && !E->IsDead();
	TrialEmpty = bHolds ? 0.f : TrialEmpty + Dt;
	if (TrialEmpty < LGCore::Flow::TrialEmptyFor) return;
	TrialEmpty = 0.f;
	UE_LOG(LogLastGod, Warning, TEXT("Chapter I: nobody is left in the hunter's trial and nobody was told: on to the gate"));
	OnFoeKilled(nullptr);
}

int32 ALGGameMode::HelpBeatIndex() const { return IsDirected() && Director ? Director->BeatIndex() : static_cast<int32>(Stage); }

// rule 11: the help ends when the beat that beat him is behind him (LGCore::FoeBrain::HelpBook::Reached), not when a
// defeat has put him back to the checkpoint before it
void ALGGameMode::TickHelp()
{
	if (HelpDied.N > 0 && HelpDied.Reached(Chapter, HelpBeatIndex())) ApplyHelp();
}

void ALGGameMode::ApplyHelp()
{
	ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>();
	if (!Tokens) return;
	// (never for the drum yard: its beast and its guards keep their own numbers)
	const bool bDrumYard = TActorIterator<ALGDrumback>(GetWorld()) ? true : false;
	// (nor for a bot, unless -devFoeHelp: the gates measure the true fight)
	const bool bBot = (IsAutomated() || ULGTutorialSubsystem::IsAutomatedRun()) && !FParse::Param(LGLaunch::Line(), TEXT("devFoeHelp"));
	const int32 Deaths = HelpDied.Deaths();
	const LGCore::FoeBrain::HelpStep H = !bDrumYard && !bBot && ALGEnemy::FoeRules() & LGCore::FoeBrain::Help ? LGCore::FoeBrain::HelpFor(ULGSaveSubsystem::Difficulty(this), Deaths) : LGCore::FoeBrain::HelpStep();
	Tokens->SetHelp(H);
	UE_LOG(LogLastGod, Log, TEXT("FoeHelp: chapter %d beat %d deaths %d: tells x%.2f rests x%.2f habits %d fewer %d orbs %d health x%.2f"), Chapter, HelpBeatIndex(), Deaths, H.Tells, H.Rests, H.bNoHabits ? 0 : 1, H.FewerInGroup, H.ExtraOrbs, H.FoeHealth);
}

void ALGGameMode::NoteVeyrPhase(int32 InPhase)
{
	VeyrPhase = InPhase;
	VeyrPhaseReached = FMath::Max(VeyrPhaseReached, InPhase);
	if (InPhase > 1) LGEventsRuntime::MomentReached(Chapter, FString::Printf(TEXT("boss_p%d"), InPhase));
}

FString ALGGameMode::HelpPlace() const
{
	if (IsDirected()) return Director->HelpPlace();
	return LGHelp::Place(Chapter, StaticEnum<ELGStage>()->GetNameStringByValue(static_cast<int64>(Stage)));
}

LGCore::Help::EKind ALGGameMode::HelpKind() const
{
	if (IsDirected()) return Director->HelpKind();
	// (part 1: Veyr alone)
	return Stage == ELGStage::Boss ? LGCore::Help::EKind::Boss : LGCore::Help::EKind::None;
}

void ALGGameMode::OnArinDefeated()
{
	if (DefeatTimer >= 0.f) return;
	if (ChapterBot) ChapterBot->NoteDeath();
	if (ULGTutorialSubsystem* T = GetWorld()->GetSubsystem<ULGTutorialSubsystem>()) T->Abort();
	// (where and how: a fall below the chapter's kill height or the last blow)
	if (const ALGCharacter* A = GetArin()) UE_LOG(LogLastGod, Log, TEXT("Arin defeated at (%.0f, %.0f, %.0f), health %.0f"), A->GetActorLocation().X, A->GetActorLocation().Y, A->GetActorLocation().Z, A->GetHealth()->GetHealth());
	DefeatTimer = 0.f;
	bFadedOut = bRespawned = false;
	// where players die (the stage in Chapter One, the beat in a directed part)
	// 1.0.50 (LGCore/LGFoeBrain.h rule 11): after three deaths on one beat its foes give a little more time; never shown,
	// written to the log. This beat won, and it is gone (TickHelp)
	HelpDied.Died(Chapter, HelpBeatIndex());
	ApplyHelp();
	LGEventsRuntime::PlayerDied(Chapter, IsDirected() && Director ? Director->GetBeatId() : StaticEnum<ELGStage>()->GetNameStringByValue(static_cast<int64>(Stage)));
	// a player gets the death moment and the "YOU FELL" page; the bots keep the automatic respawn (their runs
	// cannot tap a page), unless the death E2E (-devDeathE2E=, never in Shipping) asks for it
	bool bQAScreen = false;
#if !UE_BUILD_SHIPPING
	{
		FString Dir;
		bQAScreen = FParse::Value(LGLaunch::Line(), TEXT("devDeathE2E="), Dir);
	}
#endif
	bDeathScreen = LGCore::Death::UseScreen(IsAutomated() || ULGTutorialSubsystem::IsAutomatedRun(), bQAScreen);
	bDeathScreenShown = false;
	// (the death sting: the music's Death cue, with the blow, LGCore::Death::StingAt)
	if (ULGMusicSubsystem* M = Music()) M->Defeat();
	UGameplayStatics::SetGlobalTimeDilation(this, bDeathScreen ? LGCore::Death::Dilation(0.f) : 0.4f);
	if (const ALGCharacter* A = GetArin()) LGAudio::Play(this, A->GetActorLocation(), { TEXT("death") }, 0.9f, 0.f);
	if (!bDeathScreen)
		if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>()) P->Toast(TEXT("The ember gutters..."), ULGProgressSubsystem::Ember, 2.4f);
}

void ALGGameMode::TickDefeat(float RealDt)
{
	DefeatTimer += RealDt;
	if (bDeathScreen) { TickDeathMoment(); return; }
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (DefeatTimer > 0.8f) UGameplayStatics::SetGlobalTimeDilation(this, 1.f);
	if (DefeatTimer > 1.3f && !bFadedOut)
	{
		bFadedOut = true;
		// (from where the fade stands: a fall death has already faded to black, and a fade from clear would flash)
		if (PC && PC->PlayerCameraManager && PC->PlayerCameraManager->FadeAmount < 0.99f)
			PC->PlayerCameraManager->StartCameraFade(FMath::Max(0.f, PC->PlayerCameraManager->FadeAmount), 1.f, 1.1f, FLinearColor::Black, false, true);
	}
	if (DefeatTimer > 2.6f && !bRespawned)
	{
		bRespawned = true;
		RespawnArin();
		if (PC && PC->PlayerCameraManager) PC->PlayerCameraManager->StartCameraFade(1.f, 0.f, 1.2f, FLinearColor::Black, false, false);
	}
	if (DefeatTimer > 3.9f) DefeatTimer = -1.f;
}

void ALGGameMode::TickDeathMoment()
{
	namespace D = LGCore::Death;
	const float T = DefeatTimer;
	if (bDeathScreenShown) return;
	// (the world slows under the killing blow while Arin's death clip plays, ALGCharacter::Defeated; the lens and the
	// colour run on real time)
	UGameplayStatics::SetGlobalTimeDilation(this, D::Dilation(T));
	if (ALGCharacter* A = GetArin())
		if (ULGCameraRig* Rig = A->GetCameraRig()) Rig->SetDeath(D::PullBack(T), D::Desaturation(T), D::Vignette(T));
	if (!D::ScreenDue(T)) return;
	bDeathScreenShown = true;
	UGameplayStatics::SetGlobalTimeDilation(this, 1.f);
	// the page over the stilled world (the menu pauses it; the drained look holds under the page)
	const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
	if (ULGMenuWidget* Menu = Hud ? Hud->GetMenus() : nullptr) Menu->Open(ELGMenuPage::Fallen);
	else FallenRetry(); // (no menu to ask with: the 1.0.34 respawn)
}

void ALGGameMode::EndDeathMoment()
{
	UGameplayStatics::SetGlobalTimeDilation(this, 1.f);
	if (ALGCharacter* A = GetArin())
		if (ULGCameraRig* Rig = A->GetCameraRig()) Rig->SetDeath(0.f, 0.f, 0.f);
	DefeatTimer = -1.f;
	bDeathScreen = bDeathScreenShown = false;
}

void ALGGameMode::FallenRetry()
{
	EndDeathMoment();
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	RespawnArin();
	// (out of black, short: the page was the wait; the black hides the lens snapping back behind him)
	if (PC && PC->PlayerCameraManager) PC->PlayerCameraManager->StartCameraFade(1.f, 0.f, LGCore::Death::RetryFadeIn, FLinearColor::Black, false, false);
}

void ALGGameMode::FallenAt(const FString& Id)
{
	FString Current;
	TArray<TPair<FString, FString>> List;
	FallenCheckpoints(List, Current);
	if (Id.IsEmpty() || Id == Current) { FallenRetry(); return; }
	EndDeathMoment();
	UE_LOG(LogLastGod, Log, TEXT("Fallen: back to checkpoint '%s' of part %d (from '%s')"), *Id, Chapter, *Current);
	if (ULGSaveSubsystem* Saves = GetGameInstance()->GetSubsystem<ULGSaveSubsystem>()) Saves->OpenChapter(this, Chapter, Id);
}

void ALGGameMode::FallenTitle()
{
	EndDeathMoment();
	UGameplayStatics::OpenLevel(this, FName(TEXT("/Game/Maps/L_Chapter1_Village")), true, TEXT("devMenu=1"));
}

void ALGGameMode::FallenCheckpoints(TArray<TPair<FString, FString>>& Out, FString& Current) const
{
	namespace D = LGCore::Death;
	Out.Reset();
	std::vector<D::Checkpoint> Ordered;
	std::string Cur;
	if (IsDirected())
	{
		for (const TPair<FString, FString>& P : Director->CheckpointList()) Ordered.push_back({ TCHAR_TO_UTF8(*P.Key), TCHAR_TO_UTF8(*P.Value) });
		Cur = TCHAR_TO_UTF8(*Director->CheckpointId());
	}
	else
	{
		// (Chapter I saves at its arrival, the trial, the gate, the boss and the shrine after Veyr: SaveChapterOne)
		Ordered = D::ChapterOne();
		Cur = LGCore::Flow::CheckpointOfStage(ToFlow(Checkpoint));
	}
	std::vector<std::string> Seen;
	if (const ULGSaveSubsystem* Saves = GetGameInstance()->GetSubsystem<ULGSaveSubsystem>())
		for (const FString& S : Saves->GetCheckpointsSeen()) Seen.push_back(TCHAR_TO_UTF8(*S));
	for (const D::Checkpoint& C : D::Reached(Ordered, Seen, Chapter, Cur)) Out.Emplace(UTF8_TO_TCHAR(C.Id.c_str()), UTF8_TO_TCHAR(C.Label.c_str()));
	Current = UTF8_TO_TCHAR(Cur.c_str());
}

// (on the iPhone 16): a staged boss's retry plays from the stage reached (LGCore::BossStage::RetryHealth).
// Before the checkpoint's beat comes again: the stage beats passed since the checkpoint and the boss of the fight (the named
// foe with the most health); after it, the same-named foe that stands up again starts at that stage's share (ApplyBossStage)
void ALGGameMode::KeepBossStage()
{
	RetryBossName.Reset();
	RetryBossLeft = 0.f;
	if (!Director) return;
	const TArray<TSharedPtr<FJsonObject>>& Beats = Director->GetBeats();
	const FString From = Director->CheckpointId(), Now = Director->GetBeatId();
	int32 Start = INDEX_NONE;
	for (int32 I = 0; I < Beats.Num() && Start == INDEX_NONE; ++I) if (Beats[I].IsValid() && Beats[I]->GetStringField(TEXT("id")) == From) Start = I;
	if (Start == INDEX_NONE) return;
	TArray<float> Shares;
	int32 Completed = -1;
	for (int32 I = Start; I < Beats.Num(); ++I)
	{
		if (Beats[I]->GetStringField(TEXT("id")) == Now) { Completed = I - Start; break; }
		const TSharedPtr<FJsonObject>* Until = nullptr;
		double Share = 0.0;
		if (!Beats[I]->TryGetObjectField(TEXT("until"), Until) || !(*Until)->TryGetNumberField(TEXT("foeHealth"), Share)) break;
		Shares.Add(static_cast<float>(Share));
	}
	if (Completed <= 0 || Completed > Shares.Num()) return;
	const ALGEnemy* Boss = nullptr;
	for (const TWeakObjectPtr<ALGEnemy>& E : Director->Alive())
		if (E.IsValid() && !E->IsDead() && !E->NameOverride.IsEmpty() && E->GetHealth() && (!Boss || E->GetHealth()->GetMaxHealth() > Boss->GetHealth()->GetMaxHealth())) Boss = E.Get();
	const float Share = LGCore::BossStage::RetryHealth(Shares.GetData(), Shares.Num(), Completed);
	if (!Boss || Share >= 1.f) return;
	RetryBossName = Boss->NameOverride.ToString();
	RetryBossShare = Share;
	RetryBossLeft = 20.f;
	UE_LOG(LogLastGod, Log, TEXT("Retry: Arin fell in '%s', stage %d after '%s': %s comes back at %.0f%% of his health"), *Now, Completed + 1, *From, *RetryBossName, Share * 100.f);
}

void ALGGameMode::ApplyBossStage(float Dt)
{
	if (RetryBossLeft <= 0.f || !Director) return;
	RetryBossLeft -= Dt;
	for (const TWeakObjectPtr<ALGEnemy>& E : Director->Alive())
		if (E.IsValid() && !E->IsDead() && E->GetHealth() && E->NameOverride.ToString() == RetryBossName && E->GetHealthFraction() > RetryBossShare + 0.001f)
		{
			E->GetHealth()->StandBackUp(RetryBossShare);
			UE_LOG(LogLastGod, Log, TEXT("Retry: %s stands up at %.0f%% of his health, the stage reached"), *RetryBossName, RetryBossShare * 100.f);
			RetryBossLeft = 0.f;
			return;
		}
}

void ALGGameMode::RespawnArin()
{
	ALGCharacter* A = GetArin();
	if (!A) return;
	if (ULGMusicSubsystem* M = Music()) M->Respawned(IsDirected());
	// a fall death brings him back on the ground he left, backed off the edge (ALGCharacter::TakeFallGap), the
	// chapter's checkpoint state as ever; the checkpoint's own spot when it already stands by the gap
	FVector Gap = FVector::ZeroVector;
	float GapYaw = 0.f;
	const bool bGap = A->TakeFallGap(Gap, GapYaw);
	if (IsDirected())
	{
		// the chapter's last checkpoint, its waves again (the fall's spot only where the restart leaves him in the same
		// place he fell in. A restart that hides or shows the map's scenery (a fall in the village back to the
		// Drumback's yard checkpoint, or the reverse) moved him back to a village edge that was hidden and without
		// collision, 240 m from the fight it restarted)
		const bool bSceneryWas = Director->IsSceneryHidden();
		KeepBossStage();
		Director->Respawn();
		FVector At = A->GetActorLocation();
		float Yaw = static_cast<float>(A->GetActorRotation().Yaw);
		if (bSceneryWas != Director->IsSceneryHidden())
		{
			UE_LOG(LogLastGod, Log, TEXT("Respawn: at the checkpoint (it is in another place than the fall: the map's scenery %s)"), Director->IsSceneryHidden() ? TEXT("hidden") : TEXT("shown"));
		}
		else if (LGCore::Fall::UseGapSpot(bGap, static_cast<float>(FVector::Dist2D(At, Gap)) / 100.f))
		{
			UE_LOG(LogLastGod, Log, TEXT("Respawn: by the gap at %s (the checkpoint is %.0f m back)"), *Gap.ToCompactString(), FVector::Dist2D(At, Gap) / 100.f);
			At = Gap;
			Yaw = GapYaw;
		}
		A->Respawn(At, Yaw);
		LGAudio::Play(this, A->GetActorLocation(), { TEXT("respawn") }, 0.8f, 0.f);
		return;
	}
	// the fight he fell in starts again; outside a fight, the last checkpoint stage
	const bool bFight = Stage == ELGStage::Attack || Stage == ELGStage::Trial || Stage == ELGStage::Boss;
	const ELGStage Restart = bFight ? Stage : (Checkpoint == ELGStage::Arrival ? ELGStage::Attack : Checkpoint);
	bRestartingFight = bFight || Restart == ELGStage::Attack;
	BeginStage(Restart);
	bRestartingFight = false;
	// at the last cairn lit for this fight, else where the fight puts him
	const ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>();
	FVector At;
	float Yaw;
	if (P && P->bHasCheckpoint && P->CheckpointStage == Restart)
	{
		At = P->CheckpointAt;
		Yaw = P->CheckpointYaw;
	}
	else
	{
		// (the gate and the shrine after Veyr where their checkpoints open)
		const double Z = LGCore::Flow::PlacesOnLoad(ToFlow(Restart)) ? LGCore::Flow::LoadZ(ToFlow(Restart)) : Restart == ELGStage::Boss ? -15.0 : Restart == ELGStage::Trial ? 13.0 : 19.0;
		At = LG::FromJs(0.0, 0.0, Z);
		Yaw = LG::YawFromJs(PI);
	}
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByObjectType(Hit, At + FVector(0, 0, 3000.f), At - FVector(0, 0, 3000.f), FCollisionObjectQueryParams(ECC_WorldStatic))) At.Z = Hit.ImpactPoint.Z;
	At.Z += 100.f;
	if (LGCore::Fall::UseGapSpot(bGap, static_cast<float>(FVector::Dist2D(At, Gap)) / 100.f))
	{
		UE_LOG(LogLastGod, Log, TEXT("Respawn: by the gap at %s (the checkpoint is %.0f m back)"), *Gap.ToCompactString(), FVector::Dist2D(At, Gap) / 100.f);
		At = Gap;
		Yaw = GapYaw;
	}
	A->Respawn(At, Yaw);
	LGAudio::Play(this, At, { TEXT("respawn") }, 0.8f, 0.f);
	if (ULGProgressSubsystem* Prog = GetWorld()->GetSubsystem<ULGProgressSubsystem>()) Prog->Toast(TEXT("The ember rekindles"), ULGProgressSubsystem::Amber, 2.6f);
}

static TAutoConsoleVariable<int32> CVarWarmKeep(TEXT("lg.WarmKeep"), 1, TEXT("1.0.43: the warmed foe bodies' and effects' assets are held for the map's life, so the garbage collector cannot unload them before the first foe comes (0: 1.0.42, they could be unloaded a minute after the gate)"));

void ALGGameMode::KeepWarmAsset(UObject* O)
{
	// (assets only: a body's dynamic material instances go with it, their parents are kept)
	for (int32 Depth = 0; O && Depth < 8; ++Depth)
	{
		if (O->IsAsset() || O->IsA<UClass>()) WarmKeep.AddUnique(O);
		const UMaterialInstance* MI = Cast<UMaterialInstance>(O);
		O = MI ? MI->Parent.Get() : nullptr;
	}
}

void ALGGameMode::KeepWarmAssets(const AActor* A)
{
	if (!IsValid(A) || CVarWarmKeep.GetValueOnGameThread() == 0) return;
	TInlineComponentArray<UPrimitiveComponent*> Prims(A);
	for (UPrimitiveComponent* C : Prims)
	{
		if (const USkeletalMeshComponent* Sk = Cast<USkeletalMeshComponent>(C))
		{
			KeepWarmAsset(Sk->GetSkeletalMeshAsset());
			if (Sk->GetAnimInstance()) KeepWarmAsset(Sk->GetAnimInstance()->GetClass());
			else KeepWarmAsset(Sk->AnimClass.Get());
		}
		else if (const UStaticMeshComponent* St = Cast<UStaticMeshComponent>(C)) KeepWarmAsset(St->GetStaticMesh());
		else if (const UNiagaraComponent* N = Cast<UNiagaraComponent>(C)) KeepWarmAsset(N->GetAsset());
		if (const UMeshComponent* M = Cast<UMeshComponent>(C))
			for (UMaterialInterface* Mat : M->GetMaterials()) KeepWarmAsset(Mat);
	}
}

void ALGGameMode::WarmFoeBodies()
{
	// (play dresses none: the bodies warmed under the loading gate are removed 3 s into play, the game's clock stood still
	// under the gate; 1.0.43: what they loaded is kept, KeepWarmAssets)
	WarmFoes.RemoveAll([this](const TObjectPtr<AActor>& A)
	{
		if (IsValid(A) && A->GetGameTimeSinceCreation() < 3.f) return false;
		if (IsValid(A)) { KeepWarmAssets(A); A->Destroy(); }
		return true;
	});
}

// Behind the loading gate's black screen they are spawned once, 50 m under him, and go: their pipelines join the gate's
// wait with the foes' bodies
void ALGGameMode::WarmArinEffectsUnderGate()
{
	UWorld* World = GetWorld();
	APawn* P = World ? UGameplayStatics::GetPlayerPawn(World, 0) : nullptr;
	if (!P) return;
	const FVector Under = P->GetActorLocation() - FVector(0.f, 0.f, 5000.f);
	const uint32 Before = PipelineStateCache::NumActivePrecacheRequests();
	if (ALGBurnFlame* F = ALGBurnFlame::Spawn(World, Under, 1.f, 0.3f)) F->SetLifeSpan(0.5f);
	if (ALGSurgeBlast* S = ALGSurgeBlast::Spawn(World, Under, FVector::ForwardVector, 100.f, 1.f)) S->SetLifeSpan(0.5f);
	for (const TCHAR* Path : { TEXT("/Game/VFX/NS_EmberTrail.NS_EmberTrail"), TEXT("/Game/VFX/NS_BrandSparks.NS_BrandSparks"), TEXT("/Game/VFX/NS_EmberImpact.NS_EmberImpact") })
		if (UNiagaraSystem* Sys = LoadObject<UNiagaraSystem>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			if (CVarWarmKeep.GetValueOnGameThread() != 0) KeepWarmAsset(Sys); // (held, see WarmKeep)
			if (UNiagaraComponent* C = UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, Sys, Under, FRotator::ZeroRotator, FVector(1.f), true, true)) C->SetVisibility(true);
		}
	// the hit spurts and the mark (LGCore/LGBlood), the mark on the ground under him behind the black screen
	if (ULGFXSubsystem* FX = World->GetSubsystem<ULGFXSubsystem>()) FX->WarmHitEffects(Under, P->GetActorLocation() - FVector(0.f, 0.f, 90.f));
	UE_LOG(LogLastGod, Log, TEXT("Loading gate: Arin's effects warmed (%u pipelines asked for)"), PipelineStateCache::NumActivePrecacheRequests() - Before);
}

static TAutoConsoleVariable<int32> CVarWarmFury(TEXT("lg.WarmFury"), 0, TEXT("1: the loading gate also asks for the pipelines of what FURY and a slam throw (Android_LowEnd_MaliG5x); 0: as before, they come at the first use"));
static TAutoConsoleVariable<float> CVarGateDrawSeconds(TEXT("lg.GateDrawSeconds"), 0.f, TEXT("with lg.WarmFury: seconds those effects run in front of the lens behind the black card before the gate lifts, for OpenGL links a compute program only when it first runs (Android_LowEnd_MaliG5x: 0.4, inside the half second the gate waits anyway); 0: not at all"));

void ALGGameMode::FuryEffects(TArray<UNiagaraSystem*>& OutSystems, TArray<UMaterialInterface*>& OutDecals)
{
	namespace FC = LGCore::FXCap;
	if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>())
		for (const char* Ev : FC::WarmedFuryEvents) FX->SystemsOf(FName(UTF8_TO_TCHAR(Ev)), OutSystems);
	if (UNiagaraSystem* S = LoadObject<UNiagaraSystem>(nullptr, UTF8_TO_TCHAR(FC::ShockwavePath), nullptr, LOAD_NoWarn | LOAD_Quiet)) OutSystems.AddUnique(S);
	for (const char* P : { FC::ScorchPath, FC::RingPath })
		if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, UTF8_TO_TCHAR(P), nullptr, LOAD_NoWarn | LOAD_Quiet)) OutDecals.AddUnique(M);
	if (CVarWarmKeep.GetValueOnGameThread() == 0) return;
	for (UNiagaraSystem* S : OutSystems) KeepWarmAsset(S);
	for (UMaterialInterface* M : OutDecals) KeepWarmAsset(M);
}

void ALGGameMode::WarmFuryUnderGate(const FVector& Under, const FVector& Ground)
{
	// (not at the title screen: no card would hide the freeze there, it would be the menu's; New Game's own gate does it)
	if (CVarWarmFury.GetValueOnGameThread() == 0) return;
	if (IsMenuBackdrop()) return;
	if (bFuryAsked) return; // (once a map)
	bFuryAsked = true;
	TArray<UNiagaraSystem*> Systems;
	TArray<UMaterialInterface*> Decals;
	FuryEffects(Systems, Decals);
	// (as Arin's other effects: once, 50 m under him; no distance check, which would drop them there)
	for (UNiagaraSystem* S : Systems) UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), S, Under, FRotator::ZeroRotator, FVector(1.f), true, true, ENCPoolMethod::None, false);
	for (UMaterialInterface* M : Decals) UGameplayStatics::SpawnDecalAtLocation(this, M, FVector(40.f, 20.f, 20.f), Ground, FRotator(-90.f, 0.f, 0.f), 0.3f);
	UE_LOG(LogLastGod, Log, TEXT("Loading gate: FURY's effects warmed (%d systems, %d decals)"), Systems.Num(), Decals.Num());
}

bool ALGGameMode::AskForFuryUnderGate()
{
	const APawn* Him = bFuryAsked ? nullptr : UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Him) return false;
	WarmFuryUnderGate(Him->GetActorLocation() - FVector(0.f, 0.f, 5000.f), Him->GetActorLocation() - FVector(0.f, 0.f, 90.f));
	return bFuryAsked;
}

bool ALGGameMode::GateDrawsFury() const
{
	return LGCore::FXCap::GateDraws(CVarWarmFury.GetValueOnGameThread() != 0, CVarGateDrawSeconds.GetValueOnGameThread(), IsMenuBackdrop());
}

void ALGGameMode::DrawFuryUnderGate()
{
	UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC) return;
	EndFuryUnderGate();
	FVector Lens;
	FRotator Look;
	PC->GetPlayerViewPoint(Lens, Look);
	const FVector At = Lens + Look.Vector() * 500.f;
	TArray<UNiagaraSystem*> Systems;
	TArray<UMaterialInterface*> Decals;
	FuryEffects(Systems, Decals);
	for (UNiagaraSystem* S : Systems)
	{
		UNiagaraComponent* C = UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, S, At, FRotator::ZeroRotator, FVector(1.f), true, false, ENCPoolMethod::None, false);
		if (!C) continue;
		// (the world stays paused, so that a chapter's opening scene does not run on behind the card: each effect keeps its own
		// clock, which a component does only by itself, outside the world's batch)
		C->SetAllowScalability(false);
		C->SetForceSolo(true);
		C->SetTickableWhenPaused(true);
		C->Activate(true);
		GateDrawn.Add(C);
	}
	FHitResult Hit;
	const FVector Floor = World->LineTraceSingleByChannel(Hit, At, At - FVector(0.f, 0.f, 1000.f), ECC_Visibility) ? FVector(Hit.ImpactPoint) : At;
	for (UMaterialInterface* M : Decals)
		if (UDecalComponent* D = UGameplayStatics::SpawnDecalAtLocation(this, M, FVector(90.f, 150.f, 150.f), Floor, FRotator(-90.f, 0.f, 0.f))) GateDrawn.Add(D);
	if (ALGFuryAura* A = ALGFuryAura::Spawn(PC->GetPawn(), 10.f))
	{
		A->SetTickableWhenPaused(true);
		GateDrawn.Add(A);
	}
	UE_LOG(LogLastGod, Log, TEXT("Loading gate: FURY's effects run behind the card (%d systems, %d decals)"), Systems.Num(), Decals.Num());
}

void ALGGameMode::EndFuryUnderGate()
{
	// (nothing of them is left when the card goes; the log says which the renderer has really had in the picture)
	int32 Effects = 0;
	FString Unseen;
	for (const TWeakObjectPtr<UObject>& O : GateDrawn)
		if (const UNiagaraComponent* N = Cast<UNiagaraComponent>(O.Get()))
		{
			++Effects;
			if (N->GetLastRenderTimeOnScreen() < 0.f) Unseen += TEXT(" ") + GetNameSafe(N->GetAsset());
		}
	if (Effects > 0) UE_LOG(LogLastGod, Log, TEXT("Loading gate: of FURY's %d effects behind the card the renderer drew %s%s"), Effects, Unseen.IsEmpty() ? TEXT("all") : TEXT("all but"), *Unseen);
	for (const TWeakObjectPtr<UObject>& O : GateDrawn)
		if (UActorComponent* C = Cast<UActorComponent>(O.Get())) C->DestroyComponent();
		else if (AActor* A = Cast<AActor>(O.Get())) A->Destroy();
	GateDrawn.Reset();
}

int32 ALGGameMode::WarmFoeBodiesUnderGate(int32 Step)
{
	// (Step < 0: everything at once, behind the loading gate. Step 0: Arin's effects alone; Step n: the n-th look alone:
	// the walk's re-warm, a body a tick apart. Returns the number of looks)
	if (Step <= 0) WarmArinEffectsUnderGate();
	if (const APawn* Him = UGameplayStatics::GetPlayerPawn(this, 0); Him && Step < 0) WarmFuryUnderGate(Him->GetActorLocation() - FVector(0.f, 0.f, 5000.f), Him->GetActorLocation() - FVector(0.f, 0.f, 90.f));
	// only the looks this part can dress, its bosses left to their intro scenes (LGCore::FoeLooksOfPart; Veyr's alone
	// held the title's gate at its 25 s cap), all at once, behind the loading gate's black screen once the map's own
	// pipelines are compiled (ALGHUD::TickLoadingGate), which then waits for theirs up to 6.5 s of loading in all; the
	// rest compile in the background (the first map of a launch is the title screen: in its menus). The map's own are
	// never left to the background: that ran a fight's frames at 44 ms for its first 16 s. A foe's body draws at once
	// regardless
	LastFoeWarmAt = FPlatformTime::Seconds();
	FString Text;
	const FString Part = UTF8_TO_TCHAR(LGCore::PartOf(TCHAR_TO_UTF8(*GetWorld()->GetMapName()), Chapter).c_str());
	FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / TEXT("Data/Chapters") / (Part + TEXT(".json"))));
	const uint32 Before = PipelineStateCache::NumActivePrecacheRequests();
	const double T0 = FPlatformTime::Seconds();
	const APawn* P = GetWorld()->GetFirstPlayerController() ? GetWorld()->GetFirstPlayerController()->GetPawn() : nullptr;
	const FVector Under = (P ? P->GetActorLocation() : FVector::ZeroVector) - FVector(0.f, 0.f, 4000.f);
	int32 Made = 0, Looks = 0;
	for (const std::string& K : LGCore::FoeLooksOfPart(Chapter, TCHAR_TO_UTF8(*Text), false))
	{
		const int32 Slot = ++Looks;
		if (Step >= 0 && Slot != Step) continue;
		const FString Key = UTF8_TO_TCHAR(K.c_str());
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		// (a bare actor, not an ASkeletalMeshActor: the chapter's scene code looks the father's body up among those)
		const FVector At = Under + FVector(150.f * Slot, 0.f, 0.f);
		AActor* A = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform(At), SP);
		if (!A) continue;
		USkeletalMeshComponent* Body = NewObject<USkeletalMeshComponent>(A, TEXT("Body"));
		A->SetRootComponent(Body);
		// a dressed foe stood at the world's origin behind Saska in the drums scene's first close-up): a bare actor has
		// no root to take the spawn's transform, so the body made its root sat at (0, 0, 0) until it was removed 3 s of
		// game time later (the clock stands still under the gate); it goes where the warm-up wants it
		Body->SetWorldLocation(At);
		Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		// (as a foe's body is set up: ALGEnemy's constructor; set before the precache requests are made)
		Body->SetReceivesDecals(false);
		Body->bAffectDistanceFieldLighting = false;
		Body->LightingChannels.bChannel1 = true;
		Body->RegisterComponent();
		LG::ApplyCharacter(Body, TEXT("RaiderA")); // (a foe's base body before its look, as ALGEnemy::BeginPlay)
		ULGBossLook* L = NewObject<ULGBossLook>(A, TEXT("BossLook"));
		L->RegisterComponent();
		if (!L->Dress(Body, Key)) { A->Destroy(); continue; }
		WarmFoes.Add(A);
		++Made;
	}
	// v2: a part with Rimeshells warms the ice shell on a foe's body (MI_BossIce over a raider's), and a part after
	// Veyr warms the Warden's hammer (Veyr's body in its iron) and the hammer's impact effects, so the first shell, the
	// first swap and the first slam meet no new pipeline in play
	auto WarmBody = [&](const TCHAR* Character, const TCHAR* MeshPath, const TCHAR* MatPath)
	{
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FVector At = Under + FVector(150.f * (++Looks), 0.f, 0.f);
		AActor* A = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform(At), SP);
		if (!A) return;
		USkeletalMeshComponent* Body = NewObject<USkeletalMeshComponent>(A, TEXT("Body"));
		A->SetRootComponent(Body);
		Body->SetWorldLocation(At); // (not the world's origin, as above)
		Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Body->SetReceivesDecals(false);
		Body->bAffectDistanceFieldLighting = false;
		Body->LightingChannels.bChannel1 = true;
		if (MeshPath) if (USkeletalMesh* M = LoadObject<USkeletalMesh>(nullptr, MeshPath, nullptr, LOAD_NoWarn | LOAD_Quiet)) Body->SetSkeletalMesh(M);
		Body->RegisterComponent();
		if (Character) LG::ApplyCharacter(Body, Character);
		if (UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, MatPath, nullptr, LOAD_NoWarn | LOAD_Quiet))
			for (int32 I = 0; I < Body->GetNumMaterials(); ++I) Body->SetMaterial(I, Mat);
		WarmFoes.Add(A);
		++Made;
	};
	const int32 FoeLooks = Looks;
	if (Step >= 0) return FoeLooks;
	if (Text.Contains(TEXT("\"shell\": true"))) WarmBody(TEXT("RaiderA"), nullptr, TEXT("/Game/Bosses/Materials/MI_BossIce.MI_BossIce"));
	if (const ALGCharacter* Hero = Cast<ALGCharacter>(P); Hero && Hero->HasHammer())
	{
		WarmBody(nullptr, TEXT("/Game/Characters/V06/Hollow/SKM_Hollow.SKM_Hollow"), TEXT("/Game/Bosses/Materials/MI_BossIron_Veyr.MI_BossIron_Veyr"));
		for (const TCHAR* Path : { TEXT("/Game/NiagaraExamples/FX_Weapons/Impacts/NS_Impact_Concrete.NS_Impact_Concrete"), TEXT("/Game/NiagaraExamples/FX_Sparks/NS_Spark_Burst.NS_Spark_Burst"), TEXT("/Game/NiagaraExamples/FX_Weapons/Impacts/NS_Impact_Metal.NS_Impact_Metal") })
			if (UNiagaraSystem* Sys = LoadObject<UNiagaraSystem>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet))
			{
				if (CVarWarmKeep.GetValueOnGameThread() != 0) KeepWarmAsset(Sys);
				UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), Sys, Under, FRotator::ZeroRotator, FVector(1.f), true, true);
			}
	}
	const uint32 Now = PipelineStateCache::NumActivePrecacheRequests();
	UE_LOG(LogLastGod, Log, TEXT("Foe bodies: %d of %d looks of %s warmed under the loading gate (%.0f ms, %u PSOs queued)"), Made, Looks, *Part, (FPlatformTime::Seconds() - T0) * 1000.0, Now > Before ? Now - Before : 0);
	return FoeLooks;
}

// (LGCore::Flow::SceneStep)
static TAutoConsoleVariable<int32> CVarSceneClock(TEXT("lg.SceneClock"), 1, TEXT("what a stage does in its scene (the father's scene: Arin's kneel, his roar, the ash, the father gone; Chapter I's ending) goes by the scene's own clock, which counts at most 0.1 s of a frame; 0: by whole frames, as before"), ECVF_Default);

void ALGGameMode::Tick(float DeltaSeconds)
{
	WarmFoeBodies();
	ApplyBossStage(DeltaSeconds);
	TickHelp();
	// a warming minutes old is done again on the walk in to the well, one body every 0.4 s (all three dressed in the
	// raid's first frame instead: 514 ms of game thread). On the usual minute's walk the gate's warming stands and
	// nothing is spawned
	if (const double Now = FPlatformTime::Seconds(); WarmStep >= 0)
	{
		if (Now >= WarmStepAt)
		{
			const int32 N = WarmFoeBodiesUnderGate(WarmStep);
			WarmStepAt = Now + 0.4;
			if (++WarmStep > N) WarmStep = -1;
		}
	}
	else if (Chapter == 1 && Stage == ELGStage::Arrival && Now - LastFoeWarmAt > 90.0)
	{
		if (const ALGCharacter* Hero = GetArin(); Hero && !Hero->IsCinematic() && JsDist(Hero->GetActorLocation(), Well) < 14.0) { WarmStep = 0; WarmStepAt = Now; }
	}
	// within 2 m of the father the scene begins
	// by itself (USE from 3 m stays). 1.0.45 (LGCore::Flow::FatherSceneDue): and 3 s of play after the win wherever he
	// stands (so nobody is lost on the walk back)
	if (Stage == ELGStage::Father)
		if (const ALGCharacter* Hero = GetArin())
		{
			const APlayerController* FPC = UGameplayStatics::GetPlayerController(this, 0);
			const ALGHUD* FHud = FPC ? Cast<ALGHUD>(FPC->GetHUD()) : nullptr;
			const bool bGate = FHud && FHud->IsLoadingGateUp();
			if (!bGate && !Hero->IsCinematic()) FatherCalm += DeltaSeconds;
			const bool bNear = JsDist(Hero->GetActorLocation(), Well) < 2.0;
			if (!FatherStillUp()) // (he comes back wounded and goes down by the well; his scene begins when he lies)
			if (!bGate && LGCore::Flow::FatherSceneDue(CVarRaidWonFlow.GetValueOnGameThread() != 0, bNear, FatherCalm, AnyFoeAlive(3000.f), Hero->IsCinematic(), LGReview::IsPending(), LGReview::SecondsSinceMoment(), LGReview::SecondsSinceAsk()))
			{
				UE_LOG(LogLastGod, Log, TEXT("Chapter I: the father's scene %s (%.1f m from the well, %.1f s after the win)"), bNear ? TEXT("by proximity") : TEXT("by itself"), JsDist(Hero->GetActorLocation(), Well), FatherCalm);
				BeginStage(ELGStage::Awakening);
			}
		}
	// QA: the ground under the cutscenes' points (-devProbe)
	static bool bProbed = false;
	if (!bProbed && GetWorld()->GetTimeSeconds() > 1.0) { bProbed = true; LGUE3::Probe(GetWorld()); }
	Super::Tick(DeltaSeconds);
	// (in the father's scene as the director counts it: every "at this second" of that stage is a second of the scene)
	const float SceneStep = LGCore::Flow::SceneStep(CVarSceneClock.GetValueOnGameThread() != 0, Stage == ELGStage::Awakening, DeltaSeconds);
	StageTime += SceneStep;
	TickColdOpen();
	TickFirstFight();
	TickRaidGrace();
	TickFirstMoments();
	TickFatherRaid(DeltaSeconds);
	TickTrial(DeltaSeconds);
	// QA: -devProfileGPU=<s> logs one GPU frame breakdown (ProfileGPU) that many seconds in, from the package
	if (ProfileGPUAt < 0.f && !FParse::Value(LGLaunch::Line(), TEXT("devProfileGPU="), ProfileGPUAt)) ProfileGPUAt = 0.f;
	if (ProfileGPUAt > 0.f && (ProfileGPUAt -= FApp::GetDeltaTime()) <= 0.f)
	{
		ProfileGPUAt = 0.f;
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0)) PC->ConsoleCommand(TEXT("ProfileGPU"));
	}
	if (DefeatTimer >= 0.f) TickDefeat(FApp::GetDeltaTime());
	// a good moment that waits (LGReview)
	LGReview::Tick(this);
	LGReminder::Tick(this); // the story reminder
	LGUpdate::Tick(this);
	LGShopRuntime::Tick(this); // the store's answers
	TickAmbience(FApp::GetDeltaTime());
	// wind and fire under the music
	if (const ULGMusicSubsystem* M = ULGMusicSubsystem::Get(this))
		for (const TPair<TWeakObjectPtr<UAudioComponent>, float>& L : AmbienceLoops)
			if (L.Key.IsValid()) L.Key->SetVolumeMultiplier(L.Value * M->AmbienceScale() * (Darshan ? Darshan->AmbienceScale() : 1.f) * (Mandir ? Mandir->BedScale() : 1.f));
	// (a toast raised in a scene waits for the scene to end: the Hearthbrand's sat over Arin's face)
	if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>())
		P->TickToasts(LGUE3::On() && GetArin() && GetArin()->IsCinematic() ? 0.f : FApp::GetDeltaTime());
	// QA: -devWalkProbe=<file>, can Arin's capsule pass through the props round him (LGWalkProbe.cpp)
	LGWalkProbe::Tick(GetWorld(), GetArin());
	if (MenuCamera)
	{
		// the title screen's slow drift; it keeps the view (a possess or the play camera could take it back)
		const float T = GetWorld()->GetRealTimeSeconds();
		MenuCamera->SetActorLocation(MenuCamBase + FVector(28.f * FMath::Sin(T * 0.07f), 45.f * FMath::Sin(T * 0.11f), 10.f * FMath::Sin(T * 0.09f)));
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0); PC && PC->GetViewTarget() != MenuCamera) PC->SetViewTarget(MenuCamera);
		// QA: -devMenuShot=<png> photographs the title screen 6 s in and quits
		FString Shot;
		if (FParse::Value(LGLaunch::Line(), TEXT("devMenuShot="), Shot))
		{
			MenuShotTime += FApp::GetDeltaTime();
			if (MenuShotTime >= 6.f && MenuShotTime - FApp::GetDeltaTime() < 6.f) FScreenshotRequest::RequestScreenshot(Shot, true, false);
			if (MenuShotTime > 8.f) FGenericPlatformMisc::RequestExit(false);
		}
	}
	if (Stage == ELGStage::Awakening)
	{
		TickFatherFall(DeltaSeconds);
		// (the roar as the ash rises, LGCore::Flow::AwakeningRoarAt; was 21.1 s)
		if (StageTime >= LGCore::Flow::AwakeningRoarAt && StageTime - SceneStep < LGCore::Flow::AwakeningRoarAt) if (ALGCharacter* A = GetArin()) A->FuryRoar(1.0f);
		TickFatherTaken(SceneStep);
		// Arin's crouch holds through the scene: it was replaced within the first frame by the body's own idle in
		// some runs (he stood, his face cut by the top of his own shot) and held in others, so the shots differed run to
		// run (r9's clean Father shots depended on it being replaced). QA: -devAnimLog logs when it stops and what plays;
		// -devNoHoldKneel lets it go as round 10 did
		if (LGUE3::R11On() && StageTime < LGCore::Flow::AwakeningKneelSeconds)
			if (ALGCharacter* A = GetArin())
			{
				static const bool bHold = !FParse::Param(LGLaunch::Line(), TEXT("devNoHoldKneel"));
				static const bool bLog = FParse::Param(LGLaunch::Line(), TEXT("devAnimLog"));
				const bool bKneel = LGAnim::IsPlaying(A, AwakeningKneel());
				const UAnimInstance* Body = A->GetMesh() ? A->GetMesh()->GetAnimInstance() : nullptr;
				const FString Active = Body && Body->GetCurrentActiveMontage() ? Body->GetCurrentActiveMontage()->GetName() : TEXT("none");
				if (bLog && (bKneel != bKneelWas || Active != KneelMontageWas)) UE_LOG(LogLastGod, Log, TEXT("AnimLog: awakening %.2f s: kneel %s (montage %s)"), StageTime, bKneel ? TEXT("playing") : TEXT("stopped"), *Active);
				bKneelWas = bKneel;
				KneelMontageWas = Active;
				// (started again where the kneel should be, not from standing; and from AwakeningKneelHoldAt held still
				// to the end of the father's lines, LGCore::Flow::AwakeningKneelSeconds)
				if (bHold && !bKneel && StageTime < LGCore::Flow::AwakeningKneelSeconds - 0.5f)
					LGAnim::Play(A, AwakeningKneel(), LGCore::Flow::AwakeningKneelDown, FMath::Min(StageTime, LGCore::Flow::AwakeningKneelHoldAt));
				// (LGCore::Flow::KneelHeld): the clip plays by the world's time; where long frames have put it ahead of this
				// stage's clock it is set back to it, so it is not over, and he on his feet, before the hold below has come
				if (CVarSceneClock.GetValueOnGameThread() != 0)
					if (const float Share = LGAnim::Progress(A, AwakeningKneel()), Pos = LGAnim::Position(A, AwakeningKneel()); Share > 0.001f && Pos > 0.f)
					{
						const float ClipS = Share * LGCore::Flow::AwakeningKneelDown;
						if (const float Held = LGCore::Flow::KneelHeld(ClipS, StageTime); Held < ClipS) LGAnim::Seek(A, AwakeningKneel(), Pos / Share * (Held / LGCore::Flow::AwakeningKneelDown));
					}
				if (StageTime >= LGCore::Flow::AwakeningKneelHoldAt && LGAnim::Freeze(A, AwakeningKneel()))
					UE_LOG(LogLastGod, Log, TEXT("Awakening: Arin's kneel held at %.1f s, to %.1f s"), StageTime, LGCore::Flow::AwakeningKneelSeconds);
			}
		CinematicLeft -= FMath::Min(DeltaSeconds, 0.1f); // (as the director counts his scene: a long picture put this clock ahead of it, and the Trial began under the last shot)
		// (lg.ViewAfter: his scene ends on a clean cut, a picture or two before this clock runs out. The Trial begins in
		// that very picture: else one of play without a goal, a foe or his place flashed up between the two)
		if (CinematicLeft <= 0.f || (LGUE3::ViewAfterOn() && Director && Director->SceneEndsNow(DeltaSeconds)))
		{
			BeginStage(ELGStage::Trial);
			// every raid won but the first (and that one too with lg.RaidWonAsk 0) is a good moment once the father's
			// scene has ended (LGReview)
			LGReview::GoodMoment(GetWorld(), UTF8_TO_TCHAR(LGCore::ReviewRule::RaidWon), false);
		}
	}
	if (Stage == ELGStage::Ascent)
		if (const ALGCharacter* A = GetArin())
			if (JsZOf(A->GetActorLocation()) < -13.0) BeginStage(ELGStage::Boss);
	// (lg.Darshan): at the old shrine after Veyr, the darshan when Arin reaches the threshold (LGDarshanRuntime.h)
	// (an E at the ember that waited for him to settle counts as touching it while he stays within its reach)
	if (Stage == ELGStage::Altar)
	{
		const ALGCharacter* At = GetArin();
		TickDarshan(DarshanEmberAt >= 0.f && At && JsDist(At->GetActorLocation(), Altar) < 3.3);
	}
	// the mandir and the sthan (LGMandirRuntime.h), and their scripted walk (-devMandirWalk=, QA)
	if (ULGMandir* M = GetMandir()) M->Tick(DeltaSeconds);
	LGMandirWalk::Tick(this, DeltaSeconds);
	if (!PeekDir.IsEmpty() && !Director)
	{
		// Chapter I (no director in a peek): a director for its scenes, so a cutscene can be peeked too
		Director = GetWorld()->SpawnActor<ALGChapterDirector>();
		if (Director) Director->Begin(1, TEXT("chapter1"), FString());
	}
	FString PeekScene;
	if (!PeekDir.IsEmpty() && Director && FParse::Value(LGLaunch::Line(), TEXT("devPeekScene="), PeekScene))
	{
		// frames from inside one cutscene: 2.5, 6 and 10 s in
		PeekTimer += FApp::GetDeltaTime();
		// (the awakening as the stage stages it: the father lying by the well, Arin at his side)
		if (PeekIndex < 0 && PeekScene.Contains(TEXT("Awakening"))) { StageAwakening(); }
		if (PeekIndex < 0) { Director->PlaySequenceByName(PeekScene, 14.f); PeekIndex = 0; }
		// (and 1.5 and 2 s, the Chapter II card's barrel)
		static const float At[] = { 1.5f, 2.f, 2.5f, 6.f, 10.f };
		if (PeekIndex < 5 && PeekTimer >= At[PeekIndex])
		{
			FScreenshotRequest::RequestScreenshot(FPaths::Combine(PeekDir, FString::Printf(TEXT("%s-%d.png"), *PeekScene, PeekIndex)), false, false);
			++PeekIndex;
		}
		if (PeekTimer > 11.5f) FGenericPlatformMisc::RequestExit(false);
	}
	else if (!PeekDir.IsEmpty() && Director)
	{
		// a spot every 3 s: place, let Lumen and the streaming settle, shoot
		TArray<TPair<FVector2D, float>> Spots = Director->PeekSpots();
		// framed views for the look loop (-devPeekSpots=<json>: [[x, z, yaw, pitch], ...], JS coordinates)
		static TArray<FVector4> Framed;
		static bool bFramedRead = false;
		if (!bFramedRead)
		{
			bFramedRead = true;
			FString File, Text;
			TArray<TSharedPtr<FJsonValue>> Arr;
			if (FParse::Value(LGLaunch::Line(), TEXT("devPeekSpots="), File) && FFileHelper::LoadFileToString(Text, *File) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Arr))
				for (const TSharedPtr<FJsonValue>& V : Arr)
				{
					const TArray<TSharedPtr<FJsonValue>>& A = V->AsArray();
					if (A.Num() >= 3) Framed.Add(FVector4(A[0]->AsNumber(), A[1]->AsNumber(), A[2]->AsNumber(), A.Num() > 3 ? A[3]->AsNumber() : -10.0));
				}
		}
		if (Framed.Num())
		{
			Spots.Reset();
			for (const FVector4& F : Framed) Spots.Add({ FVector2D(F.X, F.Y), static_cast<float>(F.Z) });
		}
		if (Spots.Num() == 0)
			for (const FVector2D& P : { FVector2D(0.0, 23.0), FVector2D(-1.5, 9.0), FVector2D(0.0, -11.0), FVector2D(0.0, -27.0) }) Spots.Add({ P, 0.f });
		if (Director->InCutscene()) Director->SkipCutscene();
		PeekTimer += FApp::GetDeltaTime();
		if (PeekIndex < 0 || PeekTimer >= 3.f)
		{
			if (PeekIndex >= 0 && Spots.IsValidIndex(PeekIndex))
				FScreenshotRequest::RequestScreenshot(FPaths::Combine(PeekDir, FString::Printf(TEXT("peek-%02d.png"), PeekIndex)), false, false);
			++PeekIndex;
			PeekTimer = 0.f;
			if (!Spots.IsValidIndex(PeekIndex)) { if (PeekTimer == 0.f && PeekIndex > Spots.Num()) FGenericPlatformMisc::RequestExit(false); PeekIndex = Spots.Num() + 1; }
			else
			{
				// (the ground found within 100 m, as a scene's placing does: Glasswater's shore is 50 m under the map's zero,
				// past the 50 m the plain placing traces, and a peek there shot Arin falling)
				PlaceArinJs(Spots[PeekIndex].Key.X, Spots[PeekIndex].Key.Y, Spots[PeekIndex].Value, true);
				if (Framed.IsValidIndex(PeekIndex))
					if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0)) { FRotator R = PC->GetControlRotation(); R.Pitch = Framed[PeekIndex].W; PC->SetControlRotation(R); }
				// a camera cut: no motion blur smeared across the teleport
				if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0); PC && PC->PlayerCameraManager) PC->PlayerCameraManager->SetGameCameraCutThisFrame();
			}
		}
	}
	if (ChapterBot) ChapterBot->Tick(FApp::GetDeltaTime());
	// QA: the chaos run and the incident watch (LGChaos.h)
	LGChaos::Tick(this, FApp::GetDeltaTime());
	if (SaveCheck) SaveCheck->Tick(FApp::GetDeltaTime());
	// (through the ending's scene as the director counts it: at 4 pictures a second the next part's card came up over its lines)
	if (CompleteTimer > 0.f && (CompleteTimer -= LGCore::Flow::SceneStep(CVarSceneClock.GetValueOnGameThread() != 0, Director && Director->InCutscene(), DeltaSeconds)) <= 0.f && !MoveBot)
		if (ULGSaveSubsystem* Save = GetGameInstance()->GetSubsystem<ULGSaveSubsystem>())
		{
			// Chapter I won: a good moment, once the next map is open
			LGReview::GoodMoment(GetWorld(), TEXT("Chapter I won"), true);
			ALGChapterDirector::NoteArrival(1, TEXT("chapter1")); // "Ashen Pass · done" as the dawn opens
			Save->Checkpoint(2, TEXT("dawn"), GetWorld()->GetSubsystem<ULGProgressSubsystem>());
			// the next part's card first (its Continue opens the dawn); a bot, or the switch off, goes on at once
			if (!OpenNextPartCard(1, 2, TEXT("dawn"))) Save->OpenChapter(this, 2, TEXT("dawn"));
		}
	if (EndTimer >= 0.f && (EndTimer += DeltaSeconds) > 12.f)
	{
		EndTimer = -1.f;
		// (Wave 2 QA, -devBotBook: the chapter bot plays the whole Book, going on as a player's Continue would)
		ULGSaveSubsystem* BookSave = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
		if (bChapterBot && FParse::Param(LGLaunch::Line(), TEXT("devBotBook")) && BookSave && BookSave->GetSave())
		{
			int To = BookSave->GetSave()->Chapter;
			std::string ToCp;
			LGCore::ContinueTarget(BookSave->GetSave()->Chapter, TCHAR_TO_UTF8(*BookSave->GetSave()->Checkpoint), To, ToCp);
			BookSave->OpenChapter(this, To, UTF8_TO_TCHAR(ToCp.c_str()));
		}
		else if (bChapterBot) FGenericPlatformMisc::RequestExit(false);
		else
		{
			// the next part cannot be played here: the closing card over the end of this one ("Back" goes to the title
			// screen). Else the title screen, as below
			int To = 0;
			std::string ToCp;
			if (BookSave && BookSave->GetSave()) LGCore::ContinueTarget(BookSave->GetSave()->Chapter, TCHAR_TO_UTF8(*BookSave->GetSave()->Checkpoint), To, ToCp);
			if (BookSave && To > 0 && !LGShopRuntime::CanPlay(To)) BookSave->OpenChapter(this, To, UTF8_TO_TCHAR(ToCp.c_str()));
			// a player who can play on gets the next part's card (Continue first, the title screen its second row)
			else if (To > Chapter && OpenNextPartCard(Chapter, To, UTF8_TO_TCHAR(ToCp.c_str()))) {}
			else UGameplayStatics::OpenLevel(this, FName(TEXT("/Game/Maps/L_Chapter1_Village")), true, TEXT("devMenu=1"));
		}
	}
	if (QABot && !QABot->Tick(FApp::GetDeltaTime()))
	{
		QABot.Reset();
		FGenericPlatformMisc::RequestExit(false);
	}
	if (MoveBot && !MoveBot->Tick(FApp::GetDeltaTime()))
	{
		MoveBot.Reset();
		FGenericPlatformMisc::RequestExit(false);
	}
}

// ---- the air of the place ----
void ALGGameMode::SetAir(const FString& Name)
{
	if (AirName == Name) return;
	AirName = Name;
	if (!bAmbience) return;
	for (int32* I : { &BedIndex, &IceIndex })
	{
		if (AmbienceLoops.IsValidIndex(*I))
		{
			UAudioComponent* L = AmbienceLoops[*I].Key.Get();
			LGAudio::StopLoop(L, 1.5f);
			AmbienceLoops[*I].Key = nullptr;
		}
		*I = -1;
	}
	AmbSpots.Reset();
	IceMix = 0.f;
	StartAmbience();
}

void ALGGameMode::AirShare(float Share)
{
	if (!AirName.IsEmpty() && IceIndex < 0 && AmbienceLoops.IsValidIndex(BedIndex)) AmbienceLoops[BedIndex].Value = AmbienceVol * FMath::Clamp(Share, 0.f, 1.f);
}

void ALGGameMode::StartAmbience()
{
	FString Text;
	TSharedPtr<FJsonObject> Root;
	const TSharedPtr<FJsonObject>* Places = nullptr;
	const TSharedPtr<FJsonObject>* Place = nullptr;
	bAmbience = true;
	const FString Map = !AirName.IsEmpty() ? AirName : GetWorld()->GetMapName().Replace(*GetWorld()->StreamingLevelsPrefix, TEXT(""));
	if (bMenuBackdrop || !FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / TEXT("Data/Audio.json"))) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root
		|| !Root->TryGetObjectField(TEXT("places"), Places) || !(*Places)->TryGetObjectField(Map, Place))
	{
		if (!AirName.IsEmpty()) return;
		AmbienceLoops.Add({ LGAudio::Loop(this, nullptr, TEXT("wind_loop"), 0.32f), 0.32f });
		return;
	}
	double Vol = 0.8;
	(*Place)->TryGetNumberField(TEXT("vol"), Vol);
	AmbienceVol = static_cast<float>(Vol);
	FString Bed, Ice;
	(*Place)->TryGetStringField(TEXT("bed"), Bed);
	(*Place)->TryGetStringField(TEXT("on_ice"), Ice);
	if (UAudioComponent* A = LGAudio::EventLoop(this, FName(*(TEXT("amb.") + Bed)), nullptr, 1.f)) { BedIndex = AmbienceLoops.Num(); AmbienceLoops.Add({ A, AmbienceVol }); }
	if (!Ice.IsEmpty())
		if (UAudioComponent* B = LGAudio::EventLoop(this, FName(*(TEXT("amb.") + Ice)), nullptr, 1.f)) { IceIndex = AmbienceLoops.Num(); AmbienceLoops.Add({ B, 0.f }); }
	const TArray<TSharedPtr<FJsonValue>>* Sp = nullptr;
	if ((*Place)->TryGetArrayField(TEXT("spots"), Sp))
		for (const TSharedPtr<FJsonValue>& V : *Sp) AmbSpots.Add(FName(*V->AsString()));
	SpotLeft = FMath::FRandRange(4.f, 9.f);
	UE_LOG(LogLastGod, Log, TEXT("Ambience: %s bed '%s'%s, %d spot sounds"), *Map, *Bed, Ice.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(" (on ice: '%s')"), *Ice), AmbSpots.Num());
}

void ALGGameMode::TickAmbience(float Dt)
{
	ALGCharacter* A = GetArin();
	if (!A || Dt <= 0.f) return;
	// on ice the second bed takes over over 3 s (checked twice a second under Arin's feet)
	if (IceIndex >= 0 && (IceCheck -= Dt) <= 0.f)
	{
		IceCheck = 0.5f;
		const bool bIce = A->IsGrounded() && LGFootsteps::SurfaceAt(GetWorld(), A->GetActorLocation() - FVector(0, 0, 90.f), A) == TEXT("ice");
		IceMix = FMath::Clamp(IceMix + (bIce ? 0.5f : -0.5f) / 3.f, 0.f, 1.f);
		if (AmbienceLoops.IsValidIndex(BedIndex)) AmbienceLoops[BedIndex].Value = AmbienceVol * (1.f - IceMix);
		if (AmbienceLoops.IsValidIndex(IceIndex)) AmbienceLoops[IceIndex].Value = AmbienceVol * IceMix;
	}
	if (AmbSpots.Num() && !A->IsCinematic() && (!Mandir || Mandir->BedScale() > 0.6f) && (SpotLeft -= Dt) <= 0.f)
	{
		SpotLeft = FMath::FRandRange(6.f, 14.f);
		const float Ang = FMath::FRandRange(0.f, 2.f * PI), R = FMath::FRandRange(800.f, 2000.f);
		LGAudio::Event(this, AmbSpots[FMath::RandRange(0, AmbSpots.Num() - 1)], A->GetActorLocation() + FVector(FMath::Cos(Ang) * R, FMath::Sin(Ang) * R, 150.f), 1.f, TEXT("spot"));
	}
}

// (the Chapter I sweep's s016: "the ending's ember is a bright white disc over stone"): the shrine's ember is a
// sphere in M_Ember (9 / 2.4 / 0.35); on the low tiers there is no bloom, so the clipped emissive drew a flat white
// disc. Its colour comes down to an ember orange that stays orange unbloomed, and a soft additive halo (M_Orb) gives
// the glow the bloom gave on High.
// 1.0.28: the Chapter I map gave the father's Ember slot (the brand's forearm sections, laid out in the brand's own UV
// space) Arin's skin material: the skin texture read at the brand's UVs drew blocky dark-brown patches on both his
// forearms in every close-up. MI_Arin_FatherArm is the skin material with the brand's layout and
// no brand: the brand texture with its cracks smoothed out
static TAutoConsoleVariable<int32> CVarR39FatherFall(TEXT("lg.R39FatherFall"), 1, TEXT("1.0.31: the father falls at the start of the dying scene, then props himself up (0: found already lying, as 1.0.30)"));

void ALGGameMode::FaceFather()
{
	if (bFatherFaced) return;
	const FVector Stand = LG::FromJs(-0.8, 0.0, 16.0);
	ASkeletalMeshActor* Best = nullptr;
	float BestD = 400.f;
	for (TActorIterator<ASkeletalMeshActor> It(GetWorld()); It; ++It)
	{
		const USkeletalMeshComponent* C = It->GetSkeletalMeshComponent();
		if (!C || !C->GetSkeletalMeshAsset() || C->GetSkeletalMeshAsset()->GetName() != TEXT("SKM_Arin")) continue;
		const float D = It->ActorHasTag(TEXT("LGFatherPropped")) ? 0.f : static_cast<float>(FVector::Dist2D(It->GetActorLocation(), Stand));
		if (D < BestD) { BestD = D; Best = *It; }
	}
	if (!Best) return;
	bFatherFaced = true;
	// his own head (Faces/FatherV1, lg.FatherHead) on every one of his bodies; the face (blinks, his lines, the
	// eyes closing as he dies) then plays on that head
	USkeletalMeshComponent* Head = nullptr;
	for (TActorIterator<ASkeletalMeshActor> It(GetWorld()); It; ++It)
	{
		USkeletalMeshComponent* C = It->GetSkeletalMeshComponent();
		if (!C || !C->GetSkeletalMeshAsset() || C->GetSkeletalMeshAsset()->GetName() != TEXT("SKM_Arin")) continue;
		USkeletalMeshComponent* H = LG::DressFatherHead(C);
		if (*It == Best) Head = H;
	}
	ULGFaceComponent::AttachFather(Best, Head ? Head : Best->GetSkeletalMeshComponent());
}

void ALGGameMode::TickFatherFall(float Dt)
{
	if (FatherFallT < 0.f) return;
	ASkeletalMeshActor* F = FatherBody.Get();
	USkeletalMeshComponent* Body = F ? F->GetSkeletalMeshComponent() : nullptr;
	if (!Body) { FatherFallT = -1.f; return; }
	const float Was = FatherFallT;
	FatherFallT += Dt;
	// the fall ends: he raises himself from the snow onto his hands (the get-up clip up to the propped beat)
	if (Was < FatherFallLen && FatherFallT >= FatherFallLen)
		if (UAnimSequenceBase* Prop = LoadObject<UAnimSequenceBase>(nullptr, TEXT("/Game/Characters/Anims/Retargeted/UAL2_Standard_Armature_LayToIdle.UAL2_Standard_Armature_LayToIdle"), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			Body->PlayAnimation(Prop, false);
			Body->SetPosition(0.f, false);
			Body->SetPlayRate(1.f);
		}
	if (FatherFallT >= FatherFallLen + FatherPropT())
	{
		Body->SetPosition(FatherPropT(), false);
		Body->SetPlayRate(0.f);
		FatherFallT = -1.f;
		UE_LOG(LogLastGod, Log, TEXT("Father propped on his hands after his fall (%.2f s)"), FatherPropT());
	}
}

void ALGGameMode::TickFatherTaken(float Dt)
{
	// (LGCore::Flow, "Father taken"): a second into the narration ("(line)") the ash rises from him; from the scene's end he is gone (the next shot is play)
	TickAsh(StageTime - LGCore::Flow::FatherAshAt);
	if (CVarFatherTaken.GetValueOnGameThread() == 0 || bFatherTaken) return;
	const float Was = StageTime - Dt;
	if (StageTime >= LGCore::Flow::FatherAshAt && Was < LGCore::Flow::FatherAshAt)
	{
		LGEventsRuntime::StageReached(Chapter, UTF8_TO_TCHAR(LGCore::Flow::TakenKey));
		if (CVarFatherTakenAsh.GetValueOnGameThread() == 1) RaiseAsh();
		else if (CVarFatherTakenAsh.GetValueOnGameThread() != 0)
			if (const ASkeletalMeshActor* F = FindFatherBody())
				if (UNiagaraSystem* Ash = LoadObject<UNiagaraSystem>(nullptr, *CVarFatherTakenAshFx.GetValueOnGameThread(), nullptr, LOAD_NoWarn | LOAD_Quiet))
				{
					FVector Origin, Extent;
					F->GetActorBounds(true, Origin, Extent);
					if (UNiagaraComponent* N = UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), Ash, Origin, FRotator::ZeroRotator, FVector(1.f), true, true, ENCPoolMethod::None, true))
					{
						FatherAsh = N;
						UE_LOG(LogLastGod, Log, TEXT("Father taken: the ash rises from him at %.1f s (%s at %s)"), StageTime, *Ash->GetName(), *Origin.ToCompactString());
					}
				}
	}
	if (CarriedClip) CarryFather(Dt);
	// (behind the ash, where there is any; else with the scene's end)
	if (LGCore::Flow::FatherGone(true, LGCore::Flow::EStage::Awakening, StageTime) || (!CarriedClip && AshCloud.IsValid() && StageTime >= LGCore::Flow::FatherAshAt + LGCore::Flow::AshCovers)) TakeFather(true);
}

void ALGGameMode::CarryFather(float Dt)
{
	// alive at every picture: he is lifted by the middle, kicks, reaches back for his son and calls; where he is at which second
	// is Forge::TakenAt's, by the scene's own clock, so the lens made for it finds him also on a slow phone
	namespace Fg = LGCore::Forge;
	ASkeletalMeshActor* F = FindFatherBody();
	USkeletalMeshComponent* Body = F ? F->GetSkeletalMeshComponent() : nullptr;
	if (!Body) return;
	if (!Director || !Director->InCutscene())
	{
		// (skipped while he was in the air: he is gone, and nothing of him hangs there)
		if (bCarried) { TakeFather(true); EndAsh(); EndCarry(); }
		return;
	}
	const double T = Director->GetSceneTimeNow(Dt);
	const Fg::FTaken Now = Fg::TakenAt(T), Lay = Fg::TakenAt(Fg::TakenLift);
	if (!Now.bLifted) return;
	if (!bCarried)
	{
		bCarried = true;
		CarriedFrom = F->GetActorLocation();
		Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		UE_LOG(LogLastGod, Log, TEXT("Father taken: the ash lifts him at %.2f s, alive (%s, %.2f s of it)"), T, *CarriedClip->GetName(), CarriedClip->GetPlayLength());
	}
	F->SetActorLocation(CarriedFrom + LG::FromJs(Now.X - Lay.X, Now.Up - Lay.Up, Now.Z - Lay.Z));
	if (!FatherRaid || !FatherRaid->Carry(CarriedClip, static_cast<float>(Now.ClipAt)))
	{
		if (const UAnimSingleNodeInstance* One = Body->GetSingleNodeInstance(); !One || One->GetAnimationAsset() != CarriedClip) Body->PlayAnimation(CarriedClip, false);
		Body->SetPlayRate(0.f);
		Body->SetPosition(static_cast<float>(Now.ClipAt), false);
	}
	// his son, on his feet now: he turns after him and holds a hand out to him
	if (ALGCharacter* A = GetArin(); A && Fg::SonReaches(T) > 0.0)
	{
		const FVector To = (F->GetActorLocation() - A->GetActorLocation()) * FVector(1.f, 1.f, 0.f);
		if (To.SizeSquared() > 30.f * 30.f)
			A->SetActorRotation(FMath::RInterpTo(FRotator(0.f, A->GetActorRotation().Yaw, 0.f), FRotator(0.f, To.Rotation().Yaw, 0.f), Dt, 6.f));
		if (T >= Fg::SonFrom && !bSonReaches)
		{
			bSonReaches = true;
			LGAnim::Play(A, TEXT("interact"), static_cast<float>(Fg::SonReach));
		}
		if (T >= Fg::SonHolds) LGAnim::Freeze(A, TEXT("interact"));
	}
	if (Now.bHidden) TakeFather(true);
}

void ALGGameMode::EndCarry()
{
	if (bSonReaches) if (ALGCharacter* A = GetArin()) LGAnim::Stop(A, TEXT("interact"), 0.2f);
	bSonReaches = bCarried = false;
	CarriedClip = nullptr;
	if (Director) Director->SetFatherCarried(false);
}

namespace
{
	// the cards of the ash: how far from him each one stands (metres: to the lens's right, up, toward the lens), its size (metres), how
	// much later it comes (seconds) and its turn (degrees)
	struct FAshCard { float Side, Up, Near, Size, Late, Roll; };
	const FAshCard AshCards[] = {
		{ 0.0f, 0.55f, 0.75f, 2.3f, 0.0f, 0.f }, { -0.7f, 0.45f, 0.55f, 1.9f, 0.1f, 100.f }, { 0.75f, 0.5f, 0.6f, 2.0f, 0.15f, 205.f },
		{ 0.25f, 1.05f, 0.4f, 1.9f, 0.3f, 290.f }, { -0.4f, 1.2f, 0.3f, 1.7f, 0.4f, 40.f }, { 0.05f, 1.75f, 0.2f, 1.5f, 0.5f, 160.f },
		{ 0.35f, 0.35f, 0.9f, 1.7f, 0.05f, 250.f }, { -0.3f, 0.3f, 0.95f, 1.6f, 0.12f, 330.f } };
}

void ALGGameMode::RaiseAsh()
{
	const ASkeletalMeshActor* F = FindFatherBody();
	const USkeletalMeshComponent* Body = F ? F->GetSkeletalMeshComponent() : nullptr;
	UMaterialInterface* Smoke = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/VFX/Materials/M_FX_SmokeDark.M_FX_SmokeDark"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Body || !Smoke || !Plane) { UE_LOG(LogLastGod, Warning, TEXT("Father taken: no ash to rise (%d, %d, %d)"), Body != nullptr, Smoke != nullptr, Plane != nullptr); return; }
	EndAsh();
	const FVector At = Body->GetBoneIndex(TEXT("pelvis")) != INDEX_NONE ? Body->GetSocketLocation(TEXT("pelvis")) : F->GetActorLocation();
	AActor* Cloud = GetWorld()->SpawnActor<AActor>();
	if (!Cloud) return;
	USceneComponent* Root = NewObject<USceneComponent>(Cloud);
	Cloud->SetRootComponent(Root);
	Root->RegisterComponent();
	Cloud->SetActorLocation(At);
	// (its end is TickAsh's, by the stage's clock; a life in the world's seconds only with lg.SceneClock 0)
	if (CVarSceneClock.GetValueOnGameThread() == 0) Cloud->SetLifeSpan(LGCore::Flow::AshLasts(CarriedClip != nullptr));
	for (int32 I = 0; I < UE_ARRAY_COUNT(AshCards); ++I)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Cloud);
		C->SetStaticMesh(Plane);
		C->SetMobility(EComponentMobility::Movable);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCanEverAffectNavigation(false);
		C->SetCastShadow(false);
		C->SetReceivesDecals(false);
		C->SetTranslucentSortPriority(I);
		C->SetupAttachment(Root);
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Smoke, C);
		M->SetScalarParameterValue(TEXT("Light"), 0.16f); // (black ash: the sheet's own grey, nearly unlit; at 0.05 it was a hole in the picture)
		M->SetScalarParameterValue(TEXT("Density"), 0.f);
		C->SetMaterial(0, M);
		C->SetVisibility(false);
		C->RegisterComponent();
	}
	AshCloud = Cloud;
	UE_LOG(LogLastGod, Log, TEXT("Father taken: black ash closes over him at %.1f s (%s)"), StageTime, *At.ToCompactString());
}

void ALGGameMode::TickAsh(float Since)
{
	AActor* Cloud = AshCloud.Get();
	if (Cloud && LGCore::Flow::AshOver(CVarSceneClock.GetValueOnGameThread() != 0, CarriedClip != nullptr, Since)) { EndAsh(); return; }
	const APlayerController* PC = Cloud ? UGameplayStatics::GetPlayerController(this, 0) : nullptr;
	if (!PC || !PC->PlayerCameraManager) return;
	// (it rides with him, behind him and under him: Forge::AshAt)
	const double SceneT = CarriedClip && Director && Director->InCutscene() ? Director->GetSceneTimeNow(0.f) : -1.0;
	if (CarriedClip && SceneT < 0.0) { EndAsh(); return; } // (the scene skipped: no cloud stands over play)
	if (SceneT >= 0.0)
	{
		const LGCore::Forge::FTaken At = LGCore::Forge::TakenAt(SceneT);
		const FVector Under = LG::FromJs(At.X, 0.0, At.Z);
		if (!bCarried) AshGroundZ = Cloud->GetActorLocation().Z - LGCore::Forge::LiesUp * 100.0;
		Cloud->SetActorLocation(FVector(Under.X, Under.Y, AshGroundZ + At.Up * 100.0));
	}
	const FVector Root = Cloud->GetActorLocation(), Lens = PC->PlayerCameraManager->GetCameraLocation();
	const FVector Near = (Lens - Root).GetSafeNormal2D(), Side = FVector::CrossProduct(FVector::UpVector, Near);
	TInlineComponentArray<UStaticMeshComponent*> Cards(Cloud);
	for (int32 I = 0; I < Cards.Num() && I < UE_ARRAY_COUNT(AshCards); ++I)
	{
		if (SceneT >= 0.0)
		{
			const LGCore::Forge::FAshNow N = LGCore::Forge::AshAt(I, SceneT);
			Cards[I]->SetVisibility(N.Thick > 0.01);
			if (N.Thick <= 0.01) continue;
			const FVector P = Root + (Side * N.Side + FVector::UpVector * N.Up + Near * N.Near) * 100.0, To = (Lens - P).GetSafeNormal();
			Cards[I]->SetWorldLocationAndRotation(P, FQuat(To, FMath::DegreesToRadians(N.Roll)) * FRotationMatrix::MakeFromZX(To, FVector::UpVector).ToQuat());
			Cards[I]->SetWorldScale3D(FVector(N.Size, N.Size, 1.0));
			if (UMaterialInstanceDynamic* M = Cast<UMaterialInstanceDynamic>(Cards[I]->GetMaterial(0))) M->SetScalarParameterValue(TEXT("Density"), CVarAshDensity.GetValueOnGameThread() * static_cast<float>(N.Thick));
			continue;
		}
		const FAshCard& A = AshCards[I];
		const float T = Since - A.Late, Thick = LGCore::Flow::AshThick(T), High = LGCore::Flow::AshHigh(T);
		Cards[I]->SetVisibility(Thick > 0.01f);
		if (Thick <= 0.01f) continue;
		// (it creeps in over the snow, stands over him, and goes up and away from the lens, wider and thinner)
		const float Gather = 1.f + 0.5f * (1.f - Thick) * (T < LGCore::Flow::AshLifts ? 1.f : 0.f), Size = A.Size * (0.75f + 0.25f * Thick + 0.16f * FMath::Max(0.f, T));
		const FVector P = Root + (Side * A.Side * Gather + FVector::UpVector * (A.Up + High) + Near * (A.Near - 0.5f * High)) * 100.0;
		const FVector To = (Lens - P).GetSafeNormal();
		const FQuat Turn = FQuat(To, FMath::DegreesToRadians(A.Roll + (I % 2 ? 14.f : -14.f) * T)) * FRotationMatrix::MakeFromZX(To, FVector::UpVector).ToQuat();
		Cards[I]->SetWorldLocationAndRotation(P, Turn);
		Cards[I]->SetWorldScale3D(FVector(Size, Size, 1.f));
		if (UMaterialInstanceDynamic* M = Cast<UMaterialInstanceDynamic>(Cards[I]->GetMaterial(0))) M->SetScalarParameterValue(TEXT("Density"), CVarAshDensity.GetValueOnGameThread() * Thick);
	}
}

void ALGGameMode::EndAsh()
{
	if (AActor* Cloud = AshCloud.Get()) Cloud->Destroy();
	AshCloud.Reset();
}

ASkeletalMeshActor* ALGGameMode::FindFatherBody() const
{
	if (ASkeletalMeshActor* F = FatherBody.Get()) return F;
	// (the body LayFather laid: tagged when propped, else the SKM_Arin body nearest where he stood or lies)
	const FVector Stand = LG::FromJs(-0.8, 0.0, 16.0), Laid = LG::FromJs(0.1, 0.0, 13.05);
	ASkeletalMeshActor* Best = nullptr;
	float BestD = 400.f;
	for (TActorIterator<ASkeletalMeshActor> It(GetWorld()); It; ++It)
	{
		const USkeletalMeshComponent* C = It->GetSkeletalMeshComponent();
		if (!C || !C->GetSkeletalMeshAsset() || C->GetSkeletalMeshAsset()->GetName() != TEXT("SKM_Arin")) continue;
		const float D = It->ActorHasTag(TEXT("LGFatherPropped")) ? 0.f : static_cast<float>(FMath::Min(FVector::Dist2D(It->GetActorLocation(), Stand), FVector::Dist2D(It->GetActorLocation(), Laid)));
		if (D < BestD) { BestD = D; Best = *It; }
	}
	return Best;
}

void ALGGameMode::TakeFather(bool bInScene)
{
	if (bFatherTaken) return;
	ASkeletalMeshActor* F = FindFatherBody();
	if (!F) return;
	bFatherTaken = true;
	F->SetActorHiddenInGame(true);
	F->SetActorEnableCollision(false);
	ULGFatherBody::Rest(F); // (his body was posed every frame for the rest of the chapter, seen by nobody)
	TArray<AActor*> Carried;
	F->GetAttachedActors(Carried, true, true);
	for (AActor* C : Carried) if (C) { C->SetActorHiddenInGame(true); C->SetActorEnableCollision(false); }
	if (UNiagaraComponent* N = FatherAsh.Get()) N->Deactivate();
	UE_LOG(LogLastGod, Log, TEXT("Father taken: %s gone from the well (%s, %d carried)"), *F->GetName(), bInScene ? TEXT("the awakening's end") : TEXT("a later stage"), Carried.Num());
}

void ALGGameMode::DressFatherArms()
{
	if (bFatherArmsDressed || !ALGEnemy::R36Combat()) return;
	UMaterialInterface* Arm = LG::FatherArm();
	if (!Arm) return;
	for (TActorIterator<ASkeletalMeshActor> It(GetWorld()); It; ++It)
	{
		USkeletalMeshComponent* C = It->GetSkeletalMeshComponent();
		if (!C || !C->GetSkeletalMeshAsset() || C->GetSkeletalMeshAsset()->GetName() != TEXT("SKM_Arin")) continue;
		const int32 I = C->GetMaterialIndex(TEXT("Ember"));
		const UMaterialInterface* Now = I != INDEX_NONE ? C->GetMaterial(I) : nullptr;
		if (!Now || Now->GetName() != TEXT("MI_Arin_Skin")) continue;
		C->SetMaterial(I, Arm);
		bFatherArmsDressed = true;
		UE_LOG(LogLastGod, Log, TEXT("Father's forearms: %s Ember slot -> MI_Arin_FatherArm"), *It->GetName());
	}
}

void ALGGameMode::TameShrineEmber()
{
	// (a fire burns there instead of the ball; what follows is lg.LivingFire 0)
	if (ULGLivingFire::KindleShrine(GetWorld())) return;
	UMaterialInterface* Ember = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Ember.M_Ember"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	UMaterialInterface* Orb = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Orb.M_Orb"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	UStaticMesh* Ball = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Ember) return;
	int32 Done = 0;
	for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
	{
		UStaticMeshComponent* C = It->GetStaticMeshComponent();
		if (!C || C->GetNumMaterials() != 1 || C->GetMaterial(0) != Ember || C->ComponentTags.Contains(TEXT("R36Tamed"))) continue;
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Ember, C);
		M->SetVectorParameterValue(TEXT("Ember"), FLinearColor(2.4f, 0.62f, 0.08f));
		C->SetMaterial(0, M);
		C->ComponentTags.Add(TEXT("R36Tamed"));
		if (Orb && Ball)
		{
			UStaticMeshComponent* Halo = NewObject<UStaticMeshComponent>(*It);
			Halo->SetStaticMesh(Ball);
			Halo->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Halo->SetCastShadow(false);
			Halo->SetupAttachment(C);
			Halo->RegisterComponent();
			Halo->SetRelativeScale3D(FVector(2.4f));
			UMaterialInstanceDynamic* H = UMaterialInstanceDynamic::Create(Orb, Halo);
			H->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.42f, 0.1f));
			H->SetScalarParameterValue(TEXT("Intensity"), 0.9f);
			H->SetScalarParameterValue(TEXT("Falloff"), 2.6f);
			Halo->SetMaterial(0, H);
		}
		++Done;
	}
	UE_LOG(LogLastGod, Log, TEXT("ShrineEmber: %d ember sphere(s) toned down with a halo"), Done);
}
