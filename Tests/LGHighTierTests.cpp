// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the proven high tier (LGCore/LGHighTier): which devices are on it (the iPhones that offer 60 fps; this and last
// year's flagship Android GPUs with 8 GB), that every low, mid and plain High phone is not, the anisotropy each gets, and
// the wiring (applied once at start-up at the device profile's priority, the switch, no device profile or texture cap changed). Run by
// Tests/run-tests.sh: high-tier-tests <ue5>.
#include "LGCore/LGHighTier.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

static int GChecks = 0, GFailed = 0;
static void Check(bool bOk, const std::string& What)
{
	++GChecks;
	if (!bOk) { ++GFailed; std::printf("FAIL: %s\n", What.c_str()); }
}
static std::string ReadFile(const std::string& P) { std::ifstream F(P); std::stringstream S; S << F.rdbuf(); return S.str(); }
static bool Has(const std::string& Hay, const std::string& Needle) { return Hay.find(Needle) != std::string::npos; }

int main(int Argc, char** Argv)
{
	using H = LGCore::HighTier;
	const long long GB8 = 7700000000LL, GB12 = 11500000000LL, GB6 = 5800000000LL, GB4 = 3800000000LL;

	// flagships (the GPU family strings as phones report them)
	const std::vector<std::string> Flagship = { "Adreno (TM) 740", "Adreno (TM) 750", "Adreno (TM) 830", "Adreno (TM) 840", "Adreno (TM) 825",
		"Mali-G715", "Mali-G715 MC7", "Mali-G720", "Mali-G720-Immortalis MC12", "Immortalis-G925", "Mali-G925-Immortalis MC12", "Samsung Xclipse 940", "Xclipse 950" };
	// Android joins only once a flagship is measured (the value cannot be lowered by a preset or the frame-rate
	// governor on a phone that heats up); until then every Android phone keeps its own anisotropy
	Check(!H::AndroidMeasured, "Android flagships stay off the tier until measured on our build");
	for (const std::string& G : Flagship)
	{
		Check(H::AndroidFlagshipGpu(G), G + " is a flagship GPU");
		Check(H::IsProven(false, false, G, GB8) == H::AndroidMeasured && H::IsProven(false, false, G, GB12) == H::AndroidMeasured, G + " with 8 / 12 GB: proven only once measured");
		Check(!H::IsProven(false, false, G, GB6), G + " with 6 GB: not proven (the memory is the headroom)");
		Check(H::AnisotropyFor(true, false, false, G, GB8) == (H::AndroidMeasured ? 4 : 0), G + ": 4x anisotropy once measured, its own until then");
		Check(H::AnisotropyFor(false, false, false, G, GB8) == 0, G + ": lg.HighTierQuality 0 leaves it");
	}
	// low, mid and the plain High tier: untouched, whatever the memory
	const std::vector<std::string> Others = { "Adreno (TM) 610", "Adreno (TM) 619", "Adreno (TM) 642L", "Adreno (TM) 660", "Adreno (TM) 710",
		"Adreno (TM) 720", "Adreno (TM) 722", "Adreno (TM) 730", "Adreno (TM) 732", "Adreno (TM) 735", "Adreno (TM) 810", "Mali-G52 MC2", "Mali-G57 MC2",
		"Mali-G610 MC6", "Mali-G615 MC6", "Mali-G68 MC4", "Mali-G710 MC10", "Mali-G76 MC4", "Mali-G72 MP3", "Mali-G1-Pro", "Samsung Xclipse 530",
		"Samsung Xclipse 540", "Samsung Xclipse 920", "PowerVR B-Series BXM-8-256", "PowerVR Rogue GE8320", "NVIDIA Tegra", "", "Android Emulator" };
	for (const std::string& G : Others)
	{
		Check(!H::AndroidFlagshipGpu(G), "\"" + G + "\" is not a flagship GPU");
		Check(H::AnisotropyFor(true, false, false, G, GB12) == 0, "\"" + G + "\" with 12 GB keeps its own anisotropy");
	}
	Check(!H::IsProven(false, false, "Adreno (TM) 750", GB4), "a 4 GB phone is never on it");
	// iOS: the profile's own word (lg.Allow60), never the GPU string
	Check(H::IsProven(true, true, "", 0) && !H::IsProven(true, false, "Apple A18 GPU", GB8), "iOS: the 60 fps profiles, and only them");
	Check(H::AnisotropyFor(true, true, true, "", 0) == 4 && H::AnisotropyFor(true, true, false, "", GB8) == 0, "iOS: 4x on the proven iPhones, unchanged on the rest");
	Check(H::Anisotropy == 4, "the value: 4x (the mobile Epic scalability's own)");

	// the iPhones that offer 60 fps are the iPhone 15 Pro and later and the A16+ iPads; the base [IOS] profile does not
	const std::string Ue5 = Argc > 1 ? Argv[1] : "..";
	const std::string Ini = ReadFile(Ue5 + "/LastGod/Config/DefaultDeviceProfiles.ini");
	auto Section = [&](const std::string& Name) {
		const size_t At = Ini.find("[" + Name + " DeviceProfile]");
		if (At == std::string::npos) return std::string();
		const size_t End = Ini.find("\n[", At + 1);
		return Ini.substr(At, End == std::string::npos ? std::string::npos : End - At);
	};
	for (const char* P : { "iPhone15Pro", "iPhone15ProMax", "iPhone16", "iPhone16e", "iPhone16Plus", "iPhone16Pro", "iPhone16ProMax", "iPhone17", "iPhone17Pro", "iPhoneAir" })
		Check(Has(Section(P), "lg.Allow60=1"), std::string(P) + " is on the proven tier (lg.Allow60=1)");
	Check(Has(Section("IOS"), "lg.Allow60=0"), "every other iPhone and iPad (the base [IOS] profile): not proven");
	for (const char* P : { "iPhone15", "iPhone14Pro", "iPhone13" }) Check(Section(P).empty(), std::string(P) + " has no profile of ours (the base IOS: not proven)");
	// the tier is decided at run time: no device profile and no texture cap of any tier was changed for it
	Check(!Has(Ini, "r.MaxAnisotropy"), "no device profile sets the anisotropy (low and mid tiers exactly as they were)");
	Check(Has(Section("Android"), "Group=TEXTUREGROUP_World,MinLODSize=1,MaxLODSize=512") && Has(Section("Android"), "Group=TEXTUREGROUP_WorldNormalMap,MinLODSize=1,MaxLODSize=256"), "the phone cook's caps stay 512 / 256");
	Check(Has(Section("IOS"), "Group=TEXTUREGROUP_World,MinLODSize=1,MaxLODSize=512") && Has(Section("IOS"), "lg.IOSTierHD=0"), "the iOS cook's caps and its HD switch unchanged");

	// the wiring
	const std::string Src = Ue5 + "/LastGod/Source/LastGod/";
	const std::string Rt = ReadFile(Src + "Private/LGHighTierRuntime.cpp");
	Check(Has(Rt, "TEXT(\"lg.HighTierQuality\"), 1,"), "lg.HighTierQuality: on by default");
	Check(Has(Rt, "LGCore::HighTier::IsProven(bIOS, ULGSaveSubsystem::Allow60(), Gpu, Ram)"), "the rule, with the iOS profile's lg.Allow60, the GPU and the memory");
	Check(Has(Rt, "FAndroidMisc::GetGPUFamily()") && Has(Rt, "FPlatformMemory::GetConstants().TotalPhysical"), "the GPU family and the memory the engine reports");
	Check(Has(Rt, "Var->Set(FMath::Max(Was, Aniso), ECVF_SetByDeviceProfile)"), "raised only, at the device profile's priority (a preset or scalability change cannot lower it)");
	Check(!Has(Rt, "ECVF_SetByCode"), "not at code priority (the engine would warn on every preset change)");
	Check(Has(Rt, "#if PLATFORM_ANDROID || PLATFORM_IOS"), "phones only: the desktop builds are untouched");
	const std::string Mod = ReadFile(Src + "Private/LastGod.cpp");
	const size_t Packs = Mod.find("LGPacks::Startup();"), Apply = Mod.find("LGHighTierRuntime::Apply();");
	Check(Packs != std::string::npos && Apply != std::string::npos && Packs < Apply, "applied once at start-up, after the device profile and the packs");

	std::printf("high tier: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
