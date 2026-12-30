// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The first picture of play after a scene (LGCore/LGViewAfter.h): the lens at its own distance behind Arin, he and the view turned to the
// goal, whoever speaks in the frame if that can be, nobody between the lens and him; and he keeps his back to the lens when a voice in
// play calls him. Then that the game asks it (LGChapter.cpp, LGCameraGuard.cpp, LGLookTour.cpp).
// Run by Tests/run-tests.sh: view-after-tests <ue5>.
#include "LGCore/LGViewAfter.h"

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

namespace V = LGCore::ViewAfter;

namespace
{
	std::vector<V::FTry> All()
	{
		std::vector<V::FTry> T(V::NumOffs);
		for (int I = 0; I < V::NumOffs; ++I) T[static_cast<size_t>(I)].OffDeg = V::Offs[I];
		return T;
	}
	float Pick(const std::vector<V::FTry>& T) { return T[static_cast<size_t>(V::Best(T.data(), static_cast<int>(T.size())))].OffDeg; }
	std::string Read(const std::string& Path)
	{
		std::ifstream F(Path);
		std::stringstream S;
		S << F.rdbuf();
		return S.str();
	}
	std::string Body(const std::string& Src, const std::string& Head)
	{
		const size_t A = Src.find(Head), B = A == std::string::npos ? A : Src.find("\n}\n", A);
		return B == std::string::npos ? std::string() : Src.substr(A, B - A);
	}
	bool Has(const std::string& Text, const char* What) { return Text.find(What) != std::string::npos; }
	// the lens as LookToGoal has it for one angle, a person at (Ahead, Right) of Arin along the way to the goal
	void See(float OffDeg, float Ahead, float Right, bool& bBefore, bool& bClose)
	{
		const float A = OffDeg * 3.14159265f / 180.f, C = std::cos(A), S = std::sin(A), Shoulder = 72.f;
		// (his own way along x, his right along y; the view turned by the angle)
		const float LensX = -V::ArmCm * C - Shoulder * S, LensY = -V::ArmCm * S + Shoulder * C;
		const float Dx = Ahead - LensX, Dy = Right - LensY;
		V::Person(Dx * C + Dy * S, -Dx * S + Dy * C, V::ArmCm, -Shoulder, bBefore, bClose);
	}
}

int main(int Argc, char** Argv)
{
	const std::string Ue5 = Argc > 1 ? Argv[1] : "..";

	// ---------------------------------------------------------------- the angle
	{
		std::vector<V::FTry> T = All();
		Check(Pick(T) == 0.f, "nothing in the way: straight at the goal");
		T[0].Arm = 120.f;
		Check(std::fabs(Pick(T)) > 0.f && std::fabs(Pick(T)) <= V::EdgeDeg, "a wall behind him: a little round it, the goal still in the picture");
		for (V::FTry& K : T) K.Arm = 120.f;
		Check(Pick(T) == 0.f, "walls on every side: straight at the goal again");
		T = All();
		T[0].Before = 1; T[1].Before = 1; T[2].Close = 1;
		Check(std::fabs(Pick(T)) > 10.f && std::fabs(Pick(T)) <= V::EdgeDeg, "somebody stands before him: past them");
		T = All();
		for (V::FTry& K : T) { K.bVoice = true; K.VoiceDeg = 58.f; }
		const float Side = Pick(T);
		Check(Side > 0.f && Side <= V::EdgeDeg && std::fabs(V::Turn(Side, 58.f)) <= V::EdgeDeg, "who speaks stands to the right: both in the picture, he and the goal");
		for (V::FTry& K : T) K.VoiceDeg = 170.f;
		Check(Pick(T) == 0.f, "who speaks stands behind the lens: the goal it is");
		T = All();
		for (V::FTry& K : T) if (std::fabs(K.OffDeg) <= V::EdgeDeg) K.Before = 1;
		Check(std::fabs(Pick(T)) > V::EdgeDeg, "a row of people before every view of the goal: rather him without it than their backs");
	}
	Check(V::ShortCm > 230.f && V::ShortCm < V::ArmCm && V::TalkBackCm > 200.f, "no lens nearer than two metres to his head is taken for a good one");
	Check(std::fabs(V::Turn(170.f, -170.f) - 20.f) < 1e-3f && std::fabs(V::Turn(-6.4f, -149.f) + 142.6f) < 1e-3f && std::fabs(V::Turn(10.f, 730.f)) < 1e-3f, "the short way round");

	// ---------------------------------------------------------------- who stands before him
	{
		bool bB = false, bC = false;
		See(0.f, -150.f, 0.f, bB, bC);
		Check(bB || bC, "a man on the line from the lens to him is in the way");
		See(0.f, 300.f, 0.f, bB, bC);
		Check(!bB && !bC, "one before Arin is not");
		See(0.f, -380.f, 60.f, bB, bC);
		Check(!bB && !bC, "nor one behind the lens");
		See(0.f, -220.f, 90.f, bB, bC);
		Check(bB || bC, "a back a metre before the lens fills the picture (part 13, 106)");
		int Free = 0;
		for (const float O : V::Offs) { See(O, -150.f, 40.f, bB, bC); Free += !bB && !bC; }
		Check(Free > 0, "round one man there is always a way");
	}

	// ---------------------------------------------------------------- the goal behind his own body (part 12, 23, 33 and 41)
	{
		// the goal Ahead of him along the way to it, the view turned by the angle: hidden by him or not
		float Shoulder = 72.f;
		const auto Hid = [&Shoulder](float OffDeg, float Ahead)
		{
			const float A = OffDeg * 3.14159265f / 180.f, C = std::cos(A), S = std::sin(A);
			const float LensX = -V::ArmCm * C - Shoulder * S, LensY = -V::ArmCm * S + Shoulder * C, Dx = Ahead - LensX, Dy = -LensY;
			return V::Behind(Dx * C + Dy * S, -Dx * S + Dy * C, V::ArmCm, -Shoulder);
		};
		const auto View = [&](float Ahead)
		{
			std::vector<V::FTry> T = All();
			for (V::FTry& K : T) K.bBehind = Hid(K.OffDeg, Ahead);
			return Pick(T);
		};
		for (const float Ahead : { 330.f, 570.f })
		{
			Check(Hid(0.f, Ahead), "a ring to pull a few metres before him lies on his own back");
			const float O = View(Ahead);
			Check(!Hid(O, Ahead) && O != 0.f && std::fabs(O) <= V::EdgeDeg, "the lens goes a little round it: the ring clear of him and well in the picture");
		}
		for (const float Ahead : { 1130.f, 2800.f }) Check(!Hid(0.f, Ahead) && View(Ahead) == 0.f, "far off it stands clear of him by itself, and the lens straight behind");
		// (part 12's beast, 16.2 m off at the start of its fight, the lens nearer his line: nobody turns the view away from it)
		Shoulder = 50.f;
		Check(!Hid(0.f, 1620.f) && View(1620.f) == 0.f && Hid(0.f, 330.f) && !Hid(View(330.f), 330.f), "with a narrower shoulder too: far things straight on, near ones cleared");
		Check(!V::Behind(200.f, -72.f, V::ArmCm, -72.f), "nor is anything behind him that stands nearer than he does");
		std::vector<V::FTry> T = All();
		for (V::FTry& K : T) { K.bBehind = std::fabs(K.OffDeg) < 5.f; K.Before = std::fabs(K.OffDeg) > 5.f; }
		Check(Pick(T) == 0.f, "and nobody's back is put before the lens for it");
	}

	// ---------------------------------------------------------------- where the way arrow points (ALGChapterDirector::MarkGoal)
	{
		Check(V::GoalZ(0.f, -5552.f) == -5552.f, "the lake lies 56 m under the map's 0: a place there is at his height, not in the sky (part 12, 22 and 51)");
		Check(V::GoalZ(-5648.f, -5552.f) == -5648.f && V::GoalZ(0.f, 210.f) == 0.f && V::GoalZ(0.f, -90.f) == 0.f, "a goal with a height near his keeps it, and on the ground of the map nothing changes");
		// the places Arin stands at in part 4 (the bridge, the gap, the stair, the ring) and in the halls of parts 3, 5 and 7, whose
		// goals have no height in the data: the way is straight ahead, and so points the arrow (it lay at the foot of the picture, pointing down)
		for (const float His : { 698.f, 1598.f, 2806.f, 3339.f, 5751.f, -358.f, -529.f, -502.f, 282.f, 1699.f }) Check(V::GoalZ(0.f, His) == His, "a goal without a height is at his own, " + std::to_string(static_cast<int>(His)) + " cm up");
		// a jump moves no mark: he stands at 96 (the village, a floor at 0), -358 (the kiln) and 282, and goes up 215 cm (the held jump), 430 (two)
		for (const float Foot : { 96.f, -358.f, 282.f, -5552.f })
			for (const float Up : { 0.f, 160.f, 215.f, 430.f })
				Check(V::GoalZ(0.f, V::StoodZ(Foot, Foot + Up, Up > 0.f)) == V::GoalZ(0.f, Foot), "a goal's mark stays where it is while he jumps, from " + std::to_string(static_cast<int>(Foot)) + ", " + std::to_string(static_cast<int>(Up)) + " up");
		Check(V::StoodZ(96.f, 400.f, false) == 400.f && V::StoodZ(NAN, 400.f, true) == 400.f, "and where he lands, or begins in the air, is his height");
		Check(V::GoalZ(-1450.f, -1000.f) == -1450.f, "a goal that has a height keeps it");
		// part 12's way back over the water: it begins at 0, -438.7 where he stands beside Jorn, and ends at 0, -431
		Check(V::OnTheWay(0.f, 770.f, 770.f), "at its first edge: the far end is where it leads");
		Check(V::OnTheWay(400.f, 380.f, 770.f), "in a dash over the water too");
		Check(!V::OnTheWay(900.f, 1600.f, 770.f), "and from afar the place it begins at");
	}

	// ---------------------------------------------------------------- a voice in play
	{
		Check(std::fabs(V::TurnTo(40.f, 0.f, 0.f) - 40.f) < 1e-3f, "to a voice before him he turns whole");
		Check(std::fabs(std::fabs(V::Turn(-6.4f, V::TurnTo(-149.f, -6.4f, -6.4f))) - V::BackDeg) < 1e-2f, "to one behind the lens over his shoulder: never his face into the lens (part 12, 19)");
		Check(V::Turn(0.f, V::TurnTo(175.f, 0.f, -20.f)) < 0.f && V::Turn(0.f, V::TurnTo(-175.f, 0.f, 20.f)) > 0.f, "straight behind: the side he is turned to already, no wavering");
		Check(std::fabs(V::TurnTo(100.f, 0.f, 170.f) - 100.f) < 1e-3f, "a player who looks him in the face keeps it so");
		float Now = 0.f;
		for (int I = 0; I < 200; ++I) Now += 0.1f * V::Turn(Now, V::TurnTo(-149.f, -6.4f, Now));
		Check(std::fabs(V::Turn(-6.4f, Now)) < V::BackDeg + 0.5f, "and there he stands still");
	}

	// ---------------------------------------------------------------- the game asks it
	const std::string P = Ue5 + "/LastGod/Source/LastGod/Private/", Ch = Read(P + "LGChapter.cpp"), Cam = Read(P + "LGCameraGuard.cpp"), Tour = Read(P + "LGLookTour.cpp");
	const std::string End = Body(Ch, "void ALGChapterDirector::EndSequence(bool bSkipped)"), After = Body(Ch, "void ALGChapterDirector::ViewAfterScene()"), Look = Body(Ch, "bool ALGChapterDirector::LookToGoal()");
	const std::string Tick = Body(Ch, "void ALGChapterDirector::Tick(float DeltaSeconds)"), Talk = Body(Cam, "float ULGCameraGuard::TalkFrame("), Turn = Body(Ch, "void ALGChapterDirector::TurnArinToSpeaker(float Dt)");
	Check(Has(Cam, "TEXT(\"lg.ViewAfter\"), 1,"), "lg.ViewAfter is on");
	Check(Has(End, "bViewAfter = bWasPlaying && LGUE3::ViewAfterOn();") && Has(End, "bViewKeepsYaw = bFaceAfter;"), "each scene's end asks for it, and a scene whose data says where he looks keeps that");
	Check(Has(Tick, "ON_SCOPE_EXIT { ViewAfterScene(); };"), "in the tick the scene ends in, once the next beat and its goal are there: the first picture has it");
	Check(Has(After, "BlendTimeToGo = 0.f") && Has(After, "SetGameCameraCutThisFrame()") && Has(After, "LookToGoal()") && Has(After, "if (!bViewAfter || bNextAfterScene) return;"), "a cut, no flight; none before a scene that follows on a scene");
	Check(Has(Look, "GetObjectiveTarget(At)") && Has(Look, "GetGoal(At, Kind)") && Has(Look, "PendingSpawns") && Has(Look, "VA::Best(") && Has(Look, "SetControlRotation(FRotator(VA::PitchDeg, Way + Take.OffDeg, 0.f))"), "the arrow's goal, or the foes to come");
	Check(Has(Look, "if (bGoal) T.bBehind = VA::Behind("), "it is asked whether his own body hides the goal");
	{
		const std::string Mode = Read(P + "LGGameMode.cpp"), Mark = Body(Ch, "bool ALGChapterDirector::MarkGoal(");
		Check(Has(Mark, "Sea->MarkGoal(InOutAt, Kind)") && Has(Mark, "LGCore::ViewAfter::GoalZ("), "what a player is shown is asked apart from what the test player does");
		Check(Has(Body(Mode, "bool ALGGameMode::GetObjectiveTarget("), "&& Director->MarkGoal(Out, Kind);") && Has(Look, "(GetGoal(At, Kind) && MarkGoal(At, Kind))"), "the arrow and the view after a scene ask it");
		Check(Has(Mark, "ViewAfter::StoodZ(StoodZ, static_cast<float>(Hero->GetActorLocation().Z), Hero->GetCharacterMovement()->IsFalling())") && Has(Tick, "StoodZ = LGCore::ViewAfter::StoodZ(StoodZ,"), "the goal's height is measured from where he last stood, kept every frame");
		Check(!Has(Read(P + "LGChapterBot.cpp"), "MarkGoal("), "and the test player goes where it went");
		// the prompt stands only where the press counts: both measure the same place with the same reach
		const std::string Ask = Body(Ch, "FText ALGChapterDirector::GetPrompt() const"), Do = Body(Ch, "bool ALGChapterDirector::Interact(ALGCharacter* Hero)"), In = "FVector::Dist2D(Hero->GetActorLocation(), Js(X, Z)) > R * 100.0) return ";
		Check(Has(Ask, ("Num2(Until, TEXT(\"interact\"), X, Z, &R) && " + In + "FText::GetEmpty();").c_str()) && Has(Do, (In + "false;").c_str()) && Has(Ask, "\n\treturn Prompt;"), "a prompt to use something is shown within its reach and nowhere else");
		Check(Has(Body(Mode, "FText ALGGameMode::GetPrompt() const"), "if (IsDirected()) return Director->GetPrompt();"), "and everybody who shows or reads it asks there");
	}
	Check(Has(Talk, "bWant = D && D->OnlyListens() && SincePlay > VA::TalkWaitS;") && !Has(Talk, "Axis * 170.f"), "a line said in play leaves the lens the player's while there is anything to do");
	Check(Has(Turn, "LGCore::ViewAfter::TurnTo("), "he keeps his back to the lens when he is called");
	Check(Has(Tour, "if (!D->InCutscene()) D->LookToGoal();"), "and the look tour comes to a beat with its face to the goal");
	std::printf("view after: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
