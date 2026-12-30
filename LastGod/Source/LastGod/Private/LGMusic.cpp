// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGMusic.h"
#include "LastGod.h"
#include "LGChapter.h"
#include "LGReview.h"
#include "LGCharacter.h"
#include "LGComboComponent.h"
#include "LGEnemy.h"
#include "LGGameMode.h"
#include "LGHealthComponent.h"
#include "LGHUD.h"
#include "LGAudioTap.h"
#include "LGMenu.h"
#include "LGSave.h"

#include "AudioDevice.h"
#include "Components/AudioComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "ISubmixBufferListener.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundSubmix.h"
#include "UObject/UObjectIterator.h"

namespace
{
	// the mix: the music bus at -7.5 dB, loops -9 dB under dialogue and scored cues -3 dB,
	// the pause at -10 dB behind a 900 Hz low-pass, the boss's drums 1.5 dB down in phase 2
	float Db(float V) { return FMath::Pow(10.f, V / 20.f); }
	const float MusicLevel = 0.42f;
	const float DuckLoop = Db(-9.f), DuckCue = Db(-3.f), PausedGain = Db(-10.f), BossDrums = Db(-1.5f);
	const float PausedLp = 900.f, OpenLp = 20000.f;
	const float BarSeconds = 2.5f;
	const float MixSteps[] = { 1.f, 0.6f, 0.3f, 0.f };

	struct FMixInfo { float Trim, Lp; };
	FMixInfo MixOf(FName M)
	{
		// village as rendered; the dying father's walk darker; the mountain opens up; the Cinderwood (UE only, Chapter
		// III's forest: the same bed a little lower and duller)
		if (M == TEXT("grief")) return { Db(-4.f), 700.f };
		if (M == TEXT("mountain")) return { Db(1.f), OpenLp };
		if (M == TEXT("wood")) return { Db(-1.5f), 6000.f };
		return { 1.f, OpenLp };
	}

	const TCHAR* CueName(ELGCue C)
	{
		switch (C)
		{
		case ELGCue::Title: return TEXT("title");
		case ELGCue::Explore: return TEXT("explore");
		case ELGCue::Combat: return TEXT("combat");
		case ELGCue::Boss: return TEXT("boss");
		case ELGCue::Awakening: return TEXT("awakening");
		case ELGCue::Ending: return TEXT("ending");
		case ELGCue::Victory: return TEXT("victory");
		case ELGCue::Death: return TEXT("death");
		case ELGCue::Silence: return TEXT("silence");
		case ELGCue::Tension: return TEXT("tension");
		case ELGCue::TagA: return TEXT("tag_a");
		case ELGCue::TagB: return TEXT("tag_b");
		case ELGCue::Discovery: return TEXT("discovery");
		case ELGCue::BossPhase: return TEXT("boss_phase");
		case ELGCue::HammerSting: return TEXT("hammer_sting");
		default: return TEXT("none");
		}
	}

	// file lengths and grids
	struct FCueInfo { const TCHAR* Asset; float Length, Bar; bool bLoop, bStems; };
	FCueInfo InfoOf(ELGCue C)
	{
		switch (C)
		{
		case ELGCue::Title: return { TEXT("/Game/Audio/Music/MW_title_ember.MW_title_ember"), 24.f, 4.f, true, false };
		// new explore and boss loops, 8 bars at 96 BPM (20 s, the whole file);
		// the boss's L1 drums (40 s) are exactly two boss loops, so they stay in phase
		case ELGCue::Explore: return { TEXT("/Game/Audio/Music/MW_explore.MW_explore"), 20.f, 2.5f, true, false };
		case ELGCue::Combat: return { TEXT("/Game/Audio/Music/MS_MusicCombat.MS_MusicCombat"), 40.f, 2.5f, true, true };
		case ELGCue::Boss: return { TEXT("/Game/Audio/Music/MS_MusicBoss.MS_MusicBoss"), 20.f, 2.5f, true, true };
		case ELGCue::Awakening: return { TEXT("/Game/Audio/Music/MW_awakening.MW_awakening"), 42.f, 0.f, false, false };
		case ELGCue::Ending: return { TEXT("/Game/Audio/Music/MW_ending.MW_ending"), 48.f, 0.f, false, false };
		case ELGCue::Victory: return { TEXT("/Game/Audio/Music/MW_victory.MW_victory"), 6.f, 0.f, false, false };
		case ELGCue::Death: return { TEXT("/Game/Audio/Music/MW_death.MW_death"), 6.5f, 0.f, false, false };
		// (the same engine and key; 96 BPM, bar 2.5 s)
		case ELGCue::Tension: return { TEXT("/Game/Audio/Music/MW_tension_stalk.MW_tension_stalk"), 40.f, 2.5f, true, false };
		case ELGCue::TagA: return { TEXT("/Game/Audio/Music/MW_combat_end_a.MW_combat_end_a"), 5.f, 0.f, false, false };
		case ELGCue::TagB: return { TEXT("/Game/Audio/Music/MW_combat_end_b.MW_combat_end_b"), 5.f, 0.f, false, false };
		case ELGCue::Discovery: return { TEXT("/Game/Audio/Music/MW_discovery.MW_discovery"), 4.f, 0.f, false, false };
		case ELGCue::BossPhase: return { TEXT("/Game/Audio/Music/MW_boss_phase.MW_boss_phase"), 5.f, 0.f, false, false };
		// (music/final/CUE-SHEET.json: Lyria takes, judged blind against the old cues): the title 24 s (6 bars of
		// 4 s), victory 6 s, death 6.5 s, the shared boss loop replaced in place (20 s, 96 BPM), Veyr's own loop and the hammer sting
		case ELGCue::HammerSting: return { TEXT("/Game/Audio/Music/MW_hammer_sting.MW_hammer_sting"), 3.4f, 0.f, false, false };
		default: return { nullptr, 0.f, 0.f, false, false };
		}
	}
	const ELGCue AllCues[] = { ELGCue::Title, ELGCue::Explore, ELGCue::Combat, ELGCue::Boss, ELGCue::Awakening, ELGCue::Ending, ELGCue::Victory, ELGCue::Death,
		ELGCue::Tension, ELGCue::TagA, ELGCue::TagB, ELGCue::Discovery, ELGCue::BossPhase, ELGCue::HammerSting };
	const ELGCue Loops[] = { ELGCue::Title, ELGCue::Explore, ELGCue::Combat, ELGCue::Boss };
	const ELGCue OneShots[] = { ELGCue::Awakening, ELGCue::Ending, ELGCue::Victory, ELGCue::Death };

	// a JSON string's body (the timeline is read by the design notes)
	FString Esc(const FString& S)
	{
		FString O;
		for (TCHAR C : S)
		{
			if (C == '\\' || C == '"') { O.AppendChar('\\'); O.AppendChar(C); }
			else if (C == '\n') O += TEXT("\\n");
			else if (C >= 32) O.AppendChar(C);
		}
		return O;
	}
}

// ---- the QA recorder (Private/LGAudioTap.h) ----
class FLGMusicTap : public FLGAudioTap
{
public:
	using FLGAudioTap::FLGAudioTap;
};

// ---- ramps ----
float FLGRamp::At(double Now) const
{
	if (Dur <= 0.f || Now >= T0 + Dur) return Now >= T0 ? To : From;
	if (Now <= T0) return From;
	const float X = static_cast<float>((Now - T0) / Dur);
	if (!bPower) return From + (To - From) * X;
	// equal power: sine in, cosine out
	const float G = To > From ? FMath::Sin(X * PI * 0.5f) : 1.f - FMath::Cos(X * PI * 0.5f);
	return From + (To - From) * G;
}

void FLGRamp::Go(float NewTo, double Now, float Seconds, bool bPow, double Start)
{
	From = At(Now);
	To = NewTo;
	T0 = Start > Now ? Start : Now;
	Dur = FMath::Max(0.f, Seconds);
	bPower = bPow;
}

// ---- the subsystem ----
ULGMusicSubsystem* ULGMusicSubsystem::Get(const UObject* Context)
{
	const UWorld* W = Context ? Context->GetWorld() : nullptr;
	const UGameInstance* GI = W ? W->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<ULGMusicSubsystem>() : nullptr;
}

void ULGMusicSubsystem::Voice(const UObject* Context, USoundBase* Line)
{
	ULGMusicSubsystem* M = Get(Context);
	if (!M || !Line) return;
	const float Seconds = Line->GetDuration();
	M->VoiceUntil = FMath::Max(M->VoiceUntil, M->Now() + Seconds);
	M->Note(TEXT("voice"), FString::Printf(TEXT("%s %.2f s"), *Line->GetName(), Seconds));
}

void ULGMusicSubsystem::VoiceCut(const UObject* Context, float FadeSeconds)
{
	ULGMusicSubsystem* M = Get(Context);
	if (!M || M->Now() >= M->VoiceUntil) return;
	M->VoiceUntil = FMath::Min(M->VoiceUntil, M->Now() + FMath::Max(0.f, FadeSeconds));
	M->Note(TEXT("voice"), TEXT("cut short (skipped)"));
}

void ULGMusicSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	for (ELGCue C : AllCues)
		if (USoundBase* S = LoadObject<USoundBase>(nullptr, InfoOf(C).Asset, nullptr, LOAD_NoWarn | LOAD_Quiet))
			Sounds.Add(CueName(C), S);
	if (USoundBase* S = LoadObject<USoundBase>(nullptr, TEXT("/Game/Audio/Music/MS_MusicBossVeyr.MS_MusicBossVeyr"), nullptr, LOAD_NoWarn | LOAD_Quiet))
		Sounds.Add(TEXT("boss_veyr"), S);
	Submix = LoadObject<USoundSubmix>(nullptr, TEXT("/Game/Audio/Music/SM_Music.SM_Music"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	PauseGain.Set(1.f);
	PauseLp.Set(OpenLp);
	UE_LOG(LogLastGod, Log, TEXT("LGMusic: %d of 8 cues loaded, submix %s"), Sounds.Num(), Submix ? *Submix->GetName() : TEXT("missing"));
#if !UE_BUILD_SHIPPING // store builds carry no test writers (Tools/shipping_strip_gate.py)
	if (FParse::Value(LGLaunch::Line(), TEXT("devMusicQA="), QADir) && !QADir.IsEmpty()) QAStart();
#endif
}

void ULGMusicSubsystem::Deinitialize()
{
	for (FLGMusicPlayer& P : Players)
		if (P.Comp) P.Comp->Stop();
	Players.Reset();
	QAStop();
	Super::Deinitialize();
}

TStatId ULGMusicSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULGMusicSubsystem, STATGROUP_Tickables);
}

ETickableTickType ULGMusicSubsystem::GetTickableTickType() const
{
	return IsTemplate() ? ETickableTickType::Never : ETickableTickType::Always;
}

UWorld* ULGMusicSubsystem::GameWorld() const
{
	const UGameInstance* GI = GetGameInstance();
	return GI ? GI->GetWorld() : nullptr;
}

USoundBase* ULGMusicSubsystem::SoundOf(ELGCue C) const
{
	if (C == ELGCue::Boss && bVeyrTheme)
		if (const TObjectPtr<USoundBase>* V = Sounds.Find(TEXT("boss_veyr")); V && V->Get()) return V->Get();
	const TObjectPtr<USoundBase>* S = Sounds.Find(CueName(C));
	return S ? S->Get() : nullptr;
}

FLGMusicPlayer* ULGMusicSubsystem::Find(ELGCue C)
{
	for (int32 I = Players.Num() - 1; I >= 0; --I)
		if (Players[I].Cue == C && !Players[I].bStopping) return &Players[I];
	return nullptr;
}

FLGMusicPlayer& ULGMusicSubsystem::Start(ELGCue C, double At, float Offset, float FadeIn, bool bPower)
{
	const FCueInfo Info = InfoOf(C);
	FLGMusicPlayer& P = Players.AddDefaulted_GetRef();
	P.Cue = C;
	P.Id = NextId++;
	P.StartAt = FMath::Max(At, Now());
	P.Offset = Offset;
	P.Length = Info.Length;
	P.Bar = Info.Bar;
	P.bLoop = Info.bLoop;
	P.bStems = Info.bStems;
	P.Origin = P.StartAt - Offset;
	P.Fade.Set(0.f);
	P.Fade.Go(1.f, Now(), FMath::Max(0.02f, FadeIn), bPower, P.StartAt);
	P.Trim.Set(1.f);
	P.Lp.Set(OpenLp);
	P.Pitch.Set(1.f);
	P.Hold.Set(1.f);
	for (FLGRamp& L : P.Layer) L.Set(1.f);
	P.DuckLevel = Info.bLoop ? DuckLoop : DuckCue;
	P.Duck = Now() < VoiceUntil ? P.DuckLevel : 1.f;
	Note(TEXT("start"), FString::Printf(TEXT("%s #%d at %+.2f s, offset %.2f, fade %.2f%s"), CueName(C), P.Id, P.StartAt - Now(), Offset, FadeIn, bPower ? TEXT(" equal-power") : TEXT("")));
	return P;
}

void ULGMusicSubsystem::Stop(ELGCue C, float Seconds, double At, bool bPower, bool bSag)
{
	// (the tension stem is a layer of the explore bed: it goes when the bed goes)
	if (C == ELGCue::Explore) { Stop(ELGCue::Tension, Seconds, At, bPower, bSag); bTension = false; }
	for (FLGMusicPlayer& P : Players)
	{
		if (P.Cue != C || P.bStopping) continue;
		const double T = FMath::Max(Now(), At);
		P.bStopping = true;
		if (!P.bStarted && P.StartAt >= T) { P.ReleaseAt = Now(); continue; } // never sounded
		P.Fade.Go(0.f, Now(), Seconds, bPower, T);
		if (bSag && !P.bStems) P.Pitch.Go(0.94f, Now(), Seconds, false, T);
		P.ReleaseAt = T + Seconds + 0.05;
		Note(TEXT("stop"), FString::Printf(TEXT("%s #%d in %.2f s over %.2f s%s"), CueName(C), P.Id, T - Now(), Seconds, bSag ? TEXT(" (sag)") : TEXT("")));
	}
}

void ULGMusicSubsystem::StopAll(float Seconds, ELGCue Except)
{
	for (ELGCue C : AllCues)
		if (C != Except) Stop(C, C == ELGCue::Ending ? FMath::Max(Seconds, 1.5f) : Seconds);
}

double ULGMusicSubsystem::NextBar(const FLGMusicPlayer* P, double T) const
{
	if (!P || P->Bar <= 0.f) return T;
	const double K = FMath::CeilToDouble((T - P->Origin) / P->Bar - 1e-6);
	return P->Origin + K * P->Bar;
}

void ULGMusicSubsystem::Go(ELGCue NewCue, const FString& Why)
{
	Note(TEXT("cue"), FString::Printf(TEXT("%s -> %s (%s)"), CueName(Cue), CueName(NewCue), *Why));
	UE_LOG(LogLastGod, Log, TEXT("LGMusic %.2f: %s -> %s (%s)"), Now(), CueName(Cue), CueName(NewCue), *Why);
	Cue = NewCue;
	if (NewCue != ELGCue::Combat)
		for (FLGLayerState& L : Layers) L = { false, Now() };
}

// ---- cues ----
void ULGMusicSubsystem::Title()
{
	if (Cue == ELGCue::Title && Find(ELGCue::Title)) return;
	const bool bFrom = Cue != ELGCue::None && Cue != ELGCue::Silence;
	for (ELGCue C : AllCues) Stop(C, C == ELGCue::Ending ? 3.f : 2.f, -1.0, true);
	bTrial = bBell = bBossIntro = false;
	Go(ELGCue::Title, TEXT("main menu"));
	Start(ELGCue::Title, Now() + 0.03, 0.f, bFrom ? 3.f : 2.f, bFrom);
}

void ULGMusicSubsystem::SetHomeMix(FName M)
{
	if (M.IsNone()) return;
	if (M != HomeMix) Note(TEXT("home"), M.ToString());
	HomeMix = M;
}

void ULGMusicSubsystem::ApplyMix(float Seconds)
{
	if (FLGMusicPlayer* P = Find(ELGCue::Explore))
	{
		const FMixInfo I = MixOf(Mix);
		P->Trim.Go(I.Trim, Now(), Seconds);
		P->Lp.Go(I.Lp, Now(), Seconds);
	}
}

void ULGMusicSubsystem::StartExplore(double At, float FadeIn, bool bPower)
{
	FLGMusicPlayer& P = Start(ELGCue::Explore, At, 0.f, FadeIn, bPower);
	const FMixInfo I = MixOf(Mix);
	P.Trim.Set(I.Trim);
	P.Lp.Set(I.Lp);
	// the tension stem from the same bar 1, silent until the tension rule raises it
	FLGMusicPlayer& T = Start(ELGCue::Tension, At, 0.f, FadeIn, bPower);
	T.Trim.Set(0.f);
	T.Lp.Set(I.Lp);
	bTension = false;
}

void ULGMusicSubsystem::Explore(FName M, const TCHAR* Why)
{
	if (M.IsNone()) M = HomeMix;
	if (Cue == ELGCue::Explore && Find(ELGCue::Explore))
	{
		if (M != Mix) { Mix = M; Note(TEXT("mix"), FString::Printf(TEXT("%s (%s)"), *M.ToString(), Why)); ApplyMix(2.f); }
		return;
	}
	if (Cue == ELGCue::Combat && Find(ELGCue::Combat)) { EndCombat(M, Why); return; }
	const ELGCue From = Cue;
	const bool bFromTitle = From == ELGCue::Title;
	Stop(ELGCue::Title, 3.f, -1.0, true);
	Stop(ELGCue::Ending, 4.f);
	Stop(ELGCue::Awakening, 3.f);
	Stop(ELGCue::Boss, 2.f);
	Stop(ELGCue::Combat, 2.f);
	Stop(ELGCue::Death, 1.5f);
	Mix = M;
	Go(ELGCue::Explore, Why);
	StartExplore(Now() + 0.03, bFromTitle ? 3.f : (IsScored(From) ? 4.f : 2.f), bFromTitle);
}

void ULGMusicSubsystem::SetTrial(bool bOn, bool bOpenAccent)
{
	bTrial = bOn;
	if (bOpenAccent) AccentUntil = FMath::Max(AccentUntil, Now() + 4.0 * BarSeconds);
}

void ULGMusicSubsystem::StartCombat(double At, float FadeIn, const TCHAR* Why)
{
	FLGMusicPlayer& P = Start(ELGCue::Combat, At, 0.f, FadeIn);
	// the opening layers: drums always; the ostinato in the trial; the choir while an accent runs
	const bool bL2 = bTrial, bL3 = AccentUntil > Now();
	P.Layer[0].Set(1.f);
	P.Layer[1].Set(bL2 ? 1.f : 0.f);
	P.Layer[2].Set(bL3 ? 1.f : 0.f);
	Layers[0] = { true, Now() };
	Layers[1] = { bL2, Now() };
	Layers[2] = { bL3, Now() };
	CombatSince = Now();
	ClearSince = -1.0;
}

void ULGMusicSubsystem::Combat(const TCHAR* Why, bool bForce)
{
	if (Cue == ELGCue::Combat && Find(ELGCue::Combat) && !bForce) return;
	if (bForce) Stop(ELGCue::Combat, 0.05f);
	FLGMusicPlayer* Ex = Find(ELGCue::Explore);
	const double At = Ex && Ex->bStarted ? NextBar(Ex, Now() + 0.05) : Now() + 0.05;
	bBell = false;
	Go(ELGCue::Combat, Why);
	StartCombat(At, 0.6f, Why);
	Stop(ELGCue::Explore, 2.f, At);
	Stop(ELGCue::Title, 2.f);
	Stop(ELGCue::Boss, 2.f);
	Stop(ELGCue::Death, 1.5f);
	Stop(ELGCue::Awakening, 1.f);
}

void ULGMusicSubsystem::EndCombat(FName M, const TCHAR* Why)
{
	if (M.IsNone()) M = HomeMix;
	if (Cue == ELGCue::Explore && Find(ELGCue::Explore)) { Explore(M, Why); return; }
	FLGMusicPlayer* Cb = Find(ELGCue::Combat);
	const double At = Cb ? NextBar(Cb, Now() + BarSeconds) : Now() + 0.05;
	// the fight's last blow: the choir blooms through the held bar before the stems fade
	if (Cb && AccentUntil > Now()) Cb->Layer[2].Go(1.f, Now(), 0.5f);
	Mix = M;
	bBell = false;
	Go(ELGCue::Explore, Why);
	Stop(ELGCue::Combat, 4.f, At);
	Stop(ELGCue::Boss, 4.f);
	Stop(ELGCue::Title, 4.f);
	StartExplore(At, 4.f, false);
	// the fight ends on a musical full stop, on the bar the stems start to fade (A and B in turn)
	if (Cb)
	{
		Start(bTagB ? ELGCue::TagB : ELGCue::TagA, At, 0.f, 0.02f);
		Note(TEXT("tag"), FString::Printf(TEXT("combat end %s on the bar at %+.2f s"), bTagB ? TEXT("B") : TEXT("A"), At - Now()));
		bTagB = !bTagB;
	}
}

bool ULGMusicSubsystem::VeyrIsTheBoss(UWorld* World) const
{
	if (!World) return false;
	for (TActorIterator<ALGEnemy> It(World); It; ++It)
		if (!It->IsDead() && It->GetKind() == ELGFoeKind::Veyr) return true;
	return false;
}

void ULGMusicSubsystem::HammerSting(const UObject* Context)
{
	ULGMusicSubsystem* M = Get(Context);
	if (!M || M->Cue == ELGCue::Death || M->IsScored(M->Cue)) return;
	M->StingAt = M->Now();
	M->Start(ELGCue::HammerSting, M->Now() + 0.02, 0.f, 0.02f);
	M->Note(TEXT("sting"), TEXT("the hammer finisher lands"));
}

void ULGMusicSubsystem::Discovery(const UObject* Context, const TCHAR* Why)
{
	ULGMusicSubsystem* M = Get(Context);
	if (!M || M->Cue == ELGCue::Death || M->Cue == ELGCue::Silence || M->IsScored(M->Cue)) return;
	// on the next beat of whatever loop plays (a quarter of its bar), at once with none
	const FLGMusicPlayer* L = nullptr;
	for (ELGCue C : { ELGCue::Explore, ELGCue::Combat, ELGCue::Boss })
		if (const FLGMusicPlayer* P = M->Find(C); P && P->bStarted) { L = P; break; }
	double At = M->Now() + 0.03;
	if (L && L->Bar > 0.f)
	{
		const double Beat = L->Bar / 4.0;
		At = L->Origin + FMath::CeilToDouble((M->Now() + 0.03 - L->Origin) / Beat - 1e-6) * Beat;
	}
	M->Start(ELGCue::Discovery, At, 0.f, 0.02f);
	M->Note(TEXT("tag"), FString::Printf(TEXT("discovery (%s) on the beat at %+.2f s"), Why, At - M->Now()));
}

void ULGMusicSubsystem::RaidBell()
{
	if (Find(ELGCue::Combat)) return;
	FLGMusicPlayer* Ex = Find(ELGCue::Explore);
	const double At = Ex && Ex->bStarted ? NextBar(Ex, Now() + 0.05) : Now() + 0.05;
	bBell = true;
	Go(ELGCue::Combat, TEXT("raid bell"));
	FLGMusicPlayer& P = Start(ELGCue::Combat, At, 0.f, 0.6f);
	P.DuckLevel = DuckCue;
	P.Layer[0].Set(Db(-6.f));
	P.Layer[1].Set(0.f);
	P.Layer[2].Set(0.f);
	Layers[0] = { true, Now() };
	Layers[1] = Layers[2] = { false, Now() };
	CombatSince = Now();
	Stop(ELGCue::Explore, 4.f, At);
}

void ULGMusicSubsystem::BossIntro()
{
	Stop(ELGCue::Explore, 2.f);
	Stop(ELGCue::Combat, 2.f);
	Stop(ELGCue::Title, 2.f);
	Stop(ELGCue::Boss, 0.5f);
	bVeyrTheme = VeyrIsTheBoss(GameWorld());
	Go(ELGCue::Boss, bVeyrTheme ? TEXT("boss cutscene (Veyr's theme)") : TEXT("boss cutscene"));
	FLGMusicPlayer& P = Start(ELGCue::Boss, Now() + 0.03, 0.f, 1.5f);
	P.Lp.Set(500.f);
	P.Trim.Set(Db(-8.f));
	P.DuckLevel = DuckCue;
	P.Layer[0].Set(1.f);
	P.Layer[1].Set(0.f);
	bBossIntro = true;
	bBossSeen = false;
	BossPhase = 1;
}

void ULGMusicSubsystem::BossFight(const TCHAR* Why)
{
	if (Cue == ELGCue::Boss)
		if (FLGMusicPlayer* P = Find(ELGCue::Boss))
		{
			if (bBossIntro)
			{
				P->Lp.Go(OpenLp, Now(), 1.5f);
				P->Trim.Go(1.f, Now(), 1.5f);
				P->DuckLevel = DuckLoop;
				Note(TEXT("boss"), FString::Printf(TEXT("filter opens (%s)"), Why));
			}
			bBossIntro = false;
			return;
		}
	Stop(ELGCue::Explore, 2.f);
	Stop(ELGCue::Combat, 2.f);
	Stop(ELGCue::Title, 2.f);
	Stop(ELGCue::Death, 1.5f);
	bVeyrTheme = VeyrIsTheBoss(GameWorld());
	Go(ELGCue::Boss, bVeyrTheme ? FString(Why) + TEXT(" (Veyr's theme)") : FString(Why));
	FLGMusicPlayer& P = Start(ELGCue::Boss, Now() + 0.03, 0.f, 1.5f);
	P.Layer[0].Set(1.f);
	P.Layer[1].Set(0.f);
	bBossIntro = false;
	bBossSeen = false;
	BossPhase = 1;
}

void ULGMusicSubsystem::BossDown()
{
	if (Cue != ELGCue::Boss) return;
	Stop(ELGCue::Boss, 0.25f);
	Stop(ELGCue::Combat, 0.25f);
	Go(ELGCue::Victory, TEXT("the boss falls"));
	LGReview::GoodMoment(GetWorld(), TEXT("a boss is down"), false, true);
	// (after the hammer sting's ring-out when the finisher just landed)
	const double At = FMath::Max(Now() + 0.02, StingAt + 1.8);
	Start(ELGCue::Victory, At, 0.f, 0.02f);
	Mix = HomeMix;
	Go(ELGCue::Explore, TEXT("after the victory stinger (+3 s)"));
	StartExplore(At + 3.0, 3.f, false);
	bBossIntro = bBossSeen = false;
	BossPhase = 1;
}

void ULGMusicSubsystem::Scored(ELGCue C, float Offset, float FadeIn, const TCHAR* Why)
{
	for (ELGCue L : Loops) Stop(L, 2.f);
	for (ELGCue O : OneShots) Stop(O, 1.f);
	bBell = bBossIntro = false;
	Go(C, Why);
	Start(C, Now() + 0.02, Offset, FadeIn);
}

void ULGMusicSubsystem::SeekScored(float Offset, float Crossfade)
{
	if (!IsScored(Cue) || !Find(Cue)) return;
	const float Was = Find(Cue)->Pos(Now());
	Note(TEXT("seek"), FString::Printf(TEXT("%s %.2f -> %.2f s, %.2f s crossfade"), CueName(Cue), Was, Offset, Crossfade));
	Stop(Cue, Crossfade, -1.0, true);
	Start(Cue, Now() + 0.02, Offset, Crossfade, true);
}

void ULGMusicSubsystem::EndScored(bool bSkipped)
{
	Stop(ELGCue::Awakening, bSkipped ? 1.f : 3.f);
}

void ULGMusicSubsystem::Silence(float Seconds, const TCHAR* Why)
{
	StopAll(Seconds);
	bBell = bBossIntro = false;
	Go(ELGCue::Silence, Why);
}

void ULGMusicSubsystem::Defeat()
{
	for (ELGCue L : Loops) Stop(L, 1.2f, -1.0, false, true);
	for (ELGCue O : OneShots) Stop(O, 0.3f);
	bBell = bBossIntro = false;
	Go(ELGCue::Death, TEXT("Arin falls"));
	Start(ELGCue::Death, Now() + 0.02, 0.f, 0.02f);
}

void ULGMusicSubsystem::Respawned(bool bDirected)
{
	Stop(ELGCue::Death, 1.5f);
	if (bDirected)
	{
		Mix = HomeMix;
		Go(ELGCue::Explore, TEXT("respawn at the checkpoint"));
		StartExplore(Now() + 0.03, 2.f, false);
	}
}

void ULGMusicSubsystem::CinemaStart(const FString& Sequence)
{
	Note(TEXT("cinema"), Sequence);
}

void ULGMusicSubsystem::CinemaEnd(const FString& Sequence, bool bSkipped)
{
	Note(TEXT("cinema-end"), FString::Printf(TEXT("%s%s"), *Sequence, bSkipped ? TEXT(" (skipped)") : TEXT("")));
	if (Sequence.Contains(TEXT("C1_Attack")))
	{
		// the raid begins: the bell's drums come up to full and the rules take over
		FLGMusicPlayer* P = Find(ELGCue::Combat);
		if (P && bBell)
		{
			P->DuckLevel = DuckLoop;
			P->Layer[0].Go(1.f, Now(), 0.6f, false, NextBar(P, Now()));
			bBell = false;
			Note(TEXT("raid"), TEXT("drums to 0 dB on the next bar"));
		}
		else if (!P) Combat(TEXT("raid begins"), true);
		CombatSince = Now();
		return;
	}
	if (bBossIntro && Cue == ELGCue::Boss) { BossFight(TEXT("boss cutscene ends")); return; }
	if (bSkipped && Cue == ELGCue::Ending && Sequence.Contains(TEXT("C1_Ending")))
		if (const FLGMusicPlayer* P = Find(ELGCue::Ending); P && P->Pos(Now()) < 16.69f) SeekScored(16.69f, 0.6f);
}

void ULGMusicSubsystem::DataEvent(const FString& Name, FName M, float A, float B)
{
	Note(TEXT("data"), FString::Printf(TEXT("%s %s %.2f %.2f"), *Name, *M.ToString(), A, B));
	if (Name == TEXT("explore")) { SetHomeMix(M); Explore(M, TEXT("chapter data")); }
	else if (Name == TEXT("mix")) { SetHomeMix(M); if (Cue == ELGCue::Explore) Explore(M, TEXT("chapter data")); }
	else if (Name == TEXT("boss_intro")) BossIntro();
	// (the boss music open from its first bar, for a beat without a scene: the race to Pim, part 11's climb)
	else if (Name == TEXT("boss")) BossFight(TEXT("chapter data"));
	else if (Name == TEXT("fight")) HoldFight(true);
	else if (Name == TEXT("bell")) RaidBell();
	else if (Name == TEXT("seek")) SeekScored(A, B > 0.f ? B : 1.f);
	else if (Name == TEXT("silence")) Silence(A > 0.f ? A : 3.f, TEXT("chapter data"));
	else if (Name == TEXT("ending")) Scored(ELGCue::Ending, A, B > 0.f ? B : 1.5f, TEXT("chapter data"));
}

void ULGMusicSubsystem::HoldFight(bool bOn)
{
	if (bFightHeld == bOn) return;
	bFightHeld = bOn;
	Note(TEXT("fight-hold"), bOn ? TEXT("on") : TEXT("off"));
	if (bOn && Cue != ELGCue::Combat && Cue != ELGCue::Boss && !IsScored(Cue)) Combat(TEXT("a fight with no foe body (held)"));
}

void ULGMusicSubsystem::SetCombatLayer(int32 Layer, float Gain, float Seconds)
{
	if (Layer < 0 || Layer > 2) return;
	FLGMusicPlayer* P = Find(ELGCue::Combat);
	if (!P) return;
	P->Layer[Layer].Go(FMath::Clamp(Gain, 0.f, 1.f), Now(), FMath::Max(0.02f, Seconds));
	Note(TEXT("layer"), FString::Printf(TEXT("L%d to %.2f over %.2f s (scene)"), Layer + 1, Gain, Seconds));
}

void ULGMusicSubsystem::OnFoeKilled(const UObject* Context)
{
	const UWorld* W = Context ? Context->GetWorld() : nullptr;
	if (!W) return;
	int32 Alive = 0;
	for (TActorIterator<ALGEnemy> It(const_cast<UWorld*>(W)); It; ++It)
		if (!It->IsDead() && !It->IsDummy()) ++Alive;
	if (Alive == 0)
	{
		AccentUntil = FMath::Max(AccentUntil, Now() + 2.0 * BarSeconds);
		Note(TEXT("accent"), TEXT("the fight's last blow"));
	}
}

void ULGMusicSubsystem::SetVolume(float V)
{
	float Best = 1.f;
	for (float S : MixSteps) if (FMath::Abs(S - V) < FMath::Abs(Best - V)) Best = S;
	if (Best != Volume) Note(TEXT("volume"), FString::Printf(TEXT("%.0f%%"), Best * 100.f));
	Volume = Best;
}

float ULGMusicSubsystem::NextVolumeStep(float V, int32 Dir)
{
	int32 I = 0;
	for (int32 K = 0; K < 4; ++K) if (FMath::Abs(MixSteps[K] - V) < 0.05f) I = K;
	// right (Dir > 0) goes down the list: 100 -> 60 -> 30 -> off -> 100
	I = (I + (Dir >= 0 ? 1 : 3)) % 4;
	return MixSteps[I];
}

// ---- per frame ----
void ULGMusicSubsystem::Tick(float DeltaTime)
{
	const float Dt = FMath::Clamp(static_cast<float>(FApp::GetDeltaTime()), 0.f, 0.25f);
	// the music clock: the audio device's own (the time actually rendered), else the frame clock
	FAudioDevice* Dev = GEngine ? GEngine->GetMainAudioDeviceRaw() : nullptr;
	const double Audio = Dev ? Dev->GetAudioClock() : -1.0;
	if (Audio > 0.0 && Audio >= Clock) Clock = Audio;
	else if (Audio <= 0.0) Clock += Dt;
	UWorld* World = GameWorld();
	// the pause: loops dim behind a low-pass, a scored one-shot holds where it is (the cutscene and its voice pause)
	const bool bNowPaused = World && World->IsPaused();
	if (bNowPaused != bPaused)
	{
		bPaused = bNowPaused;
		PauseGain.Go(bPaused ? PausedGain : 1.f, Now(), 0.3f);
		PauseLp.Go(bPaused ? PausedLp : OpenLp, Now(), 0.3f);
		for (FLGMusicPlayer& P : Players)
			if (IsScored(P.Cue) && !P.bStopping) P.Hold.Go(bPaused ? 0.f : 1.f, Now(), 0.15f);
		Note(TEXT("pause"), bPaused ? TEXT("on") : TEXT("off"));
	}
	if (World && !bPaused && !bQAHold) TickRules(World);
	TickPlayers(Dt);
	// wind and fire under the music
	float Want = 1.f;
	switch (Cue)
	{
	case ELGCue::Title: Want = 0.6f; break;
	case ELGCue::Explore: Want = 0.7f; break;
	case ELGCue::Combat: case ELGCue::Boss: Want = 0.5f; break;
	case ELGCue::Awakening: case ELGCue::Ending: Want = 0.55f; break;
	case ELGCue::Victory: case ELGCue::Death: Want = 0.6f; break;
	default: break;
	}
	Ambience += (Want - Ambience) * (1.f - FMath::Exp(-Dt / 1.f));
	QATick(Dt);
	LastClock = Clock;
}

void ULGMusicSubsystem::TickRules(UWorld* World)
{
	const ALGGameMode* Mode = World->GetAuthGameMode<ALGGameMode>();
	if (!Mode || Mode->IsMenuBackdrop()) return;
	ALGCharacter* Arin = Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
	const ALGChapterDirector* Dir = Mode->GetDirector();
	const bool bCinema = (Dir && Dir->InCutscene()) || (Arin && Arin->IsCinematic());
	// a gameplay map with nothing chosen yet (a Continue past the chapter's first beat, the title carried over)
	if (Cue == ELGCue::None || Cue == ELGCue::Title) { Explore(HomeMix, TEXT("chapter bed")); return; }
	if (Cue == ELGCue::Death || Cue == ELGCue::Silence || IsScored(Cue)) return;

	int32 Engaged = 0, AliveFoes = 0;
	bool bHeavy = false;
	ALGEnemy* Boss = nullptr;
	const FVector At = Arin ? Arin->GetActorLocation() : FVector::ZeroVector;
	for (TActorIterator<ALGEnemy> It(World); It; ++It)
	{
		ALGEnemy* E = *It;
		// (a hidden foe is still alive: Mardun under the water, a Drowned before it rises)
		if (E->IsDead() || E->IsDummy()) continue;
		if (E->IsBoss()) { Boss = E; continue; }
		++AliveFoes;
		const bool bAwake = E->GetFoeState() != ELGFoeState::Idle;
		if (bAwake && Arin && FVector::Dist2D(E->GetActorLocation(), At) <= 1400.f) ++Engaged;
		if (E->GetFoeState() == ELGFoeState::Windup && E->IsHeavySwing()) bHeavy = true;
	}
	// a boss: the fight when it wakes, its phase 2, its fall
	if (Boss && Boss->GetFoeState() != ELGFoeState::Idle && Cue != ELGCue::Boss && !bCinema) BossFight(TEXT("boss engaged"));
	if (Cue == ELGCue::Boss)
	{
		if (Boss) { bBossSeen = true; BossActor = Boss; }
		if (Boss && !bBossIntro && Boss->GetPhase() >= 2 && BossPhase < 2)
			if (FLGMusicPlayer* P = Find(ELGCue::Boss))
			{
				BossPhase = 2;
				// the boss-phase stinger's bar of rise from the next bar line; the drums join with its hit, a bar later
				const double Bar = NextBar(P, Now() + 0.05);
				Start(ELGCue::BossPhase, Bar, 0.f, 0.02f);
				P->Layer[1].Go(BossDrums, Now(), 0.6f, false, Bar + P->Bar);
				Go(ELGCue::Boss, TEXT("phase 2: the stinger on the next bar, the drums a bar later"));
			}
		// the boss it fought is dead (or gone with the map), not merely out of sight
		if (!Boss && bBossSeen && !bBossIntro && (!BossActor.IsValid() || BossActor->IsDead())) BossDown();
		return;
	}
	// tension in explore: a foe awake within 30 m that has not engaged yet (the moments before a fight and
	// between its waves); up over a bar, down over two, never flickering (held 2 bars once changed)
	if (Cue == ELGCue::Explore)
		if (FLGMusicPlayer* T = Find(ELGCue::Tension); T && T->bStarted)
		{
			int32 Stalking = 0;
			for (TActorIterator<ALGEnemy> It(World); It; ++It)
				if (!It->IsDead() && !It->IsDummy() && !It->IsBoss() && It->GetFoeState() != ELGFoeState::Idle && Arin && FVector::Dist2D(It->GetActorLocation(), At) <= 3000.f) ++Stalking;
			const bool bWant = Stalking > 0 && !bCinema;
			if (bWant != bTension && (TensionSince < 0.0 || Now() - TensionSince >= 2.0 * BarSeconds))
			{
				bTension = bWant;
				TensionSince = Now();
				T->Trim.Go(bWant ? 1.f : 0.f, Now(), bWant ? BarSeconds : 2.f * BarSeconds);
				Note(TEXT("tension"), FString::Printf(TEXT("%s (%d awake within 30 m)"), bWant ? TEXT("up") : TEXT("down"), Stalking));
			}
		}
	// (a held fight counts as two foes engaged: the drums and the ostinato)
	if (bFightHeld) { Engaged = FMath::Max(Engaged, 2); AliveFoes = FMath::Max(AliveFoes, 1); }
	// combat on aggro, off once the wave is dead
	if (Cue == ELGCue::Explore && Engaged > 0 && !bCinema) Combat(TEXT("aggro"));
	if (Cue != ELGCue::Combat) return;
	FLGMusicPlayer* P = Find(ELGCue::Combat);
	if (!P || bBell || bCinema) return;
	if (AliveFoes == 0)
	{
		if (ClearSince < 0.0) ClearSince = Now();
		if (Now() - ClearSince >= 1.0 && Now() - CombatSince >= 3.0) { EndCombat(HomeMix, TEXT("the wave is dead")); return; }
	}
	else ClearSince = -1.0;
	// the layers (design 4.3-4.5): drums always; the ostinato at 2+ foes, the trial, under 60 health or a heavy wind-up;
	// the choir at 3+ foes, in Ash Fury, under 30 health or for 2 bars after the fight's last blow / a fury
	const float Hp = Arin && Arin->GetHealth() ? Arin->GetHealth()->GetFraction() * 100.f : 100.f;
	const bool bFury = Arin && Arin->GetCombo() && Arin->GetCombo()->IsFuryActive();
	if (bFury && !bFuryWas) AccentUntil = FMath::Max(AccentUntil, Now() + 2.0 * BarSeconds);
	bFuryWas = bFury;
	const bool Want[3] = { true, Engaged >= 2 || bTrial || Hp < 60.f || bHeavy, Engaged >= 3 || bFury || Hp < 30.f || AccentUntil > Now() };
	for (int32 I = 0; I < 3; ++I)
	{
		FLGLayerState& L = Layers[I];
		if (Want[I] && !L.bOn) { P->Layer[I].Go(1.f, Now(), 1.f); L = { true, Now() }; Note(TEXT("layer"), FString::Printf(TEXT("L%d up (engaged %d, hp %.0f%s%s)"), I + 1, Engaged, Hp, bFury ? TEXT(", fury") : TEXT(""), AccentUntil > Now() ? TEXT(", accent") : TEXT(""))); }
		else if (!Want[I] && L.bOn && Now() - L.At >= 4.0) { P->Layer[I].Go(0.f, Now(), 3.f); L = { false, Now() }; Note(TEXT("layer"), FString::Printf(TEXT("L%d down (engaged %d, hp %.0f)"), I + 1, Engaged, Hp)); }
	}
}

void ULGMusicSubsystem::TickPlayers(float Dt)
{
	UWorld* World = GameWorld();
	const bool bDucked = Now() < VoiceUntil;
	const float Level = MusicLevel * Volume;
	const float PG = PauseGain.At(Now()), PL = PauseLp.At(Now());
	for (int32 I = Players.Num() - 1; I >= 0; --I)
	{
		FLGMusicPlayer& P = Players[I];
		if (P.bStopping && Now() >= P.ReleaseAt)
		{
			if (P.Comp) { P.Comp->Stop(); P.Comp->DestroyComponent(); }
			Note(TEXT("released"), FString::Printf(TEXT("%s #%d"), CueName(P.Cue), P.Id));
			Players.RemoveAt(I);
			continue;
		}
		if (!P.bStarted && Now() >= P.StartAt - 0.0005 && (World || !GEngine || !GEngine->UseSound()))
		{
			P.bStarted = true;
			USoundBase* S = SoundOf(P.Cue);
			if (S && World)
				P.Comp = UGameplayStatics::CreateSound2D(World, S, 0.f, 1.f, 0.f, nullptr, true, false);
			// late by up to a frame: the position follows the clock it was scheduled on (a MetaSound cue starts at its
			// top and keeps its own clock from here)
			const float Late = static_cast<float>(Now() - P.StartAt);
			float From = P.Offset + Late;
			if (P.bLoop && P.Length > 0.f) From = FMath::Fmod(From, P.Length);
			if (P.bStems) { From = 0.f; P.Origin = Now(); }
			if (P.Comp)
			{
				// never culled for a voice: with 32 voices and every fire pit's loop playing, a one-shot starting at gain
				// 0 lost its voice and was stopped for good (the awakening was silent in the first QA run)
				P.Comp->bAlwaysPlay = true;
				P.Comp->bIsMusic = true;
				P.Comp->SetVolumeMultiplier(0.f);
				if (P.bStems)
				{
					const TCHAR* Names[3] = { P.Cue == ELGCue::Boss ? TEXT("GainBoss") : TEXT("Gain1"), P.Cue == ELGCue::Boss ? TEXT("GainDrums") : TEXT("Gain2"), TEXT("Gain3") };
					for (int32 K = 0; K < (P.Cue == ELGCue::Boss ? 2 : 3); ++K) P.Comp->SetFloatParameter(Names[K], P.Layer[K].At(Now()));
				}
				P.Comp->Play(P.bStems ? 0.f : From);
			}
			Note(TEXT("play"), FString::Printf(TEXT("%s #%d from %.3f s (late %.3f s)%s"), CueName(P.Cue), P.Id, From, Late, P.Comp ? TEXT("") : TEXT(" (no audio)")));
		}
		if (!P.bStarted) continue;
		// a one-shot that has run out
		if (!P.bLoop && !P.bHeld && !P.bStopping && Now() > P.Origin + P.Length + 0.3)
		{
			if (P.Comp) { P.Comp->Stop(); P.Comp->DestroyComponent(); }
			Note(TEXT("ended"), FString::Printf(TEXT("%s #%d"), CueName(P.Cue), P.Id));
			const bool bScoredOut = IsScored(P.Cue) && P.Cue == Cue && P.Cue == ELGCue::Awakening;
			Players.RemoveAt(I);
			// (the music pass: a 33 s silence): the awakening's score is 42 s and its scene runs 75 s; once the score
			// has played out under a scene still running, the explore bed carries on under it, faded in over 4 s
			if (bScoredOut && !Find(ELGCue::Explore))
			{
				Note(TEXT("underscore"), TEXT("the scored cue ran out under its scene: the explore bed carries on"));
				Start(ELGCue::Explore, Now() + 0.02, 0.f, 4.f);
			}
			continue;
		}
		// hold a scored cue (pause) once it has faded, and let it go again on resume
		const float H = P.Hold.At(Now());
		if (P.Comp && !P.bHeld && bPaused && IsScored(P.Cue) && H <= 0.001f) { P.Comp->SetPaused(true); P.bHeld = true; }
		if (P.Comp && P.bHeld && !bPaused) { P.Comp->SetPaused(false); P.bHeld = false; }
		if (P.bHeld) P.Origin += Dt; // its position waits with it
		const float Target = bDucked ? P.DuckLevel : 1.f;
		const float Tau = bDucked ? 0.08f : 0.3f;
		P.Duck += (Target - P.Duck) * (1.f - FMath::Exp(-Dt / Tau));
		if (!P.Comp) continue;
		const float Gain = P.Fade.At(Now()) * P.Trim.At(Now()) * P.Duck * H * PG * Level;
		P.Comp->SetVolumeMultiplier(FMath::Max(0.f, Gain));
		const float Lp = FMath::Min(P.Lp.At(Now()), PL);
		P.Comp->SetLowPassFilterEnabled(Lp < 19000.f);
		P.Comp->SetLowPassFilterFrequency(Lp);
		if (!P.bStems) P.Comp->SetPitchMultiplier(P.Pitch.At(Now()));
		else
		{
			const bool bBoss = P.Cue == ELGCue::Boss;
			P.Comp->SetFloatParameter(bBoss ? TEXT("GainBoss") : TEXT("Gain1"), P.Layer[0].At(Now()));
			P.Comp->SetFloatParameter(bBoss ? TEXT("GainDrums") : TEXT("Gain2"), P.Layer[1].At(Now()));
			if (!bBoss) P.Comp->SetFloatParameter(TEXT("Gain3"), P.Layer[2].At(Now()));
		}
	}
	if (bPaused) VoiceUntil += Dt; // a paused line resumes where it was
}

void ULGMusicSubsystem::Note(const FString& What, const FString& Detail)
{
	if (!TimelineFile) return;
	QAWrite(FString::Printf(TEXT("{\"t\":%.3f,\"ev\":\"%s\",\"cue\":\"%s\",\"detail\":\"%s\"}"), Now(), *What, CueName(Cue), *Esc(Detail)));
}

// ---- QA ----
void ULGMusicSubsystem::QAStart()
{
	// the run is offscreen: never focused, and the engine would multiply every sound by the unfocused volume (0)
	FApp::SetUnfocusedVolumeMultiplier(1.f);
	IFileManager::Get().MakeDirectory(*QADir, true);
#if !UE_BUILD_SHIPPING // store builds carry no test writers (Tools/shipping_strip_gate.py)
	TimelineFile = IFileManager::Get().CreateFileWriter(*FPaths::Combine(QADir, TEXT("music-timeline.jsonl")));
#endif
	FParse::Value(LGLaunch::Line(), TEXT("devMusicQAScript="), QAScript);
	TapMusic = MakeShared<FLGMusicTap, ESPMode::ThreadSafe>(FPaths::Combine(QADir, TEXT("music.wav")), TEXT("LGMusicTapMusic"));
	TapMaster = MakeShared<FLGMusicTap, ESPMode::ThreadSafe>(FPaths::Combine(QADir, TEXT("master.wav")), TEXT("LGMusicTapMaster"));
	UE_LOG(LogLastGod, Log, TEXT("LGMusic QA: recording to %s (script '%s')"), *QADir, *QAScript);
	Note(TEXT("qa"), FString::Printf(TEXT("start, script '%s', deterministic audio %d"), *QAScript, FParse::Param(LGLaunch::Line(), TEXT("deterministicaudio")) ? 1 : 0));
}

void ULGMusicSubsystem::QAWrite(const FString& Line)
{
	if (!TimelineFile) return;
	FTCHARToUTF8 U(*(Line + TEXT("\n")));
	TimelineFile->Serialize((void*)U.Get(), U.Length());
}

void ULGMusicSubsystem::QATick(float Dt)
{
	if (QADir.IsEmpty()) return;
	FAudioDevice* Dev = GEngine ? GEngine->GetMainAudioDeviceRaw() : nullptr;
	static bool bTapped = false;
	// a map travel can hand the game a new main audio device; the taps follow it (a chained run's recording
	// fell 20 dB at the first travel)
	static FAudioDevice* TappedDev = nullptr;
	if (bTapped && Dev && Dev != TappedDev)
	{
		Note(TEXT("qa"), TEXT("main audio device changed: taps moved"));
		bTapped = false;
	}
	if (!bTapped && Dev && Submix && TapMusic)
	{
		bTapped = true;
		TappedDev = Dev;
		Dev->RegisterSubmixBufferListener(TapMusic.ToSharedRef(), *Submix);
		Dev->RegisterSubmixBufferListener(TapMaster.ToSharedRef(), Dev->GetMainSubmixObject());
		Note(TEXT("qa"), FString::Printf(TEXT("taps on %s and the main submix"), *Submix->GetName()));
	}
	if (TapMusic) TapMusic->Drain();
	if (TapMaster) TapMaster->Drain();
	static double ClockNoted = -1.0;
	if (ClockNoted < 0.0 && TapMaster && TapMaster->GetRate() > 0 && TapMusic && TapMusic->GetRate() > 0)
	{
		ClockNoted = 1.0;
		QAWrite(FString::Printf(TEXT("{\"t\":%.3f,\"ev\":\"rec\",\"music_clock0\":%.6f,\"master_clock0\":%.6f,\"rate\":%d}"), Now(), TapMusic->GetClock0(), TapMaster->GetClock0(), TapMaster->GetRate()));
	}
	if (Now() >= QAStateAt) { QAStateAt = Now() + 0.1; QAState(); }

	// scripted passes
	UWorld* World = GameWorld();
	if (QAScript.IsEmpty() || !World) return;
	if (QAScriptT0 < 0.0) QAScriptT0 = Now();
	const double T = Now() - QAScriptT0;
	ALGGameMode* Mode = World->GetAuthGameMode<ALGGameMode>();
	auto Menus = [World]() -> ULGMenuWidget*
	{
		const APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0);
		const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
		return Hud ? Hud->GetMenus() : nullptr;
	};
	if (QAScript == TEXT("menu"))
	{
		// the title 70 s (past its 64 s loop seam), New Game (the travel into Chapter I), the bed 90 s (past its 20 s seam four times),
		// the pause menu 6 s, MUSIC 30% 6 s, quit
		if (QAStep == 0 && T >= 70.0)
			if (ULGSaveSubsystem* S = World->GetGameInstance()->GetSubsystem<ULGSaveSubsystem>())
			{
				++QAStep;
				Note(TEXT("qa"), TEXT("New Game"));
				S->NewGame();
				if (ULGMenuWidget* M = Menus()) M->Close();
				S->OpenChapter(World, 1, TEXT("arrival"));
			}
		if (QAStep == 1 && T >= 160.0) if (ULGMenuWidget* M = Menus()) { ++QAStep; Note(TEXT("qa"), TEXT("pause menu")); M->Open(ELGMenuPage::Pause); }
		if (QAStep == 2 && T >= 166.0) if (ULGMenuWidget* M = Menus()) { ++QAStep; Note(TEXT("qa"), TEXT("resume")); M->Close(); }
		if (QAStep == 3 && T >= 172.0) { ++QAStep; Note(TEXT("qa"), TEXT("MUSIC 30%")); SetVolume(0.3f); }
		if (QAStep == 4 && T >= 178.0) { ++QAStep; Note(TEXT("qa"), TEXT("MUSIC 100%")); SetVolume(1.f); }
		if (QAStep == 5 && T >= 186.0) { ++QAStep; Note(TEXT("qa"), TEXT("quit")); FGenericPlatformMisc::RequestExit(false); }
	}
	else if (QAScript == TEXT("loops"))
	{
		// in Chapter I's village before the raid (no foes): combat L1, +L2 at 11 s, +L3 at 21 s, a 4.7 s line at 31 s
		// (the duck), the stems past their 40 s seam; the boss loop at 52 s, its drums at 72 s, past its 20 s seam (and its 40 s and 60 s); the
		// death stinger at 118 s; quit at 128 s
		auto Layer = [this](int32 I)
		{
			if (FLGMusicPlayer* P = Find(ELGCue::Combat)) { P->Layer[I].Go(1.f, Now(), 1.f); Layers[I] = { true, Now() }; Note(TEXT("layer"), FString::Printf(TEXT("L%d up (qa)"), I + 1)); }
		};
		if (QAStep == 0 && T >= 1.0) { ++QAStep; bQAHold = true; Note(TEXT("qa"), TEXT("loops: combat")); Combat(TEXT("qa loops"), true); }
		if (QAStep == 1 && T >= 11.0) { ++QAStep; Layer(1); }
		if (QAStep == 2 && T >= 21.0) { ++QAStep; Layer(2); }
		if (QAStep == 3 && T >= 31.0) { ++QAStep; if (USoundBase* V = LoadObject<USoundBase>(nullptr, TEXT("/Game/Audio/Voice/attack_01.attack_01"))) { UGameplayStatics::PlaySound2D(World, V); Voice(World, V); } }
		if (QAStep == 4 && T >= 52.0) { ++QAStep; BossFight(TEXT("qa loops")); }
		if (QAStep == 5 && T >= 72.0) if (FLGMusicPlayer* P = Find(ELGCue::Boss)) { ++QAStep; BossPhase = 2; P->Layer[1].Go(BossDrums, Now(), 0.6f, false, NextBar(P, Now() + 0.05)); Go(ELGCue::Boss, TEXT("phase 2: drums join on the next bar (qa)")); }
		if (QAStep == 6 && T >= 118.0) { ++QAStep; Defeat(); }
		if (QAStep == 7 && T >= 128.0) { ++QAStep; Note(TEXT("qa"), TEXT("quit")); FGenericPlatformMisc::RequestExit(false); }
	}
	else if (QAScript == TEXT("defeat") && Mode)
	{
		// one forced defeat 20 s into the boss fight (the stinger, the retry, the boss loop unfiltered)
		static double BossFrom = -1.0;
		if (Cue == ELGCue::Boss && !bBossIntro && BossFrom < 0.0) BossFrom = Now();
		if (QAStep == 0 && BossFrom > 0.0 && Now() - BossFrom >= 20.0) { ++QAStep; Note(TEXT("qa"), TEXT("forced defeat")); Mode->OnArinDefeated(); }
	}
}

void ULGMusicSubsystem::QAState()
{
	if (!TimelineFile) return;
	FString Ps;
	for (const FLGMusicPlayer& P : Players)
	{
		if (!P.bStarted) continue;
		const float Gain = P.Fade.At(Now()) * P.Trim.At(Now()) * P.Duck * P.Hold.At(Now()) * PauseGain.At(Now()) * MusicLevel * Volume;
		Ps += FString::Printf(TEXT("%s{\"c\":\"%s\",\"id\":%d,\"g\":%.4f,\"fade\":%.3f,\"duck\":%.3f,\"lp\":%.0f,\"pos\":%.3f,\"l\":[%.3f,%.3f,%.3f]%s}"), Ps.IsEmpty() ? TEXT("") : TEXT(","),
			CueName(P.Cue), P.Id, Gain, P.Fade.At(Now()), P.Duck, FMath::Min(P.Lp.At(Now()), PauseLp.At(Now())), P.bLoop ? FMath::Fmod(P.Pos(Now()), P.Length) : P.Pos(Now()),
			P.Layer[0].At(Now()), P.Layer[1].At(Now()), P.Layer[2].At(Now()), P.bHeld ? TEXT(",\"held\":1") : (P.Comp && !P.Comp->IsPlaying() ? TEXT(",\"dead\":1") : TEXT("")));
	}
	UWorld* World = GameWorld();
	const ALGCharacter* Arin = World ? Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(World, 0)) : nullptr;
	const ALGGameMode* Mode = World ? World->GetAuthGameMode<ALGGameMode>() : nullptr;
	const ALGChapterDirector* Dir = Mode ? Mode->GetDirector() : nullptr;
	int32 Engaged = 0, Alive = 0;
	if (World && Arin)
		for (TActorIterator<ALGEnemy> It(World); It; ++It)
			if (!It->IsDead() && !It->IsDummy())
			{
				++Alive;
				if (It->GetFoeState() != ELGFoeState::Idle && FVector::Dist2D(It->GetActorLocation(), Arin->GetActorLocation()) <= 1400.f) ++Engaged;
			}
	QAWrite(FString::Printf(TEXT("{\"t\":%.3f,\"ev\":\"state\",\"cue\":\"%s\",\"map\":\"%s\",\"stage\":%d,\"beat\":\"%s\",\"cinema\":%d,\"voice\":%d,\"paused\":%d,\"vol\":%.2f,\"amb\":%.3f,\"engaged\":%d,\"alive\":%d,\"hp\":%.1f,\"fury\":%d,\"trial\":%d,\"bell\":%d,\"phase\":%d,\"p\":[%s]}"),
		Now(), CueName(Cue), World ? *World->GetMapName() : TEXT(""), Mode ? static_cast<int32>(Mode->GetStage()) : -1, Dir ? *Esc(Dir->GetBeatId()) : TEXT(""),
		Dir && Dir->InCutscene() ? 1 : 0, Now() < VoiceUntil ? 1 : 0, bPaused ? 1 : 0, Volume, Ambience, Engaged, Alive,
		Arin && Arin->GetHealth() ? Arin->GetHealth()->GetFraction() * 100.f : -1.f, Arin && Arin->GetCombo() && Arin->GetCombo()->IsFuryActive() ? 1 : 0,
		bTrial ? 1 : 0, bBell ? 1 : 0, BossPhase, *Ps));
	// what else plays: every 2 s on the title and in each world's first 12 s (the menu's sounds, the ambience)
	static double SoundsAt = 0.0;
	static FString LastMap;
	const FString Map = World ? World->GetMapName() : FString();
	static double MapFrom = 0.0;
	if (Map != LastMap) { LastMap = Map; MapFrom = Now(); }
	if (Now() >= SoundsAt && (Cue == ELGCue::Title || Now() - MapFrom < 12.0))
	{
		SoundsAt = Now() + 2.0;
		FString List;
		for (TObjectIterator<UAudioComponent> It; It; ++It)
		{
			const UAudioComponent* AC = *It;
			if (!AC->IsPlaying() || !AC->Sound) continue;
			const FString Tag = AC->ComponentTags.Num() ? AC->ComponentTags[0].ToString() : FString();
			List += FString::Printf(TEXT("%s\"%s%s%s v%.2f\""), List.IsEmpty() ? TEXT("") : TEXT(","), *AC->Sound->GetName(), Tag.IsEmpty() ? TEXT("") : TEXT(":"), *Tag, AC->VolumeMultiplier);
		}
		QAWrite(FString::Printf(TEXT("{\"t\":%.3f,\"ev\":\"sounds\",\"cue\":\"%s\",\"map\":\"%s\",\"playing\":[%s]}"), Now(), CueName(Cue), *Map, *List));
	}
}

void ULGMusicSubsystem::QAStop()
{
	if (QADir.IsEmpty()) return;
	FAudioDevice* Dev = GEngine ? GEngine->GetMainAudioDeviceRaw() : nullptr;
	if (Dev && Submix && TapMusic) Dev->UnregisterSubmixBufferListener(TapMusic.ToSharedRef(), *Submix);
	if (Dev && TapMaster) Dev->UnregisterSubmixBufferListener(TapMaster.ToSharedRef(), Dev->GetMainSubmixObject());
	if (TapMusic)
	{
		QAWrite(FString::Printf(TEXT("{\"t\":%.3f,\"ev\":\"rec-end\",\"music_frames\":%lld,\"master_frames\":%lld,\"music_gaps\":%d,\"master_gaps\":%d}"), Now(), TapMusic->GetFrames(), TapMaster ? TapMaster->GetFrames() : 0ll, TapMusic->GetGaps(), TapMaster ? TapMaster->GetGaps() : 0));
		TapMusic->Close();
	}
	if (TapMaster) TapMaster->Close();
	if (TimelineFile) { TimelineFile->Close(); delete TimelineFile; TimelineFile = nullptr; }
	QADir.Reset();
}
