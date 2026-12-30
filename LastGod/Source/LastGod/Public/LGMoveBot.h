// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The move bot inside the engine: all 39 moves, one scenario at a
// time, through the same input paths as the keys (ALGCharacter::BotPress), with the same staging (a passive,
// unkillable foe where the move needs it, Arin facing it) and the same press timings. Per move it logs whether it
// started, its hits, damage, the move time of its first contact and the reactions; per scenario the frame times and
// the `stat unit` numbers (game, draw, GPU). Two extra scenarios check the coyote time and the jump buffer.
// Run: the game with -devBot=<report.json>; it writes the report and quits.
// Shot mode (-devShots=<dir>): the same staging drives the look-loop shot types (an over-the-shoulder lash, a heavy
// slam, the Cyclone, a juggle, Ash Fury, a wide village fight, Arin and a raider up close, a pacing strip) and saves
// one PNG per shot (no HUD), so every loop photographs the same moments.
#pragma once

#include "CoreMinimal.h"

class ALGGameMode;
class ALGCharacter;
class ALGEnemy;

class FLGMoveBot
{
public:
	FLGMoveBot(ALGGameMode* InMode, const FString& InReportFile, bool bInShots = false);
	// One frame (real seconds). Returns false once the report is written.
	bool Tick(float RealDt);

private:
	enum class EOp : uint8
	{
		Tap,         // press Action, release after A seconds, then wait B
		Down,        // press Action, wait B
		Up,          // release Action, wait B
		Wait,        // wait B
		UntilStrike, // force the foe into a wind-up 1.9 m in front, wait until its blow is A seconds away
		UntilGround, // wait until Arin falls to A metres above the ground
		AirFoe,      // throw the foe A metres in front of Arin into the air (2.2 m up, 4 m/s)
		Ledge,       // drop Arin off an invisible ledge A metres high, wait B
		Sample,      // record a measurement under the label Action
		Shot,        // save a screenshot named Action (shot mode)
		Camera,      // turn the view A degrees from Arin's facing, pitch B
		Lens,        // camera rig distance A metres (0 = the rig's own)
		UntilMove,   // wait until move Action has run A seconds (its contact, say), or 3 s
		// v0.3 systems
		Give,        // set Action (sap, health, fury, frag_health, lock, unlockall) to A, wait B
		Spawn,       // put Action (orb_heartwood, orb_rage, orb_sap, urn, cache, chest_health, stone, cairn) A m ahead, B m to the left
		Pick,        // the burned stone's menu: select row A
		Move,        // hold the stick (Action: fwd, back, left, right) for A seconds, then let go and wait B
		// UE-1: a fixed close camera A cm from Action (a bone of Arin's body, or brand0 / brand1, the blade's middle),
		// looking at it from B degrees off Arin's facing (0: in front of him); A = 0 gives the view back to Arin
		CloseCam,
		// A > 0 stops the game's clock (global time dilation 0.0001) so a close camera can be put on a brand in
		// flight and its frame taken; A = 0 starts it again
		Freeze,
		// a cast body (mesh Action: RaiderA, RaiderB, RaiderC, Arin) 2.2 m in front of Arin facing him, in look A
		// (0 plain, 1 Saska's slate tints, 2 those with the Metal sections hidden, 3 with the Cloth hidden); the close
		// camera's "person" is its head
		Person,
		// (blade spec v2, 13): CamV2 puts the shot camera named Action (see CamSpecs) in place; ShotV2 freezes the
		// clock, lets the frame settle 8 frames, writes <Action>.png, <Action>.mask.png and <Action>.json (A = 0: the mask
		// only, a sweep frame; B > 0 keeps the clock stopped after); UntilHit waits until A seconds after a brand's hit;
		// UntilBrandView waits (up to 1.5 s) for the right brand inside the game camera's view and 3 m in front of it
		CamV2,
		ShotV2,
		UntilHit,
		UntilBrandView,
	};
	struct FStep { EOp Op; FName Action; float A; float B; };
	// X, Z, Yaw: where Arin stands and faces (JS metres / JS yaw); the default is the lane at (0, 10) facing the gate
	struct FStage { float Dist = 3.f; bool bAir = false; bool bFury = false; bool bFoe = true; int32 Attackers = 0; double X = 0.0, Z = 10.0, Yaw = PI; bool bBoss = false; float FoeAngle = 0.f; };
	// the shot cameras (blade spec v2, 13): the game camera at a shoulder offset (DGC), an orbit round a body
	// point, or a close camera square to a brand / chain / forearm
	enum class ECamKind : uint8 { DGC, Orbit, Close };
	enum class ELook : uint8 { Pelvis, GripR, GripL, GripMid, BrandR, ChainBehindR, ForearmR, Contact, MoveSide, BrandFlight, CYAbove };
	struct FCamSpec { ECamKind Kind = ECamKind::DGC; float Yaw = 0.f, Dist = 0.f, Pitch = 0.f; ELook Look = ELook::Pelvis; float LookUpH = 0.55f; float Shoulder = 72.f; bool bCombat = false; float Reach = 0.f; };
	TMap<FName, FCamSpec> CamSpecs;
	void PlaceCamV2(const FCamSpec& C);
	void WriteShotJson(const FString& File, const FString& Shot);
	void SetMaskView(bool bOn);
	int32 OpFrame = 0, ShotDelay = 0;
	bool bWarm = false, bWarmDone = false;
	FString CurrentCam;
	TWeakObjectPtr<class APostProcessVolume> MaskVolume;
	int32 SavedAA = -1;
	FVector CamPos = FVector::ZeroVector;
	FRotator CamRot = FRotator::ZeroRotator;
	float CamFovV = 50.f;
	double StepStartGameTime = 0.0;
	void BuildBladesV2();
	struct FScenario
	{
		FString Name;
		TArray<FString> Expect; // "id" (a DataTable move) or "id:counter" (an action counted by ALGCharacter)
		FStage Stage;
		TArray<FStep> Steps;
		bool bExtra = false; // a rule check, not one of the 39 moves
	};

	void Build();
	void BuildShots();
	void Stage(const FScenario& S);
	bool RunStep(const FStep& S, float Dt);
	void Collect(const FScenario& S);
	void Finish();
	ALGCharacter* Arin() const;
	ALGEnemy* Foe() const;

	TWeakObjectPtr<ALGGameMode> Mode;
	FString ReportFile;
	bool bShots = false;
	int32 ShotCount = 0;
	float RigDistance[3] = { 0.f, 0.f, 0.f };
	TArray<FScenario> Scenarios;
	int32 Index = -1, StepIndex = 0;
	float StepTime = 0.f, SettleLeft = 0.f, Clock = 0.f;
	bool bPressed = false, bReleased = false, bTriggered = false;
	// frame samples of the running scenario (ms)
	TArray<float> Frames, Game, Draw, Gpu;
	TArray<float> AllFrames, AllGame, AllDraw, AllGpu;
	TMap<FString, float> Samples;
	TArray<FString> Report;
	TArray<FString> Missing;
	int32 Performed = 0, Expected = 0;
	// the systems scenarios (all passed / how many), and what they spawned
	int32 SystemsPassed = 0, SystemsRun = 0;
	TArray<TWeakObjectPtr<AActor>> Spawned;
	TWeakObjectPtr<class ACameraActor> CloseCamera;
	TWeakObjectPtr<class ASkeletalMeshActor> PersonBody;
	// release AIR-16: the jump-attack rule checks (passed / run), the position a "mark" sample took
	int32 AirPassed = 0, AirRun = 0, HitMoves = 0, HitExpected = 0;
	TArray<FString> NoHit;
	FVector Mark = FVector::ZeroVector;
	// release: -devBotFrames=<dir>: two frames of every move a scenario performs (at its active start and 0.15 s later)
	FString FramesDir;
	FString FrameMove;
	int32 FrameStage = 0;
};
