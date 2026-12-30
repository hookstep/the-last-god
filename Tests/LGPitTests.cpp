// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// pits (LGCore/LGPit): what counts as a pit, the way out, the hop clears the rim, the stuck rule
// fires at 3 s, and the wiring in LGCharacter keeps the safe ground on the rim. Run by Tests/run-tests.sh: pit-tests <ue5>.
#include "LGCore/LGPit.h"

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
static std::string ReadFile(const std::string& P) { std::ifstream F(P); std::stringstream S; S << F.rdbuf(); return S.str(); }
static bool Has(const std::string& Hay, const std::string& Needle) { return Hay.find(Needle) != std::string::npos; }

int main(int Argc, char** Argv)
{
	namespace P = LGCore::Pit;
	const float Bowl[8] = { 2, 2, 2, 2, 2, 2, 1.5f, 1.4f };
	const float Slope[8] = { 0.3f, 0.3f, 0.2f, 0.1f, 0, -0.2f, -0.3f, 0.1f };
	const float Trench[8] = { 2, 2, 2, 0.2f, 2, 2, 2, 0.2f };       // a lane cut between banks: open both ends
	const float Ditch[8] = { 2, 2, 2, 2, 2, 2, 1.3f, -100.f };      // seven walls and a gap: still a pit
	Check(P::InPit(Bowl), "a bowl with every side 1.4 m or more over his feet is a pit");
	Check(!P::InPit(Slope), "a slope is no pit");
	Check(!P::InPit(Trench), "a trench open at both ends is no pit (6 walls needed)");
	Check(P::InPit(Ditch), "seven walls of eight is a pit");
	Check(P::LowestRim(Bowl) == 7, "the way out is the lowest wall");
	Check(P::LowestRim(Ditch) == 6, "a probe with no ground is not a way out");
	const float Lane[8] = { 2, 2, 2, 2, 2, 2, 0.2f, 0.2f };
	Check(!P::InPit(Lane), "a dead end open on two sides is no pit");
	Check(P::CanHop(2.f) && !P::CanHop(3.5f), "a hop takes a rim up to 3 m");
	for (float Rise : { 1.2f, 2.f, 3.f })
	{
		const float V = P::HopUpSpeed(Rise, 1.f);
		const float Apex = V * V / (2.f * 980.f) / 100.f;
		Check(Apex >= Rise + 0.45f && Apex <= Rise + 0.55f, "the hop's apex clears a " + std::to_string(Rise) + " m rim by half a metre");
	}
	Check(P::HopUpSpeed(2.f, 2.f) > P::HopUpSpeed(2.f, 1.f), "heavier gravity needs a faster hop");
	Check(!P::Stuck(2.9f, 0.2f), "not stuck before 3 s");
	Check(P::Stuck(3.f, 0.5f), "stuck after 3 s with under a metre made");
	Check(!P::Stuck(4.f, 2.f), "walking about in a pit is not stuck");
	Check(P::PitGateSeconds >= P::PitStuckSeconds + 1.f, "the gate's 5 s leaves the rescue its second");
	// what one probe's trace met. A body on the probe is traced through
	Check(P::ProbeRead(false, false, 0) == P::EProbe::NoGround, "a trace that met nothing found no ground");
	Check(P::ProbeRead(true, false, 0) == P::EProbe::Ground && P::ProbeRead(true, false, 3) == P::EProbe::Ground, "a trace that met the level found the ground");
	Check(P::ProbeRead(true, true, 0) == P::EProbe::Again && P::ProbeRead(true, true, 1) == P::EProbe::Again, "a trace that met a body is made again without it (a foe on the probe is not a hole)");
	{
		// Mardun on one probe of the eight, flat ice under all of them: every probe reads the ice, no side reads a drop
		float Rise[P::PitProbes];
		int Deadly = 0;
		for (int I = 0; I < P::PitProbes; ++I)
		{
			P::EProbe Read = P::EProbe::Again;
			int Traces = 0;
			for (int Pass = 0; Read == P::EProbe::Again; ++Pass, ++Traces) Read = P::ProbeRead(true, I == 2 && Pass == 0, Pass);
			Rise[I] = Read == P::EProbe::Ground ? 0.f : -100.f;
			Deadly += Rise[I] <= -13.f ? 1 : 0;
			Check(Traces == (I == 2 ? 2 : 1), "one more trace under the body, none elsewhere");
		}
		Check(Deadly == 0 && !P::InPit(Rise), "flat ice with a foe on a probe: no deadly drop, no pit");
	}
	{
		// bodies stacked on a probe end the passes (never a loop), and that probe reads as it did before: no ground
		P::EProbe Read = P::EProbe::Again;
		int Traces = 0;
		for (int Pass = 0; Read == P::EProbe::Again && Pass < 100; ++Pass, ++Traces) Read = P::ProbeRead(true, true, Pass);
		Check(Traces == P::PitBodyPasses && Read == P::EProbe::NoGround && P::PitBodyPasses >= 2 && P::PitBodyPasses <= 8, "at most PitBodyPasses traces for one probe");
	}

	{
		// a roof is not a pit's wall. The mandir's porch (floor 3.55, roof 7.35 to 7.60) and hall
		// (roof's top 6.9 m over the floor) as the eight probes read them from 8 m over him: its top, all round
		const float Hall[8] = { 6.9f, 6.9f, 6.9f, 6.9f, 6.9f, 6.9f, 6.9f, 6.9f };
		const float Porch[8] = { 4.05f, 4.05f, 4.05f, 6.9f, 6.9f, 6.9f, 4.05f, 4.05f };
		Check(P::InPit(Hall) && P::InPit(Porch), "by the probes alone a roofed room reads as a pit (what the first 1.0.49 builds did)");
		Check(P::Roofed(true, 5.94f) && P::Roofed(true, 2.84f), "the hall's roof 5.9 m and the porch's 2.8 m over him: a room, not a pit");
		Check(!P::Roofed(false, 0.f), "nothing over him: the probes decide");
		Check(!P::Roofed(true, P::PitProbeUp) && !P::Roofed(true, 30.f), "a vault at or over the probes' start is no roof to them: they started under it, and what they read is the ground");
		Check(P::PitProbeUp >= 6.f && P::PitProbeUp <= 12.f, "the probes start 6-12 m over him");
		// the ground under him at a respawn or a placing, never looked for from over a roof he stands under
		Check(P::GroundFrom(false, 0.f) == P::GroundFromUp, "open sky: from 3 m over his head (a spawn a little under the terrain is found)");
		Check(P::GroundFrom(true, 1.88f) < 1.88f && P::GroundFrom(true, 1.88f) > 1.7f, "the porch roof 1.88 m over his head: from just under it");
		Check(P::GroundFrom(true, 0.02f) == 0.f && P::GroundFrom(true, 0.f) == 0.f, "a lintel at his head: from his head, never from inside it");
		Check(P::GroundFrom(true, P::GroundFromUp) == P::GroundFromUp && P::GroundFrom(true, 9.f) == P::GroundFromUp, "a roof at or over the old start changes nothing");
		const float Head = 3.55f + 1.92f, RoofUnder = 7.35f, RoofTop = 7.60f;
		Check(Head + P::GroundFromUp > RoofTop, "the old start stood over the porch roof's top (he came back from a death standing on it)");
		Check(Head + P::GroundFrom(true, RoofUnder - Head) < RoofUnder, "the new start stands under the porch roof");
	}

	// the wiring
	const std::string Ue5 = Argc > 1 ? Argv[1] : "..";
	const std::string Ch = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGCharacter.cpp");
	Check(Has(Ch, "Pit::InPit("), "LGCharacter asks whether Arin is in a pit");
	Check(Has(Ch, "Read = Pit::ProbeRead(bMet, bMet && Cast<APawn>(Hit.GetActor()) != nullptr, Pass);") && Has(Ch, "if (Read == Pit::EProbe::Again) Under.AddIgnoredActor(Hit.GetActor());")
		&& Has(Ch, "PitRise[I] = Read == Pit::EProbe::Ground ? (Hit.ImpactPoint.Z - Feet) / 100.f : -100.f;"), "the probes trace through a body standing on them (LGCore::Pit::ProbeRead)");
	Check(!Has(Ch, "ECC_Pawn, Q) && !Cast<APawn>(Hit.GetActor());\n\t\t\tPitRise[I]"), "no probe takes a foe's capsule for the lack of ground");
	Check(Has(Ch, "!bInPit") && Has(Ch, "LastSafe = P;"), "the safe ground does not follow him into a pit");
	Check(Has(Ch, "if (Pit::Roofed(bAbove, AboveM))") && Has(Ch, "P + FVector(0.f, 0.f, Half), P + FVector(0.f, 0.f, Pit::PitProbeUp * 100.f), ECC_Pawn, Q)")
		&& Has(Ch, "At + FVector(0.f, 0.f, Pit::PitProbeUp * 100.f), At - FVector(0.f, 0.f, 3000.f)"), "a roof inside the probes' reach is no pit, and the probes start where the rule says (LGCore::Pit::Roofed)");
	Check(Has(Ch, "LGCore::Pit::GroundFrom(bAbove,") && Has(Ch, "GroundAt(P + FVector(0.f, 0.f, Half + FromUp), 30000.f, Hit)") && !Has(Ch, "GroundAt(P + FVector(0.f, 0.f, Half + 300.f), 30000.f, Hit)"),
		"the ground guard never looks for his floor from over a roof he stands under (LGCore::Pit::GroundFrom)");
	Check(Has(Ch, "Pit::Stuck("), "the stuck rule runs");
	Check(Has(Ch, "Pit::HopUpSpeed("), "the hop out runs");
	Check(Has(Ch, "Note(TEXT(\"pit_out\"))") && Has(Ch, "Note(TEXT(\"pit_hop\"))"), "both ways out are counted for the bot report");
	Check(P::FallTrapDrop >= 3.f && P::FallTrapDrop <= 6.f, "a fall trap starts at a drop of 3-6 m (a jump down a step is no trap)");
	Check(P::FallTrapForget >= 30.f, "the way back is kept long enough to walk a chasm's floor to its end");
	Check(Has(Ch, "!bFallTrap && Move->IsMovingOnGround()"), "the safe ground does not follow him down a chasm");
	Check(Has(Ch, "bFallTrap ? FallSafe : LastSafe"), "the rescue from a fall goes back to the ground he fell from");
	Check(Has(Ch, "IsInCombat(800.f)"), "pushing into a foe is never read as a trap");
	Check(Has(Ch, "PitFill") && Has(Ch, "bInPit || bFallTrap"), "a warm fill light comes up in a pit or down a chasm (never black inside)");
	const std::string Scan = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGPitScan.cpp");
	Check(Has(Scan, "H.ImpactPoint.Z - Height[C] >"), "the scan walks from 2.5 m over his ground, never from the sky (crowns are no ground)");
	Check(Has(Scan, "MeanGround(") && Has(Scan, "base_rgb"), "the scan reads the ground's colour in a pit and on open ground");

	std::printf("pit tests: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
