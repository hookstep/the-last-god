// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// no foe strikes through the height of a ledge, and no fight stands still for it (LGCore/LGFoeLedge.h, lg.FoeLedge)
//   clang++ -std=c++17 -ILastGod/Source/LastGod/Public Tests/LGFoeLedgeTests.cpp -o t && ./t <ue5>
#include "LGCore/LGFoeLedge.h"
#include "LGCore/LGFoeFall.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

using LGCore::FoeLedge;

static int GChecks = 0, GFailed = 0;
static void Check(bool bOk, const std::string& What)
{
	++GChecks;
	if (!bOk) { ++GFailed; std::printf("FAIL: %s\n", What.c_str()); }
}
static std::string ReadFile(const std::string& P) { std::ifstream F(P); std::stringstream S; S << F.rdbuf(); return S.str(); }
static bool Has(const std::string& T, const std::string& W) { return T.find(W) != std::string::npos; }
static std::string Body(const std::string& T, const char* Head) { const size_t A = T.find(Head); return A == std::string::npos ? std::string() : T.substr(A, T.find("\n}\n", A) - A); }


int main(int Argc, char** Argv)
{
	// ---- the rule by itself
	Check(!FoeLedge::High(1.49f) && !FoeLedge::High(-1.49f) && FoeLedge::High(1.5f) && FoeLedge::High(-2.5f), "over a man's reach in height, up and down alike");
	const auto Slope = [](float Deg, float D) { const float K = std::tan(Deg * 3.14159265f / 180.f); return FoeLedge::Walled(D, 0.f, -D * K, [&](float M, float& Up) { Up = -M * K; return true; }); };
	for (int Deg = 0; Deg <= 45; ++Deg) for (float D : { 1.6f, 2.15f, 4.1f, 8.f }) Check(!Slope(static_cast<float>(Deg), D), "a slope of " + std::to_string(Deg) + " degrees is no ledge: nothing changes there");
	for (float D : { 0.9f, 1.4f, 2.15f, 5.f }) for (float Wall : { 1.5f, 2.5f, 4.f, -2.5f })
		Check(FoeLedge::Walled(D, 0.f, -Wall, [&](float M, float& Up) { Up = M < D * 0.4f ? 0.f : -Wall; return true; }), "a wall of " + std::to_string(Wall) + " m is one from " + std::to_string(D) + " m");
	Check(FoeLedge::Walled(3.f, 0.f, -2.f, [](float, float&) { return false; }), "a chasm between them is one");
	{
		// his patience: his own turns only, hops and all, and a new ledge after two seconds on one level
		FoeLedge L;
		const auto Yes = [] { return true; };
		for (int I = 0; I < 300; ++I) L.Step(0.03f, 2.5f, 2.f, false, false, Yes);
		Check(L.Holds() && !L.Leaps(), "who waits for his turn loses no patience");
		float S = 0.f, First = -1.f;
		for (; S < 10.f && L.Holds(); S += 0.03f) { if (static_cast<int>(S * 2.f) % 2) L.Air(0.03f, true); else L.Step(0.03f, 2.5f, 2.f, true, false, Yes); if (First < 0.f && L.Leaps()) First = S; }
		Check(S > FoeLedge::PatienceS - 0.1f && S < FoeLedge::PatienceS + 0.1f, "his turns on a ledge hold his blows for " + std::to_string(S) + " s, however Arin hops");
		Check(First >= FoeLedge::LeapAfterS - 0.1f && First < 1.3f, "and he looks for a leap from " + std::to_string(First) + " s on");
		for (int I = 0; I < 50; ++I) L.Step(0.03f, 0.f, 2.f, true, false, Yes);
		L.Step(0.03f, 2.5f, 2.f, true, false, Yes);
		Check(!L.Holds(), "down and up again within two seconds is the same ledge");
		for (int I = 0; I < 70; ++I) L.Step(0.03f, 0.f, 2.f, true, false, Yes);
		L.Step(0.03f, 2.5f, 2.f, true, false, Yes);
		Check(L.Holds(), "later it is a new one");
		for (int I = 0; I < 1000; ++I) L.Step(0.03f, 2.5f, 2.f, true, true, Yes);
		Check(L.Holds() && L.Leaps(), "while another striker has Arin on his level he waits, and still looks for a leap");
		for (int I = 0; I < 90; ++I) L.Step(0.03f, 2.5f, 2.f, true, false, Yes);
		Check(!L.Holds(), "that one gone, his patience runs out");
	}
	{
		const auto Yes = [] { return true; };
		FoeLedge H;
		for (int I = 0; I < 1000; ++I) if (I % 10) H.Air(0.03f, true); else H.Step(0.03f, 2.5f, 2.f, true, true, Yes);
		Check(H.Holds(), "also while Arin hops: another keeps him busy, and none strikes through the height");
		Check(FoeLedge::Fights(0.5f, 2.f, 3.f) && !FoeLedge::Fights(2.5f, 2.f, 3.f) && !FoeLedge::Fights(0.5f, 5.f, 3.f) && !FoeLedge::Fights(0.5f, 3.f, 7.f), "who keeps Arin busy: near him, on his level, and not one who never comes to strike");
		FoeLedge F;
		for (int I = 0; I < 300; ++I) F.Step(0.03f, 2.5f, 9.f, true, false, Yes);
		Check(!F.Holds() && F.For == 0.f, "on his way from afar he walks as ever and loses no patience");
		F.Step(0.03f, 2.5f, 5.f, true, false, Yes);
		Check(F.Holds(), "he does from a leap's way on");
		// the ground rises behind him: at the foot of the wall he is too low, where he waits for his place in the book he is not
		FoeLedge R;
		float Held = 0.f;
		for (int Round = 0; Round < 12 && (Round == 0 || R.For < FoeLedge::PatienceS); ++Round)
		{
			for (int I = 0; I < 20; ++I) { R.Step(0.03f, 1.6f, 2.f, true, false, Yes); Held += R.Holds() ? 0.03f : 0.f; }
			for (int I = 0; I < 90; ++I) R.Step(0.03f, 1.4f, 3.4f, true, false, Yes);
		}
		Check(R.For >= FoeLedge::PatienceS && Held < FoeLedge::PatienceS + 0.1f, "to and fro before one ledge is one ledge, his blows are held for 3 s in all");
		FoeLedge J;
		for (int I = 0; I < 40; ++I) J.Step(0.03f, 2.5f, 2.f, true, false, Yes);
		const bool bFirst = J.Leaps();
		J.Leapt();
		float Rest = 0.f;
		for (bool bUp = false; Rest < 10.f; Rest += 0.03f) { if (static_cast<int>(Rest * 2.f) % 2) { J.Air(0.03f, true); bUp = !bUp; } else J.Step(0.03f, bUp ? 2.5f : -2.5f, 2.f, true, false, Yes); if (J.Leaps()) break; }
		Check(bFirst && Rest > FoeLedge::LeapRestS - 0.1f && Rest < FoeLedge::LeapRestS + 0.6f, "who hops up and down does not have him leap after him at once: the next leap after " + std::to_string(Rest) + " s");
	}
	{
		// before a wall and off it for a moment, to and fro: apart all the while; two seconds on a free way and he is not
		FoeLedge L;
		Check(!L.Apart(), "nobody begins apart");
		bool bApart = true;
		for (int I = 0; I < 40; ++I) { const bool b = I % 2 == 0; for (int K = 0; K < 30; ++K) { L.Step(0.03f, 2.5f, 2.f, true, false, [&] { return b; }); bApart &= L.Apart(); } }
		Check(bApart, "a free way for less than two seconds is none");
		for (int I = 0; I < 90; ++I) L.Step(0.03f, 0.f, 2.f, true, false, [] { return true; });
		Check(!L.Apart(), "on Arin's level he is not");
		for (int I = 0; I < 40; ++I) L.Step(0.03f, 3.f, 12.f, false, false, [] { return true; });
		Check(L.Apart(), "one behind a wall twelve metres off is");
		FoeLedge Lo;
		for (int I = 0; I < 90; ++I) Lo.Step(0.03f, 0.9f, 2.f, true, false, [] { return true; });
		Check(!Lo.Apart() && !Lo.Holds(), "over a low step a blow finds him: nothing changes");
		for (int I = 0; I < 40; ++I) Lo.Step(0.03f, 0.9f, 4.f, true, false, [] { return true; });
		Check(Lo.Apart() && !Lo.Holds(), "out of a blow's reach behind it he is apart");
		Check(FoeLedge::GivesWay(true, 12.1f) && !FoeLedge::GivesWay(true, 11.f) && !FoeLedge::GivesWay(false, 60.f), "twelve seconds before a ledge without a blow, and his waiting counts nothing: the turn goes to one who can reach him");
		FoeLedge P;
		for (int I = 0; I < 60; ++I) P.Step(0.03f, 3.8f, 3.f, true, false, [] { return true; });
		const float First = P.Rise();
		for (int I = 0; I < 60; ++I) P.Step(0.03f, 3.8f, 3.f, true, false, [] { return true; });
		Check(First == FoeLedge::MostRiseM && P.Rise() == FoeLedge::LastRiseM, "a shelf over 3.2 m he leaps up only when his patience is out");
	}
	for (float Rise : { -3.f, -1.5f, 1.5f, 2.55f, 3.2f }) for (float Way : { 1.f, 3.f, 5.5f })
	{
		FoeLedge::Arc A;
		Check(FoeLedge::Throw(Rise, Way, A) && std::fabs(A.UpAt(A.T) - Rise) < 0.01f && std::fabs(A.Along * A.T - Way) < 0.01f && A.T < 1.7f && A.Along < 6.f, "the arc ends where he means to stand");
	}
	{ FoeLedge::Arc A; Check(!FoeLedge::Throw(3.5f, 2.f, A) && !FoeLedge::Throw(2.f, 6.f, A) && FoeLedge::Throw(3.9f, 3.f, A, FoeLedge::LastRiseM) && !FoeLedge::Throw(4.1f, 3.f, A, FoeLedge::LastRiseM), "too high or too far: no leap"); }
	{
		// (LGFoeFall.h: landed 4 m or more under the ground he left he is dead. He may land a few centimetres under the place he looked at)
		int Dead = 0, Leaps = 0;
		for (int Cm = 150; Cm <= 420; ++Cm)
		{
			FoeLedge::Arc A;
			if (!FoeLedge::Throw(static_cast<float>(-Cm) / 100.f, 3.f, A, FoeLedge::LastRiseM)) continue;
			++Leaps;
			LGCore::FoeFall::Watch W;
			W.See(LGCore::FoeFall::EFoot::Ground, 0.0, 0.0, 0.03);
			Dead += W.LandsDead(-Cm / 100.0 - 0.05, static_cast<double>(FoeLedge::G * A.T - A.Up));
		}
		Check(Leaps > 200 && Dead == 0, "nobody leaps down to his death (" + std::to_string(Dead) + " of " + std::to_string(Leaps) + " heights)");
	}

	// ---- the wiring
	const std::string Ue5 = Argc > 1 ? Argv[1] : ".";
	if (Argc > 1)
	{
		const std::string Src = Ue5 + "/LastGod/Source/LastGod/";
		const std::string En = ReadFile(Src + "Private/LGEnemy.cpp"), Fo = ReadFile(Src + "Private/LGFoes.cpp"), Mi = ReadFile(Src + "Private/LGFoeMind.cpp"), Bo = ReadFile(Src + "Private/LGFoeBody.cpp"), Lg = ReadFile(Src + "Private/LGFoeLedge.cpp");
		const std::string Ch = Body(En, "void ALGEnemy::TickChase("), Ki = Body(Fo, "void ALGEnemy::TickKindStrike("), Ti = Body(Lg, "void ALGEnemy::TickLedge("), Le = Body(Lg, "bool ALGEnemy::LeapToArin("), St = Body(Lg, "FVector ALGEnemy::LedgeStand(");
		Check(Has(Lg, "CVarFoeLedge(TEXT(\"lg.FoeLedge\"), 1,"), "the switch is on (0: as before)");
		Check(Has(Ti, "CVarFoeLedge.GetValueOnGameThread() == 0 ||") && Has(Ti, "{ Ledge = LGCore::FoeLedge(); AsideLeft = 0.f; return; }"), "off, nothing holds a blow and nobody goes round");
		Check(Has(Le, "FMath::Min(Ledge.At + FL::LookSpots, FL::Spots)") && Has(Le, "Ledge.Missed();") && Le.find("FL::Throw(") < Le.find("LGSolid::Blocked(") && Has(Le, "Arc, Ledge.Rise()))"), "four places a frame, what costs least first");
		Check(Has(ReadFile(Src + "Private/LGAttackTokenSubsystem.cpp"), "C.Idle = LGCore::FoeLedge::GivesWay(E->IsWalledOff(), E->GetIdleTime()) ? 0.0 : E->GetIdleTime();"), "one before a ledge keeps no turn from one who can reach Arin");
		Check(Has(Ch, "if (AsideLeft > 0.f) Want = AsideWant();") && Has(Ch, "(LedgeHolds() || AsideLeft > 0.f)") && Has(Body(Lg, "FVector ALGEnemy::AsideWant("), "if (LedgeGround("), "he goes round, over no edge, and begins no blow on the way");
		Check(Has(Ti, "IsBoss() || IsGiant() || GuardMount.IsValid()"), "never asked of a boss, a giant or the Drumback's guards");
		Check(Has(Body(En, "void ALGEnemy::TickStrike("), "Off < FMath::RadiansToDegrees(1.2f) && !LedgeHolds())"), "the plain blow asks the ledge");
		for (const char* B : { "Dist < 2.2f && Off < 60.f && Lift < 1.f", "Dist < 3.2f && Off < 50.f", "SmashReachM && Off < 60.f && Lift < 1.f", "Dist < 1.9f && Off < 60.f && Lift < 1.f" }) Check(Has(Ki, std::string(B) + " && !LedgeHolds())"), std::string("and so does the kind's own: ") + B);
		Check(Has(Ch, "if (bHolder && !bLedge && Dist <=") && Has(Ch, "else if (bHolder && !bLedge && Tokens"), "none begins");
		Check(Has(Ch, "Ledge.Leaps() && LeapToArin()) return;") && Has(Ch, "if (bLedge) Want = LedgeStand(Dist, U);") && Has(St, "(Dist - Ledge.Stand()) * 2.5f, -2.4f, 3.1f)"), "he leaps, or gives ground");
		Check(Has(St, "Go < 0.f && !LedgeGround(GetActorLocation() - U * 80.f,"), "but not over an edge behind him");
		Check(Has(Ti, "LGCore::FoeLedge::Fights(") && Has(Ti, "E->GetIdleTime())") && Has(Ti, "Tokens->HoldsToken(this) && !IsPressing();") && Has(Ti, "DistM, bTurn, bOther,") && Has(Le, "Ledge.Leapt();"), "the engine asks as the model does");
		Check(Has(Body(Mi, "bool ALGEnemy::AskTurn("), "if (!bRanged && LedgeHolds()) return false;") && Has(Body(Mi, "bool ALGEnemy::MindString("), "|| LedgeHolds()) return false;") && Has(Body(Bo, "bool ALGEnemy::StringReaches("), "&& !LedgeHolds())"), "no place in the book, no string");
		Check(Has(Le, "LGSolid::Blocked(this, To)") && Has(Le, "LGSolid::PathClear(this, On(I), On(I + 1), 4.f, A)") && Has(Le, "Bounds->OutsideBy(To) > 0.f"), "a leap ends on free ground inside the play area, its arc clear");
		Check(Has(ReadFile(Ue5 + "/LastGod/Config/DefaultEngine.ini"), "DefaultGravityZ=-980.0"), "the arc's gravity is the game's");
	}
	std::printf("foe ledge: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed == 0 ? 0 : 1;
}
