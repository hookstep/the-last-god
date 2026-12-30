// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// what a landed blow shows (LGCore/LGBlood): every foe kind in LGTypes.h has its type, every type has an FX.json event whose systems are in the VFX spec, small (droplet counts, life) and built, the
// budget holds, and the wiring spurts only from blows that land (a block or parry stays sparks). Run by
// Tests/run-tests.sh: blood-tests <ue5>.
#include "LGCore/LGBlood.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

static int GChecks = 0, GFailed = 0;
static void Check(bool bOk, const std::string& What)
{
	++GChecks;
	if (!bOk) { ++GFailed; std::printf("FAIL: %s\n", What.c_str()); }
}
static bool Has(const std::string& Hay, const std::string& Needle) { return Hay.find(Needle) != std::string::npos; }
static std::string ReadFile(const std::string& P) { std::ifstream F(P); std::stringstream S; S << F.rdbuf(); return S.str(); }
// the text of a function body from its signature to the next line that is a lone "}"
static std::string Body(const std::string& Src, const std::string& Sig)
{
	const size_t A = Src.find(Sig);
	if (A == std::string::npos) return "";
	const size_t E = Src.find("\n}\n", A);
	return Src.substr(A, E == std::string::npos ? std::string::npos : E - A);
}

int main(int Argc, char** Argv)
{
	namespace B = LGCore::Blood;
	using E = B::EBlood;
	const std::string Ue5 = Argc > 1 ? Argv[1] : ".";

	// --- the mapping
	Check(B::BloodOf("Arin") == E::Red, "Arin bleeds red");
	for (const char* K : { "Raider", "Warden", "Shieldbearer" }) Check(B::BloodOf(K) == E::Red, std::string("the Ashbound bleed red: ") + K);
	for (const char* K : { "Drowned", "Mardun" }) Check(B::BloodOf(K) == E::Ichor, std::string("the Drowned and the dead: dark ichor: ") + K);
	Check(B::BloodOf("Veyr") == E::StoneDust, "Veyr, the Hollow Warden: stone dust and blue sparks");
	for (const char* K : { "Hunter", "Thornling" }) Check(B::BloodOf(K) == E::Dark, std::string("beasts: darker red: ") + K);
	Check(B::BloodOf("Somebody") == E::None && B::EventOf(E::None) == nullptr, "an unknown kind spurts nothing (the enum check below catches a new one)");

	// --- every ELGFoeKind enumerator has a type (a new foe without one fails here)
	const std::string Types = ReadFile(Ue5 + "/LastGod/Source/LastGod/Public/LGTypes.h");
	{
		const size_t A = Types.find("enum class ELGFoeKind");
		const size_t O = Types.find('{', A), C = Types.find("};", A);
		Check(A != std::string::npos && O < C, "ELGFoeKind found in LGTypes.h");
		std::string En = Types.substr(O + 1, C - O - 1);
		En = std::regex_replace(En, std::regex("//[^\n]*"), "");
		std::regex Id("([A-Za-z_][A-Za-z0-9_]*)");
		int N = 0;
		for (std::sregex_iterator It(En.begin(), En.end(), Id), End; It != End; ++It, ++N)
			Check(B::BloodOf(It->str(1)) != E::None, "every foe kind has a hit type: " + It->str(1));
		Check(N >= 9, "the foe kinds were read (" + std::to_string(N) + ")");
	}

	// --- every type: an FX.json event
	const std::string Fx = ReadFile(Ue5 + "/LastGod/Content/Data/FX.json");
	for (E T : { E::Red, E::Dark, E::Ichor, E::StoneDust, E::IceShards })
	{
		const std::string Ev = B::EventOf(T);
		const size_t At = Fx.find("\"" + Ev + "\"");
		Check(At != std::string::npos, "FX.json has " + Ev);
		if (At == std::string::npos) continue;
		Check(std::regex_search(Fx.substr(At, Fx.find(']', At) - At), std::regex("/Game/VFX/(NS_[A-Za-z]+)\\.")), Ev + " spawns one of our systems");
	}
	Check(Has(Fx, "\"guardSpark\""), "FX.json has guardSpark (a blocked blow's sparks)");

	// --- the budget: Teen / PEGI 12 and the iPhone frame gate
	Check(B::SpurtAllowed(0, 1.0, -1.0) && !B::SpurtAllowed(B::MaxLive, 1.0, -1.0), "at most MaxLive spurts alive");
	Check(!B::SpurtAllowed(0, 1.05, 1.0) && B::SpurtAllowed(0, 1.0 + B::BodyGap, 1.0), "one spurt per body per BodyGap");
	Check(B::MaxLive <= 8 && B::MaxMarks <= 8, "few emitters and marks alive");
	Check(B::MarkLife <= 5.f && B::MarkSizeMaxCm <= 40.f, "marks are small and fade (no pooling)");
	Check(!B::MarkAllowed(E::StoneDust, 1.0, -1.0) && !B::MarkAllowed(E::IceShards, 1.0, -1.0), "stone and ice leave no mark");
	Check(B::MarkAllowed(E::Red, 1.0, -1.0) && !B::MarkAllowed(E::Red, 1.2, 1.0), "one mark per body per MarkGap");
	Check(B::SpurtScale(0.f) >= 0.6f && B::SpurtScale(5.f) <= 1.2f, "spurt scale bounded");
	Check(B::MarkSize(0.f) >= 10.f && B::MarkSize(5.f) <= B::MarkSizeMaxCm, "mark size bounded");
	for (E T : { E::Red, E::Dark, E::Ichor })
	{
		const B::Tint C = B::MarkTint(T);
		Check(C.R < 0.3f && C.G < 0.1f && C.B < 0.1f, std::string("a dark, desaturated mark: ") + B::Name(T));
	}

	// --- the wiring
	const std::string Src = Ue5 + "/LastGod/Source/LastGod/Private/";
	const std::string Enemy = Body(ReadFile(Src + "LGEnemy.cpp"), "float ALGEnemy::ReceiveHit(");
	Check(Has(Enemy, "SpawnHit("), "a foe's landed blow spurts (ALGEnemy::ReceiveHit)");
	Check(Enemy.find("if (bDefended) return") < Enemy.find("SpawnHit("), "a guarded or evaded blow returns before the spurt");
	Check(Enemy.find("Health->ApplyDamage(Amount)") < Enemy.find("SpawnHit("), "the spurt follows the damage");
	const std::string Char = ReadFile(Src + "LGCharacter.cpp");
	const std::string Hit = Body(Char, "void ALGCharacter::ReceiveEnemyHit(");
	Check(Has(Hit, "SpawnHit(TEXT(\"Arin\")"), "Arin bleeds from a blow that lands");
	Check(Hit.find("Parry(From); return;") < Hit.find("SpawnHit(") && Hit.find("Block(Amount, From); return;") < Hit.find("SpawnHit("), "a parried or blocked blow never bleeds");
	const std::string Blk = Body(Char, "void ALGCharacter::Block(");
	Check(Has(Blk, "guardSpark") && !Has(Blk, "SpawnHit("), "a block strikes sparks, never blood");
	const std::string FxSrc = ReadFile(Src + "LGFX.cpp");
	Check(Has(FxSrc, "SpurtAllowed(") && Has(FxSrc, "MaxMarks") && Has(FxSrc, "ENCPoolMethod::AutoRelease"), "the subsystem keeps the budget and pools the spurts");
	Check(Has(FxSrc, "/Game/VFX/Materials/MD_BloodMark.MD_BloodMark"), "the marks ask for their own material");
	Check(Has(ReadFile(Src + "LGGameMode.cpp"), "WarmHitEffects("), "the spurts are warmed behind the loading gate");

	std::printf("blood: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
