// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// footsteps on the foot plant, by the surface under the foot.
//   A step is a foot's height (ULGAnimInstance's feet after IK) coming down onto the ground while the body is grounded and
//   walking (LGCore::FootPlant, against the foot's own resting height). The surface is the first rule of
//   Content/Data/Surfaces.json found in the names under the foot (physical material, mesh, component, actor), else the
//   map's default. The level follows the gait: walk, jog, sprint. Foes use the same, with their own quieter family
//   (foestep.<surface>; a giant's tread step.giant); a body with no evaluated feet steps by distance.
#pragma once

#include "CoreMinimal.h"
#include "LGCore/LGAudioPick.h"

class ACharacter;

namespace LGFootsteps
{
	struct FState
	{
		LGCore::FootPlant Plant[2];
		float Rest[2] = { 1e6f, 1e6f };   // each foot's lowest height lately (its sole on the ground), cm
		float Accum = 0.f;                // the distance fallback's travel since the last step, cm
		int32 NextFoot = 0;
	};

	// the surface under a point: snow, ice, ash, stone or wood; What gets the name that decided it
	LASTGOD_API FName SurfaceAt(const UWorld* World, const FVector& At, const AActor* Ignore, FString* What = nullptr);

	// one frame: plays the steps that land in it. bCanStep is false while rolling, sidestepping, in a cutscene or in the air.
	// Family is "step" (Arin) or "foestep"; bGiant uses the giant's tread
	LASTGOD_API void Tick(ACharacter* Body, FState& S, float Dt, bool bCanStep, const TCHAR* Family, bool bGiant = false);
}
