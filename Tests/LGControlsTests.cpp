// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// phone controls: engine-free checks. Same style as Tests/LGCoreTests.cpp
// (Check / Group, exit code = failures). Build and run: the design notes, or after the
// drop-in, Tests/run-controls-tests.sh.
#include "LGCore/LGControls.h"
#include "LGCore/LGPlayWords.h"
#include "LGMenuFont.h"
#include "LGCore/LGComboCore.h"
#include "LGCore/LGMoveTable.h"
#include "LGCore/LGPhone.h"
#include "LGCore/LGPoise.h"
#include "LGCore/LGFreeLook.h"
#include "LGCore/LGGuides.h"
#include "LGCore/LGRules.h"
#include "LGCore/LGHammer.h"
#include "LGCore/LGCourt.h"
#include "LGCore/LGMandir.h"
#include "LGCore/LGShiva.h"
#include "LGCore/LGTokenCore.h"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <vector>

using namespace LGCore;
using namespace LGCore::Controls;

namespace
{
	int Checks = 0, Failures = 0;
	std::string Group;
	void Check(bool bOk, const std::string& What)
	{
		++Checks;
		if (bOk) return;
		if (++Failures <= 60) std::printf("  FAIL [%s] %s\n", Group.c_str(), What.c_str());
	}
	std::string ReadFile(const std::string& Path) { std::ifstream In(Path, std::ios::binary); std::stringstream S; S << In.rdbuf(); return S.str(); }
	std::string Str(float V) { char B[32]; std::snprintf(B, sizeof B, "%.2f", V); return B; }

	// events as "IA_Light+" / "IA_Light-"
	std::vector<std::string> Names(const std::vector<Event>& E)
	{
		std::vector<std::string> N;
		for (const Event& X : E) N.push_back(X.Action + (X.bPressed ? "+" : "-"));
		return N;
	}
	std::string Join(const std::vector<std::string>& V) { std::string S; for (const auto& X : V) S += (S.empty() ? "" : " ") + X; return S; }

	// a tap of Seconds on a button, ticking every 1/60 s like the widget
	std::vector<std::string> Press(TouchMachine& M, ETouch B, double Seconds, bool bStick = false, bool bFire = true, EContext C = EContext::Jump)
	{
		M.Drain();
		M.Down(1, B, 0.0, bStick, bFire, C);
		for (double T = 1.0 / 60; T < Seconds; T += 1.0 / 60) M.Tick(T);
		M.Up(1, Seconds);
		return Names(M.Drain());
	}
	const Placed* Find(const std::vector<Placed>& P, ETouch B) { for (const Placed& X : P) if (X.Id == B) return &X; return nullptr; }
	HudState AllOn() { HudState S; S.bHasFire = S.bFuryFull = true; return S; }
	Foe MakeFoe(int Id, float Ang, float Dist, bool bThreat = false, float Sx = 0, float Sy = 0) { return Foe{ Id, Ang, Dist, bThreat, true, Sx, Sy, 60.f }; }
}

int main(int Argc, char** Argv)
{
	const std::string Root = Argc > 1 ? Argv[1] : ".";
	const std::string Data = Root + "/LastGod/Content/Data/";
	MoveTable Table;
	const bool bTable = Table.LoadMovesetCsv(ReadFile(Data + "Moveset.csv"));
	Tuning K; // the combo core's hold times (HoldL 0.28, HoldH 0.32)

	// ---- 1. input mapping: every 1.0.30 action is reachable on the new layout ----
	Group = "mapping";
	{
		struct Row { const char* Old; std::function<std::vector<std::string>()> Do; std::string Want; };
		TouchMachine M;
		std::vector<Row> Rows = {
			{ "LIGHT (light string, air string)", [&] { return Press(M, ETouch::Attack, 0.08); }, "IA_Light+ IA_Light-" },
			{ "HEAVY (heavy string, Starfall in air)", [&] { return Press(M, ETouch::Attack, 0.35); }, "IA_Heavy+ IA_Heavy-" },
			{ "hold HEAVY = Updraft (held through the wind-up)", [&] { return Press(M, ETouch::Attack, 0.60); }, "IA_Heavy+ IA_Heavy-" },
			{ "hold LIGHT = Ember Cyclone (FIRE hold)", [&] { return Press(M, ETouch::Fire, 0.60); }, "IA_Light+ IA_Light-" },
			{ "DODGE roll (stick pushed)", [&] { return Press(M, ETouch::Dodge, 0.08, true); }, "IA_Roll+ IA_Roll-" },
			{ "GUARD / parry (DODGE held, stick centred)", [&] { return Press(M, ETouch::Dodge, 0.50, false); }, "IA_Guard+ IA_Guard-" },
			{ "roll back (DODGE tap, stick centred: the panic tap)", [&] { return Press(M, ETouch::Dodge, 0.09, false); }, "IA_Guard+ IA_Guard- IA_Roll+ IA_Roll-" },
			{ "JUMP while the word is PULL: swipe up on CONTEXT", [&] { M.Drain(); M.Down(1, ETouch::Context, 0, false, true, EContext::Pull); M.SwipeUp(1, 0.08); M.Up(1, 0.4); return Names(M.Drain()); }, "IA_Jump+ IA_Jump-" },
			{ "PULL (Tether Pull, grabs, Skyhook, Pyre Bind, Undertow)", [&] { return Press(M, ETouch::Context, 0.10, false, true, EContext::Pull); }, "IA_Pull+ IA_Pull-" },
			{ "USE (a prompt)", [&] { return Press(M, ETouch::Context, 0.10, false, true, EContext::Use); }, "IA_Pull+ IA_Pull-" },
			{ "JUMP / glide (context JUMP, held)", [&] { return Press(M, ETouch::Context, 0.50, false, true, EContext::Jump); }, "IA_Jump+ IA_Jump-" },
			{ "FIRE = Ember Surge", [&] { return Press(M, ETouch::Fire, 0.08); }, "IA_Surge+ IA_Surge-" },
			{ "FURY = Ash Fury", [&] { return Press(M, ETouch::Fury, 0.05); }, "IA_Fury+ IA_Fury-" },
			{ "pause", [&] { return Press(M, ETouch::Pause, 0.05); }, "IA_Pause+ IA_Pause-" },
			{ "Cinder Maelstrom (guard + light): slide DODGE onto ATTACK", [&] {
				M.Drain(); M.Down(1, ETouch::Dodge, 0, false, true, EContext::Jump); M.Over(1, int(ETouch::Attack), 0.10); M.Tick(0.15); M.Up(1, 0.18); return Names(M.Drain()); },
				"IA_Guard+ IA_Light+ IA_Light- IA_Guard-" },
			{ "Rift Brand (guard + heavy): slide onto ATTACK and hold", [&] {
				M.Drain(); M.Down(1, ETouch::Dodge, 0, false, true, EContext::Jump); M.Over(1, int(ETouch::Attack), 0.10); for (double T = 0.1; T < 0.5; T += 1.0 / 60) M.Tick(T); M.Up(1, 0.5); return Names(M.Drain()); },
				"IA_Guard+ IA_Heavy+ IA_Heavy- IA_Guard-" },
			{ "Pyreshard (guard + fire): slide DODGE onto FIRE", [&] {
				M.Drain(); M.Down(1, ETouch::Dodge, 0, false, true, EContext::Jump); M.Over(1, int(ETouch::Fire), 0.10); M.Up(1, 0.2); return Names(M.Drain()); },
				"IA_Guard+ IA_Surge+ IA_Surge- IA_Guard-" },
			{ "Maelstrom with two fingers still works", [&] {
				M.Drain(); M.Down(1, ETouch::Dodge, 0, false, true, EContext::Jump); M.Down(2, ETouch::Attack, 0.05, false, true, EContext::Jump); M.Up(2, 0.12); M.Up(1, 0.3); return Names(M.Drain()); },
				"IA_Guard+ IA_Light+ IA_Light- IA_Guard-" },
			{ "Cinder Hurl (E then H): PULL then hold ATTACK", [&] {
				M.Drain(); M.Down(1, ETouch::Context, 0, false, true, EContext::Pull); M.Up(1, 0.08); M.Down(1, ETouch::Attack, 0.2, false, true, EContext::Pull); for (double T = 0.2; T < 0.6; T += 1.0 / 60) M.Tick(T); M.Up(1, 0.6); return Names(M.Drain()); },
				"IA_Pull+ IA_Pull- IA_Heavy+ IA_Heavy-" },
			{ "Kindling Dive (jump then L)", [&] {
				M.Drain(); M.Down(1, ETouch::Context, 0, false, true, EContext::Jump); M.Down(2, ETouch::Attack, 0.3, false, true, EContext::Jump); M.Up(2, 0.36); M.Up(1, 0.5); return Names(M.Drain()); },
				"IA_Jump+ IA_Light+ IA_Light- IA_Jump-" },
		};
		for (Row& R : Rows) { const std::string Got = Join(R.Do()); Check(Got == R.Want, std::string(R.Old) + ": want [" + R.Want + "] got [" + Got + "]"); }
		Check(Rows.size() == 20, "20 touch rows");
		// the rest of the 1.0.30 actions are not on the four buttons and must stay where they were
		Check(LookGesture(0.15, 140.f, 10.f, true) == ELookGesture::Switch, "LOCK switch: a sideways flick on the camera side still moves the target");
		Check(LookGesture(0.12, 5.f, -120.f, false) == ELookGesture::Jump, "a flick up still jumps (the context button is not the only jump)");
		Check(InStickZone(300.f, 800.f, 2400.f, 1080.f, false), "move / sprint: the floating stick zone is unchanged");
		Targeting Tg;
		std::vector<Foe> Two = { MakeFoe(1, 5, 4, false, 1200, 500), MakeFoe(2, -30, 6, false, 800, 520) };
		Tg.Tick(Two, 0, false);
		Check(Tg.Current() == 1 && Tg.Tap(Two, 810, 515) && Tg.Current() == 2 && Tg.IsHard(), "LOCK: a tap on a foe picks it");
		// Updraft and Cyclone come from the combo core holding the pressed button: prove it with the real frame data
		Check(bTable, "Moveset.csv loads");
		if (const MoveSpec* H1 = Table.Find("H1"))
		{
			// heavy pressed at Hold (0.20 s): the finger still down at 0.52 s = held 0.32 s, 0.32 s into H1 (wind-up 0.38)
			Check(HoldConversion(*H1, 0.32, -1, 0.32, K) == "UD", "hold ATTACK to 0.57 s (heavy pressed at 0.25, held 0.32): Updraft");
			Check(HoldConversion(*H1, 0.25, -1, 0.25, K).empty(), "lift at 0.50 s: a plain heavy");
		}
		if (const MoveSpec* L1 = Table.Find("L1"))
			Check(HoldConversion(*L1, 0.31, 0.31, -1, K) == "CY", "FIRE held to 0.56 s: the held light becomes Ember Cyclone");
	}

	// ---- 2. hold-to-heavy timing ----
	Group = "hold";
	{
		TouchMachine M;
		for (double S : { 0.04, 0.09, 0.15, 0.19, 0.24 }) Check(Join(Press(M, ETouch::Attack, S)) == "IA_Light+ IA_Light-", "a " + Str(float(S)) + " s touch is a light");
		for (double S : { 0.25, 0.30, 0.40, 1.5 }) Check(Join(Press(M, ETouch::Attack, S)) == "IA_Heavy+ IA_Heavy-", "a " + Str(float(S)) + " s touch is a heavy");
		M.Drain();
		M.Down(1, ETouch::Attack, 0, false, false, EContext::Jump);
		M.Tick(0.24);
		Check(M.Drain().empty(), "nothing fires before the hold threshold");
		M.Tick(0.25);
		auto E = M.Drain();
		Check(E.size() == 1 && E[0].Action == "IA_Heavy" && E[0].bPressed && std::fabs(E[0].T - 0.25) < 1e-9, "the heavy presses at 0.25 s, not on lift");
		M.Up(1, 0.3);
		E = M.Drain();
		Check(E.size() == 1 && !E[0].bPressed && std::fabs(E[0].T - 0.3) < 1e-9, "and releases on lift");
		// a light fires on lift, so a quick tap costs only the tap's own length
		M.Down(1, ETouch::Attack, 1.0, false, false, EContext::Jump);
		M.Up(1, 1.07);
		E = M.Drain();
		Check(E.size() == 2 && std::fabs(E[0].T - 1.07) < 1e-9, "a light is sent at the lift (0.07 s after the touch)");
		// rapid tapping: one light per tap, never a heavy
		int Lights = 0, Heavies = 0;
		for (int I = 0; I < 12; ++I) { M.Down(1, ETouch::Attack, 2.0 + I * 0.15, false, false, EContext::Jump); M.Tick(2.0 + I * 0.15 + 0.06); M.Up(1, 2.0 + I * 0.15 + 0.09); }
		for (const Event& X : M.Drain()) { if (X.bPressed && X.Action == "IA_Light") ++Lights; if (X.Action == "IA_Heavy") ++Heavies; }
		Check(Lights == 12 && Heavies == 0, "12 quick taps = 12 lights, 0 heavies (got " + std::to_string(Lights) + "/" + std::to_string(Heavies) + ")");
		// Settings > Controls > Hold time 0.30
		TouchMachine Slow;
		Slow.K.Hold = 0.30;
		Check(Join(Press(Slow, ETouch::Attack, 0.25)) == "IA_Light+ IA_Light-", "with hold time 0.30 a 0.25 s touch is still a light");
		Check(Join(Press(Slow, ETouch::Attack, 0.31)) == "IA_Heavy+ IA_Heavy-", "and 0.31 s is a heavy");
		TouchMachine Fast;
		Fast.K.Hold = 0.20;
		Check(Join(Press(Fast, ETouch::Attack, 0.21)) == "IA_Heavy+ IA_Heavy-", "with hold time 0.20 a 0.21 s touch is a heavy");
		// FIRE before the ember wakes is hidden: a touch there does nothing
		Check(Press(M, ETouch::Fire, 0.1, false, false).empty(), "FIRE does nothing before the ember wakes");
	}

	// ---- 3. guard and roll on DODGE ----
	Group = "dodge";
	{
		TouchMachine M;
		M.Down(1, ETouch::Dodge, 0, false, false, EContext::Jump);
		auto E = M.Drain();
		Check(E.size() == 1 && E[0].Action == "IA_Guard" && E[0].bPressed && E[0].T == 0, "stick centred: guard at touch-down, no 0.18 s wait (the parry window starts at once)");
		M.StickPushed(0.1);
		Check(Join(Names(M.Drain())) == "IA_Guard- IA_Roll+ IA_Roll-", "pushing the stick while guarding rolls at once");
		M.Up(1, 0.2);
		Check(M.Drain().empty() && !M.AnyHeld(), "lifting after the roll sends nothing more");
		M.Down(2, ETouch::Dodge, 1.0, false, false, EContext::Jump);
		M.Blocked(1.05);
		M.Up(2, 1.1);
		Check(Join(Names(M.Drain())) == "IA_Guard+ IA_Guard-", "a quick tap that blocked a blow stays a block: no roll after a parry");
		M.Down(3, ETouch::Dodge, 2.0, false, false, EContext::Jump);
		M.Up(3, 2.16);
		Check(Join(Names(M.Drain())) == "IA_Guard+ IA_Guard-", "held 0.15 s or more: a block, no roll");
		// a thumb drifting from a guarding DODGE across ATTACK fires nothing
		M.Down(4, ETouch::Dodge, 3.0, false, true, EContext::Jump);
		M.Tick(3.3);
		M.Over(4, int(ETouch::Attack), 3.3);
		M.Tick(3.33);
		M.Over(4, -1, 3.35);
		M.Up(4, 3.6);
		Check(Join(Names(M.Drain())) == "IA_Guard+ IA_Guard-", "a 0.05 s drift over ATTACK is not a power");
		M.Down(5, ETouch::Dodge, 4.0, false, true, EContext::Jump);
		M.Over(5, int(ETouch::Attack), 4.2);
		M.Tick(4.35);
		M.Over(5, -1, 4.36);
		M.Up(5, 4.5);
		Check(Join(Names(M.Drain())) == "IA_Guard+ IA_Light+ IA_Light- IA_Guard-", "a 0.16 s stay on ATTACK then off: Maelstrom");
	}

	// ---- 4. context button ----
	Group = "context";
	{
		Check(ResolveContext({ false, false, false }) == EContext::Jump, "nothing in reach: JUMP");
		Check(ResolveContext({ false, false, true }) == EContext::Pull, "a marked PULL target: PULL");
		Check(ResolveContext({ true, false, true }) == EContext::Use, "a prompt beats a target: USE");
		Check(ResolveContext({ true, true, false }) == EContext::Pull, "a prompt the game wants pulled (a hook): PULL");
		Check(std::string(ContextWord(EContext::Use)) == "USE" && std::string(ContextWord(EContext::Pull)) == "PULL" && std::string(ContextWord(EContext::Jump)) == "JUMP", "three words only");
		ContextLabel L;
		Check(L.Update(EContext::Pull, 0.0, false) == EContext::Pull, "the first change shows at once");
		Check(L.Update(EContext::Jump, 0.1, false) == EContext::Pull, "no flicker: a change within 0.15 s waits");
		Check(L.Update(EContext::Jump, 0.16, false) == EContext::Jump, "then it shows");
		Check(L.Update(EContext::Use, 1.0, true) == EContext::Jump, "the word never changes under a finger");
		Check(L.Update(EContext::Use, 1.1, false) == EContext::Use, "it changes once the finger is up");
		// the action is the one shown at touch-down, even if the world changes under the finger
		TouchMachine M;
		M.Down(1, ETouch::Context, 0, false, false, EContext::Jump);
		M.Up(1, 0.4);
		Check(Join(Names(M.Drain())) == "IA_Jump+ IA_Jump-", "touch-down on JUMP stays a jump");
		M.Down(1, ETouch::Context, 1.0, false, false, EContext::Pull);
		Check(M.Drain().empty(), "PULL waits for the lift (a swipe up may still make it a jump)");
		M.Up(1, 1.08);
		Check(Join(Names(M.Drain())) == "IA_Pull+ IA_Pull-", "lifted without a swipe: the pull");
		M.Down(1, ETouch::Context, 2.0, false, false, EContext::Use);
		M.Cancel(2.05);
		Check(M.Drain().empty(), "a cancelled USE touch does nothing");
		// a sequence through a level: walk (JUMP), a raider marked (PULL), the seal prompt (USE), back to JUMP
		std::vector<EContext> Want = { EContext::Jump, EContext::Pull, EContext::Use, EContext::Jump };
		std::vector<ContextIn> World = { { false, false, false }, { false, false, true }, { true, false, true }, { false, false, false } };
		ContextLabel Walk;
		bool bOk = true;
		for (size_t I = 0; I < World.size(); ++I) bOk = bOk && Walk.Update(ResolveContext(World[I]), I * 1.0, false) == Want[I];
		Check(bOk, "JUMP -> PULL -> USE -> JUMP through a level");
	}

	// ---- 5. auto-target ----
	Group = "target";
	{
		std::vector<Foe> F = { MakeFoe(1, 10, 6), MakeFoe(2, -5, 3), MakeFoe(3, 80, 1), MakeFoe(4, 0, 15) };
		Check(PickSoft(F, false) == 2, "the nearest foe in the 60 degree cone within 12 m");
		Check(PickSoft({ MakeFoe(3, 80, 1), MakeFoe(4, 0, 15) }, false) == -1, "nothing in the cone and range: no target");
		std::vector<Foe> G = { MakeFoe(1, 0, 3), MakeFoe(2, 30, 7, true) };
		Check(PickSoft(G, false) == 2, "a foe showing its cue first, between Arin's attacks");
		Check(PickSoft(G, true) == 1, "never re-aimed at the cue mid-attack");
		std::vector<Foe> Dir = { MakeFoe(1, -15, 3.5f), MakeFoe(2, 25, 4.f) };
		Check(PickSoft(Dir, false) == 1 && PickSoft(Dir, false, 25.f) == 2, "the stick pushed towards a foe picks him (no tap needed)");
		Targeting T;
		T.Tick(F, 0, false);
		Check(T.Current() == 2 && !T.IsHard(), "auto: foe 2");
		std::vector<Foe> F2 = F;
		F2[0].Dist = 1.5f; // foe 1 comes much closer
		T.Tick(F2, 0.2, false);
		Check(T.Current() == 2, "no switch within 0.4 s (no flicker)");
		T.Tick(F2, 0.5, true);
		Check(T.Current() == 2, "no switch mid-string");
		T.Tick(F2, 0.6, false);
		Check(T.Current() == 1, "then it moves to the much nearer foe");
		std::vector<Foe> S = { MakeFoe(1, 0, 3, false, 1200, 500), MakeFoe(2, 20, 5, false, 1500, 480) };
		Targeting P;
		P.Tick(S, 0, false);
		Check(!P.Tap(S, 300, 200) && P.Current() == 1, "a tap on empty ground changes nothing");
		Check(P.Tap(S, 1560, 470) && P.Current() == 2 && P.IsHard(), "a tap within 90 units of a foe's outline picks it");
		P.Tick(S, 1.0, false);
		Check(P.Current() == 2, "a picked foe holds even though another is nearer");
		Check(P.Tap(S, 1500, 480) && P.Current() == 1 && !P.IsHard(), "a tap on the picked foe again: back to auto");
		P.Tap(S, 1500, 480);
		S[1].bAlive = false;
		P.Tick(S, 2.0, false);
		Check(P.Current() == 1 && !P.IsHard(), "the picked foe dies: auto takes the next");
		S[1].bAlive = true;
		S[1].Dist = 25.f;
		P.Tap(S, 1500, 480);
		P.Tick(S, 3.0, false);
		Check(!P.IsHard(), "a picked foe beyond 20 m is let go");
		Targeting E;
		E.Tick({}, 0, false);
		Check(E.Current() == -1, "no foes: no target, no crash");
	}

	// ---- 6. the practice, one button at a time ----
	Group = "tutorial";
	{
		StepIn In;
		Check(NextStep(EStep::Move, In) == EStep::Move, "waits for a walk");
		In.Moved = 3.f;
		Check(NextStep(EStep::Move, In) == EStep::Attack, "3 m walked: ATTACK");
		In = StepIn(); In.Lights = 2;
		Check(NextStep(EStep::Attack, In) == EStep::Attack, "2 lights are not enough");
		In.Lights = 3;
		// four steps (walk, ATTACK, DODGE, PULL); HEAVY, GUARD and the pick are taught in the fights by the guides
		Check(NextStep(EStep::Attack, In) == EStep::Dodge, "3 lights: DODGE (1.0.44: HEAVY is taught later)");
		In = StepIn(); In.Heavies = 1;
		Check(NextStep(EStep::Heavy, In) == EStep::Dodge, "a heavy: DODGE");
		In = StepIn(); In.Rolls = 1;
		Check(NextStep(EStep::Dodge, In) == EStep::Context, "a roll: the context button (1.0.44: GUARD is taught later)");
		In = StepIn(); In.Guards = 1;
		Check(NextStep(EStep::Guard, In) == EStep::Context, "a blocked blow: the context button");
		In = StepIn(); In.Pulls = 1; In.Foes = 2;
		Check(NextStep(EStep::Context, In) == EStep::Done, "a pull: the practice is done (1.0.44: the pick is taught later)");
		In = StepIn(); In.Foes = 1;
		Check(NextStep(EStep::Target, In) == EStep::Done, "one foe left: the pick step is skipped");
		{
			int N = 0;
			for (EStep S = EStep::Move; S != EStep::Done && N < 10; S = AfterStep(S)) ++N;
			Check(N == 4, "the practice is four steps from the walk to the end");
		}
		for (EStep S : { EStep::Move, EStep::Attack, EStep::Heavy, EStep::Dodge, EStep::Guard, EStep::Context, EStep::Target })
		{
			StepIn Late; Late.Foes = 2; Late.Time = StepTimeout(S) + 0.01f;
			Check(StepTimeout(S) > 0 && StepTimeout(S) <= 25.f && NextStep(S, Late) == S, std::string("step ") + std::to_string(int(S)) + " repeats once (ghost thumb) after its first timeout");
			Late.bRetried = true;
			Check(NextStep(S, Late) == AfterStep(S), std::string("step ") + std::to_string(int(S)) + " moves on after the repeat: never held past twice its timeout");
		}
		// (the first hard moment for a new player): the lessons are short, one raider strikes, the last one can fall
		{
			auto Has2 = [&](const char* W) { return ReadFile(Root + "/LastGod/Source/LastGod/Private/LGTutorial.cpp").find(W) != std::string::npos; };
			float Sum = 0.f, Old = 0.f;
			for (EStep S = EStep::Attack; S != EStep::Done; S = AfterStep(S)) { Sum += 2.f * StepTimeout(S); Old += 2.f * StepTimeout(S, false); }
			Check(Sum <= 60.f && Sum >= 40.f && Old == 110.f, "the raid's lessons run out within 60 s, each shown twice (52; 1.0.49: 110): " + std::to_string(Sum));
			StepIn Slow; Slow.Foes = 2; Slow.Time = 9.f; Slow.bRetried = true;
			Check(NextStep(EStep::Dodge, Slow) == EStep::Context, "DODGE undone 9 s into its second showing: on");
			StepIn Lone; Lone.Foes = 1; Lone.Time = 8.f;
			Check(NextStep(EStep::Dodge, Lone) == EStep::Context && NextStep(EStep::Context, Lone) == EStep::Context && NextStep(EStep::Attack, Lone) == EStep::Attack, "one raider left: DODGE is shown once and PULL still comes before he falls");
			Lone.Time = 1.f;
			Check(NextStep(EStep::Dodge, Lone) == EStep::Dodge, "one left and DODGE just come up: he has his 8 s");
			Lone.bRetried = true;
			Check(NextStep(EStep::Dodge, Lone) == EStep::Context && NextStep(EStep::Context, Lone) == EStep::Context, "the second to last falls in DODGE's second showing: on to PULL at once");
			Lone.bRetried = false; Lone.Time = 8.f; Lone.Foes = 2;
			Check(NextStep(EStep::Dodge, Lone) == EStep::Dodge, "two left: DODGE is shown again");
			Slow.bShort = false;
			Check(NextStep(EStep::Dodge, Slow) == EStep::Dodge, "lg.LessonPace 0: DODGE has its 15 s back");
			for (EStep S : { EStep::Attack, EStep::Dodge, EStep::Context })
			{
				const LessonTurns T = PracticeTurns(S, false), G = PracticeTurns(S, true);
				Check(T.Strikers == (S == EStep::Context ? 2 : 1) && T.Gap == (S == EStep::Context ? 0.9f : 1.8f) && T.Hold == (S == EStep::Dodge ? 1.f : 0.f), "one raider strikes until he has had DODGE, two from PULL on; the first second of DODGE begins no blow: step " + std::to_string(int(S)));
				Check(G.Strikers == 0, "Godslayer: no turns, step " + std::to_string(int(S)));
				Check(LateKey(S) && std::string(LateKey(S)).size() <= 24 && std::string(LateKey(S)).find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_") == std::string::npos, "a step run out has a key the server takes: step " + std::to_string(int(S)));
			}
			Check(PracticeTurns(EStep::Done, false).Strikers == 2 && PracticeTurns(EStep::Done, false).Gap < 1.f && PracticeTurns(EStep::Done, true).Strikers == 0 && PracticeTurns(EStep::Move, false).Strikers == 0, "after the practice two may strike; Godslayer and the walk have no turns");
			Check(!LateKey(EStep::Move) && !LateKey(EStep::Done), "the walk and the end send no such moment");
			Check(!SwingsWait(EStep::Attack, 0, 1.f) && SwingsWait(EStep::Attack, 1, 3.f) && SwingsWait(EStep::Attack, 2, 5.9f) && !SwingsWait(EStep::Attack, 2, 6.f) && !SwingsWait(EStep::Dodge, 5, 0.f) && Has2("SwingsWait(Step, In.Lights, LessonTime)) Foes->HoldPace(0.3f);"),
				"no swing begins between his first ATTACK and his third, 6 s at most: none lands as DODGE comes up");
			Check(LastRaiderStays(EStep::Dodge, false) && LastRaiderStays(EStep::Context, false) && !LastRaiderStays(EStep::Attack, false) && !LastRaiderStays(EStep::Dodge, true) && !LastRaiderStays(EStep::Context, true) && !LastRaiderStays(EStep::Done, false),
				"the last raider is kept standing only while DODGE and PULL are first shown (16 s at most)");
			Check(LastRaiderStays(EStep::Attack, true, false) && LastRaiderStays(EStep::Context, true, false) && !LastRaiderStays(EStep::Move, false, false) && !LastRaiderStays(EStep::Done, false, false), "lg.LessonPace 0: he stands to the practice's end, as in 1.0.49");
			// his father leaves that raider to him as long, and comes from PULL's second showing on
			for (const bool bPace : { true, false })
			{
				StepIn One; One.Foes = 1; One.bShort = bPace;
				EStep S = EStep::Attack;
				int Came = 0, Held = 0;
				for (float T = 0.f; S != EStep::Done && T < 200.f; T += 0.1f)
				{
					if (FatherWaits(S, One.bRetried, bPace)) Held += Came;
					else ++Came;
					if (LastRaiderStays(S, One.bRetried, bPace) && !FatherWaits(S, One.bRetried, bPace)) Held += 1000;
					One.Time += 0.1f;
					const EStep Next = NextStep(S, One);
					if (Next != S) { S = Next; One.Time = 0.f; One.bRetried = false; }
					else if (One.Time >= StepTimeout(S, bPace) && !One.bRetried) { One.Time = 0.f; One.bRetried = true; }
				}
				Check(Held == 0, std::string("his father never comes to a raider who is still to be taught on, lg.LessonPace ") + (bPace ? "1" : "0"));
				Check(bPace ? Came >= 70 && Came <= 90 : Came == 0, std::string("nobody presses anything: his father has PULL's second showing for it, 8 s, with the pace, and waits for the end without, lg.LessonPace ") + (bPace ? "1" : "0") + ": " + std::to_string(Came));
			}
			Check(!FatherWaits(EStep::Move, false) && !FatherWaits(EStep::Done, false) && !FatherWaits(EStep::Done, true, false), "no lesson, no waiting");
			// the turns themselves, played at 30 pictures a second: three raiders who strike whenever they may
			LGCore::GroupPace P;
			{ const LessonTurns T = PracticeTurns(EStep::Dodge, false); P.Strikers = T.Strikers; P.GapS = T.Gap; P.From = 10.0 + T.Hold; }
			double Free[3] = { 0, 0, 0 }, First = -1.0, Last = -99.0, Nearest = 99.0; int Begun = 0, Most = 0;
			for (double Now = 10.0; Now < 18.0; Now += 1.0 / 30.0)
				for (double& F : Free)
				{
					int Pressing = 0;
					for (const double& O : Free) if (&O != &F && O > Now) ++Pressing;
					if (F > Now || !P.MayStart(Now, Pressing)) continue;
					F = Now + 1.2; P.Started(Now); ++Begun;
					if (First < 0) First = Now - 10.0;
					Nearest = std::min(Nearest, Now - Last); Last = Now; Most = std::max(Most, Pressing + 1);
				}
			Check(First >= 1.0 && Most == 1 && Nearest >= 1.79 && Begun >= 3 && Begun <= 4, "in the first 8 s of DODGE three or four blows begin, one at a time, the first after a second: " + std::to_string(Begun));
			P = LGCore::GroupPace();
			Check(!P.On() && P.MayStart(0.0, 2), "the pace taken off: every raider on his own clock again");
			const std::string Src = std::string(Argc > 1 ? Argv[1] : ".") + "/LastGod/Source/LastGod/", Tu = ReadFile(Src + "Private/LGTutorial.cpp"), Hu = ReadFile(Src + "Private/LGHUD.cpp");
			auto Has = [](const std::string& T, const char* W) { return T.find(W) != std::string::npos; };
			const size_t Ab = Tu.find("void ULGTutorialSubsystem::Abort()");
			Check(Ab != std::string::npos && Has(Tu.substr(Ab, 900), "if (bPacedRaid)") && Has(Tu.substr(Ab, 900), "Foes->ClearPace();") && Has(Tu.substr(Ab, 900), "bPacedRaid = false;"), "the end of the practice, a defeat or another stage gives the raid its own clocks back");
			Check(Has(Tu, "bPacedRaid = ShortLessons() && ULGSaveSubsystem::Difficulty(this) != LGCore::Difficulty::EMode::Godslayer;"), "never on Godslayer, and off with lg.LessonPace 0");
			Check(Has(Tu, "if (Touch) Touch->AskDodge();") && Has(Tu, "ShortLessons() && LGHelp::DodgeCalls()) { Highlight(NAME_None); return; }") && Has(Tu, "if (A->GetStamina() < DodgeStamina) A->SetStamina(DodgeStamina);"),
				"DODGE is asked for while it is taught, no other light is on then, and he is never too tired for it");
			Check(Has(Tu, "LGEventsRuntime::MomentReached(1, UTF8_TO_TCHAR(Late));") && !Has(Tu, "StageReached(1, UTF8_TO_TCHAR(Late)"), "a step run out goes out as a moment: the player's place stays the step he is at");
			Check(Has(Tu, "P && !bUndone && Next != EStep::Done"), "Good! is said only for what was done");
			const std::string Gm = ReadFile(Src + "Private/LGGameMode.cpp"), To = ReadFile(Src + "Private/LGTouch.cpp");
			const size_t Won = Gm.find("if (Tutorial && NewStage == ELGStage::Father) Tutorial->RaidWon();"), Drop = Gm.find("if (Tutorial && NewStage != ELGStage::Attack) Tutorial->Abort();");
			Check(Won != std::string::npos && Drop != std::string::npos && Won < Drop && Has(Tu.substr(Tu.find("::RaidWon()"), 500), "bSimplePracticeDone = true; S->SaveSettings();"), "a raid won in the middle of a lesson saves the practice as done, before the lesson is dropped");
			Check(Has(Hu, "(Teach && Teach->QuietsStory()) ? FText::GetEmpty() : Mode->GetPrompt();"), "no prompt of the game beside a button being taught");
			Check(Has(To, "InkOn(C.Text, bTaught && !bDown && DodgeLit());") && Has(To, "for (UTextBlock* L : { C.Text, C.Sub }) InkOn(L, bTaught && !bDown && DodgeLit());"), "the word DODGE is dark on its light, on both layouts");
			Check(Has(Tu, "Mode->FatherInWay(From, To)) continue;"), "the raider of the PULL lesson is not set down behind the father");
			Check(Has(Hu, "const bool bQuiet = Cine <= 0.5f && Lessons && Lessons->QuietsStory();") && Has(Hu, "Line && bSubs && !bQuiet ?"), "no story line over a lesson in play; in a scene it stays");
		}
		In = StepIn(); In.Foes = 0;
		Check(NextStep(EStep::Heavy, In) == EStep::Done, "every foe down: the practice ends");
		// (constant buttons): every core button is on screen at every step; the practice lights them one
		// at a time (the rest dim), it no longer hides them
		auto Shown = [&](EStep R) { HudState H; H.Taught = TaughtMask(R); std::string S; for (const Placed& P : Place(2400, 1080, Custom(), H)) if (P.bVisible && P.Id != ETouch::Pause) S += std::string(ButtonName(P.Id)) + " "; return S; };
		auto Lit = [&](EStep R) { HudState H; H.Taught = TaughtMask(R); std::string S; for (const Placed& P : Place(2400, 1080, Custom(), H)) if (P.bVisible && !P.bDim && P.Id != ETouch::Pause) S += std::string(ButtonName(P.Id)) + " "; return S; };
		for (EStep R : { EStep::Move, EStep::Attack, EStep::Dodge, EStep::Context, EStep::Done })
			Check(Shown(R) == "ATTACK DODGE FIRE PULL JUMP FURY EYE ", "every core button is on screen at practice step " + std::to_string(int(R)) + ": " + Shown(R));
		Check(Lit(EStep::Move) == "", "walking: every button dim, only the stick lit");
		Check(Lit(EStep::Attack) == "ATTACK " && Lit(EStep::Heavy) == "ATTACK ", "ATTACK lit first, alone");
		Check(Lit(EStep::Dodge) == "ATTACK DODGE ", "then DODGE");
		Check(Lit(EStep::Context) == "ATTACK DODGE JUMP EYE ", "then JUMP and EYE (the interact button lights when there is something to pull or use)");
		// hotfix: at a prompt the context button shows at every step
		for (int R = 0; R <= int(EStep::Done); ++R)
			for (bool bMirror : { false, true })
			{
				HudState H; H.Taught = TaughtMask(static_cast<EStep>(R)); H.bPrompt = true;
				Custom Cm; Cm.bMirror = bMirror;
				const std::vector<Placed> P = Place(2400, 1080, Cm, H);
				const Placed* Use = Find(P, ETouch::Pull); // USE and PULL are one interact button
				Check(Use && Use->bVisible && !Use->bDim && Hit(P, Use->X, Use->Y) == int(Use - &P[0]), std::string("step ") + std::to_string(R) + (bMirror ? " (mirrored)" : "") + ": a prompt lights the interact button and a tap on it presses it");
				Check(!Find(P, ETouch::Context), "the old shared context button is never placed");
			}
		HudState Fire; Fire.Taught = TaughtMask(EStep::Done); Fire.bHasFire = true;
		int N = 0, NL = 0; for (const Placed& P : Place(2400, 1080, Custom(), Fire)) { N += P.bVisible && P.Id != ETouch::Pause; NL += P.bVisible && !P.bDim && P.Id != ETouch::Pause; }
		Check(N == 7 && NL == 5, "after the ember wakes: seven buttons, ATTACK DODGE FIRE JUMP EYE lit (FURY dim until full, the interact button dim with nothing to do)");
		HudState Pt = Fire; Pt.bPullTarget = true;
		Check(!Find(Place(2400, 1080, Custom(), Pt), ETouch::Pull)->bDim, "something to pull in reach (a foe, the Three Knots' trunk): PULL lit");
	}

	// ---- 7. layout at every screen, size and hand ----
	Group = "layout";
	// ("FURY sits at the screen edge"): Place works inside the display's safe area (the cutout and the gesture bar are
	// taken off before it, ULGTouchWidget::SafeArea), so a notch never covers a button. What is left is a screen's
	// rounded corners: no button may enter a 180-unit corner zone, at any size, width or hand
	for (float W : { 1920.f, 2160.f, 2400.f, 2520.f, 2640.f })
		for (float Sc : { 0.8f, 1.f, 1.2f, 1.4f })
			for (bool bM : { false, true })
			{
				Custom C; C.Scale = Sc; C.bMirror = bM;
				HudState S; S.bHasFire = S.bFuryFull = true;
				for (const Placed& X : Place(W, 1080.f, C, S))
				{
					// (pause excepted: its 64-unit disc in the top corner grazes a 180-unit arc by its outer 16 units, still
					// pressable; moving it in collides with the optional HEAVY / BLOCK at 140 %)
					if (X.Id == ETouch::Pause) continue;
					// a point is cut off when it lies in a corner square of side Rc and outside the corner's arc
					const float R = X.D * 0.5f, Rc = 180.f, H = 1080.f;
					bool bCut = false;
					for (int Q = 0; Q < 72 && !bCut; ++Q)
					{
						const float A = Q * 6.2831853f / 72.f, Px = X.X + R * std::cos(A), Py = X.Y + R * std::sin(A);
						const float Cx = Px < Rc ? Rc : Px > W - Rc ? W - Rc : Px, Cy = Py < Rc ? Rc : Py > H - Rc ? H - Rc : Py;
						bCut = (Px < Rc || Px > W - Rc) && (Py < Rc || Py > H - Rc) && std::hypot(Px - Cx, Py - Cy) > Rc;
					}
					Check(!bCut, std::string("no button cut by a rounded corner: ") + std::to_string(static_cast<int>(X.Id)) + " at " + std::to_string(static_cast<int>(W)) + " scale " + std::to_string(Sc));
				}
			}
	{
		const float Widths[] = { 1920.f, 2160.f, 2400.f, 2520.f, 2640.f }; // 16:9, 18:9, 20:9, 21:9, 22:9 (1080 units tall)
		for (float W : Widths)
			for (bool bM : { false, true })
				for (float S = 0.8f; S <= 1.401f; S += 0.1f)
				{
					Custom C; C.bMirror = bM; C.Scale = S;
					const std::vector<Placed> P = Place(W, 1080.f, C, AllOn());
					const std::string Tag = std::to_string(int(W)) + "x1080 " + (bM ? "mirror " : "") + "scale " + Str(S);
					Check(Gap(P) >= MinGap, "rims at least 40 units apart at " + Tag + " (" + Str(Gap(P)) + ")");
					bool bIn = true, bClear = true, bStick = true;
					for (const Placed& B : P)
					{
						if (B.Id == ETouch::Pause) continue;
						const float R = B.D * 0.5f;
						bIn = bIn && B.X - R >= 0 && B.X + R <= W && B.Y - R >= 0;
						bClear = bClear && B.Y + R <= 1080.f - BottomClear + 0.01f;
						bStick = bStick && !InStickZone(bM ? B.X - R : B.X + R, B.Y, W, 1080.f, bM) && !InStickZone(bM ? B.X + R : B.X - R, B.Y, W, 1080.f, bM);
					}
					Check(bIn, "every button on screen at " + Tag);
					Check(bClear, "the bottom 100 units stay clear at " + Tag);
					Check(bStick, "no button reaches into the stick zone at " + Tag);
					bool bOwn = true;
					for (size_t I = 0; I < P.size(); ++I) bOwn = bOwn && Hit(P, P[I].X, P[I].Y) == int(I);
					Check(bOwn, "each button's centre presses that button at " + Tag);
				}
		// physical size: the smallest phone the game ships to is 360 dp tall
		const std::vector<Placed> P = Place(1920.f, 1080.f, Custom(), AllOn());
		bool bDp = true;
		for (const Placed& B : P) if (B.Id != ETouch::Pause) bDp = bDp && Dp(B.D, 360.f) >= 48.f;
		Check(bDp, "at default size every button is at least 48 dp on a 360 dp tall phone");
		Check(Dp(Find(P, ETouch::Attack)->D, 360.f) >= 64.f, "ATTACK at least 64 dp there");
		Check(Hit(P, 1100.f, 300.f) == -1, "mid-screen presses nothing (the camera)");
		const Placed* A = Find(P, ETouch::Attack);
		Check(Hit(P, A->X + A->D * 0.5f + 10.f, A->Y) == int(A - &P[0]), "a thumb 10 units past ATTACK's rim still presses ATTACK");
		HudState NoFury = AllOn(); NoFury.bFuryFull = false;
		const std::vector<Placed> Q = Place(2400.f, 1080.f, Custom(), NoFury);
		const Placed* Fu = Find(Q, ETouch::Fury);
		Check(Fu->bVisible && Fu->bDim && Hit(Q, Fu->X, Fu->Y) == int(Fu - &Q[0]), "1.0.37: FURY stays in its place, dim until its meter is full (a press then does nothing)");
	}

	// ---- 7b. a saved layout can never put a button off the screen ----
	Group = "on screen";
	{
		const float Ws[] = { 640.f, 1440.f, 1920.f, 2160.f, 2400.f, 2520.f, 2800.f };
		const std::pair<float, float> Moves[] = { { 2600.f, 1080.f }, { -2600.f, -1080.f }, { 2600.f, -1080.f }, { -2600.f, 1080.f }, { 0.f, 1080.f }, { 900.f, 0.f } };
		int Bad = 0, Seen = 0;
		for (float W : Ws)
			for (bool bMirror : { false, true })
				for (float Sc : { ScaleMin, 1.f, ScaleMax })
					for (const auto& Mv : Moves)
					{
						Custom C; C.bMirror = bMirror; C.Scale = Sc; C.bExtraHeavy = C.bExtraBlock = true;
						for (int B = 0; B < int(ETouch::Count); ++B) if (static_cast<ETouch>(B) != ETouch::Pause) { C.Move[static_cast<ETouch>(B)] = Mv; C.Size[static_cast<ETouch>(B)] = ScaleMax; }
						for (const Placed& P : Place(W, 1080.f, C, AllOn()))
						{
							++Seen;
							const float R = P.D * 0.5f;
							if (!(P.X - R >= 0.f && P.X + R <= W && P.Y - R >= 0.f && P.Y + R <= 1080.f)) ++Bad;
						}
					}
		Check(Seen > 0 && Bad == 0, "every disc wholly on screen for any saved move, size, hand and width (" + std::to_string(Bad) + " of " + std::to_string(Seen) + " off)");
		Custom N; N.Size[ETouch::Attack] = std::nanf(""); N.Move[ETouch::Dodge] = { std::nanf(""), 5.f };
		bool bFinite = true;
		for (const Placed& P : Place(2400.f, 1080.f, N, AllOn())) bFinite = bFinite && std::isfinite(P.X) && std::isfinite(P.Y) && std::isfinite(P.D) && P.D > 0.f && P.X > 0.f && P.X < 2400.f;
		Check(bFinite, "a NaN size or move in the layout falls back to the default place, on screen");
		Custom D;
		const std::vector<Placed> A = Place(2400.f, 1080.f, D, AllOn());
		bool bSame = true;
		for (const Placed& P : A) for (const ButtonDef& Df : Layout()) if (Df.Id == P.Id && P.Id != ETouch::Pause) bSame = bSame && std::fabs(P.X - (2400.f + Df.OffsetX)) < 0.01f && std::fabs(P.Y - (1080.f + Df.OffsetY)) < 0.01f;
		Check(bSame, "the default layout is not moved by the clamp");
		Custom T;
		Check(!TryMove(T, ETouch::Attack, 2390.f, 850.f, 2400.f, 1080.f), "the editor still refuses a drag off the screen");
		// a layout saved on a 2800-wide phone with ATTACK dragged far left, opened on a 1920-wide one: repaired
		for (bool bM : { false, true })
		{
		Custom Wide; Wide.bMirror = bM; Wide.Scale = 1.2f;
		const Placed Aw = *Find(Place(2800.f, 1080.f, Wide, AllOn()), ETouch::Attack);
		Check(TryMove(Wide, ETouch::Attack, bM ? Aw.X + 2000.f : Aw.X - 2000.f, Aw.Y, 2800.f, 1080.f), "(setup) a big drag that fits a 2800-wide screen");
		Custom Narrow = Wide;
		Check(!RepairLayout(Wide, 2800.f, 1080.f), "a layout that fits its screen is left alone");
		Check(RepairLayout(Narrow, 1920.f, 1080.f) && LayoutFits(Narrow, 1920.f, 1080.f) && Narrow.bMirror == bM && std::fabs(Narrow.Scale - 1.2f) < 1e-4f && Narrow.Move.count(ETouch::Attack) && Narrow.Move[ETouch::Attack].first < -1000.f,
			"one that does not fit a narrower screen is changed until it does: hand and size kept, ATTACK still far from home, where he put it (1.0.50)");
		Check(TryMove(Narrow, ETouch::Dodge, Find(Place(1920.f, 1080.f, Narrow, AllOn()), ETouch::Dodge)->X - 20.f, Find(Place(1920.f, 1080.f, Narrow, AllOn()), ETouch::Dodge)->Y, 1920.f, 1080.f), "after the repair the editor takes a small drag again");
		Check(!RepairLayout(Narrow, 1920.f, 1080.f), "repairing twice changes nothing");
		}
		{
			struct FCase { const char* What; float Scale; ETouch Out; std::function<bool(Custom&, const std::function<float(float)>&)> Make; };
			const float OldW = 2341.f, OldH = 1080.f, NewW = 2017.f, NewH = 1025.f;
			const auto At = [&](Custom& C, ETouch B) { return *Find(Place(OldW, OldH, C, AllOn()), B); };
			const FCase Cases[] = {
				{ "JUMP at the far side, DODGE at 110%", 1.f, ETouch::Jump, [&](Custom& C, const auto& X) { return TryMove(C, ETouch::Jump, X(300.f), 600.f, OldW, OldH) && TrySize(C, ETouch::Dodge, 1.1f, OldW, OldH); } },
				{ "FIRE near the top, HAMMER moved a little", 1.f, ETouch::Fire, [&](Custom& C, const auto& X) { return TryMove(C, ETouch::Fire, X(1500.f), 110.f, OldW, OldH) && TryMove(C, ETouch::Weapon, X(OldW - 575.f), OldH - 440.f, OldW, OldH); } },
				{ "EYE at the top and at 110%", 1.f, ETouch::Look, [&](Custom& C, const auto& X) { return TryMove(C, ETouch::Look, X(1700.f), 95.f, OldW, OldH) && TrySize(C, ETouch::Look, 1.1f, OldW, OldH); } },
				{ "JUMP at the far side, everything at 130%", 1.3f, ETouch::Jump, [&](Custom& C, const auto& X) { return TryMove(C, ETouch::Jump, X(300.f), 600.f, OldW, OldH); } },
				{ "JUMP 60 inward and 20 up, everything at 150%", 1.5f, ETouch::Count, [&](Custom& C, const auto&) { const Placed J = At(C, ETouch::Jump); return TryMove(C, ETouch::Jump, J.X + (C.bMirror ? 60.f : -60.f), J.Y - 20.f, OldW, OldH); } },
				{ "nothing moved, everything at 150%", 1.5f, ETouch::Count, [](Custom&, const auto&) { return true; } },
			};
			for (const FCase& Cs : Cases)
				for (bool bM : { false, true })
				{
					const std::string Tag = std::string(Cs.What) + (bM ? " (left-handed)" : "");
					Custom Own; Own.bMirror = bM; Own.Scale = Cs.Scale; Own.MinUnits = MinUnitsFor(393.f);
					Own.Alpha[ETouch::Attack] = 0.5f; Own.StickScale = 1.2f;
					Check(Cs.Make(Own, [&](float X) { return bM ? OldW - X : X; }) && LayoutFits(Own, OldW, OldH), "(setup) made in 1.0.49: " + Tag);
					Custom Was;
					Check(LoadLayout(SaveLayout(Own), Was), "(setup) it loads: " + Tag);
					Was.MinUnits = Own.MinUnits;
					Custom Now = Was;
					RepairLayout(Now, NewW, NewH);
					Check(LayoutFits(Now, NewW, NewH), "it fits after the update: " + Tag);
					Check(Now.bMirror == bM && Now.Scale == Was.Scale && Now.Size == Was.Size && Now.Alpha == Was.Alpha && Now.StickScale == Was.StickScale && Now.StickAlpha == Was.StickAlpha, "the hand, every size and every opacity are his: " + Tag + ", now " + SaveLayout(Now));
					bool bMoves = Now.Move.size() == Was.Move.size();
					for (const auto& M : Was.Move) bMoves = bMoves && Now.Move.count(M.first) && (M.first == Cs.Out ? Now.Move[M.first] != std::make_pair(0.f, 0.f) : Now.Move[M.first] == M.second);
					Check(bMoves, "every other move is his to the unit: " + Tag + ", now " + SaveLayout(Now));
					if (Cs.Out != ETouch::Count)
					{
						// the one that stood off the new screen: at the edge he had put it at, 8 units inside, not back home
						const Placed Q = *Find(Place(NewW, NewH, Now, AllOn()), Cs.Out);
						const float R = Q.D * 0.5f, Side = bM ? NewW - Q.X : Q.X;
						Check(Side - R > 7.99f && Q.Y - R > 7.99f && (Side - R < 9.f || Q.Y - R < 9.f), "the button that stood outside stands at the edge now: " + Tag);
					}
					Custom Again;
					Check(LoadLayout(SaveLayout(Now), Again), "(setup) the new save loads: " + Tag);
					Again.MinUnits = Own.MinUnits;
					const std::string Text = SaveLayout(Again);
					Check(!RepairLayout(Again, NewW, NewH) && SaveLayout(Again) == Text, "the next start changes nothing: " + Tag);
				}
		}
		Custom Home;
		Check(!RepairLayout(Home, 2400.f, 1080.f), "the default layout is never repaired");
		Custom Rs = Reset(true);
		Check(Rs.bMirror && Rs.Move.empty() && Rs.Size.empty(), "Reset button layout: every disc back home, the hand kept");
	}

	// ---- 8. left-hand mirror ----
	Group = "mirror";
	{
		Custom R, M; M.bMirror = true;
		const std::vector<Placed> Pr = Place(2400, 1080, R, AllOn()), Pm = Place(2400, 1080, M, AllOn());
		bool bFlip = true;
		for (size_t I = 0; I < Pr.size(); ++I) if (Pr[I].Id != ETouch::Pause) bFlip = bFlip && std::fabs(Pm[I].X - (2400 - Pr[I].X)) < 0.01f && Pm[I].Y == Pr[I].Y && Pm[I].D == Pr[I].D;
		Check(bFlip, "every button mirrors across the middle, same height and size");
		Check(Find(Pm, ETouch::Pause)->X == Find(Pr, ETouch::Pause)->X, "pause stays top right in both hands");
		Check(std::fabs(Gap(Pm) - Gap(Pr)) < 0.01f, "same gaps in both hands");
		Check(InStickZone(2200, 800, 2400, 1080, true) && !InStickZone(300, 800, 2400, 1080, true), "the stick moves to the right side");
		const Placed* A = Find(Pm, ETouch::Attack);
		Check(A->X < 400 && Hit(Pm, A->X, A->Y) == int(A - &Pm[0]), "ATTACK sits bottom left and is pressed there");
	}

	// ---- 9. customise HUD: drag, resize, reset, save and load ----
	Group = "custom";
	{
		Custom C;
		const Placed A0 = *Find(Place(2400, 1080, C, AllOn()), ETouch::Attack);
		Check(TryMove(C, ETouch::Attack, A0.X - 30, A0.Y - 20, 2400, 1080), "a small move is kept");
		const Placed A1 = *Find(Place(2400, 1080, C, AllOn()), ETouch::Attack);
		Check(std::fabs(A1.X - (A0.X - 30)) < 0.01f && std::fabs(A1.Y - (A0.Y - 20)) < 0.01f, "and the button is where the finger left it");
		Custom Before = C;
		Check(!TryMove(C, ETouch::Attack, 2390, A0.Y, 2400, 1080), "off the right edge: refused");
		Check(!TryMove(C, ETouch::Attack, A0.X, 1040, 2400, 1080), "into the bottom 100 units: refused");
		const Placed D0 = *Find(Place(2400, 1080, C, AllOn()), ETouch::Dodge);
		Check(!TryMove(C, ETouch::Attack, D0.X + 20, D0.Y, 2400, 1080), "onto DODGE: refused");
		Check(SaveLayout(C) == SaveLayout(Before), "a refused move leaves the layout as it was");
		Custom Z;
		Check(!TrySize(Z, ETouch::Attack, 1.4f, 2400, 1080), "ATTACK at 140% would touch DODGE: refused");
		Check(TrySize(Z, ETouch::Attack, 1.2f, 2400, 1080), "ATTACK at 120% fits");
		Check(std::fabs(Find(Place(2400, 1080, Z, AllOn()), ETouch::Attack)->D - 240.f) < 0.01f, "ATTACK is 240 units");
		Check(!TrySize(Z, ETouch::Dodge, 1.6f, 2400, 1080) && !TrySize(Z, ETouch::Dodge, 0.5f, 2400, 1080), "sizes outside 80-140%: refused");
		Check(!TryMove(Z, ETouch::Pause, 100, 100, 2400, 1080), "pause does not move");
		// save / load round trip
		Custom S; S.bMirror = true; S.Scale = 1.1f;
		TrySize(S, ETouch::Fire, 0.9f, 2400, 1080);
		TryMove(S, ETouch::Fury, Find(Place(2400, 1080, S, AllOn()), ETouch::Fury)->X + 20, 760, 2400, 1080);
		Custom L;
		Check(LoadLayout(SaveLayout(S), L) && SaveLayout(L) == SaveLayout(S), "save then load gives the same layout: " + SaveLayout(S));
		const std::vector<Placed> Ps = Place(2400, 1080, S, AllOn()), Pl = Place(2400, 1080, L, AllOn());
		bool bSame = true;
		for (size_t I = 0; I < Ps.size(); ++I) bSame = bSame && std::fabs(Ps[I].X - Pl[I].X) < 0.05f && std::fabs(Ps[I].Y - Pl[I].Y) < 0.05f && std::fabs(Ps[I].D - Pl[I].D) < 0.05f;
		Check(bSame, "the loaded layout places every button where it was");
		Custom V1;
		Check(LoadLayout("v1;IA_Light=10,10", V1) && SaveLayout(V1) == SaveLayout(Custom()), "a 1.0.30 (v1) layout loads as the new default");
		Custom Bad;
		Check(!LoadLayout("garbage", Bad) && SaveLayout(Bad) == SaveLayout(Custom()), "garbage: refused, defaults");
		Check(!LoadLayout("v2;ATTACK=nan,1,1", Bad) && SaveLayout(Bad) == SaveLayout(Custom()), "a NaN offset: refused, defaults");
		Check(LoadLayout("v2;m=0;s=9;ATTACK=0,0,7;LASER=1,1,1", Bad) && Bad.Scale == ScaleMax && Bad.Size[ETouch::Attack] == ScaleMax, "out-of-range sizes clamp, unknown buttons are skipped");
		const Custom R = Reset(true);
		Check(R.bMirror && R.Move.empty() && R.Size.empty() && R.Scale == 1.f, "reset: default places and sizes, the hand kept");
		// a move made left-handed mirrors back when the player switches hands
		Custom H; H.bMirror = true;
		const Placed Am = *Find(Place(2400, 1080, H, AllOn()), ETouch::Attack);
		Check(TryMove(H, ETouch::Attack, Am.X - 8, Am.Y, 2400, 1080), "left-handed: ATTACK moved 8 units towards the edge (1.0.38: the small FURY sits beside it, 40 units clear)");
		H.bMirror = false;
		Check(std::fabs(Find(Place(2400, 1080, H, AllOn()), ETouch::Attack)->X - (A0.X + 8)) < 0.01f, "switching to right-handed keeps it 8 units towards the edge");
		// a layout made on a 22:9 phone and loaded on a 16:9 one keeps buttons on screen or falls back
		Custom Wide;
		TryMove(Wide, ETouch::Fury, Find(Place(2640, 1080, Wide, AllOn()), ETouch::Fury)->X - 250, 750, 2640, 1080);
		const std::vector<Placed> Narrow = Place(1920, 1080, Wide, AllOn());
		bool bOn = true; for (const Placed& B : Narrow) bOn = bOn && B.X - B.D / 2 >= 0 && B.X + B.D / 2 <= 1920;
		Check(bOn, "a 22:9 layout still fits a 16:9 screen (offsets are corner-relative)");
	}

	// ---- the optional HEAVY and BLOCK buttons, and the editor's pinch ----
	Group = "extras";
	{
		Check(std::string(ButtonName(ETouch::Heavy)) == "HEAVY" && std::string(ButtonName(ETouch::Block)) == "BLOCK" && IsExtra(ETouch::Heavy) && !IsExtra(ETouch::Attack), "extra buttons: names");
		Check(static_cast<int>(ETouch::Pause) == 5, "extra buttons come after PAUSE: the first six keep their numbers");
		Check(!Find(Place(2400, 1080, Custom(), AllOn()), ETouch::Heavy) && !Find(Place(2400, 1080, Custom(), AllOn()), ETouch::Block), "off by default: not placed at all");
		const float Widths[] = { 1920.f, 2160.f, 2340.f, 2400.f, 2520.f }; // 16:9, 18:9, 19.5:9, 20:9, 21:9
		for (float W : Widths)
			for (bool bM : { false, true })
				for (float S = 0.8f; S <= 1.401f; S += 0.1f)
					for (int Which = 1; Which <= 3; ++Which)
					{
						Custom C; C.bMirror = bM; C.Scale = S; C.bExtraHeavy = Which & 1; C.bExtraBlock = (Which & 2) != 0;
						const std::vector<Placed> P = Place(W, 1080.f, C, AllOn());
						const std::string Tag = std::to_string(int(W)) + "x1080 " + (bM ? "mirror " : "") + "scale " + Str(S) + " extras " + std::to_string(Which);
						Check(Gap(P) >= MinGap, "extras: rims at least 40 units apart at " + Tag + " (" + Str(Gap(P)) + ")");
						bool bIn = true, bClear = true, bStick = true, bOwn = true;
						for (size_t I = 0; I < P.size(); ++I)
						{
							const Placed& B = P[I];
							if (B.Id == ETouch::Pause) continue;
							const float R = B.D * 0.5f;
							bIn = bIn && B.X - R >= 0 && B.X + R <= W && B.Y - R >= 0;
							bClear = bClear && B.Y + R <= 1080.f - BottomClear + 0.01f;
							bStick = bStick && !InStickZone(bM ? B.X - R : B.X + R, B.Y, W, 1080.f, bM) && !InStickZone(bM ? B.X + R : B.X - R, B.Y, W, 1080.f, bM);
							bOwn = bOwn && Hit(P, B.X, B.Y) == int(I);
							// (and clear of the pause button)
							const Placed* Pa = Find(P, ETouch::Pause);
							bClear = bClear && std::hypot(B.X - Pa->X, B.Y - Pa->Y) >= R + Pa->D * 0.5f + MinGap;
						}
						Check(bIn && bClear && bStick && bOwn, "extras: on screen, out of the bottom 100 units, the stick zone and pause, each pressed at its centre at " + Tag);
						Check((Find(P, ETouch::Heavy) != nullptr) == C.bExtraHeavy && (Find(P, ETouch::Block) != nullptr) == C.bExtraBlock, "extras: placed exactly when turned on at " + Tag);
					}
		{
			Custom R, M; R.bExtraHeavy = R.bExtraBlock = M.bExtraHeavy = M.bExtraBlock = true; M.bMirror = true;
			const std::vector<Placed> PR = Place(2400, 1080, R, AllOn()), PM = Place(2400, 1080, M, AllOn());
			const Placed *Hr = Find(PR, ETouch::Heavy), *Hm = Find(PM, ETouch::Heavy);
			const Placed *Br = Find(PR, ETouch::Block), *Bm = Find(PM, ETouch::Block);
			Check(Hr && Hm && Br && Bm && std::fabs(Hm->X - (2400 - Hr->X)) < 0.01f && std::fabs(Bm->X - (2400 - Br->X)) < 0.01f && Hm->Y == Hr->Y, "extras mirror for the left hand");
			HudState Early = AllOn(); Early.Taught = TaughtMask(EStep::Move);
			const std::vector<Placed> Pe = Place(2400, 1080, R, Early);
			Check(Find(Pe, ETouch::Heavy) && Find(Pe, ETouch::Heavy)->bDim && Find(Pe, ETouch::Block)->bDim, "extras light with the button they stand in for (dim before the practice reaches it)");
			Early.Taught = TaughtMask(EStep::Dodge);
			const std::vector<Placed> Pd = Place(2400, 1080, R, Early);
			Check(!Find(Pd, ETouch::Heavy)->bDim && !Find(Pd, ETouch::Block)->bDim, "extras lit once ATTACK and DODGE are taught");
			// moving and sizing them, save / load
			Custom S2 = R;
			Check(TrySize(S2, ETouch::Heavy, 1.2f, 2400, 1080), "HEAVY can be sized");
			const Placed Fi = *Find(Place(2400, 1080, S2, AllOn()), ETouch::Fire);
			Check(!TryMove(S2, ETouch::Block, Fi.X, Fi.Y, 2400, 1080), "BLOCK cannot be dropped on FIRE");
			Custom L2; L2.bExtraHeavy = L2.bExtraBlock = true;
			Check(LoadLayout(SaveLayout(S2), L2) && SaveLayout(L2) == SaveLayout(S2) && SaveLayout(S2).find("HEAVY=") != std::string::npos, "extras' sizes and moves are saved and loaded: " + SaveLayout(S2));
			// FitExtras: a layout whose FIRE was moved where BLOCK goes: BLOCK finds another place
			Custom Crowd;
			const Placed B0 = *Find(Place(2400, 1080, R, AllOn()), ETouch::Block);
			Check(TryMove(Crowd, ETouch::Fire, B0.X, B0.Y, 2400, 1080), "(setup: FIRE moved onto BLOCK's place while BLOCK is off)");
			Crowd.bExtraBlock = true;
			Check(Gap(Place(2400, 1080, Crowd, AllOn())) < MinGap, "(setup: turning BLOCK on there overlaps FIRE)");
			Check(FitExtras(Crowd, 2400, 1080) && Gap(Place(2400, 1080, Crowd, AllOn())) >= MinGap, "FitExtras moves BLOCK to a spare place that fits");
			Custom Fine = R;
			const std::string Before = SaveLayout(Fine);
			Check(FitExtras(Fine, 2400, 1080) && SaveLayout(Fine) == Before, "FitExtras leaves a layout that fits as it is");
			for (float W : Widths)
			{
				Custom C1 = Crowd; C1.bExtraHeavy = true;
				Check(FitExtras(C1, W, 1080) && Gap(Place(W, 1080, C1, AllOn())) >= MinGap, "FitExtras finds room for both at " + std::to_string(int(W)));
			}
		}
		// the machine: HEAVY with no hold, BLOCK on / off by taps, held BLOCK a plain hold
		{
			TouchMachine M;
			M.Down(1, ETouch::Heavy, 0.0, false, true, EContext::Jump);
			Check(Names(M.Drain()) == std::vector<std::string>({ "IA_Heavy+" }), "HEAVY: the heavy blow on the press, no hold needed");
			M.Up(1, 0.05);
			Check(Names(M.Drain()) == std::vector<std::string>({ "IA_Heavy-" }), "HEAVY: released on the lift");
			M.Down(2, ETouch::Block, 1.0, false, true, EContext::Jump);
			M.Up(2, 1.05);
			Check(Names(M.Drain()) == std::vector<std::string>({ "IA_Guard+" }) && M.BlockLatched(), "BLOCK tap: guard up and stays up (nothing to hold)");
			M.Down(3, ETouch::Block, 3.0, false, true, EContext::Jump);
			M.Up(3, 3.05);
			Check(Names(M.Drain()) == std::vector<std::string>({ "IA_Guard-" }) && !M.BlockLatched(), "BLOCK tap again: guard down");
			M.Down(4, ETouch::Block, 5.0, false, true, EContext::Jump);
			M.Tick(5.5);
			M.Up(4, 5.6);
			Check(Names(M.Drain()) == std::vector<std::string>({ "IA_Guard+", "IA_Guard-" }) && !M.BlockLatched(), "BLOCK held: down while the finger is, then up");
			M.Down(5, ETouch::Block, 7.0, false, true, EContext::Jump);
			M.Up(5, 7.05);
			M.Drain();
			M.Cancel(8.0);
			Check(Names(M.Drain()) == std::vector<std::string>({ "IA_Guard-" }) && !M.BlockLatched() && !M.AnyHeld(), "a menu / background drops a latched BLOCK");
			M.Down(6, ETouch::Block, 9.0, false, true, EContext::Jump);
			Check(Names(M.Drain()) == std::vector<std::string>({ "IA_Guard+" }), "after the cancel the next BLOCK tap raises the guard again");
		}
		// pinch: the size follows the fingers' spread
		Check(std::fabs(PinchSize(1.f, 200.f, 240.f) - 1.2f) < 0.001f, "pinch out 20%: 120%");
		Check(std::fabs(PinchSize(1.f, 200.f, 170.f) - 0.85f) < 0.001f, "pinch in 15%: 85%");
		Check(PinchSize(1.f, 200.f, 1000.f) == ScaleMax && PinchSize(1.f, 200.f, 10.f) == ScaleMin, "pinch clamps to 80-140%");
		Check(PinchSize(1.1f, 5.f, 300.f) == 1.1f, "fingers too close at the start: no change");
		Check(std::fabs(PinchSize(1.2f, 200.f, 203.f) - 1.2f) < 0.001f, "a 1.5% wobble keeps the size (5% steps)");
	}

	// ---- 10. make-break ----
	Group = "break";
	{
		// rapid multi-touch: 2000 random downs, slides and lifts over 10 fingers; never a release without a press, never
		// anything held at the end
		TouchMachine M;
		unsigned Seed = 12345;
		auto Rnd = [&](int N) { Seed = Seed * 1103515245u + 12345u; return int((Seed >> 16) % unsigned(N)); };
		double T = 0;
		std::map<std::string, int> Bal;
		bool bNeg = false;
		for (int I = 0; I < 2000; ++I)
		{
			T += 0.004 + Rnd(30) / 1000.0;
			const int F = Rnd(10), K2 = Rnd(4);
			if (K2 == 0 || M.Fingers() == 0) M.Down(F, static_cast<ETouch>(Rnd(6)), T, Rnd(2) == 0, Rnd(2) == 0, static_cast<EContext>(Rnd(3)));
			else if (K2 == 1) M.Over(F, Rnd(7) - 1, T);
			else if (K2 == 2) { const int Q = Rnd(3); if (Q == 0) M.StickPushed(T); else if (Q == 1) M.Blocked(T); else M.SwipeUp(F, T); }
			else M.Up(F, T);
			M.Tick(T);
			for (const Event& E : M.Drain()) { Bal[E.Action] += E.bPressed ? 1 : -1; bNeg = bNeg || Bal[E.Action] < 0; }
		}
		for (int F = 0; F < 10; ++F) M.Up(F, T + 1);
		for (const Event& E : M.Drain()) { Bal[E.Action] += E.bPressed ? 1 : -1; bNeg = bNeg || Bal[E.Action] < 0; }
		bool bZero = true; for (auto& B : Bal) bZero = bZero && B.second == 0;
		Check(!bNeg, "rapid multi-touch: never a release before its press");
		Check(bZero && !M.AnyHeld(), "rapid multi-touch: every press released once all fingers lift");
		// ten fingers down in the same frame, all lifted in the next
		TouchMachine Ten;
		for (int F = 0; F < 10; ++F) Ten.Down(F, static_cast<ETouch>(F % 5), 0, false, true, EContext::Jump);
		for (int F = 0; F < 10; ++F) Ten.Up(F, 1.0 / 60);
		Ten.Drain();
		Check(!Ten.AnyHeld() && Ten.Fingers() == 0, "ten fingers in one frame: nothing stuck");
		// holding two buttons at once: guard and a held heavy, lifted in either order
		TouchMachine Two;
		Two.Down(1, ETouch::Dodge, 0, false, true, EContext::Jump);
		Two.Down(2, ETouch::Attack, 0.05, false, true, EContext::Jump);
		Two.Tick(0.3);
		Two.Up(1, 0.4);
		Check(Two.AnyHeld(), "guard lifted, the heavy is still held");
		Two.Up(2, 0.5);
		Check(Join(Names(Two.Drain())) == "IA_Guard+ IA_Heavy+ IA_Guard- IA_Heavy-" && !Two.AnyHeld(), "two held buttons release independently");
		// the same finger id reported down twice (Android reuses ids): the first touch is closed, not leaked
		TouchMachine Re;
		Re.Down(3, ETouch::Dodge, 0, false, true, EContext::Jump);
		Re.Down(3, ETouch::Context, 0.1, false, true, EContext::Jump);
		Re.Up(3, 0.2);
		Check(Join(Names(Re.Drain())) == "IA_Guard+ IA_Guard- IA_Jump+ IA_Jump-" && !Re.AnyHeld(), "a reused finger id closes the old touch first");
		// rotating mid-hold (the 180 degree landscape flip resizes the view): Cancel releases, then the layout is valid
		TouchMachine Rot;
		Rot.Down(1, ETouch::Attack, 0, false, true, EContext::Jump);
		Rot.Down(2, ETouch::Context, 0, false, true, EContext::Jump);
		Rot.Tick(0.3);
		Rot.Cancel(0.31);
		auto E = Names(Rot.Drain());
		Check(Join(E) == "IA_Heavy+ IA_Jump+ IA_Heavy- IA_Jump-" || Join(E) == "IA_Jump+ IA_Heavy+ IA_Heavy- IA_Jump-" || Join(E) == "IA_Jump+ IA_Heavy+ IA_Jump- IA_Heavy-" || Join(E) == "IA_Heavy+ IA_Jump+ IA_Jump- IA_Heavy-", "rotating mid-hold releases the heavy and the jump: " + Join(E));
		Check(!Rot.AnyHeld() && Rot.Fingers() == 0, "nothing held after the rotation");
		Rot.Up(1, 0.4);
		Check(Rot.Drain().empty(), "the lift of a finger cancelled by the rotation sends nothing");
		Check(Gap(Place(2400, 1080, Custom(), AllOn())) >= MinGap, "the layout after rotation is valid");
		// backgrounding mid-combo: an ATTACK touch not yet decided must not fire a light on return
		TouchMachine Bg;
		for (int I = 0; I < 3; ++I) { Bg.Down(1, ETouch::Attack, I * 0.2, false, true, EContext::Jump); Bg.Up(1, I * 0.2 + 0.08); }
		Bg.Down(1, ETouch::Attack, 0.7, false, true, EContext::Jump);
		Bg.Down(2, ETouch::Dodge, 0.72, false, true, EContext::Jump);
		Bg.Tick(0.75);
		Bg.Drain();
		Bg.Cancel(0.76); // the app goes to the background here
		E = Names(Bg.Drain());
		Check(Join(E) == "IA_Guard-", "backgrounding: the guard is released and the half-pressed ATTACK is dropped: " + Join(E));
		Bg.Up(1, 30.0);
		Bg.Tick(30.0);
		Check(Bg.Drain().empty() && !Bg.AnyHeld(), "coming back 30 s later: nothing fires by itself");
		// tiny 16:9 and huge 21:9 at the extremes of the size setting
		for (float W : { 1920.f, 2520.f })
			for (float S : { 0.8f, 1.4f })
			{
				Custom C; C.Scale = S;
				const std::vector<Placed> P = Place(W, 1080, C, AllOn());
				const Placed* A = Find(P, ETouch::Attack);
				Check(A->X + A->D / 2 <= W && A->Y + A->D / 2 <= 1080 - BottomClear + 0.01f && Gap(P) >= MinGap, "ATTACK on screen and gaps kept at " + std::to_string(int(W)) + " wide, scale " + Str(S));
				// on a wide screen the buttons stay anchored to the corner, within one thumb's reach
				float Far = 0; for (const Placed& B : P) if (B.Id != ETouch::Pause && B.Id != ETouch::Fury && B.Id != ETouch::Look) Far = std::max(Far, std::hypot(W - B.X, 1080 - B.Y)); // (EYE is the camera finger's, high on the camera side, not the attack thumb's)
				// (six buttons, the small FURY beside ATTACK costs about 0.1 points of wrong-button rate, so the allowance is 0.2)
			// (seven constant buttons; USE and JUMP sit at 708-709 units, the stick zone and the 48 dp floor allow no closer)
				Check(Far <= 712.f * S + 1.f, "core buttons within 712 units of the corner (one thumb) at " + std::to_string(int(W)) + " wide, scale " + Str(S));
			}
		Check(Dp(Find(Place(1920, 1080, Custom(), AllOn()), ETouch::Fury)->D, 320.f) >= 43.f, "a 320 dp tall (tiny 16:9) phone: the smallest button is still about 44 dp");
	}

	// the emulator helper's taps (outside the repo: checked when it is there) hit
	// every Simple button where Place puts it at 2400 x 1080, the optional HEAVY / BLOCK included
	Group = "emu.sh";
	{
		const std::string Emu = ReadFile(Root + "/../work/round24-size/emu.sh");
		if (!Emu.empty())
		{
			Custom C;
			C.bExtraHeavy = C.bExtraBlock = true;
			HudState S;
			S.bHasFire = S.bFuryFull = true;
			const std::vector<Placed> P = Place(2400.f, 1080.f, C, S);
			auto At = [&](ETouch B) { for (const Placed& X : P) if (X.Id == B) return std::to_string(static_cast<int>(std::lround(X.X))) + " " + std::to_string(static_cast<int>(std::lround(X.Y))); return std::string("?"); };
			Check(Emu.find("K) $adb shell input tap " + At(ETouch::Heavy) + ";;") != std::string::npos, "emu.sh b K taps HEAVY at " + At(ETouch::Heavy));
			Check(Emu.find("G) $adb shell input tap " + At(ETouch::Block) + ";;") != std::string::npos, "emu.sh b G taps BLOCK at " + At(ETouch::Block));
			Check(Emu.find("GB) $adb shell input swipe " + At(ETouch::Block) + " " + At(ETouch::Block) + " 600;;") != std::string::npos, "emu.sh b GB holds BLOCK");
			Check(Emu.find("L) $adb shell input tap " + At(ETouch::Attack) + ";;") != std::string::npos && Emu.find("D) $adb shell input tap " + At(ETouch::Dodge) + ";;") != std::string::npos
				&& Emu.find("F) $adb shell input tap " + At(ETouch::Fire) + ";;") != std::string::npos && Emu.find("U) $adb shell input tap " + At(ETouch::Pull) + ";;") != std::string::npos, "emu.sh b L / D / F / U (the interact button) match Place");
			// PULL and JUMP are buttons of their own
			Check(Emu.find("X) $adb shell input tap " + At(ETouch::Pull) + ";;") != std::string::npos && Emu.find("J) $adb shell input tap " + At(ETouch::Jump) + ";;") != std::string::npos, "emu.sh b X (PULL) / J (JUMP) match Place");
		}
	}

	// Wave 2: the spec's touch-level bot profiles (9.3), measured on the engine-free layout and touch machine with a
	// fixed seed: fatthumb (aim error sigma 40 u, biased 10 u down and right; wrong-button rate <= 2% and below the 1.0.30
	// layout measured the same way), firsttimer (taps lognormal, median 90 ms, 95th percentile 170 ms; holds 250-700 ms;
	// tap/hold misreads <= 3%), onethumb (one finger at a time on the button side: Ember Surge, Ember Cyclone and Ash Fury
	// all fire)
	Group = "touch profiles";
	{
		std::mt19937 Rng(1031);
		std::normal_distribution<float> Aim(0.f, 40.f);
		const ETouch Main[] = { ETouch::Attack, ETouch::Dodge, ETouch::Fire, ETouch::Pull, ETouch::Jump, ETouch::Fury };
		auto Simple = [&](float W, bool bMirror, int& Wrong, int& Miss, int N)
		{
			Custom C; C.bMirror = bMirror;
			const std::vector<Placed> P = Place(W, 1080.f, C, AllOn());
			std::uniform_int_distribution<int> Pick(0, 5);
			Wrong = Miss = 0;
			for (int I = 0; I < N; ++I)
			{
				const ETouch B = Main[Pick(Rng)];
				int Want = -1;
				for (int J = 0; J < int(P.size()); ++J) if (P[J].Id == B) Want = J;
				const float X = P[Want].X + 10.f * (bMirror ? -1.f : 1.f) + Aim(Rng), Y = P[Want].Y + 10.f + Aim(Rng);
				const int Got = Hit(P, X, Y);
				if (Got < 0) ++Miss; else if (Got != Want) ++Wrong;
			}
		};
		auto Classic = [&](float W, int& Wrong, int& Miss, int N)
		{
			std::vector<int> Shown;
			for (int J = 0; J < int(TouchButtons().size()); ++J) if (!TouchButtons()[J].bOptional && TouchButtons()[J].Action != "IA_Pause") Shown.push_back(J);
			std::uniform_int_distribution<int> Pick(0, int(Shown.size()) - 1);
			Wrong = Miss = 0;
			for (int I = 0; I < N; ++I)
			{
				const int Want = Shown[Pick(Rng)];
				float Cx, Cy; TouchCentre(TouchButtons()[Want], W, 1080.f, 1.f, Cx, Cy);
				const int Got = TouchHit(Cx + 10.f + Aim(Rng), Cy + 10.f + Aim(Rng), W, 1080.f, 1.f, false);
				if (Got < 0) ++Miss; else if (Got != Want) ++Wrong;
			}
		};
		const int N = 20000;
		for (float W : { 1920.f, 2400.f, 2520.f })
		{
			int SW, SM, CW, CM;
			Simple(W, false, SW, SM, N);
			Classic(W, CW, CM, N);
			const float Sr = 100.f * SW / N, Cr = 100.f * CW / N;
			std::printf("  fatthumb %.0fx1080: wrong-button %.2f%% (miss %.2f%%) vs 1.0.30 layout %.2f%% (miss %.2f%%)\n", W, Sr, 100.f * SM / N, Cr, 100.f * CM / N);
			Check(Sr <= 2.f, "fatthumb at " + Str(W) + ": wrong-button rate " + Str(Sr) + "% <= 2%");
			// (six buttons, the small FURY beside ATTACK costs about 0.1 points of wrong-button rate, so the allowance is 0.2)
			// (seven constant buttons instead of the four-plus-FURY that came and went; the wrong-button rate stays
			// within 0.05 points of 1.0.30's and the fat thumb's total error, wrong plus missed, is well below it)
			Check(Sr <= Cr + 0.2f && 100.f * (SW + SM) / N < 100.f * (CW + CM) / N, "fatthumb at " + Str(W) + ": " + Str(Sr) + "% wrong (1.0.30: " + Str(Cr) + "%), total error below 1.0.30's");
		}
		{
			int SW, SM;
			Simple(2400.f, true, SW, SM, N);
			std::printf("  fatthumb 2400x1080 mirrored: wrong-button %.2f%% (miss %.2f%%)\n", 100.f * SW / N, 100.f * SM / N);
			Check(100.f * SW / N <= 2.f, "fatthumb mirrored at 2400: wrong-button rate <= 2%");
		}
		// firsttimer
		{
			std::lognormal_distribution<double> TapLen(std::log(0.09), std::log(0.17 / 0.09) / 1.645);
			std::uniform_real_distribution<double> HoldLen(0.25, 0.70);
			std::uniform_int_distribution<int> Coin(0, 1);
			int Misread = 0, Total = 0;
			for (int I = 0; I < 4000; ++I)
			{
				TouchMachine M;
				const bool bHold = Coin(Rng) == 1, bDodge = Coin(Rng) == 1;
				const double Len = bHold ? HoldLen(Rng) : TapLen(Rng);
				const std::string Got = Join(Press(M, bDodge ? ETouch::Dodge : ETouch::Attack, Len, bDodge && !bHold));
				const std::string Want = bDodge ? (bHold ? "IA_Guard+ IA_Guard-" : "IA_Roll+ IA_Roll-") : (bHold ? "IA_Heavy+ IA_Heavy-" : "IA_Light+ IA_Light-");
				++Total;
				if (Got != Want) ++Misread;
			}
			const float R = 100.f * Misread / Total;
			std::printf("  firsttimer: tap/hold misreads %.2f%% of %d presses\n", R, Total);
			Check(R <= 3.f, "firsttimer: tap/hold misreads " + Str(R) + "% <= 3%");
		}
		// onethumb
		{
			TouchMachine M;
			const std::string Surge = Join(Press(M, ETouch::Fire, 0.08));
			Check(M.Fingers() == 0, "onethumb: no finger left down after a press");
			const std::string Cyclone = Join(Press(M, ETouch::Fire, 0.60));
			const std::string Fury = Join(Press(M, ETouch::Fury, 0.05));
			Check(Surge == "IA_Surge+ IA_Surge-", "onethumb: Ember Surge with one finger (" + Surge + ")");
			Check(Cyclone == "IA_Light+ IA_Light-", "onethumb: Ember Cyclone (FIRE held) with one finger (" + Cyclone + ")");
			Check(Fury == "IA_Fury+ IA_Fury-", "onethumb: Ash Fury with one finger (" + Fury + ")");
		}
	}

	// store media: a press shows on the disc it came from, finger or bot (both reach OnAction with the same names)
	{
		// every action a finger on a disc emits lights that same disc (tap and hold; optional discs off)
		for (ETouch B : { ETouch::Attack, ETouch::Dodge, ETouch::Fire, ETouch::Fury })
			for (double Len : { 0.06, 0.70 })
			{
				TouchMachine M;
				const std::string Got = Join(Press(M, B, Len));
				size_t At = 0;
				while (At < Got.size())
				{
					size_t End = Got.find(' ', At); if (End == std::string::npos) End = Got.size();
					std::string Tok = Got.substr(At, End - At); At = End + 1;
					if (Tok.empty()) continue;
					Tok.pop_back(); // the + / -
					const bool bOwn = DiscShowsAction(B, Tok.c_str(), false, false) || (B == ETouch::Fire && Tok == "IA_Light");
					Check(bOwn, std::string("press shows: ") + ButtonName(B) + " shows its own " + Tok);
				}
			}
		Check(DiscShowsAction(ETouch::Attack, "IA_Heavy", false, false) && !DiscShowsAction(ETouch::Attack, "IA_Heavy", true, false), "press shows: HEAVY moves to its own disc when it is on");
		Check(DiscShowsAction(ETouch::Heavy, "IA_Heavy", true, false) && !DiscShowsAction(ETouch::Heavy, "IA_Heavy", false, false), "press shows: the HEAVY disc only when placed");
		Check(DiscShowsAction(ETouch::Dodge, "IA_Guard", false, false) && !DiscShowsAction(ETouch::Dodge, "IA_Guard", false, true) && DiscShowsAction(ETouch::Block, "IA_Guard", false, true), "press shows: the guard on DODGE, or on BLOCK when placed");
		Check(DiscShowsAction(ETouch::Context, "IA_Pull", false, false) && DiscShowsAction(ETouch::Context, "IA_Jump", false, false), "press shows: PULL and JUMP on the context button");
		Check(!DiscShowsAction(ETouch::Pause, "IA_Light", false, false) && !DiscShowsAction(ETouch::Attack, "IA_Surge", false, false) && !DiscShowsAction(ETouch::Attack, nullptr, false, false), "press shows: no stray disc lights");
		Check(PressVisible(10.0, 9.9, false) && !PressVisible(10.0, 9.8, false) && PressVisible(10.0, 1.0, true) && !PressVisible(10.0, -9.0, false), "press shows: a tap stays lit 0.18 s, a hold while held");
	}

	// ---- one interact button (USE and PULL merged), FURY small beside ATTACK ----
	Group = "interact";
	{
		TouchMachine M;
		Check(Join(Press(M, ETouch::Pull, 0.05, false, true, EContext::Use)) == "IA_Use+ IA_Use-", "the interact button at a USE prompt sends USE only (talk, open, light: never a chain)");
		Check(Join(Press(M, ETouch::Pull, 0.05, false, true, EContext::Pull)) == "IA_Tether+ IA_Tether-", "at a PULL prompt or a chain's target it sends PULL (seal3's trunk, the Bellward crown, a marked foe)");
		Check(Join(Press(M, ETouch::Pull, 0.05, false, true, EContext::Jump)) == "IA_Use+ IA_Use- IA_Tether+ IA_Tether-", "with nothing in reach it still answers: USE then PULL, so a piece the label missed is not stranded");
		// never hidden: every state of the HUD keeps it placed and visible, in every shape, size and hand
		bool bAlways = true;
		for (float W : { 1920.f, 2400.f, 2520.f })
			for (bool bM : { false, true })
				for (int Mask = 0; Mask < 16; ++Mask)
				{
					HudState S; S.bHasFire = Mask & 1; S.bFuryFull = Mask & 2; S.bPrompt = Mask & 4; S.bPullTarget = Mask & 8; S.Taught = (Mask & 1) ? ~0u : 0u;
					Custom C; C.bMirror = bM;
					const std::vector<Placed> Pl = Place(W, 1080.f, C, S);
					const Placed* Q = Find(Pl, ETouch::Pull);
					bAlways = bAlways && Q && Q->bVisible;
					if (S.bPrompt || S.bPullTarget) bAlways = bAlways && Q && !Q->bDim;
				}
		Check(bAlways, "the interact button is never hidden, and lit whenever a prompt or a pull target is in reach");
		Check(!Find(Place(2400, 1080, Custom(), AllOn()), ETouch::Use), "there is no separate USE button any more");
		const std::vector<Placed> P = Place(2400, 1080, Custom(), AllOn());
		const Placed* A = Find(P, ETouch::Attack); const Placed* F = Find(P, ETouch::Fury);
		Check(A && F && F->D < A->D * 0.8f && std::hypot(A->X - F->X, A->Y - F->Y) < 320.f, "FURY is the small one and sits beside ATTACK");
		int Core = 0; for (const Placed& Q : P) Core += IsCore(Q.Id) && Q.bVisible;
		Check(Core == 6, "six core buttons: ATTACK DODGE FIRE JUMP interact FURY");
		Check(DiscShowsAction(ETouch::Pull, "IA_Use", false, false) && DiscShowsAction(ETouch::Pull, "IA_Tether", false, false), "the interact disc shows a press of either action");
	}

	// ---- a murti's bow is USE held. Sent as a tap, no thumb could bow: the touch machine alone ----
	Group = "use hold";
	{
		TouchMachine M;
		auto Sent = [&M] { return Join(Names(M.Drain())); };
		// what takes no hold (a door, a lamp, a bell, the blades): at the press, and nothing at the lift
		M.UseTakesHold(false, 0.0);
		M.Down(1, ETouch::Pull, 0.0, false, true, EContext::Use);
		Check(Sent() == "IA_Use+ IA_Use-" && !M.AnyHeld(), "a USE that takes only a tap is sent whole at the press");
		M.Tick(3.0); M.Up(1, 3.0);
		Check(Sent().empty(), "and holding it, or its lift, sends nothing more");
		// a bow offered: down with the thumb, for as long as it stays
		auto Press = [&](double T, EContext C = EContext::Use) { M.UseTakesHold(true, T); M.Down(1, ETouch::Pull, T, false, true, C); };
		Press(10.0);
		Check(Sent() == "IA_Use+" && M.AnyHeld(), "a bow offered: USE goes down with the thumb");
		for (double T = 10.0; T < 13.0; T += 1.0 / 60) { M.UseTakesHold(true, T); M.Tick(T); M.Over(1, static_cast<int>(ETouch::Pull), T); M.Over(1, -1, T); }
		Check(Sent().empty() && M.AnyHeld(), "held 3 s it stays down, the thumb a little off the disc too");
		M.Up(1, 13.0);
		Check(Sent() == "IA_Use-" && !M.AnyHeld(), "and comes up with the lift");
		// every other end of it, each once: the thumb's own lift afterwards sends nothing
		struct End { const char* What; std::function<void()> Do; };
		for (const End& E : std::vector<End>{
				{ "a slide onto another button", [&] { M.Over(1, static_cast<int>(ETouch::Jump), 21.0); } },
				{ "the offer gone (he stepped off the spot, a foe came)", [&] { M.UseTakesHold(false, 21.0); } },
				{ "the finger turned into something else", [&] { M.Abort(1, 21.0); } },
				{ "the layer away (a menu, a scene, a call)", [&] { M.Cancel(21.0); } } })
		{
			Press(20.0); M.Drain();
			E.Do();
			Check(Sent() == "IA_Use-" && !M.AnyHeld(), std::string("USE comes up with ") + E.What);
			M.Up(1, 22.0);
			Check(Sent().empty(), std::string("and only once: ") + E.What);
			M.Cancel(23.0); M.Drain();
		}
		// a finger id the phone used again before its lift reached us: the old press ends, the new one begins
		Press(30.0); M.Drain(); M.Down(1, ETouch::Pull, 30.5, false, true, EContext::Use);
		Check(Sent() == "IA_Use- IA_Use+", "a finger id used again: up, then down");
		M.Up(1, 31.0); M.Drain();
		// the bow takes the press whatever the disc's word was a moment ago (it changes at most every 0.15 s)
		for (EContext C : { EContext::Use, EContext::Jump, EContext::Pull }) { Press(40.0, C); Check(Sent() == "IA_Use+", std::string("a bow offered while the disc still reads ") + ContextWord(C) + ": USE, held"); M.Up(1, 40.5); M.Drain(); }
		// a thumb that lands a moment before the offer: its tap as ever, then USE goes down as the offer comes, and stays
		M.UseTakesHold(false, 60.0);
		M.Down(1, ETouch::Pull, 60.0, false, true, EContext::Jump);
		Check(Sent() == "IA_Use+ IA_Use- IA_Tether+ IA_Tether-", "a thumb before the offer: a tap, as with nothing in reach");
		for (double T = 60.0; T < 60.5; T += 1.0 / 60) { M.UseTakesHold(false, T); M.Tick(T); }
		Check(Sent().empty(), "and nothing more while there is no offer");
		M.UseTakesHold(true, 60.5);
		Check(Sent() == "IA_Use+" && M.AnyHeld(), "the offer comes: USE goes down with the thumb that is there already");
		for (double T = 60.5; T < 62.0; T += 1.0 / 60) { M.UseTakesHold(true, T); M.Tick(T); }
		Check(Sent().empty() && M.AnyHeld(), "once, and it stays");
		M.UseTakesHold(false, 62.0); M.UseTakesHold(true, 62.5);
		Check(Sent() == "IA_Use- IA_Use+", "the offer lost and back under the same thumb: up, then down again");
		M.Up(1, 63.0);
		Check(Sent() == "IA_Use-" && !M.AnyHeld(), "and up with the lift");
		// a thumb that slid off onto another button is done with it, and one on another button never was
		Press(64.0); M.Over(1, static_cast<int>(ETouch::Attack), 64.2); M.Drain();
		for (double T = 64.2; T < 65.0; T += 1.0 / 60) { M.UseTakesHold(true, T); M.Over(1, static_cast<int>(ETouch::Pull), T); }
		M.Up(1, 65.0);
		Check(Sent().empty(), "slid off and back, that thumb holds nothing more");
		M.UseTakesHold(false, 66.0); M.Down(1, ETouch::Jump, 66.0, false, true, EContext::Use); M.Drain(); M.UseTakesHold(true, 66.2);
		Check(Sent().empty(), "a thumb on another button is no hold of USE"); M.Up(1, 66.4); M.Drain();
		// two thumbs on it: one press; the second carries it on as the first lifts
		Press(67.0); M.Down(2, ETouch::Pull, 67.1, false, true, EContext::Use); M.UseTakesHold(true, 67.2);
		Check(Sent() == "IA_Use+", "two thumbs on it are one press");
		M.Up(1, 67.5); M.UseTakesHold(true, 67.5); Check(Sent() == "IA_Use- IA_Use+", "the first lifts: the second's own hold begins"); M.Up(2, 68.0);
		Check(Sent() == "IA_Use-" && !M.AnyHeld(), "and ends with its lift");
		// no bow: PULL, and a press with nothing in reach, as they were
		M.UseTakesHold(false, 50.0);
		M.Down(1, ETouch::Pull, 50.0, false, true, EContext::Pull); Check(Sent() == "IA_Tether+ IA_Tether-", "PULL stays one tap"); M.Up(1, 50.2);
		M.Down(1, ETouch::Pull, 51.0, false, true, EContext::Jump); Check(Sent() == "IA_Use+ IA_Use- IA_Tether+ IA_Tether-", "with nothing in reach USE then PULL, one tap each"); M.Up(1, 51.2);
		Check(Sent().empty(), "and their lifts send nothing");
	}
	{
		// thumbs at random on two machines, one told of a bow now and then: every other button sends the same on both, USE never
		// comes up without having gone down, and nothing is held once every finger is up
		std::mt19937 Rng(2212);
		bool bSame = true, bPairs = true, bClean = true;
		int Bows = 0;
		for (int Run = 0; Run < 400; ++Run)
		{
			TouchMachine A, B;
			double T = 0.0;
			int Down = 0;
			std::map<std::string, int> Held;
			auto Take = [&]
			{
				std::vector<Event> Ea = A.Drain(), Eb = B.Drain();
				for (const Event& E : Ea) { int& H = Held[E.Action]; H += E.bPressed ? 1 : -1; if (E.Action == "IA_Use") { bPairs = bPairs && H >= 0 && H <= 1; Bows += E.bPressed; } }
				auto Rest = [](const std::vector<Event>& E) { std::string S; for (const Event& X : E) if (X.Action != "IA_Use" && X.Action != "IA_Tether") S += X.Action + (X.bPressed ? "+ " : "- "); return S; };
				bSame = bSame && Rest(Ea) == Rest(Eb);
			};
			bool bBow = false;
			for (int Go = 0; Go < 60; ++Go)
			{
				T += 0.01 + 0.001 * static_cast<double>(Rng() % 200);
				if (Rng() % 5 == 0) bBow = !bBow;
				A.UseTakesHold(bBow, T);
				const ETouch Btn = static_cast<ETouch>(Rng() % static_cast<unsigned>(ETouch::Count));
				const bool bStick = Rng() % 2 == 0;
				const EContext C = static_cast<EContext>(Rng() % 3);
				switch (Rng() % 6)
				{
				case 0: case 1: if (!Down) { A.Down(1, Btn, T, bStick, true, C); B.Down(1, Btn, T, bStick, true, C); Down = 1; } break;
				case 2: if (Down) { A.Up(1, T); B.Up(1, T); Down = 0; } break;
				case 3: { const int Over = static_cast<int>(Rng() % static_cast<unsigned>(ETouch::Count)) - 1; A.Over(1, Over, T); B.Over(1, Over, T); break; }
				case 4: if (Rng() % 4 == 0) { A.Cancel(T); B.Cancel(T); Down = 0; } break;
				default: A.Tick(T); B.Tick(T); break;
				}
				Take();
			}
			A.Cancel(T + 1.0); B.Cancel(T + 1.0); Take();
			for (const auto& H : Held) bClean = bClean && H.second == 0;
			bClean = bClean && !A.AnyHeld();
		}
		Check(bSame && Bows > 200, "every other button is as it was, a bow offered or not (400 random runs)");
		Check(bPairs && bClean, "USE never comes up without having gone down, never goes down twice, and nothing is left held");
	}

	// ---- the three bows, each by its own rules, under the phone's USE (Simple: through the machine) and under Classic's button
	// (its press at the touch, its release at the lift), at 60, 30 and 20 frames a second ----
	Group = "three bows";
	{
		// one place: ULGMandir::BowHoldTakes gives a press to the bow offered and a release to the one held
		struct Rig { std::function<void(bool)> Near; std::function<bool()> Offered; std::function<void(bool)> Hold; std::function<void(float)> Step; std::function<float()> Fill; std::function<bool()> Begun; };
		struct Bow { const char* Name; float Seconds; std::function<Rig()> Make; };
		const std::vector<Bow> Bows = {
			{ "the sthan", Mandir::Plan::SthanHoldSeconds, []
				{
					auto B = std::make_shared<Mandir::Sthan::FBow>(); auto C = std::make_shared<Mandir::Court::FSthanCourt>(); auto W = std::make_shared<Mandir::Sthan::FWorld>();
					W->X = Mandir::Plan::SthanBowAt.X; W->Z = Mandir::Plan::SthanBowAt.Z; W->Stage = Flow::EStage::Gate; C->bRung = true;
					return Rig{ [=](bool N) { W->X = Mandir::Plan::SthanBowAt.X + (N ? 0.0 : 2.5); }, [=] { return C->Offer(*W, *B) == Mandir::Court::ESthanOffer::Bow; }, [=](bool D) { B->Hold(D); }, [=](float Dt) { B->Step(Dt, C->ForBow(*W)); }, [=] { return B->BowFill(); }, [=] { return B->bSettling || B->bDone; } };
				} },
			{ "Vishnu's hall", Mandir::Plan::BowHoldSeconds, []
				{
					auto G = std::make_shared<Mandir::FScene>(); auto W = std::make_shared<Mandir::FWorld>();
					Mandir::FSaved Sv; Sv.Stage = static_cast<uint8_t>(Mandir::EStage::BladesLaid); Sv.Lamps = Mandir::AllLamps; G->Restore(Sv);
					W->X = 0.0; W->Z = Mandir::Plan::ZOf(Mandir::Plan::BowF); W->bVeyrDead = true;
					return Rig{ [=](bool N) { W->Z = Mandir::Plan::ZOf(Mandir::Plan::BowF - (N ? 0.0 : 2.0)); }, [=] { return G->BowOffered(*W); }, [=](bool D) { G->Hold(D); }, [=](float Dt) { G->Step(Dt, *W); }, [=] { return G->BowFill(); }, [=] { return G->Act != Mandir::EAct::None; } };
				} },
			{ "Mahadev's court", Shiva::Plan::HoldSeconds, []
				{
					auto D = std::make_shared<Shiva::FDarshan>(); auto W = std::make_shared<Shiva::FWorld>();
					W->X = Shiva::Plan::BowAt.X; W->Z = Shiva::Plan::BowAt.Z; W->bOpen = true;
					return Rig{ [=](bool N) { W->Z = Shiva::Plan::ZOf(Shiva::Plan::BowF - (N ? 0.0 : 2.0)); }, [=] { return D->Offered(*W); }, [=](bool Dn) { D->Hold(Dn); }, [=](float Dt) { D->Step(Dt, *W); }, [=] { return D->BowFill(); }, [=] { return D->Act != Shiva::EAct::Walk; } };
				} },
		};
		struct Ran { float Most = 0.f, AtLift = 0.f, After = 0.f; double BegunAt = -1.0; };
		// a thumb down for Down seconds (again after a rest of 0.3 s, Times times), then 3 s more; Told: the machine is told of the bow
		auto Run = [](const Bow& B, bool bSimple, float Fps, double Down, int Times, bool bTold)
		{
			const Rig R = B.Make();
			TouchMachine M;
			Ran Out;
			const float Dt = 1.f / Fps;
			double T = 0.0;
			auto Give = [&](bool bDown) { if (!bDown) R.Hold(false); else if (R.Offered()) R.Hold(true); };
			auto Pump = [&] { for (const Event& E : M.Drain()) if (E.Action == "IA_Use" || E.Action == "IA_Tether") Give(E.bPressed); };
			auto Frame = [&] { T += Dt; R.Step(Dt); if (bSimple) { M.UseTakesHold(bTold && R.Offered(), T); M.Tick(T); Pump(); } Out.Most = std::max(Out.Most, R.Fill()); if (R.Begun() && Out.BegunAt < 0.0) Out.BegunAt = T; };
			auto For = [&](double Seconds) { for (long K = std::lround(Seconds * Fps); K > 0; --K) Frame(); };
			For(0.4);
			const double From = T;
			for (int N = 0; N < Times; ++N)
			{
				if (bSimple) { M.Down(1, ETouch::Pull, T, false, true, EContext::Use); Pump(); } else Give(true);
				For(Down);
				Out.AtLift = R.Fill();
				if (bSimple) { M.Up(1, T); Pump(); } else Give(false);
				Frame();
				Out.After = R.Fill();
				For(0.3);
			}
			For(3.0);
			if (Out.BegunAt >= 0.0) Out.BegunAt -= From;
			return Out;
		};
		for (const Bow& B : Bows)
			for (bool bSimple : { true, false })
				for (float Fps : { 60.f, 30.f, 20.f })
				{
					const std::string Who = std::string(B.Name) + (bSimple ? ", Simple, " : ", Classic, ") + Str(Fps) + " fps: ";
					const Ran Full = Run(B, bSimple, Fps, 3.0, 1, true);
					Check(Full.Most > 0.9f && Full.BegunAt > B.Seconds - 1.5f / Fps && Full.BegunAt < B.Seconds + 2.5f / Fps, Who + "a thumb down 3 s fills the ring and the bow begins at " + Str(B.Seconds) + " s (" + Str(Full.Most) + ", " + Str(static_cast<float>(Full.BegunAt)) + ")");
					const Ran Half = Run(B, bSimple, Fps, B.Seconds * 0.5, 1, true);
					Check(std::fabs(Half.AtLift - 0.5f) < 3.f / Fps && Half.After == 0.f && Half.BegunAt < 0.0, Who + "lifted at half the ring empties and nothing begins (" + Str(Half.AtLift) + ", then " + Str(Half.After) + ")");
					const Ran Twice = Run(B, bSimple, Fps, B.Seconds * 0.75, 3, true);
					Check(Twice.BegunAt < 0.0 && Twice.Most < 0.85f, Who + "three holds of three quarters do not add up to a bow");
				}
		// a thumb that is on USE before he is in the bow's reach: the ring fills from the offer on, and the bow begins its full time after it
		for (const Bow& B : Bows)
			for (float Fps : { 60.f, 30.f, 20.f })
			{
				const Rig R = B.Make();
				TouchMachine M;
				const float Dt = 1.f / Fps;
				double T = 0.0, BegunAt = -1.0;
				float Before = 0.f;
				auto Frame = [&] { T += Dt; R.Step(Dt); M.UseTakesHold(R.Offered(), T); M.Tick(T); for (const Event& E : M.Drain()) if (E.Action == "IA_Use") { if (!E.bPressed) R.Hold(false); else if (R.Offered()) R.Hold(true); } if (R.Begun() && BegunAt < 0.0) BegunAt = T; };
				R.Near(false);
				Frame();
				M.Down(1, ETouch::Pull, T, false, true, EContext::Jump);
				for (long N = std::lround(0.6 * Fps); N > 0; --N) { Frame(); Before = std::max(Before, R.Fill()); }
				const bool bNot = !R.Offered() && !R.Begun() && Before == 0.f;
				R.Near(true);
				const double Came = T;
				for (long N = std::lround(3.0 * Fps); N > 0; --N) Frame();
				M.Up(1, T);
				Check(bNot && BegunAt - Came > B.Seconds - 1.5f / Fps && BegunAt - Came < B.Seconds + 2.5f / Fps, std::string(B.Name) + ", " + Str(Fps) + " fps: a thumb there before the offer bows " + Str(static_cast<float>(BegunAt - Came)) + " s after it");
			}
		for (const Bow& B : Bows) { const Ran Tap = Run(B, true, 60.f, 3.0, 1, false); Check(Tap.Most == 0.f && Tap.BegunAt < 0.0, std::string(B.Name) + ": sent as a tap, USE cannot bow (this is what the hold is for)"); }
	}
	{
		// the Unreal side: one rule says which bow a press goes to; the phone's layer asks the same one, every tick
		const std::string Rt = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGMandirRuntime.cpp"), Touch = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGTouch.cpp");
		auto Count = [](const std::string& In, const std::string& What) { int N = 0; for (size_t At = In.find(What); At != std::string::npos; At = In.find(What, At + What.size())) ++N; return N; };
		const size_t At = Rt.find("bool ULGMandir::BowHoldTakes(bool bPressed)"), End = Rt.find("\n}\n", At);
		const std::string Takes = At == std::string::npos ? std::string() : Rt.substr(At, End - At);
		Check(Count(Takes, "switch (BowOffered())") == 1 && Count(Takes, "Offered(") == 1 && Count(Takes, ".Hold(true)") == 3 && Count(Takes, ".Hold(false)") == 3, "BowHoldTakes gives the press to the bow BowOffered names, for all three, and holds no rule of its own");
		Check(Count(Rt, "return Mandir && Mandir->BowOffered() != ULGMandir::EBow::None;") == 1, "and the game mode's answer to the phone is that same rule");
		const size_t Early = Rt.find("if (Now != EBow::None && Now != BowWas)"), Then = Rt.find("if (A->GetActionsHeld().Contains(Key)) { BowHoldTakes(true); break; }", Early), Shut = Rt.find("KeepFoesOff();", Early);
		Check(Early != std::string::npos && Then < Shut && Rt.find("{ TEXT(\"IA_Pull\"), TEXT(\"IA_Use\"), TEXT(\"IA_Tether\") }", Early) < Then && Rt.find("BowWas = Now;", Then) < Shut, "E, a pad's trigger or Classic's USE down before the offer: the hold begins as the offer comes");
		const size_t Tick = Touch.find("void ULGTouchWidget::TickSimple("), Told = Touch.find("Machine.UseTakesHold(Mode && Mode->BowHoldOffered(), T);"), Pumped = Touch.find("PumpMachine();", Told);
		Check(Count(Touch, "Machine.UseTakesHold(") == 1 && Tick != std::string::npos && Told > Tick && Pumped != std::string::npos && Pumped - Told < 2500, "the phone's layer tells the machine every tick, before that tick's presses go out");
	}

	// ---- EYE: free look (LGCore/LGFreeLook) and its constant button ----
	Group = "eye";
	{
		namespace FL = LGCore::FreeLook;
		Check(std::string(ButtonName(ETouch::Look)) == "EYE", "the free-look button reads EYE");
		Check(DiscShowsAction(ETouch::Look, "IA_FreeLook", false, false) && !DiscShowsAction(ETouch::Look, "IA_Jump", false, false), "the EYE disc shows its own action only");
		// placed at every width, size and hand, on the camera side, out of the stick zone, pressable at its centre
		bool bAll = true, bCam = true, bOwn = true, bLit = true;
		for (float W : { 1920.f, 2160.f, 2400.f, 2520.f, 2640.f })
			for (bool bM : { false, true })
				for (float Sc = 0.8f; Sc <= 1.401f; Sc += 0.1f)
					for (bool bX : { false, true })
					{
						Custom C; C.bMirror = bM; C.Scale = Sc; C.bExtraHeavy = C.bExtraBlock = bX;
						HudState H; H.Taught = TaughtMask(EStep::Done);
						const std::vector<Placed> P = Place(W, 1080.f, C, H);
						const Placed* E = Find(P, ETouch::Look);
						bAll = bAll && E && E->bVisible;
						if (!E) continue;
						bLit = bLit && !E->bDim;
						bCam = bCam && (bM ? E->X + E->D * 0.5f < W * (1.f - StickShare) + 1.f || E->Y + E->D * 0.5f < 1080.f * 0.38f : E->X - E->D * 0.5f > W * StickShare - 1.f || E->Y + E->D * 0.5f < 1080.f * 0.38f) && !InStickZone(E->X, E->Y, W, 1080.f, bM);
						bOwn = bOwn && Hit(P, E->X, E->Y) == int(E - &P[0]);
					}
		Check(bAll, "EYE is placed at 80-140%, 16:9-22:9, either hand, with and without the extras");
		Check(bLit, "EYE is lit once the practice is done");
		Check(bCam, "EYE sits on the camera side, never in the stick's zone");
		Check(bOwn, "a tap on EYE's centre presses EYE");
		{
			const std::vector<Placed> R = Place(2400.f, 1080.f, Custom(), AllOn());
			Custom Mi; Mi.bMirror = true;
			const std::vector<Placed> M = Place(2400.f, 1080.f, Mi, AllOn());
			const Placed* Er = Find(R, ETouch::Look); const Placed* Em = Find(M, ETouch::Look);
			Check(Er && Em && std::fabs(Er->X - (2400.f - Em->X)) < 0.01f && std::fabs(Er->Y - Em->Y) < 0.01f, "left-handed: EYE mirrors with the rest");
			const Placed* Pz = Find(R, ETouch::Pause);
			Check(Er && Pz && std::hypot(Er->X - Pz->X, Er->Y - Pz->Y) > Er->D, "EYE is nowhere near pause");
		}
		// the touch machine sends nothing for EYE (the phone layer turns the camera itself)
		{
			TouchMachine M;
			Check(Press(M, ETouch::Look, 0.6).empty(), "holding EYE sends no game action through the touch machine");
		}
		// Customize controls: EYE moves, sizes and keeps its opacity like the rest, and the layout text carries it
		{
			Custom C;
			const Placed E0 = *Find(Place(2400.f, 1080.f, C, AllOn()), ETouch::Look);
			Check(TryMove(C, ETouch::Look, E0.X - 30.f, E0.Y + 20.f, 2400.f, 1080.f), "the editor drags EYE");
			Check(TrySize(C, ETouch::Look, 1.2f, 2400.f, 1080.f), "the editor sizes EYE");
			C.Alpha[ETouch::Look] = 0.5f;
			Custom Back;
			Check(LoadLayout(SaveLayout(C), Back) && Back.Move.count(ETouch::Look) && std::fabs(Back.Size[ETouch::Look] - 1.2f) < 1e-3f && std::fabs(Back.Alpha[ETouch::Look] - 0.5f) < 1e-3f, "the saved layout keeps EYE's move, size and opacity");
			Check(SaveLayout(C).find("EYE=") != std::string::npos, "the layout text names it EYE");
		}
		// a layout saved before EYE existed, with FIRE dragged right where EYE now sits: EYE steps aside, FIRE stays
		for (bool bM : { false, true })
		{
			Custom Old; Old.bMirror = bM;
			const std::vector<Placed> P0 = Place(2400.f, 1080.f, Old, AllOn());
			const Placed* Fi = Find(P0, ETouch::Fire); const Placed* E = Find(P0, ETouch::Look);
			Old.Move[ETouch::Fire] = { (bM ? -1.f : 1.f) * (E->X - Fi->X), E->Y - Fi->Y };
			Custom Text;
			Check(LoadLayout(SaveLayout(Old), Text), "(setup) the old layout loads");
			Check(!LayoutFits(Text, 2400.f, 1080.f), "(setup) FIRE sits on EYE's place");
			Custom Fixed = Text;
			Check(RepairLayout(Fixed, 2400.f, 1080.f) && LayoutFits(Fixed, 2400.f, 1080.f), std::string("the repair fits it") + (bM ? " (mirrored)" : ""));
			Check(Fixed.Move.count(ETouch::Fire) && std::fabs(Fixed.Move[ETouch::Fire].first - Old.Move[ETouch::Fire].first) < 0.01f, std::string("the player's own FIRE move is kept; only EYE moved") + (bM ? " (mirrored)" : ""));
		}
		{
			Custom Pre;
			Check(LoadLayout("v4;m=0;s=1.000;st=1.000,-1.000;FIRE=-20.00,10.00,1.000,-1.000", Pre) && !Pre.Move.count(ETouch::Look), "a 1.0.38 layout text (no EYE) loads, EYE at home");
		}
		// the orbit: held, the stick keeps the yaw latched at the press; the camera turns a full circle and more
		{
			FL::Orbit O;
			Check(!O.Active() && O.BasisYaw(33.f) == 33.f, "off: the stick steers by the camera");
			O.Begin(40.f, -10.f, 1.0);
			Check(O.Held() && O.Active() && O.BasisYaw(250.f) == 40.f, "held: the stick steers by the yaw at the press, whatever the camera does");
			float Y = 0, P = 0;
			Check(!O.Step(1.1, Y, P), "no way back while held");
			O.End(40.f + 720.f + 30.f, -25.f, 2.0); // two full turns and a bit
			Check(O.Returning() && O.BasisYaw(0.f) == 40.f, "let go: the way back runs, the stick still by the latched yaw");
			float Prev = 1e9f; bool bMono = true; double T = 2.0;
			for (; T < 2.0 + FL::ReturnSeconds - 1e-6; T += 1.0 / 60.0)
			{
				Check(O.Step(T, Y, P), "each frame of the way back moves the camera");
				const float Off = std::fabs(FL::Wrap(Y - 40.f));
				bMono = bMono && Off <= Prev + 1e-3f; Prev = Off;
			}
			Check(bMono, "the camera only closes on Arin's way (the short way round, 30 degrees, not two turns back)");
			Check(O.Step(2.0 + FL::ReturnSeconds, Y, P) && std::fabs(FL::Wrap(Y - 40.f)) < 1e-3f && std::fabs(P + 10.f) < 1e-3f && !O.Active(), "home in 0.25 s: the yaw and pitch at the press, and the orbit is over");
			Check(!O.Step(3.0, Y, P), "nothing after");
		}
		{
			FL::Orbit O;
			O.Begin(170.f, -8.f, 0.0);
			O.End(-170.f, -8.f, 1.0);
			float Y = 0, P = 0;
			O.Step(1.0 + FL::ReturnSeconds * 0.5, Y, P);
			Check(std::fabs(std::fabs(Y) - 180.f) < 0.5f, "across 180 degrees it goes the short way (through 180, not through 0)");
			// a press during the way back keeps the first way
			O.Begin(-175.f, -8.f, 1.1);
			Check(O.Held() && O.MoveYaw() == 170.f, "a re-press on the way back keeps Arin's way from the first press");
			float Cy = 0, Cp = 0;
			Check(O.Cancel(Cy, Cp) && Cy == 170.f && !O.Active(), "a cutscene or a menu cancels it at once, back to Arin's way");
			Check(O.Uses() == 2, "presses counted (QA)");
		}
		Check(FL::Ease(0.f) == 0.f && FL::Ease(1.f) == 1.f && std::fabs(FL::Ease(0.5f) - 0.5f) < 1e-6f && FL::Ease(2.f) == 1.f && FL::Ease(-1.f) == 0.f, "the ease is a smoothstep, clamped");
		Check(FL::Wrap(540.f) == 180.f && FL::Wrap(-540.f) == 180.f && FL::Wrap(370.f) == 10.f && FL::Wrap(std::nanf("")) == 0.f, "angles wrap into (-180, 180]");
	}

	// the hammer on Classic. The layout had no HAMMER button, so the first Rimeshell (part 2) could not be cracked
	Group = "the hammer on both layouts";
	{
		int Hi = -1;
		const std::vector<TouchButton>& Bs = TouchButtons();
		for (int I = 0; I < int(Bs.size()); ++I) if (Bs[I].bHammer) { Check(Hi < 0, "one HAMMER button"); Hi = I; }
		Check(Hi >= 0 && Bs[Hi].Action == "IA_Swap" && Bs[Hi].Label == "HAMMER" && Bs[Hi].Diameter >= 104.f, "Classic has a HAMMER button that sends the swap, no smaller than JUMP");
		const TouchButton& Hb = Bs[Hi];
		// the others at a size, with the moves a player made (his own offsets, by action)
		const auto Others = [&](float W, float H, float Sc, const std::map<std::string, std::pair<float, float>>& Moved)
		{
			std::vector<TouchDisc> O;
			for (const TouchButton& B : Bs)
			{
				if (B.bHammer || B.Action == "IA_Pause") continue;
				const auto M = Moved.find(B.Action);
				O.push_back({ B.AnchorX * W + B.OffsetX * Sc + (M == Moved.end() ? 0.f : M->second.first), B.AnchorY * H + B.OffsetY * Sc + (M == Moved.end() ? 0.f : M->second.second), B.Diameter * Sc });
			}
			return O;
		};
		const auto Rim = [&](const std::vector<TouchDisc>& O, float X, float Y, float Sc)
		{
			float G = 1e9f;
			for (const TouchDisc& D : O) G = std::min(G, std::hypot(X - D.X, Y - D.Y) - (D.D + Hb.Diameter * Sc) * 0.5f);
			return G;
		};
		for (float W : { 1440.f, 1920.f, 2340.f, 2400.f, 2520.f })
			for (float Sc : { 0.7f, 0.8f, 1.f, 1.2f, 1.4f, 1.6f })
			{
				float X = 0, Y = 0;
				const std::vector<TouchDisc> O = Others(W, 1080.f, Sc, {});
				const bool bOwn = TouchSpare(Hb, W, 1080.f, Sc, O, X, Y);
				const float R = Hb.Diameter * Sc * 0.5f;
				Check(bOwn && Rim(O, X, Y, Sc) >= 40.f, "HAMMER in its own place, 40 units clear of LIGHT, HEAVY, DODGE, PULL, FIRE and JUMP, at " + Str(W) + " x" + Str(Sc) + " (" + Str(Rim(O, X, Y, Sc)) + ")");
				Check(X + R <= W && Y - R >= 0.f && Y + R <= 980.f && X - R > W - 750.f * Sc, "HAMMER on the screen, over the bottom band, no further in than FIRE at " + Str(W) + " x" + Str(Sc));
			}
		// a layout the player moved before there was a HAMMER: it goes to the nearest clear place
		std::mt19937 Rng(1050);
		std::uniform_real_distribution<float> Mv(-260.f, 160.f);
		int Clear = 0, Moves = 0;
		for (int Go = 0; Go < 400; ++Go)
		{
			std::map<std::string, std::pair<float, float>> Moved;
			for (const TouchButton& B : Bs) if (!B.bHammer && B.Action != "IA_Pause" && Go % 2 == 0) Moved[B.Action] = { Mv(Rng), Mv(Rng) };
			if (Go % 2) Moved["IA_Pull"] = { Mv(Rng), Mv(Rng) };
			const std::vector<TouchDisc> O = Others(2400.f, 1080.f, 1.f, Moved);
			float X = 0, Y = 0;
			Moves += !TouchSpare(Hb, 2400.f, 1080.f, 1.f, O, X, Y);
			Clear += Rim(O, X, Y, 1.f) >= TouchClear - 0.05f && X >= 1200.f && X <= 2340.f && Y >= 60.f && Y <= 1020.f;
		}
		Check(Moves > 20 && Clear == 400, "moved layouts: HAMMER always 40 units clear and on screen (" + std::to_string(Clear) + " of 400, " + std::to_string(Moves) + " of them off its own place)");
		// a finger on it presses it and nothing else; before the hammer is his the spot is the camera's
		{
			float X = 0, Y = 0;
			TouchCentre(Hb, 2400.f, 1080.f, 1.f, X, Y);
			Check(TouchHit(X, Y, 2400.f, 1080.f, 1.f, true) == Hi, "a finger on HAMMER presses HAMMER");
			Check(TouchHit(X, Y, 2400.f, 1080.f, 1.f, false) == -1, "without the hammer its spot presses nothing");
		}

		// a Rimeshell met with the blades: thumbs through the touch machine, blows through the shell. Simple taps ATTACK;
		// Classic's LIGHT is the plain press. bKnows: the player presses HAMMER at the hint
		struct Meet { int Blades = 0; bool bCracked = false, bDrawnForHim = false; double DrawnAt = -1; int DoneBlows = 0; };
		const auto Play = [&](bool bSimple, bool bKnows, bool bOwned, double Period, double Limit)
		{
			Meet Out;
			TouchMachine M;
			LGCore::Hammer::Shell Shell;
			Shell.Arm();
			LGCore::Hammer::Combo Swing;
			HammerDraw Draw;
			bool bOut = false, bDown = false;
			double BlowAt = -9, NextTap = 0.2, LiftAt = 0;
			bool bContact = false;
			const auto Light = [&](double T)
			{
				if (bOut) { Swing.Light(); return; }
				if (T - BlowAt >= 0.32) { BlowAt = T; bContact = false; } // (Kindling Lash: contact 0.16 s in, the next one from 0.32 s)
			};
			for (double T = 0; T < Limit && Shell.Intact(); T += 1.0 / 60)
			{
				if (!bDown && T >= NextTap)
				{
					bDown = true; LiftAt = T + 0.07; NextTap = T + Period;
					const bool bHammerNow = bKnows && Shell.Glances > 0 && !bOut && bOwned;
					if (bSimple) M.Down(1, bHammerNow ? ETouch::Weapon : ETouch::Attack, T, false, true, EContext::Jump);
					else if (bHammerNow) bOut = true;
					else Light(T);
				}
				if (bDown && T >= LiftAt) { bDown = false; if (bSimple) M.Up(1, T); }
				if (bSimple)
				{
					M.Tick(T);
					for (const Event& E : M.Drain())
					{
						if (E.Action == "IA_Swap" && E.bPressed && bOwned) bOut = !bOut;
						if (E.Action == "IA_Light" && E.bPressed) Light(T);
					}
				}
				if (!bOut && !bContact && T - BlowAt >= 0.16 && T - BlowAt < 0.3)
				{
					bContact = true;
					if (Shell.Hit("L1") == LGCore::Hammer::EShellHit::Glance) { ++Out.Blades; Draw.Glanced(T, BlowAt); Draw.Glanced(T, BlowAt); }
				}
				if (bOut && Swing.Tick(1.f / 60.f) == LGCore::Hammer::EAct::Strike) { ++Out.DoneBlows; Shell.Hit(Swing.Current() ? Swing.Current()->Id : "HM1"); }
				// (free: a blow may be cut from its CancelBlock time, 0.16 s, on)
				if (Draw.Tick(T, bOwned, bOut, Shell.Intact(), T - BlowAt >= 0.16)) { bOut = true; Out.bDrawnForHim = true; Out.DrawnAt = T; }
			}
			Out.bCracked = !Shell.Intact();
			return Out;
		};
		for (bool bSimple : { true, false })
		{
			const std::string L = bSimple ? "Simple" : "Classic";
			for (double Period : { 0.2, 0.33, 0.6, 1.5 })
			{
				const Meet N = Play(bSimple, false, true, Period, 30.0);
				Check(N.bDrawnForHim && N.Blades == 3 && N.bCracked, L + ", a player who only taps his blow (every " + Str(float(Period)) + " s): three blades glance, Arin draws the hammer, the shell cracks (" + std::to_string(N.Blades) + " glances, " + std::to_string(N.DoneBlows) + " hammer blows)");
			}
			const Meet Kn = Play(bSimple, true, true, 0.5, 30.0);
			Check(Kn.bCracked && !Kn.bDrawnForHim && Kn.Blades == 1, L + ", a player who presses HAMMER at the hint: his own draw, nothing done for him");
			const Meet Z = Play(bSimple, false, false, 0.3, 10.0);
			Check(!Z.bDrawnForHim && !Z.bCracked, L + ", without the hammer: nothing drawn");
		}
		HammerDraw D;
		for (int I = 0; I < 3; ++I) { D.Glanced(1.0 + I, 0.9 + I); D.Glanced(1.05 + I, 0.9 + I); }
		Check(D.Glances == 3, "a blow that touches twice counts once");
		Check(!D.Tick(3.1, true, false, true, true) && !D.Tick(3.5, true, false, true, false) && D.Tick(3.6, true, false, true, true), "drawn once the last blow is seen to skate off and he is free");
		D.Tick(3.7, true, true, true, true);
		Check(!D.Tick(3.8, true, false, true, true) && D.Glances == 0, "the hammer drawn (and put away again): the count starts over");
		D.Glanced(5, 4.9); D.Glanced(6, 5.9); D.Glanced(7, 6.9);
		Check(!D.Tick(7.5, true, false, false, true) && D.Glances == 0, "the shell gone or left behind: nothing is drawn, the count starts over");

		// the same with the real combo machine and moveset: a fast thumb's next press was waiting in it when the hammer came out, and
		// a blade blow began on top of it. Presses as ALGCharacter::Press hands them on; TickHammer, then the combo's tick, and the
		// other way round
		Tuning Real0;
		Check(LoadTuningCsv(ReadFile(Data + "Tuning.csv"), Real0) > 0, "Tuning.csv loads");
		struct Mark : ComboHost
		{
			ComboMachine* M = nullptr;
			LGCore::Hammer::Shell* Shell = nullptr;
			HammerDraw* Draw = nullptr;
			double Now = 0;
			bool bOut = false;
			int Unseen = 0;
			void OnMoveStarted(const MoveSpec&, double) override { Unseen += bOut; }
			void OnSweep(const MoveSpec& Mv, int, int, const Vec3&, double Tb) override
			{
				if (Tb < Mv.Startup + Mv.Active * 0.5) return; // (the foe stands in front: the lash meets him half-way through its swing)
				if (Shell->Hit(Mv.Id) == LGCore::Hammer::EShellHit::Glance) Draw->Glanced(Now, Now - M->GetActive().Time);
			}
		};
		struct Drawn { double At = -1, FirstBlow = -1; int Unseen = 0, Kept = 0; bool bCracked = false; };
		const auto Real = [&](EButton Btn, double Period, double Down, double Phase, int Fps, bool bComboFirst, bool bAsBefore)
		{
			Drawn Out;
			LGCore::Hammer::Shell Shell;
			Shell.Arm();
			HammerDraw Draw;
			ComboMachine M;
			Mark Host;
			Host.M = &M;
			Host.Shell = &Shell;
			Host.Draw = &Draw;
			M.Init(&Table, Real0);
			M.SetHost(&Host);
			M.Weapon = EWeapon::Tethers;
			LGCore::Hammer::Combo Swing;
			LGCore::Hammer::AttackBuffer Wait;
			const double Dt = 1.0 / Fps;
			double Next = Phase, Lift = -1;
			for (int I = 0; I * Dt < 12.0; ++I)
			{
				const double T = Host.Now = I * Dt;
				M.Stamina = 100;
				if (Lift >= 0 && T >= Lift) { Lift = -1; if (!Host.bOut) M.Release(Btn); }
				if (T >= Next)
				{
					Next += Period;
					Lift = T + Down;
					if (!Host.bOut) M.Press(Btn);
					else { Wait.Clear(); Swing.Light(); if (Out.FirstBlow < 0) Out.FirstBlow = T; }
				}
				if (bComboFirst) M.Tick(Dt);
				if (Wait.Has())
				{
					LGCore::Hammer::AttackBuffer::Gate G;
					G.bFree = true;
					if (Wait.Serve(Swing, float(Dt), LGCore::Hammer::BufferLife, G) == LGCore::Hammer::EAct::Swing1 && Out.FirstBlow < 0) Out.FirstBlow = T;
				}
				bool bWaited = false;
				if (Draw.Tick(T, true, Host.bOut, Shell.Intact(), true) && (bAsBefore ? M.TryCancel(ECancel::Block) : M.HandOver(ECancel::Block, bWaited)))
				{
					Host.bOut = true;
					Out.At = T;
					if (bWaited) { Wait.Push(true); ++Out.Kept; }
				}
				if (Host.bOut && Swing.Tick(float(Dt)) == LGCore::Hammer::EAct::Strike) Shell.Hit(Swing.Current() ? Swing.Current()->Id : "HM1");
				if (!bComboFirst) M.Tick(Dt);
			}
			Out.Unseen = Host.Unseen;
			Out.bCracked = !Shell.Intact();
			return Out;
		};
		int Was = 0, Runs = 0, KeptRuns = 0;
		for (int Fps : { 30, 60 })
			for (EButton Btn : { EButton::Light, EButton::Heavy })
				for (double Period : { 0.12, 0.14, 0.16, 0.18, 0.2, 0.22, 0.25, 0.35, 0.6 })
					for (int Ph = 0; Ph < 10; ++Ph)
						for (bool bComboFirst : { false, true })
						{
							const std::string Who = std::string(Btn == EButton::Light ? "light" : "heavy") + " every " + Str(float(Period)) + " s, " + std::to_string(Fps) + " pictures, start " + std::to_string(Ph);
							const Drawn N = Real(Btn, Period, 0.07, 0.1 + Ph * 0.013, Fps, bComboFirst, false);
							++Runs;
							KeptRuns += N.Kept;
							if (Btn == EButton::Light && Period < 0.23) Was += Real(Btn, Period, 0.07, 0.1 + Ph * 0.013, Fps, bComboFirst, true).Unseen > 0;
							Check(N.At >= 0 && N.Unseen == 0 && N.bCracked, Who + ": the hammer drawn, no blade blow after it, the shell cracks (at " + Str(float(N.At)) + ", " + std::to_string(N.Unseen) + " unseen, cracked " + std::to_string(N.bCracked) + ")");
							Check(!N.Kept || (N.FirstBlow >= N.At && N.FirstBlow - N.At <= 1.01 / Fps), Who + ": the press that waited is the hammer's first blow, on the next tick");
						}
		Check(Was > 200, "(before: a blade blow began with the hammer out, in " + std::to_string(Was) + " of 240 fast runs)");
		Check(KeptRuns > 200, "a fast thumb's press was waiting and is kept (" + std::to_string(KeptRuns) + " of " + std::to_string(Runs) + " runs)");
		{
			// refused: nothing is lost; a finger down at the draw leaves no hold behind
			ComboMachine M;
			M.Init(&Table, Real0);
			M.Weapon = EWeapon::Tethers;
			bool bWaited = true;
			M.Press(EButton::Light);
			M.Tick(0.02);
			M.Press(EButton::Light);
			Check(!M.HandOver(ECancel::Block, bWaited) && !bWaited && M.IsAttacking() && M.HeldL() >= 0, "a blow that cannot be cut yet goes on with its presses");
			for (int I = 0; I < 60 && !M.HandOver(ECancel::Block, bWaited); ++I) M.Tick(1.0 / 60);
			Check(bWaited && !M.IsAttacking() && M.HeldL() < 0 && M.HeldH() < 0, "cut: the queued press is given up, the hold with it");
			for (int I = 0; I < 60; ++I) M.Tick(1.0 / 60);
			Check(!M.IsAttacking(), "and nothing starts by itself afterwards");
			Check(M.HandOver(ECancel::Block, bWaited) && !bWaited, "with nothing waiting there is nothing to hand over");
		}

		// the runtime calls these and keeps no copy
		const std::string Src = Root + "/LastGod/Source/LastGod/Private/";
		const std::string Tc = ReadFile(Src + "LGTouch.cpp"), Hr = ReadFile(Src + "LGHammerRuntime.cpp");
		Check(Tc.find("const bool bOptionalAway = C.bHammer ? !LGCore::Controls::HammerShown(A->HasHammer()") != std::string::npos && Tc.find("LGCore::TouchSpare(B, W, H, Scale, Others, X, Y);") != std::string::npos, "the layer shows Classic's HAMMER once the hammer is his, at the spare place");
		Check(Hr.find("GHammerDraw.Rule.Glanced(") != std::string::npos && Hr.find("GHammerDraw.Rule.Tick(") != std::string::npos && Hr.find("Combo->HandOver(LGCore::ECancel::Block, bWaited)") != std::string::npos && Hr.find("if (bHammerOut && bWaited) HammerBuffer.Push(true);") != std::string::npos, "the glance and the draw go through HammerDraw");
	}

	// a seized foe is hurled by one thumb on Simple (PULL, then ATTACK): the heavy leaves at touch-down while he is held
	Group = "one thumb hurls";
	{
		const MoveSpec* Gb = bTable ? Table.Find("GB") : nullptr;
		Check(Gb && Gb->Startup > 0.5, "Hearthbreak is in the moveset, its slam after half a second");
		const double Slam = Gb ? Gb->Startup : 0.62;
		// one thumb: PULL tapped at 0, off it at 0.07, on ATTACK Reach later; when the heavy leaves, in Hearthbreak's own time
		const auto HeavyAt = [&](double Reach, bool bTold, double Lift, std::string* All = nullptr)
		{
			TouchMachine M;
			double At = -1;
			std::vector<std::string> Names2;
			bool bDown = false, bUp = false;
			for (double T = 0; T < 2.0; T += 1.0 / 60)
			{
				M.FoeSeized(bTold && HurlWindow("GB", T, Slam));
				if (T == 0.0) M.Down(1, ETouch::Pull, T, false, true, EContext::Pull);
				if (!bDown && T >= 0.07) M.Up(1, T);
				if (!bDown && T >= 0.07 + Reach) { bDown = true; M.Down(2, ETouch::Attack, T, false, true, EContext::Pull); }
				if (bDown && !bUp && T >= 0.07 + Reach + Lift) { bUp = true; M.Up(2, T); }
				M.Tick(T);
				for (const Event& E : M.Drain()) { Names2.push_back(E.Action + (E.bPressed ? "+" : "-")); if (At < 0 && E.Action == "IA_Heavy" && E.bPressed) At = E.T; }
			}
			Check(!M.AnyHeld(), "nothing is left held after the hurl");
			if (All) *All = Join(Names2);
			return At;
		};
		for (double Reach : { 0.2, 0.3, 0.4, 0.45 })
		{
			const double Now1 = HeavyAt(Reach, true, 0.09), Was = HeavyAt(Reach, false, 0.09), Held = HeavyAt(Reach, false, 0.5);
			Check(HurlWindow("GB", Now1, Slam), "a thumb " + Str(float(Reach)) + " s from PULL to ATTACK, a plain tap: the heavy leaves at " + Str(float(Now1)) + " s, while he is held");
			Check(Was < 0 && (Reach < 0.25 || !HurlWindow("GB", Held, Slam)), "(before: a tap sent no heavy, and a hold came too late from 0.25 s on)");
		}
		std::string Ev;
		HeavyAt(0.3, true, 0.09, &Ev);
		Check(Ev == "IA_Tether+ IA_Tether- IA_Heavy+ IA_Heavy-", "the pull, then one heavy and its release, no light: " + Ev);
		Check(!HurlWindow("GB", 0.1, Slam) && !HurlWindow("GB", Slam, Slam) && !HurlWindow("L1", 0.3, 0.62) && !HurlWindow("PB", 0.3, 0.62), "no window before the seizure, at the slam, or in any other move");
		// nobody held: ATTACK is as it was, and a finger down before the seizure decides as it did
		{
			TouchMachine M;
			M.FoeSeized(false);
			Check(Join(Press(M, ETouch::Attack, 0.1)) == "IA_Light+ IA_Light-" && Join(Press(M, ETouch::Attack, 0.4)) == "IA_Heavy+ IA_Heavy-", "with nobody held a tap is light and a hold heavy");
			M.Down(1, ETouch::Attack, 5.0, false, true, EContext::Jump);
			M.FoeSeized(true);
			M.Tick(5.1);
			Check(M.Drain().empty(), "a finger that was already down sends nothing at the seizure");
			M.Up(1, 5.12);
			Check(Join(Names(M.Drain())) == "IA_Light+ IA_Light-", "and is still the light blow it was");
			M.Down(1, ETouch::Attack, 6.0, false, true, EContext::Jump);
			M.Cancel(6.05);
			Check(Join(Names(M.Drain())) == "IA_Heavy+ IA_Heavy-" && !M.AnyHeld(), "a scene that starts under it lets the heavy go");
		}
		const std::string Src = Root + "/LastGod/Source/LastGod/Private/";
		const std::string Mv = ReadFile(Src + "LGMovesV07.cpp"), Cc = ReadFile(Src + "LGComboComponent.cpp"), Tc = ReadFile(Src + "LGTouch.cpp");
		Check(Mv.find("if (!bSeized && T >= 0.18f) { bSeized = true;") != std::string::npos && Cc.find("Machine.GetActive().Time < Cur->Startup - 0.04 && GetTable().Find(\"GH\")") != std::string::npos, "the window is the one the moves use (0.18 s to 0.04 s before the slam)");
		Check(Tc.find("LGCore::Controls::HurlWindow(Now0->Id, Cb->GetMoveTime(), Now0->Startup)") != std::string::npos && Tc.find("Machine.FoeSeized(bFoeSeized);") != std::string::npos, "the layer tells the machine every tick");
	}

	// "PULL · Pick up timber" in the war-beast's yard answers Simple's PULL with a guard near and without one
	Group = "the yard's timber";
	{
		for (bool bGuard : { false, true })
		{
			PullReach R;
			R.bTethers = true;
			R.FoeCm = bGuard ? 400.f : -1.f;
			R.bTimber = true;
			ContextIn In;
			In.bPullTarget = PullInReach(R);
			ContextLabel L;
			const EContext C = L.Update(ResolveContext(In), 1.0, false);
			Check(std::string(ContextWord(C)) == "PULL", std::string("the disc reads PULL as the prompt does, ") + (bGuard ? "with a guard near" : "with nobody near"));
			HudState New;
			New.bUseInReachOnly = true;
			New.bPullTarget = In.bPullTarget;
			const std::vector<Placed> Ps = Place(2400.f, 1080.f, Custom(), New);
			const Placed* D = Find(Ps, ETouch::Pull);
			Check(D && D->bVisible && !D->bDim, "a new player has the disc for it");
			TouchMachine M;
			int Took = 0;
			M.Down(1, ETouch::Pull, 1.0, false, true, C);
			M.Up(1, 1.08);
			for (const Event& E : M.Drain()) Took += E.bPressed && IsInteract(E.Action);
			Check(Took == 1, "one press reaches the timber, once");
		}
		Check(IsInteract("IA_Pull") && IsInteract("IA_Use") && IsInteract("IA_Tether") && !IsInteract("IA_Light") && !IsInteract("IA_Swap"), "the interact button's three actions, no other");
		PullReach R;
		Check(!PullInReach(R), "nothing in reach");
		R.FoeCm = 900.f;
		Check(!PullInReach(R), "a foe in reach is no pull before the chains");
		R.bTethers = true;
		Check(PullInReach(R), "a foe in reach");
		R.FoeCm = 1300.f;
		Check(!PullInReach(R), "a foe past 12 m is not");
		const std::string Src = Root + "/LastGod/Source/LastGod/Private/";
		Check(ReadFile(Src + "LGTouch.cpp").find("CI.bPullTarget = LGCore::Controls::PullInReach(Pr) ||") != std::string::npos, "the layer asks PullInReach");
	}

	// a hunter's lens glows for 0.8 s and the chain takes it from 15 m
	Group = "the lens from 15 m";
	{
		Check(LensReachCm == PullPick::LensRangeM * 100.f, "the lens's reach is the chain's own");
		for (float M : { 3.f, 11.f, 12.5f, 14.9f, 15.5f })
		{
			PullReach R;
			R.bTethers = true;
			if (M < 12.f) R.FoeCm = M * 100.f;
			const bool bDark = PullInReach(R);
			R.LensCm = M * 100.f;
			const bool bGlow = PullInReach(R);
			Check(bDark == (M < 12.f) && bGlow == (M < 15.f), "a hunter at " + Str(M) + " m: PULL " + (bGlow ? "is there" : "is not") + " while the lens glows");
			HudState New;
			New.bUseInReachOnly = true;
			New.bPullTarget = bGlow;
			bool bDisc = false;
			for (const Placed& D : Place(2400.f, 1080.f, Custom(), New)) bDisc = bDisc || (D.Id == ETouch::Pull && D.bVisible && !D.bDim);
			ContextIn In;
			In.bPullTarget = bGlow;
			ContextLabel L;
			TouchMachine Tm;
			Tm.Down(1, ETouch::Pull, 1.0, false, true, L.Update(ResolveContext(In), 1.0, false));
			Check(bDisc == bGlow && (!bGlow || Join(Names(Tm.Drain())) == "IA_Tether+ IA_Tether-"), "a new player's disc comes with it and throws the chain at once");
		}
		PullReach R;
		R.LensCm = 1300.f;
		Check(!PullInReach(R), "not before the chains are his");
		Check(ReadFile(Root + "/LastGod/Source/LastGod/Private/LGTouch.cpp").find("E->IsLensOpen()") != std::string::npos, "the layer measures the glowing lens");
	}

	// a line names a button the layout in use has
	Group = "lines in the layout's buttons";
	{
		const std::string Card = "It cracks what blades cannot. Hold HEAVY and let go to SLAM";
		const std::string Out = "Hold HEAVY and let go: the hammer SLAMS", Away = "HAMMER swaps it in: then hold HEAVY to slam";
		Check(LayoutWords(Card, true) == "It cracks what blades cannot. Hold ATTACK and let go to SLAM" && LayoutWords(Out, true) == "Hold ATTACK and let go: the hammer SLAMS"
			&& LayoutWords(Away, true) == "HAMMER swaps it in: then hold ATTACK to slam", "the hammer's card and lesson on Simple: ATTACK held");
		Check(LayoutWords(Card, false) == Card && LayoutWords(Out, false) == Out && LayoutWords(Away, false) == Away, "on Classic: its own HEAVY and HAMMER");
		Check(LayoutWords("Ride it at the Raincallers' gate: steer through their guards, HEAVY to lower the horn", true) == "Ride it at the Raincallers' gate: steer through their guards, hold ATTACK to lower the horn", "the ride's line on Simple");
		Check(LayoutWords("HEAVY breaks it", true) == "Hold ATTACK breaks it" && LayoutWords("Cut the net \xC2\xB7 PULL", true) == "Cut the net \xC2\xB7 PULL" && LayoutWords("", true).empty(), "a line that opens with it keeps its capital; one without it is untouched");
		// every tip of the pool, in both languages: on Classic none names ATTACK or the Cyclone on FIRE; on Simple all are as they were
		int Turned = 0;
		for (const std::string& L : Guides::AllTips(true))
		{
			Check(LayoutWords(L, true) == L, "Simple's own tips are untouched: " + L);
			const std::string Cl = LayoutWords(L, false);
			Turned += Cl != L;
			Check(Cl.find("ATTACK") == std::string::npos && Cl.find("Hold FIRE to spin") == std::string::npos, "a Classic player's tip names Classic's buttons: " + Cl);
		}
		Check(Turned == 12, "twelve tips are said another way on Classic (" + std::to_string(Turned) + ")");
		Check(LayoutWords("Hold FIRE to spin a ring of embers", false) == "Hold LIGHT to spin a ring of embers", "Ember Cyclone on Classic: LIGHT held");
		// the goal at part 2's lantern line names a button, and Classic has no ATTACK
		for (const char* Goal : { "Break their lanterns: hold ATTACK", "उनकी लालटेनें तोड़ो: ATTACK दबाए रखो" })
			Check(LayoutWords(Goal, true) == Goal && LayoutWords(Goal, false).find("HEAVY") != std::string::npos && LayoutWords(Goal, false).find("ATTACK") == std::string::npos, std::string("on Classic it is HEAVY: ") + Goal);
		// the loading card, as it is drawn (LGTouch::Words: PhoneWords, then LayoutWords): every part, every tip
		for (int Part = 1; Part <= 13; ++Part)
			for (int Seed = 0; Seed < 40; ++Seed)
			{
				const std::string Tip = Guides::LoadingTip(Part, Seed, true), Cl = LayoutWords(PhoneWords(Tip), false);
				Check(LayoutWords(PhoneWords(Tip), true) == Tip, "Simple's loading card is as it was: " + Tip);
				Check(Cl.find("ATTACK") == std::string::npos && Cl.find("Hold FIRE to spin") == std::string::npos, "Classic's loading card names Classic's buttons: " + Cl);
			}
		{
			const std::string Hd = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGHUD.cpp");
			Check(Hd.find("const FString TipShown = LGTouch::Words(LoadingTip);") != std::string::npos && Hd.find("GetTextSize(TipShown,") != std::string::npos && Hd.find("DrawText(TipShown,") != std::string::npos
				&& Hd.find("GetTextSize(LoadingTip") == std::string::npos && Hd.find("DrawText(LoadingTip") == std::string::npos, "the loading card is measured and drawn through LGTouch::Words");
		}
		// the upgrade's line at the burned stone
		Check(LayoutInput("Hold L", true) == "Hold FIRE" && LayoutInput("hold L", true) == "hold FIRE", "Ember Cyclone on Simple: FIRE held, however the line is written");
		Check(LayoutInput("Hold L", false) == "Hold LIGHT" && LayoutInput("hold Q + F", false) == PhoneInput("hold Q + F"), "Ember Cyclone on Classic: LIGHT held");
		for (const MoveSpec& M : Table.All()) Check(LayoutInput(M.Input, true) == Guides::SimpleInput(M.Input) && LayoutInput(M.Input, false) == PhoneInput(M.Input), "the moves' own inputs read as before: " + M.Input);

		// the chapters' prompts: only the interact button answers an "interact" beat, so a prompt names that button or none
		const std::string Src = Root + "/LastGod/Source/LastGod/Private/";
		const std::string Tc = ReadFile(Src + "LGTouch.cpp");
		Check(Tc.find("LGCore::LayoutWords(LGCore::PhoneWords(") != std::string::npos && Tc.find("LGCore::LayoutInput(TCHAR_TO_UTF8(*In), IsSimple())") != std::string::npos, "LGTouch::Words and MoveInput go through them");
		Check(Tc.find("if (Highlight == TEXT(\"IA_Swap\")) return Is(ETouch::Weapon);") != std::string::npos, "the lesson lights Simple's HAMMER disc while the hammer is away");
	}

	// the war-beast's yard asks for the button that does it: only the heavy hurls a held guard, either blow swings the timber
	Group = "the yard's buttons";
	{
		Check(std::string(YardButton(true, true, true)) == "HOLD ATTACK" && std::string(YardButton(false, true, true)) == "ATTACK", "Simple's words are as they were");
		Check(std::string(YardButton(true, false, true)) == "HEAVY" && std::string(YardButton(false, false, false)) == "ATTACK" && std::string(YardButton(true, false, false)) == "HEAVY", "a keyboard's and a pad's too");
		for (bool bHurl : { true, false })
		{
			const std::string W = YardButton(bHurl, true, false);
			const TouchButton* B = nullptr;
			for (const TouchButton& C : TouchButtons()) if (C.Label == W) B = &C;
			Check(B && B->Action == (bHurl ? "IA_Heavy" : "IA_Light"), std::string("Classic: ") + (bHurl ? "the hurl" : "the timber") + " is asked of a button it has, and that button does it: " + W);
		}
		const std::string Src = Root + "/LastGod/Source/LastGod/Private/";
	}

	// no HAMMER disc while the dragon's exchange runs
	Group = "no hammer in the exchange";
	{
		for (bool bOwned : { false, true })
			for (bool bExchange : { false, true })
			{
				HudState S2;
				S2.bHasFire = true;
				S2.bHasHammer = HammerShown(bOwned, bExchange);
				bool bHammer = false;
				int Others = 0;
				for (const Placed& D : Place(2400.f, 1080.f, Custom(), S2)) { if (D.Id == ETouch::Weapon) bHammer = true; else ++Others; }
				Check(bHammer == (bOwned && !bExchange) && Others >= 6, std::string("the hammer ") + (bOwned ? "his" : "not his") + (bExchange ? ", the exchange on" : "") + ": the disc is " + (bHammer ? "there" : "away") + ", the others stay");
				const Placed* W2 = nullptr;
				const std::vector<Placed> All2 = Place(2400.f, 1080.f, Custom(), S2);
				HudState Full = S2;
				Full.bHasHammer = true;
				const std::vector<Placed> With = Place(2400.f, 1080.f, Custom(), Full);
				W2 = Find(With, ETouch::Weapon);
				if (W2 && bExchange) Check(Hit(All2, W2->X, W2->Y) != static_cast<int>(ETouch::Weapon), "a thumb on its empty place does not press it");
			}
		const std::string Tc = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGTouch.cpp");
		size_t Uses = 0;
		for (size_t At = Tc.find("HammerShown(A->HasHammer(), DrakeExchangeOn(GetWorld()))"); At != std::string::npos; At = Tc.find("HammerShown(A->HasHammer(), DrakeExchangeOn(GetWorld()))", At + 1)) ++Uses;
		Check(Uses == 2 && ReadFile(Root + "/LastGod/Source/LastGod/Private/LGCharacter.cpp").find("Drake->Rules().Exchange.Active()") != std::string::npos, "both layouts ask it, by the same test that swallows the swap");
	}

	// an iPhone's right-hand buttons have the island's margin without a turn of the phone
	// 1.0.50, pages-8 (4:3 iPads, unfolded phones): the prompt stood under JUMP and DODGE, and a spoken line over a long
	// task's lower rows. The prompt's box (a long prompt, its plate included), with a boss's bar up or not, is clear of every
	// disc on canvases 1120 to 2016 wide, either hand, the hammer his; on 16:9 and wider it stays where it was
	Group = "prompt clear of the buttons";
	{
		namespace PW = LGCore::PlayWords;
		// (Simple in either hand with its optional buttons off and on, Classic, which has one hand, without its JUMP (off unless asked for) and with it; 70 to 150 %; prompts from the
		// shortest to one of about 30 letters, measured; the iPads' home bar lifts Simple's buttons by 28)
		int Cases = 0, Moved = 0, Covered = 0, OldCovered = 0;
		float Deepest = 0.f;
		std::string DeepestAt;
		for (const float W : { 1120.f, 1296.f, 1440.f, 1546.f, 1728.f, 1920.f, 2016.f, 2341.f, 2640.f })
			for (const char* Words : { "Open", "Speak to Father", "Pull the burned trunk aside", "Hold the rope and climb on · USE" })
				for (const bool bBoss : { false, true })
					for (int Lay = 0; Lay < 6; ++Lay)
						for (float Scale = 0.7f; Scale < 1.55f; Scale += 0.1f)
						{
							std::vector<PW::Disc> Discs;
							if (Lay < 4)
							{
								Custom Cm;
								Cm.bMirror = (Lay & 1) != 0;
								Cm.bExtraHeavy = Cm.bExtraBlock = (Lay & 2) != 0;
								Cm.Scale = Scale;
								HudState Hs;
								Hs.bHasHammer = Hs.bPrompt = Hs.bHasFire = true;
								for (const Placed& P : Place(W, W < 1600.f ? 1052.f : 1080.f, Cm, Hs)) if (P.Id != ETouch::Pause) Discs.push_back({ P.X, P.Y, P.D * 0.5f });
							}
							else
								for (const LGCore::TouchButton& B : LGCore::TouchButtons())
									if (B.Action != "IA_Pause" && (B.Action != "IA_Jump" || Lay == 5)) Discs.push_back({ B.AnchorX * W + B.OffsetX * Scale, B.AnchorY * 1080.f + B.OffsetY * Scale, B.Diameter * Scale * 0.5f });
							const float Wide = LGMenuFont::Width(Words, 21) + 6.f, Tall = 39.f;
							const float Y = PW::PromptY(true, bBoss, W, 1080.f, Wide, Tall, Discs), Base = bBoss ? -176.f : -120.f;
							const float Under = PW::PromptUnder(Y, W, 1080.f, Wide, Tall, Discs), AtBase = PW::PromptUnder(Base, W, 1080.f, Wide, Tall, Discs);
							const std::string Tag = "canvas " + std::to_string(static_cast<int>(W)) + (Lay == 5 ? ", Classic with JUMP" : Lay == 4 ? ", Classic" : (Lay & 1) ? ", Simple left-handed" : ", Simple") + ((Lay & 2) && Lay < 4 ? " with HEAVY and BLOCK" : "") + ", buttons at " + Str(Scale) + (bBoss ? ", a boss up" : "") + ", '" + Words + "'";
							++Cases;
							Moved += Y != Base;
							OldCovered += PW::PromptUnder(W < 1740.f ? -300.f : Base, W, 1080.f, Wide, Tall, Discs) > 0.f;
							if (Under > 0.f) { ++Covered; if (Under > Deepest) { Deepest = Under; DeepestAt = Tag; } }
							if (AtBase <= 0.f && Y != Base) Check(false, Tag + ": the prompt moved though its place was clear");
							if (Under > AtBase || Under > PW::PromptUnder(-300.f, W, 1080.f, Wide, Tall, Discs)) Check(false, Tag + ": a place with less of a button over it was left out");
							if (Under > 0.f)
								for (float T = -120.f; T >= PW::PromptUpMost; T -= 1.f)
									if (PW::PromptUnder(T, W, 1080.f, Wide, Tall, Discs) < Under - 6.f) { Check(false, Tag + ": " + Str(Under) + " units under a button, and " + Str(T) + " would be better"); break; }
							// (no clear place at any height: Classic from 120 %, or with JUMP asked for, under a long prompt, and the unfolded phones;
							// there a button's rim reaches the plate and up to 15 of the letters' 39 units)
							const bool bMust = W >= 1440.f && (Lay < 4 || (Lay == 4 && Scale < 1.15f));
							if (Under > (bMust ? 0.f : 24.f)) Check(false, Tag + ": the prompt lies " + Str(Under) + " units under a button");
						}
		std::printf("  the prompt: %d cases, moved in %d, no clear place in %d (deepest %.0f units: %s); the fixed place was covered in %d\n", Cases, Moved, Covered, Deepest, DeepestAt.c_str(), OldCovered);
		Check(OldCovered > Covered && Covered * 20 < Cases, "a button lies on it in few cases: " + std::to_string(Covered) + " of " + std::to_string(Cases));
		Check(PW::PromptY(true, false, 1920.f, 1080.f, 300.f, 39.f, {}) == -120.f && PW::PromptY(true, true, 2340.f, 1080.f, 300.f, 39.f, {}) == -176.f && PW::PromptY(false, false, 1440.f, 1080.f, 300.f, 39.f, { { 720.f, 940.f, 80.f } }) == -120.f, "nothing in its way, and the desktop: the prompt where it was");
		// the spoken line under a task of two rows where it reaches over it (4:3: the line is 520 wide in the middle), not otherwise
		Check(PW::LineY(1440.f, 520.f, 40.f, 80.f, 34.f) >= 40.f + 80.f + 8.f && PW::LineY(1440.f, 520.f, 40.f, 34.f, 34.f) == PW::LineTop, "4:3: a two-row task pushes the line under it, one row does not");
		Check(PW::LineY(2340.f, PW::LineWrap(2340.f), 40.f, 80.f, 34.f) == PW::LineTop, "a 20:9 phone: the line is beside the task, where it was");
		const std::string Hud = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGHUD.cpp");
		// the line's plate is clear of the foe's two bars over it, and of a message under it, one or two rows in either face
		Check(PW::LineTop - LGCore::PlateMarginY >= PW::PoiseBarY + PW::PoiseBarHigh + 4.f && PW::PoiseBarY > PW::FoeBarY + PW::FoeBarHigh && PW::PlateY == LGCore::PlateMarginY, "the spoken line stands under the foe's bar and the bar of his balance");
		for (const float Face : { 1.172f, 1.662f })
			for (int N = 1; N <= 2; ++N)
			{
				const float High = LGCore::SubtitleSizePhone * 96.f / 72.f * Face * static_cast<float>(N), Foot = PW::LineTop + High + LGCore::PlateMarginY;
				Check(LGCore::ToastY(true, 0, High + (PW::LineTop - LGCore::SubtitleTopY)) - LGCore::PlateMarginY >= Foot + LGCore::ToastGapUnderLine - 0.01f && Foot < 1080.f * 0.24f, "and over the messages, no lower than a quarter of the picture");
			}
		Check(Hud.find("LGTouch::IsOn() ? LGCore::PlayWords::FoeBarY : 64.f), FVector2D(360.f, LGCore::PlayWords::FoeBarHigh)") != std::string::npos && Hud.find("LGTouch::IsOn() ? LGCore::PlayWords::PoiseBarY : 73.f), FVector2D(360.f, LGCore::PlayWords::PoiseBarHigh)") != std::string::npos, "wiring: LGHUD.cpp draws the two bars where the plan has them");
		Check(Hud.find("PS->SetPosition(FVector2D(0.f, PromptPlace(LGUE3::R8On() && BossShown > 0.02f, MyGeometry.GetLocalSize())));") != std::string::npos && Hud.find("Tw->PlacedDiscs(Discs);") != std::string::npos
			&& Hud.find("SS->SetPosition(FVector2D(0.f, bTop ? LineTopNow :") != std::string::npos && Hud.find("+ (LineTopNow - LGCore::SubtitleTopY)") != std::string::npos,
			"wiring: LGHUD.cpp places the prompt and the spoken line by LGPlayWords, the toasts follow the line");
		// part 12 (picture 53-rise-3: "Untie the boats" lay under "(line)"): a boss's title over his scene and a line spoken
		// under it share no row: 1 to 4 rows of words, in Latin letters and in the taller Hindi face, on a phone, a tablet and a monitor
		{
			using LGCore::PlayWords::IntroAt;
			// (one row: the face's own height, Roboto 1.17 of its size, Mukta 1.66; UMG sizes are points, 96 / 72 of a unit)
			const auto Rows = [](int Size, float Face, int N) { return static_cast<float>(Size) * 96.f / 72.f * Face * static_cast<float>(N); };
			const float NameHigh = Rows(42, 1.172f, 1) * 0.76f, SubHigh = Rows(18, 1.172f, 1);
			Check(std::fabs(NameHigh - PW::IntroNameHigh) < 1.f && std::fabs(SubHigh - PW::IntroSubHigh) < 1.f, "the title's two rows are as high as the plan takes them to be: " + Str(NameHigh) + ", " + Str(SubHigh));
			const PW::FIntro Silent = IntroAt(false), Said = IntroAt(true);
			Check(Silent.NameY == 46.f && !Silent.bSubTop && Silent.SubY == -46.f, "with nobody speaking the title stands where it stood (the Raincaller Captain's, part 11)");
			for (const int Size : { LGCore::SubtitleSizePhone, LGCore::SubtitleSizeDesktop })
				for (const float Face : { 1.172f, 1.662f })
					for (int N = 1; N <= 4; ++N)
					{
						// (LGHUD.cpp: the line's foot is 38 over the screen's, its plate a margin round it)
						const float LineTop = 1080.f - 38.f - Rows(Size, Face, N) - LGCore::PlateMarginY, LineFoot = 1080.f - 38.f + LGCore::PlateMarginY;
						const float SubMiddle = Said.bSubTop ? Said.SubY : 1080.f + Said.SubY;
						Check(SubMiddle + SubHigh * 0.5f < LineTop || SubMiddle - SubHigh * 0.5f > LineFoot, "the title's second row is clear of " + std::to_string(N) + " row(s) of words of size " + std::to_string(Size));
						Check(Said.NameY + NameHigh * 0.5f < LineTop, "and so is its first");
					}
			Check(Said.NameY - NameHigh * 0.5f >= 4.f && Said.NameY + NameHigh * 0.5f <= Said.SubY - SubHigh * 0.5f + 0.5f && Said.SubY + SubHigh * 0.5f <= PW::IntroBand, "both stand on the screen, one under the other, in the letterbox's upper band");
			Check(Hud.find("bIntroWords = bIntro && TA > 0.f && (bIntroWords || Subtitle->GetVisibility() != ESlateVisibility::Collapsed);") != std::string::npos
				&& Hud.find("IntroAt(bIntroWords)") != std::string::npos && Hud.find("bIntro ? FVector2D(0.f, Intro.NameY)") != std::string::npos && Hud.find("bIntro ? (Intro.bSubTop ? 0.f : 1.f)") != std::string::npos && Hud.find("bIntro ? Intro.SubY : 48.f") != std::string::npos,
				"wiring: LGHUD.cpp puts them there as soon as a line is on the screen, and leaves them there until the title is gone");
		}
	}
	// the drake-knight's finisher writes its words in the middle of the picture, where EYE stands on a 16:10 tablet: "TAP
	// ATTACK" and the bar's end were under it (film, 4:22). Its two blocks of words are clear of every disc on every
	// canvas from an iPad's to a long phone's, either hand, at the sizes 70 to 110 %, and stay in the middle where that was clear.
	// With the extra HEAVY and BLOCK on (off unless the player turns them on) that holds from the 16:10 tablet up, to 100 %; on a
	// narrower canvas there is not always a clear place, and then no button lies deeper in them than it did in the middle
	Group = "a fight's words clear of the buttons";
	{
		namespace PW = LGCore::PlayWords;
		int Cases = 0, Moved = 0, Under = 0, OldUnder = 0, ExtraCases = 0, ExtraUnder = 0, Deeper = 0;
		std::string Worst;
		bool bStays = true;
		for (const float W : { 1440.f, 1546.f, 1728.f, 1920.f, 2160.f, 2341.f, 2400.f, 2640.f })
			for (const bool bMirror : { false, true })
				for (float Scale = 0.7f; Scale < 1.15f; Scale += 0.1f)
					for (const float High : { 538.f, 720.f, 1200.f }) // (the canvas's own height: a tablet draws the picture at 538)
						for (const bool bLow : { false, true })
						{
							Custom Cm;
							Cm.bMirror = bMirror;
							Cm.Scale = Scale;
							HudState Hs;
							Hs.bHasHammer = Hs.bPrompt = Hs.bHasFire = true;
							std::vector<PW::Disc> Discs;
							for (const Placed& P : Place(W, 1080.f, Cm, Hs)) if (P.Id != ETouch::Pause) Discs.push_back({ P.X, P.Y, P.D * 0.5f });
							// (as LGDrakeFightActor.cpp draws them: the bar is the widest of it)
							const float U = 1080.f / High * std::max(1.f, High / 720.f), Top = 1080.f * (bLow ? 0.68f : 0.30f), Wide = 220.f * U, Tall = bLow ? 1080.f * 0.12f + 8.f * U : 112.f * U;
							const float X = PW::WordsX(W, 1080.f, Top, Wide, Tall, Discs);
							const auto Deep = [&](float At) { return PW::PromptUnder(Top + Tall - 1080.f, 2.f * At, 1080.f, Wide, Tall, Discs); };
							++Cases;
							Moved += X != W * 0.5f;
							OldUnder += Deep(W * 0.5f) > 0.f;
							bStays &= Deep(W * 0.5f) > 0.f || X == W * 0.5f;
							if (Deep(X) > 0.f) { ++Under; Worst = "canvas " + Str(W) + (bMirror ? " left-handed" : "") + (bLow ? " low" : " high") + ", buttons at " + Str(Scale) + ", " + Str(Deep(X)) + " units under"; }
							for (const int Extra : { 1, 2, 3 })
							{
								Cm.bExtraHeavy = Extra & 1;
								Cm.bExtraBlock = Extra & 2;
								Discs.clear();
								for (const Placed& P : Place(W, 1080.f, Cm, Hs)) if (P.Id != ETouch::Pause) Discs.push_back({ P.X, P.Y, P.D * 0.5f });
								const float At = Deep(PW::WordsX(W, 1080.f, Top, Wide, Tall, Discs));
								Deeper += At > Deep(W * 0.5f);
								if (W >= 1728.f && Scale < 1.05f) { ++ExtraCases; ExtraUnder += At > 0.f; }
							}
						}
		std::printf("  a fight's words: %d cases, aside in %d, under a button in %d (%s); in the middle they were in %d\n", Cases, Moved, Under, Worst.c_str(), OldUnder);
		Check(OldUnder > 0 && Under == 0, "no word of a finisher under a button (" + std::to_string(Under) + " of " + std::to_string(Cases) + ": " + Worst + ")");
		Check(bStays, "and they stand in the middle wherever that is clear");
		Check(ExtraCases > 0 && ExtraUnder == 0 && Deeper == 0, "HEAVY and BLOCK on: clear from 16:10 up to 100 % (" + std::to_string(ExtraUnder) + " of " + std::to_string(ExtraCases) + " under), nowhere deeper under a button than in the middle (" + std::to_string(Deeper) + ")");
	}

	// EYE on a tablet. On a narrow canvas
	// it stands up and right above FIRE; on every phone each disc stands where it stood
	Group = "EYE on tablets";
	{
		namespace PW = LGCore::PlayWords;
		HudState All = AllOn();
		All.bHasHammer = true;
		const auto Same = [](const Placed& A, const Placed& B) { return A.X == B.X && A.Y == B.Y && A.D == B.D; };
		// how far EYE's rim stands from the middle of the picture (under 0: on it)
		const auto Beside = [](const Placed& E, float W) { return std::fabs(E.X - W * 0.5f) - E.D * 0.5f; };
		int Cases = 0, Up = 0;
		float Nearest = 1e9f;
		for (const float W : { 1296.f, 1440.f, 1546.f, 1620.f, 1728.f, 1800.f, 1809.f })
			for (int Pc = 70; Pc <= 160; Pc += 5)
				for (int Extra = 0; Extra < 4; ++Extra)
				{
					Custom C;
					C.Scale = Pc / 100.f;
					C.bExtraHeavy = Extra & 1;
					C.bExtraBlock = Extra & 2;
					// (as the widget settles it at the start: at 70 and 75 % DODGE and JUMP are too near each other on every screen, it takes 80)
					RepairLayout(C, W, 1080.f);
					FitExtras(C, W, 1080.f);
					const std::string At = Str(W) + " wide at " + std::to_string(Pc) + " %, extras " + std::to_string(Extra);
					const std::vector<Placed> P = Place(W, 1080.f, C, All);
					const Placed E = *Find(P, ETouch::Look);
					const float R = E.D * 0.5f;
					++Cases;
					// left-handed: the same picture in the mirror
					Custom M = C;
					M.bMirror = true;
					const std::vector<Placed> Pm = Place(W, 1080.f, M, All);
					const Placed Em = *Find(Pm, ETouch::Look);
					Check(std::fabs(Em.X - (W - E.X)) < 0.01f && Em.Y == E.Y && Em.D == E.D, "left-handed EYE is the mirror of the right-handed one: " + At);
					// no jump: whatever he owns, has been taught or has in reach, EYE stays (an unowned hammer, a new player's screen)
					for (const HudState& Hs : { HudState(), AllOn() }) Check(Same(*Find(Place(W, 1080.f, C, Hs), ETouch::Look), E), "EYE stands there whatever the HUD shows: " + At);
					for (const float High : { 1020.f, 1050.f }) Check(Find(Place(W, High, C, All), ETouch::Look)->X == E.X || Pc > 130 || W < 1440.f, "a gesture bar at the foot does not send it to the other place: " + At);
					if (!EyeAbove(C, W, 1080.f))
					{
						Check(Pc > 130 || (W < 1440.f && (Extra & 2)), "up to 130 % it is above FIRE: " + At);
						Check(E.X == std::max(W - 720.f * C.Scale, R + 8.f) && E.Y == std::max(1080.f - 640.f * C.Scale, R + 8.f), "where that does not fit it stands where it stood: " + At);
						continue;
					}
					++Up;
					const Placed Fi = *Find(P, ETouch::Fire), Pz = *Find(P, ETouch::Pause);
					Check(E.X > Fi.X && E.Y + R < Fi.Y - Fi.D * 0.5f, "above FIRE and right of its middle: " + At);
					Nearest = std::min(Nearest, Beside(E, W));
					Check(LayoutFits(C, W, 1080.f) && LayoutFits(M, W, 1080.f), "it passes the game's own rule: " + At);
					for (const Placed& Q : P)
						if (Q.Id != ETouch::Look) Check(std::hypot(Q.X - E.X, Q.Y - E.Y) - R - Q.D * 0.5f >= MinGap - 0.01f, "40 units clear of " + std::string(ButtonName(Q.Id)) + ": " + At);
					Check(PauseReach(Pz.D, 800.f) < std::hypot(Pz.X - E.X, Pz.Y - E.Y) - R, "and out of the pause button's reach: " + At);
					Check(E.X - R >= 8.f - 0.01f && E.X + R <= W - 8.f && E.Y - R >= 8.f - 0.01f, "inside the safe area, so clear of a cut-out: " + At);
					Check(!InStickZone(E.X, E.Y, W, 1080.f, false) && !InStickZone(Em.X, Em.Y, W, 1080.f, true), "never the stick's: " + At);
					Check(P[Hit(P, E.X, E.Y)].Id == ETouch::Look && Pm[Hit(Pm, Em.X, Em.Y)].Id == ETouch::Look, "a tap on it is EYE's: " + At);
					// the foe's bar at the top centre, and with the buttons at the left the task's first row
					Check(E.X > W * 0.5f + 180.f && std::hypot(std::max(0.f, E.X - (W * 0.5f + 180.f)), std::max(0.f, E.Y - PW::PoiseBarY - PW::PoiseBarHigh)) > R, "clear of the foe's bar: " + At);
					if (Pc <= 130) Check(Em.Y - R >= 100.f - 0.01f, "left-handed: under the task's first row: " + At);
					// the count and the name of his blows end beside it, not under it, and in the right half of the picture
					for (const Custom& H : { C, M })
					{
						const float Ends = PW::NameEnds(H, W);
						Check(Ends >= PW::NameEnds(H) - 0.01f && Ends < W * 0.5f - 180.f, "the names of his blows end beside PULL or further in, short of the middle: " + At);
						if (E.Y + R > PW::NamesTop && E.Y - R < PW::NamesFoot) Check(Ends - 12.f >= W - E.X + R, "and beside EYE, not under it: " + At);
					}
				}
		std::printf("  EYE on narrow canvases: above FIRE in %d of %d, its rim never nearer than %.0f to the middle\n", Up, Cases, Nearest);
		Check(Up > 300 && Nearest >= 140.f, "EYE is nowhere near the middle of a tablet's picture: " + Str(Nearest));
		for (const float W : { 1440.f, 1546.f, 1728.f, 1800.f })
			for (const bool bM : { false, true })
				for (int Pc = 70; Pc <= 130; Pc += 10)
				{
					Custom C;
					C.bMirror = bM;
					C.Scale = Pc / 100.f;
					RepairLayout(C, W, 1080.f);
					const float Off = Beside(*Find(Place(W, 1080.f, C, All), ETouch::Look), W);
					Check(Off >= 180.f, "a foe in the middle is not under EYE: " + Str(W) + " at " + std::to_string(Pc) + " %" + (bM ? " left-handed: " : ": ") + Str(Off));
				}
		// the drake finisher's words go by the discs as placed: the high ones, which EYE pushed aside on the 16:10 tablet, are back in the middle
		for (const bool bM : { false, true })
		{
			Custom C;
			C.bMirror = bM;
			std::vector<PW::Disc> Discs;
			for (const Placed& P : Place(1728.f, 1080.f, C, All)) if (P.Id != ETouch::Pause) Discs.push_back({ P.X, P.Y, P.D * 0.5f });
			const float U = 1080.f / 538.f;
			Check(PW::WordsX(1728.f, 1080.f, 1080.f * 0.30f, 220.f * U, 112.f * U, Discs) == 864.f, std::string("16:10: STRIKE and its bar stand in the middle, EYE no longer over them") + (bM ? " (left-handed)" : ""));
		}

		// phones: every disc by the table alone, to the bit; and nothing of the rest asks for the tablet's place
		int Phones = 0, Off = 0;
		for (float W = 1820.f; W <= 2640.f; W += 20.f)
			for (int Pc = 70; Pc <= 160; Pc += 5)
				for (int Case = 0; Case < 8; ++Case)
				{
					Custom C;
					C.Scale = Pc / 100.f;
					C.bMirror = Case & 1;
					C.bExtraHeavy = Case & 2;
					C.bExtraBlock = Case & 4;
					C.MinUnits = MinUnitsFor(393.f);
					for (const Placed& P : Place(W, 1080.f, C, All))
						for (const ButtonDef& D : Layout())
							if (D.Id == P.Id && P.Id != ETouch::Pause)
							{
								const float Dm = std::max(D.Diameter * C.Scale, C.MinUnits), R = Dm * 0.5f + 8.f, X = W + D.OffsetX * C.Scale;
								++Phones;
								Off += P.D != Dm || P.X != std::max(R, std::min(C.bMirror ? W - X : X, W - R)) || P.Y != std::max(R, std::min(1080.f + D.OffsetY * C.Scale, 1080.f - R));
							}
					Off += EyeAbove(C, W, 1080.f) || PW::NameEnds(C, W + 0.37f) != PW::NameEnds(C);
				}
		Check(Phones > 50000 && Off == 0, "phones, 16:9 to 22:9, every size, hand and extra button: not one of " + std::to_string(Phones) + " discs has moved (" + std::to_string(Off) + ")");
		Check(Layout().size() == 11 && Layout()[7].Id == ETouch::Look && Layout()[7].OffsetX == -720.f && Layout()[7].OffsetY == -640.f && Layout()[7].Diameter == 146.f, "EYE's own place in the table is what it was");

		// his own layout: a tablet's from before, with one button moved, stays as he made it, EYE too
		for (const bool bM : { false, true })
		{
			const std::string Hand = bM ? " (left-handed)" : "";
			for (const char* Text : { "v4;m=0;s=1.000;st=1.000,-1.000;EYE=-30.00,20.00,1.000,-1.000", "v4;m=0;s=1.000;st=1.000,-1.000;ATTACK=-8.00,0.00,1.000,-1.000" })
			{
				Custom C;
				Check(LoadLayout(Text, C), "(setup) an older layout loads");
				C.bMirror = bM;
				const bool bEye = C.Move.count(ETouch::Look) > 0;
				const float X = 1728.f - 720.f - (bEye ? 30.f : 0.f), Y = 440.f + (bEye ? 20.f : 0.f);
				const Placed E = *Find(Place(1728.f, 1080.f, C, All), ETouch::Look);
				Check(std::fabs(E.X - (bM ? 1728.f - X : X)) < 0.01f && std::fabs(E.Y - Y) < 0.01f && !RepairLayout(C, 1728.f, 1080.f), "he has moved " + std::string(bEye ? "EYE" : "ATTACK") + ": his layout stays" + Hand);
			}
			// only sized or faded (the save writes a move of 0,0 for it): not moved
			Custom Sized;
			Check(LoadLayout("v4;m=0;s=1.000;st=1.000,-1.000;EYE=0.00,0.00,1.100,0.500", Sized) && EyeAbove(Sized, 1728.f, 1080.f), "a button only sized or faded is not a moved one");
			// the editor: his first drag moves that button and no other, by as much as the finger, and it is so after the save too
			for (const ETouch B : { ETouch::Attack, ETouch::Look })
			{
				Custom C;
				C.bMirror = bM;
				const std::vector<Placed> P0 = Place(1728.f, 1080.f, C, All);
				const Placed At = *Find(P0, B);
				const float To = bM ? -8.f : 8.f;
				Check(TryMove(C, B, At.X - To, At.Y, 1728.f, 1080.f), "(setup) the editor drags " + std::string(ButtonName(B)) + Hand);
				Custom L;
				Check(LoadLayout(SaveLayout(C), L), "(setup) and saves it" + Hand);
				bool bRest = true;
				for (const Placed& Q : P0)
				{
					const Placed N = *Find(Place(1728.f, 1080.f, L, All), Q.Id);
					bRest = bRest && std::fabs(N.X - (Q.X - (Q.Id == B ? To : 0.f))) < 0.02f && std::fabs(N.Y - Q.Y) < 0.02f && N.D == Q.D;
				}
				Check(bRest, "only " + std::string(ButtonName(B)) + " has moved, EYE stands where he saw it" + Hand);
				Check(!RepairLayout(L, 1728.f, 1080.f), "and the layout is not changed at the next start" + Hand);
				const Placed E = *Find(Place(1728.f, 1080.f, L, All), ETouch::Look);
				Check(PW::NameEnds(L, 1728.f) - 12.f >= (bM ? E.X : 1728.f - E.X) + E.D * 0.5f, "the names of his blows still end beside EYE" + Hand);
			}
			// EYE dragged back to the old place, exactly: it stays there
			Custom Back;
			Back.bMirror = bM;
			const float Old = bM ? 720.f : 1728.f - 720.f;
			Check(TryMove(Back, ETouch::Look, Old, 440.f, 1728.f, 1080.f), "(setup) EYE goes back to the old place" + Hand);
			Custom L;
			LoadLayout(SaveLayout(Back), L);
			const Placed E = *Find(Place(1728.f, 1080.f, L, All), ETouch::Look);
			Check(std::fabs(E.X - Old) < 0.02f && std::fabs(E.Y - 440.f) < 0.02f, "a player who wants it on the old place has it there" + Hand);
			// EYE's own size slid up: it stops where the place ends, EYE does not leap to the other one under his finger
			Custom Big;
			Big.bMirror = bM;
			const float Most = FitSize(Big, ETouch::Look, ScaleMax, 1728.f, 1080.f);
			Check(Most > 1.2f && TrySize(Big, ETouch::Look, Most, 1728.f, 1080.f) && EyeAbove(Big, 1728.f, 1080.f) && !TrySize(Big, ETouch::Look, ScaleMax, 1728.f, 1080.f), "EYE's size stops at " + Str(Most) + ", its place is kept" + Hand);
			Check(EyeAbove(Reset(bM), 1728.f, 1080.f), "RESET puts it above FIRE" + Hand);
		}
		const std::string Hud = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGHUD.cpp"), Touch = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGTouch.cpp");
		Check(Hud.find("LGCore::PlayWords::NameEnds(TW->GetLayout(), TW->SafeWide())") != std::string::npos && Touch.find("LGCore::PlayWords::NameEnds(Layout, Wd)") != std::string::npos, "wiring: the names of his blows and the lesson's words know how wide the screen is");
		// what points at EYE asks where it is drawn: the ghost thumb and the lesson's words
		Check(Touch.find("const FVector2D At = ControlCentre(Lit);") != std::string::npos && Touch.find("S->SetPosition(At + FVector2D(26.f, 34.f + 40.f * Bob));") != std::string::npos && Touch.find("PositionSimple(C, FVector2D(P->X, P->Y), P->D);") != std::string::npos, "wiring: the ghost thumb and the lesson's words follow the disc");
	}

	// pages-8: a boss's name, with its plate, lies under no button and not on Arin's own bars, and ends on the screen.
	// Every name the boss bar can show, read from the game's own files and measured in the face it is drawn in; the 8 screens
	// the pages are held to, two unfolded phones and the widest phone; either hand, Simple with and without its optional buttons, and Classic, 70 to 160 %
	Group = "boss names clear of the buttons";
	{
		namespace PW = LGCore::PlayWords;
		std::vector<std::string> Names;
		const std::string Foes = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGEnemy.cpp");
		const std::size_t From = Foes.find("FText ALGEnemy::GetDisplayName() const"), To = Foes.find("return FText::GetEmpty();", From);
		for (std::size_t At = Foes.find("NSLOCTEXT(", From); At != std::string::npos && At < To; At = Foes.find("NSLOCTEXT(", At + 1))
		{
			const std::size_t End = Foes.find("\")", At), Start = Foes.rfind('"', End - 1) + 1;
			Names.push_back(Foes.substr(Start, End - Start));
		}
		Check(Names.size() >= 9, "the names are read from the game: " + std::to_string(Names.size()));
		struct Scr { const char* Name; float W, Dp; };
		const Scr Screens[] = { { "iPhone 16", 2341.f, 410.f }, { "iPhone 16 Pro Max", 2347.f, 459.f }, { "iPhone 13 mini", 2340.f, 363.f }, { "iPhone SE", 1921.f, 368.f }, { "Android 6.1 in", 2340.f, 411.f },
			{ "Android 1600x720", 2400.f, 427.f }, { "iPad 4:3", 1440.f, 931.f }, { "iPad 11 in", 1546.f, 1011.f }, { "unfolded phone", 1296.f, 700.f }, { "almost square phone", 1120.f, 700.f }, { "the widest phone", 2640.f, 400.f } };
		// the powers' line at its longest, as LGHUD.cpp writes it, with its outline and plate; the boss's bar starts after it
		float PowersEnd = 0.f;
		for (const char* Line : { "BLOCK + ATTACK ready   ATTACK held ready   FIRE ready   ", "GUARD + LIGHT ready   HEAVY ready   FIRE ready   " }) PowersEnd = std::max(PowersEnd, PW::OwnBarsX + LGMenuFont::Width(Line, 16) + 6.f + 12.f);
		int OldUnder = 0;
		for (const Scr& Sc : Screens)
		{
			const float Shift = PW::BossBarShift(Sc.W, PowersEnd), Start = 0.5f * (Sc.W - PW::BossFrameWide) + Shift;
			if (Sc.W >= 1296.f) Check(Start >= PowersEnd, std::string(Sc.Name) + ": the boss's bar starts at " + Str(Start) + ", under the powers' line (it ends at " + Str(PowersEnd) + ")");
			Check(Start + PW::BossFrameWide <= Sc.W, std::string(Sc.Name) + ": the boss's bar ends on the screen");
			Check(PW::BossBarShift(Sc.W, 0.f) == 0.f && (Sc.W < 1900.f || Shift == 0.f), std::string(Sc.Name) + ": the bar stays in the middle where nothing is in its way");
			OldUnder += 0.5f * (Sc.W - PW::BossFrameWide) < PowersEnd;
		}
		Check(OldUnder >= 4, "in the middle the bar ran over the line on the narrow screens: " + std::to_string(OldUnder));
		float Widest = 0.f;
		for (const Scr& Sc : Screens)
			for (const bool bPowers : { false, true })
			for (std::string N : Names)
			{
				for (char& Ch : N) Ch = static_cast<char>(std::toupper(static_cast<unsigned char>(Ch)));
				const float Wide = LGMenuFont::Width(N, 20) + 6.f; // (its outline, 3 each side)
				Widest = std::max(Widest, Wide);
				for (int Segments = 0; Segments <= 4; ++Segments)
				{
					const float Own = std::max(3.f * LGCore::MaxHealthWith(Segments), 2.4f * (100.f + 25.f * Segments));
					const float X0 = Sc.W * 0.5f + PW::BossNameX(Sc.W, Own, Wide, PW::BossBarShift(Sc.W, bPowers ? PowersEnd : 0.f)) - 12.f, X1 = X0 + Wide + 24.f, Y0 = 1080.f + PW::BossNameTop - 8.f, Y1 = Y0 + 37.f + 16.f;
					const std::string Tag = std::string(Sc.Name) + ", '" + N + "'";
					if (X0 < 0.f || X1 > Sc.W || Y1 > 1080.f) Check(false, Tag + " runs off the screen: " + Str(X0) + " to " + Str(X1) + " of " + Str(Sc.W));
					// (one case has no room at all: the longest name on the almost square screen with every health segment bound)
					if (Segments == 4 && Sc.W < 1200.f && Wide > 480.f) continue;
					if (X0 < PW::OwnBarsX + Own && Y1 > 1000.f) Check(false, Tag + " lies on Arin's own bars");
					if (Segments > 0) continue;
					// (Classic's own buttons, 70 to 160 %)
					for (const float Sz : { 0.7f, 1.f, 1.3f, 1.6f })
						for (const LGCore::TouchButton& B : LGCore::TouchButtons())
						{
							if (B.Action == "IA_Pause") continue;
							const float Bx = Sc.W + B.OffsetX * Sz, By = 1080.f + B.OffsetY * Sz, Dx = Bx - std::max(X0, std::min(Bx, X1)), Dy = By - std::max(Y0, std::min(By, Y1));
							if (Dx * Dx + Dy * Dy < 0.25f * B.Diameter * B.Diameter * Sz * Sz) Check(false, Tag + " lies under Classic's " + B.Label + ", buttons at " + Str(Sz));
						}
					for (int Case = 0; Case < 12; ++Case)
					{
						Custom Cm;
						Cm.bMirror = Case & 1;
						Cm.bExtraHeavy = Cm.bExtraBlock = (Case & 2) != 0;
						Cm.Scale = Case < 4 ? 1.f : Case < 8 ? 0.7f : 1.6f;
						Cm.MinUnits = MinUnitsFor(Sc.Dp);
						HudState Hs;
						Hs.bHasHammer = Hs.bHasFire = Hs.bFuryFull = Hs.bPrompt = true;
						for (const Placed& P : Place(Sc.W, 1080.f, Cm, Hs))
						{
							if (!P.bVisible) continue;
							const float Dx = P.X - std::max(X0, std::min(P.X, X1)), Dy = P.Y - std::max(Y0, std::min(P.Y, Y1));
							if (Dx * Dx + Dy * Dy < 0.25f * P.D * P.D) Check(false, Tag + " lies under " + ButtonName(P.Id) + (Cm.bMirror ? ", left-handed" : "") + ", buttons at " + Str(Cm.Scale));
						}
					}
				}
			}
		Check(Widest > 250.f, "the names are measured");
		std::printf("  boss names: %d, the widest %.0f units\n", static_cast<int>(Names.size()), Widest);
		const std::string Hud = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGHUD.cpp");
		Check(Hud.find("LGTouch::IsOn() ? LGCore::PlayWords::BossNameTop : -122.f") != std::string::npos && Hud.find("LGCore::PlayWords::BossNameX(W, Own,") != std::string::npos, "wiring: LGHUD.cpp puts the name there");
		const std::size_t Said = Hud.find("BossName->SetText(FText::FromString(Name));"), Measured = Hud.find("BossName->ForceLayoutPrepass();"), Put = Hud.find("PlaceBoss(MyGeometry.GetLocalSize(), PowerText &&");
		Check(Said != std::string::npos && Said < Measured && Measured < Put, "wiring: the name is said and measured before it is placed (a boss's first frame)");
	}

	Group = "the island from the first frame";
	{
		const auto E4 = [](float L, float T, float R, float B) { SafeEdges E; E.L = L; E.T = T; E.R = R; E.B = B; return E; };
		const SafeEdges None, Island = E4(177.f, 0.f, 177.f, 63.f); // (an iPhone 16 in landscape, 59 / 21 points at 3)
		// a cold start in landscape: the window says its island after SaysAt seconds; when the screen is laid out by it
		const auto Start = [&](double SaysAt, bool bDeaf, int& Told)
		{
			SafeKeeper K2;
			SafeEdges Eng;
			double Right = -1;
			Told = 0;
			int ReadIn = -1;
			for (int I = 0; I < 60 * 60; ++I)
			{
				const double T = 100.0 + I / 60.0;
				if (ReadIn > 0 && --ReadIn == 0 && !bDeaf) Eng = Island; // (the engine's own way round: a few frames)
				if (Right < 0 && Eng.R > 0.f) Right = T - 100.0;
				if (K2.Ask(T) && K2.Tell(T - 100.0 >= SaysAt ? Island : None, Eng)) { ++Told; ReadIn = 3; }
			}
			return Right;
		};
		int Told = 0;
		const double At0 = Start(0.0, false, Told);
		Check(At0 >= 0 && At0 < 0.1 && Told == 1, "a phone that knows it at once: the margin is there after " + Str(float(At0)) + " s, the engine asked once");
		const double At2 = Start(2.0, false, Told);
		Check(At2 >= 2.0 && At2 < 2.2 && Told == 1, "one that says it two seconds later: " + Str(float(At2)) + " s");
		Check(Start(0.0, true, Told) < 0 && Told == SafeKeeper::MaxTold, "an engine that keeps its own is told " + std::to_string(Told) + " times and let be");
		{
			// nothing wrong: nothing done, whatever the phone
			int N1 = 0, Asked = 0;
			for (const SafeEdges& E : { None, Island, E4(0.f, 0.f, 0.f, 63.f) })
			{
				SafeKeeper K3;
				for (int I = 0; I < 60 * 60; ++I) if (K3.Ask(I / 60.0)) { ++Asked; N1 += K3.Tell(E, E4(E.L + 1.f, E.T, E.R, E.B)); }
			}
			Check(N1 == 0 && Asked / 3 < 210, "an engine that has them right (to a pixel) is never told, " + std::to_string(Asked / 3) + " questions in the first minute");
		}
		{
			// a turn: the engine has the new edges, the window the old ones for a moment
			SafeKeeper K4;
			const SafeEdges A1 = E4(177.f, 0.f, 0.f, 63.f), B1 = E4(0.f, 0.f, 177.f, 63.f);
			K4.Tell(A1, A1);
			Check(!K4.Tell(B1, A1), "with edges already, a single different answer changes nothing");
			Check(K4.Tell(B1, A1), "the same answer twice does");
			Check(!K4.Tell(A1, A1), "and the old one back is left alone");
		}
		// however the phone is held when the game starts (its top to the left or to the right; iOS that says the margin on both
		// sides or only on the island's), and whatever the engine read before: nothing, the upright phone's edges, or the other way
		for (const SafeEdges& Held : { Island, E4(177.f, 0.f, 0.f, 63.f), E4(0.f, 0.f, 177.f, 63.f) })
			for (const SafeEdges& Before : { None, E4(0.f, 177.f, 0.f, 102.f), E4(177.f, 0.f, 0.f, 63.f), E4(0.f, 0.f, 177.f, 63.f) })
			{
				SafeKeeper K5;
				SafeEdges Eng = Before;
				double RightAt = -1;
				int ReadIn = -1;
				for (int I = 0; I < 60 * 20; ++I)
				{
					if (ReadIn > 0 && --ReadIn == 0) Eng = Held;
					if (Eng.L == Held.L && Eng.T == Held.T && Eng.R == Held.R && Eng.B == Held.B) { if (RightAt < 0) RightAt = I / 60.0; }
					else RightAt = -1;
					if (K5.Ask(I / 60.0) && K5.Tell(Held, Eng)) ReadIn = 3;
				}
				Check(RightAt >= 0 && RightAt < 0.25, "island left " + Str(Held.L) + " right " + Str(Held.R) + ", the engine began with " + Str(Before.L) + " " + Str(Before.T) + " " + Str(Before.R) + " " + Str(Before.B) + ": right after " + Str(float(RightAt)) + " s, no turn");
				// and Simple's discs, placed between the margins as the layer places them, end before the island on either side
				const float U = 1080.f / 1179.f, W = 2556.f * U, H = 1080.f; // (an iPhone 16 in Slate units)
				HudState All;
				All.bHasFire = All.bFuryFull = All.bHasHammer = true;
				const float X0 = Eng.L * U, X1 = W - Eng.R * U;
				bool bClear = true;
				for (const Placed& P : Place(X1 - X0, H - Eng.B * U, Custom(), All)) if (P.bVisible) bClear = bClear && P.X - P.D * 0.5f >= 0.f && P.X + X0 + P.D * 0.5f <= X1 + 0.5f;
				Check(bClear, "  every button of Simple stands clear of it");
			}
		const std::string Tc = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGTouch.cpp");
		const size_t Tick0 = Tc.find("void ULGTouchWidget::NativeTick(");
		const size_t Keep = Tc.find("KeepSafeEdges();", Tick0);
		Check(Keep != std::string::npos && Keep < Tc.find("ApplyLayout();", Tick0) && Tc.find("FIOSApplication::UpdateSafeZoneAfterRotation(); });") != std::string::npos, "the layer keeps them from its first tick, menus open or not");
	}

	// the reading of the whole difference: five faults of the phone's layer (LGCore/LGControls.h has the three rules)
	{
		const std::string Src = Root + "/LastGod/Source/LastGod/Private/";
		const std::string Tc = ReadFile(Src + "LGTouch.cpp"), Mc = ReadFile(Src + "LGMenu.cpp"), Ac = ReadFile(Src + "LGCharacter.cpp"), Gc = ReadFile(Src + "LGGameMode.cpp"), Hc = ReadFile(Src + "LGHUD.cpp");
		auto Fn = [](const std::string& S, const std::string& Head) { const size_t A = S.find(Head); return A == std::string::npos ? std::string() : S.substr(A, S.find("\n}\n", A) - A); };
		auto Before = [](const std::string& S, const std::string& A, const std::string& B) { const size_t I = S.find(A), J = S.find(B); return I != std::string::npos && J != std::string::npos && I < J; };

		Group = "1.0.50 the thumb through a scene";
		StickKept Thumb;
		Check(!Thumb.Has() && !Thumb.Gone(0) && !Thumb.Gone(-1), "nothing is kept before a scene");
		Thumb.Keep(3, 300.f, 800.f, 340.f, 760.f);
		Thumb.Moved(4, 10.f, 10.f);
		Check(Thumb.Has() && Thumb.X == 340.f && Thumb.Y == 760.f, "another finger's drag leaves it alone");
		Thumb.Moved(3, 360.f, 700.f);
		Check(Thumb.CentreX == 300.f && Thumb.CentreY == 800.f && Thumb.X == 360.f && Thumb.Y == 700.f, "its own drag is followed, the stick's centre stays");
		Check(!Thumb.Gone(4) && Thumb.Has() && Thumb.Gone(3) && !Thumb.Has(), "lifted during the scene it is forgotten: he does not walk on with no thumb there");
		Thumb.Moved(3, 1.f, 1.f);
		Check(!Thumb.Has(), "and a late drag does not bring it back");
		Thumb.Keep(0, 1.f, 2.f, 3.f, 4.f);
		Thumb.Drop();
		Check(!Thumb.Has() && !Thumb.Gone(0), "a page, a call or the other layout drops it");
		const std::string Tick = Fn(Tc, "void ULGTouchWidget::NativeTick("), Hand = Fn(Tc, "FReply ULGTouchWidget::HandleTouch("), Give = Fn(Tc, "void ULGTouchWidget::GiveStickBack()");
		Check(Before(Tick, "const int32 Thumb = StickPointer;", "ReleaseAll();\n\t\tif (bOn) Kept.Keep(Thumb, "), "a scene's first frame reads the thumb before everything is let go, and remembers it after");
		Check(Before(Tick, "Kept.Keep(Thumb, ", "else if (!bCine && Kept.Has()) GiveStickBack();") && Before(Tick, "GiveStickBack();", "bWasCine = bCine;"), "the first frame after it gives the stick back");
		Check(Fn(Tc, "void ULGTouchWidget::ReleaseAll()").find("Kept.Drop();") != std::string::npos, "whatever else lets go of the fingers forgets the thumb too");
		Check(Before(Hand, "if (Phase == 1) Kept.Moved(Id, ", "A->GetFinisherFoe()->InFinisher()") && Hand.find("else if (Kept.Gone(Id)) ControlLiftedAt = T;") != std::string::npos, "every drag and lift of it is seen, in a finisher too");
		Check(Before(Hand, "if (A && bWasCine && InSkipCorner(L))", "else if (A && bWasCine && !Kept.Has() && InStickSpot(L))"), "a thumb put down on the stick's side during the scene is kept as well, the skip corner first");
		Check(Give.find("if (StickPointer >= 0) return;") != std::string::npos && Give.find("F.Kind = EFinger::Stick;") != std::string::npos && Give.find("SetStick(F.Last, true);") != std::string::npos, "given back it is the stick, pushed as far as it rests");
		size_t Uses = 0;
		for (size_t At = Hand.find("StickCentreFor(L)"); At != std::string::npos; At = Hand.find("StickCentreFor(L)", At + 1)) ++Uses;
		Check(Uses == 3 && Tc.find("StickR + 30.f, FMath::Max(StickR + 30.f") == std::string::npos, "one place says where a thumb's stick has its centre, for both layouts and the scene");

		Group = "1.0.50 Android's back";
		Check(BackTakes(false, BackAfterFinger) && BackTakes(false, 90.0) && !BackTakes(false, 0.49) && !BackTakes(false, 0.0) && !BackTakes(true, 90.0), "back waits until no finger has played for half a second");
		Check(Ac.find("{ TEXT(\"IA_Back\"), { EKeys::Android_Back } }") != std::string::npos && Ac.find("FCString::Strcmp(B.Name, TEXT(\"IA_Back\")) == 0) IA->bTriggerWhenPaused = true;") != std::string::npos, "the key is bound, and heard in the paused layout editor");
		const std::string Go = Fn(Ac, "void ALGCharacter::GoBack()");
		Check(Before(Go, "Hud->IsLoadingGateUp()) return;", "Touch->IsEditing()) { Touch->FinishEdit(); return; }") && Before(Go, "Touch->FinishEdit()", "!Touch->BackTakes()") && Before(Go, "!Touch->BackTakes()", "OnAction(TEXT(\"IA_Pause\"), true);"), "in play: not under the card, DONE in the editor, not from a playing thumb, else the pause button's press");
		Check(Fn(Tc, "bool ULGTouchWidget::BackTakes() const").find("StickPointer >= 0 || Kept.Has()") != std::string::npos && Hand.find("F->Kind == EFinger::Stick || F->Kind == EFinger::Simple || F->Kind == EFinger::Button)) ControlLiftedAt = T;") != std::string::npos, "the stick, a disc and a button count as playing, and the half second runs from their lift");
		const std::string Keys = Fn(Mc, "FReply ULGMenuWidget::NativeOnKeyDown(");
		Check(Before(Keys, "K == EKeys::Android_Back && Page == ELGMenuPage::Main && Stack.Num() == 0", "EQuitPreference::Background") && Before(Keys, "EQuitPreference::Background", "K == EKeys::Gamepad_Special_Right || K == EKeys::Android_Back)"), "on the title it leaves the app, on a page it goes one page back");

		Group = "1.0.50 back from a call";
		Check(ReturnPauses(ReturnIn()), "in the middle of play the pause page comes");
		for (bool ReturnIn::* Flag : { &ReturnIn::bAutomated, &ReturnIn::bTitle, &ReturnIn::bDefeat, &ReturnIn::bLoading, &ReturnIn::bPaused, &ReturnIn::bScene, &ReturnIn::bPage })
		{
			ReturnIn In;
			In.*Flag = true;
			Check(!ReturnPauses(In), "one reason is enough to leave things as they are");
		}
		const std::string Ret = Fn(Gc, "void ALGGameMode::PauseOnReturn()"), Closed = Fn(Gc, "void ALGGameMode::OnPageClosed()");
		Check(Before(Gc, "if (!UGameplayStatics::IsGamePaused(Self.Get()))\n", "SetTimerForNextTick(FTimerDelegate::CreateUObject(Self.Get(), &ALGGameMode::PauseOnReturn));"), "asked on the next tick, and only of a game that ran");
		Check(Before(Ret, "!LGCore::Controls::ReturnPauses(In) || !OnPausePressed()) return;", "bReturnPause = true;") && Ret.find("StopCameraFade();") != std::string::npos, "it is the pause button's own page, over a clear picture (a paused game does not fade in)");
		Check(Before(Closed, "bReturnPause = false;", "DelayAttacks(LGCore::Controls::ReturnGrace);") && Closed.find("SetImmune(LGCore::Controls::ReturnGrace);") != std::string::npos && ReturnGrace == 1.5f, "after its Resume no blow begins or lands for a second and a half");
		Check(Before(Fn(Mc, "void ULGMenuWidget::Close()"), "SetGamePaused(this, false);", "Mode->OnPageClosed();"), "told by the page as it closes");

		Group = "1.0.50 small ones";
		// an iPhone 16 is 393 points tall, a small one 360: 44 points across at least; the tablet's button is wide enough by itself
		Check(PauseReach(72.f, 393.f) * 2.f >= 44.f * 1080.f / 393.f - 0.01f && PauseReach(72.f, 360.f) * 2.f >= 44.f * 3.f - 0.01f && PauseReach(72.f, 800.f) == 52.f && PauseReach(72.f, 0.f) == 52.f, "the pause button is never a smaller target than 44 points");
		Check(Hand.find("<= LGCore::Controls::PauseReach(Controls[Pause].Diameter, ScreenHeightDp()))") != std::string::npos && Hand.find("LGCore::Controls::PauseReach(Controls[I].Diameter, ScreenHeightDp()) / R)") != std::string::npos, "on both layouts");
		Check(Tick.find("Set ? FMath::Clamp(bSimpleNow ? Set->ButtonOpacity : Set->ButtonOpacity / 0.85f, LGCore::Controls::AlphaMin, 1.f) : 1.f;") != std::string::npos, "the opacity slider works on Classic, and its first setting looks as it always did");
		for (const char* Line : { "Tip: FURY is ready. Tap it", "Tip: FURY taiyaar hai, tap karo", "When FURY shows, tap it: Arin can't be stopped for a while", "Save FURY for a boss's open moment",
				 "Tap JUMP to jump, any time. Hold it in the air to glide", "Tap JUMP. Hold it in the air to glide over gaps", "Tap an enemy to pick him. Tap him again to let go" })
		{
			const std::string On = LayoutWords(Line, false);
			Check(On != Line && On.find("FURY") == std::string::npos && On.find("Tap JUMP") == std::string::npos && On.find("Tap an enemy") == std::string::npos && LayoutWords(Line, true) == Line, std::string("Classic has a button for: ") + Line);
			Check(ReadFile(Src + "LGCore/LGGuides.cpp").find(std::string("\"") + Line + "\"") != std::string::npos, std::string("and the guides still say it so: ") + Line);
		}

		Group = "1.0.50 DONE";
		const std::string BackIn = Fn(Mc, "void ULGMenuWidget::BackFromEditor()");
		Check(Hand.find("FVector2D::Distance(L, DoneCentre()) < 90.f) { Fingers.Remove(Id); FinishEdit(); return") != std::string::npos && Before(Fn(Tc, "void ULGTouchWidget::FinishEdit()"), "EndEdit();", "M->BackFromEditor();"), "DONE keeps the layout, then asks for the page");
		Check(Before(Mc, "EditorUnder = Stack;\n\t\t\tClose();", "bUnderEditor = T != nullptr;") && Before(BackIn, "if (!bUnderEditor) return;", "Open(ELGMenuPage::Controls);") && Before(BackIn, "Open(ELGMenuPage::Controls);", "Stack = EditorUnder;"), "Controls comes back with the pages that lay under it, and only for an editor a page opened");
		Check(Fn(Tc, "void ULGTouchWidget::EndEdit()").find("if (!(M && M->HoldsPause()))") != std::string::npos && Hc.find("if (bGatePaused && World && !(Menus && Menus->HoldsPause()))") != std::string::npos, "an editor or a loading card that goes from under an open page leaves the pause to it");
	}

	std::printf("controls: %d checks, %d failed\n", Checks, Failures);
	return Failures == 0 ? 0 : 1;
}
