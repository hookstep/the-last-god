// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGSolid.h"
#include "LastGod.h"

#include "LGCameraGuard.h"
#include "LGCore/LGPropRules.h"

#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Animation/SkeletalMeshActor.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "PhysicsEngine/BodySetup.h"

namespace
{
	// the deepest a capsule at P stands inside the closed shapes of static scenery, and the way out of that one
	float Deepest(UWorld* W, const ACharacter* Who, const UCapsuleComponent* Cap, const FVector& P, float Skin, FVector& Push)
	{
		const float Rad = Cap->GetScaledCapsuleRadius(), Half = Cap->GetScaledCapsuleHalfHeight();
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LGSolidPushOut), false, Who);
		FCollisionResponseParams RP;
		RP.CollisionResponse = Cap->GetCollisionResponseToChannels();
		TArray<FOverlapResult> Ov;
		float Deep = 0.f;
		Push = FVector::ZeroVector;
		if (!W->OverlapMultiByChannel(Ov, P, FQuat::Identity, Cap->GetCollisionObjectType(), FCollisionShape::MakeCapsule(FMath::Max(1.f, Rad - Skin), FMath::Max(1.f, Half - Skin)), Q, RP)) return 0.f;
		for (const FOverlapResult& O : Ov)
		{
			UPrimitiveComponent* C = O.GetComponent();
			if (!O.bBlockingHit || !C || C->GetCollisionObjectType() != ECC_WorldStatic) continue;
			if (const AActor* Owner = C->GetOwner(); Owner && Owner->IsA<APawn>()) continue;
			// closed shapes only: a triangle mesh has no inside to be pushed out of (the ground guard looks after the ground)
			const UBodySetup* BS = C->GetBodySetup();
			if (!BS || BS->AggGeom.GetElementCount() == 0 || BS->GetCollisionTraceFlag() == CTF_UseComplexAsSimple) continue;
			FMTDResult MTD;
			if (C->ComputePenetration(MTD, FCollisionShape::MakeCapsule(Rad, Half), P, FQuat::Identity) && MTD.Distance > Deep)
			{
				Deep = static_cast<float>(MTD.Distance);
				Push = MTD.Direction * (MTD.Distance + 0.4);
				// (never down: a hull that reaches under the ground beside a rock gave the shortest way out through the
				// floor, and the ground guard then had to lift him out of the terrain; round 2, the village)
				if (Push.Z < 0.0)
				{
					const FVector Flat(Push.X, Push.Y, 0.0);
					Push = Flat.SizeSquared() > 1.0 ? Flat.GetSafeNormal() * (MTD.Distance + 0.4) : FVector::ZeroVector;
				}
			}
		}
		return Deep;
	}

	// whether a capsule at P is buried in the ground or anything else that collides by its triangles (Deepest leaves
	// those out: they have no inside to measure, but a push must never end in one)
	bool InGround(UWorld* W, const ACharacter* Who, const UCapsuleComponent* Cap, const FVector& P, float Skin)
	{
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LGSolidGround), true, Who);
		FCollisionResponseParams RP;
		RP.CollisionResponse = Cap->GetCollisionResponseToChannels();
		TArray<FOverlapResult> Ov;
		const float Rad = Cap->GetScaledCapsuleRadius(), Half = Cap->GetScaledCapsuleHalfHeight();
		if (!W->OverlapMultiByChannel(Ov, P, FQuat::Identity, Cap->GetCollisionObjectType(), FCollisionShape::MakeCapsule(FMath::Max(1.f, Rad - Skin), FMath::Max(1.f, Half - Skin)), Q, RP)) return false;
		for (const FOverlapResult& O : Ov)
		{
			UPrimitiveComponent* C = O.GetComponent();
			if (!O.bBlockingHit || !C || (C->GetOwner() && C->GetOwner()->IsA<APawn>())) continue;
			const UBodySetup* BS = C->GetBodySetup();
			if (!BS || BS->GetCollisionTraceFlag() == CTF_UseComplexAsSimple || BS->AggGeom.GetElementCount() == 0) return true;
		}
		return false;
	}
}

namespace
{
	int32 GPlacesMoved = 0, GPlacesRefused = 0, GSweepsStopped = 0;

	// the capsule's own channel and answers, with other bodies let through
	FCollisionResponseParams BodyResponses(const UCapsuleComponent* Cap)
	{
		FCollisionResponseParams RP;
		RP.CollisionResponse = Cap->GetCollisionResponseToChannels();
		RP.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
		RP.CollisionResponse.SetResponse(ECC_PhysicsBody, ECR_Ignore);
		RP.CollisionResponse.SetResponse(ECC_Vehicle, ECR_Ignore);
		RP.CollisionResponse.SetResponse(ECC_Destructible, ECR_Ignore);
		return RP;
	}
}

int32 LGSolid::PlacesMoved() { return GPlacesMoved; }
int32 LGSolid::PlacesRefused() { return GPlacesRefused; }
int32 LGSolid::SweepsStopped() { return GSweepsStopped; }

bool LGSolid::Blocked(const ACharacter* Who, const FVector& P, float SkinCm)
{
	const UCapsuleComponent* Cap = Who ? Who->GetCapsuleComponent() : nullptr;
	UWorld* W = Who ? Who->GetWorld() : nullptr;
	if (!Cap || !W) return false;
	const float Rad = Cap->GetScaledCapsuleRadius(), Half = Cap->GetScaledCapsuleHalfHeight();
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LGSolidBlocked), false, Who);
	TArray<FOverlapResult> Ov;
	if (!W->OverlapMultiByChannel(Ov, P, FQuat::Identity, Cap->GetCollisionObjectType(), FCollisionShape::MakeCapsule(FMath::Max(1.f, Rad - SkinCm), FMath::Max(1.f, Half - SkinCm)), Q, BodyResponses(Cap))) return false;
	for (const FOverlapResult& O : Ov)
	{
		const UPrimitiveComponent* C = O.GetComponent();
		if (!O.bBlockingHit || !C || (C->GetOwner() && C->GetOwner()->IsA<APawn>())) continue;
		return true;
	}
	return false;
}

bool LGSolid::PathClear(const ACharacter* Who, const FVector& From, const FVector& To, float SkinCm, const AActor* AlsoIgnore)
{
	const UCapsuleComponent* Cap = Who ? Who->GetCapsuleComponent() : nullptr;
	UWorld* W = Who ? Who->GetWorld() : nullptr;
	if (!Cap || !W) return true;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LGSolidPath), false, Who);
	if (AlsoIgnore) Q.AddIgnoredActor(AlsoIgnore);
	FHitResult Hit;
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(FMath::Max(1.f, Cap->GetScaledCapsuleRadius() - SkinCm), FMath::Max(1.f, Cap->GetScaledCapsuleHalfHeight() - SkinCm));
	return !W->SweepSingleByChannel(Hit, From, To, FQuat::Identity, Cap->GetCollisionObjectType(), Shape, Q, BodyResponses(Cap));
}

bool LGSolid::Place(ACharacter* Who, const FVector& To, const FRotator* Rot, float SearchCm, const FVector* Fallback)
{
	if (!Who) return false;
	auto Put = [&](const FVector& P)
	{
		if (Rot) Who->SetActorLocationAndRotation(P, *Rot, false, nullptr, ETeleportType::TeleportPhysics);
		else Who->SetActorLocation(P, false, nullptr, ETeleportType::TeleportPhysics);
		return true;
	};
	if (!Blocked(Who, To)) return Put(To);
	// the nearest clear place round To (and a little over it), reached from To without passing through a wall
	float Best = 1e9f;
	FVector BestAt = To;
	for (const float R : { 40.f, 80.f, 120.f, 170.f, 240.f })
	{
		if (R > SearchCm + 1.f) break;
		for (const float Up : { 0.f, 40.f, 90.f })
			for (int32 K = 0; K < 12; ++K)
			{
				const float A = K * PI / 6.f;
				const FVector P = To + FVector(FMath::Cos(A) * R, FMath::Sin(A) * R, Up);
				const float D = R + Up * 1.5f;
				if (D >= Best || Blocked(Who, P)) continue;
				Best = D;
				BestAt = P;
			}
		if (Best < 1e8f) break;
	}
	if (Best < 1e8f) { ++GPlacesMoved; return Put(BestAt); }
	if (Fallback && !Blocked(Who, *Fallback)) { ++GPlacesMoved; return Put(*Fallback); }
	++GPlacesRefused;
	UE_LOG(LogTemp, Warning, TEXT("LGSolid: %s not set down at %s: no clear place within %.0f cm"), *Who->GetName(), *To.ToCompactString(), SearchCm);
	if (Rot) Who->SetActorRotation(*Rot);
	return false;
}

float LGSolid::SweepTo(ACharacter* Who, const FVector& To, const FRotator* Rot, const AActor* AlsoIgnore)
{
	const UCapsuleComponent* Cap = Who ? Who->GetCapsuleComponent() : nullptr;
	UWorld* W = Who ? Who->GetWorld() : nullptr;
	if (!Cap || !W) return 0.f;
	const FVector From = Who->GetActorLocation();
	auto Put = [&](const FVector& P)
	{
		if (Rot) Who->SetActorLocationAndRotation(P, *Rot, false, nullptr, ETeleportType::TeleportPhysics);
		else Who->SetActorLocation(P, false, nullptr, ETeleportType::TeleportPhysics);
	};
	const float Len = static_cast<float>(FVector::Dist(From, To));
	if (Len < 0.01f) { if (Rot) Who->SetActorRotation(*Rot); return 1.f; }
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LGSolidSweep), false, Who);
	if (AlsoIgnore) Q.AddIgnoredActor(AlsoIgnore);
	FHitResult Hit;
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(Cap->GetScaledCapsuleRadius(), Cap->GetScaledCapsuleHalfHeight());
	if (!W->SweepSingleByChannel(Hit, From, To, FQuat::Identity, Cap->GetCollisionObjectType(), Shape, Q, BodyResponses(Cap))) { Put(To); return 1.f; }
	if (Hit.bStartPenetrating)
	{
		// (already overlapping something: the move stands if it ends clear, else he stays for PushOut)
		if (!Blocked(Who, To)) { Put(To); return 1.f; }
		++GSweepsStopped;
		if (Rot) Who->SetActorRotation(*Rot);
		return 0.f;
	}
	++GSweepsStopped;
	const float T = FMath::Max(0.f, Hit.Time - 1.f / Len);
	Put(From + (To - From) * T);
	return T;
}

float LGSolid::PushOut(ACharacter* Who, float MinDepthCm)
{
	const UCapsuleComponent* Cap = Who ? Who->GetCapsuleComponent() : nullptr;
	UWorld* W = Who ? Who->GetWorld() : nullptr;
	if (!Cap || !W || Cap->GetCollisionEnabled() == ECollisionEnabled::NoCollision) return 0.f;
	const FVector From = Who->GetActorLocation();
	FVector P = From, Push;
	const float Was = Deepest(W, Who, Cap, P, MinDepthCm, Push);
	if (Was <= MinDepthCm) return 0.f;
	float Now = Was;
	// (out of one shape may be into its neighbour: a few rounds, and never further than a body's own width and a half)
	for (int32 Round = 0; Round < 4 && Now > MinDepthCm; ++Round)
	{
		P += Push;
		Now = Deepest(W, Who, Cap, P, MinDepthCm, Push);
	}
	const float Moved = static_cast<float>(FVector::Dist(P, From));
	// (only a move that leaves him less deep than he was: a pocket between two rocks is left to the next step he takes)
	if (Now >= Was || Moved > Cap->GetScaledCapsuleRadius() * 4.f) return 0.f;
	// (nor a move into the ground or a per-triangle wall he was clear of)
	if (InGround(W, Who, Cap, P, 4.f) && !InGround(W, Who, Cap, From, 4.f)) return 0.f;
	Who->SetActorLocation(P, false, nullptr, ETeleportType::TeleportPhysics);
	return Moved;
}

bool LGSolid::SolidifyProp(UStaticMeshComponent* C)
{
	if (!C || !C->IsRegistered() || !C->IsVisible() || C->bHiddenInGame || C->IsA<UInstancedStaticMeshComponent>()) return false;
	if (C->GetCollisionEnabled() != ECollisionEnabled::NoCollision || !C->GetStaticMesh() || !C->GetBodySetup()) return false;
	// (a piece placed across the story's way (Scripts/collision_fix.py STORY_WAY) stays as the level has it: solid,
	// it stopped the chapter bot for good at Chapter 4's gaps, the Kessa court and the Undernight hall)
	if (C->GetOwner() && C->GetOwner()->ActorHasTag(TEXT("LGStoryWay"))) return false;
	// (nor a piece of Mahadev's court. This pass runs again after every scene, by then the court is there: the hull of what
	// grows in it answered the traces of Arin's feet over the whole floor, and whoever came from a fight walked up to Mahadev and
	// knelt before him with both feet 35 cm in the air, as high as they go. A walk that begins at the temple never showed it)
	if (LGCore::PropRules::OwnBoxes(TCHAR_TO_UTF8(*C->GetStaticMesh()->GetName()))) return false;
	// (and the barrier props the play area spawns at runtime, movable but never moved: the thorn seals round
	// the Tallow scene, whose briars the keyed lens rode inside at three cuts; never a body's own parts)
	if (C->Mobility != EComponentMobility::Static)
	{
		const AActor* O = C->GetOwner();
		if (!LGUE3::R7On() || !O || O->IsA<APawn>() || O->IsA<ASkeletalMeshActor>() || Cast<USkeletalMeshComponent>(C->GetAttachParent())) return false;
	}
	const float R = C->Bounds.SphereRadius;
	const FString N = C->GetStaticMesh()->GetName();
	const float HeightCm = static_cast<float>(C->Bounds.BoxExtent.Z) * 2.f;
	const LGCore::PropRules::EKind Kind = LGCore::PropRules::KindOf(TCHAR_TO_UTF8(*N), HeightCm);
	// (from a barrel up: the Chapter II card's lens rode through one)
	// (no upper size for rock, cliff and wall: the play area's barrier formations are 40-70 m across, were left
	// out by the 30 m limit and never stopped anything where they reach in over the invisible wall)
	if (R < 35.f || (R > 1500.f && Kind != LGCore::PropRules::EKind::Solid)) return false;
	for (const TCHAR* Bad : { TEXT("Plane"), TEXT("Card"), TEXT("Ray"), TEXT("Fog"), TEXT("Sky"), TEXT("Water"), TEXT("Decal"), TEXT("Ember"), TEXT("Glow"), TEXT("Light"), TEXT("Smoke") })
		if (N.Contains(Bad)) return false;
	for (int32 I = 0; I < C->GetNumMaterials(); ++I)
		if (const UMaterialInterface* M = C->GetMaterial(I)) { const EBlendMode B = M->GetBlendMode(); if (B != BLEND_Opaque && B != BLEND_Masked) return false; }
	C->SetCollisionObjectType(ECC_WorldStatic);
	C->SetCollisionResponseToAllChannels(ECR_Ignore);
	C->SetCollisionResponseToChannel(LGUE3::PropsChannel, ECR_Block);
	// (a player walked through the village's rocks): solid scenery, knee high and up, stops bodies too (Arin
	// and the foes) (LGCore/LGPropRules.h)
	bool bBodies = LGCore::PropRules::BlocksBodies(TCHAR_TO_UTF8(*N), HeightCm);
#if !UE_BUILD_SHIPPING
	if (FParse::Param(LGLaunch::Line(), TEXT("devNoMoundSolid")) && LGCore::PropRules::IsSnowMound(TCHAR_TO_UTF8(*N))) bBodies = false;
#endif
	if (bBodies)
	{
		C->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
		// (the view sees through rocks): rock, walls and huts stop the lens's arm and sight as well, as
		// the level's own LGScenery profile does; the arm still passes a snow mound (it pressed the lens against the
		// drifts round Arin) and the guard hides one that covers him
		if (Kind != LGCore::PropRules::EKind::Mound)
		{
			C->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
			C->SetCollisionResponseToChannel(ECC_Camera, ECR_Block);
		}
		C->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	}
	else C->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	return true;
}
