// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// what the weakest Android phones get on their own (Config/DefaultDeviceProfiles.ini, Android_LowEnd_MaliG5x): the rules
// behind it and its wiring, each behind a console variable whose default is what every other phone did before. Who is in that
// group, and that nobody else takes a value of it, is held by LGTierRulesTests.cpp.
#include "LGCore/LGFXCap.h"
#include "LGCore/LGGraphics.h"
#include "LGCore/LGRules.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

namespace
{
	int Checks = 0, Failures = 0;
	void Check(bool bOk, const std::string& What) { ++Checks; if (!bOk) { ++Failures; std::printf("  FAIL [weak phones] %s\n", What.c_str()); } }
	std::string Read(const std::string& P) { std::ifstream F(P); std::stringstream S; S << F.rdbuf(); return S.str(); }
	bool Has(const std::string& Text, const std::string& What) { return Text.find(What) != std::string::npos; }
	bool Before(const std::string& Text, const std::string& A, const std::string& B) { const size_t I = Text.find(A), J = Text.find(B); return I != std::string::npos && J != std::string::npos && I < J; }
	// a function's text, from its head to the closing brace in the first column
	std::string Body(const std::string& Text, const std::string& Head)
	{
		const size_t A = Text.find(Head);
		if (A == std::string::npos) return "";
		const size_t B = Text.find("\n}\n", A);
		return Text.substr(A, B == std::string::npos ? std::string::npos : B - A);
	}
}

int main(int Argc, char** Argv)
{
	const std::string Root = Argc > 1 ? Argv[1] : ".", Src = Root + "/LastGod/Source/LastGod/";

	// ---- FURY behind the loading screen (lg.WarmFury, lg.GateDrawSeconds)
	{
		using namespace LGCore::FXCap;
		Check(!GateDraws(false, 1.f, false) && !GateDraws(true, 0.f, false) && !GateDraws(false, 0.f, false), "a phone without both variables lifts the gate as before");
		Check(GateDraws(true, 1.f, false) && !GateDraws(true, 1.f, true), "the effects run before a fight's map, not before the title screen");
		Check(!GateDrawDone(0.5f, 40, 1.f), "half a second is not yet the second asked for");
		Check(!GateDrawDone(2.1f, 2, 1.f), "one frame of two seconds (a program linking) does not end it");
		Check(GateDrawDone(1.f, GateDrawFrames, 1.f), "a second and ten frames end it");
		Check(GateDrawDone(7.f, 2, 1.f) && !GateDrawDone(6.9f, 9, 1.f), "and seven seconds end it at any rate (the gate's cap sooner)");
		// two long frames, then frames of 55 ms
		float T = 0.f; int N = 1;
		for (float Dt : { 0.055f, 2.088f, 0.845f }) { T += Dt; Check(!GateDrawDone(T, N++, 0.4f), "two long frames fall behind the card"); }
		while (!GateDrawDone(T += 0.055f, N++, 0.4f)) {}
		Check(T < 3.6f && T < GateDrawLead, "and they are through within 3.6 s there: begun so long before the cap, the card goes at the cap");
		// the start gets no longer by it: the effects run inside the half second the gate waits anyway, or before its cap
		Check(!GateDrawStarts(false, 20.9f, 25.f) && GateDrawStarts(false, 21.f, 25.f) && GateDrawStarts(true, 3.f, 25.f), "they begin when the last pipeline is in, or 4 s before the cap");
		for (float Dt : { 1.f / 60.f, 1.f / 30.f, 0.05f })
		{
			// (they are made in the first frame that counts as clear)
			float Clear = Dt, Drawn = 0.f; int F = 1;
			while (Clear < 0.5f) { Clear += Dt; Drawn += Dt; ++F; }
			Check(GateDrawDone(Drawn, F, 0.4f), "at " + std::to_string(static_cast<int>(1.f / Dt + 0.5f)) + " pictures a second they are done when the half second is up");
		}

		const std::string Mode = Read(Src + "Private/LGGameMode.cpp"), Hud = Read(Src + "Private/LGHUD.cpp"), Fx = Read(Root + "/LastGod/Content/Data/FX.json"), Combo = Read(Src + "Private/LGComboComponent.cpp");
		Check(Has(Mode, "TEXT(\"lg.WarmFury\"), 0,") && Has(Mode, "TEXT(\"lg.GateDrawSeconds\"), 0.f,"), "both are off by default: every other phone as before");
		Check(Has(Body(Mode, "void ALGGameMode::WarmFuryUnderGate("), "if (CVarWarmFury.GetValueOnGameThread() == 0) return;"), "without lg.WarmFury nothing more is warmed");
		Check(Has(Body(Mode, "void ALGGameMode::WarmFuryUnderGate("), "if (IsMenuBackdrop()) return;"), "nor at the title screen, where no card would hide the freeze");
		for (const char* Ev : WarmedFuryEvents) Check(Has(Fx, "\"" + std::string(Ev) + "\""), std::string("FX.json has the event ") + Ev);
		for (const char* P : { ShockwavePath, ScorchPath, RingPath }) Check(Has(Combo, P), std::string("the blow's own asset is the one warmed: ") + P);
		const std::string Draw = Body(Mode, "void ALGGameMode::DrawFuryUnderGate()"), End = Body(Mode, "void ALGGameMode::EndFuryUnderGate()"), Lift = Body(Hud, "void ALGHUD::LiftGate("), Tick = Body(Hud, "void ALGHUD::TickLoadingGate(");
		Check(Before(Draw, "C->SetForceSolo(true);", "C->Activate(true);") && Before(Draw, "C->SetTickableWhenPaused(true);", "C->Activate(true);"), "each effect keeps its own clock before it starts: the world is paused");
		Check(Has(Draw, "GateDrawn.Add(C);") && Has(Draw, "GateDrawn.Add(D);") && Has(Draw, "GateDrawn.Add(A);") && Has(End, "C->DestroyComponent();") && Has(End, "A->Destroy();"), "all that was made for it is taken away");
		Check(Before(Lift, "Mode->EndFuryUnderGate();", "bGateUp = false;") && Before(Lift, "Mode->EndFuryUnderGate();", "SetGamePaused(World, false)"), "before the card lifts and the world runs");
		Check(Before(Tick, "bGatePaused = UGameplayStatics::SetGamePaused(World, true);", "DrawFuryUnderGate();") && Has(Tick, "const bool bDrawsFury = GMode && GMode->GateDrawsFury();") && Has(Tick, "else if (bDrawsFury && LGCore::FXCap::GateDrawStarts("), "the world is paused while they run, and only for a phone that asks for them");
		Check(Before(Tick, "AskForFuryUnderGate()) Pending = FMath::Max(1u, Pending);", "GateDrawStarts(Pending == 0 && Loading == 0,") && Before(Tick, "DrawFuryUnderGate();", "bBodiesDressed = true;"), "asked for first, then run in the wait before the bodies are dressed: a long frame of dressing lifts the gate at once, and nothing is left to do");
		Check(Before(Body(Mode, "void ALGGameMode::WarmFuryUnderGate("), "if (bFuryAsked) return;", "FuryEffects(Systems, Decals);") && Has(Body(Mode, "bool ALGGameMode::AskForFuryUnderGate()"), "return bFuryAsked;"), "once a map, and no pawn yet means not yet");
		Check(Has(Tick, "if (bDrawsFury && GateTime < GateCap && !LGCore::FXCap::GateDrawDone("), "the cap has the last word, whatever they are doing");
		Check(Has(End, "N->GetLastRenderTimeOnScreen() < 0.f") && Before(End, "of FURY's %d effects behind the card the renderer drew", "C->DestroyComponent();"), "the log says whether the renderer had them in the picture");
	}

	// ---- what Arin uses does not go with the small props (lg.CullShare 6, lg.CullKeepUsed)
	{
		using namespace LGCore;
		const float Scale = 0.55f;
		auto Real = [Scale](float R) { return UsedDrawDistance(R, PhoneDrawDistance(R, 6.f, Scale)) * Scale; };
		Check(PhoneDrawDistance(14.f, 6.f, Scale) * Scale < 500.f && PhoneDrawDistance(30.f, 6.f, Scale) * Scale < 1100.f, "by the share alone a lantern's glow goes under 5 m, a hook's ring under 11");
		bool bLive = true, bAll = true;
		for (float R = 3.f; R < AlwaysDrawnRadius; R += 0.5f)
		{
			bLive = bLive && Real(R) >= (R < 100.f ? 3500.f : R < 300.f ? 7000.f : 14000.f) * Scale - 0.1f;
			bAll = bAll && Real(R) >= PhoneDrawDistance(R, 6.f, Scale) * Scale;
		}
		Check(bLive && bAll, "none of them goes sooner than in 1.0.48, at any size, nor sooner than the share says");
		Check(Real(14.f) > 1900.f && Real(30.f) > 1600.f, "the lantern to 19 m, and the ring past the chain's reach of 16 m (TautHold::MaxRangeM)");
		{
			auto Low = [Scale](float R, bool bUsed) { const float D = PhoneDrawDistance(R, 4.f, Scale); return (bUsed ? UsedDrawDistance(R, D) : D) * Scale; };
			Check(Low(14.f, false) < 800.f && Low(14.f, true) > 1900.f, "a tithe lantern's glow: 7 m by the share alone, 19 m now, so it shows from the 13 m at which he is told of it");
			bool bNoFarther = true;
			for (float R = 3.f; R < AlwaysDrawnRadius; R += 0.5f) bNoFarther = bNoFarther && Low(R, true) <= std::fmax(Low(R, false), (R < 100.f ? 3500.f : R < 300.f ? 7000.f : 14000.f) * Scale) + 0.1f;
			Check(bNoFarther, "and nothing is drawn farther than in 1.0.48 or than the share says already");
		}
		Check(UsedDrawDistance(900.f, PhoneDrawDistance(900.f, 6.f, Scale)) == 0.f, "what is always drawn stays so");
		const std::string Perf = Read(Src + "Private/LGPerf.cpp");
		Check(Has(Perf, "TEXT(\"lg.CullKeepUsed\"), 1,") && Has(Body(Perf, "static float PropDrawDistance("), "CVarCullKeepUsed.GetValueOnGameThread() != 0 &&") && Has(Body(Perf, "static float PropDrawDistance("), ": D;"), "the same on every phone by default: at an iPhone's 2 per cent a tithe lantern's flame went at 5.6 m and the cage looked unlit (0: by its size alone)");
	}

	// ---- 25 s of loading at most, on the weakest phones as on every other
	{
		std::stringstream Ini(Read(Root + "/LastGod/Config/DefaultDeviceProfiles.ini"));
		std::string Line, Longer;
		while (std::getline(Ini, Line)) if (Line.rfind("+CVars=lg.Gate", 0) == 0 && Line.rfind("+CVars=lg.GateDrawSeconds=", 0) != 0) Longer += " " + Line;
		Check(Longer.empty(), "no profile gives the loading screen a time of its own:" + Longer);
		const std::string Hud = Read(Src + "Private/LGHUD.cpp"), Tick = Body(Hud, "void ALGHUD::TickLoadingGate(");
		Check(Has(Hud, "TEXT(\"lg.GateCapTitle\"), 25.f,") && Has(Tick, "GateCap = FMath::Min(GateCap, CVarGateCapTitle.GetValueOnGameThread());") && Has(Tick, "Title->IsMenuBackdrop()"), "the title screen gives up at 25 s as on every phone, whatever lg.GateCap says");
		Check(Before(Tick, "GateCapTitle", "GateTime += RealDt;") && Has(Tick, "!FParse::Value(LGLaunch::Line(), TEXT(\"devGateCap=\"), Asked)"), "decided on the first frame, and the command line has the last word there too");
	}

	// ---- the sky light captured once (r.SkyLight.RealTimeReflectionCapture 0)
	{
		using LGCore::Graphics::SkyCaptureNear;
		// (Scripts/build_chapter1.py build_sky: a dome of 500 m at the origin; build_part1.py sky_and_light: 700 m; the light 5 m up)
		struct FDome { const char* What; float Radius, Off; };
		for (const FDome& D : { FDome{ "the village", 50000.f, 500.f }, FDome{ "a chapter's own map", 70000.f, 500.f }, FDome{ "a dome 200 m off the light", 70000.f, 20000.f } })
		{
			const float Near = SkyCaptureNear(D.Radius, D.Off);
			Check(Near > 0.f && Near < 150000.f, std::string("the threshold is nearer than the engine's: ") + D.What);
			// every direction of a cube's face, from the light set off the middle towards it: the dome must be deeper than the near plane
			float Least = 1.0e9f;
			for (int Y = -20; Y <= 20; ++Y)
				for (int Z = -20; Z <= 20; ++Z)
				{
					const float U = Y / 20.f, V = Z / 20.f, L = std::sqrt(1.f + U * U + V * V), Dx = 1.f / L, Dy = U / L, Dz = V / L;
					for (int A = 0; A < 3; ++A)
					{
						const float Ox = A == 0 ? D.Off : 0.f, Oy = A == 1 ? D.Off : 0.f, Oz = A == 2 ? D.Off : 0.f;
						const float B = Ox * Dx + Oy * Dy + Oz * Dz, Far = -B + std::sqrt(B * B - D.Off * D.Off + D.Radius * D.Radius);
						Least = std::fmin(Least, Far * Dx);
					}
				}
			Check(Near < Least, std::string("no part of the dome is cut away: ") + D.What);
		}
		Check(std::fabs(SkyCaptureNear(50000.f, 500.f) - 27150.f) < 60.f, "about 271 m in the village");
		Check(SkyCaptureNear(0.f, 0.f) == 0.f && SkyCaptureNear(1000.f, 2000.f) == 0.f, "no dome, or a light outside it: the engine's own threshold stays");
		const std::string Look = Read(Src + "Private/LGLookSubsystem.cpp");
		Check(Has(Look, "if (Sky && SkyOnce()) CaptureSkyOnce(Sky, false);\n\telse if (Sky) Sky->RecaptureSky();") && Has(Body(Look, "static bool SkyOnce()"), "return AllTheTime && AllTheTime->GetInt() == 0;"), "only a phone that captures once takes another way: every other one captures as before");
		const std::string Once = Body(Look, "void ULGLookSubsystem::CaptureSkyOnce("), Again = Body(Look, "void ULGLookSubsystem::TickSkyOnce("), Domes = Body(Look, "uint32 ULGLookSubsystem::LookAtDomes(");
		Check(Before(Once, "Sky->SkyDistanceThreshold = Near;", "Sky->RecaptureSky();"), "the threshold is set before the capture");
		// the capture is made in the frame it is asked for, and a dome has no part in the picture until its own program is compiled
		using LGCore::Graphics::SkyOnceAgain;
		Check(!SkyOnceAgain(false, 0, 0, true) && SkyOnceAgain(true, 7, 0, true), "a first start: the dome comes in seconds after the look, and the light is taken then");
		Check(!SkyOnceAgain(true, 7, 7, false), "nothing new in the sky: no capture in play");
		Check(SkyOnceAgain(true, 9, 7, false) && !SkyOnceAgain(false, 9, 7, true), "another dome (the drums' yard): once more, when every dome that shows is drawn");
		Check(SkyOnceAgain(true, 7, 7, true) && !SkyOnceAgain(true, 0, 7, false) && !SkyOnceAgain(true, 0, 7, true), "the same dome made anew: again; no dome at all: the light stays");
		Check(Has(Domes, "It->IsHidden() || !C->IsVisible()") && Has(Domes, "if (!C->GetSceneProxy()) { bAllDrawn = false; continue; }"), "a hidden dome does not count, one that is not drawn yet is waited for");
		Check(Before(Again, "if (!SkyOnce()) return;", "FPlatformTime"), "every other phone goes back at once");
		const std::string Hud = Read(Src + "Private/LGHUD.cpp"), Lift = Body(Hud, "void ALGHUD::LiftGate(");
		Check(Has(Body(Hud, "void ALGHUD::Tick("), "Look->TickSkyOnce();") && Has(Hud, "SetTickableWhenPaused(true);"), "it is looked after while the loading screen holds the world, and in play");
		Check(Before(Lift, "Mode->EndFuryUnderGate();", "Look->TickSkyOnce(true);") && Before(Lift, "Look->TickSkyOnce(true);", "bGateUp = false;"), "and taken once more behind the card, FURY's own light gone");
	}

	if (Failures) { std::printf("weak phones: %d of %d checks FAILED\n", Failures, Checks); return 1; }
	std::printf("weak phones: %d checks passed\n", Checks);
	return 0;
}
