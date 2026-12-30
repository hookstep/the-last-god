// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Traversal physics: jump with a held boost, Ember Step, Cinder Drift,
// coyote time, the hang of air moves, Starfall's plunge and soft/hard landings. One vertical body, metres and seconds.
// ALGCharacter runs this for Arin's vertical while CharacterMovement keeps collision and walking.
#pragma once

#include "LGCoreTypes.h"

namespace LGCore
{
	struct AirBody
	{
		double Y = 0, Vy = 0;
		bool bGrounded = true;
		double AirTime = 0;
		int Jumps = 0;
		double HoldLeft = 0, PeakY = 0, SinceGround = 0;
		bool bGliding = false;
	};

	struct AirInput
	{
		bool bHeld = false;   // the jump button is still down from the take-off (a higher jump)
		bool bGlide = false;  // Space held after an in-air press: Cinder Drift once falling
		bool bHang = false;   // an air move is playing (gravity x AirMoveGravity)
		double Plunge = 0;    // Starfall: fall at this speed
		double* Stamina = nullptr; // drained by gliding
	};

	struct Landing { bool bLanded = false; double Fall = 0, Speed = 0; bool bHard = false; };

	inline bool CanJump(const AirBody& B, const Tuning& K) { return B.bGrounded || (B.Jumps == 0 && B.SinceGround <= K.Coyote); }
	inline bool CanDoubleJump(const AirBody& B, const Tuning& K) { return !B.bGrounded && B.Jumps < 2 && B.AirTime >= K.DoubleAfter; }
	void Jump(AirBody& B, const Tuning& K);
	void DoubleJump(AirBody& B, const Tuning& K);
	// One vertical step against the ground height under the feet. Returns a landing on the frame the feet touch down.
	Landing StepAir(AirBody& B, double Dt, double Ground, const AirInput& In, const Tuning& K);
	// Horizontal steering in the air: momentum kept, the stick accelerates toward its direction up to AirMax (or the
	// glide speed), anything faster (a sprint jump) bleeds off slowly. Vx/Vz in m/s; InX/InZ the stick (-1..1).
	void SteerAir(double& Vx, double& Vz, double InX, double InZ, double Dt, bool bGliding, const Tuning& K);
	inline double ApexOf(double Speed, double Gravity) { return Speed * Speed / (2 * Gravity); }
}
