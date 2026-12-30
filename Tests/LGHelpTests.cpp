// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the quiet help after a defeat (LGCore/LGHelp), the DODGE kept while Arin reels, the DODGE asked for, and the
// places in the game that call them. Run by Tests/run-tests.sh: help-tests <ue5>.
#include "LGCore/LGControls.h"
#include "LGCore/LGEvents.h"
#include "LGCore/LGHelp.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

static int GChecks = 0, GFailed = 0;
static void Check(bool bOk, const std::string& What)
{
	++GChecks;
	if (!bOk) { ++GFailed; std::printf("FAIL: %s\n", What.c_str()); }
}
static std::string Read(const std::string& P) { std::ifstream F(P); std::stringstream S; S << F.rdbuf(); return S.str(); }
static bool Has(const std::string& Hay, const std::string& Needle) { return Hay.find(Needle) != std::string::npos; }
static bool Near(float A, float B) { return std::fabs(A - B) < 1e-4f; }
// the text of one function, from its head to the closing brace at the line's start
static std::string Body(const std::string& Src, const std::string& Head)
{
	const size_t At = Src.find(Head);
	if (At == std::string::npos) return std::string();
	const size_t End = Src.find("\n}\n", At);
	return Src.substr(At, End == std::string::npos ? std::string::npos : End - At);
}

namespace H = LGCore::Help;
using M = LGCore::Difficulty::EMode;
using LGCore::Help::EFor;
using LGCore::Help::EKind;

// Arin as ALGCharacter plays it: DODGE pressed so many seconds before the end of his reeling, his ticks after it at so many
// pictures a second (each tick takes at most 0.05 s off the reeling, whatever the picture took). The seconds from the press to
// the roll, -1 when he never rolls. Grab: a grab takes him so many seconds after the press
static double PressToRoll(float Before, double Frame, EFor F, double GrabAt = -1.0, double OldPress = H::Nothing, bool bPress = true)
{
	double Now = 100.0, Pending = OldPress > H::Nothing ? Now - OldPress : H::Nothing;
	float Stagger = Before;
	bool bHeld = false;
	const auto Dodge = [&](bool bServing)
	{
		if (Stagger > 0.f) { Pending = H::KeptAt(Pending, Now, Stagger, bServing, H::KeepDodge(Stagger, bHeld, F)); return false; }
		return true;
	};
	const double T0 = Now;
	if (bPress && Dodge(false)) return 0.0;
	while (Now < T0 + 3.0)
	{
		Now += Frame;
		if (GrabAt >= 0.0 && Now - T0 >= GrabAt) bHeld = Now - T0 < GrabAt + 1.0;
		Stagger = std::max(0.f, Stagger - static_cast<float>(std::min(Frame, 0.05)));
		if (bHeld) Stagger = std::max(Stagger, 0.1f);
		if (Now - Pending <= 0.2 && Dodge(true)) return Now - T0;
	}
	return -1.0;
}

int main(int Argc, char** Argv)
{
	const std::string Ue5 = Argc > 1 ? Argv[1] : ".";

	// ---- who gets it, and when
	Check(H::For(M::Story, false) == EFor::Full && H::For(M::Story, true) == EFor::Full, "Story: early, chosen or not");
	Check(H::For(M::Warrior, false) == EFor::Full && H::For(M::Warrior, true) == EFor::Late, "Warrior: early for him who never chose, later for him who did");
	Check(H::For(M::Godslayer, false) == EFor::None && H::For(M::Godslayer, true) == EFor::None, "Godslayer: never");
	{
		const int Full[] = { 0, 1, 2, 2, 2 }, Late[] = { 0, 0, 1, 2, 2 };
		for (int D = 0; D < 5; ++D)
		{
			Check(H::Level(EFor::Full, D) == Full[D], "level, Story or never chose, after " + std::to_string(D));
			Check(H::Level(EFor::Late, D) == Late[D], "level, Warrior chosen, after " + std::to_string(D));
			Check(H::LastBreath(EKind::Boss, EFor::Full, D), "last breath at a boss: from the first try, after " + std::to_string(D));
			Check(H::LastBreath(EKind::Boss, EFor::Late, D) == (D >= 1), "last breath at a boss, Warrior chosen: from the first defeat, after " + std::to_string(D));
			for (const EFor F : { EFor::Full, EFor::Late }) Check(H::LastBreath(EKind::Group, F, D) == (H::Level(F, D) >= 2), "last breath in a group: at the second step only");
		}
		Check(H::Level(EFor::Full, -3) == 0 && H::Level(EFor::Late, 1000) == 2, "level: never outside 0 to 2");
	}

	// ---- part 12: turns for a group that has none, seconds for a fight against a clock
	Check(!H::TurnsAfter(EKind::Group, EFor::Full, 0) && H::TurnsAfter(EKind::Group, EFor::Full, 1) && !H::TurnsAfter(EKind::Group, EFor::Late, 1) && H::TurnsAfter(EKind::Group, EFor::Late, 2) && !H::TurnsAfter(EKind::Boss, EFor::Full, 3) && !H::TurnsAfter(EKind::Group, EFor::None, 9), "the first try as it was made; after a lost one they take turns");
	{
		const H::FPace P = H::Pace(H::FPace(), EFor::Full, 1);
		Check(P.Strikers == 1 && P.Gap > 1.2f, "and then one at a time");
	}
	Check(H::LimitMore(EKind::Group, EFor::Full, 0) == 0.f && H::LimitMore(EKind::Group, EFor::Full, 1) == 10.f && H::LimitMore(EKind::Group, EFor::Full, 5) == 20.f && H::LimitMore(EKind::Group, EFor::None, 5) == 0.f && H::LimitMore(EKind::None, EFor::Full, 5) == 0.f, "forty seconds, then fifty, then sixty");

	// ---- the blows. His health 200 of 200: far from the last third
	const auto Blow = [](EKind K, EFor F, int D, float A, float Hp = 200.f) { return H::Blow(K, F, D, A, Hp, 200.f); };
	Check(Near(Blow(EKind::Boss, EFor::Full, 0, 30.f), 30.f) && Near(Blow(EKind::Boss, EFor::Full, 1, 30.f), 24.f) && Near(Blow(EKind::Boss, EFor::Full, 2, 30.f), 18.f) && Near(Blow(EKind::Boss, EFor::Full, 9, 30.f), 18.f), "a boss's blow of 30: 30, 24, 18, and no less");
	Check(Near(Blow(EKind::Boss, EFor::Late, 0, 30.f), 30.f) && Near(Blow(EKind::Boss, EFor::Late, 1, 30.f), 30.f) && Near(Blow(EKind::Boss, EFor::Late, 2, 30.f), 24.f) && Near(Blow(EKind::Boss, EFor::Late, 3, 30.f), 18.f), "the same on Warrior chosen, one defeat later");
	Check(Near(Blow(EKind::Boss, EFor::Full, 0, 30.f, 60.f), 18.f) && Near(Blow(EKind::Boss, EFor::Full, 1, 30.f, 60.f), 14.f) && Near(Blow(EKind::Boss, EFor::Full, 2, 30.f, 60.f), 11.f), "in the last third of his health: 18, 14, 11");
	Check(Near(Blow(EKind::Boss, EFor::Late, 0, 30.f, 60.f), 30.f) && Near(Blow(EKind::Boss, EFor::Late, 1, 30.f, 60.f), 18.f), "the same on Warrior chosen: whole at the first try, softer after the first defeat");
	Check(Near(Blow(EKind::Boss, EFor::Full, 0, 30.f, 70.f), 22.f), "a blow across the line: the 10 above it count in full, the 20 below it as 12");
	Check(Near(Blow(EKind::Group, EFor::Full, 0, 30.f, 50.f), 30.f) && Near(Blow(EKind::Group, EFor::Full, 1, 30.f, 50.f), 30.f), "a group: the first step leaves the blows alone");
	Check(Near(Blow(EKind::Group, EFor::Full, 2, 30.f), 24.f) && Near(Blow(EKind::Group, EFor::Full, 2, 30.f, 50.f), 14.f) && Near(Blow(EKind::Group, EFor::Late, 2, 30.f, 50.f), 30.f) && Near(Blow(EKind::Group, EFor::Late, 3, 30.f, 50.f), 14.f), "a group: the second step softens them, the last third too");
	{
		bool bNever = true, bOne = true, bWhole = true, bGod = true, bNone = true, bFalls = true;
		for (const EKind K : { EKind::None, EKind::Boss, EKind::Group })
			for (const EFor F : { EFor::Full, EFor::Late, EFor::None })
				for (float A = 0.f; A <= 90.f; A += 0.7f)
					for (float Hp = 1.f; Hp <= 200.f; Hp += 7.3f)
					{
						float Last = A;
						for (int D = 0; D < 6; ++D)
						{
							const float B = H::Blow(K, F, D, A, Hp, 200.f);
							bNever = bNever && B <= A && B <= Last;
							Last = B;
							bOne = bOne && (A < 1.f ? B == A : B >= 1.f);
							bWhole = bWhole && (B == A || std::fabs(B - std::round(B)) < 1e-4f);
							if (F == EFor::None) bGod = bGod && B == A;
							if (K == EKind::None) bNone = bNone && B == A;
							// (a blow above the line on a first try is not even rounded)
							if (D == 0 && Hp - A >= 60.f) bFalls = bFalls && B == A;
						}
					}
		Check(bNever, "no blow is ever larger than it came, nor larger after one more defeat");
		Check(bOne, "a blow of 1 or more stays 1 or more");
		Check(bWhole, "a softened blow is a whole number");
		Check(bGod, "Godslayer: every blow as it came, whatever the count");
		Check(bNone, "a fight that does not ask: every blow as it came");
		Check(bFalls, "the first try, far from the last third: every blow as it came");
	}

	// ---- the turns of a group
	{
		const auto P = [](int S, float G, EFor F, int D) { return H::Pace({ S, G }, F, D); };
		Check(P(2, 1.f, EFor::Full, 0).Strikers == 2 && Near(P(2, 1.f, EFor::Full, 0).Gap, 1.f), "turns: the fight's own at first");
		for (int D = 1; D < 4; ++D) Check(P(2, 1.f, EFor::Full, D).Strikers == 1 && Near(P(2, 1.f, EFor::Full, D).Gap, 1.3f), "turns: one fewer and 0.3 s more, and no less at the second step");
		Check(P(1, 0.9f, EFor::Full, 2).Strikers == 1 && P(3, 1.f, EFor::Full, 1).Strikers == 2, "turns: somebody always strikes");
		Check(P(0, 1.f, EFor::Full, 1).Strikers == 0, "turns: a fight without turns stays one");
		Check(P(2, 1.f, EFor::Late, 1).Strikers == 2 && P(2, 1.f, EFor::Late, 2).Strikers == 1, "turns: Warrior chosen, from the second defeat");
		bool bGod = true;
		for (int D = 0; D < 30; ++D) bGod = bGod && P(2, 1.f, EFor::None, D).Strikers == 2 && P(2, 1.f, EFor::None, D).Gap == 1.f;
		Check(bGod, "turns: Godslayer's own, whatever the count");
	}

	// ---- the count by place
	{
		H::Counts C;
		Check(C.At("1:Boss") == 0, "count: nothing at first");
		Check(C.Fell("1:Boss") == 1 && C.Fell("1:Boss") == 2 && C.Fell("2:ambush") == 1 && C.At("1:Boss") == 2, "count: two places do not mix");
		Check(C.Fell("2:ambush+") == 1 && C.At("2:ambush") == 1, "count: a beat's second half is its own place");
		Check(C.At("1:boss") == 2 && C.At("1:BOSS") == 2, "count: big or small letters are the same place (a packaged game may spell otherwise)");
		C.Won("1:boss");
		Check(C.At("1:Boss") == 0 && C.At("2:ambush") == 1 && C.Fell("1:Boss") == 1, "count: a win forgets its place and no other");
		C.Won("never:seen");
		C.Clear();
		Check(C.At("1:Boss") == 0 && C.At("2:ambush") == 0 && C.At("2:ambush+") == 0, "count: a New Game forgets all");
	}
	Check(H::KindOf("boss") == EKind::Boss && H::KindOf("group") == EKind::Group && H::KindOf("Group") == EKind::Group && H::KindOf("") == EKind::None && H::KindOf("all") == EKind::None, "a beat's word");

	// ---- the event's key
	Check(H::EventKey("1:Boss", 1) == "boss_help1" && H::EventKey("1:Boss", 2) == "boss_help2" && H::EventKey("2:ambush", 1) == "ambush_help1" && H::EventKey("2:ambush+", 1) == "ambush_b_help1", "event: the keys of the plan");
	Check(H::EventKey("1:Boss", 0).empty() && H::EventKey("", 1).empty() && H::EventKey("2:", 1).empty(), "event: none without a step or a place");
	for (const char* P : { "1:Boss", "2:ambush+", "11:a_very_long_name_of_a_beat+", "11:a_very_long_name_of_a_beat" })
		for (int L = 1; L <= 2; ++L)
		{
			const std::string K = H::EventKey(P, L);
			Check(K.size() <= 24 && LGCore::Events::StageKey(K) == K && Has(K, "_help" + std::to_string(L)), "event: '" + K + "' goes out as it is");
		}

	// ---- DODGE pressed while he reels
	for (const double Frame : { 1.0 / 120.0, 1.0 / 60.0, 1.0 / 30.0, 1.0 / 20.0, 1.0 / 12.0 })
		for (const float Before : { 0.43f, 0.40f, 0.20f, 0.05f })
			for (const EFor F : { EFor::Full, EFor::Late })
			{
				const double R = PressToRoll(Before, Frame, F);
				Check(R >= Before - 0.001 && (Frame > 0.05 || R <= Before + 2.0 * Frame + 0.001), "DODGE " + std::to_string(Before) + " s before the end of a blow's reeling rolls as it ends, at " + std::to_string(1.0 / Frame) + " pictures a second (" + std::to_string(R) + ")");
			}
	Check(PressToRoll(0.40f, 1.0 / 60.0, EFor::None) < 0.0 && PressToRoll(0.05f, 1.0 / 60.0, EFor::None) < 0.0, "DODGE while he reels on Godslayer is lost, as before");
	Check(PressToRoll(0.8f, 1.0 / 60.0, EFor::Full) < 0.0 && PressToRoll(0.46f, 1.0 / 60.0, EFor::Full) < 0.0 && PressToRoll(0.44f, 1.0 / 60.0, EFor::Full) > 0.0, "a broken guard: only the last 0.45 s keep a press");
	Check(PressToRoll(0.40f, 1.0 / 60.0, EFor::Full, 0.1) < 0.0, "a grab over a kept press: he does not roll out of the slam a second later");
	Check(PressToRoll(0.43f, 1.0 / 60.0, EFor::Full, -1.0, 0.1, false) < 0.0, "a press from before the blow is not carried through it");
	Check(!H::KeepDodge(0.2f, true, EFor::Full) && !H::KeepDodge(0.f, false, EFor::Full), "nothing is kept while something holds him, or when he is free");

	// ---- DODGE asked for
	{
		H::Ask A;
		Check(!A.On(0.0) && !A.On(1000.0), "asked: not before the first call");
		A.Now(50.0);
		Check(A.On(50.0) && A.On(50.24) && !A.On(50.26) && !A.On(49.0), "asked: over by itself a quarter of a second after the last call");
		for (double T = 60.0; T < 63.0; T += 0.1) { A.Now(T); Check(A.On(T + 0.09), "asked: on as long as it is called"); }
	}
	// the thumb on the phone's DODGE with the stick at rest, held so long: a roll at touch-down while it is asked for, the
	// guard at touch-down while it is not
	for (const double Hold : { 0.05, 0.2, 0.4 })
		for (const bool bAsked : { true, false })
		{
			namespace Ct = LGCore::Controls;
			Ct::TouchMachine Tm;
			Tm.Down(1, Ct::ETouch::Dodge, 10.0, false || bAsked, true, Ct::EContext::Use);
			std::string First;
			for (const Ct::Event& E : Tm.Drain()) if (E.bPressed && First.empty()) First = E.Action;
			int Rolls = 0, Guards = 0;
			for (double T = 10.0; T < 10.0 + Hold; T += 1.0 / 60.0) Tm.Tick(T);
			Tm.Up(1, 10.0 + Hold);
			for (const Ct::Event& E : Tm.Drain()) { Rolls += E.bPressed && E.Action == "IA_Roll"; Guards += E.bPressed && E.Action == "IA_Guard"; }
			if (bAsked) Check(First == "IA_Roll" && Rolls == 0 && Guards == 0 && !Tm.AnyHeld(), "asked: a press of " + std::to_string(Hold) + " s rolls at touch-down, once, and leaves nothing held");
			else Check(First == "IA_Guard", "not asked: a press of " + std::to_string(Hold) + " s guards at touch-down, as before");
		}

	// ---- the game calls it
	{
		const std::string Src = Ue5 + "/LastGod/Source/LastGod/";
		const std::string Chr = Read(Src + "Private/LGCharacter.cpp"), Mode = Read(Src + "Private/LGGameMode.cpp"), Save = Read(Src + "Private/LGSave.cpp"), Menu = Read(Src + "Private/LGMenu.cpp");
		const std::string Run = Read(Src + "Private/LGHelpRuntime.cpp"), Touch = Read(Src + "Private/LGTouch.cpp"), Ev = Read(Src + "Private/LGEventsRuntime.cpp"), Dir = Read(Src + "Private/LGChapter.cpp");
		const std::string Hit = Body(Chr, "void ALGCharacter::ReceiveEnemyHit("), Def = Body(Chr, "void ALGCharacter::Defeated(");
		const size_t Curve = Hit.find("ALGEnemy::CurveBlow("), Soft = Hit.find("LGHelp::Blow(this, Amount, Health->GetHealth(), Health->GetMaxHealth())"), Guard = Hit.find("Block(Amount, From)");
		Check(Curve != std::string::npos && Soft != std::string::npos && Guard != std::string::npos && Curve < Soft && Soft < Guard, "Arin: help comes after the difficulty and its caps, before his guard");
		const size_t Life = Def.find("TakeSecondLife()"), Fell = Def.find("LGHelp::Fell(this)"), Gone = Def.find("Mode->OnArinDefeated()");
		Check(Life != std::string::npos && Fell != std::string::npos && Gone != std::string::npos && Life < Fell && Fell < Gone, "Arin: a lost fight is counted once, not when the second life raises him");
		Check(!Has(Body(Mode, "void ALGGameMode::OnArinDefeated("), "LGHelp::") && !Has(Dir, "LGHelp::Fell"), "a fall is not a lost fight: OnArinDefeated counts nothing");
		const std::string Killed = Body(Mode, "void ALGGameMode::OnFoeKilled(");
		Check(Has(Killed, "if (Stage == ELGStage::Boss) LGHelp::Won(HelpPlace());") && Killed.find("LGHelp::Won(") < Killed.find("BeginStage("), "Veyr beaten: his place is forgotten, while it still is the place");
		Check(Has(Body(Save, "void ULGSaveSubsystem::NewGame("), "LGHelp::Forget()"), "New Game forgets every place");
		Check(Has(Body(Save, "void ULGSaveSubsystem::SetDifficulty("), "bDifficultyChosen = true"), "the menu's pick is his choice");
		const std::string Quick = Body(Menu, "bool ULGMenuWidget::QuickStartFirstLaunch(");
		const size_t Sets = Quick.find("S->SetDifficulty("), Back = Quick.find("bDifficultyChosen = false;\n\tS->SaveSettings();");
		Check(Sets != std::string::npos && Back != std::string::npos && Sets < Back, "the first start's Warrior is not his choice, and that is saved");
		Check(Has(Run, "TEXT(\"lg.QuietHelp\"), 1,") && Has(Run, "TEXT(\"lg.DodgeCalls\"), 1,"), "both switches are there and on");
		Check(Has(Run, "LGEventsRuntime::MomentReached(") && !Has(Run, "StageReached("), "the event leaves the player's place as it is");
		const std::string Moment = Body(Ev, "void MomentReached(");
		Check(Has(Moment, "Track(Events::StageEvent(") && !Has(Moment.substr(0, Moment.find("Track(")), "GStage"), "a moment never becomes the step the heartbeat names");
		Check(!Has(Run, "Toast(") && !Has(Run, "LGAudio"), "nothing is shown or heard");
		const std::string Dodge = Body(Chr, "void ALGCharacter::Dodge(");
		Check(Has(Dodge, "LGCore::Help::KeptAt(PendingDodgeAt") && Has(Dodge, "LGCore::Help::KeepDodge(StaggerLeft, bSeized") && Has(Chr, "if (Now - PendingDodgeAt <= 0.2) Dodge();"), "Arin keeps a DODGE pressed while he reels");
		Check(Has(Touch, "T, RollsAtOnce(), A->HasFire()") && Has(Touch, "if (RollsAtOnce()) { A->BotPress(TEXT(\"IA_Roll\")); F.bFired = true; }"), "asked: a press rolls at touch-down on both layouts");
		Check(!Has(Body(Touch, "void ULGTouchWidget::AskDodge("), "Highlight"), "asked: another's light is never touched");
	}

	std::printf("help: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
