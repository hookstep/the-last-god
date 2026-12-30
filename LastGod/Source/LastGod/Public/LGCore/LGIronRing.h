// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the ring a Tether bites (LGPuzzle.cpp), at the mountain gate and on the swing posts: round iron with a hole one sees
// through, and the eye that
// holds it to the beam. No asset and no engine: the ring is worked out here, LGPuzzle.cpp draws it, Tests/LGChapterOneTests.cpp
// holds it. Centimetres; x toward the back, y to the side, z up; the ring stands in the y-z plane, its face to -x.
#pragma once

#include <cmath>
#include <vector>

namespace LGCore
{
namespace IronRing
{
	struct FVertex { double X, Y, Z, Nx, Ny, Nz, Tx, Ty, Tz, U, V; };
	struct FShape { std::vector<FVertex> At; std::vector<int> Tri; };

	// the gate's: 107 cm across, its iron 15 cm thick, so that at 720 lines and 12 m it is 60 px wide and its iron 8
	constexpr double GateR = 46.0, GateIron = 7.5;
	// the eye round the ring's lowest iron, across it, and the arm that carries both back to the beam (the ring stands a metre
	// before the briar knot, over the path's side of the beam)
	constexpr double EyeR = 13.0, EyeIron = 3.6, EyeDown = 48.0;
	constexpr double ArmIron = 4.5, ArmDown = 63.0, ArmBack = 113.0;
	// a swing post's
	constexpr double PostR = 21.0, PostIron = 3.8;
	// the gate's light: this far before the ring and this much under its middle (30 cm before it, it whitened the iron), and how
	// strong: in rest, with the heat of a held chain, at a flare. In rest little: the iron stands dark before the pale air behind it
	// (at 7 it took the flame's colour and read as wood among the briar)
	constexpr double LightBefore = 95.0, LightUnder = 25.0;
	constexpr double LightRest = 2.5, LightHeat = 10.0, LightFlare = 26.0;

	// a ring of round iron about the middle: R to the middle of its iron, Iron its half thickness. bAcross: turned a quarter
	// about z (the eye). Repeat: how often the iron's picture goes round it
	inline void Add(FShape& Out, double R, double Iron, double Cx, double Cy, double Cz, bool bAcross, int Around, int Section, double Repeat)
	{
		constexpr double Tau = 6.283185307179586;
		const int First = static_cast<int>(Out.At.size());
		for (int I = 0; I <= Around; ++I)
			for (int K = 0; K <= Section; ++K)
			{
				const double A = Tau * I / Around, B = Tau * K / Section;
				const double Oy = std::cos(A), Oz = std::sin(A);                    // from the middle outward
				const double Nx = -std::sin(B), Ny = std::cos(B) * Oy, Nz = std::cos(B) * Oz;
				FVertex P{ Iron * Nx, R * Oy + Iron * Ny, R * Oz + Iron * Nz, Nx, Ny, Nz, 0.0, -Oz, Oy, Repeat * I / Around, static_cast<double>(K) / Section };
				if (bAcross) P = { -P.Y, P.X, P.Z, -P.Ny, P.Nx, P.Nz, -P.Ty, P.Tx, P.Tz, P.U, P.V };
				P.X += Cx; P.Y += Cy; P.Z += Cz;
				Out.At.push_back(P);
			}
		// (the engine's front is the side from which a triangle runs clockwise in its left-handed space)
		const int Row = Section + 1;
		for (int I = 0; I < Around; ++I)
			for (int K = 0; K < Section; ++K)
			{
				const int A = First + I * Row + K, B = A + Row;
				for (int T : { A, B, B + 1, A, B + 1, A + 1 }) Out.Tri.push_back(T);
			}
	}
	// a round bar from X0 back to X1; its front end is closed by a flat cap
	inline void AddBar(FShape& Out, double Iron, double X0, double X1, double Cz, int Section)
	{
		constexpr double Tau = 6.283185307179586;
		const int First = static_cast<int>(Out.At.size()), Row = Section + 1;
		for (int I = 0; I < 2; ++I)
			for (int K = 0; K <= Section; ++K)
			{
				const double B = Tau * K / Section, Ny = std::cos(B), Nz = std::sin(B);
				Out.At.push_back({ I ? X1 : X0, Iron * Ny, Cz + Iron * Nz, 0.0, Ny, Nz, 1.0, 0.0, 0.0, I * (X1 - X0) / 48.0, static_cast<double>(K) / Section });
			}
		for (int K = 0; K < Section; ++K)
			for (int T : { K, Row + K + 1, K + 1, K, Row + K, Row + K + 1 }) Out.Tri.push_back(First + T);
		const int Mid = static_cast<int>(Out.At.size());
		Out.At.push_back({ X0, 0.0, Cz, -1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.5, 0.5 });
		for (int K = 0; K <= Section; ++K)
		{
			const double B = Tau * K / Section;
			Out.At.push_back({ X0, Iron * std::cos(B), Cz + Iron * std::sin(B), -1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.5 + 0.1 * std::cos(B), 0.5 + 0.1 * std::sin(B) });
		}
		for (int K = 0; K < Section; ++K)
			for (int T : { Mid, Mid + 1 + K, Mid + 2 + K }) Out.Tri.push_back(T);
	}
	inline FShape Gate()
	{
		FShape S;
		Add(S, GateR, GateIron, 0.0, 0.0, 0.0, false, 40, 12, 6.0);
		Add(S, EyeR, EyeIron, 0.0, 0.0, -EyeDown, true, 18, 8, 2.0);
		AddBar(S, ArmIron, -10.0, ArmBack, -ArmDown, 10);
		return S;
	}
	inline FShape Post()
	{
		FShape S;
		Add(S, PostR, PostIron, 0.0, 0.0, 0.0, false, 28, 10, 3.0);
		return S;
	}
	// how much of the ring's round is open: a plate has 0
	constexpr double Open(double R, double Iron) { return ((R - Iron) * (R - Iron)) / ((R + Iron) * (R + Iron)); }
}
}
