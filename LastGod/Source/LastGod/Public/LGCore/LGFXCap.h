// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the caps on the
// frost giant's mist and steam. Engine-free, so the unit tests hold them.
#pragma once

#include <algorithm>

namespace LGCore::FXCap
{
	// one cold mist at a time: a new one retires the older (it was spawned on every freeze pulse and stacked)
	constexpr int MaxLiveMist = 1;
	// a spawned mist is told to stop after this long (its particles then fade out on their own)
	constexpr float MistLife = 1.6f;
	// no spawned mist larger than this (the pulses ran 1.2 to 2.2, the drowned-giant mist 2.0)
	constexpr float MistScaleMax = 0.9f;
	// the steam and mist clouds a blow or slam on him makes: at most one every this many seconds
	constexpr float CloudGap = 0.8f;
	// the clouds his hits and slams make, at most this scale (the steam ran at 2.0 to 2.8 on every blow)
	constexpr float HitCloudScaleMax = 0.7f;

	// the FX.json events of a yard of sand that the loading gate warms with the blood spurts
	// (ULGFXSubsystem::WarmHitEffects), so that no first use is compiled in the middle of a fight
	inline constexpr const char* WarmedYardEvents[] = { "dbSandKick", "dbSandPuff", "dbSandCloud", "dbSandPlume", "dbSandBurst", "dbGrit", "dbBlood", "dbSpark" };

	// The FX.json events whose systems FURY, a slam and Veyr's struck iron throw: NS_Spark_Burst, NS_Impact_Concrete
	// and NS_Impact_Metal hold emitters computed on the graphics chip, and OpenGL links such a program only when it
	// first runs. Under lg.WarmFury the loading gate asks for their pipelines, and under lg.GateDrawSeconds it then
	// runs them (below)
	inline constexpr const char* WarmedFuryEvents[] = { "fury", "shockwave", "crack", "veyrHit" };
	inline constexpr const char* ShockwavePath = "/Game/VFX/NS_Shockwave.NS_Shockwave";
	inline constexpr const char* ScorchPath = "/Game/VFX/Materials/MD_Scorch.MD_Scorch";
	inline constexpr const char* RingPath = "/Game/VFX/Materials/MD_ShockRing.MD_ShockRing";
	// a frame can stand for two seconds while a program links, so seconds alone would end it after the first: this many frames
	// as well, but never more than this long over the seconds asked for
	constexpr int GateDrawFrames = 10;
	constexpr float GateDrawOver = 6.f;
	// They run while the gate stands in any case: from the moment the last pipeline is in (the gate waits half a second more to be
	// sure), or, when some are still missing, from so long before its cap, which ends it whatever they are doing
	constexpr float GateDrawLead = 4.f;
	inline bool GateDrawStarts(bool bAllIn, float GateTime, float GateCap) { return bAllIn || GateTime >= GateCap - GateDrawLead; }
	// does the gate draw the effects before it lifts? Not at the title screen (nobody fights there; New Game loads again)
	inline bool GateDraws(bool bWarmFury, float WantSeconds, bool bTitle) { return bWarmFury && WantSeconds > 0.f && !bTitle; }
	// and is it done?
	inline bool GateDrawDone(float Seconds, int Frames, float WantSeconds) { return (Seconds >= WantSeconds && Frames >= GateDrawFrames) || Seconds >= WantSeconds + GateDrawOver; }

	inline int RetireBeforeSpawn(int Live) { return std::max(0, Live - MaxLiveMist + 1); }
	inline float MistScale(float Asked) { return std::min(Asked, MistScaleMax); }
	inline float PulseMistScale(float Strength) { return MistScale(0.55f + 0.3f * std::clamp(Strength, 0.f, 1.f)); }
	inline bool CloudAllowed(double Now, double Last) { return Last < 0.0 || Now - Last >= CloudGap; }
}
