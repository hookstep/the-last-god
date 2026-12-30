// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// (players keep playing old versions): Google Play's in-app updates.
//   CheckOnce  once per launch (ALGGameMode::StartPlay): asks Play whether a newer release is out; the flow is chosen by
//              LGCore::UpdateRule (flexible by default, immediate for a release of priority 4 or 5). A flexible download
//              installs when the game is put away or on the next launch (LastGod_UPL.xml), so play is never cut.
//   Tick       ALGGameMode::Tick: records a declined flexible download (asked again 3 launches later)
// QA: -devUpdateQA=flex|imm runs the whole flow against Play's FakeAppUpdateManager (priority 2 / 5), logged as "LGUpdate:".
#pragma once

#include "CoreMinimal.h"

class ALGGameMode;

namespace LGUpdate
{
	void CheckOnce(ALGGameMode* Mode);
	void Tick(ALGGameMode* Mode);
}
