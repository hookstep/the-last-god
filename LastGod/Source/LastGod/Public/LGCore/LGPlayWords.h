// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// words over a fight on a phone (the first raid is every new player's first fight).
// A line spoken in play stands at the top centre. It was held to 520 units, as if the stick and the buttons were beside it:
// four short lines, a fifth of the picture tall, stood eight seconds long on the hut and on the heads. The stick and the
// buttons are under it; up there only the task at the left is in its way. It may be as wide as that leaves: two lines.
// And the name of a blow ends beside the PULL button instead of under it.
// No engine here (Tests/LGChapterOneTests.cpp); LGHUD.cpp puts the words where this says. UI units, 1080 to the height.
#pragma once

#include "LGCore/LGControls.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace LGCore
{
namespace PlayWords
{
	// the task's place at the top left (LGHUD.cpp: its left edge and the width it is wrapped at), and the air beside it
	constexpr int FramesAfterScene = 3; // the HUD of play comes back so many frames after a scene's end: the next one may begin in the first
	constexpr float TaskX = 110.f, TaskWrap = 470.f, Air = 30.f;
	constexpr float LineNarrow = 520.f, LineWide = 1000.f;
	inline float LineWrap(float CanvasWide)
	{
		const float Free = CanvasWide - 2.f * (TaskX + TaskWrap + Air);
		return Free < LineNarrow ? LineNarrow : Free > LineWide ? LineWide : Free;
	}

	// how far from the screen's edge a blow's name (and the count of blows over it) ends: past PULL, whatever its size and
	// place, with the name's own plate; a PULL somebody has moved to the middle of the screen is no reason to follow it
	constexpr float NameEdge = 170.f, NamePast = 16.f, NameEdgeMax = 420.f;
	// and on a narrow canvas past EYE, which stands above FIRE there (Controls::EyeAbove), at the sizes that put it on the two
	// rows. CanvasWide: the safe area's width; NamesTop, NamesFoot: the rows as LGHUD.cpp draws them, from the top of 1080
	constexpr float NamesTop = 312.f, NamesFoot = 428.f, NameEyeMax = 450.f;
	inline float NameEnds(const Controls::Custom& C, float CanvasWide = 2400.f)
	{
		// (a phone's names are reckoned on one width, as they always were: to the bit the same on every phone)
		const float W = CanvasWide < Controls::NarrowUnder ? CanvasWide : 2400.f;
		float Ends = NameEdge;
		for (const Controls::Placed& P : Controls::Place(W, 1080.f, C, Controls::HudState()))
		{
			const float R = 0.5f * P.D, Past = (C.bMirror ? P.X : W - P.X) + R + NamePast;
			if (P.Id == Controls::ETouch::Pull && Past >= NameEdge && Past <= NameEdgeMax) Ends = std::max(Ends, Past);
			if (P.Id == Controls::ETouch::Look && W < Controls::NarrowUnder && Past <= NameEyeMax && P.Y + R > NamesTop && P.Y - R < NamesFoot) Ends = std::max(Ends, Past);
		}
		return Ends;
	}

	// pages-8 (4:3 iPads, unfolded phones): the prompt stood at the bottom centre, 120 units up (176 over a boss's
	// bar), where the buttons reach the middle of a narrow canvas: JUMP and DODGE of Simple, FIRE of Classic, more the larger
	// the player has made them. It stands there still wherever it is clear of them; where it is not, 300 up, or the lowest place
	// that is; where none is, the one a button covers least. Its bottom edge, from the bottom. Discs: the buttons as placed;
	// Wide, Tall: the prompt as drawn (its plate is PlateX and PlateY wider on every side)
	struct Disc { float X, Y, R; };
	constexpr float PromptUp = -120.f, PromptUpBoss = -176.f, PromptUpMid = -300.f, PromptUpMost = -520.f, PlateX = 12.f, PlateY = 8.f;
	// how deep the worst of the discs reaches into the prompt standing there (0: clear)
	inline float PromptUnder(float Y, float CanvasWide, float CanvasHigh, float Wide, float Tall, const std::vector<Disc>& Discs)
	{
		const float Half = 0.5f * Wide + PlateX, Mid = CanvasWide * 0.5f, Bottom = CanvasHigh + Y + PlateY, Top = CanvasHigh + Y - Tall - PlateY;
		float Worst = 0.f;
		for (const Disc& D : Discs)
		{
			const float Dx = D.X - std::max(Mid - Half, std::min(D.X, Mid + Half)), Dy = D.Y - std::max(Top, std::min(D.Y, Bottom));
			Worst = std::max(Worst, D.R - std::sqrt(Dx * Dx + Dy * Dy));
		}
		return Worst;
	}
	inline float PromptY(bool bTouch, bool bBossBar, float CanvasWide, float CanvasHigh, float Wide, float Tall, const std::vector<Disc>& Discs)
	{
		const float Base = bBossBar ? PromptUpBoss : PromptUp;
		if (!bTouch || CanvasWide < 1.f) return Base;
		float Best = Base, Least = PromptUnder(Base, CanvasWide, CanvasHigh, Wide, Tall, Discs);
		const auto Try = [&](float Y)
		{
			if (Least <= 0.f) return;
			const float Under = PromptUnder(Y, CanvasWide, CanvasHigh, Wide, Tall, Discs);
			if (Under < Least) { Best = Y; Least = Under; }
		};
		Try(PromptUpMid);
		for (float Y = PromptUp; Y >= PromptUpMost; Y -= 5.f) Try(Y);
		return Best;
	}
	// (the drake-knight's finisher, filmed on a 16:10 tablet): the words a fight writes over the middle of the
	// picture itself ("STRIKE / TAP ATTACK" and the bar under them) lay half under EYE, which on a narrow canvas stands beside the
	// middle, and those lower down under JUMP. They stay in the middle wherever that is clear; where it is not, they go to the
	// nearest place beside it that is, else to the one a button covers least. The middle of the words; Top: their top edge
	constexpr float WordsAside = 0.28f;
	inline float WordsX(float CanvasWide, float CanvasHigh, float Top, float Wide, float Tall, const std::vector<Disc>& Discs)
	{
		const float Mid = CanvasWide * 0.5f;
		const auto Under = [&](float X) { return PromptUnder(Top + Tall - CanvasHigh, 2.f * X, CanvasHigh, Wide, Tall, Discs); };
		float Best = Mid, Least = Under(Mid);
		for (float Off = 5.f; Off <= WordsAside * CanvasWide && Least > 0.f; Off += 5.f)
			for (const float X : { Mid - Off, Mid + Off })
				if (const float U = Under(X); U < Least) { Best = X; Least = U; }
		return Best;
	}
	// a boss's name on a touch screen: it stood over his bar, where JUMP reaches it on a 4:3 screen, and on a wide one with the
	// buttons at the left. It stands under the bar, in the bottom band no button of any size or hand may enter
	// (Controls::BottomClear), from the bar's left end; on a narrow canvas past the end of Arin's own bars. Its left, from the
	// canvas's middle, and its top, from the bottom. OwnBars: how wide the longer of his bars is drawn
	constexpr float BossBarWide = 560.f, BossNameTop = -66.f, OwnBarsX = 48.f, OwnBarsAir = 24.f;
	// (seen on a 4:3 picture: "FIRE ready" ran under his red bar): on a narrow canvas the bar starts after the powers' line
	// at the bottom left. How far it stands right of the middle; PowersEnd: the line's right end with its plate (0: not shown)
	constexpr float BossFrameWide = BossBarWide + 8.f, BossBarAir = 10.f;
	inline float BossBarShift(float CanvasWide, float PowersEnd)
	{
		if (PowersEnd <= 0.f) return 0.f;
		const float Room = std::max(0.f, 0.5f * (CanvasWide - BossFrameWide) - BossBarAir);
		return std::min(Room, std::max(0.f, PowersEnd + BossBarAir - 0.5f * (CanvasWide - BossFrameWide)));
	}
	inline float BossNameX(float CanvasWide, float OwnBars, float NameWide, float BarShift = 0.f)
	{
		const float Past = OwnBarsX + OwnBars + OwnBarsAir - CanvasWide * 0.5f;
		return std::min(std::max(BarShift - 0.5f * BossBarWide, Past), CanvasWide * 0.5f - OwnBarsAir - NameWide);
	}
	// and a line spoken in play, at the top centre of a phone (LGCore::SubtitleTopY), reaches over the task's second row
	// there: it starts under the task's last row instead. TaskTop, TaskH: the task's top and height as drawn; OneRow: one
	// row's height; Wrap: the line's width
	// (part 8's first shrine: the line's plate lay on the foe's bar and hid the thin one of his balance under it): the line
	// stands under both bars, 6 clear of the lower one, whether a foe is up or not: it does not hop as one comes near
	constexpr float FoeBarY = 70.f, FoeBarHigh = 5.f, PoiseBarY = 79.f, PoiseBarHigh = 3.f;
	constexpr float LineTop = PoiseBarY + PoiseBarHigh + 6.f + PlateY, UnderTask = 18.f;
	inline float LineY(float CanvasWide, float Wrap, float TaskTop, float TaskH, float OneRow)
	{
		const bool bOver = CanvasWide * 0.5f - Wrap * 0.5f < TaskX + TaskWrap + Air;
		if (!bOver || TaskH <= OneRow * 1.5f) return LineTop;
		return std::max(LineTop, TaskTop + TaskH + UnderTask);
	}
	// a boss's title over his own scene ("introSeconds"): his name in the band at the top, what to do about him in the band at the
	// foot. A line spoken under it takes that band ("Untie the boats" lay under the drowned's words, part 12): then both
	// stand at the top, one under the other, inside the letterbox's band. Their middles, from the top and from the foot
	constexpr float IntroBand = 92.f, IntroY = 46.f, IntroOverY = 34.f, IntroUnderY = 75.f, IntroNameHigh = 50.f, IntroSubHigh = 28.f;
	struct FIntro { float NameY = IntroY; bool bSubTop = false; float SubY = -IntroY; };
	inline FIntro IntroAt(bool bWords) { return bWords ? FIntro{ IntroOverY, true, IntroUnderY } : FIntro{}; }
}
}
