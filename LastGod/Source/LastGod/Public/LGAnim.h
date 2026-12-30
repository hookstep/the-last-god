// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Plays a move's or an action's body clip on a character, whatever the import step managed to make:
//   0. a move in Content/Data/AnimWarp.csv plays its v0.10 capture as a paused dynamic montage that Drive() moves
//      to the clip time of the move's own time, through v0.10's warp (each contact lands on the capture's strike, and
//      hit-stop freezes the pose with the move), or
//   1. the sequence Content/Data/AnimMap.csv names for Key, as a dynamic montage on DefaultSlot, or
//   2. a montage asset AM_<Key> (Arin: /Game/Characters/Arin/Montages, foes: /Game/Characters/Foes/Montages), or
//   3. with lg.AnimSingleNode 1 (an AnimBP without a DefaultSlot), the sequence in single-node mode, then back to the
//      AnimBP when it ends.
// The clip is stretched over Length seconds, so its strike lands near the move's contact (the DataTable keeps timing).
#pragma once

#include "CoreMinimal.h"

class ACharacter;

namespace LGAnim
{
	// Returns the play rate used, or 0 if there is no clip for Key. BlendIn: the seconds it comes in over (< 0: the key's own)
	LASTGOD_API float Play(ACharacter* Who, FName Key, float Length, float StartAt = 0.f, float BlendIn = -1.f);
	LASTGOD_API void Stop(ACharacter* Who, FName Key, float BlendOut = 0.12f);
	// v3: the Warden's finisher's strain loops (looped inside their montage: never a held pose while a prompt waits)
	LASTGOD_API bool IsFinisherLoop(FName Key);
	LASTGOD_API bool IsPlaying(ACharacter* Who, FName Key);
	// Key's playing montage held where it is (play rate 0: still "playing", so nothing that waits for it to end
	// starts it again). False if it was not playing or was already held
	LASTGOD_API bool Freeze(ACharacter* Who, FName Key);
	// Key's clip, still on the slot, held at this share of its length (moved by hand: a kneel stood up out of). False if it
	// is not there
	LASTGOD_API bool Pose(ACharacter* Who, FName Key, float Share);
	// release: true while Key's montage is on the slot, paused (a driven clip) or not
	LASTGOD_API bool IsActive(ACharacter* Who, FName Key);
	// Key's playing clip holds its last frame instead of fading back to the AnimBP's pose as it ends (no auto
	// blend-out), until the next clip on the slot takes over. False if it is not playing
	LASTGOD_API float Progress(ACharacter* Who, FName Key);
	LASTGOD_API bool HoldEnd(ACharacter* Who, FName Key);
	// a foe's openings (LGFoeBody.cpp). Play squeezes a whole clip into a length; a pose takes a piece of one, moved by
	// hand: its montage stands paused on the slot and Seek puts it where the rest's own clock says, so it ends with the rest,
	// holds through a hit-stop, and never lets go by itself. A swing (bByHand false) runs, and SetRate keeps it on its blow.
	// Key is looked up as Play does ("<key>@<body>" on a hero body). All of them do nothing, and say so (false, or -1), when the
	// clip is not in this build or another one has the body meanwhile
	LASTGOD_API bool Has(ACharacter* Who, FName Key);
	LASTGOD_API bool PlayFrom(ACharacter* Who, FName Key, float From, float Rate, float BlendIn, bool bByHand);
	LASTGOD_API bool Seek(ACharacter* Who, FName Key, float At);
	LASTGOD_API bool SetRate(ACharacter* Who, FName Key, float Rate);
	LASTGOD_API float Position(ACharacter* Who, FName Key);
	// a clip has the body now; one that is only fading out does not count
	LASTGOD_API bool Busy(ACharacter* Who);
	// the hero body's name in the clip tables ("Ashblade"; "Drowned" is Mardun's), empty on the mannequin
	LASTGOD_API FString BodyName(const ACharacter* Who);
	// a death clip that holds its last frame for good. The dynamic
	// montages blended back out to the AnimBP's standing pose a moment after the fall; this plays the first of Key, then
	// Foe_Death, Foe_Death_Front/Left/Right (a hero body's own @Body rows) whose skeleton fits the body, in single-node
	// mode (the AnimBP is done with a corpse). Returns the clip's seconds at the rate used, 0 if none fits.
	// (bRealDeathsFirst skips the plain body's "Foe_Death", which AnimMap.csv maps to the v0.10 capture
	// knock_h, a knock-back stagger that ends standing, for the mannequin's own MM_Death clips, which end lying)
	LASTGOD_API float PlayDeath(ACharacter* Who, FName Key, float Length, bool bRealDeathsFirst = false);
	// a fall made of a get-up clip of the body's own, played backwards from its end over Length s: it ends, and
	// holds, in the clip's first frame, lying flat. 0: the clip is not there or not this body's
	LASTGOD_API float PlayDeathBack(ACharacter* Who, FName Key, float Length);
	// the death clip PlayDeath last started on this body (QA logs it), or empty
	LASTGOD_API FString LastDeathClip(const ACharacter* Who);
	// a hero body whose only death clip ends upright (AnimMapV06.csv row Foe_DeathUpright@<Body>): its corpse
	// tips over while the clip plays instead of standing through it first
	LASTGOD_API bool DeathEndsUpright(ACharacter* Who);
	LASTGOD_API bool HasHeroBody(ACharacter* Who);
	LASTGOD_API int32 NumMapped();
	LASTGOD_API bool HasWarp(FName Key);
	// whether a stance's clip ends where it begins (its last frame against its first, within 1.5 degrees and
	// half a centimetre on every bone but the root and the IK ones): such a clip loops inside its montage, any other is
	// played once and started again through its blend. By asset path, for QA
	LASTGOD_API bool ClipCloses(const FString& Path);
	// Set Key's driven clip to the clip time of MoveTime (ReleasedAt / LandT < 0: the hold is still on / not landed).
	LASTGOD_API void Drive(ACharacter* Who, FName Key, float MoveTime, float Total, float ReleasedAt, float LandT);
}
