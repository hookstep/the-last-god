// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#pragma once
// a body that draws no legs is measured by what it does draw, the hem of its shroud against the ground under it. Plain
// C++ (Tests/LGHemTests.cpp); LGMardunRuntime.cpp gives it the bones and the traces (ALGEnemy::HemSee),
// Tools/mardun_gate.py judges its summary.
//
// Why. Veyr and a later boss wear SKM_Hollow, and that mesh draws no legs: none of its 51,034 vertices is weighted to a
// thigh, a calf or a foot, and its foot bones are in no LOD's active bones (bossik2). Case 14b's feet number for Veyr
// is of two bones nobody sees.
//
// What is drawn down there. Six tatters hang from the pelvis and the spine, each on its own chain of cloth bones, and the
// lowest vertex of each is weighted 1.0 to its chain's last bone: a point that goes exactly where that bone goes. (The
// sleeves' cloth, which goes where the arms go, and four short tatters on the hips, 54.6 cm up, are left out.) They are
// the mesh's own vertices (Tools/hem_points.py reads them from the mesh's FBX; Tests/hem_points_test.py finds each one,
// bit for bit, in the game's SKM_Hollow.uasset). In the reference pose the lowest stands 14.7 cm over the sole (21.4 cm
// as Veyr is drawn, at 1.45; 18.4 as a later boss is, at 1.25).
//
// What the body's own clips do with them (offline, the clips' FBX through these six points, Veyr's 1.45; no engine run
// has measured it yet): the cloth bones are keyed, the pelvis rides 11-92 cm under the reference pose's, and on a FLAT
// floor the lowest tatter is under the floor on every frame of the ready stance (A_Hollow_Idle: 6.7-24.8 cm), on 60% of
// the strike's (Swing1: up to 35.5) and every frame of the heavy's (Swing3: 23.8-70.1). That is how this body has always
// looked on a flat floor, and no ground does it. So two numbers are judged, both of the hem as it is drawn that frame:
//   a float  the lowest tatter's clearance over the ground under it. Over the reference pose's own (RestCm) and the
//            gate's line (TolCm, as the feet's) the whole hem hangs in the air: FloatCm.
//   a sink   how far the ground takes a tatter in, past what the pose itself puts under the body's own sole plane
//            (GroundInCm: on a flat floor at his sole it is 0 whatever the clip does). Over TolCm it is the ground's.
// The drawn sink (DrawnInCm, the pose's share with it) and the pose's own (PoseInCm) are kept and logged beside them,
// not judged: a run shows what the clips do, and whoever reads it can judge that too.
// The ground under a tatter is what the feet's is (LGCore::Feet::KindOf): what stops his body and a body can stand on;
// the side of a rock beside him is not his ground, nor a top more than PropCm over his sole unless every tatter is over
// one.
#include "LGCore/LGFeet.h"
#include "LGCore/LGRuleWord.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

namespace LGCore
{
	namespace Hem
	{
		// one hem point: the bone it is weighted 1.0 to, and where the vertex is in the mesh's space in the reference pose
		// (cm at a scale of 1; +Y the front, +X the left, Z up: the engine's, the FBX's with y turned)
		struct Point { const char* Bone; float X, Y, Z; };
		struct Body { const char* Mesh; int N; const Point* Points; };

		// SKM_Hollow (Veyr, a later boss): the lowest vertex of each of the six tatters hung from the pelvis and the spine
		// (the front, the two front sides, the two back sides, the back). Tools/hem_points.py prints these lines, each
		// number the vertex's own 32-bit float
		constexpr int MaxPoints = 6;
		constexpr Point HollowPoints[MaxPoints] = {
			{ "pelvis_cloth_fr_03", -0.304903805f, 16.9280739f, 14.7360134f },
			{ "spine_cloth_fr_l_04", 14.6513014f, 26.5728397f, 16.2825089f },
			{ "spine_cloth_fr_r_04", -14.6513014f, 26.5728397f, 16.2825089f },
			{ "spine_cloth_bk_l_04", 21.3390446f, -28.5467682f, 26.0517311f },
			{ "spine_cloth_bk_r_04", -21.3390446f, -28.5467682f, 26.0517311f },
			{ "pelvis_cloth_bk_03", 0.304903805f, -19.7264748f, 31.4220676f },
		};
		constexpr Body Bodies[] = { { "SKM_Hollow", MaxPoints, HollowPoints } };

		// the hem points of a mesh by its asset's name (in any spelling: LGCore/LGRuleWord.h); null: none are known for it (its
		// hem is not measured)
		inline const Body* BodyFor(const char* Mesh)
		{
			for (const Body& B : Bodies)
				if (Mesh && SameWord(Mesh, B.Mesh)) return &B;
			return nullptr;
		}

		// the lowest hem point over the sole in the reference pose, as drawn (Veyr 21.4 cm, a later boss 18.4)
		inline float RestCm(const Body& B, float Scale)
		{
			float Lo = 1e9f;
			for (int I = 0; I < B.N; ++I) Lo = std::min(Lo, B.Points[I].Z);
			return B.N > 0 ? Lo * Scale : 0.f;
		}

		// the gate's line, the feet's own; and the float's: the gap the reference pose itself shows, and the line
		constexpr float TolCm = Feet::TolCm;
		inline float FloatCm(float Rest) { return Rest + TolCm; }

		// one hem point on one frame. OverSoleCm: the point as drawn over the body's own sole plane (the capsule's foot
		// with the body's drop; negative: the pose has it under that plane). bHit, GroundCm, NormalZ: what a trace down
		// from his hips met at the point's place among the things that stop his body, its top over the sole plane
		// (negative: under it), and how steep it is there
		struct Seen { bool bHit = false; float OverSoleCm = 0.f, GroundCm = 0.f, NormalZ = 1.f; };

		inline Feet::EKind KindOf(const Seen& S, float WalkableZ) { return Feet::KindOf(Feet::Foot{ S.bHit, -S.GroundCm, S.NormalZ }, WalkableZ); }
		// the point's clearance over the ground under it (negative: that far in it), and what the pose alone puts under
		// the sole plane
		inline float ClearCm(const Seen& S) { return S.OverSoleCm - S.GroundCm; }
		inline float PoseInCm(const Seen& S) { return std::max(0.f, -S.OverSoleCm); }
		// how far the ground takes the point in past the pose's own: 0 on a flat floor at his sole, whatever the clip does
		inline float GroundInCm(const Seen& S) { return std::max(0.f, std::max(0.f, -ClearCm(S)) - PoseInCm(S)); }

		// one frame's reading. bNoGround: no point has ground of its own (nothing under them, or only the sides of what is
		// beside him). LowCm: the lowest clearance (the float; negative: the hem is in the ground by that, the pose's share
		// with it); GroundInCm: the deepest any point is in past the pose's own (the sink); DrawnInCm: the deepest any is
		// in as drawn; PoseInCm: the deepest the pose alone has any point under the sole plane. LowBy, InBy: the points
		// that set the float and the sink (-1 none)
		struct Measure { bool bNoGround = true; float LowCm = 0.f, GroundInCm = 0.f, DrawnInCm = 0.f, PoseInCm = 0.f; int LowBy = -1, InBy = -1; };
		// RestCm (0 or more): the float is read as the reference pose would hang the hem, RestCm plus how far the ground
		// under the judged points lies under his sole plane at the nearest of them. b37 (this measure as first written, the
		// float the drawn tatter's clearance): a later boss 41.9 cm and Veyr 49.5-57.8 cm "over" on a flat floor were each the
		// stagger clip's own lift of the front tatter (the pose 68.9 cm over her sole there); a clip's swing of the cloth is
		// not a body held up. Without RestCm (below 0) the float is the drawn clearance, as before
		inline Measure Read(const Seen* Points, int N, float WalkableZ, float RestCm = -1.f)
		{
			Measure M;
			// (a top more than PropCm over his sole is beside him; it is his ground only when no point has a floor)
			bool bFloor = false;
			for (int I = 0; I < N; ++I) bFloor = bFloor || KindOf(Points[I], WalkableZ) == Feet::EKind::Floor;
			float Low = 1e9f, In = 0.f, Gap = 1e9f;
			for (int I = 0; I < N; ++I)
			{
				M.PoseInCm = std::max(M.PoseInCm, PoseInCm(Points[I]));
				const Feet::EKind K = KindOf(Points[I], WalkableZ);
				if (K != Feet::EKind::Floor && !(K == Feet::EKind::Prop && !bFloor)) continue;
				const float C = ClearCm(Points[I]);
				if (RestCm >= 0.f ? -Points[I].GroundCm < Gap : C < Low) { Gap = std::min(Gap, -Points[I].GroundCm); M.LowBy = I; }
				Low = std::min(Low, C);
				const float G = GroundInCm(Points[I]);
				if (G > In) { In = G; M.InBy = I; }
			}
			M.bNoGround = M.LowBy < 0;
			if (M.bNoGround) return M;
			M.LowCm = RestCm >= 0.f ? RestCm + Gap : Low;
			M.GroundInCm = In;
			M.DrawnInCm = std::max(0.f, -Low);
			return M;
		}

		// (veyrsink, b39): where the body of a shroud stands. Its capsule stands on the highest thing under its foot;
		// the hem hangs 25-52 cm out from his axis, over ground the capsule does not touch (Veyr beside the Chapter I
		// snow hill and the mossy rocks, a tatter 16-54 cm into them past his clip's own pose, 50 and 72 grounded
		// frames off). The old snap, read from foot bones this body does not draw, also took the body 13-25 cm down.
		// The body is raised or lowered, at most LiftMaxCm, so that his sole plane is on the highest ground under the
		// hem: no point is then in its ground past what the pose itself puts under his sole, at most MaxCm. Points over
		// a side (a rock face beside him) are not his ground. The rise is from the capsule's foot: DropCm is the body's
		// offset as the points were read (their sole plane includes it), so the answer does not depend on it
		constexpr float LiftMaxCm = 45.f;
		inline float LiftCm(const Seen* Points, int N, float WalkableZ, float DropCm)
		{
			// (a walkable top more than PropCm over his sole beside a floor point is a rock he stands next to, not his
			// ground: counting it raised Veyr 45 cm with every tatter then 48-94 cm over the terrain. As in Read) (each
			// point is judged from the capsule's foot, not from the sole the drop has moved: judged from the moved
			// sole, a raise of R let a rock top R + PropCm up count as floor, and the raise climbed to the cap)
			auto FromFoot = [&](int I) { Seen A = Points[I]; A.GroundCm += DropCm; return A; };
			bool bFloor = false;
			for (int I = 0; I < N; ++I) bFloor = bFloor || (Points[I].bHit && KindOf(FromFoot(I), WalkableZ) == Feet::EKind::Floor);
			float Need = -1e9f;
			for (int I = 0; I < N; ++I)
			{
				const Seen A = FromFoot(I);
				const Feet::EKind K = KindOf(A, WalkableZ);
				if (!A.bHit || (K != Feet::EKind::Floor && !(K == Feet::EKind::Prop && !bFloor))) continue;
				// (the sole plane on the highest ground under the hem: no point is then in its ground past what the pose itself
				// puts under the sole, and the point over that ground hangs at its own height over it, no float)
				Need = std::max(Need, A.GroundCm);
			}
			// (raised only: the hem 50.5 and 72.2 cm over the ground with his capsule held up on the snow hill's and the
			// embankment's rim, every point over lower ground. So the body also comes down, as far as LiftMaxCm, until the
			// point over the highest ground is at it; with no point over ground of its own, the capsule's height)
			return Need < -1e8f ? 0.f : std::min(std::max(Need, -LiftMaxCm), LiftMaxCm);
		}

		// is this frame off: on the ground the hem floats (the lowest tatter over FloatCm) or the ground has a tatter in
		// past the pose's own by more than TolCm
		inline bool Floats(const Measure& M, float Float) { return !M.bNoGround && M.LowCm > Float; }
		inline bool Sunk(const Measure& M) { return !M.bNoGround && M.GroundInCm > TolCm; }

		// a fight's hem, frame by frame, as the feet's probe counts (LGCore::MardunFight::Probe::Frame): the float on the
		// frames he stands on the ground on his feet (not the dive, the air, a leap, held or lying), the sink on every frame
		// but the dive's
		struct Probe
		{
			int Frames = 0, GroundFrames = 0, OffFrames = 0, NoGroundFrames = 0;
			float MaxOverCm = 0.f, MaxInCm = 0.f, DrawnMaxInCm = 0.f, PoseMaxInCm = 0.f;
			std::string MaxWhat;
			// true when this frame is off (a grounded frame that floats or is sunk)
			bool Frame(const Measure& M, float Float, bool bDive, bool bAir, const std::string& What)
			{
				++Frames;
				if (bDive) return false;
				PoseMaxInCm = std::max(PoseMaxInCm, M.PoseInCm);
				if (M.bNoGround) { ++NoGroundFrames; return false; }
				MaxInCm = std::max(MaxInCm, M.GroundInCm);
				DrawnMaxInCm = std::max(DrawnMaxInCm, M.DrawnInCm);
				if (bAir) return false;
				++GroundFrames;
				if (M.LowCm > MaxOverCm) { MaxOverCm = M.LowCm; if (!What.empty()) MaxWhat = What; }
				const bool bOff = Floats(M, Float) || Sunk(M);
				if (bOff) ++OffFrames;
				return bOff;
			}
		};

		// the summary's counts (the line ALGEnemy logs after "FeetProbe: <boss> hem summary "; Tools/mardun_gate.py reads it)
		inline std::string Counts(const Probe& P, float Rest)
		{
			char B[400];
			std::snprintf(B, sizeof B, "frames=%d ground_frames=%d hem_max_over_cm=%.1f hem_max_in_cm=%.1f hem_off_frames=%d drawn_max_in_cm=%.1f pose_max_in_cm=%.1f rest_cm=%.1f float_cm=%.1f no_ground_frames=%d worst=%s",
				P.Frames, P.GroundFrames, P.MaxOverCm, P.MaxInCm, P.OffFrames, P.DrawnMaxInCm, P.PoseMaxInCm, Rest, FloatCm(Rest), P.NoGroundFrames, P.MaxWhat.empty() ? "-" : P.MaxWhat.c_str());
			return B;
		}

		// the gate's verdict on one attempt, empty when it passes (Tools/mardun_gate.py hem_why says the same)
		inline std::string Verdict(const Probe& P, float Rest)
		{
			std::string Why;
			char B[200];
			if (P.MaxOverCm > FloatCm(Rest))
			{
				std::snprintf(B, sizeof B, "the hem %.1f cm over the ground (%.1f at most: %.1f in the reference pose and %.0f)", P.MaxOverCm, FloatCm(Rest), Rest, TolCm);
				Why += B;
			}
			if (P.MaxInCm > TolCm)
			{
				std::snprintf(B, sizeof B, "%sthe ground has the hem %.1f cm in past the pose's own (%.0f at most)", Why.empty() ? "" : "; ", P.MaxInCm, TolCm);
				Why += B;
			}
			if (P.OffFrames > 0)
			{
				std::snprintf(B, sizeof B, "%s%d grounded frame(s) off (none)", Why.empty() ? "" : "; ", P.OffFrames);
				Why += B;
			}
			return Why;
		}
	}
}
