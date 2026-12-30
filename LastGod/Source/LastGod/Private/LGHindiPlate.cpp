// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGHindiPlate.h"

#include "LGAudio.h"
#include "LGCore/LGMenuLayout.h"
#include "LGCore/LGPhone.h"
#include "LGHUD.h"
#include "LGMenu.h"
#include "LGTouch.h"
#include "LastGod.h"

#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Fonts/CompositeFont.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

TSharedRef<SWidget> ULGHindiPlate::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("HindiRoot"));
		WidgetTree->RootWidget = Root;
		Plate = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("HindiPlate"));
		// (the subtitle's own dark, in a thin ember line: it reads as a button)
		Plate->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.01f, 0.01f, 0.012f, LGCore::SubtitlePlateAlpha), 14.f, FLinearColor(1.f, 0.56f, 0.2f, 0.8f), 2.f));
		Plate->SetPadding(FMargin(4.f, 0.f));
		Plate->SetHorizontalAlignment(HAlign_Center);
		Plate->SetVerticalAlignment(VAlign_Center);
		Root->AddChildToCanvas(Plate);
		Words = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("HindiWords"));
		Words->SetFont(FSlateFontInfo(ULGHudWidget::HindiFace(), 30));
		Words->SetJustification(ETextJustify::Center);
		Words->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.9f, 0.74f)));
		Words->SetText(FText::FromString(UTF8_TO_TCHAR(LGCore::HindiPlateOffer)));
		Words->SetVisibility(ESlateVisibility::HitTestInvisible);
		Plate->SetContent(Words);
		Root->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}
	return Super::RebuildWidget();
}

void ULGHindiPlate::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	namespace ML = LGCore::MenuLayout;
	const FVector2D Size = MyGeometry.GetLocalSize();
	const float Dt = FMath::Min(static_cast<float>(FApp::GetDeltaTime()), 0.1f), Short = static_cast<float>(FMath::Min(Size.X, Size.Y));
	UpFor += Dt;
	if (IsTapped()) OnFor += Dt;
	// (a phone that cannot say its size, and the Mac's touch layer: a usual phone, 393 dp across its short side)
	const float ByInches = ML::UnitsPerDpFor(Short, ULGTouchWidget::ScreenHeightDp());
	const ML::FPlate P = ML::OfferPlate(static_cast<float>(Size.X), ByInches > 0.f ? ByInches : Short / 393.f, ULGMenuWidget::ScreenSafe(this, MyGeometry.GetAccumulatedLayoutTransform().GetScale()));
	if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(Plate->Slot); S && (!S->GetPosition().Equals(FVector2D(P.X, P.Y), 0.5f) || !S->GetSize().Equals(FVector2D(P.W, P.H), 0.5f)))
	{
		S->SetPosition(FVector2D(P.X, P.Y));
		S->SetSize(FVector2D(P.W, P.H));
	}
	if (FSlateFontInfo F = Words->GetFont(); F.Size != P.Pt) { F.Size = P.Pt; Words->SetFont(F); }
	SetRenderOpacity(FMath::Clamp(UpFor / 0.6f, 0.f, 1.f) * (IsTapped() ? FMath::Clamp((Stays - OnFor) / 0.4f, 0.f, 1.f) : 1.f));
#if !UE_BUILD_SHIPPING
	// (QA: -devHindiTap=3: a finger on the plate's middle that long after it came up, by Slate's own way; the log says whether
	// the plate got it there, or, in a run without a window, by hand)
	static float QaTapAt = -1.f;
	if (QaTapAt < 0.f) { QaTapAt = 0.f; FParse::Value(LGLaunch::Line(), TEXT("devHindiTap="), QaTapAt); }
	if (QaTapAt > 0.f && UpFor >= QaTapAt && !IsTapped() && FSlateApplication::IsInitialized())
	{
		QaTapAt = 0.f;
		const FVector2D At = MyGeometry.LocalToAbsolute(FVector2D(P.X + P.W * 0.5f, P.Y + P.H * 0.5f));
		const FPointerEvent Down(0u, 7u, At, At, 1.f, true, false, false), Up(0u, 7u, At, At, 1.f, false, false, false);
		FSlateApplication::Get().ProcessTouchStartedEvent(nullptr, Down);
		const bool bGot = !Fingers.On.empty();
		FSlateApplication::Get().ProcessTouchEndedEvent(Up);
		UE_LOG(LogLastGod, Log, TEXT("Hindi plate: a finger at %.0f,%.0f: %s"), At.X, At.Y, bGot && IsTapped() ? TEXT("the plate took it through Slate") : TEXT("not routed, given by hand"));
		if (!IsTapped()) { NativeOnTouchStarted(MyGeometry, Down); NativeOnTouchEnded(MyGeometry, Up); }
	}
#endif
}

FReply ULGHindiPlate::NativeOnTouchStarted(const FGeometry& Geometry, const FPointerEvent& Event)
{
	Fingers.Down(static_cast<int32>(Event.GetPointerIndex()));
	return FReply::Handled();
}

// (Slate says this of a finger too, by its own id, as it slides off the plate: the only thing here that takes a touch)
void ULGHindiPlate::NativeOnMouseLeave(const FPointerEvent& Event)
{
	Super::NativeOnMouseLeave(Event);
	Fingers.Left(static_cast<int32>(Event.GetPointerIndex()));
}

FReply ULGHindiPlate::NativeOnTouchEnded(const FGeometry& Geometry, const FPointerEvent& Event)
{
	// (a finger that went down elsewhere and is lifted here is not a tap)
	if (!Fingers.Up(static_cast<int32>(Event.GetPointerIndex()))) return FReply::Unhandled();
	if (IsTapped()) return FReply::Handled();
	ULGHudWidget::ChooseHindi(this);
	LGAudio::Event(this, TEXT("ui.select"), FVector::ZeroVector, 1.f, TEXT("pick"));
	Words->SetText(FText::FromString(UTF8_TO_TCHAR(LGCore::HindiPlateOn)));
	Stays = LGCore::HindiPlateOnSeconds;
	OnFor = 0.001f;
	return FReply::Handled();
}
