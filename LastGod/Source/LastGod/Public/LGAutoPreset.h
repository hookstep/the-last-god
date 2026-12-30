// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the game's own graphics preset goes down by itself on a phone that stays slow. The rule, and who it is for:
// LGCore/LGAutoPreset.h. Fed by ULGPerfSubsystem (the governor's windows); phones only.
#pragma once

#include "CoreMinimal.h"

class ULGSettingsSave;
class UWorld;

namespace LGAutoPreset
{
	// the first start's own pick was just applied (ULGMenuWidget::QuickStartFirstLaunch)
	void MarkOwn();
	// at the start of the game, once the settings are read: an unmarked choice that the first start made (AutoPreset::WasFirstStart)
	void TakeOldChoice(const ULGSettingsSave* Set);
	// the preset in use is the game's own pick and no row was touched since: no lag card for slow frames, it goes down itself
	bool IsOwn(const UWorld* World);
	// the lag card asks him (a warm phone): whatever he answers, the choice is his from here on
	void Asked();
	// a window of the governor
	void Window(double Seconds, double Fps, int32 Thermal);
	// every frame: takes the step at its moment, and says so when play goes on
	void Tick(UWorld* World, double Dt);
	void MapLoaded();
}
