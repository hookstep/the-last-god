// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// editor helpers the Python build scripts call (unreal.LGEditorLibrary) for what UE 5.8's Python cannot reach.
#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "LGEditorLibrary.generated.h"

class UMaterial;
class UMaterialExpression;
class USkeletalMeshComponent;
class USkeletalMesh;
class UAnimSequence;
class USkeleton;

UCLASS()
class ULGEditorLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	// wires Expression's output OutputIndex into the material's Displacement input (hidden from Python's
	// MaterialProperty enum) and turns Nanite tessellation on with the given scaling (cm, 0..1 centre)
	UFUNCTION(BlueprintCallable, Category = "LastGod|Editor")
	static bool ConnectDisplacement(UMaterial* Material, UMaterialExpression* Expression, int32 OutputIndex, float Magnitude, float Center);

	// shows these morph target weights on an editor-world skeletal mesh right away (no anim instance ticks there),
	// for the face captures (Scripts/face_r39.py); returns how many targets are active
	UFUNCTION(BlueprintCallable, Category = "LastGod|Editor")
	static int32 PoseMorphs(USkeletalMeshComponent* Component, const TMap<FName, float>& Weights);

	// waits for every shader and texture build in flight and streams every texture in fully (before a capture)
	UFUNCTION(BlueprintCallable, Category = "LastGod|Editor")
	static void FinishCompiling();

	// shader and asset builds still in flight (a capture waits for 0, frames running meanwhile)
	UFUNCTION(BlueprintCallable, Category = "LastGod|Editor")
	static int32 PendingCompiles();

	// a skeletal mesh's LOD screen sizes (default platform) and its triangle count per LOD, which Python
	// cannot read (FSkeletalMeshLODInfo is not exposed); Set writes the first N and marks the asset dirty
	UFUNCTION(BlueprintCallable, Category = "LastGod|Editor")
	static TArray<float> GetSkeletalLODScreenSizes(USkeletalMesh* Mesh);
	UFUNCTION(BlueprintCallable, Category = "LastGod|Editor")
	static void SetSkeletalLODScreenSizes(USkeletalMesh* Mesh, const TArray<float>& Sizes);
	UFUNCTION(BlueprintCallable, Category = "LastGod|Editor")
	static TArray<int32> GetSkeletalLODTriangles(USkeletalMesh* Mesh);
	// LODs regenerated at these triangle shares of LOD0 (1 = LOD0 itself), then the screen sizes set
	UFUNCTION(BlueprintCallable, Category = "LastGod|Editor")
	static int32 GenerateSkeletalLODs(USkeletalMesh* Mesh, const TArray<float>& TrianglePercent, const TArray<float>& ScreenSizes);

	// (Scripts/build_foe_poses.py): puts a clip onto another copy of its own skeleton (the hero packs' were moved out of
	// the raw packs, so a clip fresh from its pack still asks for the raw one). Bones are matched by name, no pose is
	// converted. True if it plays on Skeleton now; a clip that did already is left untouched
	UFUNCTION(BlueprintCallable, Category = "LastGod|Editor")
	static bool SetClipSkeleton(UAnimSequence* Clip, USkeleton* Skeleton);
};
