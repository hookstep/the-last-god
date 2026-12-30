// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGFrameGuard.h"
#include "LastGod.h"
#include "LGCharacter.h"
#include "LGEnemy.h"
#include "Components/SkeletalMeshComponent.h"
#include "EngineUtils.h"
#include "LGGameMode.h"
#include "LGHUD.h"
#include "LGMenu.h"
#include "LGPerf.h"
#include "LGCore/LGFrameBudget.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMemory.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RHI.h"
#include "RHIStats.h"
#include "RenderTimer.h"
#include "UObject/UObjectGlobals.h"
#include "Dom/JsonObject.h"
#include "Engine/StreamableManager.h"
#include "Misc/PackageName.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	TAutoConsoleVariable<int32> CVarGCPolicy(TEXT("lg.GCPolicy"), 1,
		TEXT("1.0.44: 1 holds garbage collection off while a foe is near and runs it at a cut, a menu, the loading card or a calm stretch; 0: the engine's 61 s clock"), ECVF_Default);
	TAutoConsoleVariable<float> CVarGCMaxDefer(TEXT("lg.GCMaxDeferSeconds"), 240.f,
		TEXT("the longest a collection is held off by a fight, from the last one (s)"), ECVF_Default);
	TAutoConsoleVariable<float> CVarGCCalmEvery(TEXT("lg.GCCalmSeconds"), 50.f,
		TEXT("a calm stretch (no foe within 35 m for 2 s) collects when the last collection is this old (s)"), ECVF_Default);
	TAutoConsoleVariable<float> CVarGCHiddenEvery(TEXT("lg.GCHiddenSeconds"), 20.f,
		TEXT("a hidden moment (a cut, a menu, the loading card) collects when the last collection is this old (s)"), ECVF_Default);
	TAutoConsoleVariable<int32> CVarGCMinFreeMB(TEXT("lg.GCDeferMinFreeMB"), 350,
		TEXT("below this much free memory a collection is never held off (MB)"), ECVF_Default);
	TAutoConsoleVariable<float> CVarHitchMs(TEXT("lg.HitchProbeMs"), 50.f,
		TEXT("the hitch probe writes every frame longer than this to Perf-hitches.csv (ms; with the perf log on)"), ECVF_Default);

	TAutoConsoleVariable<int32> CVarFoeShadowMax(TEXT("lg.FoeShadowMax"), 0,
		TEXT("1.0.44: only this many of the nearest regular foes cast a shadow (0 = all; a device profile sets it). Bosses always do"), ECVF_Default);
	TAutoConsoleVariable<int32> CVarFoeNearMax(TEXT("lg.FoeNearMax"), 0,
		TEXT("1.0.50: only this many of the nearest regular foes show the body their tier allows, the others the lighter one of lg.FoeFarLOD (0 = all alike; a device profile sets it). Bosses keep theirs"), ECVF_Default);
	TAutoConsoleVariable<int32> CVarFoeFarLOD(TEXT("lg.FoeFarLOD"), 3,
		TEXT("1.0.50: the lowest LOD of a regular foe beyond the lg.FoeNearMax nearest (the Ashbound bodies: 1 has 27-32k vertices, 2 15-18k, 3 8-9k, 4 4-5k)"), ECVF_Default);

	TAutoConsoleVariable<int32> CVarWarmSet(TEXT("lg.WarmSet"), 1,
		TEXT("1.0.44: load the play-time assets the hitch probe caught loading synchronously mid-fight (Arin's combat montages, the sound buses and the sounds of Audio.json's effects, foley and voice, urn shards, the raiders' axe, the ragdoll clips) in the background from the title screen, and hold them for the session"), ECVF_Default);

	TAutoConsoleVariable<int32> CVarHoldBodies(TEXT("lg.HoldBodies"), 1,
		TEXT("1.0.49: the foes' three bodies stay in memory between fights, and a chapter's own heads and Saska's hood are asked for ahead (0 = as before: read from the disk in the frame they come in)"), ECVF_Default);

	constexpr float FightRadiusCm = 3500.f;

	// "/Game/A/B" -> "/Game/A/B.B", when the package is in the build
	void AddPath(TArray<FSoftObjectPath>& Out, const FString& Package)
	{
		if (FPackageName::DoesPackageExist(Package)) Out.Emplace(Package + TEXT(".") + FPackageName::GetShortName(Package));
	}

	// the warm set (lg.WarmSet).
	TArray<FSoftObjectPath> WarmSetPaths()
	{
		TArray<FSoftObjectPath> Out;
		for (const TCHAR* M : { TEXT("A1"), TEXT("A2"), TEXT("A3"), TEXT("AR"), TEXT("As1"), TEXT("As2"), TEXT("BL"), TEXT("CY"), TEXT("H1"), TEXT("H2"), TEXT("H3"),
			TEXT("L1"), TEXT("L2"), TEXT("L3"), TEXT("L4"), TEXT("L5"), TEXT("RP"), TEXT("SF"), TEXT("SFs"), TEXT("SH"), TEXT("TP"), TEXT("UD"), TEXT("UDs"),
			TEXT("a"), TEXT("b"), TEXT("c"), TEXT("cast"), TEXT("guard"), TEXT("heavy"), TEXT("hit"), TEXT("roar"), TEXT("roll") })
			AddPath(Out, FString::Printf(TEXT("/Game/Characters/Arin/Montages/AM_%s"), M));
		FString Text;
		TSharedPtr<FJsonObject> Root;
		TArray<FString> Buses = { TEXT("Effects"), TEXT("Foley"), TEXT("Interface"), TEXT("Ambience"), TEXT("Voice") };
		if (FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / TEXT("Data/Audio.json"))) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) && Root)
		{
			if (const TSharedPtr<FJsonObject>* B = nullptr; Root->TryGetObjectField(TEXT("buses"), B)) { Buses.Reset(); for (const auto& KV : (*B)->Values) Buses.Add(FString(*KV.Key)); }
			const TSharedPtr<FJsonObject>* Events = nullptr;
			if (Root->TryGetObjectField(TEXT("events"), Events))
				for (const auto& KV : (*Events)->Values)
				{
					const TSharedPtr<FJsonObject> E = KV.Value->AsObject();
					FString Bus;
					// (the places' beds and spot sounds load with their place)
					if (!E || (E->TryGetStringField(TEXT("bus"), Bus) && Bus == TEXT("Ambience"))) continue;
					const TArray<TSharedPtr<FJsonValue>>* Layers = nullptr;
					if (E->TryGetArrayField(TEXT("layers"), Layers))
						for (const TSharedPtr<FJsonValue>& L : *Layers)
						{
							const TArray<TSharedPtr<FJsonValue>>* Takes = nullptr;
							if (L->AsObject() && L->AsObject()->TryGetArrayField(TEXT("takes"), Takes))
								for (const TSharedPtr<FJsonValue>& T : *Takes) AddPath(Out, TEXT("/Game/Audio/Waves/") + T->AsString());
						}
				}
		}
		for (const FString& Bus : Buses)
		{
			AddPath(Out, TEXT("/Game/Audio/Bus/MS_OneShot_") + Bus);
			AddPath(Out, TEXT("/Game/Audio/Bus/MS_Loop_") + Bus);
		}
		for (const TCHAR* W : { TEXT("burst"), TEXT("orb_health"), TEXT("orb_sap"), TEXT("orb_rage"), TEXT("urn_break"), TEXT("checkpoint") })
			AddPath(Out, FString(TEXT("/Game/Audio/Waves/")) + W);
		for (int32 I = 0; I < 6; ++I) AddPath(Out, FString::Printf(TEXT("/Game/Gameplay/SM_UrnShard_%d"), I));
		for (const TCHAR* P : { TEXT("/Game/Weapons/SM_RaiderAxe"), TEXT("/Game/Materials/M_Orb"), TEXT("/Game/VFX/Materials/MD_BloodMark"), TEXT("/Game/Materials/UI/M_LGWarp"),
			TEXT("/Game/Characters/UEFN_Mannequin/Animations/Ragdoll/M_ragdoll_flail_armsFirst"), TEXT("/Game/Characters/UEFN_Mannequin/Animations/Ragdoll/AM_M_ragdoll_getup_stand_B") })
			AddPath(Out, P);
		if (CVarHoldBodies.GetValueOnGameThread() == 0) return Out;
		for (const char* B : LGCore::FrameBudget::HeldBodies)
		{
			const FString N(UTF8_TO_TCHAR(B));
			AddPath(Out, FString::Printf(TEXT("/Game/Characters/V02/%s/SKM_%s"), *N, *N));
			for (const char* M : LGCore::FrameBudget::HeldSlots) AddPath(Out, FString::Printf(TEXT("/Game/Characters/V02/%s/MI_%s_%s"), *N, *N, UTF8_TO_TCHAR(M)));
		}
		for (const char* P : LGCore::FrameBudget::HeldFoeParts) AddPath(Out, UTF8_TO_TCHAR(P));
		// (and the eyes behind their helms, so that the first helmed foe of a fight reads nothing from the disk)
		for (const LGCore::FrameBudget::HelmEyes& H : LGCore::FrameBudget::HelmEyesOf) AddPath(Out, UTF8_TO_TCHAR(H.Mesh));
		return Out;
	}

	FString Names(const TArray<FString>& In, int32 Max)
	{
		FString Out;
		for (int32 I = 0; I < In.Num() && I < Max; ++I) Out += (I ? TEXT("|") : TEXT("")) + In[I].Replace(TEXT(","), TEXT(";"));
		if (In.Num() > Max) Out += FString::Printf(TEXT("|+%d"), In.Num() - Max);
		return Out;
	}
}

void ULGFrameGuardSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<ULGPerfSubsystem>();
	const TCHAR* C = LGLaunch::Line();
	Dir = ULGPerfSubsystem::Dir();
	bProbe = FParse::Param(C, TEXT("devHitchProbe")) || ((PLATFORM_ANDROID || PLATFORM_IOS || FParse::Param(C, TEXT("devPerfTest")))
		&& (FParse::Param(C, TEXT("devPerfLog")) || FPaths::FileExists(FPaths::Combine(Dir, TEXT("PerfLog.on")))));
	// the scheduler runs in every game (it is the fix); the probe only with the perf log on
	bActive = true;
	PreGCHandle = FCoreUObjectDelegates::GetPreGarbageCollectDelegate().AddUObject(this, &ULGFrameGuardSubsystem::OnPreGC);
	PostGCHandle = FCoreUObjectDelegates::GetPostGarbageCollect().AddUObject(this, &ULGFrameGuardSubsystem::OnPostGC);
	if (bProbe)
	{
		SyncLoadHandle = FCoreDelegates::OnSyncLoadPackage.AddUObject(this, &ULGFrameGuardSubsystem::OnSyncLoad);
		WriteLine(TEXT("Perf-hitches.csv"), TEXT("seconds,frame_ms,game_ms,render_ms,gpu_ms,gc_ms,sync_loads,spawns,loaded,spawned"));
		WriteLine(TEXT("Perf-probe.csv"), TEXT("seconds,max_frame_ms,hitches,gc,gc_ms,sync_loads,spawns,mem_used_mb,mem_free_mb"));
		UE_LOG(LogLastGod, Log, TEXT("FrameGuard: hitch probe on (%s)"), *Dir);
	}
}

void ULGFrameGuardSubsystem::Deinitialize()
{
	FCoreUObjectDelegates::GetPreGarbageCollectDelegate().Remove(PreGCHandle);
	FCoreUObjectDelegates::GetPostGarbageCollect().Remove(PostGCHandle);
	if (SyncLoadHandle.IsValid()) FCoreDelegates::OnSyncLoadPackage.Remove(SyncLoadHandle);
	if (UWorld* W = SpawnWorld.Get(); W && SpawnHandle.IsValid()) W->RemoveOnActorSpawnedHandler(SpawnHandle);
	bActive = false;
	Super::Deinitialize();
}

TStatId ULGFrameGuardSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULGFrameGuardSubsystem, STATGROUP_Tickables);
}

void ULGFrameGuardSubsystem::WriteLine(const TCHAR* File, const FString& Line) const
{
	FFileHelper::SaveStringToFile(Line + TEXT("\n"), *FPaths::Combine(Dir, File), FFileHelper::EEncodingOptions::AutoDetect, &IFileManager::Get(), FILEWRITE_Append);
}

void ULGFrameGuardSubsystem::OnPreGC() { GCStart = FPlatformTime::Seconds(); }

void ULGFrameGuardSubsystem::OnPostGC()
{
	if (GCStart <= 0.0) return;
	const double Ms = (FPlatformTime::Seconds() - GCStart) * 1000.0;
	GCStart = 0.0;
	FrameGCMs += Ms;
	SecGCMs += Ms;
	++SecGC;
	++GCCount;
	GCMsMax = FMath::Max(GCMsMax, Ms);
	LastGCClock = Clock;
	static const IConsoleVariable* Between = IConsoleManager::Get().FindConsoleVariable(TEXT("gc.TimeBetweenPurgingPendingKillObjects"));
	EngineDueAt = Clock + (Between ? Between->GetFloat() : 61.1f);
	if (bProbe) WriteLine(TEXT("Perf-gc.txt"), FString::Printf(TEXT("%.1f s: collection %d took %.1f ms (%s)"), Clock, GCCount, Ms, PendingWhy.IsEmpty() ? TEXT("engine clock") : *PendingWhy));
	PendingWhy.Reset();
}

void ULGFrameGuardSubsystem::OnSyncLoad(const FString& Package)
{
	++FrameSyncLoads;
	++SecSyncLoads;
	if (FrameLoadNames.Num() < 16) FrameLoadNames.Add(FPaths::GetBaseFilename(Package));
	FrameLoadLines += FString::Printf(TEXT("%s%.1f %s"), FrameLoadLines.IsEmpty() ? TEXT("") : TEXT("\n"), Clock, *Package);
}

void ULGFrameGuardSubsystem::OnActorSpawned(AActor* Actor)
{
	++FrameSpawns;
	++SecSpawns;
	if (Actor && FrameSpawnNames.Num() < 16) FrameSpawnNames.Add(Actor->GetClass()->GetName());
}

void ULGFrameGuardSubsystem::WatchWorld()
{
	if (!bProbe) return;
	UWorld* W = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	if (W == SpawnWorld.Get()) return;
	if (UWorld* Old = SpawnWorld.Get(); Old && SpawnHandle.IsValid()) Old->RemoveOnActorSpawnedHandler(SpawnHandle);
	SpawnHandle.Reset();
	SpawnWorld = W;
	if (W) SpawnHandle = W->AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateUObject(this, &ULGFrameGuardSubsystem::OnActorSpawned));
}

void ULGFrameGuardSubsystem::HiddenMoment(const UObject* Context, const TCHAR* Why)
{
	const UWorld* W = Context ? Context->GetWorld() : nullptr;
	const UGameInstance* GI = W ? W->GetGameInstance() : nullptr;
	ULGFrameGuardSubsystem* G = GI ? GI->GetSubsystem<ULGFrameGuardSubsystem>() : nullptr;
	if (!G || CVarGCPolicy.GetValueOnGameThread() == 0) return;
	if (G->Clock - G->LastGCClock >= CVarGCHiddenEvery.GetValueOnGameThread()) G->CollectNow(Why);
}

void ULGFrameGuardSubsystem::CollectNow(const TCHAR* Why)
{
	if (!GEngine || !PendingWhy.IsEmpty()) return;
	PendingWhy = Why;
	// (the engine runs it at the start of the next frame's world tick; an incremental purge follows, a few ms a frame)
	GEngine->ForceGarbageCollection(false);
}

void ULGFrameGuardSubsystem::Schedule(double Dt)
{
	if (CVarGCPolicy.GetValueOnGameThread() == 0 || !GEngine) return;
	if ((CheckLeft -= Dt) > 0.0) return;
	const double Step = 0.5;
	CheckLeft = Step;
	UWorld* W = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	const ALGGameMode* Mode = W ? W->GetAuthGameMode<ALGGameMode>() : nullptr;
	if (!Mode) return;
	const APlayerController* PC = W->GetFirstPlayerController();
	const ALGCharacter* Arin = PC ? Cast<ALGCharacter>(PC->GetPawn()) : nullptr;
	const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
	const ULGMenuWidget* Menus = Hud ? Hud->GetMenus() : nullptr;
	// a moment the player does not see: a scene plays (its first half second is a cut), a menu or pause, the loading card
	const bool bHidden = UGameplayStatics::IsGamePaused(W) || (Menus && Menus->IsOpen()) || (Hud && Hud->IsLoadingGateUp()) || Mode->IsMenuBackdrop() || (Arin && Arin->IsCinematic());
	const bool bFight = !bHidden && (Mode->AnyFoeAlive(FightRadiusCm) || ALGGameMode::GreatFightOn(W));
	CalmFor = bHidden || bFight ? 0.0 : CalmFor + Step;
	const FPlatformMemoryStats Mem = FPlatformMemory::GetStats();
	LGCore::FrameBudget::FGCInput In;
	In.bHidden = bHidden;
	In.bWasHidden = bWasHidden;
	In.bFight = bFight;
	In.bMemoryShort = Mem.AvailablePhysical > 0 && Mem.AvailablePhysical < static_cast<uint64>(CVarGCMinFreeMB.GetValueOnGameThread()) * 1024ull * 1024ull;
	In.bPending = !PendingWhy.IsEmpty();
	In.SinceLast = Clock - LastGCClock;
	In.CalmFor = CalmFor;
	In.HiddenEvery = CVarGCHiddenEvery.GetValueOnGameThread();
	In.CalmEvery = CVarGCCalmEvery.GetValueOnGameThread();
	In.MaxDefer = CVarGCMaxDefer.GetValueOnGameThread();
	bWasHidden = bHidden;
	switch (LGCore::FrameBudget::DecideGC(In))
	{
	case LGCore::FrameBudget::EGC::CollectNow: CollectNow(bHidden ? TEXT("hidden moment") : TEXT("calm")); break;
	// (10 s at a time: the engine's clock resumes by itself if this stops being called)
	// (only when the engine's own clock would run it within 10 s: setting it earlier than that would bring it forward)
	case LGCore::FrameBudget::EGC::HoldOff: if (EngineDueAt - Clock < 10.0) { GEngine->SetTimeUntilNextGarbageCollection(10.f); EngineDueAt = Clock + 10.0; } break;
	default: break;
	}
}

// shadow significance. Each regular foe's body is drawn again into the shadow map (17-18 sections each); on a tier with
// a cap only the nearest few do, re-ranked twice a second with 2 m of hysteresis. A foe let go of keeps its own flag
// back the moment the cap is lifted (lg.FoeShadowMax 0). 1.0.50: and body significance (lg.FoeNearMax, lg.FoeFarLOD).
// While a scene plays both caps are lifted: its camera may stand before the one who is farthest from Arin
void ULGFrameGuardSubsystem::FoeRanks(double Dt)
{
	UWorld* W = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	const APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	const APawn* Arin = PC ? PC->GetPawn() : nullptr;
	const ALGCharacter* Hero = Cast<ALGCharacter>(Arin);
	const bool bScene = Hero && Hero->IsCinematic();
	RankCheck -= Dt;
	if (RankCheck > 0.0 && bScene == bSceneRanks) return;
	RankCheck = 0.5;
	bSceneRanks = bScene;
	const int32 MaxShadows = bScene ? 0 : CVarFoeShadowMax.GetValueOnGameThread(), MaxNear = bScene ? 0 : CVarFoeNearMax.GetValueOnGameThread();
	if (!W || (MaxShadows <= 0 && MaxNear <= 0 && ShadowOff.IsEmpty() && Lighter.IsEmpty())) return;
	TArray<USkeletalMeshComponent*> Casters, Bodies;
	std::vector<double> CasterM, BodyM;
	std::vector<bool> Casting, Full;
	for (TActorIterator<ALGEnemy> It(W); It; ++It)
	{
		USkeletalMeshComponent* Body = It->GetMesh();
		if (!Body || It->IsBoss()) continue;
		if (It->IsDead()) { FullBody(Body); continue; } // (he is looked at as he falls)
		const double M = Arin ? FVector::Dist(It->GetActorLocation(), Arin->GetActorLocation()) / 100.0 : 0.0;
		Bodies.Add(Body);
		BodyM.push_back(M);
		Full.push_back(!Lighter.Contains(Body));
		const bool bOff = ShadowOff.Contains(Body);
		if (!bOff && !Body->CastShadow) continue; // (never cast one: left alone)
		Casters.Add(Body);
		CasterM.push_back(M);
		Casting.push_back(!bOff);
	}
	const std::vector<bool> Want = LGCore::FrameBudget::ShadowCasters(CasterM, Casting, MaxShadows, 2.0);
	for (int32 I = 0; I < Casters.Num(); ++I)
	{
		if (Want[I] == Casting[I]) continue;
		Casters[I]->SetCastShadow(Want[I]);
		if (Want[I]) ShadowOff.Remove(Casters[I]); else ShadowOff.Add(Casters[I]);
	}
	const std::vector<bool> Near = LGCore::FrameBudget::ShadowCasters(BodyM, Full, MaxNear, 2.0);
	for (int32 I = 0; I < Bodies.Num(); ++I)
	{
		// (further off the engine's own choice by size is lighter still)
		const bool bOwn = Near[I] || BodyM[I] > (Full[I] ? 20.0 : 22.0);
		if (bOwn != Full[I]) { if (bOwn) FullBody(Bodies[I]); else LighterBody(Bodies[I]); }
	}
	for (auto It = ShadowOff.CreateIterator(); It; ++It) if (!It->IsValid()) It.RemoveCurrent();
	for (auto It = Lighter.CreateIterator(); It; ++It) if (!It->Key.IsValid()) It.RemoveCurrent();
}

// the forced level and not the lowest one: that one is read once more when the body's proxy is made, which then has nothing finer to draw when he is
// near again (it stopped the game on the tablet), and OverrideMinLOD() makes the proxy anew at each change, half a frame on a weak phone. The forced
// level is read at every pose and changes nothing else. No cloth below the first level: it tears there
void ULGFrameGuardSubsystem::LighterBody(USkeletalMeshComponent* Body)
{
	const int32 Lod = FMath::Clamp(FMath::Max(CVarFoeFarLOD.GetValueOnGameThread(), Body->ComputeMinLOD()), 0, FMath::Max(0, Body->GetNumLODs() - 1));
	Lighter.Add(Body, FBodyWas{ Body->GetForcedLOD(), Body->bDisableClothSimulation != 0 });
	Body->SetForcedLOD(Lod + 1);
	if (Lod > 0) Body->bDisableClothSimulation = true;
}

void ULGFrameGuardSubsystem::FullBody(USkeletalMeshComponent* Body)
{
	FBodyWas Was;
	if (!Lighter.RemoveAndCopyValue(Body, Was)) return;
	Body->SetForcedLOD(Was.Forced);
	if (Body->bDisableClothSimulation && !Was.bNoCloth) Body->ForceClothNextUpdateTeleportAndReset();
	Body->bDisableClothSimulation = Was.bNoCloth;
}

void ULGFrameGuardSubsystem::Tick(float DeltaTime)
{
	const double Dt = FApp::GetDeltaTime();
	if (Dt <= 0.0 || Dt > 5.0) return;
	Clock += Dt;
	WatchWorld();
	Schedule(Dt);
	FoeRanks(Dt);
	if (!bWarmAsked && CVarWarmSet.GetValueOnGameThread() != 0)
	{
		// (once per session, from the first world with a player: the title screen; in the background, held for good)
		const UWorld* W = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
		if (W && W->GetFirstPlayerController())
		{
			bWarmAsked = true;
			TArray<FSoftObjectPath> Paths = WarmSetPaths();
			const int32 N = Paths.Num();
			const double T0 = FPlatformTime::Seconds();
			WarmHandle = Streamable.RequestAsyncLoad(MoveTemp(Paths), FStreamableDelegate::CreateWeakLambda(this, [T0, N]()
			{
				UE_LOG(LogLastGod, Log, TEXT("Warm set: %d assets loaded in the background in %.1f s"), N, FPlatformTime::Seconds() - T0);
			}), FStreamableManager::DefaultAsyncLoadPriority, true, false, TEXT("LGWarmSet"));
			UE_LOG(LogLastGod, Log, TEXT("Warm set: %d assets asked for"), N);
		}
	}
	if (!bProbe) return;
	const double Ms = Dt * 1000.0;
	SecMaxMs = FMath::Max(SecMaxMs, Ms);
	SecWindow += Dt;
	// (the frame that just ended began before the last tick: its GC, loads and spawns are the previous window's, which
	// the world tick ran before that tick)
	if (Ms > CVarHitchMs.GetValueOnGameThread())
	{
		++SecHitches;
		WriteLine(TEXT("Perf-hitches.csv"), FString::Printf(TEXT("%.2f,%.1f,%.1f,%.1f,%.1f,%.1f,%d,%d,%s,%s"), Clock, Ms,
			FPlatformTime::ToMilliseconds(GGameThreadTime), FPlatformTime::ToMilliseconds(GRenderThreadTime), FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0)),
			PrevGCMs, PrevSyncLoads, PrevSpawns, *Names(PrevLoadNames, 6), *Names(PrevSpawnNames, 6)));
	}
	if (!FrameLoadLines.IsEmpty()) WriteLine(TEXT("Perf-syncloads.txt"), FrameLoadLines);
	FrameLoadLines.Reset();
	PrevGCMs = FrameGCMs;
	PrevSyncLoads = FrameSyncLoads;
	PrevSpawns = FrameSpawns;
	PrevLoadNames = MoveTemp(FrameLoadNames);
	PrevSpawnNames = MoveTemp(FrameSpawnNames);
	FrameGCMs = 0.0;
	FrameSyncLoads = FrameSpawns = 0;
	FrameLoadNames.Reset();
	FrameSpawnNames.Reset();
	if (SecWindow >= 1.0)
	{
		const FPlatformMemoryStats Mem = FPlatformMemory::GetStats();
		WriteLine(TEXT("Perf-probe.csv"), FString::Printf(TEXT("%.0f,%.1f,%d,%d,%.1f,%d,%d,%.0f,%.0f"), Clock, SecMaxMs, SecHitches, SecGC, SecGCMs, SecSyncLoads, SecSpawns,
			Mem.UsedPhysical / 1048576.0, Mem.AvailablePhysical / 1048576.0));
		SecWindow = SecMaxMs = SecGCMs = 0.0;
		SecGC = SecSyncLoads = SecSpawns = SecHitches = 0;
	}
}
