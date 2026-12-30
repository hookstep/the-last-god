// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the shrine darshan, the Unreal side of LGCore/LGDarshan.h. The game mode asks each frame at the old shrine
// (TryStart) and while it runs routes the skip buttons to it (Hold). It owns the film's player (UMediaPlayer on a
// UFileMediaSource at Content/Movies/Darshan.mp4, staged as a loose file), the texture it draws into, its sound (Mac and
// iOS; Android plays the sound itself) and the full-screen widget: black, the film fitted whole (LGCore::Darshan::Fit),
// the skip hint. It ticks when the game is paused, so a menu or the app going to the background holds the film and it
// goes on from there. Switch: lg.Darshan.
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Fonts/SlateFontInfo.h"
#include "LGCore/LGDarshan.h"
#include "Tickable.h"
#include <atomic>
#include "LGDarshanRuntime.generated.h"

class ALGGameMode;
class ALGCharacter;
class UCanvasPanel;
class UImage;
class UTextBlock;
class UMediaPlayer;
class UMediaTexture;
class UFileMediaSource;
class UMediaSoundComponent;
class UAudioComponent;
class USoundBase;
struct FCompositeFont;

UCLASS()
class LASTGOD_API ULGDarshanWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	// Black 0..1 over the world; the film shown (fitted) or not; the skip hint's words, its fill 0..1 (empty: no hint)
	void Apply(float Black, bool bFilm, const FText& Hint, float SkipFill);
	void SetFilm(UMediaTexture* Texture);
	// Arin's line at the kneel, centred in the lower third over the black (LGCore::Darshan::Line); empty: none.
	// Font: the Devanagari face for the Hindi words (null: the widget's own face)
	void SetLine(const FText& Text, const TSharedPtr<const FCompositeFont>& Font);
protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
private:
	UPROPERTY(Transient) TObjectPtr<UCanvasPanel> Root;
	UPROPERTY(Transient) TObjectPtr<UImage> Back;
	UPROPERTY(Transient) TObjectPtr<UImage> Film;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Hint;
	UPROPERTY(Transient) TObjectPtr<UImage> HintBar;
	UPROPERTY(Transient) TObjectPtr<UImage> HintTrack;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Words;
	FSlateFontInfo WordsFont;
	FString WordsShown;
	TWeakObjectPtr<UMediaTexture> FilmTexture;
	FVector2D LastView = FVector2D::ZeroVector;
};

// the video frames that reached the film's texture, counted on the render thread as the engine reports each one
// (FMediaDelegates::OnSampleRendered_RenderThread): the beat's picture is these frames, not the player's clock
struct FLGDarshanFrames
{
	std::atomic<uint32> Count{ 0 };
	std::atomic<const void*> Resource{ nullptr }; // the film texture's resource (only frames into it count)
};

// the beat's frame, also while the game is paused (a menu over the film holds it, and closing the menu goes on)
class FLGDarshanTicker : public FTickableGameObject
{
public:
	explicit FLGDarshanTicker(class ULGDarshan* In);
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(FLGDarshanTicker, STATGROUP_Tickables); }
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual UWorld* GetTickableGameObjectWorld() const override;
	TWeakObjectPtr<class ULGDarshan> Owner;
};

UCLASS()
class LASTGOD_API ULGDarshan : public UObject
{
	GENERATED_BODY()
public:
	// lg.Darshan (1: on)
	static bool SwitchOn();
	void Init(ALGGameMode* InMode);
	// the map ends (or the game mode goes): everything put back, the world drawn again
	void Shutdown();
	// a running beat stopped where it is (a new stage began): Arin, his blades, the HUD and the world put back
	void Abort() { if (Beat.Active()) End(); }
	// begins the beat if LGCore::Darshan::Due says so; true when it began (a missing film ends it at once: false)
	bool TryStart(const LGCore::Darshan::FWorld& W);
	bool IsActive() const { return Beat.Active(); }
	// the skip button down or up (the keyboard's Space / E, a pad's face buttons, the phone's skip corner)
	void Hold(bool bDown) { Beat.Hold(bDown); }
	// the wind and fire beds under the film (1: as they are), and a few dB under Arin's line while his voice plays
	float AmbienceScale() const { return (1.f - Beat.Black()) * (bLineVoiced ? Beat.LineDuck() : 1.f); }
	// tried at this stage already (a new stage clears it)
	bool bTried = false;
	LGCore::Darshan::FBeat Beat;
	// the frame (real seconds), from the ticker that runs while the game is paused too
	void TickBeat(float RealDt);
	virtual UWorld* GetWorld() const override;
	// where the film is looked for (QA and the log)
	FString FilmPath() const;

private:
	UFUNCTION() void OnOpened(FString Url);
	UFUNCTION() void OnOpenFailed(FString Url);
	UFUNCTION() void OnEnded();
	void Enter(LGCore::Darshan::EPhase From, LGCore::Darshan::EPhase To);
	void End();
	void HideWorld(bool bHide);
	void HideHud(bool bHide);
	void ApplyVolume();
	// his line at the kneel (LGCore::Darshan::Line): the voice at Settings > Voice, the words with Settings >
	// Subtitles; stopped (FadeSeconds 0: at once) on the way back, a skip or a beat cut short
	void SayLine();
	void StopLine(float FadeSeconds);
	bool SubtitlesOn() const;
	ALGCharacter* Arin() const;
	bool MenuOpen() const;

	TWeakObjectPtr<ALGGameMode> Mode;
	UPROPERTY(Transient) TObjectPtr<UMediaPlayer> Player;
	UPROPERTY(Transient) TObjectPtr<UMediaTexture> Texture;
	UPROPERTY(Transient) TObjectPtr<UFileMediaSource> Source;
	UPROPERTY(Transient) TObjectPtr<UMediaSoundComponent> Sound;
	UPROPERTY(Transient) TObjectPtr<ULGDarshanWidget> Widget;
	TUniquePtr<FLGDarshanTicker> Ticker;
	FDelegateHandle BackgroundHandle, ForegroundHandle, FrameHandle;
	TSharedPtr<FLGDarshanFrames, ESPMode::ThreadSafe> Frames;
	uint32 LastFrames = 0;
	bool bOpened = false, bFailed = false, bEnded = false, bBackground = false;
	// he is kneeling (started once the blades lie on the floor: LGCore::Darshan::FBeat::Kneels)
	bool bKneeling = false;
	// his line: the take (/Game/Audio/Voice/darshan_pranam, loaded when the beat begins; missing: no line), the
	// voice playing it, its words and their face for this device
	UPROPERTY(Transient) TObjectPtr<USoundBase> LineSound;
	TWeakObjectPtr<UAudioComponent> LineVoice;
	FText LineWords;
	TSharedPtr<const FCompositeFont> LineFont;
	bool bLineHere = false, bLineVoiced = false, bLinePaused = false;
	bool bWorldHidden = false, bHudHidden = false, bPlaying = false;
	float HudOpacity = 1.f;
	FTimespan LastTime = FTimespan::Zero();
	LGCore::Darshan::EPhase Shown = LGCore::Darshan::EPhase::Idle;
	double StartedAt = 0.0;
};
