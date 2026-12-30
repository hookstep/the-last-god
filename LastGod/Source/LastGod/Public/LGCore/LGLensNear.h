// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#pragma once
// (the story audit, in the 20:9 frame: on Glasswater's chain swings a cliff face sat right at the lens, a
// blur of rock over half the screen): the rig's arm and the air view both stop the lens a 12 cm ball off whatever they
// meet, and the round 9 rule moves it only for two meshes or more, so one cliff beside the lens was never moved. In the
// air the final play view keeps ClearCm between the lens and any solid scenery a player sees: the smallest of a fixed set
// of moves (Moves: up, sideways, toward him, in view space) that is clear, reached without passing through anything, with
// a clear line to his head and no nearer to him than the view was. Plain C++ (Tests/LGLensNearTests.cpp);
// ULGCameraGuard::KeepNearClear gives it the world's checks, ALGCameraManager runs it after its last clamp.
#include <cmath>

namespace LGCore
{
	namespace LensNear
	{
		// nothing solid within 40 cm of the lens: inside that a rock face fills a third of the 20:9 frame at the rig's 52-58
		// degree lens and its texture blurs (the near plane is 10 cm)
		constexpr float ClearCm = 40.f;
		// (let go only when the arm's own lens is this much clearer, so the view does not step in and out each frame)
		constexpr float ReleaseCm = 15.f;
		// never nearer his head than this (the guard hides his head within 1.2 m)
		constexpr float MinHeadCm = 130.f;
		// the graded measure for the audit rows: the first of these radii that meets scenery (999 = none within 90 cm)
		constexpr float Radii[] = { 8.f, 15.f, 25.f, 40.f, 60.f, 90.f };
		constexpr float NoneCm = 999.f;
		// taken at once the frame it steps in; from one move to another eased in fast,
		// and home slower
		constexpr float InSpeed = 14.f, OutSpeed = 4.f;

		struct FMove { float F, R, U; };   // cm along the view, its right, its up
		// shortest first (Pick takes the first that passes among equals): up before sideways (a cliff beside him is usually
		// taller than the lens is high), toward him after (it tightens the frame), back only with a rise
		constexpr FMove Moves[] = {
			{ 0, 0, 30 }, { 0, 30, 0 }, { 0, -30, 0 }, { 30, 0, 0 },
			{ 0, 30, 30 }, { 0, -30, 30 }, { 30, 0, 30 }, { -30, 0, 40 },
			{ 0, 0, 60 }, { 0, 60, 0 }, { 0, -60, 0 }, { 60, 0, 0 },
			{ 0, 50, 40 }, { 0, -50, 40 }, { 50, 0, 40 }, { 40, 45, 30 }, { 40, -45, 30 } };
		constexpr int NumMoves = static_cast<int>(sizeof(Moves) / sizeof(Moves[0]));

		inline float Len(const FMove& M) { return std::sqrt(M.F * M.F + M.R * M.R + M.U * M.U); }

		// the move to make: Ok[i] says move i passed every check; Held is the move used last frame (-1 none), kept while it
		// passes unless one at most half as long also does. -1: none passes (the view stays where it is)
		inline int Pick(const bool* Ok, int N, int Held)
		{
			int Best = -1;
			for (int I = 0; I < N; ++I) if (Ok[I] && (Best < 0 || Len(Moves[I]) < Len(Moves[Best]))) Best = I;
			if (Held >= 0 && Held < N && Ok[Held] && Best >= 0 && Len(Moves[Best]) > 0.5f * Len(Moves[Held])) return Held;
			return Best;
		}

		// the audit's graded distance from the first radius that meets scenery
		template <typename FHits>
		inline float Graded(FHits&& HitsWithin)
		{
			for (const float R : Radii) if (HitsWithin(R)) return R;
			return NoneCm;
		}

		// whether the view steps in: in the air with scenery inside ClearCm; once in (on landing too) it lets go only when
		// the arm's own lens is clear by ClearCm + ReleaseCm, and then eases home
		inline bool Wants(bool bAir, bool bHeldNow, bool bTightAtClear, bool bTightAtRelease)
		{
			if (bHeldNow) return bTightAtRelease;
			return bAir && bTightAtClear;
		}
	}
}
