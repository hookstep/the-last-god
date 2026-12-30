// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGFreeLook.h"
#include "LGCore/LGPhone.h"
#include <algorithm>
#include <cmath>

namespace LGCore
{
namespace FreeLook
{
	float Wrap(float Deg)
	{
		if (!std::isfinite(Deg)) return 0.f;
		float D = std::fmod(Deg, 360.f);
		if (D <= -180.f) D += 360.f;
		else if (D > 180.f) D -= 360.f;
		return D;
	}

	float Ease(float T)
	{
		const float X = !std::isfinite(T) ? 1.f : T < 0.f ? 0.f : T > 1.f ? 1.f : T;
		return X * X * (3.f - 2.f * X);
	}

	float LerpYaw(float A, float B, float T)
	{
		const float D = Wrap(B - A);
		return Wrap(A + D * Ease(T));
	}

	float ClampEyePitch(float Pitch)
	{
		if (!std::isfinite(Pitch)) return 0.f;
		return std::min(EyePitchMax, std::max(EyePitchMin, Pitch));
	}

	float ClampLookPitch(float Pitch, bool bEyeActive)
	{
		return bEyeActive ? ClampEyePitch(Pitch) : ClampViewPitch(Pitch);
	}

	FArm LookUp(float Pitch, float RestLength, float RestPivotZ)
	{
		FArm A;
		A.Length = RestLength;
		A.PivotZ = RestPivotZ;
		if (!std::isfinite(Pitch) || Pitch <= 0.f || !(RestLength > 0.f)) return A;
		const float X = std::min(1.f, Pitch / LookUpFullPitch);
		A.Share = X * X * (3.f - 2.f * X);
		// the lens's place from his feet: from the rest arm's (RestLength behind, at the pivot's height) to the look-up one
		const float Back = RestLength + (std::min(RestLength, LookUpBackCm) - RestLength) * A.Share;
		const float Up = RestPivotZ + (std::min(RestPivotZ, LookUpLensCm) - RestPivotZ) * A.Share;
		A.PivotZ = RestPivotZ + (std::min(RestPivotZ, LookUpPivotCm) - RestPivotZ) * A.Share;
		// the arm (length along the view, back) and the socket's lift (along the view's up) that reach that place from the
		// pivot: Back = L cos p + S sin p, Up - Pivot = -L sin p + S cos p
		const double P = static_cast<double>(std::min(Pitch, 89.f)) * 3.14159265358979 / 180.0, C = std::cos(P), Sn = std::sin(P);
		const double Dz = static_cast<double>(Up - A.PivotZ);
		A.Length = static_cast<float>(Back * C - Dz * Sn);
		A.LensUp = static_cast<float>(Back * Sn + Dz * C);
		return A;
	}

	void LensFromFeet(const FArm& Arm, float Pitch, float& Back, float& Up)
	{
		const double P = static_cast<double>(std::isfinite(Pitch) ? Pitch : 0.f) * 3.14159265358979 / 180.0, C = std::cos(P), Sn = std::sin(P);
		Back = static_cast<float>(Arm.Length * C + Arm.LensUp * Sn);
		Up = static_cast<float>(Arm.PivotZ - Arm.Length * Sn + Arm.LensUp * C);
	}

	float ScreenY(const FArm& Arm, float Pitch, float Z, float TanHalfV)
	{
		float Back = 0.f, Up = 0.f;
		LensFromFeet(Arm, Pitch, Back, Up);
		const double P = static_cast<double>(Pitch) * 3.14159265358979 / 180.0;
		const double A = std::atan2(static_cast<double>(Z - Up), static_cast<double>(std::max(1.f, Back)));
		return static_cast<float>(std::tan(A - P) / std::max(1e-3, static_cast<double>(TanHalfV)));
	}

	void Orbit::Begin(float ControlYaw, float ControlPitch, double)
	{
		++Presses;
		if (State == EState::Off)
		{
			LatchYaw = Wrap(ControlYaw);
			LatchPitch = std::isfinite(ControlPitch) ? ControlPitch : 0.f;
		}
		State = EState::Held;
	}

	void Orbit::End(float ViewYaw, float ViewPitch, double T)
	{
		if (State != EState::Held) return;
		State = EState::Returning;
		FromYaw = Wrap(ViewYaw);
		FromPitch = std::isfinite(ViewPitch) ? ViewPitch : LatchPitch;
		ReturnAt = T;
	}

	bool Orbit::Cancel(float& OutYaw, float& OutPitch)
	{
		OutYaw = LatchYaw;
		OutPitch = LatchPitch;
		const bool bWas = State != EState::Off;
		State = EState::Off;
		return bWas;
	}

	bool Orbit::Step(double T, float& OutYaw, float& OutPitch)
	{
		if (State != EState::Returning) return false;
		const float K = static_cast<float>((T - ReturnAt) / ReturnSeconds);
		if (K >= 1.f)
		{
			State = EState::Off;
			OutYaw = LatchYaw;
			OutPitch = LatchPitch;
			return true;
		}
		OutYaw = LerpYaw(FromYaw, LatchYaw, K);
		OutPitch = FromPitch + (LatchPitch - FromPitch) * Ease(K);
		return true;
	}
}
}
