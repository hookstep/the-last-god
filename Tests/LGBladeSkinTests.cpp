// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The colours of the other blades (LGCore/LGBladeSkin.h): each has a hue of its own, none burns out to white, and the light
// that comes and goes like far lightning never strobes. Run by Tests/run-tests.sh.
#include "LGCore/LGBladeSkin.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

static int GChecks = 0, GFailed = 0;
static void Check(bool bOk, const std::string& What)
{
	++GChecks;
	if (!bOk) { ++GFailed; std::printf("FAIL: %s\n", What.c_str()); }
}

int main(int, char**)
{
	using LGCore::BladeSkin;
	BladeSkin K{};
	Check(!BladeSkin::Of("", K) && !BladeSkin::Of("bld_default", K), "his own blade has no skin");
	// the hue of a linear colour as a screen shows it, in degrees, and how much colour it has (0 grey, 1 pure)
	auto Hue = [](const float (&C)[3])
	{
		double V[3];
		const double Top = std::max({ C[0], C[1], C[2] });
		for (int I = 0; I < 3; ++I) V[I] = std::pow(C[I] / Top, 1.0 / 2.2);
		const double Lo = std::min({ V[0], V[1], V[2] }), D = 1.0 - Lo;
		const double H = V[0] >= 1.0 ? std::fmod((V[1] - V[2]) / D + 6.0, 6.0) : V[1] >= 1.0 ? (V[2] - V[0]) / D + 2.0 : (V[0] - V[1]) / D + 4.0;
		return std::make_pair(H * 60.0, D);
	};
	const float Own[3] = { 3.0f, 0.62f, 2.45f };
	std::vector<std::pair<std::string, double>> Hues = { { "his own", Hue(Own).first } };
	for (const char* Id : { "bld_ashbound", "bld_stormglass", "bld_founder" })
	{
		const std::string At = std::string(": ") + Id;
		Check(BladeSkin::Of(Id, K), "a skin" + At);
		const auto V = Hue(K.Vent), L = Hue(K.LinkHot), B = Hue(K.LinkBase);
		Check(V.second >= 0.45 && L.second >= 0.45 && B.second >= 0.3, "vent, links' fire and links' iron are colours, not white" + At);
		const float Top = std::max({ K.Vent[0], K.Vent[1], K.Vent[2] });
		Check(Top <= 1.9f && Top >= 0.6f, "the vent is bright and its colour lives" + At);
		Check(K.LinkLeast >= 0.1f && K.LinkLeast <= 0.25f, "the links glow enough to be seen from the play lens" + At);
		Check(std::abs(V.first - L.first) < 25.0, "vent and links in one hue" + At);
		for (const auto& O : Hues) { const double D = std::abs(O.second - V.first); Check(std::min(D, 360.0 - D) >= 40.0, "40 degrees from " + O.first + At); }
		Hues.push_back({ Id, V.first });
	}
	// two minutes at 60 frames a second: never dark, never double, and slow
	int Swells = 0;
	float Was = BladeSkin::FlickerAt(0.0, 0.35f), Lo = Was, Hi = Was, Step = 0.f;
	bool bUp = false;
	double Last = -10.0, Closest = 10.0;
	for (int I = 1; I < 60 * 120; ++I)
	{
		const double T = I / 60.0;
		const float Now = BladeSkin::FlickerAt(T, 0.35f);
		Step = std::max(Step, std::abs(Now - Was)); Lo = std::min(Lo, Now); Hi = std::max(Hi, Now);
		if (!bUp && Now > 1.f) { bUp = true; ++Swells; Closest = std::min(Closest, T - Last); Last = T; }
		if (Now < 0.9f) bUp = false;
		Was = Now;
	}
	Check(Lo >= 0.8f && Hi <= 1.2f, "the light never goes out and never flashes");
	Check(Swells >= 25 && Swells <= 35 && Closest >= 2.0, "a swell about every four seconds, never two within two");
	Check(Step <= 0.04f, "no step between two frames");
	Check(BladeSkin::FlickerAt(3.3, 0.f) == 1.f, "the others burn steady");

	std::printf("blade skins: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
