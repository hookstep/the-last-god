// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#pragma once

#include "CoreMinimal.h"

LASTGOD_API DECLARE_LOG_CATEGORY_EXTERN(LogLastGod, Log, All);
// the per-frame Vulkan command pool trim was replaced by a no-op (LastGod.cpp); the bot report carries it
extern LASTGOD_API bool GLGVkTrimSkipped;

// The one place where the game reads its launch switches (-dev...=, all of them are for tests and tools). A store build takes
// none from outside: it knows only what the benchmark's trigger file asked for (LGBench::ReadTrigger).
// Nothing else in Source/ may read FCommandLine (Tools/shipping_strip_gate.py).
namespace LGLaunch
{
	LASTGOD_API const TCHAR* Line();
	void AddFromTrigger(const TCHAR* Switches); // before the first subsystem, on the game thread
}
