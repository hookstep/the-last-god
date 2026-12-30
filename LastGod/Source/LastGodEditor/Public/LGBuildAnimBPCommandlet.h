// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// builds the motion matching AnimBPs as data, with no hand-made graphs (LGMotion.h has the runtime side):
//   UnrealEditor-Cmd LastGod.uproject -run=LGBuildAnimBP            (build ABP_LGDriver, rewire the two body AnimBPs)
//   UnrealEditor-Cmd LastGod.uproject -run=LGBuildAnimBP -dump      (list the body AnimBPs' anim graph nodes and links)
// ABP_LGDriver (the Game Animation Sample's UEFN mannequin skeleton, parent ULGDriverAnimInstance):
//   Output <- Pose History (generates the trajectory from the character movement) <- DefaultSlot <- Motion Matching
//   (its update bound to ULGDriverAnimInstance::UpdateMotionMatching, which hands it the databases each frame)
// ABP_LastGodArin / ABP_LastGodFoe: their DefaultSlot's source becomes Blend Poses by bool (bUseDriver):
//   true  Retarget Pose From Mesh (the parent driver, RTG_UEFN_to_UE5_Mannequin)
//   false the v0.3 locomotion state machine, as it was
#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "LGBuildAnimBPCommandlet.generated.h"

UCLASS()
class ULGBuildAnimBPCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	ULGBuildAnimBPCommandlet();
	virtual int32 Main(const FString& Params) override;
};
