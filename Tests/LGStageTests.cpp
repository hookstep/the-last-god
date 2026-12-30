// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// A scene began with Arin facing wherever the player had turned him (his back to Saska, to the father, to a demon); the
// objective marker hid 6 m short of a door to knock on whose reach is 3 m; in the air only his legs were in the frame.
// The rules one by one, then a seeded player who turns Arin every way before 720 scene triggers (each scene's focal
// person at 1.5-12 m in any direction): with the rules, every start faces the focal person within 20 degrees and has
// them in the play lens's frame; without them most starts fail. The airborne lens: a head over or under the frame is
// brought to its place by the tilt the rule gives. Then the wiring in the director, the camera guard, the HUD and the
// game mode, the scene gate's judge and the release gate. Run by Tests/run-tests.sh: stage-tests <ue5>.
#include "LGCore/LGStage.h"

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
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
static bool Has(const std::string& Hay, const std::string& Needle) { return Hay.find(Needle) != std::string::npos; }
static bool Near(double A, double B, double Eps = 1e-3) { return std::fabs(A - B) < Eps; }
static std::string ReadFile(const std::string& P) { std::ifstream F(P, std::ios::binary); std::stringstream S; S << F.rdbuf(); return S.str(); }

namespace
{
	constexpr double Pi = 3.14159265358979323846;
	// a small seeded generator (the same 720 triggers on every machine)
	struct FRng
	{
		uint64_t S;
		double Next() { S = S * 6364136223846793005ull + 1442695040888963407ull; return static_cast<double>(S >> 11) / static_cast<double>(1ull << 53); }
	};
	// the play lens as the spring arm leaves it: behind Arin along his control yaw, a little over his shoulder, pitched down
	struct FLens { double X, Y, Z, Yaw, Pitch; };
	FLens PlayLens(double AX, double AY, double Yaw)
	{
		const double R = Yaw * Pi / 180.0, P = -6.0 * Pi / 180.0, Arm = 350.0;
		const double Fx = std::cos(P) * std::cos(R), Fy = std::cos(P) * std::sin(R), Fz = std::sin(P);
		// (pivot 60 cm over his root, socket 40 cm right)
		return { AX - Fx * Arm - std::sin(R) * 40.0, AY - Fy * Arm + std::cos(R) * 40.0, 60.0 - Fz * Arm + 30.0, Yaw, -6.0 };
	}
	// LGUE3::Project: X, Y in -1..1 across the frame (Y up); false behind the lens
	bool Project(const FLens& L, double PX, double PY, double PZ, double FovDeg, double Aspect, double& OX, double& OY)
	{
		const double R = L.Yaw * Pi / 180.0, P = L.Pitch * Pi / 180.0;
		const double Dx = PX - L.X, Dy = PY - L.Y, Dz = PZ - L.Z;
		// unrotate yaw then pitch
		const double X1 = Dx * std::cos(R) + Dy * std::sin(R), Y1 = -Dx * std::sin(R) + Dy * std::cos(R);
		const double Fwd = X1 * std::cos(P) + Dz * std::sin(P), Up = -X1 * std::sin(P) + Dz * std::cos(P);
		if (Fwd <= 1.0) return false;
		const double T = std::tan(FovDeg * Pi / 360.0);
		OX = Y1 / (Fwd * T);
		OY = Up / (Fwd * T / Aspect);
		return true;
	}
	// a start as the gate judges it: the off angle and the focal head in the frame
	bool StartOk(double AX, double AY, double ArinYaw, double FX, double FY, double Aspect, float& Off)
	{
		const float Want = LGCore::Stage::YawTo(FX - AX, FY - AY);
		Off = LGCore::Stage::YawOff(static_cast<float>(ArinYaw), Want);
		const FLens L = PlayLens(AX, AY, ArinYaw);
		double X = 9, Y = 9;
		const bool bIn = Project(L, FX, FY, 165.0, 90.0, Aspect, X, Y) && LGCore::Stage::InFrame(static_cast<float>(X), static_cast<float>(Y), 0.f);
		return LGCore::Stage::StartPasses(true, Off, bIn);
	}
}

int main(int Argc, char** Argv)
{
	const std::string Ue5 = Argc > 1 ? Argv[1] : ".";
	using namespace LGCore::Stage;

	// ---- the rules
	{
		Check(FocalLine({ { "", false }, { "Arin", true }, { "Saska", true } }) == 2, "the focal person is the first who speaks with a body and is not Arin (a narrator and Arin skipped)");
		Check(FocalLine({ { "Saska", false }, { "Father", true } }) == 1, "a speaker with no body in the scene is not the focal person");
		Check(FocalLine({ { "", false }, { "Arin", true } }) == -1 && FocalLine({}) == -1, "a scene of narration and Arin alone has no focal person");
		Check(Near(YawTo(1, 0), 0) && Near(YawTo(0, 1), 90) && Near(std::fabs(YawTo(-1, 0)), 180) && Near(YawTo(0, -1), -90) && Near(YawTo(0, 0), 0), "the yaw toward a point (Unreal: X forward, Y right)");
		Check(Near(YawOff(170, -170), 20) && Near(YawOff(0, 359), 1) && Near(YawOff(10, 200), 170) && Near(YawOff(-90, 90), 180), "the angle between two yaws across the seam");
		Check(Near(WalkIn(true, false, 0, 5), WalkInMetres) && Near(WalkInMetres, 2.5), "a foe's scene walks Arin the last 2.5 m onto his mark");
		Check(WalkIn(true, false, 0, 0.8) == 0.f, "no walk-in when the room behind him is under a metre (a wall, a cliff)");
		Check(Near(WalkIn(true, false, 0, 1.6), 1.6), "the walk-in is as long as the room clear behind him");
		Check(WalkIn(false, false, 0, 9) == 0.f, "a person's scene does not walk him in (he is turned where he stands)");
		Check(Near(WalkIn(false, true, 3.0, 2.0), 2.0) && WalkIn(false, true, 0.5, 9) == 0.f, "a scene's own walkIn metres, within the room clear behind him");
		Check(InFrame(0.9f, -0.9f, 0.f) && !InFrame(1.01f, 0.f, 0.f) && !InFrame(0.f, 0.95f, AirFrameMargin), "in the frame, and inside its margin");
		Check(StartPasses(false, 180.f, false), "a scene with no focal person passes as it starts (narration over a view)");
		Check(StartPasses(true, 19.9f, true) && !StartPasses(true, 20.5f, true) && !StartPasses(true, 0.f, false), "a start passes facing the focal person within 20 degrees with them in the frame");
		Check(Near(FaceToleranceDeg, 20), "the tolerance is the 20 degrees");
		Check(Near(MarkerHideMetres(false, 0), 6.0) && Near(MarkerHideMetres(true, 3.5), 3.0) && Near(MarkerHideMetres(true, 0.7), 0.5), "the marker hides 6 m short of a place to reach, and within reach less half a metre of a thing to use");
		Check(MarkerHideMetres(true, 3.5) < 3.5f, "the marker is still up when the use prompt appears (the knock never left with nothing on screen)");
	}
	// ---- the seeded player: 720 triggers, Arin turned every way first
	{
		FRng R{ 0x13dec2026ull };
		int Before = 0, After = 0, AfterWide = 0, N = 720;
		float WorstAfter = 0.f;
		for (int I = 0; I < N; ++I)
		{
			const double D = 150.0 + R.Next() * 1050.0, Dir = R.Next() * 360.0, Random = R.Next() * 360.0 - 180.0;
			const double AX = R.Next() * 10000.0, AY = R.Next() * 10000.0;
			const double FX = AX + D * std::cos(Dir * Pi / 180.0), FY = AY + D * std::sin(Dir * Pi / 180.0);
			float Off = 0.f;
			// the scene starts with the facing the player left
			if (StartOk(AX, AY, Random, FX, FY, 16.0 / 9.0, Off)) ++Before;
			// turned to the focal person (FaceArin)
			const double Staged = YawTo(FX - AX, FY - AY);
			if (StartOk(AX, AY, Staged, FX, FY, 16.0 / 9.0, Off)) ++After;
			if (Off > WorstAfter) WorstAfter = Off;
			if (StartOk(AX, AY, Staged, FX, FY, 20.0 / 9.0, Off)) ++AfterWide;
		}
		std::printf("stage: seeded starts: %d of %d pass turned as the player left him (1.0.48), %d of %d staged (16:9), %d of %d staged (20:9)\n", Before, N, After, N, AfterWide, N);
		Check(After == N && AfterWide == N, "every staged start faces the focal person and has them in the frame, on 16:9 and 20:9 (" + std::to_string(After) + ", " + std::to_string(AfterWide) + " of 720)");
		Check(WorstAfter < 0.5f, "a staged start is square on the focal person");
		Check(Before < N / 4, "the 1.0.48 starts fail most of the time when the player has turned him (" + std::to_string(Before) + " of 720 pass): the bug the rule fixes");
	}
	// ---- the airborne lens: a head out of the frame is tilted to its place
	{
		const double TanV = std::tan(45.0 * Pi / 180.0) / (16.0 / 9.0);
		auto After = [TanV](double Y, float Tilt) { return std::tan(std::atan(Y * TanV) - Tilt * Pi / 180.0) / TanV; };
		Check(AirTilt(true, 0.f, 0.2f, static_cast<float>(TanV)) == 0.f && AirHeadInFrame(true, 0.f, 0.2f), "a head in the frame is left alone");
		const float Up = AirTilt(true, 0.f, 1.6f, static_cast<float>(TanV));
		Check(Up > 0.f && Near(After(1.6, Up), AirHeadWantY, 0.01), "a head over the frame (only the legs in it): the lens turns up until the head sits at 0.30 of the frame");
		const float Down = AirTilt(true, 0.f, -0.97f, static_cast<float>(TanV));
		Check(Down < 0.f && std::fabs(After(-0.97, Down)) < 1.0 - AirFrameMargin, "a head under the frame: the lens turns down until it is in the frame (at most 35 degrees)");
		Check(Near(AirTilt(false, 0.f, 0.f, static_cast<float>(TanV)), AirTiltMaxDeg) && Near(AirTilt(true, 0.f, 40.f, static_cast<float>(TanV)), AirTiltMaxDeg), "behind the lens or far over it: the most it may turn (35 degrees)");
		Check(!AirHeadInFrame(true, 0.f, 0.95f) && !AirHeadInFrame(false, 0.f, 0.f), "the head at the frame's very edge, or behind the lens, is not in the frame");
		// (the 20:9 air tour): a lens a rock pulled in is turned again from where it stands. In the plane of the view:
		// his chest at 0, his head 0.55 m over it; aimed from 4.2 m out it sits at 0.30, but pulled in to 1.4 m with that aim
		// it leaves the frame, and the turn from the near lens brings it back to 0.30
		const double TanW = std::tan(40.0 * Pi / 180.0) / (1920.0 / 864.0);
		auto ScreenY = [TanW](double Lx, double Lz, double PitchDeg, double Px, double Pz) { return std::tan(std::atan2(Pz - Lz, Px - Lx) - PitchDeg * Pi / 180.0) / TanW; };
		const double Look = -35.0, HeadUp = 0.55;
		auto LensAt = [Look](double D, double& X, double& Z) { X = -D * std::cos(Look * Pi / 180.0); Z = -D * std::sin(Look * Pi / 180.0); };
		double Fx, Fz, Nx, Nz;
		LensAt(4.2, Fx, Fz);
		LensAt(1.4, Nx, Nz);
		const double FarY = ScreenY(Fx, Fz, Look, 0.0, HeadUp);
		const float FarTilt = AirTilt(true, 0.f, static_cast<float>(FarY), static_cast<float>(TanW));
		const double Aim = Look + FarTilt;
		const double NearY = ScreenY(Nx, Nz, Aim, 0.0, HeadUp);
		Check(!AirHeadInFrame(true, 0.f, static_cast<float>(NearY)), "pulled in to 1.4 m with the aim from 4.2 m, his head leaves the frame (" + std::to_string(NearY) + ")");
		const double Reaim = std::max<double>(AirReaimMinPitch, std::min<double>(AirReaimMaxPitch, Aim + AirTilt(true, 0.f, static_cast<float>(NearY), static_cast<float>(TanW))));
		Check(Near(ScreenY(Nx, Nz, Reaim, 0.0, HeadUp), AirHeadWantY, 0.02), "turned again from the near lens, it sits at 0.30 of the frame (" + std::to_string(ScreenY(Nx, Nz, Reaim, 0.0, HeadUp)) + ")");
		// and a head out of the frame this very frame is caught in it: half the blend at once puts a head at the edge
		// (-1.0, the tour's frame) inside the frame's margin on the way to 0.30
		Check(AirCatchBlend >= 0.4f && AirCatchBlend <= 0.7f, "the catch is about half the blend (a jolt no bigger than the wall's own pull)");
		const double Caught = -1.0 + (AirHeadWantY + 1.0) * (3.0 * AirCatchBlend * AirCatchBlend - 2.0 * AirCatchBlend * AirCatchBlend * AirCatchBlend);
		Check(AirHeadInFrame(true, 0.f, static_cast<float>(Caught)), "a head at the bottom edge, caught at once, is in the frame that frame (" + std::to_string(Caught) + ")");
	}
	// ---- r1049. A scene plays where Arin stands: a place in its
	// beat moves him no farther than the reach of the trigger that began it plus PlaceSlackMetres. Any other place says what
	// is there ("why": landmark:<level mesh>, person:<name>, boss:<name> or open:<reason>); Tests/story_stage_test.py holds
	// that to the level, and the view to open ground
	{
		Check(PlaceOk(true, 3.5, 1.8, false) && !PlaceOk(true, 3.5, 21.8, false) && !PlaceOk(false, 0.0, 0.5, false) && PlaceOk(false, 0.0, 30.0, true),
			"a place within its trigger's reach needs no reason; a far one (the sledge's 21.8 m) or one after a fight or a timer names one");
		const std::string ChapSrc = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGChapter.cpp");
		Check(Has(ChapSrc, "TEXT(\"Chapter: place moves Arin %.1f m to JS (%.1f, %.1f)%s%s\")") && Has(ChapSrc, "A->TryGetStringField(TEXT(\"why\"), Why);"), "the director logs how far each scene place moves Arin and why");
	}

	// ---- the wiring
	{
		const std::string Src = Ue5 + "/LastGod/Source/LastGod";
		const std::string Chap = ReadFile(Src + "/Private/LGChapter.cpp"), ChapH = ReadFile(Src + "/Public/LGChapter.h");
		const std::string Guard = ReadFile(Src + "/Private/LGCameraGuard.cpp"), Cam = ReadFile(Src + "/Private/LGCameraManager.cpp");
		const std::string Hud = ReadFile(Src + "/Private/LGHUD.cpp"), Mode = ReadFile(Src + "/Private/LGGameMode.cpp"), Tour = ReadFile(Src + "/Private/LGStoryTour.cpp");
		const size_t Play = Chap.find("void ALGChapterDirector::PlaySequence(");
		const size_t Before = Chap.find("StageBefore(A);", Play), People = Chap.find("SpawnPeople(*People);", Play), Stage = Chap.find("StageScene(A);", Play);
		Check(Play != std::string::npos && Before != std::string::npos && People != std::string::npos && Stage != std::string::npos && Before < People && People < Stage,
			"every scene is staged: Arin's walking way before its people are placed from him, turned to the focal person after");
		Check(Has(Chap, "if (bCutScanned && bFocalPending) StageScene(StageAction);"), "a focal body the sequence spawns itself is turned to once it is in");
		// a scene skipped on a retry leaves Arin on his mark, Mardun charges from
		// any distance, his rise runs on its own clock (0.8 s), the prewarm's hidden bodies are no scene people, a bare
		// -devChapterBot builds the bot and keeps to the bots' save slot, and a roll anywhere in Mardun's lunge beats his grab
		{
			const std::string Mr = ReadFile(Src + "/Private/LGMardunRuntime.cpp"), Bm = ReadFile(Src + "/Private/LGBossMovesRuntime.cpp"), Sv = ReadFile(Src + "/Private/LGSave.cpp");
			const size_t End = Chap.find("void ALGChapterDirector::EndSequence(");
			const size_t Mark = Chap.find("if (WalkLeft > 0.f)", End), Zero = Chap.find("WalkLeft = 0.f;", End);
			Check(End != std::string::npos && Mark != std::string::npos && Zero != std::string::npos && Mark < Zero && Has(Chap, "LGSolid::Place(Hero, WalkMark, nullptr, 0.f);"),
				"r1049: a scene that ends before Arin's walk onto his mark finished (a retry's skip) puts him on the mark");
			Check(Has(Mr, "if (R == MFt::EReach::Charge && State == ELGFoeState::Idle) SetState(ELGFoeState::Chase, 0.f);"), "r1049: Mardun kept beyond his leap starts the chase from Idle");
			Check(Has(ChapH, "FVector From, To; float Seconds = 0.f, Delay = 0.f;") && Has(Chap, "TEXT(\"rise_s\")") && Has(Chap, "M.Seconds > 0.f ? M.Seconds : CutSeconds * 0.6f"),
				"r1049: a scene person's move can run on its own clock (rise_s)");
			{
				// (a scene played a second time after the fight had begun): after LS_C3_Seal the boss
				// stands up where the scene's body stood, with no signature-move shot, and Arin is not walked back at its start
				const std::string EnH = ReadFile(Src + "/Public/LGEnemy.h");
				Check(Has(EnH, "void SkipSignature() { bSignatureTried = true; }") && Has(Chap, "if (O->TryGetBoolField(TEXT(\"signature\"), bSig) && !bSig)") && Has(Chap, "E->SkipSignature();"),
					"r1049: a spawn's \"signature\": false skips the signature-move shot");
				const size_t Rec = Chap.find("SceneBossAt.Add(Name, (*P)->GetActorLocation());"), Rst = Chap.find("BossPeople.Reset();", Chap.find("void ALGChapterDirector::EndSequence("));
				Check(Rec != std::string::npos && Rst != std::string::npos && Rec < Rst && Has(Chap, "if (const FVector* W = SceneBossAt.Find(AtScene))") && Has(Chap, "const double SX = W->Y / 100.0, SZ = -W->X / 100.0;") && Has(Chap, "<= LGCore::Stage::AtSceneMaxMetres;") && Has(Chap, "if (bNear) { X = SX; Z = SZ; }") && AtSceneMaxMetres <= 0.5,
					"r1049: the scene's boss body is remembered as the scene ends, and \"atScene\" spawns there (JS from world)");
				Check(Has(Chap, "const double Want = bHasData") || Has(ReadFile(Src + "/Private/LGCore/LGStage.cpp"), "const double Want = bHasData ? std::max(0.0, DataMetres)"), "a scene's walkIn 0 means no walk, a boss in it or not");
			}
			Check(Has(Chap, "!WarmBodies.Contains(*It)"), "r1049: the prewarm's bodies 40 m under Arin are never taken for the scene's people");
			Check(Has(Mode, "FParse::Param(LGLaunch::Line(), TEXT(\"devChapterBot\"))") && Has(Mode, "TEXT(\"ChapterBot\"))") && Has(Mode, "if (!BotDir.IsEmpty() && !MoveBot && PeekDir.IsEmpty()) ChapterBot"),
				"r1049: a bare -devChapterBot builds the bot (it reports under Saved/ChapterBot)");
			Check(Has(Sv, "FParse::Param(C, TEXT(\"devChapterBot\"))"), "r1049: a bare -devChapterBot plays in the bots' save slot, never the player's Continue");
			const size_t OpenAll = Sv.find("TEXT(\"devOpenAll\")"), NotShip = Sv.rfind("#if !UE_BUILD_SHIPPING", OpenAll);
			Check(OpenAll != std::string::npos && NotShip != std::string::npos && Sv.find("#endif", NotShip) > OpenAll && Has(Sv, "Save->Reached = FMath::Max(Save->Reached, LGCore::Shop::BookOneLastPart);"),
				"r1049: a playtest build launched with -devOpenAll opens every chapter in the player's save; store builds never carry it");
			Check(Has(Bm, "if ((Kind == ELGFoeKind::Mardun || Kind == ELGFoeKind::Thornwarden) && A->IsEvading()) bGrabRolled = true;") && Has(Bm, "GrabCatches(Reach, A->IsEvading() || bGrabRolled, Lift)") && Has(Bm, "bGrabRolled = false;"),
				"r1049: a roll anywhere in Mardun's lunge beats his grab");
		}
		Check(Has(Chap, "LGCore::Stage::FocalLine(Who)") && Has(Chap, "if (Focus == TEXT(\"none\")) return nullptr;") && Has(Chap, "It->IsBoss() && !It->IsDead() && !It->IsHidden()"),
			"the focal one: the data's \"focus\", else the first line's body that is not Arin, else the nearest boss standing");
		Check(Has(Chap, "SetArinYaw(Hero, LGCore::Stage::YawTo(To.X, To.Y));") && Has(Chap, "FaceListener = Focal;"), "Arin and the view behind him are turned to the focal one");
		Check(Has(Chap, "const bool bFoe = Cast<ALGEnemy>(Focal) != nullptr || BossPeople.Contains(SceneFocalName);") && Has(Chap, "Hero->AddMovementInput(WalkDir, LGCore::Stage::WalkInInput, true);"),
			"a foe's scene walks him onto his mark, the foe in front of him (a boss, or a person in a boss's look)");
		Check(Has(Chap, "SweepSingleByChannel(Hit, At, Back,") && Has(Chap, "LGCore::Stage::WalkIn(bFoe, bData, Data, Clear)"), "the walk-in starts only as far back as the room behind him is clear");
		Check(Has(Chap, "|| WalkLeft > 0.f) return;"), "the line-by-line turn waits for the walk-in to end");
		Check(Has(Chap, "TEXT(\"lg.SceneStage\"), 1,"), "lg.SceneStage on by default (0 plays as 1.0.48 for the before run)");
		Check(Has(Chap, "if (LGUE3::On() && !A->HasField(TEXT(\"sequence\")) && A->TryGetArrayField(TEXT(\"wait\"), Arr)) SpawnPeople(*Arr, true);"), "a person can wait in play for Arin (\"wait\")");
		Check(Has(Chap, "if (P->TryGetBoolField(TEXT(\"stay\"), bStay) && bStay)") && Has(Chap, "StayNames.Add(Who);") && Has(Chap, "WaitPeople.Add(Name, *P);"), "a person who \"stay\"s is left standing where the scene left them");
		Check(Has(Chap, "P->TryGetStringField(TEXT(\"stayAnim\"), Rest)") && Has(Chap, "if (const FString* Rest = StayAnims.Find(Name))") && Has(Chap, "StayAnims.Reset();"), "and waits in her own clip once the talk is over (\"stayAnim\": Saska stops talking at her door)");
		Check(Has(Chap, "if (const TWeakObjectPtr<AActor>* Was = WaitPeople.Find(P->GetStringField(TEXT(\"name\"))))"), "one body per person: a scene's own takes the place of the one waiting");
		Check(Has(ChapH, "TMap<FString, TWeakObjectPtr<AActor>> WaitPeople;") && Has(Chap, "if (const TWeakObjectPtr<AActor>* P = CutPeople.Find(Name); P && P->IsValid())"), "the waiting people are kept by name");
		Check(Has(Guard, "if (bOutNow) Blend = FMath::Max(Blend, LGCore::Stage::AirCatchBlend);") && Has(Guard, "LGCore::Stage::AirTilt(true, HXY.X, HXY.Y, TanV), LGCore::Stage::AirReaimMinPitch, LGCore::Stage::AirReaimMaxPitch)"), "a head out this very frame is caught in it, and a lens a wall pulled in is turned again (1.0.49)");
		Check(Has(Guard, "TEXT(\"lg.AirFrame\"), 1,") && Has(Guard, "const bool bOutNow = bAir && AirFor > 0.05f && !LGCore::Stage::AirHeadInFrame(bProj, XY.X, XY.Y);"), "in the air the lens keeps his head in the frame once it has left it (lg.AirFrame)");
		Check(Has(Guard, "LGCore::Stage::AirTilt(bHP, HXY.X, HXY.Y, TanV)") && Has(Guard, "FMath::Max(420.f, Height * 2.2f)"), "the airborne lens: back at least 4.2 m and turned to put his head at 0.30 of the frame");
		Check(Has(Guard, "if (PCM->GetViewTarget() == Arin) AirFrame(Arin, D, Dt, InOutPOV);") && Has(Guard, "auto Finish = [&](bool bRet)"), "every path through the guard keeps his head in the air (the early shots too)");
		Check(Has(Guard, "return M && (M->IsFalling() || M->IsFlying());"), "airborne is falling or flying (the swing flies him; a jump, the haul and the glide fall)");
		Check(Has(Cam, "G->AuditFinal(POV);"), "the gate's records are taken from the view as the camera manager last left it");
		Check(Has(Guard, "starts.jsonl") && Has(Guard, "air.jsonl") && Has(Guard, "LGCore::Stage::StartPasses(F != nullptr, Off, bIn)"), "the guard writes a row for each scene's first frame and for each airborne moment");
		Check(Has(Hud, "FVector::Dist2D(Target, Arin->GetActorLocation()) > Mode->GetObjectiveHideCm();") && !Has(Hud, "Arin->GetActorLocation()) > 600.f;"), "the marker hides at the goal's own distance (not 6 m for every goal)");
		Check(Has(Mode, "if (IsDirected()) return Director->GoalHideMetres() * 100.f;") && Has(Chap, "return LGCore::Stage::MarkerHideMetres(bUse, R);"), "a directed goal to use keeps its marker until it is in reach");
		Check(Has(Tour, "LGStoryTour::NextYaw()") || Has(Chap, "LGStoryTour::NextYaw()"), "the start tour turns Arin a different way before every scene's trigger");
		Check(Has(Chap, "if (LGStoryTour::HoldsBeats()) return;"), "the tour holds each beat where it started it");
		Check(Has(Tour, "#if !UE_BUILD_SHIPPING") && Has(Tour, "void LGStoryTour::Tick(ALGChapterDirector*, float) {}"), "the tours are compiled out of a store build");
		const std::string Save = ReadFile(Src + "/Private/LGSave.cpp"), Tut = ReadFile(Src + "/Private/LGTutorial.cpp");
		Check(Has(Save, "FParse::Value(C, TEXT(\"devStartTour=\"), Dir) || FParse::Value(C, TEXT(\"devAirTour=\"), Dir)") && Has(Tut, "TEXT(\"devStartTour=\"), TEXT(\"devAirTour=\")"),
			"the tours play in the bots' slot with no lessons (never the player's save)");
	}

	std::printf("stage: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed == 0 ? 0 : 1;
}
