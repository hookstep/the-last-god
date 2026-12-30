// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGMenu.h"
#include "LGAutoPreset.h"
#include "LGKeyNames.h"
#include "HAL/IConsoleManager.h"
#include "DeviceProfiles/DeviceProfile.h"
#include "DeviceProfiles/DeviceProfileManager.h"
#include "LGCore/LGDifficulty.h"
#include "LGReview.h"
#include "LGCore/LGReviewRule.h"
#include "LGReminderRuntime.h"
#include "LGCore/LGReminder.h"
#include "LGAudio.h"
#include "Misc/App.h"
#include "LastGod.h"
#include "LGCharacter.h"
#include "LGData.h"
#include "LGGameMode.h"
#include "LGGameplay.h"
#include "LGHUD.h"
#include "LGSave.h"
#include "LGTouch.h"
#include "LGMusic.h"
#include "LGCore/LGMoveTable.h"
#include "LGCore/LGBook.h"
#include "LGCore/LGControlsWire.h"
#include "LGCore/LGGuides.h"
#include "LGCore/LGNotices.h"
#include "LGCore/LGTier.h"
#include "LGCore/LGStore.h"
#include "LGCore/LGShop.h"
#include "LGShopRuntime.h"
#include "LGWarpScreen.h"
#include "LGCore/LGWarp.h"
#include "LGCore/LGGraphics.h"
#include "LGCore/LGGraphicsPreset.h"
#include "LGCore/LGControls.h"
#include "LGCore/LGMenuLayout.h"
#include "LGCore/LGMenuValues.h"
#include "LGCore/LGDeath.h"
#include "LGCore/LGPhone.h"
#include "LGCore/LGFlow.h"
#include "HAL/PlatformApplicationMisc.h"
#include "GenericPlatform/GenericApplication.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "LGPacks.h"
#include "LGTutorial.h"
#include "TimerManager.h"
#include "Engine/World.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontMeasure.h"
#include "ImageUtils.h"
#include "Rendering/SlateRenderer.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "LGAccountRuntime.h"
#include "LGEventsRuntime.h"
#include "LGEnemy.h"
#include "LGHelpRuntime.h"
#include "LGCore/LGEvents.h"
#include "LGIntegrityRuntime.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

// Book Two Chapter I's Drumback straight from Chapter Select (QA: a development build, or -devQA): its beat, "drumback"
namespace LGMenuQA
{
	static const TCHAR* DrumbackRow = TEXT("Book Two \u00B7 Chapter I \u00B7 The Drumback (QA)");
	static bool DrumbackRowOn()
	{
#if !UE_BUILD_SHIPPING
		return true;
#else
		return FParse::Param(LGLaunch::Line(), TEXT("devQA"));
#endif
	}
}

namespace
{
	// a device that draws a smaller backbuffer (r.MobileContentScaleFactor under 1: the Mali-G57 HD tier's 0.75)
	// upscales the UI and softens the small print; the touch footer is drawn larger and brighter there (the tablet gate's
	// OCR read the soft 13 sp hint at 0.75 as two rows drawn over each other on the title and Graphics pages)
	bool SoftBackbuffer()
	{
		static const IConsoleVariable* ContentScale = IConsoleManager::Get().FindConsoleVariable(TEXT("r.MobileContentScaleFactor"));
		const float CS = ContentScale ? ContentScale->GetFloat() : 0.f;
		return CS > 0.f && CS < 0.99f;
	}

	const TCHAR* Quality[] = { TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Epic") };
	const TCHAR* ChapterStarts[] = { TEXT("arrival"), TEXT("dawn"), TEXT("snowline"), TEXT("foot"), TEXT("gate"), TEXT("adit"), TEXT("road"), TEXT("rim"), TEXT("descent"), TEXT("summer") };

	UTextBlock* Text(UWidgetTree* Tree, UCanvasPanel* Root, FName Name, int32 Size, const FVector2D& Pos, const FVector2D& Align)
	{
		UTextBlock* T = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
		FSlateFontInfo F = T->GetFont();
		F.Size = Size;
		T->SetFont(F);
		UCanvasPanelSlot* S = Root->AddChildToCanvas(T);
		S->SetAnchors(FAnchors(0.5f, 0.5f));
		S->SetPosition(Pos);
		S->SetAlignment(Align);
		S->SetAutoSize(true);
		return T;
	}

	ULGSaveSubsystem* Saves(const UObject* O) { return O->GetWorld()->GetGameInstance()->GetSubsystem<ULGSaveSubsystem>(); }

	ULGTouchWidget* TouchOf(const UUserWidget* W)
	{
		const APlayerController* PC = W ? W->GetOwningPlayer() : nullptr;
		const ALGHUD* H = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
		return H ? H->GetTouch() : nullptr;
	}

	UImage* Box(UWidgetTree* Tree, UCanvasPanel* Root, FName Name, const FLinearColor& Color)
	{
		UImage* I = Tree->ConstructWidget<UImage>(UImage::StaticClass(), Name);
		I->SetColorAndOpacity(Color);
		UCanvasPanelSlot* S = Root->AddChildToCanvas(I);
		S->SetAnchors(FAnchors(0.5f, 0.5f));
		S->SetAlignment(FVector2D(0.f, 0.f));
		return I;
	}

	// (the Simple Controls page has 21 rows since the six assist rows: at 16 its last five, Shake, Practice language,
	// Customize controls, Reset button layout and Back, were never drawn, and Customize controls could not be reached)
	constexpr int32 MaxRows = 24;

	// (the menu's rows were too small for a thumb): Slate units to a dp on this screen, from the panel's real density
	// (Android's densityDpi, the iPhone's points) and Slate's own DPI scale; 400 dpi when the platform cannot say
	int32 DpiOf()
	{
		int32 Dpi = 0;
		if (FPlatformApplicationMisc::GetPhysicalScreenDensity(Dpi) == EScreenPhysicalAccuracy::Unknown || Dpi < 100) Dpi = 400;
#if !UE_BUILD_SHIPPING
		FParse::Value(LGLaunch::Line(), TEXT("devMenuDpi="), Dpi);
#endif
		return Dpi;
	}
	double ScreenShortPx(const UObject* W)
	{
#if PLATFORM_ANDROID || PLATFORM_IOS
		static double Cached = 0.0;
		if (Cached <= 0.0)
		{
			FDisplayMetrics M;
			FDisplayMetrics::RebuildDisplayMetrics(M);
			Cached = FMath::Min(M.PrimaryDisplayWidth, M.PrimaryDisplayHeight);
		}
		if (Cached > 100.0) return Cached;
#endif
		const FVector2D Px = UWidgetLayoutLibrary::GetViewportSize(W);
		return FMath::Min(Px.X, Px.Y);
	}
	float UnitsPerDp(const UObject* W)
	{
		int32 Dpi = 0;
		if (FPlatformApplicationMisc::GetPhysicalScreenDensity(Dpi) == EScreenPhysicalAccuracy::Unknown || Dpi < 100) Dpi = 400;
#if !UE_BUILD_SHIPPING
		// (QA on the Mac: -devTouch -devMenuDpi=<a phone's dpi> lays the menu out as on that phone)
		FParse::Value(LGLaunch::Line(), TEXT("devMenuDpi="), Dpi);
#endif
		const float SlateScale = FMath::Max(0.1f, UWidgetLayoutLibrary::GetViewportScale(W));
		return (Dpi / 160.f) / SlateScale;
	}
	FVector2D ScreenUnits(const UObject* W)
	{
		const float SlateScale = FMath::Max(0.1f, UWidgetLayoutLibrary::GetViewportScale(W));
		const FVector2D Px = UWidgetLayoutLibrary::GetViewportSize(W);
		return Px.X > 1.0 ? Px / SlateScale : FVector2D(1920.f, 1080.f);
	}
	// (an iPhone 16: the pause and death pages under the island): the safe area in this menu's Slate units.
	// The display metrics are backbuffer pixels (UE multiplies iOS's safeAreaInsets by the content scale factor); a Slate
	// unit is GeomScale of them (the same route as ULGTouchWidget::SafeArea)
	float QaMenuAge = 0.f; // (seconds the open page is up, for -devMenuSafeAfter)
	LGCore::MenuLayout::FInsets SafeInsets(const UObject* W, float GeomScale)
	{
		LGCore::MenuLayout::FInsets I;
		if (!FSlateApplication::IsInitialized()) return I;
		const float Sc = GeomScale > 0.01f ? GeomScale : FMath::Max(0.1f, UWidgetLayoutLibrary::GetViewportScale(W));
		FDisplayMetrics M;
		FSlateApplication::Get().GetCachedDisplayMetrics(M);
		I.L = FMath::Max(0.f, static_cast<float>(M.TitleSafePaddingSize.X) / Sc);
		I.T = FMath::Max(0.f, static_cast<float>(M.TitleSafePaddingSize.Y) / Sc);
		I.R = FMath::Max(0.f, static_cast<float>(M.TitleSafePaddingSize.Z) / Sc);
		I.B = FMath::Max(0.f, static_cast<float>(M.TitleSafePaddingSize.W) / Sc);
#if !UE_BUILD_SHIPPING
		// (QA on the Mac, which has no island: -devMenuSafe=162x58, Slate units at the sides and the bottom, stands in for an
		// iPhone 16's; -devMenuSafeAfter=2 says them only two seconds after the page is up, as iOS does on a cold start)
		static FString Qa;
		static float QaAfter = 0.f;
		static const bool bQa = FParse::Value(LGLaunch::Line(), TEXT("devMenuSafe="), Qa) && (FParse::Value(LGLaunch::Line(), TEXT("devMenuSafeAfter="), QaAfter) || true);
		FString Side, Bottom;
		if (bQa && Qa.Split(TEXT("x"), &Side, &Bottom))
		{
			const bool bSaid = QaMenuAge >= QaAfter;
			I.L = I.R = bSaid ? FCString::Atof(*Side) : 0.f;
			I.B = bSaid ? FCString::Atof(*Bottom) : 0.f;
			I.T = 0.f;
		}
#endif
		return I;
	}
	LGCore::Death::FSafe SafeUnits(const UObject* W, float GeomScale)
	{
		const LGCore::MenuLayout::FInsets I = SafeInsets(W, GeomScale);
		LGCore::Death::FSafe S;
		S.L = I.L; S.T = I.T; S.R = I.R; S.B = I.B;
		return S;
	}
	// he fell at Veyr (part 1's boss stage)
	bool AtVeyr(const UObject* Ctx)
	{
		const ALGGameMode* M = Ctx && Ctx->GetWorld() ? Ctx->GetWorld()->GetAuthGameMode<ALGGameMode>() : nullptr;
		return M && !M->IsDirected() && M->GetStage() == ELGStage::Boss;
	}
	constexpr float RowsTop = -220.f, RowsLeft = -470.f;
	// a phone's help line: its top
	float HintTop(const LGCore::MenuLayout::FLayout& L) { return SoftBackbuffer() ? L.HintY - 0.4f * L.HintPt * 4.f / 3.f : L.HintY; }
	const TCHAR* NoticesFile = TEXT("Data/THIRD_PARTY_NOTICES.txt");
	// where the notices stand on this screen and at what size: what their pages were made for
	struct FNoticesPlace
	{
		LGCore::Guides::FNoticesBox Box;
		int32 Pt = 0;
		float Scale = 0.f;
		bool Is(const FNoticesPlace& O) const
		{
			return Pt == O.Pt && Box.Lines == O.Box.Lines && FMath::IsNearlyEqual(Scale, O.Scale, 0.001f) && FMath::IsNearlyEqual(Box.X, O.Box.X, 0.5f)
				&& FMath::IsNearlyEqual(Box.Y, O.Box.Y, 0.5f) && FMath::IsNearlyEqual(Box.Room, O.Box.Room, 0.5f);
		}
	};
	FNoticesPlace GNotices;
}

// the pages are made of the lines as they are drawn (LGCore::Guides::NoticePages), as many as this screen holds, and
// made anew when it changes
const TArray<FString>& ULGMenuWidget::NoticePages() const
{
	namespace ML = LGCore::MenuLayout;
	const bool bMeasure = BodyText && FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer();
	const TSharedPtr<FSlateFontMeasure> Measure = bMeasure ? FSlateApplication::Get().GetRenderer()->GetFontMeasureService().ToSharedPtr() : nullptr;
	const bool bTouch = LGTouch::IsOn();
	FNoticesPlace Now;
	Now.Scale = bTouch && LayoutScale > 0.01f ? LayoutScale : FMath::Max(0.1f, UWidgetLayoutLibrary::GetViewportScale(this));
	FSlateFontInfo Font;
	if (BodyText) Font = BodyText->GetFont();
	// (measured at the scale it is drawn at: the letters' widths are rounded there)
	auto Width = [&](const FString& T, int32 Pt) -> float
	{
		if (!Measure) return ML::EstTextWidth(T.Len(), Pt);
		Font.Size = Pt;
		return static_cast<float>(Measure->Measure(T, Font, Now.Scale).X) / Now.Scale;
	};
	auto LineHeight = [&](int32 Pt) -> float
	{
		if (!Measure) return Pt * 4.f / 3.f * 1.2f + 1.f;
		Font.Size = Pt;
		return static_cast<float>(Measure->GetMaxCharacterHeight(Font, Now.Scale)) / Now.Scale + static_cast<float>(FMath::Abs(BodyText->GetShadowOffset().Y)); // (FSlateTextRun::GetMaxHeight)
	};
	if (bTouch)
	{
		const ML::FLayout L = TouchLayout(2); // (Next page, Back)
		Now.Pt = ML::FontFor(LGCore::Guides::NoticesSp, L.UnitsPerDp);
		Now.Box = LGCore::Guides::NoticesOnPhone(L, Width(TEXT("Next page   (88 / 88)"), L.RowPt), HintTop(L), Now.Pt, LineHeight(Now.Pt));
	}
	else
	{
		Now.Pt = LGCore::Guides::MenuBodyPt(true);
		Now.Box = LGCore::Guides::NoticesOnDesktop(static_cast<float>(ScreenUnits(this).X) * 0.5f, LineHeight(Now.Pt));
	}
	if (Notices.Num() == 0 || !Now.Is(GNotices))
	{
		GNotices = Now;
		Notices.Reset();
		static FString Text; // (read once)
		if (Text.IsEmpty()) FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / NoticesFile));
		for (const std::string& One : LGCore::Guides::NoticePages(TCHAR_TO_UTF8(*Text), Now.Box.Room, Now.Box.Lines, [&](const std::string& T) { return Width(UTF8_TO_TCHAR(T.c_str()), Now.Pt); }))
			Notices.Add(UTF8_TO_TCHAR(One.c_str()));
		if (Notices.Num() == 0) Notices.Add(TEXT("The third-party notices are in THIRD_PARTY_NOTICES.txt, in the game's data."));
	}
	return Notices;
}

const TArray<TPair<FName, FString>>& ULGMenuWidget::Rebindable()
{
	static const TArray<TPair<FName, FString>> A = {
		{ TEXT("IA_Light"), TEXT("Light attack") }, { TEXT("IA_Heavy"), TEXT("Heavy attack") }, { TEXT("IA_Jump"), TEXT("Jump") }, { TEXT("IA_Roll"), TEXT("Roll") },
		{ TEXT("IA_Guard"), TEXT("Shackle Guard") }, { TEXT("IA_Fury"), TEXT("Ash Fury") }, { TEXT("IA_Pull"), TEXT("Interact / Tether Pull") },
		{ TEXT("IA_Surge"), TEXT("Ember Surge") }, { TEXT("IA_Lock"), TEXT("Lock on") }, { TEXT("IA_Swap"), TEXT("Swap weapon") }, { TEXT("IA_Walk"), TEXT("Walk") } };
	return A;
}

TSharedRef<SWidget> ULGMenuWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("MenuRoot"));
		WidgetTree->RootWidget = Root;
		Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("MenuBack"));
		Panel->SetBrushColor(FLinearColor(0.01f, 0.009f, 0.008f, 0.86f));
		UCanvasPanelSlot* S = Root->AddChildToCanvas(Panel);
		S->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		S->SetOffsets(FMargin(0.f));
		// the title screen's band: solid behind the text, then fading out across the screen in thin steps (smoothstep)
		constexpr int32 Steps = 32;
		for (int32 I = 0; I <= Steps; ++I)
		{
			const float A0 = I == 0 ? 0.f : 0.38f + 0.42f * (I - 1) / Steps, A1 = 0.38f + 0.42f * I / Steps;
			const float T = I == 0 ? 0.f : (I - 0.5f) / Steps;
			UImage* F = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), *FString::Printf(TEXT("MenuFade%d"), I));
			F->SetColorAndOpacity(FLinearColor(0.008f, 0.007f, 0.006f, 0.68f * (1.f - FMath::SmoothStep(0.f, 1.f, T))));
			UCanvasPanelSlot* FS = Root->AddChildToCanvas(F);
			FS->SetAnchors(FAnchors(A0, 0.f, A1, 1.f));
			FS->SetOffsets(FMargin(0.f));
			F->SetVisibility(ESlateVisibility::Collapsed);
			Fade.Add(F);
		}
		for (int32 I = 0; I < LGCore::Preset::Count; ++I)
		{
			RowPlates.Add(Box(WidgetTree, Root, *FString::Printf(TEXT("MenuRowPlate%d"), I), FLinearColor(1.f, 0.9f, 0.78f, 0.075f)));
			RowPlates.Last()->SetVisibility(ESlateVisibility::Collapsed);
		}
		SelBand = Box(WidgetTree, Root, TEXT("MenuSelBand"), FLinearColor(0.95f, 0.55f, 0.22f, 0.16f));
		SelBar = Box(WidgetTree, Root, TEXT("MenuSelBar"), FLinearColor(1.f, 0.56f, 0.2f, 0.95f));
		TitleText = Text(WidgetTree, Root, TEXT("MenuTitle"), 34, FVector2D(RowsLeft, -300.f), FVector2D(0.f, 0.f));
		for (int32 I = 0; I < MaxRows; ++I) RowTexts.Add(Text(WidgetTree, Root, *FString::Printf(TEXT("MenuRow%d"), I), 18, FVector2D(RowsLeft + 18.f, RowsTop + I * 42.f), FVector2D(0.f, 0.f)));
		// a device that draws a smaller backbuffer (r.MobileContentScaleFactor under 1: the Mali-G57's 0.75) softens
		// the small print; the body and the footer two points larger and the footer brighter there (the tablet gate's OCR
		// read the 11/12 pt lines at 0.75 as rows drawn over each other)
		static const IConsoleVariable* ContentScale = IConsoleManager::Get().FindConsoleVariable(TEXT("r.MobileContentScaleFactor"));
		const float CS = ContentScale ? ContentScale->GetFloat() : 0.f;
		const bool bSoft = CS > 0.f && CS < 0.99f;
		const int32 Small = bSoft ? 2 : 0;
		BodyText = Text(WidgetTree, Root, TEXT("MenuBody"), 11 + Small, FVector2D(-40.f, -220.f), FVector2D(0.f, 0.f));
		HintText = Text(WidgetTree, Root, TEXT("MenuHint"), LGCore::Guides::MenuSmallPt + Small, FVector2D(RowsLeft, LGCore::Guides::MenuFooterY), FVector2D(0.f, 0.f));
		PreviewArt = Box(WidgetTree, Root, TEXT("MenuPreviewArt"), FLinearColor::White);
		PreviewLine = Text(WidgetTree, Root, TEXT("MenuPreviewLine"), 14 + Small, FVector2D(0.f, 0.f), FVector2D(1.f, 1.f)); // (set by its right end: never past the strip's edge)
		PreviewLine->SetText(FText::FromString(UTF8_TO_TCHAR(LGCore::Shop::BookTwoPreviewLine)));
		PreviewLine->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.78f, 0.5f)));
		PreviewLine->SetShadowOffset(FVector2D(1.f, 1.f));
		PreviewLine->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.75f));
		PreviewArt->SetVisibility(ESlateVisibility::Collapsed);
		PreviewLine->SetVisibility(ESlateVisibility::Collapsed);
		NextArt = Box(WidgetTree, Root, TEXT("MenuNextArt"), FLinearColor::White);
		NextArt->SetVisibility(ESlateVisibility::Collapsed);
		// the Shop's preview of the marked cosmetic (placed by PlaceShopPreview)
		ShopSwatchBack = Box(WidgetTree, Root, TEXT("MenuShopSwatchBack"), FLinearColor::Black);
		ShopSwatch = Box(WidgetTree, Root, TEXT("MenuShopSwatch"), FLinearColor::White);
		ShopArt = Box(WidgetTree, Root, TEXT("MenuShopArt"), FLinearColor::White);
		ShopName = Text(WidgetTree, Root, TEXT("MenuShopName"), 14 + Small, FVector2D(0.f, 0.f), FVector2D(1.f, 1.f)); // (set by its right end, as the paywall's line)
		ShopCardText = Text(WidgetTree, Root, TEXT("MenuShopCard"), 12 + Small, FVector2D(0.f, 0.f), FVector2D(0.f, 0.f));
		ShopName->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.78f, 0.5f)));
		ShopCardText->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.93f, 0.84f)));
		for (UTextBlock* T : { ShopName.Get(), ShopCardText.Get() })
		{
			T->SetShadowOffset(FVector2D(1.f, 1.f));
			T->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.75f));
			T->SetVisibility(ESlateVisibility::Collapsed);
		}
		for (UImage* I : { ShopSwatchBack.Get(), ShopSwatch.Get(), ShopArt.Get() }) I->SetVisibility(ESlateVisibility::Collapsed);
		MovesPanel = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("MenuMoves"));
		if (UCanvasPanelSlot* MS = Root->AddChildToCanvas(MovesPanel))
		{
			MS->SetAnchors(FAnchors(0.5f, 0.5f));
			MS->SetPosition(FVector2D(-40.f, 0.f));
			MS->SetSize(FVector2D(0.f, 0.f));
		}
		MovesPanel->SetVisibility(ESlateVisibility::Collapsed);
		TitleText->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.78f, 0.5f)));
		HintText->SetColorAndOpacity(FSlateColor(bSoft ? FLinearColor(0.78f, 0.78f, 0.78f) : FLinearColor(0.6f, 0.6f, 0.6f)));
		for (UTextBlock* T : { TitleText.Get(), BodyText.Get(), HintText.Get() })
		{
			T->SetShadowOffset(FVector2D(1.f, 1.f));
			T->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.7f));
		}
		SetIsFocusable(true);
	}
	return Super::RebuildWidget();
}

bool ULGMenuWidget::IsBackdrop() const
{
	const ALGGameMode* M = GetWorld() ? GetWorld()->GetAuthGameMode<ALGGameMode>() : nullptr;
	return M && M->IsMenuBackdrop() && Page != ELGMenuPage::Pause && !Stack.Contains(ELGMenuPage::Pause);
}

void ULGMenuWidget::SetPlayHud(bool bShown)
{
	// the objective, the bars and the orb count drew over the title screen
	const APlayerController* PC = GetOwningPlayer();
	const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
	if (ULGHudWidget* W = Hud ? Hud->GetWidget() : nullptr) W->SetVisibility(bShown ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
}

// the death pages' note pushed the hint off (ShowTouchLayout)
static bool GHintGivesWay = false;
// each row's right end as drawn on the phone layout (ShowTouchLayout), from the centre: a tap there takes the row
static TArray<float> GRowRight;
// and each setting's "< value >" as drawn: its middle, from the centre, and its width (0: the row holds no setting). A tap left
// of the middle turns it down, right of it up: on two lines the value stands at the left, under its name (ML::ValueMid)
static TArray<FVector2D> GRowValue;
// the page's rows in plain words, as last drawn (a row on two lines is drawn with a break in it)
static TArray<FString> GRowWords;

// the Graphics preset page shows while no choice is saved, on a phone (or the Mac with -devTouch), never to a bot
static bool ShowGraphicsSetup()
{
#if PLATFORM_ANDROID || PLATFORM_IOS
	const bool bPhone = true;
#else
	const bool bPhone = LGTouch::IsOn();
#endif
	return bPhone && LGCore::Preset::ShowSetup(LGCore::Preset::Clamp(ULGSaveSubsystem::SavedPreset()), ULGTutorialSubsystem::IsAutomatedRun());
}

// the preset the first-launch page marks for this device (LGCore::Preset::Recommend)
static LGCore::Preset::EPreset RecommendedPreset()
{
	const UDeviceProfile* Active = UDeviceProfileManager::Get().GetActiveProfile();
	const FString Profile = Active ? Active->GetName() : FString();
	const int32 MemoryGB = static_cast<int32>((FPlatformMemory::GetConstants().TotalPhysical + (512ull << 20)) >> 30);
	return LGCore::Preset::ShownAs(LGCore::Preset::Recommend(TCHAR_TO_UTF8(*Profile), MemoryGB, PLATFORM_IOS != 0), ULGSaveSubsystem::PresetPhone());
}

// a preset's row that would change nothing on this phone (LGCore::Preset::Offered): grey, passed over by keys and pad,
// refused under a finger
static bool RowIsHeld(ELGMenuPage Page, const FString& Row)
{
	return (Page == ELGMenuPage::GraphicsSetup || Page == ELGMenuPage::Graphics) && LGCore::Preset::RowHeld(TCHAR_TO_UTF8(*Row), ULGSaveSubsystem::PresetPhone());
}

// the first launch of an install (no preset saved, no save, never asked how to fight) starts the game at once:
// LGCore::Preset::QuickStart. Same phone-only gate as the Graphics page it stands in for
static bool QuickStartNow(const ULGSaveSubsystem* S)
{
#if PLATFORM_ANDROID || PLATFORM_IOS
	const bool bPhone = true;
#else
	const bool bPhone = LGTouch::IsOn();
#endif
	return bPhone && S && S->GetSettings() && !FParse::Param(LGLaunch::Line(), TEXT("devNoMenu"))
		&& LGCore::Preset::QuickStart(LGCore::Preset::Clamp(ULGSaveSubsystem::SavedPreset()), S->HasSave(), S->GetSettings()->bDifficultyAsked, ULGTutorialSubsystem::IsAutomatedRun());
}

bool ULGMenuWidget::QuickStartFirstLaunch(UWorld* World)
{
	ULGSaveSubsystem* S = World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
	if (!QuickStartNow(S)) return false;
	// the preset this device is recommended and Warrior, both saved here, so it happens once; the Graphics page and the
	// difficulty stay in Settings
	const LGCore::Preset::EPreset Auto = LGCore::Preset::AutoPick(RecommendedPreset());
	S->ApplyPreset(Auto, World);
	LGAutoPreset::MarkOwn(); // (the game's pick, not his: LGCore/LGAutoPreset.h)
	if (!LGCore::Preset::AutoKeepsHD(Auto, PLATFORM_ANDROID != 0, LGPacks::HDCapable(), LGPacks::HDOn())) LGPacks::SetHDUserOn(false);
	// (a new install has nothing to compare: no "new controls" card. Said here, before the new game writes its save:
	// the touch layer reads a save as an existing player and showed the card over the arrival)
	S->GetSettings()->bNewControlsSeen = true;
	S->SetDifficulty(LGCore::Difficulty::Recommended);
	// (he has not chosen it: LGCore/LGHelp.h)
	S->GetSettings()->bDifficultyChosen = false;
	S->SaveSettings();
	UE_LOG(LogLastGod, Log, TEXT("Quick start: first launch, preset %s, %s, straight into the arrival"), UTF8_TO_TCHAR(LGCore::Preset::Name(Auto)), UTF8_TO_TCHAR(LGCore::Difficulty::Name(LGCore::Difficulty::Recommended)));
	S->NewGame();
	return true;
}

bool ULGMenuWidget::OpenLagCard()
{
	if (IsOpen() || LGCore::Preset::ShownAs(LGCore::Preset::Clamp(ULGSaveSubsystem::SavedPreset()), ULGSaveSubsystem::PresetPhone()) <= LGCore::Preset::Smooth) return false;
	Open(ELGMenuPage::LagCard);
	return true;
}

void ULGMenuWidget::OpenPaywallFor(int32 Part, const FString& Checkpoint, bool bChapterEnd)
{
	PaywallPart = Part;
	PaywallCheckpoint = Checkpoint;
	bPaywallChapterEnd = bChapterEnd;
	if (bChapterEnd && IsOpen()) Close();
	Open(ELGMenuPage::Paywall);
	UE_LOG(LogLastGod, Log, TEXT("LGMenu: paywall for part %d (%s): %s"), Part, bChapterEnd ? TEXT("chapter end") : TEXT("menu"), *PageText().Replace(TEXT("\n"), TEXT(" | ")));
}

void ULGMenuWidget::OpenNextPart(int32 EndedPart, int32 NextPart, const FString& Checkpoint)
{
	NextEnded = EndedPart;
	NextTo = NextPart;
	NextCheckpoint = Checkpoint;
	if (IsOpen()) Close();
	Open(ELGMenuPage::NextPart);
	LGEventsRuntime::StageReached(EndedPart, UTF8_TO_TCHAR(LGCore::Flow::CardKey));
	UE_LOG(LogLastGod, Log, TEXT("LGMenu: next-part card, part %d to %d (%s): %s"), EndedPart, NextPart, *Checkpoint, *PageText().Replace(TEXT("\n"), TEXT(" | ")));
}

bool ULGMenuWidget::OpenTryOffer(const FString& Id)
{
	if (IsOpen() || !LGCore::Shop::Find(TCHAR_TO_UTF8(*Id))) return false;
	TryOfferId = Id;
	bTryKept = false;
	Open(ELGMenuPage::TryOffer);
	UE_LOG(LogLastGod, Log, TEXT("LGMenu: try-on card for %s: %s"), *Id, *PageText().Replace(TEXT("\n"), TEXT(" | ")));
	return true;
}

// the cosmetic the Shop page previews now: the marked row's (a product's row, or its try row), on the phone's
// layout and where the strip has its room right of the list
FString ULGMenuWidget::ShopPreviewId() const
{
	if (Page != ELGMenuPage::Shop || !LGTouch::IsOn() || !LGShopRuntime::ShowsBefore()) return FString();
	const std::vector<LGCore::Shop::FRow> SR = LGShopRuntime::ShopRows(ShopTryFor);
	if (Index < 0 || Index >= static_cast<int32>(SR.size())) return FString();
	const std::string Id = LGCore::Shop::PreviewRowId(SR[Index]);
	if (Id.empty()) return FString();
#if PLATFORM_ANDROID || PLATFORM_IOS
	const bool bPhone = true;
#elif !UE_BUILD_SHIPPING
	const bool bPhone = true; // (a Mac's QA touch layer stands in for a phone, as for the paywall's strip)
#else
	const bool bPhone = false;
#endif
	const LGCore::MenuLayout::FLayout L = TouchLayout(static_cast<int32>(SR.size()));
	if (!LGCore::Shop::ShowsItemPreview(LGShopRuntime::Build(), bPhone, L.Cols) || !LGCore::Shop::PreviewFits(L.ListRight(), ShopStrip(L), 16.f * L.UnitsPerDp)) return FString();
	return UTF8_TO_TCHAR(Id.c_str());
}

// the strip's box: at the list area's right edge, which keeps clear of an iPhone's island as the paywall's strip does
LGCore::Shop::FStrip ULGMenuWidget::ShopStrip(const LGCore::MenuLayout::FLayout& L) const
{
	const FVector2D Scr = LayoutSize.X > 100.f ? LayoutSize : ScreenUnits(this);
	return LGCore::Shop::PreviewStrip(static_cast<float>(Scr.X), static_cast<float>(Scr.Y), static_cast<float>(Scr.X) * 0.5f - L.Right, 12.f * L.UnitsPerDp);
}

// (the swatch is what is drawn: the stills were looked for and this build does not have them)
bool ULGMenuWidget::ShopCardInPreview() const
{
	const FString Id = ShopPreviewId();
	return !Id.IsEmpty() && Id == ShopArtFor && !bShopArt;
}

// the previewed cosmetic's stills, looked for once per id (as the next-part card's still); a build without them: the swatch
void ULGMenuWidget::ResolveShopArt()
{
	const FString Id = ShopPreviewId();
	if (Id == ShopArtFor) return;
	ShopArtFor = Id;
	bShopArt = false;
	if (Id.IsEmpty() || !ShopArt) return;
#if !UE_BUILD_SHIPPING
#endif
	if (UTexture2D* Tex = LoadObject<UTexture2D>(nullptr, UTF8_TO_TCHAR(LGCore::Shop::PreviewArt(TCHAR_TO_UTF8(*Id)).c_str()), nullptr, LOAD_NoWarn | LOAD_Quiet)) { ShopArt->SetBrushFromTexture(Tex, false); bShopArt = true; }
}

void ULGMenuWidget::PlaceShopPreview(const LGCore::MenuLayout::FLayout& L)
{
	namespace ML = LGCore::MenuLayout;
	const FString Id = ShopPreviewId();
	if (Id.IsEmpty() || !ShopArt || !ShopSwatch || !ShopSwatchBack || !ShopName || !ShopCardText) return;
	const LGCore::Shop::FPreview V = LGCore::Shop::PreviewOf(TCHAR_TO_UTF8(*Id), bShopArt && Id == ShopArtFor);
	if (!V.bShow) return;
	const float U = L.UnitsPerDp;
	const LGCore::Shop::FStrip B = ShopStrip(L);
	auto SetSize = [](UTextBlock* T, int32 Pt) { FSlateFontInfo F = T->GetFont(); if (F.Size != Pt) { F.Size = Pt; T->SetFont(F); } };
	ShopName->SetText(FText::FromString(UTF8_TO_TCHAR(V.Name.c_str())));
	SetSize(ShopName, ML::FontFor(14.f, U));
	if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(ShopName->Slot)) S->SetPosition(FVector2D(B.X + B.W, B.Y - 6.f * U));
	ShopName->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (V.bArt)
	{
		if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(ShopArt->Slot)) { S->SetPosition(FVector2D(B.X, B.Y)); S->SetSize(FVector2D(B.W, B.H)); }
		ShopArt->SetVisibility(ESlateVisibility::HitTestInvisible);
		return;
	}
	// no stills in this build: a band of the product's colour over a darker box of it, the product's line in the box
	const FLinearColor Tint(V.Swatch[0], V.Swatch[1], V.Swatch[2]);
	const float Band = B.H * LGCore::Shop::SwatchBand, Pad = 8.f * U;
	ShopSwatchBack->SetColorAndOpacity(FLinearColor(Tint.R * LGCore::Shop::SwatchBack, Tint.G * LGCore::Shop::SwatchBack, Tint.B * LGCore::Shop::SwatchBack, 0.96f));
	ShopSwatch->SetColorAndOpacity(Tint);
	if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(ShopSwatchBack->Slot)) { S->SetPosition(FVector2D(B.X, B.Y)); S->SetSize(FVector2D(B.W, B.H)); }
	if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(ShopSwatch->Slot)) { S->SetPosition(FVector2D(B.X, B.Y)); S->SetSize(FVector2D(B.W, Band)); }
	ShopCardText->SetText(FText::FromString(UTF8_TO_TCHAR(V.Card.c_str())));
	SetSize(ShopCardText, ML::FontFor(12.f, U));
	ShopCardText->SetWrapTextAt(B.W - 2.f * Pad);
	if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(ShopCardText->Slot)) S->SetPosition(FVector2D(B.X + Pad, B.Y + Band + Pad));
	ShopSwatchBack->SetVisibility(ESlateVisibility::HitTestInvisible);
	ShopSwatch->SetVisibility(ESlateVisibility::HitTestInvisible);
	ShopCardText->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void ULGMenuWidget::PlaceNextArt(float Margin, float Drop, float BodyLeft, float Gap, float MinWrap)
{
	if (!NextArt) return;
	const FString Key = UTF8_TO_TCHAR(LGCore::Flow::NextArt(NextTo));
	if (Key != NextArtFor)
	{
		NextArtFor = Key;
		UTexture2D* Tex = Key.IsEmpty() ? nullptr : LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/UI/Cards/T_Card_%s.T_Card_%s"), *Key, *Key), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (Tex) NextArt->SetBrushFromTexture(Tex, false); else NextArtFor = FString();
	}
	if (NextArtFor.IsEmpty()) { NextArt->SetVisibility(ESlateVisibility::Collapsed); return; }
	const FVector2D Scr = LayoutSize.X > 100.f ? LayoutSize : ScreenUnits(this);
	const UTexture2D* Tex = Cast<UTexture2D>(NextArt->GetBrush().GetResourceObject());
	const LGCore::Flow::FBox B = LGCore::Flow::NextArtBox(static_cast<float>(Scr.X), static_cast<float>(Scr.Y), Margin, Drop, Tex ? static_cast<float>(Tex->GetSizeX()) : 0.f, Tex ? static_cast<float>(Tex->GetSizeY()) : 0.f);
	if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(NextArt->Slot)) { S->SetPosition(FVector2D(B.X, B.Y)); S->SetSize(FVector2D(B.W, B.H)); }
	NextArt->SetVisibility(ESlateVisibility::HitTestInvisible);
	BodyText->SetWrapTextAt(LGCore::Flow::BodyWrapBeside(BodyLeft, B, Gap, MinWrap));
}

// the pages the game opens over play (LGCore::SkipHold::FPage); one reached from another page was picked by him
bool ULGMenuWidget::ComesByItself() const
{
	if (Page == ELGMenuPage::TryOffer) return true; // (over the title page too it was not he who opened it)
	if (Stack.Num() > 0) return false;
	return Page == ELGMenuPage::Fallen || Page == ELGMenuPage::NextPart || Page == ELGMenuPage::LagCard || Page == ELGMenuPage::NewControls
		|| Page == ELGMenuPage::Download || (Page == ELGMenuPage::Paywall && bPaywallChapterEnd);
}

// its rows come up over the moment in which they take nothing, so that they never look ready before they are
void ULGMenuWidget::FadeRows()
{
	const float A = Calm.Shown();
	if (A == RowsShown) return;
	RowsShown = A;
	for (UTextBlock* T : RowTexts) if (T) T->SetRenderOpacity(A);
	for (UImage* I : { SelBand.Get(), SelBar.Get() }) if (I) I->SetRenderOpacity(A);
}

// the closing card at the end of a part: no page under it, and leaving it leaves the story
bool ULGMenuWidget::IsPartEndOffer() const { return Page == ELGMenuPage::Paywall && bPaywallChapterEnd && Stack.Num() == 0; }

void ULGMenuWidget::Open(ELGMenuPage NewPage)
{
	bHindiJustOn = false;
	if (!IsOpen()) Stack.Reset();
	else Stack.Add(Page);
	// the anonymous events (LGCore/LGEvents.h): the paywall is where the free part ends; the Shop page. Each
	// says which page opened it
	if (NewPage == ELGMenuPage::Paywall && !LGCore::Shop::Sells(LGShopRuntime::Build())) {} // (the closing card is no paid gate)
	else if (NewPage == ELGMenuPage::Paywall)
		LGEventsRuntime::PaidGateSeen(bPaywallChapterEnd ? TEXT("chapter_end") : Page == ELGMenuPage::Main ? TEXT("continue") : Page == ELGMenuPage::BookTwo ? TEXT("book_two") : Page == ELGMenuPage::Shop ? TEXT("shop") : TEXT("other"));
	else if (NewPage == ELGMenuPage::Shop)
		LGEventsRuntime::ShopOpened(Page == ELGMenuPage::Main ? TEXT("main_menu") : TEXT("other"));
	Page = NewPage;
	Index = 0;
	ShopTapped.Reset(); // (no Shop row is tapped or marked yet on a page just opened)
	ShopTryFor.Reset();
	// (the setup page opens with this device's preset marked; 1.0.35 marked nothing)
	bSetupUnpicked = false;
	if (NewPage == ELGMenuPage::GraphicsSetup) Index = FMath::Clamp(static_cast<int32>(RecommendedPreset()), 0, LGCore::Preset::Count - 1);
	if (NewPage == ELGMenuPage::Difficulty) Index = LGCore::Difficulty::ToSave(LGCore::Difficulty::Recommended);
	bWaitingKey = false;
	NewGame.Disarm();
	NoticePage = 0;
	MovePage = 0;
	if (Stack.Num() == 0) OpenAge = 0.f;
	Calm.Open(ComesByItself());
	FadeRows();
	if (Calm.bItself) TouchesHere.Reset();
	// (LGCore/LGDifficulty.h): Book One finished on Story or Warrior: the title page says once where the harder
	// modes are. The row stays for this visit to the title screen; the settings file remembers it was shown
	if (NewPage == ELGMenuPage::Main && !bHarderHintNow && !ULGTutorialSubsystem::IsAutomatedRun())
		if (ULGSaveSubsystem* HS = Saves(this); HS && HS->GetSettings() && HS->HasSave())
		{
			const ULGSaveGame* G = HS->GetSave();
			const bool bBookDone = LGCore::IsPartComplete(G->Chapter, TCHAR_TO_UTF8(*G->Checkpoint)) || LGCore::IsBookTwo(G->Chapter) || G->BookTwoReached > 0;
			if (LGCore::Difficulty::ShowHarderHint(bBookDone, ULGSaveSubsystem::Difficulty(this), HS->GetSettings()->bHarderHintSeen))
			{
				bHarderHintNow = true;
				HS->GetSettings()->bHarderHintSeen = true;
				HS->SaveSettings();
				UE_LOG(LogLastGod, Log, TEXT("Menu: the harder-modes line shown on the title page (once)"));
			}
		}
	SetVisibility(ESlateVisibility::Visible);
	if (APlayerController* PC = GetOwningPlayer())
	{
		// (the title screen's village keeps living behind it: fires, snow, the father at the well)
		UGameplayStatics::SetGamePaused(this, !IsBackdrop());
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(TakeWidget());
		PC->SetInputMode(Mode);
		PC->bShowMouseCursor = true;
	}
	SetKeyboardFocus();
	SetPlayHud(false);
	// the menu's sounds (opening the pause menu has its own)
	LGAudio::Event(this, NewPage == ELGMenuPage::Pause && Stack.Num() == 0 ? TEXT("ui.pause_in") : TEXT("ui.select"), FVector::ZeroVector, 1.f, TEXT("open"));
	Show();
	// the title menu on a capable phone while the HD textures download: the one-time notice over it
	// 1.0.35: no Graphics preset saved on this install (a new install, 1.0.34's update, a reinstall): the choice first
	// 1.0.45: the very first launch asks nothing (QuickStartFirstLaunch). ALGGameMode::StartPlay takes it before the title
	// backdrop is ever shown; this is the same step for a title that opened anyway: the arrival a tick later (the title's
	// own start-up finishes first), by the same call as New Game's
	if (NewPage == ELGMenuPage::Main && IsBackdrop() && QuickStartFirstLaunch(GetWorld()))
	{
		GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			ULGSaveSubsystem* Sv = Saves(this);
			if (!Sv) return;
			bHindiStood = false; // (nobody has read this page)
			Close();
			Sv->OpenChapter(this, 1, TEXT("arrival"));
		}));
		return;
	}
	if (NewPage == ELGMenuPage::Main && IsBackdrop() && ShowGraphicsSetup()) { Open(ELGMenuPage::GraphicsSetup); return; }
	if (NewPage == ELGMenuPage::Main && IsBackdrop() && !ULGTutorialSubsystem::IsAutomatedRun())
		if (const ULGSaveSubsystem* S = Saves(this); S && S->GetSettings()
			&& LGCore::Tier::ShowHDNotice(LGPacks::HDCapable(), LGPacks::HDWanted(), LGPacks::HDOn(), S->GetSettings()->bHDNoticeSeen))
			Open(ELGMenuPage::HDNotice);
}

void ULGMenuWidget::OpenGate(const FString& Map, const FString& Line, int32 Block)
{
	GateLine = Line;
	GateBlock = Block;
	if (Page != ELGMenuPage::Download) Open(ELGMenuPage::Download);
	GateMap = Map;
	Show();
}

void ULGMenuWidget::UpdateGate(const FString& Line, int32 Block)
{
	if (Page != ELGMenuPage::Download) return;
	const bool bRows = Block != GateBlock && (Block == 0 || GateBlock == 0);
	GateLine = Line;
	GateBlock = Block;
	if (bRows) Index = 0;
	Show();
}

void ULGMenuWidget::Close()
{
	if (Page == ELGMenuPage::Pause) LGAudio::Event(this, TEXT("ui.pause_out"), FVector::ZeroVector, 1.f, TEXT("resume"));
	// every way from the title page into a game comes by here: the offer of Hindi stood there and was passed by, once
	if (bHindiStood)
	{
		bHindiStood = false;
		if (ULGSaveSubsystem* HS = Saves(this); HS && HS->GetSettings()) { HS->GetSettings()->bHindiOfferSeen = true; HS->SaveSettings(); }
	}
	Page = ELGMenuPage::None;
	Stack.Reset();
	SetVisibility(ESlateVisibility::Collapsed);
	SetPlayHud(true);
	if (APlayerController* PC = GetOwningPlayer())
	{
		UGameplayStatics::SetGamePaused(this, false);
		PC->SetInputMode(FInputModeGameOnly());
		PC->bShowMouseCursor = false;
	}
	// (the page that stood there after a call: a moment before the next blow)
	if (ALGGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ALGGameMode>() : nullptr) Mode->OnPageClosed();
}

// DONE left no page at all: opened from the title, the player stood in the village with nothing to tap; opened from
// the pause page, the fight went on at once
void ULGMenuWidget::BackFromEditor()
{
	if (!bUnderEditor) return;
	bUnderEditor = false;
	if (IsOpen()) return;
	Open(ELGMenuPage::Controls);
	Stack = EditorUnder;
	Index = FMath::Max(0, Rows().IndexOfByKey(FString(TEXT("Customize controls"))));
	Show();
}

LGCore::MenuLayout::FInsets ULGMenuWidget::ScreenSafe(const UObject* World, float GeomScale) { return SafeInsets(World, GeomScale); }

// (one line of news at a time: not on the visit that shows the harder modes, so the page never has two rows more)
bool ULGMenuWidget::ShowsHindiRow() const { return Page == ELGMenuPage::Main && !bHarderHintNow && ULGHudWidget::OffersHindi(this); }

TArray<FString> ULGMenuWidget::Rows() const
{
	const ULGSaveSubsystem* S = Saves(this);
	const ULGSettingsSave* Set = S ? S->GetSettings() : nullptr;
	switch (Page)
	{
	case ELGMenuPage::Main:
	{
		TArray<FString> R;
		// after the ending Continue says it replays Chapter III; New Game picked once with a save says what the
		// next pick does
		// 1.0.31: in Book chapters ("Continue  (Chapter Two · Kessa, the Stilled City)"), resolved as Pick resolves it
		if (S && S->HasSave())
		{
			const ULGSaveGame* G = S->GetSave();
			int To = G->Chapter;
			std::string Cp;
			LGCore::ContinueTarget(G->Chapter, TCHAR_TO_UTF8(*G->Checkpoint), To, Cp);
			// (only when that part can be played here)
			if (LGCore::Shop::ShowsContinue(LGShopRuntime::Build(), LGShopRuntime::CanPlay(To)))
				R.Add(UTF8_TO_TCHAR(LGCore::Book::ContinueRowOfSave(G->Chapter, TCHAR_TO_UTF8(*G->Checkpoint)).c_str()));
			// once, after Book One on Story or Warrior: "Too easy? Try Warrior or Godslayer in Settings" (a pick
			// opens Settings on its Difficulty row; nothing to say once the mode is Godslayer)
			if (const FString Hint = UTF8_TO_TCHAR(LGCore::Difficulty::HarderHint(ULGSaveSubsystem::Difficulty(this))); bHarderHintNow && !Hint.IsEmpty()) R.Add(Hint);
		}
		R.Add(UTF8_TO_TCHAR(NewGame.Row().c_str()));
		// under them, for a player in India who has not chosen a language yet: the subtitles in Hindi with one tap
		if (ShowsHindiRow()) R.Add(UTF8_TO_TCHAR(LGCore::HindiOfferRow));
		// where nothing is sold: no Shop row and no phone store's rating row
		for (const std::string& Row : LGCore::Store::MainMenuRows(PLATFORM_IOS ? LGCore::Store::EStore::AppStore : PLATFORM_ANDROID ? LGCore::Store::EStore::GooglePlay : LGCore::Store::EStore::Desktop, !LGCore::Shop::Sells(LGShopRuntime::Build())))
			// (the title's Book Two row carries the locked chapters' tag, as Chapter Select's does)
			R.Add(Row == LGCore::Shop::BookTwoEntryRow ? FString(UTF8_TO_TCHAR(LGCore::Shop::BookTwoEntry(LGShopRuntime::Build()).c_str())) : FString(UTF8_TO_TCHAR(Row.c_str())));
		return R;
	}
	case ELGMenuPage::Chapters:
	{
		// the furthest chapter opened, not the one being replayed
		const int32 Reached = S && S->HasSave() ? LGCore::ReachedOnLoad(S->GetSave()->Reached, S->GetSave()->Chapter) : 1;
		// Book One in three chapters and the Epilogue; what is not built yet is a locked card, never a purchase
		TArray<FString> R;
		// (a chapter that is not here is a locked row with its tag, as Book Two's is)
		for (int32 C = 1; C <= LGCore::Book::Chapters; ++C)
			R.Add(UTF8_TO_TCHAR(LGCore::Shop::ChapterRow(LGShopRuntime::Build(), LGCore::Book::FirstPartOf(C), LGCore::Book::SelectRow(C, Reached), LGCore::Book::ChapterTitle(C)).c_str()));
		// Book Two (its own page: the chapters; the row carries the locked chapters' tag)
		R.Add(UTF8_TO_TCHAR(LGCore::Shop::BookTwoEntry(LGShopRuntime::Build()).c_str()));
		R.Add(TEXT("Back"));
		return R;
	}
	case ELGMenuPage::BookTwo:
	{
		// where nothing is sold: the chapters with their tag; no price, no Restore
		if (!LGCore::Shop::Sells(LGShopRuntime::Build()))
		{
			TArray<FString> R;
			for (const std::string& Row : LGCore::Shop::BookTwoRows(LGShopRuntime::Build(), LGShopRuntime::Owned(), S && S->HasSave() ? S->GetSave()->BookTwoReached : 0)) R.Add(UTF8_TO_TCHAR(Row.c_str()));
			if (LGMenuQA::DrumbackRowOn() && LGShopRuntime::CanPlay(LGCore::Shop::BookTwoFirstPart)) R.Insert(LGMenuQA::DrumbackRow, FMath::Max(0, R.Num() - 1));
			return R;
		}
		// (a platform that does not sell yet: the chapter is shown, never offered)
		TArray<FString> R;
		if (!LGShopRuntime::StoreAvailable())
		{
			for (const std::string& Row : LGCore::Shop::BookTwoRowsUnsold()) R.Add(UTF8_TO_TCHAR(Row.c_str()));
			return R;
		}
		const int32 B2 = S && S->HasSave() ? S->GetSave()->BookTwoReached : 0;
		const FString Price = LGShopRuntime::Price(UTF8_TO_TCHAR(LGCore::Shop::FullGameId));
		for (int32 P = LGCore::Shop::BookTwoFirstPart; P < LGCore::Shop::BookTwoFirstPart + LGCore::Shop::BookTwoChaptersLive; ++P)
			R.Add(UTF8_TO_TCHAR(LGCore::Shop::BookTwoSelectRow(P, LGShopRuntime::Owned(), B2 >= P, TCHAR_TO_UTF8(*Price)).c_str()));
		if (LGMenuQA::DrumbackRowOn() && LGShopRuntime::CanPlay(LGCore::Shop::BookTwoFirstPart)) R.Add(LGMenuQA::DrumbackRow);
		R.Add(UTF8_TO_TCHAR(LGCore::Shop::RestoreRow));
		R.Add(TEXT("Back"));
		return R;
	}
	case ELGMenuPage::Paywall:
	{
		// the closing card: one row, nothing to buy
		if (LGCore::Shop::EndsWithCard(LGShopRuntime::Build())) return { FString(UTF8_TO_TCHAR(LGCore::Shop::EndCardRow)) };
		const FString Price = LGShopRuntime::Price(UTF8_TO_TCHAR(LGCore::Shop::FullGameId));
		if (LGShopRuntime::Owns(UTF8_TO_TCHAR(LGCore::Shop::FullGameId))) return { LGCore::Shop::PaywallPlaysOn(PaywallPart) ? TEXT("Play on") : TEXT("Play Book Two"), TEXT("Back") };
		return { UTF8_TO_TCHAR(LGCore::Shop::PaywallBuyRow(TCHAR_TO_UTF8(*Price)).c_str()), UTF8_TO_TCHAR(LGCore::Shop::RestoreRow), UTF8_TO_TCHAR(LGCore::Shop::PaywallLaterRow) };
	}
	case ELGMenuPage::Shop:
	{
		if (!LGShopRuntime::StoreAvailable()) return { TEXT("Back") };
		// the catalogue's rows, the try row for the blade last marked, then Wear the defaults, Restore purchases
		// and Back (LGCore::Shop::ShopRows; Pick, Body, the tap and the preview read the same list)
		TArray<FString> R;
		for (const LGCore::Shop::FRow& Row : LGShopRuntime::ShopRows(ShopTryFor)) R.Add(UTF8_TO_TCHAR(Row.Text.c_str()));
		return R;
	}
	// the try-on's card: Keep it (the store's price) / Not now; once it is his, Back
	case ELGMenuPage::TryOffer:
	{
		if (LGShopRuntime::Owns(TryOfferId)) return { FString(UTF8_TO_TCHAR(LGCore::Shop::TryOfferOwnedRow)) };
		return { FString(UTF8_TO_TCHAR(LGCore::Shop::TryOfferBuyRow(TCHAR_TO_UTF8(*LGShopRuntime::Price(TryOfferId))).c_str())), FString(UTF8_TO_TCHAR(LGCore::Shop::TryOfferLaterRow)) };
	}
	case ELGMenuPage::ChapterParts:
	{
		const int32 Reached = S && S->HasSave() ? LGCore::ReachedOnLoad(S->GetSave()->Reached, S->GetSave()->Chapter) : 1;
		TArray<FString> R;
		for (int32 P = LGCore::Book::FirstPartOf(BookChapter); P >= 1 && P <= LGCore::Book::LastPartOf(BookChapter) && P <= Reached; ++P)
			R.Add(UTF8_TO_TCHAR(LGCore::Book::PartRow(P).c_str()));
		R.Add(TEXT("Back"));
		return R;
	}
	// the controls a page of their own (players:  the lessons went too fast)
	// 1.0.39: the difficulty in use is on the pause menu ("Difficulty: Story"); a pick opens Settings on its row
	case ELGMenuPage::Pause: return { TEXT("Resume"), TEXT("Controls"), TEXT("Move List"), TEXT("Upgrades"), UTF8_TO_TCHAR(LGCore::Difficulty::PauseRow(ULGSaveSubsystem::Difficulty(this)).c_str()), TEXT("Settings"), TEXT("Quit to Main Menu") };
	case ELGMenuPage::NewControls: return { TEXT("Use new controls"), TEXT("Keep classic") };
	case ELGMenuPage::Difficulty:
	{
		TArray<FString> R;
		for (int32 I = 0; I < LGCore::Difficulty::Count; ++I) R.Add(UTF8_TO_TCHAR(LGCore::Difficulty::CardRow(LGCore::Difficulty::FromSave(I)).c_str()));
		return R;
	}
	case ELGMenuPage::MoveList: return { FString::Printf(TEXT("Next page   (%d / %d)"), MovePage + 1, MovePageCount()), TEXT("Back") };
	case ELGMenuPage::Download:
	{
		TArray<FString> R;
		for (const std::string& Row : LGCore::Tier::GateRows(static_cast<LGCore::Tier::EBlock>(GateBlock))) R.Add(UTF8_TO_TCHAR(Row.c_str()));
		return R;
	}
	case ELGMenuPage::HDNotice: return { TEXT("OK"), TEXT("Turn HD off") };
	// (LGCore/LGGraphicsPreset.h)
	case ELGMenuPage::GraphicsSetup:
	{
		TArray<FString> R;
		for (const std::string& Row : LGCore::Preset::SetupRows(ULGSaveSubsystem::PresetPhone())) R.Add(UTF8_TO_TCHAR(Row.c_str()));
		return R;
	}
	case ELGMenuPage::HDPrompt:
	{
		TArray<FString> R;
		for (const std::string& Row : LGCore::Preset::HDPromptRows(static_cast<LGCore::Preset::EHD>(HDKind))) R.Add(UTF8_TO_TCHAR(Row.c_str()));
		return R;
	}
	case ELGMenuPage::NextPart: return { FString(UTF8_TO_TCHAR(LGCore::Flow::ContinueRow)), FString(UTF8_TO_TCHAR(LGCore::Flow::TitleRow)) };
	case ELGMenuPage::LagCard:
	{
		TArray<FString> R;
		for (const std::string& Row : LGCore::Preset::LagRows(LGCore::Preset::Clamp(ULGSaveSubsystem::SavedPreset()), ULGSaveSubsystem::PresetPhone())) R.Add(UTF8_TO_TCHAR(Row.c_str()));
		return R;
	}
	// (LGCore/LGDeath.h): the "YOU FELL" page and its chooser
	case ELGMenuPage::Fallen:
	case ELGMenuPage::FallenCheckpoints:
	{
		TArray<TPair<FString, FString>> List;
		FString Current;
		if (const ALGGameMode* M = GetWorld() ? GetWorld()->GetAuthGameMode<ALGGameMode>() : nullptr) M->FallenCheckpoints(List, Current);
		std::vector<std::string> Out;
		if (Page == ELGMenuPage::Fallen) Out = LGCore::Death::ScreenRows(static_cast<size_t>(List.Num()), LGCore::Death::OnlyRetry(AtVeyr(this), ALGEnemy::VeyrFair(this), LGHelp::Defeats(this)));
		else
		{
			std::vector<LGCore::Death::Checkpoint> Cps;
			for (const TPair<FString, FString>& P : List) Cps.push_back({ TCHAR_TO_UTF8(*P.Key), TCHAR_TO_UTF8(*P.Value) });
			Out = LGCore::Death::ChooserRows(Cps, TCHAR_TO_UTF8(*Current));
		}
		TArray<FString> R;
		for (const std::string& Row : Out) R.Add(UTF8_TO_TCHAR(Row.c_str()));
		return R;
	}
	case ELGMenuPage::Controls:
	{
		const FString Shake = FString::Printf(TEXT("Camera shake   < %d%% >"), FMath::RoundToInt((Set ? Set->CameraShake : 0.35f) * 100.f));
		if (!LGTouch::IsOn()) return { Shake, TEXT("Back") };
		const bool bOn = !Set || Set->bHaptics;
		// (spec section 7 / 8): the scheme, then the Simple layer's own rows
		const FString Scheme = FString::Printf(TEXT("Controls   < %s >"), LGTouch::IsSimple() ? TEXT("Simple") : TEXT("Classic"));
		if (LGTouch::IsSimple())
			return { Scheme,
				FString::Printf(TEXT("Hand   < %s >"), Set && Set->bMirror ? TEXT("Left") : TEXT("Right")),
				FString::Printf(TEXT("Hold time   < %.2f s >"), Set ? Set->HoldTime : 0.25f),
				FString::Printf(TEXT("Guard   < %s >"), Set && Set->bGuardToggle ? TEXT("Toggle") : TEXT("Hold")),
				FString::Printf(TEXT("Button size   < %d%% >"), Set ? FMath::RoundToInt(Set->ButtonScale * 100.f) : 100),
				FString::Printf(TEXT("Opacity   < %d%% >"), Set ? FMath::RoundToInt(Set->ButtonOpacity * 100.f) : 85),
				// their own buttons for players who cannot hold (placed by LGCore::Controls, mirrored with the rest)
				FString::Printf(TEXT("Extra HEAVY   < %s >"), Set && Set->bExtraHeavy ? TEXT("On") : TEXT("Off")),
				FString::Printf(TEXT("Extra BLOCK   < %s >"), Set && Set->bExtraBlock ? TEXT("On") : TEXT("Off")),
				FString::Printf(TEXT("Vibration   < %s >"), bOn ? TEXT("On") : TEXT("Off")),
				FString::Printf(TEXT("Auto camera   < %s >"), !Set || Set->bAutoCamera ? TEXT("On") : TEXT("Off")),
				// the assists
				FString::Printf(TEXT("Auto-run   < %s >"), !Set || Set->bAutoRun ? TEXT("On") : TEXT("Off")),
				FString::Printf(TEXT("Auto-attack   < %s >"), !Set || Set->bAutoAttack ? TEXT("On") : TEXT("Off")),
				FString::Printf(TEXT("Auto-loot   < %s >"), !Set || Set->bAutoLoot ? TEXT("On") : TEXT("Off")),
				FString::Printf(TEXT("Auto-target   < %s >"), !Set || Set->bAutoTarget ? TEXT("On") : TEXT("Off")),
				FString::Printf(TEXT("Auto-dodge (Story)   < %s >"), Set && Set->bAutoDodge ? TEXT("On") : TEXT("Off")),
				FString::Printf(TEXT("Auto-interact   < %s >"), Set && Set->bAutoInteract ? TEXT("On") : TEXT("Off")),
				Shake,
				FString::Printf(TEXT("Practice language   < %s >"), Set && Set->PracticeLanguage == 1 ? TEXT("Hinglish") : TEXT("English")),
				TEXT("Customize controls"), TEXT("Reset button layout"), TEXT("Back") };
		if (LGTouch::SimpleAllowed())
			return { Scheme, FString::Printf(TEXT("Button size   < %d%% >"), Set ? FMath::RoundToInt(Set->ButtonScale * 100.f) : 100),
				FString::Printf(TEXT("Jump button   < %s >"), Set && Set->bJumpButton ? TEXT("On") : TEXT("Off")),
				FString::Printf(TEXT("Vibration   < %s >"), bOn ? TEXT("On") : TEXT("Off")),
				FString::Printf(TEXT("Auto camera   < %s >"), !Set || Set->bAutoCamera ? TEXT("On") : TEXT("Off")),
				Shake,
				TEXT("Customize controls"), TEXT("Reset button layout"), TEXT("Back") };
		return { FString::Printf(TEXT("Button size   < %d%% >"), Set ? FMath::RoundToInt(Set->ButtonScale * 100.f) : 100),
			FString::Printf(TEXT("Jump button   < %s >"), Set && Set->bJumpButton ? TEXT("On") : TEXT("Off")),
			FString::Printf(TEXT("Vibration   < %s >"), bOn ? TEXT("On") : TEXT("Off")),
			FString::Printf(TEXT("Auto camera   < %s >"), !Set || Set->bAutoCamera ? TEXT("On") : TEXT("Off")),
			Shake,
			TEXT("Customize controls"), TEXT("Reset button layout"), TEXT("Back") };
	}
	case ELGMenuPage::Graphics:
	{
		// (LGCore/LGGraphics.h): round 24's quality (Auto = the phone's own tier), frame rate and governor, with
		// the resolution and the effects level; each row applies at once (Adjust -> ApplySettings -> the governor's step)
		const bool bPhone = LGTouch::IsOn();
		// (the two level rows read what is drawn, no more: "< Epic >" stood here on a phone held to Medium)
		const int32 Ceiling = S ? S->LevelCeiling() : 3;
		// (on a phone "< Auto >" alone, the level it chose in the page's text: "Auto (High)" ran past its column)
		const FString Q = Set && Set->bQualityAuto && S ? (bPhone ? FString(TEXT("Auto")) : FString::Printf(TEXT("Auto (%s)"), Quality[FMath::Clamp(S->GetDeviceQuality(), 0, 3)])) : FString(Quality[Set ? FMath::Clamp(LGCore::Graphics::HeldLevel(Set->Quality, Ceiling), 0, 3) : 2]);
		// the presets first (the one in use says so; "Custom" once a row below moved), then the rows they set
		TArray<FString> R;
		if (bPhone)
		{
			const LGCore::Preset::EPreset InUse = LGCore::Preset::Clamp(ULGSaveSubsystem::SavedPreset());
			const bool bCustom = S && S->PresetIsCustom();
			for (int32 P = 0; P < LGCore::Preset::Count; ++P)
				R.Add(UTF8_TO_TCHAR(LGCore::Preset::PageRow(static_cast<LGCore::Preset::EPreset>(P), InUse, bCustom, ULGSaveSubsystem::PresetPhone()).c_str()));
		}
		R.Append({ FString::Printf(TEXT("Graphics quality   < %s >"), *Q),
			UTF8_TO_TCHAR(LGCore::Graphics::ResolutionRow(Set ? Set->ResolutionScale : LGCore::Graphics::ResolutionDefault).c_str()),
			UTF8_TO_TCHAR(LGCore::Graphics::EffectsRow(Set ? LGCore::Graphics::HeldLevel(Set->EffectsLevel, Ceiling) : LGCore::Graphics::EffectsAuto).c_str()) });
		if (bPhone)
		{
			R.Add(UTF8_TO_TCHAR(LGCore::Graphics::FrameRow(ULGSaveSubsystem::FrameRateOf(Set), ULGSaveSubsystem::FrameChoices()).c_str()));
			R.Add(FString::Printf(TEXT("Adaptive quality   < %s >"), !Set || Set->bAdaptive ? TEXT("On") : TEXT("Off")));
		}
		R.Add(TEXT("Back"));
		return R;
	}
	case ELGMenuPage::Settings:
	{
		// the graphics rows on their own page (Graphics), then Difficulty, sound and the Controls page
		TArray<FString> R = { TEXT("Graphics") };
		// Story / Warrior, changeable any time ("Difficulty   < Story 1/3 >": three modes, and which this is)
		R.Add(UTF8_TO_TCHAR(LGCore::Difficulty::SettingsRow(ULGSaveSubsystem::Difficulty(this)).c_str()));
		// the HD tier's row, on a phone that qualifies for it
		if (LGPacks::HDCapable()) R.Add(UTF8_TO_TCHAR(LGCore::Tier::HDSettingRow(LGPacks::HDUserOn()).c_str()));
		R.Append({ UTF8_TO_TCHAR(LGCore::SubtitlesRow(!Set || Set->bSubtitles, ULGHudWidget::SubtitlesInHindi(this)).c_str()),
				 FString::Printf(TEXT("Volume   < %d%% >"), Set ? FMath::RoundToInt(Set->Volume * 100.f) : 100),
				 // the score's own level (100, 60, 30 %, off)
				 Set && Set->Music <= 0.f ? FString(TEXT("Music   < Off >")) : FString::Printf(TEXT("Music   < %d%% >"), Set ? FMath::RoundToInt(Set->Music * 100.f) : 100),
				 // effects (and footsteps, interface, ambience) and voice, in steps of 10 %
				 FString::Printf(TEXT("Effects   < %d%% >"), Set ? FMath::RoundToInt(Set->Effects * 100.f) : 100),
				 FString::Printf(TEXT("Voice   < %d%% >"), Set ? FMath::RoundToInt(Set->VoiceLevel * 100.f) : 100),
				 TEXT("Controls"), TEXT("Move List"), TEXT("Key Bindings") });
		// the optional account (LGCore::Account): Play Games / Game Center, cloud save; a further cloud save is offered
		// on a row of its own, which asks once more before it replaces this device's progress. Only where the build has
		// a shop (LGCore::Shop::ShowsAccount)
		if (LGCore::Shop::ShowsAccount(LGShopRuntime::Build()))
		{
			R.Add(UTF8_TO_TCHAR(LGCore::Account::SettingsRow(LGAccountRuntime::State(), LGAccountRuntime::HasOffer(), PLATFORM_IOS != 0).c_str()));
			if (LGAccountRuntime::HasOffer()) { R.Add(LGAccountRuntime::OfferRow()); R.Add(LGAccountRuntime::KeepRow()); }
		}
		// the anonymous usage events (LGCore/LGEvents.h), on by default; the row switches them off
		R.Add(UTF8_TO_TCHAR(LGCore::Events::SettingsRow(!Set || Set->bShareUsage).c_str()));
		// the story reminder (LGReminder: a phone build with lg.Reminder on); "blocked by the phone" when the phone's
		// own settings refuse the game's notifications
		if (LGReminder::Supported()) R.Add(UTF8_TO_TCHAR(LGCore::Reminder::SettingsRow(!Set || Set->bReminder, LGReminder::Permission()).c_str()));
		R.Append({ TEXT("Licences"), TEXT("Back") });
		// a phone has no keys to bind (the page listed "(default)" for every row)
		if (LGTouch::IsOn() && !LGTouch::IsDesktopTest()) R.Remove(TEXT("Key Bindings"));
		return R;
	}
	case ELGMenuPage::Licences:
	{
		const int32 N = NoticePages().Num();
		if (N <= 1) return { TEXT("Back") };
		return { FString::Printf(TEXT("Next page   (%d / %d)"), NoticePage + 1, N), TEXT("Back") };
	}
	case ELGMenuPage::Keys:
	{
		TArray<FString> R;
		for (const TPair<FName, FString>& A : Rebindable())
		{
			const FKey* K = Set ? Set->Keys.Find(A.Key) : nullptr;
			R.Add(FString::Printf(TEXT("%-26s %s"), *A.Value, K ? *K->GetDisplayName().ToString() : TEXT("(default)")));
		}
		R.Add(TEXT("Reset to defaults"));
		R.Add(TEXT("Back"));
		return R;
	}
	default: return { TEXT("Back") };
	}
}

FString ULGMenuWidget::Title() const
{
	switch (Page)
	{
	case ELGMenuPage::Main: return TEXT("THE LAST GOD");
	case ELGMenuPage::Chapters: return TEXT("Chapter Select");
	case ELGMenuPage::BookTwo: return TEXT("Book Two: The Second Star");
	case ELGMenuPage::Paywall: return LGCore::Shop::EndsWithCard(LGShopRuntime::Build()) ? FString(UTF8_TO_TCHAR(LGCore::Shop::EndCardTitle)) : FString(UTF8_TO_TCHAR(LGCore::Shop::PaywallTitle().c_str()));
	case ELGMenuPage::Shop: return TEXT("Shop");
	case ELGMenuPage::TryOffer:
	{
		const LGCore::Shop::Product* P = LGCore::Shop::Find(TCHAR_TO_UTF8(*TryOfferId));
		return P ? FString(UTF8_TO_TCHAR(LGCore::Shop::TryOfferTitle(*P, LGShopRuntime::Owns(TryOfferId)).c_str())) : FString();
	}
	case ELGMenuPage::ChapterParts: return UTF8_TO_TCHAR(LGCore::Book::ChapterTitle(BookChapter).c_str());
	case ELGMenuPage::Pause: return TEXT("Paused");
	case ELGMenuPage::MoveList: return TEXT("Move List");
	case ELGMenuPage::Upgrades: return TEXT("Upgrades");
	case ELGMenuPage::Settings: return TEXT("Settings");
	case ELGMenuPage::Controls: return TEXT("Controls");
	case ELGMenuPage::Graphics: return TEXT("Graphics");
	case ELGMenuPage::NewControls: return TEXT("New controls");
	case ELGMenuPage::Difficulty: return UTF8_TO_TCHAR(LGCore::Difficulty::CardTitle);
	case ELGMenuPage::Download: return LGPacks::LabelOf(GateMap);
	case ELGMenuPage::HDNotice: return TEXT("HD textures");
	case ELGMenuPage::Fallen: return UTF8_TO_TCHAR(LGCore::Death::Title);
	case ELGMenuPage::FallenCheckpoints: return UTF8_TO_TCHAR(LGCore::Death::ChooserTitle);
	case ELGMenuPage::GraphicsSetup: return UTF8_TO_TCHAR(LGCore::Preset::SetupTitle().c_str());
	case ELGMenuPage::HDPrompt: return UTF8_TO_TCHAR(LGCore::Preset::HDPromptTitle(static_cast<LGCore::Preset::EHD>(HDKind)).c_str());
	case ELGMenuPage::LagCard: return UTF8_TO_TCHAR(LGCore::Preset::LagTitle().c_str());
	case ELGMenuPage::NextPart: return UTF8_TO_TCHAR(LGCore::Flow::NextTitle(NextTo).c_str());
	case ELGMenuPage::Licences: return TEXT("Licences");
	case ELGMenuPage::Keys: return bWaitingKey ? TEXT("Press the new key  (Esc cancels)") : TEXT("Key Bindings");
	default: return FString();
	}
}

FString ULGMenuWidget::MoveExtras() const
{
	// the Move List's last page: the context buttons, FIRE and FURY, and the powers woken
	FString Out;
	// (Simple: the context button and the swipe; FURY its own button when full)
	if (LGTouch::IsSimple())
		Out += TEXT("\nPULL: Tether Pull, swing from a post, drag a block   USE: doors, hearths, stones   (one button: it reads PULL or USE by what is in reach)   JUMP: its own button\n")
			TEXT("FIRE: Ember Surge (burns thorn seals)   hold FIRE: Ember Cyclone   FURY (when full): Ash Fury\n");
	else
		Out += LGTouch::IsOn() ? TEXT("\nPULL: Tether Pull, swing from a post, drag a block   FIRE: Ember Surge (burns thorn seals)   FURY: Ash Fury\n")
		: TEXT("\nE: Tether Pull, swing from a post, drag a block   F: Ember Surge (burns thorn seals)   R / Shift+Q: Ash Fury\n");
	const ULGSaveSubsystem* S = Saves(this);
	if (S && S->bUndertow) Out += TEXT("Undertow (woken): Tether Pull drags the heavy and tears shields away; heavy slams leave a sinking pool\n");
	if (S && S->bHearthbrand) Out += TEXT("Hearthbrand (woken): brand hits leave burning marks; Ember Surge sets them all off\n");
	if (S && S->bGalehook) Out += TEXT("Galehook (woken): Tether Pull on a foe more than 7 m off hauls you to it\n");
	return Out;
}

// what a shop would say here ("" with nothing to say)
static FString StoreLine()
{
	return !LGCore::Shop::Sells(LGShopRuntime::Build()) ? FString() : LGIntegrityRuntime::Blocked() ? LGIntegrityRuntime::BlockedMessage() : FString(UTF8_TO_TCHAR(LGCore::Shop::FlowLine(LGShopRuntime::Flow()).c_str()));
}

FString ULGMenuWidget::Body() const
{
	if (Page == ELGMenuPage::NextPart) return UTF8_TO_TCHAR(LGCore::Flow::NextBody(NextTo).c_str());
	if (Page == ELGMenuPage::MoveList)
	{
		FString Out;
		const ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>();
		for (const LGCore::MoveSpec& M : LGData::Moves().All())
		{
			const bool bLocked = P && P->IsLocked(UTF8_TO_TCHAR(M.Id.c_str()));
			// on a phone in its buttons' names (this is the list a player reads; the HUD's own already was)
			Out += FString::Printf(TEXT("%-16s %-22s %s%s\n"), *LGTouch::MoveInput(UTF8_TO_TCHAR(M.Input.c_str())), UTF8_TO_TCHAR(M.Name.c_str()), UTF8_TO_TCHAR(M.Line.c_str()), bLocked ? TEXT("  (locked)") : TEXT(""));
		}
		return Out + MoveExtras();
	}
	if (Page == ELGMenuPage::Upgrades)
	{
		const ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>();
		if (!P) return FString();
		FString Out = FString::Printf(TEXT("Frost-sap: %d\nHeartwood fragments: %d/3   segments %d   (max health %d)\nAsh fragments: %d/3   segments %d\n\n"),
			P->Sap, P->Fragments[1], P->Segments[1], FMath::RoundToInt(P->MaxHealth()), P->Fragments[2], P->Segments[2]);
		for (const FLGUpgrade& U : ULGProgressSubsystem::Upgrades())
			Out += FString::Printf(TEXT("%-22s level %d / %d\n"), *U.Name, P->LevelOf(U.Id), U.Costs.Num());
		Out += LGTouch::Words(TEXT("\nBuy them at a burned stone (E)."));
		return Out;
	}
	if (Page == ELGMenuPage::NewControls) return UTF8_TO_TCHAR(LGCore::Wire::NewControlsCard().c_str());
	if (Page == ELGMenuPage::Difficulty) return UTF8_TO_TCHAR(LGCore::Difficulty::CardText().c_str());
	if (Page == ELGMenuPage::Download) return UTF8_TO_TCHAR(LGCore::Tier::GateBody(static_cast<LGCore::Tier::EBlock>(GateBlock), TCHAR_TO_UTF8(*GateLine)).c_str());
	if (Page == ELGMenuPage::HDNotice) return UTF8_TO_TCHAR(LGCore::Tier::HDNoticeText(LGPacks::HDBytesTotal()).c_str());
	// the death tip the HUD drew over the fade (ULGGuideSubsystem), on the page now
	if (Page == ELGMenuPage::Fallen)
	{
		// at Veyr one line that helps the next try, in place of the tip and its second line
		if (AtVeyr(this) && ALGEnemy::VeyrFair(this))
			if (const std::string Line = LGCore::Death::VeyrBody(GetWorld()->GetAuthGameMode<ALGGameMode>()->GetVeyrPhaseReached(), LGTouch::IsOn() && LGHelp::DodgeCalls()); !Line.empty()) return UTF8_TO_TCHAR(Line.c_str());
		const ULGGuideSubsystem* G = GetWorld() ? GetWorld()->GetSubsystem<ULGGuideSubsystem>() : nullptr;
		const FString Tip = G ? LGTouch::Words(G->GetDeathTip()) : FString();
		return UTF8_TO_TCHAR(LGCore::Death::ScreenBody(TCHAR_TO_UTF8(*Tip)).c_str());
	}
	if (Page == ELGMenuPage::FallenCheckpoints) return UTF8_TO_TCHAR(LGCore::Death::ChooserBody().c_str());
	// (LGCore/LGGraphicsPreset.h)
	if (Page == ELGMenuPage::GraphicsSetup) return UTF8_TO_TCHAR(LGCore::Preset::SetupBody(RecommendedPreset()).c_str());
	if (Page == ELGMenuPage::HDPrompt) return UTF8_TO_TCHAR(LGCore::Preset::HDPromptText(static_cast<LGCore::Preset::EHD>(HDKind), LGPacks::HDBytesTotal()).c_str());
	if (Page == ELGMenuPage::LagCard) return UTF8_TO_TCHAR(LGCore::Preset::LagText(LGCore::Preset::Clamp(ULGSaveSubsystem::SavedPreset()), static_cast<int32>(FPlatformMisc::GetDeviceThermalState()) >= 2, ULGSaveSubsystem::PresetPhone()).c_str());
	// why a phone has no 60 fps choice (under the preset in use)
	if (Page == ELGMenuPage::Graphics && LGTouch::IsOn())
	{
		const ULGSaveSubsystem* GS = Saves(this);
		FString Line = UTF8_TO_TCHAR(LGCore::Preset::PageLine(LGCore::Preset::Clamp(ULGSaveSubsystem::SavedPreset()), GS && GS->PresetIsCustom(), ULGSaveSubsystem::PresetPhone()).c_str());
		// (the level Auto quality chose, which its row no longer says)
		if (const ULGSettingsSave* GSet = GS ? GS->GetSettings() : nullptr; GSet && GSet->bQualityAuto)
		{
			static const TCHAR* const Levels[] = { TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Epic") };
			Line += FString::Printf(TEXT("\nAuto quality: %s on this device."), Levels[FMath::Clamp(LGCore::Graphics::HeldLevel(GS->GetDeviceQuality(), GS->LevelCeiling()), 0, 3)]);
		}
		if (ULGSaveSubsystem::FrameChoices().size() <= 1) Line += TEXT("\nThis device plays at 30 fps, which keeps it cool and steady.");
		// what a higher frame rate costs
		else if (const std::string Note = LGCore::Graphics::FrameNote(ULGSaveSubsystem::FrameRateOf(GS ? GS->GetSettings() : nullptr)); !Note.empty()) Line += TEXT("\n") + FString(UTF8_TO_TCHAR(Note.c_str()));
		return Line;
	}
	if (Page == ELGMenuPage::Settings)
	{
		// what the account row does, under the HD line when there is one
		const FString Account = UTF8_TO_TCHAR(LGCore::Account::RowHint(LGAccountRuntime::State(), PLATFORM_IOS != 0).c_str());
		const FString Cloud = LGAccountRuntime::OfferLine();
		// first, what the difficulty in use does and that there are harder ones (LGCore::Difficulty::SettingsLine),
		// and what Share anonymous usage sends, in one line
		const FString Mode = UTF8_TO_TCHAR(LGCore::Difficulty::SettingsLine(ULGSaveSubsystem::Difficulty(this)));
		const FString Usage = FString(UTF8_TO_TCHAR(LGCore::Events::RowLabel)) + TEXT(": ") + UTF8_TO_TCHAR(LGCore::Events::RowHintFor(LGCore::Shop::Sells(LGShopRuntime::Build())));
		// (no account row, no line about it)
		const FString Tail = LGCore::Shop::ShowsAccount(LGShopRuntime::Build()) ? Mode + TEXT("\n\n") + (Cloud.IsEmpty() ? Account : Account + TEXT("\n") + Cloud) + TEXT("\n\n") + Usage : Mode + TEXT("\n\n") + Usage;
		if (LGPacks::HDCapable()) return UTF8_TO_TCHAR(LGCore::Tier::HDSettingLine(LGPacks::HDUserOn(), LGPacks::HDOn(), TCHAR_TO_UTF8(*LGPacks::TitleLine())).c_str()) + FString(TEXT("\n\n")) + Tail;
		return Tail;
	}
	if (Page == ELGMenuPage::Controls)
	{
		// every button's use in the Simple scheme's words (LGControlsWire::ControlsPage)
		if (LGTouch::IsSimple()) return UTF8_TO_TCHAR(LGCore::Wire::ControlsPage(true, true).c_str());
		if (LGTouch::IsOn())
			return TEXT("LIGHT     attack: tap in a rhythm for a combo, hold to charge\n")
				TEXT("HEAVY     a heavy blow: ends a combo, breaks guards\n")
				TEXT("DODGE     tap to roll (with the stick: that way)   hold to guard\n")
				TEXT("              guard + LIGHT / HEAVY / FIRE: the ember powers\n")
				TEXT("PULL      Tether Pull: hook a foe   (USE when a prompt shows)\n")
				TEXT("FIRE      Ember Surge   hold it when the Fury bar is full: Ash Fury\n\n")
				TEXT("Left side        move: push past the ring to run\n")
				TEXT("Right side       drag to turn the camera\n")
				TEXT("                     flick up to jump (keep the finger down to glide)\n")
				TEXT("                     double tap to lock on   flick sideways to switch target\n\n")
				TEXT("Dodge just before a blow lands: time slows and the foe is open.");
		// (the keys as they are bound, LGCore::Wire::ControlsPageKeys; it named L and H for the blows)
		return UTF8_TO_TCHAR(LGCore::Wire::ControlsPageKeys(LGKeyNames::Now(this)).c_str());
	}
	if (Page == ELGMenuPage::Licences) return NoticePages()[FMath::Clamp(NoticePage, 0, NoticePages().Num() - 1)];
	if (Page == ELGMenuPage::Main)
	{
		return FString(UTF8_TO_TCHAR(LGCore::Book::TitleBlurb().c_str()));
	}
	// what the store is doing, then the honest paywall text / the shop's card for the selected row
	// 1.0.37: the line of LGIntegrityRuntime::BlockedMessage (always empty in this repository)
	const FString FlowLine = StoreLine();
	// the closing card; Book Two's own line
	if (Page == ELGMenuPage::Paywall && LGCore::Shop::EndsWithCard(LGShopRuntime::Build())) return UTF8_TO_TCHAR(LGCore::Shop::EndCardBody);
	if (Page == ELGMenuPage::BookTwo && !LGCore::Shop::Sells(LGShopRuntime::Build())) return UTF8_TO_TCHAR(LGCore::Shop::BookTwoBlurb(LGShopRuntime::Build()).c_str());
	if (Page == ELGMenuPage::Shop && !LGCore::Shop::Sells(LGShopRuntime::Build())) return FString();
	if (Page == ELGMenuPage::Paywall) return (FlowLine.IsEmpty() ? FString() : FlowLine + TEXT("\n\n")) + UTF8_TO_TCHAR(LGCore::Shop::PaywallBody().c_str());
	if (Page == ELGMenuPage::BookTwo) return (FlowLine.IsEmpty() ? FString() : FlowLine + TEXT("\n\n")) + UTF8_TO_TCHAR(LGCore::Shop::BookTwoBlurb(LGShopRuntime::Build()).c_str());
	if (Page == ELGMenuPage::Shop && !LGShopRuntime::StoreAvailable()) return TEXT("The Shop opens on this device soon.");
	if (Page == ELGMenuPage::Shop)
	{
		// the marked row's line (LGCore::Shop::ShopCard): a product's Card (left to the preview's swatch where that
		// is drawn with the line in it), what a try is, or the page's own note
		const std::vector<LGCore::Shop::FRow> SR = LGShopRuntime::ShopRows(ShopTryFor);
		const FString Card = SR.size() > static_cast<size_t>(Index) && Index >= 0 ? FString(UTF8_TO_TCHAR(LGCore::Shop::ShopCard(SR[Index], ShopCardInPreview()).c_str())) : FString(UTF8_TO_TCHAR(LGCore::Shop::ShopNote));
		return FlowLine.IsEmpty() ? Card : Card.IsEmpty() ? FlowLine : FlowLine + TEXT("\n\n") + Card;
	}
	// the try-on's card: what the store is doing, that his own chains are back, the blade's line
	if (Page == ELGMenuPage::TryOffer)
	{
		const LGCore::Shop::Product* P = LGCore::Shop::Find(TCHAR_TO_UTF8(*TryOfferId));
		// (bought from this card it is on his chains now: that his own are back would be untrue)
		const bool bHis = P && LGShopRuntime::Owned().Has(P->Id);
		const FString Note = (bHis ? FString() : FString(UTF8_TO_TCHAR(LGCore::Shop::TryOfferNote)) + TEXT(" ")) + (P ? UTF8_TO_TCHAR(P->Card) : TEXT(""));
		return (FlowLine.IsEmpty() ? FString() : FlowLine + TEXT("\n\n")) + Note;
	}
	return FString();
}

int32 ULGMenuWidget::MovePageCount() const
{
	// the moves' pages, then one for the context buttons' and the powers' lines
	return LGCore::Guides::MovePages(static_cast<int>(LGData::Moves().All().size())) + 1;
}

void ULGMenuWidget::ShowMoves()
{
	if (!MovesPanel) return;
	MovesPanel->ClearChildren();
	const bool bOn = Page == ELGMenuPage::MoveList && MovePage < MovePageCount() - 1;
	MovesPanel->SetVisibility(bOn ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (!bOn) return;
	const auto& All = LGData::Moves().All();
	int First = 0, End = 0;
	LGCore::Guides::MovePageRange(static_cast<int>(All.size()), MovePage, First, End);
	const ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>();
	auto AddText = [this](const FString& Str, int32 Size, const FVector2D& At, const FLinearColor& Color)
	{
		UTextBlock* T = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		FSlateFontInfo F = T->GetFont();
		F.Size = Size;
		T->SetFont(F);
		T->SetText(FText::FromString(Str));
		T->SetColorAndOpacity(FSlateColor(Color));
		T->SetShadowOffset(FVector2D(1.f, 1.f));
		T->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.7f));
		if (UCanvasPanelSlot* S = MovesPanel->AddChildToCanvas(T)) { S->SetPosition(At); S->SetAutoSize(true); }
		return T;
	};
	// a glyph: a pill with the button's word; held ones get an ember ring, a "rest on" one a dashed-looking thin ring
	auto AddPill = [this](const FString& Label, const FVector2D& At, float W, const FLinearColor& Fill, const FLinearColor& Ring, float RingW)
	{
		UBorder* B = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		FSlateBrush Brush;
		Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush.TintColor = FSlateColor(Fill);
		Brush.OutlineSettings = FSlateBrushOutlineSettings(FSlateColor(Ring), RingW);
		Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::HalfHeightRadius;
		B->SetBrush(Brush);
		B->SetPadding(FMargin(0.f));
		B->SetHorizontalAlignment(HAlign_Center);
		B->SetVerticalAlignment(VAlign_Center);
		UTextBlock* T = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		FSlateFontInfo F = T->GetFont();
		F.Size = 10;
		T->SetFont(F);
		T->SetText(FText::FromString(Label));
		T->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.93f, 0.84f)));
		B->SetContent(T);
		if (UCanvasPanelSlot* S = MovesPanel->AddChildToCanvas(B)) { S->SetPosition(At); S->SetSize(FVector2D(W, 26.f)); }
	};
	const FLinearColor Warm(1.f, 0.84f, 0.6f), Grey(0.66f, 0.64f, 0.6f), Dim(0.45f, 0.44f, 0.42f);
	// pages-6: a description ends inside the screen (LGCore::Guides::WrapLine), measured in the face it is drawn in
	const FVector2D Scr = LayoutSize.X > 100.f ? LayoutSize : ScreenUnits(this);
	const float Room = LGCore::Guides::MoveLineRoom(LGTouch::IsOn() ? TouchLayout(Rows().Num()).Right : static_cast<float>(Scr.X) * 0.5f - 24.f);
	const bool bMeasure = FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer();
	FSlateFontInfo LineFont = BodyText->GetFont();
	LineFont.Size = LGCore::Guides::MoveLineSize;
	auto LineWidth = [&](const std::string& T) -> float
	{
		const FString Str = UTF8_TO_TCHAR(T.c_str());
		if (!bMeasure) return LGCore::MenuLayout::EstTextWidth(Str.Len(), LGCore::Guides::MoveLineSize);
		return static_cast<float>(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Str, LineFont).X);
	};
	float NextY = LGCore::Guides::MovesTop;
	for (int I = First; I < End; ++I)
	{
		const LGCore::MoveSpec& M = All[I];
		const bool bLocked = P && P->IsLocked(UTF8_TO_TCHAR(M.Id.c_str()));
		const float Y = NextY;
		const FString Words = LGTouch::MoveInput(UTF8_TO_TCHAR(M.Input.c_str()));
		// line 1: the name, its phone words and what it does
		AddText(FString::Printf(TEXT("%s%s"), UTF8_TO_TCHAR(M.Name.c_str()), bLocked ? TEXT("  (locked)") : TEXT("")), 13, FVector2D(0.f, Y), bLocked ? Dim : Warm);
		const std::vector<std::string> Lines = LGCore::Guides::WrapLine(std::string(TCHAR_TO_UTF8(*Words)) + "   -   " + LGCore::Guides::MoveLineWords(M.Line), Room, LineWidth);
		for (std::size_t K = 0; K < Lines.size(); ++K)
			AddText(UTF8_TO_TCHAR(Lines[K].c_str()), LGCore::Guides::MoveLineSize, FVector2D(LGCore::Guides::MoveLineX, Y + 3.f + LGCore::Guides::MoveLineH * static_cast<float>(K)), bLocked ? Dim : Grey);
		const float Taller = LGCore::Guides::MoveRowTall(static_cast<int>(Lines.size())) - LGCore::Guides::MoveRowH;
		NextY += LGCore::Guides::MoveRowH + Taller;
		// line 2: the illustration
		const LGCore::Guides::Diagram D = LGCore::Guides::MoveDiagram(TCHAR_TO_UTF8(*Words));
		float X = 0.f;
		const float GY = Y + 24.f + Taller;
		for (const LGCore::Guides::Glyph& G : D.Steps)
		{
			const FString Label = UTF8_TO_TCHAR(G.Label.c_str());
			switch (G.Kind)
			{
			case LGCore::Guides::EGlyph::Button:
			{
				const bool bHold = G.Mark != LGCore::Guides::EMark::Tap;
				const float W = 22.f + 8.f * Label.Len();
				AddPill(Label, FVector2D(X, GY), W, bLocked ? FLinearColor(0.12f, 0.12f, 0.12f, 0.7f) : FLinearColor(0.32f, 0.12f, 0.05f, 0.85f),
					bHold ? FLinearColor(1.f, 0.6f, 0.2f, 0.98f) : FLinearColor(1.f, 0.74f, 0.46f, 0.5f), bHold ? 3.f : 1.5f);
				// the mark under the pill: "tap", "hold", "hold long", "rest on"
				AddText(UTF8_TO_TCHAR(LGCore::Guides::MarkWord(G.Mark)), 8, FVector2D(X + 4.f, GY + 26.f), bHold ? FLinearColor(1.f, 0.66f, 0.3f) : Grey);
				X += W + 8.f;
				break;
			}
			case LGCore::Guides::EGlyph::Air:
				AddPill(Label, FVector2D(X, GY), 84.f, FLinearColor(0.08f, 0.16f, 0.26f, 0.85f), FLinearColor(0.6f, 0.8f, 1.f, 0.6f), 1.5f);
				X += 92.f;
				break;
			default:
				AddText(Label, 12, FVector2D(X + 2.f, GY + 3.f), Grey);
				X += G.Kind == LGCore::Guides::EGlyph::Plus ? 20.f : 40.f;
				break;
			}
		}
		if (!D.Note.empty()) AddText(UTF8_TO_TCHAR(D.Note.c_str()), 10, FVector2D(X + 4.f, GY + 5.f), Grey);
	}
}

bool ULGMenuWidget::BodyUnder() const
{
	return Page == ELGMenuPage::Main || Page == ELGMenuPage::BookTwo || Page == ELGMenuPage::Paywall || Page == ELGMenuPage::Shop
		|| Page == ELGMenuPage::Fallen || Page == ELGMenuPage::FallenCheckpoints || Page == ELGMenuPage::GraphicsSetup || Page == ELGMenuPage::NextPart
		|| Page == ELGMenuPage::TryOffer;
}

bool ULGMenuWidget::CentredPage() const
{
	return Page == ELGMenuPage::Fallen || Page == ELGMenuPage::FallenCheckpoints || Page == ELGMenuPage::GraphicsSetup;
}

FString ULGMenuWidget::CentredNote() const
{
	if (Page != ELGMenuPage::GraphicsSetup) return Body();
	return Body() + TEXT("\nTap one to choose  \u00B7  you can change it later in Settings > Graphics");
}

LGCore::MenuLayout::FLayout ULGMenuWidget::TouchLayout(int32 N) const
{
	// the menu's size in Slate units (painted, or the viewport's before the first paint) over the screen's own pixels:
	// Slate units to a physical pixel, whatever DPI scale or render scale stands between them. On a phone the screen is
	// the display (the viewport reports the smaller render backbuffer: r.MobileContentScaleFactor), on the Mac (QA) the
	// viewport. The short sides are compared, so it holds in either orientation.
	const FVector2D S = LayoutSize.X > 100.f ? LayoutSize : ScreenUnits(this);
	const double UnitsShort = FMath::Min(S.X, S.Y);
	const double PxShort = ScreenShortPx(this);
	// Slate units to a dp from the panel's physical size (ULGTouchWidget::ScreenHeightDp, the short side in dp);
	// the pixel route below is kept for the Mac (QA) and for a phone that cannot say its size
	const float ByInches = LGCore::MenuLayout::UnitsPerDpFor(static_cast<float>(UnitsShort), ULGTouchWidget::ScreenHeightDp());
	const float Upd = ByInches > 0.f ? ByInches : PxShort > 100.0 && UnitsShort > 100.0 ? DpiOf() / 160.f * static_cast<float>(UnitsShort / PxShort) : UnitsPerDp(this);
	const bool bBeside = !BodyUnder() && Page != ELGMenuPage::Licences && Page != ELGMenuPage::MoveList && !Body().IsEmpty();
	// (the title page keeps one column: its Continue row is long, and the words read as one list there)
	const LGCore::MenuLayout::FInsets Safe = SafeInsets(this, LayoutScale);
	LGCore::MenuLayout::FLayout L = LGCore::MenuLayout::Compute(N, S.X, S.Y, Upd, bBeside, Page == ELGMenuPage::Main, Safe);
	// (a list three columns wide takes the whole width: the page's side text gives way, the Controls page's button guide is
	// on the Move List too; three columns beside it ran into each other)
	if (bBeside && L.Cols >= 3) L = LGCore::MenuLayout::Compute(N, S.X, S.Y, Upd, false, false, Safe);
	// the death pages centred inside the safe area (LGCore::Death::PageLayout)
	// (and the first-launch Graphics page: left-aligned it lay under the iPhone's island, its line under the title dropped)
	if (CentredPage())
	{
		int32 Lines = 1;
		for (const TCHAR Ch : CentredNote()) Lines += Ch == TEXT('\n') ? 1 : 0;
		return LGCore::Death::PageLayout(N, Lines, static_cast<float>(S.X), static_cast<float>(S.Y), Upd, SafeUnits(this, LayoutScale), Page == ELGMenuPage::GraphicsSetup ? LGCore::Death::SetupColDp : LGCore::Death::PageColDp);
	}
	// the next-part card's two rows in a narrower column, the still beside them
	if (Page == ELGMenuPage::NextPart) L.ColW = FMath::Min(L.ColW, LGCore::Flow::RowsDp * L.UnitsPerDp);
	// and the notices' two rows, their text beside them from the same height
	if (Page == ELGMenuPage::Licences) L.ColW = FMath::Min(L.ColW, LGCore::Guides::NoticesRowsDp * L.UnitsPerDp);
	// the Shop's rows keep clear of the preview's strip down the right of the page (LGCore::Shop::PreviewColumn)
	// (the strip stands beside the list: a row's words end inside its column, LGCore::MenuLayout::RowRoom)
	if (Page == ELGMenuPage::Shop && L.Cols <= 2 && LGShopRuntime::ShowsBefore())
	{
		L.ColW = LGCore::Shop::PreviewColumn(L.ColW, L.Cols, L.ColGap, L.Left, ShopStrip(L), 16.f * L.UnitsPerDp);
		L.bBeside = LGCore::Shop::PreviewFits(L.ListRight(), ShopStrip(L), 16.f * L.UnitsPerDp);
	}
	return L;
}

void ULGMenuWidget::Show()
{
	if (!TitleText) return;
	TitleText->SetText(FText::FromString(Title()));
	if (Page == ELGMenuPage::Licences) NoticePage = FMath::Clamp(NoticePage, 0, NoticePages().Num() - 1); // (a new layout may have made fewer)
	// 1.0.52, the Shop: the try row names the blade whose row is marked, and keeps that name while rows that cannot be
	// tried are marked (the products' rows stand before it, so no row moves when its name changes)
	if (Page == ELGMenuPage::Shop)
	{
		const std::vector<LGCore::Shop::FRow> SR = LGShopRuntime::ShopRows(ShopTryFor);
		if (Index >= 0 && Index < static_cast<int32>(SR.size()) && SR[Index].Act == LGCore::Shop::ERow::Product && LGShopRuntime::CanTry(UTF8_TO_TCHAR(SR[Index].Id.c_str()))) ShopTryFor = UTF8_TO_TCHAR(SR[Index].Id.c_str());
	}
	const TArray<FString> R = Rows();
	if (ShowsHindiRow()) bHindiStood = true;
	AccountShown = Page == ELGMenuPage::Settings ? LGCore::Account::PageKey(LGAccountRuntime::State(), LGAccountRuntime::HasOffer()) : -1;
	Index = FMath::Clamp(Index, 0, FMath::Max(0, R.Num() - 1));
	ResolveShopArt(); // (before the page's text is read: with no stills the swatch carries the product's line)
	// the key list is long: tighter rows
	const bool bMany = R.Num() > 7;
	const float RowH = bMany ? 30.f : 42.f;
	const int32 Size = bMany ? 14 : 18;
	for (int32 I = 0; I < RowTexts.Num(); ++I)
	{
		UTextBlock* T = RowTexts[I];
		if (!R.IsValidIndex(I)) { T->SetVisibility(ESlateVisibility::Collapsed); continue; }
		T->SetVisibility(ESlateVisibility::HitTestInvisible);
		T->SetText(FText::FromString(R[I]));
		FSlateFontInfo F = T->GetFont();
		// (the one row with Hindi words, in the face the Hindi subtitles use; the menu's own has no such letters)
		static const UObject* const LatinFace = F.FontObject;
		const bool bHindiRow = Page == ELGMenuPage::Main && R[I] == UTF8_TO_TCHAR(LGCore::HindiOfferRow);
		if (bHindiRow != F.CompositeFont.IsValid())
		{
			F.CompositeFont = bHindiRow ? ULGHudWidget::HindiFace() : nullptr;
			F.FontObject = bHindiRow ? nullptr : LatinFace;
			F.Size = Size;
			T->SetFont(F);
		}
		if (F.Size != Size) { F.Size = Size; T->SetFont(F); }
		const bool bSel = I == Index && !bSetupUnpicked; // (nothing marked on the setup page until a touch)
		T->SetColorAndOpacity(FSlateColor(RowIsHeld(Page, R[I]) ? FLinearColor(0.26f, 0.25f, 0.24f) : bSel ? FLinearColor(1.f, 0.84f, 0.6f) : FLinearColor(0.74f, 0.72f, 0.68f)));
		T->SetShadowOffset(FVector2D(1.f, 1.f));
		T->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.75f));
		if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(T->Slot)) S->SetPosition(FVector2D(RowsLeft + (bSel ? 24.f : 18.f), RowsTop + I * RowH));
	}
	const float Y = RowsTop + Index * RowH - (bMany ? 4.f : 7.f);
	const float H = bMany ? 28.f : 38.f;
	// (the two long title rows, Continue after the ending and an armed New Game, get the wider band)
	if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(SelBand->Slot)) { S->SetPosition(FVector2D(RowsLeft, Y)); S->SetSize(FVector2D(LGCore::Guides::MenuBandWidth(R.IsValidIndex(Index) ? R[Index].Len() : 0, bMany), H)); }
	if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(SelBar->Slot)) { S->SetPosition(FVector2D(RowsLeft, Y)); S->SetSize(FVector2D(4.f, H)); }
	const ESlateVisibility Mark = R.Num() && !bSetupUnpicked ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
	SelBand->SetVisibility(Mark);
	for (UImage* P : RowPlates) P->SetVisibility(ESlateVisibility::Collapsed); // (ShowDeathLayout: the Graphics page's own)
	SelBar->SetVisibility(Mark);
	// over the village the band on the left; anywhere else (paused play) the whole screen dimmed
	// (the notices are small print: over the dark panel on the title screen too)
	const bool bBackdrop = IsBackdrop() && Page != ELGMenuPage::Licences;
	Panel->SetVisibility(bBackdrop ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	for (UImage* F : Fade) F->SetVisibility(bBackdrop ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	// (the Move List draws its own page of moves; the body text is only its last page's lines)
	BodyText->SetText(FText::FromString(Page == ELGMenuPage::MoveList ? (MovePage == MovePageCount() - 1 ? MoveExtras() : FString()) : Body()));
	ShowMoves();
	// (the title screen's blurb under its rows, so the village and Arin read on the right)
	if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(BodyText->Slot))
	{
		// (Book Two, the paywall and the Shop read their text under the rows too, wrapped: drawn at the top right
		// it ran over the long chapter rows, the E2E's first screenshot)
		const bool bUnder = Page == ELGMenuPage::Main || Page == ELGMenuPage::BookTwo || Page == ELGMenuPage::Paywall || Page == ELGMenuPage::Shop || Page == ELGMenuPage::NextPart || Page == ELGMenuPage::TryOffer;
		S->SetPosition(bUnder ? FVector2D(RowsLeft, RowsTop + R.Num() * RowH + 34.f) : FVector2D(-40.f, -220.f));
		BodyText->SetWrapTextAt(bUnder ? (Page != ELGMenuPage::Main ? 900.f : 0.f) : LGCore::Guides::MenuSideWrap);
		// (the notes at a readable size, LGCore::Guides::MenuBodyPt; a phone sets its own below)
		if (!LGTouch::IsOn())
		{
			FSlateFontInfo F = BodyText->GetFont();
			const int32 Pt = Page == ELGMenuPage::Main ? 12 : LGCore::Guides::MenuBodyPt(Page == ELGMenuPage::MoveList || Page == ELGMenuPage::Licences); // (the title's blurb stays left of Arin)
			if (F.Size != Pt) { F.Size = Pt; BodyText->SetFont(F); }
		}
	}
	if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(HintText->Slot)) S->SetPosition(FVector2D(RowsLeft, LGCore::Guides::MenuFooterY));
	HintText->SetText(FText::FromString(LGTouch::IsOn()
		? TEXT("Tap a row to choose    tap the left or right half of a setting to change it    tap off the list to go back")
		: TEXT("W / S or arrows: move    Enter / Space / E: choose    A / D: change    Esc: back")));
	if (PreviewArt) { PreviewArt->SetVisibility(ESlateVisibility::Collapsed); PreviewLine->SetVisibility(ESlateVisibility::Collapsed); }
	// (and the Shop's preview; PlaceShopPreview shows what the marked row has)
	for (UImage* I : { ShopSwatchBack.Get(), ShopSwatch.Get(), ShopArt.Get() }) if (I) I->SetVisibility(ESlateVisibility::Collapsed);
	for (UTextBlock* T : { ShopName.Get(), ShopCardText.Get() }) if (T) T->SetVisibility(ESlateVisibility::Collapsed);
	// the next-part card's still on the right, the text under the rows wrapped short of it (a phone places it below)
	if (NextArt) NextArt->SetVisibility(ESlateVisibility::Collapsed);
	if (Page == ELGMenuPage::NextPart && !LGTouch::IsOn()) PlaceNextArt(40.f, 20.f, RowsLeft, 40.f, 300.f);
	// the death pages on a phone are centred; every other page (and the desktop) left-aligned, as built
	{
		const bool bDeath = LGTouch::IsOn() && CentredPage();
		auto Align = [](UWidget* Wd, const FVector2D& A) { if (UCanvasPanelSlot* Sl = Cast<UCanvasPanelSlot>(Wd->Slot)) Sl->SetAlignment(A); };
		for (UTextBlock* RT : RowTexts) Align(RT, bDeath ? FVector2D(0.5f, 0.5f) : FVector2D::ZeroVector);
		Align(TitleText, FVector2D(bDeath ? 0.5f : 0.f, 0.f));
		Align(BodyText, FVector2D(bDeath ? 0.5f : 0.f, 0.f));
		TitleText->SetJustification(bDeath ? ETextJustify::Center : ETextJustify::Left);
		BodyText->SetJustification(bDeath ? ETextJustify::Center : ETextJustify::Left);
	}
	GRowWords = R;
	if (LGTouch::IsOn()) ShowTouchLayout(R);
	// the notices where their pages were made for, broken into lines already
	if (Page == ELGMenuPage::Licences)
	{
		FSlateFontInfo F = BodyText->GetFont();
		if (F.Size != GNotices.Pt) { F.Size = GNotices.Pt; BodyText->SetFont(F); }
		if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(BodyText->Slot)) S->SetPosition(FVector2D(GNotices.Box.X, GNotices.Box.Y));
		BodyText->SetWrapTextAt(0.f);
		BodyText->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	// he has just turned the subtitles to Hindi on this page
	if (Page == ELGMenuPage::Main && bHindiJustOn)
	{
		HintText->SetText(FText::FromString(UTF8_TO_TCHAR(LGCore::HindiOnNote)));
		if (LGTouch::IsOn()) HintText->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.84f, 0.6f))); // (ShowTouchLayout sets the foot line's own colour each time)
	}
}

// on a phone the same widgets, placed and sized from LGCore::MenuLayout (the desktop keeps the layout above)
void ULGMenuWidget::ShowTouchLayout(const TArray<FString>& R)
{
	namespace ML = LGCore::MenuLayout;
	const ML::FLayout L = TouchLayout(R.Num());
	// (a list in columns reaches the bright village on the right: past the title page the whole screen is dimmed)
	if (Page != ELGMenuPage::Main && IsBackdrop())
	{
		Panel->SetVisibility(ESlateVisibility::HitTestInvisible);
		for (UImage* F : Fade) F->SetVisibility(ESlateVisibility::Collapsed);
	}
	GRowRight.Reset();
	GRowValue.Reset();
	if (CentredPage()) { ShowDeathLayout(R, L); return; }
	const float U = L.UnitsPerDp;
	auto SetSize = [](UTextBlock* T, int32 Pt) { FSlateFontInfo F = T->GetFont(); if (F.Size != Pt) { F.Size = Pt; T->SetFont(F); } };
	SetSize(TitleText, L.TitlePt);
	if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(TitleText->Slot)) S->SetPosition(FVector2D(L.Left, L.TitleY));
	float SelTextW = 0.f; // (the selected row's width as drawn: its band is never shorter, ML::BandWidth)
	// 1.0.36 r49 a row's real width comes from the font measure, not the 0.52-per-glyph estimate; shrunk until it fits
	// its column, never under 12 sp
	const bool bMeasure = FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer();
	auto TextWidth = [&](int32 I, const FString& Text, int32 Pt) -> float
	{
		if (!bMeasure) return ML::EstTextWidth(Text.Len(), Pt);
		const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
		FSlateFontInfo F = RowTexts[I]->GetFont();
		F.Size = Pt;
		return static_cast<float>(Measure->Measure(Text, F).X);
	};
	// (Settings > Graphics on an iPhone 16: hardly two rows at one size): the rows that hold a setting
	// ("name   < value >") share one size, the smallest any of them needs on one line; the page's other rows keep theirs
	auto HoldsSetting = [&](int32 I) { return R[I].Contains(TEXT("   <")); };
	// every row is fitted inside its own column (ML::RowRoom, ML::FitRow), measured; a row that does not fit at 12 sp
	// goes on two lines, a setting's value under its name (ML::SplitRow)
	auto Split = [&](int32 I) -> TPair<FString, FString> { const ML::FSplit At = ML::SplitRow(*R[I], R[I].Len()); return At.At >= 0 ? TPair<FString, FString>(R[I].Left(At.At), R[I].Mid(At.At + At.Skip)) : TPair<FString, FString>(R[I], FString()); };
	auto RowWidth = [&](int32 I, int32 Pt, bool bTwo) -> float
	{
		if (!bTwo) return TextWidth(I, R[I], Pt);
		const TPair<FString, FString> Lines = Split(I);
		return FMath::Max(TextWidth(I, Lines.Key, Pt), TextWidth(I, Lines.Value, Pt));
	};
	// (a setting is fitted by the widest value it can read, ML::WidestRow: it never changes its lines or its size from tap to tap)
	TArray<FString> Widest;
	for (int32 I = 0; I < RowTexts.Num() && I < R.Num(); ++I)
		Widest.Add(UTF8_TO_TCHAR(ML::WidestRow(TCHAR_TO_UTF8(*R[I]), [&](const std::string& T) { return TextWidth(I, UTF8_TO_TCHAR(T.c_str()), L.RowPt); }).c_str()));
	auto FitWidth = [&](int32 I, int32 Pt, bool bTwo) -> float
	{
		if (!bTwo) return TextWidth(I, Widest[I], Pt);
		const ML::FSplit At = ML::SplitRow(*Widest[I], Widest[I].Len());
		return At.At < 0 ? TextWidth(I, Widest[I], Pt) : FMath::Max(TextWidth(I, Widest[I].Left(At.At), Pt), TextWidth(I, Widest[I].Mid(At.At + At.Skip), Pt));
	};
	TArray<ML::FRowFit> Fits;
	int32 SettingPt = L.RowPt;
	for (int32 I = 0; I < RowTexts.Num() && I < R.Num(); ++I)
	{
		const ML::FRowFit Fit = ML::FitRow(L.RowPt, ML::RowRoom(L, I), L.BandH, U, ML::SplitRow(*R[I], R[I].Len()).At >= 0, [&](int32 Pt, bool bTwo) { return FitWidth(I, Pt, bTwo); });
		Fits.Add(Fit);
		if (HoldsSetting(I) && !Fit.bTwoLines) SettingPt = FMath::Min(SettingPt, Fit.Pt);
	}
	for (int32 I = 0; I < Fits.Num(); ++I)
	{
		UTextBlock* T = RowTexts[I];
		const bool bTwo = Fits[I].bTwoLines;
		const int32 Pt = HoldsSetting(I) && !bTwo ? SettingPt : Fits[I].Pt;
		if (bTwo) { const TPair<FString, FString> Lines = Split(I); T->SetText(FText::FromString(Lines.Key + TEXT("\n") + Lines.Value)); }
		const float DrawnW = RowWidth(I, Pt, bTwo);
		if (I == Index) SelTextW = DrawnW;
		SetSize(T, Pt);
		T->SetLineHeightPercentage(bTwo ? ML::PairLead : 1.f);
		const float TextH = Pt * 4.f / 3.f * (bTwo ? 2.f * ML::PairLead * ML::TwoLineLead : 1.f); // (each row's text in the middle of its row, whatever its size)
		const bool bSel = I == Index && !bSetupUnpicked; // (nothing marked on the setup page until a touch)
		const float Inset = (bSel ? ML::SelInsetDp : ML::RowInsetDp) * U;
		if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(T->Slot)) S->SetPosition(FVector2D(L.RowX(I) + Inset, L.RowY(I) + (L.RowH - TextH) * 0.5f));
		T->SetShadowOffset(FVector2D(2.f, 2.f));
		GRowRight.Add(L.RowX(I) + Inset + DrawnW + ML::BandTailDp * U);
		const float ValueW = HoldsSetting(I) ? TextWidth(I, Split(I).Value, Pt) : 0.f;
		GRowValue.Add(FVector2D(ML::ValueMid(L.RowX(I) + Inset, DrawnW, ValueW, bTwo), ValueW));
	}
	if (R.IsValidIndex(Index) && !bSetupUnpicked)
	{
		if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(SelBand->Slot)) { S->SetPosition(FVector2D(L.RowX(Index), L.RowY(Index) + 2.f * U)); S->SetSize(FVector2D(ML::BandWidth(L.ColW, SelTextW, U), L.BandH)); }
		if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(SelBar->Slot)) { S->SetPosition(FVector2D(L.RowX(Index), L.RowY(Index) + 2.f * U)); S->SetSize(FVector2D(5.f * U, L.BandH)); }
		SelBand->SetColorAndOpacity(FLinearColor(0.95f, 0.55f, 0.22f, 0.24f));
	}
	// the paywall's stills of Book Two, down the right of the page, their line over them
	{
#if PLATFORM_ANDROID || PLATFORM_IOS
		const bool bPhone = true;
#elif !UE_BUILD_SHIPPING
		const bool bPhone = true; // (a Mac's QA touch layer stands in for a phone: this layout is drawn only with it on)
#else
		const bool bPhone = false;
#endif
		if (PreviewArt && Page == ELGMenuPage::Paywall && LGCore::Shop::ShowsBookTwoPreview(LGShopRuntime::Build(), bPhone, LGShopRuntime::Owns(UTF8_TO_TCHAR(LGCore::Shop::FullGameId))))
		{
			if (!bPreviewArt)
				if (UTexture2D* Tex = LoadObject<UTexture2D>(nullptr, UTF8_TO_TCHAR(LGCore::Shop::BookTwoPreviewArt), nullptr, LOAD_NoWarn | LOAD_Quiet)) { PreviewArt->SetBrushFromTexture(Tex, false); bPreviewArt = true; }
			if (bPreviewArt)
			{
				const FVector2D Scr = LayoutSize.X > 100.f ? LayoutSize : ScreenUnits(this);
				const float High = Scr.Y * LGCore::Shop::BookTwoPreviewShare, Wide = High * LGCore::Shop::BookTwoPreviewWide / LGCore::Shop::BookTwoPreviewHigh;
				const FVector2D At(L.Right - Wide, -High * 0.5f + 12.f * U);
				if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(PreviewArt->Slot)) { S->SetPosition(At); S->SetSize(FVector2D(Wide, High)); }
				if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(PreviewLine->Slot)) S->SetPosition(FVector2D(At.X + Wide, At.Y - 6.f * U));
				SetSize(PreviewLine, ML::FontFor(14.f, U));
				PreviewArt->SetVisibility(ESlateVisibility::HitTestInvisible);
				PreviewLine->SetVisibility(ESlateVisibility::HitTestInvisible);
			}
		}
	}
	// the Shop's preview of the marked cosmetic, where the paywall's strip stands: its three stills, or (a build
	// without them) its colour with its line in it, never an empty box; its name over it
	PlaceShopPreview(L);
	if (Page != ELGMenuPage::Licences) // (Show places the notices)
	{
		SetSize(BodyText, ML::FontFor(BodyUnder() ? 14.f : 12.f, U));
		const FVector2D Scr = LayoutSize.X > 100.f ? LayoutSize : ScreenUnits(this);
		if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(BodyText->Slot))
		{
			if (BodyUnder())
			{
				const float BodyY = L.RowY(FMath::Min(R.Num(), L.PerCol) - 1) + L.RowH + 10.f * U;
				S->SetPosition(FVector2D(L.Left, BodyY));
				BodyText->SetWrapTextAt(Page != ELGMenuPage::Main ? Scr.X * 0.55f : Scr.X * 0.45f);
				// (the Shop's text ends short of the preview's strip on any screen)
				const float ShopWrap = FMath::Min(static_cast<float>(Scr.X) * 0.55f, FMath::Max(200.f, ShopStrip(L).X - 16.f * U - L.Left));
				if (Page == ELGMenuPage::Shop && LGShopRuntime::ShowsBefore()) BodyText->SetWrapTextAt(ShopWrap);
				// (where the rows leave no room above the hint, the page's blurb gives way; the paywall's is kept, its rows are few)
				// (the title page's blurb is long: on a phone the rows and the village say it)
				// (the page's own line count; the YOU FELL page's tip and note are three and ran into the hint)
				int32 Lines = 1;
				for (const TCHAR Ch : Body()) Lines += Ch == TEXT('\n') ? 1 : 0;
				Lines = FMath::Max(2, Lines);
				// (a blade's text is long: its lines as they break here. Where the store's answer and it do not both fit over
				// the foot line, the answer stands alone)
				if ((Page == ELGMenuPage::Shop && LGShopRuntime::ShowsBefore()) || Page == ELGMenuPage::TryOffer)
				{
					const float Wrap = Page == ELGMenuPage::Shop ? ShopWrap : static_cast<float>(Scr.X) * 0.55f;
					auto LinesOf = [&](const FString& Words)
					{
						return ML::WrappedLines(TCHAR_TO_UTF8(*Words), Wrap, [&](const std::string& Part)
						{
							const FString P = UTF8_TO_TCHAR(Part.c_str());
							return bMeasure ? static_cast<float>(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(P, BodyText->GetFont()).X) : ML::EstTextWidth(P.Len(), BodyText->GetFont().Size);
						});
					};
					Lines = LinesOf(Body());
					const FString Answer = StoreLine();
					if (!Answer.IsEmpty() && BodyY + Lines * ML::FontFor(14.f, U) * 4.f / 3.f > L.HintY) { BodyText->SetText(FText::FromString(Answer)); Lines = LinesOf(Answer); }
				}
				const bool bTooLong = BodyY + Lines * ML::FontFor(14.f, U) * 4.f / 3.f > L.HintY;
				// (the death pages keep their note, "Everything Arin carries is kept": their hint gives way instead)
				GHintGivesWay = bTooLong && (Page == ELGMenuPage::Fallen || Page == ELGMenuPage::FallenCheckpoints);
				if (Page == ELGMenuPage::Main || (bTooLong && !GHintGivesWay)) BodyText->SetVisibility(ESlateVisibility::Collapsed);
				else BodyText->SetVisibility(ESlateVisibility::HitTestInvisible);
			}
			else
			{
				const float X = L.ListRight() + L.ColGap;
				S->SetPosition(FVector2D(X, L.Top));
				BodyText->SetVisibility(L.Cols >= 3 ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
				BodyText->SetWrapTextAt(FMath::Max(200.f, L.Right - X));
			}
		}
	}
	{
		const bool bSoftHint = SoftBackbuffer();
		SetSize(HintText, bSoftHint ? FMath::RoundToInt(L.HintPt * 1.4f) : L.HintPt);
		if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(HintText->Slot)) S->SetPosition(FVector2D(L.Left, HintTop(L)));
		HintText->SetColorAndOpacity(FSlateColor(bSoftHint ? FLinearColor(0.92f, 0.9f, 0.86f) : FLinearColor(0.78f, 0.76f, 0.72f)));
		HintText->SetText(FText::FromString(TEXT("Tap a row to choose  \u00B7  tap < or > to change a setting  \u00B7  tap outside to go back")));
		if (Page == ELGMenuPage::Fallen || Page == ELGMenuPage::NextPart) HintText->SetText(FText::FromString(TEXT("Tap a choice")));
		if (IsPartEndOffer()) HintText->SetText(FText::FromString(TEXT("Tap a choice")));
		if (GHintGivesWay && (Page == ELGMenuPage::Fallen || Page == ELGMenuPage::FallenCheckpoints)) HintText->SetText(FText::GetEmpty());
		// the Shop says its one extra rule: the first tap on a blade shows it, the second buys
		if (Page == ELGMenuPage::Shop && LGShopRuntime::ShowsBefore()) HintText->SetText(FText::FromString(UTF8_TO_TCHAR(LGCore::Shop::ShopTapHint)));
		// the Share anonymous usage row says what it sends on the foot line too (a list three columns wide hides the side text)
		if (Page == ELGMenuPage::Settings && R.IsValidIndex(Index) && R[Index].StartsWith(UTF8_TO_TCHAR(LGCore::Events::RowLabel))) HintText->SetText(FText::FromString(UTF8_TO_TCHAR(LGCore::Events::RowHintFor(LGCore::Shop::Sells(LGShopRuntime::Build())))));
		// and the story reminder's row says what it sends, or that the phone blocks it
		if (Page == ELGMenuPage::Settings && R.IsValidIndex(Index) && R[Index].StartsWith(UTF8_TO_TCHAR(LGCore::Reminder::RowLabel))) { const ULGSaveSubsystem* Sv = Saves(this); const ULGSettingsSave* St = Sv ? Sv->GetSettings() : nullptr; HintText->SetText(FText::FromString(UTF8_TO_TCHAR(LGCore::Reminder::RowHint(!St || St->bReminder, LGReminder::Permission())))); }
		HintText->SetWrapTextAt(L.Right - L.Left);
	}
	if (Page == ELGMenuPage::NextPart) PlaceNextArt(ML::MarginDp * U, 12.f * U, L.Left, 16.f * U, 200.f * U);
}

// (an iPhone 16): YOU FELL, its chooser and the first-launch Graphics page, centred in the safe area
// (LGCore::Death::PageLayout), every row at one size, the text centred in its row, the note under the list; no hint
void ULGMenuWidget::ShowDeathLayout(const TArray<FString>& R, const LGCore::MenuLayout::FLayout& L)
{
	namespace ML = LGCore::MenuLayout;
	namespace D = LGCore::Death;
	const float U = L.UnitsPerDp;
	auto SetSize = [](UTextBlock* T, int32 Pt) { FSlateFontInfo F = T->GetFont(); if (F.Size != Pt) { F.Size = Pt; T->SetFont(F); } };
	SetSize(TitleText, L.TitlePt);
	if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(TitleText->Slot)) S->SetPosition(FVector2D(0.f, L.TitleY));
	// one size for every row: the widest row measured, the size brought down until it fits inside its band
	const float MaxW = L.ColW - 2.f * ML::RowInsetDp * U;
	const int32 MinPt = ML::FontFor(D::PageMinTextSp, U);
	int32 Pt = L.RowPt;
	if (FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer() && RowTexts.Num())
	{
		const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
		for (int32 Guard = 0; Guard < 24; ++Guard)
		{
			FSlateFontInfo F = RowTexts[0]->GetFont();
			F.Size = Pt;
			float Widest = 0.f;
			for (const FString& Row : R) Widest = FMath::Max(Widest, static_cast<float>(Measure->Measure(Row, F).X));
			const int32 Next = D::SharedRowPt(Pt, MinPt, Widest, MaxW);
			if (Next >= Pt) break;
			Pt = Next;
		}
	}
	else
	{
		int32 Chars = 0;
		for (const FString& Row : R) Chars = FMath::Max(Chars, Row.Len());
		Pt = D::SharedRowPt(L.RowPt, MinPt, ML::EstTextWidth(Chars, L.RowPt), MaxW);
	}
	for (int32 I = 0; I < RowTexts.Num() && I < R.Num(); ++I)
	{
		SetSize(RowTexts[I], Pt);
		// (centred in its row: the selected row's text no longer moves, and all of it sits inside the tap box)
		if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(RowTexts[I]->Slot)) S->SetPosition(FVector2D(L.RowX(I) + L.ColW * 0.5f, L.RowY(I) + L.RowH * 0.5f));
		RowTexts[I]->SetShadowOffset(FVector2D(2.f, 2.f));
	}
	if (R.IsValidIndex(Index))
	{
		const FVector2D At(L.RowX(Index), L.RowY(Index) + (L.RowH - L.BandH) * 0.5f);
		if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(SelBand->Slot)) { S->SetPosition(At); S->SetSize(FVector2D(L.ColW, L.BandH)); }
		if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(SelBar->Slot)) { S->SetPosition(At); S->SetSize(FVector2D(5.f * U, L.BandH)); }
		SelBand->SetColorAndOpacity(FLinearColor(0.95f, 0.55f, 0.22f, 0.24f));
	}
	// the Graphics page asks for a choice: every row a button of the same width, the marked one lit over it
	if (Page == ELGMenuPage::GraphicsSetup)
		for (int32 I = 0; I < RowPlates.Num() && I < R.Num(); ++I)
		{
			if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(RowPlates[I]->Slot)) { S->SetPosition(FVector2D(L.RowX(I), L.RowY(I) + (L.RowH - L.BandH) * 0.5f)); S->SetSize(FVector2D(L.ColW, L.BandH)); }
			// (a grey row is no button: it stands there without its plate)
			RowPlates[I]->SetVisibility(RowIsHeld(Page, R[I]) ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
		}
	// the note centred under the list, as wide as it; no hint on these pages
	BodyText->SetText(FText::FromString(CentredNote()));
	SetSize(BodyText, L.HintPt);
	if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(BodyText->Slot)) S->SetPosition(FVector2D(0.f, L.HintY));
	BodyText->SetWrapTextAt(L.ListRight() - L.Left);
	BodyText->SetVisibility(ESlateVisibility::HitTestInvisible);
	HintText->SetText(FText::GetEmpty());
	GHintGivesWay = false;
}

void ULGMenuWidget::Step(int32 Dir)
{
	const TArray<FString> R = Rows();
	const int32 N = R.Num();
	NewGame.Disarm();
	// the first key on the setup page marks the first row (nothing was marked)
	if (bSetupUnpicked) { bSetupUnpicked = false; Index = 0; Show(); return; }
	if (Page == ELGMenuPage::GraphicsSetup || Page == ELGMenuPage::Graphics)
	{
		// (past the presets this phone cannot show)
		std::vector<std::string> Words;
		for (const FString& Row : R) Words.push_back(TCHAR_TO_UTF8(*Row));
		Index = LGCore::Preset::StepRow(Words, Index, Dir, ULGSaveSubsystem::PresetPhone());
	}
	else if (N > 0) Index = (Index + Dir + N) % N;
	LGAudio::Event(this, TEXT("ui.move"), FVector::ZeroVector, 1.f, TEXT("cursor"));
	Show();
}

void ULGMenuWidget::Adjust(int32 Dir)
{
	// the Shop's try row with keys or a pad: left / right changes the blade it names (a phone marks a blade's row)
	if (Page == ELGMenuPage::Shop && LGShopRuntime::ShowsBefore())
	{
		const std::vector<LGCore::Shop::FRow> SR = LGShopRuntime::ShopRows(ShopTryFor);
		if (Index < 0 || Index >= static_cast<int32>(SR.size()) || SR[Index].Act != LGCore::Shop::ERow::Try) return;
		ShopTryFor = UTF8_TO_TCHAR(LGCore::Shop::TryNext(SR[Index].Id, Dir, LGShopRuntime::Owned(), LGShopRuntime::TryState()).c_str());
		LGAudio::Event(this, TEXT("ui.move"), FVector::ZeroVector, 1.f, TEXT("setting"));
		Show();
		return;
	}
	ULGSaveSubsystem* S = Saves(this);
	ULGSettingsSave* Set = S ? S->GetSettings() : nullptr;
	if ((Page != ELGMenuPage::Settings && Page != ELGMenuPage::Controls && Page != ELGMenuPage::Graphics) || !Set) return;
	// by the row's own name (the rows differ between a phone and a desktop)
	const TArray<FString> R = Rows();
	if (!R.IsValidIndex(Index) || !R[Index].Contains(TEXT("   <"))) return;
	const FString Row = R[Index];
	LGAudio::Event(this, TEXT("ui.move"), FVector::ZeroVector, 1.f, TEXT("setting"));
	if (Row.StartsWith(TEXT("Graphics quality")))
	{
		// a phone: Auto, Low .. Epic; a desktop: Low .. Epic
		const int32 Min = LGTouch::IsOn() ? -1 : 0;
		const int32 Next = LGCore::Graphics::NextLevel(Set->bQualityAuto ? -1 : FMath::Clamp(Set->Quality, 0, 3), Dir, Min, S->LevelCeiling());
		Set->bQualityAuto = Next < 0;
		if (Next >= 0) Set->Quality = Next;
	}
	else if (Row.StartsWith(TEXT("Frame rate")))
	{
		// (30 / 60 / 90 / 120 as this screen shows them; the pick is the player's own from here on)
		Set->FrameRate = LGCore::Graphics::NextFrameRate(ULGSaveSubsystem::FrameRateOf(Set), ULGSaveSubsystem::FrameChoices(), Dir);
		Set->bFrameRateChosen = true;
	}
	else if (Row.StartsWith(TEXT("Resolution"))) Set->ResolutionScale = LGCore::Graphics::NextResolution(Set->ResolutionScale, Dir);
	else if (Row.StartsWith(TEXT("Visual effects"))) Set->EffectsLevel = LGCore::Graphics::NextEffects(Set->EffectsLevel, Dir, S->LevelCeiling());
	else if (Row.StartsWith(TEXT("Adaptive quality"))) Set->bAdaptive = !Set->bAdaptive;
	else if (Row.StartsWith(TEXT("HD textures"))) LGPacks::SetHDUserOn(!LGPacks::HDUserOn());
	else if (Row.StartsWith(UTF8_TO_TCHAR(LGCore::Account::Label(PLATFORM_IOS != 0)))) LGAccountRuntime::SignIn(); // (either half of the row signs in)
	else if (Row.StartsWith(UTF8_TO_TCHAR(LGCore::Events::RowLabel))) { Set->bShareUsage = !Set->bShareUsage; LGEventsRuntime::SetEnabled(Set->bShareUsage); }
	else if (Row.StartsWith(UTF8_TO_TCHAR(LGCore::Reminder::RowLabel))) { Set->bReminder = !Set->bReminder; LGReminder::SetEnabled(Set->bReminder); } // (English, Hindi, Off, round and round; the left half steps back)
	else if (Row.StartsWith(TEXT("Subtitles")))
	{
		const LGCore::FSubtitles To = LGCore::SubtitlesNext(Set->bSubtitles, ULGHudWidget::SubtitlesInHindi(this), Set->SubtitleLanguage, Dir);
		Set->bSubtitles = To.bOn;
		Set->SubtitleLanguage = To.Choice;
	}
	// (Story, Warrior, Godslayer, round and round; the left half steps back)
	else if (Row.StartsWith(UTF8_TO_TCHAR(LGCore::Difficulty::RowLabel)) && S) S->SetDifficulty(LGCore::Difficulty::Next(ULGSaveSubsystem::Difficulty(this), Dir));
	else if (Row.StartsWith(TEXT("Volume"))) Set->Volume = FMath::Clamp(Set->Volume + 0.1f * Dir, 0.f, 1.f);
	else if (Row.StartsWith(TEXT("Music"))) Set->Music = ULGMusicSubsystem::NextVolumeStep(Set->Music, Dir);
	else if (Row.StartsWith(TEXT("Effects"))) Set->Effects = FMath::Clamp(FMath::RoundToFloat((Set->Effects + 0.1f * Dir) * 10.f) / 10.f, 0.f, 1.f);
	else if (Row.StartsWith(TEXT("Voice"))) Set->VoiceLevel = FMath::Clamp(FMath::RoundToFloat((Set->VoiceLevel + 0.1f * Dir) * 10.f) / 10.f, 0.f, 1.f);
	else if (Row.StartsWith(TEXT("Button size"))) Set->ButtonScale = FMath::Clamp(FMath::RoundToFloat((Set->ButtonScale + 0.1f * Dir) * 10.f) / 10.f, LGCore::Controls::ScaleMin, LGCore::Controls::ScaleMax); // (70-160%; the touch layer's RepairLayout refuses a size this screen cannot fit)
	else if (Row.StartsWith(TEXT("Jump button"))) Set->bJumpButton = !Set->bJumpButton;
	else if (Row.StartsWith(TEXT("Vibration"))) { Set->bHaptics = !Set->bHaptics; LGTouch::Buzz(this, 40, 0.8f); }
	else if (Row.StartsWith(TEXT("Auto camera"))) Set->bAutoCamera = !Set->bAutoCamera;
	else if (Row.StartsWith(TEXT("Controls   <"))) { Set->ControlScheme = Set->ControlScheme == 0 ? 1 : 0; Set->bNewControlsSeen = true; LGTouch::SetSchemeSimple(Set->ControlScheme != 0); }
	else if (Row.StartsWith(TEXT("Hand"))) Set->bMirror = !Set->bMirror;
	else if (Row.StartsWith(TEXT("Extra HEAVY"))) Set->bExtraHeavy = !Set->bExtraHeavy;
	else if (Row.StartsWith(TEXT("Extra BLOCK"))) Set->bExtraBlock = !Set->bExtraBlock;
	else if (Row.StartsWith(TEXT("Hold time")))
	{
		// 0.20 / 0.25 / 0.30 / 0.40 s
		static const float Steps[] = { 0.2f, 0.25f, 0.3f, 0.4f };
		int32 I = 1;
		for (int32 K = 0; K < 4; ++K) if (FMath::IsNearlyEqual(Set->HoldTime, Steps[K], 0.01f)) I = K;
		Set->HoldTime = Steps[FMath::Clamp(I + Dir, 0, 3)];
	}
	else if (Row.StartsWith(TEXT("Guard"))) Set->bGuardToggle = !Set->bGuardToggle;
	else if (Row.StartsWith(TEXT("Auto-run"))) Set->bAutoRun = !Set->bAutoRun;
	else if (Row.StartsWith(TEXT("Auto-attack"))) Set->bAutoAttack = !Set->bAutoAttack;
	else if (Row.StartsWith(TEXT("Auto-loot"))) Set->bAutoLoot = !Set->bAutoLoot;
	else if (Row.StartsWith(TEXT("Auto-target"))) Set->bAutoTarget = !Set->bAutoTarget;
	else if (Row.StartsWith(TEXT("Auto-dodge"))) Set->bAutoDodge = !Set->bAutoDodge;
	else if (Row.StartsWith(TEXT("Auto-interact"))) Set->bAutoInteract = !Set->bAutoInteract;
	else if (Row.StartsWith(TEXT("Opacity"))) Set->ButtonOpacity = FMath::Clamp(FMath::RoundToFloat((Set->ButtonOpacity + 0.05f * Dir) * 20.f) / 20.f, LGCore::Controls::AlphaMin, 1.f);
	else if (Row.StartsWith(TEXT("Practice language"))) Set->PracticeLanguage = Set->PracticeLanguage == 1 ? 0 : 1;
	else if (Row.StartsWith(TEXT("Camera shake"))) Set->CameraShake = FMath::Clamp(FMath::RoundToFloat((Set->CameraShake + 0.05f * Dir) * 20.f) / 20.f, 0.f, 1.f);
	S->SaveSettings();
	S->ApplySettings(GetWorld());
	if (ULGTouchWidget* T = TouchOf(this)) T->ApplyLayout();
	Show();
}

void ULGMenuWidget::Back()
{
	// the "YOU FELL" page needs a choice (Esc, Back and a tap off the list do nothing there)
	if (Page == ELGMenuPage::Fallen) return;
	// the Graphics preset needs a choice too; leaving the HD prompt or the lag card is their last answer
	if (Page == ELGMenuPage::GraphicsSetup) return;
	if (Page == ELGMenuPage::HDPrompt || Page == ELGMenuPage::LagCard) { Index = FMath::Max(0, Rows().Num() - 1); bSetupUnpicked = false; Pick(); return; }
	// leaving the next-part card goes on into the part (Esc, Back or a tap off the list: the story's way forward)
	if (Page == ELGMenuPage::NextPart) { Index = 0; Pick(); return; }
	if (Page != ELGMenuPage::Pause || Stack.Num() > 0) LGAudio::Event(this, TEXT("ui.back"), FVector::ZeroVector, 1.f, TEXT("back"));
	if (bWaitingKey) { bWaitingKey = false; Show(); return; }
	// leaving the try-on's card (Not now, Back, Esc, a tap off the list) is its "not now": over play, back to the
	// game; over the title page, back to that page (below)
	if (Page == ELGMenuPage::TryOffer)
	{
		LGShopRuntime::ClearFlow();
		if (Stack.Num() == 0) { Close(); return; }
	}
	// backing out of an armed New Game only disarms it
	if (NewGame.bArmed) { NewGame.Disarm(); Show(); return; }
	// backing out of the "new controls" card keeps the new controls (they were preselected)
	if (Page == ELGMenuPage::NewControls) { Index = 0; Pick(); return; }
	if (Page == ELGMenuPage::HDNotice) { Index = 0; Pick(); return; }
	// leaving the chapter-pack gate: nothing pending, the save untouched; the page it came from, else the title menu
	// (over the title's village), else (a chapter's end) the title screen, where Continue starts that chapter again
	if (Page == ELGMenuPage::Download)
	{
		if (ULGSaveSubsystem* S = Saves(this)) S->CancelOpen();
		GateMap.Reset();
		if (Stack.Num() == 0)
		{
			const ALGGameMode* M = GetWorld() ? GetWorld()->GetAuthGameMode<ALGGameMode>() : nullptr;
			if (M && M->IsMenuBackdrop()) { Page = ELGMenuPage::Main; Index = 0; Show(); }
			else UGameplayStatics::OpenLevel(this, FName(TEXT("/Game/Maps/L_Chapter1_Village")), true, TEXT("devMenu=1"));
			return;
		}
	}
	// "Not now" on the paywall at Chapter One's end: the title screen, where Continue offers it again
	if (IsPartEndOffer())
	{
		LGShopRuntime::DropTryOffer(); // (he has just said not now to one offer: no second one on the title page)
		bPaywallChapterEnd = false;
		PaywallPart = 0;
		UGameplayStatics::OpenLevel(this, FName(TEXT("/Game/Maps/L_Chapter1_Village")), true, TEXT("devMenu=1"));
		return;
	}
	if (Stack.Num() == 0)
	{
		// the main menu has nowhere to go back to; the pause menu resumes
		if (Page == ELGMenuPage::Pause) Close();
		return;
	}
	Page = Stack.Pop();
	Index = 0;
	NoticePage = 0;
	MovePage = 0;
	Show();
}

void ULGMenuWidget::Pick()
{
	if (!LGCore::PicksAfterHindi(HindiGoneFor)) return; // (the second half of a double tap or press)
	ULGSaveSubsystem* S = Saves(this);
	const TArray<FString> R = Rows();
	if (R.IsValidIndex(Index) && RowIsHeld(Page, R[Index])) { LGAudio::Event(this, TEXT("ui.back"), FVector::ZeroVector, 1.f, TEXT("locked")); return; }
	LGAudio::Event(this, TEXT("ui.select"), FVector::ZeroVector, 1.f, TEXT("pick"));
	if (!R.IsValidIndex(Index) || bSetupUnpicked) return;
	const FString Row = R[Index];
	switch (Page)
	{
	// a preset picked on the first-launch page: applied, then the HD prompt for HD / Ultra, then the title menu
	case ELGMenuPage::GraphicsSetup:
	{
		const LGCore::Preset::EPreset P = LGCore::Preset::FromRow(TCHAR_TO_UTF8(*Row));
		if (P == LGCore::Preset::None || !S) break;
		S->ApplyPreset(LGCore::Preset::PickOf(P, LGCore::Preset::Clamp(ULGSaveSubsystem::SavedPreset()), ULGSaveSubsystem::PresetPhone()), GetWorld());
		HDKind = static_cast<int32>(LGCore::Preset::HDPrompt(P, PLATFORM_ANDROID != 0, LGPacks::HDCapable(), LGPacks::HDOn()));
		if (HDKind != static_cast<int32>(LGCore::Preset::EHD::None) && HDKind != static_cast<int32>(LGCore::Preset::EHD::Ready)) Page = ELGMenuPage::HDPrompt;
		else Page = Stack.Num() ? Stack.Pop() : ELGMenuPage::Main;
		Index = 0;
		Show();
		break;
	}
	case ELGMenuPage::HDPrompt:
		// ("Not now" keeps the rest of the preset with the standard textures; Settings > HD textures turns them on later)
		if (Row == TEXT("Not now")) LGPacks::SetHDUserOn(false);
		Page = Stack.Num() ? Stack.Pop() : ELGMenuPage::Main;
		Index = 0;
		Show();
		break;
	case ELGMenuPage::NextPart:
	{
		// (the part is saved already: the title screen's Continue opens it too)
		const bool bOn = Row != UTF8_TO_TCHAR(LGCore::Flow::TitleRow);
		const int32 To = NextTo;
		const FString Cp = NextCheckpoint;
		LGEventsRuntime::StageReached(NextEnded, UTF8_TO_TCHAR(bOn ? LGCore::Flow::ContinueKey : LGCore::Flow::TitleKey));
		UE_LOG(LogLastGod, Log, TEXT("LGMenu: next-part card answered \"%s\""), *Row);
		NextTo = 0;
		if (bOn && S) { Close(); S->OpenChapter(this, To, Cp); }
		else UGameplayStatics::OpenLevel(this, FName(TEXT("/Game/Maps/L_Chapter1_Village")), true, TEXT("devMenu=1"));
		break;
	}
	case ELGMenuPage::LagCard:
		if (S && Row.StartsWith(TEXT("Switch to"))) S->ApplyPreset(LGCore::Preset::LowerOn(LGCore::Preset::Clamp(ULGSaveSubsystem::SavedPreset()), ULGSaveSubsystem::PresetPhone()), GetWorld());
		UE_LOG(LogLastGod, Log, TEXT("Graphics: lag card answered \"%s\""), *Row);
		Close();
		break;
	case ELGMenuPage::Fallen:
		if (ALGGameMode* M = GetWorld() ? GetWorld()->GetAuthGameMode<ALGGameMode>() : nullptr)
		{
			if (Row == UTF8_TO_TCHAR(LGCore::Death::RowRetry)) { Close(); M->FallenRetry(); }
			else if (Row == UTF8_TO_TCHAR(LGCore::Death::RowChoose)) Open(ELGMenuPage::FallenCheckpoints);
			else if (Row == UTF8_TO_TCHAR(LGCore::Death::RowTitle)) M->FallenTitle();
		}
		break;
	case ELGMenuPage::FallenCheckpoints:
		if (Row == UTF8_TO_TCHAR(LGCore::Death::RowBack)) { Back(); break; }
		if (ALGGameMode* M = GetWorld() ? GetWorld()->GetAuthGameMode<ALGGameMode>() : nullptr)
		{
			TArray<TPair<FString, FString>> List;
			FString Current;
			M->FallenCheckpoints(List, Current);
			if (!List.IsValidIndex(Index)) break;
			const FString Id = List[Index].Key;
			Close();
			M->FallenAt(Id);
		}
		break;
	case ELGMenuPage::Main:
		if (Row.StartsWith(TEXT("Continue")) && S && S->HasSave())
		{
			// Part 2: a save at Part 1's ending goes on into Chapter IV
			int To = S->GetSave()->Chapter;
			std::string ToCp;
			LGCore::ContinueTarget(S->GetSave()->Chapter, TCHAR_TO_UTF8(*S->GetSave()->Checkpoint), To, ToCp);
			if (!LGShopRuntime::CanPlay(To)) { PaywallPart = To; PaywallCheckpoint = UTF8_TO_TCHAR(ToCp.c_str()); bPaywallChapterEnd = false; Open(ELGMenuPage::Paywall); break; }
			Close();
			S->OpenChapter(this, To, UTF8_TO_TCHAR(ToCp.c_str()));
		}
		else if (LGCore::NewGameGate::IsRow(TCHAR_TO_UTF8(*Row)) && S)
		{
			// one tap on New Game (the row under Continue) erased the save at once; with a save present the
			// first pick arms the row and the second starts the new game
			if (!NewGame.Pick(S->HasSave())) { Show(); break; }
			// the first New Game after the update asks Story or Warrior once (the card starts the game)
			if (S->GetSettings() && LGCore::Difficulty::ShouldAsk(S->GetSettings()->bDifficultyAsked) && !FParse::Param(LGLaunch::Line(), TEXT("devNoMenu"))) { Open(ELGMenuPage::Difficulty); break; }
			S->NewGame();
			Close();
			S->OpenChapter(this, 1, TEXT("arrival"));
		}
		// the harder-modes line leads to its setting
		else if (bHarderHintNow && Row == UTF8_TO_TCHAR(LGCore::Difficulty::HarderHint(ULGSaveSubsystem::Difficulty(this)))) OpenDifficultySetting();
		// his yes to Hindi: on and saved at once; the row goes, and the foot line says so and where it is changed
		else if (Row == UTF8_TO_TCHAR(LGCore::HindiOfferRow)) { ULGHudWidget::ChooseHindi(this); bHindiJustOn = true; bHindiStood = false; HindiGoneFor = 0.f; Index = 0; Show(); }
		else if (Row == TEXT("Chapter Select")) Open(ELGMenuPage::Chapters);
		else if (Row == UTF8_TO_TCHAR(LGCore::Shop::BookTwoEntry(LGShopRuntime::Build()).c_str())) Open(ELGMenuPage::BookTwo);
		else if (Row == TEXT("Shop")) Open(ELGMenuPage::Shop);
		else if (Row == TEXT("Settings")) Open(ELGMenuPage::Settings);
		else if (Row == TEXT("Rate on Google Play") || Row == UTF8_TO_TCHAR(LGCore::Store::RateRowIos)) LGReview::OpenStorePage();
		else if (Row == TEXT("Quit")) UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
		break;
	case ELGMenuPage::Chapters:
	{
		// a Book chapter opens its list of parts; an unreached one and the Coming soon card do nothing
		if (Row == TEXT("Back")) { Back(); break; }
		const int32 Reached = S && S->HasSave() ? LGCore::ReachedOnLoad(S->GetSave()->Reached, S->GetSave()->Chapter) : 1;
		const int32 C = Index + 1;
		if (Row == UTF8_TO_TCHAR(LGCore::Shop::BookTwoEntry(LGShopRuntime::Build()).c_str())) { Open(ELGMenuPage::BookTwo); break; }
		if (LGCore::Book::IsComingSoonRow(TCHAR_TO_UTF8(*Row)) || !LGCore::Book::SelectRowOpen(C, Reached) || LGCore::Shop::PartNotHere(LGShopRuntime::Build(), LGCore::Book::FirstPartOf(C))) { LGAudio::Event(this, TEXT("ui.back"), FVector::ZeroVector, 1.f, TEXT("locked")); break; }
		BookChapter = C;
		Open(ELGMenuPage::ChapterParts);
		break;
	}
	case ELGMenuPage::BookTwo:
		if (Row == TEXT("Back")) { Back(); break; }
		// (QA: the part's checkpoint at the drumback beat)
		if (Row == LGMenuQA::DrumbackRow) { if (S) { if (!S->HasSave()) S->NewGame(); Close(); S->OpenChapter(this, LGCore::Shop::BookTwoFirstPart, TEXT("drumback")); } break; }
		if (Row == UTF8_TO_TCHAR(LGCore::Shop::RestoreRow)) { LGShopRuntime::Restore(); Show(); break; }
		if (Row.Contains(TEXT("coming soon")) || Row.EndsWith(UTF8_TO_TCHAR(LGCore::Shop::NotHereTag))) { LGAudio::Event(this, TEXT("ui.back"), FVector::ZeroVector, 1.f, TEXT("locked")); break; }
		if (!LGShopRuntime::CanPlay(LGCore::Shop::BookTwoFirstPart + Index)) { PaywallPart = 0; bPaywallChapterEnd = false; Open(ELGMenuPage::Paywall); break; }
		// (a chapter whose row says "finish Chapter I first" does not open)
		if (!LGCore::Shop::BookTwoPartOpen(LGCore::Shop::BookTwoFirstPart + Index, S && S->HasSave() ? S->GetSave()->BookTwoReached : 0)) { LGAudio::Event(this, TEXT("ui.back"), FVector::ZeroVector, 1.f, TEXT("locked")); break; }
		if (S) { if (!S->HasSave()) S->NewGame(); Close(); S->OpenChapter(this, LGCore::Shop::BookTwoFirstPart + Index, FString()); }
		break;
	case ELGMenuPage::Paywall:
		if (Row == TEXT("Play Book Two") || Row == TEXT("Play on"))
		{
			LGShopRuntime::ClearFlow();
			const int32 To = Row == TEXT("Play on") ? PaywallPart : LGCore::Shop::BookTwoFirstPart;
			const FString Cp = Row == TEXT("Play on") ? PaywallCheckpoint : FString();
			PaywallPart = 0; bPaywallChapterEnd = false;
			if (S) { if (!S->HasSave()) S->NewGame(); Close(); S->OpenChapter(this, To, Cp); }
			break;
		}
		if (Row.StartsWith(TEXT("Unlock"))) { LGShopRuntime::Buy(UTF8_TO_TCHAR(LGCore::Shop::FullGameId)); Show(); break; }
		if (Row == UTF8_TO_TCHAR(LGCore::Shop::RestoreRow)) { LGShopRuntime::Restore(); Show(); break; }
		LGShopRuntime::ClearFlow();
		Back();
		break;
	case ELGMenuPage::Shop:
	{
		if (Row == TEXT("Back")) { LGShopRuntime::ClearFlow(); Back(); break; }
		if (Row == UTF8_TO_TCHAR(LGCore::Shop::RestoreRow)) { LGShopRuntime::Restore(); Show(); break; }
		if (Row == TEXT("Wear the defaults")) { LGShopRuntime::Equip(this, UTF8_TO_TCHAR(LGCore::Shop::DefaultBlade)); LGShopRuntime::Equip(this, UTF8_TO_TCHAR(LGCore::Shop::DefaultTrail)); LGShopRuntime::Equip(this, UTF8_TO_TCHAR(LGCore::Shop::DefaultOutfit)); Show(); break; }
		// the row by the page's own list (LGCore::Shop::ShopRows: the try row stands after the products)
		const std::vector<LGCore::Shop::FRow> SR = LGShopRuntime::ShopRows(ShopTryFor);
		if (Index < 0 || Index >= static_cast<int32>(SR.size())) break;
		const FString Id = UTF8_TO_TCHAR(SR[Index].Id.c_str());
		// "Try <name> in one fight": asked for here, on his chains when the next fight begins (LGShopRuntime::TryOn)
		if (SR[Index].Act == LGCore::Shop::ERow::Try) { LGShopRuntime::TryOn(this, Id); Show(); break; }
		// (the line that says a try is waiting for its fight: nothing to pick)
		if (SR[Index].Act != LGCore::Shop::ERow::Product) { LGAudio::Event(this, TEXT("ui.back"), FVector::ZeroVector, 1.f, TEXT("locked")); break; }
		const LGCore::Shop::Product* Item = LGCore::Shop::Find(SR[Index].Id);
		if (!Item) break;
		if (Item->Kind == LGCore::Shop::EKind::Unlock) { if (!LGShopRuntime::Owns(Id)) { PaywallPart = 0; bPaywallChapterEnd = false; Open(ELGMenuPage::Paywall); } break; }
		if (LGShopRuntime::Owns(Id)) LGShopRuntime::Equip(this, Id);
		else LGShopRuntime::Buy(Id);
		Show();
		break;
	}
	// the try-on's card. Keep it: the store's own purchase flow, as the Shop's row; anything else leaves the card
	case ELGMenuPage::TryOffer:
		if (Row.StartsWith(TEXT("Keep it")) && !LGShopRuntime::Owns(TryOfferId)) { LGShopRuntime::Buy(TryOfferId); Show(); break; }
		Back();
		break;
	case ELGMenuPage::ChapterParts:
		if (Row == TEXT("Back")) { Back(); break; }
		if (S)
		{
			const int32 Part = LGCore::Book::FirstPartOf(BookChapter) + Index;
			if (Part < 1 || Part > UE_ARRAY_COUNT(ChapterStarts)) break;
			// a part that is not here meets the closing card
			if (!LGShopRuntime::CanPlay(Part)) { PaywallPart = Part; PaywallCheckpoint = ChapterStarts[Part - 1]; bPaywallChapterEnd = false; Open(ELGMenuPage::Paywall); break; }
			if (!S->HasSave()) S->NewGame();
			Close();
			S->OpenChapter(this, Part, ChapterStarts[Part - 1]);
		}
		break;
	case ELGMenuPage::Pause:
		if (Row == TEXT("Resume")) Close();
		else if (Row == TEXT("Controls")) Open(ELGMenuPage::Controls);
		else if (Row == TEXT("Move List")) Open(ELGMenuPage::MoveList);
		else if (Row == TEXT("Upgrades")) Open(ELGMenuPage::Upgrades);
		else if (Row == TEXT("Settings")) Open(ELGMenuPage::Settings);
		// "Difficulty: Story" opens Settings with its row marked (never the last branch: that one quits)
		else if (Row.StartsWith(UTF8_TO_TCHAR(LGCore::Difficulty::RowLabel))) OpenDifficultySetting();
		else UGameplayStatics::OpenLevel(this, FName(TEXT("/Game/Maps/L_Chapter1_Village")), true, TEXT("devMenu=1"));
		break;
	case ELGMenuPage::Controls:
		if (Row == TEXT("Customize controls"))
		{
			// the menu closes and the layer takes the fingers until DONE
			ULGTouchWidget* T = TouchOf(this);
			EditorUnder = Stack;
			Close();
			bUnderEditor = T != nullptr;
			if (T) T->BeginEdit();
		}
		else if (Row == TEXT("Reset button layout") && S && S->GetSettings())
		{
			S->GetSettings()->ButtonOffsets.Reset();
			S->GetSettings()->ButtonScale = 1.f;
			// Simple: every disc back to its place and size; the hand is kept (LGCore::Controls::Reset)
			S->GetSettings()->LayoutText = UTF8_TO_TCHAR(LGCore::Controls::SaveLayout(LGCore::Controls::Reset(S->GetSettings()->bMirror)).c_str());
			S->GetSettings()->ButtonSizes.Reset();
			S->SaveSettings();
			if (ULGTouchWidget* T = TouchOf(this)) T->ApplyLayout();
			Show();
		}
		else if (Row == TEXT("Back")) Back();
		else Adjust(1);
		break;
	case ELGMenuPage::Download:
		if (Row == TEXT("Retry")) { LGPacks::RetryMap(GateMap); GateBlock = 0; Index = 0; Show(); }
		else Back();
		break;
	case ELGMenuPage::HDNotice:
		if (S && S->GetSettings()) { S->GetSettings()->bHDNoticeSeen = true; S->SaveSettings(); }
		if (Row == TEXT("Turn HD off")) LGPacks::SetHDUserOn(false);
		Page = Stack.Num() ? Stack.Pop() : ELGMenuPage::Main;
		Index = 0;
		Show();
		break;
	case ELGMenuPage::NewControls:
		if (S && S->GetSettings())
		{
			S->GetSettings()->ControlScheme = Row == TEXT("Keep classic") ? 0 : 1;
			S->GetSettings()->bNewControlsSeen = true;
			LGTouch::SetSchemeSimple(S->GetSettings()->ControlScheme != 0);
			S->SaveSettings();
			if (ULGTouchWidget* T = TouchOf(this)) T->ApplyLayout();
		}
		Close();
		// the "progress kept" toast waited for this card (LGCore::Book::ProgressKeptWhen): now it shows
		if (S && GetWorld() && LGCore::Book::ProgressKeptIn(GetWorld()->GetAuthGameMode<ALGGameMode>() ? GetWorld()->GetAuthGameMode<ALGGameMode>()->GetChapter() : 1) && S->TakeProgressKept())
			if (ULGProgressSubsystem* Progress = GetWorld()->GetSubsystem<ULGProgressSubsystem>())
				Progress->Toast(UTF8_TO_TCHAR(LGCore::Book::ProgressKeptToast), ULGProgressSubsystem::Amber, 8.f);
		break;
	case ELGMenuPage::Difficulty:
		if (S)
		{
			// (the card's rows are the modes in the save's order: Story, Warrior, Godslayer)
			S->SetDifficulty(LGCore::Difficulty::FromSave(Index));
			S->NewGame();
			Close();
			S->OpenChapter(this, 1, TEXT("arrival"));
		}
		break;
	case ELGMenuPage::Graphics:
		if (Row == TEXT("Back")) Back();
		// a preset row applies it at once (mid-run too: the pause menu's Settings > Graphics)
		else if (const LGCore::Preset::EPreset P = LGCore::Preset::FromRow(TCHAR_TO_UTF8(*Row)); P != LGCore::Preset::None && S)
		{
			// (the row his saved HD is shown as keeps HD saved; the HD card is about the row he picked)
			S->ApplyPreset(LGCore::Preset::PickOf(P, LGCore::Preset::Clamp(ULGSaveSubsystem::SavedPreset()), ULGSaveSubsystem::PresetPhone()), GetWorld());
			const int32 Kind = static_cast<int32>(LGCore::Preset::HDPrompt(P, PLATFORM_ANDROID != 0, LGPacks::HDCapable(), LGPacks::HDOn()));
			if (Kind != static_cast<int32>(LGCore::Preset::EHD::None) && Kind != static_cast<int32>(LGCore::Preset::EHD::Ready)) { Open(ELGMenuPage::HDPrompt); HDKind = Kind; Show(); }
			else Show();
		}
		else Adjust(1);
		break;
	case ELGMenuPage::Settings:
		if (Row.StartsWith(UTF8_TO_TCHAR(LGCore::Account::Label(PLATFORM_IOS != 0)))) { LGAccountRuntime::SignIn(); Show(); }
		else if (LGAccountRuntime::HasOffer() && Row == LGAccountRuntime::OfferRow()) { LGAccountRuntime::PickOffer(this); Show(); }
		else if (LGAccountRuntime::HasOffer() && Row == LGAccountRuntime::KeepRow()) { LGAccountRuntime::KeepLocal(); Show(); }
		else if (Row == TEXT("Graphics")) Open(ELGMenuPage::Graphics);
		else if (Row == TEXT("Controls")) Open(ELGMenuPage::Controls);
		else if (Row == TEXT("Move List")) Open(ELGMenuPage::MoveList);
		else if (Row == TEXT("Key Bindings")) Open(ELGMenuPage::Keys);
		else if (Row == TEXT("Licences")) Open(ELGMenuPage::Licences);
		else if (Row == TEXT("Back")) Back();
		else Adjust(1);
		break;
	case ELGMenuPage::MoveList:
		if (Row.StartsWith(TEXT("Next page"))) { MovePage = (MovePage + 1) % MovePageCount(); Show(); }
		else Back();
		break;
	case ELGMenuPage::Licences:
		if (Row.StartsWith(TEXT("Next page"))) { NoticePage = (NoticePage + 1) % NoticePages().Num(); Show(); }
		else Back();
		break;
	case ELGMenuPage::Keys:
		if (Index < Rebindable().Num()) { bWaitingKey = true; Show(); }
		else if (Index == Rebindable().Num() && S && S->GetSettings())
		{
			S->GetSettings()->Keys.Reset();
			S->SaveSettings();
			if (ALGCharacter* A = Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(this, 0))) A->RebindKeys();
			Show();
		}
		else Back();
		break;
	default:
		Back();
		break;
	}
}

FReply ULGMenuWidget::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey K = Event.GetKey();
	if (bWaitingKey)
	{
		if (K == EKeys::Escape) { bWaitingKey = false; Show(); return FReply::Handled(); }
		if (K.IsGamepadKey() || K.IsMouseButton()) return FReply::Handled();
		ULGSaveSubsystem* S = Saves(this);
		if (S && S->GetSettings() && Rebindable().IsValidIndex(Index))
		{
			S->GetSettings()->Keys.Add(Rebindable()[Index].Key, K);
			S->SaveSettings();
			if (ALGCharacter* A = Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(this, 0))) A->RebindKeys();
		}
		bWaitingKey = false;
		Show();
		return FReply::Handled();
	}
	if (K == EKeys::W || K == EKeys::Up || K == EKeys::Gamepad_DPad_Up) Step(-1);
	else if (K == EKeys::S || K == EKeys::Down || K == EKeys::Gamepad_DPad_Down) Step(1);
	else if (K == EKeys::A || K == EKeys::Left || K == EKeys::Gamepad_DPad_Left) Adjust(-1);
	else if (K == EKeys::D || K == EKeys::Right || K == EKeys::Gamepad_DPad_Right) Adjust(1);
	else if (K == EKeys::Enter || K == EKeys::SpaceBar || K == EKeys::E || K == EKeys::Gamepad_FaceButton_Bottom)
	{
		// a held key (the one that launched the app) or one already down when the menu opened picks nothing
		if (!Event.IsRepeat() && OpenAge >= 0.6f && Calm.Takes()) Pick();
	}
	else if (K == EKeys::Android_Back && Page == ELGMenuPage::Main && Stack.Num() == 0 && !NewGame.bArmed)
	{
		// Android's back on the title leaves the app, as in every other (the game waits behind the home screen)
		if (!Event.IsRepeat()) UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Background, false);
	}
	else if (K == EKeys::Escape || K == EKeys::BackSpace || K == EKeys::Gamepad_FaceButton_Right || K == EKeys::Gamepad_Special_Right || K == EKeys::Android_Back)
	{
		// B still down from a dodge in the fight goes back from nothing
		if (!Calm.bItself || (Calm.Takes() && !Event.IsRepeat())) Back();
	}
	return FReply::Handled();
}

FString ULGMenuWidget::PageText() const
{
	return Title() + TEXT("\n") + FString::Join(Rows(), TEXT("\n")) + TEXT("\n") + Body();
}

// Settings, opened with its Difficulty row marked (from the pause menu's row and the title page's line)
void ULGMenuWidget::OpenDifficultySetting()
{
	Open(ELGMenuPage::Settings);
	if (const int32 Row = FindRow(UTF8_TO_TCHAR(LGCore::Difficulty::RowLabel)); Row >= 0) { Index = Row; Show(); }
}

int32 ULGMenuWidget::FindRow(const FString& StartsWith) const
{
	return Rows().IndexOfByPredicate([&](const FString& R) { return R.StartsWith(StartsWith); });
}

FVector2D ULGMenuWidget::RowTapPoint(int32 Row, float Along) const
{
	if (LGTouch::IsOn())
	{
		const LGCore::MenuLayout::FLayout L = TouchLayout(Rows().Num());
		// (a setting is tapped on its own "<" or ">", as drawn)
		const bool bValue = GRowValue.Num() == Rows().Num() && GRowValue.IsValidIndex(Row) && GRowValue[Row].Y > 0.0;
		const float X = bValue ? static_cast<float>(GRowValue[Row].X + (Along > 0.5f ? 0.42 : -0.42) * GRowValue[Row].Y) : L.RowX(Row) + L.ColW * Along;
		return FVector2D(X, L.RowY(Row) + L.RowH * 0.5f);
	}
	const bool bMany = Rows().Num() > 7;
	const float RowH = bMany ? 30.f : 42.f, H = bMany ? 28.f : 38.f;
	// (the band is 420 units wide, 520 on a long list: 150 is its left half, as before)
	return FVector2D(RowsLeft + (Along > 0.5f ? (bMany ? 520.f : 420.f) * Along : 150.f), RowsTop + Row * RowH - (bMany ? 4.f : 7.f) + H * 0.5f);
}

void ULGMenuWidget::TouchTap(const FVector2D& Offset)
{
	// round 3's rule for keys holds for fingers: nothing picked in the first moments a menu is up
	// (the "YOU FELL" page a little longer: thumbs still hammering ATTACK as he fell must not pick for him; 1.0.50:
	// every page that comes by itself, where a tap beside the rows goes on or leaves too)
	if (!IsOpen() || OpenAge < 0.25f || !Calm.Takes() || !LGCore::PicksAfterHindi(HindiGoneFor)) return;
	const TArray<FString> R = Rows();
	const bool bMany = R.Num() > 7;
	float RowH = bMany ? 30.f : 42.f, H = bMany ? 28.f : 38.f, Width = bMany ? 520.f : 420.f;
	int32 Hit = -1;
	// on a phone the 48 dp rows of LGCore::MenuLayout, either column; a setting's halves turn it down / up
	float HalfX = RowsLeft + Width * 0.5f;
	if (LGTouch::IsOn())
	{
		const LGCore::MenuLayout::FLayout L = TouchLayout(R.Num());
		Hit = L.Hit(static_cast<float>(Offset.X), static_cast<float>(Offset.Y), R.Num(), GRowRight.Num() == R.Num() ? GRowRight.GetData() : nullptr);
		if (Hit >= 0) HalfX = GRowValue.Num() == R.Num() && GRowValue[Hit].Y > 0.0 ? static_cast<float>(GRowValue[Hit].X) : L.RowX(Hit) + L.ColW * 0.5f;
		RowH = 0.f; // (the loop below is the desktop's)
	}
	for (int32 I = 0; I < R.Num() && RowH > 0.f; ++I)
	{
		const float Top = RowsTop + I * RowH - (bMany ? 4.f : 7.f);
		// (a little taller than the drawn band: a thumb is not a cursor)
		if (Offset.X >= RowsLeft - 30.f && Offset.X <= RowsLeft + Width + 40.f && Offset.Y >= Top - (RowH - H) * 0.5f - 2.f && Offset.Y < Top + H + (RowH - H) * 0.5f + 2.f) { Hit = I; break; }
	}
	// the offer at a part's end is left by its own row or the system's Back, not by a tap on Book Two's pictures
	// (on a 4:3 screen the rows reach under those pictures)
	if (IsPartEndOffer())
	{
		const UCanvasPanelSlot* Art = PreviewArt && PreviewArt->GetVisibility() != ESlateVisibility::Collapsed ? Cast<UCanvasPanelSlot>(PreviewArt->Slot) : nullptr;
		if (Hit < 0 || (Art && Offset.X >= Art->GetPosition().X)) return;
	}
	// on the "YOU FELL" page a tap beside the rows means the next try (its first row)
	if (Hit < 0 && Page == ELGMenuPage::Fallen) Hit = FMath::Max(0, R.IndexOfByKey(FString(UTF8_TO_TCHAR(LGCore::Death::RowRetry))));
	// a tap on the Shop's preview is a look at the picture: it is not a tap off the list (the page stays), nor one on the
	// row beside it, whose reach goes a little past its end
	if (LGTouch::IsOn() && !ShopPreviewId().IsEmpty() && ShopStrip(TouchLayout(R.Num())).Has(static_cast<float>(Offset.X), static_cast<float>(Offset.Y))) return;
	if (Hit < 0) { Back(); return; }
	// a preset that needs a faster phone answers with the locked sound, and the marked row stays marked
	if (RowIsHeld(Page, R[Hit])) { LGAudio::Event(this, TEXT("ui.back"), FVector::ZeroVector, 1.f, TEXT("locked")); return; }
	bSetupUnpicked = false;
	// (a tap on another row is not the second pick of New Game)
	if (Hit != Index) NewGame.Disarm();
	// (the Shop's preview): the first tap on a cosmetic for sale marks its row and shows it on Arin; a tap on the
	// row already tapped is the purchase (LGCore::Shop::TapOnlyMarks). Every other row answers at once, as it did
	// (a quick double tap only marks as well: TapAgainSeconds)
	if (Page == ELGMenuPage::Shop && LGShopRuntime::ShowsBefore())
	{
		const std::vector<LGCore::Shop::FRow> SR = LGShopRuntime::ShopRows(ShopTryFor);
		const bool bProduct = Hit < static_cast<int32>(SR.size()) && SR[Hit].Act == LGCore::Shop::ERow::Product;
		const bool bMarks = bProduct && LGCore::Shop::TapOnlyMarks(SR[Hit], TCHAR_TO_UTF8(*ShopTapped), LGShopRuntime::Owned(), ShopTapAge);
		ShopTapAge = 0.0;
		ShopTapped = bProduct ? FString(UTF8_TO_TCHAR(SR[Hit].Id.c_str())) : FString();
		if (bMarks)
		{
			Index = Hit;
			LGAudio::Event(this, TEXT("ui.move"), FVector::ZeroVector, 1.f, TEXT("cursor"));
			Show();
			return;
		}
	}
	Index = Hit;
	if ((Page == ELGMenuPage::Settings || Page == ELGMenuPage::Controls || Page == ELGMenuPage::Graphics) && R[Index].Contains(TEXT("   <")))
	{
		Adjust(Offset.X < HalfX ? -1 : 1);
		return;
	}
	// a phone has no keys to rebind: on that page only Reset and Back answer
	if (Page == ELGMenuPage::Keys && Index < Rebindable().Num()) { Show(); return; }
	Show();
	Pick();
}

FReply ULGMenuWidget::NativeOnTouchStarted(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (!LGTouch::IsOn()) return Super::NativeOnTouchStarted(Geometry, Event);
	if (!LGCore::PicksAfterHindi(HindiGoneFor)) return FReply::Handled(); // (a finger down in those 0.4 s picks nothing, however late it lifts)
	if (Calm.Takes()) TouchesHere.Add(static_cast<int32>(Event.GetPointerIndex()));
	return FReply::Handled();
}

FReply ULGMenuWidget::NativeOnTouchEnded(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (!LGTouch::IsOn()) return Super::NativeOnTouchEnded(Geometry, Event);
	if (TouchesHere.Remove(static_cast<int32>(Event.GetPointerIndex())) > 0)
		TouchTap(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()) - Geometry.GetLocalSize() * 0.5f);
	return FReply::Handled();
}

void ULGMenuWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	OpenAge += FApp::GetDeltaTime();
	// (the time the page was really shown since the last tap on the Shop: the stills load at a blade's first tap, and in a frame that long the second half
	// of a double tap would count as a tap of its own and ask the store)
	ShopTapAge += FMath::Min(FApp::GetDeltaTime(), 0.1);
	HindiGoneFor += FMath::Min(static_cast<float>(FApp::GetDeltaTime()), 0.1f); // (the save's own hitch does not use it up)
	Calm.Step(static_cast<float>(FApp::GetDeltaTime()));
	FadeRows();
	// on a phone the menu is laid out from its painted size; a new size or scale (the first frames, a
	// rotation, a resize) lays it out again
	// , and so do new insets: on a cold start iOS says the island's size after the first page is up
	if (LGTouch::IsOn() && IsOpen())
	{
		const FVector2D Sz = MyGeometry.GetLocalSize();
		const float Sc = MyGeometry.Scale;
#if !UE_BUILD_SHIPPING
		QaMenuAge = OpenAge;
#endif
		const LGCore::MenuLayout::FInsets Sf = SafeInsets(this, Sc);
		const bool bSafe = FMath::IsNearlyEqual(Sf.L, LayoutSafe.L, 1.f) && FMath::IsNearlyEqual(Sf.T, LayoutSafe.T, 1.f) && FMath::IsNearlyEqual(Sf.R, LayoutSafe.R, 1.f) && FMath::IsNearlyEqual(Sf.B, LayoutSafe.B, 1.f);
		if (Sz.X > 100.f && (!bSafe || !Sz.Equals(LayoutSize, 1.f) || !FMath::IsNearlyEqual(Sc, LayoutScale, 0.01f))) { LayoutSize = Sz; LayoutScale = Sc; LayoutSafe = Sf; const int32 Keep = Index; Show(); Index = Keep; }
	}
	// the computer's window made larger or smaller with the notices open
	if (!LGTouch::IsOn() && IsOpen() && Page == ELGMenuPage::Licences)
	{
		const FNoticesPlace Was = GNotices;
		NoticePages();
		if (!Was.Is(GNotices)) Show();
	}
#if !UE_BUILD_SHIPPING
	// (QA: -devMenuShotPage=Settings opens that page from the title menu 3 s in, for -devMenuShot's photograph)
	{
		static FString ShotPage;
		static bool bShotPageRead = false, bShotPageDone = false;
		if (!bShotPageRead) { bShotPageRead = true; FParse::Value(LGLaunch::Line(), TEXT("devMenuShotPage="), ShotPage); }
		if (!bShotPageDone && !ShotPage.IsEmpty() && Page == ELGMenuPage::Main && OpenAge > 3.f)
		{
			bShotPageDone = true;
			// (-devMenuShotPick=HD: as a player who picked that preset, with -dpcvars=lg.QualityCap=1 on a phone that holds it)
			FString ShotPick;
			if (FParse::Value(LGLaunch::Line(), TEXT("devMenuShotPick="), ShotPick))
				if (ULGSaveSubsystem* Sv = Saves(this)) Sv->ApplyPreset(LGCore::Preset::FromRow(TCHAR_TO_UTF8(*ShotPick)), GetWorld());
			if (ShotPage == TEXT("Settings")) Open(ELGMenuPage::Settings);
			else if (ShotPage == TEXT("Graphics")) Open(ELGMenuPage::Graphics);
			else if (ShotPage == TEXT("Licences"))
			{
				// (-devMenuShotNotice=3: its third page)
				int32 Nth = 1;
				FParse::Value(LGLaunch::Line(), TEXT("devMenuShotNotice="), Nth);
				Open(ELGMenuPage::Licences);
				NoticePage = Nth - 1;
				Show();
			}
			else if (const int32 Hindi = Rows().IndexOfByKey(FString(UTF8_TO_TCHAR(LGCore::HindiOfferRow))); ShotPage == TEXT("Hindi") && Hindi >= 0) TouchTap(RowTapPoint(Hindi)); // (the page after his tap on that row)
			else if (ShotPage == TEXT("GraphicsSetup")) Open(ELGMenuPage::GraphicsSetup);
			else if (ShotPage == TEXT("Shop")) Open(ELGMenuPage::Shop);
			else if (ShotPage == TEXT("BookTwo")) Open(ELGMenuPage::BookTwo);
			else if (ShotPage == TEXT("Controls")) Open(ELGMenuPage::Controls);
			else if (ShotPage == TEXT("Chapters")) Open(ELGMenuPage::Chapters);
			else if (ShotPage == TEXT("MoveList"))
			{
				// (-devMenuShotMoves=5: its fifth page; the last one with every power woken)
				int32 Nth = 1;
				FParse::Value(LGLaunch::Line(), TEXT("devMenuShotMoves="), Nth);
				if (ULGSaveSubsystem* Sv = Saves(this)) Sv->bUndertow = Sv->bHearthbrand = Sv->bGalehook = true;
				Open(ELGMenuPage::MoveList);
				MovePage = FMath::Clamp(Nth - 1, 0, MovePageCount() - 1);
				Show();
			}
			// (-devMenuShotRow=2: the band on that row of the page, for a row that a tap would open or refuse)
			int32 ShotRow = -1;
			if (FParse::Value(LGLaunch::Line(), TEXT("devMenuShotRow="), ShotRow) && ShotRow >= 0) { Index = ShotRow; Show(); }
		}
	}
#endif
	LGShopRuntime::Tick(this);
	// Book Two bought: the warp rushes over the screen as the store says yes (once per purchase)
	{
		const LGCore::Shop::EFlow FlowNow = LGShopRuntime::Flow();
		if (FlowNow == LGCore::Shop::EFlow::Done && LastFlow != LGCore::Shop::EFlow::Done && LGShopRuntime::FlowProduct() == UTF8_TO_TCHAR(LGCore::Shop::FullGameId))
			LGWarp::Play(LGCore::Warp::PurchaseSeconds, LGCore::Warp::PurchaseBackdrop);
		LastFlow = FlowNow;
	}
	// and Settings follows the account: a player back from Google's window still read "Signing in..." in the row he had
	// tapped, and never saw "Use cloud save"
	if (IsOpen() && AccountShown >= 0 && Page == ELGMenuPage::Settings && AccountShown != LGCore::Account::PageKey(LGAccountRuntime::State(), LGAccountRuntime::HasOffer()))
	{
		std::vector<std::string> Now;
		for (const FString& Row : Rows()) Now.push_back(TCHAR_TO_UTF8(*Row));
		Index = LGCore::Account::MarkedRow(Now, GRowWords.IsValidIndex(Index) ? std::string(TCHAR_TO_UTF8(*GRowWords[Index])) : std::string(), Index);
		Show();
	}
	// the try-on's "Keep <name>?" card. The fight was left for the title screen: the card opens over the title page (in
	// play LGShopRuntime opens it at a calm moment). Bought from the card, the blade goes on at once: it was kept
	if (IsOpen() && Page == ELGMenuPage::Main && Stack.Num() == 0 && OpenAge > 0.6f && !LGReview::IsPending() && LGCore::ReviewRule::CardClearOfAsk(LGReview::SecondsSinceAsk()))
		if (FString Offer; LGShopRuntime::TakeTryOffer(Offer)) { TryOfferId = Offer; bTryKept = false; Open(ELGMenuPage::TryOffer); }
	if (IsOpen() && Page == ELGMenuPage::TryOffer && !LGShopRuntime::Owns(TryOfferId) && !LGShopRuntime::ShowsBefore() && !LGIntegrityRuntime::Blocked()) Back(); // (nothing to offer any more)
	if (IsOpen() && Page == ELGMenuPage::TryOffer && !bTryKept && LGShopRuntime::Owns(TryOfferId)) { bTryKept = true; LGShopRuntime::Equip(this, TryOfferId); Show(); }
	if (IsOpen() && (Page == ELGMenuPage::Paywall || Page == ELGMenuPage::Shop || Page == ELGMenuPage::BookTwo || Page == ELGMenuPage::HDPrompt || Page == ELGMenuPage::TryOffer)) // (the HD prompt shows the size once Play says it)
		if ((ShopRefresh += FApp::GetDeltaTime()) > 0.5f) { ShopRefresh = 0.f; const int32 Keep = Index; Show(); Index = Keep; }
	// a menu keeps the focus (a click elsewhere would hand it to the viewport)
	if (IsOpen() && !HasKeyboardFocus()) SetKeyboardFocus();
}
