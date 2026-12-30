// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// QA: -devSaveCheck=<dir> loads every *.sav in <dir> the way a launch finds a save, and writes what the game
// made of each to <dir>/save-check.txt, one "<file> <key> <value>" line each, then quits. Tests/run-save-check.sh
// runs it on the saves kept in Tests/saves (written by 1.0.4 and earlier, and Book Two's: 1.0.49 to 1.0.51) and compares the lines with
// Tests/saves/expected.txt: an old save must come back with everything it carried.
//   load.*      the save as adopted: chapter, the furthest chapter reached (booktwo: in Book Two), checkpoint, the powers, the
//               menu's row and where it opens
//   restore.*   the map's progress after the game mode's own restore: sap, fragments, segments, upgrades, locked moves,
//               Arin's maximum health
//   replay.*    after a Chapter I checkpoint was written over it (Chapter Select > Chapter I): replay.slot.* is the slot
//               read back from the disk, as a relaunch finds it, and the rest the progress restored from that
//   startplay.* the first file is adopted before the map's own start, so these come from the real start of Chapter I
//               and its arrival checkpoint, not from the calls above
// It runs in the bots' save slot (LGSave.cpp IsBotRun): the player's save is neither read nor written.
#pragma once

#include "CoreMinimal.h"

class ALGGameMode;
class ULGSaveSubsystem;
class ULGProgressSubsystem;

class FLGSaveCheck
{
public:
	FLGSaveCheck(ALGGameMode* InMode, const FString& InDir);
	// before the map restores anything: the first file becomes the current save
	void Begin();
	void Tick(float Dt);

private:
	bool Adopt(const FString& File) const;
	void Line(const FString& File, const FString& Key, const FString& Value);
	void LoadLines(const FString& File, const TCHAR* Prefix);
	void ProgressLines(const FString& File, const TCHAR* Prefix);
	void Finish();

	TWeakObjectPtr<ALGGameMode> Mode;
	FString Dir;
	TArray<FString> Files, Out;
	float Time = 0.f;
	bool bDone = false, bFirstAdopted = false;
};
