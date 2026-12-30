// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// QA: the death E2E (-devDeathE2E=<dir>, never in a Shipping build). On a packaged Development build (the Mac with
// -devTouch at a phone's size, or the Android dev build) it plays the "YOU FELL" page the way a player does, with taps at
// the rows' drawn places (ULGMenuWidget::RowTapPoint / TouchTap):
//   1. opens part -devDeathPart= (default 2, the Rimegorge) at checkpoint -devDeathFrom= (default "pull") and marks the
//      part's first checkpoint reached, so there is an earlier one to go back to
//   2. Arin falls (ALGCharacter::DefeatForQA): the death moment, shots at 0.5 s and 1.5 s, the page with its three rows,
//      a tap off the list leaves it up (a choice is needed); Retry: back on his feet, whole, at the same checkpoint
//   3. Arin falls again: Choose checkpoint, the chooser lists only reached checkpoints, the earliest is tapped, the part
//      opens again there
// Writes <dir>/death-checks.txt ("pass ..." / "FAIL ...", then "== N passed, M failed") and <dir>/*.png, then quits.
// It plays in the bots' save slot (LGSave.cpp IsBotRun): the player's Part1.sav is never read or written.
#pragma once

class ALGGameMode;

namespace LGDeathE2E
{
	// called from ALGGameMode::StartPlay: starts the run once per process when the command line asks for it
	void Maybe(ALGGameMode* Mode);
}
