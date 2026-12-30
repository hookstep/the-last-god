// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Part 13: Arin on one knee before the Girl (scenes Girl, Mend, Hand). Engine-free, so Tests/LGKneelTests.cpp holds it.
// Before: a clip of a man bent over his work lay on him, and four scenes were spoken by the top of a head. Now the body below
// the arms is set by these numbers (FLGAnimProxy::ApplyKneel): he sits back on the heel of his right leg, its knee and its
// instep on the ground, the left foot flat before him with its knee up, the back upright, the head free to look at her.
// All of it in the body's own space: y before him, z up, the ground at 0, in the skeleton's own units (cm of an unscaled body).
#pragma once

#include <algorithm>
#include <cmath>
#include <string>

namespace LGCore
{
namespace Kneel
{
	struct FNumbers
	{
		float HipShare = 0.62f;     // the hips over the ground, as a share of the thigh's length: he sits back on his heel
		float KneeUp = 7.f;         // the middle of the knee that is down, and of the ankle whose instep lies on the ground
		float InstepUp = 8.5f;
		float FrontShare = 0.75f;   // the front ankle before the hips, a share of the thigh
		float Ahead = 10.f;         // the hips before the place he was put on: his eyes come 0.36 m before it, as the scenes count
		float FootOut = 11.f, KneeOut = 3.f; // each leg out from its hip, so that a pot has room between them
		float Lean = 14.f, MendLean = 42.f;  // degrees the back leans forward: speaking; bent to the pot
		float PelvisShare = 0.3f;   // of the lean in the hips, the rest in the back
		float HeadMost = 50.f;      // degrees the head may turn from where the back points it
		float LookDown = 26.f;      // "down": his eyes go to the ground between them
		float Breath = 0.9f, BreathS = 4.2f; // degrees the chest rises, and a breath's seconds
		float Swallow = 5.f, SwallowS = 0.7f; // a swallow: the head dips once and comes back
		// a pot still in his hands stands on the ground before him, between his legs, under both hands (metres from his place);
		// the pot he mends stands there too (ch13_data.py, scene_mend)
		float PotAheadM = 0.6f, PotHalfWideM = 0.13f, PotHandsUpM = 0.2f;
		float OutS = 0.4f;          // he is up again so soon after a scene
	};

	// hips, both knees and both ankles, seen from his side (y, z)
	struct FLegs { float HipY, HipZ, DownKneeY, DownKneeZ, DownAnkleY, DownAnkleZ, FrontAnkleY, FrontAnkleZ, FrontKneeY, FrontKneeZ; };

	inline FLegs Legs(float Thigh, float Shin, float AnkleUp, const FNumbers& N = FNumbers())
	{
		FLegs L{};
		L.HipY = N.Ahead;
		L.HipZ = N.HipShare * Thigh;
		// the leg that is down: the thigh falls forward to the knee on the ground, the shin lies back along it
		L.DownKneeZ = N.KneeUp;
		L.DownKneeY = L.HipY + std::sqrt(std::max(0.f, Thigh * Thigh - (L.HipZ - N.KneeUp) * (L.HipZ - N.KneeUp)));
		L.DownAnkleZ = N.InstepUp;
		L.DownAnkleY = L.DownKneeY - std::sqrt(std::max(0.f, Shin * Shin - (N.InstepUp - N.KneeUp) * (N.InstepUp - N.KneeUp)));
		// the leg in front: the foot flat, the knee where the two bones meet above it
		L.FrontAnkleY = L.HipY + N.FrontShare * Thigh;
		L.FrontAnkleZ = AnkleUp;
		const float Dy = L.FrontAnkleY - L.HipY, Dz = L.FrontAnkleZ - L.HipZ, D = std::sqrt(Dy * Dy + Dz * Dz);
		const float A = (Thigh * Thigh - Shin * Shin + D * D) / (2.f * D), H = std::sqrt(std::max(0.f, Thigh * Thigh - A * A));
		L.FrontKneeY = L.HipY + (Dy * A - Dz * H) / D;
		L.FrontKneeZ = L.HipZ + (Dz * A + Dy * H) / D;
		return L;
	}

	// what a word of the chapter ({"pose": ...}) makes of him. "hand", "swallow", "down" and "up" leave the body as it is
	struct FState { bool bKneels = false, bMends = false, bDown = false, bHand = false; };
	inline bool Say(FState& S, const std::string& Word)
	{
		if (Word == "swallow") return S.bKneels;
		if (Word == "down") { S.bDown = S.bKneels; return S.bKneels; }
		if (Word == "up") { S.bDown = false; return S.bKneels; } // (his eyes come up again, and an open hand stays open)
		if (Word == "hand") { S.bHand = true; return true; }
		S.bHand = S.bDown = false;
		S.bMends = Word == "mend";
		S.bKneels = S.bMends || Word == "kneel";
		return S.bKneels || Word == "stand";
	}
	// degrees forward: his back, and his head on top of looking at her (a nod down is more)
	inline float Lean(const FState& S, const FNumbers& N = FNumbers()) { return S.bMends ? N.MendLean : N.Lean; }
	inline float Nod(const FState& S, float SinceSwallow, const FNumbers& N = FNumbers())
	{
		const float Dip = SinceSwallow >= 0.f && SinceSwallow < N.SwallowS ? N.Swallow * std::sin(3.14159265f * SinceSwallow / N.SwallowS) : 0.f;
		return (S.bDown && !S.bMends ? N.LookDown : 0.f) + Dip;
	}
	inline float Breath(float T, const FNumbers& N = FNumbers()) { return N.Breath * std::sin(2.f * 3.14159265f * T / N.BreathS); }
}
}
