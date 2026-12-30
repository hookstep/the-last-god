// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The burned stone's page (ULGHudWidget): where its panel, the upgrade rows, the line under them and the moves at the right stand, in
// UI units from the middle of the screen. Drawing and finger read the same numbers.
//   keys, mouse, pad   as it was: rows 30 units apart
//   touch              a row is as high as the game's buttons are at least, 48 dp (0.3 inch: 40 points on an iPad). On a phone the panel
//                      is as high as it can be before that, and a row has 38 to 46 points. At 30 units (11 points) a thumb lay over
//                      four rows: it picked the neighbour, and the tap meant to put that right bought it; frost-sap is not given back.
//                      The panel grows for it, between a toast over it and the bars at the foot of the screen, and the line goes
//                      under both columns
// Engine-free: Tests/LGStonePageTests.cpp holds it on every kind of screen.
#pragma once

#include <algorithm>

namespace LGCore::StonePage
{
	constexpr float HalfW = 520.f, TextX = -490.f, MovesX = 60.f, MovesW = 450.f, MovesH = 410.f; // (the moves: seven, 58 units each)
	constexpr float RowX0 = -505.f, RowX1 = -20.f; // where a row answers
	constexpr float ThumbDp = 48.f, KeysPitch = 30.f, UsualH = 1080.f;
	// touch, from the panel's upper edge: the titles, the first move, the first row; then the line's gap, its two lines, the foot
	constexpr float TitleIn = 22.f, MovesIn = 57.f, RowsIn = 62.f, LineGap = 12.f, LineH = 56.f, FootIn = 14.f;
	// touch, free of the panel: one toast's row at the top of the screen (two where it has the room), the bars and the line over them at its foot
	constexpr float OneToast = 232.f, TwoToasts = 288.f, Bars = 130.f;

	struct FLayout
	{
		float Top = -235.f, Foot = 235.f, TitleY = -205.f, MovesY = -170.f;
		float RowsY = -154.f, Pitch = KeysPitch; // the first row's upper edge, the height of each
		float LineY = 40.f, LineWrap = 440.f;
		int Rows = 0;
		float RowMid(int I) const { return RowsY + (static_cast<float>(I) + 0.5f) * Pitch; }
		int RowAt(float X, float Y) const
		{
			if (X < RowX0 || X > RowX1 || Y < RowsY) return -1;
			const int I = static_cast<int>((Y - RowsY) / Pitch);
			return I < Rows ? I : -1;
		}
		bool Inside(float X, float Y) const { return X >= -HalfW && X <= HalfW && Y >= Top && Y <= Foot; }
	};

	// ScreenH: the screen's height in UI units (0: not known yet); UnitsPerDp: LGCore::MenuLayout::UnitsPerDpFor (0: not known, then as high as there is room)
	inline FLayout Of(int Rows, bool bTouch, float ScreenH, float UnitsPerDp)
	{
		FLayout L;
		L.Rows = Rows;
		if (!bTouch || Rows <= 0) return L;
		const float H = ScreenH > 1.f ? ScreenH : UsualH, N = static_cast<float>(Rows);
		const float Room = (H - OneToast - Bars - RowsIn - LineGap - LineH - FootIn) / N;
		L.Pitch = std::max(KeysPitch, UnitsPerDp > 0.f ? std::min(ThumbDp * UnitsPerDp, Room) : Room);
		const float LineIn = std::max(RowsIn + N * L.Pitch, MovesIn + MovesH) + LineGap, Tall = LineIn + LineH + FootIn;
		// in the middle, lower where a toast would be under it
		L.Top = std::max((H - Tall) * 0.5f, std::min(TwoToasts, H - Bars - Tall)) - H * 0.5f;
		L.Foot = L.Top + Tall;
		L.TitleY = L.Top + TitleIn;
		L.MovesY = L.Top + MovesIn;
		L.RowsY = L.Top + RowsIn;
		L.LineY = L.Top + LineIn;
		L.LineWrap = 2.f * -TextX;
		return L;
	}
}
