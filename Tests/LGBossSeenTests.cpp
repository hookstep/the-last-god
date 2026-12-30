// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// every boss is seen as his fight begins. Then the runtime's side is read. Run by Tests/run-tests.sh: boss-seen-tests
// <ue5>.
#include "LGCore/LGBossMoves.h"
#include "LGCore/LGBossSeen.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

using B = LGCore::BossMoves;
namespace Seen = LGCore::BossSeen;

static int GChecks = 0, GFailed = 0;
static void Check(bool bOk, const std::string& What)
{
	++GChecks;
	if (!bOk) { ++GFailed; std::printf("FAIL: %s\n", What.c_str()); }
}
static bool Has(const std::string& Hay, const std::string& Needle) { return Hay.find(Needle) != std::string::npos; }
static std::string ReadFile(const std::string& P) { std::ifstream F(P, std::ios::binary); std::stringstream S; S << F.rdbuf(); return S.str(); }

enum class EMeet { First, Again, SceneJustOver };
struct Seconds { float ShotAt = -1.f, VanishAt = -1.f, MoveAt = -1.f, EscapeAt = -1.f; int InRow = 0; };

// the first 12 s of his fight. RiseS: he still comes up out of the ice so long; bBeaten: Arin strikes him from the first frame
static Seconds Play(const std::string& Boss, bool bOn, EMeet Meet, float Dt, float RiseS = 0.f, bool bBeaten = false)
{
	Seconds Out;
	B::State S;
	const B::Profile P = B::ProfileFor(Boss);
	bool bTried = Meet == EMeet::SceneJustOver, bPlayed = false;
	float Steady = 0.f, Shot = 0.f, FreeS = 0.f, Hidden = 0.f, NextBlow = 0.f;
	const float World = 90.f; // (the map has run for a while when he is met)
	for (float T = 0.f; T < 12.f; T += Dt)
	{
		const bool bRising = T < RiseS;
		// ALGEnemy::TickSignature: it holds everything else while it plays
		if (Shot > 0.f) { Shot -= Dt; continue; }
		if (!bTried)
		{
			const bool bSteady = !bRising && (!bOn || Hidden <= 0.f);
			Steady = bSteady ? Steady + Dt : 0.f;
			if (Steady >= 0.6f)
			{
				bTried = true;
				if (Meet == EMeet::First) { Shot = 3.f; bPlayed = true; Out.ShotAt = T; continue; }
			}
		}
		if (Hidden > 0.f) { Hidden -= Dt; continue; }
		if (bRising) continue;
		// ALGEnemy::TickBossMoves
		if (bBeaten && T >= NextBlow) { NextBlow = T + 0.35f; S.OnHit(World + T); if (S.InRow > Out.InRow) Out.InRow = S.InRow; }
		FreeS += Dt;
		B::Input In;
		In.Dt = Dt; In.Now = World + T; In.DistM = 4.5f; In.Roll = 0.99f;
		if (Seen::HoldsMoves(bOn, true, bTried, FreeS)) In.bFree = false;
		In.bNoVanish = Seen::HoldsVanish(bOn, bPlayed, FreeS);
		S.Account(Dt, false, In.bFree);
		const B::EMove M = S.Decide(In, P);
		if (M == B::EMove::None) continue;
		if (M == B::EMove::Reposition || M == B::EMove::Dodge) { if (Out.EscapeAt < 0.f) Out.EscapeAt = T; continue; }
		if (Out.MoveAt < 0.f) Out.MoveAt = T;
		if (M == B::EMove::Vanish) { if (Out.VanishAt < 0.f) Out.VanishAt = T; Hidden = 1.f; }
	}
	return Out;
}

int main(int Argc, char** Argv)
{
	const std::string Ue5 = Argc > 1 ? Argv[1] : ".";
	// the rules
	Check(Seen::HoldsMoves(true, true, false, 0.f) && Seen::HoldsMoves(true, true, false, 1.9f), "his moves wait for his shot");
	Check(!Seen::HoldsMoves(true, true, false, Seen::WaitForShotS), "2 s at the longest, whatever keeps the shot away");
	Check(!Seen::HoldsMoves(true, true, true, 0.f), "nothing waits once the shot was tried");
	Check(!Seen::HoldsMoves(true, false, false, 0.f), "nor for a boss who has none");
	Check(Seen::HoldsVanish(true, false, 0.f) && !Seen::HoldsVanish(true, false, Seen::StandsS) && !Seen::HoldsVanish(true, true, 0.f), "no vanish for 3 s, unless his shot has shown him");
	Check(!Seen::HoldsMoves(false, true, false, 0.f) && !Seen::HoldsVanish(false, false, 0.f), "lg.BossSeen 0: as before");

	const char* Bosses[] = { "Veyr", "Mardun", "Thornwarden" };
	for (const float Dt : { 1.f / 60.f, 1.f / 30.f, 1.f / 8.f })
		for (const char* Boss : Bosses)
		{
			const std::string Who = std::string(Boss) + " at " + std::to_string(static_cast<int>(1.f / Dt + 0.5f)) + " pictures a second: ";
			const Seconds First = Play(Boss, true, EMeet::First, Dt);
			Check(First.ShotAt >= 0.f && First.ShotAt < 0.9f, Who + "his shot comes within a second (" + std::to_string(First.ShotAt) + ")");
			Check(First.MoveAt < 0.f || First.MoveAt > First.ShotAt, Who + "no power move before it");
			Check(First.VanishAt < 0.f || First.VanishAt >= 3.5f, Who + "he is in sight for 3.5 s at least (" + std::to_string(First.VanishAt) + ")");
			for (const EMeet Meet : { EMeet::Again, EMeet::SceneJustOver })
			{
				const Seconds R = Play(Boss, true, Meet, Dt);
				Check(R.ShotAt < 0.f && (R.VanishAt < 0.f || R.VanishAt >= 2.8f), Who + (Meet == EMeet::Again ? "a second try" : "his scene just over") + ": no shot, and he stands 3 s in sight (" + std::to_string(R.VanishAt) + ")");
			}
			// nothing is taken from the fight: his first move comes within 4.5 s of play, and a beating is answered as ever
			const B::Profile P = B::ProfileFor(Boss);
			if (P.First == B::EMove::Vanish) Check(First.MoveAt >= 0.f && First.MoveAt < 5.f, Who + "and then he vanishes as he always did");
			if (P.bEscapes)
			{
				const Seconds Beaten = Play(Boss, true, EMeet::SceneJustOver, Dt, 0.f, true);
				Check(Beaten.EscapeAt >= 0.f && Beaten.EscapeAt < 2.f && Beaten.InRow <= B::MaxHitsInRow, Who + "struck from the first frame he still gets out of it (" + std::to_string(Beaten.EscapeAt) + ")");
			}
		}
	// he rises for 2.4 s first (Mardun out of the ice): those seconds are not free play, the shot waits for him
	{
		const Seconds R = Play("Mardun", true, EMeet::First, 1.f / 30.f, 2.4f);
		Check(R.ShotAt > 2.9f && R.ShotAt < 3.3f && R.MoveAt > R.ShotAt, "Mardun: up out of the ice, then his shot, then his moves");
	}

	// the runtime
	const std::string Src = Ue5 + "/LastGod/Source/LastGod/", Moves = ReadFile(Src + "Private/LGBossMovesRuntime.cpp"), Foe = ReadFile(Src + "Private/LGEnemy.cpp");
	Check(Has(Moves, "TEXT(\"lg.BossSeen\"), 1,"), "lg.BossSeen is on");
	const size_t Roll = Moves.find("In.Roll = FMath::FRand();"), Hold = Moves.find("BossSeen::HoldsMoves(BossSeenOn(), R37Scenes() && !SignatureMove().IsNone(), bSignatureTried, FreePlayS)) In.bFree = false;"), Decide = Moves.find("BossMovesState.Decide(In, BossProfile)");
	Check(Roll != std::string::npos && Hold != std::string::npos && Decide != std::string::npos && Roll < Hold && Hold < Decide, "the moves are held before he decides");
	Check(Has(Moves, "In.bNoVanish = LGCore::BossSeen::HoldsVanish(BossSeenOn(), SignatureClock > 0.f, FreePlayS);"), "and the vanish alone, unless his shot was seen");
	Check(Has(Moves, "if (RiseLeft <= 0.f && SubmergeLeft <= 0.f && !A->IsCinematic()) FreePlayS += Dt;"), "the seconds counted are those of free play");
	Check(Has(Foe, "(!BossSeenOn() || (!IsHidden() && !InBossMove()))"), "the shot never films him gone or in the middle of a move");
	std::printf("LGBossSeen: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
