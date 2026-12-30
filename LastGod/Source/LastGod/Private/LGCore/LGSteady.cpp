// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGSteady.h"

#include <algorithm>
#include <cmath>

namespace LGCore
{
namespace Steady
{
	Beard::Q4 Step(State& S, const Beard::Q4& Raw, double Weight, double Tau, double MaxDeg, double Dt)
	{
		const auto Back = [](const Beard::Q4& Q) { return Beard::Q4{ -Q.X, -Q.Y, -Q.Z, Q.W }; };
		if (Weight <= 0.001)
		{
			// (at rest the copy is the clip's own, so it starts from there the next time)
			S.Slow = Raw;
			S.bLive = false;
			return Beard::Q4();
		}
		if (!S.bLive) { S.Slow = Raw; S.bLive = true; }
		const double Follow = 1.0 - std::exp(-std::max(Dt, 0.0) / std::max(Tau, 0.02));
		S.Slow = Beard::Mul(Beard::Part(Beard::Mul(Raw, Back(S.Slow)), Follow), S.Slow);
		Beard::Q4 Turn = Beard::Part(Beard::Mul(S.Slow, Back(Raw)), std::min(std::max(Weight, 0.0), 1.0));
		const double Deg = Beard::AngleDeg(Turn);
		if (Deg > MaxDeg && Deg > 1e-6) Turn = Beard::Part(Turn, std::max(MaxDeg, 0.0) / Deg);
		return Turn;
	}
}
}
