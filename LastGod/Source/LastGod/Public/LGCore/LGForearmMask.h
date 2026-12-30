// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The strip is the piece of skin the body never had, so its place in that picture is black too: the mask cut the strip
// away again, all but the 2.5 texels the picture is grown past each edge. Measured from the tables and the picture:
// Tools/forearm_mask_gap.py. The strip takes the same material with a picture that keeps everything (the one the chest
// and forearm patches got for the same fault, import_arin_v7.py). A body without a head of its own has no such picture
// in its skin and is left as it was.
#pragma once

namespace LGCore
{
namespace Forearm
{
	// the picture the body's skin cuts by, as Scripts/import_arin_v7.py names it (build_body_skin), and what it cuts below
	constexpr const char* MaskParam = "NeckMask";
	constexpr float MaskClip = 0.3333f;
	// white all over, 8 by 8, cooked with Arin's own folder (DefaultGame.ini, DirectoriesToAlwaysCook)
	constexpr const char* KeepMask = "/Game/Characters/Faces/ArinV7L/T_ArinV7L_KeepMask.T_ArinV7L_KeepMask";
	// is a place of the strip drawn, where the mask's red is R (0 to 1)?
	constexpr bool Drawn(float R) { return R >= MaskClip; }
}
}
