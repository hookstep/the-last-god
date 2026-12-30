// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// a lesson's words over the button they name (LGCore/LGLessonWords.h): on every screen a phone or a tablet has, in both hands,
// at every size of the buttons, with buttons moved, for every line of the practice: on the screen, near its button, over no other
// button, nor the ghost thumb, nor the foe's name, a message or the count of blows. And the places in the game that call it.
//   lesson-words-tests <ue5>
#include "LGCore/LGControls.h"
#include "LGCore/LGControlsWire.h"
#include "LGCore/LGLessonWords.h"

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
static std::string Body(const std::string& Src, const std::string& Head)
{
	const size_t At = Src.find(Head);
	if (At == std::string::npos) return std::string();
	const size_t End = Src.find("\n}\n", At);
	return Src.substr(At, End == std::string::npos ? std::string::npos : End - At);
}

namespace LW = LGCore::LessonWords;
namespace LC = LGCore::Controls;
using LC::EStep;
using LC::ETouch;

// a letter is 13.6 units wide at size 21 on average (measured: "Tap PULL to drag him in" is 311 wide in the picture of 1.0.50)
static float WideOf(const std::string& T) { return 13.6f * LW::FontSize / 21.f * static_cast<float>(T.size()) + 2.f * LW::PlateX; }
static constexpr float Tall = 65.f + 2.f * LW::PlateY;

struct Seen { LW::Spot At; LW::Disc Lit; float Wide; };
// (Words: how wide the line is without its plate, 0: the English one; High: the plate)
static Seen Say(EStep S, bool bRetry, float W, float SafeL, float SafeR, const LC::Custom& C, const LC::HudState& HS, float Words = 0.f, float High = Tall)
{
	const float Wd = W - SafeL - SafeR;
	Seen Out{};
	Out.Wide = std::min(Words > 0.f ? Words + 2.f * LW::PlateX : WideOf(LGCore::Wire::StepLine(S, false, bRetry)), Wd - 2.f * LW::Edge);
	std::vector<LW::Disc> Discs;
	const float StickR = 95.f;
	for (const LC::Placed& P : LC::Place(Wd, 1080.f, C, HS))
	{
		const LW::Disc D{ P.X + SafeL, P.Y, P.D * 0.5f };
		if (static_cast<int>(P.Id) == LGCore::Wire::StepButton(S)) Out.Lit = D;
		else if (P.bVisible || P.Id == ETouch::Pull) Discs.push_back(D);
	}
	Discs.push_back({ C.bMirror ? W - 240.f : 240.f, 810.f, StickR });
	const std::vector<LW::Box> Boxes = LW::Taken(W, 1080.f, C.bMirror, LGCore::PlayWords::NameEnds(C, Wd));
	Out.At = LW::Place(SafeL, SafeL + Wd, 1080.f, Out.Wide, High, Out.Lit, Discs, Boxes);
	// (asked here anew, not taken from the answer)
	bool bClear = true;
	Discs.push_back(Out.Lit);
	for (const LW::Disc& D : Discs)
	{
		const float Dx = std::max(0.f, std::fabs(D.X - Out.At.X) - Out.Wide * 0.5f), Dy = std::max(0.f, std::fabs(D.Y - Out.At.Y) - High * 0.5f);
		bClear = bClear && std::hypot(Dx, Dy) >= D.R;
	}
	for (const LW::Box& B : Boxes)
		bClear = bClear && !(Out.At.X + Out.Wide * 0.5f > B.X0 + 0.02f && Out.At.X - Out.Wide * 0.5f < B.X1 - 0.02f && Out.At.Y + High * 0.5f > B.Y0 + 0.02f && Out.At.Y - High * 0.5f < B.Y1 - 0.02f);
	Out.At.bClear = Out.At.bClear && bClear;
	return Out;
}

int main(int Argc, char** Argv)
{
	const std::string Src = std::string(Argc > 1 ? Argv[1] : ".") + "/LastGod/Source/LastGod/";
	LC::HudState New, Old;
	New.Shown = LGCore::Wire::HudShown(LGCore::Wire::HudNewPlayer, 0, false);
	New.bUseInReachOnly = true;
	Old.bHasFire = Old.bFuryFull = Old.bHasHammer = true; // (every button drawn)
	for (const LC::HudState& HS : { New, Old })
		for (const bool bMirror : { false, true })
			for (const float W : { 1440.f, 1555.f, 1728.f, 1920.f, 2160.f, 2340.f, 2400.f, 2520.f })
				for (const EStep S : { EStep::Attack, EStep::Dodge, EStep::Context })
					for (const bool bRetry : { false, true })
						for (const float Scale : { 0.8f, 1.f, 1.2f })
						{
							LC::Custom C;
							C.bMirror = bMirror;
							C.Scale = Scale;
							const float Safe = W > 2100.f ? 120.f : 0.f;
							const Seen X = Say(S, bRetry, W, Safe, Safe, C, HS);
							const std::string Who = "step " + std::to_string(int(S)) + (bRetry ? " again" : "") + (bMirror ? " left hand" : "") + ", " + std::to_string(int(W)) + " wide, size " + std::to_string(Scale) + (&HS == &New ? "" : "") + ": (" + std::to_string(int(X.At.X)) + ", " + std::to_string(int(X.At.Y)) + ")";
							Check(X.At.X - X.Wide * 0.5f >= Safe + LW::Edge - 0.1f && X.At.X + X.Wide * 0.5f <= W - Safe - LW::Edge + 0.1f && X.At.Y - Tall * 0.5f >= LW::Edge - 0.1f && X.At.Y + Tall * 0.5f <= 1080.f - LW::Edge + 0.1f, "inside the screen and clear of its island: " + Who);
							Check(X.At.bClear, "over no button, name, message or count: " + Who);
							const float Dx = std::max(0.f, std::fabs(X.Lit.X - X.At.X) - X.Wide * 0.5f), Dy = X.Lit.Y - (X.At.Y + Tall * 0.5f);
							if (Scale == 1.f && HS.Shown == New.Shown) Check(Dx <= X.Lit.R && Dy > 0.f && Dy - X.Lit.R <= 90.f, "right over its button: " + Who + " " + std::to_string(int(Dy - X.Lit.R)) + " over the rim");
						}
	// the same lines in Hindi (Mukta at the same size, measured: 309 to 802 wide, 89 high), and a phone unfolded, almost square
	for (const bool bMirror : { false, true })
		for (const float W : { 1188.f, 1440.f, 1728.f, 1920.f, 2340.f, 2520.f })
			for (const EStep S : { EStep::Attack, EStep::Dodge, EStep::Context })
				for (const bool bRetry : { false, true })
					for (const bool bHindi : { false, true })
					{
						LC::Custom C;
						C.bMirror = bMirror;
						const float Safe = W > 2100.f ? 120.f : 0.f, High = bHindi ? 89.f + 2.f * LW::PlateY : Tall;
						const float Words = !bHindi ? 0.f : (S == EStep::Attack ? 309.f : S == EStep::Dodge ? 712.f : 666.f) + (bRetry ? 90.f : 0.f);
						const Seen X = Say(S, bRetry, W, Safe, Safe, C, New, Words, High);
						Check(X.At.bClear && X.At.X - X.Wide * 0.5f >= Safe + LW::Edge - 0.1f && X.At.X + X.Wide * 0.5f <= W - Safe - LW::Edge + 0.1f && X.At.Y - High * 0.5f >= LW::Edge - 0.1f && X.At.Y + High * 0.5f <= 1080.f - LW::Edge + 0.1f,
							std::string(bHindi ? "in Hindi" : "in English") + ": on the screen and over nothing, step " + std::to_string(int(S)) + (bRetry ? " again" : "") + (bMirror ? " left hand" : "") + ", " + std::to_string(int(W)) + " wide: (" + std::to_string(int(X.At.X)) + ", " + std::to_string(int(X.At.Y)) + ")");
					}
	// buttons moved: up into the corner, to the middle, down low
	for (const bool bMirror : { false, true })
		for (const std::pair<float, float> Mv : { std::pair<float, float>{ 0.f, -900.f }, { -500.f, 0.f }, { -900.f, -200.f }, { 0.f, 300.f } })
			for (const EStep S : { EStep::Attack, EStep::Dodge, EStep::Context })
				for (const float W : { 1440.f, 2400.f })
				{
					LC::Custom C;
					C.bMirror = bMirror;
					C.Move[static_cast<ETouch>(LGCore::Wire::StepButton(S))] = Mv;
					const Seen X = Say(S, true, W, 0.f, 0.f, C, New);
					Check(X.At.X - X.Wide * 0.5f >= LW::Edge - 0.1f && X.At.X + X.Wide * 0.5f <= W - LW::Edge + 0.1f && X.At.Y - Tall * 0.5f >= LW::Edge - 0.1f && X.At.Y + Tall * 0.5f <= 1080.f - LW::Edge + 0.1f && X.At.bClear,
						"a button moved: its words are on the screen and over nothing, step " + std::to_string(int(S)) + ", " + std::to_string(int(W)) + " wide, moved " + std::to_string(int(Mv.first)) + ", " + std::to_string(int(Mv.second)));
				}
	// nothing clear at all: still inside
	{
		std::vector<LW::Disc> Full;
		for (float X = 50.f; X < 900.f; X += 60.f) for (float Y = 50.f; Y < 700.f; Y += 60.f) Full.push_back({ X, Y, 40.f });
		const LW::Spot At = LW::Place(0.f, 900.f, 700.f, 400.f, 80.f, { 700.f, 500.f, 80.f }, Full, {});
		Check(!At.bClear && At.X >= 216.f && At.X <= 684.f && At.Y >= 56.f && At.Y <= 644.f, "no room anywhere: on the screen all the same");
	}
	// the ghost thumb presses at the button's lower right (26, 34 to 74 from its middle, 42 its half): under the rim's top, so under the plate
	const std::string T = Read(Src + "Private/LGTouch.cpp"), Th = Read(Src + "Public/LGTouch.h"), G = Read(Src + "Private/LGGameMode.cpp"), Tu = Read(Src + "Private/LGTutorial.cpp");
	Check(Has(T, "S->SetPosition(At + FVector2D(26.f, 34.f + 40.f * Bob));"), "the ghost thumb presses under the button's middle, the words stand over its rim");
	const std::string Say0 = Body(T, "void ULGTouchWidget::SayLesson(");
	Check(Has(Say0, "->GetLine()") && Has(Say0, "LW::Place(") && Has(Say0, "LW::Taken(") && Has(Say0, "P.bVisible || P.Id == ETouch::Pull"), "wiring: the lesson's own line, placed by the rule, PULL counted before it comes");
	Check(Has(Body(T, "void ULGTouchWidget::TickSimple("), "SayLesson(!bStone && !A->IsCinematic());") && Has(Body(T, "void ULGTouchWidget::TickSimple("), "SayLesson(false);"), "wiring: said in play only, away with the Classic buttons");
	Check(Has(T, "bShown = false;\n\t\tSayLesson(false);"), "wiring: not in the buttons' editor");
	Check(Has(T, "TEXT(\"LessonText\"), TEXT(\"\"), LGCore::LessonWords::FontSize") && LW::FontSize >= 40, "large");
	Check(Has(Th, "bool SaysLesson() const { return LessonDisc() >= 0; }") && Has(Body(T, "int32 ULGTouchWidget::LessonDisc("), "bSimpleNow"), "the corner is given up only for words that stand at a button (Classic: the corner)");
	Check(Has(Body(G, "FText ALGGameMode::GetObjective("), "LGTouch::IsOn() ?") && Has(Body(G, "FText ALGGameMode::GetObjective("), "Hud->GetTouch()->SaysLesson() ? FText::GetEmpty() : T->GetLine();"), "wiring: one of the two says it, never both, never none; with keys the corner");
	Check(Has(Body(Tu, "int32 ULGTutorialSubsystem::LessonButton("), "LGCore::Wire::StepButton(Step)") && Has(Body(Tu, "int32 ULGTutorialSubsystem::LessonButton("), "IsTeaching()"), "wiring: the button is the step's own");
	std::printf("lesson words: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
