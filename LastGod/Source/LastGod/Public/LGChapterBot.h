// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// QA: a bot that plays the chapters to their ends (-devChapterBot=<dir>), in the editor's -game or the
// package. It follows the director's goal for each beat (Chapter I: its stage), steering Arin with the same inputs a
// player has: walks to the goal, swings from the anchor before a gap, drags the block, burns the seal (F), breaks the
// lanterns, presses E where a beat waits for it, and fights (light strings, heavies, a roll when a foe winds up,
// Tether Pull on Mardun's link and the Thornwarden's tail, Ember Surge on the Thornwarden). Cutscenes play through.
// It writes <dir>/bot-<part>.json when the part ends: seconds, deaths, pickups and what the systems counted, each
// beat's time and deaths, and every assist it needed (a teleport when stuck for 1.5 s, invulnerability after three
// deaths in one beat, a forced end to a beat that ran past 5 minutes), so the report says how much it was helped.
#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "LGCore/LGPoise.h"
#if !UE_BUILD_SHIPPING
#include "LGCore/LGBotFall.h"
#endif
#include "LGCore/LGLaterRules.h"

class ALGGameMode;
class ALGCharacter;
class ALGEnemy;

class FLGChapterBot
{
public:
	FLGChapterBot(ALGGameMode* InMode, const FString& InDir);
	void Tick(float Dt);
	void NoteDeath();
	// a chapter travel or Part 1's end: the report now, before the map goes
	void OnPartEnd();

private:
	bool Goal(FVector& At, FString& Kind, ALGEnemy*& Foe);
	float Steer(ALGCharacter* A, const FVector& At, float StopCm, float Dt);
	void Fight(ALGCharacter* A, ALGEnemy* Foe, float Dt);
	// a chest, pot or unlit cairn near Arin to detour to between fights, or null
	AActor* Loot(ALGCharacter* A, float Dt);
	void Tap(ALGCharacter* A, const TCHAR* Action);
	void Face(ALGCharacter* A, const FVector& At);
	// -devBotBurnClose: FIRE from 1.5 m of the gate, facing 70 degrees off it (the close-range burn)
	static bool CloseBurn();
	static void FaceBeside(ALGCharacter* A, const FVector& At);
	static void LogCloseBurn(ALGCharacter* A, const FVector& At);
	void Write(bool bFinished);
	// the Bellward Seal's kindle verb (burn, hook the crown, hold, FIRE), step by step
	void Kindle(ALGCharacter* A, const FVector& At, float Dt);
	int32 KindleStep = 0;
	float KindleClock = 0.f;
	FVector2D KindlePush = FVector2D::ZeroVector; // (-devBotBurnClose, -devBotThumbDown: the stick as it was when PULL was pressed)
	// 1.0.50 -devBotThumbDown: he runs, pulls, fires and never lifts the thumb, because he wants to go on running
	static bool ThumbDown();
	bool ThumbRunsOn(ALGCharacter* A, float Dt);
	float ThumbFor = 0.f;
	// -devBotGateHands (QA): the mountain gate by a thumb that has not read Kindle's answer, one pair of hands a
	// profile (casual: does what the line says, at once; average: walks up and tries what his thumb is on; masher: everything
	// at once). Each press is logged: the measure is the seal's own "solved in" line
	static bool GateHands();
	// -devBotGateOnly=fire|pull|attack|none (with the hands): he who only ever thinks of one button. none: he walks up,
	// presses nothing for a minute, and then ATTACK
	static const FString& GateOnly();
	void HandsAtGate(ALGCharacter* A, const FVector& At, float Dt);
	void GatePress(ALGCharacter* A, const TCHAR* Action);
	float HandWait = 1.5f, HandWalk = 0.f, HandWander = 0.f;
	int32 HandStep = 0, HandTries = 0, HandPresses = 0;
	// Chapter One's puzzles after the hook (ALGChapterPuzzle::BotStep: walk, face, FIRE / PULL / wait) and Veyr's
	// phase attacks (a howl broken away from by profile, the feint's false flare waited out by the expert)
	void Puzzle(ALGCharacter* A, float Dt);
	TWeakObjectPtr<ALGEnemy> HowlFoe;
	int32 HowlSwing = -1;
	// (LGCore/LGThornFight.h): the Thornwarden swing the bot has side-stepped, and its side-steps and tail walks
	int32 ThornStepSwing = -1, ThornSteps = 0;
	float ThornJumpAt = -9.f; // (when it last jumped the Thornwarden's grab: once a grab)
	// a player who beats on the staggered Thornwarden while its tail shows: the whole of the first N windows (never
	// pulling them: they must close by themselves), then ThornFight::BotMashS of each before the pull
	int32 TailMashWindows = -1, ThornTailsSeen = 0, ThornMashTaps = 0;
	float ThornTailAt = -9.f;
	bool bThornTailWas = false;
	int32 LastBeatIndex = -1; // (the director's beat index at the last beat change: a death's respawn moves it back)
	bool bHowlEvade = false, bHowlJumped = false;
	float PuzzleCool = 0.f;
	FString BeatName() const;

	TWeakObjectPtr<ALGGameMode> Mode;
	FString Dir, Part;
	float Time = 0.f, BeatStart = 0.f, ForceClock = 0.f, Cool = 0.f, StuckFor = 0.f, Settle = 0.f, BeatDeathsAt = 0.f;
	float BeatHpLost = 0.f, LastHp = -1.f;
	// (COMBAT-DEPTH-REPORT 11.1): -devBotSkill=expert|casual|masher, and what it did with it
	LGCore::BotSkill::EProfile Profile = LGCore::BotSkill::EProfile::Default;
	LGCore::BotSkill Skill;
	// the idle profile: the foe it stands by, since when, its health then, and whether it has been hit
	TWeakObjectPtr<class ALGEnemy> IdleFoe; float IdleSince = -1.f, IdleHp = 0.f; bool bIdleHit = false;
	TWeakObjectPtr<ALGEnemy> DefFoe, GrabFoe, FoughtFoe;
	bool bGrabSeen = false, bGrabRoll = false;
	float GrabRollAt = 0.25f;
	float DefAttackTime = 0.f, GuardLeft = 0.f;
	int32 DefChoice = 0; // 0 none, 1 roll, 2 parry, 3 counter (PULL the lens)
	// 1.0.49 combat r2: the average thumb's answer to this wind-up: when it reacts (s after it starts), when it blocks
	// (s before it lands); the kite profile's way round and whether its run is over
	float DefReact = 0.f, DefParryAt = 0.1f, KiteSign = 1.f, KiteTurn = 0.f;
	bool bKiteDone = false;
	// (and its answer to a boss's glowing weak point: whether it pulls this window, and from when)
	bool bWasExposed = false, bHookThis = true;
	float HookFrom = 0.f;
	bool bDefDone = false;
	int32 BeatRolls = 0, BeatParryTries = 0, BeatCounters = 0, Rolls = 0, ParryTries = 0, Counters = 0;
	TMap<TWeakObjectPtr<ALGEnemy>, float> Engaged;
	TArray<TSharedPtr<FJsonValue>> BeatTtk;
	void TickTtk();
	bool Defend(ALGCharacter* A, ALGEnemy* Foe, float Dist);
	// part 12 on (LGCore/LGBotEyes.h): the ring he stands in, then the blow that lands first of all who wind up near him
	bool OpenEyes() const;
	bool SeesComing(ALGCharacter* A, ALGEnemy* Foe);
	TWeakObjectPtr<class ALGFireOrb> RingOf;
	float RingAnswer = -1.f;
	bool bRingDone = false;
	int32 BeatHits = 0;
	int32 BeatAttacksAt = 0; // ALGEnemy::AttackStarts() when the beat began
	// Drumback's regular foes are judged only while a living Arin is on foot with live foes.
	// Keep the whole-beat counters too; mounted interceptions must not inflate the on-foot rate.
	float BeatFoeExposure = 0.f;
	int32 BeatExposedAttacks = 0, LastAttackStarts = 0;
	int32 BeatGuardsAt = 0, BeatPunishesAt = 0, BeatDodgesAt = 0, BeatAnswersAt = 0, BeatLandedAt = 0; // ALGEnemy::Guards() / Punishes() when the beat began
	int32 Deaths = 0, BeatDeaths = 0, Teleports = 0, Step = 0, Forced = 0;
	// the deaths in each beat over the whole part. A death sends Arin back to his checkpoint, which is usually an
	// earlier beat: BeatDeaths starts again there, so a beat that is not itself a checkpoint (most bosses) never reached the
	// third death that makes Arin unkillable, and a fight the bot could not win was retried until the run's time ran out
	TMap<FString, int32> DiedIn;
	bool bInvulnerable = false, bWritten = false, bBeatForced = false;
	bool bMandirWalk = false; // (Chapter One's mandir is played by its walk's steps, LGMandirWalk::BotPlay; noted once)
	FVector LastPos = FVector::ZeroVector;
	FString LastBeat;
	TArray<TSharedPtr<FJsonValue>> Beats;
	TArray<FString> Assists;
	TArray<float> FrameMs, GpuMs;
	TMap<int32, float> BeatTopStates;
	// perf gate: this beat's frame times (ms), for its p95 / p99 and frames over 50 ms
	TArray<float> BeatFrames;
	FString BeatTopName;
	float BeatTopLongest = 0.f, TopStaggerRun = 0.f, BeatTopTimerMin = 99.f, BeatTopTimerMax = -99.f; // the strongest foe's seconds per state in the beat
	TArray<float> ArinSpeed, FoeSpeed; // speed gate: cm/s samples
	// loot already taken or given up on
	TSet<TWeakObjectPtr<AActor>> Used;
	TWeakObjectPtr<AActor> Detour;
	float DetourFor = 0.f, ScanCool = 0.f;
	int32 LootSkipped = 0, ShotsInBeat = 0;
	bool bShots = false;
	// a fight shot waiting for the camera to settle
	FString PendingShot;
	float CamHold = 0.f;
	// look loop
	FString QuitAfter;
	int32 MaxShots = 0, ShotsTaken = 0;
	float QuitClock = 0.f, ContactWait = 0.f, LastAttackShot = -99.f;
	bool bAfterStop = false;
	int32 AttackShots = 0;
	float InsideWaits = 0.f;
	bool LensInsideGiant(const ALGCharacter* A) const;
	bool LensBadlyTilted(const ALGCharacter* A) const;
	// QA: why the last boss frame was held (logged when one is dropped)
	mutable FString HoldWhy;
	bool bPendingUI = false, bExposedShot = false;

	// -devBotEvery=<s>: a frame with the HUD every s seconds (<dir>/every/), and a line per frame in
	// <dir>/frames.jsonl with what the camera guard saw (the scene and shot, the speaker and whether they were seen, the
	// lens's distance to Arin's head, the subject's box on screen)
	float EveryStep = 0.f, EveryClock = 0.f;
	int32 EveryN = 0;
	FString EveryLines;
	void Every(ALGCharacter* A, float Dt);
	// -devBotDefeat=<beat>@<s>[,<beat>@<s>]: one forced defeat that far into each named beat; the time from the
	// defeat to that beat's fight going again is the retry's cost
	TMap<FString, float> DefeatAt;
	TSet<FString> DefeatDone;
	FString RetryBeat;
	float RetryFrom = -1.f;
	TArray<TSharedPtr<FJsonValue>> Retries;
	void Retry(ALGCharacter* A, const FString& Beat);
#if !UE_BUILD_SHIPPING
	// -devBotFallAt=<s>. That far into a boss fight the bot looks for the nearest drop the fall death treats as deadly,
	// by the walk (LGCore/LGBotFall.h; it kites on while it looks), walks Arin to it and off it, as a player who runs
	// from the fight would, and once he is back (by the gap, on that rim) walks him back the way he came, where the
	// kite's clock starts over. The fall and the respawn are the game's own. True while it drives him
	bool ForcedFall(ALGCharacter* A, ALGEnemy* Foe, float Dt);
	// (three looks, LGCore::BotFall::ELook. b27's two found no walk; the third goes by the ground alone
	// and has him set down on the edge's approach, bSetDown)
	void BeginFallSearch(ALGCharacter* A, LGCore::BotFall::ELook Look = LGCore::BotFall::ELook::Sure);
	struct FForcedFall
	{
		float AtS = -1.f; // under 0: off
		LGCore::BotFall::EPhase Phase = LGCore::BotFall::EPhase::Off;
		TUniquePtr<LGCore::BotFall::FSearch> Search;
		FVector Origin = FVector::ZeroVector;   // the search's cell (0, 0), his feet's height
		TArray<FVector> Way;                    // the walk's cells, his body's centre over each; his own first, the edge last
		int32 WayIx = 0, BackIx = 0, Tries = 0, Replans = 0;
		float DirYaw = 0.f, WalkS = 0.f, OverS = 0.f, GroundS = 0.f, BackS = 0.f;
		bool bLeftGround = false, bSetDown = false;
		LGCore::BotFall::FJump Jump;            // up a ledge on the way, by the jump key
		float BlockedS = 0.f;
		int32 JumpIx = -1, JumpsHere = 0, Jumps = 0;
	} FallQA;
	// along the way to Way[Ix], the bot's walk and the jump key where a ledge stops it; and the key let go
	void FallWalk(ALGCharacter* A, int32 Ix, float Dt);
	void FallJumpEnd(ALGCharacter* A);
#endif
	// (lg.BotR5): a hop that lands clear of rock, toward the goal or round it; how many were refused
	bool Hop(ALGCharacter* A, const FVector& Toward, float Dist);
	int32 HopsRefused = 0, RefusedInRow = 0;
	// (lg.BotR5): move toward a point without turning the camera (locked on, the lock camera keeps the view)
	void MoveToward(ALGCharacter* A, const FVector& At);
	int32 YardReviewGrabs = 0;
	float YardReviewLift = 0.f;
	bool bYardTimberTried = false;
};
