// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
using UnrealBuildTool;

public class LastGodTarget : TargetRules
{
	public LastGodTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("LastGod");
		// Shipping's own symbol strip (strip -S: the debug map's object and source paths, which name the
		// build machine's folders) as a step that produces a file: UnrealBuildTool's strip action produces nothing
		// otherwise, so it was never run and the r9-r11 Shipping binaries kept their debug map
		if (Target.Configuration == UnrealTargetConfiguration.Shipping && Target.Platform == UnrealTargetPlatform.Mac)
		{
			MacPlatform.bCreateStripFlagFile = true;
		}
	}
}
