// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// engine-free so Tests/run-tests.sh checks it:
//   Poise      regular foes' poise: light blows no longer interrupt a wind-up or strike while it holds (no stun-lock)
//   PullPick   what PULL will take, in one priority list (the HUD marks it before the press)
//   Wickeye    the archer's draw: dashed line, solid line, release, reload
//   BotSkill   the chapter bot's skill profiles (expert, casual, masher, idle)
#pragma once

namespace LGCore
{
	struct Poise
	{
		enum class EArch { Raider, Wickeye, Shieldbearer, ShieldbearerBare, Warden, Drowned, Thornling, Other };
		enum class EBlow { Light, Heavy, Surge, Power, Parry };
		static constexpr float LightDamage = 8.f, HeavyDamage = 20.f, SurgeDamage = 25.f, PowerDamage = 30.f;
		static constexpr float RefillDelay = 2.5f; // full again this long after the last blow (each blow restarts it)
		static constexpr float BreakStagger = 1.6f; // broken: staggered and open for this long, then full again
		static float MaxFor(EArch Arch);
		static float DamageFor(EBlow Blow);

		float Max = 45.f, Value = 45.f, SinceBlow = 99.f, BrokenLeft = 0.f;
		void Reset(float InMax) { Max = Value = InMax; SinceBlow = 99.f; BrokenLeft = 0.f; }
		bool IsBroken() const { return BrokenLeft > 0.f; }
		float Fraction() const { return Max > 0.f ? Value / Max : 0.f; }
		// a blow lands; true when it breaks the poise now (the 1.6 s stagger starts). Blows while broken do nothing more.
		bool Apply(EBlow Blow);
		void Tick(float Dt);
		// whether the blow throws the foe into its hit reaction (a stagger, knockdown or launch). bAttacking: in its
		// wind-up or strike. bAir: already airborne (a juggle always reacts). bBrokeNow: this blow broke the poise.
		// While the poise holds, a wind-up or strike carries through every blow but a parry; outside an attack the heavy
		// blows still react and the light ones only make it flinch (no state change: it keeps coming).
		static bool Interrupts(EBlow Blow, bool bBrokeNow, bool bAlreadyBroken, bool bAttacking, bool bAir);
	};

	struct PullPick
	{
		struct Candidate
		{
			bool bLocked = false;    // the lock-on target
			bool bWeakOpen = false;  // an open weak point (a boss's glow, a Wickeye's lens while it draws, a lit lantern raised)
			bool bBoss = false;
			bool bFlyer = false;
			float DistM = 0.f;       // flat distance from Arin
			float OffDeg = 0.f;      // off Arin's facing, degrees (absolute)
			bool bLens = false;      // a Wickeye's lens glowing in its draw (the counter's window)
		};
		static constexpr float RangeM = 12.f, ConeDeg = 35.f;
		// target assist: a glowing lens within LensRangeM (past the Wickeye's 14 m hold) and LensConeDeg of Arin's
		// facing is what PULL takes, before a lock and before every other rule
		static constexpr float LensRangeM = 15.f, LensConeDeg = 100.f;
		// the index PULL takes (-1: none). With a lock: its open weak point, then its body. Without: within RangeM and
		// ConeDeg in front, an open boss weak point, then any open weak point (nearest first), then a flyer, then the nearest.
		// MoveRangeM: the move's own reach (the nearest-enemy fallback keeps today's 360-degree pick within it)
		static int Choose(const Candidate* C, int N, float MoveRangeM);
	};

	struct Wickeye
	{
		static constexpr float Draw = 1.3f;        // the dashed line runs from it to Arin
		static constexpr float Solid = 0.5f;       // the last part of the draw: solid line, body flash, string snap
		static constexpr float Reload = 1.0f;      // after a release, before it can draw again
		static constexpr float BoltSpeed = 2600.f; // cm/s, straight down the line
		static constexpr float BoltDamage = 14.f;
		static constexpr float HoldMin = 8.f, HoldMax = 14.f, BackOffInside = 6.f, MaxRetreat = 4.f; // metres
		static constexpr float BlindedTakes = 1.5f; // damage taken while its eye is broken
		static constexpr float DazzleRadius = 3.f, DazzleSeconds = 1.f;
		// in the draw, seconds since it began: 0 = not drawing, 1 = dashed, 2 = solid (the cue to roll)
		static int Phase(float SinceDrawStart) { return SinceDrawStart < 0.f || SinceDrawStart >= Draw ? 0 : SinceDrawStart >= Draw - Solid ? 2 : 1; }
		// the line's dashes: which of N segments along it are drawn (every other while dashed, all when solid)
		static bool SegmentShown(int Index, int PhaseNow) { return PhaseNow == 2 || (PhaseNow == 1 && Index % 2 == 0); }
	};

	struct BotSkill
	{
		enum class EProfile { Default, Expert, Casual, Masher, Idle, Average, Kite };
		float RollP = 0.35f;     // of the red cues (a wind-up close by)
		float ParryP = 0.f;      // of the blows it did not roll
		bool bCounters = true;   // PULL on weak points, lenses, shields; Surge on the Thornwarden
		bool bWaitForToast = false; // casual: a counter only once the game has told it (first 'counter' toast seen)
		bool bIdle = false;      // idle (QA): walks up to the foe and stands still, never attacks, rolls or blocks
		// 1.0.49 combat r2: average, a thumb on glass. It answers a
		// tell ReactS-ReactS+ReactJitterS after it starts (late answers are hit), rolls away from the blow, not into it, taps
		// the attack every TapEvery s, and blocks an amber (parryable) blow on ParryP of them
		float ReactS = 0.f, ReactJitterS = 0.f;
		float TapEvery = 0.28f;
		bool bRollAway = false;
		// a boss's glowing weak point (Mardun's link, Veyr's...): pulled on HookP of its windows, HookReactS-HookReactS+
		// HookJitterS after it lights (avg-after-2: an average thumb that hooked every link at once killed him in 85 s)
		float HookP = 1.f, HookReactS = 0.f, HookJitterS = 0.f;
		// kite (r2 QA): keeps KiteNearM-KiteFarM off a boss and never strikes, rolls or blocks; ends its run KiteSeconds into
		// the fight (the gate: distance must not be safe, running must not win)
		bool bKite = false;
		float KiteNearM = 9.f, KiteFarM = 12.f, KiteSeconds = 75.f;
		// the prompts of a staged fight (the drum yard's): CueMissP of them go wrong, more often late than not at all; CueWrongP: another
		// button; a right answer comes CueReactS to CueReactS + CueJitterS after its cue (0: at once)
		float CueMissP = 0.f, CueWrongP = 0.f, CueReactS = 0.f, CueJitterS = 0.f;
		static BotSkill For(EProfile P);
		static EProfile Parse(const char* Name);
		static const char* Name(EProfile P);
	};
}
