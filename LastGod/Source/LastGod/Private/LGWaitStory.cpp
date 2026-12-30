// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGWaitStory.h"

#include "LGAudio.h"
#include "LGChapter.h"
#include "LGCore/LGFlow.h"
#include "LGCore/LGGuides.h"
#include "LGGameMode.h"
#include "LGHUD.h"
#include "LGTouch.h"
#include "LastGod.h"

#include "CanvasItem.h"
#include "Components/AudioComponent.h"
#include "Components/TextBlock.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "ImageUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Sound/SoundBase.h"

// a line in the device log on every build (Shipping compiles UE_LOG out): what a store copy did with its first wait
#if PLATFORM_ANDROID
#include <android/log.h>
#define LG_WAIT_LOG(Fmt, ...) __android_log_print(ANDROID_LOG_INFO, "LastGod", "%s", TCHAR_TO_UTF8(*FString::Printf(Fmt, ##__VA_ARGS__)))
#else
#define LG_WAIT_LOG(Fmt, ...) UE_LOG(LogLastGod, Log, Fmt, ##__VA_ARGS__)
#endif

using LGCore::Flow;

static TAutoConsoleVariable<int32> CVarWaitStory(TEXT("lg.WaitStory"), 1, TEXT("1.0.50: the loading card of a first play is the village, its wind, its bell and, on a slow phone, the narrator's first line (LGCore::Flow::WaitStory): 0 the black card, 1 on Android, 2 everywhere (the iPhone and the desktop are through in a few seconds)"));

namespace
{
	const TCHAR* const CardPicture = TEXT("Data/Cards/first_wait.jpg");
	// the slow way in goes toward the bell in its frame (0.65, 0.55 of the picture), as far as that nearness lets it before
	// the picture's own edge would come into the screen: so the way never stops
	const FVector2D CardGoal(0.583, 0.545);
	constexpr float CardZoomFrom = 1.03f, CardZoomTo = 1.2f;

	const ALGGameMode* ModeOf(const ALGHUD* Hud)
	{
		const UWorld* World = Hud ? Hud->GetWorld() : nullptr;
		return World ? World->GetAuthGameMode<ALGGameMode>() : nullptr;
	}
	float Smooth(float T) { return FMath::SmoothStep(0.f, 1.f, FMath::Clamp(T, 0.f, 1.f)); }

	// a line of the card in the face the rest of the game writes in (the other loading card's is a bitmap face, enlarged),
	// its middle at X, its top at Y; Points on a screen 720 high
	void Write(UCanvas* Canvas, const FString& Text, float Points, int32 Spacing, float X, float Y, const FLinearColor& Ink)
	{
		if (Ink.A < 0.01f) return;
		const float Unit = Canvas->ClipY / 720.f;
		FSlateFontInfo Face = GetDefault<UTextBlock>()->GetFont();
		Face.Size = Points * Unit;
		Face.LetterSpacing = Spacing;
		FCanvasTextItem Item(FVector2D(X, Y), FText::FromString(Text), Face, Ink);
		Item.bCentreX = true;
		Item.EnableShadow(FLinearColor::Black, FVector2D(1.5f * Unit, 1.5f * Unit));
		Canvas->DrawItem(Item);
	}
}

#if !UE_BUILD_SHIPPING
uint32 FLGWaitStory::SlowLeft(float GateClock)
{
	static float Most = -1.f, Pace = 0.f;
	if (Most < 0.f)
	{
		FString Asked, A, B;
		FParse::Value(LGLaunch::Line(), TEXT("devGateSlow="), Asked, false);
		const bool bBoth = Asked.Split(TEXT(","), &A, &B);
		Most = bBoth ? FMath::Max(0.f, FCString::Atof(*A)) : 0.f;
		Pace = bBoth ? FMath::Max(0.f, FCString::Atof(*B)) : 0.f;
	}
	return static_cast<uint32>(FMath::Max(0.f, Most - Pace * GateClock));
}
#endif

void FLGWaitStory::Begin(ALGHUD* Hud)
{
	bAsked = true;
	const ALGGameMode* Mode = ModeOf(Hud);
	if (!Mode || !Flow::WaitStory(CVarWaitStory.GetValueOnGameThread(), PLATFORM_ANDROID != 0, Mode->IsColdOpenPending())) return;
	const double From = FPlatformTime::Seconds();
	UTexture2D* Tex = FImageUtils::ImportFileAsTexture2D(FPaths::Combine(FPaths::ProjectContentDir(), CardPicture));
	if (!Tex) { LG_WAIT_LOG(TEXT("LGWait: no picture for the first card, it stays black")); return; }
	Picture.Reset(Tex);
	bOn = true;
	LG_WAIT_LOG(TEXT("LGWait: the first card is the village (%dx%d, read in %.0f ms)"), Tex->GetSizeX(), Tex->GetSizeY(), (FPlatformTime::Seconds() - From) * 1000.0);
	// (sounds of the interface: the game is paused behind the card, and a paused game is silent but for those)
	if (UAudioComponent* W = LGAudio::Loop(Hud, nullptr, TEXT("wind_loop"), 0.4f))
	{
		W->Stop();
		W->bIsUISound = true;
		W->FadeIn(0.8f);
		Wind = W;
	}
}

void FLGWaitStory::Tick(ALGHUD* Hud, float RealDt, float GateLeft, uint32 Left, bool bReads, bool bPage)
{
	Ask(Hud);
	if (!bOn) return;
	Clock = Flow::CardClock(Clock, RealDt);
	if (Left < LastLeft) Built += static_cast<int32>(LastLeft - Left);
	LastLeft = Left;
	if (Clock >= Flow::CardTollAt(Tolls))
	{
		const ULGAudioSubsystem* Sound = ULGAudioSubsystem::Get(Hud);
		USoundBase* Bell = LoadObject<USoundBase>(nullptr, TEXT("/Game/Audio/Waves/mandir_bell.mandir_bell"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (Bell) UGameplayStatics::SpawnSound2D(Hud, Bell, Flow::CardTollLoud(Clock, LineAt, LineSeconds) * (Sound ? Sound->EffectsVolume : 1.f));
		else if (Tolls == 0) LG_WAIT_LOG(TEXT("LGWait: no bell in this build"));
		++Tolls;
	}
	const ALGGameMode* Mode = ModeOf(Hud);
	ALGChapterDirector* Director = Mode ? Mode->GetDirector() : nullptr;
	if (!Director) return;
	if (bSpeaks && !Holds())
	{
		// (the words go with the voice, however long the wait still is: the director's own clock stands while the game does)
		bSpeaks = false;
		Director->EndCardLine();
	}
	if (Told() || bPage || Clock < Flow::CardLineFrom) return;
	const FString Voice = UTF8_TO_TCHAR(Flow::CardVoice);
	if (VoiceLength <= 0.f) VoiceLength = Director->CardLineSeconds(TEXT("attack"), Voice);
	const float Wait = Flow::CardWaitLeft(Clock, Clock + FMath::Max(0.f, GateLeft), static_cast<int32>(Left), Built, bReads);
	if (VoiceLength <= 0.f || !Flow::CardTells(Clock, Wait, VoiceLength + Flow::CardLineRest)) return;
	if (!Director->SayOnCard(TEXT("attack"), Voice)) return;
	bSpeaks = true;
	LineAt = Clock;
	LineSeconds = VoiceLength + Flow::CardLineRest;
	LG_WAIT_LOG(TEXT("LGWait: the bell's line on the card at %.1f s (%u programs left, %d built, %.1f s to wait)"), Clock, Left, Built, Wait);
}

bool FLGWaitStory::Holds() const { return bOn && Flow::CardHolds(Clock, LineAt, LineSeconds); }

void FLGWaitStory::GateDown(ALGHUD* Hud, float GateClock)
{
	Over = 0.f;
	const ALGGameMode* Mode = ModeOf(Hud);
	if (ALGChapterDirector* Director = Mode && bSpeaks ? Mode->GetDirector() : nullptr) Director->EndCardLine();
	bSpeaks = false;
	UAudioComponent* W = Wind.Get();
	LGAudio::StopLoop(W, 1.5f);
	LG_WAIT_LOG(TEXT("LGWait: the card goes after %.1f s, %s"), GateClock, Told() ? TEXT("the scene opens on the father") : TEXT("the whole scene follows"));
}

void FLGWaitStory::TickOver(ALGHUD* Hud, float GateClock, float Dt)
{
	if (!bOn) return;
	if (Over < 0.f) { GateDown(Hud, GateClock); return; }
	Dt = FMath::Min(Dt, 0.1f); // (the first frames of the world are long ones)
	// (it covers the few frames in which play or a lens not yet chosen would be seen, and then gives way to the scene)
	const ALGGameMode* Mode = ModeOf(Hud);
	const ALGChapterDirector* Director = Mode ? Mode->GetDirector() : nullptr;
	Over += Dt;
	SceneFrames = Director && Director->InCutscene() ? SceneFrames + 1 : 0;
	if (Shown >= 1.f && SceneFrames < 4 && Over < 0.6f) return;
	Shown -= Dt / Flow::CardFade;
	if (Shown > 0.f) return;
	bOn = false;
	Picture.Reset();
}

FBox2D FLGWaitStory::WholeScreen(const UCanvas* Canvas)
{
	const double X = Canvas->SizeX < Canvas->UnsafeSizeX ? Canvas->SafeZonePadX : 0, Y = Canvas->SizeY < Canvas->UnsafeSizeY ? Canvas->SafeZonePadY : 0;
	return FBox2D(FVector2D(-X, -Y), FVector2D(Canvas->UnsafeSizeX - X, Canvas->UnsafeSizeY - Y));
}

void FLGWaitStory::Draw(ALGHUD* Hud, UCanvas* Canvas, float GateClock, float GateCap, uint32 Most)
{
	UTexture2D* Tex = Picture.Get();
	if (!bOn || !Tex || !Canvas) return;
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	if (W < 1.f || H < 1.f) return;
	const float Now = FMath::Max(0.f, Clock) + FMath::Max(0.f, Over); // (it goes on moving while it gives way)
	const FBox2D All = WholeScreen(Canvas);
	const FVector2D Size = All.GetSize();
	const float Mid = static_cast<float>(All.GetCenter().X); // (the words and the bar stand in the middle of the screen, a hole on one side or not)
	// the picture fills the screen whatever its shape, and comes slowly nearer to the bell
	const float Way = FMath::Clamp(Now / FMath::Max(1.f, GateCap), 0.f, 1.2f), Zoom = FMath::Lerp(CardZoomFrom, CardZoomTo, Way);
	const float Screen = static_cast<float>(Size.X / Size.Y), Drawn = static_cast<float>(Tex->GetSizeX()) / FMath::Max(1, Tex->GetSizeY());
	const FVector2D Part((Screen < Drawn ? Screen / Drawn : 1.f) / Zoom, (Screen > Drawn ? Drawn / Screen : 1.f) / Zoom);
	const FVector2D Middle = FMath::Lerp(FVector2D(0.5, 0.5), CardGoal, static_cast<double>(FMath::Min(1.f, Way)));
	const FVector2D At(FMath::Clamp(Middle.X - Part.X * 0.5, 0.0, 1.0 - Part.X), FMath::Clamp(Middle.Y - Part.Y * 0.5, 0.0, 1.0 - Part.Y));
	const float Up = FMath::Lerp(0.6f, 1.f, Smooth(Now / 0.6f)), Alpha = Smooth(Shown); // (bright from the first picture on: a slow phone shows that one for seconds)
	Hud->DrawTexture(Tex, All.Min.X, All.Min.Y, Size.X, Size.Y, At.X, At.Y, Part.X, Part.Y, FLinearColor(Up, Up, Up, Alpha), Alpha < 1.f ? BLEND_Translucent : BLEND_Opaque);
	// the ember bar, along the foot under the narrator's words
	const float Thick = FMath::Max(3.f, H / 270.f), Foot = H * 0.982f - Thick;
	Bar = Flow::CardBar(Bar, GateClock, GateCap, static_cast<int32>(LastLeft), static_cast<int32>(Most));
	Hud->DrawRect(FLinearColor(0.08f, 0.05f, 0.03f, 0.85f * Alpha), Mid - W * 0.2f, Foot, W * 0.4f, Thick);
	Hud->DrawRect(FLinearColor(0.9f, 0.42f, 0.12f, Alpha), Mid - W * 0.2f, Foot, W * 0.4f * Bar, Thick);
	// the game's name over the sky as long as the card stands (the gates read it: Tests/e2e/fresh_install_e2e.py, loading_card);
	// a tip at the foot once the narrator is done and the wait goes on
	Write(Canvas, TEXT("THE LAST GOD"), 27.f, 160, Mid, H * 0.13f, FLinearColor(0.92f, 0.86f, 0.76f, Smooth((Now - 0.5f) / 0.9f) * Alpha));
	const float TipUp = Told() ? Smooth((Now - LineAt - LineSeconds - 0.6f) / 0.7f) * Alpha : 0.f;
	if (TipUp > 0.f && Tip.IsEmpty()) Tip = LGTouch::Words(UTF8_TO_TCHAR(LGCore::Guides::LoadingTip(1, FMath::Rand(), LGTouch::IsOn()).c_str()));
	Write(Canvas, Tip, 14.f, 0, Mid, H * 0.90f, FLinearColor(0.85f, 0.81f, 0.73f, TipUp));
}
