// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the lens kept off rock in the air (LGCore/LGLensNear.h): the story audit's 20:9 air frames on Glasswater's chain
// swings had a cliff face right at the lens. This checks the rule's own parts (the moves shortest first, the pick and its
// hold, when it steps in and lets go, the audit's graded distance), then the moves against walls the swings meet (a cliff
// beside the lens on either side, behind it, under it, a ledge corner, a slope), each with the world's checks done here
// on planes: the lens ends 40 cm clear, never through the wall, his head in sight; a slot too narrow for any move leaves
// the view as it was. Then the wiring in ULGCameraGuard and ALGCameraManager. Run by Tests/run-tests.sh:
// lensnear-tests <ue5>.
#include "LGCore/LGLensNear.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace LN = LGCore::LensNear;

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

struct V { double X, Y, Z; };
static V Add(V A, V B) { return { A.X + B.X, A.Y + B.Y, A.Z + B.Z }; }
static V Sub(V A, V B) { return { A.X - B.X, A.Y - B.Y, A.Z - B.Z }; }
static V Mul(V A, double K) { return { A.X * K, A.Y * K, A.Z * K }; }
static double Dot(V A, V B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }
static double Size(V A) { return std::sqrt(Dot(A, A)); }
static V Unit(V A) { return Mul(A, 1.0 / Size(A)); }

// a wall as a half-space: points with Dot(P - At, N) < 0 are inside the rock
struct Wall { V At, N; };
static double Gap(const std::vector<Wall>& Ws, V P)
{
	double G = 1e9;
	for (const Wall& W : Ws) G = std::min(G, Dot(Sub(P, W.At), W.N));
	return G;
}
static bool Crosses(const std::vector<Wall>& Ws, V A, V B)
{
	for (const Wall& W : Ws) if (Dot(Sub(A, W.At), W.N) < 0.0 || Dot(Sub(B, W.At), W.N) < 0.0) return true;
	return false;
}

// the guard's search on planes: the lens L looking along F (right R, up U) at a head H; returns the move or -1
static int Search(const std::vector<Wall>& Ws, V L, V F, V R, V U, V H, int Held, V& Out)
{
	bool Ok[LN::NumMoves] = {};
	const double HeadMin = std::min(Size(Sub(H, L)), static_cast<double>(LN::MinHeadCm)) - 1.0;
	auto At = [&](int I) { const LN::FMove& M = LN::Moves[I]; return Add(Add(Mul(F, M.F), Mul(R, M.R)), Mul(U, M.U)); };
	auto Passes = [&](int I)
	{
		const V C = Add(L, At(I));
		return Size(Sub(C, H)) >= HeadMin && Gap(Ws, C) >= LN::ClearCm && !Crosses(Ws, L, C) && !Crosses(Ws, C, H);
	};
	if (Held >= 0 && Passes(Held))
	{
		Ok[Held] = true;
		for (int I = 0; I < LN::NumMoves && LN::Len(LN::Moves[I]) <= 0.5f * LN::Len(LN::Moves[Held]); ++I) if (Passes(I)) { Ok[I] = true; break; }
	}
	else for (int I = 0; I < LN::NumMoves; ++I) if (Passes(I)) { Ok[I] = true; break; }
	const int P = LN::Pick(Ok, LN::NumMoves, Held);
	Out = P >= 0 ? Add(L, At(P)) : L;
	return P;
}

int main(int Argc, char** Argv)
{
	const std::string Root = Argc > 1 ? Argv[1] : ".";
	// the rule's parts
	{
		bool bSorted = true, bSmall = true, bBackRises = true;
		for (int I = 0; I < LN::NumMoves; ++I)
		{
			if (I > 0 && LN::Len(LN::Moves[I]) + 1e-3f < LN::Len(LN::Moves[I - 1])) bSorted = false;
			if (LN::Len(LN::Moves[I]) > 70.f) bSmall = false;
			if (LN::Moves[I].F < 0.f && LN::Moves[I].U <= 0.f) bBackRises = false;
		}
		Check(bSorted, "the moves run shortest first (the search stops at the first that passes)");
		Check(bSmall, "no move is longer than 70 cm (the frame keeps its shot)");
		Check(bBackRises, "a move away from him always rises too (back alone runs into the cliff behind)");
		Check(LN::Moves[0].U > 0.f && LN::Moves[0].F == 0.f && LN::Moves[0].R == 0.f, "up is tried first");
		Check(LN::ClearCm >= 30.f && LN::ClearCm <= 60.f && LN::ReleaseCm > 0.f, "40 cm clear, let go 15 cm beyond");
		bool None[LN::NumMoves] = {};
		Check(LN::Pick(None, LN::NumMoves, -1) == -1 && LN::Pick(None, LN::NumMoves, 3) == -1, "nothing passes: no move");
		bool Two[LN::NumMoves] = {};
		Two[5] = Two[9] = true;
		Check(LN::Pick(Two, LN::NumMoves, -1) == 5, "the shorter of two passing moves");
		bool Held[LN::NumMoves] = {};
		Held[9] = Held[4] = true;   // 60 cm held, 42 cm passes: not half as long, the held one stays
		Check(LN::Pick(Held, LN::NumMoves, 9) == 9, "the held move stays against one not half as long (no flicker)");
		bool Half[LN::NumMoves] = {};
		Half[9] = Half[0] = true;   // 60 cm held, 30 cm passes: half as long, it takes over
		Check(LN::Pick(Half, LN::NumMoves, 9) == 0, "a move half as long takes over from the held one");
		bool Gone[LN::NumMoves] = {};
		Gone[12] = true;
		Check(LN::Pick(Gone, LN::NumMoves, 2) == 12, "the held move no longer passing: the one that does");
		Check(LN::Wants(true, false, true, true) && !LN::Wants(false, false, true, true) && !LN::Wants(true, false, false, false),
			"it steps in only in the air with scenery inside 40 cm");
		Check(LN::Wants(false, true, false, true) && !LN::Wants(true, true, true, false) && !LN::Wants(false, true, false, false),
			"once in, it holds (landing too) until the arm's own lens is 55 cm clear");
		Check(LN::Graded([](float R) { return R >= 25.f; }) == 25.f && LN::Graded([](float) { return false; }) == LN::NoneCm && LN::Graded([](float) { return true; }) == 8.f,
			"the audit's distance is the first radius that meets scenery");
	}
	// the walls the swings meet: Arin's head 3.5 m ahead of the lens, the view level
	{
		const V L{ 0, 0, 0 }, F{ 1, 0, 0 }, R{ 0, 1, 0 }, U{ 0, 0, 1 }, H{ 350, 0, 0 };
		struct Case { const char* Name; std::vector<Wall> Ws; bool bSolvable; };
		std::vector<Case> Cases;
		for (const double D : { 8.0, 15.0, 25.0, 39.0 })
		{
			Cases.push_back({ "cliff on the left", { { { 0, -D, 0 }, { 0, 1, 0 } } }, true });
			Cases.push_back({ "cliff on the right", { { { 0, D, 0 }, { 0, -1, 0 } } }, true });
			Cases.push_back({ "cliff behind", { { { -D, 0, 0 }, { 1, 0, 0 } } }, true });
			Cases.push_back({ "ledge under", { { { 0, 0, -D }, { 0, 0, 1 } } }, true });
			Cases.push_back({ "slope under-left", { { Mul(Unit({ 0, -1, -1 }), D), Unit({ 0, 1, 1 }) } }, true });
			Cases.push_back({ "corner behind-left", { { { -D, 0, 0 }, { 1, 0, 0 } }, { { 0, -D, 0 }, { 0, 1, 0 } } }, true });
			Cases.push_back({ "overhang above-right", { { Mul(Unit({ 0, 1, 1 }), D), Unit({ 0, -1, -1 }) } }, true });
		}
		Cases.push_back({ "slot 60 cm wide (no move clears both sides)", { { { 0, -30, 0 }, { 0, 1, 0 } }, { { 0, 30, 0 }, { 0, -1, 0 } } }, false });
		int Solved = 0, Want = 0;
		double Longest = 0.0;
		for (const Case& C : Cases)
		{
			V Out{ 0, 0, 0 };
			const int P = Search(C.Ws, L, F, R, U, H, -1, Out);
			if (C.bSolvable)
			{
				++Want;
				const bool bOk = P >= 0 && Gap(C.Ws, Out) >= LN::ClearCm && !Crosses(C.Ws, L, Out) && !Crosses(C.Ws, Out, H) && Size(Sub(Out, H)) >= LN::MinHeadCm;
				Solved += bOk ? 1 : 0;
				Longest = std::max(Longest, Size(Sub(Out, L)));
				if (!bOk) std::printf("  unsolved: %s at %.0f cm\n", C.Name, Gap(C.Ws, L));
			}
			else Check(P == -1 && Size(Sub(Out, L)) < 1e-6, std::string("no move passes in a ") + C.Name + ": the view stays");
		}
		std::printf("walls: %d of %d cases 40 cm clear after the move, longest move %.0f cm\n", Solved, Want, Longest);
		Check(Solved == Want, "every wall beside, behind, under or over the lens: 40 cm clear, not through it, his head in sight");
		// (and the hold: the same cliff the next frame keeps the same move; a cliff gone lets the view ease home)
		std::vector<Wall> Left{ { { 0, -15, 0 }, { 0, 1, 0 } } };
		V A{ 0, 0, 0 }, B{ 0, 0, 0 };
		const int P1 = Search(Left, L, F, R, U, H, -1, A);
		const int P2 = Search(Left, Add(L, { 2, 0, 0 }), F, R, U, Add(H, { 2, 0, 0 }), P1, B);
		Check(P1 >= 0 && P1 == P2, "the next frame by the same cliff holds the same move");
		// (his head behind a rock from a move: that move fails)
		std::vector<Wall> Pillar{ { { 0, -20, 0 }, { 0, 1, 0 } }, { { 175, 0, 60 }, Unit({ 0, 0, -1 }) } };
		V Cc{ 0, 0, 0 };
		const int P3 = Search(Pillar, L, F, R, U, H, -1, Cc);
		Check(P3 < 0 || (Cc.Z < 60.0 && !Crosses(Pillar, Cc, H)), "a move that would hide his head behind rock is never made");
	}
	// the wiring
	{
		const std::string Src = Root + "/LastGod/Source/LastGod/";
		const std::string G = ReadFile(Src + "Private/LGCameraGuard.cpp"), GH = ReadFile(Src + "Public/LGCameraGuard.h"), M = ReadFile(Src + "Private/LGCameraManager.cpp");
		const std::string Keep = Body(G, "bool ULGCameraGuard::KeepNearClear("), Audit = Body(G, "void ULGCameraGuard::AuditAir(");
		Check(!Keep.empty() && Has(GH, "bool KeepNearClear(const class ALGCharacter* Arin, float Dt, FMinimalViewInfo& POV, bool bSkip);"), "KeepNearClear is declared and defined");
		Check(Has(G, "TEXT(\"lg.LensNear\"), 1,"), "lg.LensNear, on by default (0: the before run)");
		Check(Has(G, "bool SceneryWithin(const UWorld* W, const FVector& L, float R, const AActor* Arin)") && Has(G, "for (const ECollisionChannel Ch : { ECC_Camera, ECC_Visibility, LGUE3::PropsChannel })"),
			"scenery near the lens is looked for on the camera, sight and props channels");
		Check(Has(Keep, "LN::Pick(Ok, LN::NumMoves, NearHeld)") && Has(Keep, "LN::Wants(bAir, bNearOn, bTight, bTightRel)"), "the guard picks with LGCore::LensNear and holds with its rule");
		Check(Has(Keep, "!SceneryWithin(W, C, LN::ClearCm, Arin) && !WorldBetween(W, L0, C, 0.f, { Arin }) && !WorldBetween(W, C, Head, 0.f, { Arin })"),
			"a move passes only clear, not through anything, his head in sight");
		Check(Has(Keep, "if (WorldBetween(W, L0, C, 0.f, { Arin }) || LensInWall(W, C, Arin)) return false;"), "the eased lens never passes through a corner");
		Check(Has(Keep, "NearOff = !bWasOn && bNearOn && NearHeld >= 0 ? Want : Eased;"),
			"the frame it steps in the move is taken at once (a swing's first rows had the cliff at the lens while it eased)");
		Check(Has(Keep, "if ((!bNearOn || NearHeld >= 0) && !Eased.Equals(Want, 0.5f) && SceneryWithin(W, L0 + Eased, LN::ClearCm, Arin)) Eased = Want;"),
			"an eased step that would leave scenery inside 40 cm is taken whole (r7: a swing turning to a fall, 25 cm for a frame)");
		Check(Has(Keep, "POV.Rotation.Yaw += FRotator::NormalizeAxis(Now.Yaw - Was.Yaw);"), "the view turns so his chest keeps its place in the frame");
		const size_t Clamp = M.find("final view clamped from"), Near = M.find("G->KeepNearClear(Arin, DeltaTime, POV,"), Fall = M.find("if (Arin && Arin->IsFallDying())");
		Check(Clamp != std::string::npos && Near != std::string::npos && Fall != std::string::npos && Clamp < Near && Near < Fall,
			"the camera manager runs it after its last clamp and before the fall hold");
		Check(Has(M, "Arin->IsFallDying() || bBossNear || (ULGCameraRig::LookUpOn() && Arin->IsFreeLooking())"), "not in a fall death, a boss fight or EYE (each has its own lens)");
		const std::string Walls = Body(G, "bool ULGCameraGuard::KeepOutOfWalls(");
		const size_t Out = M.find("G->KeepOutOfWalls(Arin, POV);");
		Check(!Walls.empty() && Out != std::string::npos && Out > Clamp && Out < Near && Has(M, "!PendingViewTarget.Target && !Arin->IsFallDying()) bChanged |= G->KeepOutOfWalls(Arin, POV);"),
			"every play frame (not a fall death), after the last clamp, a lens in a wall is moved out (the 20:9 EYE run's easing-back frames)");
		Check(Has(Walls, "FCollisionShape::MakeSphere(6.f)") && Has(Walls, "for (float Step = 10.f; Step < Room - 30.f; Step += 10.f)") && !Has(Walls, "bHiddenInGame"),
			"a wall within 6 cm, hidden parts too (the QA's test), stepped out 10 cm at a time toward his head");
		Check(Has(Audit, "\\\"near_cm\\\":%.0f,\\\"near_before_cm\\\":%.0f,\\\"lens_near\\\":%d") && Has(Audit, "NearAfterCm, NearBeforeCm, CVarLensNear.GetValueOnGameThread()"),
			"the air audit's rows carry the distance to the scenery before and after");
	}
	std::printf("lens-near tests: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed == 0 ? 0 : 1;
}
