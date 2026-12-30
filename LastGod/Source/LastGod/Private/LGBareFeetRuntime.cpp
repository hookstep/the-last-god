// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// bare feet on holy ground (LGBareFeetRuntime.h): his boots hidden, his feet shown, the pair beside his blades; and where the temple asks for it (ULGMandir::ApplyFeet, LayAside).
#include "LGBareFeetRuntime.h"
#include "LastGod.h"
#include "LGCharacter.h"
#include "LGHeadAnimInstance.h"
#include "LGHUD.h"
#include "LGMandirRuntime.h"
#include "LGTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/PackageName.h"

namespace BF = LGCore::BareFeet;

static TAutoConsoleVariable<int32> CVarBareFeet(TEXT("lg.BareFeet"), 1, TEXT("1.0.51: Arin's feet are bare from the temple's threshold on, where he lays his blades down, until he takes them up, and in Mahadev's court. 0: he keeps his boots on, as in 1.0.50"), ECVF_Default);

namespace
{
	const TCHAR* FeetPath = TEXT("/Game/Characters/Outfit/SKM_ArinFeet.SKM_ArinFeet");
	const TCHAR* PairPath = TEXT("/Game/Characters/Outfit/SM_ArinBoots.SM_ArinBoots");
	const FName BootBones[] = { FName(TEXT("foot_l")), FName(TEXT("foot_r")) };
	const FName BareTag(TEXT("LGBareFeet"));
	// the floor under a spot of the level's plan (his own parts and the things he laid down are no floor)
	FVector OnFloor(const ALGCharacter* A, const LGCore::Mandir::FSpot& At, double FloorY)
	{
		FVector Spot = LG::FromJs(At.X, FloorY, At.Z);
		FHitResult Hit;
		const FCollisionQueryParams Q(SCENE_QUERY_STAT(LGBareFeetFloor), true, A);
		if (A->GetWorld()->LineTraceSingleByChannel(Hit, Spot + FVector(0, 0, 60.0), Spot - FVector(0, 0, 60.0), ECC_Visibility, Q)) Spot.Z = Hit.ImpactPoint.Z;
		return Spot;
	}
	// a thing of this box and size laid flat as the plan says (LGCore::BareFeet::LainAt): its longest side from its near end out, its
	// thinnest up. Which end of it goes out, and which side is its edge's, its middle tells: a blade's own place is its ring, and the
	// most of it lies toward its point and its edge
	FTransform Lain(const BF::FLain& L, const FBox& Box, const FVector& Scale, const FVector& Near)
	{
		const FVector Half = Box.GetExtent() * Scale, Mid = Box.GetCenter() * Scale;
		const LGCore::Darshan::FLay Lay = LGCore::Darshan::LayFlat(static_cast<float>(Half.X), static_cast<float>(Half.Y), static_cast<float>(Half.Z));
		const FVector Out(-L.Out.Z, L.Out.X, 0.0), Edge(-L.Edge.Z, L.Edge.X, 0.0);
		FVector Dir[3];
		Dir[Lay.Long] = Mid[Lay.Long] < 0.0 ? -Out : Out;
		Dir[Lay.Mid] = Mid[Lay.Mid] < 0.0 ? -Edge : Edge;
		Dir[Lay.Short] = FVector::CrossProduct(Dir[(Lay.Short + 1) % 3], Dir[(Lay.Short + 2) % 3]);
		const FQuat Q(FMatrix(Dir[0], Dir[1], Dir[2], FVector::ZeroVector));
		return FTransform(Q, Near + Out * Half[Lay.Long] + FVector(0, 0, Half[Lay.Short] + 0.5) - Q.RotateVector(Mid), Scale);
	}
	const TCHAR* Name(BF::EBoots W) { return W == BF::EBoots::On ? TEXT("his boots on") : W == BF::EBoots::Threshold ? TEXT("bare, the pair at the threshold") : TEXT("bare, the pair before Mahadev's gate"); }
}

void FLGBareFeet::Load(ALGCharacter* A, bool bNow)
{
	if (!FeetMesh && !Files.IsValid())
	{
		static FStreamableManager Own;
		TArray<FSoftObjectPath> Ask;
		for (const TCHAR* P : { FeetPath, PairPath })
		{
			const FSoftObjectPath Path(P);
			if (FPackageName::DoesPackageExist(Path.GetLongPackageName())) Ask.Add(Path);
			else UE_LOG(LogLastGod, Warning, TEXT("Bare feet: %s is not in this build%s"), P, P == FeetPath ? TEXT(": he keeps his boots on") : TEXT(": no pair stands where he took it off"));
		}
		if (Ask.Num() > 0) Files = Own.RequestAsyncLoad(MoveTemp(Ask), FStreamableDelegate(), FStreamableManager::DefaultAsyncLoadPriority, false, false, TEXT("LGBareFeet"));
	}
	if (bNow || FeetMesh) Make(A);
}

// what was asked for taken in, waited for if it must be; and his feet and the pair made, both hidden
void FLGBareFeet::Make(ALGCharacter* A)
{
	if (Files.IsValid())
	{
		Files->WaitUntilComplete();
		FeetMesh.Reset(Cast<USkeletalMesh>(FSoftObjectPath(FeetPath).ResolveObject()));
		PairMesh.Reset(Cast<UStaticMesh>(FSoftObjectPath(PairPath).ResolveObject()));
		Files.Reset();
	}
	USkeletalMeshComponent* Body = A ? A->GetMesh() : nullptr;
	if (!Body || !FeetMesh) return;
	if (!Feet.IsValid() || Feet->GetOwner() != A)
	{
		if (Feet.IsValid()) Feet->DestroyComponent();
		USkeletalMeshComponent* F = NewObject<USkeletalMeshComponent>(A, MakeUniqueObjectName(A, USkeletalMeshComponent::StaticClass(), TEXT("ArinFeet")));
		F->SetSkeletalMeshAsset(CastChecked<USkeletalMesh>(FeetMesh.Get()));
		F->SetupAttachment(Body);
		F->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		F->SetCastShadow(Body->CastShadow);
		F->LightingChannels = Body->LightingChannels;
		F->bUseAttachParentBound = true;
		F->SetVisibility(false);
		F->RegisterComponent();
		F->SetComponentTickEnabled(false);
		F->AddTickPrerequisiteComponent(Body);
		F->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		F->bEnableUpdateRateOptimizations = false;
		F->SetAnimInstanceClass(ULGHeadAnimInstance::StaticClass());
		if (ULGHeadAnimInstance* Pose = Cast<ULGHeadAnimInstance>(F->GetAnimInstance())) Pose->Follow(Body);
		Feet = F;
		// (the level's own light on his skin, as the rest of it has)
		A->SetSkinLevelLight(A->GetSkinLevelLight());
	}
	if (PairMesh && (!Pair.IsValid() || Pair->GetOwner() != A))
	{
		if (Pair.IsValid()) Pair->DestroyComponent();
		UStaticMeshComponent* P = NewObject<UStaticMeshComponent>(A);
		P->SetMobility(EComponentMobility::Movable);
		P->SetStaticMesh(CastChecked<UStaticMesh>(PairMesh.Get()));
		P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		P->SetVisibility(false);
		P->RegisterComponent();
		Pair = P;
		PairAt = BF::EBoots::On;
	}
}

float FLGBareFeet::StepLevel(const AActor* Body)
{
	return Body && Body->ActorHasTag(BareTag) ? BF::Plan::StepLevel : 1.f;
}

void FLGBareFeet::Tick(float Dt, ALGCharacter* A, BF::EBoots Want, const LGCore::Shiva::FDarshan& Court)
{
	if (!A || !A->GetMesh()) return;
	// (they are in; or he is to be bare and they are not yet, set down there by a test: waited for)
	if (Files.IsValid() && (Want != BF::EBoots::On || Files->HasLoadCompleted())) Make(A);
	if (!FeetMesh || CVarBareFeet.GetValueOnGameThread() == 0) Want = BF::EBoots::On;
	const APlayerController* PC = A->GetWorld() ? A->GetWorld()->GetFirstPlayerController() : nullptr;
	APlayerCameraManager* Cam = PC ? PC->PlayerCameraManager.Get() : nullptr;
	const FVector L = A->GetActorLocation();
	const bool bOurs = Cam && DipShown >= 0.f && Cam->bEnableFading && FMath::IsNearlyEqual(Cam->FadeAmount, DipShown, 1e-3f);
	BF::FSeen S;
	S.bCut = Cam && Cam->bGameCameraCutThisFrame;
	S.bOther = Cam && Cam->bEnableFading && !bOurs;
	S.bBlack = !Cam || (S.bOther && Cam->FadeAmount > 0.99f && Cam->FadeColor.GetLuminance() < 0.01f);
	// (the loading screen holds the world still until all is built that was asked for: this comes once before it, and again when it has gone)
	const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
	S.bCard = Hud && Hud->IsLoadingGateUp();
	S.bReady = Feet.IsValid() && !Feet->IsPSOPrecaching();
	S.X = L.Y / 100.0;
	S.Z = -L.X / 100.0;
	// (another pawn of his: dressed as the one before it was)
	if (Wearer.Get() != A)
	{
		Wearer = A;
		BodyTick = INDEX_NONE;   // (what is kept there was the other body's)
		if (FeetMesh) Make(A);
		if (Bare()) Wear(A, false);
	}
	if (Change.Step(Dt, Want, S))
	{
		Wear(A, !Bare());
		UE_LOG(LogLastGod, Log, TEXT("Bare feet: %s (%s), at JS (%.2f, f %.2f)"), Name(Change.Now), S.bCut ? TEXT("in the lens's cut") : S.bBlack ? TEXT("under black") : S.bCard ? TEXT("behind the loading screen") : Change.Dips() ? TEXT("in a dip to black") : TEXT("a first picture, or set down here"),
			S.X, LGCore::Mandir::Plan::FOf(S.Z));
	}
	if (Cam)
	{
		if (Change.Dips())
		{
			DipShown = Change.Black();
			Cam->SetManualCameraFade(DipShown, FLinearColor::Black, false);
		}
		else if (DipShown >= 0.f)
		{
			DipShown = -1.f;
			if (bOurs) Cam->StopCameraFade();
		}
	}
	// (hidden with the body, whoever hides that)
	if (USkeletalMeshComponent* F = Feet.Get())
		if (const bool bSee = Bare() && A->GetMesh()->IsVisible(); F->GetVisibleFlag() != bSee) F->SetVisibility(bSee);
	ShowPair(A, BF::PairShows(Change.Now, Court));
}

void FLGBareFeet::End(ALGCharacter* A)
{
	if (A && Bare()) Wear(A, true);
	if (DipShown >= 0.f && A && A->GetWorld())
		if (const APlayerController* PC = A->GetWorld()->GetFirstPlayerController())
			if (APlayerCameraManager* Cam = PC->PlayerCameraManager; Cam && Cam->bEnableFading && FMath::IsNearlyEqual(Cam->FadeAmount, DipShown, 1e-3f)) Cam->StopCameraFade();
	DipShown = -1.f;
	Change = BF::FChange();
	if (Feet.IsValid()) Feet->DestroyComponent();
	if (Pair.IsValid()) Pair->DestroyComponent();
	Feet.Reset();
	Pair.Reset();
	PairAt = BF::EBoots::On;
}

void FLGBareFeet::Wear(ALGCharacter* A, bool bBoots)
{
	USkeletalMeshComponent* Body = A->GetMesh();
	if (!Body || !Body->GetSkeletalMeshAsset() || !FeetMesh) return;
	if (!bBoots) Make(A);
	// (a pose of his still being worked out beside this is finished first: with other bones asked for the engine would break it off below
	// and keep the bones it had lent to it, and he stood in his base pose until the next level:, 1 run of 18)
	Body->HandleExistingParallelEvaluationTask(true, true);
	if (!bBoots && BodyTick == INDEX_NONE)
	{
		// (before the bones are hidden: a body that does not keep every bone's pose drops the hidden ones, and his legs stand still)
		BodyTick = static_cast<int32>(Body->VisibilityBasedAnimTickOption);
		Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	}
	for (const FName& Bone : BootBones)
	{
		if (bBoots) Body->UnHideBoneByName(Bone);
		else Body->HideBoneByName(Bone, PBO_None);
	}
	if (bBoots && BodyTick != INDEX_NONE)
	{
		Body->VisibilityBasedAnimTickOption = static_cast<EVisibilityBasedAnimTickOption>(BodyTick);
		BodyTick = INDEX_NONE;
	}
	// (hidden bones reach the picture with the body's next pose: made again, where it has this picture's already)
	if (Body->PoseTickedThisFrame()) Body->RefreshBoneTransforms();
	if (bBoots) A->Tags.Remove(BareTag);
	else A->Tags.AddUnique(BareTag);
	if (USkeletalMeshComponent* F = Feet.Get())
	{
		F->SetVisibility(!bBoots && Body->IsVisible());
		F->SetComponentTickEnabled(!bBoots);
		// (its own tick begins with the next picture)
		if (!bBoots) { F->TickAnimation(0.f, false); F->RefreshBoneTransforms(); }
	}
}

void FLGBareFeet::ShowPair(ALGCharacter* A, bool bShow)
{
	if (!Pair.IsValid()) return;
	if (!bShow)
	{
		if (Pair->GetVisibleFlag()) Pair->SetVisibility(false);
		return;
	}
	if (PairAt != Change.Now)
	{
		PairAt = Change.Now;
		const bool bDoor = PairAt == BF::EBoots::Threshold;
		const LGCore::Mandir::FSpot At = bDoor ? BF::Plan::DoorAt : BF::Plan::GateAt;
		const FVector Spot = OnFloor(A, At, bDoor ? LGCore::Mandir::Plan::HallFloorY : LGCore::Shiva::Plan::ForeFloorY);
		// (as large as on him; its toes up the axis at 0)
		Pair->SetWorldTransform(FTransform(FRotator(0.0, bDoor ? BF::Plan::DoorTurnDeg : BF::Plan::GateTurnDeg, 0.0), Spot, A->GetMesh()->GetComponentScale().GetAbs()));
	}
	if (!Pair->GetVisibleFlag()) Pair->SetVisibility(true);
}

// ---------------- where the temple asks for it: after its lenses, whose cuts hide the change
void ULGMandir::ApplyFeet(float Dt)
{
	ALGCharacter* A = Arin();
	const bool bWasAtDoor = BareFoot.AtDoor();
	const BF::EBoots Want = BF::BootsAt(bAltar, Scene, bShiva, Shiva, bAltar && bShiva ? ShivaWorld() : LGCore::Shiva::FWorld());
	BareFoot.Tick(Dt, A, Want, Shiva);
	if (A && bWasAtDoor && !BareFoot.AtDoor() && Scene.Stage == LGCore::Mandir::EStage::BladesTaken) A->SetWeaponsLaid(false);
}

// ---------------- and his weapons: at Narayan's door left and right of his way; in the court the hammer beside him, off the rangoli (ApplyArin,
// each time SetWeaponsLaid has put them down before him)
void ULGMandir::LayAside(ALGCharacter* A, bool bCourt)
{
	UPrimitiveComponent* First = A->LaidProps.Num() > 0 ? A->LaidProps[0].Get() : nullptr;
	if (!IsValid(First) || First == Aside.Get()) return;
	Aside = First;
	int32 Blades = 0;
	for (UPrimitiveComponent* P : A->LaidProps)
	{
		// (the blade of his right hand first, as SetWeaponsLaid puts them down; the hammer is the skinned one)
		const UStaticMeshComponent* Blade = Cast<UStaticMeshComponent>(P);
		if (!IsValid(P) || (Blade && (bCourt || !Blade->GetStaticMesh()))) continue;
		const BF::FLain L = BF::LainAt(!Blade ? (bCourt ? BF::ELain::CourtHammer : BF::ELain::Hammer) : Blades++ == 0 ? BF::ELain::RightBlade : BF::ELain::LeftBlade);
		const FBox Box = Blade ? Blade->GetStaticMesh()->GetBoundingBox()
			: FBox(FVector(BF::Plan::HammerLo[0], BF::Plan::HammerLo[1], BF::Plan::HammerLo[2]), FVector(BF::Plan::HammerHi[0], BF::Plan::HammerHi[1], BF::Plan::HammerHi[2]));
		P->SetWorldTransform(Lain(L, Box, P->GetComponentScale().GetAbs(), OnFloor(A, L.Near, bCourt ? LGCore::Shiva::Plan::FloorY : LGCore::Mandir::Plan::HallFloorY)));
	}
}
