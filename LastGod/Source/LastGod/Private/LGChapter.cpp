// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGChapter.h"
#include "LGPeopleStopRuntime.h"
#include "LGHelpRuntime.h"
#include "LGLaterOpen.h"
#include "LGAttackTokenSubsystem.h"
#include "LGEventsRuntime.h"
#include "LGArenaDress.h"
#include "LGCore/LGBeatHold.h"
#include "Channels/MovieSceneChannelProxy.h"
#include "Channels/MovieSceneDoubleChannel.h"
#include "MovieScene.h"
#include "MovieSceneBinding.h"
#include "MovieSceneSection.h"
#include "MovieSceneTrack.h"
#include "LGCore/LGFlow.h"
#include "LGCore/LGForge.h"
#include "LGCore/LGFrameBudget.h"
#include "LGCore/LGStage.h"
#include "LGCore/LGTalk.h"
#include "LGCore/LGViewAfter.h"
#include "LGStoryTour.h"
#include "LGLookTour.h"
#include "LGCore/LGLookPlan.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "LGCore/LGPropRules.h"
#include "LGSolid.h"
#include "LGArenaSet.h"
#include "LGCameraQA.h"
#include "LGCore/LGDeath.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "LGAnim.h"
#include "LGCameraRig.h"
#include "LGAudio.h"
#include "LastGod.h"
#include "LGCameraGuard.h"
#include "LGCharacter.h"
#include "LGEnemy.h"
#include "LGFX.h"
#include "LGAnim.h"
#include "LGAnimInstance.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/DecalActor.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Light.h"
#include "Engine/LocalFogVolume.h"
#include "NiagaraActor.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/UObjectIterator.h"
#include "LGEventsRuntime.h"
#include "LGGameMode.h"
#include "LGGameplay.h"
#include "LGHealthComponent.h"
#include "LGLookSubsystem.h"
#include "LGMusic.h"
#include "LGPlayBounds.h"
#include "LGSetMendsRuntime.h"
#include "LGPuzzle.h"
#include "LGPuzzleBook.h"
#include "LGSave.h"
#include "LGTouch.h"
#include "LGCore/LGBook.h"
#include "LGCore/LGSceneLens.h"
#include "LGCore/LGRules.h"
#include "LGCore/LGResume.h"
#include "Components/AudioComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Misc/ScopeExit.h"

#include "Animation/SkeletalMeshActor.h"
#include "LGBossLook.h"
#include "CineCameraComponent.h"
#include "CineCameraActor.h"
#include "Engine/PointLight.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "UObject/UObjectIterator.h"
#include "Animation/AnimSequenceBase.h"
#include "Materials/MaterialInterface.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Sound/SoundBase.h"
#include "LGCore/LGBossStage.h"
#include "LGCore/LGMoveTable.h"
#include "Animation/AnimSequenceBase.h"
#include "Sound/SoundWave.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "LGHUD.h"
#include "Misc/PackageName.h"

namespace
{
	ELGFoeKind KindOf(const FString& S)
	{
		if (S == TEXT("Hunter")) return ELGFoeKind::Hunter;
		if (S == TEXT("Drowned")) return ELGFoeKind::Drowned;
		if (S == TEXT("Warden")) return ELGFoeKind::Warden;
		if (S == TEXT("Shield")) return ELGFoeKind::Shieldbearer;
		if (S == TEXT("Thornling")) return ELGFoeKind::Thornling;
		if (S == TEXT("Mardun")) return ELGFoeKind::Mardun;
		if (S == TEXT("Thornwarden")) return ELGFoeKind::Thornwarden;
		if (S == TEXT("Veyr")) return ELGFoeKind::Veyr;
		return ELGFoeKind::Raider;
	}

	bool Num2(const TSharedPtr<FJsonObject>& O, const TCHAR* Key, double& X, double& Z, double* R = nullptr)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (!O.IsValid() || !O->TryGetArrayField(Key, A) || A->Num() < 2) return false;
		X = (*A)[0]->AsNumber();
		Z = (*A)[1]->AsNumber();
		if (R) *R = A->Num() > 2 ? (*A)[2]->AsNumber() : 3.0;
		return true;
	}

	// (ch6road): a checkpoint's own height, the fourth number of its "checkpoint" (or, for a boss's
	// way in, its "retry"), in metres; Lowest when it says none, and the placement traces from the chapter's top as before
	double CheckpointHeight(const TSharedPtr<FJsonObject>& B)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (B.IsValid() && (B->TryGetArrayField(TEXT("checkpoint"), A) || B->TryGetArrayField(TEXT("retry"), A)) && A->Num() > 3) return (*A)[3]->AsNumber();
		return TNumericLimits<double>::Lowest();
	}

	// reading speed: ~15 characters a second, never under 2.2 s
	float ReadSeconds(const FString& Text) { return FMath::Max(2.2f, 0.9f + Text.Len() / 15.f); }
}

ALGChapterDirector::ALGChapterDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = false;
}

FVector ALGChapterDirector::Js(double X, double Z, double Y)
{
	return LG::FromJs(X, Y == TNumericLimits<double>::Lowest() ? 0.0 : Y, Z);
}

bool ALGChapterDirector::CheckpointOf(const TSharedPtr<FJsonObject>& B, double& X, double& Z, double& Yaw)
{
	// a boss arena's entrance is a retry point too (r4 sent a defeat back to the wave before the boss's scene)
	return Num2(B, TEXT("checkpoint"), X, Z, &Yaw) || (LGUE3::On() && Num2(B, TEXT("retry"), X, Z, &Yaw));
}

// (LGCore/LGBook.h): the part that just ended and led straight into this map (0 = opened from a menu), for the
// part stamp and the gorge's place card; kept across the map load, read once by Begin
namespace { int32 GArrivedFromPart = 0; FString GArrivedFromFile; }
void ALGChapterDirector::NoteArrival(int32 FromPart, const FString& FromFile) { GArrivedFromPart = FromPart; GArrivedFromFile = FromFile; }

void ALGChapterDirector::ShowCard(const FString& InTitle, const FString& InSub, float Seconds, bool bPlace)
{
	Title = InTitle;
	TitleSub = InSub;
	TitleSeconds = FMath::Max(1.f, Seconds);
	bTitlePlace = bPlace;
	bIntroTitle = false;
	TitleTime = 0.f;
}

ALGCharacter* ALGChapterDirector::Arin() const
{
	return Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
}

bool ALGChapterDirector::Begin(int32 InChapter, const FString& InPart, const FString& Checkpoint)
{
	Chapter = InChapter;
	Part = InPart;
	FString Text;
	const FString File = FPaths::ProjectContentDir() / TEXT("Data/Chapters") / (Part + TEXT(".json"));
	if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		UE_LOG(LogLastGod, Error, TEXT("Chapter: %s missing or invalid"), *File);
		return false;
	}
	const TArray<TSharedPtr<FJsonValue>>* B = nullptr;
	if (Root->TryGetArrayField(TEXT("beats"), B))
		for (const TSharedPtr<FJsonValue>& V : *B)
			if (V->AsObject().IsValid()) Beats.Add(V->AsObject());
	Sea = FLGSeaChapter::Make(this, Chapter); // (part 12 on, LGChapterSea.h; null in every part before it)
	PlaceItems();
	// every scene this chapter plays is loaded now, under the loading gate, not with a synchronous load the moment it
	// starts (asynchronously, the gate waiting for them, so the game keeps answering the phone; lg.PrewarmAsync 0 or a
	// request that cannot start: the synchronous loads below)
	if (!PrewarmAsync(Text))
	{
		TArray<FString> Names;
		Text.ParseIntoArray(Names, TEXT("\""), true);
		for (const FString& N : Names)
			if (N.StartsWith(TEXT("LS_")) && N.Len() < 64 && !N.Contains(TEXT(" ")))
				if (ULevelSequence* Seq = LoadObject<ULevelSequence>(nullptr, *FString::Printf(TEXT("/Game/Cinematics/%s.%s"), *N, *N), nullptr, LOAD_NoWarn | LOAD_Quiet))
					Preloaded.AddUnique(Seq);
		UE_LOG(LogLastGod, Log, TEXT("Chapter: %d scenes loaded ahead"), Preloaded.Num());
		PrewarmScenes(Text);
	}
	// the part's fill lights ("lights": [{"at": [x, z], "y"?: m, "cd": candela, "radius": m, "color"?: [r, g, b]}]):
	// pockets the sun never reaches and a player can walk into (the Rimegorge's cliff nook, the Cinderwood's ravine)
	const TArray<TSharedPtr<FJsonValue>>* Lights = nullptr;
	if (LGUE3::On() && Root->TryGetArrayField(TEXT("lights"), Lights))
		for (const TSharedPtr<FJsonValue>& V : *Lights)
		{
			const TSharedPtr<FJsonObject> L = V->AsObject();
			double X, Z;
			if (!L || !Num2(L, TEXT("at"), X, Z)) continue;
			// (round 6's own lights, "r6": true, only with lg.R6)
			bool bR6Light = false;
			if (L->TryGetBoolField(TEXT("r6"), bR6Light) && bR6Light && !LGUE3::R6On()) continue;
			FVector At = Js(X, Z);
			double Y = 0.0;
			if (L->TryGetNumberField(TEXT("y"), Y)) At.Z = Y * 100.0;
			else
			{
				FHitResult Hit;
				FCollisionQueryParams Q(SCENE_QUERY_STAT(LGFillLight), true);
				if (GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 10000.f), At - FVector(0, 0, 10000.f), ECC_Visibility, Q)) At.Z = Hit.ImpactPoint.Z + 250.f;
			}
			FActorSpawnParameters SP;
			SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			APointLight* P = GetWorld()->SpawnActor<APointLight>(At, FRotator::ZeroRotator, SP);
			UPointLightComponent* C = P ? Cast<UPointLightComponent>(P->GetLightComponent()) : nullptr;
			if (!C) continue;
			double Cd = 60.0, Radius = 14.0;
			L->TryGetNumberField(TEXT("cd"), Cd);
			L->TryGetNumberField(TEXT("radius"), Radius);
			FLinearColor Col(0.75f, 0.82f, 1.f);
			const TArray<TSharedPtr<FJsonValue>>* CA = nullptr;
			if (L->TryGetArrayField(TEXT("color"), CA) && CA->Num() >= 3) Col = FLinearColor((*CA)[0]->AsNumber(), (*CA)[1]->AsNumber(), (*CA)[2]->AsNumber());
			C->SetMobility(EComponentMobility::Movable);
			C->SetIntensityUnits(ELightUnits::Candelas);
			C->SetIntensity(static_cast<float>(Cd));
			C->SetAttenuationRadius(static_cast<float>(Radius * 100.0));
			C->SetLightColor(Col);
			C->SetCastShadows(false);
			C->SetSourceRadius(200.f);
			UE_LOG(LogLastGod, Log, TEXT("Chapter: fill light at %s, %.0f cd, %.0f m"), *At.ToCompactString(), Cd, Radius);
		}
	Root->TryGetNumberField(TEXT("killY"), KillY);
	// the explore mix this part returns to after a fight
	const TSharedPtr<FJsonObject>* MusicO = nullptr;
	FString HomeMix;
	if (Root->TryGetObjectField(TEXT("music"), MusicO) && (*MusicO)->TryGetStringField(TEXT("mix"), HomeMix))
		if (ULGMusicSubsystem* M = ULGMusicSubsystem::Get(this)) M->SetHomeMix(FName(*HomeMix));
	FString LookFile;
	if (Root->TryGetStringField(TEXT("look"), LookFile))
		if (ULGLookSubsystem* Look = GetWorld()->GetSubsystem<ULGLookSubsystem>()) bOwnLook = Look->Apply(FPaths::ProjectContentDir() / TEXT("Data") / LookFile) > 0;
	// Arin's rim light in the night places only (the Undernight, the Starwound: "a black silhouette"); it cost
	// the render thread everywhere else for nothing
	// (the A/B in a later boss's arena: with the rim light on, median 9.6 fps against 19.4 without it: off; the night
	// looks' lens-riding fill and key are brighter instead)
	if (ALGCharacter* Hero = Arin()) Hero->SetNightRim(false);
	// (story flow, LGCore/LGResume.h: the beat a saved checkpoint opens and the one whose checkpoint places Arin)
	std::vector<LGCore::Resume::FBeat> ResumePlan;
	for (const TSharedPtr<FJsonObject>& Bt : Beats)
	{
		LGCore::Resume::FBeat F;
		double Bx, Bz, Byaw;
		FString SaveAs;
		F.Id = TCHAR_TO_UTF8(*Bt->GetStringField(TEXT("id")));
		F.bCheckpoint = CheckpointOf(Bt, Bx, Bz, Byaw);
		if (Bt->TryGetStringField(TEXT("save"), SaveAs)) F.SaveAs = TCHAR_TO_UTF8(*SaveAs);
		ResumePlan.push_back(F);
	}
	const int32 Start = LGCore::Resume::StartBeat(ResumePlan, TCHAR_TO_UTF8(*Checkpoint));
	UE_LOG(LogLastGod, Log, TEXT("Chapter %d part %s: %d beats, starting at %d (%s)"), Chapter, *Part, Beats.Num(), Start, *Checkpoint);
	// (the look loop starts the bot at a boss): a start beat without a checkpoint of its own puts Arin at the last
	// checkpoint before it
	double X, Z, Yaw;
	if (Start > 0 && !CheckpointOf(Beats[Start], X, Z, Yaw))
		if (const int32 I = LGCore::Resume::PlaceBeat(ResumePlan, Start); I >= 0 && CheckpointOf(Beats[I], X, Z, Yaw))
			{
				if (ALGGameMode* M = GetWorld()->GetAuthGameMode<ALGGameMode>()) M->PlaceArinJs(X, Z, Yaw, false, CheckpointHeight(Beats[I]));
				// and that checkpoint is the one a defeat returns to, with the arenas the beats between it and the
				// start build as a player walks in. The gate's fights start at "mardun", which has no checkpoint: the
				// first defeat went back to the part's first beat, "rim", and the expert, the casual and the kiter
				// fought on a lake with none of the glasswater's 65 props, its heaved ice slabs among them: not the
				// fight a player has
				CheckpointBeat = I;
				CheckpointAt = Js(X, Z);
				CheckpointYaw = static_cast<float>(Yaw);
				for (int32 Between = I; Between < Start; ++Between)
				{
					const TArray<TSharedPtr<FJsonValue>>* SkippedEnter = nullptr;
					if (!Beats[Between]->TryGetArrayField(TEXT("enter"), SkippedEnter)) continue;
					for (const TSharedPtr<FJsonValue>& Act : *SkippedEnter)
					{
						FString SkippedArena;
						if (Act->AsObject().IsValid() && Act->AsObject()->TryGetStringField(TEXT("arena"), SkippedArena)) MakeArena(SkippedArena);
					}
				}
			}
	// finish: and a part's first beat puts Arin on its checkpoint when the engine found no player start for him
	// (the rebuilt Cinderwood's is rejected, "FindPlayerStart: ... NO PLAYERSTART with positive rating": Arin spawned at
	// the world origin, fell below the kill height and died 1.5 s into the chapter's opening scene)
	if (Start == 0 && Beats.IsValidIndex(0) && Num2(Beats[0], TEXT("checkpoint"), X, Z, &Yaw))
		if (ALGGameMode* M = GetWorld()->GetAuthGameMode<ALGGameMode>(); M && Arin() && Arin()->GetActorLocation().Size2D() < 100.f)
			M->PlaceArinJs(X, Z, Yaw, false, CheckpointHeight(Beats[0]));
	StartBeat(Start, Start > 0);
	// the stamp of the part just finished, the gorge's place card (its part's title is on the dawn map), and once
	// for a save from before 1.0.31, "Your progress is kept"
	{
		const int32 From = GArrivedFromPart;
		const FString FromFile = GArrivedFromFile;
		GArrivedFromPart = 0;
		GArrivedFromFile.Reset();
		ULGProgressSubsystem* Progress = GetWorld()->GetSubsystem<ULGProgressSubsystem>();
		const ALGGameMode* PlayMode = GetWorld()->GetAuthGameMode<ALGGameMode>();
		const bool bPlay = !(PlayMode && PlayMode->IsMenuBackdrop());
		if (bPlay && From > 0 && Progress)
		{
			const std::string Stamp = LGCore::Book::PartStamp(From == Chapter ? 0 : From);
			if (!Stamp.empty()) Progress->Toast(UTF8_TO_TCHAR(Stamp.c_str()), ULGProgressSubsystem::Amber, 4.f);
			if (Start == 0 && Part == TEXT("chapter2") && FromFile.Contains(TEXT("dawn")))
				ShowCard(UTF8_TO_TCHAR(LGCore::Book::PlaceOfStart(2, "chapter2").c_str()), FString(), 2.5f, true);
		}
		// (the "new controls" card goes first: the toast waits for it to be answered, LGMenu shows it then)
		if (bPlay && Progress && LGCore::Book::ProgressKeptIn(Chapter))
			if (ULGSaveSubsystem* Save = GetGameInstance()->GetSubsystem<ULGSaveSubsystem>(); Save
				&& LGCore::Book::ProgressKeptWhen(true, LGTouch::NewControlsCardPending(Save->GetSettings())) == LGCore::Book::EToastWhen::Now
				&& Save->TakeProgressKept())
				Progress->Toast(UTF8_TO_TCHAR(LGCore::Book::ProgressKeptToast), ULGProgressSubsystem::Amber, 8.f);
	}
	return true;
}

void ALGChapterDirector::PlaceItems()
{
	const TSharedPtr<FJsonObject>* Items = nullptr;
	if (!Root->TryGetObjectField(TEXT("items"), Items)) return;
	// (props: the log names the part's file; 1.0.48 said "from Gameplay.json" for every part's own items)
	if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>()) P->PlaceFromJson(*Items, *(Part + TEXT(".json")));
	ALGPuzzleActor::PlaceAll(GetWorld(), *Items);
}

static TAutoConsoleVariable<int32> CVarBeatPace(TEXT("lg.BeatPace"), 1, TEXT("1.0.50: a beat's \"pace\" gives its foes turns, its \"then\" brings them in two halves, and HAMMER lights up at a shell (0: 1.0.49)"));

// what a beat still owes, kept here for the one director a map has (another one begins with nothing).
// Later: the second notice of a link that wakes. Two of 6 s stood over each other while three foes came at him: the second waits
// until the first is gone and the fight over
namespace
{
	struct FOwed
	{
		TWeakObjectPtr<const ALGChapterDirector> Of;
		FString Later;
		FLinearColor LaterColor = FLinearColor::White;
		float LaterIn = 0.f;
	};
	FOwed& Owed(const ALGChapterDirector* Of)
	{
		static FOwed O;
		if (O.Of.Get() != Of) { O = FOwed(); O.Of = Of; }
		return O;
	}
	void NoticeLater(const ALGChapterDirector* Of, const TCHAR* Text, const FLinearColor& Color, float After)
	{
		FOwed& O = Owed(Of);
		O.Later = Text;
		O.LaterColor = Color;
		O.LaterIn = After;
	}
}

void ALGChapterDirector::SetObjective(const TSharedPtr<FJsonObject>& From)
{
	const FString Was = ObjectiveFormat;
	From->TryGetStringField(TEXT("objective"), ObjectiveFormat);
	// a new objective is heard (not the chapter's first)
	if (!Was.IsEmpty() && ObjectiveFormat != Was) LGAudio::Event(this, TEXT("ui.objective"), FVector::ZeroVector, 1.f, ObjectiveFormat.Left(40));
}

// ("pace", LGCore/LGBeat.h): so many strike at a time, the others go round him in sight. A beat without one gives the
// foes their own clock back, but only from a beat's pace: the drum yard sets and clears its own
void ALGChapterDirector::SetTurns(const TSharedPtr<FJsonObject>& B)
{
	ULGAttackTokenSubsystem* Foes = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>();
	if (!Foes) return;
	const LGCore::Difficulty::EMode Mode = ULGSaveSubsystem::Difficulty(this);
	const TSharedPtr<FJsonObject>* Pc = nullptr, *Th = nullptr;
	double Strikers = 0.0, Gap = 1.0, Grace = 0.0;
	const bool bPace = LGCore::Beat::Applies(CVarBeatPace.GetValueOnGameThread() != 0, Mode) && B->TryGetObjectField(TEXT("pace"), Pc) && (*Pc)->TryGetNumberField(TEXT("strikers"), Strikers) && Strikers >= 1.0;
	if (bBeatPace) Foes->ClearPace();
	// (part 12: a group's fight without turns of its own has them from the first lost try on: the quiet help's first step)
	const bool bHelpTurns = Sea && !bPace && CVarBeatPace.GetValueOnGameThread() != 0 && LGHelp::TurnsAfter(this);
	bBeatPace = bPace || bHelpTurns;
	if (bHelpTurns)
	{
		const LGCore::Help::FPace Plain, P = LGHelp::Pace(this, Plain.Strikers, Plain.Gap);
		Foes->SetPace(P.Strikers, P.Gap);
	}
	if (!bPace) return;
	(*Pc)->TryGetNumberField(TEXT("gap"), Gap);
	// (the second half has its own grace and its own heal)
	const TSharedPtr<FJsonObject>& Begins = Halves.InSecond() && B->TryGetObjectField(TEXT("then"), Th) ? *Th : *Pc;
	Begins->TryGetNumberField(TEXT("grace"), Grace);
	const LGCore::Help::FPace Own = LGCore::Beat::Own(static_cast<int>(Strikers), static_cast<float>(Gap), Mode);
	const LGCore::Help::FPace P = LGHelp::Pace(this, Own.Strikers, Own.Gap);
	Foes->SetPace(P.Strikers, P.Gap);
	Foes->HoldPace(static_cast<float>(Grace));
	bool bHeal = false;
	ULGHealthComponent* Health = Arin() ? Arin()->GetHealth() : nullptr;
	if (Begins->TryGetBoolField(TEXT("heal"), bHeal) && bHeal && Health && !Health->IsDead())
	{
		const float Was = Health->GetHealth();
		Health->Heal(LGCore::Beat::Healed(LGHelp::For(this), Was, Health->GetMaxHealth()) - Was);
	}
	UE_LOG(LogLastGod, Log, TEXT("Chapter: %s%s: %d strike at a time, %.2f s apart, the first after %.1f s; his health %.0f"), *BeatId, Halves.InSecond() ? TEXT(" (second half)") : TEXT(""), P.Strikers, P.Gap, Grace, Health ? Health->GetHealth() : 0.f);
}

// the first half of a beat in two is down (never in a QA tour, which holds its beats and clears their foes itself)
bool ALGChapterDirector::FirstHalfDown() const
{
	bool bKill = false;
	return Halves.Waits() && CutsceneLeft <= 0.f && BeatTime > 0.5f && PendingSpawns.IsEmpty() && Until.IsValid() && Until->TryGetBoolField(TEXT("kill"), bKill) && bKill && Alive().IsEmpty()
		&& !LGStoryTour::HoldsBeats() && !LGLookTour::HoldsBeats() && !LGCameraQA::Active();
}

void ALGChapterDirector::BringSecondHalf()
{
	const TSharedPtr<FJsonObject>& B = Beats[Index];
	const TSharedPtr<FJsonObject>* Th = nullptr;
	Halves.FirstDown();
	if (!B->TryGetObjectField(TEXT("then"), Th)) return;
	UE_LOG(LogLastGod, Log, TEXT("Chapter: %s: the first half is down after %.1f s, the second comes"), *BeatId, BeatTime);
	SetObjective(*Th);
	SetTurns(B);
	const TArray<TSharedPtr<FJsonValue>>* Spawns = nullptr;
	if ((*Th)->TryGetArrayField(TEXT("spawn"), Spawns))
	{
		// (never on top of him: LGCore::Beat::ComeAt)
		std::vector<LGCore::Beat::FMark> Marks, Rest;
		const auto MarksOf = [](const TArray<TSharedPtr<FJsonValue>>& From, std::vector<LGCore::Beat::FMark>& To)
		{
			for (const TSharedPtr<FJsonValue>& V : From) { double X = 0.0, Z = 0.0; Num2(V->AsObject(), TEXT("at"), X, Z); To.push_back({ X, Z }); }
		};
		MarksOf(*Spawns, Marks);
		const TArray<TSharedPtr<FJsonValue>>* Enter = nullptr, *First = nullptr;
		if (B->TryGetArrayField(TEXT("enter"), Enter))
			for (const TSharedPtr<FJsonValue>& V : *Enter)
				if (V->AsObject().IsValid() && V->AsObject()->TryGetArrayField(TEXT("spawn"), First)) MarksOf(*First, Rest);
		const FVector At = Arin() ? Arin()->GetActorLocation() : FVector::ZeroVector;
		const std::vector<LGCore::Beat::FMark> Come = LGCore::Beat::ComeAt(Marks, Rest, { At.Y / 100.0, -At.X / 100.0 });
		TArray<TSharedPtr<FJsonValue>> Wave2;
		for (int32 I = 0; I < Spawns->Num(); ++I)
		{
			const TSharedPtr<FJsonObject> O = MakeShared<FJsonObject>(*(*Spawns)[I]->AsObject());
			O->SetArrayField(TEXT("at"), { MakeShared<FJsonValueNumber>(Come[I].X), MakeShared<FJsonValueNumber>(Come[I].Z) });
			Wave2.Add(MakeShared<FJsonValueObject>(O));
		}
		SpawnWave(Wave2);
	}
	LGEventsRuntime::MomentReached(Chapter, BeatId + TEXT("_half"));
}

void ALGChapterDirector::StartBeat(int32 NewIndex, bool bFromCheckpoint)
{
	Index = NewIndex;
	bBeatFromCheckpoint = bFromCheckpoint;
	AfterSceneSpawns.Reset();
	BeatTime = 0.f;
	KillClearFor = 0.f;
	bFightToastSaid = false;
	FoeNet.Reset();
	NetDue.Reset();
	bInteracted = false;
	WorkLeft = 0.f;
	if (!Beats.IsValidIndex(Index))
	{
		bFinished = true;
		return;
	}
	const TSharedPtr<FJsonObject>& B = Beats[Index];
	BeatId = B->GetStringField(TEXT("id"));
	const TSharedPtr<FJsonObject>* U = nullptr;
	Until = B->TryGetObjectField(TEXT("until"), U) ? *U : nullptr;
	if (Sea) Sea->OnBeat(Index, bFromCheckpoint);
	// ("then"): a group in two halves; a first half won before a defeat stays won
	const TSharedPtr<FJsonObject>* Then = nullptr;
	const bool bThen = B->TryGetObjectField(TEXT("then"), Then);
	const LGCore::Beat::EWave Comes = Halves.Begin(TCHAR_TO_UTF8(*BeatId), bThen, LGCore::Beat::Applies(CVarBeatPace.GetValueOnGameThread() != 0, ULGSaveSubsystem::Difficulty(this)), bFromCheckpoint);
	SetObjective(Comes == LGCore::Beat::EWave::Second ? *Then : B);
	SetTurns(B);
	{
		// ("peace": true): a beat among people, with nobody to fight: his blades are put away and he stands at his ease, as at the
		// sthan (ALGCharacter::SetHolyHands: the first button that wants them has them back in his hands). He stood in his fighter's
		// crouch, the blade glowing, among the old people on their chairs right after "(line)" (part 13, 96 and 106). Said anew at
		// each beat, off and on: a scene that ends gives him the blades back. The hammer, if he has it out, goes away as for a chain move
		bool bPeaceNow = false;
		B->TryGetBoolField(TEXT("peace"), bPeaceNow);
		if (ALGCharacter* Hero = bPeace || bPeaceNow ? Arin() : nullptr)
		{
			Hero->SetHolyHands(false);
			if (bPeaceNow && ALGCharacter::HolyHandsOn())
			{
				if (Hero->IsHammerOut()) Hero->HammerYieldsTo(TEXT("IA_Use"), true);
				Hero->SetHolyHands(true);
			}
		}
		bPeace = bPeaceNow;
	}
	LanternsNeed = 0;
	if (Until.IsValid()) Until->TryGetNumberField(TEXT("lanterns"), LanternsNeed);
	{
		double Lim = 0.0;
		BeatLimit = B->TryGetNumberField(TEXT("limit"), Lim) ? static_cast<float>(Lim) : 0.f;
		if (Sea && BeatLimit > 0.f) BeatLimit += LGHelp::LimitMore(this);
		FailLine = B->HasField(TEXT("fail")) ? B->GetStringField(TEXT("fail")) : FString();
		bLimitFailed = false;
		const TArray<TSharedPtr<FJsonValue>>* H = nullptr;
		Hints = B->TryGetArrayField(TEXT("hints"), H) ? *H : TArray<TSharedPtr<FJsonValue>>();
		HintsSaid = 0;
	}
	FString P;
	Prompt = Until.IsValid() && Until->TryGetStringField(TEXT("prompt"), P) ? FText::FromString(P) : FText::GetEmpty();
	double X, Z, Yaw;
	if (CheckpointOf(B, X, Z, Yaw))
	{
		CheckpointBeat = Index;
		CheckpointAt = Js(X, Z);
		CheckpointYaw = static_cast<float>(Yaw);
		if (ULGSaveSubsystem* S = GetGameInstance()->GetSubsystem<ULGSaveSubsystem>())
			S->Checkpoint(Chapter, BeatId, GetWorld()->GetSubsystem<ULGProgressSubsystem>());
		// (on the mark's own height when its data says one, CheckpointHeight)
		if (bFromCheckpoint)
		{
			// (a checkpoint inside a place the beat puts up itself (the Drumback's sand yard, far off the map's
			// ground): its arena up first, so he lands on its floor and not in the empty air where it will stand)
			const TArray<TSharedPtr<FJsonValue>>* Pre = nullptr;
			if (B->TryGetArrayField(TEXT("enter"), Pre))
				for (const TSharedPtr<FJsonValue>& V : *Pre)
					if (const TSharedPtr<FJsonObject>* O = nullptr; V->TryGetObject(O) && O)
					{
						// (part 13: "scenery": "hide" hides every arena that already stands and is not the kept one, for good: what the
						// list puts up after it waits for its turn there, or a Continue would never show it)
						if ((*O)->HasField(TEXT("scenery"))) break;
						if (FString K; (*O)->TryGetStringField(TEXT("arena"), K)) MakeArena(K);
					}
			if (ALGGameMode* M = GetWorld()->GetAuthGameMode<ALGGameMode>()) M->PlaceArinJs(X, Z, Yaw, false, CheckpointHeight(B));
		}
	}
	// now it reloads at drum_back, the walk down from the lane's top
	if (FString SaveAs; B->TryGetStringField(TEXT("save"), SaveAs) && !SaveAs.IsEmpty())
		if (ULGSaveSubsystem* S = GetGameInstance()->GetSubsystem<ULGSaveSubsystem>())
		{
			S->Checkpoint(Chapter, SaveAs, GetWorld()->GetSubsystem<ULGProgressSubsystem>());
			UE_LOG(LogLastGod, Log, TEXT("Chapter: beat %s saves the checkpoint %s"), *BeatId, *SaveAs);
		}
	const TArray<TSharedPtr<FJsonValue>>* Enter = nullptr;
	// QA (LGStoryTour: the scene gate's start tour, -devSceneYawRandom): a scene's trigger finds Arin turned a random way,
	// as a player who looked back would leave him
	if (B->TryGetArrayField(TEXT("enter"), Enter))
	{
		if (LGStoryTour::RandomYaw())
			for (const TSharedPtr<FJsonValue>& V : *Enter)
				if (V->AsObject().IsValid() && V->AsObject()->HasField(TEXT("sequence")))
				{
					if (ALGCharacter* Hero = Arin()) { const float TurnYaw = Hero->GetActorRotation().Yaw + LGStoryTour::NextYaw(); Hero->SetActorRotation(FRotator(0.f, TurnYaw, 0.f)); if (AController* Ctl = Hero->GetController()) Ctl->SetControlRotation(FRotator(-6.f, TurnYaw, 0.f)); }
					break;
				}
		bHoldSpawns = Comes == LGCore::Beat::EWave::Second;
		RunActions(Enter);
		bHoldSpawns = false;
	}
	if (const TArray<TSharedPtr<FJsonValue>>* More = nullptr; bThen && Comes != LGCore::Beat::EWave::First && (*Then)->TryGetArrayField(TEXT("spawn"), More)) SpawnWave(*More);
	UE_LOG(LogLastGod, Log, TEXT("Chapter beat %d/%d: %s"), Index + 1, Beats.Num(), *BeatId);
}

void ALGChapterDirector::Next()
{
	// (QA, LGStoryTour: the start tour starts each scene itself; no beat runs on into the next, or travels)
	if (LGStoryTour::HoldsBeats()) return;
	if (LGLookTour::HoldsBeats()) return;
	// (QA, LGCameraQA.h: the camera, air pose and solid sweep tours hold them too)
	if (LGCameraQA::Active()) return;
	// the drake fight's beat over: the fight goes, giving back Arin (set down past the yard) and the map
	if (ALGDrakeFight* Df = DrakeFight.Get(); Df && Until.IsValid() && Until->HasField(TEXT("drake"))) { Df->Destroy(); DrakeFight.Reset(); }
	bool bBossDown = false;
	if (Beats.IsValidIndex(Index))
	{
		// the fight is won, both its halves: its defeats are forgotten (LGHelpRuntime.h)
		for (const bool bSecond : { false, true }) LGHelp::Won(LGHelp::Place(Chapter, BeatId, bSecond));
		// the boss is down, so his fight is over: whoever he called falls with him (they could have killed Arin after
		// he had won, and stood in the scene after it), and advice for the fight still waiting is not given
		if (Until.IsValid() && Until->TryGetBoolField(TEXT("boss"), bBossDown) && bBossDown)
		{
			PendingSpawns.Reset();
			for (const TWeakObjectPtr<ALGEnemy>& E : Alive()) if (E.IsValid()) E->FallWithBoss();
			if (Queue.Num() && Beats.IsValidIndex(Index + 1) && OpensOnScene(Beats[Index + 1]))
			{
				UE_LOG(LogLastGod, Log, TEXT("Chapter: the boss of %s is down, %d line(s) of the fight not said"), *BeatId, Queue.Num());
				Queue.Reset();
			}
		}
		ExitSaid = 0;
		const TArray<TSharedPtr<FJsonValue>>* Exit = nullptr;
		if (Beats[Index]->TryGetArrayField(TEXT("exit"), Exit)) RunActions(Exit);
	}
	if (bFinished) return; // an exit action may have travelled
	// a scene an exit started plays out before a next beat that opens on a scene of its own (Tick starts that beat once
	// the scene is over or skipped), and so do the lines an exit says and a boss's fall (LGCore/LGBeatHold.h)
	if (Beats.IsValidIndex(Index + 1) && LGCore::BeatHold::Holds(OpensOnScene(Beats[Index + 1]), CutsceneLeft > 0.f, ExitSaid > 0, bBossDown))
	{
		HoldNext(bBossDown);
		return;
	}
	StartBeat(Index + 1, false);
}

// the next beat waits (Tick starts it, or Respawn if he falls meanwhile)
void ALGChapterDirector::HoldNext(bool bBossDown)
{
	bNextAfterScene = true;
	bHeldBoss = bBossDown;
	HeldFor = 0.f;
	Prompt = FText::GetEmpty();
	const TSharedPtr<FJsonObject>& NextBeat = Beats[Index + 1];
	const FString NextId = NextBeat->GetStringField(TEXT("id"));
	UE_LOG(LogLastGod, Log, TEXT("Chapter: beat %s waits for %s (it opens on its own scene)"), *NextId,
		CutsceneLeft > 0.f ? *(CutName + TEXT(" to end")) : bBossDown ? TEXT("the boss's fall and the last line") : TEXT("the last line"));
	if (const ALGCharacter* Hero = Arin(); Hero && Hero->GetHealth() && !bHeldFloor)
	{
		bHeldFloor = true;
		FloorBefore = Hero->GetHealth()->GetFloor();
		Hero->GetHealth()->SetFloor(FMath::Max(1.f, FloorBefore));
	}
	// (the boss beaten is saved as beaten: the game closed in these seconds, or in the scene after them, opens at that scene and
	// not at his fight; LGCore::Resume puts Arin on the arena's mark for a beat with no checkpoint of its own)
	double X, Z, Yaw;
	if (LGCore::BeatHold::SavesNext(bBossDown, true, CheckpointOf(NextBeat, X, Z, Yaw)))
		if (ULGSaveSubsystem* S = GetGameInstance()->GetSubsystem<ULGSaveSubsystem>())
			S->Checkpoint(Chapter, NextId, GetWorld()->GetSubsystem<ULGProgressSubsystem>());
}

void ALGChapterDirector::EndHold()
{
	bNextAfterScene = bHeldBoss = false;
	HeldFor = 0.f;
	if (bHeldFloor)
		if (const ALGCharacter* Hero = Arin(); Hero && Hero->GetHealth()) Hero->GetHealth()->SetFloor(FloorBefore);
	bHeldFloor = false;
}

bool ALGChapterDirector::OpensOnScene(const TSharedPtr<FJsonObject>& B)
{
	const TArray<TSharedPtr<FJsonValue>>* Enter = nullptr;
	if (B.IsValid() && B->TryGetArrayField(TEXT("enter"), Enter))
		for (const TSharedPtr<FJsonValue>& V : *Enter)
			if (V.IsValid() && V->AsObject().IsValid() && V->AsObject()->HasField(TEXT("sequence"))) return true;
	return false;
}

void ALGChapterDirector::RunActions(const TArray<TSharedPtr<FJsonValue>>* Actions)
{
	if (!Actions) return;
	// (LGCore::Stage: a "place" earlier in these actions gave Arin the data's own yaw)
	bPlacedInActions = false;
	for (const TSharedPtr<FJsonValue>& V : *Actions)
		if (const TSharedPtr<FJsonObject> A = V->AsObject()) RunAction(A);
}

void ALGChapterDirector::RunAction(const TSharedPtr<FJsonObject>& A)
{
	ALGGameMode* Mode = GetWorld()->GetAuthGameMode<ALGGameMode>();
	ALGCharacter* Hero = Arin();
	ULGSaveSubsystem* Save = GetGameInstance()->GetSubsystem<ULGSaveSubsystem>();
	ULGProgressSubsystem* Progress = GetWorld()->GetSubsystem<ULGProgressSubsystem>();
	FString ArenaKey;
	if (Sea) Sea->RunAction(A);
	if (A->TryGetStringField(TEXT("arena"), ArenaKey)) MakeArena(ArenaKey);
	if (A->TryGetStringField(TEXT("clearArena"), ArenaKey)) ClearArena(ArenaKey);
	// (c11-21): the gate shuts
	if (bool bSeal = false; A->TryGetBoolField(TEXT("gateSeal"), bSeal) && bSeal)
		if (ALGGameMode* M = GetWorld()->GetAuthGameMode<ALGGameMode>())
		{
			double After = 0.0, Grow = 0.0;
			A->TryGetNumberField(TEXT("after"), After);
			A->TryGetNumberField(TEXT("grow"), Grow);
			if (ALGThornSeal* W = M->RaiseGateSeal(Grow > 0.0); W && Grow > 0.0)
			{
				GrowSeal = W;
				GrowIn = FMath::Max(0.01f, static_cast<float>(After));
				GrowFor = static_cast<float>(Grow);
			}
		}
	// the map's scenery off while the Drumback's sand yard stands far from the village, and back after
	{
		FString Scenery;
		if (A->TryGetStringField(TEXT("scenery"), Scenery))
		{
			bool bSky = false, bBack = false;
			FString Dust, Keep;
			A->TryGetBoolField(TEXT("sky"), bSky);
			A->TryGetBoolField(TEXT("back"), bBack);
			A->TryGetStringField(TEXT("dust"), Dust);
			A->TryGetStringField(TEXT("keep"), Keep);
			if (const TArray<TSharedPtr<FJsonValue>>* Home = nullptr; Scenery == TEXT("hide") && A->TryGetArrayField(TEXT("home"), Home) && Home->Num() >= 2)
			{
				for (int32 I = 0; I < 3; ++I) SceneryHome[I] = Home->IsValidIndex(I) ? (*Home)[I]->AsNumber() : 0.0;
				bSceneryHasHome = true;
			}
			HideScenery(Scenery == TEXT("hide"), bSky, Dust, bBack, Keep);
		}
	}
	// v2 Drumback ("dustFade": {"hold": s, "in": s, "rgb": [r, g, b]}): the swap to the yard and back under a cloud of
	// sand, as the film's: the view the sand's colour at once (the scenery's hide or show runs under it), held, then
	// cleared over "in", a plume at Arin's feet
	if (const TSharedPtr<FJsonObject>* Df = nullptr; A->TryGetObjectField(TEXT("dustFade"), Df) && Df)
	{
		double Hold = 0.35, InSecs = 0.7;
		(*Df)->TryGetNumberField(TEXT("hold"), Hold);
		(*Df)->TryGetNumberField(TEXT("in"), InSecs);
		if (const TArray<TSharedPtr<FJsonValue>>* Rgb = nullptr; (*Df)->TryGetArrayField(TEXT("rgb"), Rgb) && Rgb->Num() == 3)
			DustFadeColor = FLinearColor((*Rgb)[0]->AsNumber(), (*Rgb)[1]->AsNumber(), (*Rgb)[2]->AsNumber());
		DustFadeHold = FMath::Max(0.f, static_cast<float>(Hold));
		DustFadeIn = FMath::Clamp(static_cast<float>(InSecs), 0.1f, 3.f);
		// (show-1219: a start or a retry at the beat's own checkpoint is no swap out of the village: it opened on a blank
		// sand-coloured frame. The cloud is the walk-in's only)
		if (bBeatFromCheckpoint) { DustFadeHold = -1.f; UE_LOG(LogLastGod, Log, TEXT("Chapter: dust fade skipped (the beat starts at its checkpoint)")); }
		else if (APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager) PC->PlayerCameraManager->SetManualCameraFade(1.f, DustFadeColor, false);
		UE_LOG(LogLastGod, Log, TEXT("Chapter: dust fade (hold %.2f s, in %.2f s)"), DustFadeHold, DustFadeIn);
	}
	// ("caption": the place's name card, as a chapter's place card)
	if (FString Caption; A->TryGetStringField(TEXT("caption"), Caption) && !ShownCaptions.Contains(Caption)) { ShownCaptions.Add(Caption); ShowCard(Caption, FString(), 2.6f, true); }
	bool bDrowned = false;
	if (A->TryGetBoolField(TEXT("drowned"), bDrowned) && bDrowned)
		for (const TObjectPtr<ALGEnemy>& E : Wave)
			if (IsValid(E) && E->IsBoss() && E->IsDead())
			{
				DrownedBody = E.Get();
				DrownedAt = E->GetActorLocation();
				bHaveDrownedAt = true;
				DrownedT = 0.f;
				if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>())
				{
					FX->Spawn(TEXT("mardunWave"), DrownedAt, FRotator::ZeroRotator, 1.f, 1.2f);
					FX->Spawn(TEXT("mardunMist"), DrownedAt, FRotator::ZeroRotator, 1.f, 2.f);
				}
				UE_LOG(LogLastGod, Log, TEXT("Chapter: %s drowns at %s"), *E->GetName(), *DrownedAt.ToCompactString());
				break;
			}
	const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
	FString S;
	// a beat's
	// spoken line heard before a respawn is not said again when the retry plays its beat over (as SeenCuts for its scenes)
	if (A->TryGetArrayField(TEXT("say"), Arr))
	{
		TArray<TSharedPtr<FJsonValue>> Fresh;
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TArray<TSharedPtr<FJsonValue>>* L = nullptr;
			if (!V.IsValid() || !V->TryGetArray(L) || L->Num() < 2) { Fresh.Add(V); continue; }
			// (c11-20: the dead do not speak: a line of the Raincaller Captain's, killed before the phase that says it)
			const FString Who = (*L)[0]->AsString();
			if (!Who.IsEmpty() && Wave.ContainsByPredicate([&Who](const TObjectPtr<ALGEnemy>& E) { return IsValid(E) && E->bLastSceneOverride && E->IsDead() && E->NameOverride.ToString() == Who; })) continue;
			const FString Key = L->Num() > 2 && !(*L)[2]->AsString().IsEmpty() ? (*L)[2]->AsString() : (*L)[1]->AsString();
			const int32* Said = SaidLines.Find(Key);
			if (LGUE3::On() && Said && *Said < Respawns)
			{
				++RetrySkips;
				UE_LOG(LogLastGod, Log, TEXT("Chapter: %s said already, kept quiet on the retry"), *Key);
				continue;
			}
			if (!Said) SaidLines.Add(Key, Respawns);
			Fresh.Add(V);
		}
		Say(Fresh);
	}
	// the score's cue for this moment (before a sequence in the same action list starts)
	if (A->TryGetStringField(TEXT("music"), S))
		if (ULGMusicSubsystem* M = ULGMusicSubsystem::Get(this))
		{
			FString MixName;
			double At = 0.0, Fade = 0.0;
			A->TryGetStringField(TEXT("mix"), MixName);
			A->TryGetNumberField(TEXT("at"), At);
			A->TryGetNumberField(TEXT("fade"), Fade);
			M->DataEvent(S, MixName.IsEmpty() ? NAME_None : FName(*MixName), static_cast<float>(S == TEXT("silence") ? Fade : At), static_cast<float>(Fade));
		}
	if (A->HasField(TEXT("sequence"))) PlaySequence(A);
	if (!bHoldSpawns && A->TryGetArrayField(TEXT("spawn"), Arr))
	{
		// The Captain's scene double owns the shot. A combat pawn spawned
		// behind the lens would freeze in its initial pose for the whole cut.
		bool bAfterScene = false;
		if (InCutscene() && A->TryGetBoolField(TEXT("afterScene"), bAfterScene) && bAfterScene)
			AfterSceneSpawns.Append(*Arr);
		else SpawnWave(*Arr);
	}
	// the Drumback (Book Two Chapter I): the war-buffalo, its drummer, the stake-gate; its beat ends when it is done
	if (const TSharedPtr<FJsonObject>* DbCfg = nullptr; A->TryGetObjectField(TEXT("drumback"), DbCfg) && DbCfg)
	{
		if (ALGDrumback* Db = Drumback.Get()) Db->Destroy();
		RecallDrumback();
		Drumback = ALGDrumback::Spawn(GetWorld(), *DbCfg, this);
	}
	// ("drumbackLeave": {"at": [x, z], "to": [x, z], "after": s}): the beast let go after the fight (drum_free): it
	// stands at "at" (set there under the scene's first cut), then walks off toward "to" and is gone when it gets there
	if (const TSharedPtr<FJsonObject>* Lv = nullptr; A->TryGetObjectField(TEXT("drumbackLeave"), Lv) && Lv)
	{
		bDrumbackResume = false; // (the fight is won: a later restart is never back in its saddle)
		DrumbackDefeats = 0;
		if (ALGDrumback* Db = Drumback.Get())
		{
			const TArray<TSharedPtr<FJsonValue>>* AtA = nullptr, *ToA = nullptr;
			double After = 0.0;
			(*Lv)->TryGetNumberField(TEXT("after"), After);
			if ((*Lv)->TryGetArrayField(TEXT("at"), AtA) && AtA->Num() >= 2 && (*Lv)->TryGetArrayField(TEXT("to"), ToA) && ToA->Num() >= 2)
				Db->Leave(Js((*AtA)[0]->AsNumber(), (*AtA)[1]->AsNumber()), Js((*ToA)[0]->AsNumber(), (*ToA)[1]->AsNumber()), static_cast<float>(After));
		}
	}
	// and taken away with its yard when the beat is over ("drumbackGone")
	if (bool bGone = false; A->TryGetBoolField(TEXT("drumbackGone"), bGone) && bGone)
	{
		if (ALGDrumback* Db = Drumback.Get()) { Db->Destroy(); Drumback.Reset(); }
		ReleaseDrumbackAssets();
	}
	// Chapter IV's drake fight on the old eyrie shelf; its beat ends when the drake has flown
	if (const TSharedPtr<FJsonObject>* DrakeCfg = nullptr; A->TryGetObjectField(TEXT("drake"), DrakeCfg) && DrakeCfg)
	{
		if (ALGDrakeFight* Old = DrakeFight.Get()) Old->Destroy();
		DrakeFight = ALGDrakeFight::Spawn(GetWorld(), *DrakeCfg);
	}
	// Book Two Chapter I: the links on the stone (the hatchet until "unlock": "tethers")
	if (A->TryGetStringField(TEXT("lock"), S) && S == TEXT("tethers") && Hero) Hero->LockTethers();
	if (A->TryGetStringField(TEXT("unlock"), S))
	{
		if (S == TEXT("tethers") && Hero) { Hero->UnlockTethers(); Hero->UnlockFire(); }
		if (S == TEXT("undertow") && Save) Save->bUndertow = true;
		if (S == TEXT("hearthbrand") && Save) Save->bHearthbrand = true;
		if (S == TEXT("galehook") && Save) Save->bGalehook = true;
		// Hourchain, Gloamstep, Soulhook and Kinfire do nothing in play yet: the toasts count the links and promise no
		// power
		if (Progress && (S == TEXT("soulhook") || S == TEXT("kinfire") || S == TEXT("lastlight")))
			Progress->Toast(S == TEXT("soulhook") ? TEXT("The sixth link of the chain wakes")
				: S == TEXT("kinfire") ? TEXT("The seventh link wakes. The chain is whole")
				: TEXT("Last Light: the ember, spent in one breath"), ULGProgressSubsystem::Ember, 6.f);
		else if (Progress && S == TEXT("gloamstep"))
			Progress->Toast(TEXT("The fifth link of the chain wakes"), ULGProgressSubsystem::Ember, 6.f);
		else if (Progress && S == TEXT("hourchain"))
			Progress->Toast(TEXT("The fourth link of the chain wakes"), ULGProgressSubsystem::Amber, 6.f);
		// (two short lines each: a toast is one line, and these ran off both sides of a 4:3 iPad and an unfolded phone,
		// Tests/toast_width_test.py)
		else if (Progress && S == TEXT("galehook"))
		{
			Progress->Toast(TEXT("Galehook wakes: Tether Pull (E) on a far foe hauls you to it on the wind"), ULGProgressSubsystem::FrostBlue, 6.f);
			NoticeLater(this, TEXT("If it flies, you go up with it"), ULGProgressSubsystem::FrostBlue, 6.f);
		}
		else if (Progress && S != TEXT("tethers"))
		{
			const bool bUndertow = S == TEXT("undertow");
			Progress->Toast(bUndertow ? TEXT("Undertow wakes: Tether Pull (E) drags the heavy, rips shields away") : TEXT("Hearthbrand wakes: brand hits leave burning marks"), ULGProgressSubsystem::Ember, 6.f);
			if (bUndertow) NoticeLater(this, TEXT("The heavy slam leaves a sinking pool"), ULGProgressSubsystem::Ember, 6.f);
			// (Hearthbrand wakes with nobody about and one step before the part's last scenes: a later notice would never be read)
			else Progress->Toast(TEXT("Ember Surge (F) sets them all off"), ULGProgressSubsystem::Ember, 6.f);
		}
	}
	if (A->TryGetStringField(TEXT("open"), S))
	{
		Opened.Add(FName(*S));
		for (TActorIterator<ALGPuzzleActor> It(GetWorld()); It; ++It)
			if (It->Id == FName(*S)) It->Open();
	}
	if (A->TryGetStringField(TEXT("toast"), S) && Progress) Progress->Toast(S, ULGProgressSubsystem::Amber, 4.f);
	if (A->TryGetStringField(TEXT("title"), S))
	{
		// the full chapter card only where a Book chapter begins (I, IV, VII, X); a place card at the other parts
		FString Sub;
		A->TryGetStringField(TEXT("sub"), Sub);
		double IntroSeconds = 0.0;
		if (A->TryGetNumberField(TEXT("introSeconds"), IntroSeconds))
		{
			if (InCutscene())
			{
				ShowCard(S, Sub, static_cast<float>(IntroSeconds), false);
				bIntroTitle = true;
			}
			return;
		}
		const LGCore::Book::Card C = LGCore::Book::CardFor(Chapter, TCHAR_TO_UTF8(*Part), TCHAR_TO_UTF8(*S), TCHAR_TO_UTF8(*Sub));
		ShowCard(UTF8_TO_TCHAR(C.Title.c_str()), UTF8_TO_TCHAR(C.Sub.c_str()), C.Seconds, C.Kind == LGCore::Book::ECard::Place);
	}
	if (A->TryGetStringField(TEXT("look"), S))
		if (ULGLookSubsystem* Look = GetWorld()->GetSubsystem<ULGLookSubsystem>()) Look->Apply(FPaths::ProjectContentDir() / TEXT("Data") / S);
	double X, Z, Yaw;
	if (Num2(A, TEXT("place"), X, Z, &Yaw) && Mode)
	{
		// a scene plays where Arin
		// stands; how far its place moves him, and the data's reason for a longer move ("why"), for the scene gate
		FString Why;
		A->TryGetStringField(TEXT("why"), Why);
		if (Hero) UE_LOG(LogLastGod, Log, TEXT("Chapter: place moves Arin %.1f m to JS (%.1f, %.1f)%s%s"), FVector::Dist2D(Hero->GetActorLocation(), LG::FromJs(X, 0.0, Z)) / 100.f, X, Z, Why.IsEmpty() ? TEXT("") : TEXT(": "), *Why);
		Mode->PlaceArinJs(X, Z, Yaw, true);
		bPlacedInActions = true;
	}
	// (LGCore::Stage): people who wait in play for Arin to come to them (Saska at her hut's door)
	// 1.0.50 ("saved"): people of an earlier beat who still stand round this save point. Only a Continue puts them up: who walks
	// in, or falls and gets up here, has them round him already, and a second call would make their bodies anew before his eyes
	if (!A->HasField(TEXT("saved")) || (bBeatFromCheckpoint && Respawns == 0))
		if (LGUE3::On() && !A->HasField(TEXT("sequence")) && A->TryGetArrayField(TEXT("wait"), Arr)) SpawnPeople(*Arr, true);
	if (A->HasField(TEXT("heal")) && Hero) Hero->GetHealth()->ResetHealth();
	const TSharedPtr<FJsonObject>* Travel = nullptr;
	// (QA: a look at a part's last scene does not leave the part)
	if (!LGLookTour::HoldsBeats() && A->TryGetObjectField(TEXT("travel"), Travel) && Save)
	{
		bFinished = true;
		FString Cp;
		(*Travel)->TryGetStringField(TEXT("checkpoint"), Cp);
		const int32 Ch = static_cast<int32>((*Travel)->GetNumberField(TEXT("chapter")));
		Save->Checkpoint(Ch, Cp, Progress);
		TravelChapter = Ch;
		TravelCheckpoint = Cp;
		// the end of a Book chapter (VI, IX) holds its complete card for a moment before the map changes
		const LGCore::Book::Card Done = LGCore::Book::CompleteCard(Ch != Chapter ? Chapter : 0, Save->PlaySeconds);
		const bool bChapterEnd = Done.Kind != LGCore::Book::ECard::Keep;
		if (bChapterEnd) ShowCard(UTF8_TO_TCHAR(Done.Title.c_str()), UTF8_TO_TCHAR(Done.Sub.c_str()) + ALGChapterPuzzle::CardSuffix(this, Chapter), 4.5f, false);
		// the last foes killed get 2.5 s to finish falling before the map changes
		float Wait = 0.f;
		for (TActorIterator<ALGEnemy> It(GetWorld()); It; ++It)
			if (It->IsDead() && !It->IsHidden()) Wait = FMath::Max(Wait, 2.5f - It->GetDeathTime());
		if (bChapterEnd) Wait = FMath::Max(Wait, 4.f);
		if (Wait > 0.05f)
		{
			TravelLeft = FMath::Min(Wait, bChapterEnd ? 4.f : 2.5f);
			UE_LOG(LogLastGod, Log, TEXT("Chapter travel to %d '%s' in %.2f s (a corpse is still falling)"), Ch, *Cp, TravelLeft);
		}
		else this->Travel();
	}
	if (!LGLookTour::HoldsBeats() && A->HasField(TEXT("end")) && Mode)
	{
		// Chapter One ends here (III): its complete card over the closing
		const ULGSaveSubsystem* EndSave = GetGameInstance()->GetSubsystem<ULGSaveSubsystem>();
		const LGCore::Book::Card Done = LGCore::Book::CompleteCard(Chapter, EndSave ? EndSave->PlaySeconds : 0.f);
		// (and its puzzles and secrets, "Puzzles 3/4 · Secrets 1/3")
		if (Done.Kind != LGCore::Book::ECard::Keep) ShowCard(UTF8_TO_TCHAR(Done.Title.c_str()), UTF8_TO_TCHAR(Done.Sub.c_str()) + ALGChapterPuzzle::CardSuffix(this, Chapter), 6.f, false);
		Mode->OnPartEnd();
		// a Book Two chapter keeps its own place (Book One's ending is untouched)
		if (LGCore::IsBookTwo(Chapter)) { if (ULGSaveSubsystem* Sv = GetGameInstance()->GetSubsystem<ULGSaveSubsystem>()) Sv->Checkpoint(Chapter, TEXT("complete"), GetWorld()->GetSubsystem<ULGProgressSubsystem>()); Mode->EndBookTwoChapter(); }
		else Mode->EndPart1();
	}
}

int32 ALGChapterDirector::BeatIndexOf(const FString& Id) const
{
	for (int32 I = 0; I < Beats.Num(); ++I)
		if (Beats[I]->GetStringField(TEXT("id")) == Id) return I;
	return -1;
}

void ALGChapterDirector::Travel()
{
	TravelLeft = -1.f;
	NoteArrival(Chapter, Part);
	if (ALGGameMode* Mode = GetWorld()->GetAuthGameMode<ALGGameMode>())
	{
		Mode->OnPartEnd();
		// into a later part, the next part's card first (its Continue opens the part; the checkpoint is saved)
		if (TravelChapter != Chapter && Mode->OpenNextPartCard(Chapter, TravelChapter, TravelCheckpoint)) return;
	}
	if (ULGSaveSubsystem* Save = GetGameInstance()->GetSubsystem<ULGSaveSubsystem>()) Save->OpenChapter(this, TravelChapter, TravelCheckpoint);
}

void ALGChapterDirector::Say(const TArray<TSharedPtr<FJsonValue>>& Lines)
{
	for (const TSharedPtr<FJsonValue>& V : Lines)
	{
		const TArray<TSharedPtr<FJsonValue>>& L = V->AsArray();
		if (L.Num() < 2) continue;
		FLGLine N;
		N.Speaker = L[0]->AsString();
		N.Text = L[1]->AsString();
		if (L.Num() > 2) N.Voice = L[2]->AsString();
		N.Seconds = ReadSeconds(N.Text);
		Queue.Add(N);
		++ExitSaid;
	}
}

bool ALGChapterDirector::SayLinesOnce(const FString& Key, const TArray<TSharedPtr<FJsonValue>>& Lines)
{
	if (Key.IsEmpty() || SaidOnce.Contains(Key) || Lines.Num() == 0) return false;
	SaidOnce.Add(Key);
	const int32 From = Queue.Num();
	Say(Lines);
	// each queued line knows its bark, so a retry that drops it unqueued gives the bark back, Respawn
	for (int32 I = From; I < Queue.Num(); ++I) Queue[I].OnceKey = Key;
	UE_LOG(LogLastGod, Log, TEXT("Chapter: bark %s (%d line(s))"), *Key, Lines.Num());
	return true;
}

void ALGChapterDirector::Bark(const FString& Key)
{
	const TSharedPtr<FJsonObject>* Barks = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* Lines = nullptr;
	if (Beats.IsValidIndex(Index) && Beats[Index]->TryGetObjectField(TEXT("barks"), Barks) && (*Barks)->TryGetArrayField(Key, Lines)) SayLinesOnce(Key, *Lines);
}

const FLGLine* ALGChapterDirector::FramingLine() const
{
	if (!bHoldShots || !InCutscene()) return CurrentLine();
	// These shots start 250 ms before the cue. Keep the speaker in view
	// through the silent tail, including when the caption has gone away.
	// Leave one frame for Sequencer to evaluate a new keyed camera.
	// (in the raid's scene by the film's clock where that one is ahead: the narrator speaks there, nobody is to be
	// framed, and the lens belongs to the film's cut to the father. Everywhere else it stays on whoever is speaking)
	const float Now = CutName == TEXT("LS_C1_Attack") ? FMath::Max(CutsceneTime, FilmTime) : CutsceneTime;
	for (int32 I = CutLines.Num() - 1; I >= 0; --I)
	{
		const FLGLine& Cue = CutLines[I];
		// (the line said while the blades are born has the lens only from their first picture on: a quarter second early the
		// film's own shot of the end flashed up between his father's "Go!" and it)
		if (ForgeFrom > 0.f && Cue.At >= ForgeFrom && Now < ForgeFrom) continue;
		// (the father's scene opens on its first line: its lens is chosen once the two are posed, still under the black)
		const float Settle = (Cue.bKeyed || Cue.bWide) ? 1.f / 30.f : I == 0 && CutName == TEXT("LS_C1_Awakening") ? LGCore::Flow::AwakeningLensAt : 0.f;
		if (Now + UE_KINDA_SMALL_NUMBER >= Cue.At - 0.25f + Settle) return &Cue;
	}
	return nullptr;
}

// every scene that starts out of play showed one frame of its first camera with black bars left and right (the 16:9
// lock comes off a tick later). Where it opens on a keyed shot, that shot was turned by the old rules until its line began, a
// second of quiet and all. And it ended on one frame of its last camera without the shot the player had been looking at (a blend
// out of a camera that is gone the next frame)
static TAutoConsoleVariable<int32> CVarCleanCuts(TEXT("lg.CleanCuts"), 1, TEXT("Scenes begin and end on a clean cut: 0 none, 1 the drum yard's two, 2 all"), ECVF_Default);

bool ALGChapterDirector::CleanCuts() const
{
	const int32 V = CVarCleanCuts.GetValueOnGameThread();
	// (parts 12 and 13 as well: their shots are counted as keyed from the first picture on, and their silent first shots need the
	// lamp of the first line: LS_B2C3_Hand opened on her face in the dark)
	return V > 1 || (V == 1 && (CutName.StartsWith(TEXT("LS_B2C1_Drum")) || CutName.StartsWith(TEXT("LS_B2C2_")) || CutName.StartsWith(TEXT("LS_B2C3_"))));
}

const FLGLine* ALGChapterDirector::OpeningLine() const
{
	return CleanCuts() && InCutscene() && CutLines.Num() && (CutLines[0].bKeyed || CutLines[0].bWide) && !FramingLine() ? &CutLines[0] : nullptr;
}

void ALGChapterDirector::ShotAt(float T, float& OutFrom, float& OutTo) const
{
	OutFrom = 0.f;
	OutTo = CutsceneTime + CutsceneLeft;
	for (const float C : CutTimes)
	{
		if (C <= T + 0.001f) OutFrom = FMath::Max(OutFrom, C);
		else OutTo = FMath::Min(OutTo, C);
	}
}

void ALGChapterDirector::RaiseShot(FMinimalViewInfo& View) const
{
	namespace SL = LGCore::SceneLens;
	if (!CutRaises.Num()) return;
	TArray<SL::FRaise, TInlineAllocator<4>> All;
	for (const FVector4& R : CutRaises) All.Add({ static_cast<float>(R.X), static_cast<float>(R.Y) * 100.f, static_cast<float>(R.Z), static_cast<float>(R.W) * 100.f });
	const float Now = SequencePlayer && (SequencePlayer->IsPlaying() || SequencePlayer->IsPaused()) ? static_cast<float>(SequencePlayer->GetCurrentTime().AsSeconds()) : CutsceneTime;
	float From = 0.f, To = 0.f;
	ShotAt(Now, From, To);
	const SL::FRaise Up = SL::RaiseOf(All.GetData(), All.Num(), From, To);
	View.Location -= FRotator(0.f, View.Rotation.Yaw, 0.f).Vector() * Up.BackCm;
	View.Location.Z += Up.UpCm;
	View.Rotation.Pitch += Up.Tilt;
}

bool ALGChapterDirector::StillBelow(const AActor* Who) const
{
	for (const FCutMove& M : CutMoves) if (M.Who.Get() == Who && Who) return M.To.Z - M.From.Z > 60.0 && CutsceneTime < M.Delay + 0.05f;
	return false;
}

void ALGChapterDirector::SceneBodies(TArray<AActor*>& Out) const
{
	Out.Reset();
	if (AActor* Hero = Arin()) Out.Add(Hero);
	for (const TWeakObjectPtr<AActor>& A : CutActors) if (A.IsValid()) Out.AddUnique(A.Get());
	TArray<FString, TInlineAllocator<8>> Names;
	for (const FLGLine& L : CutLines) if (!L.Speaker.IsEmpty()) Names.AddUnique(L.Speaker);
	for (const FString& N : Names) if (AActor* Body = LGUE3::SpeakerBody(GetWorld(), N)) Out.AddUnique(Body);
}

float ALGChapterDirector::ShotLamp(const FString& KeptText, bool bKept, AActor*& OutWho) const
{
	namespace SL = LGCore::SceneLens;
	OutWho = nullptr;
	TArray<SL::FShotLine, TInlineAllocator<12>> Lines;
	TArray<AActor*, TInlineAllocator<12>> Who;
	for (const FLGLine& L : CutLines)
	{
		AActor* Body = L.Speaker.IsEmpty() ? nullptr : LGUE3::SpeakerBody(GetWorld(), L.Speaker);
		const bool bMarked = L.bKeyed || L.bWide;
		// (a voice's unmarked line is a silence with words over it)
		if (!Body && !bMarked) continue;
		const bool bOwn = bMarked && (!Body || KeptText != CutName + TEXT("|") + L.Text || bKept);
		Lines.Add({ L.At, L.At + L.Seconds, !bOwn ? SL::TalkLux : !Body && L.KeyLux <= 0.f ? SL::LampLeave : L.KeyLux });
		Who.Add(Body ? Body : static_cast<AActor*>(Arin()));
	}
	float From = 0.f, To = 0.f;
	ShotAt(CutsceneTime, From, To);
	int Which = -1;
	const float Lux = SL::ShotLamp(Lines.GetData(), Lines.Num(), From, To, CutsceneTime, Which);
	if (Which >= 0) OutWho = Who[Which];
	return Lux;
}

// (lg.CleanCuts: he stands at rest in a scene's first picture already. Behind the hard cut nobody sees him jump)
void ALGChapterDirector::StandAtRest(ALGCharacter* Hero)
{
	USkeletalMeshComponent* Body = Hero ? Hero->GetMesh() : nullptr;
	ULGAnimInstance* Anim = Body ? Cast<ULGAnimInstance>(Body->GetAnimInstance()) : nullptr;
	if (!Anim) return;
	USkeletalMeshComponent* Driver = Cast<USkeletalMeshComponent>(Body->GetAttachParent());
	// (a pose of theirs still being worked out beside this is finished first: where other bones are asked for, TickAnimation below
	// would break it off and the body would lose the bones lent to it: the frozen base pose of FLGBareFeet::Wear)
	for (USkeletalMeshComponent* M : { Driver, Body }) if (M) M->HandleExistingParallelEvaluationTask(true, true);
	Hero->GetCharacterMovement()->StopMovementImmediately();
	LGAnim::Stop(Hero, TEXT("ready"), 0.f);
	for (int32 H = 0; H < 2; ++H) Anim->CarryWanted[H] = Anim->CarryNow[H] = 0.f;
	// (a second and a half of standing: the driver takes the calm idle after 0.8 s of it. The driver first, the body copies it)
	const double Now = FPlatformTime::Seconds();
	for (int32 I = 0; I < 6; ++I)
		for (USkeletalMeshComponent* M : { Driver, Body })
			if (M && M->GetAnimInstance()) { M->TickAnimation(0.25f, false); M->RefreshBoneTransforms(); }
	UE_LOG(LogLastGod, Log, TEXT("Chapter: Arin stands at rest for the cut (%.1f ms)"), (FPlatformTime::Seconds() - Now) * 1000.0);
}

int32 ALGChapterDirector::KeptShot() const
{
	if (bCutPlaying)
		for (int32 I = 0; I < CutKeep.Num(); ++I)
			if (CutsceneTime >= CutKeep[I].X && CutsceneTime < CutKeep[I].Y) return I;
	return INDEX_NONE;
}

// (LGCore/LGForge.h): how long a scene's sequence is: the data's seconds, or up to where the forge would begin when it is not
// shown. The scene itself and the stage's clock (RunScene) both ask here
double ALGChapterDirector::SecondsOf(const TSharedPtr<FJsonObject>& A, double Without) const
{
	double Seconds = Without, From = 0.0;
	A->TryGetNumberField(TEXT("seconds"), Seconds);
	A->TryGetNumberField(TEXT("forgeFrom"), From);
	return LGCore::Forge::SceneSeconds(Seconds, From, bForgeShown);
}

bool ALGChapterDirector::SceneEndsNow(float Dt) const
{
	return InCutscene() && CutsceneLeft <= (LGUE3::ViewAfterOn() || CleanCuts() || bCutShort ? 2.5f : 1.f) * FMath::Min(Dt, 0.1f);
}

bool ALGChapterDirector::InForge() const { return bForgeShown && ForgeFrom > 0.f && InCutscene() && CutsceneTime >= ForgeFrom - 0.1f; }

const FLGLine* ALGChapterDirector::KeptLine(int32 Keep) const
{
	if (!CutKeep.IsValidIndex(Keep)) return nullptr;
	TArray<float, TInlineAllocator<32>> At;
	for (const FLGLine& L : CutLines) At.Add(L.At);
	const int32 I = LGCore::SceneLens::KeptLine(At.GetData(), At.Num(), static_cast<float>(CutKeep[Keep].X), static_cast<float>(CutKeep[Keep].Y), CutsceneTime);
	return CutLines.IsValidIndex(I) ? &CutLines[I] : nullptr;
}

void ALGChapterDirector::PlaySequence(const TSharedPtr<FJsonObject>& A)
{
	const FString Name = A->GetStringField(TEXT("sequence"));
	// a name or a place said over the play before it does not lie on over the scene's first picture (part 13, 53: "QESSAL" across
	// her own head). The scene's own title is raised in this same moment (its clock at 0), a chapter's card has a picture and runs on
	if (TitleTime > 0.f && *LGCore::Book::CardArt(TCHAR_TO_UTF8(*Title), TCHAR_TO_UTF8(*TitleSub)) == 0) TitleTime = -1.f;
	bHoldShots = false;
	A->TryGetBoolField(TEXT("holdShots"), bHoldShots);
	const double Seconds = SecondsOf(A, 8.0);
	double ForgeAt = 0.0;
	A->TryGetNumberField(TEXT("forgeFrom"), ForgeAt);
	ForgeFrom = static_cast<float>(ForgeAt);
	bCutShort = ForgeAt > 0.0 && !bForgeShown;
	TArray<FLGLine> Behind; // (what is said over the play behind it then)
	// 1.0.45 (LGCore::Flow): RunScene's opening time, used once
	double DataFrom = 0.0;
	A->TryGetNumberField(TEXT("from"), DataFrom);
	const float Opens = LGCore::Flow::SceneOpens(SceneFrom, static_cast<float>(DataFrom), static_cast<float>(Seconds));
	SceneFrom = 0.f;
	SceneOpenedAt = Opens;
	CutLines.Reset();
	const TArray<TSharedPtr<FJsonValue>>* Lines = nullptr;
	if (A->TryGetArrayField(TEXT("lines"), Lines))
		for (const TSharedPtr<FJsonValue>& V : *Lines)
		{
			const TArray<TSharedPtr<FJsonValue>>& L = V->AsArray();
			if (L.Num() < 3) continue;
			if (!LGCore::Flow::KeepsLine(static_cast<float>(L[0]->AsNumber()), Opens)) continue;
			FLGLine N;
			N.At = static_cast<float>(L[0]->AsNumber());
			N.Speaker = L[1]->AsString();
			N.Text = L[2]->AsString();
			if (L.Num() > 3) N.Voice = L[3]->AsString();
			if (L.Num() > 4) N.bKeyed = L[4]->AsString() == TEXT("keyed");
			if (L.Num() > 4) N.bWide = L[4]->AsString() == TEXT("wide");
			if (double Lux = 0.0; L.Num() > 5 && L[5]->TryGetNumber(Lux)) N.KeyLux = LGCore::SceneLens::LampLux(Lux);
			if (!N.Voice.IsEmpty() && DroppedVoices.Contains(N.Voice)) continue;
			N.Seconds = ReadSeconds(N.Text);
			(LGCore::Forge::SaidOverPlay(N.At, ForgeAt, bForgeShown) ? Behind : CutLines).Add(N);
		}
	CutLines.Sort([](const FLGLine& L, const FLGLine& R) { return L.At < R.At; });
	CutMusic.Reset();
	const TArray<TSharedPtr<FJsonValue>>* MusicEvents = nullptr;
	if (A->TryGetArrayField(TEXT("music"), MusicEvents))
		for (const TSharedPtr<FJsonValue>& V : *MusicEvents)
		{
			const TArray<TSharedPtr<FJsonValue>>& L = V->AsArray();
			if (L.Num() < 2) continue;
			FLGCutMusic E;
			E.At = static_cast<float>(L[0]->AsNumber());
			E.Event = L[1]->AsString();
			if (L.Num() > 2) E.A = static_cast<float>(L[2]->AsNumber());
			if (L.Num() > 3) E.B = static_cast<float>(L[3]->AsNumber());
			CutMusic.Add(E);
		}
	// part 12: the scene's kept shots, its actions and where Arin looks
	CutKeep.Reset();
	CutDo.Reset();
	CutFaces.Reset();
	const TArray<TSharedPtr<FJsonValue>>* Rules = nullptr;
	if (A->TryGetArrayField(TEXT("keepShots"), Rules) && (!A->HasField(TEXT("keepIf")) || bFatherCarried))
		for (const TSharedPtr<FJsonValue>& V : *Rules)
			if (const TArray<TSharedPtr<FJsonValue>>& L = V->AsArray(); L.Num() >= 2) CutKeep.Add(FVector2D(L[0]->AsNumber(), L[1]->AsNumber()));
	if (A->TryGetArrayField(TEXT("do"), Rules))
		for (const TSharedPtr<FJsonValue>& V : *Rules)
			if (const TArray<TSharedPtr<FJsonValue>>& L = V->AsArray(); L.Num() >= 2 && L[1]->AsObject().IsValid()) CutDo.Emplace(static_cast<float>(L[0]->AsNumber()), L[1]->AsObject());
	if (A->TryGetArrayField(TEXT("faces"), Rules))
		for (const TSharedPtr<FJsonValue>& V : *Rules)
		{
			const TArray<TSharedPtr<FJsonValue>>& L = V->AsArray();
			if (L.Num() < 2) continue;
			FLGCutFace F;
			F.At = static_cast<float>(L[0]->AsNumber());
			const TArray<TSharedPtr<FJsonValue>>* Spot = nullptr;
			if (L[1]->TryGetArray(Spot) && Spot->Num() >= 2) F.Spot = FVector(-(*Spot)[1]->AsNumber() * 100.0, (*Spot)[0]->AsNumber() * 100.0, 0.0);
			else F.Who = L[1]->AsString();
			CutFaces.Add(F);
		}
	// in-play lines still waiting when a scene starts belong to the moment before it; held behind the scene they
	// came out after it, over the next fight (Saska's knot line over the Raincaller Captain on the iPhone)
	if (Queue.Num())
	{
		UE_LOG(LogLastGod, Log, TEXT("Chapter: %s: %d waiting line(s) dropped, the first \"%s\""), *Name, Queue.Num(), *Queue[0].Text.Left(40));
		Queue.Reset();
	}
	Queue.Append(Behind);
	ExitSaid = 0; // (a line said before a scene in the same exit went with the queue: nothing left to wait for)
	// 1.0.49 (the scene audit at Saska's door): the in-play line still up as a scene starts ends with it once its voice is
	// done; its subtitle, and the line camera's close-up on its speaker, ran on into the scene's first frames (the bot's
	// knock line: Arin's face filled the opening of the Saska scene and she was out of the frame)
	if (LGCore::Flow::EndsPlayLineAtScene(CutsceneLeft <= 0.f && LineLeft > 0.f, LineVoice.IsValid() && LineVoice->IsPlaying()))
	{
		UE_LOG(LogLastGod, Log, TEXT("Chapter: %s: the line before it, \"%s\", ends as it starts (%.1f s of its subtitle left, its voice done)"), *Name, *Line.Text.Left(40), LineLeft);
		LineLeft = 0.f;
	}
	CutName = Name;
	bCutPlaying = true;
	// a scene's own darkness ("fade": [[t, amount 0..1, seconds], ...]: LS_C3_Dark, "every flame went out")
	CutFades.Reset();
	const TArray<TSharedPtr<FJsonValue>>* Fades = nullptr;
	if (LGUE3::R6On() && A->TryGetArrayField(TEXT("fade"), Fades))
		for (const TSharedPtr<FJsonValue>& V : *Fades)
		{
			const TArray<TSharedPtr<FJsonValue>>& L = V->AsArray();
			if (L.Num() >= 3) CutFades.Add(FVector(L[0]->AsNumber(), L[1]->AsNumber(), L[2]->AsNumber()));
		}
	// (LGCore/LGSceneLens.h, RaiseOf): "raise": [[a second of the shot, metres up, degrees on the tilt, metres back], ...]
	CutRaises.Reset();
	if (const TArray<TSharedPtr<FJsonValue>>* Raises = nullptr; A->TryGetArrayField(TEXT("raise"), Raises))
		for (const TSharedPtr<FJsonValue>& V : *Raises)
			if (const TArray<TSharedPtr<FJsonValue>>& L = V->AsArray(); L.Num() >= 3) CutRaises.Add(FVector4(L[0]->AsNumber(), L[1]->AsNumber(), L[2]->AsNumber(), L.Num() > 3 ? L[3]->AsNumber() : 0.0));
	// the bodies already here, so the ones the sequence spawns can be told apart (the speakers to frame)
	CutBefore.Reset();
	CutActors.Reset();
	bCutScanned = false;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It) CutBefore.Add(*It);
	if (ULGMusicSubsystem* M = ULGMusicSubsystem::Get(this)) M->CinemaStart(Name);
	// (no dead foe's finish flames burning on through the scene)
	for (TActorIterator<ALGEnemy> It(GetWorld()); It; ++It) if (It->IsDead()) It->CutFinishFx();
	CutsceneLeft = static_cast<float>(Seconds) - Opens;
	CutsceneTime = Opens;
	FilmTime = Opens;
	FilmHolds = 0;
	if (Opens > 0.f) UE_LOG(LogLastGod, Log, TEXT("Chapter: %s opens %.2f s in (%.2f s of it left)"), *Name, Opens, CutsceneLeft);
	if (ALGCharacter* Hero = Arin()) Hero->SetCinematic(true);
	ULevelSequence* Seq = LoadObject<ULevelSequence>(nullptr, *FString::Printf(TEXT("/Game/Cinematics/%s.%s"), *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	CutTimes.Reset();
	// (one camera plays the whole film, keyed at each shot's first and last picture: two keys a picture apart are a cut)
	if (const UMovieScene* Film = Seq ? Seq->GetMovieScene() : nullptr)
	{
		const double Picture = Film->GetDisplayRate().AsInterval() * 1.5;
		for (const FMovieSceneBinding& Who : Film->GetBindings())
			for (const UMovieSceneTrack* Track : Who.GetTracks())
				for (const UMovieSceneSection* Section : Track ? Track->GetAllSections() : TArray<UMovieSceneSection*>())
				{
					const TArrayView<FMovieSceneDoubleChannel*> Keyed = Section ? Section->GetChannelProxy().GetChannels<FMovieSceneDoubleChannel>() : TArrayView<FMovieSceneDoubleChannel*>();
					if (!Keyed.Num()) continue;
					const TArrayView<const FFrameNumber> Keys = Keyed[0]->GetTimes();
					for (int32 I = 1; I < Keys.Num(); ++I)
						if (const double At = Film->GetTickResolution().AsSeconds(FFrameTime(Keys[I])); At - Film->GetTickResolution().AsSeconds(FFrameTime(Keys[I - 1])) < Picture) CutTimes.AddUnique(static_cast<float>(At));
				}
		UE_LOG(LogLastGod, Log, TEXT("Chapter: %s is cut at %s s"), *Name, *FString::JoinBy(CutTimes, TEXT(", "), [](float T) { return FString::Printf(TEXT("%.2f"), T); }));
	}
	if (Seq)
	{
		FMovieSceneSequencePlaybackSettings Settings;
		Settings.bDisableMovementInput = true;
		Settings.bDisableLookAtInput = true;
		Settings.bHidePlayer = false;
		ALevelSequenceActor* Out = nullptr;
		SequencePlayer = ULevelSequencePlayer::CreateLevelSequencePlayer(GetWorld(), Seq, Settings, Out);
		SequenceActor = Out;
		if (SequencePlayer) SequencePlayer->Play();
		// (the cut on a first play: the sequence from its opening time, its state there jumped to, not played through)
		if (SequencePlayer && Opens > 0.f) SequencePlayer->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(Opens, EUpdatePositionMethod::Jump));
	}
	else UE_LOG(LogLastGod, Warning, TEXT("Chapter: no sequence /Game/Cinematics/%s, lines only"), *Name);
	CutSeconds = FMath::Max(0.1f, static_cast<float>(Seconds));
	const TArray<TSharedPtr<FJsonValue>>* People = nullptr;
	StageBefore(A);
	StowForScene(A);
	LightsForScene(A);
	if (LGUE3::On() && A->TryGetArrayField(TEXT("people"), People)) SpawnPeople(*People);
	// the speakers within talking distance of Arin (a two-shot, not a lone close-up from 8 m), then the people's rest,
	// their gestures on their own lines and their looks, on the scene's clock
	if (LGUE3::On() && People) StandSpeakers(*People);
	Talk.Begin(CutLines, CutPeople, WaitPeople);
	TalkLineStart = -1.0;
	if (LGUE3::On()) SolidifyScene(true);
	StageScene(A);
	if (CleanCuts()) StandAtRest(Arin());
	// a scene seen before a respawn and played again by it (a boss's rise on a retry) is skipped
	// (C2-15: a sequence played in two halves ("from" in the data) is two scenes: the first one seen skips not the second)
	const FString SeenKey = DataFrom > 0.0 ? FString::Printf(TEXT("%s@%.2f"), *Name, DataFrom) : Name;
	const int32* Seen = SeenCuts.Find(SeenKey);
	if (LGUE3::On() && Seen && *Seen < Respawns)
	{
		++RetrySkips;
		UE_LOG(LogLastGod, Log, TEXT("Chapter: %s seen already, skipped on the retry"), *Name);
		EndSequence(true);
		return;
	}
	if (!Seen) SeenCuts.Add(SeenKey, Respawns);
}

// (lg.SceneStow): "stow": the glowing blades are not in his hands while he gives warmth. By the paired scenes' own call
// (ALGCharacter::SceneHands), not SetHolyHands: ULGMandir says that one anew in every frame on the village's map, where these
// scenes play, and would take the blades out again. The hammer, if he has it out, goes away as for any chain move and comes back
static TAutoConsoleVariable<int32> CVarYoungHeads(TEXT("lg.YoungHeads"), 1, TEXT("1.0.50: a father's person with \"young\": true wears the father's head as it was in his youth: dark hair, beard and brows, a young man's skin. 0: the old man's white head on him too, as before"), ECVF_Default);
// (a young head: the father's, FatherV1, made young. FatherV1 is Arin's released head aged
// (father-v1/scripts/age_tex.py), the same mesh with its hair on the same places of the picture, so what Arin wears on
// it fits. All of it, and the body's skin with it: only the hair dark left the old skin's grey round it, and the neck
// shows a seam. No beard: with one, on the body they share, he looked like Arin. lg.YoungBeard 1: with it, as 1.0.52)
static TAutoConsoleVariable<int32> CVarYoungBeard(TEXT("lg.YoungBeard"), 0, TEXT("the young Warden of a later boss's vision without the long beard; 1: with it, as before, Arin to look at"), ECVF_Default);
static void MakeYoung(USkeletalMeshComponent* Body, USkeletalMeshComponent* Head)
{
	const auto Young = [](const TCHAR* Part)
	{
		const FString File = FString::Printf(TEXT("MI_ArinV7L_%s"), Part);
		return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Characters/Faces/ArinV7L/%s.%s"), *File, *File), nullptr, LOAD_NoWarn | LOAD_Quiet);
	};
	for (const TCHAR* Part : { TEXT("Hair"), TEXT("Beard"), TEXT("Brow"), TEXT("Lash"), TEXT("FaceSkin") })
		if (UMaterialInterface* M = Young(Part)) Head->SetMaterialByName(*FString::Printf(TEXT("M_Arin_%s"), Part), M);
	if (UMaterialInterface* Skin = Young(TEXT("SkinNoHead"))) Body->SetMaterialByName(TEXT("Skin"), Skin);
	if (CVarYoungBeard.GetValueOnGameThread() == 0)
	{
		TArray<FString> LongBeard;
		for (const FName& Slot : Head->GetMaterialSlotNames())
			if (Slot.ToString().StartsWith(TEXT("M_Arin_Beard")) || Slot.ToString() == TEXT("Beard")) LongBeard.Add(Slot.ToString());
		const int32 Gone = LongBeard.Num() > 0 ? LG::ShowSlots(Head, LongBeard, false) : 0;
		UE_LOG(LogLastGod, Log, TEXT("Chapter: the young Warden wears no long beard (%d sections of %d slots not drawn)"), Gone, LongBeard.Num());
	}
	// (the patches on breastbone and forearms: Arin's are painted from the skin round them. Without the fire and its cracks they are
	// only skin; the father's own, in the old man's tone, stood on it as a pale square)
	const int32 Patch = Body->GetMaterialIndex(TEXT("Ember"));
	UMaterialInterface* Bare = Patch != INDEX_NONE ? Young(TEXT("Ember")) : nullptr;
	if (UMaterialInstanceDynamic* Mine = Bare ? Body->CreateDynamicMaterialInstance(Patch, Bare) : nullptr)
	{
		Mine->SetScalarParameterValue(TEXT("EmberIntensity"), 0.f);
		Mine->SetScalarParameterValue(TEXT("CrackStrength"), 0.f);
	}
}
static TAutoConsoleVariable<int32> CVarOwnColours(TEXT("lg.OwnColours"), 1, TEXT("1.0.50: a scene person's \"tint\" and \"ember\" count where they stand on the person itself. 0: only under \"r6\" and \"r7\", as before"), ECVF_Default);
static TAutoConsoleVariable<int32> CVarSceneStow(TEXT("lg.SceneStow"), 1, TEXT("1.0.51: a scene with \"stow\" has Arin with empty hands; 0: as 1.0.50, the blades glow in them"));
void ALGChapterDirector::StowForScene(const TSharedPtr<FJsonObject>& A)
{
	bool bStow = false;
	if (A.IsValid()) A->TryGetBoolField(TEXT("stow"), bStow);
	bStow = bStow && CVarSceneStow.GetValueOnGameThread() != 0;
	ALGCharacter* Hero = Arin();
	if (!Hero || bStow == bSceneStow) return;
	bSceneStow = bStow;
	if (bStow)
	{
		bSceneHammer = Hero->IsHammerOut();
		if (bSceneHammer) Hero->HammerYieldsTo(TEXT("IA_Use"), true);
	}
	// (part 13: a load he still carries as the scene ends keeps his hands: the blades come back when he sets it down)
	const ULGCarry* Load = ULGCarry::Of(Hero);
	const bool bLoaded = !bStow && Load && Load->KeepsHands();
	if (!bLoaded) Hero->SceneHands(bStow);
	UE_LOG(LogLastGod, Log, TEXT("Chapter: %s: his blades are %s"), *CutName, bStow || bLoaded ? TEXT("put away") : TEXT("in his hands again"));
	if (!bStow && !bLoaded && bSceneHammer && !Hero->IsHammerOut()) Hero->ToggleHammer();
}

// part 12 ("lensLights"): the people's three lights (ALGCharacter::BeginPlay) hang on Arin's play camera, and in a scene nobody looks
// through that one: the rim, made to shine back at the lens, fell straight on whatever face looked along it (Saska's flat white
// mask in the boat). While such a scene runs they hang on the view that is really seen (the camera manager's own
// component, set after every rule each frame), turned to it as they are to the play camera, and go home with its end
static TAutoConsoleVariable<int32> CVarLensLights(TEXT("lg.LensLights"), 1, TEXT("part 12: a scene with \"lensLights\" has the people's key, fill and rim on the lens that is seen; 0: on the play camera, as in every other scene"));
void ALGChapterDirector::LightsForScene(const TSharedPtr<FJsonObject>& A)
{
	bool bLens = false;
	if (A.IsValid()) A->TryGetBoolField(TEXT("lensLights"), bLens);
	bLens = bLens && CVarLensLights.GetValueOnGameThread() != 0;
	ALGCharacter* Hero = Arin();
	if (!Hero || bLens == LensLightsHome.IsValid()) return;
	const APlayerController* PC = Cast<APlayerController>(Hero->GetController());
	USceneComponent* To = bLens ? (PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetTransformComponent() : nullptr) : LensLightsHome.Get();
	if (!To) return;
	LensLightsHome.Reset();
	int32 Hung = 0;
	TInlineComponentArray<UDirectionalLightComponent*> Lights(Hero);
	for (UDirectionalLightComponent* L : Lights)
	{
		if (!L || (L->GetFName() != TEXT("KeyLight") && L->GetFName() != TEXT("FillLight") && L->GetFName() != TEXT("RimLight"))) continue;
		if (bLens) LensLightsHome = L->GetAttachParent();
		L->AttachToComponent(To, FAttachmentTransformRules::KeepRelativeTransform);
		++Hung;
	}
	UE_LOG(LogLastGod, Log, TEXT("Chapter: %s: %d of the people's lights are on %s"), *CutName, Hung, bLens ? TEXT("the scene's lens") : TEXT("the play camera again"));
}

static TAutoConsoleVariable<int32> CVarIceHoods(TEXT("lg.IceHoods"), 1, TEXT("1.0.51: a person of ice is ice from head to foot, the hood and cowl too; 0: as 1.0.50, wool on a frozen body"));

void ALGChapterDirector::SpawnPeople(const TArray<TSharedPtr<FJsonValue>>& People, bool bWait)
{
	for (const TSharedPtr<FJsonValue>& V : People)
	{
		const TSharedPtr<FJsonObject> P = V->AsObject();
		if (!P) continue;
		if (bWait && Sea && Sea->Goes(P, WaitPeople)) continue; // (part 12: he gets up and goes there, in sight)
		// 1.0.49: one body per person: a scene's own (or a new waiting one) takes the place of the one waiting
		if (const TWeakObjectPtr<AActor>* Was = WaitPeople.Find(P->GetStringField(TEXT("name"))))
		{
			if (AActor* Body = Was->Get()) Body->Destroy();
			WaitPeople.Remove(P->GetStringField(TEXT("name")));
		}
		// (part 13: and a new waiting one takes the place of the running scene's own of that name: the Girl got up from her bench in the
		// rain, Saska knelt down, and each sat or stood there a second time)
		if (const TWeakObjectPtr<AActor>* Was = bWait ? CutPeople.Find(P->GetStringField(TEXT("name"))) : nullptr)
		{
			const FString Who = P->GetStringField(TEXT("name"));
			AActor* Body = Was->Get();
			CutMoves.RemoveAll([Body](const FCutMove& M) { return M.Who.Get() == Body; });
			CutPeople.Remove(Who);
			StayNames.Remove(Who);
			StayAnims.Remove(Who);
			if (Body) Body->Destroy();
		}
		const TArray<TSharedPtr<FJsonValue>>* At = nullptr;
		const TArray<TSharedPtr<FJsonValue>>* Rel = nullptr;
		double Yaw = 0.0, Scale = 1.0;
		P->TryGetNumberField(TEXT("yaw"), Yaw);
		P->TryGetNumberField(TEXT("scale"), Scale);
		FVector From;
		bool bAtBoss = false;
		// ("the severed head shows its back"): the scene's camera is set from Arin, so a speaker standing
		// where the boss fell could be seen from behind; with a "rel" place too, he rises there, in front of Arin and the lens
		// (the scene audit: Mardun's face on screen, toward the lens 0.92), and the fallen body is still hidden
		P->TryGetBoolField(TEXT("atBoss"), bAtBoss);
		// (A4): with no "drowned" action before it, the boss the beat's wave has lying dead
		if (bAtBoss && !DrownedBody.IsValid())
			for (const TObjectPtr<ALGEnemy>& E : Wave)
				if (IsValid(E) && E->IsBoss() && E->IsDead()) { DrownedBody = E.Get(); DrownedAt = E->GetActorLocation(); bHaveDrownedAt = true; break; }
		const bool bRelToo = bAtBoss && P->HasField(TEXT("rel")) && LGUE3::R6On() && Arin();
		if (bRelToo)
			if (AActor* Body = DrownedBody.Get()) { Body->SetActorHiddenInGame(true); DrownedT = -1.f; }
		if (bAtBoss && bHaveDrownedAt && !bRelToo)
		{
			// where the boss fell (the "drowned" action), standing in for his body (hidden from here on), turned to Arin
			From = DrownedAt;
			if (AActor* Body = DrownedBody.Get()) { Body->SetActorHiddenInGame(true); DrownedT = -1.f; }
			if (!P->HasField(TEXT("yaw")) && Arin()) Yaw = (Arin()->GetActorLocation() - From).Rotation().Yaw;
		}
		else if (P->TryGetArrayField(TEXT("at"), At) && At->Num() >= 3) From = LG::FromJs((*At)[0]->AsNumber(), (*At)[1]->AsNumber(), (*At)[2]->AsNumber());
		else if (LGUE3::R6On() && P->TryGetArrayField(TEXT("rel"), Rel) && Rel->Num() >= 2 && Arin())
		{
			// ("rel": [right, ahead] m from Arin as the scene starts, on the ground there, turned to him): a
			// speaker who travels with Arin (Saska on the sledge, at the Cinderwood's edge, over Mardun) and had no body
			const ALGCharacter* Hero = Arin();
			const FRotator Facing(0.f, Hero->GetActorRotation().Yaw, 0.f);
			From = Hero->GetActorLocation() + Facing.RotateVector(FVector((*Rel)[1]->AsNumber() * 100.0, (*Rel)[0]->AsNumber() * 100.0, 0.0));
			FHitResult G;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(LGPersonGround), false, Hero);
			// (the ground, not a body: a dead foe's mesh still answers this channel, and in 2 of 120 played fights a
			// person of the scene after it stood on it, up to a metre over the lens)
			for (TActorIterator<ALGEnemy> It(GetWorld()); It; ++It) Q.AddIgnoredActor(*It);
			if (GetWorld()->LineTraceSingleByChannel(G, From + FVector(0, 0, 250.f), From - FVector(0, 0, 1500.f), ECC_WorldStatic, Q)) From.Z = G.ImpactPoint.Z;
			else From.Z = Hero->GetActorLocation().Z - 96.f;
			if (!P->HasField(TEXT("yaw"))) Yaw = (Hero->GetActorLocation() - From).Rotation().Yaw;
		}
		else
		{
			UE_LOG(LogLastGod, Warning, TEXT("Chapter: %s: %s has no place (at %d, rel %d, Arin %d)"), *CutName, *P->GetStringField(TEXT("name")), P->HasField(TEXT("at")), P->HasField(TEXT("rel")), Arin() != nullptr);
			continue;
		}
		// (night-1218: a person given "at" stands at the height written, and the village's path climbs 1.8 m from the gate to
		// the stone: the Raincaller Captain and Edrun of LS_B2C1_End stood under the snow to the helmet and the crown, capture
		// n18l-captain. "ground": true seats a person on the ground over (or under) the place given: the lowest surface from
		// 0.5 m under it to 3 m over it, so a roof over the place is never taken for it. Every other person with nothing
		// under their feet and ground over them is said in the log, and left where the data put them)
		if (P->HasField(TEXT("at")) && !P->HasField(TEXT("sink")) && !P->HasField(TEXT("rise")))
		{
			FCollisionQueryParams GQ(SCENE_QUERY_STAT(LGPersonSeat), false);
			if (const ALGCharacter* Hero = Arin()) GQ.AddIgnoredActor(Hero);
			FHitResult G;
			double Lowest = TNumericLimits<double>::Max();
			double Top = From.Z + 300.0;
			for (int32 Pass = 0; Pass < 8 && Top > From.Z - 50.0; ++Pass)
			{
				if (!GetWorld()->LineTraceSingleByChannel(G, FVector(From.X, From.Y, Top), FVector(From.X, From.Y, From.Z - 50.0), ECC_WorldStatic, GQ)) break;
				if (G.bStartPenetrating) break;
				Lowest = G.ImpactPoint.Z;
				Top = G.ImpactPoint.Z - 5.0;
			}
			bool bSeat = false;
			P->TryGetBoolField(TEXT("ground"), bSeat);
			if (Lowest < TNumericLimits<double>::Max() && FMath::Abs(Lowest - From.Z) > 10.0)
			{
				if (bSeat)
				{
					UE_LOG(LogLastGod, Log, TEXT("Chapter: %s: %s seated on the ground, %.0f cm %s the place given"), *CutName, *P->GetStringField(TEXT("name")), FMath::Abs(Lowest - From.Z), Lowest > From.Z ? TEXT("over") : TEXT("under"));
					From.Z = Lowest;
				}
				else if (Lowest > From.Z)
					UE_LOG(LogLastGod, Log, TEXT("Chapter: %s: %s stands %.0f cm under the ground (no \"ground\" in the data)"), *CutName, *P->GetStringField(TEXT("name")), Lowest - From.Z);
			}
		}
		// "sink": metres into the ice (Mardun speaking from the lake he drowned in)
		double SinkM = 0.0;
		if (P->TryGetNumberField(TEXT("sink"), SinkM)) From.Z -= SinkM * 100.0;
		FVector To = From;
		// ("rise": metres under its ground the person starts, coming up onto it, from "rise_after" s into the scene, over
		// "rise_s")
		double RiseM = 0.0;
		if (P->TryGetNumberField(TEXT("rise"), RiseM) && RiseM > 0.0) From.Z -= RiseM * 100.0;
		const TArray<TSharedPtr<FJsonValue>>* ToA = nullptr;
		if (P->TryGetArrayField(TEXT("to"), ToA) && ToA->Num() >= 3) To = LG::FromJs((*ToA)[0]->AsNumber(), (*ToA)[1]->AsNumber(), (*ToA)[2]->AsNumber());
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		SP.ObjectFlags |= RF_Transient;
		// (C2-11): "prop": a thing, not a person (the black thorn that comes up where Mardun sank): a static mesh without
		// collision that moves as the scene's people do; "riseSound": the audio event as it sets off (a skipped scene stays silent)
		if (FString PropPath; P->TryGetStringField(TEXT("prop"), PropPath))
		{
			UStaticMesh* PropMesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s.%s"), *PropPath, *FPaths::GetBaseFilename(PropPath)), nullptr, LOAD_NoWarn | LOAD_Quiet);
			AStaticMeshActor* Thing = PropMesh ? GetWorld()->SpawnActor<AStaticMeshActor>(From, FRotator(0.f, static_cast<float>(Yaw), 0.f), SP) : nullptr;
			if (!Thing) { UE_LOG(LogLastGod, Warning, TEXT("Chapter: %s: no mesh %s"), *CutName, *PropPath); continue; }
			Thing->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
			Thing->GetStaticMeshComponent()->SetStaticMesh(PropMesh);
			Thing->SetActorEnableCollision(false);
			// "scale" as three numbers, "tilt" in degrees off the upright (away from the way it faces), "material" over the
			// mesh's own: a falling star is an ember drawn out along its fall
			FVector PropScale(static_cast<float>(Scale));
			if (const TArray<TSharedPtr<FJsonValue>>* Three = nullptr; P->TryGetArrayField(TEXT("scale"), Three) && Three->Num() >= 3) PropScale = FVector((*Three)[0]->AsNumber(), (*Three)[1]->AsNumber(), (*Three)[2]->AsNumber());
			Thing->SetActorScale3D(PropScale);
			if (double Tilt = 0.0; P->TryGetNumberField(TEXT("tilt"), Tilt)) Thing->SetActorRotation(FRotator(static_cast<float>(Tilt), static_cast<float>(Yaw), 0.f));
			if (FString MatPath; P->TryGetStringField(TEXT("material"), MatPath))
			{
				if (UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("%s.%s"), *MatPath, *FPaths::GetBaseFilename(MatPath)), nullptr, LOAD_NoWarn | LOAD_Quiet))
					for (int32 I = 0; I < Thing->GetStaticMeshComponent()->GetNumMaterials(); ++I) Thing->GetStaticMeshComponent()->SetMaterial(I, Mat);
				else UE_LOG(LogLastGod, Warning, TEXT("Chapter: %s: no material %s"), *CutName, *MatPath);
			}
			double PropRiseS = 0.0, PropAfter = 0.0;
			FString PropSound;
			P->TryGetNumberField(TEXT("rise_s"), PropRiseS);
			P->TryGetNumberField(TEXT("rise_after"), PropAfter);
			P->TryGetStringField(TEXT("riseSound"), PropSound);
			CutMoves.Add({ Thing, From, To, static_cast<float>(PropRiseS), static_cast<float>(PropAfter), PropSound });
			continue;
		}
		// (the mannequin skeleton faces +Y: the sequences turned their bodies a quarter, as here)
		ASkeletalMeshActor* Body = GetWorld()->SpawnActor<ASkeletalMeshActor>(From, FRotator(0.f, static_cast<float>(Yaw) - 90.f, 0.f), SP);
		if (!Body) continue;
		USkeletalMeshComponent* C = Body->GetSkeletalMeshComponent();
		FString Mesh = P->GetStringField(TEXT("mesh"));
		// a person's own body and look ("r6": {"mesh", "tint": {slot: [r, g, b]}, "ember": n, "build": [x, y, z]}):
		// Saska and Tallow were one helmeted, caped, chest-lit raider body; Fenk a flat pale hood
		const TSharedPtr<FJsonObject>* R6Look = nullptr;
		// ("r7": the same fields and "hide": [slot, ...], sections not drawn: Saska's face, under no helmet)
		// 1.0.42: the father (Edrun) is the same man as in Chapter I: Arin's body under his own head (Faces/FatherV1,
		// lg.FatherHead), not the raider body and its look
		const bool bFatherBody = P->GetStringField(TEXT("name")) == TEXT("Edrun") && LG::FatherHead() != 0;
		const bool bR7Look = !bFatherBody && LGUE3::R7On() && P->TryGetObjectField(TEXT("r7"), R6Look);
		bool bLook = bR7Look || (!bFatherBody && LGUE3::R6On() && P->TryGetObjectField(TEXT("r6"), R6Look));
		// (a person's colours written on him, not under "r6" or "r7", were never read: Veyr, grey steel in the data, stood
		// rust orange with a glowing chest in six scenes)
		if (!bLook && !bFatherBody && P->HasTypedField<EJson::Object>(TEXT("tint")) && CVarOwnColours.GetValueOnGameThread() != 0) { R6Look = &P; bLook = true; }
		if (bLook) (*R6Look)->TryGetStringField(TEXT("mesh"), Mesh);
		if (bFatherBody) Mesh = TEXT("Arin");
		C->SetMobility(EComponentMobility::Movable);
		if (!LG::ApplyCharacter(C, *Mesh)) { UE_LOG(LogLastGod, Warning, TEXT("Chapter: %s: no body %s"), *CutName, *Mesh); Body->Destroy(); continue; }
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		// (the second reading: "young": true: he as he was years before: his face with dark hair, not the old man's
		// white beard)
		bool bYoung = false;
		if (bFatherBody && P->TryGetBoolField(TEXT("young"), bYoung)) bYoung = bYoung && CVarYoungHeads.GetValueOnGameThread() != 0;
		if (bFatherBody)
		{
			USkeletalMeshComponent* Own = LG::DressFatherHead(C);
			if (!Own) { UE_LOG(LogLastGod, Warning, TEXT("Chapter: %s: the father's head (Faces/FatherV1) is missing"), *CutName); }
			else if (bYoung)
			{
				MakeYoung(C, Own);
				UE_LOG(LogLastGod, Log, TEXT("Chapter: %s: %s as a young man, his face with dark hair"), *CutName, *P->GetStringField(TEXT("name")));
			}
			// (his forearms without Arin's brand, as in Chapter I: ALGGameMode::DressFatherArms)
			if (UMaterialInterface* Arm = bYoung && Own ? nullptr : LG::FatherArm())
				if (C->GetMaterialIndex(TEXT("Ember")) != INDEX_NONE) C->SetMaterialByName(TEXT("Ember"), Arm);
		}
		// a scene person can wear a
		// boss's look ("boss": key in Bosses.json), the boss standing where she will rise before her fight begins
		FString BossKey;
		if (P->TryGetStringField(TEXT("boss"), BossKey))
			if (ULGBossLook* Look = NewObject<ULGBossLook>(Body))
			{
				Look->RegisterComponent();
				if (Look->Dress(C, BossKey))
				{
					Scale *= ULGBossLook::ScaleFor(BossKey);
					// ("cooled": the look without its fire and its mist. A talk after a fight had the fight's flames
					// standing behind the speaker's shoulder)
					bool bCooled = false;
					if (P->TryGetBoolField(TEXT("cooled"), bCooled) && bCooled) Look->Extinguish();
					// (C567-09: one of her: the scene's own figure takes the place of the boss lying dead)
					for (TActorIterator<ALGEnemy> It(GetWorld()); It; ++It) if (It->IsDead() && It->IsBoss() && It->LookKey() == BossKey) It->SetActorHiddenInGame(true);
				}
				else UE_LOG(LogLastGod, Warning, TEXT("Chapter: %s: no boss look %s"), *CutName, *BossKey);
			}
		bool bNoIron = false;
		FVector Build(1.0);
		bool bHelmOff = false;
		if (bLook)
		{
			const TArray<TSharedPtr<FJsonValue>>* B = nullptr;
			if ((*R6Look)->TryGetArrayField(TEXT("build"), B) && B->Num() >= 3) Build = FVector((*B)[0]->AsNumber(), (*B)[1]->AsNumber(), (*B)[2]->AsNumber());
			const TSharedPtr<FJsonObject>* Tints = nullptr;
			double Ember = -1.0;
			(*R6Look)->TryGetNumberField(TEXT("ember"), Ember);
			(*R6Look)->TryGetObjectField(TEXT("tint"), Tints);
			const TArray<FName> Slots = C->GetMaterialSlotNames();
			for (int32 I = 0; I < Slots.Num(); ++I)
			{
				const FString Slot = Slots[I].ToString();
				const TArray<TSharedPtr<FJsonValue>>* Tc = nullptr;
				const bool bTint = Tints && (*Tints)->TryGetArrayField(Slot, Tc) && Tc->Num() >= 3;
				const bool bEmber = Ember >= 0.0 && Slot.Contains(TEXT("Ember"));
				if (!bTint && !bEmber) continue;
				UMaterialInstanceDynamic* M = C->CreateDynamicMaterialInstance(I);
				if (!M) continue;
				if (bTint) M->SetVectorParameterValue(TEXT("Tint"), FLinearColor((*Tc)[0]->AsNumber(), (*Tc)[1]->AsNumber(), (*Tc)[2]->AsNumber(), 1.f));
				if (bEmber) M->SetScalarParameterValue(TEXT("EmberIntensity"), static_cast<float>(Ember));
			}
			const TArray<TSharedPtr<FJsonValue>>* Hide = nullptr;
			if (bR7Look && (*R6Look)->TryGetArrayField(TEXT("hide"), Hide))
			{
				TArray<FString> HideSlots;
				for (const TSharedPtr<FJsonValue>& H : *Hide) HideSlots.Add(H->AsString());
				bHelmOff = HideSlots.Contains(TEXT("Metal"));
				LG::ShowSlots(C, HideSlots, false);
				bNoIron = HideSlots.Contains(TEXT("Metal"));
				// (the crown the helmet's sections left open is wrapped in cloth)
				// (not for one whose own clothes cover the head, the old woman's scarf)
				const FString Asked = (*R6Look)->HasTypedField<EJson::String>(TEXT("head")) ? (*R6Look)->GetStringField(TEXT("head")) : FString();
				bool bScarf = false;
				for (const LGCore::FrameBudget::PersonHead& H : LGCore::FrameBudget::PersonHeads) bScarf |= H.bCovers && Asked == UTF8_TO_TCHAR(H.Key);
				bScarf |= LG::HasOwnHood(P->GetStringField(TEXT("name")), Mesh); // (part 12: nor for Jorn and the Netman, in wool of their own)
				if (LGUE3::R8On() && !bScarf && HideSlots.Contains(TEXT("Metal"))) LGUE3::AddHeadWrap(C);
			}
		}
		Body->SetActorScale3D(FVector(static_cast<float>(Scale)) * Build);
		// the person's own head (Saska, the raider-A and raider-B people; lg.HeadSaska / lg.HeadRaiderA / lg.HeadRaiderB)
		FString HeadKey;
		if (bR7Look) (*R6Look)->TryGetStringField(TEXT("head"), HeadKey);
		USkeletalMeshComponent* OwnHead = BossKey.IsEmpty() && !bFatherBody ? LG::DressPersonHead(C, P->GetStringField(TEXT("name")), Mesh, HeadKey) : nullptr;
		// (part 12: a cap worn over the bare crown, "cap": mesh, instead of the wool hood: Jorn's red one)
		if (FString Cap; bR7Look && (*R6Look)->TryGetStringField(TEXT("cap"), Cap))
		{
			const LGCore::FrameBudget::PersonHead* Own = OwnHead ? LGCore::FrameBudget::OwnHood(TCHAR_TO_UTF8(*P->GetStringField(TEXT("name"))), TCHAR_TO_UTF8(*Mesh)) : nullptr;
			// (part 13: a size of 0 in his row: his own head wears no cap. Dharu's hood lies back on his neck, the yellow head cloth is the raider head's)
			float CapUp = Own ? Own->CapUp : 0.f, CapFwd = Own ? Own->CapFwd : 0.f, CapSize = Own ? Own->CapSize : 1.f;
			// (part 13: "capFit": [up, forward, size] where the head under it is wider than the cap's crown: the Rain-clerk's came through his straw)
			if (const TArray<TSharedPtr<FJsonValue>>* Fit = nullptr; CapSize > 0.f && (*R6Look)->TryGetArrayField(TEXT("capFit"), Fit) && Fit->Num() >= 3)
			{
				CapUp += static_cast<float>((*Fit)[0]->AsNumber());
				CapFwd += static_cast<float>((*Fit)[1]->AsNumber());
				CapSize *= static_cast<float>((*Fit)[2]->AsNumber());
			}
			if (!Own || Own->CapSize > 0.f) LGUE3::AddCap(C, Cap, CapUp, CapFwd, CapSize);
		}
		// (part 13, the first look: the old Potter's face "white with red rims", and another person wears the same head.
		// "face": [r, g, b] times the head's own skin tone (HeadTint: the paint is multiplied, so a warm tone warms the white and
		// takes the red of the lids back into it), "clothes": [r, g, b] times each colour of the clothes the head brings, so that
		// two who wear one head's scarf and shawl are two people. Skin and Locks keep theirs. Nobody in parts 1 to 12 has the keys)
		if (OwnHead && bR7Look)
		{
			const auto Tone = [&](const TCHAR* Field, FLinearColor& Out)
			{
				const TArray<TSharedPtr<FJsonValue>>* T = nullptr;
				if (!(*R6Look)->TryGetArrayField(Field, T) || T->Num() < 3) return false;
				Out = FLinearColor((*T)[0]->AsNumber(), (*T)[1]->AsNumber(), (*T)[2]->AsNumber(), 1.f);
				return true;
			};
			FLinearColor FaceTone, ClothesTone;
			const bool bFaceTone = Tone(TEXT("face"), FaceTone), bClothesTone = Tone(TEXT("clothes"), ClothesTone);
			LG::TonePerson(OwnHead, bFaceTone ? &FaceTone : nullptr, bClothesTone ? &ClothesTone : nullptr);
		}
		// (part 12: a person's own wool, "wool": [r, g, b] on the hood and cowl over their undyed brown: Jorn's red, should his cap
		// be missing, and the Netman's grey-green. Nobody in parts 1 to 11 has the key)
		if (const TArray<TSharedPtr<FJsonValue>>* WoolTint = nullptr; bR7Look && (*R6Look)->TryGetArrayField(TEXT("wool"), WoolTint) && WoolTint->Num() >= 3)
			for (UActorComponent* PersonPart : Body->GetComponents())
				if (UStaticMeshComponent* WoolPart = Cast<UStaticMeshComponent>(PersonPart); WoolPart && (WoolPart->GetName() == TEXT("HeadHoodR11") || WoolPart->GetName() == TEXT("CowlR11")))
					if (UMaterialInstanceDynamic* M = WoolPart->CreateDynamicMaterialInstance(0))
						M->SetVectorParameterValue(TEXT("Tint"), FLinearColor((*WoolTint)[0]->AsNumber(), (*WoolTint)[1]->AsNumber(), (*WoolTint)[2]->AsNumber(), 1.f));
		bool bIce = false;
		if (P->TryGetBoolField(TEXT("ice"), bIce) && bIce)
			if (UMaterialInterface* Ice = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_LakeIce.M_LakeIce"), nullptr, LOAD_NoWarn | LOAD_Quiet))
			{
				for (int32 I = 0; I < C->GetNumMaterials(); ++I) C->SetMaterial(I, Ice);
				if (OwnHead) for (int32 I = 0; I < OwnHead->GetNumMaterials(); ++I) OwnHead->SetMaterial(I, Ice);
				// (lg.IceHoods: and the hood and cowl they wear: warm wool on a woman frozen through)
				if (CVarIceHoods.GetValueOnGameThread() != 0)
					for (UActorComponent* PersonPart : Body->GetComponents())
						if (UStaticMeshComponent* Worn = Cast<UStaticMeshComponent>(PersonPart); Worn && (Worn->GetName() == TEXT("HeadHoodR11") || Worn->GetName() == TEXT("CowlR11")))
							for (int32 I = 0; I < Worn->GetNumMaterials(); ++I) Worn->SetMaterial(I, Ice);
			}
		// (who looks out of a raider's helm has eyes behind it. LGCore::FrameBudget::HelmEyesFor says who)
		// (the helm is off, too, for one whose own clothes took the body's iron away: the old woman's scarf)
		const int32 HelmSlot = C->GetMaterialIndex(TEXT("Metal"));
		bHelmOff |= HelmSlot == INDEX_NONE || !C->IsMaterialSectionShown(HelmSlot, 0);
		if (const char* Eyes = LGCore::FrameBudget::HelmEyesFor(TCHAR_TO_UTF8(*Mesh), bHelmOff, !BossKey.IsEmpty() || bFatherBody, bIce))
			LGUE3::AddHelmEyes(C, UTF8_TO_TCHAR(Eyes));
		// (the strip of skin the body lacks under the bracer it does not wear. Last, so that it has the skin the look,
		// the head and the ice left on the body)
		if (bNoIron) LG::CloseForearms(C);
		FString Anim;
		// (the people "keep wiggling their fingers" as they talk): the talking loop's people rest and gesture
		// on their own lines instead (LGTalkRuntime.h); a person held on a frame of a clip ("rate", "clipAt") keeps the clip
		if (P->TryGetStringField(TEXT("anim"), Anim) && LGTalk::Takes(Anim) && !P->HasField(TEXT("rate")) && !P->HasField(TEXT("clipAt")) && LGTalk::Dress(C, P->GetStringField(TEXT("name"))))
		{
			Anim.Reset();
			LGFolk::OverTalk(C, P); // (part 13, "folk": who speaks stands as the coast's people stand, under the talk body's hands and head)
		}
		// (part 13, "folk": on her heels by the chair, or standing and waiting: set bone by bone, no clip. LGFolkRuntime.h)
		else if (LGFolk::Dress(C, P)) Anim.Reset();
		// (the hollow knight's body has bones of its own: the people's standing clip pressed the Keeper and Veyr from 3.65 m to 1.82 m.
		// Not every boss body: Soldier 1 and 2 of LS_C1_Attack wear Raider0 and Raider1 and must keep their walk)
		FString ClipPath = FString::Printf(TEXT("/Game/Characters/Anims/Retargeted/%s.%s"), *Anim, *Anim);
		if (const USkeletalMesh* BossMesh = C->GetSkeletalMeshAsset(); BossMesh && BossMesh->GetName() == TEXT("SKM_Hollow") && Anim.EndsWith(TEXT("_Idle_Loop")))
			ClipPath = TEXT("/Game/Characters/V06/Hollow/Anims/A_Hollow_Idle.A_Hollow_Idle");
		if (!Anim.IsEmpty())
			if (UAnimSequenceBase* Clip = LoadObject<UAnimSequenceBase>(nullptr, *ClipPath, nullptr, LOAD_NoWarn | LOAD_Quiet))
			{
				C->PlayAnimation(Clip, true);
				// Part 2 (Chapter V): "rate": 0 holds a person on one frame of the clip (Kessa's citizens stopped mid-step),
				// "at": seconds into it
				double Rate = 1.0, AtSec = 0.0;
				if (P->TryGetNumberField(TEXT("rate"), Rate)) C->SetPlayRate(static_cast<float>(Rate));
				if (P->TryGetNumberField(TEXT("clipAt"), AtSec)) C->SetPosition(static_cast<float>(AtSec), false);
				if (Sea) Sea->NotePerson(P, Body);
				// The camera can cut to the new speaker in this very tick,
				// before its skeletal component has ever ticked.
				C->TickAnimation(0.f, false);
				C->RefreshBoneTransforms();
			}
		const FString Who = P->GetStringField(TEXT("name"));
		ULGPeopleStop::Name(Body, Who);
		if (bWait)
		{
			WaitPeople.Add(Who, Body);
			// (part 12: made anew in the middle of a scene, he goes on talking: his lines were given to the body before)
			if (bCutPlaying) Talk.Take(Who, Body);
			UE_LOG(LogLastGod, Log, TEXT("Chapter: %s waits (%s) at %s"), *Who, *Mesh, *From.ToCompactString());
			continue;
		}
		bool bStay = false;
		if (P->TryGetBoolField(TEXT("stay"), bStay) && bStay)
		{
			StayNames.Add(Who);
			FString Rest;
			if (P->TryGetStringField(TEXT("stayAnim"), Rest)) StayAnims.Add(Who, Rest);
		}
		if (!BossKey.IsEmpty()) BossPeople.Add(Who);
		CutPeople.Add(Who, Body);
		CutActors.AddUnique(Body);
		// ("rise_s" times a person's move on its own: Mardun bursts up through the ice in 0.8 s, not over 60% of the scene)
		double RiseS = 0.0, RiseAfter = 0.0;
		P->TryGetNumberField(TEXT("rise_s"), RiseS);
		P->TryGetNumberField(TEXT("rise_after"), RiseAfter);
		CutMoves.Add({ Body, From, To, static_cast<float>(RiseS), static_cast<float>(RiseAfter), FString() });
		// ("groundAll"): somebody who walks far keeps his feet on the ground all the way. From end to end in a straight line
		// three men of the Pale Host went 37 to 53 cm over the hollow between them
		if (bool bAll = false; P->TryGetBoolField(TEXT("groundAll"), bAll) && bAll) Body->Tags.AddUnique(TEXT("LGGroundAll"));
		// (and the clip they set off in, and the one they stand in once there)
		if (FString MoveClip; P->TryGetStringField(TEXT("moveAnim"), MoveClip) && !MoveClip.IsEmpty())
		{
			const LGCore::BeatHold::FClipTimes Times = LGCore::BeatHold::ClipTimes(static_cast<float>(RiseAfter), static_cast<float>(RiseS), CutSeconds);
			CutAnims.Add({ Body, Times.Move, MoveClip });
			if (FString RestClip; P->TryGetStringField(TEXT("restAnim"), RestClip) && !RestClip.IsEmpty()) CutAnims.Add({ Body, Times.Rest, RestClip });
		}
		// ("mistUntil": seconds into the scene: from then on the cold mist about a boss is gone, set where the film is cut: a
		// face the words are about, seen without it)
		if (double MistS = 0.0; P->TryGetNumberField(TEXT("mistUntil"), MistS)) CutMists.Add({ Body, static_cast<float>(MistS) });
		UE_LOG(LogLastGod, Log, TEXT("Chapter: %s: %s (%s) at %s"), *CutName, *Who, *Mesh, *From.ToCompactString());
	}
}

void ALGChapterDirector::TickCutAnims()
{
	for (int32 I = 0; I < CutAnims.Num(); )
	{
		if (!LGCore::BeatHold::ClipDue(CutAnims[I].At, CutsceneTime)) { ++I; continue; }
		const FCutAnim Due = CutAnims[I];
		CutAnims.RemoveAt(I);
		ASkeletalMeshActor* Body = Cast<ASkeletalMeshActor>(Due.Who.Get());
		USkeletalMeshComponent* C = Body ? Body->GetSkeletalMeshComponent() : nullptr;
		if (!C) continue;
		// (loaded ahead with the chapter, CollectBeatAssets)
		if (UAnimSequenceBase* Clip = LoadObject<UAnimSequenceBase>(nullptr, *FString::Printf(TEXT("/Game/Characters/Anims/Retargeted/%s.%s"), *Due.Clip, *Due.Clip), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			C->PlayAnimation(Clip, true);
			C->SetPlayRate(1.f);
			// (never a frame in the bind pose between the two clips)
			C->TickAnimation(0.f, false);
			C->RefreshBoneTransforms();
			UE_LOG(LogLastGod, Log, TEXT("Chapter: %s: %s plays %s at %.2f s"), *CutName, *Body->GetName(), *Due.Clip, CutsceneTime);
		}
		else UE_LOG(LogLastGod, Warning, TEXT("Chapter: %s: no clip %s"), *CutName, *Due.Clip);
	}
}

void ALGChapterDirector::SolidifyScene(bool bOn)
{
	if (!bOn)
	{
		for (const TWeakObjectPtr<UPrimitiveComponent>& C : SceneSolid)
			if (C.IsValid())
			{
				// (a prop on the guard's props channel keeps it, and only stops blocking the lens)
				if (C->GetCollisionResponseToChannel(LGUE3::PropsChannel) == ECR_Block) C->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
				else C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			}
		SceneSolid.Reset();
		return;
	}
	TArray<FVector> Centers;
	if (const ALGCharacter* Hero = Arin()) Centers.Add(Hero->GetActorLocation());
	for (const FCutMove& M : CutMoves) if (M.Who.IsValid()) Centers.Add(M.Who->GetActorLocation());
	const double T0 = FPlatformTime::Seconds();
	for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
	{
		UStaticMeshComponent* C = *It;
		if (!C || C->GetWorld() != GetWorld() || !C->IsRegistered() || !C->IsVisible() || C->bHiddenInGame || C->IsA<UInstancedStaticMeshComponent>()) continue;
		// (the solid scenery among them also blocks bodies now, query and physics: still one of the guard's props)
		const ECollisionEnabled::Type En = C->GetCollisionEnabled();
		const bool bPropsOnly = (En == ECollisionEnabled::QueryOnly || En == ECollisionEnabled::QueryAndPhysics) && C->GetCollisionResponseToChannel(LGUE3::PropsChannel) == ECR_Block && C->GetCollisionResponseToChannel(ECC_Camera) == ECR_Ignore;
		if ((C->GetCollisionEnabled() != ECollisionEnabled::NoCollision && !bPropsOnly) || !C->GetStaticMesh() || !C->GetBodySetup()) continue;
		const float R = C->Bounds.SphereRadius;
		if (R < 40.f || R > 4000.f) continue;
		bool bNear = false;
		for (const FVector& P : Centers) if (FVector::Dist(P, C->Bounds.Origin) < 2500.f + R) { bNear = true; break; }
		if (!bNear) continue;
		C->SetCollisionObjectType(ECC_WorldStatic);
		if (!bPropsOnly) C->SetCollisionResponseToAllChannels(ECR_Ignore);
		C->SetCollisionResponseToChannel(ECC_Camera, ECR_Block);
		if (!bPropsOnly || En != ECollisionEnabled::QueryAndPhysics) C->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		SceneSolid.Add(C);
	}
	UE_LOG(LogLastGod, Log, TEXT("Chapter: %s: %d props without collision block the lens for the scene (%.1f ms)"), *CutName, SceneSolid.Num(), (FPlatformTime::Seconds() - T0) * 1000.0);
}

void ALGChapterDirector::PlaySequenceByName(const FString& Name, float Seconds)
{
	TSharedPtr<FJsonObject> A = MakeShared<FJsonObject>();
	A->SetStringField(TEXT("sequence"), Name);
	A->SetNumberField(TEXT("seconds"), Seconds);
	PlaySequence(A);
}

static TAutoConsoleVariable<int32> CVarFaceAfter(TEXT("lg.FaceAfter"), 1, TEXT("1.0.51: a scene with \"faceAfter\" gives Arin back turned to what comes; 0: as 1.0.50, turned as the scene left him"));
namespace { void SetArinYaw(ALGCharacter* Hero, float Yaw); } // (below, with the staging)

void ALGChapterDirector::EndSequence(bool bSkipped)
{
	// (a natural end arrives with CutsceneLeft already run out)
	const bool bWasPlaying = bCutPlaying;
	// seen to its end, not skipped and not cut off by a respawn (the stage's own clock may end it a moment early)
	if (bWasPlaying && !bSkipped && CutsceneLeft < 0.25f)
	{
		const FString Key = UTF8_TO_TCHAR(LGCore::Flow::SeenKey(Chapter, TCHAR_TO_UTF8(*CutName)).c_str());
		UE_LOG(LogLastGod, Log, TEXT("Chapter: %s played to its end (%s)"), *CutName, *Key);
		LGEventsRuntime::SceneSeen(Chapter, Key);
	}
	bCutPlaying = false;
	if (bIntroTitle) { TitleTime = -1.f; bIntroTitle = false; }
	CutsceneLeft = 0.f;
	CutMusic.Reset();
	if (GrowIn > 0.f) GrowGateSeal(0.2f); // (a skipped scene leaves a closed gate)
	if (bWasPlaying)
		if (ULGMusicSubsystem* M = ULGMusicSubsystem::Get(this)) M->CinemaEnd(CutName, bSkipped);
	if (bSkipped) StopLineVoice();
	if (bWasPlaying && bSkipped && bForgeShown && ForgeFrom > 0.f && CutsceneTime < ForgeFrom)
		for (const FLGLine& L : CutLines)
			if (L.At >= ForgeFrom) Queue.Add(L);
	CutLines.Reset();
	CutFades.Reset();
	CutRaises.Reset();
	CutKeep.Reset();
	CutFaces.Reset();
	// (a skipped scene's actions still happen, all but its title: the light goes north, the man is no longer blue)
	{
		const TArray<TPair<float, TSharedPtr<FJsonObject>>> Left = MoveTemp(CutDo);
		CutDo.Reset();
		for (const TPair<float, TSharedPtr<FJsonObject>>& D : Left) if (!D.Value->HasField(TEXT("title"))) RunAction(D.Value);
	}
	// (a scene that ends in black stays black: Part 1's end follows the dark)
	if (bCutFaded && DarkTo < 0.99f) { bCutFaded = false; Darkness = 0.f; }
	SolidifyScene(false);
	// (the scene's talk is over; a person who stays rests with their hands down)
	Talk.End();
	// a person who stays after the scene waits where it left them (the next scene's own takes their place)
	for (const FString& Name : StayNames)
		if (const TWeakObjectPtr<AActor>* P = CutPeople.Find(Name); P && P->IsValid())
		{
			WaitPeople.Add(Name, *P);
			CutMoves.RemoveAll([P](const FCutMove& M) { return M.Who == *P; });
			// (Saska stops talking when the talk is over: she waits at her door in a plain idle)
			if (const FString* Rest = StayAnims.Find(Name))
				if (ASkeletalMeshActor* Body = Cast<ASkeletalMeshActor>(P->Get()))
					if (UAnimSequenceBase* Clip = LoadObject<UAnimSequenceBase>(nullptr, *FString::Printf(TEXT("/Game/Characters/Anims/Retargeted/%s.%s"), **Rest, **Rest), nullptr, LOAD_NoWarn | LOAD_Quiet))
						Body->GetSkeletalMeshComponent()->PlayAnimation(Clip, true);
		}
	StayNames.Reset();
	StayAnims.Reset();
	for (const FString& Name : BossPeople)
		if (const TWeakObjectPtr<AActor>* P = CutPeople.Find(Name); P && P->IsValid()) SceneBossAt.Add(Name, (*P)->GetActorLocation());
	BossPeople.Reset();
	for (const FCutMove& M : CutMoves) if (M.Who.IsValid()) M.Who->Destroy();
	CutMoves.Reset();
	CutMists.Reset();
	CutAnims.Reset();
	CutPeople.Reset();
	SceneFocal.Reset();
	SceneFocalName.Reset();
	// (lg.FaceAfter): "faceAfter": the way he looks as play begins, toward the men who come and not where the last lens
	// stood; "blendAfter": the lens's seconds back to him (0.6; longer where it comes from far off)
	double FaceAfter = 0.0, BackS = 0.4;
	const bool bFaceAfter = CVarFaceAfter.GetValueOnGameThread() != 0 && bWasPlaying && !bCutShort && StageAction.IsValid() && StageAction->TryGetNumberField(TEXT("faceAfter"), FaceAfter);
	if (bFaceAfter && !StageAction->TryGetNumberField(TEXT("blendAfter"), BackS)) BackS = 0.6;
	const bool bBlendTold = bFaceAfter && StageAction->HasField(TEXT("blendAfter"));
	StageAction.Reset();
	bFocalPending = bStartAudit = bFocalLineAudit = false;
	// (phone 168: a scene skipped on a retry ended Arin's walk onto his mark before it began, leaving him 2.5 m short,
	// 19.5 m from Mardun, out of his leap: he stands on the mark)
	if (WalkLeft > 0.f)
		if (ALGCharacter* Hero = Arin()) { LGSolid::Place(Hero, WalkMark, nullptr, 0.f); if (UCharacterMovementComponent* Mv = Hero->GetCharacterMovement()) Mv->StopMovementImmediately(); }
	WalkLeft = 0.f;
	// (once a scene, here at its end: on how many of its frames the film was set back, LGCore::Flow::FilmHeld)
	if (FilmHolds > 0) UE_LOG(LogLastGod, Log, TEXT("Chapter: %s: the film was set back to the scene's clock on %d frames of this scene, never more than %.2f s ahead of it"), *CutName, FilmHolds, LGCore::Flow::FilmLeadMost + LGCore::Flow::FilmLeadSlack);
	FilmHolds = 0;
	if (SequencePlayer) SequencePlayer->Stop();
	if (SequenceActor) SequenceActor->Destroy();
	SequencePlayer = nullptr;
	SequenceActor = nullptr;
	// (lg.CleanCuts: straight back to Arin; the blend below then has nothing left to do)
	if (ALGCharacter* Hero = CleanCuts() ? Arin() : nullptr)
		if (APlayerController* PC = Cast<APlayerController>(Hero->GetController())) PC->SetViewTarget(Hero);
	LineLeft = 0.f;
	StowForScene(nullptr);
	LightsForScene(nullptr);
	if (ALGCharacter* Hero = Arin())
	{
		if (bFaceAfter)
		{
			SetArinYaw(Hero, static_cast<float>(FaceAfter));
			UE_LOG(LogLastGod, Log, TEXT("Chapter: %s ends%s, Arin looks %.0f, the lens back in %.1f s"), *CutName, bSkipped ? TEXT(" (skipped)") : TEXT(""), FaceAfter, BackS);
		}
		Hero->SetCinematic(false);
		if (APlayerController* PC = Cast<APlayerController>(Hero->GetController())) PC->SetViewTargetWithBlend(Hero, FMath::Clamp(static_cast<float>(BackS), 0.f, 1.5f));
	}
	// (the end of this tick looks whether play begins here, and where to: the next beat, with its goal, begins in it)
	bViewAfter = bWasPlaying && LGUE3::ViewAfterOn();
	bViewKeepsYaw = bFaceAfter;
	bViewBlends = bBlendTold;
}

float ALGChapterDirector::RunScene(const FString& Name, float From)
{
	const TSharedPtr<FJsonObject>* Scenes = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* Actions = nullptr;
	if (!Root.IsValid() || !Root->TryGetObjectField(TEXT("scenes"), Scenes) || !(*Scenes)->TryGetArrayField(Name, Actions)) return 0.f;
	float Seconds = 0.f;
	for (const TSharedPtr<FJsonValue>& V : *Actions)
		if (const TSharedPtr<FJsonObject> A = V->AsObject())
			Seconds += static_cast<float>(SecondsOf(A, 0.0));
	// the scene's sequence opens From seconds in (PlaySequence; a time that would leave almost nothing is ignored)
	SceneFrom = From;
	SceneOpenedAt = 0.f;
	// QA (LGStoryTour): Chapter I's scenes too find Arin turned a random way
	if (LGStoryTour::RandomYaw())
		if (ALGCharacter* Hero = Arin()) { const float TurnYaw = Hero->GetActorRotation().Yaw + LGStoryTour::NextYaw(); Hero->SetActorRotation(FRotator(0.f, TurnYaw, 0.f)); if (AController* Ctl = Hero->GetController()) Ctl->SetControlRotation(FRotator(-6.f, TurnYaw, 0.f)); }
	RunActions(Actions);
	SceneFrom = 0.f;
	return FMath::Max(0.f, Seconds - SceneOpenedAt);
}

static USoundBase* VoiceTake(const FString& Voice)
{
	return Voice.IsEmpty() ? nullptr : LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/Audio/Voice/%s.%s"), *Voice, *Voice), nullptr, LOAD_NoWarn | LOAD_Quiet);
}

float ALGChapterDirector::CardLineSeconds(const FString& Scene, const FString& Voice) const
{
	const USoundBase* V = VoiceTake(Voice);
	return V ? V->GetDuration() : 0.f;
}

bool ALGChapterDirector::SayOnCard(const FString& Scene, const FString& Voice)
{
	const TSharedPtr<FJsonObject>* Scenes = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* Actions = nullptr;
	if (InCutscene() || LineLeft > 0.f || !Root.IsValid() || !Root->TryGetObjectField(TEXT("scenes"), Scenes) || !(*Scenes)->TryGetArrayField(Scene, Actions)) return false;
	USoundBase* V = VoiceTake(Voice);
	if (!V) return false;
	for (const TSharedPtr<FJsonValue>& One : *Actions)
	{
		const TSharedPtr<FJsonObject> A = One->AsObject();
		const TArray<TSharedPtr<FJsonValue>>* Said = nullptr;
		if (!A || !A->TryGetArrayField(TEXT("lines"), Said)) continue;
		for (const TSharedPtr<FJsonValue>& Each : *Said)
		{
			const TArray<TSharedPtr<FJsonValue>>& L = Each->AsArray();
			if (L.Num() < 4 || L[3]->AsString() != Voice) continue;
			Line = FLGLine();
			Line.Speaker = L[1]->AsString();
			Line.Text = L[2]->AsString();
			Line.Voice = Voice;
			Line.Seconds = LineLeft = V->GetDuration() + 1.f;
			LineStart = GetWorld()->GetTimeSeconds();
			bLineVoiced = true;
			++LineCount;
			// (a 2D sound of the engine's own kind plays on while the game is paused)
			LineVoice = UGameplayStatics::SpawnSound2D(this, V, LGAudio::VoiceVolume());
			ULGMusicSubsystem::Voice(this, V);
			UE_LOG(LogLastGod, Log, TEXT("Chapter: %s of \"%s\" is said on the loading card"), *Voice, *Scene);
			return true;
		}
	}
	return false;
}

void ALGChapterDirector::EndCardLine()
{
	if (LineVoice.IsValid() && LineVoice->IsPlaying()) StopLineVoice();
	LineLeft = 0.f;
	Line = FLGLine();
}

void ALGChapterDirector::SkipCutscene()
{
	if (CutsceneLeft > 0.f) EndSequence(true);
	else if (LineLeft > 0.f) { LineLeft = 0.01f; StopLineVoice(); }
}

void ALGChapterDirector::StopLineVoice()
{
	// a skipped line stops speaking (a short fade, no click) and the music comes back up from under it
	if (UAudioComponent* Voice = LineVoice.Get(); Voice && Voice->IsPlaying()) Voice->FadeOut(LGCore::SkipVoiceFade, 0.f);
	LineVoice.Reset();
	ULGMusicSubsystem::VoiceCut(this, LGCore::SkipVoiceFade);
}

// (lg.SpawnPerFrame): a wave of eight came in one frame (eight characters built, dressed, their meshes and anim
// graphs set up, their draw states and pipelines asked for), one long frame as the fight began. The first foe still comes
// at once (so the beat's "all dead" never sees an empty wave); the rest at this many a frame. 0: all in one frame.
static TAutoConsoleVariable<int32> CVarSpawnPerFrame(TEXT("lg.SpawnPerFrame"), 0, TEXT("1.0.44: the foes a wave adds a frame after its first (0 = the whole wave at once)"), ECVF_Default);

void ALGChapterDirector::SpawnWave(const TArray<TSharedPtr<FJsonValue>>& Spawns)
{
	const int32 PerFrame = CVarSpawnPerFrame.GetValueOnGameThread();
	bool bFirst = true;
	for (const TSharedPtr<FJsonValue>& V : Spawns)
	{
		const TSharedPtr<FJsonObject> O = V->AsObject();
		if (!O) continue;
		// (a wave that comes while an earlier one is still arriving queues behind it: that one has a foe in already)
		if (PerFrame <= 0 || (bFirst && PendingSpawns.IsEmpty())) { if (SpawnOne(O)) bFirst = false; continue; }
		PendingSpawns.Add(O);
	}
}

void ALGChapterDirector::SpawnPending()
{
	const int32 PerFrame = FMath::Max(1, CVarSpawnPerFrame.GetValueOnGameThread());
	for (int32 N = 0; N < PerFrame && !PendingSpawns.IsEmpty(); )
	{
		const TSharedPtr<FJsonObject> O = PendingSpawns[0];
		PendingSpawns.RemoveAt(0);
		if (SpawnOne(O)) ++N;
	}
}

bool ALGChapterDirector::SpawnOne(const TSharedPtr<FJsonObject>& O)
{
	ALGGameMode* Mode = GetWorld()->GetAuthGameMode<ALGGameMode>();
	if (!Mode) return false;
	{
		double X, Z;
		if (!O || !Num2(O, TEXT("at"), X, Z)) return false;
		// "atScene": the boss stands up where its scene's body stood (JS x = world y, JS z = -world x), within
		// LGCore::Stage::AtSceneMaxMetres of its mark (the mark is held clear of the scenery: Tests/spawn_clear_test.py);
		// "at" when the scene did not play (a start or retry past it) or its body stood farther off
		FString AtScene;
		if (O->TryGetStringField(TEXT("atScene"), AtScene))
			if (const FVector* W = SceneBossAt.Find(AtScene))
			{
				const double SX = W->Y / 100.0, SZ = -W->X / 100.0;
				const bool bNear = FMath::Sqrt(FMath::Square(SX - X) + FMath::Square(SZ - Z)) <= LGCore::Stage::AtSceneMaxMetres;
				UE_LOG(LogLastGod, Log, TEXT("Chapter: %s's scene body stood at (%.2f, %.2f), its mark (%.2f, %.2f): %s"), *AtScene, SX, SZ, X, Z, bNear ? TEXT("spawns where the body stood") : TEXT("too far off, spawns at its mark"));
				if (bNear) { X = SX; Z = SZ; }
			}
		double Hp = 75.0;
		O->TryGetNumberField(TEXT("hp"), Hp);
		// ("look": the body he wears, LGEnemy's LookOverride: the Drumback's guards are the film's plain men)
		FString Look;
		O->TryGetStringField(TEXT("look"), Look);
		ALGEnemy* E = Mode->SpawnFoe(KindOf(O->GetStringField(TEXT("kind"))), X, Z, static_cast<float>(Hp), Look);
		if (!E) return false;
		bool bRise = false;
		double Taller = 1.0;
		O->TryGetNumberField(TEXT("scale"), Taller); // (from deeper, or the head of a big one looks out of the snow)
		if (O->TryGetBoolField(TEXT("rise"), bRise) && bRise) E->RiseFromBelow(static_cast<float>(FMath::Max(1.0, Taller)));
		// "signature": false, its scene showed it (no signature-move shot after it)
		bool bSig = true;
		if (O->TryGetBoolField(TEXT("signature"), bSig) && !bSig)
		{
			E->SkipSignature();
			UE_LOG(LogLastGod, Log, TEXT("Chapter: %s: no signature shot (its scene showed it)"), *E->GetName());
		}
		// Book Two: its plate's name, a boss flag (the boss bar, no launch) and a size
		FString Name;
		if (O->TryGetStringField(TEXT("name"), Name)) E->NameOverride = FText::FromString(Name);
		bool bBoss = false;
		if (O->TryGetBoolField(TEXT("boss"), bBoss) && bBoss) E->bBossOverride = true;
		// "lastScene": his finish kept and his body held through his own last scene, ALGEnemy::HoldsForScene
		bool bLastScene = false;
		if (O->TryGetBoolField(TEXT("lastScene"), bLastScene) && bLastScene) E->bLastSceneOverride = true;
		double Sc = 1.0;
		if (O->TryGetNumberField(TEXT("scale"), Sc) && Sc > 0.2) E->SetActorScale3D(E->GetActorScale3D() * static_cast<float>(Sc));
		// v2: "shell": a Rimeshell (blades glance off its ice-stone shell; the Warden's hammer cracks it)
		bool bShell = false;
		if (O->TryGetBoolField(TEXT("shell"), bShell) && bShell) E->MakeShelled();
		Wave.Add(E);
		if (Sea) Sea->NoteFoe(O, E);
	}
	return true;
}

ALGEnemy* ALGChapterDirector::SpawnFoeFromJson(const TSharedPtr<FJsonObject>& O)
{
	const int32 Before = Wave.Num();
	return SpawnOne(O) && Wave.Num() > Before ? Wave.Last().Get() : nullptr;
}

FText ALGChapterDirector::GetObjective() const
{
	if (const ALGDrumback* Db = Drumback.Get(); Db && !Db->IsDone())
	{
		const FString DbLine = Db->ObjectiveLine();
		if (!DbLine.IsEmpty()) return FText::FromString(DbLine);
	}
	if (const ALGDrakeFight* Df = DrakeFight.Get(); Df && !Df->IsDone())
	{
		const FString FightLine = Df->ObjectiveLine();
		if (!FightLine.IsEmpty()) return FText::FromString(FightLine);
	}
	return Objective;
}

TArray<TWeakObjectPtr<ALGEnemy>> ALGChapterDirector::Alive() const
{
	TArray<TWeakObjectPtr<ALGEnemy>> Out;
	for (const TObjectPtr<ALGEnemy>& E : Wave)
		if (IsValid(E) && !E->IsDead()) Out.Add(E.Get());
	return Out;
}

bool ALGChapterDirector::WaitsForFoes(std::vector<LGCore::Swing::P2>& OutFoes) const
{
	bool bOn = false;
	if (!Until.IsValid() || bFinished || bNextAfterScene) return false;
	if (Until->TryGetBoolField(TEXT("boss"), bOn) && bOn)
	{
		if (const ALGEnemy* Boss = BossAlive()) { OutFoes.push_back({ Boss->GetActorLocation().X / 100.0, Boss->GetActorLocation().Y / 100.0 }); return true; }
		return false;
	}
	if (!WaitsForKill()) return false;
	for (const TWeakObjectPtr<ALGEnemy>& E : Alive()) if (E.IsValid()) OutFoes.push_back({ E->GetActorLocation().X / 100.0, E->GetActorLocation().Y / 100.0 });
	// (those still to come: the rest of a wave that comes a few a frame, and the beat's second half, at their marks)
	const auto Mark = [&OutFoes](const TSharedPtr<FJsonObject>& O)
	{
		double X = 0.0, Z = 0.0;
		if (!O.IsValid() || !Num2(O, TEXT("at"), X, Z)) return;
		const FVector At = Js(X, Z);
		OutFoes.push_back({ At.X / 100.0, At.Y / 100.0 });
	};
	for (const TSharedPtr<FJsonObject>& O : PendingSpawns) Mark(O);
	if (const TSharedPtr<FJsonObject>* Then = nullptr; Halves.Waits() && Beats.IsValidIndex(Index) && Beats[Index]->TryGetObjectField(TEXT("then"), Then))
		if (const TArray<TSharedPtr<FJsonValue>>* More = nullptr; (*Then)->TryGetArrayField(TEXT("spawn"), More))
			for (const TSharedPtr<FJsonValue>& V : *More) Mark(V->AsObject());
	return !OutFoes.empty();
}

bool ALGChapterDirector::SayOnceAFight(const FString& Text)
{
	if (bFightToastSaid) return false;
	bFightToastSaid = true;
	if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>()) P->Toast(Text, ULGProgressSubsystem::Ember, 2.f);
	return true;
}

// ---- the net under a fight to the last foe (LGCore/LGFoeNet.h) ----
static TAutoConsoleVariable<int32> CVarBeatNet(TEXT("lg.BeatNet"), 1, TEXT("1.0.50: the last living foes of a fight the story waits for, all out of Arin's reach for 20 s with nothing happening, come back to ground near him, or, astray and no ground there twice, count as beaten (0: as before, the story waits for them for good)"));

// whether the lens sees a body whose middle is At (LGCore::FoeNet::InView); no lens: nobody sees
static bool NetLensSees(const UWorld* World, const FVector& At)
{
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const APlayerCameraManager* Lens = PC ? PC->PlayerCameraManager.Get() : nullptr;
	if (!Lens) return false;
	int32 ViewW = 0, ViewH = 0;
	PC->GetViewportSize(ViewW, ViewH);
	const double TanW = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Lens->GetFOVAngle(), 30.f, 170.f) * 0.5)), TanH = TanW * (ViewW > 0 && ViewH > 0 ? double(ViewH) / double(ViewW) : 1.0);
	const FRotationMatrix Axes(Lens->GetCameraRotation());
	const FVector Rel = At - Lens->GetCameraLocation();
	return LGCore::FoeNet::InView(FVector::DotProduct(Rel, Axes.GetUnitAxis(EAxis::X)) / 100.0, FVector::DotProduct(Rel, Axes.GetUnitAxis(EAxis::Y)) / 100.0, FVector::DotProduct(Rel, Axes.GetUnitAxis(EAxis::Z)) / 100.0, TanW, TanH);
}

// one at a ledge whom the lens still sees walks out of its view, to the side he is nearer to. False: it does not see him,
// or the rock hides all of him from it
static bool NetGoesRound(ALGEnemy* E)
{
	const UWorld* World = E->GetWorld();
	const FVector At = E->GetActorLocation();
	if (!NetLensSees(World, At)) return false;
	const APlayerCameraManager* Lens = World->GetFirstPlayerController()->PlayerCameraManager.Get();
	const FVector Eye = Lens->GetCameraLocation(), Right = FRotationMatrix(FRotator(0.0, Lens->GetCameraRotation().Yaw, 0.0)).GetUnitAxis(EAxis::Y);
	const double Half = E->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LGBeatNetHides), false, E);
	bool bHidden = true;
	for (const FVector& Of : { FVector(0, 0, Half + 25.0), Right * 60.0, Right * -60.0, FVector(0, 0, 15.0 - Half) })
	{
		// (only what is drawn hides him: the play area's walls, 25 m high, and other boxes nobody sees are static bodies too)
		TArray<FHitResult> Hits;
		if (bHidden) World->LineTraceMultiByObjectType(Hits, Eye, At + Of, FCollisionObjectQueryParams(ECC_WorldStatic), Q);
		bHidden = bHidden && Hits.ContainsByPredicate([](const FHitResult& H) { const UPrimitiveComponent* C = H.GetComponent(); return C && C->IsVisible() && !C->bHiddenInGame && C->GetOwner() && !C->GetOwner()->IsHidden(); });
	}
	if (!bHidden) E->GoRound(Right * LGCore::FoeNet::Aside(FVector::DotProduct(At - Eye, Right)));
	return !bHidden;
}

// the fight waits for its last foe: "kill", or (part 12) a "kill" that is one of "all" and still open
bool ALGChapterDirector::WaitsForKill() const
{
	bool bKill = false;
	return Until.IsValid() && ((Until->TryGetBoolField(TEXT("kill"), bKill) && bKill) || (Sea && Sea->WaitsForKill()));
}

void ALGChapterDirector::TickFoeNet(float Dt)
{
	const ALGCharacter* Hero = Arin();
	const bool bOn = CVarBeatNet.GetValueOnGameThread() != 0 && Hero && Hero->GetHealth() && !Hero->GetHealth()->IsDead() && !Hero->IsCinematic() && !Hero->IsFallDying()
		&& CutsceneLeft <= 0.f && PendingSpawns.IsEmpty() && AfterSceneSpawns.IsEmpty() && WaitsForKill() && !(Sea && Sea->NetRests())
		&& !LGStoryTour::HoldsBeats() && !LGLookTour::HoldsBeats() && !LGCameraQA::Active();
	if (!bOn) { FoeNet.Reset(); NetDue.Reset(); return; }
	const TArray<TWeakObjectPtr<ALGEnemy>> Living = Alive();
	const double Feet = Hero->GetActorLocation().Z - Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	bool bWalled = false;
	std::vector<LGCore::FoeNet::Foe> Now;
	Now.reserve(Living.Num());
	for (const TWeakObjectPtr<ALGEnemy>& E : Living)
	{
		if (!E.IsValid()) continue;
		if (E->HoldsForScene()) { FoeNet.Reset(); NetDue.Reset(); return; } // (never a boss, and none of his while he lives)
		LGCore::FoeNet::Foe F;
		F.Id = static_cast<int>(E->GetUniqueID());
		F.PlanM = FVector::Dist2D(E->GetActorLocation(), Hero->GetActorLocation()) / 100.0;
		F.UpM = (E->GetActorLocation().Z - E->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - Feet) / 100.0;
		F.bStrikes = E->IsPressing();
		F.bShoots = E->IsRangedPressing();
		F.bBusy = E->IsBusy();
		F.bWaits = E->GetFoeState() == ELGFoeState::Idle;
		F.bWalled = E->IsWalledOff() && FMath::Abs(F.UpM) < LGCore::FoeNet::HighM; // (deeper than that: as before)
		bWalled |= F.bWalled;
		Now.push_back(F);
	}
	// (a blow from under a ledge that did reach him: the fight goes on)
	const float WasHealth = NetHealth;
	NetHealth = Hero->GetHealth()->GetHealth();
	if (bWalled && NetHealth < WasHealth - 0.01f) { FoeNet.Reset(); NetDue.Reset(); }
	// (the fight goes on again: whoever was due stays where he is)
	for (const LGCore::FoeNet::Foe& F : Now) if (LGCore::FoeNet::InTheFight(F)) { NetDue.Reset(); break; }
	if (FoeNet.Step(Dt, Hero->GetCharacterMovement()->IsMovingOnGround(), Now))
		for (const TWeakObjectPtr<ALGEnemy>& E : Living)
			if (E.IsValid() && !E->IsDead())
			{
				NetDue.AddUnique(E);
				if (NetLensSees(GetWorld(), E->GetActorLocation()))
					UE_LOG(LogLastGod, Log, TEXT("LGBeat net: %s: %s (%s) out of reach for %.0f s, at %s: in the lens's view, he goes once the lens no longer sees him"), *BeatId, *E->GetName(), *E->LookKey(), LGCore::FoeNet::WaitS, *E->GetActorLocation().ToCompactString());
			}
	// (the places are looked for round his feet: jumping or on the chain he has none, and a miss there would count towards beaten)
	if (!Hero->GetCharacterMovement()->IsMovingOnGround()) return;
	TArray<FVector> Taken;
	for (int32 I = NetDue.Num() - 1; I >= 0; --I)
	{
		const TWeakObjectPtr<ALGEnemy> E = NetDue[I];
		if (!E.IsValid() || E->IsDead()) { NetDue.RemoveAt(I); continue; }
		const FVector Was = E->GetActorLocation();
		// (where the lens sees him he does not vanish: he goes the first frame it does not)
		// (at a ledge the lens may stand for good as it stands, so he goes round and out of its view himself)
		if (E->IsWalledOff() && FMath::Abs(E->GetActorLocation().Z - E->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - Feet) < LGCore::FoeNet::HighM * 100.0) { if (NetGoesRound(E.Get())) continue; }
		else if (NetLensSees(GetWorld(), Was)) continue;
		NetDue.RemoveAt(I);
		const double AwayM = FVector::Dist2D(Was, Hero->GetActorLocation()) / 100.0, UpM = (Was.Z - Hero->GetActorLocation().Z) / 100.0;
		FVector To;
		const bool bBack = NetSpot(E.Get(), Taken, To) && E->ComeBackAt(To);
		if (bBack) Taken.Add(To);
		const bool bBeaten = !bBack && LGCore::FoeNet::CountsAsBeaten(++E->NetMissed, FVector::Dist2D(Was, E->GetHome()) / 100.0, (Was.Z - E->GetHome().Z) / 100.0);
		UE_LOG(LogLastGod, Log, TEXT("LGBeat net: %s: %s (%s) out of reach for %.0f s, %.0f m away and %.1f m %s Arin, at %s: %s"), *BeatId, *E->GetName(), *E->LookKey(), LGCore::FoeNet::WaitS, AwayM, FMath::Abs(UpM), UpM < 0.0 ? TEXT("under") : TEXT("over"), *Was.ToCompactString(),
			bBack ? *FString::Printf(TEXT("back at %s"), *To.ToCompactString()) : bBeaten ? TEXT("no ground for him near Arin, he counts as beaten") : TEXT("no ground for him near Arin now, he waits"));
		if (bBeaten) E->CountAsBeaten();
	}
}

bool ALGChapterDirector::NetSpot(ALGEnemy* Foe, const TArray<FVector>& Taken, FVector& OutAt) const
{
	namespace FN = LGCore::FoeNet;
	const ALGCharacter* Hero = Arin();
	if (!Hero || !Foe) return false;
	const FVector Feet = Hero->GetActorLocation() - FVector(0, 0, Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	// (the lens: its look on the plan is "ahead", and a place it sees is never taken; without one, Arin's own look)
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const APlayerCameraManager* Lens = PC ? PC->PlayerCameraManager.Get() : nullptr;
	FVector Ahead = (Lens ? Lens->GetCameraRotation().Vector() : Hero->GetActorForwardVector()).GetSafeNormal2D();
	if (Ahead.IsNearlyZero()) Ahead = Hero->GetActorForwardVector().GetSafeNormal2D();
	const FVector Side(-Ahead.Y, Ahead.X, 0.0);
	const double Half = Foe->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const ALGPlayBounds* Bounds = ALGPlayBounds::Get(GetWorld());
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LGBeatNet), false, Foe);
	Q.AddIgnoredActor(Hero);
	for (const TWeakObjectPtr<ALGEnemy>& E : Alive()) if (E.IsValid()) Q.AddIgnoredActor(E.Get());
	for (int32 K = 0; K < FN::Spots; ++K)
	{
		const FN::Spot S = FN::SpotOf(K);
		const FVector Way = Ahead * (S.AheadM * 100.0) + Side * (S.SideM * 100.0);
		const double WayM = Way.Size2D() / 100.0;
		double EndM = 0.0;
		// (what a body stands on, looked for from the height of his head)
		const auto Ground = [&](double M, double& UpM)
		{
			const FVector P = Feet + Way * (M / WayM);
			FHitResult Hit;
			if (!GetWorld()->LineTraceSingleByChannel(Hit, P + FVector(0, 0, 210.0), P - FVector(0, 0, 210.0), ECC_Pawn, Q) || Hit.bStartPenetrating || Hit.ImpactNormal.Z < 0.7) return false;
			UpM = (Hit.ImpactPoint.Z - Feet.Z) / 100.0;
			return true;
		};
		if (!FN::WayHolds(WayM, Ground, EndM)) continue;
		const FVector At = Feet + Way + FVector(0, 0, EndM * 100.0 + Half + 3.0);
		if (Bounds && Bounds->HasArea() && Bounds->OutsideBy(At) > 0.f) continue;
		if (NetLensSees(GetWorld(), At)) continue;
		if (Taken.ContainsByPredicate([&At](const FVector& T) { return FVector::Dist2D(T, At) < 160.0; })) continue;
		if (LGSolid::Blocked(Foe, At)) continue;
		// (his body along the way, knee-high over it: no wall, no fence between them)
		const FVector Lift(0, 0, 45.0);
		if (!LGSolid::PathClear(Foe, Feet + FVector(0, 0, Half + 3.0) + Lift, At + Lift)) continue;
		OutAt = At;
		return true;
	}
	return false;
}

#if !UE_BUILD_SHIPPING
// QA, the proof runs of the falls (never in a shipping build), once a run, a second into the beat named:
//   -devQAFoeOver=<beat>    its living foes are set down on the near lip of the nearest swing post's gap; half a second later they go
//                          over it, one pushed as a runner goes, the next thrown as a launched body goes
//   -devQAPostWaits=<beat>  Arin stands on that lip, his face to the post, and presses PULL; the bot plays on from there
void ALGChapterDirector::TickFallQA()
{
	static const FString Over = [] { FString S; FParse::Value(LGLaunch::Line(), TEXT("devQAFoeOver="), S); return S; }();
	static const FString Press = [] { FString S; FParse::Value(LGLaunch::Line(), TEXT("devQAPostWaits="), S); return S; }();
	if (FallQAStep >= 2 || (Over.IsEmpty() && Press.IsEmpty())) return;
	ALGCharacter* Hero = Arin();
	if (!Hero || CutsceneLeft > 0.f || BeatTime < 1.f || !PendingSpawns.IsEmpty() || (BeatId != Over && BeatId != Press)) return;
	const TArray<TWeakObjectPtr<ALGEnemy>> Living = Alive();
	const ALGTetherAnchor* Post = nullptr;
	for (TActorIterator<ALGTetherAnchor> It(GetWorld()); It; ++It)
		if (It->IsOverGap() && (!Post || FVector::Dist2D(It->GetActorLocation(), Hero->GetActorLocation()) < FVector::Dist2D(Post->GetActorLocation(), Hero->GetActorLocation()))) Post = *It;
	FVector Lip, Out;
	if (!Post || !Post->NearLip(Lip, Out)) { FallQAStep = 2; UE_LOG(LogLastGod, Warning, TEXT("FallQA: %s: no post over a gap with a near lip"), *BeatId); return; }
	const FVector Side(-Out.Y, Out.X, 0.0);
	if (FallQAStep == 0)
	{
		if (Living.IsEmpty()) return;
		FallQAStep = 1;
		FallQAAt = BeatTime;
		if (BeatId == Over)
			for (int32 I = 0; I < Living.Num(); ++I)
			{
				ALGEnemy* E = Living[I].Get();
				E->ForgetFall();
				const bool bSet = LGSolid::Place(E, Lip + Side * (130.0 * (I - (Living.Num() - 1) * 0.5)) + FVector(0, 0, E->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 5.0), nullptr, 150.f);
				UE_LOG(LogLastGod, Log, TEXT("FallQA: %s: %s (%s) set on the near lip of %s at %s: %s"), *BeatId, *E->GetName(), *E->LookKey(), *Post->GetName(), *E->GetActorLocation().ToCompactString(), bSet ? TEXT("yes") : TEXT("NO"));
			}
		else
		{
			const FRotator Face(0.f, Out.Rotation().Yaw, 0.f);
			LGSolid::Place(Hero, Lip + FVector(0, 0, Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 5.0), &Face, 150.f);
			UE_LOG(LogLastGod, Log, TEXT("FallQA: %s: Arin at %s before %s, %d foes alive, the post %s; PULL"), *BeatId, *Hero->GetActorLocation().ToCompactString(), *Post->GetName(), Living.Num(), Post->Offers(Hero->GetActorLocation()) ? TEXT("offers") : TEXT("does not offer"));
			Hero->BotPress(TEXT("IA_Tether")); // (the phone's PULL)
			Hero->BotRelease(TEXT("IA_Tether"));
		}
		return;
	}
	if (BeatTime < FallQAAt + 0.5f) return;
	FallQAStep = 2;
	if (BeatId == Over)
		for (int32 I = 0; I < Living.Num(); ++I)
		{
			ALGEnemy* E = Living[I].Get();
			if (I % 2) { E->ForceAir(0.f, 4.f); E->GetCharacterMovement()->Velocity += Out * 650.0; }
			else E->LaunchCharacter(Out * 650.0 + FVector(0, 0, 350.0), true, true);
			UE_LOG(LogLastGod, Log, TEXT("FallQA: %s: %s (%s) goes over the lip %s"), *BeatId, *E->GetName(), *E->LookKey(), I % 2 ? TEXT("thrown") : TEXT("pushed"));
		}
	else UE_LOG(LogLastGod, Log, TEXT("FallQA: %s: half a second after PULL Arin is at %s, %s"), *BeatId, *Hero->GetActorLocation().ToCompactString(), Hero->GetCharacterMovement()->IsMovingOnGround() ? TEXT("on the ground") : TEXT("ON THE CHAIN"));
}
#endif

ALGEnemy* ALGChapterDirector::BossAlive() const
{
	for (const TObjectPtr<ALGEnemy>& E : Wave)
		if (IsValid(E) && E->IsBoss() && !E->IsDead()) return E.Get();
	return nullptr;
}

void ALGChapterDirector::OnFoeKilled(ALGEnemy*) {}

// (A9, A20; LGCore/LGBeatHold.h): the press that takes its time, and what it breaks
void ALGChapterDirector::GrowGateSeal(float Seconds)
{
	GrowIn = -1.f;
	if (ALGThornSeal* W = GrowSeal.Get())
	{
		W->Regrow(Seconds);
		LGAudio::Event(this, TEXT("thorn_erupt"), W->GetActorLocation(), 1.f, TEXT("the thorns close the gate"));
	}
	GrowSeal.Reset();
}

void ALGChapterDirector::TickWork(float Dt)
{
	const TArray<TSharedPtr<FJsonValue>>* At = nullptr;
	if (WorkLeft > 0.f)
	{
		const float Was = WorkLeft;
		WorkLeft -= Dt;
		const bool bBreaks = Until.IsValid() && Until->TryGetArrayField(TEXT("breaks"), At) && At && At->Num() >= 2;
		if (bBreaks && LGCore::BeatHold::SwingStarts(Was, WorkLeft))
			if (ALGCharacter* Hero = Arin()) LGAnim::Play(Hero, TEXT("H1"), 0.98f);
		if (WorkLeft <= 0.f)
		{
			bInteracted = true;
			if (bBreaks)
			{
				// (what an earlier press has not seen down yet goes at once)
				for (; Broken < Breaking.Num(); ++Broken) BreakAt(Breaking[Broken]);
				Breaking.Reset();
				for (int32 I = 0; I + 1 < At->Num(); I += 2) Breaking.Add(FVector2D((*At)[I]->AsNumber(), (*At)[I + 1]->AsNumber()));
				Broken = 0;
				BreakingFor = 0.f;
			}
		}
	}
	if (Broken < Breaking.Num())
	{
		for (const int32 Due = LGCore::BeatHold::BreaksDone(BreakingFor, Breaking.Num()); Broken < Due; ++Broken) BreakAt(Breaking[Broken]);
		BreakingFor += Dt;
	}
}

void ALGChapterDirector::BreakAt(const FVector2D& Place)
{
	FVector At = Js(Place.X, Place.Y);
	int32 Gone = 0;
	for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
	{
		const UStaticMeshComponent* C = It->GetStaticMeshComponent();
		if (!C || !C->GetStaticMesh() || It->IsHidden() || FVector::Dist2D(It->GetActorLocation(), At) > 300.f) continue;
		// (a throne: its seat, a cube, and its back, a scanned castle wall 2.5 m behind; never the floor or the rock round it)
		const FString Mesh = C->GetStaticMesh()->GetName();
		if (Mesh != TEXT("Cube") && !Mesh.StartsWith(TEXT("SM_castle_wall"))) continue;
		At.Z = Gone ? FMath::Min(At.Z, It->GetActorLocation().Z) : It->GetActorLocation().Z;
		It->SetActorHiddenInGame(true);
		It->SetActorEnableCollision(false);
		++Gone;
	}
	const ALGCharacter* Hero = Arin();
	if (!Gone && Hero) At.Z = Hero->GetActorLocation().Z - 90.f;
	if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) { FX->Spawn(TEXT("shockwave"), At + FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, 1.f, 1.6f); FX->Spawn(TEXT("crack"), At, FRotator::ZeroRotator, 1.f, 1.6f); }
	LGAudio::Event(this, TEXT("hammer.slam"), At, 1.f, TEXT("a throne breaks"));
	if (Hero) if (ULGCameraRig* Rig = Hero->GetCameraRig()) Rig->AddTrauma(0.35f);
	UE_LOG(LogLastGod, Log, TEXT("Chapter: %s breaks what stands at JS (%.1f, %.1f): %d piece(s)"), *BeatId, Place.X, Place.Y, Gone);
}

FText ALGChapterDirector::GetPrompt() const
{
	double X, Z, R;
	const ALGCharacter* Hero = Prompt.IsEmpty() ? nullptr : Arin();
	if (Hero && Num2(Until, TEXT("interact"), X, Z, &R) && FVector::Dist2D(Hero->GetActorLocation(), Js(X, Z)) > R * 100.0) return FText::GetEmpty();
	return Prompt;
}

bool ALGChapterDirector::Interact(ALGCharacter* Hero)
{
	double X, Z, R;
	if (!Hero || !Until.IsValid() || bNextAfterScene || !Num2(Until, TEXT("interact"), X, Z, &R)) return false;
	if (FVector::Dist2D(Hero->GetActorLocation(), Js(X, Z)) > R * 100.0) return false;
	if (WorkLeft > 0.f) return true; // (his hands are at it)
	// 1.0.50 (A9, A20): "work": seconds his hands are at it before it is done (a beam raised, a throne broken): the beat's exit,
	// which shows what he made, runs as they come away
	double Work = 0.0;
	if (Until->TryGetNumberField(TEXT("work"), Work) && Work > 0.0)
	{
		WorkLeft = static_cast<float>(FMath::Min(Work, 5.0));
		if (const FVector To = Js(X, Z) - Hero->GetActorLocation(); To.Size2D() > 60.f) Hero->SetActorRotation(FRotator(0.f, To.Rotation().Yaw, 0.f));
		Hero->PlayInteract(nullptr, WorkLeft);
		Prompt = FText::GetEmpty();
		return true;
	}
	bInteracted = true;
	return true;
}

void ALGChapterDirector::OnSurge(const FVector& From, float Yaw)
{
	for (TActorIterator<ALGPuzzleActor> It(GetWorld()); It; ++It)
		if (It->TryBurn(From, Yaw)) Opened.Add(It->Id);
}

void ALGChapterDirector::OnLanternFreed()
{
	++LanternsFreed;
}

void ALGChapterDirector::OnBlockPlaced(FName Id)
{
	Placed.Add(Id);
}

void ALGChapterDirector::OnArinDefeated() {}

FString ALGChapterDirector::HelpPlace() const { return LGHelp::Place(Chapter, BeatId, Halves.InSecond()); }

LGCore::Help::EKind ALGChapterDirector::HelpKind() const
{
	using LGCore::Help::EKind;
	if (!Beats.IsValidIndex(Index)) return EKind::None;
	if (FString Word; Beats[Index]->TryGetStringField(TEXT("help"), Word)) return LGCore::Help::KindOf(TCHAR_TO_UTF8(*Word));
	// (without the turns no softer blows either)
	return CVarBeatPace.GetValueOnGameThread() != 0 && Beats[Index]->HasField(TEXT("pace")) ? EKind::Group : EKind::None;
}

TArray<TPair<FString, FString>> ALGChapterDirector::CheckpointList() const
{
	std::vector<LGCore::Death::Beat> In;
	for (const TSharedPtr<FJsonObject>& B : Beats)
	{
		double X, Z, Yaw;
		LGCore::Death::Beat D;
		D.Id = TCHAR_TO_UTF8(*B->GetStringField(TEXT("id")));
		D.Objective = B->HasField(TEXT("objective")) ? TCHAR_TO_UTF8(*B->GetStringField(TEXT("objective"))) : "";
		D.bCheckpoint = CheckpointOf(B, X, Z, Yaw);
		if (FString Name; B->TryGetStringField(TEXT("name"), Name)) D.Name = TCHAR_TO_UTF8(*Name);
		In.push_back(D);
	}
	TArray<TPair<FString, FString>> Out;
	for (const LGCore::Death::Checkpoint& C : LGCore::Death::FromBeats(In)) Out.Emplace(UTF8_TO_TCHAR(C.Id.c_str()), UTF8_TO_TCHAR(C.Label.c_str()));
	return Out;
}

void ALGChapterDirector::KeepDrumback() const
{
	LGCore::Drumback::FKept K;
	K.Falls = DrumbackDefeats;
	K.bGate = bDrumbackResume;
	for (const int32 I : DrumbackOnFoot) K.OnFoot.push_back(I);
	if (ULGSaveSubsystem* S = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr) S->KeepDrumback(UTF8_TO_TCHAR(LGCore::Drumback::KeptText(K).c_str()));
}

void ALGChapterDirector::RecallDrumback()
{
	const ULGSaveSubsystem* S = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
	if (!S || !S->GetSave()) return;
	const LGCore::Drumback::FKept K = LGCore::Drumback::KeptFrom(TCHAR_TO_UTF8(*S->GetSave()->Drumback));
	DrumbackDefeats = K.Falls;
	bDrumbackResume = K.bGate;
	DrumbackOnFoot.Reset();
	for (const int I : K.OnFoot) DrumbackOnFoot.Add(I);
}

void ALGChapterDirector::Respawn()
{
	// the checkpoint beat's waves come again; the dead stay dead
	for (const TObjectPtr<ALGEnemy>& E : Wave)
		if (IsValid(E)) E->Destroy();
	Wave.Reset();
	PendingSpawns.Reset();
	if (Sea) Sea->OnRespawn();
	// (the Drumback the checkpoint's beat places again; this one goes, letting Arin go first)
	if (ALGDrumback* Db = Drumback.Get()) Db->Destroy();
	Drumback.Reset();
	// (the drake fight the checkpoint's beat places again; this one goes first, giving Arin back)
	if (ALGDrakeFight* Df = DrakeFight.Get()) Df->Destroy();
	DrakeFight.Reset();
	EndSequence();
	// a bark is said once (SayLinesOnce), but a line of it still waiting in the queue was never heard: the retry gives
	// the bark back, so it is said when its moment comes again. story-m-death: "(line)" queued at 15.79 s, the respawn
	// the next frame, and never said after
	for (const FLGLine& Waiting : Queue)
		if (!Waiting.OnceKey.IsEmpty() && SaidOnce.Remove(Waiting.OnceKey))
			UE_LOG(LogLastGod, Log, TEXT("Chapter: bark %s given back to the retry (\"%s\" not said yet)"), *Waiting.OnceKey, *Waiting.Text.Left(40));
	Queue.Reset();
	// the hint at a shell that turns his blades comes again on every new try (it was said once in a map's life)
	if (ALGCharacter* Hero = Arin()) Hero->bHammerHintShown = false;
	++Respawns;
	// (LGCore/LGBeatHold.h): he fell while the next beat waited (a step off the arena under his last word, a blow in the
	// same moment as the boss's death): what he won stays won. He stands up on the checkpoint's ground and the waiting beat starts
	// on the next tick (Tick), not here: ALGCharacter::Respawn, after this, would let go of the scene it opens
	if (bNextAfterScene && Beats.IsValidIndex(Index + 1))
	{
		double X, Z, Yaw;
		const int32 Mark = LGCore::BeatHold::MarkBeat(Index + 1, CheckpointOf(Beats[Index + 1], X, Z, Yaw), CheckpointBeat);
		if (Beats.IsValidIndex(Mark) && CheckpointOf(Beats[Mark], X, Z, Yaw))
			if (ALGGameMode* M = GetWorld()->GetAuthGameMode<ALGGameMode>()) M->PlaceArinJs(X, Z, Yaw, false, CheckpointHeight(Beats[Mark]));
		HeldFor = FMath::Max(HeldFor, LGCore::BeatHold::BossFallS);
		UE_LOG(LogLastGod, Log, TEXT("Chapter: Arin fell after %s was over: on with %s"), *BeatId, *Beats[Index + 1]->GetStringField(TEXT("id")));
		return;
	}
	bNextAfterScene = false;
	StartBeat(CheckpointBeat, true);
}

bool ALGChapterDirector::Done(float Dt)
{
	if (CutsceneLeft > 0.f) return false;
	if (!Until.IsValid()) return true;
	const ALGCharacter* Hero = Arin();
	double X, Z, R, N;
	FString S;
	bool bB = false;
	if (Sea && Sea->Done(Dt, bB)) return bB;
	// (C2-01: with "talk" too, the walk ends once the lines being said have been said)
	if (Num2(Until, TEXT("reach"), X, Z, &R))
		// (and not while he still hangs on the chain: part 4's last gap counted 0.3 to 0.45 s before its swing let him go,
		// and the swing then gave him the controls back in the middle of the scene that had begun; and falling to his death he reaches nothing)
		return Hero && !Hero->IsFallDying() && FVector::Dist2D(Hero->GetActorLocation(), Js(X, Z)) < R * 100.0 && !ALGTetherAnchor::Carries(Hero)
			&& (!Until->TryGetBoolField(TEXT("talk"), bB) || !bB || (Queue.Num() == 0 && LineLeft <= 0.f));
	// (with "talk" too, a press ends the beat once the lines being said have been said: the knot's scene opened
	// under Saska's "Their gate's down" 1.8 s into it and dropped the two knot lines after it)
	if (Until->HasField(TEXT("interact"))) return bInteracted && (!Until->TryGetBoolField(TEXT("talk"), bB) || !bB || (Queue.Num() == 0 && LineLeft <= 0.f));
	// the Drumback: its gate down, then its guards and its drummer on foot (none of them stands by: they come at him)
	// (on the iPhone: the scene after it cut in on the frame the drummer fell, mid-swing; "linger"
	// holds his fall as the Captain's beat holds his)
	if (Until->HasField(TEXT("drumback")))
	{
		if (!((!Drumback.IsValid() || Drumback->IsDone()) && Alive().Num() == 0 && BeatTime > 0.5f)) { KillClearFor = 0.f; return false; }
		double Linger = 0.0;
		Until->TryGetNumberField(TEXT("linger"), Linger);
		KillClearFor += Dt;
		return KillClearFor >= static_cast<float>(Linger);
	}
	// the drake fight won (the drake flown, the screen black) or gone
	if (Until->HasField(TEXT("drake"))) return (!DrakeFight.IsValid() || DrakeFight->IsDone()) && BeatTime > 0.5f;
	// (night-1218, "linger": seconds the beat stays on after the last foe falls: the Raincaller Captain's last scene cut in
	// on the frame of the killing blow and his fall was never seen; 0 by default, as before)
	if (Until->TryGetBoolField(TEXT("kill"), bB) && bB)
	{
		// (a beat in two halves is not over with the first, BringSecondHalf)
		if (Halves.Waits() || Alive().Num() > 0 || BeatTime <= 0.5f) { KillClearFor = 0.f; return false; }
		double Linger = 0.0;
		Until->TryGetNumberField(TEXT("linger"), Linger);
		KillClearFor += Dt;
		return KillClearFor >= static_cast<float>(Linger);
	}
	if (Until->TryGetBoolField(TEXT("boss"), bB) && bB) return !BossAlive() && BeatTime > 0.5f;
	if (Until->TryGetNumberField(TEXT("lanterns"), N)) return LanternsFreed >= N;
	// a boss's phase ends when every foe of the wave is at or under this share of its health (or down)
	if (Until->TryGetNumberField(TEXT("foeHealth"), N))
	{
		// (c11-20: a fight with a headliner of its own, "lastScene", the Raincaller Captain: he alone is judged, and a phase
		// he did not live to see is over)
		for (const TObjectPtr<ALGEnemy>& E : Wave)
			if (IsValid(E) && E->bLastSceneOverride) return BeatTime > 0.5f && (E->IsDead() || E->GetHealthFraction() <= N);
		for (const TWeakObjectPtr<ALGEnemy>& E : Alive()) if (E.IsValid() && E->GetHealthFraction() > N) return false;
		return BeatTime > 0.5f;
	}
	if (Until->TryGetStringField(TEXT("seal"), S)) return Opened.Contains(FName(*S));
	if (Until->TryGetStringField(TEXT("block"), S)) return Placed.Contains(FName(*S));
	if (Until->TryGetStringField(TEXT("puzzle"), S)) return ALGChapterPuzzle::IsSolvedIn(GetWorld(), FName(*S));
	if (Until->TryGetNumberField(TEXT("time"), N)) return BeatTime >= N;
	if (Until->TryGetBoolField(TEXT("talk"), bB) && bB) return Queue.Num() == 0 && LineLeft <= 0.f;
	return true;
}

float ALGChapterDirector::TitleAlpha() const
{
	if (TitleTime < 0.f) return 0.f;
	const float Out = FMath::Min(1.2f, TitleSeconds * 0.3f);
	return FMath::Clamp(FMath::Min(TitleTime / FMath::Min(0.8f, TitleSeconds * 0.25f), (TitleSeconds - TitleTime) / Out), 0.f, 1.f);
}

static TAutoConsoleVariable<int32> CVarCleanCard(TEXT("lg.CleanCard"), 1, TEXT("1.0.51 (LGCore/LGSceneLens.h, SK-14): while a card with a picture of its own fills the screen, the buttons and the play HUD are away. 0: they lie over it, as before"), ECVF_Default);

bool ALGChapterDirector::FullCardUp() const
{
	const float A = TitleAlpha();
	if (A <= 0.01f || CVarCleanCard.GetValueOnGameThread() == 0) return false;
	return LGCore::SceneLens::FullCard(A, bTitlePlace, bIntroTitle, *LGCore::Book::CardArt(TCHAR_TO_UTF8(*Title), TCHAR_TO_UTF8(*TitleSub)) != 0);
}

void ALGChapterDirector::PrewarmScenes(const FString& Text)
{
	const bool bStands = Text.Contains(TEXT("\"stands\""));
	const double T0 = FPlatformTime::Seconds();
	TArray<FString> Tokens;
	Text.ParseIntoArray(Tokens, TEXT("\""), true);
	TSet<FString> Voices, Bodies;
	for (int32 I = 0; I < Tokens.Num(); ++I)
	{
		const FString& T = Tokens[I];
		// a voice line's id: lower case, digits and underscores, with a digit in it ("c7_father_01")
		bool bVoice = T.Len() > 3 && T.Len() < 48 && T.Contains(TEXT("_"));
		bool bDigit = false;
		for (const TCHAR Ch : T) { if (FChar::IsDigit(Ch)) bDigit = true; if (!(FChar::IsLower(Ch) || FChar::IsDigit(Ch) || Ch == TEXT('_'))) { bVoice = false; break; } }
		if (bVoice && bDigit) Voices.Add(T);
		// a scene person's body: the string after a "mesh" key
		if (T == TEXT("mesh") && I + 2 < Tokens.Num() && Tokens[I + 1].TrimStartAndEnd().StartsWith(TEXT(":"))) Bodies.Add(Tokens[I + 2]);
	}
	int32 NVoice = 0;
	for (const FString& V : Voices)
		if (USoundBase* S = LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/Audio/Voice/%s.%s"), *V, *V), nullptr, LOAD_NoWarn | LOAD_Quiet)) { PreloadedObjects.Add(S); ++NVoice; }
	// (perf): every clip, sound take and effect a fight can ask for, loaded here under the loading screen and held
	// for the chapter, so a first blow, hit or step never loads one synchronously mid-fight (the lazy loaders in LGAnim,
	// LGAudio and LGFX then find them already in memory)
	int32 NClip = 0, NWave = 0;
	{
		FString Csv;
		for (const TCHAR* File : { TEXT("Data/AnimMap.csv"), TEXT("Data/AnimMapExtra.csv"), TEXT("Data/AnimMapV06.csv"), TEXT("Data/AnimWarp.csv") })
			if (FFileHelper::LoadFileToString(Csv, *(FPaths::ProjectContentDir() / File)))
			{
				const auto Rows = LGCore::ParseCsv(TCHAR_TO_UTF8(*Csv));
				for (size_t N = 1; N < Rows.size(); ++N)
					if (Rows[N].size() >= 2 && !Rows[N][1].empty() && LGCore::Coast::Loads(Rows[N][0], bStands))
						if (UAnimSequenceBase* A = LoadObject<UAnimSequenceBase>(nullptr, UTF8_TO_TCHAR(Rows[N][1].c_str()), nullptr, LOAD_NoWarn | LOAD_Quiet)) { PreloadedObjects.AddUnique(A); ++NClip; }
			}
		FString Json;
		TSharedPtr<FJsonObject> AudioRoot;
		if (FFileHelper::LoadFileToString(Json, *(FPaths::ProjectContentDir() / TEXT("Data/Audio.json"))) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), AudioRoot) && AudioRoot.IsValid())
			if (const TSharedPtr<FJsonObject>* Ev; AudioRoot->TryGetObjectField(TEXT("events"), Ev))
				for (const auto& E : (*Ev)->Values)
				{
					const TSharedPtr<FJsonObject> O = E.Value->AsObject();
					const TArray<TSharedPtr<FJsonValue>>* Layers;
					if (!O.IsValid() || !O->TryGetArrayField(TEXT("layers"), Layers)) continue;
					for (const TSharedPtr<FJsonValue>& L : *Layers)
					{
						const TArray<TSharedPtr<FJsonValue>>* Takes;
						if (!L->AsObject().IsValid() || !L->AsObject()->TryGetArrayField(TEXT("takes"), Takes)) continue;
						for (const TSharedPtr<FJsonValue>& T : *Takes)
						{
							const FString W = T->AsString();
							if (USoundWave* S = LoadObject<USoundWave>(nullptr, *FString::Printf(TEXT("/Game/Audio/Waves/%s.%s"), *W, *W), nullptr, LOAD_NoWarn | LOAD_Quiet)) { PreloadedObjects.AddUnique(S); ++NWave; }
						}
					}
				}
	}
	{
		TArray<FString> Beat;
		CollectBeatAssets(Text, Beat);
		for (const FString& C : Beat)
			if (UObject* O = LoadObject<UObject>(nullptr, *C, nullptr, LOAD_NoWarn | LOAD_Quiet)) PreloadedObjects.AddUnique(O);
	}
	PrewarmWarmUp(Bodies, true);
	UE_LOG(LogLastGod, Log, TEXT("Chapter: %d voice lines, %d clips, %d sound takes and %d scene bodies warmed ahead (%.0f ms)"), NVoice, NClip, NWave, WarmBodies.Num(), (FPlatformTime::Seconds() - T0) * 1000.0);
}

void ALGChapterDirector::CollectBeatAssets(const FString& Text, TArray<FString>& OutCandidates)
{
	auto Obj = [](const FString& Path) { return Path.Contains(TEXT(".")) ? Path : Path + TEXT(".") + FPaths::GetBaseFilename(Path); };
	TArray<FString> Tokens;
	Text.ParseIntoArray(Tokens, TEXT("\""), true);
	TSet<FString> Arenas, Looks;
	static const IConsoleVariable* Hold = IConsoleManager::Get().FindConsoleVariable(TEXT("lg.HoldBodies"));
	const bool bHold = !Hold || Hold->GetInt() != 0;
	// (Dharu has a head of his own: the raider's, which he wore until then and nobody else of part 13 asks for, is not held for him)
	const auto Names = [&Text](const char* Word) { return Text.Contains(TEXT("\"") + FString(UTF8_TO_TCHAR(Word)) + TEXT("\"")); };
	const bool bOwnDharu = Names("Dharu") && LG::HasOwnHood(TEXT("Dharu"), TEXT("RaiderA"));
	for (int32 I = 0; I + 2 < Tokens.Num(); ++I)
	{
		if (!Tokens[I + 1].TrimStartAndEnd().StartsWith(TEXT(":"))) continue;
		// (whose look it is, for the face such a look may ask for: below. a line of its own: in the chain it took "boss"
		// from the branch below, which so never ran. It serves every part with a boss in a scene, 1 to 9 and 13, not Veyr's 4 and 6 alone: what it
		// asks for stays in memory for the whole part, part 2's Mardun and Veyr the most of it: so it goes with lg.HoldBodies, as the heads do)
		if (Tokens[I] == TEXT("boss") || Tokens[I] == TEXT("kind")) Looks.Add(Tokens[I + 2]);
		if (Tokens[I] == TEXT("arena")) Arenas.Add(Tokens[I + 2]);
		// (a scene person's second clip starts in the middle of a scene: never a load then)
		else if (Tokens[I] == TEXT("moveAnim") || Tokens[I] == TEXT("restAnim")) OutCandidates.AddUnique(Obj(TEXT("/Game/Characters/Anims/Retargeted/") + Tokens[I + 2]));
		else if (Tokens[I] == TEXT("prop")) OutCandidates.AddUnique(Obj(Tokens[I + 2]));
		// (a scene person in a boss's look ("boss": key of Bosses.json; Veyr in parts 4 and 6, where nobody else wears his body):
		// the body, its parts and its own standing clip were read from the disk in the frame his scene opened. Only a key in words:
		// "until": {"boss": true} names nobody, and a key without an entry adds nothing)
		else if (bHold && Tokens[I] == TEXT("boss") && Tokens[I + 1].TrimStartAndEnd() == TEXT(":"))
		{
			const int32 Had = OutCandidates.Num();
			ULGBossLook::AssetPaths(Tokens[I + 2], OutCandidates);
			for (int32 N = Had; N < OutCandidates.Num(); ++N)
				if (OutCandidates[N].EndsWith(TEXT(".SKM_Hollow"))) { OutCandidates.AddUnique(TEXT("/Game/Characters/V06/Hollow/Anims/A_Hollow_Idle.A_Hollow_Idle")); break; }
		}
		else if (bHold && Tokens[I] == TEXT("head") && !(bOwnDharu && Tokens[I + 2] == TEXT("RaiderAV1")))
			for (const TCHAR* Part : { TEXT("SKM_%s_Face"), TEXT("MI_%s_SkinNoHead") })
				OutCandidates.AddUnique(Obj(TEXT("/Game/Characters/Faces/") + Tokens[I + 2] + TEXT("/") + FString(Part).Replace(TEXT("%s"), *Tokens[I + 2])));
	}
	// (and every file of the one list DressPersonHead takes them from, his clothes too: Saska's and Pim's by their names,
	// the others by the head)
	if (bHold)
		for (const LGCore::FrameBudget::PersonHead& H : LGCore::FrameBudget::PersonHeads)
			if (LGCore::FrameBudget::HeadIn(H, Names) && !(bOwnDharu && FCStringAnsi::Strcmp(H.Key, "RaiderAV1") == 0))
				for (const std::string& F : LGCore::FrameBudget::HeadFiles(H)) OutCandidates.AddUnique(Obj(UTF8_TO_TCHAR(F.c_str())));
	// (the eyes behind the helms of this beat's people)
	for (const LGCore::FrameBudget::HelmEyes& H : LGCore::FrameBudget::HelmEyesOf)
		if (Names(H.Body)) OutCandidates.AddUnique(Obj(UTF8_TO_TCHAR(H.Mesh)));
	if (bHold && Text.Contains(TEXT("\"Saska\"")))
		for (const char* P : LGCore::FrameBudget::HeldSaska) OutCandidates.AddUnique(Obj(UTF8_TO_TCHAR(P)));
	if (Arenas.Num() > 0)
	{
		FString Json;
		TSharedPtr<FJsonObject> Root;
		if (FFileHelper::LoadFileToString(Json, *(FPaths::ProjectContentDir() / TEXT("Data/Arenas.json"))) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) && Root.IsValid())
			for (const FString& K : Arenas)
				if (const TSharedPtr<FJsonObject>* E = nullptr; Root->TryGetObjectField(K, E) && E)
					if (const TArray<TSharedPtr<FJsonValue>>* Props = nullptr; (*E)->TryGetArrayField(TEXT("props"), Props))
						for (const TSharedPtr<FJsonValue>& V : *Props)
						{
							const TSharedPtr<FJsonObject> P = V->AsObject();
							FString M;
							if (P.IsValid() && P->TryGetStringField(TEXT("mesh"), M)) OutCandidates.AddUnique(Obj(M));
							if (P.IsValid() && P->TryGetStringField(TEXT("material"), M)) OutCandidates.AddUnique(Obj(M));
						}
	}
	// (a look of Bosses.json that asks for a face of the game's people ("face", LGBossLook.cpp) has that head read
	// ahead with the chapter, as a person's is: not from the disk in the frame her scene opens)
	if (bHold && Looks.Num() > 0)
	{
		FString Json;
		TSharedPtr<FJsonObject> Root;
		if (FFileHelper::LoadFileToString(Json, *(FPaths::ProjectContentDir() / TEXT("Data/Bosses.json"))) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) && Root.IsValid())
			for (const FString& K : Looks)
				if (const TSharedPtr<FJsonObject>* E = nullptr; Root->TryGetObjectField(K, E) && E)
					if (const TSharedPtr<FJsonObject>* Face = nullptr; (*E)->TryGetObjectField(TEXT("face"), Face) && Face)
						if (FString Key; (*Face)->TryGetStringField(TEXT("key"), Key) && !Key.IsEmpty())
							OutCandidates.AddUnique(Obj(FString::Printf(TEXT("/Game/Characters/Faces/%s/SKM_%s_Face"), *Key, *Key)));
	}
	FLGSeaChapter::AssetPaths(Text, OutCandidates);
	if (Text.Contains(TEXT("\"drumback\"")))
	{
		TArray<FString> Db;
		ALGDrumback::AssetPaths(Db);
		for (const FString& P : Db) OutCandidates.AddUnique(P);
	}
}

void ALGChapterDirector::PrewarmWarmUp(const TSet<FString>& Bodies, bool bCamera)
{
	if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) if (!FX->IsLoaded()) FX->Load();
	// the bodies drawn for a few frames 40 m under Arin's start (their meshes, materials and animation loaded, and their
	// draw states made, now rather than as the scene cuts in)
	const FVector Under = (Arin() ? Arin()->GetActorLocation() : FVector::ZeroVector) - FVector(0.f, 0.f, 4000.f);
	for (const FString& B : Bodies)
	{
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ASkeletalMeshActor* Body = GetWorld()->SpawnActor<ASkeletalMeshActor>(Under, FRotator::ZeroRotator, SP))
		{
			if (LG::ApplyCharacter(Body->GetSkeletalMeshComponent(), *B))
			{
				Body->SetActorEnableCollision(false);
				// (as a scene lights them: the fighters' light channel, which the scene's key light uses)
				Body->GetSkeletalMeshComponent()->LightingChannels.bChannel1 = true;
				Body->GetSkeletalMeshComponent()->MarkRenderStateDirty();
				if (USkeletalMesh* M = Body->GetSkeletalMeshComponent()->GetSkeletalMeshAsset()) PreloadedObjects.Add(M);
				WarmBodies.Add(Body);
			}
			else Body->Destroy();
		}
	}
	WarmLeft = 3.f;
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && Arin() && bCamera)
	{
		FActorSpawnParameters CP;
		CP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FVector From = Arin()->GetActorLocation() + Arin()->GetActorForwardVector() * 300.f + FVector(0.f, 0.f, 120.f);
		if (ACineCameraActor* Cam = GetWorld()->SpawnActor<ACineCameraActor>(From, (Arin()->GetActorLocation() - From).Rotation(), CP))
		{
			if (UCineCameraComponent* CC = Cam->GetCineCameraComponent())
			{
				CC->SetCurrentFocalLength(30.f);
				FCameraFocusSettings F = CC->FocusSettings;
				F.FocusMethod = ECameraFocusMethod::Disable;
				CC->FocusSettings = F;
			}
			PC->SetViewTarget(Cam);
			WarmCamera = Cam;
		}
	}
}

// ---- the same loads, asynchronous. The gate (ALGHUD::TickLoadingGate) waits while any is pending
namespace
{
	TAutoConsoleVariable<int32> CVarPrewarmAsync(TEXT("lg.PrewarmAsync"), 1, TEXT("1.0.45: a chapter's scenes, voice lines, clips and sound takes load asynchronously under the loading gate (0 = synchronously in StartPlay, as before)"));
	int32 GPrewarmsPending = 0;
	FStreamableManager& PrewarmStreamer()
	{
		static FStreamableManager Own;
		return UAssetManager::IsInitialized() ? UAssetManager::GetStreamableManager() : Own;
	}
}

int32 ALGChapterDirector::PrewarmsPending() { return GPrewarmsPending; }

void ALGChapterDirector::CollectPrewarm(const FString& Text, TArray<FSoftObjectPath>& OutPaths, TSet<FString>& OutBodies)
{
	const bool bStands = Text.Contains(TEXT("\"stands\""));
	TArray<FString> Tokens;
	Text.ParseIntoArray(Tokens, TEXT("\""), true);
	TArray<FString> Candidates;
	// the scenes (as Begin's synchronous loop), then the voice lines and bodies (as PrewarmScenes)
	for (const FString& N : Tokens)
		if (N.StartsWith(TEXT("LS_")) && N.Len() < 64 && !N.Contains(TEXT(" "))) Candidates.AddUnique(FString::Printf(TEXT("/Game/Cinematics/%s.%s"), *N, *N));
	for (int32 I = 0; I < Tokens.Num(); ++I)
	{
		const FString& T = Tokens[I];
		bool bVoice = T.Len() > 3 && T.Len() < 48 && T.Contains(TEXT("_"));
		bool bDigit = false;
		for (const TCHAR Ch : T) { if (FChar::IsDigit(Ch)) bDigit = true; if (!(FChar::IsLower(Ch) || FChar::IsDigit(Ch) || Ch == TEXT('_'))) { bVoice = false; break; } }
		if (bVoice && bDigit) Candidates.AddUnique(FString::Printf(TEXT("/Game/Audio/Voice/%s.%s"), *T, *T));
		if (T == TEXT("mesh") && I + 2 < Tokens.Num() && Tokens[I + 1].TrimStartAndEnd().StartsWith(TEXT(":"))) OutBodies.Add(Tokens[I + 2]);
	}
	// every clip, sound take a fight can ask for (as PrewarmScenes)
	FString Csv;
	for (const TCHAR* File : { TEXT("Data/AnimMap.csv"), TEXT("Data/AnimMapExtra.csv"), TEXT("Data/AnimMapV06.csv"), TEXT("Data/AnimWarp.csv") })
		if (FFileHelper::LoadFileToString(Csv, *(FPaths::ProjectContentDir() / File)))
		{
			const auto Rows = LGCore::ParseCsv(TCHAR_TO_UTF8(*Csv));
			for (size_t N = 1; N < Rows.size(); ++N)
				if (Rows[N].size() >= 2 && !Rows[N][1].empty() && LGCore::Coast::Loads(Rows[N][0], bStands)) Candidates.AddUnique(UTF8_TO_TCHAR(Rows[N][1].c_str()));
		}
	FString Json;
	TSharedPtr<FJsonObject> AudioRoot;
	if (FFileHelper::LoadFileToString(Json, *(FPaths::ProjectContentDir() / TEXT("Data/Audio.json"))) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), AudioRoot) && AudioRoot.IsValid())
		if (const TSharedPtr<FJsonObject>* Ev; AudioRoot->TryGetObjectField(TEXT("events"), Ev))
			for (const auto& E : (*Ev)->Values)
			{
				const TSharedPtr<FJsonObject> O = E.Value->AsObject();
				const TArray<TSharedPtr<FJsonValue>>* Layers;
				if (!O.IsValid() || !O->TryGetArrayField(TEXT("layers"), Layers)) continue;
				for (const TSharedPtr<FJsonValue>& L : *Layers)
				{
					const TArray<TSharedPtr<FJsonValue>>* Takes;
					if (!L->AsObject().IsValid() || !L->AsObject()->TryGetArrayField(TEXT("takes"), Takes)) continue;
					for (const TSharedPtr<FJsonValue>& T : *Takes) Candidates.AddUnique(FString::Printf(TEXT("/Game/Audio/Waves/%s.%s"), *T->AsString(), *T->AsString()));
				}
			}
	CollectBeatAssets(Text, Candidates);
	// (a token that only looks like a voice line names no package: never asked for, so the loader logs nothing)
	for (const FString& C : Candidates)
	{
		const FSoftObjectPath P(C);
		if (P.IsValid() && FPackageName::DoesPackageExist(P.GetLongPackageName())) OutPaths.Add(P);
	}
}

bool ALGChapterDirector::PrewarmAsync(const FString& Text)
{
	if (CVarPrewarmAsync.GetValueOnGameThread() == 0) return false;
	PrewarmT0 = FPlatformTime::Seconds();
	TArray<FSoftObjectPath> Paths;
	PrewarmBodies.Reset();
	CollectPrewarm(Text, Paths, PrewarmBodies);
	++GPrewarmsPending;
	bPrewarmCounted = true;
	// (called on a later tick even when everything is already in memory)
	PrewarmHandle = PrewarmStreamer().RequestAsyncLoad(MoveTemp(Paths), FStreamableDelegate::CreateUObject(this, &ALGChapterDirector::OnPrewarmLoaded), FStreamableManager::AsyncLoadHighPriority, false, false, TEXT("LGChapterPrewarm"));
	if (PrewarmHandle.IsValid()) return true;
	PrewarmDone();
	return false;
}

void ALGChapterDirector::OnPrewarmLoaded()
{
	int32 NScene = 0, NObject = 0;
	if (PrewarmHandle.IsValid())
		PrewarmHandle->ForEachLoadedAsset([this, &NScene, &NObject](UObject* O)
		{
			if (ULevelSequence* Seq = Cast<ULevelSequence>(O)) { Preloaded.AddUnique(Seq); ++NScene; }
			else if (O) { PreloadedObjects.AddUnique(O); ++NObject; }
		});
	// the scene camera's first view only while the loading gate still hides it (a load that outlived the gate's cap must
	// not take the player's camera away mid-play)
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
	PrewarmWarmUp(PrewarmBodies, Hud && Hud->IsLoadingGateUp());
	UE_LOG(LogLastGod, Log, TEXT("Chapter: %d scenes and %d voice lines, clips and sound takes loaded ahead asynchronously, %d scene bodies warmed (%.0f ms)"), NScene, NObject, WarmBodies.Num(), (FPlatformTime::Seconds() - PrewarmT0) * 1000.0);
	PrewarmDone();
}

void ALGChapterDirector::ReleaseDrumbackAssets()
{
	// the Drumback, its clips and its yard were loaded ahead with the chapter (CollectBeatAssets); once its beat
	// is over nothing asks for them again (a death after it restarts at its checkpoint and loads them as it spawns), so
	// they are given back for the rest of Book Two Chapter I. The load's handle goes too: everything it brought in is
	// held by Preloaded / PreloadedObjects, so the rest stays
	if (PrewarmHandle.IsValid() && !PrewarmHandle->IsLoadingInProgress()) { PrewarmHandle->ReleaseHandle(); PrewarmHandle.Reset(); }
	const int32 Before = PreloadedObjects.Num();
	PreloadedObjects.RemoveAll([](const TObjectPtr<UObject>& O) { return !O || ALGDrumback::OwnAsset(O->GetPathName()); });
	UE_LOG(LogLastGod, Log, TEXT("Chapter: the Drumback's own assets given back (%d of %d held objects)"), Before - PreloadedObjects.Num(), Before);
}

void ALGChapterDirector::PrewarmDone()
{
	if (bPrewarmCounted) { bPrewarmCounted = false; GPrewarmsPending = FMath::Max(0, GPrewarmsPending - 1); }
}

void ALGChapterDirector::EndPlay(const EEndPlayReason::Type Reason)
{
	// (never leave the map's scenery hidden or the snow's kick swapped behind a director that has gone)
	if (bSceneryHidden) HideScenery(false, false, FString(), false);
	if (PrewarmHandle.IsValid() && PrewarmHandle->IsLoadingInProgress()) PrewarmHandle->CancelHandle();
	PrewarmHandle.Reset();
	PrewarmDone();
	Super::EndPlay(Reason);
}

static TAutoConsoleVariable<int32> CVarQAHoldCut(TEXT("lg.QAHoldCut"), 0, TEXT("QA: hold a running cutscene where it is, its people standing, for still close-ups of their faces"));

static TAutoConsoleVariable<int32> CVarFilmLead(TEXT("lg.FilmLead"), 1, TEXT("a scene's film is never more than half a second ahead of the scene's own clock; 0: as before"), ECVF_Default);

float ALGChapterDirector::GetSceneTimeNow(float Dt) const
{
	return CutsceneLeft > 0.f && CVarQAHoldCut.GetValueOnGameThread() != 0 ? CutsceneTime : CutsceneTime + FMath::Clamp(Dt, 0.f, 0.1f);
}

void ALGChapterDirector::Tick(float DeltaSeconds)
{
	if (!PendingSpawns.IsEmpty()) SpawnPending();
	// (back to Arin's view on the first tick the game runs: the loading gate holds the game paused while the draw states
	// it needs are built, the scene camera's among them)
	if (WarmCamera)
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && Arin())
		{
			if (PC->GetViewTarget() == WarmCamera) PC->SetViewTarget(Arin());
			WarmCamera->Destroy();
			WarmCamera = nullptr;
		}
	if (WarmLeft > 0.f && (WarmLeft -= DeltaSeconds) <= 0.f)
	{
		for (AActor* B : WarmBodies) if (IsValid(B)) B->Destroy();
		WarmBodies.Reset();
	}
	Super::Tick(DeltaSeconds);
	// (Godslayer chosen in the pause menu during a paced fight: no turns from now on, as in the first raid)
	if (bBeatPace && Beats.IsValidIndex(Index) && ULGSaveSubsystem::Difficulty(this) == LGCore::Difficulty::EMode::Godslayer) SetTurns(Beats[Index]);
	// (the dust fade's hold over: the sand clears, a plume at Arin's feet as it goes)
	if (DustFadeHold >= 0.f && (DustFadeHold -= FMath::Min(DeltaSeconds, 0.1f)) < 0.f)
	{
		DustFadeHold = -1.f;
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager) PC->PlayerCameraManager->StartCameraFade(1.f, 0.f, DustFadeIn, DustFadeColor, false, false);
		if (ALGCharacter* Hero = bSceneryHidden ? Arin() : nullptr)
			if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Spawn(TEXT("dbSandPlume"), Hero->GetActorLocation() - FVector(0, 0, 80.f), FRotator::ZeroRotator, 0.f, 3.f);
	}
	if (CutsceneLeft > 0.f && CVarQAHoldCut.GetValueOnGameThread() != 0) return;
	const float Dt = FMath::Min(DeltaSeconds, 0.1f);
	ON_SCOPE_EXIT { ViewAfterScene(); };
	if (const ALGCharacter* Hero = Arin()) StoodZ = LGCore::ViewAfter::StoodZ(StoodZ, static_cast<float>(Hero->GetActorLocation().Z), Hero->GetCharacterMovement()->IsFalling());
	TickStage(Dt);
	if (GrowIn > 0.f && (GrowIn -= Dt) <= 0.f) GrowGateSeal(GrowFor);
	LGStoryTour::Tick(this, Dt);
	LGLookTour::Tick(this, Dt);
	LGCameraQA::Tick(this, Dt);
	if (!InForge()) TurnArinToSpeaker(Dt); // (there his clip and LGForgeRuntime.cpp have him)
	if (TitleTime >= 0.f && (TitleTime += Dt) > TitleSeconds) TitleTime = -1.f;
	Bars = FMath::FInterpTo(Bars, CutsceneLeft > 0.f ? 1.f : 0.f, Dt, 5.f);
	// (not behind the title screen: 23 s of title showed as "played" on the first save)
	const ALGGameMode* PlayMode = GetWorld()->GetAuthGameMode<ALGGameMode>();
	if (ULGSaveSubsystem* S = GetGameInstance()->GetSubsystem<ULGSaveSubsystem>(); S && !(PlayMode && PlayMode->IsMenuBackdrop())) S->PlaySeconds += Dt;

	// a cutscene: its lines by time, then back to play
	if (CutsceneLeft > 0.f)
	{
		CutsceneTime += Dt;
		// (LGCore::Flow::FilmHeld): the film has gone on by the whole of this frame, the scene by 0.1 s of it at most:
		// the film is set back to where it may be, before this frame's picture is taken from it. (played back, not
		// jumped. A Jump is a camera cut to the engine: on every held frame, which under 10 pictures a second is every
		// frame, what was known to be hidden was drawn again and the bodies' cloth was reset. Play goes the short way
		// back and marks no cut; the films here carry a lens, its places and its cut track only, no events and no sound
		// that a step back would play again, and the held place is before the film's end, so it does not end it)
		if (SequencePlayer && SequencePlayer->IsPlaying() && CVarFilmLead.GetValueOnGameThread() != 0)
			if (const float Film = static_cast<float>(SequencePlayer->GetCurrentTime().AsSeconds()), Held = LGCore::Flow::FilmHeld(Film, CutsceneTime); Held < Film)
			{
				SequencePlayer->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(Held, EUpdatePositionMethod::Play));
				++FilmHolds;
			}
		if (SequencePlayer && SequencePlayer->IsPlaying()) FilmTime = FMath::Max(FilmTime, static_cast<float>(SequencePlayer->GetCurrentTime().AsSeconds())); // (kept once the film has ended, before the scene does)
		Talk.Tick(GetWorld(), CutsceneTime, Dt);
		// the scene's cine cameras keep
		// a 16:9 frame, so on a 20:9 phone the picture sat pillarboxed inside our own bars; they fill the screen instead
		if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
			if (PC->PlayerCameraManager)
				if (const AActor* VT = PC->PlayerCameraManager->GetViewTarget())
					for (UCameraComponent* Cam : TInlineComponentArray<UCameraComponent*>(VT))
						if (Cam && Cam->bConstrainAspectRatio) Cam->SetConstraintAspectRatio(false);
		// the scene's people move as the sequences keyed them (over 60% of the scene)
		for (FCutMove& M : CutMoves)
			if (!M.Sound.IsEmpty() && M.Who.IsValid() && CutsceneTime >= M.Delay)
			{
				LGAudio::Event(this, FName(*M.Sound), M.To, 1.f, TEXT("a thing rises in a scene"));
				M.Sound.Reset();
			}
		for (const FCutMove& M : CutMoves)
			if (M.Who.IsValid() && !M.From.Equals(M.To))
			{
				const float MoveS = M.Seconds > 0.f ? M.Seconds : CutSeconds * 0.6f;
				FVector Now = FMath::Lerp(M.From, M.To, FMath::SmoothStep(0.f, 1.f, FMath::Clamp((CutsceneTime - M.Delay) / MoveS, 0.f, 1.f)));
				if (M.Who->ActorHasTag(TEXT("LGGroundAll")))
				{
					FCollisionQueryParams GQ(SCENE_QUERY_STAT(LGPersonWalk), false, M.Who.Get());
					if (const ALGCharacter* Hero = Arin()) GQ.AddIgnoredActor(Hero);
					FHitResult G;
					if (GetWorld()->LineTraceSingleByChannel(G, Now + FVector(0, 0, 100.0), Now - FVector(0, 0, 100.0), ECC_WorldStatic, GQ) && !G.bStartPenetrating)
					{
						// (said every four seconds of his walk)
						if (FMath::FloorToInt(CutsceneTime / 4.f) != FMath::FloorToInt((CutsceneTime - Dt) / 4.f)) UE_LOG(LogLastGod, Log, TEXT("Chapter: %s: %s walks on the ground, %.0f cm under the straight line"), *CutName, *M.Who->GetName(), Now.Z - G.ImpactPoint.Z);
						Now.Z = G.ImpactPoint.Z;
					}
				}
				M.Who->SetActorLocation(Now);
			}
		if (CutAnims.Num()) TickCutAnims();
		// (the boss look's own Extinguish, as "cooled" does at once; its auras end in the same picture, not over the next shot)
		for (FCutMist& M : CutMists)
			if (!M.bDone && M.Who.IsValid() && CutsceneTime >= LGCore::SceneLens::MistEnds(M.Until, CutTimes.GetData(), CutTimes.Num()))
			{
				M.bDone = true;
				if (ULGBossLook* Look = M.Who->FindComponentByClass<ULGBossLook>()) Look->Extinguish();
				for (UNiagaraComponent* N : TInlineComponentArray<UNiagaraComponent*>(M.Who.Get())) if (N) N->DeactivateImmediate();
				UE_LOG(LogLastGod, Log, TEXT("Chapter: %s: %s without the mist at %.2f s"), *CutName, *GetNameSafe(M.Who.Get()), CutsceneTime);
			}
		// the bodies the sequence spawned (on its first evaluations)
		if (!bCutScanned)
		{
			for (TActorIterator<AActor> It(GetWorld()); It; ++It)
				if (!CutBefore.Contains(*It) && !WarmBodies.Contains(*It) && It->FindComponentByClass<USkeletalMeshComponent>() && !It->IsA<APawn>()) CutActors.AddUnique(*It);
			bCutScanned = CutActors.Num() > 0 || CutsceneTime > 1.f;
			// (LGCore::Stage): the focal person was one of the bodies the sequence spawns: Arin turns to them now
			if (bCutScanned && bFocalPending) StageScene(StageAction);
			if (bCutScanned)
				for (const TWeakObjectPtr<AActor>& A : CutActors)
					if (A.IsValid()) UE_LOG(LogLastGod, Log, TEXT("Chapter: %s spawned %s at %s%s"), *CutName, *A->GetName(), *A->GetActorLocation().ToCompactString(), A->IsHidden() ? TEXT(" (hidden)") : TEXT(""));
			if (bCutScanned && !CutActors.Num())
			{
				UE_LOG(LogLastGod, Log, TEXT("Chapter: %s spawned no bodies"), *CutName);
				for (TActorIterator<AActor> It(GetWorld()); It; ++It)
					if (!CutBefore.Contains(*It)) UE_LOG(LogLastGod, Log, TEXT("Chapter: %s new actor %s (%s) at %s"), *CutName, *It->GetName(), *It->GetClass()->GetName(), *It->GetActorLocation().ToCompactString());
			}
		}
		// the scene's fades to black (the camera guard dims the view by Darkness; the player camera's own fade
		// never showed under the Sequencer's camera)
		while (CutFades.Num() && CutsceneTime >= CutFades[0].X)
		{
			const FVector F = CutFades[0];
			CutFades.RemoveAt(0);
			DarkFrom = Darkness;
			DarkTo = static_cast<float>(F.Y);
			DarkTime = FMath::Max(0.01f, static_cast<float>(F.Z));
			DarkAge = 0.f;
			bCutFaded = true;
			UE_LOG(LogLastGod, Log, TEXT("Chapter: %s darkens to %.2f over %.1f s at %.1f s"), *CutName, DarkTo, DarkTime, CutsceneTime);
		}
		if (bCutFaded)
		{
			DarkAge += Dt;
			Darkness = FMath::Lerp(DarkFrom, DarkTo, FMath::SmoothStep(0.f, 1.f, FMath::Clamp(DarkAge / DarkTime, 0.f, 1.f)));
		}
		// part 12: the scene's own actions ("do")
		while (CutDo.Num() && CutsceneTime >= CutDo[0].Key)
		{
			const TSharedPtr<FJsonObject> Act = CutDo[0].Value;
			CutDo.RemoveAt(0);
			RunAction(Act);
		}
		// the score's events at their cutscene times
		while (CutMusic.Num() && CutsceneTime >= CutMusic[0].At)
		{
			const FLGCutMusic E = CutMusic[0];
			CutMusic.RemoveAt(0);
			if (ULGMusicSubsystem* M = ULGMusicSubsystem::Get(this)) M->DataEvent(E.Event, NAME_None, E.A, E.B);
		}
		// (LGCore::Flow::CutLineAt: the latest line begun, never one before it: two windows that overlapped swapped
		// every frame, each voice restarted, Veyr's boss line and Arin's answer 17 frames running in the scene audit)
		TArray<float, TInlineAllocator<32>> LineAts, LineSecs;
		for (const FLGLine& C : CutLines) { LineAts.Add(C.At); LineSecs.Add(C.Seconds); }
		if (const int32 I = LGCore::Flow::CutLineAt(LineAts.GetData(), LineSecs.GetData(), CutLines.Num(), CutsceneTime); I >= 0)
		{
			if (Line.Text != CutLines[I].Text)
			{
				Line = CutLines[I];
				LineLeft = Line.Seconds;
				LineStart = GetWorld()->GetTimeSeconds();
				bLineVoiced = false;
				++LineCount;
				if (!Line.Voice.IsEmpty())
					if (USoundBase* V = LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/Audio/Voice/%s.%s"), *Line.Voice, *Line.Voice), nullptr, LOAD_NoWarn | LOAD_Quiet))
					{
						bLineVoiced = true;
						LineVoice = UGameplayStatics::SpawnSound2D(this, V, LGAudio::VoiceVolume());
						ULGMusicSubsystem::Voice(this, V);
					}
			}
		}
		// (lg.CleanCuts: a frame before its clock runs out. The sequence was over by then and its last camera gone: one
		// picture of the scene's people through Arin's own lens, on the wrong side of them, before the cut to him)
		// 1.0.51 (lg.ViewAfter): so in every part, now that play begins on a cut everywhere
		if (LGUE3::ViewAfterOn() && CutsceneLeft > Dt && CutsceneLeft <= 2.5f * Dt) CutsceneLeft = Dt;
		if ((CutsceneLeft -= Dt) <= (CleanCuts() || bCutShort ? 1.5f * Dt : 0.f)) EndSequence();
	}
	// QA (-devTalkFilm=): a frame of the scene, every tick it plays
	LGTalk::FilmTick(GetWorld(), CutsceneLeft > 0.f);
	// On natural end or skip, before testing the next health threshold.
	// A retry that skipped the sequence at entry spawned its wave immediately.
	if (!InCutscene() && !AfterSceneSpawns.IsEmpty())
	{
		SpawnWave(AfterSceneSpawns);
		AfterSceneSpawns.Reset();
	}
	// in-play lines, one after another
	if (CutsceneLeft <= 0.f && TalkLineStart >= 0.0 && Talk.IsActive()) Talk.Tick(GetWorld(), static_cast<float>(GetWorld()->GetTimeSeconds() - TalkLineStart), Dt);
	if (LineLeft > 0.f) LineLeft -= Dt;
	if (LineLeft <= 0.f && CutsceneLeft <= 0.f && Queue.Num())
	{
		Line = Queue[0];
		Queue.RemoveAt(0);
		LineLeft = Line.Seconds;
		LineStart = GetWorld()->GetTimeSeconds();
		// (a line said in play by someone standing there: their gesture and the others' looks, on its own clock)
		if (WaitPeople.Contains(Line.Speaker))
		{
			FLGLine Said = Line;
			Said.At = 0.f;
			Talk.Begin({ Said }, WaitPeople, CutPeople);
			TalkLineStart = LineStart;
		}
		bLineVoiced = false;
		++LineCount;
		if (!Line.Voice.IsEmpty())
			if (USoundBase* V = LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/Audio/Voice/%s.%s"), *Line.Voice, *Line.Voice), nullptr, LOAD_NoWarn | LOAD_Quiet))
			{
				bLineVoiced = true;
				LineLeft = FMath::Max(LineLeft, V->GetDuration() + 0.35f);
				LineVoice = UGameplayStatics::SpawnSound2D(this, V, LGAudio::VoiceVolume());
				ULGMusicSubsystem::Voice(this, V);
			}
	}

	// the objective line (a lantern count fills in)
	FString O = ObjectiveFormat;
	O.ReplaceInline(TEXT("{n}"), *FString::FromInt(LanternsFreed));
	O.ReplaceInline(TEXT("{total}"), *FString::FromInt(LanternsNeed));
	// a timed rescue's seconds left (the cutscenes and lines before it do not count: BeatTime runs only in play)
	if (BeatLimit > 0.f) O.ReplaceInline(TEXT("{left}"), *FString::FromInt(FMath::Max(0, FMath::CeilToInt(BeatLimit - BeatTime))));
	// the line asks for the HAMMER only as long as ice stands ("any weapon now" stood beside it)
	if (BeatTime > 0.5f && PendingSpawns.IsEmpty() && O.Contains(TEXT("HAMMER"), ESearchCase::CaseSensitive))
	{
		static TWeakObjectPtr<ALGEnemy> IceFoe; // (whose ice it was: once he is down the line is about who is left)
		bool bIce = false, bHim = false;
		int32 Others = 0;
		for (const TWeakObjectPtr<ALGEnemy>& E : Alive())
		{
			if (!E.IsValid()) continue;
			if (E->IsShelled()) { bIce = true; IceFoe = E; }
			if (E == IceFoe) bHim = true;
			else ++Others;
		}
		if (!bIce) O = bHim || Others == 0 ? TEXT("The ice is broken. Finish it") : Others == 1 ? TEXT("One more. Finish him") : TEXT("Finish the rest");
	}
	if (Sea) Sea->GoalWords(O);
	// (nothing to do while the next beat waits: not the goal of a beat that is over)
	Objective = bNextAfterScene ? FText::GetEmpty() : FText::FromString(O);
	if (BeatLimit > 0.f && !bLimitFailed && !bNextAfterScene && CutsceneLeft <= 0.f && BeatTime > BeatLimit && Until.IsValid() && !Done(0.f))
	{
		bLimitFailed = true;
		if (Sea) Sea->OnTimeOut();
		UE_LOG(LogLastGod, Log, TEXT("Chapter: beat %s ran out of time (%.0f s)"), *BeatId, BeatLimit);
		if (ULGProgressSubsystem* Pr = GetWorld()->GetSubsystem<ULGProgressSubsystem>(); Pr && !FailLine.IsEmpty()) Pr->Toast(FailLine, ULGProgressSubsystem::Amber, 3.5f);
		if (ALGGameMode* M = GetWorld()->GetAuthGameMode<ALGGameMode>()) M->OnArinDefeated();
	}
	while (HintsSaid < Hints.Num() && CutsceneLeft <= 0.f && !bNextAfterScene)
	{
		const TArray<TSharedPtr<FJsonValue>>& H = Hints[HintsSaid]->AsArray();
		if (H.Num() < 3 || BeatTime < H[0]->AsNumber()) break;
		++HintsSaid;
		if (Done(0.f)) continue;
		TArray<TSharedPtr<FJsonValue>> One;
		TArray<TSharedPtr<FJsonValue>> Pair = { H[1], H[2] };
		if (H.Num() > 3) Pair.Add(H[3]); // (c11-22: its voice)
		One.Add(MakeShared<FJsonValueArray>(Pair));
		Say(One);
	}

	// the first time a Drowned reaches for him (its grab slows him for 1.4 s, and nothing said what to do). Once a save (kept
	// among the save's seen places: the page after a defeat drops what is no place of the part), and never over another notice
	if (!Sea && !InCutscene())
		if (ULGProgressSubsystem* Pr = GetWorld()->GetSubsystem<ULGProgressSubsystem>(); Pr && Pr->Toasts.IsEmpty())
			for (const TWeakObjectPtr<ALGEnemy>& E : Alive())
				if (E.IsValid() && E->GetKind() == ELGFoeKind::Drowned && E->IsPressing() && E->GetKindAttack() == FName(TEXT("grab")))
				{
					ULGSaveSubsystem* S = GetGameInstance()->GetSubsystem<ULGSaveSubsystem>();
					if (!S || S->GetCheckpointsSeen().Contains(TEXT("2|note_grab"))) break;
					S->NoteCheckpointSeen(2, TEXT("note_grab"));
					Pr->Toast(TEXT("It grabs: DODGE"), ULGProgressSubsystem::FrostBlue, 3.f);
					break;
				}

	// a fall into a chasm counts as a defeat (the checkpoint again)
	FallCooldown = FMath::Max(0.f, FallCooldown - Dt);
	if (ALGCharacter* Hero = Arin(); Hero && FallCooldown <= 0.f && Hero->GetActorLocation().Z < KillY * 100.0)
	{
		FallCooldown = 5.f;
		// (his death, the lens watching from the edge and the respawn by the gap; the bots keep the rescue)
		if (!Hero->FellOutOfPlay(TEXT("kill_height"))) if (ALGGameMode* M = GetWorld()->GetAuthGameMode<ALGGameMode>()) M->OnArinDefeated();
		if (Hero->FallBacks > 0) FallCooldown = 1.f;
	}
	// and a pit with no way out counts as a fall ("pits": [{"at": [x, z], "r": m, "below": y}]: the Cinderwood's
	// ravine beside the log, where r4's Arin stood in the dark and only the bot's teleport got him out)
	const TArray<TSharedPtr<FJsonValue>>* Pits = nullptr;
	if (ALGCharacter* Hero = Arin(); Hero && FallCooldown <= 0.f && LGUE3::On() && Root.IsValid() && Root->TryGetArrayField(TEXT("pits"), Pits))
		for (const TSharedPtr<FJsonValue>& V : *Pits)
		{
			const TSharedPtr<FJsonObject> P = V->AsObject();
			double X, Z, R = 10.0, Below = 0.0;
			if (!P || !Num2(P, TEXT("at"), X, Z) || !P->TryGetNumberField(TEXT("below"), Below)) continue;
			P->TryGetNumberField(TEXT("r"), R);
			if (FVector::Dist2D(Hero->GetActorLocation(), Js(X, Z)) < R * 100.0 && Hero->GetActorLocation().Z < Below * 100.0)
			{
				FallCooldown = 5.f;
				UE_LOG(LogLastGod, Log, TEXT("Chapter: Arin fell into the pit at (%.1f, %.1f)"), X, Z);
				// (the swing chasms' failure path: his death and the respawn before the gap, no lift back to the rim)
				if (Hero->IsFallDying()) FallCooldown = 5.f;
				else if (Hero->FellOutOfPlay(TEXT("pit"))) FallCooldown = Hero->IsFallDying() ? 5.f : 1.f;
				else if (ALGGameMode* M = GetWorld()->GetAuthGameMode<ALGGameMode>()) M->OnArinDefeated();
				break;
			}
		}
	if (TravelLeft > 0.f && (TravelLeft -= Dt) <= 0.f) Travel();
	if (DrownedT >= 0.f)
	{
		if (AActor* Body = DrownedBody.Get(); Body && !Body->IsHidden())
		{
			DrownedT += Dt;
			FVector P = Body->GetActorLocation();
			P.Z = DrownedAt.Z - LGCore::BossStage::DrownedSink(DrownedT);
			Body->SetActorLocation(P);
		}
		else DrownedT = -1.f;
	}
	// the second notice of a link that woke: the first is gone and nobody stands against him any more
	if (FOwed& Due = Owed(this); !Due.Later.IsEmpty() && !InCutscene() && (Due.LaterIn -= Dt) <= 0.f && !Halves.Waits() && PendingSpawns.IsEmpty() && AfterSceneSpawns.IsEmpty() && Alive().IsEmpty())
	{
		if (ULGProgressSubsystem* Pr = GetWorld()->GetSubsystem<ULGProgressSubsystem>()) Pr->Toast(Due.Later, Due.LaterColor, 6.f);
		Due.Later.Reset();
	}
	if (bFinished || Index < 0) return;
	if (Sea) Sea->TickCalls(Dt);
	if (Sea && CutsceneLeft <= 0.f) Sea->Tick(Dt);
	// (a timed beat's clock runs only in play, LGCore::BeatClockRuns)
	if (LGCore::BeatClockRuns(BeatLimit, CutsceneLeft > 0.f)) BeatTime += Dt;
	TickWork(Dt);
	// (the beat Next held behind its exit's scene: started once that scene is done; this beat is not judged again)
	// 1.0.50: and once the last line is said and the boss lies there (LGCore/LGBeatHold.h; never longer than its LongestS). While
	// Arin is falling or dead it waits for the respawn, which starts it
	const auto ArinDown = [&]
	{
		const ALGCharacter* Hero = Arin();
		return (Hero && (Hero->IsFallDying() || (Hero->GetHealth() && Hero->GetHealth()->IsDead()))) || (PlayMode && PlayMode->IsDefeatShowing());
	};
	if (bNextAfterScene)
	{
		if (CutsceneLeft <= 0.f) HeldFor += Dt;
		const ALGCharacter* Hero = Arin();
		const bool bArinDown = ArinDown();
		const bool bLinesLeft = Queue.Num() > 0 || LineLeft > 0.f || (Hero && Hero->IsFinisherScene());
		if (LGCore::BeatHold::Over(HeldFor, CutsceneLeft > 0.f, bLinesLeft, bHeldBoss, bArinDown))
		{
			if (bLinesLeft)
			{
				UE_LOG(LogLastGod, Warning, TEXT("Chapter: %.0f s waited after %s, a line never ended: on with the next beat"), HeldFor, *BeatId);
				Queue.Reset();
				LineLeft = 0.f;
				StopLineVoice();
			}
			EndHold();
			StartBeat(Index + 1, false);
		}
		return;
	}
	TickFoeNet(Dt);
#if !UE_BUILD_SHIPPING
	TickFallQA();
#endif
	if (FirstHalfDown()) BringSecondHalf();
	if (Sea && bLimitFailed) return; // (time is out: a last heave under YOU FELL starts no scene, the try is lost)
	if (Sea && !LGCore::Coast::MayWin(Sea->HasCoast(), ArinDown())) return;
	if (Done(Dt)) Next();
}

void ALGChapterDirector::MakeArena(const FString& Key)
{
	if (ArenasMade.Contains(Key)) return;
	ArenasMade.Add(Key);
	MakeArenaIn(GetWorld(), Key);
}

namespace
{
	// the arenas made in each world (MakeArenaIn: once per world and key; ClearArena lets one be made again)
	TArray<TPair<TWeakObjectPtr<UWorld>, FString>> GArenasDone;
	FName ArenaTag(const FString& Key) { return FName(*(TEXT("LGArena_") + Key)); }
}

void ALGChapterDirector::ClearArena(const FString& Key)
{
	UWorld* World = GetWorld();
	ArenasMade.Remove(Key);
	GArenasDone.RemoveAll([World, &Key](const TPair<TWeakObjectPtr<UWorld>, FString>& D) { return !D.Key.IsValid() || (D.Key.Get() == World && D.Value == Key); });
	int32 Gone = 0;
	for (TActorIterator<AActor> It(World); It; ++It)
		if (It->ActorHasTag(ArenaTag(Key))) { It->Destroy(); ++Gone; }
	if (ALGPlayBounds* PB = ALGPlayBounds::Get(World)) PB->ClearStandIn();
	UE_LOG(LogLastGod, Log, TEXT("Chapter: arena %s taken down (%d props)"), *Key, Gone);
}

void ALGChapterDirector::HideScenery(bool bHide, bool bSky, const FString& Dust, bool bBack, const FString& Keep)
{
	UWorld* World = GetWorld();
	ULGFXSubsystem* FX = World->GetSubsystem<ULGFXSubsystem>();
	ALGCharacter* Hero = Arin();
	// (a place swapped for another: one cut, so the lens's exposure starts from the new place's light and does not adapt
	// out of the old one's over seconds: the village came back dark after the bright yard, cap-h-y1 39.5 s)
	if (bHide != bSceneryHidden)
	{
		if (APlayerController* PC = World->GetFirstPlayerController(); PC && PC->PlayerCameraManager) PC->PlayerCameraManager->SetGameCameraCutThisFrame();
		// and the toasts of the place left behind go with it: they stand still through a scene, so the yard fight's
		// "FURY +40%" came back over the village for a second after LS_B2C1_DrumFree, cap-story-m 99.4 s
		if (ULGProgressSubsystem* Prog = World->GetSubsystem<ULGProgressSubsystem>(); Prog && Prog->Toasts.Num())
		{
			UE_LOG(LogLastGod, Log, TEXT("Chapter: %d toast(s) cleared with the place, the first \"%s\""), Prog->Toasts.Num(), *Prog->Toasts[0].Text.Left(40));
			Prog->Toasts.Reset();
		}
	}
	if (!bHide)
	{
		int32 Shown = 0;
		for (const TWeakObjectPtr<AActor>& W : SceneryHidden) if (AActor* Act = W.Get()) { Act->SetActorHiddenInGame(false); ++Shown; }
		SceneryHidden.Reset();
		for (const TWeakObjectPtr<AActor>& W : SceneryNoCollide) if (AActor* Act = W.Get()) Act->SetActorEnableCollision(true);
		SceneryNoCollide.Reset();
		for (const TWeakObjectPtr<UNiagaraComponent>& W : SceneryPaused) if (UNiagaraComponent* N = W.Get()) N->SetPaused(false);
		SceneryPaused.Reset();
		if (UNiagaraComponent* N = SnowFallHidden.Get()) N->SetHiddenInGame(false);
		SnowFallHidden.Reset();
		if (FX) FX->SetGroundDust(nullptr);
		// (back where he stood before the yard: his feet on the village's own ground, never the top of an arch over it)
		if (bBack && bSceneryHidden && Hero)
		{
			// turned the way the data's home faces, toward what comes next (the lane's top looks down to the mountain
			// gate), not the way he faced as the yard came up: he looked up the lane then, and drum_back opened facing
			// away from its objective while a reload, through the home, faced the gate
			const float BackYaw = bSceneryHasHome ? static_cast<float>(SceneryHome[2]) : SceneryArinYaw;
			bool bSet = false;
			if (bSceneryArinHome)
			{
				// (set down where his body stood clear before the yard, through LGSolid like every relocation of his)
				const FRotator Back(0.f, BackYaw, 0.f);
				bSet = LGSolid::Place(Hero, SceneryArinAt, &Back) || (!bSceneryHasHome && LGSolid::Place(Hero, SceneryArinAt, &Back, 240.f, &SceneryArinAt));
				if (bSet) { if (AController* C = Hero->GetController()) C->SetControlRotation(FRotator(-6.f, BackYaw, 0.f)); }
				else UE_LOG(LogLastGod, Warning, TEXT("Chapter: no clear place where Arin stood before the yard (%s): the home's mark instead"), *SceneryArinAt.ToCompactString());
			}
			if (!bSet && bSceneryHasHome)
				if (ALGGameMode* M = World->GetAuthGameMode<ALGGameMode>()) M->PlaceArinJs(SceneryHome[0], SceneryHome[1], SceneryHome[2]);
		}
		if (bSceneryHidden) UE_LOG(LogLastGod, Log, TEXT("Chapter: the map's scenery back (%d actors)"), Shown);
		bSceneryHidden = false;
		return;
	}
	if (bSceneryHidden) return;
	bSceneryHidden = true;
	if (Hero) { SceneryArinAt = Hero->GetActorLocation(); SceneryArinYaw = Hero->GetActorRotation().Yaw; }
	// (he stood in the map's own place: not set down inside the yard first by a checkpoint restart)
	bSceneryArinHome = Hero && (!bSceneryHasHome || FVector::Dist2D(SceneryArinAt, Js(SceneryHome[0], SceneryHome[1])) < 6000.0);
	// On mobile SkyAtmosphere needs a visible IsSky mesh. The existing 500 m
	// dome encloses both sets. Hiding it blacked out the sky and printed a
	// red renderer warning across every frame, including the release.
	// (a place that brings a sky dome of its own takes the map's away on both renderers. Left over the drum yard,
	// the village's grey snow sky stood behind its walls on the phone, and lit it through the sky light)
	const auto IsSkyDome = [](const AActor* Act)
	{
		const AStaticMeshActor* Mesh = Cast<AStaticMeshActor>(Act);
		const UStaticMeshComponent* C = Mesh ? Mesh->GetStaticMeshComponent() : nullptr;
		if (!C || C->Bounds.SphereRadius <= 20000.f) return false;
		const UMaterialInterface* M = C->GetMaterial(0);
		return M && M->GetMaterial() && M->GetMaterial()->bIsSky;
	};
	bool bOwnSky = false;
	if (!Keep.IsEmpty())
		for (TActorIterator<AStaticMeshActor> It(World); It && !bOwnSky; ++It) bOwnSky = It->ActorHasTag(ArenaTag(Keep)) && IsSkyDome(*It);
	const bool bMobileSky = bSky && !bOwnSky && World->GetFeatureLevel() <= ERHIFeatureLevel::ES3_1;
	// (only what the map placed (loaded from its package): never Arin, a foe, a prop an arena spawned or the sun, the
	// sky light, the fog, the atmosphere and the grade that light what stands in its place)
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Act = *It;
		if (!Act) continue;
		// (another arena's props, spawned so never RF_WasLoaded: the booktwo_climb's stood in the yard's sky)
		// (the tags read in place, not copied per actor across the whole world)
		bool bOtherArena = false;
		for (const FName& Tag : Act->Tags)
			if (Tag.ToString().StartsWith(TEXT("LGArena_")) && (Keep.IsEmpty() || Tag != ArenaTag(Keep))) { bOtherArena = true; break; }
		if (!Act || !(Act->HasAnyFlags(RF_WasLoaded) || Act->ActorHasTag(ALGPlayBounds::PropTag()) || Act->ActorHasTag(ULGSetMends::Tag()) || bOtherArena) || Act->IsHidden()) continue;
		const bool bMesh = Act->IsA<AStaticMeshActor>() || Act->IsA<ASkeletalMeshActor>() || Act->IsA<ADecalActor>() || Act->IsA<ANiagaraActor>() || Act->IsA<ALocalFogVolume>();
		const bool bLocalLight = Act->IsA<ALight>() && !Act->IsA<ADirectionalLight>();
		if (!bMesh && !bLocalLight) continue;
		if (!bSky && Act->IsA<AStaticMeshActor>() && Act->GetComponentsBoundingBox(true).GetExtent().GetMax() > 20000.0) continue;
		if (bMobileSky && IsSkyDome(Act)) continue;
		Act->SetActorHiddenInGame(true);
		SceneryHidden.Add(Act);
		// (and off the CPU while the yard stands: no collision for the queries to walk, no effect simulating unseen)
		if (Act->GetActorEnableCollision()) { Act->SetActorEnableCollision(false); SceneryNoCollide.Add(Act); }
		if (const ANiagaraActor* NA = Cast<ANiagaraActor>(Act))
			if (UNiagaraComponent* N = NA->GetNiagaraComponent(); N && N->IsActive() && !N->IsPaused()) { N->SetPaused(true); SceneryPaused.Add(N); }
	}
	// the falling snow riding his lens (ALGCharacter::BeginPlay)
	if (Hero)
	{
		TInlineComponentArray<UNiagaraComponent*> Systems(Hero);
		for (UNiagaraComponent* C : Systems)
			if (C && C->GetAsset() && C->GetAsset()->GetName() == TEXT("NS_SnowFall") && !C->bHiddenInGame) { C->SetHiddenInGame(true); SnowFallHidden = C; break; }
	}
	if (FX && !Dust.IsEmpty()) FX->SetGroundDust(LoadObject<UNiagaraSystem>(nullptr, *Dust, nullptr, LOAD_NoWarn | LOAD_Quiet));
	UE_LOG(LogLastGod, Log, TEXT("Chapter: the map's scenery hidden (%d actors%s, %d without collision, %d effects paused, the lens's snow %s, dust %s)"), SceneryHidden.Num(), bSky && !bMobileSky ? TEXT(" with the sky dome") : TEXT(""), SceneryNoCollide.Num(), SceneryPaused.Num(),
		SnowFallHidden.IsValid() ? TEXT("off") : TEXT("not found"), Dust.IsEmpty() ? TEXT("none") : *Dust);
}

void ALGChapterDirector::MakeArenaIn(UWorld* World, const FString& Key)
{
	TArray<TPair<TWeakObjectPtr<UWorld>, FString>>& Done = GArenasDone;
	Done.RemoveAll([](const TPair<TWeakObjectPtr<UWorld>, FString>& D) { return !D.Key.IsValid(); });
	if (!World || Done.ContainsByPredicate([World, &Key](const TPair<TWeakObjectPtr<UWorld>, FString>& D) { return D.Key.Get() == World && D.Value == Key; })) return;
	Done.Add({ World, Key });
	FString Text;
	TSharedPtr<FJsonObject> ArenaRoot;
	if (!FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / TEXT("Data/Arenas.json"))) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), ArenaRoot) || !ArenaRoot.IsValid()) return;
	const TSharedPtr<FJsonObject>* Entry = nullptr;
	if (!ArenaRoot->TryGetObjectField(Key, Entry)) return;
	auto Load = [](const FString& Path) -> UObject* { return LoadObject<UObject>(nullptr, *(Path.Contains(TEXT(".")) ? Path : Path + TEXT(".") + FPaths::GetBaseFilename(Path)), nullptr, LOAD_NoWarn | LOAD_Quiet); };
	// "area" (JS metres [x, z] corners): a place of its own off the map's ground stands in for its play area
	if (const TArray<TSharedPtr<FJsonValue>>* Area = nullptr; (*Entry)->TryGetArrayField(TEXT("area"), Area))
	{
		TArray<FVector2D> Poly;
		for (const TSharedPtr<FJsonValue>& C : *Area)
			if (const TArray<TSharedPtr<FJsonValue>>* XZ = nullptr; C->TryGetArray(XZ) && XZ->Num() >= 2) Poly.Add(FVector2D((*XZ)[0]->AsNumber(), (*XZ)[1]->AsNumber()));
		if (ALGPlayBounds* PB = ALGPlayBounds::Get(World)) PB->SetStandIn(Poly);
	}
	// the floor: the lake's material swapped on the meshes that wear it
	int32 Floors = 0, Made = 0;
	const TSharedPtr<FJsonObject>* Floor = nullptr;
	if ((*Entry)->TryGetObjectField(TEXT("floor"), Floor))
	{
		UMaterialInterface* From = Cast<UMaterialInterface>(Load((*Floor)->GetStringField(TEXT("from"))));
		UMaterialInterface* To = Cast<UMaterialInterface>(Load((*Floor)->GetStringField(TEXT("to"))));
		// "vectors": the material's own numbers for this floor (its relief is a scan's sheet, and at full height the sheet's seams lay on the lake as black splinters)
		if (const TSharedPtr<FJsonObject>* Vectors = nullptr; To && (*Floor)->TryGetObjectField(TEXT("vectors"), Vectors))
		{
			UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(To, World);
			for (const auto& P : (*Vectors)->Values)
				if (const TArray<TSharedPtr<FJsonValue>>* C = nullptr; M && P.Value->TryGetArray(C) && C->Num() >= 3)
					M->SetVectorParameterValue(FName(*FString(*P.Key)), FLinearColor((*C)[0]->AsNumber(), (*C)[1]->AsNumber(), (*C)[2]->AsNumber()));
			if (M) To = M;
		}
		if (From && To)
			for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
				if (It->GetWorld() == World)
					for (int32 I = 0; I < It->GetNumMaterials(); ++I)
						if (It->GetMaterial(I) == From) { It->SetMaterial(I, To); ++Floors; }
	}
	const TArray<TSharedPtr<FJsonValue>>* Props = nullptr;
	if ((*Entry)->TryGetArrayField(TEXT("props"), Props))
		for (const TSharedPtr<FJsonValue>& V : *Props)
		{
			const TSharedPtr<FJsonObject> P = V->AsObject();
			UStaticMesh* Mesh = P ? Cast<UStaticMesh>(Load(P->GetStringField(TEXT("mesh")))) : nullptr;
			const TArray<TSharedPtr<FJsonValue>>* At = nullptr, *R = nullptr, *S = nullptr;
			if (!Mesh || !P->TryGetArrayField(TEXT("at"), At) || At->Num() < 3) continue;
			if (ALGArenaSet::Take(World, *Entry, P, Mesh, ArenaTag(Key))) { ++Made; continue; } // (part 13: many of one mesh, drawn as one)
			FRotator Rot = FRotator::ZeroRotator;
			if (P->TryGetArrayField(TEXT("rot"), R) && R->Num() >= 3) Rot = FRotator((*R)[0]->AsNumber(), (*R)[1]->AsNumber(), (*R)[2]->AsNumber());
			FVector Scale(1.0);
			if (P->TryGetArrayField(TEXT("scale"), S) && S->Num() >= 3) Scale = FVector((*S)[0]->AsNumber(), (*S)[1]->AsNumber(), (*S)[2]->AsNumber());
			FActorSpawnParameters SP;
			SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			SP.ObjectFlags |= RF_Transient;
			AStaticMeshActor* Prop = World->SpawnActor<AStaticMeshActor>(LG::FromJs((*At)[0]->AsNumber(), (*At)[1]->AsNumber(), (*At)[2]->AsNumber()), Rot, SP);
			if (!Prop) continue;
			Prop->Tags.Add(ArenaTag(Key));
			UStaticMeshComponent* C = Prop->GetStaticMeshComponent();
			C->SetMobility(EComponentMobility::Movable);
			C->SetStaticMesh(Mesh);
			Prop->SetActorScale3D(Scale);
			FString MatPath;
			if (P->TryGetStringField(TEXT("material"), MatPath))
				if (UMaterialInterface* Mat = Cast<UMaterialInterface>(Load(MatPath)))
					for (int32 I = 0; I < C->GetNumMaterials(); ++I) C->SetMaterial(I, Mat);
			bool bCollide = false, bShadow = true;
			P->TryGetBoolField(TEXT("collide"), bCollide);
			P->TryGetBoolField(TEXT("shadow"), bShadow);
			C->SetCollisionEnabled(bCollide ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
			// (the lens passes through props: they never pull the camera in)
			// (the view sees through rocks: not through rock, ice cliff or wall, which stop it as the
			// level's own do; LGCore/LGPropRules.h)
			const float PropHeight = static_cast<float>(C->Bounds.BoxExtent.Z) * 2.f;
			const LGCore::PropRules::EKind PropKind = LGCore::PropRules::KindOf(TCHAR_TO_UTF8(*Mesh->GetName()), PropHeight);
			if (!bCollide || (PropKind != LGCore::PropRules::EKind::Solid && PropKind != LGCore::PropRules::EKind::Arch)) C->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
			// (a prop without collision answers as the level's collision-less scenery does: the camera guard made its one
			// pass over those long before this arena was dressed)
			if (!bCollide) LGSolid::SolidifyProp(C);
			C->SetCastShadow(bShadow);
			C->bAffectDistanceFieldLighting = false;
			LGArenaDress::Extras(Prop, C, P);   // the village's materials, a pit's fire and light
			ALGArenaSet::Lens(C, P);            // (part 13: "lens": true stops the lens as a wall does)
			// (the dead who sit by the coast's houses have no shape of their own: he stops at them as at the living)
			if (Mesh->GetName().StartsWith(TEXT("SM_Coast_Seated"))) ULGPeopleStop::Name(Prop, Mesh->GetName());
			++Made;
		}
	UE_LOG(LogLastGod, Log, TEXT("Chapter: arena %s: %d props, floor on %d sections"), *Key, Made, Floors);
}

TArray<TPair<FVector2D, float>> ALGChapterDirector::PeekSpots() const
{
	TArray<TPair<FVector2D, float>> Out;
	for (const TSharedPtr<FJsonObject>& B : Beats)
	{
		double X, Z, R;
		if (Num2(B, TEXT("checkpoint"), X, Z, &R)) Out.Add({ FVector2D(X, Z), static_cast<float>(R) });
		const TSharedPtr<FJsonObject>* U = nullptr;
		if (B->TryGetObjectField(TEXT("until"), U) && (Num2(*U, TEXT("reach"), X, Z, &R) || Num2(*U, TEXT("interact"), X, Z, &R))) Out.Add({ FVector2D(X, Z), 0.f });
	}
	return Out;
}

bool ALGChapterDirector::GetGoal(FVector& OutAt, FString& OutKind) const
{
	if (!Until.IsValid() || CutsceneLeft > 0.f || bNextAfterScene) { OutKind = TEXT("wait"); return false; }
	double X, Z, R;
	FString S;
	bool bB = false;
	if (Sea && Sea->Goal(OutAt, OutKind, bB)) return bB;
	if (Num2(Until, TEXT("reach"), X, Z, &R)) { OutAt = Js(X, Z); OutKind = TEXT("reach"); return true; }
	if (Num2(Until, TEXT("interact"), X, Z, &R)) { OutAt = Js(X, Z); OutKind = TEXT("interact"); return true; }
	// the Drumback while it runs; after, its guards and its drummer are a fight
	if (Until->HasField(TEXT("drumback")) && Drumback.IsValid() && !Drumback->IsDone()) { OutAt = Drumback->GetActorLocation(); OutKind = TEXT("drumback"); return true; }
	// the drake fight while it runs (the chapter bot hands it to the fight's own bot)
	if (Until->HasField(TEXT("drake")))
	{
		if (!DrakeFight.IsValid() || DrakeFight->IsDone()) { OutKind = TEXT("wait"); return false; }
		OutAt = DrakeFight->GetActorLocation();
		OutKind = TEXT("drake");
		return true;
	}
	// (a boss phase by health, "foeHealth", is a fight too)
	if (Until->HasField(TEXT("drumback")) || (Until->TryGetBoolField(TEXT("kill"), bB) && bB) || (Until->TryGetBoolField(TEXT("boss"), bB) && bB) || Until->HasField(TEXT("foeHealth")))
	{
		float Best = 1e12f;
		const ALGCharacter* Hero = Arin();
		for (const TWeakObjectPtr<ALGEnemy>& E : Alive())
			if (E.IsValid() && Hero)
			{
				const float D = FVector::DistSquared(E->GetActorLocation(), Hero->GetActorLocation());
				if (D < Best) { Best = D; OutAt = E->GetActorLocation(); }
			}
		// he begins this fight within walls ("out": the way out of them, and the middle and reach of the place): first out by
		// the door, unless a foe is upon him. Tallow's scene leaves him looking at the kiln's arch, and LookToGoal turned him to the
		// shield men 36 m off, that is to the bricks
		const TArray<TSharedPtr<FJsonValue>>* Door = nullptr;
		if (Hero && Best > 900.f * 900.f && Until->TryGetArrayField(TEXT("out"), Door) && Door->Num() == 5 &&
			FVector::Dist2D(Hero->GetActorLocation(), Js((*Door)[2]->AsNumber(), (*Door)[3]->AsNumber())) < (*Door)[4]->AsNumber() * 100.0)
		{
			OutAt = Js((*Door)[0]->AsNumber(), (*Door)[1]->AsNumber());
			OutKind = TEXT("reach");
			return true;
		}
		OutKind = TEXT("fight");
		return Best < 1e12f;
	}
	const ALGCharacter* Hero = Arin();
	if (Until->HasField(TEXT("lanterns")) && Hero)
	{
		float Best = 1e12f;
		for (TActorIterator<ALGTitheLantern> It(GetWorld()); It; ++It)
		{
			if (It->IsBroken()) continue;
			const float D = FVector::DistSquared(It->GetActorLocation(), Hero->GetActorLocation());
			if (D < Best) { Best = D; OutAt = It->GetActorLocation(); OutKind = TEXT("strike"); }
		}
		return Best < 1e12f;
	}
	if (Until->TryGetStringField(TEXT("puzzle"), S))
	{
		const ALGChapterPuzzle* P = ALGChapterPuzzle::FindById(GetWorld(), FName(*S));
		if (!P || P->IsSolved()) return false;
		OutAt = P->GetActorLocation();
		OutKind = TEXT("puzzle");
		return true;
	}
	if ((Until->TryGetStringField(TEXT("seal"), S) || Until->TryGetStringField(TEXT("block"), S)) && Hero)
	{
		const FName Want(*S);
		for (TActorIterator<ALGPuzzleActor> It(GetWorld()); It; ++It)
			if (It->Id == Want && !It->IsDone()) { OutAt = It->GetActorLocation(); OutKind = It->BotVerb(); return true; }
		return false;
	}
	OutKind = TEXT("wait");
	return false;
}

// GetGoal is the bot's: where to stand and what to press. What a player is shown is where it leads him
bool ALGChapterDirector::MarkGoal(FVector& InOutAt, const FString& Kind) const
{
	if (Sea && !Sea->MarkGoal(InOutAt, Kind)) return false;
	if (const ALGCharacter* Hero = Arin(); Hero && (Kind == TEXT("reach") || Kind == TEXT("interact")))
		InOutAt.Z = LGCore::ViewAfter::GoalZ(static_cast<float>(InOutAt.Z), LGCore::ViewAfter::StoodZ(StoodZ, static_cast<float>(Hero->GetActorLocation().Z), Hero->GetCharacterMovement()->IsFalling()));
	return true;
}

// (Arin and the view faced different ways): while someone speaks to him, Arin turns to face the
// speaker, and while he speaks he faces the one he answers; only when he stands still with no foe within 8 m, so a
// player walking or fighting is never turned. The yaw eases over about half a second
void ALGChapterDirector::TurnArinToSpeaker(float Dt)
{
	ALGCharacter* A = Arin();
	const FLGLine* Ln = CurrentLine();
	// part 12: the scene says whom or what he looks at ("faces"), spoken to or not
	const FLGCutFace* Told = nullptr;
	if (bCutPlaying) for (const FLGCutFace& F : CutFaces) if (CutsceneTime >= F.At) Told = &F;
	if (A && Told && WalkLeft <= 0.f)
	{
		FVector To = Told->Spot;
		if (!Told->Who.IsEmpty())
		{
			const AActor* B = LGUE3::SpeakerBody(GetWorld(), Told->Who);
			if (!B || B == A) return;
			To = B->GetActorLocation();
		}
		To = (To - A->GetActorLocation()) * FVector(1.f, 1.f, 0.f);
		if (To.SizeSquared() > 30.f * 30.f) A->SetActorRotation(FMath::RInterpTo(FRotator(0.f, A->GetActorRotation().Yaw, 0.f), FRotator(0.f, To.Rotation().Yaw, 0.f), Dt, CutsceneTime < 0.1f ? 0.f : 6.f));
		return;
	}
	if (!A || !Ln || Ln->Speaker.IsEmpty() || !LGUE3::SceneFramingOn() || WalkLeft > 0.f) return;
	AActor* Sp = LGUE3::SpeakerBody(GetWorld(), Ln->Speaker);
	if (Sp && Sp != A) FaceListener = Sp;
	AActor* Target = Sp && Sp != A ? Sp : (Sp == A ? FaceListener.Get() : nullptr);
	if (!Target || Target->IsHidden()) return;
	// (in play only: a player walking is never turned, and a foe near means a fight; in a scene the player has no control
	// and the scene's own foes stand about: Book Two's gate scene had raiders round Arin and he never turned)
	const bool bScene = InCutscene();
	if (!bScene && A->GetVelocity().Size2D() > 15.f) return;
	const FVector At = A->GetActorLocation();
	const FVector To = (Target->GetActorLocation() - At) * FVector(1.f, 1.f, 0.f);
	// (up to 30 m: a giant speaker, Mardun on the ice, stands far off and Arin faced away from him)
	if (To.SizeSquared() < 50.f * 50.f || To.SizeSquared() > 3000.f * 3000.f) return;
	if (!bScene)
		for (const TWeakObjectPtr<ALGEnemy>& E : Alive())
			// (C3-15: and a boss at any distance: Saska calls from behind him as the Thornwarden stands up 13 m off, and
			// a player who stood still would have been turned round to her, his back to the boss)
			if (E.IsValid() && E.Get() != Target && (E->IsBoss() || FVector::DistSquared2D(E->GetActorLocation(), At) < 800.f * 800.f)) return;
	FRotator Want(0.f, To.Rotation().Yaw, 0.f);
	const FRotator Now = A->GetActorRotation();
	// (in play only so far round that his back stays to the lens, LGCore/LGViewAfter.h)
	if (const AController* C = !bScene && LGUE3::ViewAfterOn() ? A->GetController() : nullptr)
		Want.Yaw = LGCore::ViewAfter::TurnTo(static_cast<float>(Want.Yaw), static_cast<float>(C->GetControlRotation().Yaw), static_cast<float>(Now.Yaw));
	if (FMath::Abs(FRotator::NormalizeAxis(Want.Yaw - Now.Yaw)) < 2.f) return;
	A->SetActorRotation(FMath::RInterpTo(FRotator(0.f, Now.Yaw, 0.f), Want, Dt, 6.f));
}

// ---------------------------------------------------------------- the first picture of play after a scene (LGCore/LGViewAfter.h)
bool ALGChapterDirector::OnlyListens() const
{
	if (CutsceneLeft > 0.f || bFinished) return false;
	if (bNextAfterScene) return true;
	if (!Until.IsValid() || !Until->HasField(TEXT("talk"))) return false;
	for (const auto& F : Until->Values) if (FString(*F.Key) != TEXT("talk") && FString(*F.Key) != TEXT("time")) return false;
	return true;
}

void ALGChapterDirector::ViewAfterScene()
{
	if (!bViewAfter || bNextAfterScene) return; // (a beat that waits for its own scene: nobody plays before it)
	bViewAfter = false;
	ALGCharacter* Hero = Arin();
	APlayerController* PC = Hero ? Cast<APlayerController>(Hero->GetController()) : nullptr;
	if (!PC || CutsceneLeft > 0.f || bFinished || Hero->IsCinematic()) return;
	// (a cut: the lens does not fly to him through whoever stands about. EndSequence has begun its way back, for the scene that follows
	// at once on another: that way is over here)
	if (APlayerCameraManager* PCM = PC->PlayerCameraManager; PCM && !bViewBlends && PC->GetViewTarget() == Hero)
	{
		if (PCM->PendingViewTarget.Target) PCM->BlendTimeToGo = 0.f;
		PCM->SetGameCameraCutThisFrame();
	}
	if (!bViewKeepsYaw) LookToGoal();
}

bool ALGChapterDirector::LookToGoal()
{
	namespace VA = LGCore::ViewAfter;
	UWorld* World = GetWorld();
	ALGCharacter* Hero = Arin();
	AController* C = Hero ? Hero->GetController() : nullptr;
	const USpringArmComponent* Arm = Hero ? Hero->GetSpringArm() : nullptr;
	if (!C || !Arm) return false;
	const FVector Flat(1.f, 1.f, 0.f), His = Hero->GetActorLocation();
	FVector At = His;
	FString Kind;
	const ALGGameMode* Mode = World->GetAuthGameMode<ALGGameMode>();
	bool bGoal = (Mode && Mode->GetObjectiveTarget(At)) || (GetGoal(At, Kind) && MarkGoal(At, Kind));
	if (!bGoal && PendingSpawns.Num())
	{
		// (a fight whose men come one a frame: the middle of where they will stand)
		FVector Sum = FVector::ZeroVector;
		int32 Num = 0;
		double X = 0.0, Z = 0.0;
		for (const TSharedPtr<FJsonObject>& O : PendingSpawns) if (Num2(O, TEXT("at"), X, Z)) { Sum += Js(X, Z); ++Num; }
		if ((bGoal = Num > 0)) At = Sum / Num;
	}
	const FVector To = (At - His) * Flat;
	bGoal = bGoal && To.Size() > VA::GoalNearCm;
	// (no goal, or he stands at it: the lens goes behind him as the scene left him, turned to its person)
	const float Way = static_cast<float>(bGoal ? To.Rotation().Yaw : Hero->GetActorRotation().Yaw);
	// who says the first line, if they stand near
	const FString Says = LineLeft > 0.f ? Line.Speaker : Queue.Num() ? Queue[0].Speaker : FString();
	const AActor* Voice = Says.IsEmpty() ? nullptr : LGUE3::SpeakerBody(World, Says);
	const FVector ToVoice = Voice ? (Voice->GetActorLocation() - His) * Flat : FVector::ZeroVector;
	const bool bVoice = Voice && Voice != Hero && !Voice->IsHidden() && ToVoice.Size() > 80.f && ToVoice.Size() < 1500.f;
	TArray<FVector, TInlineAllocator<16>> People;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		const ALGEnemy* Foe = Cast<ALGEnemy>(*It);
		if (*It == Hero || It->IsHidden() || (!It->IsA<ASkeletalMeshActor>() && !It->IsA<APawn>()) || (Foe && Foe->IsDead())) continue;
		if (FVector::DistSquared2D(It->GetActorLocation(), His) < 700.f * 700.f && FMath::Abs(It->GetActorLocation().Z - His.Z) < 250.f) People.Add(It->GetActorLocation());
	}
	const FVector ArmAt = Arm->GetComponentLocation() + Arm->TargetOffset;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LGViewAfter), false, Hero);
	VA::FTry Tries[VA::NumOffs];
	for (int32 I = 0; I < VA::NumOffs; ++I)
	{
		VA::FTry& T = Tries[I];
		T.OffDeg = VA::Offs[I];
		T.bGoal = bGoal;
		T.bVoice = bVoice;
		T.VoiceDeg = bVoice ? VA::Turn(Way, static_cast<float>(ToVoice.Rotation().Yaw)) : 0.f;
		const FRotator R(VA::PitchDeg, Way + T.OffDeg, 0.f);
		const FRotationMatrix M(R);
		const FVector End = ArmAt - R.Vector() * VA::ArmCm + M.TransformVector(Arm->SocketOffset);
		FHitResult Hit;
		float Share = 1.f;
		if (LGUE3::SweepLens(World, Hit, ArmAt, End, ECC_Camera, 15.f, Q)) Share = Hit.bStartPenetrating ? 0.f : Hit.Time;
		T.Arm = VA::ArmCm * Share;
		if (LGUE3::SweepLens(World, Hit, ArmAt, ArmAt + (R.Vector() * Flat).GetSafeNormal() * VA::AheadCm, ECC_Camera, 20.f, Q)) T.Ahead = Hit.bStartPenetrating ? 0.f : VA::AheadCm * Hit.Time;
		const FVector Lens = ArmAt + (End - ArmAt) * Share, Fwd = (R.Vector() * Flat).GetSafeNormal(), Right = M.GetUnitAxis(EAxis::Y);
		const float ArmLong = static_cast<float>(FVector::DotProduct(His - Lens, Fwd)), ArinSide = static_cast<float>(FVector::DotProduct(His - Lens, Right));
		if (bGoal) T.bBehind = VA::Behind(static_cast<float>(FVector::DotProduct(At - Lens, Fwd)), static_cast<float>(FVector::DotProduct(At - Lens, Right)), ArmLong, ArinSide);
		for (const FVector& P : People)
		{
			bool bBefore = false, bClose = false;
			VA::Person(static_cast<float>(FVector::DotProduct(P - Lens, Fwd)), static_cast<float>(FVector::DotProduct(P - Lens, Right)), ArmLong, ArinSide, bBefore, bClose);
			T.Before += bBefore;
			T.Close += bClose;
		}
	}
	const VA::FTry& Take = Tries[FMath::Max(0, VA::Best(Tries, VA::NumOffs))];
	if (bGoal) Hero->SetActorRotation(FRotator(0.f, Way, 0.f));
	C->SetControlRotation(FRotator(VA::PitchDeg, Way + Take.OffDeg, 0.f));
	UE_LOG(LogLastGod, Log, TEXT("Chapter: play begins in beat %s: he looks %.0f, %s; the lens %.0f from it, its arm %.0f cm, %d before him, %d close"), *BeatId, Way,
		bGoal ? *FString::Printf(TEXT("to the goal %.1f m off"), To.Size() / 100.0) : TEXT("as the scene left him"), Take.OffDeg, Take.Arm, Take.Before, Take.Close);
	return bGoal;
}

// Every scene now begins with Arin turned to its focal person or foe, the view behind him turned the same way, and a
// foe's scene walks him the last metres onto his mark.
static TAutoConsoleVariable<int32> CVarSceneStage(TEXT("lg.SceneStage"), 1, TEXT("1.0.49 (LGCore::Stage): a scene begins with Arin turned to its focal person or foe, a foe's scene with him walking onto his mark. 0: Arin keeps the facing the player left him in (1.0.48)"));

namespace
{
	void SetArinYaw(ALGCharacter* Hero, float Yaw)
	{
		if (!Hero) return;
		Hero->SetActorRotation(FRotator(0.f, Yaw, 0.f));
		if (AController* C = Hero->GetController()) C->SetControlRotation(FRotator(-6.f, Yaw, 0.f));
	}
}

void ALGChapterDirector::StageBefore(const TSharedPtr<FJsonObject>& A)
{
	SceneFocal.Reset();
	SceneFocalName.Reset();
	StageAction = A;
	bFocalPending = bFocalLineAudit = false;
	WalkLeft = 0.f;
	bStartAudit = true;
	if (CVarSceneStage.GetValueOnGameThread() == 0 || !A.IsValid()) return;
	// the people placed from Arin ("rel": Saska beside him) stand where the data meant them: from the way he walked in
	// (or the data's "face"), not the way the player last turned him; a "place" before the scene keeps the data's yaw
	double Face = 0.0;
	if (A->TryGetNumberField(TEXT("face"), Face)) SetArinYaw(Arin(), static_cast<float>(Face));
	else if (!bPlacedInActions && bHaveWalkYaw) SetArinYaw(Arin(), LastWalkYaw);
}

AActor* ALGChapterDirector::FindFocal(const TSharedPtr<FJsonObject>& A, FString& OutWho) const
{
	UWorld* W = GetWorld();
	const ALGCharacter* Hero = Arin();
	if (!W || !Hero) return nullptr;
	FString Focus;
	if (A.IsValid() && A->TryGetStringField(TEXT("focus"), Focus))
	{
		if (Focus == TEXT("none")) return nullptr;
		if (AActor* B = LGUE3::SpeakerBody(W, Focus); B && B != Hero) { OutWho = Focus; return B; }
	}
	// the first line spoken by someone with a body who is not Arin
	std::vector<LGCore::Stage::FLineWho> Who;
	TArray<AActor*> Bodies;
	for (const FLGLine& L : CutLines)
	{
		AActor* B = L.Speaker.IsEmpty() || L.Speaker == TEXT("Arin") ? nullptr : LGUE3::SpeakerBody(W, L.Speaker);
		if (B == Hero || (B && B->IsHidden())) B = nullptr;
		Who.push_back({ TCHAR_TO_UTF8(*L.Speaker), B != nullptr });
		Bodies.Add(B);
	}
	const int I = LGCore::Stage::FocalLine(Who);
	if (I >= 0) { OutWho = CutLines[I].Speaker; return Bodies[I]; }
	// a foe's scene with no line of its own: the nearest boss standing within 30 m
	ALGEnemy* Best = nullptr;
	float BestD = 3000.f * 3000.f;
	for (TActorIterator<ALGEnemy> It(W); It; ++It)
		if (It->IsBoss() && !It->IsDead() && !It->IsHidden())
			if (const float D = FVector::DistSquared2D(It->GetActorLocation(), Hero->GetActorLocation()); D < BestD) { BestD = D; Best = *It; }
	if (Best) OutWho = Best->GetName();
	return Best;
}

// (off by default: on their data marks each line is the
// speaker's own close-up with the lit cabin behind, which read better)
static TAutoConsoleVariable<int32> CVarStandSpeakers(TEXT("lg.StandSpeakers"), 0, TEXT("r1049: 1 = a scene's speakers stand within talking distance of Arin (LGCore::Talk::StandAt); 0 (default) = where the data put them"), ECVF_Default);

void ALGChapterDirector::StandSpeakers(const TArray<TSharedPtr<FJsonValue>>& People)
{
	ALGCharacter* Hero = Arin();
	if (!Hero || CVarStandSpeakers.GetValueOnGameThread() == 0) return;
	namespace TK = LGCore::Talk;
	const FVector HeroAt = Hero->GetActorLocation();
	const TK::Spot A{ HeroAt.X / 100.0, HeroAt.Y / 100.0 };
	TSet<FString> Speakers;
	for (const FLGLine& L : CutLines) if (!L.Speaker.IsEmpty() && L.Speaker != TEXT("Arin")) Speakers.Add(L.Speaker);
	// who may be moved: a plain person of the scene who speaks, standing still where the data put them
	TArray<FString> Movable;
	for (const TSharedPtr<FJsonValue>& V : People)
	{
		const TSharedPtr<FJsonObject> P = V->AsObject();
		if (!P) continue;
		const FString Name = P->GetStringField(TEXT("name"));
		bool bKeep = false;
		P->TryGetBoolField(TEXT("keep"), bKeep);
		if (bKeep || !Speakers.Contains(Name) || !P->HasField(TEXT("at")) || Movable.Contains(Name)) continue;
		bool bMoving = false;
		for (const TCHAR* F : { TEXT("to"), TEXT("rise"), TEXT("sink"), TEXT("boss"), TEXT("atBoss"), TEXT("rel"), TEXT("scale"), TEXT("rate"), TEXT("clipAt"), TEXT("ice") })
			bMoving = bMoving || P->HasField(F);
		if (!bMoving) Movable.Add(Name);
	}
	for (const FString& Name : Movable)
	{
		const TWeakObjectPtr<AActor>* Found = CutPeople.Find(Name);
		AActor* Body = Found ? Found->Get() : nullptr;
		if (!Body) continue;
		const FVector From = Body->GetActorLocation();
		std::vector<TK::Spot> Others;
		std::vector<bool> OtherSpeaks;
		for (const TPair<FString, TWeakObjectPtr<AActor>>& O : CutPeople)
			if (O.Value.IsValid() && O.Value.Get() != Body)
			{
				Others.push_back({ O.Value->GetActorLocation().X / 100.0, O.Value->GetActorLocation().Y / 100.0 });
				OtherSpeaks.push_back(Speakers.Contains(O.Key));
			}
		const std::vector<TK::Spot> Try = TK::StandAt(A, { From.X / 100.0, From.Y / 100.0 }, Others, OtherSpeaks);
		if (Try.empty()) continue;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LGStandSpeaker), false, Hero);
		Q.AddIgnoredActor(Body);
		bool bPlaced = false;
		for (const TK::Spot& S : Try)
		{
			const FVector Xy(S.X * 100.0, S.Y * 100.0, 0.0);
			// the ground there: from his chest height down (never a roof over it), within 1 m of his own feet
			FHitResult G;
			const float FeetZ = HeroAt.Z - Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			if (!GetWorld()->LineTraceSingleByChannel(G, FVector(Xy.X, Xy.Y, FeetZ + 120.f), FVector(Xy.X, Xy.Y, FeetZ - 150.f), ECC_WorldStatic, Q) || G.bStartPenetrating) continue;
			if (FMath::Abs(G.ImpactPoint.Z - FeetZ) > 100.f) continue;
			const FVector Feet = G.ImpactPoint;
			// room for a body, and nothing between his eyes and hers
			if (GetWorld()->OverlapAnyTestByChannel(Feet + FVector(0, 0, 100.f), FQuat::Identity, ECC_WorldStatic, FCollisionShape::MakeCapsule(30.f, 70.f), Q)) continue;
			FHitResult Sight;
			if (GetWorld()->LineTraceSingleByChannel(Sight, HeroAt + FVector(0, 0, 60.f), Feet + FVector(0, 0, 155.f), ECC_Visibility, Q)) continue;
			const float Yaw = static_cast<float>((HeroAt - Feet).Rotation().Yaw);
			Body->SetActorLocationAndRotation(Feet, FRotator(0.f, Yaw - 90.f, 0.f));
			for (FCutMove& M : CutMoves) if (M.Who == Body) { M.From = M.To = Feet; }
			UE_LOG(LogLastGod, Log, TEXT("Chapter: %s: %s stood %.1f m from Arin (the data had %.1f m)"), *CutName, *Name, FVector::Dist2D(Feet, HeroAt) / 100.f, FVector::Dist2D(From, HeroAt) / 100.f);
			bPlaced = true;
			break;
		}
		if (!bPlaced) UE_LOG(LogLastGod, Log, TEXT("Chapter: %s: %s stays %.1f m from Arin (no clear ground within talking distance)"), *CutName, *Name, FVector::Dist2D(From, HeroAt) / 100.f);
	}
}

void ALGChapterDirector::StageScene(const TSharedPtr<FJsonObject>& A)
{
	if (!A.IsValid()) return;
	FString Who;
	AActor* F = FindFocal(A, Who);
	if (!F)
	{
		// (a body the sequence spawns itself is looked for again once it is in: Tick, bCutScanned)
		bFocalPending = !bCutScanned;
		return;
	}
	bFocalPending = false;
	SceneFocal = F;
	SceneFocalName = Who;
	bFocalLineAudit = true;
	// (lg.SceneStage 0: the focal one is still known, for the scene gate's before run, and Arin is left as he was)
	if (CVarSceneStage.GetValueOnGameThread() == 0) return;
	FaceArin(F, true);
	UE_LOG(LogLastGod, Log, TEXT("Chapter: %s: Arin turned to %s%s"), *CutName, *Who, WalkLeft > 0.f ? TEXT(", walking onto his mark") : TEXT(""));
}

void ALGChapterDirector::FaceArin(AActor* Focal, bool bWalk)
{
	ALGCharacter* Hero = Arin();
	if (!Hero || !Focal) return;
	const FVector At = Hero->GetActorLocation();
	const FVector To = (Focal->GetActorLocation() - At) * FVector(1.f, 1.f, 0.f);
	if (To.SizeSquared() < 40.f * 40.f) return;
	SetArinYaw(Hero, LGCore::Stage::YawTo(To.X, To.Y));
	FaceListener = Focal;
	if (!bWalk || !StageAction.IsValid()) return;
	// the walk onto the mark: a foe's scene (a boss, or a scene person in a boss's look), or the data's "walkIn" metres
	const bool bFoe = Cast<ALGEnemy>(Focal) != nullptr || BossPeople.Contains(SceneFocalName);
	double Data = 0.0;
	const bool bData = StageAction->TryGetNumberField(TEXT("walkIn"), Data);
	const FVector Dir = To.GetSafeNormal();
	// the room clear behind him along the line (scenery and bodies stop it), less a margin
	float Clear = LGCore::Stage::WalkInMetres;
	if (const UCapsuleComponent* Cap = Hero->GetCapsuleComponent())
	{
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LGStageWalkIn), false, Hero);
		FHitResult Hit;
		const FVector Back = At - Dir * (LGCore::Stage::WalkInMetres * 100.f + 30.f);
		if (GetWorld()->SweepSingleByChannel(Hit, At, Back, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(Cap->GetScaledCapsuleRadius(), Cap->GetScaledCapsuleHalfHeight() * 0.8f), Q))
			Clear = FMath::Max(0.f, Hit.Distance / 100.f - 0.3f);
	}
	const float M = LGCore::Stage::WalkIn(bFoe, bData, Data, Clear);
	if (M <= 0.f) return;
	FVector Start = At - Dir * M * 100.f;
	FHitResult G;
	FCollisionQueryParams GQ(SCENE_QUERY_STAT(LGStageGround), false, Hero);
	const float Half = Hero->GetCapsuleComponent() ? Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 96.f;
	if (GetWorld()->LineTraceSingleByChannel(G, Start + FVector(0, 0, 200.f), Start - FVector(0, 0, 600.f), ECC_WorldStatic, GQ)) Start.Z = G.ImpactPoint.Z + Half + 2.f;
	else return;
	// (his mark only where his body stands clear of the scenery)
	if (LGSolid::Blocked(Hero, Start)) return;
	WalkMark = At;
	WalkDir = Dir;
	LGSolid::Place(Hero, Start, nullptr, 0.f);
	WalkLeft = LGCore::Stage::WalkInMaxSeconds;
}

void ALGChapterDirector::TickStage(float Dt)
{
	ALGCharacter* Hero = Arin();
	// the way Arin walks in play (not the way the view looks): a scene's "rel" people stand from it
	if (Hero && !InCutscene() && !Hero->IsCinematic())
	{
		const FVector V = Hero->GetVelocity() * FVector(1.f, 1.f, 0.f);
		if (V.SizeSquared() > 120.f * 120.f)
		{
			WalkSeenFor += Dt;
			if (WalkSeenFor > 0.4f) { LastWalkYaw = V.Rotation().Yaw; bHaveWalkYaw = true; }
		}
		else WalkSeenFor = 0.f;
	}
	if (WalkLeft <= 0.f) return;
	if (!Hero || !InCutscene()) { WalkLeft = 0.f; return; }
	WalkLeft -= Dt;
	const FVector Left = (WalkMark - Hero->GetActorLocation()) * FVector(1.f, 1.f, 0.f);
	if (Left.Size() < LGCore::Stage::WalkInArriveMetres * 100.f || FVector::DotProduct(Left, WalkDir) <= 0.f || WalkLeft <= 0.f)
	{
		WalkLeft = 0.f;
		if (UCharacterMovementComponent* Mv = Hero->GetCharacterMovement()) Mv->StopMovementImmediately();
		if (AActor* F = SceneFocal.Get()) FaceArin(F, false);
		return;
	}
	Hero->AddMovementInput(WalkDir, LGCore::Stage::WalkInInput, true);
}

float ALGChapterDirector::GoalHideMetres() const
{
	// (the dawn's first lantern stands 3 m to his left: it had no marker as the part began)
	if (Until.IsValid() && Until->HasField(TEXT("lanterns"))) return LGCore::Beat::LanternHideMetres;
	double X, Z, R = 3.0;
	const bool bUse = Until.IsValid() && Num2(Until, TEXT("interact"), X, Z, &R);
	return LGCore::Stage::MarkerHideMetres(bUse, R);
}

void ALGChapterDirector::TourClearWave()
{
	for (const TObjectPtr<ALGEnemy>& E : Wave) if (IsValid(E)) E->Destroy();
	Wave.Reset();
	PendingSpawns.Reset();
}

void ALGChapterDirector::TourExitBeat()
{
	const TArray<TSharedPtr<FJsonValue>>* Exit = nullptr;
	// (as Next leaves the drake's beat: his fight goes, giving back Arin and the map)
	if (ALGDrakeFight* Df = DrakeFight.Get()) { Df->Destroy(); DrakeFight.Reset(); }
	if (Beats.IsValidIndex(Index) && Beats[Index]->TryGetArrayField(TEXT("exit"), Exit)) RunActions(Exit);
}

void ALGChapterDirector::TourPass(int32 To, TArray<uint8>& Did)
{
	if (ALGDrakeFight* Df = DrakeFight.Get()) { Df->Destroy(); DrakeFight.Reset(); }
	// (a scene that ended in black, with the one that brings the light back leapt over)
	bCutFaded = false;
	Darkness = DarkTo = 0.f;
	Did.SetNumZeroed(FMath::Max(Did.Num(), Beats.Num()));
	for (int32 I = 0; I < To && Beats.IsValidIndex(I); ++I)
		for (int32 Side = 0; Side < 2; ++Side)
		{
			if (Did[I] & (1 << Side)) continue;
			Did[I] |= 1 << Side;
			const TArray<TSharedPtr<FJsonValue>>* Actions = nullptr;
			if (!Beats[I]->TryGetArrayField(Side == 0 ? TEXT("enter") : TEXT("exit"), Actions)) continue;
			bPlacedInActions = false;
			for (const TSharedPtr<FJsonValue>& V : *Actions)
			{
				const TSharedPtr<FJsonObject> A = V->AsObject();
				if (!A.IsValid()) continue;
				const TSharedPtr<FJsonObject> Left = MakeShared<FJsonObject>();
				for (const char* Key : LGCore::Looks::Lasting)
					if (const TSharedPtr<FJsonValue> Field = A->TryGetField(UTF8_TO_TCHAR(Key)); Field.IsValid()) Left->SetField(UTF8_TO_TCHAR(Key), Field);
				if (FString Key; A->TryGetStringField(TEXT("unlock"), Key) && Key == TEXT("tethers")) Left->SetStringField(TEXT("unlock"), Key);
				// the people of a scene that is not played: who stays after it waits, who does not is gone from where he waited
				if (const TArray<TSharedPtr<FJsonValue>>* People = nullptr; A->HasField(TEXT("sequence")) && A->TryGetArrayField(TEXT("people"), People))
				{
					TArray<TSharedPtr<FJsonValue>> Stay;
					for (const TSharedPtr<FJsonValue>& PV : *People)
					{
						const TSharedPtr<FJsonObject> P = PV->AsObject();
						bool bStay = false;
						if (!P.IsValid()) continue;
						if (P->TryGetBoolField(TEXT("stay"), bStay) && bStay)
						{
							// (in the clip he rests in once the talk is over: EndSequence)
							TSharedPtr<FJsonObject> Resting = MakeShared<FJsonObject>();
							FJsonObject::Duplicate(P, Resting);
							if (FString Rest; P->TryGetStringField(TEXT("stayAnim"), Rest)) Resting->SetStringField(TEXT("anim"), Rest);
							Stay.Add(MakeShared<FJsonValueObject>(Resting));
							continue;
						}
						const FString Name = P->GetStringField(TEXT("name"));
						if (const TWeakObjectPtr<AActor>* Was = WaitPeople.Find(Name))
						{
							if (AActor* Body = Was->Get()) Body->Destroy();
							WaitPeople.Remove(Name);
						}
					}
					if (Stay.Num())
					{
						// (some stand by where Arin stood as the scene began: its own "place", or its trigger)
						double X = 0.0, Z = 0.0;
						if (ALGGameMode* M = GetWorld()->GetAuthGameMode<ALGGameMode>(); M && Arin() && !bPlacedInActions && LGStoryTour::TriggerAt(Beats, I + Side, X, Z)) M->PlaceArinJs(X, Z, Arin()->GetActorRotation().Yaw, true);
						Left->SetArrayField(TEXT("wait"), Stay);
					}
				}
				if (Left->Values.Num()) RunAction(Left);
			}
		}
}

bool ALGChapterDirector::IsStaging() const { return CVarSceneStage.GetValueOnGameThread() != 0; }
