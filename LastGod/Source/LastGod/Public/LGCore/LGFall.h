// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#pragma once
// which falls kill Arin, what a hard landing costs, and where a fall death brings him back.
// Plain C++ (Tests/LGFallTests.cpp).
//
// Lethal:
//   - a landing LethalDropM or more under the highest point of the fall (a glide's height does not count: the highest
//     point follows him down while he glides, and its landing is soft). 13 m is about four storeys: three times the
//     hard landing's 4 m and well over what a double jump climbs (7.6 m/s, about 3 m), so no jump of his own can make it; a drop a level
//     means him to take stays under it (the fall tour, LGCameraQA.h, lists every lethal edge inside the play area).
//   - falling into a void: nothing to land on along his path for VoidLookS seconds and no ground VoidProbeM under him,
//     once he is VoidBelowEdgeM under the ground he left and dropping at VoidFallMs or faster (a jump over a gap passes
//     over the void near its top, and a glide is never judged). The Rimegorge's swing chasms are 16 to 52 m deep.
//   - the chapter's kill height and pits.
// Not lethal: everything under LethalDropM. From HardDamageFromM up the hard landing costs health, scaled with the drop,
// and never takes the last of it; its stagger grows with the drop too.
#include <cmath>

namespace LGCore
{
	namespace Fall
	{
		constexpr float LethalDropM = 13.f;
		constexpr float VoidProbeM = 20.f;
		constexpr float VoidBelowEdgeM = 4.f;
		constexpr float VoidFallMs = 6.f;          // m/s downwards
		constexpr float VoidLookS = 1.2f;          // seconds of his path looked along for something to land on
		constexpr float ImpactWatchS = 0.6f;       // a lethal landing this close: the lens stops and watches it
		constexpr float HardLandM = 4.f;           // the hard landing (LGCore::LandingTier's line)
		constexpr float HardDamageFromM = 6.f;
		constexpr float HardDamageMinShare = 0.06f; // of his full health, at HardDamageFromM
		constexpr float HardDamageMaxShare = 0.35f; // just under LethalDropM
		constexpr float HardLandS = 0.32f, HardLandMaxS = 0.75f;
		// the death: the cry this far in, the fade from here over FadeS, the defeat (the death page or the bots' respawn) at DefeatAtS
		constexpr float CryAtS = 0.12f, FadeAtS = 1.0f, FadeS = 0.55f, DefeatAtS = 1.6f;
		// trapped in a pit or a hole he fell into with no rim to hop, no headway for this long: the same death (no free
		// lift back to the rim)
		constexpr float TrappedS = 6.f;
		// where he comes back: the last ground he stood on before the gap, moved this far back from its edge
		constexpr float BackOffM = 1.5f;
		// ... unless the chapter's own checkpoint already stands this close to it
		constexpr float NearCheckpointM = 8.f;

		enum class ELanding { Soft, Hard, Lethal };

		inline ELanding Landing(float DropM)
		{
			if (DropM >= LethalDropM) return ELanding::Lethal;
			return DropM >= HardLandM ? ELanding::Hard : ELanding::Soft;
		}

		// share of his full health a landing costs (0 under HardDamageFromM, HardDamageMaxShare from LethalDropM up; never
		// lethal by itself, see Damage)
		inline float DamageShare(float DropM)
		{
			if (DropM < HardDamageFromM) return 0.f;
			const float U = (DropM - HardDamageFromM) / (LethalDropM - HardDamageFromM);
			return HardDamageMinShare + (HardDamageMaxShare - HardDamageMinShare) * (U > 1.f ? 1.f : U);
		}

		// the health a landing he lives through takes: its share, leaving him at least 1, at any drop. A lethal drop's death
		// is ALGCharacter::BeginFallDeath's (the defeat follows it); one that reaches this cost had no death (the bots' and
		// QA's rescue, a scene holding him) and costs as the hardest landing
		inline float Damage(float DropM, float Health, float MaxHealth)
		{
			const float Want = DamageShare(DropM) * MaxHealth;
			const float Most = Health - 1.f;
			return Most <= 0.f ? 0.f : (Want < Most ? Want : Most);
		}

		// seconds the hard landing holds him: 0.32 s at 4 m, growing to 0.75 s just under the lethal drop
		inline float HardLandSeconds(float DropM)
		{
			if (DropM < HardLandM) return 0.f;
			const float U = (DropM - HardLandM) / (LethalDropM - HardLandM);
			return HardLandS + (HardLandMaxS - HardLandS) * (U > 1.f ? 1.f : U);
		}

		// a void fall: falling (not gliding, not on a chain or in a scene) at VoidFallMs or faster, VoidBelowEdgeM or more
		// under the ground he left, nothing along his path for VoidLookS and no ground VoidProbeM under him
		inline bool Void(bool bFalling, bool bGliding, float VzMs, float BelowEdgeM, bool bLandsOnPath, bool bGroundUnder)
		{
			return bFalling && !bGliding && VzMs <= -VoidFallMs && BelowEdgeM >= VoidBelowEdgeM && !bLandsOnPath && !bGroundUnder;
		}

		// a body under his fall is neither the ground nor the lack of it. The judge's two
		// traces (the sweep along his path, the line under him) are made on the pawn channel and a foe under him would
		// hide the ground from them. Each body met is left out and the trace made again, BodyPasses times at most, as
		// the pit probes do
		// (LGCore::Pit::ProbeRead). Only what lies past the body counts: a foe falling beside him into a real chasm has
		// nothing under it, and that fall is still his death
		constexpr int BodyPasses = 4;
		enum class EMet { Nothing, Body, Solid };
		// Trace(Pass) makes the trace without the bodies met on the passes before it and says what it met (on Body the
		// caller leaves that body out of the next one). True when it met something solid: ground, rock, a wall
		template <typename FTrace> inline bool SolidPastBodies(FTrace&& Trace)
		{
			for (int Pass = 0; Pass < BodyPasses; ++Pass)
			{
				const EMet Met = Trace(Pass);
				if (Met != EMet::Body) return Met == EMet::Solid;
			}
			return false;
		}

		// a lethal landing close enough that nothing he does can change it: the lens stops at the edge and watches
		inline bool ImpactDue(float DropAtLandM, float SecondsToLand, bool bGliding)
		{
			return !bGliding && SecondsToLand >= 0.f && SecondsToLand <= ImpactWatchS && Landing(DropAtLandM) == ELanding::Lethal;
		}

		// where on a ballistic path (metres, seconds; g in m/s^2 downwards) he is after T seconds: Z only
		inline float PathZ(float Z0, float VzMs, float G, float T) { return Z0 + VzMs * T - 0.5f * G * T * T; }

		// the respawn spot by the gap: LastSafe moved BackOffM metres away from where he fell (2D, metres); when he fell
		// straight down where he stood, LastSafe itself
		inline void BackFromEdge(float SafeX, float SafeY, float FellX, float FellY, float& OutX, float& OutY)
		{
			const float DX = SafeX - FellX, DY = SafeY - FellY;
			const float L = std::sqrt(DX * DX + DY * DY);
			if (L < 0.05f) { OutX = SafeX; OutY = SafeY; return; }
			OutX = SafeX + DX / L * BackOffM;
			OutY = SafeY + DY / L * BackOffM;
		}

		// the gap spot is used over the chapter's checkpoint unless that checkpoint already stands by the gap
		inline bool UseGapSpot(bool bHaveGap, float DistToCheckpointM) { return bHaveGap && DistToCheckpointM > NearCheckpointM; }

		// (ch6road): the checkpoint itself. A respawn or a start at a checkpoint sets him down where a trace from the
		// chapter's top stops (ALGGameMode::PlaceArinJs: 50 m over the map's zero, 90 m from Chapter IV on, on the
		// WorldStatic channel). Rock, cliff and wall scenery lets that channel through; a piece in the engine's own
		// collision does not. A mark that says its own height is looked for from MarkFromUpM over that height down to
		// MarkLookDownM under it instead, and he is set on what that meets (at the height itself when it meets
		// nothing). Tools/checkpoint_seat.py and Tests/checkpoint_marks_test.py hold every chapter's marks to the level
		// file
		constexpr float MarkFromUpM = 2.f;
		constexpr float MarkLookDownM = 30.f;
	}
}
