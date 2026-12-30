// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGUpdateRule.h"

namespace LGCore
{
	UpdateRule::EFlow UpdateRule::Choose(int Availability, int Priority, bool bFlexibleOk, bool bImmediateOk)
	{
		// an immediate update already started (the player left the full-screen flow): resume it
		if (Availability == InProgress) return bImmediateOk ? EFlow::Immediate : EFlow::None;
		if (Availability != Available) return EFlow::None;
		if (Priority >= ImmediatePriority && bImmediateOk) return EFlow::Immediate;
		if (bFlexibleOk) return EFlow::Flexible;
		return EFlow::None;
	}
}
