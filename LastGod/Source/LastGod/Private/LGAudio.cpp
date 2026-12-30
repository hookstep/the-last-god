// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGAudio.h"
#include "LGSave.h"
#include "LastGod.h"
#include "LGAudioTap.h"
#include "LGCore/LGAudioPick.h"

#include "AudioDevice.h"
#include "AudioMixerBlueprintLibrary.h"
#include "Components/AudioComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundSubmix.h"
#include "Sound/SoundWave.h"
#include "SubmixEffects/AudioMixerSubmixEffectDynamicsProcessor.h"
#include "TimerManager.h"

namespace
{
	ULGAudioSubsystem* Sys(const UObject* Context)
	{
		if (ULGAudioSubsystem* S = ULGAudioSubsystem::Get(Context)) return S;
		// (before a world has a game instance: the first one there is)
		if (GEngine)
			for (const FWorldContext& W : GEngine->GetWorldContexts())
				if (W.OwningGameInstance) if (ULGAudioSubsystem* S = W.OwningGameInstance->GetSubsystem<ULGAudioSubsystem>()) return S;
		return nullptr;
	}

	USoundWave* Wave(FName Name)
	{
		static TMap<FName, TWeakObjectPtr<USoundWave>> Cache;
		TWeakObjectPtr<USoundWave>& W = Cache.FindOrAdd(Name);
		if (!W.IsValid())
		{
			const FString S = Name.ToString();
			W = LoadObject<USoundWave>(nullptr, *FString::Printf(TEXT("/Game/Audio/Waves/%s.%s"), *S, *S), nullptr, LOAD_NoWarn | LOAD_Quiet);
		}
		return W.Get();
	}

	FString Esc(const FString& In)
	{
		FString O;
		for (TCHAR C : In)
		{
			if (C == '"' || C == '\\') { O.AppendChar('\\'); O.AppendChar(C); }
			else if (C >= 32) O.AppendChar(C);
		}
		return O;
	}

	float BusVolume(const ULGAudioSubsystem* S, FName Bus)
	{
		if (!S) return 1.f;
		return Bus == TEXT("Voice") ? S->VoiceVolume : S->EffectsVolume;
	}

	// QA runs record flat (no spatialisation): the offscreen non-realtime renderer drops every spatialised source even
	// with its listener placed at the camera (the self-test of the first runs: 2D at 1.5 s heard, the same take at 1 m
	// and 20 m silent). -devAudioQASpatial keeps them spatialised
	bool QAFlat()
	{
		static const bool bFlat = FParse::Param(LGLaunch::Line(), TEXT("deterministicaudio")) && !FParse::Param(LGLaunch::Line(), TEXT("devAudioQASpatial"));
		return bFlat;
	}

	// the flat QA mix keeps the distance: the linear fade the attenuation would give (inside 2.5 m full, 0 at the falloff)
	float QADistanceGain(UObject* Context, const FVector& At, float FalloffCm)
	{
		UWorld* World = Context ? Context->GetWorld() : nullptr;
		APlayerController* PC = World ? UGameplayStatics::GetPlayerController(World, 0) : nullptr;
		if (!PC || FalloffCm <= 0.f) return 1.f;
		FVector L, F, R;
		PC->GetAudioListenerPosition(L, F, R);
		return FMath::Clamp(1.f - (FVector::Dist(L, At) - 250.f) / FalloffCm, 0.f, 1.f);
	}

	UAudioComponent* Make(UObject* Context, USoundBase* Sound, USoundWave* W, float Volume, float Pitch, float FalloffCm)
	{
		if (QAFlat()) FalloffCm = 0.f;
		UWorld* World = Context ? Context->GetWorld() : nullptr;
		if (!World || !Sound || !W || World->GetNetMode() == NM_DedicatedServer) return nullptr;
		UAudioComponent* AC = NewObject<UAudioComponent>(World->GetWorldSettings());
		AC->SetSound(Sound);
		AC->SetVolumeMultiplier(Volume);
		AC->bAllowSpatialization = FalloffCm > 0.f;
		if (FalloffCm > 0.f)
		{
			AC->bOverrideAttenuation = true;
			AC->AttenuationOverrides.bAttenuate = true;
			AC->AttenuationOverrides.bSpatialize = true;
			AC->AttenuationOverrides.AttenuationShapeExtents = FVector(250.f);
			AC->AttenuationOverrides.FalloffDistance = FalloffCm;
		}
		// (QA: the music timeline lists what plays on the title by this tag)
		AC->ComponentTags.Add(W->GetFName());
		AC->SetWaveParameter(TEXT("Wave"), W);
		AC->SetFloatParameter(TEXT("Pitch"), Pitch);
		return AC;
	}

	// one take of one layer, now: the request is logged whether or not it could start
	bool PlayTake(UObject* Context, ULGAudioSubsystem* S, FName EventName, int32 LayerIndex, FName Take, FName Bus, FName Group, int32 Cap,
		const FVector& At, float Volume, float Pitch, float Falloff, const FString& Detail, int32 Seq = -1, USceneComponent* On = nullptr, FName Socket = NAME_None, UAudioComponent** Out = nullptr)
	{
		UWorld* World = Context ? Context->GetWorld() : nullptr;
		if (!World) return false;
		const int32 Voices = S ? S->Voices(Group) : 0;
		const bool bDrop = !LGCore::VoiceCapAllows(Voices, Cap);
		USoundWave* W = Wave(Take);
		UAudioComponent* AC = nullptr;
		if (!bDrop && S)
		{
			S->EnsureLimiter(Context);
			AC = Make(Context, S->Source(Bus, false), W, Volume * BusVolume(S, Bus) * (QAFlat() ? QADistanceGain(Context, At, Falloff) : 1.f), Pitch, Falloff);
			if (AC)
			{
				AC->bAutoDestroy = true;
				// (an interface sound plays through the pause it may have opened)
				AC->bIsUISound = Bus == TEXT("Interface");
				// (on a body it goes with the body: EventOn)
				if (On) AC->SetupAttachment(On, Socket);
				else AC->SetWorldLocation(At);
				AC->RegisterComponentWithWorld(World);
				AC->Play();
				// (and stopped once its take has played, whatever the source does: a voice is never held by a finished sound)
				if (W && W->GetDuration() > 0.f && W->GetDuration() < 30.f) AC->StopDelayed(W->GetDuration() / FMath::Pow(2.f, Pitch / 12.f) + 0.25f);
				S->Track(Group, AC);
			}
		}
		FVector Lis = FVector::ZeroVector;
		if (S && S->IsQA())
			if (APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0)) { FVector F, R; PC->GetAudioListenerPosition(Lis, F, R); }
		if (S && S->IsQA())
			S->WriteRequest(FString::Printf(TEXT("{\"t\":%.4f,\"f\":%llu,\"ac\":%.6f,\"lis\":[%.0f,%.0f,%.0f],\"ev\":\"%s\",\"layer\":%d,\"take\":\"%s\",\"pitch\":%.4f,\"vol\":%.4f,\"dur\":%.3f,\"bus\":\"%s\",\"group\":\"%s\",\"voices\":%d,\"dropped\":%d,\"started\":%d,\"missing\":%d,\"seq\":%d,\"x\":%.0f,\"y\":%.0f,\"z\":%.0f,\"map\":\"%s\",\"detail\":\"%s\"}"),
				S->GameNow(), static_cast<unsigned long long>(GFrameCounter), S->AudioClock(Context), Lis.X, Lis.Y, Lis.Z, *Esc(EventName.ToString()), LayerIndex, *Take.ToString(), Pitch, Volume * BusVolume(S, Bus), W ? W->GetDuration() : -1.f,
				*Bus.ToString(), *Group.ToString(), Voices, bDrop ? 1 : 0, AC ? 1 : 0, W ? 0 : 1, Seq, At.X, At.Y, At.Z, *World->GetMapName(), *Esc(Detail)));
		if (Out) *Out = AC;
		return AC != nullptr;
	}
}

namespace LGAudio
{
	void Play(UObject* Context, const FVector& At, std::initializer_list<const TCHAR*> Waves, float Volume, float Jitter)
	{
		if (Waves.size() == 0 || !Context) return;
		ULGAudioSubsystem* S = Sys(Context);
		FString Family;
		for (const TCHAR* W : Waves) Family += FString(W) + TEXT("|");
		const int32 I = S ? S->PickTake(Family, static_cast<int32>(Waves.size())) : FMath::RandRange(0, static_cast<int32>(Waves.size()) - 1);
		const FName Pick(*(Waves.begin() + FMath::Clamp(I, 0, static_cast<int32>(Waves.size()) - 1)));
		const FName Name(*(FString(TEXT("wave:")) + *Waves.begin()));
		PlayTake(Context, S, Name, 0, Pick, TEXT("Effects"), TEXT("wave"), 0, At, Volume, LGCore::PitchJitter(Jitter, FMath::FRand()), 3500.f, FString());
	}

	UAudioComponent* Loop(UObject* Context, USceneComponent* AttachTo, const TCHAR* WaveName, float Volume, float FalloffCm, const TCHAR* Bus)
	{
		ULGAudioSubsystem* S = Sys(Context);
		const FName B = Bus ? FName(Bus) : FName(TEXT("Effects"));
		if (S) S->EnsureLimiter(Context);
		const float QAGain = QAFlat() && AttachTo ? QADistanceGain(Context, AttachTo->GetComponentLocation(), FalloffCm) : 1.f;
		UAudioComponent* AC = Make(Context, S ? S->Source(B, true) : nullptr, Wave(WaveName), Volume * BusVolume(S, B) * QAGain, 0.f, AttachTo ? FalloffCm : 0.f);
		if (!AC) return nullptr;
		if (AttachTo) AC->SetupAttachment(AttachTo);
		AC->RegisterComponentWithWorld(Context->GetWorld());
		AC->Play(FMath::FRandRange(0.f, 3.f));
		if (S && S->IsQA())
			S->WriteRequest(FString::Printf(TEXT("{\"t\":%.4f,\"f\":%llu,\"ac\":%.6f,\"ev\":\"loop:%s\",\"layer\":0,\"take\":\"%s\",\"pitch\":0,\"vol\":%.4f,\"bus\":\"%s\",\"group\":\"loop\",\"voices\":0,\"dropped\":0,\"started\":1,\"missing\":0,\"loop\":1,\"map\":\"%s\"}"),
				S->GameNow(), static_cast<unsigned long long>(GFrameCounter), S->AudioClock(Context), WaveName, WaveName, Volume, *B.ToString(), *Context->GetWorld()->GetMapName()));
		return AC;
	}

	bool Event(UObject* Context, FName Name, const FVector& At, float Volume, const FString& Detail)
	{
		ULGAudioSubsystem* S = Sys(Context);
		const ULGAudioSubsystem::FEvent* E = S ? S->FindEvent(Name) : nullptr;
		if (!E || !Context || !Context->GetWorld())
		{
			if (S && S->IsQA()) S->WriteRequest(FString::Printf(TEXT("{\"t\":%.4f,\"f\":%llu,\"ev\":\"%s\",\"unknown\":1}"), S->GameNow(), static_cast<unsigned long long>(GFrameCounter), *Name.ToString()));
			return false;
		}
		bool bAny = false;
		for (int32 L = 0; L < E->Layers.Num(); ++L)
		{
			const ULGAudioSubsystem::FLayer& Layer = E->Layers[L];
			if (Layer.Takes.Num() == 0) continue;
			const int32 Seq = S->NextSeq();
			const int32 I = S->PickTake(Name.ToString() + FString::Printf(TEXT("#%d"), L), Layer.Takes.Num());
			const FName Take = Layer.Takes[FMath::Clamp(I, 0, Layer.Takes.Num() - 1)];
			const float Pitch = LGCore::PitchJitter(Layer.Jitter, FMath::FRand()) * FMath::Pow(2.f, Layer.Semitones / 12.f);
			const float Vol = Layer.Volume * Volume;
			const FName Bus = E->Bus, Group = E->Group;
			const int32 Cap = E->Cap;
			const float Falloff = E->Falloff;
			if (Layer.Delay > 0.f)
			{
				// (the layer's own moment: a world timer, gone with the world)
				TWeakObjectPtr<UObject> Weak(Context);
				FTimerHandle H;
				Context->GetWorld()->GetTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(Context, [Weak, Name, L, Take, Bus, Group, Cap, At, Vol, Pitch, Falloff, Detail, Seq]()
				{
					if (UObject* C = Weak.Get()) PlayTake(C, Sys(C), Name, L, Take, Bus, Group, Cap, At, Vol, Pitch, Falloff, Detail, Seq);
				}), Layer.Delay, false);
				bAny = true;
			}
			else bAny |= PlayTake(Context, S, Name, L, Take, Bus, Group, Cap, At, Vol, Pitch, Falloff, Detail, Seq);
		}
		return bAny;
	}

	UAudioComponent* EventOn(UObject* Context, FName Name, USceneComponent* On, FName Socket, float Volume, const FString& Detail)
	{
		ULGAudioSubsystem* S = Sys(Context);
		const ULGAudioSubsystem::FEvent* E = S ? S->FindEvent(Name) : nullptr;
		if (!E || !On || E->Layers.Num() == 0 || E->Layers[0].Takes.Num() == 0) { Event(Context, Name, On ? On->GetComponentLocation() : FVector::ZeroVector, Volume, Detail); return nullptr; }
		const ULGAudioSubsystem::FLayer& Layer = E->Layers[0];
		const int32 Seq = S->NextSeq(), I = S->PickTake(Name.ToString() + TEXT("#0"), Layer.Takes.Num());
		const FName Bus = E->Bus, Group = E->Group, Take = Layer.Takes[FMath::Clamp(I, 0, Layer.Takes.Num() - 1)];
		UAudioComponent* AC = nullptr;
		PlayTake(Context, S, Name, 0, Take, Bus, Group, E->Cap, On->GetSocketLocation(Socket), Layer.Volume * Volume, LGCore::PitchJitter(Layer.Jitter, FMath::FRand()), E->Falloff, Detail, Seq, On, Socket, &AC);
		return AC;
	}

	UAudioComponent* EventLoop(UObject* Context, FName Name, USceneComponent* AttachTo, float Volume)
	{
		ULGAudioSubsystem* S = Sys(Context);
		const ULGAudioSubsystem::FEvent* E = S ? S->FindEvent(Name) : nullptr;
		if (!E || E->Layers.Num() == 0 || E->Layers[0].Takes.Num() == 0) return nullptr;
		const FString W = E->Layers[0].Takes[0].ToString();
		UAudioComponent* AC = Loop(Context, AttachTo, *W, E->Layers[0].Volume * Volume, AttachTo ? E->Falloff : 0.f, *E->Bus.ToString());
		if (AC && S->IsQA())
			S->WriteRequest(FString::Printf(TEXT("{\"t\":%.4f,\"f\":%llu,\"ev\":\"%s\",\"loop_start\":1,\"take\":\"%s\"}"), S->GameNow(), static_cast<unsigned long long>(GFrameCounter), *Name.ToString(), *W));
		return AC;
	}

	void StopLoop(UAudioComponent*& L, float FadeSeconds)
	{
		if (!L) return;
		if (IsValid(L))
		{
			L->bAutoDestroy = true;
			L->FadeOut(FadeSeconds, 0.f);
			if (ULGAudioSubsystem* S = Sys(L); S && S->IsQA())
				S->WriteRequest(FString::Printf(TEXT("{\"t\":%.4f,\"f\":%llu,\"ev\":\"loop_stop\",\"take\":\"%s\"}"), S->GameNow(), static_cast<unsigned long long>(GFrameCounter), L->ComponentTags.Num() ? *L->ComponentTags[0].ToString() : TEXT("")));
		}
		L = nullptr;
	}

	void StopLoop(TObjectPtr<UAudioComponent>& L, float FadeSeconds)
	{
		UAudioComponent* P = L.Get();
		StopLoop(P, FadeSeconds);
		L = nullptr;
	}

	bool HasEvent(FName Name)
	{
		const ULGAudioSubsystem* S = Sys(nullptr);
		return S && S->FindEvent(Name);
	}

	void Cause(const UObject* Context, const FString& What, const FVector& At, const FString& Detail)
	{
		ULGAudioSubsystem* S = Sys(Context);
		if (!S || !S->IsQA()) return;
		const UWorld* World = Context ? Context->GetWorld() : nullptr;
		S->WriteCause(FString::Printf(TEXT("{\"t\":%.4f,\"f\":%llu,\"ac\":%.6f,\"cause\":\"%s\",\"x\":%.0f,\"y\":%.0f,\"z\":%.0f,\"map\":\"%s\",\"detail\":\"%s\"}"),
			S->GameNow(), static_cast<unsigned long long>(GFrameCounter), S->AudioClock(Context), *Esc(What), At.X, At.Y, At.Z, World ? *World->GetMapName() : TEXT(""), *Esc(Detail)));
	}

	bool QAOn()
	{
		const ULGAudioSubsystem* S = Sys(nullptr);
		return S && S->IsQA();
	}

	void SetVolumes(float Effects, float Voice)
	{
		if (ULGAudioSubsystem* S = Sys(nullptr))
		{
			S->EffectsVolume = FMath::Clamp(Effects, 0.f, 1.f);
			S->VoiceVolume = FMath::Clamp(Voice, 0.f, 1.f);
		}
	}

	float MixGain()
	{
		IConsoleVariable* GainVar = IConsoleManager::Get().FindConsoleVariable(TEXT("lg.MixGainDb"));
		float GainDb = GainVar ? GainVar->GetFloat() : 15.f;
		FParse::Value(LGLaunch::Line(), TEXT("devMixGainDb="), GainDb);
		return FMath::Pow(10.f, GainDb / 20.f);
	}

	float VoiceVolume()
	{
		const ULGAudioSubsystem* S = Sys(nullptr);
		return S ? S->VoiceVolume : 1.f;
	}
}

// ---- the subsystem ----
ULGAudioSubsystem* ULGAudioSubsystem::Get(const UObject* Context)
{
	const UWorld* W = Context ? Context->GetWorld() : nullptr;
	const UGameInstance* GI = W ? W->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<ULGAudioSubsystem>() : nullptr;
}

void ULGAudioSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	LoadEvents();
#if !UE_BUILD_SHIPPING // store builds carry no test writers (Tools/shipping_strip_gate.py)
	if (FParse::Value(LGLaunch::Line(), TEXT("devAudioQA="), QADir) && !QADir.IsEmpty()) QAStart();
#endif
}

void ULGAudioSubsystem::Deinitialize()
{
	QAStop();
	Super::Deinitialize();
}

TStatId ULGAudioSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULGAudioSubsystem, STATGROUP_Tickables);
}

ETickableTickType ULGAudioSubsystem::GetTickableTickType() const
{
	return IsTemplate() ? ETickableTickType::Never : ETickableTickType::Always;
}

void ULGAudioSubsystem::LoadEvents()
{
	FString Text;
	const FString File = FPaths::ProjectContentDir() / TEXT("Data/Audio.json");
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		UE_LOG(LogLastGod, Warning, TEXT("LGAudio: %s missing or unreadable: only the plain wave calls play"), *File);
		return;
	}
	const TSharedPtr<FJsonObject>* Evs = nullptr;
	if (!Root->TryGetObjectField(TEXT("events"), Evs)) return;
	for (const TPair<FString, TSharedPtr<FJsonValue>> It : (*Evs)->Values)
	{
		const TSharedPtr<FJsonObject> O = It.Value->AsObject();
		if (!O) continue;
		FEvent E;
		FString S;
		if (O->TryGetStringField(TEXT("bus"), S)) E.Bus = FName(*S);
		if (O->TryGetStringField(TEXT("group"), S)) E.Group = FName(*S);
		O->TryGetNumberField(TEXT("cap"), E.Cap);
		double F = 3500.0;
		if (O->TryGetNumberField(TEXT("falloff"), F)) E.Falloff = static_cast<float>(F);
		const TArray<TSharedPtr<FJsonValue>>* Ls = nullptr;
		if (O->TryGetArrayField(TEXT("layers"), Ls))
			for (const TSharedPtr<FJsonValue>& LV : *Ls)
			{
				const TSharedPtr<FJsonObject> LO = LV->AsObject();
				if (!LO) continue;
				FLayer L;
				double D;
				if (LO->TryGetNumberField(TEXT("vol"), D)) L.Volume = static_cast<float>(D);
				if (LO->TryGetNumberField(TEXT("jitter"), D)) L.Jitter = static_cast<float>(D);
				if (LO->TryGetNumberField(TEXT("delay"), D)) L.Delay = static_cast<float>(D);
				if (LO->TryGetNumberField(TEXT("pitch"), D)) L.Semitones = static_cast<float>(D);
				const TArray<TSharedPtr<FJsonValue>>* Ts = nullptr;
				if (LO->TryGetArrayField(TEXT("takes"), Ts))
					for (const TSharedPtr<FJsonValue>& T : *Ts) L.Takes.Add(FName(*T->AsString()));
				E.Layers.Add(MoveTemp(L));
			}
		Events.Add(FName(*It.Key), MoveTemp(E));
	}
	UE_LOG(LogLastGod, Log, TEXT("LGAudio: %d sound events from %s"), Events.Num(), *File);
}

int32 ULGAudioSubsystem::PickTake(const FString& Family, int32 Takes)
{
	LGCore::TakePicker P;
	P.Last = LastTake.FindRef(Family, -1);
	const int32 I = P.Pick(Takes, FMath::FRand());
	LastTake.Add(Family, I);
	return I;
}

int32 ULGAudioSubsystem::Voices(FName Group)
{
	TArray<TWeakObjectPtr<UAudioComponent>>* List = Playing.Find(Group);
	if (!List) return 0;
	List->RemoveAll([](const TWeakObjectPtr<UAudioComponent>& A) { return !A.IsValid() || !A->IsPlaying(); });
	return List->Num();
}

void ULGAudioSubsystem::Track(FName Group, UAudioComponent* AC)
{
	Playing.FindOrAdd(Group).Add(AC);
}

USoundBase* ULGAudioSubsystem::Source(FName Bus, bool bLoop)
{
	const FString Key = FString::Printf(TEXT("%s_%s"), bLoop ? TEXT("MS_Loop") : TEXT("MS_OneShot"), *Bus.ToString());
	TWeakObjectPtr<USoundBase>& S = Sources.FindOrAdd(Key);
	if (!S.IsValid())
	{
		S = LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/Audio/Bus/%s.%s"), *Key, *Key), nullptr, LOAD_NoWarn | LOAD_Quiet);
		// (before the round 14 buses are built: the plain sources, straight to the main mix)
		if (!S.IsValid())
			S = LoadObject<USoundBase>(nullptr, bLoop ? TEXT("/Game/Audio/MS_Loop.MS_Loop") : TEXT("/Game/Audio/MS_OneShot.MS_OneShot"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	return S.Get();
}

void ULGAudioSubsystem::EnsureLimiter(UObject* Context)
{
	if (bLimiterOn || !Context || !Context->GetWorld()) return;
	bLimiterOn = true;
	EffectsSubmix = LoadObject<USoundSubmix>(nullptr, TEXT("/Game/Audio/Bus/SM_Effects.SM_Effects"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!EffectsSubmix) return;
	// the -1 dBFS brickwall (3 ms look-ahead) is SMFX_Limiter on the submix ASSETS: SM_Effects' chain and SM_Main's,
	// the project's main submix (DefaultEngine.ini AudioSettings). The round 17 runtime AddSubmixEffect never processed: the
	// submix re-init on registration resets its effect chains to the asset's. QA: -devLimiterDb=<dB> moves the ceiling.
	float Ceiling = 0.f;
	if (USubmixEffectDynamicsProcessorPreset* P = LoadObject<USubmixEffectDynamicsProcessorPreset>(nullptr, TEXT("/Game/Audio/Bus/SMFX_Limiter.SMFX_Limiter"), nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		Limiter = P;
		FSubmixEffectDynamicsProcessorSettings Set = P->Settings;
		const TCHAR* Cmd = LGLaunch::Line();
		bool bQA = FParse::Value(Cmd, TEXT("devLimiterDb="), Set.ThresholdDb);
		bQA |= FParse::Value(Cmd, TEXT("devLimiterAttack="), Set.AttackTimeMsec);
		bQA |= FParse::Value(Cmd, TEXT("devLimiterLook="), Set.LookAheadMsec);
		bQA |= FParse::Value(Cmd, TEXT("devLimiterRelease="), Set.ReleaseTimeMsec);
		int32 Analog = -1;
		if (FParse::Value(Cmd, TEXT("devLimiterAnalog="), Analog)) { Set.bAnalogMode = Analog != 0; bQA = true; }
		if (bQA) P->SetSettings(Set);
		Ceiling = Set.ThresholdDb;
		UE_LOG(LogLastGod, Log, TEXT("LGAudio: limiter attack %.2f ms, look-ahead %.1f ms, release %.0f ms, analog %d"), Set.AttackTimeMsec, Set.LookAheadMsec, Set.ReleaseTimeMsec, Set.bAnalogMode ? 1 : 0);
	}
	// the whole mix measured -26.8 LUFS integrated (peaks -5 dBFS), far under a phone game's ~-16; a submix's own
	// volume cannot go over 0 dB, so the device's transient primary volume carries the gain (lg.MixGainDb, applied per
	// source, so ahead of the limiters)
	static IConsoleVariable* GainVar = IConsoleManager::Get().RegisterConsoleVariable(TEXT("lg.MixGainDb"), 15.f, TEXT("Round 24: dB on the whole mix ahead of SM_Main (limiter at -6, brickwall at -1.5 dBFS). Title, New Game and Chapter I with the gain kept across map loads: +20 read -11.5 LUFS, +17.5 -12.4, +14 -14.7; +15 sits at about -14 LUFS"), ECVF_Default);
	float GainDb = GainVar->GetFloat();
	FParse::Value(LGLaunch::Line(), TEXT("devMixGainDb="), GainDb);
	// (times Settings > Volume: LGSave's ApplySettings sets the same product)
	float Slider = 1.f;
	if (const UGameInstance* GI = Context->GetWorld()->GetGameInstance())
		if (const ULGSaveSubsystem* Saves = GI->GetSubsystem<ULGSaveSubsystem>()) if (Saves->GetSettings()) Slider = FMath::Clamp(Saves->GetSettings()->Volume, 0.f, 1.f);
	if (FAudioDevice* D = Context->GetWorld()->GetAudioDeviceRaw()) D->SetTransientPrimaryVolume(FMath::Pow(10.f, GainDb / 20.f) * Slider);
	UE_LOG(LogLastGod, Log, TEXT("LGAudio: limiter %s at %.1f dBFS (SM_Effects, SM_Main), mix gain %+.1f dB"), Limiter ? TEXT("on") : TEXT("MISSING"), Ceiling, GainDb);
}

// ---- QA ----
double ULGAudioSubsystem::GameNow() const
{
	return T0 < 0.0 ? 0.0 : FApp::GetCurrentTime() - T0;
}

double ULGAudioSubsystem::AudioClock(const UObject* Context) const
{
	FAudioDevice* Dev = GEngine ? GEngine->GetMainAudioDeviceRaw() : nullptr;
	return Dev ? Dev->GetAudioClock() : -1.0;
}

void ULGAudioSubsystem::QAStart()
{
	// the run is offscreen: never focused, and the engine would multiply every sound by the unfocused volume (0)
	FApp::SetUnfocusedVolumeMultiplier(1.f);
	IFileManager::Get().MakeDirectory(*QADir, true);
#if !UE_BUILD_SHIPPING // store builds carry no test writers (Tools/shipping_strip_gate.py)
	Requests = IFileManager::Get().CreateFileWriter(*FPaths::Combine(QADir, TEXT("audio-events.jsonl")));
#endif
#if !UE_BUILD_SHIPPING // store builds carry no test writers (Tools/shipping_strip_gate.py)
	Causes = IFileManager::Get().CreateFileWriter(*FPaths::Combine(QADir, TEXT("gameplay-events.jsonl")));
#endif
	TapSfx = MakeShared<FLGAudioTap, ESPMode::ThreadSafe>(FPaths::Combine(QADir, TEXT("sfx.wav")), TEXT("LGAudioTapSfx"));
	TapMaster = MakeShared<FLGAudioTap, ESPMode::ThreadSafe>(FPaths::Combine(QADir, TEXT("mix.wav")), TEXT("LGAudioTapMaster"));
	T0 = FApp::GetCurrentTime();
	UE_LOG(LogLastGod, Log, TEXT("LGAudio QA: logging and recording to %s (%d events)"), *QADir, Events.Num());
}

void ULGAudioSubsystem::Write(FArchive* File, const FString& Line)
{
	if (!File) return;
	FTCHARToUTF8 U(*(Line + TEXT("\n")));
	File->Serialize((void*)U.Get(), U.Length());
}

void ULGAudioSubsystem::WriteRequest(const FString& Line) { Write(Requests, Line); }
void ULGAudioSubsystem::WriteCause(const FString& Line) { Write(Causes, Line); }

void ULGAudioSubsystem::Tick(float DeltaTime)
{
	if (!IsQA()) return;
	if (T0 < 0.0) T0 = FApp::GetCurrentTime();
	FAudioDevice* Dev = GEngine ? GEngine->GetMainAudioDeviceRaw() : nullptr;
	if (!bTapped && Dev)
	{
		if (!EffectsSubmix) EffectsSubmix = LoadObject<USoundSubmix>(nullptr, TEXT("/Game/Audio/Bus/SM_Effects.SM_Effects"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		bTapped = true;
		if (EffectsSubmix) Dev->RegisterSubmixBufferListener(TapSfx.ToSharedRef(), *EffectsSubmix);
		Dev->RegisterSubmixBufferListener(TapMaster.ToSharedRef(), Dev->GetMainSubmixObject());
		Write(Requests, FString::Printf(TEXT("{\"t\":%.4f,\"f\":%llu,\"ev\":\"qa\",\"detail\":\"taps on %s and the main submix, deterministic audio %d\"}"), GameNow(), static_cast<unsigned long long>(GFrameCounter),
			EffectsSubmix ? *EffectsSubmix->GetName() : TEXT("(no SM_Effects)"), FParse::Param(LGLaunch::Line(), TEXT("deterministicaudio")) ? 1 : 0));
	}
	if (TapSfx) TapSfx->Drain();
	if (TapMaster) TapMaster->Drain();
	// an offscreen run draws no viewport, and the viewport is where the engine moves the audio listener: the device's
	// listener stays where it started and every spatialised sound is silent (the first QA runs). In a QA run the listener
	// follows the player's camera here, as GameViewportClient::Draw does in a windowed game
	if (Dev && GEngine)
		for (const FWorldContext& W : GEngine->GetWorldContexts())
			if (UWorld* World = W.World(); World && World->IsGameWorld())
				if (APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0))
				{
					FVector L, F, R;
					PC->GetAudioListenerPosition(L, F, R);
					FTransform Was;
					const bool bHad = Dev->GetListenerTransform(0, Was);
					if (!bListenerNoted)
					{
						bListenerNoted = true;
						Write(Requests, FString::Printf(TEXT("{\"t\":%.4f,\"ev\":\"qa\",\"detail\":\"device listener %s at %s, camera at %s: the QA run moves it\"}"), GameNow(),
							bHad ? TEXT("set") : TEXT("unset"), *Was.GetLocation().ToString(), *L.ToString()));
					}
					Dev->SetListener(World, 0, FTransform(FRotationMatrix::MakeFromXY(F, R).Rotator(), L), DeltaTime);
					break;
				}
	// a self-test once the first world plays: the same take 2D-near, at the listener and 20 m off, so the checker can tell a
	// routing fault from a spatial one
	if (!bSelfTested && GameNow() > 1.5 && GEngine)
		for (const FWorldContext& W : GEngine->GetWorldContexts())
			if (UWorld* World = W.World(); World && World->IsGameWorld())
				if (APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0))
				{
					bSelfTested = true;
					FVector L, F, R;
					PC->GetAudioListenerPosition(L, F, R);
					LGAudio::Cause(World, TEXT("qa.selftest"), L);
					// t+0: 2D on the effects bus; +0.7 s: the same at 1 m, spatialised; +1.4 s: at 20 m; +2.1 s: through the plain MS_OneShot, 2D
					ULGAudioSubsystem* Self = this;
					auto Test = [Self, World, L, F](int32 K)
					{
						const FVector At = L + F * (K == 2 ? 2000.f : 100.f);
						USoundBase* Src = K == 3 ? LoadObject<USoundBase>(nullptr, TEXT("/Game/Audio/MS_OneShot.MS_OneShot")) : Self->Source(TEXT("Effects"), false);
						if (UAudioComponent* AC = Make(World->GetWorldSettings(), Src, Wave(TEXT("impact_flesh_0")), 1.f, 0.f, K == 1 || K == 2 ? 3500.f : 0.f))
						{
							AC->bAutoDestroy = true;
							AC->SetWorldLocation(At);
							AC->RegisterComponentWithWorld(World);
							AC->Play();
						}
						Self->WriteRequest(FString::Printf(TEXT("{\"t\":%.4f,\"f\":%llu,\"ac\":%.6f,\"ev\":\"selftest\",\"layer\":0,\"take\":\"impact_flesh_0\",\"pitch\":0,\"vol\":1,\"bus\":\"%s\",\"started\":1,\"detail\":\"%s\"}"),
							Self->GameNow(), static_cast<unsigned long long>(GFrameCounter), Self->AudioClock(World), K == 3 ? TEXT("Main") : TEXT("Effects"),
							K == 0 ? TEXT("2D") : K == 1 ? TEXT("1 m") : K == 2 ? TEXT("20 m") : TEXT("plain source 2D")));
					};
					Test(0);
					for (int32 K = 1; K <= 3; ++K)
					{
						FTimerHandle H;
						World->GetTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(World, [Test, K]() { Test(K); }), 0.7f * K, false);
					}
					break;
				}
	if (!bClockNoted && TapMaster && TapMaster->GetRate() > 0)
	{
		bClockNoted = true;
		Write(Requests, FString::Printf(TEXT("{\"t\":%.4f,\"f\":%llu,\"ev\":\"rec\",\"sfx_clock0\":%.6f,\"master_clock0\":%.6f,\"rate\":%d}"), GameNow(), static_cast<unsigned long long>(GFrameCounter),
			TapSfx && TapSfx->GetRate() > 0 ? TapSfx->GetClock0() : -1.0, TapMaster->GetClock0(), TapMaster->GetRate()));
	}
	// (the sfx tap may start later than the master one: its submix has no buffers until a sound plays on it)
	static bool bSfxNoted = false;
	if (!bSfxNoted && TapSfx && TapSfx->GetRate() > 0)
	{
		bSfxNoted = true;
		Write(Requests, FString::Printf(TEXT("{\"t\":%.4f,\"f\":%llu,\"ev\":\"rec_sfx\",\"sfx_clock0\":%.6f,\"rate\":%d}"), GameNow(), static_cast<unsigned long long>(GFrameCounter), TapSfx->GetClock0(), TapSfx->GetRate()));
	}
}

void ULGAudioSubsystem::QAStop()
{
	if (QADir.IsEmpty()) return;
	FAudioDevice* Dev = GEngine ? GEngine->GetMainAudioDeviceRaw() : nullptr;
	if (Dev && bTapped)
	{
		if (EffectsSubmix && TapSfx) Dev->UnregisterSubmixBufferListener(TapSfx.ToSharedRef(), *EffectsSubmix);
		if (TapMaster) Dev->UnregisterSubmixBufferListener(TapMaster.ToSharedRef(), Dev->GetMainSubmixObject());
	}
	Write(Requests, FString::Printf(TEXT("{\"t\":%.4f,\"ev\":\"rec_end\",\"sfx_frames\":%lld,\"master_frames\":%lld,\"sfx_gaps\":%d,\"master_gaps\":%d}"), GameNow(),
		TapSfx ? TapSfx->GetFrames() : 0ll, TapMaster ? TapMaster->GetFrames() : 0ll, TapSfx ? TapSfx->GetGaps() : 0, TapMaster ? TapMaster->GetGaps() : 0));
	if (TapSfx) TapSfx->Close();
	if (TapMaster) TapMaster->Close();
	for (FArchive** F : { &Requests, &Causes })
		if (*F) { (*F)->Close(); delete *F; *F = nullptr; }
	QADir.Reset();
}
