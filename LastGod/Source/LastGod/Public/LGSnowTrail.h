// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// step 8: footprints in the snow. Every planted foot of Arin and the foes near him stamps a soft oval into a render
// target that covers a 41 m window round Arin (RT_SnowTrail, 1024 texels: 4 cm each); M_Terrain reads it through the
// window in MPC_SnowTrail (TrailWindow = centre x, centre y, size) and presses the snow there (darker, its normal bent
// round the print). The window re-centres in 5 m steps and carries the prints already made (drawn across through
// RT_SnowTrailB). A planted foot also kicks a small puff of snow when its owner moves fast.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "LGSnowTrail.generated.h"

class UTextureRenderTarget2D;
class UMaterialParameterCollection;
class UTexture2D;
class UNiagaraSystem;
class ACharacter;

UCLASS()
class LASTGOD_API ULGSnowTrailSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(ULGSnowTrailSubsystem, STATGROUP_Tickables); }
	virtual bool IsTickable() const override { return bReady; }

	// window size in cm and the step it re-centres by
	static constexpr float Window = 4096.f;
	static constexpr float Step = 512.f;

private:
	struct FFoot
	{
		FVector Last = FVector(1e9);
		bool bDown = false;
	};
	void Recentre(const FVector2D& NewCentre);
	void Stamp(const FVector& At, float Yaw, float Size, float Depth);
	void TrackFeet(ACharacter* Who, float Dt);

	bool bReady = false;
	FVector2D Centre = FVector2D(1e9, 1e9);
	UPROPERTY(Transient) TObjectPtr<UTextureRenderTarget2D> Trail;
	UPROPERTY(Transient) TObjectPtr<UTextureRenderTarget2D> Spare;
	UPROPERTY(Transient) TObjectPtr<UMaterialParameterCollection> Params;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> Brush;
	UPROPERTY(Transient) TObjectPtr<UNiagaraSystem> Puff;
	TMap<TWeakObjectPtr<ACharacter>, TArray<FFoot>> Feet;
	struct FPending { FVector2D Pos; float Yaw, Size, Depth; };
	TArray<FPending> Pending;
};
