// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGHitStopSubsystem.h"
#include "LastGod.h"
#include "LGCore/LGAudioPick.h"
#include "LGCore/LGRules.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"

double ULGHitStopSubsystem::RealNow() const
{
	// the world's undilated clock, not the wall clock. In play the two run together; in a bot's run on a fixed step (30
	// times as fast) the wall clock would hold every struck foe 30 times too long
	if (const UWorld* W = GetWorld()) return W->GetRealTimeSeconds();
	return FPlatformTime::Seconds();
}

void ULGHitStopSubsystem::Freeze(AActor* A, AActor* B, float Seconds)
{
	if (Seconds <= 0.f) return;
	// on the phone's 30 fps a single hit's stop is never shorter than 2 whole frames (0.05 s showed as one frame
	// or two at random); the Cyclone's per-tick stops (under 0.04 s) keep their single frame. -devPhoneHitStop tries it on Mac
	static const bool bPhone = PLATFORM_ANDROID || PLATFORM_IOS || FParse::Param(LGLaunch::Line(), TEXT("devPhoneHitStop"));
	if (bPhone && Seconds >= 0.04f) Seconds = LGCore::HitStopFloor(Seconds, LGCore::PhoneFrameLimit);
	const double Until = RealNow() + Seconds;
	for (AActor* Actor : { A, B })
	{
		if (!Actor) continue;
		double& Slot = FrozenUntil.FindOrAdd(Actor, 0.0);
		Slot = FMath::Max(Slot, Until);
		Actor->CustomTimeDilation = 0.f;
	}
}

void ULGHitStopSubsystem::SlowMotion(float Floor, float Seconds)
{
	if (Seconds <= 0.f) return;
	SlowStart = RealNow();
	SlowEnd = SlowStart + Seconds;
	SlowFloor = FMath::Clamp(Floor, 0.05f, 1.f);
	bSlowing = true;
	UGameplayStatics::SetGlobalTimeDilation(GetWorld(), SlowFloor);
}

void ULGHitStopSubsystem::Release(AActor* A, AActor* B)
{
	for (AActor* Actor : { A, B })
	{
		if (!Actor || !FrozenUntil.Contains(Actor)) continue;
		FrozenUntil.Remove(Actor);
		Actor->CustomTimeDilation = 1.f;
	}
	if (bSlowing) { bSlowing = false; UGameplayStatics::SetGlobalTimeDilation(GetWorld(), 1.f); }
}

bool ULGHitStopSubsystem::IsFrozen(const AActor* Actor) const
{
	const double* Until = FrozenUntil.Find(Actor);
	return Until && *Until > RealNow();
}

float ULGHitStopSubsystem::GetLongestFreeze() const
{
	double Longest = 0.0;
	const double Now = RealNow();
	for (const TPair<TWeakObjectPtr<AActor>, double>& It : FrozenUntil) Longest = FMath::Max(Longest, It.Value - Now);
	return static_cast<float>(Longest);
}

void ULGHitStopSubsystem::Tick(float DeltaTime)
{
	const double Now = RealNow();
	for (auto It = FrozenUntil.CreateIterator(); It; ++It)
	{
		AActor* Actor = It.Key().Get();
		if (!Actor) { It.RemoveCurrent(); continue; }
		if (It.Value() <= Now)
		{
			Actor->CustomTimeDilation = 1.f;
			It.RemoveCurrent();
		}
	}
	if (bSlowing)
	{
		// floor + (1 - floor) * f^2, f = elapsed fraction of the window
		const double F = FMath::Clamp((Now - SlowStart) / FMath::Max(1e-3, SlowEnd - SlowStart), 0.0, 1.0);
		const float Scale = SlowFloor + (1.f - SlowFloor) * static_cast<float>(F * F);
		UGameplayStatics::SetGlobalTimeDilation(GetWorld(), Scale);
		if (F >= 1.0)
		{
			bSlowing = false;
			UGameplayStatics::SetGlobalTimeDilation(GetWorld(), 1.f);
		}
	}
}

TStatId ULGHitStopSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULGHitStopSubsystem, STATGROUP_Tickables);
}
