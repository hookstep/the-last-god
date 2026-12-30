// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the
// Thornwarden's fight (LGCore/LGThornFight.h): its blows on Warrior and how many Arin takes, its tells, the burn window
// against FIRE's cooldown, the tail taken from its side, the pulls to kill it, the bot's ring round it and its burn rule, a
// whole fight of its moves with no flight or vanish, and the wiring in ALGEnemy, the character, the bot and the gate.
// Run by Tests/run-tests.sh: thorn-fight-tests <ue5>.
#include "LGCore/LGThornFight.h"
#include "LGCore/LGHelp.h"
#include "LGCore/LGBossMoves.h"
#include "LGCore/LGDamageCurve.h"
#include "LGCore/LGDifficulty.h"
#include "LGCore/LGPhone.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

static int GChecks = 0, GFailed = 0;
static void Check(bool bOk, const std::string& What)
{
	++GChecks;
	if (!bOk) { ++GFailed; std::printf("FAIL: %s\n", What.c_str()); }
}
static std::string ReadFile(const std::string& P) { std::ifstream F(P); std::stringstream S; S << F.rdbuf(); return S.str(); }
static bool Has(const std::string& Hay, const std::string& Needle) { return Hay.find(Needle) != std::string::npos; }
static std::string Body(const std::string& Src, const std::string& Head)
{
	const size_t At = Src.find(Head);
	if (At == std::string::npos) return std::string();
	const size_t Open = Src.find('{', At);
	int Depth = 0;
	for (size_t K = Open; K < Src.size(); ++K)
	{
		if (Src[K] == '{') ++Depth;
		else if (Src[K] == '}' && --Depth == 0) return Src.substr(At, K + 1 - At);
	}
	return Src.substr(At);
}

using TF = LGCore::ThornFight;
using BM = LGCore::BossMoves;
using DC = LGCore::DamageCurve;
using Diff = LGCore::Difficulty;

int main(int Argc, char** Argv)
{
	const std::string Ue5 = Argc > 1 ? Argv[1] : ".";

	// ---- its blows: on Warrior (x1.25) none over 15, under every chapter III cap; Arin at 100 health takes 7 or more
	{
		const float W = Diff::DamageScale(Diff::EMode::Warrior);
		const float Blows[] = { TF::SlamDamage, TF::SweepDamage, TF::ThornsDamage, TF::GrabDamage };
		float Most = 0.f;
		for (float B : Blows) Most = std::fmax(Most, TF::Landed(B, W));
		Check(Most <= 15.f, "on Warrior its blows land for 15 at most (they were 25-28)");
		Check(TF::HitsToKill(100.f, Most) >= 7, "Arin at 100 health takes 7 or more of its blows (he died in 4)");
		Check(TF::HitsToKill(DC::ExpectedMaxHealth(3), TF::Landed(TF::SlamDamage, Diff::DamageScale(Diff::EMode::Godslayer))) >= 7, "on Godslayer, at chapter III's expected 150, 7 or more");
		const float CapB = DC::Cap(DC::EBlow::BossUnblockable, 100.f * Diff::CapScale(Diff::EMode::Warrior));
		Check(Most < CapB, "under the unblockable boss cap at 100 health (the caps are not what keeps it fair)");
		Check(TF::Landed(TF::SlamDamage, W) == 15.f && TF::Landed(TF::SweepDamage, W) == 11.f && TF::Landed(TF::ThornsDamage, W) == 13.f && TF::Landed(TF::GrabDamage, W) == 13.f, "Warrior lands 15 / 11 / 13 / 13");
		Check(TF::HitsToKill(100.f, 0.f) > 1000, "no damage, no death");
	}
	// ---- its tells: at least 0.8 s on every mode
	{
		Check(TF::MinTell >= 0.8f, "every wind-up shows at least 0.8 s");
		Check(Diff::Windup(Diff::EMode::Godslayer, 0.95f) < TF::MinTell, "(Godslayer would take its slam under it without the floor)");
		Check(BM::GrabTell >= 0.8f, "its grab's tell too");
		Check(TF::RollBeats(true, 0.3f, true) && TF::RollBeats(true, TF::RollCountsS, true) && !TF::RollBeats(true, 0.7f, true) && !TF::RollBeats(false, 0.1f, true) && !TF::RollBeats(true, 0.1f, false),
			"a roll in the tell's last half second beats the blow; one too early, or none, does not");
	}
	// ---- the kill path
	{
		Check(TF::BurnWindowS >= TF::FireCooldownS + 3.f, "the second burn has 3 s or more past FIRE's cooldown (it had 1.5)");
		Check(TF::TailOpenS >= 6.f, "the tail shows 6 s");
		Check(TF::CanTakeTail(true, 180.f, 3.f) && TF::CanTakeTail(true, 110.f, 3.f) && TF::CanTakeTail(true, 105.f, 6.f), "from its back or its side, within 6 m");
		Check(!TF::CanTakeTail(true, 30.f, 3.f) && !TF::CanTakeTail(true, 100.f, 3.f) && !TF::CanTakeTail(true, 180.f, 6.5f) && !TF::CanTakeTail(false, 180.f, 1.f), "not from its front, not past 6 m, not closed");
		Check(TF::UnravelsToKill() == 4 && TF::UnravelShare >= 0.3f - 1e-4f, "30% a pull: four pulls");
		// blades and fire took it from 10% to nothing after two pulls (26 s); only the tail ends it now
		Check(TF::BurnsForTail == 3 && TF::BurnWindowS >= TF::FireCooldownS + 3.f, "three burns sag its stems, each within the window of the last");
		Check(TF::Takes(50.f, 1170.f, 1170.f, 0, false) == 50.f && TF::Takes(500.f, 200.f, 1170.f, 0, false) == 200.f - 1170.f * 0.1f, "a blade cuts freely down to the hold of its four strands (10%)");
		Check(TF::Takes(50.f, 1170.f * 0.1f, 1170.f, 0, false) == 0.f, "and no further: blades and fire never kill it");
		Check(TF::Takes(351.f, 1170.f, 1170.f, 0, true) == 351.f && std::fabs(TF::Takes(351.f, 200.f, 1170.f, 1, true) - (200.f - 1170.f * 0.05f)) < 0.01f, "a pull takes 30%, never under the strands left");
		Check(TF::Takes(351.f, 30.f, 1170.f, 3, true) == 30.f && TF::Takes(351.f, 1170.f, 1170.f, 3, true) == 1170.f, "the last pull ends it, whatever its health");
		{
			// a fight where blades and fire outrun the pulls still needs all four
			float H = 1170.f;
			int Pulls = 0;
			for (; Pulls < 8 && H > 0.f; ++Pulls)
			{
				H -= TF::Takes(400.f, H, 1170.f, Pulls, false);
				H -= TF::Takes(1170.f * TF::UnravelShare, H, 1170.f, Pulls, true);
			}
			Check(Pulls == TF::UnravelsToKill() && H <= 0.f, "every fight takes exactly four pulls (" + std::to_string(Pulls) + ")");
		}
		Check(TF::HeartwoodOnPull == 2, "each pull drops two heartwood orbs (b57j3: one left the expert 13 health short)");
		Check(TF::RegrowPerS <= 8.f && TF::RegrowPerS > 0.f, "cut stems regrow at 8/s, not 14");
		Check(TF::FuryS <= 6.f && TF::FuryMinGap >= 1.f && TF::AfterGrabGap >= 2.f, "its rage is 6 s at most, never two attacks closer than 1 s, 2 s after its grab");
		{
			// a defeat with N strands torn: the next one rises with them, and 4 - N pulls end it (it gave all four back)
			for (int N = 0; N < TF::UnravelsToKill(); ++N)
			{
				TF::Memory M;
				for (int K = 1; K <= N; ++K) M.Pulled(K);
				int Unravels = M.Torn, More = 0;
				float H = 1170.f * TF::RiseHealth(M.Torn);
				Check(Unravels == N && H > 1170.f * TF::StrandFloor(Unravels), "risen with " + std::to_string(N) + " torn, over its strands' hold");
				for (; More < 8 && H > 0.f; ++More) { H -= TF::Takes(1170.f * TF::UnravelShare, H, 1170.f, Unravels, true); ++Unravels; }
				Check(More == TF::UnravelsToKill() - N && H <= 0.f, std::to_string(N) + " torn before the defeat: " + std::to_string(More) + " more pulls end it");
			}
			TF::Memory M;
			Check(M.Torn == 0 && TF::RiseHealth(0) == 1.f, "a first fight: whole");
			M.Pulled(9);
			Check(M.Torn == TF::UnravelsToKill() - 1, "never risen dead: a strand is always left");
			M.Forget();
			Check(M.Torn == 0, "forgotten when it dies");
			Check(LGCore::PhoneWords(TF::Hint(TF::EHint::StillTorn, 2, 0)) == "The knot is still torn: 2 strands left. Burn it (FIRE)" && TF::Hint(TF::EHint::StillTorn, 3, 0).find("one strand left") != std::string::npos, "and he is told");
		}
		Check(TF::BotBurnNow(true, false, false) && !TF::BotBurnNow(false, false, false) && !TF::BotBurnNow(true, true, false) && !TF::BotBurnNow(true, false, true), "the bot burns when FIRE is ready, the tail hidden and it calm");
		// an expert's cycle: three burns a cooldown apart, round to its side (about 3 s), pull, its rage, again: 4 pulls
		float T = 0.f;
		for (int K = 0; K < TF::UnravelsToKill(); ++K) T += (TF::BurnsForTail - 1) * TF::FireCooldownS + 3.f + (K > 0 ? TF::FuryS : 1.f);
		Check(T >= 60.f && T <= 110.f, "a clean expert fight is over a minute (" + std::to_string(T) + " s)");
		Check(TF::HealthStep(1.f) == 10 && TF::HealthStep(0.95f) == 10 && TF::HealthStep(0.9f) == 9 && TF::HealthStep(0.05f) == 1 && TF::HealthStep(0.f) == 0, "the health line each tenth");
		TF::Probe P; P.FightS = 92.4f; P.Unravels = 4; P.ArinHits = 5;
		const std::string S = TF::Summary(P, 0.f);
		Check(Has(S, "ThornFight: Thornwarden summary fight_s=92.4 ") && Has(S, " unravels=4 ") && Has(S, " arin_hits=5 ") && Has(S, " health_pct=0 "), "the summary line the gate reads");
	}
	// ---- the bot's ring: round its body, never through it, to its side
	{
		float X = -300.f, Y = 0.f;
		const float R = 330.f;
		bool bOnRing = true;
		float Ox = 0.f, Oy = 0.f;
		for (int K = 0; K < 8; ++K)
		{
			TF::OrbitStep(0.f, 0.f, X, Y, 0.f, R, 35.f, Ox, Oy);
			bOnRing = bOnRing && std::fabs(std::sqrt(Ox * Ox + Oy * Oy) - R) < 0.5f;
			X = Ox; Y = Oy;
		}
		Check(bOnRing, "every waypoint on the ring");
		Check(std::fabs(std::atan2(Y, X)) < 0.02f, "8 steps of 35 deg reach the far side (180 deg round)");
		TF::OrbitStep(0.f, 0.f, 400.f, 10.f, 2.f, R, 35.f, Ox, Oy);
		Check(std::fabs(std::atan2(Oy, Ox) * 57.2958f - 2.f) < 0.1f, "near the target it steps onto it");
		// its side: the nearer of its two flanks (120 deg off its nose)
		const float Side = TF::SideYaw(0.f, 0.f, 0.f, 0.f, 300.f);
		Check(std::fabs(Side - 120.f) < 1e-3f, "Arin on its left: its left flank");
		Check(std::fabs(TF::SideYaw(0.f, 0.f, 0.f, 0.f, -300.f) + 120.f) < 1e-3f, "on its right: its right flank");
	}
	// ---- a whole fight of its moves: no flight, no circling, no vanish, it grabs
	{
		const BM::Profile P = BM::ProfileFor("Thornwarden");
		Check(!P.bEscapes && !P.bCircle && !P.bVanish && P.bGrab && !P.bLeap && P.First == BM::EMove::Grab, "it stands and fights at its hearth");
		BM::State S;
		BM::Input In; In.Dt = 0.1f; In.DistM = 2.f; In.bFree = true;
		int Fled = 0, Vanished = 0, Grabs = 0;
		for (int K = 0; K < 900; ++K)
		{
			In.Now = 0.1f * K;
			In.HealthFraction = 1.f - K / 1000.f;
			In.Roll = (K * 37 % 100) / 100.f;
			In.bArinAttackStarts = K % 4 == 0;
			In.bWallBehind = K % 50 < 20;
			if (K % 3 == 0) S.OnHit(In.Now);
			S.Account(In.Dt, In.bWallBehind, true);
			const BM::EMove M = S.Decide(In, P);
			Fled += M == BM::EMove::Reposition || M == BM::EMove::Dodge;
			Vanished += M == BM::EMove::Vanish;
			Grabs += M == BM::EMove::Grab;
		}
		Check(Fled == 0 && Vanished == 0, "90 s of being beaten against a wall: 0 repositions, 0 vanishes (" + std::to_string(Fled) + ", " + std::to_string(Vanished) + ")");
		Check(Grabs >= 1, "and it grabs");
		Check(!BM::Unlocked(P, BM::EMove::Vanish, 3), "never a vanish, phase 3 too");
	}
	// blows on its staggered body while the tail shows never freeze it. ALGEnemy::Tick's routing, engine-free: a blow
	// lands unless a beating shuts it out (LGEnemy.cpp, InRow at MaxHitsInRow within HitGap); a pending beating runs
	// only the boss moves (TickKind skipped); TickBossMoves holds it still (Input::bHoldStill) and Decide clears the
	// beating; TickKind runs its tail down. bOldRoute: the return before Decide that froze it
	{
		struct Sim
		{
			BM::State S;
			BM::Profile P = BM::ProfileFor("Thornwarden");
			TF::Tail Rec;
			float Exposed = 0.f, Fury = 0.f, Clock = 0.f;
			int Skipped = 0, MostSkippedInRow = 0, SkippedInRow = 0, MostInRow = 0, Landed = 0;
			bool bOldRoute = false;
			bool BossMoves(float Now)
			{
				BM::Input In;
				In.Now = Now; In.Dt = 1.f / 30.f; In.DistM = 2.f; In.bFree = false; // (staggered: not free)
				In.bHoldStill = Exposed > 0.f;
				if (bOldRoute && In.bHoldStill) return false;
				const BM::EMove M = S.Decide(In, P);
				if (In.bHoldStill) return false;
				return M != BM::EMove::None;
			}
			void Tick(float Now, float Dt, bool bSwing)
			{
				if (bSwing && !(S.InRow >= BM::MaxHitsInRow && Now - S.LastHit <= BM::HitGap)) { S.OnHit(Now); ++Landed; if (Exposed > 0.f) Rec.Hit(S.InRow); }
				if (S.InRow > MostInRow) MostInRow = S.InRow;
				S.Account(Dt, false, false);
				Clock += Dt;
				if (S.BeatingPending()) { BossMoves(Now); ++Skipped; MostSkippedInRow = std::max(MostSkippedInRow, ++SkippedInRow); return; }
				SkippedInRow = 0;
				if (BossMoves(Now)) return;
				// TickKind: its rage and its tail run down
				Fury = std::fmax(0.f, Fury - Dt);
				if (Exposed > 0.f) { Rec.OpenFor += Dt; Exposed = std::fmax(0.f, Exposed - Dt); }
			}
		};
		// (a player mashes MashFor s, then stops: walks round to its side. Before the fix the beating's count was left at 4,
		// and with no further blow nothing cleared it)
		auto Run = [](bool bOld, float SwingEvery, float MashFor, float Seconds, Sim& X)
		{
			X.bOldRoute = bOld;
			X.Exposed = TF::TailOpenS;
			X.Fury = 3.f;
			X.Rec.Open();
			const float Dt = 1.f / 30.f;
			float NextSwing = 0.f, ClosedAt = -1.f;
			for (int K = 0; K < static_cast<int>(Seconds / Dt); ++K)
			{
				const float Now = 100.f + K * Dt;
				const bool bSwing = Now - 100.f >= NextSwing && Now - 100.f < MashFor;
				if (bSwing) NextSwing += SwingEvery;
				X.Tick(Now, Dt, bSwing);
				if (ClosedAt < 0.f && X.Exposed <= 0.f) ClosedAt = Now - 100.f;
			}
			return ClosedAt;
		};
		for (float Every : { 0.12f, 0.25f, 0.4f, 0.9f })
			for (float MashFor : { 1.5f, 2.5f, 20.f })
			{
				Sim X;
				const float Closed = Run(false, Every, MashFor, 20.f, X);
				const std::string E = " (a blow every " + std::to_string(Every).substr(0, 4) + " s for " + std::to_string(MashFor).substr(0, 4) + " s)";
				Check(Closed > 0.f && Closed <= TF::TailOpenS + 0.5f, "blows on the bared tail: it still closes on time, " + std::to_string(Closed) + " s" + E);
				Check(X.Fury <= 0.f, "its rage ran out with it" + E);
				Check(X.MostSkippedInRow <= 1 && X.Skipped <= X.Landed / BM::MaxHitsInRow + 1, "its own timers stop for one tick a beating at most (" + std::to_string(X.Skipped) + " ticks, " + std::to_string(X.Landed) + " blows)" + E);
				Check(X.MostInRow <= BM::MaxHitsInRow && !X.S.BeatingPending(), "no beating is left pending" + E);
				if (Every * 4.f < std::fmin(MashFor, BM::HitGap * 3.f)) Check(X.Rec.MostInRow >= BM::MaxHitsInRow, "the run reached the beating that froze it (" + std::to_string(X.Rec.MostInRow) + " in a row, " + std::to_string(X.Rec.Struck) + " blows)" + E);
				Check(std::fabs(X.Rec.OpenFor - TF::TailOpenS) < 0.2f, "the window's record is its 6 s" + E);
			}
		for (float Every : { 0.12f, 0.25f, 0.4f })
		{
			// the route before the fix, the same blows: it froze with its tail open
			Sim X;
			const float Closed = Run(true, Every, 1.3f, 30.f, X);
			Check(Closed < 0.f && X.Exposed > 0.f && X.S.BeatingPending(), "the old return before Decide froze it: the tail still open after 30 s (a blow every " + std::to_string(Every) + " s for 1.3 s)");
		}
		TF::Tail T; T.Open(); T.OpenFor = 6.f; T.Hit(1); T.Hit(4); T.Hit(2);
		Check(TF::TailClosedLine(T) == "ThornFight: the tail closes unpulled after 6.0 s (struck 3 times while it showed, most 4 in a row)", "the line a closed window logs");
		TF::Probe Pr; Pr.TailsClosed = 2; Pr.TailMostInRow = 4;
		Check(Has(TF::Summary(Pr, 0.5f), " tails_closed=2 tail_in_row=4"), "the summary carries the closed windows");
	}
	// ---- players-1223: a thumb that only strikes never won (102 and 79 defeats). After a defeat the blade does it too
	{
		const float Max = 1170.f;
		Check(!TF::BladeSags(0, 1e6f, Max) && !TF::BladeTears(0, true, 1000), "the first try, and Godslayer at any: blades alone neither bare the tail nor tear it");
		for (int L : { 1, 2 })
		{
			const std::string N = " (level " + std::to_string(L) + ")";
			Check(!TF::BladeSags(L, TF::CutForTail(L) * Max - 1.f, Max) && TF::BladeSags(L, TF::CutForTail(L) * Max, Max), "after a defeat enough cuts sag its stems" + N);
			Check(!TF::BladeTears(L, true, TF::BlowsToTear(L) - 1) && TF::BladeTears(L, true, TF::BlowsToTear(L)) && !TF::BladeTears(L, false, 1000), "and enough blows on the bared tail tear it, never a hidden one" + N);
			// (a thumb on ATTACK: a blow every 0.28 s; half a second to begin)
			Check(0.5f + TF::BlowsToTear(L) * 0.28f < TF::TailOpenS, "it can be done while the tail shows" + N);
			// the masher's measured cutting, 22 to 26 health a second: burning (two cooldowns between three burns) stays the quicker way
			Check(TF::CutForTail(L) * Max / 26.f > (TF::BurnsForTail - 1) * TF::FireCooldownS, "fire stays the quicker way" + N);
		}
		Check(TF::CutForTail(2) < TF::CutForTail(1) && TF::BlowsToTear(2) < TF::BlowsToTear(1), "more help after more defeats");
		// the masher, 45 s a try as measured before, 24 health a second, his torn strands kept: beaten within 6 tries, never at the first,
		// whether or not he chose Warrior
		namespace Hp = LGCore::Help;
		for (Hp::EFor F : { Hp::EFor::Full, Hp::EFor::Late, Hp::EFor::None })
		{
			TF::Memory M;
			int Try = 1;
			for (; Try <= 12 && M.Torn >= 0; ++Try)
			{
				const int L = Hp::Level(F, Try - 1);
				float T = 0.f, Cut = 0.f;
				int U = M.Torn;
				while (T < 45.f && U < TF::UnravelsToKill())
				{
					T += 0.28f; Cut += 24.f * 0.28f;
					if (!TF::BladeSags(L, Cut, Max)) continue;
					Cut = 0.f; ++U; T += 0.5f + TF::BlowsToTear(L) * 0.28f + (U < TF::UnravelsToKill() ? TF::FuryS : 0.f);
				}
				if (U >= TF::UnravelsToKill()) break;
				M.Pulled(U);
			}
			if (F == Hp::EFor::None) Check(Try > 12, "Godslayer: mashing never wins");
			else Check(Try > 1 && Try <= 6, "a masher wins within 6 tries, not at the first (" + std::to_string(Try) + ")");
		}
		Check(LGCore::PhoneWords(TF::Hint(TF::EHint::TailCut, 0, 0)) == "The stems sag: the knot's tail shows. Pull it (PULL) or strike it", "the line as the blade bares it: " + LGCore::PhoneWords(TF::Hint(TF::EHint::TailCut, 0, 0)));
	}
	// its rage never cuts the gap after its grab
	{
		Check(TF::RageCooldown(5.f, 0.f) == TF::FuryMinGap && TF::RageCooldown(0.4f, 0.f) == 0.4f, "raging: down to FuryMinGap, a shorter one kept");
		Check(TF::RageCooldown(TF::AfterGrabGap, TF::AfterGrabGap) == TF::AfterGrabGap && TF::RageCooldown(5.f, 1.6f) == 1.6f && TF::RageCooldown(5.f, 0.5f) == TF::FuryMinGap, "after its grab: never under what is left of AfterGrabGap");
		// the tick: a grab at t=0 sets both, then 2 s of rage ticks; the next attack waits the full 2 s
		float Cd = std::fmax(0.3f, TF::AfterGrabGap), Left = TF::AfterGrabGap, T = 0.f;
		while (Cd > 0.f && T < 5.f) { Cd -= 1.f / 30.f; Left = std::fmax(0.f, Left - 1.f / 30.f); Cd = TF::RageCooldown(Cd, Left); T += 1.f / 30.f; }
		Check(T >= TF::AfterGrabGap - 0.05f && T <= TF::AfterGrabGap + 0.1f, "raging, its next attack comes 2 s after the grab (" + std::to_string(T) + " s; it was 1)");
	}
	// every pull cycle tells a touch player what to do, in the phone's words
	{
		std::string All;
		bool bEach = true, bPhone = true;
		int Stacks = 0;
		for (int Unravels = 0; Unravels < TF::UnravelsToKill(); ++Unravels)
		{
			std::string Cycle;
			TF::EHint H;
			for (int Burn = 1; Burn <= TF::BurnsForTail; ++Burn)
			{
				Stacks = Burn == TF::BurnsForTail ? 0 : Burn;
				if (TF::HintOnBurn(Burn == TF::BurnsForTail, false, false, H)) Cycle += TF::Hint(H, Unravels, Stacks) + "\n";
			}
			Check(!TF::HintOnBurn(false, false, true, H), "no burn line over the tail's own");
			if (Unravels + 1 < TF::UnravelsToKill())
			{
				Cycle += TF::Hint(TF::EHint::Unravelled, Unravels + 1, 0) + "\n";
				if (TF::HintOnBurn(false, true, false, H)) Cycle += TF::Hint(H, Unravels + 1, 0) + "\n";
				Cycle += TF::Hint(TF::EHint::RageSpent, Unravels + 1, 0) + "\n";
			}
			const std::string Ph = LGCore::PhoneWords(Cycle);
			const bool bLast = Unravels + 1 == TF::UnravelsToKill();
			const std::string N = " (pull " + std::to_string(Unravels + 1) + ")";
			bEach = bEach && Has(Ph, "Burn it again (FIRE): 2 more") && Has(Ph, "Burn it again (FIRE): 1 more") && Has(Ph, "pull its tail (PULL)")
				&& (bLast || (Has(Ph, "Survive its rage, then burn it (FIRE)") && Has(Ph, "Its rage is spent: burn it (FIRE) 3 times") && Has(Ph, "fire can't sag its stems yet")));
			Check(bEach, "the cycle's lines on a phone: burn again, the tail, then its rage and burn again" + N + ":\n" + Ph);
			All += Cycle;
		}
		const std::string Phone = LGCore::PhoneWords(All);
		for (const char* Bad : { "(E)", "(F)", "PULL (PULL)", "FIRE (FIRE)", "(USE)" }) bPhone = bPhone && !Has(Phone, Bad);
		Check(bPhone, "no keyboard letter, no button named twice, never USE");
		Check(Has(All, "It unravels: 3 strands left") && Has(All, "It unravels: 2 strands left") && Has(All, "It unravels: one strand left"), "the strands left after each pull");
		Check(LGCore::PhoneWords(TF::Hint(TF::EHint::BladesHeld, 1, 0)) == "Blades can't finish it: burn it (FIRE), then pull its tail (PULL)", "blades at its hold: the way, in a phone's words");
		Check(LGCore::PhoneWords(TF::Hint(TF::EHint::TailShows, 0, 0), "HOOK") == "The stems sag: the knot's tail shows. Get to its side and pull its tail (HOOK)", "PULL reading HOOK names HOOK");
		Check(TF::HintOnBlade(40.f, 0.f, 9.f) && !TF::HintOnBlade(40.f, 40.f, 9.f) && !TF::HintOnBlade(40.f, 0.f, 3.f), "the blade line when it is held, once every 8 s");
		// the old line on a phone ("PULL (PULL)"), and keyboard lines unchanged off a phone's rules
		Check(LGCore::PhoneWords("Get to its side and PULL (E)") == "Get to its side and PULL", "a button named twice is named once");
		Check(LGCore::PhoneWords("Bow on the stone \xC2\xB7 hold E") == "Bow on the stone \xC2\xB7 hold USE" && LGCore::PhoneWords("Ring the bell \xC2\xB7 E") == "Ring the bell \xC2\xB7 USE" && LGCore::PhoneWords("Hook it \xC2\xB7 E)") == "Hook it \xC2\xB7 PULL)", "the old rules: hold E, a dot at the end, before a bracket");
		Check(LGCore::PhoneWords("Roll (Q) or burn (F)") == "Roll (hold DODGE) or burn (FIRE)", "(Q) and (F)");
	}
	// ---- the wiring
	{
		const std::string Src = Ue5 + "/LastGod/Source/LastGod/";
		const std::string Foes = ReadFile(Src + "Private/LGFoes.cpp"), En = ReadFile(Src + "Private/LGEnemy.cpp"), Mv = ReadFile(Src + "Private/LGBossMovesRuntime.cpp");
		const std::string Ch = ReadFile(Src + "Private/LGCharacter.cpp"), ChH = ReadFile(Src + "Public/LGCharacter.h"), EnH = ReadFile(Src + "Public/LGEnemy.h"), Bot = ReadFile(Src + "Private/LGChapterBot.cpp");
		Check(Has(Foes, "BurnedLeft = TF::BurnWindowS;") && Has(Foes, "++BurnStacks >= TF::BurnsForTail") && Has(Foes, "ExposedLeft = TF::TailOpenS;") && Has(Foes, "SetState(ELGFoeState::Stagger, TF::TailOpenS);"), "three burns: the tail for TailOpenS, it staggered");
		Check(Has(Foes, "return TF::Takes(Amount * 0.5f, Health->GetHealth(), Health->GetMaxHealth(), ThornProbe.Unravels, false);") && Has(Foes, "const float Cut = TF::Takes(Amount, Health->GetHealth(), Health->GetMaxHealth(), ThornProbe.Unravels, false);"), "burns and blades held by its strands");
		Check(Has(Foes, "if (ExposedLeft > 0.f && !IsDead() && (State == ELGFoeState::Idle || State == ELGFoeState::Chase || State == ELGFoeState::Windup || State == ELGFoeState::Strike || State == ELGFoeState::Recover))") && Has(Foes, "SetState(ELGFoeState::Stagger, ExposedLeft);"), "it stays staggered while the tail shows (b56g3: it struck through 2 windows of 5)");
		Check(Has(Foes, "FoeFront(this, By) < 180.f - TF::TakeFromDeg") && !Has(Foes, "FoeFront(this, By) < 100.f"), "the tail from its side");
		Check(Has(Foes, "Health->ApplyDamage(TF::Takes(Health->GetMaxHealth() * TF::UnravelShare, Health->GetHealth(), Health->GetMaxHealth(), ThornProbe.Unravels - 1, true));") && Has(Foes, "P->SpawnOrbs(By->GetActorLocation() + (GetActorLocation() - By->GetActorLocation()).GetSafeNormal2D() * 150.f, TF::HeartwoodOnPull, 1, 0);") && Has(Foes, "FuryLeft = TF::FuryS;"),
			"a pull: 30%, a heartwood orb, its rage");
		Check(Has(Foes, "ThornFight: tail pulled from %.0f deg at %.1f m, health %.0f/%.0f"), "each pull logged with its health");
		// the help after a defeat
		Check(Has(Foes, "const int32 Help = LGHelp::Level(this); Help > 0 && ExposedLeft <= 0.f && FuryLeft <= 0.f") && Has(Foes, "TF::BladeSags(Help, ThornCutSince, Health->GetMaxHealth())"), "the blade frays it by the help's level only, never while it rages");
		Check(Has(Foes, "LGCore::ThornFight::BladeTears(LGHelp::Level(this), true, ThornTail.Struck)) { ThornUnravel(Arin(), true); return true; }"), "blows on the bared tail tear it, by the help's level only");
		{
			const std::string Dir = ReadFile(Src + "Public/LGChapter.h"), Again = Body(ReadFile(Src + "Private/LGChapter.cpp"), "void ALGChapterDirector::Respawn()");
			Check(Has(Dir, "	LGCore::ThornFight::Memory ThornMemory;"), "the strands torn are the chapter director's: they go with the chapter (another one, a fresh start, the title)");
			Check(!Again.empty() && !Has(Again, "ThornMemory"), "and a defeat's retry, the same director, keeps them");
			Check(Has(Foes, "if (IsDead()) D->ThornMemory.Forget(); else D->ThornMemory.Pulled(ThornProbe.Unravels);"), "each pull remembered, forgotten when it dies");
			Check(Has(Mv, "D->ThornMemory.Torn") && Has(Mv, "ThornProbe.Unravels = Torn;") && Has(Mv, "Health->StandBackUp(TF::RiseHealth(Torn));"), "the next Thornwarden rises with them");
		}
		Check(Has(Foes, "TEXT(\"ThornFight: health %.0f/%.0f (%.0f%%) at %.1f s:") && Has(Foes, "LGCore::ThornFight::HealthStep(GetHealthFraction())"), "the health line each tenth");
		Check(Has(Foes, "if (FuryLeft > 0.f) Cooldown = LGCore::ThornFight::RageCooldown(Cooldown, ThornAfterGrabLeft);") && !Has(Foes, "Cooldown = FMath::Min(Cooldown, LGCore::ThornFight::FuryMinGap);") && Has(Foes, "ThornAfterGrabLeft = FMath::Max(0.f, ThornAfterGrabLeft - Dt);")
			&& Has(Mv, "ThornAfterGrabLeft = LGCore::ThornFight::AfterGrabGap;"), "the rage keeps a gap between its attacks, and the grab's 2 s");
		Check(Has(Foes, "TF::HintOnBurn(bOpens, bRaging, bWasOpen, Said)") && Has(Foes, "TF::Hint(TF::EHint::Unravelled, ThornProbe.Unravels, BurnStacks)") && Has(Foes, "LGCore::ThornFight::Hint(LGCore::ThornFight::EHint::RageSpent, ThornProbe.Unravels, BurnStacks)")
			&& Has(Foes, "TF::HintOnBlade(Amount, Cut, NowS - ThornBladeHintAt)") && !Has(Foes, "Hooks == 0) P->Toast(TEXT(\"Burn it again\")") && !Has(Foes, "and PULL (E)"), "every cycle's lines from ThornFight::Hint: burn again on each burn, the strands at each pull, its rage spent");
		Check(Has(Foes, "UE_LOG(LogLastGod, Log, TEXT(\"ThornFight: hint \\\"%s\\\"\"), *Line);"), "each line logged (the gate counts them)");
		Check(Has(Foes, "UTF8_TO_TCHAR(LGCore::ThornFight::TailClosedLine(ThornTail).c_str())") && Has(Foes, "ThornTail.Open();") && Has(Mv, "ThornTail.Hit(BossMovesState.InRow);"), "a window that closes unpulled is logged with the blows on it");
		// the routing the simulation above runs
		Check(Has(Mv, "In.bHoldStill = Kind == ELGFoeKind::Thornwarden && IsExposed();\n\tconst BMv::EMove M = BossMovesState.Decide(In, BossProfile);\n\tif (In.bHoldStill) return false;") && !Has(Mv, "if (Kind == ELGFoeKind::Thornwarden && IsExposed()) return false;"), "TickBossMoves holds the bared Thornwarden still through Decide, never before it");
		Check(Has(En, "(bBossProfileSet && BossMovesState.BeatingPending()))) { TickBossMoves(Dt, Dist, ToArin); return; }"), "ALGEnemy::Tick reads the same pending beating");
		// the true clock
		Check(Has(Mv, "if (Kind == ELGFoeKind::Thornwarden) ThornProbe.FightS += Dt;") && Body(Mv, "bool ALGEnemy::TickBossMoves(").find("ThornProbe.FightS += Dt;") < Body(Mv, "bool ALGEnemy::TickBossMoves(").find("if (BossMove != BMv::EMove::None)") && !Has(Foes, "ThornProbe.FightS += Dt;"),
			"its fight clock runs with the boss moves' own, before any move (a grab's time counted)");
		Check(Has(Foes, "(Kind == ELGFoeKind::Thornwarden ? LGCore::ThornFight::RegrowPerS : 5.f) * Dt"), "regrow at RegrowPerS");
		Check(Has(Foes, "if (Kind == ELGFoeKind::Thornwarden) { if (A->IsEvading() || bThornRolled) ++ThornProbe.Dodged; else ThornHitArin(A, LGCore::ThornFight::SlamDamage, true); }")
			&& Has(Foes, "if (Kind == ELGFoeKind::Thornwarden) { if (A->IsEvading() || bThornRolled) ++ThornProbe.Dodged; else ThornHitArin(A, LGCore::ThornFight::ThornsDamage, true); }")
			&& Has(Foes, "if (Kind == ELGFoeKind::Thornwarden) { if (A->IsEvading() || bThornRolled) ++ThornProbe.Dodged; else ThornHitArin(A, LGCore::ThornFight::SweepDamage, false); }"), "its slam, thorns and sweep at their own damage; a roll through them, or begun in their tell's last half second, takes nothing");
		Check(Has(Foes, "LGCore::ThornFight::RollBeats(State == ELGFoeState::Windup, Timer, RA->IsDodging())) bThornRolled = true;") && Has(En, "Duration = FMath::Max(Duration, LGCore::ThornFight::MinTell); bThornRolled = false; }"), "the roll is read each tick of the tell and forgotten at the next one");
		Check(Has(Foes, "ThornFight: Arin hit by its %s for %.0f at %.1f m (rolling %d), health %.0f"), "each blow on Arin logged");
		Check(Has(En, "if (Kind == ELGFoeKind::Thornwarden && NewState == ELGFoeState::Windup) { Duration = FMath::Max(Duration, LGCore::ThornFight::MinTell);"), "its wind-ups never under MinTell");
		Check(Has(Mv, "bThorn ? LGCore::ThornFight::GrabDamage : BMv::GrabDamage") && Has(Mv, "Cooldown = FMath::Max(Cooldown, LGCore::ThornFight::AfterGrabGap);"), "its grab at GrabDamage, a gap after it");
		Check(Has(Mv, "if (In.bHoldStill) return false;"), "no power move while the tail shows");
		Check(Has(Mv, "if ((Kind == ELGFoeKind::Mardun || Kind == ELGFoeKind::Thornwarden) && A->IsEvading()) bGrabRolled = true;"), "a roll anywhere in its grab's lunge beats it, as Mardun's (b56u: 10 of 12 rolls caught)");
		Check(Has(Mv, "ThornFight: caps: Arin's maximum health %.0f; its blows land slam %.0f, sweep %.0f, thorns %.0f, grab %.0f"), "the caps line at the fight's start");
		Check(Has(Body(Mv, "void ALGEnemy::LogBossSummary("), "LogThornSummary(Why);") && Has(En, "if (Kind == ELGFoeKind::Thornwarden && !bBossSummaryLogged) LogThornSummary(TEXT(\"end\"));"), "its summary with the boss summary, and as it leaves play");
		Check(Has(Ch, "ThornFight: PULL on the tail at %.1f m") && Has(Ch, "E->GetKind() == ELGFoeKind::Thornwarden && E->IsExposed() && !E->IsDead() && FVector::Dist2D(E->GetActorLocation(), GetActorLocation()) < LGCore::ThornFight::ReachM * 100.f"), "PULL takes the bared tail within ReachM, whatever is in his hand");
		Check(Has(ChH, "bool FireReady() const { return bFireUnlocked && FireCooldown <= 0.f; }") && Has(EnH, "bool IsRaging() const { return FuryLeft > 0.f; }"), "the bot's questions");
		Check(Has(Bot, "TF::OrbitStep(F.X, F.Y, P.X, P.Y, Yaw, Radius, 35.f, X, Y);") && Has(Bot, "TF::BotBurnNow(A->FireReady(), false, Foe->IsRaging())") && !Has(Bot, "Step % 9 == 0 && Dist < 9.f) { Tap(A, TEXT(\"IA_Surge\"))")
			&& !Has(Bot, "Foe->GetActorLocation() - Foe->GetActorForwardVector() * 420.f"), "the bot: round its side on a ring, burns when ready (no step counter, no walk through it)");
		Check(Has(Bot, "if (Foe->GetKind() == ELGFoeKind::Thornwarden && Foe->GrabCatchIn() >= 0.f)\n\t{\n\t\tif (Defend(A, Foe, Dist)) return;"), "the bot reads its grab's glow mid-string (b56v: 6 of 8 caught)");
		Check(Has(Bot, "Dist < StepReach && A->GetStamina() >= LGCore::ThornFight::BotStepStamina") && TF::BotStepStamina >= 46.f, "the bot keeps a roll for its grab (b56y: 10 of 10 caught, every roll spent on its blows)");
		Check(Has(Bot, "Foe->GrabCatchIn() <= LGCore::ThornFight::BotGrabJumpS && (A->GetStamina() < 23.f || A->IsDodging())") && Has(Bot, "Tap(A, TEXT(\"IA_Jump\"));") && Has(Bot, "jumps the Thornwarden's grab"), "with no roll left it jumps the grab");
		Check(Has(Bot, "side-step across the Thornwarden's %s at %.1f m") && Has(Bot, "Left <= 0.34f && Left > 0.02f"), "the bot side-steps its blows in their last third of a second");
	}

	std::printf("thorn fight tests: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed == 0 ? 0 : 1;
}
