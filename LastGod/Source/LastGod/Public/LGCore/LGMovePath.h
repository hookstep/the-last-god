// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Where the head of a blade is at any moment of a move. Gameplay sweeps the chain from the hand to the head and the
// renderer draws the same chain: what you see is what hits
#pragma once

#include "LGCoreTypes.h"

namespace LGCore
{
	// The chain flies out over the startup, holds its reach through the active window and is drawn back after it.
	// Returns false while the brand is in the hand. Position is in move space (metres, +X left, +Y up, +Z forward).
	// Before a plunge (Starfall) touches down both blades are held at full reach overhead.
	bool HeadAt(const MoveSpec& Move, int HeadIndex, double T, const MoveState* State, Vec3& Out);

	// Body turn in degrees for spinning moves (a captured curve, a constant rate, or N smooth turns).
	double SpinAngle(const MoveSpec& Move, double T);
	// ... including a held loop's wind-down to the next whole turn after its release.
	double SpinDeg(const MoveSpec& Move, double T, const MoveState* State);
	// Which sweep a head is on: a held loop strikes a foe once per turn per brand, anything else once per brand.
	int PassOf(const MoveSpec& Move, int HeadIndex, double T, const MoveState* State);

	struct SegmentHit { double D = 0; Vec3 Point; };
	// Ground-plane distance from (Px, Pz) to segment A-B, and the closest point (with its interpolated height).
	SegmentHit SegmentDistance(double Px, double Pz, const Vec3& A, const Vec3& B);

	inline double Clamp01(double V) { return V < 0 ? 0 : V > 1 ? 1 : V; }
	inline double Smooth(double U) { U = Clamp01(U); return U * U * (3 - 2 * U); }
	inline double EaseIn(double U) { U = Clamp01(U); return U * U; }

	constexpr double SlamLead = 0.12;
}
