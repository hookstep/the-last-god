// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGFireFx.h"
#include <algorithm>
#include <cmath>

namespace LGCore
{
namespace SurgeFx
{
	namespace
	{
		float Clamp01(float V) { return std::min(1.f, std::max(0.f, V)); }
		float EaseOut(float T) { return 1.f - (1.f - T) * (1.f - T); }
	}

	Puff BlastPuff(int Index, float Age, float Strength)
	{
		Puff P;
		if (Index < 0 || Index >= BlastPuffs) return P;
		const float T0 = static_cast<float>(Index) * BlastStagger;
		const float T = (Age - T0) / BlastPuffLife;
		if (T < 0.f || T > 1.f) return P;
		const float S = std::min(1.5f, std::max(0.5f, Strength));
		P.bAlive = true;
		// the puffs fan out along the reach, the first leading, the later ones filling in behind (a stream, not one blob)
		const float Share = (static_cast<float>(Index) + 1.f) / static_cast<float>(BlastPuffs);
		P.Along = EaseOut(T) * (0.35f + 0.65f * Share);
		// small at the hands, swelling to a flame's width, shrinking as it burns out
		const float Swell = T < 0.6f ? T / 0.6f : 1.f - (T - 0.6f) / 0.4f * 0.45f;
		P.RadiusCm = std::min(MaxRadiusCm * S, (28.f + 46.f * Share) * (0.4f + 0.6f * Swell) * S);
		// bright at once, a long tail (the eye catches the first frames)
		P.Intensity = std::min(2.2f, (1.9f * std::pow(1.f - T, 1.4f) + 0.15f) * (0.8f + 0.2f * S));
		P.Heat = T;
		P.LateralCm = std::sin(static_cast<float>(Index) * 2.1f + T * 5.f) * 18.f * T;
		return P;
	}

	Puff BurnPuff(int Index, float Age, float Life, float Scale)
	{
		Puff P;
		if (Index < 0 || Index >= BurnPuffs || Age < 0.f) return P;
		if (Index == 0)
		{
			if (Age > BurnFlashLife) return P;
			const float T = Age / BurnFlashLife;
			P.bAlive = true;
			P.RadiusCm = (45.f + 45.f * EaseOut(T)) * Scale;
			P.Intensity = 1.6f * (1.f - T) + 0.1f;
			P.Heat = 0.1f;
			return P;
		}
		if (Age > Life) return P;
		const float T = Clamp01(Age / std::max(0.1f, Life));
		const float Flicker = 0.75f + 0.25f * std::sin(Age * (17.f + 5.f * static_cast<float>(Index)) + static_cast<float>(Index));
		P.bAlive = true;
		P.RadiusCm = (26.f + 8.f * static_cast<float>(Index)) * Scale * (1.f - 0.4f * T) * Flicker;
		P.Intensity = std::max(0.f, 1.3f * (1.f - T * T)) * Flicker;
		P.Heat = 0.3f + 0.6f * T;
		P.LateralCm = (Index == 1 ? -14.f : 16.f) * Scale;
		P.Along = 0.18f * static_cast<float>(Index) * (1.f + 0.5f * T); // lift (a fraction of a metre) as it burns
		return P;
	}

	float GlowAt(const Puff& P, float Share)
	{
		const float Q = Clamp01(1.f - Share * Share);
		return P.bAlive ? P.Intensity * GlowGain * std::pow(Q, GlowFalloff * 0.5f) : 0.f; // (N.V on a sphere is sqrt(1 - Share^2))
	}

	float BlastAreaCm2(float Age, float Strength)
	{
		float A = 0.f;
		for (int I = 0; I < BlastPuffs; ++I)
		{
			const Puff P = BlastPuff(I, Age, Strength);
			if (P.bAlive) A += 3.14159265f * P.RadiusCm * P.RadiusCm;
		}
		return A;
	}
}
}
