// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// QA for an iPhone 16  (LGCameraQA.h): the EYE tour, the air pose tour, the solid
// sweep and the fall tour;, the solid tour. Compiled out of Shipping.
#include "LGCameraQA.h"
#include "LastGod.h"
#include "LGCameraRig.h"
#include "LGCameraManager.h"
#include "LGCameraGuard.h"
#include "LGCore/LGFall.h"
#include "LGHealthComponent.h"
#include "LGTypes.h"
#include "LGChapter.h"
#include "LGCharacter.h"
#include "LGComboComponent.h"
#include "LGCore/LGFreeLook.h"
#include "LGCore/LGPhone.h"
#include "LGCore/LGPropRules.h"
#include "LGEnemy.h"
#include "LGGameMode.h"
#include "LGHUD.h"
#include "LGPlayBounds.h"
#include "LGPuzzle.h"
#include "LGSolid.h"
#include "LGTouch.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/OverlapResult.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Dom/JsonObject.h"
#include "Misc/Paths.h"
#include "PhysicsEngine/BodySetup.h"
#include "UObject/UObjectIterator.h"
#include "UnrealClient.h"

#if !UE_BUILD_SHIPPING
// (a named namespace: in a unity build this file shares a translation unit with others whose locals are called Q or Read)
namespace LGCameraQAImpl
{
	enum class EMode : uint8 { None, Eye, Air, Sweep, Fall, Solid };
	struct FJob { EMode Mode = EMode::None; FString Dir; };
	struct FQA
	{
		bool bRead = false;
		// the runs asked for, in this order in one game: the sweep (it looks at the map only), the air tour, the EYE tour
		TArray<FJob> Jobs;
		int32 JobIx = 0;
		EMode Mode = EMode::None;
		FString Dir, Map, Rows;
		int32 Phase = 0, Step = 0, Shots = 0, Frames = 0;
		float T = 0.f, StepT = 0.f;
		FVector Start = FVector::ZeroVector, Home = FVector::ZeroVector;
		float StartYaw = 0.f, HomeYaw = 0.f;
		bool bHome = false;
		bool bDone = false;
		// EYE
		struct FSite { FString Name; FVector At; float Yaw; };
		TArray<FSite> Sites;
		int32 Site = 0;
		FVector2D Finger = FVector2D::ZeroVector;
		float UpSign = -1.f, PitchMax = -90.f, PitchMin = 90.f, YawTurned = 0.f, YawHeld = 0.f, LastYaw = 0.f, PitchBefore = 0.f;
		int32 LensInMesh = 0, LensInBody = 0, HeadOut = 0, EyeFrames = 0;
		TArray<FString> SiteResults;
		// air pose
		TArray<FString> States;
		TArray<TWeakObjectPtr<ALGTetherAnchor>> Anchors;
		// sweep
		struct FTarget { TWeakObjectPtr<UStaticMeshComponent> C; int32 Instance = -1; FBox Box; FString Mesh, Owner, Kind; bool bBlocks = false, bComplex = false, bQABody = false; };
		TArray<FTarget> Targets;
		int32 Next = 0, Approaches = 0, Pens = 0;
		TSet<FString> PenMeshes;
		// fall: a 3 m grid of the play area's ground (Z, or Void / Steep), its lethal edges, the cases
		static constexpr float Void = -1e9f, Steep = -2e9f, Outside = -3e9f;
		TArray<float> GridZ;
		int32 GridW = 0, GridH = 0, GridNext = 0, Edges = 0;
		FVector2D GridMin = FVector2D::ZeroVector;
		float GridStep = 300.f, GridTop = 0.f, GridBottom = 0.f;
		struct FCase { FString Name, Kind; FVector Edge = FVector::ZeroVector; FVector Dir = FVector::ForwardVector; float DropM = 0.f; FVector Start = FVector::ZeroVector; };
		TArray<FCase> Cases;
		int32 CaseIx = 0, Deaths0 = 0, Warns0 = 0, Hard0 = 0, Clip = 0;
		float DeadAt = -1.f, LensMove = 0.f, Health0 = 0.f, MovedAway = 0.f, OnGroundAt = -1.f;
		FVector LensAtDeath = FVector::ZeroVector, Respawned = FVector::ZeroVector, GapAt = FVector::ZeroVector, MoveFrom = FVector::ZeroVector;
		bool bHeld = false, bGap = false, bRespawned = false, bWalkOff = false;
		int32 WalkDirs = -1;
		FString Why;
		TArray<FString> CaseResults;
		// solid: the thing between him and the lens at each site, the lens's bearing from him less the player's yaw
		struct FSolidSite { FString Name; FVector At = FVector::ZeroVector, Thing = FVector::ZeroVector; bool bSee = false; };
		TArray<FSolidSite> Solids;
		float LensBearing = 180.f, AimYaw = 0.f;
	};
	FQA GQa;

	void Read()
	{
		if (GQa.bRead) return;
		GQa.bRead = true;
		const TCHAR* C = LGLaunch::Line();
		FString D;
		if (FParse::Value(C, TEXT("devSolidSweep="), D)) GQa.Jobs.Add({ EMode::Sweep, D });
		if (FParse::Value(C, TEXT("devAirPose="), D)) GQa.Jobs.Add({ EMode::Air, D });
		if (FParse::Value(C, TEXT("devEyeTour="), D)) GQa.Jobs.Add({ EMode::Eye, D });
		if (FParse::Value(C, TEXT("devCamSolidTour="), D)) GQa.Jobs.Add({ EMode::Solid, D });
		// (last: its deaths restart the chapter's checkpoint)
		if (FParse::Value(C, TEXT("devFallTour="), D)) GQa.Jobs.Add({ EMode::Fall, D });
		for (const FJob& J : GQa.Jobs) IFileManager::Get().MakeDirectory(*J.Dir, true);
		if (GQa.Jobs.Num()) { GQa.Mode = GQa.Jobs[0].Mode; GQa.Dir = GQa.Jobs[0].Dir; }
	}

	FString V3(const FVector& V) { return FString::Printf(TEXT("[%.1f,%.1f,%.1f]"), V.X, V.Y, V.Z); }

	void Flush()
	{
		if (GQa.Rows.IsEmpty()) return;
		const TCHAR* File = GQa.Mode == EMode::Eye ? TEXT("eye.jsonl") : GQa.Mode == EMode::Air ? TEXT("air_pose.jsonl") : GQa.Mode == EMode::Fall ? TEXT("fall.jsonl") : GQa.Mode == EMode::Solid ? TEXT("solid.jsonl") : TEXT("sweep.jsonl");
		FFileHelper::SaveStringToFile(GQa.Rows, *(GQa.Dir / File), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
		GQa.Rows.Reset();
	}

	FString Shot(const FString& Name)
	{
		const FString File = FString::Printf(TEXT("%s_%s_%02d.png"), *GQa.Map, *Name, ++GQa.Shots);
		FScreenshotRequest::RequestScreenshot(GQa.Dir / File, false, false);
		return File;
	}

	void Finish(const FString& Summary)
	{
		Flush();
		FFileHelper::SaveStringToFile(Summary, *(GQa.Dir / FString::Printf(TEXT("%s-summary.json"), *GQa.Map)), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		UE_LOG(LogLastGod, Log, TEXT("CameraQA: done %s"), *Summary);
		// the next run asked for, from a fresh start in the same game; or the end
		FQA Fresh;
		Fresh.bRead = true;
		Fresh.Jobs = GQa.Jobs;
		Fresh.JobIx = GQa.JobIx + 1;
		Fresh.Map = GQa.Map;
		Fresh.T = GQa.T;
		Fresh.Shots = GQa.Shots;
		Fresh.Home = GQa.Home;
		Fresh.HomeYaw = GQa.HomeYaw;
		Fresh.bHome = GQa.bHome;
		if (Fresh.JobIx < Fresh.Jobs.Num())
		{
			Fresh.Mode = Fresh.Jobs[Fresh.JobIx].Mode;
			Fresh.Dir = Fresh.Jobs[Fresh.JobIx].Dir;
			GQa = MoveTemp(Fresh);
			return;
		}
		GQa = MoveTemp(Fresh);
		GQa.Mode = EMode::None;
		GQa.bDone = true;
		FGenericPlatformMisc::RequestExit(false);
	}

	float Aspect()
	{
		FVector2D Size(1920.f, 864.f);
		if (GEngine && GEngine->GameViewport) GEngine->GameViewport->GetViewportSize(Size);
		return Size.Y > 1.f ? static_cast<float>(Size.X / Size.Y) : 16.f / 9.f;
	}

	// a point on screen through a lens (horizontal FOV): -1 .. 1 left to right and bottom to top; false behind the lens
	bool Project(const FVector& P, const FVector& L, const FRotator& R, float HFov, FVector2D& Out)
	{
		const FRotationMatrix M(R);
		const FVector D = P - L;
		const double F = FVector::DotProduct(D, M.GetUnitAxis(EAxis::X));
		if (F < 1.0) return false;
		const double Th = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(HFov, 5.f, 170.f)) * 0.5);
		Out.X = FVector::DotProduct(D, M.GetUnitAxis(EAxis::Y)) / F / Th;
		Out.Y = FVector::DotProduct(D, M.GetUnitAxis(EAxis::Z)) / F / (Th / Aspect());
		return true;
	}

	// the lens inside the world: touching or inside a mesh that stops the lens or sight, or under the ground (an upward
	// face over it and no floor under it)
	bool LensInside(UWorld* W, const FVector& L, const AActor* Arin, FString& What)
	{
		FCollisionQueryParams P(SCENE_QUERY_STAT(LGQALens), true, Arin);
		TArray<FOverlapResult> Ov;
		for (const ECollisionChannel Ch : { ECC_Camera, ECC_Visibility })
			if (W->OverlapMultiByChannel(Ov, L, FQuat::Identity, Ch, FCollisionShape::MakeSphere(4.f), P))
				for (const FOverlapResult& O : Ov)
					if (O.bBlockingHit && O.GetComponent() && !(O.GetActor() && O.GetActor()->IsA<APawn>())) { What = O.GetComponent()->GetName(); return true; }
		FHitResult Up, Down;
		if (W->LineTraceSingleByChannel(Up, L + FVector(0, 0, 3000.f), L, ECC_Visibility, P) && Up.ImpactNormal.Z > 0.6f
			&& !W->LineTraceSingleByChannel(Down, L, L - FVector(0, 0, 400.f), ECC_Visibility, P))
		{
			// (an upward face over the lens, nothing under it: it is under the ground or in a rock's top)
			What = Up.GetComponent() ? Up.GetComponent()->GetName() : TEXT("ground");
			return true;
		}
		return false;
	}

	ULGTouchWidget* TouchLayer(UWorld* W)
	{
		APlayerController* PC = W->GetFirstPlayerController();
		const ALGHUD* H = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
		return H ? H->GetTouch() : nullptr;
	}

	void Finger(ULGTouchWidget* TW, int32 Phase, const FVector2D& Local)
	{
		const FGeometry& G = TW->GetLastGeometry();
		const FVector2D Abs = G.LocalToAbsolute(Local);
		const FPointerEvent Ev(0u, 7u, Abs, Abs, 1.f, Phase != 2, false, false);
		TW->HandleTouch(Phase, G, Ev);
	}

	// ======================================================================== the EYE tour
	void FindSites(UWorld* W, ALGCharacter* A)
	{
		// (where the chapter set him down: the same place for every tour of the run)
		if (!GQa.bHome) { GQa.Home = A->GetActorLocation(); GQa.HomeYaw = static_cast<float>(A->GetActorRotation().Yaw); GQa.bHome = true; }
		GQa.Sites.Add({ TEXT("open"), GQa.Home, GQa.HomeYaw });
		// the nearest tall rock, cliff or wall (4 m and up) round the start: Arin set 1 m off its face, his back to it, so
		// the lens behind him is pressed against it
		const UCapsuleComponent* Cap = A->GetCapsuleComponent();
		const float R = Cap ? Cap->GetScaledCapsuleRadius() : 38.f;
		FCollisionQueryParams P(SCENE_QUERY_STAT(LGQASite), true, A);
		float Best = 1e9f;
		FQA::FSite Wall{ TEXT("wall"), FVector::ZeroVector, 0.f };
		for (int32 K = 0; K < 36; ++K)
		{
			const FVector Dir = FRotator(0.f, K * 10.f, 0.f).Vector();
			FHitResult H;
			const FVector From = GQa.Home + FVector(0, 0, 20.f);
			if (!W->LineTraceSingleByChannel(H, From, From + Dir * 4000.f, ECC_Pawn, P) || FMath::Abs(H.ImpactNormal.Z) > 0.5f || H.Distance < 150.f) continue;
			const UPrimitiveComponent* C = H.GetComponent();
			if (!C || C->Bounds.BoxExtent.Z * 2.f < 400.f || (H.GetActor() && H.GetActor()->IsA<APawn>())) continue;
			const FVector N = FVector(H.ImpactNormal.X, H.ImpactNormal.Y, 0.f).GetSafeNormal();
			FVector At = H.ImpactPoint + N * (R + 70.f);
			FHitResult G;
			if (!W->LineTraceSingleByChannel(G, At + FVector(0, 0, 300.f), At - FVector(0, 0, 1500.f), ECC_Visibility, P)) continue;
			At.Z = G.ImpactPoint.Z + (Cap ? Cap->GetScaledCapsuleHalfHeight() : 96.f) + 3.f;
			if (LGSolid::Blocked(A, At) || H.Distance >= Best) continue;
			Best = H.Distance;
			Wall.At = At;
			Wall.Yaw = static_cast<float>(N.Rotation().Yaw);
			Wall.Name = FString::Printf(TEXT("wall_%s"), C->GetOwner() ? *C->GetOwner()->GetName().Left(40) : TEXT("-"));
		}
		if (Best < 1e8f) GQa.Sites.Add(Wall);
		else UE_LOG(LogLastGod, Warning, TEXT("CameraQA: no tall rock or wall within 40 m of the start in %s"), *GQa.Map);
	}

	void TickEye(UWorld* W, ALGCharacter* A, ALGChapterDirector* D, float Dt)
	{
		ULGTouchWidget* TW = TouchLayer(W);
		APlayerController* PC = W->GetFirstPlayerController();
		if (!TW || !PC || !PC->PlayerCameraManager) return;
		if (GQa.Phase == 0)
		{
			if (GQa.T < 6.f || ALGChapterDirector::PrewarmsPending() > 0 || !TW->IsShowingControls()) return;
			LGTouch::SetSchemeSimple(true);
			FindSites(W, A);
			GQa.Phase = 1;
			GQa.Site = 0;
			GQa.Step = 0;
			GQa.StepT = 0.f;
			return;
		}
		if (GQa.Site >= GQa.Sites.Num())
		{
			FString Sites = FString::Join(GQa.SiteResults, TEXT(","));
			Finish(FString::Printf(TEXT("{\"map\":\"%s\",\"look_up\":%d,\"frames\":%d,\"sites\":[%s]}\n"), *GQa.Map, ULGCameraRig::LookUpOn() ? 1 : 0, GQa.EyeFrames, *Sites));
			return;
		}
		const FQA::FSite& S = GQa.Sites[GQa.Site];
		const float PitchNow = static_cast<float>(FRotator::NormalizeAxis(PC->PlayerCameraManager->GetCameraRotation().Pitch));
		const float CtlPitch = static_cast<float>(FRotator::NormalizeAxis(PC->GetControlRotation().Pitch));
		const int32 Eye = TW->FindControl(TEXT("Look"));
		GQa.StepT += Dt;
		auto NextStep = [&]() { ++GQa.Step; GQa.StepT = 0.f; };
		switch (GQa.Step)
		{
		case 0:
		{
			D->TourEndScene();
			D->TourClearWave();
			const FRotator Face(0.f, S.Yaw, 0.f);
			LGSolid::Place(A, S.At, &Face, 150.f);
			A->GetCharacterMovement()->StopMovementImmediately();
			PC->SetControlRotation(FRotator(-6.f, S.Yaw, 0.f));
			GQa.PitchMax = -90.f; GQa.PitchMin = 90.f; GQa.YawTurned = GQa.YawHeld = 0.f; GQa.LensInMesh = GQa.LensInBody = GQa.HeadOut = 0;
			NextStep();
			return;
		}
		case 1:
			if (GQa.StepT < 1.5f) return;
			if (Eye < 0) { UE_LOG(LogLastGod, Warning, TEXT("CameraQA: the touch layer has no EYE disc")); GQa.SiteResults.Add(FString::Printf(TEXT("{\"site\":\"%s\",\"error\":\"no EYE disc\"}"), *S.Name)); ++GQa.Site; GQa.Step = 0; return; }
			GQa.PitchBefore = CtlPitch;
			GQa.Finger = TW->ControlCentre(Eye);
			Finger(TW, 0, GQa.Finger);
			GQa.LastYaw = static_cast<float>(PC->GetControlRotation().Yaw);
			NextStep();
			return;
		case 2: // the drag up, as far as it goes
		{
			GQa.Finger.Y += GQa.UpSign * 9.f;
			Finger(TW, 1, GQa.Finger);
			// (the first half second tells which way the finger raises the view)
			if (GQa.StepT > 0.5f && GQa.StepT - Dt <= 0.5f && CtlPitch < GQa.PitchBefore - 1.f) GQa.UpSign = -GQa.UpSign;
			if (GQa.StepT > 4.f || CtlPitch >= LGCore::FreeLook::EyePitchMax - 0.5f) NextStep();
			break;
		}
		case 3: // held at the top: the sky
			if (GQa.StepT > 0.7f && GQa.StepT - Dt <= 0.7f) GQa.SiteResults.Add(FString::Printf(TEXT("{\"site\":\"%s\",\"shot_up\":\"%s\"}"), *S.Name, *Shot(S.Name + TEXT("_up"))));
			if (GQa.StepT > 1.f) NextStep();
			break;
		case 4: // round him, a full turn
			GQa.Finger.X += 26.f;
			Finger(TW, 1, GQa.Finger);
			// (5 s: by a wall the guard swings the lens round him while held, and that swing comes off the turn as the open
			// side comes round; the player's own turn is the full circle either way)
			if (GQa.StepT > 5.f || FMath::Abs(GQa.YawTurned) >= 380.f) NextStep();
			break;
		case 5: // the drag down, as far as it goes
			GQa.Finger.Y -= GQa.UpSign * 9.f;
			Finger(TW, 1, GQa.Finger);
			if (GQa.StepT > 6.f || CtlPitch <= LGCore::FreeLook::EyePitchMin + 0.5f) NextStep();
			break;
		case 6:
			if (GQa.StepT > 0.7f && GQa.StepT - Dt <= 0.7f) GQa.SiteResults.Add(FString::Printf(TEXT("{\"site\":\"%s\",\"shot_down\":\"%s\"}"), *S.Name, *Shot(S.Name + TEXT("_down"))));
			// (the turn is judged as it was while EYE was held: letting go brings the view back to the way he was going)
			if (GQa.StepT > 1.f) { GQa.YawHeld = GQa.YawTurned; Finger(TW, 2, GQa.Finger); NextStep(); }
			break;
		case 7: // let go: the view eases back
			if (GQa.StepT > 1.2f)
			{
				const bool bBand = CtlPitch >= LGCore::PitchMin - 0.5f && CtlPitch <= LGCore::PitchMax + 0.5f;
				GQa.SiteResults.Add(FString::Printf(TEXT("{\"site\":\"%s\",\"at\":%s,\"pitch_max\":%.1f,\"pitch_min\":%.1f,\"yaw_turned\":%.0f,\"lens_in_mesh\":%d,\"lens_in_body\":%d,\"head_out\":%d,")
					TEXT("\"pitch_before\":%.1f,\"pitch_after\":%.1f,\"after_in_band\":%s,\"eye_active_after\":%s,\"shot_after\":\"%s\"}"),
					*S.Name, *V3(S.At), GQa.PitchMax, GQa.PitchMin, GQa.YawHeld, GQa.LensInMesh, GQa.LensInBody, GQa.HeadOut, GQa.PitchBefore, CtlPitch, bBand ? TEXT("true") : TEXT("false"),
					A->IsFreeLooking() ? TEXT("true") : TEXT("false"), *Shot(S.Name + TEXT("_released"))));
				++GQa.Site;
				GQa.Step = 0;
				Flush();
			}
			break;
		default: break;
		}
		if (GQa.Step < 2) return;
		// the frame as drawn: the view's pitch, the lens in a mesh or in his body, his head on screen
		const FVector L = PC->PlayerCameraManager->GetCameraLocation();
		const FRotator R = PC->PlayerCameraManager->GetCameraRotation();
		const float Yaw = static_cast<float>(R.Yaw);
		GQa.YawTurned += FMath::FindDeltaAngleDegrees(GQa.LastYaw, Yaw);
		GQa.LastYaw = Yaw;
		GQa.PitchMax = FMath::Max(GQa.PitchMax, PitchNow);
		GQa.PitchMin = FMath::Min(GQa.PitchMin, PitchNow);
		FString In;
		const bool bInMesh = LensInside(W, L, A, In);
		const UCapsuleComponent* Cap = A->GetCapsuleComponent();
		const float CapR = Cap ? Cap->GetScaledCapsuleRadius() : 38.f, CapH = Cap ? Cap->GetScaledCapsuleHalfHeight() : 96.f;
		const FVector P = A->GetActorLocation();
		const bool bInBody = FVector::Dist2D(L, P) < CapR && FMath::Abs(L.Z - P.Z) < CapH;
		const FVector Head = A->GetMesh() ? A->GetMesh()->GetSocketLocation(TEXT("head")) : P + FVector(0, 0, 70.f);
		FVector2D XY(9.f, 9.f);
		const bool bProj = Project(Head, L, R, PC->PlayerCameraManager->GetFOVAngle(), XY);
		const bool bHeadIn = bProj && FMath::Abs(XY.X) <= 1.f && FMath::Abs(XY.Y) <= 1.f;
		GQa.LensInMesh += bInMesh ? 1 : 0;
		GQa.LensInBody += bInBody ? 1 : 0;
		GQa.HeadOut += bHeadIn ? 0 : 1;
		++GQa.EyeFrames;
		GQa.Rows += FString::Printf(TEXT("{\"map\":\"%s\",\"site\":\"%s\",\"step\":%d,\"t\":%.3f,\"pitch\":%.2f,\"ctl_pitch\":%.2f,\"yaw\":%.1f,\"fov\":%.1f,\"eye\":%s,\"lens\":%s,\"lens_from_feet\":[%.0f,%.0f],")
			TEXT("\"lens_in_mesh\":%s,\"in\":\"%s\",\"lens_in_body\":%s,\"head_xy\":[%.3f,%.3f],\"head_in\":%s,\"lookup_share\":%.2f}\n"),
			*GQa.Map, *S.Name, GQa.Step, GQa.T, PitchNow, CtlPitch, Yaw, PC->PlayerCameraManager->GetFOVAngle(), A->IsFreeLooking() ? TEXT("true") : TEXT("false"), *V3(L),
			FVector::Dist2D(L, P), L.Z - (P.Z - CapH), bInMesh ? TEXT("true") : TEXT("false"), *In, bInBody ? TEXT("true") : TEXT("false"), XY.X, XY.Y, bHeadIn ? TEXT("true") : TEXT("false"),
			A->GetCameraRig() ? A->GetCameraRig()->GetLookUpShare() : 0.f);
	}

	// ======================================================================== the solid tour
	// camera7. At each of
	// the solid things nearest the start that are tall enough to cover him (what the arm passes: posts, stacks, cairns; and a
	// few it stops at: trunks, rocks, columns): he is stood 1.1 m from it with the lens right behind it for 5 s, then the view
	// is swept 120 degrees across it, then he walks on for 1.5 s. The numbers are read from the camera probe's lines
	// (-devCamProbe: sc=, si=, sh=) between the marks this logs; -devCamSolid=0 runs the same places as camera6 played them
	void FindSolids(UWorld* W, ALGCharacter* A)
	{
		if (!GQa.bHome) { GQa.Home = A->GetActorLocation(); GQa.HomeYaw = static_cast<float>(A->GetActorRotation().Yaw); GQa.bHome = true; }
		const UCapsuleComponent* Cap = A->GetCapsuleComponent();
		const float Half = Cap ? Cap->GetScaledCapsuleHalfHeight() : 96.f;
		const ALGPlayBounds* PB = ALGPlayBounds::Get(W);
		struct FCand { UStaticMeshComponent* C; double D; bool bSee; };
		TArray<FCand> Cands;
		for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
		{
			UStaticMeshComponent* C = *It;
			if (!C || C->GetWorld() != W || !C->IsRegistered() || !C->IsVisible() || C->bHiddenInGame || !C->GetStaticMesh() || C->IsA<UInstancedStaticMeshComponent>()) continue;
			const AActor* O = C->GetOwner();
			if (!O || O->IsHidden() || O->IsA<APawn>() || !C->IsQueryCollisionEnabled()) continue;
			const FBoxSphereBounds& B = C->Bounds;
			const double Wide = FMath::Max(B.BoxExtent.X, B.BoxExtent.Y), D = FVector::Dist2D(B.Origin, GQa.Home);
			const bool bSee = C->ComponentHasTag(TEXT("LGSeeThrough"));
			if (B.BoxExtent.Z < 80.f || Wide < 7.f || Wide > (bSee ? 120.f : 160.f) || D > 9000.f || FMath::Abs(B.Origin.Z - B.BoxExtent.Z - (GQa.Home.Z - Half)) > 500.f) continue;
			Cands.Add({ C, D, bSee });
		}
		Cands.Sort([](const FCand& L, const FCand& R) { return L.D < R.D; });
		int32 Most = 8;
		FParse::Value(LGLaunch::Line(), TEXT("devCamSolidSites="), Most);
		TMap<FString, int32> Used;
		TArray<FVector> Taken;
		int32 See = 0, Real = 0;
		for (const FCand& Cd : Cands)
		{
			if (GQa.Solids.Num() >= Most) break;
			if (Cd.bSee ? See >= FMath::Max(1, Most * 3 / 4) : Real >= FMath::Max(1, Most / 4)) continue;
			const FString Mesh = Cd.C->GetStaticMesh()->GetName();
			if (Used.FindRef(Mesh) >= 2) continue;
			const FBoxSphereBounds& B = Cd.C->Bounds;
			if (Taken.ContainsByPredicate([&](const FVector& P) { return FVector::Dist2D(P, B.Origin) < 250.f; })) continue;
			const float Wide = static_cast<float>(FMath::Max(B.BoxExtent.X, B.BoxExtent.Y)), FootZ = static_cast<float>(B.Origin.Z - B.BoxExtent.Z);
			// (its top over his chest and head from where he stands)
			for (int32 K = 0; K < 24; ++K)
			{
				const FVector Dir = FRotator(0.f, K * 15.f, 0.f).Vector();
				FVector At = FVector(B.Origin.X, B.Origin.Y, 0.f) + Dir * (Wide + 110.f);
				FCollisionQueryParams P(SCENE_QUERY_STAT(LGQASolidSite), false, A);
				FHitResult G;
				if (!W->LineTraceSingleByChannel(G, FVector(At.X, At.Y, FootZ + 250.f), FVector(At.X, At.Y, FootZ - 250.f), ECC_Pawn, P) || G.ImpactNormal.Z < 0.8f) continue;
				At.Z = G.ImpactPoint.Z + Half + 3.f;
				if (B.Origin.Z + B.BoxExtent.Z < At.Z + 85.f || LGSolid::Blocked(A, At) || (PB && PB->HasArea() && PB->OutsideBy(At) > 0.f)) continue;
				P.AddIgnoredComponent(Cd.C);
				FHitResult H;
				const FVector Eye = At + FVector(0.f, 0.f, 70.f), Lens = At - Dir * 320.f + FVector(0.f, 0.f, 120.f);
				if (W->SweepSingleByChannel(H, Eye, Lens, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(16.f), P)) continue;
				GQa.Solids.Add({ Mesh.Left(28), At, B.Origin, Cd.bSee });
				Used.FindOrAdd(Mesh)++;
				Taken.Add(B.Origin);
				++(Cd.bSee ? See : Real);
				break;
			}
		}
		UE_LOG(LogLastGod, Log, TEXT("SolidTour: %d sites (%d the arm passes, %d it stops at) of %d things in %s"), GQa.Solids.Num(), See, Real, Cands.Num(), *GQa.Map);
	}

	void TickSolid(UWorld* W, ALGCharacter* A, ALGChapterDirector* D, float Dt)
	{
		APlayerController* PC = W->GetFirstPlayerController();
		const USpringArmComponent* Arm = A->GetSpringArm();
		if (!PC || !PC->PlayerCameraManager || !Arm) return;
		if (GQa.Phase == 0)
		{
			if (GQa.T < 6.f || ALGChapterDirector::PrewarmsPending() > 0) return;
			D->TourEndScene();
			FindSolids(W, A);
			GQa.Phase = 1;
			GQa.Site = GQa.Step = 0;
			GQa.StepT = 0.f;
			return;
		}
		if (GQa.Site >= GQa.Solids.Num())
		{
			UE_LOG(LogLastGod, Log, TEXT("SolidTour: end"));
			Finish(FString::Printf(TEXT("{\"map\":\"%s\",\"solid\":%d,\"sites\":%d}\n"), *GQa.Map, LGUE3::SolidOn() ? 1 : 0, GQa.Solids.Num()));
			return;
		}
		const FQA::FSolidSite& S = GQa.Solids[GQa.Site];
		const FString Name = FString::Printf(TEXT("%02d_%s"), GQa.Site, *S.Name);
		GQa.StepT += Dt;
		const auto At = [&](float T) { return GQa.StepT >= T && GQa.StepT - Dt < T; };
		const auto Next = [&](const TCHAR* Mark) { UE_LOG(LogLastGod, Log, TEXT("SolidTour: site %s %s %s"), *Name, S.bSee ? TEXT("passed") : TEXT("real"), Mark); ++GQa.Step; GQa.StepT = 0.f; };
		const float Toward = static_cast<float>((S.At - S.Thing).GetSafeNormal2D().Rotation().Yaw);
		switch (GQa.Step)
		{
		case 0: // stood there, the view a quarter turn away: the lens's bearing from him against the player's yaw
		{
			D->TourEndScene();
			D->TourClearWave();
			const FRotator Face(0.f, Toward, 0.f);
			LGSolid::Place(A, S.At, &Face, 60.f);
			A->GetCharacterMovement()->StopMovementImmediately();
			PC->SetControlRotation(FRotator(-8.f, Toward + 90.f, 0.f));
			Next(TEXT("set"));
			break;
		}
		case 1:
			if (GQa.StepT < 1.6f) break;
			{
				const FVector Off = Arm->GetUnfixedCameraPosition() - A->GetActorLocation();
				GQa.LensBearing = FMath::FindDeltaAngleDegrees(static_cast<float>(PC->GetControlRotation().Yaw), static_cast<float>(Off.Rotation().Yaw));
				GQa.AimYaw = static_cast<float>((S.Thing - A->GetActorLocation()).Rotation().Yaw) - GQa.LensBearing;
				PC->SetControlRotation(FRotator(-8.f, GQa.AimYaw, 0.f));
			}
			Next(TEXT("cover"));
			break;
		case 2: // five seconds with it on the line
			if (At(0.4f)) Shot(Name + TEXT("_a"));
			if (At(2.2f)) Shot(Name + TEXT("_b"));
			if (At(4.8f)) Shot(Name + TEXT("_c"));
			if (GQa.StepT >= 5.f) { PC->SetControlRotation(FRotator(-8.f, GQa.AimYaw - 60.f, 0.f)); Next(TEXT("swing")); }
			break;
		case 3: // the view swept across it, 60 degrees a second
			PC->SetControlRotation(FRotator(-8.f, GQa.AimYaw - 60.f + 60.f * GQa.StepT, 0.f));
			if (GQa.StepT >= 2.f) { PC->SetControlRotation(FRotator(-8.f, GQa.AimYaw, 0.f)); Next(TEXT("stand")); }
			break;
		case 4: // behind it again for a second and a half, then he walks on
			if (GQa.StepT >= 1.5f) { A->BotMove(FVector2D(0.f, 1.f)); Next(TEXT("walk")); }
			break;
		case 5:
			if (At(1.5f)) A->BotMove(FVector2D::ZeroVector);
			if (GQa.StepT >= 3.5f) { A->BotMove(FVector2D::ZeroVector); Next(TEXT("end")); ++GQa.Site; GQa.Step = 0; }
			break;
		default: break;
		}
	}

	// ======================================================================== the air pose tour
	// his body's tilt off upright in his own frame (degrees): Pitch forward (+) or back, Roll to his right (+) or left
	void Tilt(const FVector& Up, const FVector& Fwd, float& Pitch, float& Roll)
	{
		const FVector F = FVector(Fwd.X, Fwd.Y, 0.f).GetSafeNormal(), Rt = FVector::CrossProduct(FVector::UpVector, F);
		Pitch = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(Up, F), FVector::DotProduct(Up, FVector::UpVector))));
		Roll = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(Up, Rt), FVector::DotProduct(Up, FVector::UpVector))));
	}

	FString Montage(USkeletalMeshComponent* M)
	{
		const UAnimInstance* Anim = M ? M->GetAnimInstance() : nullptr;
		const UAnimMontage* Mt = Anim ? Anim->GetCurrentActiveMontage() : nullptr;
		return Mt ? Mt->GetName() : FString();
	}

	void LogPose(UWorld* W, ALGCharacter* A, const FString& State)
	{
		UCharacterMovementComponent* Mv = A->GetCharacterMovement();
		USkeletalMeshComponent* M = A->GetMesh();
		if (!Mv || !M) return;
		const bool bAir = Mv->IsFalling() || Mv->IsFlying();
		const FVector Fwd = A->GetActorForwardVector();
		float MP = 0.f, MR = 0.f, BP = 0.f, BR = 0.f;
		Tilt(M->GetComponentQuat().GetUpVector(), Fwd, MP, MR);
		const FVector Pelvis = M->GetSocketLocation(TEXT("pelvis")), Head = M->GetSocketLocation(TEXT("head"));
		Tilt((Head - Pelvis).GetSafeNormal(), Fwd, BP, BR);
		const UCapsuleComponent* Cap = A->GetCapsuleComponent();
		const float Half = Cap ? Cap->GetScaledCapsuleHalfHeight() : 96.f;
		FHitResult G;
		FCollisionQueryParams P(SCENE_QUERY_STAT(LGQAPose), false, A);
		const float Over = W->LineTraceSingleByChannel(G, A->GetActorLocation(), A->GetActorLocation() - FVector(0, 0, 5000.f), ECC_Pawn, P) ? static_cast<float>(A->GetActorLocation().Z - Half - G.ImpactPoint.Z) : 5000.f;
		USkeletalMeshComponent* Driver = Cast<USkeletalMeshComponent>(M->GetAttachParent());
		const FString Clip = Montage(M), DriverClip = Montage(Driver);
		const FRotator AR = A->GetActorRotation();
		const TCHAR* Mode = Mv->IsFalling() ? TEXT("falling") : Mv->IsFlying() ? TEXT("flying") : Mv->IsMovingOnGround() ? TEXT("walking") : TEXT("other");
		GQa.Rows += FString::Printf(TEXT("{\"map\":\"%s\",\"state\":\"%s\",\"t\":%.3f,\"st\":%.3f,\"mode\":\"%s\",\"air\":%s,\"over_ground\":%.0f,\"mesh_pitch\":%.1f,\"mesh_roll\":%.1f,\"body_pitch\":%.1f,\"body_roll\":%.1f,")
			TEXT("\"actor_pitch\":%.1f,\"actor_roll\":%.1f,\"clip\":\"%s\",\"driver_clip\":\"%s\",\"attacking\":%s,\"cinematic\":%s,\"at\":%s}\n"),
			*GQa.Map, *State, GQa.T, GQa.StepT, Mode, bAir ? TEXT("true") : TEXT("false"), Over, MP, MR, BP, BR, AR.Pitch, AR.Roll, *Clip, *DriverClip,
			A->GetCombo() && A->GetCombo()->IsAttacking() ? TEXT("true") : TEXT("false"), A->IsCinematic() ? TEXT("true") : TEXT("false"), *V3(A->GetActorLocation()));
	}

	void TickAir(UWorld* W, ALGCharacter* A, ALGChapterDirector* D, float Dt)
	{
		if (GQa.Phase == 0)
		{
			if (GQa.T < 6.f || ALGChapterDirector::PrewarmsPending() > 0) return;
			if (!GQa.bHome) { GQa.Home = A->GetActorLocation(); GQa.HomeYaw = static_cast<float>(A->GetActorRotation().Yaw); GQa.bHome = true; }
			GQa.Start = GQa.Home;
			GQa.StartYaw = GQa.HomeYaw;
			for (TActorIterator<ALGTetherAnchor> It(W); It; ++It) { GQa.Anchors.Add(*It); GQa.States.Add(FString::Printf(TEXT("swing%d"), GQa.Anchors.Num())); }
			for (const TCHAR* S : { TEXT("jump"), TEXT("double_jump"), TEXT("glide"), TEXT("starfall"), TEXT("ledge_fall"), TEXT("knocked_in_air"), TEXT("launch"), TEXT("grab_throw") }) GQa.States.Add(S);
			GQa.Phase = 1;
			GQa.Step = -1;
			GQa.StepT = 99.f;
			return;
		}
		GQa.StepT += Dt;
		const bool bSwing = GQa.Step >= 0 && GQa.Step < GQa.Anchors.Num();
		const float Len = bSwing ? 3.5f : 4.f;
		if (GQa.StepT >= Len)
		{
			Flush();
			A->BotRelease(TEXT("IA_Jump"));
			A->BotRelease(TEXT("IA_Heavy"));
			if (A->IsSeized()) A->SlamDown(nullptr, 0.f, 0.f);
			if (++GQa.Step >= GQa.States.Num())
			{
				Finish(FString::Printf(TEXT("{\"map\":\"%s\",\"air_upright\":%d,\"states\":%d,\"swings\":%d,\"straightened\":%d}\n"), *GQa.Map,
					IConsoleManager::Get().FindConsoleVariable(TEXT("lg.AirUpright")) ? IConsoleManager::Get().FindConsoleVariable(TEXT("lg.AirUpright"))->GetInt() : -1, GQa.States.Num(), GQa.Anchors.Num(), A->Straightened));
				return;
			}
			GQa.StepT = 0.f;
			D->TourEndScene();
			D->TourClearWave();
			A->ResetForQA();
			FVector At = GQa.Start;
			float Yaw = GQa.StartYaw;
			if (GQa.Step < GQa.Anchors.Num())
				if (const ALGTetherAnchor* An = GQa.Anchors[GQa.Step].Get())
				{
					const FVector To = (An->GetLand() - An->GetActorLocation()).GetSafeNormal2D();
					At = An->GetActorLocation() - To * 150.f + FVector(0, 0, 100.f);
					Yaw = static_cast<float>(To.Rotation().Yaw);
				}
			const FRotator Face(0.f, Yaw, 0.f);
			LGSolid::Place(A, At, &Face, 240.f);
			A->GetCharacterMovement()->StopMovementImmediately();
			A->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
			if (APlayerController* PC = W->GetFirstPlayerController()) PC->SetControlRotation(FRotator(-10.f, Yaw, 0.f));
			return;
		}
		if (GQa.Step < 0) return;
		const FString& S = GQa.States[GQa.Step];
		const float T0 = GQa.StepT - Dt, T1 = GQa.StepT;
		auto At = [&](float Sec) { return T0 < Sec && T1 >= Sec; };
		if (At(0.6f))
		{
			if (bSwing) { if (ALGTetherAnchor* An = GQa.Anchors[GQa.Step].Get()) An->TryUse(A); }
			else if (S == TEXT("ledge_fall")) A->StepOffLedge(450.f);
			else if (S == TEXT("launch")) A->LaunchCharacter(A->GetActorForwardVector() * 350.f + FVector(0, 0, 1100.f), true, true);
			else if (S == TEXT("grab_throw")) A->BeSeized(nullptr);
			else A->BotPress(TEXT("IA_Jump"));
		}
		if (!bSwing && S != TEXT("ledge_fall") && S != TEXT("launch") && S != TEXT("grab_throw"))
		{
			if (At(0.85f)) A->BotRelease(TEXT("IA_Jump"));
			if ((S == TEXT("double_jump") || S == TEXT("glide")) && At(1.15f)) A->BotPress(TEXT("IA_Jump"));
			if (S == TEXT("double_jump") && At(1.4f)) A->BotRelease(TEXT("IA_Jump"));
			if (S == TEXT("glide") && At(3.6f)) A->BotRelease(TEXT("IA_Jump"));
			if (S == TEXT("starfall") && At(1.05f)) A->BotPress(TEXT("IA_Heavy"));
			if (S == TEXT("starfall") && At(1.15f)) A->BotRelease(TEXT("IA_Heavy"));
			if (S == TEXT("knocked_in_air") && At(1.0f)) A->ReceiveEnemyHit(nullptr, 1.f, false);
		}
		if (S == TEXT("grab_throw"))
		{
			// held up before him for a second and a half (a giant's grip), then thrown
			if (T1 > 0.6f && T1 < 2.1f && A->IsSeized())
			{
				const float U = FMath::Clamp((T1 - 0.6f) / 0.8f, 0.f, 1.f);
				A->PlaceSeized(GQa.Start + FVector(0, 0, 100.f + 160.f * U) + FRotator(0.f, GQa.StartYaw, 0.f).Vector() * 40.f * U, FRotator(0.f, GQa.StartYaw + 180.f, 0.f));
			}
			if (At(2.1f)) { A->SlamDown(nullptr, 0.f, 0.f); A->LaunchCharacter(FRotator(0.f, GQa.StartYaw, 0.f).Vector() * -600.f + FVector(0, 0, 350.f), true, true); }
		}
		if (At(0.6f + (bSwing ? 0.45f : 0.5f))) Shot(S + TEXT("_a"));
		if (At(bSwing ? 1.45f : 1.5f)) Shot(S + TEXT("_b"));
		LogPose(W, A, S);
	}

	// ======================================================================== the solid sweep
	bool IsCard(const FString& N)
	{
		for (const TCHAR* Bad : { TEXT("Plane"), TEXT("Card"), TEXT("Ray"), TEXT("Fog"), TEXT("Sky"), TEXT("Water"), TEXT("Decal"), TEXT("Ember"), TEXT("Glow"), TEXT("Light"), TEXT("Smoke"), TEXT("Sphere") })
			if (N.Contains(Bad)) return true;
		return false;
	}

	void Collect(UWorld* W)
	{
		const ALGPlayBounds* Bounds = nullptr;
		if (TActorIterator<ALGPlayBounds> It(W); It) Bounds = *It;
		constexpr ECollisionChannel QAChannel = ECC_GameTraceChannel7;
		for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
		{
			UStaticMeshComponent* C = *It;
			if (!C || C->GetWorld() != W || !C->IsRegistered() || !C->IsVisible() || C->bHiddenInGame || !C->GetStaticMesh()) continue;
			const AActor* O = C->GetOwner();
			if (!O || O->IsHidden() || O->IsA<APawn>() || Cast<USkeletalMeshComponent>(C->GetAttachParent())) continue;
			const FString N = C->GetStaticMesh()->GetName();
			if (IsCard(N)) continue;
			bool bSeeThrough = false;
			for (int32 I = 0; I < C->GetNumMaterials(); ++I)
				if (const UMaterialInterface* M = C->GetMaterial(I)) { const EBlendMode B = M->GetBlendMode(); if (B != BLEND_Opaque && B != BLEND_Masked) bSeeThrough = true; }
			if (bSeeThrough) continue;
			UInstancedStaticMeshComponent* ISM = Cast<UInstancedStaticMeshComponent>(C);
			const FBox MeshBox = C->GetStaticMesh()->GetBoundingBox();
			const int32 Count = ISM ? ISM->GetInstanceCount() : 1;
			bool bAny = false;
			for (int32 I = 0; I < Count; ++I)
			{
				FTransform X = C->GetComponentTransform();
				if (ISM && !ISM->GetInstanceTransform(I, X, true)) continue;
				const FBox Box = ISM ? MeshBox.TransformBy(X) : C->Bounds.GetBox();
				const FVector Ext = Box.GetExtent();
				const float Height = static_cast<float>(Ext.Z) * 2.f, Across = static_cast<float>(FMath::Max(Ext.X, Ext.Y));
				const LGCore::PropRules::EKind Kind = LGCore::PropRules::KindOf(TCHAR_TO_UTF8(*N), Height);
				using EK = LGCore::PropRules::EKind;
				const bool bBlocks = C->GetCollisionEnabled() != ECollisionEnabled::NoCollision && C->GetCollisionEnabled() != ECollisionEnabled::PhysicsOnly && C->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block;
				// large (1.2 m across or more, knee high and up) and solid: a rock, cliff, wall, hut or mound, or anything big
				// the level made to stop bodies (not the ground, a tree's crown, grass or cloth)
				const bool bSolidKind = Kind == EK::Solid || Kind == EK::Arch || Kind == EK::Mound;
				if (Across < 60.f || Height < 120.f || !(bSolidKind || (Kind == EK::Other && bBlocks && Height >= 200.f && Across >= 100.f))) continue;
				// in play: inside the play area or within 10 m of it
				if (Bounds && Bounds->OutsideBy(Box.GetCenter()) > 1000.f + Across) continue;
				FQA::FTarget Tg;
				Tg.C = C;
				Tg.Instance = ISM ? I : -1;
				Tg.Box = Box;
				Tg.Mesh = N;
				Tg.Owner = O->GetName();
				Tg.Kind = UTF8_TO_TCHAR(LGCore::PropRules::KindName(Kind));
				Tg.bBlocks = bBlocks;
				const UBodySetup* BS = C->GetBodySetup();
				Tg.bComplex = BS && BS->GetCollisionTraceFlag() == CTF_UseComplexAsSimple;
				GQa.Targets.Add(Tg);
				bAny = true;
			}
			// (a mesh with no collision gets a query-only body on a channel nothing in the game traces, so its drawn
			// triangles can be traced; nothing in play meets it)
			if (bAny && C->GetCollisionEnabled() == ECollisionEnabled::NoCollision)
			{
				C->SetCollisionObjectType(ECC_WorldStatic);
				C->SetCollisionResponseToAllChannels(ECR_Ignore);
				C->SetCollisionResponseToChannel(QAChannel, ECR_Block);
				C->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
				if (ISM) C->RecreatePhysicsState();
				for (FQA::FTarget& Tg : GQa.Targets) if (Tg.C.Get() == C) Tg.bQABody = true;
			}
		}
		UE_LOG(LogLastGod, Log, TEXT("CameraQA: %d large solid meshes to sweep in %s"), GQa.Targets.Num(), *GQa.Map);
	}

	// how far the line A -> B runs inside the drawn mesh C past its first front face (0: it never enters)
	float DrawnDepth(UStaticMeshComponent* C, const FVector& A, const FVector& B)
	{
		const FVector D = (B - A).GetSafeNormal();
		if (D.IsNearlyZero() || !C) return 0.f;
		FCollisionQueryParams P(SCENE_QUERY_STAT(LGQADrawn), true);
		FVector From = A;
		for (int32 I = 0; I < 24; ++I)
		{
			FHitResult H;
			if (!C->LineTraceComponent(H, From, B, P)) return 0.f;
			if (FVector::DotProduct(H.ImpactNormal, D) < -0.02f) return static_cast<float>(FVector::Dist(H.ImpactPoint, B));
			From = H.ImpactPoint + D * 0.6f;
			if (FVector::DotProduct(B - From, D) <= 0.f) return 0.f;
		}
		return 0.f;
	}

	void SweepOne(UWorld* W, ALGCharacter* A, const FQA::FTarget& Tg)
	{
		UStaticMeshComponent* C = Tg.C.Get();
		const UCapsuleComponent* Cap = A->GetCapsuleComponent();
		if (!C || !Cap) return;
		const float R = Cap->GetScaledCapsuleRadius(), Half = Cap->GetScaledCapsuleHalfHeight();
		const FVector Ctr = Tg.Box.GetCenter(), Ext = Tg.Box.GetExtent();
		FCollisionQueryParams GQ(SCENE_QUERY_STAT(LGQAGround), true, A);
		GQ.AddIgnoredComponent(C);
		float Worst = 0.f;
		int32 WorstDir = -1, WorstH = 0, Pens = 0, Tried = 0;
		for (int32 K = 0; K < 8; ++K)
		{
			const FVector Dir = FRotator(0.f, K * 45.f, 0.f).Vector();
			const float Reach = static_cast<float>(FMath::Abs(Dir.X) * Ext.X + FMath::Abs(Dir.Y) * Ext.Y) + R + 30.f;
			FVector S = Ctr + Dir * Reach;
			// the ground he would stand on there (not this mesh)
			FHitResult G;
			if (!W->LineTraceSingleByChannel(G, FVector(S.X, S.Y, Tg.Box.Max.Z + 300.f), FVector(S.X, S.Y, Tg.Box.Min.Z - 1500.f), ECC_Visibility, GQ)) continue;
			const float Feet = static_cast<float>(G.ImpactPoint.Z) + 2.f;
			// (a body standing there must fit under the mesh's top: an overhang over that ground is a roof, not this test)
			if (Feet > Tg.Box.Max.Z - 40.f) continue;
			S.Z = Feet + Half;
			const FVector E(Ctr.X, Ctr.Y, S.Z);
			++Tried;
			FVector Stop = E;
			if (Tg.bBlocks)
			{
				FHitResult H;
				if (C->SweepComponent(H, S, E, FQuat::Identity, FCollisionShape::MakeCapsule(R, Half), Tg.bComplex))
						Stop = H.bStartPenetrating ? S : H.Location;
			}
			const FVector Way = (E - S).GetSafeNormal();
			for (int32 Hh = 0; Hh < 3; ++Hh)
			{
				const float Up = Hh == 0 ? 30.f : Hh == 1 ? 100.f : 165.f;
				const FVector From(S.X, S.Y, Feet + Up), To = FVector(Stop.X, Stop.Y, Feet + Up) + Way * R;
				const float Depth = DrawnDepth(C, From, To);
				if (Depth > 12.f) ++Pens;
				if (Depth > Worst) { Worst = Depth; WorstDir = K * 45; WorstH = static_cast<int32>(Up); }
			}
		}
		GQa.Approaches += Tried;
		const bool bPen = Worst > 12.f;
		if (bPen) { ++GQa.Pens; GQa.PenMeshes.Add(Tg.Mesh); }
		GQa.Rows += FString::Printf(TEXT("{\"map\":\"%s\",\"mesh\":\"%s\",\"owner\":\"%s\",\"instance\":%d,\"kind\":\"%s\",\"blocks_pawn\":%s,\"complex\":%s,\"qa_body\":%s,\"height\":%.0f,\"across\":%.0f,")
			TEXT("\"centre\":%s,\"approaches\":%d,\"penetrating\":%d,\"worst_cm\":%.0f,\"worst_dir\":%d,\"worst_height\":%d,\"pen\":%s}\n"),
			*GQa.Map, *Tg.Mesh, *Tg.Owner, Tg.Instance, *Tg.Kind, Tg.bBlocks ? TEXT("true") : TEXT("false"), Tg.bComplex ? TEXT("true") : TEXT("false"), Tg.bQABody ? TEXT("true") : TEXT("false"),
			Ext.Z * 2.f, FMath::Max(Ext.X, Ext.Y) * 2.f, *V3(Ctr), Tried, Pens, Worst, WorstDir, WorstH, bPen ? TEXT("true") : TEXT("false"));
	}

	void TickSweep(UWorld* W, ALGCharacter* A)
	{
		if (GQa.Phase == 0)
		{
			// (after the camera guard has given the arenas' and the play area's props their collision, SolidifyProps)
			if (GQa.T < 8.f || ALGChapterDirector::PrewarmsPending() > 0) return;
			if (!GQa.bHome) { GQa.Home = A->GetActorLocation(); GQa.HomeYaw = static_cast<float>(A->GetActorRotation().Yaw); GQa.bHome = true; }
			Collect(W);
			GQa.Phase = 1;
			return;
		}
		for (int32 N = 0; N < 25 && GQa.Next < GQa.Targets.Num(); ++N) SweepOne(W, A, GQa.Targets[GQa.Next++]);
		Flush();
		if (GQa.Next >= GQa.Targets.Num())
			Finish(FString::Printf(TEXT("{\"map\":\"%s\",\"meshes\":%d,\"approaches\":%d,\"meshes_penetrated\":%d,\"distinct_meshes_penetrated\":%d}\n"), *GQa.Map, GQa.Targets.Num(), GQa.Approaches, GQa.Pens, GQa.PenMeshes.Num()));
	}

	// ======================================================================== the fall tour (bug 4)
	// Every lethal edge inside the play area (a walkable 3 m cell beside two cells, 6 m, of void or of ground 13 m or more
	// lower), up to five clusters 25 m apart nearest the start, and an edge by each of the chapter's pits ("pits"):
	// Arin stands on it 1.2 s (the deadly-edge warning), hops off, and must die (the lens holding at the edge), come
	// back on the ground he left (by the gap, or at the chapter's checkpoint when it stands within 8 m of it), and walk
	// away. Then a 15 m drop onto open ground (lethal) and a 7 m one (a hard landing that costs health, never a death).
	// lg.FallDeath 2 for the tour: the QA rescue off.
	FVector CellAt(int32 X, int32 Y) { return FVector(GQa.GridMin.X + X * GQa.GridStep, GQa.GridMin.Y + Y * GQa.GridStep, 0.f); }

	void FallGridStart(UWorld* W)
	{
		const ALGPlayBounds* B = ALGPlayBounds::Get(W);
		FBox2D Box(ForceInit);
		if (B && B->HasArea())
			for (const TArray<FVector2D>& Poly : B->GetAreas())
				for (const FVector2D& J : Poly) { const FVector Wp = LG::FromJs(J.X, 0.0, J.Y); Box += FVector2D(Wp.X, Wp.Y); }
		if (!Box.bIsValid) Box = FBox2D(FVector2D(GQa.Home) - FVector2D(6000.f), FVector2D(GQa.Home) + FVector2D(6000.f));
		GQa.GridStep = 300.f;
		while ((Box.GetSize().X / GQa.GridStep + 1) * (Box.GetSize().Y / GQa.GridStep + 1) > 40000.f) GQa.GridStep += 100.f;
		GQa.GridMin = Box.Min;
		GQa.GridW = FMath::CeilToInt32(Box.GetSize().X / GQa.GridStep) + 1;
		GQa.GridH = FMath::CeilToInt32(Box.GetSize().Y / GQa.GridStep) + 1;
		GQa.GridZ.Init(FQA::Outside, GQa.GridW * GQa.GridH);
		GQa.GridNext = 0;
		const double KillCm = B && B->GetKillY() > -1e8 ? B->GetKillY() * 100.0 : -1e9;
		GQa.GridTop = static_cast<float>(GQa.Home.Z) + 15000.f;
		GQa.GridBottom = static_cast<float>(FMath::Max(KillCm - 500.0, GQa.Home.Z - 15000.0));
	}

	bool FallGridScan(UWorld* W, ALGCharacter* A)
	{
		const ALGPlayBounds* B = ALGPlayBounds::Get(W);
		FCollisionQueryParams P(SCENE_QUERY_STAT(LGQAFallGrid), false, A);
		for (int32 N = 0; N < 500 && GQa.GridNext < GQa.GridZ.Num(); ++N, ++GQa.GridNext)
		{
			const int32 X = GQa.GridNext % GQa.GridW, Y = GQa.GridNext / GQa.GridW;
			const FVector C = CellAt(X, Y);
			// (only cells outside the play area are left out: OutsideBy is 0 inside it, never negative, and "> -50" left out
			// every cell, so no chapter's tour found an edge or a pit's rim: "0 lethal edge cells", only the two drops tested)
			if (B && B->HasArea() && B->OutsideBy(C) > 0.f) continue;
			FHitResult H;
			if (!W->LineTraceSingleByChannel(H, FVector(C.X, C.Y, GQa.GridTop), FVector(C.X, C.Y, GQa.GridBottom), ECC_Pawn, P) || Cast<APawn>(H.GetActor())) { GQa.GridZ[GQa.GridNext] = FQA::Void; continue; }
			GQa.GridZ[GQa.GridNext] = H.ImpactNormal.Z > 0.7f ? static_cast<float>(H.ImpactPoint.Z) : FQA::Steep;
		}
		return GQa.GridNext >= GQa.GridZ.Num();
	}

	void FallCases(ALGCharacter* A, ALGChapterDirector* D)
	{
		namespace F = LGCore::Fall;
		auto Z = [](int32 X, int32 Y) { return X < 0 || Y < 0 || X >= GQa.GridW || Y >= GQa.GridH ? FQA::Outside : GQa.GridZ[Y * GQa.GridW + X]; };
		struct FEdge { FVector At; FVector Dir; float Drop; FVector Start; };
		// a walkable cell with two cells (6 m) beyond it on one side that Low calls a drop, and two cells (6 m) behind it of
		// ground at its height: he walks up to the edge from there, as a player reaches it (set on the edge itself, a perch
		// nobody walks to was taken for one, and where he came back was ground with no way off)
		auto FindEdges = [&](TFunctionRef<bool(float, float)> Low)
		{
			TArray<FEdge> Out;
			const int32 DX[4] = { 1, -1, 0, 0 }, DY[4] = { 0, 0, 1, -1 };
			for (int32 Y = 0; Y < GQa.GridH; ++Y)
				for (int32 X = 0; X < GQa.GridW; ++X)
				{
					const float H = Z(X, Y);
					if (H < -1e8f) continue;
					for (int32 K = 0; K < 4; ++K)
					{
						const float N1 = Z(X + DX[K], Y + DY[K]), N2 = Z(X + 2 * DX[K], Y + 2 * DY[K]);
						if (!Low(H, N1) || !Low(H, N2)) continue;
						const float B1 = Z(X - DX[K], Y - DY[K]), B2 = Z(X - 2 * DX[K], Y - 2 * DY[K]);
						if (B1 < -1e8f || B2 < -1e8f || FMath::Abs(B1 - H) > 120.f || FMath::Abs(B2 - B1) > 120.f) continue;
						FVector At = CellAt(X, Y), Start = CellAt(X - DX[K], Y - DY[K]);
						At.Z = H;
						Start.Z = B1;
						Out.Add({ At, FVector(static_cast<float>(DX[K]), static_cast<float>(DY[K]), 0.f), N1 == FQA::Void ? 99.f : (H - N1) / 100.f, Start });
						break;
					}
				}
			return Out;
		};
		TArray<FEdge> All = FindEdges([](float Here, float There) { return There == FQA::Void || (There > -1e8f && There < Here - F::LethalDropM * 100.f); });
		GQa.Edges = All.Num();
		All.Sort([](const FEdge& L, const FEdge& R) { return FVector::Dist2D(L.At, GQa.Home) < FVector::Dist2D(R.At, GQa.Home); });
		const float Half = A->GetCapsuleComponent() ? A->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 96.f;
		auto Standable = [&](const FVector& At) { return !LGSolid::Blocked(A, At + FVector(0.f, 0.f, Half + 3.f)); };
		// the chapter's own pits first: the edge nearest each one's centre within its radius and 15 m
		const TArray<TSharedPtr<FJsonValue>>* Pits = nullptr;
		if (D->GetRoot().IsValid() && D->GetRoot()->TryGetArrayField(TEXT("pits"), Pits))
			for (int32 I = 0; I < Pits->Num(); ++I)
			{
				const TSharedPtr<FJsonObject> O = (*Pits)[I]->AsObject();
				const TArray<TSharedPtr<FJsonValue>>* AtJs = nullptr;
				if (!O || !O->TryGetArrayField(TEXT("at"), AtJs) || AtJs->Num() < 2) continue;
				double R = 10.0, Below = -1e6;
				O->TryGetNumberField(TEXT("r"), R);
				O->TryGetNumberField(TEXT("below"), Below);
				const FVector Ctr = LG::FromJs((*AtJs)[0]->AsNumber(), 0.0, (*AtJs)[1]->AsNumber());
				// (the pit's own rule: its floor under "below"; the edge stands 1.5 m or more over that)
				const float BelowCm = static_cast<float>(Below * 100.0);
				const TArray<FEdge> Rim = FindEdges([BelowCm](float Here, float There) { return Here > BelowCm + 150.f && (There == FQA::Void || (There > -1e8f && There < BelowCm)); });
				const FEdge* Best = nullptr;
				for (const FEdge& E : Rim)
					if (FVector::Dist2D(E.At, Ctr) < R * 100.0 + 1500.0 && Standable(E.At) && Standable(E.Start) && (!Best || FVector::Dist2D(E.At, Ctr) < FVector::Dist2D(Best->At, Ctr))) Best = &E;
				if (Best) GQa.Cases.Add({ FString::Printf(TEXT("pit_%d"), I), TEXT("pit"), Best->At, Best->Dir, Best->Drop, Best->Start });
				else
				{
					// (what the grid saw within the pit's radius: in play or not, its floor, its rim, so a pit with no edge says why)
					int32 Cells = 0, Out = 0, Voids = 0, Steeps = 0, Under = 0, Rims = 0;
					float Lo = 1e9f, Hi = -1e9f;
					for (int32 Y = 0; Y < GQa.GridH; ++Y)
						for (int32 X = 0; X < GQa.GridW; ++X)
						{
							if (FVector::Dist2D(CellAt(X, Y), Ctr) > R * 100.0) continue;
							const float H = Z(X, Y);
							++Cells;
							if (H == FQA::Outside) { ++Out; continue; }
							if (H == FQA::Void) { ++Voids; continue; }
							if (H == FQA::Steep) { ++Steeps; continue; }
							Lo = FMath::Min(Lo, H); Hi = FMath::Max(Hi, H);
							Under += H < BelowCm ? 1 : 0;
							Rims += H > BelowCm + 150.f ? 1 : 0;
						}
					GQa.CaseResults.Add(FString::Printf(TEXT("{\"case\":\"pit_%d\",\"error\":\"no standable edge within %.0f m of the pit\",\"centre\":%s,\"below_m\":%.1f,\"cells\":%d,\"outside_play\":%d,\"void\":%d,\"steep\":%d,\"under_below\":%d,\"rim_cells\":%d,\"lowest_m\":%.1f,\"highest_m\":%.1f,\"rim_edges\":%d}"),
						I, R + 15.0, *V3(Ctr), Below, Cells, Out, Voids, Steeps, Under, Rims, Lo / 100.f, Hi / 100.f, Rim.Num()));
				}
			}
		int32 Taken = 0;
		for (const FEdge& E : All)
		{
			if (Taken >= 5) break;
			if (!Standable(E.At) || !Standable(E.Start) || GQa.Cases.ContainsByPredicate([&E](const FQA::FCase& C) { return FVector::Dist2D(C.Edge, E.At) < 2500.f; })) continue;
			GQa.Cases.Add({ FString::Printf(TEXT("edge_%d"), Taken++), TEXT("edge"), E.At, E.Dir, E.Drop, E.Start });
		}
		FVector Open = GQa.Home;
		Open.Z -= Half;
		GQa.Cases.Add({ TEXT("drop15"), TEXT("drop"), Open, FRotator(0.f, GQa.HomeYaw, 0.f).Vector(), 15.f, Open });
		GQa.Cases.Add({ TEXT("drop7"), TEXT("drop"), Open, FRotator(0.f, GQa.HomeYaw, 0.f).Vector(), 7.f, Open });
		UE_LOG(LogLastGod, Log, TEXT("CameraQA: fall tour, %d grid cells, %d lethal edge cells in play, %d cases"), GQa.GridZ.Num(), GQa.Edges, GQa.Cases.Num());
	}

	void TickFall(UWorld* W, ALGCharacter* A, ALGChapterDirector* D, float Dt)
	{
		namespace F = LGCore::Fall;
		APlayerController* PC = W->GetFirstPlayerController();
		ALGCameraManager* Cam = PC ? Cast<ALGCameraManager>(PC->PlayerCameraManager) : nullptr;
		if (!PC || !Cam) return;
		if (GQa.Phase == 0)
		{
			if (GQa.T < 6.f || ALGChapterDirector::PrewarmsPending() > 0) return;
			// (2: the QA rescue off; a before run's 0, 1.0.48's rescue for everyone, stays)
			if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("lg.FallDeath")); V && V->GetInt() != 0) V->Set(2, ECVF_SetByConsole);
			if (!GQa.bHome) { GQa.Home = A->GetActorLocation(); GQa.HomeYaw = static_cast<float>(A->GetActorRotation().Yaw); GQa.bHome = true; }
			FallGridStart(W);
			GQa.Phase = 1;
			return;
		}
		if (GQa.Phase == 1)
		{
			if (!FallGridScan(W, A)) return;
			FallCases(A, D);
			GQa.Phase = 2;
			GQa.CaseIx = 0;
			GQa.Step = 0;
			GQa.StepT = 0.f;
			return;
		}
		if (GQa.CaseIx >= GQa.Cases.Num())
		{
			Finish(FString::Printf(TEXT("{\"map\":\"%s\",\"grid_cells\":%d,\"grid_step_cm\":%.0f,\"lethal_edge_cells\":%d,\"cases\":[%s]}\n"), *GQa.Map, GQa.GridZ.Num(), GQa.GridStep, GQa.Edges, *FString::Join(GQa.CaseResults, TEXT(","))));
			return;
		}
		const FQA::FCase& C = GQa.Cases[GQa.CaseIx];
		const float Half = A->GetCapsuleComponent() ? A->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 96.f;
		UCharacterMovementComponent* Mv = A->GetCharacterMovement();
		GQa.StepT += Dt;
		auto NextStep = [&]() { ++GQa.Step; GQa.StepT = 0.f; };
		const bool bLethal = C.Kind != TEXT("drop") || C.DropM >= F::LethalDropM;
		switch (GQa.Step)
		{
		case 0: // set on the edge (or on open ground), facing the drop
		{
			if (A->IsFallDying() || Mv->MovementMode == MOVE_None) return; // (a respawn still running)
			D->TourEndScene();
			D->TourClearWave();
			const FRotator Face(0.f, static_cast<float>(C.Dir.Rotation().Yaw), 0.f);
			LGSolid::Place(A, C.Start + FVector(0.f, 0.f, Half + 3.f), &Face, 60.f);
			Mv->StopMovementImmediately();
			A->ForgetFallsForQA();
			PC->SetControlRotation(FRotator(-12.f, static_cast<float>(Face.Yaw), 0.f));
			GQa.Deaths0 = A->FallDeaths;
			GQa.Warns0 = A->GetEdgeWarns();
			GQa.Hard0 = A->HardLandings;
			GQa.Health0 = A->GetHealth() ? A->GetHealth()->GetHealth() : 0.f;
			GQa.DeadAt = -1.f; GQa.LensMove = 0.f; GQa.bHeld = false; GQa.bGap = false; GQa.bRespawned = false; GQa.OnGroundAt = -1.f; GQa.MovedAway = 0.f;
			GQa.bWalkOff = false; GQa.WalkDirs = -1;
			GQa.Why.Reset();
			NextStep();
			return;
		}
		case 1: // 1.2 s on the edge (the last safe ground follows him there; the warning), then off it
			if (GQa.StepT < 1.2f) break;
			if (C.Kind == TEXT("drop")) A->DropForQA(C.DropM);
			else { A->BotMove(FVector2D(0.f, 1.f)); GQa.bWalkOff = true; } // (walked from the cell behind, up to the edge and off it)
			// (-devFallClip: the first case as a clip, a frame every 0.1 s for 3 s)
			GQa.Clip = GQa.CaseIx == 0 && FParse::Param(LGLaunch::Line(), TEXT("devFallClip")) ? 1 : 0;
			NextStep();
			break;
		case 2: // the fall: his death (the lens holds at the edge), or a landing he walks away from
		{
			if (GQa.Clip > 0 && GQa.StepT >= (GQa.Clip - 1) * 0.1f && GQa.Clip <= 30) { Shot(FString::Printf(TEXT("clip_%s_%02d"), *C.Name, GQa.Clip)); ++GQa.Clip; }
			if (A->IsFallDying() && GQa.DeadAt < 0.f)
			{
				GQa.DeadAt = GQa.StepT;
				GQa.Why = A->FallWhy;
				GQa.bGap = A->HasFallGap();
				GQa.GapAt = A->GetFallGapAt();
			}
			if (GQa.DeadAt >= 0.f)
			{
				const float Since = GQa.StepT - GQa.DeadAt;
				if (Since >= 0.1f && GQa.LensAtDeath.IsZero()) GQa.LensAtDeath = Cam->GetCameraLocation();
				// (only while he is dying: a slow frame (the clip's shots) can bring the respawn inside the window, and the cut to
				// it under the black is not the lens failing to hold; the Rimegorge's pit_0 r12)
				if (Since >= 0.1f && Since <= 0.95f && A->IsFallDying()) { GQa.LensMove = FMath::Max(GQa.LensMove, static_cast<float>(FVector::Dist(Cam->GetCameraLocation(), GQa.LensAtDeath))); GQa.bHeld |= Cam->IsHoldingFall(); }
				if (Since > 0.4f && Since - Dt <= 0.4f) Shot(C.Name + TEXT("_falling"));
				if (Since > 0.9f && Since - Dt <= 0.9f) Shot(C.Name + TEXT("_watch"));
				// (the defeat at 1.6 s, the bots' respawn 2.6 s after it: on his feet again)
				if (!A->IsFallDying() && Mv->MovementMode != MOVE_None && Since > 2.f) { GQa.bRespawned = true; GQa.Respawned = A->GetActorLocation(); GQa.LensAtDeath = FVector::ZeroVector; NextStep(); }
				else if (Since > 12.f) NextStep(); // (no respawn: a softlock)
			}
			else if (!bLethal && GQa.StepT > 0.5f && Mv->IsMovingOnGround()) { GQa.Respawned = A->GetActorLocation(); NextStep(); }
			// (an edge or a pit: the push off was short of the drop (the Rimegorge's pit_0 and edge_0 landed on the lip, 1.9 m
			// on): he walks on toward it, as a player does, until he leaves the ground)
			else if (bLethal && C.Kind != TEXT("drop") && !A->IsFallDying() && GQa.StepT > 0.4f && Mv->IsMovingOnGround() && !GQa.bWalkOff) { A->BotMove(FVector2D(0.f, 1.f)); GQa.bWalkOff = true; }
			// (and keeps walking: a step down by the lip is no fall (Chapter IV's edge_1 stopped on it when the walk was let go at
			// the first moment in the air); his death lets go of it, as a player's hands come off the stick)
			else if (GQa.StepT > 8.f) NextStep();
			break;
		}
		case 3: // on his feet: then he walks away from the gap (backwards, 1.2 s)
			if (GQa.OnGroundAt < 0.f && Mv->IsMovingOnGround()) { GQa.OnGroundAt = GQa.StepT; GQa.MoveFrom = A->GetActorLocation(); }
			if (GQa.OnGroundAt >= 0.f && GQa.StepT - GQa.OnGroundAt > 0.6f && GQa.StepT - GQa.OnGroundAt - Dt <= 0.6f)
			{
				Shot(C.Name + (bLethal ? TEXT("_respawn") : TEXT("_landed")));
				// (where a player would walk: of the eight headings with 3 m of ground at his own height inside the play area and
				// nothing in the way, the one most away from the gap. Straight back off a narrow Rimegorge ledge walked him off
				// another drop or out of the play area. None at all is a trap: the gate fails it)
				const FVector P0 = A->GetActorLocation(), Away = -C.Dir.GetSafeNormal2D();
				const ALGPlayBounds* B = ALGPlayBounds::Get(W);
				FCollisionQueryParams GQ(SCENE_QUERY_STAT(LGQAWalkAway), false, A);
				float BestDot = -2.f, BestYaw = static_cast<float>(PC->GetControlRotation().Yaw) + 180.f;
				GQa.WalkDirs = 0;
				for (int32 K = 0; K < 8; ++K)
				{
					const FVector H = FRotator(0.f, K * 45.f, 0.f).Vector();
					bool bOk = true;
					FVector Prev = P0;
					for (const float Dcm : { 100.f, 200.f, 300.f })
					{
						FVector Q = P0 + H * Dcm;
						FHitResult G;
						if (!W->LineTraceSingleByChannel(G, Q + FVector(0.f, 0.f, 150.f), Q - FVector(0.f, 0.f, Half + 150.f), ECC_Pawn, GQ) || G.ImpactNormal.Z < 0.7f
							|| FMath::Abs(G.ImpactPoint.Z + Half - P0.Z) > 120.f || (B && B->HasArea() && B->OutsideBy(Q) > 0.f)) { bOk = false; break; }
						Q.Z = G.ImpactPoint.Z + Half + 4.f;
						if (!LGSolid::PathClear(A, Prev, Q)) { bOk = false; break; }
						Prev = Q;
					}
					if (!bOk) continue;
					++GQa.WalkDirs;
					const float Dot = Away.IsNearlyZero() ? 0.f : static_cast<float>(FVector::DotProduct(H, Away));
					if (Dot > BestDot) { BestDot = Dot; BestYaw = K * 45.f; }
				}
				PC->SetControlRotation(FRotator(-12.f, BestYaw, 0.f));
				A->BotMove(FVector2D(0.f, 1.f));
			}
			// (the walk stops at the 3 m of ground it was given)
			if (GQa.OnGroundAt >= 0.f && GQa.StepT - GQa.OnGroundAt > 0.6f && FVector::Dist2D(A->GetActorLocation(), GQa.MoveFrom) >= 300.f) A->BotMove(FVector2D::ZeroVector);
			if (GQa.OnGroundAt >= 0.f && GQa.StepT - GQa.OnGroundAt > 1.8f)
			{
				A->BotMove(FVector2D::ZeroVector);
				GQa.MovedAway = static_cast<float>(FVector::Dist2D(A->GetActorLocation(), GQa.MoveFrom)) / 100.f;
				NextStep();
			}
			else if (GQa.StepT > 6.f) NextStep();
			break;
		case 4:
		{
			const float Hp = A->GetHealth() ? A->GetHealth()->GetHealth() : 0.f, Max = A->GetHealth() ? A->GetHealth()->GetMaxHealth() : 0.f;
			GQa.CaseResults.Add(FString::Printf(TEXT("{\"case\":\"%s\",\"kind\":\"%s\",\"edge\":%s,\"drop_m\":%.1f,\"lethal_expected\":%s,\"died\":%s,\"why\":\"%s\",\"died_after_s\":%.2f,")
				TEXT("\"lens_held\":%s,\"lens_moved_cm\":%.1f,\"warned\":%s,\"respawned\":%s,\"at\":%s,\"to_edge_m\":%.1f,\"to_gap_spot_m\":%.1f,\"to_start_m\":%.1f,\"edge_to_start_m\":%.1f,\"dz_m\":%.1f,")
				TEXT("\"moved_away_m\":%.2f,\"walk_dirs\":%d,\"on_ground\":%s,\"health\":%.0f,\"health_before\":%.0f,\"max_health\":%.0f,\"hard_landings\":%d,\"land_damage\":%.0f,\"land_drop_m\":%.1f,\"cinematic\":%s,\"beat\":\"%s\"}"),
				*C.Name, *C.Kind, *V3(C.Edge), C.DropM, bLethal ? TEXT("true") : TEXT("false"), A->FallDeaths > GQa.Deaths0 ? TEXT("true") : TEXT("false"), *GQa.Why, GQa.DeadAt,
				GQa.bHeld ? TEXT("true") : TEXT("false"), GQa.LensMove, A->GetEdgeWarns() > GQa.Warns0 ? TEXT("true") : TEXT("false"), GQa.bRespawned ? TEXT("true") : TEXT("false"), *V3(GQa.Respawned),
				FVector::Dist2D(GQa.Respawned, C.Edge) / 100.f, GQa.bGap ? FVector::Dist2D(GQa.Respawned, GQa.GapAt) / 100.f : -1.f, FVector::Dist2D(GQa.Respawned, GQa.Home) / 100.f, FVector::Dist2D(C.Edge, GQa.Home) / 100.f,
				(GQa.Respawned.Z - Half - C.Edge.Z) / 100.f, GQa.MovedAway, GQa.WalkDirs, Mv->IsMovingOnGround() ? TEXT("true") : TEXT("false"), Hp, GQa.Health0, Max, A->HardLandings - GQa.Hard0, A->LastLandDamage, A->LastLandDrop,
				A->IsCinematic() ? TEXT("true") : TEXT("false"), *D->GetBeatId()));
			Flush();
			++GQa.CaseIx;
			GQa.Step = 0;
			GQa.StepT = 0.f;
			return;
		}
		default: break;
		}
		if (GQa.Step >= 2)
			GQa.Rows += FString::Printf(TEXT("{\"map\":\"%s\",\"case\":\"%s\",\"step\":%d,\"t\":%.3f,\"st\":%.3f,\"at\":%s,\"vz\":%.0f,\"mode\":%d,\"dying\":%s,\"lens\":%s,\"hold\":%s,\"fade\":%.2f}\n"),
				*GQa.Map, *C.Name, GQa.Step, GQa.T, GQa.StepT, *V3(A->GetActorLocation()), Mv->Velocity.Z, static_cast<int32>(Mv->MovementMode), A->IsFallDying() ? TEXT("true") : TEXT("false"),
				*V3(Cam->GetCameraLocation()), Cam->IsHoldingFall() ? TEXT("true") : TEXT("false"), Cam->FadeAmount);
	}
}

namespace LGCameraQAImpl
{
	bool ActiveImpl() { Read(); return GQa.Jobs.Num() > 0; }

	void TickImpl(ALGChapterDirector* D, float Dt)
	{
	Read();
	if (GQa.Mode == EMode::None || GQa.bDone || !D) return;
	UWorld* W = D->GetWorld();
	ALGCharacter* A = W ? Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(W, 0)) : nullptr;
	if (!A) return;
	if (GQa.Map.IsEmpty()) GQa.Map = FString::Printf(TEXT("%s-ch%d"), *FPaths::GetBaseFilename(W->GetMapName()).Replace(TEXT("UEDPIE_0_"), TEXT("")), D->GetChapter());
	GQa.T += Dt;
	++GQa.Frames;
	// (a scene the chapter starts on its own is ended: the tours look at play)
	if (D->InCutscene() && GQa.T > 6.f) D->TourEndScene();
	if (GQa.Mode == EMode::Eye) TickEye(W, A, D, Dt);
	else if (GQa.Mode == EMode::Solid) TickSolid(W, A, D, Dt);
	else if (GQa.Mode == EMode::Air) TickAir(W, A, D, Dt);
	else if (GQa.Mode == EMode::Fall) TickFall(W, A, D, Dt);
	else TickSweep(W, A);
	if (GQa.Rows.Len() > 200000) Flush();
	// (a tour that has not finished in 6 minutes writes what it has and quits)
	if (!GQa.bDone && GQa.Mode != EMode::None && GQa.T > 300.f * GQa.Jobs.Num()) { Finish(FString::Printf(TEXT("{\"map\":\"%s\",\"timeout\":true}\n"), *GQa.Map)); GQa.bDone = true; FGenericPlatformMisc::RequestExit(false); }
	}
}

// each foe within 8 m of the lens, whatever pose he is in: <id>:<x>,<y>,<feet>,<top>,<how>,<cm>. how: d dead, b a boss, g a giant,
// k the one he is locked on to, h put away by the rig, - none of them; cm: from the lens to his body's own surface (LGUE3::BodyCm;
// under 0: the lens is inside him; -: over 2.5 m off). A chapter bot's run (-devChapterBot=<dir>) also gets a still in <dir>/foes/
// in play as a living man comes to take a third of the picture and as one is put away, two a second at most: the stills taken
// once a second miss a man who is there for half a one
void LGCameraQA::Foes(const ALGCharacter* Arin, const FMinimalViewInfo& View)
{
	if (!Arin || !Arin->GetWorld()) return;
	const FVector Lens = View.Location;
	// how much of the picture a body takes (percent): a grid of rays through the frame against his capsules, drawn or put away
	float Aspect = 16.f / 9.f;
	if (GEngine && GEngine->GameViewport)
	{
		FVector2D Size;
		GEngine->GameViewport->GetViewportSize(Size);
		if (Size.X > 1.f && Size.Y > 1.f) Aspect = Size.X / Size.Y;
	}
	const FRotationMatrix Axes(View.Rotation);
	const double TanH = FMath::Tan(FMath::DegreesToRadians(View.FOV) * 0.5), TanV = TanH / Aspect;
	auto Fill = [&](const ALGEnemy* E)
	{
		TArray<LGUE3::FCapsule> Caps;
		if (E->GetMesh() && E->GetMesh()->GetSkeletalMeshAsset()) LGUE3::BodyCapsules(E, Caps, false, 1.f, E->GetMesh());
		constexpr int32 NX = 32, NY = 15;
		int32 Hit = 0;
		if (Caps.Num())
			for (int32 X = 0; X < NX; ++X)
				for (int32 Y = 0; Y < NY; ++Y)
				{
					const FVector Dir = Axes.GetScaledAxis(EAxis::X) + Axes.GetScaledAxis(EAxis::Y) * ((X + 0.5) / NX * 2.0 - 1.0) * TanH + Axes.GetScaledAxis(EAxis::Z) * ((Y + 0.5) / NY * 2.0 - 1.0) * TanV;
					Hit += LGUE3::SegmentBlocked(Lens, Lens + Dir * 400.0, Caps, 0.f) ? 1 : 0;
				}
		return 100 * Hit / (NX * NY);
	};
	FString Row;
	int32 N = 0, Most = 0, Away = 0;
	for (TActorIterator<ALGEnemy> It(Arin->GetWorld()); It; ++It)
	{
		const ALGEnemy* E = *It;
		if (!E || E->IsHidden()) continue;
		const FVector P = E->GetActorLocation();
		const double Off = FVector::Dist2D(P, Lens);
		if (Off > 800.0) continue;
		const float Feet = E->GetFeetZ();
		FString How;
		if (E->IsDead()) How += TEXT("d");
		if (E->IsBoss()) How += TEXT("b");
		if (E->IsBoss() && E->IsGiant()) How += TEXT("g");
		if (Arin->GetLockTarget() == E) How += TEXT("k");
		if (E->GetMesh() && LGUE3::PutAway(E)) How += TEXT("h");
		const float Cm = Off < 250.0 ? LGUE3::BodyCm(E, Lens) : 1000.f;
		const int32 Part = Off < 300.0 ? Fill(E) : 0;
		Row += FString::Printf(TEXT(" %u:%.0f,%.0f,%.0f,%.0f,%s,%s,%d"), E->GetUniqueID(), P.X, P.Y, Feet, Feet + E->GetBodyHeight() * 100.f, How.IsEmpty() ? TEXT("-") : *How, Cm < 500.f ? *FString::Printf(TEXT("%.0f"), Cm) : TEXT("-"), Part);
		++N;
		if (E->IsDead()) continue;
		if (E->GetMesh() && LGUE3::PutAway(E)) ++Away; else Most = FMath::Max(Most, Part);
	}
	if (N) UE_LOG(LogLastGod, Log, TEXT("CamFoes f=%llu fov=%.1f n=%d%s"), static_cast<unsigned long long>(GFrameCounter), View.FOV, N, *Row);
	static FString Bot;
	static const bool bBot = FParse::Value(LGLaunch::Line(), TEXT("devChapterBot="), Bot) && IFileManager::Get().MakeDirectory(*FPaths::Combine(Bot, TEXT("foes")), true);
	static double Last = -1.0;
	const double Now = Arin->GetWorld()->GetTimeSeconds();
	if (!bBot || Arin->IsCinematic() || (Most < 33 && Away == 0) || FMath::Abs(Now - Last) < 0.5 || FScreenshotRequest::IsScreenshotRequested()) return;
	Last = Now;
	FScreenshotRequest::RequestScreenshot(FPaths::Combine(Bot, TEXT("foes"), FString::Printf(TEXT("t%07.2f-f%llu-fills%02d-away%d.png"), Now, static_cast<unsigned long long>(GFrameCounter), Most, Away)), true, false);
}

bool LGCameraQA::Active() { return LGCameraQAImpl::ActiveImpl(); }
void LGCameraQA::Tick(ALGChapterDirector* D, float Dt) { LGCameraQAImpl::TickImpl(D, Dt); }
#else
bool LGCameraQA::Active() { return false; }
void LGCameraQA::Tick(ALGChapterDirector*, float) {}
void LGCameraQA::Foes(const ALGCharacter*, const FMinimalViewInfo&) {}
#endif
