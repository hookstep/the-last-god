// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGSandboxBody.h"

#include "Animation/AnimInstance.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Character.h"
#include "LGCharacter.h"
#include "LGComboComponent.h"
#include "LGEnemy.h"
#include "Materials/MaterialInstanceDynamic.h"

ULGSandboxBody::ULGSandboxBody()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

UStaticMeshComponent* ULGSandboxBody::Part(const TCHAR* Shape, const FVector& AtCm, const FVector& SizeCm, const FLinearColor& Colour, UMaterialInstanceDynamic** Out)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(GetOwner());
	C->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Shape, Shape)));
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetupAttachment(Feet);
	C->SetRelativeLocation(AtCm);
	C->SetRelativeScale3D(SizeCm / 100.f); // the basic shapes are 100 cm wide
	C->SetCastShadow(AtCm.Z < 200.f);      // (not the lamp's, it would lie on his head)
	C->RegisterComponent();
	if (UMaterialInstanceDynamic* M = C->CreateDynamicMaterialInstance(0, LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"))))
	{
		M->SetVectorParameterValue(TEXT("Color"), Colour);
		if (Out) *Out = M;
	}
	return C;
}

ULGSandboxBody* ULGSandboxBody::Dress(ACharacter* Who, const FLinearColor& Cloth, bool bBlade)
{
	if (!Who || !Who->GetMesh()) return nullptr;
	ULGSandboxBody* B = NewObject<ULGSandboxBody>(Who, TEXT("SandboxBody"));
	B->ClothColour = Cloth;
	USkeletalMeshComponent* Mesh = Who->GetMesh();
	const float Half = Who->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();

	// a point at the feet that looks where the character looks. It hangs on the mesh component, which the game turns by -90
	// degrees and tips over when somebody falls
	B->Feet = NewObject<USceneComponent>(Who);
	B->Feet->SetupAttachment(Mesh);
	B->Feet->SetRelativeRotation(FRotator(0.f, 90.f, 0.f));
	B->Feet->RegisterComponent();

	// what the game hangs on a hand or an arm (a shield) has no bone to hang on: it is held up in front instead. The game's
	// own placeholder blade is not needed, the arm below has one
	if (!Mesh->GetSkeletalMeshAsset())
		for (USceneComponent* Held : TArray<USceneComponent*>(Mesh->GetAttachChildren()))
			if (UStaticMeshComponent* C = Cast<UStaticMeshComponent>(Held); C && !C->GetAttachSocketName().IsNone())
			{
				if (C->GetFName() == TEXT("Weapon")) C->SetVisibility(false);
				else C->AddRelativeLocation(FVector(0.f, 38.f, 105.f));
			}

	UMaterialInstanceDynamic* M = nullptr;
	const bool bRealModel = Mesh->GetSkeletalMeshAsset() != nullptr;
	if (!bRealModel)
	{
		Mesh->SetRelativeLocation(FVector(0.f, 0.f, -Half));
		B->Part(TEXT("Cube"), FVector(0.f, 0.f, 112.f), FVector(28.f, 46.f, 62.f), Cloth, &M);        // trunk
		B->Paint = M;
		const FLinearColor Dark = Cloth * 0.45f;
		B->Part(TEXT("Cube"), FVector(0.f, -13.f, 41.f), FVector(17.f, 17.f, 82.f), Dark);            // legs
		B->Part(TEXT("Cube"), FVector(0.f, 13.f, 41.f), FVector(17.f, 17.f, 82.f), Dark);
		B->Part(TEXT("Sphere"), FVector(0.f, 0.f, 162.f), FVector(27.f, 27.f, 31.f), FLinearColor(0.55f, 0.4f, 0.3f));
		B->Part(TEXT("Cone"), FVector(17.f, 0.f, 162.f), FVector(9.f, 9.f, 9.f), FLinearColor(0.9f, 0.9f, 0.9f))->SetRelativeRotation(FRotator(-90.f, 0.f, 0.f)); // a nose: where he looks
		B->Part(TEXT("Cube"), FVector(0.f, -30.f, 112.f), FVector(13.f, 13.f, 60.f), Dark);           // left arm

		// the right arm turns at the shoulder: up in a wind-up, down in a strike
		B->Shoulder = NewObject<USceneComponent>(Who);
		B->Shoulder->SetupAttachment(B->Feet);
		B->Shoulder->SetRelativeLocation(FVector(0.f, 30.f, 138.f));
		B->Shoulder->RegisterComponent();
		const auto OnArm = [&B](UStaticMeshComponent* C, const FVector& At) { C->AttachToComponent(B->Shoulder, FAttachmentTransformRules::KeepRelativeTransform); C->SetRelativeLocation(At); };
		OnArm(B->Part(TEXT("Cube"), FVector::ZeroVector, FVector(13.f, 13.f, 60.f), Dark), FVector(0.f, 0.f, -28.f));
		if (bBlade) OnArm(B->Part(TEXT("Cube"), FVector::ZeroVector, FVector(90.f, 3.f, 9.f), FLinearColor(0.7f, 0.72f, 0.78f)), FVector(48.f, 0.f, -56.f));
		else // the hero's hammer: a haft and a head, shown while he holds it
		{
			OnArm(B->Haft = B->Part(TEXT("Cube"), FVector::ZeroVector, FVector(95.f, 5.f, 5.f), FLinearColor(0.2f, 0.12f, 0.06f)), FVector(42.f, 0.f, -56.f));
			OnArm(B->Head = B->Part(TEXT("Cube"), FVector::ZeroVector, FVector(24.f, 22.f, 38.f), FLinearColor(0.3f, 0.33f, 0.38f)), FVector(88.f, 0.f, -56.f));
		}
	}
	else if (!Mesh->GetAnimClass())
	{
		// your own mannequin walks and jumps with the engine's animations; the blows have none here, the lamp shows them
		if (UClass* Walk = LoadClass<UAnimInstance>(nullptr, TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed.ABP_Unarmed_C"), nullptr, LOAD_NoWarn | LOAD_Quiet)) Mesh->SetAnimInstanceClass(Walk);
	}
	M = nullptr;
	B->Lamp = B->Part(TEXT("Sphere"), FVector(0.f, 0.f, 205.f), FVector(15.f), Cloth, &M);
	B->LampPaint = M;
	B->RegisterComponent();
	return B;
}

FLinearColor ULGSandboxBody::StateColour(const ALGEnemy* Foe)
{
	if (!Foe) return FLinearColor::Gray;
	switch (Foe->GetFoeState())
	{
	case ELGFoeState::Windup: return FLinearColor(1.f, 0.55f, 0.02f);                                     // amber: the blow is coming
	case ELGFoeState::Strike: return FLinearColor(1.f, 0.03f, 0.02f);                                     // red: it lands now
	case ELGFoeState::Recover: return FLinearColor(0.05f, 0.8f, 0.2f);                                    // green: your opening
	case ELGFoeState::Stagger: case ELGFoeState::Held: return FLinearColor(0.1f, 0.6f, 0.9f);             // blue: hit
	case ELGFoeState::Air: case ELGFoeState::Down: case ELGFoeState::Getup: return FLinearColor(0.5f, 0.15f, 0.9f); // violet: off his feet
	case ELGFoeState::Dead: case ELGFoeState::Finished: return FLinearColor(0.03f, 0.03f, 0.03f);
	default: return FLinearColor(0.35f, 0.35f, 0.35f);                                                    // grey: he walks or waits
	}
}

void ULGSandboxBody::TickComponent(float Dt, ELevelTick Type, FActorComponentTickFunction* Fn)
{
	Super::TickComponent(Dt, Type, Fn);
	FLinearColor Want = ClothColour;
	float Arm = 0.f; // degrees: 0 hangs down, 90 points ahead
	float Quick = 14.f;
	if (const ALGEnemy* Foe = Cast<ALGEnemy>(GetOwner()))
	{
		Want = StateColour(Foe);
		switch (Foe->GetFoeState())
		{
		case ELGFoeState::Windup: Arm = 165.f; Quick = 7.f; break;
		case ELGFoeState::Strike: Arm = 55.f; Quick = 30.f; break;
		case ELGFoeState::Recover: Arm = 20.f; Quick = 5.f; break;
		default: Arm = 25.f; break;
		}
	}
	else if (const ALGCharacter* Hero = Cast<ALGCharacter>(GetOwner()))
	{
		const ULGComboComponent* Combo = Hero->GetCombo();
		if (Hero->IsDodging()) Want = FLinearColor(0.8f, 0.8f, 0.8f);
		else if (Hero->IsGuarding()) { Want = FLinearColor(0.1f, 0.25f, 0.8f); Arm = 100.f; }
		else if (Combo && Combo->IsAttacking()) Arm = 95.f;
		if (Hero->IsHammerOut()) { if (HammerBlows != Hero->GetHammerBlows()) { HammerBlows = Hero->GetHammerBlows(); ArmPitch = 170.f; } Arm = 40.f; Quick = 9.f; }
		if (Haft && Haft->IsVisible() != Hero->IsHammerOut()) { Haft->SetVisibility(Hero->IsHammerOut()); Head->SetVisibility(Hero->IsHammerOut()); }
	}
	if (Shoulder)
	{
		ArmPitch = FMath::FInterpTo(ArmPitch, Arm, Dt, Quick);
		Shoulder->SetRelativeRotation(FRotator(ArmPitch, 0.f, 0.f));
	}
	if (!Want.Equals(Shown))
	{
		Shown = Want;
		if (LampPaint) LampPaint->SetVectorParameterValue(TEXT("Color"), Want);
		if (Paint) Paint->SetVectorParameterValue(TEXT("Color"), Want);
	}
}
