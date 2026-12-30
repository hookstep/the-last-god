// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// a lesson's words stand at the button they name. They stood small in the top left corner, while the button that glows is
// at the other side of the screen: nobody looked there in his first fight. One plate over the lit button (ULGTouchWidget::SayLesson),
// wherever the player, his hand or a narrow screen has put it, clear of the other buttons, the count and the name of his blows, the
// foe's name and the messages; the corner is empty meanwhile (ALGGameMode::GetObjective). With keys the corner says it as before.
// No engine here (Tests/LGLessonWordsTests.cpp). UI units, 1080 to the height
#pragma once

#include "LGCore/LGPlayWords.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace LGCore
{
namespace LessonWords
{
	using Disc = PlayWords::Disc;
	struct Box { float X0, Y0, X1, Y1; };
	struct Spot { float X = 0.f, Y = 0.f; bool bClear = false; };

	constexpr int FontSize = 40;
	constexpr float PlateX = 22.f, PlateY = 10.f; // the plate past its words, on every side
	constexpr float Edge = 16.f;                  // from the safe area's edges to the plate
	constexpr float Over = 50.f;                  // the words' middle over the button's rim, at least
	constexpr float Air = 10.f;                   // between the plate and whatever else is there

	// what the plate keeps clear of besides buttons: the foe's name and bar, the messages ("Good!") at the top centre, and the
	// count and the name of his blows beside PULL (LGHUD.cpp: right of the middle, or left with the buttons there; ReadoutEnds from
	// the screen's edge). Between a message and the count one row of words fits, over PULL: there they stand. Wide, High: the canvas
	inline std::vector<Box> Taken(float Wide, float High, bool bMirror, float ReadoutEnds)
	{
		const float Mid = Wide * 0.5f, Up = High * 0.5f, In = ReadoutEnds + 270.f;
		std::vector<Box> Out = { { Mid - 192.f, 30.f, Mid + 192.f, 92.f }, { Mid - 150.f, 166.f, Mid + 150.f, 222.f } };
		if (bMirror) Out.push_back({ ReadoutEnds - 12.f, Up - 228.f, In, Up - 112.f });
		else Out.push_back({ Wide - In, Up - 228.f, Wide - ReadoutEnds + 12.f, Up - 112.f });
		return Out;
	}

	// how deep the plate (its middle X, Y, its size Wide by Tall) reaches into the worst of them, their air included (0: clear)
	inline float Under(float X, float Y, float Wide, float Tall, const std::vector<Disc>& Discs, const std::vector<Box>& Boxes)
	{
		const float Hw = Wide * 0.5f, Hh = Tall * 0.5f;
		float Worst = 0.f;
		for (const Disc& D : Discs)
		{
			const float Dx = D.X - std::max(X - Hw, std::min(D.X, X + Hw)), Dy = D.Y - std::max(Y - Hh, std::min(D.Y, Y + Hh));
			Worst = std::max(Worst, D.R + Air - std::sqrt(Dx * Dx + Dy * Dy));
		}
		for (const Box& B : Boxes)
			Worst = std::max(Worst, std::min(std::min(X + Hw, B.X1) - std::max(X - Hw, B.X0), std::min(Y + Hh, B.Y1) - std::max(Y - Hh, B.Y0)));
		return Worst < 0.01f ? 0.f : Worst;
	}

	// the plate's middle: right over the lit button, else the nearest clear place to that; over the button's middle sooner than under
	// it, where the thumb hides it. Nothing clear (a tiny screen): what covers least. Left, Right: the safe area; Lit is no part of Discs
	inline Spot Place(float Left, float Right, float High, float Wide, float Tall, const Disc& Lit, std::vector<Disc> Discs, const std::vector<Box>& Boxes)
	{
		const float X0 = Left + Edge + Wide * 0.5f, X1 = std::max(X0, Right - Edge - Wide * 0.5f), Y0 = Edge + Tall * 0.5f, Y1 = std::max(Y0, High - Edge - Tall * 0.5f);
		Discs.push_back(Lit);
		Spot Home;
		Home.X = std::max(X0, std::min(Lit.X, X1));
		Home.Y = std::max(Y0, std::min(Lit.Y - Lit.R - std::max(Over, Tall * 0.5f + Air), Y1));
		Home.bClear = Under(Home.X, Home.Y, Wide, Tall, Discs, Boxes) <= 0.f;
		if (Home.bClear) return Home;
		Spot Best = Home;
		float Least = 1e9f;
		const auto Try = [&](float X, float Y)
		{
			const float Hits = Under(X, Y, Wide, Tall, Discs, Boxes);
			const float Cost = std::hypot(X - Home.X, Y - Home.Y) + (Y > Lit.Y ? 400.f : 0.f) + (Hits > 0.f ? 1e5f + 100.f * Hits : 0.f);
			if (Cost < Least) { Least = Cost; Best = { X, Y, Hits <= 0.f }; }
		};
		const int Nx = static_cast<int>((X1 - X0) / 10.f) + 1, Ny = static_cast<int>((Y1 - Y0) / 10.f) + 1;
		for (int J = 0; J <= Ny; ++J)
		{
			const float Y = std::min(Y1, Y0 + 10.f * static_cast<float>(J));
			Try(Home.X, Y);
			for (int I = 0; I <= Nx; ++I) Try(std::min(X1, X0 + 10.f * static_cast<float>(I)), Y);
		}
		for (const Box& B : Boxes) Try(Home.X, std::max(Y0, std::min(B.Y0 - Tall * 0.5f, Y1))); // (right over a count: no step of 10 need fit there)
		return Best;
	}
}
}
