// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#pragma once
// where a
// boss's leap comes down, and when it is over. Plain C++ (Tests/LGBossLandTests.cpp); LGBossMovesRuntime.cpp gives it the
// sweeps and traces.
//
// What b14 showed. Both failures were a leap's landing, on the glasswater's shore and ridges where the kiting bot drags
// Mardun:
//   The leap did not come down at its aim: every whole leap from t=13.90 shocks at t=15.77 (1.0 s tell, 0.85 s in the
//                 air, a frame), and this one shocked at 15.60, so he met the shard about 0.68 s into the 0.85 s arc, the arc then
//                 about 57 cm over the line to the aim (his foot 59.4 cm up), the shard's top edge 92 cm ahead of his axis and about
//                 108 cm over the ice. The shard was on the arc short of the aim; the aim itself (not logged) may well have been clear
//                 ice.
//   foot_l 25.0 cm over the rock's skirt (normal z 0.95), foot_r 40.3 cm over the ice; the floor under his footprint
//                 spread 35 cm. That leap ended at 77.73 against about 77.78 for a whole one: it came down near its aim.
// Why lg.BossPerch did not stop the first. The perch radius is a rule of the movement's floor (FindFloor): a floor that
// touches the capsule further out than half his radius holds him only over a floor within his step. The engine's falling
// asks that rule before it lands a capsule (IsValidLandingSpot), but it also lands one with no floor asked at all when the
// slide off what it hit is stuck or straddles two faces (UCharacterMovementComponent::PhysFalling, 5.8: "if (bDitch ||
// IsValidLandingSpot(...) || Hit.Time == 0.f) ... ProcessLanded"). Landed, the movement is walking, and entering walking
// looks for the floor: the rim's rule says there is none (walkable 0, held 92 cm out, the 0.5 cm of a capsule touching
// it). Only a later step starts the fall. In between, the leap's end asked only "not falling", so the game smashed the
// ground in the air and the probe read a grounded frame 59 cm up.
// Why the second is not the rim at all: a hump of rock under his body, 22 cm from his axis, is a floor he stands on by
// every rule of the movement. His feet over its skirt and over the ice are lower than his capsule's foot by more than the
// snap's 12 cm agreement, so nothing brings his body down, and a player sees him stand on a boulder's top in the air.
// So, for every boss's leap:
//   Every ring round the aim gets arc checks: its spots are looked at a quarter at a time (beyond the aim, to either
//     side, short of it), ArcsPerRing arcs a ring, within QueryBudget scene queries in all. No spot reached clear: the
//     nearest that stands (the aim when it does), else as aimed. The ring shows where he will land, so the moved spot.
//   - when it is over (Landed): when the movement stands him on a floor, or at its time out. A landing the movement has
//     no floor for (walking, the floor not walkable) is the engine's stuck landing: the leap goes on until he is down. Those
//     frames are the leap's, so the feet probe counts them with the air; it counts them on their own too (Probe::Wedge,
//     leap_wedge_frames in the summaries) and Tools/mardun_gate.py reports them without failing on them.
#include "LGCore/LGFeet.h"

#include <algorithm>
#include <cmath>

namespace LGCore
{
	namespace BossLand
	{
		// the footprint: FootPoints round his axis at FootShare of his radius (ALGEnemy::FloorSpreadCm's points and four
		// between them), and the axis itself
		constexpr int FootPoints = 8;
		constexpr float FootShare = 0.7f;
		// the floor under each of them lies within the gate's own line of his capsule's foot, over or under it: a foot
		// placed anywhere in his footprint reads within it (LGCore::MardunFight::FeetTolCm; the tests hold them equal)
		constexpr float StandCm = Feet::TolCm;
		// a spot is looked for from this much over the aim's ground to this much under it (higher scenery than that over
		// a spot is a rock he would land on top of: no spot; a lower floor is a drop)
		constexpr float RiseCm = 150.f;
		// the spots: the aim, then RingDirs round it at each RingShare of his radius. Mardun's farthest is 3.24 m off the
		// aim, inside his shock's 4.5 m: a player who stood in the ring he first saw is still in reach of the landing
		constexpr int RingDirs = 8, Rings = 5;
		constexpr float RingShare[Rings] = { 0.5f, 1.f, 1.5f, 2.f, 3.f };
		constexpr int SpotMax = 1 + Rings * RingDirs;
		inline int SpotCount() { return SpotMax; }
		inline int RingOf(int I) { return I <= 0 || I >= SpotMax ? -1 : (I - 1) / RingDirs; }
		// spot I's offset from the aim. Its direction is the leap's own (HeadingRad, from where he stands to the aim):
		// direction 0 is beyond the aim, 2 to its left, 4 short of it, 6 to its right; each ring turned half a step from the
		// one before, so its spots fall between the last ring's
		inline void SpotOffset(int I, float RadiusCm, float HeadingRad, float& X, float& Y)
		{
			X = Y = 0.f;
			const int Ring = RingOf(I);
			if (Ring < 0) return;
			const int Dir = (I - 1) % RingDirs;
			const float A = HeadingRad + (static_cast<float>(Dir) + 0.5f * static_cast<float>(Ring % 2)) * 6.28318531f / RingDirs;
			X = RingShare[Ring] * RadiusCm * std::cos(A);
			Y = RingShare[Ring] * RadiusCm * std::sin(A);
		}
		// the order they are looked at: the aim, then ring by ring, nearest first; in a ring the four quarters first (beyond,
		// short, left, right), then the four between them. A ring's first ArcsPerRing spots that rest get their arc swept,
		// so the near rings cannot use up the far rings' arcs (shard.patch swept at most six arcs in all, and with the aim
		// standing all six went to spots within 54 cm of it, under an obstacle his 2.16 m body meets wherever it is moved
		// by that little)
		constexpr int DirOrder[RingDirs] = { 0, 4, 2, 6, 1, 5, 3, 7 };
		inline int SpotInOrder(int K)
		{
			if (K <= 0 || K >= SpotMax) return 0;
			return 1 + (K - 1) / RingDirs * RingDirs + DirOrder[(K - 1) % RingDirs];
		}
		constexpr int ArcsPerRing = 4;

		// a spot as the sweep and the traces found it. bInside: his capsule at the top of the look already overlaps
		// something (scenery over the spot); bRests: it came down onto something within RiseCm under the aim's ground.
		// TouchOutCm: how far from his axis it rests on it; TouchNormalZ: how steep it is there. GapCm[i]: his capsule's
		// foot over the floor under footprint point i (0 the axis; negative: the floor is over it), bHit[i] false when a
		// trace there met nothing
		struct Spot
		{
			bool bInside = false, bRests = false;
			float TouchOutCm = 0.f, TouchNormalZ = 1.f;
			int N = 0;
			bool bHit[1 + FootPoints] = {};
			float GapCm[1 + FootPoints] = {};
		};
		//   Stands   his whole body on one floor: a leap may come down here
		//   Inside   something over the spot (a rock taller than RiseCm, an overhang)
		//   NoFloor  nothing under it within RiseCm (a drop)
		//   Rim what holds his capsule is further out than the perch radius: an edge
		//   Steep    what holds it is too steep to stand on
		//   Broken the floor under his footprint is not one floor within StandCm or a point of it has none
		enum class EVerdict { Stands, Inside, NoFloor, Rim, Steep, Broken };
		inline const char* VerdictName(EVerdict V)
		{
			switch (V)
			{
			case EVerdict::Stands: return "stands";
			case EVerdict::Inside: return "scenery over it";
			case EVerdict::NoFloor: return "no floor";
			case EVerdict::Rim: return "an edge";
			case EVerdict::Steep: return "too steep";
			default: return "broken ground";
			}
		}
		// what the set-down alone says (Stands here: the capsule rests on a floor; the footprint is still to be read)
		inline EVerdict Seat(const Spot& S, float RadiusCm, float WalkableZ)
		{
			if (S.bInside) return EVerdict::Inside;
			if (!S.bRests) return EVerdict::NoFloor;
			if (S.TouchOutCm > Feet::PerchRadiusCm(RadiusCm)) return EVerdict::Rim;
			if (S.TouchNormalZ < WalkableZ) return EVerdict::Steep;
			return EVerdict::Stands;
		}
		// one footprint point: something under it, within the gate's line of his foot
		inline bool PointStands(bool bHit, float GapCm) { return bHit && std::fabs(GapCm) <= StandCm; }
		inline EVerdict Judge(const Spot& S, float RadiusCm, float WalkableZ)
		{
			const EVerdict V = Seat(S, RadiusCm, WalkableZ);
			if (V != EVerdict::Stands) return V;
			if (S.N < 1 + FootPoints) return EVerdict::Broken;
			for (int I = 0; I < S.N; ++I)
				if (!PointStands(S.bHit[I], S.GapCm[I])) return EVerdict::Broken;
			return EVerdict::Stands;
		}
		// footprint point K's offset from his axis (0: the axis)
		inline void FootOffset(int K, float RadiusCm, float& X, float& Y)
		{
			X = Y = 0.f;
			if (K <= 0 || K > FootPoints) return;
			const float A = static_cast<float>(K - 1) * 6.28318531f / FootPoints;
			X = FootShare * RadiusCm * std::cos(A);
			Y = FootShare * RadiusCm * std::sin(A);
		}

		// the leap's arc: ALGEnemy::TickBossMoves launches him from From with (Dx / T, Dy / T, G T / 2 + Dz / T), G the
		// gravity he falls by (cm/s/s, positive), so T s later he is at To. Where the arc has him t s in. The arc is
		// swept in ArcSteps chords, ArcSkinCm inside his capsule (LGSolid::PathClear's own skin): his feet at the start
		// and the end are on a floor. The chords are swept from the landing back to the launch: what stops a leap short
		// of its aim is most often near where it comes down, so a blocked arc costs a sweep or two
		constexpr int ArcSteps = 8;
		constexpr float ArcSkinCm = 4.f;
		struct V3 { float X = 0.f, Y = 0.f, Z = 0.f; };
		inline V3 ArcAt(const V3& From, const V3& To, float T, float G, float t)
		{
			const float S = T > 0.f ? t / T : 1.f;
			V3 P;
			P.X = From.X + (To.X - From.X) * S;
			P.Y = From.Y + (To.Y - From.Y) * S;
			P.Z = From.Z + (To.Z - From.Z) * S + 0.5f * G * t * (T - t);
			return P;
		}

		// the scene queries one spot can take: its set-down, its arc, its footprint
		constexpr int SpotQueriesMax = 1 + ArcSteps + 1 + FootPoints;
		// the most one search takes, in the one frame the ring stops following Arin: the aim (set down, its arc, its
		// footprint), then each ring's set-downs and its ArcsPerRing arcs, each with a footprint when it is clear. The order
		// above always fits in it; what is left goes to the fallback's footprints. (Mardun: 398 queries at most, against
		// about 460 for shard.patch; the aim clear and standing: 18)
		constexpr int QueryBudget = SpotQueriesMax + Rings * (RingDirs + ArcsPerRing * (ArcSteps + 1 + FootPoints));

		// what a search found. Spot: the spot he comes down on (-1: none stands, as aimed); bClear: its arc is clear;
		// AimIs: the aim's own verdict and bAimArcClear its arc's (for the log); Looked, Arcs, Queries: what it took;
		// ArcsIn[r]: arcs swept in ring r; bBudget: the budget ran out (the fallback's footprints only)
		struct Pick
		{
			int Spot = -1;
			bool bClear = false;
			EVerdict AimIs = EVerdict::NoFloor;
			bool bAimArcClear = false;
			int Looked = 0, Arcs = 0, Queries = 0;
			int ArcsIn[Rings] = {};
			bool bBudget = false;
		};
		// the search. Down(I): his capsule set down on spot I (a Spot with bInside, bRests, TouchOutCm, TouchNormalZ; the
		// caller keeps where it rests); Chord(I, K): chord K of the arc to spot I is clear (0 the launch's, ArcSteps - 1
		// the landing's); Under(I, K, GapCm): footprint point K of spot I has a floor under it, GapCm its capsule's foot
		// over it. Each call is one scene query
		template <class FDown, class FChord, class FUnder>
		Pick Choose(float RadiusCm, float WalkableZ, FDown&& Down, FChord&& Chord, FUnder&& Under)
		{
			Pick P;
			int Rested[SpotMax] = {};
			int NRested = 0;
			auto Footprint = [&](int I)
			{
				for (int K = 0; K <= FootPoints; ++K)
				{
					float Gap = 0.f;
					++P.Queries;
					const bool bUnder = Under(I, K, Gap);
					if (!PointStands(bUnder, Gap)) return false;
				}
				return true;
			};
			auto ArcClear = [&](int I)
			{
				++P.Arcs;
				if (RingOf(I) >= 0) ++P.ArcsIn[RingOf(I)];
				for (int K = ArcSteps - 1; K >= 0; --K)
				{
					++P.Queries;
					if (!Chord(I, K)) return false;
				}
				return true;
			};
			int RingNow = -1, RingArcs = 0;
			for (int K = 0; K < SpotMax; ++K)
			{
				const int I = SpotInOrder(K), Ring = RingOf(I);
				if (Ring != RingNow) { RingNow = Ring; RingArcs = 0; }
				const bool bArc = I == 0 || RingArcs < ArcsPerRing;
				if (P.Queries + (bArc ? SpotQueriesMax : 1) > QueryBudget) { P.bBudget = true; break; }
				++P.Looked;
				++P.Queries;
				const EVerdict Seated = Seat(Down(I), RadiusCm, WalkableZ);
				if (I == 0) P.AimIs = Seated;
				if (Seated != EVerdict::Stands) continue;
				if (!bArc) { Rested[NRested++] = I; continue; }
				++RingArcs;
				const bool bClear = ArcClear(I);
				if (I == 0)
				{
					// (the aim's footprint is read either way: the log says whether it stood)
					P.bAimArcClear = bClear;
					P.AimIs = Footprint(0) ? EVerdict::Stands : EVerdict::Broken;
					if (P.AimIs == EVerdict::Stands && bClear) { P.Spot = 0; P.bClear = true; return P; }
					continue;
				}
				if (!bClear) { Rested[NRested++] = I; continue; }
				if (Footprint(I)) { P.Spot = I; P.bClear = true; return P; }
			}
			// no spot reached clear stands: the nearest that stands (the aim; else those that rested, nearest first, as the
			// budget allows); the movement slides him off what he meets on the way
			if (P.AimIs == EVerdict::Stands) { P.Spot = 0; return P; }
			for (int J = 0; J < NRested; ++J)
			{
				if (P.Queries + 1 + FootPoints > QueryBudget) { P.bBudget = true; break; }
				if (Footprint(Rested[J])) { P.Spot = Rested[J]; return P; }
			}
			return P;
		}

		// the leap is over once he is off the ground MinT s or more and the movement stands him on a floor, or at its time
		// out MaxT. bNoFloor: the movement is walking with no floor it stands on (the stuck landing of a capsule on an edge:
		// a later step drops him)
		inline bool Landed(float MoveT, float MinT, float MaxT, bool bFalling, bool bNoFloor)
		{
			return (MoveT > MinT && !bFalling && !bNoFloor) || MoveT > MaxT;
		}
	}
}
