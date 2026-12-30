// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// what a lens shows (LGCore/LGSceneLens.h; the scenes reviewed shot by shot, items SK-02, SK-03, SK-05, SK-13, SK-14,
// SK-15): the hearth that is never put away, the storyteller's line that keeps its shot, Arin's place in a boss's signature
// shot at the sizes of Veyr, Mardun and a later boss, the card without buttons, the kept shot's lamp, the view on a steep way up.
// Then the wiring. Run by Tests/run-tests.sh: scenelens-tests <repo>.
#include "LGCore/LGSceneLens.h"

#include <cstdio>
#include <fstream>
#include <sstream>

namespace SL = LGCore::SceneLens;

static int GChecks = 0, GFailed = 0;
static void Check(bool bOk, const std::string& What)
{
	++GChecks;
	if (!bOk) { ++GFailed; std::printf("FAIL: %s\n", What.c_str()); }
}
static std::string ReadFile(const std::string& P) { std::ifstream F(P, std::ios::binary); std::stringstream St; St << F.rdbuf(); return St.str(); }
static bool Has(const std::string& Hay, const std::string& Needle) { return !Hay.empty() && Hay.find(Needle) != std::string::npos; }
static std::string Body(const std::string& Src, const std::string& Sig)
{
	const size_t A = Src.find(Sig);
	if (A == std::string::npos) return std::string();
	const size_t B = Src.find("\n}\n", A);
	return Src.substr(A, B == std::string::npos ? std::string::npos : B - A);
}

struct FPick { float Off = 0.f, Reach = 1.f, Arin = 0.f, X0 = 0.f, X1 = 0.f, Lens = 0.f; };
// the guard's choice on open ground: Reach cm is where the whole boss fills 68% of the frame's height, Dist cm how far Arin stands
static FPick Choose(float ReachCm, float DistCm, bool bBlockRight = false)
{
	const float HTan = std::tan(20.f * 3.14159265f / 180.f);
	FPick Out;
	float Best = -1e9f;
	for (const float Off : SL::SigOffs)
		for (const float K : SL::SigReach)
		{
			const SL::FSigPlace A = SL::SigPlace(Off, ReachCm * K, DistCm, HTan), B = SL::SigPlace(Off, ReachCm * K * 0.88f, DistCm, HTan);
			const float O = Off * 3.14159265f / 180.f, Lens = std::sqrt(ReachCm * K * ReachCm * K + DistCm * DistCm - 2.f * ReachCm * K * DistCm * std::cos(O)) * 0.88f;
			const float Ar = SL::SigArinScore(A, B, Lens, false), Sc = SL::SigScore(!(bBlockRight && Off > 0.f), Ar, Off, K);
			if (Sc > Best) { Best = Sc; Out = { Off, K, Ar, std::fabs(A.X), std::fabs(B.X), Lens }; }
		}
	return Out;
}

int main(int Argc, char** Argv)
{
	const std::string Root = Argc > 1 ? Argv[1] : ".", Src = Root + "/LastGod/Source/LastGod/";

	// ---- SK-05
	Check(SL::StaysInScene("stone_ring_firepit") && SL::StaysInScene("stone_ring_firepit_drawn"), "the ring of stones stays");
	Check(!SL::StaysInScene("sm_barrel_01") && !SL::StaysInScene("sm_burned_log") && !SL::StaysInScene(""), "a barrel and a burned log still go");
	Check(!SL::HidesEffect(true, 300.f, true) && SL::HidesEffect(true, 119.f, true), "a hearth's fire goes only within 1.2 m of the lens, though its bounds hold it");
	Check(SL::HidesEffect(true, 300.f, false) && SL::HidesEffect(false, 100.f, false) && !SL::HidesEffect(false, 300.f, false), "every other effect as before");

	// ---- SK-03
	Check(SL::KeepsOwnShot(true, false, false) && SL::KeepsOwnShot(false, true, false), "a voice's keyed line and its wide line keep their shot");
	Check(!SL::KeepsOwnShot(false, false, false) && !SL::KeepsOwnShot(true, false, true) && !SL::KeepsOwnShot(false, true, true), "an unmarked line, and a speaker with a body, go the old way");

	// ---- part 13: a kept shot has the lamp of its own line only (LS_B2C3_Late: the Girl's last words at 17.81, the silent shot of Arin at 20.76)
	{
		const float At[] = { 0.25f, 4.31f, 10.51f, 14.5f, 17.81f };
		Check(SL::KeptLine(At, 5, 20.76f, 23.16f, 20.8f) == -1 && SL::KeptLine(At, 5, 20.76f, 23.16f, 23.1f) == -1, "a silent shot after the last line has no lamp: the last speaker's burnt whoever stood near");
		Check(SL::KeptLine(At, 5, 7.26f, 10.26f, 9.f) == -1, "nor has a silent one between two lines");
		Check(SL::KeptLine(At, 5, 4.06f, 7.26f, 4.06f) == 1 && SL::KeptLine(At, 5, 4.06f, 7.26f, 7.2f) == 1, "a shot with a line has that line's, from its first picture to its last");
		Check(SL::KeptLine(At, 5, 14.25f, 14.45f, 14.3f) == 3, "the silent head of a shot is kept to a moment before its words: their lamp is there already");
		Check(SL::KeptLine(At, 5, 10.26f, 20.76f, 12.f) == 2 && SL::KeptLine(At, 5, 10.26f, 20.76f, 15.f) == 3, "of several lines in one shot the last one begun");
		Check(SL::KeptLine(nullptr, 0, 0.f, 9.f, 1.f) == -1, "a scene without words");
		Check(Has(ReadFile(Src + "Private/LGCameraGuard.cpp"), "Said = D->KeptLine(Keep)"), "the guard asks for the shot's own line");
	}

	// ---- SK-02: the reach at which each fills 68% of the height (the runs: Veyr 18.3 m, Mardun 29.9, a later boss 12.9)
	struct FBoss { const char* Name; float Reach, Near, Far; };
	for (const FBoss& B : { FBoss{ "Veyr", 1825.f, 400.f, 1200.f }, FBoss{ "Mardun", 2993.f, 500.f, 1800.f }, FBoss{ "a boss of a man's size", 1288.f, 400.f, 800.f } })
		for (float D = B.Near; D <= B.Far; D += 50.f)
		{
			const FPick P = Choose(B.Reach, D);
			Check(P.Arin > 0.f && P.X0 >= SL::SigInLo && P.X1 <= SL::SigInHi && P.Lens >= SL::SigArinMinCm,
				std::string(B.Name) + ": Arin " + std::to_string(D) + " cm off stands beside him, from the first frame to the last of the push-in (at " + std::to_string(P.X0) + " > " + std::to_string(P.X1) + ")");
		}
	Check(Choose(1825.f, 800.f).Off > 0.f && Choose(1825.f, 800.f, true).Off < 0.f && Choose(1825.f, 800.f, true).Arin > 0.f, "with a wall on one side he is filmed from the other");
	{
		// (nobody can be shown at both: Arin 30 m off a man-sized boss: the three-quarter view as before)
		const FPick P = Choose(1059.f, 3000.f);
		Check(P.Arin < 0.f && std::fabs(P.Off) == 35.f && P.Reach == 1.f, "with Arin too far off for one frame it is the shot of 1.0.50");
	}
	{
		SL::FSigPlace In, Edge, Before;
		In.bInFrame = Edge.bInFrame = Before.bInFrame = true;
		In.X = -0.5f; Edge.X = 0.8f; Before.X = 0.05f;
		SL::FSigPlace Cut = In;
		Cut.bInFrame = false;
		Check(SL::SigArinScore(In, In, 600.f, false) == 6.f && SL::SigArinScore(In, In, 450.f, false) == 0.f, "in the band he is worth 6 from 5 m on, nearer nothing");
		Check(SL::SigArinScore(Edge, Edge, 900.f, false) == -6.f && SL::SigArinScore(In, Cut, 900.f, false) == -6.f, "in the outer quarter, or cut by the edge as the lens comes in: -6");
		Check(SL::SigArinScore(Before, Before, 900.f, false) < -6.f, "his back before the boss is worse than out of the frame");
		Check(SL::SigScore(true, SL::SigArinScore(In, In, 900.f, true), 12.f, 1.f) < SL::SigScore(true, -7.f, 75.f, 1.5f), "hidden by the boss: any other clear angle first");
		Check(SL::SigScore(true, -7.f, 75.f, 1.5f) > SL::SigScore(false, 6.f, 35.f, 1.f), "a clear view of the boss comes before Arin's place");
		// a tree close to the lens hid Arin for a second of Veyr's three
		const float Seen = SL::SigArinScore(In, In, 900.f, false);
		Check(SL::SigSeen(Seen, false, false) == Seen && SL::SigSeen(Seen, true, false) == -SL::SigSceneryCost, "scenery over Arin takes all he is worth and more");
		float WorstClear = 1e9f, BestHid = -1e9f, BestBlind = -1e9f;
		for (const float Off : SL::SigOffs)
			for (const float K : SL::SigReach)
			{
				WorstClear = std::min(WorstClear, SL::SigScore(true, SL::SigSeen(-SL::SigBeforeCost, false, false), Off, K));
				BestHid = std::max(BestHid, SL::SigScore(true, SL::SigSeen(Seen, true, false), Off, K));
				BestBlind = std::max(BestBlind, SL::SigScore(false, SL::SigSeen(Seen, false, false), Off, K));
			}
		Check(WorstClear > BestHid, "behind a tree is worse than any clear lens that leaves him out or shows his back");
		Check(SL::SigScore(true, SL::SigSeen(Seen, true, true), 75.f, 1.5f) > SL::SigScore(false, SL::SigSeen(-SL::SigArinWorth, false, false), 75.f, 1.5f), "and still a shot, where no other lens sees the boss");
		Check(SL::SigSeen(-SL::SigArinWorth, true, false) == -SL::SigArinWorth && SL::SigSeen(Seen, false, true) == Seen - SL::SigTightCost, "out of the frame nothing hides him; scenery close to the boss costs a little");
		Check(SL::SigAlong[0] == 0.f && SL::SigAlong[2] == 1.f && SL::SigRoomCm >= 15.f, "asked from the first picture of the push-in to its last, with room");
	}
	Check(SL::SigHidesButtons(3.f) && SL::SigHidesButtons(0.21f) && !SL::SigHidesButtons(0.19f), "the buttons are off the shot until 0.2 s before play");

	// ---- SK-14
	Check(SL::FullCard(0.02f, false, false, true) && !SL::FullCard(0.f, false, false, true), "a card with a picture, as long as it is seen");
	Check(!SL::FullCard(1.f, true, false, true) && !SL::FullCard(1.f, false, true, true) && !SL::FullCard(1.f, false, false, false), "not a place card, an introduction's title or a card without a picture");

	// ---- SK-15
	Check(SL::LampLux(0.0) == 0.f && SL::LampLux(-3.0) == 0.f && SL::LampLux(5.0) == 5.f && SL::LampLux(400.0) == SL::KeyLuxMost, "a line's lamp: none unless asked for, never a floodlight");
	Check(std::fabs(SL::LampCandelas(SL::TalkLux, 3.f) - 54.f) < 0.01f && SL::LampCandelas(6.f, 0.1f) == 1.f && SL::LampCandelas(12.f, 50.f) == 900.f, "the lamp's strength as it was: 6 lux at the face, 1 to 900 candela");

	// ---- SK-13
	{
		const bool G3[3] = { true, true, true }, G1[3] = { true, false, false };
		const float Steep[3] = { 210.f, 240.f, 270.f }, Flat[3] = { 0.f, 10.f, -20.f }, Rock[3] = { 10.f, 140.f, 0.f }, Down[3] = { -200.f, -230.f, -260.f };
		Check(SL::IsClimb(Steep, G3, 3) && !SL::IsClimb(Flat, G3, 3) && !SL::IsClimb(Rock, G3, 3) && !SL::IsClimb(Down, G3, 3) && !SL::IsClimb(Steep, G1, 3), "a climb is ground over a metre higher at two of the three places");
		for (const float Dt : { 1.f / 30.f, 1.f / 60.f })
		{
			float Mix = 0.f, Floor = SL::ClimbPitchMin, T = 0.f, Last = -30.f, Step = 0.f;
			while (Mix < 1.f && T < 2.f) { Mix = SL::ClimbMix(Mix, true, Dt); T += Dt; const float P = SL::ClimbPitch(-30.f, Floor, Mix); Step = std::max(Step, (P - Last) / Dt); Last = P; }
			Check(std::fabs(T - SL::ClimbBlendS) < 0.05f && std::fabs(Last - SL::ClimbPitchMin) < 0.01f, "the view is up at 8 degrees after half a second");
			Check(Step < 70.f, "and never turns faster than 70 degrees a second on the way");
			// the finger: he looks 25 degrees down, and it follows him; he lets go, and 2.5 s later it eases home
			for (T = 0.f; T < 0.7f; T += Dt) Floor = SL::ClimbFloor(Floor, -25.f, true, Dt);
			Check(std::fabs(SL::ClimbPitch(-25.f, Floor, 1.f) + 25.f) < 0.5f, "his own finger looks as far down as it likes");
			for (T = 0.f; T < 0.7f; T += Dt) Floor = SL::ClimbFloor(Floor, -25.f, false, Dt);
			Check(std::fabs(Floor - SL::ClimbPitchMin) < 0.5f, "and the floor is back when he has let go");
		}
		float Hold = 0.f;
		Check(!SL::ClimbHolds(Hold, false, 0.03f) && SL::ClimbHolds(Hold, true, 0.03f), "a climb seen counts at once");
		for (int I = 0; I < 33; ++I) SL::ClimbHolds(Hold, false, 1.f / 30.f);
		Check(Hold > 0.f, "a landing of a second does not let the view down between two flights");
		for (int I = 0; I < 6; ++I) SL::ClimbHolds(Hold, false, 1.f / 30.f);
		Check(Hold == 0.f, "and the flat after it does");
		Check(SL::ClimbPitch(-6.f, -8.f, 1.f) == -6.f && SL::ClimbPitch(20.f, -8.f, 1.f) == 20.f && SL::ClimbPitch(-20.f, -8.f, 0.f) == -20.f, "a view already level or up is left alone, and every view on flat ground");
	}

	{
		// a cut of the scene's own under a kept line: the step between the shots is not shown, the new shot is, at every pace
		for (const float Fps : { 20.f, 30.f, 60.f, 120.f })
		{
			float Held = 0.f;
			while (SL::BetweenShots(Held)) Held += 1.f / Fps;
			Check(Held > 1.f / 30.f && Held < 0.1f, "the lens before a cut stays over one step of the sequence and no longer, at " + std::to_string(int(Fps)) + " a second (" + std::to_string(Held) + " s)");
		}
	}

	// ---- the second reading of the 59 scenes, 1: nothing goes before the player's eyes
	Check(SL::MayPutAway(true, true) && SL::MayPutAway(false, false) && SL::MayPutAway(true, false) && !SL::MayPutAway(false, true), "a thing goes with the cut or unseen, never out of a running picture");
	{
		const double Ht = std::tan(20.0 * 3.14159265 / 180.0), Vt = Ht / 2.162;
		auto Box = [&](double X, double Y, double Z, double R)
		{
			SL::FAhead P[8];
			for (int K = 0; K < 8; ++K) P[K] = { X + (K & 1 ? R : -R), Y + (K & 2 ? R : -R), Z + (K & 4 ? R : -R) };
			return SL::BoxInPicture(P, Ht, Vt);
		};
		Check(Box(600, 0, 0, 40) && Box(600, 210, 0, 40), "a thing in the picture, and one its edge cuts");
		Check(!Box(600, 300, 0, 40) && !Box(600, 0, 200, 40), "beside the picture, and over it");
		Check(!Box(-300, 0, 0, 40), "behind the lens");
		Check(Box(0, 0, 0, 100) && Box(100, 0, 0, 300), "round the lens, and a wall that fills the picture with no corner in it");
		Check(!Box(0, 300, 0, 100), "beside the lens, level with it");
	}

	// ---- 2: the one a silent shot is of
	Check(SL::MayBeSubject(true, true, false, 600.f), "one of the scene's own in the picture");
	Check(!SL::MayBeSubject(false, true, false, 600.f) && !SL::MayBeSubject(true, false, false, 600.f) && !SL::MayBeSubject(true, true, true, 600.f) && !SL::MayBeSubject(true, true, false, 2900.f),
		"not a cow or a neighbour, not one outside the picture, not Mardun under his ice, not somebody 29 m away");

	Check(!SL::ReactionFits(0.15f) && SL::ReactionFits(0.8f), "no look at the listener for the last 0.15 s of a scene");

	// ---- 3: the lamp between two lines
	{
		int Which = -1;
		// (a shot from 10 to 20 s: a line of 4 lux from 11 to 14, one of none from 15 to 19.85; another shot's line after it)
		const SL::FShotLine L[3] = { { 11.f, 14.f, 4.f }, { 15.f, 19.85f, 0.f }, { 21.f, 24.f, 6.f } };
		Check(SL::ShotLamp(L, 3, 10.f, 20.f, 10.5f, Which) == 4.f && Which == 0, "before the first line its lamp is there already");
		Check(SL::ShotLamp(L, 3, 10.f, 20.f, 14.5f, Which) == 4.f && Which == 0, "between two lines the one just said");
		Check(SL::ShotLamp(L, 3, 10.f, 20.f, 19.9f, Which) == 0.f && Which == 1, "and none in the last 0.15 s before the cut when its line had none (a face went white there)");
		Check(SL::ShotLamp(L, 3, 20.f, 26.f, 20.2f, Which) == 6.f && Which == 2, "after the cut the next shot's own line");
		Check(SL::ShotLamp(L, 3, 26.f, 30.f, 27.f, Which) == SL::LampNone && Which == -1, "a shot without a line: as before");
		const SL::FShotLine V[2] = { { 1.f, 5.f, SL::LampLeave }, { 6.f, 8.f, 4.f } };
		Check(SL::ShotLamp(V, 2, 0.f, 10.f, 5.5f, Which) == SL::LampLeave && SL::ShotLamp(V, 1, 0.f, 10.f, 0.5f, Which) == SL::LampNone && SL::ShotLamp(V, 2, 0.f, 10.f, 0.5f, Which) == 4.f, "after a voice's line the lamp stays as that line had it");
	}

	// ---- 4: the lift
	Check(!SL::LiftHelps(0.8f, 0.4f) && !SL::LiftHelps(0.8f, 0.9f) && SL::LiftHelps(0.4f, 0.8f), "a lens with a free view stays down, one with a cart before it goes up");

	Check(SL::ClearMay(true, false, 0.f) == 60.f && SL::ClearMay(true, true, 900.f) == 60.f, "a shot that stands is cleared by 60 cm at most");
	Check(SL::ClearMay(false, true, 300.f) == 180.f && SL::ClearMay(false, true, 90.f) == 0.f && SL::ClearMay(false, true, 2000.f) == 360.f, "and no lens is stepped up to or past the one it looks at");

	Check(SL::StillRising(0.f) && SL::StillRising(0.5f) && !SL::StillRising(1.f), "the first line is judged once he stands");

	// ---- 5: a boss's mist goes with the cut nearest its second
	{
		const float Cuts[3] = { 4.f, 21.5f, 30.f };
		Check(SL::MistEnds(21.45f, Cuts, 3) == 21.5f && SL::MistEnds(21.55f, Cuts, 3) == 21.5f, "a mist set 0.05 s before or after the cut to the face goes with that cut");
		Check(SL::MistEnds(25.f, Cuts, 3) == 25.f && SL::MistEnds(21.45f, Cuts, 0) == 21.45f, "one set in the middle of a shot, or in a film whose cuts are not known, goes at its own second");
	}

	// ---- the wiring
	const std::string G = ReadFile(Src + "Private/LGCameraGuard.cpp"), M = ReadFile(Src + "Private/LGCameraManager.cpp"), T = ReadFile(Src + "Private/LGTouch.cpp"), H = ReadFile(Src + "Private/LGHUD.cpp"),
		C = ReadFile(Src + "Private/LGChapter.cpp"), E = ReadFile(Src + "Private/LGEnemy.cpp");
	for (const char* Sw : { "lg.HearthStays", "lg.KeepKeyed", "lg.SigHero", "lg.KeptLamp", "lg.NothingVanishes", "lg.KeyedStands", "lg.SilenceLamp", "lg.FreeViewStays" }) Check(Has(G, std::string("TEXT(\"") + Sw + "\"), 1,"), std::string(Sw) + " is on by default");
	Check(Has(M, "TEXT(\"lg.ClimbView\"), 1,") && Has(T, "TEXT(\"lg.SigButtons\"), 1,") && Has(C, "TEXT(\"lg.CleanCard\"), 1,"), "lg.ClimbView, lg.SigButtons and lg.CleanCard are on by default");
	Check(Has(Body(G, "void ULGCameraGuard::CineR9("), "|| HearthStays(C)) return true;") && Has(Body(G, "void ULGCameraGuard::ClearCineView("), "|| HearthStays(C)) return false;") && Has(Body(G, "void ULGCameraGuard::ClearCineViewR8("), "if (HearthStays(M)) return true;"),
		"all three rules that clear a scene's lens leave the hearth");
	Check(Has(Body(G, "void ULGCameraGuard::ClearCineViewR8("), "SceneLens::HidesEffect(") && Has(Body(G, "void ULGCameraGuard::ClearCineViewR8("), "TEXT(\"NS_Fire\")"), "and its fire");
	Check(Has(G, "LastKeyLoc) > 40.f && LGCore::SceneLens::BetweenShots(HeldCutS))") && Has(G, "if (bCine) HeldCutS += Dt;") && Has(G, "HeldLensFov = 0.f;\n	HeldCutS = 0.f;"), "a scene's cut under a kept line is seen once that step is over");
	{
		// (every hide of a scene goes through PutAway, which SceneSeen can take back; no other place hides for a scene's lens)
		int Hides = 0, Named = 0;
		for (const char* Fn : { "void ULGCameraGuard::CineR9(", "void ULGCameraGuard::ClearCineView(", "void ULGCameraGuard::ClearCineViewR8(" })
		{
			const std::string B = Body(G, Fn);
			for (size_t P = B.find("CineHidden.Add("); P != std::string::npos; P = B.find("CineHidden.Add(", P + 1)) ++Hides;
			for (size_t P = B.find("Saved.Add(K, X);"); P != std::string::npos; P = B.find("Saved.Add(K, X);", P + 1)) ++Hides;
			for (size_t P = B.find("PutAway("); P != std::string::npos; P = B.find("PutAway(", P + 1)) ++Named;
			Check(Has(B, "Stays("), std::string(Fn) + " asks what stays");
		}
		Check(Hides == 5 && Named == Hides, "all " + std::to_string(Hides) + " hides of a scene are noted, " + std::to_string(Named));
	}
	Check(Has(Body(G, "void ULGCameraGuard::SceneSeen("), "SL::MayPutAway(bFresh, bSeen)") && Has(Body(G, "void ULGCameraGuard::SceneSeen("), "C->SetHiddenInGame(false);") && Has(Body(G, "bool ULGCameraGuard::ModifyCamera("), "SceneSeen(D, SceneKeyed, InOutPOV, Dt);"),
		"and what the player saw comes back before the frame is drawn, whichever rule made the shot");
	Check(Has(Body(G, "bool ULGCameraGuard::Stays("), "TEXT(\"LGStays\")") && Has(ReadFile(Src + "Private/LGArenaDress.cpp"), "TEXT(\"stays\")"), "\"stays\" in the data keeps a thing for good");
	Check(Has(Body(G, "void ULGCameraGuard::Cine("), "if (!Speaker && LGUE3::On() && CVarKeyedStands") && Has(Body(G, "void ULGCameraGuard::Cine("), "CineR9(Arin, Of, nullptr, bCut, Dt, POV, true);"), "in a silence the keyed shot stands");
	Check(Has(Body(G, "void ULGCameraGuard::Cine("), "else SilentLamp(Arin, D, Subject, POV, Dt);") && Has(C, "SL::ShotLamp(Lines.GetData()"), "and its lamp is the shot's");
	Check(Has(Body(G, "void ULGCameraGuard::CineR9("), "LiftHelps(Low, High)"), "the lift asks whether it helps");
	Check(Has(Body(G, "bool ULGCameraGuard::KeyedLineHolds("), "if (!R36KeyedOk && !bOn && LGCore::SceneLens::StillRising(D->GetSceneTime() - D->GetSceneOpenedAt())) { R36KeyedText.Empty(); return true; }"), "a kept shot is not thrown away before its speaker has risen into it");
	{
		const std::string Cl = Body(G, "void ULGCameraGuard::ClearCineView("), Ci = Body(G, "void ULGCameraGuard::Cine(");
		Check(Has(Cl, "SceneLens::ClearMay(bStands, bAt,") && Has(Cl, "> May + 1.f) { POV.Location = Keyed; break; }"), "a lens that cannot be cleared by a little stays where it was keyed");
		Check(Has(Ci, "ClearCineView(Arin, Of, POV, true);") && Has(Ci, "POV.Location = L0 = KeyedAt;") && Has(Ci, "if (D->HoldsShots() && FVector::Dist(POV.Location, KeyedAt) >"), "a held or kept shot is not moved by any of them");
	}
	Check(Has(C, "USkeletalMeshComponent* Own = LG::DressFatherHead(C);") && Has(C, "MakeYoung(C, Own);") && Has(C, "TEXT(\"lg.YoungHeads\"), 1,"), "a young father has the father's own face too, never the body's bare head without eyes");
	Check(Has(C, "P->TryGetBoolField(TEXT(\"young\"), bYoung)") && Has(C, "else if (bYoung)"), "and \"young\" in the data makes its hair dark");
	{
		const std::string Y = Body(C, "static void MakeYoung(");
		Check(Has(Y, "MI_ArinV7L_%s") && Has(Y, "TEXT(\"Hair\"), TEXT(\"Beard\"), TEXT(\"Brow\")"), "with the hair his face was made from");
		Check(Has(Y, "TEXT(\"FaceSkin\")") && Has(Y, "Body->SetMaterialByName(TEXT(\"Skin\"), Skin);"), "and one young skin from his face to his body: no grey round the hair, no seam at the neck");
		Check(Has(Y, "Mine->SetScalarParameterValue(TEXT(\"EmberIntensity\"), 0.f);") && Has(Y, "Mine->SetScalarParameterValue(TEXT(\"CrackStrength\"), 0.f);") && Has(C, "Arm = bYoung && Own ? nullptr : LG::FatherArm()"), "his breastbone and forearms are of the same skin, without Arin's fire");
	}
	// ---- "raise": a shot keyed too low for where its people stand
	{
		const SL::FRaise All[] = { { 11.6f, 60.f, -1.f, 0.f }, { 20.f, 10.f, 2.f, 30.f } };
		Check(SL::RaiseOf(All, 2, 10.7f, 12.5f).UpCm == 60.f && SL::RaiseOf(All, 2, 10.7f, 12.5f).Tilt == -1.f, "the shot its second lies in is raised");
		Check(SL::RaiseOf(All, 2, 3.f, 10.7f).UpCm == 0.f && SL::RaiseOf(All, 2, 12.5f, 18.13f).UpCm == 0.f && SL::RaiseOf(All, 2, 12.5f, 18.13f).Tilt == 0.f, "the shots before and after it are not");
		Check(SL::RaiseOf(All, 2, 18.13f, 21.76f).UpCm == 10.f && SL::RaiseOf(All, 2, 18.13f, 21.76f).BackCm == 30.f, "each of a scene's raised shots has its own");
		Check(SL::RaiseOf(All, 2, 11.6f, 12.f).UpCm == 60.f && SL::RaiseOf(All, 2, 10.f, 11.6f).UpCm == 0.f, "a second on the cut belongs to the shot that begins there");
		Check(SL::RaiseOf(nullptr, 0, 0.f, 99.f).UpCm == 0.f, "a scene without the word stands as it was keyed");
		const std::string Mod = Body(G, "bool ULGCameraGuard::ModifyCamera(");
		const size_t Aim = Mod.find("ULGLivingFire::AimEnding("), Up = Mod.find("D->RaiseShot(InOutPOV);"), In = Mod.find("const FMinimalViewInfo KeyedIn = InOutPOV;");
		Check(Aim != std::string::npos && Up != std::string::npos && In != std::string::npos && Aim < Up && Up < In, "it is raised before every rule of the scene's lens");
		Check(Has(C, "TryGetArrayField(TEXT(\"raise\"), Raises)") && Has(C, "CutRaises.Reset();") && Has(Body(C, "void ALGChapterDirector::RaiseShot("), "SequencePlayer->GetCurrentTime()"), "from the scene's data, by the film's own clock");
		int Emptied = 0;
		for (size_t P = C.find("CutRaises.Reset();"); P != std::string::npos; P = C.find("CutRaises.Reset();", P + 1)) ++Emptied;
		Check(Emptied == 2, "the list is empty when a scene begins and when it ends, skipped or not");
	}
	Check(Has(ReadFile(Src + "Private/LGArenaDress.cpp"), "TryGetBoolField(TEXT(\"always\"), bAlways) && bAlways) C->SetBoundsScale(6.f);"), "\"always\" on an arena's prop: never taken for hidden by the shot before");
	Check(Has(C, "TryGetNumberField(TEXT(\"mistUntil\"), MistS)") && Has(C, "FindComponentByClass<ULGBossLook>()) Look->Extinguish();") && Has(C, "CutsceneTime >= LGCore::SceneLens::MistEnds(M.Until, CutTimes.GetData(), CutTimes.Num())") && Has(C, "CutMists.Reset();"), "\"mistUntil\": the boss look's mist goes at its second, and with the scene's end");
	Check(Has(C, "TEXT(\"lg.OwnColours\"), 1,") && Has(C, "HasTypedField<EJson::Object>(TEXT(\"tint\")) && CVarOwnColours"), "a person's own \"tint\" and \"ember\" count without \"r6\" or \"r7\"");
	Check(Has(G, "NL->Speaker.IsEmpty() && !KeepsOwnShot(NL, nullptr) && R37NarrationShot("), "no medium shot of Arin over a marked line out of a sequence");
	Check(Has(Body(G, "void ULGCameraGuard::Cine("), "KeepsOwnShot(Line, Speaker)") && Has(Body(G, "bool ULGCameraGuard::R36SpeakerShot("), "if (KeepsOwnShot(Ln, Sp))"), "nor in one, nor a turn to whoever stands nearest");
	Check(Has(Body(G, "bool ULGCameraGuard::R37SignatureShot("), "SL::SigScore(bClear, ArinScore, Off, K)") && Has(Body(G, "bool ULGCameraGuard::R37SignatureShot("), "R37SigClear = bClear;"), "the signature shot weighs Arin and still knows a clear view from a blocked one");
	{
		const std::string Sig = Body(G, "bool ULGCameraGuard::R37SignatureShot(");
		Check(Has(Sig, "for (const float U : SL::SigAlong)") && Has(Sig, "SolidCovers(Arin, SigNear, Lu, AH, AC, SL::SigRoomCm)") && Has(Sig, "SolidCovers(Arin, SigNear, Lu, H, C, SL::SigRoomCm)") && Has(Sig, "ArinScore = SL::SigSeen(ArinScore, bOverArin, bOverBoss);") && Has(Sig, "LGCore::SceneLens::SigPushIn *"),
			"the signature shot asks a free view of Arin as of the boss, along the way it goes");
		Check(!Has(Sig, "SetHiddenInGame") && !Has(Sig, "SetVisibility"), "and hides nothing for it");
	}
	Check(Has(Body(E, "bool ALGEnemy::TickSignature("), "SignatureLeft = 3.f;") && SL::SigSeconds == 3.f, "the shot is as long as the buttons think it is");
	Check(Has(Body(E, "bool ALGEnemy::TickSignature("), "bSignatureComing = bSteady && !Shown.Contains(") && Has(T, "if (E->SignatureComing()) return"), "nor do they come up for the 0.6 s before it, unless it will not be shown (a retry)");
	Check(Has(Body(T, "void ULGTouchWidget::TickAuto("), "RC.A *= Opacity;"), "RUN's ring goes with the other buttons");
	Check(Has(Body(T, "void ULGTouchWidget::NativeTick("), "if (bSigHides) Opacity = 0.f;") && Has(Body(T, "void ULGTouchWidget::NativeTick("), "GetDirector()->FullCardUp()"), "the buttons leave the signature shot at once, and the full card");
	{
		// and any scene of the story opens clean: no rings over its first picture, no name said over the play before it. What the
		// scene's own beat raises beside it (the clock at 0) and a card with a picture stay
		const std::string Tick = Body(T, "void ULGTouchWidget::NativeTick("), Play = Body(C, "void ALGChapterDirector::PlaySequence(");
		const size_t In = Tick.find("if (bCine && !bWasCine)"), Clean = Tick.find("if (Mode && Mode->GetDirector() && Mode->GetDirector()->InCutscene()) Opacity = 0.f;"), Was = Tick.find("bWasCine = bCine;");
		Check(In != std::string::npos && In < Clean && Clean < Was, "the buttons are gone in the picture a scene begins in");
		Check(Has(Play, "if (TitleTime > 0.f && *LGCore::Book::CardArt(TCHAR_TO_UTF8(*Title), TCHAR_TO_UTF8(*TitleSub)) == 0) TitleTime = -1.f;"), "a name from the play before does not lie over the scene");
		Check(Has(Body(C, "void ALGChapterDirector::ShowCard("), "TitleTime = 0.f;"), "the scene's own title begins at 0 and is not taken for one");
	}
	Check(Has(H, "SceneFrames = bScene || bCard ? LGCore::PlayWords::FramesAfterScene : FMath::Max(0, SceneFrames - 1);") && Has(H, "const float Play = SceneFrames > 0 ? 0.f") && Has(Body(H, "void ULGHudWidget::TickObjectiveArrow("), "FullCardUp()"), "the goal line, the bars and the arrow leave the full card");
	Check(Has(C, "L.Num() > 5 && L[5]->TryGetNumber(Lux)") && Has(Body(G, "void ULGCameraGuard::KeptLamp("), "Line->KeyLux <= 0.f"), "the kept shot's lamp is the line's sixth element");
	Check(Has(Body(M, "void ALGCameraManager::DoUpdateCamera("), "HoldClimb(Arin, !bDrake && !bGiantView && !bBossNear && !bLookUp && Arin->WantsAutoFrame() && !Arin->GetLockTarget()"), "the climb's view keeps out of a boss's fight, a lock-on, his own look-up and a camera set by hand");
	Check(!Has(Body(M, "bool ALGCameraManager::HoldClimb("), "SetHiddenInGame") && !Has(Body(G, "void ULGCameraGuard::KeptLamp("), "SetHiddenInGame"), "nothing is hidden in play for any of it");

	std::printf("scenelens-tests: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
