// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGHighTierRuntime.h"
#include "LGCore/LGHighTier.h"
#include "LGSave.h"
#include "LastGod.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMemory.h"
#if PLATFORM_ANDROID
#include "Android/AndroidPlatformMisc.h"
#endif

static TAutoConsoleVariable<int32> CVarHighTierQuality(TEXT("lg.HighTierQuality"), 1,
	TEXT("1.0.45: the proven high tier (iPhone 15 Pro and later; the flagship Android GPUs with 8 GB once measured, LGCore::HighTier::AndroidMeasured) runs 4x anisotropic filtering. 0: every device keeps its scalability's own value"));

namespace LGHighTierRuntime
{
	void Apply()
	{
#if PLATFORM_ANDROID || PLATFORM_IOS
		static bool bDone = false;
		if (bDone) return;
		bDone = true;
		const long long Ram = static_cast<long long>(FPlatformMemory::GetConstants().TotalPhysical);
#if PLATFORM_ANDROID
		const std::string Gpu = TCHAR_TO_UTF8(*FAndroidMisc::GetGPUFamily());
		const bool bIOS = false;
#else
		const std::string Gpu;
		const bool bIOS = true;
#endif
		const bool bProven = LGCore::HighTier::IsProven(bIOS, ULGSaveSubsystem::Allow60(), Gpu, Ram);
		const int Aniso = LGCore::HighTier::AnisotropyFor(CVarHighTierQuality.GetValueOnGameThread() != 0, bIOS, ULGSaveSubsystem::Allow60(), Gpu, Ram);
		IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("r.MaxAnisotropy"));
		const int32 Was = Var ? Var->GetInt() : -1;
		// at the device profile's own priority: above the scalability groups (a Graphics preset or the frame-rate governor's
		// step cannot lower it, and the engine notes that at Log level, not as a warning), below the console and the bench's
		// ablations; never lower than it already was
		if (Aniso > 0 && Var) Var->Set(FMath::Max(Was, Aniso), ECVF_SetByDeviceProfile);
		UE_LOG(LogLastGod, Log, TEXT("High tier: %s (GPU \"%s\", %.1f GiB): anisotropy %d -> %d"), bProven ? TEXT("proven") : TEXT("no"), UTF8_TO_TCHAR(Gpu.c_str()), Ram / 1073741824.0, Was, Var ? Var->GetInt() : -1);
#endif
	}
}
