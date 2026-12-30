// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The iPhone's taps (LGCore/LGHaptics.h): the blows that shake an Android phone tap on an iPhone, a light one lightly, a kill
// hard; never more than 12 a second; nothing with Settings > Vibration off; Android as it was. Then the wiring in LGTouch::Buzz.
#include "LGCore/LGHaptics.h"
#include "LGCore/LGPhone.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

using namespace LGCore;
using Haptics::ETap;

static int Checks = 0, Failed = 0;
static void Check(bool bOk, const std::string& What)
{
	++Checks;
	if (!bOk) { ++Failed; std::printf("  FAIL %s\n", What.c_str()); }
}
static std::string ReadFile(const std::string& P) { std::ifstream F(P, std::ios::binary); std::stringstream S; S << F.rdbuf(); return S.str(); }
static bool Has(const std::string& T, const std::string& W) { return T.find(W) != std::string::npos; }

int main(int Argc, char** Argv)
{
	const std::string Root = Argc > 1 ? Argv[1] : ".";
	// ---- which tap
	auto Blow = [](float Weight, bool bKill) { const HitFeel F = PhoneHit(0.05f, Weight, bKill); return Haptics::TapFor(F.BuzzMs, F.BuzzStrength); };
	Check(Blow(0.3f, false) == ETap::Light && Blow(0.6f, false) == ETap::Medium && Blow(0.6f, true) == ETap::Heavy && Blow(0.3f, true) == ETap::Heavy, "a light blow, a heavy one and a kill are the three taps");
	Check(Haptics::TapFor(0, 1.f) == ETap::None && Haptics::TapFor(-5, 1.f) == ETap::None && Haptics::TapFor(40, 0.f) == ETap::None, "no time or no strength is no tap");
	Check(Haptics::TapFor(5000, 1.f) == Haptics::TapFor(120, 1.f) && Haptics::TapFor(20, 9.f) == Haptics::TapFor(20, 1.f), "held to the limits Android has");
	bool bGrows = true;
	for (int Ms = 1; Ms < 200; ++Ms)
		for (int S = 1; S < 20; ++S)
			bGrows = bGrows && Haptics::TapFor(Ms + 1, S * 0.05f) >= Haptics::TapFor(Ms, S * 0.05f) && Haptics::TapFor(Ms, (S + 1) * 0.05f) >= Haptics::TapFor(Ms, S * 0.05f);
	Check(bGrows, "longer or stronger never taps more softly");
	// ---- how often: blows asked for on every frame, at every frame rate, for ten seconds
	for (int Fps : { 30, 60, 90, 120, 240 })
	{
		double Last = -1.0;
		int N = 0, MostInASecond = 0;
		std::vector<double> At;
		for (int F = 0; F < Fps * 10; ++F)
		{
			const double T = 100.0 + static_cast<double>(F) / Fps;
			if (!Haptics::MayFollow(T, Last, true)) continue;
			Last = T; ++N; At.push_back(T);
			int In = 0;
			for (double A : At) In += T - A < 1.0 - 1e-6 ? 1 : 0;
			MostInASecond = In > MostInASecond ? In : MostInASecond;
		}
		Check(MostInASecond <= 12 && N >= 70, "at " + std::to_string(Fps) + " fps at most 12 taps in any second (" + std::to_string(MostInASecond) + ")");
	}
	Check(Haptics::MayFollow(0.01, -1.0, true) && Haptics::MayFollow(0.01, -1.0, false), "the first one always comes");
	Check(!Haptics::MayFollow(1.05, 1.0, false) && Haptics::MayFollow(1.0625, 1.0, false) && !Haptics::MayFollow(1.0625, 1.0, true), "Android keeps its 60 ms");
	// ---- the wiring
	{
		const std::string T = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGTouch.cpp");
		const size_t A = T.find("void LGTouch::Buzz("), E = T.find("int32 LGTouch::BuzzCount()"), Io = T.find("static void TapIos(");
		const std::string B = A < E && E != std::string::npos ? T.substr(A, E - A) : std::string(), I = Io < A && A != std::string::npos ? T.substr(Io, A - Io) : std::string();
		const size_t Off = B.find("!S->GetSettings()->bHaptics)"), Gap = B.find("LGCore::Haptics::MayFollow(T, GLastBuzz, PLATFORM_IOS != 0)"), Play = B.find("TapIos(LGCore::Haptics::TapFor(Milliseconds, Strength));");
		Check(Off != std::string::npos && Gap != std::string::npos && Play != std::string::npos && Off < Gap && Gap < Play, "the setting first, then the gap, then the tap");
		Check(Has(B.substr(Off == std::string::npos ? 0 : Off, 160), "TapIos(LGCore::Haptics::ETap::None);") && Has(B, "#elif PLATFORM_IOS"), "with the setting off the tap is let go and nothing plays");
		Check(Has(I, "PrepareMobileHaptics(") && Has(I, "TriggerMobileHaptics()") && I.find("ReleaseMobileHaptics()") < I.find("PrepareMobileHaptics("), "the engine holds one at a time: the old one is let go before another is made ready");
		Check(Has(B, "AndroidThunkCpp_Vibrate(FMath::Clamp(FMath::RoundToInt(Strength * 255.f), 1, 255), FMath::Clamp(Milliseconds, 8, 120));"), "Android buzzes as it did");
		// every buzz in the game goes through it, so every one has its tap
		int Calls = 0, Dead = 0;
		for (const char* F : { "LGComboComponent.cpp", "LGPuzzle.cpp", "LGPuzzleBook.cpp", "LGTouch.cpp", "LGMenu.cpp" })
		{
			const std::string C = ReadFile(Root + "/LastGod/Source/LastGod/Private/" + F);
			const std::regex Re("LGTouch::Buzz\\(this, ([0-9]+), ([0-9.]+)f\\)");
			for (std::sregex_iterator It(C.begin(), C.end(), Re), No; It != No; ++It)
			{
				++Calls;
				Dead += Haptics::TapFor(std::atoi((*It)[1].str().c_str()), static_cast<float>(std::atof((*It)[2].str().c_str()))) == ETap::None ? 1 : 0;
			}
		}
		Check(Calls >= 20 && Dead == 0, "each of the game's own buzzes has a tap (" + std::to_string(Calls) + " read)");
	}
	std::printf("haptics: %d checks, %d failed\n", Checks, Failed);
	return Failed ? 1 : 0;
}
