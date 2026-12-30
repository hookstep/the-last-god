// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Clips sampled at the clock their owner keeps and laid over one another: no montage and no state machine, so the pose on
// screen is exactly the frame the owner names (the Drumback's two men and the beast under them, LGDrumbackRuntime.h).
// The owner holds the clips; this holds only which ones, where in them, and how much of each.
#pragma once

#include "CoreMinimal.h"

class UAnimSequenceBase;
struct FPoseContext;

struct FLGClipMix
{
	static constexpr int32 Max = 4;
	const UAnimSequenceBase* Seq[Max] = {};
	float Time[Max] = {};
	float Share[Max] = {};
	int32 Num = 0;

	void Reset() { Num = 0; }
	// the first clip is the whole pose, each later one is laid over what is there by its share (0..1)
	void Add(const UAnimSequenceBase* Clip, float At, float InShare = 1.f);
	// the mix into a pose of the clips' skeleton; false: nothing to show, the pose is left as it was
	bool Sample(FPoseContext& Output) const;
};
