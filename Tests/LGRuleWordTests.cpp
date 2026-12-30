// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// (Mardun's wave hit nobody on a phone): an FName's text in a packaged game is the first spelling that anybody gave
// the name, "Wave" for our "wave", and the engine-free rules compared it letter by letter. LGCore/LGRuleWord.h brings such a
// word to one spelling; here every rule that is asked with a name's text is asked in small letters, in capitals and with a
// capital first, and must say the same. Tests/name_border_test.py looks for the places that hand a raw one over. Run by
// Tests/run-tests.sh: rule-word-tests <ue5>.
#include "LGCore/LGCamSteady.h"
#include "LGCore/LGControls.h"
#include "LGCore/LGFlow.h"
#include "LGCore/LGFoeStrings.h"
#include "LGCore/LGFrameBudget.h"
#include "LGCore/LGGraphicsPreset.h"
#include "LGCore/LGHammer.h"
#include "LGCore/LGHem.h"
#include "LGCore/LGMardunFight.h"
#include "LGCore/LGPropRules.h"
#include "LGCore/LGPuzzleCore.h"
#include "LGCore/LGRuleWord.h"
#include "LGCore/LGRules.h"
#include "LGCore/LGShiva.h"

#include <cctype>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

static int GChecks = 0, GFailed = 0;
static void Check(bool bOk, const std::string& What)
{
	++GChecks;
	if (!bOk) { ++GFailed; std::printf("FAIL: %s\n", What.c_str()); }
}

// the spellings a packaged game may hand over for this word
static std::vector<std::string> Spellings(const std::string& W)
{
	std::string Low = W, Up = W, First;
	for (char& C : Low) C = static_cast<char>(std::tolower(static_cast<unsigned char>(C)));
	for (char& C : Up) C = static_cast<char>(std::toupper(static_cast<unsigned char>(C)));
	First = Low;
	First[0] = Up[0];
	return { W, Low, Up, First };
}
// the rule says of every spelling what it says of ours, and ours means something to it
static void Same(const std::string& Rule, const std::vector<std::string>& Words, const std::function<std::string(const std::string&)>& Ask, const std::string& Nothing)
{
	for (const std::string& W : Words)
	{
		const std::string Ours = Ask(W);
		Check(Ours != Nothing, Rule + " knows our word " + W);
		for (const std::string& As : Spellings(W)) Check(Ask(As) == Ours, Rule + " says the same of " + W + " when the game spells it " + As + " (" + Ours + ", " + Ask(As) + ")");
	}
}

int main(int, char**)
{
	using namespace LGCore;
	auto S = [](auto V) { return std::to_string(V); };
	Check(RuleWord("Wave") == "wave" && RuleWord("P2_FireIce") == "p2_fireice" && RuleWordUpper("hms") == "HMS" && RuleWord("").empty(), "one agreed spelling");
	Check(RuleWord("\xC3\x89t\xC3\xA9") == "\xC3\x89t\xC3\xA9", "letters beyond A-Z are left alone");
	Check(SameWord("IA_Pull", "ia_PULL") && !SameWord("IA_Pull", "IA_Pul") && !SameWord("IA_Pul", "IA_Pull") && SameWord("", "") && !SameWord(static_cast<const char*>(nullptr), "x"), "the same word in any spelling, and only that");

	// ---- as LG::RuleWord hands them over (LGFoes.cpp, LGChapterBot.cpp) ----
	using MF = MardunFight;
	Same("Mardun's reach", { "slam", "sweep", "wave" }, [&](const std::string& W) { return S(MF::ReachFor(RuleWord(W))); }, S(0.f));
	Same("Mardun's blow", { "slam", "sweep", "wave" }, [&](const std::string& W) { return S(MF::Lands(RuleWord(W), 3.f, 0.f, 0.f)); }, S(false));
	Same("the parry", { "sweep" }, [&](const std::string& W) { return S(MF::Parryable(RuleWord(W))); }, S(false));
	Same("Mardun's string", { "sweep" }, [&](const std::string& W) { return std::string(MF::FollowUp(RuleWord(W))); }, "sweep");
	Same("the ice shell", { "HM1", "HM2", "HM3", "HMS" }, [&](const std::string& W) { return S(Hammer::ShellDamage(RuleWordUpper(W))); }, S(0));

	// ---- the rules that take any spelling themselves (SAFE in name_border_test.py) ----
	{
		Shiva::FDarshan D;
		Shiva::FWorld W;
		W.bOpen = true;
		D.bFore = true;
		bool bCourt = false;
		for (double Z = -400.0; Z <= 400.0 && !bCourt; Z += 1.0)
			for (double X = -400.0; X <= 400.0 && !bCourt; X += 1.0) if (Shiva::InCourt(X, Z)) { W.X = X; W.Z = Z; bCourt = true; }
		Check(bCourt && !Shiva::TouchShows(D, W, "IA_Light"), "in Mahadev's court the blades' buttons are away");
		Same("Mahadev's court", { "Pull", "IA_Pull", "Pause", "IA_Pause" }, [&](const std::string& N) { return S(Shiva::TouchShows(D, W, N.c_str())); }, S(false));
	}
	{
		using B = Controls::ETouch;
		Same("the Simple discs", { "IA_Light", "IA_Heavy", "IA_Roll", "IA_Guard", "IA_Surge", "IA_Pull", "IA_Use", "IA_Jump", "IA_Fury", "IA_Tether", "IA_FreeLook", "IA_Swap" }, [&](const std::string& W)
		{
			std::string Out;
			for (B D : { B::Attack, B::Heavy, B::Dodge, B::Block, B::Fire, B::Context, B::Fury, B::Jump, B::Pull, B::Use, B::Look, B::Weapon })
				for (int K = 0; K < 4; ++K) Out += Controls::DiscShowsAction(D, W.c_str(), (K & 1) != 0, (K & 2) != 0) ? '1' : '0';
			return Out;
		}, std::string(48, '0'));
	}
	Same("the interact button", { "IA_Use", "IA_Pull", "IA_Tether" }, [&](const std::string& W) { return S(Controls::IsInteract(W)); }, S(false));
	Same("the hem", { "SKM_Hollow" }, [&](const std::string& W) { return S(Hem::BodyFor(W.c_str()) != nullptr); }, S(false));
	Same("the eyes behind a helm", { "RaiderB", "RaiderC" }, [&](const std::string& W) { const char* M = FrameBudget::HelmEyesFor(W, false, false, false); return std::string(M ? M : ""); }, "");
	Same("what leaves a helm's openings free", { "SM_Coast_FaceWrap" }, [&](const std::string& W) { return S(FrameBudget::HelmEyesUnder(W)); }, S(false));
	Same("the graphics preset", { "Android_LowEnd", "Android_LowEnd_Vulkan", "Android_Good_Vulkan", "Android_High", "Android_Adreno7xx", "Android_Adreno8xx" }, [&](const std::string& W) { return S(static_cast<int>(Preset::Recommend(W, 12, false))); }, S(static_cast<int>(Preset::Balanced)));
	Same("the part of a map", { "L_Chapter1_Village", "L_Chapter2_Rimegorge", "L_Chapter10_X" }, [&](const std::string& W) { return S(ChapterOfMap(W)) + PartOf(W, 2); }, "0chapter2_dawn");
	Same("a scene's skip", { "LS_Father" }, [&](const std::string& W) { return RuleWord(W.substr(0, 3)) == "ls_" ? Flow::SkipKey("LS_" + W.substr(3)) : ""; }, "");
	Same("the props' kinds", { "SM_Snow_Mound", "SM_Rock_Large", "SM_Grass_Clump" }, [&](const std::string& W) { return S(static_cast<int>(PropRules::KindOf(W, 200.f))) + S(PropRules::IsDoorArch(W)) + S(PropRules::IsGround(W)) + S(PropRules::BlocksBodies(W, 200.f)) + S(PropRules::IsSnowMound(W)); }, "");
	Same("the pieces that keep their level's own boxes", { "shiva_green", "shiva_columns0" }, [&](const std::string& W) { return S(PropRules::OwnBoxes(W)); }, S(false));
	Same("what the lens sees through", { "SM_Fence_Post", "SM_Banner_Pole", "SM_Bush" }, [&](const std::string& W) { return S(static_cast<int>(CamSteady::SeeKind(W, 5.f, 5.f, 100.f, 100.f, false))) + S(CamSteady::SeeSoft(W, false)) + S(CamSteady::SolidSoft(W, true, true)) + S(CamSteady::SolidThing(W, 30.f, 30.f, 30.f, false)); }, "");
	Same("a tree before the figure", { "SM_Fir_Tall" }, [&](const std::string& W) { return S(Shiva::SoftOccluder(W.c_str())); }, S(false));

	// ---- what a phone may have written into a save already: read in every spelling, kept in ours ----
	for (const char* Id : { PuzzleSave::Bellward, PuzzleSave::FireIce, PuzzleSave::Knots, PuzzleSave::Relay })
		for (const std::string& As : Spellings(Id))
		{
			Check(PuzzleSave::SolvedOnLoad(PuzzleSave::Version, { As }) == std::vector<std::string>{ Id }, "a save's " + As + " is the solved " + Id);
			Check(PuzzleSave::SolvedOnLoad(PuzzleSave::Version, { As, Id }) == std::vector<std::string>{ Id }, "and one puzzle, not two");
			std::vector<std::string> Lines = { As + "|90|1|0" };
			PuzzleRecord R;
			R.Id = Id;
			R.Seconds = 40;
			PuzzleSave::Log(Lines, R);
			Check(Lines == std::vector<std::string>{ std::string(Id) + "|40|0|0" }, "one record for " + As + " and " + Id + " in the log");
		}
	for (const char* Id : { Secrets::Star2, Secrets::Star3, Secrets::Bell })
		for (const std::string& As : Spellings(Id)) Check(Secrets::OnLoad({ As, Id }) == std::vector<std::string>{ Id }, "a save's " + As + " is the found " + Id);
	Check(PuzzleSave::SolvedOnLoad(0, { "Bellward" }).empty() && Secrets::OnLoad({ "s9_star" }).empty(), "what was never ours is still dropped");

	std::printf("rule words: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
