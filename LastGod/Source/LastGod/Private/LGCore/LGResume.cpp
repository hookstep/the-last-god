// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGResume.h"

namespace LGCore
{
	int Resume::StartBeat(const std::vector<FBeat>& Beats, const std::string& Checkpoint)
	{
		int Start = 0;
		if (Checkpoint.empty()) return Start;
		for (int I = 0; I < static_cast<int>(Beats.size()); ++I)
			if (Beats[I].Id == Checkpoint) Start = I;
		return Start;
	}

	int Resume::PlaceBeat(const std::vector<FBeat>& Beats, int Start)
	{
		if (Start < 0 || Start >= static_cast<int>(Beats.size())) return -1;
		for (int I = Start; I >= 0; --I)
			if (Beats[I].bCheckpoint) return I;
		return -1;
	}
}
