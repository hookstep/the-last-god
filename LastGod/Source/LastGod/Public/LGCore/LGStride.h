// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// How far the stick is pushed, and the pace that gives (engine-free, Tests/LGDrakeFightTests.cpp checks it).
// 1.0.49: his walk and his
// run are made for two paces, 1.8 and 5.9 m/s (measured on the snow, look walk1: at 1.6 his standing foot crept back at 21 cm/s). A push of 14 % carried him at 0.8 m/s on the feet of the run. So a light push
// walks at the walk's own pace, a fuller one jogs, and nothing carries him at a pace between that no clip has.
#pragma once

namespace LGCore
{
	namespace Stride
	{
		constexpr float WalkCmS = 180.f, JogCmS = 590.f;
		constexpr float StrollUnder = 0.42f, StrollUntil = 0.5f;	// (two edges: a thumb resting on one does not flicker)
		constexpr float StickRest = 0.15f;							// of a controller stick's throw: under it the stick is at rest (worn ones rest at 2 to 10 %)
		constexpr float LeastJog = 0.75f;							// 4.4 m/s, the slowest the run's clips still carry
		inline bool Strolls(float Push, bool bWas) { return Push > 0.f && Push < (bWas ? StrollUntil : StrollUnder); }
		// the share of his top speed for this push (his top speed is WalkCmS while he strolls)
		inline float Share(float Push, bool bStroll) { return Push <= 0.f ? 0.f : bStroll || Push >= 1.f ? 1.f : Push < LeastJog ? LeastJog : Push; }

		// what a body without a push may be shown. A man who has just stopped is offered the stops and the standing
		// idles, never a turn on the spot: with those in reach he was drawn in one, a low wide stride with his arms out, and
		// stood like that until he was calm (0.8 s; in the temple's courts, where no ready stance covers it). A turn is
		// offered once he has stood a moment and does turn; standing still and not turning he only idles
		enum class EStand { Stop, Turn, Calm };
		constexpr float TurnsFrom = 25.f, CalmAfter = 0.8f, TurnsAfter = 0.3f;	// (degrees a second; seconds stood)
		inline EStand Stand(float StillTime, float YawRate)
		{
			if (YawRate >= TurnsFrom) return StillTime > TurnsAfter ? EStand::Turn : EStand::Stop;
			return StillTime > CalmAfter ? EStand::Calm : EStand::Stop;
		}
	}
}
