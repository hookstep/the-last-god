// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
//
// THE LATER CHAPTERS' OWN FIGHTS AND SET PIECES ARE NOT IN THIS REPOSITORY. This file stands in for them.
//
// The shared code (camera, buttons, chapter runner) asks each of them one question a frame: "are you there?". Here the answer
// is always no: Find, Get, Of, Make and Spawn return null, and the other functions are only there because the shared code names
// them. Chapter One uses none of them. You never have to change this file, and you can ignore every line that names it.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Dom/JsonObject.h"
#include "GameFramework/Actor.h"
#include "LGCore/LGLaterRules.h"
#include "LGLaterOpen.generated.h"

class AHUD;
class ALGCharacter;
class ALGChapterDirector;
class ALGEnemy;
class ALGGameMode;
class ASkeletalMeshActor;
class UCanvas;
class USkeletalMeshComponent;
struct FCompactPose;
struct FLGHit;
struct FMinimalViewInfo;

UCLASS(NotPlaceable, Transient)
class LASTGOD_API ALGDrumback : public AActor
{
	GENERATED_BODY()

public:
	static ALGDrumback* Find(const UWorld*) { return nullptr; }
	static ALGDrumback* Spawn(UWorld*, const TSharedPtr<FJsonObject>&, ALGChapterDirector*) { return nullptr; }
	static void AssetPaths(TArray<FString>&) {}
	static bool OwnAsset(const FString&) { return false; }
	bool Press(FName, bool) { return false; }
	bool PromptView(FString&, FString&, FString&, float&, float&, FVector&, bool) const { return false; }
	void DrawHUD(AHUD*, UCanvas*) const {}
	bool FrameFight(FMinimalViewInfo&) const { return false; }
	FString ObjectiveLine() const { return FString(); }
	const LGCore::Drumback::FScene& GetScene() const { return Scene; }
	bool IsDone() const { return true; }
	bool IsLeaving() const { return false; }
	bool HoldsArin() const { return false; }
	bool AsksPull() const { return false; }
	bool OwnsLens() const { return false; }
	bool EndsHim() const { return false; }
	bool GoreRecovery() const { return false; }
	bool YardHolding() const { return false; }
	bool YardHasTimber() const { return false; }
	bool YardTimberNear(FVector&) const { return false; }
	bool KeepsLane(const ALGEnemy*) const { return false; }
	void ToLane(const FVector&, float& Along, float& Side) const { Along = Side = 0.f; }
	FVector FromLane(float, float) const { return GetActorLocation(); }
	void Leave(const FVector&, const FVector&, float) {}
	void ForceDone() {}

private:
	LGCore::Drumback::FScene Scene;
};

UCLASS(NotPlaceable, Transient)
class LASTGOD_API ALGDrakeFight : public AActor
{
	GENERATED_BODY()

public:
	struct FExchange { bool Active() const { return false; } };
	struct FRules { FExchange Exchange; };
	static ALGDrakeFight* Get(const UWorld*) { return nullptr; }
	static ALGDrakeFight* Spawn(UWorld*, const TSharedPtr<FJsonObject>&) { return nullptr; }
	static bool RideShowsButton(const UWorld*, FName) { return true; }
	FString ObjectiveLine() const { return FString(); }
	bool IsDone() const { return true; }
	bool IsInChapter() const { return false; }
	bool IsBotPlaying() const { return false; }
	void PlayByBot() {}
	void ForceDone() {}
	bool BrawlSwinging() const { return false; }
	const FRules& Rules() const { return None; }

private:
	FRules None;
};

UCLASS(NotPlaceable, Transient)
class LASTGOD_API ALGWreckmaw : public AActor
{
	GENERATED_BODY()

public:
	static ALGWreckmaw* Find(const UWorld*) { return nullptr; }
	bool IsDone() const { return true; }
};

UCLASS(NotPlaceable, Transient)
class LASTGOD_API ALGQessal : public AActor
{
	GENERATED_BODY()

public:
	static ALGQessal* Find(const UWorld*) { return nullptr; }
	bool IsDone() const { return true; }
};

UCLASS(NotPlaceable, Transient)
class LASTGOD_API ALGQessalWoman : public AActor
{
	GENERATED_BODY()
};

UCLASS(NotPlaceable, Transient)
class LASTGOD_API ALGSaltSitter : public AActor
{
	GENERATED_BODY()
};

UCLASS(NotPlaceable, Transient)
class LASTGOD_API ALGBlackWater : public AActor
{
	GENERATED_BODY()

public:
	static bool Wets(const UWorld*, const FVector&) { return false; }
};

UCLASS(NotPlaceable, Transient)
class LASTGOD_API ALGSaltway : public AActor
{
	GENERATED_BODY()

public:
	bool IsSeaLive() const { return false; }
	void Decks(std::vector<LGCore::Ice::FDeck>&) const {}
};

UCLASS(Transient)
class LASTGOD_API ULGCarry : public UActorComponent
{
	GENERATED_BODY()

public:
	static ULGCarry* Of(const ALGCharacter*) { return nullptr; }
	LGCore::Coast::ELoad Load() const { return LGCore::Coast::ELoad::None; }
	bool IsCarrying() const { return false; }
	bool KeepsHands() const { return false; }
	bool HoldsBack() const { return false; }
	int32 Quarters() const { return 0; }
	bool Press(FName, bool) { return false; }
	bool TakesHit(ALGEnemy*, float&, bool) { return false; }
	float SpeedCmS() const { return -1.f; }
	float CameraMix() const { return 0.f; }
	FVector CameraPlaceCm() const { return FVector::ZeroVector; }
};

class LASTGOD_API FLGSeaChapter
{
public:
	static TSharedPtr<FLGSeaChapter> Make(ALGChapterDirector*, int32) { return nullptr; }
	static FLGSeaChapter* Of(const UWorld*) { return nullptr; }
	static int32 PlaceAll(UWorld*, const TSharedPtr<FJsonObject>&) { return 0; }
	static void AssetPaths(const FString&, TArray<FString>&) {}
	static FVector Ground(UWorld*, double JsX, double JsZ) { return FVector(-JsZ * 100.0, JsX * 100.0, 0.0); }
	void OnBeat(int32, bool) {}
	void OnRespawn() {}
	void OnTimeOut() {}
	void RunAction(const TSharedPtr<FJsonObject>&) {}
	void NotePerson(const TSharedPtr<FJsonObject>&, ASkeletalMeshActor*) {}
	bool Goes(const TSharedPtr<FJsonObject>&, TMap<FString, TWeakObjectPtr<AActor>>&) { return false; }
	void MakeRoom(const ALGCharacter*, const FVector&) {}
	void NoteFoe(const TSharedPtr<FJsonObject>&, ALGEnemy*) {}
	void Tick(float) {}
	void TickCalls(float) {}
	void GoalWords(FString&) const {}
	bool Done(float, bool&) { return false; }
	bool Goal(FVector&, FString&, bool&) const { return false; }
	bool MarkGoal(FVector&, const FString&) const { return true; }
	bool WaitsForKill() const { return false; }
	bool NetRests() const { return false; }
	bool HasCoast() const { return false; }
};

class LASTGOD_API FLGCoast
{
public:
	static FLGCoast* Of(const UWorld*) { return nullptr; }
	static bool Takes(ALGEnemy*, const FLGHit&, float&) { return false; }
	LGCore::Coast::EWord Word() const { return LGCore::Coast::EWord::Own; }
	FString WordText() const { return FString(); }
};

namespace LGDrakeYard
{
	inline bool Holds() { return false; }
	inline void Start(ALGGameMode*) {}
	inline bool Active(const UWorld*) { return false; }
	inline FText Prompt(const UWorld*) { return FText::GetEmpty(); }
	inline bool Interact(const UWorld*) { return false; }
	inline void DrawHUD(AHUD*, UCanvas*) {}
	inline bool Lens(const UWorld*, const FVector&, float&, float&, float&) { return false; }
	inline float ArmExtraCm(const UWorld*, const FVector&) { return 0.f; }
	inline bool View(const UWorld*, ALGCharacter*, float, FMinimalViewInfo&) { return false; }
}

namespace LGCoastFoe
{
	inline bool Yields(ALGEnemy*, const FLGHit&) { return false; }
	inline bool Drives(ALGEnemy*, float) { return false; }
	inline float Slow(const ALGEnemy*) { return 1.f; }
	inline float Sticks(const ALGEnemy*) { return 0.f; }
}

namespace LGWater
{
	inline bool FireShines(const ALGCharacter*) { return false; }
	inline void KeepFire(const ALGCharacter*) {}
	inline bool FireKept(const ALGCharacter*) { return false; }
}

// how a person stands or sits, set bone by bone. Stance 0: as the clip has him
struct FLGFolkIn { int32 Stance = 0; float Clock = 0.f; };

namespace LGFolk
{
	inline bool Dress(USkeletalMeshComponent*, const TSharedPtr<FJsonObject>&) { return false; }
	inline void OverTalk(USkeletalMeshComponent*, const TSharedPtr<FJsonObject>&) {}
	inline void Apply(FCompactPose&, const FLGFolkIn&) {}
}
