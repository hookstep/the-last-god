// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGQABot.h"

#include "LastGod.h"
#include "LGCharacter.h"
#include "LGComboComponent.h"
#include "LGHealthComponent.h"
#include "LGChapter.h"
#include "LGEnemy.h"
#include "LGHitStopSubsystem.h"
#include "Misc/CommandLine.h"
#include "LGGameMode.h"
#include "LGPlayBounds.h"
#include "LGTypes.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/UObjectIterator.h"
#include "UnrealClient.h"
#include "Camera/CameraActor.h"
#include "RHIStats.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshResources.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Components/StaticMeshComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/SceneCapture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Kismet/KismetRenderingLibrary.h"

namespace
{
	double Ch2Path(double Z) { if (Z < -300.0) Z = -300.0; return 15.0 * FMath::Sin(Z / 38.0) + 4.0 * FMath::Sin(Z / 13.0); }
	double Ch3Path(double Z) { return 12.0 * FMath::Sin(Z / 55.0) + 3.0 * FMath::Sin(Z / 17.0); }
	FVector2D QAToJs(const FVector& W) { return FVector2D(W.Y / 100.0, -W.X / 100.0); }
	constexpr float RunSeconds = 7.f, Dilation = 2.f, DeathDilation = 1.f; // (deaths: real time = game time, so the staging lands where it says)
}

FLGQABot::FLGQABot(ALGGameMode* InMode, const FString& InDir, const FString& InWhat) : Mode(InMode), Dir(InDir), What(InWhat.ToLower())
{
	IFileManager::Get().MakeDirectory(*Dir, true);
	const FString Map = InMode->GetWorld()->GetMapName();
	if (What == TEXT("bounds"))
	{
		if (Map.Contains(TEXT("Chapter2")))
		{
			for (double Z : { 16.0, -30.0, -70.0, -120.0, -170.0, -230.0, -280.0 }) Anchors.Add(FVector2D(Ch2Path(Z), Z));
			for (const FVector2D& P : { FVector2D(0.0, -340.0), FVector2D(-30.0, -390.0), FVector2D(30.0, -420.0), FVector2D(0.0, -450.0) }) Anchors.Add(P);
		}
		else if (Map.Contains(TEXT("Chapter3")))
		{
			for (double Z : { 16.0, -40.0, -100.0, -170.0, -230.0, -290.0 }) Anchors.Add(FVector2D(Ch3Path(Z), Z));
			for (const FVector2D& P : { FVector2D(0.0, -335.0), FVector2D(-15.0, -350.0) }) Anchors.Add(P);
		}
		else
			for (double Z : { 36.0, 24.0, 10.0, -2.0, -16.0, -30.0 }) Anchors.Add(FVector2D(0.0, Z));
		UGameplayStatics::SetGlobalTimeDilation(InMode, Dilation);
	}
	else if (What == TEXT("deaths"))
	{
		// (FoeId % 3 picks the raider body: three raiders in a row are the three bodies)
		const TPair<ELGFoeKind, const TCHAR*> Kinds[] = {
			{ ELGFoeKind::Raider, TEXT("Raider") }, { ELGFoeKind::Raider, TEXT("Raider") }, { ELGFoeKind::Raider, TEXT("Raider") },
			{ ELGFoeKind::Hunter, TEXT("Hunter") }, { ELGFoeKind::Shieldbearer, TEXT("Shieldbearer") }, { ELGFoeKind::Warden, TEXT("Warden") },
			{ ELGFoeKind::Drowned, TEXT("Drowned") }, { ELGFoeKind::Thornling, TEXT("Thornling") },
			{ ELGFoeKind::Veyr, TEXT("Veyr") }, { ELGFoeKind::Mardun, TEXT("Mardun") }, { ELGFoeKind::Thornwarden, TEXT("Thornwarden") } };
		const TPair<ELGStagger, const TCHAR*> Blows[] = { { ELGStagger::Stagger, TEXT("blow") }, { ELGStagger::Launch, TEXT("launch") }, { ELGStagger::Knockdown, TEXT("knockdown") } };
		for (const auto& B : Blows)
			for (const auto& K : Kinds)
				Cases.Add({ static_cast<int32>(K.Key), static_cast<int32>(B.Key), FString::Printf(TEXT("%s-%s"), K.Value, B.Value) });
		// the kills a player makes that a standing foe never shows.
		// The chapter bot's corpse watch caught raiders killed while knocked down springing upright at +0.3 s; these
		// stage each way a body can be when the killing blow lands (blade-spec work)
		struct FScen { ESetup Setup; ELGStagger Stagger; float Side; const TCHAR* Name; bool bBosses; };
		const FScen Scens[] = {
			{ ESetup::None, ELGStagger::Flinch, -1.f, TEXT("lash-left"), true },          // a standing kill by a lash from the side
			{ ESetup::None, ELGStagger::Flinch, 1.f, TEXT("lash-right"), true },
			{ ESetup::Down, ELGStagger::Flinch, -1.f, TEXT("down-lash"), false },        // a chain lash on a downed foe (the repro)
			{ ESetup::Down, ELGStagger::Heavy, 0.f, TEXT("down-heavy"), false },          // a heavy / stomp on the ground
			{ ESetup::Down, ELGStagger::Launch, 0.f, TEXT("down-launcher"), false },      // a launcher on a downed foe
			{ ESetup::Getup, ELGStagger::Flinch, 1.f, TEXT("getup-lash"), false },        // struck partway up
			{ ESetup::Air, ELGStagger::Stagger, 0.f, TEXT("air"), false },                // an air string's last hit
			{ ESetup::HeldThrow, ELGStagger::Heavy, 0.f, TEXT("held-throw"), false },     // Hearthbreak: killed in the grab, thrown
			{ ESetup::HeldDrop, ELGStagger::Heavy, 0.f, TEXT("held-slam"), false },       // Rough-Up / Chainfall: dropped
			{ ESetup::HitStop, ELGStagger::Stagger, 0.45f, TEXT("hitstop"), true },       // the killing blow inside a hit-stop
			{ ESetup::Cutscene, ELGStagger::Stagger, 0.f, TEXT("cutscene"), true },       // a scene starts as it falls
			{ ESetup::DownHitStop, ELGStagger::Flinch, -1.f, TEXT("down-hitstop"), false } };
		for (const FScen& Sc : Scens)
			for (const auto& K : Kinds)
			{
				const bool bBoss = K.Key == ELGFoeKind::Veyr || K.Key == ELGFoeKind::Mardun || K.Key == ELGFoeKind::Thornwarden;
				if (bBoss && !Sc.bBosses) continue;
				Cases.Add({ static_cast<int32>(K.Key), static_cast<int32>(Sc.Stagger), FString::Printf(TEXT("%s-%s"), K.Value, Sc.Name), Sc.Setup, Sc.Side });
			}
		// (a Shieldbearer and a Drowned killed by the Brand Lance while still reeling from its first contact sprang
		// from 0.23 / 0.76 m to 1.5 m): every small kind killed at six points of a get-up, while reeling from a blow
		// 0.08 s before, and hooked and hauled off the ground; then each Tethers move (through the real hit path) on a
		// standing, reeling, early and late getting-up and downed foe
		const TPair<ELGFoeKind, const TCHAR*> Small[] = {
			{ ELGFoeKind::Raider, TEXT("Raider") }, { ELGFoeKind::Raider, TEXT("Raider") }, { ELGFoeKind::Raider, TEXT("Raider") },
			{ ELGFoeKind::Hunter, TEXT("Hunter") }, { ELGFoeKind::Shieldbearer, TEXT("Shieldbearer") }, { ELGFoeKind::Warden, TEXT("Warden") },
			{ ELGFoeKind::Drowned, TEXT("Drowned") }, { ELGFoeKind::Thornling, TEXT("Thornling") } };
		for (const float P : { 0.1f, 0.4f, 0.7f, 1.0f, 1.15f, 1.25f })
			for (const auto& K : Small)
			{
				FCase C{ static_cast<int32>(K.Key), static_cast<int32>(ELGStagger::Stagger), FString::Printf(TEXT("%s-getup%.2f"), K.Value, P), ESetup::GetupAt, 0.f, P };
				C.KillAt = 0.6f + P;
				Cases.Add(C);
			}
		for (const auto& K : Small)
		{
			Cases.Add({ static_cast<int32>(K.Key), static_cast<int32>(ELGStagger::Flinch), FString::Printf(TEXT("%s-reel-flinch"), K.Value), ESetup::Reel, -1.f });
			Cases.Add({ static_cast<int32>(K.Key), static_cast<int32>(ELGStagger::Stagger), FString::Printf(TEXT("%s-reel-stagger"), K.Value), ESetup::Reel, 0.f });
			Cases.Add({ static_cast<int32>(K.Key), static_cast<int32>(ELGStagger::Stagger), FString::Printf(TEXT("%s-down-haul"), K.Value), ESetup::DownHaul, 0.f });
		}
		const TPair<ELGFoeKind, const TCHAR*> MoveKinds[] = { { ELGFoeKind::Raider, TEXT("Raider") }, { ELGFoeKind::Hunter, TEXT("Hunter") }, { ELGFoeKind::Shieldbearer, TEXT("Shieldbearer") },
			{ ELGFoeKind::Warden, TEXT("Warden") }, { ELGFoeKind::Drowned, TEXT("Drowned") }, { ELGFoeKind::Thornling, TEXT("Thornling") } };
		struct FMoveState { ESetup Setup; float P; const TCHAR* Name; };
		const FMoveState States[] = { { ESetup::None, 0.f, TEXT("stand") }, { ESetup::Reel, 0.f, TEXT("reel") }, { ESetup::GetupAt, 0.3f, TEXT("getup-early") },
			{ ESetup::GetupAt, 1.2f, TEXT("getup-late") }, { ESetup::Down, 0.f, TEXT("down") } };
		for (const TCHAR* Mv : { TEXT("L1"), TEXT("L3"), TEXT("L4"), TEXT("L5"), TEXT("H1"), TEXT("BL"), TEXT("CY"), TEXT("TP") })
			for (const FMoveState& St : States)
				for (const auto& K : MoveKinds)
				{
					FCase C{ static_cast<int32>(K.Key), static_cast<int32>(ELGStagger::Stagger), FString::Printf(TEXT("mv-%s-%s-%s"), Mv, St.Name, K.Value), St.Setup, 0.f, St.P, Mv };
					if (St.Setup == ESetup::GetupAt) C.KillAt = 0.6f + St.P;
					C.Watch = 6.6f;
					Cases.Add(C);
				}
		// -devQADeathsOnly=down: only the cases whose label holds it
		FString Only;
		// (a|b|c keeps the cases holding any of them)
		if (FParse::Value(LGLaunch::Line(), TEXT("devQADeathsOnly="), Only) && !Only.IsEmpty())
		{
			// (!text: the cases without it)
			const bool bNot = Only.StartsWith(TEXT("!"));
			TArray<FString> Any;
			Only.RightChop(bNot ? 1 : 0).ParseIntoArray(Any, TEXT("|"));
			Cases.RemoveAll([&Any, bNot](const FCase& C) { return bNot == Any.ContainsByPredicate([&C](const FString& A) { return C.Label.Contains(A); }); });
		}
		UGameplayStatics::SetGlobalTimeDilation(InMode, DeathDilation);
	}
	else
	{
		if (Map.Contains(TEXT("Chapter2"))) Scenes = { TEXT("LS_C2_Gorge"), TEXT("LS_C2_Saska"), TEXT("LS_C2_Sledge"), TEXT("LS_C2_Mardun"), TEXT("LS_C2_Thorn") };
		else if (Map.Contains(TEXT("Chapter3"))) Scenes = { TEXT("LS_C3_Wood"), TEXT("LS_C3_Fenk"), TEXT("LS_C3_Tallow"), TEXT("LS_C3_Seal"), TEXT("LS_C3_Hearth") };
		else Scenes = { TEXT("attack"), TEXT("awakening"), TEXT("boss"), TEXT("LS_C2_Dawn") }; // Chapter I's own stages
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(InMode, 0)) PC->ConsoleCommand(TEXT("lg.MotionMatchingDebug 1"));
	}
	Line(FString::Printf(TEXT("QA %s on %s"), *What, *Map));
}

void FLGQABot::Line(const FString& S)
{
	Lines.Add(S);
	UE_LOG(LogLastGod, Log, TEXT("%s"), *S);
}

void FLGQABot::Shot(const FString& Name)
{
	FScreenshotRequest::RequestScreenshot(FPaths::Combine(Dir, Name + TEXT(".png")), false, false);
}

void FLGQABot::Finish()
{
#if !UE_BUILD_SHIPPING // store builds carry no test writers (Tools/shipping_strip_gate.py)
	FFileHelper::SaveStringArrayToFile(Lines, *FPaths::Combine(Dir, FString::Printf(TEXT("qa-%s.txt"), *What)));
#endif
	UGameplayStatics::SetGlobalTimeDilation(Mode.Get(), 1.f);
}

float FLGQABot::TopAboveGround(const USkeletalMeshComponent* Mesh, const UWorld* World)
{
	if (!Mesh || !World) return 0.f;
	// the head (or the highest of the body's own bones: the ik_ and weapon bones keep their bind pose in a death clip)
	float Top = -1e9f;
	for (int32 B = 0; B < Mesh->GetNumBones(); ++B)
	{
		const FString N = Mesh->GetBoneName(B).ToString().ToLower();
		if (N.StartsWith(TEXT("ik")) || N.StartsWith(TEXT("vb")) || N.Contains(TEXT("weapon")) || !(N.Contains(TEXT("head")) || N.Contains(TEXT("neck")) || N.Contains(TEXT("spine")) || N.Contains(TEXT("pelvis")))) continue;
		Top = FMath::Max(Top, static_cast<float>(Mesh->GetBoneLocation(Mesh->GetBoneName(B)).Z));
	}
	const FVector At = Mesh->GetOwner()->GetActorLocation();
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LGQAGround), false, Mesh->GetOwner());
	float Ground = static_cast<float>(At.Z) - 100.f;
	if (World->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 300.f), At - FVector(0, 0, 3000.f), ECC_WorldStatic, Q)) Ground = static_cast<float>(Hit.ImpactPoint.Z);
	return (Top - Ground) / 100.f;
}

bool FLGQABot::Tick(float Dt)
{
	if (!Mode.IsValid()) return false;
	// (the first seconds of an editor run hitch for seconds at a time while shaders compile: start once 3 s in a row
	// ran under 0.1 s a frame, or after 90 s)
	if (Warm > 0.f) { Warm = Dt < 0.1f ? Warm - Dt : 3.f; WarmCap += Dt; if (WarmCap < 90.f) return true; Warm = 0.f; }
	const bool bMore = What == TEXT("bounds") ? TickBounds(Dt) : What == TEXT("deaths") ? TickDeaths(Dt) : What == TEXT("look") ? TickLook(Dt) : TickScenes(Dt);
	if (!bMore) Finish();
	return bMore;
}

// ---- bounds: run outward from the way in eight directions with every way of getting about ----
bool FLGQABot::TickBounds(float Dt)
{
	ALGGameMode* M = Mode.Get();
	ALGCharacter* A = M->GetArin();
	if (!A) return false;
	const float GameDt = Dt * Dilation;
	const ALGPlayBounds* Bounds = ALGPlayBounds::Get(M->GetWorld());
	auto EndRun = [&]()
	{
		A->BotMove(FVector2D::ZeroVector);
		A->BotRelease(TEXT("IA_Sprint"));
		A->BotRelease(TEXT("IA_Jump"));
		const FVector P = A->GetActorLocation();
		const FVector2D Js = QAToJs(P);
		const float Out = Bounds ? Bounds->OutsideBy(P) : -1.f;
		const bool bEscape = Out > 1.f || (P.Z < Start.Z - 6000.f);
		Escapes += bEscape;
		Falls += bFell;
		++Runs;
		Line(FString::Printf(TEXT("QABounds run %d (from %.1f, %.1f, dir %d): end (%.1f, %.1f) %.1f m up, %.1f m out, fell %d, outside %.2f m%s"),
			Index, Anchors[Index / 8].X, Anchors[Index / 8].Y, Index % 8, Js.X, Js.Y, (P.Z - Start.Z) / 100.f, MaxDist, bFell, Out, bEscape ? TEXT(" ESCAPE") : TEXT("")));
		if (bEscape) Shot(FString::Printf(TEXT("escape-%02d"), Index));
	};
	if (Index >= 0)
	{
		T += GameDt;
		const FVector P = A->GetActorLocation();
		MaxDist = FMath::Max(MaxDist, static_cast<float>(FVector::Dist2D(P, Start)) / 100.f);
		MinZ = FMath::Min(MinZ, static_cast<float>(P.Z));
		if (P.Z < Start.Z - 1500.f) bFell = true;
		// run, sprint and every 1.6 s: jump, Ember Step at 0.45 s, glide until 1.1 s
		const float C = FMath::Fmod(T, 1.6f);
		if (C < 0.1f) A->BotPress(TEXT("IA_Jump"));
		else if (C < 0.45f) A->BotRelease(TEXT("IA_Jump"));
		else if (C < 1.1f) A->BotPress(TEXT("IA_Jump"));
		else A->BotRelease(TEXT("IA_Jump"));
		if (T < RunSeconds && !bFell) return true;
		EndRun();
	}
	if (++Index >= Anchors.Num() * 8)
	{
		Line(FString::Printf(TEXT("QABounds summary: %d runs, %d escapes, %d falls, play area %s"), Runs, Escapes, Falls, Bounds && Bounds->HasArea() ? *FString::Printf(TEXT("%d walls, %d props"), Bounds->NumWalls(), Bounds->NumProps()) : TEXT("NONE")));
		return false;
	}
	const FVector2D From = Anchors[Index / 8];
	const double Yaw = (Index % 8) * PI / 4.0;
	M->PlaceArin(From.X, From.Y, Yaw);
	A->SetImmune(30.f);
	Start = A->GetActorLocation();
	MaxDist = 0.f;
	MinZ = Start.Z;
	bFell = false;
	T = 0.f;
	A->BotMove(FVector2D(0.f, 1.f));
	A->BotPress(TEXT("IA_Sprint"));
	return true;
}

// ---- deaths: every body falls and stays down ----
bool FLGQABot::TickDeaths(float Dt)
{
	ALGGameMode* M = Mode.Get();
	ALGCharacter* A = M->GetArin();
	if (!A) return false;
	// the kill (per case; 1.4 s as before) and the watch after it (10 s: it lies 6 s, then sinks away; a body
	// that rises shows here; the move kills watch 6.6 s, past the corpse watch's 3.5 s standing check)
	const float K = Cases.IsValidIndex(Index) ? Cases[Index].KillAt : 1.4f;
	const float Watch = Cases.IsValidIndex(Index) ? Cases[Index].Watch : 10.6f;
	auto Report = [&]()
	{
		ALGEnemy* E = Victim.Get();
		const int32 Flags = E ? E->GetCorpseWatchFlags() : 0;
		const bool bStanding = At45 > Stand * 0.6f || (Flags & 4);
		// (also a rise from the pose the blow found: 35 cm over it within 1.5 s, which the corpse watch misses when the
		// body is up again before its first sample; under 35 cm counts as a body straightening into its death clip)
		const float Rise = PeakAfter - AtPre;
		// (not for a body the blow throws, a launcher or knockdown, in the air or flung from a grab, nor for the three bosses,
		// whose own death clips rear up before they fall: their rise is printed, not counted)
		const FCase& Cs = Cases[Index];
		const bool bThrown = Cs.Stagger == static_cast<int32>(ELGStagger::Launch) || Cs.Stagger == static_cast<int32>(ELGStagger::Knockdown) || Cs.Setup == ESetup::Air || Cs.Setup == ESetup::HeldThrow;
		const bool bBossCase = Cs.Kind == static_cast<int32>(ELGFoeKind::Veyr) || Cs.Kind == static_cast<int32>(ELGFoeKind::Mardun) || Cs.Kind == static_cast<int32>(ELGFoeKind::Thornwarden);
		const bool bRoseKill = Rise > 0.35f && !bThrown && !bBossCase;
		const bool bRose = (Flags & 2) != 0 || bRoseKill;
		RoseFromKill += bRoseKill;
		Straightened += !bRoseKill && Rise > 0.15f;
		const bool bDead = E && E->IsDead();
		Standing += bStanding;
		Rose += bRose;
		NotKilled += !bDead;
		Forced += E && E->GetCorpseForced() > 0;
		Toppled += E && E->DiedToppled();
		Line(FString::Printf(TEXT("QADeath %s: %s, standing %.2f m, before the kill %.2f, +0.3 s %.2f, +0.6 s %.2f, +1.2 s %.2f, +2 s %.2f, +4.5 s %.2f, +10 s %.2f, peak in 1.5 s %.2f (%+.2f%s)%s%s%s%s%s"), *Cases[Index].Label,
			!bDead ? TEXT("NOT KILLED") : E->DiedLying() ? TEXT("killed lying") : E->DiedToppled() ? TEXT("killed up, toppled") : TEXT("killed up"), Stand, AtPre, At03, At06, At12, At2, At45, At10, PeakAfter, Rise, bThrown ? TEXT(", thrown: not counted") : bBossCase ? TEXT(", boss clip: not counted") : TEXT(""),
			E && E->GetCorpseForced() ? *FString::Printf(TEXT(" FORCED%d"), E->GetCorpseForced()) : TEXT(""), bRose ? TEXT(" ROSE") : TEXT(""), bStanding ? TEXT(" STANDING") : TEXT(""), !bRose && !bStanding ? TEXT(" down") : TEXT(""), !bDead ? TEXT(" NOTKILLED") : TEXT("")));
		if (E) E->Destroy();
	};
	if (Index < 0 || T > K + Watch)
	{
		if (Index >= 0) Report();
		if (A->IsCinematic()) A->SetCinematic(false);
		if (++Index >= Cases.Num())
		{
			Line(FString::Printf(TEXT("QADeath summary: %d cases, %d left standing, %d rose again (%d of them from the pose they were killed in), %d forced by the guarantee, %d toppled, %d not killed; %d straightened 15-35 cm into their clip"), Cases.Num(), Standing, Rose, RoseFromKill, Forced, Toppled, NotKilled, Straightened));
			return false;
		}
		M->Foes.RemoveAll([](const TObjectPtr<ALGEnemy>& E) { return !IsValid(E); });
		M->PlaceArin(0.0, 12.0, PI);
		A->SetImmune(30.f);
		const FCase& C = Cases[Index];
		const bool bBoss = C.Kind == static_cast<int32>(ELGFoeKind::Veyr) || C.Kind == static_cast<int32>(ELGFoeKind::Mardun) || C.Kind == static_cast<int32>(ELGFoeKind::Thornwarden);
		ALGEnemy* E = M->SpawnFoe(static_cast<ELGFoeKind>(C.Kind), 0.0, bBoss ? 4.0 : 7.5, 99999.f);
		if (E) E->SetDummy(true);
		Victim = E;
		T = 0.f;
		Stand = AtPre = At03 = At06 = At12 = At2 = At45 = At10 = PeakAfter = 0.f;
		return true;
	}
	const float Before = T;
	T += Dt;
	ALGEnemy* E = Victim.Get();
	if (!E) { T = 99.f; return true; }
	const FCase& C = Cases[Index];
	auto Crossed = [&](float At) { return Before < At && T >= At; };
	// the staging before the blow
	if (Crossed(0.3f) && (C.Setup == ESetup::Down || C.Setup == ESetup::DownHitStop)) E->ForceDown(6.f);
	if (Crossed(0.3f) && C.Setup == ESetup::Getup) E->ForceDown(0.6f); // up from 0.9 s: the blow lands 0.5 s into the get-up
	if (Crossed(0.3f) && C.Setup == ESetup::GetupAt) E->ForceDown(0.3f); // up from 0.6 s: the blow lands P s into the get-up
	if (Crossed(0.3f) && C.Setup == ESetup::DownHaul) E->ForceDown(6.f);
	if (Crossed(K - 0.1f) && C.Setup == ESetup::DownHaul) E->HoldStagger(0.95f); // Brand Lance's haul (ULGComboComponent::Strike)
	ULGComboComponent* Combo = A->GetCombo();
	if (Crossed(K - 0.08f) && C.Setup == ESetup::Reel)
	{
		// the blow before the killing one (the move's own first contact): the body is still reeling from it
		if (!C.Move.IsEmpty() && Combo) Combo->QAStrike(E, C.Move, true);
		else
		{
			FLGHit Pre;
			Pre.Damage = 1.f;
			Pre.Stagger = static_cast<ELGStagger>(C.Stagger);
			Pre.Side = C.Side;
			Pre.Source = ELGSource::Chain;
			Pre.From = A->GetActorLocation();
			Pre.Contact = E->GetActorLocation() + FVector(0, 0, 100.f);
			Pre.MoveId = FName(*FString::Printf(TEXT("QA-pre-%s"), *C.Label));
			E->ReceiveHit(Pre);
		}
	}
	if (Crossed(0.8f) && C.Setup == ESetup::Air) E->ForceAir(60.f, 7.f);
	if (Crossed(0.8f) && (C.Setup == ESetup::HeldThrow || C.Setup == ESetup::HeldDrop))
	{
		E->SetHeld();
		E->SetActorLocation(E->GetActorLocation() + FVector(0, 0, 60.f), false, nullptr, ETeleportType::TeleportPhysics);
	}
	if (Crossed(K - 0.03f) && (C.Setup == ESetup::HitStop || C.Setup == ESetup::DownHitStop))
		if (ULGHitStopSubsystem* Stop = M->GetWorld()->GetSubsystem<ULGHitStopSubsystem>()) Stop->Freeze(E, A, 0.3f);
	// (the frame before the kill 0.4 s ahead, and the height before the kill in the kill's own frame: a frame was
	// taken 0.05 s before, and the long frame a capture makes then let a get-up run on 0.25 s before the blow landed,
	// which read as the corpse rising)
	if (Crossed(K - 0.4f)) Shot(FString::Printf(TEXT("death-%03d-%s-0pre"), Index, *C.Label));
	if (Crossed(K))
	{
		AtPre = TopAboveGround(E->GetMesh(), M->GetWorld());
		// the standing height is the body's own (a downed foe's is what it stood at when it spawned)
		Stand = FMath::Max(AtPre, E->GetCorpseWatchStand() / 100.f);
		if (C.Setup != ESetup::None) Stand = FMath::Max(Stand, StandSpawn);
		FLGHit Hit;
		Hit.Damage = 1e6f;
		Hit.Stagger = static_cast<ELGStagger>(C.Stagger);
		Hit.Launch = Hit.Stagger == ELGStagger::Launch ? 6.f : 0.f;
		Hit.Push = Hit.Stagger == ELGStagger::Knockdown ? 4.f : 1.f;
		Hit.Side = C.Side;
		Hit.Source = C.Stagger == static_cast<int32>(ELGStagger::Flinch) ? ELGSource::Chain : C.Stagger == static_cast<int32>(ELGStagger::Heavy) ? ELGSource::Heavy : ELGSource::Sword;
		Hit.From = A->GetActorLocation();
		Hit.Contact = E->GetActorLocation() + FVector(0, 0, 100.f);
		Hit.MoveId = FName(*FString::Printf(TEXT("QA-%s"), *C.Label));
		if (!C.Move.IsEmpty() && Combo)
		{
			// the move's own contact kills it: one health left, then the blow through the real hit path
			if (ULGHealthComponent* H = E->GetHealth()) H->ApplyDamage(FMath::Max(0.f, H->GetHealth() - 1.f));
			Combo->QAStrike(E, C.Move, C.Setup != ESetup::Reel);
			if (!E->IsDead()) { Line(FString::Printf(TEXT("QADeath %s: %s did not kill (health %.1f), a plain blow does"), *C.Label, *C.Move, E->GetHealth() ? E->GetHealth()->GetHealth() : -1.f)); E->ReceiveHit(Hit); }
		}
		else E->ReceiveHit(Hit);
	}
	if (Crossed(0.2f)) StandSpawn = TopAboveGround(E->GetMesh(), M->GetWorld());
	// after the blow: the grab lets go, a scene starts
	if (Crossed(K + 0.2f) && C.Setup == ESetup::HeldThrow) E->ReleaseHeld(true, (E->GetActorLocation() - A->GetActorLocation()).GetSafeNormal2D() * 1400.f + FVector(0, 0, 120.f));
	if (Crossed(K + 0.2f) && C.Setup == ESetup::HeldDrop) E->ReleaseHeld(false);
	if (Crossed(K + 0.05f) && C.Setup == ESetup::Cutscene) A->SetCinematic(true);
	if (Crossed(K + 3.5f) && C.Setup == ESetup::Cutscene) A->SetCinematic(false);
	if (T > K - 0.2f && T <= K + 1.5f)
	{
		const float Top = TopAboveGround(E->GetMesh(), M->GetWorld());
		if (T > K) PeakAfter = FMath::Max(PeakAfter, Top);
		// -devQADeathsTrace: every frame's top round the kill (to see a rise between the samples)
		static const bool bTrace = FParse::Param(LGLaunch::Line(), TEXT("devQADeathsTrace"));
		if (bTrace)
		{
			const UAnimInstance* DA = nullptr;
			TInlineComponentArray<USkeletalMeshComponent*> Meshes(E);
			for (const USkeletalMeshComponent* Mc : Meshes) if (Mc != E->GetMesh() && Mc->GetAnimInstance()) DA = Mc->GetAnimInstance();
			const FAnimMontageInstance* MI = DA ? DA->GetActiveMontageInstance() : nullptr;
			UE_LOG(LogLastGod, Log, TEXT("QATrace %s t %+.3f top %.2f state %d driver montage %s w %.2f pos %.2f playing %d"), *C.Label, T - K, Top, static_cast<int32>(E->GetFoeState()),
				MI && MI->Montage ? *MI->Montage->GetName() : TEXT("-"), MI ? MI->GetWeight() : -1.f, MI ? MI->GetPosition() : -1.f, MI ? MI->IsPlaying() : 0);
		}
	}
	auto At = [&](float S, float& Out, const TCHAR* Tag)
	{
		if (Crossed(K + S))
		{
			Out = TopAboveGround(E->GetMesh(), M->GetWorld());
			// (the move kills keep three frames each: +0.3, +1.2 and +4.5 s)
			if (C.Move.IsEmpty() || S == 0.3f || S == 1.2f || S == 4.5f) Shot(FString::Printf(TEXT("death-%03d-%s-%s"), Index, *C.Label, Tag));
		}
	};
	float Unused = 0.f;
	At(0.15f, Unused, TEXT("1+0.15s"));
	At(0.3f, At03, TEXT("2+0.3s"));
	At(0.6f, At06, TEXT("3+0.6s"));
	At(1.2f, At12, TEXT("4+1.2s"));
	At(2.0f, At2, TEXT("5+2s"));
	At(4.5f, At45, TEXT("6+4.5s"));
	At(7.0f, Unused, TEXT("7+7s"));
	At(10.0f, At10, TEXT("8+10s"));
	return true;
}

// ---- scenes: who sways or shakes while the camera holds on them ----
bool FLGQABot::TickScenes(float Dt)
{
	ALGGameMode* M = Mode.Get();
	UWorld* W = M->GetWorld();
	ALGChapterDirector* D = M->GetDirector();
	const bool bStage = Index >= 0 && Scenes.IsValidIndex(Index) && !Scenes[Index].StartsWith(TEXT("LS_"));
	auto Report = [&]()
	{
		for (auto& Pair : Tracks)
		{
			const FTrack& Tr = Pair.Value;
			if (Tr.Head.Num() < 30) continue;
			double Shake = 0.0;
			for (int32 I = 1; I + 1 < Tr.Head.Num(); ++I) Shake += (Tr.Head[I + 1] - 2.0 * Tr.Head[I] + Tr.Head[I - 1]).SizeSquared();
			Shake = FMath::Sqrt(Shake / (Tr.Head.Num() - 2));
			FVector Lo(1e9), Hi(-1e9), RLo(1e9), RHi(-1e9);
			for (int32 I = 0; I < Tr.Head.Num(); ++I)
			{
				const FVector Rel = Tr.Head[I] - Tr.Root[I];
				Lo = Lo.ComponentMin(Rel); Hi = Hi.ComponentMax(Rel);
				RLo = RLo.ComponentMin(Tr.Root[I]); RHi = RHi.ComponentMax(Tr.Root[I]);
			}
			const FVector Sway = Hi - Lo, RootMove = RHi - RLo;
			Line(FString::Printf(TEXT("QAScene %s %s: %d frames, head shake %.2f cm/frame2 (rms), head sway x %.1f y %.1f z %.1f cm, root moved %.0f cm, clips %s"),
				*Scenes[Index], *Tr.Name, Tr.Head.Num(), Shake, Sway.X, Sway.Y, Sway.Z, RootMove.Size(), *FString::Join(Tr.Clips.Array(), TEXT(" "))));
		}
		Tracks.Reset();
	};
	const float Length = 24.f;
	if (Index < 0 || T > Length)
	{
		if (Index >= 0)
		{
			Report();
			if (D && D->InCutscene()) D->SkipCutscene();
		}
		if (++Index >= Scenes.Num()) return false;
		T = 0.f;
		Bursts = 0;
		const FString& S = Scenes[Index];
		if (S == TEXT("attack")) { M->PlaceArin(0.0, 18.6, PI); M->BeginStage(ELGStage::Attack); }
		else if (S == TEXT("awakening")) M->BeginStage(ELGStage::Awakening);
		else if (S == TEXT("boss")) M->BeginStage(ELGStage::Boss);
		else if (D) D->PlaySequenceByName(S, Length + 1.f);
		Line(FString::Printf(TEXT("QAScene %s started"), *S));
		return true;
	}
	T += Dt;
	(void)bStage;
	const APlayerController* PC = UGameplayStatics::GetPlayerController(M, 0);
	const FVector Cam = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
	for (TObjectIterator<USkeletalMeshComponent> It; It; ++It)
	{
		USkeletalMeshComponent* C = *It;
		if (!C || C->GetWorld() != W || !C->IsRegistered() || !C->IsVisible() || C->bHiddenInGame || !C->GetOwner() || C->GetOwner()->IsHidden()) continue;
		if (FVector::Dist(C->GetComponentLocation(), Cam) > 2500.f || C->GetNumBones() < 10) continue;
		FName Head = C->GetBoneIndex(TEXT("head")) != INDEX_NONE ? FName(TEXT("head")) : C->GetBoneIndex(TEXT("Head")) != INDEX_NONE ? FName(TEXT("Head")) : NAME_None;
		FVector P = FVector::ZeroVector;
		if (Head.IsNone())
		{
			float Top = -1e9f;
			for (int32 B = 0; B < C->GetNumBones(); ++B) { const FVector L = C->GetBoneLocation(C->GetBoneName(B)); if (L.Z > Top) { Top = L.Z; P = L; } }
		}
		else P = C->GetBoneLocation(Head);
		FTrack& Tr = Tracks.FindOrAdd(C);
		if (Tr.Name.IsEmpty()) Tr.Name = FString::Printf(TEXT("%s/%s"), *C->GetOwner()->GetName(), C->GetSkeletalMeshAsset() ? *C->GetSkeletalMeshAsset()->GetName() : TEXT("?"));
		Tr.Head.Add(P);
		if (const UAnimInstance* AI = C->GetAnimInstance())
		{
			if (const UAnimMontage* Mo = AI->GetCurrentActiveMontage()) Tr.Clips.Add(Mo->SlotAnimTracks.Num() && Mo->SlotAnimTracks[0].AnimTrack.AnimSegments.Num() && Mo->SlotAnimTracks[0].AnimTrack.AnimSegments[0].GetAnimReference() ? Mo->SlotAnimTracks[0].AnimTrack.AnimSegments[0].GetAnimReference()->GetName() : Mo->GetName());
			else Tr.Clips.Add(TEXT("(no montage)"));
		}
		Tr.Root.Add(C->GetOwner()->GetActorLocation());
	}
	// a burst of frames 3 s and 10 s in (six, 0.1 s apart)
	for (float B : { 3.f, 10.f })
		for (int32 F = 0; F < 6; ++F)
		{
			const float At = B + F * 0.1f;
			if (T - Dt < At && T >= At) Shot(FString::Printf(TEXT("scene-%d-%s-%02d-%d"), Index, *Scenes[Index], static_cast<int32>(B), F));
		}
	return true;
}

// ---- look: close-ups of the rebuilt enemies and Mardun's fight for the before/after sheet ----
bool FLGQABot::TickLook(float Dt)
{
	ALGGameMode* M = Mode.Get();
	ALGCharacter* A = M ? Cast<ALGCharacter>(UGameplayStatics::GetPlayerCharacter(M, 0)) : nullptr;
	APlayerController* PC = UGameplayStatics::GetPlayerController(M, 0);
	if (!M || !A || !PC) return false;
	struct FKindShot { ELGFoeKind Kind; const TCHAR* Name; double Ahead; float Close; };
	static const FKindShot Kinds[] = { { ELGFoeKind::Drowned, TEXT("drowned"), 3.6, 95.f }, { ELGFoeKind::Hunter, TEXT("wickeye"), 3.6, 95.f }, { ELGFoeKind::Mardun, TEXT("mardun"), 5.5, 260.f } };
	constexpr int32 NumKinds = UE_ARRAY_COUNT(Kinds);
	const double ArinZ = -386.0;
	// a close-up through a scene capture (the game's camera manager keeps the player's view on Arin)
	auto Close = [&](const FVector& From, const FVector& To, float Fov, const FString& Name)
	{
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ASceneCapture2D* C = M->GetWorld()->SpawnActor<ASceneCapture2D>(From, (To - From).Rotation(), SP);
		if (!C) return;
		USceneCaptureComponent2D* Cap = C->GetCaptureComponent2D();
		UTextureRenderTarget2D* RT = UKismetRenderingLibrary::CreateRenderTarget2D(M, 1280, 1280, RTF_RGBA8_SRGB);
		Cap->TextureTarget = RT;
		Cap->CaptureSource = SCS_FinalColorLDR;
		Cap->FOVAngle = Fov;
		Cap->bCaptureEveryFrame = false;
		Cap->bAlwaysPersistRenderingState = true;
		Cap->CaptureScene();
		Cap->CaptureScene();
		UKismetRenderingLibrary::ExportRenderTarget(M, RT, Dir, Name + TEXT(".png"));
		C->Destroy();
	};
	auto Head = [](const ALGEnemy* E)
	{
		const USkeletalMeshComponent* Body = E->GetMesh();
		for (const TCHAR* B : { TEXT("head"), TEXT("Head"), TEXT("neck_01") })
			if (Body && Body->GetBoneIndex(B) != INDEX_NONE) return Body->GetBoneLocation(B);
		return E->GetActorLocation() + FVector(0, 0, 160.f * E->GetActorScale3D().Z);
	};
	const float Before = LookT;
	LookT += Dt;
	auto At = [&](float When) { return Before < When && LookT >= When; };
	if (LookStep < 0 || (LookStep < NumKinds && LookT > (Kinds[LookStep].Kind == ELGFoeKind::Mardun ? 12.f : 6.f)))
	{
		if (ALGEnemy* Old = LookFoe.Get()) Old->Destroy();
		if (++LookStep >= NumKinds)
		{
			// the arena from above and behind Arin's start, looking down the lake to where Mardun rises
			PC->SetViewTarget(A);
			LookT = 0.f;
			return true;
		}
		const FKindShot& K = Kinds[LookStep];
		M->Foes.RemoveAll([](const TObjectPtr<ALGEnemy>& E) { return !IsValid(E); });
		PC->SetViewTarget(A);
		M->PlaceArin(0.0, ArinZ, PI);
		A->SetImmune(60.f);
		ALGEnemy* E = M->SpawnFoe(K.Kind, K.Kind == ELGFoeKind::Mardun ? 1.6 : 1.1, ArinZ - K.Ahead, 99999.f);
		if (E) { E->SetDummy(true); E->SetDummyStill(true); }
		LookFoe = E;
		LookT = 0.f;
		if (!FParse::Param(LGLaunch::Line(), TEXT("devW1cNoArena"))) ALGChapterDirector::MakeArenaIn(M->GetWorld(), TEXT("glasswater"));
		Line(FString::Printf(TEXT("QALook %s spawned (%s)"), K.Name, E ? *E->GetName() : TEXT("none")));
		return true;
	}
	if (LookStep >= NumKinds)
	{
		const FVector Mid = A->GetActorLocation() + A->GetActorForwardVector() * 900.f;
		if (At(1.0f)) Close(A->GetActorLocation() - A->GetActorForwardVector() * 900.f + FVector(0, 0, 900.f), Mid, 70.f, TEXT("look-arena"));
		if (At(2.0f)) Close(A->GetActorLocation() + A->GetActorForwardVector() * 300.f + A->GetActorRightVector() * 400.f + FVector(0, 0, 160.f), Mid, 60.f, TEXT("look-arena-floor"));
		if (At(3.0f)) { Shot(TEXT("look-arena-game")); }
		// a heavy Chapter II moment for the cost: Mardun, three Drowned and two Wickeyes in front of Arin
		// on the dressed arena, through the game camera: draw calls, primitives and frame time over 3 s at high
		// (scalability 3, material quality 1) and low (scalability 0, material quality 0)
		if (At(4.0f))
		{
			const double Z0 = QAToJs(A->GetActorLocation()).Y;
			for (const TPair<ELGFoeKind, FVector2D>& F : { TPair<ELGFoeKind, FVector2D>(ELGFoeKind::Mardun, FVector2D(1.5, -7.0)), TPair<ELGFoeKind, FVector2D>(ELGFoeKind::Drowned, FVector2D(-2.5, -4.0)),
					 TPair<ELGFoeKind, FVector2D>(ELGFoeKind::Drowned, FVector2D(3.0, -4.5)), TPair<ELGFoeKind, FVector2D>(ELGFoeKind::Drowned, FVector2D(-4.0, -8.0)),
					 TPair<ELGFoeKind, FVector2D>(ELGFoeKind::Hunter, FVector2D(-6.0, -11.0)), TPair<ELGFoeKind, FVector2D>(ELGFoeKind::Hunter, FVector2D(5.5, -10.0)) })
				if (ALGEnemy* E = M->SpawnFoe(F.Key, F.Value.X, Z0 + F.Value.Y, 99999.f)) { E->SetDummy(true); E->SetDummyStill(true); }
			PC->ConsoleCommand(TEXT("scalability 3"));
			PC->ConsoleCommand(TEXT("r.MaterialQualityLevel 1"));
			PerfN = 0; PerfDraws = PerfPrims = PerfMs = PerfCharDraws = PerfCharTris = 0.0;
		}
		// what the scene's meshes draw this frame: rendered in the last 0.2 s, their mesh sections (a draw each per pass)
		// and triangles at the LOD they show now; characters (skeletal) apart
		auto Sample = [&]()
		{
			++PerfN;
			PerfMs += Dt * 1000.0;
			double Sec = 0.0, Tri = 0.0, CSec = 0.0, CTri = 0.0;
			for (TObjectIterator<UPrimitiveComponent> It; It; ++It)
			{
				UPrimitiveComponent* C = *It;
				if (!C || C->GetWorld() != M->GetWorld() || !C->IsRegistered() || !C->IsVisible() || !C->WasRecentlyRendered(0.2f)) continue;
				if (const USkinnedMeshComponent* Sk = Cast<USkinnedMeshComponent>(C))
				{
					const FSkeletalMeshRenderData* RD = Sk->GetSkeletalMeshRenderData();
					const int32 L = Sk->GetPredictedLODLevel();
					if (!RD || !RD->LODRenderData.IsValidIndex(L)) continue;
					for (const FSkelMeshRenderSection& S : RD->LODRenderData[L].RenderSections) { CSec += 1.0; CTri += S.NumTriangles; }
				}
				else if (const UStaticMeshComponent* St = Cast<UStaticMeshComponent>(C))
				{
					const UStaticMesh* SM = St->GetStaticMesh();
					const FStaticMeshRenderData* RD = SM ? SM->GetRenderData() : nullptr;
					if (!RD || RD->LODResources.Num() == 0) continue;
					const FStaticMeshLODResources& L = RD->LODResources[FMath::Clamp(St->ForcedLodModel > 0 ? St->ForcedLodModel - 1 : 0, 0, RD->LODResources.Num() - 1)];
					for (const FStaticMeshSection& S : L.Sections) { Sec += 1.0; Tri += S.NumTriangles; }
				}
			}
			PerfDraws += Sec + CSec;
			PerfPrims += Tri + CTri;
			PerfCharDraws += CSec;
			PerfCharTris += CTri;
		};
		auto Report = [&](const TCHAR* Tier)
		{
			const double N = FMath::Max(1, PerfN);
			Line(FString::Printf(TEXT("QAPerf %s: %d frames, mesh sections drawn %.0f (characters %.0f), triangles %.0f (characters %.0f; static meshes at LOD0), frame %.1f ms (Mac editor -game, not a phone)"), Tier, PerfN, PerfDraws / N, PerfCharDraws / N, PerfPrims / N, PerfCharTris / N, PerfMs / N));
			PerfN = 0; PerfDraws = PerfPrims = PerfMs = PerfCharDraws = PerfCharTris = 0.0;
		};
		if (LookT > 6.f && LookT <= 9.f) Sample();
		if (At(9.0f)) { Report(TEXT("high")); Shot(TEXT("look-perf-high")); PC->ConsoleCommand(TEXT("scalability 0")); PC->ConsoleCommand(TEXT("r.MaterialQualityLevel 0")); }
		if (LookT > 11.f && LookT <= 14.f) Sample();
		if (At(14.0f)) { Report(TEXT("low")); Shot(TEXT("look-perf-low")); PC->ConsoleCommand(TEXT("scalability 3")); PC->ConsoleCommand(TEXT("r.MaterialQualityLevel 1")); }
		if (At(15.0f)) { Line(TEXT("QALook done")); return false; }
		return true;
	}
	const FKindShot& K = Kinds[LookStep];
	ALGEnemy* E = LookFoe.Get();
	if (!E) { LookT = 99.f; return true; }
	if (At(5.4f)) Shot(FString::Printf(TEXT("look-%s-fight"), K.Name));
	auto Portrait = [&](const FString& Name)
	{
		const FVector H = Head(E);
		const FVector Fwd = (A->GetActorLocation() - E->GetActorLocation()).GetSafeNormal2D();
		const FVector Right = FVector::CrossProduct(FVector::UpVector, Fwd);
		const FVector From = H + Fwd * K.Close + Right * K.Close * 0.3f + FVector(0, 0, K.Close * 0.02f);
		Close(From, H - FVector(0, 0, K.Close * 0.12f), 30.f, Name);
		// the whole body at fight distance from the same side
		Close(H + Fwd * K.Close * 4.f + Right * K.Close * 1.2f, E->GetActorLocation() + FVector(0, 0, (H.Z - E->GetActorLocation().Z) * 0.4f), 40.f, Name + TEXT("-body"));
		Line(FString::Printf(TEXT("QALook %s: foe at %s, head %s, Arin %s"), *Name, *E->GetActorLocation().ToCompactString(), *H.ToCompactString(), *A->GetActorLocation().ToCompactString()));
	};
	if (At(4.0f)) Portrait(FString::Printf(TEXT("look-%s-close"), K.Name));
	if (K.Kind == ELGFoeKind::Mardun && At(10.0f)) Portrait(TEXT("look-mardun-frozen-close"));
	if (K.Kind == ELGFoeKind::Mardun)
	{
		if (At(5.6f)) { E->QAHookShackle(); Line(FString::Printf(TEXT("QALook mardun hooked, freeze %.2f"), E->GetFreezeElapsed())); }
		if (At(6.4f)) Shot(TEXT("look-mardun-frozen-1"));
		if (At(7.9f)) Shot(TEXT("look-mardun-frozen-2"));
		if (At(9.4f)) Shot(TEXT("look-mardun-frozen-3"));
	}
	return true;
}
