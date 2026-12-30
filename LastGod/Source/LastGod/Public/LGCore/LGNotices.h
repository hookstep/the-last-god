// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The third-party notices (Licences) in pages of the lines as they are drawn (engine-free).
//
// The text is broken here, by the drawn width, and a page has as many of those lines as stand between the text's top
// and the help line.
#pragma once
#include "LGCore/LGGuides.h"
#include "LGCore/LGMenuLayout.h"
#include "LGCore/LGRules.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace LGCore
{
namespace Guides
{
	// The pages of Text: no line wider than Room (Width(text): its drawn width), no page of more than MaxLines, no word lost
	// or twice. The file's own line ends are an editor's: a paragraph is joined again and broken where the page wants it. A
	// line starting "- " begins a line of its own, what follows it stands two spaces in, as in the file. Blank lines and a
	// form feed do what they do in LGCore::Pages, which cuts the pages
	template <class FWidth>
	std::vector<std::string> NoticePages(const std::string& Text, float Room, int MaxLines, FWidth&& Width)
	{
		std::vector<std::string> Paras;
		bool bOpen = false; // the last one may go on
		for (std::size_t I = 0; I < Text.size();)
		{
			const std::size_t E = std::min(Text.size(), Text.find('\n', I));
			const std::size_t A = Text.find_first_not_of(" \t\r", I);
			std::string Line = A < E ? Text.substr(A, E - A) : std::string();
			Line.erase(Line.find_last_not_of(" \t\r") + 1);
			I = E + 1;
			const bool bAlone = Line.empty() || Line == "\f";
			if (bOpen && !bAlone && Line.compare(0, 2, "- ") != 0) Paras.back() += " " + Line;
			else Paras.push_back(Line);
			bOpen = !bAlone;
		}
		// how much of a word fits after Lead: all of it, or its first letters, never none (whole letters: UTF-8), up to a "/" or a
		// "-" where it has one (an address on a phone)
		const auto Fits = [&](const std::string& Lead, const std::string& Word) -> std::size_t
		{
			if (Width(Lead + Word) <= Room) return Word.size();
			const auto Next = [&](std::size_t N) { do ++N; while (N < Word.size() && (static_cast<unsigned char>(Word[N]) & 0xC0) == 0x80); return N; };
			std::size_t N = Next(0);
			while (N < Word.size() && Width(Lead + Word.substr(0, Next(N))) <= Room) N = Next(N);
			const std::size_t Cut = N < Word.size() ? Word.find_last_of("/-", N - 1) : std::string::npos;
			return Cut == std::string::npos ? N : Cut + 1;
		};
		std::string Out;
		for (const std::string& P : Paras)
		{
			const std::string Further = P.compare(0, 2, "- ") == 0 ? "  " : "";
			std::string Line, Lead;
			for (std::size_t I = 0; I < P.size();)
			{
				const std::size_t E = std::min(P.size(), P.find(' ', I));
				std::string Word = P.substr(I, E - I);
				I = std::min(P.size(), P.find_first_not_of(' ', E));
				if (!Line.empty() && Width(Line + " " + Word) <= Room) { Line += " " + Word; continue; }
				if (!Line.empty()) { Out += Line + "\n"; Lead = Further; }
				// (a word wider than the page goes on in the next line)
				for (std::size_t N = Fits(Lead, Word); N < Word.size(); N = Fits(Lead, Word)) { Out += Lead + Word.substr(0, N) + "\n"; Word.erase(0, N); Lead = Further; }
				Line = Lead + Word;
			}
			Out += Line + "\n";
		}
		return Pages(Out, MaxLines);
	}

	// where the page stands: its text's left and top from the screen's middle, the width of its lines and how many they are.
	// LineH: a line's height as drawn
	struct FNoticesBox { float X = 0.f, Y = 0.f, Room = 0.f; int Lines = 1; };
	// on a phone: the text's size, its two rows in a narrower column, and how wide a line is easy to read, in letter sizes (about
	// 85 letters: 980 units are only 57 of them at a phone's size, and made half as many pages again)
	constexpr float NoticesSp = 12.f, NoticesRowsDp = 220.f, NoticesEms = 45.f;
	inline int NoticeLines(float Top, float Bottom, float LineH) { return std::max(1, static_cast<int>(std::floor((Bottom - Top) / std::max(1.f, LineH) + 0.001f))); }
	// a phone: right of the rows and their band, from the first row's top to the help line (HintTop). RowTextW: the width of
	// the longest "Next page" row; Pt: the text's size
	inline FNoticesBox NoticesOnPhone(const MenuLayout::FLayout& L, float RowTextW, float HintTop, int Pt, float LineH)
	{
		const float U = L.UnitsPerDp, RowsEnd = L.Left + MenuLayout::BandWidth(L.ColW, RowTextW, U) + MenuLayout::RowInsetDp * U;
		const float Wide = std::max(MenuSideWrap, NoticesEms * static_cast<float>(Pt) * 4.f / 3.f);
		FNoticesBox B;
		B.X = std::min(NoticesX(L.Right, RowsEnd), std::max(RowsEnd, L.Right - Wide));
		B.Y = L.Top;
		B.Room = std::min(Wide, L.Right - B.X);
		B.Lines = NoticeLines(B.Y, HintTop - 8.f * U, LineH);
		return B;
	}
	// the computer: where every page's notes stand, down to the key hints (HalfWide: half the screen's width)
	constexpr float NoticesTop = -220.f, NoticesEdge = 20.f, NoticesFootGap = 12.f;
	inline FNoticesBox NoticesOnDesktop(float HalfWide, float LineH)
	{
		FNoticesBox B;
		B.X = MovesPanelX;
		B.Y = NoticesTop;
		B.Room = std::max(200.f, NoticesWrap(HalfWide - NoticesEdge, B.X));
		B.Lines = NoticeLines(B.Y, MenuFooterY - NoticesFootGap, LineH);
		return B;
	}
}
}
