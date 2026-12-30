// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// At about 4 pictures a second Arin stood up and his father was gone in the middle of "Long ago, seven gods", the lens
// showed a leg and snow for the rest of his lines, and the ash that carries him was never seen. The director's clock
// counts at most 0.1 s of a frame; the stage's own clock (ALGGameMode::StageTime: the kneel's hold, the roar, the ash's
// rise, the father gone) counted the whole frame, and the ash's cloud had a life in the world's seconds. Engine-free:
// the stage's frames as the level makes them, at 2 to 60 pictures a second and with single long frames, old way and
// new. Built and run by Tests/run-tests.sh. scene-clock-tests <repo>
#include "LGCore/LGFlow.h"
#include "LGCore/LGForge.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace
{
	int Checks = 0, Failures = 0;
	void Check(bool bOk, const std::string& What)
	{
		++Checks;
		if (bOk) return;
		if (++Failures <= 60) std::printf("  FAIL [scene clock] %s\n", What.c_str());
	}
	std::string Num(double X) { char B[32]; std::snprintf(B, sizeof B, "%.2f", X); return B; }
	std::string ReadFile(const std::string& P)
	{
		std::ifstream F(P);
		std::stringstream S;
		S << F.rdbuf();
		return S.str();
	}
	bool Has(const std::string& Hay, const std::string& Needle) { return !Hay.empty() && Hay.find(Needle) != std::string::npos; }

	using LGCore::Flow;
	namespace Forge = LGCore::Forge;

	// what the scene showed, each by the second of the SCENE (the director's clock) at which it happened; -1: never
	struct FRun
	{
		double RoarAt = -1., AshRaisedAt = -1., CloudGoneAt = -1., GoneAt = -1., KneelOverAt = -1., HeldAt = -1., EndsAt = -1., KneelLeadMost = 0.;
		int Roars = 0, AshRaises = 0, KneelStarts = 1, SetBacks = 0;
	};
	// ALGGameMode::Tick in the Awakening stage, then the director's (LGGameMode.cpp, LGChapter.cpp). Steps: the frames' lengths in
	// the world's seconds, round and round. The carrying and the ash's cards go by the director's clock already (LGCore::Forge)
	FRun Play(const std::vector<double>& Steps, bool bSwitch)
	{
		FRun R;
		float Stage = 0.f, Scene = 0.f, Left = Flow::AwakeningSeconds;   // (StageTime, CutsceneTime, CinematicLeft)
		// the kneel's clip: seconds of AwakeningKneelDown, played by the world's time; over at its end unless held
		float Clip = 0.f;
		bool bClip = true, bHeld = false, bRoared = false, bGone = false;
		double CloudLife = -1.;   // (the cloud actor's own life, the world's seconds: SetLifeSpan)
		bool bCloud = false;
		for (size_t N = 0; N < 100000; ++N)
		{
			const float Dt = static_cast<float>(Steps[N % Steps.size()]);
			// the engine: a clip that plays goes on by the frame, an actor's life runs out
			if (bClip && !bHeld && !bRoared && (Clip += Dt) >= Flow::AwakeningKneelDown) { bClip = false; if (R.KneelOverAt < 0.) R.KneelOverAt = Scene; }
			if (bCloud && CloudLife > 0. && (CloudLife -= Dt) <= 0.) { bCloud = false; R.CloudGoneAt = Scene; }
			// the stage
			const float Step = Flow::SceneStep(bSwitch, true, Dt);
			Stage += Step;
			if (Stage >= Flow::AwakeningRoarAt && Stage - Step < Flow::AwakeningRoarAt) { ++R.Roars; bRoared = true; if (R.RoarAt < 0.) R.RoarAt = Scene; }
			// (TickFatherTaken: TickAsh first, then the rise, then gone)
			if (bCloud && Flow::AshOver(bSwitch, true, Stage - Flow::FatherAshAt)) { bCloud = false; R.CloudGoneAt = Scene; }
			if (!bGone && Stage >= Flow::FatherAshAt && Stage - Step < Flow::FatherAshAt)
			{
				++R.AshRaises;
				R.AshRaisedAt = Scene;
				bCloud = true;
				CloudLife = bSwitch ? -1. : Flow::AshLasts(true);
			}
			// (CarryFather hides him in the ash at Forge::TakenHide of the director's clock; the stage's own rule is the scene's end)
			if (!bGone && (Flow::FatherGone(true, Flow::EStage::Awakening, Stage) || Scene + std::fmin(Dt, 0.1f) >= Forge::TakenHide)) { bGone = true; R.GoneAt = Scene; }
			if (Stage < Flow::AwakeningKneelSeconds && !bRoared)
			{
				if (!bClip && Stage < Flow::AwakeningKneelSeconds - 0.5f) { bClip = true; bHeld = false; Clip = std::fmin(Stage, Flow::AwakeningKneelHoldAt); ++R.KneelStarts; }
				if (bSwitch && bClip)
					if (const float Held = Flow::KneelHeld(Clip, Stage); Held < Clip) { Clip = Held; ++R.SetBacks; }
				if (Stage >= Flow::AwakeningKneelHoldAt && bClip && !bHeld) { bHeld = true; R.HeldAt = Scene; }
				if (bClip && !bHeld && Clip - Stage > R.KneelLeadMost) R.KneelLeadMost = Clip - Stage;
			}
			Left -= std::fmin(Dt, 0.1f);
			// the director, after the stage
			Scene += std::fmin(Dt, 0.1f);
			if (Left <= 0.f || Scene >= Flow::AwakeningSeconds) { R.EndsAt = Scene; break; }
		}
		if (bCloud) R.CloudGoneAt = R.EndsAt;   // (BeginStage(Trial): EndAsh)
		return R;
	}

	// Chapter I's ending: CompleteTimer = 3 + the scene's seconds; the next part's card when it runs out. The scene's second then
	double CardAt(double Fps, bool bSwitch, float SceneS)
	{
		float Timer = 3.f + SceneS, Scene = 0.f;
		for (int N = 0; N < 100000; ++N)
		{
			const float Dt = static_cast<float>(1. / Fps);
			if ((Timer -= Flow::SceneStep(bSwitch, Scene < SceneS, Dt)) <= 0.f) return Scene;
			if (Scene < SceneS) Scene += std::fmin(Dt, 0.1f);
		}
		return -1.;
	}
}

int main(int Argc, char** Argv)
{
	const std::string Root = Argc > 1 ? Argv[1] : ".", Src = Root + "/LastGod/Source/LastGod/";

	// ---- the rule itself
	Check(Flow::SceneStep(true, true, 0.25f) == 0.1f && Flow::SceneStep(true, true, 0.5f) == 0.1f, "a long frame in the stage's scene counts 0.1 s, as the director's");
	Check(Flow::SceneStep(true, true, 0.1f) == 0.1f && Flow::SceneStep(true, true, 1.f / 30.f) == 1.f / 30.f && Flow::SceneStep(true, true, 0.f) == 0.f, "a frame of 0.1 s or less is counted as it is, to the last bit");
	Check(Flow::SceneStep(true, false, 0.25f) == 0.25f && Flow::SceneStep(false, true, 0.25f) == 0.25f, "outside the scene, and with lg.SceneClock 0, the whole frame as before");
	Check(Flow::KneelHeld(5.f, 5.f) == 5.f && Flow::KneelHeld(5.2f, 5.f) == 5.2f && Flow::KneelHeld(5.4f, 5.f) == 5.f, "the kneel's clip is set back to the stage's clock only when it is more than KneelLeadSlack ahead");
	Check(Flow::KneelHeld(3.f, 5.f) == 3.f && Flow::KneelHeld(19.7f, 25.f) == 19.7f && Flow::KneelHeld(20.5f, 25.f) == Flow::AwakeningKneelHoldAt && Flow::KneelHeld(0.5f, -1.f) == 0.f, "never forward, and never past the place it is held at");
	Check(!Flow::AshOver(true, true, Flow::AwakeningSeconds - Flow::FatherAshAt) && !Flow::AshOver(true, true, static_cast<float>(Forge::AshOver) - Flow::FatherAshAt) && Flow::AshOver(true, true, 8.7f) && !Flow::AshOver(false, true, 99.f),
		"the ash's cloud stays to the scene's end while he is carried, by the stage's clock; lg.SceneClock 0 leaves it to its own life");
	Check(!Flow::AshOver(true, false, Flow::AshGone) && Flow::AshOver(true, false, Flow::AshGone + 1.05f), "without the carrying it goes a second after its cards have thinned out, as it did");
	// (the director's step is this very number)
	Check(Flow::SceneStepMost == 0.1f, "the stage's step is the director's 0.1 s");

	// ---- the father's scene, frame by frame
	const FRun Ref = Play({ 1. / 60. }, true);
	Check(std::fabs(Ref.RoarAt - Flow::AwakeningRoarAt) < 0.05 && std::fabs(Ref.AshRaisedAt - Flow::FatherAshAt) < 0.05 && Ref.GoneAt > Forge::AshCloses && Ref.Roars == 1 && Ref.AshRaises == 1 && Ref.KneelStarts == 1 && Ref.SetBacks == 0 && Ref.KneelOverAt < 0.,
		"at 60 a second: the roar at " + Num(Ref.RoarAt) + " s, the ash at " + Num(Ref.AshRaisedAt) + " s, he is gone at " + Num(Ref.GoneAt) + " s, one kneel never set back");
	struct FCase { const char* Name; std::vector<double> Steps; };
	const FCase Cases[] = {
		{ "2 a second", { 0.5 } }, { "3 a second", { 1. / 3. } }, { "4 a second", { 0.25 } }, { "5 a second", { 0.2 } }, { "8 a second", { 0.125 } }, { "10 a second", { 0.1 } },
		{ "17 a second", { 1. / 17. } }, { "30 a second", { 1. / 30. } }, { "60 a second", { 1. / 60. } }, { "4 and 30 a second in turns", { 0.25, 1. / 30., 1. / 30., 0.25, 0.25 } },
		{ "30 a second with two frames of 2 s", std::vector<double>{ 2. } } };
	for (const FCase& C : Cases)
	{
		std::vector<double> Steps = C.Steps;
		// (two of them, at 3.3 s and at about 27 s. One that falls on the kneel's last 1.5 s before its hold still ends the clip
		// within that frame, and it is started again where it should be, as before)
		if (Steps.size() == 1 && Steps[0] == 2.) { Steps.assign(3000, 1. / 30.); Steps[100] = 2.; Steps[800] = 2.; }
		const FRun New = Play(Steps, true), Old = Play(Steps, false);
		const std::string W = std::string(C.Name) + ": ";
		double Longest = 0.;
		for (double S : Steps) Longest = std::fmax(Longest, S);
		const double Tol = 0.1 + 1e-3;   // (one step of the scene's clock)
		Check(New.Roars == 1 && std::fabs(New.RoarAt - Ref.RoarAt) <= Tol, W + "Arin roars once, at " + Num(New.RoarAt) + " s of the scene (" + Num(Ref.RoarAt) + " wanted, " + std::to_string(New.Roars) + " times)");
		Check(New.AshRaises == 1 && std::fabs(New.AshRaisedAt - Ref.AshRaisedAt) <= Tol, W + "the ash rises once, at " + Num(New.AshRaisedAt) + " s of the scene (" + Num(Ref.AshRaisedAt) + " wanted)");
		Check(New.CloudGoneAt >= Forge::AshOver - Tol, W + "the ash's cloud is there until " + Num(New.CloudGoneAt) + " s of the scene (its cards are seen from " + Num(Forge::AshFrom) + " to " + Num(Forge::AshOver) + ")");
		Check(New.GoneAt >= Forge::AshCloses - Tol && std::fabs(New.GoneAt - Ref.GoneAt) <= Tol, W + "his father is there until the ash has closed over him: gone at " + Num(New.GoneAt) + " s of the scene (" + Num(Ref.GoneAt) + " wanted)");
		Check(New.KneelOverAt < 0. && New.KneelStarts == 1, W + "the kneel's clip is never over before it is held (started " + std::to_string(New.KneelStarts) + " times, over at " + Num(New.KneelOverAt) + " s)");
		Check(std::fabs(New.HeldAt - Flow::AwakeningKneelHoldAt) <= Tol, W + "the kneel is held from " + Num(New.HeldAt) + " s of the scene (" + Num(Flow::AwakeningKneelHoldAt) + " wanted)");
		Check(New.KneelLeadMost <= Flow::KneelLeadSlack + Longest + 1e-3 && Flow::AwakeningKneelHoldAt + New.KneelLeadMost < Flow::AwakeningKneelDown - 0.25, W + "the kneel's clip is at most " + Num(New.KneelLeadMost) + " s ahead of the stage, short of its own end");
		if (Longest <= 0.1 + 1e-9)
		{
			// a phone at 10 a second and more: to the frame what it was
			Check(New.SetBacks == 0 && New.RoarAt == Old.RoarAt && New.AshRaisedAt == Old.AshRaisedAt && New.GoneAt == Old.GoneAt && New.HeldAt == Old.HeldAt && New.EndsAt == Old.EndsAt, W + "no frame over 0.1 s: nothing differs from 1.0.53, the kneel is never set back");
		}
	}
	{
		const FRun Old = Play({ 0.25 }, false);
		Check(Old.RoarAt > 10.55 && Old.RoarAt < 18.76 && Old.GoneAt > 10.55 && Old.GoneAt < 18.76, "by whole frames at 4 a second (the fault): Arin roars and stands at " + Num(Old.RoarAt) + " s and his father is gone at " + Num(Old.GoneAt) + " s, both inside \"Long ago, seven gods\" (10.55 to 18.76 s)");
		Check(Old.CloudGoneAt >= 0. && Old.CloudGoneAt < Forge::AshFrom, "by whole frames at 4 a second (the fault): the ash's cloud is gone at " + Num(Old.CloudGoneAt) + " s of the scene, before its first card comes at " + Num(Forge::AshFrom) + " s");
		std::printf("  the father's scene at 4 a second, by whole frames: roar %.1f s, father gone %.1f s, cloud gone %.1f s of the scene; by the scene's step: %.1f, %.1f, %.1f\n",
			Old.RoarAt, Old.GoneAt, Old.CloudGoneAt, Play({ 0.25 }, true).RoarAt, Play({ 0.25 }, true).GoneAt, Play({ 0.25 }, true).CloudGoneAt);
	}

	// ---- Chapter I's ending: the next part's card never over the scene
	for (double Fps : { 2., 4., 8., 10., 30., 60. })
	{
		const double New = CardAt(Fps, true, 19.f), Old = CardAt(Fps, false, 19.f);
		Check(New >= 19. - 0.11, "the ending at " + Num(Fps) + " a second: the card comes at " + Num(New) + " s of the scene's 19");
		if (Fps >= 10.) Check(New == Old, "the ending at " + Num(Fps) + " a second: as before");
		if (Fps == 4.) Check(Old < 10., "the ending by whole frames at 4 a second (the fault): the card comes at " + Num(Old) + " s of the scene's 19");
	}

	// ---- the level is wired so
	{
		const std::string Mode = ReadFile(Src + "Private/LGGameMode.cpp"), Dir = ReadFile(Src + "Private/LGChapter.cpp");
		Check(Has(Mode, "TEXT(\"lg.SceneClock\"), 1,"), "lg.SceneClock is on; 0 is 1.0.53");
		Check(Has(Mode, "const float SceneStep = LGCore::Flow::SceneStep(CVarSceneClock.GetValueOnGameThread() != 0, Stage == ELGStage::Awakening, DeltaSeconds);\n\tStageTime += SceneStep;\n") && !Has(Mode, "StageTime += DeltaSeconds;"),
			"the stage's clock takes the scene's step in the father's scene");
		Check(Has(Mode, "StageTime - SceneStep < LGCore::Flow::AwakeningRoarAt") && !Has(Mode, "StageTime - DeltaSeconds < LGCore::Flow::AwakeningRoarAt"), "the roar's moment is found with the step the clock took (else three roars at 4 a second)");
		Check(Has(Mode, "\t\tTickFatherTaken(SceneStep);") && !Has(Mode, "TickFatherTaken(DeltaSeconds)") && Has(Mode, "\tconst float Was = StageTime - Dt;\n\tif (StageTime >= LGCore::Flow::FatherAshAt && Was < LGCore::Flow::FatherAshAt)"),
			"the ash's rise is found with the step the clock took (once)");
		Check(Has(Mode, "if (const float Held = LGCore::Flow::KneelHeld(ClipS, StageTime); Held < ClipS) LGAnim::Seek(A, AwakeningKneel(), Pos / Share * (Held / LGCore::Flow::AwakeningKneelDown));"), "the kneel's clip is set back to the stage's clock");
		Check(Has(Mode, "if (CVarSceneClock.GetValueOnGameThread() == 0) Cloud->SetLifeSpan(LGCore::Flow::AshLasts(CarriedClip != nullptr));") && !Has(Mode, "Cloud->SetLifeSpan(LGCore::Flow::AshGone")
			&& Has(Mode, "if (Cloud && LGCore::Flow::AshOver(CVarSceneClock.GetValueOnGameThread() != 0, CarriedClip != nullptr, Since)) { EndAsh(); return; }") && Has(Mode, "\tif (NewStage != ELGStage::Awakening) { EndAsh(); EndCarry(); }"),
			"the ash's cloud has no life in the world's seconds: it ends by the stage's clock, and with the stage");
		Check(Has(Mode, "(CompleteTimer -= LGCore::Flow::SceneStep(CVarSceneClock.GetValueOnGameThread() != 0, Director && Director->InCutscene(), DeltaSeconds)) <= 0.f") && !Has(Mode, "(CompleteTimer -= DeltaSeconds)"),
			"Chapter I's ending: the wait for the next part's card counts the scene's step while the scene runs");
		// what the model takes from the level
		Check(Has(Mode, "\t\tCinematicLeft -= FMath::Min(DeltaSeconds, 0.1f);") && Has(Dir, "\tconst float Dt = FMath::Min(DeltaSeconds, 0.1f);") && Has(Dir, "\t\tCutsceneTime += Dt;\n"), "the director's clock and the stage's end count at most 0.1 s of a frame");
		Check(Has(Mode, "\tconst double T = Director->GetSceneTimeNow(Dt);\n\tconst Fg::FTaken Now = Fg::TakenAt(T)") && Has(Mode, "const double SceneT = CarriedClip && Director && Director->InCutscene() ? Director->GetSceneTimeNow(0.f) : -1.0;"), "the carrying and the ash's cards go by the director's clock");
	}

	std::printf("scene clock: %d checks, %d failed\n", Checks, Failures);
	return Failures == 0 ? 0 : 1;
}
