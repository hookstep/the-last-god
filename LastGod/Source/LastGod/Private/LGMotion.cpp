// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGMotion.h"
#include "LastGod.h"
#include "LGAnimInstance.h"
#include "LGCore/LGStride.h"

#include "Animation/AnimMontage.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "PoseSearch/MotionMatchingAnimNodeLibrary.h"
#include "PoseSearch/PoseSearchDatabase.h"
#include "PoseSearch/PoseSearchLibrary.h"

namespace
{
	const TCHAR* DbRoot = TEXT("/Game/Characters/UEFN_Mannequin/Animations/MotionMatchingData/Databases/Dense/");

	void LoadSet(TArray<TObjectPtr<UPoseSearchDatabase>>& Out, std::initializer_list<const TCHAR*> Names)
	{
		for (const TCHAR* N : Names)
			if (UPoseSearchDatabase* Db = LoadObject<UPoseSearchDatabase>(nullptr, *FString::Printf(TEXT("%sPSD_Dense_%s.PSD_Dense_%s"), DbRoot, N, N), nullptr, LOAD_NoWarn | LOAD_Quiet))
				Out.Add(Db);
	}
}

void ULGDriverAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	// the sample's clips carry root motion: extract it and throw it away, so the root stays under the capsule
	RootMotionMode = ERootMotionMode::IgnoreRootMotion;
	if (IdleSet.Num()) return;
	// the sample's chooser (CHT_PoseSearchDatabases_Dense), reduced to what the Ashen Pass needs: standing idles, turns
	// in place and the stops while there is no input; starts, loops and pivots of the gait while moving
	LoadSet(IdleSet, { TEXT("Stand_Idles"), TEXT("Stand_TurnInPlace"), TEXT("Stand_Walk_Stops"), TEXT("Stand_Run_Stops") });
	LoadSet(CalmSet, { TEXT("Stand_Idles") });
	LoadSet(StopSet, { TEXT("Stand_Idles"), TEXT("Stand_Walk_Stops"), TEXT("Stand_Run_Stops") });
	LoadSet(WalkSet, { TEXT("Stand_Walk_Loops"), TEXT("Stand_Walk_Starts"), TEXT("Stand_Walk_Pivots") });
	// (Arin jogs at 5.9 m/s, faster than the sample's run loops: the sprint loops are in reach too)
	LoadSet(RunSet, { TEXT("Stand_Run_Loops"), TEXT("Stand_Run_Starts"), TEXT("Stand_Run_Pivots"), TEXT("Stand_Sprint_Loops") });
	LoadSet(SprintSet, { TEXT("Stand_Sprint_Loops"), TEXT("Stand_Sprint_Starts"), TEXT("Stand_Sprint_Pivots"), TEXT("Stand_Run_Loops") });
	// (the foes' only, but every driver asks for it: Arin's is made behind the loading screen, and the first foe's then finds
	// it in memory instead of loading ten clips in the middle of a fight)
	LoadSet(ProwlSet, { TEXT("Crouch_Walk_Loops") });
	LoadSet(ProwlIdleSet, { TEXT("Crouch_Idles") });
	UE_LOG(LogLastGod, Log, TEXT("Motion matching: %d idle, %d walk, %d run, %d sprint, %d crouched databases"), IdleSet.Num(), WalkSet.Num(), RunSet.Num(), SprintSet.Num(), ProwlSet.Num() + ProwlIdleSet.Num());
}

void ULGDriverAnimInstance::AddReferencedObjects(UObject* InThis, FReferenceCollector& Collector)
{
	ULGDriverAnimInstance* This = CastChecked<ULGDriverAnimInstance>(InThis);
	Collector.AddReferencedObjects(This->ProwlSet, This);
	Collector.AddReferencedObjects(This->ProwlIdleSet, This);
	Collector.AddReferencedObjects(This->StopSet, This);
	Super::AddReferencedObjects(InThis, Collector);
}

void ULGDriverAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	const ACharacter* C = Cast<ACharacter>(TryGetPawnOwner());
	const UCharacterMovementComponent* Move = C ? C->GetCharacterMovement() : nullptr;
	if (!Move) return;
	// moving while there is input (acceleration) or real speed; a short grace keeps a stop from flickering to a start
	const bool bInput = Move->GetCurrentAcceleration().SizeSquared2D() > 1.f;
	const float Speed = Move->Velocity.Size2D();
	StillTime = (bInput || Speed > 60.f) ? 0.f : StillTime + DeltaSeconds;
	// how fast the body turns (deg/s, smoothed): a body standing still and not turning only idles
	const float Yaw = static_cast<float>(C->GetActorRotation().Yaw);
	if (bYawSeen && DeltaSeconds > 0.f) YawRate = FMath::Lerp(YawRate, FMath::Abs(FMath::FindDeltaAngleDegrees(LastYaw, Yaw)) / DeltaSeconds, FMath::Min(1.f, DeltaSeconds * 8.f));
	LastYaw = Yaw;
	bYawSeen = true;
	const LGCore::Stride::EStand Stand = LGCore::Stride::Stand(StillTime, YawRate);
	bCalm = CalmSet.Num() > 0 && Stand == LGCore::Stride::EStand::Calm;
	bTurns = StopSet.Num() == 0 || Stand == LGCore::Stride::EStand::Turn;
	if (!bInput && Speed < 150.f) { Gait = 0; return; }
	const float Max = Move->MaxWalkSpeed;
	Gait = Max < 280.f ? 1 : Max < 660.f ? 2 : 3;
}

void ULGDriverAnimInstance::NativePostEvaluateAnimation()
{
	Super::NativePostEvaluateAnimation();
	static IConsoleVariable* Debug = IConsoleManager::Get().RegisterConsoleVariable(TEXT("lg.MotionMatchingDebug"), 0, TEXT("1: log what each driver's motion matching picked, twice a second"));
	static const bool bParam = FParse::Param(LGLaunch::Line(), TEXT("devMMDebug"));
	if (!bParam && (!Debug || Debug->GetInt() == 0)) return;
	if ((LogTimer += GetDeltaSeconds()) < 0.5f) return;
	LogTimer = 0.f;
	const APawn* P = TryGetPawnOwner();
	UE_LOG(LogLastGod, Log, TEXT("MM %s: gait %d%s yaw rate %.0f speed %.0f picked %s cost %.2f"), P ? *P->GetName() : TEXT("?"), Gait, bCalm ? TEXT(" calm") : TEXT(""), YawRate, P ? P->GetVelocity().Size2D() : 0.0, *Picked, PickedCost);
}

void ULGDriverAnimInstance::UpdateMotionMatching(const FAnimUpdateContext& Context, const FAnimNodeReference& Node)
{
	EAnimNodeReferenceConversionResult Result;
	const FMotionMatchingAnimNodeReference MM = UMotionMatchingAnimNodeLibrary::ConvertToMotionMatchingNode(Node, Result);
	if (Result != EAnimNodeReferenceConversionResult::Succeeded) return;
	const TArray<TObjectPtr<UPoseSearchDatabase>>& Set = bProwl && Gait == 0 && ProwlIdleSet.Num() ? ProwlIdleSet : bProwl && Gait > 0 && Gait < 3 && ProwlSet.Num() ? ProwlSet
		: Gait == 0 ? (bCalm ? CalmSet : bTurns ? IdleSet : StopSet) : Gait == 1 ? WalkSet : Gait == 2 ? RunSet : SprintSet;
	if (Set.Num() == 0) return;
	TArray<UPoseSearchDatabase*> Dbs;
	for (const TObjectPtr<UPoseSearchDatabase>& D : Set) Dbs.Add(D.Get());
	UMotionMatchingAnimNodeLibrary::SetDatabasesToSearch(MM, Dbs, EPoseSearchInterruptMode::InterruptOnDatabaseChange);
	FPoseSearchBlueprintResult R;
	bool bValid = false;
	UMotionMatchingAnimNodeLibrary::GetMotionMatchingSearchResult(MM, R, bValid);
	if (bValid && R.SelectedAnim)
	{
		Picked = FString::Printf(TEXT("%s @%.2f%s"), *R.SelectedAnim->GetName(), R.SelectedTime, R.bIsContinuingPoseSearch ? TEXT(" (continuing)") : TEXT(""));
		PickedCost = R.SearchCost;
	}
}

USkeletalMeshComponent* LGMotion::CreateDriver(ACharacter* Owner)
{
	USkeletalMeshComponent* Body = Owner->GetMesh();
	USkeletalMeshComponent* Driver = Owner->CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("BodyDriver"));
	Driver->SetupAttachment(Owner->GetCapsuleComponent());
	Driver->SetRelativeLocationAndRotation(Body->GetRelativeLocation(), Body->GetRelativeRotation());
	Driver->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Driver->SetGenerateOverlapEvents(false);
	Driver->SetCastShadow(false);
	Driver->SetHiddenInGame(true);
	Driver->bAffectDistanceFieldLighting = false;
	// hidden, but its pose is the body's source every frame
	Driver->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Driver->PrimaryComponentTick.TickGroup = TG_PrePhysics;
	Body->SetupAttachment(Driver);
	Body->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
	return Driver;
}

namespace
{
	TAutoConsoleVariable<int32> CVarMotionMatching(TEXT("lg.MotionMatching"), 1,
		TEXT("1: the bodies' locomotion from the Game Animation Sample's motion matching (a hidden driver mesh), 0: the v0.3 state machine"));
}

bool LGMotion::SetupDriver(ACharacter* Owner)
{
	USkeletalMeshComponent* Driver = Owner ? Cast<USkeletalMeshComponent>(Owner->GetMesh()->GetAttachParent()) : nullptr;
	if (!Driver || CVarMotionMatching.GetValueOnGameThread() == 0) return false;
	USkeletalMesh* Mannequin = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/UEFN_Mannequin/Meshes/SKM_UEFN_Mannequin.SKM_UEFN_Mannequin"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	UClass* Anim = LoadClass<UAnimInstance>(nullptr, TEXT("/Game/Characters/Mannequins/Anims/ABP_LGDriver.ABP_LGDriver_C"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Mannequin || !Anim)
	{
		UE_LOG(LogLastGod, Warning, TEXT("Motion matching off for %s: driver mesh %d, ABP_LGDriver %d"), *Owner->GetName(), Mannequin != nullptr, Anim != nullptr);
		return false;
	}
	Driver->SetSkeletalMeshAsset(Mannequin);
	Driver->SetAnimInstanceClass(Anim);
	Owner->GetMesh()->AddTickPrerequisiteComponent(Driver);
	return true;
}

float LGMotion::BodyBaseYaw(const USkeletalMeshComponent* Mesh)
{
	return Mesh && Cast<USkeletalMeshComponent>(Mesh->GetAttachParent()) ? 0.f : -90.f;
}

void LGMotion::SetBodyActorSpace(USkeletalMeshComponent* Mesh, const FQuat& Rot, const FVector* Loc)
{
	if (!Mesh) return;
	const USceneComponent* Parent = Cast<USkeletalMeshComponent>(Mesh->GetAttachParent());
	if (!Parent)
	{
		if (Loc) Mesh->SetRelativeLocationAndRotation(*Loc, Rot);
		else Mesh->SetRelativeRotation(Rot);
		return;
	}
	const FTransform ParentRel = Parent->GetRelativeTransform();
	const FVector Here = Loc ? *Loc : ParentRel.TransformPosition(Mesh->GetRelativeLocation());
	const FTransform Rel = FTransform(Rot, Here).GetRelativeTransform(ParentRel);
	Mesh->SetRelativeLocationAndRotation(Rel.GetLocation(), Rel.GetRotation());
}

float LGMotion::PlayOnDriver(ACharacter* Owner, const TCHAR* MontagePath, float Rate)
{
	USkeletalMeshComponent* Driver = Owner ? Cast<USkeletalMeshComponent>(Owner->GetMesh()->GetAttachParent()) : nullptr;
	UAnimInstance* Anim = Driver ? Driver->GetAnimInstance() : nullptr;
	UAnimMontage* M = Anim ? LoadObject<UAnimMontage>(nullptr, MontagePath, nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr;
	return M ? Anim->Montage_Play(M, Rate) : 0.f;
}

namespace
{
	UAnimInstance* DriverAnim(ACharacter* Owner)
	{
		USkeletalMeshComponent* Driver = Owner ? Cast<USkeletalMeshComponent>(Owner->GetMesh()->GetAttachParent()) : nullptr;
		return Driver && Driver->GetSkeletalMeshAsset() ? Driver->GetAnimInstance() : nullptr;
	}
}

bool LGMotion::HoldOnDriver(ACharacter* Owner, const TCHAR* MontagePath, float BlendIn)
{
	UAnimInstance* Anim = DriverAnim(Owner);
	UAnimMontage* M = Anim ? LoadObject<UAnimMontage>(nullptr, MontagePath, nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr;
	// (BlendIn >= 0 cuts in at that blend, and whatever was still blending out goes with it: a corpse's lying frame
	// held again under a get-up that was letting go blended the standing base pose through for 0.25 s, 1 m up)
	if (!M || (BlendIn >= 0.f ? Anim->Montage_PlayWithBlendSettings(M, FMontageBlendSettings(BlendIn), 1.f) : Anim->Montage_Play(M, 1.f)) <= 0.f) return false;
	Anim->Montage_Pause(M);
	return true;
}

float LGMotion::ResumeOnDriver(ACharacter* Owner, float Seconds)
{
	UAnimInstance* Anim = DriverAnim(Owner);
	UAnimMontage* M = Anim ? Anim->GetCurrentActiveMontage() : nullptr;
	if (!M) return 0.f;
	const float Left = M->GetPlayLength() - Anim->Montage_GetPosition(M);
	Anim->Montage_SetPlayRate(M, FMath::Max(0.2f, Left / FMath::Max(0.1f, Seconds)));
	Anim->Montage_Resume(M);
	return Seconds;
}

void LGMotion::StopOnDriver(ACharacter* Owner, float BlendOut)
{
	if (UAnimInstance* Anim = DriverAnim(Owner)) Anim->Montage_Stop(BlendOut);
}

float LGMotion::PauseOnDriver(ACharacter* Owner)
{
	UAnimInstance* Anim = DriverAnim(Owner);
	UAnimMontage* M = Anim ? Anim->GetCurrentActiveMontage() : nullptr;
	if (!M) return -1.f;
	Anim->Montage_Pause(M);
	return Anim->Montage_GetPosition(M);
}

float LGMotion::DriverMontageWeight(ACharacter* Owner)
{
	UAnimInstance* Anim = DriverAnim(Owner);
	const FAnimMontageInstance* M = Anim ? Anim->GetActiveMontageInstance() : nullptr;
	return M ? M->GetWeight() : 1.f;
}

float LGMotion::DriverMontagePosition(ACharacter* Owner)
{
	UAnimInstance* Anim = DriverAnim(Owner);
	UAnimMontage* M = Anim ? Anim->GetCurrentActiveMontage() : nullptr;
	return M ? Anim->Montage_GetPosition(M) : -1.f;
}

void LGMotion::SetPositionOnDriver(ACharacter* Owner, float Position)
{
	UAnimInstance* Anim = DriverAnim(Owner);
	if (UAnimMontage* M = Anim ? Anim->GetCurrentActiveMontage() : nullptr) Anim->Montage_SetPosition(M, FMath::Max(0.f, Position));
}

bool LGMotion::LoopOnDriver(ACharacter* Owner, const TCHAR* SequencePath, float BlendIn)
{
	UAnimInstance* Anim = DriverAnim(Owner);
	UAnimSequenceBase* Seq = Anim ? LoadObject<UAnimSequenceBase>(nullptr, SequencePath, nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr;
	return Seq && Anim->PlaySlotAnimationAsDynamicMontage(Seq, FName(TEXT("DefaultSlot")), BlendIn, 0.25f, 1.f, 1000) != nullptr;
}

void LGMotion::SetProwl(ACharacter* Owner, bool bOn)
{
	if (ULGDriverAnimInstance* Anim = Cast<ULGDriverAnimInstance>(DriverAnim(Owner))) Anim->SetProwl(bOn);
}
