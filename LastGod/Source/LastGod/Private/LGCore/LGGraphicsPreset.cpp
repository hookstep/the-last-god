// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGGraphicsPreset.h"
#include "LGCore/LGGraphics.h"
#include "LGCore/LGRuleWord.h"

#include <cstdio>

namespace LGCore
{
	namespace Preset
	{
		namespace
		{
			const char* const Names[Count] = { "Smooth", "Balanced", "HD", "Ultra" };
			// (the middle dot is in the menu font: the touch hint line draws it)
			const char* const Dot = "  \xC2\xB7  ";
			std::string Trim(const std::string& S)
			{
				size_t A = 0, B = S.size();
				while (A < B && (S[A] == ' ' || S[A] == '\t' || S[A] == '\r' || S[A] == '\n')) ++A;
				while (B > A && (S[B - 1] == ' ' || S[B - 1] == '\t' || S[B - 1] == '\r' || S[B - 1] == '\n')) --B;
				return S.substr(A, B - A);
			}
		}

		FSpec Of(EPreset P)
		{
			FSpec S;
			switch (P)
			{
			case Smooth:   S.Overall = 0; S.Resolution = 70;  S.bHDTextures = false; S.Effects = 0; S.Fps = 30; break;
			case Balanced: S.Overall = 1; S.Resolution = 90;  S.bHDTextures = false; S.Effects = 1; S.Fps = 30; break;
			case HD:       S.Overall = 2; S.Resolution = 100; S.bHDTextures = true;  S.Effects = 2; S.Fps = 30; break;
			case Ultra:    S.Overall = 3; S.Resolution = 100; S.bHDTextures = true;  S.Effects = 3; S.Fps = 30; break;
			default: break;
			}
			S.Shadows = S.Overall;
			return S;
		}

		FSpec Of(EPreset P, int MaxQuality)
		{
			FSpec S = Of(P);
			const int Cap = MaxQuality < 0 ? 0 : MaxQuality > 3 ? 3 : MaxQuality;
			// under the cap Balanced draws the full resolution, so no
			// upscale pass is paid for the 10% fewer pixels; Smooth keeps its 70%
			if (P == Balanced && Cap < Of(HD).Overall && Cap <= S.Overall) S.Resolution = 100;
			S.Overall = S.Overall < Cap ? S.Overall : Cap;
			S.Effects = S.Effects < Cap ? S.Effects : Cap;
			S.Shadows = S.Overall;
			return S;
		}

		const char* Name(EPreset P) { const int I = static_cast<int>(P); return I >= 0 && I < Count ? Names[I] : ""; }

		FSpec On(EPreset P, const FPhone& Phone)
		{
			FSpec S = Of(P, Phone.Cap);
			S.bHDTextures = S.bHDTextures && Phone.bTextures;
			return S;
		}

		bool SamePicture(const FSpec& A, const FSpec& B)
		{
			return A.Overall == B.Overall && A.Resolution == B.Resolution && A.bHDTextures == B.bHDTextures && A.Shadows == B.Shadows && A.Effects == B.Effects;
		}

		EPreset ShownAs(EPreset P, const FPhone& Phone)
		{
			for (int I = 0; I < static_cast<int>(P); ++I)
				if (SamePicture(On(static_cast<EPreset>(I), Phone), On(P, Phone))) return static_cast<EPreset>(I);
			return P;
		}

		bool Offered(EPreset P, const FPhone& Phone) { return P != None && ShownAs(P, Phone) == P; }

		EPreset LowerOn(EPreset P, const FPhone& Phone)
		{
			const FSpec Now = On(P, Phone);
			const auto AsHeavy = [&](EPreset L) { const FSpec S = On(L, Phone); return S.Overall == Now.Overall && S.Resolution == Now.Resolution && S.Effects == Now.Effects; };
			EPreset L = Lower(ShownAs(P, Phone));
			while (L > Smooth && AsHeavy(L)) L = Lower(L);
			return ShownAs(L, Phone);
		}

		EPreset PickOf(EPreset Row, EPreset Saved, const FPhone& Phone)
		{
			if (!Offered(Row, Phone)) return None;
			return Saved != None && ShownAs(Saved, Phone) == Row ? Saved : Row;
		}

		bool RowHeld(const std::string& Row, const FPhone& Phone)
		{
			const EPreset P = FromRow(Row);
			return P != None && !Offered(P, Phone);
		}

		int StepRow(const std::vector<std::string>& Rows, int Index, int Dir, const FPhone& Phone)
		{
			const int N = static_cast<int>(Rows.size());
			for (int K = 0, At = Index; K < N; ++K)
			{
				At = ((At + Dir) % N + N) % N;
				if (!RowHeld(Rows[static_cast<size_t>(At)], Phone)) return At;
			}
			return Index;
		}

		std::string Blurb(EPreset P, const FPhone& Phone)
		{
			// (each says what it gives on this phone and no more. "HD textures" stood on every iPhone, which draws the
			// standard ones)
			if (P == None) return "";
			if (!Offered(P, Phone)) return HeldText;
			const FSpec S = On(P, Phone), B = On(Balanced, Phone);
			switch (P)
			{
			case Smooth: return "steadiest frames, lightest look, stays cool";
			case Balanced: return S.Shadows > 0 ? "sharp and steady, soft shadows" : "a sharper picture, the lightest look";
			case HD:
			{
				std::string T;
				const auto Add = [&T](bool bIs, const char* What) { if (bIs) T += (T.empty() ? "" : ", ") + std::string(What); };
				Add(S.bHDTextures, "HD textures");
				Add(S.Resolution > B.Resolution, "sharper picture");
				Add(S.Effects > B.Effects, "richer effects");
				return T;
			}
			default: return "the richest shadows and effects";
			}
		}

		EPreset Clamp(int V) { return V >= 0 && V < Count ? static_cast<EPreset>(V) : None; }

		std::string FileText(EPreset P, int Cap)
		{
			if (P == None) return "";
			return std::string("preset=") + Names[P] + "\nversion=1\n" + (Cap >= 0 ? "cap=" + std::to_string(Cap > 3 ? 3 : Cap) + "\n" : std::string());
		}

		int ParseCap(const std::string& Text)
		{
			for (size_t At = 0; At < Text.size();)
			{
				const size_t End = Text.find('\n', At), Stop = End == std::string::npos ? Text.size() : End;
				const std::string Line = Trim(Text.substr(At, Stop - At));
				if (Line.size() == 5 && Line.rfind("cap=", 0) == 0 && Line[4] >= '0' && Line[4] <= '3') return Line[4] - '0';
				At = Stop + 1;
			}
			return -1;
		}

		std::string WithCap(const std::string& Text, int Cap)
		{
			std::string Out;
			for (size_t At = 0; At < Text.size();)
			{
				const size_t End = Text.find('\n', At), Next = End == std::string::npos ? Text.size() : End + 1;
				if (Text.compare(At, 4, "cap=") != 0) Out += Text.substr(At, Next - At);
				At = Next;
			}
			return Out + (Out.empty() || Out.back() == '\n' ? "" : "\n") + "cap=" + std::to_string(Cap < 0 ? 0 : Cap > 3 ? 3 : Cap) + "\n";
		}

		ERegrant Regrant(EPreset P, int WasCap, int Cap, int Quality, bool bQualityAuto, int Resolution, int Effects)
		{
			if (P == None) return ERegrant::Nothing;
			const int Under = WasCap < 0 ? Cap : WasCap;
			if (!Matches(P, Quality, bQualityAuto, Resolution, Effects, 30, Of(P).bHDTextures, Under)) return ERegrant::Nothing;
			// (an old file on a phone that nothing holds needs no line: there is nothing to give back)
			if (WasCap < 0) return Cap < 3 ? ERegrant::Stamp : ERegrant::Nothing;
			return Cap > WasCap ? ERegrant::Raise : ERegrant::Nothing;
		}

		EPreset ParseFile(const std::string& Text)
		{
			size_t At = 0;
			while (At <= Text.size())
			{
				const size_t End = Text.find('\n', At);
				const std::string Line = Trim(Text.substr(At, End == std::string::npos ? std::string::npos : End - At));
				if (Line.rfind("preset=", 0) == 0)
				{
					const std::string V = Trim(Line.substr(7));
					for (int I = 0; I < Count; ++I)
						if (V == Names[I]) return static_cast<EPreset>(I);
					return None;
				}
				if (End == std::string::npos) break;
				At = End + 1;
			}
			return None;
		}

		EPreset FromDisk(EPreset InFile, bool bFileThere, int SlotCopy) { return InFile == None && bFileThere ? Clamp(SlotCopy) : InFile; }

		bool ShowSetup(EPreset Saved, bool bAutomatedRun) { return Saved == None && !bAutomatedRun; }

		std::string SetupTitle() { return "Graphics"; }

		std::string SetupBody()
		{
			// (one short line; where to change it later is the footer's: the tablet gate's OCR read this small two-line
			// body's "Settings > Graphics" as rows drawn over each other at 2560x1600, three runs of three)
			return "Choose how the game looks on this device.";
		}

		EPreset Recommend(const std::string& DeviceProfile, int MemoryGB, bool bIOS)
		{
			if (bIOS) return Balanced;
			// (in any spelling: the profile is an object of the engine, its name comes as the packaged game first spelled it)
			const std::string P = RuleWord(DeviceProfile);
			if (P.rfind("android_lowend", 0) == 0 || MemoryGB < 4) return Smooth;
			if (P.rfind("android_powervr_ge8", 0) == 0) return Smooth;
			const bool bGood = P.rfind("android_good", 0) == 0 || P.find("high") != std::string::npos
				|| P.find("adreno7") != std::string::npos || P.find("adreno8") != std::string::npos;
			return bGood && MemoryGB >= 8 ? HD : Balanced;
		}

		bool QuickStart(EPreset Saved, bool bHasSave, bool bDifficultyAsked, bool bAutomatedRun)
		{
			return ShowSetup(Saved, bAutomatedRun) && !bHasSave && !bDifficultyAsked;
		}

		EPreset AutoPick(EPreset Recommended) { return Recommended == None ? Balanced : Clamp(Recommended); }

		std::string SetupBody(EPreset Recommended)
		{
			if (Recommended == None) return SetupBody();
			return std::string(Name(Recommended)) + " is marked: it suits this device.";
		}

		std::vector<std::string> SetupRows(const FPhone& Phone)
		{
			std::vector<std::string> R;
			for (int I = 0; I < Count; ++I) R.push_back(std::string(Names[I]) + Dot + Blurb(static_cast<EPreset>(I), Phone));
			return R;
		}

		EPreset FromRow(const std::string& Row)
		{
			for (int I = 0; I < Count; ++I)
			{
				const std::string N = Names[I];
				// the name, then the end of the row or a separator ("HD" must not match "HDR" or "HD textures   < On >")
				if (Row.rfind(N, 0) == 0 && (Row.size() == N.size() || Row.compare(N.size(), 2, "  ") == 0)
					&& Row.find("   <") == std::string::npos)
					return static_cast<EPreset>(I);
			}
			return None;
		}

		std::string PageRow(EPreset P, EPreset InUse, bool bCustom, const FPhone& Phone)
		{
			// (the name only: the Graphics page sets its rows in two columns, and a preset's blurb ran into the
			// column beside it on a 2400-wide phone; the blurb of the preset in use is in the page's line, PageLine)
			// (a grey row says why; one that does not fit its column goes on two lines, broken at the dot: MenuLayout::SplitRow)
			std::string R = Name(P);
			if (P != None && !Offered(P, Phone)) return R + Dot + HeldText;
			if (P == ShownAs(InUse, Phone) && !bCustom) R += "  (in use)";
			return R;
		}

		std::string PageLine(EPreset InUse, bool bCustom, const FPhone& Phone)
		{
			if (InUse == None) return "Pick a preset, or set each row below yourself.";
			const EPreset Shown = ShownAs(InUse, Phone);
			// (under a cap it says how far the two rows go, so that nobody looks for a level that is not there)
			const std::string Held = Graphics::CeilingLine(Phone.Cap);
			if (bCustom) return std::string("Custom: your own settings, starting from ") + Name(Shown) + "." + (Held.empty() ? "" : " " + Held);
			return std::string(Name(Shown)) + " is in use: " + Blurb(Shown, Phone) + ". " + (Held.empty() ? "The rows below show what it set." : Held);
		}

		bool Matches(EPreset P, int Quality, bool bQualityAuto, int Resolution, int Effects, int FrameRate, bool bHDUserOn, int MaxQuality)
		{
			// (the frame rate is no part of a preset: Settings > Graphics > Frame rate stands apart)
			(void)FrameRate;
			if (P == None) return false;
			const FSpec S = Of(P, MaxQuality);
			return !bQualityAuto && Quality == S.Overall && Graphics::SnapResolution(Resolution) == S.Resolution && Effects == S.Effects
				&& bHDUserOn == S.bHDTextures;
		}

		bool IsCustom(EPreset P, int Quality, bool bQualityAuto, int Resolution, int Effects, bool bHDUserOn, const FPhone& Phone)
		{
			return !Matches(P, Graphics::HeldLevel(Quality, Phone.Cap), bQualityAuto, Resolution, Graphics::HeldLevel(Effects, Phone.Cap), 30,
				Phone.bTextures ? bHDUserOn : Of(P).bHDTextures, Phone.Cap);
		}

		EHD HDPrompt(EPreset P, bool bAndroid, bool bCapable, bool bOn)
		{
			if (P == None || !Of(P).bHDTextures) return EHD::None;
			if (!bCapable) return bAndroid ? EHD::NotCapable : EHD::Standard;
			if (!bAndroid) return EHD::Included;
			return bOn ? EHD::Ready : EHD::Download;
		}

		bool AutoKeepsHD(EPreset P, bool bAndroid, bool bCapable, bool bOn)
		{
			const EHD K = HDPrompt(P, bAndroid, bCapable, bOn);
			return K == EHD::Ready || K == EHD::Included;
		}

		std::string SizeText(long long Bytes)
		{
			char B[48];
			if (Bytes <= 0) { std::snprintf(B, sizeof(B), "about %d MB", HDApproxMB); return B; }
			const double MB = static_cast<double>(Bytes) / (1024.0 * 1024.0);
			if (MB >= 1000.0) std::snprintf(B, sizeof(B), "%.1f GB", MB / 1024.0);
			else std::snprintf(B, sizeof(B), "%d MB", static_cast<int>(MB + 0.5));
			return B;
		}

		std::string HDPromptTitle(EHD K)
		{
			return K == EHD::NotCapable || K == EHD::Standard ? "Standard textures" : "HD textures";
		}

		std::string HDPromptText(EHD K, long long Bytes)
		{
			switch (K)
			{
			case EHD::Download:
				return "HD textures are a " + SizeText(Bytes) + " download from Google Play. Wi-Fi is best. You can keep playing while it "
					"downloads; the sharper textures appear the next time the game starts.";
			case EHD::Ready: return "HD textures are already on this device.";
			case EHD::Included: return "HD textures are part of the game on this device: nothing to download.";
			// ("the rest is in use" is true wherever this card and the next can come up: a preset the cap holds back cannot be
			// picked without HD textures, and one that can has all of its levels. Tests/LGGraphicsPresetTests.cpp goes through every cap)
			case EHD::NotCapable:
				return "This device keeps the standard textures: HD textures need 6 GB of memory and a faster graphics chip. The rest of the "
					"preset (resolution, shadows, effects) is in use.";
			case EHD::Standard:
				return "This version draws the standard textures on iPhone and iPad. The rest of the preset (resolution, shadows, effects) is in use.";
			default: return "";
			}
		}

		std::vector<std::string> HDPromptRows(EHD K)
		{
			if (K == EHD::Download) return { "Download HD textures", "Not now" };
			if (K == EHD::None) return {};
			return { "OK" };
		}

		bool Feed(FLagWatch& W, double WindowSeconds, double Fps, double Target, int Thermal, EPreset InUse, int ShownTotal)
		{
			W.Clock += WindowSeconds;
			if (W.bPending) return true;
			const bool bSlow = Target > 0.0 && Fps > 0.0 && Fps < Target * SlowShare;
			const bool bHot = Thermal >= 2;
			W.Slow = bSlow ? W.Slow + 1 : 0;
			W.Hot = bHot ? W.Hot + 1 : 0;
			if (W.bShown || ShownTotal >= MaxCards || InUse == None || InUse == Smooth || W.Clock < WarmupSeconds) return false;
			if (W.Slow >= SlowWindows || W.Hot >= HotWindows) W.bPending = true;
			return W.bPending;
		}

		void Shown(FLagWatch& W) { W.bShown = true; W.bPending = false; W.Slow = W.Hot = 0; }

		void MapLoaded(FLagWatch& W) { W.Clock = 0.0; W.Slow = W.Hot = 0; W.bPending = false; }

		EPreset Lower(EPreset P) { return P > Smooth ? static_cast<EPreset>(P - 1) : P == Smooth ? Smooth : None; }

		std::string LagTitle() { return "Running slow?"; }

		std::string LagText(EPreset InUse, bool bHot, const FPhone& Phone)
		{
			const std::string Why = bHot ? "This device is getting warm" : "The game has been running below its frame rate for a while";
			return Why + " on " + Name(ShownAs(InUse, Phone)) + ". " + Name(LowerOn(InUse, Phone)) + " should play smoother. You can change it back any time in "
				"Settings > Graphics.";
		}

		std::vector<std::string> LagRows(EPreset InUse, const FPhone& Phone)
		{
			return { std::string("Switch to ") + Name(LowerOn(InUse, Phone)), std::string("Keep ") + Name(ShownAs(InUse, Phone)) };
		}

		const std::vector<std::string>& Touches()
		{
			static const std::vector<std::string> T = { "sg.ResolutionQuality", "sg.ViewDistanceQuality", "sg.AntiAliasingQuality", "sg.ShadowQuality",
				"sg.GlobalIlluminationQuality", "sg.ReflectionQuality", "sg.PostProcessQuality", "sg.TextureQuality", "sg.EffectsQuality",
				"sg.FoliageQuality", "sg.ShadingQuality", "sg.LandscapeQuality", "r.ScreenPercentage", "t.MaxFPS" };
			return T;
		}
	}
}
