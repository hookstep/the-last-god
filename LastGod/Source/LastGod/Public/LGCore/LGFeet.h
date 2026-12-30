// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#pragma once
// what counts as the floor under a boss's foot, and when the rim of his capsule may hold him up. Plain C++
// (Tests/LGMardunFightTests.cpp); LGMardunRuntime.cpp gives it the traces.
//
// What the runs showed. The kiting bot drags Mardun off the arena to the lake's pressure ridges, shore rocks and shore,
// and there the gate read his feet 22-30 cm "under the floor" and 59-126 cm "off" it:
//   The rock's hulls (Scripts/collision_hulls.json, placed as the map places it) come no nearer his axis there than 65 cm
//                and put a 108 cm capsule's foot 85.2 cm over the ice, touched 74 cm out; the log's own numbers give 85.2. He stood in
//                the air beside the rock, on its edge by the rim of a capsule 2.16 m wide. A real float, and a leap's landing put him
//                there.
//   Then 24.0-27.9 cm under on the last frames of a grab's lunge, four lines: his capsule on the ice and then on the
//                terrain where it meets the ice (spread 0-2 cm), the measured foot over the terrain's bank, normal z 0.56-0.59: a face
//                of 54-56 degrees that no body stands on. The body's own drop was -2.2 to -0.7 cm: nothing had sunk, the bank was
//                beside him.
//   (The line did not yet name what was under the foot; the shard is the only thing the map has there.)
// So two rules. The measure: the floor under a foot is what stops his body and what a body can stand on; the side of a
// rock, a shard or a bank beside him is not his floor. The fight: the rim of his capsule does not hold him over a drop.
#include <algorithm>
#include <cmath>

namespace LGCore
{
	namespace Feet
	{
		// a floor more than this over the sole under one foot is a prop's top beside him, not the floor he stands on;
		// it counts only when no foot has a floor of its own (every foot under one: he is sunk)
		constexpr float PropCm = 30.f;

		// one foot: what a trace down from his hips met at the foot's place among the things that stop his body.
		// GapCm: the sole less that surface (negative: the surface is over the sole); NormalZ: how steep it is there.
		// 1.0.49 batch, from the pose (Lift, below; 0 and 0 when not given: the measure as before): LiftCm, how far
		// the pose surely holds this foot's sole over the sole; PoseCm, how far it holds it under the sole (0 or negative)
		struct Foot { bool bHit = false; float GapCm = 0.f; float NormalZ = 1.f; float LiftCm = 0.f; float PoseCm = 0.f; };

		// what a surface over the sole does to a foot the pose lifts: it is in it only by what the lift does not clear,
		// and at most touches it. A surface under the sole is read as it was: a foot over a dip is not off the ground
		inline float InCm(const Foot& F) { return F.GapCm >= 0.f ? F.GapCm : std::min(0.f, F.GapCm + F.LiftCm); }

		//   Floor  what the foot is over, or stands in: anything at or under the sole, and a surface a body can stand
		//          on up to PropCm over it
		//   Side   over the sole and too steep to stand on (under WalkableZ): the side of a rock, a ridge shard, a bank.
		//          The round foot of a capsule lets such a face in beside him (RimRiseCm), so a stride or a lunge
		//          carries a foot over it with the capsule clear and the body at its own height
		//   Prop   a surface a body can stand on, more than PropCm over the sole
		enum class EKind { None, Floor, Side, Prop };
		inline const char* KindName(EKind K) { return K == EKind::Floor ? "floor" : K == EKind::Side ? "side" : K == EKind::Prop ? "prop" : "none"; }
		inline EKind KindOf(const Foot& F, float WalkableZ)
		{
			if (!F.bHit) return EKind::None;
			if (F.GapCm >= 0.f) return EKind::Floor;
			if (F.NormalZ < WalkableZ) return EKind::Side;
			return F.GapCm >= -PropCm ? EKind::Floor : EKind::Prop;
		}

		// the measure: the sole over the higher of the floors under his feet (a foot over a dip is not off the ground),
		// negative when it is under it. By: the foot that set it (-1 none). bNoFloor: no foot has a floor (nothing under
		// them, or only sides): the caller measures under his capsule. SpreadCm: the highest less the lowest of what is
		// under his feet within PropCm over the sole, sides included (the snap brings the body down only over one flat
		// floor: a face rising under either foot is broken ground to it, as before). A lifted foot is in what rises under
		// it by InCm (with no lift given, its gap: the measure as before)
		struct Measure { bool bNoFloor = true; float PlantedCm = 0.f, SpreadCm = 0.f; int By = -1; };
		inline Measure Planted(const Foot* Feet, int N, float WalkableZ)
		{
			Measure M;
			float Standing = 1e9f, Sunk = 1e9f, Lo = 1e9f, Hi = -1e9f;
			int SunkBy = -1;
			for (int I = 0; I < N; ++I)
			{
				const EKind K = KindOf(Feet[I], WalkableZ);
				if (K == EKind::None) continue;
				if (Feet[I].GapCm >= -PropCm) { Lo = std::min(Lo, -Feet[I].GapCm); Hi = std::max(Hi, -Feet[I].GapCm); }
				const float In = InCm(Feet[I]);
				if (K == EKind::Floor && In < Standing) { Standing = In; M.By = I; }
				if (K == EKind::Prop && In < Sunk) { Sunk = In; SunkBy = I; }
			}
			if (M.By < 0 && SunkBy >= 0) { Standing = Sunk; M.By = SunkBy; }
			M.bNoFloor = M.By < 0;
			M.PlantedCm = M.bNoFloor ? 0.f : Standing;
			M.SpreadCm = Hi >= Lo ? Hi - Lo : 0.f;
			return M;
		}

		// ---- the rim of his capsule ----
		// how far over the capsule's foot its round underside is, OutCm from its axis: the room it leaves beside him
		inline float RimRiseCm(float RadiusCm, float OutCm)
		{
			const float D = std::min(std::max(OutCm, 0.f), RadiusCm);
			return RadiusCm - std::sqrt(std::max(0.f, RadiusCm * RadiusCm - D * D));
		}
		// A capsule rests on whatever touches its round foot, out to its rim: a body 2.16 m wide stood on a rock's edge
		// with the whole of itself over the ice beside it. The engine's own rule against it is the character movement's
		// perch radius: with a threshold set, a floor that touches the capsule further out than the radius less the
		// threshold holds him only while a capsule of that inner radius finds a floor he can stand on within his step
		// height (and, walking, the additional perch height) of the touch; else he has no floor, falls, and slides off
		// the edge (it is no landing spot either, so a leap does not end there). The threshold is PerchShare of his
		// radius: what holds him is within half of it of his axis, about where his feet are
		constexpr float PerchShare = 0.5f;
		// (the gate's line for his feet, LGCore::MardunFight::FeetTolCm, and the most the snap brings a body down,
		// ALGEnemy::FeetSnapMaxCm: the tests hold them to those)
		constexpr float TolCm = 15.f, SnapMaxCm = 30.f;
		inline float PerchThresholdCm(float RadiusCm) { return RadiusCm * PerchShare; }
		inline float PerchRadiusCm(float RadiusCm) { return RadiusCm - PerchThresholdCm(RadiusCm); }
		// A slope touches a capsule out from its axis too (its radius times the slope's sine: 0.70 of it at the steepest he
		// walks), and the floor under the inner capsule is then lower by the slope's own fall. For a body up to 85 cm in
		// radius that stays within his 45 cm step on every slope he can walk; a wider one would lose its floor on the
		// steepest of them (Mardun from about 41.5 degrees up, of 44.8) and slide. The additional perch height is what
		// such a slope needs and no more (Mardun: 11.4 cm, HoverCm of it for the 2.4 cm a capsule rides over its floor),
		// and never so much that the rim could hold him over a drop the snap does not bring down to within the gate's
		// line (bodies over 116 cm in radius: they slide on the steepest slopes)
		constexpr float HoverCm = 3.f;
		inline float PerchSlopeRoomCm(float RadiusCm, float WalkableZ, float MaxStepCm)
		{
			const float Z = std::min(std::max(WalkableZ, 0.05f), 1.f);
			const float Need = RadiusCm * (1.f - Z) + PerchThresholdCm(RadiusCm) * (1.f / Z - 1.f) - MaxStepCm + HoverCm;
			const float Most = TolCm + SnapMaxCm - (MaxStepCm - RimRiseCm(RadiusCm, PerchRadiusCm(RadiusCm)));
			return std::max(0.f, std::min(Need, Most));
		}
		// the engine's rule (UCharacterMovementComponent::FindFloor, ShouldComputePerchResult, ComputePerchResult).
		// TouchOutCm: how far from his axis the floor touches the capsule; FootOverFloorCm: the capsule's foot over the
		// floor under his inner radius; ReachCm: his step height (45 for every foe), with the additional perch height
		// while he walks
		inline bool RimHolds(float RadiusCm, float TouchOutCm, float FootOverFloorCm, float ReachCm)
		{
			if (TouchOutCm <= PerchRadiusCm(RadiusCm)) return true;
			return RimRiseCm(RadiusCm, TouchOutCm) + FootOverFloorCm <= ReachCm;
		}
		// the same for a slope of normal z SlopeZ under him (the touch is his radius times the slope's sine out, the floor
		// under the inner capsule lower by the two radii's difference times the slope's secant less one)
		inline bool SlopeHolds(float RadiusCm, float SlopeZ, float ReachCm)
		{
			const float Z = std::min(std::max(SlopeZ, 0.05f), 1.f);
			return RimHolds(RadiusCm, RadiusCm * std::sqrt(1.f - Z * Z), PerchThresholdCm(RadiusCm) * (1.f / Z - 1.f), ReachCm);
		}
		// the most his capsule's foot can stand over the floor under his body while only the rim holds it: what is left for
		// the feet snap to bring down
		inline float MaxRimLiftCm(float RadiusCm, float ReachCm) { return std::max(0.f, ReachCm - RimRiseCm(RadiusCm, PerchRadiusCm(RadiusCm))); }

		// ---- broken ground ----
		// A boss's arena is not flat: rocks, a snow bank, a hearth, fallen columns. Two things make a foot look wrong there:
		//   real         his capsule is held up by a rock or a mound under his body while both feet are over the ground beside it
		//   the measure  the sole is the capsule's foot, and the pose lifts a foot off it. In a stride the other foot's bone is the one on
		//                the sole; in a hop both are off it. (Every boss's look is the same graph: the pose, a slot and the root. No foot
		//                placement, no leg IK: the drawn body hangs from the capsule as the clip poses it.)
		// Lift: BoneOverSole, each foot bone over the sole (the body's drop in it); AnkleCm, the foot bone's height over the soles in the
		// body's reference pose, as drawn (0: not known). LiftCm is each bone's height over PlantCm, the height a planted foot's bone
		// stands at this frame: the lowest bone (in a stride the planted foot is the lower one), held within TolCm of AnkleCm when the
		// reference pose is read. Above the ankle's TolCm (a hop: both feet off the sole) it is AnkleCm + TolCm, so a reference pose read
		// too low lets no sink through (Tests/LGFeetGroundTests.cpp). Below it, it is AnkleCm - TolCm: a foot the pose holds low is not a
		// planted foot, and the other foot gets no credit for the lowest one's depth. PoseCm: a foot bone under AnkleCm (the snap does not
		// take the body down onto a foot the pose already holds low)
		inline float PlantCm(const float* BoneOverSole, float AnkleCm, int N)
		{
			float Lo = 1e9f;
			for (int I = 0; I < N; ++I) Lo = std::min(Lo, BoneOverSole[I]);
			return AnkleCm > 0.f ? std::min(std::max(Lo, AnkleCm - TolCm), AnkleCm + TolCm) : Lo;
		}
		inline void Lift(Foot* Feet, const float* BoneOverSole, float AnkleCm, int N)
		{
			const float Plant = PlantCm(BoneOverSole, AnkleCm, N);
			for (int I = 0; I < N; ++I)
			{
				Feet[I].LiftCm = std::max(0.f, BoneOverSole[I] - Plant);
				Feet[I].PoseCm = AnkleCm > 0.f ? std::min(0.f, BoneOverSole[I] - AnkleCm) : 0.f;
			}
		}
		// So on broken ground the snap brings the body down to the higher floor under his feet whatever the other foot
		// is over (that foot is over a dip, and a foot over a dip is not off the ground), as far as GroundDownCm, at
		// GroundEasePerS both ways; never so far that a foot goes more than TolCm into what is under it (the side of a
		// rock or a bank, a prop's top: a foot drawn in stone is no better than a foot in the air), its lift and its
		// pose counted; never above the capsule. The ground can still beat it: with one foot against a steep face and
		// the other over a drop the body stays up, and the gate fails as it should.
		constexpr float GroundDownCm = 60.f;   // his 45 cm step and the gate's 15: the most a capsule stands over the floor by its own foot
		constexpr float GroundEasePerS = 20.f;  // (the old snap's speed up; down it eased at 8, a quarter of the way a frame at 30 fps)
		// Feet: what each foot is over at the capsule's own height (the body's drop taken out). RoomCm: the most his legs
		// allow (ShinRoomCm, below; none given: no limit). Returns the body's drop to ease to (cm, 0 or negative)
		inline float GroundWantCm(const Foot* Feet, int N, float WalkableZ, float RoomCm = 1e9f)
		{
			const Measure M = Planted(Feet, N, WalkableZ);
			if (M.bNoFloor) return 0.f;
			float Down = std::min(std::min(std::max(M.PlantedCm, 0.f), GroundDownCm), std::max(0.f, RoomCm));
			for (int I = 0; I < N; ++I)
				if (Feet[I].bHit) Down = std::min(Down, std::max(0.f, Feet[I].GapCm + Feet[I].LiftCm + Feet[I].PoseCm + TolCm));
			return -Down;
		}

		// In the air of his own leap (the smash, the reposition) the body goes back up to its capsule, as the
		// broken-ground rule takes it there for its bosses; on the ground the move's frames stay the move's, as b13
		// proved them
		inline bool LeapAirBodyBack(bool bGroundRule, bool bLeapMove, bool bFalling) { return !bGroundRule && bLeapMove && bFalling; }

		// The rule before lg.FeetGround measures with no pose, so the foot read as in the slab by the slab's whole
		// rise. On Mardun's measure a stride's lift now counts as InCm counts it on the broken-ground rule's (Lift),
		// with two differences, both stricter, so that every sink the measure read before it still reads: no hop, and
		// the first HeelCm of a bone over the planted one is a heel off the floor with its toes on it, not a lift. The
		// reference pose's ankle, when read, still keeps a foot the pose holds low from giving the other a lift. The
		// measure only: the snap on the old rule reads the feet with no pose, as b13 proved it
		// (ALGEnemy::PlantedFootCm's Bare)
		constexpr float HeelCm = TolCm;
		inline float StridePlantCm(const float* BoneOverSole, float AnkleCm, int N)
		{
			float Lo = 1e9f;
			for (int I = 0; I < N; ++I) Lo = std::min(Lo, BoneOverSole[I]);
			return AnkleCm > 0.f ? std::max(Lo, AnkleCm - TolCm) : Lo;
		}
		inline void StrideLift(Foot* Feet, const float* BoneOverSole, float AnkleCm, int N)
		{
			const float Plant = StridePlantCm(BoneOverSole, AnkleCm, N);
			for (int I = 0; I < N; ++I)
			{
				Feet[I].LiftCm = std::max(0.f, BoneOverSole[I] - Plant - HeelCm);
				Feet[I].PoseCm = 0.f;
			}
		}
		// and never a floor less than with no pose: a rule that counts a lifted foot only where it is in what is under it may
		// leave no foot on the floor the bare measure found; the feet then stay bare, so the snap and the probe keep that floor
		inline bool StrideKeepsFloor(const Measure& Bare, const Measure& Lifted) { return Lifted.bNoFloor == Bare.bNoFloor; }

		// The probe reads the soles only, so a shin through the rock would pass it. A point of his leg (the knee, the
		// middle of the shin): where a trace down meets what stops a body under it, as a foot's gap is (the capsule's
		// foot less that top; the body's drop out), and the point's height over the sole (the body's drop out too: the
		// drawn body's own)
		struct Shin { bool bHit = false; float GapCm = 0.f; float OverSoleCm = 0.f; };
		// the leg's half-thickness there, a share of his capsule's radius (the bodies are drawn at 45 cm of capsule radius a
		// unit of scale: a calf about 6.75 cm round at 1; Veyr 9.8 cm at 1.45, the Thornwarden 14.2 at 2.1)
		constexpr float ShinShare = 0.15f;
		inline float ShinClearCm(float RadiusCm) { return RadiusCm * ShinShare; }
		// the most the body may come down before a point of his leg goes into what is under it (no tolerance: a shin
		// through stone shows from every side); 1e9 with nothing under any point
		inline float ShinRoomCm(const Shin* S, int N, float ClearCm)
		{
			float Room = 1e9f;
			for (int I = 0; I < N; ++I)
				if (S[I].bHit) Room = std::min(Room, std::max(0.f, S[I].GapCm + S[I].OverSoleCm - ClearCm));
			return Room;
		}

		// Runs: the frames in a row whose feet are more than RunCm off the floor (on the ground), and the Keep worst of
		// them by how far, each with the slot its line goes in: Frame says which slot this frame's line is to be
		// written to (-1: none; a run writes only as it gets worse, so a fight builds a few lines, not one a frame)
		constexpr float RunCm = 0.5f * TolCm;
		struct Runs
		{
			static constexpr int Keep = 5;
			float Cm[Keep] = {};
			int Frames[Keep] = {};
			int N = 0;
			int Now = -1;
			bool bIn = false;
			float RunWorst = 0.f;
			int RunFrames = 0;
			// OffCm: the feet off the floor this frame (cm, either way); bCounts: on the ground, with a floor, more than RunCm
			int Frame(float OffCm, bool bCounts)
			{
				if (!bCounts) { bIn = false; Now = -1; return -1; }
				if (!bIn) { bIn = true; RunWorst = 0.f; RunFrames = 0; Now = -1; }
				++RunFrames;
				if (Now >= 0) Frames[Now] = RunFrames;
				if (OffCm <= RunWorst) return -1;
				RunWorst = OffCm;
				if (Now < 0)
				{
					if (N < Keep) Now = N++;
					else
					{
						int Lo = 0;
						for (int I = 1; I < Keep; ++I) if (Cm[I] < Cm[Lo]) Lo = I;
						if (OffCm <= Cm[Lo]) return -1;
						Now = Lo;
					}
				}
				Cm[Now] = OffCm;
				Frames[Now] = RunFrames;
				return Now;
			}
			// the slots worst first (Order: Keep long; returns how many)
			int Worst(int* Order) const
			{
				for (int I = 0; I < N; ++I) Order[I] = I;
				std::sort(Order, Order + N, [this](int A, int B) { return Cm[A] > Cm[B] || (Cm[A] == Cm[B] && A < B); });
				return N;
			}
		};
	}
}
