// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
using UnrealBuildTool;

// Editor-only tools for THE LAST GOD: the commandlets that build the Niagara systems from the engine's templates and
// the motion matching AnimBPs.
public class LastGodEditor : ModuleRules
{
	public LastGodEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "UnrealEd", "AssetTools", "AssetRegistry",
			"Niagara", "NiagaraCore", "NiagaraEditor", "Json",
			// LGBuildAnimBP (the motion matching driver AnimBP and the bodies' retarget from it)
			"AnimGraph", "AnimGraphRuntime", "BlueprintGraph", "Kismet", "PoseSearch", "PoseSearchEditor", "BlendStack", "BlendStackEditor",
			"IKRig", "IKRigDeveloper", "LastGod",
			// LGFaceMorphs (Arin's face morph targets into SKM_Arin's mesh description)
			"MeshDescription", "SkeletalMeshDescription", "RenderCore", "SkeletalMeshUtilitiesCommon",
			// LGCollisionLibrary (convex hulls for the scanned rocks: V-HACD through DecomposeMeshToHulls)
			"PhysicsCore", "PhysicsUtilities",
			// the two platform conditions our materials ask for while they are cooked (LastGodEditor.cpp)
			"RHI"
		});
	}
}
