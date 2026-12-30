// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The synthesised sound layer (Tools/synth-audio.py and Tools/synth-audio-r14.py -> /Game/Audio/Waves) played through
// MetaSound sources with graph inputs Wave (the SoundWave to play) and Pitch (semitones): MS_OneShot / MS_Loop, and
// since round 14 one copy of each per bus (/Game/Audio/Bus/MS_OneShot_<Bus>, MS_Loop_<Bus>) that carries the bus's
// sound class and submix (Effects and Foley mix into SM_Effects, which has a limiter; Interface, Ambience and Voice
// have their own submixes).
//
// Round 14: named sound events read from Content/Data/Audio.json. An event is layers that play together, one take each,
// never the same take twice running (LGCore::TakePicker), pitch +/- the layer's jitter, after its delay; its group caps
// how many voices of that family play at once (a capped play is dropped and logged).
//
// QA: -devAudioQA=<dir> writes <dir>/audio-events.jsonl (every request: game time, audio clock, event, layer, take,
// pitch, volume, position, bus, voices of its group, dropped), <dir>/gameplay-events.jsonl (every cause the game
// notes: Arin's verbs, the moves' contacts, foe wind-ups, strikes and deaths) and records SM_Effects to sfx.wav and the
// main mix to mix.wav on the audio clock (run with -deterministicaudio: nothing reaches the speakers).
// Tools/audio-qa.py checks the three against each other.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"

#include "LGAudio.generated.h"

class UAudioComponent;
class USceneComponent;
class USoundBase;
class USoundSubmix;
class USoundEffectSubmixPreset;
class FLGAudioTap;

namespace LGAudio
{
	// A spatialised one-shot at a world point: one of Waves (never the one this list played last), pitch +/- Jitter
	// semitones, on the Effects bus. (The call sites before round 14; logged as event "wave:<first wave>".)
	LASTGOD_API void Play(UObject* Context, const FVector& At, std::initializer_list<const TCHAR*> Waves, float Volume = 1.f, float Jitter = 1.5f);
	// A loop attached to a component (FalloffCm > 0: spatialised), or 2D when AttachTo is null; on Bus (Effects by default)
	LASTGOD_API UAudioComponent* Loop(UObject* Context, USceneComponent* AttachTo, const TCHAR* Wave, float Volume, float FalloffCm = 0.f, const TCHAR* Bus = nullptr);

	// a named event of Audio.json at a world point (2D when the event's falloff is 0). Volume scales every
	// layer. Detail is written to the QA log (a surface, a material). Returns whether any layer started.
	LASTGOD_API bool Event(UObject* Context, FName Name, const FVector& At, float Volume = 1.f, const FString& Detail = FString());
	// an event of one layer on a body: it goes with the body, and what it returns can be cut short (StopLoop)
	LASTGOD_API UAudioComponent* EventOn(UObject* Context, FName Name, USceneComponent* On, FName Socket = NAME_None, float Volume = 1.f, const FString& Detail = FString());
	// a looping event (its first layer's first take) attached to a component; stop it with StopLoop
	LASTGOD_API UAudioComponent* EventLoop(UObject* Context, FName Name, USceneComponent* AttachTo, float Volume = 1.f);
	LASTGOD_API void StopLoop(UAudioComponent*& Loop, float FadeSeconds = 0.2f);
	LASTGOD_API void StopLoop(TObjectPtr<UAudioComponent>& Loop, float FadeSeconds = 0.2f);
	LASTGOD_API bool HasEvent(FName Name);

	// A cause the QA checker matches sounds against (no-op without -devAudioQA)
	LASTGOD_API void Cause(const UObject* Context, const FString& What, const FVector& At, const FString& Detail = FString());
	LASTGOD_API bool QAOn();

	// Settings: the effects level (Effects, Foley, Interface, Ambience) and the voice level, 0..1
	LASTGOD_API void SetVolumes(float Effects, float Voice);
	// the whole mix's make-up gain (lg.MixGainDb, -devMixGainDb=) as a factor; the device's primary volume is
	// always this times Settings > Volume (applying the settings at a map's start set it to the slider alone: from the first
	// map load on, the whole game played 20 dB quiet)
	LASTGOD_API float MixGain();
	LASTGOD_API float VoiceVolume();
}

// Owns the sound layer's per-run state: the event table, the take pickers, the voices per group, the limiter on the
// effects bus and the QA logs and recorder.
UCLASS()
class LASTGOD_API ULGAudioSubsystem : public UGameInstanceSubsystem, public FTickableGameObject
{
	GENERATED_BODY()

public:
	static ULGAudioSubsystem* Get(const UObject* Context);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual ETickableTickType GetTickableTickType() const override;

	struct FLayer
	{
		TArray<FName> Takes;
		float Volume = 1.f, Jitter = 1.f, Delay = 0.f, Semitones = 0.f; // (v2: "pitch", a fixed shift: the hammer's heavier voice)
	};
	struct FEvent
	{
		FName Bus = TEXT("Effects"), Group = TEXT("fx");
		int32 Cap = 0;
		float Falloff = 3500.f;
		TArray<FLayer> Layers;
	};
	const FEvent* FindEvent(FName Name) const { return Events.Find(Name); }
	int32 NumEvents() const { return Events.Num(); }

	// one take index of a family (keyed by event + layer, or by a legacy call's wave list), never the last one again
	int32 PickTake(const FString& Family, int32 Takes);
	// the order picks were made in (a delayed layer is logged when it plays, which can be after a later pick)
	int32 NextSeq() { return ++Seq; }
	// how many voices of Group play now; Track adds one
	int32 Voices(FName Group);
	void Track(FName Group, UAudioComponent* AC);
	USoundBase* Source(FName Bus, bool bLoop);
	void EnsureLimiter(UObject* Context);

	float EffectsVolume = 1.f, VoiceVolume = 1.f;

	// ---- QA ----
	bool IsQA() const { return Requests != nullptr; }
	void WriteRequest(const FString& JsonLine);
	void WriteCause(const FString& JsonLine);
	double GameNow() const;
	double AudioClock(const UObject* Context) const;

private:
	void LoadEvents();
	TMap<FName, FEvent> Events;
	TMap<FString, int32> LastTake;
	TMap<FName, TArray<TWeakObjectPtr<UAudioComponent>>> Playing;
	TMap<FString, TWeakObjectPtr<USoundBase>> Sources;
	UPROPERTY(Transient) TObjectPtr<USoundEffectSubmixPreset> Limiter;
	UPROPERTY(Transient) TObjectPtr<USoundEffectSubmixPreset> MainLimiter;
	UPROPERTY(Transient) TObjectPtr<USoundSubmix> EffectsSubmix;
	bool bLimiterOn = false;
	int32 Seq = 0;

	FString QADir;
	FArchive* Requests = nullptr;
	FArchive* Causes = nullptr;
	TSharedPtr<FLGAudioTap, ESPMode::ThreadSafe> TapSfx, TapMaster;
	bool bTapped = false, bClockNoted = false, bSelfTested = false, bListenerNoted = false;
	double T0 = -1.0;
	void QAStart();
	void QAStop();
	void Write(FArchive* File, const FString& Line);
};
