// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the Android device-profile rules in Config/DefaultDeviceProfiles.ini, run the way the engine's selector runs them
// (first rule whose every item matches; regex = search, a number compared as a number; SRC_PreviousRegexMatch = the
// last regex's first group; RAM from the config-rules variable "memory", in MB), then the chosen profile's parents (the
// project's sections, then the engine's BaseDeviceProfiles.ini) for the backbuffer scale and whether the HD textures
// are taken (LGPacks). 1.0.36 r49: the engine's own source types are read from its selector
// (AndroidDeviceProfileSelector.cpp, its "case ESourceType::SRC_..." list). An item whose source the engine does not
// read is SKIPPED there (default: continue), which made 1.0.34's "SRC_TotalPhysicalGB < 4" rule match every phone and
// sent them all to the low-end tier. This test skips such an item exactly as the engine does, and fails on any rule
// that has one.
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

namespace
{
	int Checks = 0, Failures = 0;
	void Check(bool bOk, const std::string& What) { ++Checks; if (!bOk) { ++Failures; std::printf("  FAIL [tier rules] %s\n", What.c_str()); } }
	std::string Read(const std::string& P) { std::ifstream F(P); std::stringstream S; S << F.rdbuf(); return S.str(); }

	struct FItem { std::string Src, Cmp, Match; };
	struct FRule { std::string Profile; std::vector<FItem> Items; };
	struct FSection { std::string Base; std::vector<std::string> CVars; bool bSeen = false; };

	std::string Unescape(const std::string& S) { std::string O; for (size_t I = 0; I < S.size(); ++I) { if (S[I] == '\\' && I + 1 < S.size() && S[I + 1] == '\\') { O += '\\'; ++I; } else O += S[I]; } return O; }

	// The engine's rules are not in this repository. Tests/run-tests.sh with LG_UE_DIR joins them with ours
	// (Tools/merge_phone_rules.py) and names the file in LG_PHONE_RULES. Without it only our own rules are read
	std::string RuleText(const std::string& Project, bool& bWhole)
	{
		const char* At = std::getenv("LG_PHONE_RULES");
		const std::string Whole = At ? Read(At) : std::string();
		bWhole = !Whole.empty();
		return bWhole ? Whole : Project;
	}
	// a profile of our own; the others are the engine's
	bool Ours(const std::string& Project, const std::string& Profile) { return Project.find("\n+DeviceProfileNameAndTypes=" + Profile + ",Android") != std::string::npos; }

	std::vector<FRule> Rules(const std::string& Ini)
	{
		std::vector<FRule> Out;
		std::istringstream In(Ini);
		std::string L;
		bool bIn = false;
		const std::regex Item(R"re(\(SourceType=(\w+),\s*CompareType=(\w+),\s*MatchString="((?:[^"\\]|\\.)*)"\))re");
		const std::regex Prof(R"re(Profile="([^"]+)")re");
		while (std::getline(In, L))
		{
			if (L.rfind("[", 0) == 0) bIn = L.find("AndroidDeviceProfileMatchingRules") != std::string::npos;
			if (!bIn || L.rfind("+MatchProfile=", 0) != 0) continue;
			FRule R;
			std::smatch M;
			if (std::regex_search(L, M, Prof)) R.Profile = M[1];
			for (auto It = std::sregex_iterator(L.begin(), L.end(), Item); It != std::sregex_iterator(); ++It)
				R.Items.push_back({ (*It)[1], (*It)[2], Unescape((*It)[3]) });
			Out.push_back(R);
		}
		return Out;
	}

	void Sections(const std::string& Ini, std::map<std::string, FSection>& Out, bool bOverride)
	{
		std::istringstream In(Ini);
		std::string L, Cur;
		while (std::getline(In, L))
		{
			if (L.rfind("[", 0) == 0) { Cur = L.find(" DeviceProfile]") != std::string::npos ? L.substr(1, L.find(" DeviceProfile]") - 1) : std::string(); continue; }
			if (Cur.empty()) continue;
			FSection& S = Out[Cur];
			if (L.rfind("BaseProfileName=", 0) == 0 && (bOverride || S.Base.empty())) S.Base = L.substr(16);
			if (L.rfind("+CVars=", 0) == 0) { if (bOverride) S.CVars.insert(S.CVars.begin(), L.substr(7)); else S.CVars.push_back(L.substr(7)); }
		}
	}

	bool IsNum(const std::string& S) { if (S.empty()) return false; char* E = nullptr; std::strtod(S.c_str(), &E); return E && *E == 0; }

	struct FPhone { std::string Name, Gpu; int RamGiB; int Android; bool bVulkan; };

	// the source types the engine's matcher reads (empty: the engine source was not found, every type is taken as read)
	std::vector<std::string> GEngineSources;
	bool EngineReads(const std::string& Src)
	{
		if (GEngineSources.empty()) return Src != "SRC_TotalPhysicalGB"; // (5.8 has no case for it)
		// (the ini's names are FNames: case does not matter, "SRC_GLVersion" is the engine's SRC_GlVersion)
		auto Low = [](std::string X) { for (char& C : X) C = static_cast<char>(std::tolower(static_cast<unsigned char>(C))); return X; };
		for (const std::string& S : GEngineSources) if (Low(S) == Low(Src)) return true;
		return false;
	}
	// the "memory" config-rules variable: MB as Android's ActivityManager reports them (about 92% of the marketed GiB)
	int MemoryMB(int RamGiB) { return static_cast<int>(RamGiB * 1024 * 0.92); }

	std::string Pick(const std::vector<FRule>& Rs, const FPhone& P)
	{
		const std::map<std::string, std::string> Src = { { "SRC_GpuFamily", P.Gpu }, { "SRC_AndroidVersion", std::to_string(P.Android) }, { "SRC_VulkanAvailable", P.bVulkan ? "true" : "false" },
			{ "SRC_TotalPhysicalGB", std::to_string(P.RamGiB) }, { "SRC_DeviceMake", "Xiaomi" }, { "SRC_DeviceModel", "phone" }, { "SRC_SM5Available", "false" }, { "SRC_GLVersion", "OpenGL ES 3.2 V@0502.0" }, { "SRC_GlVersion", "OpenGL ES 3.2" } };
		const std::map<std::string, std::string> Vars = { { "memory", std::to_string(MemoryMB(P.RamGiB)) } };
		for (const FRule& R : Rs)
		{
			std::string Prev;
			bool bAll = true;
			for (const FItem& I0 : R.Items)
			{
				FItem I = I0;
				std::string S;
				// as the engine: a source it does not read is skipped (the item counts as matched)
				if (!EngineReads(I.Src)) continue;
				if (I.Src == "SRC_PreviousRegexMatch") S = Prev;
				else if (I.Src == "SRC_ConfigRuleVar")
				{
					const size_t Bar = I.Match.find('|');
					if (Bar != std::string::npos) { auto It = Vars.find(I.Match.substr(0, Bar)); S = It == Vars.end() ? std::string() : It->second; I.Match = I.Match.substr(Bar + 1); }
				}
				else if (auto It = Src.find(I.Src); It != Src.end()) S = It->second;
				bool bOk = false;
				const bool bNum = IsNum(S) && IsNum(I.Match);
				const double A = bNum ? std::atof(S.c_str()) : 0.0, B = bNum ? std::atof(I.Match.c_str()) : 0.0;
				if (I.Cmp == "CMP_Regex") { std::smatch M; bOk = std::regex_search(S, M, std::regex(I.Match)); if (bOk && M.size() > 1) Prev = M[1]; }
				else if (I.Cmp == "CMP_Equal") bOk = S == I.Match;
				else if (I.Cmp == "CMP_NotEqual") bOk = S != I.Match;
				else if (I.Cmp == "CMP_Less") bOk = bNum ? A < B : S < I.Match;
				else if (I.Cmp == "CMP_LessEqual") bOk = bNum ? A <= B : S <= I.Match;
				else if (I.Cmp == "CMP_Greater") bOk = bNum ? A > B : S > I.Match;
				else if (I.Cmp == "CMP_GreaterEqual") bOk = bNum ? A >= B : S >= I.Match;
				if (!bOk) { bAll = false; break; }
			}
			if (bAll) return R.Profile;
		}
		return "Android_Default";
	}
}

int main(int Argc, char** Argv)
{
	const std::string Ue5 = Argc > 1 ? Argv[1] : ".";
	const std::string Engine = Argc > 2 ? Argv[2] : "";
	const std::string Project = Read(Ue5 + "/LastGod/Config/DefaultDeviceProfiles.ini");
	bool bWhole = false;
	const std::string RuleIni = RuleText(Project, bWhole);
	const std::vector<FRule> Rs = Rules(RuleIni);
	Check(Rs.size() > (bWhole ? 40u : 10u), "the matching rules read (" + std::to_string(Rs.size()) + ")");
	if (bWhole)
	{
		std::istringstream In(Project);
		for (std::string L; std::getline(In, L);) if (L.rfind("+MatchProfile=", 0) == 0) Check(RuleIni.find("\n" + L + "\n") != std::string::npos, "a rule of ours is in the joined list: " + L.substr(0, 60));
	}
	else std::printf("  (no engine folder: only our own %zu rules are read, the phones that take one of the engine's are left out)\n", Rs.size());
	{
		// the engine's selector: which source types its matcher has a case for
		const std::string Sel = Read(Engine.substr(0, Engine.rfind("/Config/")) + "/Plugins/Runtime/AndroidDeviceProfileSelector/Source/AndroidDeviceProfileSelector/Private/AndroidDeviceProfileSelector.cpp");
		const std::regex Case(R"re(case ESourceType::(SRC_\w+))re");
		for (auto It = std::sregex_iterator(Sel.begin(), Sel.end(), Case); It != std::sregex_iterator(); ++It) GEngineSources.push_back((*It)[1]);
		if (!Sel.empty()) Check(GEngineSources.size() > 8, "the engine selector's source types read (" + std::to_string(GEngineSources.size()) + ")");
		else std::printf("  (engine AndroidDeviceProfileSelector.cpp not found: SRC_TotalPhysicalGB taken as unread)\n");
		int Unread = 0;
		for (const FRule& R : Rs)
			for (const FItem& I : R.Items)
				if (!EngineReads(I.Src)) { ++Unread; Check(false, "rule for " + R.Profile + " uses " + I.Src + ", which the engine's selector does not read (the item is skipped: the rule matches every phone)"); }
		Check(Unread == 0, "every rule item is one the engine reads");
	}
	std::map<std::string, FSection> Secs;
	Sections(Read(Engine), Secs, false);
	const bool bEngine = bWhole && Secs.size() > 10;
	Sections(Project, Secs, true);
	auto Chain = [&](const std::string& P) { std::vector<std::string> C; std::string X = P; for (int G = 0; G < 16 && !X.empty(); ++G) { C.push_back(X); auto It = Secs.find(X); X = It == Secs.end() ? (X == "Android" ? "" : "Android") : It->second.Base; if (X == C.back()) break; } return C; };
	auto HD = [&](const std::string& P) { for (const std::string& X : Chain(P)) if (X == "Android_High" || X == "Android_Epic" || X == "Android_LowEnd_HD_Vulkan") return true; return false; };
	auto Scale = [&](const std::string& P) { for (const std::string& X : Chain(P)) if (auto It = Secs.find(X); It != Secs.end()) for (const std::string& V : It->second.CVars) if (V.rfind("r.MobileContentScaleFactor=", 0) == 0) return std::atof(V.c_str() + 27); return 1.0; };

	struct FWant { FPhone P; bool bGood; std::string Profile; };
	const FWant Phones[] = {
		{ { "Redmi Note 14 5G (Dimensity 7025, IMG BXM-8-256, 8 GB)", "PowerVR B-Series BXM-8-256", 8, 14, true }, false, "Android_PowerVR_BSeries" },
		{ { "Redmi Note 14 4G (Helio G99, Mali-G57 MC2, 6 GB)", "Mali-G57 MC2", 6, 14, true }, true, "Android_LowEnd_HD_Vulkan" },
		{ { "Snapdragon 7s Gen 2 (Adreno 710, 8 GB)", "Adreno (TM) 710", 8, 14, true }, true, "" },
		{ { "Dimensity 7300 (Mali-G615 MC2, 8 GB)", "Mali-G615 MC2", 8, 14, true }, true, "Android_Good_Vulkan" },
		{ { "Exynos 1380 (Mali-G68 MP5, 8 GB)", "Mali-G68 MP5", 8, 14, true }, true, "Android_Good_Vulkan" },
		{ { "Redmi Note 14 Pro (Dimensity 7300-Ultra, Mali-G615 MC2, 8 GB, Android 14)", "Mali-G615 MC2", 8, 14, true }, true, "Android_Good_Vulkan" },
		{ { "Redmi Note 14 Pro (Dimensity 7300-Ultra, Mali-G615 MC2, 12 GB, Android 15)", "Mali-G615 MC2", 12, 15, true }, true, "Android_Good_Vulkan" },
		{ { "a future GPU (unknown string, 8 GB)", "Zentra Photon X1", 8, 15, true }, true, "Android_Good_Vulkan" },
		{ { "Xclipse 540 (Exynos 1580, 8 GB)", "Samsung Xclipse 540", 8, 15, true }, true, "Android_Good_Vulkan" },
		{ { "a 3 GB Mali-G52 phone (Android 12)", "Mali-G52 MC2", 3, 12, true }, false, "Android_LowEnd_MaliG5x" },
		// every Bifrost Mali on OpenGL ES, whatever its Android version
		{ { "a 4 GB Mali-G52 phone (Android 13)", "Mali-G52 MC2", 4, 13, true }, false, "Android_LowEnd_MaliG5x" },
		{ { "vivo Y22 (Helio G85, Mali-G52 MC2, 4 GB, Android 14)", "Mali-G52 MC2", 4, 14, true }, false, "Android_LowEnd_MaliG5x" },
		{ { "a 6 GB Mali-G52 phone (Android 16)", "Mali-G52 MC2", 6, 16, true }, false, "Android_LowEnd_MaliG5x" },
		{ { "Snapdragon 4 Gen 2 (Adreno 613, 6 GB)", "Adreno (TM) 613", 6, 14, true }, false, "Android_LowEnd_Vulkan" },
		{ { "a 3 GB phone with a good GPU", "Mali-G68 MP4", 3, 13, true }, false, "Android_LowEnd_Vulkan" },
		{ { "Mali-G31 (4 GB)", "Mali-G31 MP2", 4, 11, true }, false, "Android_LowEnd_MaliG5x" },
		// a 10.95" tablet
		{ { "Lenovo TB336ZU tablet (Mali-G57 MC2, 8 GB, Android 16)", "Mali-G57 MC2", 8, 16, true }, true, "Android_LowEnd_HD_Vulkan" },
		// a 4 GB Mali-G57 phone takes the plain low-end tier (0.7 backbuffer, base textures)
		{ { "a 4 GB Mali-G57 phone (Android 13)", "Mali-G57 MC2", 4, 13, true }, false, "Android_LowEnd_Vulkan" },
		{ { "a 4 GB Snapdragon 7s Gen 2 (Adreno 710)", "Adreno (TM) 710", 4, 14, true }, true, "" },
		// Mali-G72 on Android 12 or older runs OpenGL ES
		{ { "Samsung Galaxy A50s (Exynos 9611, Mali-G72 MP3, 4 GB, Android 11)", "Mali-G72 MP3", 4, 11, true }, false, "Android_Mali_G72" },
		// the G72 and G76 on OpenGL ES on every Android version, in the engine's own tier (G72 Mid, G76 High); under 3.3 GB the
		// low-end tier, on OpenGL ES (the memory rules would have sent them to Vulkan)
		{ { "a Mali-G72 phone on Android 13", "Mali-G72 MP3", 4, 13, true }, false, "Android_Mali_G72" },
		{ { "a 3 GB Mali-G72 phone (Android 11)", "Mali-G72 MP3", 3, 11, true }, false, "Android_LowEnd_MaliG5x" },
		{ { "Redmi Note 8 Pro (Helio G90T, Mali-G76 MC4, 6 GB, Android 11)", "Mali-G76 MC4", 6, 11, true }, true, "Android_Mali_G76" },
		{ { "vivo V2059 (Helio G95, Mali-G76 MC4, 8 GB, Android 13)", "Mali-G76 MC4", 8, 13, true }, true, "Android_Mali_G76" },
		{ { "realme narzo 20 Pro (Helio G95, Mali-G76 MC4, 6 GB, Android 12)", "Mali-G76 MC4", 6, 12, true }, true, "Android_Mali_G76" },
		{ { "a 3 GB Mali-G76 phone (Android 12)", "Mali-G76 MC4", 3, 12, true }, false, "Android_LowEnd_MaliG5x" },
		{ { "a Mali-G71 phone (Android 10)", "Mali-G71 MP2", 4, 10, true }, false, "Android_Mali_G71" },
	};
	for (const FWant& W : Phones)
	{
		const std::string P = Pick(Rs, W.P);
		if (!W.Profile.empty() && (bWhole || Ours(Project, W.Profile))) Check(P == W.Profile, W.P.Name + ": " + P + " (want " + W.Profile + ")");
		if (!bEngine) continue;
		const bool bHD = HD(P);
		const double S = Scale(P);
		// (the Mali-G57 HD tier draws a 0.75 backbuffer for 27+ fps; every other good phone the full one)
		Check(W.bGood ? bHD && S >= (P == "Android_LowEnd_HD_Vulkan" ? 0.75 : 1.0) : !bHD, W.P.Name + ": " + P + (bHD ? ", HD" : ", base textures") + ", backbuffer " + std::to_string(S));
	}
	// occlusion feedback off on every Android profile (it culled the foes in view on a Mali-G57)
	{
		const size_t At = Project.find("[Android DeviceProfile]");
		const size_t End = Project.find("\n[", At + 5);
		Check(At != std::string::npos && Project.find("+CVars=r.OcclusionFeedback.Enable=0", At) < End, "the Android profile turns occlusion feedback off (it hid the foes on a Mali-G57)");
		Check(Project.find("+CVars=r.OcclusionFeedback.Enable=1") == std::string::npos, "no profile turns occlusion feedback back on");
	}
	// (the armoured foes unseen on the Mali-G57 for 10-28 s: the PSO precache held their bodies' proxies back): a foe's
	// body is a ULGFoeMeshComponent that makes no precache request of its own (lg.FoeWaitForPSOs 0), and every foe body is
	// warmed in the first seconds of play
	{
		const std::string Enemy = Read(Ue5 + "/LastGod/Source/LastGod/Private/LGEnemy.cpp");
		const std::string Mode = Read(Ue5 + "/LastGod/Source/LastGod/Private/LGGameMode.cpp");
		Check(Enemy.find("SetDefaultSubobjectClass<ULGFoeMeshComponent>(ACharacter::MeshComponentName)") != std::string::npos, "a foe's body is a ULGFoeMeshComponent");
		Check(Enemy.find("CVarFoeWaitForPSOs(TEXT(\"lg.FoeWaitForPSOs\"), 0,") != std::string::npos, "a foe's body does not wait for its PSOs by default (lg.FoeWaitForPSOs 0)");
		// (now only the part's own looks, under the loading gate, their PSOs compiled in the background)
		Check(Mode.find("Hud->IsLoadingGateUp()) WarmFoeBodiesUnderGate();") != std::string::npos && Read(Ue5 + "/LastGod/Source/LastGod/Private/LGHUD.cpp").find("Mode->WarmFoeBodiesUnderGate();") != std::string::npos, "each map warms its own foe bodies behind its loading screen, once the map's pipelines are done");
		Check(Mode.find("Stage == ELGStage::Arrival && Now - LastFoeWarmAt > 90.0)") != std::string::npos, "the walk to the well warms the foe bodies again once the last warming is 90 s old");
		Check(Mode.find("LGCore::FoeLooksOfPart(Chapter, TCHAR_TO_UTF8(*Text), false)") != std::string::npos, "the looks warmed are the part's (LGCore::FoeLooksOfPart: Tests/LGBenchTests.cpp checks them)");
		{
			const size_t A = Mode.find("void ALGGameMode::WarmFoeBodies()\n{"), B = Mode.find("int32 ALGGameMode::WarmFoeBodiesUnderGate(int32 Step)");
			Check(A != std::string::npos && B != std::string::npos && Mode.substr(A, B - A).find("Dress(") == std::string::npos && Mode.substr(A, B - A).find("SpawnActor") == std::string::npos,
				"play dresses no foe body (its tick only removes the warmed ones)");
		}
		{
			// the garbage collector unloaded the looks once the warmed bodies were gone, and the first foe loaded them
			// again
			const std::string Gmh = Read(Ue5 + "/LastGod/Source/LastGod/Public/LGGameMode.h");
			Check(Gmh.find("UPROPERTY(Transient) TArray<TObjectPtr<UObject>> WarmKeep;") != std::string::npos && Mode.find("TEXT(\"lg.WarmKeep\"), 1,") != std::string::npos,
				"1.0.43: the warmed looks' assets are held for the map's life (UPROPERTY WarmKeep), on by default (lg.WarmKeep 1)");
			Check(Mode.find("if (IsValid(A)) { KeepWarmAssets(A); A->Destroy(); }") != std::string::npos && Mode.find("if (O->IsAsset() || O->IsA<UClass>()) WarmKeep.AddUnique(O);") != std::string::npos && Mode.find("MI ? MI->Parent.Get() : nullptr") != std::string::npos,
				"1.0.43: a warmed body's mesh, anim class and materials (up the parent chain) are kept before it is removed");
			Check(Mode.find("KeepWarmAsset(Sys);") != std::string::npos, "1.0.43: Arin's warmed effect systems are kept too");
		}
		const std::string Hud = Read(Ue5 + "/LastGod/Source/LastGod/Private/LGHUD.cpp");
		Check(Hud.find("BackgroundPSOs") == std::string::npos && Hud.find("GateTime >= FMath::Max(BodiesCap, BodiesAt + 0.5f)") != std::string::npos, "the gate waits for the map's pipelines in full, the bodies' up to lg.GateBodiesCap s of loading (left to the background, the map's own ran a fight at 44 ms for 16 s)");
		Check(Hud.find("CVarGateCap(TEXT(\"lg.GateCap\"), 25.f,") != std::string::npos && Hud.find("GateCap = FMath::Max(1.f, CVarGateCap.GetValueOnGameThread());\n\tFParse::Value(LGLaunch::Line(), TEXT(\"devGateCap=\"), GateCap);") != std::string::npos,
			"1.0.50: the gate gives up at 25 s (no profile gives it longer: LGWeakPhonesTests.cpp), the command line has the last word");
		Check(Hud.find("CVarGateBodiesCap(TEXT(\"lg.GateBodiesCap\"), 30.f,") != std::string::npos, "1.0.50: the bodies' own limit is 30 s by default, as before");
		Check(Hud.find("IsMenuBackdrop() ? CVarGateBodiesCapTitle.GetValueOnGameThread() : CVarGateBodiesCap.GetValueOnGameThread()") != std::string::npos && Hud.find("TEXT(\"lg.GateBodiesCapTitle\"), 6.5f") != std::string::npos, "1.0.42: the title screen waits 6.5 s for the bodies (no 25 s menu over the loading streaks), a play load the full lg.GateBodiesCap");
	}
	if (bEngine)
	{
		auto CVar = [&](const std::string& P, const std::string& Name) { for (const std::string& X : Chain(P)) if (auto It = Secs.find(X); It != Secs.end()) for (const std::string& V : It->second.CVars) if (V.rfind(Name + "=", 0) == 0) return V.substr(Name.size() + 1); return std::string(); };
		// every Bifrost Mali (G31, G51, G52, G71, G72, G76) runs OpenGL ES whatever its Android version and memory: the
		// profile each one gets turns Vulkan off. Every Valhall Mali (G57, G68, G77, G78, G6xx, G7xx) keeps Vulkan
		for (const char* G : { "Mali-G31 MP2", "Mali-G51 MP4", "Mali-G52 MC2", "Mali-G52 MP1", "Mali-G52", "Mali-G71 MP2", "Mali-G72 MP3", "Mali-G72 MP12", "Mali-G76 MC4", "Mali-G76 MP10" })
			for (int Android = 10; Android <= 16; ++Android)
				for (int Ram : { 2, 3, 4, 6, 8, 12 })
				{
					const std::string P = Pick(Rs, { G, G, Ram, Android, true });
					Check(CVar(P, "r.Android.DisableVulkanSupport") == "1", std::string("1.0.46: OpenGL ES on a Bifrost ") + G + ", Android " + std::to_string(Android) + ", " + std::to_string(Ram) + " GB (" + P + ")");
				}
		for (const char* G : { "Mali-G57 MC2", "Mali-G57 MC3", "Mali-G68 MP5", "Mali-G77 MC9", "Mali-G78 MP14", "Mali-G610 MC6", "Mali-G615 MC2", "Mali-G710 MC10" })
			for (int Ram : { 3, 4, 8 })
			{
				const std::string P = Pick(Rs, { G, G, Ram, 14, true });
				Check(CVar(P, "r.Android.DisableVulkanSupport") == "0", std::string("1.0.46: Vulkan kept on a Valhall ") + G + ", " + std::to_string(Ram) + " GB (" + P + ")");
				// (the engine's default for Android is the chunked cache on: an empty value is that default)
				Check(CVar(P, "r.Vulkan.UseChunkedPSOCache") != "0", std::string("1.0.46: the chunked PSO cache on a Valhall ") + G + ", " + std::to_string(Ram) + " GB (" + P + ")");
			}
		// (the main thread in onSurfaceDestroyed, the render thread waiting inside the PowerVR Vulkan driver,
		// vulkan.sp9863a.so): the PowerVR Rogue families the engine keeps on OpenGL ES (G6xxx, GT7xxx, GE8xxx: no
		// Vulkan profile in BaseDeviceProfiles.ini) stay on OpenGL ES under 3.3 GB too, where the project's low-RAM
		// rule had sent every Vulkan phone to Vulkan. The Rogue GM9xxx and the C/D-Series, which the engine runs on
		// Vulkan, keep Vulkan (the B-Series now: no, see below)
		for (const char* G : { "PowerVR Rogue GE8322", "PowerVR Rogue GE8320", "PowerVR Rogue GE8100", "PowerVR Rogue GT7600 Plus", "PowerVR Rogue G6200" })
			for (int Android = 10; Android <= 16; ++Android)
				for (int Ram : { 2, 3, 4, 6 })
				{
					const std::string P = Pick(Rs, { G, G, Ram, Android, true });
					Check(CVar(P, "r.Android.DisableVulkanSupport") == "1", std::string("1.0.47: OpenGL ES on a ") + G + ", Android " + std::to_string(Android) + ", " + std::to_string(Ram) + " GB (" + P + ")");
				}
		Check(Pick(Rs, { "Itel A70 (3 GB)", "PowerVR Rogue GE8322", 3, 13, true }) == "Android_LowEnd_PowerVR", "1.0.47: the Itel A70 (PowerVR Rogue GE8322, 3 GB, Android 13) takes the OpenGL ES low-end tier (" + Pick(Rs, { "Itel A70 (3 GB)", "PowerVR Rogue GE8322", 3, 13, true }) + ")");
		for (const char* G : { "PowerVR Rogue GM9446", "PowerVR D-Series DXT-48-1536" })
			for (int Ram : { 3, 8 })
			{
				const std::string P = Pick(Rs, { G, G, Ram, 14, true });
				Check(CVar(P, "r.Android.DisableVulkanSupport") == "0", std::string("1.0.47: Vulkan kept on a ") + G + ", " + std::to_string(Ram) + " GB (" + P + ")");
			}
		// The B-Series (BXM) draws with OpenGL ES, on the middle tier, with the culling off as every PowerVR phone on
		// OpenGL ES; under 3.3 GB on the low end's PowerVR profile. No other chip moves
		{
			const std::string Own = "Android_PowerVR_BSeries";
			for (const char* G : { "PowerVR B-Series BXM-8-256", "PowerVR B-Series BXM-4-64", "PowerVR B-Series BXT-32-1024", "PowerVR B-Series BXE-4-32" })
				for (int Android = 10; Android <= 16; ++Android)
					for (int Ram : { 2, 3, 4, 6, 8, 12 })
						for (bool bVulkan : { true, false })
						{
							const std::string P = Pick(Rs, { G, G, Ram, Android, bVulkan });
							const std::string Name = std::string(G) + ", Android " + std::to_string(Android) + ", " + std::to_string(Ram) + " GB (" + P + ")";
							Check(P == (Ram < 4 ? "Android_LowEnd_PowerVR" : Own), "it stood still: its own profile on a " + Name);
							Check(CVar(P, "r.Android.DisableVulkanSupport") == "1", "it stood still: OpenGL ES on a " + Name);
							Check(CVar(P, "r.CullInstances") == "0" && CVar(P, "r.Forward.LightLinkedListCulling") == "0", "the compute programs its driver may refuse stay small on a " + Name);
							Check(!CVar(P, "lg.FoeMinLOD").empty() && CVar(P, "lg.FoeMinLOD") != "0" && !CVar(P, "lg.FoeShadowMax").empty(), "the raid's lighter foes on a " + Name);
						}
			// it is the middle tier and two lines more
			Check(Project.find("[" + Own + " DeviceProfile]\nDeviceType=Android\nBaseProfileName=Android_Mid\n+CVars=r.Android.DisableVulkanSupport=1\n+CVars=r.CullInstances=0\n") != std::string::npos, "" + Own + " is Android_Mid and two lines more");
			Check(Project.find("+DeviceProfileNameAndTypes=" + Own + ",Android\n") != std::string::npos, "the selector knows its name");
			for (const char* V : { "r.MobileContentScaleFactor", "r.MaterialQualityLevel", "lg.FoeMinLOD", "lg.FoeNearMax", "lg.FoeFarLOD", "lg.CullShare", "lg.QualityCap", "sg.ShadowQuality" })
				Check(CVar(Own, V) == CVar("Android_Mid", V), std::string("") + V + " as on the middle tier (" + CVar(Own, V) + ")");
			for (const char* G : { "PowerVR C-Series CXT-48-1536", "PowerVR D-Series DXT-48-1536", "Mali-G57 MC2", "Mali-G68 MP5", "Mali-G615 MC2", "Adreno (TM) 710", "Samsung Xclipse 540", "Zentra Photon X1" })
				Check(Pick(Rs, { G, G, 8, 14, true }) != Own && CVar(Pick(Rs, { G, G, 8, 14, true }), "r.Android.DisableVulkanSupport") == "0", std::string("Vulkan as before on a ") + G + " (" + Pick(Rs, { G, G, 8, 14, true }) + ")");
		}
		// the PowerVR Rogue phones on OpenGL ES (G6xxx, GT7xxx, GE8xxx, any memory, any Android) turn the instance
		// culling off, with which our copy of the engine's shader needs 8 storage slots, as many as their driver gives
		// a compute program (Tests/instance_culling_test.py). Exactly five profiles say so.
		{
			const std::map<std::string, std::string> Four = { { "Android_LowEnd_PowerVR", "0" }, { "Android_PowerVR_G6xxx", "0" }, { "Android_PowerVR_GT7xxx", "0" }, { "Android_PowerVR_GE8xxx", "0" }, { "Android_PowerVR_BSeries", "0" } };
			std::map<std::string, std::string> Got;
			std::string Who;
			for (const auto& Sec : Secs)
				for (const std::string& Line : Sec.second.CVars)
				{
					if (Line.rfind("r.CullInstances=", 0) == 0) { Got[Sec.first] += Line.substr(16); Who += " " + Sec.first + " " + Line; }
					// (what would take the 8 slots away again, or send our shader to the wrong list of items)
					for (const char* V : { "r.InstanceCulling.", "lg.Tether.NoInstancing=" })
						Check(Line.rfind(V, 0) != 0, "1.0.52: no profile sets " + Line + " (" + Sec.first + ")");
					Check(Line.rfind("r.Forward.LightLinkedListCulling=", 0) != 0 || Line == "r.Forward.LightLinkedListCulling=0" || Sec.first.rfind("Android", 0) != 0, "1.0.52: " + Sec.first + " keeps the light grid's small shader (" + Line + ")");
				}
			Check(Got == Four, "1.0.52: r.CullInstances=0 in the four PowerVR Rogue profiles and the B-Series one, and in no other (found" + Who + ")");
			Check(Project.find("r.CullInstances") != std::string::npos && Read(Ue5 + "/LastGod/Config/DefaultEngine.ini").find("CullInstances") == std::string::npos, "1.0.52: and not for every phone in DefaultEngine.ini");
			const std::string Small = "Android_LowEnd_PowerVR";
			for (const char* G : { "PowerVR Rogue GE8320", "PowerVR Rogue GE8322", "PowerVR Rogue GE8300", "PowerVR Rogue GE8100", "PowerVR Rogue GT7600 Plus", "PowerVR Rogue G6200" })
				for (int Android = 10; Android <= 16; ++Android)
					for (int Ram : { 2, 3, 4, 6, 8 })
					{
						const std::string P = Pick(Rs, { G, G, Ram, Android, true });
						const std::string Name = std::string(G) + ", Android " + std::to_string(Android) + ", " + std::to_string(Ram) + " GB (" + P + ")";
						Check((P == Small) == (Ram < 4) && Four.count(P) != 0, "1.0.52: its own PowerVR profile on a " + Name);
						Check(CVar(P, "r.CullInstances") == "0" && CVar(P, "r.Android.DisableVulkanSupport") == "1", "1.0.52: culling off and OpenGL ES on a " + Name);
						Check(CVar(P, "r.Forward.LightLinkedListCulling") == "0", "1.0.52: the light grid's small shader on a " + Name);
					}
			Check(Pick(Rs, { "Galaxy A03s (Helio P35, PowerVR Rogue GE8320, 3 GB, Android 13)", "PowerVR Rogue GE8320", 3, 13, true }) == Small, "1.0.52: the Galaxy A03s takes Android_LowEnd_PowerVR");
			// every other chip keeps the culling: also the PowerVR ones the engine runs on Vulkan, and the plain low end
			for (const char* G : { "Mali-G31 MP2", "Mali-G52 MC2", "Mali-G57 MC2", "Mali-G72 MP3", "Mali-G76 MC4", "Mali-T830", "Mali-G68 MP5", "Mali-G710 MC10", "Adreno (TM) 506", "Adreno (TM) 610", "Adreno (TM) 740", "PowerVR Rogue GM9446", "PowerVR D-Series DXT-48-1536", "Samsung Xclipse 540" })
				for (int Ram : { 2, 3, 4, 8 })
					for (bool bVulkan : { false, true })
					{
						const std::string P = Pick(Rs, { G, G, Ram, 13, bVulkan });
						Check(CVar(P, "r.CullInstances").empty(), std::string("1.0.52: the culling as it was on a ") + G + ", " + std::to_string(Ram) + " GB (" + P + ")");
					}
			// the small one is Android_LowEnd, this line, and now the weakest group's lighter picture exactly these
			// lines in this order, not FURY behind the loading screen; nobody stands on it, and whatever else any
			// profile above it sets is the same on both
			const std::vector<std::string> Lighter = { "lg.FoeMinLOD=2", "lg.FoeCloth=0", "lg.CullShare=6", "lg.PlayScreenScale=0.86", "lg.FoeFarLOD=3", "r.SkyLight.RealTimeReflectionCapture=0", "r.pso.PrecompileThreadPoolSizeMax=3", "r.FreeSkeletalMeshBuffers=1" };
			const size_t At = Project.find("[" + Small + " DeviceProfile]\n");
			std::istringstream Section(At == std::string::npos ? std::string() : Project.substr(At, Project.find("\n[", At) - At));
			std::string Own, OwnLine, Wanted = "[" + Small + " DeviceProfile]\nDeviceType=Android\nBaseProfileName=Android_LowEnd\n+CVars=r.CullInstances=0\n";
			while (std::getline(Section, OwnLine)) if (!OwnLine.empty() && OwnLine[0] != ';') Own += OwnLine + "\n";
			for (const std::string& L : Lighter) Wanted += "+CVars=" + L + "\n";
			Check(Own == Wanted, "" + Small + " is Android_LowEnd, the culling off and the eight lighter lines, nothing else (found " + Own + ")");
			for (const std::string& L : Lighter) Check(CVar(Small, L.substr(0, L.find('='))) == L.substr(L.find('=') + 1) && CVar("Android_LowEnd_MaliG5x", L.substr(0, L.find('='))) == L.substr(L.find('=') + 1), "" + L + " on both of the weakest profiles");
			for (const char* V : { "lg.WarmFury", "lg.GateDrawSeconds" }) Check(CVar(Small, V).empty(), std::string("no ") + V + " where a program takes over a second to build");
			Check(Project.find("[" + Small + " DeviceProfile]", At + 1) == std::string::npos && Project.find("+DeviceProfileNameAndTypes=" + Small + ",Android\n") != std::string::npos, "1.0.52: it stands there once, and the selector knows its name");
			int Same = 0;
			for (const std::string& X : Chain("Android_LowEnd"))
				for (const std::string& V : Secs[X].CVars)
				{
					const std::string Name = V.substr(0, V.find('='));
					if (std::any_of(Lighter.begin(), Lighter.end(), [&Name](const std::string& L) { return L.rfind(Name + "=", 0) == 0; })) continue;
					Check(CVar(Small, Name) == CVar("Android_LowEnd", Name), "1.0.52: " + Name + " as on Android_LowEnd");
					++Same;
				}
			Check(Same > 60, "1.0.52: the low end's settings were compared (" + std::to_string(Same) + ")");
			for (const auto& Sec : Secs) Check(Sec.second.Base != Small, "1.0.52: no profile stands on " + Small + " (" + Sec.first + ")");
		}
		for (const char* P : { "Android_LowEnd_MaliG5x", "Android_Mali_G71", "Android_Mali_G72", "Android_Mali_G76" })
			Check(CVar(P, "r.Android.DisableVulkanSupport") == "1", std::string("1.0.46: OpenGL ES on ") + P);
		for (const char* P : { "Android_Good_Vulkan", "Android_LowEnd_HD_Vulkan", "Android_LowEnd_Vulkan", "Android_Adreno7xx_Vulkan", "Android_Mali_G710_Vulkan" })
			Check(CVar(P, "r.Android.DisableVulkanSupport") == "0", std::string("Vulkan kept on ") + P);
		// (the tablet's 25 s loading screen into every fight map, every start): the tiers the project defines keep their
		// precached pipelines on disk between starts (the chunked PSO cache, the engine's Android default), and the PSO file cache
		// stays on beside it for the bundled cache
		for (const char* P : { "Android_LowEnd_Vulkan", "Android_LowEnd_HD_Vulkan", "Android_Good_Vulkan" })
			Check(CVar(P, "r.Vulkan.UseChunkedPSOCache") == "1", std::string("1.0.46: the chunked PSO cache on ") + P);
		Check(Project.find("UseChunkedPSOCache=0") == std::string::npos, "1.0.46: no profile turns the chunked PSO cache off");
		Check(CVar("Android", "r.Vulkan.EnablePSOFileCacheWhenPrecachingActive") == "1", "the bundled PSO cache is still precompiled (the PSO file cache on beside precaching)");
		// the Vulkan variants of the crash-era profiles are gone (nothing selects them)
		for (const char* P : { "Android_LowEnd_MaliG5x_Vulkan", "Android_Mali_G72_Vulkan", "Android_Mali_G76_Vulkan" })
		{
			bool bRule = false;
			for (const FRule& R : Rs) bRule = bRule || R.Profile == P;
			Check(!bRule, std::string("1.0.46: no rule picks ") + P);
		}
		// the profiles the crash rule leaves alone keep the engine's chunked cache and thread count (no frame-time or load change)
		for (const char* P : { "Android_Mali_G77_Vulkan", "Android_Mali_G78_Vulkan", "Android_Mali_G710_Vulkan", "Android_Adreno7xx_Vulkan" })
			Check(CVar(P, "r.pso.PrecompileThreadPoolSizeMax").empty(), std::string("no compile-thread cap on ") + P);
	}
	// the game thread never mounts a chapter pack from the packs' ticker while a PSO compiles, and a chapter's assets
	// load asynchronously under the loading gate instead of synchronously in StartPlay; each behind its own switch
	{
		const std::string Packs = Read(Ue5 + "/LastGod/Source/LastGod/Private/LGPacks.cpp");
		const std::string Chap = Read(Ue5 + "/LastGod/Source/LastGod/Private/LGChapter.cpp");
		const std::string Hud = Read(Ue5 + "/LastGod/Source/LastGod/Private/LGHUD.cpp");
		Check(Packs.find("== Tier::EPack::Completed && (CVarPackMountWaitPSOs.GetValueOnGameThread() == 0 || !PSOsBusy())) MountChunk(C);") != std::string::npos
			&& Packs.find("FShaderPipelineCache::NumPrecompilesRemaining() > 0 || PipelineStateCache::NumActivePrecacheRequests() > 0") != std::string::npos
			&& Packs.find("TEXT(\"lg.PackMountWaitPSOs\"), 1,") != std::string::npos, "1.0.45: the packs' ticker mounts a finished pack only while no PSO compiles (lg.PackMountWaitPSOs 1)");
		// when its map opens, a pack on the phone that the ticker held back waits for the PSO compiles under the gate
		// (LGCore::Tier::MountNow, MountWaitSeconds at most) before PrepareMap mounts it; one already mounted opens at once
		{
			const size_t Prep = Packs.find("bool PrepareMap(const FString& MapPath, FString& OutLine)");
			const size_t Mounted = Packs.find("if (Chunk == 0 || !GStarted || GMountedChunks.Contains(Chunk)) return true;", Prep == std::string::npos ? 0 : Prep);
			const size_t Wait = Packs.find("if (!Tier::MountNow(CVarPackMountWaitPSOs.GetValueOnGameThread() != 0, PSOsBusy(), T - GMountWaitFrom))", Prep == std::string::npos ? 0 : Prep);
			const size_t Mount = Packs.find("if (MountChunk(Chunk)) return true;", Prep == std::string::npos ? 0 : Prep);
			const size_t OnPhone = Packs.find("if (ChunkOnPhone(Chunk))", Prep == std::string::npos ? 0 : Prep);
			Check(Prep != std::string::npos && Mounted != std::string::npos && OnPhone != std::string::npos && Wait != std::string::npos && Mount != std::string::npos && Mounted < OnPhone && OnPhone < Wait && Wait < Mount,
				"1.0.45: PrepareMap waits for the PSO compiles (capped) before it mounts a pack on the phone; a mounted one opens at once");
			Check(Packs.find("OutLine = UTF8_TO_TCHAR(Tier::PreparingLine(Label).c_str());") != std::string::npos && Packs.find("T - GMountWaitLast > 3.0") != std::string::npos,
				"the gate says the chapter is getting ready; leaving the gate starts the wait afresh");
			Check(Packs.find("return Storage == EGooglePADStorageMethod::AssetPack_STORAGE_FILES && !Assets.IsEmpty() && IFileManager::Get().FileExists(*(Assets / SubPath));") != std::string::npos,
				"a pack counts as on the phone exactly when MountPack would mount it");
		}
		Check(Chap.find("if (!PrewarmAsync(Text))") != std::string::npos && Chap.find("PrewarmScenes(Text);") != std::string::npos && Chap.find("TEXT(\"lg.PrewarmAsync\"), 1,") != std::string::npos
			&& Chap.find("if (CVarPrewarmAsync.GetValueOnGameThread() == 0) return false;") != std::string::npos, "1.0.45: a chapter's assets load asynchronously (lg.PrewarmAsync 1), the synchronous path kept behind the switch");
		Check(Chap.find("RequestAsyncLoad(MoveTemp(Paths), FStreamableDelegate::CreateUObject(this, &ALGChapterDirector::OnPrewarmLoaded)") != std::string::npos
			&& Chap.find("FPackageName::DoesPackageExist(P.GetLongPackageName())") != std::string::npos, "the async request asks only for packages that exist, and finishes in OnPrewarmLoaded");
		Check(Hud.find("const int32 Loading = ALGChapterDirector::PrewarmsPending();") != std::string::npos && Hud.find("&& (Pending > 0 || Loading > 0))") != std::string::npos
			&& Hud.find("if (GateTime >= GateCap || (Loading == 0 && (LGCore::Flow::CardMayGo(Story.IsOn(), GateClear, GateStill) || GateTime >= FMath::Max(BodiesCap, BodiesAt + 0.5f))))") != std::string::npos,
			"the loading gate stays up (the game paused) while a chapter's assets are still loading, GateCap at most; the pipelines' phases run meanwhile");
		Check(Chap.find("PrewarmWarmUp(PrewarmBodies, Hud && Hud->IsLoadingGateUp());") != std::string::npos && Chap.find("PC && Arin() && bCamera)") != std::string::npos,
			"a load that outlives the gate never takes the player's camera (the scene camera's warm view only under the gate)");
		Check(Chap.find("PrewarmHandle->CancelHandle();") != std::string::npos && Chap.find("GPrewarmsPending = FMath::Max(0, GPrewarmsPending - 1);") != std::string::npos, "a map left mid-load cancels its request and never holds the next map's gate");
	}
	// the weakest group, the phones that take Android_LowEnd_MaliG5x (Mali-G31/G51/G52, and G71/G72/G76 under 3.3 GB). Its
	// own lines reach no other phone: who sets each variable is held here line by line, and every other phone's value with it
	{
		struct FWeak { const char* Var; const char* Weak; std::map<std::string, std::string> Others; bool bOwn = true; }; // (bOwn false: from Android_LowEnd, for the whole low end)
		// (the small PowerVR phones share eight of the lines, held to that one profile by the same table)
		const std::string Rogue = "Android_LowEnd_PowerVR";
		const std::string G71 = "Android_Mali_G71", G72 = "Android_Mali_G72";
		const std::vector<FWeak> Table = {
			{ "lg.FoeMinLOD", "2", { { Rogue, "2" }, { G71, "2" }, { G72, "2" }, { "Android_LowEnd", "1" }, { "Android_Low", "1" }, { "Android_Mid", "1" } } }, // (the first raid; see Android_Low)
			{ "lg.FoeCloth", "0", { { Rogue, "0" }, { G71, "0" }, { G72, "0" } } },
			{ "lg.CullShare", "6", { { Rogue, "6" }, { G71, "6" }, { G72, "6" }, { "Android_LowEnd", "4" }, { "Android_Low", "4" }, { "Android_Mid", "4" } } }, // (the engine's low and middle classes as the low end)
			{ "lg.CullKeepUsed", "1", { { "Android_LowEnd", "1" }, { "Android_Low", "1" }, { "Android_Mid", "1" } }, false }, // (at the low end's 4 per cent too a tithe lantern was not to be seen from 13 m)
			{ "lg.PlayScreenScale", "0.86", { { Rogue, "0.86" } } },
			{ "r.pso.PrecompileThreadPoolSizeMax", "3", { { Rogue, "3" }, { "Android_LowEnd", "2" } } },
			{ "lg.WarmFury", "1", {} },
			{ "lg.GateDrawSeconds", "0.4", {} },
			{ "r.SkyLight.RealTimeReflectionCapture", "0", { { Rogue, "0" }, { G71, "0" }, { G72, "0" } } },
			{ "r.MaterialQualityLevel", "0", { { "Android_LowEnd", "0" }, { "Android_Low", "0" }, { "Android_Mid", "0" } }, false },
			{ "lg.FoeShadowMax", "3", { { "Android_LowEnd", "3" }, { "Android_Low", "3" }, { "Android_Mid", "3" } }, false },
			{ "lg.FoeNearMax", "3", { { "Android_LowEnd", "3" }, { "Android_Low", "3" }, { "Android_Mid", "3" } }, false },
			{ "lg.FoeFarLOD", "3", { { Rogue, "3" }, { G71, "3" }, { G72, "3" }, { "Android_LowEnd", "2" }, { "Android_Low", "2" }, { "Android_Mid", "2" } } },
			{ "r.FreeSkeletalMeshBuffers", "1", { { Rogue, "1" } } }, // (no second copy of the bodies' vertices in memory)
			// (weak table: one line a variable)
		};
		// (r.FreeSkeletalMeshBuffers=1 frees a body's vertices once the graphics chip has them, and the engine's
		// GetVertexData keeps pointing at the freed place: whatever reads a body's vertices has to ask first whether
		// they are kept)
		const std::string Own = "Android_LowEnd_MaliG5x";
		std::map<std::string, FSection> Ours;
		Sections(Project, Ours, true);
		Check(Ours[Own].Base == "Android_LowEnd", "the weakest group's profile stands on Android_LowEnd");
		for (const auto& Sec : Secs) Check(Sec.second.Base != Own, "no profile stands on the weakest group's (" + Sec.first + ")");
		for (const FWeak& W : Table)
		{
			std::map<std::string, std::string> Want = W.Others, Got;
			if (W.bOwn) Want[Own] = W.Weak;
			const std::string Key = std::string(W.Var) + "=";
			for (const auto& Sec : Ours) for (const std::string& V : Sec.second.CVars) if (V.rfind(Key, 0) == 0) Got[Sec.first] += (Got[Sec.first].empty() ? "" : " and ") + V.substr(Key.size());
			std::string Who;
			for (const auto& G : Got) Who += " " + G.first + "=" + G.second;
			Check(Got == Want, std::string("the weakest group: ") + W.Var + " is set there and nowhere new (found" + Who + ")");
		}
		// a line of its own that the table does not know is a change for these phones that nobody tested
		for (const std::string& V : Ours[Own].CVars)
		{
			const std::string Name = V.substr(0, V.find('='));
			bool bKnown = Name == "r.Android.DisableVulkanSupport";
			for (const FWeak& W : Table) bKnown = bKnown || (W.bOwn && Name == W.Var);
			Check(bKnown, "the weakest group's profile sets only what this test knows: " + Name);
		}
		if (bEngine)
		{
			auto CVar = [&](const std::string& P, const std::string& Name) { for (const std::string& X : Chain(P)) if (auto It = Secs.find(X); It != Secs.end()) for (const std::string& V : It->second.CVars) if (V.rfind(Name + "=", 0) == 0) return V.substr(Name.size() + 1); return std::string(); };
			int In = 0, Out = 0;
			for (const char* G : { "Mali-G31 MP2", "Mali-G51 MP4", "Mali-G52 MC2", "Mali-G52", "Mali-G71 MP2", "Mali-G72 MP3", "Mali-G76 MC4", "Mali-T830", "Mali-G57 MC2", "Mali-G68 MP5", "Mali-G77 MC9", "Mali-G510 MC2",
				"Mali-G610 MC6", "Mali-G615 MC2", "Mali-G710 MC10", "Mali-G715", "Adreno (TM) 506", "Adreno (TM) 610", "Adreno (TM) 619", "Adreno (TM) 642L", "Adreno (TM) 710", "Adreno (TM) 740", "Adreno (TM) 830", "PowerVR Rogue GE8320",
				"PowerVR Rogue GE8322", "PowerVR Rogue GM9446", "PowerVR B-Series BXM-8-256", "Samsung Xclipse 540", "Zentra Photon X1" })
				for (int Ram : { 2, 3, 4, 6, 8, 12 })
					for (int Android = 10; Android <= 16; ++Android)
					{
						const std::string N = G, P = Pick(Rs, { N, N, Ram, Android, true }), At = N + ", " + std::to_string(Ram) + " GB, Android " + std::to_string(Android) + " (" + P + ")";
						const auto Is = [&N](const char* M) { return N.rfind(M, 0) == 0 && (N.size() == std::string(M).size() || N[std::string(M).size()] == ' '); };
						const bool bWeak = Is("Mali-G31") || Is("Mali-G51") || Is("Mali-G52") || (Ram <= 3 && (Is("Mali-G71") || Is("Mali-G72") || Is("Mali-G76")));
						++(bWeak ? In : Out);
						Check((P == Own) == bWeak, "who is in the weakest group: " + At);
						for (const FWeak& W : Table)
						{
							const std::string V = CVar(P, W.Var);
							if (bWeak) Check(V == W.Weak, std::string("the weakest group takes ") + W.Var + "=" + W.Weak + ": " + At + " has '" + V + "'");
							else
							{
								// (what the phone had: the nearest of its profiles that already set it, or nothing, which is the variable's default)
								std::string Had;
								for (const std::string& X : Chain(P)) if (const auto It = W.Others.find(X); It != W.Others.end()) { Had = It->second; break; }
								Check(V == Had, std::string("a phone outside it keeps ") + W.Var + " '" + Had + "': " + At + " has '" + V + "'");
							}
						}
					}
			Check(In > 100 && Out > 500, "the weakest group: phones in it and out of it were both tried");
			// the size of the picture is still their own, and no other phone's line is touched
			const std::vector<std::string> Same = { "lg.FoeMinLOD", "lg.FoeFarLOD", "lg.FoeCloth", "lg.CullShare", "r.ViewDistanceScale", "r.StaticMeshLODDistanceScale", "r.DetailMode", "foliage.DensityScale", "grass.DensityScale", "r.SkyLight.RealTimeReflectionCapture" };
			Check(!Ours[G72].CVars.empty() && Ours[G71].CVars == Ours[G72].CVars, "the older Mali of the middle class: both sections say the same");
			for (const std::string& V : Ours[G72].CVars)
			{
				const std::string Name = V.substr(0, V.find('='));
				Check(Name == "lg.StartStep" || std::find(Same.begin(), Same.end(), Name) != Same.end(), "the older Mali of the middle class: nothing this test does not know: " + Name);
			}
			for (const std::string& Name : Same)
				Check(!CVar(Own, Name).empty() && CVar(G72, Name) == CVar(Own, Name) && CVar(G71, Name) == CVar(Own, Name), "the older Mali of the middle class: " + Name + " is the weakest group's '" + CVar(Own, Name) + "' (found '" + CVar(G72, Name) + "')");
			for (const char* Name : { "r.MobileContentScaleFactor", "lg.PlayScreenScale", "lg.BossScreenScale", "lg.QualityCap", "r.Streaming.PoolSize" })
				Check(CVar(G72, Name) == CVar("Android_Mid", Name), std::string("a Galaxy S9 keeps its own ") + Name);
			for (const auto& Sec : Ours)
				for (const std::string& V : Sec.second.CVars)
					if (V.rfind("lg.StartStep=", 0) == 0) Check((Sec.first == G71 || Sec.first == G72) && V == "lg.StartStep=2", "the first picture of a new player is a smaller one there alone (" + Sec.first + ")");
			Check(CVar(G72, "lg.StartStep") == "2" && CVar("Android_Mid", "lg.StartStep").empty(), "a Galaxy S9 begins at the governor's second step");
			Check(Pick(Rs, { "Mali-G72", "Mali-G72", 4, 10, true }).rfind(G72, 0) == 0 && Pick(Rs, { "Mali-G71", "Mali-G71", 4, 9, true }).rfind(G71, 0) == 0, "a Galaxy S9 and S8 take them");
		}
	}
	if (!bEngine) std::printf("  (engine BaseDeviceProfiles.ini not found: parents not checked)\n");
	std::printf("tier rules: %d checks, %d failed\n", Checks, Failures);
	return Failures ? 1 : 0;
}
