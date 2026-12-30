// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the burned stone's page (LGCore/LGStonePage.h): on every kind of screen a finger's row is about 40 points high, the rows, the line under
// them and the moves at the right stand clear of each other inside the panel, the panel clear of a toast, the pause button and the bars;
// with keys, mouse or pad the page is as it was; drawing and taps read one set of numbers. Run by Tests/run-tests.sh: stone-page-tests <tree>.
#include "LGCore/LGControls.h"
#include "LGCore/LGMenuLayout.h"
#include "LGCore/LGPhone.h"
#include "LGCore/LGStonePage.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

static int GChecks = 0, GFailed = 0;
static void Check(bool bOk, const std::string& What)
{
	++GChecks;
	if (!bOk) { ++GFailed; std::printf("FAIL: %s\n", What.c_str()); }
}
static bool Has(const std::string& Hay, const std::string& Needle) { return Hay.find(Needle) != std::string::npos; }
static std::string ReadFile(const std::string& P) { std::ifstream F(P); std::stringstream S; S << F.rdbuf(); return S.str(); }
static std::string Num(float X) { char B[32]; std::snprintf(B, sizeof(B), "%.1f", static_cast<double>(X)); return B; }

int main(int Argc, char** Argv)
{
	const std::string Tree = Argc > 1 ? Argv[1] : "..";
	namespace SP = LGCore::StonePage;
	constexpr int Rows = 5; // (ULGProgressSubsystem::Upgrades)
	// the screen in UI units (the short side is 1080 on all of them), its short side in inches (what the game knows: ULGTouchWidget::ScreenHeightDp)
	// and in the device's own points / dp (what a thumb's 40 are counted in)
	struct FScreen { const char* Name; float W, H, Inches, Points; };
	const FScreen Screens[] = {
		{ "iPhone SE", 1921.f, 1080.f, 2.30f, 375.f }, { "iPhone 13 mini", 2338.f, 1080.f, 2.27f, 375.f }, { "iPhone 16", 2341.f, 1080.f, 2.56f, 393.f }, { "iPhone 16 Pro Max", 2347.f, 1080.f, 2.87f, 440.f },
		{ "Android 16:9", 1920.f, 1080.f, 2.69f, 360.f }, { "Android 20:9, 360 dp", 2400.f, 1080.f, 2.67f, 360.f }, { "Android 20:9, 411 dp", 2400.f, 1080.f, 2.52f, 411.f }, { "Android 21:9", 2520.f, 1080.f, 2.41f, 411.f },
		{ "unfolded phone", 1297.f, 1080.f, 4.85f, 690.f }, { "iPad mini", 1645.f, 1080.f, 4.56f, 744.f }, { "iPad 4:3", 1440.f, 1080.f, 5.82f, 768.f }, { "iPad Pro 13", 1440.f, 1080.f, 7.82f, 1032.f },
		{ "a phone that does not say its size", 2400.f, 1080.f, 0.f, 393.f } };
	Check(SP::ThumbDp == LGCore::Controls::MinTargetDp, "a row asks for what every button of the game has at least");
	const float RowText = 17.f * 4.f / 3.f * 1.172f, LineText = 16.f * 4.f / 3.f * 1.172f; // (Roboto Bold at the page's sizes on touch)
	for (const FScreen& S : Screens)
	{
		const std::string N = S.Name;
		const float U = LGCore::MenuLayout::UnitsPerDpFor(S.H, LGCore::MenuLayout::ShortDpFromInches(S.Inches));
		const SP::FLayout L = SP::Of(Rows, true, S.H, U);
		const float Points = L.Pitch * S.Points / S.H;
		Check(Points >= 38.f && Points <= 50.f, N + ": a row is as high as a thumb needs (" + Num(Points) + " points)");
		// every row answers over its whole height, and next to it the next one: no gap, no overlap
		bool bHits = true;
		for (int I = 0; I < Rows; ++I)
			for (const float Off : { -0.48f, -0.3f, 0.f, 0.3f, 0.48f })
				bHits = bHits && L.RowAt(-380.f, L.RowMid(I) + Off * L.Pitch) == I && L.RowAt(SP::TextX, L.RowMid(I) + Off * L.Pitch) == I;
		Check(bHits, N + ": a finger up to half a row off the words still has the row it is on");
		Check(L.RowAt(-380.f, L.RowsY - 1.f) == -1 && L.RowAt(-380.f, L.RowsY + Rows * L.Pitch + 1.f) == -1 && L.RowAt(SP::MovesX, L.RowMid(1)) == -1, N + ": above and under the rows and on the moves no row answers");
		// one thing under the other, all of it in the panel
		const float RowsEnd = L.RowMid(Rows - 1) + 0.5f * RowText, MovesEnd = L.MovesY + SP::MovesH;
		Check(L.RowMid(0) - 0.5f * RowText > L.TitleY + 22.f * 4.f / 3.f * 1.172f, N + ": the first row is clear of the page's title");
		Check(L.LineY > L.RowsY + Rows * L.Pitch && L.LineY > RowsEnd + 8.f, N + ": the line stands under the last row and is no part of it");
		Check(L.LineY > MovesEnd, N + ": the line, as wide as both columns, stands under the moves");
		Check(L.Foot >= L.LineY + 2.f * LineText && L.Foot >= MovesEnd && L.Top <= L.TitleY, N + ": the panel holds all of it");
		Check(L.LineWrap >= 800.f && SP::TextX + L.LineWrap <= SP::HalfW, N + ": the hint is one line and ends inside the panel");
		// what else is on the screen while the page is open
		const float Top = S.H * 0.5f + L.Top, Foot = S.H * 0.5f + L.Foot;
		Check(Top >= LGCore::ToastY(true, 0, 0.f) + 24.f * 4.f / 3.f * 1.172f + LGCore::PlateMarginY, N + ": what was just bought is told above the panel (its top at " + Num(Top) + ")");
		Check(S.H - Foot >= 104.f + 0.5f * LineText + LGCore::PlateMarginY, N + ": the bars and the powers' line at the foot stay clear (" + Num(S.H - Foot) + " under it)");
		const float Side = S.W * 0.5f - SP::HalfW;
		Check(Side > 0.f && (S.W - Side < S.W - 96.f || Top > 96.f), N + ": the pause button (64 from the corner, 64 wide) is off the panel");
		Check(L.Inside(0.f, L.Top + 1.f) && L.Inside(SP::HalfW, L.Foot - 1.f) && !L.Inside(0.f, L.Top - 1.f) && !L.Inside(0.f, L.Foot + 1.f) && !L.Inside(SP::HalfW + 1.f, 0.f), N + ": a tap beside the panel as drawn leaves, one on it does not");
		Check(S.H * 0.92f - S.H * 0.5f > L.Foot, N + ": and there is room under it for that tap");
	}
	{
		// more rows than the page has today: they come closer, nothing leaves the panel or meets the line
		const SP::FLayout L = SP::Of(8, true, 1080.f, 2.75f);
		Check(L.Pitch >= SP::KeysPitch && L.Pitch < 110.f && L.LineY > L.RowsY + 8.f * L.Pitch && L.Foot <= 540.f - SP::Bars + 0.5f && L.Top >= SP::OneToast - 540.f - 0.5f, "three more upgrades: the rows share the room there is");
		const SP::FLayout Early = SP::Of(Rows, true, 0.f, 0.f), Usual = SP::Of(Rows, true, 1080.f, 0.f);
		Check(std::fabs(Early.Pitch - Usual.Pitch) < 0.01f && std::fabs(Early.Top - Usual.Top) < 0.01f, "before the screen's size is known the usual one is taken");
	}
	// keys, mouse, pad: number for number the page of 1.0.49
	{
		const SP::FLayout L = SP::Of(Rows, false, 1080.f, 2.75f);
		bool bSame = true;
		for (float Y = -300.f; Y <= 300.f; Y += 0.5f)
			for (const float X : { -506.f, -505.f, -200.f, -20.f, -19.f })
			{
				const int Old = X < -505.f || X > -20.f ? -1 : static_cast<int>(std::floor((Y + 150.f + 4.f) / 30.f));
				bSame = bSame && L.RowAt(X, Y) == (Old >= 0 && Old < Rows ? Old : -1);
			}
		Check(bSame && std::fabs(L.RowMid(0) + 139.f) < 0.01f && L.Pitch == 30.f, "without a touch screen the rows stand and answer as they did");
		Check(L.Top == -235.f && L.Foot == 235.f && L.TitleY == -205.f && L.MovesY == -170.f && L.LineY == 40.f && L.LineWrap == 440.f, "and the panel, the titles, the moves and the line are where they were");
	}
	// --- the wiring: one table for the drawing and for the taps
	const std::string Hud = ReadFile(Tree + "/LastGod/Source/LastGod/Private/LGHUD.cpp"), Head = ReadFile(Tree + "/LastGod/Source/LastGod/Public/LGHUD.h"), Touch = ReadFile(Tree + "/LastGod/Source/LastGod/Private/LGTouch.cpp");
	const std::string Play = ReadFile(Tree + "/LastGod/Source/LastGod/Private/LGGameplay.cpp");
	Check(Has(Hud, "MenuAt = SP::Of(MenuRows.Num(), bTouch, ") && Has(Hud, "Put(MenuRows[I], SP::TextX, MenuAt.RowMid(I));") && Has(Hud, "Put(MenuPanel, 0.f, (MenuAt.Top + MenuAt.Foot) * 0.5f, SP::HalfW * 2.f, MenuAt.Foot - MenuAt.Top);") && Has(Hud, "Put(MenuLine, SP::TextX, MenuAt.LineY);"), "the page is drawn from the table");
	Check(Has(Head, "return MenuAt.RowAt(") && Has(Head, "return MenuAt.Inside(") && Has(Head, "MenuAt.RowMid(Row)"), "and so are the finger's row, the panel a tap leaves and the touch bot's finger");
	Check(!Has(Hud, "I * 30.f") && !Has(Hud, "/ 30.f") && !Has(Head, "Row * 30.f"), "no second copy of the rows' distance");
	const size_t Tick = Hud.find("void ULGHudWidget::TickMenu()"), Place = Hud.find("\n\tPlaceMenu();", Tick);
	Check(Tick != std::string::npos && Place != std::string::npos && Place < Hud.find("MenuTitle->SetText(", Tick), "it is placed as the page opens and on every frame of it (a turned or unfolded screen)");
	Check(Has(Touch, "const int32 Row = HW->MenuRowAt(Offset);") && Has(Touch, "else if (!HW->IsInMenuPanel(Offset)) Hud->CloseMenu();"), "the taps ask the page");
	Check(!Has(Hud, "buy it above") && Has(Hud, "(locked: buy it at the left)"), "a locked move points to where the upgrades are");
	int Ups = 0;
	const size_t List = Play.find("static const TArray<FLGUpgrade> List = {"), End = Play.find("};", List);
	for (size_t A = Play.find("{ TEXT(\"", List); A != std::string::npos && A < End; A = Play.find("\n\t\t{ TEXT(\"", A + 1)) ++Ups;
	Check(Ups == Rows, "the page has as many rows as this test looks at (" + std::to_string(Ups) + ")");
	std::printf("stone page: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
