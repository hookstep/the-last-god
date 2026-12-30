// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the new foes of Chapters II and III and their two bosses, on top of ALGEnemy's wind-up / strike /
// recover machine and the attack token (LGEnemy.h). All original designs from the design notes:
//   Drowned       pale, water-logged, climbs out of the ice; a slow lunge-and-grab behind a blue glow that builds for
//                 a second (the grip slows Arin), and a short freezing spray close in
//   Lantern-Warden an Ashbound with a big tithe lantern: from 5-13 m it lifts the lantern (it flares: the tell) and lobs
//                 lantern-fire; a heavy blow or a Tether Pull breaks the lantern, which frees the warmth and drops it
//   Shieldbearer  a tower shield turns light blows from the front (sparks, 15%); heavies crack it, Undertow tears it
//                 away; a crouched wind-up then a shield charge
//   Thornling     black-iron briars on a body; a line of glowing cracks runs at Arin (0.9 s), then thorns burst along
//                 it; cut stems regrow unless fire touched it in the last three seconds
//   Mardun        the Drowned King: fire only makes steam; every so often the shackle-link in his chest glows blue
//                 and Tether Pull hooks him by it out of the water, where he freezes (six seconds of real damage);
//                 between, he slams, sweeps and throws waves, and sinks to rise again beside Arin
//   Thornwarden   the living seal: cut stems regrow thicker; Ember Surge makes them sag and bares the tail of its
//                 binding knot (four seconds): Tether Pull on it unravels a third of the thing
#include "LGFoes.h"
#include "LGRuleName.h"
#include "LGFlamesRuntime.h"
#include "LGFilmMarks.h"
#include "ProceduralMeshComponent.h"
#include <string>
#include "LGCore/LGFoeStrings.h"
#include "LGCore/LGDifficulty.h"
#include "LGSave.h"
#include "LGCore/LGFXCap.h"
#include "LGFaceComponent.h"
#include "LGChapter.h"
#include "HAL/IConsoleManager.h"
#include "LGBossLook.h"
#include "LGEnemy.h"
#include "LastGod.h"
#include "LGAttackTokenSubsystem.h"
#include "LGAudio.h"
#include "LGCharacter.h"
#include "LGFX.h"
#include "LGGameMode.h"
#include "LGCameraRig.h"
#include "LGGameplay.h"
#include "LGHealthComponent.h"
#include "LGHelpRuntime.h"
#include "LGHitStopSubsystem.h"
#include "LGSkin.h"
#include "LGSave.h"

#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "LGAnim.h"
#include "LGCore/LGBossStage.h"
#include "LGCore/LGThornFight.h"

// a held boss window on Godslayer (LGCore::Difficulty::BossOpenScale)
static float GodOpen(const UObject* Ctx) { return LGCore::Difficulty::BossOpenScale(ULGSaveSubsystem::Difficulty(Ctx)); }

namespace
{
	template <typename T> T* FoeLoad(const TCHAR* Path) { return LoadObject<T>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet); }
	UStaticMesh* FoeScan(const TCHAR* Key) { return FoeLoad<UStaticMesh>(*FString::Printf(TEXT("/Game/Environment/Megascans/%s/SM_%s.SM_%s"), Key, Key, Key)); }

	ULGProgressSubsystem* FoeProg(const UObject* O) { return O->GetWorld()->GetSubsystem<ULGProgressSubsystem>(); }
	// words a moment of a fight calls for: a scene of the chapter's "scenes" (a retry does not repeat a line heard), or
	// a bark of the running beat's "barks" (once)
	ALGChapterDirector* FightDirector(const UObject* O) { const ALGGameMode* M = O->GetWorld()->GetAuthGameMode<ALGGameMode>(); return M ? M->GetDirector() : nullptr; }
	void FightScene(const UObject* O, const TCHAR* Scene) { if (ALGChapterDirector* D = FightDirector(O)) D->RunScene(Scene); }
	void FightBark(const UObject* O, const TCHAR* Key) { if (ALGChapterDirector* D = FightDirector(O)) D->Bark(Key); }

	// how the shield sits on the forearm, in the bone's own frame: before the fist and upright in his guard, his run
	// and his stand (turned by eye)
	const FQuat ShieldTurn = FRotator(0.f, 0.f, 70.f).Quaternion();
	const FVector ShieldMid(32.f, 0.f, 0.f);

	float FoeFront(const AActor* From, const AActor* To)
	{
		return FMath::Abs(FMath::FindDeltaAngleDegrees(From->GetActorRotation().Yaw, (To->GetActorLocation() - From->GetActorLocation()).Rotation().Yaw));
	}
}

// ---------------------------------------------------------------- lantern-fire
ALGFireOrb::ALGFireOrb()
{
	PrimaryActorTick.bCanEverTick = true;
	Ball = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Ball"));
	RootComponent = Ball;
	Ball->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Ball->SetCastShadow(false);
}

void ALGFireOrb::Launch(ALGEnemy* InFrom, const FVector& Velocity)
{
	From = InFrom;
	Vel = Velocity;
	Ball->SetStaticMesh(FoeLoad<UStaticMesh>(TEXT("/Engine/BasicShapes/Sphere.Sphere")));
	Ball->SetMaterial(0, FoeLoad<UMaterialInterface>(TEXT("/Game/Materials/M_LanternGlow.M_LanternGlow")));
	Ball->SetWorldScale3D(FVector(0.24f));
	// (lg.Fire): a head of fire and its tail; the ball (a lantern's pale glow) is not drawn
	if (LGFlames::On())
	{
		if (UPrimitiveComponent* F = LGFlames::Light(this, Ball, NAME_None, GetActorLocation(), 0.f, LGCore::Flames::Thrown(1.f, LGFlames::Low(), static_cast<int32>(GetUniqueID() & 255)), 1.f, -1.f, 0.4f, 1.15f))
		{
			LGFlames::Lean(F, Velocity.GetSafeNormal2D() * -1.1f);
			Ball->SetVisibility(false);
		}
	}
	// (COMBAT-DEPTH-REPORT 4.5): the orb's own emissive and its trail of sparks, no light
	if (ALGEnemy::R36Lights()) return;
	UPointLightComponent* L = NewObject<UPointLightComponent>(this);
	L->SetupAttachment(Ball);
	L->SetIntensityUnits(ELightUnits::Candelas);
	L->SetIntensity(12.f);
	L->SetLightColor(FLinearColor(1.f, 0.5f, 0.18f));
	L->SetAttenuationRadius(380.f);
	L->SetCastShadows(false);
	L->RegisterComponent();
}

// the Wickeye's bolt: straight, no fall, a narrow hit, no splash (an unlit streak of stolen sight)
void ALGFireOrb::LaunchBolt(ALGEnemy* InFrom, const FVector& Velocity, float InDamage)
{
	From = InFrom;
	Vel = Velocity;
	bBolt = true;
	Damage = InDamage;
	Ball->SetStaticMesh(FoeLoad<UStaticMesh>(TEXT("/Engine/BasicShapes/Sphere.Sphere")));
	Ball->SetMaterial(0, FoeLoad<UMaterialInterface>(TEXT("/Game/Materials/M_LanternGlow.M_LanternGlow")));
	Ball->SetWorldScale3D(FVector(0.7f, 0.06f, 0.06f));
	SetActorRotation(Velocity.Rotation());
}

// (LGCore/LGFoeBrain.h rule 8): the ring where it comes down, as wide as its burst, from the throw on; it flashes
// 0.45 s before it lands
// (the marks are the Warden's own, laid again for each throw: ALGEnemy::ShowLobRing)
void ALGFireOrb::MarkLanding(const FVector& At, float Seconds)
{
	LandsIn = Seconds;
	RingAt = At;
	bMarked = From.IsValid();
	if (bMarked) From->ShowLobRing(At);
}

void ALGFireOrb::TickMark()
{
	if (!bMarked || bMarkLit || Age < LandsIn - LGCore::FoeBrain::FlashLead) return;
	bMarkLit = true;
	if (From.IsValid()) From->LightLobRing();
}

void ALGFireOrb::Unmark()
{
	if (bMarked && From.IsValid()) From->HideLobRing();
	bMarked = false;
}

void ALGEnemy::MakeLobMark()
{
	UStaticMesh* Cube = FoeLoad<UStaticMesh>(TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* Mat = FoeLoad<UMaterialInterface>(TEXT("/Game/Materials/M_Ember.M_Ember"));
	if (!Cube || !Mat) return;
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	C->SetStaticMesh(Cube);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCastShadow(false);
	C->SetUsingAbsoluteLocation(true);
	C->SetUsingAbsoluteRotation(true);
	C->SetUsingAbsoluteScale(true);
	C->SetupAttachment(GetRootComponent());
	C->SetVisibility(false);
	C->RegisterComponent();
	if (!LobRingMid) LobRingMid = C->CreateDynamicMaterialInstance(0, Mat); else C->SetMaterial(0, LobRingMid);
	LGFilm::GroundMark(C);
	LobRing.Add(C);
}

void ALGEnemy::ShowLobRing(const FVector& At)
{
	FHitResult Hit;
	const float Z = GetWorld()->LineTraceSingleByObjectType(Hit, At + FVector(0, 0, 100.f), At - FVector(0, 0, 450.f), FCollisionObjectQueryParams(ECC_WorldStatic)) ? Hit.ImpactPoint.Z + 3.f : At.Z - 95.f;
	for (int32 K = 0; K < LobRing.Num(); ++K)
	{
		const float Deg = 360.f * K / LobRing.Num();
		LobRing[K]->SetWorldTransform(FTransform(FRotator(0.f, Deg + 90.f, 0.f), FVector(At.X, At.Y, Z) + FRotator(0.f, Deg, 0.f).Vector() * LGCore::FoeBrain::LobBlastM * 100.f, FVector(0.5f, 0.12f, 0.03f)));
		LobRing[K]->SetVisibility(true);
	}
	if (LobRingMid) LobRingMid->SetVectorParameterValue(TEXT("Ember"), FLinearColor(1.f, 0.55f, 0.08f) * 3.f);
}

void ALGEnemy::LightLobRing() { if (LobRingMid) LobRingMid->SetVectorParameterValue(TEXT("Ember"), FLinearColor(1.f, 0.75f, 0.35f) * 12.f); }
void ALGEnemy::HideLobRing() { for (UStaticMeshComponent* C : LobRing) if (C) C->SetVisibility(false); }

void ALGFireOrb::Tick(float Dt)
{
	Super::Tick(Dt);
	Age += Dt;
	if (bBolt)
	{
		const FVector Next = GetActorLocation() + Vel * Dt;
		FHitResult Hit;
		const bool bWall = GetWorld()->LineTraceSingleByObjectType(Hit, GetActorLocation(), Next, FCollisionObjectQueryParams(ECC_WorldStatic));
		ALGCharacter* A = Cast<ALGCharacter>(GetWorld()->GetFirstPlayerController() ? GetWorld()->GetFirstPlayerController()->GetPawn() : nullptr);
		// the closest point of this frame's flight to Arin's middle
		const bool bStruck = A && FMath::PointDistToSegment(A->GetActorLocation() + FVector(0, 0, 30.f), GetActorLocation(), Next) < 75.f;
		SetActorLocation(bWall ? Hit.ImpactPoint : Next);
		ALGEnemy* Friend = nullptr;
		if (ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>(); Tokens && From.IsValid() && From->Rule(LGCore::FoeBrain::OwnBlows) && !bStruck)
			for (const TWeakObjectPtr<ALGEnemy>& O : Tokens->GetEnemies())
				if (O.IsValid() && O.Get() != From.Get() && !O->IsDead() && !O->IsBoss() && FMath::PointDistToSegment(O->GetActorLocation() + FVector(0, 0, 30.f), GetActorLocation() - Vel * Dt, Next) < 75.f) { Friend = O.Get(); break; }
		if (bStruck || bWall || Friend || Age > 1.4f)
		{
			if (bStruck) A->ReceiveEnemyHit(From.Get(), Damage, false);
			else if (Friend) Friend->HurtByFriend(); // (rule 9)
			if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Spawn(TEXT("hit"), GetActorLocation(), FRotator::ZeroRotator, 0.35f, 0.6f);
			Destroy();
		}
		return;
	}
	Vel.Z -= 600.f * Dt;
	TickMark();
	const FVector Next = GetActorLocation() + Vel * Dt;
	FHitResult Hit;
	const bool bGround = GetWorld()->LineTraceSingleByObjectType(Hit, GetActorLocation(), Next, FCollisionObjectQueryParams(ECC_WorldStatic));
	SetActorLocation(bGround ? Hit.ImpactPoint : Next);
	if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>(); FX && FMath::Fmod(Age, 0.08f) < Dt) FX->Spawn(TEXT("hit"), GetActorLocation(), FRotator::ZeroRotator, 0.1f, 0.3f);
	ALGCharacter* A = Cast<ALGCharacter>(GetWorld()->GetFirstPlayerController() ? GetWorld()->GetFirstPlayerController()->GetPawn() : nullptr);
	const bool bNear = A && FVector::Dist(A->GetActorLocation(), GetActorLocation()) < 130.f;
	if (bGround || bNear || Age > 3.f)
	{
		if (A && FVector::Dist(A->GetActorLocation(), GetActorLocation()) < 230.f) A->ReceiveEnemyHit(From.Get(), 14.f, false);
		// (rule 9: and the foes it comes down among)
		if (ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>(); Tokens && From.IsValid() && From->Rule(LGCore::FoeBrain::OwnBlows))
			for (const TWeakObjectPtr<ALGEnemy>& O : Tokens->GetEnemies())
				if (O.IsValid() && O.Get() != From.Get() && FVector::Dist2D(O->GetActorLocation(), GetActorLocation()) < LGCore::FoeBrain::LobBlastM * 100.f) O->HurtByFriend();
		if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Spawn(TEXT("crack"), GetActorLocation(), FRotator::ZeroRotator, 0.7f, 0.7f);
		LGAudio::Play(this, GetActorLocation(), { TEXT("burst") }, 0.7f, 1.f);
		Unmark();
		Destroy();
	}
}

// ---------------------------------------------------------------- bodies
void ALGEnemy::SetTell(float Intensity, const FLinearColor& Color)
{
	TellColor = Color;
#if !UE_BUILD_SHIPPING
	// store capture (-devCapture): no tell glow (it covered the boss in most promo frames); never in Shipping
	static const bool bCaptureNoTell = FParse::Param(LGLaunch::Line(), TEXT("devCapture"));
	if (bCaptureNoTell) { if (TellGlow) TellGlow->SetVisibility(false); if (TellLight) TellLight->SetIntensity(0.f); return; }
#endif
	// (COMBAT-DEPTH-REPORT 4.5): a soft additive glow round the chest (M_Orb) in place of the point light: the same
	// colour and the same rise through a wind-up, with no dynamic light for the renderer to shade on every surface near it
	if (R36Lights())
	{
		if (!TellGlow)
		{
			TellGlow = NewObject<UStaticMeshComponent>(this);
			TellGlow->SetStaticMesh(FoeLoad<UStaticMesh>(TEXT("/Engine/BasicShapes/Sphere.Sphere")));
			TellGlow->SetupAttachment(GetMesh(), TEXT("spine_03"));
			TellGlow->SetRelativeLocation(FVector(0, 22.f, 0));
			TellGlow->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			TellGlow->SetCastShadow(false);
			TellGlow->SetReceivesDecals(false);
			TellGlow->bVisibleInReflectionCaptures = false;
			if (UMaterialInterface* M = FoeLoad<UMaterialInterface>(TEXT("/Game/Materials/M_Orb.M_Orb"))) TellMid = UMaterialInstanceDynamic::Create(M, this);
			if (TellMid) TellGlow->SetMaterial(0, TellMid);
			TellGlow->RegisterComponent();
			// (a 100 cm sphere: 1.1 m round a raider's chest, 2.6 m round a boss's before its own scale)
			TellGlow->SetWorldScale3D(FVector(IsBoss() ? 1.4f : 0.55f) * (IsBoss() ? FMath::Max(1.f, GetActorScale3D().X) : 1.f));
		}
		// the light's 0.6 cd resting glows lit nothing visible: no glow below ~1 cd
		const bool bOn = Intensity > 1.f;
		TellGlow->SetVisibility(bOn);
		if (bOn && TellMid)
		{
			TellMid->SetVectorParameterValue(TEXT("Color"), Color);
			// (a small ember core, never a white disc: at 3.2 the first try washed out to a solid white ball over the chest)
			TellMid->SetScalarParameterValue(TEXT("Intensity"), FMath::Clamp(0.016f * Intensity, 0.05f, 0.4f));
			TellMid->SetScalarParameterValue(TEXT("Falloff"), 3.5f);
		}
		return;
	}
	if (!TellLight)
	{
		TellLight = NewObject<UPointLightComponent>(this);
		TellLight->SetupAttachment(GetMesh(), TEXT("spine_03"));
		TellLight->SetRelativeLocation(FVector(0, 25.f, 0));
		TellLight->SetIntensityUnits(ELightUnits::Candelas);
		TellLight->SetAttenuationRadius(IsBoss() ? 900.f : 320.f);
		TellLight->SetCastShadows(false);
		TellLight->RegisterComponent();
	}
	TellLight->SetLightColor(Color);
	TellLight->SetIntensity(Intensity);
}

void ALGEnemy::SetupKind()
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	auto Tint = [this](const FLinearColor& C, float Rough)
	{
		for (int32 I = 0; I < GetMesh()->GetNumMaterials(); ++I)
			if (UMaterialInstanceDynamic* M = GetMesh()->CreateDynamicMaterialInstance(I))
			{
				M->SetVectorParameterValue(TEXT("Tint"), C);
				M->SetScalarParameterValue(TEXT("RoughnessScale"), Rough);
			}
	};
	auto Iron = [this]()
	{
		if (UMaterialInterface* M = FoeLoad<UMaterialInterface>(TEXT("/Game/Materials/MI_EnvIron.MI_EnvIron")))
			for (int32 I = 0; I < GetMesh()->GetNumMaterials(); ++I) GetMesh()->SetMaterial(I, M);
	};
	auto Thorns = [this](int32 N, float S)
	{
		UStaticMesh* Branch = FoeScan(TEXT("tree_branch_pcsvq"));
		UMaterialInterface* M = FoeLoad<UMaterialInterface>(TEXT("/Game/Materials/MI_EnvIron.MI_EnvIron"));
		static const TCHAR* Bones[] = { TEXT("spine_03"), TEXT("clavicle_l"), TEXT("clavicle_r"), TEXT("spine_02"), TEXT("upperarm_l"), TEXT("upperarm_r"), TEXT("head"), TEXT("thigh_l"), TEXT("thigh_r") };
		for (int32 K = 0; K < N && Branch; ++K)
		{
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
			C->SetStaticMesh(Branch);
			if (M) C->SetMaterial(0, M);
			C->SetupAttachment(GetMesh(), Bones[K % 9]);
			C->SetRelativeRotation(FRotator(K * 37.f, K * 71.f, K * 23.f));
			C->SetRelativeScale3D(FVector(S));
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->RegisterComponent();
			Extras.Add(C);
		}
	};
	switch (Kind)
	{
	case ELGFoeKind::Drowned:
		Tint(FLinearColor(0.36f, 0.47f, 0.56f), 0.35f);
		Weapon->SetVisibility(false);
		Move->MaxWalkSpeed = 220.f;
		SetTell(0.f, FLinearColor(0.3f, 0.6f, 1.f));
		break;
	case ELGFoeKind::Warden:
		Tint(FLinearColor(0.32f, 0.26f, 0.24f), 1.f);
		Weapon->SetVisibility(false);
		bLanternLit = true;
		SetLanternGlow(LanternCandelas * 2.5f);
		break;
	case ELGFoeKind::Shieldbearer:
	{
		Tint(FLinearColor(0.26f, 0.24f, 0.24f), 1.f);
		Move->MaxWalkSpeed = 260.f;
		Shield = NewObject<UStaticMeshComponent>(this);
		UStaticMesh* Plank = FoeScan(TEXT("wooden_plank_vjjsace"));
		Shield->SetStaticMesh(Plank ? Plank : FoeLoad<UStaticMesh>(TEXT("/Engine/BasicShapes/Cube.Cube")));
		if (UMaterialInterface* M = FoeLoad<UMaterialInterface>(TEXT("/Game/Environment/Megascans/wooden_plank_vjjsace/MI_wooden_plank_vjjsace.MI_wooden_plank_vjjsace"))) Shield->SetMaterial(0, M);
		Shield->SetupAttachment(GetMesh(), TEXT("lowerarm_l"));
		Shield->SetRelativeLocationAndRotation(FVector(10.f, 0.f, 0.f), FRotator(0.f, 90.f, 90.f));
		Shield->SetWorldScale3D(Plank ? FVector(0.9f, 2.2f, 1.6f) : FVector(0.06f, 0.75f, 1.2f));
		Shield->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Shield->RegisterComponent();
		// (part 13: a rain-guard's shield is one mesh of its own, in the same frame: X out of its face, Z up it, its grip the origin)
		UStaticMesh* Coast = LookOverride.StartsWith(TEXT("Coast")) ? FoeLoad<UStaticMesh>(TEXT("/Game/Environment/Coast13/SM_Coast_PlankShield.SM_Coast_PlankShield")) : nullptr;
		if (Coast)
		{
			const FTransform Arm = GetMesh()->GetSocketTransform(TEXT("lowerarm_l"));
			Shield->EmptyOverrideMaterials();
			Shield->SetStaticMesh(Coast);
			Shield->SetWorldLocationAndRotation(Arm.GetLocation() + Arm.GetRotation().RotateVector(ShieldMid), Arm.GetRotation() * ShieldTurn);
			Shield->SetWorldScale3D(FVector::OneVector);
		}
		// four boards side by side, two iron bands and a boss, where one building plank 2.7 m long went through the arm
		if (Plank && !Coast)
		{
			UMaterialInstanceDynamic* Wood = nullptr;
			if (UMaterialInterface* Env = LGSkin::Mat(TEXT("/Game/Materials/MI_EnvPlanks"))) { Wood = UMaterialInstanceDynamic::Create(Env, this); Wood->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.42f, 0.36f, 0.31f)); Wood->SetScalarParameterValue(TEXT("SnowAmount"), 0.f); }
			UMaterialInterface* IronM = LGSkin::Mat(TEXT("/Game/Materials/MI_EnvIron"));
			// (its own frame: X out of its face, Y across it, Z up it)
			const FQuat Face = GetMesh()->GetSocketQuaternion(TEXT("lowerarm_l")) * ShieldTurn;
			const FVector Mid = GetMesh()->GetSocketLocation(TEXT("lowerarm_l")) + GetMesh()->GetSocketQuaternion(TEXT("lowerarm_l")).RotateVector(ShieldMid);
			const FQuat Board = Face * FRotationMatrix::MakeFromXZ(FVector::UpVector, FVector::ForwardVector).ToQuat();
			for (int32 K = 0; K < 4; ++K)
			{
				UStaticMeshComponent* B = LGSkin::Fit(Shield, Plank, Wood, Mid + Face.RotateVector(FVector(0.f, (K - 1.5f) * 18.4f, K % 3 ? 3.f : -2.f)), Board, FVector(K % 3 ? 120.f : 108.f, 21.5f, 5.5f));
				LGSkin::Bare(Shield, B);
				if (B) B->SetCastShadow(true);
			}
			for (const float Up : { -34.f, 34.f }) LGSkin::Fit(Shield, LGSkin::Shape(TEXT("Cube")), IronM, Mid + Face.RotateVector(FVector(1.f, 0.f, Up)), Face, FVector(7.5f, 74.f, 5.f));
			LGSkin::Fit(Shield, LGSkin::Shape(TEXT("Sphere")), IronM, Mid + Face.RotateVector(FVector(2.f, 0.f, 0.f)), Face, FVector(15.f, 20.f, 20.f));
		}
		bShield = true;
		break;
	}
	case ELGFoeKind::Thornling:
		Iron();
		Thorns(6, 0.9f);
		Weapon->SetVisibility(false);
		Move->MaxWalkSpeed = 280.f;
		SetTell(1.5f, FLinearColor(1.f, 0.35f, 0.08f));
		break;
	case ELGFoeKind::Mardun:
		// his body, crown, link, cloak and size come from Bosses.json (ULGBossLook)
		Weapon->SetVisibility(false);
		// (he closes on Arin and stays on him: 420, a hunter's stride, against Arin's run of 600; at 260 a jog left him
		// behind)
		Move->MaxWalkSpeed = MardunFightOn() ? 420.f : 260.f;
		SetTell(0.f, FLinearColor(0.2f, 0.5f, 1.f));
		Cooldown = MardunFightOn() ? LGCore::MardunFight::FirstLinkAt : 6.f;
		break;
	case ELGFoeKind::Thornwarden:
		// the iron-and-thorn construct's body, cage, core, helm and briars come from Bosses.json
		Weapon->SetVisibility(false);
		Move->MaxWalkSpeed = 250.f;
		SetTell(2.f, FLinearColor(1.f, 0.3f, 0.06f));
		break;
	case ELGFoeKind::Hunter:
		if (R36Combat())
		{
			// (COMBAT-DEPTH-REPORT 5.2): the Wickeye. A tithe-glass lens bolted over its left eye holds sight stolen
			// from the village; it burns blue-white while it draws, and PULL frees the sight (breaks the lens)
			UStaticMesh* Ball = FoeLoad<UStaticMesh>(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
			UStaticMesh* Cyl = FoeLoad<UStaticMesh>(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
			UMaterialInterface* Glow = FoeLoad<UMaterialInterface>(TEXT("/Game/Materials/M_LanternGlow.M_LanternGlow"));
			UMaterialInterface* IronM = FoeLoad<UMaterialInterface>(TEXT("/Game/Materials/MI_EnvIron.MI_EnvIron"));
			const FVector Head = GetMesh()->GetSocketLocation(TEXT("head"));
			const FVector Eye = Head + GetActorForwardVector() * 12.f - GetActorRightVector() * 3.6f + FVector(0, 0, 4.f);
			if (Ball && Glow)
			{
				Lens = NewObject<UStaticMeshComponent>(this, TEXT("WickeyeLens"));
				Lens->SetStaticMesh(Ball);
				Lens->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Lens->SetCastShadow(false);
				Lens->SetupAttachment(GetMesh(), TEXT("head"));
				Lens->RegisterComponent();
				Lens->SetWorldLocationAndRotation(Eye, GetActorRotation());
				Lens->SetWorldScale3D(FVector(0.05f, 0.075f, 0.075f));
				LensMid = Lens->CreateDynamicMaterialInstance(0, Glow);
				if (Cyl && IronM)
				{
					// the iron rim bolted round it
					UStaticMeshComponent* Rim = NewObject<UStaticMeshComponent>(this);
					Rim->SetStaticMesh(Cyl);
					Rim->SetMaterial(0, IronM);
					Rim->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					Rim->SetCastShadow(false);
					Rim->SetupAttachment(Lens);
					Rim->RegisterComponent();
					Rim->SetWorldLocationAndRotation(Eye - GetActorForwardVector() * 1.5f, (GetActorForwardVector()).Rotation() + FRotator(-90.f, 0.f, 0.f));
					Rim->SetWorldScale3D(FVector(0.095f, 0.095f, 0.025f));
					Extras.Add(Rim);
				}
			}
			// the aim line: 12 flat strips along the ground (dashed while it draws, solid for the last half second)
			UStaticMesh* Cube = FoeLoad<UStaticMesh>(TEXT("/Engine/BasicShapes/Cube.Cube"));
			for (int32 K = 0; K < 12 && Cube && Glow; ++K)
			{
				UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
				C->SetStaticMesh(Cube);
				C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				C->SetCastShadow(false);
				C->SetUsingAbsoluteLocation(true);
				C->SetUsingAbsoluteRotation(true);
				C->SetUsingAbsoluteScale(true);
				C->SetupAttachment(GetRootComponent());
				C->RegisterComponent();
				C->SetWorldScale3D(FVector(0.78f, 0.09f, 0.015f));
				if (UMaterialInstanceDynamic* M = C->CreateDynamicMaterialInstance(0, Glow)) M->SetVectorParameterValue(TEXT("Glow"), FLinearColor(5.f, 0.9f, 0.2f));
				C->SetVisibility(false);
				AimStrips.Add(C);
			}
			Move->MaxWalkSpeed = 300.f;
		}
		break;
	default:
		break;
	}
}

FVector ALGEnemy::GetLensLocation() const
{
	return Lens ? Lens->GetComponentLocation() : GetMesh()->GetSocketLocation(TEXT("head")) + GetActorForwardVector() * 12.f;
}

bool ALGEnemy::HasOpenWeakPoint() const
{
	if (IsDead()) return false;
	return IsExposed() || IsLensOpen() || (Kind == ELGFoeKind::Warden && bLanternLit && State == ELGFoeState::Windup && KindAttack == FName(TEXT("fire")));
}

FVector ALGEnemy::GetWeakPointLocation() const
{
	if (IsWickeye()) return GetLensLocation();
	if (Kind == ELGFoeKind::Warden) return LanternAt();
	if (Look && Look->GetWeakPart()) return Look->GetWeakPart()->GetComponentLocation();
	return GetActorLocation() + FVector(0, 0, 50.f * GetBodyHeight());
}

void ALGEnemy::Dazzle(float Seconds)
{
	if (IsDead() || IsBoss() || bAir) return;
	DazzleLeft = FMath::Max(DazzleLeft, Seconds);
	KindAttack = NAME_None;
	SetState(ELGFoeState::Stagger, Seconds);
}

void ALGEnemy::ShowAimLine(int32 PhaseNow)
{
	if (PhaseNow == AimPhaseShown && PhaseNow == 0) return;
	AimPhaseShown = PhaseNow;
	const FVector From = GetActorLocation();
	const float FeetZ = GetFeetZ();
	for (int32 K = 0; K < AimStrips.Num(); ++K)
	{
		UStaticMeshComponent* C = AimStrips[K];
		const bool bShow = LGCore::Wickeye::SegmentShown(K, PhaseNow);
		C->SetVisibility(bShow);
		if (!bShow) continue;
		// a 0.78 m strip every 1.2 m from 0.8 m out (solid: 1.2 m strips, end to end)
		const float AtCm = 80.f + K * 120.f + 60.f;
		FVector P = From + AimDir * AtCm;
		FHitResult Hit;
		P.Z = GetWorld()->LineTraceSingleByObjectType(Hit, FVector(P.X, P.Y, FeetZ + 150.f), FVector(P.X, P.Y, FeetZ - 250.f), FCollisionObjectQueryParams(ECC_WorldStatic)) ? Hit.ImpactPoint.Z + 3.f : FeetZ + 3.f;
		C->SetWorldLocationAndRotation(P, AimDir.Rotation());
		C->SetWorldScale3D(FVector(PhaseNow == 2 ? 1.2f : 0.78f, PhaseNow == 2 ? 0.24f : 0.16f, 0.015f));
		if (UMaterialInstanceDynamic* M = Cast<UMaterialInstanceDynamic>(C->GetMaterial(0)))
			M->SetVectorParameterValue(TEXT("Glow"), PhaseNow == 2 ? FLinearColor(9.f, 1.6f, 0.3f) : FLinearColor(5.f, 0.9f, 0.2f));
	}
}

void ALGEnemy::ReleaseBolt()
{
	const FVector From = GetActorLocation() + FVector(0, 0, 45.f) + AimDir * 70.f;
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	// blinded, it looses wide (COMBAT-DEPTH-REPORT 5.2)
	const FVector Dir = bEyeBroken ? AimDir.RotateAngleAxis(FMath::RandBool() ? 14.f : -14.f, FVector::UpVector) : AimDir;
	if (ALGFireOrb* Bolt = GetWorld()->SpawnActor<ALGFireOrb>(From, Dir.Rotation(), P)) Bolt->LaunchBolt(this, Dir * LGCore::Wickeye::BoltSpeed, LGCore::Wickeye::BoltDamage);
	LGAudio::Event(this, TEXT("foe.swing"), From, 1.f, TEXT("wickeye bolt"));
}

void ALGEnemy::BreakEye(ALGCharacter* By, const TCHAR* How)
{
	if (bEyeBroken) return;
	bEyeBroken = true;
	const FVector At = GetLensLocation();
	if (Lens) Lens->SetVisibility(false, true);
	if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) { FX->Spawn(TEXT("shockwave"), At, FRotator::ZeroRotator, 0.35f, 1.2f); FX->Spawn(TEXT("hit"), At, FRotator::ZeroRotator, 0.6f, 1.6f); }
	LGAudio::Event(this, TEXT("lantern_break"), At, 1.f, How);
	// the freed sight bursts out: every other foe within 3 m is dazzled for a second
	if (ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>())
	{
		for (ALGEnemy* O : Tokens->GetAlive())
			if (O != this && FVector::Dist2D(O->GetActorLocation(), GetActorLocation()) < LGCore::Wickeye::DazzleRadius * 100.f) O->Dazzle(LGCore::Wickeye::DazzleSeconds);
		if (IsDrawingBow()) Tokens->OnStrikeFinished(false, true);
	}
	KindAttack = NAME_None;
	DrawClock = -1.f;
	ShowAimLine(0);
	SetTell(0.f, TellColor);
	SetState(ELGFoeState::Stagger, 1.2f);
	LGAnim::Play(this, TEXT("Foe_Hit"), 1.2f);
	if (ULGProgressSubsystem* P = FoeProg(this)) { P->Toast(TEXT("Its glass eye shatters: blinded"), ULGProgressSubsystem::FrostBlue, 2.2f); P->Note(TEXT("wickeye_eye")); }
	UE_LOG(LogLastGod, Log, TEXT("Wickeye %s: eye broken by %s"), *GetName(), How);
}

// (COMBAT-DEPTH-REPORT 4.2): which foes wait for the ranged slot (LGEnemy.h)
bool ALGEnemy::WantsRangedSlot(float DistM, bool& bReady) const
{
	bReady = true;
	if (bDummy) return false;
	if (IsWickeye() && !bEyeBroken)
	{
		// (backing off inside 6 m it has no shot yet but is no melee foe either; planted, it fights with the knife)
		if (DistM < LGCore::Wickeye::BackOffInside)
		{
			if (Retreated >= LGCore::Wickeye::MaxRetreat) return false;
			bReady = false;
			return true;
		}
		bReady = ReloadLeft <= 0.f && DistM < 16.f;
		return true;
	}
	if (Kind == ELGFoeKind::Warden && bLanternLit && DistM > 4.5f && DistM < 13.f)
	{
		bReady = Cooldown <= 0.f;
		return true;
	}
	return false;
}

// the Wickeye's brain (COMBAT-DEPTH-REPORT 5.2): holds 8-14 m, back-steps (at most 4 m an approach) when Arin
// comes inside 6 m, then plants and fights with its knife; draws for 1.3 s with a dashed ground line that turns solid
// (and the body flashes, the string snaps) for the last 0.5 s, then looses a straight bolt down the line; 1.0 s to nock
// again. True when it ran this tick (the plain brain is skipped).
bool ALGEnemy::TickWickeye(float Dt, float Dist, const FVector& ToArin)
{
	ReloadLeft = FMath::Max(0.f, ReloadLeft - Dt);
	const bool bDrawing = State == ELGFoeState::Windup && KindAttack == FName(TEXT("aim"));
	if (!bDrawing && AimPhaseShown > 0) { ShowAimLine(0); DrawClock = -1.f; SetTell(0.f, TellColor); }
	if (LensMid && !bEyeBroken)
	{
		const int32 Ph = bDrawing ? LGCore::Wickeye::Phase(DrawClock) : 0;
		const float Pulse = 0.85f + 0.15f * FMath::Sin(GetWorld()->GetTimeSeconds() * (Ph == 2 ? 22.f : 9.f));
		LensMid->SetVectorParameterValue(TEXT("Glow"), FLinearColor(1.4f, 3.2f, 4.2f) * (Ph == 2 ? 6.f : Ph == 1 ? 3.2f : 0.7f) * Pulse);
		if (Lens) Lens->SetWorldScale3D(FVector(0.05f, 0.075f, 0.075f) * (Ph == 2 ? 1.9f * Pulse : Ph == 1 ? 1.3f : 1.f));
	}
	if (bEyeBroken || bDummy) return false; // blinded: its knife, the plain brain
	ALGCharacter* A = Arin();
	ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>();
	if (!A || !Tokens) return false;
	const FVector U = ToArin.GetSafeNormal2D();
	if (bDrawing)
	{
		DrawClock += Dt;
		const int32 Ph = LGCore::Wickeye::Phase(DrawClock);
		if (Ph == 1)
		{
			// tracking while the line is dashed; it locks when the line turns solid (the roll's cue)
			SetActorRotation(FRotator(0.f, FMath::FixedTurn(GetActorRotation().Yaw, U.Rotation().Yaw, 240.f * Dt), 0.f));
			AimDir = GetActorRotation().Vector().GetSafeNormal2D();
		}
		if (Ph == 2 && AimPhaseShown != 2)
		{
			// (rule 9: a friend has walked into the line: it never turns solid, the bow comes down and he steps aside)
			if (MindInWay() != 0)
			{
				UE_LOG(LogLastGod, Log, TEXT("Wickeye %s: a friend is in the line, the bow comes down"), *GetName());
				ShowAimLine(0);
				SetTell(0.f, TellColor);
				KindAttack = NAME_None;
				DrawClock = -1.f;
				Tokens->OnStrikeFinished(false, true);
				Tokens->Book.Drop(FoeId);
				ReloadLeft = LGCore::FoeBrain::BowDownS;
				SetState(ELGFoeState::Chase);
				return true;
			}
			// (the solid line's flash is the lens swelling, not a glow over the chest: that read as a white disc)
			LGAudio::Event(this, TEXT("foe.tell_heavy"), GetActorLocation(), 1.f, TEXT("wickeye string"));
		}
		if (Ph != 0) ShowAimLine(Ph);
		if (DrawClock >= LGCore::Wickeye::Draw)
		{
			ReleaseBolt();
			UE_LOG(LogLastGod, Log, TEXT("Wickeye %s: looses at %.1f m"), *GetName(), Dist);
			ShowAimLine(0);
			SetTell(0.f, TellColor);
			KindAttack = NAME_None;
			DrawClock = -1.f;
			Tokens->OnStrikeFinished(false, true);
			ReloadLeft = LGCore::Wickeye::Reload;
			SetState(ELGFoeState::Recover, LGCore::Wickeye::Reload);
			ShowRest(); // (LGFoeBody.cpp): his hand goes back for the next arrow
		}
		return true;
	}
	if (State != ELGFoeState::Chase) return false;
	if (Dist > LGCore::Wickeye::HoldMin + 1.f) Retreated = 0.f; // a new approach
	SetActorRotation(FRotator(0.f, FMath::FixedTurn(GetActorRotation().Yaw, U.Rotation().Yaw, 260.f * Dt), 0.f));
	if (Dist < LGCore::Wickeye::BackOffInside)
	{
		if (!HasSight()) return false; // (rule 8: he is behind the rock beside it: round it on foot, with the knife)
		FHitResult Wall;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LGWickeyeBack), false, this);
		const bool bCornered = GetWorld()->LineTraceSingleByChannel(Wall, GetActorLocation(), GetActorLocation() - U * 150.f, ECC_Pawn, Q);
		if (Retreated < LGCore::Wickeye::MaxRetreat && !bCornered)
		{
			GetCharacterMovement()->MaxWalkSpeed = 330.f;
			AddMovementInput(-U, 1.f);
			Retreated += 3.3f * Dt;
			return true;
		}
		return false; // planted: it fights with the knife
	}
	// (the ranged slot, so the bolt no longer waits for the melee holder; 1.0.28: the one token)
	const int32 Aside = ReloadLeft <= 0.3f && Dist < 16.f && HasSight() ? MindInWay() : 0; // (rule 9: never into a friend's back)
	if (ReloadLeft <= 0.f && Dist < 16.f && Aside == 0 && HasSight() && Tokens->MayStartRanged(this))
	{
		KindAttack = TEXT("aim");
		WindupDuration = LGCore::Wickeye::Draw;
		SetState(ELGFoeState::Windup, LGCore::Wickeye::Draw + 0.5f);
		AttackTime = 0.f;
		DrawClock = 0.f;
		bHit = false;
		AimDir = U;
		AimPhaseShown = -1;
		// (the bow comes up and the arm goes back, LGFoeBody.cpp; 0.1 s longer than the draw, so that the arms sink from there)
		if (!ShowPose(LGCore::FoePose::EMoment::Draw, LGCore::Wickeye::Draw + 0.1f)) LGAnim::Play(this, TEXT("Foe_Heavy"), LGCore::Wickeye::Draw + 0.6f);
		LGAudio::Event(this, TEXT("foe.tell"), GetActorLocation(), 0.8f, TEXT("wickeye draw"));
		UE_LOG(LogLastGod, Log, TEXT("Wickeye %s: draws at %.1f m"), *GetName(), Dist);
		return true;
	}
	// holds 8-14 m: walks in from further, otherwise edges sideways
	// (rules 7 and 8: behind a living shield while there is one; without a clear line it walks round for one)
	if (FVector Goal; !HasSight()) { GetCharacterMovement()->MaxWalkSpeed = LGCore::FoeBrain::SeekMps * 100.f; AddMovementInput(MindSeek(U), 1.f); }
	else if (Aside != 0) { GetCharacterMovement()->MaxWalkSpeed = 300.f; AddMovementInput(FVector(-U.Y, U.X, 0.f) * static_cast<float>(Aside), 1.f); }
	else if (MindShelter(Goal) && FVector::Dist2D(Goal, GetActorLocation()) > 80.f) { GetCharacterMovement()->MaxWalkSpeed = 300.f; AddMovementInput((Goal - GetActorLocation()).GetSafeNormal2D(), 1.f); }
	else if (Dist > LGCore::Wickeye::HoldMax) { GetCharacterMovement()->MaxWalkSpeed = 300.f; AddMovementInput(U, 1.f); }
	else { GetCharacterMovement()->MaxWalkSpeed = 120.f; AddMovementInput(FVector(-U.Y, U.X, 0.f) * Strafe, 0.6f); }
	return true;
}

void ALGEnemy::RiseFromBelow(float InTaller)
{
	RiseLeft = 1.4f;
	RiseUp = 200.f * InTaller;
	LGAudio::Event(this, TEXT("drowned_rise"), GetActorLocation(), 1.f, LookKey());
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetCharacterMovement()->SetMovementMode(MOVE_None);
	// (at that size his feet are on the snow with his middle that much higher)
	AddActorWorldOffset(FVector(0, 0, 100.f * (InTaller - 1.f) - RiseUp));
	ShowPose(LGCore::FoePose::EMoment::Rise, RiseLeft); // (LGFoeBody.cpp): he climbs out; he was lifted straight up, standing
	if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Spawn(TEXT("crack"), GetActorLocation() + FVector(0, 0, 200.f), FRotator::ZeroRotator, 0.6f, 0.8f);
}

// ---------------------------------------------------------------- the sound of a blow
FName ALGEnemy::HitMaterial(const FLGHit& Hit) const
{
	const ALGCharacter* A = Arin();
	switch (Kind)
	{
	case ELGFoeKind::Shieldbearer:
		// (the same test as ScaleIncoming: the tower shield takes it from the front)
		return bShield && A && FoeFront(this, A) < 70.f && Hit.Source != ELGSource::Fire ? FName(TEXT("shield")) : FName(TEXT("armor"));
	case ELGFoeKind::Veyr:
	case ELGFoeKind::Warden: return TEXT("armor");
	case ELGFoeKind::Drowned:
	case ELGFoeKind::Mardun: return TEXT("ice");
	case ELGFoeKind::Thornling:
	case ELGFoeKind::Thornwarden: return TEXT("wood");
	default: return TEXT("flesh");
	}
}

// ---------------------------------------------------------------- incoming blows
float ALGEnemy::ScaleIncoming(const FLGHit& Hit, float Amount)
{
	ALGCharacter* A = Arin();
	switch (Kind)
	{
	case ELGFoeKind::Shieldbearer:
		if (bShield && !ShieldWide() && A && FoeFront(this, A) < 70.f && Hit.Source != ELGSource::Fire) // (rule 3: knocked wide by its own missed blow)
		{
			ShieldHits += Hit.Source == ELGSource::Heavy ? 2 : 1;
			if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Spawn(TEXT("hit"), Shield ? Shield->GetComponentLocation() : GetActorLocation(), GetActorRotation(), 0.5f, 0.6f);
			if (Hit.MoveId.IsNone()) LGAudio::Event(this, TEXT("hit.shield"), GetActorLocation(), 0.8f, TEXT("shield"));
			if (ShieldHits >= 7)
			{
				bShield = false;
				if (Shield) Shield->SetVisibility(false, true);
				if (ULGProgressSubsystem* P = FoeProg(this)) P->Toast(TEXT("The shield splits"), ULGProgressSubsystem::Amber, 1.8f);
			}
			else if (State == ELGFoeState::Chase || State == ELGFoeState::Idle) ShowPose(LGCore::FoePose::EMoment::Guard, 1.f); // (LGFoeBody.cpp): the shield jerks up to meet it
			return FMath::RoundToFloat(Amount * 0.15f);
		}
		return Amount;
	case ELGFoeKind::Warden:
		if (bLanternLit && Hit.Source == ELGSource::Heavy)
		{
			bLanternLit = false;
			SetLanternGlow(0.f);
			LGAudio::Event(this, TEXT("lantern_break"), GetActorLocation() + FVector(0, 0, 80.f), 1.f, TEXT("heavy blow"));
			if (ULGProgressSubsystem* P = FoeProg(this)) { P->SpawnOrbs(GetActorLocation() + FVector(0, 0, 60.f), 1, 1, 2, 4); P->Note(TEXT("lantern_warden")); }
			SetState(ELGFoeState::Stagger, 1.8f);
			BreakLastLantern(TEXT("heavy blow"));
		}
		return Amount;
	case ELGFoeKind::Hunter:
		if (!IsWickeye()) return Amount;
		// a Kindle (fire) cracks the lens by itself; blinded, it takes half again
		if (Hit.Source == ELGSource::Fire && !bEyeBroken) BreakEye(Arin(), TEXT("fire"));
		return bEyeBroken ? Amount * LGCore::Wickeye::BlindedTakes : Amount;
	case ELGFoeKind::Thornling:
		if (Hit.Source == ELGSource::Fire) BurnedLeft = 3.f;
		else RegrowDebt += Amount * 0.5f;
		return Amount;
	case ELGFoeKind::Mardun:
	{
		// (LGCore/LGMardunFight.h): frozen by the hook he takes double; fire only makes steam
		if (FrozenLeft <= 0.f && Hit.Source == ELGSource::Fire)
		{
			if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Spawn(TEXT("hit"), Hit.Contact.IsZero() ? GetActorLocation() : Hit.Contact, FRotator::ZeroRotator, 0.4f, 1.6f);
			if (ULGProgressSubsystem* P = FoeProg(this); P && Hooks == 0 && !MardunFightOn()) P->Toast(TEXT("Fire only makes steam"), ULGProgressSubsystem::FrostBlue, 2.f);
		}
		// r2: blows before his first hook are counted, and a plain line tells the player to hook him (LGMardunRuntime.cpp)
		if (MardunFightOn() && FrozenLeft <= 0.f && Hooks == 0) { ++MardunProbe.BladeHits; MardunHookHint(Hit.Source == ELGSource::Fire); }
		// (r2: open after his slam or a parry he takes double; struck from behind, rolled through his legs, a little more)
		const ALGCharacter* Striker = Arin();
		const bool bBehind = Striker && FoeFront(this, Striker) > LGCore::MardunFight::BehindDeg;
		const float Scaled = !MardunFightOn() ? Amount * (FrozenLeft > 0.f ? 2.2f : Hit.Source == ELGSource::Fire ? 0.12f : 0.3f) // (as 1.0.48)
			: Amount * LGCore::MardunFight::Takes(FrozenLeft > 0.f, Hit.Source == ELGSource::Fire, MardunOpenLeft > 0.f, bBehind);
		// at a tenth he breaks and the beatdown ends him: no blow takes him past it (the beatdown's last one does)
		if (MardunFinishOn() && MardunFinish.Step != LGCore::MardunFight::EStep::Kill && MardunFinish.Step != LGCore::MardunFight::EStep::Done)
		{
			const float Room = Health->GetHealth() - Health->GetMaxHealth() * LGCore::MardunFight::FinishAt;
			return Room <= 0.f ? 0.f : FMath::Min(Scaled, Room);
		}
		return Scaled;
	}
	case ELGFoeKind::Thornwarden:
		if (Hit.Source == ELGSource::Fire)
		{
			// tuning: two burns within a window make the stems sag and bare the
			// knot's tail; none while it rages after an unravel
			// (LGCore/LGThornFight.h: the window BurnWindowS, so the second F has 3.5 s past FIRE's cooldown, not 1.5;
			// the tail shows for TailOpenS and it stands staggered while it does: no turn, no power move, no blow)
			using TF = LGCore::ThornFight;
			BurnedLeft = TF::BurnWindowS;
			++ThornProbe.Burns;
			ThornProbe.Fire += Amount * 0.5f;
			const bool bRaging = FuryLeft > 0.f, bWasOpen = ExposedLeft > 0.f;
			const bool bOpens = !bRaging && !bWasOpen && ++BurnStacks >= TF::BurnsForTail;
			if (bOpens)
			{
				ThornOpenTail(false);
			}
			// (a line every burn of every cycle, not only before the first pull; LGTouch::Words names FIRE and PULL)
			TF::EHint Said = TF::EHint::BurnAgain;
			const float NowS = GetWorld()->GetTimeSeconds();
			if (TF::HintOnBurn(bOpens, bRaging, bWasOpen, Said) && (Said != TF::EHint::BurnInRage || NowS - ThornRageHintAt >= TF::RageHintEveryS))
				if (ULGProgressSubsystem* P = FoeProg(this))
				{
					if (Said == TF::EHint::BurnInRage) ThornRageHintAt = NowS;
					const FString Line = UTF8_TO_TCHAR(TF::Hint(Said, ThornProbe.Unravels, BurnStacks).c_str());
					P->Toast(Line, ULGProgressSubsystem::Ember, Said == TF::EHint::TailShows ? 3.f : 2.f);
					UE_LOG(LogLastGod, Log, TEXT("ThornFight: hint \"%s\""), *Line);
				}
			// (only the tail ends it: a burn never takes it under its strands' hold)
			return TF::Takes(Amount * 0.5f, Health->GetHealth(), Health->GetMaxHealth(), ThornProbe.Unravels, false);
		}
		{
			using TF = LGCore::ThornFight;
			const float Cut = TF::Takes(Amount, Health->GetHealth(), Health->GetMaxHealth(), ThornProbe.Unravels, false);
			RegrowDebt += Cut * 0.75f;
			ThornProbe.Blade += Cut;
			const float NowS = GetWorld()->GetTimeSeconds();
			// (after a defeat here the blade frays the knot too: TF::CutForTail)
			if (const int32 Help = LGHelp::Level(this); Help > 0 && ExposedLeft <= 0.f && FuryLeft <= 0.f && !IsDead())
			{
				ThornCutSince += Amount;
				if (TF::BladeSags(Help, ThornCutSince, Health->GetMaxHealth()))
				{
					ThornOpenTail(true);
					if (ULGProgressSubsystem* P = FoeProg(this)) P->Toast(UTF8_TO_TCHAR(TF::Hint(TF::EHint::TailCut, ThornProbe.Unravels, 0).c_str()), ULGProgressSubsystem::Ember, 3.f);
					return Cut;
				}
			}
			// (blades stop at its strands' hold; a player cutting on at 5% is told the way)
			if (TF::HintOnBlade(Amount, Cut, NowS - ThornBladeHintAt) && ExposedLeft <= 0.f && FuryLeft <= 0.f)
				if (ULGProgressSubsystem* P = FoeProg(this))
				{
					ThornBladeHintAt = NowS;
					const FString Line = UTF8_TO_TCHAR(TF::Hint(TF::EHint::BladesHeld, ThornProbe.Unravels, BurnStacks).c_str());
					P->Toast(Line, ULGProgressSubsystem::Ember, 2.2f);
					UE_LOG(LogLastGod, Log, TEXT("ThornFight: hint \"%s\""), *Line);
				}
			return Cut;
		}
	default:
		return Amount;
	}
}

// (LGCore/LGThornFight.h): its stems sag, the knot's tail shows and it stands staggered while it does. bBlade: frayed by
// the blade (after a defeat) and not by three burns
void ALGEnemy::ThornOpenTail(bool bBlade)
{
	using TF = LGCore::ThornFight;
	BurnStacks = 0;
	ThornCutSince = 0.f;
	ExposedLeft = TF::TailOpenS;
	ThornTail.Open();
	if (InBossMove()) EndBossMove();
	SetState(ELGFoeState::Stagger, TF::TailOpenS);
	KindAttack = NAME_None;
	++ThornProbe.Tails;
	// (C3-09): the first time the tail shows, Arin says what his father taught him
	if (ThornProbe.Tails == 1) FightScene(this, TEXT("thorn_tail"));
	UE_LOG(LogLastGod, Log, TEXT("ThornFight: the stems sag%s, the tail shows for %.1f s (health %.0f%%)"), bBlade ? TEXT(" under the blade") : TEXT(""), TF::TailOpenS, GetHealthFraction() * 100.f);
}

// a strand comes away: pulled (PULL from its side or back), or cut by blows on the bared tail (bBlade, after a defeat only)
void ALGEnemy::ThornUnravel(ALGCharacter* By, bool bBlade)
{
	using TF = LGCore::ThornFight;
	ULGProgressSubsystem* P = FoeProg(this);
	// not the loop, the tail: UnravelShare of it comes away in his hand and a heartwood orb with it, then it rages
	// for FuryS (LGCore/LGThornFight.h)
	const float Off = By ? FoeFront(this, By) : 180.f, AtM = By ? FVector::Dist2D(By->GetActorLocation(), GetActorLocation()) / 100.f : 0.f;
	++Hooks;
	++ThornProbe.Unravels;
	ExposedLeft = 0.f;
	RegrowDebt = 0.f;
	FuryLeft = TF::FuryS;
	// (UnravelShare of it; the last strand ends it, the ones before never take it under the strands' hold)
	Health->ApplyDamage(TF::Takes(Health->GetMaxHealth() * TF::UnravelShare, Health->GetHealth(), Health->GetMaxHealth(), ThornProbe.Unravels - 1, true));
	// (kept across a defeat; the last pull ends it and is forgotten: LGCore::ThornFight::Memory)
	if (const ALGGameMode* Mode = GetWorld()->GetAuthGameMode<ALGGameMode>())
		if (ALGChapterDirector* D = Mode->GetDirector()) { if (IsDead()) D->ThornMemory.Forget(); else D->ThornMemory.Pulled(ThornProbe.Unravels); }
	if (P && By) P->SpawnOrbs(By->GetActorLocation() + (GetActorLocation() - By->GetActorLocation()).GetSafeNormal2D() * 150.f, TF::HeartwoodOnPull, 1, 0);
	if (bBlade) { UE_LOG(LogLastGod, Log, TEXT("ThornFight: tail cut away by %d blows at %.1f m, health %.0f/%.0f (%d of %d)"), ThornTail.Struck, AtM, Health->GetHealth(), Health->GetMaxHealth(), ThornProbe.Unravels, TF::UnravelsToKill()); }
	else { UE_LOG(LogLastGod, Log, TEXT("ThornFight: tail pulled from %.0f deg at %.1f m, health %.0f/%.0f (%d of %d)"), Off, AtM, Health->GetHealth(), Health->GetMaxHealth(), ThornProbe.Unravels, TF::UnravelsToKill()); }
	// (the strands left and what comes next, each pull)
	if (P)
	{
		if (!IsDead())
		{
			const FString Line = UTF8_TO_TCHAR(TF::Hint(TF::EHint::Unravelled, ThornProbe.Unravels, BurnStacks).c_str());
			P->Toast(Line, ULGProgressSubsystem::Ember, 2.6f);
			UE_LOG(LogLastGod, Log, TEXT("ThornFight: hint \"%s\""), *Line);
		}
		if (!bBlade) P->Note(TEXT("hook_boss"));
	}
	if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Spawn(TEXT("shockwave"), GetActorLocation(), GetActorRotation(), 1.f, 1.f);
	if (IsDead())
	{
		FLGHit Hit;
		Hit.From = By ? By->GetActorLocation() : GetActorLocation();
		Hit.Source = ELGSource::Chain;
		Die(Hit, (GetActorLocation() - Hit.From).GetSafeNormal2D());
	}
	else SetState(ELGFoeState::Stagger, 2.6f);
}

// part 12: a hurled boat goes through his shield (LGHaulRuntime.cpp)
void ALGEnemy::SplitShield()
{
	if (!bShield) return;
	bShield = false;
	if (Shield) Shield->SetVisibility(false, true);
	if (ULGProgressSubsystem* P = FoeProg(this)) P->Toast(TEXT("The shield splits"), ULGProgressSubsystem::Amber, 1.8f);
}

bool ALGEnemy::OnTetherHooked(ALGCharacter* By)
{
	ULGProgressSubsystem* P = FoeProg(this);
	const ULGSaveSubsystem* Save = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
	switch (Kind)
	{
	case ELGFoeKind::Mardun:
		if (ExposedLeft > 0.f)
		{
			// his own shackle: hooked by it, hauled up out of the water, freezing
			++Hooks;
			ExposedLeft = 0.f;
			FrozenLeft = LGCore::BossStage::FreezeSeconds * GodOpen(this);
			FreezeT = 0.f;
			FreezeMeshBase = GetMesh()->GetRelativeLocation();
			SetState(ELGFoeState::Stagger, LGCore::BossStage::FreezeSeconds);
			KindAttack = NAME_None;
			// he is hauled up and fights the ice at once
			LGAnim::Play(this, TEXT("Foe_Hit"), 0.8f);
			if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Spawn(TEXT("mardunHit"), Look ? Look->WeakPoint() : GetActorLocation(), GetActorRotation(), 1.f, 1.6f);
			if (P) { P->Toast(MardunFightOn() ? TEXT("Frozen! Hit him now: double damage") : TEXT("Hooked by his own shackle: he freezes"), ULGProgressSubsystem::FrostBlue, MardunFightOn() ? 2.4f : 1.4f); P->Note(TEXT("hook_boss")); }
			// r2: the hook pays on the spot (LGCore::MardunFight::HookDamagePct, never past the finisher's tenth): his bar drops,
			// a stop and a kick, so the player sees what the hook did
			if (MardunFightOn())
			{
				const float Room = Health->GetHealth() - Health->GetMaxHealth() * LGCore::MardunFight::FinishAt;
				if (Room > 0.f) Health->ApplyDamage(FMath::Min(Room, Health->GetMaxHealth() * LGCore::MardunFight::HookDamagePct));
				if (ULGHitStopSubsystem* Stop = GetWorld()->GetSubsystem<ULGHitStopSubsystem>(); Stop && By) Stop->Freeze(By, this, 0.14f);
				if (By) if (ULGCameraRig* Rig = By->GetCameraRig()) Rig->AddTrauma(0.45f);
				MardunLightHook(false);
			}
			LGAudio::Cause(this, TEXT("move.hook"), GetActorLocation(), TEXT("boss shackle"));
			LGAudio::Event(this, TEXT("hook_bite"), GetActorLocation(), 1.f, TEXT("boss shackle"));
		}
		else if (P) P->Toast(TEXT("Too heavy: wait for the link in his chest to glow"), ULGProgressSubsystem::FrostBlue, 2.f);
		return true;
	case ELGFoeKind::Thornwarden:
	{
		using TF = LGCore::ThornFight;
		++ThornProbe.Pulls;
		// (its side counts, TakeFromDeg off its nose; FoeFront is the angle off its nose to Arin)
		if (ExposedLeft > 0.f && By && FoeFront(this, By) < 180.f - TF::TakeFromDeg)
		{
			++ThornProbe.RefusedFront;
			UE_LOG(LogLastGod, Log, TEXT("ThornFight: PULL refused from its front (%.0f deg off its nose)"), FoeFront(this, By));
			if (P) P->Toast(TEXT("The tail is behind it: get to its side"), ULGProgressSubsystem::Ember, 1.6f);
			return true;
		}
		if (ExposedLeft > 0.f)
		{
			ThornUnravel(By, false);
		}
		else
		{
			++ThornProbe.RefusedClosed;
			if (P) P->Toast(TEXT("It only binds tighter: burn it first (Ember Surge · F)"), ULGProgressSubsystem::Ember, 2.f);
		}
		return true;
	}
	case ELGFoeKind::Shieldbearer:
		if (bShield && Save && Save->bUndertow)
		{
			bShield = false;
			if (Shield) Shield->SetVisibility(false, true);
			SetState(ELGFoeState::Stagger, 1.5f);
			if (P) { P->Toast(TEXT("Undertow tears the shield away"), ULGProgressSubsystem::FrostBlue, 2.f); P->Note(TEXT("shield_torn")); }
			return true;
		}
		return false;
	case ELGFoeKind::Hunter:
		UE_LOG(LogLastGod, Log, TEXT("Wickeye %s: hooked (lens %s, state %d)"), *GetName(), IsLensOpen() ? TEXT("open") : TEXT("shut"), static_cast<int32>(State));
		// PULL frees the stolen sight from the drawing Wickeye's lens
		if (IsLensOpen()) { BreakEye(By, TEXT("PULL")); return true; }
		return false;
	case ELGFoeKind::Warden:
		if (bLanternLit)
		{
			bLanternLit = false;
			SetLanternGlow(0.f);
			LGAudio::Event(this, TEXT("lantern_break"), GetActorLocation() + FVector(0, 0, 80.f), 1.f, TEXT("tether"));
			if (P) { P->SpawnOrbs(GetActorLocation() + FVector(0, 0, 60.f), 1, 1, 2, 4); P->Note(TEXT("lantern_warden")); }
			if (bLastLantern) { BreakLastLantern(TEXT("PULL")); return true; }
		}
		return false;
	case ELGFoeKind::Veyr:
		// (LGCore/LGVeyr.h): Pyre Bind through the chest hollow a survived howl opened: a fifth of his health
		if (ExposedLeft > 0.f && VeyrPhased())
		{
			++Hooks;
			ExposedLeft = 0.f;
			Health->ApplyDamage(FinisherFloor(Health->GetMaxHealth() * LGCore::VeyrFight::PyreBindShare)); // (LGCore::Hammer::ClampToFloor)
			SetState(ELGFoeState::Stagger, 2.f);
			if (P) { P->Toast(TEXT("Pyre Bind: the chain burns through his hollow"), ULGProgressSubsystem::Ember, 2.6f); P->Note(TEXT("hook_boss")); }
			if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Spawn(TEXT("fury"), GetActorLocation() + FVector(0, 0, 150.f), GetActorRotation(), 1.f, 1.2f);
			LGAudio::Event(this, TEXT("hook_bite"), GetActorLocation(), 1.f, TEXT("boss hollow"));
			UE_LOG(LogLastGod, Log, TEXT("Veyr: Pyre Bind through the open chest (health %.0f)"), Health->GetHealth());
			return true;
		}
		return false;
	default:
		return false;
	}
}

void ALGEnemy::QAHookShackle()
{
	if (Kind != ELGFoeKind::Mardun) return;
	ExposedLeft = 1.f;
	OnTetherHooked(Arin());
}

// ---------------------------------------------------------------- the brains
void ALGEnemy::BreakLastLantern(const TCHAR* How)
{
	if (!bLastLantern || IsDead()) return;
	bLastLantern = false;
	const float Was = GetHealthFraction();
	if (Health) Health->StandBackUp(LGCore::BossStage::AfterLastLantern(Was));
	SetState(ELGFoeState::Stagger, LGCore::BossStage::LastLanternStagger);
	UE_LOG(LogLastGod, Log, TEXT("Warden %s: the last lantern broken by %s: down %.1f s, health %.0f%% -> %.0f%%"), *GetName(), How, LGCore::BossStage::LastLanternStagger, Was * 100.f, GetHealthFraction() * 100.f);
}

bool ALGEnemy::TickKind(float Dt, float Dist, const FVector& ToArin)
{
	Cooldown -= Dt;
	// (on the iPhone 16): the Raincaller Captain's last stage lifts the last lantern (its objective
	// says so); broken, it ends the fight (LGCore::BossStage::LastLanternAt, BreakLastLantern)
	if (Kind == ELGFoeKind::Warden && bLastSceneOverride && !bLastLantern && !IsDead() && GetHealthFraction() <= LGCore::BossStage::LastLanternAt && !bLastLanternDone)
	{
		bLastLantern = bLastLanternDone = true;
		bLanternLit = true;
		SetLanternGlow(LanternCandelas * 2.5f);
		UE_LOG(LogLastGod, Log, TEXT("Warden %s: the last lantern lit at %.0f%% of his health"), *GetName(), GetHealthFraction() * 100.f);
	}
	BurnedLeft = FMath::Max(0.f, BurnedLeft - Dt);
	ALGCharacter* A = Arin();
	if (IsWickeye() && TickWickeye(Dt, Dist, ToArin)) return true;
	// the dressed bodies show the state: Mardun's link blazes while it can be hooked and his water freezes white
	// when hauled out; the Thornwarden's core flares as it burns and blazes when its knot's tail shows; Veyr's hollow
	// flame gutters up through a wind-up
	if (Look)
	{
		const bool bWinding = State == ELGFoeState::Windup || State == ELGFoeState::Strike;
		// (r2: hookable, the link pulses, not a steady light the eye stops seeing)
		if (Kind == ELGFoeKind::Mardun) { Look->SetGlow(ExposedLeft > 0.f ? (MardunFightOn() ? 0.55f + 0.45f * (0.5f + 0.5f * FMath::Sin(GetWorld()->GetTimeSeconds() * 5.f)) : 1.f) : FrozenLeft > 0.f ? 0.5f : 0.12f); Look->SetFrost(FrozenLeft > 0.f ? 1.f : 0.f); }
		else if (Kind == ELGFoeKind::Thornwarden) { Look->SetGlow(ExposedLeft > 0.f ? 1.f : FuryLeft > 0.f ? 0.75f : BurnedLeft > 0.f ? 0.55f : 0.2f); Look->SetBurn(BurnedLeft > 0.f || FuryLeft > 0.f ? 1.f : 0.f); }
		else if (Kind == ELGFoeKind::Thornling) Look->SetBurn(BurnedLeft > 0.f ? 1.f : 0.f);
		else Look->SetGlow(bWinding ? 0.8f : 0.25f);
	}
	ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>();
	if (RiseLeft > 0.f)
	{
		RiseLeft -= Dt;
		AddActorWorldOffset(FVector(0, 0, RiseUp * Dt / 1.4f));
		SetTell(4.f * (1.f - RiseLeft / 1.4f), FLinearColor(0.3f, 0.6f, 1.f));
		if (RiseLeft <= 0.f)
		{
			GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			GetCharacterMovement()->SetMovementMode(MOVE_Walking);
			SetTell(0.f, FLinearColor(0.3f, 0.6f, 1.f));
			State = ELGFoeState::Chase;
		}
		return true;
	}
	// cut briars grow back unless fire touched them
	if ((Kind == ELGFoeKind::Thornling || Kind == ELGFoeKind::Thornwarden) && RegrowDebt > 0.f && BurnedLeft <= 0.f)
	{
		// (the Thornwarden's at LGCore::ThornFight::RegrowPerS, was 14/s)
		const float Back = FMath::Min(RegrowDebt, (Kind == ELGFoeKind::Thornwarden ? LGCore::ThornFight::RegrowPerS : 5.f) * Dt);
		RegrowDebt -= Back;
		Health->Heal(Back);
		if (Kind == ELGFoeKind::Thornwarden) ThornProbe.Regrown += Back;
	}
	if (Kind == ELGFoeKind::Thornwarden)
	{
		const bool bWasRaging = FuryLeft > 0.f;
		FuryLeft = FMath::Max(0.f, FuryLeft - Dt);
		ThornAfterGrabLeft = FMath::Max(0.f, ThornAfterGrabLeft - Dt);
		if (BurnedLeft <= 0.f) BurnStacks = 0;
		// raging after an unravel: it presses its attacks, never two closer than FuryMinGap (it was none: 6 s of blows
		// back to back killed Arin after each pull), and never sooner than AfterGrabGap after its grab
		if (FuryLeft > 0.f) Cooldown = LGCore::ThornFight::RageCooldown(Cooldown, ThornAfterGrabLeft);
		// (its rage over, the next step is said: burn it again)
		if (bWasRaging && FuryLeft <= 0.f && !IsDead())
			if (ULGProgressSubsystem* P = FoeProg(this))
			{
				const FString Line = UTF8_TO_TCHAR(LGCore::ThornFight::Hint(LGCore::ThornFight::EHint::RageSpent, ThornProbe.Unravels, BurnStacks).c_str());
				P->Toast(Line, ULGProgressSubsystem::Ember, 2.4f);
				UE_LOG(LogLastGod, Log, TEXT("ThornFight: hint \"%s\""), *Line);
			}
		// (a roll begun in the tell's last RollCountsS beats the blow that follows)
		if (const ALGCharacter* RA = Arin(); RA && LGCore::ThornFight::RollBeats(State == ELGFoeState::Windup, Timer, RA->IsDodging())) bThornRolled = true;
		// its fight's clock, its lowest, and one health line each tenth it crosses (the logs had none)
		// (the clock itself runs in TickBossMoves with the boss moves' own, every tick, a grab's too)
		if (bBossProfileSet && !IsDead())
		{
			ThornProbe.LowestFrac = FMath::Min(ThornProbe.LowestFrac, GetHealthFraction());
			const int32 Step = LGCore::ThornFight::HealthStep(GetHealthFraction());
			if (Step != ThornHealthStep)
			{
				ThornHealthStep = Step;
				UE_LOG(LogLastGod, Log, TEXT("ThornFight: health %.0f/%.0f (%.0f%%) at %.1f s: burns %d, tails %d, pulls %d, unravels %d, Arin hit %d times (%.0f)"), Health->GetHealth(), Health->GetMaxHealth(), GetHealthFraction() * 100.f,
					ThornProbe.FightS, ThornProbe.Burns, ThornProbe.Tails, ThornProbe.Pulls, ThornProbe.Unravels, ThornProbe.ArinHits, ThornProbe.ArinDamage);
			}
		}
		if (ExposedLeft > 0.f)
		{
			// (after a defeat, blows enough on the bared tail tear the strand as a PULL does)
			if (!IsDead() && LGCore::ThornFight::BladeTears(LGHelp::Level(this), true, ThornTail.Struck)) { ThornUnravel(Arin(), true); return true; }
			// (a window that closes unpulled is logged with the blows on it: the tail closed, no freeze)
			ThornTail.OpenFor += Dt;
			if ((ExposedLeft -= Dt) <= 0.f)
			{
				ExposedLeft = 0.f;
				++ThornProbe.TailsClosed;
				UE_LOG(LogLastGod, Log, TEXT("%s"), UTF8_TO_TCHAR(LGCore::ThornFight::TailClosedLine(ThornTail).c_str()));
			}
		}
		// (b56g3: the stagger its tail opens with was cut short and it slammed, threw thorns and grabbed while the tail
		// showed, so the bot side-stepped through two windows of five and never pulled: it stays staggered while it shows)
		if (ExposedLeft > 0.f && !IsDead() && (State == ELGFoeState::Idle || State == ELGFoeState::Chase || State == ELGFoeState::Windup || State == ELGFoeState::Strike || State == ELGFoeState::Recover))
		{
			if (InBossMove()) EndBossMove();
			KindAttack = NAME_None;
			SetState(ELGFoeState::Stagger, ExposedLeft);
		}
		SetTell(ExposedLeft > 0.f ? 18.f + 10.f * FMath::Sin(GetWorld()->GetTimeSeconds() * 12.f) : 2.f, ExposedLeft > 0.f ? FLinearColor(1.f, 0.7f, 0.2f) : FLinearColor(1.f, 0.3f, 0.06f));
	}
	if (Kind == ELGFoeKind::Mardun)
	{
		// his face (SKM_Mardun's morph targets; nothing happens on a body without them)
		{
			const bool bWind = State == ELGFoeState::Windup && (KindAttack == TEXT("slam") || KindAttack == TEXT("wave") || KindAttack == TEXT("sweep"));
			const LGCore::BossStage::FaceWeights F = LGCore::BossStage::MardunFace(bWind, WindupDuration > 0.f ? AttackTime / WindupDuration : 0.f, ExposedLeft > 0.f, FrozenLeft > 0.f ? FreezeT : -1.f);
			// while his own voiced line plays his jaw follows its loudness, in a scene or in play
			const float Speech = ULGFaceComponent::SpeechJaw(GetWorld(), TEXT("Mardun"));
			const bool bSpeaking = Speech > 0.f || [this] { const ALGGameMode* GM = GetWorld()->GetAuthGameMode<ALGGameMode>(); const FLGLine* Ln = GM && GM->GetDirector() ? GM->GetDirector()->CurrentLine() : nullptr; return Ln && Ln->Speaker == TEXT("Mardun") && GM->GetDirector()->LineVoiced(); }();
			const bool bFaceLive = ULGFaceComponent::SceneView(GetWorld()) || (bSpeaking && GetMesh()->WasRecentlyRendered(0.25f));
			if (ULGFaceComponent::MorphABState() == 0 || !bFaceLive) { if (bMardunFaceSet) GetMesh()->ClearMorphTargets(); bMardunFaceSet = false; if (bSpeaking) ULGFaceComponent::NoteJaw(TEXT("Mardun"), 0.f); }
			else
			{
				const float Jaw = FMath::Max(F.JawOpen, Speech);
				if (bSpeaking) ULGFaceComponent::NoteJaw(TEXT("Mardun"), GetMesh()->GetSkeletalMeshAsset() && GetMesh()->GetSkeletalMeshAsset()->FindMorphTarget(TEXT("JawOpen")) ? Jaw : -1.f);
				GetMesh()->SetMorphTarget(TEXT("BrowDown"), F.BrowDown);
				GetMesh()->SetMorphTarget(TEXT("JawOpen"), Jaw);
				GetMesh()->SetMorphTarget(TEXT("Snarl"), F.Snarl);
				bMardunFaceSet = true;
				++ULGFaceComponent::MorphCutFrames;
			}
		}
		using MF = LGCore::MardunFight;
		// broken at a tenth of his health, the beatdown ends him (LGMardunRuntime.cpp); the dive runs its
		// own clock (his capsule on the ice, the body sinking and rising)
		if (MardunFinishOn() && MardunFinish.Step == MF::EStep::Off && GetHealthFraction() <= MF::FinishAt + 0.001f && A && !A->IsCinematic())
		{
			StartMardunFinish();
			return true;
		}
		if (TickMardunDive(Dt)) return true;
		if (FrozenLeft > 0.f)
		{
			namespace BS = LGCore::BossStage;
			const float Before = FreezeT;
			FreezeT += Dt;
			FrozenLeft -= Dt;
			SetTell(6.f, FLinearColor(0.85f, 0.92f, 1.f));
			// the struggle. Each pulse he wrenches against the ice (a hit reaction, cracking ice and steam at
			// the link, a flare of the key and rim); the body trembles between; the countdown names the seconds left
			const int32 Pulse = BS::PulseCrossed(Before, FreezeT);
			if (Pulse >= 0)
			{
				LGAnim::Play(this, ANSI_TO_TCHAR(BS::PulseClip(Pulse)), 0.75f);
				if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>())
				{
					const FVector At = Look ? Look->WeakPoint() : GetActorLocation() + FVector(0, 0, 150.f);
					FX->Spawn(TEXT("mardunHit"), At, GetActorRotation(), BS::PulseStrength(Pulse), 0.8f + 0.8f * BS::PulseStrength(Pulse));
					// (low at his feet, small, one at a time: FX.json grounds it, LGFX caps it; it sat at his waist at
					// 1.2 to 2.2 on every pulse and the pulses stacked into a wall of fog)
					FX->Spawn(TEXT("mardunMist"), GetActorLocation(), FRotator::ZeroRotator, 1.f, LGCore::FXCap::PulseMistScale(BS::PulseStrength(Pulse)));
				}
				LGAudio::Event(this, TEXT("hook_bite"), GetActorLocation(), 0.4f + 0.5f * BS::PulseStrength(Pulse), TEXT("boss shackle struggle"));
			}
			if (Look) Look->SetLightBoost(FMath::Clamp(BS::ShakeCm(FreezeT) / 4.f, 0.f, 1.f));
			{
				const float Amp = BS::ShakeCm(FreezeT);
				const float Tm = GetWorld()->GetTimeSeconds();
				GetMesh()->SetRelativeLocation(FreezeMeshBase + FVector(Amp * FMath::Sin(Tm * 53.f), Amp * FMath::Sin(Tm * 41.f + 1.3f), 0.f));
			}
			if (BS::CueChanged(Before, FreezeT) || Before == 0.f)
				if (ULGProgressSubsystem* P = FoeProg(this))
				{
					const FString Line = ANSI_TO_TCHAR(BS::CueLine(FreezeT));
					if (!Line.IsEmpty()) P->Toast(Line, BS::Cue(FreezeT).bWarn ? ULGProgressSubsystem::Amber : ULGProgressSubsystem::FrostBlue, 1.1f);
				}
			if (FrozenLeft <= 0.f)
			{
				GetMesh()->SetRelativeLocation(FreezeMeshBase);
				if (Look) Look->SetLightBoost(0.f);
				if (!MardunFightOn())
				{
					// (lg.MardunFight 0, as 1.0.48: shakes free and sinks, to rise again beside Arin)
					SubmergeLeft = 2.6f;
					SetActorHiddenInGame(true);
					GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					SetState(ELGFoeState::Recover, 2.6f);
					Cooldown = 10.f;
					return true;
				}
				Cooldown = MF::LinkEvery(MF::PhaseFor(GetHealthFraction()));
				// r2: the hook pays: a heartwood orb (and a rage orb) out of the breaking shackle, near enough to Arin to fly to him
				if (ULGProgressSubsystem* Prog = GetWorld()->GetSubsystem<ULGProgressSubsystem>(); Prog && A)
					Prog->SpawnOrbs(A->GetActorLocation() + (GetActorLocation() - A->GetActorLocation()).GetSafeNormal2D() * 150.f, MF::HeartwoodOnFreeze, 1, 0);
				// in his first phase he tears free where he stands; later he dives, and the ice cracks where he
				// will rise in front of Arin (LGMardunRuntime.cpp: his capsule stays on the ice, only the body sinks)
				if (MF::PhaseFor(GetHealthFraction()) >= 2) StartMardunDive();
				else
				{
					if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Spawn(TEXT("shockwave"), GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight()), FRotator::ZeroRotator, 0.8f, 1.2f);
					LGAudio::Event(this, TEXT("hook_bite"), GetActorLocation(), 0.8f, TEXT("Mardun tears free"));
					SetState(ELGFoeState::Recover, 0.9f);
					// (with a roar, for all of it, LGFoeBody.cpp; it was a swing at nobody, and then he stood)
					if (!ShowPose(LGCore::FoePose::EMoment::Roar, Timer / MindClock())) LGAnim::Play(this, TEXT("Foe_Heavy"), 1.1f);
				}
			}
			return true;
		}
		if (!MardunFightOn())
		{
			// (lg.MardunFight 0: the fight as 1.0.48, for the before / after: under the ice 2.6 s, up 4.5 m from Arin at the
			// height he went down from; the link every ~11 s for 3.6 s)
			if (SubmergeLeft > 0.f)
			{
				SubmergeLeft -= Dt;
				if (SubmergeLeft <= 0.f && A)
				{
					const FVector Side = FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f).Vector();
					FVector At = A->GetActorLocation() + Side * 450.f;
					At.Z = GetActorLocation().Z;
					SetActorLocation(At);
					SetActorHiddenInGame(false);
					GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
					if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Spawn(TEXT("shockwave"), At, FRotator::ZeroRotator, 1.f, 1.4f);
					KindAttack = TEXT("slam");
					WindupDuration = 0.9f;
					SetState(ELGFoeState::Windup, 0.9f);
					AttackTime = 0.f;
					bHit = false;
					LGAnim::Play(this, TEXT("Foe_Heavy"), 0.9f + 0.65f + 0.6f);
				}
				return SubmergeLeft > 0.f;
			}
			if (ExposedLeft > 0.f)
			{
				ExposedLeft -= Dt;
				SetTell(14.f + 8.f * FMath::Sin(GetWorld()->GetTimeSeconds() * 10.f), FLinearColor(0.15f, 0.45f, 1.f));
				if (ExposedLeft <= 0.f) Cooldown = 11.f;
			}
			else
			{
				SetTell(0.6f, FLinearColor(0.2f, 0.5f, 1.f));
				if (Cooldown <= 0.f && State == ELGFoeState::Chase)
				{
					ExposedLeft = 3.6f;
					if (ULGProgressSubsystem* P = FoeProg(this); P && Hooks < 2) P->Toast(TEXT("His shackle-link glows: Tether Pull · E"), ULGProgressSubsystem::FrostBlue, 2.6f);
				}
			}
		}
		// the link in his chest glows FirstLinkAt s into the fight, then LinkEvery(phase) s after it last closed
		else if (ExposedLeft > 0.f)
		{
			ExposedLeft -= Dt;
			SetTell(14.f + 8.f * FMath::Sin(GetWorld()->GetTimeSeconds() * 10.f), FLinearColor(0.15f, 0.45f, 1.f));
			if (ExposedLeft <= 0.f) Cooldown = MF::LinkEvery(MF::PhaseFor(GetHealthFraction()));
		}
		else
		{
			SetTell(0.6f, FLinearColor(0.2f, 0.5f, 1.f));
			if (Cooldown <= 0.f && (State == ELGFoeState::Chase || State == ELGFoeState::Recover))
			{
				ExposedLeft = MF::LinkOpenSeconds;
				// (r2: the same words as the hint and the button, not the move's name: cap-r2-avg-1 showed "Tether Pull" beside
				// a button reading HOOK)
				if (ULGProgressSubsystem* P = FoeProg(this); P && Hooks < 2) P->Toast(TEXT("The chain in his chest glows: hook it now · E"), ULGProgressSubsystem::FrostBlue, 2.6f);
			}
		}
		// his answer to a beating: the ring of ice shows where the burst will reach while it winds up
		if (KindAttack == TEXT("burst") && State == ELGFoeState::Windup)
			ShowBossRing(GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight()), MF::BurstReachM, 0.5f + 0.5f * FMath::Sin(GetWorld()->GetTimeSeconds() * 18.f));
	}
	// ranged openers: the Warden's lantern-fire and the Thornling's thorn line, from range, on the token
	// (the lantern-fire takes the ranged slot and never waits for melee; the thorn line keeps the melee token)
	const bool bSees = Kind != ELGFoeKind::Warden || HasSight(); // (rule 8)
	if (Kind == ELGFoeKind::Warden && bLanternLit && State == ELGFoeState::Chase && LobRing.Num() < 10 && Rule(LGCore::FoeBrain::Aim)) MakeLobMark(); // (one a frame, long before his first throw)
	const bool bWardenFire = Kind == ELGFoeKind::Warden && bLanternLit && Dist > 4.5f && Dist < 13.f && bSees;
	// (rule 1: a turn is asked for only by a foe that means to start)
	const bool bAsks = !Rule(LGCore::FoeBrain::Turns) || (State == ELGFoeState::Chase && Cooldown <= 0.f && A && (bWardenFire || (Kind == ELGFoeKind::Thornling && Dist > 3.5f && Dist < 10.f)));
	const bool bMayStart = Tokens && bAsks && (bWardenFire ? Tokens->MayStartRanged(this) : (Tokens->HoldsToken(this) && Tokens->CanStartAttack(this)));
	if (State == ELGFoeState::Chase && Cooldown <= 0.f && A && bMayStart)
	{
		if ((Kind == ELGFoeKind::Warden && bLanternLit && Dist > 4.5f && Dist < 13.f && bSees) || (Kind == ELGFoeKind::Thornling && Dist > 3.5f && Dist < 10.f))
		{
			KindAttack = Kind == ELGFoeKind::Warden ? TEXT("fire") : TEXT("thorns");
			WindupDuration = Kind == ELGFoeKind::Warden ? 0.85f : 0.95f;
			SetState(ELGFoeState::Windup, WindupDuration);
			AttackTime = 0.f;
			bHit = false;
			// (lg.FoeAggro 2: sooner again: 2 s and 2.6 s)
			Cooldown = Kind == ELGFoeKind::Warden ? (Unleashed() ? 2.f : 3.2f) : (Unleashed() ? 2.6f : 4.f);
			ThornFrom = GetActorLocation();
			ThornTo = A->GetActorLocation();
			PlaySwing(TEXT("Foe_Heavy"), MindClip(0.4f + 0.5f));
		}
	}
	// the tells while winding up
	if (State == ELGFoeState::Windup && !KindAttack.IsNone())
	{
		const float U = 1.f - FMath::Clamp(Timer / FMath::Max(0.1f, WindupDuration), 0.f, 1.f);
		// r2: the Drowned King's blows drawn on the ice where they land: red (get out of it, or jump it), amber (block it as
		// it lands: a parry). LGCore/LGMardunFight.h; the first of each tells the player what it means
		if (Kind == ELGFoeKind::Mardun && MardunFightOn() && (KindAttack == TEXT("slam") || KindAttack == TEXT("sweep") || KindAttack == TEXT("wave")))
		{
			using MF = LGCore::MardunFight;
			const FVector Feet = GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
			const float Glow = 0.35f + 0.65f * U;
			static const FLinearColor Red(1.f, 0.12f, 0.04f), Amber(1.f, 0.62f, 0.08f);
			if (KindAttack == TEXT("slam")) { ShowBossRing(Feet, MF::SlamReachM, Glow, Red, GetActorRotation().Yaw, MF::SlamArcDeg); MardunCue(2, TEXT("Red ring: get out of it, or jump the shockwave")); }
			else if (KindAttack == TEXT("sweep")) { ShowBossRing(Feet, MF::SweepReachM, Glow, Amber, GetActorRotation().Yaw, MF::SweepArcDeg); MardunCue(4, TEXT("Amber ring: block just as it lands to parry him")); }
			else { ShowBossLine(Feet, Feet + GetActorForwardVector() * MF::WaveReachM * 100.f, Glow, Red, MF::WaveHalfM); MardunCue(8, TEXT("His wave runs down the ice: step aside")); }
		}
		if (KindAttack == TEXT("grab") || KindAttack == TEXT("spray")) SetTell(10.f * U * U, FLinearColor(0.3f, 0.6f, 1.f));
		if (KindAttack == TEXT("fire")) SetLanternGlow(LanternCandelas * (2.5f + 14.f * U));
		if (KindAttack == TEXT("thorns") && A)
		{
			// glowing cracks run out along the ground toward where Arin stood
			const int32 Want = FMath::FloorToInt(U * 8.f);
			static TMap<TWeakObjectPtr<ALGEnemy>, int32> Shown;
			int32& Done = Shown.FindOrAdd(this);
			if (AttackTime < Dt * 1.5f) Done = 0;
			for (; Done < Want; ++Done)
				if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>())
					FX->Spawn(TEXT("hit"), FMath::Lerp(ThornFrom, ThornTo, (Done + 1) / 8.f) - FVector(0, 0, 80.f), FRotator::ZeroRotator, 0.2f, 0.4f);
		}
		if ((KindAttack == TEXT("slam") || KindAttack == TEXT("sweep") || KindAttack == TEXT("wave") || KindAttack == TEXT("gale")) && IsBoss()) SetTell(4.f + 16.f * U, Kind == ELGFoeKind::Mardun ? FLinearColor(0.2f, 0.5f, 1.f) : FLinearColor(1.f, 0.4f, 0.1f));
		if (KindAttack == TEXT("still"))
		{
			// a ring of slowed time closing round where Arin stood
			SetTell(6.f + 14.f * U, FLinearColor(1.f, 0.8f, 0.35f));
			static TMap<TWeakObjectPtr<ALGEnemy>, int32> Clock;
			int32& Done = Clock.FindOrAdd(this);
			if (AttackTime < Dt * 1.5f) Done = 0;
			const int32 Want = FMath::FloorToInt(U * 12.f);
			for (; Done < Want; ++Done)
				if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>())
					FX->Spawn(TEXT("hit"), ThornTo + FRotator(0.f, Done * 30.f, 0.f).Vector() * 300.f - FVector(0, 0, 80.f), FRotator::ZeroRotator, 0.2f, 0.5f);
		}
		if (KindAttack == TEXT("bolt"))
		{
			// a ring of crackling light where Arin stood, tightening, then the lightning
			SetTell(6.f + 18.f * U, FLinearColor(0.8f, 0.88f, 1.f));
			static TMap<TWeakObjectPtr<ALGEnemy>, int32> Rung;
			int32& Done = Rung.FindOrAdd(this);
			if (AttackTime < Dt * 1.5f) Done = 0;
			const int32 Want = FMath::FloorToInt(U * 6.f);
			for (; Done < Want; ++Done)
				if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>())
					FX->Spawn(TEXT("hit"), ThornTo + FRotator(0.f, Done * 60.f, 0.f).Vector() * 230.f - FVector(0, 0, 80.f), FRotator::ZeroRotator, 0.25f, 0.5f);
		}
	}
	return false;
}

bool ALGEnemy::StartKindAttack(float Dist)
{
	FName What = NAME_None;
	float Windup = 0.85f;
	switch (Kind)
	{
	case ELGFoeKind::Drowned: What = !NextKind.IsNone() ? NextKind : FName(FMath::FRand() < 0.65f ? TEXT("grab") : TEXT("spray")); Windup = What == TEXT("grab") ? 1.05f : 0.7f; break;
	case ELGFoeKind::Shieldbearer: What = bShield ? FName(TEXT("bash")) : FName(NAME_None); Windup = 0.75f; break;
	case ELGFoeKind::Mardun:
	{
		// (LGCore/LGMardunFight.h): the phase picks the opener and how many blows it strings; broken, none
		using MF = LGCore::MardunFight;
		if (!MardunFightOn()) { What = FName((Swings % 3 == 2) ? TEXT("wave") : (Swings % 2 ? TEXT("sweep") : TEXT("slam"))); Windup = What == TEXT("slam") ? 1.15f : 0.95f; break; }
		if (GetHealthFraction() <= MF::FinishAt + 0.001f && MardunFinishOn()) break;
		const int32 Ph = MF::PhaseFor(GetHealthFraction());
		// (r2: the wave his pursuit asked for, else the phase's opener; only a blow whose reach Arin is in, never a swing
		// at air: the slam's shorter reach gives way to the sweep, and out of both he does not start one)
		std::string Pick = MardunForce.IsNone() ? MF::Opener(Ph, MardunAttacks) : LG::RuleWord(MardunForce);
		MardunForce = NAME_None;
		if (!MF::InReach(Pick, Dist) && Pick == "slam" && MF::InReach("sweep", Dist)) Pick = "sweep";
		if (!MF::InReach(Pick, Dist)) break;
		What = FName(UTF8_TO_TCHAR(Pick.c_str()));
		if (Dist > MF::ReachFor(Pick) + 0.5f) ++MardunProbe.AirSwings; // (the probe's guard: none by the rule above)
		Windup = MF::Windup(What == TEXT("slam") ? MF::SlamWindup : What == TEXT("wave") ? MF::WaveWindup : MF::SweepWindup, Ph, MardunDiff());
		KindStringLeft = What == TEXT("wave") ? 0 : MF::StringFor(Ph, MardunAttacks) - 1;
		StringBlow = 1;
		++MardunAttacks;
		break;
	}
	case ELGFoeKind::Thornwarden: What = FName((Swings % 3 == 2) ? TEXT("thorns") : (Swings % 2 ? TEXT("sweep") : TEXT("slam"))); Windup = What == TEXT("thorns") ? 1.1f : 0.95f; break;
	default: break;
	}
	// (LGFoeMind.cpp): the blow it chose for this distance (rule 4), or the red one for a guard that never drops (rule 6)
	if (!NextKind.IsNone() && ((IsBoss() && Rule(LGCore::FoeBrain::Distance)) || NextKind == TEXT("smash")))
	{
		LGCore::FoeBrain::EBlow Mean;
		What = NextKind;
		MindBlow(false, Dist, Mean, Windup);
	}
	if (What.IsNone()) return false;
	// (lg.FoeAggro 2): a regular foe's punish winds up quicker; otherwise it sometimes holds its blow a beat
	if (Unleashed() && !IsBoss())
	{
		const LGCore::Difficulty::EMode M = ULGSaveSubsystem::Difficulty(this);
		const float Own = Windup;
		Windup = bPunishing ? Windup * LGCore::Difficulty::PunishWindup : FMath::FRand() < LGCore::Difficulty::DelayedSwingChance(M) ? Windup + LGCore::Difficulty::DelayedSwingExtra : Windup;
		if (Rule(LGCore::FoeBrain::Turns)) Windup = Own; // (the book sets its rhythm)
	}
	KindAttack = What;
	++Swings;
	WindupDuration = Windup;
	SetState(ELGFoeState::Windup, Windup);
	AttackTime = 0.f;
	bHit = false;
	bLunge = What == TEXT("grab") || What == TEXT("bash");
	if (const ALGCharacter* A = Arin()) { ThornFrom = GetActorLocation(); ThornTo = A->GetActorLocation(); }
	// a boss's slam, sweep and wave / thorns read differently: its own Foe_<Kind> clip when it has one
	// (AnimMapV06 "Foe_Sweep@Drowned"), else the sweep swings the body's strike clip and the others its heavy
	const float Len = Rule(LGCore::FoeBrain::Tells) ? MindClip(0.5f + 0.6f) : Windup + 0.5f + 0.6f;
	const FString Own = FString(TEXT("Foe_")) + What.ToString().Left(1).ToUpper() + What.ToString().Mid(1);
	if (What == TEXT("bash")) GatherSwing(TEXT("Foe_Heavy"), Len, LGCore::FoePose::BashSwingS); // (the shield comes up, and it is the shield that strikes)
	else if (!IsBoss() || LGAnim::Play(this, FName(*Own), Len) <= 0.f)
		PlaySwing((IsBoss() && What != TEXT("sweep")) || What == TEXT("smash") ? TEXT("Foe_Heavy") : TEXT("Foe_Strike"), Len);
	return true;
}

void ALGEnemy::ThrowFire()
{
	ALGCharacter* A = Arin();
	if (!A) return;
	const FVector From = LanternAt() + FVector(0, 0, 60.f);
	// aim where Arin will be in the flight time, lobbed: a 0.9 s arc
	const float T = 0.9f;
	FVector To = A->GetActorLocation() + A->GetVelocity() * 0.5f * T;
	const bool bAims = Rule(LGCore::FoeBrain::Aim);
	if (bAims)
	{
		// rule 8: at where a runner will be; every third one past him, on his way out
		const LGCore::FoeBrain::Vec2 L = LGCore::FoeBrain::LobAt({ static_cast<float>(A->GetActorLocation().X / 100.0), static_cast<float>(A->GetActorLocation().Y / 100.0) }, { static_cast<float>(A->GetVelocity().X / 100.0), static_cast<float>(A->GetVelocity().Y / 100.0) }, Lobs++);
		To = FVector(L.X * 100.f, L.Y * 100.f, A->GetActorLocation().Z);
	}
	FVector V = (To - From) / T;
	V.Z += 0.5f * 600.f * T;
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ALGFireOrb* Orb = GetWorld()->SpawnActor<ALGFireOrb>(From, FRotator::ZeroRotator, P)) { Orb->Launch(this, V); if (bAims) Orb->MarkLanding(To, T); }
	SetLanternGlow(LanternCandelas * 2.5f);
	LGAudio::Play(this, From, { TEXT("burst") }, 0.6f, 1.3f);
}

void ALGEnemy::ThornLine(const FVector& From, const FVector& To)
{
	ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>();
	for (int32 K = 1; K <= 7; ++K)
		if (FX) FX->Spawn(TEXT("crack"), FMath::Lerp(From, To, K / 7.f) - FVector(0, 0, 80.f), FRotator::ZeroRotator, 0.7f, 0.8f);
	LGAudio::Event(this, TEXT("thorn_erupt"), To, 1.f, LookKey());
	if (ALGCharacter* A = Arin())
		if (FMath::PointDistToSegment(A->GetActorLocation(), From, To) < 110.f && A->GetHeightAboveGround() < 0.8f)
		{
			// (the Thornwarden's thorns at LGCore::ThornFight::ThornsDamage; a roll through them takes nothing)
			if (Kind == ELGFoeKind::Thornwarden) { if (A->IsEvading() || bThornRolled) ++ThornProbe.Dodged; else ThornHitArin(A, LGCore::ThornFight::ThornsDamage, true); }
			else A->ReceiveEnemyHit(this, IsBoss() ? 22.f : 15.f, true);
		}
}

void ALGEnemy::TickKindStrike(float Dt, float Dist)
{
	ALGCharacter* A = Arin();
	if (!A) return;
	const FName What = KindAttack;
	const bool bFirst = AttackTime <= Dt * 1.01f;
	if (bFirst) Timer = What == TEXT("grab") ? 0.55f : What == TEXT("bash") ? 0.5f : IsBoss() ? 0.7f : 0.4f;
	const float Off = FoeFront(this, A);
	// the lunges cover the gap first
	if ((What == TEXT("grab") || What == TEXT("bash")) && AttackTime < 0.3f && Dist > 1.3f)
		AddActorWorldOffset((A->GetActorLocation() - GetActorLocation()).GetSafeNormal2D() * (What == TEXT("bash") ? 850.f : 700.f) * Dt, true);
	if (!bHit && AttackTime >= (What == TEXT("grab") || What == TEXT("bash") ? 0.24f : 0.08f))
	{
		bHit = true;
		const float Lift = A->GetHeightAboveGround();
		// (the five gods' own blows, LGCore/LGBossMoves.h; 1 for everybody else)
		const float Share = LGCore::BossMoves::BlowShare(TCHAR_TO_UTF8(*LookKey()), ULGSaveSubsystem::Difficulty(this));
		ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>();
		// (lg.FoeAggro 2: the brutes break a guard: the Drowned's grab and the Shieldbearer's bash cannot be blocked,
		// their heavy tell says so; dodge them)
		if (What == TEXT("grab") && Dist < 2.2f && Off < 60.f && Lift < 1.f && !LedgeHolds()) { A->ReceiveEnemyHit(this, 16.f, Unleashed()); A->ApplySlow(1.4f); }
		else if (What == TEXT("spray"))
		{
			LGAudio::Event(this, TEXT("frost_spray"), GetActorLocation() + GetActorForwardVector() * 150.f, 1.f, LookKey());
			if (FX) FX->Spawn(TEXT("hit"), GetActorLocation() + GetActorForwardVector() * 150.f, GetActorRotation(), 0.3f, 1.2f);
			if (Dist < 3.2f && Off < 50.f && !LedgeHolds()) { A->ReceiveEnemyHit(this, 9.f, false); A->ApplySlow(0.9f); }
		}
		else if (What == TEXT("fire")) ThrowFire();
		else if (What == TEXT("smash")) { if (Dist < LGCore::FoeBrain::SmashReachM && Off < 60.f && Lift < 1.f && !LedgeHolds()) A->ReceiveEnemyHit(this, LGCore::FoeBrain::SmashDamage, true); } // (rule 6)
		else if (What == TEXT("bash") && Dist < 1.9f && Off < 60.f && Lift < 1.f && !LedgeHolds()) A->ReceiveEnemyHit(this, 16.f, Unleashed());
		else if (What == TEXT("thorns")) ThornLine(ThornFrom, ThornTo);
		else if (Kind == ELGFoeKind::Mardun && MardunFightOn() && (What == TEXT("slam") || What == TEXT("sweep") || What == TEXT("wave")))
		{
			// r2 (LGCore/LGMardunFight.h): his blows land on their side of him, in their reach, for his own damage; each is
			// counted: on Arin, rolled through, or nowhere near him
			using MF = LGCore::MardunFight;
			ShowBossRing(FVector::ZeroVector, 0.f, 0.f);
			// (it is in the ice from this moment on, and he is bent over it: the line comes with the picture. Not while his
			// string goes on: then he has it out at once)
			if (Rule(LGCore::FoeBrain::Openings) && What == TEXT("slam") && KindStringLeft <= 0 && GetHealthFraction() > MF::FinishAt + 0.001f) MardunCue(1, TEXT("His anchor is stuck in the ice: hit him now"));
			const std::string W = LG::RuleWord(What);
			// (each blow by its name, as the rule is asked: a hit makes Arin untouchable for a moment, so before it is dealt)
			UE_LOG(LogLastGod, Log, TEXT("MardunFight: blow %s, Arin %.1f m off, %.0f degrees, %.1f m up: %s"), *What.ToString(), Dist, Off, Lift, !MF::Lands(W, Dist, Off, Lift) ? TEXT("nowhere near") : A->IsEvading() ? TEXT("rolled") : TEXT("lands"));
			if (What == TEXT("slam") && FX)
			{
				FX->Spawn(TEXT("shockwave"), GetActorLocation() + GetActorForwardVector() * 200.f, GetActorRotation(), 1.f, 1.3f);
				if (Look) FX->Spawn(TEXT("mardunSlam"), GetActorLocation() + GetActorForwardVector() * 100.f * GetActorScale3D().X, GetActorRotation(), 1.f, 1.f);
			}
			if (What == TEXT("wave") && FX) for (int32 K = 1; K <= 5; ++K) FX->Spawn(Look ? FName(TEXT("mardunWave")) : FName(TEXT("crack")), GetActorLocation() + GetActorForwardVector() * 160.f * K, GetActorRotation(), 0.6f, 1.f);
			if (!MF::Lands(W, Dist, Off, Lift)) ++MardunProbe.Whiffs;
			else if (A->IsEvading()) ++MardunProbe.Dodged;
			else MardunHitArin(A, What == TEXT("slam") ? MF::SlamDamage : What == TEXT("sweep") ? MF::SweepDamage : MF::WaveDamage, !MF::Parryable(W));
		}
		else if (What == TEXT("slam"))
		{
			if (FX) FX->Spawn(TEXT("shockwave"), GetActorLocation() + GetActorForwardVector() * 200.f, GetActorRotation(), 1.f, 1.3f);
			// the bosses' own slams, at their scale (an ice eruption and a burst of cold; briars and fire)
			if (FX && Look) FX->Spawn(Kind == ELGFoeKind::Mardun ? TEXT("mardunSlam") : TEXT("thornSlam"), GetActorLocation() + GetActorForwardVector() * 100.f * GetActorScale3D().X, GetActorRotation(), 1.f, 1.f);
			if (Dist < 4.6f && Lift < 0.5f)
			{
				// (the Thornwarden's slam at LGCore::ThornFight::SlamDamage, and a roll through it takes nothing, the
				// whole roll as Mardun's blows count it)
				if (Kind == ELGFoeKind::Thornwarden) { if (A->IsEvading() || bThornRolled) ++ThornProbe.Dodged; else ThornHitArin(A, LGCore::ThornFight::SlamDamage, true); }
				else A->ReceiveEnemyHit(this, 22.f * Share, true);
			}
		}
		else if (What == TEXT("sweep") && Dist < 5.2f && Off < 70.f && Lift < 1.2f)
		{
			if (Kind == ELGFoeKind::Thornwarden) { if (A->IsEvading() || bThornRolled) ++ThornProbe.Dodged; else ThornHitArin(A, LGCore::ThornFight::SweepDamage, false); }
			else A->ReceiveEnemyHit(this, 20.f * Share, false);
		}
		else if (What == TEXT("still"))
		{
			if (FX) FX->Spawn(TEXT("shockwave"), ThornTo, FRotator::ZeroRotator, 1.f, 1.1f);
			LGAudio::Event(this, TEXT("frost_spray"), ThornTo, 1.f, LookKey());
			if (FVector::Dist2D(A->GetActorLocation(), ThornTo) < 320.f) { A->ReceiveEnemyHit(this, 12.f * Share, false); A->ApplySlow(2.4f); }
		}
		else if (What == TEXT("bolt"))
		{
			// the lightning falls where the ring was
			if (FX) { FX->Spawn(TEXT("shockwave"), ThornTo, FRotator::ZeroRotator, 0.9f, 1.f); FX->Spawn(TEXT("crack"), ThornTo - FVector(0, 0, 80.f), FRotator::ZeroRotator, 0.9f, 1.f); }
			LGAudio::Event(this, TEXT("thorn_erupt"), ThornTo, 1.f, LookKey());
			if (FVector::Dist2D(A->GetActorLocation(), ThornTo) < 260.f && Lift < 1.5f) A->ReceiveEnemyHit(this, 24.f * Share, true);
		}
		else if (What == TEXT("gale"))
		{
			if (FX) for (int32 K = 1; K <= 5; ++K) FX->Spawn(TEXT("crack"), GetActorLocation() + GetActorForwardVector() * 170.f * K, GetActorRotation(), 0.6f, 1.f);
			if (Dist < 10.f && Off < (Rule(LGCore::FoeBrain::Distance) ? LGCore::FoeBrain::LaneHalfDeg : 35.f) && Lift < 1.f) A->ReceiveEnemyHit(this, 14.f * Share, true);
		}
		else if (What == TEXT("burst"))
		{
			// Mardun's answer to a beating, the ice bursting off him in a ring (LGCore/LGMardunFight.h)
			ShowBossRing(FVector::ZeroVector, 0.f, 0.f);
			const FVector Feet = GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
			if (FX) { FX->Spawn(TEXT("shockwave"), Feet, GetActorRotation(), 1.f, 1.6f); FX->Spawn(TEXT("mardunMist"), Feet, FRotator::ZeroRotator, 1.f, 1.f); }
			LGAudio::Event(this, TEXT("slam"), Feet, 1.f, TEXT("Mardun burst"));
			if (LGCore::MardunFight::BurstHits(Dist, Lift, A->IsEvading())) { MardunHitArin(A, LGCore::MardunFight::BurstDamage, true); Shove(-(A->GetActorLocation() - GetActorLocation()), 0.f); }
		}
		else if (What == TEXT("wave"))
		{
			if (FX) for (int32 K = 1; K <= 5; ++K) FX->Spawn(Look ? FName(TEXT("mardunWave")) : FName(TEXT("crack")), GetActorLocation() + GetActorForwardVector() * 160.f * K, GetActorRotation(), 0.6f, 1.f);
			if (Dist < 9.f && Off < (Rule(LGCore::FoeBrain::Distance) ? LGCore::FoeBrain::LaneHalfDeg : 35.f) && Lift < 0.6f) A->ReceiveEnemyHit(this, 15.f * Share, true);
		}
		MindFriends(LastBlow); // rule 9 (LGFoeMind.cpp)
		if (State != ELGFoeState::Strike) return; // (grounded by her own lightning, or struck down by a parry)
	}
	if (Timer <= 0.f)
	{
		// Mardun strings his blows: the next follows at once on a short wind-up (LGCore/LGMardunFight.h)
		// (and the hammer carriers: a later boss's sweep strings into the overhead, LGCore/LGFoeStrings.h)
		const bool bMardunString = Kind == ELGFoeKind::Mardun && GetHealthFraction() > LGCore::MardunFight::FinishAt + 0.001f;
		// (r2: his next blow only with Arin still in its reach: rolled out of it, the string ends and the distance is his
		// pursuit's, never a blow at air)
		const bool bMardunReach = !bMardunString || !MardunFightOn() || LGCore::MardunFight::InReach(LGCore::MardunFight::FollowUp(LG::RuleWord(KindAttack)), Dist);
		if (bMardunString && KindStringLeft > 0 && bMardunReach && (KindAttack == TEXT("slam") || KindAttack == TEXT("sweep"))
			&& (bMardunString || MindString(Dist, LGCore::FoeStrings::StringWindup, KindAttack == TEXT("sweep")))) // (rule 1: her next blow has a place in the book, or the string ends; after the sweep comes the red slam)
		{
			--KindStringLeft;
			++MardunProbe.Strings;
			const std::string Was = LG::RuleWord(KindAttack);
			const FName Next(UTF8_TO_TCHAR(bMardunString ? LGCore::MardunFight::FollowUp(Was) : LGCore::FoeStrings::Next(Was.c_str())));
			UE_LOG(LogLastGod, Log, TEXT("FoeString: %s blow %d (%d more) %s at %.2f s"), *GetName(), ++StringBlow, KindStringLeft, *Next.ToString(), GetWorld()->GetTimeSeconds());
			KindAttack = Next;
			WindupDuration = bMardunString ? (MardunFightOn() ? LGCore::MardunFight::Windup(LGCore::MardunFight::StringWindup, LGCore::MardunFight::PhaseFor(GetHealthFraction()), MardunDiff()) : LGCore::MardunFight::StringWindup) : LGCore::FoeStrings::StringWindup;
			SetState(ELGFoeState::Windup, WindupDuration);
			AttackTime = 0.f;
			bHit = false;
			ThornFrom = GetActorLocation();
			ThornTo = A->GetActorLocation();
			PlaySwing(Next == TEXT("sweep") ? TEXT("Foe_Strike") : TEXT("Foe_Heavy"), MindClip(0.5f + 0.6f));
			return;
		}
		const bool bRangedStrike = KindAttack == FName(TEXT("fire"));
		// r2: the Drowned King's slam buries his anchor in the ice: he stands stuck, open (LGCore::MardunFight::OpenAfterSlam)
		const bool bMardunR2 = Kind == ELGFoeKind::Mardun && MardunFightOn();
		const bool bMardunStuck = bMardunR2 && KindAttack == TEXT("slam") && GetHealthFraction() > LGCore::MardunFight::FinishAt + 0.001f;
		KindAttack = NAME_None;
		bLunge = false;
		const int32 MardunPh = LGCore::MardunFight::PhaseFor(GetHealthFraction());
		RecoverDuration = KindRest(); // (LGFoeBody.cpp: his body asks for it beforehand)
		bPunished = false;
		// (the lantern-fire spaces only the ranged slot)
		if (ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>()) Tokens->OnStrikeFinished(IsBoss(), bRangedStrike);
		SetState(ELGFoeState::Recover, RecoverDuration);
		AttackTime = 0.f;
		SetTell(Kind == ELGFoeKind::Thornling || Kind == ELGFoeKind::Thornwarden ? 1.5f : 0.f, TellColor);
		if (bLanternLit) SetLanternGlow(LanternCandelas * 2.5f);
		if (bMardunStuck)
		{
			MardunOpenLeft = LGCore::MardunFight::OpenAfterSlam(MardunPh);
			SetState(ELGFoeState::Stagger, MardunOpenLeft);
			ShowPose(LGCore::FoePose::EMoment::Stuck); // (and he heaves at it, LGFoeBody.cpp)
			++MardunProbe.Openings;
			if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Spawn(TEXT("crack"), GetActorLocation() + GetActorForwardVector() * 220.f - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight()), GetActorRotation(), 0.8f, 1.2f);
			MardunCue(1, TEXT("His anchor is stuck in the ice: hit him now"));
		}
		else ShowRest(); // (LGFoeBody.cpp)
	}
}

// a boss at half health: he stops and roars, and what his own file says about his second phase begins
void ALGEnemy::OnPhaseTwo()
{
	// (LGFoeBody.cpp): and his body says so: he stops and roars, now or as soon as he is free (Tick). Mardun has his rage
	bRoarOwed = !(Kind == ELGFoeKind::Mardun && MardunFightOn()) && Rule(LGCore::FoeBrain::Openings) && HasClips(LGCore::FoePose::PlanOf(PoseBody(), LGCore::FoePose::EMoment::Roar, true));
	if (ALGCharacter* A = Arin())
		if (ULGCameraRig* Rig = A->GetCameraRig()) { Rig->AddTrauma(0.3f); Rig->FovKick(-4.f); }
	UE_LOG(LogLastGod, Log, TEXT("%s: phase two"), *GetName());
}

// never over a warning or a blow of his own, a stagger, a hook or an open weak point: he owes it until then (false). It has its
// own length, whatever a rest would be, and never takes from the rest it falls into; no blow cuts it (a full Break gauge does)
bool ALGEnemy::RoarNow()
{
	const bool bRest = State == ELGFoeState::Recover;
	if (!(bRest || State == ELGFoeState::Chase || State == ELGFoeState::Idle) || InBossMove() || FrozenLeft > 0.f || ExposedLeft > 0.f || !CanPose(LGCore::FoePose::EMoment::Roar)) return false;
	const float C = MindClock(), Was = bRest ? Timer : 0.f;
	SetState(ELGFoeState::Recover, LGCore::FoePose::RoarS * C);
	Timer = FMath::Max(LGCore::FoePose::RoarS * C, Was);
	PoiseTimer = FMath::Max(PoiseTimer, Timer + 0.1f);
	AttackTime = 0.f;
	return ShowPose(LGCore::FoePose::EMoment::Roar, Timer / C);
}

// (LGCore/LGThornFight.h): a Thornwarden blow on Arin, counted when it lands
void ALGEnemy::ThornHitArin(ALGCharacter* A, float Damage, bool bUnblockable)
{
	if (!A || !A->GetHealth()) return;
	const float HpWas = A->GetHealth()->GetHealth();
	const bool bEvading = A->IsEvading();
	A->ReceiveEnemyHit(this, Damage, bUnblockable);
	if (A->GetHealth()->GetHealth() < HpWas)
	{
		++ThornProbe.ArinHits;
		ThornProbe.ArinDamage += HpWas - A->GetHealth()->GetHealth();
		UE_LOG(LogLastGod, Log, TEXT("ThornFight: Arin hit by its %s for %.0f at %.1f m (rolling %d), health %.0f"), *KindAttack.ToString(), HpWas - A->GetHealth()->GetHealth(),
			FVector::Dist2D(A->GetActorLocation(), GetActorLocation()) / 100.f, bEvading ? 1 : 0, A->GetHealth()->GetHealth());
	}
}

void ALGEnemy::LogThornSummary(const TCHAR* Why)
{
	if (Kind != ELGFoeKind::Thornwarden || !bBossProfileSet) return;
	const std::string S = LGCore::ThornFight::Summary(ThornProbe, GetHealthFraction());
	UE_LOG(LogLastGod, Log, TEXT("%s (%s)"), UTF8_TO_TCHAR(S.c_str()), Why);
}
