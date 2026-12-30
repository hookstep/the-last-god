// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the bosses' own bodies (and Veyr's, and any foe kind given an entry), dressed from Content/Data/Bosses.json so
// the look loop can retune them without a rebuild: the body mesh and its material, the actor scale, original parts
// (Scripts/blender_boss_parts.py: Mardun's ice crown, shackle-link, frozen cloak and shards; the Thornwarden's iron
// cage and ember core, helm, pauldrons and briars; Veyr's horned helm and hollow breastplate) attached to bones, looping
// auras from FX.json, and a hit event of the kind's own. The owner drives three states every tick: Glow (a weak point
// lit: the link, the core, Veyr's hollow flame), Frost (Mardun frozen) and Burn (the briars burning).
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LGBossLook.generated.h"

class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UNiagaraComponent;
class USkeletalMeshComponent;
class UPointLightComponent;
class UProceduralMeshComponent;

UCLASS()
class LASTGOD_API ULGBossLook : public UActorComponent
{
	GENERATED_BODY()

public:
	ULGBossLook();

	// dresses Body by Bosses.json[Key]; false (and nothing changed) when there is no entry
	bool Dress(USkeletalMeshComponent* Body, const FString& Key);
	// the actor scale the entry asks for (1 if none); the spawner sets it before the actor finishes spawning
	static float ScaleFor(const FString& Key);
	// the files Dress(Key) reads from the disk (the body, its AnimBP's class, each part and its materials), for the chapter
	// that loads them ahead; nothing for a key without an entry, or for an entry that is not an object
	static void AssetPaths(const FString& Key, TArray<FString>& Out);

	void SetGlow(float Target) { GlowTarget = Target; }
	// where the weak point is (the PULL marker); null without one
	const UStaticMeshComponent* GetWeakPart() const { return WeakPart; }
	void SetFrost(float Target) { FrostTarget = Target; }
	void SetBurn(float Target) { BurnTarget = Target; }
	// a flare over the body (the hit flash held at least at F; it fades by itself)
	void SetFlash(float F) { HitFlash = FMath::Max(HitFlash, F); }
	float GetFlash() const { return HitFlash; }
	// a blow landed: the kind's hit event at the contact, a flash on the body
	void OnHit(const FVector& At, const FRotator& Blow, float Weight);
	// the auras go out (death)
	void Extinguish();
	// where the weak point is (the link, the core), for the camera and the bot; the body's chest if none
	FVector WeakPoint() const;
	// the body is a hero body that carries its own weapon in its mesh
	bool HasOwnWeapon() const { return bOwnWeapon; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Parts;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> GlowMats;
	TArray<float> GlowScales;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> BodyMats;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> BurnMats;
	UPROPERTY(Transient) TArray<TObjectPtr<UNiagaraComponent>> Auras;
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> Fires; // his own fire (LGFlames); FiresOut: seconds since it was put out
	float FiresOut = 0.f;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> GlowLight;
	// a rim from beyond her, kept on the far side of her from
	// the camera, lighting only the fighters' channel (her outline, not the wall behind her)
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> RimLight;
	FLinearColor RimColor = FLinearColor::White;
	float RimCandela = 0.f;
	// a key from the lens side, above and to the left of the
	// camera, on the fighters' channel only (his face and chest, not the ice), and a flare of the rim while frozen
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> KeyLight;
	FLinearColor KeyColor = FLinearColor::White;
	float KeyCandela = 0.f, KeyUp = 260.f, LightBoost = 0.f;
public:
	// 0..1: the key and rim flare (Mardun's freeze: the ice lights him from below)
	void SetLightBoost(float B) { LightBoost = B; }
private:
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> WeakPart;
	FName HitEvent;
	bool bOwnWeapon = false;
	float GlowBase = 6.f, GlowPeak = 40.f, GlowLightPeak = 30.f, HitFlash = 0.f;
	float Glow = 0.f, GlowTarget = 0.2f, Frost = 0.f, FrostTarget = 0.f, FrostBase = 0.f, Burn = 0.f, BurnTarget = 0.f;
	FLinearColor GlowColor = FLinearColor(0.2f, 0.5f, 1.f);
};
