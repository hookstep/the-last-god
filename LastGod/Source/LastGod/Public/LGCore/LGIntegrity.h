// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The open stand-in for the check that a copy of the game is the store's own. The shipped game's check is not in this
// repository; here the answer is always Unknown (Private/LGIntegrityRuntimeOpen.cpp). Only what other files need from it is kept.
#pragma once

namespace LGCore
{
	struct Integrity
	{
		enum class EVerdict { Unknown = 0, Genuine = 1, NotGenuine = 2 };
	};
}
