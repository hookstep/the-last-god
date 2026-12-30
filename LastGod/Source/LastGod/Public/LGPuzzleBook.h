// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Chapter One's puzzles after the Bellward
// Seal and its secrets, placed from a chapter's "items" (ALGPuzzleActor::PlaceAll):
//   fireice  [{"id", "x", "z", "y", "bridge": [x, z, yaw, y], "far": [x, z], "teach": [x, z]}]   P2 · Fire Makes Ice
//   knots    [{"id", "seal", "x", "z", "radius", "trunk": [x, z, yaw], "trunkTo": [x, z, yaw]}]    P3 · The Three Knots
//   relay    [{"id", "x", "z", "log": [x, z, yaw], "cradle": [x, z, up], "lamp": [x, z, up], "door": [x, z, width]}]
//                                                                                                 P4 · The Relay Stair
//   secrets  [{"id", "kind": "ring" | "stump", "x", "z"}]   S1's star stones and S2, the Drowned Bell
// A puzzle belongs to the beat whose "until" is {"puzzle": "<id>"}: it arms when that beat starts (a checkpoint sits on
// it), stands solved when the part starts past it, and waits otherwise. The rules are engine-free in
// LGCore/LGPuzzleCore.h (FireIce, ThreeKnots, RelayStair, TimedHints, Secrets, SecretRing, PuzzleTally); these actors are
// the pieces on screen, the hints (an environmental nudge, a companion line from the chapter's "scenes", the button
// cue; the hint button's steps through lg.PuzzleHint), the save record and the chapter bot's steps (BotStep).
#pragma once

#include "CoreMinimal.h"
#include "LGPuzzle.h"
#include "LGCore/LGPuzzleCore.h"
#include "LGPuzzleBook.generated.h"

class ALGCharacter;
class ALGChapterDirector;
class UStaticMeshComponent;
class UPointLightComponent;
class UMaterialInstanceDynamic;

UCLASS(Abstract)
class LASTGOD_API ALGChapterPuzzle : public ALGPuzzleActor
{
	GENERATED_BODY()

public:
	ALGChapterPuzzle();
	// the chapter's fireice / knots / relay / secrets pieces; how many were placed
	static int32 PlaceAll(UWorld* World, const TSharedPtr<FJsonObject>& Items);
	static ALGChapterPuzzle* FindById(const UWorld* World, FName Id);
	// the puzzle armed and unsolved now (the hint button, the bot), or null
	static ALGChapterPuzzle* FindActive(const UWorld* World);
	static bool IsSolvedIn(const UWorld* World, FName Id);
	// the chapter-complete card's counts for the part that just ended (" · Puzzles 3/4 · Secrets 1/3"), "" when none
	static FString CardSuffix(const UObject* WorldContext, int32 EndedPart);

	virtual bool IsSolved() const { return bSolvedNow; }
	virtual bool IsDone() const override { return bSolvedNow; }
	virtual FString BotVerb() const override { return TEXT("puzzle"); }
	virtual void Open() override { ForceSolve(true); }
	bool IsActive() const { return bArmed && !bSolvedNow; }
	// the chapter bot's next step: walk to At (stop StopCm short), face FaceAt, then press Action (IA_Surge / IA_Pull;
	// NAME_None just waits there)
	virtual bool BotStep(const ALGCharacter* A, FVector& At, float& StopCm, FVector& FaceAt, FName& Action) const { return false; }
	// the hint button's next step; false when none is ready
	bool TapHint();
	// solved: bLoud plays it (the bot's forced end), quiet (its beat already past) just leaves it solved
	void ForceSolve(bool bLoud);

protected:
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	// the puzzle's own parts
	virtual void Build(const TSharedPtr<FJsonObject>& O) {}
	virtual void ArmCore(LGCore::HintLadder::ESetting Setting) {}
	virtual LGCore::TimedHints& Hints() { static LGCore::TimedHints None; return None; }
	virtual float CoreSeconds() const { return 0.f; }
	virtual int32 CoreMisses() const { return 0; }
	virtual void SolveCore() {}
	// the pieces shown solved, without the show (a part started past the puzzle, or a Continue after the solve)
	virtual void ShowSolved() {}
	virtual void TickPuzzle(ALGCharacter* A, float Dt, bool bPlay) {}
	// an automatic level reached (1 the nudge, 2 the line, 3 the line and the button cue)
	virtual void OnLevel(int32 Level) {}
	virtual const TCHAR* ButtonStep(int32 Step) const { return TEXT(""); }
	virtual const TCHAR* Title() const { return TEXT("puzzle"); }
	// the scene the chapter's "scenes" carries for this puzzle's level 2 / 3 line ("p2_hint2")
	FString HintScene(int32 Level) const;

	void Solved();
	void SayScene(const FString& Scene);
	void SetHighlight(FName Action);
	ALGChapterDirector* Director() const;
	class ALGGameMode* Mode() const;
	static bool InFront(const ALGCharacter* A, const FVector& At, float RangeM, float ConeDeg);
	UStaticMeshComponent* Part(UStaticMesh* Mesh, UMaterialInterface* Mat, const FVector& WorldAt, const FRotator& Rot, const FVector& Scale, bool bCollide);
	UMaterialInstanceDynamic* Glow(UStaticMeshComponent* C, const FLinearColor& Color);
	FVector GroundAt(const FVector& At) const;

	FString Beat;
	FString HintPrefix;
	bool bArmed = false, bSolvedNow = false, bQuiet = false, bLogged = false;
	int32 LevelShown = 0;
	FName HighlightNow = NAME_None;
	float FlareLeft = 0.f;
};

// P2 · Fire Makes Ice (the Rimegorge, beat "pull")
UCLASS()
class LASTGOD_API ALGFireIce : public ALGChapterPuzzle
{
	GENERATED_BODY()

public:
	virtual bool TryBurn(const FVector& From, float Yaw) override;
	virtual bool BotStep(const ALGCharacter* A, FVector& At, float& StopCm, FVector& FaceAt, FName& Action) const override;
	bool IsWalkable() const { return Core.IsWalkable(); }

protected:
	virtual void Build(const TSharedPtr<FJsonObject>& O) override;
	virtual void ArmCore(LGCore::HintLadder::ESetting Setting) override { Core.Arm(Setting); }
	virtual LGCore::TimedHints& Hints() override { return Core.Hints; }
	virtual float CoreSeconds() const override { return Core.Seconds; }
	virtual int32 CoreMisses() const override { return Core.Misses; }
	virtual void SolveCore() override { Core.ForceSolve(); }
	virtual void ShowSolved() override;
	virtual void TickPuzzle(ALGCharacter* A, float Dt, bool bPlay) override;
	virtual void OnLevel(int32 Level) override;
	virtual const TCHAR* ButtonStep(int32 Step) const override;
	virtual const TCHAR* Title() const override { return TEXT("Fire Makes Ice"); }

private:
	void Handle(const LGCore::FireIce::Events& E);
	void ShowBridge();
	void ShowFall(float TallM);
	// what is seen of the fall and the bridge (Private/LGSkin.h); the shapes stay as their bodies
	static constexpr float BridgeSkinUp = 6.f;   // the ice's highest point over the walk, cm: its hollows lie under it
	float SkinGrown = -1.f, SkinThin = -1.f;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> FallSkin;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> BridgeSkin;
	LGCore::FireIce Core;
	FVector FallAt = FVector::ZeroVector, FarAt = FVector::ZeroVector, TeachAt = FVector::ZeroVector;
	FTransform BridgeXf;
	bool bTaught = false, bBelow = false;
	float LeanGrow = 0.f, DripClock = 0.f, PourLeft = 0.f;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Fall;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> FallFoot;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Lean;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Bridge;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Icicle;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Patch;
};

// P3 · The Three Knots (the Cinderwood, beat "seal3")
UCLASS()
class LASTGOD_API ALGThreeKnots : public ALGChapterPuzzle
{
	GENERATED_BODY()

public:
	virtual bool TryBurn(const FVector& From, float Yaw) override;
	virtual bool TryUse(ALGCharacter* Arin) override;
	virtual bool UseTarget(const ALGCharacter* Arin, FVector& OutAt, float& OutRangeCm) const override;
	// FIRE's soft aim: the bared heart once the trunk is aside, else the nearest living knot
	virtual bool BurnPoint(const FVector& From, FVector& OutAt) const override;
	virtual bool BotStep(const ALGCharacter* A, FVector& At, float& StopCm, FVector& FaceAt, FName& Action) const override;
	// (QA / the touch bot) the trunk's state and where to stand
	bool TrunkMoved() const { return Core.bTrunkMoved && TrunkT < 0.f; }
	bool KnotsSolved() const { return Core.bSolved; }
	FVector HeartAt() const { return TrunkFrom.GetLocation() + FVector(0, 0, 25.f); }
	FTransform TrunkStart() const { return TrunkFrom; }
	// the trunk's nearest point to P along its 6 m length, so that PULL shows wherever he stands beside it
	FVector TrunkPointNear(const FVector& P) const;

protected:
	virtual void Build(const TSharedPtr<FJsonObject>& O) override;
	virtual void ArmCore(LGCore::HintLadder::ESetting Setting) override;
	virtual LGCore::TimedHints& Hints() override { return Core.Hints; }
	virtual float CoreSeconds() const override { return Core.Seconds; }
	virtual int32 CoreMisses() const override { return Core.WallTries; }
	virtual void SolveCore() override { Core.ForceSolve(); }
	virtual void ShowSolved() override;
	virtual void TickPuzzle(ALGCharacter* A, float Dt, bool bPlay) override;
	virtual void OnLevel(int32 Level) override;
	virtual const TCHAR* ButtonStep(int32 Step) const override;
	virtual const TCHAR* Title() const override { return TEXT("The Three Knots"); }

private:
	void Handle(const LGCore::ThreeKnots::Events& E);
	LGCore::ThreeKnots Core;
	TWeakObjectPtr<ALGThornSeal> Wall;
	FName WallId;
	FVector KnotAt[LGCore::ThreeKnots::Count];
	FTransform TrunkFrom, TrunkTo;
	float TrunkT = -1.f, SapT = -1.f, HeaveT = -1.f;
	int32 SapTo = 0;
	TWeakObjectPtr<ALGCharacter> Puller;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Knots;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Sap;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Trunk;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Heart;
};

// P4 · The Relay Stair (Seyra's temple, beat "relay")
UCLASS()
class LASTGOD_API ALGRelayStair : public ALGChapterPuzzle
{
	GENERATED_BODY()

public:
	virtual bool TryBurn(const FVector& From, float Yaw) override;
	virtual bool TryUse(ALGCharacter* Arin) override;
	virtual bool UseTarget(const ALGCharacter* Arin, FVector& OutAt, float& OutRangeCm) const override;
	virtual bool BotStep(const ALGCharacter* A, FVector& At, float& StopCm, FVector& FaceAt, FName& Action) const override;

protected:
	virtual void Build(const TSharedPtr<FJsonObject>& O) override;
	virtual void ArmCore(LGCore::HintLadder::ESetting Setting) override { Core.Arm(Setting); }
	virtual LGCore::TimedHints& Hints() override { return Core.Hints; }
	virtual float CoreSeconds() const override { return Core.Seconds; }
	virtual int32 CoreMisses() const override { return Core.Misses; }
	virtual void SolveCore() override { Core.ForceSolve(); }
	virtual void ShowSolved() override;
	virtual void TickPuzzle(ALGCharacter* A, float Dt, bool bPlay) override;
	virtual void OnLevel(int32 Level) override;
	virtual const TCHAR* ButtonStep(int32 Step) const override;
	virtual const TCHAR* Title() const override { return TEXT("The Relay Stair"); }

private:
	void Handle(const LGCore::RelayStair::Events& E);
	void Light(UStaticMeshComponent* C, bool bOn);
	void Run(const TArray<TObjectPtr<UStaticMeshComponent>>& Runner, int32 Lit);
	void Kindle(UStaticMeshComponent* Cone, float Radius, float Tall);
	LGCore::RelayStair Core;
	FVector BrazierAt, CradleAt, LampAt, DoorAt;
	FTransform LogFrom, LogTo;
	float LogT = -1.f, SparkClock = 0.f, DoorSink = 0.f, DoorWidth = 4.4f;
	int32 LitLow = -1, LitUp = -1;
	TWeakObjectPtr<ALGCharacter> Puller;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Brazier;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> BrazierFlame;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Lower;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Upper;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Log;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> LogFlame;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Lamp;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Door;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> LampLight;
};

// S1's star stones and S2: optional, no hint button, found once for good (ULGSaveGame::Secrets)
UCLASS()
class LASTGOD_API ALGSecret : public ALGPuzzleActor
{
	GENERATED_BODY()

public:
	ALGSecret();
	void Build(const FString& Kind);
	virtual bool TryBurn(const FVector& From, float Yaw) override;
	virtual bool TryUse(ALGCharacter* Arin) override;
	virtual bool UseTarget(const ALGCharacter* Arin, FVector& OutAt, float& OutRangeCm) const override;
	virtual bool IsDone() const override { return Ring.bFound || bFound; }
	FVector RingAt() const;

protected:
	virtual void Tick(float DeltaSeconds) override;

private:
	void Found(bool bLoud);
	void LetGo();
	bool bStump = false, bFound = false, bStumpMoved = false;
	LGCore::SecretRing Ring;
	TWeakObjectPtr<ALGCharacter> Holder;
	FVector HoldAt = FVector::ZeroVector;
	int32 RollsAt = 0;
	float ShimmerClock = 0.f, StumpT = -1.f, SparkClock = 0.f;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Stone;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Mark;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Stump;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Heart;
};
