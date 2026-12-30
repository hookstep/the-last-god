// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGMovePath.h"

#include <cmath>
#include <limits>

namespace LGCore
{
	namespace
	{
		constexpr double Pi = 3.14159265358979323846;
		inline double Rad(double Deg) { return Deg * Pi / 180.0; }
		inline Vec3 At(double Deg, double R, double Y) { return Vec3{ std::sin(Rad(Deg)) * R, Y, std::cos(Rad(Deg)) * R }; }
		inline double Max(double A, double B) { return A > B ? A : B; }
		// halves go up. std::round takes a negative half down
		inline double JsRound(double V) { return std::floor(V + 0.5); }
	}

	double SpinAngle(const MoveSpec& Move, double T)
	{
		if (!Move.SpinCurve.empty())
		{
			const auto& C = Move.SpinCurve;
			if (T <= C[0].first) return C[0].second;
			for (size_t K = 1; K < C.size(); ++K)
				if (T <= C[K].first) return C[K - 1].second + (C[K].second - C[K - 1].second) * (T - C[K - 1].first) / (C[K].first - C[K - 1].first);
			return JsRound(C.back().second / 360.0) * 360.0;
		}
		if (Move.SpinRate != 0) return Max(0, T - Move.SpinFrom) * Move.SpinRate * 360.0;
		if (Move.SpinTurns != 0) return Smooth((T - Move.SpinFrom) / (Move.SpinTo - Move.SpinFrom)) * Move.SpinTurns * 360.0;
		return 0;
	}

	double SpinDeg(const MoveSpec& Move, double T, const MoveState* State)
	{
		if (!State || !State->bReleased) return SpinAngle(Move, T);
		return State->Turn0 + (State->EndTurn - State->Turn0) * Smooth((T - State->ReleasedAt) / Move.Recovery);
	}

	int PassOf(const MoveSpec& Move, int HeadIndex, double T, const MoveState* State)
	{
		if (!Move.bLoop) return HeadIndex;
		return HeadIndex * 100 + static_cast<int>(std::floor((SpinDeg(Move, T, State) + Move.Heads[HeadIndex].Phase + 360.0) / 360.0));
	}

	bool HeadAt(const MoveSpec& Move, int HeadIndex, double T, const MoveState* State, Vec3& Out)
	{
		if (HeadIndex < 0 || HeadIndex >= static_cast<int>(Move.Heads.size())) return false;
		const HeadSpec& P = Move.Heads[HeadIndex];
		const double Inf = std::numeric_limits<double>::infinity();
		double F0 = P.FlyStart >= 0 ? P.FlyStart : Move.FlyStart, F1 = P.FlyEnd >= 0 ? P.FlyEnd : Move.FlyEnd;
		double A0 = P.ActiveStart >= 0 ? P.ActiveStart : Move.Startup, A1 = P.ActiveEnd >= 0 ? P.ActiveEnd : Move.Startup + Move.Active;
		double Hold = A1;
		if (State && State->bReleased)
		{
			A1 = Hold = State->ReleasedAt;
			F1 = State->ReleasedAt + Move.Recovery;
		}
		if (Move.Plunge > 0)
		{
			A1 = Move.Startup + 0.18;
			Hold = (State && State->bLanded) ? State->LandT : Inf;
			F1 = Hold + 0.3;
		}
		if (T <= F0 || T >= F1) return false;
		const double Ext0 = Smooth((T - F0) / Max(1e-3, A0 - F0));
		// (no end yet: held at full reach until touchdown)
		const double Back = std::isinf(Hold) ? 0.0 : Smooth((T - Hold) / Max(1e-3, F1 - Hold));
		const double U = Clamp01((T - A0) / (A1 - A0)), Ext = Ext0 * (1 - Back), R = P.Inner + (P.Reach - P.Inner) * Ext;
		switch (P.Kind)
		{
		case EPathKind::Arc:
			Out = At(P.From + (P.To - P.From) * (Smooth(U) + 0.15 * Back), R, P.Y0 + (P.Y1 - P.Y0) * U);
			return true;
		case EPathKind::Slam:
		{
			const double Over = (T - (A0 - SlamLead)) / SlamLead, Mid = Max(P.From, 60.0);
			const double Deg = Over < 1 ? P.From + (Mid - P.From) * EaseIn(Over) : Mid + (P.To - Mid) * Clamp01((T - A0) / (A1 - A0));
			const double Th = Rad(Deg);
			const double Paid = Smooth((Deg - P.From) / Max(1.0, Mid - P.From)), Len = (P.Inner + (R - P.Inner) * Paid) * (1 - Back * 0.4);
			Out = Vec3{ P.Side, Max(0.06, P.Pivot + std::cos(Th) * Len), std::sin(Th) * Len };
			return true;
		}
		case EPathKind::Rise:
		{
			const double Th = Rad(P.From + (P.To - P.From) * Smooth(U));
			Out = Vec3{ P.Side, Max(0.06, P.Pivot + std::cos(Th) * R), std::sin(Th) * R };
			return true;
		}
		case EPathKind::Thrust:
			Out = At(P.Angle, R, P.Y0);
			return true;
		case EPathKind::Spin:
			Out = At(SpinDeg(Move, T, State) + P.Phase, R, P.Y0 + std::sin(T * 9) * 0.1);
			return true;
		case EPathKind::SpinRise:
			Out = At(SpinDeg(Move, T, State) + P.Phase, R, P.Y0 + (P.Y1 - P.Y0) * Smooth(U));
			return true;
		case EPathKind::None:
			break;
		}
		return false;
	}

	SegmentHit SegmentDistance(double Px, double Pz, const Vec3& A, const Vec3& B)
	{
		const double Vx = B.X - A.X, Vz = B.Z - A.Z, L = Vx * Vx + Vz * Vz;
		const double T = L > 1e-8 ? Clamp01(((Px - A.X) * Vx + (Pz - A.Z) * Vz) / L) : 0;
		SegmentHit H;
		H.D = std::hypot(Px - A.X - Vx * T, Pz - A.Z - Vz * T);
		H.Point = Vec3{ A.X + Vx * T, A.Y + (B.Y - A.Y) * T, A.Z + Vz * T };
		return H;
	}
}
