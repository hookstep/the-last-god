// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Arin's face morph targets, written straight into SKM_Arin's LOD0 mesh description (no FBX reimport, so the
// skeleton, vertex order, skin weights, LODs and every animation stay as they are):
//   UnrealEditor-Cmd LastGod.uproject -run=LGFaceMorphs -dump=<file>    LOD0 vertex positions, one "x y z" per line
//   UnrealEditor-Cmd LastGod.uproject -run=LGFaceMorphs -apply=<file>   "T <name>" then "<vertex id> dx dy dz" lines
//   UnrealEditor-Cmd LastGod.uproject -run=LGFaceMorphs -list           the morph targets on the asset
// The deltas come from the design notes (Blender shape keys on arin_v02.fbx, matched to these vertex ids by position).
// -mesh=/Game/... picks another skeletal mesh (default /Game/Characters/V02/Arin/SKM_Arin).
#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "LGFaceMorphsCommandlet.generated.h"

UCLASS()
class ULGFaceMorphsCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	ULGFaceMorphsCommandlet();
	virtual int32 Main(const FString& Params) override;
};
