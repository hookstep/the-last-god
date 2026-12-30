// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the line camera's two-shot (LGCore/LGTwoShot.h): the scene audit, had the listener in the frame for 0 of 8
// Chapter I lines and 16 of 21 in the Rimegorge, the lying father off the screen for all of Arin's "Father! Don't die!".
// A spoken line with a listener is now filmed with both in the frame. This checks the rules on the scenes' own shapes
// (a standing pair, Arin kneeling over his lying father and the father answering, a boss, a wall on one side), a sweep
// of the gap between two people, 3000 random pairs whose every shot is projected again and judged here, and the wiring
// in ULGCameraGuard (the focal person as the first line's listener, the solo close-up only without a listener or a lens).
// Run by Tests/run-tests.sh: twoshot-tests <ue5>.
#include "LGCore/LGTwoShot.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <random>
#include <sstream>
#include <string>

namespace TS = LGCore::TwoShot;

static int GChecks = 0, GFailed = 0;
static void Check(bool bOk, const std::string& What)
{
	++GChecks;
	if (!bOk) { ++GFailed; std::printf("FAIL: %s\n", What.c_str()); }
}
static std::string ReadFile(const std::string& P) { std::ifstream F(P, std::ios::binary); std::stringstream S; S << F.rdbuf(); return S.str(); }
static bool Has(const std::string& Hay, const std::string& Needle) { return Hay.find(Needle) != std::string::npos; }
static std::string Body(const std::string& Src, const std::string& Sig)
{
	const size_t A = Src.find(Sig);
	if (A == std::string::npos) return std::string();
	const size_t B = Src.find("\n}\n", A);
	return Src.substr(A, B == std::string::npos ? std::string::npos : B - A);
}

static TS::V3 Dir(double YawDeg, double PitchDeg = 0.0)
{
	const double Y = TS::Rad(YawDeg), P = TS::Rad(PitchDeg);
	return { std::cos(P) * std::cos(Y), std::cos(P) * std::sin(Y), std::sin(P) };
}
// a body standing at Feet (cm), facing Yaw (its face pitched FacePitch), Size times a man's height
static TS::Body Standing(const TS::V3& Feet, double Yaw, double Size = 1.0, double FacePitch = 0.0)
{
	TS::Body B;
	B.Height = 180.0 * Size;
	B.Head = Feet + TS::V3{ 0, 0, 165.0 * Size };
	B.Chest = B.Head - TS::V3{ 0, 0, B.Height * 0.2 };
	B.Face = Dir(Yaw, FacePitch);
	B.Eye = B.Head + B.Face * (9.0 * Size) + TS::V3{ 0, 0, 3.0 * Size };
	return B;
}
static TS::Body Kneeling(const TS::V3& Feet, double Yaw, double FacePitch = -25.0)
{
	TS::Body B = Standing(Feet, Yaw, 1.0, FacePitch);
	B.Head.Z = Feet.Z + 112.0;
	B.Chest = B.Head - TS::V3{ 0, 0, 36.0 };
	B.Eye = B.Head + B.Face * 9.0 + TS::V3{ 0, 0, 3.0 };
	return B;
}
// lying propped on the hands: the head 45 cm up, the face turned FaceYaw and up by FacePitch
static TS::Body Lying(const TS::V3& HeadXY, double FaceYaw, double FacePitch = 40.0)
{
	TS::Body B;
	B.Head = { HeadXY.X, HeadXY.Y, 45.0 };
	B.Chest = B.Head - TS::V3{ 0, 0, 36.0 };
	B.Face = Dir(FaceYaw, FacePitch);
	B.Eye = B.Head + B.Face * 9.0;
	B.bLying = true;
	return B;
}

// the world of the tests: flat ground at Z 0, the lens at least 20 cm over it and 35 cm off either head; Wall: no lens
// on the +Y side
struct FWorld
{
	const TS::Body* S = nullptr;
	const TS::Body* L = nullptr;
	bool bWall = false;
	bool operator()(const TS::V3& Lens) const
	{
		if (Lens.Z < 20.0) return false;
		if (bWall && Lens.Y > 0.0) return false;
		for (const TS::Body* B : { S, L })
			if (TS::Len(Lens - B->Head) < 35.0 || TS::Len(Lens - B->Chest) < 35.0) return false;
		return true;
	}
};

// judges a shot here, by projecting again: every rule of LGTwoShot.h's head comment
static bool Judge(const TS::Body& S, const TS::Body& L, double Aspect, const TS::Shot& Sh, std::string& Why)
{
	double X, Y;
	auto In = [&](const TS::V3& P, double Lim, const char* What)
	{
		if (!TS::Project(P, Sh.Vw, Aspect, X, Y) || std::fabs(X) > Lim + 1e-6 || std::fabs(Y) > Lim + 1e-6) { Why = What; return false; }
		return true;
	};
	if (!In(S.Eye, TS::SpeakerFrame, "speaker's eyes out of the frame")) return false;
	if (!In(S.Crown(), TS::SpeakerFrame + 0.06, "speaker's crown out")) return false;
	if (!In(L.Head, TS::ListenerFrame, "listener's head out")) return false;
	if (!In(L.Crown(), TS::ListenerFrame + 0.06, "listener's crown out")) return false;
	if (L.bLying && !In(L.Chest, TS::ListenerFrame, "lying listener's chest out")) return false;
	if (TS::Toward(S, Sh.Vw.Lens) < TS::MinToward) { Why = "face turned from the lens"; return false; }
	if (TS::Span(S, Sh.Vw, Aspect) < TS::MinSpan) { Why = "face too small for the face check"; return false; }
	if (Sh.Vw.Pitch < TS::PitchMin - 1e-6 || Sh.Vw.Pitch > TS::PitchMax + 1e-6) { Why = "tilt out of the band"; return false; }
	if (Sh.Vw.Fov < TS::FovMin - 1e-6 || Sh.Vw.Fov > TS::FovMax + 1e-6) { Why = "lens out of the band"; return false; }
	return true;
}

int main(int Argc, char** Argv)
{
	const std::string Root = Argc > 1 ? Argv[1] : "..";
	const double Aspects[] = { 1.54, 2.22 };

	// ---- the rules agree with the face check they feed (LGCameraGuard R36FaceOk: 0.25 of the height, toward 0.2) ----
	Check(TS::MinSpan > 0.25 && TS::MinToward > 0.2, "the two-shot's face is over the face check's own lines (0.25, 0.2)");
	Check(TS::ListenerFrame <= 0.9, "the listener's head well inside the audit's frame (1.0)");
	Check(TS::PitchMin <= -30.0, "the tilt reaches down to a body on the ground");

	for (const double A : Aspects)
	{
		const std::string At = " (aspect " + std::to_string(A).substr(0, 4) + ")";
		// ---- a standing pair 2 m apart, face to face ----
		{
			const TS::Body S = Standing({ 0, 0, 0 }, 0.0), L = Standing({ 200, 0, 0 }, 180.0);
			FWorld World{ &S, &L };
			for (const double Side : { 1.0, -1.0 })
			{
				TS::Shot Sh;
				std::string Why;
				// (otherwise the clean single of the speaker)
				const bool bOk = TS::Best(S, L, A, Side, World, Sh);
				Check(!bOk || Judge(S, L, A, Sh, Why), "the standing pair's shot, if any, passes every rule: " + Why + At);
				Check(!bOk || Sh.bSide, "the standing pair's shot, if any, keeps the scene's side " + std::to_string(int(Side)) + At);
				Check(!bOk || Sh.Fore <= TS::ListenerWidthMax + 1e-6, "the standing pair: a two-shot only with the listener's back at most 15% of the frame, else the clean single (" + std::to_string(Sh.Fore).substr(0, 4) + ")" + At);
			}
			// a speaker 1.5 to 2 m from Arin, at any angle round him: never filmed past a back wider than 15% of the frame
			for (const double Gap : { 150.0, 160.0, 175.0, 200.0, 250.0 })
				for (const double Turn : { 0.0, 20.0, -20.0 })
				{
					const TS::Body S2 = Standing({ 0, 0, 0 }, Turn), L2 = Standing({ Gap, 0, 0 }, 180.0);
					FWorld W2{ &S2, &L2 };
					TS::Shot Sh;
					const bool bOk2 = TS::Best(S2, L2, A, 0.0, W2, Sh);
					Check(!bOk2 || std::fabs(Sh.SpX) <= TS::NearSpeakerXMax + 1e-6, "a speaker at talking distance: her face off the frame's edge, or the clean single" + At);
					Check(!bOk2 || Sh.Fore <= TS::ListenerWidthMax + 1e-6, "a speaker " + std::to_string(int(Gap)) + " cm from Arin, turned " + std::to_string(int(Turn)) + ": his back at most 15% of the frame, or the clean single" + At);
				}
			Check(TS::ForeWidth(0.0, 120.0, 300.0, 40.0, 1.0) > 0.4 && TS::ForeWidth(0.0, 400.0, 300.0, 40.0, 1.0) == 0.0 && TS::ForeWidth(1.2, 120.0, 300.0, 40.0, 1.0) < TS::ForeWidth(0.6, 120.0, 300.0, 40.0, 1.0),
				"the foreground width: a near back in the middle is wide, a listener behind the speaker is none, one at the edge is cut by it" + At);
		}
		// ---- the awakening: Arin kneels by his father and speaks first ("Father! Don't die!") ----
		{
			const TS::Body S = Kneeling({ 0, 0, 0 }, 0.0), L = Lying({ 75, 15, 0 }, 170.0);
			FWorld World{ &S, &L };
			TS::Shot Sh;
			std::string Why;
			const bool bOk = TS::Best(S, L, A, 0.0, World, Sh);
			Check(bOk, "Arin kneeling over his lying father has a two-shot" + At);
			Check(bOk && Judge(S, L, A, Sh, Why), "the awakening's first shot passes every rule: " + Why + At);
			double X, Y;
			Check(bOk && TS::Project(L.Chest, Sh.Vw, A, X, Y) && std::fabs(Y) <= TS::ListenerFrame, "the lying father's chest is in the frame, not only his head" + At);
			Check(bOk && Sh.Vw.Pitch <= 5.0, "the lens looks level or down onto the man on the ground" + At);
		}
		// ---- and the father answers from the ground ----
		{
			const TS::Body S = Lying({ 75, 15, 0 }, 170.0), L = Kneeling({ 0, 0, 0 }, 0.0);
			FWorld World{ &S, &L };
			TS::Shot Sh;
			std::string Why;
			const bool bOk = TS::Best(S, L, A, 0.0, World, Sh);
			Check(bOk, "the lying father speaking to the kneeling Arin has a two-shot" + At);
			Check(bOk && Judge(S, L, A, Sh, Why), "the father's line passes every rule: " + Why + At);
		}
		// ---- a boss (1.8 times a man) 4.5 m from Arin ----
		{
			const TS::Body S = Standing({ 0, 0, 0 }, 0.0, 1.8), L = Standing({ 450, 0, 0 }, 180.0);
			FWorld World{ &S, &L };
			TS::Shot Sh;
			std::string Why;
			const bool bOk = TS::Best(S, L, A, 0.0, World, Sh);
			Check(bOk, "a boss 4.5 m from Arin has a two-shot" + At);
			Check(bOk && Judge(S, L, A, Sh, Why), "the boss's shot passes every rule: " + Why + At);
		}
		// ---- a boss 7 m off: his size lets the lens stand behind Arin; Arin's own line to him that far cannot be a two-shot
		// (he faces the boss: any lens his face turns to has the boss behind it, or Arin's face under the face check's size)
		{
			const TS::Body Boss = Standing({ 0, 0, 0 }, 0.0, 1.8), Ar = Standing({ 700, 0, 0 }, 180.0);
			FWorld W1{ &Boss, &Ar }, W2{ &Ar, &Boss };
			TS::Shot Sh;
			std::string Why;
			const bool bOk = TS::Best(Boss, Ar, A, 0.0, W1, Sh);
			Check(bOk && Judge(Boss, Ar, A, Sh, Why), "a boss 7 m from Arin: a two-shot over Arin's shoulder " + Why + At);
			Check(!TS::Best(Ar, Boss, A, 0.0, W2, Sh), "Arin's line to a boss 7 m ahead of him: no two-shot (the solo close-up, logged)" + At);
		}
		// ---- a wall on the scene's side: the other side, not a lens in the wall (2.8 m: past the talking distance's clean single) ----
		{
			const TS::Body S = Standing({ 0, 0, 0 }, 0.0), L = Standing({ 280, 0, 0 }, 180.0);
			FWorld World{ &S, &L, true };
			TS::Shot Sh;
			std::string Why;
			const bool bOk = TS::Best(S, L, A, 1.0, World, Sh);
			Check(bOk && Sh.Vw.Lens.Y <= 0.0, "a wall on the scene's side: the shot from the open side" + At);
			Check(bOk && Judge(S, L, A, Sh, Why), "the open side's shot passes every rule: " + Why + At);
		}
		// ---- nothing clear anywhere: no shot (the solo close-up stays) ----
		{
			const TS::Body S = Standing({ 0, 0, 0 }, 0.0), L = Standing({ 200, 0, 0 }, 180.0);
			TS::Shot Sh;
			Check(!TS::Best(S, L, A, 0.0, [](const TS::V3&) { return false; }, Sh), "no clear lens: no two-shot" + At);
		}
	}

	// ---- the gap between a pair face to face, 0.6 to 14 m: where a two-shot holds both at the face check's size ----
	double Reach = 0.0;
	bool bHole = false, bFar = false;
	for (double Gap = 0.6; Gap <= 14.01; Gap += 0.2)
	{
		const TS::Body S = Standing({ 0, 0, 0 }, 0.0), L = Standing({ Gap * 100.0, 0, 0 }, 180.0);
		FWorld World{ &S, &L };
		TS::Shot Sh;
		const bool bOk = TS::Best(S, L, 1.54, 0.0, World, Sh);
		if (bOk && Reach + 0.21 < Gap && Reach > 0.0) { bHole = true; std::printf("two-shot hole: none from %.1f to %.1f m\n", Reach, Gap); }
		if (bOk) Reach = Gap;
		if (bOk && Gap > TS::FarGapM + 0.01) bFar = true;
	}
	Check(Reach >= 4.0, "face to face, a two-shot up to 4 m apart or more (measured " + std::to_string(Reach) + " m)");
	Check(!bHole, "no gap under the reach without a two-shot");
	Check(!bFar, "FarGapM is the measured limit: no two-shot past it");
	std::printf("two-shot reach, a pair face to face: %.1f m\n", Reach);

	// ---- 3000 random pairs: gap 0.8 .. 5 m, each turned to the other within 50 degrees, sizes 0.9 .. 2, some lying ----
	std::mt19937 Rng(1049);
	std::uniform_real_distribution<double> U(0.0, 1.0);
	int Found = 0, Judged = 0, Pairs = 0, LyingPairs = 0, LyingFound = 0, Singles = 0, TalkFound = 0;
	std::string FirstWhy;
	for (int I = 0; I < 3000; ++I)
	{
		const double Gap = 80.0 + U(Rng) * 420.0, Yaw = U(Rng) * 360.0;
		const TS::V3 To = Dir(Yaw) * Gap;
		const double Size = U(Rng) < 0.2 ? 1.2 + U(Rng) * 0.8 : 0.9 + U(Rng) * 0.2;
		const bool bSLie = U(Rng) < 0.12, bLLie = !bSLie && U(Rng) < 0.12;
		const double SFace = Yaw + (U(Rng) - 0.5) * 100.0, LFace = Yaw + 180.0 + (U(Rng) - 0.5) * 100.0;
		const TS::Body S = bSLie ? Lying({ 0, 0, 0 }, SFace) : Standing({ 0, 0, 0 }, SFace, Size);
		const TS::Body L = bLLie ? Lying(To, LFace) : Standing(To, LFace);
		FWorld World{ &S, &L };
		TS::Shot Sh;
		++Pairs;
		LyingPairs += (bSLie || bLLie) ? 1 : 0;
		const double Side = U(Rng) < 0.5 ? 1.0 : -1.0;
		// (two standing people of a size within TS::NearGapCm may get the clean single by design: not counted)
		const bool bTalk = !bSLie && !bLLie && Size <= 1.2 && Gap <= TS::NearGapCm;
		const bool bFound = TS::Best(S, L, U(Rng) < 0.5 ? 1.54 : 2.22, Side, World, Sh);
		// (talking-distance pairs are judged when they get a two-shot, but counted apart: the clean single is theirs by design)
		if (bTalk) { if (!bFound) { ++Singles; continue; } ++TalkFound; }
		if (!bFound) continue;
		if (!bTalk) ++Found;
		LyingFound += (bSLie || bLLie) ? 1 : 0;
		std::string Why;
		// (the aspect it was found at is not kept: judge at the narrower, which is the harder)
		const bool bOk = Judge(S, L, 2.22, Sh, Why) || Judge(S, L, 1.54, Sh, Why);
		Judged += bOk ? 1 : 0;
		if (!bOk && FirstWhy.empty()) FirstWhy = Why;
	}
	Check(Judged == Found + TalkFound, "every random pair's shot passes every rule when projected again (" + std::to_string(Judged) + " of " + std::to_string(Found + TalkFound) + "; first failure: " + FirstWhy + ")");
	Check(Found + TalkFound + Singles >= Pairs * 85 / 100, "85% of random pairs within 5 m get a two-shot, or at talking distance the clean single by design (" + std::to_string(Found + TalkFound + Singles) + " of " + std::to_string(Pairs) + ")");
	Check(LyingFound >= LyingPairs * 80 / 100, "80% of pairs with one lying get a two-shot (" + std::to_string(LyingFound) + " of " + std::to_string(LyingPairs) + ")");
	std::printf("random pairs: %d of %d with a two-shot (%d of %d with one lying), all re-judged; at talking distance %d two-shots, %d clean singles\n", Found, Pairs, LyingFound, LyingPairs, TalkFound, Singles);

	// ---- both heads inside the frame, not at its two edges with a fence between them (lg.TwoShotMiddle) ----
	{
		auto Far = [](const TS::Shot& C) { return std::max(std::fabs(C.SpX), std::fabs(C.LiX)); };
		// Chapter One's own, a speaker whose face is turned across the line between the two: the father's words about his
		// sword, 3.1 m from his son; his dying lines, Arin kneeling two metres off. The lens stands square to the pair
		const TS::Body Father = Standing({ 0, 0, 0 }, 88.0), Turned = Standing({ 0, 0, 0 }, -75.0), Son = Standing({ 310, 0, 0 }, 180.0);
		const TS::Body Down = Lying({ 195, 40, 0 }, 100.0, 20.0), Knees = Kneeling({ 0, 0, 0 }, 10.0);
		const std::pair<const TS::Body*, const TS::Body*> Lines[] = { { &Father, &Son }, { &Turned, &Son }, { &Down, &Knees } };
		for (const auto& P : Lines)
			for (const double A : { 1.78, 2.16, 2.22 })
			{
				FWorld World{ P.first, P.second };
				TS::Shot Was, Is;
				const bool bWas = TS::Best(*P.first, *P.second, A, 0.0, World, Was, nullptr, false), bIs = TS::Best(*P.first, *P.second, A, 0.0, World, Is);
				// (turned square across at 3.1 m is the hardest: the face may not get smaller, so the heads come in less far)
				Check(bWas && bIs && Far(Was) > 0.6, "(the shot as it was: a head at " + std::to_string(Far(Was)).substr(0, 4) + " of the half width)");
				Check(bIs && Far(Is) <= Far(Was) - 0.05 && Far(Is) <= 0.74 && Is.Span >= TS::MiddleSpan - 1e-6, "the father's lines: both heads further in (" + std::to_string(Far(Is)).substr(0, 4) + ", was " + std::to_string(Far(Was)).substr(0, 4) + "), the face still " + std::to_string(Is.Span * 100.0).substr(0, 4) + "% tall");
				std::string Why;
				Check(bIs && Judge(*P.first, *P.second, A, Is, Why) && Is.Toward > 0.6, "and the speaker's face is still turned to the lens (" + std::to_string(Is.Toward).substr(0, 4) + ") " + Why);
			}
		// and nobody's shot gets worse: 1500 random pairs
		double SumWas = 0.0, SumIs = 0.0;
		int N = 0, Out = 0, Small = 0, Moved = 0, Edge = 0, EdgeStill = 0;
		for (int I = 0; I < 1500; ++I)
		{
			const double Gap = 120.0 + U(Rng) * 380.0, Size = U(Rng) < 0.2 ? 1.2 + U(Rng) * 0.8 : 1.0;
			const TS::Body S = Standing({ 0, 0, 0 }, (U(Rng) - 0.5) * 220.0, Size), L = Standing({ Gap, 0, 0 }, 180.0 + (U(Rng) - 0.5) * 80.0);
			const double A = U(Rng) < 0.5 ? 1.54 : 2.22;
			FWorld World{ &S, &L };
			TS::Shot Was, Is;
			if (!TS::Best(S, L, A, 0.0, World, Was, nullptr, false)) continue;
			if (!TS::Best(S, L, A, 0.0, World, Is)) { ++Moved; continue; }
			++N;
			SumWas += Far(Was);
			SumIs += Far(Is);
			std::string Why;
			if (Far(Is) > std::max(Far(Was), TS::MiddleEdge) + 1e-9 || !Judge(S, L, A, Is, Why)) ++Out;
			if (Is.Span < std::min(Was.Span, TS::MiddleSpan) - 0.03) ++Small;
			// (a shot whose two heads were inside already is left alone)
			if (Far(Was) <= TS::MiddleX && TS::Len(Is.Vw.Lens - Was.Vw.Lens) > 1e-6) ++Moved;
			if (Far(Was) > 0.7) { ++Edge; EdgeStill += Far(Is) > 0.7 ? 1 : 0; }
		}
		Check(N > 600 && Out == 0 && Small == 0 && Moved == 0, "every shot keeps every rule, no head further out, no face smaller than its line, a good shot left alone (" + std::to_string(N) + " pairs: " + std::to_string(Out) + ", " + std::to_string(Small) + ", " + std::to_string(Moved) + ")");
		Check(Edge > 200 && EdgeStill * 4 <= Edge, "of the shots with a head at the edge at most a quarter still have one (" + std::to_string(EdgeStill) + " of " + std::to_string(Edge) + ")");
		std::printf("the outer head of a two-shot: %.2f of the half width, was %.2f (%d pairs); at the edge %d, were %d\n", SumIs / N, SumWas / N, N, EdgeStill, Edge);
	}

	// ---- the close-up's set (a shield prop over Saska's frame, a dark wall behind Edrun) ----
	Check(TS::SetScore(TS::SetDepthFullCm * 2.0, 0) == TS::SetDepthWorth && TS::SetScore(100.0, 0) < TS::SetDepthWorth * 0.2, "the set behind the face: the village far off is worth the most, a wall at 1 m almost nothing");
	Check(TS::SetScore(TS::SetDepthFullCm, 1) < TS::SetScore(TS::SetDepthFullCm, 0) && TS::SetScore(TS::SetDepthFullCm, 2) < TS::SetScore(200.0, 0), "a prop across the frame costs more than a near wall behind");
	Check(TS::SetScore(TS::SetDepthFullCm, 0, 1) > TS::SetScore(TS::SetDepthFullCm, 0, 0) + 1.0 && TS::SetScore(TS::SetDepthFullCm, 0, 9) == TS::SetScore(TS::SetDepthFullCm, 0, TS::SetLightsMax), "a lit set behind the face (a torch, a fire) is worth a lens 20 degrees off, and a few lights no more than two");
	Check(TS::SetScore(TS::SetDepthFullCm, 0, TS::SetLightsMax, 0.33) < TS::SetScore(300.0, 0, 0, 0.0), "a prop over a third of the frame outweighs the whole lit set: the clean frame wins");
	Check(TS::SetWorthMax <= 6.0 + 1e-9, "the set never outweighs a clear lens (10) or the face toward it (5) in the close-up's score: at most six 20-degree steps");
	// ---- the wiring (LGCameraGuard) ----
	const std::string Src = Root + "/LastGod/Source/LastGod/";
	const std::string G = ReadFile(Src + "Private/LGCameraGuard.cpp"), GH = ReadFile(Src + "Public/LGCameraGuard.h");
	const std::string Speaker = Body(G, "bool ULGCameraGuard::R36SpeakerShot("), Two = Body(G, "bool ULGCameraGuard::R36TwoShot(");
	const std::string Audit = Body(G, "void ULGCameraGuard::AuditLine("), Final = Body(G, "void ULGCameraGuard::AuditFinal(");
	Check(!G.empty() && !Speaker.empty() && !Two.empty(), "the camera guard and its line camera are found");
	Check(Has(G, "#include \"LGCore/LGTwoShot.h\"") && Has(Two, "TS::Best(S, L, Aspect()"), "the line camera picks its two-shot with LGCore::TwoShot");
	Check(Has(G, "TEXT(\"lg.CloseSet\"), 1") && Has(Speaker, "Score += CloseSet(W, L, Look, H, Arin, Subject, Aspect(), SetScene, Toward)") && Has(G, "TS::SetScore(Back, Clutter, Lights, PropShare)"), "the speaker's close-up weighs its set (lg.CloseSet, on by default)");
	bool bEdges = false;
	for (const auto& Ray : TS::SetRays) bEdges = bEdges || std::fabs(Ray[0]) >= 0.9;
	Check(bEdges, "the frame's edges are traced too: a post at the edge of a close-up counts");
	Check(TS::SetFaceToward >= 0.5 && TS::SetPropRecut > 0.05 && TS::SetPropRecut < 0.33 && Has(G, "if (Toward < static_cast<float>(TS::SetFaceToward)) return") && Has(Speaker, "if (Prop >= LGCore::TwoShot::SetPropRecut)"), "the set never swings the lens to a profile, and a line is cut again only for a real prop over its frame");
	Check(TS::SetHold > 0.5 && TS::SetHold < TS::SetPropCost * TS::SetPropRecut && Has(Speaker, "FVector::Dist(L, R36Lens) < 40.f) Score += static_cast<float>(LGCore::TwoShot::SetHold);"), "a line chosen again keeps its lens unless another is clearly better, and a prop over the frame always wins the cut");
	Check(TS::SetPropBehindMin * TS::SetPropBehindWeight * TS::SetPropCost < TS::SetWorthMax && 0.33 * TS::SetPropBehindWeight * TS::SetPropCost > TS::SetLightWorth * 1.5 && Has(G, "Bx.GetSize().Z >= TS::SetPropBehindTallCm ? Share * TS::SetPropBehindWeight") && TS::SetPropBehindTallCm >= 80.0, "a large standing prop behind the speaker over a third of the frame outweighs the lit set; a small one behind does not count");
	Check(TS::LineLockCm >= 40.0 && TS::LineLockCm < 100.0 && Has(Speaker, "const bool bSameLine = GSetRecheckKey == ShotKey") && Has(Speaker, "const FVector HeldLens = R36Lens;") && Has(Speaker, "FVector::Dist(Best, HeldLens) < static_cast<float>(LGCore::TwoShot::LineLockCm))") && Has(Speaker, "R = HeldRot;"),
		"a solo close-up keeps its lens and aim for the whole line: re-choices within the line re-aim nothing");
	Check(Has(Speaker, "FPlatformTime::Seconds() >= GSetRecheckAt") && Has(Speaker, "GSetRechecks = 3; GSetRecheckAt = FPlatformTime::Seconds() + 0.4;"), "a solo close-up is judged again up to three times, 0.4 s apart, when the set's props have taken their places");
	Check(Has(Body(G, "bool ULGCameraGuard::KeyedLineHolds("), "LGCore::TwoShot::ListenerWidthMax) R36KeyedOk = false;"), "a keyed or wide line's own view is kept only with Arin's back at most 15% of the frame and the speaker off its edge");
	Check(Has(Speaker, "if (!bReaction && Ln && !Ln->bWide && Ln->Speaker.IsEmpty() && ALGEnemy::R37Scenes() && !ULGLivingFire::InShot(W, POV.Location, POV.Rotation) && R37NarrationShot("), "C567-06: a narrator's line marked wide keeps its own shot near Arin too (Veyr in the chair), no medium shot of Arin in its place");
	Check(Has(Speaker, "if (Ln && (Ln->bWide || D->HoldsShots()))\n		{\n			R36ReactLeft = 0.f;") && Speaker.find("D->HoldsShots()") < Speaker.find("if (R36ReactLeft > 0.f && R36LastSpeaker.IsValid())"),
		"C2-09, C2-11, A19: a voice without a body has its own picture from its first word, no 0.8 s of the listener's face over it");
	Check(Has(G, "if (!D || !D->InCutscene())\n			{\n				R36ReactLeft = R36HoldLeft = 0.f;"), "a scene in two halves opens its second half with nothing left over from the first half's last line");
	Check(Has(Body(ReadFile(Src + "Private/LGChapter.cpp"), "void ALGChapterDirector::TurnArinToSpeaker("), "E.Get() != Target && (E->IsBoss() || "), "C3-15: nobody is turned round to a friend's voice with his back to a boss, however far off the boss stands");
	Check(Has(G, "TEXT(\"lg.LineTwoShot\"), 1"), "lg.LineTwoShot, on by default (0: the solo close-ups, the before run)");
	Check(Has(G, "TEXT(\"lg.TwoShotMiddle\"), 1") && Has(Two, "LensClear, Shot, &Tried, CVarTwoShotMiddle.GetValueOnGameThread() != 0)"), "lg.TwoShotMiddle, on by default (0: the heads at the frame's edges, as 1.0.49)");
	Check(Has(Speaker, "R36OtherSpeaker = Focal"), "until someone else speaks, Arin's line is to the scene's focal person (the awakening's father)");
	Check(Has(Speaker, "!bReaction && !bOverShoulder && Other && Other != Subject && CVarLineTwoShot"), "the two-shot for every line with a listener the shoulder lens did not take");
	Check(Has(Speaker, "!(bOtherLying && CVarLineTwoShot.GetValueOnGameThread() != 0)"), "a listener lying on the ground goes to the two-shot (his chest in the frame), not over his shoulder");
	Check(Has(Speaker, "if (!bTwoShot) R.Pitch = FMath::Clamp("), "the close-up's tilt limits leave the two-shot's alone");
	Check(Has(Speaker, "if (!bTwoShot && (bBoss || (!bLying && !bOverShoulder && !bKneelArin)))"), "the close-up's pull-back leaves the two-shot alone");
	Check(Has(Speaker, "bTwoShot ? TEXT(\"two-shot\")"), "the log names the two-shot");
	Check(Has(Speaker, "bR36TwoShot && !bReaction && Subject && ShotKey == R36ShotText && R36TwoOther.IsValid()") && Has(Speaker, "lost its frame as they moved"),
		"a two-shot is checked while its line plays and chosen again when the bodies leave it (the awakening's settling poses)");
	Check(Has(Two, "if (LensInWall(W, Lens, Arin) || LensInside(W, Lens, { Arin, Subject, Other })) return false;"), "a two-shot lens is never inside a rock (lines from inside a mesh meet none of its faces)");
	Check(Has(Speaker, "!bR36TwoShot && !bReaction && Subject && ShotKey == R36ShotText && R36TwoRetries > 0") && Has(Speaker, "R36TwoRetries = LGCore::TwoShot::TwoRetries; R36TwoRetry = static_cast<float>(LGCore::TwoShot::TwoRetryWait(R36TwoRetries));")
		&& Has(Speaker, "--R36TwoRetries;\n		R36TwoRetry = static_cast<float>(LGCore::TwoShot::TwoRetryWait(R36TwoRetries));"),
		"a line with a listener but no two-shot is tried again over its first 4 s (a first line begins before its sequence poses the bodies)");
	{
		// the retry clock as R36SpeakerShot runs it, on a line that never finds its two-shot
		int Left = TS::TwoRetries, Searches = 1;
		double Wait = TS::TwoRetryWait(Left), LastAt = 0.0;
		for (int F = 1; F <= 600; ++F)
			if (Left > 0 && (Wait -= 1.0 / 60.0) <= 0.0) { --Left; Wait = TS::TwoRetryWait(Left); ++Searches; LastAt = F / 60.0; }
		Check(Searches <= 4, "a line that never finds a two-shot is searched " + std::to_string(Searches) + " times (it was 14)");
		Check(LastAt >= 3.5 && LastAt <= 4.2, "the last of them once the bodies have settled, as before (" + std::to_string(LastAt) + " s)");
	}
	{
		// the scenery: one walk of the map a line
		const std::string Gather = Body(G, "static void CloseSetGather("), Scene = Body(G, "static void CloseSetScene(");
		Check(TS::SetGatherHolds(true, true, 0.0) && TS::SetGatherHolds(true, true, 399.0) && !TS::SetGatherHolds(false, true, 0.0) && !TS::SetGatherHolds(true, false, 0.0) && !TS::SetGatherHolds(true, true, 401.0),
			"gathered once a line; again when an actor was spawned or the speaker has walked off");
		Check(Has(Gather, "LGCore::TwoShot::SetGatherHolds(") && Gather.find("SetGatherHolds(") < Gather.find("TActorIterator<AActor>"), "a line's gather is kept before the map is walked");
		Check(!Scene.empty() && !Has(Scene, "TActorIterator") && !Has(Scene, "GetInstanceTransform") && Has(Scene, "CloseSetGather(W, Line, Head);"), "a use of it walks no map and no instances");
		Check(Has(Scene, "Pc->CalcBounds(Pc->GetComponentTransform())") && Has(Scene, "A != Listener && !A->IsHidden()") && Has(Scene, "Pc->bHiddenInGame"), "what can move, or be hidden, is read afresh each time (the shield beside Saska)");
	}
	{
		// the older face search under the shot grammar
		const std::string Cine = Body(G, "void ULGCameraGuard::Cine("), Face = Body(G, "bool ULGCameraGuard::FaceView("), Caps = Body(G, "void LGUE3::BodyCapsules("), Seen = Body(G, "LGUE3::FFaceSeen LGUE3::FaceSeen(");
		Check(Has(Cine, "const bool bAgain = FaceBadFor > 0.3f && (!ALGEnemy::R36Combat() || CVarFaceAgain.GetValueOnGameThread() != 0);") && Has(Cine, "FaceView(Arin, Speaker, V, !bFaceView || bAgain, FL, FR)"),
			"searched as a line begins, and not again while the grammar films it");
		Check(Has(G, "CVarFaceAgain(TEXT(\"lg.FaceAgain\"), 0,"), "the old way only when asked for (QA)");
		const size_t Look = Face.find("if (Score(LGUE3::FaceSeen(W, Subject, V, Asp, Others, 0.92f, 0.70f, &Bodies, false)) <= Best) continue;"), Trace = Face.find("const float S = Score(LGUE3::FaceSeen(W, Subject, V, Asp, Others, 0.92f, 0.70f, &Bodies));");
		Check(Look != std::string::npos && Trace != std::string::npos && Look < Trace, "a lens that could not win with nothing in its way is not traced");
		Check(Has(Face, "440.f + (bR8 ? 104.f : 0.f) - Turned < Best - 0.01f"), "nor swept, when its angle alone has lost");
		Check(Has(Seen, "F.bWorldClear = !bTraces || !WorldBetween(") && Has(Seen, "if (bTraces && WorldBetween(World, L, P, 0.f, Ignore)) continue;") && Has(Seen, "bTraces && F.bWorldClear && C"), "without traces every wall is taken as clear: no lens scores more with them");
		Check(Has(Caps, "CapsuleBones(C->GetSkeletalMeshAsset())") && !Has(Caps, "ToLower()"), "the bones' names are read once a mesh, not once a lens");
	}
	Check(Has(Two, "LiBox.IsInside(Lens) || FMath::LineBoxIntersection(LiBox, Lens, SEye"), "the listener's bounds clear of the speaker's eyes, as the face check judges it");
	Check(Has(Two, "WorldBetween(W, Lens, SEye, 0.f, { Arin, Subject })") && Has(Two, "WorldBetween(W, Lens, LHead"), "the world clear to the speaker's eyes and the listener's head");
	Check(Has(Two, "the solo shot"), "no clear two-shot is logged with the reason");
	Check(Has(Audit, "Listener = D->GetSceneFocal()"), "the scene audit knows the first line's listener, before and after alike");
	Check(Has(Final, "devStartAuditAt=") && Has(Final, "GetSceneTime() >= StartAt"), "the scene start can be sampled later (-devStartAuditAt, natural play's hitch)");
	Check(Has(GH, "bool R36TwoShot("), "R36TwoShot is declared");

	std::printf("two-shot tests: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed == 0 ? 0 : 1;
}
