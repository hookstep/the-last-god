// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LastGod.h"
#include "LGPacks.h"
#include "LGHighTierRuntime.h"
#include "LGBenchmark.h"
#include "LGDarshanTestLoop.h"
#include "Modules/ModuleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "HAL/IConsoleManager.h"
#include "DynamicRHI.h"
#include "ShaderPipelineCache.h"
#include "Kismet/KismetSystemLibrary.h"

DEFINE_LOG_CATEGORY(LogLastGod);

#if UE_BUILD_SHIPPING
static FString GLGTriggerLine; // (written once, at the module's start)
const TCHAR* LGLaunch::Line() { return *GLGTriggerLine; }
void LGLaunch::AddFromTrigger(const TCHAR* Switches) { GLGTriggerLine += Switches; }
#else
const TCHAR* LGLaunch::Line() { return FCommandLine::Get(); }
void LGLaunch::AddFromTrigger(const TCHAR* Switches) { FCommandLine::Append(Switches); }
#endif

// the engine trims the graphics command pool at the end of every frame
// (FVulkanCommandBufferPool::FreeUnusedCmdBuffers with bTrimMemory, then vkTrimCommandPool) which not every driver
// takes well. The trim only hands an idle pool's spare memory back to the driver, so the game points the engine's
// vkTrimCommandPool entry at a no-op once the Vulkan RHI is up. lg.VkTrim 1 (read at start) keeps the engine's trim.
bool GLGVkTrimSkipped = false;
static TAutoConsoleVariable<int32> CVarLGVkTrim(TEXT("lg.VkTrim"), 0, TEXT("1.0.28: 1 keeps the engine's per-frame vkTrimCommandPool; 0 skips it"), ECVF_ReadOnly);

#if PLATFORM_ANDROID
namespace VulkanDynamicAPI
{
	// the engine's own entry (VulkanLoader.h: ENUM_VK_ENTRYPOINTS, PFN_vkTrimCommandPool), loaded at device creation
	extern void (*vkTrimCommandPool)(void* Device, void* CommandPool, uint32 Flags);
}
static void LGSkipTrimCommandPool(void*, void*, uint32) {}
#endif

static bool GLGPsoBatchingPaused = false;

class FLastGodModule : public FDefaultGameModuleImpl
{
public:
	virtual void StartupModule() override
	{
		// the performance benchmark's trigger file (a Shipping phone build reads no command line), before any subsystem
		// reads the switches
		LGBench::ReadTrigger();
		FCoreDelegates::OnPostEngineInit.AddLambda([]()
		{
			// mount the Play packs already on the phone before the first map loads (LGPacks.h)
			LGPacks::Startup();
			// the proven high tier's anisotropic filtering (LGCore/LGHighTier.h); every other device unchanged
			LGHighTierRuntime::Apply();
			// the darshan's test loop, only when the launch intent asks for it (LGDarshanTestLoop.h)
			LGDarshanTestLoop::Startup();
			// Wave 2: keep the screen on while the game is in front. 1.0.42: the iPhone too (its auto-lock suspended
			// the game mid-cutscene, and the iPhone bench mid-run)
#if PLATFORM_ANDROID || PLATFORM_IOS
			UKismetSystemLibrary::ControlScreensaver(false);
#endif
#if PLATFORM_ANDROID
			const bool bVulkan = GDynamicRHI && FCString::Strcmp(GDynamicRHI->GetName(), TEXT("Vulkan")) == 0;
			if (bVulkan && CVarLGVkTrim.GetValueOnAnyThread() == 0 && VulkanDynamicAPI::vkTrimCommandPool)
			{
				VulkanDynamicAPI::vkTrimCommandPool = &LGSkipTrimCommandPool;
				GLGVkTrimSkipped = true;
			}
			UE_LOG(LogLastGod, Log, TEXT("Vulkan command pool trim: %s (RHI %s)"), GLGVkTrimSkipped ? TEXT("skipped") : TEXT("engine's"), GDynamicRHI ? GDynamicRHI->GetName() : TEXT("none"));
#endif
		});
		// no new bundled-PSO-cache batches while the game is in the background, so a player who leaves during the
		// first-run compile is not waiting behind a queue of compiles when Android tears the surface down or brings it
		// back. Both delegates run on the game thread (LaunchAndroid.cpp queues them as APP_EVENT_RUN_CALLBACK); the
		// flag keeps the engine's pause count balanced.
		FCoreDelegates::ApplicationWillEnterBackgroundDelegate.AddLambda([]()
		{
			if (GLGPsoBatchingPaused) return;
			FShaderPipelineCache::PauseBatching();
			GLGPsoBatchingPaused = true;
			UE_LOG(LogLastGod, Log, TEXT("Background: PSO cache batching paused (%u precompiles left)"), FShaderPipelineCache::NumPrecompilesRemaining());
		});
		FCoreDelegates::ApplicationHasEnteredForegroundDelegate.AddLambda([]()
		{
			if (!GLGPsoBatchingPaused) return;
			FShaderPipelineCache::ResumeBatching();
			GLGPsoBatchingPaused = false;
			UE_LOG(LogLastGod, Log, TEXT("Foreground: PSO cache batching resumed"));
		});
	}
};

IMPLEMENT_PRIMARY_GAME_MODULE(FLastGodModule, LastGod, "LastGod");
