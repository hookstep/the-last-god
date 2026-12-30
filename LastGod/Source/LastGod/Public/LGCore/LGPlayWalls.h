// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The invisible walls round the play area (ALGPlayBounds): where along each edge of its polygons one stands. No engine
// here, so Tests/LGPlayWallsTests.cpp can hold them against Bounds.json itself.
// the areas overlap (a landing's circle on the road that runs through it) and the walls follow the edge of all of
// them together. An edge was laid in pieces of up to 4 m, whole or not at all by the piece's middle, so where a landing
// opens on its road a wall stood up to a metre out into the open, unseen, beside the landing's own: whoever ran along the
// landing's edge to the road stopped dead in the corner between the two (the landings of parts 6 and 9, seven of the 108
// recorded runs, the test player set down past it each time). Now a piece is cut where another area's edge crosses it and
// ends there.
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace LGCore
{
namespace PlayWalls
{
	constexpr double PieceM = 4.0;     // a wall piece's most length
	constexpr double LeastM = 0.01;    // a cut shorter than this is no piece
	constexpr float HalfThickCm = 25.f;
	constexpr float OverlapCm = 20.f;  // a piece runs so far on under the next, or the corner between them would be open

	struct FPt { double X = 0.0, Y = 0.0; };
	using FPoly = std::vector<FPt>;
	struct FPiece { FPt A, B; float PastA = OverlapCm, PastB = OverlapCm; };

	inline bool Inside(const FPoly& P, FPt At)
	{
		bool bIn = false;
		for (size_t I = 0, J = P.size() - 1; I < P.size(); J = I++)
			if ((P[I].Y > At.Y) != (P[J].Y > At.Y) && At.X < (P[J].X - P[I].X) * (At.Y - P[I].Y) / (P[J].Y - P[I].Y) + P[I].X) bIn = !bIn;
		return bIn;
	}
	inline bool InsideAny(const std::vector<FPoly>& All, FPt At, size_t Skip)
	{
		for (size_t K = 0; K < All.size(); ++K)
			if (K != Skip && Inside(All[K], At)) return true;
		return false;
	}
	inline FPt Lerp(FPt A, FPt B, double T) { return { A.X + (B.X - A.X) * T, A.Y + (B.Y - A.Y) * T }; }

	// the walls of the piece A to B of area K's edge: all of it, the parts of it no other area holds, or none
	inline void Lay(const std::vector<FPoly>& All, size_t K, FPt A, FPt B, std::vector<FPiece>& Out)
	{
		std::vector<double> Cuts = { 0.0, 1.0 };
		const double Dx = B.X - A.X, Dy = B.Y - A.Y, Long = std::hypot(Dx, Dy);
		for (size_t O = 0; O < All.size(); ++O)
			for (size_t I = 0, J = All[O].size() - 1; O != K && I < All[O].size(); J = I++)
			{
				const FPt P = All[O][J], Q = All[O][I];
				const double Ex = Q.X - P.X, Ey = Q.Y - P.Y, Det = Dx * Ey - Dy * Ex;
				if (std::fabs(Det) < 1e-9) continue; // (side by side: they do not cross)
				const double T = ((P.X - A.X) * Ey - (P.Y - A.Y) * Ex) / Det, U = ((P.X - A.X) * Dy - (P.Y - A.Y) * Dx) / Det;
				if (T > 0.0 && T < 1.0 && U >= 0.0 && U <= 1.0) Cuts.push_back(T);
			}
		std::sort(Cuts.begin(), Cuts.end());
		for (size_t I = 0; I + 1 < Cuts.size(); ++I)
		{
			const double T0 = Cuts[I], T1 = Cuts[I + 1];
			if ((T1 - T0) * Long < LeastM || InsideAny(All, Lerp(A, B, (T0 + T1) * 0.5), K)) continue;
			Out.push_back({ Lerp(A, B, T0), Lerp(A, B, T1), T0 > 0.0 ? 0.f : OverlapCm, T1 < 1.0 ? 0.f : OverlapCm });
		}
	}
	// how many pieces an edge is laid in
	inline int Pieces(FPt A, FPt B) { return std::max(1, static_cast<int>(std::ceil(std::hypot(B.X - A.X, B.Y - A.Y) / PieceM))); }
}
}
