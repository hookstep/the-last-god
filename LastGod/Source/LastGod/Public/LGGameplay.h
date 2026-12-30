// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// gameplay: what Arin carries through Chapter I and the things on the path that feed it.
//   ULGProgressSubsystem  frost-sap (the upgrade currency), heartwood / rage fragments (3 = one more bar segment), the
//                         Tether upgrades and move unlocks bought at a burned stone, the last lit cairn, HUD toasts
//   ALGOrb                a heartwood (health, warm amber), rage (ember red) or frost-sap (pale blue) orb: pops out,
//                         settles hovering, drifts to Arin and is absorbed
//   ALGBreakable          a clay urn: any blow breaks it into flying shards and spills orbs
//   ALGChest              a supply cache (orbs, frost-sap) or a marked chest (a fragment): E opens it with its own lid
//                         swing, light and sound
//   ALGUpgradeStone       the burned stone: E opens the upgrade menu (the HUD draws it)
//   ALGCheckpoint         a cairn with a fire bowl: lit when Arin passes, a defeat respawns him there
// They are placed at chapter start from Content/Data/Gameplay.json (JS metres, traced to the ground), so the move bot,
// the shot tour and play all see the same path. All original in look and naming.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "LGTypes.h"
#include "LGCore/LGRules.h"
#include "LGGameplay.generated.h"

class ALGCharacter;
class UStaticMeshComponent;
class UPointLightComponent;
class UMaterialInstanceDynamic;
class UNiagaraComponent;

UENUM(BlueprintType)
enum class ELGOrbKind : uint8 { Heartwood, Rage, FrostSap };

UENUM(BlueprintType)
enum class ELGFragment : uint8 { None, Health, Rage };

// One thing the burned stone sells. Level 0 = not bought; MaxLevel 1 for the move unlocks.
struct FLGUpgrade
{
	FName Id;
	FString Name, Line;
	TArray<int32> Costs;          // per level
	FName Requires;               // another upgrade that must be owned first (NAME_None: none)
	TArray<FString> Moves;        // move ids this unlocks
};

UCLASS()
class LASTGOD_API ULGProgressSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	// ---- carried (kept through a defeat) ----
	int32 Sap = 0;
	int32 Fragments[3] = { 0, 0, 0 };   // by ELGFragment
	int32 Segments[3] = { 0, 0, 0 };
	TMap<FName, int32> Levels;

	static const TArray<FLGUpgrade>& Upgrades();
	int32 LevelOf(FName Id) const { const int32* L = Levels.Find(Id); return L ? *L : 0; }
	// "" if it can be bought now, else why not
	FString WhyNot(int32 Index) const;
	int32 CostOf(int32 Index) const;
	bool Buy(int32 Index);

	float DamageScale() const { return 1.f + 0.15f * LevelOf(TEXT("edge")); }
	float ReachScale() const { return 1.f + 0.12f * LevelOf(TEXT("reach")); }
	float MaxHealth() const { return LGCore::MaxHealthWith(Segments[1]); }
	float FuryMax() const { return 100.f + 25.f * Segments[2]; }

	// the moves still locked (Ember Cyclone, Tether Pull + Skyhook, Starfall at the start of play; none for the bot)
	void LockStartingMoves();
	void UnlockAll();
	const TSet<FString>& GetLocked() const { return Locked; }
	bool IsLocked(const FString& MoveId) const { return Locked.Contains(MoveId); }

	void AddSap(int32 Amount);
	// returns true if this fragment completed a segment
	bool AddFragment(ELGFragment Kind);

	// ---- the last lit cairn ----
	bool bHasCheckpoint = false;
	FVector CheckpointAt = FVector::ZeroVector;
	float CheckpointYaw = 0.f;
	ELGStage CheckpointStage = ELGStage::Arrival;

	// ---- HUD toasts ----
	struct FToast { FString Text; FLinearColor Color; float Left = 0.f; float Total = 0.f; FString Voice; }; // (Voice, 1.0.50: a spoken line's take, for its Hindi words)
	TArray<FToast> Toasts;
	void Toast(const FString& Text, const FLinearColor& Color, float Seconds = 2.6f, const FString& Voice = FString());
	void TickToasts(float Dt);
	// the HUD flashes a bar when it changes: 0 health, 1 rage, 2 sap
	// ([3] FIRE's warm flash at the screen's edge, [4] the FURY roar's; the HUD draws them as EdgeFlash)
	float Flash[5] = { 0.f, 0.f, 0.f, 0.f, 0.f };

	// ---- what is on the path ----
	TArray<TWeakObjectPtr<class ALGBreakable>> Breakables;
	TArray<TWeakObjectPtr<AActor>> Interactables;
	// the nearest unused chest / stone in reach of Arin, and the prompt it shows
	AActor* NearestInteractable(const ALGCharacter* Arin, FString* Prompt = nullptr) const;

	// orbs bursting out of a point: Heartwood / Rage / FrostSap counts, sap per orb
	// (on Godslayer half the heartwood, LGCore::Difficulty::HeartwoodDrop; HeartwoodCarry is its odd orb owed)
	void SpawnOrbs(const FVector& At, int32 Heartwood, int32 Rage, int32 SapOrbs, int32 SapEach = 5);
	int32 HeartwoodCarry = 0;
	// Content/Data/Gameplay.json: urns, caches, marked chests, stones, cairns (once per chapter start; props: Chapter I's, only where Chapter I plays on its own map, ALGGameMode::StartPlay)
	void PlaceFromData();
	// a chapter's own items (same keys as Gameplay.json); From: its file, for the log (props: each on its floor, looked for from over its own height "y", LGCore/LGItems.h)
	void PlaceFromJson(const TSharedPtr<class FJsonObject>& Root, const TCHAR* From = TEXT("Gameplay.json"));
	bool bPlaced = false;
	// a continue puts the save's locks back
	void SetLocked(const TSet<FString>& InLocked) { Locked = InLocked; PushLocks(); }
	// the story hands over an upgrade (level 1) and its moves
	void Grant(FName Id)
	{
		if (LevelOf(Id) == 0) Levels.Add(Id, 1);
		for (const FLGUpgrade& U : Upgrades())
			if (U.Id == Id) for (const FString& M : U.Moves) Locked.Remove(M);
		PushLocks();
	}

	// QA (the move bot): what the systems did
	TMap<FString, int32> Counts;
	void Note(const TCHAR* Id) { Counts.FindOrAdd(Id)++; }

	static const FLinearColor Amber, Ember, FrostBlue;

private:
	TSet<FString> Locked;
	void PushLocks() const;
};

UCLASS()
class LASTGOD_API ALGOrb : public AActor
{
	GENERATED_BODY()

public:
	ALGOrb();
	void Init(ELGOrbKind InKind, int32 InValue, const FVector& Velocity);
	ELGOrbKind GetKind() const { return Kind; }

protected:
	virtual void Tick(float DeltaSeconds) override;

private:
	void Absorb(ALGCharacter* Arin);
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Core;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Halo;
	// loop 23: faded as it nears the lens (homing past the camera onto Arin, it bloomed into "a blown-out white blob")
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> CoreMat;
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> HaloMat;
	ELGOrbKind Kind = ELGOrbKind::FrostSap;
	int32 Value = 5;
	FVector Vel = FVector::ZeroVector;
	float Age = 0.f, GroundZ = 0.f, Phase = 0.f;
	bool bSettled = false, bHoming = false;
};

UCLASS()
class LASTGOD_API ALGBreakable : public AActor
{
	GENERATED_BODY()

public:
	ALGBreakable();
	// contents: "heartwood", "rage", "sap" or "mixed"
	void Setup(const FString& InContents) { Contents = InContents; }
	bool IsBroken() const { return bBroken; }
	// a blow from From (world cm): shards fly away from it (virtual, the tithe lantern breaks its own way)
	virtual void Break(const FVector& From);
	UStaticMeshComponent* GetBody() const { return Body; }
	// the chain segment / a shockwave reaching it (world cm)
	bool TestSegment(const FVector& A, const FVector& B, float WidthCm) const;
	virtual float GetRadiusCm() const { return 30.f; }

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Shards;
	TArray<FVector> ShardVel;
	FString Contents = TEXT("mixed");
	bool bBroken = false;
	float Since = 0.f;
};

UCLASS()
class LASTGOD_API ALGChest : public AActor
{
	GENERATED_BODY()

public:
	ALGChest();
	// bMarked: the heavy marked chest (a fragment of Fragment); else a supply cache (orbs + frost-sap)
	void Setup(bool bInMarked, ELGFragment InFragment);
	bool IsOpened() const { return bOpened; }
	bool IsMarked() const { return bMarked; }
	void Open(ALGCharacter* Arin);
	float GetReachCm() const { return bMarked ? 210.f : 180.f; }

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	// turns the meshes so the chest's front (where the lid swings out to) faces the actor's +X
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Frame;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Hinge;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Lid;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPointLightComponent> Glow;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Sigil;
	bool bMarked = false, bOpened = false, bSpilled = false, bRewarded = false;
	ELGFragment Fragment = ELGFragment::None;
	float OpenTime = -1.f;
	// the lid turns about the hinge's local X, Y or Z (0, 1, 2), HingeSign degrees per degree opened
	int32 HingeAxis = 0;
	float HingeSign = 1.f;
};

UCLASS()
class LASTGOD_API ALGUpgradeStone : public AActor
{
	GENERATED_BODY()

public:
	ALGUpgradeStone();
	float GetReachCm() const { return 260.f; }

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Stone;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPointLightComponent> Glow;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Runes;
	float Time = 0.f;
};

UCLASS()
class LASTGOD_API ALGCheckpoint : public AActor
{
	GENERATED_BODY()

public:
	ALGCheckpoint();
	// the fight stage a defeat after this cairn restarts (Attack, Trial, Boss), and whether it starts lit
	void Setup(ELGStage InStage, bool bInLit) { Stage = InStage; bStartLit = bInLit; }
	bool IsLit() const { return bLit; }
	void Light(bool bQuiet);

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Cairn;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPointLightComponent> Glow;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Coals;
	UPROPERTY(Transient) TObjectPtr<UNiagaraComponent> Flame;
	ELGStage Stage = ELGStage::Attack;
	bool bLit = false, bStartLit = false;
	float LitTime = 0.f;
};
