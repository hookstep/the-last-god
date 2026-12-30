// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGStage.h"

#include <algorithm>
#include <cmath>

namespace LGCore
{
	namespace Stage
	{
		int FocalLine(const std::vector<FLineWho>& Lines)
		{
			for (size_t I = 0; I < Lines.size(); ++I)
				if (Lines[I].bBody && !Lines[I].Speaker.empty() && Lines[I].Speaker != "Arin") return static_cast<int>(I);
			return -1;
		}

		float YawTo(double Dx, double Dy)
		{
			if (std::fabs(Dx) < 1e-9 && std::fabs(Dy) < 1e-9) return 0.f;
			return static_cast<float>(std::atan2(Dy, Dx) * 180.0 / 3.14159265358979323846);
		}

		float YawOff(float From, float To)
		{
			float D = std::fmod(To - From, 360.f);
			if (D > 180.f) D -= 360.f;
			if (D <= -180.f) D += 360.f;
			return std::fabs(D);
		}

		float WalkIn(bool bFoe, bool bHasData, double DataMetres, double ClearMetres)
		{
			const double Want = bHasData ? std::max(0.0, DataMetres) : (bFoe ? WalkInMetres : 0.0);
			const double M = std::min(Want, std::max(0.0, ClearMetres));
			return M < WalkInMinMetres ? 0.f : static_cast<float>(M);
		}

		bool InFrame(float X, float Y, float Margin)
		{
			const float L = 1.f - Margin;
			return std::fabs(X) <= L && std::fabs(Y) <= L;
		}

		bool StartPasses(bool bHasFocal, float YawOffDeg, bool bFocalInFrame)
		{
			if (!bHasFocal) return true;
			return YawOffDeg <= FaceToleranceDeg && bFocalInFrame;
		}

		float MarkerHideMetres(bool bUse, double ReachMetres)
		{
			if (!bUse) return MarkerHideReachMetres;
			return static_cast<float>(std::max(0.5, ReachMetres - MarkerHideUseSlackMetres));
		}

		bool PlaceOk(bool bTrigger, double TriggerReachMetres, double MovedMetres, bool bWhy)
		{
			return bWhy || (bTrigger && MovedMetres <= TriggerReachMetres + PlaceSlackMetres + 1e-3);
		}

		bool AirHeadInFrame(bool bProjected, float X, float Y)
		{
			return bProjected && InFrame(X, Y, AirFrameMargin);
		}

		float AirTilt(bool bProjected, float X, float Y, float TanV)
		{
			if (AirHeadInFrame(bProjected, X, Y) || TanV <= 0.f) return 0.f;
			// (behind the lens or past the top: the most it may; under the frame, down)
			if (!bProjected) return AirTiltMaxDeg;
			const double Have = std::atan(static_cast<double>(Y) * TanV), Want = std::atan(static_cast<double>(AirHeadWantY) * TanV);
			const float Deg = static_cast<float>((Have - Want) * 180.0 / 3.14159265358979323846);
			return std::max(-AirTiltMaxDeg, std::min(AirTiltMaxDeg, Deg));
		}
	}
}
