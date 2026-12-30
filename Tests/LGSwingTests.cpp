// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// which man a swing post takes, and the body its path is checked with (LGCore/LGSwing.h). The rule's arithmetic; the
// village's rings refuse the climb from the gate side and take the way down; every post of every chapter takes the QA
// tours' start, 1.5 m behind it, and refuses its own landing. Then the path check's bodies and the wiring in
// ALGPuzzleActor::FindUsable, ALGTetherAnchor and the chapter bot. Run by Tests/run-tests.sh: swing-tests <ue5>.
#include "LGCore/LGSwing.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace SW = LGCore::Swing;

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
static bool Near(double A, double B, double Tol = 0.01) { return std::fabs(A - B) <= Tol; }

// a post as its chapter's data has it (the game's metres: x, z), and as the engine holds it (Unreal cm: -z, x)
struct Post { const char* Id; SW::P2 At, Land; };
static SW::P2 Ue(const SW::P2& Js) { return { -Js.Y * 100.0, Js.X * 100.0 }; }
static const Post Posts[] = {
	{ "II post1", { -11.119634125295889, -100.5 }, { -9.41, -103.7 } },
	{ "II post2", { -6.19030260223245, -250.5 }, { -8.4, -254.0 } },
	{ "III stream_post", { 10.555327068756425, -258.5 }, { 11.11, -262.0 } },
	{ "IV mooring1", { -6.18, -120.5 }, { -6.63, -124.0 } },
	{ "IV mooring2", { 8.02, -242.5 }, { 9.4, -246.0 } },
	{ "VI pit_prop", { 5.64, -190.5 }, { 4.78, -194.0 } },
	{ "XI b2_ring1", { 1.6, -21.8 }, { 0.0, -17.0 } },
	{ "XI b2_ring2", { -1.6, -15.8 }, { 0.0, -10.8 } },
};

int main(int Argc, char** Argv)
{
	const std::string Ue5 = Argc > 1 ? Argv[1] : "..";

	// ---- the arithmetic: a post at the origin, its landing 4 m on along +Y
	{
		const SW::P2 P{ 0.0, 0.0 }, L{ 0.0, 4.0 };
		Check(Near(SW::ShortOfLandingM({ 0.0, -15.0 }, P, L), 19.0), "15 m before the post: 19 m short of the landing");
		Check(Near(SW::ShortOfLandingM({ 6.0, -15.0 }, P, L), 19.0), "6 m to the side of that: the same (measured along the post's line)");
		Check(Near(SW::ShortOfLandingM({ 0.0, 4.0 }, P, L), 0.0), "on the landing: 0");
		Check(Near(SW::ShortOfLandingM({ 3.0, 10.0 }, P, L), -6.0), "6 m past it: -6");
		Check(SW::Offers({ 0.0, -15.0 }, P, L) && SW::Offers({ 0.0, 0.0 }, P, L) && SW::Offers({ 2.0, 1.9 }, P, L), "taken before the post, at it, and up to 2 m short of the landing");
		Check(!SW::Offers({ 0.0, 2.1 }, P, L) && !SW::Offers({ 0.0, 4.0 }, P, L) && !SW::Offers({ -5.0, 12.0 }, P, L), "refused within 2 m of the landing's line, on it and beyond it");
		Check(SW::Offers({ 0.0, 2.0 }, P, L), "2 m short exactly is taken");
		Check(Near(SW::MinShortM, 2.0), "MinShortM is 2 m");
		// (a post on its own landing has no line: the plain distance)
		Check(SW::Offers({ 3.0, 0.0 }, P, P) && !SW::Offers({ 1.0, 1.0 }, P, P), "a post on its own landing takes a man 2 m or more from it, whichever side");
	}

	// ---- the Rimegorge's first post and the runs' own places
	{
		const Post& P1 = Posts[0];
		// "cut short at 22% (scenery in the way at V(X=10949.95, Y=-652.87, Z=-835.27))", 664 cm
		// from the landing, the arc lifted 620 cm: taken 3 s into the ambush from beyond the landing
		const SW::P2 Ambush{ -6.5287, -109.4995 };
		Check(!SW::Offers(Ambush, P1.At, P1.Land), "the man of s2-fall-ch2's ambush swing is refused");
		Check(SW::ShortOfLandingM(Ambush, P1.At, P1.Land) < -6.0 && SW::ShortOfLandingM(Ambush, P1.At, P1.Land) > -7.0, "he stood 6.5 m beyond the landing along the post's line");
		Check(!SW::Offers(Ue(Ambush), Ue(P1.At), Ue(P1.Land)) && Near(SW::ShortOfLandingM(Ue(Ambush), Ue(P1.At), Ue(P1.Land)) / 100.0, SW::ShortOfLandingM(Ambush, P1.At, P1.Land), 1e-6), "the same answer in Unreal's axes");
		const SW::P2 Died[] = { { -6.62, -109.35 }, { -6.34, -111.12 }, { -5.85, -107.70 } };
		for (const SW::P2& D : Died) Check(!SW::Offers(D, P1.At, P1.Land), "the ambush is fought beyond the landing: no swing from where he died");
		// the foes' own marks
		Check(!SW::Offers({ -6.16, -116.0 }, P1.At, P1.Land) && !SW::Offers({ 2.27, -124.0 }, P1.At, P1.Land), "nor from the ambush's own marks");
		// the crossing: swing1's checkpoint (-12.39, -80.0) and the bot's stop 15.5 m before the post
		Check(SW::Offers({ -12.392189699659934, -80.0 }, P1.At, P1.Land) && SW::Offers({ -12.08, -84.95 }, P1.At, P1.Land), "the crossing is taken: the beat's checkpoint and the near edge");
		Check(SW::Offers({ -12.0, -86.0 }, P1.At, P1.Land) && SW::Offers({ -5.0, -86.0 }, P1.At, P1.Land) && SW::Offers({ -19.0, -86.0 }, P1.At, P1.Land), "across the whole near lip");
		// the let-go spot of the crossing is the landing: V(X=10370.00, Y=-941.00, ...)
		Check(!SW::Offers({ -9.41, -103.7 }, P1.At, P1.Land), "landed, he is not taken again");
	}

	// ---- the village's two rings: each on the shrine side of its barricade, the way down
	{
		const Post& R1 = Posts[6];
		const Post& R2 = Posts[7];
		Check(!SW::Offers({ 0.0, 0.0 }, R2.At, R2.Land) && !SW::Offers({ 0.0, -6.3 }, R2.At, R2.Land) && !SW::Offers({ 0.0, -9.0 }, R2.At, R2.Land), "the climb comes to ring 2 from its landing's side: refused");
		Check(!SW::Offers({ 0.0, 0.0 }, R1.At, R1.Land) && !SW::Offers({ 0.0, -6.3 }, R1.At, R1.Land) && !SW::Offers({ 0.0, -15.5 }, R1.At, R1.Land), "and to ring 1 the same");
		// the way down: the beat's checkpoint (0, -24), the foot of the logs, the stone
		Check(SW::Offers({ 0.0, -24.0 }, R1.At, R1.Land) && SW::Offers({ 0.0, -20.8 }, R1.At, R1.Land) && SW::Offers({ -2.0, -20.8 }, R1.At, R1.Land) && SW::Offers({ 0.0, -28.0 }, R1.At, R1.Land), "the way down takes ring 1 from the checkpoint, from the stone and from the foot of the logs");
		Check(!SW::Offers(R1.Land, R1.At, R1.Land) && SW::Offers(R1.Land, R2.At, R2.Land), "landed from ring 1: ring 1 is done, ring 2 takes him");
		Check(!SW::Offers(R2.Land, R2.At, R2.Land) && !SW::Offers(R2.Land, R1.At, R1.Land), "landed from ring 2: neither");
		// the gate's fight (checkpoint (0, -12), the gate mouth at z -8 to 0)
		Check(!SW::Offers({ 0.0, -12.0 }, R2.At, R2.Land) && !SW::Offers({ 0.0, -12.0 }, R1.At, R1.Land) && !SW::Offers({ 2.5, -2.0 }, R2.At, R2.Land), "the fight at the gate mouth is beyond both landings");
	}

	// ---- every post: the QA tours stand him 1.5 m behind it (LGStoryTour, LGCameraQA); its own landing refuses
	for (const Post& P : Posts)
	{
		const double Dx = P.Land.X - P.At.X, Dy = P.Land.Y - P.At.Y, Len = std::sqrt(Dx * Dx + Dy * Dy);
		const SW::P2 Tour{ P.At.X - Dx / Len * 1.5, P.At.Y - Dy / Len * 1.5 };
		Check(Len > SW::MinShortM + 1.0, std::string(P.Id) + ": the landing is over 3 m from the post (a man beside the post is taken)");
		Check(SW::Offers(Tour, P.At, P.Land) && SW::Offers(P.At, P.At, P.Land), std::string(P.Id) + ": taken 1.5 m behind the post and at it");
		Check(!SW::Offers(P.Land, P.At, P.Land), std::string(P.Id) + ": refused on its landing");
		for (const double Past : { 1.0, 4.0, 12.0, 19.0 })
			Check(!SW::Offers({ P.Land.X + Dx / Len * Past, P.Land.Y + Dy / Len * Past }, P.At, P.Land), std::string(P.Id) + ": refused past its landing");
		Check(SW::Offers(Ue(Tour), Ue(P.At), Ue(P.Land)) && !SW::Offers(Ue(P.Land), Ue(P.At), Ue(P.Land)), std::string(P.Id) + ": the same in Unreal's axes");
	}

	// ---- the path check's bodies
	{
		Check(SW::PathChords == 16, "the arc is checked in 16 chords");
		Check(Near(SW::PathSkinCm(0), 4.0), "the first chord, from his feet: a body 4 cm thinner than his");
		bool bFlight = true;
		for (int K = 1; K < SW::PathChords; ++K) bFlight = bFlight && SW::PathSkinCm(K) < 0.f && SW::PathSkinCm(K) >= -2.f;
		Check(bFlight, "every later chord: a body no thinner than his (1 cm fatter, 2 at most)");
		// (a low arc sags under its chords: 2 * |F - 2 Low + L| / 8 / 16^2, 3.4 mm for the lowest arc, low point -120 cm)
		const double Sag = 2.0 * (110.0 + 2.0 * 120.0) / 8.0 / (SW::PathChords * SW::PathChords);
		Check(Sag < -SW::FlightSkinCm, "the fatter body covers the lowest arc's sag under its chords");
	}

	// ---- the wiring
	{
		const std::string Src = Ue5 + "/LastGod/Source/LastGod/";
		const std::string Puzzle = ReadFile(Src + "Private/LGPuzzle.cpp"), PuzzleH = ReadFile(Src + "Public/LGPuzzle.h"), Bot = ReadFile(Src + "Private/LGChapterBot.cpp"), Chr = ReadFile(Src + "Private/LGCharacter.cpp");
		Check(Has(Puzzle, "#include \"LGCore/LGSwing.h\""), "LGPuzzle.cpp includes the rule");
		// part 4's last gap: the walk's goal counted while he still hung on the chain, the scene began, and the swing then
		// gave him the controls back inside it (0.3 to 0.45 s later, in ten runs of ten)
		const std::string Chap = ReadFile(Src + "Private/LGChapter.cpp");
		Check(Has(Chap, "FVector::Dist2D(Hero->GetActorLocation(), Js(X, Z)) < R * 100.0 && !ALGTetherAnchor::Carries(Hero)"), "a place counts as reached once the swing has let him go");
		Check(Has(Body(Puzzle, "bool ALGTetherAnchor::Carries("), "It->T >= 0.f && It->Rider.Get() == Arin"), "carried: a post whose arc still runs, with him on it");
		Check(Has(Body(Puzzle, "void ALGTetherAnchor::Tick("), "if (!(Mode && Mode->GetDirector() && Mode->GetDirector()->InCutscene())) A->SetCinematic(false);"), "and the swing's end takes nothing from a scene that has begun");
		Check(Has(PuzzleH, "bool Offers(const FVector& InFrom, bool bSay = false) const;"), "ALGTetherAnchor::Offers is declared");
		const std::string Offers = Body(Puzzle, "bool ALGTetherAnchor::Offers(");
		Check(Has(Offers, "LGCore::Swing::Offers(Man, At, To)") && Has(Offers, "GetActorLocation()") && Has(Offers, "Land.X / 100.0"), "it asks the rule with him, the post and the landing in metres");
		Check(Has(Offers, "CVarSwingRule.GetValueOnGameThread() == 0") && Has(Puzzle, "TEXT(\"lg.SwingRule\"), 1,"), "lg.SwingRule 0 is the before run, 1 the default");
		Check(Has(Offers, "TEXT(\"Swing %s: not offered at %s, %.0f cm short of its landing along the post's line (%.0f or more is its take-off side)\")") && Has(Offers, "bSaidRefused = true;"), "the first refusal of a man in reach is logged, once a post");
		const std::string Find = Body(Puzzle, "ALGPuzzleActor* ALGPuzzleActor::FindUsable(");
		const size_t Front = Find.find("InFront(Arin, At, Range"), Rule = Find.find("if (Anchor && !Anchor->Offers(Arin->GetActorLocation(), true)) continue;"), Pick = Find.find("if (D < BestD)");
		Check(Front != std::string::npos && Rule != std::string::npos && Pick != std::string::npos && Front < Rule && Rule < Pick, "FindUsable passes over a post that does not take him (after the reach, before the pick): no prompt, no lit PULL, no press");
		const std::string Use = Body(Puzzle, "bool ALGTetherAnchor::TryUse(");
		Check(Has(Use, "if (!Arin || T >= 0.f || !Offers(Arin->GetActorLocation(), true)) return false;"), "TryUse refuses him too (the tours call it themselves)");
		Check(Has(Use, "LGSolid::PathClear(Arin, ArcAt(static_cast<float>(K) / Chords), ArcAt(static_cast<float>(K + 1) / Chords), bOwnBody ? LGCore::Swing::PathSkinCm(K) : LGCore::Swing::StartSkinCm, this)") && Has(Use, "const int32 Chords = LGCore::Swing::PathChords;"), "the path check takes each chord's body from the rule");
		Check(!Has(Use, "ArcAt((K + 1) / 16.f), 4.f, this)"), "and no longer a body 4 cm thinner on every chord");
		Check(Has(Body(Puzzle, "void ALGTetherAnchor::Build("), "TEXT(\"Swing %s (%s): post at %s, its landing at %s\")"), "every post logs where it and its landing were seated");
		// (the gate's lines stay as Tools/fall_gate.py reads them)
		Check(Has(Puzzle, "TEXT(\"Swing %s: let go at %s, %.0f cm from its landing\")") && Has(Puzzle, "TEXT(\"Swing %s: cut short at %.0f%% (scenery in the way at %s)\")"), "the let-go and cut-short lines are as the fall gate reads them");
		Check(Has(Bot, "FVector::Dist2D(A->GetActorLocation(), It->Ring()) < 4000.f && It->Offers(A->GetActorLocation()))"), "the chapter bot makes for a post only where the post takes him");
		// the press: a post is asked before the grab and the Tether Pull, so a post that does not take him leaves them the press
		const std::string Press = Body(Chr, "void ALGCharacter::InteractOrPull(");
		const size_t Piece = Press.find("ALGPuzzleActor::FindUsable(this)"), Grab = Press.find("Combo->TryGrab()"), Pull = Press.find("Combo->TetherPull();", Piece == std::string::npos ? 0 : Piece);
		Check(Piece != std::string::npos && Grab != std::string::npos && Pull != std::string::npos && Piece < Grab && Grab < Pull, "PULL asks the pieces first, then the grab, then the Tether Pull");
	}

	// ---- a post over a gap waits for the fight he stands in (LGCore::Swing::Waits)
	{
		using P2s = std::vector<SW::P2>;
		// the Rimegorge's patrol before the first gap, the ambush past it, and the last bend past the second
		const P2s Patrol{ { -13.06, -66.0 }, { -9.32, -70.0 }, { -12.17, -78.0 } }, Ambush{ { -7.56, -114.0 }, { 1.09, -118.0 }, { 0.47, -120.0 } }, Bend{ { -14.75, -270.0 }, { -11.36, -268.0 }, { -16.22, -264.0 } };
		const Post& P1 = Posts[0];
		const Post& P2 = Posts[1];
		Check(SW::Waits(true, true, Patrol, P1.At, P1.Land), "the patrol lives: the first post waits");
		Check(SW::Waits(true, true, P2s{ Patrol[2] }, P1.At, P1.Land), "one of them left: it still waits");
		Check(!SW::Waits(true, true, P2s{}, P1.At, P1.Land), "the last one down: it takes him");
		Check(!SW::Waits(true, true, Ambush, P1.At, P1.Land), "the ambush stands beyond the gap and he before it (a fall set him down there): it takes him across to them");
		Check(!SW::Waits(true, true, Bend, P2.At, P2.Land), "and the second post to the last bend's");
		Check(SW::Waits(true, true, P2s{ Ambush[0], { -10.0, -96.0 } }, P1.At, P1.Land), "one of them has come round to his side: it waits");
		Check(!SW::Waits(true, false, Patrol, P1.At, P1.Land), "a beat that waits for no foes (the swing itself): never");
		Check(!SW::Waits(false, true, Patrol, P1.At, P1.Land), "a post on level ground: never");
		for (const Post& P : Posts)
		{
			const SW::P2 Behind{ P.At.X - 4.0 * (P.Land.X - P.At.X), P.At.Y - 4.0 * (P.Land.Y - P.At.Y) }, Past{ 2.0 * P.Land.X - P.At.X, 2.0 * P.Land.Y - P.At.Y };
			Check(SW::Waits(true, true, P2s{ Behind }, P.At, P.Land) && !SW::Waits(true, true, P2s{ Past }, P.At, P.Land) && !SW::Waits(true, true, P2s{ P.Land }, P.At, P.Land), std::string(P.Id) + ": a foe before it keeps it, one on the landing or past it does not");
			// (the same line as for Arin: whoever is offered the swing where a foe stands has that foe on his own side)
			Check(SW::OnNearSide(Ue(Behind), Ue(P.At), Ue(P.Land)) == SW::OnNearSide({ Behind.X, Behind.Y }, P.At, P.Land), std::string(P.Id) + ": the same in the engine's centimetres and the game's metres");
		}
		// over a gap or not, by a look down along the way he comes
		double AtM = 0.0;
		Check(!SW::OverGap([](double) { return true; }, &AtM), "ground all the way: level");
		Check(SW::OverGap([](double M) { return M < 1.4 || M > 7.0; }, &AtM) && Near(AtM, 1.5), "a chasm from 1.4 to 7 m before the post: over a gap, found at 1.5 m");
		Check(SW::OverGap([](double M) { return M < 6.8; }, &AtM) && Near(AtM, 7.0), "a gap that begins 6.8 m before it is found too");
		int Looks = 0;
		SW::OverGap([&Looks](double) { ++Looks; return true; });
		Check(Looks == 16 && Near(SW::GapDeepM, 5.0), "16 looks of half a metre, once a post; 5 m deep is a gap");

		const std::string Src = Ue5 + "/LastGod/Source/LastGod/";
		const std::string Puzzle = ReadFile(Src + "Private/LGPuzzle.cpp"), Chr = ReadFile(Src + "Private/LGCharacter.cpp"), Ch = ReadFile(Src + "Private/LGChapter.cpp");
		Check(Has(Body(Puzzle, "bool ALGTetherAnchor::Offers("), "if (LGCore::Swing::Offers(Man, At, To)) return !WaitsForFight();"), "Offers asks it, so the prompt, the lit PULL, the press and the bot all do");
		const std::string Wait = Body(Puzzle, "bool ALGTetherAnchor::WaitsForFight(");
		Check(Has(Wait, "LGCore::Swing::Waits(bOverGap, bBeatWaits, Foes, PlanM(GetActorLocation()), PlanM(Land))") && Has(Wait, "Story->WaitsForFoes(Foes)") && Has(Wait, "CVarPostWaits.GetValueOnGameThread() == 0") && Has(Puzzle, "TEXT(\"lg.PostWaits\"), 1,"), "WaitsForFight asks the rule with the beat's foes; lg.PostWaits 0 is the before run");
		const std::string Build = Body(Puzzle, "void ALGTetherAnchor::Build(");
		Check(Has(Build, "LookForGap();"), "the look down is made once, as the post is built");
		const std::string Foes = Body(Ch, "bool ALGChapterDirector::WaitsForFoes(");
		Check(Has(Foes, "Alive()") && Has(Foes, "PendingSpawns") && Has(Foes, "Halves.Waits()") && Has(Foes, "BossAlive()"), "the living, those still to come, the second half and the boss count");
		const std::string Press = Body(Chr, "void ALGCharacter::InteractOrPull(");
		const size_t Pull = Press.find("const bool bPulled = Combo->TetherPull();"), Say = Press.find("if (!bPulled) ALGTetherAnchor::SayWaits(this);");
		Check(Pull != std::string::npos && Say != std::string::npos && Pull < Say, "he is told only when the press found nothing else to do");
		Check(Has(Body(Puzzle, "void ALGTetherAnchor::SayWaits("), "TEXT(\"Finish the fight first\")") && Has(Body(Ch, "bool ALGChapterDirector::SayOnceAFight("), "if (bFightToastSaid) return false;") && Has(Body(Ch, "void ALGChapterDirector::StartBeat("), "bFightToastSaid = false;"), "once a fight");
	}


	std::printf("swing tests: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
