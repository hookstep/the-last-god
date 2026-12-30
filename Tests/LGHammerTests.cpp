// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the Warden's hammer: the finisher v2 (caught, RESIST, TWIST, RIP, the spin, STRIKE; miss, shove and re-arm
// from the catch, never stuck), the shell (Rimeshells), the damage floor, the
// hammer's blows and the data (LGCore/LGHammer.h), and the wiring in the game's files.
#include "LGCore/LGHammer.h"
#include "LGCore/LGBossMoves.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace LGCore::Hammer;

namespace
{
	int Checks = 0, Failures = 0;
	void Check(bool bOk, const std::string& What)
	{
		++Checks;
		if (!bOk) { ++Failures; std::printf("  FAIL [hammer] %s\n", What.c_str()); }
	}
	std::string Read(const std::string& Path)
	{
		std::ifstream F(Path);
		std::stringstream S;
		S << F.rdbuf();
		return S.str();
	}
	bool Has(const std::string& Text, const std::string& What) { return Text.find(What) != std::string::npos; }
	// runs the finisher until an event other than None (or Seconds pass), 1/30 s a tick
	EEvent Run(Finisher& F, float Seconds)
	{
		for (float T = 0.f; T < Seconds; T += 1.f / 30.f)
		{
			const EEvent E = F.Tick(1.f / 30.f);
			if (E != EEvent::None) return E;
		}
		return EEvent::None;
	}
	// v3: the beats run on scene time (TimeScale applied, as the bodies' clips run), the windows on real time
	EEvent Run3(Finisher& F, float Seconds, float* MaxSlow = nullptr, float* SlowRun = nullptr)
	{
		float Slow = 0.f;
		for (float T = 0.f; T < Seconds; T += 1.f / 30.f)
		{
			const float Scale = F.TimeScale();
			if (MaxSlow && Scale < *MaxSlow) *MaxSlow = Scale;
			Slow = Scale < 0.999f ? Slow + 1.f / 30.f : 0.f;
			if (SlowRun && Slow > *SlowRun) *SlowRun = Slow;
			const EEvent E = F.Tick(1.f / 30.f, Scale / 30.f);
			if (E != EEvent::None) return E;
		}
		return EEvent::None;
	}
	bool Same(const char* A, const char* B) { return std::string(A) == B; }
	bool PromptUp3Words() { return std::string(PoundLine).size() > 0 && std::string(PoundWord) != PromptWord(EPrompt::Tap); }
	// v3: on to the next prompt (through the catch's and the beats' events)
	bool ToPrompt3(Finisher& F)
	{
		for (int I = 0; I < 8; ++I) { const EEvent E = Run3(F, 3.f); if (E == EEvent::PromptShown) return true; if (E == EEvent::None || E == EEvent::Failed) return false; }
		return false;
	}
}

int main(int Argc, char** Argv)
{
	const std::string Root = Argc > 1 ? Argv[1] : "..";

	// ---- arming ----
	{
		Finisher F;
		Check(!F.CanStart(2, 0.1f, 2.f, true), "not in phase 2");
		Check(!F.CanStart(3, 0.2f, 2.f, true), "not above a tenth of his health");
		Check(!F.CanStart(3, 0.1f, 9.f, true), "not with Arin 9 m away");
		Check(!F.CanStart(3, 0.1f, 2.f, false), "not while Arin is not free (rolling, hit, falling)");
		Check(F.CanStart(3, 0.1f, 2.f, true) && F.CanStart(3, 0.05f, 6.9f, true), "phase 3, at the floor, Arin within 7 m: it starts");
		Check(!F.CanStart(3, 0.f, 2.f, true), "not on a dead Warden");
	}
	// ---- v2: the full pass: caught, RESIST (mash), TWIST (swipe), RIP (hold), the spin, STRIKE (tap) ----
	{
		Finisher F;
		Check(F.Start(false) == EEvent::Started && F.Active() && F.Phase == EPhase::Catch, "start: his overhead slam, caught (the first beat)");
		Check(F.Shot() == 1 && F.TimeScale() > 0.95f, "the close two-shot from the start; time still whole as the slam falls");
		Check(F.Press() == EEvent::None, "a tap during the catch is not taken (no prompt yet)");
		Check(Run(F, 2.f) == EEvent::Caught && F.bCaught, "the haft caught partway into the beat (the clang)");
		Check(F.TimeScale() <= PromptTimeScale + 0.01f, "slow motion from the catch");
		Check(Run(F, 2.f) == EEvent::PromptShown && F.Current() == EPrompt::Mash, "then RESIST");
		Check(std::string(PromptWord(EPrompt::Mash)) == "RESIST" && std::string(PromptInput(EPrompt::Mash)) == "TAP FAST", "RESIST reads TAP FAST");
		Check(F.Left() > 0.95f && F.Fill() == 0.f, "the ring starts full, the mash meter empty");
		Check(F.TimeScale() == PromptTimeScale && PromptTimeScale >= 0.25f && PromptTimeScale <= 0.4f, "a third of time under a prompt");
		for (int I = 0; I < MashNeed - 1; ++I) Check(F.Press() == EEvent::Mashed, "RESIST: each tap pushes back (" + std::to_string(I + 1) + ")");
		Check(F.Fill() > 0.8f && F.Fill() < 1.f, "the meter nearly full");
		Check(F.Swipe() == EEvent::None, "RESIST: a swipe does not count");
		Check(F.Press() == EEvent::StepPassed && F.Phase == EPhase::Beat, "the sixth tap holds the weight off");
		F.Release();
		Check(Run(F, 2.f) == EEvent::PromptShown && F.Current() == EPrompt::Swipe, "then TWIST");
		Check(F.Press() == EEvent::None && F.Phase == EPhase::Prompt, "TWIST: a tap does not pass it");
		F.Release();
		Check(F.Swipe() == EEvent::StepPassed, "TWIST: a swipe turns the haft");
		Check(Run(F, 2.f) == EEvent::PromptShown && F.Current() == EPrompt::Hold, "then RIP");
		Check(F.Press() == EEvent::None, "RIP: a press alone does not pass");
		Check(Run(F, HoldNeed + 0.1f) == EEvent::StepPassed && F.Phase == EPhase::Spin, "RIP held 0.8 s tears it away: Arin spins with it");
		F.Release();
		Check(F.TimeScale() == SpinTimeScale && F.Shot() == 1 && F.Press() == EEvent::None, "the spin: no prompt, half slow, still the two-shot");
		Check(Run(F, SpinSeconds + 0.1f) == EEvent::PromptShown && F.Current() == EPrompt::Tap, "then STRIKE");
		Check(F.Window() == TapWindow && TapWindow >= 1.5f && TapWindow <= 2.5f, "STRIKE: a short readable window");
		Check(F.Press() == EEvent::Won && F.bWon && F.Phase == EPhase::Won, "STRIKE: the killing blow");
		Check(F.Shot() == 2 && F.TimeScale() == 1.f, "the kill: the wide low shot, time whole (the hit-stop holds it)");
		Check(KillAt < WonSeconds && KillHitStop >= 0.25f && KillHitStop <= 0.35f && StepHitStop >= 0.12f && StepHitStop <= 0.2f, "hit-stop: 120-200 ms a step, 250-350 ms on the kill");
		Check(Run(F, WonSeconds + 0.2f) == EEvent::Finished && F.Phase == EPhase::Done && !F.Active(), "won: done after his fall");
		Check(F.Start(false) == EEvent::None && !F.CanStart(3, 0.1f, 1.f, true), "a won finisher never starts again");
	}
	// ---- the windows ----
	{
		Check(MashWindow == 2.4f && SwipeWindow == 2.f && HoldWindow == 2.f && TapWindow == 1.6f, "windows 2.4 / 2.0 / 2.0 / 1.6 s");
		Finisher F;
		F.Fails = 1;
		F.Start(false);
		Run(F, 2.f); Run(F, 2.f);
		Check(F.Current() == EPrompt::Mash && F.Window() == MashWindow * 1.25f, "one miss: every window a quarter wider");
		Finisher G;
		G.Fails = 3;
		G.Start(false);
		Run(G, 2.f); Run(G, 2.f);
		Check(G.Window() == MashWindow * 1.5f, "widened twice at most");
	}
	// ---- RIP let go early keeps what it held ----
	{
		Finisher F;
		F.Start(false);
		Run(F, 2.f); Run(F, 2.f);
		for (int I = 0; I < MashNeed; ++I) F.Press();
		F.Release();
		Run(F, 2.f);
		F.Swipe();
		Run(F, 2.f);
		Check(F.Current() == EPrompt::Hold, "at RIP");
		F.Press();
		Run(F, 0.3f);
		F.Release();
		const float Kept = F.Held;
		Run(F, 0.3f);
		Check(Kept > 0.25f && F.Held == Kept && F.Phase == EPhase::Prompt, "RIP released early: the fill stays, the prompt waits");
		F.Press();
		Check(Run(F, 0.7f) == EEvent::StepPassed, "pressed again: it finishes the rip");
	}
	// ---- a miss: a little damage, a shove, re-armed from the first beat ----
	{
		Finisher F;
		F.Start(false);
		Run(F, 2.f); Run(F, 2.f);
		for (int I = 0; I < MashNeed - 2; ++I) F.Press();
		Check(Run(F, MashWindow + 0.1f) == EEvent::Failed && F.Phase == EPhase::Shoved && F.Fails == 1, "RESIST not mashed enough in time: he shoves Arin off");
		Check(ShoveHealthShare == 0.06f, "a miss costs 6% of Arin's health");
		// the shove never kills (it has no death of its own: at 6% or less he stood at zero, the fight running)
		Check(std::fabs(ShoveDamage(100.f, 100.f) - 6.f) < 1e-4f && std::fabs(ShoveDamage(50.f, 125.f) - 7.5f) < 1e-4f, "the shove takes 6% of his full health");
		Check(std::fabs(ShoveDamage(6.f, 100.f) - 5.f) < 1e-4f && std::fabs(ShoveDamage(3.f, 100.f) - 2.f) < 1e-4f, "at 6% or less the shove leaves him 1 health");
		Check(ShoveDamage(1.f, 100.f) == 0.f && ShoveDamage(0.5f, 100.f) == 0.f && ShoveDamage(0.f, 100.f) == 0.f, "at 1 health or less the shove takes nothing");
		{
			bool bAlive = true;
			for (float Hp = 0.25f; Hp <= 125.f; Hp += 0.25f) if (Hp - ShoveDamage(Hp, 125.f) <= 0.f) bAlive = false;
			Check(bAlive, "the shove never leaves him at zero");
		}
		Check(F.Active() && F.Shot() == 0 && F.TimeScale() == 1.f, "the shove is part of the sequence; the lens and time back to the fight's");
		Check(Run(F, ShoveSeconds + RearmSeconds + 0.2f) == EEvent::Rearmed && F.Phase == EPhase::Idle && !F.Active(), "the fight resumes, armed again 2.5 s after the shove");
		Check(RearmSeconds == 2.5f && F.CanStart(3, 0.1f, 2.f, true), "re-armed: it can start again");
		Check(F.Start(false) == EEvent::Started && F.Starts == 2 && F.Phase == EPhase::Catch && F.Step == 0 && F.Mashes == 0, "the retry starts from the catch, never from where it failed (and never a fight restart)");
		Run(F, 2.f); Run(F, 2.f);
		for (int I = 0; I < MashNeed; ++I) F.Press();
		Run(F, 2.f);
		Check(F.Current() == EPrompt::Swipe && Run(F, SwipeWindow * 1.25f + 0.1f) == EEvent::Failed && F.Fails == 2, "a TWIST never swiped: the second miss");
		for (int Round = 0; Round < 2; ++Round)
		{
			Run(F, ShoveSeconds + RearmSeconds + 0.2f);
			F.Start(false);
			Run(F, 2.f); Run(F, 2.f);
			Run(F, MashWindow * 1.5f + 0.1f);
		}
		Check(F.Fails == 4 && F.StrikeAlone(), "four misses");
		Run(F, ShoveSeconds + RearmSeconds + 0.2f);
		F.Start(false);
		Check(F.Steps().size() == 1 && F.Steps()[0] == EPrompt::Tap, "after four misses: the STRIKE alone");
		Run(F, 2.f); Run(F, 2.f);
		Check(F.Window() == StrikeAloneWindow && F.Left() > 0.95f, "with a 3 s window");
		Check(F.Swipe() == EEvent::Won, "and a swipe counts as the tap there");
	}
	// ---- never stuck: every phase ends by time, whatever the input ----
	{
		Finisher F;
		F.Start(false);
		int Guard = 0;
		bool bStuck = false;
		for (int Round = 0; Round < 7; ++Round)
		{
			float Spent = 0.f;
			while (F.Active() || F.Phase == EPhase::Cooldown)
			{
				F.Tick(1.f / 30.f);
				Spent += 1.f / 30.f;
				if (Spent > CatchSeconds + MashWindow * 2.f + StrikeAloneWindow + ShoveSeconds + RearmSeconds + 1.f) { bStuck = true; break; }
				if (++Guard > 100000) { bStuck = true; break; }
			}
			if (bStuck || F.Phase != EPhase::Idle) break;
			F.Start(false);
		}
		Check(!bStuck, "no input: every round ends by time (no soft-lock)");
		Check(F.Fails >= 6 && F.Phase == EPhase::Catch, "no input: it keeps re-arming and starting again");
		Finisher G;
		G.Start(false);
		Run(G, 2.f);
		G.Abort();
		Check(G.Phase == EPhase::Cooldown && !G.Active() && G.TimeScale() == 1.f, "aborted (Arin fell): back to the fight at whole time, cooling down");
		Check(Run(G, RearmSeconds + 0.1f) == EEvent::Rearmed, "and armed again");
		Finisher H;
		H.Start(false);
		Run(H, 2.f); Run(H, 2.f);
		for (int I = 0; I < MashNeed; ++I) H.Press();
		H.Release();
		Run(H, 2.f); H.Swipe();
		Run(H, 2.f);
		H.Swipe(); H.Swipe(); H.Release();
		Check(H.Phase == EPhase::Prompt && H.Current() == EPrompt::Hold, "stray swipes on RIP change nothing");
	}
	// ---- the bot's path ----
	{
		Finisher F;
		F.Start(true);
		EEvent Last = EEvent::None;
		int Passed = 0, Caught = 0;
		for (int I = 0; I < 30 * 20 && F.Phase != EPhase::Done; ++I)
		{
			const EEvent E = F.Tick(1.f / 30.f);
			if (E == EEvent::StepPassed || E == EEvent::Won) ++Passed;
			if (E == EEvent::Caught) ++Caught;
			if (E != EEvent::None) Last = E;
		}
		Check(F.Phase == EPhase::Done && F.bWon && Passed == 4 && Caught == 1 && F.Fails == 0 && Last == EEvent::Finished, "Auto: the bot is caught, passes RESIST, TWIST, RIP and STRIKE by itself and wins");
	}
	{
		Finisher F;
		Check(F.AutoAfter == AutoPassAfter, "a bot passes each prompt after 0.5 s unless a recording asks for longer");
		F.AutoAfter = 1.5f;
		F.Start(true);
		int Passed = 0;
		for (int I = 0; I < 30 * 6 && Passed == 0; ++I) if (F.Tick(1.f / 30.f) == EEvent::StepPassed) Passed = I;
		Check(Passed >= 30 * 2 && Passed < 30 * 4, "a longer auto pass holds RESIST on screen (catch 1 s, 1.5 s, then the taps)");
	}
	// ---- the shell ----
	{
		Shell S;
		Check(!S.Intact() && S.Hit("L1") == EShellHit::Open, "no shell: every blow lands whole");
		S.Arm();
		Check(S.Intact() && S.Left == ShellPoints && ShellPoints == 3, "a Rimeshell's shell: 3 points");
		Check(S.Hit("L1") == EShellHit::Glance && S.Hit("fury") == EShellHit::Glance && S.Hit("EM") == EShellHit::Glance && S.Hit("") == EShellHit::Glance, "blades, powers and fire glance off");
		Check(S.Left == 3 && S.Glances == 4, "glances take nothing off");
		Check(S.Hit("HM1") == EShellHit::Chip && S.Left == 2, "a hammer blow chips it");
		Check(S.Hit("HM2") == EShellHit::Chip && S.Left == 1, "the second");
		Check(S.Hit("HM3") == EShellHit::Crack && !S.Intact() && S.bWore, "the third cracks it");
		Check(S.Hit("L1") == EShellHit::Open, "cracked: any weapon finishes it");
		Shell T;
		T.Arm();
		Check(T.Hit("HMS") == EShellHit::Chip && T.Hit("HMS") == EShellHit::Crack, "two slams crack it");
		Check(ShellDamage("HMS") == 2 && ShellDamage("HM3") == 2 && ShellDamage("HM1") == 1 && ShellDamage("L3") == 0, "the shell points of each blow");
		Check(ChipShare > 0.f && ChipShare < 1.f, "a hammer blow on the shell still hurts, less");
	}
	// ---- the floor ----
	{
		Check(ClampToFloor(100.f, 500.f, 80.f, 3, false) == 50.f, "phase 3: a blow stops at a tenth (100 -> 50 of 500)");
		Check(ClampToFloor(50.f, 500.f, 30.f, 3, false) == 0.f, "at the floor: blows do nothing");
		Check(ClampToFloor(50.f, 500.f, 30.f, 3, true) == 30.f, "won: the floor is gone");
		Check(ClampToFloor(300.f, 500.f, 80.f, 2, false) == 80.f, "phases 1-2: untouched");
	}
	// ---- the blows ----
	{
		Check(Blows().size() == 4 && Find("HM1") && Find("HM3") && Find("HMS") && !Find("L1"), "HM1, HM2, HM3 and the slam HMS");
		bool bSlow = true;
		for (const Blow& B : Blows()) bSlow = bSlow && B.Total > 0.6f && B.HitAt < B.Total && B.Damage > 12.f;
		Check(bSlow, "heavy: every blow longer than a chain's (0.6 s) and harder");
		// played faster than keyed (fin_c.py: HM1 0.85 s, strike 0.45; HM2 0.9, 0.5; HM3 1.15, 0.65; HMS 1.3, 0.75)
		auto Played = [](const char* Id, float Keyed, float KeyedHit, float Rate)
		{
			const Blow* B = Find(Id);
			return B && B->Rate == Rate && std::fabs(B->Total * Rate - Keyed) < 1e-4f && std::fabs(B->HitAt * Rate - KeyedHit) < 1e-4f;
		};
		Check(SideSwingRate == 1.25f && OverheadRate == 1.2f, "1.0.48: the side swings at 1.25 times their keyed pace, the overhead blow at 1.2");
		Check(Played("HM1", 0.85f, 0.45f, 1.25f) && Played("HM2", 0.9f, 0.5f, 1.25f) && Played("HM3", 1.15f, 0.65f, 1.2f) && Played("HMS", 1.3f, 0.75f, 1.f), "1.0.48: each blow's length and strike are its keyed ones over its rate (the slam as keyed)");
		Check(V3ClipRate("HM1b") == 1.25f && V3ClipRate("HM2b") == 1.25f && V3ClipRate("HM3b") == 1.2f && V3ClipRate("HMSb") == 1.f && V3ClipRate("FinA_Ready") == 0.f && V3ClipRate("HM1") == 0.f, "1.0.48: the rate the scene checks its montages against");
		Check(std::fabs(V3ClipSeconds("HM1b") - 0.68f) < 1e-4f && std::fabs(V3ClipSeconds("HM2b") - 0.72f) < 1e-4f && std::fabs(V3ClipSeconds("HM3b") - 1.15f / 1.2f) < 1e-4f, "1.0.48: the beatdown plays each blow's clip over its played length (so its montage runs at the rate)");
		Check(ChainOpen == 0.12f && ChainAt(*Find("HM1")) == Find("HM1")->HitAt + 0.12f, "1.0.48: a queued blow takes over 0.12 s after the strike (ChainAt)");
		bool bRoom = true;
		for (int I = 0; I < 3; ++I) bRoom = bRoom && ChainAt(Blows()[static_cast<size_t>(I)]) < Blows()[static_cast<size_t>(I)].Total - 0.15f;
		Check(bRoom, "1.0.48: every blow of the string is cut well before its clip ends");
		Check(Find("HM3")->bBreakGuard && Find("HMS")->bBreakGuard && !Find("HM1")->bBreakGuard, "the third blow and the slam break guards and stagger armour");
		Check(Find("HMS")->bArea && Find("HMS")->ReachM >= 3.5f, "the slam: everything within 3.5 m");
		Combo C;
		Check(C.Light() == EAct::Swing1 && C.Busy(), "LIGHT: the first blow");
		Check(C.Light() == EAct::None && C.bQueued, "LIGHT again: the second queued");
		bool bStruck = false; EAct Next = EAct::None;
		for (int I = 0; I < 60 && Next != EAct::Swing2; ++I) { const EAct E = C.Tick(1.f / 30.f); if (E == EAct::Strike) bStruck = true; if (E == EAct::Swing2) Next = E; }
		Check(bStruck && Next == EAct::Swing2 && C.Step == 2, "the first lands, then the second starts");
		C.Light();
		for (int I = 0; I < 60 && Next != EAct::Swing3; ++I) Next = C.Tick(1.f / 30.f) == EAct::Swing3 ? EAct::Swing3 : Next;
		Check(Next == EAct::Swing3 && C.Step == 3, "the third");
		// the fourth blow is the slam, the string's end
		Check(C.Light() == EAct::None && C.bQueued, "1.0.49: LIGHT in the third queues the fourth blow");
		for (int I = 0; I < 60 && Next != EAct::Slam; ++I) Next = C.Tick(1.f / 30.f) == EAct::Slam ? EAct::Slam : Next;
		Check(Next == EAct::Slam && C.Step == 4 && C.Current() == Find("HMS"), "1.0.49: the fourth blow is the slam");
		Check(C.Light() == EAct::None && !C.bQueued, "1.0.49: nothing queues after the slam: the string is four");
		for (int I = 0; I < 90; ++I) C.Tick(1.f / 30.f);
		Check(!C.Busy() && C.Next == 0 && C.Light() == EAct::Swing1, "the string ends with the slam; the next LIGHT starts it again");
		C.Cancel();
		C.HeavyDown();
		for (int I = 0; I < 10; ++I) C.Tick(1.f / 30.f);
		Check(C.HeavyUp() == EAct::Swing1, "HEAVY let go before 0.6 s: a plain first blow");
		C.Cancel();
		C.HeavyDown();
		for (int I = 0; I < 21; ++I) C.Tick(1.f / 30.f);
		Check(C.HeavyUp() == EAct::Slam && C.Step == 4 && C.Current() == Find("HMS"), "HEAVY held 0.6 s and let go: the slam");
		bool bSlam = false;
		for (int I = 0; I < 60; ++I) if (C.Tick(1.f / 30.f) == EAct::Strike) bSlam = true;
		Check(bSlam && !C.Busy(), "the slam lands once, then the hammer is free");
	}
	// ---- the string's cadence ----
	{
		// a queued blow never starts before the strike, nor before ChainAt; and never waits for the clip's end
		Combo C;
		C.Light();
		C.Light();
		float T = 0.f, Struck = -1.f, Next = -1.f;
		for (int I = 0; I < 60 && Next < 0.f; ++I)
		{
			const EAct E = C.Tick(1.f / 30.f);
			T += 1.f / 30.f;
			if (E == EAct::Strike) Struck = T;
			if (E == EAct::Swing2) Next = T;
		}
		const Blow& B1 = *Find("HM1");
		Check(Struck > 0.f && Next > Struck && Next >= ChainAt(B1) - 1e-4f && Next < ChainAt(B1) + 1.f / 30.f + 1e-4f && Next < B1.Total, "1.0.48: a blow queued before the strike starts at ChainAt, inside the first one's clip");
		// a tap after ChainAt but before the clip's end still chains, on the next frame
		Combo L;
		L.Light();
		for (int I = 0; I < 60 && L.T < ChainAt(B1) + 0.04f; ++I) L.Tick(1.f / 30.f);
		const bool bStillIn = L.Busy() && L.Step == 1;
		L.Light();
		Check(bStillIn && L.Tick(1.f / 30.f) == EAct::Swing2 && L.Step == 2, "1.0.48: a late tap in the recovery cuts it at once");
		// no tap: the blow plays its whole clip and the string ends there
		Combo N;
		N.Light();
		float NT = 0.f;
		for (int I = 0; I < 60 && N.Busy(); ++I) { N.Tick(1.f / 30.f); NT += 1.f / 30.f; }
		Check(!N.Busy() && NT >= B1.Total - 1e-4f && NT < B1.Total + 1.f / 30.f + 1e-4f, "1.0.48: a blow nobody follows plays out (0.68 s) and the string ends");
		// thumbs at 30 fps: every frame, 8 taps a second, one tap on each strike
		struct Cadence { float Strikes[3] = { 0.f, 0.f, 0.f }; int N = 0; float MaxToNext = 0.f, End = 0.f; };
		auto String = [](int Mode)
		{
			Cadence R;
			Combo S;
			S.Light();
			float Now = 0.f, Tap = 0.125f, Last = -1.f;
			for (int I = 0; I < 300 && S.Busy(); ++I)
			{
				if (Mode == 0) S.Light();
				else if (Mode == 1 && Now >= Tap - 1e-4f) { Tap += 0.125f; S.Light(); }
				const EAct E = S.Tick(1.f / 30.f);
				Now += 1.f / 30.f;
				if (E == EAct::Strike) { if (R.N < 3) R.Strikes[R.N] = Now; ++R.N; Last = Now; if (Mode == 2) S.Light(); }
				if (E == EAct::Swing2 || E == EAct::Swing3 || E == EAct::Slam) R.MaxToNext = std::max(R.MaxToNext, Now - Last);
			}
			R.End = Now;
			return R;
		};
		const Cadence Every = String(0), Eight = String(1), OnStrike = String(2);
		for (const Cadence* R : { &Every, &Eight, &OnStrike })
			Check(R->N == StringBlows && R->MaxToNext <= 0.2f && R->Strikes[2] < 1.75f && R->End < 3.1f, "1.0.48: a tapping thumb: the whole string (1.0.49: four blows, the slam last), at most 0.2 s from a strike to the next swing, the third landing by 1.75 s (1.0.47: 0.40 s, 2.43 s)");
		std::printf("  fight string, strikes at %.2f, %.2f, %.2f s, over at %.2f s; slowest strike to next swing %.3f s\n", Every.Strikes[0], Every.Strikes[1], Every.Strikes[2], Every.End, Every.MaxToNext);
	}
	// ---- the string's place is kept ComboGrace s after a blow plays out, so a slower thumb still walks the string; DPS ----
	{
		const float Dt = 1.f / 30.f;
		Check(ComboGrace >= 0.4f && ComboGrace <= 0.6f && StringBlows == 4, "1.0.49: four blows a string, its place kept 0.4-0.6 s after a blow");
		Combo G;
		G.Light();
		for (int I = 0; I < 60 && G.Busy(); ++I) G.Tick(Dt);
		Check(!G.Busy() && G.Next == 2 && G.Grace > 0.f, "1.0.49: HM1 played out, HM2 is next for a moment");
		for (int I = 0; I < 6; ++I) G.Tick(Dt);
		Check(G.Light() == EAct::Swing2 && G.Step == 2, "1.0.49: a LIGHT 0.2 s after HM1 ended swings HM2 (1.0.48: HM1 again)");
		Combo P;
		P.Light();
		for (int I = 0; I < 60 && P.Busy(); ++I) P.Tick(Dt);
		for (float T = 0.f; T < ComboGrace + 0.05f; T += Dt) P.Tick(Dt);
		Check(P.Next == 0 && P.Light() == EAct::Swing1, "1.0.49: a pause past the grace starts the string again");
		Combo X;
		X.Light();
		for (int I = 0; I < 60 && X.Busy(); ++I) X.Tick(Dt);
		X.Cancel();
		Check(X.Next == 0 && X.Light() == EAct::Swing1, "1.0.49: a roll (Cancel) ends the string");
		// a thumb tapping every Every s for 12 s: the blows played, the longest string, the damage a second; Old: 1.0.48's
		// rules (no grace, three blows) for the before / after
		struct Out { int Blows = 0, Distinct = 0, Longest = 0; float Dps = 0.f; };
		auto Thumb = [&](float Every, bool bOld)
		{
			Out R;
			Combo S;
			float Damage = 0.f, NextTap = 0.f;
			int Run = 0;
			bool Seen[5] = { false, false, false, false, false };
			auto Played = [&](EAct E)
			{
				const int K = E == EAct::Swing1 ? 1 : E == EAct::Swing2 ? 2 : E == EAct::Swing3 ? 3 : E == EAct::Slam ? 4 : 0;
				if (!K) return;
				++R.Blows;
				Run = K == 1 ? 1 : Run + 1;
				R.Longest = std::max(R.Longest, Run);
				Seen[K] = true;
			};
			for (float T = 0.f; T < 12.f; T += Dt)
			{
				S.bString4 = !bOld;
				if (T >= NextTap - 1e-4f) { NextTap += Every; Played(S.Light()); }
				const EAct E = S.Tick(Dt);
				if (E == EAct::Strike && S.Current()) Damage += S.Current()->Damage;
				else Played(E);
			}
			for (int K = 1; K <= 4; ++K) R.Distinct += Seen[K] ? 1 : 0;
			R.Dps = Damage / 12.f;
			return R;
		};
		for (const float Every : { 0.75f, 0.45f, 0.2f })
		{
			const Out Now = Thumb(Every, false), Was = Thumb(Every, true);
			std::printf("  hammer thumb every %.2f s: 1.0.48 %d blows, %d distinct, longest string %d, %.1f dps; 1.0.49 %d blows, %d distinct, longest string %d, %.1f dps\n",
				Every, Was.Blows, Was.Distinct, Was.Longest, Was.Dps, Now.Blows, Now.Distinct, Now.Longest, Now.Dps);
			Check(Now.Distinct == 4 && Now.Longest == 4, "1.0.49: a thumb tapping every " + std::to_string(Every) + " s plays all four blows in a string");
			Check(Now.Dps >= Was.Dps * 0.95f, "1.0.49: and does no less damage a second than 1.0.48's string");
		}
		const Out Slow = Thumb(0.75f, true);
		Check(Slow.Longest == 1 && Slow.Distinct == 1, "tapping every 0.75 s swung HM1 again and again");
	}
	// ---- the attack buffer ----
	{
		const float Dt = 1.f / 30.f;
		AttackBuffer::Gate Busy, Free, Void;
		Free.bFree = true;
		Void.bVoid = true;
		// Seconds of ticks on which Arin is not free (the combo ticking on: a blow carries through a hit)
		auto Hold = [&](AttackBuffer& B, Combo& C, float Seconds) { for (float T = 0.f; T < Seconds - 1e-4f; T += Dt) { B.Serve(C, Dt, BufferLife, Busy); C.Tick(Dt); } };
		Check(BufferLife == 0.30f, "1.0.49: a press is kept 0.30 s");
		{
			AttackBuffer B;
			Combo C;
			B.Push(true);
			Hold(B, C, 0.25f);
			const EAct E = B.Serve(C, Dt, BufferLife, Free);
			Check(E == EAct::Swing1 && C.Step == 1 && !B.Has(), "1.0.49: a LIGHT pressed as a 0.25 s stagger begins starts HM1 on his first free tick");
		}
		{
			AttackBuffer B;
			Combo C;
			B.Push(true);
			Hold(B, C, 0.43f);
			const EAct E = B.Serve(C, Dt, BufferLife, Free);
			bool bLater = false;
			for (int I = 0; I < 15; ++I) bLater |= B.Serve(C, Dt, BufferLife, Free) != EAct::None;
			Check(E == EAct::None && !bLater && C.Step == 0 && !B.Has(), "1.0.49: one pressed as a whole 0.43 s stagger begins is dropped (the hit still costs a press)");
		}
		{
			// the latest wins: a second LIGHT restarts the press's age; a HEAVY after a LIGHT is the HEAVY, and the other way
			AttackBuffer B;
			Combo C;
			B.Push(true);
			Hold(B, C, 0.2f);
			B.Push(true);
			Hold(B, C, 0.23f);
			Check(B.Serve(C, Dt, BufferLife, Free) == EAct::Swing1, "1.0.49: the latest press counts: pressed again 0.2 s into a 0.43 s stagger, it fires");
			AttackBuffer B2;
			Combo C2;
			AttackBuffer::Gate FreeHeld = Free;
			FreeHeld.bHeavyHeld = true;
			B2.Push(true);
			B2.Push(false);
			Hold(B2, C2, 0.1f);
			Check(B2.Serve(C2, Dt, BufferLife, FreeHeld) == EAct::None && C2.bCharging && C2.Step == 0 && !B2.Has(), "1.0.49: LIGHT then HEAVY (still held): the charge starts, no blow");
			AttackBuffer B3;
			Combo C3;
			B3.Push(false);
			B3.Push(true);
			Check(B3.Serve(C3, Dt, BufferLife, Free) == EAct::Swing1 && !C3.bCharging, "1.0.49: HEAVY then LIGHT: the LIGHT");
			// a HEAVY tapped and let go inside the stagger: the plain first blow a free tap is (this reverses r1049's first
			// cut, which threw it away: 14 of 60 buffered presses in hammer49d)
			AttackBuffer B4;
			Combo C4;
			B4.Push(false);
			Hold(B4, C4, 0.1f);
			B4.Release(false);
			Hold(B4, C4, 0.15f);
			const EAct E4 = B4.Serve(C4, Dt, BufferLife, Free);
			Check(E4 == EAct::Swing1 && C4.Step == 1 && !C4.bCharging && !B4.Has(), "1.0.49: a HEAVY tapped inside a 0.25 s stagger starts HM1 on his first free tick, as a free tap does");
			AttackBuffer B5;
			Combo C5;
			B5.Push(false);
			B5.Release(false);
			Hold(B5, C5, 0.43f);
			bool bAny5 = false;
			for (int I = 0; I < 10; ++I) bAny5 |= B5.Serve(C5, Dt, BufferLife, Free) != EAct::None;
			Check(!bAny5 && C5.Step == 0 && !C5.bCharging && !B5.Has(), "1.0.49: a HEAVY tap at the start of a 0.43 s stagger is dropped");
			// latest wins across LIGHT and the HEAVY tap, both ways
			AttackBuffer B6;
			Combo C6;
			B6.Push(true);
			B6.Push(false);
			B6.Release(false);
			Check(B6.Serve(C6, Dt, BufferLife, Free) == EAct::Swing1 && !C6.bCharging && C6.Step == 1, "1.0.49: LIGHT then a HEAVY tap: the tap, HM1");
			AttackBuffer B7;
			Combo C7;
			B7.Push(false);
			B7.Release(false);
			B7.Push(true);
			AttackBuffer::Gate FreeHeld7 = Free;
			FreeHeld7.bHeavyHeld = true; // (HEAVY down again by then: a kept HEAVY would start the charge, the LIGHT swings)
			Check(!B7.bTap && B7.Serve(C7, Dt, BufferLife, FreeHeld7) == EAct::Swing1 && C7.Step == 1 && !C7.bCharging, "1.0.49: a HEAVY tap then LIGHT: the LIGHT (a new press clears the tap)");
			// mid-string the two differ: a HEAVY tap then a LIGHT, freed with HM1 in the air, queues HM2 (a kept tap would do nothing)
			AttackBuffer Bm;
			Combo Cm;
			Cm.Light();
			Bm.Push(false);
			Bm.Release(false);
			Bm.Push(true);
			Hold(Bm, Cm, 0.1f);
			Check(Cm.Step == 1 && Bm.Serve(Cm, Dt, BufferLife, Free) == EAct::None && Cm.bQueued && Cm.Step == 1 && !Bm.Has(), "1.0.49: mid-string, a HEAVY tap then a LIGHT: the LIGHT queues HM2 (the latest wins)");
			// and the tap's life runs from the press, not the let-go: held 0.2 s, let go, freed 0.2 s later is dropped
			AttackBuffer B5b;
			Combo C5b;
			B5b.Push(false);
			Hold(B5b, C5b, 0.2f);
			B5b.Release(false);
			Hold(B5b, C5b, 0.2f);
			bool bAny5b = false;
			for (int I = 0; I < 5; ++I) bAny5b |= B5b.Serve(C5b, Dt, BufferLife, Free) != EAct::None;
			Check(!bAny5b && C5b.Step == 0 && !C5b.bCharging && !B5b.Has(), "1.0.49: a HEAVY held 0.2 s and let go inside the stagger is dropped 0.4 s after the press (its life runs from the press)");
			AttackBuffer B8;
			Combo C8;
			B8.Push(false);
			Hold(B8, C8, 0.1f);
			Check(B8.Serve(C8, Dt, BufferLife, FreeHeld) == EAct::None && C8.bCharging && C8.Step == 0, "1.0.49: a HEAVY still held on his first free tick starts the charge, as before");
			// a tap that meets a string in the air is nothing, as a free tap mid-string is
			AttackBuffer B9;
			Combo C9;
			C9.Light();
			B9.Push(false);
			B9.Release(false);
			Hold(B9, C9, 0.1f);
			const int Step9 = C9.Step;
			const bool bQ9 = C9.bQueued;
			Check(Step9 == 1 && B9.Serve(C9, Dt, BufferLife, Free) == EAct::None && C9.Step == Step9 && C9.bQueued == bQ9 && !C9.bCharging && !B9.Has(), "1.0.49: a HEAVY tap freed with a string in the air does nothing (no queue, no restart), and is gone");
			// nothing after his death, a finisher, a scene: the void gate
			AttackBuffer B10;
			Combo C10;
			B10.Push(false);
			B10.Release(false);
			Check(B10.Serve(C10, Dt, BufferLife, Void) == EAct::None && C10.Step == 0 && !B10.Has(), "1.0.49: a HEAVY tap is gone on death, a finisher or a scene");
		}
		{
			// mid-string: hit as HM1 lands, free again before its clip ends: the LIGHT queues HM2; the string does not restart
			AttackBuffer B;
			Combo C;
			C.Light();
			for (int I = 0; I < 60 && !C.bStruck; ++I) C.Tick(Dt);
			B.Push(true);
			Hold(B, C, 0.25f);
			const bool bInAir = C.Busy() && C.Step == 1;
			const float T1 = C.T;
			const EAct E = B.Serve(C, Dt, BufferLife, Free);
			Check(bInAir && E == EAct::None && C.bQueued && C.Step == 1 && C.T == T1, "1.0.49: freed with HM1 still in the air, the LIGHT queues the next blow (HM1 is not started again)");
			Check(C.Tick(Dt) == EAct::Swing2 && C.Step == 2, "1.0.49: and HM2 follows at once (past HM1's ChainAt)");
			// in the third blow a press queues the fourth, the slam (past HM3's ChainAt it starts at once)
			AttackBuffer B3;
			Combo C3;
			C3.Step = 3;
			C3.T = Find("HM3")->Total - 0.1f;
			C3.bStruck = true;
			B3.Push(true);
			EAct Got = EAct::None;
			for (int I = 0; I < 6 && Got == EAct::None; ++I) { Got = B3.Serve(C3, Dt, BufferLife, Free); if (Got == EAct::None) Got = C3.Tick(Dt); }
			Check(Got == EAct::Slam && C3.Step == 4, "1.0.49: pressed in a stagger during HM3's recovery, the slam follows (the string's end)");
		}
		{
			// a roll drops the string (TickHammer); a LIGHT pressed late in the roll starts HM1 as it ends
			AttackBuffer B;
			Combo C;
			C.Light();
			for (int I = 0; I < 6; ++I) C.Tick(Dt);
			C.Cancel();
			Hold(B, C, 0.3f);
			B.Push(true);
			Hold(B, C, 0.2f);
			const EAct E = B.Serve(C, Dt, BufferLife, Free);
			Check(E == EAct::Swing1 && C.Step == 1 && C.T == 0.f, "1.0.49: a roll, then the LIGHT pressed in its last 0.2 s starts HM1 when it ends");
			AttackBuffer B2;
			Combo C2;
			B2.Push(true);
			Hold(B2, C2, 0.5f);
			Check(B2.Serve(C2, Dt, BufferLife, Free) == EAct::None && C2.Step == 0, "1.0.49: one pressed as a 0.5 s roll began is dropped");
		}
		{
			// death, a finisher, a cinematic, the hammer put away: the press is gone and never fires afterwards
			int Fired = 0;
			for (int K = 0; K < 3; ++K)
			{
				AttackBuffer B;
				Combo C;
				B.Push(K != 1);
				B.Serve(C, Dt, BufferLife, Void);
				AttackBuffer::Gate After = Free;
				After.bHeavyHeld = true;
				for (int I = 0; I < 9; ++I) if (B.Serve(C, Dt, BufferLife, After) != EAct::None || C.bCharging || C.Busy()) ++Fired;
				if (B.Has()) ++Fired;
			}
			Check(Fired == 0, "1.0.49: nothing fires after his death, a finisher or a cinematic (the press is void at once)");
		}
		{
			// lg.AttackBuffer 0: dropped as before
			AttackBuffer B;
			Combo C;
			B.Push(true);
			B.Serve(C, Dt, 0.f, Busy);
			Check(B.Serve(C, Dt, 0.f, Free) == EAct::None && C.Step == 0, "1.0.49: lg.AttackBuffer 0 keeps nothing (the r1048 behaviour)");
		}
	}
	// ---- the buffer and the carry wired in the game ----
	{
		const std::string Src = Root + "/LastGod/Source/LastGod";
		const std::string Rt = Read(Src + "/Private/LGHammerRuntime.cpp"), Ch = Read(Src + "/Private/LGCharacter.cpp");
		auto Body = [&](const std::string& Text, const std::string& Head, size_t Len) { const size_t At = Text.find(Head); return At == std::string::npos ? std::string() : Text.substr(At, Len); };
		const std::string In = Body(Rt, "void ALGCharacter::HammerInput(bool bLight, bool bPressed)", 1800), Tick = Body(Rt, "void ALGCharacter::TickHammerBuffer(float Dt)", 1400);
		Check(Has(Rt, "TEXT(\"lg.AttackBuffer\"), LGCore::Hammer::BufferLife,"), "1.0.49: lg.AttackBuffer, default the core's 0.30 s");
		Check(Has(In, "HammerBuffer.Push(bLight);") && Has(In, "HammerBuffer.Release(bLight);") && Has(In, "if (bFree || CVarAttackBuffer.GetValueOnGameThread() <= 0.f) HammerBuffer.Clear();"), "1.0.49: a press he cannot act on is buffered; one he can act on clears an older one");
		Check(Has(Tick, "G.bVoid = Health->IsDead() || FinisherFoe.IsValid() || bHammerFinGrip || bCinematic || !bHammerOut;") && Has(Tick, "G.bFree = IsFreeToAttack();") && Has(Tick, "G.bHeavyHeld = bHammerHeavyHeld;"), "1.0.49: the buffer void on his death, a finisher, a cinematic, the hammer away");
		const size_t Serve = Rt.find("TickHammerBuffer(Dt);"), Rests = Rt.find("bHammerResting = HammerCarry.Rests(Dt,"), Away = Rt.find("if (!bHammerOut || FinisherFoe.IsValid()) return;", Rests == std::string::npos ? 0 : Rests);
		Check(Serve != std::string::npos && Rests != std::string::npos && Away != std::string::npos && Serve < Rests && Rests < Away, "1.0.49: served every tick before the carry is decided (a buffered blow takes the hammer into his hand that tick, as a direct press does) and before the hammer-away return (a void press is cleared, never kept)");
		Check(Has(Rt, "if (!bHammerOut) HammerCarry = H::Carry{};") && Has(Rt, "bHammerResting = HammerCarry.Rests(Dt, bHammerOut && ("), "1.0.49: the hold after a blow counts only the hammer's own (a chains move with it put away does not keep it in his hand on the draw)");
		const std::string Grip = Body(Rt, "bool ALGCharacter::HammerRestGrip(FVector& Wrist, FVector& Pommel) const", 1200);
		Check(Has(Grip, "HammerMesh->GetSocketTransform(TEXT(\"weapon_r\"), RTS_Component) * HammerRestWorld();") && Has(Body(Rt, "FTransform ALGCharacter::HammerRestWorld() const", 600), "HammerRestRel") && !Has(Grip, "const FTransform G = HammerMesh->GetSocketTransform(TEXT(\"weapon_r\"));"), "1.0.49: the wrist's IK aims at the haft as it lies at rest, not at the hammer on its way");
		const std::string Tether = Read(Src + "/Private/LGTetherComponent.cpp");
		const size_t PlacedAt = Tether.find("if (ALGCharacter* Hero = Cast<ALGCharacter>(GetOwner())) Hero->PlaceHammerAfterAnim(DeltaTime);"), RiseAt = Tether.find("Anim->CarryRise[0] = Hero->HammerCarryRise();");
		Check(PlacedAt != std::string::npos && RiseAt != std::string::npos && PlacedAt < RiseAt && Has(Tether, "PrimaryComponentTick.TickGroup = TG_PostUpdateWork;") && Has(Rt, "return HammerMoveT >= 0.f && bHammerMoveHand && HammerGripMove.bToRest ? HammerGripMove.Rise : H::RestRise;"),
			"1.0.49 r4: the move to his shoulder is placed after the animation (the tether's TG_PostUpdateWork tick), before the IK's rise is set, and the rise lasts as long as the turn");
		Check(Has(Body(Rt, "void ALGCharacter::ToggleHammer()", 1600), "HammerBuffer.Clear();") && Has(Body(Rt, "bool ALGCharacter::HammerYieldsTo(FName Action, bool bPressed)", 1200), "HammerBuffer.Clear();")
			&& Has(Body(Rt, "void ALGCharacter::SetFinisherFoe(ALGEnemy* Foe)", 400), "HammerBuffer.Clear();") && Has(Body(Ch, "void ALGCharacter::Respawn(", 1200), "HammerBuffer.Clear();"), "1.0.49: cleared on a weapon swap, a chain move, a finisher and a respawn");
		Check(Has(Rt, "bHammerResting = HammerCarry.Rests(Dt,") && Has(Body(Rt, "bool ALGCharacter::HammerRests() const", 700), "return bHammerResting;"), "1.0.49: the shoulder rest follows H::Carry");
		const std::string Carry = Body(Rt, "void ALGCharacter::CarryHammer(float Dt)", 12000);
		Check(Has(Carry, "bHammerMoveHand = (Was == 1 && Want == 3) || (Was == 3 && Want == 1);") && Has(Carry, "const H::GripMove::Frame F = HammerGripMove.Step(Dt);") && Has(Carry, "HammerGripMove.bToRest = Want == 3;") && Has(Carry, "const FTransform From = HammerMoveFrom * Hand;"), "1.0.49: hand to shoulder and back in his hand's frame (H::GripMove), from where it was drawn at the switch");
		const size_t SwitchAt = Carry.find("HammerGripMove.bToRest = Want == 3;"), KeepAt = Carry.find("if (!(HammerGripMove.bToRest && bHammerMoveHand && HammerMoveT >= 0.f))"), AttachAt = Carry.find("HammerMesh->AttachToComponent(GetMesh(), FAttachmentTransformRules::KeepRelativeTransform, Want == 1 ?");
		const std::string After = Body(Rt, "void ALGCharacter::PlaceHammerAfterAnim(float Dt)", 7000);
		const std::string Done = Body(After, "if (F.bDone)", 600);
		const size_t FromAt = Carry.find("HammerMoveFrom = GripOf(HammerMesh->GetComponentTransform()).GetRelativeTransform(bHammerMoveHand ? HandFrame() : FTransform(GetActorQuat(), GetActorLocation()));");
		Check(FromAt != std::string::npos && SwitchAt < FromAt && FromAt < KeepAt && FromAt < AttachAt, "1.0.49: the drawn pose is caught in his hand's frame for a hand move, before the hammer changes socket (the move starts from it)");
		Check(SwitchAt < KeepAt && KeepAt < AttachAt && AttachAt != std::string::npos && Has(Carry, "if (!(HammerMoveT >= 0.f && bHammerMoveHand && HammerGripMove.bToRest))")
			&& Has(Done, "HammerMesh->AttachToComponent(GetMesh(), FAttachmentTransformRules::KeepRelativeTransform, Back);") && Has(Done, "HammerMesh->SetRelativeLocationAndRotation(HammerRestRel.GetLocation(), HammerRestRel.GetRotation());"),
			"1.0.49: to his shoulder the hammer stays on his hand's socket (it moves with the hand the IK moves that frame) and goes onto his chest bone only when laid");
		const size_t RestOut = Carry.find("if (HammerMoveT >= 0.f && bHammerMoveHand && HammerGripMove.bToRest) return;"), HandMove = Carry.find("const H::Pose P = H::TurnAboutFist(Core(From), Core(InHand), LGCore::Vec3{ Arm.X, Arm.Y, Arm.Z }, F.Rot, F.Pos);");
		Check(RestOut != std::string::npos && HandMove != std::string::npos && RestOut < HandMove && Has(Carry, "const FTransform InHand = GripOf(HammerMesh->GetComponentTransform());") && Has(Carry, "const FVector Arm = InHand.InverseTransformPosition(Hand.GetLocation());")
			&& Has(Carry, "const FTransform Now(FQuat(P.Rot.X, P.Rot.Y, P.Rot.Z, P.Rot.W), FVector(P.Pos.X, P.Pos.Y, P.Pos.Z));") && Has(Carry, "bHammerRoute = false;"), "1.0.49: to his hand the move is placed by H::TurnAboutFist (checked by numbers below), from the drawn pose to the grip in his fist; to his shoulder the tick leaves it to the move after the animation");
		const size_t StartAt = After.find("const FTransform Start = GripOf(HammerMesh->GetComponentTransform());"), HoldAt = After.find("PlaceHammer();");
		Check(StartAt != std::string::npos && HoldAt != std::string::npos && StartAt < HoldAt && Has(After, "HammerArm = GripOf(HammerMesh->GetComponentTransform()).InverseTransformPosition(Hand.GetLocation());")
			&& Has(After, "const FQuat FromC = Chest.Inverse() * Start.GetRotation(), ToC = Chest.Inverse() * GripOf(HammerRestWorld()).GetRotation();") && Has(After, "HammerRoute = H::PlanChestRoute(ToCore(FromC), ToCore(ToC), Up);") && Has(After, "HammerGripMove.Rise = HammerRoute.Time;")
			&& Has(After, "HammerRouteOff = Chest.UnrotateVector(Start.TransformPosition(HammerArm) - Hand.GetLocation());"), "1.0.49 r4: on the switch frame, after the animation, the start is caught where the hammer is (before it is put in his fist to find the fist's place) and the route planned in his chest's frame");
		Check(Has(After, "const H::Quat Turn = H::ChestTurnAt(HammerRoute, F.Rot);") && Has(After, "const FQuat Rot = Chest * FQuat(Turn.X, Turn.Y, Turn.Z, Turn.W);") && Has(After, "const FVector RestFist = GripOf(HammerRestWorld()).TransformPosition(HammerArm);") && Has(After, "const FVector Fist = FMath::Lerp(Hand.GetLocation() + Chest.RotateVector(HammerRouteOff) * (1.f - F.Rot), RestFist, F.Pos);")
			&& Has(After, "const FTransform Now(Rot, Fist - Rot.RotateVector(HammerArm));") && Has(After, "const FTransform ChestT = GetMesh()->GetSocketTransform(Back);") && Has(Carry, "HammerChestUp = Chest.GetRotation().UnrotateVector(FVector::UpVector);"),
			"1.0.49 r4: each frame the haft turns along the route on this frame's chest, about his fist where the IK has his hand (a cut-off move's fist offset eased away), then slides onto the rest's fist point before it is laid");
		Check(Has(Tether, "if (Hero->HammerMovePommel(Dt, MovePommel)) Line = MovePommel;") && Has(Tether, "Line = -Line;") && Has(Rt, "const H::Quat Q = H::ChestTurnAt(HammerRoute, U * U * (3.f - 2.f * U));") && Has(Rt, "const float U = FMath::Clamp((HammerGripMove.T + FMath::Max(0.f, Dt)) / FMath::Max(HammerGripMove.Rise, 1e-3f), 0.f, 1.f);"),
			"1.0.49 r4: his knuckles are aimed along the haft's line where the route will have it next frame (not the rest's line on a clock of their own: 20 to 40 degrees off for 2 to 4 frames)");
		Check(!Has(Carry, "HammerMoveT = HammerMoveT >= 0.f ? 0.08f : -1.f;"), "1.0.49: no start 40% into the ease (the first-frame jump)");
	}
	// ---- the carry (the hammer between his hand and his shoulder) ----
	{
		const float Dt = 1.f / 30.f;
		Carry K;
		bool R = K.Rests(Dt, false, false, true, false);
		Check(R, "1.0.49: drawn and idle, it rests on his shoulder");
		R = K.Rests(Dt, true, false, true, R);
		Check(!R, "1.0.49: a blow takes it into his hand");
		float T = 0.f;
		while (!R && T < 2.f) { R = K.Rests(Dt, false, false, true, R); T += Dt; }
		Check(R && T >= HoldAfterBlow - 1e-4f && T < HoldAfterBlow + 2.f * Dt, "1.0.49: it stays in his hand 0.5 s after the last blow, then rests");
		// hit mid-fight, in his hand: it stays there through the stagger and the hold goes on after it
		R = K.Rests(Dt, true, false, false, R);
		R = K.Rests(Dt, false, false, true, R);
		bool bUp = false;
		for (int I = 0; I < 13; ++I) { R = K.Rests(Dt, false, true, false, R); bUp |= R; }
		Check(!bUp && !R, "1.0.49: a stagger in the hold keeps it in his hand (no flip into the hit)");
		for (int I = 0; I < 3; ++I) R = K.Rests(Dt, false, false, true, R);
		Check(!R, "1.0.49: the hold runs on after the stagger (no drop to the shoulder the frame he is free)");
		for (int I = 0; I < 20; ++I) R = K.Rests(Dt, false, false, true, R);
		Check(R, "1.0.49: then it rests");
		// hit at rest: it stays on his shoulder
		bool bDown = false;
		for (int I = 0; I < 13; ++I) { R = K.Rests(Dt, false, true, false, R); bDown |= !R; }
		Check(!bDown && R, "1.0.49: a stagger at rest leaves it on his shoulder");
		// a roll, a cast, a guard: in his hand, as before
		Check(!K.Rests(Dt, false, false, false, true), "1.0.49: rolling (not free, not staggered): in his hand");
		// the ease at the grip: from where it was on the switch frame, done at 0.10 s, never a jump
		Check(GripEase == 0.10f && GripEaseAt(0.f) == 0.f && GripEaseAt(GripEase) == 1.f && GripEaseAt(1.f) == 1.f, "1.0.49: the grip's ease: 0 on the frame the slot changes, whole at 0.10 s");
		float Prev = 0.f, MaxStep = 0.f;
		bool bMono = true;
		for (int I = 1; I <= 3; ++I) { const float W = GripEaseAt(I * Dt); bMono &= W >= Prev; MaxStep = std::max(MaxStep, W - Prev); Prev = W; }
		Check(bMono && MaxStep < 0.5f + 1e-4f, "1.0.49: over three frames at 30 fps, no frame takes more than half the way (r1048: 60% and 16 cm up on the first)");
		// GripMove: to his hand the grip eases over GripEase; to his shoulder it stays in his fist until the hand is there
		GripMove ToHand;
		const GripMove::Frame H0 = ToHand.Step(Dt);
		bool bHandDone = false;
		float HandT = 0.f;
		for (int I = 0; I < 10 && !bHandDone; ++I) { bHandDone = ToHand.Step(Dt).bDone; HandT += Dt; }
		Check(H0.Pos == 0.f && H0.Rot == 0.f && !H0.bDone && bHandDone && HandT >= GripEase - 1e-4f && HandT < GripEase + Dt + 1e-4f, "1.0.49: to his hand: where it was on the switch frame, in place 0.10 s later");
		GripMove ToRest;
		ToRest.bToRest = true;
		bool bInFist = true, bRotMono = true;
		float LastRot = 0.f, RestT = 0.f;
		GripMove::Frame RF;
		float LastPos = 0.f;
		bool bPosMono = true;
		for (int I = 0; I < 20; ++I) { RF = ToRest.Step(Dt); if (RF.bDone) break; bInFist &= RF.Rot < 1.f ? RF.Pos == 0.f : true; bPosMono &= RF.Pos >= LastPos; LastPos = RF.Pos; bRotMono &= RF.Rot >= LastRot; LastRot = RF.Rot; RestT += Dt; }
		Check(RestRise == 0.18f && RestSettle == 0.10f && bInFist && bRotMono && bPosMono && RF.bDone && RF.Pos == 1.f && LastPos == 1.f && RestT >= RestRise + RestSettle - 1e-4f && RestT < RestRise + RestSettle + 2.f * Dt + 1e-4f,
			"1.0.49: to his shoulder: held in his fist while it turns to the rest's line (r4: RestRise 0.18 s), then slid onto the rest over 0.10 s and laid the frame after it is there (0.28 to 0.32 s)");
		GripMove Long;
		Long.bToRest = true;
		Long.Rise = 0.33f;
		float LongT = 0.f;
		for (int I = 0; I < 30; ++I) { if (Long.Step(Dt).bDone) break; LongT += Dt; }
		Check(LongT >= 0.33f + RestSettle - 1e-4f && LongT < 0.33f + RestSettle + 2.f * Dt + 1e-4f, "1.0.49 r4: a bigger turn's Rise holds the lay back with it");
		GripMove Hitch;
		Hitch.bToRest = true;
		const GripMove::Frame Hi0 = Hitch.Step(0.2f), Hi1 = Hitch.Step(Dt);
		const float U1 = Dt / RestRise;
		Check(Hi0.Rot == 0.f && !Hi0.bDone && !Hi1.bDone && std::fabs(Hi1.Rot - U1 * U1 * (3.f - 2.f * U1)) < 1e-4f, "1.0.49: to his shoulder the clock starts on the frame after the switch, as the IK's rise does (a 0.2 s switch frame does not count)");
		// The lay against the hand, one line from his idle wrist (0) to the rest's fist point (1). Frame K's tick runs
		// before its animation; the tether sets the IK's want after the switch frame's (K 0) animation, so the weight
		// first rises in frame 1 (Late 0; Late 1 for an anim that reads it a frame later), at 1/RestRise a second, then
		// smoothstepped (LGAnimInstance). Until laid the hammer is on his hand's socket, so it is drawn with this frame's
		// hand, by attachment: what can still go wrong is the lay, the hammer put on the rest before the hand is there.
		// Kinds: 0 this commit; 1 the second cut (on his chest bone, placed at the hand the tick read, last frame's);
		// 2 r1048 and the first cut (eased off on its own over 0.10 s, the IK chasing the hammer as drawn)
		auto Gap = [](const std::vector<float>& Dts, int Late, int Kind, float Time = RestRise)
		{
			GripMove M;
			M.bToRest = true;
			M.Rise = Time;
			float Worst = 0.f, Rise = 0.f, PrevW = 0.f, Target = 0.f, Clock = 0.f;
			for (size_t K = 0; K < Dts.size(); ++K)
			{
				if (K >= size_t(1 + Late)) Rise += Dts[K] / Time;
				const float C = std::min(1.f, Rise), W = C * C * (3.f - 2.f * C);
				const GripMove::Frame F = M.Step(Dts[K]);
				float Hammer = 0.f, Hand = W;
				if (Kind == 0) Hammer = F.bDone ? 1.f : W + (1.f - W) * F.Pos;
				else if (Kind == 1) Hammer = F.bDone ? 1.f : PrevW;
				else { Hand = W * Target; Hammer = GripEaseAt(Clock); Target = Hammer; Clock += Dts[K]; }
				Worst = std::max(Worst, std::fabs(Hammer - Hand));
				PrevW = W;
			}
			return Worst;
		};
		auto Frames = [](float First, float Fps) { std::vector<float> V(1, First); V.resize(40, 1.f / Fps); return V; };
		std::vector<float> Late30 = Frames(1.f / 30.f, 30.f);
		Late30[3] = 0.2f; // a hitch mid-move
		float New = 0.f;
		for (int Late = 0; Late <= 1; ++Late)
			for (const std::vector<float>& Dts : { Frames(1.f / 30.f, 30.f), Frames(1.f / 60.f, 60.f), Frames(0.2f, 30.f), Frames(0.13f, 60.f), Late30 })
				for (float Time : { RestRise, 0.33f })
					New = std::max(New, Gap(Dts, Late, 0, Time));
		// the lay against a hand the IK leaves G short of the rest's fist point (its residual gap): the haft slides off his
		// fist onto the rest over RestSettle, so laying it moves little and no frame of the slide moves it much
		float LayJump = 0.f, SlideStep = 0.f;
		{
			const float G = 0.05f;
			for (float Fps : { 30.f, 60.f })
				for (int Late = 0; Late <= 1; ++Late)
					for (float Time : { RestRise, 0.33f })
					{
						GripMove M;
						M.bToRest = true;
						M.Rise = Time;
						float Rise = 0.f, PrevOff = 0.f;
						for (int Fr = 0; Fr < 60; ++Fr)
						{
							const float Step = 1.f / Fps;
							if (Fr >= 1 + Late) Rise += Step / Time;
							const float C = std::min(1.f, Rise), W = C * C * (3.f - 2.f * C), HandAt = W * (1.f - G);
							const GripMove::Frame F = M.Step(Step);
							const float Off = (F.bDone ? 1.f : HandAt + (1.f - HandAt) * F.Pos) - HandAt;
							if (Fr > 0) { const float D = std::fabs(Off - PrevOff) / G; if (F.bDone) LayJump = std::max(LayJump, D); else SlideStep = std::max(SlideStep, D); }
							PrevOff = Off;
							if (F.bDone) break;
						}
					}
		}
		std::printf("  the lay against an IK left short of the rest: the haft's last jump %.0f%% of the gap, its largest slide step %.0f%%\n", 100.f * LayJump, 100.f * SlideStep);
		Check(LayJump < 0.01f && SlideStep < 0.5f, "1.0.49 r4: the IK's last gap is slid off over 0.10 s, not dropped at the lay (r3 dropped all of it in one frame)");
		const float Second30 = Gap(Frames(1.f / 30.f, 30.f), 0, 1), First30 = Gap(Frames(1.f / 30.f, 30.f), 1, 2);
		std::printf("  hand to shoulder, haft off his fist (share of the way): now %.0f%% (30 and 60 fps, a 0.2 s switch frame, a hitch mid-move); the second cut %.0f%% at 30, the first %.0f%%\n", 100.f * New, 100.f * Second30, 100.f * First30);
		// TurnAboutFist by numbers: his fist's point goes straight from one end to the other, the grip bone swings round it
		auto Axis = [](double X, double Y, double Z, double Deg) { const double N = std::sqrt(X * X + Y * Y + Z * Z), A = Deg * 3.14159265358979 / 360.0; return Quat{ X / N * std::sin(A), Y / N * std::sin(A), Z / N * std::sin(A), std::cos(A) }; };
		auto Add = [](const LGCore::Vec3& A, const LGCore::Vec3& B) { return LGCore::Vec3{ A.X + B.X, A.Y + B.Y, A.Z + B.Z }; };
		auto Dist = [](const LGCore::Vec3& A, const LGCore::Vec3& B) { return std::sqrt((A.X - B.X) * (A.X - B.X) + (A.Y - B.Y) * (A.Y - B.Y) + (A.Z - B.Z) * (A.Z - B.Z)); };
		auto Angle = [](const Quat& A, const Quat& B) { const double D = std::fabs(A.X * B.X + A.Y * B.Y + A.Z * B.Z + A.W * B.W); return 2.0 * std::acos(std::min(1.0, D)) * 180.0 / 3.14159265358979; };
		const LGCore::Vec3 Arm{ 0.0, 41.0, 0.0 }; // his fist, 38 cm x his scale up the grip bone's +Y
		Pose InHandP;
		InHandP.Rot = Axis(0.3, 1.0, 0.2, 20.0);
		const LGCore::Vec3 InArm = Rotate(InHandP.Rot, Arm);
		InHandP.Pos = LGCore::Vec3{ -InArm.X, -InArm.Y, -InArm.Z }; // the fist on his hand's origin
		Pose RestP;
		RestP.Rot = Axis(1.0, -0.4, 0.5, 110.0);
		const LGCore::Vec3 RestArm = Rotate(RestP.Rot, Arm);
		RestP.Pos = LGCore::Vec3{ 2.0 - RestArm.X, -1.5 - RestArm.Y, 1.0 - RestArm.Z }; // the rest's fist point, 2.7 cm off
		bool bFistLine = true, bEnds = true;
		for (int I = 0; I <= 10; ++I)
			for (int J = 0; J <= 10; ++J)
			{
				const double RT = I / 10.0, PT = J / 10.0;
				const Pose N = TurnAboutFist(InHandP, RestP, Arm, RT, PT);
				const LGCore::Vec3 F0 = Add(InHandP.Pos, InArm), F1 = Add(RestP.Pos, RestArm), Want{ F0.X + (F1.X - F0.X) * PT, F0.Y + (F1.Y - F0.Y) * PT, F0.Z + (F1.Z - F0.Z) * PT };
				bFistLine &= Dist(Add(N.Pos, Rotate(N.Rot, Arm)), Want) < 1e-6;
			}
		const Pose N0 = TurnAboutFist(InHandP, RestP, Arm, 0.0, 0.0), N1 = TurnAboutFist(InHandP, RestP, Arm, 1.0, 1.0), Mid = TurnAboutFist(InHandP, RestP, Arm, 0.5, 0.0);
		bEnds = Dist(N0.Pos, InHandP.Pos) < 1e-6 && Angle(N0.Rot, InHandP.Rot) < 1e-4 && Dist(N1.Pos, RestP.Pos) < 1e-6 && Angle(N1.Rot, RestP.Rot) < 1e-4;
		// known values (Unreal's FQuat): Z90 turns X to Y; a slerp to -q (the same turn, the other hemisphere) goes the short way
		const Quat Z90 = Axis(0.0, 0.0, 1.0, 90.0), NegZ90{ -Z90.X, -Z90.Y, -Z90.Z, -Z90.W };
		const LGCore::Vec3 XTurned = Rotate(Z90, LGCore::Vec3{ 1.0, 0.0, 0.0 }), XHalf = Rotate(Slerp(Quat{}, NegZ90, 0.5), LGCore::Vec3{ 1.0, 0.0, 0.0 });
		const Pose Flip = TurnAboutFist(InHandP, Pose{ Quat{ -RestP.Rot.X, -RestP.Rot.Y, -RestP.Rot.Z, -RestP.Rot.W }, RestP.Pos }, Arm, 0.5, 0.5), Same = TurnAboutFist(InHandP, RestP, Arm, 0.5, 0.5);
		Check(Dist(XTurned, LGCore::Vec3{ 0.0, 1.0, 0.0 }) < 1e-9 && Dist(XHalf, LGCore::Vec3{ std::sqrt(0.5), std::sqrt(0.5), 0.0 }) < 1e-9 && Angle(Flip.Rot, Same.Rot) < 1e-6 && Dist(Flip.Pos, Same.Pos) < 1e-6, "1.0.49: Rotate and Slerp are Unreal's by known values: Z90 turns X to Y, and a turn to -q goes the short way like to q");
		Check(bFistLine && bEnds && Dist(Mid.Pos, InHandP.Pos) > 10.0, "1.0.49: TurnAboutFist: his fist's point on the haft goes straight between the ends at any turn (the grip bone swings round it), and the ends are the poses");
		// ---- r4: the turn to his shoulder in his CHEST's frame (hammer49f whirled the head down behind his back: D 749-753,
		// F 969-973, B 645-648). The model: his chest at its reference pose, the component's axes (the mesh faces +Y, his
		// right is -X, up +Z); the grip's turn as a basis (MakeFromYZ: Y the pommel's end, the head at -Y)
		auto FromYZ = [](LGCore::Vec3 Y, LGCore::Vec3 Z)
		{
			auto U = [](LGCore::Vec3 V) { const double N = std::sqrt(V.X * V.X + V.Y * V.Y + V.Z * V.Z); return LGCore::Vec3{ V.X / N, V.Y / N, V.Z / N }; };
			auto X3 = [](LGCore::Vec3 A, LGCore::Vec3 B) { return LGCore::Vec3{ A.Y * B.Z - A.Z * B.Y, A.Z * B.X - A.X * B.Z, A.X * B.Y - A.Y * B.X }; };
			const LGCore::Vec3 NY = U(Y), NX = U(X3(NY, U(Z))), NZ = X3(NX, NY);
			// (a rotation matrix's columns to a quaternion)
			const double M00 = NX.X, M11 = NY.Y, M22 = NZ.Z, Tr = M00 + M11 + M22;
			Quat Q;
			if (Tr > 0.0) { const double S = 0.5 / std::sqrt(Tr + 1.0); Q = Quat{ (NY.Z - NZ.Y) * S, (NZ.X - NX.Z) * S, (NX.Y - NY.X) * S, 0.25 / S }; }
			else if (M00 > M11 && M00 > M22) { const double S = 2.0 * std::sqrt(1.0 + M00 - M11 - M22); Q = Quat{ 0.25 * S, (NY.X + NX.Y) / S, (NZ.X + NX.Z) / S, (NY.Z - NZ.Y) / S }; }
			else if (M11 > M22) { const double S = 2.0 * std::sqrt(1.0 + M11 - M00 - M22); Q = Quat{ (NY.X + NX.Y) / S, 0.25 * S, (NZ.Y + NY.Z) / S, (NZ.X - NX.Z) / S }; }
			else { const double S = 2.0 * std::sqrt(1.0 + M22 - M00 - M11); Q = Quat{ (NZ.X + NX.Z) / S, (NZ.Y + NY.Z) / S, 0.25 * S, (NX.Y - NY.X) / S }; }
			return Q;
		};
		auto Deg = [](double Rad) { return Rad * 180.0 / 3.14159265358979; };
		const LGCore::Vec3 Up{ 0.0, 0.0, 1.0 };
		const double Tilt = 10.0 * 3.14159265358979 / 180.0; // lg.HammerRestTilt
		const Quat RestC = FromYZ(LGCore::Vec3{ 0.45, std::cos(Tilt), -std::sin(Tilt) }, Up);
		const LGCore::Vec3 RestHead = Rotate(RestC, HaftHead());
		Check(Dist(Rotate(RestC, LGCore::Vec3{ 0.0, 1.0, 0.0 }), LGCore::Vec3{ -RestHead.X, -RestHead.Y, -RestHead.Z }) < 1e-9 && RestHead.Z > 0.15 && RestHead.Z < 0.17 && RestHead.Y < -0.8 && RestHead.X < 0.0,
			"1.0.49 r4: the model's rest: the head behind his right shoulder, 9 degrees over level (the grip bone's +Y to the pommel)");
		// one move: its route, then every 30 fps frame as GripMove times it
		// (bLeftFalls: the angle to the rest falls every frame once the haft is within half a turn of the rest's line along
		// its route; on the short arc that is every frame, over the top it first rises by Rise while the head comes up)
		struct Walk { ChestRoute R; double MaxStep = 0, LowHead = 2, FirstStep = 0, Rise = 0; bool bEnds = false, bLeftFalls = true, bOnCircle = true; int Frames = 0; };
		auto RunTo = [&](const Quat& From, const Quat& RestC, const LGCore::Vec3& Up, float Fps)
		{
			Walk W;
			W.R = PlanChestRoute(From, RestC, Up);
			GripMove M;
			M.bToRest = true;
			M.Rise = W.R.Time;
			Quat Last = From;
			double LeftWas = 1e9;
			bool bPast = false;
			const LGCore::Vec3 A = W.R.Haft, B = Rotate(RestC, HaftHead());
			const LGCore::Vec3 Normal{ A.Y * B.Z - A.Z * B.Y, A.Z * B.X - A.X * B.Z, A.X * B.Y - A.Y * B.X };
			const double NN = std::sqrt(Normal.X * Normal.X + Normal.Y * Normal.Y + Normal.Z * Normal.Z);
			for (int Fr = 0; Fr < 200; ++Fr)
			{
				const GripMove::Frame F = M.Step(1.f / Fps);
				const Quat Q = F.bDone ? RestC : ChestTurnAt(W.R, F.Rot);
				const double Step = Angle(Q, Last), Left = Angle(Q, RestC);
				if (Fr == 0) W.FirstStep = Step;
				W.MaxStep = std::max(W.MaxStep, Step);
				W.LowHead = std::min(W.LowHead, HeadHeight(Q, Up));
				// (past the top: from the second frame within half a turn, the first may still sit higher than the last before)
				if ((1.0 - F.Rot) * std::fabs(W.R.Swing) < 3.14159265358979) { if (bPast) W.bLeftFalls &= Left <= LeftWas + 1e-4; bPast = true; }
				else if (Fr > 0) W.Rise = std::max(W.Rise, Left - LeftWas);
				const LGCore::Vec3 D = Rotate(Q, HaftHead());
				if (NN > 1e-6) W.bOnCircle &= std::fabs((D.X * Normal.X + D.Y * Normal.Y + D.Z * Normal.Z) / NN) < 1e-6;
				LeftWas = Left;
				Last = Q;
				++W.Frames;
				if (F.bDone) break;
			}
			W.bEnds = Angle(ChestTurnAt(W.R, 0.0), From) < 1e-4 && Angle(ChestTurnAt(W.R, 1.0), RestC) < 1e-4;
			return W;
		};
		auto Run = [&](const Quat& From, float Fps) { return RunTo(From, RestC, Up, Fps); };
		// the poses he moves from, as logged in hammer49g (r4, lantern_line, the HammerRest plan lines: the grip's turn in his
		// chest bone's frame at the switch, the rest's, his chest's up): standing (idle), running (590 cm/s, a hit during
		// the move), after a blow (0.5 s after HM3's recovery: the lowest head of 17), after a hit (12 frames after one)
		auto Norm = [](Quat Q) { const double N = std::sqrt(Q.X * Q.X + Q.Y * Q.Y + Q.Z * Q.Z + Q.W * Q.W); return Quat{ Q.X / N, Q.Y / N, Q.Z / N, Q.W / N }; };
		const Quat RestLog = Norm(Quat{ -0.2659, 0.6799, -0.0349, 0.6826 });
		const double UpN = std::sqrt(0.984 * 0.984 + 0.176 * 0.176);
		const LGCore::Vec3 UpLog{ 0.984 / UpN, 0.176 / UpN, 0.0 };
		Check(std::fabs(HeadHeight(RestLog, UpLog) - HeadHeight(RestC, Up)) < 2e-3, "1.0.49 r4: the game's rest (logged in his chest's frame) is the model's: the head 9 degrees over level");
		struct Named { const char* Name; Quat From; };
		const Named Poses[] = { { "standing", { -0.8678, 0.1327, 0.0230, 0.4783 } }, { "running", { -0.3090, 0.8222, -0.4764, -0.0400 } }, { "after a blow (crouched)", { -0.7222, 0.0995, 0.0404, 0.6833 } }, { "after a hit", { -0.7396, 0.3167, 0.0200, 0.5935 } } };
		for (const Named& P : Poses)
		{
			const Quat From = Norm(P.From);
			const double HeadFrom = HeadHeight(From, UpLog), HeadRest = HeadHeight(RestLog, UpLog);
			const Walk W30 = RunTo(From, RestLog, UpLog, 30.f), W60 = RunTo(From, RestLog, UpLog, 60.f);
			// and 20 even steps of the blend
			bool bAbove = true, bFalls = true;
			double LeftWas = 1e9;
			for (int I = 0; I <= 20; ++I)
			{
				const Quat Q = ChestTurnAt(W30.R, I / 20.0);
				const double Left = Angle(Q, RestLog);
				bAbove &= HeadHeight(Q, UpLog) > 0.0;
				bFalls &= Left <= LeftWas + 1e-4;
				LeftWas = Left;
			}
			std::printf("  to his shoulder, %s: head %.2f to %.2f, swing %.0f deg%s, twist %.0f, %.2f s; lowest head %.2f, largest step %.1f deg at 30 fps (%d frames), %.1f at 60\n", P.Name, HeadFrom, HeadRest, Deg(W30.R.Swing), W30.R.bOver ? " (over the top)" : "", Deg(W30.R.Twist), W30.R.Time, W30.LowHead, W30.MaxStep, W30.Frames, W60.MaxStep);
			Check(HeadFrom > 0.0 && !W30.R.bOver && W30.bEnds && W30.FirstStep < 1e-4 && W30.bOnCircle && W30.LowHead > 0.0 && W60.LowHead > 0.0 && bAbove && bFalls && W30.bLeftFalls && W60.bLeftFalls && W30.Rise < 1e-4 && W30.MaxStep <= 30.0 && W60.MaxStep <= 15.0 && W30.R.Time >= RestRise && W30.R.Time <= 0.20f && W30.Frames >= 9,
				std::string("1.0.49 r4: ") + P.Name + ": the short arc, from where it was; the head above his fist at every frame and every 20th of the blend, the angle to the rest falling at each, no 30 fps frame over 30 degrees (60 fps: 15), at least RestRise");
		}
		// every start: 36 headings x 13 pitches x 8 rolls
		int Starts = 0, Over = 0, Bad = 0, NotFalling = 0, ShortNotFalling = 0;
		double Worst = 0, Slowest = 0, WorstFall = 0;
		for (int Az = 0; Az < 36; ++Az)
			for (int El = -6; El <= 6; ++El)
				for (int Ro = 0; Ro < 8; ++Ro)
				{
					const double Ya = Az * 10.0 * 3.14159265358979 / 180.0, Pi = El * 13.0 * 3.14159265358979 / 180.0, Rr = Ro * 45.0 * 3.14159265358979 / 180.0;
					const LGCore::Vec3 Head{ std::cos(Pi) * std::sin(Ya), std::cos(Pi) * std::cos(Ya), std::sin(Pi) };
					const Quat Base = FromYZ(LGCore::Vec3{ -Head.X, -Head.Y, -Head.Z }, std::fabs(Head.Z) > 0.95 ? LGCore::Vec3{ 1.0, 0.0, 0.0 } : Up);
					const Quat From = Mul(AxisAngle(Head, Rr), Base);
					const Walk W = Run(From, 30.f);
					const double HeadFrom = HeadHeight(From, Up), HeadRest = HeadHeight(RestC, Up);
					++Starts;
					Over += W.R.bOver ? 1 : 0;
					NotFalling += W.Rise > 1e-4 ? 1 : 0;
					ShortNotFalling += W.bLeftFalls ? 0 : 1;
					WorstFall = std::max(WorstFall, W.Rise);
					Bad += (!W.bEnds || W.FirstStep > 1e-4 || !W.bOnCircle || W.LowHead < std::min(HeadFrom, HeadRest) - 2e-3 || (HeadFrom > 0.0 && W.LowHead <= 0.0) || W.MaxStep > 30.0) ? 1 : 0;
					Worst = std::max(Worst, W.MaxStep);
					Slowest = std::max(Slowest, double(W.R.Time));
				}
		std::printf("  to his shoulder from %d starts: %d over the top; largest 30 fps step %.1f deg; longest move %.2f s; the angle to the rest rising in %d (all over the top, by at most %.0f deg while the head comes up), after that in %d\n", Starts, Over, Worst, Slowest, NotFalling, WorstFall, ShortNotFalling);
		Check(Bad == 0 && Worst <= 30.0 && ShortNotFalling == 0, "1.0.49 r4: from any start the haft keeps one great circle and its head never below where it started or the rest, starts where it was, the angle to the rest falls every frame once the head is up, and no 30 fps frame turns it over 30 degrees");
		// a 1 to 3 that cuts off a 3 to 1 halfway: the route starts from where the hammer was drawn (its first frame 0 degrees)
		const Quat Cut = Slerp(RestC, FromYZ(LGCore::Vec3{ 0.15, -0.98, 0.05 }, Up), 0.4);
		const Walk WC = Run(Cut, 30.f);
		Check(WC.FirstStep < 1e-4 && WC.bEnds && WC.MaxStep <= 30.0, "1.0.49 r4: a 1 to 3 that cuts off a 3 to 1 starts where it was drawn and keeps the 30 degree bar");
		Check(New < 0.02f && Second30 > 0.15f && First30 > 0.25f, "1.0.49: hand to shoulder, the hammer is laid on the rest only once his hand is there (30 and 60 fps, the IK read on the next frame or one later, a long switch frame, a hitch); on his chest bone at last frame's hand it trailed by a fifth or more, chased by the IK by a quarter");
	}
	// ---- the data ----
	{
		WeaponData W;
		std::string Err;
		const std::string Json = Read(Root + "/LastGod/Content/Data/Weapons.json");
		Check(ParseWeapons(Json, W, &Err), "Weapons.json reads: " + Err);
		Check(W.Mesh == "/Game/Characters/V06/Hollow/SKM_Hollow" && W.Slot == "M04_Hammer_skin04", "the hammer is Veyr's own (his body's hammer section)");
		Check(W.Scale > 0.3f && W.Scale < 0.45f && W.Socket == "hand_r", "scaled down to Arin, in his right hand (his 307 cm hammer about 1.2 m)");
		Check(W.Offset[1] < -20.f && W.Offset[1] > -60.f, "the grip moved toward the pommel, the bone's +Y end (Veyr's grip bone is mid-haft; +38 put his fist under the head: run f9)");
		Check(!W.Skins.empty() && W.Skins[0].Material.find("MI_BossIron_Veyr") != std::string::npos, "the default skin is Veyr's forged iron");
		Check(!W.Skins.empty() && W.Skins[0].Id == "warden" && !W.Skins[0].bPaid && W.FindSkin("nope") == &W.Skins[0], "a skin slot: the default first (unknown ids fall back to it), none paid yet");
		WeaponData Bad;
		Check(!ParseWeapons("{\"hammer\":{\"mesh\":\"x\"}}", Bad, &Err) && !ParseWeapons("not json", Bad) && !ParseWeapons("{}", Bad), "a broken file is refused");
		Check(ParseWeapons("{\"hammer\":{\"mesh\":\"m\",\"slot\":\"s\",\"socket\":\"hand_r\",\"skins\":[{\"id\":\"a\"},{\"id\":\"gold\",\"material\":\"/Game/X\",\"paid\":true}]}}", Bad) && Bad.FindSkin("gold") && Bad.FindSkin("gold")->bPaid, "a paid skin can be added by data alone");
		Check(!Has(Json, "Para" "gon") && !Has(Json, "Sevarog"), "no other game named in the data");
	}
	// ---- the wiring ----
	{
		const std::string Src = Root + "/LastGod/Source/LastGod";
		const std::string Rt = Read(Src + "/Private/LGHammerRuntime.cpp"), Enemy = Read(Src + "/Private/LGEnemy.cpp"), Save = Read(Src + "/Public/LGSave.h");
		const std::string Foes = Read(Src + "/Private/LGFoes.cpp"), Mode = Read(Src + "/Private/LGGameMode.cpp"), Touch = Read(Src + "/Private/LGTouch.cpp");
		Check(Has(Enemy, "Amount = FinisherFloor(Amount);") && Has(Foes, "FinisherFloor(Health->GetMaxHealth() * LGCore::VeyrFight::PyreBindShare)") && Has(Rt, "H::ClampToFloor("), "the floor on every blow and on Pyre Bind");
		Check(Has(Rt, "HammerFinisher.Start(") && Has(Rt, "IsAutomated()"), "the finisher starts from Veyr's tick, auto-passed on a bot's run");
		Check(Has(Rt, "GrantHammer(") && Has(Save, "bHammer") && Has(Save, "HammerSkin"), "the save keeps the hammer and its skin");
		Check(Has(Mode, "bHammer = true"), "a chapter after Veyr has the hammer however it was opened");
		Check(Has(Touch, "FinisherTouch("), "the touch screen feeds the finisher's prompts");
		Check(Has(Rt, "LG::ShowSlots(") && Has(Rt, "Weapons.json"), "the hammer drawn from Veyr's body, by Weapons.json");
		const std::string Arin = Read(Src + "/Private/LGCharacter.cpp");
		Check(Has(Arin, "SetTethersVisible(bTethersUnlocked && !bHammerOut)") && Has(Rt, "SetTethersVisible(!bHammerOut && bTethersUnlocked)"), "the chains and their blades hidden while the hammer is out");
		Check(Has(Arin, "HammerYieldsTo(") && Has(Rt, "TEXT(\"IA_Pull\"), TEXT(\"IA_Use\"), TEXT(\"IA_Tether\")"), "a chain move puts the hammer away first: no chain is thrown unseen");
		Check(Has(Rt, "lg.QAVeyrHealth\"), 0.f") && Has(Rt, "lg.QAFinisherAuto\"), 0.5f") && Has(Rt, "QAMode->IsAutomated()"), "the QA switches are off by default and act only in a bot's or bench's run");
		const std::string Bench = Read(Src + "/Private/LGBenchmark.cpp");
		Check(Has(Bench, "FindConsoleVariable(TEXT(\"lg.QAVeyrHealth\"))") && Has(Bench, "!(bQAVeyr && E->GetKind() == ELGFoeKind::Veyr)"), "a bench's keep-alive leaves a QA-held Veyr low, so a run on a phone reaches his finisher");
		Check(!Has(Rt, "bNoSkeletonUpdate = true") && Has(Rt, "SetForceRefPose(true)"), "the hammer's body keeps its skinning data live (bot run hm2's Metal crash)");
		const std::string Guard = Read(Src + "/Private/LGCameraGuard.cpp");
		Check(Has(Rt, "ComponentTags.Add(TEXT(\"LGProp\"))") && Has(Guard, "ComponentHasTag(TEXT(\"LGProp\"))"), "the camera never takes the hammer's skeleton for Arin's body or head");
		Check(Has(Rt, "SetUsingAbsoluteScale(true)") && Has(Rt, "void ALGCharacter::PlaceHammer()") && Has(Rt, "AlwaysTickPoseAndRefreshBones"), "the hammer drawn at its own scale in the hundredth-scaled hand, its pose always refreshed (bot runs hmk, hmp)");
	}
	// ---- v2 wiring ----
	{
		const std::string Src = Root + "/LastGod/Source/LastGod";
		const std::string Rt = Read(Src + "/Private/LGHammerRuntime.cpp"), Enemy = Read(Src + "/Private/LGEnemy.cpp"), Chap = Read(Src + "/Private/LGChapter.cpp");
		const std::string Hud = Read(Src + "/Private/LGHUD.cpp"), Bot = Read(Src + "/Private/LGChapterBot.cpp"), Cam = Read(Src + "/Private/LGCameraRig.cpp");
		Check(Has(Bot, "|| (A->GetFinisherFoe() && A->GetFinisherFoe()->InFinisher())) StuckFor = 0.f;"), "a bot standing in the finisher is not stuck (its hop lifted him off the scene's mark)");
		Check(Has(Rt, "FApp::GetDeltaTime()") && Has(Rt, "HammerFinisher.Tick(Real)"), "the finisher counts real seconds (its windows do not stretch with its own slow motion)");
		Check(Has(Rt, "SetGlobalTimeDilation(Veyr, Scale)") && Has(Rt, "SetGlobalTimeDilation(Veyr, 1.f)") && Has(Rt, "FinisherTime(this, HammerFinisher.TimeScale())"), "slow motion under the prompts, and time put back whenever it ends (won, missed, aborted)");
		Check(Has(Rt, "SetFinisherShot(HammerFinisher.Shot())") && Has(Cam, "FinisherShot == 1") && Has(Cam, "FinisherShot == 2"), "the lens: the close two-shot, then the wide kill shot");
		Check(Has(Rt, "Stop->Freeze(A, this, H::KillHitStop)") && Has(Rt, "Stop->Freeze(A, this, H::StepHitStop)") && Has(Rt, "TEXT(\"crack\")") && Has(Rt, "HammerSting("), "the kill: a long hit-stop, the ground cracking, the sting; a stop on each step");
		{
			const std::string V3Rt = Read(Src + "/Private/LGHammerV3Runtime.cpp"), Shove = "ApplyDamage(H::ShoveDamage(A->GetHealth()->GetHealth(), A->GetHealth()->GetMaxHealth()))";
			Check(Has(Rt, Shove) && Has(V3Rt, Shove) && !Has(Rt, "GetMaxHealth() * H::ShoveHealthShare") && !Has(V3Rt, "GetMaxHealth() * H::ShoveHealthShare"), "a miss costs a share of Arin's health, never his last (v2 and v3)");
			// (corpse watch, Veyr by HMS: ROSE 1.01 m -> 3.53 m at +0.28 s, down again at +0.8 s): the v3 finisher's killing
			// hit marks the body as dying in the finisher's held pose, and Die keeps it lying and frozen there (never the
			// held clip stopped and his standing pose shown)
			{
				const size_t On = V3Rt.find("bDiesInFinisherPose = true;"), Kill = V3Rt.find("ReceiveHit(Hit);", On == std::string::npos ? 0 : On), Off = V3Rt.find("bDiesInFinisherPose = false;");
				Check(On != std::string::npos && Kill != std::string::npos && Off != std::string::npos && On < Kill && Kill < Off, "the v3 kill: the finisher's pose flag set around its killing hit only");
				const size_t Die = Enemy.find("void ALGEnemy::Die(");
				const size_t Lying = Enemy.find("if (bFinisherPose) bCorpseLying = true;", Die), Flag = Enemy.find("const bool bFinisherPose = bFix2 && bDiesInFinisherPose;", Die);
				const size_t Stop = Enemy.find("if (!bCorpseLying && !bToppleNow) StopAnimMontage();", Die), Freeze = Enemy.find("if (bFix2 && (!IsBoss() || bLieBack || bFinisherPose || bPosedLow))", Die);
				Check(Die != std::string::npos && Flag != std::string::npos && Lying != std::string::npos && Stop != std::string::npos && Flag < Lying && Lying < Stop, "Die: a finisher kill is a lying body before the montage is stopped (the held pose stays)");
				Check(Freeze != std::string::npos && Freeze > Stop, "Die: a boss killed in the finisher's pose is frozen there at once, as a non-boss lying body is");
			}
		}
		Check(Has(Rt, "A->StartHammerCard()") && Has(Hud, "The Warden's Hammer") && Has(Rt, "HammerLessonLeft = LessonSeconds") && Has(Rt, "TouchHighlight("), "the title card, then the lesson (the button lit until a slam lands)");
		Check(Has(Hud, "FinisherView(Input, Action, Line, Left, Fill, Anchor)") && Has(Hud, "ProjectWorldLocationToWidgetPosition("), "the prompt stands over the clash, with the hand's word and the beat's");
		Check(Has(Enemy, "if (ShellTakes(Hit, ShellK)) return 0.f;") && Has(Enemy, "float Amount = Hit.Damage * ShellK;"), "the shell answers every blow before it lands");
		Check(Has(Rt, "Blades glance off \u2014 use the HAMMER") && Has(Rt, "MI_BossIce") && Has(Rt, "if (!FinisherOn()) return;"), "the glance hint, the ice look, and no shell without the hammer");
		Check(Has(Chap, "TEXT(\"shell\")") && Has(Chap, "E->MakeShelled()"), "a chapter's spawn makes a Rimeshell by \"shell\": true");
		Check(Has(Bot, "Foe->IsShelled() && A->HasHammer() && !A->IsHammerOut()"), "the bot takes the hammer out against a shell");
		const std::string Audio = Read(Root + "/LastGod/Content/Data/Audio.json");
		Check(Has(Audio, "\"hammer.whoosh\"") && Has(Audio, "\"hammer.impact\"") && Has(Audio, "\"hammer.slam\"") && Has(Audio, "\"shell.glance\"") && Has(Rt, "TEXT(\"hammer.whoosh\")") && Has(Rt, "TEXT(\"hammer.impact\")"), "the hammer's own whoosh and impact, the shell's ring and crack");
		Check(!Has(Rt, "TEXT(\"hit.metal\")") && !Has(Rt, "TEXT(\"ui.prompt\")"), "no sound event the audio table does not have (v1's finisher beats were silent)");
		Check(Has(Rt, "A->SetFinisherFoe(nullptr);\n\t\tA->StartHammerCard();") && Has(Rt, "Held->GetFinisherFoe() == this) Held->SetFinisherFoe(nullptr)"), "the kill lets go of Arin: after it the hammer swings and is put away (bot run hv2f)");
		Check(Has(Rt, "for (ALGBreakable* U : Struck2) U->Break(At);"), "the hammer breaks pots, crates and tithe lanterns as the chains do");
		Check(Has(Bot, "A->IsHammerOut() && Cool <= 0.f) { Tap(A, TEXT(\"IA_Swap\"))"), "the bot puts the hammer away before it touches the shrine or a chest");
	}
	// ---- v3: paired clips, scene time, accents only (lg.HammerFinisherV3) ----
	{
		Finisher F;
		F.bV3 = true;
		float MinScale = 1.f, SlowRun = 0.f;
		Check(F.Start(false) == EEvent::Started && F.Phase == EPhase::Catch, "v3: starts at the catch");
		Cue3 C = CueV3(F);
		Check(Same(C.Arin, "FinA_Catch") && Same(C.Veyr, "FinV_Catch") && !C.bLoop && C.Shot == EShot3::Catch, "v3 catch: both bodies' catch clips, the close two-shot");
		Check(F.TimeScale() == 1.f, "v3: the slam falls in real time");
		Check(Run3(F, 2.f, &MinScale, &SlowRun) == EEvent::Caught && F.T >= V3CatchAt - 0.001f, "v3: the haft caught at 0.5 s");
		Check(F.TimeScale() == 1.f, "v3: no slow motion on the catch");
		Check(Run3(F, 3.f, &MinScale, &SlowRun) == EEvent::PromptShown && F.Current() == EPrompt::Mash, "v3: then RESIST");
		C = CueV3(F);
		Check(C.bLoop && Same(C.Arin, "FinA_StrL") && Same(C.Veyr, "FinV_StrL") && C.Shot == EShot3::Struggle && F.TimeScale() == 1.f, "v3 RESIST waits on the low strain loop, time whole (the bodies keep moving)");
		F.Press(); F.Press();
		Check(StruggleLevel(F) == 1 && Same(CueV3(F).Arin, "FinA_StrM"), "v3: two taps raise him a level");
		F.Press(); F.Press();
		Check(StruggleLevel(F) == 2 && Same(CueV3(F).Veyr, "FinV_StrH"), "v3: four taps: the haft driven high");
		F.Press();
		Check(F.Press() == EEvent::StepPassed && F.Phase == EPhase::Beat && F.BeatLen() == V3RiseSeconds, "v3: RESIST passed, the rise");
		Check(CueV3(F).bLoop && Same(CueV3(F).Arin, "FinA_StrH"), "v3: the rise keeps them straining high");
		Check(Run3(F, 2.f) == EEvent::PromptShown && F.Current() == EPrompt::Swipe && Same(CueV3(F).Arin, "FinA_StrH") && CueV3(F).bLoop, "v3 TWIST waits on the high strain loop");
		Check(F.Swipe() == EEvent::StepPassed && F.Phase == EPhase::Beat && F.BeatLen() == V3TwistSeconds, "v3: the swipe wrenches");
		C = CueV3(F);
		Check(Same(C.Arin, "FinA_Twist") && Same(C.Veyr, "FinV_Twist") && !C.bLoop && C.Shot == EShot3::Twist, "v3: the twist clips, the orbit");
		Check(Run3(F, 2.f) == EEvent::PromptShown && F.Current() == EPrompt::Hold, "v3: then RIP");
		C = CueV3(F);
		Check(Same(C.Arin, "FinA_Tug") && Same(C.Veyr, "FinV_Tug") && C.bLoop && !F.HammerWithArin(), "v3 RIP waits on the tug-of-war loop; the hammer still his");
		F.Press();
		Check(Run3(F, HoldNeed + 0.2f) == EEvent::StepPassed && F.Phase == EPhase::Spin, "v3: held, the rip");
		Check(Same(CueV3(F).Arin, "FinA_Rip") && Same(CueV3(F).Veyr, "FinV_Rip") && CueV3(F).Shot == EShot3::Rip && !F.HammerWithArin(), "v3: the rip clips; not yet his");
		Check(V3VeyrBack(F) == 0.f, "v3: Veyr has not moved before the yank");
		Check(Run3(F, 1.f) == EEvent::Spun && F.HammerWithArin(), "v3: the swap frame: the hammer is Arin's");
		const float Back0 = V3VeyrBack(F);
		Check(F.Press() == EEvent::None && F.Phase == EPhase::Spin, "v3: a tap before STRIKE is asked costs nothing");
		Check(Run3(F, 2.f) == EEvent::PromptShown && F.Phase == EPhase::Spin && F.bTapOpen && F.PromptUp() && F.Current() == EPrompt::Tap && std::fabs(F.T - V3TapAt) < 0.04f, "v3: STRIKE is asked inside the rip, right after the swap, while he stumbles");
		C = CueV3(F);
		Check(Same(C.Arin, "FinA_Rip") && Same(C.Veyr, "FinV_Rip") && !C.bLoop && F.HammerWithArin() && F.Left() > 0.95f && F.TimeScale() == 1.f, "v3 STRIKE: no waiting pose, the rip's own clips run on under the prompt");
		Check(V3TapWindow >= 1.f && V3TapWindow <= 1.25f && F.Window() == V3TapWindow && MashWindow >= 2.f && SwipeWindow >= 1.5f && HoldWindow >= HoldNeed + 1.f, "v3 windows a thumb can make at 30 fps: 1.2 s of the clip for the tap (0.8 s or more of real time at his fastest pace), longer for the mash, the swipe and the hold");
		Run3(F, 0.2f);
		const float BackT = V3VeyrBack(F);
		Check(BackT > Back0 + 20.f && BackT < 139.f, "v3: he is still stumbling back under the prompt");
		// the beatdown: the tap asks for the first blow; it falls once the hammer is up, the rip's clip going on
		Check(F.Press() == EEvent::StepPassed && F.Phase == EPhase::Spin && F.bPoundNext && !F.PromptUp() && !F.bWon && Same(CueV3(F).Arin, "FinA_Rip"), "v3: STRIKE tapped: the rip goes on until the hammer is up (no kill yet)");
		Check(std::fabs(V3VeyrBack(F) - BackT) < 1.f, "v3: tapped mid-stumble, he does not jump in place");
		Check(F.Press() == EEvent::None, "v3: a second tap before the first blow changes nothing");
		Check(Run3(F, 1.f) == EEvent::BlowSwung && F.Phase == EPhase::Pound && F.bSwing && !F.bWeak && F.BlowIx == 0 && F.PoundBlows == PoundBlowsFull && F.BlowsInAll() == 6, "v3 beatdown: the first of five blows swings (six with the kill)");
		Check(F.HammerWithArin() && F.Active() && !F.PromptUp() && Same(CueV3(F).Arin, "HM1b") && Same(CueV3(F).Veyr, "FinV_Reel") && CueV3(F).Shot == EShot3::Pound && !CueV3(F).bLoop, "v3 beatdown: the hammer's own first blow on Arin, Veyr reeling, the near profile shot");
		const float BackP = V3VeyrBack(F), FwdP = V3ArinFwd(F);
		Check(Run3(F, 1.f) == EEvent::BlowLanded && F.Landed == 1 && F.Weak == 0 && std::fabs(F.T - PoundHitAt(0)) < 0.04f && Same(CueV3(F).Veyr, "FinV_Reel"), "v3 beatdown: it lands when HM1 lands; he reels under it");
		Check(V3ArinFwd(F) > FwdP + 100.f && V3VeyrBack(F) >= BackP && V3VeyrBack(F) < BackP + 140.f, "v3 beatdown: Arin has closed on him; he is driven a little, not thrown");
		Check(V3BowWeight(F) == 1.f, "v3 beatdown: by the first blow he is beaten down, his head where the hammer lands");
		{
			// (measured against his place without the knock: the landing frame can come up to a frame after the contact,
			// already part way into the knock, at 1.0.48's faster blows)
			Run3(F, 0.1f);
			Finisher NoKnock = F;
			NoKnock.KnockT = -1.f;
			Check(V3VeyrBack(F) > V3VeyrBack(NoKnock) + 25.f, "v3 beatdown: the blow knocks him back a step as it lands");
		}
		Check(Run3(F, 1.f) == EEvent::PromptShown && F.PoundWaits() && F.PromptUp() && F.BlowIx == 1 && F.Left() > 0.9f && CueV3(F).bLoop && Same(CueV3(F).Arin, "FinA_Ready"), "v3 beatdown: no tap in the air: the first plays out and POUND asks for the second; Arin holds the hammer ready (a loop, never a held pose)");
		Check(F.Press() == EEvent::BlowSwung && F.bSwing && !F.bWeak && Same(CueV3(F).Arin, "HM2b"), "v3 beatdown: a tap swings the second");
		// a tap in the air asks for the next blow (one at most)
		Check(F.Press() == EEvent::None && F.bQueued && F.Swipe() == EEvent::None && F.bQueued && F.bSwing && F.BlowIx == 1 && !F.PromptUp(), "1.0.48: a tap (or a swipe) while a blow is in the air asks for the next; nothing changes on screen yet");
		Check(Run3(F, 1.f) == EEvent::BlowLanded && F.Landed == 2 && F.bQueued, "v3 beatdown: the second lands, the third already asked for");
		{
			// the asked blow cuts the second's recovery PoundChainAfter after it lands: no POUND, no ready stance between,
			// and his knock runs on into it (on the swing's own clock it snapped back to nothing as the next one began)
			EEvent E = EEvent::None;
			float Gap = 0.f, MaxFwd = 0.f;
			const float Over = F.T - PoundHitAt(1);
			for (int I = 0; I < 60 && E == EEvent::None; ++I)
			{
				const float Was = V3VeyrBack(F);
				E = F.Tick(1.f / 30.f, 1.f / 30.f);
				Gap += 1.f / 30.f;
				MaxFwd = std::max(MaxFwd, Was - V3VeyrBack(F));
			}
			Check(E == EEvent::BlowSwung && F.BlowIx == 2 && F.bSwing && !F.bWeak && !F.bQueued && F.T == 0.f && Same(CueV3(F).Arin, "HM1b") && !F.PromptUp() && !CueV3(F).bLoop, "1.0.48: the third swings straight out of the second (HM1 again), no POUND, no ready stance");
			Check(std::fabs(Over + Gap - PoundChainAfter) <= 1.f / 30.f + 0.001f && Over + Gap < Find("HM2")->Total, "1.0.48: it starts 0.12 s after the second landed, before the second's clip has ended");
			Check(MaxFwd < 8.f && F.KnockT > 0.f && F.KnockT < 0.4f, "1.0.48: his knock from the second (0.4 s) runs on under the third: no snap back toward Arin as it starts");
		}
		Check(Run3(F, 1.f) == EEvent::BlowLanded && F.Landed == 3 && F.Weak == 0 && !PoundAimsHead(F.Landed), "v3 beatdown: the third lands, a body blow");
		Check(Run3(F, 1.f) == EEvent::PromptShown && F.BlowIx == 3 && F.PoundWaits() && Same(CueV3(F).Arin, "FinA_Ready"), "v3 beatdown: nobody tapped in the air: the third plays out, POUND asks for the fourth");
		// nobody taps: the blow falls anyway after PoundWindow of real time, weaker, and the scene clock held changes nothing
		{
			EEvent E3 = EEvent::None;
			float Waited = 0.f;
			for (int I = 0; I < 30 * 5 && E3 == EEvent::None; ++I) { E3 = F.Tick(1.f / 30.f, 0.f); Waited += 1.f / 30.f; }
			Check(E3 == EEvent::BlowSwung && F.bWeak && Waited > PoundWindow - 0.05f && Waited <= PoundWindow + 1.f / 30.f + 0.001f && F.Fails == 0 && Same(CueV3(F).Arin, "HM2b"), "v3 beatdown: an unasked blow falls by itself 0.35 s on (1.0.48; it waited 1.2 s), weaker; it is never a miss");
		}
		Check(Run3(F, 1.f) == EEvent::BlowLanded && F.Landed == 4 && F.Weak == 1 && !PoundAimsHead(F.Landed), "v3 beatdown: the fourth lands (counted weak), a body blow");
		{
			// a tap that comes after the chain point still asks for the next, and it starts on the next frame
			for (int I = 0; I < 30 && F.bSwing && F.T <= PoundHitAt(3) + PoundChainAfter + 0.01f; ++I) F.Tick(1.f / 30.f, 1.f / 30.f);
			Check(F.bSwing && F.BlowIx == 3 && F.T > PoundHitAt(3) + PoundChainAfter && F.T < F.SwingLen(), "(the fourth's recovery, past the chain point)");
			Check(F.Press() == EEvent::None && F.bQueued && F.Tick(1.f / 30.f, 1.f / 30.f) == EEvent::BlowSwung && F.BlowIx == 4 && !F.bWeak && Same(CueV3(F).Arin, "HM3b"), "1.0.48: a late tap in the recovery cuts it at once: the fifth, the overhead blow");
		}
		Check(F.Press() == EEvent::None && !F.bQueued && F.Swipe() == EEvent::None && !F.bQueued, "1.0.48: nothing can be asked for past the last blow before the kill");
		Check(Run3(F, 1.f) == EEvent::BlowLanded && F.Landed == 5 && F.Weak == 1 && PoundAimsHead(F.Landed), "v3 beatdown: the fifth lands, on his helm (the head blow)");
		Check(!F.bWon, "v3 beatdown: not won before the killing blow");
		{
			// the last blow before the kill is never cut short: it plays to its end, then the kill follows unasked
			float Played = F.T;
			EEvent E = EEvent::None;
			for (int I = 0; I < 60 && E == EEvent::None; ++I) { F.Press(); E = F.Tick(1.f / 30.f, 1.f / 30.f); Played += 1.f / 30.f; }
			Check(E == EEvent::Won && Played >= Find("HM3")->Total - 0.001f && F.bWon && F.Phase == EPhase::Won && CueV3(F).Shot == EShot3::Kill && Same(CueV3(F).Arin, "FinA_Strike") && Same(CueV3(F).Veyr, "FinV_Thrown"), "v3: the fifth plays to its end (taps or none), then the spin and the killing blow, unasked; the wide low shot");
		}
		Check(MinScale == 1.f && SlowRun == 0.f, "v3: time whole from the catch to the blow");
		const float BackK = V3VeyrBack(F), FwdK = V3ArinFwd(F);
		Check(FwdK >= V3ArinFwd(F) - 0.01f && BackK > 139.f, "v3: the kill starts from where the beatdown left the two of them");
		Check(V3BowWeight(F) == 1.f, "v3: still bowed as the killing blow winds up");
		Run3(F, V3KillAt + 0.5f);
		Check(V3BowWeight(F) == 0.f, "v3: the killing blow throws him upright and off: the bow let go");
		Check(V3VeyrBack(F) > BackK + 100.f && V3ArinFwd(F) >= FwdK && V3ArinFwd(F) < FwdK + 60.f, "v3: Veyr is thrown; Arin, already close, never steps back");
		Check(Run3(F, V3WonSeconds) == EEvent::Finished && F.Phase == EPhase::Done, "v3: done after his fall");
		Check(F.TimeScale() == 1.f, "v3: time whole after the blow too");
		Check(V3ClipSeconds("FinA_Catch") == V3CatchSeconds && V3ClipSeconds("FinV_Twist") == V3TwistSeconds && V3ClipSeconds("FinA_Rip") == V3RipSeconds && V3ClipSeconds("FinV_Thrown") == V3WonClipSeconds && V3WonSeconds < V3WonClipSeconds && V3WonSeconds > V3KillAt + 1.5f, "v3: each beat's clip is as long as the beat");
	}
	{
		// v3: a miss re-arms from the catch, the hammer back in his hands
		Finisher F;
		F.bV3 = true;
		F.Start(false);
		ToPrompt3(F);
		Check(F.Current() == EPrompt::Mash && Run3(F, MashWindow + 0.2f) == EEvent::Failed && F.Phase == EPhase::Shoved, "v3: RESIST missed: the shove");
		Check(CueV3(F).Shot == EShot3::None && !F.HammerWithArin(), "v3: the shove is the fight's (no scene clips, no lens)");
		Check(Run3(F, ShoveSeconds + RearmSeconds + 0.2f) == EEvent::Rearmed && F.Start(false) == EEvent::Started && F.Phase == EPhase::Catch && F.Step == 0, "v3: re-armed, from the catch");
		// a miss after the swap: the hammer goes back (HammerWithArin false in the shove and after)
		Finisher G;
		G.bV3 = true;
		G.Start(false);
		ToPrompt3(G);
		for (int I = 0; I < MashNeed; ++I) G.Press();
		ToPrompt3(G); G.Swipe(); ToPrompt3(G);
		G.Press();
		ToPrompt3(G);
		Check(G.Current() == EPrompt::Tap && G.Phase == EPhase::Spin && G.bTapOpen && G.HammerWithArin(), "v3: at STRIKE with the hammer");
		Check(Run3(G, V3TapWindow - 0.1f) == EEvent::None && G.Left() > 0.f, "v3: STRIKE still open 1.1 s on");
		Check(Run3(G, 0.3f) == EEvent::Failed && G.Phase == EPhase::Shoved && !G.PromptUp() && !G.HammerWithArin(), "v3: STRIKE missed as the rip ends: thrown off, the hammer not his");
		Check(Run3(G, ShoveSeconds + RearmSeconds + 0.2f) == EEvent::Rearmed && G.Start(false) == EEvent::Started && G.Step == 0, "v3: and the finisher can be closed in on again");
		// each prompt missed: the same live shove (no card, no held frame), each one re-arms
		for (int Miss = 0; Miss < 4; ++Miss)
		{
			Finisher M;
			M.bV3 = true;
			M.AutoMissStep = Miss;
			M.Start(true);
			EEvent E = EEvent::None;
			bool bSlow = false, bMissedThere = false;
			float Spent = 0.f;
			for (int I = 0; I < 30 * 60 && E != EEvent::Finished; ++I)
			{
				const int StepWas = M.Step;
				bSlow = bSlow || M.TimeScale() != 1.f;
				E = M.Tick(1.f / 30.f, 1.f / 30.f);
				Spent += 1.f / 30.f;
				if (E == EEvent::Failed) bMissedThere = StepWas == Miss && M.Fails == 1;
				if (E == EEvent::Rearmed) M.Start(true);
			}
			Check(E == EEvent::Finished && M.bWon && M.Fails == 1 && bMissedThere && !bSlow && Spent < 40.f, Miss == 0 ? "v3 bot miss run (lg.QAFinisherMiss 0): RESIST run out once, thrown off, second try won, time whole throughout"
				: Miss == 1 ? "v3 bot miss run: TWIST" : Miss == 2 ? "v3 bot miss run: RIP" : "v3 bot miss run: STRIKE");
		}
	}
	{
		// v3, the STRIKE alone (four misses): the tap rips first, then the blow, no second prompt
		Finisher F;
		F.bV3 = true;
		F.Fails = StrikeAloneAfterFails;
		F.Start(false);
		ToPrompt3(F);
		Check(F.Current() == EPrompt::Tap && F.StrikeAlone() && CueV3(F).bLoop && Same(CueV3(F).Arin, "FinA_StrM"), "v3 strike alone: waits straining");
		Check(F.Press() == EEvent::StepPassed && F.Phase == EPhase::Spin && F.bRipStrike, "v3 strike alone: the tap rips first");
		Check(Run3(F, 1.f) == EEvent::Spun && F.HammerWithArin(), "v3 strike alone: the hammer changes hands");
		Check(Run3(F, 2.f) == EEvent::BlowSwung && F.Phase == EPhase::Pound && F.PoundBlows == PoundBlowsAssist && F.BlowsInAll() == 2 && Same(CueV3(F).Arin, "HM1b"), "v3 strike alone: one blow of the beatdown, without a second prompt");
		Check(Run3(F, 1.f) == EEvent::BlowLanded && !F.bWon, "v3 strike alone: it lands");
		Check(Run3(F, 1.f) == EEvent::Won && F.bWon && F.Phase == EPhase::Won && Same(CueV3(F).Arin, "FinA_Strike") && !F.PromptUp(), "v3 strike alone: then the killing blow (two blows in all), no prompt after the one tap");
	}
	{
		// the beatdown's rules: 2 to 6 blows (five and the kill; it was three), what each takes, and nothing
		// can leave anyone at zero or waiting
		Finisher A6; Finisher A2; A2.Fails = StrikeAloneAfterFails;
		Check(A6.BlowsInAll() == 6 && A2.BlowsInAll() == 2 && PoundBlowsFull == 5 && PoundBlowsAssist == 1, "the finisher is two to six blows: five and the kill, or one and the kill for the STRIKE alone");
		const float Max = 2000.f;
		float Hp = Max * TriggerFraction;
		for (int I = 0; I < PoundBlowsFull; ++I) Hp -= PoundDamage(Hp, Max, PoundBlowsFull, false);
		Check(Hp > 0.f && Hp < Max * TriggerFraction * 0.2f && Hp >= Max * PoundLeaves - 0.01f, "a full beatdown's asked blows take nine tenths of what he had at the floor (a fifth of that each) and never his last health");
		{
			float Hp3 = Max * TriggerFraction;
			for (int I = 0; I < 3; ++I) Hp3 -= PoundDamage(Hp3, Max, 3, false);
			Check(std::fabs(Hp - Hp3) < 0.01f, "1.0.48: five blows take what three took in all: each a smaller share");
		}
		{
			// how hard each blow reads (the sparks, the lens's kick): rising blow by blow to the same top, whatever the count
			bool bRise = true;
			for (int I = 2; I <= PoundBlowsFull; ++I) bRise = bRise && PoundHard(I, PoundBlowsFull, false) > PoundHard(I - 1, PoundBlowsFull, false);
			Check(bRise && std::fabs(PoundHard(PoundBlowsFull, PoundBlowsFull, false) - 1.1f) < 1e-4f && std::fabs(PoundHard(3, 3, false) - 1.1f) < 1e-4f && std::fabs(PoundHard(1, 3, false) - 0.9f) < 1e-4f && PoundHard(1, PoundBlowsFull, false) >= 0.8f,
				"1.0.48: each blow lands harder than the last, the last at 1.1 as the third of three was (five at 0.1 a blow would have run to 1.3)");
			Check(std::fabs(PoundHard(PoundBlowsFull, PoundBlowsFull, true) - 0.6f * 1.1f) < 1e-4f && PoundHard(0, 5, false) > 0.f && PoundHard(9, 5, false) == PoundHard(5, 5, false) && PoundHard(1, 0, false) > 0.f, "an unasked blow at 0.6 of that; out-of-range counts stay in range");
		}
		float HpW = Max * TriggerFraction;
		for (int I = 0; I < PoundBlowsFull; ++I) HpW -= PoundDamage(HpW, Max, PoundBlowsFull, true);
		Check(HpW > Hp && HpW < Max * TriggerFraction, "unasked blows take half as much");
		Check(PoundDamage(Max * PoundLeaves, Max, 3, false) == 0.f && PoundDamage(1.f, Max, 3, false) == 0.f && std::fabs(PoundDamage(Max * PoundLeaves + 3.f, Max, 3, false) - 3.f) < 0.01f && PoundDamage(50.f, Max, 0, false) == 0.f, "a blow on a Warden already at the beatdown's floor takes nothing: he dies by the killing blow alone, never left standing at zero");
		// (D1, the other body: a miss before the beatdown still shoves Arin and never takes his last health; the beatdown itself cannot miss)
		Check(ShoveDamage(100.f * ShoveHealthShare, 100.f) < 100.f * ShoveHealthShare && ShoveDamage(1.f, 100.f) == 0.f, "a shove at 6% of Arin's health or less leaves him alive");
		// no input at all from the first blow on: every blow falls by itself and the kill follows; nothing waits for good
		for (int Alone = 0; Alone < 2; ++Alone)
		{
			Finisher N;
			N.bV3 = true;
			if (Alone) N.Fails = StrikeAloneAfterFails;
			N.Start(false);
			ToPrompt3(N);
			if (Alone) N.Press();
			else { for (int I = 0; I < MashNeed; ++I) N.Press(); ToPrompt3(N); N.Swipe(); ToPrompt3(N); N.Press(); ToPrompt3(N); N.Press(); }
			EEvent E = EEvent::None;
			int Swung = 0, Landed = 0, Asked = 0;
			float Spent = 0.f;
			bool bZeroScale = false;
			for (int I = 0; I < 30 * 30 && E != EEvent::Finished; ++I)
			{
				E = N.Tick(1.f / 30.f, 1.f / 30.f);
				Spent += 1.f / 30.f;
				bZeroScale = bZeroScale || N.TimeScale() != 1.f;
				if (E == EEvent::BlowSwung) ++Swung;
				if (E == EEvent::BlowLanded) ++Landed;
				if (E == EEvent::PromptShown && N.PoundWaits()) ++Asked;
				if (E == EEvent::Failed) break;
			}
			const int Want = Alone ? PoundBlowsAssist : PoundBlowsFull;
			Check(E == EEvent::Finished && N.bWon && N.Fails == (Alone ? StrikeAloneAfterFails : 0) && Swung == Want && Landed == Want && Asked == Want - 1 && N.Weak == Want - 1 && !bZeroScale && Spent < 12.f,
				Alone ? "the STRIKE alone, then hands off: one blow, the kill, done" : "hands off after STRIKE: the five blows fall by themselves (the last four weaker), the kill follows, done inside 12 s at whole time");
		}
		// Arin falls or the fight ends inside the beatdown: back to the fight, armed again, not won
		Finisher X;
		X.bV3 = true;
		X.Start(true);
		EEvent EX = EEvent::None;
		for (int I = 0; I < 30 * 30 && EX != EEvent::BlowLanded; ++I) EX = X.Tick(1.f / 30.f, 1.f / 30.f);
		X.Abort();
		Check(EX == EEvent::BlowLanded && X.Phase == EPhase::Cooldown && !X.bWon && !X.Active() && !X.PromptUp() && !X.HammerWithArin(), "aborted inside the beatdown: the fight's again, not won, no prompt left up");
		Check(Run3(X, RearmSeconds + 0.2f) == EEvent::Rearmed && X.Start(true) == EEvent::Started && X.Phase == EPhase::Catch && X.Landed == 0 && X.BlowIx == 0, "and it arms again from the catch, the beatdown's count cleared");
		Check(V3ClipSeconds("HM1b") == Find("HM1")->Total && V3ClipSeconds("HM3b") == Find("HM3")->Total, "the beatdown's clips: each blow at the hammer's own length");
		Check(Same(PoundWord, "POUND") && PromptUp3Words(), "the beatdown's prompt has its own word");
		{
			const std::string Extra = Read(Root + "/LastGod/Content/Data/AnimMapExtra.csv"), V06 = Read(Root + "/LastGod/Content/Data/AnimMapV06.csv");
			bool bAll = true;
			for (const char* K : { "\nHM1b,", "\nHM2b,", "\nHM3b,", "\nFinA_Ready," }) bAll = bAll && Extra.find(K) != std::string::npos;
			for (const char* K : { "\nFinV_Reel@Hollow," }) bAll = bAll && V06.find(K) != std::string::npos;
			Check(std::string(CueV3(X).Veyr).find("Foe_Hit") == std::string::npos && Read(Root + "/LastGod/Source/LastGod/Private/LGCore/LGHammer.cpp").find("\"Foe_Hit") == std::string::npos, "the beatdown never plays his body's additive hit reactions whole (they folded him flat)");
			Check(bAll, "the beatdown's clips are mapped: the hammer's own blows and the ready loop on Arin, the reel on Veyr's body");
		}
	}
	{
		// the beatdown's timeline. A thumb that keeps
		// tapping gets each blow PoundChainAfter after the last one lands; a thumb that stops still sees the next one fall by
		// itself PoundWindow after a swing ends; he dies by the killing blow alone, and nothing fails or stalls
		Check(PoundBlowsFull == 5 && PoundWindow >= 0.3f && PoundWindow <= 0.4f && PoundChainAfter >= 0.08f && PoundChainAfter <= 0.16f, "1.0.48: five blows; an unasked one waits 0.35 s at most; an asked one starts 0.12 s after the last lands");
		{
			const char* Want[] = { "HM1", "HM2", "HM1", "HM2", "HM3" };
			bool bOrder = true, bChange = true, bRoom = true;
			for (int I = 0; I < PoundBlowsFull; ++I)
			{
				const Blow& B = Blows()[static_cast<size_t>(PoundClip(I))];
				bOrder = bOrder && Same(B.Id, Want[I]);
				if (I > 0) bChange = bChange && PoundClip(I) != PoundClip(I - 1);
				bRoom = bRoom && PoundHitAt(I) + PoundChainAfter < B.Total - 0.05f;
			}
			Check(bOrder, "1.0.48: the blows go HM1, HM2, HM1, HM2, HM3: the two side swings twice, then the overhead blow");
			Check(bChange, "1.0.48: never the same clip twice running (the scene starts a clip again only when its key changes)");
			Check(bRoom, "1.0.48: every chained blow cuts in before the last one's clip has ended");
		}
		// a run from the STRIKE tap to his fall. Thumb: 0 taps STRIKE and nothing more, 1 taps every Every seconds from
		// STRIKE on, 2 a bot's run (it passes every prompt itself). Times from the first blow's swing
		struct Beat
		{
			int Swung = 0, Landed = 0, Won = 0, Failed = 0, Chained = 0;
			float Kill = -1.f, Done = -1.f, MaxHitToNext = 0.f, MaxEndToNext = 0.f, LastPlayed = 0.f, MaxFwd = 0.f, MinHp = 1e9f;
			std::string Lands; // when each blow lands, from the first swing
			bool bWonEarly = false, bKillEarly = false;
			std::string Clips;
		};
		auto Beatdown = [](int Thumb, float Every, float Dt)
		{
			Beat B;
			Finisher F;
			F.bV3 = true;
			F.Start(Thumb == 2);
			if (Thumb != 2)
			{
				ToPrompt3(F);
				for (int I = 0; I < MashNeed; ++I) F.Press();
				ToPrompt3(F); F.Swipe(); ToPrompt3(F); F.Press(); ToPrompt3(F);
				F.Press(); // STRIKE: the first blow asked for
			}
			const float Max = 2000.f;
			float Hp = Max * TriggerFraction, Now = 0.f, First = -1.f, NextTap = 0.f, LastHit = -1.f, LastEnd = -1.f, SwingAt = 0.f;
			auto On = [&](EEvent E)
			{
				if (E == EEvent::BlowSwung)
				{
					if (First < 0.f) First = Now;
					if (LastHit >= 0.f && LastEnd < 0.f) { ++B.Chained; B.MaxHitToNext = std::max(B.MaxHitToNext, Now - LastHit); }
					if (LastEnd >= 0.f) B.MaxEndToNext = std::max(B.MaxEndToNext, Now - LastEnd);
					LastEnd = -1.f;
					SwingAt = Now;
					++B.Swung;
					B.Clips += std::string(B.Clips.empty() ? "" : " ") + CueV3(F).Arin;
				}
				if (E == EEvent::BlowLanded)
				{
					++B.Landed;
					{ char L[16]; std::snprintf(L, sizeof L, "%s%.2f", B.Lands.empty() ? "" : " ", Now - First); B.Lands += L; }
					Hp -= PoundDamage(Hp, Max, F.PoundBlows, F.bWeak);
					B.MinHp = std::min(B.MinHp, Hp);
					LastHit = Now;
				}
				if (E == EEvent::PromptShown && F.PoundWaits()) LastEnd = Now;
				if (E == EEvent::Won) { ++B.Won; B.bWonEarly = B.Landed < F.PoundBlows; B.LastPlayed = Now - SwingAt; }
				if (E == EEvent::Failed) ++B.Failed;
				if (E == EEvent::Finished) B.Done = Now - First;
			};
			for (int I = 0; I < 60 * 60 && F.Phase != EPhase::Done && B.Failed == 0; ++I)
			{
				if (Thumb == 1 && Now >= NextTap) { NextTap += Every; On(F.Press()); }
				const bool bPound = F.Phase == EPhase::Pound;
				const float Was = V3VeyrBack(F);
				const EEvent E = F.Tick(Dt, Dt);
				Now += Dt;
				if (bPound && F.Phase == EPhase::Pound) B.MaxFwd = std::max(B.MaxFwd, Was - V3VeyrBack(F));
				On(E);
				// the killing blow: Won's KillAt (the runtime lands it there and he dies where he falls)
				if (B.Kill < 0.f && F.Phase == EPhase::Won && F.T >= F.KillAtT())
				{
					B.Kill = Now - First;
					B.bKillEarly = B.Landed < F.PoundBlows || Hp <= 0.f;
				}
			}
			return B;
		};
		const Beat Tap30 = Beatdown(1, 1.f / 30.f, 1.f / 30.f), Tap8 = Beatdown(1, 0.125f, 1.f / 30.f), Tap60 = Beatdown(1, 1.f / 60.f, 1.f / 60.f);
		const Beat Idle30 = Beatdown(0, 0.f, 1.f / 30.f), Idle60 = Beatdown(0, 0.f, 1.f / 60.f), Bot = Beatdown(2, 0.f, 1.f / 30.f);
		const std::string Order = "HM1b HM2b HM1b HM2b HM3b";
		for (const Beat* R : { &Tap30, &Tap8, &Tap60, &Bot })
		{
			const char* Who = R == &Tap30 ? "a thumb held tapping (every frame, 30 fps)" : R == &Tap8 ? "a thumb tapping 8 times a second" : R == &Tap60 ? "a thumb held tapping at 60 fps" : "a bot's run (lg.QAFinisherAuto)";
			Check(R->Swung == 5 && R->Landed == 5 && R->Chained == 4 && R->Clips == Order && R->MaxEndToNext == 0.f, std::string("1.0.48: ") + Who + ": five blows, each of the last four chained out of the one before (no POUND, no ready stance): " + R->Clips);
			// (the landing is seen on the first frame at or past the contact, so the gap can read up to a frame under 0.12)
			Check(R->MaxHitToNext <= 0.2f && R->MaxHitToNext >= PoundChainAfter - 1.f / 30.f - 0.001f, std::string("1.0.48: ") + Who + ": at most 0.2 s from a blow landing to the next one's swing");
			Check(R->LastPlayed >= Find("HM3")->Total - 0.001f, std::string("1.0.48: ") + Who + ": the last blow before the kill plays to its end");
		}
		for (const Beat* R : { &Idle30, &Idle60 })
		{
			const float Frame = R == &Idle30 ? 1.f / 30.f : 1.f / 60.f;
			Check(R->Swung == 5 && R->Landed == 5 && R->Chained == 0 && R->Clips == Order, std::string("1.0.48: an idle thumb after STRIKE (") + (R == &Idle30 ? "30" : "60") + " fps): five blows all the same, each falling by itself: " + R->Clips);
			Check(R->MaxEndToNext >= PoundWindow - 0.001f && R->MaxEndToNext <= PoundWindow + Frame + 0.001f, std::string("1.0.48: an idle thumb: each blow falls 0.35 s (to the frame) after the last one's swing ends (it was 1.2 s)"));
		}
		for (const Beat* R : { &Tap30, &Tap8, &Tap60, &Bot, &Idle30, &Idle60 })
		{
			Check(R->Won == 1 && !R->bWonEarly && !R->bKillEarly && R->MinHp > 0.f && R->Kill > 0.f && R->Failed == 0 && R->Done > R->Kill, "1.0.48: the kill only by the killing blow, after the fifth: no beatdown blow leaves him at zero, nothing fails, the scene ends");
			Check(R->MaxFwd < 8.f, "1.0.48: no blow, chained or not, snaps him toward Arin (his knock runs on its own clock)");
		}
		// the whole beatdown, from the first blow's swing to the killing blow (three blows, 3.6 s for a thumb
		// tapping on each POUND the frame it showed, 6.0 s idle; five blows at the keyed pace: 4.7 and 6.9)
		Check(Tap30.Kill > 3.5f && Tap30.Kill < 4.3f && Tap8.Kill < 4.3f && Tap60.Kill < 4.3f && Bot.Kill < 4.3f, "1.0.48: a tapping thumb: five blows and the kill in under 4.3 s");
		Check(Idle30.Kill > Tap30.Kill + 1.5f && Idle30.Kill < 6.3f && Idle60.Kill < 6.3f, "1.0.48: an idle thumb: five blows and the kill in under 6.3 s, slower than a tapper's");
		{
			// the blows hold their last frame (no fade toward his idle) but for the last before the kill
			Finisher P; P.Phase = EPhase::Pound; P.PoundBlows = PoundBlowsFull; P.bSwing = true;
			bool bHold = true;
			for (int I = 0; I + 1 < PoundBlowsFull; ++I) { P.BlowIx = I; bHold = bHold && P.PoundHoldsSwing(); }
			P.BlowIx = PoundBlowsFull - 1;
			const bool bLastLets = !P.PoundHoldsSwing();
			P.BlowIx = 2; P.bSwing = false;
			const bool bWaitLets = !P.PoundHoldsSwing();
			Finisher S1; S1.Phase = EPhase::Pound; S1.PoundBlows = PoundBlowsAssist; S1.bSwing = true;
			Check(bHold && bLastLets && bWaitLets && !S1.PoundHoldsSwing() && !Finisher().PoundHoldsSwing(), "1.0.48: the first four blows hold their last frame; the fifth (and the STRIKE alone's one) hands over to the kill as before");
		}
		std::printf("  beatdown, first swing to the killing blow: tapping %.2f s (8/s %.2f, 60 fps %.2f, bot %.2f), idle %.2f s (60 fps %.2f); slowest hit to next swing tapping %.3f s, slowest swing end to next swing idle %.3f s\n",
			Tap30.Kill, Tap8.Kill, Tap60.Kill, Bot.Kill, Idle30.Kill, Idle60.Kill, Tap30.MaxHitToNext, Idle30.MaxEndToNext);
		std::printf("  beatdown landings (30 fps): tapping %s; idle %s\n", Tap30.Lands.c_str(), Idle30.Lands.c_str());
	}
	{
		// the killing blow does not hang. Ticked as the game ticks it, a scene clock at Veyr's third phase's pace (1.3)
		// 60 times a second: from his feet leaving the snow (0.16 of the clip) to the blow (V3KillAt)
		const float Clock = LGCore::BossMoves::SpeedScale(3);
		Check(Clock == 1.3f, "the scene's clock: his third phase's pace");
		Finisher F;
		F.bV3 = true; F.Phase = EPhase::Won; F.bWon = true; F.PoundBlows = F.Landed = PoundBlowsFull;
		float Air = 0.f, All = 0.f, Slowest = 9.f, Was = 0.f, Before = 0.f;
		bool bUp = true;
		while (F.T < V3KillAt && All < 3.f)
		{
			Was = F.T;
			F.Tick(1.f / 60.f, Clock / 60.f);
			All += 1.f / 60.f;
			if (Was >= 0.16f) { Air += 1.f / 60.f; Slowest = std::min(Slowest, F.T - Was); }
			bUp = bUp && F.T - Was >= Before - 0.0001f;
			Before = F.T - Was;
		}
		Check(Air > 0.2f && Air < 0.3f, "the killing blow: a quarter of a second in the air, not the 0.42 he hung there");
		Check(All > 0.32f && All < 0.45f, "the killing blow: it still gathers first (a third of a second and more from its first picture to the blow)");
		Check(Slowest > 1.3f / 60.f && bUp, "the killing blow: once he is off the ground the swing only gains, never stands");
		const float At = F.T;
		F.Tick(1.f / 60.f, 1.3f / 60.f);
		Check(std::fabs(F.T - At - 1.3f / 60.f) < 0.0001f, "the killing blow: from the blow on the scene's own pace again (the throw, the fall)");
		std::printf("  the killing blow: %.2f s from its first picture, %.2f s of it in the air\n", All, Air);
		// The picture of the blow is never far past it (the clip's head is on him from 0.6, and he is thrown from
		// V3KillAt)
		struct FLeap { float Fps, Air, Whole; };
		for (const FLeap& L : { FLeap{ 15.f, 0.40f, 0.67f }, FLeap{ 20.f, 0.30f, 0.50f }, FLeap{ 24.f, 0.25f, 0.42f }, FLeap{ 30.f, 0.27f, 0.40f }, FLeap{ 45.f, 0.25f, 0.38f } })
		{
			Finisher P;
			P.bV3 = true; P.Phase = EPhase::Won; P.bWon = true; P.PoundBlows = P.Landed = PoundBlowsFull;
			float Off = 0.f, Whole = 0.f;
			while (P.T < V3KillAt && Off < 3.f) { const float T0 = P.T; P.Tick(1.f / L.Fps, std::min(Clock / L.Fps, 0.05f)); if (T0 >= 0.16f) Off += 1.f / L.Fps; Whole += 1.f / L.Fps; }
			std::printf("  the killing blow at %.0f pictures a second: %.2f s, %.2f s of it in the air, the blow drawn at %.3f of the clip\n", L.Fps, Whole, Off, P.T);
			Check(std::fabs(Off - L.Air) < 0.02f && std::fabs(Whole - L.Whole) < 0.02f && P.T < V3KillAt + 0.09f, "the killing blow: the leap at " + std::to_string(static_cast<int>(L.Fps)) + " pictures a second");
		}
		Check(Has(Read(Root + "/LastGod/Source/LastGod/Private/LGEnemy.cpp"), "const float Dt = FMath::Min(DeltaSeconds, 0.05f);\n\tif (Dt <= 0.f) return; // hit-stop"), "wiring: that is the clock his tick gives the scene");
		const std::string V3 = Read(Root + "/LastGod/Source/LastGod/Private/LGHammerV3Runtime.cpp");
		{
			// however the scene began (a hit-stop that ends leaves his clock at 1): held each tick, after the hit-stops are let go
			const size_t Tk = V3.find("void ALGEnemy::TickFinisherV3("), Free = V3.find("Stop->Release(A, this);", Tk), Held = V3.find("\n\tCustomTimeDilation = LGCore::BossMoves::SpeedScale(3);\n", Tk), Blow = V3.find("// the blow lands (not yet his death", Tk);
			Check(Tk != std::string::npos && Free != std::string::npos && Held != std::string::npos && Blow != std::string::npos && Free < Held && Held < Blow, "wiring: the scene runs at his third phase's pace however it began (the leap is as long, and the blows land with the hammer)");
			// (the beatdown needs that pace too: Arin's clips run at 1, and PoundClipHitAt over it is where the keyed blows reach him: HM1 0.392, HM2 0.485, HM3 0.554 s into the clip)
			const float Keyed[] = { 0.392f, 0.485f, 0.554f };
			bool bMeet = true;
			for (int C = 0; C < 3; ++C) bMeet = bMeet && std::fabs(PoundClipHitAt(C) / Clock * (C == 2 ? OverheadRate : SideSwingRate) - Keyed[C]) < 0.005f;
			Check(bMeet, "the beatdown's blows are timed for that pace");
		}
		Check(Has(V3, "LGAnim::Pose(Who, Who == this ? V3VeyrKey : V3ArinKey, At / H::V3WonClipSeconds);"), "the killing blow: both bodies stand where the scene's clock is, so the head meets him on the picture he is thrown");
		const size_t WonAt = V3.find("case H::EEvent::Won:"), EndAt = V3.find("void ALGEnemy::EndFinisherV3(");
		Check(WonAt != std::string::npos && EndAt != std::string::npos && Has(V3.substr(WonAt, 900), "A->GetMesh()->AddTickPrerequisiteActor(this);") && Has(V3.substr(EndAt, 1800), "A->GetMesh()->RemoveTickPrerequisiteActor(this);"),
			"the killing blow: his body is posed after the scene's clock has moved, and let go of again at the scene's end");
		Check(Has(V3, "C.Shot == H::EShot3::Kill ? HammerFinisher.T : V3ShotT"), "the killing blow: its lens on the same clock");
	}
	{
		// v3: the bot passes every prompt (auto), and nothing can stick
		Finisher F;
		F.bV3 = true;
		F.Start(true);
		EEvent E = EEvent::None;
		for (int I = 0; I < 30 * 30 && E != EEvent::Finished; ++I) { const float S = F.TimeScale(); E = F.Tick(1.f / 30.f, S / 30.f); }
		Check(E == EEvent::Finished && F.bWon && F.Fails == 0, "v3: a bot's run passes every prompt by itself and finishes");
		// a frozen scene clock (a hit-stop that never ends) cannot hold a prompt window: the windows run on real time
		Finisher G;
		G.bV3 = true;
		G.Start(false);
		ToPrompt3(G);
		EEvent E2 = EEvent::None;
		for (int I = 0; I < 30 * 10 && E2 == EEvent::None; ++I) E2 = G.Tick(1.f / 30.f, 0.f);
		Check(E2 == EEvent::Failed, "v3: a prompt's window runs on real time even with the scene clock held");
	}
	{
		// v3 wiring: the cvar, the clips in the maps, the scene's lens and HUD, the hands, the death where he falls
		const std::string Src = Root + "/LastGod/Source/LastGod";
		const std::string Rt = Read(Src + "/Private/LGHammerRuntime.cpp"), V3 = Read(Src + "/Private/LGHammerV3Runtime.cpp"), Hud = Read(Src + "/Private/LGHUD.cpp"), Touch = Read(Src + "/Private/LGTouch.cpp");
		// the beatdown lands on his head and upper chest
		{
			Finisher Idle;
			Check(V3BowWeight(Idle) == 0.f, "bow: none outside the beatdown");
			Check(V3VeyrSlide(Idle) == 0.f && V3VeyrSink(Idle) == 0.f, "bow: in his place and on his floor outside the beatdown");
			Finisher P; P.Phase = EPhase::Pound; P.PoundBlows = PoundBlowsFull; P.PoundT = 0.f;
			Check(V3VeyrSlide(P) == 0.f && V3VeyrSink(P) == 0.f, "bow: the beatdown starts from where he stands (no step in his pose)");
			P.PoundT = 0.17f;
			Check(V3VeyrSink(P) > 5.f && V3VeyrSink(P) < PoundSink - 5.f && std::fabs(V3VeyrSlide(P)) > 0.f && std::fabs(V3VeyrSlide(P)) < std::fabs(PoundSlide), "bow: he goes down over a third of a second, drawn along the line as he goes");
			P.PoundT = 0.4f;
			Check(V3VeyrSlide(P) == PoundSlide && V3VeyrSink(P) == PoundSink, "bow: down before the first blow lands");
			{
				// he jumped from one place to another at the killing blow: a turn of his whole body that every tick
				// took off again was set in one picture. No turn of the body any more; and from the beatdown's first
				// picture to his fall nothing of the scene moves him in a picture (1/60 s) further than a throw does
				Check(V3.find("SetWorldRotation") == std::string::npos && Rt.find("V3Bow") == std::string::npos && Read(Src + "/Public/LGEnemy.h").find("V3Bow") == std::string::npos,
					"no jump: nothing turns his body over the turn every tick gives it (LGEnemy.cpp, ApplyBodyRotation)");
				Finisher W; W.Phase = EPhase::Pound; W.PoundBlows = W.Landed = PoundBlowsFull; W.StumbleT = 2.f; W.PoundT = 3.f; W.TapT = 5.f;
				float Line = V3VeyrBack(W) + V3VeyrSlide(W), Down = V3VeyrSink(W), Most = 0.f, Drop = 0.f;
				W.Phase = EPhase::Won;
				for (int I = 0; I < 120; ++I)
				{
					W.T = static_cast<float>(I) / 60.f;
					const float L = V3VeyrBack(W) + V3VeyrSlide(W), D = V3VeyrSink(W);
					Most = std::fmax(Most, std::fabs(L - Line)); Drop = std::fmax(Drop, std::fabs(D - Down));
					Line = L; Down = D;
				}
				Check(Most > 1.f && Most < 16.f && Drop < 5.f, "no jump: through the killing blow and the throw he is moved less than 16 cm along the line and 5 cm in height a picture");
			}
			Check(PoundHitAt(0) > 0.35f, "bow: (the first blow lands after he is down)");
			Check(PoundSink <= 50.f && PoundSlide > -140.f, "bow: not buried, and never drawn nearer than where the catch found him");
			// the landing is when the hammer's head reaches him, not when the blow counts in a fight; the
			// overhead blow is the one aimed at his head; and the pair is the keyed distance apart wherever it began
			// (five blows, HM1 HM2 HM1 HM2 HM3: the side swings are the first four, the overhead blow the fifth)
			Check(!PoundAimsHead(1) && !PoundAimsHead(2) && !PoundAimsHead(3) && !PoundAimsHead(4) && PoundAimsHead(5) && PoundAimsHead(6), "contact: the side swings are body blows, the overhead blow (the fifth) is the head blow");
			{
				bool bTimes = true; const char* Ids[] = { "HM1", "HM2", "HM3" };
				for (int C = 0; C < 3; ++C) bTimes = bTimes && Find(Ids[C]) && PoundClipHitAt(C) > Find(Ids[C])->HitAt && PoundClipHitAt(C) < Find(Ids[C])->Total - 0.1f;
				Check(bTimes && PoundClipHitAt(0) < PoundClipHitAt(1) && PoundClipHitAt(1) < PoundClipHitAt(2), "contact: each clip's blow lands after its fight time and well inside the clip");
				bool bOrder = true;
				for (int I = 0; I < PoundBlowsFull; ++I) bOrder = bOrder && PoundHitAt(I) == PoundClipHitAt(PoundClip(I));
				Check(bOrder && PoundHitAt(7) == PoundHitAt(PoundBlowsFull - 1) && PoundHitAt(-1) == PoundHitAt(0), "contact: a blow of the beatdown lands at its own clip's time (past the five: the last one's)");
				Finisher S; S.Phase = EPhase::Pound; S.bSwing = true;
				for (int I = 0; I < PoundBlowsFull; ++I) { S.BlowIx = I; bTimes = bTimes && S.SwingHitAt() == PoundHitAt(I) && S.SwingLen() == Blows()[static_cast<size_t>(PoundClip(I))].Total; }
				Check(bTimes, "contact: the beatdown's landing runs on those times, each blow at its own clip's length");
			}
			Check(PoundHelmBack > 0.f && PoundHelmUp > 40.f, "contact: his helm rides behind and over his head bone when he is bowed");
			Check(PoundPairFix(100.f, 301.f) == 0.f && PoundPairFix(100.f, 100.f) == 0.f && PoundPairFix(100.f, 30.f) == 70.f && PoundPairFix(-40.f, 30.f) == 0.f, "pair: what the scenery denies him behind, Arin stands back by, never forward");
			Check(V3.find("V3PairFix = FMath::FInterpTo(V3PairFix, H::PoundPairFix(BackSteady, V3BackRoom) * H::V3BowWeight(HammerFinisher), Dt, 12.f);") != std::string::npos && V3.find("Steady.KnockT = -1.f;") != std::string::npos && V3.find("H::V3ArinFwd(HammerFinisher) - V3PairFix") != std::string::npos, "wiring: the pair's distance is made up on Arin's side through the beatdown");
			Check(V3.find("BackKeyed = H::V3VeyrBack(HammerFinisher) + H::V3VeyrSlide(HammerFinisher)") != std::string::npos && V3.find("FMath::Min(BackKeyed, V3BackRoom)") != std::string::npos && V3.find("Want - H::V3VeyrSink(HammerFinisher)") != std::string::npos,
				"wiring: the slide and the sink drive his body, and the slide still stops at the scenery behind him");
			Check(V3.find("if (H::PoundAimsHead(N)) Blow = Helm;") != std::string::npos && V3.find("- V3Axis * (H::PoundHelmBack * W) + FVector(0, 0, H::PoundHelmUp * W)") != std::string::npos, "wiring: the head blow's sparks are on his helm, a body blow's at the hammer's head");
			Check(Rt.find("lg.QAArinHealth") != std::string::npos && Rt.find("QAMode->IsAutomated() && VeyrState.Phase >= 3 ? Arin() : nullptr") != std::string::npos, "wiring: Arin's health can be held low for a test run, and only in one");
		}
		// the rip and the throw never drive Veyr into the scenery behind him
		Check(V3.find("SweepSingleByChannel(Hit, From, From - V3Axis * 400.f") != std::string::npos && V3.find("const float Back = FMath::Min(BackKeyed, V3BackRoom);") != std::string::npos,
			"v3 finisher: Veyr's drive-back is stopped at the room his capsule sweep finds behind him (1.0.43)");
		const std::string Anim = Read(Src + "/Private/LGAnim.cpp"), AnimI = Read(Src + "/Private/LGAnimInstance.cpp"), Tether = Read(Src + "/Private/LGTetherComponent.cpp");
		Check(Has(Rt, "lg.HammerFinisherV3\"), 1,") && Has(Rt, "HammerFinisher.bV3 = CVarHammerFinisherV3.GetValueOnGameThread() != 0;"), "v3 behind lg.HammerFinisherV3 (default 1); v2 stays the fallback");
		Check(Has(Rt, "if (HammerFinisher.bV3) { FinisherBeatV3(E); return; }") && Has(Rt, "TickFinisherV3(A, Real, Dt);"), "v3 takes the beats and the tick when on");
		const std::string Map = Read(Root + "/LastGod/Content/Data/AnimMapExtra.csv"), Map6 = Read(Root + "/LastGod/Content/Data/AnimMapV06.csv");
		int Missing = 0;
		for (const std::string& K : V3Keys())
		{
			const bool bVeyr = K.rfind("FinV_", 0) == 0;
			if (!(bVeyr ? Has(Map6, "\n" + K + "@Hollow,/Game/Characters/Finisher/A_" + K + ".A_" + K) : Has(Map, "\n" + K + ",/Game/Characters/Finisher/A_" + K + ".A_" + K))) { ++Missing; std::printf("    (no map row for %s)\n", K.c_str()); }
		}
		Check(Missing == 0 && V3Keys().size() == 18, "v3: all 18 paired clips mapped (Arin's in AnimMapExtra.csv, Veyr's as @Hollow in AnimMapV06.csv)");
		Check(Missing == 0, "v3: every clip's asset is in Content/Characters/Finisher");
		Check(Has(Anim, "LGAnim::IsFinisherLoop(Key) ? 2000 : 1") && Has(Anim, "Key.ToString().StartsWith(TEXT(\"FinA_\"))") && Has(Anim, "Live->bEnableAutoBlendOut = false;"), "v3: the strain loops loop in their montage; every clip of the scene holds its last frame (the playing instance's flag)");
		// the hammer's blows blend in over 0.1 s; the beatdown's blows but the last hold their last frame; the
		// montage's rate is the blow's (each clip played over its played length)
		Check(Has(Anim, "else if (K == TEXT(\"HM1b\") || K == TEXT(\"HM2b\") || K == TEXT(\"HM3b\")) In = 0.1f;"), "1.0.48 wiring: a chained blow (HM1b, HM2b, HM3b) blends in over 0.1 s");
		Check(Has(Anim, "bool HoldEnd(ACharacter* Who, FName Key)") && Has(Anim, "Inst->bEnableAutoBlendOut = false;") && Has(Read(Src + "/Public/LGAnim.h"), "LASTGOD_API bool HoldEnd(ACharacter* Who, FName Key);"), "1.0.48 wiring: LGAnim::HoldEnd turns off the playing clip's own auto blend-out");
		Check(Has(V3, "Cue(A, C.Arin, C.bLoop, V3ArinKey, HammerFinisher.PoundHoldsSwing());") && Has(V3, "Cue(this, C.Veyr, C.bLoop, V3VeyrKey, false);") && Has(V3, "if (bHold) LGAnim::HoldEnd(Who, K);"), "1.0.48 wiring: Arin's blows of the beatdown hold, but the last before the kill");
		Check(Has(V3, "const float Rate = LGAnim::Play(Who, K, Len, From);") && Has(V3, "H::V3ClipRate(Key)") && Has(Rt, "LGAnim::Play(this, FName(*Own), Seconds)") && Has(Rt, "HammerSwing(UTF8_TO_TCHAR(Ids[Ix]), H::Find(Ids[Ix])->Total)"), "1.0.48 wiring: both the beatdown and the fight play a blow over its played length, so its montage runs at its rate");
		Check(Has(V3, "SetViewTargetWithBlend(V3Cam.Get(), 0.f)") && Has(V3, "SetViewTargetWithBlend(A, bWon ? 0.6f : 0.25f)"), "v3: the scene's own lens, cut in on the catch, handed back after");
		Check(Has(Hud, "Arin->IsFinisherScene() ||") && Has(Touch, "A->IsFinisherScene() ||"), "v3: the play HUD and the buttons step back; the prompt alone stays");
		Check(Has(AnimI, "Proxy.In.CarryWrist[I] = FinWristCS[I];") && Has(V3, "Anim->FinWant[Hand] = Want;"), "v3: Arin's wrists held on the haft over the clips");
		Check(!Has(V3, "Stop->Freeze(") && !Has(V3, "SlowMotion(") && !Has(V3, "CustomTimeDilation = 0") && !Has(V3, "SetGamePaused"), "v3: no hit-stop, slow motion or pause anywhere in the scene");
		Check(Has(Read(Src + "/Private/LGSurgeFX.cpp"), "const bool bHide = Him && (Him->IsFinisherScene() || bScene);"), "v3: the Fury's glow is not drawn over the scene's close lens");
		// nor over a cutscene's shots
		Check(Has(Read(Src + "/Private/LGSurgeFX.cpp"), "const bool bScene = Mode && Mode->GetDirector() && Mode->GetDirector()->InCutscene();") && Has(Read(Src + "/Public/LGChapter.h"), "bool InCutscene() const { return CutsceneLeft > 0.f; }"),
			"the Fury's glow is hidden while the director plays a cutscene");
		Check(Has(V3, "Stop->Release(A, this);") && Has(V3, "SetGlobalTimeDilation(this, 1.f)") && !Has(V3, "SetGlobalTimeDilation(this, Scale)") && !Has(V3, "HammerFinisher.TimeScale()"), "v3: the scene only ever sets time whole, and lets go of a stop left over from the fight");
		Check(Has(Rt, "if (!HammerFinisher.PromptUp()) return false;") && Has(Rt, "HammerFinisher.AutoMissStep = CVarQAFinisherMiss.GetValueOnGameThread();") && Has(Rt, "Health->Heal(Health->GetMaxHealth() * H::MissHealShare)") && MissHealShare > 0.f && MissHealShare <= 0.05f, "v3: the prompt drawn while STRIKE is open in the rip; a miss costs Arin health and gives Veyr a little back; the bot can miss on purpose");
		Check(Has(V3, "A->ShowFinisherHammer(true, bWas ? &Was : nullptr);") && Has(V3, "LG::ShowSlots(B, { TEXT(\"M04_Hammer_skin04\") }, false);"), "v3: the swap: his hammer gone from his hands, the same hammer in Arin's, where it was");
		Check(Has(V3, "Own->CopyParameterOverrides(Src);") && Has(V3, "{ TEXT(\"Burn\"), TEXT(\"Flash\"), TEXT(\"Frost\") }) Own->SetScalarParameterValue(P, 0.f);") && !Has(V3, "A->GetHammerMesh()->SetMaterial(I, GetMesh()->GetMaterial(I));"), "v3: the hammer in Arin's hands wears its own copy of the look with the boss's burn, flash and frost cleared (Veyr's instance kept his last burn: an orange patch on Arin's back, tablet r58)");
		Check(Has(V3, "A->GrantHammer(true);") && Has(V3, "A->StartHammerCard();") && Has(V3, "ReceiveHit(Hit);"), "v3: he dies where he fell; the hammer is Arin's; the title card and lesson follow");
		// the staging: one floor, empty hands, the hammer kept in sight and in his hand, a lens with room
		Check(Has(V3, "SetV3Sink(FMath::Lerp(V3Sink, Want - H::V3VeyrSink(HammerFinisher),") && Has(Rt, "if (Kind == ELGFoeKind::Veyr && !bV3Scene && V3Sink != 0.f)"), "v3: one floor under the pair through the grapple; his own ground again after");
		Check(Has(V3, "A->SceneHands(true);") && Has(V3, "if (A) A->SceneHands(false);"), "v3: Arin's hands empty from the catch (the chains put away), back on a miss");
		Check(Has(Rt, "bHammerOut || bHammerFinGrip || (bHammerScene && FinisherFoe.IsValid())"), "v3: the hammer stays in his hand from the swap to the end of the scene");
		Check(Has(Rt, "if (bHammerScene && !bHammerFinGrip && !FinisherFoe.IsValid()) bHammerScene = false;"), "v3: the scene's hold on the hammer ends with the scene, so the shoulder rest engages in the session it was won in");
		// a hammer on screen on every frame of the steal (tablet: none from the rip to the leap, three seconds)
		Check(Has(Rt, "if (A && !bV3HammerWarmed) { bV3HammerWarmed = true; A->WarmFinisherHammer(); }") && Has(V3, "A->WarmFinisherHammer();"), "v3: Arin's copy of the hammer is made, hidden, before the scene: its shaders are compiled by the swap");
		{
			const size_t Spun = V3.find("case H::EEvent::Spun:"), Won = V3.find("case H::EEvent::Won:");
			const std::string Swap = Spun != std::string::npos && Won != std::string::npos && Won > Spun ? V3.substr(Spun, Won - Spun) : std::string();
			Check(!Swap.empty() && Has(Swap, "A->ShowFinisherHammer(true,") && Has(Swap, "bV3HammerLate = true;") && !Has(Swap, "}, false);"), "v3: the swap shows Arin's hammer and does not hide Veyr's on the same frame");
		}
		Check(Has(V3, "if (bV3HammerLate && A && A->GetHammerMesh() && A->GetHammerMesh()->IsVisible() && A->GetHammerMesh()->GetSceneProxy()) HideOwnHammerV3();"), "v3: Veyr's hammer is hidden only once Arin's is being drawn");
		Check(Has(V3, "if (bV3HammerLate) { if (bWon) HideOwnHammerV3(); bV3HammerLate = false; }") && Has(V3, "bV3HammerLate = false;\n\t\tif (A) A->ShowFinisherHammer(false);"), "v3: a scene that ends with the swap half done leaves one hammer: Arin's on a win, Veyr's on a miss");
		Check(Has(Rt, "Scale = FMath::Lerp(FinScale, Scale, W);") && Has(Rt, "FMath::SmoothStep(0.f, 1.f, FMath::Clamp(HammerSettleT / HammerSettle, 0.f, 1.f))"), "v3: the hammer eases from Veyr's size to Arin's and never below it");
		Check(Has(V3, "UMaterialInterface* His = GetMesh()->GetMaterial(I);") && Has(V3, "A->GetHammerMesh()->SetMaterial(I, Own ? Own : His);"), "v3: the hammer keeps its look as it changes hands");
		Check(Has(V3, "lg.HammerV3Side") && Has(V3, "SweepSingleByObjectType(Hit, From, Pos,") && Has(V3, "Y * (FMath::Sin(Yaw) * V3Side)"), "v3: the lens kept out of walls and ground, mirrored to the clearer side");
		Check(Has(V3, "|| HammerCardT >= 0.f;"), "v3: the buttons and the play HUD stay back until the title card has gone");
		Check(Has(Rt, "if (HammerFinisher.bAuto) return;"), "a bot's run is passed by the auto thumb alone (its attack presses do not pass prompts)");
		// the bodies are the clips' alone (run f5: a carry wanted before the scene held both wrists at his sides, 40 to 80 cm off the haft)
		Check(Has(Tether, "if (Hero->IsFinisherScene())\n\t{\n\t\tAnim->CarryWanted[Hand] = 0.f;"), "v3: the carry lets go of Arin's wrists for the scene");
		Check(Has(AnimI, "bFootIK && bGrounded && !bSceneClips") && Has(V3, "SceneClips(this, true);") && Has(V3, "SceneClips(A, true);") && Has(V3, "SceneClips(this, false);") && Has(V3, "SceneClips(A, false);"), "v3: no foot IK under the scene's clips, on either body; back after");
		Check(Has(Hud, "Arin->IsCinematic() || Arin->IsFinisherScene() || Arin->IsMenuOpen()) return;\n\tif (const ALGGameMode* Mode = GetWorld()->GetAuthGameMode<ALGGameMode>(); Mode && Mode->GetDirector() && Mode->GetDirector()->InCutscene()) return;\n\tif (PC->PlayerCameraManager && PC->PlayerCameraManager->FadeAmount > 0.4f) return;\n\tDrawLensCue(PC, Arin);") && Has(Hud, "!Touch->IsSimpleLayout() || !Arin || Arin->IsCinematic() || Arin->IsFinisherScene()"), "v3: no target corners and no pull bracket over the scene");
		Check(!Has(V3, "ShowBossRing("), "v3: no telegraph ring drawn under the kill");
		Check(Has(V3, "if (bNew || !LGAnim::IsActive(Who, K))") && Has(V3, "const float From = bNew || bLoop ? 0.f : FMath::Clamp(At, 0.f,") && Has(V3, "LGAnim::Play(Who, K, Len, From)"), "v3: a clip cut by anything else starts again from where the beat is (runs f4 and f6: the catch cut a third of a second in)");
		Check(Has(Tether, "if (!bVisible)\n\t{") && Has(Tether, "GripTurn[H] = FMath::FInterpTo(GripTurn[H], 0.f, Dt, 14.f);\n\t\t\t\t\tAnim->GripAxisWeight[H] = GripTurn[H];") && Has(Tether, "Anim->CarryWanted[H] = 0.f;\n\t\t\t\t\tAnim->CarryFall[H] = 0.08f;\n\t\t\t\t\tbWristInit[H] = false;\n\t\t\t\t}\n\t\treturn;"), "the fists' turn onto the brands' handles and the carry both let go while the chains are put away: the hammer follows his wrist, his arms the clip");
		Check(Has(V3, "the ground rises %.0f cm left") && Has(V3, "RCost > LCost + 25.f ? 1.f : -1.f"), "v3: the lens's side weighs walls and rising ground");
		Check(V3.find("SweepSingleByObjectType(Hit, From, Pos,") < V3.find("Pos.Z = FMath::Max(Pos.Z, Hit.ImpactPoint.Z + 40.f);"), "v3: the lens is pulled in before it is lifted over the ground");
		Check(V3ShrinkAt > V3SwapAt + 0.1f && V3ShrinkAt + V3ShrinkSeconds < V3RipSeconds, "v3: the hammer comes down to the fight's size inside the rip, after it has changed hands");
		{
			// he beats the giant with the giant's hammer: 1.7 m of it to the scene's end, his own 1.2 m after. The mesh
			// from its grip bone: the spike's tip 169 cm, the middle of the head 72, the pommel 138 the other way; his body is
			// drawn at 1.12, his own hold is 38 cm down the haft at 0.35
			const float Body = 1.12f, Own = 0.35f * Body, Big = Own * FightSize(1.f), Hold = 38.f * Body, BigHold = Hold * FightGrip(1.f);
			Check(FightSize(0.f) == 1.f && FightGrip(0.f) == 1.f && Big * 307.f > 160.f && Big * 307.f < 180.f && Own * 307.f < 125.f, "the giant's hammer: 1.7 m in the beatdown and the killing blow; every other use his own 1.2 m");
			Check(std::fabs((BigHold + 72.f * Big) - (Hold + 72.f * Own)) < 5.f, "the giant's hammer: the middle of its head within 5 cm of where the clips were keyed to strike");
			{
				// how deep the overhead blow's spike goes: his right wrist 71 cm over his ground line, the haft 52 degrees down as it lands and 55 at
				// the lowest (HM3's keys 0.65 and 0.88 s; measured on the posed bodies: 28 and 32 cm at this size, 15 and 18 at his own)
				auto Under = [](float Far, float Deg) { return Far * std::sin(Deg * 3.14159265f / 180.f) - 71.f; };
				const float Far = BigHold + 169.f * Big, FarOwn = Hold + 169.f * Own;
				Check(std::fabs(Under(FarOwn, 52.f) - 15.f) < 1.5f && std::fabs(Under(FarOwn, 55.f) - 18.f) < 1.5f, "the giant's hammer: the depth is reckoned as it was measured at his own size");
				Check(Under(Far, 52.f) > 26.f && Under(Far, 52.f) < 29.f && Under(Far, 55.f) < 33.f, "the giant's hammer: the overhead blow's spike ends under the snow, 28 cm as it lands and never more than 33 (15 and 18 at his own size)");
			}
			// (the rest: nothing of it in him as the overhead blow lands, but on the way there 17 cm of it go through his chest for a few pictures,
			// and up to 15 in the leap: measured on the posed bodies with it standing 43 cm out behind his wrist. Longer goes deeper)
			Check(138.f * Big - BigHold > 35.f && 138.f * Big - BigHold < 44.f, "the giant's hammer: the longer rest stands no further out behind his fists than was measured");
			const float LeftBig = OwnGripL(38.f, 0.35f, 1.f) * Big, LeftOwn = V3ArinOwnGripL * Own;
			Check(std::fabs(OwnGripL(38.f, 0.35f, 0.f) - V3ArinOwnGripL) < 0.01f && std::fabs((BigHold - LeftBig) - (Hold - LeftOwn)) < 0.5f && BigHold - LeftBig > 24.f, "the giant's hammer: his two fists as far apart on it as on his own (27 cm: they do not run into each other)");
			Check(Has(V3, "FVector(0.f, A->HammerGripL(), 0.f)") && Has(Rt, "FMath::Lerp(H::V3ArinOwnGripL, H::OwnGripL(-HammerData.Offset[1], HammerData.Scale, HammerFight), W)"), "wiring: the left fist goes there as the hammer comes down to that size, not in one picture");
			// (and that placing is a test's switch: in the game the clips alone hold it there, keyed 24 cm of the body from the right fist, the same 27 as drawn)
			Check(std::fabs(24.f * Body - (BigHold - LeftBig)) < 1.f && Has(V3, "CVarV3Hands(TEXT(\"lg.HammerV3Hands\"), 0,") && Has(V3, "(stays off. The clips hold the left hand on the haft themselves"), "the giant's hammer: the clips hold his left fist where it belongs on it, the hand placing stays off");
			bool bDown = true;
			for (int I = 1; I <= 20; ++I) bDown = bDown && FightSize(I / 20.f) >= FightSize((I - 1) / 20.f) && FightGrip(I / 20.f) <= FightGrip((I - 1) / 20.f);
			Check(bDown, "the giant's hammer: from the one size to the other without a jump back");
			Check(!FightSizeEases(true, 1) && !FightSizeEases(true, 3) && !FightSizeEases(false, 1) && FightSizeEases(false, 3) && FightSizeEases(false, 2) && FightSizeEases(false, 0),
				"the giant's hammer: it comes down to his own only after the scene, on its way to his shoulder or his back, never in his fist");
			Check(Has(Rt, "H::FightSizeEases(bHammerFinGrip || bHammerScene || FinisherFoe.IsValid(), HammerSlot))"), "wiring: swung at once after the kill it stays the giant's to the end of the string, title card or not");
			Check(V3ShoulderSeconds >= RestRise && V3ShoulderSeconds <= RestRise + RestSettle + 0.05f, "the giant's hammer: down to his own while the move to his shoulder lasts");
			const std::string Hero = Read(Src + "/Public/LGCharacter.h");
			Check(Has(Hero, "HammerSettleT = 0.f; HammerFight = 1.f; }") && Has(Hero, "float HammerFight = 0.f;") && Has(Hero, "return HammerData.Scale * LGCore::Hammer::FightSize(HammerFight);"), "wiring: only the rip of Veyr's finisher makes it the fight's size; a hero made new (a load) has his own");
			Check(!Has(Rt, "FVector(HammerData.Scale) *") && !Has(Rt, "Inv.GetLocation() * HammerData.Scale)") && !Has(Read(Src + "/Private/LGDarshanRuntime.cpp"), "HammerSize()"), "wiring: hand, shoulder and back draw it at one size (HammerSize); laid before the murti, when it is, never at the fight's");
			const size_t End = V3.find("void ALGEnemy::EndFinisherV3("), Lost = V3.find("if (!bWon && A && A->bHammerScene)", End);
			Check(End != std::string::npos && Lost != std::string::npos && Has(V3.substr(Lost, 400), "}, true);") && Has(V3.substr(Lost, 400), "A->ShowFinisherHammer(false);"), "wiring: Arin falling in the scene leaves the hammer to Veyr, not in his own fist at the fight's size");
			const size_t Show = V3.find("void ALGCharacter::ShowFinisherHammer(");
			Check(Show != std::string::npos && Has(V3.substr(Show, 400), "HammerFight = 0.f;"), "wiring: a miss or a new try starts from his own size");
		}
		bool bLeft = true, bNear = true;
		for (EShot3 Sh : { EShot3::Catch, EShot3::Struggle, EShot3::Twist, EShot3::Tug, EShot3::Rip, EShot3::Ready, EShot3::Kill })
			for (float T = 0.f; T <= 3.f; T += 0.5f)
			{
				const Shot3 K = V3ShotParams(Sh, T, V3PairCm);
				bLeft = bLeft && K.Yaw < 0.f && K.Yaw > -180.f;
				bNear = bNear && K.Dist >= 150.f && K.Dist <= 960.f && K.Fov >= 45.f && K.Fov <= 72.f;
			}
		Check(bLeft && bNear, "v3: every shot from Arin's left as staged, 1.5 to 9.6 m off the pair, 45 to 72 degrees wide");
		Check(V3ShotParams(EShot3::Kill, 1.f, V3PairCm).Dist <= 900.f, "v3: the kill's shot near enough to read the blow on a phone");
		// the hammer carried and swung (lg.HammerBack, lg.HammerSwings)
		Check(Has(Rt, "lg.HammerBack\"), 1,") && Has(Rt, "CarryHammer(Dt);") && Has(Rt, "static const FName Back(TEXT(\"spine_05\"));"), "the hammer rides on his back while put away (lg.HammerBack, default 1)");
		Check(Has(Rt, "MakeFromYX(-Axis, FVector(0.f, -1.f, 0.f))") && Has(Rt, "lg.HammerBackUp"), "on his back the head is up behind his right shoulder (the grip bone's -Y end), the pommel at his left hip");
		Check(Has(Rt, "lg.HammerRest\"), 1,") && Has(Rt, "bHand ? (HammerRests() ? 3 : 1)") && Has(Rt, "bool ALGCharacter::HammerRestGrip(FVector& Wrist, FVector& Pommel) const") && Has(Tether, "Hero->HammerRestGrip(RestWrist, RestPommel)"),
			"drawn and his hands free, the hammer rests on his right shoulder and his right wrist is held on its grip (lg.HammerRest, default 1)");
		Check(Has(Rt, "if (HammerCombo.Busy() || HammerCombo.bCharging || (Combo && Combo->GetCurrentMove())) return false;"), "a blow takes the hammer off his shoulder into his hand");
		Check(Has(V3, "TransformPosition(FVector(0.f, -150.f, 0.f))") && Has(V3, "FX->Spawn(TEXT(\"hit\"), Blow"), "v3: the blow's flash where the hammer's head meets him");
		Check(!Has(V3, "ALGBurnFlame"), "v3: no additive sphere at the blow (it drew as a ball in front of him)");
		Check(Has(V3, "if (V3KillTruck == 0.f && !Sees(Pos))") && !Has(V3, "{ 0.f, 220.f") && Has(V3, "Pos += X * V3KillTruck;") && Has(V3, "V3KillTruck = 0.f;"), "v3: the kill's lens moves along the pair's line when something stands between it and his fall, and starts each scene where the shot puts it");
		Check(V3LandAt > V3KillAt + 0.8f && V3LandAt < V3WonSeconds - 0.4f && Has(V3, "T0 < H::V3LandAt && HammerFinisher.T >= H::V3LandAt") && Has(V3, "FX->Spawn(TEXT(\"shockwave\"), Land"), "v3: where the thrown giant lands the snow goes up, once, before the scene ends");
		{
			const std::string Ch = Read(Src + "/Private/LGCharacter.cpp");
			Check(!Has(Rt, "LaunchCharacter(GetActorForwardVector() * 180.f") && Has(Rt, "Move->Velocity = GetActorForwardVector().GetSafeNormal2D() * 180.f;"), "hammer: the step into a blow stays on the ground (a launch let the landing's clip replace the swing)");
			Check(Has(Ch, "!Combo->IsAttacking() && !HammerCombo.Busy()) LGAnim::Play(this, bHardLanding") && Has(Ch, "!Combo->IsAttacking() && !HammerCombo.Busy() && RoarLeft"), "hammer: no fall pose and no landing clip over a hammer blow");
			Check(Has(Ch, "const bool bArmoured = HammerCombo.Busy();") && Has(Ch, "if (!bArmoured && LGAnim::Play(this, ReactionFor(Dir, false), 0.5f)"), "hammer: a hit taken mid-swing does not replace the swing with a flinch (the blow carries through)");
		}
		{
			// a button let go while the finisher has the face buttons is let go (a charge or a guard held at the catch
			// stayed held after the scene)
			const std::string Ch = Read(Src + "/Private/LGCharacter.cpp");
			const size_t Fin = Ch.find("Fin && Fin->InFinisher() && A != TEXT(\"IA_Pause\")"), Scene = Ch.find("if (bCinematic)", Fin == std::string::npos ? 0 : Fin);
			Check(Fin != std::string::npos && Scene != std::string::npos && Has(Ch.substr(Fin, Scene - Fin), "if (!bPressed) LetGoHeld(A);"), "the finisher lets a released button go (LetGoHeld) before it returns");
			const size_t Let = Ch.find("void ALGCharacter::LetGoHeld(const FString& A)");
			const std::string Body = Let == std::string::npos ? std::string() : Ch.substr(Let, 700);
			Check(Has(Body, "Combo->ReleaseLight();") && Has(Body, "Combo->ReleaseHeavy();") && Has(Body, "Guard(false);") && Has(Body, "bSprintHeld = false;") && Has(Body, "bJumpHeld = false;"), "LetGoHeld ends the light and heavy holds, the guard, the run and the jump");
		}
		Check(Has(V3, "bFill = !FApp::IsGame();") && Has(V3, "bFill ? NewObject<UPointLightComponent>(V3Cam, TEXT(\"V3Fill\")) : nullptr"), "v3: the scene's fill light is not made on a phone (a movable light costs it the light grid)");
		Check(Has(Rt, "lg.HammerSwings\"), 1,") && Has(Rt, "LGAnim::Play(this, FName(*Own), Seconds) <= 0.f) LGAnim::Play(this, Clip, Seconds);"), "the hammer's own blows behind lg.HammerSwings (default 1), the old clips the fallback");
		int NoSwing = 0;
		for (const char* K : { "HM1", "HM2", "HM3", "HMS" })
			if (!Has(Map, std::string(K) + "b,/Game/Characters/Finisher/A_FinA_" + K + ".A_FinA_" + K)) ++NoSwing;
		Check(NoSwing == 0, "the hammer's four own blows mapped (HM1b..HMSb)");
	}
	std::printf("hammer: %d checks, %d failed\n", Checks, Failures);
	return Failures == 0 ? 0 : 1;
}
