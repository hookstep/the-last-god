// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#pragma once
// which man a swing post takes, and the body its path is checked with. Plain C++ (Tests/LGSwingTests.cpp).
//
// A post swings a man to its landing, one way. The offer asked only for the ring within 20 m and in front of him
// (ALGPuzzleActor::FindUsable), and PULL gives a post the press before a grab or the Tether Pull, so a man who had
// crossed could be taken again from the far side. In the full Rimegorge run under a player's fall rules the bot, 3 s
// into the ambush past the first gap and 6 m beyond the landing, tapped PULL for a foe with the post in front of him:
// the arc was lifted 620 cm, cut short at 22% under the quarry cliff beside the path and let him go 664 cm from the
// landing, in the air among five foes (the crossing itself: lifted 80 cm, 0 cm). In the village's first snow the climb
// to the stone was swung from the gate side of a ring whose landing lay between him and the ring.
//
// The rule: a post swings only a man who stands short of its landing, MinShortM or more, measured along the line from
// the post to the landing. That is the side the swing leaves from in every chapter: where the post stands on the far
// lip with the landing behind it (the Rimegorge, the Cinderwood, the Stormteeth, the Undernight), and where it stands
// on the near side of a barricade with the landing past it (the village's two rings).
#include <cmath>

namespace LGCore
{
	namespace Swing
	{
		// metres short of the landing he must stand, along the post-to-landing line. Under the 3.5 to 5.3 m between any
		// post and its landing, so a man beside or behind a post is still taken; and a man who has landed and gives
		// ground to a blow is not taken again
		constexpr float MinShortM = 2.f;

		// a place on the plan (metres; any two level axes at right angles, the game's or Unreal's)
		struct P2 { double X = 0.0, Y = 0.0; };

		// how far short of the landing he stands along the line from the post to the landing (negative: beyond it). A
		// post that stands on its own landing has no line: his plain distance from the mark
		inline double ShortOfLandingM(const P2& Man, const P2& Post, const P2& Land)
		{
			const double Dx = Land.X - Post.X, Dy = Land.Y - Post.Y;
			const double Len = std::sqrt(Dx * Dx + Dy * Dy);
			if (Len < 0.01) return std::sqrt((Man.X - Land.X) * (Man.X - Land.X) + (Man.Y - Land.Y) * (Man.Y - Land.Y));
			return ((Land.X - Man.X) * Dx + (Land.Y - Man.Y) * Dy) / Len;
		}

		// the post takes him: no prompt, no lit PULL and no swing otherwise (the press goes on to the grab or the pull)
		inline bool Offers(const P2& Man, const P2& Post, const P2& Land) { return ShortOfLandingM(Man, Post, Land) >= MinShortM; }

		// ---- a post over a gap waits for the fight he stands in ----
		// PULL gives a post the press before a grab or the Tether Pull, and a swing goes one way. So a player who
		// presses PULL at a foe could find himself across the gap in the middle of a fight. The post therefore takes
		// nobody while the beat that runs waits for its foes and one of them, living or still to
		// come, stands on Arin's side: short of the landing as he is, by the same line. Foes only beyond the gap keep no post
		// shut: he has to get to them (a fall that set him down before the gap again).
		// Only a post that stands over a gap: the village's two rings help over a barricade on flat ground
		inline bool OnNearSide(const P2& Foe, const P2& Post, const P2& Land) { return ShortOfLandingM(Foe, Post, Land) >= MinShortM; }
		template <typename FFoes> inline bool Waits(bool bOverGap, bool bBeatWaitsForFoes, const FFoes& Foes, const P2& Post, const P2& Land)
		{
			if (!bOverGap || !bBeatWaitsForFoes) return false;
			for (const P2& F : Foes) if (OnNearSide(F, Post, Land)) return true;
			return false;
		}

		// Whether a post stands over a gap, asked once as it is built: a look down every GapStepM along its own line, from the
		// post back the way he comes, GapLookM far. Ground(M) says whether anything to stand on lies within GapDeepM under the
		// post's foot M metres before it. Every chasm of the story begins right before its post, on the far lip
		constexpr double GapLookM = 8.0, GapStepM = 0.5, GapDeepM = 5.0;
		template <typename FGround> inline bool OverGap(FGround&& Ground, double* OutAtM = nullptr)
		{
			for (int K = 1; K * GapStepM <= GapLookM + 1e-9; ++K)
				if (!Ground(K * GapStepM)) { if (OutAtM) *OutAtM = K * GapStepM; return true; }
			return false;
		}

		// The path check. The arc's low point is lifted, a step at a time, until a body can travel its 16 chords; then
		// the swing is flown with his own capsule and ends where anything stops it. The check used a body 4 cm thinner
		// than his on every chord, so an arc the thin body cleared by less than that was chosen and then cut: the
		// Stormteeth's first swing at 94% and the Undernight's at 92%, each lifted 180 cm, each about 1.6 m short of
		// its landing. On the levels' own collision the thin body clears those two arcs by 2 and 4 cm and his own meets
		// the ground at 92% and 89%, within 10 cm of where the engine stopped him (swings, ); from 72 take-off spots at
		// the three posts of those chapters 16 are cut that way, none with this. The first chord leaves from his feet,
		// where his own capsule rests on the ground: it keeps the thin body. The other fifteen take a body 1 cm fatter
		// than his (a low arc sags up to 3.4 mm under its chords)
		constexpr int PathChords = 16;
		constexpr float StartSkinCm = 4.f, FlightSkinCm = -1.f;
		inline float PathSkinCm(int Chord) { return Chord <= 0 ? StartSkinCm : FlightSkinCm; }
	}
}
