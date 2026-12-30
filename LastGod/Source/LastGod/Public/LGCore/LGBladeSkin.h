// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// what a bought blade looks like on Arin, engine-free so Tests/LGShopTryTests.cpp holds it. The vent burned out to
// white, the painted magenta rim stayed and the links took a faint tint, so nobody could tell the blades apart. His own
// blade has no entry here and keeps every value it had (ULGTetherComponent never touches a material for it).
#pragma once

#include <algorithm>
#include <cmath>
#include <string>

namespace LGCore
{
	struct BladeSkin
	{
		float Vent[3];     // the vent's light, linear, as drawn (its heat is on top of it): low enough that the tone curve keeps the colour
		float Rim[3];      // the painted rim round the vent and its splashes, where the material knows SkinColor
		float Edge[3];     // the honed edge's pulse while the brand is swung
		float BodyPaint;   // the painted steel's strength (1 = as painted)
		float Body[3];     // and its light: laid over the darker paint, so that the hue shows by night and in the snow
		float BodyMask;    // where that light lies: 0 on the whole steel, 1 on the splashes round the vent alone (the glow mask)
		float LinkBase[3]; // the links' iron
		float LinkHot[3];  // and what they burn with
		float LinkMetal, LinkRough; // how the iron takes the light (his own: rust, 0 and 0.85)
		float LinkLeast;   // every thrown link's least heat (his own: 0.07)
		float Coil[3];     // the light of the coil on his forearm
		float CoilPaint;   // and its painted iron's strength
		float Flicker;     // 0 steady .. 1: how much of the light comes and goes like far lightning

		static bool Of(const std::string& Id, BladeSkin& Out)
		{
			// (vent, rim, edge, the steel's paint, its light and where that lies, the links' iron, what they burn with, metal, rough, least heat, the coil's light and paint, flicker)
			// black iron, the lake's teal
			static const BladeSkin Ashbound = { { 0.f, 1.0f, 0.80f }, { 0.f, 0.55f, 0.45f }, { 0.f, 1.1f, 0.88f }, 0.34f, { 0.f, 0.45f, 0.36f }, 1.f,
				{ 0.02f, 0.05f, 0.048f }, { 0.f, 0.62f, 0.50f }, 0.8f, 0.35f, 0.16f, { 0.f, 0.05f, 0.04f }, 0.45f, 0.f };
			// dark indigo, a violet-blue light like far lightning
			static const BladeSkin Storm = { { 0.33f, 0.22f, 1.6f }, { 0.30f, 0.20f, 1.2f }, { 0.50f, 0.34f, 2.0f }, 0.38f, { 0.016f, 0.011f, 0.075f }, 0.f,
				{ 0.06f, 0.048f, 0.22f }, { 0.35f, 0.24f, 1.10f }, 0.6f, 0.35f, 0.15f, { 0.014f, 0.010f, 0.080f }, 0.50f, 0.35f };
			// pale gold, warm
			static const BladeSkin Founder = { { 1.7f, 0.90f, 0.14f }, { 1.10f, 0.56f, 0.07f }, { 1.8f, 0.95f, 0.16f }, 0.48f, { 0.21f, 0.128f, 0.036f }, 0.f,
				{ 0.82f, 0.54f, 0.19f }, { 1.00f, 0.52f, 0.08f }, 0.7f, 0.35f, 0.10f, { 0.17f, 0.095f, 0.018f }, 0.65f, 0.f };
			if (Id == "bld_ashbound") Out = Ashbound;
			else if (Id == "bld_stormglass") Out = Storm;
			else if (Id == "bld_founder") Out = Founder;
			else return false;
			return true;
		}

		// far lightning, not a lamp with a loose wire: every 3 to 5 s the light swells within a quarter of a second and dies down over one, never two
		// swells within 2 s and never dark (between 1 - 0.45 x Flicker and 1 + 0.45 x Flicker of itself)
		static constexpr double FlickerBeat = 4.0;
		static float FlickerAt(double Seconds, float Flicker)
		{
			if (Flicker <= 0.f) return 1.f;
			const double Beat = std::floor(Seconds / FlickerBeat), In = Seconds - Beat * FlickerBeat;
			// (each beat begins its swell elsewhere in its first 1.6 s and has its own strength)
			const double R = std::sin(Beat * 12.9898) * 43758.5453, F = R - std::floor(R), T = In - 1.6 * F;
			const double Up = std::clamp(T / 0.25, 0.0, 1.0), Down = std::clamp((T - 0.25) / 1.4, 0.0, 1.0);
			const double Swell = Up * Up * (3.0 - 2.0 * Up) * (1.0 - Down * Down * (3.0 - 2.0 * Down)) * (0.6 + 0.4 * (1.0 - F));
			return 1.f + Flicker * static_cast<float>(-0.45 + 0.9 * Swell);
		}
	};
}
