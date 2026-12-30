// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// QA only. -devWalkProbe=<file.tsv> sweeps Arin's own capsule, on his own collision channel and responses, into every
// solid-looking mesh and mesh instance near him from four sides, after the level and every gameplay system has set its
// collision, and writes one line per target: BLOCKS when all the sides that could be tried stop the capsule on it,
// THROUGH when one side passes. -devWalkProbeAt=<s> (12) waits that long first, -devWalkProbeRange=<cm> (9000) around
// Arin. The game quits after. 1.0.35: a kind column (mound: a snow mound, LGCore::PropRules::IsSnowMound; arch: a wall
// with a doorway; prop), and per wall with a doorway three more lines: Arin's capsule swept through the wall's
// thickness at each end pillar ("arch-pillar", BLOCKS is right) and through the middle of the doorway.
// -devNoArchPillars and -devNoMoundSolid (LGCameraGuard.cpp) give the 1.0.34 collision for a "before" run of the same
// build
#include "LGWalkProbe.h"
#include "LastGod.h"
#include "LGCore/LGPropRules.h"

#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "Engine/HitResult.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "UObject/UObjectIterator.h"

#if !UE_BUILD_SHIPPING
namespace
{
	struct FTarget { UPrimitiveComponent* C = nullptr; int32 Inst = INDEX_NONE; FBox Box; FString Mesh; };
}

void LGWalkProbe::Tick(UWorld* W, ACharacter* A)
{
	static FString Out;
	static bool bRead = false, bDone = false;
	static double T0 = -1.0;
	if (!bRead) { bRead = true; FParse::Value(LGLaunch::Line(), TEXT("devWalkProbe="), Out); }
	if (Out.IsEmpty() || bDone || !W || !A) return;
	if (T0 < 0.0) T0 = W->GetTimeSeconds();
	float Wait = 12.f, Range = 9000.f;
	FParse::Value(LGLaunch::Line(), TEXT("devWalkProbeAt="), Wait);
	FParse::Value(LGLaunch::Line(), TEXT("devWalkProbeRange="), Range);
	if (W->GetTimeSeconds() - T0 < Wait) return;
	bDone = true;

	const UCapsuleComponent* Cap = A->GetCapsuleComponent();
	const float Rad = Cap->GetScaledCapsuleRadius(), Half = Cap->GetScaledCapsuleHalfHeight();
	const float Step = A->GetCharacterMovement() ? A->GetCharacterMovement()->MaxStepHeight : 45.f;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LGWalkProbe), false, A);
	FCollisionResponseParams RP;
	RP.CollisionResponse = Cap->GetCollisionResponseToChannels();
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(Rad, Half);
	const FVector Me = A->GetActorLocation();

	TArray<FTarget> Ts;
	auto Consider = [&](UPrimitiveComponent* C, int32 Inst, const FBox& B, const FString& Mesh)
	{
		const FVector E = B.GetExtent();
		if (FMath::Max(E.X, E.Y) < 30.f || FMath::Max(E.X, E.Y) > 2500.f || E.Z * 2.f < Step + 15.f) return;
		if (FVector::Dist2D(B.GetCenter(), Me) > Range) return;
		Ts.Add({ C, Inst, B, Mesh });
	};
	for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
	{
		UStaticMeshComponent* C = *It;
		if (!C || C->GetWorld() != W || !C->IsRegistered() || !C->IsVisible() || C->bHiddenInGame || !C->GetStaticMesh()) continue;
		if (const AActor* O = C->GetOwner(); O && O->IsA<APawn>()) continue;
		if (Cast<USkeletalMeshComponent>(C->GetAttachParent())) continue;
		const FString Mesh = C->GetStaticMesh()->GetName();
		if (UInstancedStaticMeshComponent* I = Cast<UInstancedStaticMeshComponent>(C))
		{
			for (int32 K = 0; K < I->GetInstanceCount(); ++K)
			{
				FTransform X;
				if (I->GetInstanceTransform(K, X, true)) Consider(C, K, C->GetStaticMesh()->GetBoundingBox().TransformBy(X), Mesh);
			}
		}
		else Consider(C, INDEX_NONE, C->Bounds.GetBox(), Mesh);
	}

	FString Lines = TEXT("result\tblocked\ttried\tmesh\towner\tclass\tinstance\tcx\tcy\tcz\tex\tey\tez\tenabled\tpawn\tobject\tdist_from_arin\tkind\n");
	auto KindOf = [](const FString& Mesh) { const std::string N = TCHAR_TO_UTF8(*Mesh); return LGCore::PropRules::IsSnowMound(N) ? TEXT("mound") : LGCore::PropRules::IsDoorArch(N) ? TEXT("arch") : TEXT("prop"); };
	int32 Through = 0;
	for (const FTarget& T : Ts)
	{
		const FVector Ctr = T.Box.GetCenter(), E = T.Box.GetExtent();
		const float R = FMath::Max(E.X, E.Y);
		int32 Tried = 0, Blocked = 0;
		for (const FVector2D D : { FVector2D(1, 0), FVector2D(-1, 0), FVector2D(0, 1), FVector2D(0, -1) })
		{
			const FVector S2(Ctr.X + D.X * (R + Rad + 60.f), Ctr.Y + D.Y * (R + Rad + 60.f), 0.f);
			FHitResult G;
			if (!W->LineTraceSingleByChannel(G, FVector(S2.X, S2.Y, T.Box.Max.Z + 300.f), FVector(S2.X, S2.Y, T.Box.Min.Z - 600.f), ECC_Visibility, Q)) continue;
			if (G.GetComponent() == T.C) continue; // (the prop itself covers that side)
			const FVector Start(S2.X, S2.Y, G.ImpactPoint.Z + Half + 8.f);
			// (only where a standing Arin's body reaches the prop: a cliff far below or above the ground there is not "walked into")
			if (Start.Z - Half > T.Box.Max.Z - Step || Start.Z + Half < T.Box.Min.Z) continue;
			TArray<FOverlapResult> Ov;
			if (W->OverlapMultiByChannel(Ov, Start, FQuat::Identity, Cap->GetCollisionObjectType(), FCollisionShape::MakeCapsule(Rad - 2.f, Half - 2.f), Q, RP))
			{
				bool bStuck = false;
				for (const FOverlapResult& O : Ov) if (O.bBlockingHit) { bStuck = true; break; }
				if (bStuck) continue; // (no room to stand there)
			}
			const FVector End(Ctr.X, Ctr.Y, Start.Z);
			++Tried;
			TArray<FHitResult> Hits;
			W->SweepMultiByChannel(Hits, Start, End, FQuat::Identity, Cap->GetCollisionObjectType(), Shape, Q, RP);
			for (const FHitResult& H : Hits)
				if (H.bBlockingHit && H.GetComponent() == T.C && (T.Inst == INDEX_NONE || H.Item == T.Inst)) { ++Blocked; break; }
				else if (H.bBlockingHit) { ++Blocked; break; } // (something else stops him first: the prop is not reached that way)
		}
		if (Tried == 0) continue;
		const bool bThrough = Blocked < Tried;
		Through += bThrough ? 1 : 0;
		const ECollisionEnabled::Type En = T.C->GetCollisionEnabled();
		Lines += FString::Printf(TEXT("%s\t%d\t%d\t%s\t%s\t%s\t%d\t%.0f\t%.0f\t%.0f\t%.0f\t%.0f\t%.0f\t%d\t%d\t%d\t%.0f\t%s\n"), bThrough ? TEXT("THROUGH") : TEXT("BLOCKS"), Blocked, Tried, *T.Mesh,
			T.C->GetOwner() ? *T.C->GetOwner()->GetName() : TEXT("-"), *T.C->GetClass()->GetName(), T.Inst, Ctr.X, Ctr.Y, Ctr.Z, E.X, E.Y, E.Z,
			static_cast<int32>(En), static_cast<int32>(T.C->GetCollisionResponseToChannel(Cap->GetCollisionObjectType())), static_cast<int32>(T.C->GetCollisionObjectType()), FVector::Dist2D(Ctr, Me), KindOf(T.Mesh));
	}
	// each wall with a doorway, at its pillars and through its doorway, along the wall's thickness (both ways)
	int32 Sealed = 0, PillarThrough = 0;
	for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
	{
		UStaticMeshComponent* C = *It;
		if (!C || C->GetWorld() != W || !C->IsRegistered() || !C->IsVisible() || C->bHiddenInGame || C->IsA<UInstancedStaticMeshComponent>() || !C->GetStaticMesh()) continue;
		const FString Mesh = C->GetStaticMesh()->GetName();
		if (!LGCore::PropRules::IsDoorArch(TCHAR_TO_UTF8(*Mesh)) || FVector::Dist2D(C->Bounds.Origin, Me) > Range) continue;
		const FBox L = C->GetStaticMesh()->GetBoundingBox();
		const FTransform ArchX = C->GetComponentTransform();
		const FVector Sc = ArchX.GetScale3D().GetAbs();
		if (Sc.X < KINDA_SMALL_NUMBER || Sc.Y < KINDA_SMALL_NUMBER) continue;
		const bool bAlongX = (L.Max.X - L.Min.X) * Sc.X >= (L.Max.Y - L.Min.Y) * Sc.Y;
		const float Len0 = bAlongX ? L.Min.X : L.Min.Y, Len1 = bAlongX ? L.Max.X : L.Max.Y;
		const float D0 = bAlongX ? L.Min.Y : L.Min.X, D1 = bAlongX ? L.Max.Y : L.Max.X;
		const float ArchReach = (Rad + 60.f) / (bAlongX ? Sc.Y : Sc.X);
		// the pillars: the boxes the guard gave the wall, else (a "before" run) the end shares' middles
		TArray<float> At;
		for (USceneComponent* Child : C->GetAttachChildren())
			if (Child && Child->ComponentHasTag(TEXT("LGArchPillar"))) At.Add(static_cast<float>(bAlongX ? Child->GetRelativeLocation().X : Child->GetRelativeLocation().Y));
		if (At.Num() == 0)
			for (const LGCore::PropRules::Box& B : LGCore::PropRules::ArchPillars(L.Min.X, L.Min.Y, L.Min.Z, L.Max.X, L.Max.Y, L.Max.Z, {})) At.Add(bAlongX ? B.Cx : B.Cy);
		struct FLane { float A; bool bDoor; };
		TArray<FLane> Lanes;
		for (float LaneAt : At) Lanes.Add({ LaneAt, false });
		Lanes.Add({ (Len0 + Len1) * 0.5f, true });
		for (const FLane& Lane : Lanes)
		{
			int32 Tried = 0, Hit = 0;
			for (const int32 Sgn : { -1, 1 })
			{
				const float Dfrom = Sgn < 0 ? D0 - ArchReach : D1 + ArchReach, Dto = Sgn < 0 ? D1 + ArchReach : D0 - ArchReach;
				const FVector S2 = ArchX.TransformPosition(bAlongX ? FVector(Lane.A, Dfrom, L.Min.Z) : FVector(Dfrom, Lane.A, L.Min.Z));
				const FVector E2 = ArchX.TransformPosition(bAlongX ? FVector(Lane.A, Dto, L.Min.Z) : FVector(Dto, Lane.A, L.Min.Z));
				FHitResult G;
				if (!W->LineTraceSingleByChannel(G, FVector(S2.X, S2.Y, C->Bounds.GetBox().Max.Z + 300.f), FVector(S2.X, S2.Y, C->Bounds.GetBox().Min.Z - 600.f), ECC_Visibility, Q)) continue;
				const float Z = G.ImpactPoint.Z + Half + 8.f;
				++Tried;
				TArray<FHitResult> Hits;
				W->SweepMultiByChannel(Hits, FVector(S2.X, S2.Y, Z), FVector(E2.X, E2.Y, Z), FQuat::Identity, Cap->GetCollisionObjectType(), Shape, Q, RP);
				for (const FHitResult& H : Hits)
					if (H.bBlockingHit && (H.GetComponent() == C || (H.GetComponent() && H.GetComponent()->GetAttachParent() == C))) { ++Hit; break; }
			}
			if (Tried == 0) continue;
			const TCHAR* Result = Lane.bDoor ? (Hit > 0 ? TEXT("SEALED") : TEXT("OPEN")) : (Hit == Tried ? TEXT("BLOCKS") : TEXT("THROUGH"));
			Sealed += Lane.bDoor && Hit > 0 ? 1 : 0;
			PillarThrough += !Lane.bDoor && Hit < Tried ? 1 : 0;
			const FVector P = ArchX.TransformPosition(bAlongX ? FVector(Lane.A, (D0 + D1) * 0.5f, L.Min.Z) : FVector((D0 + D1) * 0.5f, Lane.A, L.Min.Z));
			Lines += FString::Printf(TEXT("%s\t%d\t%d\t%s\t%s\t%s\t-1\t%.0f\t%.0f\t%.0f\t0\t0\t0\t%d\t%d\t%d\t%.0f\t%s\n"), Result, Hit, Tried, *Mesh,
				C->GetOwner() ? *C->GetOwner()->GetName() : TEXT("-"), *C->GetClass()->GetName(), P.X, P.Y, P.Z, static_cast<int32>(C->GetCollisionEnabled()),
				static_cast<int32>(C->GetCollisionResponseToChannel(Cap->GetCollisionObjectType())), static_cast<int32>(C->GetCollisionObjectType()), FVector::Dist2D(P, Me), Lane.bDoor ? TEXT("arch-door") : TEXT("arch-pillar"));
		}
	}
	UE_LOG(LogLastGod, Log, TEXT("WalkProbe 1.0.35: %d doorways sealed, %d arch pillars let Arin through"), Sealed, PillarThrough);
	FFileHelper::SaveStringToFile(Lines, *Out);
	UE_LOG(LogLastGod, Log, TEXT("WalkProbe: %d targets, %d let Arin through -> %s"), Ts.Num(), Through, *Out);
	FGenericPlatformMisc::RequestExit(false);
}
#else
void LGWalkProbe::Tick(UWorld*, ACharacter*) {}
#endif
