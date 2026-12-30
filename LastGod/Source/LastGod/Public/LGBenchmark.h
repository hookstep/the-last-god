// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The performance benchmark run (LGCore/LGBench.h has the scenes and the switches; the design notes the whole gate). It
// opens each scene's map, stages it (a camera path, a bot fight with its foes, or the beat's cutscene), lets it warm
// up, then captures every frame for the capture's seconds: <perf folder>/Bench/<scene>.csv one row a frame: frame,
// game, render, GPU and RHI ms, draw calls, primitives, memory, foes alive / in view / drawn (the invisible-foe probe),
// cutscene <perf folder>/Bench/<scene>.prof*.csv the engine's CSV profiler over the same frames (not in a Shipping
// build: the installed engine's Shipping libraries are built without it) <perf folder>/Bench/bench.json the run: device
// profile, preset, quality levels, screen percentage and the render size, and each scene's status, load time and memory
// peak <perf folder>/Bench/before/ the last run's files then quits. The player's preset is put back afterwards; the
// governor holds still while it runs (-devBenchGovernor=1 lets it step), the lag card and the pause menu stay away
// (ALGGameMode::IsAutomated).
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"
#include "LGBenchmark.generated.h"

class ACameraActor;
class ALGCharacter;
class ALGEnemy;
class ALGGameMode;
class FJsonObject;
class FJsonValue;

namespace LGCore { namespace Bench { struct FScene; } }

namespace LGBench
{
	// a benchmark run was asked for (-devBenchmark=, or the trigger file read at start-up)
	LASTGOD_API bool Active();
	// the scene now opening is a flythrough: its map opens with the part's look and no beats (ALGGameMode::StartPlay)
	LASTGOD_API bool HoldsDirector();
	// the shrine's scene is opening and its capture has not begun: Mahadev's court is not asked for yet (ULGMandir::AskShiva)
	LASTGOD_API bool HoldsCourt();
	// LastGod.cpp, at start-up: Benchmark.txt in the perf folder becomes the -devBench switches (the file is removed)
	void ReadTrigger();

	enum class EPhase : uint8 { Start, Open, Load, Stage, Warm, Capture, Done };
	// one captured frame
	struct FRow
	{
		float T, FrameMs, GameMs, RenderMs, GpuMs, RhiMs, MemMB, ScreenPct;
		int32 Draws, Prims;
		int16 Alive, InView, Drawn; // -1 between probes
		uint8 Phase, Cine;
	};
	// one scene as asked for (LGCore::Bench::FAsk): the name of its files, its own console variables; and what they were
	struct FAsk
	{
		FString Out;
		TArray<TPair<FString, FString>> CVars;
	};
}

UCLASS()
class LASTGOD_API ULGBenchSubsystem : public UGameInstanceSubsystem, public FTickableGameObject
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override { return bOn; }
	virtual ETickableTickType GetTickableTickType() const override { return ETickableTickType::Conditional; }
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	void OpenScene(UWorld* World);
	bool StageScene(UWorld* World, float Dt);
	void SceneTick(UWorld* World, float Dt);
	void Record(UWorld* World, uint8 InPhase, float Dt);
	void BeginCapture();
	void EndScene(const FString& Status);
	void WriteRun(bool bFinished) const;
	void WriteList() const;
	void Finish();
	void SetSceneCVars();
	void PutBackCVars();

	// the scene's parts
	void BuildPath(UWorld* World, ALGGameMode* Mode);
	void FlyCamera(UWorld* World);
	void Fight(ALGCharacter* Arin, ALGEnemy* Foe, float Dt);
	ALGEnemy* Target(const ALGGameMode* Mode, const ALGCharacter* Arin) const;
	void TopUp(ALGGameMode* Mode, const ALGCharacter* Arin);
	int32 AliveFoes(const ALGGameMode* Mode) const;
	bool InScene(const ALGGameMode* Mode, const ALGCharacter* Arin) const;
	TSharedPtr<FJsonObject> SceneMeta(UWorld* World) const;
	void OnMapLoaded(UWorld* World);

	bool bOn = false, bList = false, bGovernor = false, bPresetDone = false;
	LGBench::EPhase Phase = LGBench::EPhase::Start;
	TArray<const LGCore::Bench::FScene*> Queue;
	TArray<LGBench::FAsk> Asked; // one for each of Queue
	TArray<TPair<FString, FString>> OldCVars; // what the scene's own variables were before it
	TArray<FString> Unknown;
	int32 Index = 0;
	float Seconds = 20.f, Warmup = 4.f;
	FString PresetName, RunId, OutDir;
	int32 OldPreset = -1;

	// the scene now
	double PhaseT = 0.0, LoadStart = 0.0, LoadedAt = 0.0, LoadSeconds = 0.0, StageSeconds = 0.0, PackWait = 0.0;
	FString TargetMap;
	TWeakObjectPtr<UWorld> LoadedWorld;
	FDelegateHandle MapLoaded;
	TArray<LGBench::FRow> Rows;
	TArray<FString> Notes;
	int32 Frame = 0, LastInView = 0, LastDrawn = 0;
	double PeakMemMB = 0.0;
	bool bPlaced = false, bArinDown = false, bSawScene = false, bGateDone = false;
	double GateSeconds = 0.0;
	float TopUpCool = 0.f, BotCool = 0.f;
	int32 BotStep = 0, Spawned = 0, Skips = 0;
	int32 AttacksAtStart = 0; // foe attacks started before this scene (foe_attacks in bench.json: the foes do attack)
	TArray<FVector> Path;
	TArray<float> PathLen;
	TWeakObjectPtr<ACameraActor> Cam;
	TArray<TSharedPtr<FJsonValue>> Results;
	TSharedPtr<FJsonObject> RunMeta;
};
