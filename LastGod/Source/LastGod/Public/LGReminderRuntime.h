// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the story reminder (rules: LGCore/LGReminder.h). One local notification about 20 hours after a session that ended
// mid-chapter, naming the part Continue opens; cancelled whenever the game opens; Settings > Story reminder switches it off.
//   Init          the save subsystem's start: cancels the one pending (the game is open), counts the launch, hooks the
//                 session's end (background, quit) and the return (foreground: cancelled again)
//   SetEnabled    the Settings row; switched on, it asks for the OS permission if it was never asked
//   Tick          ALGGameMode::Tick: the time played in a part, where the save stands, the ask on the title screen
// lg.Reminder 0 switches all of it off (no row, no ask, nothing scheduled). Android and iOS only.
#pragma once

#include "CoreMinimal.h"

class ALGGameMode;

namespace LGReminder
{
	void Init(bool bOn, bool bAutomatedRun);
	void SetEnabled(bool bOn);
	bool Supported();
	// LGCore::Reminder::EPermission (Unknown until the phone has answered; Refused once the game's one ask was not granted)
	int32 Permission();
	void Tick(ALGGameMode* Mode);
}
