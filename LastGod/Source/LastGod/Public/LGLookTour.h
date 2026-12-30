// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// QA: pictures of named moments of a part, so that every look a part needs costs one run (not in Shipping).
//   -devLookTour=<file.json>   the looks, as Tools/look_tour.py describes and checks them: a beat, scene or spoken line, the
//                             second, if wanted a place for Arin or a lens of the look's own
// The run goes to each beat that has a look, plays it to its last wanted second and goes on to the next, then ends. With
// -devChapterBot=<dir> beside it the bot plays the part and the pictures are taken as their moments come by.
// Beside the file: shots/<nn>-<name>.png and looks.jsonl, one row a picture: the moment as it was, the lens, who stands
// where, which way they face and how much of them is seen; a row with "missed" says why there is no picture.
#pragma once
#include "CoreMinimal.h"

class ALGChapterDirector;
class APlayerCameraManager;
struct FMinimalViewInfo;

namespace LGLookTour
{
	void Tick(ALGChapterDirector* D, float Dt);
	// the camera manager's last word on a frame's view: a look's own lens, then the frame's picture and its row. True when
	// the view was changed
	bool Final(APlayerCameraManager* PCM, FMinimalViewInfo& POV);
	// the tour starts every beat itself: none runs on into the next, none travels
	bool HoldsBeats();
}
