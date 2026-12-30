// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// LGCore: no Unreal types; unit-tested by Tests/LGRuleWordTests.cpp.
#pragma once

#include <string>

namespace LGCore
{
	// the words our rules are asked with ("wave", "DODGE", "HMS"), in one agreed spelling. In Unreal such a word is
	// often an FName, and a packaged game keeps only the first spelling that anybody (the engine, a map, our code) gave
	// a name: "wave" can arrive as "Wave". So a name's text never goes to a rule as it is: LGRuleName.h brings it here
	// first. Plain A-Z only: our words are ASCII
	inline std::string RuleWord(std::string W)
	{
		for (char& C : W) if (C >= 'A' && C <= 'Z') C = static_cast<char>(C - 'A' + 'a');
		return W;
	}
	inline std::string RuleWordUpper(std::string W)
	{
		for (char& C : W) if (C >= 'a' && C <= 'z') C = static_cast<char>(C - 'a' + 'A');
		return W;
	}
	// for a rule whose own words are written in both ("IA_Pull", "SKM_Hollow"): the same word in any spelling
	inline bool SameWord(const char* A, const char* B)
	{
		if (!A || !B) return false;
		const auto Low = [](char C) { return C >= 'A' && C <= 'Z' ? static_cast<char>(C - 'A' + 'a') : C; };
		for (; *A && Low(*A) == Low(*B); ++A, ++B) {}
		return Low(*A) == Low(*B);
	}
	inline bool SameWord(const std::string& A, const char* B) { return SameWord(A.c_str(), B); }
}
