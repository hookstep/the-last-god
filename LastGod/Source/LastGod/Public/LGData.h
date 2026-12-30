// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The shared moveset and tuning. Read once: the DataTable /Game/Data/DT_Moveset (made from Moveset.csv by
// Scripts/import_data.py) through UE reflection and LGCore::MoveSpecFromFields, or, if the table is missing, the CSVs
// in Content/Data straight through the same core parser.
#pragma once

#include "CoreMinimal.h"
#include "LGCore/LGMoveTable.h"

class UDataTable;

namespace LGData
{
	LASTGOD_API const LGCore::MoveTable& Moves();
	LASTGOD_API const LGCore::Tuning& Tuning();
	// Where the moveset came from ("DataTable /Game/Data/DT_Moveset", "Content/Data/Moveset.csv", or an error).
	LASTGOD_API const FString& Source();
	LASTGOD_API bool LoadFromDataTable(const UDataTable* Table, LGCore::MoveTable& Out, FString& Error);
	// Re-read (after a reimport in the editor).
	LASTGOD_API void Reload();
}
