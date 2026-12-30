// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
using EpicGames.Core;
using UnrealBuildTool;

public class LastGod : ModuleRules
{
	public LastGod(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput",
			"AIModule", "NavigationSystem", "Niagara", "ProceduralMeshComponent",
			"UMG", "Slate", "SlateCore"
		});
		// the move bot reads stat unit's numbers (GGameThreadTime, GRenderThreadTime, RHIGetGPUFrameCycles)
		PrivateDependencyModuleNames.AddRange(new string[] { "RenderCore", "RHI" });
		// Content/Data/Look.json (ULGLookSubsystem)
		PrivateDependencyModuleNames.AddRange(new string[] { "Json" });
		// the touch menu reads the screen's physical density (FPlatformApplicationMisc::GetPhysicalScreenDensity)
		PrivateDependencyModuleNames.Add("ApplicationCore");
		// LGSolid reads a body setup's trace flag (a body is pushed out of closed shapes only)
		PrivateDependencyModuleNames.Add("PhysicsCore");
		// the usage events and the optional player record (LGEventsRuntime, LGAccountRuntime); neither has an address in this repository
		PrivateDependencyModuleNames.Add("HTTP");
		// native foot IK (AnimationCore's two-bone solver) in ULGAnimInstance
		PrivateDependencyModuleNames.AddRange(new string[] { "AnimationCore" });
		// the Game Animation Sample's motion matching drives the body's locomotion (ULGDriverAnimInstance)
		// (IKRig too: ABP_LastGodArin / ABP_LastGodFoe retarget from the driver, and this module's constructors load them;
		// without the dependency IKRig loaded after them and their Retarget Pose From Mesh node deserialised as unknown)
		PublicDependencyModuleNames.AddRange(new string[] { "PoseSearch", "AnimGraphRuntime", "IKRig" });
		// people's own faces with grooms (LG::AttachMetaFace)
		PrivateDependencyModuleNames.Add("HairStrandsCore");
		// Sequencer cutscenes (ALGChapterDirector), save games
		PrivateDependencyModuleNames.AddRange(new string[] { "LevelSequence", "MovieScene", "AudioMixer", "CinematicCamera" });
		// the shrine's darshan film (ULGDarshan: a media player on a loose Content/Movies file; the platforms' players
		// are the engine's default AndroidMedia, AvfMedia and WmfMedia plugins)
		PrivateDependencyModuleNames.Add("MediaAssets");
		// (and MediaUtils: the film's frames are counted as they reach its texture, FMediaDelegates)
		PrivateDependencyModuleNames.Add("MediaUtils");
		// the music QA renders audio offline (-deterministicaudio: the non-realtime mixer, nothing to the speakers)
		DynamicallyLoadedModuleNames.Add("NonRealtimeAudioRenderer");

		// the Play In-App Review prompt (LastGod_UPL.xml adds the library and the Java call; Launch has the JNI glue)
		if (Target.Platform == UnrealTargetPlatform.Android)
		{
			// LastGod.cpp points the Vulkan RHI's vkTrimCommandPool entry at a no-op (not every driver takes the trim well)
			PrivateDependencyModuleNames.Add("VulkanRHI");
			PrivateDependencyModuleNames.Add("Launch");
			// Play on-demand packs (LGPacks.cpp)
			PrivateDependencyModuleNames.AddRange(new string[] { "GooglePAD", "PakFile" });
			// GooglePADFunctionLibrary.h includes play/asset_pack.h, which GooglePAD keeps on its private include path
			PrivateIncludePaths.Add(System.IO.Path.Combine(EngineDirectory, "Plugins", "Runtime", "GooglePAD", "Source", "ThirdParty", "play-core-native-sdk", "include"));
			AdditionalPropertiesForReceipt.Add("AndroidPlugin", System.IO.Path.Combine(ModuleDirectory, "LastGod_UPL.xml"));
		}

		// iOS: Apple's rating prompt (StoreKit) and the story reminder's notification (LGApple.mm)
		if (Target.Platform == UnrealTargetPlatform.IOS)
		{
			PublicFrameworks.AddRange(new string[] { "StoreKit", "UserNotifications" });
		}

		// iOS: Game Center (GameKit) for the optional sign-in and saved games, only with [/Script/LastGod.LGAccount]
		// bIosGameCenter=True (it needs the entitlements in your own signing profile)
		bool bIosGameCenter = false;
		if (Target.Platform == UnrealTargetPlatform.IOS)
		{
			ConfigHierarchy GameIni2 = ConfigCache.ReadHierarchy(ConfigHierarchyType.Game, DirectoryReference.FromFile(Target.ProjectFile), Target.Platform);
			GameIni2.GetBool("/Script/LastGod.LGAccount", "bIosGameCenter", out bIosGameCenter);
			if (bIosGameCenter) PublicFrameworks.Add("GameKit");
		}
		PublicDefinitions.Add("LG_IOS_GAMECENTER=" + (bIosGameCenter ? "1" : "0"));

		// Public/LGCore and Private/LGCore are plain C++17 (std::string, std::vector, std::map) shared with the
		// standalone clang test in Tests, so the combo rules are verified outside the engine as well.
	}
}
