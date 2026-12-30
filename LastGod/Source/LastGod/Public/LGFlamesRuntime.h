// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the game's own fire, the engine's side (the cards are LGCore/LGFlames.h, the material Scripts/build_fire.py). One fire is
// one mesh and one draw; nothing of it runs on the CPU after it is lit, its state is eight numbers the material reads.
//   lg.Fire       1 this fire, 0 the fires before it (Niagara's NS_Fire and the M_Orb balls), read when a fire is lit
//   lg.FireCards  -1 by the phone (few tongues at the low effects level), 0 few, 1 all
#pragma once

#include "CoreMinimal.h"
#include "LGCore/LGFlames.h"
#include "ProceduralMeshComponent.h"
#include "LGFlamesRuntime.generated.h"

class UNiagaraComponent;
class UPrimitiveComponent;
class USceneComponent;
class USkeletalMeshComponent;

// The engine's own procedural mesh asks for no pipeline before it is first drawn: the loading gate's warm-up went past the new fire and
// the first FIRE of a launch would have waited for it. This one says what it draws with, so the two fires the gate lights 50 m under
// Arin (ALGGameMode::WarmArinEffectsUnderGate) ask for it early.
UCLASS(ClassGroup = Rendering)
class LASTGOD_API ULGFireMesh : public UProceduralMeshComponent
{
	GENERATED_BODY()

public:
	virtual void CollectPSOPrecacheData(const FPSOPrecacheParams& Base, FMaterialInterfacePSOPrecacheParamsList& Out) override;
};

namespace LGFlames
{
	bool On();  // the switch is on and the material is in the game
	bool Low(); // a weak phone
	// Parent may be null (then it stands at At, in the world); a bone's fire keeps upright. Out: seconds it takes to die
	UProceduralMeshComponent* Light(AActor* Owner, USceneComponent* Parent, FName Bone, const FVector& At, float Yaw, const std::vector<LGCore::Flames::Card>& Cards, float Size = 1.f, float Seconds = -1.f, float Out = 0.4f, float Bright = 1.f);
	void Burn(UPrimitiveComponent* Fire, float Seconds, float Out = 0.4f); // from now on so long
	void Again(UPrimitiveComponent* Fire, float Seconds, float Out = 0.4f); // lit anew, so long
	// the ground at P, from Up cm over it to Down cm under it: never the inside of something the ray begins in (the gate's invisible wall)
	bool GroundAt(const UWorld* World, const FVector& P, float Up, float Down, float& OutZ);
	void Lean(UPrimitiveComponent* Fire, const FVector& PerMetre);
	int32 TonguesOf(const UPrimitiveComponent* Fire);
	// a fire over the foot of a ring of stones (its bounds say how wide), for good
	void InRing(AActor* Owner, UPrimitiveComponent* Ring, float Strength);
	// the fire a map holds as a Niagara system: it goes dark and ours burns there, on something that can burn
	bool Relight(UNiagaraComponent* Old);
}
