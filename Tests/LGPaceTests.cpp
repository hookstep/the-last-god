// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The pace of a phone that may run over 30 fps (LGCore/LGPace.h): it holds its rate or a steady 30, never between. The
// rules, then long plays of them, then the wiring in the game and the profiles.
#include "LGCore/LGPace.h"
#include "LGCore/LGFightSize.h"
#include "LGCore/LGRules.h"
#include "LGCore/LGGraphics.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

using namespace LGCore;

static int Checks = 0, Failed = 0;
static void Check(bool bOk, const std::string& What)
{
	++Checks;
	if (!bOk) { ++Failed; std::printf("  FAIL %s\n", What.c_str()); }
}
static std::string ReadFile(const std::string& P) { std::ifstream F(P, std::ios::binary); std::stringstream S; S << F.rdbuf(); return S.str(); }
static bool Has(const std::string& T, const std::string& W) { return T.find(W) != std::string::npos; }

// a phone in a scene: which rate and size hold there. The share of late frames when it does not hold; the heat over time
struct FPhone
{
	std::function<bool(int Rate, int Size)> Holds = [](int, int) { return true; };
	std::function<int(double T)> Heat = [](double) { return 0; };
	double LateShare = 0.4;
	double HoldShare = 0.0; // late frames even where it holds
};
struct FRun { int Changes = 0, Rises = 0, Drops = 0; double Wobble = 0.0; std::vector<double> DropAt, RiseAt; };
static FRun Play(Pace::FState& S, const FPhone& P, double Seconds)
{
	FRun R;
	double Carry = 0.0;
	for (double T = 0.0; T < Seconds; T += 1.0)
	{
		const bool bHolds = S.Rate <= 30 || P.Holds(S.Rate, S.Size);
		const double Want = S.Rate * (bHolds ? P.HoldShare : P.LateShare) + Carry;
		const int Late = static_cast<int>(Want);
		Carry = Want - Late;
		if (S.Rate > 30 && !bHolds) R.Wobble += 1.0;
		const int Was = S.Rate;
		if (Pace::Feed(S, { 1.0, S.Rate, Late, P.Heat(T), false })) ++R.Changes;
		if (S.Rate < Was) { ++R.Drops; R.DropAt.push_back(T); }
		if (S.Rate > Was) { ++R.Rises; R.RiseAt.push_back(T); }
	}
	return R;
}
static Pace::FState At(int Ceiling) { Pace::FState S; Pace::SetCeiling(S, Ceiling); return S; }

int main(int Argc, char** Argv)
{
	const std::string Root = Argc > 1 ? Argv[1] : ".";
	// ---- the sizes
	Check(Pace::CutAt(0).Shadows == 0 && Pace::CutAt(0).Effects == 0 && Pace::CutAt(0).Post == 0 && Pace::CutAt(0).View == 0, "the first size cuts nothing else");
	for (int Start = Pace::StartLeast; Start <= Pace::StartMost; ++Start)
	{
		Check(Pace::CutAt(0, Start).ScreenPercent == Start, "the first size is the device's own start (" + std::to_string(Start) + ")");
		for (int I = 1; I <= Pace::SmallestSize; ++I)
			Check(Pace::CutAt(I, Start).ScreenPercent <= Pace::CutAt(I - 1, Start).ScreenPercent - Pace::SmallestStep, "a step down draws clearly fewer pixels than the size it counts from (start " + std::to_string(Start) + ", size " + std::to_string(I) + ")");
	}
	auto Sizes = [](int Start) { std::string S; for (int I = 0; I <= Pace::SmallestSize; ++I) S += (I ? " " : "") + std::to_string(Pace::CutAt(I, Start).ScreenPercent); return S; };
	Check(Sizes(Pace::StartSize) == "87 78 70" && Sizes(100) == "100 85 70", "the sizes: " + Sizes(Pace::StartSize) + "; from the full size: " + Sizes(100));
	Check(Pace::CutAt(0, 0).ScreenPercent == Pace::StartLeast && Pace::CutAt(0, 300).ScreenPercent == 100, "a profile's start out of range is clamped: never over the full size");
	Check(Pace::CutAt(1).Shadows + Pace::CutAt(1).Effects + Pace::CutAt(1).Post + Pace::CutAt(1).View == 0, "the first step takes pixels only: another level can stop a frame for its pipelines");
	Check(Pace::CutAt(Pace::SmallestSize).Shadows > 0 && Pace::CutAt(Pace::SmallestSize).Post > 0, "the levels go with the last size, before 30 does");
	Check(Pace::CutAt(Pace::SmallestSize, Pace::StartLeast).ScreenPercent >= 60, "never under 60 %");
	Check(Pace::CutAt(-3).ScreenPercent == Pace::CutAt(0).ScreenPercent && Pace::CutAt(99).ScreenPercent == Pace::CutAt(Pace::SmallestSize).ScreenPercent, "a size out of range is clamped");
	for (int Res : { 70, 80, 90, 100 })
		Check(Graphics::ScreenPercent(Pace::CutAt(1).ScreenPercent, Res) < Graphics::ScreenPercent(Pace::CutAt(0).ScreenPercent, Res), "and at the player's resolution " + std::to_string(Res));
	// ---- late frames
	Check(Pace::LateAfter(60) > 1.0 / 60.0 * 1.2 && Pace::LateAfter(60) < 2.0 / 60.0, "at 60 a frame is late before a whole refresh is lost, and an even one never is");
	Check(Pace::LateAfter(30) > 1.0 / 30.0 && Pace::LateAfter(120) < 2.0 / 120.0, "the same at 30 and 120");
	// ---- a phone that stays at 30
	{
		Pace::FState S;
		FPhone Bad; Bad.Holds = [](int, int) { return false; }; Bad.Heat = [](double) { return 3; };
		Check(S.Rate == 30 && Play(S, Bad, 600).Changes == 0 && S.Rate == 30, "a 30 fps phone is left to the older ladder");
		S = At(30);
		Check(Play(S, FPhone(), 3600).Rises == 0 && S.Rate == 30, "a player's own 30 is never raised");
	}
	// ---- a phone that holds 60
	{
		Pace::FState S = At(60);
		Check(S.Rate == 60 && S.Size == 0, "60 starts at the first size");
		Check(Play(S, FPhone(), 3600).Changes == 0, "a scene that holds 60 is left alone for an hour");
		FPhone Few; Few.HoldShare = 0.02;
		Check(Play(S, Few, 600).Changes == 0, "one late frame in fifty changes nothing (the drake fight had one in 6,590)");
		// a load of 0.3 s in an otherwise even second: three frames long, none of them many
		Pace::FState H = At(60);
		Check(!Pace::Feed(H, { 1.0, 43, 1, 0, false }) && !Pace::Feed(H, { 1.0, 60, 0, 0, false }) && !Pace::Feed(H, { 1.0, 60, 0, 0, false }) && H.Rate == 60 && H.Size == 0, "a single hitch is not a sag");
	}
	// ---- a scene that holds 60 with fewer pixels
	{
		Pace::FState S = At(60);
		FPhone P; P.Holds = [](int, int Size) { return Size >= 1; };
		const FRun R = Play(S, P, 25);
		Check(R.Drops == 0 && S.Rate == 60 && S.Size == 1, "fewer pixels are tried before 30");
		Check(R.Wobble <= Pace::LateSeconds + 1.0, "after " + std::to_string(int(Pace::LateSeconds)) + " s of late frames");
	}
	// ---- a scene that never holds the full size, for half an hour: the size is tried again less and less often
	{
		Pace::FState S = At(60);
		FPhone P; P.Holds = [](int, int Size) { return Size >= 1; };
		const FRun R = Play(S, P, 1800);
		Check(R.Drops == 0 && S.Rate == 60, "60 is never lost over it");
		Check(R.Wobble / 1800.0 < 0.02, "and its late frames last under 2 % of the time (" + std::to_string(int(R.Wobble)) + " s of 1800)");
		Check(Pace::GrowNeeded(1) == 30.0 && Pace::GrowNeeded(2) == 60.0 && Pace::GrowNeeded(20) == Pace::RoomSecondsMost, "30 s, a minute, 2, 4, 8 and no more");
	}
	// ---- a scene that cannot hold it at all
	{
		Pace::FState S = At(60);
		FPhone P; P.Holds = [](int, int) { return false; };
		const FRun R = Play(S, P, 12);
		Check(S.Rate == 30 && R.Drops == 1 && R.DropAt[0] <= 3 * Pace::LateSeconds, "every size tried once, then a steady 30, within 9 s");
		Check(!S.bHeat, "and the phone is not called warm for it");
		Pace::FState L = At(60);
		const FRun Long = Play(L, P, 1800);
		Check(Long.RiseAt.size() >= 2 && Long.RiseAt[0] - Long.DropAt[0] >= Pace::RoomSeconds, "60 is tried again after a minute of room, not before");
		bool bDoubles = true, bOneCount = true;
		for (size_t I = 1; I < Long.RiseAt.size() && I < Long.DropAt.size(); ++I)
		{
			const double A = Long.RiseAt[I - 1] - Long.DropAt[I - 1], B = Long.RiseAt[I] - Long.DropAt[I];
			bDoubles = bDoubles && (B >= A * 1.9 || B >= Pace::RoomSecondsMost);
		}
		for (size_t I = 0; I + 1 < Long.DropAt.size(); ++I) bOneCount = bOneCount && Long.DropAt[I + 1] - Long.RiseAt[I] <= Pace::LateSeconds + 1.0;
		Check(bDoubles, "the wait doubles after each rise that failed");
		Check(bOneCount, "a failed rise is left again after one count of 3 s");
		Check(Long.Wobble / 1800.0 < 0.015, "in half an hour of it the late frames last under 1.5 % of the time (" + std::to_string(int(Long.Wobble)) + " s)");
		Check(Pace::RoomNeeded(1) == 60.0 && Pace::RoomNeeded(2) == 120.0 && Pace::RoomNeeded(3) == 240.0 && Pace::RoomNeeded(4) == 480.0 && Pace::RoomNeeded(20) == 480.0, "a minute, 2, 4, 8 and no more");
	}
	// ---- a heavy fight, then a lighter scene
	{
		Pace::FState S = At(60);
		double Clock = 0.0;
		FPhone P; P.Holds = [&Clock](int, int) { return Clock > 40.0; };
		P.Heat = [&Clock](double T) { Clock = T; return 0; };
		const FRun R = Play(S, P, 600);
		Check(R.Drops == 1 && R.Rises == 1 && S.Rate == 60 && S.Size == 0, "60 comes back once the scene is lighter, and the size with it");
		Check(S.Falls == 0, "a rate held for three minutes clears the failures");
	}
	// ---- heat
	{
		Pace::FState S = At(60);
		FPhone P; P.Heat = [](double T) { return T < 5 ? 1 : 2; };
		const FRun R = Play(S, P, 8);
		Check(R.Drops == 1 && R.DropAt[0] <= 5.0 && S.Rate == 30 && S.bHeat, "a serious thermal state drops to 30 at once");
		Check(Play(S, P, 600).Rises == 0, "and nothing rises while it lasts");
		FPhone Warm; Warm.Heat = [](double) { return 1; };
		Check(Play(S, Warm, 59).Rises == 0 && Play(S, Warm, 5).Rises == 1, "a minute after it has passed, 60 again");
		Pace::FState F = At(60);
		Check(Play(F, Warm, 3600).Changes == 0, "a slightly warm phone that holds 60 keeps it");
		Pace::FState U = At(60);
		FPhone Un; Un.Heat = [](double) { return -1; };
		Check(Play(U, Un, 600).Changes == 0, "an unknown thermal state reads as cool");
		Check(GovernorCutAt(Pace::StepAfterHeat).ScreenPercent * GovernorCutAt(Pace::StepAfterHeat).ScreenPercent * 30
			< Pace::CutAt(Pace::SmallestSize).ScreenPercent * Pace::CutAt(Pace::SmallestSize).ScreenPercent * 60, "after heat, 30 draws fewer pixels a second than 60 at its smallest");
	}
	// ---- the QA cycle: every size, 30, and back, each step a change
	{
		Pace::FState S = At(60);
		std::string Seen;
		for (int I = 0; I < Pace::CycleSteps; ++I)
		{
			const int R = S.Rate, Z = S.Size;
			Pace::Cycle(S, I);
			Check(S.Rate != R || S.Size != Z, "the cycle's step " + std::to_string(I) + " changes something");
			Seen += (Seen.empty() ? "" : " ") + std::to_string(S.Rate) + "/" + std::to_string(S.Size);
		}
		Check(Seen == "60/1 60/2 30/0 60/2 60/1 60/0", "the cycle: " + Seen);
	}
	// ---- no wobble whatever happens: random scenes, never two changes of rate within the wait
	{
		unsigned Seed = 7;
		auto Rnd = [&Seed]() { Seed = Seed * 1103515245u + 12345u; return (Seed >> 16) % 1000; };
		bool bOk = true;
		for (int Game = 0; Game < 200 && bOk; ++Game)
		{
			Pace::FState S = At(Game % 3 == 0 ? 120 : 60);
			double LastDrop = -1e9;
			int Ceil = S.Ceiling, Was = S.Rate;
			for (int T = 0; T < 1500; ++T)
			{
				const int Late = Rnd() < 300 ? static_cast<int>(Rnd() % 20) : 0;
				Pace::Feed(S, { 1.0, S.Rate, Late, Rnd() < 5 ? 2 : 0, Rnd() < 100 });
				if (S.Rate < Was) LastDrop = T;
				if (S.Rate > Was && Was == 30) bOk = bOk && T - LastDrop >= Pace::RoomSeconds;
				bOk = bOk && S.Rate <= Ceil && S.Size >= 0 && S.Size <= Pace::SmallestSize && (S.Rate > 30 || S.Size == 0);
				Was = S.Rate;
			}
		}
		Check(bOk, "200 random plays: never over the player's rate, never back up inside a minute of a drop");
	}
	// ---- 120 Hz phones and the player's pick
	{
		Pace::FState S = At(120);
		FPhone P; P.Holds = [](int Rate, int) { return Rate <= 60; };
		const FRun R = Play(S, P, 20);
		Check(R.Drops == 1 && S.Rate == 60, "a picked 120 that cannot hold goes to 60, not to 30");
		Pace::FState L = At(120);
		const FRun Long = Play(L, P, 3600);
		Check(Long.Wobble / 3600.0 < 0.012 && Long.RiseAt.size() <= 12, "in an hour of it 120 is tried less and less often (" + std::to_string(Long.RiseAt.size()) + " times, " + std::to_string(int(Long.Wobble)) + " s)");
		FPhone Hot; Hot.Heat = [](double) { return 3; };
		Play(S, Hot, 2);
		Check(S.Rate == 30, "heat takes it to 30");
		Check(!Pace::SetCeiling(S, 120) && S.Rate == 30, "the settings applied again do not undo a drop");
		Check(Pace::SetCeiling(S, 30) && S.Rate == 30 && Play(S, FPhone(), 600).Changes == 0, "a new pick is taken: 30");
		Check(Pace::SetCeiling(S, 60) && S.Rate == 60 && S.Size == 0 && S.Falls == 0, "and 60, afresh");
		Check(!Pace::Feed(S, { 0.0, 0, 0, 0, false }) && !Pace::Feed(S, { 1.0, 0, 0, 0, false }), "an empty window is no window");
	}
	// ---- a phone whose 30 is held only by the 30 ladder's cuts has no room for 60
	{
		Pace::FState S = At(60);
		Pace::Drop(S, 30, false);
		bool bRose = false;
		for (int I = 0; I < 600; ++I) bRose = bRose || Pace::Feed(S, { 1.0, 30, 0, 0, true });
		Check(!bRose && S.Rate == 30, "no rise while 30 needs the cuts");
		int Took = 0;
		while (S.Rate == 30 && Took < 600) { Pace::Feed(S, { 1.0, 30, 0, 0, false }); ++Took; }
		Check(Took == 60 && S.Rate == 60 && S.Size == Pace::SmallestSize, "a minute after it no longer does, 60 at the smallest size");
	}
	// ---- Adaptive quality off, the benchmark, another map
	{
		Pace::FState S = At(60);
		Check(!Pace::Release(S), "nothing to release on a phone at its own rate");
		Pace::Drop(S, 30, true);
		Check(Pace::Release(S) && S.Rate == 60 && S.Size == 0 && S.Ceiling == 60 && S.Falls == 0, "released: the player's rate at the first size");
		for (int I = 0; I < 4; ++I) Pace::Drop(S, 30, false);
		Pace::MapLoaded(S);
		Check(S.Rate == 30 && Pace::RoomNeeded(S.Falls) == Pace::RoomSeconds, "a new map keeps the rate and starts the wait at a minute again");
	}
	// ---- the wiring
	{
		const std::string Src = Root + "/LastGod/Source/LastGod", Perf = ReadFile(Src + "/Private/LGPerf.cpp"), Save = ReadFile(Src + "/Private/LGSave.cpp"), Ini = ReadFile(Root + "/LastGod/Config/DefaultDeviceProfiles.ini");
		const std::string Ios = ReadFile(Root + "/LastGod/Config/IOS/IOSEngine.ini");
		Check(Has(Perf, "LGCore::Pace::Feed(Pace, W)") && Has(Perf, "LGCore::Pace::SetCeiling(Pace, ULGSaveSubsystem::FrameRateOf(Set))"), "the governor feeds the pace, under the player's rate");
		Check(Has(Perf, "Cut.bForce30 ? static_cast<int32>(LGCore::PhoneFrameLimit) : Pace.Rate"), "the phone is paced at what it says");
		Check(Has(Perf, "W.bHelped = Step > (Pace.bHeat ? LGCore::Pace::StepAfterHeat : 0)"), "a 30 held by the governor's cuts is no room");
		const size_t Limit = Perf.find("const bool bLimit ="), Asks = Perf.find("ULGSaveSubsystem::ApplyFrameRate(S, Want);", Limit);
		Check(Limit != std::string::npos && Asks < Perf.find("if (bLimit) S->ApplyNonResolutionSettings();", Limit), "the display's pace is asked for even when the saved limit is already that one");
		Check(Has(Perf, "if (Pace.Rate > LGCore::Pace::SteadyRate) return;"), "over 30 the older steps are not taken");
		Check(Has(Perf, "LGCore::Pace::CutAt(Pace.Size, CVarPaceSize.GetValueOnGameThread())") && Has(Perf, "TEXT(\"lg.PaceSize\"), LGCore::Pace::StartSize,"), "the start is the device's own (lg.PaceSize)");
		const size_t Cy = Perf.find("if (CycleEvery > 0.0)"), Cf = Perf.find("TEXT(\"devPaceCycle=\")");
		Check(Cy != std::string::npos && Cf != std::string::npos && Perf.rfind("#if !UE_BUILD_SHIPPING", Cy) > Perf.rfind("#endif", Cy) && Perf.rfind("#if !UE_BUILD_SHIPPING", Cf) > Perf.rfind("#endif", Cf), "the QA cycle is not in a store build");
		Check(Has(Perf, "PaceSettle = LGCore::Pace::SettleSeconds;") && Has(Perf, "IsLoadingGateUp()") && Has(Perf, "bDisableWorldRendering) return;"), "a loading screen, a map's first seconds and a film are not judged");
		const size_t First = Perf.find("if (!bSized)");
		Check(First != std::string::npos && Perf.find("ApplyStep();", First) - First < 260, "the size is set at the start of every run, a bot's too, before anything counts from it");
		const size_t Ap = Perf.find("void ULGPerfSubsystem::ApplyStep()"), Lv = Perf.find("Scalability::SetQualityLevels(L);", Ap), Ra = Perf.find("ULGSaveSubsystem::ApplyFrameRate(S, Want)", Ap);
		Check(Ap != std::string::npos && Ra < Lv, "the rate is applied before the levels (applying it sets every level back)");
		// a cut never moves the two switches the engine answers by building every object of the map anew (0.4 s of a still
		// picture in a fight, a quarter of a second at the change to 30)
		const size_t Hold = Perf.find("if (bOn) HoldMapSwitches(LGCore::Graphics::EffectsQuality(EffectsLevel, Base, 0));", Ap), Fn = Perf.find("static void HoldMapSwitches(int32 Effects)");
		Check(Hold != std::string::npos && Hold < Lv, "the materials' quality and the detail mode are held at the settings' own level, before a cut's levels are set");
		const std::string Held = Fn == std::string::npos ? std::string() : Perf.substr(Fn, Perf.find("\n}", Fn) - Fn);
		Check(Has(Held, "TEXT(\"r.MaterialQualityLevel\"), TEXT(\"r.DetailMode\")") && Has(Held, "TEXT(\"EffectsQuality@%d\"), Effects") && Has(Held, "GScalabilityIni)"), "both, at the values the engine's own table has for that level");
		Check(Has(Held, "V->Set(Want, ECVF_SetByCode)") && Has(Held, "By > static_cast<uint32>(ECVF_SetByGameSetting)) continue;"), "set from code, so a level set later does not reach them; a device profile's own value stays");
		Check(LGCore::GovernorCutAt(Pace::StepAfterHeat).Effects > 0 && LGCore::GovernorCutAt(3).Effects > LGCore::GovernorCutAt(2).Effects && Pace::CutAt(Pace::SmallestSize, Pace::StartSize).Effects > 0, "(the steps for heat and the smallest size at 60 do cut the effects, so without this each of them moved both)");
		const std::string FaceTick = ReadFile(Src + "/Private/LGFaceComponent.cpp");
		Check(Has(FaceTick, "TEXT(\"sg.EffectsQuality\")") && Has(FaceTick, "(Quality && Quality->GetInt() == 0) || (Effects && Effects->GetInt() == 0);"), "and a phone whose effects are cut to 0 leaves Arin's face still in play, as a weak one does (it used to follow the materials' quality)");
		Check(Has(Perf, "LGCore::Preset::Feed(Lag, 4.0, Fps, Pace.Rate, Thermal") , "the lag card judges the rate the phone is paced at: a steady 30 is no lag");
		Check(Has(Ios, "[SystemSettings]") && Has(Ios, "r.VSync=1"), "the iOS frame pacer follows the game's rate (r.VSync)");
		Check(Has(Save, "TEXT(\"lg.Default60\"), 0,") && Has(Save, "EffectiveFrameRate(Set ? Set->FrameRate : 30, Set && Set->bFrameRateChosen, Default60(), FrameChoices())"), "60 unasked only where the profile says so (lg.Default60)");
		auto Section = [&](const std::string& Name)
		{
			const size_t A = Ini.find("[" + Name + " DeviceProfile]");
			if (A == std::string::npos) return std::string();
			const size_t B = Ini.find("\n[", A + 1);
			return Ini.substr(A, B == std::string::npos ? std::string::npos : B - A);
		};
		for (const char* P : { "iPhone15Pro", "iPhone15ProMax", "iPhone16", "iPhone16e", "iPhone16Plus", "iPhone16Pro", "iPhone16ProMax", "iPhone17", "iPhone17e", "iPhone17Pro", "iPhone17ProMax", "iPhone18Pro", "iPhone18ProMax", "iPhoneAir", "iPhoneDuo" })
			Check(Has(Section(P), "+CVars=lg.Default60=1") && Has(Section(P), "+CVars=lg.Allow60=1"), std::string(P) + " runs 60 unasked");
		size_t N = 0;
		for (size_t P = Ini.find("lg.Default60=1"); P != std::string::npos; P = Ini.find("lg.Default60=1", P + 1)) ++N;
		// (nobody loses what 1.0.48 gave him: the strong Android phones ran 60 unasked; the profiles under these two inherit it)
		for (const char* P : { "Android_High", "Android_Epic" })
			Check(Has(Section(P), "+CVars=lg.Allow60=1") && Has(Section(P), "+CVars=lg.Default60=1"), std::string(P) + " runs 60 unasked, as since 1.0.38");
		Check(N == 17, "and no other device: 15 iPhones and these two (" + std::to_string(N) + " profiles)");
		for (const char* P : { "Android_High", "Android_Epic" })
			Check(Has(Section(P), "+CVars=lg.PaceSize=100\n"), std::string(P) + " starts at the full size, as in 1.0.48");
		int Starts = 0;
		for (size_t A = Ini.find("+CVars=lg.PaceSize="); A != std::string::npos; A = Ini.find("+CVars=lg.PaceSize=", A + 1)) ++Starts;
		Check(Starts == 2, "and nobody else sets a start: the iPhones keep " + std::to_string(Pace::StartSize) + " (" + std::to_string(Starts) + " profiles)");
		Check(Pace::StartSize == 87, "the start is 87 until the drum yard, the court and a warm phone have held 100");
		for (const char* P : { "iPadAir6", "iPadAir7", "iPad11", "iPadMini7" })
			Check(Has(Section(P), "+CVars=lg.Allow60=1") && !Has(Section(P), "+CVars=lg.Default60"), std::string(P) + " offers 60 and starts at 30");
		for (size_t A = Ini.find("\n[Android"); A != std::string::npos; A = Ini.find("\n[Android", A + 1))
		{
			const size_t E = Ini.find(" DeviceProfile]", A);
			if (E == std::string::npos || E > Ini.find('\n', A + 1)) continue;
			const std::string P = Ini.substr(A + 2, E - A - 2);
			if (P == "Android_High" || P == "Android_Epic") continue;
			Check(!Has(Section(P), "+CVars=lg.Default60") && !Has(Section(P), "+CVars=lg.Allow60=1"), P + " sets no 60 of its own: 30 stays its default unless it hangs off those two");
		}
		Check(Graphics::EffectiveFrameRate(30, true, true, { 30, 60, 120 }) == 30 && Graphics::EffectiveFrameRate(30, false, true, { 30, 60 }) == 60 && Graphics::EffectiveFrameRate(30, false, false, { 30, 60 }) == 30, "a player's own 30 wins over the default; no pick runs the profile's");
	}
	// ---- the title screen, the menus and the pause at 30, play at its own rate
	{
		Pace::FMoment Title, Menu, Play;
		Title.bTitle = Title.bMenu = true;
		Menu.bMenu = true;
		for (int Rate : { 60, 90, 120 })
		{
			Check(Pace::RateNow(Title, Rate) == 30 && Pace::RateNow(Menu, Rate) == 30, "a phone played at " + std::to_string(Rate) + " shows its menus at 30");
			Check(Pace::RateNow(Play, Rate) == Rate, "and plays at " + std::to_string(Rate));
		}
		Check(Pace::RateNow(Title, 30) == 30 && Pace::RateNow(Menu, 30) == 30 && Pace::RateNow(Play, 30) == 30, "a phone at 30 has nothing to hold");
		// every moment there is: 30 only at rest, never in a scene, a film, on the loading screen, while something is measured
		bool bOk = true;
		for (int B = 0; B < 64; ++B)
		{
			Pace::FMoment M;
			M.bTitle = (B & 1) != 0; M.bMenu = (B & 2) != 0; M.bScene = (B & 4) != 0; M.bFilm = (B & 8) != 0; M.bLoading = (B & 16) != 0; M.bMeasured = (B & 32) != 0;
			const int R = Pace::RateNow(M, 60);
			bOk = bOk && (R == 60 || R == 30);
			if (M.bFilm || M.bLoading || M.bMeasured || (!M.bTitle && !M.bMenu) || (M.bScene && !M.bTitle)) bOk = bOk && R == 60;
			else bOk = bOk && R == 30;
		}
		Check(bOk, "never in a scene, a film, on the loading screen or in a measurement");
		// the display: paced along only where its mode stays (a change of mode is a hitch)
		Check(Pace::PaceScreen({ 60 }, 60) && Pace::PaceScreen({ 120, 90, 60 }, 60) && Pace::PaceScreen({ 120 }, 60) && Pace::PaceScreen({ 120 }, 120), "the screen's mode stays: it is paced at 30 as well");
		Check(!Pace::PaceScreen({ 60, 90, 120 }, 90) && !Pace::PaceScreen({ 60, 120 }, 120) && !Pace::PaceScreen({ 90, 120 }, 60), "another mode would be needed: only the game draws less often");
		Check(!Pace::PaceScreen({}, 60) && !Pace::PaceScreen({ 60 }, 90) && !Pace::PaceScreen({ 144 }, 60), "nothing known, or no mode for it: the same");
		// the wiring
		const std::string Perf = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGPerf.cpp");
		const size_t A = Perf.find("static void SetRateOnly("), B = Perf.find("void ULGPerfSubsystem::SetBenchHold(");
		const std::string Part = A < B && B != std::string::npos ? Perf.substr(A, B - A) : std::string();
		Check(Has(Part, "SetMaxFPS(") && Has(Part, "ApplyFrameRate(nullptr, Rate)") && !Has(Part, "SetFrameRateLimit(") && !Has(Part, "ApplyNonResolutionSettings()") && !Has(Part, "SetQualityLevels(") && !Has(Part, "ApplyStep()"), "only the limit and the display's interval change: nothing is saved, no level is set again");
		Check(Has(Part, "Mode->IsMenuBackdrop()") && Has(Part, "Menus->IsOpen()") && Has(Part, "Arin->IsCinematic()") && Has(Part, "bDisableWorldRendering") && Has(Part, "Hud->IsLoadingGateUp()") && Has(Part, "bBenchHold || LGBench::Active()"), "every moment is asked for");
		Check(Has(Perf, "	TickMenuRate();\n	if (!bMenuRate) TickPace(Dt, ThermalOrUnknown);"), "asked every frame, before anything is judged; a menu's frames are not");
		const size_t Film = Perf.find("if (bFilmHeld) {"), Rest = Perf.find("if (bMenuRate) return;", Film), Watch = Perf.find("else WatchLag(ThermalOrUnknown);", Film);
		Check(Film != std::string::npos && Rest < Watch && Watch != std::string::npos, "no lag card and no step for a menu held at 30");
		const size_t Lv = Perf.find("Scalability::SetQualityLevels(L);"), Again = Perf.find("if (bMenuRate) HoldMenuRate();", Lv);
		Check(Lv != std::string::npos && Again < A, "settings changed in the menu leave it at 30");
	}
	// ---- Android's display pacer (Swappy): its two threads get onto a core in time
	{
		const std::string Perf = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGPerf.cpp"), Ae = ReadFile(Root + "/LastGod/Config/Android/AndroidEngine.ini"), De = ReadFile(Root + "/LastGod/Config/DefaultEngine.ini");
		const size_t A = Perf.find("static TAutoConsoleVariable<int32> CVarPacerThreads("), T = Perf.find("void ULGPerfSubsystem::TickPacers(double Dt)"), E = Perf.find("void ULGPerfSubsystem::TickPacers(double) {}");
		Check(A != std::string::npos && T != std::string::npos && E != std::string::npos && A < T && T < E && Perf.rfind("#if PLATFORM_ANDROID", A) > Perf.rfind("#endif", A), "on Android only");
		const std::string Scan = A < T && T != std::string::npos ? Perf.substr(A, T - A) : std::string(), Turn = T < E && E != std::string::npos ? Perf.substr(T, E - T) : std::string();
		Check(Has(Scan, "TEXT(\"lg.PacerThreads\"), 1,") && Has(Scan, "strncmp(Name, \"Filter\", 6) != 0"), "the two are known by the name the pacer gives them, on by default");
		Check(Has(Scan, "sched_setaffinity(Tid, sizeof(All), &All)") && Has(Scan, "setpriority(PRIO_PROCESS, Tid, PacerNice)") && Has(Scan, "PacerNice = -16;"), "onto every core, ahead of the game's own threads (-10)");
		Check(Has(Turn, "UE::Tasks::Launch(") && !Has(Turn, "ScanPacers();\n	"), "the threads are looked through off the game thread");
		Check(Has(Turn, "CoresOf(GPacerTid[0].load()) > 1") && Has(Turn, "PacerCheck = 2.0;") && Has(Turn, "FMath::Min(PacerWait * 2.0, 60.0)"), "looked at every 2 s (the pacer makes them again with the picture); a phone with none is asked ever less often");
		Check(Has(Perf, "	TickPacers(Dt);\n"), "from the game's own tick");
		Check(!Has(Ae, "a.UseSwappyForFramePacing=0") && !Has(De, "a.UseSwappyForFramePacing=0"), "the pacer itself stays: without it the frames came unevenly");
	}
	// ---- Android's governor round a fight (LGCore/LGFightSize.h). How uneven a fight is within a minute is taken from
	// recorded runs
	{
		namespace F = LGCore::FightSize;
		const double Uneven[] = { 0.76, 1.06, 1.0, 1.17, 1.02, 1.04, 0.86, 1.5, 0.72, 0.76, 0.95, 1.22 };
		// (12 ms whatever the size, the rest by the pixels: 8.5 pictures a second at the full size, 18 at the last step)
		const auto Fps = [](int Step, double Load) { const double P = GovernorCutAt(Step).ScreenPercent / 100.0; return std::min(30.0, 1000.0 / ((12.0 + 105.0 * P * P) * Load)); };
		const auto Window = [](double Rate, int Thermal = 0, double Threads = 20.0) { return F::FWindow{ Rate, 30.0, Thermal, Threads * Rate * 4.0, 16.0 * Rate * 4.0, 4000.0 }; };
		Check(F::WaitsForChip(Window(8.2)) && F::WaitsForChip(Window(24.0)) && !F::WaitsForChip(Window(25.0, 0, 34.0)) && !F::WaitsForChip({ 20.0, 30.0, 0, 1000.0, 3000.0, 4000.0 }), "the chip is waited for where neither thread fills 70 per cent of the frame");
		Check(F::WaitsForChip({ 15.0, 30.0, 0, 1500.0, 3000.0, 4000.0, 3900.0 }) && !F::WaitsForChip({ 15.0, 30.0, 0, 1500.0, 3000.0, 4000.0, 3500.0 }), "or where it was at work nearly all the time itself");
		int OldStuck = 0, OldDown = 0;
		for (int From = 0; From < 12; ++From)
		{
			int Step = 0, B = 0, G = 0;
			GovernorMemory M;
			for (int I = 0; I < 45; ++I) Step = GovernorStepGuarded(Step, Fps(Step, 1.0 / Uneven[(From + I) % 12]), 30.0, 0, B, G, M);
			(Step == GovernorMaxStep ? OldDown : OldStuck)++;
		}
		Check(OldStuck > 0 && OldDown > 0, "the old ladder in that raid: the full size or the last step by chance (" + std::to_string(OldStuck) + " and " + std::to_string(OldDown) + " of 12)");
		bool bSoon = true, bNeverUp = true, bKept = true;
		for (int From = 0; From < 12; ++From)
			for (double Phone : { 0.35, 0.6, 1.0, 1.6 })
			{
				F::FState S;
				GovernorMemory M;
				int B = 0, G = 0, Step = F::Begins(S, 0), Windows = 0;
				for (int I = 0; I < 45; ++I)
				{
					const int Next = F::Feed(S, Step, Window(Fps(Step, Phone / Uneven[(From + I) % 12])), B, G, M);
					bNeverUp = bNeverUp && Next >= Step;
					if (Next != Step) Windows = I + 1;
					Step = Next;
				}
				if (Phone >= 1.0) bSoon = bSoon && Step == GovernorMaxStep && Windows <= 4;
				bKept = bKept && S.Fight == Step;
				F::Ends(S);
			}
		Check(bSoon, "the raid that needs it is at the last step within 16 s, wherever it begins");
		Check(bNeverUp, "never up within a fight, on a phone three times as fast as on one half as fast");
		Check(bKept, "what the fight needed is what is kept");
		// the same phone afterwards: a calm walk, the next raid, and the next start
		{
			F::FState S;
			GovernorMemory M;
			int B = 0, G = 0, Step = F::Begins(S, 0), Ups = 0, Most = 0, Since = 0;
			for (int I = 0; I < 20; ++I) Step = F::Feed(S, Step, Window(Fps(Step, 1.0 / Uneven[I % 12])), B, G, M);
			F::Ends(S);
			bool bOne = true;
			for (int I = 0; I < 40; ++I)
			{
				const int Next = F::Feed(S, Step, Window(29.8), B, G, M);
				++Since;
				if (Next != Step) { bOne = bOne && Next == Step - 1 && Since >= F::BackGood; ++Ups; Most = I + 1; Since = 0; }
				Step = Next;
			}
			Check(Step == 0 && Ups == 4 && bOne && Most <= 12, "after the fight it grows back a step at a time, 8 s apart at least");
			Check(S.Walk == 0 && S.Fight == GovernorMaxStep, "the walk's own step stays the full size");
			Check(F::Begins(S, Step) == GovernorMaxStep, "the next fight begins at the size the last one needed, in its first frame");
			F::FState Next;
			const std::string Text = F::Kept(S, "samsung_SM-G960F/1/1/90/-1");
			Check(F::Read(Next, Text, "samsung_SM-G960F/1/1/90/-1") && Next.Walk == 0 && Next.Fight == GovernorMaxStep && F::Begins(Next, 0) == GovernorMaxStep, "and so on the next start");
			Check(!F::Read(Next, Text, "samsung_SM-G960F/0/0/70/-1") && Next.Fight == 0 && !F::Read(Next, Text, "LENOVO_TB336ZU/1/1/90/-1") && !F::Read(Next, "", "x") && !F::Read(Next, Text, ""), "not with another graphics choice, nor on another phone");
			Check(F::Read(Next, "walk 9\r\nfight -1\r\nfor a/b\r\n", "a/b") && Next.Walk == 0 && Next.Fight == 0, "a broken file is the full size");
			// a phone that is known to need fewer pixels begins there while nothing was found on it yet
			F::FState New;
			int BN = 0, GN = 0, At = F::Starts(New, 2);
			GovernorMemory MN;
			Check(At == 2 && New.Walk == 2 && F::Begins(New, At) == 2, "a new player's first picture and first fight at the step the profile names");
			F::Ends(New);
			Check(F::Read(Next, F::Kept(New, "a/b"), "a/b") && Next.Walk == 2 && Next.Fight == 2, "a first start that is all fights leaves the walk's step for the next one as well");
			for (int I = 0; I < 64; ++I) At = F::Feed(New, At, Window(30.0), BN, GN, MN);
			Check(At == 0 && New.Walk == 0, "a phone that holds its pictures there goes back up to the full size by itself");
			F::FState Off;
			Check(F::Starts(Off, 0) == 0 && Off.Walk == 0 && Off.Fight == 0 && F::Starts(Off, 9) == GovernorMaxStep && F::Starts(Off, -3) == 0, "0 is the full size, as on every other phone");
		}
		// a size that is too small for a phone grows again: a step after two fights without a slow window, then after four, eight ..
		{
			F::FState S;
			S.Fight = 4;
			GovernorMemory M;
			int B = 0, G = 0, Changes = 0, Was = S.Fight, Fights = 0;
			const auto Holds = [](int Step) { return Step >= 2 ? 30.0 : 25.0; }; // (it needs the second step)
			for (; Fights < 40; ++Fights)
			{
				int Step = F::Begins(S, 0);
				for (int I = 0; I < 10; ++I) Step = F::Feed(S, Step, Window(Holds(Step)), B, G, M);
				F::Ends(S);
				if (S.Fight != Was) ++Changes;
				Was = S.Fight;
			}
			Check(S.Fight >= 1 && S.Fight <= 2 && S.TooMuch >= 2 && S.TooMuch <= 4 && Changes <= 10, "40 fights: down to what it needs, a higher size tried ever more rarely (" + std::to_string(S.TooMuch) + " times too much)");
		}
		// a place that does not hold the full size and holds the next: no pumping there either
		{
			F::FState S;
			GovernorMemory M;
			int B = 0, G = 0, Step = 0, Changes = 0;
			for (int I = 0; I < 450; ++I)
			{
				const int Next = F::Feed(S, Step, Window(Step >= 1 ? 30.0 : 25.0), B, G, M);
				if (Next != Step) ++Changes;
				Step = Next;
			}
			Check(Changes <= 13, "half an hour at such a place: " + std::to_string(Changes) + " changes (every 40 s with the old ladder)");
		}
		// heat, and the threads
		{
			F::FState S;
			GovernorMemory M;
			int B = 0, G = 0, Step = F::Begins(S, 0);
			for (int I = 0; I < 4; ++I) Step = F::Feed(S, Step, Window(30.0, 2), B, G, M);
			Check(Step == 2 && S.Fight == 0, "a hot phone steps down as before, and the next start does not begin there");
			F::FState T;
			GovernorMemory MT, MO;
			int BT = 0, GT = 0, BO = 0, GO = 0, New = 0, Old = 0;
			bool bSame = true;
			for (int I = 0; I < 60; ++I)
			{
				const double Rate = I < 30 ? 25.0 : 30.0;
				New = F::Feed(T, New, Window(Rate, 0, 34.0), BT, GT, MT);
				Old = GovernorStepGuarded(Old, Rate, 30.0, 0, BO, GO, MO);
				bSame = bSame && New == Old;
			}
			Check(bSame, "on a walk where the threads are waited for: the old ladder, window for window");
			Check(F::Feed(T, 1, { 12.0, 0.0, 0, 10.0, 10.0, 4000.0 }, BT, GT, MT) <= 1, "no target: no step down");
		}
		const auto Lines = [](float Percent, int View) { return static_cast<int>(Percent * View / 100.f + 0.5f); };
		Check(Lines(F::Percent(90.f, 58.5f, 720), 720) == 421 && Lines(F::Percent(70.f, 45.5f, 536), 536) == 300 && Lines(F::Percent(60.2f, 39.1f, 504), 504) == 300 && Lines(F::Percent(50.f, 32.5f, 504), 504) == 252, "the smallest size: never under 300 lines by a step");
		Check(F::Percent(90.f, 58.5f, 0) == 58.5f, "no view yet: the step's own");
		// the wiring: Android alone; the iPhone's line and the shared ladder are what they were
		const std::string Perf = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGPerf.cpp"), Rules = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGCore/LGRules.cpp");
		Check(Has(Perf, "#if PLATFORM_ANDROID\n	const bool bFightSize = CVarFightSize.GetValueOnGameThread() != 0;\n	const int32 Next = bFightSize ? LGCore::FightSize::Feed(Found, Step, Seen, Bad, Good, Memory) : LGCore::GovernorStepGuarded(Step, LastFps, Target, ThermalOrUnknown, Bad, Good, Memory);\n	if (bFightSize) KeepSteps();\n#else\n	const int32 Next = LGCore::GovernorStepGuarded(Step, LastFps, Target, ThermalOrUnknown, Bad, Good, Memory);\n#endif\n"), "the iPhone keeps the old ladder, on the same line");
		Check(Has(Rules, "	int GovernorStepGuarded(int Step, double Fps, double Target, int Thermal, int& Bad, int& Good, GovernorMemory& Mem)\n	{\n		// a sag step waiting to show what it bought\n") && Has(Rules, "if (Fps >= Mem.FpsBefore * 1.05 || Fps >= Target * 0.96)") && Has(Rules, "else if (++Mem.Waited >= 3)"), "and the ladder itself is unchanged");
		int Depth = 0;
		bool bAndroid = false, bAll = true;
		std::stringstream Each(Perf);
		std::vector<bool> In;
		for (std::string Row; std::getline(Each, Row);)
		{
			if (Row.compare(0, 3, "#if") == 0) { In.push_back(Row == "#if PLATFORM_ANDROID"); ++Depth; }
			else if (Row.compare(0, 5, "#else") == 0 || Row.compare(0, 5, "#elif") == 0) { if (Depth) In.back() = false; }
			else if (Row.compare(0, 6, "#endif") == 0) { if (Depth) { In.pop_back(); --Depth; } }
			bAndroid = false;
			for (const bool X : In) bAndroid = bAndroid || X;
			for (const char* Word : { "FightSize::", "OwnSteps(", "KeepSteps(", "TickFight(", "CVarFightSize", "CVarStartStep", "WindowGameMs", "WindowRenderMs", "WindowChipMs", "bLoadingCard", "Found." })
				if (Row.compare(0, 2, "//") != 0 && Has(Row, Word) && !bAndroid) bAll = false;
		}
		Check(bAll && Depth == 0, "every line of it is compiled for Android alone");
		Check(Has(Perf, "if (bLoadingCard || PaceSettle > 0.0) { Frames = 0; Window = WindowGameMs = WindowRenderMs = WindowChipMs = 0.0; return; }\n	if (!bMenuRate) TickFight(Dt);"), "what the loading card covers and a map's first six seconds are not judged");
		Check(Has(Perf, "FPaths::ProjectSavedDir() / TEXT(\"GovernorSteps.txt\")"), "kept outside the saves");
		Check(Has(Perf, "TEXT(\"lg.FightSize\"), 1,"), "on by default, off by one setting");
		Check(Has(Perf, "TEXT(\"lg.StartStep\"), 0,") && Has(Perf, "	if (!bKept && !LGBench::Active()) LGCore::FightSize::Starts(Found, CVarStartStep.GetValueOnGameThread());\n"), "the first step counts where no steps were kept, and never in a benchmark (its numbers stay comparable)");
	}

	// ---- Android: finished pictures the display's pacer holds back: its threads made anew
	{
		const auto Runs = [](int Pictures, int Rate, auto DtMs, auto BusyMs) { Pace::FHeld H; int First = 0; for (int I = 0; I < Pictures; ++I) if (Pace::FeedHeld(H, DtMs(I) / 1000.0, Rate, BusyMs(I) / 1000.0) && !First) First = I + 1; return std::make_pair(H.Times, First); };
		const auto Ms = [](double V) { return [V](int) { return V; }; };
		Check(Runs(20000, 30, Ms(33.3), Ms(17.0)).first == 0 && Runs(20000, 60, Ms(16.7), Ms(9.0)).first == 0, "pictures in time: never");
		Check(Runs(20000, 30, [](int I) { return I % 2 ? 27.0 : 39.6; }, Ms(17.0)).first == 0, "one late, one early, by turns: never");
		Check(Runs(20000, 30, [](int I) { return I % 9 ? 33.3 : 44.4; }, Ms(17.0)).first == 0, "one refresh missed now and then: never");
		Check(Runs(20000, 30, Ms(41.0), Ms(36.0)).first == 0 && Runs(20000, 30, Ms(44.4), Ms(34.0)).first == 0 && Runs(20000, 60, Ms(22.2), Ms(17.5)).first == 0, "a phone that needs the time itself: never");
		Check(Runs(20000, 30, Ms(450.0), Ms(17.0)).first == 0 && Runs(20000, 30, Ms(41.0), Ms(0.0)).first == 0, "a loading or a pause, or a phone that does not say what its work took: never");
		// (what the tablet showed, picture by picture)
		const double Seen[] = { 33.3, 33.1, 41.0, 40.0, 42.0, 43.5, 44.0, 47.0, 52.0, 58.0, 66.0, 66.0, 74.0, 82.0 };
		Check(Runs(14, 30, [&](int I) { return Seen[I]; }, [](int I) { return 17.0 + I * 0.7; }).second == 7, "the tablet's own stretch: with its fifth held picture, after a fifth of a second and not after nine");
		Check(Runs(6, 60, Ms(22.2), Ms(8.0)).second == Pace::HeldInARow, "at 60 the same");
		// (a screen the system runs slower is not the pacer's mistake: asked ever less often, at most twice a minute in the end)
		const int Ever = Runs(static_cast<int>(600.0 / 0.0444), 30, Ms(44.4), Ms(17.0)).first;
		Check(Ever >= 15 && Ever <= 25, "held for ten minutes whatever is done: " + std::to_string(Ever) + " times and no more");
		Pace::FHeld H;
		for (int I = 0; I < 200; ++I) Pace::FeedHeld(H, 0.0444, 30, 0.017);
		Check(H.Next > Pace::AnewRest, "it did not help: a longer wait");
		for (int I = 0; I < 1800; ++I) Pace::FeedHeld(H, 0.0333, 30, 0.017);
		const int Was = H.Times;
		for (int I = 0; I < Pace::HeldInARow; ++I) Pace::FeedHeld(H, 0.0444, 30, 0.017);
		Check(H.Times == Was + 1 && H.Next == Pace::AnewRest, "a good minute later the first wait again");
		// the pacer's own arithmetic in the first second of each of four minutes half of all wake-ups come 3 to 9 ms
		// late, else none; the seconds with pictures over 41 ms
		const auto Slow = [](bool bCure)
		{
			const double T = 1000.0 / 90.0, Offset = -5.02;
			unsigned Seed = 7;
			const auto Rnd = [&Seed] { Seed = Seed * 1664525u + 1013904223u; return (Seed >> 8) / 16777216.0; };
			const auto Late = [&Rnd](double At) { return std::fmod(At, 60000.0) < 1000.0 && Rnd() < 0.5 ? 3.0 + 6.0 * Rnd() : 0.0; };
			struct FTimer { double P, Base, Last, Now; };
			FTimer A[2] = { { T, 0.0, -1.0, 0.0 }, { T, 0.3, -1.0, 0.3 } };
			std::vector<double> Heard;
			for (double At = 0.0; At < 240000.0; At += T) Heard.push_back(At + 0.6 * Rnd() + Late(At));
			std::sort(Heard.begin(), Heard.end());
			double Work = -99.0, Shown = 0.0, Sum = 0.0;
			int Ticks = 0;
			size_t I = 0;
			Pace::FHeld Held;
			for (;;)
			{
				FTimer& X = A[A[0].Now <= A[1].Now ? 0 : 1];
				if (X.Now > 239000.0) return Sum / 1000.0;
				while (I + 1 < Heard.size() && Heard[I + 1] <= X.Now) ++I;
				const double Q = Heard[I] + Offset;
				if (X.Base + X.P * 1.5 < Q) { do X.Base += X.P; while (X.Base + X.P * 1.5 < Q); X.Base += X.P; }
				else if (const double D = Q - (X.Base + X.P); D >= -X.P / 2.0) { X.P += D / 25.0; X.Base += X.P; }
				double To = X.Base + X.P - 0.05;
				while (To < X.Now) To += X.P;
				X.Now = To + 0.3 * Rnd() + Late(X.Now);
				if (X.Now - Work <= T / 2.0) continue;
				Work = X.Now;
				if (++Ticks < 3) continue;
				Ticks = 0;
				const double F = X.Now - Shown, At = X.Now;
				Shown = At;
				if (F > 41.0) Sum += F;
				if (bCure && Pace::FeedHeld(Held, F / 1000.0, 30, 0.017)) for (int K = 0; K < 2; ++K) A[K] = { T, At + 0.3 * K, -1.0, At + 0.3 * K };
			}
		};
		const double Without = Slow(false), With = Slow(true);
		Check(Without > 20.0 && With < Without / 5.0, "the pacer's own sums, four bad seconds: " + std::to_string(Without) + " s of slow pictures without it, " + std::to_string(With) + " s with it");
		const std::string Perf = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGPerf.cpp");
		const size_t A = Perf.find("static TAutoConsoleVariable<int32> CVarPacerThreads("), T = Perf.find("void ULGPerfSubsystem::TickPacers(double Dt)"), E = Perf.find("void ULGPerfSubsystem::TickPacers(double) {}");
		const std::string Scan = A < T && T != std::string::npos ? Perf.substr(A, T - A) : std::string(), Turn = T < E && E != std::string::npos ? Perf.substr(T, E - T) : std::string();
		Check(Has(Scan, "TEXT(\"lg.PacerAnew\"), 0,") && Has(Turn, "if (CVarPacerAnew.GetValueOnGameThread() != 0)\n	{") && Has(Turn, "bListener = CVarPacerAnew.GetValueOnGameThread() != 0"), "off by default: with 0 nothing of it runs, as in 1.0.50");
		Check(Has(Scan, "RTLD_NOW | RTLD_NOLOAD") && Has(Scan, "Set(!Get());") && Has(Scan, "dlclose(Lib);"), "by the pacer's own switch, and only where the pacer runs at all");
		Check(Has(Turn, "ENQUEUE_RENDER_COMMAND(LGPacersAnew)") && Has(Turn, "RHICmdList.EnqueueLambda(") && !Has(Turn, "\n			MakePacersAnew();"), "on the RHI thread, where the pacer is called and torn down");
		Check(Has(Turn, "bMenuRate ? LGCore::Pace::MenuRate : PlayRate") && Has(Turn, "RHIGetGPUFrameCycles(0) > 0"), "against the rate that is asked for now; a phone that hides its GPU's time is left alone");
		Check(Has(Turn, "GPacerNew.exchange(false)") && Has(Scan, "GPacerNew.store(true);"), "the new threads are let onto every core at once");
		Check(Has(Scan, "Listeners == 1 && FreeAndRaise(Listener)") && Has(Scan, "CoresOf(Tid) < FPlatformMisc::NumberOfCores()"), "the thread that hears the refresh too, when it is the only one it can be");
	}
	std::printf("pace: %d checks, %d failed\n", Checks, Failed);
	return Failed ? 1 : 0;
}
