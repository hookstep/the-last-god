// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// bare feet on holy ground: the Unreal side of LGCore/LGBareFeet.h. ULGMandir holds one of these and asks it once a picture,
// after its lenses (ULGMandir::ApplyFeet): the rule there says where Arin's footwear is, this puts it there.
//   his boots      are part of the one body he has. The bones of his feet are hidden, and the engine draws what hangs on a hidden bone
//                  gathered at the joint above it: the boots go up into the wraps of his shins, which stay on him
//   his feet       SKM_ArinFeet, from our own body scan: a part of its own that takes the body's finished pose bone for bone (the
//                  bearded head's way, ULGHeadAnimInstance) and is skinned on the graphics chip. Not a leader's follower: that one
//                  takes over the leader's hidden bones too. It ticks and draws only while he is bare
//   the pair       SM_ArinBoots, those boots' own polygons, stood side by side where he took them off
//   the change     never in a picture that goes on: in a cut, under black, or in a dip to black of 0.4 s (LGCore::BareFeet::FChange)
// Both assets come as the temple's stage begins, in the background (Load): the game's first start, on the same map, has none of it. A phone
// draws nothing of a new mesh until it has built its programs for it (r.PSOPrecache.ProxyCreationStrategy 1), seconds on a slow one:
// so both are on him from then on, hidden (Make), long before he comes to the threshold. Without them he keeps his boots on. A save that stands
// inside has him bare from its first picture: the loading screen before it waits until they are built. Switch: lg.BareFeet.
#pragma once

#include "CoreMinimal.h"
#include "LGCore/LGBareFeet.h"
#include "UObject/StrongObjectPtr.h"

class ALGCharacter;
class USkeletalMeshComponent;
class UStaticMeshComponent;
struct FStreamableHandle;

struct FLGBareFeet
{
	// the temple's stage begins. bNow: a save stands there, behind its loading screen, which waits for all of it
	void Load(ALGCharacter* A, bool bNow);
	// one picture. Want: what the rule says; Court: whether the pair before its gate is on the picture
	void Tick(float Dt, ALGCharacter* A, LGCore::BareFeet::EBoots Want, const LGCore::Shiva::FDarshan& Court);
	// his boots on at once and nothing left lying: the stage's end, the map's
	void End(ALGCharacter* A);
	// the picture has the pair at the threshold. His blades lie beside it until the same black
	bool AtDoor() const { return Change.Now == LGCore::BareFeet::EBoots::Threshold; }
	bool Bare() const { return Change.Now != LGCore::BareFeet::EBoots::On; }
	// how loud a step of this body is: 1, or less for bare feet (LGFootsteps.cpp)
	static float StepLevel(const AActor* Body);

private:
	void Make(ALGCharacter* A);
	void Wear(ALGCharacter* A, bool bBoots);
	void ShowPair(ALGCharacter* A, bool bShow);

	LGCore::BareFeet::FChange Change;
	TSharedPtr<FStreamableHandle> Files;            // asked for, and not taken in yet
	TStrongObjectPtr<UObject> FeetMesh, PairMesh;   // (USkeletalMesh, UStaticMesh)
	TWeakObjectPtr<ALGCharacter> Wearer;
	TWeakObjectPtr<USkeletalMeshComponent> Feet;
	TWeakObjectPtr<UStaticMeshComponent> Pair;
	LGCore::BareFeet::EBoots PairAt = LGCore::BareFeet::EBoots::On;
	int32 BodyTick = INDEX_NONE;   // the body's own EVisibilityBasedAnimTickOption, given back with his boots
	float DipShown = -1.f;         // what the dip last put on the screen; -1: it has nothing there
};
