// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGGraphics.h"
#include <cmath>
#include "LGCore/LGRules.h"

#include <cstdio>
#include <cstdlib>

namespace LGCore
{
	namespace Graphics
	{
		namespace
		{
			constexpr int Steps = static_cast<int>(sizeof(ResolutionSteps) / sizeof(ResolutionSteps[0]));
			int IndexOf(int Percent)
			{
				int Best = Steps - 1;
				for (int I = 0; I < Steps; ++I)
					if (std::abs(ResolutionSteps[I] - Percent) < std::abs(ResolutionSteps[Best] - Percent)) Best = I;
				return Best;
			}
			int Clamp(int V, int Lo, int Hi) { return V < Lo ? Lo : V > Hi ? Hi : V; }
			const char* const Levels[] = { "Low", "Medium", "High", "Epic" };
		}

		int SnapResolution(int Percent)
		{
			return Percent <= 0 ? ResolutionDefault : ResolutionSteps[IndexOf(Percent)];
		}

		int NextResolution(int Percent, int Dir)
		{
			const int I = IndexOf(SnapResolution(Percent));
			return ResolutionSteps[Clamp(I + (Dir < 0 ? -1 : Dir > 0 ? 1 : 0), 0, Steps - 1)];
		}

		float ScreenPercent(int GovernorPercent, int Resolution)
		{
			return static_cast<float>(GovernorPercent) * static_cast<float>(SnapResolution(Resolution)) / 100.f;
		}

		int NextEffects(int Level, int Dir, int Ceiling)
		{
			return NextLevel(Clamp(Level, EffectsAuto, 3), Dir, EffectsAuto, Ceiling);
		}

		int EffectsQuality(int Level, int BaseQuality, int GovernorCut)
		{
			const int Want = Level < 0 ? Clamp(BaseQuality, 0, 3) : Clamp(Level, 0, 3);
			return Clamp(Want - (GovernorCut > 0 ? GovernorCut : 0), 0, 3);
		}

		int HeldLevel(int Level, int Ceiling) { const int C = Clamp(Ceiling, 0, 3); return Level < C ? Level : C; }

		int NextLevel(int Level, int Dir, int Lowest, int Ceiling)
		{
			const int Shown = HeldLevel(Level, Ceiling), Next = Clamp(Shown + (Dir < 0 ? -1 : Dir > 0 ? 1 : 0), Lowest, Clamp(Ceiling, 0, 3));
			return Next == Shown ? Level : Next;
		}

		std::string CeilingLine(int Ceiling)
		{
			return Ceiling >= 3 ? std::string() : std::string("Quality and effects go up to ") + Levels[Clamp(Ceiling, 0, 3)] + " on this device.";
		}

		std::vector<int> FrameChoices(bool bAllow60)
		{
			if (bAllow60) return { 30, 60 };
			return { 30 };
		}

		float FrameCap(int Saved, bool bAllow60)
		{
			return bAllow60 ? PhoneFrameRate(Saved) : PhoneFrameLimit;
		}

		int NextFrameRate(int Saved, bool bAllow60)
		{
			if (!bAllow60) return 30;
			return Saved >= 60 ? 30 : 60;
		}

		float BossScreenPercent(float Percent, bool bBossFight, float Scale)
		{
			if (!bBossFight || Scale >= 1.f || Scale <= 0.f) return Percent;
			const float P = Percent * Scale;
			return P < 50.f ? (Percent < 50.f ? Percent : 50.f) : P;
		}

		float PlayScreenPercent(float Percent, float Boss, float Scale)
		{
			const float Play = BossScreenPercent(Percent, true, Scale);
			return Play < Boss ? Play : Boss;
		}

		float SkyCaptureNear(float DomeRadius, float Off)
		{
			const float Clear = DomeRadius - (Off < 0.f ? -Off : Off);
			return Clear > 0.f ? 0.95f * Clear / 1.7320508f : 0.f;
		}

		bool SkyOnceAgain(bool bAllDrawn, unsigned Drawn, unsigned Captured, bool bOwed)
		{
			// (no dome at all: the light stays as it is, a place without a sky keeps what it was given)
			return bAllDrawn && Drawn != 0 && (bOwed || Drawn != Captured);
		}

		std::vector<int> FrameChoices(bool bAllowHigh, const std::vector<int>& DisplayHz)
		{
			std::vector<int> Out = { 30 };
			if (!bAllowHigh) return Out;
			const std::vector<int> Hz = DisplayHz.empty() ? std::vector<int>{ 60 } : DisplayHz;
			for (int R : FrameRates)
			{
				if (R == 30) continue;
				for (int D : Hz)
					if (D >= R && D % R == 0) { Out.push_back(R); break; }
			}
			return Out;
		}

		int DefaultFrameRate(bool bDefault60, const std::vector<int>& Choices)
		{
			for (int C : Choices) if (bDefault60 && C == 60) return 60;
			return 30;
		}

		int EffectiveFrameRate(int Saved, bool bChosen, bool bDefault60, const std::vector<int>& Choices)
		{
			const int Want = bChosen || Saved != 30 ? Saved : DefaultFrameRate(bDefault60, Choices);
			int Best = 30;
			for (int C : Choices) if (C <= Want && C > Best) Best = C;
			return Best;
		}

		int NextFrameRate(int Rate, const std::vector<int>& Choices, int Dir)
		{
			// (the row's left half steps back, as on every other row)
			if (Dir < 0)
			{
				for (size_t K = Choices.size(); K-- > 0;) if (Choices[K] < Rate) return Choices[K];
				return Choices.empty() ? 30 : Choices.back();
			}
			for (int C : Choices) if (C > Rate) return C;
			return 30;
		}

		std::string FrameRow(int Rate, const std::vector<int>& Choices)
		{
			char B[48];
			if (Choices.size() <= 1) return "Frame rate   30 fps";
			std::snprintf(B, sizeof(B), "Frame rate   < %d fps >", Rate);
			return B;
		}

		std::string FrameNote(int Rate)
		{
			// (the governor holds a steady 30 when it must, LGCore/LGPace.h: the page says so)
			if (Rate > 60) return "More battery, a warmer device. It may hold 60 or 30.";
			if (Rate == 60) return "More battery than 30. A warm device holds a steady 30.";
			return std::string();
		}

		std::string ResolutionRow(int Percent)
		{
			char B[64];
			std::snprintf(B, sizeof(B), "Resolution   < %d%% >", SnapResolution(Percent));
			return B;
		}

		std::string EffectsRow(int Level)
		{
			const int L = Clamp(Level, EffectsAuto, 3);
			return std::string("Visual effects   < ") + (L < 0 ? "Auto" : Levels[L]) + " >";
		}

		std::string FrameRow(int Saved, bool bAllow60)
		{
			// (a phone held at 30 shows the number with no arrows: nothing to change, and a tap does nothing)
			if (!bAllow60) return "Frame rate   30 fps";
			return Saved >= 60 ? "Frame rate   < 60 fps >" : "Frame rate   < 30 fps >";
		}
	}
}
