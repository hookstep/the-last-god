// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#pragma once
// each foot of a boss on its own ground. Plain C++ (Tests/LGLegsTests.cpp); LGMardunRuntime.cpp gives it the traces and
// poses the legs (ALGEnemy::PlaceLegs).
//
// What the runs showed. A boss's body hangs from his capsule at one height (the snap's), and his two feet can have
// ground at two heights
//   On s7's path he passes (2.1 cm) (He is not on this rule by default: lg.BossLegs.)
// So each foot goes to its own ground: the foot bone is set up by what its ground rises over the body's sole and the
// knee folds (two-bone IK, thigh, calf, foot); a body on the broken-ground rule (lg.FeetGround) comes down to the LOWER
// foot's ground, where it came down to the higher one before, because the higher foot's knee now folds. The reach is
// that of the lane's own prediction (the run logs, LEG: the Thornwarden 50 cm down
// and 40 up on a leg of 166 cm, hip to ankle never under 0.45 of the leg), as shares of the leg so each body has its
// own. On one flat floor nothing is asked of a leg: the pose is the clip's, to the bit.
//
// Veyr and a later boss are not on it and cannot be: the body they share (SKM_Hollow) draws no legs. None of its 51,034
// vertices is weighted to thigh, calf or foot; the lowest drawn point is the shroud's hem, 14.7 cm over the mesh's base
// (21.4 cm drawn at 1.45), hung from the pelvis and the spine (bossik2 the design notes). Their foot bones can be
// placed and nothing on screen moves; a probe that read those placed bones would pass a body it has not changed.
#include "LGCore/LGFeet.h"

#include <algorithm>
#include <cmath>

namespace LGCore
{
	namespace Legs
	{
		// how far under and over the capsule's foot a foot goes to its ground, as shares of the leg as drawn (thigh and
		// shin: the Thornwarden's 78.95 cm at 2.1 is 165.8, so 49.7 cm down and 39.8 up; Mardun's 91.77 at 2.4 is 220.2:
		// 66 and 53, the down held to the broken-ground rule's 60)
		constexpr float DownShare = 0.30f, UpShare = 0.24f;
		// hip to ankle never under this share of the leg: the knee folds no further
		constexpr float MinFold = 0.45f;
		// a foot comes up onto ground that rises under it at once (within a 60th of a second: a foot is never left in
		// the ground for a frame at 30 or 60 fps) and comes down at the broken-ground rule's own speed
		constexpr float UpPerS = 60.f, DownPerS = Feet::GroundEasePerS;

		// how far the ankle can still come up to the hip (cm) with the hip HipToAnkleCm over it
		inline float FoldRoomCm(float HipToAnkleCm, float LegCm) { return std::max(0.f, HipToAnkleCm - MinFold * LegCm); }

		struct Reach { float DownCm = 0.f, UpCm = 0.f, BendCm = 0.f; };
		// LegCm: thigh and shin; StraightCm: hip to ankle in the body's reference pose; both as drawn
		inline Reach ReachOf(float LegCm, float StraightCm)
		{
			Reach R;
			R.DownCm = std::min(DownShare * LegCm, Feet::GroundDownCm);
			R.UpCm = UpShare * LegCm;
			R.BendCm = FoldRoomCm(StraightCm, LegCm);
			return R;
		}

		// one foot: what a trace down from his hips met at the foot's place among the things that stop his body.
		// Cm: that surface over the capsule's foot (negative: under it; the body's drop is not in it); LiftCm: how far
		// the clip holds this foot's sole over the sole (LGCore::Feet::Lift, from the clip's own bones)
		struct Ground { bool bHit = false; float Cm = 0.f; float LiftCm = 0.f; };

		// a ground he steps on: anything up to UpCm over the capsule's foot, whatever its slope. What stands higher is
		// beside him, as before
		inline bool Steps(const Ground& G, const Reach& R) { return G.bHit && G.Cm <= R.UpCm; }
		// the height a foot goes to (over the capsule's foot)
		inline float ToCm(const Ground& G, const Reach& R) { return std::min(std::max(G.Cm, -R.DownCm), R.UpCm); }

		// the body (cm, 0 or negative): down to the lower foot's ground, never up; never so far that the higher foot's
		// knee would have to fold past its reach; never further than his knees and shins allow (RoomCm,
		// LGCore::Feet::ShinRoomCm); and, as the broken-ground rule has it, never so far that a foot under what he does
		// not step on goes more than TolCm into it
		inline float PelvisCm(const Ground* G, int N, const Reach& R, float RoomCm = 1e9f)
		{
			float Lo = 0.f, Hi = -1e9f;
			bool bAny = false;
			for (int I = 0; I < N; ++I)
			{
				if (!Steps(G[I], R)) continue;
				bAny = true;
				Hi = std::max(Hi, ToCm(G[I], R));
				Lo = std::min(Lo, ToCm(G[I], R));
			}
			if (!bAny) return 0.f;
			float Down = std::min(-Lo, std::max(0.f, RoomCm));
			Down = std::min(Down, std::max(0.f, R.BendCm - Hi));
			for (int I = 0; I < N; ++I)
				if (G[I].bHit && !Steps(G[I], R)) Down = std::min(Down, std::max(0.f, -G[I].Cm + G[I].LiftCm + Feet::TolCm));
			return -Down;
		}

		// one foot: how far up from where the clip has it (cm, 0 or more), the body BodyCm under its capsule (0 or
		// negative). A foot keeps its height in the clip over its own ground, so a stride's lifted foot is set up by
		// as much as a planted one. Never down: a leg does not grow, the body comes down for that (PelvisCm)
		inline float RiseWantCm(const Ground& G, const Reach& R, float BodyCm)
		{
			if (!Steps(G, R)) return 0.f;
			return std::min(std::max(ToCm(G, R) - BodyCm, 0.f), R.BendCm);
		}
		// a frame of it: up at UpPerS, down at DownPerS
		inline float Step(float NowCm, float WantCm, float Dt)
		{
			const float Share = std::min(std::max(Dt * (WantCm > NowCm ? UpPerS : DownPerS), 0.f), 1.f);
			return NowCm + (WantCm - NowCm) * Share;
		}
		// what the placement leaves: the foot's own sole over its ground (negative: in it), UpCm the rise the pose took
		inline float LeftCm(const Ground& G, float BodyCm, float UpCm) { return BodyCm + UpCm - G.Cm; }

		// ---- the measure of a placed foot (the probe: lg.QAFeetProbe, Mardun's summary) ----
		// The probe reads each foot as the measure always has (LGCore::Feet::Foot: the sole less the surface), the
		// sole now the foot's own: the rise the pose took is added to its gap. A foot its leg has set onto what was
		// the side of something beside him, or a prop's top, stands on it now and reads as standing. One the rise did
		// not bring onto it (the knee's fold ran out) is still beside it, and is read as it was before: the measure of
		// placed feet never reads further off the floor than the measure of the same feet unplaced
		// (Tests/LGLegsTests.cpp). A foot not set up reads as before, to the bit
		constexpr float SetCm = 0.5f;
		inline Feet::Foot Placed(const Feet::Foot& F, float UpCm, float WalkableZ)
		{
			Feet::Foot P = F;
			if (!P.bHit || UpCm <= 0.f) return P;
			const bool bOn = F.GapCm + UpCm >= -SetCm;
			if (!bOn && Feet::KindOf(F, WalkableZ) != Feet::EKind::Floor) return P;
			P.GapCm += UpCm;
			if (bOn) P.NormalZ = std::max(P.NormalZ, WalkableZ);
			return P;
		}
	}
}
