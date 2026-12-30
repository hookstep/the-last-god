// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGDifficulty.h"

#include <cctype>

namespace LGCore
{
	int Difficulty::FromName(const char* Text)
	{
		if (!Text) return -1;
		std::string S;
		for (const char* P = Text; *P; ++P) S += static_cast<char>(std::tolower(static_cast<unsigned char>(*P)));
		if (S == "story" || S == "0") return 0;
		if (S == "warrior" || S == "1") return 1;
		if (S == "godslayer" || S == "2") return 2;
		return -1;
	}

	const char* Difficulty::Blurb(EMode M)
	{
		return M == EMode::Warrior
			? "Foes hit harder, last longer and press you. Parries need sharper timing."
			: M == EMode::Godslayer
			? "For those who never fall. Foes hit far harder, last longer and come three at a time. Healing is scarce."
			: "For the story. The lightest blows; foes still come at you.";
	}

	std::string Difficulty::CardText()
	{
		std::string Out;
		for (int I = 0; I < Count; ++I) Out += std::string(Name(FromSave(I))) + ": " + Blurb(FromSave(I)) + "\n\n";
		return Out + CardBody;
	}

	std::string Difficulty::SettingsRow(EMode M)
	{
		return std::string(RowLabel) + "   < " + Name(M) + " " + std::to_string(ToSave(M) + 1) + "/" + std::to_string(Count) + " >";
	}

	std::string Difficulty::PauseRow(EMode M)
	{
		return std::string(RowLabel) + ": " + Name(M);
	}

	const char* Difficulty::SettingsLine(EMode M)
	{
		return M == EMode::Warrior
			? "Difficulty: Warrior. Foes hit harder, last longer and press you. Too easy? Godslayer is one step up."
			: M == EMode::Godslayer
			? "Difficulty: Godslayer. Foes hit far harder, last far longer and close in three at a time. Healing is scarce."
			: "Difficulty: Story. The lightest blows; foes still come at you. Too easy? Try Warrior or Godslayer.";
	}

	const char* Difficulty::HarderHint(EMode M)
	{
		return M == EMode::Story ? "Too easy? Try Warrior or Godslayer in Settings"
			: M == EMode::Warrior ? "Too easy? Try Godslayer in Settings"
			: "";
	}

	float Difficulty::Windup(EMode M, float Seconds)
	{
		const float S = Seconds * WindupScale(M);
		// (never shortened under the floor, and a wind-up already under it is left as it was)
		if (Seconds <= MinWindup) return Seconds;
		return S < MinWindup ? MinWindup : S;
	}

	float Difficulty::UnleashedWindup(EMode M, float Seconds, float Pace)
	{
		const float Floor = UnleashedMinWindup(M);
		// (a wind-up already under the floor is left as it was: a combo's quick re-tell, a boss's own)
		if (Seconds <= Floor) return Seconds;
		const float S = Seconds * UnleashedWindupScale(M) * (Pace > 0.f && Pace < 1.f ? Pace : 1.f);
		return S < Floor ? Floor : S;
	}

	int Difficulty::ComboBlows(EMode M, double Roll)
	{
		const int Max = UnleashedComboMax(M);
		const int N = 1 + static_cast<int>((Roll < 0.0 ? 0.0 : Roll) * Max);
		return N > Max ? Max : N;
	}

	Difficulty::EDefense Difficulty::PickDefense(ERole R, double Roll)
	{
		const double X = Roll < 0.0 ? 0.0 : Roll;
		switch (R)
		{
		case ERole::Fodder: return X < 0.5 ? EDefense::Guard : X < 0.75 ? EDefense::BackStep : EDefense::SideStep;
		case ERole::Skirmisher: return X < 0.45 ? EDefense::SideStep : X < 0.8 ? EDefense::Roll : EDefense::Guard;
		case ERole::Brute: return X < 0.8 ? EDefense::Guard : EDefense::BackStep;
		case ERole::Ranged: return X < 0.6 ? EDefense::BackStep : EDefense::Roll;
		case ERole::Elite: return X < 0.55 ? EDefense::Guard : EDefense::SideStep;
		}
		return EDefense::None;
	}

	int Difficulty::HeartwoodDrop(EMode M, int Orbs, int& Carry)
	{
		if (Orbs <= 0) return 0;
		if (M != EMode::Godslayer) return Orbs;
		// half of them, the odd one owed to the next drop: 1, 1, 1, 1 gives 0, 1, 0, 1; a boss's 4 gives 2
		const int Total = Orbs + (Carry > 0 ? 1 : 0);
		Carry = Total % 2;
		return Total / 2;
	}
}
