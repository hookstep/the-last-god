// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the foes that carry the Hollow's hammer
// (Veyr, a later boss) swing it in strings of 2-3 blows, each with its own short tell; the big moves stay single
// (LGCore/LGFoeStrings), and the wiring in ALGEnemy. Run by Tests/run-tests.sh: foe-strings-tests <ue5>.
#include "LGCore/LGFoeStrings.h"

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
	using FS = LGCore::FoeStrings;
	using V = LGCore::VeyrFight;
	const std::string Ue5 = Argc > 1 ? Argv[1] : ".";
	// Veyr: every phase's plain blows string 2-3; the feint, the sweep and the howl stay single
	for (int Ph = 1; Ph <= 3; ++Ph)
	{
		int Strings = 0, Attacks = 0, Max = 0;
		for (int S = 0; S < 12; ++S)
		{
			const V::EAttack A = V::Pick(Ph, S, false);
			const int N = FS::VeyrBlows(Ph, A);
			++Attacks;
			Strings += N >= 2 ? 1 : 0;
			Max = N > Max ? N : Max;
			if (A == V::EAttack::Feint || A == V::EAttack::Sweep || A == V::EAttack::Howl) Check(N == 1, "Veyr's feint, sweep and howl stay single (phase " + std::to_string(Ph) + ")");
			else Check(N >= 2 && N <= 3, "Veyr's plain blows string 2-3 (phase " + std::to_string(Ph) + ")");
		}
		Check(Strings * 2 >= Attacks, "at least half of Veyr's attacks are strings in phase " + std::to_string(Ph));
		Check(Max == (Ph == 1 ? 2 : 3), "his longest string: 2 in phase 1, 3 after");
	}
	// fair (Story and Warrior): one blow at a time in phases 1 and 2, strings of two at most in phase 3
	{
		int Most = 0;
		for (int S = 0; S < 24; ++S)
		{
			for (int Ph = 1; Ph <= 2; ++Ph) Check(FS::VeyrBlows(Ph, V::Pick(Ph, S, S % 2 == 0, true), true) == 1, "fair: one blow at a time in phase " + std::to_string(Ph));
			const int N = FS::VeyrBlows(3, V::Pick(3, S, false, true), true);
			Most = N > Most ? N : Most;
		}
		Check(Most == 2, "fair: his longest string is 2, in phase 3");
		Check(FS::VeyrBlows(3, V::EAttack::Sweep, true) == 1 && FS::VeyrBlows(3, V::EAttack::Howl, true) == 1, "fair: the sweep and the howl stay single");
		Check(FS::VeyrBlows(1, V::EAttack::Strike) == 2 && FS::VeyrBlows(3, V::EAttack::Strike) == 3, "Godslayer: 1.0.49's strings");
	}
	Check(std::string(FS::Next("sweep")) == "slam" && std::string(FS::Next("slam")) == "sweep", "a string goes sweep, overhead, sweep");
	Check(FS::StringWindup >= 0.5f, "each blow after the first shows a tell of 0.5 s or more (room to roll)");
	// the wiring
	const std::string Src = Ue5 + "/LastGod/Source/LastGod/";
	const std::string Vey = ReadFile(Src + "Private/LGVeyrFight.cpp"), Foes = ReadFile(Src + "Private/LGFoes.cpp"), En = ReadFile(Src + "Private/LGEnemy.cpp"), Run = ReadFile(Src + "Private/LGMardunRuntime.cpp");
	Check(Has(Vey, "ComboLeft = FoeStringsOn() ? LGCore::FoeStrings::VeyrBlows(VeyrState.Phase, Atk, bFair) - 1 : (T.bFollowUp ? 1 : 0);"), "Veyr's attack sets its string");
	Check(Has(En, "if (Timer <= 0.f && ComboLeft > 0)") && Has(En, "FoeString: %s blow %d (%d more) at %.2f s"), "his follow-ups re-telegraph and are logged");
	Check(Has(Run, "lg.FoeStrings"), "the switch for the before / after");
	std::printf("foe strings: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
