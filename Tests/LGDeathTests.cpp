// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the death moment and the checkpoint choice (LGCore/LGDeath), with guards on the Unreal wiring. Run by Tests/run-tests.sh:
// death-tests <ue5>.
#include "LGCore/LGDeath.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

static int GChecks = 0, GFailed = 0;
static void Check(bool bOk, const std::string& What)
{
	++GChecks;
	if (!bOk) { ++GFailed; std::printf("FAIL: %s\n", What.c_str()); }
}
static bool Has(const std::string& Hay, const std::string& Needle) { return Hay.find(Needle) != std::string::npos; }
static bool Near(float A, float B) { return std::fabs(A - B) < 1e-4f; }
static std::string ReadFile(const std::string& P) { std::ifstream F(P); std::stringstream S; S << F.rdbuf(); return S.str(); }

int main(int Argc, char** Argv)
{
	namespace D = LGCore::Death;
	const std::string Ue5 = Argc > 1 ? Argv[1] : ".";

	// --- the moment
	Check(Near(D::Dilation(0.f), D::SlowDilation) && Near(D::SlowDilation, 0.25f), "slow motion at a quarter speed on the blow");
	Check(Near(D::Dilation(D::SlowHold), D::SlowDilation), "held through the fall");
	Check(Near(D::Dilation(D::SlowEnd), 1.f) && Near(D::Dilation(5.f), 1.f), "full speed again by the end of the ease");
	Check(D::SlowHold >= 0.8f && D::SlowHold <= 1.2f, "about a second of slow motion");
	bool bMono = true;
	for (float T = 0.f, Pd = 0.f, Pp = 0.f, Ps = 0.f, Pv = 0.f; T < 4.f; T += 0.01f)
	{
		const float Dd = D::Dilation(T), Dp = D::PullBack(T), Ds = D::Desaturation(T), Dv = D::Vignette(T);
		if (T > 0.f && (Dd < Pd - 1e-5f || Dp < Pp - 1e-5f || Ds < Ps - 1e-5f || Dv < Pv - 1e-5f)) bMono = false;
		if (Dd < D::SlowDilation - 1e-5f || Dd > 1.f || Dp < 0.f || Dp > 1.f || Ds < 0.f || Ds > D::MaxDesaturation + 1e-5f || Dv < 0.f || Dv > 1.f) bMono = false;
		Pd = Dd; Pp = Dp; Ps = Ds; Pv = Dv;
	}
	Check(bMono, "every curve in range and never turning back");
	Check(Near(D::PullBack(0.f), 0.f) && Near(D::PullBack(D::ScreenAt), 1.f), "the lens fully back by the page");
	Check(Near(D::Desaturation(0.f), 0.f) && Near(D::Desaturation(D::ScreenAt), D::MaxDesaturation) && D::MaxDesaturation < 1.f, "the colour drained, not to grey");
	Check(Near(D::Vignette(0.f), 0.f) && Near(D::Vignette(D::ScreenAt), 1.f), "the vignette closed by the page");
	Check(D::ScreenAt >= 1.5f && D::ScreenAt <= 1.8f && D::ScreenAt >= D::SlowEnd, "the page as soon as the lens and the colour are done (1.0.50: 1.6 s)");
	Check(!D::ScreenDue(D::ScreenAt - 0.01f) && D::ScreenDue(D::ScreenAt), "ScreenDue at ScreenAt");
	Check(D::Crossed(-0.01f, 0.f, D::StingAt) && !D::Crossed(0.f, 0.1f, D::StingAt) && D::StingAt < 0.2f, "the sting with the blow, once");
	Check(D::UseScreen(false, false) && !D::UseScreen(true, false) && D::UseScreen(true, true) && D::UseScreen(false, true), "players get the page; bots keep the automatic respawn unless the E2E asks");
	Check(Near(D::AutoFadeOutAt, 1.3f) && Near(D::AutoRespawnAt, 2.6f) && Near(D::AutoEndAt, 3.9f), "the bots' respawn times are 1.0.34's");
	Check(D::RetryFadeIn > 0.2f && D::RetryFadeIn < 1.f, "a retry fades in quickly");

	// --- labels
	Check(D::Clean("They're drowning Pim at the stone: reach him \xC2\xB7 {left} s") == "They're drowning Pim at the stone: reach him", "a timer goes");
	Check(D::Clean("No bridge here: hook the far post and swing across \xC2\xB7 E") == "No bridge here: hook the far post and swing across", "a button mark goes");
	Check(D::Clean("Break the tithe lanterns and let the warmth go home ({n}/{total})") == "Break the tithe lanterns and let the warmth go home", "a counter goes");
	Check(D::Clean("When the chain in his chest glows blue, hook it (E)") == "When the chain in his chest glows blue, hook it", "a bracketed key goes");
	Check(D::Clean("The market square") == "The market square" && D::Clean("") == "", "plain lines kept");
	Check(D::ShortLabel("They're drowning Pim at the stone: reach him \xC2\xB7 {left} s") == "They're drowning Pim at the stone", "a label stops at the colon");
	Check(D::ShortLabel("Mardun, the Drowned King. When the chain in his chest glows blue, hook it \xC2\xB7 E") == "Mardun, the Drowned King", "a label stops at the full stop");
	{
		const std::string L = D::ShortLabel("A very long objective line that goes on and on without any stop at all in it whatsoever");
		Check(L.size() <= D::MaxLabel && Has(L, "...") && L.rfind("A very long", 0) == 0, "a long label is held to MaxLabel");
	}
	{
		const std::vector<D::Beat> B = { { "rim", "Descend the Rimegorge", true }, { "walk", "Walk on", false }, { "mardun_rise", "", true },
			{ "fight", "Mardun, the Drowned King. Fire only makes steam", false }, { "rim", "dup", true }, { "end", "", true } };
		const auto C = D::FromBeats(B);
		Check(C.size() == 3 && C[0].Id == "rim" && C[1].Id == "mardun_rise" && C[2].Id == "end", "only checkpoint beats, in order, once");
		Check(C.size() == 3 && C[1].Label == "Mardun, the Drowned King", "an empty checkpoint takes the next beat's line");
		Check(C.size() == 3 && C[2].Label == "End", "the last resort is the id in words");
	}
	{
		const auto One = D::ChapterOne();
		// (the mountain gate between the trial and Veyr, and the shrine after Veyr, last; a fall there or a later
		// replay may come back to them)
		Check(One.size() == 5 && One[0].Id == "arrival" && One[1].Id == "trial" && One[2].Id == "gate" && One[3].Id == "boss" && One[4].Id == "altar", "Chapter I: its saved stages, in order");
		Check(One.size() == 5 && One[2].Label == "The mountain gate" && One[4].Label == "The old shrine", "the gate's and the shrine's labels");
		{
			// a player who reached the shrine and fell there: the shrine is the current one, the rest on offer behind it
			const auto R = D::Reached(One, { "1|arrival", "1|trial", "1|gate", "1|boss", "1|altar" }, 1, "altar");
			Check(R.size() == 5 && R.back().Id == "altar", "reached the shrine: all five on offer, the shrine last");
			const auto Old = D::Reached(One, { "1|arrival", "1|trial", "1|boss" }, 1, "boss");
			Check(Old.size() == 3 && Old.back().Id == "boss", "a save from before 1.0.45 (at Veyr, no gate saved) offers what it did");
			const auto Off = D::Reached(One, { "1|arrival", "1|trial", "1|boss", "1|altar" }, 1, "altar");
			Check(Off.size() == 4 && Off[2].Id == "boss", "lg.GateHintEarly 0 (no gate saved): the gate is not offered");
			const auto AtGate = D::Reached(One, { "1|arrival", "1|trial", "1|gate" }, 1, "gate");
			Check(AtGate.size() == 3 && AtGate.back().Id == "gate", "fallen past the gate: the gate is the last on offer");
		}
		const std::string Gm = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGGameMode.cpp");
		for (const auto& C : One) Check(Has(Gm, "TEXT(\"" + C.Id + "\")"), "Chapter I's stage name is the game mode's: " + C.Id);
	}

	// --- reached
	{
		const std::vector<D::Checkpoint> Ord = { { "a", "A" }, { "b", "B" }, { "c", "C" }, { "d", "D" } };
		std::vector<std::string> Seen;
		D::NoteSeen(Seen, 2, "a");
		D::NoteSeen(Seen, 2, "a");
		D::NoteSeen(Seen, 3, "c");
		D::NoteSeen(Seen, 2, "zzz");
		D::NoteSeen(Seen, 2, "");
		Check(Seen.size() == 3 && Seen[0] == "2|a" && Seen[1] == "3|c", "seen once each, keyed by part");
		auto R = D::Reached(Ord, Seen, 2, "b");
		Check(R.size() == 2 && R[0].Id == "a" && R[1].Id == "b", "reached: seen in this part plus the current, in order");
		R = D::Reached(Ord, {}, 2, "c");
		Check(R.size() == 1 && R[0].Id == "c", "an old save (nothing seen) offers the current one only");
		R = D::Reached(Ord, { "2|d", "2|a" }, 2, "b");
		Check(R.size() == 3 && R[0].Id == "a" && R[1].Id == "b" && R[2].Id == "d", "a later checkpoint reached before a replay stays on offer, in chapter order");
		R = D::Reached(Ord, { "2|zzz" }, 2, "nope");
		Check(R.empty(), "ids the part does not have are dropped");
		std::vector<std::string> Many;
		for (int I = 0; I < 300; ++I) D::NoteSeen(Many, 5, "cp" + std::to_string(I));
		Check(Many.size() == D::MaxSeen && Many.back() == "5|cp299" && Many.front() == "5|cp44", "the list keeps the newest MaxSeen");
	}

	// --- the page
	{
		auto R = D::ScreenRows(1);
		Check(R.size() == 2 && R[0] == D::RowRetry && R[1] == D::RowTitle, "one checkpoint: Retry and Title, no chooser");
		R = D::ScreenRows(0);
		Check(R.size() == 2 && R[0] == D::RowRetry, "no checkpoint known: Retry first still");
		R = D::ScreenRows(3);
		Check(R.size() == 3 && R[0] == D::RowRetry && R[1] == D::RowChoose && R[2] == D::RowTitle, "two or more: Retry (the default), Choose, Title");
		Check(std::string(D::Title) == "YOU FELL", "the page's title");
		const std::vector<D::Checkpoint> Cps = { { "a", "Alpha" }, { "b", "Beta" } };
		// "Try again", and at Veyr that row alone for the first two defeats
		Check(std::string(D::RowRetry) == "Try again", "the first row says it in two words");
		R = D::ScreenRows(3, true);
		Check(R.size() == 1 && R[0] == D::RowRetry, "one row when asked for");
		Check(D::OnlyRetry(true, true, 0) && D::OnlyRetry(true, true, 1) && D::OnlyRetry(true, true, 2) && !D::OnlyRetry(true, true, 3), "at Veyr: one row until the second defeat, from the third the way out");
		Check(!D::OnlyRetry(false, true, 1) && !D::OnlyRetry(true, false, 1), "every other place, and Godslayer: all rows");
		Check(D::VeyrBody(1, true) == "Tap DODGE when it lights up." && D::VeyrBody(1, false).empty(), "phase 1: what to do, only where DODGE does light up (else the tip)");
		Check(Has(D::VeyrBody(2, true), "Try again and Veyr stays wounded") && D::VeyrBody(3, false) == D::VeyrBody(2, true), "phase 2 and 3: his wound stays");
		const auto C = D::ChooserRows(Cps, "b");
		Check(C.size() == 3 && C[0] == "Alpha" && Has(C[1], "Beta") && Has(C[1], "(last)") && C[2] == D::RowBack, "the chooser: labels, the last one marked, Back");
		Check(Has(D::ScreenBody(""), "kept") && D::ScreenBody("Dodge his slam").rfind("Dodge his slam", 0) == 0, "the page's body: the tip, then what is kept");
	}

	// --- 1.0.49: the first-launch Graphics page on small and large Android screens: one column, inside the screen, 46 dp rows
	for (const auto& S : { std::vector<float>{ 2400.f, 1080.f, 2.625f }, std::vector<float>{ 1600.f, 720.f, 2.f }, std::vector<float>{ 1920.f, 1080.f, 2.75f }, std::vector<float>{ 1280.f, 720.f, 2.f }, std::vector<float>{ 1728.f, 1080.f, 1.35f } })
	{
		namespace ML = LGCore::MenuLayout;
		const float W = S[0], H = S[1], U = S[2];
		const ML::FLayout L = D::PageLayout(4, 2, W, H, U, D::FSafe{ 24.f * U, 0.f, 0.f, 24.f * U }, D::SetupColDp);
		const std::string T = "Graphics page " + std::to_string(static_cast<int>(W)) + "x" + std::to_string(static_cast<int>(H));
		Check(L.Cols == 1 && L.RowH >= D::PageMinRowDp * U - 0.01f, "one column of 46 dp rows or taller: " + T);
		Check(L.Left >= -W * 0.5f + 24.f * U && L.ListRight() <= W * 0.5f - 12.f * U && std::fabs(L.Left + L.ListRight()) < 0.5f, "centred and on the screen: " + T);
		Check(L.TitleY >= -H * 0.5f && L.HintY + 2.f * L.HintPt * 4.f / 3.f <= H * 0.5f - 24.f * U + 0.01f, "title to note on the screen: " + T);
	}

	// --- big rows on a phone (2400 x 1080 at 2.6 px a dp, a Slate unit a pixel; and a small 1600 x 720 one)
	// (Slate units per dp: a unit a pixel, so the screen's density)
	for (const auto& S : { std::vector<float>{ 2400.f, 1080.f, 2.625f }, std::vector<float>{ 1600.f, 720.f, 2.f }, std::vector<float>{ 1920.f, 1080.f, 2.75f } })
	{
		const float W = S[0], H = S[1], Upd = S[2];
		for (int N : { 1, 2, 3, 4, 6, 8, 11 })
		{
			LGCore::MenuLayout::FLayout L = LGCore::MenuLayout::Compute(N, W, H, Upd, false, false);
			D::BigLayout(L, N, W, H);
			const std::string Tag = std::to_string(static_cast<int>(W)) + "x" + std::to_string(static_cast<int>(H)) + " n" + std::to_string(N);
			Check(N > 4 || L.Cols == 1, "the page and a short chooser in one column: " + Tag);
			Check(L.RowH >= (L.Cols == 1 ? LGCore::MenuLayout::RowDp : LGCore::MenuLayout::MinRowDp) * Upd - 0.01f, "rows at least 48 dp (40 in two columns): " + Tag);
			if (N <= 3) Check(Near(L.RowH, D::BigRowDp * Upd), "the page's three rows at 64 dp: " + Tag);
			Check(L.Top >= L.TitleY + D::BigTitleGapDp * Upd - 0.01f, "rows under the title: " + Tag);
			bool bAbove = true;
			for (int I = 0; I < N; ++I) bAbove = bAbove && L.RowY(I) + L.RowH <= L.HintY + 0.01f;
			Check(bAbove, "rows above the hint: " + Tag);
			Check(L.RowX(N - 1) + L.ColW <= W * 0.5f, "the columns on screen: " + Tag);
			Check(L.RowPt > LGCore::MenuLayout::FontFor(LGCore::MenuLayout::TextSp, Upd) && L.TitlePt > L.RowPt, "bigger text and title: " + Tag);
			Check(L.Hit(L.RowX(N - 1) + 5.f, L.RowY(N - 1) + L.RowH * 0.5f, N) == N - 1, "a tap on the last row hits it: " + Tag);
			Check(L.Hit(L.RowX(0) + 5.f, L.RowY(0) + L.RowH * 0.5f, N) == 0, "a tap on the first row hits it: " + Tag);
		}
	}

	// --- 1.0.49 an iPhone 16 (2556x1179, landscape): YOU FELL and its chooser centred, inside the safe area
	{
		namespace ML = LGCore::MenuLayout;
		const float Scale = 0.666f + (786.f - 720.f) / 360.f * (1.f - 0.666f);           // Slate's ShortestSide curve at 786 px (2x backbuffer)
		const float W = 1704.f / Scale, H = 786.f / Scale, Pt = 2.f / Scale;              // 2343 x 1081 units, 2.75 units an iOS point
		const float U = ML::UnitsPerDpFor(H, ML::ShortDpFromInches(1179.f / 460.f));      // 410 dp across: 2.636 units a dp
		const D::FSafe Safe{ 59.f * Pt, 0.f, 59.f * Pt, 21.f * Pt };                        // the island either side, the home bar
		for (int N : { 1, 2, 3, 4, 6, 8, 11 })
		{
			const int Body = N <= 3 ? 2 : 1;
			const ML::FLayout L = D::PageLayout(N, Body, W, H, U, Safe);
			const std::string T = "iPhone 16 n" + std::to_string(N);
			const float BodyBottom = L.HintY + Body * L.HintPt * 4.f / 3.f;
			Check(L.RowH >= 44.f * Pt - 0.01f, "every row a 44 pt touch target: " + T);
			Check(std::fabs(L.Left + L.ListRight()) < 0.5f, "the list centred on the screen: " + T);
			Check(L.Left >= -W * 0.5f + Safe.L && L.ListRight() <= W * 0.5f - Safe.R, "the list clear of the island on both sides: " + T);
			Check(L.TitleY >= -H * 0.5f + Safe.T && BodyBottom <= H * 0.5f - Safe.B + 0.01f, "title to note inside the safe area: " + T);
			Check(L.Top >= L.TitleY + L.TitlePt * 4.f / 3.f + 15.f * U, "the rows under the title: " + T);
			Check(L.HintY >= L.Top + L.PerCol * L.RowH + 11.f * U, "the note under the last row: " + T);
			Check(L.RowH - L.BandH >= 7.9f * U, "a gap between two rows' bands: " + T);
			Check(L.TitlePt > L.RowPt && L.RowPt > L.HintPt, "three sizes, title > rows > note: " + T);
			Check(L.Hit(L.RowX(N - 1) + L.ColW - 2.f, L.RowY(N - 1) + L.RowH * 0.5f, N) == N - 1 && L.Hit(L.RowX(0) + 2.f, L.RowY(0) + 2.f, N) == 0, "taps at a row's ends hit it: " + T);
			if (N <= 3) Check(L.Cols == 1 && Near(L.RowH, D::PageRowDp * U), "the page's rows: one column, 56 dp: " + T);
		}
		// the first-launch Graphics page (four presets, two lines of note) in the same column, wider; also before iOS has said
		// the island's size (no insets), when its rows must already be clear of it
		for (const D::FSafe& Sf : { Safe, D::FSafe() })
		{
			const ML::FLayout L = D::PageLayout(4, 2, W, H, U, Sf, D::SetupColDp);
			const std::string T = std::string("iPhone 16 Graphics page, ") + (Sf.L > 0.f ? "insets said" : "insets not said yet");
			Check(L.Cols == 1 && L.RowH >= 44.f * Pt - 0.01f, "four rows in one column, each a 44 pt target: " + T);
			Check(std::fabs(L.Left + L.ListRight()) < 0.5f && L.Left >= -W * 0.5f + Safe.L && L.ListRight() <= W * 0.5f - Safe.R, "centred, clear of the island on both sides: " + T);
			Check(L.TitleY >= -H * 0.5f && L.HintY + 2.f * L.HintPt * 4.f / 3.f <= H * 0.5f - Sf.B + 0.01f, "title to note on the screen: " + T);
			Check(L.ColW > D::PageLayout(4, 2, W, H, U, Sf).ColW, "wider than the YOU FELL column: " + T);
			const int Row = D::SharedRowPt(L.RowPt, ML::FontFor(D::PageMinTextSp, U), ML::EstTextWidth(60, L.RowPt), L.ColW - 2.f * ML::RowInsetDp * U);
			Check(Row >= ML::FontFor(16.f, U) && ML::EstTextWidth(60, Row) <= L.ColW - 2.f * ML::RowInsetDp * U, "its longest row (60 chars) fits at 16 sp or more (" + std::to_string(Row) + " pt): " + T);
		}
		// the expected numbers on this phone (so a change to the scale route shows here)
		const ML::FLayout P = D::PageLayout(3, 2, W, H, U, Safe);
		Check(std::fabs(U - 2.636f) < 0.01f && std::fabs(P.RowH - 147.6f) < 0.5f && std::fabs(P.ColW - 1212.4f) < 1.f && P.TitlePt == 55 && P.RowPt == 40 && P.HintPt == 30, "iPhone 16 YOU FELL: 147.6 u rows (53.7 pt), 1212 u column, 55/40/30 pt");
		const ML::FLayout C = D::PageLayout(11, 1, W, H, U, Safe);
		Check(C.Cols == 2 && std::fabs(C.RowH - 127.0f) < 0.5f && std::fabs(C.ColW - 935.5f) < 1.f, "the Thornwarden chooser (10 + Back): two 935 u columns of 127 u rows (46.2 pt)");
		const int Shared = D::SharedRowPt(C.RowPt, ML::FontFor(D::PageMinTextSp, U), ML::EstTextWidth(44, C.RowPt), C.ColW - 2.f * ML::RowInsetDp * U);
		Check(Shared >= ML::FontFor(D::PageMinTextSp, U) && ML::EstTextWidth(44, Shared) <= C.ColW - 2.f * ML::RowInsetDp * U, "its widest label (44 chars) fits at one shared size (" + std::to_string(Shared) + " pt)");
		Check(D::ScreenBody("Bosses glow before their big blows: roll then").find("\n\n") == std::string::npos && D::ChooserBody().find('\n') == std::string::npos, "the notes: two lines on the page, one in the chooser");
	}

	// --- 1.0.36 r49: tablets and other shapes, the scale from the panel's size in inches (LGCore::MenuLayout::ShortDpFromInches).
	// Slate lays every screen out about 1080 units across its short side; a 10.95" tablet (2560x1600, 16:10) drew the
	// title page about 3x too large with the old pixel route (its 560 px render surface) and its rows over each other.
	{
		namespace ML = LGCore::MenuLayout;
		struct FShape { const char* Name; float Aspect; float ShortInches; };
		const FShape Shapes[] = { { "Lenovo tablet 2560x1600 10.95in", 1.6f, 5.818f }, { "8in tablet 1920x1200", 1.6f, 4.24f }, { "4:3 Android tablet 10in", 4.f / 3.f, 6.0f },
			{ "20:9 phone 6.7in", 20.f / 9.f, 2.78f }, { "16:9 phone 5.5in", 16.f / 9.f, 2.7f }, { "21:9 phone 6.5in", 21.f / 9.f, 2.6f }, { "small 18:9 phone 5in", 2.f, 2.2f } };
		for (const FShape& Sh : Shapes)
		{
			const float H = 1080.f, W = H * Sh.Aspect;
			const float Dp = ML::ShortDpFromInches(Sh.ShortInches);
			const float Upd = ML::UnitsPerDpFor(H, Dp);
			const std::string Tag = Sh.Name;
			Check(Upd > 0.5f && Upd < 4.5f, "a sane scale (" + std::to_string(Upd) + " units a dp): " + Tag);
			for (int N : { 5, 7, 9, 12 })
			{
				const ML::FLayout L = ML::Compute(N, W, H, Upd, false, true);
				const std::string T = Tag + " n" + std::to_string(N);
				// (the title page: one column of 48 dp rows that all fit, the title under 9% of the height, a row's text under 5.5%)
				if (N <= 9 && Sh.ShortInches > 4.f) Check(L.Cols == 1, "a tablet's title page in one column: " + T);
				bool bFit = true, bApart = true;
				for (int I = 0; I < N; ++I)
				{
					bFit = bFit && L.RowY(I) + L.RowH <= L.HintY + 0.01f && L.RowX(I) + L.ColW <= W * 0.5f + 0.01f;
					for (int J = I + 1; J < N; ++J)
						bApart = bApart && (L.RowX(I) + L.ColW <= L.RowX(J) + 0.01f || L.RowX(J) + L.ColW <= L.RowX(I) + 0.01f || L.RowY(I) + L.RowH <= L.RowY(J) + 0.01f || L.RowY(J) + L.RowH <= L.RowY(I) + 0.01f);
				}
				Check(bFit, "every row on screen, above the hint: " + T);
				Check(bApart, "no two rows overlap: " + T);
				Check(L.TitlePt * 4.f / 3.f <= H * 0.09f, "the title under 9% of the screen's height (" + std::to_string(L.TitlePt) + " pt): " + T);
				Check(L.RowPt * 4.f / 3.f <= H * 0.055f, "a row's text under 5.5% of the height (" + std::to_string(L.RowPt) + " pt): " + T);
				Check(L.RowH >= ML::MinRowDp * Upd - 0.01f, "rows still 40 dp or more: " + T);
			}
		}
		// the route r48 took on the tablet: 275 dpi over its 560 px render surface, 1080 units: about 3.3 units a dp
		const float Old = 275.f / 160.f * 1080.f / 560.f, New = ML::UnitsPerDpFor(1080.f, ML::ShortDpFromInches(5.818f));
		Check(Old > 2.5f * New, "the old pixel route was at least 2.5x too large on the tablet (" + std::to_string(Old) + " vs " + std::to_string(New) + ")");
		Check(ML::ShortDpFromInches(0.f) == 0.f && ML::UnitsPerDpFor(1080.f, 0.f) == 0.f, "an unknown size falls back (0)");
	}

	// --- the pause menu on an iPhone 16 in landscape. 2556x1179 at 460 ppi; IOS_Epic draws at content scale 2 (1704x786 px); Slate's ShortestSide curve at 786 is 0.7272 (2343 x 1081 units). iOS keeps 59 pt each side for the island and corners and 21 pt for the home bar.
	{
		namespace ML = LGCore::MenuLayout;
		const float Scale = 0.666f + (786.f - 720.f) / 360.f * 0.334f;
		const float W = 1704.f / Scale, H = 786.f / Scale;
		const float Upd = ML::UnitsPerDpFor(H, ML::ShortDpFromInches(1179.f / 460.f));
		ML::FInsets Safe;
		Safe.L = Safe.R = 59.f * 2.f / Scale; // 162.3 units
		Safe.B = 21.f * 2.f / Scale;          // 57.8 units
		const int N = 7; // Resume, Controls, Move List, Upgrades, Difficulty, Settings, Quit to Main Menu
		const float LeftEdge = -W * 0.5f + Safe.L, RightEdge = W * 0.5f - Safe.R, BottomEdge = H * 0.5f - Safe.B;
		const ML::FLayout Old = ML::Compute(N, W, H, Upd, false, false);
		Check(Old.Left < LeftEdge && std::fabs(Old.Left - (-W * 0.5f + 24.f * Upd)) < 0.5f, "no insets: the old 24 dp left (unchanged off iOS)");
		const ML::FLayout L = ML::Compute(N, W, H, Upd, false, false, Safe);
		Check(L.Cols == 2 && L.PerCol == 4 && L.RowH >= ML::RowDp * Upd - 0.01f, "pause: two columns of 48 dp rows on an iPhone 16");
		bool bInside = true;
		for (int I = 0; I < N; ++I)
			bInside = bInside && L.RowX(I) >= LeftEdge + ML::MarginDp * Upd - 0.5f && L.RowX(I) + L.ColW <= RightEdge + 0.01f;
		Check(bInside, "every pause row (band and text) right of the island and left of the right inset");
		Check(L.Left >= LeftEdge, "the selection bar not under the island (" + std::to_string(L.Left - LeftEdge) + " units clear)");
		Check(L.HintY + L.HintPt * 4.f / 3.f <= BottomEdge + 0.01f, "the footer hint above the home bar");
		Check(L.Right - L.Left > 0.f && L.Right <= RightEdge, "the hint's wrap width inside the safe area");
		Check(L.Hit(L.RowX(2) + 5.f, L.RowY(2) + L.RowH * 0.5f, N) == 2 && L.Hit(L.RowX(3) + 5.f, L.RowY(3) + L.RowH * 0.5f, N) == 3, "Move List and Upgrades still hit where drawn");
		Check(L.Hit(-W * 0.5f + 40.f, L.RowY(2) + L.RowH * 0.5f, N) == -1, "a tap under the island picks nothing (it goes back)");
		// the YOU FELL and Graphics pages keep the inset too
		ML::FLayout Big = ML::Compute(3, W, H, Upd, false, false, Safe);
		LGCore::Death::BigLayout(Big, 3, W, H);
		Check(Big.Left >= LeftEdge && Big.RowX(2) + Big.ColW <= RightEdge + 0.01f, "the big rows inside the safe area too");
		// the pause and settings pages cap them as PageLayout does
		{
			ML::FInsets Huge;
			Huge.L = Huge.R = 600.f; Huge.T = Huge.B = 300.f;
			const ML::FLayout A = ML::Compute(N, W, H, Upd, false, false, Huge);
			Check(A.Left <= -W * 0.5f + (ML::MaxSafeSideDp + ML::MarginDp) * Upd + 0.5f && A.Right >= W * 0.5f - (ML::MaxSafeSideDp + ML::MarginDp) * Upd - 0.5f, "a native-pixel side inset is capped at 80 dp");
			Check(A.TitleY <= -H * 0.5f + ML::MaxSafeEdgeDp * Upd + 0.5f && A.RowH >= ML::MinRowDp * Upd - 0.01f && A.ColW > 100.f * Upd, "a native-pixel top or bottom inset is capped at 32 dp; the rows keep their size");
			Check(ML::MaxSafeSideDp * Upd >= Safe.L, "the iPhone 16's island (162.3 units) is under the cap");
			const std::string Touch = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGTouch.cpp");
			// the touch HUD's insets (ULGTouchWidget::SafeArea): capped in dp too (the units-only clamp of 240 let an
			// Android's native-pixel insets push the controls 240 units in)
			Check(std::fabs(ML::HudSideInset(Safe.L, Upd) - Safe.L) < 1e-3f && std::fabs(ML::HudEdgeInset(Safe.B, Upd) - Safe.B) < 1e-3f, "the touch HUD keeps the iPhone 16's island (162.3 units) and home bar (57.8) whole");
			{
				// an Android phone (Pixel class: 2400 x 1080 at 416 ppi, 415 dp across) drawn at 0.7 (756 px short, Slate scale
				// 0.699, 1081 units): a 136 px punch-hole reported in native pixels against the 0.7 surface reads 194 units, a
				// side inset that adds the gesture area (400 native px) 572
				const float AScale = 0.666f + (756.f - 720.f) / 360.f * 0.334f;
				const float AH = 756.f / AScale;
				const float AUpd = ML::UnitsPerDpFor(AH, ML::ShortDpFromInches(1080.f / 416.f));
				const float Hole = ML::HudSideInset(136.f / AScale, AUpd), Wide = ML::HudSideInset(400.f / AScale, AUpd), Low = ML::HudEdgeInset(300.f / AScale, AUpd);
				Check(Wide <= ML::MaxSafeSideDp * AUpd + 1e-3f && Wide < 240.f - 20.f, "an Android native-pixel side inset stops at 80 dp (" + std::to_string(Wide) + " units, " + std::to_string(Wide / AUpd) + " dp), not 240 units");
				Check(Low <= ML::MaxSafeEdgeDp * AUpd + 1e-3f && Low < 120.f, "and its bottom at 32 dp (" + std::to_string(Low) + " units)");
				Check(Hole > 0.f && Hole <= ML::MaxSafeSideDp * AUpd + 1e-3f, "a punch-hole inset under the cap is kept");
				// the controls' left column on that phone stays within 80 dp of the edge: the stick's zone is not pushed off its thumb
				Check(Wide / AUpd <= ML::MaxSafeSideDp + 1e-3f, "the HUD moves in at most 80 dp on Android");
			}
			Check(ML::HudSideInset(600.f, 0.f) == ML::HudSideMaxUnits && ML::HudEdgeInset(600.f, 0.f) == ML::HudEdgeMaxUnits && ML::HudSideInset(-5.f, 2.f) == 0.f, "with no dp known (the Mac) the old 240 / 120 units caps; never negative");
			Check(Has(Touch, "Left = LGCore::MenuLayout::HudSideInset(static_cast<float>(M.TitleSafePaddingSize.X) / Scale, Upd);") && Has(Touch, "Right = LGCore::MenuLayout::HudSideInset(static_cast<float>(M.TitleSafePaddingSize.Z) / Scale, Upd);")
				&& Has(Touch, "Bottom = LGCore::MenuLayout::HudEdgeInset(static_cast<float>(M.TitleSafePaddingSize.W) / Scale, Upd);") && Has(Touch, "LGCore::MenuLayout::UnitsPerDpFor(static_cast<float>(FMath::Min(Size.X, Size.Y)), ScreenHeightDp())")
				&& !Has(Touch, "/ Scale, 0.f, 240.f)") && !Has(Touch, "/ Scale, 0.f, 160.f)"), "ULGTouchWidget::SafeArea caps its insets in dp");
		}
		// the wiring: the menu feeds the safe area to the layout
		const std::string Menu = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGMenu.cpp");
		Check(Has(Menu, "SafeInsets(this, LayoutScale)") && Has(Menu, "Page == ELGMenuPage::Main, Safe)"), "LGMenu.cpp passes the safe area to MenuLayout::Compute");
		Check(ML::OneLinePt(20, 10, 1000.f) == 20 && ML::OneLinePt(20, 0, 10.f) == 20 && ML::OneLinePt(20, 1000, 10.f) == 8, "a line that fits keeps its size");
	}

	// --- the names of the checkpoints
	{
		Check(Has(ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGChapter.cpp"), "B->TryGetStringField(TEXT(\"name\"), Name)) D.Name"), "the game reads the names");
	}

	// --- 1.0.49 (found the bot sent back to the lantern line's raiders before every try at Mardun): a death in
	// the Mardun fight comes back at his arena, the rise beat's retry spot, not at lantern_line; and the rise film is not
	// played again on the retry (the director skips a scene seen before the respawn). Checked in play: a defeat
	// forced 15 s into "mardun" came back at mardun_rise, "LS_C2_Mardun seen already, skipped on the retry", fighting again
	// 3.1 s after the defeat
	{
		const std::string Src = Ue5 + "/LastGod/Source/LastGod/";
		const std::string Ch = ReadFile(Src + "Private/LGChapter.cpp"), Guard = ReadFile(Src + "Private/LGCameraGuard.cpp");
		Check(Has(Ch, "return Num2(B, TEXT(\"checkpoint\"), X, Z, &Yaw) || (LGUE3::On() && Num2(B, TEXT(\"retry\"), X, Z, &Yaw));") && Has(Guard, "CVarUE3(TEXT(\"lg.UE3\"), 1,"),
			"a boss beat's \"retry\" is a checkpoint for the director (lg.UE3, on by default)");
		Check(Has(Ch, "StartBeat(CheckpointBeat, true);") && Has(Ch, "if (LGUE3::On() && Seen && *Seen < Respawns)") && Has(Ch, "EndSequence(true);"),
			"the respawn starts the checkpoint beat again and skips its scene if it was seen before the death");
		// and so does a run that starts at "mardun" itself, as every gate fight does (?devCheckpoint=mardun).
		const size_t StartAt = Ch.find("a start beat without a checkpoint of its own puts Arin at the last");
		const std::string StartCode = StartAt == std::string::npos ? std::string() : Ch.substr(StartAt, 3200);
		Check(Has(StartCode, "CheckpointBeat = I;") && Has(StartCode, "CheckpointAt = Js(X, Z);") && Has(StartCode, "CheckpointYaw = static_cast<float>(Yaw);"),
			"a start at a beat with no checkpoint makes the last one before it the checkpoint a defeat returns to");
		Check(Has(StartCode, "for (int32 Between = I; Between < Start; ++Between)") && Has(StartCode, "TryGetStringField(TEXT(\"arena\"), SkippedArena)) MakeArena(SkippedArena);"),
			"and builds the arenas of the beats from that checkpoint to the start");
		Check(Has(StartCode, "StartBeat(Start, Start > 0);") && StartCode.find("CheckpointBeat = I;") < StartCode.find("StartBeat(Start, Start > 0);"), "before the start beat runs");
	}

	// --- the Unreal side
	{
		const std::string Src = Ue5 + "/LastGod/Source/LastGod/";
		const std::string Gm = ReadFile(Src + "Private/LGGameMode.cpp"), Menu = ReadFile(Src + "Private/LGMenu.cpp"), MenuH = ReadFile(Src + "Public/LGMenu.h");
		const std::string Save = ReadFile(Src + "Private/LGSave.cpp"), E2E = ReadFile(Src + "Private/LGDeathE2E.cpp"), Hud = ReadFile(Src + "Private/LGHUD.cpp");
		Check(Has(Gm, "UseScreen(IsAutomated() || ULGTutorialSubsystem::IsAutomatedRun(), bQAScreen)"), "bots (game-mode bots and command-line runs) keep the automatic respawn");
		Check(Has(Gm, "if (bDeathScreen) { TickDeathMoment(); return; }") && Has(Gm, "if (DefeatTimer > 2.6f && !bRespawned)"), "the automatic path is left as it was");
		{
			const size_t Q = Gm.find("TEXT(\"devDeathE2E=\")");
			const size_t If = Gm.rfind("#if !UE_BUILD_SHIPPING", Q), End = Gm.rfind("#endif", Q);
			Check(Q != std::string::npos && If != std::string::npos && (End == std::string::npos || End < If), "the E2E's flag is read only outside Shipping");
		}
		Check(E2E.find("#if !UE_BUILD_SHIPPING") < E2E.find("FParse::Value(LGLaunch::Line(), TEXT(\"devDeathE2E=\")"), "the E2E driver is compiled out of Shipping");
		Check(Has(Save, "FParse::Value(C, TEXT(\"devDeathE2E=\"), Dir)"), "the E2E plays in the bots' save slot (Part1.sav untouched)");
		Check(Has(Save, "NoteCheckpointSeen(Chapter, Where);"), "every checkpoint written is marked reached");
		Check(Has(MenuH, "Shop, Fallen, FallenCheckpoints"), "the pages appended to the menu's list (1.0.35 Graphics pages after them)");
		Check(Has(Menu, "if (Page == ELGMenuPage::Fallen) return;"), "Back does nothing on the page");
		Check(Has(Menu, "LGCore::Death::ScreenRows(") && Has(Menu, "LGCore::Death::ChooserRows("), "the page's rows come from the core");
		// a tap beside the rows is the next try, on this page alone and before the way back
		{
			const size_t Tap = Menu.find("void ULGMenuWidget::TouchTap("), Beside = Menu.find("if (Hit < 0 && Page == ELGMenuPage::Fallen) Hit = ", Tap), BackAt = Menu.find("if (Hit < 0) { Back(); return; }", Tap);
			Check(Tap != std::string::npos && Beside != std::string::npos && BackAt != std::string::npos && Beside < BackAt, "a tap beside the rows picks Try again");
			Check(Has(Menu, "LGCore::Death::OnlyRetry(AtVeyr(this), ALGEnemy::VeyrFair(this), LGHelp::Defeats(this))"), "one row by the common count of defeats");
		}
		Check(Has(Menu, "M->FallenRetry()") && Has(Menu, "M->FallenAt(Id)") && Has(Menu, "M->FallenTitle()"), "every row does its job");
		Check(Has(Gm, "Saves->OpenChapter(this, Chapter, Id)"), "an earlier checkpoint opens the chapter as Continue does");
		Check(Has(Gm, "Rig->SetDeath(0.f, 0.f, 0.f)"), "the look is put back when the moment ends");
		Check(Has(Hud, "Menus->GetPage() == ELGMenuPage::Fallen"), "the HUD's death tip gives way to the page");
	}

	std::printf("death: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
