// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGHUD.h"
#include "LGHindiPlate.h"
#include "LGLaterOpen.h"
#include "LGFlamesRuntime.h"
#include "LGMandirRuntime.h"
#include "LGKeyNames.h"
#include "HAL/IConsoleManager.h"
#include "LGWarpScreen.h"
#include "Engine/Texture2D.h"
#include "LGCore/LGBook.h"
#include "LGCore/LGPhone.h"
#include "LGCore/LGScreenHindi.h"
#include "LGCore/LGMenuLayout.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Widgets/SWindow.h"
#include "Framework/Application/SlateApplication.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Engine.h"
#include "Misc/CommandLine.h"
#include "ShaderPipelineCache.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif
#include "PipelineStateCache.h"
#include "Engine/Canvas.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "LastGod.h"
#include "LGMenu.h"
#include "LGLookSubsystem.h"
#include "LGTouch.h"
#include "LGChapter.h"
#include "LGSave.h"
#include "LGCameraGuard.h"
#include "LGCharacter.h"
#include "LGComboComponent.h"
#include "LGData.h"
#include "LGEnemy.h"
#include "LGAttackTokenSubsystem.h"
#include "LGGameMode.h"
#include "LGGameplay.h"
#include "LGAudio.h"
#include "LGHealthComponent.h"
#include "LGTutorial.h"
#include "LGCore/LGGuides.h"
#include "LGCore/LGFXCap.h"
#include "LGCore/LGFlow.h"
#include "Dom/JsonObject.h"
#include "Fonts/CompositeFont.h"
#include "HAL/PlatformMisc.h"
#include "LGCore/LGDarshan.h"
#include "LGCore/LGPlayWords.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

// Chapter I's subtitles in Hindi (LGCore::SubtitlesHindi)
static TAutoConsoleVariable<FString> CVarSubtitleLang(TEXT("lg.SubtitleLang"), TEXT("auto"), TEXT("1.0.49: Chapter I's subtitles in Hindi (Content/Data/Subtitles_hi.json): hi on, en off, auto follows the player's choice, then the device's language"));
static TAutoConsoleVariable<int32> CVarHindiOffer(TEXT("lg.HindiOffer"), 1, TEXT("1.0.50: Hindi subtitles offered with one tap (the title page, a first play's loading card and first scene): 1 on a phone in India whose player has not chosen a language yet, 2 on every device, 0 never"));

namespace
{
	// the bar a scene's skip fills, under its hint
	const FVector2D SkipBarKeys(180.0, 4.0), SkipBarTouch(240.0, 8.0);

	// the Hindi lines (voice id -> words; the English words of a line with no voice -> words; speaker -> name) and the
	// Mukta face, read once and kept for the app's life (Slate's font cache knows a face by its address)
	struct FHindiSubs
	{
		TMap<FString, FString> Voices, Texts, Speakers;
		LGCore::FScreenHindi Screen; // goals, prompts, notices, cards by their English words
		TSharedPtr<const FCompositeFont> Face;
	};
	const FHindiSubs& HindiSubs()
	{
		static FHindiSubs* H = nullptr;
		if (!H)
		{
			H = new FHindiSubs();
			FString Raw;
			TSharedPtr<FJsonObject> Root;
			if (FFileHelper::LoadFileToString(Raw, *(FPaths::ProjectContentDir() / UTF8_TO_TCHAR(LGCore::SubtitlesHindiFile)))
				&& FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Raw), Root) && Root.IsValid())
			{
				auto Fill = [&Root](const TCHAR* Key, TMap<FString, FString>& Out)
				{
					const TSharedPtr<FJsonObject>* Obj = nullptr;
					if (Root->TryGetObjectField(Key, Obj))
						for (const auto& KV : (*Obj)->Values) Out.Add(FString(*KV.Key), KV.Value->AsString());
				};
				Fill(TEXT("voices"), H->Voices);
				Fill(TEXT("texts"), H->Texts);
				Fill(TEXT("speakers"), H->Speakers);
				TMap<FString, FString> Screen;
				Fill(TEXT("screen"), Screen);
				for (const TPair<FString, FString>& KV : Screen) H->Screen.Add(TCHAR_TO_UTF8(*KV.Key), TCHAR_TO_UTF8(*KV.Value));
			}
			const FString FacePath = FPaths::ProjectContentDir() / UTF8_TO_TCHAR(LGCore::Darshan::Line::HindiFont);
			if (FPaths::FileExists(FacePath)) H->Face = MakeShared<FStandaloneCompositeFont>(FName(TEXT("Regular")), FacePath, EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
			UE_LOG(LogLastGod, Log, TEXT("Subtitles: Hindi, %d voiced lines, %d more and %d texts of the screen; the face %s"), H->Voices.Num(), H->Texts.Num(), static_cast<int32>(H->Screen.Num()), H->Face.IsValid() ? TEXT("found") : TEXT("missing (English lines)"));
		}
		return *H;
	}
}

#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/Border.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Styling/SlateTypes.h"

UProgressBar* ULGHudWidget::MakeBar(UCanvasPanel* Root, FName Name, const FLinearColor& Fill, const FVector2D& Anchor, const FVector2D& Pos, const FVector2D& Size)
{
	UProgressBar* Bar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), Name);
	FProgressBarStyle Style = FProgressBarStyle::GetDefault();
	Style.BackgroundImage.TintColor = FSlateColor(FLinearColor(0.f, 0.f, 0.f, 0.35f));
	Style.FillImage.TintColor = FSlateColor(FLinearColor::White);
	Bar->SetWidgetStyle(Style);
	Bar->SetFillColorAndOpacity(Fill);
	Bar->SetPercent(1.f);
	UCanvasPanelSlot* CanvasSlot = Root->AddChildToCanvas(Bar);
	CanvasSlot->SetAnchors(FAnchors(Anchor.X, Anchor.Y));
	CanvasSlot->SetAlignment(Anchor);
	CanvasSlot->SetPosition(Pos);
	CanvasSlot->SetSize(Size);
	return Bar;
}

UImage* ULGHudWidget::MakeImage(UCanvasPanel* Root, FName Name, const FLinearColor& Color, const FVector2D& Anchor, const FVector2D& Pos, const FVector2D& Size)
{
	UImage* Img = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), Name);
	Img->SetColorAndOpacity(Color);
	UCanvasPanelSlot* CanvasSlot = Root->AddChildToCanvas(Img);
	CanvasSlot->SetAnchors(FAnchors(Anchor.X, Anchor.Y));
	CanvasSlot->SetAlignment(FVector2D(0.5f, 0.5f));
	CanvasSlot->SetPosition(Pos);
	CanvasSlot->SetSize(Size);
	return Img;
}

static TAutoConsoleVariable<int32> CVarCardLetGo(TEXT("lg.CardLetGo"), 1, TEXT("a chapter card's picture (2048 x 922, uncompressed: 7.5 MB) is let go when the card is; 0: held until the next map"));
static TAutoConsoleVariable<int32> CVarPlayWords(TEXT("lg.PlayWords"), 1, TEXT("1.0.50: on a phone a line spoken in play is as wide as the top of the screen lets it (two lines instead of four), and a blow's name ends beside the PULL button (LGCore/LGPlayWords.h); 0: 520 units wide and under PULL, as 1.0.49"));

// a plate fitted under a text: the text's anchor and alignment, 12 x 8 units of margin round it, its opacity
// (the plate stands where its text stands now, measured after a layout pass)
static void FitPlate(UImage* Plate, UTextBlock* Text)
{
	if (!Plate || !Text) return;
	const float A = Text->GetColorAndOpacity().GetSpecifiedColor().A;
	const bool bShow = Text->GetVisibility() != ESlateVisibility::Collapsed && Text->GetVisibility() != ESlateVisibility::Hidden && !Text->GetText().IsEmptyOrWhitespace() && A > 0.02f && Text->GetRenderOpacity() > 0.02f;
	Plate->SetVisibility(bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (!bShow) return;
	const float Op = Text->GetRenderOpacity() * FMath::Min(1.f, A);
	if (!FMath::IsNearlyEqual(Plate->GetRenderOpacity(), Op, 0.01f)) Plate->SetRenderOpacity(Op);
	UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(Plate->Slot);
	const UCanvasPanelSlot* TS = Cast<UCanvasPanelSlot>(Text->Slot);
	if (!S || !TS) return;
	// (the soak: re-measuring and re-placing a dozen plates every frame cost the game and render threads: a
	// slot is touched only when its text's size or place changed)
	FVector2D Want = Text->GetDesiredSize();
	if (Want.X < 1.f) { Text->ForceLayoutPrepass(); Want = Text->GetDesiredSize(); }
	const FVector2D Al = TS->GetAlignment();
	const FVector2D Size = Want + FVector2D(24.f, 16.f);
	const FVector2D Pos = TS->GetPosition() + FVector2D(Al.X < 0.25f ? -12.f : Al.X > 0.75f ? 12.f : 0.f, Al.Y < 0.25f ? -8.f : Al.Y > 0.75f ? 8.f : 0.f);
	if (S->GetAnchors().Minimum != TS->GetAnchors().Minimum || S->GetAlignment() != Al) { S->SetAnchors(TS->GetAnchors()); S->SetAlignment(Al); }
	if (!S->GetSize().Equals(Size, 0.5f)) S->SetSize(Size);
	if (!S->GetPosition().Equals(Pos, 0.5f)) S->SetPosition(Pos);
}

UImage* ULGHudWidget::BackPlate(UCanvasPanel* Root, FName Name)
{
	UImage* P = MakeImage(Root, Name, FLinearColor(0.01f, 0.01f, 0.012f, 0.66f), FVector2D(0.f, 0.f), FVector2D::ZeroVector, FVector2D(10.f, 10.f));
	P->SetVisibility(ESlateVisibility::Collapsed);
	return P;
}

static ULGSaveSubsystem* SavesOf(const UObject* World)
{
	const UGameInstance* GI = World ? UGameplayStatics::GetGameInstance(World) : nullptr;
	return GI ? GI->GetSubsystem<ULGSaveSubsystem>() : nullptr;
}

bool ULGHudWidget::SubtitlesInHindi(const UObject* World)
{
	const ULGSaveSubsystem* Saves = SavesOf(World);
	const ULGSettingsSave* Set = Saves ? Saves->GetSettings() : nullptr;
	return LGCore::SubtitlesHindi(TCHAR_TO_UTF8(*CVarSubtitleLang.GetValueOnGameThread()), Set ? Set->SubtitleLanguage : 0, TCHAR_TO_UTF8(*FPlatformMisc::GetDefaultLanguage()));
}

TSharedPtr<const FCompositeFont> ULGHudWidget::HindiFace() { return HindiSubs().Face; }

bool ULGHudWidget::OffersHindi(const UObject* World)
{
	const ULGSaveSubsystem* Saves = SavesOf(World);
	const ULGSettingsSave* Set = Saves ? Saves->GetSettings() : nullptr;
	// (the phone does not change its language or its hour while the game asks)
	static const std::string Language = TCHAR_TO_UTF8(*FPlatformMisc::GetDefaultLanguage()), Locale = TCHAR_TO_UTF8(*FPlatformMisc::GetDefaultLocale());
	static const int32 Clock = FMath::RoundToInt32((FDateTime::Now() - FDateTime::UtcNow()).GetTotalMinutes());
	constexpr bool bPhone = PLATFORM_ANDROID != 0 || PLATFORM_IOS != 0;
	const bool bOffer = Set && LGCore::OffersHindi(CVarHindiOffer.GetValueOnGameThread(), bPhone, Set->SubtitleLanguage, Set->bHindiOfferSeen, Set->bSubtitles, SubtitlesInHindi(World), Language, Locale, Clock);
	return bOffer && HindiFace().IsValid(); // (a build without the face would write boxes)
}

void ULGHudWidget::ChooseHindi(const UObject* World)
{
	ULGSaveSubsystem* Saves = SavesOf(World);
	ULGSettingsSave* Set = Saves ? Saves->GetSettings() : nullptr;
	if (!Set) return;
	Set->SubtitleLanguage = static_cast<int32>(LGCore::ESubtitleChoice::Hindi);
	Set->bSubtitles = true;
	Saves->SaveSettings();
	UE_LOG(LogLastGod, Log, TEXT("Subtitles: Hindi, the player's choice"));
}

TSharedPtr<const FCompositeFont> ULGHudWidget::HindiLine(const UObject* World, const FString& Voice, FString& Words)
{
	if (!SubtitlesInHindi(World)) return nullptr;
	const FHindiSubs& Hs = HindiSubs();
	const FString* Hindi = Hs.Face.IsValid() ? Hs.Voices.Find(Voice) : nullptr;
	if (!Hindi) return nullptr;
	Words = *Hindi;
	return Hs.Face;
}

static TSharedPtr<const FCompositeFont> ScreenWords(const FString& English, FString& Words)
{
	const FHindiSubs& Hs = HindiSubs();
	if (!Hs.Face.IsValid() || English.IsEmpty()) return nullptr;
	LGCore::FScreenHindi::FHands Hands;
	Hands.bPhone = LGTouch::IsOn();
	Hands.bSimple = Hands.bPhone && LGTouch::IsSimple();
	// (the word on PULL now, as an English line would name it)
	if (Hands.bPhone) Hands.PullWord = TCHAR_TO_UTF8(*LGTouch::Words(TEXT("\u00b7 E")).RightChop(2));
	std::string Out;
	if (!Hs.Screen.Find(TCHAR_TO_UTF8(*English), Hands, Out)) return nullptr;
	Words = UTF8_TO_TCHAR(Out.c_str());
	return Hs.Face;
}

TSharedPtr<const FCompositeFont> ULGHudWidget::HindiScreen(const UObject* World, const FString& English, FString& Words)
{
	return SubtitlesInHindi(World) ? ScreenWords(English, Words) : nullptr;
}

bool ULGHudWidget::PutHindi(UTextBlock* T, const FString& English, FSlateFontInfo& Latin) const
{
	FString Words;
	const TSharedPtr<const FCompositeFont> Face = bScreenHindi ? ScreenWords(English, Words) : nullptr;
	if (Face.IsValid() != T->GetFont().CompositeFont.IsValid())
	{
		if (Face) Latin = T->GetFont();
		T->SetFont(Face ? FSlateFontInfo(Face, Latin.Size, NAME_None, Latin.OutlineSettings) : Latin);
	}
	if (Face) T->SetText(FText::FromString(Words));
	return Face.IsValid();
}

bool ULGHudWidget::OnWaitStory() const
{
	const APlayerController* PC = GetOwningPlayer();
	const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
	return Hud && Hud->ShowsWaitStory();
}

bool ULGHudWidget::OnLoadingCard() const
{
	const APlayerController* PC = GetOwningPlayer();
	const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
	return Hud && (Hud->IsLoadingGateUp() || Hud->ShowsWaitStory());
}

UTextBlock* ULGHudWidget::MakeText(UCanvasPanel* Root, FName Name, int32 Size, const FVector2D& Anchor, const FVector2D& Pos, const FVector2D& Align)
{
	UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
	FSlateFontInfo Font = Text->GetFont();
	Font.Size = Size;
	Text->SetFont(Font);
	Text->SetColorAndOpacity(FSlateColor(FLinearColor(0.92f, 0.9f, 0.86f, 0.92f)));
	// (boss name, combo count, move names and ability labels white on snow): every HUD text has a
	// dark outline and a firm shadow (2 units of outline on a phone, 1 on a monitor)
	Font.OutlineSettings.OutlineSize = LGTouch::IsOn() ? 3 : 1;
	Font.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.9f);
	Text->SetFont(Font);
	Text->SetShadowOffset(FVector2D(1.5f, 1.5f));
	Text->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.85f));
	UCanvasPanelSlot* CanvasSlot = Root->AddChildToCanvas(Text);
	CanvasSlot->SetAnchors(FAnchors(Anchor.X, Anchor.Y));
	CanvasSlot->SetAlignment(Align);
	CanvasSlot->SetPosition(Pos);
	CanvasSlot->SetAutoSize(true);
	return Text;
}

TSharedRef<SWidget> ULGHudWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root"));
		WidgetTree->RootWidget = Root;
		// thin bars bottom-left (colours): health warm amber, stamina pale bone, Ash Fury ember red
		HealthBar = MakeBar(Root, TEXT("Health"), FLinearColor(1.f, 0.6f, 0.2f, 0.95f), FVector2D(0.f, 1.f), FVector2D(48.f, -80.f), FVector2D(300.f, 7.f));
		StaminaBar = MakeBar(Root, TEXT("Stamina"), FLinearColor(0.8f, 0.78f, 0.72f, 0.7f), FVector2D(0.f, 1.f), FVector2D(48.f, -68.f), FVector2D(240.f, 3.f));
		FuryBar = MakeBar(Root, TEXT("Fury"), FLinearColor(0.95f, 0.16f, 0.05f, 0.95f), FVector2D(0.f, 1.f), FVector2D(48.f, -59.f), FVector2D(240.f, 5.f));
		// frost-sap: a pale blue shard and the count; fragment pips (heartwood amber, ash ember) after the bars
		SapIcon = MakeImage(Root, TEXT("SapIcon"), ULGProgressSubsystem::FrostBlue, FVector2D(0.f, 1.f), FVector2D(54.f, -38.f), FVector2D(9.f, 9.f));
		SapIcon->SetRenderTransformAngle(45.f);
		UImage* PowerPlate = BackPlate(Root, TEXT("PowerPlate"));
		SapText = MakeText(Root, TEXT("Sap"), LGTouch::IsOn() ? 17 : 13, FVector2D(0.f, 1.f), FVector2D(66.f, -38.f), FVector2D(0.f, 0.5f));
		PowerText = MakeText(Root, TEXT("Powers"), LGTouch::IsOn() ? 16 : 12, FVector2D(0.f, 1.f), FVector2D(48.f, -104.f), FVector2D(0.f, 0.5f));
		PowerText->SetVisibility(ESlateVisibility::Collapsed);
		Back(PowerPlate, PowerText);
		SapText->SetColorAndOpacity(FSlateColor(ULGProgressSubsystem::FrostBlue));
		for (int32 I = 0; I < 6; ++I)
		{
			UImage* Pip = MakeImage(Root, *FString::Printf(TEXT("Pip%d"), I), FLinearColor::White, FVector2D(0.f, 1.f), FVector2D(140.f + I * 11.f + (I >= 3 ? 10.f : 0.f), -38.f), FVector2D(6.f, 6.f));
			Pip->SetRenderTransformAngle(45.f);
			Pips.Add(Pip);
		}
		for (int32 I = 0; I < 3; ++I)
		{
			// (40 units apart, under the objective's plate; at 26 two toasts touched)
			// (48 apart on a phone, each on its plate: two red lines read as one stack)
			UImage* TP = BackPlate(Root, *FString::Printf(TEXT("ToastPlate%d"), I));
			UTextBlock* T = MakeText(Root, *FString::Printf(TEXT("Toast%d"), I), LGTouch::IsOn() ? 24 : 16, FVector2D(0.5f, 0.f), FVector2D(0.f, LGCore::ToastY(LGTouch::IsOn(), I, 0.f)), FVector2D(0.5f, 0.f));
			Back(TP, T);
			T->SetVisibility(ESlateVisibility::Collapsed);
			ToastTexts.Add(T);
		}
		// the edge flash's strips (left, right, top, bottom; three each, 24 / 52 / 90 units deep: stacked, they read as a
		// glow that fades toward the middle)
		for (int32 Side = 0; Side < 4; ++Side)
			for (int32 K = 0; K < 3; ++K)
			{
				UImage* Strip = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), *FString::Printf(TEXT("EdgeFlash%d_%d"), Side, K));
				Strip->SetColorAndOpacity(FLinearColor(1.f, 0.45f, 0.08f, 0.f));
				Strip->SetVisibility(ESlateVisibility::Collapsed);
				if (UCanvasPanelSlot* S = Root->AddChildToCanvas(Strip))
				{
					const float Depth = K == 0 ? 24.f : K == 1 ? 52.f : 90.f;
					if (Side == 0) { S->SetAnchors(FAnchors(0.f, 0.f, 0.f, 1.f)); S->SetOffsets(FMargin(0.f, 0.f, Depth, 0.f)); }
					else if (Side == 1) { S->SetAnchors(FAnchors(1.f, 0.f, 1.f, 1.f)); S->SetAlignment(FVector2D(1.f, 0.f)); S->SetOffsets(FMargin(0.f, 0.f, Depth, 0.f)); }
					else if (Side == 2) { S->SetAnchors(FAnchors(0.f, 0.f, 1.f, 0.f)); S->SetOffsets(FMargin(0.f, 0.f, 0.f, Depth)); }
					else { S->SetAnchors(FAnchors(0.f, 1.f, 1.f, 1.f)); S->SetAlignment(FVector2D(0.f, 1.f)); S->SetOffsets(FMargin(0.f, 0.f, 0.f, Depth)); }
				}
				EdgeStrips.Add(Strip);
			}
		// the burned stone's menu: a dark panel at the centre, the upgrade rows, the selected one's line, the moves
		MenuPanel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("MenuPanel"));
		MenuPanel->SetBrushColor(FLinearColor(0.015f, 0.012f, 0.01f, 0.82f));
		UCanvasPanelSlot* PanelSlot = Root->AddChildToCanvas(MenuPanel);
		PanelSlot->SetAnchors(FAnchors(0.5f, 0.5f));
		PanelSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		PanelSlot->SetSize(FVector2D(1040.f, 470.f));
		MenuPanel->SetVisibility(ESlateVisibility::Collapsed);
		// (the screen listed skills with console strings and its columns ran together): on a phone the text is a
		// size up (the rows were 14 and the moves 11), the upgrade rows are separated by spaces rather than padded to a monospace
		// width, the line under them wraps inside its own column, and the moves are rows of name + how-to pills on the right
		const bool bPhone = LGTouch::IsOn();
		MenuTitle = MakeText(Root, TEXT("MenuTitle"), bPhone ? 22 : 18, FVector2D(0.5f, 0.5f), FVector2D(-490.f, -205.f), FVector2D(0.f, 0.f));
		for (int32 I = 0; I < ULGProgressSubsystem::Upgrades().Num(); ++I)
			MenuRows.Add(MakeText(Root, *FString::Printf(TEXT("MenuRow%d"), I), bPhone ? 17 : 14, FVector2D(0.5f, 0.5f), FVector2D(-490.f, MenuAt.RowMid(I)), FVector2D(0.f, 0.5f)));
		MenuLine = MakeText(Root, TEXT("MenuLine"), bPhone ? 16 : 13, FVector2D(0.5f, 0.5f), FVector2D(-490.f, 40.f), FVector2D(0.f, 0.f));
		MenuLine->SetWrapTextAt(440.f);
		MenuMoves = MakeText(Root, TEXT("MenuMoves"), bPhone ? 20 : 15, FVector2D(0.5f, 0.5f), FVector2D(60.f, -205.f), FVector2D(0.f, 0.f));
		MenuMovesPanel = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("MenuMovesPanel"));
		if (UCanvasPanelSlot* MS = Root->AddChildToCanvas(MenuMovesPanel))
		{
			MS->SetAnchors(FAnchors(0.5f, 0.5f));
			MS->SetAlignment(FVector2D(0.f, 0.f));
			MS->SetPosition(FVector2D(60.f, -170.f));
			MS->SetSize(FVector2D(450.f, 410.f));
		}
		MenuMovesPanel->SetVisibility(ESlateVisibility::Collapsed);
		for (UTextBlock* T : { MenuTitle.Get(), MenuLine.Get(), MenuMoves.Get() }) T->SetVisibility(ESlateVisibility::Collapsed);
		for (UTextBlock* T : MenuRows) T->SetVisibility(ESlateVisibility::Collapsed);
		// (the name a size up on a phone, the bar under it moved down to clear it)
		FoeBar = MakeBar(Root, TEXT("FoeBar"), FLinearColor(0.72f, 0.16f, 0.1f, 0.9f), FVector2D(0.5f, 0.f), FVector2D(0.f, LGTouch::IsOn() ? LGCore::PlayWords::FoeBarY : 64.f), FVector2D(360.f, LGCore::PlayWords::FoeBarHigh));
		PoiseBar = MakeBar(Root, TEXT("PoiseBar"), FLinearColor(0.86f, 0.9f, 0.95f, 0.85f), FVector2D(0.5f, 0.f), FVector2D(0.f, LGTouch::IsOn() ? LGCore::PlayWords::PoiseBarY : 73.f), FVector2D(360.f, LGCore::PlayWords::PoiseBarHigh));
		PoiseBar->SetVisibility(ESlateVisibility::Collapsed);
		FoeName = MakeText(Root, TEXT("FoeName"), LGTouch::IsOn() ? 16 : 13, FVector2D(0.5f, 0.f), FVector2D(0.f, 40.f), FVector2D(0.5f, 0.f));
		// (on a phone the boss bar is 560 wide, clear of the bigger ready line at the bottom left)
		const float BossW = LGTouch::IsOn() ? 560.f : 760.f;
		// the boss bar: a dark iron frame, a pale trail that drains after the red, the name above in capitals
		BossFrame = MakeImage(Root, TEXT("BossFrame"), FLinearColor(0.02f, 0.018f, 0.016f, 0.8f), FVector2D(0.5f, 1.f), FVector2D(0.f, -92.f), FVector2D(BossW + 8.f, 18.f));
		BossTrailBar = MakeBar(Root, TEXT("BossTrail"), FLinearColor(0.95f, 0.85f, 0.7f, 0.55f), FVector2D(0.5f, 1.f), FVector2D(0.f, -96.f), FVector2D(BossW, 10.f));
		BossBar = MakeBar(Root, TEXT("BossBar"), FLinearColor(0.78f, 0.12f, 0.06f, 0.95f), FVector2D(0.5f, 1.f), FVector2D(0.f, -96.f), FVector2D(BossW, 10.f));
		if (BossBar)
		{
			FProgressBarStyle Clear = FProgressBarStyle::GetDefault();
			Clear.BackgroundImage.TintColor = FSlateColor(FLinearColor(0.f, 0.f, 0.f, 0.f));
			Clear.FillImage.TintColor = FSlateColor(FLinearColor::White);
			BossBar->SetWidgetStyle(Clear);
		}
		// (12 units clear of the bar; at -112 the outlined capitals sat on it)
		UImage* BossNamePlate = BackPlate(Root, TEXT("BossNamePlate"));
		BossName = MakeText(Root, TEXT("BossName"), 20, FVector2D(0.5f, 1.f), FVector2D(-BossW * 0.5f, LGTouch::IsOn() ? LGCore::PlayWords::BossNameTop : -122.f), FVector2D(0.f, LGTouch::IsOn() ? 0.f : 1.f));
		Back(BossNamePlate, BossName);
		for (UWidget* W : { (UWidget*)BossFrame.Get(), (UWidget*)BossTrailBar.Get(), (UWidget*)BossBar.Get(), (UWidget*)BossName.Get() }) if (W) W->SetVisibility(ESlateVisibility::Collapsed);
		// bigger, each on a dark plate
		// sized to its text every frame
		// (on a phone 110 units in from the left: a punch-hole notch takes the first ~65 px)
		const float ObjX = LGTouch::IsOn() ? 110.f : 48.f;
		ObjectivePlate = MakeImage(Root, TEXT("ObjectivePlate"), FLinearColor(0.01f, 0.01f, 0.012f, 0.55f), FVector2D(0.f, 0.f), FVector2D(ObjX - 12.f, 32.f), FVector2D(10.f, 10.f));
		PromptPlate = MakeImage(Root, TEXT("PromptPlate"), FLinearColor(0.01f, 0.01f, 0.012f, 0.55f), FVector2D(0.5f, 1.f), FVector2D(0.f, -112.f), FVector2D(10.f, 10.f));
		if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(PromptPlate->Slot)) S->SetAlignment(FVector2D(0.5f, 1.f));
		if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(ObjectivePlate->Slot)) S->SetAlignment(FVector2D(0.f, 0.f));
		// the objective arrow: two warm bars as a ">" in a 64-unit panel, turned toward the goal at the screen's edge
		ArrowPanel = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("ObjectiveArrow"));
		if (UCanvasPanelSlot* S = Root->AddChildToCanvas(ArrowPanel)) { S->SetAnchors(FAnchors(0.f, 0.f)); S->SetAlignment(FVector2D(0.5f, 0.5f)); S->SetSize(FVector2D(96.f, 96.f)); }
		ArrowPanel->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
		ArrowPanel->SetVisibility(ESlateVisibility::Collapsed);
		for (int32 K = 0; K < 2; ++K)
		{
			UImage* Bar = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), *FString::Printf(TEXT("ArrowBar%d"), K));
			Bar->SetColorAndOpacity(FLinearColor(1.f, 0.74f, 0.46f, 0.95f));
			if (UCanvasPanelSlot* S = ArrowPanel->AddChildToCanvas(Bar))
			{
				S->SetAlignment(FVector2D(0.5f, 0.5f));
				// (half as big again; at 34 x 9 the chevron was easy to miss on a phone)
				S->SetSize(FVector2D(52.f, 14.f));
				S->SetPosition(FVector2D(46.f, K ? 63.f : 33.f));
			}
			Bar->SetRenderTransformAngle(K ? -38.f : 38.f);
		}
		MarkerDot = MakeImage(Root, TEXT("MarkerDot"), FLinearColor(1.f, 0.74f, 0.46f, 0.95f), FVector2D(0.f, 0.f), FVector2D::ZeroVector, FVector2D(22.f, 22.f));
		MarkerDot->SetRenderTransformAngle(45.f);
		MarkerDot->SetVisibility(ESlateVisibility::Collapsed);
		MarkerText = MakeText(Root, TEXT("MarkerText"), LGTouch::IsOn() ? 18 : 14, FVector2D(0.f, 0.f), FVector2D::ZeroVector, FVector2D(0.5f, 0.f));
		MarkerText->SetVisibility(ESlateVisibility::Collapsed);
		Objective = MakeText(Root, TEXT("Objective"), LGTouch::IsOn() ? 21 : 17, FVector2D(0.f, 0.f), FVector2D(ObjX, 40.f), FVector2D(0.f, 0.f));
		Prompt = MakeText(Root, TEXT("Prompt"), LGTouch::IsOn() ? 21 : 17, FVector2D(0.5f, 1.f), FVector2D(0.f, -120.f), FVector2D(0.5f, 1.f));
		// (wrapped at a fixed width: auto-wrap in an auto-sized slot broke the line after every word)
		// (on a phone narrow enough to end left of the foe's name and bar at the top centre: at 1100 a long
		// objective ran over "Ashbound Raider")
		Objective->SetWrapTextAt(LGTouch::IsOn() ? 470.f : 900.f);
		// on a phone the prompt, the objective and the ready line sat on bright snow with a faint shadow
		// ("Enter the kiln" was hard to read): a dark outline, as the subtitles have
		if (LGTouch::IsOn())
			for (UTextBlock* T : { Prompt.Get(), Objective.Get(), PowerText.Get() })
				if (T)
				{
					FSlateFontInfo F = T->GetFont();
					F.OutlineSettings.OutlineSize = 1;
					F.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.85f);
					T->SetFont(F);
				}
		// (the combo and move name were tiny and clipped at the right edge): bigger, and in from the
		// edge (clear of the buttons' arc below them)
		UImage* ComboPlate = BackPlate(Root, TEXT("ComboPlate"));
		UImage* MovePlate = BackPlate(Root, TEXT("MovePlate"));
		ComboText = MakeText(Root, TEXT("Combo"), LGTouch::IsOn() ? 46 : 34, FVector2D(1.f, 0.5f), FVector2D(LGTouch::IsOn() ? -170.f : -64.f, -120.f), FVector2D(1.f, 0.5f));
		MoveText = MakeText(Root, TEXT("Move"), LGTouch::IsOn() ? 19 : 12, FVector2D(1.f, 0.5f), FVector2D(LGTouch::IsOn() ? -170.f : -64.f, -64.f), FVector2D(1.f, 0.5f));
		Back(ComboPlate, ComboText);
		Back(MovePlate, MoveText);
		MoveList = MakeText(Root, TEXT("MoveList"), 12, FVector2D(0.5f, 0.5f), FVector2D(0.f, 0.f), FVector2D(0.5f, 0.5f));
		MoveList->SetVisibility(ESlateVisibility::Collapsed);
		// letterbox bars (they slide in over a cutscene), the spoken line, the chapter card
		BarTop = MakeImage(Root, TEXT("BarTop"), FLinearColor::Black, FVector2D(0.f, 0.f), FVector2D(0.f, 0.f), FVector2D(4000.f, 0.f));
		BarBottom = MakeImage(Root, TEXT("BarBottom"), FLinearColor::Black, FVector2D(0.f, 1.f), FVector2D(0.f, 0.f), FVector2D(4000.f, 0.f));
		if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(BarBottom->Slot)) S->SetAlignment(FVector2D(0.f, 1.f));
		UImage* SubPlate = BackPlate(Root, TEXT("SubtitlePlate"));
		// ("scene subtitles tiny at 2400 x 1080": 24 on a phone; 1.0.49: 30, LGCore::SubtitleSizePhone)
		Subtitle = MakeText(Root, TEXT("Subtitle"), LGTouch::IsOn() ? LGCore::SubtitleSizePhone : LGCore::SubtitleSizeDesktop, FVector2D(0.5f, 1.f), FVector2D(0.f, -54.f), FVector2D(0.5f, 1.f));
		Subtitle->SetJustification(ETextJustify::Center);
		Back(SubPlate, Subtitle);
		// (Edrun's long line ran off both edges of a 20:9 frame on one line)
		Subtitle->SetWrapTextAt(1150.f);
		Subtitle->SetShadowOffset(FVector2D(1.5f, 1.5f));
		Subtitle->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.85f));
		// a dark outline keeps a line readable on snow and in firelight; 1.0.49: 3 on a phone, 2 on a monitor (it had
		// been thinned to 1), the words full white on a darker plate
		if (LGUE3::On())
		{
			FSlateFontInfo F = Subtitle->GetFont();
			F.OutlineSettings.OutlineSize = LGTouch::IsOn() ? LGCore::SubtitleOutlinePhone : LGCore::SubtitleOutlineDesktop;
			F.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 1.f);
			Subtitle->SetFont(F);
			Subtitle->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 1.f, 1.f, 1.f)));
			SubPlate->SetColorAndOpacity(FLinearColor(0.01f, 0.01f, 0.012f, LGCore::SubtitlePlateAlpha));
		}
		// "Hold to skip", where the darshan's is, on a plate as the subtitle has, with the bar the hold fills
		// (LGCore::SkipHold: under the words on a monitor, over the thumb on a phone, there with a dark edge round it)
		const bool bThumb = LGTouch::IsOn();
		UImage* SkipPlate = BackPlate(Root, TEXT("SkipPlate"));
		SkipHint = MakeText(Root, TEXT("SkipHint"), bThumb ? LGCore::SkipHold::WordsSizeTouch : LGCore::SkipHold::WordsSizeKeys, FVector2D(1.f, 1.f), FVector2D::ZeroVector, FVector2D(1.f, 1.f));
		Back(SkipPlate, SkipHint);
		SkipHint->SetText(FText::FromString(UTF8_TO_TCHAR(LGCore::SkipHold::Hint(bThumb))));
		SkipHint->SetVisibility(ESlateVisibility::Collapsed);
		SkipTrack = MakeImage(Root, TEXT("SkipTrack"), bThumb ? FLinearColor(0.01f, 0.01f, 0.012f, 0.75f) : FLinearColor(0.78f, 0.75f, 0.68f, 0.18f), FVector2D(1.f, 1.f), FVector2D::ZeroVector, bThumb ? SkipBarTouch + FVector2D(8.0, 8.0) : SkipBarKeys);
		SkipBar = MakeImage(Root, TEXT("SkipBar"), FLinearColor(1.f, 0.62f, 0.25f, 0.95f), FVector2D(1.f, 1.f), FVector2D::ZeroVector, FVector2D(0.f, bThumb ? SkipBarTouch.Y : SkipBarKeys.Y));
		for (UImage* I : { SkipTrack.Get(), SkipBar.Get() })
		{
			if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(I->Slot)) S->SetAlignment(FVector2D(0.f, 0.5f));
			I->SetVisibility(ESlateVisibility::Collapsed);
		}
		// a chapter card's art fills the screen behind the plate and the words (LGCore::Book::CardArt names it)
		CardArt = MakeImage(Root, TEXT("CardArt"), FLinearColor(1.f, 1.f, 1.f, 0.f), FVector2D(0.f, 0.f), FVector2D::ZeroVector, FVector2D(10.f, 10.f));
		if (UCanvasPanelSlot* CS = Cast<UCanvasPanelSlot>(CardArt->Slot)) { CS->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f)); CS->SetAlignment(FVector2D::ZeroVector); CS->SetOffsets(FMargin(0.f)); }
		CardArt->SetVisibility(ESlateVisibility::Collapsed);
		TitlePlate = MakeImage(Root, TEXT("TitlePlate"), FLinearColor(0.f, 0.f, 0.f, 0.f), FVector2D(0.5f, 0.42f), FVector2D(0.f, 22.f), FVector2D(4000.f, 150.f));
		TitlePlate->SetVisibility(ESlateVisibility::Collapsed);
		TitleText = MakeText(Root, TEXT("Title"), 42, FVector2D(0.5f, 0.42f), FVector2D(0.f, 0.f), FVector2D(0.5f, 0.5f));
		TitleSub = MakeText(Root, TEXT("TitleSub"), 18, FVector2D(0.5f, 0.42f), FVector2D(0.f, 48.f), FVector2D(0.5f, 0.5f));
		for (UTextBlock* T : { TitleText.Get(), TitleSub.Get() }) T->SetJustification(ETextJustify::Center);
		{
			const bool bPhoneHud = LGTouch::IsOn();
			// (made first: drawn under the word)
			DrumbackPill = MakeImage(Root, TEXT("DrumbackPill"), FLinearColor(0.25f, 0.95f, 0.45f, 0.85f), FVector2D(0.5f, 0.3f), FVector2D::ZeroVector, FVector2D(200.f, 60.f));
			{
				FSlateBrush B;
				B.DrawAs = ESlateBrushDrawType::RoundedBox;
				B.OutlineSettings.RoundingType = ESlateBrushRoundingType::HalfHeightRadius;
				B.OutlineSettings.Width = 2.f;
				B.OutlineSettings.Color = FSlateColor(FLinearColor(0.02f, 0.015f, 0.01f, 0.7f));
				B.TintColor = FSlateColor(FLinearColor::White);
				DrumbackPill->SetBrush(B);
			}
			DrumbackPill->SetVisibility(ESlateVisibility::Collapsed);
			FinisherWord = MakeText(Root, TEXT("FinisherWord"), bPhoneHud ? 64 : 48, FVector2D(0.5f, 0.3f), FVector2D(0.f, 0.f), FVector2D(0.5f, 0.5f));
			FinisherLine = MakeText(Root, TEXT("FinisherLine"), bPhoneHud ? 24 : 18, FVector2D(0.5f, 0.3f), FVector2D(0.f, bPhoneHud ? 58.f : 44.f), FVector2D(0.5f, 0.5f));
			FinisherBarBack = MakeImage(Root, TEXT("FinisherBarBack"), FLinearColor(0.f, 0.f, 0.f, 0.55f), FVector2D(0.5f, 0.3f), FVector2D(0.f, bPhoneHud ? 96.f : 74.f), FVector2D(424.f, 14.f));
			FinisherBar = MakeImage(Root, TEXT("FinisherBar"), FLinearColor(1.f, 0.42f, 0.08f, 0.95f), FVector2D(0.5f, 0.3f), FVector2D(0.f, bPhoneHud ? 96.f : 74.f), FVector2D(420.f, 10.f));
			for (UTextBlock* T : { FinisherWord.Get(), FinisherLine.Get() })
			{
				T->SetJustification(ETextJustify::Center);
				FSlateFontInfo F = T->GetFont();
				F.OutlineSettings.OutlineSize = 2;
				F.OutlineSettings.OutlineColor = FLinearColor(0.02f, 0.015f, 0.01f, 0.9f);
				T->SetFont(F);
				T->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.86f, 0.62f)));
				T->SetVisibility(ESlateVisibility::Collapsed);
			}
			FinisherBarBack->SetVisibility(ESlateVisibility::Collapsed);
			FinisherBar->SetVisibility(ESlateVisibility::Collapsed);
		}
		if (LGUE3::On())
			for (UTextBlock* T : { TitleText.Get(), TitleSub.Get() })
			{
				FSlateFontInfo F = T->GetFont();
				F.OutlineSettings.OutlineSize = 2;
				F.OutlineSettings.OutlineColor = FLinearColor(0.02f, 0.015f, 0.01f, 0.9f);
				T->SetFont(F);
				T->SetShadowOffset(FVector2D(2.f, 2.f));
				T->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.9f));
			}
	}
	return Super::RebuildWidget();
}

FString ULGHudWidget::BuildMoveList() const
{
	// the move list in the pause menu: every move with its original name, input and one line (on a phone, in its buttons)
	const bool bTouch = LGTouch::IsOn();
	FString Out = bTouch ? TEXT("MOVE LIST  (tap outside the list to go back)\n\n") : TEXT("MOVE LIST  (Esc to close)\n\n");
	for (const LGCore::MoveSpec& M : LGData::Moves().All())
		Out += FString::Printf(TEXT("%-16s %-22s %s\n"), *LGTouch::MoveInput(UTF8_TO_TCHAR(M.Input.c_str())), UTF8_TO_TCHAR(M.Name.c_str()), UTF8_TO_TCHAR(M.Line.c_str()));
	if (bTouch && LGTouch::IsSimple())
	{
		// Simple: the four buttons' words
		Out += TEXT("\nJUMP: its own button (again in the air: Ember Step, hold: Cinder Drift)   DODGE tap: roll   stick past its ring: run\n");
		Out += TEXT("DODGE hold: BLOCK, BLOCK just before a blow: Shackle Snap, blocking + rest on ATTACK / ATTACK long / FIRE: Cinder Maelstrom / Rift Brand / Pyreshard\n");
		Out += TEXT("FURY (when full): Ash Fury   PULL: Tether Pull, Seize or Chainfall an open foe, Pyre Bind a broken giant   FIRE: Ember Surge   tap a foe: pick him");
		return Out;
	}
	if (bTouch)
	{
		Out += TEXT("\nJUMP (again in the air: Ember Step, hold: Cinder Drift)   DODGE roll   stick past its ring: run\n");
		Out += TEXT("GUARD hold: Shackle Guard, GUARD just before a blow: Shackle Snap, GUARD held + LIGHT / HEAVY / FIRE: Cinder Maelstrom / Rift Brand / Pyreshard\n");
		Out += TEXT("FURY: Ash Fury   PULL: Tether Pull, Seize or Chainfall an open foe, Pyre Bind a broken giant   FIRE: Ember Surge   LOCK: lock on");
		return Out;
	}
	// (the guard powers by their keys, J / K / F; "L / H" there read as the L key, which rolls)
	Out += TEXT("\nSpace jump (again in the air: Ember Step, hold: Cinder Drift)   Shift tap / L roll   double-tap a direction: Flicker Step\n");
	Out += TEXT("Q hold: Shackle Guard, Q just before a blow: Shackle Snap, Q held + J / K / F: Cinder Maelstrom / Rift Brand / Pyreshard\n");
	Out += TEXT("R or Shift+Q: Ash Fury   E: Tether Pull, Seize or Chainfall an open foe, Pyre Bind a broken giant   F: Ember Surge   Tab: lock");
	return Out;
}

void ULGHudWidget::OpenMenu()
{
	ALGCharacter* Arin = Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Arin || !MenuPanel) return;
	bMenu = true;
	Arin->SetMenuOpen(true);
	if (bMoveList) ToggleMoveList();
	MenuPanel->SetVisibility(ESlateVisibility::HitTestInvisible);
	for (UTextBlock* T : MenuRows) T->SetVisibility(ESlateVisibility::HitTestInvisible);
	for (UTextBlock* T : { MenuTitle.Get(), MenuLine.Get(), MenuMoves.Get() }) T->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (MenuMovesPanel) MenuMovesPanel->SetVisibility(ESlateVisibility::HitTestInvisible);
	MenuMovesKey.Reset();
	LGAudio::Play(this, Arin->GetActorLocation(), { TEXT("menu_tick") }, 0.5f, 0.f);
	TickMenu();
}

void ULGHudWidget::CloseMenu()
{
	bMenu = false;
	if (ALGCharacter* Arin = Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(this, 0))) Arin->SetMenuOpen(false);
	if (!MenuPanel) return;
	MenuPanel->SetVisibility(ESlateVisibility::Collapsed);
	for (UTextBlock* T : MenuRows) T->SetVisibility(ESlateVisibility::Collapsed);
	for (UTextBlock* T : { MenuTitle.Get(), MenuLine.Get(), MenuMoves.Get() }) T->SetVisibility(ESlateVisibility::Collapsed);
	if (MenuMovesPanel) MenuMovesPanel->SetVisibility(ESlateVisibility::Collapsed);
	MenuMoveLines.Reset();
}

void ULGHudWidget::MenuStep(int32 Dir)
{
	const int32 N = ULGProgressSubsystem::Upgrades().Num();
	MenuIndex = (MenuIndex + Dir + N) % N;
	if (const APawn* P = UGameplayStatics::GetPlayerPawn(this, 0)) LGAudio::Play(this, P->GetActorLocation(), { TEXT("menu_tick") }, 0.4f, 0.5f);
	TickMenu();
}

bool ULGHudWidget::MenuBuy()
{
	ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>();
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!P || !Pawn) return false;
	const bool bOk = P->Buy(MenuIndex);
	LGAudio::Play(this, Pawn->GetActorLocation(), { bOk ? TEXT("upgrade_buy") : TEXT("denied") }, bOk ? 0.9f : 0.6f, 0.f);
	TickMenu();
	return bOk;
}

void ULGHudWidget::PlaceMenu()
{
	// (LGCore/LGStonePage.h): on touch the rows are as far apart as a thumb needs on this screen
	namespace SP = LGCore::StonePage;
	const FVector2D Screen = GetCachedGeometry().GetLocalSize();
	const bool bTouch = LGTouch::IsOn();
	MenuAt = SP::Of(MenuRows.Num(), bTouch, static_cast<float>(Screen.Y), bTouch ? LGCore::MenuLayout::UnitsPerDpFor(static_cast<float>(FMath::Min(Screen.X, Screen.Y)), ULGTouchWidget::ScreenHeightDp()) : 0.f);
	const auto Put = [](const UWidget* W, float X, float Y, float Wide = 0.f, float Tall = 0.f)
	{
		UCanvasPanelSlot* S = W ? Cast<UCanvasPanelSlot>(W->Slot) : nullptr;
		if (!S) return;
		if (!S->GetPosition().Equals(FVector2D(X, Y), 0.1)) S->SetPosition(FVector2D(X, Y));
		if (Tall > 0.f && !S->GetSize().Equals(FVector2D(Wide, Tall), 0.1)) S->SetSize(FVector2D(Wide, Tall));
	};
	Put(MenuPanel, 0.f, (MenuAt.Top + MenuAt.Foot) * 0.5f, SP::HalfW * 2.f, MenuAt.Foot - MenuAt.Top);
	Put(MenuTitle, SP::TextX, MenuAt.TitleY);
	for (int32 I = 0; I < MenuRows.Num(); ++I) Put(MenuRows[I], SP::TextX, MenuAt.RowMid(I));
	Put(MenuLine, SP::TextX, MenuAt.LineY);
	MenuLine->SetWrapTextAt(MenuAt.LineWrap);
	Put(MenuMoves, SP::MovesX, MenuAt.TitleY);
	Put(MenuMovesPanel, SP::MovesX, MenuAt.MovesY, SP::MovesW, SP::MovesH);
}

void ULGHudWidget::TickMenu()
{
	const ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>();
	if (!P || !bMenu) return;
	PlaceMenu();
	MenuTitle->SetText(FText::FromString(LGTouch::IsOn() ? FString::Printf(TEXT("THE BURNED STONE   \u00b7   %d frost-sap"), P->Sap) // (it ran into THE CINDER TETHERS on a phone)
		: FString::Printf(TEXT("THE BURNED STONE        frost-sap  %d          %s"), P->Sap, UTF8_TO_TCHAR(LGCore::Wire::StoneKeysLine(LGKeyNames::Input(), LGKeyNames::Now(this)).c_str()))));
	const TArray<FLGUpgrade>& Ups = ULGProgressSubsystem::Upgrades();
	for (int32 I = 0; I < Ups.Num() && I < MenuRows.Num(); ++I)
	{
		const FLGUpgrade& U = Ups[I];
		const int32 L = P->LevelOf(U.Id);
		const FString Why = P->WhyNot(I);
		const FString Level = U.Costs.Num() > 1 ? FString::Printf(TEXT("  %d/%d"), L, U.Costs.Num()) : FString();
		const FString State = Why == TEXT("owned") ? TEXT("owned") : Why.IsEmpty() ? FString::Printf(TEXT("%d frost-sap"), P->CostOf(I)) : Why;
		MenuRows[I]->SetText(FText::FromString(FString::Printf(TEXT("%s%s%s   %s"), I == MenuIndex ? TEXT("> ") : TEXT("   "), *U.Name, *Level, *State)));
		const FLinearColor C = I == MenuIndex ? FLinearColor(1.f, 0.86f, 0.62f) : Why.IsEmpty() ? FLinearColor(0.85f, 0.83f, 0.8f) : FLinearColor(0.5f, 0.48f, 0.46f);
		MenuRows[I]->SetColorAndOpacity(FSlateColor(C));
	}
	// the line opens with its input ("Hold L:", "E:", "Air H:"): on a phone in the buttons' names
	FString UpLine = Ups.IsValidIndex(MenuIndex) ? Ups[MenuIndex].Line : FString();
	FString Keys, Rest;
	if (LGTouch::IsOn() && UpLine.Split(TEXT(": "), &Keys, &Rest) && Keys.Len() <= 8) UpLine = LGTouch::MoveInput(Keys) + TEXT(": ") + Rest;
	MenuLine->SetText(FText::FromString(UpLine
		+ (LGTouch::IsOn() ? TEXT("\nTap an upgrade to choose it, tap it again to buy it, tap outside the panel to leave.") : TEXT(""))));
	// the moves beside it: what the picked upgrade sells first, then the combos worth knowing, each as a name over a
	// strip of how-to pills in the controls in hand
	MenuMoves->SetText(FText::FromString(TEXT("THE CINDER TETHERS")));
	RebuildMenuMoves(P);
}

void ULGHudWidget::TickEdgeFlash(const ULGProgressSubsystem* Prog)
{
	// FIRE (Flash[3]) warm orange, the FURY roar (Flash[4]) a deeper red; the stronger of the two sets the colour
	const float Fire = Prog ? Prog->Flash[3] : 0.f, Fury = Prog ? Prog->Flash[4] : 0.f;
	const float Strength = FMath::Max(Fire, Fury);
	// (lg.Fire: under half as strong: the fire in the picture is louder than its frame)
	const float Loud = !LGFlames::On() ? 0.45f : Fury > Fire ? 0.16f : 0.18f;
	EdgeAlphaNow = Strength * Loud * 3.f;
	const FLinearColor C = Fury > Fire ? FLinearColor(0.95f, 0.16f, 0.03f) : FLinearColor(1.f, 0.5f, 0.1f);
	const ESlateVisibility V = Strength > 0.01f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
	for (UImage* Strip : EdgeStrips)
	{
		if (!Strip) continue;
		if (Strip->GetVisibility() != V) Strip->SetVisibility(V);
		if (V != ESlateVisibility::Collapsed) Strip->SetColorAndOpacity(FLinearColor(C.R, C.G, C.B, Strength * Loud)); // (at 0.2 it did not read on a bright snow frame)
	}
}

void ULGHudWidget::RebuildMenuMoves(const ULGProgressSubsystem* P)
{
	if (!MenuMovesPanel || !P) return;
	namespace G = LGCore::Guides;
	const bool bPad = FSlateApplication::IsInitialized() && FSlateApplication::Get().IsGamepadAttached();
	const G::EScheme Scheme = bPad ? G::EScheme::Gamepad : LGTouch::IsOn() ? G::EScheme::Touch : G::EScheme::Keys;
	// (in the buttons of the layout in use, as the upgrade's own line is; the strip is built again when it changes)
	const bool bSimple = LGTouch::IsSimple();
	// the rows: the picked upgrade's own moves, then the base combos in order, at most 7
	const TArray<FLGUpgrade>& Ups = ULGProgressSubsystem::Upgrades();
	TArray<FString> Ids;
	if (Ups.IsValidIndex(MenuIndex)) Ids.Append(Ups[MenuIndex].Moves);
	for (const TCHAR* Base : { TEXT("L2"), TEXT("L3"), TEXT("RP"), TEXT("AR"), TEXT("H2"), TEXT("BL"), TEXT("UD") })
		if (Ids.Num() < 7) Ids.AddUnique(Base);
	FString Key = FString::Printf(TEXT("%d|%d|%d|%d"), MenuIndex, static_cast<int32>(Scheme), LGTouch::IsOn() ? 1 : 0, bSimple ? 1 : 0);
	for (const FString& Id : Ids) Key += P->IsLocked(Id) ? TEXT("L") : TEXT("o");
	if (Key == MenuMovesKey) return;
	MenuMovesKey = Key;
	MenuMovesPanel->ClearChildren();
	MenuMoveNames.Reset();
	MenuMoveLines.Reset();
	const bool bPhone = LGTouch::IsOn();
	const float RowH = 58.f; // (at 50 a strip of pills touched the next move's name, and the name its own pills: the layout gate's overlaps)
	const FLinearColor Warm(1.f, 0.84f, 0.6f), Dim(0.5f, 0.48f, 0.45f);
	int32 Row = 0;
	for (const FString& Id : Ids)
	{
		const LGCore::MoveSpec* M = LGData::Moves().Find(TCHAR_TO_UTF8(*Id));
		if (!M) continue;
		const bool bLocked = P->IsLocked(Id);
		const float Y = Row * RowH;
		UTextBlock* Name = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), *FString::Printf(TEXT("MenuMoveName%d"), Row));
		FSlateFontInfo F = Name->GetFont();
		F.Size = bPhone ? 16 : 13;
		Name->SetFont(F);
		Name->SetText(FText::FromString(FString::Printf(TEXT("%s%s"), UTF8_TO_TCHAR(M->Name.c_str()), bLocked ? TEXT("   (locked: buy it at the left)") : TEXT(""))));
		Name->SetColorAndOpacity(FSlateColor(bLocked ? Dim : Warm));
		if (UCanvasPanelSlot* S = MenuMovesPanel->AddChildToCanvas(Name)) { S->SetPosition(FVector2D(0.f, Y)); S->SetAutoSize(true); }
		MenuMoveNames.Add(Name);
		// the strip
		const G::Diagram D = G::HowDiagram(M->Input, Scheme, bSimple);
		const FString How = UTF8_TO_TCHAR(G::HowSentence(M->Input, Scheme, bSimple).c_str());
		MenuMoveLines.Add(FString::Printf(TEXT("%s | %s"), UTF8_TO_TCHAR(M->Name.c_str()), *How));
		if (Scheme == G::EScheme::Keys)
		{
			UTextBlock* T = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
			FSlateFontInfo KF = T->GetFont();
			KF.Size = 12;
			T->SetFont(KF);
			T->SetText(FText::FromString(How));
			T->SetColorAndOpacity(FSlateColor(FLinearColor(0.7f, 0.68f, 0.64f)));
			if (UCanvasPanelSlot* S = MenuMovesPanel->AddChildToCanvas(T)) { S->SetPosition(FVector2D(0.f, Y + 27.f)); S->SetAutoSize(true); }
			++Row;
			continue;
		}
		float X = 0.f;
		const float PillH = bPhone ? 26.f : 22.f;
		auto Pill = [&](const FString& Label, bool bHold, bool bAir)
		{
			UBorder* B = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
			FSlateBrush Brush;
			Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
			Brush.TintColor = FSlateColor(bLocked ? FLinearColor(0.12f, 0.12f, 0.12f, 0.7f) : bAir ? FLinearColor(0.08f, 0.16f, 0.26f, 0.85f) : FLinearColor(0.32f, 0.12f, 0.05f, 0.9f));
			Brush.OutlineSettings = FSlateBrushOutlineSettings(FSlateColor(bAir ? FLinearColor(0.6f, 0.8f, 1.f, 0.6f) : bHold ? FLinearColor(1.f, 0.6f, 0.2f, 0.98f) : FLinearColor(1.f, 0.74f, 0.46f, 0.55f)), bHold ? 2.5f : 1.2f);
			Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::HalfHeightRadius;
			B->SetBrush(Brush);
			B->SetPadding(FMargin(0.f));
			B->SetHorizontalAlignment(HAlign_Center);
			B->SetVerticalAlignment(VAlign_Center);
			UTextBlock* T = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
			FSlateFontInfo PF = T->GetFont();
			PF.Size = bPhone ? 12 : 10;
			T->SetFont(PF);
			T->SetText(FText::FromString(Label));
			T->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.93f, 0.84f)));
			B->SetContent(T);
			const float W = 24.f + (bPhone ? 8.f : 7.f) * Label.Len();
			if (UCanvasPanelSlot* S = MenuMovesPanel->AddChildToCanvas(B)) { S->SetPosition(FVector2D(X, Y + 26.f)); S->SetSize(FVector2D(W, PillH)); }
			X += W + 6.f;
		};
		auto Word = [&](const FString& Label)
		{
			UTextBlock* T = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
			FSlateFontInfo WF = T->GetFont();
			WF.Size = bPhone ? 12 : 10;
			T->SetFont(WF);
			T->SetText(FText::FromString(Label));
			T->SetColorAndOpacity(FSlateColor(FLinearColor(0.7f, 0.68f, 0.64f)));
			if (UCanvasPanelSlot* S = MenuMovesPanel->AddChildToCanvas(T)) { S->SetPosition(FVector2D(X, Y + 28.f)); S->SetAutoSize(true); }
			X += 10.f * Label.Len() + 6.f;
		};
		for (const G::Glyph& Gl : D.Steps)
		{
			const FString Label = UTF8_TO_TCHAR(Gl.Label.c_str());
			switch (Gl.Kind)
			{
			case G::EGlyph::Button: Pill(FString::Printf(TEXT("%s%s"), Gl.Mark == G::EMark::Hold || Gl.Mark == G::EMark::HoldLong ? TEXT("hold ") : Gl.Mark == G::EMark::Rest || Gl.Mark == G::EMark::RestLong ? TEXT("rest ") : TEXT(""), *Label), Gl.Mark != G::EMark::Tap, false); break;
			case G::EGlyph::Air: Pill(TEXT("in the air"), false, true); break;
			case G::EGlyph::Then: Word(TEXT("then")); break;
			default: Word(TEXT("+")); break;
			}
		}
		if (!D.Note.empty()) Word(UTF8_TO_TCHAR(D.Note.c_str()));
		++Row;
	}
}

// the mandir: the objective's line is never over a murti; while one stands in its own place it has a second, low: over the USE button
// it names, on a phone, else where a prompt stands (LGCore::Mandir::FLinePlace)
// 1.0.50, pages-8: the prompt's height over the bottom, clear of the buttons as they are placed now (LGCore::PlayWords::PromptY);
// asked again when its words, the screen or the boss's bar change, and twice a second: the player may have moved a button
float ULGHudWidget::PromptPlace(bool bBossBar, const FVector2D& Canvas)
{
	const FString Words = Prompt->GetText().ToString();
	if (--PromptAsk >= 0 && bBossBar == bPromptBoss && Canvas.Equals(PromptCanvas, 0.5) && Words == PromptWords) return PromptAt;
	PromptAsk = 30;
	bPromptBoss = bBossBar;
	PromptCanvas = Canvas;
	if (Words != PromptWords) { PromptWords = Words; Prompt->ForceLayoutPrepass(); }
	std::vector<LGCore::PlayWords::Disc> Discs;
	const ALGHUD* Own = GetOwningPlayer() ? Cast<ALGHUD>(GetOwningPlayer()->GetHUD()) : nullptr;
	if (const ULGTouchWidget* Tw = Own && LGTouch::IsOn() ? Own->GetTouch() : nullptr) Tw->PlacedDiscs(Discs);
	const FVector2D Sz = Prompt->GetDesiredSize();
	PromptAt = LGCore::PlayWords::PromptY(LGTouch::IsOn(), bBossBar, static_cast<float>(Canvas.X), static_cast<float>(Canvas.Y), static_cast<float>(Sz.X), static_cast<float>(Sz.Y), Discs);
	return PromptAt;
}

// pages-8, a touch screen: the boss's bar past the powers' line on a narrow canvas, his name under it, clear of every
// button and of Arin's own bars (LGCore::PlayWords). The line is taken at its widest so far: it shortens while a power cools
// down, and the bar must not move with it
void ULGHudWidget::PlaceBoss(const FVector2D& Canvas, bool bPowers)
{
	if (bPowers) PowersWidest = FMath::Max(PowersWidest, static_cast<float>(PowerText->GetDesiredSize().X));
	const float W = static_cast<float>(Canvas.X), Shift = LGCore::PlayWords::BossBarShift(W, bPowers ? 48.f + PowersWidest + 12.f : 0.f);
	const auto Put = [](UWidget* Wd, const FVector2D& At) { if (UCanvasPanelSlot* S = Wd ? Cast<UCanvasPanelSlot>(Wd->Slot) : nullptr) if (!S->GetPosition().Equals(At, 0.5)) S->SetPosition(At); };
	for (UWidget* Wd : { (UWidget*)BossFrame.Get(), (UWidget*)BossTrailBar.Get(), (UWidget*)BossBar.Get() })
		if (const UCanvasPanelSlot* S = Wd ? Cast<UCanvasPanelSlot>(Wd->Slot) : nullptr) Put(Wd, FVector2D(Shift, S->GetPosition().Y));
	const UCanvasPanelSlot* Hs = Cast<UCanvasPanelSlot>(HealthBar->Slot);
	const UCanvasPanelSlot* Fs = Cast<UCanvasPanelSlot>(FuryBar->Slot);
	const float Own = static_cast<float>(FMath::Max(Hs ? Hs->GetSize().X : 0.0, Fs ? Fs->GetSize().X : 0.0));
	Put(BossName, FVector2D(LGCore::PlayWords::BossNameX(W, Own, static_cast<float>(BossName->GetDesiredSize().X), Shift), LGCore::PlayWords::BossNameTop));
}

void ULGHudWidget::PlaceObjective(const FVector2D& Screen, const ULGMandir* Md, bool bPromptUp, float Dt)
{
	using LGCore::Mandir::ELineAt;
	UCanvasPanelSlot* S = Objective ? Cast<UCanvasPanelSlot>(Objective->Slot) : nullptr;
	if (!S || Screen.X < 2.f || Screen.Y < 2.f) return;
	FVector2D Anchor = FVector2D::ZeroVector, Align = FVector2D::ZeroVector, Pos(LGTouch::IsOn() ? 110.f : 48.f, 40.f);
	if (!Md || Objective->GetText().IsEmptyOrWhitespace()) LineAt = LGCore::Mandir::FLinePlace();
	else
	{
		const APlayerController* PC = GetOwningPlayer();
		// (measured when its words change, not every frame)
		if (const FString Words = Objective->GetText().ToString(); Words != LineMeasured || Objective->GetDesiredSize().X < 1.f) { LineMeasured = Words; Objective->ForceLayoutPrepass(); }
		const FVector2D Size = Objective->GetDesiredSize(), Room(12.f, 8.f);        // (its plate's margin)
		// a murti within the line's plate, its top left corner here (units)
		auto Murti = [&](const FVector2D& At) { return Md->MurtiCovers(PC, FBox2D((At - Room) / Screen, (At + Size + Room) / Screen)); };
		LGCore::Mandir::FLinePlace::FSeen Seen;
		Seen.bTopHis = Murti(Pos);
		FVector2D Use, UsePos = Pos;
		float UseR = 0.f;
		bool bLeft = false;
		if (Seen.bTopHis || LineAt.At != ELineAt::Top)
		{
			const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
			if (const ULGTouchWidget* Touch = Hud ? Hud->GetTouch() : nullptr; Touch && Touch->UseButton(Use, UseR))
			{
				// (over the disc, from its outer rim inward)
				bLeft = Use.X < Screen.X * 0.5f;
				UsePos = FVector2D(bLeft ? Use.X - UseR : Use.X + UseR, Use.Y - UseR - 22.f);
				const FVector2D From = UsePos - FVector2D(bLeft ? 0.f : Size.X, Size.Y);
				Seen.bUse = Touch->ClearBesideUse(FBox2D(From - Room, From + Size + Room)) && From.Y > 110.f;
				Seen.bUseHis = Seen.bUse && Murti(From);
			}
			Seen.bLowTaken = bPromptUp;
			Seen.bLowHis = Murti(FVector2D((Screen.X - Size.X) * 0.5f, Screen.Y - 120.f - Size.Y));
		}
		switch (LineAt.Step(Dt, Seen))
		{
		case ELineAt::Top: break;
		case ELineAt::OverUse: Align = FVector2D(bLeft ? 0.f : 1.f, 1.f); Pos = UsePos; break;
		case ELineAt::Low: Anchor = FVector2D(0.5f, 1.f); Align = FVector2D(0.5f, 1.f); Pos = FVector2D(0.f, -120.f); break;
		case ELineAt::Nowhere: Objective->SetText(FText::GetEmpty()); break;
		}
	}
	if (S->GetAlignment() != Align || S->GetAnchors().Minimum != Anchor)
	{
		S->SetAnchors(FAnchors(Anchor.X, Anchor.Y));
		S->SetAlignment(Align);
		Objective->SetJustification(Align.X > 0.75f ? ETextJustify::Right : Align.X > 0.25f ? ETextJustify::Center : ETextJustify::Left);
	}
	if (!S->GetPosition().Equals(Pos, 0.5f)) S->SetPosition(Pos);
}

void ULGHudWidget::ToggleMoveList()
{
	bMoveList = !bMoveList;
	if (!MoveList) return;
	MoveList->SetText(FText::FromString(BuildMoveList()));
	MoveList->SetVisibility(bMoveList ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

void ULGHudWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	const ALGCharacter* Arin = Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Arin || !HealthBar) return;
	// (the language, asked a few times a second: every text of the screen goes by it, PutHindi)
	if (--ScreenHindiAsk < 0) { ScreenHindiAsk = 10; bScreenHindi = SubtitlesInHindi(this); }
	const ULGProgressSubsystem* Prog = GetWorld()->GetSubsystem<ULGProgressSubsystem>();
	const float MaxHp = Arin->GetHealth()->GetMaxHealth(), FuryMax = Prog ? Prog->FuryMax() : 100.f;
	HealthBar->SetPercent(Arin->GetHealth()->GetFraction());
	// v2: the Warden's finisher prompt, over the clash between the two of them: what the hand does, big (TAP FAST,
	// SWIPE, HOLD, TAP), the beat under it (RESIST · Hold his hammer off), and a short bar: the window running out, or
	// for RESIST and RIP the meter filling
	if (FinisherWord)
	{
		FString Input, Action, Line;
		float Left = 0.f, Fill = -1.f;
		FVector Anchor = FVector::ZeroVector;
		const ALGEnemy* Fin = Arin->GetFinisherFoe();
		bool bOn = Fin && Fin->FinisherView(Input, Action, Line, Left, Fill, Anchor);
		// the Drumback's prompts in the same place (its words already the hand's: a phone's or a keyboard's)
		FString DbHand;
		if (!bOn)
			if (const ALGDrumback* Db = ALGDrumback::Find(GetWorld())) bOn = Db->PromptView(DbHand, Action, Line, Left, Fill, Anchor, LGTouch::IsOn());
		const ESlateVisibility V = bOn ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
		for (UWidget* W : { (UWidget*)FinisherWord.Get(), (UWidget*)FinisherLine.Get(), (UWidget*)FinisherBarBack.Get(), (UWidget*)FinisherBar.Get() }) if (W && W->GetVisibility() != V) W->SetVisibility(V);
		// v3: the scene's own: only the hand's word and its bar, at the hands (no beat line)
		if (bOn && Arin->IsFinisherScene() && FinisherLine && FinisherLine->GetVisibility() != ESlateVisibility::Collapsed) FinisherLine->SetVisibility(ESlateVisibility::Collapsed);
		if (bOn)
		{
			const bool bPhone = LGTouch::IsOn();
			// the words the hands use: a phone taps, holds and swipes; a keyboard or a pad names its buttons
			const FString Hand = !DbHand.IsEmpty() ? DbHand : Input == TEXT("SWIPE") ? (bPhone ? TEXT("SWIPE") : TEXT("DODGE")) : Input == TEXT("HOLD") ? (bPhone ? TEXT("HOLD") : TEXT("HOLD ATTACK")) : Input == TEXT("TAP FAST") ? (bPhone ? TEXT("TAP FAST") : TEXT("ATTACK FAST")) : (bPhone ? TEXT("TAP") : TEXT("ATTACK"));
			FinisherWord->SetText(FText::FromString(Hand));
			FinisherLine->SetText(FText::FromString(FString::Printf(TEXT("%s  \u00B7  %s"), *Action, *Line)));
			// where the clash is on screen (kept inside the middle of the screen, clear of the thumbs and the bars)
			FVector2D At(0.f, 0.f);
			bool bAt = false;
			if (APlayerController* PC = GetOwningPlayer()) bAt = UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(PC, Anchor, At, false);
			const FVector2D View = UWidgetLayoutLibrary::GetViewportSize(this) / FMath::Max(0.1f, UWidgetLayoutLibrary::GetViewportScale(this));
			if (!bAt || View.X < 10.f) At = FVector2D(View.X * 0.5f, View.Y * 0.3f);
			At.X = FMath::Clamp(At.X, View.X * 0.3f, View.X * 0.7f);
			At.Y = FMath::Clamp(At.Y, View.Y * 0.18f, View.Y * 0.5f);
			// one under the other by their own heights at the most they pulse to: the word (its pill round it), the beat's line,
			// the bar. (at fixed steps a phone's word, and any pill round it, lay over the line under it)
			const float WordMost = 1.25f * (!DbHand.IsEmpty() && bPhone ? 0.62f : 1.f), LineScale = !DbHand.IsEmpty() ? 1.25f : 1.f;
			const float WordHalf = FMath::Max(12.f, 0.5f * FinisherWord->GetDesiredSize().Y * WordMost) + (DbHand.IsEmpty() ? 0.f : 7.f);
			const float LineHalf = FinisherLine->GetVisibility() == ESlateVisibility::Collapsed ? 0.f : 0.5f * FinisherLine->GetDesiredSize().Y * LineScale;
			const float LineY = WordHalf + 6.f + LineHalf, BarY = LineY + LineHalf + 12.f;
			auto Place = [&At](UWidget* W, float Dy)
			{
				if (UCanvasPanelSlot* S = W ? Cast<UCanvasPanelSlot>(W->Slot) : nullptr)
				{
					if (S->GetAnchors().Minimum != FVector2D::ZeroVector) S->SetAnchors(FAnchors(0.f, 0.f));
					S->SetPosition(FVector2D(At.X, At.Y + Dy));
				}
			};
			Place(FinisherWord, 0.f);
			Place(FinisherLine, LineY);
			Place(FinisherBarBack, BarY);
			Place(FinisherBar, BarY);
			// the bar: a meter to fill (RESIST, RIP) in ember, else the window left, turning red in its last third
			const float Share = Fill >= 0.f ? Fill : Left;
			// under the Drumback's pill, which sits on its target in the world, the 420-wide window bar read as a line
			// drawn across the fight; there it is the pill's own width
			const float BarW = !DbHand.IsEmpty() ? 180.f : 420.f;
			if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(FinisherBarBack->Slot)) S->SetSize(FVector2D(BarW + 4.f, 14.f));
			if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(FinisherBar->Slot)) S->SetSize(FVector2D(FMath::Max(2.f, BarW * Share), 10.f));
			FinisherBar->SetColorAndOpacity(Fill >= 0.f ? FLinearColor(1.f, 0.72f, 0.2f, 0.95f) : Left < 0.33f ? FLinearColor(1.f, 0.15f, 0.08f, 0.95f) : FLinearColor(1.f, 0.42f, 0.08f, 0.95f));
			// (RESIST beats with the taps; the rest pulse)
			const float Pulse = 0.8f + 0.2f * FMath::Sin(GetWorld()->GetRealTimeSeconds() * (Input == TEXT("TAP FAST") ? 18.f : 10.f));
			// (the Drumback on a phone: the lit button carries the prompt, as the concept film draws it; its word stays
			// small at the mark, the ring or the drummer)
			const float WordScale = (Pulse + 0.25f) * (!DbHand.IsEmpty() && bPhone ? 0.62f : 1.f);
			FinisherWord->SetRenderScale(FVector2D(WordScale));
			// the Drumback's line under its pill, "Hook the ring · its harness", read 9 px high at 960 wide: a quarter
			// larger while it runs
			FinisherLine->SetRenderScale(FVector2D(LineScale));
			// v2: the Drumback's pill in the prompt's colour behind its word (PULL ×N counts down on it)
			const FLinearColor PillColor = DbHand == TEXT("PULL") ? FLinearColor(0.3f, 0.65f, 1.f)
				: DbHand == TEXT("DODGE") ? FLinearColor(0.3f, 0.9f, 0.4f) : FLinearColor(1.f, 0.72f, 0.2f);
			const ALGDrumback* DbPill = !DbHand.IsEmpty() ? ALGDrumback::Find(GetWorld()) : nullptr;
			if (DrumbackPill && DbPill)
			{
				const FVector2D Word = FinisherWord->GetDesiredSize() * WordScale;
				Place(DrumbackPill, 0.f);
				if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(DrumbackPill->Slot)) S->SetSize(FVector2D(FMath::Max(Word.X, 40.f) + 44.f, FMath::Max(Word.Y, 24.f) + 14.f));
				const FLinearColor Pill(PillColor.R * 0.8f, PillColor.G * 0.8f, PillColor.B * 0.8f, 0.88f);
				DrumbackPill->SetColorAndOpacity(Pill);
				if (DrumbackPill->GetVisibility() != ESlateVisibility::HitTestInvisible) DrumbackPill->SetVisibility(ESlateVisibility::HitTestInvisible);
				// white on ATTACK's pale grey and STEER's sand pill barely read: a light pill has a dark word
				const float Luma = 0.2126f * Pill.R + 0.7152f * Pill.G + 0.0722f * Pill.B;
				FinisherWord->SetColorAndOpacity(FSlateColor(Luma > 0.62f ? FLinearColor(0.07f, 0.05f, 0.03f) : FLinearColor::White));
			}
			else if (DrumbackPill && DrumbackPill->GetVisibility() != ESlateVisibility::Collapsed)
			{
				DrumbackPill->SetVisibility(ESlateVisibility::Collapsed);
				FinisherWord->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.86f, 0.62f)));
			}
		}
		else if (DrumbackPill && DrumbackPill->GetVisibility() != ESlateVisibility::Collapsed)
		{
			DrumbackPill->SetVisibility(ESlateVisibility::Collapsed);
			FinisherWord->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.86f, 0.62f)));
		}
	}
	StaminaBar->SetPercent(Arin->GetStamina() / 100.f);
	const ULGComboComponent* Combo = Arin->GetCombo();
	FuryBar->SetPercent(Combo->GetFury() / FuryMax);
	if (PowerText)
	{
		// ("BLOCK + ATTACK ready  ATTACK held ready  FIRE ready" is cryptic noise): on a phone the guard
		// powers' line shows only while the tutorial teaches; the buttons themselves show what is ready (FIRE lit, FURY's ring)
		const ULGTutorialSubsystem* Tut = GetWorld()->GetSubsystem<ULGTutorialSubsystem>();
		const bool bShowPowers = Arin->HasFire() && (!LGTouch::IsOn() || (Tut && Tut->IsTeaching()));
		PowerText->SetVisibility(bShowPowers ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (bShowPowers)
		{
			// (the keys as they are bound, "Q+J  Q+K  Q+F"; the line named the move list's letters, and L is the roll)
			const LGCore::Wire::KeyNames Names = LGTouch::IsOn() ? LGCore::Wire::KeyNames() : LGKeyNames::Now(this);
			// on a phone the three guard powers read "GUARD + LIGHT ready   HEAVY 4 s   FIRE ready" (the
			// three "GUARD+" labels ran into the boss bar), at the keyboard line's width
			static const TCHAR* TouchKeys[3] = { TEXT("GUARD + LIGHT"), TEXT("HEAVY"), TEXT("FIRE") };
			// (Simple: BLOCK, then the thumb resting on ATTACK, held on ATTACK, or on FIRE)
			static const TCHAR* SimpleKeys[3] = { TEXT("BLOCK + ATTACK"), TEXT("ATTACK held"), TEXT("FIRE") };
			const bool bTouch = LGTouch::IsOn();
			const TCHAR* const* Phone = LGTouch::IsSimple() ? SimpleKeys : TouchKeys;
			FString T;
			for (int32 I = 0; I < 3; ++I)
			{
				const float C = Combo->GetPowerCooldown(I);
				const FString State = C > 0.f ? FString::Printf(TEXT("%.0f s"), FMath::CeilToFloat(C)) : FString(TEXT("ready"));
				T += bTouch ? FString::Printf(TEXT("%s %s   "), Phone[I], *State) : FString::Printf(TEXT("%s %s     "), UTF8_TO_TCHAR(LGCore::Wire::PowerKey(I, Names).c_str()), *State);
			}
			PowerText->SetText(FText::FromString(T));
			PowerText->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.72f, 0.4f, 0.9f)));
		}
	}
	// a segment lengthens its bar; a change flashes it brighter for a moment
	if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(HealthBar->Slot)) S->SetSize(FVector2D(300.f * MaxHp / 100.f, 7.f));
	if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(FuryBar->Slot)) S->SetSize(FVector2D(240.f * FuryMax / 100.f, 5.f));
	TickEdgeFlash(Prog);
	if (Prog)
	{
		HealthBar->SetFillColorAndOpacity(FMath::Lerp(FLinearColor(1.f, 0.6f, 0.2f, 0.95f), FLinearColor(1.f, 0.92f, 0.7f, 1.f), Prog->Flash[0]));
		SapText->SetText(FText::AsNumber(Prog->Sap));
		SapText->SetRenderScale(FVector2D(1.f + 0.3f * Prog->Flash[2]));
		for (int32 I = 0; I < Pips.Num(); ++I)
		{
			const bool bHealth = I < 3;
			const bool bHave = (I % 3) < Prog->Fragments[bHealth ? 1 : 2];
			const FLinearColor C = bHealth ? ULGProgressSubsystem::Amber : ULGProgressSubsystem::Ember;
			Pips[I]->SetColorAndOpacity(bHave ? C : FLinearColor(C.R, C.G, C.B, 0.22f));
		}
		// (the mandir: no words over a murti; a toast that would stand over one waits unseen)
		const ALGGameMode* M0 = GetWorld()->GetAuthGameMode<ALGGameMode>();
		const ULGMandir* Mandir0 = M0 ? M0->FindMandir() : nullptr;
		const bool bToastsOff = Mandir0 && Mandir0->MurtiCovers(GetOwningPlayer(), FBox2D(FVector2D(0.22f, 0.06f), FVector2D(0.78f, 0.30f)));
		// (part 12: FURY's rule and "The shield splits" make room while somebody speaks: the cry of the man under the boat)
		const ALGChapterDirector* Tells = M0 ? M0->GetDirector() : nullptr;
		const bool bSpoken = Tells && Tells->GetSea() && Tells->CurrentLine();
		TArray<int32, TInlineAllocator<4>> Shown;
		for (int32 I = 0; I < Prog->Toasts.Num() && !bToastsOff; ++I)
			if (!bSpoken || !LGCore::ToastYields(TCHAR_TO_UTF8(*Prog->Toasts[I].Text))) Shown.Add(I);
		for (int32 I = 0; I < ToastTexts.Num(); ++I)
		{
			UTextBlock* T = ToastTexts[I];
			if (!Shown.IsValidIndex(I)) { T->SetVisibility(ESlateVisibility::Collapsed); continue; }
			const ULGProgressSubsystem::FToast& Toast = Prog->Toasts[Shown[I]];
			const float Age = Toast.Total - Toast.Left;
			const float Alpha = FMath::Min(FMath::Min(1.f, Age * 5.f), FMath::Min(1.f, Toast.Left * 2.f));
			T->SetVisibility(ESlateVisibility::HitTestInvisible);
			// a spoken line on a message (the lanterns of part 2's dawn) in Hindi when the subtitles are
			FString Spoken;
			TSharedPtr<const FCompositeFont> Face = Toast.Voice.IsEmpty() ? nullptr : HindiLine(this, Toast.Voice, Spoken);
			if (!Face && bScreenHindi) Face = ScreenWords(Toast.Text, Spoken); // a notice nobody speaks
			else if (Face)
			{
				const FString* Name = HindiSubs().Speakers.Find(UTF8_TO_TCHAR(LGCore::ToastSpeaker(TCHAR_TO_UTF8(*Toast.Text)).c_str()));
				Spoken = UTF8_TO_TCHAR(LGCore::ToastSpoken(Name ? TCHAR_TO_UTF8(**Name) : "", TCHAR_TO_UTF8(*Spoken)).c_str());
			}
			if (Face.IsValid() != T->GetFont().CompositeFont.IsValid())
			{
				if (Face) ToastLatinFont = T->GetFont();
				T->SetFont(Face ? FSlateFontInfo(Face, ToastLatinFont.Size, NAME_None, ToastLatinFont.OutlineSettings) : ToastLatinFont);
			}
			T->SetText(FText::FromString(Face ? Spoken : LGTouch::Words(Toast.Text)));
			// (the deep ember red read as black text on a dark sky under its outline: every hint 35%
			// of the way to white, its hue kept)
			const FLinearColor TC = FMath::Lerp(Toast.Color, FLinearColor::White, 0.35f);
			// (it fades as a whole. By its colour's alpha only the letters went, and their black outline stood there as a scribble)
			T->SetColorAndOpacity(FSlateColor(FLinearColor(TC.R, TC.G, TC.B)));
			T->SetRenderOpacity(Alpha);
		}
		if (bMenu) TickMenu();
	}
	// the meter pulses when full
	const float Pulse = Combo->GetFury() >= 100.f && !Combo->IsFuryActive() ? 0.6f + 0.4f * static_cast<float>(FMath::Sin(GetWorld()->GetRealTimeSeconds() * 6.0)) : 1.f;
	FuryBar->SetRenderOpacity(Pulse);
	if (Prog) FuryBar->SetFillColorAndOpacity(FMath::Lerp(FLinearColor(0.95f, 0.16f, 0.05f, 0.95f), FLinearColor(1.f, 0.6f, 0.3f, 1.f), Prog->Flash[1]));

	const int32 Count = Combo->GetComboCount();
	if (Count > LastCombo) ComboPop = 1.f;
	LastCombo = Count;
	ComboPop = FMath::Max(0.f, ComboPop - InDeltaTime * 5.f);
	ComboText->SetText(Count >= 2 ? FText::AsNumber(Count) : FText::GetEmpty());
	ComboText->SetRenderScale(FVector2D(1.f + 0.25f * ComboPop));
	MoveText->SetText(Combo->IsAttacking() ? FText::FromString(UTF8_TO_TCHAR(Combo->GetCurrentMove()->Name.c_str())) : FText::GetEmpty());
	// Simple controls (spec 3.1, 7): the combo readout 70 units higher, clear of the context button, and at the
	// left edge when the buttons are on the left
	if (LGTouch::IsOn())
	{
		const ALGHUD* OwnHud = GetOwningPlayer() ? Cast<ALGHUD>(GetOwningPlayer()->GetHUD()) : nullptr;
		const ULGTouchWidget* TW = OwnHud ? OwnHud->GetTouch() : nullptr;
		const int32 Mode = !TW || !TW->IsSimpleLayout() ? 0 : TW->GetLayout().bMirror ? 2 : 1;
		// (lg.PlayWords: they end beside PULL, not under it; asked twice a second, the player may have moved it)
		if (--ReadoutAsk < 0 || Mode != ReadoutMode)
		{
			ReadoutAsk = 30;
			ReadoutEnds = Mode != 0 && CVarPlayWords.GetValueOnGameThread() != 0 ? LGCore::PlayWords::NameEnds(TW->GetLayout(), TW->SafeWide()) : LGCore::PlayWords::NameEdge;
		}
		if (Mode != ReadoutMode || ReadoutEnds != ReadoutAt)
		{
			ReadoutMode = Mode;
			ReadoutAt = ReadoutEnds;
			const float Side = Mode == 2 ? 0.f : 1.f;
			const float Up = Mode == 0 ? 0.f : 70.f;
			const TPair<UTextBlock*, float> Rows[] = { { ComboText.Get(), -120.f }, { MoveText.Get(), -64.f } };
			for (const TPair<UTextBlock*, float>& R : Rows)
				if (UCanvasPanelSlot* S = R.Key ? Cast<UCanvasPanelSlot>(R.Key->Slot) : nullptr)
				{
					S->SetAnchors(FAnchors(Side, 0.5f));
					S->SetAlignment(FVector2D(Side, 0.5f));
					S->SetPosition(FVector2D(Mode == 2 ? ReadoutAt : -ReadoutAt, R.Value - Up));
					R.Key->SetJustification(Mode == 2 ? ETextJustify::Left : ETextJustify::Right);
				}
		}
	}

	float Cine = 0.f;
	if (const ALGGameMode* Mode = GetWorld()->GetAuthGameMode<ALGGameMode>())
	{
		TickObjectiveArrow(Arin, Mode);
		// the plates follow their text
		if (!PutHindi(Objective, Mode->GetObjective().ToString(), ObjectiveLatinFont))
			Objective->SetText(LGTouch::IsOn() ? FText::FromString(LGTouch::Words(Mode->GetObjective().ToString())) : Mode->GetObjective());
		// the phone: no key in the prompt ("E · Speak to Father" reads "Speak to Father"; the USE button lights)
		// round 16: and a key at the end of the line ("Enter the kiln · E", "Swing · E") names the phone's button
		// (on the Drumback's back every button is the beast's: no swing, seize or use prompt from the ground under it)
		const ALGDrumback* DbHold = ALGDrumback::Find(GetWorld());
		// (nor "Seize" beside a button being taught: one order at a time; the button itself still does it)
		const ULGTutorialSubsystem* Teach = GetWorld()->GetSubsystem<ULGTutorialSubsystem>();
		const FText PromptText = (DbHold && DbHold->HoldsArin()) || (Teach && Teach->QuietsStory()) ? FText::GetEmpty() : Mode->GetPrompt();
		if (PutHindi(Prompt, PromptText.ToString(), PromptLatinFont)) {}
		else if (LGTouch::IsOn())
		{
			const FString P = PromptText.ToString();
			Prompt->SetText(FText::FromString(LGTouch::Words(P.StartsWith(TEXT("E · ")) ? P.RightChop(4) : P)));
		}
		else Prompt->SetText(PromptText);
		PlaceObjective(MyGeometry.GetLocalSize(), Mode->FindMandir(), !PromptText.IsEmptyOrWhitespace(), InDeltaTime);
		// the story layer
		const ALGChapterDirector* D = Mode->GetDirector();
		Cine = D ? D->CinemaBars() : 0.f;
		// (LGWaitStory.h): the first play's loading card is a scene too: the narrator's words at the foot, nothing of play
		if (OnWaitStory()) Cine = 1.f;
		// (a two- or three-line line spilled out of the bottom bar onto the picture: the bars grow to hold it)
		const float SubH = Subtitle && Subtitle->GetVisibility() != ESlateVisibility::Collapsed ? static_cast<float>(Subtitle->GetDesiredSize().Y) + 52.f : 0.f;
		// (No bars on a phone: on its short wide screen they took 184 of 788 rows and cut a tall foe's head and feet off.
		// The line keeps its own plate at the bottom)
		const float BarH = LGTouch::IsOn() ? 0.f : FMath::Max(92.f, SubH) * Cine;
		// (the letterbox stopped short of the right edge on a 20:9 phone): the bars stretch across
		// the whole width by their anchors, whatever the screen's width or a notch's inset
		if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(BarTop->Slot)) { S->SetAnchors(FAnchors(0.f, 0.f, 1.f, 0.f)); S->SetAlignment(FVector2D(0.f, 0.f)); S->SetOffsets(FMargin(-200.f, 0.f, -200.f, BarH)); }
		if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(BarBottom->Slot)) { S->SetAnchors(FAnchors(0.f, 1.f, 1.f, 1.f)); S->SetAlignment(FVector2D(0.f, 1.f)); S->SetOffsets(FMargin(-200.f, 0.f, -200.f, BarH)); }
		TickSkipHint(Arin, Cine);
		const FLGLine* Line = D ? D->CurrentLine() : nullptr;
		const ULGSaveSubsystem* Save = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
		const bool bSubs = !Save || !Save->GetSettings() || Save->GetSettings()->bSubtitles;
		// (lg.LessonPace): no line of the story over a button being taught in play; its voice is heard
		const ULGTutorialSubsystem* Lessons = GetWorld()->GetSubsystem<ULGTutorialSubsystem>();
		const bool bQuiet = Cine <= 0.5f && Lessons && Lessons->QuietsStory();
		Subtitle->SetVisibility(Line && bSubs && !bQuiet ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		// a line spoken in play stands above the bars at the
		// bottom left and above a boss's name and the prompt; in a scene it stays in the bottom letterbox bar
		// (Edrun's line drawn mid-screen over Arin): on a phone a line spoken in play stands at the top
		// centre under the foe's name, on its plate; in a scene it is in the bottom bar
		// 1.0.50, pages-8 (4:3 iPads, an almost square phone): under the task's last row where the line reaches over a task
		// of two rows or more (LGCore::PlayWords::LineY); the toasts below follow it
		float LineTopNow = LGCore::PlayWords::LineTop;
		if (Cine <= 0.5f && LGTouch::IsOn() && Objective && Objective->GetVisibility() != ESlateVisibility::Collapsed && !Objective->GetText().IsEmptyOrWhitespace())
			if (const UCanvasPanelSlot* OS = Cast<UCanvasPanelSlot>(Objective->Slot); OS && OS->GetAnchors().Minimum.IsNearlyZero() && OS->GetAlignment().IsNearlyZero())
			{
				const float CanvasW = static_cast<float>(MyGeometry.GetLocalSize().X);
				const float Wrap = CVarPlayWords.GetValueOnGameThread() != 0 ? LGCore::PlayWords::LineWrap(CanvasW) : LGCore::PlayWords::LineNarrow;
				LineTopNow = LGCore::PlayWords::LineY(CanvasW, Wrap, static_cast<float>(OS->GetPosition().Y), static_cast<float>(Objective->GetDesiredSize().Y), Objective->GetFont().Size * 4.f / 3.f * 1.25f);
			}
		if (UCanvasPanelSlot* SS = Cast<UCanvasPanelSlot>(Subtitle->Slot))
		{
			const bool bTop = Cine <= 0.5f && LGTouch::IsOn();
			const FVector2D Anc(0.5f, bTop ? 0.f : 1.f);
			if (SS->GetAnchors().Minimum != Anc) { SS->SetAnchors(FAnchors(Anc.X, Anc.Y)); SS->SetAlignment(Anc); }
			SS->SetPosition(FVector2D(0.f, bTop ? LineTopNow : Cine > 0.5f ? -38.f : (BossShown > 0.02f ? -204.f : -150.f)));
		}
		// (in play on a phone narrow enough to pass between the stick and the buttons)
		// 1.0.50 (lg.PlayWords): they are under it. As wide as the task at the left leaves: two lines, not four
		// (and 40 inside both edges of an almost square screen, 1120 to 1230 units wide)
		Subtitle->SetWrapTextAt(Cine > 0.5f || !LGTouch::IsOn() ? FMath::Min(1150.f, FMath::Max(400.f, static_cast<float>(MyGeometry.GetLocalSize().X) - 80.f)) : CVarPlayWords.GetValueOnGameThread() != 0 ? LGCore::PlayWords::LineWrap(static_cast<float>(MyGeometry.GetLocalSize().X)) : 520.f);
		if (Line)
		{
			// (the stretch): a line in Hindi, in the Mukta face, when the player chose it, on a Hindi device or with lg.SubtitleLang hi;
			// a line the file does not have stays in English (and in the Latin face)
			const FString* HiWords = nullptr;
			const FString* HiName = nullptr;
			if (SubtitlesInHindi(this))
			{
				const FHindiSubs& Hs = HindiSubs();
				if (Hs.Face.IsValid())
				{
					HiWords = Line->Voice.IsEmpty() ? nullptr : Hs.Voices.Find(Line->Voice);
					if (!HiWords) HiWords = Hs.Texts.Find(Line->Text);
					HiName = Hs.Speakers.Find(Line->Speaker);
				}
			}
			if ((HiWords != nullptr) != bSubtitleHindi)
			{
				if (!bSubtitleHindi) SubtitleLatinFont = Subtitle->GetFont();
				bSubtitleHindi = HiWords != nullptr;
				Subtitle->SetFont(bSubtitleHindi ? FSlateFontInfo(HindiSubs().Face, SubtitleLatinFont.Size, NAME_None, SubtitleLatinFont.OutlineSettings) : SubtitleLatinFont);
			}
			const std::string Drawn = HiWords ? LGCore::SubtitleLine(TCHAR_TO_UTF8(HiName ? **HiName : *Line->Speaker), TCHAR_TO_UTF8(**HiWords))
				: LGCore::SubtitleLine(TCHAR_TO_UTF8(*Line->Speaker), TCHAR_TO_UTF8(*Line->Text));
			Subtitle->SetText(FText::FromString(UTF8_TO_TCHAR(Drawn.c_str())));
		}
		// the toasts stand under a line spoken at the top of a phone's screen (LGCore::ToastY), back on their own
		// rows when it is gone (a slot is touched only when its row moved)
		{
			const bool bTopLine = Cine <= 0.5f && LGTouch::IsOn() && Subtitle->GetVisibility() != ESlateVisibility::Collapsed;
			const float LineH = bTopLine ? static_cast<float>(Subtitle->GetDesiredSize().Y) + (LineTopNow - LGCore::SubtitleTopY) : 0.f;
			float Taller = 0.f; // (the rows under one in Hindi)
			for (int32 I = 0; I < ToastTexts.Num(); ++I)
				if (UCanvasPanelSlot* TS = ToastTexts[I] ? Cast<UCanvasPanelSlot>(ToastTexts[I]->Slot) : nullptr)
				{
					const FVector2D Want(0.f, LGCore::ToastY(LGTouch::IsOn(), I, LineH));
					const FVector2D Stands = Want + FVector2D(0.f, Taller);
					if (!TS->GetPosition().Equals(Stands, 0.5f)) TS->SetPosition(Stands);
					if (ToastTexts[I]->GetVisibility() != ESlateVisibility::Collapsed && ToastTexts[I]->GetFont().CompositeFont.IsValid()) Taller += LGCore::ToastTaller(LGTouch::IsOn(), static_cast<float>(ToastTexts[I]->GetDesiredSize().Y));
				}
		}
		const float TA = D ? D->TitleAlpha() : 0.f;
		TitleText->SetVisibility(TA > 0.01f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		TitleSub->SetVisibility(TA > 0.01f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		// (LGCore/LGBook.h): a place card ("The Rimegorge") sits small at the left, the chapter cards stay centred
		const bool bPlaceCard = D && D->IsTitlePlace();
		// Use the two empty letterbox bands during a silent introduction.
		// The first spoken line takes the lower band back.
		const bool bIntro = D && D->IsIntroTitle();
		// (part 12: and keeps it until the title is gone, however short the line: LGCore::PlayWords::IntroAt)
		bIntroWords = bIntro && TA > 0.f && (bIntroWords || Subtitle->GetVisibility() != ESlateVisibility::Collapsed);
		const LGCore::PlayWords::FIntro Intro = LGCore::PlayWords::IntroAt(bIntroWords);
		// (a card's words and their band clear of the faces in its picture)
		const float CardY = TA > 0.01f && !bPlaceCard && D ? LGCore::Book::CardWordsY(LGCore::Book::CardArt(TCHAR_TO_UTF8(*D->GetTitle()), TCHAR_TO_UTF8(*D->GetSubtitle()))) : LGCore::Book::CardWords;
		if (UCanvasPanelSlot* PS = TitlePlate ? Cast<UCanvasPanelSlot>(TitlePlate->Slot) : nullptr) PS->SetAnchors(FAnchors(0.5f, CardY));
		if (UCanvasPanelSlot* TS = Cast<UCanvasPanelSlot>(TitleText->Slot))
		{
			TS->SetAnchors(FAnchors(bPlaceCard ? 0.f : 0.5f, bIntro ? 0.f : bPlaceCard ? 0.62f : CardY));
			TS->SetAlignment(bPlaceCard ? FVector2D(0.f, 0.5f) : FVector2D(0.5f, 0.5f));
			TS->SetPosition(bIntro ? FVector2D(0.f, Intro.NameY) : bPlaceCard ? FVector2D(70.f, 0.f) : FVector2D::ZeroVector);
		}
		if (UCanvasPanelSlot* TS = Cast<UCanvasPanelSlot>(TitleSub->Slot))
		{
			TS->SetAnchors(FAnchors(0.5f, bIntro ? (Intro.bSubTop ? 0.f : 1.f) : CardY));
			// (Hindi letters hang lower and stand higher: the row under the title makes room for them)
			const bool bHindiTitle = TitleText->GetFont().CompositeFont.IsValid();
			TS->SetPosition(FVector2D(0.f, (bIntro ? Intro.SubY : 48.f) + (!bHindiTitle ? 0.f : !bIntro ? 12.f : Intro.bSubTop ? 6.f : 0.f)));
		}
		TitleText->SetRenderTransformPivot(bPlaceCard ? FVector2D(0.f, 0.5f) : FVector2D(0.5f, 0.5f));
		TitleText->SetRenderScale(FVector2D(bIntro ? 0.76f : bPlaceCard ? 0.6f : 1.f));
		TitleText->SetJustification(bPlaceCard ? ETextJustify::Left : ETextJustify::Center);
		if (bPlaceCard) TitleSub->SetVisibility(ESlateVisibility::Collapsed);
		if (CardArt)
		{
			// (the art for the card being shown, by its first line; none for a place card or the credits)
			const FString Key = TA > 0.01f && !bPlaceCard && D ? UTF8_TO_TCHAR(LGCore::Book::CardArt(TCHAR_TO_UTF8(*D->GetTitle()), TCHAR_TO_UTF8(*D->GetSubtitle()))) : FString();
			if (Key != CardArtFor)
			{
				CardArtFor = Key;
				UTexture2D* Tex = Key.IsEmpty() ? nullptr : LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/UI/Cards/T_Card_%s.T_Card_%s"), *Key, *Key), nullptr, LOAD_NoWarn | LOAD_Quiet);
				// (a chapter of Book Two without its own picture: the Book's)
				if (!Tex && Key.StartsWith(TEXT("B2C"))) Tex = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/Cards/T_Card_B2.T_Card_B2"), nullptr, LOAD_NoWarn | LOAD_Quiet);
				if (Tex) CardArt->SetBrushFromTexture(Tex, false);
				// (and the picture goes with its card: the image held 7.5 MB of it for the whole part)
				else if (CardArtFor = FString(); CVarCardLetGo.GetValueOnGameThread() != 0) CardArt->SetBrushResourceObject(nullptr);
			}
			const bool bArt = !CardArtFor.IsEmpty();
			CardArt->SetVisibility(bArt ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
			if (bArt) CardArt->SetColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, FMath::SmoothStep(0.f, 1.f, TA)));
			// (the picture is 2048 x 922; pulled to a tablet's shape everybody in it was a quarter thinner: it is cut at the sides)
			if (UCanvasPanelSlot* CS = bArt ? Cast<UCanvasPanelSlot>(CardArt->Slot) : nullptr)
			{
				const FVector2D Scr = MyGeometry.GetLocalSize();
				const UTexture2D* Pic = Cast<UTexture2D>(CardArt->GetBrush().GetResourceObject());
				const LGCore::Flow::FBox B = LGCore::Flow::CoverBox(static_cast<float>(Scr.X), static_cast<float>(Scr.Y), Pic ? static_cast<float>(Pic->GetSizeX()) : 0.f, Pic ? static_cast<float>(Pic->GetSizeY()) : 0.f);
				const FMargin Out(B.X, B.Y, B.X, B.Y); // (its anchors are the screen's edges: how far it stands in from each)
				if (Scr.X > 100.f && CS->GetOffsets() != Out) CS->SetOffsets(Out);
			}
		}
		if (TitlePlate)
		{
			TitlePlate->SetVisibility(TA > 0.01f && LGUE3::On() && !bPlaceCard && !bIntro ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
			TitlePlate->SetColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.55f * TA));
		}
		if (TA > 0.01f)
		{
			if (!PutHindi(TitleText, D->GetTitle(), TitleLatinFont)) TitleText->SetText(FText::FromString(D->GetTitle()));
			if (!PutHindi(TitleSub, D->GetSubtitle(), TitleSubLatinFont)) TitleSub->SetText(FText::FromString(D->GetSubtitle()));
			TitleText->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.82f, 0.55f)));
			TitleSub->SetColorAndOpacity(FSlateColor(FLinearColor(0.85f, 0.85f, 0.85f)));
			for (UTextBlock* T : { TitleText.Get(), TitleSub.Get() }) T->SetRenderOpacity(TA); // (outline and all)
		}
	}
	// v2: the hammer's title card after Veyr falls (no chapter card is up then: Chapter I has no director)
	if (TitleText && TitleSub && Arin->HammerCardAlpha() > 0.01f)
	{
		const float HA = Arin->HammerCardAlpha();
		for (UTextBlock* T : { TitleText.Get(), TitleSub.Get() }) if (T->GetVisibility() != ESlateVisibility::HitTestInvisible) T->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (UCanvasPanelSlot* TS = Cast<UCanvasPanelSlot>(TitleText->Slot)) { TS->SetAnchors(FAnchors(0.5f, 0.42f)); TS->SetAlignment(FVector2D(0.5f, 0.5f)); TS->SetPosition(FVector2D::ZeroVector); }
		TitleText->SetRenderScale(FVector2D(1.f + 0.04f * (1.f - HA)));
		TitleText->SetJustification(ETextJustify::Center);
		const FString Name = TEXT("The Warden's Hammer"), Does = TEXT("It cracks what blades cannot. Hold HEAVY and let go to SLAM");
		if (!PutHindi(TitleText, Name, TitleLatinFont)) TitleText->SetText(FText::FromString(Name));
		if (!PutHindi(TitleSub, Does, TitleSubLatinFont)) TitleSub->SetText(FText::FromString(LGTouch::Words(Does)));
		TitleText->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.82f, 0.55f)));
		TitleSub->SetColorAndOpacity(FSlateColor(FLinearColor(0.85f, 0.85f, 0.85f)));
		for (UTextBlock* T : { TitleText.Get(), TitleSub.Get() }) T->SetRenderOpacity(HA);
		if (TitlePlate) { TitlePlate->SetVisibility(ESlateVisibility::HitTestInvisible); TitlePlate->SetColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.55f * HA)); }
	}
	// the play HUD steps back in a cutscene
	for (UWidget* W : { (UWidget*)HealthBar.Get(), (UWidget*)StaminaBar.Get(), (UWidget*)FuryBar.Get(), (UWidget*)SapText.Get(), (UWidget*)SapIcon.Get(), (UWidget*)Objective.Get(), (UWidget*)Prompt.Get(), (UWidget*)ComboText.Get() })
		if (W) W->SetRenderOpacity(1.f - Cine);
	// all of it, at once (r4 left the power cooldowns, the pips, the toasts and the move name over every scene,
	// and the bars faded in with the letterbox)
	if (LGUE3::On())
	{
		const ALGGameMode* Mode = GetWorld()->GetAuthGameMode<ALGGameMode>();
		// (v3: the Warden's finisher is a scene too: its prompt alone stays)
		// (and no health, task or its diamond over a loading card: they stood on the black for as long as a slow phone builds)
		const bool bScene = Arin->IsCinematic() || Arin->IsFinisherScene() || (Mode && Mode->GetDirector() && Mode->GetDirector()->InCutscene()) || OnLoadingCard();
		// and under the defeat's fade to black (r5 drew the objective, health and the boss bar over the black)
		float Unfaded = 1.f;
		if (LGUE3::R6On())
			if (const APlayerController* PC = GetOwningPlayer(); PC && PC->PlayerCameraManager) Unfaded = 1.f - FMath::Clamp(PC->PlayerCameraManager->FadeAmount, 0.f, 1.f);
		HudFade = Unfaded;
		// (SK-14: nor over a card whose picture fills the screen)
		const bool bCard = Mode && Mode->GetDirector() && Mode->GetDirector()->FullCardUp();
		// (between two scenes that follow each other lies one frame of play: the whole of it flashed up in it, the step into
		// the last boat of part 12; so it comes back a moment after the scene)
		SceneFrames = bScene || bCard ? LGCore::PlayWords::FramesAfterScene : FMath::Max(0, SceneFrames - 1);
		const float Play = SceneFrames > 0 ? 0.f : (1.f - Cine) * Unfaded;
		TArray<UWidget*> All = { HealthBar.Get(), StaminaBar.Get(), FuryBar.Get(), SapText.Get(), SapIcon.Get(), Objective.Get(), Prompt.Get(), ComboText.Get(), MoveText.Get(), PowerText.Get() };
		for (UImage* Pip : Pips) All.Add(Pip);
		for (UWidget* W : All) if (W) W->SetRenderOpacity(Play);
		for (UTextBlock* T : ToastTexts) if (T) T->SetRenderOpacity(Play * T->GetRenderOpacity()); // (its own fade stays, set above in this tick)
		bSceneHud = bScene || bCard;
	}
	else bSceneHud = false;
	// before Mahadev nothing of the fight is up: his one line and the ring on the flags are all there is
	if (LGUE3::On() && ULGMandir::QuietHud(GetWorld()))
	{
		TArray<UWidget*> Fight = { HealthBar.Get(), StaminaBar.Get(), FuryBar.Get(), SapText.Get(), SapIcon.Get(), ComboText.Get(), MoveText.Get(), PowerText.Get() };
		for (UImage* Pip : Pips) Fight.Add(Pip);
		for (UTextBlock* T : ToastTexts) Fight.Add(T);
		for (UWidget* W : Fight) if (W) W->SetRenderOpacity(0.f);
	}
	const ALGEnemy* Foe = Cast<ALGEnemy>(Arin->GetLockTarget());
	if (!Foe) Foe = Arin->NearestFoe(1200.f);
	// The dismounted drummer and guards are ground targets. Their health
	// strip otherwise sits over the ride and its subtitles until dismount.
	if (Foe)
		if (const ALGDrumback* Db = ALGDrumback::Find(GetWorld()); Db && Db->HoldsArin()) Foe = nullptr;
	// a living boss within 45 m takes the bottom bar (and the small bar keeps to the others)
	// (a locked boss keeps it while under the ice; the small bar never shows a boss: loop 10 drew Mardun's name on both)
	// (a fight's headline foe held through its own last scene, the Raincaller Captain, takes the
	// boss bar too; the bar read "Rain-Wraith" whenever the wraith of his torn lantern was the nearest or locked foe)
	auto Headline = [](const ALGEnemy* E) { return E && (E->IsBoss() || E->bLastSceneOverride); };
	const ALGEnemy* Boss = nullptr;
	if (const ALGEnemy* L = Cast<ALGEnemy>(Arin->GetLockTarget()); Headline(L) && !L->IsDead()) Boss = L;
	for (TActorIterator<ALGEnemy> It(GetWorld()); It && !Boss; ++It)
		if (Headline(*It) && !It->IsDead() && !It->IsHidden() && FVector::Dist(It->GetActorLocation(), Arin->GetActorLocation()) < 4500.f) { Boss = *It; break; }
	if (Headline(Foe)) Foe = nullptr;
	if (Cine > 0.02f || Arin->IsCinematic() || Arin->IsFinisherScene() || HudFade < 0.6f) Foe = nullptr; // no foe bar over a cutscene's letterbox (or the defeat's black)
	FoeBar->SetVisibility(Foe ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	FoeName->SetVisibility(Foe ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (Foe)
	{
		FoeBar->SetPercent(Foe->GetHealthFraction());
		FoeName->SetText(Foe->GetDisplayName());
	}
	if (PoiseBar)
	{
		const bool bPoise = Foe && Foe->HasPoise();
		PoiseBar->SetVisibility(bPoise ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (bPoise)
		{
			PoiseBar->SetPercent(Foe->IsPoiseBroken() ? 1.f : Foe->GetPoiseFraction());
			// broken: the bar burns ember while the foe is open
			PoiseBar->SetFillColorAndOpacity(Foe->IsPoiseBroken() ? FLinearColor(1.f, 0.55f, 0.15f, 0.95f) : FLinearColor(0.86f, 0.9f, 0.95f, 0.85f));
		}
	}
	if (BossBar)
	{
		const float Dt = FMath::Min(GetWorld()->GetDeltaSeconds(), 0.1f);
		BossShown = FMath::FInterpTo(BossShown, Boss ? 1.f : 0.f, Dt, 4.f);
		// the prompt ("E · Pyre Bind") stands above the boss's name while the boss bar shows (r7: printed over
		// the end of "MARDUN, THE DROWNED KING")
		if (Prompt)
			if (UCanvasPanelSlot* PS = Cast<UCanvasPanelSlot>(Prompt->Slot))
				PS->SetPosition(FVector2D(0.f, PromptPlace(LGUE3::R8On() && BossShown > 0.02f, MyGeometry.GetLocalSize())));
		// (the name before its place: the place goes by the width of these words, not of the last boss's)
		if (Boss)
			if (const FString Name = Boss->GetDisplayName().ToString().ToUpper(); Name != BossName->GetText().ToString())
			{
				BossName->SetText(FText::FromString(Name));
				BossName->ForceLayoutPrepass();
			}
		// pages-8: on a touch screen his name is under the bar, clear of every button and of Arin's own bars
		if (LGTouch::IsOn() && BossShown > 0.02f) PlaceBoss(MyGeometry.GetLocalSize(), PowerText && PowerText->GetVisibility() != ESlateVisibility::Collapsed);
		const ESlateVisibility V = BossShown > 0.02f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
		for (UWidget* W : { (UWidget*)BossFrame.Get(), (UWidget*)BossTrailBar.Get(), (UWidget*)BossBar.Get(), (UWidget*)BossName.Get() })
		{
			W->SetVisibility(V);
			W->SetRenderOpacity(bSceneHud ? 0.f : BossShown * (1.f - Cine) * HudFade);
		}
		if (Boss)
		{
			const float F = Boss->GetHealthFraction();
			BossTrail = F > BossTrail ? F : FMath::FInterpConstantTo(BossTrail, F, Dt, 0.25f);
			BossBar->SetPercent(F);
			BossTrailBar->SetPercent(BossTrail);
			BossName->SetColorAndOpacity(FSlateColor(FLinearColor(0.95f, 0.88f, 0.76f, 1.f)));
		}
	}
	if (bLayoutProbe)
	{
		// QA: the HUD at its fullest, so the touch bot can photograph and measure it under the phone controls
		Prompt->SetText(FText::FromString(LGTouch::IsOn() ? TEXT("Speak to Father") : TEXT("E · Speak to Father")));
		Subtitle->SetText(FText::FromString(TEXT("Saska:  Keep the ember close, carpenter's son. The road down to Glasswater does not forgive the cold.")));
		ComboText->SetText(FText::AsNumber(12));
		MoveText->SetText(FText::FromString(TEXT("Cinder Maelstrom")));
		PowerText->SetText(FText::FromString(LGTouch::IsOn() ? TEXT("GUARD + LIGHT ready   HEAVY 4 s   FIRE ready   ") : TEXT("Q+J ready     Q+K 4 s     Q+F ready     ")));
		FoeName->SetText(FText::FromString(TEXT("Drowned Thrall")));
		BossName->SetText(FText::FromString(TEXT("MARDUN, THE DROWNED KING")));
		if (ToastTexts.Num()) ToastTexts[0]->SetText(FText::FromString(TEXT("A heartwood fragment")));
		if (LGTouch::IsOn()) { PowerText->ForceLayoutPrepass(); BossName->ForceLayoutPrepass(); PlaceBoss(MyGeometry.GetLocalSize(), true); }
		// (the probe is the HUD at its fullest, a boss up: the prompt and a spoken line stand where they do in a boss fight)
		if (UCanvasPanelSlot* PS = Cast<UCanvasPanelSlot>(Prompt->Slot)) PS->SetPosition(FVector2D(0.f, PromptPlace(LGUE3::R8On(), MyGeometry.GetLocalSize())));
		if (UCanvasPanelSlot* SS = Cast<UCanvasPanelSlot>(Subtitle->Slot)) SS->SetPosition(FVector2D(0.f, LGTouch::IsOn() ? LGCore::PlayWords::LineTop : -204.f));
		Subtitle->SetWrapTextAt(!LGTouch::IsOn() ? 1150.f : CVarPlayWords.GetValueOnGameThread() != 0 ? LGCore::PlayWords::LineWrap(static_cast<float>(MyGeometry.GetLocalSize().X)) : 520.f);
		TArray<UWidget*> All = { HealthBar.Get(), StaminaBar.Get(), FuryBar.Get(), SapText.Get(), SapIcon.Get(), Objective.Get(), Prompt.Get(), ComboText.Get(), MoveText.Get(), PowerText.Get(),
			Subtitle.Get(), FoeBar.Get(), FoeName.Get(), BossFrame.Get(), BossTrailBar.Get(), BossBar.Get(), BossName.Get() };
		for (UImage* Pip : Pips) All.Add(Pip);
		if (ToastTexts.Num()) All.Add(ToastTexts[0]);
		for (UWidget* W : All)
			if (W)
			{
				W->SetVisibility(ESlateVisibility::HitTestInvisible);
				W->SetRenderOpacity(1.f);
			}
	}
	// every backed text's plate, fitted after the frame's texts (and the layout probe's) are set
	for (int32 I = 0; I < BackPlates.Num() && I < BackTexts.Num(); ++I) FitPlate(BackPlates[I], BackTexts[I]);
	// (fitted after this frame's text is set; 1.0.51: and after its opacity, or the task stands a frame without its box when a
	// scene ends and the box a frame without its task when one begins)
	FitPlate(ObjectivePlate, Objective);
	FitPlate(PromptPlate, Prompt);
}

void ULGHudWidget::TickSkipHint(const ALGCharacter* Hero, float Cine)
{
	if (!SkipHint || !SkipTrack || !SkipBar) return;
	// (it comes with the moment a press counts, LGCore::SkipHold::DeafSeconds into the scene)
	const LGCore::SkipHold::FMachine& M = Hero->GetSkipHold();
	const bool bShow = Cine > 0.6f && Hero->IsCinematic() && M.Listens();
	const ESlateVisibility V = bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
	namespace SH = LGCore::SkipHold;
	const bool bThumb = LGTouch::IsOn();
	SkipHint->SetVisibility(V);
	// (on a phone the bar comes and goes with a press)
	const float BarA = bThumb ? M.Light() : 1.f;
	for (UImage* I : { SkipTrack.Get(), SkipBar.Get() })
	{
		I->SetVisibility(BarA > 0.02f ? V : ESlateVisibility::Collapsed);
		I->SetRenderOpacity(BarA);
	}
	if (!bShow) return;
	if (const FText Words = FText::FromString(UTF8_TO_TCHAR(SH::Hint(bThumb, M.Early()))); !SkipHint->GetText().EqualTo(Words)) SkipHint->SetText(Words);
	// (quiet at rest; a tap or a hold lights it)
	SkipHint->SetColorAndOpacity(FSlateColor(FMath::Lerp(FLinearColor(0.92f, 0.9f, 0.86f, 0.9f), FLinearColor(1.f, 0.7f, 0.3f, 1.f), M.Light())));
	// (HintUp: on a 4:3 tablet over the subtitle's two lines)
	const float Up = SH::HintUp(static_cast<float>(GetCachedGeometry().GetLocalSize().X));
	const FVector2D Bar = bThumb ? SkipBarTouch : SkipBarKeys;
	const FVector2D BarAt(-SH::HintRight - Bar.X, -Up - (bThumb ? SH::BarUpTouch : SH::BarUpKeys));
	if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(SkipHint->Slot)) S->SetPosition(FVector2D(-SH::HintRight, -Up - (bThumb ? SH::WordsUpTouch : SH::WordsUpKeys)));
	if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(SkipTrack->Slot)) S->SetPosition(BarAt - FVector2D(bThumb ? 4.0 : 0.0, 0.0));
	if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(SkipBar->Slot)) { S->SetPosition(BarAt); S->SetSize(FVector2D(Bar.X * M.Fill(), Bar.Y)); }
}

void ULGHudWidget::CollectRects(TArray<TPair<FString, FSlateRect>>& Out) const
{
	// what the play HUD draws now (a collapsed or fully faded widget is not there); the letterbox bars and the chapter
	// card are left out: they only show in a scene, when the controls step aside
	const TPair<const TCHAR*, const UWidget*> Named[] = {
		{ TEXT("HealthBar"), HealthBar.Get() }, { TEXT("StaminaBar"), StaminaBar.Get() }, { TEXT("FuryBar"), FuryBar.Get() }, { TEXT("SapText"), SapText.Get() },
		{ TEXT("SapIcon"), SapIcon.Get() }, { TEXT("PowerText"), PowerText.Get() }, { TEXT("Objective"), Objective.Get() }, { TEXT("Prompt"), Prompt.Get() },
		{ TEXT("ComboText"), ComboText.Get() }, { TEXT("MoveText"), MoveText.Get() }, { TEXT("Subtitle"), Subtitle.Get() }, { TEXT("FoeBar"), FoeBar.Get() },
		{ TEXT("FoeName"), FoeName.Get() }, { TEXT("BossFrame"), BossFrame.Get() }, { TEXT("BossBar"), BossBar.Get() }, { TEXT("BossName"), BossName.Get() },
		{ TEXT("MenuPanel"), MenuPanel.Get() }, { TEXT("SkipHint"), SkipHint.Get() } };
	auto Add = [&Out](const FString& Name, const UWidget* W)
	{
		if (!W || W->GetVisibility() == ESlateVisibility::Collapsed || W->GetVisibility() == ESlateVisibility::Hidden || W->GetRenderOpacity() < 0.02f) return;
		// (Geo, not G: a unity build put this beside LGCharacter.cpp's gravity constant G)
		const FGeometry& Geo = W->GetCachedGeometry();
		const FVector2D P = Geo.GetAbsolutePosition(), S = Geo.GetAbsoluteSize();
		if (S.X < 0.5f || S.Y < 0.5f) return;
		Out.Add({ Name, FSlateRect(P.X, P.Y, P.X + S.X, P.Y + S.Y) });
	};
	for (const TPair<const TCHAR*, const UWidget*>& It : Named) Add(It.Key, It.Value);
	for (int32 I = 0; I < Pips.Num(); ++I) Add(FString::Printf(TEXT("Pip%d"), I), Pips[I]);
	for (int32 I = 0; I < ToastTexts.Num(); ++I) Add(FString::Printf(TEXT("Toast%d"), I), ToastTexts[I]);
	for (int32 I = 0; I < MenuRows.Num(); ++I) Add(FString::Printf(TEXT("MenuRow%d"), I), MenuRows[I]);
	for (const UTextBlock* T : { MenuTitle.Get(), MenuLine.Get(), MenuMoves.Get() }) if (T) Add(T->GetName(), T);
	for (int32 I = 0; I < MenuMoveNames.Num(); ++I) Add(FString::Printf(TEXT("MenuMoveName%d"), I), MenuMoveNames[I]);
	if (bMenu) Add(TEXT("MenuMovesPanel"), MenuMovesPanel.Get());
}

// 25 s on every phone, and no profile gives it longer
static TAutoConsoleVariable<float> CVarGateCap(TEXT("lg.GateCap"), 25.f, TEXT("seconds the loading screen stands at most while pipelines or a chapter's assets are pending; it goes as soon as none is"));

void ALGHUD::BeginPlay()
{
	Super::BeginPlay();
	// a chapter's warp, asked for as the last map was left, plays over this one's first moment
	LGWarp::OnMapStart();
	// R7: the player build's window says the game's name only (a Development build appends
	// "(64-bit Development SF_METAL_SM6)") and draws no engine debug text (-devDebugText keeps it)
	if (GEngine && !FParse::Param(LGLaunch::Line(), TEXT("devDebugText"))) GEngine->bEnableOnScreenDebugMessages = false;
	if (GEngine && GEngine->GameViewport)
		if (TSharedPtr<SWindow> Window = GEngine->GameViewport->GetWindow()) Window->SetTitle(NSLOCTEXT("LastGod", "WindowTitle", "THE LAST GOD"));
	SetActorTickEnabled(true);
	SetTickableWhenPaused(true);
	PrimaryActorTick.bTickEvenWhenPaused = true;
	// (-devNoGate: the cold-cache test measures the hitches the gate hides)
	bGateUp = !FParse::Param(LGLaunch::Line(), TEXT("devNoGate"));
	GateCap = FMath::Max(1.f, CVarGateCap.GetValueOnGameThread());
	FParse::Value(LGLaunch::Line(), TEXT("devGateCap="), GateCap);
	if (APlayerController* PC = GetOwningPlayerController())
	{
		Widget = CreateWidget<ULGHudWidget>(PC, ULGHudWidget::StaticClass());
		if (Widget) Widget->AddToViewport();
		// trailer captures with no HUD at all (-devNoHUD): no objective, prompts, counters, bars or subtitles
#if !UE_BUILD_SHIPPING // store builds carry no test writers (Tools/shipping_strip_gate.py)
		if (Widget && FParse::Param(LGLaunch::Line(), TEXT("devNoHUD"))) Widget->SetRenderOpacity(0.f);
#endif
		// the phone controls, over the HUD and under the menus (a touch device only; -devTouch on a desktop)
		UE_LOG(LogLastGod, Log, TEXT("Touch controls: %s"), LGTouch::IsOn() ? TEXT("on") : TEXT("off"));
		if (LGTouch::IsOn())
		{
			Touch = CreateWidget<ULGTouchWidget>(PC, ULGTouchWidget::StaticClass());
			if (Touch) Touch->AddToViewport(5);
			// (a desktop -devTouch run: the mouse plays a finger)
			if (LGTouch::IsDesktopTest() && FParse::Param(LGLaunch::Line(), TEXT("devTouch")) && FSlateApplication::IsInitialized())
				FSlateApplication::Get().SetGameIsFakingTouchEvents(true);
		}
		Menus = CreateWidget<ULGMenuWidget>(PC, ULGMenuWidget::StaticClass());
		if (Menus)
		{
			Menus->AddToViewport(10);
			Menus->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
}

void ALGHUD::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// the title screen still showed "(64-bit Development SF_METAL_SM6)": the engine set its title after BeginPlay
	if (GEngine && GEngine->GameViewport)
		if (TSharedPtr<SWindow> Window = GEngine->GameViewport->GetWindow())
		{
			static const FText Title = NSLOCTEXT("LastGod", "WindowTitle", "THE LAST GOD");
			if (!Window->GetTitle().EqualTo(Title)) Window->SetTitle(Title);
		}
	if (bGateUp) TickLoadingGate(FApp::GetDeltaTime());
	// (the weakest phones only): the one capture of the sky's light, again when a dome of sky has come in late
	if (ULGLookSubsystem* Look = GetWorld() ? GetWorld()->GetSubsystem<ULGLookSubsystem>() : nullptr) Look->TickSkyOnce();
	// the warp's streaks over the loading screen (from the moment its black shows), and any shot playing
	// (not behind an open menu page, the first launch's Graphics page and the title menu: the streaks crossed their
	// text, and the tablet gate's text check read it as rows drawn over each other)
	const bool bMenuPage = Menus && Menus->GetPage() != ELGMenuPage::None;
	LGWarp::SetHold(bGateUp && !bMenuPage && !Story.IsOn() && (GateTime >= 0.15f || GateClear <= 0.f));
	LGWarp::Tick(GetOwningPlayerController());
	if (!bGateUp) Story.TickOver(this, GateTime, FApp::GetDeltaTime()); // (LGWaitStory.h): the first play's card gives way to the scene
	TickHindiPlate();
}

void ALGHUD::TickHindiPlate()
{
	if (bHindiPlateOver) return;
	const ALGGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ALGGameMode>() : nullptr;
	if (!Mode) return;
	const ALGChapterDirector* Director = Mode->GetDirector();
	const bool bCard = ShowsWaitStory(), bScene = !bCard && !bGateUp && Director && Director->InCutscene();
	bFirstSceneSeen |= bScene;
	const bool bOver = bFirstSceneSeen && !bScene;
	const bool bPlateStays = HindiPlate && HindiPlate->IsTapped() && !HindiPlate->IsDone();
	if (bOver || (HindiPlate && HindiPlate->IsDone()) || (GateTime > 0.f && !Mode->IsFirstPlay() && !bGateUp))
	{
		bHindiPlateOver = true;
		if (HindiPlate) { HindiPlate->RemoveFromParent(); HindiPlate = nullptr; }
		return;
	}
	const bool bShow = LGTouch::IsOn() && Mode->IsFirstPlay() && (bCard || bScene) && (bPlateStays || ULGHudWidget::OffersHindi(this));
	if (bShow && !HindiPlate)
		if (APlayerController* PC = GetOwningPlayerController())
		{
			HindiPlate = CreateWidget<ULGHindiPlate>(PC, ULGHindiPlate::StaticClass());
			if (HindiPlate) HindiPlate->AddToViewport(6); // (over the controls at 5, under the menus at 10)
			UE_LOG(LogLastGod, Log, TEXT("Hindi plate: offered on %s"), bCard ? TEXT("the first card") : TEXT("the first scene"));
		}
	if (HindiPlate)
		if (const ESlateVisibility V = bShow ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed; HindiPlate->GetVisibility() != V) HindiPlate->SetVisibility(V);
}

static TAutoConsoleVariable<float> CVarGateBodiesCap(TEXT("lg.GateBodiesCap"), 30.f, TEXT("1.0.42: seconds of loading the gate waits in all for the foe bodies' pipelines before it lifts"));
// (the tablet gate: the title menu sat over the loading streaks for 25 s on the first launch, where 152 showed the
// village behind it): the title screen waits the old 6.5 s for the bodies; the rest compile behind the menu, and the
// New Game load waits the full lg.GateBodiesCap before the raid
static TAutoConsoleVariable<float> CVarGateBodiesCapTitle(TEXT("lg.GateBodiesCapTitle"), 6.5f, TEXT("1.0.42: lg.GateBodiesCap for the title screen's load (the main menu over the village)"));

// and never a longer lg.GateCap, should one be set: the menu stands over the streaks, and what is left compiles behind it
static TAutoConsoleVariable<float> CVarGateCapTitle(TEXT("lg.GateCapTitle"), 25.f, TEXT("1.0.50: the most lg.GateCap may give the title screen's load"));

// off, and in no profile, until a list was recorded on a Mali and on a PowerVR phone and measured (with OpenGL ES the engine also needs
// r.OpenGL.EnablePSOFileCacheWhenPrecachingActive=1 to read one)
static TAutoConsoleVariable<int32> CVarListFirst(TEXT("lg.ListFirst"), 0, TEXT("1: the loading card waits only for the programs recorded of the first two minutes, where such a list is being built; the map's others are built in play. 0: for all of them"));

uint32 ALGHUD::GateLeft()
{
	const uint32 List = FShaderPipelineCache::NumPrecompilesRemaining();
	GateListMost = FMath::Max(GateListMost, List);
	return LGCore::Flow::CardWaitsFor(CVarListFirst.GetValueOnGameThread() != 0, GateListMost, List, PipelineStateCache::NumActivePrecacheRequests());
}

void ALGHUD::TickLoadingGate(float RealDt)
{
	if (const ALGGameMode* Title = GateTime <= 0.f && GetWorld() ? GetWorld()->GetAuthGameMode<ALGGameMode>() : nullptr; Title && Title->IsMenuBackdrop())
		if (float Asked = 0.f; !FParse::Value(LGLaunch::Line(), TEXT("devGateCap="), Asked)) GateCap = FMath::Min(GateCap, CVarGateCapTitle.GetValueOnGameThread());
	GateTime += RealDt;
	uint32 Pending = GateLeft();
	// the chapter's own assets while they load asynchronously the world stays paused and the gate up until they are in
	// (GateCap at most); the pipelines' phases run meanwhile
	const int32 Loading = ALGChapterDirector::PrewarmsPending();
#if WITH_EDITOR
	// (editor -game: materials first seen here still compile their shaders and draw the default material meanwhile)
	if (GShaderCompilingManager) Pending += static_cast<uint32>(GShaderCompilingManager->GetNumRemainingJobs());
#endif
#if !UE_BUILD_SHIPPING
	Pending = FMath::Max(Pending, FLGWaitStory::SlowLeft(GateTime)); // (QA: a slow phone's first start)
#endif
	GatePeak = FMath::Max(GatePeak, Pending);
	Story.Tick(this, RealDt, GateCap - GateTime, Pending, Loading > 0 || IsAsyncLoading(), Menus && Menus->IsOpen()); // a first play's card is the story's beginning (on its own clock: this one takes a map's load, or the app away, in one frame)
	UWorld* World = GetWorld();
	if (!bGatePaused && World && !UGameplayStatics::IsGamePaused(World) && (Pending > 0 || Loading > 0))
	{
		UGameplayStatics::SetGamePaused(World, true);
		bGatePaused = true;
	}
	GateClear = Pending == 0 ? GateClear + RealDt : 0.f;
	GateStill = LGCore::Flow::CardStill(GateStill, RealDt, Pending == 0 && Loading == 0 && !IsAsyncLoading());
	// (the perf gate): the map's own pipelines first; then the part's foe bodies are dressed behind this black screen
	// and waited for up to BodiesSoftCap of loading in all (the title screen's Chapter I bodies queued ~270 more on the
	// Mali-G57), the rest compiling in the background
	const ALGGameMode* GMode = World ? World->GetAuthGameMode<ALGGameMode>() : nullptr;
	const float BodiesCap = GMode && GMode->IsMenuBackdrop() ? CVarGateBodiesCapTitle.GetValueOnGameThread() : CVarGateBodiesCap.GetValueOnGameThread();
	// (the weakest phones): FURY's effects run once behind the card, in the half second it waits anyway once everything asked
	// for is in, or in the last seconds before its cap. That is the first of its two half seconds, before the bodies: dressing
	// them can take one frame of over half a second, after which the gate lifts at once and must not find FURY still to do
	const bool bDrawsFury = GMode && GMode->GateDrawsFury();
	if (GateDrawFrames > 0) { GateDrawTime += RealDt; ++GateDrawFrames; }
	else if (bDrawsFury && World->GetAuthGameMode<ALGGameMode>()->AskForFuryUnderGate()) Pending = FMath::Max(1u, Pending); // (asked for in this frame: counted from the next on)
	else if (bDrawsFury && LGCore::FXCap::GateDrawStarts(Pending == 0 && Loading == 0, GateTime, FMath::Min(GateCap, BodiesCap)))
	{
		// (paused, also when no pipeline ever was: the world does not run on behind the card)
		if (!bGatePaused && !UGameplayStatics::IsGamePaused(World)) bGatePaused = UGameplayStatics::SetGamePaused(World, true);
		World->GetAuthGameMode<ALGGameMode>()->DrawFuryUnderGate();
		GateDrawFrames = 1;
	}
	if (!bBodiesDressed && (GateClear >= 0.5f || GateTime >= GateCap))
	{
		bBodiesDressed = true;
		BodiesAt = GateTime;
		GateClear = GateStill = 0.f;
		if (ALGGameMode* Mode = World ? World->GetAuthGameMode<ALGGameMode>() : nullptr) Mode->WarmFoeBodiesUnderGate();
		return;
	}
	// (only the bodies' pipelines can be left now: the map's were done when they were dressed)
	if (Story.Holds()) return; // (the narrator is let finish; he began only because the wait could hold him)
	// (a first play's card goes as soon as nothing is being loaded either; any other as before)
	if (GateTime >= GateCap || (Loading == 0 && (LGCore::Flow::CardMayGo(Story.IsOn(), GateClear, GateStill) || GateTime >= FMath::Max(BodiesCap, BodiesAt + 0.5f))))
	{
		// (a program that links just now: until its frames are through, but never over the cap)
		static const IConsoleVariable* Want = IConsoleManager::Get().FindConsoleVariable(TEXT("lg.GateDrawSeconds"));
		if (bDrawsFury && GateTime < GateCap && !LGCore::FXCap::GateDrawDone(GateDrawTime, GateDrawFrames, Want ? Want->GetFloat() : 0.f)) return;
		LiftGate(Pending);
	}
}

void ALGHUD::LiftGate(uint32 Pending)
{
	UWorld* World = GetWorld();
	if (ALGGameMode* Mode = World && GateDrawFrames > 0 ? World->GetAuthGameMode<ALGGameMode>() : nullptr) Mode->EndFuryUnderGate();
	// (and the sky's light once more behind the card, now that the cliffs are in)
	if (ULGLookSubsystem* Look = World ? World->GetSubsystem<ULGLookSubsystem>() : nullptr) Look->TickSkyOnce(true);
	bGateUp = false;
	// (not from under a page a gamepad opened over the card: the game ran on behind it)
	if (bGatePaused && World && !(Menus && Menus->HoldsPause())) UGameplayStatics::SetGamePaused(World, false);
	if (GateDrawFrames > 0) UE_LOG(LogLastGod, Log, TEXT("Loading gate: FURY's effects ran behind the card for %.2f s, %d frames"), GateDrawTime, GateDrawFrames);
	if (Story.IsOn()) UE_LOG(LogLastGod, Log, TEXT("Loading gate: a first card, nothing left to build for %.2f s, nothing being loaded either for %.2f s"), GateClear, GateStill);
	UE_LOG(LogLastGod, Log, TEXT("Loading gate: down after %.2f s (%u PSOs at most pending, %u still pending%s)"), GateTime, GatePeak, Pending, GateTime >= GateCap ? TEXT(", time cap") : TEXT(""));
}

void ALGHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas) return;
	if (!bGateUp)
	{
		// the first card's picture goes over into the scene's first one
		if (Story.IsOn()) { Story.Draw(this, Canvas, GateTime, GateCap, GatePeak); return; }
		// nothing of play over Customize controls (the editor pauses the game)
		if (Touch && Touch->IsEditing()) return;
		// -devNoHUD (store captures) drops the canvas markers too: the lock-on corners showed in the promo frames
#if !UE_BUILD_SHIPPING // store builds carry no test writers (Tools/shipping_strip_gate.py)
		static const bool bNoHUD = FParse::Param(LGLaunch::Line(), TEXT("devNoHUD"));
#else
		static const bool bNoHUD = false;
#endif
		if (bNoHUD) return;
		// the mandir's mark, its skip bar and its voice line's words (LGMandirRuntime.h)
		if (const ALGGameMode* MM = GetWorld()->GetAuthGameMode<ALGGameMode>())
			if (const ULGMandir* Mandir = MM->FindMandir()) Mandir->DrawHud(this, Canvas);
		DrawPullMarker();
		if (APlayerController* PC = GetOwningPlayerController())
			if (const ALGCharacter* Arin = Cast<ALGCharacter>(PC->GetPawn())) DrawTargetCorners(PC, Arin);
		DrawDeathTip();
		LGDrakeYard::DrawHUD(this, Canvas); // the finisher's beats, a hold's fill
		if (const ALGDrumback* Drum = ALGDrumback::Find(GetWorld())) Drum->DrawHUD(this, Canvas); // its prompts, at the thing each is about
		return;
	}
	// a black screen, the title and a thin ember bar for the compiles done so far (only after the first instant: a map
	// whose PSOs are all cached never shows it)
	// (show-1219 r7: in that first instant the screen is black, not the world: its first four frames showed the yard unlit and untextured before the card)
	// (the whole of it, the strips beside a camera hole and under the home bar too: FLGWaitStory::WholeScreen)
	const FBox2D All = FLGWaitStory::WholeScreen(Canvas);
	const auto Blacken = [&] { DrawRect(FLinearColor::Black, All.Min.X, All.Min.Y, All.GetSize().X, All.GetSize().Y); };
	// (a first play's is the village from the first picture on, and never black in between)
	Story.Ask(this);
	if (Story.IsOn() && !(Menus && Menus->IsOpen())) { Story.Draw(this, Canvas, GateTime, GateCap, GatePeak); return; }
	if (GateTime < 0.15f && GateClear > 0.f) { Blacken(); return; }
	const float W = 2.f * static_cast<float>(All.GetCenter().X), H = Canvas->ClipY; // (half of W is the middle of the screen, not of the safe area)
	Blacken();
	// a menu open over the loading screen (the first launch's Graphics page) gets the black alone: the card's title,
	// bar and tip are not drawn under its rows (they showed through on a 2520-wide screen)
	if (Menus && Menus->IsOpen()) return;
	const uint32 Pending = GateLeft();
	const float Done = 1.f - static_cast<float>(Pending) / static_cast<float>(FMath::Max<uint32>(1, GatePeak));
	DrawRect(FLinearColor(0.08f, 0.05f, 0.03f), W * 0.3f, H * 0.62f, W * 0.4f, 3.f);
	DrawRect(FLinearColor(0.9f, 0.42f, 0.12f), W * 0.3f, H * 0.62f, W * 0.4f * FMath::Clamp(Done, 0.f, 1.f), 3.f);
	float TW = 0.f, TH = 0.f;
	const FString Text = TEXT("THE LAST GOD");
	GetTextSize(Text, TW, TH, nullptr, 2.f);
	DrawText(Text, FLinearColor(0.85f, 0.8f, 0.72f), (W - TW) * 0.5f, H * 0.55f - TH, nullptr, 2.f);
	// a tip under the bar, about what the player has by this part of the Book (LGCore::Guides::LoadingTip)
	if (LoadingTip.IsEmpty())
	{
		const UGameInstance* GI = GetGameInstance();
		const ULGSaveSubsystem* S = GI ? GI->GetSubsystem<ULGSaveSubsystem>() : nullptr;
		const int32 Part = S && S->PendingChapter > 0 ? S->PendingChapter : S && S->HasSave() ? S->GetSave()->Chapter : 1;
		LoadingTip = UTF8_TO_TCHAR(LGCore::Guides::LoadingTip(Part, FMath::Rand(), LGTouch::IsOn()).c_str());
	}
	float PW = 0.f, PH = 0.f;
	// (in the buttons of the layout in use, asked at every picture: the settings can be read after the tip is picked)
	const FString TipShown = LGTouch::Words(LoadingTip);
	GetTextSize(TipShown, PW, PH, nullptr, 1.3f);
	DrawText(TipShown, FLinearColor(0.7f, 0.66f, 0.6f), (W - PW) * 0.5f, H * 0.66f, nullptr, 1.3f);
}

void ALGHUD::DrawTargetCorners(const APlayerController* PC, const ALGCharacter* Arin)
{
	if (const ALGDrumback* Db = ALGDrumback::Find(GetWorld()); Db && Db->HoldsArin()) return;
	if (!Touch || !Touch->IsSimpleLayout() || !Arin || Arin->IsCinematic() || Arin->IsFinisherScene() || Arin->IsMenuOpen()) return;
	if (const ALGGameMode* Mode = GetWorld()->GetAuthGameMode<ALGGameMode>(); Mode && Mode->GetDirector() && Mode->GetDirector()->InCutscene()) return;
	if (PC->PlayerCameraManager && PC->PlayerCameraManager->FadeAmount > 0.4f) return;
	const ALGEnemy* Hard = Cast<ALGEnemy>(Arin->GetLockTarget());
	const ALGEnemy* E = Hard ? Hard : Touch->GetSoftTarget();
	if (!E || E->IsHidden() || E->IsDead()) return;
	const FVector At = E->GetActorLocation() + FVector(0, 0, 35.f);
	FVector CamLoc; FRotator CamRot;
	PC->GetPlayerViewPoint(CamLoc, CamRot);
	if (FVector::DotProduct(CamRot.Vector(), At - CamLoc) < 50.f) return;
	const FVector S = Canvas->Project(At);
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	if (S.X < 0.f || S.Y < 0.f || S.X > W || S.Y > H) return;
	const float Ui = H / 1080.f;
	// a little wider than PULL's blue-white bracket, so both read on the same foe
	const float Half = FMath::Clamp(118.f * 700.f / FMath::Max(static_cast<float>(FVector::Dist(CamLoc, At)), 100.f) * (E->IsBoss() ? 1.6f : 1.f), 30.f, 150.f) * Ui;
	const float Arm = Half * 0.34f;
	// hollow: thin bone corners (the soft target, which may change); solid: thick amber corners (a foe the player picked)
	const bool bSolid = Hard != nullptr;
	const float T = bSolid ? FMath::Max(4.f, 6.f * Ui) : FMath::Max(1.5f, 2.f * Ui);
	const FLinearColor C = bSolid ? FLinearColor(1.f, 0.72f, 0.4f, 0.95f) : FLinearColor(0.92f, 0.9f, 0.86f, 0.7f);
	for (int32 Sx = -1; Sx <= 1; Sx += 2)
		for (int32 Sy = -1; Sy <= 1; Sy += 2)
		{
			const float X = S.X + Sx * Half, Y = S.Y + Sy * Half;
			DrawLine(X, Y, X - Sx * Arm, Y, C, T);
			DrawLine(X, Y, X, Y - Sy * Arm, C, T);
			if (bSolid) DrawRect(C, X - T, Y - T, T * 2.f, T * 2.f);
		}
}

void ALGHUD::DrawDeathTip()
{
	const ULGGuideSubsystem* G = GetWorld() ? GetWorld()->GetSubsystem<ULGGuideSubsystem>() : nullptr;
	if (!G || G->GetDeathTip().IsEmpty() || G->GetDeathTipAge() > 7.f) return;
	// the "YOU FELL" page shows the tip itself, under its rows
	if (Menus && (Menus->GetPage() == ELGMenuPage::Fallen || Menus->GetPage() == ELGMenuPage::FallenCheckpoints)) return;
	// at Veyr the page has its own line for the next try; the tip came back over the fight and said something else
	const ALGGameMode* Game = GetWorld()->GetAuthGameMode<ALGGameMode>();
	if (Game && !Game->IsDirected() && Game->GetStage() == ELGStage::Boss && ALGEnemy::VeyrFair(this)) return;
	const float Age = G->GetDeathTipAge();
	// (after the fall's first moment, over the fade to black, then gone)
	const float Alpha = FMath::Clamp((Age - 0.8f) * 2.f, 0.f, 1.f) * FMath::Clamp(7.f - Age, 0.f, 1.f);
	if (Alpha <= 0.01f) return;
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const FString Text = LGTouch::Words(G->GetDeathTip());
	const float Scale = 1.5f * H / 1080.f;
	float TW = 0.f, TH = 0.f;
	GetTextSize(Text, TW, TH, nullptr, Scale);
	DrawText(Text, FLinearColor(1.f, 0.84f, 0.62f, Alpha), (W - TW) * 0.5f, H * 0.64f, nullptr, Scale);
}

void ALGHUD::ToggleMoveList()
{
	if (Widget) Widget->ToggleMoveList();
}

// when the objective's place is off
// the screen (or behind the lens), out of a fight and out of a scene, a chevron at the screen's edge points the way
void ULGHudWidget::TickObjectiveArrow(const ALGCharacter* Arin, const ALGGameMode* Mode)
{
	if (!ArrowPanel) return;
	FVector Target;
	APlayerController* PC = GetOwningPlayer();
	const bool bWant = PC && Arin && Mode && !OnLoadingCard() && !Arin->IsInCombat(900.f) && Mode->GetObjectiveTarget(Target) && FVector::Dist2D(Target, Arin->GetActorLocation()) > Mode->GetObjectiveHideCm();
	auto HideMarker = [this]() { if (MarkerDot) MarkerDot->SetVisibility(ESlateVisibility::Collapsed); if (MarkerText) MarkerText->SetVisibility(ESlateVisibility::Collapsed); };
	if (!bWant) { ArrowPanel->SetVisibility(ESlateVisibility::Collapsed); HideMarker(); return; }
	// (no diamond and no metres on the war-beast while the Drumback holds the lens, nor over a picture that has faded away)
	if (const ALGDrumback* Drum = ALGDrumback::Find(GetWorld()); (Drum && Drum->OwnsLens()) || (PC->PlayerCameraManager && PC->PlayerCameraManager->FadeAmount > 0.4f)) { ArrowPanel->SetVisibility(ESlateVisibility::Collapsed); HideMarker(); return; }
	const FVector2D Size = GetCachedGeometry().GetLocalSize();
	if (Size.X < 10.f) return;
	// (SK-14: nor its arrow over a card whose picture fills the screen)
	if (Mode->GetDirector() && Mode->GetDirector()->FullCardUp()) { ArrowPanel->SetVisibility(ESlateVisibility::Collapsed); HideMarker(); return; }
	// the target in the view's own frame: right and up of the view's forward axis
	FVector CamLoc; FRotator CamRot;
	PC->GetPlayerViewPoint(CamLoc, CamRot);
	const FVector Local = CamRot.UnrotateVector(Target + FVector(0.f, 0.f, 120.f) - CamLoc);
	FVector2D Screen;
	const bool bFront = Local.X > 1.f && PC->ProjectWorldLocationToScreen(Target + FVector(0.f, 0.f, 120.f), Screen, true);
	const float Scale = UWidgetLayoutLibrary::GetViewportScale(this);
	const FVector2D L = bFront ? Screen / FMath::Max(0.01f, Scale) : FVector2D::ZeroVector;
	const float Margin = 110.f;
	const bool bOnScreen = bFront && L.X > Margin && L.X < Size.X - Margin && L.Y > Margin && L.Y < Size.Y - Margin;
	// (the mandir: the waypoint's diamond never over a murti)
	const ULGMandir* Md = Mode->FindMandir();
	if (bOnScreen && Md && Md->MurtiCovers(PC, FBox2D(FVector2D(L.X / Size.X - 0.03f, L.Y / Size.Y - 0.03f), FVector2D(L.X / Size.X + 0.03f, L.Y / Size.Y + 0.06f))))
	{
		ArrowPanel->SetVisibility(ESlateVisibility::Collapsed);
		HideMarker();
		return;
	}
	if (bOnScreen)
	{
		ArrowPanel->SetVisibility(ESlateVisibility::Collapsed);
		// the waypoint: the diamond over the goal, the metres to it under the diamond
		if (MarkerDot && MarkerText)
		{
			if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(MarkerDot->Slot)) S->SetPosition(L);
			if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(MarkerText->Slot)) S->SetPosition(L + FVector2D(0.f, 18.f));
			MarkerText->SetText(FText::FromString(FString::Printf(TEXT("%d m"), FMath::RoundToInt(FVector::Dist(Target, Arin->GetActorLocation()) / 100.f))));
			const float Op = 0.75f + 0.25f * static_cast<float>(FMath::Abs(FMath::Sin(GetWorld()->GetRealTimeSeconds() * 2.0)));
			MarkerDot->SetRenderOpacity(Op);
			MarkerDot->SetVisibility(ESlateVisibility::HitTestInvisible);
			MarkerText->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		return;
	}
	HideMarker();
	// the direction on the screen: right is +x, up is -y (behind the lens: its own sideways sense, pointed down the side)
	FVector2D Dir(Local.Y, -Local.Z);
	if (!bFront) Dir = FVector2D(Local.Y >= 0.f ? 1.f : -1.f, 0.35f);
	Dir = Dir.GetSafeNormal();
	if (Dir.IsNearlyZero()) Dir = FVector2D(1.f, 0.f);
	const FVector2D C = Size * 0.5f;
	const float Rx = C.X - Margin, Ry = C.Y - Margin;
	const float T = 1.f / FMath::Max(FMath::Abs(Dir.X) / Rx, FMath::Abs(Dir.Y) / Ry);
	const FVector2D At = C + Dir * T;
	if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(ArrowPanel->Slot)) S->SetPosition(At);
	ArrowPanel->SetRenderTransformAngle(FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X)));
	ArrowPanel->SetRenderOpacity(0.6f + 0.4f * static_cast<float>(FMath::Abs(FMath::Sin(GetWorld()->GetRealTimeSeconds() * 3.0))));
	ArrowPanel->SetVisibility(ESlateVisibility::HitTestInvisible);
}

// (COMBAT-DEPTH-REPORT 4.6): a small blue-white bracket on what PULL will take, before the press: four corners
// round the foe's chest, or tighter and pulsing round its open weak point (a Wickeye's lens, a boss's glow)
void ALGHUD::DrawPullMarker()
{
	APlayerController* PC = GetOwningPlayerController();
	ALGCharacter* Arin = PC ? Cast<ALGCharacter>(PC->GetPawn()) : nullptr;
	if (!Arin || !Arin->GetCombo() || Arin->IsCinematic() || Arin->IsFinisherScene() || Arin->IsMenuOpen()) return;
	if (const ALGGameMode* Mode = GetWorld()->GetAuthGameMode<ALGGameMode>(); Mode && Mode->GetDirector() && Mode->GetDirector()->InCutscene()) return;
	if (PC->PlayerCameraManager && PC->PlayerCameraManager->FadeAmount > 0.4f) return;
	DrawLensCue(PC, Arin);
	// (no arrows at the edges of a shot of the film: nothing there can reach him)
	const ALGDrumback* Db = ALGDrumback::Find(GetWorld());
	if (!Db || !Db->OwnsLens()) DrawThreatEdges(PC, Arin);
	if (Db && Db->HoldsArin()) return;
	bool bWeak = false;
	const ALGEnemy* E = Arin->GetCombo()->GetPullMarker(bWeak);
	if (!E || E->IsHidden()) return;
	const FVector At = bWeak ? E->GetWeakPointLocation() : E->GetActorLocation() + FVector(0, 0, 35.f);
	FVector CamLoc; FRotator CamRot;
	PC->GetPlayerViewPoint(CamLoc, CamRot);
	if (FVector::DotProduct(CamRot.Vector(), At - CamLoc) < 50.f) return;
	const FVector S = Canvas->Project(At);
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	if (S.X < 0.f || S.Y < 0.f || S.X > W || S.Y > H) return;
	const float Ui = H / 1080.f;
	const float Dist = FVector::Dist(CamLoc, At);
	const float Body = E->IsBoss() ? 1.6f : 1.f;
	float Half = FMath::Clamp(95.f * 700.f / FMath::Max(Dist, 100.f) * Body, 22.f, 120.f) * Ui;
	if (bWeak) Half = FMath::Clamp(Half * 0.45f, 16.f * Ui, 46.f * Ui);
	const float Arm = Half * 0.42f, T = FMath::Max(2.f, 3.f * Ui);
	const float Pulse = bWeak ? 0.75f + 0.25f * FMath::Abs(FMath::Sin(GetWorld()->GetRealTimeSeconds() * 7.f)) : 0.8f;
	const FLinearColor C(0.72f * Pulse + 0.2f, 0.88f * Pulse + 0.1f, 1.f, bWeak ? 1.f : 0.85f);
	for (int32 Sx = -1; Sx <= 1; Sx += 2)
		for (int32 Sy = -1; Sy <= 1; Sy += 2)
		{
			const float X = S.X + Sx * Half, Y = S.Y + Sy * Half;
			DrawLine(X, Y, X - Sx * Arm, Y, C, T);
			DrawLine(X, Y, X, Y - Sy * Arm, C, T);
		}
}

void ALGHUD::DrawThreatEdges(const APlayerController* PC, const ALGCharacter* Arin)
{
	const ULGAttackTokenSubsystem* Foes = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>();
	if (!Foes) return;
	FVector CamLoc; FRotator CamRot;
	PC->GetPlayerViewPoint(CamLoc, CamRot);
	const float W = Canvas->ClipX, H = Canvas->ClipY, Ui = H / 1080.f, Margin = 70.f * Ui;
	const float Pulse = 0.65f + 0.35f * FMath::Abs(FMath::Sin(GetWorld()->GetRealTimeSeconds() * 10.f));
	const FLinearColor Red(1.f, 0.18f, 0.12f, 0.95f * Pulse);
	for (const ALGEnemy* E : Foes->GetAlive())
	{
		if (!E || E->IsHidden() || !E->IsPressing() || FVector::Dist2D(E->GetActorLocation(), Arin->GetActorLocation()) > E->ArrowReach()) continue;
		const FVector At = E->GetActorLocation() + FVector(0.f, 0.f, 60.f);
		const FVector Local = CamRot.UnrotateVector(At - CamLoc);
		if (Local.X > 50.f)
		{
			const FVector S = Canvas->Project(At);
			if (S.X > Margin && S.Y > Margin && S.X < W - Margin && S.Y < H - Margin) continue; // on screen: its own tell shows
		}
		// toward it on the screen (behind the lens: down the side it is on)
		FVector2D Dir(Local.Y, -Local.Z * 0.3f);
		if (Local.X <= 50.f) Dir = FVector2D(Local.Y >= 0.f ? 1.f : -1.f, 0.6f);
		Dir = Dir.GetSafeNormal();
		if (Dir.IsNearlyZero()) Dir = FVector2D(0.f, 1.f);
		const FVector2D C(W * 0.5f, H * 0.5f);
		const float T = 1.f / FMath::Max(FMath::Abs(Dir.X) / (C.X - Margin), FMath::Abs(Dir.Y) / (C.Y - Margin));
		const FVector2D Tip = C + Dir * T, Side(-Dir.Y, Dir.X);
		const float L = 34.f * Ui, Wd = 22.f * Ui, Th = FMath::Max(3.f, 5.f * Ui);
		const FVector2D A = Tip - Dir * L + Side * Wd, B = Tip - Dir * L - Side * Wd;
		DrawLine(A.X, A.Y, Tip.X, Tip.Y, Red, Th);
		DrawLine(B.X, B.Y, Tip.X, Tip.Y, Red, Th);
	}
}

void ALGHUD::DrawLensCue(const APlayerController* PC, const ALGCharacter* Arin)
{
	if (!ALGEnemy::R36Combat()) return;
	const ULGAttackTokenSubsystem* Foes = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>();
	if (!Foes) return;
	FVector CamLoc; FRotator CamRot;
	PC->GetPlayerViewPoint(CamLoc, CamRot);
	const float W = Canvas->ClipX, H = Canvas->ClipY, Ui = H / 1080.f;
	const float Pulse = 0.6f + 0.4f * FMath::Abs(FMath::Sin(GetWorld()->GetRealTimeSeconds() * 9.f));
	for (const ALGEnemy* E : Foes->GetAlive())
	{
		if (!E || E->IsHidden() || !E->IsLensOpen() || FVector::Dist2D(E->GetActorLocation(), Arin->GetActorLocation()) > 2000.f) continue;
		const FVector At = E->GetLensLocation();
		const bool bFront = FVector::DotProduct(CamRot.Vector(), At - CamLoc) > 50.f;
		const FVector S = bFront ? Canvas->Project(At) : FVector::ZeroVector;
		const FLinearColor C(1.f, 0.42f * Pulse + 0.2f, 0.08f, 0.95f);
		if (bFront && S.X > 0.f && S.Y > 0.f && S.X < W && S.Y < H)
		{
			// the lens as an orange diamond over everything, so it reads through Arin's body
			const float R = 13.f * Ui * (0.85f + 0.3f * Pulse), T = FMath::Max(2.f, 3.f * Ui);
			DrawLine(S.X, S.Y - R, S.X + R, S.Y, C, T); DrawLine(S.X + R, S.Y, S.X, S.Y + R, C, T);
			DrawLine(S.X, S.Y + R, S.X - R, S.Y, C, T); DrawLine(S.X - R, S.Y, S.X, S.Y - R, C, T);
			continue;
		}
		// off the screen: an arrow on the frame's edge, toward it (by its direction in the camera's flat plane)
		const FVector Local = CamRot.UnrotateVector(At - CamLoc);
		FVector2D Dir(static_cast<float>(Local.Y), static_cast<float>(-Local.Z * 0.5f));
		if (Local.X < 0.f && FMath::Abs(Dir.X) < 1.f) Dir.X = Dir.X >= 0.f ? 1.f : -1.f;
		Dir = Dir.GetSafeNormal();
		if (Dir.IsNearlyZero()) continue;
		const FVector2D Mid(W * 0.5f, H * 0.5f);
		const float Mx = W * 0.5f - 70.f * Ui, My = H * 0.5f - 90.f * Ui;
		const float K = FMath::Min(Mx / FMath::Max(0.001f, FMath::Abs(Dir.X)), My / FMath::Max(0.001f, FMath::Abs(Dir.Y)));
		const FVector2D Tip = Mid + Dir * K;
		const FVector2D Side(-Dir.Y, Dir.X);
		const float L = 34.f * Ui, Wd = 20.f * Ui, T = FMath::Max(2.f, 4.f * Ui);
		const FVector2D B1 = Tip - Dir * L + Side * Wd, B2 = Tip - Dir * L - Side * Wd;
		DrawLine(Tip.X, Tip.Y, B1.X, B1.Y, C, T);
		DrawLine(Tip.X, Tip.Y, B2.X, B2.Y, C, T);
	}
}
