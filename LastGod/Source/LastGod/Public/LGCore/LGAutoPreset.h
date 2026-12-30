// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the graphics preset the game chose itself goes down by itself where a phone stays slow (engine-free, so
// Tests/LGAutoPresetTests.cpp checks it; LGAutoPreset.h is the engine's side).
//   - Only a preset the game picked at the first start (LGCore::Preset::QuickStart) and nobody has touched since: the choice
//     file (Saved/GraphicsPreset.txt) then ends in "by=game". Every pick by hand writes that file anew, without the line. A
//     file from an older version has no such line and counts as picked by hand: he keeps the lag card, which asks. One of them is
//     known all the same: the first start's HD on a PowerVR B-Series phone (WasFirstStart).
//   - The measure is the governor's own 4 s windows (LGPerf.cpp), of play alone: a window with a menu, a scene, a loading
//     card, shaders being built, a hot phone or a return from the background in it is not counted. A minute of play, four
//     windows of five under 22.5 frames a second (three quarters of 30, however fast the phone is set to play).
//   - The step is taken behind the next loading card or on the pause page, never in a fight or a scene; one step a start,
//     never up again, never under Smooth, and not where the lower preset draws the same picture (lg.QualityCap).
#pragma once

#include <string>

#include "LGCore/LGGraphicsPreset.h"

namespace LGCore
{
	namespace AutoPreset
	{
		// ---- whose choice it is
		std::string MarkOwn(const std::string& ChoiceFile); // the choice file with the game's own line
		std::string TakeMark(const std::string& ChoiceFile); // and without it, every other line kept
		bool IsOwn(const std::string& ChoiceFile);
		// a step taken that nobody has told him of yet ("say=1"): it is taken on the pause page, and he may leave from there. The line
		// stands in the file until it was said, so the next start says it. Only beside the game's own line: a pick by hand ends both
		std::string MarkSay(const std::string& ChoiceFile);
		std::string TakeSay(const std::string& ChoiceFile);
		bool ToSay(const std::string& ChoiceFile);
		// the rows of Settings > Graphics as they stand now
		struct FRows
		{
			int Quality = 1, Resolution = 100, Effects = 1;
			bool bQualityAuto = false, bAdaptive = true, bFrameRateChosen = false, bHDTextures = false;
		};
		// a row differs from what the preset set, or one it does not set was changed: he has been there
		bool TouchedByHand(Preset::EPreset InUse, const FRows& R, int MaxQuality);
		// (a phone whose saved HD was the first start's pick, not the player's, from the time before the file said whose it was.) It is the first
		// start's only where everything says so; else it stays the player's, and the lag card asks:
		//   - HD on this profile with the memory the first start asked for, in a file without a "cap=" line
		//   - every row as the preset set it, no lag card ever answered
		//   - HD textures off since the very second the choice was written: the first start does both in one go. Who picks HD by hand has to
		//     read a card about the download and tap "Not now", or he has the textures on
		// It is only marked as the game's own (MarkOwn). The picture stays as it is, and goes down only if it stays slow
		struct FOldChoice
		{
			std::string File, Profile;
			int MemoryGB = 0, LagCards = 0;
			bool bNewPlayer = false, bSameSecond = false;
			FRows Rows;
		};
		bool WasFirstStart(const FOldChoice& C, int MaxQuality);

		// ---- where it goes
		bool SamePicture(Preset::EPreset A, Preset::EPreset B, int MaxQuality); // (textures apart: they are no frame rate)
		// the preset below, or None: nothing to do, nothing to say
		Preset::EPreset Next(Preset::EPreset InUse, bool bOwn, int MaxQuality);

		// ---- how slow it runs
		constexpr double SlowFps = 30.0 * Preset::SlowShare; // 22.5
		constexpr int Stretch = 15;                          // the last 15 counted windows, a minute of play
		constexpr int SlowOf = 12;                           // so many of them slow: it is due
		constexpr int EasedAt = 3;                           // and no longer due once so few are left (a walk between two fights is no cure)
		constexpr int BuildPolls = 2;                        // shaders were being built at so many of a window's eight looks: not counted
		constexpr int RestWindows = 3;                       // after the background

		struct FWindow
		{
			double Seconds = 4.0, Fps = 0.0;
			int Thermal = -1;     // -1 unknown
			bool bPlay = true;    // his to play from its first frame to its last
			int Building = 0;     // looks that found shaders being built
		};
		bool Counts(const FWindow& N);

		struct FWatch
		{
			double Clock = 0.0;   // since the map came
			unsigned Past = 0;    // the last Stretch counted windows, a bit each, 1 slow
			int Seen = 0, Rest = 0;
			bool bDue = false, bDone = false;
		};
		int SlowIn(const FWatch& W);
		bool Feed(FWatch& W, const FWindow& N); // true while a step is due
		void MapLoaded(FWatch& W);              // the warm-up again; a step already due stays due (the loading is its moment)
		void Back(FWatch& W);                   // from the background

		// ---- when
		struct FMoment { bool bLoading = false, bPausePage = false, bOtherPage = false, bScene = false, bFight = false; };
		bool MayStep(const FMoment& M);
		bool MaySay(const FMoment& M);          // back in play, with nothing going on
		constexpr double SayAfter = 1.5, SayFor = 5.0;
		std::string Line(Preset::EPreset To);
	}
}
