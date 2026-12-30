// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGAirCore.h"

#include <algorithm>
#include <cmath>

namespace LGCore
{
	void Jump(AirBody& B, const Tuning& K)
	{
		B.Vy = K.JumpSpeed;
		B.bGrounded = false;
		B.Jumps = 1;
		B.HoldLeft = K.HoldTime;
		B.AirTime = 0;
		B.PeakY = B.Y;
		B.bGliding = false;
	}

	void DoubleJump(AirBody& B, const Tuning& K)
	{
		B.Vy = K.DoubleSpeed;
		B.Jumps = 2;
		B.HoldLeft = 0;
		B.bGliding = false;
	}

	Landing StepAir(AirBody& B, double Dt, double Ground, const AirInput& In, const Tuning& K)
	{
		if (B.bGrounded)
		{
			B.SinceGround = 0;
			if (Ground < B.Y - K.StepDown)
			{
				// walked off a ledge: fall, but a jump is still allowed for the coyote window
				B.bGrounded = false;
				B.Jumps = 0;
				B.Vy = 0;
				B.AirTime = 0;
				B.PeakY = B.Y;
			}
			else
			{
				B.Y = Ground;
				B.Vy = 0;
				return {};
			}
		}
		B.AirTime += Dt;
		B.SinceGround += Dt;
		// a tap keeps the 1.6 m apex; holding on gets the lighter gravity until HoldLeft runs out
		B.HoldLeft = In.bHeld ? std::max(0.0, B.HoldLeft - Dt) : 0;
		const bool bBoosted = B.Jumps == 1 && B.HoldLeft > 0 && B.AirTime >= K.HoldFrom;
		const bool bEnough = In.Stamina ? *In.Stamina >= (B.bGliding ? 0.01 : K.GlideMinStamina) : true;
		const bool bGlide = In.Plunge <= 0 && In.bGlide && B.Vy < -1 && B.AirTime >= K.GlideAfter && bEnough;
		B.bGliding = bGlide;
		if (In.Plunge > 0) B.Vy = -In.Plunge;
		else if (bGlide)
		{
			B.Vy += (-K.GlideFall - B.Vy) * std::min(1.0, Dt * K.GlideEase);
			if (In.Stamina) *In.Stamina = std::max(0.0, *In.Stamina - K.GlideDrain * Dt);
		}
		else
		{
			double G = B.Vy > 0 ? K.GravityRise * (bBoosted ? K.HoldGravity : 1) : K.GravityFall;
			if (In.bHang) G *= K.AirMoveGravity;
			// exact under constant gravity, so the apex does not depend on the frame rate
			const double V0 = B.Vy;
			B.Vy = std::max(-K.Terminal, V0 - G * Dt);
			B.Y += (V0 + B.Vy) * 0.5 * Dt;
		}
		if (In.Plunge > 0 || bGlide) B.Y += B.Vy * Dt;
		B.PeakY = std::max(B.PeakY, B.Y);
		if (B.Y <= Ground && B.Vy <= 0)
		{
			Landing L{ true, B.PeakY - Ground, -B.Vy, false };
			L.bHard = L.Fall >= K.HardLanding;
			B.Y = Ground;
			B.Vy = 0;
			B.bGrounded = true;
			B.Jumps = 0;
			B.bGliding = false;
			B.SinceGround = 0;
			return L;
		}
		return {};
	}

	void SteerAir(double& Vx, double& Vz, double InX, double InZ, double Dt, bool bGliding, const Tuning& K)
	{
		const double Max = bGliding ? K.GlideSpeed : K.AirMax, Mag = std::min(1.0, std::hypot(InX, InZ));
		const double Len = std::max(1.0, std::hypot(InX, InZ));
		const double Tx = Mag > 0.05 ? InX / Len * Max : Vx, Tz = Mag > 0.05 ? InZ / Len * Max : Vz;
		const double Dx = Tx - Vx, Dz = Tz - Vz, D = std::hypot(Dx, Dz), Step = std::min(D, K.AirAccel * Dt * (Mag > 0.05 ? 1 : 0.4));
		if (D > 1e-6)
		{
			Vx += Dx / D * Step;
			Vz += Dz / D * Step;
		}
		const double Speed = std::hypot(Vx, Vz), Cap = std::max(Max, Speed - K.AirDrag * Dt);
		if (Speed > Cap)
		{
			Vx *= Cap / Speed;
			Vz *= Cap / Speed;
		}
	}
}
