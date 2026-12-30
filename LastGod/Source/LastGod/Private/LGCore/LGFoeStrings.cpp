// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGFoeStrings.h"

#include <cstring>

namespace LGCore
{
	int FoeStrings::VeyrBlows(int Phase, VeyrFight::EAttack A, bool bFair)
	{
		if (bFair) return Phase >= 3 && (A == VeyrFight::EAttack::Strike || A == VeyrFight::EAttack::FollowUp) ? 2 : 1;
		switch (A)
		{
		case VeyrFight::EAttack::Strike: return Phase >= 3 ? 3 : 2;
		case VeyrFight::EAttack::FollowUp: return Phase >= 2 ? 3 : 2;
		default: return 1;
		}
	}

	const char* FoeStrings::Next(const char* What)
	{
		return What && std::strcmp(What, "sweep") == 0 ? "slam" : "sweep";
	}
}
