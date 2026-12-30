// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGSurgeFX.h"
#include "LGCharacter.h"
#include "LGGameMode.h"
#include "LGChapter.h"
#include "LGEnemy.h"
#include "LGFlamesRuntime.h"
#include "LGCore/LGFireFx.h"
#include "LastGod.h"

#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "ProceduralMeshComponent.h"
#include "TimerManager.h"

namespace
{
	// the shrine ember's halo (LGGameMode TameShrineEmber): M_Orb on a sphere, additive and soft, so it reads on every tier
	// with no bloom, no light and no Niagara. Parameters: Color, Intensity, Falloff
	UStaticMesh* SurgeBall()
	{
		static TWeakObjectPtr<UStaticMesh> M;
		if (!M.IsValid()) M = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		return M.Get();
	}
	UMaterialInterface* SurgeOrb()
	{
		static TWeakObjectPtr<UMaterialInterface> M;
		if (!M.IsValid()) M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Orb.M_Orb"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		return M.Get();
	}
	// (the emulator gate: the additive orbs alone washed out to a white haze on snow): the game's own point flame, the
	// village fires' NS_Fire (cooked, drawn on every tier), burning along the stream and on what it hits, then put out
	UNiagaraSystem* SurgeFire()
	{
		static TWeakObjectPtr<UNiagaraSystem> S;
		if (!S.IsValid()) S = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/VFX/NS_Fire.NS_Fire"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		return S.Get();
	}
	void SurgeFlameAt(UWorld* World, const FVector& At, float Scale, float Seconds)
	{
		UNiagaraSystem* Sys = SurgeFire();
		if (!World || !Sys) return;
		UNiagaraComponent* N = UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, Sys, At, FRotator::ZeroRotator, FVector(Scale), true, true, ENCPoolMethod::AutoRelease);
		if (!N) return;
		FTimerHandle H;
		const TWeakObjectPtr<UNiagaraComponent> W(N);
		World->GetTimerManager().SetTimer(H, FTimerDelegate::CreateLambda([W]() { if (UNiagaraComponent* C = W.Get()) C->Deactivate(); }), Seconds, false);
	}
	// orange to deep red as a flame ages (Heat 0..1)
	FLinearColor SurgeFlameColor(float Heat) { return FMath::Lerp(FLinearColor(1.f, 0.42f, 0.075f), FLinearColor(0.92f, 0.13f, 0.02f), FMath::Clamp(Heat, 0.f, 1.f)); }

	UStaticMeshComponent* SurgeMakePuff(AActor* Owner, UMaterialInstanceDynamic*& OutMid)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Owner);
		C->SetStaticMesh(SurgeBall());
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->bAffectDistanceFieldLighting = false;
		C->SetReceivesDecals(false);
		C->SetCanEverAffectNavigation(false);
		C->SetupAttachment(Owner->GetRootComponent());
		C->SetUsingAbsoluteLocation(true);
		C->SetUsingAbsoluteScale(true);
		C->RegisterComponent();
		OutMid = UMaterialInstanceDynamic::Create(SurgeOrb(), C);
		OutMid->SetScalarParameterValue(TEXT("Falloff"), LGCore::SurgeFx::GlowFalloff);
		OutMid->SetScalarParameterValue(TEXT("Intensity"), 0.f);
		C->SetMaterial(0, OutMid);
		C->SetVisibility(false);
		return C;
	}

	void SurgePlace(UStaticMeshComponent* C, UMaterialInstanceDynamic* M, const LGCore::SurgeFx::Puff& P, const FVector& At)
	{
		if (!C || !M) return;
		if (!P.bAlive || P.Intensity <= 0.01f) { if (C->IsVisible()) C->SetVisibility(false); return; }
		if (!C->IsVisible()) C->SetVisibility(true);
		C->SetWorldLocation(At);
		// (a blow struck close to the lens: the light stays a light on the man, it never fills the picture)
		const APlayerController* PC = C->GetWorld() ? C->GetWorld()->GetFirstPlayerController() : nullptr;
		const float Radius = PC && PC->PlayerCameraManager ? LGCore::SurgeFx::LensRadius(P.RadiusCm, static_cast<float>(FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(), At))) : P.RadiusCm;
		C->SetWorldScale3D(FVector(FMath::Max(0.05f, Radius / 50.f)));
		M->SetVectorParameterValue(TEXT("Color"), SurgeFlameColor(P.Heat));
		M->SetScalarParameterValue(TEXT("Intensity"), P.Intensity * LGCore::SurgeFx::GlowGain);
	}
}

// ---------------------------------------------------------------- the flame stream
ALGSurgeBlast::ALGSurgeBlast()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetActorEnableCollision(false);
	InitialLifeSpan = LGCore::SurgeFx::BlastLife + 0.5f; // never outlives a missed Init
}

ALGSurgeBlast* ALGSurgeBlast::Spawn(UWorld* World, const FVector& Origin, const FVector& Dir, float RangeCm, float Strength, float FirstFoeCm, USkeletalMeshComponent* Arin)
{
	if (!World || !SurgeBall() || !SurgeOrb()) return nullptr;
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ALGSurgeBlast* B = World->SpawnActor<ALGSurgeBlast>(Origin, FRotator::ZeroRotator, P);
	if (B) B->Init(Origin, Dir.GetSafeNormal2D(), RangeCm, Strength, FirstFoeCm, Arin);
	return B;
}

void ALGSurgeBlast::Init(const FVector& InOrigin, const FVector& InDir, float InRange, float InStrength, float FirstFoeCm, USkeletalMeshComponent* Arin)
{
	Origin = InOrigin;
	Dir = InDir.IsNearlyZero() ? FVector::ForwardVector : InDir;
	Range = FMath::Clamp(InRange, 300.f, 1200.f);
	Strength = InStrength;
	if (LGFlames::On())
	{
		// it runs along the ground from a step before Arin, opening like the blow's cone; the ground is asked once, in three lanes. Where
		// a ray begins inside something (the gate's invisible wall) that is not the ground, and it never leaves the ground Arin stands
		// on by a jump: over a wall's top or down a cliff it goes on as it went
		namespace FL = LGCore::Flames;
		constexpr float Stands = -1.2f; // his feet, under his chest
		const FVector Feet = Origin - Dir * 60.f, Right = FVector::CrossProduct(FVector::UpVector, Dir);
		float Under[FL::WaveLanes * FL::WaveSteps], Last = Stands;
		const auto Ask = [&](int32 K, int32 Lane, float Near, float Jump)
		{
			const FVector P = Feet + Dir * (FL::WaveStepAt(K) * 100.f) + Right * (FL::WaveLane(K, Lane) * 100.f);
			float Z = 0.f;
			if (!LGFlames::GroundAt(GetWorld(), P, 60.f, 400.f, Z)) return Near;
			Z = (Z - static_cast<float>(Feet.Z)) / 100.f;
			return FMath::Abs(Z - Near) > Jump ? Near : Z;
		};
		for (int32 K = 0; K < FL::WaveSteps; ++K)
		{
			Last = Under[(FL::WaveLanes / 2) * FL::WaveSteps + K] = Ask(K, FL::WaveLanes / 2, Last, 0.7f);
			for (const int32 Lane : { 0, FL::WaveLanes - 1 }) Under[Lane * FL::WaveSteps + K] = Ask(K, Lane, Last, 0.6f);
		}
		const float Base = Under[(FL::WaveLanes / 2) * FL::WaveSteps];
		for (float& Z : Under) Z -= Base;
		UE_LOG(LogLastGod, Verbose, TEXT("Fire: FIRE's first step %.2f m under Arin's chest, its last %.2f"), -Base, -Base - Under[(FL::WaveLanes / 2 + 1) * FL::WaveSteps - 1]);
		const int32 Seed = static_cast<int32>(GetUniqueID() & 1023);
		Wave = LGFlames::Light(this, nullptr, NAME_None, Feet + FVector(0.f, 0.f, Base * 100.f), static_cast<float>(Dir.Rotation().Yaw), FL::Wave(Strength, LGFlames::Low(), Under, Seed, FirstFoeCm / 100.f), 1.f, FL::SootSeconds, 0.3f);
		if (Wave && Arin)
			for (const TCHAR* Bone : { TEXT("hand_l"), TEXT("hand_r") })
				if (Arin->GetBoneIndex(FName(Bone)) != INDEX_NONE)
					if (UProceduralMeshComponent* F = LGFlames::Light(this, Arin, FName(Bone), FVector::ZeroVector, 0.f, FL::Hands(LGFlames::Low(), Seed + Hands.Num()), 1.f, 0.35f, 0.1f)) Hands.Add(F);
		if (Wave) { SetLifeSpan(FL::SootSeconds + 1.f); return; }
	}
	for (int32 I = 0; I < LGCore::SurgeFx::BlastPuffs; ++I)
	{
		FPuff P;
		P.Index = I;
		P.Mesh = SurgeMakePuff(this, P.Mid);
		Puffs.Add(P);
	}
	// (and four real flames along the stream, near to far, each burning a little under a second)
	// (close in front of Arin, where the player looks: 1.2 to 5.5 m, as big as a hut's fire; at 2 to 10 m and half that size
	// the emulator gate's frames showed a flicker down the lane)
	for (int32 K = 1; K <= 4; ++K)
		SurgeFlameAt(GetWorld(), Origin + Dir * (Range * (0.1f + 0.12f * (K - 1))) + FVector(0.f, 0.f, -30.f), (1.3f - 0.1f * K) * Strength, 0.55f + 0.1f * K);
}

int32 ALGSurgeBlast::PuffCount() const { return Wave ? LGFlames::TonguesOf(Wave) : Puffs.Num(); }

int32 ALGSurgeBlast::RenderedPuffs() const
{
	if (Wave) return Age < LGCore::Flames::WaveSeconds && Wave->WasRecentlyRendered(0.25f) ? LGFlames::TonguesOf(Wave) : 0;
	int32 N = 0;
	for (const FPuff& P : Puffs)
		if (P.Mesh && P.Mesh->IsVisible() && P.Mesh->WasRecentlyRendered(0.25f)) ++N;
	return N;
}

void ALGSurgeBlast::Tick(float Dt)
{
	Super::Tick(Dt);
	Age += FMath::Min(Dt, 0.1f);
	if (Wave)
	{
		if (Hands.Num() && Age > 0.5f) { for (UProceduralMeshComponent* F : Hands) if (F) F->DestroyComponent(); Hands.Reset(); }
		if (Age > LGCore::Flames::SootSeconds + 0.4f) Destroy();
		return;
	}
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Dir);
	for (const FPuff& P : Puffs)
	{
		const LGCore::SurgeFx::Puff S = LGCore::SurgeFx::BlastPuff(P.Index, Age, Strength);
		SurgePlace(P.Mesh, P.Mid, S, Origin + Dir * (S.Along * Range) + Side * S.LateralCm + FVector(0.f, 0.f, 8.f * S.Along));
	}
	if (Age > LGCore::SurgeFx::BlastLife) Destroy();
}

// ---------------------------------------------------------------- the hit flash and the burn
ALGBurnFlame::ALGBurnFlame()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetActorEnableCollision(false);
	InitialLifeSpan = 4.f;
}

namespace
{
	TArray<TWeakObjectPtr<ALGBurnFlame>> GBurning; // the fires on bodies
}

ALGBurnFlame* ALGBurnFlame::Spawn(UWorld* World, const FVector& At, float Scale, float Seconds, USkeletalMeshComponent* InBody, float InFlare, bool bInHere)
{
	if (!World || !SurgeBall() || !SurgeOrb()) return nullptr;
	const bool bOurs = LGFlames::On();
	if (bOurs && InBody)
	{
		GBurning.RemoveAll([](const TWeakObjectPtr<ALGBurnFlame>& W) { return !W.IsValid(); });
		for (const TWeakObjectPtr<ALGBurnFlame>& W : GBurning)
			if (ALGBurnFlame* B = W.Get(); B && B->Body.Get() == InBody && B->Life - B->Age > 0.f)
			{
				const float Left = FMath::Max(B->Life - B->Age, FMath::Clamp(Seconds, 0.3f, 4.f));
				B->Life = B->Age + Left;
				B->SetLifeSpan(Left + 1.f);
				for (UProceduralMeshComponent* F : B->Fires) LGFlames::Burn(F, Left);
				if (InFlare >= 0.f && B->Fires.Num())
				{
					// (struck again: the tall tongue alone)
					std::vector<LGCore::Flames::Card> One = LGCore::Flames::Body(0, B->SizeOn(), LGFlames::Low(), static_cast<int32>(B->GetUniqueID() & 1023) + 5, InFlare);
					One.resize(1);
					const FName Bone = B->BoneOf(0);
					if (UProceduralMeshComponent* F = LGFlames::Light(B, InBody, Bone, B->PlaceOf(0, Bone), 0.f, One, 1.f, 1.f, 0.2f)) B->Fires.Add(F);
				}
				return B;
			}
	}
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ALGBurnFlame* B = World->SpawnActor<ALGBurnFlame>(At, FRotator::ZeroRotator, P);
	if (B && bOurs && InBody) { B->Body = InBody; GBurning.Add(B); }
	if (B) { B->Flare = InFlare; B->bHere = bInHere; B->Init(Scale, Seconds); }
	return B;
}

void ALGBurnFlame::Init(float InScale, float InSeconds)
{
	Scale = FMath::Clamp(InScale, 0.3f, 2.5f);
	Life = FMath::Clamp(InSeconds, 0.3f, 3.f);
	if (LGFlames::On()) { Hang(); if (Fires.Num()) { SetLifeSpan(Life + 1.f); return; } }
	SurgeFlameAt(GetWorld(), GetActorLocation() - FVector(0.f, 0.f, 40.f * Scale), 0.6f * Scale, Life);
	for (int32 I = 0; I < LGCore::SurgeFx::BurnPuffs; ++I)
	{
		FPuff P;
		P.Index = I;
		P.Mesh = SurgeMakePuff(this, P.Mid);
		Puffs.Add(P);
	}
}

namespace
{
	// (0: the root of the neck, 1 the hip, 2 the arm that holds no weapon, 3 the ground at his feet)
	const TCHAR* const GBurnBones[LGCore::Flames::BodyParts][5] = {
		{ TEXT("neck_01"), TEXT("Neck"), TEXT("spine_05"), TEXT("spine_04"), TEXT("spine_03") },
		{ TEXT("pelvis"), TEXT("Hips"), TEXT("hips"), TEXT("spine_01"), TEXT("Spine") },
		{ TEXT("upperarm_l"), TEXT("LeftArm"), TEXT("upper_arm_l"), TEXT("arm_upper_l"), TEXT("lowerarm_l") },
		{ nullptr, nullptr, nullptr, nullptr, nullptr } };
	constexpr float GBurnShare[LGCore::Flames::BodyParts] = { 0.82f, 0.52f, 0.70f, 0.f }; // of his height, without such a bone
}

FName ALGBurnFlame::BoneOf(int32 Part) const
{
	const USkeletalMeshComponent* M = Body.Get();
	for (const TCHAR* K : GBurnBones[Part]) if (M && K && M->GetBoneIndex(FName(K)) != INDEX_NONE) return FName(K);
	return NAME_None;
}

FVector ALGBurnFlame::PlaceOf(int32 Part, FName Bone) const
{
	const USkeletalMeshComponent* M = Body.Get();
	if (!M || !Bone.IsNone()) return FVector::ZeroVector;
	const FBoxSphereBounds B = M->Bounds;
	const double Foot = Part == 3 ? M->GetComponentLocation().Z : B.Origin.Z - B.BoxExtent.Z;
	return FVector(Part == 3 ? M->GetComponentLocation().X : B.Origin.X, Part == 3 ? M->GetComponentLocation().Y : B.Origin.Y, Foot + 2.0 * B.BoxExtent.Z * GBurnShare[Part]);
}

float ALGBurnFlame::SizeOn() const
{
	const ALGEnemy* Foe = Body.IsValid() ? Cast<ALGEnemy>(Body->GetOwner()) : nullptr;
	const float Tall = Foe ? Foe->GetBodyHeight() / 1.9f : 1.f;
	return FMath::Clamp(Scale, 0.75f, 1.2f) * FMath::Clamp(Tall, 0.8f, 2.2f);
}

void ALGBurnFlame::Hang()
{
	namespace FL = LGCore::Flames;
	const bool bLow = LGFlames::Low();
	const int32 Seed = static_cast<int32>(GetUniqueID() & 1023);
	USkeletalMeshComponent* M = Body.Get();
	if (!M)
	{
		// (a briar's tile: from its foot up; the fire that climbs a wall burns just where it is told to)
		const FVector At = GetActorLocation();
		float Z = static_cast<float>(At.Z) - 80.f * Scale;
		if (bHere) Z = static_cast<float>(At.Z);
		else LGFlames::GroundAt(GetWorld(), At, 0.f, 220.f, Z);
		if (UProceduralMeshComponent* F = LGFlames::Light(this, nullptr, NAME_None, FVector(At.X, At.Y, Z), 0.f, FL::Wall(0.9f * Scale, 1.35f * Scale, bLow, Seed), 1.f, Life, 0.35f)) Fires.Add(F);
		return;
	}
	const float S = SizeOn();
	WasAt = M->GetComponentLocation();
	// (a blow's short flame under Fury is the shoulders' and hip's alone)
	for (int32 Part = 0; Part < FL::BodyParts; ++Part)
	{
		if (Part >= 2 && Life < 1.f) continue;
		if (Part == 3 && GBurning.Num() > 4) continue; // (the light round four of them is light enough: it lies on itself then)
		const FName Bone = BoneOf(Part);
		if (UProceduralMeshComponent* F = LGFlames::Light(this, M, Bone, PlaceOf(Part, Bone), 0.f, FL::Body(Part, S, bLow, Seed + Part, Part == 0 ? Flare : -1.f), 1.f, Life, 0.35f)) Fires.Add(F);
	}
}

void ALGBurnFlame::EndOn(const USkeletalMeshComponent* InBody)
{
	for (const TWeakObjectPtr<ALGBurnFlame>& W : GBurning)
		if (ALGBurnFlame* B = W.Get(); B && B->Body.Get() == InBody && B->Life > B->Age)
		{
			B->Life = B->Age;
			B->SetLifeSpan(1.f);
			for (UProceduralMeshComponent* F : B->Fires) LGFlames::Burn(F, 0.f, 0.3f);
		}
}

void ALGBurnFlame::Tick(float Dt)
{
	Super::Tick(Dt);
	Age += FMath::Min(Dt, 0.1f);
	if (Fires.Num())
	{
		const USkeletalMeshComponent* M = Body.Get();
		if (M && Dt > 0.f)
		{
			// the tips trail behind him when he runs or is thrown; the fire keeps to his back when he turns
			const FVector At = M->GetComponentLocation(), V = (At - WasAt) / (Dt * 100.f);
			WasAt = At;
			LeanNow = FMath::VInterpTo(LeanNow, (V * -0.16f).GetClampedToMaxSize(0.6f), Dt, 7.f);
			const APawn* Who = Cast<APawn>(M->GetOwner());
			const float Yaw = static_cast<float>(Who ? Who->GetActorRotation().Yaw : M->GetComponentRotation().Yaw + 90.0); // (a body's mesh looks along its own Y)
			for (UProceduralMeshComponent* F : Fires) if (F) { LGFlames::Lean(F, LeanNow); F->SetWorldRotation(FRotator(0.f, Yaw, 0.f)); }
		}
		if (Body.IsStale() || Age > Life + 0.5f) Destroy();
		return;
	}
	const FVector At = GetActorLocation();
	for (const FPuff& P : Puffs)
	{
		const LGCore::SurgeFx::Puff S = LGCore::SurgeFx::BurnPuff(P.Index, Age, Life, Scale);
		SurgePlace(P.Mesh, P.Mid, S, At + FVector(S.LateralCm, 0.f, S.Along * 100.f * Scale));
	}
	if (Age > Life + 0.05f) Destroy();
}

// ---------------------------------------------------------------- the Fury glow
bool LGSurge::FuryRing(AActor* Arin, const FVector& Feet, float RadiusCm)
{
	UWorld* W = Arin ? Arin->GetWorld() : nullptr;
	if (!W || !LGFlames::On()) return false;
	namespace FL = LGCore::Flames;
	// (its far side is drawn first: +X looks away from the lens)
	const APlayerController* PC = W->GetFirstPlayerController();
	const FVector Look = PC && PC->PlayerCameraManager ? (Feet - PC->PlayerCameraManager->GetCameraLocation()).GetSafeNormal2D() : Arin->GetActorForwardVector();
	const FVector X = Look.IsNearlyZero() ? FVector::ForwardVector : Look, Y = FVector::CrossProduct(FVector::UpVector, X);
	float Mid = static_cast<float>(Feet.Z);
	LGFlames::GroundAt(W, Feet, 80.f, 300.f, Mid);
	const float Arm = RadiusCm * 0.7f;
	const auto Slope = [&](const FVector& D)
	{
		float A = Mid, B = Mid;
		if (!LGFlames::GroundAt(W, FVector(Feet.X, Feet.Y, Mid) - D * Arm, 120.f, 200.f, A) || FMath::Abs(A - Mid) > 90.f) A = Mid;
		if (!LGFlames::GroundAt(W, FVector(Feet.X, Feet.Y, Mid) + D * Arm, 120.f, 200.f, B) || FMath::Abs(B - Mid) > 90.f) B = Mid;
		return (B - A) / (2.f * Arm);
	};
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Holder = W->SpawnActor<AActor>(AActor::StaticClass(), FTransform(FVector(Feet.X, Feet.Y, Mid)), P);
	if (!Holder) return false;
	Holder->SetLifeSpan(FL::RingSeconds + 0.4f);
	return LGFlames::Light(Holder, nullptr, NAME_None, FVector(Feet.X, Feet.Y, Mid), static_cast<float>(X.Rotation().Yaw), FL::Ring(RadiusCm / 100.f, LGFlames::Low(), Slope(X), Slope(Y), static_cast<int32>(Holder->GetUniqueID() & 1023)), 1.f, FL::RingSeconds, 0.2f) != nullptr;
}

ALGFuryAura::ALGFuryAura()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetActorEnableCollision(false);
}

ALGFuryAura* ALGFuryAura::Spawn(AActor* Arin, float Seconds)
{
	if (!Arin || !SurgeBall() || !SurgeOrb()) return nullptr;
	UWorld* World = Arin->GetWorld();
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ALGFuryAura* A = World ? World->SpawnActor<ALGFuryAura>(Arin->GetActorLocation(), FRotator::ZeroRotator, P) : nullptr;
	if (!A) return nullptr;
	A->Left = FMath::Clamp(Seconds, 0.5f, 30.f);
	A->AttachToActor(Arin, FAttachmentTransformRules::KeepWorldTransform);
	A->InitialLifeSpan = A->Left + 2.f;
	// (lg.Fire): small tongues at both hips and a calf and their light on the ground at his feet, nothing on his back or
	// before him; the three glows coloured him orange from head to foot in every Fury
	if (const ACharacter* Him = Cast<ACharacter>(Arin); Him && Him->GetMesh() && LGFlames::On())
	{
		namespace FL = LGCore::Flames;
		A->WasAt = Arin->GetActorLocation();
		static const TCHAR* Bones[FL::HeroParts] = { TEXT("pelvis"), TEXT("calf_l"), nullptr };
		for (int32 I = 0; I < FL::HeroParts; ++I)
			if (!Bones[I] || Him->GetMesh()->GetBoneIndex(FName(Bones[I])) != INDEX_NONE)
				if (UProceduralMeshComponent* F = LGFlames::Light(A, Him->GetMesh(), Bones[I] ? FName(Bones[I]) : NAME_None, Bones[I] ? FVector::ZeroVector : Him->GetMesh()->GetComponentLocation(), 0.f, FL::Hero(I, LGFlames::Low(), 7 + I), 1.f, A->Left, 0.35f)) A->Fires.Add(F);
		if (A->Fires.Num()) return A;
	}
	for (int32 I = 0; I < 3; ++I)
	{
		FPuff Pf;
		Pf.Index = I;
		Pf.Mesh = SurgeMakePuff(A, Pf.Mid);
		A->Puffs.Add(Pf);
	}
	return A;
}

void ALGFuryAura::Tick(float Dt)
{
	Super::Tick(Dt);
	const float D = FMath::Min(Dt, 0.1f);
	Age += D;
	Left -= D;
	if (bEnding || Left <= 0.f) Fade = FMath::Max(0.f, Fade - D * 3.f);
	if (Fade <= 0.f) { Destroy(); return; }
	// not over the hammer finisher's close lens (there the three glows covered him in orange from the catch to
	// the blow, editor capture); the Fury itself runs on, the glow is back after the scene
	{
		const ALGCharacter* Him = Cast<ALGCharacter>(GetAttachParentActor());
		// nor over a cutscene (a Fury still burning when a scene began: the same three glows over him in its
		// close shots); the Fury runs on and the glow is back when the scene ends
		const ALGGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ALGGameMode>() : nullptr;
		const bool bScene = Mode && Mode->GetDirector() && Mode->GetDirector()->InCutscene();
		const bool bHide = Him && (Him->IsFinisherScene() || bScene);
		if (IsHidden() != bHide) SetActorHiddenInGame(bHide);
	}
	const FVector At = GetActorLocation();
	if (Fires.Num())
	{
		if (bEnding && Fade + D * 3.f > 0.999f) for (UProceduralMeshComponent* F : Fires) LGFlames::Burn(F, 0.f, 0.3f);
		if (D > 0.f) LeanNow = FMath::VInterpTo(LeanNow, ((At - WasAt) / (D * 100.f) * -0.16f).GetClampedToMaxSize(0.6f), D, 7.f);
		WasAt = At;
		const FRotator Yaw(0.f, GetAttachParentActor() ? GetAttachParentActor()->GetActorRotation().Yaw : 0.f, 0.f);
		for (UProceduralMeshComponent* F : Fires) if (F) { LGFlames::Lean(F, LeanNow); F->SetWorldRotation(Yaw); }
		return;
	}
	// head, chest and hips as three soft glows riding with him; a slow breath, quickening in the last 1.5 s
	const float Beat = Left < 1.5f ? 14.f : 4.f;
	const float Breath = 0.8f + 0.2f * FMath::Sin(Age * Beat);
	static const float Up[3] = { 40.f, -10.f, -55.f };
	// (the store preview's frames: at 0.55 the three glows read as one orange blob that hid Arin for the whole
	// Fury): a faint heat around him, smaller, so his body and blades stay readable through it
	// 1.0.49: wider and softer (three discs stood round him on the snow): a warm air about him, no edge of its own
	static const float Rad[3] = { 62.f, 88.f, 76.f };
	for (const FPuff& P : Puffs)
	{
		LGCore::SurgeFx::Puff S;
		S.bAlive = true;
		S.RadiusCm = Rad[P.Index] * (0.9f + 0.1f * Breath);
		S.Intensity = 0.085f * Breath * Fade; // (0.12 still coloured him orange from head to foot in the gate's stills)
		S.Heat = 0.45f + 0.2f * Breath;
		SurgePlace(P.Mesh, P.Mid, S, At + FVector(0.f, 0.f, Up[P.Index]));
	}
}
