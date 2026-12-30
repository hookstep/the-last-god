// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the Graphics presets (LGCore/LGGraphicsPreset.h): the mapping, the saved choice outside the backups, the
// first-launch page (nothing preselected, no "recommended"), the HD prompt, the lag card's caps, and guards that a preset
// never touches the RHI / PSO cvars the Mali-G51/G52 OpenGL ES rule depends on.
//   clang++ -std=c++17 ... LGGraphicsPresetTests.cpp LGCore/*.cpp && ./graphics-preset-tests <ue5>
#include "LGCore/LGGraphics.h"
#include "LGCore/LGGraphicsPreset.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace
{
	int Checks = 0, Failures = 0;
	void Check(bool bOk, const std::string& What) { ++Checks; if (!bOk) { ++Failures; std::printf("  FAIL [graphics presets] %s\n", What.c_str()); } }
	std::string Read(const std::string& P) { std::ifstream F(P); std::stringstream S; S << F.rdbuf(); return S.str(); }
	std::string Lower(std::string S) { for (char& C : S) C = static_cast<char>(std::tolower(static_cast<unsigned char>(C))); return S; }
	// the body of a C++ function in a source file, from its signature to the first closing brace at column 0
	std::string Body(const std::string& Src, const std::string& Sig)
	{
		const size_t A = Src.find(Sig);
		if (A == std::string::npos) return "";
		const size_t B = Src.find("\n}\n", A);
		return Src.substr(A, B == std::string::npos ? std::string::npos : B - A);
	}
}

int main(int Argc, char** Argv)
{
	namespace P = LGCore::Preset;
	const std::string Ue5 = Argc > 1 ? Argv[1] : ".";
	const std::string Src = Ue5 + "/LastGod/Source/LastGod/";

	// ---- the mapping
	for (int I = 0; I < P::Count; ++I)
	{
		const P::FSpec S = P::Of(static_cast<P::EPreset>(I));
		const std::string N = P::Name(static_cast<P::EPreset>(I));
		Check(S.Shadows == S.Overall, N + ": shadows follow the overall level");
		Check(S.Overall >= 0 && S.Overall <= 3 && S.Effects >= 0 && S.Effects <= 3, N + ": levels in 0..3");
		Check(LGCore::Graphics::SnapResolution(S.Resolution) == S.Resolution, N + ": resolution is one of Settings' steps");
		Check(S.Fps == 30, N + ": no preset asks for a frame rate (1.0.38: Frame rate stands apart)");
		if (I > 0)
		{
			const P::FSpec L = P::Of(static_cast<P::EPreset>(I - 1));
			Check(S.Overall > L.Overall, N + ": a higher quality than the preset below");
			Check(S.Resolution >= L.Resolution && S.Effects >= L.Effects && S.Fps >= L.Fps && (S.bHDTextures || !L.bHDTextures), N + ": nothing lower than the preset below");
		}
	}
	Check(!P::Of(P::Smooth).bHDTextures && !P::Of(P::Balanced).bHDTextures, "Smooth and Balanced keep the standard textures");
	Check(P::Of(P::HD).bHDTextures && P::Of(P::Ultra).bHDTextures, "HD and Ultra take the HD textures");
	Check(P::Of(P::Smooth).Resolution < 100 && P::Of(P::HD).Resolution == 100, "Smooth renders fewer pixels, HD the full backbuffer");
	Check(P::Matches(P::Ultra, 3, false, 100, 3, 30, true) == P::Matches(P::Ultra, 3, false, 100, 3, 120, true), "1.0.38: a preset still reads as in use whatever the frame rate");
	Check(std::string(P::Name(P::None)).empty() && P::Clamp(-1) == P::None && P::Clamp(4) == P::None && P::Clamp(2) == P::HD, "None and Clamp");

	// ---- the saved choice
	for (int I = 0; I < P::Count; ++I)
		Check(P::ParseFile(P::FileText(static_cast<P::EPreset>(I))) == I, std::string("the file round-trips ") + P::Name(static_cast<P::EPreset>(I)));
	Check(P::ParseFile("") == P::None, "an empty file is no choice");
	Check(P::ParseFile("preset=Medium\n") == P::None, "an unknown preset is no choice");
	Check(P::ParseFile("\xff\xfe garbage") == P::None, "a damaged file is no choice");
	Check(P::ParseFile("version=1\r\npreset=Ultra\r\n") == P::Ultra, "CRLF and any line order");
	Check(P::ParseFile("preset=HD") == P::HD, "no final newline");
	Check(P::FileText(P::None).empty(), "None writes nothing");

	// ---- the first-launch page
	Check(P::ShowSetup(P::None, false), "no choice saved: the page shows (first launch, update from 1.0.34, reinstall)");
	Check(!P::ShowSetup(P::None, true), "the bots never see it");
	Check(!P::ShowSetup(P::Balanced, false), "a saved choice: never again");
	{
		const std::vector<std::string> R = P::SetupRows();
		Check(R.size() == 4, "four rows");
		for (size_t I = 0; I < R.size(); ++I)
		{
			Check(P::FromRow(R[I]) == static_cast<int>(I), "row " + std::to_string(I) + " names its preset");
			Check(Lower(R[I]).find("recommend") == std::string::npos && Lower(R[I]).find("best for") == std::string::npos, "no recommended mark: " + R[I]);
			Check(R[I].find("(in use)") == std::string::npos, "nothing marked as chosen on the first page: " + R[I]);
			Check(R[I].size() < 64, "the row fits a phone column: " + R[I]);
		}
		Check(Lower(P::SetupBody()).find("recommend") == std::string::npos, "the page's text recommends nothing");
		// the device's own preset is marked and named
		Check(P::Recommend("Android_LowEnd_HD_Vulkan", 8, false) == P::Smooth && P::Recommend("Android_LowEnd_Vulkan", 4, false) == P::Smooth, "a low-end profile starts on Smooth");
		Check(P::Recommend("Android_Good_Vulkan", 8, false) == P::HD && P::Recommend("Android_Good_Vulkan", 6, false) == P::Balanced, "a good GPU: HD with 8 GB, else Balanced");
		Check(P::Recommend("Android_Adreno7xx_Vulkan", 12, false) == P::HD && P::Recommend("Android_Mali_G710_Vulkan", 6, false) == P::Balanced, "other Android profiles");
		Check(P::Recommend("Android_Good_Vulkan", 3, false) == P::Smooth, "under 4 GB: Smooth");
		Check(P::Recommend("iPhone16", 8, true) == P::Balanced && P::Recommend("iPhone14", 6, true) == P::Balanced, "an iPhone: Balanced (thermal headroom)");
		for (int I = 0; I < 4; ++I) Check(P::SetupBody(static_cast<P::EPreset>(I)).find(P::Name(static_cast<P::EPreset>(I))) != std::string::npos && P::SetupBody(static_cast<P::EPreset>(I)).size() < 70, std::string("the page names the marked preset, on one short line: ") + P::Name(static_cast<P::EPreset>(I)));
		Check(Read(Ue5 + "/LastGod/Source/LastGod/Private/LGSave.cpp").find("Mode->WarmFoeBodiesUnderGate()") != std::string::npos, "a preset applied warms the foes' bodies again at its own settings");
		Check(P::SetupBody().find("Settings > Graphics") == std::string::npos && Read(Ue5 + "/LastGod/Source/LastGod/Private/LGMenu.cpp").find("you can change it later in Settings > Graphics") != std::string::npos, "where to change it later is said once, in the footer (1.0.42: the small body's copy read as garbled at 2560x1600)");
	}
	Check(P::FromRow("HD textures   < On >") == P::None, "the HD textures row is not the HD preset");
	Check(P::FromRow("Graphics quality   < High >") == P::None && P::FromRow("Graphics") == P::None && P::FromRow("") == P::None, "other rows name no preset");
	Check(P::FromRow("Ultra") == P::Ultra, "a bare name");
	Check(P::FromRow(P::PageRow(P::HD, P::HD, false)) == P::HD, "the Graphics page's row with (in use)");

	// ---- Settings > Graphics
	Check(P::PageRow(P::HD, P::HD, false).find("(in use)") != std::string::npos, "the preset in use says so");
	Check(P::PageRow(P::HD, P::HD, true).find("(in use)") == std::string::npos, "Custom: no preset row says in use");
	Check(P::PageRow(P::Smooth, P::HD, false).find("(in use)") == std::string::npos, "only the one in use");
	Check(P::PageLine(P::Balanced, true).find("Custom") != std::string::npos, "the Custom line");
	// (the gamer pass: a blurb ran into the next column of the Graphics page): the rows are short
	for (int I = 0; I < P::Count; ++I)
		Check(P::PageRow(static_cast<P::EPreset>(I), static_cast<P::EPreset>(I), false).size() <= 20, std::string("a short row on the Graphics page: ") + P::PageRow(static_cast<P::EPreset>(I), static_cast<P::EPreset>(I), false));
	Check(P::PageLine(P::HD, false).find(P::Blurb(P::HD)) != std::string::npos, "the page's line says what the preset in use does");
	for (int I = 0; I < P::Count; ++I)
	{
		const P::FSpec S = P::Of(static_cast<P::EPreset>(I));
		Check(P::Matches(static_cast<P::EPreset>(I), S.Overall, false, S.Resolution, S.Effects, S.Fps, S.bHDTextures), std::string(P::Name(static_cast<P::EPreset>(I))) + " matches its own values");
		Check(!P::Matches(static_cast<P::EPreset>(I), S.Overall, false, S.Resolution == 70 ? 80 : 70, S.Effects, S.Fps, S.bHDTextures), "a moved resolution row is Custom");
		Check(!P::Matches(static_cast<P::EPreset>(I), S.Overall, true, S.Resolution, S.Effects, S.Fps, S.bHDTextures), "Auto quality is Custom");
		Check(!P::Matches(static_cast<P::EPreset>(I), S.Overall, false, S.Resolution, S.Effects, S.Fps, !S.bHDTextures), "the HD row turned the other way is Custom");
	}
	Check(!P::Matches(P::None, 1, false, 90, 1, 30, false), "no preset matches nothing");

	// ---- the HD prompt
	using EHD = P::EHD;
	Check(P::HDPrompt(P::Smooth, true, true, false) == EHD::None && P::HDPrompt(P::Balanced, true, true, true) == EHD::None, "no prompt for Smooth / Balanced");
	Check(P::HDPrompt(P::HD, true, true, false) == EHD::Download && P::HDPrompt(P::Ultra, true, true, false) == EHD::Download, "HD and Ultra on a capable Android phone: the download prompt");
	Check(P::HDPrompt(P::HD, true, true, true) == EHD::Ready, "already mounted: nothing to download");
	Check(P::HDPrompt(P::Ultra, true, false, false) == EHD::NotCapable, "an Android phone below the HD floor is told so");
	// an iPhone without the HD tier is not told it lacks memory or a graphics chip (an 8 GB iPhone 16 was)
	Check(P::HDPrompt(P::Ultra, false, false, false) == EHD::Standard && P::HDPrompt(P::HD, false, false, false) == EHD::Standard, "iOS without the HD tier: the Standard card");
	Check(P::HDPromptText(EHD::Standard, 0).find("memory") == std::string::npos && P::HDPromptText(EHD::Standard, 0).find("graphics chip") == std::string::npos && P::HDPromptTitle(EHD::Standard) == "Standard textures", "the Standard card blames no part of the phone");
	Check(P::HDPromptRows(EHD::Standard).size() == 1, "the Standard card: OK only");
	Check(P::HDPrompt(P::HD, false, true, false) == EHD::Included, "iOS: inside the app");
	Check(P::HDPromptText(EHD::Download, 0).find("about 870 MB") != std::string::npos, "the size before Play answers");
	Check(P::HDPromptText(EHD::Download, 912LL * 1024 * 1024).find("912 MB") != std::string::npos, "Play's own size");
	Check(P::SizeText(1288LL * 1024 * 1024) == "1.3 GB", "over a thousand MB in GB");
	Check(P::HDPromptRows(EHD::Download).size() == 2 && P::HDPromptRows(EHD::Download)[0].find("Download") == 0, "Download / Not now");
	Check(P::HDPromptRows(EHD::NotCapable).size() == 1 && P::HDPromptRows(EHD::None).empty(), "OK only, or nothing");
	Check(P::HDPromptText(EHD::Download, 0).find("next time the game starts") != std::string::npos, "says when the textures appear");

	// ---- the lag card
	{
		P::FLagWatch W;
		int Shows = 0;
		for (int I = 0; I < 10; ++I) Shows += P::Feed(W, 4.0, 15.0, 30.0, 0, P::HD, 0) ? 1 : 0; // 40 s: inside the warm-up
		Check(Shows == 0, "no card in the first 45 s of a map");
		P::MapLoaded(W);
		W.Clock = 60.0;
		bool bOn = false;
		for (int I = 0; I < P::SlowWindows - 1; ++I) bOn = P::Feed(W, 4.0, 18.0, 30.0, 0, P::HD, 0) || bOn;
		Check(!bOn, "five slow windows are not enough");
		Check(P::Feed(W, 4.0, 18.0, 30.0, 0, P::HD, 0), "six slow windows in a row (24 s) ask for the card");
		Check(P::Feed(W, 4.0, 30.0, 30.0, 0, P::HD, 0), "the card waits (pending) for a calm moment");
		P::Shown(W);
		bool bAgain = false;
		for (int I = 0; I < 30; ++I) bAgain = P::Feed(W, 4.0, 10.0, 30.0, 3, P::HD, 1) || bAgain;
		Check(!bAgain, "once a session");
	}
	{
		P::FLagWatch W; W.Clock = 100.0;
		bool bOn = false;
		for (int I = 0; I < 5; ++I) { bOn = P::Feed(W, 4.0, 18.0, 30.0, 0, P::Ultra, 0) || bOn; bOn = P::Feed(W, 4.0, 29.0, 30.0, 0, P::Ultra, 0) || bOn; }
		Check(!bOn, "a good window breaks the streak");
		Check(!P::Feed(W, 4.0, 30.0, 30.0, 2, P::Ultra, 0) && !P::Feed(W, 4.0, 30.0, 30.0, 2, P::Ultra, 0) && P::Feed(W, 4.0, 30.0, 30.0, 2, P::Ultra, 0), "three warm windows ask for it");
	}
	{
		P::FLagWatch W; W.Clock = 100.0;
		bool bOn = false;
		for (int I = 0; I < 20; ++I) bOn = P::Feed(W, 4.0, 10.0, 30.0, 3, P::Smooth, 0) || bOn;
		Check(!bOn, "Smooth has nothing lower: no card");
		P::FLagWatch W2; W2.Clock = 100.0; bOn = false;
		for (int I = 0; I < 20; ++I) bOn = P::Feed(W2, 4.0, 10.0, 30.0, 3, P::HD, P::MaxCards) || bOn;
		Check(!bOn, "three cards in all, never a fourth");
		P::FLagWatch W3; W3.Clock = 100.0; bOn = false;
		for (int I = 0; I < 20; ++I) bOn = P::Feed(W3, 4.0, 10.0, 30.0, 3, P::None, 0) || bOn;
		Check(!bOn, "no preset chosen: no card");
		P::FLagWatch W4; W4.Clock = 100.0; bOn = false;
		for (int I = 0; I < 20; ++I) bOn = P::Feed(W4, 4.0, 27.0, 30.0, 1, P::HD, 0) || bOn;
		Check(!bOn, "a little under the target and a light thermal state: no card");
	}
	Check(P::Lower(P::Ultra) == P::HD && P::Lower(P::Balanced) == P::Smooth && P::Lower(P::Smooth) == P::Smooth && P::Lower(P::None) == P::None, "Lower");
	Check(P::LagRows(P::HD)[0] == "Switch to Balanced" && P::LagRows(P::HD)[1] == "Keep HD", "the card's two answers");
	Check(P::LagText(P::Ultra, true).find("warm") != std::string::npos && P::LagText(P::Ultra, false).find("frame rate") != std::string::npos, "the card says why");

	// ---- guards: a preset leaves the RHI and PSO choices to the device profiles
	for (const std::string& C : P::Touches())
		Check(C.rfind("sg.", 0) == 0 || C == "r.ScreenPercentage" || C == "t.MaxFPS", "a preset sets only scalability, the screen percentage and the cap: " + C);
	{
		const std::string Save = Read(Src + "Private/LGSave.cpp");
		const std::string Apply = Body(Save, "void ULGSaveSubsystem::ApplyPreset(");
		Check(!Apply.empty(), "ULGSaveSubsystem::ApplyPreset is in LGSave.cpp");
		for (const char* Bad : { "DisableVulkan", "r.Vulkan", "r.OpenGL", "r.Android", "ShaderPipelineCache", "PSO", "RHI" })
			Check(Apply.find(Bad) == std::string::npos, std::string("ApplyPreset never touches ") + Bad);
		Check(Save.find("ProjectSavedDir() / TEXT(\"GraphicsPreset.txt\")") != std::string::npos, "the choice is Saved/GraphicsPreset.txt");
		Check(Save.find("SaveGames/GraphicsPreset") == std::string::npos, "never under Saved/SaveGames (Auto Backup's folder)");
		const std::string Perf = Read(Src + "Private/LGPerf.cpp");
		Check(Perf.find("LGCore::Preset::Feed") != std::string::npos, "the governor's window feeds the lag card");
		const std::string Rules = Read(Ue5 + "/LastGod/Build/Android/res/xml/lg_backup_rules.xml") + Read(Ue5 + "/LastGod/Build/Android/res/xml/lg_data_extraction_rules.xml");
		if (!Rules.empty())
		{
			Check(Rules.find("GraphicsPreset") == std::string::npos, "the backup rules do not name the preset file");
			size_t At = 0; int Includes = 0, SaveGames = 0;
			while ((At = Rules.find("<include", At)) != std::string::npos) { ++Includes; const size_t E = Rules.find("/>", At); if (Rules.substr(At, E - At).find("Saved/SaveGames/") != std::string::npos) ++SaveGames; At = E; }
			Check(Includes > 0 && Includes == SaveGames, "Auto Backup includes Saved/SaveGames only, so Saved/GraphicsPreset.txt is never restored");
		}
		const std::string Profiles = Read(Ue5 + "/LastGod/Config/DefaultDeviceProfiles.ini");
		const size_t G5x = Profiles.find("[Android_LowEnd_MaliG5x DeviceProfile]");
		Check(G5x != std::string::npos && Profiles.find("r.Android.DisableVulkanSupport=1", G5x) < Profiles.find("[", G5x + 5), "Mali-G51/G52 (Android 12 and older) keep OpenGL ES in their profile");
		Check(Profiles.find("lg.Preset") == std::string::npos, "no device profile picks a preset for the player");
		const std::string Apple = Read(Src + "Private/IOS/LGApple.mm");
		Check(Apple.find("NSURLIsExcludedFromBackupKey") != std::string::npos, "iOS: the choice is excluded from backups");
		const std::string Menu = Read(Src + "Private/LGMenu.cpp");
		Check(Menu.find("ELGMenuPage::GraphicsSetup") != std::string::npos && Menu.find("ELGMenuPage::HDPrompt") != std::string::npos && Menu.find("ELGMenuPage::LagCard") != std::string::npos, "the menu has the setup page, the HD prompt and the lag card");
		// (an iPhone 16): the page centred like YOU FELL, its note kept, and laid out again as iOS says the island's size
		Check(Menu.find("Page == ELGMenuPage::Fallen || Page == ELGMenuPage::FallenCheckpoints || Page == ELGMenuPage::GraphicsSetup;") != std::string::npos && Menu.find("if (CentredPage()) { ShowDeathLayout(R, L); return; }") != std::string::npos, "the first-launch Graphics page is one of the centred pages");
		Check(Menu.find("BodyText->SetText(FText::FromString(CentredNote()));") != std::string::npos, "and shows its note under the rows");
		Check(Menu.find("if (Sz.X > 100.f && (!bSafe ||") != std::string::npos, "new insets lay the open page out again");
	}

	// the device cap (lg.QualityCap, 1 on the low-end profiles): HD and Ultra keep resolution and HD textures,
	// their quality, shadows and effects held to Medium; Smooth is untouched; a save at a capped level still matches its preset
	{
		namespace Pr = LGCore::Preset;
		for (Pr::EPreset P : { Pr::Smooth, Pr::Balanced, Pr::HD, Pr::Ultra })
		{
			const Pr::FSpec Full = Pr::Of(P), Cap = Pr::Of(P, 1);
			const std::string N = Pr::Name(P);
			Check(Cap.Overall <= 1 && Cap.Effects <= 1 && Cap.Shadows == Cap.Overall, N + ": capped at Medium on a low-end profile");
			// (except Balanced, which draws the full resolution under the cap: no upscale pass for 10% fewer pixels)
			Check(Cap.Resolution == (P == Pr::Balanced ? 100 : Full.Resolution) && Cap.bHDTextures == Full.bHDTextures && Cap.Fps == Full.Fps, N + ": the cap keeps resolution, HD textures and the frame cap");
			Check(Pr::Of(P, 3).Overall == Full.Overall && Pr::Of(P, 3).Effects == Full.Effects, N + ": no cap at 3");
			Check(Pr::Matches(P, Cap.Overall, false, Cap.Resolution, Cap.Effects, Cap.Fps, Cap.bHDTextures, 1), N + ": a capped save still reads as the preset (not Custom)");
		}
		Check(Pr::Of(Pr::Smooth, 1).Overall == 0 && Pr::Of(Pr::Smooth, 1).Resolution == 70, "Smooth on a low-end profile: Low at 70%");
		Check(Pr::Of(Pr::Balanced, 1).Resolution == 100 && Pr::Of(Pr::Balanced, 3).Resolution == 90 && !Pr::Of(Pr::Balanced, 1).bHDTextures, "Balanced: full resolution under the cap, 90% elsewhere, never the HD pack");
		const std::string As = Read(Ue5 + "/LastGod/Config/Android/AndroidScalability.ini");
		const size_t Pp1 = As.find("[PostProcessQuality@1]");
		Check(Pp1 != std::string::npos && As.find("r.Upscale.Quality=1", Pp1) < As.find("\n[", Pp1 + 5), "Android Medium post-processing: the plain bilinear upscale");
		const std::string Dp = Read(Ue5 + "/LastGod/Config/DefaultDeviceProfiles.ini");
		const size_t At = Dp.find("[Android_LowEnd DeviceProfile]");
		Check(At != std::string::npos && Dp.find("+CVars=lg.QualityCap=1", At) < Dp.find("\n[", At + 5), "Android_LowEnd (and its children) cap the presets at Medium");
	}
	// the first launch of an install starts the game at once (no Graphics page, no title, no difficulty card);
	// anyone with a preset, a save or a difficulty already chosen sees what he saw before
	{
		namespace Pr = LGCore::Preset;
		Check(Pr::QuickStart(Pr::None, false, false, false), "quick start: no preset, no save, never asked");
		Check(!Pr::QuickStart(Pr::Balanced, false, false, false) && !Pr::QuickStart(Pr::Smooth, false, false, false), "quick start: never once a preset is saved (so it happens once)");
		Check(!Pr::QuickStart(Pr::None, true, false, false), "quick start: never over a save (an update, a restored backup: the Graphics page as before)");
		Check(!Pr::QuickStart(Pr::None, false, true, false), "quick start: never for a player who already chose how to fight");
		Check(!Pr::QuickStart(Pr::None, false, false, true), "quick start: never in an automated run");
		for (int Saved = Pr::None; Saved < Pr::Count; ++Saved)
			for (int M = 0; M < 8; ++M)
				if (Pr::QuickStart(static_cast<Pr::EPreset>(Saved), M & 1, M & 2, M & 4))
					Check(Pr::ShowSetup(static_cast<Pr::EPreset>(Saved), M & 4), "quick start only ever replaces the first-launch Graphics page");
		Check(Pr::AutoPick(Pr::None) == Pr::Balanced && Pr::AutoPick(Pr::Smooth) == Pr::Smooth && Pr::AutoPick(Pr::HD) == Pr::HD, "the auto pick is the recommended preset, Balanced without one");
		Check(Pr::AutoPick(Pr::Recommend("Android_LowEnd", 3, false)) == Pr::Smooth && Pr::AutoPick(Pr::Recommend("Android_Adreno7xx", 12, false)) == Pr::HD && Pr::AutoPick(Pr::Recommend("", 6, true)) == Pr::Balanced, "the auto pick follows the device tier");
		// HD textures: kept only when they are already there; a download is never started unasked
		Check(!Pr::AutoKeepsHD(Pr::HD, true, true, false), "auto HD on Android without the pack: standard textures, no download");
		Check(Pr::AutoKeepsHD(Pr::HD, true, true, true) && Pr::AutoKeepsHD(Pr::HD, false, true, false), "auto HD stays on when the pack is on the phone or part of the game");
		Check(!Pr::AutoKeepsHD(Pr::HD, true, false, false) && !Pr::AutoKeepsHD(Pr::Balanced, true, true, true) && !Pr::AutoKeepsHD(Pr::Smooth, true, true, true), "no HD on a phone that cannot hold it or a preset without it");
		const std::string Menu = Read(Src + "Private/LGMenu.cpp");
		const std::string Open = Body(Menu, "void ULGMenuWidget::Open(ELGMenuPage NewPage)");
		const std::string Quick = Body(Menu, "bool ULGMenuWidget::QuickStartFirstLaunch(UWorld* World)");
		const size_t Q = Open.find("QuickStartFirstLaunch(GetWorld())"), G = Open.find("ShowGraphicsSetup()");
		Check(Q != std::string::npos && G != std::string::npos && Q < G, "the title menu tries the quick start before the Graphics page, and still has the page");
		Check(Quick.find("if (!QuickStartNow(S)) return false;") != std::string::npos, "the quick start is taken only when the rule says so");
		Check(Quick.find("S->ApplyPreset(Auto, World)") != std::string::npos && Quick.find("S->SetDifficulty(LGCore::Difficulty::Recommended)") != std::string::npos, "the quick start saves the preset and Warrior (so it never runs twice)");
		Check(Quick.find("S->NewGame();") != std::string::npos && Open.find("Sv->OpenChapter(this, 1, TEXT(\"arrival\"))") != std::string::npos, "the quick start opens the arrival the way New Game does");
		Check(Quick.find("AutoKeepsHD") != std::string::npos && Quick.find("LGPacks::SetHDUserOn(false)") != std::string::npos, "the quick start never starts the HD download");
		{
			const size_t Seen = Quick.find("S->GetSettings()->bNewControlsSeen = true;"), New = Quick.find("S->NewGame();");
			Check(Seen != std::string::npos && New != std::string::npos && Seen < New, "the quick start is a new install: the \"new controls\" card is answered before the new game writes a save");
		}
		{
			// the first map is the arrival itself: no title backdrop loaded first
			const std::string Gm = Read(Src + "Private/LGGameMode.cpp");
			const size_t At = Gm.find("&& ULGMenuWidget::QuickStartFirstLaunch(GetWorld()))"), Cp = Gm.find("Cp = TEXT(\"arrival\");"), Menu2 = Gm.find("const bool bMenu = ");
			Check(At != std::string::npos && Cp != std::string::npos && Menu2 != std::string::npos && At < Cp && Cp < Menu2, "the first launch's first map is played as the arrival, decided before the title backdrop");
			const size_t Guard = Gm.rfind("if (Chapter == 1 && Opt.IsEmpty() && Cp.IsEmpty() && Start.IsEmpty()", At);
			Check(Guard != std::string::npos && At - Guard < 400 && Gm.find("!IsAutomated()", Guard) < At && Gm.find("TEXT(\"devMenu\")", Guard) < At, "only a plain start of Chapter One, never a bot, a checkpoint or a return to the title");
		}
		const std::string Now = Body(Menu, "static bool QuickStartNow(");
		Check(Now.find("S->HasSave()") != std::string::npos && Now.find("bDifficultyAsked") != std::string::npos && Now.find("ULGSaveSubsystem::SavedPreset()") != std::string::npos && Now.find("IsAutomatedRun()") != std::string::npos, "the quick start reads the saved preset, the save, the difficulty flag and the automated-run flag");
		Check(Menu.find("ELGMenuPage::GraphicsSetup") != std::string::npos && Menu.find("ELGMenuPage::Difficulty") != std::string::npos, "the Graphics page and the difficulty card are still in the menu");
	}
	// only presets that give another picture on this phone can be picked; the rest are grey, with the reason; the saved
	// wish is kept and given by the version that lifts the cap
	{
		using Pr = P::EPreset;
		const std::vector<Pr> All = { P::Smooth, P::Balanced, P::HD, P::Ultra };
		struct FCase { const char* Name; P::FPhone Phone; std::vector<Pr> Offered; };
		// (Android: the textures are LGPacks::HDCapable, a mid-range GPU with 5 GB of memory or more; iOS: lg.IOSTierHD, 0 on every iPhone today)
		const FCase Cases[] = {
			{ "Android, Adreno 619 (cap 1, no HD textures)", { 1, false }, { P::Smooth, P::Balanced } },
			{ "Android, Mali-G57 tablet with 8 GB (cap 1, HD textures)", { 1, true }, { P::Smooth, P::Balanced, P::HD } },
			{ "cap 0, no HD textures", { 0, false }, { P::Smooth, P::Balanced } },
			{ "cap 0, HD textures", { 0, true }, { P::Smooth, P::Balanced, P::HD } },
			{ "cap 2, no HD textures", { 2, false }, { P::Smooth, P::Balanced, P::HD } },
			{ "cap 2, HD textures", { 2, true }, { P::Smooth, P::Balanced, P::HD } },
			{ "iPhone, and Android under 5 GB on a strong GPU (cap 3, no HD textures)", { 3, false }, All },
			{ "Android High (cap 3, HD textures)", { 3, true }, All } };
		for (const FCase& C : Cases)
		{
			const std::string N = std::string(C.Name) + ": ";
			const std::vector<std::string> Rows = P::SetupRows(C.Phone);
			Check(Rows.size() == 4, N + "all four stay on the page");
			for (const Pr Q : All)
			{
				const std::string Qn = N + P::Name(Q);
				const bool bOffered = std::find(C.Offered.begin(), C.Offered.end(), Q) != C.Offered.end();
				Check(P::Offered(Q, C.Phone) == bOffered, Qn + (bOffered ? " can be picked" : " cannot be picked"));
				// the rule itself, from what Of gives: offered exactly when no lower preset has its picture
				bool bTwin = false;
				for (int L = 0; L < Q; ++L)
				{
					P::FSpec A = P::Of(static_cast<Pr>(L), C.Phone.Cap), B = P::Of(Q, C.Phone.Cap);
					bTwin = bTwin || (A.Overall == B.Overall && A.Resolution == B.Resolution && A.Shadows == B.Shadows && A.Effects == B.Effects && (A.bHDTextures == B.bHDTextures || !C.Phone.bTextures));
				}
				Check(P::Offered(Q, C.Phone) == !bTwin, Qn + ": offered exactly where Of gives another picture");
				const Pr Shown = P::ShownAs(Q, C.Phone);
				Check(Shown <= Q && P::Offered(Shown, C.Phone) && P::SamePicture(P::On(Shown, C.Phone), P::On(Q, C.Phone)), Qn + ": a save on it is shown as an offered preset with exactly its picture");
				Check(Shown == (bOffered ? Q : C.Offered.back()), Qn + ": and that is the highest that works");
				// texts
				const std::string Row = Rows[static_cast<size_t>(Q)], Page = P::PageRow(Q, Q, false, C.Phone);
				Check(P::FromRow(Row) == Q && P::FromRow(Page) == Q, Qn + ": both rows name it");
				Check((Row.find("Needs a faster device") != std::string::npos) == !bOffered && (Page.find("Needs a faster device") != std::string::npos) == !bOffered, Qn + ": the line under a grey row, and only there");
				Check(P::RowHeld(Row, C.Phone) == !bOffered && P::RowHeld(Page, C.Phone) == !bOffered, Qn + ": the menu takes the row for grey");
				Check(Row.size() < 64 && Lower(Row).find("60 fps") == std::string::npos, Qn + ": short, and no frame rate promised: " + Row);
				Check(Page.find("(in use)") == std::string::npos || bOffered, Qn + ": a grey row is never in use");
				if (bOffered)
				{
					const P::FSpec S = P::Of(Q, C.Phone.Cap), B = P::Of(P::Balanced, C.Phone.Cap);
					Check(Row.find("HD textures") == std::string::npos || (S.bHDTextures && C.Phone.bTextures), Qn + ": HD textures only where they are drawn: " + Row);
					Check(Row.find("sharper picture") == std::string::npos || Q < P::HD || S.Resolution > B.Resolution, Qn + ": sharper only where it is: " + Row);
					Check(Q < P::HD || Row.find("effects") == std::string::npos || S.Effects > B.Effects, Qn + ": richer effects only where they are: " + Row);
					Check(Row.find("soft shadows") == std::string::npos || S.Shadows > 0, Qn + ": soft shadows only where they are: " + Row);
					Check(!P::Blurb(Q, C.Phone).empty(), Qn + ": says something");
				}
				// "The rest of the preset (resolution, shadows, effects) is in use" on the card after a pick
				for (const bool bAndroid : { true, false })
				{
					const P::EHD Card = P::HDPrompt(Q, bAndroid, C.Phone.bTextures, false);
					if (bOffered && (Card == P::EHD::NotCapable || Card == P::EHD::Standard))
						Check(P::Of(Q, C.Phone.Cap).Overall == P::Of(Q).Overall && P::Of(Q, C.Phone.Cap).Effects == P::Of(Q).Effects && P::Of(Q, C.Phone.Cap).Resolution == P::Of(Q).Resolution, Qn + ": the card's \"in use\" is true, nothing of it is held");
				}
				// the wish
				for (const Pr Saved : { P::None, P::Smooth, P::Balanced, P::HD, P::Ultra })
				{
					const Pr Pick = P::PickOf(Q, Saved, C.Phone);
					if (!bOffered) { Check(Pick == P::None, Qn + ": a grey row picks nothing"); continue; }
					Check(P::ShownAs(Pick, C.Phone) == Q, Qn + ": the pick looks like the row");
					Check(Pick == (Saved != P::None && P::ShownAs(Saved, C.Phone) == Q ? Saved : Q), Qn + ": a tap on the row his wish is shown as keeps the wish");
				}
				// the page and the lag card for a player who saved it
				int InUse = 0;
				for (const Pr O : All) InUse += P::PageRow(O, Q, false, C.Phone).find("(in use)") != std::string::npos ? 1 : 0;
				Check(InUse == 1 && P::PageRow(Shown, Q, false, C.Phone).find("(in use)") != std::string::npos, Qn + ": one row in use, the one it is shown as");
				Check(P::PageLine(Q, false, C.Phone).find(P::Name(Shown)) == 0, Qn + ": the page's line names that one");
				Check(P::PageLine(Q, true, C.Phone).find("Custom") == 0, Qn + ": Custom");
				if (Shown != P::Smooth)
				{
					const Pr Down = P::LowerOn(Q, C.Phone);
					Check(Down < Shown && P::Offered(Down, C.Phone) && !P::SamePicture(P::On(Down, C.Phone), P::On(Q, C.Phone)), Qn + ": the lag card's lower preset looks different");
					Check(P::LagRows(Q, C.Phone)[0] == std::string("Switch to ") + P::Name(Down) && P::LagRows(Q, C.Phone)[1] == std::string("Keep ") + P::Name(Shown), Qn + ": and is the one it names");
					Check(P::LagText(Q, true, C.Phone).find(std::string("on ") + P::Name(Shown)) != std::string::npos, Qn + ": the card's text too");
				}
			}
			// keys and pad: from every offered row, both ways, only offered rows come up, and all of them
			for (const int Dir : { 1, -1 })
			{
				int At = 0; std::vector<int> Seen;
				for (int K = 0; K < 8; ++K) { At = P::StepRow(Rows, At, Dir, C.Phone); Check(P::Offered(static_cast<Pr>(At), C.Phone), N + "a step never stands on a grey row"); Seen.push_back(At); }
				for (const Pr O : C.Offered) Check(std::find(Seen.begin(), Seen.end(), static_cast<int>(O)) != Seen.end(), N + "a step reaches " + P::Name(O));
			}
			// the recommended one, whatever the profile says, is a row that can be picked
			for (const char* Profile : { "Android_LowEnd_Vulkan", "Android_LowEnd_HD_Vulkan", "Android_Good_Vulkan" })
				for (const int Gb : { 3, 6, 8 })
					for (const bool bIos : { false, true }) Check(P::Offered(P::ShownAs(P::Recommend(Profile, Gb, bIos), C.Phone), C.Phone), N + "the marked row can be picked");
		}
		// "should play smoother": lighter by its levels or its resolution; the textures alone are no frame rate
		for (int Cap = 0; Cap <= 3; ++Cap)
			for (const bool bTextures : { false, true })
				for (const Pr Q : { P::Balanced, P::HD, P::Ultra })
				{
					const P::FPhone Ph{ Cap, bTextures };
					const P::FSpec A = P::On(Q, Ph), B = P::On(P::LowerOn(Q, Ph), Ph);
					Check(B.Overall < A.Overall || B.Resolution < A.Resolution || B.Effects < A.Effects, std::string(P::Name(Q)) + ", cap " + std::to_string(Cap) + (bTextures ? " with" : " without") + " HD textures: the lag card offers one that is lighter");
				}
		Check(P::LowerOn(P::HD, { 1, true }) == P::Smooth && P::LowerOn(P::HD, { 3, true }) == P::Balanced && P::LowerOn(P::Ultra, { 3, false }) == P::HD && P::LowerOn(P::None, { 1, false }) == P::None, "the tablet held to Medium goes from HD to Smooth; nothing else skips one");
		const P::FPhone Redmi{ 1, false };
		Check(P::Blurb(P::HD, Redmi) == "Needs a faster device" && P::Blurb(P::Ultra, Redmi) == "Needs a faster device", "a phone that stops at Medium: HD and Ultra need a faster one");
		Check(P::PageLine(P::HD, false, Redmi).find("up to Medium") != std::string::npos && P::PageLine(P::HD, false, { 3, false }).find("up to") == std::string::npos, "the page says how far the rows go, only where they are held");

		// a save on HD under the cap: not Custom, whichever version wrote it, and whether or not its file says HD textures
		for (const bool bTextures : { false, true })
			for (const Pr Q : All)
				for (const int Written : { 1, 3 }) // (3: written before the cap existed, 1.0.35)
				{
					const P::FSpec S = P::Of(Q, Written);
					if (Q == P::Balanced && Written == 3) continue; // (its 90 % is another picture than today's 100 %: Custom, as before)
					Check(!P::IsCustom(Q, S.Overall, false, S.Resolution, S.Effects, S.bHDTextures, { 1, bTextures }), std::string(P::Name(Q)) + ": a save under the cap is the preset, not Custom");
				}
		Check(!P::IsCustom(P::HD, 1, false, 100, 1, false, Redmi) && P::IsCustom(P::HD, 1, false, 100, 1, false, { 1, true }), "HD textures off is Custom only where they are drawn");
		Check(P::IsCustom(P::HD, 0, false, 100, 1, true, Redmi) && P::IsCustom(P::HD, 1, false, 80, 1, true, Redmi) && P::IsCustom(P::HD, 1, true, 100, 1, true, Redmi), "a row that changes the picture is still Custom");

		// the file: the cap beside the choice, read by older versions as before
		Check(P::ParseFile(P::FileText(P::HD, 1)) == P::HD && P::ParseCap(P::FileText(P::HD, 1)) == 1 && P::ParseCap(P::FileText(P::Ultra, 3)) == 3, "the file keeps the wish and its cap");
		Check(P::ParseCap(P::FileText(P::HD)) == -1 && P::ParseCap("preset=HD\nversion=1\n") == -1 && P::ParseCap("cap=9\n") == -1 && P::ParseCap("cap=\n") == -1 && P::ParseCap("") == -1, "no cap in an old or damaged file");
		Check(P::ParseCap("preset=HD\r\nversion=1\r\ncap=2\r\n") == 2 && P::FileText(P::None, 1).empty(), "CRLF; None writes nothing");
		Check(P::WithCap("preset=HD\nversion=1\n", 1) == P::FileText(P::HD, 1) && P::WithCap(P::FileText(P::HD, 1), 3) == P::FileText(P::HD, 3), "the cap is written into an old file and replaced in a new one");
		Check(P::WithCap("preset=HD\nversion=1\ncap=1\nby=game\n", 3) == "preset=HD\nversion=1\nby=game\ncap=3\n" && P::WithCap("preset=HD", 1) == "preset=HD\ncap=1\n", "and every other line of the file stays");
		using R = P::ERegrant;
		for (const Pr Q : All)
		{
			const P::FSpec S = P::Of(Q, 1);
			Check(P::Regrant(Q, -1, 1, S.Overall, false, S.Resolution, S.Effects) == R::Stamp, std::string(P::Name(Q)) + ": an old file under the cap gets its cap written");
			Check(P::Regrant(Q, 1, 1, S.Overall, false, S.Resolution, S.Effects) == R::Nothing, std::string(P::Name(Q)) + ": nothing while the cap stands");
			Check(P::Regrant(Q, 1, 3, S.Overall, false, S.Resolution, S.Effects) == R::Raise && P::Regrant(Q, 1, 2, S.Overall, false, S.Resolution, S.Effects) == R::Raise, std::string(P::Name(Q)) + ": the cap lifted: he gets what he picked");
			Check(P::Regrant(Q, 1, 0, S.Overall, false, S.Resolution, S.Effects) == R::Nothing, std::string(P::Name(Q)) + ": a lower cap rewrites nothing");
			Check(P::Regrant(Q, 1, 3, S.Overall, false, S.Resolution == 70 ? 80 : 70, S.Effects) == R::Nothing && P::Regrant(Q, 1, 3, S.Overall, true, S.Resolution, S.Effects) == R::Nothing, std::string(P::Name(Q)) + ": rows he moved himself stay his");
			const P::FSpec F = P::Of(Q, 3);
			Check(P::Regrant(Q, -1, 3, F.Overall, false, F.Resolution, F.Effects) == R::Nothing && P::Regrant(Q, 3, 3, F.Overall, false, F.Resolution, F.Effects) == R::Nothing, std::string(P::Name(Q)) + ": a phone nothing holds: nothing to do");
		}
		Check(P::Regrant(P::None, 1, 3, 1, false, 100, 1) == R::Nothing, "no choice, nothing to give");

		// a file that is there and says nothing: the settings slot's copy, so that no player is asked again before his game
		for (const Pr Q : All)
		{
			Check(P::FromDisk(P::ParseFile(""), true, Q) == Q && P::FromDisk(P::ParseFile("pres"), true, Q) == Q, std::string(P::Name(Q)) + ": a write cut short, the settings know");
			Check(P::FromDisk(P::None, false, Q) == P::None, std::string(P::Name(Q)) + ": no file (a reinstall whose settings a backup brought): it asks, as before");
			for (const Pr Other : All) Check(P::FromDisk(Q, true, Other) == Q, std::string(P::Name(Q)) + ": a file that can be read counts, whatever the copy says");
		}
		Check(P::FromDisk(P::None, true, -1) == P::None && P::FromDisk(P::None, true, 7) == P::None, "and nothing where the settings know nothing either");

		// Advanced: the two level rows read what is drawn and stop where the cap does
		namespace G = LGCore::Graphics;
		for (int Cap = 0; Cap <= 3; ++Cap)
			for (int L = G::EffectsAuto; L <= 3; ++L)
			{
				const std::string N = "cap " + std::to_string(Cap) + ", level " + std::to_string(L);
				Check(G::HeldLevel(L, Cap) == (L > Cap ? Cap : L), N + ": the row reads the level applied");
				const int Up = G::NextLevel(L, 1, -1, Cap), Down = G::NextLevel(L, -1, -1, Cap);
				Check(L >= Cap ? Up == L : Up == L + 1, N + ": up stops at the cap and leaves the saved level");
				Check(L == -1 ? Down == -1 : Down == (L > Cap ? Cap : L) - 1, N + ": down goes one below the level shown");
				Check(G::NextLevel(L, -1, 0, Cap) >= 0 || L < 0, N + ": a desktop row has no Auto");
				Check(G::NextEffects(L, 1, Cap) == Up && G::NextEffects(L, -1, Cap) == Down, N + ": the effects row the same");
			}
		Check(G::CeilingLine(3).empty() && G::CeilingLine(1).find("Medium") != std::string::npos && G::CeilingLine(0).find("Low") != std::string::npos, "the ceiling's line");

		// the menu, the save and the governor ask these rules
		const std::string Menu = Read(Src + "Private/LGMenu.cpp"), Save = Read(Src + "Private/LGSave.cpp"), Perf = Read(Src + "Private/LGPerf.cpp");
		const std::string Tap = Body(Menu, "void ULGMenuWidget::TouchTap("), PickFn = Body(Menu, "void ULGMenuWidget::Pick()"), StepFn = Body(Menu, "void ULGMenuWidget::Step(");
		const size_t TapHeld = Tap.find("if (RowIsHeld(Page, R[Hit]))"), TapIndex = Tap.find("\tIndex = Hit;\n\tif ((Page");
		Check(TapHeld != std::string::npos && TapIndex != std::string::npos && TapHeld < TapIndex, "wiring: a finger on a grey row is refused before the mark moves");
		const size_t PickHeld = PickFn.find("RowIsHeld(Page, R[Index])"), PickSwitch = PickFn.find("switch (Page)");
		Check(PickHeld != std::string::npos && PickHeld < PickSwitch, "wiring: a key or a pad on a grey row is refused before anything is picked");
		Check(StepFn.find("Index = LGCore::Preset::StepRow(Words, Index, Dir, ULGSaveSubsystem::PresetPhone());") != std::string::npos, "wiring: keys and pad go past the grey rows");
		size_t Picks = 0;
		for (size_t At = 0; (At = PickFn.find("S->ApplyPreset(LGCore::Preset::PickOf(P, LGCore::Preset::Clamp(ULGSaveSubsystem::SavedPreset()), ULGSaveSubsystem::PresetPhone())", At)) != std::string::npos; ++At) ++Picks;
		Check(Picks == 2 && PickFn.find("S->ApplyPreset(P,") == std::string::npos, "wiring: both pages keep the wish on a pick");
		Check(Menu.find("return LGCore::Preset::ShownAs(LGCore::Preset::Recommend(") != std::string::npos, "wiring: the marked preset is one that can be picked");
		Check(Menu.find("LGCore::Preset::SetupRows(ULGSaveSubsystem::PresetPhone())") != std::string::npos && Menu.find("LGCore::Preset::LowerOn(") != std::string::npos, "wiring: the setup rows and the lag card ask about this phone");
		Check(Menu.find("HeldLevel(Set->Quality, Ceiling)") != std::string::npos && Menu.find("HeldLevel(Set->EffectsLevel, Ceiling)") != std::string::npos && Menu.find("HeldLevel(GS->GetDeviceQuality(), GS->LevelCeiling())") != std::string::npos, "wiring: the rows under the presets read the level applied");
		Check(Body(Save, "LGCore::Preset::FPhone ULGSaveSubsystem::PresetPhone()").find("LGPacks::HDCapable()") != std::string::npos, "wiring: the phone is its profile's cap and the HD rule, no list of phones");
		Check(Body(Save, "void ULGSaveSubsystem::Initialize(").find("if (!IsBotRun()) RegrantPreset();") != std::string::npos, "wiring: the wish is looked at when the game starts, never in a bot's run");
		// the choice file is never written in place: beside it, then over it in one step
		const std::string Write = Body(Save, "bool ULGSaveSubsystem::WriteChoice("), Grant = Body(Save, "void ULGSaveSubsystem::RegrantPreset()");
		const size_t Side = Write.find("Side = Path + TEXT(\".tmp\")"), Put = Write.find("*Side);"), Over = Write.find("bWritten = bWritten && Disk.MoveFile(*Path, *Side);");
		Check(Side != std::string::npos && Put != std::string::npos && Over != std::string::npos && Side < Put && Put < Over && Write.find("c_str())), *Path)") == std::string::npos, "wiring: the choice is written beside the file and moved over it once it is whole");
		Check(Write.find("GetPlatformFile()") != std::string::npos && Write.find("IFileManager::Get().Move") == std::string::npos && Write.find("if (!bWritten) Disk.DeleteFile(*Side);") != std::string::npos, "wiring: by the platform's own move, which never takes the old file away first");
		size_t Writers = 0;
		for (size_t At = 0; (At = Save.find("*PresetFile()", At)) != std::string::npos; ++At) ++Writers;
		Check(Writers == 1 && Save.find("LoadFileToString(Text, *PresetFile())") != std::string::npos, "wiring: nothing else opens it but the one reader");
		const size_t Slot = Grant.find("P::FromDisk(InFile, FPaths::FileExists(PresetFile()), Settings ? Settings->GraphicsPreset"), Rows = Grant.find("P::Regrant(");
		Check(Slot != std::string::npos && Rows != std::string::npos && Slot < Rows && Grant.find("GPresetCache = Slot;") != std::string::npos, "wiring: a file that says nothing falls back to the settings before any page asks");
		Check(Perf.find("LGCore::Preset::ShownAs(LGCore::Preset::Clamp(ULGSaveSubsystem::SavedPreset()), ULGSaveSubsystem::PresetPhone())") != std::string::npos, "wiring: the lag watch follows the preset as it looks here");
	}
	// (a 10.95" tablet: its grey row said "Needs a faster phone"): a tablet and an iPad read these pages too, so no line
	// of them names a phone; the grey row's reason is still short enough to stand under its name (MenuLayout::SplitRow: 24)
	{
		namespace G = LGCore::Graphics;
		std::vector<std::string> Said = { P::SetupBody(), P::LagTitle(), G::FrameNote(120), G::FrameNote(60), G::FrameNote(30), P::HeldText };
		for (int Cap = 0; Cap <= 3; ++Cap)
			for (const bool bTex : { false, true })
			{
				const P::FPhone Ph{ Cap, bTex };
				Said.push_back(G::CeilingLine(Cap));
				for (const std::string& R : P::SetupRows(Ph)) Said.push_back(R);
				for (int I = 0; I < P::Count; ++I)
				{
					const P::EPreset Q = static_cast<P::EPreset>(I);
					Said.insert(Said.end(), { P::SetupBody(Q), P::Blurb(Q, Ph), P::PageRow(Q, Q, false, Ph), P::PageLine(Q, false, Ph), P::PageLine(Q, true, Ph), P::LagText(Q, true, Ph), P::LagText(Q, false, Ph) });
				}
			}
		for (const EHD K : { EHD::Download, EHD::Ready, EHD::Included, EHD::NotCapable, EHD::Standard }) Said.push_back(P::HDPromptText(K, 0));
		int Phones = 0;
		std::string First;
		for (const std::string& T : Said)
			if (Lower(T).find("phone") != std::string::npos && Lower(T).find("iphone and ipad") == std::string::npos) { if (!Phones++) First = T; }
		Check(Phones == 0, "no line of the graphics pages names a phone, a tablet reads them too: " + First);
		Check(std::string(P::HeldText) == "Needs a faster device" && std::string(P::HeldText).size() <= 24, "the grey row's reason, short enough to stand under its name");
		Check(P::HDPromptText(EHD::Standard, 0).find("on iPhone and iPad") != std::string::npos, "the Standard card names the iPad too");
		const std::string MenuSrc = Read(Ue5 + "/LastGod/Source/LastGod/Private/LGMenu.cpp"), Remind = Read(Ue5 + "/LastGod/Source/LastGod/Private/LGCore/LGReminder.cpp");
		Check(MenuSrc.find("This phone plays at 30 fps") == std::string::npos && MenuSrc.find("This device plays at 30 fps") != std::string::npos, "the 30 fps line of the Graphics page says device");
		Check(Remind.find("the phone's settings") == std::string::npos && Remind.find("the device's settings") != std::string::npos, "the reminder's hint says device");
	}
	std::printf("graphics presets: %d checks, %d failed\n", Checks, Failures);
	return Failures ? 1 : 0;
}
