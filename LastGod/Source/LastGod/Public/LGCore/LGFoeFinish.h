// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// how a killed foe leaves the field. Now each foe kind has its own short finish, fitting what it is, and is gone 1.5 to
// 3 s after its death clip: Ashbound raiders (raiders, lantern wardens, shieldbearers) Ash: the body chars, glows and
// crumbles down in embers the Drowned Drown: the body slumps and spreads like water, in steam the Wickeyes (the
// hunters) Snuff: a flare, then the body shrinks away like a flame put out
//   Thornlings                                                  Wither: the briars burn and the body withers into the ground
//   each boss                                                   its own, longer and bigger (BossStyle)
// Engine-free so Tests/run-tests.sh checks it (Tests/LGFoeFinishTests.cpp); ALGEnemy::TickFinish runs it.
#pragma once

#include <string>
#include <vector>

namespace LGCore::FoeFinish
{
	enum class EStyle
	{
		Ash, Drown, Snuff, Wither,
		// the bosses
		BossFrost,  // Mardun: frost over him, he breaks into steam and ice
		BossThorn,  // the Thornwarden: the seal burns and withers into the ground
		BossFlame,  // Veyr: the hollow fire flares and burns the body down to embers
		BossStorm,  // a storm scatters the body in sparks
		BossAsh,    // the body turns to ash and falls
		BossShadow, // the body folds into the dark
		BossLight,  // a light flares and goes out
		None        // not a foe kind this table knows (the test fails on one)
	};

	// a look or kind name as Bosses.json and ALGEnemy::LookKey() spell it ("Raider2", "Raider0_gen", "Mardun_v05",
	// "Hunter", "Drowned") -> its finish
	EStyle StyleOf(const std::string& KindOrLook);
	const char* StyleName(EStyle S);
	inline bool IsBossStyle(EStyle S) { return S >= EStyle::BossFrost && S <= EStyle::BossLight; }

	// ---- timing (seconds since the killing blow; a boss's clock stands still while a scene plays over his body) ----
	constexpr float FoeHold = 0.35f;     // a foe lies still this long after its death clip
	constexpr float FoeLatest = 2.0f;    // and starts its finish by this time whatever the clip
	constexpr float FoeDuration = 1.25f; // its finish
	constexpr float BossHold = 1.0f;
	constexpr float BossLatest = 4.0f;
	constexpr float BossDuration = 2.0f;
	constexpr float GateLimit = 3.5f;    // the perf gate: a killed foe is gone this long after the blow
	// a body its fight keeps lying and takes away itself (the drake's knight, until the drake has flown off) has
	// no finish of its own and is not the gate's to judge; every other killed foe is, as before
	inline bool AtGate(bool bDead, bool bGone, bool bHoldsForScene, bool bLies) { return bDead && !bGone && !bHoldsForScene && !bLies; }
	// Such a body is looked at for many seconds, where a finish hid everything after two. The knight's death clip was
	// still folding him when the body was set on the ground once, by its lowest bone of that moment (his boots, 33 cm up:
	// he hung in the air); then the clip laid him forward and head and chest went under the snow, since the ground only
	// ever pulled a body down. A body that lies is kept on the ground both ways from LieFrom on, through its clip and
	// after: its lowest bone LieRestCm over the ground (a trunk's own thickness), moved at most LieCmS, so nothing jumps
	constexpr float LieFrom = 0.3f, LieRestCm = 12.f, LieCmS = 250.f;
	// its fall, a get-up clip of its own run backwards, takes this long; and while it falls the last-resort guarantee
	// (ALGEnemy::ForceCorpseDown: a body still up after 0.8 s is frozen and tipped over) leaves it alone: it froze the
	// knight half down and stood him on his head. After the fall it judges him as anybody
	constexpr float LieFallS = 1.0f;
	inline bool MayForceDown(bool bLies, float DeathT, float Settle) { return !bLies || DeathT >= Settle; }
	// what counts as the ground under it: never a man who stands on the place, nor a block that moves and that the look
	// down begins inside of (the drake's laid neck): each lifted the body, to over Arin's head when he stepped onto it
	inline bool LieGround(bool bMan, bool bBeginsInside, bool bFixed) { return !bMan && (!bBeginsInside || bFixed); }
	constexpr int LieLooks = 4;          // so many things in a row are looked through
	// the step up (+) or down (-) this frame, the lowest bone LowCm over the ground
	inline float LieStep(float LowCm, float Dt)
	{
		const float Off = LieRestCm - LowCm, Most = LieCmS * (Dt > 0.f ? Dt : 0.f);
		return Off > -0.5f && Off < 0.5f ? 0.f : Off > Most ? Most : Off < -Most ? -Most : Off;
	}
	// Settle: when the body is down (its death clip's end, ALGEnemy::TickCorpse's settle time)
	float StartAt(bool bBoss, float Settle);
	inline float Duration(bool bBoss) { return bBoss ? BossDuration : FoeDuration; }
	inline float GoneAt(bool bBoss, float Settle) { return StartAt(bBoss, Settle) + Duration(bBoss); }
	// 0 before the finish, 0..1 through it, 1 when the body is gone
	float Progress(bool bBoss, float Settle, float DeathT);

	// ---- the body over the finish: U = Progress ----
	struct Shape
	{
		float ScaleXY = 1.f; // the body's mesh, around its feet
		float ScaleZ = 1.f;
		float SinkCm = 0.f;  // down into the ground (negative: up)
		float Burn = 0.f;    // the body materials' Burn (charring and ember glow; 0..1.4 like the briars)
		float Frost = 0.f;   // and Frost (wet, frozen)
		float Flash = 0.f;   // and the hit flash (a flare)
	};
	Shape ShapeAt(EStyle S, float U);

	// ---- the effects: spawned once as the finish starts, or at its share At ----
	struct Burst
	{
		const char* System; // a Niagara system's object path
		float Scale;
		float Up;           // cm over the feet (or the body's middle when bMid)
		float At;           // the finish's share when it is spawned (0: at its start)
		bool bLowEnd;       // also on the low effects level (sg.EffectsQuality 0-1: the LowEnd tiers' Smooth and Balanced)
		bool bAttach;       // follows the body (deactivated as the body goes); else left where it was spawned
	};
	std::vector<Burst> Bursts(EStyle S);
	// at most this many systems per finish at the low effects level (a fight of eight foes dying together stays cheap)
	constexpr int LowEndMaxBursts = 1;
	constexpr int MaxBursts = 3;

	// ---- a scene starting over a dead foe (the Drumback capture: the drummer died on the frame LS_B2C1_DrumFree
	// cut in and his finish flame burned beside the old woman) ----
	// A scene quiets a dead regular foe's finish: its attached flame goes out and none is lit after, its body's burn is no
	// longer shown; the body still crumbles on its own clock, its ground bursts still come and it is still held to the
	// ground until its finish starts. A boss's finish is never quieted: his clock stands still through his own last scene
	// and his finish plays after it (TickFinish's scene hold)
	inline bool SceneQuiets(bool bBoss) { return !bBoss; }
	inline bool BurnShown(bool bQuiet) { return !bQuiet; }
	// one tick of a finish at progress U: the bursts due now (indices into Bursts(S)), in order. Next is how far the
	// finish has got (ALGEnemy::FinishSpawned: 0 until its first burst is due, which keeps the body pulled to the ground);
	// every burst whose share is reached is passed, and spawned only if wanted: on the low effects level only the first
	// low-end ones (a boss two, a foe LowEndMaxBursts), and once quieted never an attached one
	std::vector<int> DueBursts(EStyle S, float U, int& Next, bool bBoss, bool bLowFx, bool bQuiet);

	// ---- a dead arm still raised falls to the snow ----
	// Veyr dies in the hammer finisher's held last frame: on his back (head 72 cm, pelvis 42 cm), but his right arm stood
	// straight up to 2.47 m, the clawed gauntlet on top, until the flame took him 3.5 s later: at play distance an armed
	// figure still standing (the capture, veyrfix49c). An arm whose highest bone is more than ArmOverCore over
	// the body's core (head, neck, spine, pelvis) falls about its shoulder, the way it leans (straight up: out to its
	// side), gaining speed like a dropped limb, and rests with its hand on the snow (ALGEnemy::TickArmFall)
	constexpr float ArmFall = 0.35f;        // s: never a pop (0.2 s at least), down before a lying body settles (0.45 s)
	constexpr float ArmOverCore = 15.f;     // cm
	constexpr float ArmRestOverSnow = 12.f; // cm: the hand at rest (its own thickness)
	constexpr float ArmMaxBelowDeg = 40.f;  // the arm at rest slopes down to the snow at most this much
	inline bool ArmFalls(float ArmTopCm, float CoreTopCm) { return ArmTopCm > CoreTopCm + ArmOverCore; }
	// the slope under level the arm rests at (degrees): its shoulder ShoulderOverSnowCm over the snow under where the hand
	// comes down, the arm ArmCm long (0: level, a shoulder too low for the arm to reach down)
	float ArmRestBelowDeg(float ShoulderOverSnowCm, float ArmCm);
	// the share of the fall done T s after it starts: from rest, faster and faster (T squared), all of it at ArmFall
	float ArmFallShare(float T);

	// ---- a corpse tipped onto its back ---- On the phone (the Drumback's yard gate) a guard it trampled died on his
	// back-fall clip, his core 39 cm over his feet by +0.6 s but one arm up at 1.07 m. He was in the air until +2.2 s,
	// so his finish had begun (+2.03 s) before the corpse check, which read the arm as a body still standing and rolled
	// the lying body 82 degrees more, the way that left its highest bone lowest: head first under the yard floor
	// ("LGCorpse ... Raider0 ... lowest -2.53 m", the core 2.53 m under his own feet; the ground trace was not it, the
	// check lowered him 0 cm). So: a tip starts only for a body whose core still stands (an arm is ArmFalls's), by a
	// roll that buries nothing (TipSign). (and also once its finish has begun. Blocking that left the guards the
	// Drumback trampled, in the air past +2.03 s, standing "head at 245 of 245 cm" until the safety net knocked them
	// over at +2.97 s mid-burn (md2-drum-story, LGEnemy_4 to _8); a body that lands standing with its finish under way
	// goes over at once, quicker)
	constexpr float TipStandShare = 0.55f;  // the core over the feet, of its standing height, that reads as still standing
	constexpr float TipBuryCm = 25.f;       // a roll may take no body bone further than this under the feet
	constexpr float TipLateRate = 3.2f;     // per second: a tip with the finish already under way (else 1.6 to 2.2)
	inline bool TipStarts(float CoreTopCm, float StandTopCm) { return CoreTopCm > StandTopCm * TipStandShare; }
	// which way it rolls (ALGEnemy::ChooseTipSign), each way measured at full lie, cm over the feet: of the ways that bury
	// no bone more than TipBuryCm, the one leaving its highest bone lower (+1 on a tie); 0 when both would bury it (it
	// stays as it lies)
	inline int TipSign(float TopPlus, float LowPlus, float TopMinus, float LowMinus)
	{
		const bool bPlus = LowPlus >= -TipBuryCm, bMinus = LowMinus >= -TipBuryCm;
		if (bPlus && bMinus) return TopMinus < TopPlus ? -1 : 1;
		return bPlus ? 1 : bMinus ? -1 : 0;
	}
}
