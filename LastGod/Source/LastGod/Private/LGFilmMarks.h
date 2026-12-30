// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the film team (the orange lines of the charge belong in the game, not in a take): -devNoMarks, beside -devNoHUD, for a
// take from the test app: the shapes that warn on the ground (the war-beast's line, the bosses' rings and lanes, the warden's
// throw) are made and laid as always and only not drawn, so the fight runs the same. A store build has no such option
// (Tools/shipping_strip_gate.py). Called once for each shape, as it is made.
#pragma once

#include "CoreMinimal.h"
#include "LastGod.h"
#include "Components/PrimitiveComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace LGFilm
{
	inline void GroundMark(UPrimitiveComponent* C)
	{
#if !UE_BUILD_SHIPPING
		static const bool bOff = FParse::Param(LGLaunch::Line(), TEXT("devNoMarks"));
		if (bOff && C) C->SetHiddenInGame(true);
#endif
	}
}
