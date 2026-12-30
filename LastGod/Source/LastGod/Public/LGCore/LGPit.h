// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#pragma once
// Arin in a pit, and how he gets out. Plain C++ (Tests/LGPitTests.cpp).
//
// A pit: the ground round him, sampled at PitProbes points PitProbeRadius metres out, stands at least PitRise metres
// over his feet on PitWalls or more sides. In a pit the last safe ground stops following him (it stays on the rim), a
// blocked push towards the lowest rim hops him up and out (PitHop), and PitStuckSeconds without PitStuckProgress
// metres of headway puts him back on the rim with no health cost (the fall rule's 15% is for a ledge he chose).
#include <cmath>

namespace LGCore
{
	namespace Pit
	{
		constexpr int PitProbes = 8;
		constexpr float PitProbeRadius = 3.f;     // metres
		constexpr float PitRise = 1.2f;           // metres of wall over his feet on a side
		constexpr int PitWalls = 7;               // sides of 8 that must rise (a lane between banks, open at both ends, is 6)
		constexpr float PitStuckSeconds = 3.f;
		constexpr float PitStuckProgress = 1.f;   // metres he must make in that time
		constexpr float PitHopAfter = 0.4f;       // seconds pushing a wall before the hop
		constexpr float PitHopMaxRise = 3.f;      // a rim higher than this is not hopped (the rescue takes him)
		constexpr float PitGateSeconds = 5.f;     // the gate: out of every pit within this

		// what one probe's trace met. A body standing on the probe (a foe, a beast) is neither the ground nor the lack
		// of it: the trace is made again without that body, PitBodyPasses times at most
		constexpr int PitBodyPasses = 4;
		enum class EProbe { Ground, NoGround, Again };
		inline EProbe ProbeRead(bool bHit, bool bBody, int Pass)
		{
			if (!bHit) return EProbe::NoGround;
			if (!bBody) return EProbe::Ground;
			return Pass + 1 < PitBodyPasses ? EProbe::Again : EProbe::NoGround;
		}

		// a roof is not a pit's wall. The probes start PitProbeUp metres over him and take the first
		// thing they meet, so under a roof lower than that they read its top, all round him, as ground over his head. A
		// man with a roof over his head inside the
		// probes' reach stands in a room, not in a hole. (A hole he FELL into is still his trap by the fall's own count,
		// FallTrapDrop below, whatever hangs over it)
		constexpr float PitProbeUp = 8.f;         // metres over him the probes start from
		inline bool Roofed(bool bMetAbove, float AboveM) { return bMetAbove && AboveM < PitProbeUp; }

		// the same roof at a respawn or a placing. The ground under him is looked for from GroundFromUp metres over his head
		// (a spawn left a little under the terrain is found from there), but never from over a roof he stands under, or
		// he would be placed on that roof. Metres over his head to look down from
		constexpr float GroundFromUp = 3.f;
		inline float GroundFrom(bool bMetAbove, float AboveHeadM)
		{
			if (!bMetAbove || AboveHeadM >= GroundFromUp) return GroundFromUp;
			return AboveHeadM > 0.05f ? AboveHeadM - 0.05f : 0.f;
		}

		// Rise[i]: metres the ground at probe i stands over his feet (a probe that found no ground: a large negative)
		inline bool InPit(const float* Rise, int N = PitProbes)
		{
			int Walls = 0;
			for (int I = 0; I < N; ++I) Walls += Rise[I] >= PitRise ? 1 : 0;
			return Walls >= PitWalls;
		}

		// the probe of the lowest wall (the way out), -1 when none is open
		inline int LowestRim(const float* Rise, int N = PitProbes)
		{
			int Best = -1;
			for (int I = 0; I < N; ++I)
				if (Rise[I] > -50.f && (Best < 0 || Rise[I] < Rise[Best])) Best = I;
			return Best;
		}

		// a hop clears the rim: it is no higher than PitHopMaxRise
		inline bool CanHop(float RimRise) { return RimRise <= PitHopMaxRise; }

		// the launch for a rim RimRise metres up: enough to clear it with half a metre spare (v = sqrt(2 g h), g 980 cm/s^2
		// times the character's gravity scale, h in cm), in cm/s
		inline float HopUpSpeed(float RimRise, float GravityScale)
		{
			const float H = ((RimRise < 0.f ? 0.f : RimRise) + 0.5f) * 100.f;
			const float G = 980.f * (GravityScale > 0.f ? GravityScale : 1.f);
			return std::sqrt(2.f * G * H);
		}

		// a fall: landing more than FallTrapDrop metres under the ground he left keeps that ground as his way back, for
		// FallTrapForget seconds on the ground at most (a level that goes on below a drop forgets it)
		constexpr float FallTrapDrop = 4.f;
		constexpr float FallTrapForget = 45.f;

		// stuck: in the pit for PitStuckSeconds with under PitStuckProgress metres of headway
		inline bool Stuck(float SecondsInPit, float MetresMoved) { return SecondsInPit >= PitStuckSeconds && MetresMoved < PitStuckProgress; }
	}
}
