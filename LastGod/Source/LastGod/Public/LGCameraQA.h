// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// QA for an iPhone 16, LGCameraQA.cpp. Compiled out of Shipping. Each writes rows and a
// summary into its folder and quits; Tests/e2e/camera_1049_gate.py judges them.
//   -devEyeTour=<dir>     the EYE button held through the touch layer (-devTouch) and dragged up as far as it goes, round,
//                        and down, at the start (open ground) and with Arin's back to the nearest tall rock or wall; every
//                        frame the view's pitch, the lens in a mesh or in his body, his head on screen; let go, the view
//                        back in the play band
//   -devAirPose=<dir>     every airborne state the map has (each chain swing, a jump, a double jump, the glide, Starfall, a
//                        step off a ledge, a blow in the air, a launch, a grab and its throw) with his body's tilt every
//                        frame: the mesh's world pitch and roll off his upright, the pelvis-to-head line's, the clip on him
//                       
//   -devSolidSweep=<dir>  a body's capsule driven into every large solid mesh in the map from eight sides, its feet, waist
//                        and head height measured against the drawn mesh where its collision stopped it
//   -devCamSolidTour=<dir>  camera7: he stands with one of the solid things
//                        nearest the start between him and the lens (the posts, barrels and lamps the arm passes, and a few it
//                        stops at), 5 s with the stick still, then the view swung past it, then a walk away; a line at each
//                        step, a still 0.4, 2.2 and 4.8 s after it came between them. With -devCamProbe -devPropsLog the log says what was
//                        hidden, how long he was covered and how the lens moved. -devCamSolidSites=<n>, 8 by default
#pragma once
#include "CoreMinimal.h"

class ALGChapterDirector;
class ALGCharacter;

namespace LGCameraQA
{
	void Tick(ALGChapterDirector* D, float Dt);
	// a tour is running: the chapter holds its beats (no scene starts, nothing travels)
	bool Active();
	// with the camera probe (-devCamProbe), a "CamFoes" line a frame: every foe near the final lens, how far the lens is from his
	// body and how much of the picture he takes
	void Foes(const ALGCharacter* Arin, const struct FMinimalViewInfo& View);
}
