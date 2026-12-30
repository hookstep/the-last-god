// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Settings > Graphics, the player's own graphics rows. Engine-free so Tests
// checks it. Saved in ULGSettingsSave (ResolutionScale, EffectsLevel, FrameRate), applied live by ULGPerfSubsystem
// (ApplyStep, on top of the frame-rate governor's step) and ULGSaveSubsystem::ApplySettings.
//   Resolution      70 / 80 / 90 / 100 % of the device profile's backbuffer (r.ScreenPercentage, multiplied with the
//                   governor's own cut; the profile's r.MobileContentScaleFactor is left alone)
//   Visual effects  Auto (follows Graphics quality) or Low .. Epic (sg.EffectsQuality, less the governor's effects cut)
//   Frame rate      30 always; 60 only where the device profile sets lg.Allow60=1 (Config/DefaultDeviceProfiles.ini:
//                   Android_High / Android_Epic and their children; every other Android tier 0). A saved 60 on a phone
//                   that does not allow it runs at 30 (LGCore::PhoneFrameLimit) and the row shows 30
#pragma once

#include <string>
#include <vector>

namespace LGCore
{
	namespace Graphics
	{
		constexpr int ResolutionSteps[] = { 70, 80, 90, 100 };
		constexpr int ResolutionDefault = 100;
		// a saved value snapped to the nearest step (an old file's missing field reads 100)
		int SnapResolution(int Percent);
		// one step down (Dir < 0) or up, clamped at the ends
		int NextResolution(int Percent, int Dir);
		// the r.ScreenPercentage to set: the governor's cut (100 at rest) times the player's resolution
		float ScreenPercent(int GovernorPercent, int Resolution);
		// a boss fight on a fill-bound tier: that percentage times Scale (lg.BossScreenScale), never under 50
		float BossScreenPercent(float Percent, bool bBossFight, float Scale);
		// the weakest phones draw all of play smaller (lg.PlayScreenScale, 1 = as every other phone), by the same rule. Boss is
		// what BossScreenPercent gave: the smaller of the two counts, the two are never multiplied (a boss fight would fall to 52)
		float PlayScreenPercent(float Percent, float Boss, float Scale);
		// with r.SkyLight.RealTimeReflectionCapture 0 (the weakest phones) the sky light is captured once a look, and sees only
		// what lies beyond USkyLightComponent::SkyDistanceThreshold, 1,500 m by the engine: our dome of sky, 500 to 700 m wide,
		// would be missing and the scene dark. The threshold is the near plane of six flat 90-degree pictures, not a radius: in a
		// picture's corner a dome of radius R is only R / sqrt(3) deep. This is the threshold (cm) at which the whole dome is seen from
		// a sky light Off centre by that much; 0 when there is none (no dome, or the light outside it)
		float SkyCaptureNear(float DomeRadius, float Off);
		// must that one capture be made again? The engine makes it in the frame it is asked for, and a dome is not in the
		// picture until its own shader program is compiled (r.PSOPrecache.ProxyCreationStrategy 1: seconds, on a first start), nor
		// one that has just been brought or shown. bAllDrawn: every dome that should show does; Drawn and Captured: which domes show
		// now and which the light was last taken from (0: none); bOwed: the light was asked for while one was still missing
		bool SkyOnceAgain(bool bAllDrawn, unsigned Drawn, unsigned Captured, bool bOwed);

		// Visual effects: -1 Auto (the Graphics quality level), 0 Low .. 3 Epic
		constexpr int EffectsAuto = -1;
		int NextEffects(int Level, int Dir, int Ceiling = 3); // the sg.EffectsQuality to set: the player's level (or the base quality on Auto) less the governor's effects cut
		int EffectsQuality(int Level, int BaseQuality, int GovernorCut);

		// the level a row shows. Ceiling is the highest the game applies here (lg.QualityCap once a preset was picked, else
		// 3): "Epic" stood in the row on a phone that drew Medium. Auto (-1) stays Auto
		int HeldLevel(int Level, int Ceiling);
		// one step of such a row, from the level shown, between Lowest and the ceiling. At its end the saved level stays as it is
		int NextLevel(int Level, int Dir, int Lowest, int Ceiling);
		// the page's line about it ("" where nothing is held)
		std::string CeilingLine(int Ceiling);

		// the frame rates a phone may pick: { 30 } or { 30, 60 }
		std::vector<int> FrameChoices(bool bAllow60);
		// Frame rate 30 / 60 / 90 / 120, apart from the presets. 30 always; a higher rate only where the device
		// profile allows more than 30 (lg.Allow60: the capable tiers) and the display can show it: one of its refresh rates
		// is that rate or a whole multiple of it (DisplayHz: Display.getSupportedModes on Android; on iOS 60, and 90 and 120
		// on a 120 Hz screen). No refresh rates known reads as a 60 Hz screen
		constexpr int FrameRates[] = { 30, 60, 90, 120 };
		std::vector<int> FrameChoices(bool bAllowHigh, const std::vector<int>& DisplayHz);
		// a player who never picked one gets 60 where the device profile says so (lg.Default60) and its screen shows
		// 60, else 30
		int DefaultFrameRate(bool bDefault60, const std::vector<int>& Choices);
		// the rate to run at: the saved one (the default when never picked; a save from before 1.0.38 that held 60 counts
		// as picked) brought down to the highest choice at or under it
		int EffectiveFrameRate(int Saved, bool bChosen, bool bDefault60, const std::vector<int>& Choices);
		// the row's tap: the next choice up, wrapping to 30
		int NextFrameRate(int Rate, const std::vector<int>& Choices, int Dir = 1);
		std::string FrameRow(int Rate, const std::vector<int>& Choices);
		// the page's line under the rows for a rate over 30 (empty at 30)
		std::string FrameNote(int Rate);
		// the frame limit to run at: the saved choice when this phone allows it, else 30 (PhoneFrameRate's rule)
		float FrameCap(int Saved, bool bAllow60);
		// the row's toggle: 30 <-> 60 where 60 is allowed, 30 stays 30 elsewhere
		int NextFrameRate(int Saved, bool bAllow60);

		// the rows' text (the menu finds a row by its first words; the Adjust handler by the name before "   <")
		std::string ResolutionRow(int Percent);
		std::string EffectsRow(int Level);
		std::string FrameRow(int Saved, bool bAllow60);
	}
}
