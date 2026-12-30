// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// bosses keep moving and use power moves (LGCore/LGBossMoves): the profiles, the phase unlocks,
// the escape from a corner or a beating (never more than 4 blows in a row), the dodge, the power-move rotation, the gate's
// verdict, and the wiring in ALGEnemy. Run by Tests/run-tests.sh: boss-moves-tests <ue5>.
#include "LGCore/LGBossMoves.h"
#include "LGCore/LGDamageCurve.h"
#include "LGCore/LGFoeBrain.h"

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

using B = LGCore::BossMoves;

// a whole fight: Arin strikes every Every s from Start on, the boss loses health evenly over Seconds; a corner holds
// him (bWallBehind) until he repositions, and he backs into one again every CornerEvery s
static B::State Fight(const std::string& Boss, float Seconds, float Every, float CornerEvery, float DistM, int& PhaseReached)
{
	B::State S;
	const B::Profile P = B::ProfileFor(Boss);
	const float Dt = 1.f / 30.f;
	bool bWall = true;
	float NextBlow = 0.5f, NextCorner = CornerEvery, Busy = 0.f;
	unsigned Seed = 7;
	for (float T = 0.f; T < Seconds; T += Dt)
	{
		Seed = Seed * 1103515245u + 12345u;
		const float Roll = static_cast<float>((Seed >> 8) & 0xffff) / 65536.f;
		bool bStarts = false;
		if (T >= NextBlow && Busy <= 0.f) { NextBlow = T + Every; bStarts = true; S.OnHit(T); }
		if (T >= NextCorner) { bWall = true; NextCorner = T + CornerEvery; }
		B::Input In;
		In.Dt = Dt; In.Now = T; In.DistM = DistM; In.HealthFraction = 1.f - T / Seconds; In.bWallBehind = bWall;
		In.bFree = Busy <= 0.f; In.bArinAttackStarts = bStarts; In.Roll = Roll;
		S.Account(Dt, bWall, Busy <= 0.f);
		const B::EMove M = S.Decide(In, P);
		// (a reposition, a leap and a vanish all take him off the wall; a dodge and a grab do not)
		if (M == B::EMove::Reposition || M == B::EMove::LeapSmash || M == B::EMove::Vanish) bWall = false;
		// a move takes him out of reach of the blows for a while (a dodge 0.6 s, a reposition 1 s, a power move 2 s)
		if (M == B::EMove::Dodge) Busy = 0.6f;
		else if (M == B::EMove::Reposition) Busy = 1.f;
		else if (M != B::EMove::None) Busy = 2.f;
		Busy -= Dt;
		PhaseReached = S.Phase;
	}
	return S;
}

int main(int Argc, char** Argv)
{
	const std::string Ue5 = Argc > 1 ? Argv[1] : ".";
	// the profiles
	const B::Profile Veyr = B::ProfileFor("Veyr"), Mardun = B::ProfileFor("Mardun");
	Check(Veyr.bLeap && Veyr.First == B::EMove::LeapSmash, "the hammer boss (Veyr) leaps first");
	Check(B::ProfileFor("Veyr_v05").bLeap, "Veyr's older look is the same hammer boss");
	Check(!Mardun.bLeap && Mardun.bGrab && !Mardun.bVanish && Mardun.First == B::EMove::Grab, "Mardun grabs first, never leaps or vanishes (1.0.49 combat: his own dive is his one trip under the ice)");
	const B::Profile Thorn = B::ProfileFor("Thornwarden");
	// (LGCore/LGThornFight.h: the Thornwarden stands at its hearth: no escapes, no circling, no vanish; it grabs)
	Check(!Thorn.bLeap && Thorn.bGrab && !Thorn.bVanish && !Thorn.bEscapes && !Thorn.bCircle && Thorn.First == B::EMove::Grab, "the Thornwarden grabs, never leaps, vanishes, flees or circles");
	const B::Profile Other = B::ProfileFor("Somebody");
	Check(!Other.bLeap && Other.bGrab && Other.bVanish && Other.bEscapes && Other.First == B::EMove::Grab, "a boss without rules of his own grabs first and vanishes later, no leap");
	// the phases
	Check(B::PhaseFor(1.f) == 1 && B::PhaseFor(0.5f) == 2 && B::PhaseFor(0.2f) == 3, "the phases turn at 66% and 33%");
	Check(B::SpeedScale(3) > B::SpeedScale(2) && B::SpeedScale(2) > B::SpeedScale(1), "each phase is faster");
	Check(B::CooldownScale(3) < B::CooldownScale(1), "and its moves come sooner");
	Check(B::Unlocked(Veyr, B::EMove::LeapSmash, 1) && !B::Unlocked(Veyr, B::EMove::Grab, 1) && !B::Unlocked(Veyr, B::EMove::Vanish, 1), "phase 1: the hammer boss's leap only");
	Check(B::Unlocked(Veyr, B::EMove::Grab, 2) && !B::Unlocked(Veyr, B::EMove::Vanish, 2), "phase 2 adds the grab");
	Check(B::Unlocked(Veyr, B::EMove::Vanish, 3), "phase 3 adds the vanish");
	Check(!B::Unlocked(Mardun, B::EMove::LeapSmash, 3), "a boss without the leap never leaps");
	Check(B::Unlocked(Other, B::EMove::Vanish, 2) && !B::Unlocked(Other, B::EMove::Vanish, 1), "a grabber's vanish opens in phase 2");
	Check(!B::Unlocked(Thorn, B::EMove::Vanish, 3), "the Thornwarden never vanishes");
	Check(!B::Unlocked(Mardun, B::EMove::Vanish, 3), "Mardun never vanishes");
	// the fair windows
	Check(B::GrabCatches(2.f, false, 0.f) && !B::GrabCatches(2.f, true, 0.f) && !B::GrabCatches(3.f, false, 0.f) && !B::GrabCatches(2.f, false, 0.5f), "the grab: rolled, out of reach or jumped, it misses");
	Check(B::ShockHits(3.f, 0.f) && !B::ShockHits(5.f, 0.f) && !B::ShockHits(3.f, 0.6f), "the shockwave: out of the ring or in the air, it misses");
	Check(B::GrabTell >= 0.8f && B::LeapTell >= 0.7f && B::CueBefore >= 0.4f, "every power move shows its tell long enough to roll");
	// never more than 4 in a row
	{
		B::State S;
		bool bForced = false;
		for (int N = 0; N < 4; ++N) bForced = S.OnHit(1.f + 0.3f * N);
		Check(bForced && S.InRow == 4, "the fourth blow in a row forces the escape");
		B::Input In; In.Now = 2.f; In.Dt = 0.03f; In.bFree = false;
		Check(S.Decide(In, Veyr) == B::EMove::Reposition && S.InRow == 0, "even reeling, he gets out at the fourth blow");
		B::State G;
		G.OnHit(1.f); G.OnHit(3.f);
		Check(G.InRow == 1, "a gap over 1.2 s starts the count again");
	}
	// a corner: out within the grace
	{
		B::State S;
		B::Input In; In.Dt = 0.1f; In.bWallBehind = true; In.DistM = 2.f; In.Roll = 0.9f;
		B::EMove M = B::EMove::None;
		int Ticks = 0;
		for (; Ticks < 20 && M == B::EMove::None; ++Ticks) { In.Now = 0.1f * Ticks; S.Account(In.Dt, true, true); M = S.Decide(In, Veyr); }
		Check(M == B::EMove::Reposition && Ticks <= 7, "a wall at his back: he repositions within 0.5 s (" + std::to_string(Ticks) + " ticks)");
	}
	// the dodge
	{
		B::State S;
		B::Input In; In.Dt = 0.03f; In.Now = 1.f; In.DistM = 2.f; In.bArinAttackStarts = true; In.Roll = 0.1f;
		Check(S.Decide(In, Veyr) == B::EMove::Dodge, "a blow starting near him is dodged on a low roll");
		In.Now = 1.5f;
		Check(S.Decide(In, Veyr) != B::EMove::Dodge, "not again inside the dodge's cooldown");
		In.Now = 5.f; In.DistM = 6.f;
		Check(S.Decide(In, Veyr) != B::EMove::Dodge, "nor from a blow out of reach");
	}
	// whole fights: each boss passes its own gate under a steady beating
	for (const char* Boss : { "Veyr", "Mardun", "Thornwarden", "Drowned" })
	{
		int Phase = 1;
		const B::State S = Fight(Boss, 150.f, 0.35f, 9.f, 4.f, Phase);
		const std::string V = B::Verdict(B::ProfileFor(Boss), S.C, Phase);
		Check(V.empty(), std::string(Boss) + ": a 150 s fight passes the boss gate (" + V + ") " + B::Summary(Boss, S.C, Phase));
		Check(S.C.MaxInRow <= B::MaxHitsInRow, std::string(Boss) + ": never struck more than 4 times in a row");
	}
	// the gate fails a boss that stands still
	{
		B::Counts C; C.FightS = 100.f; C.CorneredS = 30.f; C.MaxInRow = 9;
		const std::string V = B::Verdict(Veyr, C, 3);
		Check(Has(V, "in a row") && Has(V, "cornered") && Has(V, "moved") && Has(V, "leap") && Has(V, "grab") && Has(V, "vanish"), "the gate names everything a still boss misses: " + V);
		Check(Has(B::Summary("Veyr", C, 3), "BossMoves: Veyr summary repositions=0") && Has(B::Summary("Veyr", C, 3), "cornered_pct=30.0"), "the summary line the gate reads");
	}
	// the wiring
	const std::string Src = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGEnemy.cpp");
	const std::string Moves = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGBossMovesRuntime.cpp");
	Check(Has(Src, "TickBossMoves(Dt, Dist, ToArin)"), "ALGEnemy::Tick runs the boss moves for every boss");
	Check(Has(Src, "NoteBossStruck();") && Has(Moves, "BossMovesState.OnHit("), "a blow on a boss is counted");
	Check(Has(Moves, "BMv::Summary(") && Has(Moves, "UE_LOG"), "the summary is logged for the gate");
	// (the Shipping unity build puts this file beside LGBenchmark.cpp's namespace B = LGCore::Bench: no bare B here)
	Check(!Has(Moves, "using B =") && !Has(Moves, " B::"), "no alias B to clash with LGBenchmark.cpp in the unity build");
	Check(Has(Moves, "GrabCatches(") && Has(Moves, "ShockHits("), "the grab and the shockwave use the fair windows");
	// the first power move's time was compared with the world's clock (long past 4 s): Veyr leapt on his first frame
	Check(Has(Moves, "if (Kind == ELGFoeKind::Veyr && VeyrFairOn()) BossMovesState.PowerReady = GetWorld()->GetTimeSeconds() + LGCore::VeyrFight::FirstLeap(LGHelp::For(this));"), "Veyr's first leap counts from the start of the fight, a retry's too");
	{
		const std::string Code = "TickVeyrDodge();";
		Check(Src.find(Code) != std::string::npos && Src.find(Code) < Src.find("InBossMove() || (bBossProfileSet && BossMovesState.BeatingPending())"), "DODGE is lit before the leap and the grab too: asked before the boss moves return");
	}
	{
		// with the first leap held back: no power move before it, one after it
		B::State St;
		St.PowerReady = 100.f + 9.f;
		B::Input In;
		In.bFree = true; In.DistM = 6.f; In.Dt = 0.05f;
		int Early = 0, Later = 0;
		for (float T = 100.f; T < 125.f; T += 0.05f)
		{
			In.Now = T;
			const B::EMove M = St.Decide(In, Veyr);
			if (M == B::EMove::LeapSmash || M == B::EMove::Grab || M == B::EMove::Vanish) (T < 109.f ? Early : Later)++;
		}
		Check(Early == 0 && Later > 0, "no power move in the first 9 s, then they come (" + std::to_string(Later) + ")");
	}
	{
		const size_t Sig = Src.find("bool ALGEnemy::TickSignature("), Done = Src.find("done, the fight starts", Sig);
		Check(Sig != std::string::npos && Done != std::string::npos && Has(Src.substr(Sig, Done - Sig), "Tok->DelayAttacks(LGCore::VeyrFight::FirstSwing);"), "on the first meeting too his first swing waits from the end of his show of force");
		Check(Has(ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGCharacter.cpp"), "(Stamina < DodgeCost && !DodgeAskedNow(this))"), "a DODGE the game itself asks for rolls, however tired he is");
	}
	Check(Has(Moves, "lg.BossMoves"), "the store-safe switch to play a boss as before (bisect)");
	Check(Has(Src, "LogBossSummary(TEXT(\"death\"))"), "a boss's death logs the fight's summary");
	Check(Has(Src, "BossMovesState.InRow >= LGCore::BossMoves::MaxHitsInRow && GetWorld()->GetTimeSeconds() - BossMovesState.LastHit <= LGCore::BossMoves::HitGap) return true;"), "a fifth blow in a row passes through him (TryDefend)");
	Check(Has(Src, "InBossMove() || (bBossProfileSet && BossMovesState.BeatingPending())"), "the forced escape runs before the Veyr phases");
	{
		// held still (the Thornwarden's bared tail), nothing starts and a beating is cleared, never left pending
		LGCore::BossMoves::State St;
		for (int K = 0; K < 4; ++K) St.OnHit(10.f + 0.2f * K);
		LGCore::BossMoves::Input Hold; Hold.Now = 10.7f; Hold.bFree = false; Hold.bHoldStill = true;
		Check(St.BeatingPending() && St.Decide(Hold, LGCore::BossMoves::ProfileFor("Thornwarden")) == LGCore::BossMoves::EMove::None && !St.BeatingPending() && St.InRow == 0, "held still: no move, the beating cleared");
		LGCore::BossMoves::State Es;
		for (int K = 0; K < 4; ++K) Es.OnHit(10.f + 0.2f * K);
		Hold.bFree = true;
		Check(Es.Decide(Hold, LGCore::BossMoves::Profile{}) == LGCore::BossMoves::EMove::None && !Es.BeatingPending() && Es.C.Repositions == 0, "an escaping boss held still does not escape either, and is cleared");
	}
	{
		// his rest after a blow is Arin's to the end, whatever would have made him leave
		using BM = LGCore::BossMoves;
		for (const char* Who : { "Veyr", "Mardun", "Thornwarden" })
			for (float Hp : { 1.f, 0.5f, 0.2f }) for (float Roll : { 0.f, 0.3f, 0.9f })
			{
				const BM::Profile P = BM::ProfileFor(Who);
				BM::State St, Was;
				BM::Input In;
				In.Dt = 0.02f; In.DistM = 2.f; In.HealthFraction = Hp; In.Roll = Roll; In.bFree = true;
				int Blows = 0, Left = 0, Burst = 0;
				for (int I = 0; I < 75; ++I) // (1.5 s, a blow every 0.3 s)
				{
					In.Now = 20.f + 0.02f * static_cast<float>(I);
					In.bArinAttackStarts = I % 15 == 0;
					if (I % 15 == 8) { St.OnHit(In.Now); Was.OnHit(In.Now); ++Blows; }
					In.bOpening = true;
					const BM::EMove Mv = St.Decide(In, P);
					if (Mv == BM::EMove::Burst) ++Burst; else if (Mv != BM::EMove::None) ++Left;
					Check(P.bBurst || !St.BeatingPending(), "the opening: a beating never waits, so the next blow lands");
				}
				Check(Blows == 5 && Left == 0 && (Burst == 0 || P.bBurst), std::string("the opening: he does not leave it: ") + Who);
				// and the moment it is over he may go
				In.bOpening = false;
				In.Now += 0.02f;
				In.bArinAttackStarts = false;
				In.DistM = 5.f;
				const BM::EMove After = St.Decide(In, P);
				Check(!P.bEscapes || After != BM::EMove::None, std::string("after it he moves again: ") + Who);
			}
		BM::State St;
		BM::Input In; In.Now = 20.f; In.DistM = 2.f; In.bFree = true;
		for (int K = 0; K < 3; ++K) St.OnHit(19.f + 0.3f * static_cast<float>(K));
		Check(St.Decide(In, BM::ProfileFor("Veyr")) != BM::EMove::None, "without the rule three blows in two seconds still move him (lg.FoeOpenings 0)");
	}
	Check(Has(Src, "if (IsBoss() && !bBossSummaryLogged)"), "a boss felled outside Die (Pyre Bind) logs its summary");
	std::printf("boss moves: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
