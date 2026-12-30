// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// a lantern's iron: a foot, four bars, a pointed cap and the loop and hook it hangs by, in one piece and one draw; the
// flame in it is the prop's own mesh. No
// asset and no engine: the shape is worked out here, LGArenaDress.cpp draws it, Tests/LGLampTests.cpp holds it. Centimetres; z up, the
// middle of the flame at nothing.
#pragma once

#include "LGCore/LGIronRing.h"

namespace LGCore
{
namespace Lamp
{
	using FShape = IronRing::FShape;

	constexpr int Sides = 8, Bars = 4;
	constexpr double FootZ = -8.6, CapZ = 7.4, TopZ = 13.6;   // the foot's under side, the cap's rim, the cap's point
	constexpr double FootR = 6.0, CapR = 7.0, BarsAt = 5.1, BarIron = 0.42;
	constexpr double LoopR = 2.1, LoopIron = 0.38, LoopZ = TopZ + LoopR;
	constexpr double HookTo = 27.0;                           // the hook's upper end, in the rope it hangs from
	// what may glow in it: the flame's half width and half height
	constexpr double FlameR = 3.2, FlameHalf = 5.6;

	// round about z: a ring of points for every (radius, height) of the outline, each stretch of it with corners of its own (iron, not
	// clay). The outline runs with the outer side on its right hand, from the foot up
	inline void Turn(FShape& Out, const double (*Line)[2], int Count, int Around = Sides)
	{
		constexpr double Tau = 6.283185307179586;
		for (int L = 0; L + 1 < Count; ++L)
		{
			const double R0 = Line[L][0], Z0 = Line[L][1], R1 = Line[L + 1][0], Z1 = Line[L + 1][1];
			const double Long = std::sqrt((R1 - R0) * (R1 - R0) + (Z1 - Z0) * (Z1 - Z0));
			if (Long < 1e-6) continue;
			const double Nr = (Z1 - Z0) / Long, Nz = -(R1 - R0) / Long;
			const int First = static_cast<int>(Out.At.size());
			for (int I = 0; I <= Around; ++I)
				for (int K = 0; K < 2; ++K)
				{
					const double A = Tau * I / Around, C = std::cos(A), S = std::sin(A), R = K ? R1 : R0;
					Out.At.push_back({ R * C, R * S, K ? Z1 : Z0, Nr * C, Nr * S, Nz, -S, C, 0.0, 2.0 * I / Around, K * Long / 12.0 });
				}
			for (int I = 0; I < Around; ++I)
			{
				const int A = First + I * 2, B = A + 2;
				for (int T : { A, A + 1, B + 1, A, B + 1, B }) Out.Tri.push_back(T);
			}
		}
	}
	// a thin bar straight up
	inline void Rod(FShape& Out, double X, double Y, double Z0, double Z1, double Iron)
	{
		const double Line[2][2] = { { Iron, Z0 }, { Iron, Z1 } };
		const size_t First = Out.At.size();
		Turn(Out, Line, 2, 4);
		for (size_t I = First; I < Out.At.size(); ++I) { Out.At[I].X += X; Out.At[I].Y += Y; }
	}
	inline FShape Cage()
	{
		FShape S;
		const double Foot[5][2] = { { 0.0, FootZ }, { FootR, FootZ }, { FootR, FootZ + 1.3 }, { FootR - 1.6, FootZ + 2.1 }, { 0.0, FootZ + 2.1 } };
		const double Cap[6][2] = { { 0.0, CapZ }, { CapR, CapZ }, { CapR, CapZ + 0.8 }, { 2.6, CapZ + 4.2 }, { 1.5, TopZ }, { 0.0, TopZ } };
		Turn(S, Foot, 5);
		Turn(S, Cap, 6);
		for (int K = 0; K < Bars; ++K)
		{
			const double A = 6.283185307179586 * (K + 0.5) / Bars;
			Rod(S, BarsAt * std::cos(A), BarsAt * std::sin(A), FootZ + 1.8, CapZ + 0.2, BarIron);
		}
		IronRing::Add(S, LoopR, LoopIron, 0.0, 0.0, LoopZ, false, 12, 5, 1.0);
		Rod(S, 0.0, 0.0, LoopZ + LoopR - 0.2, HookTo, LoopIron);
		return S;
	}
}
}
