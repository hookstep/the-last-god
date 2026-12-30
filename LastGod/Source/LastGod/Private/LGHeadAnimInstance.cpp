// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGHeadAnimInstance.h"
#include "LastGod.h"
#include "AnimationRuntime.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "HAL/IConsoleManager.h"
#include "LGCharacter.h"
#include "LGComboComponent.h"

// lg.BeardBones 0 leaves the chain rigid on the head (and the morph drive takes the beard again: LGFaceComponent.cpp)
static TAutoConsoleVariable<int32> CVarBeardBones(TEXT("lg.BeardBones"), 1, TEXT("The long beard hangs from its bone chain, beard_01..03 (0 = rigid on the head; the corrective morphs drive it instead)"));
static TAutoConsoleVariable<float> CVarBeardRate(TEXT("lg.BeardRate"), 14.f, TEXT("The beard chain's spring, rad/s"));
static TAutoConsoleVariable<float> CVarBeardDamp(TEXT("lg.BeardDamp"), 0.8f, TEXT("The beard chain's damping (1 = no overshoot)"));
static TAutoConsoleVariable<float> CVarBeardInertia(TEXT("lg.BeardInertia"), 0.35f, TEXT("The share of the chin's acceleration the beard chain feels"));
static TAutoConsoleVariable<int32> CVarBeardShoulders(TEXT("lg.BeardShoulders"), 1, TEXT("The beard chain is kept out of the shoulders as well as the chest, by a turn about the chin (0 = the chest only, as before round F)"));
static TAutoConsoleVariable<int32> CVarBeardCurve(TEXT("lg.BeardCurve"), 1, TEXT("The beard's lean and turn are shared down its chain, 45 / 35 / 20 percent, so it curves (0 = all of it at the first bone, a straight hang that breaks at the chin, as rounds E and F had it)"));
static TAutoConsoleVariable<int32> CVarBeardArms(TEXT("lg.BeardArms"), 0, TEXT("1 = while he swings, the beard chain is turned away from his arms too. Off: measured in round G, the raised arm passes 5.6 cm from the chin and closes to about 1 cm of the chest where the beard hangs, so no turn about the chin clears it, and the turn it takes trying is worse than the beard tucked behind the arm"));
static TAutoConsoleVariable<float> CVarBeardBias(TEXT("lg.BeardBias"), 15.f, TEXT("The beard's first bone leans forward by this, degrees (and by lg.BeardPerDown more per degree of nod)"));
static TAutoConsoleVariable<float> CVarBeardPerDown(TEXT("lg.BeardPerDown"), 0.5f, TEXT("Degrees more of the beard's forward lean per degree the head is nodded down from the chest"));

namespace
{
	const FName BeardNames[3] = { FName(TEXT("beard_01")), FName(TEXT("beard_02")), FName(TEXT("beard_03")) };
	LGCore::Beard::V3 ToCore(const FVector& V) { return LGCore::Beard::V3{ V.X, V.Y, V.Z }; }
	FVector FromCore(const LGCore::Beard::V3& V) { return FVector(V.X, V.Y, V.Z); }
}

bool FLGHeadAnimProxy::Evaluate(FPoseContext& Output)
{
	Output.ResetToRefPose();
	if (Leader.Num() == 0) return true;
	// each bone this mesh needs in component space, parent first: the body's own where the body has the bone, the beard's
	// chain as it hangs, anything else at its reference offset from its parent; then back to the offset from the parent
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	const int32 Num = Output.Pose.GetNumBones();
	TArray<FTransform, TInlineAllocator<128>> CS;
	CS.SetNum(Num);
	for (int32 Index = 0; Index < Num; ++Index)
	{
		const FCompactPoseBoneIndex I(Index);
		const int32 MeshIndex = Bones.MakeMeshPoseIndex(I).GetInt();
		const FCompactPoseBoneIndex Parent = Bones.GetParentBoneIndex(I);
		const int32 InBody = Map.IsValidIndex(MeshIndex) ? Map[MeshIndex] : INDEX_NONE;
		int32 InBeard = INDEX_NONE;
		for (int32 K = 0; bBeard && K < 3; ++K)
			if (BeardBone[K] == MeshIndex) InBeard = K;
		FTransform T;
		if (InBeard != INDEX_NONE) T = BeardCS[InBeard];
		else if (Leader.IsValidIndex(InBody)) T = Leader[InBody];
		else T = Parent.IsValid() ? Output.Pose[I] * CS[Parent.GetInt()] : Output.Pose[I];
		CS[Index] = T;
		Output.Pose[I] = Parent.IsValid() ? T.GetRelativeTransform(CS[Parent.GetInt()]) : T;
		Output.Pose[I].NormalizeRotation();
	}
	return true;
}

void ULGHeadAnimInstance::Follow(USkeletalMeshComponent* InBody)
{
	Body = InBody;
	BoundHead = nullptr;
	Chain = LGCore::Beard::Chain();
	bChinWas = false;
}

void ULGHeadAnimInstance::Bind()
{
	const USkeletalMeshComponent* Head = GetSkelMeshComponent();
	const USkeletalMeshComponent* B = Body.Get();
	const USkeletalMesh* HeadMesh = Head ? Head->GetSkeletalMeshAsset() : nullptr;
	const USkeletalMesh* BodyMesh = B ? B->GetSkeletalMeshAsset() : nullptr;
	BoundHead = HeadMesh;
	BoundBody = BodyMesh;
	Map.Reset();
	bBeardBones = false;
	if (!HeadMesh || !BodyMesh) return;
	const FReferenceSkeleton& HeadRef = HeadMesh->GetRefSkeleton();
	const FReferenceSkeleton& BodyRef = BodyMesh->GetRefSkeleton();
	Map.SetNum(HeadRef.GetNum());
	for (int32 I = 0; I < HeadRef.GetNum(); ++I) Map[I] = BodyRef.FindBoneIndex(HeadRef.GetBoneName(I));
	BodyHead = BodyRef.FindBoneIndex(TEXT("head"));
	// (the chest under the beard is spine_04's skin, 0.64 to 0.95 of it; none of it is spine_05's: LGCore/LGBeard.h)
	BodyChest = BodyRef.FindBoneIndex(TEXT("spine_04"));
	bBeardBones = BodyHead != INDEX_NONE && BodyChest != INDEX_NONE;
	for (int32 K = 0; K < 3; ++K)
	{
		BeardBone[K] = HeadRef.FindBoneIndex(BeardNames[K]);
		bBeardBones = bBeardBones && BeardBone[K] != INDEX_NONE;
	}
	if (!bBeardBones) return;
	BodyHeadRef = FAnimationRuntime::GetComponentSpaceTransformRefPose(BodyRef, BodyHead);
	BodyNeckBase = BodyRef.FindBoneIndex(TEXT("spine_05"));
	BodyClavicle[0] = BodyRef.FindBoneIndex(TEXT("clavicle_l"));
	BodyClavicle[1] = BodyRef.FindBoneIndex(TEXT("clavicle_r"));
	if (BodyNeckBase != INDEX_NONE) BodyNeckBaseRef = FAnimationRuntime::GetComponentSpaceTransformRefPose(BodyRef, BodyNeckBase);
	for (int32 S = 0; S < 2; ++S)
		if (BodyClavicle[S] != INDEX_NONE) BodyClavicleRef[S] = FAnimationRuntime::GetComponentSpaceTransformRefPose(BodyRef, BodyClavicle[S]);
	static const TCHAR* ArmBones[2][3] = { { TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l") }, { TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r") } };
	for (int32 S = 0; S < 2; ++S)
		for (int32 J = 0; J < 3; ++J) BodyArm[S][J] = BodyRef.FindBoneIndex(ArmBones[S][J]);
	BodyChestRef = FAnimationRuntime::GetComponentSpaceTransformRefPose(BodyRef, BodyChest);
	for (int32 K = 0; K < 3; ++K) BeardRef[K] = FAnimationRuntime::GetComponentSpaceTransformRefPose(HeadRef, BeardBone[K]);
	// the chain as it rests, in the chest's frame (at the reference pose that is the component's own space); the last
	// bone has no child: its tip is as long again as it is, the way the bone above it runs into it, bent as the asset
	// has it (its own long axis)
	for (int32 K = 0; K < 3; ++K) Rest.J[K] = ToCore(BeardRef[K].GetLocation());
	for (int32 K = 0; K < 2; ++K)
	{
		// (which of the bone's own axes runs along it: the one its child lies on)
		const FVector Local = BeardRef[K].InverseTransformPositionNoScale(BeardRef[K + 1].GetLocation());
		const FVector A = Local.GetAbs();
		BeardLong[K] = A.X >= A.Y && A.X >= A.Z ? 0 : (A.Y >= A.Z ? 1 : 2);
	}
	BeardLong[2] = BeardLong[1];
	{
		const FVector Local = BeardRef[1].InverseTransformPositionNoScale(BeardRef[2].GetLocation());
		FVector Axis = FVector::ZeroVector;
		Axis[BeardLong[2]] = Local[BeardLong[1]] < 0.0 ? -1.0 : 1.0;
		const double Length = FVector::Dist(BeardRef[1].GetLocation(), BeardRef[2].GetLocation());
		Rest.J[3] = ToCore(BeardRef[2].GetLocation() + BeardRef[2].GetRotation().RotateVector(Axis) * Length);
	}
	Chain = LGCore::Beard::Chain();
	bChinWas = false;
	UE_LOG(LogLastGod, Log, TEXT("Head pose: %s follows %s (%d of %d bones the body's); beard chain at rest %s, %s, %s, tip %s"), *HeadMesh->GetName(), *BodyMesh->GetName(),
		Map.Num() - Map.FilterByPredicate([](int32 X) { return X == INDEX_NONE; }).Num(), Map.Num(),
		*FromCore(Rest.J[0]).ToCompactString(), *FromCore(Rest.J[1]).ToCompactString(), *FromCore(Rest.J[2]).ToCompactString(), *FromCore(Rest.J[3]).ToCompactString());
}

void ULGHeadAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	const USkeletalMeshComponent* Head = GetSkelMeshComponent();
	const USkeletalMeshComponent* B = Body.Get();
	FLGHeadAnimProxy& Proxy = GetProxyOnGameThread<FLGHeadAnimProxy>();
	if (!Head || !B || !B->GetSkeletalMeshAsset())
	{
		Proxy.Leader.Reset();
		return;
	}
	if (BoundHead.Get() != Head->GetSkeletalMeshAsset() || BoundBody.Get() != B->GetSkeletalMeshAsset()) Bind();
	// (the body has ticked: this component ticks after it, so this is its pose of this frame)
	const TArray<FTransform>& Pose = B->GetComponentSpaceTransforms();
	Proxy.Leader = Pose;
	Proxy.Map = Map;
	bHung = bBeardBones && CVarBeardBones.GetValueOnGameThread() != 0 && Pose.IsValidIndex(BodyHead) && Pose.IsValidIndex(BodyChest);
	Proxy.bBeard = bHung;
	if (!bHung)
	{
		Chain.bLive = false;
		bChinWas = false;
		return;
	}
	// the chest's frame and the head in it. The head's own scale (its width taken back to the modelled one) moves the
	// chin a little and is kept on the chain's bones; the chest has none
	const FTransform& HeadNow = Pose[BodyHead];
	const FTransform Chest = FTransform(BodyChestRef.GetRotation(), BodyChestRef.GetLocation()).Inverse() * FTransform(Pose[BodyChest].GetRotation(), Pose[BodyChest].GetLocation());
	// (in two steps, not through one composed transform: the head's scale is across its own axes, and a composed
	// FTransform would lay it across the component's, moving the chin 7 cm)
	const FVector ChinCS = HeadNow.TransformPosition(BodyHeadRef.InverseTransformPosition(BeardRef[0].GetLocation()));
	const FVector Chin = Chest.InverseTransformPositionNoScale(ChinCS);
	const FQuat HeadTurn = HeadNow.GetRotation() * BodyHeadRef.GetRotation().Inverse();
	const FQuat ChestTurn = Chest.GetRotation();
	const FQuat Rel = ChestTurn.Inverse() * HeadTurn;
	// the chin's acceleration in the world, turned into the chest's axes
	FVector Accel = FVector::ZeroVector;
	const FVector ChinW = B->GetComponentTransform().TransformPosition(ChinCS);
	if (bChinWas && DeltaSeconds > 1e-4f)
	{
		const FVector Vel = (ChinW - ChinWas) / DeltaSeconds;
		Accel = (B->GetComponentQuat() * ChestTurn).UnrotateVector((Vel - ChinVel) / DeltaSeconds);
		ChinVel = Vel;
	}
	else ChinVel = FVector::ZeroVector;
	ChinWas = ChinW;
	bChinWas = true;
	LGCore::Beard::Params P;
	P.Rate = CVarBeardRate.GetValueOnGameThread();
	P.Damping = CVarBeardDamp.GetValueOnGameThread();
	P.Inertia = CVarBeardInertia.GetValueOnGameThread();
	P.Bias = CVarBeardBias.GetValueOnGameThread();
	P.PerDown = CVarBeardPerDown.GetValueOnGameThread();
	// the capsules, in the chest's frame: the chest's own is fixed in it; each shoulder's runs from the base of the neck
	// (carried by spine_05) to the shoulder joint (carried by that side's clavicle)
	const bool bCarried = Pose.IsValidIndex(BodyNeckBase) && Pose.IsValidIndex(BodyClavicle[0]) && Pose.IsValidIndex(BodyClavicle[1]);
	const bool bShoulders = CVarBeardShoulders.GetValueOnGameThread() != 0 && bCarried;
	LGCore::Beard::Capsule Bodies[7];
	Bodies[0] = LGCore::Beard::Chest(bShoulders ? 5.0 : 8.0);
	for (int32 S = 0; S < 2; ++S)
	{
		Bodies[1 + S] = LGCore::Beard::Shoulder(S == 0);
		if (!bCarried) continue;
		const auto Carried = [&](const LGCore::Beard::V3& At, const FTransform& Ref, const FTransform& Now)
		{
			return ToCore(Chest.InverseTransformPositionNoScale(Now.TransformPositionNoScale(Ref.InverseTransformPositionNoScale(FromCore(At)))));
		};
		Bodies[1 + S].A = Carried(Bodies[1 + S].A, BodyNeckBaseRef, Pose[BodyNeckBase]);
		Bodies[1 + S].B = Carried(Bodies[1 + S].B, BodyClavicleRef[S], Pose[BodyClavicle[S]]);
	}
	if (!bShoulders) P.SwingMax = 0.0;
	if (CVarBeardCurve.GetValueOnGameThread() == 0)
	{
		P.Share[0] = P.Share[1] = P.Share[2] = 1.0;
		P.BiasMax = 55.0;
		P.SwingMax = FMath::Min(P.SwingMax, 45.0);
	}
	// the arms, while he swings (a light swing draws the beard's tip across the raised arm): each upper arm from shoulder
	// to elbow and each forearm from elbow to wrist, where the body has them this frame. They are measured against every
	// frame; the chain is turned away from them only with lg.BeardArms on (their radius eased in over the swing's first
	// 0.06 s and out over three tenths of a second after it), which is off: see the switch
	bool bArms = false;
	for (int32 S = 0; S < 2; ++S)
		for (int32 J = 0; J < 3; ++J) bArms = (S == 0 && J == 0 ? true : bArms) && Pose.IsValidIndex(BodyArm[S][J]);
	const ALGCharacter* Arin = Cast<ALGCharacter>(GetOwningActor());
	const bool bSwinging = Arin && Arin->GetCombo() && Arin->GetCombo()->IsAttacking();
	BeardArms = FMath::Clamp(BeardArms + (bSwinging && bShoulders && bArms && CVarBeardArms.GetValueOnGameThread() != 0 ? DeltaSeconds / 0.06f : -DeltaSeconds / 0.3f), 0.f, 1.f);
	double ArmRadius[4] = { 0.0, 0.0, 0.0, 0.0 };
	for (int32 S = 0; bArms && S < 2; ++S)
		for (int32 Part = 0; Part < 2; ++Part)
		{
			LGCore::Beard::Capsule& Arm = Bodies[3 + S * 2 + Part];
			Arm.A = ToCore(Chest.InverseTransformPositionNoScale(Pose[BodyArm[S][Part]].GetLocation()));
			Arm.B = ToCore(Chest.InverseTransformPositionNoScale(Pose[BodyArm[S][Part + 1]].GetLocation()));
			ArmRadius[S * 2 + Part] = Part == 0 ? LGCore::Beard::UpperArmRadius() : LGCore::Beard::ForearmRadius();
			Arm.R = ArmRadius[S * 2 + Part] * BeardArms;
		}
	const LGCore::Beard::Pose Hung = LGCore::Beard::Step(Chain, Rest, P, Bodies, bShoulders ? 7 : 1, ToCore(Chin), LGCore::Beard::Q4{ Rel.X, Rel.Y, Rel.Z, Rel.W }, ToCore(Accel), DeltaSeconds);
	// (against the arms' full capsules, held out of them or not: the least since QA last asked)
	for (int32 A = 0; bArms && A < 4; ++A)
	{
		LGCore::Beard::Capsule Full = Bodies[3 + A];
		Full.R = ArmRadius[A];
		for (int32 K = 2; K < 4; ++K)
		{
			const float Off = static_cast<float>(LGCore::Beard::Outside(Full, Hung.J[K]) - P.Body[K - 1]);
			BeardArmLow = FMath::Min(BeardArmLow, Off);
			if (bSwinging && Off < BeardArmLowIn)
			{
				BeardArmLowIn = Off;
				static const TCHAR* ArmNames[4] = { TEXT("left upper arm"), TEXT("left forearm"), TEXT("right upper arm"), TEXT("right forearm") };
				BeardArmWorst = FString::Printf(TEXT("%s, joint %d at %s, arm %s to %s, chin %s, lean %.0f swing %.0f, chest %.2f"), ArmNames[A], K, *FromCore(Hung.J[K]).ToCompactString(), *FromCore(Full.A).ToCompactString(), *FromCore(Full.B).ToCompactString(),
					*FromCore(Hung.J[0]).ToCompactString(), Hung.LeanDeg, Hung.SwingDeg, Hung.Clear[0]);
			}
		}
	}
	BeardArmFrames += BeardArms >= 0.99f ? 1 : 0;
	BeardSwingFrames += bSwinging ? 1 : 0;
	BeardSwing = static_cast<float>(Hung.SwingDeg);
	// (how clear of each, the shoulders too when the chain is not held out of them: the depth before and after)
	for (int32 Cap = 0; Cap < 3; ++Cap)
	{
		double Least = 1e9;
		for (int32 K = 2; K < 4; ++K) Least = FMath::Min(Least, LGCore::Beard::Outside(Bodies[Cap], Hung.J[K]) - P.Body[K - 1]);
		BeardClearOf[Cap] = static_cast<float>(Least);
	}
	// the head's width and depth scale on the chain's bones too, across each bone, or the hang would stand a little wider
	// than the beard on the jaw above it
	const double Across = HeadNow.GetScale3D().Y;
	for (int32 K = 0; K < 3; ++K)
	{
		const FQuat Turn(Hung.Turn[K].X, Hung.Turn[K].Y, Hung.Turn[K].Z, Hung.Turn[K].W);
		FVector Scale(Across, Across, Across);
		Scale[BeardLong[K]] = 1.0;
		Proxy.BeardBone[K] = BeardBone[K];
		Proxy.BeardCS[K] = FTransform((ChestTurn * Turn * BeardRef[K].GetRotation()).GetNormalized(), Chest.TransformPositionNoScale(FromCore(Hung.J[K])), Scale);
	}
	for (int32 K = 0; K < 4; ++K) BeardJoint[K] = FromCore(Hung.J[K]);
	for (int32 K = 0; K < 3; ++K) BeardBoneTurn[K] = static_cast<float>(LGCore::Beard::AngleDeg(Hung.Turn[K]));
	BeardClear = static_cast<float>(Hung.MinClear);
	BeardLean = static_cast<float>(Hung.LeanDeg);
	BeardDown = static_cast<float>(Hung.DownDeg);
	BeardTip = FromCore(Hung.J[3]);
	BeardTurnDeg = static_cast<float>(LGCore::Beard::AngleDeg(LGCore::Beard::Q4{ Rel.X, Rel.Y, Rel.Z, Rel.W }));
}
