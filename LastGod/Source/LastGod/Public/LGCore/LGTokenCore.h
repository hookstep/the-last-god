// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The attack token: one foe at a time holds it and presses in; the rest hold a ring 2.5-3.5 m
// out and circle apart, so Arin is surrounded rather than queued. The token goes to whoever has waited longest nearby.
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace LGCore
{
	enum class EFoeState : unsigned char { Idle, Chase, Windup, Strike, Recover, Stagger, Air, Down, Getup, Finished, Dead };

	struct TokenCandidate
	{
		int Id = 0;
		bool bBoss = false;
		EFoeState State = EFoeState::Idle;
		double Idle = 0;      // seconds spent chasing since its last attack
		double Distance = 0;  // to Arin, metres
		// 1.0.29: counts against the ranged slot. While it presses: its attack is a ranged one (a bolt, a lobbed orb).
		// While it chases: it stands where its ranged attack reaches (it waits for the ranged slot, not the melee one).
		bool bRanged = false;
		bool bReady = true;   // a ranged foe's attack is loaded (no reload or lantern cooldown left)
		double Pressing = 0;  // seconds since its wind-up began (read only while it winds up)
	};

	// Nobody gets the token while any foe is winding up or striking. Returns the holder's Id, or 0.
	inline int PickTokenHolder(const std::vector<TokenCandidate>& Foes)
	{
		for (const TokenCandidate& F : Foes)
			if (F.State == EFoeState::Windup || F.State == EFoeState::Strike) return 0;
		int Best = 0;
		double BestScore = -1e18;
		for (const TokenCandidate& F : Foes)
		{
			if (F.bBoss || F.State != EFoeState::Chase) continue;
			const double Score = F.Idle - F.Distance * 0.4;
			if (Score > BestScore) { BestScore = Score; Best = F.Id; }
		}
		return Best;
	}

	// a melee slot of 1, a ranged slot of 1 that never waits for
	// melee, and a cap of 2 active threats (anything winding up or striking, the boss included) over both slots.
	constexpr int ThreatCap = 2;

	inline bool IsThreat(const TokenCandidate& F) { return F.State == EFoeState::Windup || F.State == EFoeState::Strike; }
	// which slot a foe fills (a boss is always melee: its blows and slams are close)
	inline bool UsesRangedSlot(const TokenCandidate& F) { return F.bRanged && !F.bBoss; }

	// (LGCore/LGDifficulty.h, Godslayer): how many melee foes may press at once and the most threats at one time.
	// The defaults are 1.0.29's (one melee slot, a cap of 2): Story and Warrior play by them. With two melee slots the
	// second foe starts its wind-up only once the first is Stagger seconds into its own (or already striking), so two
	// blows never land in the same instant
	struct TokenRules
	{
		int MeleeSlots = 1;
		int Cap = ThreatCap;
		double Stagger = 0.4;
	};

	struct TokenHolders
	{
		int Melee = 0;   // presses in and strikes (0: nobody)
		int Ranged = 0;  // may loose its ranged attack from where it stands (0: nobody)
		int Melee2 = 0;  // a second foe pressing in (only with TokenRules::MeleeSlots 2)
	};

	inline double TokenScore(const TokenCandidate& F) { return F.Idle - F.Distance * 0.4; }

	// bR37 false: exactly 1.0.28 (one holder, PickTokenHolder, no ranged slot). bR37 true: each slot goes to its
	// longest-waiting chaser unless a foe of that slot is already pressing, and none while the threats are at the cap; if
	// only one more threat fits and both slots have a taker, the one that has waited longer gets it.
	// 1.0.39: Rules.MeleeSlots 2 keeps a melee slot open while one melee foe presses (Melee2 is the second-longest
	// waiter when both are free); the holders never outnumber the threats the cap still allows, melee first by wait
	inline TokenHolders PickTokenHolders(const std::vector<TokenCandidate>& Foes, bool bR37, const TokenRules& Rules = TokenRules())
	{
		TokenHolders Out;
		if (!bR37) { Out.Melee = PickTokenHolder(Foes); return Out; }
		int Threats = 0, MeleeBusy = 0;
		bool bRangedBusy = false;
		for (const TokenCandidate& F : Foes)
			if (IsThreat(F)) { ++Threats; if (UsesRangedSlot(F)) bRangedBusy = true; else ++MeleeBusy; }
		if (Threats >= Rules.Cap) return Out;
		const int MeleeFree = Rules.MeleeSlots - MeleeBusy;
		double BestMelee = -1e18, SecondMelee = -1e18, BestRanged = -1e18;
		for (const TokenCandidate& F : Foes)
		{
			if (F.bBoss || F.State != EFoeState::Chase) continue;
			const double Score = TokenScore(F);
			if (F.bRanged)
			{
				if (!bRangedBusy && F.bReady && Score > BestRanged) { BestRanged = Score; Out.Ranged = F.Id; }
			}
			else if (MeleeFree >= 1)
			{
				if (Score > BestMelee) { SecondMelee = BestMelee; Out.Melee2 = Out.Melee; BestMelee = Score; Out.Melee = F.Id; }
				else if (Score > SecondMelee) { SecondMelee = Score; Out.Melee2 = F.Id; }
			}
		}
		if (MeleeFree < 2) Out.Melee2 = 0;
		// no more holders than the threats that still fit: the shortest wait gives way first
		int Room = Rules.Cap - Threats;
		int Want = (Out.Melee ? 1 : 0) + (Out.Melee2 ? 1 : 0) + (Out.Ranged ? 1 : 0);
		while (Want > Room)
		{
			if (Out.Melee2 && (!Out.Ranged || SecondMelee <= BestRanged)) Out.Melee2 = 0;
			else if (Out.Ranged && Out.Melee && BestRanged <= BestMelee) Out.Ranged = 0;
			else if (Out.Melee && Out.Ranged) { Out.Melee = Out.Melee2; Out.Melee2 = 0; }
			else if (Out.Ranged) Out.Ranged = 0;
			else Out.Melee = 0;
			--Want;
		}
		return Out;
	}

	// may a foe start an attack in this slot, given every OTHER live foe? Not while another foe of the same slot
	// presses, nor once the threats are at the cap. (The holder check and the gap after a strike stay with the caller.)
	// 1.0.39: with Rules.MeleeSlots 2 a second melee foe may start beside one that presses, once that one is
	// Rules.Stagger seconds into its wind-up (or striking); the ranged slot stays one
	inline bool MayStartAttack(bool bBoss, bool bRanged, const std::vector<TokenCandidate>& Others, const TokenRules& Rules = TokenRules())
	{
		const bool bRangedSlot = bRanged && !bBoss;
		int Threats = 0, SameSlot = 0;
		for (const TokenCandidate& O : Others)
		{
			if (!IsThreat(O)) continue;
			if (UsesRangedSlot(O) == bRangedSlot)
			{
				if (bRangedSlot || ++SameSlot >= Rules.MeleeSlots) return false;
				if (O.State == EFoeState::Windup && O.Pressing < Rules.Stagger) return false;
			}
			++Threats;
		}
		return Threats < Rules.Cap;
	}

	// the gap after a strike before the next blow of that slot: 1.0.28 0.6 s (a boss 0.35 s) plus up to 0.5 s; 1.0.29
	// 0.45-0.8 s for regular foes (a boss as before). Rand01 is a uniform draw in [0, 1).
	// 1.0.39: Scale is the difficulty's (LGCore::Difficulty::GapScale: 1 on Story and Warrior)
	inline double StrikeGap(bool bBoss, bool bR37, double Rand01, double Scale = 1.0)
	{
		if (bR37 && !bBoss) return (0.45 + Rand01 * 0.35) * Scale;
		return ((bBoss ? 0.35 : 0.6) + Rand01 * 0.5) * Scale;
	}

	// Waiting-ring radius for a foe without the token (2.5 + id % 3 * 0.5).
	inline double RingRadius(int Id) { return 2.5 + (Id % 3) * 0.5; }

	// a fight that sets a pace over its foes, whatever lg.FoeAggro says (the Drumback's gate, once he is on foot: seven
	// unleashed guards killed the phone's bot in nine seconds). At most Strikers of them wind up or strike at one time, two
	// blows never begin closer together than GapS, and none begins before From. Strikers 0: no pace, as in every other fight
	struct GroupPace
	{
		int Strikers = 0;
		double GapS = 0.0;
		double From = 0.0;
		double LastStart = -1e9;
		bool On() const { return Strikers > 0; }
		// Pressing: how many others wind up or strike now. Asked before a first blow and before each further one of a string
		bool MayStart(double Now, int Pressing) const { return !On() || (Now >= From && Pressing < Strikers && Now - LastStart >= GapS); }
		void Started(double Now) { LastStart = Now; }
	};

	// Those who wait their turn in such a fight go round Arin where the lens sees them: how fast along the ring (m/s, + toward
	// a larger angle), for a foe at angle Mine round Arin, the lens looking along View and the others at Others (radians).
	// Slowly to one side (Strafe, turned round here), apart from a neighbour, and never at his back
	constexpr double WaitWide = 1.05;     // radians to either side of the way the lens looks
	constexpr double WaitApart = 0.8;     // and from one another
	constexpr double WaitRingOut = 0.9;   // metres further out than the ring of an unpaced fight: the two who strike stand clear
	constexpr double WaitStrafe = 0.8;    // m/s: a stalking side-step, never a stand
	inline double WrapRad(double A)
	{
		constexpr double HalfTurn = 3.14159265358979323846;
		while (A > HalfTurn) A -= 2.0 * HalfTurn;
		while (A < -HalfTurn) A += 2.0 * HalfTurn;
		return A;
	}
	// (Strafe 0: one whose turn it is, on his way in: only the pull)
	inline double WaitDrift(double Mine, double View, const std::vector<double>& Others, double& Strafe)
	{
		const double Off = WrapRad(Mine - View);
		double Pull = 0.0;
		for (const double O : Others)
			if (const double D = WrapRad(O - Mine); std::fabs(D) < WaitApart) Pull -= (D >= 0.0 ? 1.0 : -1.0) * (WaitApart - std::fabs(D)) * 1.6;
		if (std::fabs(Off) > WaitWide) Pull -= (Off > 0.0 ? 1.0 : -1.0) * (std::fabs(Off) - WaitWide) * 2.0;
		// (met by a neighbour or by the edge of the view he turns round, and never stands against either)
		if (Pull * Strafe < 0.0 && std::fabs(Pull) > 0.4 * std::fabs(Strafe)) Strafe = -Strafe;
		return std::min(1.9, std::max(-1.9, Strafe + Pull));
	}
}
