// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// QA (the bot plays like a careless player, not a tidy path-follower, so it finds these faults itself): the chaos run and its incident watch. Development and editor builds only; nothing of it is in Shipping.
//
// The watch (-devIncidents=<dir>, or on with the chaos run) looks at every frame of play, whoever plays it (the chaos
// driver, the chapter bot, a hand), and writes one line per incident to <dir>/incidents-<map>-s<seed>.jsonl:
//   pawn_in_rock        Arin's capsule more than 2 cm inside scenery that should stop him, measured against the drawn
//                       triangles (not the collision shapes, so a hull that sits inside its rock is caught too)
//   pawn_through        Arin's middle crossed a drawn surface of solid scenery in one step (through a rock or a wall)
//   pawn_in_collision   his capsule overlaps blocking collision by more than 2 cm for a fifth of a second
//   camera_see_through  the lens is behind or inside a drawn surface (the back of a rock: the view sees through it)
//   camera_clip         a drawn surface inside the lens's near plane
//   camera_inside       the lens inside a closed piece of scenery
//   stuck               no movement for 3 s with the stick held and no way out in any direction
//   out_of_bounds       outside the play area; fell_out below the map's kill height; ground_guard the game's own rescue
//                       (lifted out of the ground, brought back from a fall with no ground)
//   foe_in_rock         a living foe's middle inside solid scenery; foe_out_of_bounds
// each with the map, the place, Arin's and the camera's rotation, the mesh and its actor, the depth, what the driver was
// doing, his last 3 s of positions, and a screenshot (when the run draws). The same incident at the same place counts up
// instead of repeating.
//
// The chaos driver (-devChaos=<dir> [-devChaosSeed=N] [-devChaosMinutes=M]) plays the map with the chapter's story held
// back, so the whole play area is open: it drops Arin beside a random rock, wall, hut or cliff (or anywhere in the
// area), then for half a minute runs, sprints, rolls, sidesteps, jumps and glides into it from random angles, backs into
// it, strafes along it and wedges into its corners, swings the camera wildly, leaps off ledges, throws PULL and FIRE
// about, and fights foes it spawns so that they knock him against the scenery; then it moves on. M game minutes later it
// writes <dir>/chaos-<map>-s<seed>.json (counts by kind and mesh, the ground covered) and quits.
//
// -devChaosRevisit=<incidents file> -devChaos=<dir>: no play; Arin and the camera are put back at each incident's place
// and a frame is saved (<dir>/revisit-NN-<kind>.png): the same spots on a build before and after a fix.
#pragma once

#include "CoreMinimal.h"

class ALGGameMode;

namespace LGChaos
{
	// the chaos run or the watch alone is on (read from the command line once)
	LASTGOD_API bool Active();
	// the chaos driver plays: the chapter's director stays out and no save is read or written
	LASTGOD_API bool Driving();
	void Start(ALGGameMode* Mode);
	void Tick(ALGGameMode* Mode, float Dt);
	void Stop();
}
