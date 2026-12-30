// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// auto-run and auto-attack (LGCore/LGAutoplay.h): lock, cancel, the ledge stop, what auto-attack may press, the toggle's
// place, and the wiring in the touch layer / settings / hints. Built and run by Tests/run-controls-tests.sh.
#include "LGCore/LGAutoplay.h"
#include "LGCore/LGControls.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

using namespace LGCore::Auto;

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
	std::string Read(const std::string& P) { std::ifstream F(P); std::stringstream S; S << F.rdbuf(); return S.str(); }
	bool Has(const std::string& S, const std::string& Sub) { return S.find(Sub) != std::string::npos; }
	std::string Num(double X) { char B[32]; std::snprintf(B, sizeof B, "%.2f", X); return B; }
}

int main(int argc, char** argv)
{
	const std::string Ue5 = argc > 1 ? argv[1] : ".";
	const std::string Src = Ue5 + "/LastGod/Source/LastGod/Private/";

	Group = "auto-run lock";
	{
		// push 95% toward the top and hold: nothing before 0.6 s, the lock at 0.6 s, running once the finger lifts
		AutoRun R;
		double T = 0;
		for (; T < 0.55; T += 1.0 / 60) R.Tick(T, true, 0.95f, 5.f, true);
		Check(!R.LockShown() && R.Charge(T) > 0.8f && R.Charge(T) < 1.f, "held 0.55 s at the top: no lock yet, the charge nearly full (" + Num(R.Charge(T)) + ")");
		for (; T < 0.7; T += 1.0 / 60) R.Tick(T, true, 0.95f, 5.f, true);
		Check(R.State() == ERunState::Armed && R.LockShown() && !R.Running(), "held 0.6 s: the lock shows above the stick (armed), not running yet");
		R.Tick(T, false, 0.f, 0.f, true);
		Check(R.Running() && R.LockShown(), "the finger lifts: Arin keeps running");
		// too gentle, too far off the top, or not held
		for (float Push : { 0.5f, 0.85f }) { AutoRun G; for (double U = 0; U < 2.0; U += 1.0 / 60) G.Tick(U, true, Push, 0.f, true); Check(G.State() == ERunState::Idle, "a push of " + Num(Push) + " never locks"); }
		{ AutoRun G; for (double U = 0; U < 2.0; U += 1.0 / 60) G.Tick(U, true, 1.f, 40.f, true); Check(G.State() == ERunState::Idle, "40 degrees off the top never locks"); }
		{ AutoRun G; double U = 0; for (; U < 0.5; U += 1.0 / 60) G.Tick(U, true, 1.f, 0.f, true); G.Tick(U, true, 0.4f, 0.f, true); for (; U < 1.05; U += 1.0 / 60) G.Tick(U, true, 1.f, 0.f, true); Check(G.State() == ERunState::Idle, "sliding off the top restarts the 0.6 s"); }
		{ AutoRun G; double U = 0; for (; U < 0.7; U += 1.0 / 60) G.Tick(U, true, 1.f, 0.f, true); G.Tick(U, true, 0.3f, 0.f, true); Check(G.State() == ERunState::Idle, "armed, then the thumb slides off the top and stays down: nothing locks"); }
		{ AutoRun G; for (double U = 0; U < 2.0; U += 1.0 / 60) G.Tick(U, true, 1.f, 0.f, false); Check(G.State() == ERunState::Idle, "Settings off: it never locks"); }
		// the toggle
		AutoRun B;
		B.Toggle(true);
		Check(B.Running(), "the toggle button starts the run");
		B.Toggle(true);
		Check(!B.Running() && B.LastCancel() == ECancel::Toggle, "and stops it");
		AutoRun C;
		C.Toggle(false);
		Check(!C.Running(), "the toggle does nothing while the setting is off");
	}

	Group = "auto-run cancel";
	{
		struct Row { const char* What; ECancel Why; };
		for (const Row& Rw : { Row{ "any stick touch", ECancel::Stick }, Row{ "DODGE", ECancel::Dodge }, Row{ "a cutscene or talk line", ECancel::Scene }, Row{ "an interact prompt used", ECancel::Interact }, Row{ "a menu", ECancel::Menu }, Row{ "dying", ECancel::Died } })
		{
			AutoRun R;
			R.Toggle(true);
			R.Cancel(Rw.Why);
			Check(!R.Running() && R.LastCancel() == Rw.Why && R.Cancels() == 1, std::string("cancelled by ") + Rw.What);
		}
		AutoRun R;
		R.Toggle(true);
		R.Tick(1.0, false, 0.f, 0.f, false);
		Check(!R.Running() && R.LastCancel() == ECancel::Disabled, "turning the setting off stops a run");
		R.Cancel(ECancel::Stick);
		Check(R.Cancels() == 1, "a cancel with nothing running counts nothing");
	}

	Group = "ledge stop";
	{
		Check(RunStop(true, 0.f, false, false) == ECancel::None && RunStop(true, 30.f, false, false) == ECancel::None && RunStop(true, -40.f, false, false) == ECancel::None, "level ground, a small step down or up: keep running");
		Check(RunStop(true, 200.f, false, false) == ECancel::Ledge && RunStop(false, 0.f, false, false) == ECancel::Ledge, "a drop past 90 cm or no floor: stop at the ledge");
		Check(RunStop(true, 0.f, true, false) == ECancel::Wall, "a wall: stop");
		Check(RunStop(true, 0.f, false, true) == ECancel::Kill && RunStop(false, 999.f, true, true) == ECancel::Kill, "a kill volume ahead: stop, whatever else is true (first)");
		// a run at 6 m/s down a track, probed ProbeAheadCm ahead every 1/30 s, braking over 0.2 s once it decides: never reaches the
		// edge, the wall or the kill volume, for every edge distance on the grid
		struct World { const char* Name; float EdgeM; int Kind; };
		int Runs = 0, Fell = 0;
		for (int Kind = 0; Kind < 3; ++Kind)
			for (float EdgeM = 8.f; EdgeM <= 40.f; EdgeM += 0.37f)
			{
				++Runs;
				const float Edge = EdgeM * 100.f;
				float X = 0.f, V = 600.f;
				bool bStopping = false;
				for (int F = 0; F < 600; ++F)
				{
					const float Dt = 1.f / 30.f, Ahead = X + ProbeAheadCm;
					const bool bBeyond = Ahead >= Edge;
					const ECancel Stop = RunStop(Kind != 0 || !bBeyond, Kind == 0 && bBeyond ? 400.f : 0.f, Kind == 1 && Ahead + 0.f >= Edge - 0.f && (Edge - X) < WallCm + 0.f ? true : false, Kind == 2 && bBeyond);
					// (a wall is felt WallCm ahead of the capsule, not ProbeAheadCm: the wall world judges its own distance)
					if (Stop != ECancel::None) bStopping = true;
					if (bStopping) V = std::fmax(0.f, V - 600.f * Dt / 0.2f);
					X += V * Dt;
					if (V == 0.f) break;
				}
				if (Kind == 1) { /* a wall is also met by the ledge-style probe 240 cm ahead on real maps; here only the close rule */ }
				if (X >= Edge) ++Fell;
			}
		Check(Fell == 0, "a 6 m/s run never reaches an edge, a wall or a kill volume (" + std::to_string(Runs) + " runs, " + std::to_string(Fell) + " got there)");
	}

	Group = "run progress";
	{
		// Arin accelerating from a standstill to 600 cm/s over RampS, optionally meeting a prop at HitAt (speed to 0), 60 fps
		auto Sim = [](double RampS, double HitAt, double LockFrom, double LockTo, double& StuckAt, double& ArmedAt, double Len = 8.0)
		{
			RunProgress P;
			P.Start(0.0);
			StuckAt = ArmedAt = -1.0;
			float X = 0.f;
			bool bWas = false;
			for (double T = 0; T < Len; T += 1.0 / 60)
			{
				float V = T >= HitAt ? 0.f : static_cast<float>(std::fmin(1.0, T / RampS) * 600.0);
				if (T >= LockFrom && T < LockTo) V = 0.f; // a root-motion lock holds him still
				X += V / 60.f;
				const bool bLocked = T >= LockFrom && T < LockTo;
				const bool bStuck = P.Tick(T, X, 0.f, V, 600.f, bLocked);
				if (P.Armed() && !bWas) { ArmedAt = T; bWas = true; }
				if (bStuck) { StuckAt = T; return; }
			}
		};
		double Stuck, Armed;
		Sim(0.8, 1e9, -1, -1, Stuck, Armed);
		Check(Stuck < 0.0 && Armed >= 1.0, "accelerating 0 -> 600 cm/s over 0.8 s and running clear for 8 s: never stuck, armed no earlier than 1.0 s (" + Num(Armed) + ")");
		Sim(2.5, 1e9, -1, -1, Stuck, Armed);
		Check(Stuck < 0.0 && Armed >= 1.49, "a slow start (2.5 s ramp): never stuck, armed only once 60% speed is reached (" + Num(Armed) + ")");
		Sim(0.8, 4.0, -1, -1, Stuck, Armed);
		Check(Stuck > 4.0 && Stuck <= 4.0 + WindowSeconds * 2 + 0.05, "a prop at 4 s: stuck within two windows of it (" + Num(Stuck) + ")");
		Sim(0.8, 1e9, 3.0, 5.0, Stuck, Armed);
		Check(Stuck < 0.0, "a montage / root-motion lock for 2 s while running: not a wall");
		Sim(0.8, 0.0, -1, -1, Stuck, Armed, 6.0);
		Check(Stuck >= NeverStartedSeconds && Stuck < NeverStartedSeconds + 0.1, "a run that never gets going (input not reaching him): stops after " + Num(NeverStartedSeconds) + " s, not before (" + Num(Stuck) + ")");
		RunProgress Early;
		Early.Start(10.0);
		bool bEarly = false;
		for (double T = 10.0; T < 10.0 + GraceSeconds + 0.5; T += 1.0 / 60) bEarly = bEarly || Early.Tick(T, 0.f, 0.f, 0.f, 600.f, false);
		Check(!bEarly, "standing still in the first 1.5 s of a run never reads as a wall");
		const std::string Touch = Read(Src + "LGTouch.cpp");
		Check(Has(Touch, "RunProg.Tick(") && Has(Touch, "IsAnyMontagePlaying()") && Has(Touch, "!A->IsFreeToAttack()"), "the touch layer feeds it the speed, the run speed and the montage / lock state");
	}

	Group = "auto-attack";
	{
		Check(IsLockSwipe(120.f, 20.f, 0.3) && IsLockSwipe(80.f, 60.f, 0.5) && !IsLockSwipe(40.f, 0.f, 0.3) && !IsLockSwipe(120.f, 160.f, 0.3) && !IsLockSwipe(120.f, 0.f, 3.0), "a swipe up and let go locks; a short, sideways or slow one does not");
		AttackIn In;
		In.bTargetAlive = true;
		In.TargetM = 2.5f;
		AutoAttack A;
		A.Lock(false);
		Check(!A.On(), "Settings off: it never locks");
		A.Lock(true);
		Check(A.On() && A.Locks() == 1, "locked");
		int Swings = 0;
		for (double T = 0; T < 3.2; T += 1.0 / 60) if (A.Tick(T, In).bSwing) ++Swings;
		Check(Swings >= 9 && Swings <= 11, "keeps the light chain going: about one tap every 0.32 s (" + std::to_string(Swings) + " in 3.2 s)");
		Check(std::string(AutoAttack::Action()) == "IA_Light", "the only action it ever presses is IA_Light: never FURY, never FIRE");
		// out of reach: waits, does not swing at the air
		AutoAttack B; B.Lock(true);
		In.TargetM = 9.f;
		int Air = 0; for (double T = 0; T < 2.0; T += 1.0 / 60) Air += B.Tick(T, In).bSwing;
		Check(Air == 0 && B.On(), "a target out of reach: no swing, still locked");
		// stops
		auto Stops = [&](const char* What, ECancel Why, const std::function<void(AttackIn&)>& Set)
		{
			AutoAttack S; S.Lock(true);
			AttackIn X; X.bTargetAlive = true; X.TargetM = 2.f;
			S.Tick(0.0, X);
			Set(X);
			const AttackOut O = S.Tick(1.0, X);
			Check(!S.On() && O.Stop == Why && !O.bSwing, std::string("stops on ") + What);
		};
		Stops("a cutscene", ECancel::Scene, [](AttackIn& X) { X.bScene = true; });
		Stops("a menu", ECancel::Menu, [](AttackIn& X) { X.bMenu = true; });
		Stops("dying", ECancel::Died, [](AttackIn& X) { X.bDead = true; });
		Stops("a stick push turning away from the target", ECancel::TurnedAway, [](AttackIn& X) { X.StickAwayDeg = 130.f; });
		Stops("the target dying with no other foe within 6 m", ECancel::NoFoes, [](AttackIn& X) { X.bTargetAlive = false; X.NearestFoeM = 8.f; });
		{
			AutoAttack S; S.Lock(true);
			AttackIn X; X.bTargetAlive = true; X.TargetM = 2.f; X.StickAwayDeg = 40.f;
			Check(S.Tick(0.0, X).bSwing && S.On(), "a stick push toward the target (40 degrees) does not stop it");
			X.bTargetAlive = false; X.NearestFoeM = 5.f;
			S.Tick(1.0, X);
			Check(S.On(), "the target dying with another foe 5 m away keeps it going (waits for the soft lock)");
		}
		AutoAttack T2; T2.Lock(true); T2.Stop(ECancel::Dodge);
		Check(!T2.On() && T2.LastCancel() == ECancel::Dodge, "DODGE stops it");
		AutoAttack T3; T3.Lock(true); T3.Stop(ECancel::Gesture);
		Check(!T3.On(), "a tap on ATTACK stops it");
	}

	Group = "auto-loot";
	{
		Check(LootWants(true, 1.5f, false, true, false, 50.f), "a chest 1.5 m away, out of a fight: it opens");
		Check(!LootWants(true, 2.5f, false, true, false, 50.f), "beyond 2 m: no");
		Check(!LootWants(false, 1.f, false, true, false, 50.f), "Settings off: no");
		Check(!LootWants(true, 1.f, true, true, false, 50.f), "an opened one: no");
		Check(!LootWants(true, 1.f, false, true, false, 5.f) && !LootWants(true, 1.f, false, false, false, 50.f) && !LootWants(true, 1.f, false, true, true, 50.f), "not in a fight (a foe within 9 m), in the air, or in a scene or menu");
	}

	Group = "auto-target";
	{
		Cand F[4] = { { 1, 3.f, false }, { 2, 8.f, true }, { 3, 5.f, true }, { 4, 15.f, true } };
		Check(NextTarget(F, 4, 1) == 3, "the locked foe died: the lock passes to the nearest live one (3, 5 m)");
		F[2].bAlive = false;
		Check(NextTarget(F, 4, 1) == 2, "that one gone too: the next nearest (2, 8 m)");
		F[1].bAlive = false;
		Check(NextTarget(F, 4, 1) == -1, "only a foe 15 m away left: no lock (past 12 m)");
		Cand G[2] = { { 7, 4.f, true }, { 8, 6.f, true } };
		Check(NextTarget(G, 2, 7) == 8, "never the one that just died, even if it still reads alive for a frame");
	}

	Group = "auto-dodge";
	{
		DodgeIn D; D.bEnabled = true; D.bStory = true; D.bFoeFacesMe = true; D.WindupLeftS = 0.2f; D.FoeM = 2.f;
		Check(DodgeAssist(D), "Story, a foe 2 m away facing him, 0.2 s of its telegraph left: roll");
		DodgeIn E = D; E.bStory = false;
		Check(!DodgeAssist(E), "Warrior difficulty: never");
		E = D; E.bEnabled = false;
		Check(!DodgeAssist(E), "Settings off: never");
		E = D; E.WindupLeftS = 0.6f;
		Check(!DodgeAssist(E), "too early in the telegraph: wait for the window");
		E = D; E.WindupLeftS = 0.03f;
		Check(!DodgeAssist(E), "too late: the blow lands");
		E = D; E.FoeM = 5.f;
		Check(!DodgeAssist(E), "a foe out of striking range: no");
		E = D; E.bFoeFacesMe = false;
		Check(!DodgeAssist(E), "a foe turned away: no");
		E = D; E.SinceLast = 0.5;
		Check(!DodgeAssist(E), "cooldown 2 s between assists");
		E = D; E.bBusy = true;
		Check(!DodgeAssist(E), "busy (a scene, a menu, already rolling): no");
	}

	Group = "auto-interact";
	{
		AutoInteract I;
		int Fired = 0;
		for (double T = 0; T < 3.0; T += 1.0 / 60) Fired += I.Tick(T, true, true, true, false);
		Check(Fired == 1, "standing in a prompt: it presses once after 1 s (" + std::to_string(Fired) + ")");
		AutoInteract J; Fired = 0;
		for (double T = 0; T < 3.0; T += 1.0 / 60) Fired += J.Tick(T, true, true, ((int)(T * 2)) % 2 == 0 ? true : false, false);
		Check(Fired == 0, "moving about in it restarts the second");
		AutoInteract K; Fired = 0;
		for (double T = 0; T < 3.0; T += 1.0 / 60) Fired += K.Tick(T, false, true, true, false);
		Check(Fired == 0, "Settings off (the default): never");
		AutoInteract L; Fired = 0;
		for (double T = 0; T < 1.5; T += 1.0 / 60) Fired += L.Tick(T, true, true, true, false);
		for (double T = 1.5; T < 2.0; T += 1.0 / 60) L.Tick(T, true, false, true, false);
		for (double T = 2.0; T < 4.0; T += 1.0 / 60) Fired += L.Tick(T, true, true, true, false);
		Check(Fired == 2, "a second prompt fires on its own second");
		AutoInteract M; Fired = 0;
		for (double T = 0; T < 3.0; T += 1.0 / 60) Fired += M.Tick(T, true, true, true, true);
		Check(Fired == 0, "never during a scene");
	}

	Group = "toggle place";
	{
		int Cases = 0;
		for (float W : { 1920.f, 2160.f, 2400.f, 2520.f, 2800.f })
			for (bool bMirror : { false, true })
				for (float Scale : { 0.7f, 1.f, 1.6f })
				{
					const float H = 1080.f;
					const Spot S = ToggleSpot(W, H, bMirror);
					LGCore::Controls::Custom C; C.bMirror = bMirror; C.Scale = Scale;
					LGCore::Controls::HudState St; St.bHasFire = St.bFuryFull = true;
					bool bOk = S.X - S.D * 0.5f >= 0.f && S.X + S.D * 0.5f <= W && S.Y - S.D * 0.5f >= 0.f && S.Y + S.D * 0.5f <= H - LGCore::Controls::BottomClear;
					for (const LGCore::Controls::Placed& P : LGCore::Controls::Place(W, H, C, St))
						bOk = bOk && std::hypot(P.X - S.X, P.Y - S.Y) - P.D * 0.5f - S.D * 0.5f >= LGCore::Controls::MinGap;
					// on the stick's side and just over the top edge of the stick zone (a finger there is the toggle's, never the stick's)
					bOk = bOk && (bMirror ? S.X > W * 0.55f : S.X < W * 0.45f) && S.Y + S.D * 0.5f <= H * 0.38f;
					++Cases;
					Check(bOk, "the toggle at " + Num(W) + " wide, " + (bMirror ? "left" : "right") + " hand, buttons at " + Num(Scale * 100) + "%: on screen, 40 units clear of every button");
				}
		Check(Cases == 30, "toggle cases");
	}

	Group = "wiring";
	{
		const std::string Touch = Read(Src + "LGTouch.cpp"), Save = Read(Ue5 + "/LastGod/Source/LastGod/Public/LGSave.h"), Menu = Read(Src + "LGMenu.cpp"), Wire = Read(Src + "LGCore/LGControlsWire.cpp");
		Check(Has(Save, "bAutoRun = true") && Has(Save, "bAutoAttack = true") && Has(Save, "bAutoLoot = true") && Has(Save, "bAutoTarget = true") && Has(Save, "bAutoDodge = false") && Has(Save, "bAutoInteract = false"), "Settings: auto-run, attack, loot and target default ON; auto-dodge and auto-interact default OFF");
		Check(Has(Menu, "Auto-run") && Has(Menu, "Auto-attack"), "Settings > Controls has a row for each");
		Check(Has(Touch, "AutoRunM.Tick(") && Has(Touch, "AutoAtk.Tick(") && Has(Touch, "RunProbe("), "the touch layer runs both machines and probes the ground ahead");
		const size_t A0 = Touch.find("void ULGTouchWidget::TickAuto("), A1 = Touch.find("\n}\n", A0);
		const std::string Fn = A0 == std::string::npos ? std::string() : Touch.substr(A0, A1 - A0);
		Check(!Fn.empty() && Has(Fn, "AutoAttack::Action()") && !Has(Fn, "IA_Fury") && !Has(Fn, "IA_Surge") && !Has(Fn, "IA_Heavy"), "TickAuto presses AutoAttack::Action() and never FURY, FIRE or HEAVY");
		Check(Has(Fn, "LootWants(true,") && Has(Fn, "NextTarget(") && Has(Fn, "DodgeAssist(In)") && Has(Fn, "AutoInt.Tick(") && Has(Fn, "EMode::Story"), "TickAuto runs the loot, next-target, Story auto-dodge and auto-interact rules");
		Check(Has(Fn, "IA_Roll") == true && !Has(Fn, "IA_Fury") && !Has(Fn, "IA_Surge"), "the only extra presses are the roll (auto-dodge) and the prompt's own USE / PULL (auto-interact)");
		Check(Has(Wire, "ECard::AutoRun") && Has(Wire, "ECard::AutoAttack"), "a one-time card for each feature");
	}

	std::printf("autoplay: %d checks, %d failed\n", Checks, Failures);
	return Failures == 0 ? 0 : 1;
}
