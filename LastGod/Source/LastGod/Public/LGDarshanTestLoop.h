// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the darshan's test loop, the Unreal side of LGCore::Darshan::TestLoop (LGCore/LGDarshan.h). A launch by a test's
// intent (com.google.intent.action.TEST_LOOP, scenario 1; SplashActivity hands the action on to
// GameActivity, LastGod_UPL.xml) plays a fresh Chapter One from the shrine after Veyr in the save slot Part1TestLoop, lets
// the darshan play, writes one result line (logcat "LastGod", and a results file) and ends the app. While it runs
// the game is a bot's run for saving (never the player's Part1 or Settings, no usage events, no reminder, no cloud save,
// no update prompt) but not for the darshan, which plays as a player sees it. Only Android has the intent; elsewhere this
// is never on. Implemented in LGDarshanRuntime.cpp.
#pragma once

#include "CoreMinimal.h"

namespace LGDarshanTestLoop
{
	// this launch is the darshan's test loop (read once from the launch intent)
	LASTGOD_API bool Active();
	// LastGod.cpp, once the engine is up: the loop's driver, when Active
	void Startup();
	// ULGDarshan's beat: it began; each of its frames (the film on screen, a new video frame on it); it ended
	void NoteBegin();
	void NoteFrame(bool bFilm, bool bNewFrame);
	void NoteEnd(const char* Outcome);
	// Arin's line at the kneel came: "voiced", "words_only" or "missing" (LGCore::Darshan::TestLoop::FSeen::Line)
	void NoteLine(const char* State);
}
