// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGTempleWords.h"
#include "LGTouch.h"
#include "LGCore/LGPhone.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Fonts/CompositeFont.h"

TSharedRef<SWidget> ULGTempleWords::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("TempleWordsRoot"));
		WidgetTree->RootWidget = Root;
		// (the numbers of the HUD's own subtitle, LGCore/LGPhone.h: its size, outline and plate)
		Plate = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("TempleWordsPlate"));
		Plate->SetBrushColor(FLinearColor(0.01f, 0.01f, 0.012f, LGCore::SubtitlePlateAlpha));
		Plate->SetPadding(FMargin(12.f, LGCore::PlateMarginY));
		Plate->SetVisibility(ESlateVisibility::Collapsed);
		Line = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("TempleWordsLine"));
		const bool bTouch = LGTouch::IsOn();
		Latin = Line->GetFont();
		Latin.Size = bTouch ? LGCore::SubtitleSizePhone : LGCore::SubtitleSizeDesktop;
		Latin.OutlineSettings.OutlineSize = bTouch ? LGCore::SubtitleOutlinePhone : LGCore::SubtitleOutlineDesktop;
		Latin.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 1.f);
		Line->SetFont(Latin);
		Line->SetColorAndOpacity(FSlateColor(FLinearColor::White));
		Line->SetJustification(ETextJustify::Center);
		Line->SetWrapTextAt(1150.f);
		Line->SetShadowOffset(FVector2D(1.5f, 1.5f));
		Line->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.85f));
		Plate->SetContent(Line);
		if (UCanvasPanelSlot* S = Root->AddChildToCanvas(Plate)) S->SetAutoSize(true);
		// (touches pass through to the phone layer under it, whose skip corner sends the skip button)
		SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	return Super::RebuildWidget();
}

void ULGTempleWords::Say(const FString& Words, const TSharedPtr<const FCompositeFont>& Face, float Alpha, bool bTop)
{
	if (!Plate || !Line) return;
	const bool bShow = Alpha > 0.f && !Words.IsEmpty();
	const ESlateVisibility Vis = bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
	if (Plate->GetVisibility() != Vis) Plate->SetVisibility(Vis);
	if (!bShow) return;
	Plate->SetRenderOpacity(FMath::Min(Alpha, 1.f));
	// (words, face and place are set once, not every frame)
	if (Words == Shown) return;
	Shown = Words;
	Line->SetFont(Face.IsValid() ? FSlateFontInfo(Face, Latin.Size, NAME_None, Latin.OutlineSettings) : Latin);
	Line->SetText(FText::FromString(Words));
	if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(Plate->Slot))
	{
		// (the rows the HUD's subtitle has: at the top as on a phone in play, at the lower edge as in a scene)
		const FVector2D At(0.5f, bTop ? 0.f : 1.f);
		S->SetAnchors(FAnchors(At.X, At.Y));
		S->SetAlignment(At);
		S->SetPosition(FVector2D(0.f, bTop ? LGCore::SubtitleTopY - LGCore::PlateMarginY : LGCore::PlateMarginY - 38.f));
	}
}
