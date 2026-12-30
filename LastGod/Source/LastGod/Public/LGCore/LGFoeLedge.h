// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// (lg.FoeLedge): Arin stands up on a ledge and the foe at its foot, or the other way round. Engine-free, so
// Tests/LGFoeLedgeTests.cpp plays it on the real ground of the map. Refusing the blow mended that and stood fights
// still: at the landing over part 2's first gap both stood within a blade's flat reach, 2.5 m apart in height, and
// neither reached the other. What had ended those fights was the blow itself, whose push moved Arin. Before who stood a
// little in from the edge was safe for good No fight can stand longer than that for it. A slope a foe can walk is no
// ledge: nothing changes there. The bosses, the giants and the Drumback's guards are never asked.
#pragma once

#include <cmath>

namespace LGCore
{
	struct FoeLedge
	{
		// the clips' blades sweep up to 1.25-2.6 m over the foe's feet and Arin is 1.95 m tall: over 1.5 m between their feet no blow finds him
		static constexpr float HighM = 1.5f;
		// the ground between them, looked at every half metre: this much in one step is a wall (50 degrees; foes walk up to 45)
		static constexpr float StepM = 0.5f, WallM = 0.6f;
		static constexpr float LookS = 0.2f;      // how often the ground is looked at, and a way for the leap
		static constexpr float LeapAfterS = 0.8f; // he looks up at him first
		static constexpr float PatienceS = 3.f;   // of his own turns on this ledge
		static constexpr float OpenS = 5.f;       // so long his blows count then. Still on the ledge: from the start, for pressed to its foot he reaches nobody and has no room to leap
		static constexpr float LevelS = 2.f;      // so long on one level and in reach of a blow, and the next ledge is a new one
		static constexpr float BlowM = 2.8f;      // (the flat reach of a blow)
		static constexpr float LeapRestS = 3.f;   // between two leaps: who hops up and down does not lead him to and fro
		static constexpr float StandM = 3.2f;     // where he waits: out of the flat reach of a blow (2.8) and of Arin's
		static constexpr float BackM = 2.f;       // and so much further, a metre a second, while he finds no leap: right at the foot of a wall there is no room for one

		static bool High(float GapM) { return GapM >= HighM || GapM <= -HighM; }

		// FromM, ToM: the ground under Arin and under the foe. GroundM(M, Out): the ground M metres on the way from Arin to him, all on
		// one measure; false: none (a chasm)
		template <typename FGround> static bool Walled(float DistM, float FromM, float ToM, FGround&& GroundM, float MostM = WallM)
		{
			float Last = FromM;
			for (float M = StepM; M < DistM; M += StepM)
			{
				float Up = 0.f;
				if (!GroundM(M, Up) || std::fabs(Up - Last) > MostM) return true;
				Last = Up;
			}
			return std::fabs(ToM - Last) > MostM;
		}

		// ---- how long he has stood before it
		float For = 0.f, Level = 0.f, Look = 0.f, Try = 0.f;
		bool bWall = false, bFeet = true;
		int At = 0; // (the next place he looks at for a leap)
		static constexpr float FarM = 25.f, FarLookS = 1.f;
		float FarLook = FarLookS, Free = LevelS;
		bool bFar = false;
		// a wall or a chasm keeps him from Arin, also further off than a leap (FarM), and a low one (he steps 0.45 m and never jumps) when he is
		// out of a blow's reach: for the net under the fight, which counts the seconds in which nothing happens
		// (to and fro before the ledge the way to him looks free for a moment again and again: only LevelS of it is a way)
		bool Apart() const { return bWall || bFar || Free < LevelS; }

		// one frame with both on their feet. GapM: Arin's feet over the foe's; DistM: the way between them on the plan (further than a
		// leap he comes on as ever, and loses no patience on the way); bTurn: it is his turn to strike, and he is not at it (a blow
		// under way is not cut short); bOther: another keeps Arin busy (Fights below), so he can wait for a way; Wall(): Walled above
		template <typename FWall> void Step(float Dt, float GapM, float DistM, bool bTurn, bool bOther, FWall&& Wall)
		{
			bOthers = bOther;
			bFeet = true;
			if (!High(GapM) || DistM > MostWayM) { bWall = false; Look = 0.f; }
			else if ((Look -= Dt) <= 0.f) { Look = LookS; bWall = Wall(); }
			if (std::fabs(GapM) < WallM || DistM <= (High(GapM) ? MostWayM : BlowM) || DistM > FarM) { bFar = false; FarLook = FarLookS; } // (never at once: a look over 25 m is up to 50 traces, and a wave comes in together)
			else if ((FarLook -= Dt) <= 0.f) { FarLook = FarLookS; bFar = Wall(); }
			Free = bWall || bFar ? 0.f : Free + Dt;
			if (bWall) { Level = 0.f; Wait(Dt, bTurn); }
			else if (DistM <= BlowM && (Level += Dt) >= LevelS) For = 0.f; // (further off no blow of his was free: it is the same ledge still)
			Try -= Dt;
		}
		// one of them is off the ground: nothing is measured, and his patience runs on (or hopping on a ledge would hold it for good)
		void Air(float Dt, bool bTurn) { bFeet = false; if (bWall) Wait(Dt, bTurn); Try -= Dt; }
		// his blow would go through the height: none begins, none lands, he stands back
		bool Holds() const { return bWall && For < PatienceS; }
		float Stand() const { return StandM + (For <= LeapAfterS ? 0.f : For - LeapAfterS < BackM ? For - LeapAfterS : BackM); }
		// may he look for a way up now: at the places At to At + LookSpots, the rest in the next frames, for each costs a dozen traces and
		// sweeps and all twenty in one frame are a jolt on a weak phone; all looked at, he looks anew after LookS. Also when his patience
		// is out: at the foot of a wall Arin may stand out of every reach
		static constexpr int LookSpots = 4;
		bool Leaps()
		{
			if (!bWall || !bFeet || For < LeapAfterS || Try > 0.f) return false;
			if (At >= Spots) At = 0;
			return true;
		}
		void Missed() { if ((At += LookSpots) >= Spots) Try = LookS; }
		void Leapt() { At = 0; Try = LeapRestS; }

		// ---- the leap: a thrown body's arc from his feet to a place RiseM higher and WayM away
		// (LastRiseM: once his patience is out, up a shelf so narrow that nobody can come back beside Arin there either. Higher is the net's)
		static constexpr float G = 9.8f, ClearM = 0.6f, MostRiseM = 3.2f, LastRiseM = 4.f, MostWayM = 5.5f;
		static constexpr float MostDropM = 3.8f; // (down less: who lands 4 m under the ground he left has fallen to his death, LGFoeFall.h LandDropM)
		float Rise() const { return For < PatienceS ? MostRiseM : LastRiseM; }
		struct Arc
		{
			float Up = 0.f, Along = 0.f, T = 0.f; // m/s, m/s, s
			float UpAt(float S) const { return Up * S - 0.5f * G * S * S; }
		};
		static bool Throw(float RiseM, float WayM, Arc& Out, float MostM = MostRiseM)
		{
			if (std::fabs(RiseM) > MostM || RiseM < -MostDropM || WayM > MostWayM || WayM < 0.5f) return false;
			const float Top = (RiseM > 0.f ? RiseM : 0.f) + ClearM;
			Out.Up = std::sqrt(2.f * G * Top);
			Out.T = (Out.Up + std::sqrt(2.f * G * (Top - RiseM))) / G;
			Out.Along = WayM / Out.T;
			return true;
		}
		// the places round Arin he tries, the shortest leap first: AngleDeg from the way Arin -> foe, and the distance (two bodies
		// touch at 0.83 m). The place has to lie on Arin's own level and be walkable to him (LevelM)
		static constexpr int Spots = 20;
		static constexpr float LevelM = 0.8f, WalkM = 0.4f; // (WalkM: a step he takes, 0.45: from behind a higher one he does not get to him)
		// another whose turn it is keeps Arin busy (bOther): near him, on his level, and he has begun a blow of late. One who stands
		// there and never comes to strike (a chasm or a rock before him) keeps nobody waiting
		static constexpr float NearM = 4.5f, FreshS = 6.f;
		static bool Fights(float GapM, float DistM, float IdleS) { return !High(GapM) && DistM < NearM && IdleS < FreshS; }
		// a turn goes to him who has waited longest, and he who stands before a ledge out of every reach waits longer than anybody: he kept it
		// for good, and one on Arin's own level stood in the ring and waited for it. After TurnS without a blow his waiting counts nothing
		static constexpr float TurnS = 12.f;
		static bool GivesWay(bool bApart, float IdleS) { return bApart && IdleS > TurnS; }
		static void Spot(int K, float& AngleDeg, float& M)
		{
			constexpr float A[10] = { 0.f, 35.f, -35.f, 70.f, -70.f, 105.f, -105.f, 140.f, -140.f, 180.f };
			const int I = K < 0 ? 0 : K >= Spots ? Spots - 1 : K;
			AngleDeg = A[I / 2];
			M = I % 2 ? 1.5f : 2.1f;
		}

	private:
		bool bOthers = false; // (as last seen with both on their feet)
		void Wait(float Dt, bool bTurn)
		{
			if (bTurn && (!bOthers || For < LeapAfterS) && (For += Dt) >= PatienceS + OpenS) For = 0.f;
		}
	};
}
