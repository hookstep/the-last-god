// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGDarshanRuntime.h"
#include "LGDarshanTestLoop.h"
#include "LastGod.h"
#include "LGAnim.h"
#include "LGAudio.h"
#include "LGCameraRig.h"
#include "LGCore/LGBareFeet.h"
#include "LGCharacter.h"
#include "LGEnemy.h"
#include "LGEventsRuntime.h"
#include "LGGameMode.h"
#include "LGHUD.h"
#include "LGMenu.h"
#include "LGMusic.h"
#include "LGSave.h"
#include "LGTouch.h"
#include "LGTypes.h"
#include "Blueprint/WidgetTree.h"
#include "Components/AudioComponent.h"
#include "DeviceProfiles/DeviceProfileManager.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "FileMediaSource.h"
#include "Fonts/CompositeFont.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "MediaDelegates.h"
#include "MediaPlayer.h"
#include "MediaSoundComponent.h"
#include "MediaTexture.h"
#include "Misc/App.h"
#include "Misc/CoreDelegates.h"
#include "Misc/Paths.h"
#include "Sound/SoundBase.h"
#include "Tickable.h"
#include "DynamicRHI.h"
#include "Kismet/GameplayStatics.h"
#include "CoreGlobals.h"
#include "LGCore/LGRules.h"
#if PLATFORM_ANDROID
#include "Android/AndroidApplication.h"
#include "Android/AndroidJNI.h"
#include "Android/AndroidPlatformMisc.h"
#include <android/log.h>
#define LG_LOOP_LOG(Fmt, ...) __android_log_print(ANDROID_LOG_INFO, "LastGod", "%s", TCHAR_TO_UTF8(*FString::Printf(Fmt, ##__VA_ARGS__)))
#else
#define LG_LOOP_LOG(Fmt, ...) UE_LOG(LogLastGod, Log, Fmt, ##__VA_ARGS__)
#endif

namespace LGDS = LGCore::Darshan;

static TAutoConsoleVariable<int32> CVarDarshan(TEXT("lg.Darshan"), 1, TEXT("1.0.45: the darshan at Chapter One's old shrine once Veyr is down: the blades laid down, the film (Content/Movies/Darshan.mp4) full screen, once per save (0: off, the shrine as 1.0.44)"));

bool ULGDarshan::SwitchOn() { return CVarDarshan.GetValueOnGameThread() != 0; }

FLGDarshanTicker::FLGDarshanTicker(ULGDarshan* In) : FTickableGameObject(ETickableTickType::Always), Owner(In) {}

void FLGDarshanTicker::Tick(float DeltaTime)
{
	(void)DeltaTime;
	// (real seconds: the world's clock stops in a pause; held time is not counted by the beat anyway)
	if (ULGDarshan* Dar = Owner.Get()) Dar->TickBeat(FMath::Min(static_cast<float>(FApp::GetDeltaTime()), 0.1f));
}

UWorld* FLGDarshanTicker::GetTickableGameObjectWorld() const
{
	const ULGDarshan* Dar = Owner.Get();
	return Dar ? Dar->GetWorld() : nullptr;
}

// the Devanagari face for the Hindi words of Arin's line (LGCore::Darshan::Line::HindiFont: a loose file in the
// staged Data folder, read by Slate as it reads the engine's own Roboto files). Looked for once and kept for the app's
// life (never deleted: Slate's font cache knows a face by its address); null when the build does not carry it
static TSharedPtr<const FCompositeFont> HindiFont()
{
	static TSharedPtr<const FCompositeFont>* Font = nullptr;
	if (!Font)
	{
		Font = new TSharedPtr<const FCompositeFont>();
		const FString Path = FPaths::ProjectContentDir() / UTF8_TO_TCHAR(LGDS::Line::HindiFont);
		if (FPaths::FileExists(Path)) *Font = MakeShared<FStandaloneCompositeFont>(FName(TEXT("Regular")), Path, EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
		UE_LOG(LogLastGod, Log, TEXT("Darshan: the Hindi face %s"), Font->IsValid() ? *Path : TEXT("is not in this build (the line's words in Latin letters)"));
	}
	return *Font;
}

// ---------------- the widget ----------------
TSharedRef<SWidget> ULGDarshanWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("DarshanRoot"));
		WidgetTree->RootWidget = Root;
		// black over everything (a plain image tinted black: never a white quad)
		Back = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("DarshanBlack"));
		Back->SetColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.f));
		if (UCanvasPanelSlot* S = Root->AddChildToCanvas(Back)) { S->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f)); S->SetOffsets(FMargin(-4.f)); }
		// the film, placed by LGCore::Darshan::Fit each frame the screen's size changes
		Film = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("DarshanFilm"));
		Film->SetVisibility(ESlateVisibility::Collapsed);
		if (UCanvasPanelSlot* S = Root->AddChildToCanvas(Film)) { S->SetAnchors(FAnchors(0.f, 0.f)); S->SetAlignment(FVector2D(0.f, 0.f)); S->SetAutoSize(false); }
		// the skip hint in the bottom-right corner, over the phone's skip corner (ULGTouchWidget::InSkipCorner), and the hold's bar
		const bool bTouch = LGTouch::IsOn();
		Hint = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("DarshanHint"));
		FSlateFontInfo Font = Hint->GetFont();
		Font.Size = bTouch ? 20 : 14;
		Font.OutlineSettings.OutlineSize = bTouch ? 2 : 1;
		Font.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.9f);
		Hint->SetFont(Font);
		Hint->SetColorAndOpacity(FSlateColor(FLinearColor(0.78f, 0.75f, 0.68f, 0.75f)));
		Hint->SetVisibility(ESlateVisibility::Collapsed);
		if (UCanvasPanelSlot* S = Root->AddChildToCanvas(Hint)) { S->SetAnchors(FAnchors(1.f, 1.f)); S->SetAlignment(FVector2D(1.f, 1.f)); S->SetPosition(FVector2D(-48.f, bTouch ? -64.f : -48.f)); S->SetAutoSize(true); }
		HintTrack = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("DarshanHintTrack"));
		HintTrack->SetColorAndOpacity(FLinearColor(0.78f, 0.75f, 0.68f, 0.18f));
		HintTrack->SetVisibility(ESlateVisibility::Collapsed);
		if (UCanvasPanelSlot* S = Root->AddChildToCanvas(HintTrack)) { S->SetAnchors(FAnchors(1.f, 1.f)); S->SetAlignment(FVector2D(1.f, 0.5f)); S->SetPosition(FVector2D(-48.f, bTouch ? -54.f : -40.f)); S->SetSize(FVector2D(180.f, 3.f)); }
		HintBar = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("DarshanHintBar"));
		HintBar->SetColorAndOpacity(FLinearColor(1.f, 0.62f, 0.25f, 0.9f));
		HintBar->SetVisibility(ESlateVisibility::Collapsed);
		if (UCanvasPanelSlot* S = Root->AddChildToCanvas(HintBar)) { S->SetAnchors(FAnchors(1.f, 1.f)); S->SetAlignment(FVector2D(0.f, 0.5f)); S->SetPosition(FVector2D(-228.f, bTouch ? -54.f : -40.f)); S->SetSize(FVector2D(0.f, 3.f)); }
		// Arin's line at the kneel (LGCore::Darshan::Line), centred in the lower third, over the black; the size of
		// the HUD's own subtitles
		Words = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("DarshanLine"));
		WordsFont = Words->GetFont();
		WordsFont.Size = bTouch ? 24 : 19;
		WordsFont.OutlineSettings.OutlineSize = bTouch ? 2 : 1;
		WordsFont.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.9f);
		Words->SetFont(WordsFont);
		Words->SetJustification(ETextJustify::Center);
		Words->SetColorAndOpacity(FSlateColor(FLinearColor(0.93f, 0.9f, 0.84f, 0.95f)));
		Words->SetShadowOffset(FVector2D(1.5f, 1.5f));
		Words->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.85f));
		Words->SetVisibility(ESlateVisibility::Collapsed);
		if (UCanvasPanelSlot* S = Root->AddChildToCanvas(Words)) { S->SetAnchors(FAnchors(0.5f, LGDS::Line::SubtitleY)); S->SetAlignment(FVector2D(0.5f, 0.5f)); S->SetPosition(FVector2D::ZeroVector); S->SetAutoSize(true); }
		// (touches pass through to the phone layer under it, whose skip corner sends the skip button)
		SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	return Super::RebuildWidget();
}

void ULGDarshanWidget::SetFilm(UMediaTexture* Texture)
{
	FilmTexture = Texture;
	if (!Film) return;
	FSlateBrush Brush;
	Brush.SetResourceObject(Texture);
	Brush.ImageSize = FVector2D(1920.f, 1080.f);
	Brush.DrawAs = ESlateBrushDrawType::Image;
	Film->SetBrush(Brush);
}

void ULGDarshanWidget::Apply(float Black, bool bFilm, const FText& HintText, float SkipFill)
{
	if (!Back || !Film) return;
	Back->SetColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, FMath::Clamp(Black, 0.f, 1.f)));
	const FVector2D View = GetCachedGeometry().GetLocalSize();
	if (View.X > 1.f && View.Y > 1.f && !View.Equals(LastView, 0.5f))
	{
		LastView = View;
		const LGDS::FRect R = LGDS::Fit(static_cast<float>(View.X), static_cast<float>(View.Y), 16.f / 9.f);
		if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(Film->Slot)) { S->SetPosition(FVector2D(R.X, R.Y)); S->SetSize(FVector2D(R.W, R.H)); }
	}
	const ESlateVisibility FilmVis = bFilm && LastView.X > 1.f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
	if (Film->GetVisibility() != FilmVis) Film->SetVisibility(FilmVis);
	const bool bHint = bFilm && !HintText.IsEmpty();
	const ESlateVisibility HintVis = bHint ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
	if (Hint->GetVisibility() != HintVis) { Hint->SetVisibility(HintVis); HintTrack->SetVisibility(HintVis); HintBar->SetVisibility(HintVis); }
	if (!bHint) return;
	Hint->SetText(HintText);
	if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(HintBar->Slot)) S->SetSize(FVector2D(180.f * FMath::Clamp(SkipFill, 0.f, 1.f), 3.f));
}

void ULGDarshanWidget::SetLine(const FText& Text, const TSharedPtr<const FCompositeFont>& Font)
{
	if (!Words) return;
	const ESlateVisibility Vis = Text.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible;
	if (Words->GetVisibility() != Vis) Words->SetVisibility(Vis);
	// (the text and its face are set once, not every frame)
	if (Text.IsEmpty() || Text.ToString() == WordsShown) return;
	WordsShown = Text.ToString();
	Words->SetFont(Font.IsValid() ? FSlateFontInfo(Font, WordsFont.Size, NAME_None, WordsFont.OutlineSettings) : WordsFont);
	Words->SetText(Text);
}

// ---------------- the beat ----------------
UWorld* ULGDarshan::GetWorld() const
{
	return Mode.IsValid() ? Mode->GetWorld() : nullptr;
}

FString ULGDarshan::FilmPath() const
{
	return Source ? Source->GetFullPath() : FString();
}

void ULGDarshan::Init(ALGGameMode* InMode)
{
	Mode = InMode;
	if (Player || !InMode) return;
	Player = NewObject<UMediaPlayer>(this, TEXT("DarshanPlayer"));
	Player->PlayOnOpen = false;
	Player->SetLooping(false);
	Player->OnMediaOpened.AddDynamic(this, &ULGDarshan::OnOpened);
	Player->OnMediaOpenFailed.AddDynamic(this, &ULGDarshan::OnOpenFailed);
	Player->OnEndReached.AddDynamic(this, &ULGDarshan::OnEnded);
	Texture = NewObject<UMediaTexture>(this, TEXT("DarshanTexture"));
	Texture->AutoClear = true;
	Texture->ClearColor = FLinearColor::Black;
	// a media texture made at run time keeps
	// the engine's old output (NewStyleOutput false; only the editor turns it on for new assets). On OpenGL ES with
	// GL_OES_EGL_image_external that old output never writes the texture: the frames stay in the player's external (OES)
	// texture, which only a material's External sampler reads, so a widget's brush draws a black texture. New style
	// output copies each frame into this texture as a plain 2D
	// texture (as Vulkan, Metal and D3D already did, unchanged): set before the resource is made
	Texture->NewStyleOutput = true;
	Texture->SetMediaPlayer(Player);
	Texture->UpdateResource();
	// the frames that reach this texture (render thread; the counter outlives this object if a report is still in flight)
	Frames = MakeShared<FLGDarshanFrames, ESPMode::ThreadSafe>();
	FrameHandle = FMediaDelegates::OnSampleRendered_RenderThread.AddLambda([Watch = Frames](const FTextureResource* Res, FMediaDelegates::TSharedMediaTextureSample)
	{
		if (Res && static_cast<const void*>(Res) == Watch->Resource.load(std::memory_order_relaxed)) Watch->Count.fetch_add(1, std::memory_order_relaxed);
	});
	Source = NewObject<UFileMediaSource>(this, TEXT("DarshanSource"));
	// (relative to the project's Content folder; staged as a loose file: DefaultGame.ini DirectoriesToAlwaysStageAsNonUFS)
	Source->SetFilePath(FString(TEXT("./")) + UTF8_TO_TCHAR(LGDS::MoviePath));
	// the film's sound where the player hands it to the engine (Mac, iOS); Android's player plays it itself
	Sound = NewObject<UMediaSoundComponent>(InMode, TEXT("DarshanSound"));
	Sound->bIsUISound = true;
	Sound->SetMediaPlayer(Player);
	Sound->RegisterComponent();
	Ticker = MakeUnique<FLGDarshanTicker>(this);
	TWeakObjectPtr<ULGDarshan> Self(this);
	BackgroundHandle = FCoreDelegates::ApplicationWillEnterBackgroundDelegate.AddLambda([Self]()
	{
		ULGDarshan* Dar = Self.Get();
		if (!Dar) return;
		Dar->bBackground = true;
		if (Dar->Player && Dar->bPlaying) { Dar->Player->Pause(); Dar->bPlaying = false; }
	});
	ForegroundHandle = FCoreDelegates::ApplicationHasEnteredForegroundDelegate.AddLambda([Self]()
	{
		// (the frame after: the beat's tick plays it again unless a menu is up)
		if (ULGDarshan* Dar = Self.Get()) Dar->bBackground = false;
	});
}

ALGCharacter* ULGDarshan::Arin() const
{
	return Mode.IsValid() ? Mode->GetArin() : nullptr;
}

bool ULGDarshan::MenuOpen() const
{
	const UWorld* W = GetWorld();
	const APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
	const ULGMenuWidget* M = Hud ? Hud->GetMenus() : nullptr;
	return M && M->IsOpen();
}

bool ULGDarshan::TryStart(const LGDS::FWorld& W)
{
	if (!LGDS::Due(W)) return false;
	bTried = true;
	ALGCharacter* A = Arin();
	if (!A || !Player) return false;
	bOpened = bFailed = bEnded = bPlaying = bKneeling = false;
	bLineHere = bLineVoiced = bLinePaused = false;
	LineVoice.Reset();
	LastTime = FTimespan::Zero();
	if (Frames) LastFrames = Frames->Count.load();
	// (Validate: the engine's own lookup of the file, the same one the player opens: a phone's packed data included)
	const bool bThere = Source->Validate();
	Beat.Start(bThere);
	if (!bThere)
	{
		UE_LOG(LogLastGod, Log, TEXT("Darshan: no film at %s, the shrine goes on without it"), *Source->GetFullPath());
		Shown = Beat.Phase;
		LGDarshanTestLoop::NoteBegin();
		LGDarshanTestLoop::NoteEnd(LGDS::OutcomeName(Beat.Outcome));
		return false;
	}
	// his line at the kneel, loaded before the film opens (a build without the take: the beat goes on without it);
	// its words in Devanagari when the subtitles are in Hindi (the player's choice, else the phone's language) and the build carries the face, else in Latin letters
	if (!LineSound) LineSound = LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/Audio/Voice/%s.%s"), UTF8_TO_TCHAR(LGDS::Line::Voice), UTF8_TO_TCHAR(LGDS::Line::Voice)), nullptr, LOAD_NoWarn | LOAD_Quiet);
	LineFont.Reset();
	if (ULGHudWidget::SubtitlesInHindi(this)) LineFont = HindiFont();
	LineWords = FText::FromString(UTF8_TO_TCHAR(LGDS::Line::Text(LineFont.IsValid())));
	// crash guard (LGCore::Darshan::HeldAfterCrash): marked in the save before the media player opens the film, so a
	// native crash or freeze in it is not played again at every later launch
	if (Mode.IsValid()) Mode->MarkDarshanAttempted();
	if (!Player->OpenSource(Source)) bFailed = true;
	StartedAt = FPlatformTime::Seconds();
	Shown = LGDS::EPhase::Opening;
	// he stops at the threshold while the film opens (a fraction of a second)
	A->SetCinematic(true);
	// and the view is the beat's from here to its end (End): a stick or a mouse swung the lens through the kneel
	A->SetLookHeld(true);
	if (APlayerController* PC = Cast<APlayerController>(A->GetController()))
	{
		Widget = CreateWidget<ULGDarshanWidget>(PC, ULGDarshanWidget::StaticClass(), TEXT("LGDarshan"));
		// (over the HUD and the phone layer at 5, under the menus at 10: a pause over the film shows the menu)
		if (Widget) { Widget->AddToViewport(8); Widget->SetFilm(Texture); Widget->Apply(0.f, false, FText::GetEmpty(), 0.f); }
	}
	LGEventsRuntime::StageReached(1, TEXT("darshan"));
	LGDarshanTestLoop::NoteBegin();
	UE_LOG(LogLastGod, Log, TEXT("Darshan: begins (%.1f m from the ember, nearest foe %.0f m), film %s"), W.EmberM, W.NearestFoeM, *Source->GetFullPath());
	return true;
}

void ULGDarshan::OnOpened(FString Url)
{
	bOpened = true;
	UE_LOG(LogLastGod, Log, TEXT("Darshan: film open (%.1f s long)"), Player ? Player->GetDuration().GetTotalSeconds() : 0.0);
}

void ULGDarshan::OnOpenFailed(FString Url)
{
	bFailed = true;
	UE_LOG(LogLastGod, Log, TEXT("Darshan: the film did not open (%s)"), *Url);
}

void ULGDarshan::OnEnded()
{
	bEnded = true;
}

void ULGDarshan::ApplyVolume()
{
	float V = 1.f;
	if (const UWorld* W = GetWorld())
		if (const ULGSaveSubsystem* Saves = W->GetGameInstance() ? W->GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr)
			if (const ULGSettingsSave* S = Saves->GetSettings()) V = FMath::Clamp(S->Volume, 0.f, 1.f);
	if (Player) Player->SetNativeVolume(V);
	if (Sound) Sound->SetVolumeMultiplier(FMath::Max(V, 0.001f));
}

bool ULGDarshan::SubtitlesOn() const
{
	// (as the HUD's own subtitles: on unless Settings turned them off)
	if (const UWorld* W = GetWorld())
		if (const ULGSaveSubsystem* Saves = W->GetGameInstance() ? W->GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr)
			if (const ULGSettingsSave* S = Saves->GetSettings()) return S->bSubtitles;
	return true;
}

void ULGDarshan::SayLine()
{
	bLineHere = LineSound != nullptr;
	if (!LineSound)
	{
		UE_LOG(LogLastGod, Log, TEXT("Darshan: no line (/Game/Audio/Voice/%s is not in this build)"), UTF8_TO_TCHAR(LGDS::Line::Voice));
		LGDarshanTestLoop::NoteLine("missing");
		return;
	}
	// the voice at Settings > Voice, as the chapters' lines play (none at 0); the score ducks under it as under theirs
	const float Volume = LGAudio::VoiceVolume();
	if (LGDS::Line::Voiced(Volume))
		if (UAudioComponent* V = UGameplayStatics::SpawnSound2D(Mode.Get(), LineSound, Volume))
		{
			LineVoice = V;
			bLineVoiced = true;
			bLinePaused = false;
			ULGMusicSubsystem::Voice(Mode.Get(), LineSound);
		}
	LGDarshanTestLoop::NoteLine(bLineVoiced ? "voiced" : "words_only");
	UE_LOG(LogLastGod, Log, TEXT("Darshan: Pranam, Prabhu at %.2f s (voice %s at %.2f, words %s, %s)"), FPlatformTime::Seconds() - StartedAt, bLineVoiced ? TEXT("on") : TEXT("off"), Volume,
		SubtitlesOn() ? TEXT("on") : TEXT("off"), LineFont.IsValid() ? TEXT("Devanagari") : TEXT("Latin"));
}

void ULGDarshan::StopLine(float FadeSeconds)
{
	UAudioComponent* V = LineVoice.Get();
	const bool bWasHeld = bLinePaused;
	LineVoice.Reset();
	bLinePaused = false;
	if (!V || !V->IsPlaying()) return;
	// (a held voice stops at once: a fade would wait under the pause)
	if (FadeSeconds > 0.f && !bWasHeld) V->FadeOut(FadeSeconds, 0.f);
	else V->Stop();
	ULGMusicSubsystem::VoiceCut(Mode.Get(), FadeSeconds);
}

void ULGDarshan::HideWorld(bool bHide)
{
	// (the film covers the screen: the scene is not drawn under it. The viewport outlives the map, so it is always put back)
	if (bHide == bWorldHidden) return;
	bWorldHidden = bHide;
	if (GEngine && GEngine->GameViewport) GEngine->GameViewport->bDisableWorldRendering = bHide;
}

void ULGDarshan::HideHud(bool bHide)
{
	if (bHide == bHudHidden) return;
	const UWorld* W = GetWorld();
	const APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
	UUserWidget* HudWidget = Hud ? Hud->GetWidget() : nullptr;
	bHudHidden = bHide;
	if (!HudWidget) return;
	if (bHide) { HudOpacity = HudWidget->GetRenderOpacity(); HudWidget->SetRenderOpacity(0.f); }
	else HudWidget->SetRenderOpacity(HudOpacity);
}

void ULGDarshan::Enter(LGDS::EPhase From, LGDS::EPhase To)
{
	ALGCharacter* A = Arin();
	UE_LOG(LogLastGod, Log, TEXT("Darshan: %s -> %s at %.2f s"), UTF8_TO_TCHAR(LGDS::PhaseName(From)), UTF8_TO_TCHAR(LGDS::PhaseName(To)), FPlatformTime::Seconds() - StartedAt);
	switch (To)
	{
	case LGDS::EPhase::Laying:
		HideHud(true);
		if (A)
		{
			// facing the shrine's ember, the hammer's lesson ends (as the chapter's closing scene ends it); he lays his blades
			// down first and kneels after them (TickBeat: the kneel begins at KneelAt, once WeaponsLaid)
			const FVector Ember = LG::FromJs(0.0, 0.0, -33.0);
			const FVector To2 = (Ember - A->GetActorLocation()) * FVector(1, 1, 0);
			if (To2.SizeSquared() > 100.f) A->SetActorRotation(FRotator(0.f, To2.Rotation().Yaw, 0.f));
			A->HammerLessonLeft = 0.f;
			// the lens comes round to his side for the laying and the kneel (ULGCameraRig::SetPranamShot). The far
			// point it should see past him is the shrine, taken at his own height: FromJs puts the ember on the map's flat
			// plane, and the path here lies some 2.4 m over that, so a line to it ran into the ground 4 m short
			if (ULGCameraRig* Rig = A->GetCameraRig()) Rig->SetPranamShot(true, A->GetActorRotation().Yaw, false, FVector(Ember.X, Ember.Y, A->GetActorLocation().Z + 60.f));
		}
		if (ULGMusicSubsystem* M = ULGMusicSubsystem::Get(Mode.Get())) M->Silence(1.5f, TEXT("the darshan"));
		break;
	case LGDS::EPhase::Film:
		HideWorld(true);
		ApplyVolume();
		break;
	case LGDS::EPhase::FadeIn:
		if (Player) Player->Pause();
		bPlaying = false;
		if (Sound) Sound->Stop();
		// (a skip in the middle of his line cuts it short; it is over long before the film's end)
		StopLine(0.15f);
		HideWorld(false);
		if (A)
		{
			// play goes on at the ember, facing it, the blades in his hands (a beat stopped before the blades were down never
			// fades back: LGCore::Darshan::FBeat::Finish ends it where he stands)
			if (bKneeling) LGAnim::Stop(A, ALGGameMode::AwakeningKneel(), 0.2f);
			bKneeling = false;
			A->SetWeaponsLaid(false);
			// (the pranam shot ends under the black, before PlaceArin sets the view behind him again)
			if (ULGCameraRig* Rig = A->GetCameraRig()) Rig->SetPranamShot(false, 0.f, true);
			if (Mode.IsValid()) Mode->PlaceArin(LGDS::EmberSpotX, LGDS::EmberSpotZ, PI);
		}
		if (ULGMusicSubsystem* M = ULGMusicSubsystem::Get(Mode.Get())) M->Explore(TEXT("mountain"), TEXT("the darshan ends"));
		break;
	case LGDS::EPhase::Done:
		End();
		break;
	default:
		break;
	}
}

void ULGDarshan::TickBeat(float RealDt)
{
	if (!Beat.Active() || !Player) return;
	ALGCharacter* A = Arin();
	if (!A) { End(); return; }
	const UWorld* W = GetWorld();
	LGDS::FFilm F;
	F.bOpened = bOpened || Player->IsReady();
	F.bFailed = bFailed || Player->HasError();
	F.bEnded = bEnded;
	F.bHeld = bBackground || MenuOpen() || (W && W->IsPaused());
	// a foe this near stands the beat down before the film (none should be at the shrine after Veyr)
	if (Beat.Phase != LGDS::EPhase::Film && Mode.IsValid()) F.bFoeNear = Mode->AnyFoeAlive(LGDS::NoFoeWithinM * 100.f);
	// play or hold the film as the beat asks
	if (Beat.WantsPlay(F) && !bPlaying) { bPlaying = Player->Play(); if (Sound && !Sound->IsPlaying()) Sound->Start(); }
	else if (!Beat.WantsPlay(F) && bPlaying) { Player->Pause(); bPlaying = false; }
	const FTimespan Now = Player->GetTime();
	F.bAdvancing = bPlaying && Now > LastTime;
	LastTime = Now;
	// a picture: a new frame reached the texture the widget draws since the last tick (a clock that runs over no frame,
	// sound over black, is no picture: the beat's first-frame watchdog then ends it as failed)
	if (Frames)
	{
		Frames->Resource.store(Texture ? static_cast<const void*>(Texture->GetResource()) : nullptr, std::memory_order_relaxed);
		const uint32 Count = Frames->Count.load(std::memory_order_relaxed);
		F.bFrame = Count != LastFrames;
		LastFrames = Count;
	}
	const LGDS::EPhase Was = Beat.Phase;
	Beat.Step(RealDt, F);
	if (Beat.Phase != Was) Enter(Was, Beat.Phase);
	if (!Beat.Active()) return;
	LGDarshanTestLoop::NoteFrame(Beat.ShowsFilm(), F.bFrame);
	// his blades on the floor from the moment he lays them down to the fade back; he stays in the scene throughout
	A->SetWeaponsLaid(Beat.WeaponsLaid());
	// then he kneels (the same frame at the earliest: never with the blades still in his hands)
	if (Beat.Kneels() && A->AreWeaponsLaid() && !bKneeling)
	{
		bKneeling = true;
		LGAnim::Play(A, ALGGameMode::AwakeningKneel(), LGDS::LaySeconds - LGDS::KneelAt + LGDS::FadeOutSeconds + 2.f);
	}
	// then his line, "Pranam, Prabhu" (LGCore::Darshan::Line): on the kneel's frame, after it, once in the beat
	if (Beat.LineBegan() && bKneeling) SayLine();
	// a menu, the world paused or the background holds his voice with the film
	if (UAudioComponent* V = LineVoice.Get(); V && F.bHeld != bLinePaused) { bLinePaused = F.bHeld; V->SetPaused(bLinePaused); }
	if (!A->IsCinematic()) A->SetCinematic(true);
	if (Widget)
	{
		const FText HintText = FText::FromString(UTF8_TO_TCHAR(LGDS::SkipHint(LGTouch::IsOn())));
		Widget->Apply(Beat.Black(), Beat.ShowsFilm(), HintText, Beat.SkipFill());
		// its words in the lower third with Settings > Subtitles on, gone before the film shows a picture
		Widget->SetLine(bLineHere && Beat.ShowsLine() && SubtitlesOn() ? LineWords : FText::GetEmpty(), LineFont);
	}
}

void ULGDarshan::End()
{
	ALGCharacter* A = Arin();
	if (Beat.Phase != LGDS::EPhase::Done && Beat.Phase != LGDS::EPhase::Idle) { if (Beat.Outcome == LGDS::EOutcome::None) Beat.Outcome = LGDS::EOutcome::Interrupted; Beat.Phase = LGDS::EPhase::Done; }
	if (Player) { Player->Close(); }
	bPlaying = false;
	if (Sound) Sound->Stop();
	// (a beat cut short mid-line, a new stage say: his voice stops with it)
	StopLine(0.f);
	bLineHere = bLineVoiced = false;
	HideWorld(false);
	HideHud(false);
	if (Widget) { Widget->RemoveFromParent(); Widget = nullptr; }
	if (A)
	{
		// (a beat stopped mid-kneel, a new stage say: he stands again with his blades)
		if (bKneeling) LGAnim::Stop(A, ALGGameMode::AwakeningKneel(), 0.2f);
		A->SetWeaponsLaid(false);
		A->SetCinematic(false);
		// (a beat that ends where he stands, skipped before the blades were down: the lens eases back, the view is his again)
		if (ULGCameraRig* Rig = A->GetCameraRig()) Rig->SetPranamShot(false);
		A->SetLookHeld(false);
	}
	bKneeling = false;
	if (LGDS::MarksSeen(Beat.Outcome) && Mode.IsValid()) Mode->MarkDarshanSeen();
	if (Shown != LGDS::EPhase::Idle) LGEventsRuntime::StageReached(1, FString(TEXT("darshan_")) + UTF8_TO_TCHAR(LGDS::OutcomeName(Beat.Outcome)));
	LGDarshanTestLoop::NoteEnd(LGDS::OutcomeName(Beat.Outcome));
	UE_LOG(LogLastGod, Log, TEXT("Darshan: ends, %s after %.1f s (%.1f s of film)"), UTF8_TO_TCHAR(LGDS::OutcomeName(Beat.Outcome)), FPlatformTime::Seconds() - StartedAt, Beat.FilmT);
	Shown = LGDS::EPhase::Idle;
}

void ULGDarshan::Shutdown()
{
	if (Beat.Active()) End();
	HideWorld(false);
	HideHud(false);
	if (Widget) { Widget->RemoveFromParent(); Widget = nullptr; }
	FCoreDelegates::ApplicationWillEnterBackgroundDelegate.Remove(BackgroundHandle);
	FCoreDelegates::ApplicationHasEnteredForegroundDelegate.Remove(ForegroundHandle);
	BackgroundHandle.Reset();
	ForegroundHandle.Reset();
	FMediaDelegates::OnSampleRendered_RenderThread.Remove(FrameHandle);
	FrameHandle.Reset();
	Ticker.Reset();
	if (Player) Player->Close();
	if (Sound && Sound->IsRegistered()) Sound->DestroyComponent();
	Sound = nullptr;
}

// ---------------- Arin's blades laid down ----------------
namespace
{
	// a copy laid flat on the floor by its bounds (LGCore::Darshan::LayFlat): the longest side along Right, the thinnest
	// up, its middle over Spot and its underside on the floor
	void LayFlatAt(USceneComponent* C, const FBox& Local, const FVector& Scale, const FVector& Spot, const FVector& Right, double FloorZ)
	{
		const FVector Ext = Local.GetExtent() * Scale.GetAbs();
		const LGDS::FLay L = LGDS::LayFlat(static_cast<float>(Ext.X), static_cast<float>(Ext.Y), static_cast<float>(Ext.Z));
		FVector Dir[3];
		Dir[L.Long] = Right;
		Dir[L.Short] = FVector::UpVector;
		Dir[L.Mid] = static_cast<double>(L.MidSign) * FVector::CrossProduct(FVector::UpVector, Right);
		const FQuat Q(FMatrix(Dir[0], Dir[1], Dir[2], FVector::ZeroVector));
		const FVector Centre = Q.RotateVector(Local.GetCenter() * Scale);
		const FVector At(Spot.X - Centre.X, Spot.Y - Centre.Y, FloorZ + Ext[L.Short] - Centre.Z + 0.5);
		C->SetWorldTransform(FTransform(Q, At, Scale));
	}
}

void ALGCharacter::SetWeaponsLaid(bool bLaid)
{
	if (bLaid == bWeaponsLaid) return;
	bWeaponsLaid = bLaid;
	if (!bLaid)
	{
		for (UPrimitiveComponent* P : LaidProps)
			if (IsValid(P)) P->DestroyComponent();
		LaidProps.Reset();
		CarryHammer(0.f);
		UpdateWeaponVisuals();
		UE_LOG(LogLastGod, Log, TEXT("Darshan: blades back in his hands"));
		return;
	}
	// the hammer put away as a chain move puts it away (HammerYieldsTo), then the chains and the hammer hidden as a paired
	// scene hides them (SceneHands; the hammer's slot 0 while laid: CarryHammer)
	if (bHammerOut) { HammerCombo.Cancel(); bHammerHeavyDown = false; bHammerOut = false; }
	SceneHands(true);
	CarryHammer(0.f);
	UWorld* World = GetWorld();
	if (!World) return;
	const FVector Fwd = GetActorForwardVector().GetSafeNormal2D(), Right = GetActorRightVector().GetSafeNormal2D();
	const FVector Feet = GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	auto FloorAt = [&](const FVector& At) -> double
	{
		FHitResult Hit;
		const FCollisionQueryParams Q(SCENE_QUERY_STAT(LGDarshanFloor), true, this);
		return World->LineTraceSingleByChannel(Hit, FVector(At.X, At.Y, Feet.Z + 80.0), FVector(At.X, At.Y, Feet.Z - 250.0), ECC_Visibility, Q) ? Hit.ImpactPoint.Z : Feet.Z;
	};
	// the two blades side by side before his knees, as they look in his hands (mesh, materials, size)
	TArray<UStaticMeshComponent*> Statics;
	GetComponents<UStaticMeshComponent>(Statics);
	int32 Row = 0;
	for (UStaticMeshComponent* B : Statics)
	{
		if (Row >= 2 || !B || !B->GetStaticMesh() || !B->GetName().StartsWith(TEXT("TetherBrand"))) continue;
		UStaticMeshComponent* P = NewObject<UStaticMeshComponent>(this);
		P->SetMobility(EComponentMobility::Movable);
		P->SetStaticMesh(B->GetStaticMesh());
		for (int32 M = 0; M < B->GetNumMaterials(); ++M) P->SetMaterial(M, B->GetMaterial(M));
		P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		P->RegisterComponent();
		const FVector Spot = Feet + Fwd * (62.0 + 24.0 * Row);
		LayFlatAt(P, B->GetStaticMesh()->GetBoundingBox(), B->GetComponentScale(), Spot, Right, FloorAt(Spot));
		LaidProps.Add(P);
		++Row;
	}
	// the Warden's hammer beyond them
	if (bHammerOwned && HammerMesh && HammerMesh->GetSkeletalMeshAsset())
	{
		USkeletalMeshComponent* P = NewObject<USkeletalMeshComponent>(this);
		P->SetMobility(EComponentMobility::Movable);
		P->SetSkeletalMeshAsset(HammerMesh->GetSkeletalMeshAsset());
		for (int32 M = 0; M < HammerMesh->GetNumMaterials(); ++M) P->SetMaterial(M, HammerMesh->GetMaterial(M));
		P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		P->RegisterComponent();
		// (the hammer is one part of the Warden's whole body, and what is hidden of a body is each component's own: without this he
		// lay there himself, a third of his size. Laid by the hammer's own box: by his it pointed at the shrine across both blades,
		// 4 cm over the floor)
		namespace Own = LGCore::BareFeet::Plan;
		TArray<FString> Others;
		for (const FName& N : P->GetMaterialSlotNames()) if (N.ToString() != UTF8_TO_TCHAR(HammerData.Slot.c_str())) Others.Add(N.ToString());
		LG::ShowSlots(P, Others, false);
		const FVector Scale = bHammerData ? FVector(HammerData.Scale) * GetMesh()->GetComponentScale() : HammerMesh->GetComponentScale();
		const FVector Spot = Feet + Fwd * 118.0;
		LayFlatAt(P, FBox(FVector(Own::HammerLo[0], Own::HammerLo[1], Own::HammerLo[2]), FVector(Own::HammerHi[0], Own::HammerHi[1], Own::HammerHi[2])), Scale, Spot, Right, FloorAt(Spot));
		LaidProps.Add(P);
	}
	UE_LOG(LogLastGod, Log, TEXT("Darshan: blades laid down (%d on the floor)"), LaidProps.Num());
}

// ---------------- the darshan's test loop (LGDarshanTestLoop.h, LGCore::Darshan::TestLoop) ----------------
namespace LGDarshanTestLoop
{
	namespace TL = LGCore::Darshan::TestLoop;

	// -1 not read yet; the scenario this launch asks for (0: a plain game)
	static int32 GScenario = -1;
	static TL::FRun GRun;
	static bool GBegun = false, GEnded = false, GFilm = false, GNewFrame = false;
	static FString GOutcome;
	static FString GLine;
	// the device, RHI and device profile, read once on the game thread for the result line (the fatal-error line is
	// written from whichever thread the engine fails on, where the device profile manager is not to be touched)
	static FString GDevice, GRhi, GProfile;
	static void ReadDevice()
	{
		if (!GRhi.IsEmpty()) return;
#if PLATFORM_ANDROID
		GDevice = FAndroidMisc::GetDeviceMake() + TEXT(" ") + FAndroidMisc::GetDeviceModel() + TEXT(" / ") + FAndroidMisc::GetGPUFamily() + TEXT(" / Android ") + FAndroidMisc::GetAndroidVersion();
#endif
		GRhi = GDynamicRHI ? FString(GDynamicRHI->GetName()) : FString(TEXT("none"));
		GProfile = UDeviceProfileManager::Get().GetActiveDeviceProfileName();
	}

	static int32 ReadScenario()
	{
#if PLATFORM_ANDROID
		// GameActivity's launch intent ("<action>\n<scenario>"; SplashActivity hands its own on)
		if (JNIEnv* Env = FAndroidApplication::GetJavaEnv())
		{
			static jmethodID M = FJavaWrapper::FindMethod(Env, FJavaWrapper::GameActivityClassID, "AndroidThunkJava_LGTestLoopIntent", "()Ljava/lang/String;", true);
			if (M)
			{
				jstring J = (jstring)Env->CallObjectMethod(FJavaWrapper::GameActivityThis, M);
				const FString Intent = FJavaHelper::FStringFromLocalRef(Env, J);
				FString IntentAction, Scenario;
				if (Intent.Split(TEXT("\n"), &IntentAction, &Scenario)) return TL::ScenarioOf(TCHAR_TO_UTF8(*IntentAction), FCString::Atoi(*Scenario));
			}
		}
#endif
		return 0;
	}

	bool Active()
	{
		if (GScenario < 0) GScenario = ReadScenario();
		return GScenario >= TL::DarshanScenario && GScenario <= TL::LastScenario;
	}

	static UWorld* GameWorld()
	{
		if (!GEngine) return nullptr;
		for (const FWorldContext& C : GEngine->GetWorldContexts())
			if (C.WorldType == EWorldType::Game && C.World()) return C.World();
		return nullptr;
	}

	// the result line, the loop's own save removed, then the app ends
	static void Finish()
	{
		ReadDevice();
		const IConsoleVariable* Brir = IConsoleManager::Get().FindConsoleVariable(TEXT("Android.EnableMediaPlayerBRIR"));
		const std::string Json = TL::ResultJson(GRun, TCHAR_TO_UTF8(*GDevice), TCHAR_TO_UTF8(*GRhi), Brir ? Brir->GetInt() : -1, TCHAR_TO_UTF8(*GProfile));
		LG_LOOP_LOG(TEXT("LGTestLoop: result %s"), UTF8_TO_TCHAR(Json.c_str()));
		// (scenario 2 leaves its slot for scenario 3, the next launch, to continue)
		if (!TL::PlanOf(GRun.Scenario).bKeepSlot) UGameplayStatics::DeleteGameInSlot(UTF8_TO_TCHAR(TL::SaveSlot), 0);
#if PLATFORM_ANDROID
		if (JNIEnv* Env = FAndroidApplication::GetJavaEnv())
		{
			static jmethodID M = FJavaWrapper::FindMethod(Env, FJavaWrapper::GameActivityClassID, "AndroidThunkJava_LGTestLoopFinish", "(Ljava/lang/String;)V", true);
			if (M)
			{
				auto JJson = FJavaHelper::ToJavaString(Env, UTF8_TO_TCHAR(Json.c_str()));
				FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, M, *JJson);
				return;
			}
		}
#endif
		FPlatformMisc::RequestExit(false, TEXT("LGTestLoop"));
	}

	class FDriver : public FTickableGameObject
	{
	public:
		FDriver() : FTickableGameObject(ETickableTickType::Always) {}
		virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(FLGDarshanTestLoop, STATGROUP_Tickables); }
		virtual bool IsTickableWhenPaused() const override { return true; }
		virtual void Tick(float DeltaTime) override
		{
			(void)DeltaTime;
			// (real seconds: a hit-stop or a pause slows the world, not the loop's clock)
			const double Raw = FApp::GetDeltaTime();
			const float Dt = static_cast<float>(FMath::Clamp(Raw, 0.0, 1.0));
			UWorld* W = GameWorld();
			ALGGameMode* Mode = W ? W->GetAuthGameMode<ALGGameMode>() : nullptr;
			const APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
			const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
			TL::FSeen S;
			S.bInPlay = W && W->HasBegunPlay() && Mode && Hud && !Hud->IsLoadingGateUp();
			S.bShrine = S.bInPlay && !Mode->IsMenuBackdrop() && Mode->GetChapter() == 1 && Mode->GetStage() == ELGStage::Altar;
			S.bBeat = GBegun;
			S.bEnded = GEnded;
			S.bFilm = GFilm;
			S.bNewFrame = GNewFrame;
			GNewFrame = false;
			S.FrameMs = static_cast<float>(Raw * 1000.0);
			S.Outcome = TCHAR_TO_UTF8(*GOutcome);
			S.Line = TCHAR_TO_UTF8(*GLine);
			if (S.bInPlay) ReadDevice();
			const TL::EStep Was = GRun.Step;
			const TL::EAct Act = GRun.Tick(Dt, S);
			if (GRun.Step != Was) LG_LOOP_LOG(TEXT("LGTestLoop: %s -> %s at %.1f s"), UTF8_TO_TCHAR(TL::StepName(Was)), UTF8_TO_TCHAR(TL::StepName(GRun.Step)), GRun.Total);
			switch (Act)
			{
			case TL::EAct::OpenShrine:
				if (ULGSaveSubsystem* Saves = W->GetGameInstance() ? W->GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr)
				{
					if (TL::PlanOf(GRun.Scenario).bContinue)
					{
						// scenario 3: the slot the last launch left, opened as the title's Continue opens it
						if (!Saves->ReloadSlot() || !Saves->GetSave()) { GRun.Outcome = "no_slot"; GRun.Step = TL::EStep::Done; Finish(); break; }
						const ULGSaveGame* G = Saves->GetSave();
						int To = G->Chapter;
						std::string Cp;
						LGCore::ContinueTarget(G->Chapter, TCHAR_TO_UTF8(*G->Checkpoint), To, Cp);
						LG_LOOP_LOG(TEXT("LGTestLoop: continue, the slot at chapter %d \"%s\" opens chapter %d \"%s\" (darshan seen %d, begun %d)"), G->Chapter, *G->Checkpoint, To, UTF8_TO_TCHAR(Cp.c_str()), G->bDarshanSeen ? 1 : 0, G->bDarshanAttempted ? 1 : 0);
						Saves->OpenChapter(W, To, UTF8_TO_TCHAR(Cp.c_str()));
						break;
					}
					// a fresh Chapter One in the loop's own slot, opened at the shrine after Veyr as Continue opens a checkpoint
					Saves->NewGame();
					Saves->OpenChapter(W, 1, UTF8_TO_TCHAR(TL::Checkpoint));
				}
				break;
			case TL::EAct::Nudge:
				// not at the threshold yet: at the ember's spot, facing it (the darshan's own way back puts him there too)
				if (Mode) Mode->PlaceArinJs(LGDS::EmberSpotX, LGDS::EmberSpotZ, 0.0);
				break;
			case TL::EAct::Finish:
				Finish();
				break;
			default:
				break;
			}
		}
	};
	// (never deleted: the loop ends the process, and a tickable destroyed among the static destructors at exit could touch
	// the engine's tickable list after it is gone)
	static FDriver* GDriver = nullptr;

	// the engine is about to close the game over a fatal error. Nothing is swallowed: the engine goes on and closes the
	// game as before
	static void OnFatal()
	{
		if (!GDriver) return;
		GRun.Outcome = "engine_error";
		const FString Error = FString(GErrorExceptionDescription).Left(1500);
		const std::string Json = TL::ResultJson(GRun, TCHAR_TO_UTF8(*GDevice), TCHAR_TO_UTF8(*GRhi), -1, TCHAR_TO_UTF8(*GProfile), TCHAR_TO_UTF8(*Error));
		LG_LOOP_LOG(TEXT("LGTestLoop: result %s"), UTF8_TO_TCHAR(Json.c_str()));
	}

	void Startup()
	{
		if (GDriver || !Active()) return;
		GRun.Start(GScenario);
		const TL::FPlan Plan = TL::PlanOf(GRun.Scenario);
		// (scenarios 2 and 3: the film is what they test, so the mandir's rules are off for this launch only)
		if (Plan.bMandirOff)
			if (IConsoleVariable* M = IConsoleManager::Get().FindConsoleVariable(TEXT("lg.Mandir"))) M->Set(0, ECVF_SetByCode);
		FCoreDelegates::OnHandleSystemError.AddStatic(&OnFatal);
		GDriver = new FDriver();
		LG_LOOP_LOG(TEXT("LGTestLoop: scenario %d, %s: %s at the shrine in the slot %s, %.0f s of play after it (the player's saves are not written)"), GRun.Scenario, UTF8_TO_TCHAR(Plan.Name), Plan.bContinue ? TEXT("the slot continued") : TEXT("a fresh Chapter One"), UTF8_TO_TCHAR(TL::SaveSlot), Plan.Play);
	}

	void NoteBegin()
	{
		if (!GDriver) return;
		GBegun = true;
		LG_LOOP_LOG(TEXT("LGTestLoop: the darshan begins"));
	}

	void NoteFrame(bool bFilm, bool bNewFrame)
	{
		if (!GDriver) return;
		GFilm = bFilm;
		GNewFrame = GNewFrame || bNewFrame;
	}

	void NoteEnd(const char* Outcome)
	{
		if (!GDriver || GEnded) return;
		GEnded = true;
		GFilm = false;
		GOutcome = UTF8_TO_TCHAR(Outcome);
		LG_LOOP_LOG(TEXT("LGTestLoop: the darshan ends, %s"), *GOutcome);
	}

	void NoteLine(const char* State)
	{
		if (!GDriver || !GLine.IsEmpty()) return;
		GLine = UTF8_TO_TCHAR(State);
		LG_LOOP_LOG(TEXT("LGTestLoop: Arin's line, %s"), *GLine);
	}
}
