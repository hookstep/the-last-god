// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the Lantern-Warden's lobbed lantern-fire (LGFoes.cpp)
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LGFoes.generated.h"

class ALGEnemy;
class UStaticMeshComponent;

UCLASS()
class LASTGOD_API ALGFireOrb : public AActor
{
	GENERATED_BODY()
public:
	ALGFireOrb();
	void Launch(ALGEnemy* InFrom, const FVector& Velocity);
	// the Wickeye's straight bolt
	void LaunchBolt(ALGEnemy* InFrom, const FVector& Velocity, float InDamage);
	virtual void Tick(float Dt) override;
	// the ring on the ground where it comes down
	void MarkLanding(const FVector& At, float Seconds);
	// that ring, for whoever has to see it (the chapter bot): where, in how many seconds, since when it lies there; false: none
	bool Ring(FVector& At, float& InS, float& ForS) const { At = RingAt; InS = LandsIn - Age; ForS = Age; return bMarked; }
private:
	void TickMark();
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Ball;
	TWeakObjectPtr<ALGEnemy> From;
	FVector Vel = FVector::ZeroVector;
	float Age = 0.f;
	bool bBolt = false;
	float Damage = 14.f, LandsIn = 0.f;
	FVector RingAt = FVector::ZeroVector;
	bool bMarked = false, bMarkLit = false;
	void Unmark();
};
