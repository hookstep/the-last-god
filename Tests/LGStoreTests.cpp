// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// iOS: the store rules (LGCore/LGStore) and guards on the iOS config and wiring. Run by Tests/run-tests.sh.
#include "LGCore/LGStore.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

static int GChecks = 0, GFailed = 0;
static void Check(bool bOk, const std::string& What)
{
	++GChecks;
	if (!bOk) { ++GFailed; std::printf("FAIL: %s\n", What.c_str()); }
}

static std::string ReadFile(const std::string& Path)
{
	std::ifstream F(Path);
	std::stringstream S;
	S << F.rdbuf();
	return S.str();
}

static bool Has(const std::string& Hay, const std::string& Needle) { return Hay.find(Needle) != std::string::npos; }

// the text of one ini section ("" if absent)
static std::string Section(const std::string& Ini, const std::string& Name)
{
	const std::size_t A = Ini.find("[" + Name + "]");
	if (A == std::string::npos) return std::string();
	const std::size_t B = Ini.find("\n[", A + 1);
	return Ini.substr(A, B == std::string::npos ? std::string::npos : B - A);
}

int main(int Argc, char** Argv)
{
	using LGCore::Store;
	const std::string Ue5 = Argc > 1 ? Argv[1] : ".";

	// --- menu rows per store
	{
		const auto Ios = Store::MainMenuRows(Store::EStore::AppStore);
		const auto Play = Store::MainMenuRows(Store::EStore::GooglePlay);
		const auto Desk = Store::MainMenuRows(Store::EStore::Desktop);
		// a build that sells nothing: no Shop row, no phone store named, Quit kept
		const auto NoShop = Store::MainMenuRows(Store::EStore::Desktop, true);
		Check(NoShop == std::vector<std::string>({ "Chapter Select", "Book Two", "Settings", Store::QuitRow }), "nothing sold: Chapter Select, Book Two, Settings, Quit");
		Check(Store::MainMenuRows(Store::EStore::Desktop, false) == Desk && Store::MainMenuRows(Store::EStore::GooglePlay, false) == Play && Store::MainMenuRows(Store::EStore::AppStore, false) == Ios, "main menu rows unchanged where the game sells");
		auto Contains = [](const std::vector<std::string>& V, const std::string& S) { return std::find(V.begin(), V.end(), S) != V.end(); };
		Check(!Contains(Ios, Store::RateRow), "iOS: no Rate on Google Play row");
		Check(!Contains(Ios, Store::QuitRow), "iOS: no Quit row");
		for (const std::string& R : Ios)
			Check(!Has(R, "Google") && !Has(R, "Play") && !Has(R, "Android") && !Has(R, "Quit"), "iOS row names no other store and no quit: " + R);
		Check(Ios == std::vector<std::string>({ "Chapter Select", "Book Two", "Shop", "Settings", "Rate on App Store" }), "iOS: Chapter Select, Book Two, Shop, Settings, Rate on App Store (1.0.41)");
		Check(std::string(Store::AppStoreReviewUrl) == "itms-apps://itunes.apple.com/app/id6838025166?action=write-review", "iOS rate row opens the App Store write-review page");
		Check(Has(Store::AppStoreReviewUrl, Store::AppStoreId), "review URL carries the App Store id");
		Check(Play == std::vector<std::string>({ "Chapter Select", "Book Two", "Shop", "Settings", "Rate on Google Play", "Quit" }), "Android rows (1.0.34: Book Two and Shop)");
		Check(Desk == Play, "desktop rows unchanged");
	}

	// --- version compare
	{
		Check(Store::CompareVersions("1.0.31", "1.0.32") < 0, "1.0.31 < 1.0.32");
		Check(Store::CompareVersions("1.0.100", "1.0.31") > 0, "numeric parts, not text: 1.0.100 > 1.0.31");
		Check(Store::CompareVersions("1.1", "1.1.0") == 0, "1.1 == 1.1.0");
		Check(Store::CompareVersions("1.0.31-ue-r39", "1.0.31") == 0, "suffix ignored");
		Check(Store::CompareVersions("2.0", "1.9.9") > 0, "major wins");
		Check(Store::CompareVersions("", "1.0") < 0, "empty is lowest");
		Check(Store::CompareVersions("1.0.31", "1.0.31") == 0, "equal");
	}

	// --- lookup parsing (shape of a real itunes.apple.com/lookup answer)
	{
		const std::string Live = "{\n \"resultCount\":1,\n \"results\": [\n{\"screenshotUrls\":[\"https://a/1.png\"], \"kind\":\"software\", "
			"\"features\":[\"iosUniversal\"], \"minimumOsVersion\":\"15.0\", \"trackName\":\"THE LAST GOD: Hack and Slash\", "
			"\"releaseNotes\":\"Fixes \\\"quoted\\\" things\", \"bundleId\":\"com.example.lastgod\", \"trackId\":6838025166, "
			"\"version\":\"1.0.32\", \"currentVersionReleaseDate\":\"2026-12-01T08:00:00Z\"}]\n}";
		const auto L = Store::ParseLookup(Live);
		Check(L.bFound && L.Version == "1.0.32" && L.MinimumOs == "15.0", "lookup: version and minimum iOS read");
		Check(!Store::ParseLookup("{\"resultCount\":0,\"results\": []}").bFound, "lookup: empty answer (in review / not live) = nothing");
		Check(!Store::ParseLookup("").bFound && !Store::ParseLookup("<html>502</html>").bFound, "lookup: garbage = nothing");
		Check(!Store::ParseLookup("{\"results\":[{\"bundleId\":\"com.other.app\",\"version\":\"9.9\"}]}").bFound, "lookup: another app's answer ignored");
		const auto Two = Store::ParseLookup("{\"results\":[{\"bundleId\":\"com.other.app\",\"version\":\"9.9\",\"x\":{\"version\":\"8\"}},{\"version\":\"1.0.40\",\"bundleId\":\"com.example.lastgod\"}]}");
		Check(Two.bFound && Two.Version == "1.0.40", "lookup: our object found among others, key order free");
		Check(!Store::ParseLookup("{\"results\":[{\"bundleId\":\"com.example.lastgod\",\"version\":\"1.0.4").bFound, "lookup: truncated answer = nothing");
	}

	// --- when the card shows
	{
		Store::Lookup L; L.bFound = true; L.Version = "1.0.32"; L.MinimumOs = "15.0";
		Check(Store::ShowUpdateCard(L, "1.0.31", "18.2", 5, -1), "card: newer live version shows");
		Check(!Store::ShowUpdateCard(L, "1.0.32", "18.2", 5, -1), "card: same version, no card");
		Check(!Store::ShowUpdateCard(L, "1.0.33", "18.2", 5, -1), "card: a newer local build (TestFlight) gets no card");
		Check(!Store::ShowUpdateCard(L, "", "18.2", 5, -1), "card: unknown installed version, no card");
		Store::Lookup Hi = L; Hi.MinimumOs = "19.0";
		Check(!Store::ShowUpdateCard(Hi, "1.0.31", "18.2", 5, -1), "card: not offered when this iOS cannot install it");
		Check(!Store::ShowUpdateCard(L, "1.0.31", "18.2", 6, 5) && !Store::ShowUpdateCard(L, "1.0.31", "18.2", 7, 5), "card: Not now snoozes 3 launches");
		Check(Store::ShowUpdateCard(L, "1.0.31", "18.2", 8, 5), "card: back after 3 launches");
		Store::Lookup None;
		Check(!Store::ShowUpdateCard(None, "1.0.31", "18.2", 5, -1), "card: no lookup, no card");
		Check(Has(Store::CardBody("1.0.32"), "1.0.32") && Has(Store::CardBody("1.0.32"), "App Store") && !Has(Store::CardBody("1.0.32"), "Google"), "card text names the version and the App Store");
		Check(Has(Store::AppStorePage, Store::AppStoreId) && Has(Store::LookupUrl, Store::BundleId), "card links use the real ids");
	}

	// --- wiring guards (source and config)
	{
		const std::string Src = Ue5 + "/LastGod/Source/LastGod/";
		const std::string Menu = ReadFile(Src + "Private/LGMenu.cpp");
		Check(Has(Menu, "LGCore::Store::MainMenuRows(") && !Has(Menu, "TEXT(\"Rate on Google Play\"), TEXT(\"Quit\")"), "LGMenu builds the main rows from LGCore::Store");
		const std::string Apple = ReadFile(Src + "Private/IOS/LGApple.mm");
		Check(Has(Apple, "SKStoreReviewController") && Has(Apple, "requestReviewInScene"), "LGApple.mm uses SKStoreReviewController in the active scene");
		Check(Has(Apple, "CFBundleShortVersionString"), "LGApple.mm reads the installed version from the bundle");
		const std::string Build = ReadFile(Src + "LastGod.Build.cs");
		Check(Has(Build, "UnrealTargetPlatform.IOS") && Has(Build, "\"StoreKit\""), "Build.cs links StoreKit on iOS");
		// GooglePAD stays Android-only
		const std::size_t Pad = Build.find("\"GooglePAD\"");
		const std::size_t AndroidIf = Build.find("UnrealTargetPlatform.Android");
		Check(Pad != std::string::npos && AndroidIf != std::string::npos && AndroidIf < Pad, "GooglePAD only inside the Android block");

		const std::string Engine = ReadFile(Ue5 + "/LastGod/Config/DefaultEngine.ini");
		const std::string Ios = Section(Engine, "/Script/IOSRuntimeSettings.IOSRuntimeSettings");
		Check(!Ios.empty(), "DefaultEngine.ini has an IOSRuntimeSettings section");
		Check(Has(Ios, "BundleIdentifier=com.example.lastgod"), "iOS bundle id");
		Check(Has(Ios, "VersionInfo=1.0.54"), "iOS marketing version 1.0.54 (same as Android)");
		// the Mac's Get Info version is the iOS one, whatever it is (a 1.0.44 Mac build said 1.0.43)
		{
			auto VersionOf = [](const std::string& Sec) { const size_t A = Sec.find("VersionInfo="); if (A == std::string::npos) return std::string(); const size_t B = Sec.find('\n', A); return Sec.substr(A + 12, B == std::string::npos ? std::string::npos : B - A - 12); };
			const std::string MacV = VersionOf(Section(Engine, "/Script/MacRuntimeSettings.MacRuntimeSettings")), IosV = VersionOf(Ios);
			Check(!IosV.empty() && MacV == IosV, "the Mac marketing version equals the iOS one: Mac '" + MacV + "', iOS '" + IosV + "'");
		}
		// (no sound on an iPhone with its silent switch on): the audio session plays through the ring/silent switch
		{
			const std::string Gm = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGGameMode.cpp");
			const size_t At = Gm.find("SetFeature:EAudioFeature::Playback Active:true");
			const size_t If = Gm.rfind("#if PLATFORM_IOS", At);
			Check(At != std::string::npos && If != std::string::npos && Gm.find("#endif", If) > At, "iOS asks for the Playback audio session (sound with the silent switch on)");
			const std::string Eng = ReadFile(Ue5 + "/LastGod/Config/DefaultEngine.ini");
			Check(Eng.find("bSupportsBackgroundAudio=True") == std::string::npos, "and no background-audio mode (nothing plays once the game is left)");
		}
		// Play refused a commit built on Billing 7.1.1 ("must update to at least version 8.0.0")
		const std::string Upl = ReadFile(Ue5 + "/LastGod/Source/LastGod/LastGod_UPL.xml");
		Check(!Has(Upl, "com.android.billingclient:billing:7.") && !Has(Upl, "queryPurchaseHistoryAsync"), "no Billing 7 library or removed v7 calls");
		Check(Has(Ios, "bSupportsPortraitOrientation=False") && Has(Ios, "bSupportsUpsideDownOrientation=False") && Has(Ios, "bSupportsLandscapeLeftOrientation=True") && Has(Ios, "bSupportsLandscapeRightOrientation=True"), "iOS landscape only");
		Check(Has(Ios, "bSupportsIPad=True") && Has(Ios, "bSupportsIPhone=True") && Has(Ios, "bSupportsMetal=True"), "iPhone + iPad, Metal");
		Check(Has(Ios, "bUsesNonExemptEncryption=False"), "export compliance: no non-exempt encryption");
		Check(Has(Ios, "bEnableAdvertisingIdentifier=False") && Has(Ios, "bEnableCloudKitSupport=False") && Has(Ios, "bEnableRemoteNotificationsSupport=False"), "no IDFA, CloudKit or push");
		Check(Has(Ios, "MinimumiOSVersion=") , "minimum iOS set");
		// only the camera string Apple's processing demands (ITMS-90683: engine code references the camera API), stating it is unused
		Check(Has(Ios, "NSCameraUsageDescription") && Has(Ios, "does not use the camera") && !Has(Ios, "NSMicrophoneUsageDescription") && !Has(Ios, "NSPhotoLibrary") && !Has(Ios, "NSLocation"), "privacy strings: only the required camera one, saying it is not used");
		const std::string Privacy = ReadFile(Ue5 + "/LastGod/Build/IOS/Resources/PrivacyInfo.xcprivacy");
		Check(Has(Privacy, "<key>NSPrivacyTracking</key>\n\t<false/>") && Has(Privacy, "<key>NSPrivacyTrackingDomains</key>\n\t<array/>"), "game privacy manifest: no tracking, no tracking domains");
		// the optional sign-in sends the player record (LGCore::Account::RecordJson), so the manifest is not "no data collected"
		Check(!Has(Privacy, "<key>NSPrivacyCollectedDataTypes</key>\n\t<array/>"), "game privacy manifest declares collected data (not empty)");
		for (const char* Kind : { "UserID", "PurchaseHistory", "ProductInteraction", "OtherDiagnosticData" })
			Check(Has(Privacy, std::string("NSPrivacyCollectedDataType") + Kind + "</string>"), std::string("privacy manifest declares ") + Kind);
		Check(!Has(Privacy, "<key>NSPrivacyCollectedDataTypeTracking</key>\n\t\t\t<true/>"), "no collected data type is used for tracking");
		// the anonymous usage events' random install id (LGCore/LGEvents.h): declared, not linked, analytics only
		Check(Has(Privacy, "<string>NSPrivacyCollectedDataTypeDeviceID</string>\n\t\t\t<key>NSPrivacyCollectedDataTypeLinked</key>\n\t\t\t<false/>\n\t\t\t<key>NSPrivacyCollectedDataTypeTracking</key>\n\t\t\t<false/>\n\t\t\t<key>NSPrivacyCollectedDataTypePurposes</key>\n\t\t\t<array><string>NSPrivacyCollectedDataTypePurposeAnalytics</string></array>"),
			"privacy manifest declares the anonymous install id: not linked, not tracking, analytics");
		for (const char* Api : { "UserDefaults</string>", "FileTimestamp</string>", "DiskSpace</string>", "SystemBootTime</string>" })
			Check(Has(Privacy, std::string("NSPrivacyAccessedAPICategory") + Api), std::string("required-reason API kept: ") + Api);

		const std::string Profiles = ReadFile(Ue5 + "/LastGod/Config/DefaultDeviceProfiles.ini");
		const std::string IosProf = Section(Profiles, "IOS DeviceProfile");
		Check(Has(IosProf, "TEXTUREGROUP_Character,MinLODSize=1,MaxLODSize=512") && Has(IosProf, "TEXTUREGROUP_Skybox,MinLODSize=1,MaxLODSize=1024"), "iOS cooks at the base phone texture sizes");
		Check(Has(IosProf, "r.Nanite=0") && Has(IosProf, "lg.IOSTierHD=0"), "iOS profile: mobile settings, HD tier off in the first release");
	}

	std::printf("LGStoreTests: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
