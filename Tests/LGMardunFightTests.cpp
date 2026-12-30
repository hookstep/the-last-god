// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the Drowned King's fight (LGCore/LGMardunFight):
// the phases, the damage he takes, the link, his strings, the burst, the dive (the capsule on the ice, only the body sinks),
// the prompted beatdown that ends him (never stalls, a missed prompt lands weaker), the probe and its gate, and the wiring
// in ALGEnemy. Run by Tests/run-tests.sh: mardun-fight-tests <ue5>.
#include "LGCore/LGPhone.h"
#include "LGCore/LGMardunFight.h"
#include "LGCore/LGBossMoves.h"
#include "LGCore/LGFeet.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <set>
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

using M = LGCore::MardunFight;
using BM = LGCore::BossMoves;

// runs the beatdown with a thumb: Press on TAP, Swipe on SWIPE, hold on HOLD (bAnswer), or nothing; returns the seconds
static float RunFinish(M::Finish& F, bool bAnswer, int& Killed, int& Ended)
{
	const float Dt = 1.f / 60.f;
	float T = 0.f;
	Killed = Ended = 0;
	bool bHolding = false;
	for (; T < 30.f && F.Active(); T += Dt)
	{
		if (bAnswer && F.PromptUp() && F.T >= 0.2f)
		{
			const M::EPrompt P = F.Current().Prompt;
			if (P == M::EPrompt::Tap) F.Press();
			else if (P == M::EPrompt::Swipe) F.Swipe();
			else if (!bHolding) { F.Press(); bHolding = true; }
		}
		const M::EEvent E = F.Tick(Dt);
		if (E == M::EEvent::Swing && bHolding) { F.Release(); bHolding = false; }
		if (E == M::EEvent::Killed) ++Killed;
		if (E == M::EEvent::Ended) ++Ended;
	}
	return T;
}

int main(int Argc, char** Argv)
{
	const std::string Ue5 = Argc > 1 ? Argv[1] : ".";
	// ---- the phases and the damage he takes ----
	Check(M::PhaseFor(1.f) == 1 && M::PhaseFor(0.51f) == 1 && M::PhaseFor(0.49f) == 2 && M::PhaseFor(0.2f) == 3, "three phases, turning at half health and a quarter (r2: the second phase at 50%)");
	Check(M::FinishAt > 0.f && M::FinishAt < M::Phase3At, "he breaks inside his third phase");
	Check(M::Takes(true, false) > M::Takes(false, false) && M::Takes(false, false) > M::Takes(false, true), "frozen he takes the most, fire the least");
	Check(M::TakesNormal > 0.3f, "a blow on him counts for more than 1.0.48's 0.3");
	// ---- the link: soon, and more often as he weakens ----
	Check(M::FirstLinkAt <= 5.f, "the link first glows within 5 s of the fight");
	Check(M::LinkEvery(3) < M::LinkEvery(2) && M::LinkEvery(2) < M::LinkEvery(1) && M::LinkEvery(1) <= 9.f, "the link comes back sooner each phase (9 s at most)");
	Check(M::LinkOpenSeconds >= 3.5f, "and stays open long enough to throw the chain");
	// ---- his blows: telegraphed, harder each phase ----
	Check(M::SlamWindup * M::WindupScale(3) >= 0.85f && M::SweepWindup * M::WindupScale(3) >= 0.7f, "even in phase 3 an opener winds up 0.7 s or more");
	Check(M::StringWindup >= 0.55f, "a string's next blow still shows its tell");
	Check(M::WindupScale(1) > M::WindupScale(2) && M::WindupScale(2) > M::WindupScale(3), "each phase winds up quicker");
	{
		std::set<std::string> P1, P2;
		int Max1 = 0, Max2 = 0, Max3 = 0;
		for (int A = 0; A < 12; ++A)
		{
			P1.insert(M::Opener(1, A));
			P2.insert(M::Opener(2, A));
			Max1 = std::max(Max1, M::StringFor(1, A));
			Max2 = std::max(Max2, M::StringFor(2, A));
			Max3 = std::max(Max3, M::StringFor(3, A));
		}
		Check(!P1.count("wave") && P1.count("slam") && P1.count("sweep"), "phase 1: slam and sweep, no wave");
		Check(P2.count("wave") > 0, "phase 2 adds the wave");
		Check(Max1 == 1 && Max2 == 2 && Max3 == 3, "strings: 1 blow in phase 1, 2 in phase 2, 3 in phase 3");
		Check(std::string(M::FollowUp("sweep")) == "slam" && std::string(M::FollowUp("slam")) == "sweep", "a string alternates sweep and slam");
		Check(M::RecoverSeconds(3) < M::RecoverSeconds(1), "he recovers quicker as he weakens");
	}
	// ---- the burst: his answer to a beating, fair to roll or jump ----
	Check(M::BurstHits(3.f, 0.f, false) && !M::BurstHits(5.f, 0.f, false) && !M::BurstHits(3.f, 0.8f, false) && !M::BurstHits(3.f, 0.f, true), "the burst: out of the ring, in the air or mid-roll, it misses");
	Check(M::BurstTell >= 0.7f, "the burst's ring shows 0.7 s before it");
	{
		const BM::Profile P = BM::ProfileFor("Mardun");
		Check(!P.bEscapes && !P.bCircle && !P.bVanish && P.bBurst && P.bGrab, "Mardun stands and fights: no escapes, no circling, no vanish; the burst and the grab");
		BM::State S;
		for (int N = 0; N < 4; ++N) S.OnHit(1.f + 0.3f * N);
		BM::Input In; In.Now = 2.f; In.Dt = 0.03f; In.bFree = true; In.DistM = 2.f; In.Roll = 0.9f;
		Check(S.Decide(In, P) == BM::EMove::Burst && S.InRow == 0, "a fourth blow in a row while he is free: the burst, never a reposition");
		for (int N = 0; N < 4; ++N) S.OnHit(3.f + 0.3f * N);
		In.Now = 4.2f;
		Check(S.Decide(In, P) == BM::EMove::None && S.InRow == 0, "not again inside BurstEvery: he takes it");
		BM::State R;
		for (int N = 0; N < 4; ++N) R.OnHit(1.f + 0.3f * N);
		In.Now = 2.f; In.bFree = false;
		Check(R.Decide(In, P) == BM::EMove::None && R.InRow == 0, "reeling or frozen he takes the string (no escape, no burst)");
		BM::State W;
		BM::Input Wall; Wall.Dt = 0.1f; Wall.bWallBehind = true; Wall.DistM = 2.f; Wall.bFree = true; Wall.Roll = 0.9f;
		BM::EMove Got = BM::EMove::None;
		for (int K = 0; K < 30 && Got == BM::EMove::None; ++K) { Wall.Now = 0.1f * K; W.Account(Wall.Dt, true, true); Got = W.Decide(Wall, P); }
		Check(Got != BM::EMove::Reposition && Got != BM::EMove::Dodge, "a wall at his back does not send him away");
		BM::Counts C; C.FightS = 80.f; C.Repositions = 1;
		Check(Has(BM::Verdict(P, C, 3), "fled"), "the boss gate fails a Mardun who repositions");
		C.Repositions = 0; C.Bursts = 0;
		Check(Has(BM::Verdict(P, C, 3), "burst"), "and one who never answers a beating");
		Check(BM::ProfileFor("Veyr").bEscapes && BM::ProfileFor("Veyr").bCircle, "every other boss keeps its moves");
		// (LGCore/LGThornFight.h: the Thornwarden stands at its hearth too, Tests/LGThornFightTests.cpp holds the rest)
		Check(!BM::ProfileFor("Thornwarden").bEscapes && !BM::ProfileFor("Thornwarden").bCircle && !BM::ProfileFor("Thornwarden").bVanish, "the Thornwarden stands and fights");
		Check(Has(BM::Summary("Mardun", C, 3), "bursts=0"), "the summary line counts the bursts");
	}
	// ---- the dive: the body sinks and rises, the capsule stays; a ring marks the spot before he rises ----
	{
		M::Dive D;
		D.Start();
		Check(D.Active() && !D.Hidden() && D.SinkCm() == 0.f, "the dive starts on the ice, seen");
		float T = 0.f, MaxSink = 0.f, HiddenS = 0.f, MarkS = 0.f;
		bool bOrder = true;
		M::EDive Last = M::EDive::Sink;
		const float Dt = 1.f / 30.f;
		for (; T < 10.f && D.Active(); T += Dt)
		{
			const M::EDive E = D.Tick(Dt);
			if (E != M::EDive::None) { bOrder &= static_cast<int>(E) == static_cast<int>(Last) + 1; Last = E; }
			MaxSink = std::max(MaxSink, D.SinkCm());
			if (D.Hidden()) HiddenS += Dt;
			if (D.MarkUp()) MarkS += Dt;
		}
		Check(bOrder && Last == M::EDive::Done, "sink, under, mark, rise, done: in that order");
		Check(std::fabs(T - D.Total()) < 0.1f && D.Total() <= 3.2f, "the whole dive takes " + std::to_string(D.Total()) + " s (3.2 at most)");
		Check(MaxSink >= 200.f && D.SinkCm() == 0.f, "he goes under (2 m+) and comes back up to the ice exactly");
		Check(HiddenS <= M::DiveUnder + M::DiveMark + 0.1f, "gone only while under and marked");
		Check(M::DiveMark >= 0.8f && MarkS >= 1.3f, "the ring marks where he rises 0.8 s+ before he is up, and stays through the rise");
		Check(M::DiveAheadM >= 2.5f && M::DiveAheadM <= 4.f, "he rises in front of Arin, 2.5-4 m out");
	}
	// ---- the beatdown ----
	{
		std::set<std::string> Clips;
		std::set<int> Prompts;
		for (int I = 0; I < M::Beats(); ++I) { Clips.insert(M::BeatAt(I).Clip); Prompts.insert(static_cast<int>(M::BeatAt(I).Prompt)); }
		Check(M::Beats() >= 2 && M::Beats() <= 4, "2-4 blows");
		Check(static_cast<int>(Clips.size()) == M::Beats(), "each blow its own hammer clip");
		Check(Prompts.size() == 3, "TAP, SWIPE and HOLD all asked for");
		Check(M::BeatAt(M::Beats() - 1).Len > M::BeatAt(0).Len && M::BeatAt(M::Beats() - 1).Shake > M::BeatAt(0).Shake, "the last blow is the heaviest");
		for (int I = 0; I < M::Beats(); ++I) Check(M::BeatAt(I).HitAt > 0.f && M::BeatAt(I).HitAt < M::BeatAt(I).Len, std::string("blow ") + M::BeatAt(I).Clip + " lands inside its swing");

		M::Finish F;
		int Killed = 0, Ended = 0;
		Check(F.Start(false) == M::EEvent::Started && F.Active() && !F.PromptUp(), "it starts on his break (no prompt yet)");
		float Secs = RunFinish(F, true, Killed, Ended);
		Check(Killed == 1 && Ended == 1 && !F.Active(), "answered: the last blow kills him once and the scene ends");
		Check(F.Shown == M::Beats() && F.Landed == M::Beats() && F.Weak == 0, "every prompt shown and landed (" + std::to_string(F.Landed) + ")");
		Check(Secs < 8.f, "answered it takes " + std::to_string(Secs) + " s");

		M::Finish N;
		N.Start(false);
		Secs = RunFinish(N, false, Killed, Ended);
		const float Bound = M::IntroSeconds + M::Beats() * (M::PromptWindow + 1.4f) + M::KillHold;
		Check(Killed == 1 && Ended == 1 && N.Weak == M::Beats() && N.Landed == 0, "no thumb at all: each window runs out, the blow falls weaker, he still dies");
		Check(Secs <= Bound, "never stalls: ends in " + std::to_string(Secs) + " s (" + std::to_string(Bound) + " at most)");

		M::Finish A;
		A.AutoMiss = 1;
		A.Start(true);
		RunFinish(A, false, Killed, Ended);
		Check(A.Landed == M::Beats() - 1 && A.Weak == 1 && Killed == 1, "the bot's thumb passes all but the one it lets run out");

		M::Finish H;
		H.Start(false);
		for (int K = 0; K < 200 && !H.PromptUp(); ++K) H.Tick(0.02f);
		H.Press(); // TAP
		for (int K = 0; K < 200 && !H.PromptUp(); ++K) H.Tick(0.02f);
		Check(H.Current().Prompt == M::EPrompt::Swipe && H.Press() == M::EEvent::None && H.PromptUp(), "a tap does not pass the SWIPE");
		Check(H.Swipe() == M::EEvent::Swing, "the swipe (DODGE on a pad) does");
		for (int K = 0; K < 200 && !H.PromptUp(); ++K) H.Tick(0.02f);
		Check(H.Current().Prompt == M::EPrompt::Hold && H.Fill() == 0.f, "the HOLD's meter starts empty");
		H.Press();
		H.Tick(0.1f);
		Check(H.Fill() > 0.f && H.Fill() < 1.f && H.PromptUp(), "it fills while held");
		H.Release();
		Check(H.Fill() == 0.f, "let go early, it empties: hold again");
		H.Press();
		M::EEvent E = M::EEvent::None;
		for (int K = 0; K < 40 && E != M::EEvent::Swing; ++K) E = H.Tick(0.02f);
		Check(E == M::EEvent::Swing && H.Landed == 3, "held HoldNeed, the blow swings");
		Check(H.TimeScale() == 1.f, "the blows run at full speed");
		for (int K = 0; K < 200 && !H.PromptUp(); ++K) H.Tick(0.02f);
		Check(H.TimeScale() < 0.5f && H.Left() > 0.9f, "a prompt slows the world and its window starts full");
		H.Tick(M::PromptWindow * 0.5f);
		Check(H.Left() > 0.4f && H.Left() < 0.6f, "and runs down with real time");
	}
	// ---- the probe and its gate ----
	{
		M::Probe P;
		for (int K = 0; K < 30 * 70; ++K) P.Frame(1.f / 30.f, 3.f, true, 2.f, false, false, false, "chase");
		for (int K = 0; K < 30 * 3; ++K) P.Frame(1.f / 30.f, 3.f, true, -250.f, false, true, false, "dive");
		P.Attacks = 14; P.Shown = 4; P.bFinished = true; P.StandGapCm = 12.f;
		Check(std::fabs(P.FightS - 73.f) < 0.1f && P.NearPct() > 99.f && P.MaxOffCm < 3.f, "the dive's sink is not counted against his feet");
		Check(M::Verdict(P).empty(), "a 73 s fight in reach with his feet on the ice passes: " + M::Verdict(P));
		M::Probe Q = P;
		Q.Frame(1.f / 30.f, 3.f, true, -40.f, false, false, true, "air");
		Check(Q.MaxBelowCm >= 40.f && Has(M::Verdict(Q), "under it"), "feet under the floor fail it, even in the air");
		M::Probe R = P;
		R.Frame(1.f / 30.f, 3.f, true, 120.f, false, false, true, "leap");
		Check(R.MaxOffCm < 3.f, "over the floor in the air (a leap) is not a fault");
		R.Frame(1.f / 30.f, 3.f, true, 20.f, false, false, false, "recover@12s");
		Check(R.MaxOffCm >= 20.f && R.OffFrames == 1 && R.MaxOffWhat == "recover@12s" && Has(M::Verdict(R), "off the floor"), "20 cm over the floor on the ground fails it and names the moment");
		M::Probe Long = P;
		Long.FightS = 140.f;
		Check(Has(M::Verdict(Long), "the fight took"), "a 140 s fight fails it");
		M::Probe NoEnd = P;
		NoEnd.bFinished = false;
		Check(Has(M::Verdict(NoEnd), "no finisher"), "a fight that ends without the beatdown fails it");
		// the beatdown's stand: its blows land with no reach check, so Arin short of his mark at the first prompt swings at
		// air metres from him while the lens frames the pair (LGMardunRuntime.cpp TickMardunFinish; Tools/mardun_gate.py)
		Check(M::StandGapMaxCm > 0.f && M::StandGapMaxCm <= 60.f, "Arin within 60 cm of his stand mark at the first prompt");
		M::Probe Short = P;
		Short.StandGapCm = 180.f;
		Check(Has(M::Verdict(Short), "stand mark"), "1.8 m short of his stand mark at the first prompt fails it");
		Short.StandGapCm = M::StandGapMaxCm;
		Check(M::Verdict(Short).empty(), "on the bound passes it");
		M::Probe Unmeasured = P;
		Unmeasured.StandGapCm = -1.f;
		Check(Has(M::Verdict(Unmeasured), "no stand gap"), "a beatdown that showed prompts with no stand gap measured fails it");
		M::Probe NoPrompt = P;
		NoPrompt.Shown = 0; NoPrompt.bFinished = false; NoPrompt.StandGapCm = -1.f;
		Check(!Has(M::Verdict(NoPrompt), "stand"), "no prompt shown, no stand to judge");
		const std::string S = M::Summary("Mardun", P);
		for (const char* K : { "MardunFight: Mardun summary", "fight_s=73.0", "near_pct=", "apm=", "feet_max_off_cm=", "feet_max_below_cm=", "prompts_shown=4", "prompts_landed=", "finished=1", "stand_gap_cm=12.0" })
			Check(Has(S, K), std::string("the summary has ") + K);
	}
	// ---- r2 ----
	{
		// his pace is his own: a gap after every attack a thumb can use (r1 under lg.FoeAggro 2 left 0.25 s)
		for (int Ph = 1; Ph <= 3; ++Ph)
			for (int D = 0; D <= 2; ++D)
			{
				Check(M::Windup(M::SweepWindup, Ph, D) >= M::MinWindup && M::Windup(M::StringWindup, Ph, D) >= M::MinWindup, "every wind-up shows 0.65 s or more (phase " + std::to_string(Ph) + ", difficulty " + std::to_string(D) + ")");
				Check(M::Recover(Ph, D) / M::TimeDilation(Ph) >= 0.7f, "and 0.7 s or more after every attack (phase " + std::to_string(Ph) + ", difficulty " + std::to_string(D) + ")");
			}
		Check(M::Windup(M::SlamWindup, 1, 2) < M::Windup(M::SlamWindup, 1, 0) && M::Recover(1, 2) < M::Recover(1, 0), "Godslayer quicker than Story");
		Check(M::TimeDilation(1) == 1.f && M::TimeDilation(2) > 1.f && M::TimeDilation(2) <= 1.15f, "raging (half health) a little quicker, not r1's 1.3");
		// the damage he takes: open after his slam or a parry, behind him after a roll through his legs
		Check(M::Takes(false, false, true) > M::Takes(false, false) && M::Takes(false, false, false, true) > M::Takes(false, false), "open, or struck from behind, he takes more");
		Check(M::Takes(true, false) >= M::Takes(false, false, true), "the hook's freeze stays the best window");
		Check(M::TakesNormal >= 0.5f, "blades alone always move the fight on (half a blow, 1.0.48 took 0.3)");
		Check(M::HealthScale >= 1.5f && M::HealthScale <= 2.2f, "his health raised for a 2-3 minute duel (r1's died in 72 s to the average thumb)");
		// the damage he deals: a few blows from full, never four in a row from r1's 25-28
		Check(M::SlamDamage * 1.25f <= 13.f && M::LeapDamage * 1.25f <= 13.f && M::SweepDamage * 1.25f <= 10.f && M::GrabDamage * 1.25f <= 10.f && M::BurstDamage * 1.25f <= 10.f, "on Warrior his blows take 10-13 of Arin's 100, not r1's 25-28 (avg-after-3: at 13-16 the average thumb fell three times)");
		Check(M::SlamDamage * 1.25f >= 10.f && M::GrabDamage * 1.25f >= 8.f, "and still hurt: eight to ten blows down Arin on Warrior");
		// his blows reach what they show and nothing further: never a swing at air
		Check(M::InReach("slam", 4.5f) && !M::InReach("slam", 4.8f) && M::InReach("sweep", 5.f) && M::InReach("wave", 8.5f), "each blow its own reach (slam 4.6, sweep 5.2, wave 9 m)");
		Check(M::Lands("slam", 3.f, 20.f, 0.f) && !M::Lands("slam", 3.f, 120.f, 0.f) && !M::Lands("slam", 3.f, 20.f, 1.f), "the slam lands in front, not behind him or over a jump");
		Check(M::Parryable("sweep") && !M::Parryable("slam") && !M::Parryable("wave"), "the amber sweep is the one to parry; red is to get out of");
		// the wave reached no player on a phone before; now that it does it is seen in time, stepped out of, and light
		{
			Check(M::Lands("wave", 3.f, 0.f, 0.f) && M::Lands("wave", 8.5f, 0.f, 0.f) && !M::Lands("wave", 9.1f, 0.f, 0.f) && !M::Lands("wave", 5.f, 0.f, 0.7f), "the wave lands down its whole line, a jump goes over it");
			Check(std::fabs(M::AsideM(5.f, 30.f) - 2.5f) < 0.01f && M::AsideM(5.f, 0.f) == 0.f, "so many metres beside his line");
			bool bLane = true;
			for (float Dist = 0.5f; Dist < 9.f; Dist += 0.25f)
				for (float Off = 0.f; Off < 180.f; Off += 1.f) if (M::Lands("wave", Dist, Off, 0.f)) bLane = bLane && M::AsideM(Dist, Off) < M::WaveHalfM && Off < M::WaveArcDeg;
			Check(bLane, "and nowhere beside the lane that is drawn");
			// (Arin runs 6 m/s; a thumb answers in half a second: a lane's half is behind him well before it comes)
			float Shortest = 9.f;
			for (int Ph = 2; Ph <= 3; ++Ph) for (int Diff = 0; Diff <= 2; ++Diff) Shortest = std::min(Shortest, M::Windup(M::WaveWindup, Ph, Diff));
			Check(Shortest >= 1.f && M::WaveLockS >= 2.f * M::WaveHalfM / 6.f && M::WaveLockS < Shortest, "a second's warning on every difficulty (" + std::to_string(Shortest) + " s), and for its last part the line stands still long enough to run out of it twice");
			Check(M::WaveDamage * 1.25f <= 4.f && M::WaveDamage * 3.f <= M::SlamDamage, "under half of what a slam takes: three waves count for one slam at the most");
		}
		Check(M::OpenAfterSlam(1) >= 1.f && M::OpenAfterSlam(3) >= 1.f && M::ParryOpen >= 1.2f && M::LeapRecover >= 1.f, "an opening after the slam, a parry, a leap: a second or more each");
		// distance is never safe
		{
			M::Pursuit P;
			float Now = 100.f, FirstLeap = -1.f;
			int Leaps = 0, Waves = 0, Charges = 0;
			for (int K = 0; K < 30 * 60; ++K, Now += 1.f / 30.f)
			{
				const M::EReach R = P.Tick(1.f / 30.f, Now, 10.f, 1);
				if (R == M::EReach::Leap) { ++Leaps; if (FirstLeap < 0.f) FirstLeap = Now - 100.f; }
				Waves += R == M::EReach::Wave;
				Charges += R == M::EReach::Charge;
			}
			Check(FirstLeap >= 0.f && FirstLeap <= 1.5f, "kept 10 m off, he leaps within 1.5 s (" + std::to_string(FirstLeap) + ")");
			Check(Leaps >= 11 && Leaps <= 13, "and every 5 s after it in phase 1 (" + std::to_string(Leaps) + " in a minute)");
			Check(Waves == 0 && Charges == 0, "no wave before half health, no charge at 10 m");
			M::Pursuit Q;
			Now = 100.f;
			for (int K = 0; K < 30 * 60; ++K, Now += 1.f / 30.f) { const M::EReach R = Q.Tick(1.f / 30.f, Now, 7.5f, 2); Waves += R == M::EReach::Wave; }
			Check(Waves >= 4 && Q.Leaps >= 12, "raging, between leaps the wave runs down the ice at 7.5 m (" + std::to_string(Waves) + " waves, " + std::to_string(Q.Leaps) + " leaps)");
			M::Pursuit Far;
			Check(Far.Tick(0.1f, 100.f, 25.f, 1) == M::EReach::Charge, "further than a leap: he charges");
			M::Pursuit Near;
			int Any = 0;
			for (int K = 0; K < 300; ++K) Any += Near.Tick(0.1f, 100.f + 0.1f * K, 3.f, 3) != M::EReach::None;
			Check(Any == 0, "in reach of his blows, the pursuit leaves him to them");
			// (kite-after-1: 15 leaps at a runner, every one 8 m behind him: he leaps where Arin will be)
			const M::Lead2 L = M::LeapLead(600.f, 0.f, 0.5f + BM::LeapAir);
			Check(L.X > 700.f && L.X <= M::LeapLeadMaxM * 100.f && L.Y == 0.f, "at a runner (6 m/s) the leap lands ahead of him, where he will be (" + std::to_string(L.X / 100.f) + " m)");
			const M::Lead2 Z = M::LeapLead(0.f, 0.f, 1.35f), Huge = M::LeapLead(3000.f, 3000.f, 2.f);
			Check(Z.X == 0.f && Z.Y == 0.f && std::sqrt(Huge.X * Huge.X + Huge.Y * Huge.Y) <= M::LeapLeadMaxM * 100.f + 1.f, "standing, on him; never further ahead than 8 m");
			M::Probe Stop;
			Stop.Seen(5.f);
			for (int K = 0; K < 8; ++K) Stop.Far(1.f / 30.f, true);
			Stop.Far(1.f / 30.f, false);
			Check(Stop.IdleFarS == 0.f && Stop.FarS > 0.29f, "a stop and a start (a quarter second) is not standing");
			for (int K = 0; K < 30; ++K) Stop.Far(1.f / 30.f, true);
			Check(Stop.IdleFarS > 0.6f && Stop.IdleFarS < 0.75f, "a second standing counts past the first 0.3 s");
			M::Probe Back;
			Back.Seen(133.f); Back.Seen(40.f);
			for (int K = 0; K < 900; ++K) Back.Far(1.f / 30.f, true);
			Check(Back.IdleFarS == 0.f && Back.FarS > 29.f, "before Arin has come within 12 m of him, his waiting is not standing while Arin runs");
			Back.Seen(11.f);
			for (int K = 0; K < 60; ++K) Back.Far(1.f / 30.f, true);
			Check(Back.IdleFarS > 1.6f && Back.IdleFarS < 1.75f, "once Arin has come near, standing while he runs counts again");
			Check(M::ChaseSpeed(20.f, 1) >= 6.f && M::ChaseSpeed(10.f, 1) > M::ChaseSpeed(3.f, 1) && M::ChaseSpeed(10.f, 2) > M::ChaseSpeed(10.f, 1), "a walk in reach, a stride further out, a charge far off; quicker raging");
		}
		// a fall in his second half does not give back a whole Drowned King
		Check(M::ResumeHealth(0.45f) == M::ResumeAt && std::fabs(M::ResumeHealth(0.52f) - 0.67f) < 0.001f && M::ResumeHealth(0.9f) == 1.f && M::ResumeHealth(1.f) == 1.f, "a retry starts him a little over where Arin left him (half at most once she had him under half), a whole king only if she barely scratched him");
		Check(std::fabs(M::ResumeHealth(0.14f) - 0.29f) < 0.001f && std::fabs(M::ResumeHealth(M::FinishAt) - 0.25f) < 0.001f, "and a little over where Arin left him (14% comes back at 29%), never at the beatdown");
		Check(M::HeartwoodOnFreeze >= 1 && M::HeartwoodOnRage >= 1, "the hook and his rage drop heartwood");
		// his last stand: the masher gate. b9-nohook (never hooks, cannot die) took the 40 points from his rage to his
		// beatdown in 112.8 s of fight time (125.0 s of game time) and lost 162 health in the 40 game seconds before
		// the beatdown, 4.5 a second of fight time (b5-nohook: 165); the longest masher life on r2's final tune was
		// 47.3 s
		{
			const float LifeS = 39.0f, LongLifeS = 47.3f, BeatdownS = 5.1f, GateMinS = 45.f, GateMaxS = 130.f;
			const float BladesPerS = 0.40f / 112.8f, FuryS = 10.f, FurySlow = M::TakesFire / M::TakesNormal, LostPerS = 162.f / (40.f * 112.8f / 125.0f);
			// nothing changes on the first attempt or after the first fall, whatever was done to him or however long
			bool bSame = true;
			for (int L = 10; L <= 100; ++L)
				for (float S : { 0.f, 30.f, 60.f, 600.f })
					bSame = bSame && M::ResumeHealth(L / 100.f, 0, S) == M::ResumeHealth(L / 100.f) && M::ResumeHealth(L / 100.f, 1, S) == M::ResumeHealth(L / 100.f)
						&& !M::LastStand(L / 100.f, 0, S) && !M::LastStand(L / 100.f, 1, S);
			Check(bSame, "a first attempt and the first retry are r2's: the same health for every wound and any time fought, no last stand");
			M::Memory Mem;
			bool bStand = true;
			Check(Mem.Rises(false, bStand) == 1.f && !bStand && Mem.Falls == 0, "the first Drowned King of a session rises whole, no fall counted");
			for (int F = 0; F < 1170; ++F) Mem.Fought(1.f / 30.f, 1.f - 0.162f * (F + 1) / 1170.f);
			Check(std::fabs(Mem.FoughtS - LifeS) < 0.05f && std::fabs(Mem.Lowest - 0.838f) < 0.001f, "one life of the masher: 39.0 s fought, he is left at 83.8%");
			const float Second = Mem.Rises(true, bStand);
			Check(std::fabs(Second - 0.988f) < 0.001f && !bStand && Mem.Falls == 1, "after the first fall he comes back at 98.8%, as b9-masher's log says (\"resumes at 99%\"): " + std::to_string(Second));
			for (int F = 0; F < 1170; ++F) Mem.Fought(1.f / 30.f, Second - 0.161f * (F + 1) / 1170.f);
			Check(std::fabs(Mem.FoughtS - 2.f * LifeS) < 0.1f && std::fabs(Mem.Lowest - 0.827f) < 0.001f, "the second life: 78.0 s fought in all, the lowest he was brought 82.7%");
			const float Third = Mem.Rises(true, bStand);
			Check(Third == M::LastStandAt && bStand && Mem.Falls == 2, "after the second fall he rises for his last stand (b9-masher's log said 98%): " + std::to_string(Third));
			Check(M::LastStandAt > M::FinishAt + 0.03f && M::LastStandAt < M::Phase3At && M::LastStandBlows >= 0.5f && M::LastStandBlows < 1.f, "a stand, not the beatdown at once: over his tenth, in his last phase; his blows eased, not gone");
			// the third attempt by that thumb's own speed: the points over the beatdown, slowest with its Fury's fire on him
			// (fire only makes steam) from the first second
			const float Points = M::LastStandAt - M::FinishAt;
			const float StandS = Points / BladesPerS, WorstS = FuryS + (Points - FuryS * BladesPerS * FurySlow) / BladesPerS;
			Check(StandS > 8.f && WorstS < 22.f, "the stand is 14 s of the masher's blades, 21 at the worst: " + std::to_string(StandS) + ", " + std::to_string(WorstS));
			// he lives through it: whole, at his eased blows, 1.7 times as long as the stand at its worst (at r2's blows 22 s,
			// about the worst stand itself)
			const float LivesS = 100.f / (LostPerS * M::LastStandBlows);
			Check(LivesS >= 1.7f * WorstS && 100.f / LostPerS < 1.1f * WorstS, "Arin lives 37 s of his last phase at the eased blows (22 s at r2's: no margin over the worst stand): " + std::to_string(LivesS) + ", " + std::to_string(100.f / LostPerS));
			// and the three attempts together are inside the gate's line, with the two longest lives seen as well
			const float B9 = LifeS + LifeS + WorstS + BeatdownS, Long = LifeS + LongLifeS + WorstS + BeatdownS, Quick = LifeS + LifeS + StandS + BeatdownS;
			Check(B9 <= GateMaxS - 20.f && Long <= GateMaxS - 10.f && Quick >= GateMinS, "the masher's three attempts take 97-104 s (45-130), 112 after a 47.3 s life: " + std::to_string(Quick) + ", " + std::to_string(B9) + ", " + std::to_string(Long));
			// r2's rule on the same two lives: 87.7 points to take in the 52 s the line leaves, by blades alone
			Check((M::ResumeHealth(Mem.Lowest) - M::FinishAt) / BladesPerS > 4.f * (GateMaxS - 2.f * LifeS), "without it the third attempt needs 247 s of blades and has 52: only the hooks a heavy string happens to land could pass");
			// his third and fourth risings are the same stand; killed, he is forgotten
			Check(Mem.Rises(true, bStand) == M::LastStandAt && bStand && Mem.Falls == 3, "a third fall brings the same last stand");
			Mem.Forget();
			Check(Mem.Falls == 0 && Mem.Lowest == 1.f && Mem.FoughtS == 0.f && Mem.Rises(true, bStand) == 1.f && !bStand, "his death ends the memory: the next Drowned King is whole");
			M::Memory Stale;
			Stale.Fought(70.f, 0.6f); Stale.Rises(true, bStand); Stale.Fought(70.f, 0.6f);
			Check(Stale.Rises(false, bStand) == 1.f && !bStand && Stale.Falls == 0 && Stale.Lowest == 1.f && Stale.FoughtS == 0.f, "a king nobody remembers (another map, 15 minutes on) starts whole and the count again");
			// who does not get it
			Check(!M::LastStand(0.83f, 2, 56.f) && std::fabs(M::ResumeHealth(0.83f, 2, 56.f) - 0.98f) < 0.001f, "two quick deaths (27 + 29 s, the average thumb's shortest lives) do not buy it: the plain retry");
			Check(M::LastStand(0.83f, 2, 72.6f), "the two shortest masher lives on this tune (36.3 s, b5-masher's second) do");
			Check(!M::LastStand(0.97f, 2, 150.f) && M::ResumeHealth(0.97f, 5, 900.f) == 1.f && M::ResumeHealth(1.f, 9, 900.f) == 1.f, "a runner who never struck finds him whole after any number of falls (the kite gate's 95%+)");
			Check(M::LastStand(0.88f, 2, 64.f) && M::ResumeHealth(0.88f, 2, 64.f) == M::LastStandAt, "the thumb that never presses HEAVY (b5-nohook: 88% after two lives of 32 s) gets it too");
			Check(M::ResumeHealth(0.12f, 2, 200.f) == M::LastStandAt && M::ResumeHealth(0.45f, 2, 200.f) == M::LastStandAt && M::ResumeHealth(0.45f, 1, 200.f) == M::ResumeAt, "never over 15% on the stand, from wherever he was left; half after one fall, as r2");
			// the average thumb's own runs: one fall each, the resume their logs show
			Check(std::fabs(M::ResumeHealth(0.688f, 1, 63.5f) - 0.838f) < 0.001f && M::ResumeHealth(0.901f, 1, 27.f) == 1.f, "b9-average (69% after 63.5 s: back at 84%) and b4-average (90% after 27 s: whole) are unchanged");
			// the fight's own verdict takes its time over all the attempts, as the tool does
			M::Probe W;
			for (int K = 0; K < 30 * 20; ++K) W.Frame(1.f / 30.f, 3.f, true, 2.f, false, false, false, "chase");
			W.Attacks = 5; W.Shown = 4; W.bFinished = true; W.StandGapCm = 0.f;
			Check(Has(M::Verdict(W), "the fight took 20 s"), "a last stand of 20 s judged alone is too short");
			W.EarlierS = Mem.FoughtS = 78.f;
			Check(M::Verdict(W).empty(), "with the 78 s of the two attempts before it, it passes: " + M::Verdict(W));
			W.EarlierS = 39.f + 39.f + 60.f;
			Check(Has(M::Verdict(W), "the fight took 158 s"), "and a fight that ran long over its attempts fails on all of them");
		}
		// the kiting gate
		{
			M::Probe K;
			for (int F = 0; F < 30 * 75; ++F) K.Frame(1.f / 30.f, 10.f, false, 2.f, false, false, false, "chase");
			K.ArinHits = 8; K.Leaps = 14; K.IdleFarS = 0.f; K.HpLeftPct = 100.f;
			Check(M::VerdictKite(K).empty(), "a kiter hit 8 times and leapt at 14 in 75 s, the boss untouched, passes: " + M::VerdictKite(K));
			M::Probe Safe = K; Safe.ArinHits = 0;
			Check(Has(M::VerdictKite(Safe), "hit"), "a kiter never hit fails it");
			M::Probe Idle = K; Idle.IdleFarS = 3.f;
			Check(Has(M::VerdictKite(Idle), "stood"), "a boss standing while Arin runs fails it");
			M::Probe Won = K; Won.HpLeftPct = 80.f;
			Check(!M::VerdictKite(Won).empty(), "a kiter who wears him down fails it");
			M::Probe Air = K; Air.AirSwings = 1;
			Check(!M::VerdictKite(Air).empty(), "a swing at air fails it");
		}
		// teaching the hook
		{
			Check(!M::WantsHookHint(5.f, 2, 0, 0, 1e9f, false) && M::WantsHookHint(5.f, M::HintBladeHits, 0, 0, 1e9f, false) && M::WantsHookHint(M::HintAfterS, 0, 0, 0, 1e9f, false), "the hint after 6 blade blows or 12 s without a hook");
			Check(M::WantsHookHint(1.f, 0, 0, 0, 1e9f, true), "at once on a fire blow (steam)");
			Check(!M::WantsHookHint(60.f, 20, 1, 0, 1e9f, false), "never once he has hooked");
			Check(!M::WantsHookHint(40.f, 20, 0, 1, 10.f, false) && M::WantsHookHint(40.f, 20, 0, 1, M::HintEvery, false) && !M::WantsHookHint(90.f, 40, 0, M::HintMax, 1e9f, false), "again every 25 s, three times at most");
			Check(M::HintAfterS + 0.5f <= M::NoHookHintS, "the time rule alone tells a player within the gate's 20 s");
			const std::string H = M::HookHint, St = M::SteamHint;
			Check(Has(H, "hook it") && Has(H, "chain in his chest") && Has(St, "Steam!") && Has(St, "Hook the glowing chain"), "plain words: what to hook and where");
			Check(Has(H, "· E") && Has(St, "· E"), "the lines name the button (· E: PULL on a phone)");
			Check(M::HookPromptTimes >= 3 && M::HookReachM >= 10.f, "PULL reads HOOK the first 3+ times the link glows in reach");
			Check(M::HookDamagePct > 0.f && M::HookDamagePct <= 0.06f, "a hook takes a visible bite of his health on the spot");
			M::Probe N; N.FightS = 40.f; N.HintS = 12.f;
			Check(M::VerdictNoHook(N).empty(), "the never-hooking gate passes a hint at 12 s");
			N.HintS = 25.f;
			Check(Has(M::VerdictNoHook(N), "came"), "a hint at 25 s fails it");
			N.HintS = -1.f;
			Check(Has(M::VerdictNoHook(N), "no hook hint"), "no hint fails it");
		}
		M::Probe S; S.FightS = 10.f; S.Frames = 1;
		const std::string Line = M::Summary("Mardun", S);
		for (const char* K : { "arin_hits=", "arin_damage=", "dodged=", "whiffs=", "air_swings=", "openings=", "parries=", "leaps=", "waves=", "far_s=", "idle_far_s=", "hp_left_pct=", "blade_hits=", "hook_hint_s=", "stand_gap_cm=-1.0" })
			Check(Has(Line, K), std::string("the r2 summary has ") + K);
	}
	// ---- what counts as the floor under a foot, and when the rim of his capsule holds him (LGCore/LGFeet.h). The
	// numbers are the logs' own ----
	{
		namespace Ft = LGCore::Feet;
		const float Wz = 0.71f; // (a foe's walkable floor, the engine's 44.8 degrees: LGEnemy.cpp sets none of its own)
		auto Near = [](float A, float B) { return std::fabs(A - B) < 0.05f; };
		{
			const Ft::Foot F[2] = { { true, 0.4f, 1.f }, { true, 0.6f, 1.f } };
			const Ft::Measure Ms = Ft::Planted(F, 2, Wz);
			Check(!Ms.bNoFloor && Near(Ms.PlantedCm, 0.4f) && Ms.By == 0 && Near(Ms.SpreadCm, 0.2f), "on flat ice the sole is measured over the higher floor under his feet");
		}
		{
			const Ft::Foot F[2] = { { true, -27.9f, 0.59f }, { true, 0.3f, 1.f } };
			Check(Ft::KindOf(F[0], Wz) == Ft::EKind::Side && Ft::KindOf(F[1], Wz) == Ft::EKind::Floor, "a 54 degree bank over the sole is the side of what is beside him, the ice his floor");
			const Ft::Measure Ms = Ft::Planted(F, 2, Wz);
			Check(!Ms.bNoFloor && Near(Ms.PlantedCm, 0.3f) && Ms.By == 1, "b9-kitefall's 27.9 cm \"under\" reads 0.3: the foot on the ice sets the measure");
			Check(Ms.SpreadCm > 12.f, "and the snap still takes it for broken ground (it never brings the body down beside a rising face)");
			// (the three lines after it: normal z 0.56, 24.0-27.8 cm)
			for (const float G : { -27.8f, -26.0f, -24.0f }) { const Ft::Foot H[2] = { { true, G, 0.56f }, { true, 0.f, 1.f } }; Check(Near(Ft::Planted(H, 2, Wz).PlantedCm, 0.f), "b9-kitefall's lines at normal z 0.56 read 0"); }
		}
		{
			// the same height on a face a body can stand on is his floor still: a sink is read as before
			const Ft::Foot F[2] = { { true, -27.9f, 0.9f }, { true, 0.3f, 1.f } };
			const Ft::Measure Ms = Ft::Planted(F, 2, Wz);
			Check(Near(Ms.PlantedCm, -27.9f) && Ms.By == 0, "27.9 cm under a floor he can stand on is still 27.9 cm under");
			const Ft::Foot Edge[2] = { { true, -10.f, 0.71f }, { true, 0.f, 1.f } };
			Check(Ft::KindOf(Edge[0], Wz) == Ft::EKind::Floor, "a face at the walkable angle itself is a floor");
		}
		{
			// both feet in flat ice (a body sunk 40 cm): every foot under a floor more than PropCm over the sole
			const Ft::Foot F[2] = { { true, -40.f, 1.f }, { true, -41.f, 1.f } };
			const Ft::Measure Ms = Ft::Planted(F, 2, Wz);
			Check(Ft::KindOf(F[0], Wz) == Ft::EKind::Prop && !Ms.bNoFloor && Near(Ms.PlantedCm, -41.f), "a body sunk in the ice reads sunk");
			// a slab's top 74 cm over the sole under one foot, the other on the ice
			const Ft::Foot G[2] = { { true, -74.f, 1.f }, { true, 0.5f, 1.f } };
			Check(Near(Ft::Planted(G, 2, Wz).PlantedCm, 0.5f), "a prop's top beside him under one foot is not his floor (after-masher-2)");
		}
		{
			const Ft::Foot F[2] = { { true, 77.8f, 1.f }, { true, 77.8f, 1.f } };
			const Ft::Measure Ms = Ft::Planted(F, 2, Wz);
			Check(Near(Ms.PlantedCm, 77.8f) && Ms.SpreadCm < 0.1f, "b9-kite's 77.8 cm over the ice is read as it was: a float is a float");
			// a foot over a dip, a steep one too, is not off the ground; under the sole steepness does not matter
			const Ft::Foot Dip[2] = { { true, 40.f, 0.4f }, { true, 0.2f, 1.f } };
			Check(Near(Ft::Planted(Dip, 2, Wz).PlantedCm, 0.2f) && Ft::KindOf(Dip[0], Wz) == Ft::EKind::Floor, "a foot over a dip is not off the ground");
			const Ft::Foot Drop[2] = { { true, 20.f, 0.4f }, { true, 35.f, 0.5f } };
			Check(Near(Ft::Planted(Drop, 2, Wz).PlantedCm, 20.f), "what is under the sole is what the foot is over, steep or not");
		}
		{
			// nothing but sides under the feet, or nothing at all: no floor of their own (the caller measures under his capsule)
			const Ft::Foot Sides[2] = { { true, -20.f, 0.5f }, { true, -8.f, 0.3f } };
			const Ft::Foot Void[2] = { { false, 0.f, 1.f }, { false, 0.f, 1.f } };
			const Ft::Foot One[2] = { { false, 0.f, 1.f }, { true, 3.f, 1.f } };
			Check(Ft::Planted(Sides, 2, Wz).bNoFloor && Ft::Planted(Sides, 2, Wz).By == -1 && Ft::Planted(Void, 2, Wz).bNoFloor, "feet over sides only, or over nothing, have no floor of their own");
			Check(!Ft::Planted(One, 2, Wz).bNoFloor && Ft::Planted(One, 2, Wz).By == 1 && Near(Ft::Planted(One, 2, Wz).PlantedCm, 3.f), "one foot's floor is enough");
			Check(std::string(Ft::KindName(Ft::EKind::Side)) == "side" && std::string(Ft::KindName(Ft::EKind::Floor)) == "floor" && std::string(Ft::KindName(Ft::EKind::Prop)) == "prop", "the probe's lines name what each foot was over");
		}
		{
			// the rim. Mardun: Bosses.json scale 2.4 on the foes' 45 cm capsule
			const float R = 45.f * 2.4f, Step = 45.f;
			Check(Near(R, 108.f) && Near(Ft::PerchRadiusCm(R), 54.f) && Near(Ft::PerchThresholdCm(R) + Ft::PerchRadiusCm(R), R), "what holds Mardun is within 54 cm of his axis (half his 108)");
			Check(Near(Ft::RimRiseCm(R, 0.f), 0.f) && Near(Ft::RimRiseCm(R, R), R) && std::fabs(Ft::RimRiseCm(R, 74.3f) - 29.6f) < 0.2f, "the capsule's round foot stands 29.6 cm over its base 74.3 cm out");
			// walking, his reach is his step and what the steepest slope he walks needs: 11.4 cm for him
			const float Room = Ft::PerchSlopeRoomCm(R, Wz, Step), Walk = Step + Room;
			Check(std::fabs(Room - 11.4f) < 0.3f, "Mardun's additional perch height is 11.4 cm (the engine's is 40)");
			// The rock's hulls placed as the map has them (Scripts/collision_hulls.json, StaticMeshActor_473) give 85.2
			// too, held 74.3 cm out, no hull within 65 cm
			Check(!Ft::RimHolds(R, 74.3f, 85.2f, Walk) && !Ft::RimHolds(R, 74.3f, 85.2f, Step), "b9-kite: the rim on the shore rock's edge does not hold him 85 cm over the ice, walking or landing");
			Check(!Ft::RimHolds(R, 65.2f, 85.2f, Walk) && !Ft::RimHolds(R, 100.f, 135.4f, Walk), "nor at the edge's nearest point, nor at the next landing's 125.8 cm");
			Check(!Ft::RimHolds(R, 90.f, 69.f, Walk), "b9-kitefall: nor on the ridge shard, 59.4 cm over the ice");
			Check(Ft::RimHolds(R, 40.f, 85.2f, Step), "a floor under his own body holds him at any height: he stands on it");
			Check(Ft::RimHolds(R, 70.f, 17.6f, Step) && 17.6f <= Ft::SnapMaxCm, "the heaved slab's 17.6 cm lip still holds him, and the snap brings the body down it");
			Check(Ft::TolCm == M::FeetTolCm, "(the rule's line for his feet is the gate's)");
			// the slopes he walks: every one still holds him as he walks, with the 2.4 cm a capsule rides over its floor to
			// spare (with the engine's rule and no additional height he would lose his floor from about 41.5 degrees up)
			bool bSlopes = true;
			for (float Z = 1.f; Z >= Wz; Z -= 0.005f) bSlopes = bSlopes && Ft::SlopeHolds(R, Z, Walk - 2.4f);
			Check(bSlopes && Ft::SlopeHolds(R, Wz, Walk - 2.4f) && !Ft::SlopeHolds(R, Wz, Step) && Ft::SlopeHolds(R, 0.77f, Step) && !Ft::SlopeHolds(R, 0.73f, Step), "Mardun walks every slope he walked, to his walkable 44.8 degrees; landing, a slope over about 41.5 degrees slides him down");
			// every size of boss and giant: what the rim may still hold, the snap brings down to within the gate's line; and
			// up to 115 cm in radius he walks every walkable slope
			bool bAll = true, bWalks = true;
			float Worst = 0.f;
			for (float Rad = 45.f; Rad <= 150.f; Rad += 1.f)
			{
				const float Reach = Step + Ft::PerchSlopeRoomCm(Rad, Wz, Step), Lift = Ft::MaxRimLiftCm(Rad, Reach);
				Worst = std::max(Worst, Lift - Ft::SnapMaxCm);
				// (and the rule agrees with its own bound: just under it holds, just over it does not)
				bAll = bAll && Lift - Ft::SnapMaxCm <= M::FeetTolCm + 0.01f && Ft::RimHolds(Rad, Ft::PerchRadiusCm(Rad) + 0.01f, Lift - 0.1f, Reach) && !Ft::RimHolds(Rad, Ft::PerchRadiusCm(Rad) + 0.01f, Lift + 0.1f, Reach);
				if (Rad <= 115.f) bWalks = bWalks && Ft::SlopeHolds(Rad, Wz, Reach - 2.4f);
				if (Rad <= 84.f) bWalks = bWalks && Ft::PerchSlopeRoomCm(Rad, Wz, Step) == 0.f;
			}
			Check(bAll && Worst > 0.f, "the most the rim holds a capsule of 45-150 cm over the floor under it, less the snap's 30 cm, is within the gate's 15");
			Check(bWalks && !Ft::SlopeHolds(135.f, Wz, Step + Ft::PerchSlopeRoomCm(135.f, Wz, Step) - 2.4f), "a body up to 115 cm in radius walks every walkable slope, one under 85 cm with no additional height; a 135 cm one slides on the steepest");
			Check(std::fabs(Ft::MaxRimLiftCm(R, Walk) - 41.9f) < 0.3f && std::fabs(Ft::MaxRimLiftCm(R, Step) - 30.5f) < 0.2f, "Mardun: the rim holds him 41.9 cm over the floor at most as he walks (11.9 after the snap), 30.5 as he lands");
		}
	}
	// ---- the wiring ----
	const std::string Src = Ue5 + "/LastGod/Source/LastGod/";
	const std::string Run = ReadFile(Src + "Private/LGMardunRuntime.cpp"), Foes = ReadFile(Src + "Private/LGFoes.cpp"), En = ReadFile(Src + "Private/LGEnemy.cpp");
	const std::string Hdr = ReadFile(Src + "Public/LGEnemy.h"), Ham = ReadFile(Src + "Private/LGHammerRuntime.cpp"), Moves = ReadFile(Src + "Private/LGBossMovesRuntime.cpp");
	const std::string Mode = ReadFile(Src + "Private/LGGameMode.cpp");
	// his first appearance: on the glasswater's ice, 57 m under the spawn trace's first floor, not at sea level over the gorge
	Check(Has(Mode, "else if (GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, Top), At - FVector(0, 0, 15000.f), ECC_WorldStatic"), "a spawn under the first trace's floor finds the ground further down");
	Check(Has(Hdr, "return HammerFinisher.Active() || MardunFinish.Active();"), "the beatdown takes the finisher's inputs (InFinisher)");
	Check(Has(Ham, "if (MardunFinish.Active()) { OnMardunFinish(MardunFinish.Press()); return; }") && Has(Ham, "MardunFinish.Swipe()") && Has(Ham, "MardunFinish.Release()"), "press, swipe and release reach it");
	Check(Has(Ham, "const LGCore::MardunFight::Beat& B = MardunFinish.Current();"), "the HUD shows its prompt (FinisherView)");
	Check(Has(En, "if (TickMardunFinish()) return;") && Has(En, "TickMardunProbe(Dt, Dist);"), "ALGEnemy::Tick runs the beatdown and the probe");
	Check(Has(En, "if (MardunFinish.Active()) return false;"), "no blow of the beatdown is turned aside (TryDefend)");
	Check(Has(Foes, "StartMardunDive();") && Has(Foes, "StartMardunFinish();"), "the freeze's end dives and a tenth of his health breaks him");
	Check(Has(Foes, "KindStringLeft > 0") && Has(Foes, "What == TEXT(\"burst\")"), "his strings and his burst land in TickKindStrike");
	Check(Has(Run, "SetStatic") == false && Has(Run, "GetMesh()->SetRelativeLocation(MardunMeshBase - FVector(0, 0, MardunDive.SinkCm()));"), "the dive sinks the body, not the capsule");
	Check(Has(Run, "SetActorLocationAndRotation(To,") && Has(Run, "GroundedAt(Try, &bFound)"), "he rises on the ground in front of Arin");
	Check(Has(Run, "Move->SetMovementMode(MOVE_None);") && Has(Run, "void ALGEnemy::SetGone(bool bHide)"), "gone, nothing pulls him through the floor");
	Check(Has(Run, "Stop->Freeze(A, this,") && Has(Run, "MardunCamKick") && Has(Run, "SpawnHit(TEXT(\"Mardun\")") && Has(Run, "A->FinisherBlow("), "every blow: Arin's clip, a hit-stop, a kick, the hit's FX");
	Check(Has(Run, "MardunFight: verdict") && Has(Run, "FeetProbe: %s summary"), "the probe's lines for Tools/mardun_gate.py");
	Check(Has(Moves, "BossProfile.bCircle &&") && Has(Moves, "case BMv::EMove::Burst:"), "no circling for a boss that stands; the burst starts there");
	// his feet themselves, on the floor and the arena's props; the body down to the planted foot on a bump
	Check(Has(Run, "static const FName Feet[2] = { TEXT(\"foot_l\"), TEXT(\"foot_r\") };") && Has(Run, "Seen[K].GapCm = Sole - static_cast<float>(Hit.ImpactPoint.Z);") && Has(Run, "const LGCore::Feet::Measure Ms = LGCore::Feet::Planted(Seen, 2, WalkableZ);")
		&& Has(Run, "Planted = Ms.PlantedCm;") && Has(Run, "if (Spread) *Spread = Ms.SpreadCm;"), "the probe measures the sole over the floor under each foot, the higher floor counting (LGCore::Feet::Planted)");
	Check(Has(Run, "Seen[K].NormalZ = static_cast<float>(Hit.ImpactNormal.Z);") && Has(Run, "GetCharacterMovement()->GetWalkableFloorZ()") && Has(Run, "|| Hit.bStartPenetrating) continue;") && Has(Run, "static_assert(FootPropCm == LGCore::Feet::PropCm"),
		"a stride's lifted foot is not a float; a trace starting in rock is not a floor; how steep the surface is goes to the rule, by his own walkable angle");
	// every feet line says what was under each foot, and the summary is followed by the highest and the deepest reading
	Check(Has(Run, "FootSeen[K].On = Hit.GetComponent();") && Has(Run, "FootSeen[K].BoneOverCm = static_cast<float>(F.Z - Hit.ImpactPoint.Z);") && Has(Run, "FString ALGEnemy::FeetDetail() const")
		&& Has(Run, "TEXT(\"FeetProbe: %s feet %.1f cm %s the floor (%s) %s\"), *LookKey(), FMath::Abs(Over), Over < 0.f ? TEXT(\"under\") : TEXT(\"over\"), *What, *FeetDetail());") && Has(Hdr, "mutable FFootSeen FootSeen[2];"),
		"the feet warning names the floor under each foot, its mesh, its collision and its slope, not only the floor his capsule stands on");
	Check(Has(Run, "TEXT(\"%s/%s [%s] (%s, %s, stops bodies %d)\")") && Has(Run, "held %.0f cm out from his axis") && Has(Run, "the bone %.1f cm over it") && Has(Run, ", through %s whose top is %.1f cm %s the sole"),
		"with the actor, the mesh and what it is to a body; how far out his capsule is held; the foot bone's own height; a thing he walks through over that floor");
	// his floor is what stops his body (the capsule's own channel and answers), not whatever has a type: a prop
	// spawned without collision is WorldStatic and open to queries whether or not it stops him (LGSolid::SolidifyProp)
	{
		size_t ByType = 0;
		for (size_t At = Run.find("AnyScenery()"); At != std::string::npos; At = Run.find("AnyScenery()", At + 1)) ++ByType;
		Check(Has(Run, "RP.CollisionResponse = Cap->GetCollisionResponseToChannels();") && Has(Run, "return W->LineTraceSingleByChannel(Hit, From, To, Cap->GetCollisionObjectType(), Q, RP);")
			&& Has(Run, "if (!FloorTrace(GetWorld(), this, Hit, FVector(F.X, F.Y, C.Z + Half), FVector(F.X, F.Y, C.Z - Half - 800.f), Q) || Hit.bStartPenetrating) continue;")
			&& Has(Run, "bNoFloor = !FloorTrace(GetWorld(), this, Hit, C + FVector(0, 0, Half), C - FVector(0, 0, Half + 800.f), Q);") && Has(Run, "const bool bHit = FloorTrace(W, Who, Hit, At + FVector(0, 0, Half + 250.f)")
			&& !Has(Run, "FloorObjects") && ByType == 2 && Has(Run, "AnyScenery(), FeetQuery())"), "the feet, the capsule and the ground he comes back onto are traced by what stops his body; the trace by object type is left to the QA line alone");
		const std::string Solid = ReadFile(Src + "Private/LGSolid.cpp");
		Check(Has(Solid, "C->SetCollisionObjectType(ECC_WorldStatic);") && Has(Solid, "else C->SetCollisionEnabled(ECollisionEnabled::QueryOnly);"), "(a prop that stops no body is still WorldStatic and open to queries: why the type is not asked)");
	}
	Check(Has(Run, "if (PlantedFootCm(Planted, bNoFloor) && !bNoFloor) return Planted;"), "feet with no floor of their own leave the measure to the capsule");
	// the rim of a boss's or giant's capsule does not hold him over a drop
	Check(Has(Run, "Mv->PerchRadiusThreshold = bPerch ? LGCore::Feet::PerchThresholdCm(Radius) : 0.f;") && Has(Run, "Mv->PerchAdditionalHeight = bPerch ? LGCore::Feet::PerchSlopeRoomCm(Radius, Mv->GetWalkableFloorZ(), Mv->MaxStepHeight) : 40.f;") && Has(Run, "TEXT(\"lg.BossPerch\"), 1,")
		&& Has(Run, "static_assert(LGCore::Feet::SnapMaxCm == FeetSnapMaxCm && LGCore::Feet::TolCm == MFt::FeetTolCm") && Has(Hdr, "static constexpr float FeetSnapMaxCm = 30.f, FootPropCm = 30.f, FeetAgreeCm = 12.f;")
		&& Run.find("Mv->PerchRadiusThreshold = bPerch") < Run.find("if (!CVarFeetSnap.GetValueOnGameThread()) return;") && Run.find("if (!(IsBoss() || IsGiant())) return;") < Run.find("Mv->PerchRadiusThreshold = bPerch"),
		"every boss and giant: the movement's perch radius from LGCore::Feet, the additional perch height only what his steepest slope needs, whatever lg.FeetSnap says (lg.BossPerch 0: as before)");
	Check(!Has(En, "MaxStepHeight") && !Has(En, "SetWalkableFloorAngle"), "(a foe's step height and walkable angle are the engine's 45 cm and 44.8 degrees, as the rule's tests take them)");
	Check(Has(Run, "if (PlantedFrame == GFrameCounter) { bNoFloor = bPlantedNoFloor; return PlantedCached; }") && Has(Run, "PlantedCached = Planted + (FeetSnapCm - Was);"), "the probe reuses the snap's measure of the frame, the snap's move added");
	Check(Has(Run, "if (Now - FeetQueryAt > 1.0 || Now < FeetQueryAt)") && !Has(Run, "for (TActorIterator<ACharacter> It(GetWorld()); It; ++It) Q.AddIgnoredActor(*It);"), "the characters left out of the feet traces gathered once a second, not every frame");
	Check(Has(Run, "FeetSnapCm / Scale") && Has(Run, "P->GetComponentTransform().TransformPosition(MardunMeshBase).Z"), "the body's drop in world cm, through the actor's scale");
	// (Mardun's rule, and every boss's with lg.FeetGround 0; the others' on broken ground: Tests/LGFeetGroundTests.cpp)
	Check(Has(Run, "Want = Spread <= FeetAgreeCm ? -FMath::Clamp(Bare - FeetSnapCm, 0.f, FeetSnapMaxCm) : 0.f;") && Has(Run, "Want > FeetSnapCm ? 20.f : 8.f") && Has(En, "TickFeetSnap(Dt); TickMardunProbe(Dt, Dist);"), "Mardun's body comes down to one flat floor under both feet, never up, never on broken ground");
	Check(Has(Run, "bStanding && Lie < 0.05f && FrozenLeft <= 0.f && !MardunDive.Active() && !MardunFinish.Active()"), "only on his feet, and not while the freeze, the dive or the beatdown own the body");
	Check(Has(Run, "if (IsDead()) return;"), "the probe ends at his death (the corpse code lowers the body on purpose)");
	Check(Has(Run, "const bool bLying = State == ELGFoeState::Down || State == ELGFoeState::Getup || Lie > 0.05f;") && Has(Run, "State == ELGFoeState::Held || bLying;"), "a knocked-down body is not judged by its feet");
	Check(Has(Run, "FloorSpreadCm(G) <= MFt::RiseFlatCm"), "he rises only on flat ice");
	Check(Has(En, "const bool bMardunOwns = MardunDive.Active() || MardunFinish.Active();") && Has(En, "if (IsBoss() && !bMardunOwns && TickBossMoves(Dt, Dist, ToArin)) return;") && Has(En, "if (IsBoss() && !bMardunOwns && (InBossMove() ||"), "no power move starts in the dive or the beatdown");
	Check(Has(Run, "BossMovesState.InRow = 0; // (the blows on him as he sank"), "the blows on him as he sank are not a beating when he rises");
	Check(Has(Run, "LGAnim::Play(this, TEXT(\"Foe_Heavy\"), MFt::DiveSink + 0.2f);"), "the sink plays its own clip, upright");
	Check(Has(Run, "MardunCamSide = -1.f;"), "the beatdown's lens on Arin's free side, the hammer not across it");
	// the beatdown's stand mark, the hammer finisher's way (LGHammerV3Runtime.cpp: At.Z = A->GetActorLocation().Z, then the
	// sweep): swept level, not aimed at the floor's height under the mark (the full capsule met the heaved ice or a slab and
	// stopped short for the whole beatdown); blocked once the intro is done, set down on the mark clear; the gap measured
	{
		const size_t From = Run.find("bool ALGEnemy::TickMardunFinish()");
		const size_t To = From == std::string::npos ? std::string::npos : Run.find("\n}\n", From);
		const std::string Tick = To == std::string::npos ? std::string() : Run.substr(From, To - From);
		const size_t Level = Tick.find("P.Z = A->GetActorLocation().Z;"), Sweep = Tick.find("const float StandSwept = LGSolid::SweepTo(A, P, &Face, this);");
		const size_t Place = Tick.find("if (!bStandIntro && StandSwept < 1.f)"), Gap = Tick.find("MardunProbe.StandGapCm = static_cast<float>(FVector::Dist2D(A->GetActorLocation(), Stand));");
		Check(!Tick.empty() && Level != std::string::npos && Sweep != std::string::npos && Level < Sweep, "the beatdown sweeps Arin to his stand mark level, at his own height");
		Check(!Has(Tick, "P = GroundFor(GetWorld(), A, P, nullptr);"), "not at the floor's height under the mark");
		Check(Place != std::string::npos && Sweep < Place && Has(Tick, "const bool bStandIntro = MardunFinish.Step == MFt::EStep::Intro;")
			&& Has(Tick, "LGSolid::Place(A, bStandFloor ? StandFloor : FVector(Stand.X, Stand.Y, P.Z), &Face, 150.f);") && Has(Tick, "GroundFor(GetWorld(), A, Stand, &bStandFloor)"),
			"after the intro a blocked sweep sets him down on the mark's floor, clear (LGSolid::Place, 150 cm round it)");
		Check(Gap != std::string::npos && Place < Gap && Has(Tick, "if (MardunFinish.PromptUp() && MardunFinish.Ix == 0 && MardunProbe.StandGapCm < 0.f)"), "his distance off the mark as the first prompt shows, after the move, for the summary");
		Check(Has(ReadFile(Src + "Private/LGHammerV3Runtime.cpp"), "At.Z = A->GetActorLocation().Z;\n\t\t// (swept: the pair's mark beside a rock never draws him into it)\n\t\tLGSolid::SweepTo(A, At, nullptr, this);"), "the same as the hammer finisher's pair mark");
	}
	Check(Has(Run, "lg.MardunFight") && Has(Run, "lg.MardunFinish"), "the switches to play him as 1.0.48 (before / after)");
	// r2's wiring
	const std::string Bot = ReadFile(Src + "Private/LGChapterBot.cpp"), Touch = ReadFile(Src + "Private/LGTouch.cpp");
	const std::string Chr = ReadFile(Src + "Private/LGCharacter.cpp");
	{
		const size_t Link = Chr.find("E->GetKind() == ELGFoeKind::Mardun && E->IsExposed() && !E->IsDead() && FVector::Dist2D(E->GetActorLocation(), GetActorLocation()) < LGCore::MardunFight::HookReachM * 100.f");
		const size_t Chest = Chr.find("// a chest or a burned stone in reach comes first");
		Check(Link != std::string::npos && Chest != std::string::npos && Link < Chest, "PULL / HOOK on the glowing link hooks it within the HOOK reach, before a chest, a prompt or Tether Pull's own rules");
		Check(Has(ReadFile(Src + "Private/LGMardunRuntime.cpp"), "(bMardunRollThrough && DistM < Apart)"), "after a roll through him his body blocks Arin again only once the two are apart (avg-after-6: the push-out stood him on her, 59 cm up)");
	Check(Has(ReadFile(Src + "Private/LGBossMovesRuntime.cpp"), "MardunCue(32, Rule(LGCore::FoeBrain::Tells) ? TEXT(\"He glows red to grab you: roll away\") : TEXT(\"He glows blue to grab you: roll away\"));"), "his grab is told once, in plain words, like his other blows");
	Check(Has(Bot, "if (const float CatchIn = Foe->GrabCatchIn(); CatchIn >= 0.f)") && Has(Bot, "bGrabRoll = FMath::FRand() < Skill.RollP;"), "the bots answer a boss grab with a roll on RollP of them (avg-after-7 never did: 21 caught)");
	Check(Has(Foes, "TEXT(\"The chain in his chest glows: hook it now · E\")"), "the glow's line says hook, as the hint and the button do (not the move's name)");
	Check(Has(Touch, "LGCore::PhoneWords(TCHAR_TO_UTF8(*In), TCHAR_TO_UTF8(*GTouchPullWord))") && Has(Touch, "PullWord = Word; GTouchPullWord = Word;")
		&& LGCore::PhoneWords("The chain in his chest glows: hook it now \xC2\xB7 E", "HOOK") == "The chain in his chest glows: hook it now \xC2\xB7 HOOK", "while PULL reads HOOK the lines name HOOK too");
	Check(Has(Chr, "if (ALGEnemy::MardunFightOn() && HasTethers() && IsFreeToAttack() && !bNoChain)") && Has(Chr, "if (Combo) Combo->Interrupt();"), "whatever is in hand and mid-blow (the hammer out, a combo running), not while Arin is held or rolling");
	}
	Check(Has(Foes, "if (!MF::InReach(Pick, Dist)) break;") && Has(Foes, "LGCore::MardunFight::InReach(LGCore::MardunFight::FollowUp("), "no opener and no string blow with Arin out of its reach");
	Check(Has(Foes, "else MardunHitArin(A, What == TEXT(\"slam\") ? MF::SlamDamage") && Has(Foes, "if (!MF::Lands(W, Dist, Off, Lift)) ++MardunProbe.Whiffs;"), "his blows land by their own reach and arc for his own damage, counted");
	Check(Has(Foes, "ShowBossRing(Feet, MF::SlamReachM, Glow, Red") && Has(Foes, "ShowBossRing(Feet, MF::SweepReachM, Glow, Amber") && Has(Foes, "MF::WaveReachM * 100.f, Glow, Red, MF::WaveHalfM);"), "red ring for the slam, amber for the sweep, a red line for the wave");
	Check(Has(En, "KindAttack == TEXT(\"wave\") && MardunFightOn() ? LGCore::MardunFight::WaveLockS : 0.25f)) SetActorRotation("), "the wave's line stands still for its last WaveLockS");
	Check(Has(Foes, "MF::Opener(Ph, MardunAttacks) : LG::RuleWord(MardunForce);") && Has(Foes, "const std::string W = LG::RuleWord(What);") && Has(Bot, "MardunFight::ReachFor(LG::RuleWord(Foe->GetKindAttack()))"), "his blows' names go to the rules in one spelling (a phone knows the wave as \"Wave\")");
	Check(Has(Foes, "MardunOpenLeft = LGCore::MardunFight::OpenAfterSlam(MardunPh);") && Has(En, "MardunOpenLeft = Seconds; ++MardunProbe.Parries;"), "the slam and a parry open him");
	Check(Has(En, "!(Kind == ELGFoeKind::Mardun && MardunFightOn())") && Has(En, "LGCore::MardunFight::ChaseSpeed(Dist,"), "his own pace (no lg.FoeAggro rescale), his own chase");
	Check(Has(Moves, "TickMardunPursuit(Dt, Dist, ToArin)") && Has(Moves, "LGCore::MardunFight::TimeDilation(") && Has(Moves, "LGCore::MardunFight::LeapRecover"), "the pursuit before his other moves; his own speed; a gap after the leap");
	Check(Has(Run, "SetCollisionResponseToChannel(ECC_Pawn, bThrough ? ECR_Ignore : ECR_Block)") && Has(Run, "Health->StandBackUp(At);") && Has(Run, "MardunRage();"), "a roll goes through his legs; the resume at half; the rage");
	Check(Has(Foes, "MardunHookHint(Hit.Source == ELGSource::Fire);") && Has(Run, "MardunHookHint(false);") && Has(Foes, "LGCore::MardunFight::HookDamagePct"), "the hook hint on a blow and in time; the hook bites his health");
	Check(Has(Run, "T->SetPullWord(bOn ? TEXT(\"HOOK\")") && Has(Touch, "!PullWord.IsEmpty() ? PullWord") && Has(Foes, "0.55f + 0.45f * (0.5f + 0.5f * FMath::Sin("), "PULL pulses HOOK; the link pulses while hookable");
	Check(Has(Bot, "Skill.bKite && Foe->IsBoss()") && Has(Bot, "LogMardunSummaryNow(TEXT(\"kite\"))") && Has(Bot, "if (Skill.bRollAway)") && Has(Bot, "Foe->GetAttackTime() < DefReact") && Has(Bot, "devBotNoHook"), "the bot's average thumb, its kiter and its never-hooking thumb");
	Check(Has(En, "InHealth * LGCore::MardunFight::HealthScale") && Has(Moves, "LGCore::MardunFight::LeapLead("), "his health; the leap aimed ahead of a runner");
	// his last stand in the engine, and the bot's help said where the gate reads
	Check(Has(Run, "MFt::Memory GMardunMem;") && Has(Run, "const float At = GMardunMem.Rises(GMardunMap == Map && FPlatformTime::Seconds() - GMardunSeen < 900.0, bLastStand);")
		&& Has(Run, "GMardunMem.Fought(Dt, GetHealthFraction());") && Has(Run, "if (IsDead()) { GMardunMem.Forget();") && !Has(Run, "GMardunLowest"),
		"the fight's memory counts the falls and the seconds fought, and his death ends it");
	// (the line above in TickMardunR2 is never reached. ALGEnemy::Tick leaves at its corpse block before
	// it calls TickMardunR2, so the pin held while nothing forgot him. His death forgets him where a death does come:
	// LogMardunSummary, called by ALGEnemy::Die, before its once-only guard; and the clock goes too, or the next Drowned
	// King would be remembered and counted as a fall)
	{
		const size_t Tick = En.find("void ALGEnemy::Tick(float DeltaSeconds)"), Corpse = En.find("\t\tTickCorpse(Dt);\n\t\treturn;\n\t}", Tick), R2 = En.find("TickMardunR2(Dt, Dist);", Tick);
		Check(Tick != std::string::npos && Corpse != std::string::npos && R2 != std::string::npos && Corpse < R2, "(a dead foe's tick ends at its corpse block, before TickMardunR2 is called)");
		const size_t Sum = Run.find("void ALGEnemy::LogMardunSummary(const TCHAR* Why)\n{"), Forget = Run.find("if (Kind == ELGFoeKind::Mardun && Health && Health->IsDead()) { GMardunMem.Forget(); GMardunSeen = -1e9; }", Sum),
			Once = Run.find("if (bMardunSummaryLogged || MardunProbe.Frames == 0) return;", Sum);
		Check(Sum != std::string::npos && Forget != std::string::npos && Once != std::string::npos && Forget < Once, "his death forgets the fight and its clock in LogMardunSummary, before the once-only guard");
		const size_t Die = En.find("void ALGEnemy::Die(const FLGHit& Hit, const FVector& Dir)\n{");
		Check(Die != std::string::npos && En.find("if (IsBoss() || IsGiant()) LogMardunSummary(TEXT(\"death\"));", Die) != std::string::npos, "and ALGEnemy::Die calls it");
	}
	Check(Has(Run, "MardunBlowScale = bLastStand ? MFt::LastStandBlows : 1.f;") && Has(Run, "A->ReceiveEnemyHit(this, Amount * MardunBlowScale, bUnblockable);")
		&& Has(Moves, "bMardunR2 ? LGCore::MardunFight::GrabDamage * MardunBlowScale : bThorn ? LGCore::ThornFight::GrabDamage : BMv::GrabDamage") && Has(Hdr, "float MardunBlowScale = 1.f;"),
		"on his last stand every blow of his on Arin is eased, the grab with them; 1 at any other time");
	Check(Has(Run, "MardunProbe.EarlierS = GMardunMem.FoughtS;") && Has(Run, "fall %d, %.1f s fought%s") && Has(Run, ": his last stand, his blows at %.2f"), "the summary's verdict over all the attempts; the resume line says the fall, the seconds and the stand");
	std::printf("mardun fight: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
