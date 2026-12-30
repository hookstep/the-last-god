// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
using UnrealBuildTool;

public class LGSandbox : ModuleRules
{
	public LGSandbox(ReadOnlyTargetRules Target) : base(Target)
	{
		// For the editor only. The plugin and the project file say the same; this line stops the build if both are changed.
		if (Target.Type != TargetType.Editor)
		{
			throw new BuildException("LGSandbox belongs to the editor. It must never be part of a game build.");
		}
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "LastGod" });
		PrivateDependencyModuleNames.AddRange(new string[] { "EnhancedInput", "InputCore", "Json", "Projects" });
	}
}
