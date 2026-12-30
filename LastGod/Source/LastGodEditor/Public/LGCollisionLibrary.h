// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// (Arin passes into and through rocks, the view sees through them): the editor half of the rock
// collision fix, called by Scripts/collision_fix.py (unreal.LGCollisionLibrary) for what UE 5.8's Python cannot reach:
// a convex element's vertices.
//
// The scanned rocks, cliffs and walls collided by their own triangles (complex as simple): an open, one-sided shell with
// no inside. A body that got past a face (from behind, through the open underside, by a roll that started touching it)
// was in the rock with nothing to push it out, and the lens rode through the same way. They get convex hulls instead:
// closed shapes a capsule and the lens's probe cannot be inside of.
#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "LGCollisionLibrary.generated.h"

class UStaticMesh;

UCLASS()
class ULGCollisionLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	// one line for the audit: the trace flag, each simple shape's kind and size, LOD0's triangles, the mesh's size
	UFUNCTION(BlueprintCallable, Category = "LastGod|Collision")
	static FString Describe(UStaticMesh* Mesh);

	// Convex hulls for a mesh, computed without touching the asset: V-HACD's decomposition of LOD0 (HullCount hulls of
	// at most MaxHullVerts, Resolution voxels), then made to hold the drawn surface: every triangle must lie inside one
	// hull to within ToleranceCm (three vertices inside the same convex shape: the whole triangle is); a triangle that
	// does not is given, whole, to the hull that has to grow least for it, the furthest out first. So no part of the
	// rock stands proud of its collision and a body can never be seen inside it; a hull stops growing at
	// MaxVertsPerHull. Verts: every hull's vertices one after another (the mesh's own space, cm), Counts: how many belong
	// to each hull. Report: what it did and what is left outside.
	// bBackFill: a scan is an open shell (a rock has no underside, a cliff face no back); its hulls are carried back from
	// the surface to the mesh's far side, so the rock is solid and a body cannot walk in under its rim and stand inside
	// it. Only where the mesh is open (its summed normal over 4% of its area); never for a wall with a doorway.
	UFUNCTION(BlueprintCallable, Category = "LastGod|Collision")
	static bool BakeHulls(UStaticMesh* Mesh, int32 HullCount, int32 MaxHullVerts, int32 Resolution, float ToleranceCm, int32 MaxVertsPerHull, bool bBackFill,
		TArray<FVector>& OutVerts, TArray<int32>& OutCounts, FString& OutReport);

	// A standing tree's collision: one hull round its trunk from the ground up to HeightCm (the trunk found in two
	// slices of LOD0: the middle of the vertices there and how far most of them stand from it), nothing round the crown.
	// The one convex hull an import gives a whole tree is a wide invisible cone a body is stopped by, or wedged between
	// two of. Same outputs as BakeHulls
	UFUNCTION(BlueprintCallable, Category = "LastGod|Collision")
	static bool BakeTrunk(UStaticMesh* Mesh, float HeightCm, TArray<FVector>& OutVerts, TArray<int32>& OutCounts, FString& OutReport);

	// the hulls the asset has now (false: none)
	UFUNCTION(BlueprintCallable, Category = "LastGod|Collision")
	static bool GetHulls(UStaticMesh* Mesh, TArray<FVector>& OutVerts, TArray<int32>& OutCounts);

	// Writes these hulls as the mesh's only simple collision and makes bodies collide with them (the trace flag back to
	// the project default: simple shapes for bodies and sweeps, the triangles for complex traces). False when the asset
	// already has exactly these (nothing is dirtied); the caller saves the asset.
	UFUNCTION(BlueprintCallable, Category = "LastGod|Collision")
	static bool SetHulls(UStaticMesh* Mesh, const TArray<FVector>& Verts, const TArray<int32>& Counts);

	// the asset's hulls and trace flag are exactly these (the release check: Scripts/collision_fix.py check)
	UFUNCTION(BlueprintCallable, Category = "LastGod|Collision")
	static bool HasHulls(UStaticMesh* Mesh, const TArray<FVector>& Verts, const TArray<int32>& Counts);
};
