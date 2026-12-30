// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGAutoPreset.h"
#include "LGCore/LGGraphics.h"
#include "LGCore/LGRuleWord.h"

namespace LGCore
{
	namespace AutoPreset
	{
		namespace
		{
			const char* const OwnLine = "by=game";
			const char* const SayLine = "say=1";

			bool HasLine(const std::string& ChoiceFile, const std::string& Want)
			{
				if (Preset::ParseFile(ChoiceFile) == Preset::None) return false;
				for (size_t At = ChoiceFile.find(Want); At != std::string::npos; At = ChoiceFile.find(Want, At + 1))
				{
					const size_t End = At + Want.size();
					if ((At == 0 || ChoiceFile[At - 1] == '\n') && (End == ChoiceFile.size() || ChoiceFile[End] == '\n' || ChoiceFile[End] == '\r')) return true;
				}
				return false;
			}

			std::string AddLine(const std::string& ChoiceFile, const std::string& Line)
			{
				if (Preset::ParseFile(ChoiceFile) == Preset::None || HasLine(ChoiceFile, Line)) return ChoiceFile;
				return ChoiceFile + (ChoiceFile.back() == '\n' ? "" : "\n") + Line + "\n";
			}

			std::string TakeLine(const std::string& ChoiceFile, const std::string& Line)
			{
				std::string Out;
				for (size_t At = 0; At < ChoiceFile.size();)
				{
					const size_t End = ChoiceFile.find('\n', At), Next = End == std::string::npos ? ChoiceFile.size() : End + 1;
					const std::string Row = ChoiceFile.substr(At, Next - At);
					if (Row.substr(0, Row.find_first_of("\r\n")) != Line) Out += Row;
					At = Next;
				}
				return Out;
			}
		}

		bool IsOwn(const std::string& ChoiceFile) { return HasLine(ChoiceFile, OwnLine); }
		std::string MarkOwn(const std::string& ChoiceFile) { return AddLine(ChoiceFile, OwnLine); }
		std::string TakeMark(const std::string& ChoiceFile) { return TakeLine(ChoiceFile, OwnLine); }

		bool ToSay(const std::string& ChoiceFile) { return IsOwn(ChoiceFile) && HasLine(ChoiceFile, SayLine); }
		std::string MarkSay(const std::string& ChoiceFile) { return IsOwn(ChoiceFile) ? AddLine(ChoiceFile, SayLine) : ChoiceFile; }
		std::string TakeSay(const std::string& ChoiceFile) { return TakeLine(ChoiceFile, SayLine); }

		bool WasFirstStart(const FOldChoice& C, int MaxQuality)
		{
			return Preset::ParseFile(C.File) == Preset::HD && !IsOwn(C.File) && Preset::ParseCap(C.File) < 0
				&& RuleWord(C.Profile) == "android_powervr_bseries" && C.MemoryGB >= 8 && C.bNewPlayer && C.bSameSecond && C.LagCards == 0
				&& !TouchedByHand(Preset::HD, C.Rows, MaxQuality);
		}

		bool TouchedByHand(Preset::EPreset InUse, const FRows& R, int MaxQuality)
		{
			if (InUse == Preset::None) return true;
			const Preset::FSpec S = Preset::Of(InUse, MaxQuality);
			// (the first start turns no textures on that would have to be downloaded: LGCore::Preset::AutoKeepsHD)
			return R.bQualityAuto || !R.bAdaptive || R.bFrameRateChosen || R.bHDTextures || R.Quality != S.Overall || R.Effects != S.Effects
				|| Graphics::SnapResolution(R.Resolution) != S.Resolution;
		}

		bool SamePicture(Preset::EPreset A, Preset::EPreset B, int MaxQuality)
		{
			const Preset::FSpec X = Preset::Of(A, MaxQuality), Y = Preset::Of(B, MaxQuality);
			return X.Overall == Y.Overall && X.Resolution == Y.Resolution && X.Shadows == Y.Shadows && X.Effects == Y.Effects;
		}

		Preset::EPreset Next(Preset::EPreset InUse, bool bOwn, int MaxQuality)
		{
			if (!bOwn || InUse == Preset::None || InUse == Preset::Smooth) return Preset::None;
			const Preset::EPreset To = Preset::Lower(InUse);
			return SamePicture(InUse, To, MaxQuality) ? Preset::None : To;
		}

		bool Counts(const FWindow& N) { return N.bPlay && N.Fps > 0.0 && N.Thermal < 2 && N.Building < BuildPolls; }

		int SlowIn(const FWatch& W)
		{
			int N = 0;
			for (unsigned P = W.Past; P; P &= P - 1) ++N;
			return N;
		}

		bool Feed(FWatch& W, const FWindow& N)
		{
			if (W.bDone) return false;
			W.Clock += N.Seconds;
			if (W.Rest > 0) { --W.Rest; return W.bDue; }
			if (W.Clock <= Preset::WarmupSeconds || !Counts(N)) return W.bDue;
			W.Past = ((W.Past << 1) | (N.Fps < SlowFps ? 1u : 0u)) & ((1u << Stretch) - 1u);
			if (W.Seen < Stretch) ++W.Seen;
			const int Slow = SlowIn(W);
			if (W.Seen >= Stretch && Slow >= SlowOf) W.bDue = true;
			else if (Slow <= EasedAt) W.bDue = false;
			return W.bDue;
		}

		void MapLoaded(FWatch& W)
		{
			W.Clock = 0.0;
			W.Rest = 0;
			if (!W.bDue) { W.Past = 0; W.Seen = 0; }
		}

		void Back(FWatch& W) { W.Rest = RestWindows; }

		bool MayStep(const FMoment& M) { return M.bLoading || (M.bPausePage && !M.bScene && !M.bFight); }

		bool MaySay(const FMoment& M) { return !M.bLoading && !M.bPausePage && !M.bOtherPage && !M.bScene && !M.bFight; }

		std::string Line(Preset::EPreset To)
		{
			// (each written out: its Hindi is found by the whole line, the block "screen" of Content/Data/Subtitles_hi.json)
			switch (To)
			{
			case Preset::Smooth: return "Graphics set to Smooth for steady play. Change it in Settings";
			case Preset::Balanced: return "Graphics set to Balanced for steady play. Change it in Settings";
			case Preset::HD: return "Graphics set to HD for steady play. Change it in Settings";
			default: return "";
			}
		}
	}
}
