// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGHighTier.h"

namespace LGCore
{
	namespace
	{
		// the number right after Prefix ("Adreno (TM) 750" -> 750), -1 when there is none
		int NumberAfter(const std::string& S, const std::string& Prefix)
		{
			const size_t At = S.find(Prefix);
			if (At == std::string::npos) return -1;
			size_t I = At + Prefix.size();
			int N = -1;
			while (I < S.size() && S[I] >= '0' && S[I] <= '9') { N = (N < 0 ? 0 : N * 10) + (S[I] - '0'); ++I; }
			return N;
		}
	}

	bool HighTier::AndroidFlagshipGpu(const std::string& Gpu)
	{
		// Adreno 740 (Snapdragon 8 Gen 2) and up in the 7xx line; the 8xx line from 820 (Snapdragon 8 Elite's 830, 8s Gen 4's
		// 825); the Adreno 810 of the Snapdragon 7s Gen 3 and the 7xx below 740 are mid-range parts
		const int Adreno = NumberAfter(Gpu, "Adreno (TM) ");
		if (Adreno >= 0) return (Adreno >= 740 && Adreno <= 799) || (Adreno >= 820 && Adreno <= 899);
		if (Gpu.find("Immortalis") != std::string::npos) return true;
		// Mali-G715 (Dimensity 9200, Tensor G3) and later; G710 and the G6xx / G5x mid and low parts stay out
		const int Mali = NumberAfter(Gpu, "Mali-G");
		if (Mali >= 0) return Mali >= 715 && Mali <= 999;
		// Xclipse 940 (Exynos 2400) and up; the 5xx are mid-range, the 920 / 930 a generation back
		const int Xclipse = NumberAfter(Gpu, "Xclipse ");
		if (Xclipse >= 0) return Xclipse >= 940 && Xclipse <= 999;
		return false;
	}

	bool HighTier::IsProven(bool bIOS, bool bIOSProven, const std::string& Gpu, long long RamBytes)
	{
		if (bIOS) return bIOSProven;
		return AndroidMeasured && RamBytes >= MinRamBytes && AndroidFlagshipGpu(Gpu);
	}

	int HighTier::AnisotropyFor(bool bOn, bool bIOS, bool bIOSProven, const std::string& Gpu, long long RamBytes)
	{
		return bOn && IsProven(bIOS, bIOSProven, Gpu, RamBytes) ? Anisotropy : 0;
	}
}
