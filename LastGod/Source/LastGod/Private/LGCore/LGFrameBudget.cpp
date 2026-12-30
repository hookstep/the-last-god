// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGFrameBudget.h"

#include <algorithm>
#include <numeric>

namespace LGCore
{
namespace FrameBudget
{
	EGC DecideGC(const FGCInput& In)
	{
		if (In.bPending) return EGC::None;
		// the cut into a hidden moment: a one-frame stall there is never seen
		if (In.bHidden) return !In.bWasHidden && In.SinceLast >= In.HiddenEvery ? EGC::CollectNow : EGC::None;
		if (!In.bFight) return In.CalmFor >= In.CalmNeed && In.SinceLast >= In.CalmEvery ? EGC::CollectNow : EGC::None;
		// a fight: held off, unless memory is short or the last collection is too old (the engine's own clock then runs it)
		return !In.bMemoryShort && In.SinceLast < In.MaxDefer ? EGC::HoldOff : EGC::None;
	}

	std::vector<bool> ShadowCasters(const std::vector<double>& DistM, const std::vector<bool>& Casting, int Max, double HysteresisM)
	{
		const size_t N = DistM.size();
		std::vector<bool> Out(N, Max <= 0);
		if (Max <= 0) return Out;
		std::vector<size_t> Order(N);
		std::iota(Order.begin(), Order.end(), size_t(0));
		auto Key = [&](size_t I) { return DistM[I] - (I < Casting.size() && Casting[I] ? HysteresisM : 0.0); };
		std::stable_sort(Order.begin(), Order.end(), [&](size_t A, size_t B) { return Key(A) < Key(B); });
		for (size_t K = 0; K < N && K < static_cast<size_t>(Max); ++K) Out[Order[K]] = true;
		return Out;
	}

	const char* GCName(EGC A)
	{
		switch (A)
		{
		case EGC::CollectNow: return "collect";
		case EGC::HoldOff: return "hold";
		default: return "none";
		}
	}
}
}
