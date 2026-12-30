// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

class AActor;
class UStaticMeshComponent;

// (on the iPhone 16: the Drumback yard and the drake's eyrie read as greybox beside the finished
// village): what an arena prop wears and carries beyond its mesh, the way the village's own are dressed
// (Scripts/build_chapter1.py): the props kit's named slots in the village's MI_Env materials, and a fire pit's flame
// and warm light. The lights never cast a shadow and never light the fog (the phone's budget, LGDrumbackRuntime's rim).
namespace LGArenaDress
{
	// each slot named for one of the village's materials (Stone, Timber, Planks, Roof, Snow, Iron, Cloth, Leather, Ash)
	// takes its MI_Env<Slot>; returns how many
	int32 EnvSlots(UStaticMeshComponent* C);
	// the village fires' own light
	inline FLinearColor Ember() { return FLinearColor(1.f, 0.557f, 0.243f); }
	// NS_Fire on top of C (scale), and a warm point light a metre over it (candelas, radius cm); either may be 0
	void FireAndLight(AActor* Owner, UStaticMeshComponent* C, float FireScale, float Candelas, float RadiusCm, const FLinearColor& Colour = Ember());
	// what the smoke over an arena's fire wears. It is the village fire's own system with its flames switched off, and
	// ULGFXSubsystem::Load, which lights every fire of that name anew as a map starts, passes over it
	inline FName SmokeTag() { return FName(TEXT("LGSmoke")); }
	// an Arenas.json prop's extras: "env": true, "fire": scale, "light": [candelas, radius cm] or [candelas, radius cm, red, green, blue],
	// "lantern": true (the prop is a flame, and a lantern's iron stands round it)
	void Extras(AActor* Owner, UStaticMeshComponent* C, const TSharedPtr<FJsonObject>& P);
}
