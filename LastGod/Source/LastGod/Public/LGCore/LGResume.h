// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// story flow: where a saved checkpoint opens a directed part (Book One's parts II..X and Book Two's chapters), engine-
// free so Tests/LGStoryFlowTests.cpp checks it on the shipped chapter data. ALGChapterDirector::Begin asks it once per load.
//   StartBeat  the beat the checkpoint names (by its id); 0 (the part's start) for none, an empty one or an id the data no
//              longer has (a save from another build)
//   PlaceBeat  the beat whose checkpoint places Arin: the start beat's own, else the last one before it; -1 for none (the
//              part's first beat places him itself)
// A beat that cannot be started again on its own ("save": a later checkpoint's id, Book Two Chapter I's drum_free, whose scene
// plays in the yard only the fight's beat puts up) saves that later checkpoint as reached: SavesAs.
#pragma once

#include <string>
#include <vector>

namespace LGCore
{
	struct Resume
	{
		struct FBeat
		{
			std::string Id;
			bool bCheckpoint = false; // "checkpoint" (or, for a boss's beat, "retry") in its data
			std::string SaveAs;       // "save": the checkpoint it writes as reached instead of its own
		};
		static int StartBeat(const std::vector<FBeat>& Beats, const std::string& Checkpoint);
		static int PlaceBeat(const std::vector<FBeat>& Beats, int Start);
		// the checkpoint id a beat writes when it starts ("" for none): its own id when it has a checkpoint, then its "save"
		static std::string Writes(const FBeat& B) { return !B.SaveAs.empty() ? B.SaveAs : B.bCheckpoint ? B.Id : std::string(); }
	};
}
