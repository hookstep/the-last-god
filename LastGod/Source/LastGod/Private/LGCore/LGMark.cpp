// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGMark.h"

#include <algorithm>
#include <cmath>

namespace LGCore
{
namespace Mark
{
	double Want(State& S, const In& I, const Params& P, double Dt)
	{
		const double T = std::max(Dt, 0.0);
		S.Clock += T;
		S.EmberLeft = I.bEmber ? std::max(P.EmberHold, 0.0) : std::max(0.0, S.EmberLeft - T);
		double W = I.bStoryLine || I.bAtShrine || I.bForge ? 1.0 : 0.0;
		if (I.bEmber || S.EmberLeft > 0.0) W = std::max(W, 1.0);
		if (I.bAlive && I.Health01 < P.LowHealth)
		{
			const double Wave = 0.5 - 0.5 * std::cos(2.0 * 3.14159265358979323846 * S.Clock / std::max(P.RagePeriod, 0.1));
			W = std::max(W, P.RageLow + (P.RageHigh - P.RageLow) * Wave);
		}
		return std::min(std::max(W, 0.0), 1.0);
	}

	double Step(State& S, const In& I, const Params& P, double Dt)
	{
		const double Target = Want(S, I, P, Dt);
		const double Most = std::max(Dt, 0.0) / std::max(P.Ease, 0.01);
		S.Now += std::min(std::max(Target - S.Now, -Most), Most);
		S.Now = std::min(std::max(S.Now, 0.0), 1.0);
		return S.Now * S.Now * (3.0 - 2.0 * S.Now);
	}

	bool EmberMove(const std::string& Name, const std::string& Unlock)
	{
		return Unlock == "fire" || Name.find("Ember") != std::string::npos;
	}
}
}
