// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// what a landed blow shows on the body it lands on (LGCore/LGBlood.h)
#include "LGCore/LGBlood.h"

#include <algorithm>

namespace LGCore::Blood
{
	EBlood BloodOf(const std::string& Kind)
	{
		if (Kind == "Arin" || Kind == "Raider" || Kind == "Warden" || Kind == "Shieldbearer") return EBlood::Red;
		if (Kind == "Hunter" || Kind == "Thornling" || Kind == "Thornwarden") return EBlood::Dark;
		if (Kind == "Drowned" || Kind == "Mardun") return EBlood::Ichor;
		if (Kind == "Veyr") return EBlood::StoneDust;
		return EBlood::None;
	}

	const char* Name(EBlood B)
	{
		switch (B)
		{
		case EBlood::Red: return "Red";
		case EBlood::Dark: return "Dark";
		case EBlood::Ichor: return "Ichor";
		case EBlood::StoneDust: return "StoneDust";
		case EBlood::IceShards: return "IceShards";
		default: return "None";
		}
	}

	const char* EventOf(EBlood B)
	{
		switch (B)
		{
		case EBlood::Red: return "bloodRed";
		case EBlood::Dark: return "bloodDark";
		case EBlood::Ichor: return "bloodIchor";
		case EBlood::StoneDust: return "bloodStone";
		case EBlood::IceShards: return "bloodIce";
		default: return nullptr;
		}
	}

	Tint MarkTint(EBlood B)
	{
		switch (B)
		{
		case EBlood::Red: return { 0.16f, 0.01f, 0.012f };
		case EBlood::Dark: return { 0.07f, 0.006f, 0.008f };
		case EBlood::Ichor: return { 0.015f, 0.022f, 0.02f };
		default: return { 0.f, 0.f, 0.f };
		}
	}

	float SpurtScale(float Weight) { return 0.7f + 0.45f * std::clamp(Weight / 0.4f, 0.f, 1.f); }
	float MarkSize(float Weight) { return 16.f + (MarkSizeMaxCm - 16.f) * std::clamp(Weight / 0.4f, 0.f, 1.f); }
}
