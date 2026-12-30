// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// QA: the look tour (LGCore/LGLookPlan.h, LGLookTour.cpp, Tools/look_tour.py): pictures of named moments of a part,
// all of a part's in one run. The plan of a stop played frame by frame, then the wiring.
#include "LGCore/LGLookPlan.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <random>
#include <sstream>
#include <string>
#include <vector>

using namespace LGCore::Looks;

static int GChecks = 0, GFailed = 0;
static void Check(bool bOk, const std::string& What)
{
	++GChecks;
	if (!bOk) { ++GFailed; std::printf("FAIL %s\n", What.c_str()); }
}
static std::string ReadFile(const std::string& P) { std::ifstream F(P, std::ios::binary); std::stringstream S; S << F.rdbuf(); return S.str(); }
static bool Has(const std::string& Text, const std::string& Part) { return Text.find(Part) != std::string::npos; }

static FLook At(EClock C, float S) { FLook L; L.Clock = C; L.At = S; return L; }
static FLook Line(const char* Id, float S) { FLook L = At(EClock::Line, S); L.Line = Id; return L; }

// a scene as the game runs it: it starts at Starts, lasts Lasts, its lines at their seconds; play before and after it
struct FMovie
{
	float Starts = 0.2f, Lasts = 12.f;
	struct FSaid { float At, For; std::string Id; };
	std::vector<FSaid> Lines;       // in scene seconds, or in play seconds after it when over its end
	bool bScene = true;

	FNow Now(float T) const
	{
		FNow N;
		N.bScene = bScene && T >= Starts && T < Starts + Lasts;
		N.SceneT = N.bScene ? T - Starts : 0.f;
		N.PlayT = !bScene ? T : T < Starts ? T : T < Starts + Lasts ? Starts : T - Lasts;
		for (const FSaid& S : Lines)
		{
			const float From = (bScene ? Starts : 0.f) + S.At;
			if (T >= From && T < From + S.For) { N.Line = S.Id; N.LineT = T - From; }
		}
		return N;
	}
};

struct FShot { int Look = -1; float T = 0.f; int LensFor = 0; };
struct FPlayed { std::vector<FShot> Shots; std::vector<std::pair<int, float>> Placed; float Over = -1.f; int LensFrames = 0, Overlaps = 0; };

// plays a stop to its end, the lens' unbroken run before each picture counted
static FPlayed Play(FStop& S, const FMovie& M, float Dt = 1.f / 30.f, float Most = 600.f)
{
	FPlayed Out;
	int Lens = -1, LensFor = 0;
	for (float T = 0.f; T < Most; T += Dt)
	{
		const FStep St = S.Step(M.Now(T), Dt);
		if (St.Lens >= 0) { LensFor = St.Lens == Lens ? LensFor + 1 : 1; ++Out.LensFrames; }
		else LensFor = 0;
		Lens = St.Lens;
		if (St.Place >= 0) Out.Placed.push_back({ St.Place, T });
		if (St.Take >= 0)
		{
			Out.Shots.push_back({ St.Take, T, LensFor });
			if (S.Looks[St.Take].bLens != (St.Lens == St.Take)) ++Out.Overlaps;
		}
		if (St.bOver) { Out.Over = T; break; }
	}
	return Out;
}

// the first pictures of part 12: 21 of 103 said "goes through Cube" (the lake's ice) or the boat's box of somebody who only
// knelt or sat there. Named is what a player sees him go through
// a beat jumped to begins where the beats before it brought Arin (part 12's own beats, their places as the data has them)
static void TestBegins()
{
	const auto M = [](double X, double Z) { FMark O; O.bHas = true; O.X = X; O.Z = Z; return O; };
	const FMark No;
	const auto Is = [](const FMark& A, double X, double Z) { return A.bHas && A.X == X && A.Z == Z; };
	// ice1 (the shore, until strike s1), ice2, ice3, ice4, wind (seconds), nobody (to the first boat), boat1
	const std::vector<FStretch> Ice = { { No, M(-10, -321), No, M(-15.2, -311) }, { No, M(-6, -326), No, No }, { No, M(-10.5, -331), No, No }, { No, M(-5, -336), No, No }, { No, No, No, No }, { No, M(-7, -342), No, No }, { No, No, No, M(-7, -342) } };
	Check(Is(BeginsAt(Ice, 0), -15.2, -311), "the first strike's beat: from the shore, its own checkpoint");
	Check(Is(BeginsAt(Ice, 1), -10, -321) && Is(BeginsAt(Ice, 2), -6, -326) && Is(BeginsAt(Ice, 3), -10.5, -331), "each strike's beat: from the mark struck before it");
	Check(Is(BeginsAt(Ice, 5), -5, -336), "a beat of seconds moves nobody: from the last mark still");
	// count (its checkpoint on the shore), way (dashed over to the bow), hands (its scene places him at the bow), kindle (a fire to
	// use), goodbye (its scene, the bow), back (over to the shore)
	const std::vector<FStretch> Boat = { { No, No, No, M(0.2, -430.4) }, { No, M(-0.32, -438.7), No, No }, { M(-0.32, -438.7), No, No, No }, { No, M(0, -440.25), No, No }, { M(-0.32, -438.7), No, No, No }, { No, M(0, -431), No, No } };
	Check(Is(BeginsAt(Boat, 1), 0.2, -430.4) && Is(BeginsAt(Boat, 2), -0.32, -438.7) && Is(BeginsAt(Boat, 3), -0.32, -438.7) && Is(BeginsAt(Boat, 5), -0.32, -438.7) && Is(BeginsAt(Boat, 6), 0, -431), "the boat's beats: on the boat, and back on the shore after them");
	Check(!BeginsAt({}, 0).bHas && !BeginsAt({ {}, {} }, 1).bHas, "nowhere to go by: he stays where he is");
}

static void TestThrough()
{
	Check(ThroughSeen(true, false, 0.f, 0.f) && ThroughSeen(true, false, 0.3f, 4.f), "a wall, or a steep rock: named");
	Check(!ThroughSeen(true, false, 1.f, 2.f) && !ThroughSeen(true, false, 0.95f, 11.f), "the ground he kneels on, his knee a few cm in it: not");
	Check(ThroughSeen(true, false, 1.f, 40.f), "40 cm of him under the ice: named");
	Check(!ThroughSeen(false, false, 0.f, 50.f) && !ThroughSeen(true, true, 0.f, 50.f), "a blocker nobody sees, the box in place of a boat's shape: not");
}

static void TestPlan()
{
	const float Dt = 1.f / 30.f;
	FMovie M;
	M.Lines = { { 0.25f, 3.f, "one" }, { 5.f, 2.f, "two" }, { 9.f, 2.5f, "three" } };
	// the player's view at three seconds of a scene: each on the first frame at or past its second, once, in order
	{
		FStop S;
		S.Looks = { At(EClock::Scene, 1.f), At(EClock::Scene, 4.f), At(EClock::Scene, 9.5f) };
		const FPlayed P = Play(S, M);
		Check(P.Shots.size() == 3, "three looks, three pictures");
		for (size_t I = 0; I < P.Shots.size() && I < 3; ++I)
			Check(P.Shots[I].Look == static_cast<int>(I) && P.Shots[I].T - M.Starts >= S.Looks[I].At - 1e-3f && P.Shots[I].T - M.Starts < S.Looks[I].At + Dt + 1e-3f, "each on the first frame at its second of the scene");
		Check(P.LensFrames == 0 && P.Placed.empty(), "the player's own view: no lens stood, nobody placed");
		Check(P.Over >= 0.f && P.Over < M.Starts + 9.5f + 2.f * Dt, "the stop is over with its last picture, the scene's rest is not waited for");
	}
	// the same second asked for four times: one a frame, in the file's order
	{
		FStop S;
		S.Looks = { At(EClock::Scene, 3.f), At(EClock::Scene, 3.f), At(EClock::Scene, 3.f), At(EClock::Scene, 3.f) };
		const FPlayed P = Play(S, M);
		bool bOrder = P.Shots.size() == 4;
		for (size_t I = 0; I < P.Shots.size(); ++I) bOrder &= P.Shots[I].Look == static_cast<int>(I) && P.Shots[I].T - M.Starts < 3.f + 4.5f * Dt;
		Check(bOrder, "four looks at one second: four frames, one after the other");
	}
	// a lens of its own: up 8 frames before, down with the picture, the picture at its second
	{
		FStop S;
		S.Looks = { At(EClock::Scene, 6.f), At(EClock::Scene, 2.f) };
		S.Looks[0].bLens = true;
		const FPlayed P = Play(S, M);
		Check(P.Shots.size() == 2 && P.Shots[0].Look == 1 && P.Shots[1].Look == 0, "the earlier second first, whatever the file's order");
		Check(P.Shots.size() == 2 && P.Shots[1].LensFor == LensFrames + 1 && P.LensFrames == LensFrames + 1, "a look's own lens stands 8 frames before its picture, and no frame more");
		Check(P.Shots.size() == 2 && std::fabs(P.Shots[1].T - M.Starts - 6.f) < 1.5f * Dt, "and the picture is still of its second");
		Check(P.Overlaps == 0, "a picture is of its own look's lens");
	}
	// two lenses at one second: the second one stands once the first is done
	{
		FStop S;
		S.Looks = { At(EClock::Scene, 5.f), At(EClock::Scene, 5.f) };
		S.Looks[0].bLens = S.Looks[1].bLens = true;
		const FPlayed P = Play(S, M);
		Check(P.Shots.size() == 2 && P.Shots[0].LensFor == LensFrames + 1 && P.Shots[1].LensFor == LensFrames + 1 && P.Shots[1].T - M.Starts < 5.f + (LensFrames + 2) * Dt + 1e-3f, "two lenses at one second: one after the other, each settled, a third of a second late at the most");
	}
	// at the scene's first frame
	{
		FStop S;
		S.Looks = { At(EClock::Scene, 0.f) };
		S.Looks[0].bLens = true;
		const FPlayed P = Play(S, M);
		Check(P.Shots.size() == 1 && P.Shots[0].T - M.Starts <= (LensFrames + 1) * Dt + 1e-3f, "a lens at second 0: as soon as it has settled");
	}
	// a place for Arin: put there once, the picture 1.2 s later, in play
	{
		FStop S;
		S.Looks = { At(EClock::Play, 2.f), At(EClock::Play, 0.f) };
		S.Looks[0].bPlace = S.Looks[1].bPlace = true;
		const FPlayed P = Play(S, M);
		Check(P.Shots.size() == 2 && P.Placed.size() == 2, "each place taken once");
		bool bOk = P.Shots.size() == 2 && P.Placed.size() == 2;
		for (size_t I = 0; bOk && I < 2; ++I) bOk = P.Placed[I].first == P.Shots[I].Look && P.Shots[I].T - P.Placed[I].second >= PlaceSeconds - 1e-3f && P.Shots[I].T >= M.Starts + M.Lasts;
		Check(bOk, "the picture 1.2 s after he stands there, never in the scene");
	}
	// spoken lines: from the moment the line is said, past its end too
	{
		FStop S;
		S.Looks = { Line("two", 1.f), Line("two", 3.5f), Line("three", 0.f) };
		const FPlayed P = Play(S, M);
		Check(P.Shots.size() == 3 && std::fabs(P.Shots[0].T - M.Starts - 6.f) < 1.5f * Dt, "one second into a line");
		Check(P.Shots.size() == 3 && std::fabs(P.Shots[1].T - M.Starts - 8.5f) < 2.5f * Dt && P.Shots[1].Look == 1, "3.5 s after a line of 2 s began: counted on past its end");
		Check(P.Shots.size() == 3 && std::fabs(P.Shots[2].T - M.Starts - 9.f) < 1.5f * Dt, "the frame a line begins");
	}
	// what cannot come is given up with its reason, and the rest is still taken
	{
		FStop S;
		S.Looks = { At(EClock::Scene, 14.f), At(EClock::Scene, 3.f), At(EClock::Play, 1.f), Line("nobody", 0.f) };
		const FPlayed P = Play(S, M);
		Check(P.Shots.size() == 2 && P.Shots[0].Look == 1 && P.Shots[1].Look == 2, "a second past the scene's end keeps nothing else from being taken");
		Check(Has(S.Looks[0].Missed, "the scene was over at 1") && S.Looks[0].bDone, "and says how long the scene was: " + S.Looks[0].Missed);
		Check(S.Looks[3].Missed == "its line was not said" && P.Over > LineWaitSeconds && P.Over < LineWaitSeconds + M.Lasts + 2.f, "a line nobody says is waited for 45 s of play");
	}
	{
		FMovie None;
		None.bScene = false;
		FStop S;
		S.Looks = { At(EClock::Scene, 3.f), At(EClock::Play, 3.f) };
		const FPlayed P = Play(S, None);
		Check(P.Shots.empty() && S.Looks[0].Missed == "no scene ran" && P.Over < NoSceneSeconds + 1.f, "a scene that never starts is given up after 6 s");
		FStop Open;
		Open.bOpensOnScene = false;
		Open.Looks = { At(EClock::Scene, 3.f), At(EClock::Play, 5.f) };
		const FPlayed Q = Play(Open, None);
		Check(Q.Shots.size() == 2 && std::fabs(Q.Shots[0].T - 3.f) < 1.5f * Dt && std::fabs(Q.Shots[1].T - 5.f) < 1.5f * Dt, "a beat without a scene: its seconds are the play's");
	}
	// a look got ready as the scene ends: not a picture of the play after it
	{
		FStop S;
		S.Looks = { At(EClock::Scene, 11.7f), At(EClock::Scene, 12.05f) };
		S.Looks[1].bLens = true;
		const FPlayed P = Play(S, M);
		Check(P.Shots.size() == 1 && P.Shots[0].Look == 0 && Has(S.Looks[1].Missed, "the scene was over at"), "no picture of the play passed off as the scene's last frame");
	}
	// from the last foe's fall on, into the scene of the beat after it; nobody falls: given up, and the run goes on
	{
		FStop S;
		S.bOpensOnScene = false;
		S.bPatient = true;
		S.Looks = { At(EClock::Down, 0.5f), At(EClock::Down, 6.f), At(EClock::Down, 2.f) };
		std::vector<float> When(3, -1.f);
		for (float T = 0.f; T < 200.f; T += Dt)
		{
			FNow N;
			N.PlayT = T;
			N.DownT = T < 90.f ? -1.f : T - 90.f;
			N.bScene = T > 94.f;
			const FStep St = S.Step(N, Dt);
			if (St.Take >= 0) When[St.Take] = T - 90.f;
			if (St.bOver) break;
		}
		Check(std::fabs(When[0] - 0.5f) < 2.f * Dt && std::fabs(When[1] - 6.f) < 2.f * Dt && std::fabs(When[2] - 2.f) < 2.f * Dt, "half a second, 2 and 6 s after a boss of 90 s fell, the scene after it running by then");
		FMovie Fight;
		Fight.bScene = false;
		FStop Never;
		Never.bOpensOnScene = false;
		Never.Looks = { At(EClock::Down, 1.f) };
		const FPlayed P = Play(Never, Fight);
		Check(P.Shots.empty() && P.Over > 0.f && P.Over < StopPastSeconds + 2.f && Has(Never.Looks[0].Missed, "given up"), "without the bot nobody falls: its stop is given up");
	}
	// with the bot nothing is given up for not having come yet
	{
		FStop S;
		S.bPatient = true;
		S.Looks = { Line("late", 0.5f), At(EClock::Scene, 2.f) };
		FMovie Long;
		Long.Starts = 200.f;
		Long.Lines = { { 60.f, 2.f, "late" } };
		const FPlayed P = Play(S, Long);
		Check(P.Shots.size() == 2 && P.Shots[0].Look == 1 && P.Shots[1].Look == 0 && S.Looks[0].Missed.empty(), "a scene after 200 s and a line a minute later are both taken");
	}
	// any stop ends, no frame has two pictures, no picture is early, a lens is always settled: 4,000 stops at random
	{
		std::mt19937 R(1050);
		auto F = [&R](float A, float B) { return std::uniform_real_distribution<float>(A, B)(R); };
		int Early = 0, Late = 0, Unsettled = 0, Open = 0, Twice = 0, Taken = 0, Missed = 0, Wrong = 0;
		for (int N = 0; N < 4000; ++N)
		{
			FMovie V;
			V.Starts = F(0.f, 1.5f);
			V.Lasts = F(2.f, 30.f);
			V.bScene = N % 5 != 0;
			for (int K = 0; K < 4; ++K) V.Lines.push_back({ F(0.f, V.Lasts + 4.f), F(0.5f, 4.f), "l" + std::to_string(K) });
			FStop S;
			S.bOpensOnScene = V.bScene;
			const int Num = 1 + static_cast<int>(R() % 7);
			for (int K = 0; K < Num; ++K)
			{
				FLook L = At(static_cast<EClock>(R() % 3), F(0.f, V.Lasts + 3.f));
				if (L.Clock == EClock::Line) { L.Line = "l" + std::to_string(R() % 5); L.At = F(0.f, 5.f); }
				L.bLens = R() % 3 == 0;
				L.bPlace = R() % 5 == 0;
				S.Looks.push_back(L);
			}
			const float Step = N % 2 ? 1.f / 30.f : 1.f / 60.f;
			const FPlayed P = Play(S, V, Step);
			if (P.Over < 0.f) ++Open;
			std::map<int, int> Seen;
			std::map<int, float> When;
			for (const FShot& Sh : P.Shots)
			{
				++Taken;
				if (++Seen[Sh.Look] > 1) ++Twice;
				const FLook& L = S.Looks[Sh.Look];
				const FNow At = V.Now(Sh.T);
				if (L.bLens && Sh.LensFor < LensFrames + 1) ++Unsettled;
				if (L.Clock == EClock::Scene && V.bScene && (!At.bScene || At.SceneT < L.At - 1e-2f)) ++Early;
				if (L.Clock == EClock::Play && (At.bScene || At.PlayT < L.At - 1e-2f)) ++Early;
				// (a picture waits for those before it only: each a lens' or a place's time at the most)
				if (L.Clock == EClock::Scene && V.bScene && At.SceneT > L.At + (PlaceSeconds + 0.4f) * static_cast<float>(Num)) ++Late;
			}
			for (int K = 0; K < Num; ++K)
			{
				if (!S.Looks[K].Missed.empty()) ++Missed;
				if (S.Looks[K].Missed.empty() == (Seen.count(K) == 0)) ++Wrong;
			}
		}
		Check(Open == 0, "4,000 random stops all end");
		Check(Twice == 0 && Wrong == 0, "every look has one picture or one reason, never both, never neither");
		Check(Early == 0 && Late == 0, "none before its second, none later than those before it need");
		Check(Unsettled == 0, "every lens has settled");
		Check(Taken > 8000 && Missed > 500, "and both kinds were played: " + std::to_string(Taken) + " pictures, " + std::to_string(Missed) + " given up");
	}
}

static void TestWiring(const std::string& Ue5)
{
	const std::string Src = Ue5 + "/LastGod/Source/LastGod";
	const std::string Tour = ReadFile(Src + "/Private/LGLookTour.cpp"), Chap = ReadFile(Src + "/Private/LGChapter.cpp"), ChapH = ReadFile(Src + "/Public/LGChapter.h");
	const std::string Cam = ReadFile(Src + "/Private/LGCameraManager.cpp"), Save = ReadFile(Src + "/Private/LGSave.cpp"), Tut = ReadFile(Src + "/Private/LGTutorial.cpp");
	Check(Has(Chap, "LGLookTour::Tick(this, Dt);") && Has(Chap, "if (LGLookTour::HoldsBeats()) return;"), "the director drives the tour, and holds each beat where it was started");
	Check(Has(Chap, "if (!LGLookTour::HoldsBeats() && A->TryGetObjectField(TEXT(\"travel\"), Travel) && Save)") && Has(Chap, "if (!LGLookTour::HoldsBeats() && A->HasField(TEXT(\"end\")) && Mode)"), "a look at a part's last scene does not leave the part");
	Check(Has(ChapH, "void TourExitBeat();") && Has(ChapH, "void TourPass(int32 To, TArray<uint8>& Did);") && Has(Chap, "void ALGChapterDirector::TourPass(int32 To, TArray<uint8>& Did)"), "a beat's exit scene can be started, and the arenas of the beats passed over are put up");
	{
		const size_t From = Chap.find("void ALGChapterDirector::TourPass("), To = Chap.find("\nbool ALGChapterDirector::IsStaging()");
		const std::string Pass = From != std::string::npos && To != std::string::npos && To > From ? Chap.substr(From, To - From) : std::string();
		Check(Has(Pass, "for (const char* Key : LGCore::Looks::Lasting)") && Has(Pass, "if (Left->Values.Num()) RunAction(Left);"), "a jump over a beat carries out what the beat leaves behind, through the game's own RunAction");
		Check(Has(Pass, "if (Did[I] & (1 << Side)) continue;") && Has(Pass, "Did[I] |= 1 << Side;") && Has(Tour, "D->TourPass(P.Beat, Run.Did);") && Has(Tour, "Run.Did[P.Beat] |= P.Kind == EStop::Exit ? 3 : 1;"), "each side of a beat once, a beat that was looked at with its own actions");
		Check(Has(Pass, "Key == TEXT(\"tethers\")) Left->SetStringField(TEXT(\"unlock\"), Key);"), "the chains come back; no other power is woken, no toast shown, nothing marked in the save");
		Check(Has(Pass, "P->TryGetBoolField(TEXT(\"stay\"), bStay) && bStay") && Has(Pass, "Left->SetArrayField(TEXT(\"wait\"), Stay);") && Has(Pass, "WaitPeople.Remove(Name);"), "who stays after a scene waits after a scene leapt over, who does not is gone");
	}
	const size_t Final = Cam.find("if (LGLookTour::Final(this, POV)) SetCameraCachePOV(POV);"), Audit = Cam.find("G->AuditFinal(POV);");
	Check(Final != std::string::npos && Audit != std::string::npos && Final > Audit, "a look's own lens is the last word on the view, after every rule and every record of the player's own");
	Check(Has(Save, "FParse::Value(C, TEXT(\"devLookTour=\"), Dir)"), "the tour saves in the bots' slot, never the player's");
	size_t Lists = 0;
	for (size_t I = Tut.find("TEXT(\"devLookTour=\")"); I != std::string::npos; I = Tut.find("TEXT(\"devLookTour=\")", I + 1)) ++Lists;
	Check(Lists == 2, "and plays without lessons (both lists of the tutorial)");
	Check(Tour.find("#if !UE_BUILD_SHIPPING") < Tour.find("namespace LGLookTourRun") && Has(Tour, "void LGLookTour::Tick(ALGChapterDirector*, float) {}") && Has(Tour, "bool LGLookTour::HoldsBeats() { return false; }"), "nothing of it is in a store build");
	Check(Has(ReadFile(Ue5 + "/Tools/shipping_strip_gate.py"), "\"LookTour:\""), "and the strip gate looks for it in the store's binary");
	Check(Has(Tour, "FScreenshotRequest::RequestScreenshot(Run.Dir / TEXT(\"shots\") / Name, A.bHud, false);"), "a picture with the words on the screen, unless the look says without");
	{
		const std::string Story = ReadFile(Src + "/Private/LGStoryTour.cpp");
		Check(Has(Story, "if (Root.IsValid() && Root->HasField(TEXT(\"seaY\")))") && Has(Story, "LGCore::Looks::BeginsAt(Way, I)") && Has(Tour, "TriggerAt(D->GetBeats(), From, X, Z, D->TourRoot())"), "part 12's beats begin there, the parts before it are looked at from where they always were");
		Check(Has(Tour, "D->TourHush();") && Has(ChapH, "void TourHush() { Queue.Reset(); EndCardLine(); }"), "the words of the beat it leaves are not under the next one's picture");
		Check(Has(Tour, "if (!D->InCutscene()) OntoDeck(W, A);"), "and a beat on a boat has him on its deck");
	}
	Check(Has(Tour, "if (LGCore::Looks::ThroughSeen(bDrawn, bBoxFor, ") && Has(Tour, "Rest.AddIgnoredComponent(Part);"), "what nobody sees him go through is stepped over, not named");
}

int main(int Argc, char** Argv)
{
	TestPlan();
	TestBegins();
	TestThrough();
	if (Argc > 1) TestWiring(Argv[1]);
	std::printf("look tour: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed == 0 ? 0 : 1;
}
