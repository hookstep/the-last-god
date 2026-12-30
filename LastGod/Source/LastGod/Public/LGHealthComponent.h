// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Health for Arin and the foes. Reactions (stagger, launch, guard) live with the owner; this only counts.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LGHealthComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FLGOnDamaged, float, Amount, float, Remaining);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLGOnDied);

UCLASS(ClassGroup = (LastGod), meta = (BlueprintSpawnableComponent))
class LASTGOD_API ULGHealthComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	ULGHealthComponent();

	UFUNCTION(BlueprintCallable, Category = "Health") float ApplyDamage(float Amount);
	UFUNCTION(BlueprintCallable, Category = "Health") void Heal(float Amount);
	UFUNCTION(BlueprintCallable, Category = "Health") void ResetHealth(float NewMax = -1.f);
	UFUNCTION(BlueprintPure, Category = "Health") bool IsDead() const { return Health <= 0.f; }
	UFUNCTION(BlueprintPure, Category = "Health") float GetHealth() const { return Health; }
	UFUNCTION(BlueprintPure, Category = "Health") float GetMaxHealth() const { return MaxHealth; }
	UFUNCTION(BlueprintPure, Category = "Health") float GetFraction() const { return MaxHealth > 0.f ? Health / MaxHealth : 0.f; }
	// (LGCore::Flow::AfterHit): a blow takes this body no lower than InFloor (0: none, the default for every body)
	void SetFloor(float InFloor) { Floor = FMath::Max(0.f, InFloor); }
	float GetFloor() const { return Floor; }
	// the mandir's second life (LGCore::Mandir::UseSecondLife): back up at this share of his health, nothing broadcast
	void StandBackUp(float Fraction) { Health = FMath::Clamp(Fraction, 0.01f, 1.f) * MaxHealth; }

	UPROPERTY(BlueprintAssignable) FLGOnDamaged OnDamaged;
	UPROPERTY(BlueprintAssignable) FLGOnDied OnDied;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Health") float MaxHealth = 100.f;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Health") float Health = 100.f;
	float Floor = 0.f;
};
