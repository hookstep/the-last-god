// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the graphics preset the game picks by itself. First, which one a phone starts on: named phones through the matching rules of
// Config/DefaultDeviceProfiles.ini as the engine's selector runs them (LGTierRulesTests.cpp's own reading of them, taken in whole) and
// LGCore::Preset::Recommend, with the memory rounded as the menu rounds it. Then LGCore/LGAutoPreset.h: a phone that stays slow on the
// game's own pick goes one lower, once a start, at a loading or a pause; and the wiring.
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#include "LGCore/LGAutoPreset.h"

namespace Selector
{
#define main TierRules
#include "LGTierRulesTests.cpp"
#undef main
}

namespace
{
	int Checks = 0, Failures = 0;
	void Check(bool bOk, const std::string& What) { ++Checks; if (!bOk) { ++Failures; std::printf("  FAIL [auto preset] %s\n", What.c_str()); } }
	std::string Text(const std::string& Path) { std::ifstream F(Path); std::stringstream S; S << F.rdbuf(); return S.str(); }
	bool Has(const std::string& All, const std::string& What) { return All.find(What) != std::string::npos; }
	bool Before(const std::string& All, const std::string& A, const std::string& B) { const size_t I = All.find(A), J = All.find(B); return I != std::string::npos && J != std::string::npos && I < J; }
	std::string Body(const std::string& All, const std::string& Head)
	{
		const size_t A = All.find(Head);
		return A == std::string::npos ? "" : All.substr(A, All.find("\n}\n", A) - A);
	}
}

int main(int Argc, char** Argv)
{
	namespace AP = LGCore::AutoPreset;
	namespace P = LGCore::Preset;
	const std::string Ue5 = Argc > 1 ? Argv[1] : ".", Src = Ue5 + "/LastGod/Source/LastGod/";

	// ---- (a) the first start
	{
		const std::string Project = Text(Ue5 + "/LastGod/Config/DefaultDeviceProfiles.ini");
		bool bWhole = false; // (with an engine folder: its rules and ours. Without: ours alone, and only the phones that take one of them)
		const std::vector<Selector::FRule> Rules = Selector::Rules(Selector::RuleText(Project, bWhole));
		Check(Rules.size() > (bWhole ? 40u : 10u), "the matching rules were read");
		struct FStart { const char* Phone; const char* Gpu; int RamGiB; int Android; bool bVulkan; const char* Profile; P::EPreset Want; };
		const FStart Phones[] = {
			{ "Redmi 15 5G (SM6375), 4 GB", "Adreno (TM) 619", 4, 15, true, "Android_LowEnd_Vulkan", P::Smooth },
			{ "Redmi 15 5G (SM6375), 6 GB", "Adreno (TM) 619", 6, 15, true, "Android_LowEnd_Vulkan", P::Smooth },
			{ "Redmi 15 5G (SM6375), 8 GB", "Adreno (TM) 619", 8, 15, true, "Android_LowEnd_Vulkan", P::Smooth },
			{ "Galaxy A03s, 3 GB", "PowerVR Rogue GE8320", 3, 13, true, "Android_LowEnd_PowerVR", P::Smooth },
			// (the same phone is sold with 4 GB: over the 3.3 GB line, so in the engine's own PowerVR profile)
			{ "Galaxy A03s, 4 GB", "PowerVR Rogue GE8320", 4, 13, true, "Android_PowerVR_GE8xxx", P::Smooth },
			{ "Galaxy A15 5G, 4 GB", "Mali-G57 MC2", 4, 14, true, "Android_LowEnd_Vulkan", P::Smooth },
			{ "Galaxy A15, 6 GB", "Mali-G57 MC2", 6, 14, true, "Android_LowEnd_HD_Vulkan", P::Smooth },
			{ "Galaxy A15, 8 GB", "Mali-G57 MC2", 8, 16, true, "Android_LowEnd_HD_Vulkan", P::Smooth },
			{ "Galaxy S9 (Adreno 630), 4 GB", "Adreno (TM) 630", 4, 10, true, "Android_Adreno6xx_Vulkan", P::Balanced },
			{ "Galaxy S9 (Mali-G72 MP18), 4 GB", "Mali-G72 MP18", 4, 10, true, "Android_Mali_G72", P::Balanced },
			{ "OPPO A38, 4 GB", "Mali-G52 MC2", 4, 14, true, "Android_LowEnd_MaliG5x", P::Smooth },
			{ "Pixel 7 (Mali-G710), 8 GB", "Mali-G710 MC10", 8, 15, true, "Android_Mali_G710_Vulkan", P::Balanced },
			{ "Pixel 9 (Mali-G715), 12 GB", "Mali-G715", 12, 15, true, "Android_Mali_G7xx_Vulkan", P::Balanced },
			// (8 GB sold are 7.4 read: the pick rounds them to 7 and stays under HD)
			{ "Snapdragon 8 Gen 2, 8 GB", "Adreno (TM) 740", 8, 14, true, "Android_Adreno7xx_Vulkan", P::Balanced },
			{ "Snapdragon 8 Gen 3, 12 GB", "Adreno (TM) 750", 12, 15, true, "Android_Adreno7xx_Vulkan", P::HD },
			{ "Snapdragon 8 Elite, 12 GB", "Adreno (TM) 830", 12, 15, true, "Android_Adreno8xx_Vulkan", P::HD },
			{ "an unknown chip, 3 GB", "Zentra Photon X1", 3, 15, true, "Android_LowEnd_Vulkan", P::Smooth },
			{ "an unknown chip, 6 GB", "Zentra Photon X1", 6, 15, true, "Android_Good_Vulkan", P::Balanced },
			{ "an unknown chip without Vulkan, 6 GB", "Zentra Photon X1", 6, 9, false, "Android_Default", P::Balanced },
			{ "a phone that does not say its chip, 4 GB", "", 4, 9, false, "Android_Default", P::Balanced },
		};
		for (const FStart& F : Phones)
		{
			if (!bWhole && !Selector::Ours(Project, F.Profile)) continue;
			const std::string Profile = Selector::Pick(Rules, { F.Phone, F.Gpu, F.RamGiB, F.Android, F.bVulkan });
			const int Rounded = (Selector::MemoryMB(F.RamGiB) + 512) / 1024; // (LGMenu.cpp RecommendedPreset)
			const P::EPreset Got = P::AutoPick(P::Recommend(Profile, Rounded, false));
			Check(Profile == F.Profile, std::string(F.Phone) + ": the profile " + Profile + ", and it should be " + F.Profile);
			Check(Got == F.Want, std::string(F.Phone) + ": starts on " + P::Name(Got) + ", and it should be " + P::Name(F.Want));
		}
		Check(Has(Text(Src + "Private/LGMenu.cpp"), "(FPlatformMemory::GetConstants().TotalPhysical + (512ull << 20)) >> 30"), "the menu rounds the memory as this table does");
	}

	// ---- (b) whose choice it is
	{
		for (int I = 0; I < P::Count; ++I)
		{
			const P::EPreset E = static_cast<P::EPreset>(I);
			const std::string Hand = P::FileText(E), Own = AP::MarkOwn(Hand);
			Check(!AP::IsOwn(Hand), std::string(P::Name(E)) + " picked by hand (and every file from before) is his");
			Check(AP::IsOwn(Own) && P::ParseFile(Own) == E && AP::MarkOwn(Own) == Own && Own.compare(0, Hand.size(), Hand) == 0, std::string(P::Name(E)) + ": the game's line is added to the file, once, and an older build reads the same preset");
			Check(AP::TakeMark(Own) == Hand && !AP::IsOwn(AP::TakeMark(Own)) && AP::TakeMark(Hand) == Hand, std::string(P::Name(E)) + ": and taken out again, nothing else touched");
		}
		Check(!AP::IsOwn("") && AP::MarkOwn("").empty() && !AP::IsOwn("by=game\n") && !AP::IsOwn("preset=HD\nxby=game\n") && !AP::IsOwn("preset=HD\nby=gamer\n") && AP::IsOwn("preset=HD\r\nby=game\r\n") && AP::IsOwn("preset=HD\nby=game"), "no choice, or another line, is not the game's");

		for (int Cap : { 1, 3 })
			for (int I = 0; I < P::Count; ++I)
			{
				const P::FSpec S = P::Of(static_cast<P::EPreset>(I), Cap);
				AP::FRows R;
				R.Quality = S.Overall; R.Resolution = S.Resolution; R.Effects = S.Effects;
				const P::EPreset E = static_cast<P::EPreset>(I);
				Check(!AP::TouchedByHand(E, R, Cap), std::string(P::Name(E)) + " as the first start leaves it");
				AP::FRows T = R; T.Quality = (S.Overall + 1) % 4; Check(AP::TouchedByHand(E, T, Cap), "the quality row was moved");
				T = R; T.Resolution = S.Resolution == 80 ? 90 : 80; Check(AP::TouchedByHand(E, T, Cap), "the resolution row was moved");
				T = R; T.Effects = -1; Check(AP::TouchedByHand(E, T, Cap), "the effects row was moved");
				T = R; T.bQualityAuto = true; Check(AP::TouchedByHand(E, T, Cap), "the quality was set to Auto");
				T = R; T.bAdaptive = false; Check(AP::TouchedByHand(E, T, Cap), "adaptive quality was turned off");
				T = R; T.bFrameRateChosen = true; Check(AP::TouchedByHand(E, T, Cap), "a frame rate was picked");
				T = R; T.bHDTextures = true; Check(AP::TouchedByHand(E, T, Cap), "HD textures were turned on");
			}
		Check(AP::TouchedByHand(P::None, {}, 3), "no preset at all: nothing of the game's");
	}

	// ---- an old file's HD on a PowerVR B-Series phone: the first start's only where everything says so
	{
		AP::FOldChoice Old;
		Old.File = P::FileText(P::HD); // (as 1.0.45 to 1.0.52 wrote it, by hand or not)
		Old.Profile = "Android_PowerVR_BSeries";
		Old.MemoryGB = 12;
		Old.bNewPlayer = Old.bSameSecond = true;
		{
			const P::FSpec S = P::Of(P::HD, 3);
			Old.Rows.Quality = S.Overall; Old.Rows.Resolution = S.Resolution; Old.Rows.Effects = S.Effects;
		}
		Check(Old.File == "preset=HD\nversion=1\n", "an old file");
		Check(AP::WasFirstStart(Old, 3), "moto g54 with 12 GB, 1.0.52's first start: the game's own HD");
		{
			bool bWhole = false;
			const std::vector<Selector::FRule> Rules = Selector::Rules(Selector::RuleText(Text(Ue5 + "/LastGod/Config/DefaultDeviceProfiles.ini"), bWhole));
			const std::string Now = Selector::Pick(Rules, { "moto g54, 12 GB", "PowerVR B-Series BXM-8-256", 12, 14, true });
			Check(Now == Old.Profile && P::Recommend(Now, 12, false) == P::Balanced && P::Recommend("Android_Good_Vulkan", 12, false) == P::HD, "the phone it is about: HD to 1.0.52's first start, Balanced to this one's");
			AP::FOldChoice C = Old; C.Profile = "android_powervr_bseries"; Check(AP::WasFirstStart(C, 3), "the profile's name in the engine's other spelling");
		}
		// marked, and nothing more: the picture is the same, the step may come, and this is not asked again
		const std::string Marked = P::WithCap(AP::MarkOwn(Old.File), 3);
		Check(P::ParseFile(Marked) == P::HD && AP::IsOwn(Marked) && P::ParseCap(Marked) == 3 && AP::Next(P::HD, AP::IsOwn(Marked), 3) == P::Balanced, "marked: still HD, and one lower if it stays slow");
		{ AP::FOldChoice C = Old; C.File = Marked; Check(!AP::WasFirstStart(C, 3), "a marked file is no old one"); C.File = AP::TakeMark(Marked); Check(!AP::WasFirstStart(C, 3), "nor is one whose mark the lag card took: he has answered"); }
		// picked by hand: each of these alone keeps it his
		const auto His = [&Old](const char* Why, void (*Change)(AP::FOldChoice&)) { AP::FOldChoice C = Old; Change(C); Check(!AP::WasFirstStart(C, 3), std::string("his own: ") + Why); };
		His("the textures were turned off later than the choice was made (he tapped Not now)", [](AP::FOldChoice& C) { C.bSameSecond = false; });
		His("he has HD textures on", [](AP::FOldChoice& C) { C.Rows.bHDTextures = true; });
		His("the first start gave this memory Balanced", [](AP::FOldChoice& C) { C.MemoryGB = 7; });
		His("the first start never gave Ultra", [](AP::FOldChoice& C) { C.File = P::FileText(P::Ultra); const P::FSpec S = P::Of(P::Ultra, 3); C.Rows.Quality = S.Overall; C.Rows.Effects = S.Effects; });
		His("an install from before the first start chose", [](AP::FOldChoice& C) { C.bNewPlayer = false; });
		His("he answered the lag card and kept it", [](AP::FOldChoice& C) { C.LagCards = 1; });
		His("he moved a row", [](AP::FOldChoice& C) { C.Rows.Resolution = 80; });
		His("he turned adaptive quality off", [](AP::FOldChoice& C) { C.Rows.bAdaptive = false; });
		His("a file of this version, which marks its own", [](AP::FOldChoice& C) { C.File = P::FileText(P::HD, 3); });
		His("no choice", [](AP::FOldChoice& C) { C.File.clear(); });
		for (const char* Other : { "Android_Good_Vulkan", "Android_Adreno7xx_Vulkan", "Android_LowEnd_PowerVR", "Android_Mid", "" })
		{
			AP::FOldChoice C = Old; C.Profile = Other;
			Check(!AP::WasFirstStart(C, 3), std::string("another phone keeps what stands: ") + Other);
		}
		for (const P::EPreset E : { P::Smooth, P::Balanced })
		{
			AP::FOldChoice C = Old; C.File = P::FileText(E);
			const P::FSpec S = P::Of(E, 3);
			C.Rows.Quality = S.Overall; C.Rows.Resolution = S.Resolution; C.Rows.Effects = S.Effects;
			Check(!AP::WasFirstStart(C, 3), std::string(P::Name(E)) + " is no HD");
		}
	}

	// ---- the line that is still to be said, kept over a start
	{
		const std::string Own = AP::MarkOwn(P::FileText(P::Balanced, 3)), Due = AP::MarkSay(Own);
		Check(!AP::ToSay(Own) && AP::ToSay(Due) && P::ParseFile(Due) == P::Balanced && AP::IsOwn(Due) && P::ParseCap(Due) == 3, "the step writes it beside the game's line; an older build reads the same preset");
		Check(AP::MarkSay(Due) == Due && AP::TakeSay(Due) == Own && AP::TakeSay(Own) == Own, "once, and taken out again when it was said");
		Check(!AP::ToSay(P::FileText(P::HD, 3)) && AP::MarkSay(P::FileText(P::HD, 3)) == P::FileText(P::HD, 3), "never beside a pick by hand, which writes the file whole");
		Check(!AP::ToSay(AP::TakeMark(Due)) && AP::TakeMark(AP::TakeSay(Due)) == P::FileText(P::Balanced, 3), "nor once the choice is his");
		Check(AP::ToSay(P::WithCap(Due, 1)) && !AP::ToSay("") && AP::MarkSay("").empty() && !AP::ToSay("preset=HD\nby=game\nsay=10\n"), "the cap's line does not lose it; nothing else is it");
	}

	// ---- where it goes
	{
		Check(AP::Next(P::HD, true, 3) == P::Balanced && AP::Next(P::Balanced, true, 3) == P::Smooth && AP::Next(P::Ultra, true, 3) == P::HD, "one lower");
		Check(AP::Next(P::Smooth, true, 3) == P::None && AP::Next(P::None, true, 3) == P::None, "never under the lowest");
		for (int I = -1; I < P::Count; ++I) Check(AP::Next(static_cast<P::EPreset>(I), false, 3) == P::None, "never what he picked by hand");
		// a phone held to quality 1 (lg.QualityCap): HD and Ultra draw there what Balanced draws
		Check(AP::Next(P::HD, true, 1) == P::None && AP::Next(P::Ultra, true, 1) == P::None, "the lower preset is the same picture: nothing is done");
		Check(AP::Next(P::Balanced, true, 1) == P::Smooth, "and Smooth is another one there too");
		for (int Cap = 0; Cap <= 3; ++Cap)
			for (int I = 0; I < P::Count; ++I)
				if (const P::EPreset To = AP::Next(static_cast<P::EPreset>(I), true, Cap); To != P::None)
				{
					const P::FSpec A = P::Of(static_cast<P::EPreset>(I), Cap), B = P::Of(To, Cap);
					Check(To == I - 1 && B.Overall <= A.Overall && B.Resolution <= A.Resolution && B.Effects <= A.Effects && !AP::SamePicture(static_cast<P::EPreset>(I), To, Cap), "a step is one preset, lighter somewhere and heavier nowhere");
				}
	}

	// ---- how slow
	{
		const auto Run = [](AP::FWatch& W, int N, double Fps, int Thermal = 0, bool bPlay = true, int Building = 0)
		{
			AP::FWindow F;
			F.Fps = Fps; F.Thermal = Thermal; F.bPlay = bPlay; F.Building = Building;
			bool bDue = W.bDue;
			for (int I = 0; I < N; ++I) bDue = AP::Feed(W, F);
			return bDue;
		};
		Check(AP::SlowFps == 22.5, "slow is under 22.5 frames a second");
		{
			AP::FWatch W;
			Check(!Run(W, 11, 12.0) && W.Seen == 0, "the first 45 s of a map say nothing");
			Check(!Run(W, AP::Stretch - 1, 12.0), "56 s of slow play are not enough");
			Check(Run(W, 1, 12.0), "a minute is");
			AP::MapLoaded(W);
			Check(W.bDue, "it stays due over a loading: that is its moment");
			W.bDone = true;
			W.bDue = false;
			Check(!Run(W, 200, 5.0) && !W.bDue, "one step a start, however slow it stays");
		}
		{ AP::FWatch W; Check(!Run(W, 300, 23.0), "23 a second is no clear case"); }
		{ AP::FWatch W; Check(!Run(W, 300, 40.0), "a phone set to 60 that plays at 40 is not slow"); }
		{ AP::FWatch W; Check(!Run(W, 300, 12.0, 2), "a hot phone is slow by its heat: not counted"); }
		{ AP::FWatch W; Check(Run(W, 40, 12.0, 1) && !AP::Counts({ 4.0, 0.0, 0, true, 0 }), "a warm one counts, a window without a rate does not"); }
		{ AP::FWatch W; Check(!Run(W, 300, 12.0, 0, false), "menus, scenes and loading do not count"); }
		{ AP::FWatch W; Check(!Run(W, 300, 12.0, 0, true, AP::BuildPolls), "nor does play while shaders are built"); Check(Run(W, AP::Stretch, 12.0, 0, true, 1), "but for one look of eight"); }
		{ AP::FWatch W; Check(Run(W, 40, 12.0, -1), "a phone that does not tell its heat is judged by its frames"); }
		{
			AP::FWatch W;
			for (int I = 0; I < 100; ++I) { Run(W, 3, 15.0); Run(W, 2, 28.0); }
			Check(!W.bDue, "three windows of five are not enough");
			AP::FWatch V;
			for (int I = 0; I < 6; ++I) { Run(V, 4, 15.0); Run(V, 1, 28.0); }
			Check(V.bDue, "four of five are");
			Run(V, 8, 29.0);
			Check(V.bDue, "and a better half minute, a walk between two fights, does not take it back");
			Run(V, 5, 29.0);
			Check(!V.bDue, "but most of a minute at speed does");
		}
		{
			AP::FWatch W;
			Run(W, 12, 28.0);
			AP::Back(W);
			Run(W, AP::RestWindows, 3.0);
			Check(AP::SlowIn(W) == 0, "the first windows after the background are not counted");
			Run(W, 8, 12.0);
			AP::MapLoaded(W);
			Check(W.Seen == 0 && AP::SlowIn(W) == 0 && W.Clock == 0.0, "another map begins anew");
		}
	}

	// ---- when, and what is said
	{
		for (int I = 0; I < 32; ++I)
		{
			AP::FMoment M;
			M.bLoading = I & 1; M.bPausePage = I & 2; M.bOtherPage = I & 4; M.bScene = I & 8; M.bFight = I & 16;
			Check(AP::MayStep(M) == (M.bLoading || (M.bPausePage && !M.bScene && !M.bFight)), "the step: behind the loading card, or on the pause page with no fight and no scene under it");
			Check(AP::MaySay(M) == (I == 0), "the line: in play, with nothing else going on");
		}
		for (const P::EPreset E : { P::Smooth, P::Balanced, P::HD })
			Check(AP::Line(E) == std::string("Graphics set to ") + P::Name(E) + " for steady play. Change it in Settings", "the line bears the preset's own name");
		Check(AP::Line(P::None).empty(), "and nothing for none");
	}

	// ---- the wiring
	{
		const std::string Perf = Text(Src + "Private/LGPerf.cpp"), Menu = Text(Src + "Private/LGMenu.cpp"), Own = Text(Src + "Private/LGAutoPresetRuntime.cpp"), Save = Text(Src + "Private/LGSave.cpp");
		Check(Has(Perf, "AutoPresetOn(bool bQA) { return PLATFORM_ANDROID || PLATFORM_IOS || bQA; }"), "phones and tablets only");
		Check(Has(Perf, "if (AutoPresetOn(bLagQA) && !bBenchHold && !LGBench::Active()) LGAutoPreset::Tick("), "not in a measured run");
		const std::string Watch = Body(Perf, "void ULGPerfSubsystem::WatchLag(");
		Check(Before(Watch, "LGAutoPreset::IsOwn(", "LGAutoPreset::Window(4.0, ") && Before(Watch, "if (bOwn) Lag.Slow = 0;", "LGCore::Preset::Feed(Lag, 4.0, Fps, Pace.Rate, Thermal,"), "slow frames ask only who picked by hand, a warm phone asks everybody");
		Check(Before(Watch, "if (!Menus->OpenLagCard()) return;", "if (bOwn) LGAutoPreset::Asked();"), "and who was asked has chosen from then on");
		Check(Has(Body(Perf, "void ULGPerfSubsystem::OnMapForLag("), "LGAutoPreset::MapLoaded();"), "a map begins the measure anew");
		const std::string Quick = Body(Menu, "bool ULGMenuWidget::QuickStartFirstLaunch(");
		Check(Before(Quick, "S->ApplyPreset(Auto, World);", "LGAutoPreset::MarkOwn();"), "the first start's pick is marked as the game's");
		size_t Marks = 0;
		for (size_t At = Menu.find("MarkOwn("); At != std::string::npos; At = Menu.find("MarkOwn(", At + 1)) ++Marks;
		Check(Marks == 1, "and no pick of the menu's is");
		{
			P::FLagWatch W;
			bool bCard = false;
			for (int I = 0; I < 100; ++I) { W.Slow = 0; bCard = P::Feed(W, 4.0, 10.0, 30.0, 0, P::Balanced, 0) || bCard; }
			Check(!bCard, "so slow frames never bring him the card");
			for (int I = 0; I < P::HotWindows; ++I) { W.Slow = 0; bCard = P::Feed(W, 4.0, 10.0, 30.0, 2, P::Balanced, 0) || bCard; }
			Check(bCard, "and heat does");
		}
		Check(Has(Save, "FileText(") && Has(Save, "FFileHelper::SaveStringToFile(") && !Has(Save, "FILEWRITE_Append") && !Has(Save, "by=game"), "every pick writes the choice file whole: a pick by hand takes the game's line away");
		Check(Has(Own, "TEXT(\"GraphicsPreset.txt\")") && Has(Save, "FPaths::ProjectSavedDir() / TEXT(\"GraphicsPreset.txt\")"), "both mean the same file");
		Check(!Has(Own, "SaveStringToFile") && Has(Own, "if (Now != Was) ULGSaveSubsystem::WriteChoice(Now);") && Has(Own, "ULGSaveSubsystem::ReadChoice()"), "and there is one writer of it, the save's");
		{
			const std::string Turn = Body(Own, "	void Tick(UWorld* World, double Dt)"), Begin = Own.substr(std::min(Own.size(), Own.rfind("void MapLoaded()")));
			Check(Before(Turn, "Saves->ApplyPreset(To,", "Rewrite(Text, AP::MarkSay(AP::MarkOwn(Text)));") && Before(Turn, "AP::MarkSay(", "GSay = To;"), "the step writes down that he is still to be told");
			Check(Before(Turn, "Progress->Toast(", "Rewrite(Text, AP::TakeSay(Text));"), "it is taken out once it was said, or once there is nothing to say");
			Check(Has(Begin, "AP::ToSay(Text)) GSay = P::ParseFile(Text);"), "and the next start says it when he left before");
			Check(Has(Own, "Rewrite(Text, AP::TakeMark(AP::TakeSay(Text)));"), "the lag card's answer ends both");
		}
		{
			const std::string Init = Body(Save, "void ULGSaveSubsystem::Initialize("), Old = Own.substr(std::min(Own.size(), Own.find("void TakeOldChoice(")), 1800);
			Check(Before(Init, "if (!IsBotRun()) RegrantPreset();", "if (!IsBotRun()) LGAutoPreset::TakeOldChoice(Settings);"), "an old file is looked at when the game starts");
			Check(Has(Old, "(FPlatformMemory::GetConstants().TotalPhysical + (512ull << 20)) >> 30") && Has(Old, "TEXT(\"HDTextures.off\")") && Has(Old, "GetActiveProfile()") && Has(Text(Src + "Private/LGPacks.cpp"), "TEXT(\"HDTextures.off\")"), "with the memory as the menu rounds it and the file that turns HD textures off");
			Check(Has(Old, "Rewrite(C.File, P::WithCap(AP::MarkOwn(C.File), MaxQuality()));") && !Has(Old, "ApplyPreset"), "it is marked, and no picture is changed by it");
			Check(Has(Old, "GetStatData(*(Saved / TEXT(\"GraphicsPreset.txt\"))).ModificationTime") && Has(Old, "GetStatData(*(Saved / TEXT(\"HDTextures.off\"))).ModificationTime") && !Has(Old, ".GetTimeStamp("), "the two files' times are the disk's own: on Android the engine's GetTimeStamp has none for a file the game wrote");
		}
		Check(Before(Own, "GWatch.bDone = true;", "Saves->ApplyPreset(To,") && Before(Own, "To = AP::Next(InUse, IsOwn(World), MaxQuality())", "Saves->ApplyPreset(To,"), "the choice is read again at the step, and the start's one step is spent");
		for (const char* Scene : { "Arin->IsCinematic()", "Arin->IsFinisherScene()", "->InCutscene()", "->FullCardUp()" })
			Check(Has(Text(Src + "Private/LGHUD.cpp"), Scene) && Has(Body(Own, "static AP::FMoment MomentOf("), Scene), std::string("a scene is what the play HUD hides its notices in: ") + Scene);
		Check(Has(Own, "Mode->AnyFoeAlive(2500.f) || ALGGameMode::GreatFightOn(World)") && Has(Own, "Arin->IsCinematic()") && Has(Own, "ELGMenuPage::Pause"), "a fight and a scene are known as the lag card knows them");
	}

	std::printf("auto-preset: %d checks, %d failed\n", Checks, Failures);
	return Failures ? 1 : 0;
}
