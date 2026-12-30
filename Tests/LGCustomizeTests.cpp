// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Customize controls (LGCore/LGControls.h): sizes 70-160% per control and globally, a 48 dp floor, opacity per
// control and for the stick, sliders that stop where the layout still fits, and the v3 layout text (v2 still loads).
// Every operation a player can make at 1920, 2400 and 2520 units wide leaves no overlap and nothing off the screen.
#include "LGCore/LGControls.h"

#include <cmath>
#include <cstdio>
#include <random>
#include <string>

namespace
{
	int Checks = 0, Failures = 0;
	void Check(bool bOk, const std::string& What) { ++Checks; if (!bOk) { ++Failures; std::printf("  FAIL [customize] %s\n", What.c_str()); } }
	using namespace LGCore::Controls;

	// every control drawn: on screen, above the bottom band, apart by MinGap, and at least 48 dp across
	bool Sound(const Custom& C, float W, float H, float HeightDp, std::string& Why)
	{
		HudState All;
		All.bHasFire = All.bFuryFull = true;
		const std::vector<Placed> P = Place(W, H, C, All);
		for (const Placed& B : P)
		{
			if (B.Id == ETouch::Pause) continue;
			const float R = B.D * 0.5f;
			if (B.X - R < -0.01f || B.X + R > W + 0.01f || B.Y - R < -0.01f || B.Y + R > H - BottomClear + 0.01f) { Why = std::string(ButtonName(B.Id)) + " off the screen or in the bottom band"; return false; }
			if (Dp(B.D, HeightDp) < MinTargetDp - 0.01f) { Why = std::string(ButtonName(B.Id)) + " under 48 dp"; return false; }
		}
		if (Gap(P) < MinGap - 0.01f) { Why = "two controls closer than MinGap"; return false; }
		return true;
	}
}

int main()
{
	const float Widths[] = { 1920.f, 2400.f, 2520.f };
	const float H = 1080.f;
	const ETouch Buttons[] = { ETouch::Attack, ETouch::Dodge, ETouch::Fire, ETouch::Context, ETouch::Fury };

	// ---- ranges and the floor
	Check(ScaleMin == 0.7f && ScaleMax == 1.6f, "sizes run 70-160%");
	Check(std::fabs(MinUnitsFor(360.f) - 144.f) < 0.01f && MinUnitsFor(0.f) == 0.f, "48 dp on a 360 dp tall screen is 144 units");
	for (float Dp_ : { 320.f, 360.f, 393.f, 411.f, 450.f })
	{
		Custom C;
		C.MinUnits = MinUnitsFor(Dp_);
		C.Scale = ScaleMin;
		for (ETouch B : Buttons) C.Size[B] = ScaleMin;
		HudState All; All.bHasFire = All.bFuryFull = true;
		bool bOk = true;
		for (const Placed& P : Place(2400.f, H, C, All)) if (P.Id != ETouch::Pause) bOk = bOk && Dp(P.D, Dp_) >= MinTargetDp - 0.01f;
		Check(bOk, "every control at the smallest sizes is still 48 dp or more on a " + std::to_string(int(Dp_)) + " dp tall screen");
		Check(StickDiameter(C, 100.f) >= C.MinUnits && Dp(StickDiameter(C, 100.f), Dp_) >= MinTargetDp - 0.01f, "the stick keeps the floor too");
	}

	// ---- sliders
	Check(SliderValue(0.f, ScaleMin, ScaleMax) == ScaleMin && SliderValue(1.f, ScaleMin, ScaleMax) == ScaleMax, "a slider's ends are 70% and 160%");
	Check(std::fabs(SliderValue(0.5f, ScaleMin, ScaleMax) - 1.15f) < 0.001f, "the middle is 115%, in 5% steps");
	Check(SliderValue(-3.f, ScaleMin, ScaleMax) == ScaleMin && SliderValue(9.f, ScaleMin, ScaleMax) == ScaleMax && SliderValue(NAN, ScaleMin, ScaleMax) == ScaleMin, "a finger past the ends, or a bad value, clamps");
	Check(std::fabs(SliderT(1.f, ScaleMin, ScaleMax) - 0.3f / 0.9f) < 0.001f && SliderT(5.f, ScaleMin, ScaleMax) == 1.f, "the knob for 100% and past the end");
	Check(SliderValue(0.f, AlphaMin, AlphaMax) == AlphaMin && SliderValue(1.f, AlphaMin, AlphaMax) == AlphaMax, "opacity runs 30-100%");

	// ---- the size sliders stop where the layout still fits, at every width
	for (float W : Widths)
	{
		const std::string Wn = std::to_string(int(W));
		for (ETouch B : Buttons)
		{
			Custom C; C.MinUnits = MinUnitsFor(360.f);
			const float Big = FitSize(C, B, ScaleMax, W, H);
			Custom T = C; T.Size[B] = Big;
			std::string Why;
			Check(Big >= 1.f && Big <= ScaleMax && LayoutFits(T, W, H) && Sound(T, W, H, 360.f, Why), std::string(ButtonName(B)) + " slid to 160% at " + Wn + ": stops where it fits " + Why);
			const float Small = FitSize(C, B, ScaleMin, W, H);
			T = C; T.Size[B] = Small;
			Check(Small == ScaleMin && Sound(T, W, H, 360.f, Why), std::string(ButtonName(B)) + " slid to 70% at " + Wn + " " + Why);
		}
		Custom C; C.MinUnits = MinUnitsFor(360.f);
		const float G = FitScale(C, ScaleMax, W, H);
		Custom T = C; T.Scale = G;
		std::string Why;
		Check(G >= 1.f && LayoutFits(T, W, H) && Sound(T, W, H, 360.f, Why), "the global size slid to 160% at " + Wn + ": stops at " + std::to_string(G) + " " + Why);
		Check(!TryScale(T, ScaleMax + 0.5f, W, H) && !TryScale(T, NAN, W, H), "a global size out of range is refused");
		// (at the default places the 48 dp floor keeps discs from shrinking as their places close in: the slider stops at
		// the smallest size that still fits, never at an overlap)
		{
			const float Lo = FitScale(C, ScaleMin, W, H);
			Custom S = C; S.Scale = Lo;
			std::string Why2;
			Check(Lo <= 1.f && Lo >= ScaleMin && Sound(S, W, H, 360.f, Why2), "the global size slid to 70% at " + Wn + ": stops at " + std::to_string(Lo) + " " + Why2);
		}
	}

	// ---- any sequence of moves and sizes keeps the layout sound (2000 random steps per width)
	for (float W : Widths)
	{
		std::mt19937 R(1035u + unsigned(W));
		std::uniform_real_distribution<float> X(-200.f, W + 200.f), Y(-200.f, H + 200.f), T01(-0.2f, 1.2f);
		Custom C; C.MinUnits = MinUnitsFor(360.f);
		int Bad = 0;
		std::string First;
		for (int I = 0; I < 2000; ++I)
		{
			const ETouch B = Buttons[R() % 5];
			switch (R() % 4)
			{
			case 0: TryMove(C, B, X(R), Y(R), W, H); break;
			case 1: { const float S = FitSize(C, B, SliderValue(T01(R), ScaleMin, ScaleMax), W, H); TrySize(C, B, S, W, H); break; }
			case 2: { const float S = FitScale(C, SliderValue(T01(R), ScaleMin, ScaleMax), W, H); TryScale(C, S, W, H); break; }
			default: C.Alpha[B] = SliderValue(T01(R), AlphaMin, AlphaMax); break;
			}
			std::string Why;
			if (!Sound(C, W, H, 360.f, Why)) { if (!Bad++) First = Why; }
		}
		Check(Bad == 0, "2000 random moves, sizes and opacities at " + std::to_string(int(W)) + ": never an overlap or a control off the screen " + First);
		// a layout made on the widest screen opened on the narrowest: repaired to fit, the opacities kept
		if (W == 2520.f)
		{
			Custom N = C;
			RepairLayout(N, 1920.f, H);
			std::string Why;
			Check(Sound(N, 1920.f, H, 360.f, Why), "a 2520 layout on a 1920 screen is repaired to fit " + Why);
			Check(N.Alpha == C.Alpha, "the repair keeps each control's opacity");
		}
	}

	// ---- Settings > Controls > Button size. A tap smaller sprang back to 100% (FURY's own place is right at the edge, and
	// was judged past it at any smaller size) and threw every move and size of the player's own layout away; so did one tap too big
	{
		// LGMenu.cpp's row (a tap is 10%; FMath::RoundToFloat), then ULGTouchWidget::ApplySimpleSettings
		const auto Tap = [](Custom& C, int Dir, float W, float Ht)
		{
			C.Scale = std::min(ScaleMax, std::max(ScaleMin, std::floor((C.Scale + 0.1f * Dir) * 10.f + 0.5f) / 10.f));
			RepairLayout(C, W, Ht);
			Custom L;
			const bool bRead = LoadLayout(SaveLayout(C), L);
			L.Scale = C.Scale; L.MinUnits = C.MinUnits; // (their own fields in the settings save)
			C = L;
			return bRead;
		};
		const auto Rest = [](Custom C) { C.Scale = 1.f; return SaveLayout(C); };
		const std::pair<float, float> Screens[] = { { 2017.f, 1025.f }, { 2341.f, 1080.f }, { 2400.f, 1080.f }, { 1920.f, 1080.f } };
		const char* const Kinds[] = { "the default places", "JUMP moved, FIRE at 110%", "FURY moved straight up along the edge" };
		for (const auto& Sc : Screens)
			for (float HeightDp : { 360.f, 393.f, 410.f })
				for (bool bM : { false, true })
					for (int Kind = 0; Kind < 3; ++Kind)
					{
						const float W = Sc.first, Ht = Sc.second;
						const std::string Tag = std::string(Kinds[Kind]) + " at " + std::to_string(int(W)) + " x " + std::to_string(int(Ht)) + ", " + std::to_string(int(HeightDp)) + " dp" + (bM ? ", left-handed" : "");
						Custom C; C.bMirror = bM; C.MinUnits = MinUnitsFor(HeightDp);
						HudState All; All.bHasFire = All.bFuryFull = All.bHasHammer = true;
						const auto Drag = [&](ETouch B, float Dx, float Dy)
						{
							for (const Placed& P : Place(W, Ht, C, All)) if (P.Id == B) return TryMove(C, B, P.X + (bM ? -Dx : Dx), P.Y + Dy, W, Ht);
							return false;
						};
						bool bMade = true;
						if (Kind == 1) bMade = Drag(ETouch::Jump, -60.f, -20.f) && TrySize(C, ETouch::Fire, 1.1f, W, Ht);
						if (Kind == 2) bMade = Drag(ETouch::Fury, 0.f, -6.f);
						Check(bMade, "(setup) " + Tag);
						const std::string Began = SaveLayout(C), His = Rest(C);
						bool bHis = true, bSound = true;
						std::string Why, Row;
						const auto Step = [&](int Dir)
						{
							bHis = Tap(C, Dir, W, Ht) && Rest(C) == His && bHis;
							bSound = LayoutFits(C, W, Ht) && Sound(C, W, Ht, HeightDp, Why) && bSound;
							Row += " " + std::to_string(int(std::lround(C.Scale * 100.f)));
						};
						Step(-1);
						Check(C.Scale < 0.999f, "one tap smaller is smaller: " + Tag + ":" + Row);
						for (int I = 0; I < 3; ++I) Step(-1);
						Check(C.Scale < 0.999f, "and stays smaller at the end of the row: " + Tag + ":" + Row);
						for (int I = 0; I < 10; ++I) Step(1);
						Check(C.Scale > 1.45f, "up to the largest that fits, 150% or more: " + Tag + ":" + Row);
						for (int I = 0; I < 10 && C.Scale > 1.001f; ++I) Step(-1);
						Check(bHis, "no tap costs him a move or a size: " + Tag + ":" + Row + ", " + His + " became " + Rest(C));
						Check(bSound, "every size on the way fits: " + Tag + " " + Why);
						Check(SaveLayout(C) == Began, "back at 100% it is the layout he began with: " + Tag);
					}
		// a size asked for in one jump (the Classic editor's slider): only the size gives way, the default places stay
		{
			int Bad = 0;
			std::string First;
			for (const auto& Sc : Screens)
				for (float HeightDp : { 0.f, 360.f, 393.f, 410.f, 768.f })
					for (int Pc = 70; Pc <= 160; Pc += 5)
					{
						Custom C; C.MinUnits = MinUnitsFor(HeightDp); C.Scale = Pc / 100.f;
						RepairLayout(C, Sc.first, Sc.second);
						if (!C.Move.empty() || !C.Size.empty() || !LayoutFits(C, Sc.first, Sc.second) || std::fabs(C.Scale - 1.f) > std::fabs(Pc / 100.f - 1.f) + 1e-4f) { if (!Bad++) First = std::to_string(Pc) + "% at " + std::to_string(int(Sc.first)) + ", " + std::to_string(int(HeightDp)) + " dp: " + SaveLayout(C); }
					}
			Check(Bad == 0, "any size from 70% to 160% on the default places: only the size gives way " + First);
		}
		// the editor's slider ALL CONTROLS goes below 100% too
		Custom C; C.MinUnits = MinUnitsFor(393.f);
		Check(FitScale(C, ScaleMin, 2341.f, 1080.f) < 0.999f, "ALL CONTROLS slides below 100%");
	}

	// ---- what a finger leaves right against a neighbour or an edge still fits after the save has rounded it (about one
	// such layout in a thousand did not, and was thrown away at the next start)
	{
		std::mt19937 R(1050u);
		std::uniform_real_distribution<float> Turn(0.f, 6.2831853f), Pace(0.5f, 6.f);
		const ETouch Moved[] = { ETouch::Attack, ETouch::Dodge, ETouch::Fire, ETouch::Pull, ETouch::Jump, ETouch::Fury, ETouch::Look, ETouch::Weapon };
		HudState All; All.bHasFire = All.bFuryFull = All.bHasHammer = true;
		int Made = 0, Gone = 0;
		std::string First;
		for (int I = 0; I < 20000; ++I)
		{
			Custom C; C.MinUnits = MinUnitsFor(393.f); C.bMirror = (I & 1) != 0;
			const ETouch B = Moved[R() % 8];
			const float A = Turn(R), S = Pace(R);
			float X = 0.f, Y = 0.f;
			for (const Placed& P : Place(2341.f, 1080.f, C, All)) if (P.Id == B) { X = P.X; Y = P.Y; }
			// (the finger goes on one way until the editor stops the disc)
			while (TryMove(C, B, X + S * std::cos(A), Y + S * std::sin(A), 2341.f, 1080.f)) { X += S * std::cos(A); Y += S * std::sin(A); }
			if (C.Move.empty()) continue;
			++Made;
			Custom L;
			const bool bRead = LoadLayout(SaveLayout(C), L);
			L.MinUnits = C.MinUnits;
			if (!bRead || RepairLayout(L, 2341.f, 1080.f)) { if (!Gone++) First = SaveLayout(C); }
		}
		Check(Made > 10000 && Gone == 0, std::to_string(Gone) + " of " + std::to_string(Made) + " layouts left by a finger no longer fit once saved " + First);
	}

	// ---- opacity
	{
		Custom C;
		Check(AlphaOf(C, ETouch::Attack, 0.85f) == 0.85f, "no own opacity: the global one");
		C.Alpha[ETouch::Attack] = 0.1f;
		Check(AlphaOf(C, ETouch::Attack, 0.85f) == AlphaMin, "an opacity under 30% clamps (a control never disappears)");
		Check(StickAlphaOf(C, 0.6f) == 0.6f, "the stick follows the global opacity until set");
		C.StickAlpha = 0.5f;
		Check(StickAlphaOf(C, 0.9f) == 0.5f, "the stick's own opacity");
	}

	// ---- the saved text
	{
		Custom C;
		C.Scale = 1.2f; C.StickScale = 1.35f; C.StickAlpha = 0.55f;
		C.Size[ETouch::Attack] = 1.5f; C.Alpha[ETouch::Dodge] = 0.4f; C.Move[ETouch::Fire] = { -30.f, 12.f };
		const std::string S = SaveLayout(C);
		Custom L;
		Check(S.rfind("v4;", 0) == 0 && LoadLayout(S, L), "v4 (1.0.37) saves and loads");
		Check(std::fabs(L.Scale - 1.2f) < 1e-3f && std::fabs(L.StickScale - 1.35f) < 1e-3f && std::fabs(L.StickAlpha - 0.55f) < 1e-3f, "global size and the stick survive a restart");
		Check(std::fabs(L.Size[ETouch::Attack] - 1.5f) < 1e-3f && std::fabs(L.Alpha[ETouch::Dodge] - 0.4f) < 1e-3f && L.Alpha.count(ETouch::Attack) == 0, "each control's size and opacity survive; unset opacity stays unset");
		Check(SaveLayout(L) == S, "save -> load -> save is stable");
		Custom Old;
		Check(LoadLayout("v2;m=1;s=1.100;ATTACK=-20.00,10.00,1.200", Old) && Old.bMirror && std::fabs(Old.Size[ETouch::Attack] - 1.2f) < 1e-3f && Old.Alpha.empty() && Old.StickScale == 1.f && Old.StickAlpha < 0.f, "a 1.0.34 (v2) layout loads unchanged, with the new fields at their defaults");
		// a 1.0.35-1.0.36 layout's CONTEXT button (move, size, opacity) becomes PULL, which stands in its place
		Custom V3;
		Check(LoadLayout("v3;m=0;s=1.000;st=1.000,-1.000;CONTEXT=-12.00,8.00,1.100,0.700", V3) && !V3.Size.count(ETouch::Context)
			&& std::fabs(V3.Size[ETouch::Pull] - 1.1f) < 1e-3f && std::fabs(V3.Alpha[ETouch::Pull] - 0.7f) < 1e-3f && std::fabs(V3.Move[ETouch::Pull].first + 12.f) < 1e-3f,
			"a v3 layout's context button carries over to PULL");
		Custom Bad;
		Check(!LoadLayout("v3;st=nan,1", Bad) && !LoadLayout("v3;DODGE=0,0,1,nan", Bad) && !LoadLayout("v9;m=0", Bad), "damaged text is refused (defaults)");
		Check(LoadLayout("v3;st=9,7;ATTACK=0,0,0.1,5", Bad) && Bad.StickScale == ScaleMax && Bad.StickAlpha == AlphaMax && Bad.Size[ETouch::Attack] == ScaleMin && Bad.Alpha[ETouch::Attack] == AlphaMax, "values out of range clamp");
		Custom Def = Reset(true);
		Check(Def.bMirror && Def.Alpha.empty() && Def.Size.empty() && Def.Move.empty() && Def.Scale == 1.f && Def.StickScale == 1.f && Def.StickAlpha < 0.f, "Reset to default: everything back, the hand kept");
	}

	std::printf("customize: %d checks, %d failed\n", Checks, Failures);
	return Failures ? 1 : 0;
}
