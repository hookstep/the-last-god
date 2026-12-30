// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// A body is never left inside solid scenery.
// The rocks, walls and huts collide by closed convex hulls now (Scripts/collision_fix.py), so a capsule that ends a
// roll, a knockback, a pull or a grab's release overlapping one has an inside to be pushed out of. CharacterMovement
// does that on its own next move; a body standing still (a foe set down by a grab, Arin with the stick let go) would
// stay where it was put. LGSolid::PushOut moves it out along the shortest way.
#pragma once

#include "CoreMinimal.h"

class ACharacter;
class UStaticMeshComponent;

namespace LGSolid
{
	// Who's capsule out of the closed shapes (hulls, boxes) of static scenery it overlaps by more than MinDepthCm; the
	// ground's triangles and other bodies are left to their own rules. Returns the distance moved (0: it stood clear).
	LASTGOD_API float PushOut(ACharacter* Who, float MinDepthCm = 1.5f);

	// A prop spawned with no collision (an arena's dressing, the play area's barrier rocks) answers as the level's own
	// scenery does: the camera guard's props channel always; solid scenery (LGCore/LGPropRules.h) also stops bodies, the
	// lens and sight, a snow mound bodies only. False when it was left alone (it has collision, it is a card or a plane,
	// it is translucent, under 0.35 m or over 15 m across)
	LASTGOD_API bool SolidifyProp(UStaticMeshComponent* C);

	// (he could pass through a rock): every move of Arin's that game code makes (not his
	// own walking, which CharacterMovement sweeps) goes through one of these, never a bare SetActorLocation
	// (Tests/relocation_audit.py fails on one).
	// Whether a capsule like Who's at P would stand inside anything that stops it: static scenery's closed shapes, the
	// ground's and walls' triangles (other bodies are left out: they step aside), by more than SkinCm
	LASTGOD_API bool Blocked(const ACharacter* Who, const FVector& P, float SkinCm = 2.f);
	// Who set down at To only where its capsule stands clear: To itself when it does; else the nearest clear place within
	// SearchCm of it (round it, then up a little), the way back to Who's own place clear of scenery; else Fallback when
	// given and clear; else Who stays where it is. Rot (optional) is applied with the move. False: nothing was moved
	LASTGOD_API bool Place(ACharacter* Who, const FVector& To, const FRotator* Rot = nullptr, float SearchCm = 150.f, const FVector* Fallback = nullptr);
	// Who moved toward To as a body moves: its capsule swept through the scenery on its own channel (bodies let through),
	// stopping short of the first thing in the way. A body that starts overlapping scenery moves when To stands clear.
	// Returns the share of the way it went (1: all of it; 0: it stayed)
	LASTGOD_API float SweepTo(ACharacter* Who, const FVector& To, const FRotator* Rot = nullptr, const AActor* AlsoIgnore = nullptr);
	// Whether a capsule like Who's can travel From -> To without going through scenery (the swing's path, a planned arc)
	LASTGOD_API bool PathClear(const ACharacter* Who, const FVector& From, const FVector& To, float SkinCm = 4.f, const AActor* AlsoIgnore = nullptr);
	// QA counters: Place calls that had to move off To / found nothing clear; SweepTo calls stopped short
	LASTGOD_API int32 PlacesMoved();
	LASTGOD_API int32 PlacesRefused();
	LASTGOD_API int32 SweepsStopped();
}
