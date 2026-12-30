// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// (players:  a warm phone drops frames after a while): the frame-rate governor. On a
// phone it measures the frame rate in 4 s windows and reads the thermal state; while the frames sag under the target
// (Settings > Frame rate, 30 or 60) or the phone runs hot it steps the screen percentage, shadows, effects and
// post-processing down (LGCore::GovernorStep / GovernorCutAt), and steps them back up once it has run cool and steady
// for half a minute. Settings > Adaptive quality turns it off.
// 1.0.49: a phone that runs over 30 fps holds its rate or a steady 30, by the frames that came late (LGCore/LGPace.h); the
// steps above are for 30.
// QA: -devPerfTest runs it on a desktop too; a file Saved/PerfLog.on (or -devPerfLog) makes it write one line a second to
// Saved/Perf.csv (seconds, fps, step, thermal state, screen percentage), which the emulator soak reads back.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"
#include "LGCore/LGRules.h"
#include "LGCore/LGPace.h"
#include "LGCore/LGFightSize.h"
#include "LGCore/LGGraphicsPreset.h"
#include "LGPerf.generated.h"

UCLASS()
class LASTGOD_API ULGPerfSubsystem : public UGameInstanceSubsystem, public FTickableGameObject
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// the settings were applied again (they set every scalability group): the governor's step goes back on top
	void Reapply();
	// a phone's draw distances and small shadows, set on each map as it loads (-devPhoneCull on a Mac), and the
	// distances again when Settings change how far the engine draws (LGCore::PhoneDrawDistance)
	void CullForPhone(UWorld* World);
	int32 GetStep() const { return Step; }
	// the rate the phone is paced at now, and the pace's size (LGCore::Pace::CutAt; 0 at 30)
	int32 GetPaceRate() const { return Pace.Rate; }
	int32 GetPaceSize() const { return Pace.Size; }
	float GetLastFps() const { return LastFps; }
	// the folder of the perf log, its switch and the benchmark's captures (the external files folder on Android)
	static FString Dir();
	// appends a line to <Dir>/<File> while the perf log is on (PerfLog.on pushed by a gate; a player's game never
	// writes): the lip-sync gate's LipGate.csv on a store build
	static void Note(const UObject* Context, const TCHAR* File, const FString& Line);
	// the living foes in front of the lens within 40 m, and how many of them the renderer drew in the last
	// quarter second (a foe the camera fades on purpose, every part hidden, is not counted)
	static void ProbeFoes(const UWorld* World, int32& OutInView, int32& OutDrawn, TArray<TPair<const class ALGEnemy*, bool>>* OutSeen = nullptr);
	// the benchmark (LGBenchmark.h): the governor holds at step 0 while it measures (and the pace at its own rate)
	void SetBenchHold(bool bHold);

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override { return bOn; }
	virtual ETickableTickType GetTickableTickType() const override { return ETickableTickType::Conditional; }
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	void ApplyStep();
	// Android: the display pacer's two threads, let onto every core and ahead of the game's own (LGPerf.cpp)
	void TickPacers(double Dt);
	double PacerCheck = 0.0, PacerWait = 2.0;
	// (LGCore/LGPace.h): the pace over 30 fps, judged a second at a time by the frames that came late. While it runs
	// over 30 Step stays 0
	void TickPace(double Dt, int32 Thermal);
	void HoldStill();
	LGCore::Pace::FState Pace;
	double PaceSeconds = 0.0, PaceSettle = 0.0;
	int32 PaceFrames = 0, PaceLate = 0, LogLate = 0;
	void SetPace(int32 WasRate, int32 WasSize, const TCHAR* Why);
	// (LGCore::Pace::RateNow): 30 on the title screen, in the menus and in the pause. PlayRate: what play is paced at
	void TickMenuRate();
	void HoldMenuRate();
	int32 PlayRate = LGCore::Pace::SteadyRate;
	bool bMenuRate = false;
	double CycleEvery = 0.0, CycleNext = 0.0; // QA: -devPaceCycle=<seconds>
	int32 CycleStep = 0;
	bool bSized = false; // the rate and the size were set on this run's first frame
	bool bOn = false, bLog = false, bUserRes = false, bBenchHold = false;
	// a living boss within 35 m (lg.BossScreenScale)
	bool bBossFight = false;
	// a window ended while the darshan's film hid the world (not counted; the next one restarts the lag watch)
	bool bFilmHeld = false;
	double BossCheck = 0.0;
	double BossGone = 0.0; // seconds with no living boss near, the fight's end after 4
	int32 Step = 0, Bad = 0, Good = 0;
	LGCore::GovernorMemory Memory;
	int32 Frames = 0, LogFrames = 0;
	double Window = 0.0, LogWindow = 0.0, Clock = 0.0;
	// Android at 30 fps (LGCore/LGFightSize.h): the governor round a fight, and what the two threads worked in this window
	void OwnSteps(const class ULGSettingsSave* Set);
	void KeepSteps();
	void TickFight(double Dt);
	LGCore::FightSize::FState Found;
	FString StepsFor, StepsKept;
	double WindowGameMs = 0.0, WindowRenderMs = 0.0, WindowChipMs = 0.0, FightCheck = 0.0, FightGone = 0.0;
	bool bLoadingCard = false;
	// (the final view over the log's second: the steepest play pitch, the largest roll, a scene shown)
	float LogPitchMin = 999.f, LogRollMax = 0.f, LogViewPitchMin = 999.f;
	bool LogScene = false;
	FDelegateHandle MapLoaded;
	// the props this map's distances were given to, and the engine's factor they were made for (r.ViewDistanceScale
	// with no cut of the governor's on it; 0: not known yet)
	TArray<TWeakObjectPtr<class UStaticMeshComponent>> Culled;
	float CullScale = 0.f;
	double LogGameMs = 0.0, LogRenderMs = 0.0, LogGpuMs = 0.0, LogDraws = 0.0, LogPrims = 0.0;
	double LogMaxMs = 0.0; int32 LogHitches = 0;
	float LastFps = 0.f;
	FString LogPath;
	// each foe body's render data, written once to Perf-bodies.txt when it is first in view (sections, bones per
	// section, influences, bone index width, cloth, the LOD shown), for a body the renderer skips on one GPU
	TSet<FString> LoggedBodies;
	void LogBody(const class USkeletalMeshComponent* Mesh);
	// (LGCore/LGGraphicsPreset.h): the lag card's watch over the governor's windows; the card shows at a calm moment
	LGCore::Preset::FLagWatch Lag;
	void WatchLag(int32 Thermal);
	bool bLagQA = false;
	void OnMapForLag(UWorld* World);
	FDelegateHandle LagMapLoaded;
};
