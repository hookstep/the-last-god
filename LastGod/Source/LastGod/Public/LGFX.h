// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// layered VFX from Content/Data/FX.json, on top of the hand-built Niagara systems: per event ("hit", "heavy",
// "shockwave", "crack", "burn", "death", ...) a list of systems with scale, offset and user parameters, so the look loop
// can swap and stack effects (the Niagara Examples Pack's sparks, dirt bursts and smoke) without a rebuild; and
// "replace": a level system swapped for another at start (the fire pits).
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "LGFX.generated.h"

class UNiagaraSystem;

USTRUCT()
struct FLGFXLayer
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<UNiagaraSystem> System;
	float Scale = 1.f, WeightScale = 0.f, MinWeight = 0.f, Up = 0.f, Along = 0.f;
	bool bGround = false, bFaceBlow = true;
	TMap<FName, FLinearColor> Colors;
	TMap<FName, float> Floats;
};

USTRUCT()
struct FLGFXEvent
{
	GENERATED_BODY()
	UPROPERTY() TArray<FLGFXLayer> Layers;
};

UCLASS()
class LASTGOD_API ULGFXSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	// (re)reads Content/Data/FX.json; swaps the "replace" systems on every Niagara component in the world
	void Load();
	// every layer of Event at At, facing Rot (the blow's direction); Weight 0..1 scales and gates layers
	// (Faster: its own clock, so many times as fast: LGCore::Drumback::BloodClock)
	void Spawn(FName Event, const FVector& At, const FRotator& Rot, float Weight = 0.f, float Scale = 1.f, float Faster = 1.f);
	// every layer of Event attached to Parent (looping auras); the caller deactivates them when done
	TArray<class UNiagaraComponent*> SpawnAttached(FName Event, class USceneComponent* Parent, FName Socket = NAME_None, float Scale = 1.f);
	bool Has(FName Event) const { return Events.Contains(Event); }
	// the systems Event can throw here (the snow's kick as this ground has it), each once, added to Out
	void SystemsOf(FName Event, TArray<UNiagaraSystem*>& Out);
	// a landed blow's spurt on Body, by its kind (LGCore/LGBlood: "Arin", "Raider", "Drowned",
	// "Veyr" ...): a short spurt at At along BlowDir and, for the fluids, a small fading mark under the body. Weight is
	// the blow's share of the body's max health, BodyScale the body's size (a giant's spurt is his size, at most 2.5x). Within the budget (LGCore::Blood: live spurts, marks, one per body per
	// gap); false when nothing was spawned. A blocked or parried blow never calls this (sparks only)
	bool SpawnHit(const FString& Kind, const AActor* Body, const FVector& At, const FVector& BlowDir, float Weight, float BodyScale = 1.f);
	// behind the loading gate: every spurt system once at Under and a short-lived mark at Ground, so their pipelines
	// are compiled before the first blow
	void WarmHitEffects(const FVector& Under, const FVector& Ground);
	bool IsLoaded() const { return bLoaded; }
	// (the Drumback's sand yard): a place with no snow swaps the snow's kick (NS_SnowKick: a blow's, a running
	// step's) for its own ground's dust while it is up; nullptr puts the snow back. Ground(): the system to spawn for one
	// that kicks the ground; GroundOf: the same from any world object (the system itself when there is no subsystem)
	void SetGroundDust(UNiagaraSystem* Dust) { GroundDust = Dust; }
	UNiagaraSystem* Ground(UNiagaraSystem* System) const;
	static UNiagaraSystem* GroundOf(const UObject* Ctx, UNiagaraSystem* System);

private:
	bool bLoaded = false;
	// the live cold mists (at most LGCore::FXCap::MaxLiveMist) and when each Mardun event last made a cloud
	TArray<TWeakObjectPtr<class UNiagaraComponent>> LiveMist;
	TMap<FName, double> LastCloud;
	// when each live spurt was spawned (alive for LGCore::Blood::SpurtLife), the live marks, each body's last
	// spurt and mark, and the mark material's one dynamic instance per tint
	TArray<double> BloodTimes;
	TArray<TWeakObjectPtr<class UDecalComponent>> LiveMarks;
	TMap<TWeakObjectPtr<const AActor>, double> LastSpurt;
	TMap<TWeakObjectPtr<const AActor>, double> LastMark;
	UPROPERTY() TMap<int32, TObjectPtr<class UMaterialInstanceDynamic>> MarkTints;
	UPROPERTY() TObjectPtr<class UMaterialInterface> MarkMaterial;
	UPROPERTY() TMap<FName, FLGFXEvent> Events;
	UPROPERTY() TObjectPtr<UNiagaraSystem> GroundDust;
};
