// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#pragma once

#include "LGCore/LGBeard.h"

// A head kept steadier than the clips have it (engine-free, so the tests run the game's own numbers).
// The clips' head this frame, Raw, in the body's own frame, and a copy that follows it slowly (Tau, seconds). The head
// drawn is Weight of the way from the clip's to the copy and never more than MaxDeg from the clip's. Step returns the
// turn that takes the clip's head there (to be applied in front of it): a sudden turn comes out smaller and spread
// over the next frames, a sway comes out shallower, and a turn that is held is followed in full.
namespace LGCore
{
namespace Steady
{
	struct State
	{
		Beard::Q4 Slow;
		bool bLive = false;
	};
	Beard::Q4 Step(State& S, const Beard::Q4& Raw, double Weight, double Tau, double MaxDeg, double Dt);
}
}
