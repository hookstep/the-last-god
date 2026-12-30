// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the net under every fight the story waits for (LGCore/LGFoeNet.h): foes nobody can reach come back to Arin after
// 20 s, and never in a fight that goes on. The clock, the ring of places, the way to them, then the wiring in
// ALGChapterDirector. Run by Tests/run-tests.sh: foe-net-tests <ue5>.
#include "LGCore/LGFoeNet.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

namespace FN = LGCore::FoeNet;
using FN::Foe;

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

static Foe At(int Id, double PlanM, double UpM) { Foe F; F.Id = Id; F.PlanM = PlanM; F.UpM = UpM; return F; }
// plays Seconds of a fight; Frame(T) gives the living foes. The moment the net was due, or -1
static double Play(double Seconds, const std::function<std::vector<Foe>(double)>& Frame, double Fps = 60.0, const std::function<bool(double)>& Stands = [](double) { return true; })
{
	FN::Net N;
	for (double T = 0.0; T < Seconds; T += 1.0 / Fps) if (N.Step(1.0 / Fps, Stands(T), Frame(T))) return T;
	return -1.0;
}

int main(int Argc, char** Argv)
{
	const std::string Ue5 = Argc > 1 ? Argv[1] : "..";
	Check(FN::WaitS == 20.0 && FN::HighM == 4.0 && FN::FarM == 25.0 && FN::CloserM == 1.5, "20 s, 4 m over or under him, 25 m away, 1.5 m nearer");

	for (const double Fps : { 20.0, 30.0, 60.0, 120.0 })
	{
		const std::string F = " (" + std::to_string(static_cast<int>(Fps)) + " fps)";
		const auto Due = [&](const std::function<std::vector<Foe>(double)>& X, double S = 60.0) { return Play(S, X, Fps); };
		// due
		double T = Due([](double) { return std::vector<Foe>{ At(1, 6.0, -14.0) }; });
		Check(T > 19.8 && T < 20.4, "one at the bottom of a chasm, 14 m under him: due after 20 s" + F);
		T = Due([](double) { return std::vector<Foe>{ At(1, 40.0, 0.5) }; });
		Check(T > 19.8 && T < 20.4, "one who stands 40 m away and does not come: due" + F);
		T = Due([](double) { return std::vector<Foe>{ At(1, 3.0, 6.5), At(2, 31.0, -1.0) }; });
		Check(T > 19.8 && T < 20.4, "one on a beam over him and one far off, nobody else: both due" + F);
		T = Due([](double) { Foe X = At(1, 1.0, -8.0); X.bStrikes = true; return std::vector<Foe>{ X }; });
		Check(T > 19.8 && T < 20.4, "one who strikes at the air 8 m under him: due" + F);
		T = Due([](double S) { return std::vector<Foe>{ At(1, 6.0 + 5.0 * std::sin(S * 0.7), -14.0) }; });
		Check(T > 20.0 && T < 32.0, "he walks to and fro over one at the bottom: due all the same" + F);
		T = Due([](double S) { return std::vector<Foe>{ At(1, std::max(1.0, 24.0 - 4.0 * S), -14.0) }; });
		Check(T > 24.0 && T < 27.5, "one runs along the bottom until he is under him: due 20 s after that" + F);
		// never
		const auto Never = [&](const char* What, const std::function<std::vector<Foe>(double)>& X) { Check(Due(X, 90.0) < 0.0, std::string(What) + ": never" + F); };
		Never("nobody left", [](double) { return std::vector<Foe>{}; });
		Never("one at the bottom, another who stands before him", [](double) { return std::vector<Foe>{ At(1, 6.0, -14.0), At(2, 8.0, 0.0) }; });
		Never("a fight on a slope, 3.9 m over him", [](double) { return std::vector<Foe>{ At(1, 12.0, 3.9) }; });
		Never("24 m away on level ground", [](double) { return std::vector<Foe>{ At(1, 24.0, 0.0) }; });
		Never("an archer 38 m away who shoots every 6 s", [](double S) { Foe X = At(1, 38.0, 5.0); X.bShoots = X.bStrikes = std::fmod(S, 6.0) < 1.2; return std::vector<Foe>{ X }; });
		Never("one on a ledge whom Arin strikes every 15 s", [](double S) { Foe X = At(1, 5.0, 5.0); X.bBusy = std::fmod(S, 15.0) < 1.0; return std::vector<Foe>{ X }; });
		Never("a slow one coming down the stair, 0.15 m a second", [](double S) { return std::vector<Foe>{ At(1, 30.0, std::max(3.0, 16.5 - 0.15 * S)) }; });
		Never("one who has not noticed him, 60 m ahead", [](double) { Foe X = At(1, 60.0, -9.0); X.bWaits = true; return std::vector<Foe>{ X }; });
		Never("one at the bottom, and one of them still ahead", [](double) { Foe X = At(2, 60.0, 0.0); X.bWaits = true; return std::vector<Foe>{ At(1, 6.0, -14.0), X }; });
		// Arin in the air: the clock stands, it does not start anew
		T = Play(60.0, [](double) { return std::vector<Foe>{ At(1, 6.0, -14.0) }; }, Fps, [](double S) { return std::fmod(S, 2.0) < 1.0; });
		Check(T > 38.0 && T < 41.0, "half the time in the air: 20 s on the ground" + F);
		// another falls behind him: the new one has his own 20 s
		T = Due([](double S) { std::vector<Foe> V{ At(1, 6.0, -14.0) }; if (S > 12.0) V.push_back(At(2, 7.0, -14.0)); return V; });
		Check(T > 31.8 && T < 32.4, "a second one lost 12 s later: 20 s from then" + F);
		const auto Wall = [](int Id, double PlanM, double UpM) { Foe W; W.Id = Id; W.PlanM = PlanM; W.UpM = UpM; W.bWalled = true; return W; };
		T = Due([&](double) { return std::vector<Foe>{ Wall(1, 3.2, -2.5), Wall(2, 4.0, -2.4) }; }, 60.0);
		Check(T > 11.8 && T < 12.4, "two at the foot of a ledge 2.5 m under him: due after 12 s" + F);
		T = Due([&](double) { Foe W = Wall(1, 2.4, -2.5); W.bStrikes = true; return std::vector<Foe>{ W }; }, 60.0);
		Check(T > 11.8 && T < 12.4, "also while he strikes at the wall" + F);
		T = Due([&](double) { Foe Deep; Deep.Id = 2; Deep.PlanM = 9.0; Deep.UpM = -14.0; return std::vector<Foe>{ Wall(1, 3.2, -2.5), Deep }; }, 60.0);
		Check(T > 19.8 && T < 20.4, "and one in a chasm with him: 20 s, as before" + F);
		Check(Due([&](double) { Foe By; By.Id = 2; By.PlanM = 3.0; return std::vector<Foe>{ Wall(1, 3.2, -2.5), By }; }, 90.0) < 0.0, "never while another stands on his level" + F);
		Check(Due([&](double S) { Foe W = Wall(1, 3.2, -2.5); W.bShoots = std::fmod(S, 6.0) < 1.0; return std::vector<Foe>{ W }; }, 90.0) < 0.0, "nor one who shoots up at him" + F);
	}
	{
		// due once, and the next time only after another 20 s
		FN::Net N;
		int Times = 0;
		for (int I = 0; I < 60 * 41; ++I) Times += N.Step(1.0 / 60.0, true, { At(1, 6.0, -14.0) }) ? 1 : 0;
		Check(Times == 2, "said once each 20 s, not every frame");
	}

	// ---- the places: 4 to 7 m round him, those he sees first, all different
	{
		for (int K = 0; K < FN::Spots; ++K)
		{
			const FN::Spot S = FN::SpotOf(K);
			const double R = std::hypot(S.AheadM, S.SideM);
			Check(R > 3.99 && R < 7.01, "place " + std::to_string(K) + " lies 4 to 7 m from him");
			for (int J = 0; J < K; ++J) { const FN::Spot O = FN::SpotOf(J); Check(std::hypot(S.AheadM - O.AheadM, S.SideM - O.SideM) > 1.2, "places " + std::to_string(J) + " and " + std::to_string(K) + " are apart"); }
		}
		Check(std::fabs(FN::SpotOf(0).SideM) > 5.0 && std::fabs(FN::SpotOf(1).SideM) > 5.0 && FN::SpotOf(0).SideM * FN::SpotOf(1).SideM < 0.0 && FN::SpotOf(0).AheadM < 0.0, "beside him first, left and right, a little behind");
		bool bNoneStraightAhead = true;
		for (int K = 0; K < FN::Spots; ++K) { const FN::Spot S = FN::SpotOf(K); bNoneStraightAhead = bNoneStraightAhead && !(S.AheadM > 0.0 && std::fabs(S.SideM) < S.AheadM); }
		Check(bNoneStraightAhead, "no place within 45 degrees straight before him: he is never set down where the player looks");
	}
	// ---- what the lens sees: a phone's view, 90 degrees across, 2.17 to 1
	{
		const double W = std::tan(45.0 * 3.14159265358979 / 180.0), H = W / 2.17;
		// the lens 4.5 m behind Arin and 1.5 m over him, looking at him: the places, seen from the lens
		const auto Seen = [&](const FN::Spot& S) { return FN::InView(S.AheadM + 4.5, S.SideM, -1.5 + 1.0, W, H); };
		Check(FN::InView(10.0, 0.0, 0.0, W, H) && FN::InView(10.0, 9.5, 0.0, W, H) && FN::InView(4.0, 0.0, 2.0, W, H), "straight ahead, at the edge of the view, a little over the middle: seen");
		Check(!FN::InView(-2.0, 0.0, 0.0, W, H) && !FN::InView(3.0, 4.5, 0.0, W, H) && !FN::InView(10.0, 0.0, 7.0, W, H), "behind the lens, well past the side, well over the top: not seen");
		Check(FN::InView(0.0, 0.5, 0.0, W, H) && FN::InView(-1.0, 0.0, 0.0, W, H), "right beside or just behind the lens, his body still brushes the view: seen (the pad)");
		int Free = 0;
		for (int K = 0; K < FN::Spots; ++K) Free += Seen(FN::SpotOf(K)) ? 0 : 1;
		Check(!Seen(FN::SpotOf(0)) && !Seen(FN::SpotOf(1)) && Free >= 8, "behind his back the first places are out of view, " + std::to_string(Free) + " of 24 are");
		Check(Seen({ 5.5, 0.0 }) && Seen({ 5.0, 2.5 }), "the old first places, straight before him, the lens sees");
	}
	// ---- no ground near Arin: who counts as beaten
	Check(!FN::CountsAsBeaten(1, 9.0, -14.0) && FN::CountsAsBeaten(2, 9.0, -14.0) && FN::CountsAsBeaten(3, 60.0, 0.0), "one astray (14 m under where he first stood, or 60 m from it): the second time there is no ground for him");
	Check(!FN::CountsAsBeaten(5, 9.0, -1.0) && !FN::CountsAsBeaten(5, 20.0, 3.0), "one who is where his fight is: never (Arin stands on a rock over him and waits)");
	// ---- the way there
	{
		double End = 9.0;
		Check(FN::WayHolds(5.5, [](double, double& Up) { Up = 0.0; return true; }, End) && End == 0.0, "level ground holds");
		Check(FN::WayHolds(5.5, [](double M, double& Up) { Up = 0.3 * M; return true; }, End) && std::fabs(End - 1.65) < 1e-9, "a slope of 30 in 100 holds, and the place's height comes back");
		Check(!FN::WayHolds(7.0, [](double M, double& Up) { Up = 0.4 * M; return true; }, End), "more than 2 m over his feet does not");
		Check(!FN::WayHolds(5.5, [](double M, double& Up) { Up = 0.0; return M < 2.0 || M > 4.0; }, End), "a gap on the way does not");
		Check(!FN::WayHolds(5.5, [](double M, double& Up) { Up = M > 3.0 ? -1.2 : 0.0; return true; }, End), "a step of 1.2 m does not");
		int Asked = 0;
		FN::WayHolds(4.0, [&Asked](double, double& Up) { ++Asked; Up = 0.0; return true; }, End);
		Check(Asked == 8, "a look every half metre, the place itself among them");
	}

	// ---- the wiring
	{
		const std::string Src = Ue5 + "/LastGod/Source/LastGod/";
		const std::string Ch = ReadFile(Src + "Private/LGChapter.cpp"), Chh = ReadFile(Src + "Public/LGChapter.h"), En = ReadFile(Src + "Private/LGEnemy.cpp"), Eh = ReadFile(Src + "Public/LGEnemy.h");
		const std::string Tick = Body(Ch, "void ALGChapterDirector::Tick("), Run = Body(Ch, "void ALGChapterDirector::TickFoeNet("), Spot = Body(Ch, "bool ALGChapterDirector::NetSpot("), Back = Body(En, "bool ALGEnemy::ComeBackAt(");
		Check(Has(Chh, "LGCore::FoeNet::Net FoeNet;") && Has(Ch, "TEXT(\"lg.BeatNet\"), 1,"), "one net a chapter; lg.BeatNet 0 is the before run");
		const size_t Net = Tick.find("TickFoeNet(Dt);"), Half = Tick.find("if (FirstHalfDown()) BringSecondHalf();"), Hold = Tick.find("if (bNextAfterScene)\n");
		Check(Net != std::string::npos && Half != std::string::npos && Hold != std::string::npos && Hold < Net && Net < Half, "it runs every frame of play before the beat is judged, never while the next beat waits");
		Check(Has(Run, "CutsceneLeft <= 0.f") && Has(Run, "PendingSpawns.IsEmpty()") && Has(Run, "WaitsForKill()") && Has(Body(Ch, "bool ALGChapterDirector::WaitsForKill("), "Until->TryGetBoolField(TEXT(\"kill\"), bKill) && bKill") && Has(Run, "IsCinematic()") && Has(Run, "IsFallDying()") && Has(Run, "HoldsForScene()"), "only in play, with everybody there, in a fight to the last foe, and never with a boss in it");
		Check(Has(Run, "IsMovingOnGround()") && Has(Run, "ELGFoeState::Idle") && Has(Run, "IsRangedPressing()") && Has(Run, "IsPressing()") && Has(Run, "IsBusy()"), "it is told who strikes, who shoots, who is busy and who has not noticed him");
		Check(Has(Run, "F.bWalled = E->IsWalledOff() && FMath::Abs(F.UpM) < LGCore::FoeNet::HighM;") && Has(Run, "if (NetGoesRound(E.Get())) continue;") && Has(Run, "if (bWalled && NetHealth < WasHealth - 0.01f) { FoeNet.Reset(); NetDue.Reset(); }"), "one at a ledge goes round out of the lens's view first, and a blow that reached Arin is the fight going on");
		Check(Has(Run, "ComeBackAt(") && Has(Run, "CountAsBeaten()") && Has(Run, "LGBeat net: ") && Run.find("NetSpot(") < Run.find("CountAsBeaten()") && Has(Run, "LGCore::FoeNet::CountsAsBeaten(++E->NetMissed,"), "back to him, or beaten where there is no ground and he is astray, a line in the log for each");
		Check(Has(Spot, "FN::WayHolds(") && Has(Spot, "LGSolid::Blocked(") && Has(Spot, "LGSolid::PathClear(") && Has(Spot, "OutsideBy("), "a place he can walk to: ground all the way, nothing in it, inside the play area");
		const std::string Round = Body(Ch, "static bool NetGoesRound(");
		Check(Has(Round, "LineTraceMultiByObjectType(") && Has(Round, "C->IsVisible() && !C->bHiddenInGame") && !Has(Round, "LineTraceSingleByObjectType("), "only what is drawn hides him from the lens, never the play area's unseen walls: he would vanish in plain sight");
		const std::string Sees = Body(Ch, "static bool NetLensSees(");
		Check(Has(Sees, "PlayerCameraManager") && Has(Sees, "GetCameraRotation()") && Has(Sees, "GetFOVAngle()") && Has(Sees, "LGCore::FoeNet::InView(") && Has(Spot, "GetCameraRotation().Vector()"), "the places are turned to the lens, and what it sees is measured with its own view");
		Check(Has(Spot, "if (NetLensSees(GetWorld(), At)) continue;") && Spot.find("if (NetLensSees(GetWorld(), At)) continue;") < Spot.find("OutAt = At;"), "a place the lens sees is never taken: he comes in out of view");
		const size_t Seen = Run.find("if (NetLensSees(GetWorld(), Was)) continue;");
		Check(Seen != std::string::npos && Seen < Run.find("NetDue.RemoveAt(I);\n") && Seen < Run.find("NetSpot(") && Seen < Run.find("++E->NetMissed") && Has(Chh, "TArray<TWeakObjectPtr<ALGEnemy>> NetDue;"), "nor does one vanish where the lens sees him: he stays due and goes the first frame it does not, and that is no miss");
		Check(Has(Run, "if (LGCore::FoeNet::InTheFight(F)) { NetDue.Reset(); break; }") && Has(Run, "if (!bOn) { FoeNet.Reset(); NetDue.Reset(); return; }"), "one due who is in the fight again, or a scene, keeps his place");
		const size_t Stands = Run.find("if (!Hero->GetCharacterMovement()->IsMovingOnGround()) return;");
		Check(Stands != std::string::npos && Run.find("FoeNet.Step(") < Stands && Stands < Run.find("for (int32 I = NetDue.Num() - 1;"), "one who stayed due waits until Arin stands: in a jump or on the chain there is no ground round his feet, and that was a miss towards beaten");
		Check(Has(Body(Ch, "void ALGChapterDirector::StartBeat("), "NetDue.Reset();"), "a new beat or a new try begins with nobody due");
		Check(Back.find("ForgetFall();") != std::string::npos && Back.find("ForgetFall();") < Back.find("LGSolid::Place(") && Has(Back, "RiseFromBelow("), "his way there is no fall, and he climbs out beside the fight");
		Check(Has(Eh, "SinceStruck < 1.f") && Has(Eh, "bool IsBusy() const"), "struck a moment ago counts as busy");
	}

	std::printf("foe-net tests: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
