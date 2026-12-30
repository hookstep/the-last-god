// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGAudioPick.h"

#include <algorithm>
#include <cmath>

namespace LGCore
{
	int TakePicker::Pick(int Takes, double U)
	{
		if (Takes <= 1) { Last = Takes == 1 ? 0 : -1; return Last; }
		U = std::min(std::max(U, 0.0), 0.999999);
		// one of the other Takes - 1 takes when the last one is known
		if (Last >= 0 && Last < Takes)
		{
			int I = static_cast<int>(U * (Takes - 1));
			if (I >= Last) ++I;
			Last = I;
		}
		else Last = static_cast<int>(U * Takes);
		return Last;
	}

	float PitchJitter(float Jitter, double U)
	{
		Jitter = std::fabs(Jitter);
		U = std::min(std::max(U, 0.0), 1.0);
		return static_cast<float>((U * 2.0 - 1.0) * Jitter);
	}

	bool VoiceCapAllows(int Playing, int Cap) { return Cap <= 0 || Playing < Cap; }

	ELanding LandingTier(float FallMetres)
	{
		if (FallMetres >= 4.f) return ELanding::Hard;
		if (FallMetres >= 0.6f) return ELanding::Soft;
		return ELanding::None;
	}

	bool FootPlant::Update(float HeightCm, bool bGrounded)
	{
		if (!bGrounded) { bArmed = false; return false; }
		if (HeightCm >= LiftCm) { bArmed = true; return false; }
		if (bArmed && HeightCm <= PlantCm) { bArmed = false; return true; }
		return false;
	}

	float HitStopFloor(float Seconds, float Fps, int MinFrames)
	{
		if (Fps <= 0.f || Seconds <= 0.f) return Seconds;
		return std::max(Seconds, static_cast<float>(MinFrames) / Fps);
	}

	bool IsKnownSurface(const std::string& S)
	{
		return S == "snow" || S == "ice" || S == "ash" || S == "stone" || S == "wood";
	}
}
