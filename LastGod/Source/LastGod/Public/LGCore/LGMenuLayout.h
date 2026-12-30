// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the touch menu's layout in density-independent
// units. On a 20:9 phone the rows were 30 Slate units (about 12 dp) with 14 pt text. Now every row is a touch target
// of at least 48 dp (40 dp only where a page has more rows than two columns hold), its text about 18 sp, and a long
// list splits into two columns. Engine-free: LGMenu.cpp places the widgets from it, the unit tests hold the sizes.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

namespace LGCore::MenuLayout
{
	constexpr float RowDp = 48.f, MinRowDp = 40.f, TextSp = 18.f, TitleSp = 24.f, HintSp = 13.f;
	constexpr float MarginDp = 12.f, TitleDp = 40.f, HintDp = 26.f, ColGapDp = 24.f, MaxColDp = 340.f;
	// a Slate font size is in points at 96 dpi: a size of S draws about S * 4/3 Slate units tall
	// a row's text size so its estimated width fits MaxW (glyphs about 0.52 of the line height), never under 14 sp
	inline int FitFont(int Pt, int Chars, float MaxW, float UnitsPerDp)
	{
		const float Est = Chars * 0.52f * Pt * 4.f / 3.f;
		if (Est <= MaxW || Chars <= 0) return Pt;
		return std::max(static_cast<int>(std::lround(14.f * UnitsPerDp * 0.75f)), static_cast<int>(Pt * MaxW / Est));
	}
	inline int FontFor(float Sp, float UnitsPerDp) { return std::max(8, static_cast<int>(std::lround(Sp * UnitsPerDp * 0.75f))); }

	// (a 10.95" tablet: the title page drawn about three times too large, its rows over each other):
	// the screen's short side in dp comes from its physical size (inches x 160), never from a pixel count. On Android the
	// engine's display metrics are the render surface (r.MobileContentScaleFactor: 560 px on the tablet's 1600 px panel),
	// so "dpi / 160 x Slate units / pixels" came out 2-3x too large on every phone that renders under native resolution.
	constexpr float MinShortDp = 300.f, MaxShortDp = 1400.f;
	inline float ShortDpFromInches(float ShortInches) { return ShortInches > 0.5f ? std::min(MaxShortDp, std::max(MinShortDp, ShortInches * 160.f)) : 0.f; }
	// Slate units to a dp for a screen UnitsShort Slate units and ShortDp dp across its short side (0: unknown)
	inline float UnitsPerDpFor(float UnitsShort, float ShortDp) { return ShortDp > 1.f && UnitsShort > 1.f ? UnitsShort / ShortDp : 0.f; }

	// (seen on the phone layout: the band behind the selected row ended before a long row's last
	// words): the band is as wide as its column and never shorter than the row it marks. A row's text starts SelInsetDp
	// in from the band's left; the band runs BandTailDp past its last letter. TextW: the row's width as drawn (the font
	// measure), in Slate units
	constexpr float SelInsetDp = 18.f, RowInsetDp = 12.f, BandTailDp = 12.f;
	inline float BandWidth(float ColW, float TextW, float UnitsPerDp) { return std::max(ColW, (SelInsetDp + BandTailDp) * UnitsPerDp + TextW); }
	// a row's width when nothing can measure it: the estimate FitFont uses
	inline float EstTextWidth(int Chars, int Pt) { return static_cast<float>(Chars) * 0.52f * static_cast<float>(Pt) * 4.f / 3.f; }

	// the largest size, Pt at most, at which a line of so many letters stays on one line of MaxW (there is room for one
	// line at the foot of a page)
	inline int OneLinePt(int Pt, int Chars, float MaxW)
	{
		return EstTextWidth(Chars, Pt) <= MaxW ? Pt : std::max(8, static_cast<int>(static_cast<float>(Pt) * MaxW / EstTextWidth(Chars, Pt)));
	}

	// how many lines a text takes where it is wrapped at Wrap: word by word, as the page breaks it. Width: a piece's
	// width (the font measure, or a model in the tests)
	template <class FWidth>
	int WrappedLines(const std::string& Text, float Wrap, FWidth&& Width)
	{
		int Lines = 0;
		size_t From = 0;
		while (From <= Text.size())
		{
			const size_t End = std::min(Text.find('\n', From), Text.size());
			std::string Line;
			++Lines;
			for (size_t At = From; At < End;)
			{
				const size_t Stop = std::min(Text.find(' ', At), End);
				const std::string Word = Text.substr(At, Stop - At), Longer = Line.empty() ? Word : Line + " " + Word;
				if (!Line.empty() && Width(Longer) > Wrap) { ++Lines; Line = Word; } else Line = Longer;
				At = Stop + 1;
			}
			From = End + 1;
		}
		return Lines;
	}

	struct FLayout
	{
		int Cols = 1, PerCol = 0;
		float RowH = 0.f, BandH = 0.f, ColW = 0.f, ColGap = 0.f;
		float Left = 0.f, Top = 0.f;      // the first row's top left, from the screen's centre
		float TitleY = 0.f, HintY = 0.f;  // from the centre
		int RowPt = 0, TitlePt = 0, HintPt = 0;
		float UnitsPerDp = 1.f;
		float Right = 0.f; // the list area's right edge, from the centre (inside the safe area, less the margin)
		bool bBeside = false; // the page's text stands right of the list
		// row I's band: top left and size, from the centre
		float RowX(int I) const { return Left + (PerCol > 0 ? I / PerCol : 0) * (ColW + ColGap); }
		float ListRight() const { return Left + Cols * ColW + (Cols - 1) * ColGap; }
		float RowY(int I) const { return Top + (PerCol > 0 ? I % PerCol : I) * RowH; }
		// the row under a point (from the centre), or -1
		// (a row takes the tap up to the next column or the page's text beside it, the gap included, and
		// as far as its words are drawn (TextRight, from the centre, when known): a tap on a visible value never closes the page)
		float HitW(int I, const float* TextRight = nullptr) const
		{
			const float W = ColW + (Cols > 1 || bBeside ? ColGap : 0.f);
			return TextRight ? std::max(W, TextRight[I] - RowX(I)) : W;
		}
		int Hit(float X, float Y, int N, const float* TextRight = nullptr) const
		{
			for (int I = 0; I < N; ++I)
				if (X >= RowX(I) && X < RowX(I) + HitW(I, TextRight) && Y >= RowY(I) && Y < RowY(I) + RowH) return I;
			return -1;
		}
	};

	// the page's text beside the list keeps at least this much width (the Settings and Controls notes)
	constexpr float BodyDp = 280.f;
	// the screen's safe area in Slate units: the island / notch and rounded corners (iOS: 59 pt each side in landscape), the home bar (21 pt)
	struct FInsets { float L = 0.f, T = 0.f, R = 0.f, B = 0.f; };
	// (the island and corners are 59 pt, about 62 dp on an iPhone; the home bar 21 pt)
	constexpr float MaxSafeSideDp = 80.f, MaxSafeEdgeDp = 32.f;
	// the touch HUD's safe-area insets (ULGTouchWidget::SafeArea), in Slate units: capped in dp as the pages are, so an Android
	// that reports its insets in native pixels can't push the controls far in (the units-only clamp of 240 let
	// it); never past the old units caps either, which an unknown dp (UnitsPerDp 0, the Mac) keeps. The iPhone 16's island,
	// 162.3 units at 2.64 units a dp, is 61 dp: under 80
	constexpr float HudSideMaxUnits = 240.f, HudEdgeMaxUnits = 120.f;
	inline float HudSideInset(float Units, float UnitsPerDp)
	{
		const float Cap = UnitsPerDp > 0.f ? std::min(HudSideMaxUnits, MaxSafeSideDp * UnitsPerDp) : HudSideMaxUnits;
		return std::min(Cap, std::max(0.f, Units));
	}
	inline float HudEdgeInset(float Units, float UnitsPerDp)
	{
		const float Cap = UnitsPerDp > 0.f ? std::min(HudEdgeMaxUnits, MaxSafeEdgeDp * UnitsPerDp) : HudEdgeMaxUnits;
		return std::min(Cap, std::max(0.f, Units));
	}
	// the plate that offers Hindi subtitles over a first play's loading card and first scene: the top right corner,
	// inside the safe area (the camera hole), a thumb high. Left and top from the screen's own top left corner, Slate units
	constexpr float OfferWDp = 150.f, OfferHDp = 54.f, OfferSp = 15.f;
	struct FPlate { float X = 0.f, Y = 0.f, W = 0.f, H = 0.f; int Pt = 0; };
	inline FPlate OfferPlate(float W, float UnitsPerDp, const FInsets& Safe = FInsets())
	{
		const float U = std::max(0.1f, UnitsPerDp);
		FPlate P;
		P.W = OfferWDp * U;
		P.H = OfferHDp * U;
		P.X = W - std::min(std::max(0.f, Safe.R), MaxSafeSideDp * U) - MarginDp * U - P.W;
		P.Y = std::max(MarginDp * U, std::min(Safe.T, MaxSafeEdgeDp * U));
		P.Pt = FontFor(OfferSp, U);
		return P;
	}

	// N rows on a screen W x H Slate units, UnitsPerDp Slate units to a dp; bBodyBeside: the page's text goes right of the list
	inline FLayout Compute(int N, float W, float H, float UnitsPerDp, bool bBodyBeside = false, bool bOneColumn = false, const FInsets& Safe = FInsets())
	{
		FLayout L;
		const float U = std::max(0.1f, UnitsPerDp);
		L.UnitsPerDp = U;
		const float Margin = MarginDp * U;
		// (zero insets: exactly the old 24 dp left / 12 dp elsewhere) (as LGCore::Death::PageLayout: an inset is never
		// taken past MaxSafeSideDp / MaxSafeEdgeDp, so a platform that reports it in native pixels, Android's
		// TitleSafePaddingSize, cannot squeeze the pause or settings pages)
		const float SL = std::min(Safe.L, MaxSafeSideDp * U), SR = std::min(Safe.R, MaxSafeSideDp * U), ST = std::min(Safe.T, MaxSafeEdgeDp * U), SB = std::min(Safe.B, MaxSafeEdgeDp * U);
		const float LeftPad = std::max(Margin + 12.f * U, SL + Margin), RightPad = std::max(Margin, SR + Margin);
		const float TopPad = std::max(Margin, ST), BottomPad = std::max(Margin, SB);
		const float Avail = H - TopPad - BottomPad - TitleDp * U - HintDp * U;
		const int Fit48 = std::max(1, static_cast<int>(std::floor(Avail / (RowDp * U) + 0.03f)));
		const int Fit40 = std::max(1, static_cast<int>(std::floor(Avail / (MinRowDp * U) + 0.03f)));
		// one column while 48 dp rows fit, then two; a list two columns cannot hold at 40 dp gets three
		L.Cols = N <= Fit48 || (bOneColumn && N <= Fit40) ? 1 : (N + 1) / 2 <= Fit40 ? 2 : 3;
		// (no more than the list needs: three only past what two hold at 40 dp)
		L.PerCol = std::max(1, (N + L.Cols - 1) / L.Cols);
		L.RowH = std::max(MinRowDp * U, std::min(RowDp * U, Avail / L.PerCol));
		L.BandH = L.RowH - 4.f * U;
		L.ColGap = ColGapDp * U;
		const float Reserve = bBodyBeside ? (L.Cols == 3 ? 200.f : BodyDp) * U + L.ColGap : 0.f;
		L.ColW = std::min((bOneColumn ? 520.f : MaxColDp) * U, (W - LeftPad - RightPad - (L.Cols - 1) * L.ColGap - Reserve) / L.Cols);
		L.Left = -W * 0.5f + LeftPad;
		L.Right = W * 0.5f - RightPad;
		L.TitleY = -H * 0.5f + TopPad;
		L.Top = L.TitleY + TitleDp * U;
		L.HintY = H * 0.5f - BottomPad - HintDp * U + 6.f * U;
		L.RowPt = FontFor(TextSp, U);
		L.TitlePt = FontFor(TitleSp, U);
		L.HintPt = FontFor(HintSp, U);
		L.bBeside = bBodyBeside;
		return L;
	}

	// the room a row's words have. Where anything stands right of the column (another column, the page's text) the row
	// stays inside it, so its band (BandWidth) is exactly the column; a one-column page with nothing beside may run to
	// the safe edge
	inline float RowRoom(const FLayout& L, int I)
	{
		const float Edge = L.Cols == 1 && !L.bBeside ? L.Right : L.RowX(I) + L.ColW;
		return Edge - L.RowX(I) - (SelInsetDp + BandTailDp) * L.UnitsPerDp;
	}
	// how a row is drawn: its size, and whether its value goes on a second line ("Story reminder" over "< Blocked >")
	constexpr float RowMinSp = 12.f, RowComfortSp = 15.f, RowFloorSp = 10.f, TwoLineLead = 1.2f;
	// (the two lines of one row stand closer to each other than to the rows over and under them: the second line's step, of a
	// line's own height)
	constexpr float PairLead = 0.88f;
	struct FRowFit { int Pt = 0; bool bTwoLines = false; };
	// where such a row breaks: a setting's value under its name ("name   < value >": at the "   <"), any other row at the
	// space nearest its middle. At: the first line's end; Skip: the letters left out between the lines; At < 0: no break
	struct FSplit { int At = -1, Skip = 0; };
	template <class C>
	FSplit SplitRow(const C* T, int N)
	{
		for (int I = 0; I + 3 < N; ++I)
			if (T[I] == C(' ') && T[I + 1] == C(' ') && T[I + 2] == C(' ') && T[I + 3] == C('<')) return { I, 3 };
		// ("Ultra  \u00B7  Needs a faster device" breaks at its dot, which then stands on neither line; the dot is two bytes in
		// UTF-8. Only where a short note follows: a preset's longer line on the first-launch page is larger broken in the middle)
		for (int I = 1; I + 5 < N; ++I)
		{
			const int D = T[I + 2] == C(0xC2) && T[I + 3] == C(0xB7) ? 2 : T[I + 2] == C(0xB7) ? 1 : 0, Rest = N - (I + D + 4);
			if (D > 0 && Rest > 0 && Rest <= 24 && T[I] == C(' ') && T[I + 1] == C(' ') && T[I + D + 2] == C(' ') && T[I + D + 3] == C(' ')) return { I, D + 4 };
		}
		FSplit Best;
		for (int I = 1; I + 1 < N; ++I)
			if (T[I] == C(' ') && (Best.At < 0 || std::abs(2 * I - N) < std::abs(2 * Best.At - N))) Best = { I, 1 };
		// (a break among several spaces takes them all: "Founder's Ember · chains   (comes with ...)" began its second
		// line two spaces in)
		while (Best.At > 1 && T[Best.At - 1] == C(' ')) { --Best.At; ++Best.Skip; }
		while (Best.At > 0 && Best.At + Best.Skip + 1 < N && T[Best.At + Best.Skip] == C(' ')) ++Best.Skip;
		return Best;
	}
	// Width(Pt, bTwoLines): the widest line of the row at that size, in Slate units (the font measure, or a model in the
	// tests). Shrunk in steps to 12 sp; a row that needs less than 15 sp on one line goes on two lines where they are larger
	// (a setting's value under its name), at a size two
	// lines of which stand inside the band (SplitRow); last, down to 10 sp. bCanSplit: the row has a place to break
	template <class FWidth>
	FRowFit FitRow(int Pt, float Room, float BandH, float UnitsPerDp, bool bCanSplit, FWidth&& Width)
	{
		const float U = std::max(0.1f, UnitsPerDp);
		const int MinPt = FontFor(RowMinSp, U), FloorPt = FontFor(RowFloorSp, U);
		auto Shrink = [](int P, int To) { return std::max(To, std::min(P - 1, static_cast<int>(std::floor(P * 0.92f)))); };
		FRowFit F{ Pt, false };
		while (F.Pt > MinPt && Width(F.Pt, false) > Room) F.Pt = Shrink(F.Pt, MinPt);
		const bool bOneFits = Width(F.Pt, false) <= Room;
		if (bOneFits && F.Pt >= FontFor(RowComfortSp, U)) return F;
		if (bCanSplit)
		{
			// (two lines of size P are 2 x 1.2 x P x 4/3 units tall; taken where they are larger than the one line)
			int P = std::min(Pt, static_cast<int>(std::floor(BandH / (2.f * TwoLineLead * 4.f / 3.f))));
			while (P > FloorPt && Width(P, true) > Room) P = Shrink(P, FloorPt);
			if (Width(P, true) <= Room && (!bOneFits || P > F.Pt)) return { P, true };
		}
		if (bOneFits) return F;
		while (F.Pt > FloorPt && Width(F.Pt, false) > Room) F.Pt = Shrink(F.Pt, FloorPt);
		return F;
	}
}
