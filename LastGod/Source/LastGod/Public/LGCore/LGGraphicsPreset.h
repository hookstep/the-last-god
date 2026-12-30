// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the Graphics presets (Smooth / Balanced / HD / Ultra), engine-free so Tests checks them. Each preset sets the rows of
// Settings > Graphics at once (LGCore/LGGraphics.h): the overall quality (which also sets the shadows), the share of
// the device profile's backbuffer, the visual effects (FX density), the frame cap (60 only where the profile sets
// lg.Allow60) and the HD texture pack (Android: the on-demand Play pack "lgtier", LGCore/LGTier.h; iOS: the HD cook
// inside the app).
//   - Nothing is picked for the player: the first-launch page has no preselected row and no "recommended" mark, and a
//     choice is required (Back does nothing there).
//   - The choice lives in Saved/GraphicsPreset.txt, outside Saved/SaveGames (the only folder Android Auto Backup takes,
//     Build/Android/res/xml/lg_backup_rules.xml) and excluded from iOS backups: an uninstall and reinstall asks again,
//     an update from 1.0.34 (no file yet) asks once.
//   - A preset never touches the RHI or the PSO cvars of the device profiles (the Mali-G51/G52 OpenGL ES rule and the
//     low-end PSO limits stay whatever the profile says): it sets scalability groups, r.ScreenPercentage and the frame cap.
//   - The lag card: when frames sag for long or the phone heats while a preset above Smooth is in use, a card offers the
//     next preset down. Never silent (the player answers it), at most once a session and three times in all.
//   - Under the profile's cap several presets give the same picture. Only those that differ here can be picked, found by comparing what Of gives, not
//     by a list of phones; the others stand there grey, "Needs a faster phone". A saved HD or Ultra is shown as the preset it
//     looks like, and stays saved: a version that lifts the cap gives it to him (Regrant).
#pragma once

#include <string>
#include <vector>

namespace LGCore
{
	namespace Preset
	{
		enum EPreset { None = -1, Smooth = 0, Balanced = 1, HD = 2, Ultra = 3 };
		constexpr int Count = 4;

		struct FSpec
		{
			int Overall = 1;          // scalability 0 Low .. 3 Epic (Settings->Quality); the shadows follow it (ApplyStep)
			int Resolution = 100;     // % of the device profile's backbuffer (a Graphics::ResolutionSteps value)
			bool bHDTextures = false; // the HD texture pack
			int Shadows = 1;          // sg.ShadowQuality (= Overall: kept apart so a test pins the mapping)
			int Effects = 1;          // sg.EffectsQuality, the FX density (Settings->EffectsLevel)
			int Fps = 30;
		};
		FSpec Of(EPreset P);
		// (a 10.95" tablet, a Mali-G57 MC2 at 2560x1600: HD 22 fps and Ultra 12 fps in a fight): a device profile
		// can cap the presets' quality and effects (lg.QualityCap, 1 on the low-end profiles), so HD and Ultra there keep
		// their full resolution and HD textures but not the Epic shadows and effects the GPU cannot carry
		FSpec Of(EPreset P, int MaxQuality);
		const char* Name(EPreset P); // "Smooth" .. "Ultra", "" for None

		// what holds the presets on this phone: the profile's lg.QualityCap, and whether it can draw the HD textures at
		// all (LGPacks::HDCapable). The default is a phone that nothing holds
		struct FPhone { int Cap = 3; bool bTextures = true; };
		// what a preset really gives there: Of(P, Cap), with HD textures only where the phone can draw them
		FSpec On(EPreset P, const FPhone& Phone);
		bool SamePicture(const FSpec& A, const FSpec& B); // (the frame rate is no part of a preset)
		// whether it can be picked: it gives a picture that no preset below it gives
		bool Offered(EPreset P, const FPhone& Phone);
		// the preset a saved one is shown as: the lowest with exactly its picture, so nothing changes for the player
		EPreset ShownAs(EPreset P, const FPhone& Phone);
		// the next one down that is lighter (the lag card says "should play smoother": "Balanced" after a held HD would change
		// nothing, and on a tablet held to Medium with HD textures only the textures, which are no frame rate)
		EPreset LowerOn(EPreset P, const FPhone& Phone);
		// what a pick of a row saves: None for a grey row; the player's own saved wish when the row is the one it is shown as (HD
		// under a cap is shown as Balanced: a tap on Balanced changes nothing and does not lose HD); else the row's preset
		EPreset PickOf(EPreset Row, EPreset Saved, const FPhone& Phone);
		constexpr const char* HeldText = "Needs a faster device";
		// a row of either page that cannot be picked here
		bool RowHeld(const std::string& Row, const FPhone& Phone);
		// a step with keys or a pad over the rows, past the grey ones, round and round
		int StepRow(const std::vector<std::string>& Rows, int Index, int Dir, const FPhone& Phone);

		std::string Blurb(EPreset P, const FPhone& Phone = FPhone());
		EPreset Clamp(int V);        // an int from a save: None outside 0..3

		// Saved/GraphicsPreset.txt
		// (Cap is the one it was picked under, a line of its own; versions before it read past that line)
		std::string FileText(EPreset P, int Cap = -1);
		EPreset ParseFile(const std::string& Text); // None for an empty, unknown or damaged file
		// a file that is there but says nothing (a write cut short: before it was rewritten in place): the copy in the settings
		// slot then says what he had. No file at all is a new install or a reinstall, whose slot a backup may have brought: it asks
		EPreset FromDisk(EPreset InFile, bool bFileThere, int SlotCopy);
		int ParseCap(const std::string& Text);      // -1: not written (a file from an older version)
		std::string WithCap(const std::string& Text, int Cap); // the same file with that cap; its other lines stay as they are
		// at the start of the game: the choice was made under WasCap (-1 not known), this version's cap is Cap. Stamp: write the
		// cap beside a held choice whose rows nobody moved. Raise: the cap was lifted and the rows still stand as the preset set
		// them, so he gets now what he picked then. Rows moved by hand are his own and stay
		enum class ERegrant { Nothing, Stamp, Raise };
		ERegrant Regrant(EPreset P, int WasCap, int Cap, int Quality, bool bQualityAuto, int Resolution, int Effects);

		// the first-launch page: shown while no choice is saved (never to the bots: they play on the profile's defaults)
		bool ShowSetup(EPreset Saved, bool bAutomatedRun);
		std::string SetupTitle();
		std::string SetupBody();
		// the page marks the preset this device should start on, and says so;
		// the player still taps to confirm or picks another. From the device profile's name (its tier) and the memory:
		// the low-end profiles Smooth; a good Android GPU HD with 8 GB+, else Balanced; an iPhone Balanced
		EPreset Recommend(const std::string& DeviceProfile, int MemoryGB, bool bIOS);
		// (the first fight inside the first minute): the very first launch of an install goes straight into a new
		// game. Nothing is asked: the graphics preset is the one Recommend marks (AutoPick), the fight is Warrior (the mode
		// the New Game card recommends), and both stay changeable in Settings. Only when this install has no saved preset,
		// no save and was never asked how to fight: a player who has any of them sees exactly what he saw before
		bool QuickStart(EPreset Saved, bool bHasSave, bool bDifficultyAsked, bool bAutomatedRun);
		// the preset the quick start applies (Balanced when Recommend has no answer)
		EPreset AutoPick(EPreset Recommended);
		// whether the quick start may turn the preset's HD textures on: never when that would start a download nobody
		// agreed to (the HD prompt's "Not now": the rest of the preset with the standard textures)
		bool AutoKeepsHD(EPreset P, bool bAndroid, bool bCapable, bool bOn);
		std::string SetupBody(EPreset Recommended);
		std::vector<std::string> SetupRows(const FPhone& Phone = FPhone()); // one row per preset, "Smooth  ·  steady frames, lightest look"
		EPreset FromRow(const std::string& Row); // the preset a row names by its first word, None for any other row

		// Settings > Graphics: the preset rows above the fine rows; the one in use says so, "Custom" when a fine row moved
		// (InUse is the saved one; the texts say what it is shown as)
		std::string PageRow(EPreset P, EPreset InUse, bool bCustom, const FPhone& Phone = FPhone());
		std::string PageLine(EPreset InUse, bool bCustom, const FPhone& Phone = FPhone());
		bool Matches(EPreset P, int Quality, bool bQualityAuto, int Resolution, int Effects, int FrameRate, bool bHDUserOn, int MaxQuality = 3);
		// the page's "Custom": a row gives another picture than the preset does. A level above the cap is held to it when it is
		// applied, and an HD switch this phone has no use for moves nothing
		bool IsCustom(EPreset P, int Quality, bool bQualityAuto, int Resolution, int Effects, bool bHDUserOn, const FPhone& Phone);

		// the HD prompt after HD or Ultra is picked
		// 1.0.40: Standard is iOS without the HD tier (lg.IOSTierHD 0, every iPhone in this version): the old NotCapable text
		// told an 8 GB iPhone 16 it lacked the memory and the graphics chip
		enum class EHD { None, Download, Ready, NotCapable, Included, Standard };
		// bAndroid: the pack comes from Play; bCapable: LGPacks::HDCapable (6 GB+ and a High/Epic profile); bOn: mounted
		EHD HDPrompt(EPreset P, bool bAndroid, bool bCapable, bool bOn);
		constexpr int HDApproxMB = 870; // the r45 lgtier pack, 855 MB in the bundle: shown until Play says the real size
		std::string SizeText(long long Bytes); // "870 MB", "1.2 GB"; Bytes <= 0: the approximate size
		std::string HDPromptTitle(EHD K);
		std::string HDPromptText(EHD K, long long Bytes);
		std::vector<std::string> HDPromptRows(EHD K);

		// the lag card
		constexpr int MaxCards = 3;               // in all (Settings->LagCardsShown)
		constexpr double WarmupSeconds = 45.0;    // after a map loads (shaders compile, the governor settles)
		constexpr int SlowWindows = 6;            // 4 s windows in a row under SlowShare of the target (24 s)
		constexpr double SlowShare = 0.75;
		constexpr int HotWindows = 3;             // thermal moderate (2) or worse, windows in a row
		struct FLagWatch { int Slow = 0; int Hot = 0; bool bShown = false; double Clock = 0.0; bool bPending = false; };
		// one 4 s window: Fps measured, Target the cap, Thermal as the governor reads it (-1 unknown). True when the card
		// should show (bPending is kept until the game finds a calm moment and calls Shown)
		bool Feed(FLagWatch& W, double WindowSeconds, double Fps, double Target, int Thermal, EPreset InUse, int ShownTotal);
		void Shown(FLagWatch& W);
		void MapLoaded(FLagWatch& W);
		EPreset Lower(EPreset P);
		std::string LagTitle();
		std::string LagText(EPreset InUse, bool bHot, const FPhone& Phone = FPhone());
		std::vector<std::string> LagRows(EPreset InUse, const FPhone& Phone = FPhone()); // { "Switch to Balanced", "Keep HD" }

		// what a preset may set, for the guard test: scalability groups, the screen percentage and the frame cap only
		const std::vector<std::string>& Touches();
	}
}
