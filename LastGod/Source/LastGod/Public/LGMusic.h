// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the music that follows the game.
// Ten original cues (/Game/Audio/Music, Scripts/build_music.py): the title loop, the explore bed (three runtime mixes,
// plus "wood" for the Cinderwood), the combat cue as three stems in one MetaSound (L1 drums, L2 ostinato, L3 choir:
// sample-locked, faded with the fight's intensity), the boss loop with the drum stem waiting in the same MetaSound for
// phase 2, the awakening and ending scored one-shots, and the victory and death stingers.
//
// The director is a game-instance subsystem, so it outlives a map change: a cue rings across a chapter travel and the
// title crossfades into the first chapter. Every component is a persistent 2D UI sound on SM_Music (it plays on under
// the pause menu: -10 dB and a 900 Hz low-pass; a scored one-shot holds where it is and resumes with the game).
// The game calls the hooks below at its real states (ALGGameMode's Chapter I stages, ALGChapterDirector's beats and
// cutscenes, the "music" actions of Content/Data/Chapters/*.json); the tick adds what follows from the fight, every frame:
// the combat layers from the foes engaged, Arin's health and Ash Fury, combat on aggro and off when the wave is dead,
// a boss's phase 2 and its fall, the duck under recorded dialogue (-9 dB on loops, -3 dB on scored cues), the pause.
// Wind and fire stay, lowered under the music (AmbienceScale).
//
// QA: -devMusicQA=<dir> writes the music submix and the main mix to <dir>/music.wav and master.wav (float, the audio
// clock's own timeline, gaps filled), and <dir>/music-timeline.jsonl (every cue change and every 0.1 s of state:
// each player's gain, low-pass and layers, the duck, the voice lines, the sounds playing on the title). Run it with
// -deterministicaudio -UseFixedTimeStep -FPS=30: nothing goes to the speakers and audio time is game time.
// -devMusicQAScript=menu|defeat|loops drives a short scripted pass (the title, New Game, a pause, a volume step / a
// forced defeat in the boss fight / the combat stems added one by one past their 40 s seam, a duck, the boss loop past
// its 20 s seam with the phase-2 drums, the death stinger: a known signal the recording is checked against).
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"
#include "LGMusic.generated.h"

class UAudioComponent;
class USoundBase;
class USoundSubmix;
class ALGEnemy;
class FLGMusicTap;
class FArchive;

UENUM()
// (Tension is a layer over Explore on its grid, the tags and stingers play over whatever the cue is: none of
// the five is ever the current cue)
enum class ELGCue : uint8 { None, Title, Explore, Combat, Boss, Awakening, Ending, Victory, Death, Silence, Tension, TagA, TagB, Discovery, BossPhase, HammerSting };

// one value moving from From to To over [T0, T0 + Dur] of the music clock, linear or equal-power
struct FLGRamp
{
	float From = 1.f, To = 1.f, Dur = 0.f;
	double T0 = 0.0;
	bool bPower = false;
	float At(double Now) const;
	void Set(float V) { From = To = V; Dur = 0.f; }
	// from where it is now (held until Start when Start is ahead)
	void Go(float NewTo, double Now, float Seconds, bool bPow = false, double Start = -1.0);
};

// a combat layer's on / off and since when (the 4 s hold)
struct FLGLayerState { bool bOn = false; double At = 0.0; };

USTRUCT()
struct FLGMusicPlayer
{
	GENERATED_BODY()

	UPROPERTY(Transient) TObjectPtr<UAudioComponent> Comp;
	ELGCue Cue = ELGCue::None;
	int32 Id = 0;
	double StartAt = 0.0;      // music clock of the first sample (ahead while it waits for a bar line)
	double Origin = 0.0;       // music clock at which the file's position 0 played (a loop's bar 1)
	float Offset = 0.f;        // seconds into the file at StartAt
	float Length = 0.f, Bar = 0.f;
	bool bLoop = false, bStems = false, bStarted = false, bStopping = false, bHeld = false;
	double ReleaseAt = 0.0;
	float DuckLevel = 1.f, Duck = 1.f;
	FLGRamp Fade, Trim, Lp, Pitch, Hold;
	FLGRamp Layer[3];
	float Pos(double Now) const { return static_cast<float>(Now - Origin); }
};

UCLASS()
class LASTGOD_API ULGMusicSubsystem : public UGameInstanceSubsystem, public FTickableGameObject
{
	GENERATED_BODY()

public:
	static ULGMusicSubsystem* Get(const UObject* Context);
	// a recorded line starts: the music ducks for its length (Context: anything in the world)
	static void Voice(const UObject* Context, USoundBase* Line);
	// the line was cut short (a skip): the duck ends FadeSeconds from now instead of at the line's full length
	static void VoiceCut(const UObject* Context, float FadeSeconds);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual ETickableTickType GetTickableTickType() const override;

	// ---- the game's states ----
	// the main menu
	void Title();
	// the explore mix the chapter (or Chapter I's stage) returns to: village, grief, mountain, wood
	void SetHomeMix(FName Mix);
	// the stage's bed: explore in Mix (from any cue), or only its mix moved when it already plays
	void Explore(FName Mix, const TCHAR* Why);
	// explore -> combat on the next bar of the explore grid (bForce: start it even when combat is the cue)
	void Combat(const TCHAR* Why, bool bForce = false);
	// combat -> explore: a bar's hold, combat out over 4 s, explore in over 4 s from its bar 1
	void EndCombat(FName Mix, const TCHAR* Why);
	// Chapter I's 1-on-1 trial (L2 on for the whole fight), and the choir for its first 4 bars
	void SetTrial(bool bOn, bool bOpenAccent = false);
	// the raid's bell: L1 alone at -6 dB on the next bar, under the cutscene's last lines
	void RaidBell();
	// a boss's cutscene: the boss loop in behind a 500 Hz low-pass at -8 dB
	void BossIntro();
	// the boss fight: the filter opens (or the loop starts unfiltered, a retry)
	void BossFight(const TCHAR* Why);
	// the boss falls: boss and drums choke, the victory stinger, the home mix's explore 3 s later
	void BossDown();
	// awakening / ending: the loops out over 2 s, the cue from Offset
	void Scored(ELGCue Cue, float Offset, float FadeIn, const TCHAR* Why);
	// the playing scored cue jumps to Offset with an equal-power crossfade (the awakening's forge on Arin's roar)
	void SeekScored(float Offset, float Crossfade);
	void EndScored(bool bSkipped);
	void Silence(float Seconds, const TCHAR* Why);
	// Arin falls: the loops sag and fade over 1.2 s, the death stinger
	void Defeat();
	// back at a checkpoint: the stinger out; a directed chapter's bed in (Chapter I's stage calls pick its cue)
	void Respawned(bool bDirected);
	void CinemaStart(const FString& Sequence);
	void CinemaEnd(const FString& Sequence, bool bSkipped);
	// a "music" action of the chapter data: explore (Mix), mix (Mix), boss_intro, bell, seek (A = offset, B = crossfade),
	// silence (A = seconds), ending (A = offset, B = fade-in)
	void DataEvent(const FString& Name, FName Mix, float A, float B);
	// a fight with no ALGEnemy in it (the Drumback, LGDrumbackRuntime.h): the combat cue starts and holds, as though a foe
	// were engaged, until it is let go
	void HoldFight(bool bOn);
	// v2 Drumback (LGDrumbackRuntime.cpp): one layer of the fight's music set from a scene (Layer 0, the drums: a stutter as
	// the drummer is clinched, silent from the hurl). The rules' own layer moves raise a layer only when it was down, so a
	// gain set here holds until it is set again (the runtime puts it back at 1 as the fight lets go)
	void SetCombatLayer(int32 Layer, float Gain, float Seconds);
	// a foe died (before the game moves its stage): the fight's last blow blooms the choir for 2 bars
	void OnFoeKilled(const UObject* Context);
	// a find (a marked chest, a fragment, a freed lantern): the discovery stinger on the next beat
	static void Discovery(const UObject* Context, const TCHAR* Why);
	// Veyr's hammer finisher lands: the hammer sting at once (the victory stinger waits for its ring-out)
	static void HammerSting(const UObject* Context);

	// the player's MUSIC setting: 1, 0.6, 0.3 or 0 (Settings; saved with the other settings)
	void SetVolume(float V);
	float GetVolume() const { return Volume; }
	static float NextVolumeStep(float V, int32 Dir);
	// wind and fire under the music (ALGGameMode scales its ambience loops by this)
	float AmbienceScale() const { return Ambience; }
	ELGCue GetCue() const { return Cue; }

private:
	UPROPERTY(Transient) TArray<FLGMusicPlayer> Players;
	UPROPERTY(Transient) TMap<FName, TObjectPtr<USoundBase>> Sounds;
	UPROPERTY(Transient) TObjectPtr<USoundSubmix> Submix;

	ELGCue Cue = ELGCue::None;
	FName Mix = TEXT("village"), HomeMix = TEXT("village");
	double Clock = 0.0, LastClock = -1.0;
	int32 NextId = 1;
	float Volume = 1.f, Ambience = 1.f;
	bool bPaused = false, bTrial = false, bBell = false, bBossIntro = false, bFuryWas = false, bBossSeen = false;
	// the boss loop is Veyr's own theme while he is the boss (MS_MusicBossVeyr), the shared one otherwise
	bool bVeyrTheme = false;
	bool bFightHeld = false;
	double StingAt = -100.0;
	bool VeyrIsTheBoss(UWorld* World) const;
	int32 BossPhase = 1;
	// the tension stem's state, the next combat-end tag (A, B, A ...)
	bool bTension = false, bTagB = false;
	double TensionSince = -1.0;
	TWeakObjectPtr<ALGEnemy> BossActor;
	double AccentUntil = 0.0, VoiceUntil = 0.0, CombatSince = 0.0, ClearSince = -1.0;
	FLGRamp PauseGain, PauseLp;
	FLGLayerState Layers[3];

	double Now() const { return Clock; }
	UWorld* GameWorld() const;
	USoundBase* SoundOf(ELGCue C) const;
	FLGMusicPlayer* Find(ELGCue C);
	// schedules a player (At <= now: next tick); returns its id
	FLGMusicPlayer& Start(ELGCue C, double At, float Offset, float FadeIn, bool bPower = false);
	void Stop(ELGCue C, float Seconds, double At = -1.0, bool bPower = false, bool bSag = false);
	void StopAll(float Seconds, ELGCue Except = ELGCue::None);
	double NextBar(const FLGMusicPlayer* P, double T) const;
	void Go(ELGCue NewCue, const FString& Why);
	void ApplyMix(float Seconds);
	void StartExplore(double At, float FadeIn, bool bPower);
	void StartCombat(double At, float FadeIn, const TCHAR* Why);
	void TickRules(UWorld* World);
	void TickPlayers(float Dt);
	void Note(const FString& What, const FString& Detail = FString());
	bool IsScored(ELGCue C) const { return C == ELGCue::Awakening || C == ELGCue::Ending; }

	// ---- QA ----
	FString QADir, QAScript;
	TSharedPtr<FLGMusicTap, ESPMode::ThreadSafe> TapMusic, TapMaster;
	FArchive* TimelineFile = nullptr;
	double QAStateAt = 0.0, QAScriptT0 = -1.0;
	int32 QAStep = 0;
	// the loops pass drives the cues itself (the per-frame rules wait)
	bool bQAHold = false;
	void QAStart();
	void QATick(float Dt);
	void QAState();
	void QAWrite(const FString& JsonLine);
	void QAStop();
};
