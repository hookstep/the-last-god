// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGMoveBot.h"
#include "LGTypes.h"
#include "Animation/SkeletalMeshActor.h"
#include "Components/CapsuleComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/UObjectIterator.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "LGSave.h"
#include "LGPuzzle.h"

#include "EngineUtils.h"
#include "LastGod.h"
#include "LGCameraRig.h"
#include "LGCharacter.h"
#include "LGComboComponent.h"
#include "LGEnemy.h"
#include "LGGameMode.h"
#include "LGGameplay.h"
#include "LGHealthComponent.h"
#include "LGHUD.h"
#include "LGAnimInstance.h"
#include "LGTetherComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"

#include "Camera/PlayerCameraManager.h"
#include "DynamicRHI.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/PlatformTime.h"
#include "Engine/Engine.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "RenderTimer.h"
#include "LGCameraGuard.h"
#include "Engine/PostProcessVolume.h"
#include "Materials/MaterialInterface.h"
#include "HAL/IConsoleManager.h"

namespace
{
	constexpr float Settle = 0.25f, StrikeTimeout = 3.f;

	// -devBotFoeKind=Warden|Drowned|Thornling|Shieldbearer|Hunter puts that kind in the dummy's place (each foe
	// material's hit sounds); a raider otherwise
	ELGFoeKind DummyKind()
	{
		static const ELGFoeKind K = []()
		{
			FString N;
			FParse::Value(LGLaunch::Line(), TEXT("devBotFoeKind="), N);
			if (N == TEXT("Warden")) return ELGFoeKind::Warden;
			if (N == TEXT("Drowned")) return ELGFoeKind::Drowned;
			if (N == TEXT("Thornling")) return ELGFoeKind::Thornling;
			if (N == TEXT("Shieldbearer")) return ELGFoeKind::Shieldbearer;
			if (N == TEXT("Hunter")) return ELGFoeKind::Hunter;
			return ELGFoeKind::Raider;
		}();
		return K;
	}

	float Quantile(TArray<float> V, float Q)
	{
		if (V.Num() == 0) return 0.f;
		V.Sort();
		return V[FMath::Min(V.Num() - 1, FMath::FloorToInt(V.Num() * Q))];
	}
	float Mean(const TArray<float>& V)
	{
		double Sum = 0.0;
		for (float X : V) Sum += X;
		return V.Num() ? static_cast<float>(Sum / V.Num()) : 0.f;
	}
	FString Stats(const TArray<float>& V)
	{
		return FString::Printf(TEXT("{\"mean\": %.2f, \"p50\": %.2f, \"p95\": %.2f, \"max\": %.2f}"), Mean(V), Quantile(V, 0.5f), Quantile(V, 0.95f), Quantile(V, 0.999f));
	}
}

FLGMoveBot::FLGMoveBot(ALGGameMode* InMode, const FString& InReportFile, bool bInShots) : Mode(InMode), ReportFile(InReportFile), bShots(bInShots)
{
	if (bShots) BuildShots();
	else Build();
	// -devBotOnly=<text> keeps only the scenarios whose name contains it (quick checks of one system)
	FParse::Value(LGLaunch::Line(), TEXT("devBotFrames="), FramesDir);
	FString Only;
	if (FParse::Value(LGLaunch::Line(), TEXT("devBotOnly="), Only) && !Only.IsEmpty())
	{
		// (several, joined by "+")
		TArray<FString> Any;
		Only.ParseIntoArray(Any, TEXT("+"));
		Scenarios.RemoveAll([&Any](const FScenario& S) { for (const FString& O : Any) if (S.Name.Contains(O)) return false; return true; });
	}
}

// The look loop's shot types (S2), each staged like a bot scenario.
void FLGMoveBot::BuildShots()
{
	auto Tap = [](const TCHAR* A, float Hold, float After) { return FStep{ EOp::Tap, A, Hold, After }; };
	auto J = [&](float After) { return Tap(TEXT("IA_Light"), 0.05f, After); };
	auto K = [&](float After) { return Tap(TEXT("IA_Heavy"), 0.05f, After); };
	auto Shot = [](const TCHAR* Name) { return FStep{ EOp::Shot, Name, 0.f, 0.f }; };
	auto Wait = [](float After) { return FStep{ EOp::Wait, NAME_None, 0.f, After }; };
	auto Cam = [](float Yaw, float Pitch) { return FStep{ EOp::Camera, NAME_None, Yaw, Pitch }; };
	auto Lens = [](float Metres) { return FStep{ EOp::Lens, NAME_None, Metres, 0.f }; };
	auto Add = [this](const TCHAR* Name, FStage Stage, TArray<FStep> Steps) { Scenarios.Add(FScenario{ Name, {}, Stage, MoveTemp(Steps), true }); };

	auto At = [](const TCHAR* Move, float Time) { return FStep{ EOp::UntilMove, Move, Time, 0.f }; };
	Add(TEXT("ots-lash"), FStage{ 4.f }, { Cam(-15.f, -8.f), Wait(0.6f), J(0.23f), J(0.f), At(TEXT("L2"), 0.2f), Shot(TEXT("01-ots-lash")), Wait(0.6f) });
	// the look shots spread round the village (loops 8-15: "every shot is the same short street"); the strip stays put
	// v0.3 loop 11: three-quarter side on: from straight behind the slam's contact crouch read as "sitting on a stool"
	Add(TEXT("heavy-slam"), FStage{ .Dist = 4.6f, .X = 1.5, .Z = 8.0, .Yaw = 0.0 }, { Cam(-38.f, -9.f), Wait(0.5f), K(0.42f), K(0.42f), K(0.f), At(TEXT("H3"), 0.56f), Shot(TEXT("02-heavy-slam")), Wait(0.8f) });
	Add(TEXT("cyclone"), FStage{ .Dist = 4.f, .X = -1.0, .Z = 21.0, .Yaw = PI * 0.5 } /* clear of the father by the well (loop 34: the chain swept through him) */, { Cam(0.f, -9.f), Wait(0.5f), Tap(TEXT("IA_Light"), 1.3f, 0.f), Shot(TEXT("03-cyclone")), Wait(0.6f) });
	// looking down past Arin to the snow 3 m below, or the juggle reads as standing on the ground (loop 12)
	Add(TEXT("juggle"), FStage{ .Dist = 2.6f, .X = 0.0, .Z = 3.0, .Yaw = PI }, { Cam(-15.f, -22.f), Wait(0.5f), Tap(TEXT("IA_Heavy"), 0.52f, 0.08f), J(0.17f), J(0.f), At(TEXT("A2"), 0.14f), Shot(TEXT("04-juggle")), Wait(1.2f) });
	{
		FStage Fury{ 3.f };
		Fury.bFury = true;
		// loop 8: before the shrine's arch, the ruined walls and the iced canyon behind (loops 1-7: "every shot sits on
		// the same village road")
		Fury.X = 0.0; Fury.Z = -23.5; Fury.Yaw = PI;
		Add(TEXT("fury"), Fury, { Cam(0.f, -8.f), Wait(0.5f), Tap(TEXT("IA_Fury"), 0.05f, 0.3f), Shot(TEXT("05-fury")), Wait(0.8f) });
	}
	{
		FStage Wide{ 9.f };
		Wide.Attackers = 3;
		// loop 8: up the ascent past the gate: the outcrops, the arch and the canyon walls ahead
		Wide.X = 0.0; Wide.Z = -12.0; Wide.Yaw = PI;
		Add(TEXT("wide-village"), Wide, { Lens(5.2f), Cam(-15.f, -11.f), Wait(2.2f), Shot(TEXT("06-wide-village")), Lens(0.f) });
	}
	{
		FStage Alone{ 9.f };
		Alone.bFoe = false;
		Alone.X = -2.3; Alone.Z = 11.5; // by the fire pit at (-4, 10): its light on him
		Add(TEXT("hero-close"), Alone, { Lens(2.1f), Cam(155.f, -4.f), Wait(1.4f), Shot(TEXT("07-hero-close")), Lens(0.f) });
	}
	// QA (-devShotsExtra): Arin mid-run and stopping on the motion matching, side on
	if (FParse::Param(LGLaunch::Line(), TEXT("devShotsExtra")))
	{
		FStage Run{ 9.f };
		Run.bFoe = false;
		Add(TEXT("run"), Run, { Lens(3.0f), Cam(90.f, -6.f), Wait(0.4f), FStep{ EOp::Move, TEXT("fwd"), 1.2f, 0.f }, Wait(0.9f), Shot(TEXT("x1-run-a")), Wait(0.1f), Shot(TEXT("x2-run-b")), Wait(0.1f), Shot(TEXT("x3-run-c")), Wait(0.5f), Shot(TEXT("x4-stop")), Lens(0.f) });
	}
	// (-devShotsBlades): the v12 blades in the hand from the front and both sides, and a Kindling Lash and an
	// overhead slam seen side on (blade-spec 2.7's checks)
	if (FParse::Param(LGLaunch::Line(), TEXT("devShotsBlades")))
	{
		FStage Alone{ 9.f };
		Alone.bFoe = false;
		Alone.X = -2.3; Alone.Z = 11.5;
		Add(TEXT("blades-front"), Alone, { Lens(2.4f), Cam(180.f, -12.f), Wait(1.4f), Shot(TEXT("b1-carried-front")), Lens(1.9f), Cam(115.f, -16.f), Wait(0.8f), Shot(TEXT("b2-carried-right")), Cam(-115.f, -16.f), Wait(0.8f), Shot(TEXT("b3-carried-left")), Lens(0.f) });
		Add(TEXT("blades-lash-side"), FStage{ 6.f }, { Lens(10.f), Cam(70.f, -12.f), Wait(0.6f), J(0.f), At(TEXT("L1"), 0.12f), Shot(TEXT("b4-L1-side-a")), Wait(0.08f), Shot(TEXT("b5-L1-side-b")), Wait(0.1f), Shot(TEXT("b6-L1-side-c")), Wait(0.8f), Lens(0.f) });
		Add(TEXT("blades-slam-side"), FStage{ 5.f }, { Lens(9.f), Cam(70.f, -12.f), Wait(0.6f), K(0.f), At(TEXT("H1"), 0.3f), Shot(TEXT("b7-H1-side")), Wait(0.12f), Shot(TEXT("b8-H1-side-b")), Wait(0.9f), Lens(0.f) });
		// staged views of the blades: carried from the front,
		// the side, the game camera and close on each hand; each lash seen from the game camera and side on, mid-flight;
		// and close behind a Brand Lance in flight (the brand at the chain's head)
		Add(TEXT("blades-u-carry"), Alone, { Lens(2.4f), Cam(180.f, -12.f), Wait(1.4f), Shot(TEXT("u-idle-front")), Lens(2.2f), Cam(90.f, -8.f), Wait(0.8f), Shot(TEXT("u-idle-side")),
			Lens(0.f), Cam(0.f, -10.f), Wait(0.9f), Shot(TEXT("u-idle-game")), Lens(1.3f), Cam(-135.f, -12.f), Wait(0.8f), Shot(TEXT("u-idle-closeL")),
			Cam(135.f, -12.f), Wait(0.8f), Shot(TEXT("u-idle-closeR")), Lens(0.f) });
		struct FLash { const TCHAR* Id; float Dist; float T; TArray<FStep> Press; };
		const FLash Lashes[] = {
			{ TEXT("L1"), 4.f, 0.22f, { J(0.f) } },
			{ TEXT("L3"), 4.f, 0.24f, { J(0.23f), J(0.23f), J(0.f) } },
			{ TEXT("H1"), 4.6f, 0.45f, { K(0.f) } },
			{ TEXT("BL"), 6.f, 0.3f, { K(0.4f), J(0.f) } } };
		for (const FLash& L : Lashes)
			for (const bool bSide : { false, true })
			{
				// (side on: far enough out and a little behind that the foe ahead and the whole throw are in frame)
				TArray<FStep> S = { bSide ? Lens(9.5f) : Lens(0.f), bSide ? Cam(72.f, -10.f) : Cam(0.f, -10.f), Wait(0.6f) };
				S.Append(L.Press);
				S.Add(At(L.Id, L.T));
				S.Add(Shot(*FString::Printf(TEXT("u-%s-%s"), L.Id, bSide ? TEXT("side") : TEXT("game"))));
				S.Append({ Wait(1.f), Lens(0.f) });
				Add(*FString::Printf(TEXT("blades-u-%s-%s"), L.Id, bSide ? TEXT("side") : TEXT("game")), FStage{ L.Dist }, S);
			}
		Add(TEXT("blades-u-CY-game"), FStage{ 4.f }, { Lens(0.f), Cam(0.f, -10.f), Wait(0.6f), Tap(TEXT("IA_Light"), 1.3f, 0.f), Shot(TEXT("u-CY-game")), Wait(0.8f) });
		Add(TEXT("blades-u-CY-side"), FStage{ 4.f }, { Lens(9.5f), Cam(72.f, -10.f), Wait(0.6f), Tap(TEXT("IA_Light"), 1.3f, 0.f), Shot(TEXT("u-CY-side")), Wait(0.8f), Lens(0.f) });
		auto Close = [](const TCHAR* What, float Cm, float Yaw) { return FStep{ EOp::CloseCam, What, Cm, Yaw }; };
		// a Brand Lance in flight from the game camera (gameplay distance), then the clock stopped and a close
		// camera put on the brand itself (2.2 m off, the chain and Arin behind it), and closer (0.8 m): r5's close view was
		// over the shoulder and its brand frame missed the brand (taken a frame after the camera was placed, 0.7 m on)
		auto Freeze = [](bool bOn) { return FStep{ EOp::Freeze, NAME_None, bOn ? 1.f : 0.f, 0.f }; };
		Add(TEXT("blades-u-flight"), FStage{ 7.f }, { Lens(0.f), Cam(0.f, -10.f), Wait(0.6f), K(0.4f), J(0.f), At(TEXT("BL"), 0.24f), Shot(TEXT("u-flight-game")), Wait(0.05f), Freeze(true),
			Close(TEXT("brand0"), 220.f, -120.f), Wait(0.15f), Shot(TEXT("u-flight-close")), Wait(0.15f), Close(TEXT("brand0"), 80.f, -100.f), Wait(0.15f), Shot(TEXT("u-flight-brand")), Wait(0.15f),
			Close(TEXT("brand0"), 0.f, 0.f), Freeze(false), Wait(1.f) });
		// walking (the brands carried at the hips, from the game camera and side on), the guard held, and a
		// Tether Pull mid-haul
		auto Move = [](const TCHAR* Dir, float Hold, float After) { return FStep{ EOp::Move, Dir, Hold, After }; };
		Add(TEXT("blades-u-walk"), Alone, { Lens(0.f), Cam(0.f, -10.f), Wait(0.5f), Move(TEXT("fwd"), 0.f, -1.f), Wait(1.1f), Shot(TEXT("u-walk-game")), Wait(0.1f), Move(TEXT("stop"), 0.f, 0.f), Wait(0.8f),
			Lens(3.2f), Cam(90.f, -6.f), Wait(0.5f), Move(TEXT("fwd"), 0.f, -1.f), Wait(1.1f), Shot(TEXT("u-walk-side")), Move(TEXT("stop"), 0.f, 0.f), Wait(0.6f), Lens(0.f) });
		Add(TEXT("blades-u-guard"), FStage{ 4.f }, { Lens(0.f), Cam(0.f, -10.f), Wait(0.5f), FStep{ EOp::Down, TEXT("IA_Guard"), 0.f, 0.7f }, Shot(TEXT("u-guard-game")), Wait(0.1f),
			Lens(2.6f), Cam(150.f, -8.f), Wait(0.5f), Shot(TEXT("u-guard-front")), FStep{ EOp::Up, TEXT("IA_Guard"), 0.f, 0.5f }, Lens(0.f) });
		for (const bool bSide : { false, true })
			Add(bSide ? TEXT("blades-u-TP-side") : TEXT("blades-u-TP-game"), FStage{ 8.f }, { bSide ? Lens(9.5f) : Lens(0.f), bSide ? Cam(72.f, -10.f) : Cam(0.f, -10.f), Wait(0.6f),
				Tap(TEXT("IA_Pull"), 0.05f, 0.f), At(TEXT("TP"), 0.3f), Shot(bSide ? TEXT("u-TP-side") : TEXT("u-TP-game")), Wait(1.2f), Lens(0.f) });
		// (on the fist's middle, from 60 cm in front and a little out, and from its outer side: with the arms at
		// the sides the round 6 views at 45 cm on the wrist bone looked into the thigh)
		// round 7: the cast's faces (-devBotOnly=cast-): each raider body plain, in Saska's slate, and with its Metal or Cloth
		// sections hidden, seen from 1.3 m in front of the head
		{
			auto PersonStep = [](const TCHAR* Mesh, float Look) { return FStep{ EOp::Person, Mesh, Look, 0.f }; };
			auto Close2 = [](const TCHAR* What, float Cm, float Yaw) { return FStep{ EOp::CloseCam, What, Cm, Yaw }; };
			TArray<FStep> S = { Wait(0.8f) };
			for (const TCHAR* M : { TEXT("RaiderA"), TEXT("RaiderB"), TEXT("RaiderC") })
				for (const float L : { 0.f, 1.f, 2.f, 3.f })
					S.Append({ PersonStep(M, L), Wait(0.3f), Close2(TEXT("person"), 110.f, 180.f), Wait(0.2f), Shot(*FString::Printf(TEXT("cast-%s-%d"), M, FMath::RoundToInt(L))) });
			S.Add(Close2(TEXT("hand_r"), 0.f, 0.f));
			Add(TEXT("cast-faces"), Alone, S);
			// Saska's look (RaiderC, its helmet sections hidden, the hood) from the front, both sides, behind
			TArray<FStep> Hd = { Wait(0.8f), PersonStep(TEXT("RaiderC"), 2.f), Wait(0.3f) };
			for (const float Yaw : { 180.f, 135.f, 90.f, -90.f, 0.f })
				Hd.Append({ Close2(TEXT("person"), 110.f, Yaw), Wait(0.2f), Shot(*FString::Printf(TEXT("cast-hood-%d"), FMath::RoundToInt(Yaw))) });
			Hd.Add(Close2(TEXT("hand_r"), 0.f, 0.f));
			Add(TEXT("cast-hood"), Alone, Hd);
		}
		Add(TEXT("blades-u-hands"), Alone, { Wait(1.4f), Close(TEXT("fist_r"), 60.f, 25.f), Wait(0.1f), Shot(TEXT("u-hand-R-front")), Close(TEXT("fist_r"), 55.f, 90.f), Wait(0.1f), Shot(TEXT("u-hand-R-side")),
			Close(TEXT("fist_l"), 60.f, -25.f), Wait(0.1f), Shot(TEXT("u-hand-L-front")), Close(TEXT("fist_l"), 55.f, -90.f), Wait(0.1f), Shot(TEXT("u-hand-L-side")),
			Close(TEXT("brand0"), 85.f, 105.f), Wait(0.1f), Shot(TEXT("u-brand-R")), Close(TEXT("brand1"), 85.f, -105.f), Wait(0.1f), Shot(TEXT("u-brand-L")), Close(TEXT("hand_r"), 0.f, 0.f), Wait(0.3f) });
	}
	// (-devShotsBlades with lg.R8 1): the blade spec v2 capture list (section 13) replaces the round 7 blade views;
	// the cast faces stay
	if (FParse::Param(LGLaunch::Line(), TEXT("devShotsBlades")) && LGUE3::R8On())
	{
		Scenarios.RemoveAll([](const FScenario& Sc) { return Sc.Name.StartsWith(TEXT("blades-")); });
		BuildBladesV2();
	}
	// the foe faces Arin: look past his left shoulder from close in, the raider front-on right of him
	Add(TEXT("raider-close"), FStage{ .Dist = 2.2f, .X = 0.5, .Z = 22.0, .Yaw = 0.0 }, { Lens(1.5f), Cam(-13.f, -2.f), Wait(0.4f), FStep{ EOp::UntilStrike, NAME_None, 0.25f, 0.f }, Shot(TEXT("08-raider-close")), Lens(0.f), Wait(0.6f) });
	{
		// the pacing strip: six frames 0.1 s apart through Kindling 1-3
		// the camera yawed 15 degrees off Arin's facing: hero on the left third, the foe clear of him on the right
		// v0.3 loop 14: 50 degrees off his back (was 22): from nearly behind, a whip strike is all arms; three-quarter on,
		// the body turning into the blow and the foe's reel both read (loops 1-13: "the hero's body barely changes")
		TArray<FStep> S = { Cam(-50.f, -8.f), Wait(0.5f), Tap(TEXT("IA_Light"), 0.05f, 0.0f) };
		for (int32 I = 0; I < 6; ++I)
		{
			S.Add(Shot(*FString::Printf(TEXT("09-strip-%d"), I)));
			// a tap holds the key 0.05 s: wait the rest, so the frames stay 0.1 s apart
			if (I == 1 || I == 3) { S.Add(Tap(TEXT("IA_Light"), 0.05f, 0.0f)); S.Add(Wait(0.05f)); }
			else S.Add(Wait(0.1f));
		}
		S.Add(Wait(0.6f));
		Add(TEXT("strip"), FStage{ 2.6f }, S); // close enough that the foe's reel fills the frame (the lash reaches 7 m)
	}
}

ALGCharacter* FLGMoveBot::Arin() const
{
	return Mode.IsValid() ? Mode->GetArin() : nullptr;
}

ALGEnemy* FLGMoveBot::Foe() const
{
	if (!Mode.IsValid()) return nullptr;
	for (ALGEnemy* E : Mode->Foes)
		if (IsValid(E) && !E->IsDead()) return E;
	return nullptr;
}

// The scenarios of the design notes, in its order, with its staging distances and its press/wait timings
// (tap = key down, hold, key up; then the wait).
void FLGMoveBot::Build()
{
	auto Tap = [](const TCHAR* A, float Hold, float After) { return FStep{ EOp::Tap, A, Hold, After }; };
	auto J = [&](float After) { return Tap(TEXT("IA_Light"), 0.05f, After); };
	auto K = [&](float After) { return Tap(TEXT("IA_Heavy"), 0.05f, After); };
	auto Space = [&](float Hold, float After) { return Tap(TEXT("IA_Jump"), Hold, After); };
	auto Wait = [](float After) { return FStep{ EOp::Wait, NAME_None, 0.f, After }; };
	auto Sample = [](const TCHAR* Label) { return FStep{ EOp::Sample, Label, 0.f, 0.f }; };
	auto Add = [this](const TCHAR* Name, TArray<FString> Expect, FStage Stage, TArray<FStep> Steps, bool bExtra = false)
	{
		Scenarios.Add(FScenario{ Name, MoveTemp(Expect), Stage, MoveTemp(Steps), bExtra });
	};
	FStage D4{ 4.f }, D3{ 3.f }, Far{ 9.f };

	{
		TArray<FStep> S;
		for (int32 I = 0; I < 6; ++I) S.Add(J(0.23f));
		S.Add(Wait(0.9f));
		Add(TEXT("Kindling L x5"), { TEXT("L1"), TEXT("L2"), TEXT("L3"), TEXT("L4"), TEXT("L5") }, D4, S);
	}
	Add(TEXT("Ashfall H x3"), { TEXT("H1"), TEXT("H2"), TEXT("H3") }, FStage{ 4.6f }, { K(0.42f), K(0.42f), K(0.42f), Wait(1.3f) });
	Add(TEXT("Rising Pyre L L H"), { TEXT("RP") }, D3, { J(0.23f), J(0.23f), K(0.23f), Wait(1.5f) });
	Add(TEXT("Ashen Reap L L L H"), { TEXT("AR") }, D4, { J(0.23f), J(0.23f), J(0.23f), K(0.23f), Wait(1.5f) });
	Add(TEXT("Brand Lance H L"), { TEXT("BL") }, FStage{ 6.f }, { K(0.4f), J(1.3f) });
	Add(TEXT("Ember Cyclone hold L"), { TEXT("CY") }, D4, { Tap(TEXT("IA_Light"), 1.5f, 0.8f) });
	Add(TEXT("Updraft hold H + air L L L + Starfall"), { TEXT("UD"), TEXT("A1"), TEXT("A2"), TEXT("A3"), TEXT("SF") }, FStage{ 2.6f },
		{ Tap(TEXT("IA_Heavy"), 0.52f, 0.08f), J(0.17f), J(0.17f), J(0.17f), K(1.4f) });
	Add(TEXT("Tether Pull E"), { TEXT("TP") }, Far, { Tap(TEXT("IA_Pull"), 0.05f, 1.2f) });
	Add(TEXT("Skyhook air E"), { TEXT("SH") }, FStage{ 6.f }, { FStep{ EOp::AirFoe, NAME_None, 6.f, 0.f }, Space(0.05f, 0.25f), Tap(TEXT("IA_Pull"), 0.05f, 1.3f) });
	Add(TEXT("Ash Leap tap / held"), { TEXT("jump:jump") }, Far, { Space(0.04f, 0.9f), Sample(TEXT("apexTap")), Space(0.4f, 0.9f), Sample(TEXT("apexHeld")) });
	Add(TEXT("Ember Step"), { TEXT("double:double") }, Far, { Space(0.05f, 0.38f), Space(0.05f, 1.3f), Sample(TEXT("doubleGain")) });
	Add(TEXT("Cinder Drift"), { TEXT("glide:glide") }, Far, { Space(0.05f, 0.38f), Space(1.6f, 0.7f), Sample(TEXT("glideSeconds")), Sample(TEXT("glideFall")) });
	Add(TEXT("Ash Roll (Shift tap, L)"), { TEXT("roll:roll") }, Far, { Tap(TEXT("IA_Shift"), 0.09f, 0.95f), Tap(TEXT("IA_Roll"), 0.05f, 0.95f) });
	Add(TEXT("Cinder Slip (perfect roll)"), { TEXT("slip:slip") }, FStage{ 1.9f }, { FStep{ EOp::UntilStrike, NAME_None, 0.12f, 0.f }, Tap(TEXT("IA_Shift"), 0.06f, 1.2f) });
	Add(TEXT("Flicker Step (double-tap D)"), { TEXT("sidestep:sidestep") }, D4, { Tap(TEXT("IA_TapR"), 0.04f, 0.09f), Tap(TEXT("IA_TapR"), 0.04f, 0.7f) });
	Add(TEXT("Shackle Guard (hold Q)"), { TEXT("guard:block") }, FStage{ 1.9f },
		{ FStep{ EOp::Down, TEXT("IA_Guard"), 0.f, 0.3f }, FStep{ EOp::UntilStrike, NAME_None, 0.05f, 0.5f }, FStep{ EOp::Up, TEXT("IA_Guard"), 0.f, 0.3f } });
	Add(TEXT("Shackle Snap (Q as it lands)"), { TEXT("parry:parry") }, FStage{ 1.9f }, { FStep{ EOp::UntilStrike, NAME_None, 0.05f, 0.f }, Tap(TEXT("IA_Guard"), 0.06f, 1.2f) });
	{
		FStage Fury{ 3.f };
		Fury.bFury = true;
		Add(TEXT("Ash Fury (R)"), { TEXT("fury:fury_r") }, Fury, { Tap(TEXT("IA_Fury"), 0.05f, 1.2f), J(0.23f), J(0.23f), J(0.23f), J(0.8f) });
		Add(TEXT("Ash Fury (Shift+Q)"), { TEXT("fury:fury_shiftq") }, Fury,
			{ FStep{ EOp::Down, TEXT("IA_Shift"), 0.f, 0.f }, Tap(TEXT("IA_Guard"), 0.05f, 0.f), FStep{ EOp::Up, TEXT("IA_Shift"), 0.f, 1.f } });
	}
	Add(TEXT("Ember Surge (F)"), { TEXT("surge:surge") }, FStage{ 6.f }, { Tap(TEXT("IA_Surge"), 0.05f, 1.f) });
	Add(TEXT("Lock on (Tab)"), { TEXT("lock:lock") }, FStage{ 6.f }, { Tap(TEXT("IA_Lock"), 0.05f, 0.3f), Tap(TEXT("IA_Lock"), 0.05f, 0.2f) });
	// the father's sword string is gone; ten new moves, each
	// expected to hit
	{
		auto Give = [](const TCHAR* What, float Value, float After = 0.f) { return FStep{ EOp::Give, What, Value, After }; };
		auto Spawn = [](const TCHAR* What, float Ahead, float Left = 0.f) { return FStep{ EOp::Spawn, What, Ahead, Left }; };
		auto E = [&](float After) { return Tap(TEXT("IA_Pull"), 0.05f, After); };
		auto Guarded = [&](const TCHAR* Action) -> TArray<FStep>
		{
			return { Give(TEXT("cool"), 0.f), FStep{ EOp::Down, TEXT("IA_Guard"), 0.f, 0.25f }, Tap(Action, 0.05f, 0.f), FStep{ EOp::Up, TEXT("IA_Guard"), 0.f, 1.6f } };
		};
		Add(TEXT("Searing Drag H H L"), { TEXT("DR") }, D4, { K(0.42f), K(0.42f), J(1.2f) });
		Add(TEXT("Kindling Dive jump L, then L"), { TEXT("AJ") }, D4, { Space(0.05f, 0.22f), J(0.5f), J(1.0f) });
		Add(TEXT("Ember Spike Updraft + air L L H"), { TEXT("AK") }, FStage{ 2.6f }, { Tap(TEXT("IA_Heavy"), 0.52f, 0.08f), J(0.17f), J(0.17f), K(1.4f) });
		Add(TEXT("Hearthbreak E on an open foe"), { TEXT("GB") }, FStage{ 2.0f }, { Give(TEXT("open"), 5.f), E(1.6f) });
		Add(TEXT("Cinder Hurl E then H"), { TEXT("GH") }, FStage{ 2.0f }, { Spawn(TEXT("raider"), 3.f, 3.f), Give(TEXT("open"), 5.f), E(0.35f), K(1.6f) });
		Add(TEXT("Chainfall E on an open foe far"), { TEXT("GC") }, FStage{ 7.0f }, { Give(TEXT("open"), 5.f), E(1.8f) });
		{
			FStage Boss{ 3.5f };
			Boss.bBoss = true;
			Add(TEXT("Pyre Bind E on a broken giant"), { TEXT("PB") }, Boss, { Give(TEXT("break"), 100.f, 0.3f), E(2.4f) });
		}
		Add(TEXT("Cinder Maelstrom hold Q + L"), { TEXT("EM") }, D4, Guarded(TEXT("IA_Light")));
		Add(TEXT("Rift Brand hold Q + H"), { TEXT("ER") }, D4, Guarded(TEXT("IA_Heavy")));
		Add(TEXT("Pyreshard hold Q + F"), { TEXT("EP") }, FStage{ 8.f }, Guarded(TEXT("IA_Surge")));
	}
	// release AIR-16: what players do with jump attacks (rule checks, not counted among the moves): each passes when
	// its expected move hits (or is performed) and its sample is in range
	{
		FStage Standing{ 1.6f };
		Add(TEXT("AIR jump + L on a standing raider (hits, foe leaves Air in 2 s)"), { TEXT("AJ") }, Standing,
			{ Space(0.05f, 0.12f), J(2.2f), Sample(TEXT("foeAir")) }, true);
		// (the same press with no juggled foe near is Kindling Dive; the A1 rule above is the juggle's)
		FStage NoFoe{ 9.f };
		NoFoe.bFoe = false;
		Add(TEXT("AIR steer (WASD in the air moves Arin 1.5 m or more)"), { TEXT("jump:jump") }, NoFoe,
			{ Space(0.05f, 0.1f), Sample(TEXT("mark")), FStep{ EOp::Move, TEXT("fwd"), 0.5f, 0.f }, FStep{ EOp::UntilGround, NAME_None, 0.15f, 0.f }, Sample(TEXT("travel")) }, true);
		Add(TEXT("AIR L just before touchdown (the dive still strikes)"), { TEXT("AJ") }, NoFoe,
			{ Space(0.05f, 0.38f), FStep{ EOp::UntilGround, NAME_None, 0.3f, 0.f }, J(0.9f) }, true);
		FStage Boss{ 2.2f };
		Boss.bBoss = true;
		Add(TEXT("AIR jump + L on Veyr (hits a boss in the air)"), { TEXT("AJ") }, Boss, { Space(0.05f, 0.3f), J(1.2f) }, true);
	}
	// rule checks (spec section 4), not counted among the 39
	{
		FStage NoFoe{ 9.f };
		NoFoe.bFoe = false;
		Add(TEXT("Coyote time (jump 0.06 s after a 0.6 m drop)"), { TEXT("coyote:coyote") }, NoFoe, { FStep{ EOp::Ledge, NAME_None, 0.6f, 0.06f }, Space(0.05f, 0.9f) }, true);
		Add(TEXT("Jump buffer (Space just before touchdown)"), { TEXT("buffer:buffer") }, NoFoe,
			{ Space(0.05f, 0.38f), Space(0.05f, 0.1f), FStep{ EOp::UntilGround, NAME_None, 1.2f, 0.f }, Space(0.05f, 0.9f) }, true);
	}
	// systems (after the 39, so nothing they leave behind touches the moves): each passes when all its counters fire
	{
		auto Give = [](const TCHAR* What, float Value, float After = 0.f) { return FStep{ EOp::Give, What, Value, After }; };
		auto Spawn = [](const TCHAR* What, float Ahead, float Left = 0.f) { return FStep{ EOp::Spawn, What, Ahead, Left }; };
		auto E = [&](float After) { return Tap(TEXT("IA_Pull"), 0.05f, After); };
		FStage NoFoe{ 9.f };
		NoFoe.bFoe = false;
		Add(TEXT("SYS take damage (a raider's blow lands)"), { TEXT("hurt:hurt") }, FStage{ 1.9f },
			{ FStep{ EOp::UntilStrike, NAME_None, 0.0f, 0.6f }, Sample(TEXT("health")) }, true);
		Add(TEXT("SYS orbs (heartwood, rage, frost-sap)"), { TEXT("orb_health:orb_health"), TEXT("orb_rage:orb_rage"), TEXT("orb_sap:orb_sap") }, NoFoe,
			{ Give(TEXT("health"), 40.f), Give(TEXT("fury"), 0.f), Give(TEXT("sap"), 0.f), Sample(TEXT("health")),
			  Spawn(TEXT("orb_heartwood"), 1.8f), Spawn(TEXT("orb_rage"), 1.8f, 0.6f), Spawn(TEXT("orb_sap"), 1.8f, -0.6f), Wait(2.6f),
			  Sample(TEXT("health")), Sample(TEXT("fury")), Sample(TEXT("sap")) }, true);
		Add(TEXT("SYS breakable urn (L breaks it, orbs spill)"), { TEXT("urn:urn"), TEXT("orb_sap:orb_sap") }, NoFoe,
			{ Give(TEXT("sap"), 0.f), Spawn(TEXT("urn"), 2.4f), Wait(0.3f), J(3.f), Sample(TEXT("sap")) }, true);
		Add(TEXT("SYS chests (a cache; a marked chest completes a segment)"), { TEXT("chest:chest"), TEXT("fragment:fragment"), TEXT("segment:segment") }, NoFoe,
			{ Spawn(TEXT("cache"), 1.3f), E(2.4f), Give(TEXT("frag_health"), 2.f), Spawn(TEXT("chest_health"), 1.4f, 1.2f), Wait(0.1f), E(2.6f),
			  Sample(TEXT("maxHealth")), Sample(TEXT("sap")) }, true);
		Add(TEXT("SYS burned stone (buy Tether Edge, unlock Ember Cyclone)"), { TEXT("upgrade:upgrade"), TEXT("unlock:unlock"), TEXT("CY") }, FStage{ 3.2f },
			{ Give(TEXT("lock"), 1.f), Give(TEXT("sap"), 200.f), Spawn(TEXT("stone"), 1.4f, 1.9f), E(0.4f), FStep{ EOp::Pick, NAME_None, 0.f, 0.f }, J(0.3f),
			  FStep{ EOp::Pick, NAME_None, 2.f, 0.f }, J(0.3f), E(0.5f), Sample(TEXT("sap")), Sample(TEXT("edge")), J(1.0f), Sample(TEXT("dmgL1")),
			  Tap(TEXT("IA_Light"), 1.5f, 0.8f), Give(TEXT("unlockall"), 1.f) }, true);
		Add(TEXT("SYS cairn, death, fade and respawn (orbs kept)"), { TEXT("checkpoint:checkpoint"), TEXT("death:death"), TEXT("respawn:respawn") }, FStage{ 1.9f },
			{ Spawn(TEXT("cairn"), -2.2f), Wait(0.4f), Give(TEXT("sap"), 77.f), Give(TEXT("health"), 1.f), FStep{ EOp::UntilStrike, NAME_None, 0.0f, 4.6f },
			  Sample(TEXT("health")), Sample(TEXT("sap")), Sample(TEXT("respawnDist")) }, true);
		// story moves (extras: the 39 stay the v0.10 set)
		Add(TEXT("STORY Tether Swing (E at a ringed post)"), { TEXT("swing:swing") }, NoFoe, { Spawn(TEXT("anchor"), 6.f), Wait(0.4f), E(2.2f) }, true);
		Add(TEXT("STORY Tether Haul (E on an ice slab)"), { TEXT("pull:pull") }, NoFoe, { Spawn(TEXT("block"), 4.f), Wait(0.4f), E(1.8f) }, true);
		Add(TEXT("STORY Undertow (E tears a shield away)"), { TEXT("UT"), TEXT("shield_torn:shield_torn") }, NoFoe,
			{ Give(TEXT("undertow"), 1.f), Spawn(TEXT("shield"), 3.f), Wait(0.8f), E(1.6f), Give(TEXT("undertow"), 0.f) }, true);
		Add(TEXT("SYS body: jog, stop, turn in place (foot slide)"), { TEXT("stop:stop"), TEXT("turn:turn") }, NoFoe,
			{ FStep{ EOp::Move, TEXT("fwd"), 1.8f, 0.f }, Sample(TEXT("footSlide")), Sample(TEXT("strideScale")), Sample(TEXT("clipPace")), Wait(0.9f),
			  FStep{ EOp::Move, TEXT("back"), 1.2f, 0.6f }, Sample(TEXT("footSlideTurn")) }, true);
	}
}

// Staging (not input): the lane at JS (0, 10) facing up the valley, one passive unkillable foe
// Dist metres ahead, Arin back to neutral with full meters and the Tethers in hand.
void FLGMoveBot::Stage(const FScenario& S)
{
	ALGCharacter* A = Arin();
	ALGGameMode* M = Mode.Get();
	if (!A || !M) return;
	M->ClearFoes();
	for (const TWeakObjectPtr<AActor>& W : Spawned)
		if (AActor* X = W.Get()) X->Destroy();
	Spawned.Reset();
	for (TActorIterator<ALGOrb> It(M->GetWorld()); It; ++It) It->Destroy();
	if (ULGProgressSubsystem* P = M->GetWorld()->GetSubsystem<ULGProgressSubsystem>())
	{
		P->Counts.Reset();
		P->Breakables.RemoveAll([](const TWeakObjectPtr<ALGBreakable>& B) { return !B.IsValid(); });
		P->Interactables.RemoveAll([](const TWeakObjectPtr<AActor>& I) { return !I.IsValid(); });
	}
	// the save slot's story flags load at startup: after a chapter-bot run past Mardun, E on the ground is Undertow and
	// "Tether Pull E" performed UT, not TP (38/39 ). Every scenario starts without it; the Undertow one gives it
	if (ULGSaveSubsystem* Save = M->GetGameInstance()->GetSubsystem<ULGSaveSubsystem>()) Save->bUndertow = false;
	A->UnlockTethers();
	A->UnlockFire();
	A->ResetForQA();
	const FStage& Spot = S.Stage;
	M->PlaceArin(Spot.X, Spot.Z, Spot.Yaw);
	// JS forward (sin, cos) and the side that was +x when facing the gate
	const double Fx = FMath::Sin(Spot.Yaw), Fz = FMath::Cos(Spot.Yaw), Rx = -FMath::Cos(Spot.Yaw), Rz = FMath::Sin(Spot.Yaw);
	if (Spot.Attackers > 0)
	{
		// raiders coming in from ahead and both flanks (they fight; Arin cannot be hurt in a shot)
		const double Side[3] = { 0.0, -3.5, 3.8 };
		for (int32 I = 0; I < Spot.Attackers; ++I)
		{
			const double Ahead = Spot.Dist - I * 1.5;
			M->SpawnFoe(ELGFoeKind::Raider, Spot.X + Fx * Ahead + Rx * Side[I % 3], Spot.Z + Fz * Ahead + Rz * Side[I % 3], 9999.f);
		}
	}
	else if (Spot.bFoe)
		if (ALGEnemy* E = M->SpawnFoe(Spot.bBoss ? ELGFoeKind::Veyr : DummyKind(), Spot.X + Fx * Spot.Dist, Spot.Z + Fz * Spot.Dist, 9999.f))
		{
			E->SetDummy(true);
			// (the blade spec v2 captures' dummy stands still at its distance)
			if (LGUE3::R9On() && S.Name.StartsWith(TEXT("v2-"))) E->SetDummyStill(true);
			// (a dummy off to one side, degrees from ahead, to the right)
			if (Spot.FoeAngle != 0.f)
			{
				const float Ar = FMath::DegreesToRadians(Spot.FoeAngle);
				const FVector P = A->GetActorLocation() + (A->GetActorForwardVector() * FMath::Cos(Ar) + A->GetActorRightVector() * FMath::Sin(Ar)) * Spot.Dist * 100.f;
				E->SetActorLocation(FVector(P.X, P.Y, E->GetActorLocation().Z), false, nullptr, ETeleportType::TeleportPhysics);
			}
		}
	// (the shot camera back to the game's)
	if (APlayerController* PC = Cast<APlayerController>(A->GetController())) PC->SetViewTarget(A);
	UGameplayStatics::SetGlobalTimeDilation(A, 1.f);
	if (bShots) A->SetImmune(30.f);
	if (ULGCameraRig* Rig = A->GetCameraRig())
	{
		if (RigDistance[0] <= 0.f) { RigDistance[0] = Rig->ExploreDistance; RigDistance[1] = Rig->CombatDistance; RigDistance[2] = Rig->SprintDistance; }
		Rig->ExploreDistance = RigDistance[0];
		Rig->CombatDistance = RigDistance[1];
		Rig->SprintDistance = RigDistance[2];
	}
	if (S.Stage.bFury) A->GetCombo()->AddFury(100.f);
	A->ResetFireCooldown();
}

bool FLGMoveBot::RunStep(const FStep& S, float Dt)
{
	ALGCharacter* A = Arin();
	if (!A) return true;
	StepTime += Dt;
	switch (S.Op)
	{
	case EOp::Tap:
		if (!bPressed)
		{
			A->BotPress(S.Action);
			bPressed = true;
			if (FParse::Param(LGLaunch::Line(), TEXT("devBotPresses"))) UE_LOG(LogLastGod, Log, TEXT("LGBot   press %s | %s"), *S.Action.ToString(), *A->GetCombo()->DescribeForQA());
			if (A->GetCharacterMovement()->IsFalling())
				UE_LOG(LogLastGod, Log, TEXT("LGBot   air press %s: falling, %.2f m up | %s | free %d"), *S.Action.ToString(), A->GetHeightAboveGround(), *A->GetCombo()->DescribeForQA(), A->IsFreeToAttack());
		}
		if (!bReleased && StepTime >= S.A) { A->BotRelease(S.Action); bReleased = true; }
		return bReleased && StepTime >= S.A + S.B;
	case EOp::Down:
		if (!bPressed) { A->BotPress(S.Action); bPressed = true; }
		return StepTime >= S.B;
	case EOp::Up:
		if (!bPressed) { A->BotRelease(S.Action); bPressed = true; }
		return StepTime >= S.B;
	case EOp::Wait:
		return StepTime >= S.B;
	case EOp::UntilStrike:
	{
		ALGEnemy* E = Foe();
		if (!E) return true;
		if (!bTriggered)
		{
			// a fresh wind-up (0.6 s left), the foe 1.9 m in front of Arin
			bTriggered = true;
			const FVector P = A->GetActorLocation() + A->GetActorForwardVector() * 190.f;
			E->SetActorLocation(FVector(P.X, P.Y, E->GetActorLocation().Z), false, nullptr, ETeleportType::TeleportPhysics);
			E->ForceWindup(0.6f);
			StepTime = 0.f;
		}
		if (!bPressed && (E->GetFoeState() != ELGFoeState::Windup || E->GetStateTimer() < S.A || StepTime > StrikeTimeout))
		{
			bPressed = true;
			StepTime = 0.f;
		}
		return bPressed && StepTime >= S.B;
	}
	case EOp::UntilMove:
	{
		const ULGComboComponent* C = A->GetCombo();
		const LGCore::MoveSpec* M = C->GetCurrentMove();
		return StepTime > StrikeTimeout || (M && FString(UTF8_TO_TCHAR(M->Id.c_str())) == S.Action.ToString() && C->GetMoveTime() >= S.A);
	}
	case EOp::UntilGround:
		if (StepTime > StrikeTimeout || (A->GetCharacterMovement()->IsFalling() && A->GetVelocity().Z < 0.f && A->GetHeightAboveGround() <= S.A))
		{
			UE_LOG(LogLastGod, Log, TEXT("LGBot   near the ground: %.2f m up, falling %.1f m/s, after %.2f s"), A->GetHeightAboveGround(), -A->GetVelocity().Z / 100.f, StepTime);
			return true;
		}
		return false;
	case EOp::AirFoe:
		if (ALGEnemy* E = Foe(); E && !bTriggered)
		{
			bTriggered = true;
			const FVector P = A->GetActorLocation() + A->GetActorForwardVector() * S.A * 100.f;
			E->SetActorLocation(FVector(P.X, P.Y, E->GetActorLocation().Z), false, nullptr, ETeleportType::TeleportPhysics);
			E->ForceAir(220.f, 4.f);
		}
		return StepTime >= S.B;
	case EOp::Ledge:
		if (!bTriggered) { bTriggered = true; A->StepOffLedge(S.A * 100.f); }
		return StepTime >= S.B;
	case EOp::Shot:
	{
		const FString File = FPaths::Combine(ReportFile, S.Action.ToString() + TEXT(".png"));
		FScreenshotRequest::RequestScreenshot(File, false, false);
		++ShotCount;
		// QA: the effects alive round Arin at the frame (which system draws a fireball)
		if (FParse::Param(LGLaunch::Line(), TEXT("devShotsBlades")))
			for (TObjectIterator<UNiagaraComponent> It; It; ++It)
				if (It->GetWorld() == A->GetWorld() && It->IsActive() && It->GetAsset() && FVector::Dist(It->GetComponentLocation(), A->GetActorLocation()) < 900.f)
					UE_LOG(LogLastGod, Log, TEXT("LGShot fx %s: %s at %.0f cm from Arin (owner %s)"), *S.Action.ToString(), *It->GetAsset()->GetName(), FVector::Dist(It->GetComponentLocation(), A->GetActorLocation()), It->GetOwner() ? *It->GetOwner()->GetName() : TEXT("-"));
		FString Cam;
		if (const APlayerController* PC = Cast<APlayerController>(A->GetController()); PC && PC->PlayerCameraManager)
			Cam = FString::Printf(TEXT(", camera %s, %.1f m from Arin, fov %.0f"), *PC->PlayerCameraManager->GetCameraLocation().ToCompactString(),
				FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(), A->GetActorLocation()) / 100.f, PC->PlayerCameraManager->GetFOVAngle());
		// the nearest foe's body tilt (the hit reel), to check the reaction is on screen when the frame is taken
		FString Foe;
		if (ALGGameMode* M = Mode.Get())
		{
			TActorIterator<ALGEnemy> It(M->GetWorld());
			if (It) Foe = FString::Printf(TEXT(", foe mesh %s"), *It->GetMesh()->GetRelativeRotation().ToCompactString());
		}
		UE_LOG(LogLastGod, Log, TEXT("LGShot %s (move %s, combo %d, Arin %s%s%s)"), *File, *A->GetCombo()->GetCurrentMoveId().ToString(), A->GetCombo()->GetComboCount(), *A->GetActorLocation().ToCompactString(), *Cam, *Foe);
		// the tethers at the frame (thrown links, how many glow) and each brand's blade middle on screen (the QA crops
		// round it to measure clipped white)
		if (const ULGTetherComponent* T = A->GetTethers())
		{
			FString Screen;
			if (const APlayerController* PC = Cast<APlayerController>(A->GetController()))
				for (int32 H = 0; H < 2; ++H)
				{
					FVector2D P;
					const bool bOn = PC->ProjectWorldLocationToScreen(T->BrandCentre(H), P, false);
					Screen += FString::Printf(TEXT(" brand%d %s %.0f %.0f"), H, bOn ? TEXT("on") : TEXT("off"), P.X, P.Y);
				}
			UE_LOG(LogLastGod, Log, TEXT("LGShotTethers %s: %s;%s"), *FPaths::GetBaseFilename(File), *T->DescribeForQA(), *Screen);
		}
		return true;
	}
	case EOp::CloseCam:
	{
		APlayerController* PC = Cast<APlayerController>(A->GetController());
		if (!PC) return true;
		if (S.A <= 0.f)
		{
			PC->SetViewTarget(A);
			if (ACameraActor* Old = CloseCamera.Get()) Old->Destroy();
			return true;
		}
		const FString What = S.Action.ToString();
		FVector Target = A->GetActorLocation();
		if (What.StartsWith(TEXT("brand")) && A->GetTethers()) Target = A->GetTethers()->BrandCentre(What.EndsWith(TEXT("1")) ? 1 : 0);
		else if (What == TEXT("person") && PersonBody.IsValid())
		{
			const USkeletalMeshComponent* C = PersonBody->GetSkeletalMeshComponent();
			Target = C && C->GetBoneIndex(TEXT("head")) != INDEX_NONE ? C->GetBoneLocation(TEXT("head")) : PersonBody->GetActorLocation() + FVector(0, 0, 160.f);
		}
		// the fist's middle (the wrist to the middle knuckle), not the wrist bone
		else if (What.StartsWith(TEXT("fist")))
		{
			const TCHAR* Sd = What.EndsWith(TEXT("l")) ? TEXT("l") : TEXT("r");
			const FName Hb(*FString::Printf(TEXT("hand_%s"), Sd)), Mb(*FString::Printf(TEXT("middle_01_%s"), Sd));
			if (A->GetMesh()->GetBoneIndex(Hb) != INDEX_NONE) Target = A->GetMesh()->GetBoneLocation(Hb);
			if (A->GetMesh()->GetBoneIndex(Mb) != INDEX_NONE) Target = FMath::Lerp(Target, A->GetMesh()->GetBoneLocation(Mb), 0.6f);
		}
		else if (A->GetMesh()->DoesSocketExist(S.Action)) Target = A->GetMesh()->GetSocketLocation(S.Action);
		const FVector Dir = FRotator(0.f, A->GetActorRotation().Yaw + S.B, 0.f).Vector();
		const FVector From = Target + Dir * S.A + FVector(0.f, 0.f, S.A * 0.2f);
		// QA: what draws near the framed point (a flame on the fist: which component is it)
		if (FParse::Param(LGLaunch::Line(), TEXT("devShotsBlades")))
			for (TObjectIterator<UPrimitiveComponent> It; It; ++It)
				if (It->GetWorld() == A->GetWorld() && It->IsRegistered() && It->IsVisible() && FVector::Dist(It->Bounds.Origin, Target) < 80.f && It->Bounds.SphereRadius < 400.f)
					UE_LOG(LogLastGod, Log, TEXT("LGShot near %s: %s %s of %s (r %.0f cm)"), *What, *It->GetClass()->GetName(), *It->GetName(), It->GetOwner() ? *It->GetOwner()->GetName() : TEXT("-"), It->Bounds.SphereRadius);
		ACameraActor* Cam = CloseCamera.Get();
		if (!Cam)
		{
			FActorSpawnParameters P;
			P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Cam = A->GetWorld()->SpawnActor<ACameraActor>(From, FRotator::ZeroRotator, P);
			CloseCamera = Cam;
			if (Cam)
			{
				Cam->GetCameraComponent()->SetFieldOfView(45.f);
				Cam->GetCameraComponent()->bConstrainAspectRatio = false;
			}
		}
		if (Cam)
		{
			Cam->SetActorLocationAndRotation(From, (Target - From).Rotation());
			PC->SetViewTarget(Cam);
		}
		return true;
	}
	case EOp::Camera:
		if (APlayerController* PC = Cast<APlayerController>(A->GetController()))
		{
			PC->SetIgnoreLookInput(true);
			PC->SetControlRotation(FRotator(S.B, A->GetActorRotation().Yaw + S.A, 0.f));
		}
		return true;
	case EOp::Lens:
		if (ULGCameraRig* Rig = A->GetCameraRig())
		{
			const float D = S.A > 0.f ? S.A * 100.f : 0.f;
			Rig->ExploreDistance = D > 0.f ? D : RigDistance[0];
			Rig->CombatDistance = D > 0.f ? D : RigDistance[1];
			Rig->SprintDistance = D > 0.f ? D : RigDistance[2];
		}
		return true;
	case EOp::Sample:
	{
		const FString L = S.Action.ToString();
		const ULGProgressSubsystem* P = A->GetWorld()->GetSubsystem<ULGProgressSubsystem>();
		const ULGAnimInstance* Body = Cast<ULGAnimInstance>(A->GetMesh()->GetAnimInstance());
		float V = 0.f;
		if (L.StartsWith(TEXT("apex"))) V = A->GetLastApex();
		else if (L == TEXT("doubleGain")) V = A->GetLastDoubleGain();
		else if (L == TEXT("glideSeconds")) V = A->GetGlideSeconds();
		else if (L == TEXT("glideFall")) V = A->GetGlideFallSpeed();
		else if (L == TEXT("health")) V = A->GetHealth()->GetHealth();
		else if (L == TEXT("maxHealth")) V = A->GetHealth()->GetMaxHealth();
		else if (L == TEXT("fury")) V = A->GetCombo()->GetFury();
		else if (L == TEXT("sap")) V = P ? P->Sap : -1.f;
		else if (L == TEXT("edge")) V = P ? P->LevelOf(TEXT("edge")) : -1.f;
		else if (L == TEXT("respawnDist")) V = P ? FVector::Dist2D(P->CheckpointAt, A->GetActorLocation()) / 100.f : -1.f;
		else if (L == TEXT("dmgL1")) { const FLGMoveStat* St = A->GetCombo()->GetMoveStats().Find(TEXT("L1")); V = St && St->Hits ? St->Damage / St->Hits : -1.f; }
		else if (L.StartsWith(TEXT("footSlide"))) V = Body ? Body->GetFootSlide() : -1.f;
		else if (L == TEXT("strideScale")) V = Body ? Body->GetStrideScale() : -1.f;
		else if (L == TEXT("clipPace")) V = Body ? Body->GetClipPace() : -1.f;
		else if (L == TEXT("foeAir")) { const ALGEnemy* E = Foe(); V = E && E->IsAirborne() ? 1.f : 0.f; }
		else if (L == TEXT("mark")) { Mark = A->GetActorLocation(); V = A->GetCharacterMovement()->IsFalling() ? 1.f : 0.f; }
		else if (L == TEXT("travel")) V = FVector::Dist2D(Mark, A->GetActorLocation()) / 100.f;
		Samples.Add(L, V);
		return true;
	}
	case EOp::Give:
		if (!bTriggered)
		{
			bTriggered = true;
			ULGProgressSubsystem* P = A->GetWorld()->GetSubsystem<ULGProgressSubsystem>();
			const FString W = S.Action.ToString();
			if (W == TEXT("health")) { A->GetHealth()->ResetHealth(); A->GetHealth()->ApplyDamage(A->GetHealth()->GetMaxHealth() - S.A); }
			else if (W == TEXT("fury")) { A->GetCombo()->ResetQA(); A->GetCombo()->AddFury(S.A); }
			else if (P && W == TEXT("sap")) P->Sap = FMath::RoundToInt(S.A);
			else if (P && W == TEXT("frag_health")) P->Fragments[1] = FMath::RoundToInt(S.A);
			else if (P && W == TEXT("lock")) { P->Levels.Reset(); P->LockStartingMoves(); }
			else if (P && W == TEXT("unlockall")) { P->Levels.Reset(); P->UnlockAll(); }
			else if (W == TEXT("open")) { if (ALGEnemy* E = Foe()) E->SetOpen(S.A); }
			else if (W == TEXT("break")) { for (TActorIterator<ALGEnemy> It(A->GetWorld()); It; ++It) if (It->IsBigFoe() && !It->IsDead()) It->AddBreak(S.A); }
			else if (W == TEXT("cool")) A->GetCombo()->ResetPowers();
			else if (W == TEXT("undertow"))
				if (ULGSaveSubsystem* Save = A->GetGameInstance()->GetSubsystem<ULGSaveSubsystem>()) Save->bUndertow = S.A > 0.f;
		}
		return StepTime >= S.B;
	case EOp::Spawn:
		if (!bTriggered)
		{
			bTriggered = true;
			UWorld* World = A->GetWorld();
			const FVector Fwd = A->GetActorForwardVector(), Left = -A->GetActorRightVector();
			FVector At = A->GetActorLocation() + Fwd * S.A * 100.f + Left * S.B * 100.f;
			FHitResult Hit;
			if (World->LineTraceSingleByObjectType(Hit, At + FVector(0, 0, 300.f), At - FVector(0, 0, 600.f), FCollisionObjectQueryParams(ECC_WorldStatic))) At.Z = Hit.ImpactPoint.Z;
			// things face Arin
			const FRotator Facing(0.f, (A->GetActorLocation() - At).Rotation().Yaw, 0.f);
			FActorSpawnParameters SP;
			SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			const FString W = S.Action.ToString();
			AActor* Made = nullptr;
			ULGProgressSubsystem* P = World->GetSubsystem<ULGProgressSubsystem>();
			if (W.StartsWith(TEXT("orb_")) && P)
			{
				FActorSpawnParameters OP = SP;
				if (ALGOrb* O = World->SpawnActor<ALGOrb>(At + FVector(0, 0, 60.f), FRotator::ZeroRotator, OP))
					O->Init(W == TEXT("orb_heartwood") ? ELGOrbKind::Heartwood : W == TEXT("orb_rage") ? ELGOrbKind::Rage : ELGOrbKind::FrostSap, W == TEXT("orb_sap") ? 5 : W == TEXT("orb_rage") ? 12 : 15, FVector(0, 0, 300.f));
			}
			else if (W == TEXT("urn")) { if (ALGBreakable* B = World->SpawnActor<ALGBreakable>(At, Facing, SP)) { B->Setup(TEXT("mixed")); Made = B; } }
			else if (W == TEXT("cache") || W == TEXT("chest_health"))
			{
				// a chest's front (its +X) toward Arin
				if (ALGChest* C = World->SpawnActor<ALGChest>(At, Facing, SP)) { C->Setup(W != TEXT("cache"), ELGFragment::Health); Made = C; }
			}
			else if (W == TEXT("stone")) Made = World->SpawnActor<ALGUpgradeStone>(At, Facing, SP);
			// a ringed post to swing past, an ice slab to haul aside, a Shieldbearer (passive) to tear open
			else if (W == TEXT("anchor")) { if (ALGTetherAnchor* T = World->SpawnActor<ALGTetherAnchor>(At, Facing, SP)) { T->Build(At + Fwd * 600.f); Made = T; } }
			else if (W == TEXT("block")) { if (ALGPullBlock* Bk = World->SpawnActor<ALGPullBlock>(At, Facing, SP)) { Bk->Build(TEXT("ice"), FTransform(Facing, At - Left * 450.f), false); Made = Bk; } }
			else if (W == TEXT("shield"))
			{
				if (ALGEnemy* Foe = World->SpawnActorDeferred<ALGEnemy>(ALGEnemy::StaticClass(), FTransform(Facing, At + FVector(0, 0, 102.f)), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn))
				{
					Foe->Configure(ELGFoeKind::Shieldbearer, 400.f);
					Foe->SetDummy(true);
					Foe->FinishSpawning(FTransform(Facing, At + FVector(0, 0, 102.f)));
					Made = Foe;
				}
			}
			else if (W == TEXT("raider"))
			{
				if (ALGEnemy* Foe = World->SpawnActorDeferred<ALGEnemy>(ALGEnemy::StaticClass(), FTransform(Facing, At + FVector(0, 0, 102.f)), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn))
				{
					Foe->Configure(ELGFoeKind::Raider, 9999.f);
					Foe->SetDummy(true);
					Foe->FinishSpawning(FTransform(Facing, At + FVector(0, 0, 102.f)));
					Made = Foe;
				}
			}
			else if (W == TEXT("cairn")) { if (ALGCheckpoint* C = World->SpawnActor<ALGCheckpoint>(At, FRotator(0.f, A->GetActorRotation().Yaw, 0.f), SP)) { C->Setup(Mode->GetStage(), false); Made = C; } }
			if (Made) Spawned.Add(Made);
		}
		return true;
	case EOp::Pick:
		if (const APlayerController* PC = Cast<APlayerController>(A->GetController()))
			if (ALGHUD* Hud = Cast<ALGHUD>(PC->GetHUD()))
				if (ULGHudWidget* W = Hud->GetWidget()) W->SetMenuIndex(FMath::RoundToInt(S.A));
		return true;
	case EOp::Person:
	{
		if (ASkeletalMeshActor* Old = PersonBody.Get()) Old->Destroy();
		const FVector Fwd = A->GetActorForwardVector();
		FVector At = A->GetActorLocation() + Fwd * 220.f;
		At.Z = A->GetActorLocation().Z - A->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ASkeletalMeshActor* Body = A->GetWorld()->SpawnActor<ASkeletalMeshActor>(At, FRotator(0.f, (-Fwd).Rotation().Yaw - 90.f, 0.f), P);
		if (!Body) return true;
		USkeletalMeshComponent* C = Body->GetSkeletalMeshComponent();
		C->SetMobility(EComponentMobility::Movable);
		LG::ApplyCharacter(C, *S.Action.ToString());
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		const int32 Look = FMath::RoundToInt(S.A);
		if (Look >= 1)
		{
			const TArray<FName> Slots = C->GetMaterialSlotNames();
			for (int32 I = 0; I < Slots.Num(); ++I)
			{
				const FString Sl = Slots[I].ToString();
				const FLinearColor Tint = Sl == TEXT("Cloth") ? FLinearColor(0.55f, 0.62f, 0.72f) : Sl == TEXT("Leather") ? FLinearColor(0.42f, 0.34f, 0.28f) : Sl == TEXT("Metal") ? FLinearColor(0.55f, 0.6f, 0.66f) : FLinearColor::White;
				if (Tint == FLinearColor::White) continue;
				if (UMaterialInstanceDynamic* M = C->CreateDynamicMaterialInstance(I)) M->SetVectorParameterValue(TEXT("Tint"), Tint);
			}
		}
		int32 Hid = 0;
		if (Look == 2) { Hid = LG::ShowSlots(C, { TEXT("Metal") }, false); if (LGUE3::R8On()) LGUE3::AddHeadWrap(C); }
		if (Look == 3) Hid = LG::ShowSlots(C, { TEXT("Cloth") }, false);
		FString SlotList;
		for (const FName& N : C->GetMaterialSlotNames()) SlotList += N.ToString() + TEXT(" ");
		UE_LOG(LogLastGod, Log, TEXT("LGShot person %s look %d: slots %s, %d sections hidden"), *S.Action.ToString(), Look, *SlotList, Hid);
		PersonBody = Body;
		return true;
	}
	case EOp::Freeze:
		UGameplayStatics::SetGlobalTimeDilation(A, S.A > 0.f ? 0.0001f : 1.f);
		return true;
	case EOp::CamV2:
		if (const FCamSpec* C = CamSpecs.Find(S.Action)) { CurrentCam = S.Action.ToString(); PlaceCamV2(*C); }
		return true;
	case EOp::UntilHit:
	{
		const ULGTetherComponent* T = A->GetTethers();
		const double Now = A->GetWorld()->GetTimeSeconds();
		if (StepTime > 4.f) { UE_LOG(LogLastGod, Warning, TEXT("LGShotV2: no brand hit within 4 s")); return true; }
		return T && T->LastHitTime() > StepStartGameTime - 2.0 && Now - T->LastHitTime() >= S.A;
	}
	case EOp::UntilBrandView:
	{
		const ULGTetherComponent* T = A->GetTethers();
		const APlayerController* PC = Cast<APlayerController>(A->GetController());
		if (StepTime > 1.5f || !T || !PC || !PC->PlayerCameraManager) return true;
		const FVector L = PC->PlayerCameraManager->GetCameraLocation();
		const FRotator R = PC->PlayerCameraManager->GetCameraRotation();
		FVector2D Sc;
		const FVector B = T->BrandCentre(0);
		return T->IsOut(0) && LGUE3::Project(B, L, R, PC->PlayerCameraManager->GetFOVAngle(), 16.f / 9.f, Sc) && FMath::Abs(Sc.X) < 0.95f && FMath::Abs(Sc.Y) < 0.95f && FVector::DotProduct(B - L, R.Vector()) > 300.f;
	}
	case EOp::ShotV2:
	{
		// frame 0 the clock stops; 8 frames to settle (TAA); then the png and the json; then the mask (stencil post-process,
		// no anti-aliasing) and its png; then the clock runs again unless B says hold. (The first shot after the clock ran
		// or after the view came from Arin's own camera waits 14 frames more: its png showed the frame before.)
		const bool bImage = S.A > 0.f;
		APlayerController* PCs = Cast<APlayerController>(A->GetController());
		if (OpFrame == 0 && !bWarmDone)
		{
			// (the first shot after the view came from Arin's own camera is taken twice and the first one thrown away: its png
			// was drawn with the game camera's projection, the mask with the shot camera's)
			bWarm = !PCs || PCs->GetViewTarget() != CloseCamera.Get();
			ShotDelay = bWarm ? 6 : 0;
			UGameplayStatics::SetGlobalTimeDilation(A, 0.0001f);
		}
		const FString Base = FPaths::Combine(bWarm ? FPaths::Combine(ReportFile, TEXT("_warm")) : ReportFile, S.Action.ToString());
		const int32 F = OpFrame - ShotDelay;
		if (const FCamSpec* C = CamSpecs.Find(FName(*CurrentCam)); C && F < 10) PlaceCamV2(*C);
		static const bool bProbe = FParse::Param(LGLaunch::Line(), TEXT("devShotProbe"));
		if (bProbe && bImage && (F == 3 || F == 6)) FScreenshotRequest::RequestScreenshot(Base + FString::Printf(TEXT(".probe%d.png"), F), false, false);
		if (F == 9)
		{
			if (bImage) { FScreenshotRequest::RequestScreenshot(Base + TEXT(".png"), false, false); ++ShotCount; }
			WriteShotJson(Base + TEXT(".json"), S.Action.ToString());
		}
		if (F == 12) SetMaskView(true);
		if (F == 16) FScreenshotRequest::RequestScreenshot(Base + TEXT(".mask.png"), false, false);
		if (F == 19)
		{
			SetMaskView(false);
			if (bWarm) { bWarm = false; bWarmDone = true; OpFrame = 0; ShotDelay = 0; return false; }
			bWarmDone = false;
			if (S.B <= 0.f) UGameplayStatics::SetGlobalTimeDilation(A, 1.f);
			return true;
		}
		++OpFrame;
		return false;
	}
	}
	return true;
}

void FLGMoveBot::Collect(const FScenario& S)
{
	ALGCharacter* A = Arin();
	if (!A) return;
	const ULGComboComponent* C = A->GetCombo();
	TArray<FString> Per;
	FString Line = FString::Printf(TEXT("%-50s frames %4d mean %5.1f ms p95 %5.1f |"), *S.Name, Frames.Num(), Mean(Frames), Quantile(Frames, 0.95f));
	for (const FString& X : S.Expect)
	{
		FString Id = X, Counter;
		X.Split(TEXT(":"), &Id, &Counter);
		int32 Done = 0, Hits = 0;
		float Damage = 0.f, First = -1.f;
		FString Reacts;
		const ULGProgressSubsystem* Prog = A->GetWorld()->GetSubsystem<ULGProgressSubsystem>();
		if (!Counter.IsEmpty()) Done = A->GetActionCounts().FindRef(Counter) + (Prog ? Prog->Counts.FindRef(Counter) : 0);
		else
		{
			Done = C->GetUseCounts().FindRef(Id);
			if (const FLGMoveStat* St = C->GetMoveStats().Find(Id))
			{
				Hits = St->Hits;
				Damage = St->Damage;
				First = St->FirstContact;
				Reacts = FString::Join(St->Reactions.Array(), TEXT(","));
			}
		}
		// Ash Fury's burst lands as the "fury" move
		if (Id == TEXT("fury"))
			if (const FLGMoveStat* St = C->GetMoveStats().Find(TEXT("fury"))) { Hits = St->Hits; Damage = St->Damage; }
		if (!S.bExtra)
		{
			++Expected;
			if (Done > 0) ++Performed;
			else Missing.Add(Id);
			// an attack move also has to connect (a counter, such as a jump or a roll, cannot)
			if (Counter.IsEmpty() && Id != TEXT("fury")) { ++HitExpected; if (Hits > 0) ++HitMoves; else NoHit.Add(Id); }
		}
		Per.Add(FString::Printf(TEXT("{\"id\": \"%s\", \"performed\": %d, \"hits\": %d, \"damage\": %.0f, \"firstContact\": %s, \"reacts\": \"%s\"}"),
			*Id, Done, Hits, Damage, First >= 0.f ? *FString::Printf(TEXT("%.3f"), First) : TEXT("null"), *Reacts));
		Line += FString::Printf(TEXT(" %s:%dx hits %d%s"), *Id, Done, Hits, First >= 0.f ? *FString::Printf(TEXT(" @%.3fs"), First) : TEXT(""));
	}
	// release AIR-16: a jump-attack check passes when its moves hit (a counter: fired) and its sample is in range
	if (S.Name.StartsWith(TEXT("AIR")))
	{
		++AirRun;
		bool bOk = !Line.Contains(TEXT(":0x"));
		for (const FString& X : S.Expect)
			if (!X.Contains(TEXT(":")) && X.StartsWith(TEXT("A")) && S.Stage.bFoe) // (with no foe staged: performed is enough)
			{
				const FLGMoveStat* St = C->GetMoveStats().Find(X);
				bOk &= St && St->Hits > 0;
			}
		if (const float* V = Samples.Find(TEXT("foeAir"))) bOk &= *V < 0.5f;
		if (const float* V = Samples.Find(TEXT("travel"))) bOk &= *V >= 1.5f;
		if (bOk) ++AirPassed;
		Line += bOk ? TEXT(" | PASS") : TEXT(" | FAIL");
	}
	// a systems scenario passes when every counter it expects fired
	if (S.Name.StartsWith(TEXT("SYS")))
	{
		++SystemsRun;
		if (!Line.Contains(TEXT(":0x"))) ++SystemsPassed;
	}
	// everything else Arin did in this scenario (counters), and the measurements it asked for
	TArray<FString> Acts, Sm;
	for (const TPair<FString, int32>& It : A->GetActionCounts()) Acts.Add(FString::Printf(TEXT("\"%s\": %d"), *It.Key, It.Value));
	if (const ULGProgressSubsystem* P = A->GetWorld()->GetSubsystem<ULGProgressSubsystem>())
		for (const TPair<FString, int32>& It : P->Counts) Acts.Add(FString::Printf(TEXT("\"%s\": %d"), *It.Key, It.Value));
	for (const TPair<FString, int32>& It : C->GetUseCounts()) Acts.Add(FString::Printf(TEXT("\"move %s\": %d"), *It.Key, It.Value));
	for (const TPair<FString, float>& It : Samples) Sm.Add(FString::Printf(TEXT("\"%s\": %.3f"), *It.Key, It.Value));
	if (Samples.Num())
	{
		Line += TEXT(" |");
		for (const TPair<FString, float>& It : Samples) Line += FString::Printf(TEXT(" %s %.2f"), *It.Key, It.Value);
	}
	Report.Add(FString::Printf(TEXT("  {\"name\": \"%s\", \"extra\": %s, \"frames\": %d, \"frameMs\": %s, \"gameMs\": %s, \"drawMs\": %s, \"gpuMs\": %s, \"per\": [%s], \"counters\": {%s}, \"samples\": {%s}, \"combo\": %d}"),
		*S.Name.Replace(TEXT("\""), TEXT("'")), S.bExtra ? TEXT("true") : TEXT("false"), Frames.Num(), *Stats(Frames), *Stats(Game), *Stats(Draw), *Stats(Gpu),
		*FString::Join(Per, TEXT(", ")), *FString::Join(Acts, TEXT(", ")), *FString::Join(Sm, TEXT(", ")), C->GetBestCombo()));
	UE_LOG(LogLastGod, Log, TEXT("LGBot %s"), *Line);
}

void FLGMoveBot::Finish()
{
	if (bShots)
	{
		UE_LOG(LogLastGod, Log, TEXT("LGShots done: %d shots in %s"), ShotCount, *ReportFile);
		return;
	}
	const FString Json = FString::Printf(TEXT("{\n \"airRules\": \"%d/%d\",\n \"build\": \"%s\",\n \"systems\": \"%d/%d\",\n \"performed\": %d,\n \"expected\": %d,\n \"missing\": [%s],\n \"frameMs\": %s,\n \"gameMs\": %s,\n \"drawMs\": %s,\n \"gpuMs\": %s,\n \"report\": [\n%s\n ]\n}\n"),
		AirPassed, AirRun,
#if UE_BUILD_SHIPPING
		TEXT("Shipping"),
#elif WITH_EDITOR
		TEXT("Editor -game"),
#else
		TEXT("Packaged Development"),
#endif
		SystemsPassed, SystemsRun, Performed, Expected, *FString::JoinBy(Missing, TEXT(", "), [](const FString& M) { return FString::Printf(TEXT("\"%s\""), *M); }),
		*Stats(AllFrames), *Stats(AllGame), *Stats(AllDraw), *Stats(AllGpu), *FString::Join(Report, TEXT(",\n")));
#if !UE_BUILD_SHIPPING // store builds carry no test writers (Tools/shipping_strip_gate.py)
	FFileHelper::SaveStringToFile(Json, *ReportFile);
#endif
	UE_LOG(LogLastGod, Log, TEXT("LGBot systems: %d/%d scenarios passed"), SystemsPassed, SystemsRun);
	UE_LOG(LogLastGod, Log, TEXT("LGBot air rules: %d/%d jump-attack checks passed"), AirPassed, AirRun);
	UE_LOG(LogLastGod, Log, TEXT("LGBot hits: %d/%d attack moves connected; no hit: %s"), HitMoves, HitExpected, NoHit.Num() ? *FString::Join(NoHit, TEXT(", ")) : TEXT("none"));
	UE_LOG(LogLastGod, Log, TEXT("LGBot done: %d/%d moves performed; missing: %s; frame %.1f ms mean (p95 %.1f), game %.1f, draw %.1f, GPU %.1f ms; report %s"),
		Performed, Expected, Missing.Num() ? *FString::Join(Missing, TEXT(", ")) : TEXT("none"), Mean(AllFrames), Quantile(AllFrames, 0.95f), Mean(AllGame), Mean(AllDraw), Mean(AllGpu), *ReportFile);
}

bool FLGMoveBot::Tick(float RealDt)
{
	if (!Mode.IsValid() || !Arin()) return true;
	Clock += RealDt;
	if (Clock < (bShots ? 4.f : 1.5f)) return true; // let the level settle (shots: let auto exposure and streaming settle too)
	if (Index < 0 || (StepIndex >= Scenarios[Index].Steps.Num() && SettleLeft <= 0.f))
	{
		if (Index >= 0) Collect(Scenarios[Index]);
		if (++Index >= Scenarios.Num())
		{
			Finish();
			return false;
		}
		Stage(Scenarios[Index]);
		StepIndex = 0;
		StepTime = 0.f;
		bPressed = bReleased = bTriggered = false;
		SettleLeft = Settle;
		Frames.Reset(); Game.Reset(); Draw.Reset(); Gpu.Reset();
		Samples.Reset();
		return true;
	}
	if (SettleLeft > 0.f)
	{
		SettleLeft -= RealDt;
		return true;
	}
	// stat unit's numbers for this frame
	const float FrameMs = RealDt * 1000.f, GameMs = FPlatformTime::ToMilliseconds(GGameThreadTime), DrawMs = FPlatformTime::ToMilliseconds(GRenderThreadTime), GpuMs = FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0));
	Frames.Add(FrameMs); Game.Add(GameMs); Draw.Add(DrawMs); Gpu.Add(GpuMs);
	AllFrames.Add(FrameMs); AllGame.Add(GameMs); AllDraw.Add(DrawMs); AllGpu.Add(GpuMs);
	const FScenario& S = Scenarios[Index];
	// -devProfileGPU: one GPU profile (per-pass ms, to the log) in the middle of the first fight scenario
	static bool bProfiled = false;
	if (!bProfiled && Index == 0 && StepIndex == 4 && FParse::Param(LGLaunch::Line(), TEXT("devProfileGPU")))
	{
		bProfiled = true;
		if (GEngine) GEngine->Exec(Mode->GetWorld(), TEXT("ProfileGPU"));
	}
	// release: -devBotFrames: a frame of each performed move as it strikes, and one 0.15 s on
	if (!FramesDir.IsEmpty())
		if (const LGCore::MoveSpec* Mv = Arin()->GetCombo()->GetCurrentMove())
		{
			const FString Id = UTF8_TO_TCHAR(Mv->Id.c_str());
			const float T = Arin()->GetCombo()->GetMoveTime();
			const FString Key = FString::Printf(TEXT("%02d-%s"), Index, *Id);
			// (-devBotFramesOnly=AK+SF: only those moves, so the capture's hitch does not upset the string before them;
			// FParse::Value stops at a comma)
			FString OnlyIds;
			const bool bWanted = !FParse::Value(LGLaunch::Line(), TEXT("devBotFramesOnly="), OnlyIds) || FString(TEXT("+")).Append(OnlyIds).Append(TEXT("+")).Contains(FString::Printf(TEXT("+%s+"), *Id));
			if (!bWanted) FrameStage = 2;
			else if (FrameMove != Key && T >= Mv->Startup) { FrameMove = Key; FrameStage = 0; }
			if (FrameMove == Key && FrameStage < 2 && T >= Mv->Startup + 0.15f * FrameStage)
			{
				FScreenshotRequest::RequestScreenshot(FPaths::Combine(FramesDir, FString::Printf(TEXT("%s-%c.png"), *Key, TEXT('a') + FrameStage)), false, false);
				++FrameStage;
			}
		}
	if (StepIndex < S.Steps.Num() && RunStep(S.Steps[StepIndex], RealDt))
	{
		++StepIndex;
		StepTime = 0.f;
		bPressed = bReleased = bTriggered = false;
		OpFrame = 0;
		if (ALGCharacter* Ar = Arin()) StepStartGameTime = Ar->GetWorld()->GetTimeSeconds();
	}
	return true;
}

// ---------------------------------------------------------------- blade spec v2, section 13
namespace
{
	// a vertical FOV (the spec's) as UE's horizontal one at 16:9
	float HFov(float V) { return FMath::RadiansToDegrees(2.f * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(V) * 0.5f) * 16.f / 9.f)); }
	FString V3(const FVector& V) { return FString::Printf(TEXT("[%.2f, %.2f, %.2f]"), V.X, V.Y, V.Z); }
}

void FLGMoveBot::BuildBladesV2()
{
	auto Tap = [](const TCHAR* A, float Hold, float After) { return FStep{ EOp::Tap, A, Hold, After }; };
	auto J = [&](float After) { return Tap(TEXT("IA_Light"), 0.05f, After); };
	auto K = [&](float After) { return Tap(TEXT("IA_Heavy"), 0.05f, After); };
	auto Wait = [](float After) { return FStep{ EOp::Wait, NAME_None, 0.f, After }; };
	auto Cam = [](float Yaw, float Pitch) { return FStep{ EOp::Camera, NAME_None, Yaw, Pitch }; };
	// (the heavier moves 0.05 s earlier: they froze 0.05 s after their stated time, H1 at 0.50 for 0.45, BL 0.45
	// for 0.40, TP 0.35 for 0.30; the lashes' lag came and went between runs, so they keep theirs)
	auto At = [](const TCHAR* Move, float Time)
	{
		// (and the Cyclone: at 0.45 + its wait for a brand in view it froze at 0.483, before spec v2 13's 0.50)
		const bool bLash = FCString::Strcmp(Move, TEXT("L1")) == 0 || FCString::Strcmp(Move, TEXT("L3")) == 0 || (LGUE3::R10On() && FCString::Strcmp(Move, TEXT("CY")) == 0);
		return FStep{ EOp::UntilMove, Move, LGUE3::R9On() && !bLash ? FMath::Max(0.f, Time - 0.05f) : Time, 0.f };
	};
	auto Add = [this](const TCHAR* Name, FStage Stage, TArray<FStep> Steps) { Scenarios.Add(FScenario{ Name, {}, Stage, MoveTemp(Steps), true }); };
	// the camera specs by name, and a shot: the camera, then the frame (Hold keeps the clock stopped for the next)
	auto Spec = [this](const TCHAR* Name, FCamSpec C) { CamSpecs.Add(FName(Name), C); };
	auto Shot = [](const TCHAR* CamName, const TCHAR* ShotName, bool bHold, bool bImage = true)
	{
		return TArray<FStep>{ FStep{ EOp::CamV2, CamName, 0.f, 0.f }, FStep{ EOp::ShotV2, ShotName, bImage ? 1.f : 0.f, bHold ? 1.f : 0.f } };
	};
	auto Dgc = [&](float Shoulder, bool bCombat) { FCamSpec C; C.Kind = ECamKind::DGC; C.Shoulder = Shoulder; C.bCombat = bCombat; return C; };
	auto Orbit = [&](float Yaw, float Dist, float Pitch, ELook Look, float UpH = 0.55f) { FCamSpec C; C.Kind = ECamKind::Orbit; C.Yaw = Yaw; C.Dist = Dist; C.Pitch = Pitch; C.Look = Look; C.LookUpH = UpH; return C; };
	auto Close = [&](ELook Look, float Dist) { FCamSpec C; C.Kind = ECamKind::Close; C.Look = Look; C.Dist = Dist; return C; };
	auto Side = [&](float Reach, float Dist, float Pitch = -8.f) { FCamSpec C; C.Kind = ECamKind::Orbit; C.Yaw = 90.f; C.Dist = Dist; C.Pitch = Pitch; C.Look = ELook::MoveSide; C.Reach = Reach; return C; };
	Spec(TEXT("dgc-x56"), Dgc(56.f, false));
	Spec(TEXT("dgc-x72"), Dgc(72.f, false));
	Spec(TEXT("dgc-c56"), Dgc(56.f, true));
	Spec(TEXT("dgc-c72"), Dgc(72.f, true));
	Spec(TEXT("front"), Orbit(180.f, 3.f, -5.f, ELook::Pelvis));
	Spec(TEXT("side-R"), Orbit(90.f, 3.f, -5.f, ELook::Pelvis));
	Spec(TEXT("side-L"), Orbit(-90.f, 3.f, -5.f, ELook::Pelvis));
	Spec(TEXT("brand-1.2"), Close(ELook::BrandR, 1.2f));
	Spec(TEXT("brand-1.5"), Close(ELook::BrandR, 1.5f));
	Spec(TEXT("brand-2.5"), Close(ELook::BrandR, 2.5f));
	Spec(TEXT("fist-R"), Orbit(135.f, 0.8f, -10.f, ELook::GripR));
	Spec(TEXT("fist-L"), Orbit(-135.f, 0.8f, -10.f, ELook::GripL));
	Spec(TEXT("hand-R-side"), Orbit(90.f, 0.8f, 0.f, ELook::GripR));
	Spec(TEXT("hand-L-side"), Orbit(-90.f, 0.8f, 0.f, ELook::GripL));
	Spec(TEXT("forearm-1.2"), Close(ELook::ForearmR, 1.2f));
	Spec(TEXT("guard-front"), Orbit(180.f, 3.f, -5.f, ELook::Pelvis, 0.7f));
	Spec(TEXT("guard-side"), Orbit(90.f, 3.f, -5.f, ELook::Pelvis, 0.7f));
	Spec(TEXT("guard-close"), Orbit(160.f, 1.5f, 0.f, ELook::GripMid));
	Spec(TEXT("chain-1.2"), Close(ELook::ChainBehindR, 1.2f));
	Spec(TEXT("hit-10m"), Orbit(90.f, 10.f, -5.f, ELook::Contact));
	Spec(TEXT("hit-close"), Orbit(120.f, 2.5f, 0.f, ELook::Contact));
	Spec(TEXT("side-L1"), Side(7.f, 5.f));
	Spec(TEXT("side-H1"), Side(5.5f, 5.f));
	Spec(TEXT("side-BL"), Side(8.5f, 5.3f));
	Spec(TEXT("side-TP"), Side(12.f, 7.4f));
	Spec(TEXT("side-CY"), Side(6.5f, 8.f, -20.f));
	Spec(TEXT("cy-above"), Close(ELook::CYAbove, 2.5f));
	// the spot: open flat snow in Chapter I, away from the forge fire (no other foe within 10 m)
	auto Spot = [](float Dist, bool bFoe) { FStage S{ Dist }; S.bFoe = bFoe; S.X = 0.0; S.Z = -14.0; S.Yaw = PI; return S; };
	auto Cat = [](std::initializer_list<TArray<FStep>> Parts) { TArray<FStep> Out; for (const TArray<FStep>& P : Parts) Out.Append(P); return Out; };
	auto GameShots = [&](const TCHAR* Name, bool bCombat, bool bHoldAfter)
	{
		return Cat({ Shot(bCombat ? TEXT("dgc-c56") : TEXT("dgc-x56"), *FString::Printf(TEXT("%s-s56"), Name), true), Shot(bCombat ? TEXT("dgc-c72") : TEXT("dgc-x72"), *FString::Printf(TEXT("%s-s72"), Name), bHoldAfter) });
	};
	// 13.2 carried and guard
	Add(TEXT("v2-carried"), Spot(9.f, false), Cat({ { Cam(0.f, -10.f), Wait(5.0f) }, GameShots(TEXT("carried-game"), false, true),
		Shot(TEXT("front"), TEXT("carried-front"), true), Shot(TEXT("side-R"), TEXT("carried-side-R"), true), Shot(TEXT("side-L"), TEXT("carried-side-L"), true),
		Shot(TEXT("brand-1.2"), TEXT("carried-close-R"), true), Shot(TEXT("fist-R"), TEXT("close-fist-R"), true), Shot(TEXT("fist-L"), TEXT("close-fist-L"), true),
		Shot(TEXT("hand-R-side"), TEXT("close-hand-R-side"), true), Shot(TEXT("hand-L-side"), TEXT("close-hand-L-side"), true), Shot(TEXT("forearm-1.2"), TEXT("chain-close"), false) }));
	Add(TEXT("v2-walk"), Spot(9.f, false), Cat({ { Cam(0.f, -10.f), Wait(0.8f), FStep{ EOp::Down, TEXT("IA_Walk"), 0.f, 0.f }, FStep{ EOp::Move, TEXT("fwd"), 0.f, -1.f }, Wait(1.0f) },
		GameShots(TEXT("walk-game"), false, false), { FStep{ EOp::Move, TEXT("stop"), 0.f, 0.f }, FStep{ EOp::Up, TEXT("IA_Walk"), 0.f, 0.3f } } }));
	Add(TEXT("v2-guard"), Spot(5.f, true), Cat({ { Cam(0.f, -10.f), Wait(0.8f), FStep{ EOp::Down, TEXT("IA_Guard"), 0.f, 0.6f } }, GameShots(TEXT("guard-game"), true, true),
		Shot(TEXT("guard-front"), TEXT("guard-front"), true), Shot(TEXT("guard-side"), TEXT("guard-side"), true), Shot(TEXT("guard-close"), TEXT("guard-close"), false),
		{ FStep{ EOp::Up, TEXT("IA_Guard"), 0.f, 0.4f } } }));
	// 13.3 thrown, chain and hits
	Add(TEXT("v2-flight"), Spot(9.f, false), Cat({ { Cam(0.f, -10.f), Wait(0.8f), J(0.f), At(TEXT("L1"), 0.28f) },
		Shot(TEXT("brand-1.5"), TEXT("flight-close"), true), Shot(TEXT("chain-1.2"), TEXT("flight-chain-close"), false), { Wait(0.8f) } }));
	Add(TEXT("v2-BL-flight"), Spot(8.f, true), Cat({ { Cam(0.f, -10.f), Wait(0.8f), K(0.4f), J(0.f), At(TEXT("BL"), 0.168f) }, GameShots(TEXT("flight-gameplay-0.6"), true, false),
		{ At(TEXT("BL"), 0.203f) }, GameShots(TEXT("flight-gameplay-0.95"), true, false), { Wait(1.f) } }));
	{
		auto UntilHit = [](float T) { return FStep{ EOp::UntilHit, NAME_None, T, 0.f }; };
		Add(TEXT("v2-hits"), Spot(6.f, true), Cat({ { Cam(0.f, -10.f), Wait(0.8f), J(0.f), UntilHit(0.05f) }, Shot(TEXT("hit-10m"), TEXT("hit-10m-a"), true), Shot(TEXT("hit-close"), TEXT("hit-close"), false),
			{ UntilHit(0.15f) }, Shot(TEXT("hit-10m"), TEXT("hit-10m-b"), false), { UntilHit(0.30f) }, Shot(TEXT("hit-10m"), TEXT("hit-10m-c"), false), { UntilHit(0.50f) }, Shot(TEXT("hit-10m"), TEXT("hit-10m-d"), false), { Wait(0.8f) } }));
	}
	// 13.4 moves
	Add(TEXT("v2-L1"), Spot(6.f, true), Cat({ { Cam(0.f, -10.f), Wait(0.8f), J(0.f), At(TEXT("L1"), 0.28f) }, GameShots(TEXT("L1-game"), true, true), Shot(TEXT("side-L1"), TEXT("L1-side"), false), { Wait(0.8f) } }));
	Add(TEXT("v2-L3"), Spot(6.f, true), Cat({ { Cam(0.f, -10.f), Wait(0.8f), J(0.23f), J(0.23f), J(0.f), At(TEXT("L3"), 0.30f) }, GameShots(TEXT("L3-game"), true, true), Shot(TEXT("side-L1"), TEXT("L3-side"), false), { Wait(0.8f) } }));
	Add(TEXT("v2-H1"), Spot(5.5f, true), Cat({ { Cam(0.f, -10.f), Wait(0.8f), K(0.f), At(TEXT("H1"), 0.30f) }, Shot(TEXT("side-H1"), TEXT("H1-side-b"), false),
		{ At(TEXT("H1"), 0.45f) }, GameShots(TEXT("H1-game"), true, true), Shot(TEXT("side-H1"), TEXT("H1-side"), true), Shot(TEXT("brand-2.5"), TEXT("H1-close"), false), { Wait(0.8f) } }));
	Add(TEXT("v2-BL"), Spot(8.f, true), Cat({ { Cam(0.f, -10.f), Wait(0.8f), K(0.4f), J(0.f), At(TEXT("BL"), 0.40f) }, GameShots(TEXT("BL-game"), true, true), Shot(TEXT("side-BL"), TEXT("BL-side"), true), Shot(TEXT("brand-2.5"), TEXT("BL-close"), false), { Wait(1.f) } }));
	Add(TEXT("v2-TP"), Spot(10.f, true), Cat({ { Cam(0.f, -10.f), Wait(0.8f), Tap(TEXT("IA_Pull"), 0.05f, 0.f), At(TEXT("TP"), 0.30f) }, GameShots(TEXT("TP-game"), true, true), Shot(TEXT("side-TP"), TEXT("TP-side"), true), Shot(TEXT("brand-2.5"), TEXT("TP-close"), false), { Wait(1.2f) } }));
	{
		FStage Cy = Spot(5.f, true);
		Cy.FoeAngle = 45.f;
		Add(TEXT("v2-CY"), Cy, Cat({ { Cam(0.f, -10.f), Wait(0.8f), FStep{ EOp::Down, TEXT("IA_Light"), 0.f, 0.f }, At(TEXT("CY"), 0.5f), FStep{ EOp::UntilBrandView, NAME_None, 0.f, 0.f } },
			GameShots(TEXT("CY-game"), true, true), Shot(TEXT("side-CY"), TEXT("CY-side"), true), Shot(TEXT("cy-above"), TEXT("CY-close"), false), { FStep{ EOp::Up, TEXT("IA_Light"), 0.f, 1.0f } } }));
	}
	// sweeps: masks and json only, 10 a second through each flight window, from the game camera at both offsets
	struct FSweep { const TCHAR* Id; float Dist; float From, To; TArray<FStep> Press; float Angle; bool bHold; };
	const FSweep Sweeps[] = {
		{ TEXT("L1"), 6.f, 0.05f, 0.5f, { J(0.f) }, 0.f, false },
		{ TEXT("H1"), 5.5f, 0.12f, 0.84f, { K(0.f) }, 0.f, false },
		{ TEXT("BL"), 8.f, 0.10f, 0.70f, { K(0.4f), J(0.f) }, 0.f, false },
		{ TEXT("TP"), 10.f, 0.06f, 0.60f, { Tap(TEXT("IA_Pull"), 0.05f, 0.f) }, 0.f, false },
		{ TEXT("CY"), 5.f, 0.15f, 1.65f, { FStep{ EOp::Down, TEXT("IA_Light"), 0.f, 0.f } }, 45.f, true } };
	for (const FSweep& Sw : Sweeps)
	{
		FStage St = Spot(Sw.Dist, true);
		St.FoeAngle = Sw.Angle;
		TArray<FStep> S = { Cam(0.f, -10.f), Wait(0.8f) };
		S.Append(Sw.Press);
		int32 N = 0;
		for (float T = Sw.From; T <= Sw.To + 1e-3f; T += 0.1f, ++N)
		{
			S.Add(At(Sw.Id, T));
			S.Append(Shot(TEXT("dgc-c56"), *FString::Printf(TEXT("%s-sweep-%02d-s56"), Sw.Id, N), true, false));
			S.Append(Shot(TEXT("dgc-c72"), *FString::Printf(TEXT("%s-sweep-%02d-s72"), Sw.Id, N), false, false));
		}
		if (Sw.bHold) S.Add(FStep{ EOp::Up, TEXT("IA_Light"), 0.f, 0.8f });
		S.Add(Wait(1.f));
		Add(*FString::Printf(TEXT("v2-sweep-%s"), Sw.Id), St, S);
	}
}

void FLGMoveBot::PlaceCamV2(const FCamSpec& C)
{
	ALGCharacter* A = Arin();
	APlayerController* PC = A ? Cast<APlayerController>(A->GetController()) : nullptr;
	const ULGTetherComponent* T = A ? A->GetTethers() : nullptr;
	if (!A || !PC || !T) return;
	FVector O, F, R;
	if (!T->HeroFrame(O, F, R)) return;
	const float H = T->HeroHeight();
	const FVector U = FVector::UpVector;
	FVector Look = O + U * (0.55f * H);
	float FovV = 50.f;
	if (C.Kind == ECamKind::DGC)
	{
		// the game camera (spec v2 2): pivot 1.42 m, back 2.75 m exploring / 2.35 m in a fight along a 0.06 rad rise, out to
		// the right by the shoulder offset, looking 3.2 m ahead and 0.12 m under the pivot; vertical FOV 52 / 50
		const float Dist = C.bCombat ? 235.f : 275.f;
		const FVector Pivot = FVector(A->GetActorLocation().X, A->GetActorLocation().Y, O.Z + 142.f) + R * C.Shoulder;
		CamPos = Pivot - F * FMath::Cos(0.06f) * Dist + U * FMath::Sin(0.06f) * Dist;
		CamRot = ((Pivot + F * 320.f - U * 12.f) - CamPos).Rotation();
		FovV = C.bCombat ? 50.f : 52.f;
		// (in the Ember Cyclone the play lens stands out of the spin circle, ULGCameraRig: so does this one)
		if (LGUE3::R11On() && T->IsSpinning())
		{
			const float P = FMath::DegreesToRadians(LGUE3::SpinLensPitch);
			CamPos = Pivot - F * FMath::Cos(P) * LGUE3::SpinLensArm + U * FMath::Sin(P) * LGUE3::SpinLensArm;
			CamRot = FRotator(-LGUE3::SpinLensPitch, F.Rotation().Yaw, 0.f);
		}
	}
	else
	{
		const FVector GR = T->GripCentre(0), GL = T->GripCentre(1);
		FVector Dir = FVector::ForwardVector;
		bool bDirSet = false;
		switch (C.Look)
		{
		case ELook::Pelvis: Look = O + U * (C.LookUpH * H); break;
		case ELook::GripR: Look = GR; break;
		case ELook::GripL: Look = GL; break;
		case ELook::GripMid: Look = (GR + GL) * 0.5f; break;
		case ELook::Contact: Look = T->LastHitPoint(); break;
		case ELook::MoveSide: Look = O + F * (C.Reach * 50.f) + U * 120.f; break;
		case ELook::BrandR:
		{
			// square to its flat, from the side away from Arin
			Look = T->BrandCentre(0);
			FVector N = T->BrandFlatNormal(0);
			if (FVector::DotProduct(N, Look - (O + U * 100.f)) < 0.f) N = -N;
			Dir = -N;
			bDirSet = true;
			break;
		}
		case ELook::ChainBehindR:
		{
			TArray<FVector> P;
			T->ChainPoints(0, P);
			Look = T->BrandCentre(0);
			FVector Along = F;
			if (P.Num() >= 2)
			{
				float Left = 40.f;
				for (int32 I = P.Num() - 1; I > 0; --I)
				{
					const float Seg = static_cast<float>(FVector::Dist(P[I], P[I - 1]));
					if (Seg >= Left) { Look = FMath::Lerp(P[I], P[I - 1], Left / FMath::Max(Seg, 1e-3f)); Along = (P[I] - P[I - 1]).GetSafeNormal(); break; }
					Left -= Seg;
				}
			}
			FVector N = FVector::CrossProduct(Along, U).GetSafeNormal();
			if (N.IsNearlyZero()) N = R;
			if (FVector::DotProduct(N, Look - O) < 0.f) N = -N;
			Dir = -N;
			bDirSet = true;
			break;
		}
		case ELook::ForearmR:
		{
			const USkeletalMeshComponent* M = A->GetMesh();
			const FVector W = M->GetBoneLocation(TEXT("hand_r")), E = M->GetBoneLocation(TEXT("lowerarm_r"));
			Look = (W + E) * 0.5f;
			FVector N = FVector::CrossProduct((W - E).GetSafeNormal(), U).GetSafeNormal();
			if (FVector::DotProduct(N, R) < 0.f) N = -N;
			Dir = -N;
			bDirSet = true;
			break;
		}
		case ELook::CYAbove:
			Look = T->BrandCentre(0);
			Dir = -U + F * 0.01f;
			bDirSet = true;
			break;
		}
		if (!bDirSet) Dir = FRotator(C.Pitch, A->GetActorRotation().Yaw - C.Yaw, 0.f).Vector();
		CamPos = Look - Dir.GetSafeNormal() * C.Dist * 100.f;
		CamRot = (Look - CamPos).Rotation();
	}
	CamFovV = FovV;
	ACameraActor* Cam = CloseCamera.Get();
	if (!Cam)
	{
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Cam = A->GetWorld()->SpawnActor<ACameraActor>(CamPos, CamRot, P);
		CloseCamera = Cam;
	}
	if (!Cam) return;
	UCameraComponent* CC = Cam->GetCameraComponent();
	CC->bConstrainAspectRatio = false;
	CC->SetFieldOfView(HFov(FovV));
	// (no motion blur in a shot; spec v2 2)
	CC->PostProcessSettings.bOverride_MotionBlurAmount = true;
	CC->PostProcessSettings.MotionBlurAmount = 0.f;
	CC->PostProcessBlendWeight = 1.f;
	// (a new view is a camera cut: the temporal upscaler's history otherwise blends the last view into the shot for many
	// frames under a stopped clock, and the png drew Arin a few pixels off the mask)
	const bool bMoved = !Cam->GetActorLocation().Equals(CamPos, 0.5f) || !Cam->GetActorRotation().Equals(CamRot, 0.05f) || PC->GetViewTarget() != Cam;
	Cam->SetActorLocationAndRotation(CamPos, CamRot);
	if (PC->GetViewTarget() != Cam) PC->SetViewTarget(Cam);
	if (bMoved && PC->PlayerCameraManager) PC->PlayerCameraManager->SetGameCameraCutThisFrame();
}

void FLGMoveBot::SetMaskView(bool bOn)
{
	ALGCharacter* A = Arin();
	if (!A) return;
	if (ULGTetherComponent* T = A->GetTethers()) T->SetMaskMode(bOn);
	IConsoleVariable* AA = IConsoleManager::Get().FindConsoleVariable(TEXT("r.AntiAliasingMethod"));
	IConsoleVariable* CD = IConsoleManager::Get().FindConsoleVariable(TEXT("r.CustomDepth"));
	if (bOn)
	{
		if (CD) CD->Set(3, ECVF_SetByCode);
		if (AA) { SavedAA = AA->GetInt(); AA->Set(0, ECVF_SetByCode); }
		APostProcessVolume* V = MaskVolume.Get();
		if (!V)
		{
			V = A->GetWorld()->SpawnActor<APostProcessVolume>();
			if (V)
			{
				V->bUnbound = true;
				V->Priority = 1e6f;
				V->BlendWeight = 1.f;
				if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_LGMaskPP.M_LGMaskPP")))
					V->Settings.WeightedBlendables.Array.Add(FWeightedBlendable(1.f, M));
				MaskVolume = V;
			}
		}
		if (V) V->bEnabled = true;
	}
	else
	{
		if (AA && SavedAA >= 0) AA->Set(SavedAA, ECVF_SetByCode);
		if (APostProcessVolume* V = MaskVolume.Get()) V->bEnabled = false;
	}
}

void FLGMoveBot::WriteShotJson(const FString& File, const FString& Shot)
{
	ALGCharacter* A = Arin();
	const ULGTetherComponent* T = A ? A->GetTethers() : nullptr;
	if (!A || !T) return;
	FVector O, F, R;
	T->HeroFrame(O, F, R);
	const USkeletalMeshComponent* M = A->GetMesh();
	auto Bone = [&](const TCHAR* B) { return M && M->GetBoneIndex(B) != INDEX_NONE ? V3(M->GetBoneLocation(B)) : FString(TEXT("null")); };
	FString Brands;
	for (int32 H = 0; H < 2; ++H)
	{
		TArray<FVector> P;
		T->ChainPoints(H, P);
		const FTransform X = T->BrandTransform(H);
		Brands += FString::Printf(TEXT("%s{\"hand\": \"%s\", \"out\": %s, \"pos\": %s, \"quat\": [%.5f, %.5f, %.5f, %.5f], \"scale\": %.3f, \"centre\": %s, \"tip\": %s, \"flat\": %s, \"grip\": %s, \"chain\": [%s]}"),
			H ? TEXT(", ") : TEXT(""), H ? TEXT("L") : TEXT("R"), T->IsOut(H) ? TEXT("true") : TEXT("false"), *V3(X.GetLocation()), X.GetRotation().X, X.GetRotation().Y, X.GetRotation().Z, X.GetRotation().W,
			X.GetScale3D().X, *V3(T->BrandCentre(H)), *V3(T->BrandTip(H)), *V3(T->BrandFlatNormal(H)), *V3(T->GripCentre(H)),
			*FString::JoinBy(P, TEXT(", "), [](const FVector& V) { return V3(V); }));
	}
	const ULGComboComponent* Cb = A->GetCombo();
	const double Now = A->GetWorld()->GetTimeSeconds();
	const FString Json = FString::Printf(TEXT("{\"shot\": \"%s\", \"engine\": \"unreal\", \"r8\": %d, \"spot\": \"Chapter I ascent (JS 0, -14), facing JS yaw pi\", \"move\": \"%s\", \"moveTime\": %.4f, \"camera\": {\"name\": \"%s\", \"pos\": %s, \"rot\": [%.3f, %.3f, %.3f], \"fovV\": %.2f, \"fovH\": %.2f},")
		TEXT(" \"hero\": {\"root\": %s, \"origin\": %s, \"fwd\": %s, \"right\": %s, \"H\": %.2f, \"guard\": %s, \"hand_r\": %s, \"hand_l\": %s, \"lowerarm_r\": %s, \"lowerarm_l\": %s, \"upperarm_r\": %s, \"upperarm_l\": %s, \"pelvis\": %s},")
		TEXT(" \"brands\": [%s], \"sparks\": %d, \"streakSparks\": %d, \"sinceHit\": %.4f, \"hitPoint\": %s, \"units\": \"cm\"}\n"),
		*Shot, LGUE3::R8On() ? 1 : 0, Cb ? *Cb->GetCurrentMoveId().ToString() : TEXT(""), Cb && Cb->GetCurrentMove() ? Cb->GetMoveTime() : -1.0,
		*CurrentCam, *V3(CamPos), CamRot.Pitch, CamRot.Yaw, CamRot.Roll, CamFovV, HFov(CamFovV),
		*V3(A->GetActorLocation()), *V3(O), *V3(F), *V3(R), T->HeroHeight(), T->IsGuardPose() ? TEXT("true") : TEXT("false"),
		*Bone(TEXT("hand_r")), *Bone(TEXT("hand_l")), *Bone(TEXT("lowerarm_r")), *Bone(TEXT("lowerarm_l")), *Bone(TEXT("upperarm_r")), *Bone(TEXT("upperarm_l")), *Bone(TEXT("pelvis")),
		*Brands, T->LiveSparks(), T->LiveStreakSparks(), T->LastHitTime() > -50.0 ? Now - T->LastHitTime() : -1.0, *V3(T->LastHitPoint()));
#if !UE_BUILD_SHIPPING // store builds carry no test writers (Tools/shipping_strip_gate.py)
	FFileHelper::SaveStringToFile(Json, *File);
#endif
}
