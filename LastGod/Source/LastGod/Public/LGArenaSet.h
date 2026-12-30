// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMeshActor.h"
#include "LGArenaSet.generated.h"

class UStaticMesh;
class UStaticMeshComponent;

// Part 13: many of one mesh in an arena, drawn as one (the coast's yard walls, the line of pots). In Arenas.json each of them stays an
// ordinary prop with its own place, and says besides "set": a name (Scripts/coast_arena.py gives it to more than twelve of one mesh).
// ALGChapterDirector::MakeArenaIn asks Take for each prop: the first of a set puts up all of them and the others are skipped. Without
// that line, or when a material of the mesh cannot be drawn in instances, each stands as a prop of its own and nothing is missing.
//
// It is a static mesh actor whose one component is an instanced one: whatever looks through the arena's static mesh actors (the scenery
// that is hidden and kept, the ground that gets wet, an arena taken down) finds it as it finds a prop.
UCLASS(NotPlaceable, Transient)
class LASTGOD_API ALGArenaSet : public AStaticMeshActor
{
	GENERATED_BODY()

public:
	ALGArenaSet(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	// true: Prop belongs to a set of Entry and is up (or has just been put up); the caller makes nothing of its own for it
	static bool Take(UWorld* World, const TSharedPtr<FJsonObject>& Entry, const TSharedPtr<FJsonObject>& Prop, UStaticMesh* Mesh, const FName& Tag);

	// "lens": true: this piece stops the lens as a wall does, whatever its name says (LGCore/LGPropRules.h knows walls by their names:
	// a salt vault, a cliff and a ground are none to it, and the arm would go through them)
	static void Lens(UStaticMeshComponent* C, const TSharedPtr<FJsonObject>& Prop);
};
