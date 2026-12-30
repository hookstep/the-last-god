// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the small rules of the sound layer, engine-free so Tests/run-tests.sh checks them without the engine
// (LGAudio, LGCharacter, LGEnemy and LGAnimInstance call these; they hold no copy of their own):
//   TakePicker      one take of a family at random, never the same take twice running
//   PitchJitter     a random pitch offset inside +/- the family's jitter (semitones)
//   VoiceCap        whether a family already playing N voices may start another
//   LandingTier     which landing sound a fall of so many metres earns
//   FootPlant       a foot's height crossing down through the plant line while grounded is one step
//   HitStopFloor    a hit-stop never shorter than whole frames at the device's frame rate
#pragma once

#include <string>

namespace LGCore
{
	struct TakePicker
	{
		int Last = -1;
		// U in [0, 1): a uniform random number. With one take there is nothing to vary
		int Pick(int Takes, double U);
	};

	float PitchJitter(float Jitter, double U);

	// Cap <= 0: no cap
	bool VoiceCapAllows(int Playing, int Cap);

	enum class ELanding { None, Soft, Hard };
	// a step down (under 0.6 m) is no landing sound beyond the step itself; 4 m or more is the hard landing (the same line
	// as the camera's landing dip)
	ELanding LandingTier(float FallMetres);

	struct FootPlant
	{
		float PlantCm = 3.f;     // the plant line above the sole's rest height
		float LiftCm = 6.f;      // a foot must rise this far before it can plant again (no double steps on jitter)
		bool bArmed = false;
		// true on the frame the foot plants
		bool Update(float HeightCm, bool bGrounded);
	};

	// Seconds of hit-stop, raised to MinFrames whole frames at Fps (Fps <= 0: unchanged)
	float HitStopFloor(float Seconds, float Fps, int MinFrames = 2);

	// surface names a step can have; anything else is the map's default
	bool IsKnownSurface(const std::string& Surface);
}
