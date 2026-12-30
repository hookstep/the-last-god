// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the small plate at the top right of a first play's loading card and first scene that turns the subtitles to Hindi
// with one tap (LGCore::OffersHindi). It lies over the phone's controls and takes only the touches on the plate itself, so a
// tap on it never begins a hold to skip, and every other touch goes where it went
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LGCore/LGPhone.h"
#include "LGHindiPlate.generated.h"

class UBorder;
class UTextBlock;

UCLASS()
class LASTGOD_API ULGHindiPlate : public UUserWidget
{
	GENERATED_BODY()

public:
	bool IsDone() const { return OnFor > 0.f && OnFor >= Stays; } // (tapped, and its "on" has been read)
	bool IsTapped() const { return OnFor > 0.f; }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnTouchStarted(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnTouchEnded(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& Event) override;

private:
	LGCore::FPlateFingers Fingers;
	float OnFor = 0.f, Stays = 1.f, UpFor = 0.f;
	UPROPERTY(Transient) TObjectPtr<UBorder> Plate;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Words;
};
