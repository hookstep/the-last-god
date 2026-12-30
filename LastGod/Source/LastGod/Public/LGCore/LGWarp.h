// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the warp: a field of star streaks rushing out from the middle of the screen (a UI material, M_LGWarp: no
// particles, one full-screen quad, so a Mali phone draws it for the cost of a few texture-free ALU lines). Played over
// Book Two's purchase going through, as a chapter opens (the next map's first moment), and over the loading screen.
// This core is the envelope only: how strong the streaks are and how dark the screen behind them at a moment.
#pragma once

namespace LGCore
{
namespace Warp
{
	constexpr double RampIn = 0.25, RampOut = 0.45;
	constexpr double PurchaseSeconds = 1.8, ChapterSeconds = 1.6;
	constexpr float PurchaseBackdrop = 0.85f, ChapterBackdrop = 1.f;
	struct Look { float Fade = 0.f; float Speed = 0.f; float Backdrop = 0.f; bool bOn = false; };
	struct Shot { double Start = -1.0, Until = -1.0; float Backdrop = 0.f; };
	// a timed shot (Start..Until) and the loading screen's hold (bHold: streaks only, the black is the screen's own);
	// both may run at once, the stronger wins. Speed rises to 1 through the shot and eases as it ends
	Look At(const Shot& S, bool bHold, double HoldSince, double T);
}
}
