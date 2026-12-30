// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// A body made of the engine's cubes and spheres, for a hero or a foe whose own model is not in this repository. The parts
// hang on the character's mesh component, so the game's own leaning, falling and lying down move them too.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LGSandboxBody.generated.h"

class UMaterialInstanceDynamic;
class USceneComponent;
class UStaticMeshComponent;

UCLASS()
class ULGSandboxBody : public UActorComponent
{
	GENERATED_BODY()

public:
	ULGSandboxBody();

	// Puts the body on a character. When he has a real model (your own mannequin), only the coloured light over his head is made.
	static ULGSandboxBody* Dress(class ACharacter* Who, const FLinearColor& Cloth, bool bBlade);

	virtual void TickComponent(float Dt, ELevelTick Type, FActorComponentTickFunction* Fn) override;

	// what the colours and the arm say: read from the hero or the foe every frame
	static FLinearColor StateColour(const class ALGEnemy* Foe);

private:
	UStaticMeshComponent* Part(const TCHAR* Shape, const FVector& AtCm, const FVector& SizeCm, const FLinearColor& Colour, UMaterialInstanceDynamic** Out = nullptr);

	UPROPERTY(Transient) TObjectPtr<USceneComponent> Feet;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> Shoulder;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Lamp;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Haft;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Head;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> LampPaint;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Paint;
	FLinearColor ClothColour = FLinearColor::Gray;
	FLinearColor Shown = FLinearColor::Transparent;
	float ArmPitch = 0.f;
	int32 HammerBlows = 0;
};
