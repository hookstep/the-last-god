// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the warp screen (LGCore/LGWarp.h): a full-screen UMG image with M_LGWarp (/Game/Materials/UI), above the menus.
// The state is process-wide, so a shot started as a chapter map is left goes on over the next map's first moment.
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LGWarpScreen.generated.h"

class UImage;
class UMaterialInstanceDynamic;

namespace LGWarp
{
	// a timed shot: Seconds of streaks, Backdrop 0..1 of black behind them
	LASTGOD_API void Play(double Seconds, float Backdrop);
	// a shot that starts on the next map's first frame (a chapter opening: the map load itself may take seconds)
	LASTGOD_API void PlayOnNextMap(double Seconds, float Backdrop);
	// a map's HUD began: a shot asked for by PlayOnNextMap starts now
	LASTGOD_API void OnMapStart();
	// the loading screen's hold (streaks over its own black)
	LASTGOD_API void SetHold(bool bOn);
	// the HUD's tick: makes the widget when a shot or a hold is on, feeds it, and drops it after
	LASTGOD_API void Tick(class APlayerController* PC);
	// QA: shots played since launch
	LASTGOD_API int32 Shots();
}

UCLASS()
class LASTGOD_API ULGWarpWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	void Apply(float Fade, float Speed, float Backdrop, float Time);
	bool HasMaterial() const { return Mid != nullptr; }
protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
private:
	UPROPERTY(Transient) TObjectPtr<UImage> Img;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Mid;
};
