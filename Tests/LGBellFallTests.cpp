// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the watch bell of the mountain gate lies on the ground after the puzzle (LGCore/LGBellFall.h): its fall played at 60,
// 30 and 8 pictures a second over level, falling and rising ground; then the seal's side is read. Run by
// Tests/run-tests.sh: bell-fall-tests <ue5>.
#include "LGCore/LGBellFall.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

namespace BF = LGCore::BellFall;

static int GChecks = 0, GFailed = 0;
static void Check(bool bOk, const std::string& What)
{
	++GChecks;
	if (!bOk) { ++GFailed; std::printf("FAIL: %s\n", What.c_str()); }
}
static bool Has(const std::string& Hay, const std::string& Needle) { return Hay.find(Needle) != std::string::npos; }
static std::string ReadFile(const std::string& P) { std::ifstream F(P, std::ios::binary); std::stringstream S; S << F.rdbuf(); return S.str(); }

int main(int Argc, char** Argv)
{
	const std::string Ue5 = Argc > 1 ? Argv[1] : ".";
	Check(std::fabs(BF::MiddleOver(0.f) - 55.f) < 0.1f, "standing on its rim its middle is 55 cm up");
	Check(std::fabs(BF::MiddleOver(90.f) - 54.f) < 0.1f, "on its side by the rim alone 54 cm");
	const float Crown = BF::HalfHighCm * std::cos(BF::LyingDeg * 3.14159265f / 180.f), Rim = -Crown - BF::RimCm * std::sin(BF::LyingDeg * 3.14159265f / 180.f);
	Check(std::fabs(Crown - Rim) < 6.f, "lying, its crown and its rim are both down (" + std::to_string(Crown) + ", " + std::to_string(Rim) + ")");
	for (const float Ground : { 0.f, -45.f, -180.f, -420.f, 60.f })
		for (const float Dt : { 1.f / 60.f, 1.f / 30.f, 1.f / 8.f })
		{
			const std::string Who = "ground " + std::to_string(static_cast<int>(Ground)) + " cm, " + std::to_string(static_cast<int>(1.f / Dt + 0.5f)) + " a second: ";
			float Z = 1e9f, Roll = -1.f, Share = -1.f, T = 0.f;
			bool bDown = false, bOk = true;
			for (; T < 3.f && !bDown; T += Dt)
			{
				const BF::Pose P = BF::At(T, 345.f, Ground);
				bOk = bOk && P.Z <= Z + 0.01f && P.Roll >= Roll && P.Share >= Share && P.Z - BF::MiddleOver(P.Roll) >= Ground - BF::SinkCm - 0.01f;
				Z = P.Z; Roll = P.Roll; Share = P.Share; bDown = P.bDown;
			}
			Check(bOk, Who + "it only falls, turns and goes aside, and never into the ground");
			Check(bDown && T < 1.6f, Who + "down before the seal's 3 s are over (" + std::to_string(T) + ")");
			const float Low = Z - BF::MiddleOver(Roll);
			Check(std::fabs(Low - (Ground - BF::SinkCm)) < 0.01f && Roll == BF::LyingDeg && Share == 1.f, Who + "it lies 5 cm in the snow, on its flank");
			const BF::Pose Quiet = BF::Lying(Ground);
			Check(Quiet.Z == Z && Quiet.Roll == Roll && Quiet.Share == Share, Who + "and just there when the gate was open already");
		}
	Check(BF::At(0.f, 345.f, 0.f).Z == 345.f && BF::At(0.f, 345.f, 0.f).Roll == 0.f, "it starts where it hung");
	Check(BF::At(0.f, 10.f, 0.f).bDown, "nothing to fall: it lies at once");
	const std::string Seal = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGPuzzle.cpp");
	Check(Has(Seal, "TEXT(\"lg.BellDown\"), 1,"), "lg.BellDown is on");
	Check(Has(Seal, "BellFall::Lying(") && Has(Seal, "BellFall::At(BellT, BellZ0, BellFloor)"), "the seal lays it by this rule, after the fall and in a gate already open");
	std::printf("LGBellFall: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
