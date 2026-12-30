// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the curves of FIRE's flame, engine-free (the actors in LGSurgeFX.h only place spheres by these numbers, so the unit
// tests can check what a player sees: the flame reaches out, is bright enough to read, never covers the screen, and the whole
// thing is a handful of cheap additive spheres on every tier, LowEnd included).
//   BlastPuff   one puff of the flame stream: how far along the cone's reach, how big, how bright, how red
//   BurnPuff    the hit flash (first 0.2 s) and the burn that follows on what FIRE reached
#pragma once

namespace LGCore
{
namespace SurgeFx
{
	constexpr int BlastPuffs = 6;          // spheres in one FIRE; the LowEnd budget (a handful) is the same on every tier
	constexpr float BlastLife = 0.62f;     // seconds from the cast to the last puff gone
	constexpr float BlastPuffLife = 0.42f; // one puff's own life; puff I starts I * BlastStagger after the cast
	constexpr float BlastStagger = 0.04f;
	constexpr float MaxRadiusCm = 90.f;    // no puff wider than this at Strength 1 (the sphere mesh is 100 cm across: radius 50 at scale 1)
	constexpr float BurnFlashLife = 0.2f;
	constexpr int BurnPuffs = 3;
	// (the village gate's stills: every puff was a pale disc with a hard rim, the hit flash one that hid the man and a
	// third of the picture): the actors paint a puff as a soft light round the real flames (NS_Fire), not as a ball
	constexpr float GlowFalloff = 6.f;  // M_Orb's (N.V)^Falloff: bright at the heart, nothing left at the rim (2.2 drew the disc)
	constexpr float GlowGain = 2.6f;    // M_Orb's Intensity for a puff's 1 (at 5 the whole sphere was one pale yellow)
	constexpr float LensShare = 0.25f;  // no puff's radius is more than this share of its distance from the lens
	inline float LensRadius(float RadiusCm, float FromLensCm) { const float Most = FromLensCm * LensShare; return RadiusCm < Most ? RadiusCm : Most; }

	struct Puff { bool bAlive = false; float Along = 0.f; float RadiusCm = 0.f; float Intensity = 0.f; float Heat = 0.f; float LateralCm = 0.f; };
	// the light a puff adds at Share (0 heart .. 1 rim) of its radius, as M_Orb draws it
	float GlowAt(const Puff& P, float Share);
	// Index 0..BlastPuffs-1 at Age seconds after the cast; Strength 1 normal, up to 1.5 under Fury
	Puff BlastPuff(int Index, float Age, float Strength);
	// the burn on a target: puff 0 is the hit flash (big, 0.2 s), 1 and 2 the flames (small, flickering, to Life)
	Puff BurnPuff(int Index, float Age, float Life, float Scale);
	// the flat area the whole blast covers at once at Age (cm^2 of sphere disc): the overdraw a tablet pays
	float BlastAreaCm2(float Age, float Strength);
}
}
