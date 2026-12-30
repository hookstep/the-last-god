// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// a scene is skipped by a hold, never by a tap (LGCore/LGSkipHold.h). The machine case by case, a hammering thumb over
// a whole scene, the pages that come by themselves, the "saw_" step keys, then the wiring. Run by Tests/run-tests.sh:
// skip-hold-tests <ue5>.
#include "LGCore/LGFlow.h"
#include "LGCore/LGSkipHold.h"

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
static bool Has(const std::string& Hay, const std::string& Needle) { return Hay.find(Needle) != std::string::npos; }
static std::string ReadFile(const std::string& P) { std::ifstream F(P, std::ios::binary); std::stringstream S; S << F.rdbuf(); return S.str(); }
static std::string Body(const std::string& S, const std::string& Head)
{
	const size_t At = S.find(Head), End = S.find("\n}\n", At == std::string::npos ? 0 : At);
	return At == std::string::npos ? std::string() : S.substr(At, End - At);
}

namespace SH = LGCore::SkipHold;

namespace
{
	constexpr float Dt = 1.f / 60.f;
	// seconds of frames; how many of them skipped
	int Run(SH::FMachine& M, float Seconds, float Step = Dt)
	{
		int N = 0;
		for (float T = 0.f; T < Seconds - Step * 0.5f; T += Step) N += M.Step(Step) ? 1 : 0;
		return N;
	}
	SH::FMachine Listening()
	{
		SH::FMachine M;
		M.Begin();
		Run(M, 1.1f);
		return M;
	}
}

int main(int Argc, char** Argv)
{
	Check(SH::HoldSeconds == LGCore::Darshan::HoldToSkip && SH::HoldSeconds == 0.8f, "one hold for every scene: the darshan's 0.8 s");

	// ---- a tap ----
	{
		SH::FMachine M = Listening();
		Check(M.Light() == 0.f && M.Fill() == 0.f, "at rest: the hint quiet, the bar empty");
		M.Down(1);
		int N = Run(M, 0.1f);
		M.Up(1);
		N += Run(M, 0.2f);
		Check(N == 0 && M.Fill() == 0.f, "a tap skips nothing and leaves no bar");
		Check(M.Light() == 1.f, "a tap lights the hint");
		N += Run(M, 2.f);
		Check(N == 0 && M.Light() == 0.f, "and the light goes out again");
	}
	// ---- a hold, at 60, 30 and 8 frames a second ----
	for (const float Step : { 1.f / 60.f, 1.f / 30.f, 1.f / 8.f })
	{
		SH::FMachine M = Listening();
		M.Down(1);
		float T = 0.f, Last = 0.f, At = -1.f;
		bool bGrows = true;
		while (T < 3.f && At < 0.f)
		{
			T += Step;
			if (M.Step(Step)) At = T;
			else { bGrows = bGrows && M.Fill() >= Last && M.Fill() < 1.f; Last = M.Fill(); }
		}
		Check(At >= SH::HoldSeconds - 0.001f && At <= SH::HoldSeconds * (Step > SH::LongestStep ? Step / SH::LongestStep : 1.f) + Step * 2.01f, "a hold skips after 0.8 s, never sooner (" + std::to_string(At) + " s at " + std::to_string(1.f / Step) + " frames a second)");
		Check(bGrows && Last > 0.7f, "the bar fills all the way there");
		Check(Run(M, 3.f, Step) == 0, "one hold skips once, however long the finger stays");
	}
	// ---- held from before the scene, or pressed in its first second ----
	{
		SH::FMachine M;
		M.Down(1);
		M.Begin();
		Check(Run(M, 5.f) == 0 && M.Fill() == 0.f && M.Light() == 0.f, "down before the scene: never counts");
		M.Up(1);
		M.Down(1);
		Check(Run(M, 0.9f) == 1, "lifted and pressed anew: counts");
		M.Begin();
		Run(M, 0.5f);
		M.Down(2);
		Check(Run(M, 5.f) == 0 && M.Fill() == 0.f, "pressed in the first second and kept down (a HEAVY, a guard): never skips");
		Check(M.Early() && M.Light() == 1.f && std::string(SH::Hint(true, M.Early())) == "Lift, then hold" && std::string(SH::Hint(false, true)) == "Let go, then hold to skip", "and the hint says why");
		M.Down(3);
		Check(!M.Early() && Run(M, 0.9f) == 1, "another finger, down later, counts beside it");
		M.Begin();
		Run(M, 0.9f);
		M.Down(2);
		bool bSaid = false;
		for (int I = 0; I < 12; ++I) { M.Step(Dt); bSaid = bSaid || M.Early() || M.Light() > 0.f; }
		M.Up(2);
		Check(!bSaid && !M.Early(), "a tap across the end of that second changes no word");
		M.Begin();
		Run(M, 0.5f);
		M.Down(2);
		Run(M, 0.1f);
		M.Up(2);
		Check(Run(M, 5.f) == 0 && M.Fill() == 0.f && M.Light() == 0.f, "a tap in the first second: nothing, not even a light");
		M.Begin();
		Run(M, 0.3f);
		M.Down(2);
		Run(M, 0.3f);
		M.LetGo();
		Check(Run(M, 5.f) == 0, "a call in the first second lets go of that press too");
		M.Up(2);
		M.Down(2);
		Check(Run(M, 0.9f) == 1, "lifted and pressed anew: counts");
		M.Begin();
		Check(!M.Listens(), "the first second: deaf");
		Run(M, 0.95f);
		Check(!M.Listens(), "still, at 0.95 s");
		Run(M, 0.1f);
		Check(M.Listens(), "then it listens");
	}
	// ---- let go early ----
	{
		SH::FMachine M = Listening();
		M.Down(1);
		int N = Run(M, 0.6f);
		Check(M.Fill() > 0.6f && M.Fill() < 0.8f, "0.6 s of 0.8 s: the bar at three quarters");
		M.Up(1);
		Check(M.Fill() == 0.f, "let go early: empty");
		M.Down(1);
		N += Run(M, 0.6f);
		Check(N == 0, "two short holds do not add up");
		N += Run(M, 0.3f);
		Check(N == 1, "the second one, held through, skips");
	}
	// ---- two fingers ----
	{
		SH::FMachine M = Listening();
		int N = 0;
		// two thumbs in turn, always one of them down, for five seconds
		for (int I = 0; I < 25; ++I) { M.Down(1 + I % 2); N += Run(M, 0.05f); M.Up(1 + (I + 1) % 2); N += Run(M, 0.15f); }
		Check(N == 0, "two fingers in turn never add up");
		M = Listening();
		M.Down(1);
		N = Run(M, 0.4f);
		M.Down(2);
		N += Run(M, 0.2f);
		M.Up(2);
		N += Run(M, 0.25f);
		Check(N == 1, "a second finger's tap does not break the first one's hold");
		for (int I = 0; I < 40; ++I) M.Down(I);
		Check(M.Num <= SH::FMachine::MostHeld, "more fingers than there are: kept in bounds");
		M.Up(77);
		Check(M.Num == SH::FMachine::MostHeld, "a lift nobody knows changes nothing");
	}
	// ---- a call, a pause ----
	{
		SH::FMachine M = Listening();
		M.Down(1);
		Run(M, 0.5f);
		M.LetGo();
		Check(M.Fill() == 0.f && Run(M, 3.f) == 0, "a call in the middle of the hold: let go, and nothing skips afterwards");
		M.Up(1);
		M.Down(1);
		Check(Run(M, 0.9f) == 1, "pressed anew after it: counts");
		M = Listening();
		M.Down(1);
		Run(M, 0.5f);
		Check(!M.Step(30.f) && M.Fill() == 0.f && Run(M, 3.f) == 0, "the app away for 30 s in one frame: no skip, the hold gone");
		M = Listening();
		M.Down(1);
		Run(M, 0.5f);
		const float Was = M.Fill();
		Check(!M.Step(0.f) && M.Fill() == Was, "a frame of no time (paused) fills nothing");
		M = Listening();
		M.Down(1);
		Check(!M.Step(0.7f) && !M.Step(0.7f) && !M.Step(0.7f), "slow frames count as a tenth of a second each");
	}
	// ---- the scene ends in the middle of the hold; the next one directly after it ----
	{
		SH::FMachine M = Listening();
		M.Down(1);
		Run(M, 0.6f);
		M.End();
		Check(Run(M, 2.f) == 0 && M.Fill() == 0.f && !M.Listens(), "the scene over: the hold is gone");
		M.Down(1);
		Check(Run(M, 2.f) == 0 && M.Light() == 0.f, "out of a scene nothing is held for a skip");
		M = Listening();
		M.Down(1);
		Run(M, 0.6f);
		M.Begin();
		Check(Run(M, 3.f) == 0, "the next scene directly after it: the finger still down does not skip that one");
		M.Up(1);
		M.Down(1);
		Check(Run(M, 0.9f) == 1, "until it was lifted");
		M = Listening();
		M.Down(1);
		int N = Run(M, 0.9f);
		M.End();
		M.Begin();
		N += Run(M, 4.f);
		Check(N == 1, "a hold that skipped one scene, kept down: the next one plays");
	}
	// ---- the players' thumb: six taps a second, from two seconds before the scene to its end, every phase and length ----
	{
		int Skips = 0, Scenes = 0;
		for (float Down = 0.04f; Down < 0.5f; Down += 0.05f)
			for (float Phase = 0.f; Phase < 0.2f; Phase += 0.04f)
			{
				SH::FMachine M;
				const float Every = Down + 0.09f;
				bool bDown = false;
				for (float T = -2.f + Phase; T < 40.f; T += Dt)
				{
					if (T >= 0.f && !M.bScene) M.Begin();
					const float In = T + 2.f - Every * static_cast<float>(static_cast<int>((T + 2.f) / Every));
					if (const bool bNow = In < Down; bNow != bDown) { bDown = bNow; if (bNow) M.Down(1); else M.Up(1); }
					Skips += M.Step(Dt) ? 1 : 0;
				}
				++Scenes;
			}
		Check(Skips == 0 && Scenes >= 45, "a hammering thumb skips none of " + std::to_string(Scenes) + " scenes (" + std::to_string(Skips) + ")");
	}
	// ---- the hint ----
	Check(std::string(SH::Hint(true)) == "Hold to skip" && std::string(SH::Hint(false)) == "Hold Space / E to skip", "the hint's words");
	Check(SH::HintUp(2400.f) == 0.f && SH::HintUp(1728.f) == 0.f && SH::HintUp(1440.f) > 100.f && SH::HintUp(0.f) == 0.f, "on a 4:3 tablet the hint stands over the subtitle's two lines");
	// ---- the phone's skip corner: the hint's words are in it, the left-handed player's resting stick is not (LGTouch.cpp:
	// StickRestCentre, W - 240, H - 270 with Hand: Left) ----
	{
		constexpr float H = 1080.f;
		for (const float W : { 1440.f, 1546.f, 1641.f, 1679.f, 1680.f, 1728.f, 1920.f, 2340.f, 2400.f })
		{
			const std::string At = " at " + std::to_string(static_cast<int>(W));
			Check(!SH::InCorner(W - 240.f, H - 270.f, W, H, false), "the resting stick's middle is outside" + At);
			Check(!SH::InCorner(W - 240.f, H - 235.f, W, H, false), "and a thumb that lies a little low on it" + At);
			// (22 points are 29 units high, a line of them under 40)
			const float Bottom = SH::HintUp(W) + SH::WordsUpTouch;
			Check(SH::InCorner(W - SH::HintRight - 160.f, H - Bottom - 40.f, W, H, false) && SH::InCorner(W - SH::HintRight, H - Bottom, W, H, false), "the hint's words are inside" + At);
			Check(SH::InCorner(W - 419.f, H - 169.f, W, H, true) && !SH::InCorner(W - 419.f, H - 171.f, W, H, true), "the temple scenes' corner is what it was" + At);
			Check(SH::InCorner(W - 1.f, H - 171.f, W, H, false) == (W < SH::NarrowUnits), "it grows on a 4:3 screen only" + At);
		}
		Check(SH::BarUpTouch - SH::WordsUpTouch >= 150.f, "the bar stands clear above a thumb on the words");
	}
	// ---- the buzz: not for a tap, once in a hold ----
	{
		SH::FMachine M = Listening();
		int Buzzes = 0;
		auto Go = [&](float Seconds) { for (float T = 0.f; T < Seconds - Dt * 0.5f; T += Dt) { const float Was = M.Fill(); M.Step(Dt); Buzzes += SH::BuzzNow(Was, M.Fill()) ? 1 : 0; } };
		for (int I = 0; I < 20; ++I) { M.Down(1); Go(0.12f); M.Up(1); Go(0.05f); }
		Check(Buzzes == 0, "a hammering thumb feels nothing from the skip");
		M.Down(1);
		Go(1.f);
		Check(Buzzes == 1, "a hold buzzes once as it takes");
	}
	// ---- a page that comes by itself ----
	{
		SH::FPage P;
		P.Open(true);
		P.Step(0.3f);
		P.Step(5.f);
		Check(!P.Takes(), "a page by itself: deaf at first, and a long frame is not a long wait");
		for (int I = 0; I < 30; ++I) P.Step(Dt);
		Check(P.Takes(), "after 0.6 s it takes presses");
		P.Open(false);
		Check(P.Takes() && P.Shown() == 1.f, "a page he opened is as quick as before, and all there");
		P.Open(true);
		float Last = P.Shown();
		bool bRises = Last == 0.f;
		while (!P.Takes()) { bRises = bRises && P.Shown() < 1.f && P.Shown() >= Last; Last = P.Shown(); P.Step(Dt); }
		Check(bRises && Last > 0.9f && P.Shown() == 1.f, "its rows are fully there just as they begin to answer");
		Check(!SH::ThumbQuiet(0.2) && SH::ThumbQuiet(1.0), "the store's sheet waits for a second without a press");
	}
	// ---- the step keys ----
	{
		using LGCore::Flow;
		Check(Flow::SeenKey(1, "LS_C1_Awakening") == "saw_c1_awakening" && Flow::SeenKey(3, "LS_C3_Hearth") == "saw_c3_hearth" && Flow::SkipKey("LS_C1_Awakening") == "skip_c1_awakening", "a scene seen, a scene skipped");
		Check(Flow::SeenKey(4, "LS_C4_Any").empty() && Flow::SeenKey(0, "LS_C1_Attack").empty() && Flow::SeenKey(1, "").empty(), "parts 1 to 3 only, and never without a name");
		for (const char* S : { "LS_C1_Attack", "LS_C1_Awakening", "LS_C1_Boss", "LS_C1_Ending", "LS_C2_Gorge", "LS_C2_Mardun", "LS_C2_Saska", "LS_C2_Sledge", "LS_C2_Thorn", "LS_C3_Dark", "LS_C3_Fenk", "LS_C3_Hearth", "LS_C3_Seal", "LS_C3_Tallow", "LS_C3_Wood" })
		{
			const std::string K = Flow::SeenKey(1, S);
			bool bPlain = !K.empty() && K.size() <= 24;
			for (const char C : K) bPlain = bPlain && ((C >= 'a' && C <= 'z') || (C >= '0' && C <= '9') || C == '_');
			Check(bPlain, "a plain step key of at most 24: " + K);
		}
	}
	// ---- the wiring ----
	if (Argc > 1)
	{
		const std::string Src = std::string(Argv[1]) + "/LastGod/Source/LastGod/";
		const std::string Ch = ReadFile(Src + "Private/LGCharacter.cpp"), Touch = ReadFile(Src + "Private/LGTouch.cpp"), Hud = ReadFile(Src + "Private/LGHUD.cpp"), Menu = ReadFile(Src + "Private/LGMenu.cpp"),
			Dir = ReadFile(Src + "Private/LGChapter.cpp"), Ev = ReadFile(Src + "Private/LGEventsRuntime.cpp");
		Check(Has(Body(Ch, "void ALGCharacter::SetCinematic(bool bOn)"), "if (bOn) SkipHeld.Begin(); else SkipHeld.End();"), "every scene begins and ends the hold");
		const std::string On = Body(Ch, "void ALGCharacter::OnAction(FName Action, bool bPressed)");
		Check(!Has(On, "SkipCinematic()") && Has(On, "if (bPressed) SkipHeld.Down(Key); else SkipHeld.Up(Key);"), "no press skips a scene: a skip button only goes down and up");
		const std::string Tick = Body(Ch, "void ALGCharacter::TickSkipHold()");
		Check(Has(Tick, "if (GFrameCounter > SkipFrame + 1) SkipHeld.LetGo();") && Has(Tick, "const bool bDone = SkipHeld.Step(") && Has(Tick, "if (!bDone) return;") && Has(Tick, "!Mode->DarshanHolds()"), "a pause lets go; the full hold skips; the darshan has its own");
		size_t Calls = 0;
		for (size_t P = Ch.find("SkipCinematic("); P != std::string::npos; P = Ch.find("SkipCinematic(", P + 1)) ++Calls;
		Check(Calls == 1 && Has(Tick, "Mode->SkipCinematic();"), "the player's skip has one way in");
		Check(Has(Ch, "	TickSkipHold();\n"), "and runs every frame he does");
		Check(Has(Body(Touch, "bool ULGTouchWidget::InSkipCorner(const FVector2D& Local) const"), "LGCore::SkipHold::InCorner(") && Has(Touch, "Mode && Mode->DarshanHolds());") && Has(Hud, "SH::HintUp("), "the skip corner holds the hint, and is as it was in the temple scenes");
		Check(Has(Touch, "bSimpleNow && Layout.bMirror ? Size.X - 240.f : 240.f, Size.Y - 270.f"), "the resting stick is where the corner's checks take it to be");
		Check(Has(Tick, "BuzzNow(FillWas, SkipHeld.Fill())) LGTouch::Buzz(") && Tick.find("LGTouch::Buzz(this, 40") < Tick.find("Mode->SkipCinematic();"), "a buzz as the hold takes and as it is done");
		Check(Has(Touch, "At = bOn ? On->Last : C;\n\t\tReleaseAll();\n\t\tif (bOn) Kept.Keep(Thumb,"), "the phone lets every finger go as a scene begins (one from the fight is unknown until it comes down anew)");
		Check(Has(Hud, "LGCore::SkipHold::Hint(bThumb)") && Has(Hud, "SH::Hint(bThumb, M.Early())") && Has(Hud, "Hero->IsCinematic() && M.Listens()") && Has(Hud, "Bar.X * M.Fill()") && !Has(Hud, "Tap here to skip"), "the hint says hold, comes when a press counts, and its bar fills");
		Check(Has(Body(Menu, "void ULGMenuWidget::Open(ELGMenuPage NewPage)"), "Calm.Open(ComesByItself());") && Has(Body(Menu, "void ULGMenuWidget::TouchTap(const FVector2D& Offset)"), "!Calm.Takes()") && Has(Menu, "if (Calm.Takes()) TouchesHere.Add("), "a page by itself takes no early finger");
		Check(Has(Body(Menu, "void ULGMenuWidget::Open(ELGMenuPage NewPage)"), "FadeRows();") && Has(Body(Menu, "void ULGMenuWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)"), "FadeRows();"), "and its rows come up over that time");
		Check(Menu.find("if (Hit < 0 || (Art && Offset.X >= Art->GetPosition().X)) return;") < Menu.find("if (Hit < 0) { Back(); return; }") && Has(Body(Menu, "void ULGMenuWidget::Back()"), "if (IsPartEndOffer())") && Has(Menu, "if (IsPartEndOffer()) HintText->SetText(FText::FromString(TEXT(\"Tap a choice\")));"), "the closing card at a part's end: a tap beside its rows does nothing, Not now and the system's Back leave");
		const std::string By = Body(Menu, "bool ULGMenuWidget::ComesByItself() const");
		for (const char* P : { "Fallen", "NextPart", "LagCard", "NewControls", "Download", "Paywall && bPaywallChapterEnd" }) Check(Has(By, std::string("ELGMenuPage::") + P), std::string("a page that comes by itself: ") + P);
		const std::string End = Body(Dir, "void ALGChapterDirector::EndSequence(bool bSkipped)");
		Check(Has(End, "if (bWasPlaying && !bSkipped && CutsceneLeft < 0.25f)") && End.find("SceneSeen(") < End.find("CutsceneLeft = 0.f;"), "a scene seen to its end is told, a skipped or cut one is not");
		const std::string Seen = Ev.substr(Ev.find("void SceneSeen(") == std::string::npos ? 0 : Ev.find("void SceneSeen("), 400);
		Check(Has(Seen, "StageReached(Part, Key);") && Has(Seen, "GStage = At;"), "once a launch, and the step the player is at stays");
	}
	std::printf("skip hold tests: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
