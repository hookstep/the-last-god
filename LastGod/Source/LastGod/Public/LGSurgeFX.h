// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// (FIRE showed no visible effect). Finding: ALGCharacter::SurgeFire dealt its damage and played the cast
// clip but spawned no effect of its own; the only fire on screen came from the Niagara layers of Data/FX.json ("fury",
// "crack") when a puzzle burned, and the LowEnd tier cuts those down (r.EmitterSpawnRateScale 0.35, fx.Niagara.QualityLevel 0).
// These two actors draw FIRE without Niagara and without lights (a movable point light per blow cost the mobile renderer a
// light-grid rebuild: LGComboComponent::SpawnFlash is off on a phone): a handful of additive soft spheres (M_Orb, the same
// halo the shrine's ember uses, no bloom needed), so the same flame shows on every tier:
//   ALGSurgeBlast   the flame itself: a stream of puffs thrown from Arin's hands along his facing, out to the cone's reach
//   ALGBurnFlame    a hit flash and a burn on whatever FIRE reached (a foe, a briar wall), then a short-lived flame
// The pure curves (where a puff is, how big, how bright, when) are LGCore/LGFireFx.h, checked by the unit tests.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LGSurgeFX.generated.h"

class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;
class USkeletalMeshComponent;

UCLASS()
class LASTGOD_API ALGSurgeBlast : public AActor
{
	GENERATED_BODY()

public:
	ALGSurgeBlast();
	// Origin at Arin's chest, Dir flat and unit, Range in cm (the cone's reach), Strength 0.5..1.5 (Fury: more)
	// 1.0.50 (lg.Fire): FirstFoeCm how far the first foe it reaches stands (0: nobody), Arin whose hands flash
	static ALGSurgeBlast* Spawn(UWorld* World, const FVector& Origin, const FVector& Dir, float RangeCm, float Strength = 1.f, float FirstFoeCm = 0.f, USkeletalMeshComponent* Arin = nullptr);
	// QA: puffs alive now (the touch bot's and the unit tests' read)
	int32 PuffCount() const;
	// (the touch gate): flame meshes shown and drawn by the renderer in the last quarter second
	int32 RenderedPuffs() const;

protected:
	virtual void Tick(float Dt) override;

private:
	struct FPuff { UStaticMeshComponent* Mesh = nullptr; UMaterialInstanceDynamic* Mid = nullptr; int32 Index = 0; };
	void Init(const FVector& InOrigin, const FVector& InDir, float InRange, float InStrength, float FirstFoeCm, USkeletalMeshComponent* Arin);
	FVector Origin = FVector::ZeroVector, Dir = FVector::ForwardVector;
	float Range = 1200.f, Strength = 1.f, Age = 0.f;
	TArray<FPuff> Puffs;
	// (lg.Fire): the wave along the ground, one mesh; no puffs then
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Wave;
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> Hands;
};

UCLASS()
class LASTGOD_API ALGBurnFlame : public AActor
{
	GENERATED_BODY()

public:
	ALGBurnFlame();
	// a hit flash and a burn at At; Scale 1 is a man's chest, Seconds the flame's life after the flash
	// 1.0.50 (lg.Fire): with Body the fire hangs on him, shoulders, hip and arm, and goes where he goes; a second one on the same
	// body only keeps the first alight. Without: something as tall as a man that burns (a briar), from the ground under At up, or
	// with bHere from At itself (the fire that climbs the gate's wall). Flare from 0: struck by FIRE, so many seconds later one
	// tall tongue stands up behind him
	static ALGBurnFlame* Spawn(UWorld* World, const FVector& At, float Scale = 1.f, float Seconds = 1.4f, USkeletalMeshComponent* Body = nullptr, float Flare = -1.f, bool bHere = false);
	// the fire on this body dies down now
	static void EndOn(const USkeletalMeshComponent* Body);

protected:
	virtual void Tick(float Dt) override;

private:
	struct FPuff { UStaticMeshComponent* Mesh = nullptr; UMaterialInstanceDynamic* Mid = nullptr; int32 Index = 0; };
	void Init(float InScale, float InSeconds);
	float Scale = 1.f, Life = 1.4f, Age = 0.f;
	TArray<FPuff> Puffs;
	void Hang();
	FName BoneOf(int32 Part) const;
	FVector PlaceOf(int32 Part, FName Bone) const;
	float SizeOn() const;
	float Flare = -1.f;
	bool bHere = false;
	TWeakObjectPtr<USkeletalMeshComponent> Body;
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> Fires;
	FVector LeanNow = FVector::ZeroVector, WasAt = FVector::ZeroVector;
};

// (FURY did not show what it does): a glow round Arin for as long as Ash Fury burns, drawn like the rest
// (additive spheres, no Niagara: the Niagara "furyAura" layer is off since round 7 and the LowEnd tier cuts those down)
namespace LGSurge
{
	// (lg.Fire): the start of Fury: tongues that run outward along the ground from At to RadiusCm. False: not with this fire
	bool FuryRing(AActor* Arin, const FVector& Feet, float RadiusCm);
}

UCLASS()
class LASTGOD_API ALGFuryAura : public AActor
{
	GENERATED_BODY()

public:
	ALGFuryAura();
	// attached to Arin; Seconds is how long Fury burns (a flicker in the last second says it is ending)
	static ALGFuryAura* Spawn(AActor* Arin, float Seconds);
	void End() { bEnding = true; }

protected:
	virtual void Tick(float Dt) override;

private:
	struct FPuff { UStaticMeshComponent* Mesh = nullptr; UMaterialInstanceDynamic* Mid = nullptr; int32 Index = 0; };
	TArray<FPuff> Puffs;
	float Age = 0.f, Left = 10.f, Fade = 1.f;
	bool bEnding = false;
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> Fires; // (lg.Fire): licks at hip and calf and light at his feet, no glows then (his brands burn too: ULGTetherComponent)
	FVector LeanNow = FVector::ZeroVector, WasAt = FVector::ZeroVector;
};
