// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGHealthComponent.h"
#include "LGCore/LGFlow.h"

ULGHealthComponent::ULGHealthComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

float ULGHealthComponent::ApplyDamage(float Amount)
{
	if (IsDead() || Amount <= 0.f) return 0.f;
	const float Before = Health;
	Health = LGCore::Flow::AfterHit(Health, Amount, Floor);
	const float Dealt = Before - Health;
	OnDamaged.Broadcast(Dealt, Health);
	if (Health <= 0.f) OnDied.Broadcast();
	return Dealt;
}

void ULGHealthComponent::Heal(float Amount)
{
	if (!IsDead()) Health = FMath::Min(MaxHealth, Health + Amount);
}

void ULGHealthComponent::ResetHealth(float NewMax)
{
	if (NewMax > 0.f) MaxHealth = NewMax;
	Health = MaxHealth;
}
