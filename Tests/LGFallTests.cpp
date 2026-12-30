// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// falls (LGCore/LGFall.h): a fall into a
// chasm, a pit or past the kill height, or a landing 13 m or more down, is his death: the lens holds at the edge, a cry,
// a fade, the death flow, and the respawn on the ground he left, backed off the edge. Under 13 m it is a hard landing
// that costs health by the drop and never kills. This checks the rules, then the wiring: the character, the chapter's
// kill height and pits, the play bounds, the game mode's respawn, the camera's hold, and that no lift back to the rim
// is left in play (the bots and QA keep it, UsesFallRescue).
// Run by Tests/run-tests.sh: fall-tests <ue5>.
#include "LGCore/LGFall.h"
#include "LGCore/LGPit.h"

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
static std::string ReadFile(const std::string& P) { std::ifstream F(P, std::ios::binary); std::stringstream S; S << F.rdbuf(); return S.str(); }
static bool Has(const std::string& Hay, const std::string& Needle) { return Hay.find(Needle) != std::string::npos; }
static size_t Count(const std::string& Hay, const std::string& Needle)
{
	size_t N = 0;
	for (size_t At = Hay.find(Needle); At != std::string::npos; At = Hay.find(Needle, At + Needle.size())) ++N;
	return N;
}
// the text of one function, from its signature to the next one at column 0
static std::string Body(const std::string& Src, const std::string& Sig)
{
	const size_t A = Src.find(Sig);
	if (A == std::string::npos) return std::string();
	const size_t B = Src.find("\n}\n", A);
	return Src.substr(A, B == std::string::npos ? std::string::npos : B - A);
}

// ---- a body under his fall. The world under him as a column: what a trace straight down
// meets, by height (metres over the low ground), a body (a foe's capsule top) or something solid
struct FThing { float TopM; bool bBody; };
// the judge's reading of the column from FromM down, ReachM far: the rule's (each body met left out, the trace made again)
// or the old one's (the first thing met, a body read as nothing there). Traces: how many were made
static bool SolidUnder(const std::vector<FThing>& Column, float FromM, float ReachM, bool bOldRule, int* Traces = nullptr)
{
	namespace F = LGCore::Fall;
	std::vector<bool> Out(Column.size(), false);
	auto First = [&]() -> int
	{
		int Best = -1;
		for (size_t I = 0; I < Column.size(); ++I)
			if (!Out[I] && Column[I].TopM <= FromM && FromM - Column[I].TopM <= ReachM && (Best < 0 || Column[I].TopM > Column[static_cast<size_t>(Best)].TopM)) Best = static_cast<int>(I);
		return Best;
	};
	if (bOldRule)
	{
		if (Traces) ++*Traces;
		const int I = First();
		return I >= 0 && !Column[static_cast<size_t>(I)].bBody;
	}
	return F::SolidPastBodies([&](int)
	{
		if (Traces) ++*Traces;
		const int I = First();
		if (I < 0) return F::EMet::Nothing;
		if (!Column[static_cast<size_t>(I)].bBody) return F::EMet::Solid;
		Out[static_cast<size_t>(I)] = true;
		return F::EMet::Body;
	});
}

// a straight fall judged frame by frame as ALGCharacter::TickFallJudge judges it, by the character's own numbers
// (LGCharacter.cpp: fall gravity 32 m/s^2, terminal 22 m/s; a plunge holds its speed with no gravity). He leaves a ledge
// LedgeM over the low ground; a foe TopM tall stands under him (bFoeFalls: over a chasm instead, no ground, the foe
// falling 3 m under his feet). True when the judge calls "chasm" before his feet reach the foe's head
static bool ChasmCalled(float LedgeM, float FoeTopM, float PlungeMs, int Fps, bool bFoeFalls, bool bOldRule)
{
	namespace F = LGCore::Fall;
	const float Dt = 1.f / static_cast<float>(Fps);
	float Z = LedgeM, V = 0.f, VoidTime = 0.f;
	for (int Frame = 0; Frame < 10 * Fps; ++Frame)
	{
		V = PlungeMs > 0.f ? -std::fmin(PlungeMs, 22.f) : std::fmax(V - 32.f * Dt, -22.f);
		Z += V * Dt;
		if (!bFoeFalls && Z <= FoeTopM) return false;
		std::vector<FThing> Column;
		if (bFoeFalls) Column.push_back({ Z - 3.f, true });
		else { Column.push_back({ FoeTopM, true }); Column.push_back({ 0.f, false }); }
		const float G = PlungeMs > 0.f ? 1.f : 32.f;
		const bool bLands = SolidUnder(Column, Z, Z - F::PathZ(Z, V, G, F::VoidLookS), bOldRule);
		const bool bUnder = SolidUnder(Column, Z, F::VoidProbeM, bOldRule);
		VoidTime = F::Void(true, false, V, LedgeM - Z, bLands, bUnder) ? VoidTime + Dt : 0.f;
		if (VoidTime >= 0.15f) return true;
	}
	return false;
}

int main(int Argc, char** Argv)
{
	namespace F = LGCore::Fall;
	const std::string Root = Argc > 1 ? Argv[1] : "..";

	// ---- the lines ----
	Check(F::LethalDropM >= 12.f && F::LethalDropM <= 15.f, "lethal from 12 .. 15 m (the brief)");
	Check(F::VoidProbeM >= 18.f && F::VoidProbeM <= 22.f, "a void: no ground within about 20 m");
	Check(F::LethalDropM > 3.f * F::HardLandM - 0.01f, "lethal is three hard landings or more (4 m each)");
	Check(F::HardLandM == 4.f, "the hard landing stays at 4 m (LGCore::LandingTier, the camera's dip)");
	Check(F::FadeAtS > F::CryAtS && F::DefeatAtS >= F::FadeAtS + F::FadeS, "the cry, then the fade, then the defeat once it is black");
	Check(F::DefeatAtS <= 2.f, "the defeat within 2 s of the fall (short)");
	Check(F::TrappedS > LGCore::Pit::PitStuckSeconds, "trapped is longer than the old 3 s lift (a pit's hop has its chance first)");

	// ---- landings: every drop from 0 to 30 m by 5 cm ----
	int Lethal = 0, Hard = 0;
	float LastShare = 0.f, LastHold = 0.f;
	bool bMonotone = true, bNeverLethalUnder = true, bBand = true;
	for (int I = 0; I <= 600; ++I)
	{
		const float D = I * 0.05f;
		const F::ELanding L = F::Landing(D);
		Lethal += L == F::ELanding::Lethal ? 1 : 0;
		Hard += L == F::ELanding::Hard ? 1 : 0;
		if (D < F::LethalDropM && L == F::ELanding::Lethal) bNeverLethalUnder = false;
		const float Share = F::DamageShare(D), Hold = F::HardLandSeconds(D);
		if (D < F::LethalDropM && (Share < LastShare - 1e-6f || Hold < LastHold - 1e-6f)) bMonotone = false;
		if (D < F::LethalDropM && (Share < 0.f || Share > F::HardDamageMaxShare + 1e-6f)) bBand = false;
		if (D < F::LethalDropM) { LastShare = Share; LastHold = Hold; }
		// (from full health and from almost none: a landing under the line never takes the last of it)
		for (const float Hp : { 100.f, 40.f, 6.f, 1.5f, 1.f })
			if (D < F::LethalDropM && Hp - F::Damage(D, Hp, 100.f) < 1.f - 1e-4f) bNeverLethalUnder = false;
	}
	Check(bNeverLethalUnder, "no drop under 13 m kills, at any health");
	Check(bMonotone, "a higher drop never costs less or holds him shorter");
	Check(bBand, "a landing's cost stays in 0 .. 35% of his health");
	for (const float D : { 6.f, 6.5f, 7.f, 7.5f, 8.f })
	{
		Check(F::Landing(D) == F::ELanding::Hard, "a " + std::to_string(D) + " m drop is a hard landing, not a death");
		Check(F::Damage(D, 100.f, 100.f) > 0.f && F::Damage(D, 100.f, 100.f) < 20.f, "a " + std::to_string(D) + " m drop costs some health (under 20%)");
	}
	Check(F::Damage(3.9f, 100.f, 100.f) == 0.f && F::Damage(5.9f, 100.f, 100.f) == 0.f, "under 6 m costs nothing");
	Check(F::Landing(13.f) == F::ELanding::Lethal && F::Landing(15.f) == F::ELanding::Lethal && F::Landing(12.95f) == F::ELanding::Hard, "13 m and more kills (the death is BeginFallDeath's, wired below; never the cost's)");
	Check(F::HardLandSeconds(4.f) == F::HardLandS && F::HardLandSeconds(12.9f) > 0.7f && F::HardLandSeconds(3.f) == 0.f, "the hard landing's hold: 0.32 s at 4 m, ~0.75 s near 13 m");
	// the bot started at Mardun stood 297 s beside him and never landed a blow. Its start set Arin at sea level, 56.5 m
	// over the glasswater's ice. Under the bots' rescue, and in a scene, a lethal landing is no death; its cost then
	// took all of his health, and nothing sent the defeat: 0 health, every press refused, every blow on him ignored. A
	// landing he lives through never takes the last of his health, from any height: past 13 m it costs as the hardest
	// landing
	{
		bool bNeverTheLast = true, bHardestPast = true;
		float LastCost = 0.f;
		for (int I = 0; I <= 1200; ++I)
		{
			const float D = I * 0.05f;
			for (const float Hp : { 100.f, 85.f, 40.f, 6.f, 1.5f, 1.f })
				if (Hp - F::Damage(D, Hp, 100.f) < 1.f - 1e-4f) bNeverTheLast = false;
			const float Cost = F::Damage(D, 100.f, 100.f);
			if (Cost < LastCost - 1e-4f || Cost > F::HardDamageMaxShare * 100.f + 1e-3f) bHardestPast = false;
			LastCost = Cost;
		}
		Check(bNeverTheLast, "no landing's cost takes the last of his health, from 0 to 60 m at any health (a lethal drop's death is BeginFallDeath's, or it is none)");
		Check(bHardestPast, "past 13 m the cost stays the hardest landing's 35%: never under a lower drop's, never over it");
		Check(std::fabs(F::Damage(56.5f, 100.f, 100.f) - 35.f) < 1e-3f && std::fabs(F::Damage(54.6f, 85.f, 100.f) - 35.f) < 1e-3f, "two high landings (56.5 m at full health, 54.6 m at 85) cost 35 and leave him fighting");
		Check(F::Damage(56.5f, 20.f, 100.f) == 19.f && F::Damage(56.5f, 1.f, 100.f) == 0.f, "and from almost no health they leave him his last point");
	}

	// ---- the void and the impact look-ahead ----
	Check(F::Void(true, false, -8.f, 6.f, false, false), "falling fast, 6 m under the edge, nothing on his path or under him: a void");
	Check(!F::Void(true, true, -8.f, 6.f, false, false), "never while gliding");
	Check(!F::Void(true, false, -8.f, 2.f, false, false), "not near the top of a jump over a gap (2 m under the edge)");
	Check(!F::Void(true, false, -8.f, 6.f, true, false), "not when his path lands on something");
	Check(!F::Void(true, false, -8.f, 6.f, false, true), "not with ground within 20 m under him");
	Check(!F::Void(true, false, -2.f, 6.f, false, false), "not while still rising or slow");
	Check(!F::Void(false, false, -8.f, 6.f, false, false), "only while falling");
	Check(F::ImpactDue(14.f, 0.4f, false) && !F::ImpactDue(14.f, 0.9f, false) && !F::ImpactDue(10.f, 0.2f, false) && !F::ImpactDue(14.f, 0.2f, true), "the lens stops 0.6 s before a lethal landing, not before a hard one");
	// a 15 m drop from rest (g 9.8): the look-ahead calls it inside its window, and lands on the true time
	{
		const float G = 9.8f, H = 15.f, TLand = std::sqrt(2.f * H / G);
		Check(std::fabs(F::PathZ(H, 0.f, G, TLand)) < 0.01f, "the path's height reaches the ground at sqrt(2h/g)");
		Check(F::PathZ(0.f, 5.f, G, 5.f / G) > 1.27f && F::PathZ(0.f, 5.f, G, 5.f / G) < 1.28f, "a 5 m/s jump tops out at v^2/2g");
	}

	// ---- a body under his fall is looked past; only the ground under it counts ----
	{
		const float Inf = 1e9f;
		int N = 0;
		Check(SolidUnder({ { 0.f, false } }, 8.f, F::VoidProbeM, false, &N) && N == 1, "open ground under him: found by the first trace");
		N = 0;
		Check(SolidUnder({ { 2.f, true }, { 0.f, false } }, 8.f, F::VoidProbeM, false, &N) && N == 2, "a foe standing under him: the trace is made again without it and finds the ground he stands on");
		Check(!SolidUnder({ { 2.f, true }, { 0.f, false } }, 8.f, F::VoidProbeM, true), "(the old reading stopped on the foe: nothing there)");
		N = 0;
		Check(!SolidUnder({ { 5.f, true } }, 8.f, F::VoidProbeM, false, &N) && N == 2, "a foe falling beside him into a chasm: nothing under the foe, so nothing under him");
		Check(!SolidUnder({ { 5.f, true }, { -30.f, false } }, 8.f, F::VoidProbeM, false), "nor does ground past the probe's 20 m count because a foe hangs over it");
		Check(SolidUnder({ { 6.f, true }, { 2.f, true }, { 0.f, false } }, 8.f, F::VoidProbeM, false), "a foe thrown up over a foe standing: both looked past");
		N = 0;
		Check(!SolidUnder({ { 7.f, true }, { 6.f, true }, { 5.f, true }, { 4.f, true }, { 0.f, false } }, 8.f, Inf, false, &N) && N == F::BodyPasses, "BodyPasses traces at most: a column of bodies deeper than that reads as no ground (as a pit probe does)");
		Check(F::BodyPasses == LGCore::Pit::PitBodyPasses, "the judge looks past as many bodies as a pit probe");
		// the fall itself, frame by frame, at a phone's 30 and 60 frames a second
		for (const int Fps : { 30, 60 })
		{
			const std::string At = " (" + std::to_string(Fps) + " fps)";
			Check(ChasmCalled(9.5f, 2.f, 0.f, Fps, false, true) && !ChasmCalled(9.5f, 2.f, 0.f, Fps, false, false), "a walk off a 9.5 m ledge onto a raider: the old judge called it a chasm in mid-air, the judge now lets him land" + At);
			Check(ChasmCalled(9.5f, 2.f, 24.f, Fps, false, true) && !ChasmCalled(9.5f, 2.f, 24.f, Fps, false, false), "a Starfall from 9.5 m onto a raider: the same" + At);
			Check(ChasmCalled(8.5f, 2.f, 14.f, Fps, false, true) && !ChasmCalled(8.5f, 2.f, 14.f, Fps, false, false), "a Kindling Dive from 8.5 m onto a raider: the same" + At);
			Check(ChasmCalled(12.5f, 4.8f, 0.f, Fps, false, true) && !ChasmCalled(12.5f, 4.8f, 0.f, Fps, false, false), "a walk off a 12.5 m ledge onto Mardun's head (4.8 m): the same" + At);
			Check(!ChasmCalled(8.f, 2.f, 0.f, Fps, false, true) && !ChasmCalled(7.5f, 2.f, 14.f, Fps, false, true), "under about 8 m even the old judge had no time to call it (4 m under the edge, then 0.15 s)" + At);
			Check(ChasmCalled(30.f, 2.f, 0.f, Fps, true, false) && ChasmCalled(30.f, 2.f, 0.f, Fps, true, true), "a real chasm with a foe falling under him is still his death" + At);
			Check(ChasmCalled(30.f, 2.f, 24.f, Fps, true, false), "and so is a Starfall into one" + At);
		}
	}

	// ---- the respawn spot ----
	{
		float X = 0.f, Y = 0.f;
		F::BackFromEdge(10.f, 0.f, 12.f, 0.f, X, Y);
		Check(std::fabs(X - (10.f - F::BackOffM)) < 1e-4f && std::fabs(Y) < 1e-4f, "backed off the edge, away from where he fell");
		F::BackFromEdge(3.f, 4.f, 3.f, 4.f, X, Y);
		Check(X == 3.f && Y == 4.f, "straight down where he stood: that spot");
		F::BackFromEdge(0.f, 0.f, -3.f, -4.f, X, Y);
		Check(std::fabs(std::sqrt(X * X + Y * Y) - F::BackOffM) < 1e-4f, "always BackOffM from the edge");
	}
	Check(F::UseGapSpot(true, 20.f) && !F::UseGapSpot(true, 5.f) && !F::UseGapSpot(false, 50.f), "the gap spot over a far checkpoint; the chapter's own checkpoint when it stands by the gap");

	// ---- the wiring ----
	const std::string Src = Root + "/LastGod/Source/LastGod/";
	const std::string Ch = ReadFile(Src + "Private/LGCharacter.cpp"), ChH = ReadFile(Src + "Public/LGCharacter.h");
	const std::string Chap = ReadFile(Src + "Private/LGChapter.cpp"), Bounds = ReadFile(Src + "Private/LGPlayBounds.cpp");
	const std::string Mode = ReadFile(Src + "Private/LGGameMode.cpp"), Cam = ReadFile(Src + "Private/LGCameraManager.cpp");
	const std::string Tut = ReadFile(Src + "Private/LGTutorial.cpp"), QA = ReadFile(Src + "Private/LGCameraQA.cpp");
	Check(!Ch.empty() && !Chap.empty() && !Mode.empty() && !Cam.empty(), "the sources are read");
	// no lift back to the rim in play: every FallBackToSafeGround call goes through the rescue switch
	Check(Count(Ch + Chap + Bounds + Mode, "FallBackToSafeGround()") == 2 && Has(Ch, "if (UsesFallRescue()) return FallBackToSafeGround();"), "the only call of the fall rescue is behind UsesFallRescue (bots, QA, lg.FallDeath 0)");
	Check(Has(Chap, "Hero->FellOutOfPlay(TEXT(\"kill_height\"))") && Has(Chap, "Hero->FellOutOfPlay(TEXT(\"pit\"))"), "the chapter's kill height and pits (the swing chasms) are deaths");
	Check(Has(Bounds, "A->FellOutOfPlay(TEXT(\"kill_height\"))"), "the play bounds' kill height is a death");
	const std::string Pit = Body(Ch, "void ALGCharacter::TickPit(");
	Check(!Pit.empty() && Has(Pit, "if (!UsesFallRescue())") && Has(Pit, "BeginFallDeath(TEXT(\"trapped\"))") && Pit.find("BeginFallDeath(TEXT(\"trapped\"))") < Pit.find("Pit: Arin stuck 3 s, back on the rim"), "trapped in a pit: the death comes before (and instead of) the lift back to the rim");
	const std::string Guard = Body(Ch, "void ALGCharacter::TickGroundGuard(");
	Check(Has(Guard, "TickFallJudge(Dt, Half, P);") && Has(Guard, "if (LostTime > LGCore::LostSeconds && !UsesFallRescue()) { LostTime = 0.f; BeginFallDeath(TEXT(\"chasm\")); return; }"), "no ground under him: judged as a fall, never lifted back in play");
	// the judge's two traces look past a body (LGCore::Fall::SolidPastBodies); neither reads a
	// pawn as "nothing there" any more, and the look past is said once a fall
	{
		const std::string Judge = Body(Ch, "void ALGCharacter::TickFallJudge(");
		Check(!Judge.empty() && Count(Judge, "F::SolidPastBodies([&](int32)") == 2, "the path's sweep and the line under him both go through SolidPastBodies");
		Check(!Has(Judge, "&& !Cast<APawn>(H.GetActor())") && !Has(Judge, "&& !Cast<APawn>(Under.GetActor())"), "neither trace takes a pawn for no ground");
		Check(Has(Judge, "Q.AddIgnoredActor(H.GetActor());") && Has(Judge, "Q.AddIgnoredActor(Under.GetActor());") && Count(Judge, "return F::EMet::Body;") == 2, "each body met is left out of the next trace");
		Check(Has(Judge, "if (bSolid && H.ImpactNormal.Z > 0.5f)"), "what the path meets past a body is a landing only when it faces up (a wall is not)");
		Check(Has(Judge, "const bool bVoid = F::Void(true, bGliding, Vz, BelowEdge, TLand >= 0.f, bUnder);") && Has(Judge, "VoidTime = bVoid ? VoidTime + Dt : 0.f;") && Has(Judge, "if (VoidTime >= 0.15f) BeginFallDeath(TEXT(\"chasm\"));"), "the void's own rule and its 0.15 s are as they were");
		Check(Has(Judge, "TEXT(\"Fall: %s under Arin's fall at %s, %.1f m under the ground he left: the ground past it counts, no chasm\")") && Has(Judge, "bFallBodySaid = false; return; }") && Has(ChH, "bool bFallBodySaid = false;"),
			"a body looked past inside the void's window is said once a fall (the next run's proof)");
	}
	const std::string Landed = Body(Ch, "void ALGCharacter::Landed(");
	Check(Has(Landed, "FallR::Landing(Fall) == FallR::ELanding::Lethal) BeginFallDeath(TEXT(\"height\"));") && Has(Landed, "FallR::Damage(Fall, Health->GetHealth(), Health->GetMaxHealth())") && Has(Landed, "FallR::HardLandSeconds(Fall)"), "a lethal landing kills; a hard one costs health and holds him by the drop");
	// (the death and the cost are two things. A lethal landing begins the fall death and returns before the
	// cost; where the death is skipped, the bots' and QA's rescue or a scene, the cost above is all he pays)
	Check(Has(Landed, "if (IsFallDying())") && Landed.find("BeginFallDeath(TEXT(\"height\"))") < Landed.find("if (IsFallDying())") && Landed.find("if (IsFallDying())") < Landed.find("FallR::Damage(Fall,"),
		"a landing that is his death returns before the cost: the cost is only ever a landing he lives through");
	// (and the drop itself: Chapter II's glasswater lies 57 m down, under the 50 m floor of the placement's ground trace, so
	// the lantern line's checkpoint, and a start at Mardun from his retry mark, set him at sea level over it: by the rules
	// above a landing from there is a death in play. A miss looks on down, as SpawnFoe does, before he is set down)
	{
		const std::string PlaceJs = Body(Mode, "void ALGGameMode::PlaceArinJs(");
		const size_t First = PlaceJs.find("At - FVector(0, 0, 5000.f), ECC_WorldStatic"), Deep = PlaceJs.find("At - FVector(0, 0, 15000.f), ECC_WorldStatic");
		const size_t Put = PlaceJs.find("LGSolid::Place(A, At + FVector(0, 0, 100.f), nullptr, 240.f);");
		// (moved while he fell, he landed from the old height: 14 m up, set down 1 m over new ground, dead)
		const size_t Fresh = PlaceJs.find("A->FallFromHere();");
		Check(Put != std::string::npos && Fresh != std::string::npos && Fresh > Put, "a placement starts his fall again from where he was put, after the move");
		Check(Has(Body(Ch, "void ALGCharacter::FallFromHere()"), "PeakZ = FallTopZ = static_cast<float>(GetActorLocation().Z);"), "FallFromHere: both the landing's and the pit's top");
		Check(First != std::string::npos && Deep != std::string::npos && Put != std::string::npos && First < Deep && Deep < Put, "a placement whose first trace finds nothing looks on down to 150 m before it sets him down (never 56 m over the glasswater)");
		Check(Has(PlaceJs, "the ground is %.1f m down, under the first trace"), "and says so in the log (the next bot run's proof)");
		// (ch6road): and the trace from the chapter's top stops on the first piece in the engine's own collision. A
		// mark with a height of its own is traced from just over that height, ahead of the trace from the top
		const size_t Own = PlaceJs.find("else if (OwnY > TNumericLimits<double>::Lowest())");
		Check(Own != std::string::npos && Own < First && Has(PlaceJs, "Mark + FVector(0, 0, LGCore::Fall::MarkFromUpM * 100.f), Mark - FVector(0, 0, LGCore::Fall::MarkLookDownM * 100.f), ECC_WorldStatic"),
			"a mark with its own height is looked for from MarkFromUpM over it, before the trace from the chapter's top");
		Check(Has(PlaceJs, "TEXT(\"PlaceArin: at JS (%.0f, %.0f) on its own height %.2f m: the ground met at %.2f m\")") && Has(PlaceJs, "no ground met, set at that height"),
			"and says what it met (the next bot run's proof)");
		Check(Count(Chap, "PlaceArinJs(X, Z, Yaw, false, CheckpointHeight(") == 4 && !Has(Chap, "PlaceArinJs(X, Z, Yaw);"),
			"every placement at a checkpoint (a respawn, one after the fight was won, a start at one, a part's first beat) passes the mark's own height");
		// (over the road the beam's underside is 6.37 m up: a trace from higher than that meets the beam again; and from under
		// a metre a mark a little under the ground would start in it)
		Check(LGCore::Fall::MarkFromUpM >= 1.f && LGCore::Fall::MarkFromUpM < 6.f && LGCore::Fall::MarkLookDownM > LGCore::Fall::MarkFromUpM + 10.f,
			"a mark's own height is looked for from 1 .. 6 m over it, and well under it");
	}
	Check(Has(Ch, "if (bGliding) PeakZ = GetActorLocation().Z;"), "a glide's height is not a fall");
	Check(Has(Ch, "if (bPressed && IsFallDying()) return;") && Has(Ch, "Move->AirControl = 0.f;"), "a decided fall takes the controls (no steering back, no jump or glide)");
	const std::string Death = Body(Ch, "void ALGCharacter::TickFallDeath(");
	Check(Has(Death, "TEXT(\"hurt\")") && Has(Death, "StartCameraFade(0.f, 1.f, F::FadeS") && Has(Death, "M->OnArinDefeated();"), "the fall death: a cry, the fade, then the game mode's defeat (the death page)");
	Check(Has(ChH, "bool IsFallDying() const { return FallDeathT >= 0.f || bFallDefeatSent; }"), "dying until the respawn (a second kill-height check does not start it again)");
	const std::string Resp = Body(Ch, "void ALGCharacter::Respawn(");
	Check(Has(Resp, "bFallDefeatSent = false;") && Has(Resp, "bFallTrap = bInPit = false;"), "the respawn ends the fall death and forgets the hole");
	Check(Has(Mode, "const bool bGap = A->TakeFallGap(Gap, GapYaw);") && Count(Mode, "LGCore::Fall::UseGapSpot(bGap,") == 2, "both respawns (a directed chapter, Chapter One) come back by the gap");
	Check(Has(Mode, "PC->PlayerCameraManager->FadeAmount < 0.99f"), "the bots' defeat fade starts from black after a fall death (no flash)");
	Check(Has(Cam, "if (Arin && Arin->IsFallDying())") && Has(Cam, "POV.Location = FallHoldAt;"), "the lens holds at the edge and watches him drop");
	Check(Has(Ch, "TEXT(\"Careful: a fall from here is deadly\")") && Has(Ch, "B->OutsideBy(At) > 0.f) continue;"), "a deadly edge in the play area is said (telegraphed)");
	// never for a foe standing on a probe. The warning reads the probes' PitRise, and a probe that stopped on a body
	// read -100 m: said on flat ice in the middle of the Mardun fight
	Check(Has(Pit, "Pit::ProbeRead(") && Pit.find("Pit::ProbeRead(") < Pit.find("PitRise[I] > -LGCore::Fall::LethalDropM") && LGCore::Pit::ProbeRead(true, true, 0) == LGCore::Pit::EProbe::Again,
		"the edge warning is told of a drop only by a probe that looked under the bodies on it");
	Check(Has(Tut, "TEXT(\"devFallTour=\")") && Has(QA, "V->Set(2, ECVF_SetByConsole)"), "the fall tour is an automated run that turns the QA rescue off");

	std::printf("fall rules: %d landings tested 0..30 m, %d lethal, %d hard\n", 601, Lethal, Hard);
	// (bug 3, the air pose: the chain swing and a grab hold it frame by frame; the ground tick, which runs while the swing flies
	// him, lets a held pose be)
	Check(Has(Ch, "void ALGCharacter::HoldAirPose(float VzMetres)") && Has(Ch, "AirHoldLeft = 0.15f;"), "the swing and a grab hold the air pose (HoldAirPose)");
	Check(Has(Ch, "if (bAirPose && AirHoldLeft <= 0.f) { LGAnim::Stop(this, TEXT(\"jump_air\"), 0.1f); bAirPose = false; }\n\tbWasMovingInput"),
		"the ground tick under a flying swing no longer stops a held air pose (0.6 s standing in the air on the Rimegorge's second chain)");
	// (the fall tour's grid: OutsideBy is 0 inside the play area and never negative; a "> -50" test left out every cell)
	Check(Has(QA, "if (B && B->HasArea() && B->OutsideBy(C) > 0.f) continue;") && !Has(QA, "OutsideBy(C) > -"), "the fall tour's grid traces every cell inside the play area");
	Check(Has(Bounds, "if (InsideAny(P)) return 0.f;"), "OutsideBy is 0 inside the play area (the grid's test relies on it)");
	// (the fall tour does what a player does: walks on off an edge the push left him short of, and walks away on ground he can
	// stand on; the gate fails a respawn with no such heading as a trap)
	Check(Has(QA, "A->BotMove(FVector2D(0.f, 1.f)); GQa.bWalkOff = true;") && Has(QA, "++GQa.WalkDirs;") && Has(QA, "\\\"walk_dirs\\\":%d"), "the fall tour walks off short edges and walks away along a heading with ground");
	Check(Has(QA, "LGSolid::Place(A, C.Start + FVector(0.f, 0.f, Half + 3.f), &Face, 60.f);") && Has(QA, "FMath::Abs(B1 - H) > 120.f") && !Has(QA, "A->LaunchCharacter(C.Dir * 420.f"),
		"an edge case starts on ground 3 m behind the edge and walks off it (never set on a perch nobody walks to)");
	std::printf("fall tests: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
