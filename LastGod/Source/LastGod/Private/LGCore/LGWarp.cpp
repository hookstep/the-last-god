// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGWarp.h"
#include <algorithm>

namespace LGCore
{
namespace Warp
{
	static float Clamp01(double V) { return static_cast<float>(V < 0.0 ? 0.0 : V > 1.0 ? 1.0 : V); }

	Look At(const Shot& S, bool bHold, double HoldSince, double T)
	{
		Look L;
		if (S.Start >= 0.0 && T >= S.Start && T < S.Until + RampOut)
		{
			const float In = Clamp01((T - S.Start) / RampIn);
			const float Out = T <= S.Until ? 1.f : 1.f - Clamp01((T - S.Until) / RampOut);
			L.Fade = std::min(In, Out);
			// (the rush builds through the shot: slow streaks at first, long ones at its height, then slowing as it fades)
			const float Mid = Clamp01((T - S.Start) / std::max(0.05, (S.Until - S.Start) * 0.6));
			L.Speed = (0.35f + 0.65f * Mid) * Out;
			L.Backdrop = S.Backdrop * L.Fade;
		}
		if (bHold)
		{
			const float H = Clamp01((T - HoldSince) / RampIn);
			if (H > L.Fade) { L.Fade = H; L.Backdrop = std::max(L.Backdrop * H, 0.f); }
			L.Speed = std::max(L.Speed, 0.55f * H);
		}
		L.bOn = L.Fade > 0.001f;
		return L;
	}
}
}
