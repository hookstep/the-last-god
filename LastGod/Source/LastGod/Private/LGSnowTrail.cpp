// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGSnowTrail.h"
#include "LastGod.h"
#include "LGEnemy.h"
#include "LGFX.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Materials/MaterialParameterCollection.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

namespace
{
	const FName FootBones[2] = { TEXT("foot_l"), TEXT("foot_r") };
	const FName WindowParam(TEXT("TrailWindow"));
}

void ULGSnowTrailSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (!InWorld.IsGameWorld()) return;
	Trail = LoadObject<UTextureRenderTarget2D>(nullptr, TEXT("/Game/Materials/Snow/RT_SnowTrail.RT_SnowTrail"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	Spare = LoadObject<UTextureRenderTarget2D>(nullptr, TEXT("/Game/Materials/Snow/RT_SnowTrailB.RT_SnowTrailB"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	Params = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Materials/Snow/MPC_SnowTrail.MPC_SnowTrail"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	Puff = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/VFX/NS_SnowKick.NS_SnowKick"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Trail || !Spare || !Params || FParse::Param(LGLaunch::Line(), TEXT("devNoTrails"))) return;
	// the brush: a soft oval footprint (deepest at the heel and ball), drawn once into a small transient texture
	const int32 N = 64;
	Brush = UTexture2D::CreateTransient(N, N, PF_B8G8R8A8);
	if (!Brush) return;
	FTexture2DMipMap& Mip = Brush->GetPlatformData()->Mips[0];
	FColor* Px = static_cast<FColor*>(Mip.BulkData.Lock(LOCK_READ_WRITE));
	for (int32 Y = 0; Y < N; ++Y)
		for (int32 X = 0; X < N; ++X)
		{
			const float U = (X + 0.5f) / N * 2.f - 1.f, V = (Y + 0.5f) / N * 2.f - 1.f;
			const float D = FMath::Sqrt(U * U + V * V);
			const float Rim = FMath::Clamp((1.f - D) / 0.35f, 0.f, 1.f);
			const float Heel = 0.8f + 0.2f * FMath::Abs(U);
			const uint8 C = static_cast<uint8>(FMath::Clamp(Rim * Rim * (3.f - 2.f * Rim) * Heel, 0.f, 1.f) * 255.f);
			Px[Y * N + X] = FColor(C, C, C, 255);
		}
	Mip.BulkData.Unlock();
	Brush->UpdateResource();
	UKismetRenderingLibrary::ClearRenderTarget2D(this, Trail, FLinearColor::Black);
	UKismetRenderingLibrary::ClearRenderTarget2D(this, Spare, FLinearColor::Black);
	bReady = true;
	UE_LOG(LogLastGod, Log, TEXT("SnowTrail: on (%dx%d over %.0f m)"), Trail->SizeX, Trail->SizeY, Window / 100.f);
}

void ULGSnowTrailSubsystem::Recentre(const FVector2D& NewCentre)
{
	const float Res = static_cast<float>(Trail->SizeX);
	const bool bCarry = Centre.X < 1e8;
	if (bCarry)
	{
		// the old prints, shifted, into the spare; then back (the material samples RT_SnowTrail only)
		const FVector2D Shift = (Centre - NewCentre) / Window * Res;
		UKismetRenderingLibrary::ClearRenderTarget2D(this, Spare, FLinearColor::Black);
		UCanvas* Canvas = nullptr;
		FVector2D Size;
		FDrawToRenderTargetContext Ctx;
		UKismetRenderingLibrary::BeginDrawCanvasToRenderTarget(this, Spare, Canvas, Size, Ctx);
		if (Canvas) Canvas->K2_DrawTexture(Trail, Shift, FVector2D(Res), FVector2D::ZeroVector, FVector2D::UnitVector, FLinearColor::White, BLEND_Opaque);
		UKismetRenderingLibrary::EndDrawCanvasToRenderTarget(this, Ctx);
		UKismetRenderingLibrary::ClearRenderTarget2D(this, Trail, FLinearColor::Black);
		UKismetRenderingLibrary::BeginDrawCanvasToRenderTarget(this, Trail, Canvas, Size, Ctx);
		if (Canvas) Canvas->K2_DrawTexture(Spare, FVector2D::ZeroVector, FVector2D(Res), FVector2D::ZeroVector, FVector2D::UnitVector, FLinearColor::White, BLEND_Opaque);
		UKismetRenderingLibrary::EndDrawCanvasToRenderTarget(this, Ctx);
	}
	Centre = NewCentre;
	UKismetMaterialLibrary::SetVectorParameterValue(this, Params, WindowParam, FLinearColor(Centre.X, Centre.Y, Window, 1.f));
}

void ULGSnowTrailSubsystem::Stamp(const FVector& At, float Yaw, float Size, float Depth)
{
	Pending.Add(FPending{ FVector2D(At.X, At.Y), Yaw, Size, Depth });
}

void ULGSnowTrailSubsystem::TrackFeet(ACharacter* Who, float Dt)
{
	USkeletalMeshComponent* Mesh = Who ? Who->GetMesh() : nullptr;
	if (!Mesh || !Mesh->GetSkeletalMeshAsset() || Mesh->bHiddenInGame) return;
	TArray<FFoot>& State = Feet.FindOrAdd(Who);
	State.SetNum(2);
	const float Scale = Who->GetActorScale3D().Z;
	const float Speed = Who->GetVelocity().Size2D();
	FCollisionQueryParams Query(SCENE_QUERY_STAT(LGSnowTrail), false, Who);
	for (int32 I = 0; I < 2; ++I)
	{
		if (Mesh->GetBoneIndex(FootBones[I]) == INDEX_NONE) continue;
		const FVector F = Mesh->GetSocketLocation(FootBones[I]);
		FHitResult Hit;
		if (!GetWorld()->LineTraceSingleByObjectType(Hit, F + FVector(0, 0, 40.f * Scale), F - FVector(0, 0, 60.f * Scale), FCollisionObjectQueryParams(ECC_WorldStatic), Query))
		{
			State[I].bDown = false;
			continue;
		}
		const bool bDown = F.Z - Hit.ImpactPoint.Z < 14.f * Scale;
		if (bDown && !State[I].bDown && FVector::Dist2D(F, State[I].Last) > 18.f * Scale)
		{
			Stamp(Hit.ImpactPoint, Who->GetActorRotation().Yaw, 30.f * Scale, Speed > 420.f ? 0.85f : 0.6f);
			State[I].Last = F;
			// a little snow kicked off the step when running (Arin) or striding (a giant)
			if (Puff && (Speed > 380.f || Scale > 1.5f))
				UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, ULGFXSubsystem::GroundOf(this, Puff), Hit.ImpactPoint, FRotator(0.f, Who->GetActorRotation().Yaw, 0.f), FVector(0.22f * Scale), true, true, ENCPoolMethod::AutoRelease);
		}
		State[I].bDown = bDown;
	}
}

void ULGSnowTrailSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* World = GetWorld();
	ACharacter* Arin = World ? Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(World, 0)) : nullptr;
	if (!Arin) return;
	const FVector P = Arin->GetActorLocation();
	const FVector2D Want(FMath::GridSnap(P.X, static_cast<double>(Step)), FMath::GridSnap(P.Y, static_cast<double>(Step)));
	if (FVector2D::Distance(Want, Centre) > Step * 0.5f) Recentre(Want);
	TrackFeet(Arin, DeltaTime);
	for (TActorIterator<ALGEnemy> It(World); It; ++It)
		if (!It->IsHidden() && FVector::DistSquared2D(It->GetActorLocation(), P) < FMath::Square(2500.f)) TrackFeet(*It, DeltaTime);
	for (auto F = Feet.CreateIterator(); F; ++F)
		if (!F->Key.IsValid()) F.RemoveCurrent();
	if (Pending.Num() == 0) return;
	const float Res = static_cast<float>(Trail->SizeX);
	UCanvas* Canvas = nullptr;
	FVector2D Size;
	FDrawToRenderTargetContext Ctx;
	UKismetRenderingLibrary::BeginDrawCanvasToRenderTarget(this, Trail, Canvas, Size, Ctx);
	if (Canvas)
		for (const FPending& S : Pending)
		{
			const FVector2D Pix = ((S.Pos - Centre) / Window + FVector2D(0.5f)) * Res;
			// the oval: its length along the walker's facing (canvas rotation is about the tile's centre)
			const FVector2D Dim(S.Size * 0.45f / Window * Res, S.Size / Window * Res);
			Canvas->K2_DrawTexture(Brush, Pix - Dim * 0.5f, Dim, FVector2D::ZeroVector, FVector2D::UnitVector, FLinearColor(S.Depth, S.Depth, S.Depth, 1.f), BLEND_Additive, S.Yaw + 90.f, FVector2D(0.5f, 0.5f));
		}
	UKismetRenderingLibrary::EndDrawCanvasToRenderTarget(this, Ctx);
	Pending.Reset();
}
