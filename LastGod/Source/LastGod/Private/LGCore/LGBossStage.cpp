// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGBossStage.h"
#include <cmath>

namespace LGCore
{
namespace BossStage
{
	namespace
	{
		const float Pulses[NumPulses] = { 0.55f, 1.65f, 2.7f, 3.65f, 4.5f, 5.3f };
		const float Strength[NumPulses] = { 0.3f, 0.42f, 0.55f, 0.68f, 0.84f, 1.f };
		float Clamp01(float V) { return V < 0.f ? 0.f : V > 1.f ? 1.f : V; }
	}

	float PulseAt(int Index) { return Index >= 0 && Index < NumPulses ? Pulses[Index] : -1.f; }

	int PulseCrossed(float Before, float Now)
	{
		for (int I = 0; I < NumPulses; ++I)
			if (Before < Pulses[I] && Pulses[I] <= Now) return I;
		return -1;
	}

	float PulseStrength(int Index) { return Index >= 0 && Index < NumPulses ? Strength[Index] : 0.f; }

	const char* PulseClip(int Index)
	{
		static const char* Clips[3] = { "Foe_Hit_Left", "Foe_Hit_Right", "Foe_Hit" };
		return Clips[(Index < 0 ? 0 : Index) % 3];
	}

	float ShakeCm(float Elapsed)
	{
		if (Elapsed < 0.f || Elapsed >= FreezeSeconds) return 0.f;
		// a tremor rising from 0.4 to 1.6 cm, and a burst of up to 3.5 cm decaying over 0.35 s after each pulse
		float S = 0.4f + 1.2f * Clamp01(Elapsed / FreezeSeconds);
		for (int I = 0; I < NumPulses; ++I)
		{
			const float D = Elapsed - Pulses[I];
			if (D >= 0.f && D < 0.35f) S += 3.5f * Strength[I] * (1.f - D / 0.35f);
		}
		return S;
	}

	FreezeCue Cue(float Elapsed)
	{
		FreezeCue C;
		const float E = Elapsed < 0.f ? 0.f : Elapsed;
		C.Remaining = E >= FreezeSeconds ? 0.f : FreezeSeconds - E;
		C.Fraction = C.Remaining / FreezeSeconds;
		C.Seconds = C.Remaining <= 0.f ? 0 : static_cast<int>(std::ceil(C.Remaining - 1e-4f));
		C.bWarn = C.Remaining > 0.f && C.Remaining <= FreezeWarnSeconds;
		return C;
	}

	const char* CueLine(float Elapsed)
	{
		const FreezeCue C = Cue(Elapsed);
		if (C.Seconds <= 0) return "";
		if (C.bWarn) return "He's breaking free!";
		static const char* Lines[8] = { "", "Frozen 1 s: strike now", "Frozen 2 s: strike now", "Frozen 3 s: strike now", "Frozen 4 s: strike now",
			"Frozen 5 s: strike now", "Frozen 6 s: strike now", "Frozen 7 s: strike now" };
		return Lines[C.Seconds > 7 ? 7 : C.Seconds];
	}

	bool CueChanged(float Before, float Now)
	{
		const FreezeCue A = Cue(Before), B = Cue(Now);
		return A.Seconds != B.Seconds || A.bWarn != B.bWarn;
	}

	float FrameFill(float BodyCm, float ViewDistCm, float VFovDeg)
	{
		if (ViewDistCm <= 1.f || BodyCm <= 0.f || VFovDeg <= 0.f) return 0.f;
		const float Span = 2.f * ViewDistCm * std::tan(VFovDeg * 0.5f * 3.14159265f / 180.f);
		return BodyCm / Span;
	}

	float FrameArm(float BodyCm, float DistCm, float VFovDeg, float Fill, float MinArm, float MaxArm)
	{
		// the view distance at which the body fills Fill of the frame, less Arin's own distance to him
		float Arm = MaxArm;
		if (BodyCm > 0.f && VFovDeg > 0.f && Fill > 0.f)
		{
			const float View = BodyCm / (Fill * 2.f * std::tan(VFovDeg * 0.5f * 3.14159265f / 180.f));
			Arm = View - (DistCm > 0.f ? DistCm : 0.f);
		}
		return Arm < MinArm ? MinArm : Arm > MaxArm ? MaxArm : Arm;
	}

	FaceWeights MardunFace(bool bWinding, float WindupFrac, bool bExposed, float FreezeElapsed)
	{
		FaceWeights F;
		F.BrowDown = 0.55f;
		if (FreezeElapsed >= 0.f && FreezeElapsed < FreezeSeconds)
		{
			// a strain: snarl and jaw burst over 0.35 s after each pulse, over a held grimace
			float Burst = 0.f;
			for (int I = 0; I < NumPulses; ++I)
			{
				const float D = FreezeElapsed - Pulses[I];
				if (D >= 0.f && D < 0.5f) Burst = Clamp01(Strength[I] * (1.f - D / 0.5f) + Burst);
			}
			F.BrowDown = 1.f;
			F.Snarl = Clamp01(0.55f + 0.45f * Burst);
			F.JawOpen = Clamp01(0.2f + 0.7f * Burst);
			return F;
		}
		if (bWinding)
		{
			const float U = Clamp01(WindupFrac);
			F.BrowDown = 0.55f + 0.45f * U;
			F.JawOpen = 0.9f * U * U;
			F.Snarl = 0.6f * U;
		}
		else if (bExposed) { F.JawOpen = 0.35f; F.BrowDown = 0.3f; }
		return F;
	}

	float DrownedSink(float T)
	{
		if (T <= 0.f) return 0.f;
		const float U = Clamp01(T / DrownedBeatSeconds);
		return DrownedSinkCm * (1.f - (1.f - U) * (1.f - U));
	}
	float RetryHealth(const float* Thresholds, int Count, int Completed)
	{
		if (!Thresholds || Completed <= 0 || Count <= 0) return 1.f;
		const int K = Completed > Count ? Count : Completed;
		float F = Thresholds[K - 1];
		// (a share outside 0..1 is not a stage's end)
		return F > 0.f && F < 1.f ? F : 1.f;
	}
}
}
