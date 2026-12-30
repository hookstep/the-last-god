// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the proven high tier's cheap quality (rules: LGCore/LGHighTier.h). Apply runs once at start-up (LastGod.cpp, after
// the device profile and the packs): on a proven device it sets r.MaxAnisotropy to 4 at the device profile's priority, so
// neither a Graphics preset nor the scalability groups lower it again. lg.HighTierQuality 0 leaves every device as it was.
#pragma once

#include "CoreMinimal.h"

namespace LGHighTierRuntime
{
	void Apply();
}
