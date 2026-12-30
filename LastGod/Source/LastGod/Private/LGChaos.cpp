// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// QA: the chaos run and its incident watch (LGChaos.h)
#include "LGChaos.h"

#include "LastGod.h"
#include "LGChapter.h"
#include "LGCharacter.h"
#include "LGCore/LGPropRules.h"
#include "LGCore/LGRules.h"
#include "LGEnemy.h"
#include "LGGameMode.h"
#include "LGGameplay.h"
#include "LGHUD.h"
#include "LGHealthComponent.h"
#include "LGPlayBounds.h"
#include "LGTypes.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PhysicsEngine/BodySetup.h"
#include "UObject/UObjectIterator.h"
#include "UnrealClient.h"

#if !UE_BUILD_SHIPPING
// what the run needs of the game mode's own (LGGameMode.h names it a friend)
struct FLGChaosAccess
{
	static ALGCharacter* Arin(const ALGGameMode* M) { return M->GetArin(); }
	static void Place(ALGGameMode* M, double JsX, double JsZ, double JsYaw) { M->PlaceArin(JsX, JsZ, JsYaw); }
	static void ClearFoes(ALGGameMode* M) { M->ClearFoes(); }
	static const TArray<TObjectPtr<ALGEnemy>>& Foes(const ALGGameMode* M) { return M->Foes; }
};

namespace
{
	using EKind = LGCore::PropRules::EKind;
	// a channel nothing in the game traces: scenery that has no collision gets a query-only body on it for the run, so its
	// drawn triangles can be traced without a body, the lens or a gameplay trace meeting anything new
	constexpr ECollisionChannel QAChannel = ECC_GameTraceChannel7;
	constexpr float DepthCm = 2.f;

	struct FScenery
	{
		TWeakObjectPtr<UStaticMeshComponent> C;
		FString Mesh, Owner;
		EKind Kind = EKind::Other;
		// a body must not be inside it (solid scenery, a mound, a wall with a doorway, or anything that blocks bodies)
		bool bMustStop = false;
		// drawn and opaque: the lens must not be behind it
		bool bHidesView = true;
		FBox Box;
	};

	struct FIncident
	{
		FString Kind, Mesh, Owner, Doing, Shot;
		FVector At = FVector::ZeroVector, Cam = FVector::ZeroVector;
		FRotator Rot = FRotator::ZeroRotator, Ctl = FRotator::ZeroRotator, CamRot = FRotator::ZeroRotator;
		float Depth = 0.f, T = 0.f;
		int32 Count = 1;
		TArray<FVector> Trail;
	};

	enum class EAct : uint8 { Idle, RunAt, RollAt, SideAt, JumpAt, AttackAt, BackInto, Strafe, Wedge, Spin, Wander, Leap, Pull, Fire, Guard, Fight, Count };
	const TCHAR* ActName(EAct A)
	{
		static const TCHAR* Names[] = { TEXT("idle"), TEXT("run_at"), TEXT("roll_at"), TEXT("sidestep_at"), TEXT("jump_at"), TEXT("attack_at"), TEXT("back_into"), TEXT("strafe"), TEXT("wedge"),
			TEXT("spin_camera"), TEXT("wander"), TEXT("leap"), TEXT("pull"), TEXT("fire"), TEXT("guard"), TEXT("fight") };
		return Names[static_cast<int32>(A)];
	}

	FString Js(const FString& S) { return S.Replace(TEXT("\\"), TEXT("/")).Replace(TEXT("\""), TEXT("'")); }
	FString V3(const FVector& V) { return FString::Printf(TEXT("[%.1f,%.1f,%.1f]"), V.X, V.Y, V.Z); }
	FString R3(const FRotator& R) { return FString::Printf(TEXT("[%.1f,%.1f,%.1f]"), R.Pitch, R.Yaw, R.Roll); }

	class FRun
	{
	public:
		FString Dir, Map, RevisitFile;
		int32 Seed = 1, Chapter = 1;
		float Minutes = 20.f;
		bool bDrive = false, bRevisit = false, bWalk = false;
		FRandomStream Rng;

		// ---- the watch ----
		TArray<FScenery> Scenery;
		TSet<TWeakObjectPtr<UStaticMeshComponent>> Seen;
		TArray<FIncident> Incidents;
		TMap<FString, int32> Known;
		TMap<FString, float> Held;
		TArray<FVector> Trail;
		TSet<FIntPoint> Cells;
		float T = 0.f, ScanAt = 0.f, TrailAt = 0.f, CheckAt = 0.f, ShotAt = 0.f, StuckT = 0.f, Travelled = 0.f;
		// seconds since the driver last put Arin somewhere: nothing is an incident in the first one (he is set down, the lens
		// swings round to him)
		float SincePlaced = 0.f;
		FVector Prev = FVector::ZeroVector, StuckFrom = FVector::ZeroVector;
		bool bHavePrev = false, bTeleported = true, bStarted = false, bWritten = false;
		int32 Shots = 0, QABodies = 0, Unsinks = 0, Rescues = 0, FallBacks = 0, Frames = 0;
		FString Doing = TEXT("-");

		// ---- the driver ----
		EAct Act = EAct::Idle;
		float ActLeft = 0.f, EpisodeLeft = 0.f, SubAt = 0.f, LookAt = 0.f, SpinYaw = 0.f, SpinPitch = 0.f, HealAt = 0.f, Slow = 0.f;
		FVector Target = FVector::ZeroVector;
		bool bHaveTarget = false, bSprint = false;
		FVector2D Stick = FVector2D::ZeroVector;
		float WantYaw = 0.f;
		int32 Episodes = 0, Acts = 0, FoesSpawned = 0, Placed = 0;
		TMap<FString, int32> ActCounts;

		// ---- revisit ----
		struct FSpot { FString Kind; FVector At; FRotator Rot, Ctl; };
		TArray<FSpot> Spots;
		int32 SpotIndex = -1;
		float SpotT = 0.f;

		FString Stem() const { return FString::Printf(TEXT("%s-s%d"), *Map, Seed); }

		// ---------------- geometry ----------------
		// front faces of C crossed going from A to B (a face whose normal looks back along the way); Last: how far before B
		// the last of them lies
		static int32 Fronts(UStaticMeshComponent* C, const FVector& A, const FVector& B, float* Last = nullptr)
		{
			const FVector D = (B - A).GetSafeNormal();
			if (D.IsNearlyZero()) return 0;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(LGChaosTrace), true);
			FVector From = A;
			int32 N = 0;
			for (int32 I = 0; I < 16; ++I)
			{
				FHitResult H;
				if (!C->LineTraceComponent(H, From, B, Q)) break;
				if (FVector::DotProduct(H.ImpactNormal, D) < -0.02f) { ++N; if (Last) *Last = static_cast<float>(FVector::Dist(H.ImpactPoint, B)); }
				From = H.ImpactPoint + D * 0.6f;
				if (FVector::DotProduct(B - From, D) <= 0.f) break;
			}
			return N;
		}
		// how many more surfaces of C a ray coming in along -Dir enters than leaves before it reaches S: 1 and up inside
		static int32 Winding(UStaticMeshComponent* C, const FVector& S, const FVector& OutDir, float Far, float* Nearest = nullptr)
		{
			const FVector F = S + OutDir * Far;
			return Fronts(C, F, S, Nearest) - Fronts(C, S, F);
		}
		// S inside the drawn shape of this scenery: surfaces above it and on three of its four sides; Depth: to the nearest
		bool Inside(const FScenery& Sc, const FVector& S, float& Depth) const
		{
			UStaticMeshComponent* C = Sc.C.Get();
			if (!C || !Sc.Box.IsInsideOrOn(S)) return false;
			float Near = 0.f, Best = 1e9f;
			if (Winding(C, S, FVector::UpVector, static_cast<float>(Sc.Box.Max.Z - S.Z) + 60.f, &Near) < 1) return false;
			Best = Near;
			int32 Sides = 0;
			for (const FVector& D : { FVector(1, 0, 0), FVector(-1, 0, 0), FVector(0, 1, 0), FVector(0, -1, 0) })
			{
				const double Reach = D.X > 0 ? Sc.Box.Max.X - S.X : D.X < 0 ? S.X - Sc.Box.Min.X : D.Y > 0 ? Sc.Box.Max.Y - S.Y : S.Y - Sc.Box.Min.Y;
				if (Winding(C, S, D, static_cast<float>(Reach) + 60.f, &Near) >= 1) { ++Sides; Best = FMath::Min(Best, Near); }
			}
			if (Sides < 3) return false;
			Depth = Best;
			return true;
		}

		void Scan(UWorld* W, const ALGPlayBounds* Bounds)
		{
			int32 Added = 0;
			for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
			{
				UStaticMeshComponent* C = *It;
				if (!C || C->GetWorld() != W || !C->IsRegistered() || !C->IsVisible() || C->bHiddenInGame || !C->GetStaticMesh() || Seen.Contains(C)) continue;
				const AActor* O = C->GetOwner();
				// the level's scenery and the props the play area and the arenas spawn; never a body's parts or a gameplay actor
				if (!O || O->IsHidden() || !O->IsA<AStaticMeshActor>() || C->IsA<UInstancedStaticMeshComponent>() || Cast<USkeletalMeshComponent>(C->GetAttachParent())) continue;
				Seen.Add(C);
				if (C->Bounds.SphereRadius < 35.f || !C->GetBodySetup()) continue;
				const FString N = C->GetStaticMesh()->GetName();
				bool bSkip = false;
				for (const TCHAR* Bad : { TEXT("Plane"), TEXT("Card"), TEXT("Ray"), TEXT("Fog"), TEXT("Sky"), TEXT("Water"), TEXT("Decal"), TEXT("Ember"), TEXT("Glow"), TEXT("Light"), TEXT("Smoke"), TEXT("Sphere") })
					if (N.Contains(Bad)) { bSkip = true; break; }
				for (int32 I = 0; I < C->GetNumMaterials() && !bSkip; ++I)
					if (const UMaterialInterface* M = C->GetMaterial(I)) { const EBlendMode B = M->GetBlendMode(); if (B != BLEND_Opaque && B != BLEND_Masked) bSkip = true; }
				if (bSkip) continue;
				FScenery Sc;
				Sc.C = C;
				Sc.Mesh = N;
				Sc.Owner = O->GetName();
				Sc.Box = C->Bounds.GetBox();
				const float Height = static_cast<float>(C->Bounds.BoxExtent.Z) * 2.f;
				Sc.Kind = LGCore::PropRules::KindOf(TCHAR_TO_UTF8(*N), Height);
				const ECollisionEnabled::Type En = C->GetCollisionEnabled();
				const bool bBlocks = (En == ECollisionEnabled::QueryAndPhysics || En == ECollisionEnabled::QueryOnly) && C->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block;
				Sc.bMustStop = Sc.Kind == EKind::Solid || Sc.Kind == EKind::Mound || Sc.Kind == EKind::Arch || ((Sc.Kind == EKind::Other || Sc.Kind == EKind::Low) && bBlocks && Height >= LGCore::PropRules::MinSolidHeightCm);
				// (a tree's crown is no wall: only the hull round its trunk is asked anything, by the collision checks)
				Sc.bHidesView = Sc.Kind != EKind::Soft && Sc.Kind != EKind::Tree;
				// (only the driver's run changes anything: with the story playing, a scene's own pass over the collision-less
				// props must find them as they are)
				if (En == ECollisionEnabled::NoCollision)
				{
					if (!bDrive) continue;
					C->SetCollisionObjectType(ECC_WorldStatic);
					C->SetCollisionResponseToAllChannels(ECR_Ignore);
					C->SetCollisionResponseToChannel(QAChannel, ECR_Block);
					C->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
					++QABodies;
				}
				Scenery.Add(Sc);
				++Added;
			}
			if (Added) UE_LOG(LogLastGod, Log, TEXT("Chaos: %d pieces of scenery watched (%d more; %d given a query-only body for the run)"), Scenery.Num(), Added, QABodies);
		}

		// ---------------- incidents ----------------
		bool Sustained(const FString& Key, bool bNow, float Dt, float Need)
		{
			float& H = Held.FindOrAdd(Key);
			H = bNow ? H + Dt : 0.f;
			return H >= Need;
		}

		void Report(ALGCharacter* A, const FString& Kind, const FScenery* Sc, float Depth, const FVector* AtOverride = nullptr)
		{
			const FVector At = AtOverride ? *AtOverride : A->GetActorLocation();
			const FString Mesh = Sc ? Sc->Mesh : FString(TEXT("-"));
			const FString Key = FString::Printf(TEXT("%s|%s|%s|%d|%d"), *Kind, *Mesh, Sc ? *Sc->Owner : TEXT("-"), FMath::FloorToInt32(At.X / 200.0), FMath::FloorToInt32(At.Y / 200.0));
			if (const int32* Old = Known.Find(Key))
			{
				FIncident& I = Incidents[*Old];
				++I.Count;
				I.Depth = FMath::Max(I.Depth, Depth);
				return;
			}
			FIncident I;
			I.Kind = Kind;
			I.Mesh = Mesh;
			I.Owner = Sc ? Sc->Owner : FString(TEXT("-"));
			I.Doing = Doing;
			I.At = At;
			I.Rot = A->GetActorRotation();
			I.Ctl = A->GetControlRotation();
			I.Depth = Depth;
			I.T = T;
			I.Trail = Trail;
			if (const APlayerController* PC = Cast<APlayerController>(A->GetController()); PC && PC->PlayerCameraManager)
			{
				I.Cam = PC->PlayerCameraManager->GetCameraLocation();
				I.CamRot = PC->PlayerCameraManager->GetCameraRotation();
			}
			if (FApp::CanEverRender() && Shots < 80 && T - ShotAt > 0.75f)
			{
				I.Shot = FString::Printf(TEXT("shots/%s-%03d-%s.png"), *Stem(), Incidents.Num(), *Kind);
				FScreenshotRequest::RequestScreenshot(FPaths::Combine(Dir, I.Shot), false, false);
				ShotAt = T;
				++Shots;
			}
			Known.Add(Key, Incidents.Add(I));
			UE_LOG(LogLastGod, Log, TEXT("Chaos incident %d: %s %s (%s) %.1f cm at %s while %s"), Incidents.Num(), *Kind, *Mesh, *I.Owner, Depth, *At.ToCompactString(), *Doing);
			// (a line at once: a crash keeps what was found)
			FFileHelper::SaveStringToFile(Line(I) + TEXT("\n"), *FPaths::Combine(Dir, FString::Printf(TEXT("incidents-%s.jsonl"), *Stem())), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
		}

		FString Line(const FIncident& I) const
		{
			FString Tr;
			for (int32 K = 0; K < I.Trail.Num(); K += 3) Tr += (K ? TEXT(",") : TEXT("")) + V3(I.Trail[K]);
			return FString::Printf(TEXT("{\"map\":\"%s\",\"chapter\":%d,\"seed\":%d,\"t\":%.1f,\"kind\":\"%s\",\"mesh\":\"%s\",\"actor\":\"%s\",\"depth_cm\":%.1f,\"count\":%d,\"at\":%s,\"rot\":%s,\"control\":%s,\"camera\":%s,\"camera_rot\":%s,\"doing\":\"%s\",\"shot\":\"%s\",\"trail\":[%s]}"),
				*Map, Chapter, Seed, I.T, *I.Kind, *Js(I.Mesh), *Js(I.Owner), I.Depth, I.Count, *V3(I.At), *R3(I.Rot), *R3(I.Ctl), *V3(I.Cam), *R3(I.CamRot), *Js(I.Doing), *Js(I.Shot), *Tr);
		}

		void Watch(ALGGameMode* Mode, ALGCharacter* A, float Dt)
		{
			UWorld* W = Mode->GetWorld();
			const ALGPlayBounds* Bounds = ALGPlayBounds::Get(W);
			const UCapsuleComponent* Cap = A->GetCapsuleComponent();
			const float Rad = Cap->GetScaledCapsuleRadius(), Half = Cap->GetScaledCapsuleHalfHeight();
			const FVector P = A->GetActorLocation();
			if ((ScanAt -= Dt) <= 0.f) { ScanAt = 5.f; Scan(W, Bounds); }
			if ((TrailAt -= Dt) <= 0.f) { TrailAt = 0.1f; Trail.Add(P); if (Trail.Num() > 30) Trail.RemoveAt(0); }
			SincePlaced = bTeleported ? 0.f : SincePlaced + Dt;
			const bool bBusy = A->IsCinematic() || A->IsMenuOpen() || !A->GetCharacterMovement() || A->GetCharacterMovement()->MovementMode == MOVE_None || (bDrive && SincePlaced < 1.f);
			const bool bJumped = bTeleported || !bHavePrev || FVector::Dist(P, Prev) > 400.f;
			if (!bJumped) { Travelled += static_cast<float>(FVector::Dist2D(P, Prev)); Cells.Add(FIntPoint(FMath::FloorToInt32(P.X / 400.0), FMath::FloorToInt32(P.Y / 400.0))); }

			// the scenery about him
			TArray<const FScenery*> Near;
			const FBox Body = FBox::BuildAABB(P, FVector(Rad + 30.f, Rad + 30.f, Half + 30.f));
			for (const FScenery& Sc : Scenery)
				if (Sc.C.IsValid() && Sc.Box.Intersect(Body)) Near.Add(&Sc);

			// 1. through a drawn surface in one step
			if (!bJumped && !bBusy && FVector::DistSquared(P, Prev) > 1.f)
				for (const FScenery* Sc : Near)
					if (Sc->bMustStop && Fronts(Sc->C.Get(), Prev, P) > 0) { Report(A, TEXT("pawn_through"), Sc, Rad); break; }

			const bool bCheck = (CheckAt -= Dt) <= 0.f;
			if (bCheck) CheckAt = 1.f / 15.f;
			const float CheckDt = 1.f / 15.f;
			if (bCheck && !bBusy)
			{
				// 2. drawn triangles inside his capsule: rays from his axis out to the capsule's own surface (a face met short
				// of it stands inside him by the rest), at knee, belt and shoulder, and over his head
				const FScenery* Worst = nullptr;
				float WorstDepth = 0.f;
				for (const FScenery* Sc : Near)
				{
					if (!Sc->bMustStop) continue;
					UStaticMeshComponent* C = Sc->C.Get();
					FCollisionQueryParams Q(SCENE_QUERY_STAT(LGChaosBody), true);
					float D = 0.f;
					float In = 0.f;
					if (Inside(*Sc, P, In)) D = Rad + In;
					else
					{
						auto Ray = [&](const FVector& From, const FVector& Dirn)
						{
							FHitResult H;
							if (C->LineTraceComponent(H, From, From + Dirn * Rad, Q) && FVector::DotProduct(H.ImpactNormal, Dirn) < -0.02f)
								D = FMath::Max(D, Rad - static_cast<float>(FVector::Dist(From, H.ImpactPoint)));
						};
						for (const float Z : { -Half + 50.f, 0.f, Half - Rad })
							for (int32 K = 0; K < 8; ++K) Ray(P + FVector(0.f, 0.f, Z), FRotator(0.f, K * 45.f, 0.f).Vector());
						Ray(P + FVector(0.f, 0.f, Half - Rad), FVector::UpVector);
						for (int32 K = 0; K < 4; ++K) Ray(P + FVector(0.f, 0.f, Half - Rad), FRotator(45.f, K * 90.f + 45.f, 0.f).Vector());
					}
					if (D > WorstDepth) { WorstDepth = D; Worst = Sc; }
				}
				if (Sustained(TEXT("pawn_in_rock"), WorstDepth > DepthCm, CheckDt, 0.13f) && Worst) Report(A, TEXT("pawn_in_rock"), Worst, WorstDepth);
				// (told apart: rock, boulder or stone under the solid height that he wades through to the belt, as the rules
				// let him; the list says how often a player sees it)
				for (const FScenery* Sc : Near)
				{
					if (Sc->bMustStop || Sc->Kind != EKind::Low || !LGCore::PropRules::IsHard(LGCore::PropRules::Lower(TCHAR_TO_UTF8(*Sc->Mesh)))) continue;
					FHitResult H;
					FCollisionQueryParams Q(SCENE_QUERY_STAT(LGChaosLow), true);
					const float Top = static_cast<float>(Sc->Box.Max.Z - (P.Z - Half));
					if (Top > 40.f && Sc->C->LineTraceComponent(H, FVector(P.X, P.Y, Sc->Box.Max.Z + 10.f), FVector(P.X, P.Y, P.Z - Half), Q) && H.ImpactPoint.Z - (P.Z - Half) > 40.f)
					{
						if (Sustained(TEXT("low") + Sc->Owner, true, CheckDt, 0.2f)) Report(A, TEXT("wades_low_rock"), Sc, static_cast<float>(H.ImpactPoint.Z - (P.Z - Half)));
					}
					else Held.Remove(TEXT("low") + Sc->Owner);
				}

				// 3. his capsule inside blocking collision
				{
					FCollisionQueryParams Q(SCENE_QUERY_STAT(LGChaosOverlap), false, A);
					FCollisionResponseParams RP;
					RP.CollisionResponse = Cap->GetCollisionResponseToChannels();
					TArray<FOverlapResult> Ov;
					float Deep = 0.f;
					const FScenery* In = nullptr;
					FString What, WhatOwner;
					if (W->OverlapMultiByChannel(Ov, P, FQuat::Identity, Cap->GetCollisionObjectType(), FCollisionShape::MakeCapsule(Rad - 2.f, Half - 2.f), Q, RP))
						for (const FOverlapResult& O : Ov)
						{
							UPrimitiveComponent* C = O.GetComponent();
							if (!O.bBlockingHit || !C || (O.GetActor() && O.GetActor()->IsA<APawn>())) continue;
							// (a body that collides by its triangles has no inside: whatever simple shape its import left is not used)
							if (const UBodySetup* BS = C->GetBodySetup(); BS && BS->GetCollisionTraceFlag() == CTF_UseComplexAsSimple) continue;
							FMTDResult MTD;
							if (C->ComputePenetration(MTD, FCollisionShape::MakeCapsule(Rad, Half), P, FQuat::Identity) && MTD.Distance > Deep)
							{
								Deep = static_cast<float>(MTD.Distance);
								In = Scenery.FindByPredicate([C](const FScenery& S) { return S.C.Get() == C; });
								const UStaticMeshComponent* SMC = Cast<UStaticMeshComponent>(C);
								What = SMC && SMC->GetStaticMesh() ? SMC->GetStaticMesh()->GetName() : C->GetOwner() ? C->GetOwner()->GetClass()->GetName() : C->GetName();
								WhatOwner = C->GetOwner() ? C->GetOwner()->GetName() : C->GetName();
							}
						}
					if (Sustained(TEXT("pawn_in_collision"), Deep > DepthCm, CheckDt, 0.2f))
					{
						FScenery Tmp;
						if (!In) { Tmp.Mesh = What; Tmp.Owner = WhatOwner; }
						Report(A, TEXT("pawn_in_collision"), In ? In : &Tmp, Deep);
					}
				}

				// 4. the lens
				if (const APlayerController* PC = Cast<APlayerController>(A->GetController()); PC && PC->PlayerCameraManager && PC->GetViewTarget() == A)
				{
					const FVector Lens = PC->PlayerCameraManager->GetCameraLocation();
					const FRotator LensRot = PC->PlayerCameraManager->GetCameraRotation();
					const FVector Pivot = P + FVector(0.f, 0.f, 46.f);
					const FBox View = FBox(TArray<FVector>{ Lens, Pivot }).ExpandBy(20.f);
					const FScenery* Through = nullptr, * Clip = nullptr, * InIt = nullptr;
					float ThroughBy = 0.f, InBy = 0.f;
					const float NearPlane = GNearClippingPlane * 1.25f;
					const float Fov = PC->PlayerCameraManager->GetFOVAngle();
					const float TanH = FMath::Tan(FMath::DegreesToRadians(Fov * 0.5f)), TanV = TanH * 9.f / 16.f;
					for (const FScenery& Sc : Scenery)
					{
						UStaticMeshComponent* C = Sc.C.Get();
						if (!C || !Sc.bHidesView || !Sc.Box.Intersect(View)) continue;
						// a face that looks at Arin, between him and the lens, and no face that looks at the lens: its back is
						// all the lens has of it (the drawn side is the far one: the view sees through)
						float FromLens = 0.f;
						if (FVector::Dist(Lens, Pivot) > 30.f && Fronts(C, Pivot, Lens, &FromLens) > 0 && FromLens > 3.f && Fronts(C, Lens, Pivot) == 0 && FromLens > ThroughBy) { ThroughBy = FromLens; Through = &Sc; }
						// a surface inside the near plane (its corners and its middle)
						if (!Clip)
						{
							FCollisionQueryParams Q(SCENE_QUERY_STAT(LGChaosLens), true);
							const FVector F = LensRot.Vector(), Rt = FRotationMatrix(LensRot).GetUnitAxis(EAxis::Y), Up = FRotationMatrix(LensRot).GetUnitAxis(EAxis::Z);
							for (const FVector2D& K : { FVector2D(0, 0), FVector2D(1, 1), FVector2D(-1, 1), FVector2D(1, -1), FVector2D(-1, -1) })
							{
								FHitResult H;
								const FVector To = Lens + (F + Rt * (K.X * TanH) + Up * (K.Y * TanV)) * NearPlane;
								if (C->LineTraceComponent(H, Lens, To, Q) || C->LineTraceComponent(H, To, Lens, Q)) { Clip = &Sc; break; }
							}
						}
						float D = 0.f;
						if (Sc.Kind != EKind::Ground && Inside(Sc, Lens, D) && D > InBy) { InBy = D; InIt = &Sc; }
					}
					if (Sustained(TEXT("camera_see_through"), Through != nullptr, CheckDt, 0.2f)) Report(A, TEXT("camera_see_through"), Through, ThroughBy);
					if (Sustained(TEXT("camera_inside"), InIt != nullptr, CheckDt, 0.2f)) Report(A, TEXT("camera_inside"), InIt, InBy);
					if (Sustained(TEXT("camera_clip"), Clip != nullptr, CheckDt, 0.2f)) Report(A, TEXT("camera_clip"), Clip, 0.f);
				}

				// 5. the foes
				for (ALGEnemy* E : FLGChaosAccess::Foes(Mode))
				{
					if (!IsValid(E) || E->IsDead() || E->IsHeld()) continue;
					const FVector Ep = E->GetActorLocation();
					if (E->GetGameTimeSinceCreation() < 1.5f) continue;
					const FString Tag = FString::Printf(TEXT("foe%u"), E->GetUniqueID());
					const FScenery* In = nullptr;
					float D = 0.f;
					for (const FScenery& Sc : Scenery)
						if (Sc.bMustStop && Sc.C.IsValid() && Inside(Sc, Ep, D)) { In = &Sc; break; }
					if (Sustained(Tag + TEXT("in"), In != nullptr, CheckDt, 0.5f)) Report(A, TEXT("foe_in_rock"), In, D, &Ep);
					if (Bounds && Sustained(Tag + TEXT("out"), Bounds->OutsideBy(Ep) > 1.5f, CheckDt, 1.f)) Report(A, TEXT("foe_out_of_bounds"), nullptr, Bounds->OutsideBy(Ep) * 100.f, &Ep);
				}
			}

			// 6. outside the play area, under the world, the game's own rescues
			if (Bounds && !bBusy)
			{
				const float Out = Bounds->OutsideBy(P);
				if (Sustained(TEXT("out"), Out > 1.f, Dt, 0.3f)) Report(A, TEXT("out_of_bounds"), nullptr, Out * 100.f);
				if (Bounds->GetKillY() > -1e8 && P.Z < Bounds->GetKillY() * 100.0) Report(A, TEXT("fell_out"), nullptr, static_cast<float>(Bounds->GetKillY() * 100.0 - P.Z));
			}
			if (A->Unsinks != Unsinks || A->Rescues != Rescues || A->FallBacks != FallBacks)
			{
				// (not the hold at a teleport: only a lift out of the ground, a fall with no ground, a fall under the map)
				if (bStarted) Report(A, A->Unsinks != Unsinks ? TEXT("ground_guard_unsink") : A->Rescues != Rescues ? TEXT("ground_guard_rescue") : TEXT("ground_guard_fall_back"), nullptr, 0.f);
				Unsinks = A->Unsinks; Rescues = A->Rescues; FallBacks = A->FallBacks;
			}

			// 7. stuck: 3 s with the stick held and no movement, and no way out in any direction
			const bool bPushing = !bBusy && !A->GetMoveInput().IsNearlyZero() && A->IsFreeToAttack();
			if (!bPushing || bJumped) { StuckT = 0.f; StuckFrom = P; }
			else if (FVector::Dist(P, StuckFrom) > 15.f) { StuckT = 0.f; StuckFrom = P; }
			else if ((StuckT += Dt) >= 3.f)
			{
				StuckT = 0.f;
				FCollisionQueryParams Q(SCENE_QUERY_STAT(LGChaosStuck), false, A);
				FCollisionResponseParams RP;
				RP.CollisionResponse = Cap->GetCollisionResponseToChannels();
				int32 Free = 0;
				const FScenery* By = nullptr;
				for (int32 K = 0; K < 8; ++K)
				{
					const FVector D = FRotator(0.f, K * 45.f, 0.f).Vector();
					FHitResult H;
					// (lifted a step: a ledge he can step up is a way out)
					const bool bHit = W->SweepSingleByChannel(H, P + FVector(0.f, 0.f, 4.f), P + FVector(0.f, 0.f, 4.f) + D * 80.f, FQuat::Identity, Cap->GetCollisionObjectType(), FCollisionShape::MakeCapsule(Rad, Half - 20.f), Q, RP);
					if (!bHit || H.Distance > 45.f) ++Free;
					else if (!By) By = Scenery.FindByPredicate([&H](const FScenery& S) { return S.C.Get() == H.GetComponent(); });
				}
				if (Free <= 1) Report(A, TEXT("stuck"), By, static_cast<float>(8 - Free));
				else Slow = 3.f; // (pushing a wall: the driver turns away, as a player would)
			}

			Prev = P;
			bHavePrev = true;
			bTeleported = false;
			bStarted = true;
		}

		// ---------------- the driver ----------------
		void Press(ALGCharacter* A, const TCHAR* Action) { A->BotPress(FName(Action)); }
		void Release(ALGCharacter* A, const TCHAR* Action) { A->BotRelease(FName(Action)); }
		void Tap(ALGCharacter* A, const TCHAR* Action) { Press(A, Action); Release(A, Action); }
		void LetGo(ALGCharacter* A)
		{
			for (const TCHAR* B : { TEXT("IA_Jump"), TEXT("IA_Guard"), TEXT("IA_Sprint"), TEXT("IA_Heavy"), TEXT("IA_Light") }) Release(A, B);
			A->BotMove(FVector2D::ZeroVector);
		}

		bool RandomSpot(const ALGPlayBounds* Bounds, FVector2D& OutJs)
		{
			if (!Bounds || !Bounds->HasArea()) return false;
			const TArray<TArray<FVector2D>>& Areas = Bounds->GetAreas();
			for (int32 Try = 0; Try < 60; ++Try)
			{
				const TArray<FVector2D>& Poly = Areas[Rng.RandRange(0, Areas.Num() - 1)];
				FBox2D B(ForceInit);
				for (const FVector2D& V : Poly) B += V;
				const FVector2D J(Rng.FRandRange(static_cast<float>(B.Min.X), static_cast<float>(B.Max.X)), Rng.FRandRange(static_cast<float>(B.Min.Y), static_cast<float>(B.Max.Y)));
				const FVector Wp = LG::FromJs(J.X, 0.0, J.Y);
				// (a metre and a half in from the walls)
				if (Bounds->OutsideBy(Wp) > 0.f || Bounds->OutsideBy(Wp + FVector(150.f, 0.f, 0.f)) > 0.f || Bounds->OutsideBy(Wp - FVector(150.f, 0.f, 0.f)) > 0.f
					|| Bounds->OutsideBy(Wp + FVector(0.f, 150.f, 0.f)) > 0.f || Bounds->OutsideBy(Wp - FVector(0.f, 150.f, 0.f)) > 0.f) continue;
				OutJs = J;
				return true;
			}
			return false;
		}

		// the floor a body walks on at a spot: the terrain (or a floor block) under it, where Arin's capsule stands clear of
		// everything; never a tree's crown, a roof or a cliff top (a trace from the sky lands there)
		bool Floor(UWorld* W, const FVector& At, const ALGCharacter* A, FVector& Out) const
		{
			const UCapsuleComponent* Cap = A->GetCapsuleComponent();
			const float Rad = Cap->GetScaledCapsuleRadius(), Half = Cap->GetScaledCapsuleHalfHeight();
			FCollisionQueryParams Q(SCENE_QUERY_STAT(LGChaosFloor), true, A);
			FCollisionResponseParams RP;
			RP.CollisionResponse = Cap->GetCollisionResponseToChannels();
			FVector From(At.X, At.Y, 60000.0);
			const FVector To(At.X, At.Y, -60000.0);
			bool bFound = false;
			for (int32 I = 0; I < 12; ++I)
			{
				FHitResult H;
				if (!W->LineTraceSingleByChannel(H, From, To, ECC_WorldStatic, Q)) break;
				From = H.ImpactPoint - FVector(0.f, 0.f, 5.f);
				const UStaticMeshComponent* C = Cast<UStaticMeshComponent>(H.GetComponent());
				const FString N = C && C->GetStaticMesh() ? C->GetStaticMesh()->GetName() : FString();
				const bool bGround = !N.IsEmpty() && (LGCore::PropRules::IsGround(TCHAR_TO_UTF8(*N)) || (C->GetStaticMesh()->GetPathName().StartsWith(TEXT("/Engine/BasicShapes")) && C->Bounds.BoxExtent.X > 300.f && C->Bounds.BoxExtent.Y > 300.f));
				if (!bGround || H.ImpactNormal.Z < 0.75f) continue;
				// (never a chasm's floor under the map's kill height: round 4 set Arin down on the Stormteeth's gap floors twice
				// and listed every step of his walk there as a fall, 33 of them)
				if (const ALGPlayBounds* KB = ALGPlayBounds::Get(W); KB && KB->GetKillY() > -1e8 && H.ImpactPoint.Z < KB->GetKillY() * 100.0 + 100.0) break;
				const FVector Stand = H.ImpactPoint + FVector(0.f, 0.f, Half + 4.f);
				TArray<FOverlapResult> Ov;
				bool bClear = true;
				// (against the bodies' simple shapes, as his own movement meets them: a complex query meets a scanned rock's
				// open shell only, so a spot under its rim, inside its hulls, looked clear; round 2 set Arin down 1-4 m inside
				// the Rimegorge's formations and listed it as his own way in)
				const FCollisionQueryParams QS(SCENE_QUERY_STAT(LGChaosFloorClear), false, A);
				if (W->OverlapMultiByChannel(Ov, Stand, FQuat::Identity, Cap->GetCollisionObjectType(), FCollisionShape::MakeCapsule(Rad + 6.f, Half), QS, RP))
					for (const FOverlapResult& O : Ov) if (O.bBlockingHit) { bClear = false; break; }
				// (nor inside the drawn shape of scenery that has no collision)
				for (const FScenery& Sc : Scenery)
				{
					float D = 0.f;
					if (bClear && Sc.Kind != EKind::Ground && Sc.Kind != EKind::Soft && Sc.Kind != EKind::Tree && Sc.C.IsValid() && Inside(Sc, Stand, D)) bClear = false;
				}
				if (bClear) { Out = H.ImpactPoint; bFound = true; break; }
			}
			return bFound;
		}

		// the nearest scenery round Arin, by 24 rays at chest height: a random one of the hits within 15 m
		bool PickTarget(ALGCharacter* A)
		{
			const FVector P = A->GetActorLocation() + FVector(0.f, 0.f, 20.f);
			const FBox Round = FBox::BuildAABB(P, FVector(1500.f, 1500.f, 300.f));
			TArray<const FScenery*> Close;
			for (const FScenery& Sc : Scenery)
				if (Sc.C.IsValid() && Sc.Kind != EKind::Ground && Sc.Kind != EKind::Soft && Sc.Box.Intersect(Round)) Close.Add(&Sc);
			TArray<FVector> Hits;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(LGChaosPick), true);
			for (int32 K = 0; K < 24; ++K)
			{
				const FVector D = FRotator(0.f, K * 15.f + Rng.FRandRange(-7.f, 7.f), 0.f).Vector();
				float Best = 1500.f;
				bool bAny = false;
				for (const FScenery* Sc : Close)
				{
					FHitResult H;
					if (Sc->C->LineTraceComponent(H, P, P + D * Best, Q)) { Best = H.Distance; bAny = true; }
				}
				if (bAny) Hits.Add(P + D * (Best + 150.f));
			}
			if (Hits.Num() == 0) return false;
			Target = Hits[Rng.RandRange(0, Hits.Num() - 1)];
			bHaveTarget = true;
			return true;
		}

		void NewEpisode(ALGGameMode* Mode, ALGCharacter* A)
		{
			const ALGPlayBounds* Bounds = ALGPlayBounds::Get(Mode->GetWorld());
			FLGChaosAccess::ClearFoes(Mode);
			LetGo(A);
			A->ResetForQA();
			FVector2D J;
			// (most episodes start beside something to run into)
			for (int32 Try = 0; Try < 6; ++Try)
			{
				if (!RandomSpot(Bounds, J)) break;
				FVector Ground;
				if (!Floor(Mode->GetWorld(), LG::FromJs(J.X, 0.0, J.Y), A, Ground)) continue;
				const float Yaw = Rng.FRandRange(0.f, 360.f);
				A->SetActorLocation(Ground + FVector(0.f, 0.f, A->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 4.f), false, nullptr, ETeleportType::TeleportPhysics);
				A->SetActorRotation(FRotator(0.f, Yaw, 0.f));
				if (AController* Ctl = A->GetController()) Ctl->SetControlRotation(FRotator(-8.f, Yaw, 0.f));
				A->GetCharacterMovement()->StopMovementImmediately();
				bTeleported = true;
				bHaveTarget = false;
				++Placed;
				if (PickTarget(A) || Rng.FRand() < 0.25f) break;
			}
			EpisodeLeft = Rng.FRandRange(25.f, 45.f);
			ActLeft = 1.2f; // (the ground guard sets him down first)
			Act = EAct::Idle;
			++Episodes;
		}

		void SpawnFoes(ALGGameMode* Mode, ALGCharacter* A)
		{
			int32 Alive = 0;
			for (const ALGEnemy* E : FLGChaosAccess::Foes(Mode)) Alive += (IsValid(E) && !E->IsDead()) ? 1 : 0;
			if (Alive >= 3) return;
			const ALGPlayBounds* Bounds = ALGPlayBounds::Get(Mode->GetWorld());
			TArray<ELGFoeKind> Kinds = { ELGFoeKind::Raider, ELGFoeKind::Hunter, ELGFoeKind::Shieldbearer, ELGFoeKind::Warden };
			if (Chapter >= 2) Kinds.Add(ELGFoeKind::Drowned);
			if (Chapter >= 3) Kinds.Add(ELGFoeKind::Thornling);
			const int32 N = Rng.RandRange(1, 3 - Alive);
			const FVector P = A->GetActorLocation();
			// half the time he stands between the foes and the scenery (they knock him into it), half the time they do
			const FVector Away = bHaveTarget ? (P - Target).GetSafeNormal2D() : FRotator(0.f, Rng.FRandRange(0.f, 360.f), 0.f).Vector();
			const float Side = Rng.FRand() < 0.5f ? 1.f : -0.45f;
			for (int32 I = 0; I < N; ++I)
			{
				const FVector At = P + Away.RotateAngleAxis(Rng.FRandRange(-40.f, 40.f), FVector::UpVector) * Side * Rng.FRandRange(260.f, 520.f);
				if (Bounds && Bounds->OutsideBy(At) > 0.f) continue;
				// (never set down inside scenery: the list is of foes that got in, not of foes put in)
				FVector Ground;
				if (!Floor(Mode->GetWorld(), At, A, Ground)) continue;
				// (LG::FromJs: UE (X, Y) = (-JsZ, JsX) metres)
				if (ALGEnemy* E = Mode->SpawnFoe(Kinds[Rng.RandRange(0, Kinds.Num() - 1)], At.Y / 100.0, -At.X / 100.0, 90.f))
				{
					const float EHalf = E->GetCapsuleComponent() ? E->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 96.f;
					E->SetActorLocation(Ground + FVector(0.f, 0.f, EHalf + 4.f), false, nullptr, ETeleportType::TeleportPhysics);
					++FoesSpawned;
				}
			}
		}

		void NextAct(ALGGameMode* Mode, ALGCharacter* A)
		{
			LetGo(A);
			static const TPair<EAct, int32> Weights[] = { { EAct::Idle, 2 }, { EAct::RunAt, 12 }, { EAct::RollAt, 12 }, { EAct::SideAt, 7 }, { EAct::JumpAt, 9 }, { EAct::AttackAt, 10 }, { EAct::BackInto, 9 },
				{ EAct::Strafe, 6 }, { EAct::Wedge, 8 }, { EAct::Spin, 10 }, { EAct::Wander, 8 }, { EAct::Leap, 5 }, { EAct::Pull, 5 }, { EAct::Fire, 2 }, { EAct::Guard, 2 }, { EAct::Fight, 9 } };
			int32 Sum = 0;
			for (const auto& Wt : Weights) Sum += Wt.Value;
			int32 Roll = Rng.RandRange(0, Sum - 1);
			Act = EAct::Idle;
			for (const auto& Wt : Weights) { if (Roll < Wt.Value) { Act = Wt.Key; break; } Roll -= Wt.Value; }
			// (a fresh thing to run into now and then, and always when there is none)
			if (!bHaveTarget || Rng.FRand() < 0.3f) PickTarget(A);
			const bool bAimed = Act == EAct::RunAt || Act == EAct::RollAt || Act == EAct::SideAt || Act == EAct::JumpAt || Act == EAct::AttackAt || Act == EAct::BackInto || Act == EAct::Strafe || Act == EAct::Wedge;
			if (bAimed && !bHaveTarget) Act = EAct::Wander;
			ActLeft = Act == EAct::Idle ? Rng.FRandRange(0.4f, 1.2f) : Act == EAct::Fight ? Rng.FRandRange(4.f, 8.f) : Rng.FRandRange(0.9f, 3.6f);
			bSprint = Rng.FRand() < 0.5f;
			SubAt = 0.f;
			SpinYaw = Rng.FRandRange(180.f, 720.f) * (Rng.FRand() < 0.5f ? -1.f : 1.f);
			SpinPitch = Rng.FRandRange(40.f, 160.f);
			WantYaw = Rng.FRandRange(0.f, 360.f);
			Stick = FVector2D(0.f, 1.f);
			if (Act == EAct::Fight) SpawnFoes(Mode, A);
			Doing = ActName(Act);
			++ActCounts.FindOrAdd(Doing);
			++Acts;
		}

		void Drive(ALGGameMode* Mode, ALGCharacter* A, float Dt)
		{
			APlayerController* PC = Cast<APlayerController>(A->GetController());
			if (!PC) return;
			// he is here to be knocked about, not to die: his health back up before a blow could end the run's fight
			if ((HealAt -= Dt) <= 0.f)
			{
				HealAt = 1.f;
				if (A->GetHealth() && A->GetHealth()->GetFraction() < 0.5f) A->GetHealth()->ResetHealth();
				A->SetStamina(100.f);
			}
			EpisodeLeft -= Dt;
			if (EpisodeLeft <= 0.f || (A->GetHealth() && A->GetHealth()->IsDead())) { NewEpisode(Mode, A); return; }
			if ((ActLeft -= Dt) <= 0.f) NextAct(Mode, A);
			if (Slow > 0.f) { Slow = 0.f; if (Act != EAct::Spin && Act != EAct::Fight) { PickTarget(A); NextAct(Mode, A); } }

			const FVector P = A->GetActorLocation();
			const float ToTarget = bHaveTarget ? static_cast<float>((Target - P).Rotation().Yaw) : WantYaw;
			FRotator Ctl = PC->GetControlRotation();
			auto Aim = [&](float Yaw, float Pitch) { Ctl.Yaw = Yaw; Ctl.Pitch = Pitch; PC->SetControlRotation(Ctl); };
			const bool bSub = (SubAt -= Dt) <= 0.f;
			A->SetSprintForQA(bSprint);
			switch (Act)
			{
			case EAct::Idle: A->BotMove(FVector2D::ZeroVector); break;
			case EAct::RunAt: Aim(ToTarget, -8.f); A->BotMove(FVector2D(0.f, 1.f)); break;
			case EAct::RollAt:
				Aim(ToTarget + (bSub ? Rng.FRandRange(-25.f, 25.f) : 0.f), -8.f);
				A->BotMove(FVector2D(0.f, 1.f));
				if (bSub) { SubAt = Rng.FRandRange(0.35f, 1.0f); Tap(A, TEXT("IA_Roll")); }
				break;
			case EAct::SideAt:
				Aim(ToTarget, -8.f);
				if (bSub) { SubAt = Rng.FRandRange(0.3f, 0.8f); Stick = FVector2D(Rng.FRandRange(-1.f, 1.f), Rng.FRandRange(0.2f, 1.f)); Tap(A, TEXT("IA_Sidestep")); }
				A->BotMove(Stick);
				break;
			case EAct::JumpAt:
				Aim(ToTarget, -8.f);
				A->BotMove(FVector2D(0.f, 1.f));
				if (bSub) { SubAt = Rng.FRandRange(0.25f, 0.7f); if (Rng.FRand() < 0.6f) Press(A, TEXT("IA_Jump")); else Release(A, TEXT("IA_Jump")); }
				break;
			case EAct::AttackAt:
				Aim(ToTarget, -8.f);
				A->BotMove(FVector2D(0.f, 1.f));
				if (bSub) { SubAt = Rng.FRandRange(0.18f, 0.5f); Tap(A, Rng.FRand() < 0.6f ? TEXT("IA_Light") : TEXT("IA_Heavy")); }
				break;
			case EAct::BackInto:
				// the lens looks away from the scenery and he walks backwards into it: the lens is the first to arrive
				Aim(ToTarget + 180.f + (bSub ? Rng.FRandRange(-30.f, 30.f) : 0.f), Rng.FRandRange(-25.f, 5.f));
				if (bSub) SubAt = 0.6f;
				A->BotMove(FVector2D(0.f, -1.f));
				break;
			case EAct::Strafe:
				Aim(ToTarget, -8.f);
				if (bSub) { SubAt = Rng.FRandRange(0.5f, 1.2f); Stick = FVector2D(Rng.FRand() < 0.5f ? -1.f : 1.f, 0.35f); }
				A->BotMove(Stick);
				break;
			case EAct::Wedge:
				// against it, then every way a thumb can worry at a corner
				Aim(ToTarget + (bSub ? Rng.FRandRange(-60.f, 60.f) : 0.f), Rng.FRandRange(-30.f, 10.f));
				if (bSub)
				{
					SubAt = Rng.FRandRange(0.15f, 0.4f);
					Stick = FVector2D(Rng.FRandRange(-1.f, 1.f), Rng.FRandRange(0.3f, 1.f));
					const float R = Rng.FRand();
					if (R < 0.2f) Tap(A, TEXT("IA_Roll")); else if (R < 0.35f) Tap(A, TEXT("IA_Sidestep")); else if (R < 0.55f) Press(A, TEXT("IA_Jump")); else if (R < 0.7f) Release(A, TEXT("IA_Jump")); else if (R < 0.85f) Tap(A, TEXT("IA_Light"));
				}
				A->BotMove(Stick);
				break;
			case EAct::Spin:
				// the camera thrown about: all the way round at up to two turns a second, the pitch from the ground to the sky
				Ctl.Yaw += SpinYaw * Dt;
				Ctl.Pitch = -15.f + 60.f * FMath::Sin(T * FMath::DegreesToRadians(SpinPitch));
				PC->SetControlRotation(Ctl);
				if (bSub) { SubAt = Rng.FRandRange(0.4f, 1.2f); Stick = Rng.FRand() < 0.4f ? FVector2D::ZeroVector : FVector2D(Rng.FRandRange(-1.f, 1.f), Rng.FRandRange(-1.f, 1.f)); }
				A->BotMove(Stick);
				break;
			case EAct::Wander:
				if (bSub) { SubAt = Rng.FRandRange(0.5f, 1.5f); WantYaw += Rng.FRandRange(-90.f, 90.f); if (Rng.FRand() < 0.25f) Tap(A, TEXT("IA_Jump")); }
				Aim(FMath::FixedTurn(Ctl.Yaw, WantYaw, 240.f * Dt), -8.f);
				A->BotMove(FVector2D(0.f, 1.f));
				break;
			case EAct::Leap:
				Aim(WantYaw, -12.f);
				A->SetSprintForQA(true);
				A->BotMove(FVector2D(0.f, 1.f));
				if (bSub) { SubAt = 0.3f; if (Rng.FRand() < 0.7f) Press(A, TEXT("IA_Jump")); else Release(A, TEXT("IA_Jump")); }
				break;
			case EAct::Pull:
				Aim(ToTarget + Rng.FRandRange(-10.f, 10.f), Rng.FRandRange(-20.f, 10.f));
				A->BotMove(FVector2D(0.f, Rng.FRand() < 0.5f ? 1.f : 0.f));
				if (bSub) { SubAt = Rng.FRandRange(0.4f, 0.9f); Tap(A, Rng.FRand() < 0.6f ? TEXT("IA_Pull") : TEXT("IA_Tether")); }
				break;
			case EAct::Fire:
				Aim(ToTarget, -5.f);
				if (bSub) { SubAt = 0.8f; Tap(A, TEXT("IA_Surge")); }
				break;
			case EAct::Guard:
				Press(A, TEXT("IA_Guard"));
				A->BotMove(FVector2D(Rng.FRandRange(-1.f, 1.f), -1.f));
				break;
			case EAct::Fight:
			{
				// the nearest foe: every button at it, the stick toward it or held away from the scenery behind him
				const ALGEnemy* Foe = A->NearestFoe(1500.f);
				if (Foe) Aim(static_cast<float>((Foe->GetActorLocation() - P).Rotation().Yaw), -8.f);
				if (bSub)
				{
					SubAt = Rng.FRandRange(0.15f, 0.45f);
					const float R = Rng.FRand();
					if (R < 0.35f) Tap(A, TEXT("IA_Light")); else if (R < 0.55f) Tap(A, TEXT("IA_Heavy")); else if (R < 0.7f) Tap(A, TEXT("IA_Pull")); else if (R < 0.78f) Tap(A, TEXT("IA_Roll"));
					else if (R < 0.84f) Tap(A, TEXT("IA_Tether")); else if (R < 0.9f) Tap(A, TEXT("IA_Jump")); else if (R < 0.94f) Tap(A, TEXT("IA_Lock"));
					Stick = Rng.FRand() < 0.5f ? FVector2D(0.f, 1.f) : Rng.FRand() < 0.5f ? FVector2D::ZeroVector : FVector2D(Rng.FRandRange(-1.f, 1.f), -1.f);
				}
				A->BotMove(Stick);
				break;
			}
			default: break;
			}
		}

		// ---------------- the walk test ----------------
		// -devChaosWalk: no dice. Every piece of solid scenery in the play area is walked into from several sides in turn:
		// a run at it, a roll into it, backing into it with the lens leading, a jump at it; the watch lists what it sees.
		struct FWalk { int32 Target = 0, Try = 0, Phase = -1; float Left = 0.f, Yaw = 0.f; };
		FWalk Walk;
		TArray<int32> WalkTargets;
		int32 WalkTries = 6, WalkAttempts = 0, WalkTested = 0;
		TArray<FString> WalkUntested;
		TSet<int32> WalkHad;
		bool bWalkListed = false;
		FBox PlayBox = FBox(ForceInit);

		// a place to start from beside the target: clear floor inside the play area, the target's nearest face 0.6-7 m away
		bool WalkSpot(ALGGameMode* Mode, ALGCharacter* A, const FScenery& Sc, int32 Try, FVector& OutStand, float& OutYaw)
		{
			const ALGPlayBounds* Bounds = ALGPlayBounds::Get(Mode->GetWorld());
			UStaticMeshComponent* C = Sc.C.Get();
			if (!C) return false;
			const FVector Ctr = Sc.Box.GetCenter(), Ex = Sc.Box.GetExtent();
			const float Half = A->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			const bool bBig = FMath::Max(Ex.X, Ex.Y) > 800.f;
			FRandomStream R(Seed * 31 + Walk.Target * 977 + Try * 131);
			for (int32 Pick = 0; Pick < (bBig ? 30 : 10); ++Pick)
			{
				FVector S;
				// (a large one: anywhere in the part of its box, 3 m out, that the play area's own box covers)
				if (bBig)
				{
					const FBox Part = Sc.Box.ExpandBy(300.f).Overlap(PlayBox);
					if (!Part.IsValid || Part.GetSize().X < 1.f || Part.GetSize().Y < 1.f) return false;
					S = FVector(R.FRandRange(static_cast<float>(Part.Min.X), static_cast<float>(Part.Max.X)), R.FRandRange(static_cast<float>(Part.Min.Y), static_cast<float>(Part.Max.Y)), Ctr.Z);
				}
				else S = Ctr + FRotator(0.f, Try * (360.f / WalkTries) + Pick * 17.f, 0.f).Vector() * (static_cast<float>(FMath::Max(Ex.X, Ex.Y)) + R.FRandRange(180.f, 380.f));
				if (Bounds && Bounds->OutsideBy(S) > 0.f) continue;
				FVector Ground;
				if (!Floor(Mode->GetWorld(), S, A, Ground)) continue;
				const FVector Chest = Ground + FVector(0.f, 0.f, Half + 20.f);
				FCollisionQueryParams Q(SCENE_QUERY_STAT(LGChaosWalk), true);
				float Best = 700.f;
				bool bAny = false;
				for (int32 K = 0; K < 24; ++K)
				{
					const FVector D = FRotator(0.f, K * 15.f, 0.f).Vector();
					FHitResult H;
					if (C->LineTraceComponent(H, Chest, Chest + D * Best, Q) && H.Distance > 60.f) { Best = H.Distance; OutYaw = K * 15.f; bAny = true; }
				}
				if (!bAny) continue;
				OutStand = Ground + FVector(0.f, 0.f, Half + 4.f);
				return true;
			}
			return false;
		}

		// the next try that has a place to start from, Arin set down there; false when every target is done
		bool NextWalk(ALGGameMode* Mode, ALGCharacter* A, APlayerController* PC)
		{
			LetGo(A);
			for (;;)
			{
				if (bWalkBegun) ++Walk.Try;
				bWalkBegun = true;
				if (Walk.Try >= WalkTries)
				{
					if (WalkTargets.IsValidIndex(Walk.Target) && !WalkHad.Contains(Walk.Target)) WalkUntested.Add(Scenery[WalkTargets[Walk.Target]].Mesh + TEXT(" ") + Scenery[WalkTargets[Walk.Target]].Owner);
					Walk.Try = 0;
					++Walk.Target;
				}
				if (!WalkTargets.IsValidIndex(Walk.Target)) return false;
				FVector Stand;
				if (!WalkSpot(Mode, A, Scenery[WalkTargets[Walk.Target]], Walk.Try, Stand, Walk.Yaw)) { ++WalkSkips; continue; }
				A->ResetForQA();
				A->SetActorLocation(Stand, false, nullptr, ETeleportType::TeleportPhysics);
				A->SetActorRotation(FRotator(0.f, Walk.Yaw, 0.f));
				PC->SetControlRotation(FRotator(-8.f, Walk.Yaw, 0.f));
				A->GetCharacterMovement()->StopMovementImmediately();
				bTeleported = true;
				if (!WalkHad.Contains(Walk.Target)) { WalkHad.Add(Walk.Target); ++WalkTested; }
				++WalkAttempts;
				return true;
			}
		}

		// false: every target has been walked into
		bool DriveWalk(ALGGameMode* Mode, ALGCharacter* A, float Dt)
		{
			APlayerController* PC = Cast<APlayerController>(A->GetController());
			if (!PC) return true;
			if (!bWalkListed)
			{
				bWalkListed = true;
				const ALGPlayBounds* Bounds = ALGPlayBounds::Get(Mode->GetWorld());
				for (int32 I = 0; I < Scenery.Num(); ++I)
				{
					const FScenery& Sc = Scenery[I];
					if (!Sc.bMustStop || !Sc.C.IsValid()) continue;
					// (its box reaches the play area)
					const FVector Ex = Sc.Box.GetExtent();
					if (Bounds && Bounds->HasArea() && Bounds->OutsideBy(Sc.Box.GetCenter()) * 100.f > FMath::Max(Ex.X, Ex.Y) + 300.f) continue;
					WalkTargets.Add(I);
				}
				PlayBox = FBox(ForceInit);
				if (Bounds)
					for (const TArray<FVector2D>& Poly : Bounds->GetAreas())
						for (const FVector2D& J : Poly) { const FVector Wp = LG::FromJs(J.X, 0.0, J.Y); PlayBox += FVector(Wp.X, Wp.Y, -1e6); PlayBox += FVector(Wp.X, Wp.Y, 1e6); }
				FParse::Value(LGLaunch::Line(), TEXT("devWalkTries="), WalkTries);
				WalkTries = FMath::Clamp(WalkTries, 1, 16);
				UE_LOG(LogLastGod, Log, TEXT("Chaos walk: %d pieces of solid scenery reach the play area, %d sides each"), WalkTargets.Num(), WalkTries);
			}
			if ((HealAt -= Dt) <= 0.f) { HealAt = 1.f; if (A->GetHealth()) A->GetHealth()->ResetHealth(); A->SetStamina(100.f); }
			// a run at it, a roll into it, backing into it, a jump at it
			static const float Seconds[] = { 2.4f, 1.1f, 1.6f, 1.2f };
			Walk.Left -= Dt;
			if (Walk.Phase < 0 || Walk.Left <= 0.f)
			{
				if (Walk.Phase >= 0 && Walk.Phase < 3) ++Walk.Phase;
				else { if (!NextWalk(Mode, A, PC)) return false; Walk.Phase = 0; }
				Walk.Left = Seconds[Walk.Phase];
				SubAt = 0.f;
			}
			FRotator Ctl = PC->GetControlRotation();
			const bool bSub = (SubAt -= Dt) <= 0.f;
			switch (Walk.Phase)
			{
			case 0: Doing = TEXT("walk:run"); Ctl.Yaw = Walk.Yaw; Ctl.Pitch = -8.f; A->SetSprintForQA(true); A->BotMove(FVector2D(0.f, 1.f)); break;
			case 1: Doing = TEXT("walk:roll"); Ctl.Yaw = Walk.Yaw; A->BotMove(FVector2D(0.f, 1.f)); if (bSub) { SubAt = 0.5f; Tap(A, TEXT("IA_Roll")); } break;
			case 2: Doing = TEXT("walk:back"); Ctl.Yaw = Walk.Yaw + 180.f; Ctl.Pitch = -12.f; A->SetSprintForQA(false); A->BotMove(FVector2D(0.f, -1.f)); break;
			default: Doing = TEXT("walk:jump"); Ctl.Yaw = Walk.Yaw; Ctl.Pitch = -8.f; A->BotMove(FVector2D(0.f, 1.f)); if (bSub) { SubAt = 0.35f; Tap(A, TEXT("IA_Jump")); } break;
			}
			PC->SetControlRotation(Ctl);
			return true;
		}
		int32 WalkSkips = 0;
		bool bWalkBegun = false;

		// ---------------- the run ----------------
		void Write(ALGGameMode* Mode, bool bDone)
		{
			TMap<FString, int32> ByKind, ByMesh;
			for (const FIncident& I : Incidents) { ++ByKind.FindOrAdd(I.Kind); ++ByMesh.FindOrAdd(I.Kind + TEXT(" ") + I.Mesh); }
			ByKind.KeySort(TLess<FString>());
			ByMesh.ValueSort(TGreater<int32>());
			FString K, M, Ac, List;
			for (const auto& P : ByKind) K += FString::Printf(TEXT("%s\"%s\":%d"), K.IsEmpty() ? TEXT("") : TEXT(","), *P.Key, P.Value);
			for (const auto& P : ByMesh) M += FString::Printf(TEXT("%s\"%s\":%d"), M.IsEmpty() ? TEXT("") : TEXT(","), *Js(P.Key), P.Value);
			for (const auto& P : ActCounts) Ac += FString::Printf(TEXT("%s\"%s\":%d"), Ac.IsEmpty() ? TEXT("") : TEXT(","), *P.Key, P.Value);
			for (const FIncident& I : Incidents) List += (List.IsEmpty() ? TEXT("\n ") : TEXT(",\n ")) + Line(I);
			FString Un;
			for (const FString& U : WalkUntested) Un += FString::Printf(TEXT("%s\"%s\""), Un.IsEmpty() ? TEXT("") : TEXT(","), *Js(U));
			const ALGCharacter* Hero = Mode ? FLGChaosAccess::Arin(Mode) : nullptr;
			const FString WalkPart = bWalk ? FString::Printf(TEXT("\"walk\":{\"targets\":%d,\"walked_into\":%d,\"attempts\":%d,\"no_place_to_start\":%d,\"not_reached\":[%s]},"), WalkTargets.Num(), WalkTested, WalkAttempts, WalkSkips, *Un) : FString();
			const FString Out = FString::Printf(TEXT("{\"map\":\"%s\",\"chapter\":%d,\"seed\":%d,\"finished\":%s,%s\"push_outs\":%d,\"game_minutes\":%.2f,\"frames\":%d,\"episodes\":%d,\"actions\":%d,\"foes_spawned\":%d,\"metres\":%.0f,\"cells_4m\":%d,\"scenery\":%d,\"query_only_bodies\":%d,\"incidents\":%d,\"by_kind\":{%s},\"by_mesh\":{%s},\"actions_by_kind\":{%s},\"list\":[%s\n]}\n"),
				*Map, Chapter, Seed, bDone ? TEXT("true") : TEXT("false"), *WalkPart, Hero ? Hero->PushOuts : -1, T / 60.f, Frames, Episodes, Acts, FoesSpawned, Travelled / 100.f, Cells.Num(), Scenery.Num(), QABodies, Incidents.Num(), *K, *M, *Ac, *List);
			FFileHelper::SaveStringToFile(Out, *FPaths::Combine(Dir, FString::Printf(TEXT("%s-%s.json"), bWalk ? TEXT("walk") : bDrive ? TEXT("chaos") : TEXT("watch"), *Stem())), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
			if (bDone) UE_LOG(LogLastGod, Log, TEXT("Chaos %s seed %d: %.1f game minutes, %d episodes, %d actions, %.0f m, %d incidents {%s}"), *Map, Seed, T / 60.f, Episodes, Acts, Travelled / 100.f, Incidents.Num(), *K);
		}

		bool LoadSpots()
		{
			TArray<FString> Lines;
			if (!FFileHelper::LoadFileToStringArray(Lines, *RevisitFile)) return false;
			auto Nums = [](const FString& L, const TCHAR* Key, double Out[3])
			{
				const int32 At = L.Find(FString::Printf(TEXT("\"%s\":["), Key));
				if (At < 0) return false;
				FString Rest = L.Mid(At + FCString::Strlen(Key) + 4);
				int32 End = 0;
				if (!Rest.FindChar(TEXT(']'), End)) return false;
				TArray<FString> Parts;
				Rest.Left(End).ParseIntoArray(Parts, TEXT(","));
				if (Parts.Num() < 3) return false;
				for (int32 I = 0; I < 3; ++I) Out[I] = FCString::Atod(*Parts[I]);
				return true;
			};
			for (const FString& L : Lines)
			{
				// (this map's lines only)
				if (!L.Contains(FString::Printf(TEXT("\"map\":\"%s\""), *Map))) continue;
				double At[3], Rt[3], Ct[3];
				if (!Nums(L, TEXT("at"), At) || !Nums(L, TEXT("rot"), Rt) || !Nums(L, TEXT("control"), Ct)) continue;
				FSpot S;
				const int32 KAt = L.Find(TEXT("\"kind\":\""));
				if (KAt >= 0) { S.Kind = L.Mid(KAt + 8); int32 E = 0; if (S.Kind.FindChar(TEXT('"'), E)) S.Kind = S.Kind.Left(E); }
				S.At = FVector(At[0], At[1], At[2]);
				S.Rot = FRotator(Rt[0], Rt[1], Rt[2]);
				S.Ctl = FRotator(Ct[0], Ct[1], Ct[2]);
				Spots.Add(S);
			}
			return Spots.Num() > 0;
		}

		// false: done
		bool Revisit(ALGGameMode* Mode, ALGCharacter* A, float Dt)
		{
			APlayerController* PC = Cast<APlayerController>(A->GetController());
			if (!PC) return true;
			if (SpotIndex < 0 || (SpotT += Dt) > 1.6f)
			{
				if (++SpotIndex >= Spots.Num()) return false;
				const FSpot& S = Spots[SpotIndex];
				A->ResetForQA();
				A->SetActorLocation(S.At, false, nullptr, ETeleportType::TeleportPhysics);
				A->SetActorRotation(S.Rot);
				PC->SetControlRotation(S.Ctl);
				A->GetCharacterMovement()->StopMovementImmediately();
				if (PC->PlayerCameraManager) PC->PlayerCameraManager->SetGameCameraCutThisFrame();
				SpotT = 0.f;
				bShotTaken = false;
			}
			else if (!bShotTaken && SpotT > 1.1f)
			{
				bShotTaken = true;
				const FVector Now = A->GetActorLocation();
				FScreenshotRequest::RequestScreenshot(FPaths::Combine(Dir, FString::Printf(TEXT("revisit-%s-%03d-%s.png"), *Map, SpotIndex, *Spots[SpotIndex].Kind)), false, false);
				UE_LOG(LogLastGod, Log, TEXT("Chaos revisit %d %s: put at %s, stands at %s (moved %.0f cm)"), SpotIndex, *Spots[SpotIndex].Kind, *Spots[SpotIndex].At.ToCompactString(), *Now.ToCompactString(), FVector::Dist(Now, Spots[SpotIndex].At));
			}
			return true;
		}
		bool bShotTaken = false;

		// false: the run is over
		bool Tick(ALGGameMode* Mode, float Dt)
		{
			ALGCharacter* A = FLGChaosAccess::Arin(Mode);
			UWorld* W = Mode->GetWorld();
			if (!A || !W) return true;
			// (once the loading screen is down and the camera guard has made its own pass over the collision-less props)
			if (const APlayerController* PC = W->GetFirstPlayerController())
				if (const ALGHUD* Hud = Cast<ALGHUD>(PC->GetHUD()); Hud && Hud->IsLoadingGateUp()) return true;
			if (!bStarted && (W->GetTimeSeconds() < 3.f || !A->bGuardInstalled)) return true;
			if (!bReady)
			{
				bReady = true;
				Chapter = Mode->GetChapter();
				if (bDrive || bRevisit)
				{
					if (ULGProgressSubsystem* Pr = W->GetSubsystem<ULGProgressSubsystem>()) Pr->UnlockAll();
					A->UnlockTethers();
					A->UnlockFire();
					// the arenas the chapters dress at a beat (the story is held back)
					// (part 12 plays on the same lake with nothing dressed: Mardun's slabs would stand in its open ice. Part 13's ground
					// is an arena too, off the lake, and its beats put it up: a run of the coast needs the beats)
					if (Map.Contains(TEXT("Chapter2")) && !LGCore::IsBookTwo(Chapter)) ALGChapterDirector::MakeArenaIn(W, TEXT("glasswater"));
					if (Map.Contains(TEXT("Chapter1")) && Chapter == LGCore::BookTwoFirstChapter) ALGChapterDirector::MakeArenaIn(W, TEXT("booktwo_climb"));
					if (GEngine) GEngine->bEnableOnScreenDebugMessages = false;
				}
				if (bRevisit && !LoadSpots()) { UE_LOG(LogLastGod, Warning, TEXT("Chaos revisit: no incidents of %s in %s"), *Map, *RevisitFile); return false; }
				UE_LOG(LogLastGod, Log, TEXT("Chaos: %s chapter %d, seed %d, %s, %.0f game minutes, files in %s"), *Map, Chapter, Seed, bRevisit ? TEXT("revisit") : bWalk ? TEXT("the walk test") : bDrive ? TEXT("driving") : TEXT("watching"), Minutes, *Dir);
			}
			Dt = FMath::Min(Dt, 0.1f);
			T += Dt;
			++Frames;
			if (bRevisit)
			{
				Scan(W, ALGPlayBounds::Get(W));
				return Revisit(Mode, A, Dt);
			}
			Watch(Mode, A, Dt);
			if (bWalk)
			{
				if (!DriveWalk(Mode, A, Dt)) { LetGo(A); Write(Mode, true); bWritten = true; return false; }
				if ((WriteAt -= Dt) <= 0.f) { WriteAt = 60.f; Write(Mode, false); }
			}
			else if (bDrive)
			{
				Drive(Mode, A, Dt);
				if (T >= Minutes * 60.f) { LetGo(A); Write(Mode, true); bWritten = true; return false; }
				if ((WriteAt -= Dt) <= 0.f) { WriteAt = 60.f; Write(Mode, false); }
			}
			return true;
		}
		bool bReady = false;
		float WriteAt = 60.f;
	};

	TUniquePtr<FRun> GRun;
	// -1 unread, 0 off, 1 the watch alone, 2 the chaos driver (or its walk test: -devChaosWalk beside -devChaos=), 3 revisit
	int32 GState = -1;

	int32 State()
	{
		if (GState < 0)
		{
			FString D;
			const TCHAR* C = LGLaunch::Line();
#if !UE_BUILD_SHIPPING // store builds carry no test writers (Tools/shipping_strip_gate.py)
			GState = FParse::Value(C, TEXT("devChaosRevisit="), D) ? 3 : FParse::Value(C, TEXT("devChaos="), D) ? 2 : FParse::Value(C, TEXT("devIncidents="), D) ? 1 : 0;
#else
			GState = 0;
#endif
		}
		return GState;
	}
}

bool LGChaos::Active() { return State() > 0; }
bool LGChaos::Driving() { return State() >= 2; }

void LGChaos::Start(ALGGameMode* Mode)
{
	if (!Active() || !Mode) return;
#if !UE_BUILD_SHIPPING // store builds carry no test writers (Tools/shipping_strip_gate.py)
	GRun = MakeUnique<FRun>();
	const TCHAR* C = LGLaunch::Line();
	if (!FParse::Value(C, TEXT("devChaos="), GRun->Dir)) FParse::Value(C, TEXT("devIncidents="), GRun->Dir);
	GRun->bRevisit = FParse::Value(C, TEXT("devChaosRevisit="), GRun->RevisitFile);
	GRun->bDrive = State() == 2;
	GRun->bWalk = GRun->bDrive && FParse::Param(C, TEXT("devChaosWalk"));
	FParse::Value(C, TEXT("devChaosSeed="), GRun->Seed);
	FParse::Value(C, TEXT("devChaosMinutes="), GRun->Minutes);
	GRun->Rng.Initialize(GRun->Seed * 7919 + 17);
	GRun->Map = Mode->GetWorld()->GetMapName();
	GRun->Map.RemoveFromStart(Mode->GetWorld()->StreamingLevelsPrefix);
	GRun->Chapter = Mode->GetChapter();
	IFileManager::Get().MakeDirectory(*FPaths::Combine(GRun->Dir, TEXT("shots")), true);
	IFileManager::Get().Delete(*FPaths::Combine(GRun->Dir, FString::Printf(TEXT("incidents-%s.jsonl"), *GRun->Stem())), false, true, true);
#endif
}

void LGChaos::Tick(ALGGameMode* Mode, float Dt)
{
	if (!GRun || !Mode) return;
	if (!GRun->Tick(Mode, Dt))
	{
		GRun.Reset();
		FGenericPlatformMisc::RequestExit(false);
	}
}

void LGChaos::Stop()
{
	// (the watch alone ends with the map: its list is written then)
	if (GRun && !GRun->bWritten && !GRun->bRevisit && GRun->bStarted) GRun->Write(nullptr, false);
	GRun.Reset();
}
#else
bool LGChaos::Active() { return false; }
bool LGChaos::Driving() { return false; }
void LGChaos::Start(ALGGameMode*) {}
void LGChaos::Tick(ALGGameMode*, float) {}
void LGChaos::Stop() {}
#endif
