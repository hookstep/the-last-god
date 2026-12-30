// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#pragma once

#include <string>

// The mark on Arin's forehead (v7x; engine-free, so the tests run the game's own numbers).
// It is old ink until something lights it: the ember sigil in his skin glows
//   in full   through the line in which he names it ("(line)") and while he stands at a shrine's ember;
//   in full   while the fire in him makes the chains of his father's sword (LGCore/LGForge.h, from its own second on);
//   in a pulse   while he uses an ember power or one of the chained brands' ember moves, and a moment after;
//   slowly, low  while he is badly hurt.
// Every change is eased, in and out over Ease seconds. Otherwise 0: dark ink only.
namespace LGCore
{
namespace Mark
{
	struct In
	{
		bool bStoryLine = false;   // the line that names the mark is being spoken
		bool bAtShrine = false;    // he stands at a shrine's ember
		bool bEmber = false;       // an ember power or an ember move of the brands is under way
		bool bForge = false;       // the blades are being born in his hands (LGCore/LGForge.h): the fire is his own
		double Health01 = 1.0;     // his health, 0..1
		bool bAlive = true;
	};
	struct Params
	{
		double Ease = 0.4;         // seconds from dark to full and back
		double EmberHold = 0.35;   // seconds the pulse is held after the ember move has ended
		double LowHealth = 0.3;    // under this share of his health the slow pulse runs
		double RagePeriod = 2.4;   // seconds a slow pulse takes
		double RageLow = 0.15, RageHigh = 0.7;
	};
	struct State
	{
		double Now = 0.0;          // 0..1, eased at a steady rate
		double EmberLeft = 0.0;
		double Clock = 0.0;
	};
	// what the mark is asked to be this frame, 0..1 (the largest of them)
	double Want(State& S, const In& I, const Params& P, double Dt);
	// the glow to draw, 0..1: Want, eased, and rounded off at both ends
	double Step(State& S, const In& I, const Params& P, double Dt);
	// an ember power (bought with fire) or one of the brands' moves named for the ember
	bool EmberMove(const std::string& Name, const std::string& Unlock);
}
}
