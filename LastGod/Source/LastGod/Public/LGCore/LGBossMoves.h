// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// every boss keeps moving and has power moves. Engine-free so Tests/LGBossMovesTests.cpp checks it; ALGEnemy
// (LGBossMoves.cpp in Private/) plays it with the clips and effects the game already has.
//   No cornering   a boss with a wall at its back (or two walls near) for CornerGrace s, or struck HitsToEscape times
//                  in EscapeWindow s, gets out: a leap or a dash to open ground, a roll or a backstep. It is never struck
//                  more than MaxHitsInRow times in a row: at that count the escape is forced, whatever its cooldown
//   Dodging        an attack starting near it is rolled or side-stepped away from, by a share that grows by phase
//   Power moves    each with a tell and a dodge window:
//                  Grab and slam  a blue tell, a lunge; caught (not rolling, within GrabReachM), Arin is lifted and
//                                 slammed to the ground, then gets up
//                  Vanish strike  he fades out, a flash and a sound where he will appear (CueBefore s ahead), then he
//                                 strikes from behind or beside Arin
//                  Leap smash     (the hammer boss) a red ring where he will land, a leap, a shockwave on landing:
//                                 out of the ring, or in the air, Arin is spared
//   Phases         at 66% and 33% health: faster (SpeedScale), shorter cooldowns, more power moves unlocked
#pragma once

#include <string>

#include "LGCore/LGDifficulty.h"

namespace LGCore
{
	struct BossMoves
	{
		enum class EMove { None, Dodge, Reposition, Grab, Vanish, LeapSmash, Burst };
		static const char* Name(EMove M);

		// which power moves a boss has, and its first (unlocked in phase 1)
		struct Profile
		{
			bool bLeap = false, bGrab = true, bVanish = true;
			EMove First = EMove::Grab;
			// (a boss that stands and fights. No
			// escapes (repositions, dodges) and no circling; a beating (MaxHitsInRow blows while he is free) is answered with
			// the Burst, a telegraphed ring of ice round him, at most every BurstEvery s; while he cannot act (frozen by the
			// hook) blows land without limit. Mardun only
			bool bEscapes = true, bCircle = true, bBurst = false;
			// (a boss's own gaps between power moves, PowerGap and
			// PowerOwnGap by default; Mardun's are short, his grab comes about every 6.5 s while Arin is within GrabFromM: at 4.5 s, b49, the expert bot was caught 10 times a fight and lost two of three)
			float Gap = 6.5f, OwnGap = 11.f;
		};
		static constexpr float BurstEvery = 7.f;
		// by its Bosses.json key; the hammer boss (Veyr: the Hollow Warden's axe-hammer) leaps
		static Profile ProfileFor(const std::string& Boss);

		static constexpr float Phase2At = 0.66f, Phase3At = 0.33f;
		static int PhaseFor(float HealthFraction) { return HealthFraction > Phase2At ? 1 : HealthFraction > Phase3At ? 2 : 3; }
		static float SpeedScale(int Phase) { return Phase <= 1 ? 1.f : Phase == 2 ? 1.15f : 1.3f; }
		static float CooldownScale(int Phase) { return Phase <= 1 ? 1.f : Phase == 2 ? 0.8f : 0.65f; }
		// the power moves open in this phase (the first from phase 1, the second from 2, all from 3)
		static bool Unlocked(const Profile& P, EMove M, int Phase);

		// no cornering
		static constexpr int MaxHitsInRow = 4, HitsToEscape = 3;
		static constexpr float EscapeWindow = 2.f, HitGap = 1.2f, CornerGrace = 0.5f, EscapeCooldown = 2.5f;
		static constexpr float WallNearM = 2.5f;
		// dodging an attack that starts within DodgeReachM
		static constexpr float DodgeReachM = 3.5f, DodgeCooldown = 1.6f;
		static float DodgeChance(int Phase) { return Phase <= 1 ? 0.3f : Phase == 2 ? 0.4f : 0.5f; }
		// the power moves
		static constexpr float PowerGap = 6.5f, PowerOwnGap = 11.f;
		static constexpr float GrabTell = 0.9f, GrabLunge = 0.35f, GrabReachM = 2.3f, GrabLift = 0.6f, GrabDown = 1.1f, GrabDamage = 22.f;
		static constexpr float GrabFromM = 6.f;
		// the share of a blow that a boss may have on the two easier difficulties. The bosses of this repository keep it whole
		static float BlowShare(const std::string&, Difficulty::EMode) { return 1.f; }
		static constexpr float VanishFade = 0.4f, VanishGone = 0.9f, CueBefore = 0.45f, VanishAtM = 2.2f, VanishStrike = 0.4f;
		static constexpr float LeapTell = 0.8f, LeapAir = 0.85f, LeapFromM = 3.5f, LeapToM = 14.f, ShockReachM = 4.5f, ShockJumpM = 0.45f, ShockDamage = 24.f;
		// a grab catches Arin in reach unless he is rolling (or otherwise untouchable) or in the air
		static bool GrabCatches(float DistM, bool bArinEvading, float ArinLiftM) { return DistM <= GrabReachM && !bArinEvading && ArinLiftM < 0.3f; }
		static bool ShockHits(float DistM, float ArinLiftM) { return DistM < ShockReachM && ArinLiftM < ShockJumpM; }

		struct Input
		{
			float Dt = 0.f, Now = 0.f, DistM = 99.f, HealthFraction = 1.f;
			bool bWallBehind = false; // a wall within WallNearM at his back, or two walls within it on any sides
			bool bFree = true;        // free to act: chasing or standing, not winding up, striking, reeling, down or airborne
			bool bArinAttackStarts = false;
			bool bNoVanish = false;   // he is to be seen now (LGCore/LGBossSeen.h): any move but the one that hides him
			float Roll = 0.f;         // 0..1 for this tick's chances
			// held still (the Thornwarden's bared tail, LGCore/LGThornFight.h): no move starts, but a beating's count is
			// cleared as ever (four blows on its staggered body left InRow at 4, ALGEnemy::Tick then ran only
			// the boss moves, which returned before Decide, and its tail, rage and clock stood still until it was pulled)
			bool bHoldStill = false;
			// (LGFoeBrain.h rule 3): the rest after his blow, Arin's to the end: no escape, no dodge, no power move cuts
			// it. Blows are counted as ever (he may leave the moment it is over); only a fourth in a row is cleared. Mardun's
			// burst still answers it: he does not leave, and it has its own tell
			bool bOpening = false;
		};

		// one fight's counts (the boss gate reads them from the log)
		struct Counts { int Repositions = 0, Dodges = 0, Grabs = 0, GrabsCaught = 0, Vanishes = 0, Leaps = 0, ShocksHit = 0, MaxInRow = 0, Bursts = 0; float FightS = 0.f, CorneredS = 0.f; };

		struct State
		{
			Counts C;
			int Phase = 1, InRow = 0;
			float LastHit = -99.f, CornerFor = 0.f, EscapeReady = 0.f, DodgeReady = 0.f, PowerReady = 4.f, BurstReady = 0.f;
			float OwnReady[6] = { 0.f, 0.f, 0.f, 0.f, 0.f, 0.f };
			float Recent[8] = { -99.f, -99.f, -99.f, -99.f, -99.f, -99.f, -99.f, -99.f };
			int RecentAt = 0;
			// a blow landed on him at Now; returns true when he must get out at once (MaxHitsInRow reached)
			bool OnHit(float Now);
			// a beating waits for Decide: ALGEnemy::Tick runs only the boss moves until it is answered (or cleared)
			bool BeatingPending() const { return InRow >= MaxHitsInRow; }
			// every tick of the fight, whatever he is doing: the fight's clock and the corner's (bWall: a wall at his back;
			// bFree: free to act, so a wall then is being pinned, not fighting from it)
			void Account(float Dt, bool bWall, bool bFree);
			// what he does this tick (None: his ordinary chase and strikes); counts the move. Account first
			EMove Decide(const Input& In, const Profile& P);
			// a move he started ended (the grab's catch, the shockwave's hit counted by the caller)
			int HitsWithin(float Now, float Window) const;
			float CorneredShare() const { return C.FightS > 0.f ? C.CorneredS / C.FightS : 0.f; }
		};

		// the boss gate's verdict on one fight's counts: empty when it passes, else the reasons
		static std::string Verdict(const Profile& P, const Counts& C, int PhaseReached);
		// the summary line logged when a boss dies or the fight ends ("BossMoves: <boss> summary ...")
		static std::string Summary(const std::string& Boss, const Counts& C, int PhaseReached);
	};
}
