// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// (art round): engine-free checks of Mardun's freeze struggle and countdown, the giant framing rule and the
// beat after he drowns (LGCore/LGBossStage.h), and the data that carries them: Content/Data/Chapters/chapter2.json
// (the drowned beat, Mardun in his own look in both scenes) and Content/Data/Bosses.json (the Drowned and the Wickeye
// on their own rebuilt bodies, Mardun's key and rim light). Built and run by Tests/run-controls-tests.sh.
#include "LGCore/LGBossStage.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

using namespace LGCore::BossStage;

namespace
{
	int Checks = 0, Failures = 0;
	std::string Group;
	void Check(bool bOk, const std::string& What)
	{
		++Checks;
		if (bOk) return;
		if (++Failures <= 60) std::printf("  FAIL [%s] %s\n", Group.c_str(), What.c_str());
	}
	std::string Num(double X) { char B[32]; std::snprintf(B, sizeof B, "%.3f", X); return B; }
	std::string Read(const std::string& Path)
	{
		std::ifstream F(Path);
		std::stringstream S;
		S << F.rdbuf();
		return S.str();
	}
	// the text of the JSON object that follows "Key": (brace-matched; good enough for our own data files)
	std::string Object(const std::string& J, const std::string& Key, size_t From = 0)
	{
		const size_t K = J.find("\"" + Key + "\"", From);
		if (K == std::string::npos) return "";
		const size_t B = J.find('{', K);
		if (B == std::string::npos) return "";
		int Depth = 0;
		for (size_t I = B; I < J.size(); ++I)
		{
			if (J[I] == '{') ++Depth;
			else if (J[I] == '}' && --Depth == 0) return J.substr(B, I - B + 1);
		}
		return "";
	}
	bool Has(const std::string& S, const std::string& What) { return S.find(What) != std::string::npos; }
}

int main(int Argc, char** Argv)
{
	const std::string Ue5 = Argc > 1 ? Argv[1] : "..";

	Group = "freeze pulses";
	{
		float Last = 0.f;
		for (int I = 0; I < NumPulses; ++I)
		{
			const float At = PulseAt(I);
			Check(At > Last && At < FreezeSeconds - 0.8f, "pulse " + std::to_string(I) + " at " + Num(At) + " s, in order and before the break-free");
			if (I > 1) Check(At - PulseAt(I - 1) <= PulseAt(I - 1) - PulseAt(I - 2) + 1e-4f, "pulses come closer together (" + std::to_string(I) + ")");
			Check(PulseStrength(I) > (I ? PulseStrength(I - 1) : 0.f), "pulse " + std::to_string(I) + " strains harder than the one before");
			Check(PulseCrossed(At - 0.01f, At) == I && PulseCrossed(At, At + 0.01f) == -1, "pulse " + std::to_string(I) + " is crossed exactly once");
			Last = At;
		}
		Check(PulseAt(-1) < 0.f && PulseAt(NumPulses) < 0.f && PulseStrength(NumPulses) == 0.f, "no pulse outside the list");
		Check(PulseAt(0) <= 0.7f, "the first strain comes within 0.7 s: he never stands still");
		// no still stretch longer than 1.2 s anywhere in the freeze
		float Prev = 0.f;
		for (int I = 0; I < NumPulses; ++I) { Check(PulseAt(I) - Prev <= 1.2f, "gap before pulse " + std::to_string(I) + " <= 1.2 s"); Prev = PulseAt(I); }
		Check(FreezeSeconds - Prev <= 1.3f, "the last pulse is close to the break-free");
		// stepping the freeze at 60 fps crosses every pulse once
		int Seen = 0;
		for (float T = 0.f; T < FreezeSeconds; T += 1.f / 60.f) Seen += PulseCrossed(T, T + 1.f / 60.f) >= 0;
		Check(Seen == NumPulses, "60 fps crosses " + std::to_string(Seen) + " pulses");
		// at a hitchy 5 fps every pulse is still played (one per frame at most, none lost)
		Seen = 0;
		for (float T = 0.f; T < FreezeSeconds; T += 0.2f) Seen += PulseCrossed(T, T + 0.2f) >= 0;
		Check(Seen == NumPulses, "5 fps crosses " + std::to_string(Seen) + " pulses");
		for (int I = 0; I < 6; ++I) Check(std::strncmp(PulseClip(I), "Foe_Hit", 7) == 0, std::string("pulse clip ") + PulseClip(I) + " is a hit reaction (every body has one)");
		Check(std::strcmp(PulseClip(0), PulseClip(1)) != 0 && std::strcmp(PulseClip(1), PulseClip(2)) != 0, "the jerks alternate sides");
	}

	Group = "freeze shake";
	{
		Check(ShakeCm(-0.1f) == 0.f && ShakeCm(FreezeSeconds) == 0.f && ShakeCm(FreezeSeconds + 1.f) == 0.f, "no shake outside the freeze");
		for (float T = 0.f; T < FreezeSeconds; T += 0.05f) Check(ShakeCm(T) >= 0.4f && ShakeCm(T) <= 6.f, "shake at " + Num(T) + " s in 0.4..6 cm (" + Num(ShakeCm(T)) + ")");
		for (int I = 0; I < NumPulses; ++I) Check(ShakeCm(PulseAt(I) + 0.02f) > ShakeCm(PulseAt(I) - 0.05f) + 0.5f, "a burst after pulse " + std::to_string(I));
		Check(ShakeCm(PulseAt(5) + 0.02f) > ShakeCm(PulseAt(0) + 0.02f), "the last burst is the strongest");
	}

	Group = "freeze countdown";
	{
		FreezeCue C = Cue(0.f);
		Check(C.Seconds == 7 && std::fabs(C.Fraction - 1.f) < 1e-5f && !C.bWarn, "starts at 7 s shown (6.5 rounded up), full, no warning");
		C = Cue(0.6f);
		Check(C.Seconds == 6, "0.6 s in: 6 s shown (" + std::to_string(C.Seconds) + ")");
		C = Cue(FreezeSeconds - 1.0f);
		Check(C.bWarn && C.Seconds == 1, "1 s left: the warning");
		C = Cue(FreezeSeconds - FreezeWarnSeconds - 0.01f);
		Check(!C.bWarn, "just before the warning window: none");
		C = Cue(FreezeSeconds + 0.5f);
		Check(C.Seconds == 0 && C.Fraction == 0.f && !C.bWarn && CueLine(FreezeSeconds + 0.5f)[0] == 0, "after: nothing shown");
		C = Cue(-1.f);
		Check(C.Seconds == 7, "a negative time reads as the start");
		float LastF = 2.f;
		int Changes = 0;
		for (float T = 0.f; T < FreezeSeconds + 0.2f; T += 1.f / 30.f)
		{
			const FreezeCue K = Cue(T);
			Check(K.Fraction <= LastF + 1e-6f, "the ring only empties (" + Num(T) + ")");
			LastF = K.Fraction;
			Changes += CueChanged(T, T + 1.f / 30.f);
		}
		// 7 -> 6 -> 5 -> 4 -> 3 -> 2, the warning at 1.5 s left, then 1 and 0: at most one line a second
		Check(Changes >= 6 && Changes <= 9, "the line changes " + std::to_string(Changes) + " times over the freeze");
		Check(std::string(CueLine(0.2f)) == "Frozen 7 s: strike now" && std::string(CueLine(3.0f)) == "Frozen 4 s: strike now", "the lines read the seconds left");
		Check(std::string(CueLine(FreezeSeconds - 0.3f)) == "He's breaking free!", "the warning line");
		for (float T = 0.f; T < FreezeSeconds; T += 0.1f) Check(std::strlen(CueLine(T)) <= 24, "the line fits a phone toast (" + std::string(CueLine(T)) + ")");
	}

	Group = "framing";
	{
		// Mardun: scale 2.4 x ~190 cm = ~456 cm; the fight lens has a ~50 degree vertical field on a 20:9 phone
		const float Body = 456.f, VFov = 50.f;
		for (float Dist = 150.f; Dist <= 1200.f; Dist += 50.f)
		{
			const float Arm = FrameArm(Body, Dist, VFov, MardunFill, MardunMinArm, MardunMaxArm);
			Check(Arm >= MardunMinArm && Arm <= MardunMaxArm, "arm in range at " + Num(Dist) + " cm (" + Num(Arm) + ")");
			const float Fill = FrameFill(Body, Arm + Dist, VFov);
			// close in he fills more than the target (never cropped past 100%), far out the arm is at its minimum
			if (Arm > MardunMinArm + 1.f && Arm < MardunMaxArm - 1.f) Check(std::fabs(Fill - MardunFill) < 0.01f, "fill " + Num(Fill) + " at " + Num(Dist) + " cm");
			Check(Fill <= 1.0f, "never wider than the frame at " + Num(Dist) + " cm (" + Num(Fill) + ")");
			if (Dist <= 500.f) Check(Fill >= 0.4f, "near him (" + Num(Dist) + " cm) he fills >= 40% of the frame (" + Num(Fill) + ")");
		}
		Check(FrameArm(Body, 300.f, VFov, MardunFill, MardunMinArm, MardunMaxArm) >= FrameArm(Body, 700.f, VFov, MardunFill, MardunMinArm, MardunMaxArm), "further from him, the lens comes in");
		Check(FrameFill(Body, 0.f, VFov) == 0.f && FrameFill(0.f, 500.f, VFov) == 0.f, "degenerate inputs give no fill");
		Check(FrameArm(0.f, 300.f, VFov, MardunFill, MardunMinArm, MardunMaxArm) == MardunMaxArm, "no body: the arm stays at its maximum");
		// for comparison: arm ~950 at 700 cm put him at ~24% of the frame ("small and far")
		Check(FrameFill(Body, 950.f + 700.f, VFov) < 0.3f, "the old framing was under 30% (" + Num(FrameFill(Body, 1650.f, VFov)) + ")");
	}

	Group = "mardun face";
	{
		const FaceWeights Rest = MardunFace(false, 0.f, false, -1.f);
		Check(Rest.BrowDown > 0.3f && Rest.JawOpen == 0.f && Rest.Snarl == 0.f, "a resting scowl, mouth shut");
		const FaceWeights Roar = MardunFace(true, 1.f, false, -1.f);
		Check(Roar.JawOpen > 0.8f && Roar.BrowDown >= 0.99f, "a slam's wind-up ends in a roar");
		Check(MardunFace(true, 0.3f, false, -1.f).JawOpen < Roar.JawOpen, "the roar builds through the wind-up");
		Check(MardunFace(false, 0.f, true, -1.f).JawOpen > 0.f, "the link glowing: a gasp");
		for (int I = 0; I < NumPulses; ++I)
		{
			const FaceWeights A = MardunFace(false, 0.f, false, PulseAt(I) + 0.05f), B = MardunFace(false, 0.f, false, PulseAt(I) - 0.02f);
			Check(A.Snarl >= B.Snarl && A.JawOpen > B.JawOpen, "a strain shows on his face (pulse " + std::to_string(I) + ")");
		}
		for (float T = 0.f; T < FreezeSeconds; T += 0.1f)
		{
			const FaceWeights F = MardunFace(false, 0.f, false, T);
			Check(F.Snarl >= 0.55f && F.Snarl <= 1.f && F.JawOpen >= 0.2f && F.JawOpen <= 1.f && F.BrowDown == 1.f, "frozen: a grimace the whole time (" + Num(T) + ")");
		}
		Check(MardunFace(false, 0.f, false, FreezeSeconds + 0.1f).Snarl == 0.f, "free again: the grimace goes");
	}

	Group = "drowned beat";
	{
		Check(DrownedSink(0.f) == 0.f && DrownedSink(-1.f) == 0.f, "he sinks from where he fell");
		float Last = 0.f;
		for (float T = 0.05f; T <= DrownedBeatSeconds + 1.f; T += 0.05f) { Check(DrownedSink(T) >= Last, "only sinks (" + Num(T) + ")"); Last = DrownedSink(T); }
		Check(std::fabs(DrownedSink(DrownedBeatSeconds) - DrownedSinkCm) < 0.01f && std::fabs(DrownedSink(10.f) - DrownedSinkCm) < 0.01f, "holds at the chest");
		Check(DrownedSinkCm < 456.f * 0.4f, "his head and shoulders stay above the ice");
		Check(DrownedBeatSeconds >= 1.5f && DrownedBeatSeconds <= 3.f, "the beat is short (1.5-3 s)");
	}

	Group = "Bosses.json";
	{
		const std::string J = Read(Ue5 + "/LastGod/Content/Data/Bosses.json");
		Check(!J.empty(), "Bosses.json read");
		const std::string Dr = Object(J, "Drowned", J.find("\"Thornwarden\""));
		Check(Has(Dr, "\"body\": \"Drowned9\""), "the Drowned wear the rebuilt concept-9 body");
		Check(!Has(Dr, "bodyMaterial"), "no single water material over the whole Drowned (the flat black look)");
		const std::string Hu = Object(J, "Hunter");
		Check(Has(Hu, "\"body\": \"Wickeye10\""), "the Wickeye wears the rebuilt concept-10 body");
		const std::string Ma = Object(J, "Mardun");
		Check(Has(Ma, "\"key\"") && Has(Ma, "\"rim\""), "Mardun has a key and a rim light in his fight");
		Check(Has(Ma, "/Game/Characters/V06/Mardun/SKM_Mardun"), "Mardun wears his own body copy with its HD material set (MI_Mardun_*)");
	}

	Group = "staged retry";
	{
		// (nine falls in the Raincaller Captain's later stages, each sent back to his first at full
		// health): the retry plays from the stage reached
		const float Captain[2] = { 0.65f, 0.3f };
		Check(RetryHealth(Captain, 2, 0) == 1.f, "a fall in the first stage: the boss at full health");
		Check(RetryHealth(Captain, 2, 1) == 0.65f, "a fall in the second stage: he comes back at 65%, the first stage's end");
		Check(RetryHealth(Captain, 2, 2) == 0.3f, "a fall in the last (the kill) stage: he comes back at 30%");
		Check(RetryHealth(Captain, 2, 5) == 0.3f && RetryHealth(nullptr, 0, 1) == 1.f && RetryHealth(Captain, 2, -1) == 1.f, "outside the chain: nothing kept");
		const float Odd[2] = { 1.f, 0.f };
		Check(RetryHealth(Odd, 2, 1) == 1.f && RetryHealth(Odd, 2, 2) == 1.f, "a share outside 0..1 is no stage's end");
		const std::string Gm = Read(Ue5 + "/LastGod/Source/LastGod/Private/LGGameMode.cpp");
		Check(Has(Gm, "KeepBossStage();\n\t\tDirector->Respawn();") && Has(Gm, "LGCore::BossStage::RetryHealth(") && Has(Gm, "ApplyBossStage(DeltaSeconds);") && Has(Gm, "StandBackUp(RetryBossShare)"), "the retry keeps the stage before the checkpoint's beat and applies it to the boss that stands up");
	}

	Group = "last lantern";
	{
		Check(AfterLastLantern(0.29f) == LastLanternLeft && AfterLastLantern(0.05f) == 0.05f, "the last lantern broken leaves him at most LastLanternLeft, never heals him");
		Check(LastLanternAt <= 0.3f + 1e-6f && LastLanternStagger >= 2.f, "lit in the last stage (chapter 11's 30%), down long enough to close in");
		const std::string Fo = Read(Ue5 + "/LastGod/Source/LastGod/Private/LGFoes.cpp");
		Check(Has(Fo, "GetHealthFraction() <= LGCore::BossStage::LastLanternAt") && Has(Fo, "BreakLastLantern(TEXT(\"heavy blow\"))") && Has(Fo, "BreakLastLantern(TEXT(\"PULL\"))") && Has(Fo, "bLastSceneOverride && !bLastLantern"),
			"the story Warden lights the last lantern in his last stage and a heavy blow or PULL breaks it");
	}

	Group = "headline foe";
	{
		// (296 blows of 15 in the Captain's fight, nine falls for the expert bot): a third lighter, and the fight
		// shorter (800 of health, not 1,000)
		Check(HeadlineBlow >= 0.55f && HeadlineBlow <= 0.75f && 15.f * HeadlineBlow < 10.5f, "a headline foe that is not a boss lands about two thirds of a blow");
		const std::string En = Read(Ue5 + "/LastGod/Source/LastGod/Private/LGEnemy.cpp");
		Check(Has(En, "From && From->bLastSceneOverride && !From->IsBoss() ? Blow * LGCore::BossStage::HeadlineBlow : Blow"), "every foe blow to Arin goes through it (CurveBlow)");
		const std::string Hud = Read(Ue5 + "/LastGod/Source/LastGod/Private/LGHUD.cpp");
		Check(Has(Hud, "E->IsBoss() || E->bLastSceneOverride"), "and his name keeps the boss bar while the Rain-Wraith is about");
	}

	std::printf("boss stage: %d checks, %d failed\n", Checks, Failures);
	return Failures ? 1 : 0;
}
