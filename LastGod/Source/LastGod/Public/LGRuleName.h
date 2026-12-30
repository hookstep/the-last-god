// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#pragma once

#include "CoreMinimal.h"
#include "LGCore/LGRuleWord.h"

// the border between the game's names and the engine-free rules (LGCore). An FName compares without regard to case,
// but its text in a packaged game is the first spelling anybody gave it, "Wave" for our "wave", and the rules compare
// letter by letter. Every name that a rule is asked with goes through one of these; Tests/name_border_test.py fails when
// the raw text of a name is handed over again.
namespace LG
{
	// in small letters: blows, puzzles, secrets
	inline std::string RuleWord(const FName& N) { return LGCore::RuleWord(std::string(TCHAR_TO_UTF8(*N.ToString()))); }
	// in capitals: the hammer's blows (HM1, HMS)
	inline std::string RuleWordUpper(const FName& N) { return LGCore::RuleWordUpper(std::string(TCHAR_TO_UTF8(*N.ToString()))); }
}
