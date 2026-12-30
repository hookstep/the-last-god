// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGDeath.h"

#include <algorithm>
#include <cctype>

namespace LGCore::Death
{
	namespace
	{
		float Clamp01(float V) { return V < 0.f ? 0.f : V > 1.f ? 1.f : V; }
		float Smooth(float A, float B, float T)
		{
			const float X = Clamp01((T - A) / (B - A));
			return X * X * (3.f - 2.f * X);
		}
		std::string Trim(const std::string& S)
		{
			size_t B = 0, E = S.size();
			while (B < E && (std::isspace(static_cast<unsigned char>(S[B])))) ++B;
			while (E > B && (std::isspace(static_cast<unsigned char>(S[E - 1])) || S[E - 1] == ':' || S[E - 1] == ',' || S[E - 1] == '.')) --E;
			return S.substr(B, E - B);
		}
		// the id in words: "hall_guard2" -> "Hall guard2"
		std::string Words(const std::string& Id)
		{
			std::string Out = Id;
			std::replace(Out.begin(), Out.end(), '_', ' ');
			if (!Out.empty()) Out[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(Out[0])));
			return Out;
		}
	}

	float Dilation(float T)
	{
		if (T <= SlowHold) return SlowDilation;
		return SlowDilation + (1.f - SlowDilation) * Smooth(SlowHold, SlowEnd, T);
	}

	float PullBack(float T) { return Smooth(0.1f, 1.6f, T); }
	float Desaturation(float T) { return MaxDesaturation * Smooth(0.3f, 1.6f, T); }
	float Vignette(float T) { return Smooth(0.2f, 1.4f, T); }

	std::string Clean(const std::string& Objective)
	{
		// the first part before a " · " (UTF-8 middle dot): what follows is a timer or a button mark
		static const std::string Dot = " \xC2\xB7 ";
		std::string S = Objective.substr(0, Objective.find(Dot));
		// "(E)", "({n}/{total})": a bracket that holds a button letter or a counter goes
		std::string Out;
		for (size_t I = 0; I < S.size(); ++I)
		{
			if (S[I] == '(')
			{
				const size_t Close = S.find(')', I);
				if (Close != std::string::npos)
				{
					const std::string In = S.substr(I + 1, Close - I - 1);
					if (In.find('{') != std::string::npos || (In.size() == 1 && std::isupper(static_cast<unsigned char>(In[0]))))
					{
						I = Close;
						continue;
					}
				}
			}
			if (S[I] == '{')
			{
				const size_t Close = S.find('}', I);
				if (Close != std::string::npos) { I = Close; continue; }
			}
			Out += S[I];
		}
		return Trim(Out);
	}

	std::string ShortLabel(const std::string& Objective)
	{
		std::string S = Clean(Objective);
		for (const char* Cut : { ": ", ". " })
		{
			const size_t P = S.find(Cut);
			if (P != std::string::npos && P > 0) S = S.substr(0, P);
		}
		S = Trim(S);
		if (S.size() > MaxLabel)
		{
			size_t P = S.rfind(' ', MaxLabel - 3);
			if (P == std::string::npos || P < MaxLabel / 2) P = MaxLabel - 3;
			S = Trim(S.substr(0, P)) + "...";
		}
		return S;
	}

	std::vector<Checkpoint> FromBeats(const std::vector<Beat>& Beats)
	{
		std::vector<Checkpoint> Out;
		for (size_t I = 0; I < Beats.size(); ++I)
		{
			if (!Beats[I].bCheckpoint || Beats[I].Id.empty()) continue;
			std::string L = !Beats[I].Name.empty() ? Trim(Beats[I].Name) : ShortLabel(Beats[I].Objective);
			for (size_t J = I + 1; L.empty() && J < Beats.size(); ++J) L = ShortLabel(Beats[J].Objective);
			if (L.empty()) L = Words(Beats[I].Id);
			bool bDup = false;
			for (const Checkpoint& C : Out) bDup = bDup || C.Id == Beats[I].Id;
			if (!bDup) Out.push_back({ Beats[I].Id, L });
		}
		return Out;
	}

	std::vector<Checkpoint> ChapterOne()
	{
		// (ALGGameMode::SaveChapterOne writes these; a defeat at "arrival" restarts the raid. the mountain gate, with
		// lg.GateHintEarly, and the shrine after Veyr; a gate never saved is never offered)
		return { { "arrival", "The raid on Ashen Pass" }, { "trial", "The hunter's trial" }, { "gate", "The mountain gate" }, { "boss", "Veyr, the Hollow Warden" }, { "altar", "The old shrine" } };
	}

	std::string Key(int Part, const std::string& Id) { return std::to_string(Part) + "|" + Id; }

	void NoteSeen(std::vector<std::string>& Seen, int Part, const std::string& Id)
	{
		if (Id.empty()) return;
		const std::string K = Key(Part, Id);
		if (std::find(Seen.begin(), Seen.end(), K) != Seen.end()) return;
		Seen.push_back(K);
		if (Seen.size() > MaxSeen) Seen.erase(Seen.begin(), Seen.begin() + static_cast<long>(Seen.size() - MaxSeen));
	}

	std::vector<Checkpoint> Reached(const std::vector<Checkpoint>& Ordered, const std::vector<std::string>& Seen, int Part, const std::string& Current)
	{
		std::vector<Checkpoint> Out;
		for (const Checkpoint& C : Ordered)
		{
			const bool bSeen = C.Id == Current || std::find(Seen.begin(), Seen.end(), Key(Part, C.Id)) != Seen.end();
			bool bDup = false;
			for (const Checkpoint& O : Out) bDup = bDup || O.Id == C.Id;
			if (bSeen && !bDup) Out.push_back(C);
		}
		return Out;
	}

	std::vector<std::string> ScreenRows(size_t ReachedCount, bool bOnlyRetry)
	{
		if (bOnlyRetry) return { RowRetry };
		if (ReachedCount >= 2) return { RowRetry, RowChoose, RowTitle };
		return { RowRetry, RowTitle };
	}

	std::vector<std::string> ChooserRows(const std::vector<Checkpoint>& R, const std::string& Current)
	{
		std::vector<std::string> Out;
		for (const Checkpoint& C : R) Out.push_back(C.Id == Current ? C.Label + "  (last)" : C.Label);
		Out.push_back(RowBack);
		return Out;
	}

	std::string ScreenBody(const std::string& Tip)
	{
		const std::string Kept = "Everything Arin carries is kept.";
		return Tip.empty() ? Kept : Tip + "\n" + Kept;
	}

	std::string VeyrBody(int PhaseReached, bool bLights)
	{
		if (PhaseReached >= 2) return "Try again and Veyr stays wounded."; // (only the next try keeps his phase: Title and a new start begin at phase 1)
		return bLights ? "Tap DODGE when it lights up." : std::string();
	}

	std::string ChooserBody() { return "Everything Arin carries is kept."; }

	void BigLayout(MenuLayout::FLayout& L, int N, float W, float H)
	{
		const float U = L.UnitsPerDp;
		const int Rows = std::max(1, N);
		// (the room between the large title and the hint: one column while 48 dp rows fit, else two, as the other pages)
		const float MinTop = L.TitleY + BigTitleGapDp * U;
		const float Avail = L.HintY - 8.f * U - MinTop;
		L.Cols = static_cast<float>(Rows) * MenuLayout::RowDp * U <= Avail + 0.01f ? 1 : 2;
		L.PerCol = (Rows + L.Cols - 1) / L.Cols;
		L.RowH = std::max(MenuLayout::MinRowDp * U, std::min(BigRowDp * U, Avail / static_cast<float>(L.PerCol)));
		L.BandH = L.RowH - 6.f * U;
		L.ColGap = MenuLayout::ColGapDp * U;
		const float Room = std::min(W - 2.f * MenuLayout::MarginDp * U - 12.f * U, L.Right - L.Left) - static_cast<float>(L.Cols - 1) * L.ColGap;
		L.ColW = std::min(BigColDp * U, Room / static_cast<float>(L.Cols));
		// (the rows start a third of the way down, under the title, so the fallen hero shows above and right of them)
		const float ListH = L.RowH * static_cast<float>(L.PerCol);
		const float Wanted = -H * 0.5f + H * 0.33f;
		L.Top = std::max(MinTop, std::min(Wanted, L.HintY - ListH - 8.f * U));
		L.RowPt = MenuLayout::FontFor(BigTextSp, U);
		L.TitlePt = MenuLayout::FontFor(BigTitleSp, U);
	}

	MenuLayout::FLayout PageLayout(int N, int BodyLines, float W, float H, float UnitsPerDp, const FSafe& S, float ColDp)
	{
		MenuLayout::FLayout L;
		const float U = std::max(0.1f, UnitsPerDp);
		L.UnitsPerDp = U;
		const int Rows = std::max(1, N);
		// (the same room on both sides: the island can be on either, the column stays on the screen's centre line; an inset
		// is never taken past PageMaxSideDp / PageMaxEdgeDp, so a platform that reports it in other pixels cannot squeeze the page)
		const float Side = std::max(std::min(std::max(S.L, S.R), PageMaxSideDp * U), MenuLayout::MarginDp * U) + PageSideDp * U;
		const float TopY = -H * 0.5f + std::max(std::min(S.T, PageMaxEdgeDp * U), MenuLayout::MarginDp * U) + PageEdgeDp * U;
		const float BottomY = H * 0.5f - std::max(std::min(S.B, PageMaxEdgeDp * U), MenuLayout::MarginDp * U) - PageEdgeDp * U;
		const float UsableW = std::max(100.f * U, W - 2.f * Side);
		L.TitlePt = MenuLayout::FontFor(PageTitleSp, U);
		L.RowPt = MenuLayout::FontFor(PageTextSp, U);
		L.HintPt = MenuLayout::FontFor(PageBodySp, U);
		const float TitleH = L.TitlePt * 4.f / 3.f;
		const float Under = BodyLines > 0 ? PageBodyGapDp * U + static_cast<float>(BodyLines) * L.HintPt * 4.f / 3.f : 0.f;
		const float Avail = BottomY - TopY - TitleH - PageTitleGapDp * U - Under;
		L.ColGap = MenuLayout::ColGapDp * U;
		L.Cols = 1;
		while (L.Cols < 3 && static_cast<float>((Rows + L.Cols - 1) / L.Cols) * PageMinRowDp * U > Avail + 0.01f) ++L.Cols;
		L.PerCol = (Rows + L.Cols - 1) / L.Cols;
		L.RowH = std::max(PageMinRowDp * U, std::min(PageRowDp * U, Avail / static_cast<float>(L.PerCol)));
		L.BandH = L.RowH - PageBandGapDp * U;
		L.ColW = std::min(ColDp * U, (UsableW - static_cast<float>(L.Cols - 1) * L.ColGap) / static_cast<float>(L.Cols));
		L.Left = -(static_cast<float>(L.Cols) * L.ColW + static_cast<float>(L.Cols - 1) * L.ColGap) * 0.5f;
		L.Right = L.ListRight();
		const float ListH = static_cast<float>(L.PerCol) * L.RowH;
		const float BlockH = TitleH + PageTitleGapDp * U + ListH + Under;
		L.TitleY = std::max(TopY, (TopY + BottomY - BlockH) * 0.5f); // (the block centred in the safe height)
		L.Top = L.TitleY + TitleH + PageTitleGapDp * U;
		L.HintY = L.Top + ListH + PageBodyGapDp * U;
		return L;
	}
}
