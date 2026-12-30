// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// QA for the story staging (LGCore::Stage), LGStoryTour.cpp. Compiled out of Shipping.
//   -devStartTour=<dir>   every scene of the chapter started from its trigger, Arin turned a random way first (as a player
//                        who turned back would leave him); the camera guard writes <dir>/starts.jsonl and a shot of each
//                        scene's first frame (Tools/scene_gate.py judges them)
//   -devAirTour=<dir>     every chain swing in the map, then a jump and a double jump; the guard writes <dir>/air.jsonl, Arin's
//                        head on screen through each airborne moment, and shots of it
//   -devSceneYawRandom    (with the scene audit's chapter bot) Arin turned a random way before every scene's trigger
#pragma once
#include "CoreMinimal.h"

class ALGChapterDirector;

namespace LGStoryTour
{
	void Tick(ALGChapterDirector* D, float Dt);
	// a scene's trigger: turn Arin a random way first (the tours and -devSceneYawRandom); the yaw given, in degrees
	bool RandomYaw();
	float NextYaw();
	float LastYaw();
	// the folder the guard writes the airborne rows into (-devAirTour, or the scene audit's), empty for none
	const FString& AirDir();
	const FString& StartDir();
	// the start tour holds every beat where it started it (no beat runs on into the next, or travels)
	bool HoldsBeats();
	// where the scene of beat I is triggered: the place before it to reach or to use, else the last checkpoint up to it (the
	// data's metres; the look tour goes there too). With the part's data: for part 12 where the beats before it brought him
	// (LGCore::Looks::BeginsAt); the parts before it as ever
	bool TriggerAt(const TArray<TSharedPtr<class FJsonObject>>& Beats, int32 I, double& X, double& Z, const TSharedPtr<class FJsonObject>& Root = nullptr);
}
