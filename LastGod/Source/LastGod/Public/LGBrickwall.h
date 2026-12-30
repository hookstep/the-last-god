// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// a look-ahead brickwall for the main mix. The engine's dynamics limiter let hits through 4-10 dB over its
// threshold (offline QA), so the final ceiling is this one: per frame (channels linked) the gain each sample needs to stay
// under the ceiling, a running minimum over the look-ahead, a box average of that over the same length (never above
// what any sample in reach needs, so no overshoot) and a slower release. The audio is delayed by the look-ahead.
#pragma once

#include "CoreMinimal.h"
#include "Sound/SoundEffectSubmix.h"
#include "LGBrickwall.generated.h"

USTRUCT(BlueprintType)
struct LASTGOD_API FLGBrickwallSettings
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = Limiter, meta = (ClampMin = "-24.0", ClampMax = "0.0")) float CeilingDb = -1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = Limiter, meta = (ClampMin = "0.5", ClampMax = "20.0")) float LookAheadMs = 3.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = Limiter, meta = (ClampMin = "5.0", ClampMax = "2000.0")) float ReleaseMs = 120.f;
};

class LASTGOD_API FLGBrickwall : public FSoundEffectSubmix
{
public:
	virtual void Init(const FSoundEffectSubmixInitData& InData) override;
	virtual void OnPresetChanged() override;
	virtual void OnProcessAudio(const FSoundEffectSubmixInputData& InData, FSoundEffectSubmixOutputData& OutData) override;

private:
	void Configure(const FLGBrickwallSettings& S);
	float SampleRate = 48000.f;
	float Ceiling = 0.891f;
	float ReleaseCoef = 0.f;
	int32 L = 144;
	int32 NumCh = 0;
	// delay line of interleaved frames, L frames long
	TArray<float> Delay;
	int32 DelayPos = 0;
	// running minimum (monotonic deque of (frame index, gain)) and the box average of its output
	TArray<int64> MinIdx; TArray<float> MinVal; int32 MinHead = 0, MinTail = 0;
	TArray<float> Box; int32 BoxPos = 0; double BoxSum = 0.0;
	int64 Frame = 0;
	float Gain = 1.f;
};

UCLASS(ClassGroup = AudioSourceEffect, meta = (BlueprintSpawnableComponent))
class LASTGOD_API ULGBrickwallPreset : public USoundEffectSubmixPreset
{
	GENERATED_BODY()
public:
	EFFECT_PRESET_METHODS(LGBrickwall)

	UFUNCTION(BlueprintCallable, Category = "Audio|Effects")
	void SetSettings(const FLGBrickwallSettings& InSettings) { UpdateSettings(InSettings); }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = SubmixEffectPreset, meta = (ShowOnlyInnerProperties))
	FLGBrickwallSettings Settings;
};
