// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// nobody begins a blow in the first 2.5 s of the first raid (LGCore/LGRaidGrace.h), played with the token rule's own clock and
// hold (ULGAttackTokenSubsystem: HoldBack, CanStartAttack, FightClock), and the places in the game that call it.
//   raid-grace-tests <ue5>
#include "LGCore/LGRaidGrace.h"

#include <algorithm>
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
static std::string Read(const std::string& P) { std::ifstream F(P); std::stringstream S; S << F.rdbuf(); return S.str(); }
static bool Has(const std::string& Hay, const std::string& Needle) { return Hay.find(Needle) != std::string::npos; }
static std::string Body(const std::string& Src, const std::string& Head)
{
	const size_t At = Src.find(Head);
	if (At == std::string::npos) return std::string();
	const size_t End = Src.find("\n}\n", At);
	return Src.substr(At, End == std::string::npos ? std::string::npos : End - At);
}

// the raid from its beginning: the controls are his after Scene seconds. A raider in reach strikes whenever he may. The foes think
// before the game mode in a picture (the worse order). Returns the seconds of his own before the first blow begins
static double FirstBlow(double Scene, double Dt, bool bMend)
{
	LGCore::RaidGrace Grace;
	Grace.Begin();
	double Clock = 100.0, Held = 0.0, Now = 0.0;
	const auto Mode = [&](bool bHis)
	{
		const float S = Grace.Step(bHis);
		if (bMend && S > 0.f) Held = std::max(Held, Clock + S);
	};
	Mode(Scene <= 0.0); // (the stage begins)
	for (; Now < Scene + 10.0; Now += Dt, Clock += std::min(Dt, 0.05))
	{
		const bool bHis = Now >= Scene;
		if (bHis && Clock >= Held) return Now - Scene; // (in a scene no foe thinks: ALGEnemy::Tick)
		Mode(bHis);
	}
	return Now - Scene;
}

int main(int Argc, char** Argv)
{
	const std::string Src = std::string(Argc > 1 ? Argv[1] : ".") + "/LastGod/Source/LastGod/";
	for (const double Scene : { 0.0, 0.02, 1.3, 12.4 })
		for (const double Dt : { 1.0 / 120.0, 1.0 / 60.0, 1.0 / 30.0, 0.1 })
		{
			const double S = FirstBlow(Scene, Dt, true);
			Check(S >= 2.45 && S <= (Dt > 0.05 ? 5.3 : 2.62), "the first blow begins 2.5 s after the controls are his, not before and not much later: " + std::to_string(S) + " (scene " + std::to_string(Scene) + ", picture " + std::to_string(Dt) + ")");
		}
	Check(FirstBlow(12.4, 1.0 / 60.0, false) < 0.1, "(without it: at once)");
	LGCore::RaidGrace G0;
	Check(G0.Step(true) == 0.f, "no raid, no hold");
	G0.Begin();
	Check(G0.Step(false) == LGCore::RaidGrace::Until && G0.Step(false) > 0.f && G0.Step(true) == LGCore::RaidGrace::Seconds && G0.Step(true) == 0.f && G0.Step(false) == 0.f, "held until the controls are his, once for 2.5 s, then never again in this raid");
	const std::string G = Read(Src + "Private/LGGameMode.cpp"), Tk = Read(Src + "Private/LGAttackTokenSubsystem.cpp"), E = Read(Src + "Private/LGEnemy.cpp");
	const std::string Tick = Body(G, "void ALGGameMode::TickRaidGrace("), Begin = Body(G, "void ALGGameMode::BeginStage(");
	Check(Has(Tick, "Tokens->HoldBack(Hold);") && Has(Tick, "RaidGrace.Step(bHis)") && Has(Tick, "DefeatTimer < 0.f") && Has(Tick, "!A->IsCinematic()") && Has(Tick, "Stage != ELGStage::Attack"), "wiring: the raid only, from the first picture in which he can do something, a defeat's page included");
	Check(!Has(Tick, "Difficulty") && !Has(Tick, "IsTeaching") && !Has(Tick, "Tutorial"), "on every difficulty, with the lessons or without");
	const size_t At = Begin.find("RaidGrace.Begin();"), A0 = Begin.find("case ELGStage::Attack:"), A1 = Begin.find("case ELGStage::Awakening:");
	Check(At != std::string::npos && At > A0 && At < A1 && Has(Body(G, "void ALGGameMode::Tick("), "TickRaidGrace();"), "wiring: each beginning of the raid asks for it, also after a defeat");
	Check(Has(Body(Tk, "bool ULGAttackTokenSubsystem::CanStartAttack("), "if (IsHeldBack() && Enemy && !Enemy->IsBoss()) return false;") && Has(Body(Tk, "void ULGAttackTokenSubsystem::HoldBack("), "HeldBackUntil = FMath::Max(HeldBackUntil, GetGameTime() + Seconds);") && Has(Tk, "FightClock += FMath::Min(DeltaTime, 0.05f);"),
		"the token rule still begins nothing while it is held, by the clock played here");
	Check(Has(E, "(!bHolder || bHeldBack) && Dist < 5.5f"), "held back, they still walk round him");
	std::printf("raid grace: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
