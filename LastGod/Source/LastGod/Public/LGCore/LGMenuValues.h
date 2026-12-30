// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// every value a setting's row can read. A row is fitted by the widest of them, so it never changes from one
// line to two (or its size) as the setting is tapped through, and its ">" stays where the finger is. Engine-free: LGMenu.cpp
// asks it, Tests/LGGameplayTests.cpp walks every row through every value
#pragma once

#include "LGCore/LGAccount.h"
#include "LGCore/LGDifficulty.h"

#include <string>
#include <vector>

namespace LGCore::MenuLayout
{
	// a setting's plain row "name   < value >": its name, and its value with the arrows ("" for any other row)
	inline std::string SettingName(const std::string& Row) { const std::size_t At = Row.find("   <"); return At == std::string::npos ? Row : Row.substr(0, At); }
	inline std::string SettingValue(const std::string& Row) { const std::size_t At = Row.find("   <"); return At == std::string::npos ? std::string() : Row.substr(At + 3); }

	inline std::vector<std::string> SettingValues(const std::string& Name)
	{
		const auto Is = [&](const char* N) { return Name == N; };
		if (Is("Graphics quality") || Is("Visual effects")) return { "Auto", "Low", "Medium", "High", "Epic" };
		if (Is("Frame rate")) return { "30 fps", "60 fps", "90 fps", "120 fps" };
		if (Is("Volume") || Is("Music") || Is("Effects") || Is("Voice") || Is("Resolution") || Is("Button size") || Is("Opacity") || Is("Camera shake"))
		{
			std::vector<std::string> V = { "Off" };
			for (int P = 0; P <= 160; P += 5) V.push_back(std::to_string(P) + "%");
			return V;
		}
		if (Is("Hold time")) return { "0.20 s", "0.25 s", "0.30 s", "0.40 s" };
		if (Is("Controls")) return { "Simple", "Classic" };
		if (Is("Hand")) return { "Left", "Right" };
		if (Is("Guard")) return { "Toggle", "Hold" };
		if (Is("Practice language")) return { "English", "Hinglish" };
		if (Is("Subtitles")) return { "On", "Off", "English", "Hindi" };
		if (Is("Story reminder")) return { "On", "Off", "Blocked" };
		std::vector<std::string> V;
		const auto Add = [&](const std::string& Row) { const std::string One = SettingValue(Row); V.push_back(One.substr(2, One.size() - 4)); };
		if (Is(Difficulty::RowLabel))
		{
			for (int M = 0; M < Difficulty::Count; ++M) Add(Difficulty::SettingsRow(Difficulty::FromSave(M)));
			return V;
		}
		if (Is(Account::RowLabel) || Is(Account::RowLabelIos))
		{
			for (const auto St : { Account::EState::Off, Account::EState::SigningIn, Account::EState::SignedIn, Account::EState::Unavailable })
				for (const bool bOffer : { false, true }) Add(Account::SettingsRow(St, bOffer, Is(Account::RowLabelIos)));
			return V;
		}
		return { "On", "Off" };
	}

	// the row at its widest: Width(text) is its drawn width at any one size
	template <class FWidth>
	std::string WidestRow(const std::string& Row, FWidth&& Width)
	{
		if (SettingValue(Row).empty()) return Row;
		std::string Best = Row;
		float Most = Width(SettingValue(Row));
		for (const std::string& V : SettingValues(SettingName(Row)))
			if (const float W = Width("< " + V + " >"); W > Most) { Most = W; Best = SettingName(Row) + "   < " + V + " >"; }
		return Best;
	}

	// the middle of the "< value >" as drawn: left of it a tap turns the setting down, right of it up. TextX: where the row's
	// words start; RowW: the whole row's width on one line; ValueW: the "< value >" alone (on two lines it starts at TextX too)
	inline float ValueMid(float TextX, float RowW, float ValueW, bool bTwoLines) { return TextX + (bTwoLines ? 0.f : RowW - ValueW) + ValueW * 0.5f; }
}
