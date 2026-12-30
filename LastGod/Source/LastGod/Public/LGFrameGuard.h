// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#pragma once

// frame guard: the frame-time budget's watchdog and its first fixes.
//
// 1. Hitch probe (with the perf log on: PerfLog.on, -devPerfLog or -devHitchProbe). A Shipping build has no stats and no
//    trace, so every frame over lg.HitchProbeMs is written to Perf-hitches.csv with what happened inside it: garbage
//    collection (its time), packages loaded synchronously on the game thread (their names), actors spawned (their
//    classes), and the last game/render/GPU times. Perf-probe.csv adds a per-second line (GC, sync loads, spawns, memory).
// 2. GC scheduler (lg.GCPolicy). The engine collects garbage every 61 s whatever the player is doing, and the mark phase
//    is one long game-thread frame. With the policy on, a collection is held off while a living foe is near (rolled
//    forward in 10 s steps, never past lg.GCMaxDeferSeconds since the last one, never while free memory is short) and is
//    run instead at a moment nobody sees: a cutscene's cut, a menu or pause, the loading card, or a calm stretch with no
//    foe near.
//
// Everything is behind cvars, so a store build can be measured with and without it from the bench trigger file.

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"
#include "Engine/StreamableManager.h"
#include "LGFrameGuard.generated.h"

UCLASS()
class LASTGOD_API ULGFrameGuardSubsystem : public UGameInstanceSubsystem, public FTickableGameObject
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override { return bActive; }
	virtual ETickableTickType GetTickableTickType() const override { return ETickableTickType::Conditional; }
	virtual bool IsTickableWhenPaused() const override { return true; }

	// a moment the player cannot see a one-frame stall (a cut, a menu, a loading card): the scheduler may collect now
	static void HiddenMoment(const UObject* Context, const TCHAR* Why);

	// counters since start (tests and the bench summary)
	int32 GetGCCount() const { return GCCount; }
	double GetGCMsMax() const { return GCMsMax; }

private:
	void OnPreGC();
	void OnPostGC();
	void OnSyncLoad(const FString& Package);
	void OnActorSpawned(AActor* Actor);
	void WatchWorld();
	void Schedule(double Dt);
	void FoeRanks(double Dt);
	void LighterBody(class USkeletalMeshComponent* Body);
	void FullBody(class USkeletalMeshComponent* Body);
	void CollectNow(const TCHAR* Why);
	void WriteLine(const TCHAR* File, const FString& Line) const;

	bool bActive = false;
	bool bProbe = false;
	FString Dir;

	// this frame's events (reset after each tick)
	double FrameGCMs = 0.0;
	int32 FrameSyncLoads = 0, FrameSpawns = 0;
	TArray<FString> FrameLoadNames, FrameSpawnNames;
	FString FrameLoadLines; // (Perf-syncloads.txt, written once a frame: eighteen writes in one frame were part of the hitch they told of)
	// the previous tick's (the frame that ends at this tick began before it)
	double PrevGCMs = 0.0;
	int32 PrevSyncLoads = 0, PrevSpawns = 0;
	TArray<FString> PrevLoadNames, PrevSpawnNames;
	// this second's
	double SecGCMs = 0.0, SecMaxMs = 0.0, SecWindow = 0.0;
	int32 SecGC = 0, SecSyncLoads = 0, SecSpawns = 0, SecHitches = 0;
	double Clock = 0.0;

	double GCStart = 0.0;
	double LastGCClock = 0.0;
	double EngineDueAt = 61.0; // when the engine's own clock runs the next collection
	int32 GCCount = 0;
	double GCMsMax = 0.0;

	// the scheduler
	double CheckLeft = 0.0;
	double CalmFor = 0.0;
	bool bWasHidden = false;
	FString PendingWhy;

	// shadow significance: the foe bodies whose shadow the cap turned off
	double RankCheck = 0.0;
	bool bSceneRanks = false;
	TSet<TWeakObjectPtr<class USkeletalMeshComponent>> ShadowOff;
	// body significance: the foes drawn lighter now, and what their body was before
	struct FBodyWas { int32 Forced = 0; bool bNoCloth = false; };
	TMap<TWeakObjectPtr<class USkeletalMeshComponent>, FBodyWas> Lighter;

	// the warm set (lg.WarmSet): the handle holds every asset it loaded for the session
	FStreamableManager Streamable;
	TSharedPtr<FStreamableHandle> WarmHandle;
	bool bWarmAsked = false;

	TWeakObjectPtr<UWorld> SpawnWorld;
	FDelegateHandle SpawnHandle, PreGCHandle, PostGCHandle, SyncLoadHandle;
};
