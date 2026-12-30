// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the watch bell of the mountain gate comes down on the snow. It was left where the numbers of a flat yard put it, half
// a metre over the seal's own foot, and the lane falls away there: after the puzzle, and in every try at Veyr, it hung
// in the air over the lane. Now the ground under it is looked for, and it lies there on its side, SinkCm in the snow,
// AsideCm out of the middle of the lane (it is not solid, and nobody should walk through it). Heights in cm over any
// one level, Roll in degrees (0: it hangs; LyingDeg: on its flank, crown and rim both down). Engine-free:
// Tests/LGBellFallTests.cpp.
#pragma once

#include <algorithm>
#include <cmath>

namespace LGCore::BellFall
{
	// (the engine's cone at the bell's scale: 1.1 m high, 1 m across at the rim, 1.08 m with its lip)
	constexpr float HalfHighCm = 55.f, RimCm = 54.f, LyingDeg = 114.f, SinkCm = 5.f, AsideCm = 130.f, OutCm = 60.f, Gravity = 980.f;

	// how high its middle stands over the ground it touches, turned over by Roll
	inline float MiddleOver(float Roll)
	{
		const float A = Roll * 3.14159265f / 180.f, C = std::cos(A), S = std::fabs(std::sin(A));
		return -std::min(HalfHighCm * C, -HalfHighCm * C - RimCm * S);
	}

	struct Pose { float Z = 0.f, Roll = 0.f, Share = 0.f; bool bDown = false; };

	inline Pose Lying(float GroundZ) { return { GroundZ + MiddleOver(LyingDeg) - SinkCm, LyingDeg, 1.f, true }; }

	// T seconds after the briar let go of it at FromZ: it falls, turning over and aside (Share 0..1 of the way), and lies
	inline Pose At(float T, float FromZ, float GroundZ)
	{
		const Pose End = Lying(GroundZ);
		const float Fall = std::sqrt(std::max(0.f, FromZ - End.Z) * 2.f / Gravity);
		if (T >= Fall || Fall <= 0.f) return End;
		Pose P;
		P.Share = T <= 0.f ? 0.f : T / Fall;
		P.Roll = LyingDeg * P.Share * P.Share;
		// (never deeper than it will lie)
		P.Z = std::max(FromZ - 0.5f * Gravity * T * T, GroundZ + MiddleOver(P.Roll) - SinkCm);
		return P;
	}
}
