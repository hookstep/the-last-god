// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGHelp.h"

#include <algorithm>
#include <cmath>

namespace LGCore
{
namespace Help
{
	static std::string PlaceKey(const std::string& Place)
	{
		std::string Out = Place;
		for (char& C : Out) if (C >= 'A' && C <= 'Z') C = static_cast<char>(C - 'A' + 'a');
		return Out;
	}

	EKind KindOf(const std::string& Word)
	{
		const std::string W = PlaceKey(Word);
		return W == "boss" ? EKind::Boss : W == "group" ? EKind::Group : EKind::None;
	}

	EFor For(Difficulty::EMode Mode, bool bChosen)
	{
		if (Mode == Difficulty::EMode::Godslayer) return EFor::None;
		return Mode == Difficulty::EMode::Warrior && bChosen ? EFor::Late : EFor::Full;
	}

	int Level(EFor F, int Defeats)
	{
		if (F == EFor::None) return 0;
		return std::clamp(F == EFor::Late ? Defeats - 1 : Defeats, 0, 2);
	}

	bool LastBreath(EKind K, EFor F, int Defeats)
	{
		if (F == EFor::None || K == EKind::None) return false;
		if (K == EKind::Group) return Level(F, Defeats) >= 2;
		return F == EFor::Full || Defeats >= 1;
	}

	float Blow(EKind K, EFor F, int Defeats, float Amount, float Health, float MaxHealth)
	{
		const int L = K == EKind::None ? 0 : Level(F, Defeats);
		const float Scale = K == EKind::Boss ? (L >= 2 ? 0.6f : L == 1 ? 0.8f : 1.f) : (L >= 2 ? 0.8f : 1.f);
		const bool bLast = LastBreath(K, F, Defeats);
		if (Amount <= 0.f || (Scale >= 1.f && !bLast)) return Amount;
		float Out = Amount * Scale;
		if (bLast)
		{
			// (the part of the blow above the line counts in full)
			const float Above = std::max(0.f, Health - LastShare * MaxHealth);
			if (Out <= Above) { if (Scale >= 1.f) return Amount; }
			else Out = Above + (Out - Above) * LastTakes;
		}
		return std::min(Amount, std::max(1.f, std::round(Out)));
	}

	FPace Pace(FPace Own, EFor F, int Defeats)
	{
		if (Level(F, Defeats) < 1) return Own;
		// (0 strikers is a fight without turns: it stays one)
		if (Own.Strikers > 1) --Own.Strikers;
		Own.Gap += GapMore;
		return Own;
	}

	bool TurnsAfter(EKind K, EFor F, int Defeats) { return K == EKind::Group && Level(F, Defeats) > 0; }

	float LimitMore(EKind K, EFor F, int Defeats) { return K == EKind::None ? 0.f : LimitMoreS * static_cast<float>(Level(F, Defeats)); }

	int Counts::Fell(const std::string& Place) { return ++By[PlaceKey(Place)]; }
	void Counts::Won(const std::string& Place) { By.erase(PlaceKey(Place)); }
	int Counts::At(const std::string& Place) const
	{
		const auto It = By.find(PlaceKey(Place));
		return It == By.end() ? 0 : It->second;
	}

	std::string EventKey(const std::string& Place, int Level)
	{
		if (Level < 1) return std::string();
		std::string Name = PlaceKey(Place);
		if (const size_t C = Name.find(':'); C != std::string::npos) Name = Name.substr(C + 1);
		const bool bSecond = !Name.empty() && Name.back() == '+';
		if (bSecond) Name.pop_back();
		if (Name.empty()) return std::string();
		const std::string End = std::string(bSecond ? "_b" : "") + "_help" + std::to_string(std::min(Level, 2));
		return Name.substr(0, 24 - End.size()) + End;
	}

	bool KeepDodge(float StaggerLeft, bool bHeld, EFor F)
	{
		return StaggerLeft > 0.f && StaggerLeft <= KeepWithin && !bHeld && F != EFor::None;
	}

	double KeptAt(double PendingAt, double Now, float StaggerLeft, bool bServing, bool bKeep)
	{
		// (a kept press is due in the future, any other lies in the past)
		const bool bKept = PendingAt > Now;
		if (bServing && !bKept) return PendingAt;
		return bKeep ? Now + StaggerLeft : bKept ? Nothing : PendingAt;
	}
}
}
