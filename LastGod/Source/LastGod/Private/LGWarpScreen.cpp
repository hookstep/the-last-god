// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGWarpScreen.h"
#include "LastGod.h"
#include "LGCore/LGWarp.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"

namespace
{
	LGCore::Warp::Shot GShot;
	bool bGHold = false;
	double GHoldSince = 0.0;
	int32 GShots = 0;
	// (PlayOnNextMap: a shot waiting for the next map's HUD)
	bool bGNext = false;
	double GNextSeconds = 0.0;
	float GNextBackdrop = 0.f;
	TWeakObjectPtr<ULGWarpWidget> GWidget;
}

void LGWarp::Play(double Seconds, float Backdrop)
{
	const double T = FPlatformTime::Seconds();
	GShot.Start = T;
	GShot.Until = T + FMath::Max(0.1, Seconds);
	GShot.Backdrop = FMath::Clamp(Backdrop, 0.f, 1.f);
	++GShots;
	UE_LOG(LogLastGod, Log, TEXT("Warp: %.1f s, backdrop %.2f"), Seconds, Backdrop);
}

void LGWarp::PlayOnNextMap(double Seconds, float Backdrop)
{
	bGNext = true;
	GNextSeconds = Seconds;
	GNextBackdrop = Backdrop;
}

void LGWarp::OnMapStart()
{
	if (!bGNext) return;
	bGNext = false;
	Play(GNextSeconds, GNextBackdrop);
}

void LGWarp::SetHold(bool bOn)
{
	if (bOn && !bGHold) GHoldSince = FPlatformTime::Seconds();
	bGHold = bOn;
}

int32 LGWarp::Shots() { return GShots; }

void LGWarp::Tick(APlayerController* PC)
{
	const double T = FPlatformTime::Seconds();
	const LGCore::Warp::Look L = LGCore::Warp::At(GShot, bGHold, GHoldSince, T);
	ULGWarpWidget* W = GWidget.Get();
	if (!L.bOn)
	{
		if (W && W->GetVisibility() != ESlateVisibility::Collapsed) W->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	if (!W || W->GetWorld() != (PC ? PC->GetWorld() : nullptr))
	{
		if (!PC) return;
		W = CreateWidget<ULGWarpWidget>(PC, ULGWarpWidget::StaticClass(), TEXT("LGWarp"));
		if (!W) return;
		W->AddToViewport(40); // (above the menus at 10 and the phone layer at 5)
		GWidget = W;
	}
	if (W->GetVisibility() != ESlateVisibility::HitTestInvisible) W->SetVisibility(ESlateVisibility::HitTestInvisible);
	W->Apply(L.Fade, L.Speed, L.Backdrop, static_cast<float>(FMath::Fmod(T, 1000.0)));
}

TSharedRef<SWidget> ULGWarpWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("WarpRoot"));
		WidgetTree->RootWidget = Root;
		Img = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("WarpImage"));
		if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/UI/M_LGWarp.M_LGWarp"), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			Mid = UMaterialInstanceDynamic::Create(M, this);
			Img->SetBrushFromMaterial(Mid);
		}
		else Img->SetColorAndOpacity(FLinearColor::Black); // (no material: a plain fade, never a white quad)
		UCanvasPanelSlot* S = Root->AddChildToCanvas(Img);
		S->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		S->SetOffsets(FMargin(0.f));
		SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	return Super::RebuildWidget();
}

void ULGWarpWidget::Apply(float Fade, float Speed, float Backdrop, float Time)
{
	if (!Img) return;
	if (!Mid)
	{
		Img->SetColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, Backdrop));
		return;
	}
	FVector2D Size(16.f, 9.f);
	if (GEngine && GEngine->GameViewport) GEngine->GameViewport->GetViewportSize(Size);
	Mid->SetScalarParameterValue(TEXT("Fade"), Fade);
	Mid->SetScalarParameterValue(TEXT("Speed"), Speed);
	Mid->SetScalarParameterValue(TEXT("Backdrop"), Backdrop);
	Mid->SetScalarParameterValue(TEXT("T"), Time);
	Mid->SetScalarParameterValue(TEXT("Aspect"), Size.Y > 1.f ? static_cast<float>(Size.X / Size.Y) : 16.f / 9.f);
}
