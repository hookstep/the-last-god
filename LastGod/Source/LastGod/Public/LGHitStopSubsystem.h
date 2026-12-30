// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Hit-stop and slow motion. A landed blow freezes the attacker and the struck foe for the
// move's hit-stop (CustomTimeDilation 0, counted in real time) while the camera keeps moving; a perfect dodge, a parry
// and the last blow of a fight ease global time from a floor back to 1.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "LGHitStopSubsystem.generated.h"

UCLASS()
class LASTGOD_API ULGHitStopSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	// Freeze these actors for Seconds of real time (the longest request wins).
	UFUNCTION(BlueprintCallable, Category = "Feel") void Freeze(AActor* A, AActor* B, float Seconds);
	// Global time eases from Floor back to 1 over Seconds of real time.
	UFUNCTION(BlueprintCallable, Category = "Feel") void SlowMotion(float Floor, float Seconds);
	UFUNCTION(BlueprintPure, Category = "Feel") bool IsFrozen(const AActor* Actor) const;
	// Let these two go now and end any slow motion (a scene that must never wait on a stop left over from the fight).
	void Release(AActor* A, AActor* B);
	// Seconds of hit-stop left on anyone (the HUD and camera read it).
	UFUNCTION(BlueprintPure, Category = "Feel") float GetLongestFreeze() const;

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableInEditor() const override { return false; }

private:
	double RealNow() const;

	TMap<TWeakObjectPtr<AActor>, double> FrozenUntil;
	double SlowStart = 0.0, SlowEnd = 0.0;
	float SlowFloor = 1.f;
	bool bSlowing = false;
};
