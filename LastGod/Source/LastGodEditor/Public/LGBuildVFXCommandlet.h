// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Builds THE LAST GOD's Niagara systems from the engine's emitter templates, as data (no hand-made assets):
//   UnrealEditor-Cmd LastGod.uproject -run=LGBuildVFX -spec=<ue5/Scripts/vfx_spec.json>   (build every system)
//   UnrealEditor-Cmd LastGod.uproject -run=LGBuildVFX -dump                                 (list the templates' inputs)
// A system is a list of template emitters. Each emitter's module inputs are its rapid-iteration parameters
// ("Constants.<Emitter>.<Module>.<Input>"), set here by "<Module>.<Input>" suffix; its renderers' and the emitter's own
// properties are set by reflection (UPROPERTY names), like Content/Data/Look.json.
#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "LGBuildVFXCommandlet.generated.h"

UCLASS()
class ULGBuildVFXCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	ULGBuildVFXCommandlet();
	virtual int32 Main(const FString& Params) override;
};
