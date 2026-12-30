// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// engine-free checks of the glue between the controls / guides cores and the game (LGCore/LGControlsWire.h):
// the settings migration (a 1.0.30 layout loads as the new default, the one-time card for existing players only), the
// hints' trigger wiring (HintTracker over LGGuides: a hint only when struggling, never again once the move is used),
// the practice lines and cards, the Controls page, and source checks that the Unreal side calls these cores instead
// of keeping its own copy. Same style as LGControlsTests.cpp. Built and run by Tests/run-controls-tests.sh.
#include "LGCore/LGControlsWire.h"
#include "LGCore/LGPhone.h"
#include "LGCore/LGPlayWords.h"
#include "LGCore/LGFireFx.h"

#include "LGCore/LGPuzzleCore.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

using namespace LGCore;
using namespace LGCore::Wire;
using Guides::EHint;
using Guides::EMove;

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
	bool Has(const std::string& S, const std::string& Sub) { return S.find(Sub) != std::string::npos; }
	std::string ReadFile(const std::string& Path)
	{
		std::ifstream F(Path);
		std::stringstream B;
		B << F.rdbuf();
		return B.str();
	}
	int Words(const std::string& S)
	{
		std::istringstream In(S);
		std::string W;
		int N = 0;
		while (In >> W) ++N;
		return N;
	}
	// run the tracker for Seconds of frames of Dt with this frame and these moves used on the first frame only
	EHint Run(HintTracker& T, Frame F, float Seconds, double& Now, unsigned UsedFirst = 0, float Dt = 0.1f)
	{
		EHint Got = EHint::None;
		F.Dt = Dt;
		for (float S = 0.f; S < Seconds; S += Dt)
		{
			T.Tick(F, S == 0.f ? UsedFirst : 0u);
			Now += Dt;
			const EHint H = T.Poll(Now);
			if (H != EHint::None && Got == EHint::None) Got = H;
		}
		return Got;
	}
	Frame Fight()
	{
		Frame F;
		F.bInFight = true;
		F.bHasFire = F.bHasTethers = true;
		return F;
	}
	// a fight won: Seconds in it, then a frame out of it
	void WinFight(HintTracker& T, double& Now, unsigned Used, bool bHasFire = true)
	{
		Frame F = Fight();
		F.bHasFire = bHasFire;
		F.Dt = 0.5f;
		T.Tick(F, Used);
		Now += 0.5;
		F.bInFight = false;
		T.Tick(F, 0u);
		Now += 0.5;
	}
}

int main(int argc, char** argv)
{
	const std::string Ue5 = argc > 1 ? argv[1] : ".";
	const std::string Src = Ue5 + "/LastGod/Source/LastGod";

	Group = "migrate";
	{
		const std::string Default = Controls::SaveLayout(Controls::Custom());
		// a new install: Simple, the default layout, no card
		SettingsIn New;
		SettingsOut O = Migrate(New);
		Check(O.Scheme == 1 && O.LayoutVersion == 2 && !O.bShowCard && O.bChanged, "a new install gets Simple, layout v2, no card");
		Check(O.LayoutText == Default, "a new install's layout is the default: " + O.LayoutText);
		// a 1.0.30 player (practice done, or a save): the card, the default layout (the IA_Light offsets dropped)
		SettingsIn Old;
		Old.bTutorialDone = true;
		O = Migrate(Old);
		Check(O.bShowCard && O.Scheme == 1, "a 1.0.30 player who did the practice sees the card once, Simple preselected");
		Old.bTutorialDone = false;
		Old.bHasSave = true;
		Check(Migrate(Old).bShowCard, "a 1.0.30 player with a save sees the card");
		Old.bCardSeen = true;
		Check(!Migrate(Old).bShowCard, "the card never comes back once answered");
		// a v1 text (or anything from 1.0.30) at version 0: the default
		SettingsIn V1;
		V1.LayoutText = "v1;IA_Light=-120,-60";
		V1.bHasSave = true;
		O = Migrate(V1);
		Controls::Custom C;
		Check(Controls::LoadLayout(O.LayoutText, C) && C.Move.empty() && C.Size.empty() && !C.bMirror, "a v1 layout loads as the new default (no moved button)");
		// the global size carries over, clamped; a NaN does not
		V1.ButtonScale = 1.3f;
		Check(std::fabs(LayoutOf(Migrate(V1).LayoutText).Scale - 1.3f) < 0.002f, "1.0.30's global button size 130% carries over");
		V1.ButtonScale = 9.f;
		Check(std::fabs(LayoutOf(Migrate(V1).LayoutText).Scale - Controls::ScaleMax) < 0.002f, "a global size out of range is clamped");
		V1.ButtonScale = std::numeric_limits<float>::quiet_NaN();
		Check(std::fabs(LayoutOf(Migrate(V1).LayoutText).Scale - 1.f) < 0.002f, "a NaN global size becomes 100%");
		// a 1.0.31 file: kept as it is
		Controls::Custom Mine;
		Mine.bMirror = true;
		Check(Controls::TryMove(Mine, Controls::ETouch::Attack, 222.f, 850.f, 2400.f, 1080.f), "(set-up: the left-hand move is allowed)");
		Check(Controls::TrySize(Mine, Controls::ETouch::Dodge, 1.1f, 2400.f, 1080.f), "(set-up: a 110% DODGE fits beside JUMP)");
		SettingsIn V2;
		V2.LayoutVersion = 2;
		V2.LayoutText = Controls::SaveLayout(Mine);
		V2.Scheme = 1;
		V2.bTutorialDone = true;
		O = Migrate(V2);
		Check(O.LayoutText == V2.LayoutText && !O.bChanged && !O.bShowCard, "a 1.0.31 layout is kept as it is, no card, nothing written");
		V2.Scheme = 0;
		Check(Migrate(V2).Scheme == 0 && !Migrate(V2).bChanged, "Classic chosen stays Classic");
		V2.Scheme = -1;
		Check(Migrate(V2).Scheme == 1 && Migrate(V2).bChanged, "a scheme never chosen becomes Simple");
		V2.LayoutText = "v2;m=1;s=nan";
		O = Migrate(V2);
		Check(O.LayoutText == Default && O.bChanged, "a broken 1.0.31 layout is replaced by the default");
		V2.LayoutText = "garbage";
		Check(Migrate(V2).LayoutText == Default, "garbage is replaced by the default");
		Check(LayoutOf("garbage").Move.empty() && LayoutOf("").Size.empty(), "LayoutOf: defaults on garbage");
		// round trip through the migration keeps every move and size
		SettingsIn V3;
		V3.LayoutVersion = 2;
		V3.Scheme = 1;
		V3.LayoutText = Controls::SaveLayout(Mine);
		const Controls::Custom R = LayoutOf(Migrate(V3).LayoutText);
		Check(R.bMirror && R.Move.count(Controls::ETouch::Attack) && R.Size.count(Controls::ETouch::Dodge) && std::fabs(R.Size.at(Controls::ETouch::Dodge) - 1.1f) < 0.002f, "a left-hand layout with a moved ATTACK and a 110% DODGE survives");
	}

	Group = "notes";
	{
		auto M = [](const char* N) { return MoveOfNote(N); };
		Check(M("roll") == int(EMove::Dodge) && M("sidestep") == int(EMove::Dodge) && M("slip") == int(EMove::Dodge), "roll, sidestep, slip = dodge");
		Check(M("block") == int(EMove::Block) && M("parry") == int(EMove::Block) && M("guard") == int(EMove::Block), "block, parry, guard = block");
		Check(M("power_EM") == int(EMove::Block) && M("power_ER") == int(EMove::Block), "the block's ember powers count as blocking");
		Check(M("power_EP") == int(EMove::Fire) && M("surge") == int(EMove::Fire), "Pyreshard and Ember Surge = fire");
		Check(M("pull") == int(EMove::Pull) && M("jump") == int(EMove::Jump) && M("glide") == int(EMove::Jump), "pull, jump, glide");
		Check(M("fury_r") == int(EMove::Fury) && M("fury_shiftq") == int(EMove::Fury), "both Fury notes");
		Check(M("hurt") < 0 && M("death") < 0 && M("checkpoint") < 0 && M("") < 0, "notes that are not moves");
		auto I = [](const char* N) { return MoveOfInput(N); };
		Check(I("L") == int(EMove::Attack) && I("L L L L L") == int(EMove::Attack) && I("air L") == int(EMove::Attack), "lights");
		Check(I("H") == int(EMove::Heavy) && I("L L H") == int(EMove::Heavy) && I("air L L H") == int(EMove::Heavy) && I("E then H") == int(EMove::Heavy), "heavies by their last press");
		Check(I("H L") == int(EMove::Attack) && I("jump then L") == int(EMove::Attack), "a heavy then a light is a light");
		Check(I("hold H") == int(EMove::Heavy) && I("hold L") == int(EMove::Fire), "Updraft is a heavy; Ember Cyclone is FIRE held on the phone");
		Check(I("hold Q + L") == int(EMove::Block) && I("hold Q + F") == int(EMove::Block), "the ember powers come from a block");
		Check(I("E") == int(EMove::Pull) && I("air E") == int(EMove::Pull) && I("E (Undertow woken)") == int(EMove::Pull), "pulls");
		// every row of the moveset maps to a move
		std::ifstream Csv(Ue5 + "/LastGod/Content/Data/Moveset.csv");
		std::string Line;
		int Rows = 0, Mapped = 0;
		std::getline(Csv, Line);
		while (std::getline(Csv, Line))
		{
			std::vector<std::string> Cells;
			std::stringstream In(Line);
			for (std::string Cell; std::getline(In, Cell, ',');) Cells.push_back(Cell);
			if (Cells.size() < 3) continue;
			++Rows;
			if (MoveOfInput(Cells[2]) >= 0) ++Mapped;
			else Check(false, "a moveset input maps to no move: " + Cells[2]);
		}
		Check(Rows >= 25 && Mapped == Rows, "every Moveset.csv input maps to a move (" + std::to_string(Mapped) + "/" + std::to_string(Rows) + ")");
	}

	Group = "hints";
	{
		double Now = 0.0;
		// nothing struggling: ten minutes of fights and walks, no hint
		{
			HintTracker T;
			Frame F = Fight();
			Check(Run(T, F, 300.f, Now) == EHint::None, "a player fighting well gets no hint in 5 minutes");
			F.bInFight = false;
			Check(Run(T, F, 300.f, Now) == EHint::None, "a player walking gets no hint");
		}
		// two defeats to blockable blows: the block hint; once the player blocks, never again
		{
			HintTracker T;
			Now = 1000.0;
			T.OnDeath(Guides::EDeath::Blockable);
			Check(Run(T, Frame(), 1.f, Now) == EHint::None, "one defeat: no hint yet");
			T.OnDeath(Guides::EDeath::Blockable);
			Check(Run(T, Frame(), 1.f, Now) == EHint::Block, "two blockable defeats in a row: the block hint");
			Run(T, Frame(), 1.f, Now, Bit(EMove::Block));
			Check(Guides::Learned(T.Learned(), EMove::Block), "a block is learned for good");
			for (int K = 0; K < 6; ++K) T.OnDeath(Guides::EDeath::Blockable);
			Check(Run(T, Frame(), 400.f, Now) == EHint::None, "after the first block, six more defeats bring no block hint");
		}
		// a block before the second defeat resets the count
		{
			HintTracker T;
			Now = 3000.0;
			T.OnDeath(Guides::EDeath::Blockable);
			HintTracker U = T;
			Run(U, Frame(), 0.2f, Now, Bit(EMove::Block));
			U.OnDeath(Guides::EDeath::Blockable);
			Check(Run(U, Frame(), 1.f, Now) == EHint::None, "a block between the defeats: no hint");
		}
		// unblockable defeats: the dodge hint
		{
			HintTracker T;
			Now = 5000.0;
			T.OnDeath(Guides::EDeath::Unblockable);
			T.OnDeath(Guides::EDeath::Unblockable);
			Check(Run(T, Frame(), 1.f, Now) == EHint::Dodge, "two unblockable defeats: the dodge hint");
		}
		// low health in a fight without a roll or a block for 8 s
		{
			HintTracker T;
			Now = 7000.0;
			Frame F = Fight();
			F.HealthFrac = 0.2f;
			Check(Run(T, F, 7.5f, Now) == EHint::None, "7.5 s low: no hint yet");
			Check(Run(T, F, 1.f, Now) == EHint::Dodge, "8 s low in a fight without dodging: the dodge hint");
			HintTracker U;
			Run(U, F, 5.f, Now);
			Run(U, F, 0.1f, Now, Bit(EMove::Dodge));
			Check(Run(U, F, 5.f, Now) == EHint::None, "a roll at 5 s resets the count (and learns the dodge)");
			HintTracker V;
			F.HealthFrac = 0.5f;
			Check(Run(V, F, 30.f, Now) == EHint::None, "half health is not struggling");
		}
		// a USE prompt left standing 15 s
		{
			HintTracker T;
			Now = 9000.0;
			Frame F;
			F.bPromptUp = true;
			Check(Run(T, F, 14.5f, Now) == EHint::None, "14.5 s at a prompt: no hint");
			Check(Run(T, F, 1.f, Now) == EHint::Use, "15 s at a prompt: the USE hint");
			HintTracker U;
			Run(U, F, 3.f, Now, Bit(EMove::Use));
			Check(Guides::Learned(U.Learned(), EMove::Use), "a prompt used is USE learned");
			Check(Run(U, F, 60.f, Now) == EHint::None, "after USE is learned, no USE hint");
		}
		// a far marked foe and no pull for 20 s (only with the chains)
		{
			HintTracker T;
			Now = 11000.0;
			Frame F = Fight();
			F.bFarMarkedFoe = true;
			Check(Run(T, F, 21.f, Now) == EHint::Pull, "20 s with a far foe and no pull: the PULL hint");
			HintTracker U;
			F.bHasTethers = false;
			Check(Run(U, F, 60.f, Now) == EHint::None, "no chains yet: no PULL hint");
		}
		// FURY full and unused for 20 s
		{
			HintTracker T;
			Now = 13000.0;
			Frame F;
			F.bFuryFull = true;
			Check(Run(T, F, 21.f, Now) == EHint::Fury, "FURY full 20 s: the FURY hint");
			HintTracker U;
			Run(U, F, 10.f, Now);
			Run(U, F, 0.1f, Now, Bit(EMove::Fury));
			Check(Run(U, F, 60.f, Now) == EHint::None, "FURY used: never again");
		}
		// three fights won without a heavy; a heavy in a fight resets
		{
			HintTracker T;
			Now = 15000.0;
			WinFight(T, Now, Bit(EMove::Attack));
			WinFight(T, Now, Bit(EMove::Attack));
			Check(T.Poll(Now) == EHint::None, "two fights without a heavy: no hint");
			WinFight(T, Now, Bit(EMove::Attack) | Bit(EMove::Fire));
			Check(T.Poll(Now) == EHint::Heavy, "three fights won without a heavy: the heavy hint");
			HintTracker U;
			WinFight(U, Now, Bit(EMove::Attack) | Bit(EMove::Fire));
			WinFight(U, Now, Bit(EMove::Heavy) | Bit(EMove::Fire));
			WinFight(U, Now, Bit(EMove::Attack) | Bit(EMove::Fire));
			WinFight(U, Now, Bit(EMove::Attack) | Bit(EMove::Fire));
			Check(U.Poll(Now) == EHint::None, "a heavy in the second fight resets the count");
		}
		// three fights without FIRE, only once the ember is awake
		{
			HintTracker T;
			Now = 17000.0;
			for (int K = 0; K < 5; ++K) WinFight(T, Now, Bit(EMove::Heavy), false);
			Check(T.Poll(Now) == EHint::None, "no ember yet: no FIRE hint");
			for (int K = 0; K < 3; ++K) WinFight(T, Now, Bit(EMove::Heavy), true);
			Check(T.Poll(Now) == EHint::Fire, "three fights after the ember without FIRE: the FIRE hint");
		}
		// a defeat is not a fight won
		{
			HintTracker T;
			Now = 19000.0;
			for (int K = 0; K < 5; ++K)
			{
				Frame F = Fight();
				F.Dt = 0.5f;
				T.Tick(F, 0u);
				T.OnDeath(Guides::EDeath::Crowd);
				F.bAlive = false;
				T.Tick(F, 0u);
				F.bAlive = true;
				F.bInFight = false;
				T.Tick(F, 0u);
			}
			Check(T.S.FightsNoHeavy == 0, "five defeats are not five fights won without a heavy");
		}
		// busy: nothing while a scene, a menu or the practice is on
		{
			HintTracker T;
			Now = 21000.0;
			Frame F;
			F.bFuryFull = true;
			F.bBusy = true;
			Check(Run(T, F, 40.f, Now) == EHint::None, "no hint while busy");
			F.bBusy = false;
			Check(Run(T, F, 0.2f, Now) == EHint::Fury, "the hint waits for the scene to end");
		}
		// one at a time: the global cooldown, and the session cap
		{
			HintTracker T;
			Now = 23000.0;
			Frame F;
			F.bFuryFull = F.bPromptUp = true;
			F.bHasFire = F.bHasTethers = true;
			int Shown = 0;
			double FirstAt = -1, SecondAt = -1;
			for (float S = 0.f; S < 300.f; S += 0.1f)
			{
				F.Dt = 0.1f;
				T.Tick(F, 0u);
				Now += 0.1;
				if (T.Poll(Now) != EHint::None)
				{
					++Shown;
					if (FirstAt < 0) FirstAt = Now;
					else if (SecondAt < 0) SecondAt = Now;
				}
			}
			Check(Shown >= 2 && SecondAt - FirstAt >= Guides::GlobalCooldown - 0.01, "two struggles at once: the second hint 45 s after the first");
			for (int K = 0; K < 20; ++K) { T.OnDeath(Guides::EDeath::Blockable); T.OnDeath(Guides::EDeath::Unblockable); Run(T, F, 130.f, Now); }
			Check(T.St.Shown <= Guides::SessionCap, "at most 4 hints a session (" + std::to_string(T.St.Shown) + ")");
		}
		// learned moves from the settings file: never hinted
		{
			HintTracker T;
			Now = 90000.0;
			T.St.Learned = 0x1FF;
			Frame F;
			F.bFuryFull = F.bPromptUp = true;
			T.OnDeath(Guides::EDeath::Blockable);
			T.OnDeath(Guides::EDeath::Blockable);
			Check(Run(T, F, 200.f, Now) == EHint::None, "every move learned (the settings' HintsLearned): no hint ever");
		}
	}

	Group = "practice";
	{
		using Controls::EStep;
		const EStep Steps[] = { EStep::Move, EStep::Attack, EStep::Heavy, EStep::Dodge, EStep::Guard, EStep::Context, EStep::Target, EStep::Done };
		for (EStep S : Steps)
			for (int Hl = 0; Hl < 2; ++Hl)
			{
				const std::string L = StepLine(S, Hl == 1, false);
				Check(!L.empty() && Words(L) <= 7, "step line at most 7 words: " + L);
				const std::string Re = StepLine(S, Hl == 1, true);
				Check(S == EStep::Done ? Re == L : (Has(Re, L) && Re.size() > L.size()), "a repeat leads with 'Like this': " + Re);
			}
		Check(StepLine(EStep::Attack, false, false) == "Tap ATTACK" && StepLine(EStep::Guard, false, false) == "Hold DODGE to block", "the spec's lines");
		Check(StepLine(EStep::Context, true, false) == "PULL dabao, kheench lo", "Hinglish, Latin script");
		Check(StepButton(EStep::Move) == -1 && StepButton(EStep::Attack) == int(Controls::ETouch::Attack) && StepButton(EStep::Heavy) == int(Controls::ETouch::Attack), "the stick, then ATTACK rings");
		Check(StepButton(EStep::Dodge) == int(Controls::ETouch::Dodge) && StepButton(EStep::Guard) == int(Controls::ETouch::Dodge) && StepButton(EStep::Context) == int(Controls::ETouch::Pull), "DODGE, then PULL rings (its own button since 1.0.37)");
		Check(StepButton(EStep::Target) == -2 && StepButton(EStep::Done) == -2, "nothing rings for the pick and the end");
		// a step's button is on screen when it is taught (LGControls TaughtMask)
		for (EStep S : Steps)
		{
			const int B = StepButton(S);
			if (B >= 0) Check(Controls::Taught(Controls::TaughtMask(S), static_cast<Controls::ETouch>(B)), std::string("the button a step teaches is shown in that step: ") + StepLine(S, false, false));
		}
		for (int C = 0; C < static_cast<int>(ECard::Count); ++C)
			for (int Hl = 0; Hl < 2; ++Hl)
			{
				const std::string L = CardLine(static_cast<ECard>(C), Hl == 1);
				Check(!L.empty() && Words(L) <= 12, "a card line, at most 12 words: " + L);
			}
		Check(Has(CardLine(ECard::Fury, false), "FURY") && Has(CardLine(ECard::Jump, false), "Tap JUMP") && Has(CardLine(ECard::Powers, false), "rest your thumb on FIRE"), "the spec's cards");
		const std::string Card = NewControlsCard();
		Check(Has(Card, "ATTACK") && Has(Card, "DODGE") && Has(Card, "JUMP is its own button") && Has(Card, "USE or PULL") && Has(Card, "Settings > Controls"), "the new-controls card names the buttons and where to change back");
	}

	Group = "page";
	{
		const std::string Simple = ControlsPage(true, true), Classic = ControlsPage(true, false), Keys = ControlsPage(false, true);
		Check(Has(Simple, "ATTACK") && Has(Simple, "hold: a heavy") && Has(Simple, "hold: BLOCK") && Has(Simple, "JUMP      its own button") && Has(Simple, "tap an enemy") && Has(Simple, "FURY"), "the Simple page names every button and gesture");
		Check(!Has(Simple, "double tap") && !Has(Simple, "LIGHT") && !Has(Simple, "HEAVY ") && !Has(Simple, "GUARD"), "the Simple page has none of the 1.0.30 words");
		Check(Has(Classic, "flick up") && Has(Classic, "double tap") && Has(Classic, "hold"), "the Classic page is 1.0.30's (the touch bot's controls-page check)");
		Check(Has(Keys, "W A S D") && !Has(Keys, "ATTACK"), "a desktop gets its keys");
		Check(Has(Simple, "EYE") && Has(Simple, "look all around") && Has(Keys, "Left Alt  look around"), "1.0.39: the page names EYE (free look) and its key");
	}

	Group = "text";
	{
		// nothing paid, no "AI", no other games named, in any shipped line of these cores
		std::vector<std::string> All = { NewControlsCard(), ControlsPage(true, true), ControlsPage(true, false), ControlsPage(false, false) };
		for (int S = 0; S <= static_cast<int>(Controls::EStep::Done); ++S) for (int Hl = 0; Hl < 2; ++Hl) for (int Re = 0; Re < 2; ++Re) All.push_back(StepLine(static_cast<Controls::EStep>(S), Hl, Re));
		for (int C = 0; C < static_cast<int>(ECard::Count); ++C) for (int Hl = 0; Hl < 2; ++Hl) All.push_back(CardLine(static_cast<ECard>(C), Hl));
		for (const std::string& T : Guides::AllTips(true)) All.push_back(T);
		for (const std::string& T : Guides::AllTips(false)) All.push_back(T);
		for (const std::string& T : All)
		{
			const std::string Pad = " " + T + " ";
			Check(!Has(T, "Purchase") && !Has(T, "purchase") && !Has(T, "Unlock for") && !Has(T, "price") && !Has(T, "$") && !Has(T, "Rs."), "nothing paid: " + T);
		}
	}

	Group = "aim";
	{
		// the picked foe, then the soft target, a step past reach on Simple; else the nearest in front within reach
		AimCand Near; Near.DistM = 1.5f; Near.OffDeg = 20.f; Near.Score = 1.5f;
		AimCand SoftFar; SoftFar.bSoft = true; SoftFar.DistM = 4.0f; SoftFar.OffDeg = 120.f; SoftFar.Score = 4.f;
		AimCand Picked; Picked.bLocked = true; Picked.DistM = 4.2f; Picked.OffDeg = 150.f; Picked.Score = 4.2f;
		{
			const AimCand C[] = { Near, SoftFar };
			Check(AimPick(C, 2, 3.f, SoftReachExtraM) == 1, "aim: the soft target a step past reach wins over a nearer foe (walk toward a foe: the blows go to him)");
			Check(AimPick(C, 2, 3.f, 0.f) == 0, "aim: Classic / bots (no extra reach): the nearest in front, as before");
		}
		{
			const AimCand C[] = { Near, SoftFar, Picked };
			Check(AimPick(C, 3, 3.f, SoftReachExtraM) == 2, "aim: a tap-picked foe wins over the soft target, behind Arin or not");
		}
		{
			AimCand TooFar = SoftFar; TooFar.DistM = 3.f + SoftReachExtraM + 0.1f;
			const AimCand C[] = { Near, TooFar };
			Check(AimPick(C, 2, 3.f, SoftReachExtraM) == 0, "aim: a soft target well out of reach does not pull the swing away from a foe in reach");
			const AimCand C2[] = { TooFar };
			Check(AimPick(C2, 1, 3.f, SoftReachExtraM) == -1, "aim: nothing near: the swing goes where Arin faces");
		}
		{
			AimCand Behind = Near; Behind.OffDeg = 120.f;
			AimCand Front2 = Near; Front2.DistM = 2.5f; Front2.Score = 2.5f;
			const AimCand C[] = { Behind, Front2 };
			Check(AimPick(C, 2, 3.f, SoftReachExtraM) == 1, "aim: with no soft target, a foe behind is not turned to (the front cone)");
			AimCand LockedIn = Behind; LockedIn.bLocked = true;
			const AimCand C2[] = { Front2, LockedIn };
			Check(AimPick(C2, 2, 3.f, 0.f) == 1, "aim: Classic lock-on in reach still wins (unchanged)");
			AimCand LockedOut = LockedIn; LockedOut.DistM = 3.5f;
			const AimCand C3[] = { Front2, LockedOut };
			Check(AimPick(C3, 2, 3.f, 0.f) == 0, "aim: Classic lock-on out of reach does not turn him (unchanged)");
		}
		Check(AimPick(nullptr, 0, 3.f, SoftReachExtraM) == -1, "aim: no foes");
		Check(AimStepM(4.0f, 3.f, 0.f, SoftReachExtraM) > 1.49f && AimStepM(4.0f, 3.f, 0.f, SoftReachExtraM) <= SoftReachExtraM, "aim step: closes the gap to just inside reach, at most the extra");
		Check(AimStepM(3.2f, 3.f, 0.f, SoftReachExtraM) > 0.69f && AimStepM(3.2f, 3.f, 0.f, SoftReachExtraM) < 0.71f, "aim step: 3.2 m with 3 m reach -> 0.7 m");
		Check(AimStepM(2.0f, 3.f, 0.f, SoftReachExtraM) == 0.f, "aim step: a foe in reach: no step");
		Check(AimStepM(4.0f, 3.f, 1.6f, SoftReachExtraM) == 0.f, "aim step: a lunge move keeps its own lunge (now aimed at him)");
		Check(AimStepM(4.0f, 3.f, 0.f, 0.f) == 0.f, "aim step: Classic: never");
		{
			// wiring: the settings rows, the layout flags, FitExtras, the pinch
			const std::string TouchSrc = ReadFile(Src + "/Private/LGTouch.cpp"), MenuSrc = ReadFile(Src + "/Private/LGMenu.cpp");
			Check(Has(MenuSrc, "Extra HEAVY   < %s >") && Has(MenuSrc, "Extra BLOCK   < %s >") && Has(MenuSrc, "Set->bExtraHeavy = !Set->bExtraHeavy") && Has(MenuSrc, "Set->bExtraBlock = !Set->bExtraBlock"), "LGMenu: Extra HEAVY / Extra BLOCK rows flip the settings");
			Check(Has(TouchSrc, "Layout.bExtraHeavy = Set->bExtraHeavy") && Has(TouchSrc, "LGCore::Controls::FitExtras(Layout, Wd, Ht)") && Has(TouchSrc, "LGCore::Controls::PinchSize(PinchStartSize, PinchStartDist"), "LGTouch: extras from the settings, fitted by FitExtras; the editor's pinch through PinchSize");
			int Rows = 0;
			for (const char* R : { "Controls   < %s >", "Hand   < %s >", "Hold time", "Guard   < %s >", "Button size", "Opacity", "Extra HEAVY", "Extra BLOCK", "Vibration", "Auto camera", "Auto-run   < %s >", "Auto-attack   < %s >", "Auto-loot   < %s >", "Auto-target   < %s >", "Auto-dodge (Story)   < %s >", "Auto-interact   < %s >", "Shake", "Practice language", "Customize controls", "Reset button layout", "Back" }) Rows += Has(MenuSrc, R) ? 1 : 0;
			// (LGGameplayTests checks 21 rows fit and can be tapped on every supported screen)
			Check(Rows == 21 && Has(MenuSrc, "constexpr int32 MaxRows = 24;"), "LGMenu: the Simple Controls page's 21 rows all have a row text");
		}
		const std::string Combo = ReadFile(Src + "/Private/LGComboComponent.cpp");
		Check(Has(Combo, "LGCore::Wire::AimPick(C.GetData(), C.Num()") && Has(Combo, "T->GetSoftTarget()") && Has(Combo, "AimTarget(Move, &AimStep)") && Has(Combo, "AimStep * (S("), "LGComboComponent: the aim reads the soft target through AimPick and steps by AimStepM");
		// the practice's PULL step counts a pull that started on a foe
		{
			const std::string Tut = ReadFile(Src + "/Private/LGTutorial.cpp");
			Check(Has(Combo, "if (bStarted) ++PullsStarted;"), "LGComboComponent: a Tether Pull that starts on a foe is counted");
			Check(Has(Tut, "At.Pulls = A ? A->GetPullsStarted() + A->GetPracticePullPresses() : 0;") && Has(Tut, "In.Pulls = A->GetPullsStarted() + A->GetPracticePullPresses() - At.Pulls;") && !Has(Tut, "In.Pulls = A->GetPullsLanded()"),
				"LGTutorial: the PULL step reads the pulls started, not only the hooks that bit");
			const std::string Chr = ReadFile(Src + "/Private/LGCharacter.cpp");
			Check(Has(Chr, "if (bPreferPull) ++PracticePullPresses;"), "LGCharacter: a PULL press during the practice is counted");
			Check(Has(Chr, "if (!bPreferPull && Combo->TryGrab()) return;"), "LGCharacter: the PULL practice throws the chain instead of grabbing its half-health raider");
		}
		// device profiles: the Mali-G57 7 GB+ HD profile is declared, matched ahead of the low-end Mali rule, and counts as
		// HD-capable in LGPacks. the Bifrost Mali rules (OpenGL ES) come before the memory rules and the low-end Mali one;
		// their single-compile Vulkan profile is gone (LGTierRulesTests checks each GPU's RHI)
		{
			const std::string Dp = ReadFile(Ue5 + "/LastGod/Config/DefaultDeviceProfiles.ini");
			const std::string Packs = ReadFile(Src + "/Private/LGPacks.cpp");
			const size_t Hd = Dp.find("+MatchProfile=(Profile=\"Android_LowEnd_HD_Vulkan\",Match=((SourceType=SRC_GpuFamily,CompareType=CMP_Regex,MatchString=\"^Mali\\\\-G57"), G5 = Dp.find("+MatchProfile=(Profile=\"Android_LowEnd_MaliG5x\",Match=((SourceType=SRC_GpuFamily,CompareType=CMP_Regex,MatchString=\"^Mali\\\\-G(31|51|52)");
			const size_t Low = Dp.find("+MatchProfile=(Profile=\"Android_LowEnd_Vulkan\",Match=((SourceType=SRC_GpuFamily,CompareType=CMP_Regex,MatchString=\"^Mali");
			Check(Hd != std::string::npos && G5 != std::string::npos && Low != std::string::npos && Hd < Low && G5 < Low, "DeviceProfiles: the Mali-G57 rule (1.0.36 r49: the HD low-end profile) and the Bifrost OpenGL ES rules (1.0.46) come before the low-end Mali rule");
			Check(Has(Dp, "[Android_LowEnd_HD_Vulkan DeviceProfile]") && Has(Dp, "+DeviceProfileNameAndTypes=Android_LowEnd_HD_Vulkan,Android"), "DeviceProfiles: the HD profile is declared");
			Check(!Has(Dp, "Android_LowEnd_MaliG5x_Vulkan"), "1.0.46: no Vulkan profile for the Mali-G31/G51/G52 (they run OpenGL ES)");
			Check(Has(Dp, "[Android_LowEnd_MaliG5x DeviceProfile]") && Has(Dp, "+DeviceProfileNameAndTypes=Android_LowEnd_MaliG5x,Android"), "DeviceProfiles: the low-end Bifrost Mali have an OpenGL ES profile");
			Check(Has(Packs, "TEXT(\"Android_LowEnd_HD_Vulkan\")"), "LGPacks: the HD profile counts as HD-capable");
		}
	}

	Group = "wiring";
	{
		// the Unreal side calls the cores (no copy of the rules)
		const std::string Touch = ReadFile(Src + "/Private/LGTouch.cpp"), TouchH = ReadFile(Src + "/Public/LGTouch.h");
		// on a phone the look never sets the screen percentage (the governor's and the preset's); it held 100 %
		Check(Has(ReadFile(Src + "/Private/LGLookSubsystem.cpp"), "It.Key.Equals(TEXT(\"r.ScreenPercentage\"), ESearchCase::IgnoreCase)) continue;"), "the look leaves the phone's screen percentage to the governor and the preset");
		// Customize controls hides a disc the layout does not place (HEAVY / BLOCK while off sat at the top left, half off)
		Check(Has(Touch, "P.bVisible);") && Has(Touch, "const bool bHide = !bPlaced ||"), "Customize controls: an unplaced disc is hidden, not left at (0, 0)");
		// the touch floor and the menus' scale come from the panel's size in inches
		Check(Has(Touch, "ComputePhysicalScreenDimensions") && Has(Touch, "ShortDpFromInches"), "the screen's dp from its physical size");
		// (the gate: SIGSEGV at the first ATTACK of the practice): a disc shown pressed by its action, with no
		// finger held, has no press time; the hold ring never reads it then
		Check(Touch.find("bDown && bVis ? static_cast<float>(T - *Since)") == std::string::npos && Touch.find("Since && bVis ? static_cast<float>(T - *Since)") != std::string::npos, "touch: the hold ring reads a press time only when a finger holds the disc");
		const std::string Tut = ReadFile(Src + "/Private/LGTutorial.cpp"), Hud = ReadFile(Src + "/Private/LGHUD.cpp");
		const std::string Menu = ReadFile(Src + "/Private/LGMenu.cpp"), Save = ReadFile(Src + "/Public/LGSave.h");
		Check(!Touch.empty() && !Tut.empty() && !Hud.empty() && !Menu.empty() && !Save.empty(), "the Unreal sources are readable");
		for (const char* Call : { "LGCore::Controls::Place(", "LGCore::Controls::Hit(", "Machine.Down(", "Machine.Over(", "Machine.SwipeUp(", "Machine.StickPushed(", "Machine.Blocked(",
				 "Machine.Up(", "Machine.Tick(", "Machine.Cancel(", "Machine.Drain()", "LGCore::Controls::ResolveContext(", "CtxLabel.Update(", "Targets.Tap(", "Targets.Tick(",
				 "LGCore::Controls::TryMove(", "LGCore::Controls::TrySize(", "LGCore::Controls::SaveLayout(", "LGCore::Wire::Migrate(", "LGCore::Wire::LayoutOf(", "LGCore::Controls::InStickZone(",
				 "LGCore::LayoutInput(TCHAR_TO_UTF8(*In), IsSimple())", "ApplicationWillDeactivateDelegate", "TEXT(\"lg.R39Controls\"), 1" })
			Check(Has(Touch, Call), std::string("LGTouch.cpp calls ") + Call);
		// (the layer asks LGCore::LayoutInput, which asks the Simple layout's own words)
		Check(LGCore::LayoutInput("L L H", true) == LGCore::Guides::SimpleInput("L L H") && LGCore::LayoutInput("L L H", false) != LGCore::LayoutInput("L L H", true), "a move's input reads in the Simple layout's buttons on Simple only");
		Check(Has(TouchH, "LGCore::Controls::TouchMachine Machine;") && Has(TouchH, "LGCore::Controls::Targeting Targets;"), "the touch layer holds the core's machine and targeting");
		// Simple: BLOCK at touch-down (no 0.18 s wait) and no label swaps but the context button's
		const size_t SimpleAt = Touch.find("void ULGTouchWidget::TickSimple");
		const std::string SimpleTick = SimpleAt == std::string::npos ? std::string() : Touch.substr(SimpleAt);
		Check(!SimpleTick.empty() && !Has(SimpleTick, "TEXT(\"GUARD\")") && !Has(SimpleTick, "hold: FURY") && !Has(SimpleTick, "0.18"), "Simple: no GUARD / FURY label swaps, no 0.18 s guard wait");
		Check(Has(Touch, "Machine.Down(Id, static_cast<LGCore::Controls::ETouch>(Btn), T, RollsAtOnce(), A->HasFire(), CtxLabel.Shown());"), "a Simple disc goes to the machine at touch-down, with the context word shown then");
		Check(Has(Touch, "else if (bSimpleNow && !F->bGesture && LGCore::IsTap(T - F->StartT, F->Travel)) TapPick(L);"), "Simple: a look tap picks a foe (the double-tap lock is Classic only)");
		Check(Has(Touch, "if (bSimpleNow && C.Simple >= 0)") || Has(Touch, "if (C.Simple >= 0) continue;"), "the Classic loop leaves the Simple discs alone");
		// the practice and the guides
		for (const char* Call : { "NextStep(Step, In)", "StepTimeout(Step, bShort)", "LGCore::Wire::StepLine(", "LGCore::Wire::StepButton(", "Tracker.Tick(F, Used)",
				 "Tracker.Poll(", "Tracker.OnDeath(Cause)", "LGCore::Guides::DeathCause(", "LGCore::Guides::DeathTip(", "LGCore::Guides::HintLine(", "LGCore::Wire::CardLine(", "LGCore::Wire::MoveOfNote(", "LGCore::Wire::MoveOfInput(" })
			Check(Has(Tut, Call), std::string("LGTutorial.cpp calls ") + Call);
		Check(Has(Tut, "Set->HintsLearned = static_cast<int32>(Tracker.Learned())") && Has(Tut, "Tracker.St.Learned = static_cast<unsigned>(Set->HintsLearned)"), "learned moves are kept in the settings (a hint never comes back after the move is used)");
		// hotfix the practice hides no button, and the touch layer tells Place when a prompt is up
		{
			const size_t MaskAt = Tut.find("unsigned ULGTutorialSubsystem::GetTaughtMask() const");
			const std::string MaskFn = MaskAt == std::string::npos ? std::string() : Tut.substr(MaskAt, Tut.find('}', MaskAt) - MaskAt);
			Check(!MaskFn.empty() && Has(MaskFn, "return ~0u;") && !Has(MaskFn, "TaughtMask(Step)"), "the practice never hides a button (GetTaughtMask = every button)");
			Check(Has(SimpleTick, "HS.bPrompt = bPrompt;"), "Simple: a prompt on screen reaches Place (USE always shows at a prompt)");
			Check(Has(Touch, "LGCore::Controls::RepairLayout(Layout, Wd, Ht)"), "a saved layout that does not fit the screen is repaired when the settings are applied");
			// the Classic buttons are drawn at the size that was taken
			const size_t ApplyAt = Touch.find("void ULGTouchWidget::ApplyLayout()");
			Check(ApplyAt != std::string::npos && Touch.find("ApplySimpleSettings();", ApplyAt) < Touch.find("Set->ButtonScale", ApplyAt), "Classic: the button size is read after the layout is repaired");
		}
		Check(Has(Tut, "SetPreferPull(true)") && Has(Tut, "BringRaiderIntoOpen()") && Has(Tut, "A->SetPreferPull(Next == EStep::Context)"), "the PULL step keeps round 24's fix");
		for (const char* Call : { "LGCore::Guides::LoadingTip(", "Touch->GetSoftTarget()", "DrawTargetCorners(PC, Arin)", "G->GetDeathTip()", "ReadoutMode" })
			Check(Has(Hud, Call), std::string("LGHUD.cpp: ") + Call);
		for (const char* Row : { "Controls   < %s >", "Hand   < %s >", "Hold time   < %.2f s >", "Guard   < %s >", "Opacity   < %d%% >", "Practice language   < %s >", "LGCore::Wire::ControlsPage(true, true)", "LGCore::Wire::NewControlsCard()", "TEXT(\"Keep classic\")", "else if (Row == TEXT(\"Move List\")) Open(ELGMenuPage::MoveList);" })
			Check(Has(Menu, Row), std::string("LGMenu.cpp: ") + Row);
		for (const char* Field : { "ControlScheme = -1", "LayoutVersion = 0", "FString LayoutText", "bMirror = false", "TMap<FName, float> ButtonSizes", "HoldTime = 0.25f", "bGuardToggle = false", "ButtonOpacity = 0.85f", "bExtraHeavy", "bExtraBlock", "PracticeLanguage = 0", "bNewControlsSeen = false", "HintsLearned = 0" })
			Check(Has(Save, Field), std::string("ULGSettingsSave: ") + Field);
	}

	// ---- FURY says what it does; FIRE shows ----
	Group = "fury";
	{
		const std::string Combo = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGComboComponent.cpp"), Char = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGCharacter.cpp");
		auto NumAfter = [](const std::string& Text, const std::string& Key) { const size_t At = Text.find(Key); return At == std::string::npos ? -1.0 : std::atof(Text.c_str() + At + Key.size()); };
		// the numbers the player is told are the numbers the game uses
		Check(NumAfter(Combo, "FuryDuration = ") == Wire::FuryMaxSeconds, "FURY text: the seconds are LGComboComponent's FuryDuration (" + std::to_string(NumAfter(Combo, "FuryDuration = ")) + ")");
		Check(NumAfter(Combo, "FuryDamage = ") == Wire::FuryDamageMul, "FURY text: the damage is LGComboComponent's FuryDamage");
		Check(NumAfter(Char, "FuryTaken = ") == Wire::FuryTakenMul, "FURY text: the damage taken is LGCharacter's FuryTaken");
		Check(FuryToast(10.0) == "FURY: +40% damage, 30% less damage taken, 10 s", "the activation toast: " + FuryToast(10.0));
		Check(FuryToast(6.4) == "FURY: +40% damage, 30% less damage taken, 6 s", "a part bar says its own seconds: " + FuryToast(6.4));
		// a notice said again renews the one that stands; in part 12 a spoken line pushes FURY's rule and the split shield away
		{
			float Left = 0.6f, Total = 1.8f;
			LGCore::ToastRenewed(Left, Total, 1.8f);
			Check(std::abs(Left - 1.8f) < 0.001f && std::abs(Total - Left - 1.2f) < 0.001f, "the second shield: the notice lasts as long as a new one and does not fade in again");
			LGCore::ToastRenewed(Left, Total, 1.f);
			Check(std::abs(Left - 1.8f) < 0.001f, "and is never cut short by a shorter one");
			Check(LGCore::ToastYields(FuryToast(10.0)) && LGCore::ToastYields(FuryToast(6.4)) && LGCore::ToastYields("The shield splits"), "FURY's rule and the split shield make room for a voice");
			Check(!LGCore::ToastYields("The chain in his chest glows: hook it now \u00b7 E") && !LGCore::ToastYields("SALTWALK") && !LGCore::ToastYields("The ember rekindles") && !LGCore::ToastYields(""), "what tells him what to do now does not");
			const std::string H = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGHUD.cpp"), P = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGGameplay.cpp");
			Check(Has(P, "if (T.Text == Text)") && Has(P, "LGCore::ToastRenewed(T.Left, T.Total, Seconds);"), "the same words never stand twice, one under the other");
			Check(Has(H, "const bool bSpoken = Tells && Tells->GetSea() && Tells->CurrentLine();") && Has(H, "if (!bSpoken || !LGCore::ToastYields("), "only on the lake: in parts 1 to 11 every notice stands under the line as before");
			// (a task's plate is fitted when its opacity is known: it stood a frame without its words and they a frame without it)
			const size_t Fade = H.find("for (UWidget* W : All) if (W) W->SetRenderOpacity(Play);"), Fit = H.find("FitPlate(ObjectivePlate, Objective);");
			Check(Fade != std::string::npos && Fit != std::string::npos && Fade < Fit && H.find("FitPlate(ObjectivePlate, Objective);", Fit + 1) == std::string::npos, "the task's box comes and goes with its words");
			Check(LGCore::PlayWords::FramesAfterScene >= 2 && LGCore::PlayWords::FramesAfterScene <= 6, "and one frame between two scenes shows nothing of the HUD, a tenth of a second at the most");
		}
		Check(Words(CardLine(ECard::Fury, false)) <= 12 && Has(CardLine(ECard::Fury, false), "+40%") && Has(CardLine(ECard::Fury, false), "tap it"), "the first-fill card says what Fury does: " + CardLine(ECard::Fury, false));
		Check(CardLine(ECard::Fury, true) != CardLine(ECard::Fury, false), "and has its Hinglish line");
		// the moment: glow on Arin, a camera pulse, a sound, a toast, a red edge flash; the button's timer ring; stronger sparks
		Check(Has(Combo, "ALGFuryAura::Spawn(A, FuryTime)") && Has(Combo, "Rig->FovKick(5.f)") && Has(Combo, "LGAudio::Event(this, TEXT(\"fury.ignite\")") && Has(Combo, "FuryToast(FuryTime)") && Has(Combo, "Prog->Flash[4] = 1.f"), "ActivateFury: aura, camera pulse, sound, toast with the real numbers, edge flash");
		Check(Has(Combo, "FuryTime > 0.f) ALGBurnFlame::Spawn(") && Has(Combo, "FuryTime > 0.f ? 1.6f : 1.f"), "hits under Fury throw their own flash and a bigger Niagara spark");
		const std::string Touch = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGTouch.cpp");
		Check(Has(Touch, "TickFuryRing(A, C, bVis)") && Has(Touch, "SFuryDot") && Has(Touch, "GetFuryTime()"), "the touch layer draws FURY's timer ring from the burn's seconds");
		Check(Has(ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGTutorial.cpp"), "Card(LGCore::Wire::ECard::Fury, Set)"), "the one-time hint shows the first time the meter is full (a saved card)");
	}
	Group = "fire fx";
	{
		namespace SF = SurgeFx;
		// the flame reaches out, shows at once, never covers the screen, ends; the same handful of spheres on every tier
		float FirstSeen = -1.f, MaxAlong = 0.f, MaxR = 0.f, PeakArea = 0.f, LastAlive = 0.f;
		for (float T = 0.f; T < 1.f; T += 0.01f)
			for (int I = 0; I < SF::BlastPuffs; ++I)
			{
				const SF::Puff P = SF::BlastPuff(I, T, 1.f);
				if (!P.bAlive) continue;
				if (P.Intensity > 0.5f && FirstSeen < 0.f) FirstSeen = T;
				MaxAlong = std::fmax(MaxAlong, P.Along);
				MaxR = std::fmax(MaxR, P.RadiusCm);
				LastAlive = T;
			}
		for (float T = 0.f; T < 1.f; T += 0.01f) PeakArea = std::fmax(PeakArea, SF::BlastAreaCm2(T, 1.f));
		Check(FirstSeen >= 0.f && FirstSeen <= 0.02f, "FIRE: the flame is bright in the first frames");
		Check(MaxAlong >= 0.95f, "FIRE: the stream reaches the cone's full reach (" + std::to_string(MaxAlong) + ")");
		Check(MaxR <= SF::MaxRadiusCm && MaxR >= 40.f, "FIRE: puffs are flame-sized, not screen-sized (" + std::to_string(MaxR) + " cm)");
		Check(PeakArea < 3.14159f * 90.f * 90.f * 4.f, "FIRE: the overdraw stays under four of the widest puff (" + std::to_string(PeakArea) + " cm2)");
		Check(LastAlive <= SF::BlastLife + 0.001f && SF::BlastPuffs <= 6, "FIRE: over in " + std::to_string(SF::BlastLife) + " s, at most six spheres (the LowEnd budget)");
		Check(SF::BlastPuff(0, 0.1f, 1.4f).RadiusCm > SF::BlastPuff(0, 0.1f, 1.f).RadiusCm, "FIRE under Fury is bigger");
		// the burn on a target: a flash then flames that last the asked time
		Check(SF::BurnPuff(0, 0.05f, 1.6f, 1.f).bAlive && !SF::BurnPuff(0, 0.3f, 1.6f, 1.f).bAlive && SF::BurnPuff(1, 1.0f, 1.6f, 1.f).bAlive && !SF::BurnPuff(1, 1.7f, 1.6f, 1.f).bAlive, "the burn: a hit flash for 0.2 s, flames for the asked life");
		Check(SF::BurnPuff(1, 0.5f, 1.6f, 1.f).Intensity > 0.5f, "the burn's flame is bright enough to read");
		// a light, not a ball: every puff is bright at its heart and has nothing left at its rim, and none fills the picture
		{
			float Rim = 0.f, Heart = 10.f, Widest = 0.f;
			for (float T = 0.f; T < 0.6f; T += 0.01f)
				for (int I = 0; I < SF::BlastPuffs; ++I) Rim = std::fmax(Rim, SF::GlowAt(SF::BlastPuff(I, T, 1.4f), 0.92f));
			for (float T = 0.f; T < 0.2f; T += 0.01f) { const SF::Puff P = SF::BurnPuff(0, T, 1.6f, 1.f); Rim = std::fmax(Rim, SF::GlowAt(P, 0.92f)); Widest = std::fmax(Widest, P.RadiusCm); }
			for (float T = 0.f; T < 0.1f; T += 0.01f) Heart = std::fmin(Heart, SF::GlowAt(SF::BurnPuff(0, T, 1.6f, 1.f), 0.f));
			Check(Rim < 0.05f, "FIRE: no puff has a rim to see (" + std::to_string(Rim) + " of light at 92 % of its radius)");
			Check(Heart > 1.5f && Widest <= 90.f, "FIRE: the hit flash is bright and no wider than a man (" + std::to_string(Heart) + ", " + std::to_string(Widest) + " cm)");
			Check(SF::LensRadius(90.f, 200.f) <= 50.f && SF::LensRadius(60.f, 600.f) == 60.f, "FIRE: near the lens a puff is smaller, so it never fills the picture");
		}
		// the cause and the wiring: no Niagara, no light in the new effect; SurgeFire throws it; the HUD draws the edge flash; the
		// seal burns with it; LowEnd's Niagara cuts are still in the profile (that is why the Niagara layers alone were not enough)
		const std::string Fx = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGSurgeFX.cpp"), Char = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGCharacter.cpp");
		// (the orbs stay the flame every tier draws, no light; the village's NS_Fire burns along the stream on top, since
		// on snow the additive orbs alone read as a white haze: thinner on LowEnd's Niagara quality 0, never the only flame)
		Check(!Has(Fx, "PointLightComponent") && Has(Fx, "M_Orb") && Has(Fx, "SurgeMakePuff(this, P.Mid)"), "the flame is spheres in M_Orb on every tier, no light");
		Check(Has(Fx, "SurgeFx::GlowFalloff") && Has(Fx, "SurgeFx::GlowGain") && Has(Fx, "SurgeFx::LensRadius("), "the actors paint the puffs by those numbers");
		Check(Has(Fx, "/Game/VFX/NS_Fire.NS_Fire") && Has(Fx, "SurgeFlameAt(GetWorld(), Origin + Dir"), "and the village's own fire burns along the stream and on the target");
		// the briar gate says what opens it the first time it grows back, and the crown ring pulses; on a phone the
		// guard powers' line shows only while the tutorial teaches
		{
			const std::string Hint = LGCore::BellwardSeal::RegrowHint;
			Check(Hint.find("PULL") != std::string::npos && Hint.find("crown ring") != std::string::npos && Hint.find("FIRE") != std::string::npos && Hint.size() < 80, "the regrow hint: PULL the crown ring, then FIRE, in one short line");
			const std::string Pz = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGPuzzle.cpp"), Hud2 = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGHUD.cpp");
			Check(Pz.find("if (E.bFirstRegrow)") != std::string::npos && Pz.find("LGCore::BellwardSeal::RegrowHint") != std::string::npos && Pz.find("HintLeft = LGCore::BellwardSeal::HintSeconds") != std::string::npos, "the first regrow puts up the hint and starts the ring's pulse");
			// (lg.GateHintEarly): the same help from the start of the gate's
			// stage, behind a switch on by default that needs the seal itself on
			{
				Check(Has(Pz, "TAutoConsoleVariable<int32> CVarGateHintEarly(TEXT(\"lg.GateHintEarly\"), 1,"), "lg.GateHintEarly, on by default");
				const size_t Eh = Pz.find("bool ALGBellwardSeal::EarlyHelp()");
				const std::string Early = Eh == std::string::npos ? std::string() : Pz.substr(Eh, Pz.find("\n}\n", Eh) - Eh);
				Check(Has(Early, "return On() && (Cmd >= 0 ? Cmd != 0 : CVarGateHintEarly.GetValueOnGameThread() != 0);") && Has(Early, "PuzzleCmdInt(TEXT(\"devGateHintEarly=\"))"), "early help only with lg.R37Puzzles on; -devGateHintEarly= on the command line too");
				const size_t Ar = Pz.find("void ALGBellwardSeal::Arm()");
				const std::string Arm = Ar == std::string::npos ? std::string() : Pz.substr(Ar, Pz.find("\n}\n", Ar) - Ar);
				const size_t Solved = Arm.find("ForceSolve(false);"), Line = Arm.find("LGCore::BellwardSeal::HowTo");
				Check(Has(Arm, "Core.Arm(Setting, bEarly, LGCore::BellwardSeal::WaysFor(For), bHelp);") && Has(Arm, "const bool bEarly = EarlyHelp();"), "the arm runs the early ladder (its clock from the gate's start)");
				Check(Has(Arm, "bRingPulse = true;") && Line != std::string::npos && Solved != std::string::npos && Solved < Line && Has(Arm, "LGCore::BellwardSeal::HowToSeconds"), "the how-to line and the ring's pulse at the start (not for a gate already open)");
				Check(Has(Arm, "if (!bGuide && !bHowToShown)") && Has(Arm, "bHowToShown = true;"), "the line once per visit (a re-arm after a defeat does not repeat it)");
				const size_t Ta = Pz.find("if (E.bTaut)");
				Check(Ta != std::string::npos && Pz.find("bRingPulse = false;", Ta) < Pz.find("LGAudio::Event(this, TEXT(\"hook_bite\")", Ta), "the pulse ends when the chain first catches the ring");
				Check(Has(Pz, "if (bRingPulse && !IsActive()) bRingPulse = false;") && Has(Pz, "if (HintLeft > 0.f || bRingPulse)"), "the ring pulses while the puzzle is in play, and stops with it");
				// a lit PULL answers: the button, the hint's pulse and the hook judge by one rule, and from near the lens
				// looks up the chain
				const size_t Re = Pz.find("bool ALGBellwardSeal::Reaches(const ALGCharacter* Arin) const"), Us = Pz.find("bool ALGBellwardSeal::TryUse(ALGCharacter* Arin)"), Ue = Pz.find("void ALGBellwardSeal::LetGo()");
				Check(Re != std::string::npos && Has(Pz.substr(Re, 500), "LGCore::TautHold::InReach(") && Has(Pz, "if (Seal) { if (!Seal->Reaches(Arin)) continue; }") && Has(Pz, "const bool bFace = Reaches(A);"), "PULL is offered at the crown exactly where the hook takes it");
				Check(Us != std::string::npos && Ue != std::string::npos && Us < Ue && Has(Pz.substr(Us, Ue - Us), "if (DistM < (bGuide ? LGCore::BellwardSeal::NearRingM : LGCore::BellwardSeal::LookUpM)) Lift(Ring(), LGCore::BellwardSeal::LookUpSeconds);")
					&& LGCore::BellwardSeal::LookUpSeconds > LGCore::TautHold::SettleSeconds + LGCore::ChainFire::RunSeconds, "hooked from near, the lens looks up the chain, longer than the ember needs from the settled hold to the ring");
				// PULL with the thumb still on the stick: both rooted rings ask the hold's own rule, and he stands planted
				{
					const std::string Bk = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGPuzzleBook.cpp"), Lc = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGCharacter.cpp");
					Check(Us != std::string::npos && Us < Ue && Has(Pz.substr(Us, Ue - Us), "Core.Hold.StickAtHook(") && Has(Pz, "const bool bStick = H && Core.Hold.StickLetsGo(") && Has(Bk, "Ring.Hold.StickAtHook(") && Has(Bk, "Ring.Hold.StickLetsGo(")
						&& !Has(Pz, "GetMoveInput().SizeSquared()") && !Has(Bk, "GetMoveInput().SizeSquared()"), "the seal's ring and the hidden rings: the push he ran up with does not tear the chain loose");
					const size_t Hp = Pz.find("H->Plant();"), Lg = Pz.find("the chain comes loose after");
					Check(Hp != std::string::npos && Lg != std::string::npos && Lg < Hp && Has(Bk, "H->Plant();") && Has(Pz, "Arin->Plant();") && Has(Bk, "Arin->Plant();"), "he stands planted while the chain holds");
					const size_t Rn = Pz.find("else if (Core.Hold.IsRunning() && H)");
					Check(Rn != std::string::npos && Hp < Rn && Pz.find("H->Plant();", Hp + 5) == std::string::npos, "and only while it holds: once the ring gives way he runs on, the thumb never lifted");
					Check(Has(Lc, "const bool bPlanted = PlantLeft > 0.f;") && Has(Lc, "PlantLeft = FMath::Max(0.f, PlantLeft - Dt);") && Has(Lc, "(bHardLanding && LandingLeft > 0.f) || bPlanted;")
						&& Has(ReadFile(Ue5 + "/LastGod/Source/LastGod/Public/LGCharacter.h"), "void Plant() { PlantLeft = 0.1f; }"), "a plant runs out by itself a tenth of a second after the last asking");
				}
				// (lg.GateHelp)
				{
					const auto Body = [&Pz](const char* Head) { const size_t A = Pz.find(Head); return A == std::string::npos ? std::string() : Pz.substr(A, Pz.find("\n}\n", A) - A); };
					const std::string Hd = Body("void ALGBellwardSeal::Handle("), Hn = Body("void ALGBellwardSeal::TickHints("), Gd = Body("void ALGBellwardSeal::TickGuide("), Tk = Body("void ALGBellwardSeal::Tick(float Dt)"), Ho = Body("void ALGBellwardSeal::TickHold("),
						Pt = Body("FString ALGBellwardSeal::PromptText()"), El = Body("bool ALGBellwardSeal::Elsewhere("), Go = Body("bool ALGBellwardSeal::Goal("), Sh = Body("void ALGBellwardSeal::SetHighlight(");
					Check(Has(Pz, "CVarGateHelp(TEXT(\"lg.GateHelp\"), 1,") && Has(Pz, "CVarGateGoal(TEXT(\"lg.GateGoal\"), 1,"), "lg.GateHelp and lg.GateGoal on by default");
					Check(Has(Arm, "bHelp ? LGHelp::For(this) : LGCore::Help::EFor::None") && Has(Arm, "bGuide = For != LGCore::Help::EFor::None;"), "the help by the player's difficulty; Godslayer is not guided");
					Check(Has(Hd, "if (E.bClosed && Core.bKeepsFire)") && Has(Hd, "A->ResetFireCooldown();"), "FIRE is ready again when the thorns have grown back");
					Check(Has(Ho, "(!Core.bFireWaits && (bStick || bMoved || bRolled))"), "while his early FIRE waits neither the stick nor DODGE lets the chain go");
					Check(Has(Hn, "if (Elsewhere(A)) {}") && Has(Hn, "Want = TEXT(\"IA_Surge\");") && Has(Hn, "Want = TEXT(\"IA_Pull\");"), "the due button glows, never in Mahadev's court");
					Check(Has(El, "A->IsSheathed()") && Has(El, "M->MandirOffers()") && Has(El, "Plan::SthanCourt.Has("), "the court is the court's own: no prompt, no light, no clock of the gate there");
					Check(Has(Pt, "!Elsewhere(A)") && Has(Go, "Elsewhere(Arin)") && Has(Tk, "const bool bAtGate = bPlay && !Elsewhere(A)"), "nor its goal");
					Check(Has(Gd, "if (bPressed && bAtGate && Core.PressDue()) Handle(Core.OnPress());"), "the gate gives up to a new press only");
					Check(Has(Gd, "bFree && LineLeft <= 0.f && SpeechLeft <= 0.f"), "a spoken hint waits for the line on the screen");
					Check(Has(Gd, "SpeechDue > 0 && bPlay && bAtGate &&"), "and is spoken at the gate only, never in Mahadev's court");
					// Arin's words about the ring come with the ring, once; an order that came up under them is not lost
					{
						const size_t Look = Gd.find("bRingShown = Lift(Ring(), LGCore::BellwardSeal::RingLookSeconds);"), Due = Gd.find("if (!bRingSaid && SpeechDue == 0) SpeechDue = 2;"), Spoken = Gd.find("if (SpeechDue > 0 && bPlay");
						Check(Look != std::string::npos && Due != std::string::npos && Look < Due && Due < Spoken, "he says that his hands do not reach the ring as it comes into the picture, in the same frame");
						Check(Has(Gd, "bRingSaid = true;") && Has(Hd, "SpeechDue = L == 2 && bRingSaid ? SpeechDue : L;") && Has(Arm, "bRingSaid = bFireDue = bPullDue = false;"), "once: the second hint does not say it again, a new start of the gate does");
						Check(Has(Hd, "else if (bGuide) bFireDue = true;") && Has(Hd, "else if (bGuide) bPullDue = true;"), "PULL or FIRE while he speaks: the order waits");
						Check(Has(Gd, "if ((bFireDue || bPullDue) && bPlay && SpeechLeft <= 0.f)") && Has(Gd, "Core.Hold.IsTaut() && bFireDue && !Core.bFireWaits") && Has(Gd, "bFree && bPullDue"), "and is given when he has done, only while it still holds");
					}
					Check(Has(Tk, "Core.Way = LGCore::BellwardSeal::WaysFor(ForNow);") && Has(Tk, "Core.bKeepsFire ? LGHelp::For(this)"), "a difficulty changed in the pause menu counts at once");
					Check(Has(Hd, "LiftLeft = FMath::Min(LiftLeft, LGCore::BellwardSeal::ClimbLookSeconds);") && Has(Hd, "if (E.bEarly && bGuide) Say(nullptr, 0.f);"), "the look at the ring is over before the bell falls, and an early FIRE takes its line away");
					Check(Has(Hd, "if (bGuide) Say(nullptr, 0.f);") && Has(Hd, "Say(UTF8_TO_TCHAR(LGCore::BellwardSeal::NowFire)") && !Has(Hd, "Toast(UTF8_TO_TCHAR(LGCore::BellwardSeal::NowFire)") && Has(Body("void ALGBellwardSeal::Say("), "Prog->Toasts.RemoveAll("), "one order at a time on the screen, and none once the fire runs");
					Check(Has(Sh, "if (!Action.IsNone() || T->GetHighlight() == HighlightNow)"), "it puts out only its own light");
					for (const char* K : { "gate_near", "gate_fire", "gate_pull", "gate_held", "gate_early", "gate_help_fire", "gate_help_chain", "gate_help_press", "gate_ring" })
						Check(Has(Pz, std::string("Moment(TEXT(\"") + K + "\"))") && std::string(K).size() <= 24, std::string("the moment ") + K);
					Check(Has(Body("void ALGBellwardSeal::Moment("), "LGEventsRuntime::MomentReached(1, Key);") && !Has(Pz, "StageReached("), "sent as moments: the player's place stays what it was");
					Check(Has(ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGTutorial.cpp"), "if (bUsePrompt) Card(LGCore::Wire::ECard::Use, Set);"), "the USE card only at a prompt whose button is USE");
					Check(Has(ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGTutorial.cpp"), "Seal && (Seal->IsDone() || !Seal->IsFree())) return;"), "no one-time card while the chain hangs or the gate burns open");
				}
				const std::string PzH = ReadFile(Ue5 + "/LastGod/Source/LastGod/Public/LGPuzzle.h");
				Check(Has(PzH, "static bool EarlyHelp();") && Has(PzH, "bool IsRingPulsing() const { return bRingPulse; }"), "the seal says whether the ring pulses");
				Check(Has(ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGTouch.cpp"), "bellward hint=%.1f flare=%.2f pulse=%d"), "the touch QA's bellward line reads the pulse too (hint and flare as the e2e gate reads them)");
				const std::string Gm = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGGameMode.cpp");
				const size_t Gc = Gm.find("case ELGStage::Gate:", Gm.find("void ALGGameMode::BeginStage(ELGStage NewStage)"));
				const std::string GateCase = Gc == std::string::npos ? std::string() : Gm.substr(Gc, Gm.find("break;", Gc) - Gc);
				Check(Has(GateCase, "if (ALGBellwardSeal::EarlyHelp())") && Has(GateCase, "Checkpoint = ELGStage::Gate;") && Has(GateCase, "SaveChapterOne(ELGStage::Gate);"), "the gate's stage saves a checkpoint (behind the switch): a quit at the seal comes back to it");
				Check(Has(GateCase, "if (bLoadingCheckpoint) PlaceAtCheckpoint(ELGStage::Gate);"), "opened from it, Arin stands before the seal");
			}
			Check(Hud2.find("Arin->HasFire() && (!LGTouch::IsOn() || (Tut && Tut->IsTeaching()))") != std::string::npos, "the guard powers' line: off on a phone outside the tutorial");
			const std::string Book = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGPuzzleBook.cpp"), Tq = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGTouch.cpp");
			Check(Has(Book, "const float PostCm = static_cast<float>(CradleUp) * 100.f;") && Has(Book, "Part(Cyl, Iron, CradleAt - FVector(0, 0, 30.f + PostCm * 0.5f)"), "the relay stair's iron dish stands on a post");
			Check(Has(Pz, "bOwn && FVector::Dist2D(At, Arin->GetActorLocation()) < 250.f") && Has(Pz, "if (!bClose && !InFront("), "a puzzle piece within 2.5 m takes PULL facing any way");
			Check(Has(Book, "OutAt = Arin ? TrunkPointNear(Arin->GetActorLocation())"), "the trunk's PULL target is its nearest point along its length");
			Check(Has(Tq, "TEXT(\"goto3\")") && Has(Tq, "TEXT(\"knots_on\")") && Has(Tq, "TEXT(\"knots_face\")"), "the touch bot's seal3 commands exist");
			// (spawn stalls: UE 5.8 drops precached PSOs on Mali; the Vulkan RHI turns the PSO file cache off while
			// precaching is on): the file cache stays on for Android, so the recorded and bundled cache is precompiled at startup
			Check(Has(ReadFile(Ue5 + "/LastGod/Config/Android/AndroidEngine.ini"), "\nr.Vulkan.EnablePSOFileCacheWhenPrecachingActive=1"), "Android keeps the PSO file cache on beside precaching (the bundled PSO cache is precompiled)");
			Check(Has(ReadFile(Ue5 + "/LastGod/Config/Android/AndroidEngine.ini"), "\nr.pso.evictiontime=600\n"), "1.0.42: Android keeps an unused PSO ten minutes, not the engine's 60 s (the foe bodies warmed under the loading gate were evicted before a raid 83-106 s later: 777-842 ms first-sight stalls)");
			Check(Has(ReadFile(Ue5 + "/LastGod/Config/DefaultDeviceProfiles.ini"), "[Android DeviceProfile]\n+CVars=t.MaxFPS=30\n") && Has(ReadFile(Ue5 + "/LastGod/Config/DefaultDeviceProfiles.ini"), "\n+CVars=r.Vulkan.EnablePSOFileCacheWhenPrecachingActive=1\n"), "1.0.42: the file cache switch is set by the Android device profile, early enough for the Vulkan RHI");
			// (1.0.38's FIRE soft aim turned Arin from the bared heart to the guarded wall beside it)
			Check(Has(Pz, "Ws && Ws->IsGuarded()) continue;") && Has(Book, "bool ALGThreeKnots::BurnPoint(") && Has(Book, "OutAt = HeartAt(); return true;"), "FIRE's soft aim skips a guarded wall and finds the Three Knots' heart");
		}
		Check(Has(Char, "ALGSurgeBlast::Spawn(") && Has(Char, "Prog->Flash[3] = 1.f") && Has(Char, "ALGBurnFlame::Spawn(GetWorld(), E->GetActorLocation()"), "SurgeFire throws the flame, flashes the edge, burns the foe it hits");
		Check(Has(ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGHUD.cpp"), "TickEdgeFlash(Prog)") && Has(ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGPuzzle.cpp"), "ALGBurnFlame::Spawn(GetWorld(), C->GetComponentLocation()"), "the HUD draws the edge flash; the briar wall burns with flames");
		const std::string Prof = ReadFile(Ue5 + "/LastGod/Config/DefaultDeviceProfiles.ini");
		Check(Has(Prof, "+CVars=r.EmitterSpawnRateScale=0.35") && Has(Prof, "+CVars=fx.Niagara.QualityLevel=0"), "(the cause: LowEnd runs Niagara at quality 0 and a third of the spawn rate; FIRE had no effect of its own at all)");
		const std::string Rig = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGCharacter.cpp");
		Check(Rig.find("LGAnim::Play(this, TEXT(\"cast\"), 0.65f);") < Rig.find("ALGSurgeBlast::Spawn("), "the flame comes with the cast clip");
	}

	// ---- the toasts stand under a line spoken at the top of a phone's screen ----
	{
		using namespace LGCore;
		Check(ToastY(true, 0, 0.f) == 176.f && ToastY(true, 1, 0.f) == 232.f && ToastY(true, 2, 0.f) == 288.f, "toasts on a phone with no line at the top: their rows as before (176, 232, 288)");
		Check(ToastY(false, 0, 0.f) == 150.f && ToastY(false, 2, 0.f) == 230.f && ToastY(false, 0, 120.f) == 150.f, "toasts on a desktop: their rows as before, whatever the line (it stands at the bottom there)");
		// one line of 24 pt text is 30-40 units tall: one line leaves the toasts where they were
		Check(ToastY(true, 0, 34.f) == 176.f && ToastY(true, 0, 40.f) == 176.f, "a one-line subtitle leaves the toasts on their rows");
		bool bClear = true, bNeverHigher = true, bSteps = true;
		for (float H = 0.f; H <= 400.f; H += 1.f)
		{
			const float LinePlateBottom = SubtitleTopY + H + PlateMarginY, ToastPlateTop = ToastY(true, 0, H) - PlateMarginY;
			if (H > 0.f && ToastPlateTop < LinePlateBottom + ToastGapUnderLine - 0.01f) bClear = false;
			if (ToastY(true, 0, H) < ToastYPhone) bNeverHigher = false;
			if (ToastY(true, 1, H) - ToastY(true, 0, H) != ToastStepPhone || ToastY(true, 2, H) - ToastY(true, 1, H) != ToastStepPhone) bSteps = false;
		}
		Check(bClear, "the first toast's plate starts at least 8 units under the line's plate, for a line of any height");
		Check(bNeverHigher && bSteps, "the toasts never stand higher than their usual rows and keep their 56-unit steps");
		Check(ToastY(true, 0, 111.f) > 84.f + 111.f + 16.f, "a three-line subtitle (about 111 units, the lantern line's start) no longer reaches the first toast");
		const std::string Hud = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGHUD.cpp");
		Check(Has(Hud, "FVector2D(0.f, LGCore::ToastY(LGTouch::IsOn(), I, 0.f))") && Has(Hud, "const FVector2D Want(0.f, LGCore::ToastY(LGTouch::IsOn(), I, LineH));")
			&& Has(Hud, "const bool bTopLine = Cine <= 0.5f && LGTouch::IsOn() && Subtitle->GetVisibility() != ESlateVisibility::Collapsed;")
			&& Has(Hud, "SS->SetPosition(FVector2D(0.f, bTop ? LineTopNow :") && Has(Hud, "float LineTopNow = LGCore::PlayWords::LineTop;"), "the HUD places the toasts by ToastY, under the top line's measured height (the line under the foe's bars, lower under a long task: pages-8)");
	}

	// ---- a toast never ends on a bare key name (a phone showed "His hourglass glows: E") ----
	{
		// LGTouch::Words turns "(E)" and a trailing "· E" into the phone's button; ": E" passed through as it was
		const std::string Foes = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGFoes.cpp"), Touch = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGTouch.cpp");
		// (the rules moved to LGCore::PhoneWords, which LGTouch::Words calls; checked on the words themselves)
		const std::string Phone = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGCore/LGPhone.cpp");
		Check(Has(Touch, "return UTF8_TO_TCHAR(LGCore::LayoutWords(LGCore::PhoneWords(TCHAR_TO_UTF8(*In), TCHAR_TO_UTF8(*GTouchPullWord)), IsSimple()).c_str());") && Has(Phone, "if (EndsWith(Out, KE)) Out = Out.substr(0, Out.size() - 1) + E;")
			&& LGCore::PhoneWords("His hourglass glows: Tether Pull \xC2\xB7 E") == "His hourglass glows: Tether Pull \xC2\xB7 PULL", "LGTouch::Words rewrites a trailing \xC2\xB7 E");
		int Bare = 0;
		for (const char* File : { "LGFoes.cpp", "LGEnemy.cpp", "LGChapter.cpp", "LGGameMode.cpp", "LGHammerRuntime.cpp", "LGHammerV3Runtime.cpp", "LGPuzzle.cpp", "LGPuzzleBook.cpp", "LGComboComponent.cpp", "LGCharacter.cpp", "LGTetherComponent.cpp" })
		{
			const std::string Text = ReadFile(Ue5 + std::string("/LastGod/Source/LastGod/Private/") + File);
			for (const char* Key : { ": E\")", ": F\")", ": Q\")", " E\")", " F\")", " Q\")" })
				for (size_t At = Text.find(Key); At != std::string::npos; At = Text.find(Key, At + 1))
				{
					// (the rewritten forms: "· E" and "· F" at the end of a line)
					const bool bDot = At >= 2 && Key[0] == ' ' && static_cast<unsigned char>(Text[At - 2]) == 0xC2 && static_cast<unsigned char>(Text[At - 1]) == 0xB7;
					if (!bDot) { ++Bare; std::printf("  bare key in %s: ...%s\n", File, Text.substr(At > 30 ? At - 30 : 0, 36).c_str()); }
				}
		}
		Check(Bare == 0, "no player line in the fight, chapter or puzzle code ends on a bare E, F or Q");
	}

	// ---- a desktop line names the key that is bound (the practice said "Press L": L rolls) ----
	{
		const std::string Char = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGCharacter.cpp");
		const std::string Tut = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGTutorial.cpp"), Menu = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGMenu.cpp");
		const std::string Hud = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGHUD.cpp"), Names = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGKeyNames.cpp");
		// the defaults are ALGCharacter::BuildInput's first keyboard key and its pad button
		struct Bind { const char* Action; const char* Key; const char* PadKey; };
		const Bind Binds[] = {
			{ "IA_Light", "EKeys::J", "EKeys::Gamepad_FaceButton_Left" }, { "IA_Heavy", "EKeys::K", "EKeys::Gamepad_FaceButton_Top" }, { "IA_Roll", "EKeys::L", "EKeys::Gamepad_FaceButton_Right" },
			{ "IA_Pull", "EKeys::E", "EKeys::Gamepad_RightTriggerAxis" }, { "IA_Guard", "EKeys::Q", "EKeys::Gamepad_LeftTriggerAxis" }, { "IA_Surge", "EKeys::F", "EKeys::Gamepad_RightShoulder" },
			{ "IA_Fury", "EKeys::R", "EKeys::Gamepad_DPad_Up" }, { "IA_Lock", "EKeys::Tab", "EKeys::Gamepad_RightThumbstick" } };
		for (const Bind& B : Binds)
		{
			const std::string Row = std::string("{ TEXT(\"") + B.Action + "\"), { " + B.Key + ", ";
			const size_t At = Char.find(Row);
			Check(At != std::string::npos && Char.substr(At, Char.find('\n', At) - At).find(B.PadKey) != std::string::npos, std::string("keys: ") + B.Action + " is bound as the names assume (" + B.Key + ", " + B.PadKey + ")");
			Check(DefaultKey(B.Action) == std::string(B.Key).substr(7), std::string("keys: ") + B.Action + "'s name is its default key");
			Check(!PadButton(B.Action).empty(), std::string("keys: ") + B.Action + " has a pad button's name");
		}
		Check(Has(Char, "{ TEXT(\"IA_Jump\"), { EKeys::SpaceBar, EKeys::Gamepad_FaceButton_Bottom } }") && DefaultKey("IA_Jump") == "Space" && PadButton("IA_Jump") == "A", "keys: jump is Space / A");
		Check(DefaultKey("IA_Light") == "J" && DefaultKey("IA_Heavy") == "K" && DefaultKey("IA_Roll") == "L" && DefaultKey("IA_Nothing").empty(), "keys: light is J, heavy is K, L is the roll");
		const KeyNames Def;
		const std::string Combo = PracticeLine(EPractice::Combo, EInput::Keys, Def), Pull = PracticeLine(EPractice::Pull, EInput::Keys, Def), Dodge = PracticeLine(EPractice::DodgeNow, EInput::Keys, Def);
		Check(Has(Combo, "Press J (or left mouse) three times") && !Has(Combo, "Press L"), "practice 1/3 on a keyboard: J, never L");
		Check(Has(Pull, "press E:") && Has(Dodge, "Shift (or L)"), "practice 2/3 and the dodge name E and Shift / L");
		Check(Has(PracticeLine(EPractice::Combo, EInput::Touch, Def), "Tap LIGHT three times") && Has(PracticeLine(EPractice::Pull, EInput::Touch, Def), "tap PULL") && PracticeLine(EPractice::DodgeNow, EInput::Touch, Def) == "Now! Tap DODGE", "practice on a phone: its buttons, as before");
		const std::string PadCombo = PracticeLine(EPractice::Combo, EInput::Gamepad, PadNames());
		Check(Has(PadCombo, "Press X three times") && !Has(PadCombo, "mouse") && Has(PracticeLine(EPractice::Pull, EInput::Gamepad, PadNames()), "press RT") && Has(PracticeLine(EPractice::DodgeNow, EInput::Gamepad, PadNames()), "Press B to dodge"), "practice on a pad: X, RT, B");
		KeyNames Re; Re.Light = "U";
		Check(Has(PracticeLine(EPractice::Combo, EInput::Keys, Re), "Press U three times") && !Has(PracticeLine(EPractice::Combo, EInput::Keys, Re), "left mouse"), "a rebound light key is the one named");
		const std::string Page = ControlsPageKeys(Def);
		Check(Has(Page, "J / left mouse  light") && Has(Page, "K / right mouse  heavy") && Has(Page, "L  roll") && Has(Page, "(with J / K / F: the ember powers)") && !Has(Page, "L / left mouse") && !Has(Page, "H / right mouse"), "the Controls page names J, K and L for what they do");
		Check(Has(Page, "In the move list L is a light blow (J) and H a heavy blow (K)"), "the Controls page says what the move list's L and H are");
		Check(ControlsPage(false, false) == Page && ControlsPage(false, true) == Page, "the desktop page is the keys page");
		Check(Has(ControlsPageKeys(Re), "U / left mouse  light") && Has(ControlsPageKeys(Re), "light blow (U)"), "the Controls page follows a rebound key");
		Check(StoneKeysLine(EInput::Keys, Def) == "W / S choose   J buy   E leave" && Has(StoneKeysLine(EInput::Gamepad, PadNames()), "X buy   RT leave"), "the Burned Stone names the buy key (light: J), not L");
		Check(Has(Char, "else if (A == TEXT(\"IA_Light\") || A == TEXT(\"IA_Jump\")) Hud->MenuBuy();"), "the Burned Stone buys on light, as its line says");
		// wiring: no desktop line is typed by hand any more
		Check(!Has(Tut, "Press L") && !Has(Tut, "L-roll") && Has(Tut, "LGCore::Wire::PracticeLine(P, In, Keys)") && Has(Tut, "LGKeyNames::Now(this)"), "wiring: the practice takes its line and keys from the rules");
		Check(!Has(Menu, "L / left mouse") && Has(Menu, "LGCore::Wire::ControlsPageKeys(LGKeyNames::Now(this))"), "wiring: the Controls page");
		Check(PowerKey(0, Def) == "Q+J" && PowerKey(1, Def) == "Q+K" && PowerKey(2, Def) == "Q+F" && PowerKey(0, PadNames()) == PadNames().Guard + "+" + PadNames().Light, "the HUD's ember powers name the bound keys");
		Check(!Has(Hud, "Q+L") && !Has(Hud, "Q+H") && Has(Hud, "LGCore::Wire::PowerKey(I, Names)"), "wiring: the HUD's power line reads the bound keys, not L / H");
		Check(!Has(Hud, "L buy") && !Has(Hud, "Q held + L / H / F") && Has(Hud, "LGCore::Wire::StoneKeysLine(LGKeyNames::Input(), LGKeyNames::Now(this))"), "wiring: the Burned Stone's line and the move list's footer");
		Check(Has(Names, "Set->Keys.Find(FName(Action))") && Has(Names, "IsGamepadAttached()") && Has(Names, "LGCore::Wire::PadNames()"), "wiring: the names follow Settings > Key Bindings and a plugged-in pad");
		for (const std::string& T : Guides::AllTips(false)) Check(!Has(T, "Press L ") && !Has(T, "Hold L ") && !Has(T, "H (right mouse)"), "a desktop loading tip names J / K for the blows: " + T);
		// the desktop menu's small print (LGCore::Guides::MenuSmallPt)
		Check(Guides::MenuSmallPt >= 14 && Guides::MenuBodyPt(false) == Guides::MenuSmallPt && Guides::MenuBodyPt(true) == 11, "the desktop menu's notes and key hints are 14 pt (the dense pages keep 11)");
		Check(Has(Menu, "TEXT(\"MenuHint\"), LGCore::Guides::MenuSmallPt + Small") && Has(Menu, "LGCore::Guides::MenuBodyPt(Page == ELGMenuPage::MoveList || Page == ELGMenuPage::Licences)") && Has(Menu, ": LGCore::Guides::MenuSideWrap);"), "wiring: the menu draws them at that size, the side notes wrapped inside the screen");
	}

	std::printf("wire: %d checks, %d failed\n", Checks, Failures);
	return Failures ? 1 : 0;
}
