// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGBossMoves.h"

#include <cstdio>

namespace LGCore
{
	const char* BossMoves::Name(EMove M)
	{
		switch (M)
		{
		case EMove::Dodge: return "dodge";
		case EMove::Reposition: return "reposition";
		case EMove::Grab: return "grab";
		case EMove::Vanish: return "vanish";
		case EMove::LeapSmash: return "leap";
		case EMove::Burst: return "burst";
		default: return "none";
		}
	}

	BossMoves::Profile BossMoves::ProfileFor(const std::string& Boss)
	{
		Profile P;
		// the hammer boss (and a later boss, on the same body and weapon): the leap smash first, then the grab, then the vanish
		if (Boss.rfind("Veyr", 0) == 0) { P.bLeap = true; P.First = EMove::LeapSmash; return P; }
		// the Drowned King stands and fights (no escapes, no circling, no vanish: his own dive is the one
		// trip under the ice, LGMardunFight); he grabs, and answers a beating with the Burst
		if (Boss == "Mardun") { P.bEscapes = false; P.bCircle = false; P.bVanish = false; P.bBurst = true; P.First = EMove::Grab; P.Gap = 3.5f; P.OwnGap = 6.5f; return P; }
		// (LGCore/LGThornFight.h): the Thornwarden stands and fights too, rooted at its hearth: no escapes (7-11
		// repositions a fight), no circling, no vanish; it grabs
		if (Boss == "Thornwarden") { P.bEscapes = false; P.bCircle = false; P.bVanish = false; P.First = EMove::Grab; return P; }
		P.First = EMove::Grab;
		return P;
	}

	bool BossMoves::Unlocked(const Profile& P, EMove M, int Phase)
	{
		const bool bHas = M == EMove::LeapSmash ? P.bLeap : M == EMove::Grab ? P.bGrab : M == EMove::Vanish ? P.bVanish : false;
		if (!bHas) return false;
		if (M == P.First || Phase >= 3) return true;
		if (Phase < 2) return false;
		// phase 2 opens the second: the grab when the first was the leap, else the one of grab and vanish not first
		if (P.First == EMove::LeapSmash) return M == EMove::Grab;
		return M == (P.First == EMove::Grab ? EMove::Vanish : EMove::Grab);
	}

	bool BossMoves::State::OnHit(float Now)
	{
		InRow = Now - LastHit <= HitGap ? InRow + 1 : 1;
		LastHit = Now;
		if (InRow > C.MaxInRow) C.MaxInRow = InRow;
		Recent[RecentAt] = Now;
		RecentAt = (RecentAt + 1) % 8;
		return InRow >= MaxHitsInRow;
	}

	int BossMoves::State::HitsWithin(float Now, float Window) const
	{
		int N = 0;
		for (float T : Recent) if (Now - T <= Window) ++N;
		return N;
	}

	void BossMoves::State::Account(float Dt, bool bWall, bool bFree)
	{
		C.FightS += Dt;
		// (cornered: a wall at his back while he is free to act; winding up or striking from it he is fighting, not pinned)
		if (bWall) { CornerFor += Dt; if (bFree) C.CorneredS += Dt; }
		else CornerFor = 0.f;
	}

	BossMoves::EMove BossMoves::State::Decide(const Input& In, const Profile& P)
	{
		Phase = PhaseFor(In.HealthFraction);
		const float Cs = CooldownScale(Phase);
		const bool bForced = InRow >= MaxHitsInRow;
		// held still: nothing starts, and a beating is cleared where it stands (never left pending: see Input::bHoldStill)
		if (In.bHoldStill)
		{
			if (bForced)
			{
				InRow = 0;
				for (float& T : Recent) T = -99.f;
				CornerFor = 0.f;
			}
			return EMove::None;
		}
		if (In.bOpening)
		{
			if (!bForced) return EMove::None;
			if (P.bEscapes || !P.bBurst)
			{
				InRow = 0;
				for (float& T : Recent) T = -99.f;
				CornerFor = 0.f;
				return EMove::None;
			}
		}
		if (!In.bFree && !bForced) return EMove::None;
		// a boss that stands and fights answers a beating where he stands (the burst, when he is free and it
		// is ready), or takes it while he cannot act; he never repositions or dodges
		if (!P.bEscapes && bForced)
		{
			InRow = 0;
			for (float& T : Recent) T = -99.f;
			CornerFor = 0.f;
			if (!P.bBurst || !In.bFree || In.Now < BurstReady) return EMove::None;
			BurstReady = In.Now + BurstEvery * Cs;
			++C.Bursts;
			return EMove::Burst;
		}
		// get out of a corner or a beating
		const bool bBeaten = HitsWithin(In.Now, EscapeWindow) >= HitsToEscape || InRow >= HitsToEscape;
		if (P.bEscapes && (bForced || CornerFor >= CornerGrace || (bBeaten && In.Now >= EscapeReady)))
		{
			const EMove M = CornerFor >= CornerGrace || bForced || In.Roll < 0.5f ? EMove::Reposition : EMove::Dodge;
			InRow = 0;
			for (float& T : Recent) T = -99.f;
			CornerFor = 0.f;
			EscapeReady = In.Now + EscapeCooldown * Cs;
			DodgeReady = In.Now + DodgeCooldown * Cs;
			if (M == EMove::Reposition) ++C.Repositions; else ++C.Dodges;
			return M;
		}
		// roll away from a blow starting near him
		if (P.bEscapes && In.bArinAttackStarts && In.DistM <= DodgeReachM && In.Now >= DodgeReady && In.Roll < DodgeChance(Phase))
		{
			DodgeReady = In.Now + DodgeCooldown * Cs;
			++C.Dodges;
			return EMove::Dodge;
		}
		// a power move: the open one in range used longest ago
		if (In.Now < PowerReady) return EMove::None;
		EMove Best = EMove::None;
		float BestReady = 1e9f;
		for (EMove M : { EMove::LeapSmash, EMove::Grab, EMove::Vanish })
		{
			if (!Unlocked(P, M, Phase) || In.Now < OwnReady[static_cast<int>(M)]) continue;
			if (M == EMove::Vanish && In.bNoVanish) continue;
			if (M == EMove::LeapSmash && (In.DistM < LeapFromM || In.DistM > LeapToM)) continue;
			if (M == EMove::Grab && In.DistM > GrabFromM) continue;
			if (OwnReady[static_cast<int>(M)] < BestReady) { Best = M; BestReady = OwnReady[static_cast<int>(M)]; }
		}
		if (Best == EMove::None) return EMove::None;
		PowerReady = In.Now + P.Gap * Cs;
		OwnReady[static_cast<int>(Best)] = In.Now + P.OwnGap * Cs;
		if (Best == EMove::Grab) ++C.Grabs;
		else if (Best == EMove::Vanish) ++C.Vanishes;
		else ++C.Leaps;
		return Best;
	}

	std::string BossMoves::Verdict(const Profile& P, const Counts& C, int PhaseReached)
	{
		std::string Why;
		auto Add = [&Why](const std::string& S) { Why += (Why.empty() ? "" : "; ") + S; };
		if (C.FightS <= 0.f) Add("no fight");
		// (a boss that stands and fights is held to staying: frozen by the hook he takes the string; free, he bursts)
		if (P.bEscapes && C.MaxInRow > MaxHitsInRow) Add("struck " + std::to_string(C.MaxInRow) + " times in a row (most " + std::to_string(MaxHitsInRow) + ")");
		if (P.bEscapes && C.FightS > 0.f && C.CorneredS / C.FightS >= 0.10f) Add("cornered " + std::to_string(static_cast<int>(100.f * C.CorneredS / C.FightS)) + "% of the fight (under 10%)");
		if (P.bEscapes && C.Repositions + C.Dodges < 2) Add("moved " + std::to_string(C.Repositions + C.Dodges) + " times (repositions and dodges, at least 2)");
		if (!P.bEscapes && C.Repositions + C.Dodges > 0) Add("fled " + std::to_string(C.Repositions + C.Dodges) + " times (a boss that stands and fights never repositions or dodges)");
		if (P.bBurst && C.FightS >= 30.f && C.Bursts < 1) Add("never answered a beating with the burst");
		if (P.bLeap && Unlocked(P, EMove::LeapSmash, PhaseReached) && C.Leaps < 1) Add("no leap smash");
		if (P.bGrab && Unlocked(P, EMove::Grab, PhaseReached) && C.Grabs < 1) Add("no grab");
		if (P.bVanish && Unlocked(P, EMove::Vanish, PhaseReached) && C.Vanishes < 1) Add("no vanish strike");
		if (PhaseReached < 3) Add("the fight ended in phase " + std::to_string(PhaseReached) + " (all three phases are gated)");
		return Why;
	}

	std::string BossMoves::Summary(const std::string& Boss, const Counts& C, int PhaseReached)
	{
		char B[360];
		std::snprintf(B, sizeof(B), "BossMoves: %s summary repositions=%d dodges=%d grabs=%d caught=%d vanishes=%d leaps=%d shocks_hit=%d max_in_row=%d cornered_pct=%.1f fight_s=%.1f phase=%d bursts=%d",
			Boss.c_str(), C.Repositions, C.Dodges, C.Grabs, C.GrabsCaught, C.Vanishes, C.Leaps, C.ShocksHit, C.MaxInRow,
			C.FightS > 0.f ? 100.f * C.CorneredS / C.FightS : 0.f, C.FightS, PhaseReached, C.Bursts);
		return B;
	}
}
