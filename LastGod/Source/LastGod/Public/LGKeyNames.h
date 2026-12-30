// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the names a desktop line gives the keys (LGCore::Wire::KeyNames), as they are bound now: the
// defaults, the player's own keys from Settings > Key Bindings, or the pad's buttons while a pad is plugged in.
#pragma once

#include "CoreMinimal.h"
#include "LGCore/LGControlsWire.h"

namespace LGKeyNames
{
	LGCore::Wire::EInput Input();
	LGCore::Wire::KeyNames Now(const UObject* WorldContext);
}
