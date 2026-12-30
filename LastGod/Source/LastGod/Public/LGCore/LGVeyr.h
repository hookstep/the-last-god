// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Veyr, the Hollow Warden, in three phases. Engine-free so
// Tests checks it; ALGEnemy (LGVeyrFight.cpp) plays it.
//   Phase 1 (100-65%)  strike (amber), and every third swing the Tithe Feint: the tell flares, dips and only then
//                      lands (1.3 s), so a roll at the first flare is spent before the blow
//   Phase 2 (65-30%)   strike, the follow-up blow (a quick second swing) and the lunge-sweep: a red arc on the snow at
//                      4 m that cannot be blocked; roll through it. A sweep that misses leaves him wrenching the axe
//                      from the snow for 1.4 s with his back turned. A player standing off out of his reach draws it
//   Phase 3 (30-0%)    the Hollow Howl: he roars and the snow within 6 m drags Arin toward him at 1.5 m/s for 3 s, then
//                      a shockwave (red ring; jump it, or be 5 m away). Survive it and his chest hollow opens for 4 s:
//                      PULL there is Pyre Bind (a fifth of his health). Between howls, phase 2's blows
//   The turn       3 s at each threshold: he reels and roars (no blows, no damage taken), a line, a camera kick; a blow
//                  never carries him past the next threshold, so every turn is seen
//   A defeat       restarts the fight at the start of the phase reached, Veyr at that phase's health, Arin whole
// 1.0.50: "fair", on Story and Warrior. The first
// leap 9 s into the fight (it came on the first frame); a little less health; Arin's chain bites in phase 1; one blow at a time
// until phase 3, there two; heartwood at each turn; each phase its own idea (the strike and the leap, then the feint and the
// sweep, then the howl); and DODGE lights up before every blow until Arin has rolled out of three. Every wind-up and rest
// stays as it was. Godslayer keeps the old fight; only the first leap is mended there
#pragma once

#include "LGCore/LGHelp.h"

namespace LGCore
{
	struct VeyrFight
	{
		static constexpr float Phase2At = 0.65f, Phase3At = 0.30f;
		static constexpr float TurnSeconds = 3.f;
		// his health over 1.0.30's (the three phases are a longer fight: 330 x 1.25 x 1.3 = 536 on Story)
		static constexpr float HealthScale = 1.3f, FairHealthScale = 1.1f;
		static float HealthScaleFor(bool bFair) { return bFair ? FairHealthScale : HealthScale; }
		// what of a chain lash gets through his armour while he is neither recovering nor reeling
		static float ChainTakes(int Phase, bool bFair) { return bFair && Phase <= 1 ? 0.7f : 0.35f; }
		// the orbs he bleeds at a turn, before Arin's feet: heartwood (15 health each) and rage
		static constexpr int TurnHeartwood = 3, TurnRage = 1;
		static constexpr float TurnOrbsM = 1.5f;
		// seconds of the fight before his first leap (a retry's too): time to see him and to hit him first
		static float FirstLeap(Help::EFor F) { return F == Help::EFor::None ? 4.f : 9.f; }
		// (fair) seconds before he may begin his first swing: with the quickest wind-up (0.72) no blow falls in the first 3 s
		static constexpr float FirstSwing = 2.5f;
		// his seconds in a real one, for the light before his blows: Speed is his phase's pace; his clock takes at most FrameCut of a
		// picture (ALGEnemy::Tick), so on a phone that draws few of them it runs behind
		static constexpr float FrameCut = 0.05f;
		static float RealPace(float Speed, float FrameSeconds) { const float Cut = FrameCut / (FrameSeconds > 0.001f ? FrameSeconds : 0.001f), P = Speed < Cut ? Speed : Cut; return P > 0.05f ? P : 0.05f; }
		static constexpr float FeintWindup = 1.3f, FeintFlareAt = 0.35f, FeintFlareEnd = 0.6f;
		static constexpr float SweepWindup = 0.95f, SweepReachM = 4.f, SweepArcDeg = 100.f, SweepMissStuck = 1.4f, SweepDamage = 26.f;
		static constexpr float HowlSeconds = 3.f, HowlRadiusM = 6.f, HowlPullMps = 1.5f;
		static constexpr float ShockDamage = 32.f, ShockReachM = 5.f, ShockJumpM = 0.45f;
		static constexpr float ChestSeconds = 4.f, PyreBindShare = 0.2f;
		// a player out of his reach this long, in phase 2 or 3, draws the sweep
		static constexpr float StandOffSeconds = 1.6f;

		enum class EAttack { Strike, Feint, FollowUp, Sweep, Howl };
		static const char* Name(EAttack A);

		// 1, 2 or 3 for a health fraction
		static int PhaseFor(float HealthFraction) { return HealthFraction > Phase2At ? 1 : HealthFraction > Phase3At ? 2 : 3; }
		// the health fraction a phase starts at (a retry after a defeat starts there)
		static float StartFraction(int Phase) { return Phase <= 1 ? 1.f : Phase == 2 ? Phase2At : Phase3At; }
		// the attack for his Swing-th swing of this phase (0 is the first after the turn); bStandOff: Arin out of reach
		// (bFair: no feint in phase 1; phase 2 has it in the follow-up's place)
		static EAttack Pick(int Phase, int Swing, bool bStandOff, bool bFair = false);
		// the tell: wind-up seconds (StrikeWindup is the phase's plain strike from VeyrTuning), whether a guard holds it,
		// whether it shows red (a ground arc or ring: roll or jump) rather than amber (block, parry or roll)
		struct Tell { float Windup = 1.f; bool bUnblockable = false; bool bRed = false; bool bFollowUp = false; };
		static Tell TellFor(EAttack A, float StrikeWindup);
		// the feint's flare (0..1) at T seconds into its wind-up: a false peak, a dip, then the true rise to the blow
		static float FeintGlow(float T);
		// the sweep lands on Arin within its reach and arc (degrees off his facing), unless Arin is rolling or airborne
		static bool SweepHits(float DistM, float OffDeg, bool bRolling, float LiftM);
		// the howl's drag toward him this tick (metres), 0 outside its radius
		static float HowlPull(float DistM, float Dt) { return DistM <= HowlRadiusM && DistM > 1.2f ? (HowlPullMps * Dt < DistM - 1.2f ? HowlPullMps * Dt : DistM - 1.2f) : 0.f; }
		static bool ShockHits(float DistM, float LiftM) { return DistM < ShockReachM && LiftM < ShockJumpM; }
		// the objective line each phase shows (one rule at a time; shown again after a defeat)
		static const char* Objective(int Phase);
		// the line he speaks at a turn (phase 2, 3)
		static const char* TurnLine(int Phase);

		struct State
		{
			int Phase = 1, Reached = 1, Swings = 0;
			float TurnLeft = 0.f;
			bool InTurn() const { return TurnLeft > 0.f; }
			// his health fraction now: the new phase when it rose (a turn starts), else 0
			int OnHealth(float Fraction);
			void Tick(float Dt) { TurnLeft = TurnLeft > Dt ? TurnLeft - Dt : 0.f; }
			// the next swing's attack, counting it
			EAttack NextAttack(bool bStandOff, bool bFair = false) { return Pick(Phase, Swings++, bStandOff, bFair); }
			// a retry at the phase reached (no turn plays)
			void StartAt(int InPhase) { Phase = Reached = InPhase < 1 ? 1 : InPhase > 3 ? 3 : InPhase; Swings = 0; TurnLeft = 0.f; }
		};

		// how much of Damage lands: none during a turn, and never past the next phase's threshold
		static float ClampDamage(const State& S, float Health, float MaxHealth, float Damage);
		// the health a retry starts with
		static float RetryHealth(int PhaseReached, float MaxHealth) { return MaxHealth * StartFraction(PhaseReached); }

		// ---- DODGE lights up ----
		// the roll protects for 0.46 s: whoever answers the light within 0.15 to 0.6 s is safe. The same moment before every blow,
		// the leap, the grab and the feint included: a light that lies once is never believed again
		static constexpr float LitWithin = 0.6f;
		static constexpr int LitUntilEvades = 3;
		// BlowIn: real seconds until the running blow lands, under 0 when none is; Evades: blows rolled out of in this try.
		// Story and a player who never chose: from the first try; a chosen Warrior: after a defeat; Godslayer never
		static bool DodgeLit(float BlowIn, Help::EFor F, int Defeats, int Evades);
		// counts the blows he rolled out of, from the same clock (a blow broken off before it fell is none)
		struct DodgeWatch
		{
			int Evades = 0;
			void Tick(float BlowIn, bool bRolling, float Health);
		private:
			bool bNear = false, bRolled = false;
			float LastIn = 0.f, HealthWas = 0.f;
		};
	};
}
