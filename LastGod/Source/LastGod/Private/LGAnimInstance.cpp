// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGAnimInstance.h"

#include "Animation/AnimNodeBase.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/AnimSequenceBase.h"
#include "Animation/AnimMontage.h"
#include "BonePose.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TwoBoneIK.h"
#include "HAL/IConsoleManager.h"
#include "LastGod.h"
#include "LGCharacter.h"
#include "LGComboComponent.h"
#include "LGCore/LGKneel.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	const FName FootBone[2] = { TEXT("foot_l"), TEXT("foot_r") };
	const FName CalfBone[2] = { TEXT("calf_l"), TEXT("calf_r") };
	const FName ThighBone[2] = { TEXT("thigh_l"), TEXT("thigh_r") };
	// a foot this close to its ground (cm, ankle height included) is planted
	constexpr float Planted = 16.f;
	constexpr float MaxTiltDeg = 24.f;
}

FName LGHands::Bone(int32 Side, int32 K)
{
	static const TCHAR* F[] = { TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky"), TEXT("thumb") };
	const TCHAR* Sd = Side == 0 ? TEXT("r") : TEXT("l");
	if (K <= 0) return FName(*FString::Printf(TEXT("hand_%s"), Sd));
	return FName(*FString::Printf(TEXT("%s_0%d_%s"), F[(K - 1) / 3], (K - 1) % 3 + 1, Sd));
}

int32 LGHands::Find(const FName& Name, int32& Side)
{
	static TMap<FName, int32> Map;
	if (!Map.Num())
		for (int32 S = 0; S < 2; ++S)
			for (int32 K = 0; K < Num; ++K) Map.Add(Bone(S, K), S * Num + K);
	const int32* I = Map.Find(Name);
	if (!I) return INDEX_NONE;
	Side = *I / Num;
	return *I % Num;
}

void ULGAnimInstance::NativePostEvaluateAnimation()
{
	Super::NativePostEvaluateAnimation();
	const FLGAnimProxy& Proxy = GetProxyOnGameThread<FLGAnimProxy>();
	bHandGame = Proxy.bHandRecorded;
	if (bHandGame)
		for (int32 S = 0; S < 2; ++S)
			for (int32 K = 0; K < LGHands::Num; ++K) HandCSGame[S][K] = Proxy.HandCS[S][K];
}

bool ULGAnimInstance::HandBoneLocation(const FName& Name, FVector& Out) const
{
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	int32 Side = 0;
	const int32 K = bHandGame && Mesh ? LGHands::Find(Name, Side) : INDEX_NONE;
	if (K == INDEX_NONE) return false;
	Out = Mesh->GetComponentTransform().TransformPosition(HandCSGame[Side][K].GetLocation());
	return true;
}

// ---------------------------------------------------------------- game thread
void ULGAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	const ACharacter* Owner = Cast<ACharacter>(TryGetPawnOwner());
	if (!Mesh || !Owner || !GetWorld()) return;
	FLGAnimProxy& Proxy = GetProxyOnGameThread<FLGAnimProxy>();
	if (DeltaSeconds <= 0.f)
	{
		// (held still by a hit-stop: a take he is in shows the moment it is held at, not the one before)
		if (TakeWeight > 0.f) { Proxy.In.Take = Take; Proxy.In.TakeWeight = TakeWeight; }
		return;
	}
	const UCharacterMovementComponent* Move = Owner->GetCharacterMovement();
	const bool bGrounded = Move && Move->IsMovingOnGround();
	const FTransform& C2W = Mesh->GetComponentTransform();
	const float Base = Owner->GetActorLocation().Z - Owner->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float ScaleZ = FMath::Max(0.01f, static_cast<float>(Mesh->GetComponentScale().Z));
	Weight = FMath::FInterpTo(Weight, bFootIK && bGrounded && !bSceneClips ? 1.f : 0.f, DeltaSeconds, bSceneClips ? 30.f : 10.f);

	FCollisionQueryParams Query(SCENE_QUERY_STAT(LGFootIK), false, Owner);
	for (int32 I = 0; I < 2; ++I)
	{
		const FVector F = Mesh->GetSocketLocation(FootBone[I]);
		FHitResult Hit;
		float Ground = 0.f;
		FVector Normal = FVector::UpVector;
		// (a ray that begins inside a body has found no ground: one hull that closes a gate's opening, or a whole court, held both his feet
		// as high as they go. There they stay where the clip has them, on the plane he stands on)
		// (the box of a boat he stands in answers this ray too, and its top is over her deck: it lifted his feet to his hips. No ground)
		static const FName LakeBoat(TEXT("SM_LakeBoat")), RainBoat(TEXT("SM_RainBoat"));
		const bool bMet = GetWorld()->LineTraceSingleByObjectType(Hit, FVector(F.X, F.Y, Base + 55.f), FVector(F.X, F.Y, Base - 75.f), FCollisionObjectQueryParams(ECC_WorldStatic), Query);
		const UStaticMeshComponent* Met = bMet ? Cast<UStaticMeshComponent>(Hit.GetComponent()) : nullptr;
		const FName Boat = Met && Met->GetStaticMesh() ? Met->GetStaticMesh()->GetFName() : FName();
		if (bMet && !Hit.bStartPenetrating && Boat != LakeBoat && Boat != RainBoat)
		{
			Ground = FMath::Clamp(static_cast<float>(Hit.ImpactPoint.Z - Base), -45.f, 35.f);
			Normal = Hit.ImpactNormal;
		}
#if !UE_BUILD_SHIPPING
		// (a test for his feet where he kneels. Where a foot of Arin's is held as high as it goes
		// for half a second, the log says by what: final/laid_look.py fails on it at both places where he kneels)
		if (I == 0) FeetUpFor = Ground >= 34.9f && Weight > 0.5f && Owner->IsPlayerControlled() ? FeetUpFor + DeltaSeconds : FMath::Min(FeetUpFor, 0.f);
		if (I == 0 && FeetUpFor > 0.5f)
		{
			FeetUpFor = -2.f;     // (then again in two seconds)
			const UPrimitiveComponent* On = Hit.GetComponent();
			UE_LOG(LogLastGod, Warning, TEXT("Feet: %.0f cm up, as high as they go, by %s (%s) at %s, %s"), Ground, On ? *On->GetName() : TEXT("-"), On && On->GetOwner() ? *On->GetOwner()->GetName() : TEXT("-"),
				*Owner->GetActorLocation().ToCompactString(), Hit.bStartPenetrating ? TEXT("begun inside it") : TEXT("on it"));
		}
#endif
		Smoothed[I] = FMath::FInterpTo(Smoothed[I], Ground, DeltaSeconds, 14.f);
		Proxy.In.Ground[I] = Smoothed[I] / ScaleZ;
		Proxy.In.Normal[I] = C2W.InverseTransformVectorNoScale(Normal);
	}
	Proxy.In.Weight = Weight;
	const FVector Vel = Owner->GetVelocity() * FVector(1.f, 1.f, 0.f);
	Proxy.In.Travel = C2W.InverseTransformVector(Vel);
	// under a motion matching driver the clips already match the body's pace (LGMotion.h)
	const USkeletalMeshComponent* Driver = Cast<USkeletalMeshComponent>(Mesh->GetAttachParent());
	bUseDriver = Driver && Driver->GetSkeletalMeshAsset() && Driver->GetAnimInstance();
	const bool bLoco = bStrideMatching && !bUseDriver && bGrounded && !IsAnyMontagePlaying() && Vel.Size() > 80.f;
	Proxy.In.StrideWeight = FMath::FInterpTo(Proxy.In.StrideWeight, bLoco ? 1.f : 0.f, DeltaSeconds, 8.f);
	Proxy.In.MeshScaleZ = ScaleZ;
	Proxy.In.Grip = Grip;
	for (int32 I = 0; I < 2; ++I) { Proxy.In.GripAxis[I] = GripAxisCS[I]; Proxy.In.GripAxisWeight[I] = GripAxisWeight[I]; }
	Proxy.In.GripFromBind = GripFromBind;
	Proxy.In.bFoldHands = bFoldHands;
	Proxy.In.SaddleWeight = SaddleWeight;
	Proxy.In.SaddleStrike = SaddleStrike;
	if (SaddleWeight > 0.f) Proxy.In.RiderForward = C2W.InverseTransformVectorNoScale(Owner->GetActorForwardVector()).GetSafeNormal2D();
	// the carried arms hang at the sides when nothing else drives them (a little of the walk's swing kept)
	{
		const bool bFree = bGrounded;
		const float Moving = FMath::Clamp(static_cast<float>(Owner->GetVelocity().Size2D()) / 300.f, 0.f, 1.f);
		for (int32 I = 0; I < 2; ++I)
		{
			const float Want = bArmsDownWanted[I] && bFree ? 1.f - 0.3f * Moving : 0.f;
			ArmsDownNow[I] = FMath::FInterpTo(ArmsDownNow[I], Want, DeltaSeconds, Want > ArmsDownNow[I] ? 6.f : 12.f);
			Proxy.In.ArmsDown[I] = ArmsDownNow[I];
		}
	}
	// the carried pose and the guard by IK (ULGTetherComponent sets the targets): eased at their own rates
	for (int32 I = 0; I < 2; ++I)
	{
		const float Want = CarryWanted[I];
		const float Rate = 1.f / FMath::Max(0.02f, Want > CarryNow[I] ? CarryRise[I] : CarryFall[I]);
		CarryNow[I] = FMath::FInterpConstantTo(CarryNow[I], Want, DeltaSeconds, Rate);
		Proxy.In.Carry[I] = FMath::SmoothStep(0.f, 1.f, CarryNow[I]);
		Proxy.In.CarryWrist[I] = CarryWristCS[I];
		Proxy.In.CarryPole[I] = CarryPoleCS[I];
	}
	Proxy.In.Saddle = Saddle;
	// The driving loop has a loose grip. Make a fist before reaching the
	// target and release it again as the hand comes back to guard.
	const float Fist = FMath::SmoothStep(0.f, 0.65f, FMath::Max(Saddle.Punch[0], Saddle.Punch[1]));
	Proxy.In.Grip = FMath::Lerp(Proxy.In.Grip, 1.2f, Fist);
	Proxy.In.GripFromBind = FMath::Lerp(Proxy.In.GripFromBind, 1.f, Fist);
	Proxy.In.GripTurnMax = GripTurnMax;
	// v3: the finisher's hands on the haft, over the carry
	for (int32 I = 0; I < 2; ++I)
	{
		FinNow[I] = FMath::FInterpConstantTo(FinNow[I], FinWant[I], DeltaSeconds, 1.f / 0.1f);
		OpenNow[I] = FMath::FInterpConstantTo(OpenNow[I], OpenWant[I], DeltaSeconds, 1.f / 0.35f);
		Proxy.In.Open[I] = 0.f;
		if (FinNow[I] <= 0.001f || FinWristCS[I].IsNearlyZero()) continue;
		const float W = FMath::SmoothStep(0.f, 1.f, FinNow[I]);
		Proxy.In.Carry[I] = FMath::Max(Proxy.In.Carry[I] * (1.f - W), W);
		Proxy.In.CarryWrist[I] = FinWristCS[I];
		Proxy.In.CarryPole[I] = FinPoleCS[I];
		Proxy.In.GripAxis[I] = FinAxisCS[I];
		Proxy.In.GripAxisWeight[I] = 0.8f * W;
		Proxy.In.Open[I] = OpenDirCS[I].IsNearlyZero() ? 0.f : W * FMath::SmoothStep(0.f, 1.f, OpenNow[I]);
		Proxy.In.OpenDir[I] = OpenDirCS[I];
		Proxy.In.ArmsDown[I] *= 1.f - W;
		Proxy.In.GripTurnMax = 180.f;
	}
	SpineTurnNow = FMath::FInterpTo(SpineTurnNow, SpineTurn, DeltaSeconds, 14.f);
	Proxy.In.SpineTurn = SpineTurnNow;
	Proxy.In.Kneel = Kneel;
	Proxy.In.bNoCrouch = bNoCrouch;
	Proxy.In.ArmScale = ArmScale;
	Proxy.In.QaHeadPitch = QaHeadPitch;
	Proxy.In.QaHeadYaw = QaHeadYaw;
	Proxy.In.HeadWide = HeadWide;
	// the head steadied while he moves on the ground and is not striking (see HeadSteady in the header)
	{
		static const TAutoConsoleVariable<float> CVarHeadSteady(TEXT("lg.HeadSteady"), 1.f, TEXT("Scales how much Arin's head is steadied while he runs (0 = the clips' own head, 1 = as set)"));
		static const TAutoConsoleVariable<float> CVarHeadSteadyTau(TEXT("lg.HeadSteadyTau"), 0.25f, TEXT("How slowly the steadied head follows the clip's, seconds"));
		static const TAutoConsoleVariable<float> CVarHeadSteadyMax(TEXT("lg.HeadSteadyMax"), 15.f, TEXT("The furthest the steadied head may stand from the clip's, degrees"));
		const ALGCharacter* Hero = Cast<ALGCharacter>(Owner);
		const bool bStrike = Hero && Hero->GetCombo() && Hero->GetCombo()->IsAttacking();
		const float Moving = FMath::SmoothStep(60.f, 250.f, static_cast<float>(Vel.Size()));
		const float Want = bGrounded && !bStrike ? HeadSteady * FMath::Clamp(CVarHeadSteady.GetValueOnGameThread(), 0.f, 1.f) * Moving : 0.f;
		// (in quickly, out slowly: the jolt of a stop comes a few frames after he has stopped)
		HeadSteadyNow = FMath::FInterpTo(HeadSteadyNow, Want, DeltaSeconds, Want > HeadSteadyNow ? 10.f : 3.f);
		Proxy.In.HeadSteady = HeadSteadyNow;
		Proxy.In.HeadSteadyTau = FMath::Clamp(CVarHeadSteadyTau.GetValueOnGameThread(), 0.02f, 2.f);
		Proxy.In.HeadSteadyMax = FMath::Clamp(CVarHeadSteadyMax.GetValueOnGameThread(), 0.f, 60.f);
	}
	// the upright fix follows the ready stance in and out (only that capture leans; attacks keep their own spines)
	bool bReady = false, bReach = false;
	if (const UAnimMontage* M = GetCurrentActiveMontage())
		if (M->SlotAnimTracks.Num() && M->SlotAnimTracks[0].AnimTrack.AnimSegments.Num())
			if (const UAnimSequenceBase* Seq = M->SlotAnimTracks[0].AnimTrack.AnimSegments[0].GetAnimReference())
			{
				bReady = Seq->GetName().Contains(TEXT("Sword_Idle"));
				bReach = Seq->GetName().EndsWith(TEXT("Interact")) && ALGCharacter::HolyHandsOn(); // (a hand held out is no blow: he stands)
			}
	UprightWeight = FMath::FInterpTo(UprightWeight, bReady ? 1.f : 0.f, DeltaSeconds, 6.f);
	Proxy.In.Upright = Upright * UprightWeight;
	// sink into the fight: lower in the ready stance, lower again through a strike (montages), never in the air
	const float CrouchWant = !bGrounded || bNoCrouch || bReach ? 0.f : IsAnyMontagePlaying() ? (bReady ? CrouchReady : CrouchStrike) : 0.f;
	CrouchNow = FMath::FInterpTo(CrouchNow, CrouchWant, DeltaSeconds, 8.f);
	Proxy.In.Crouch = CrouchNow / ScaleZ;
	Proxy.In.GripPalmSign = GripPalmSign;
	Proxy.In.Take = Take;
	Proxy.In.TakeWeight = TakeWeight;
	if (TakeWeight > 0.f)
	{
		const float K = 1.f - FMath::Clamp(TakeWeight, 0.f, 1.f);
		Proxy.In.Weight *= K;
		Proxy.In.StrideWeight *= K;
		Proxy.In.Crouch *= K;
		Proxy.In.Upright *= K;
		Proxy.In.HeadSteady *= K;
		for (int32 I = 0; I < 2; ++I) { Proxy.In.ArmsDown[I] *= K; Proxy.In.Carry[I] *= K; Proxy.In.GripAxisWeight[I] *= K; }
		Proxy.In.ArmScale = FMath::Lerp(1.f, Proxy.In.ArmScale, K);
	}

	// QA: how fast the stance foot moves over the ground, from the last evaluation's pose. Within each quarter second
	// (about one step) one foot should hold still: the slower foot's lowest world speed in the window is the slide
	if (bGrounded && !PrevFootWorld[0].IsZero() && !PrevFootWorld[1].IsZero())
	{
		const float Speed0 = static_cast<float>(FVector::Dist2D(Proxy.FootWorld[0], PrevFootWorld[0])) / DeltaSeconds;
		const float Speed1 = static_cast<float>(FVector::Dist2D(Proxy.FootWorld[1], PrevFootWorld[1])) / DeltaSeconds;
		WindowMin = FMath::Min(WindowMin, FMath::Min(Speed0, Speed1));
		if ((WindowTime += DeltaSeconds) >= 0.25f)
		{
			FootSlide = FMath::Lerp(FootSlide, FMath::Min(WindowMin, 1500.f), 0.5f);
			WindowMin = 1e6f;
			WindowTime = 0.f;
		}
	}
	// QA (-devMMDebug): the body's feet in component space, ten times a second, while it moves
	static const bool bFootDebug = FParse::Param(LGLaunch::Line(), TEXT("devMMDebug"));
	if (bFootDebug && Owner->IsPlayerControlled() && Vel.Size() > 100.f && (DebugTimer += DeltaSeconds) >= 0.1f)
	{
		DebugTimer = 0.f;
		const FVector L = Mesh->GetSocketTransform(FootBone[0], RTS_Component).GetLocation(), R = Mesh->GetSocketTransform(FootBone[1], RTS_Component).GetLocation();
		const FVector Pel = Mesh->GetSocketTransform(TEXT("pelvis"), RTS_Component).GetLocation();
		FVector DL = FVector::ZeroVector, DR = FVector::ZeroVector;
		if (Driver) { DL = Driver->GetSocketTransform(FootBone[0], RTS_Component).GetLocation(); DR = Driver->GetSocketTransform(FootBone[1], RTS_Component).GetLocation(); }
		UE_LOG(LogTemp, Log, TEXT("FEET driver %d L %s R %s pelvis %s slide %.0f | driver L %s R %s"), bUseDriver ? 1 : 0, *L.ToCompactString(), *R.ToCompactString(), *Pel.ToCompactString(), FootSlide, *DL.ToCompactString(), *DR.ToCompactString());
	}
	// QA (-devGuardDebug): the guard clip's time and the hands' heights over the pelvis, every frame it plays
	static const bool bGuardDebug = FParse::Param(LGLaunch::Line(), TEXT("devGuardDebug"));
	if (bGuardDebug && Owner->IsPlayerControlled())
		if (const UAnimMontage* M = GetCurrentActiveMontage())
			if (M->SlotAnimTracks.Num() && M->SlotAnimTracks[0].AnimTrack.AnimSegments.Num())
				if (const UAnimSequenceBase* Seq = M->SlotAnimTracks[0].AnimTrack.AnimSegments[0].GetAnimReference(); Seq && Seq->GetName().Contains(TEXT("Block")))
				{
					const FVector P = Mesh->GetSocketTransform(TEXT("pelvis"), RTS_Component).GetLocation();
					UE_LOG(LogTemp, Log, TEXT("GUARD %s t %.3f of %.3f: hand_r %s hand_l %s (from the pelvis, component)"), *Seq->GetName(), Montage_GetPosition(M), Seq->GetPlayLength(),
						*(Mesh->GetSocketTransform(TEXT("hand_r"), RTS_Component).GetLocation() - P).ToCompactString(), *(Mesh->GetSocketTransform(TEXT("hand_l"), RTS_Component).GetLocation() - P).ToCompactString());
				}
	PrevFootWorld[0] = Proxy.FootWorld[0];
	PrevFootWorld[1] = Proxy.FootWorld[1];
	// the feet as the last evaluation posed them, for the footsteps (LGFootsteps)
	for (int32 I = 0; I < 2; ++I) { FootHeightGame[I] = Proxy.FootHeight[I]; FootWorldGame[I] = Proxy.FootWorld[I]; }
	bFeetGame = !Proxy.FootWorld[0].IsZero() && !Proxy.FootWorld[1].IsZero();
	StrideScale = Proxy.StrideScale;
	ClipPace = Proxy.ClipPace;
}

// ---------------------------------------------------------------- evaluation (any thread)
bool FLGAnimProxy::Evaluate_WithRoot(FPoseContext& Output, FAnimNode_Base* InRootNode)
{
	EvaluateAnimationNode_WithRoot(Output, InRootNode);
	if (InRootNode != GetRootNode()) return true;
	if (In.TakeWeight > 0.001f && In.Take.Num > 0)
	{
		if (In.TakeWeight >= 0.999f) In.Take.Sample(Output);
		else
		{
			FPoseContext Held(Output);
			Held.ResetToRefPose();
			if (In.Take.Sample(Held))
			{
				for (const FCompactPoseBoneIndex I : Output.Pose.ForEachBoneIndex()) Output.Pose[I].BlendWith(Held.Pose[I], In.TakeWeight);
				Output.Pose.NormalizeRotations();
			}
		}
	}
	ApplyBody(Output);
	return true;
}

void FLGAnimProxy::ApplyBody(FPoseContext& Output)
{
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	const auto Index = [&](const FName& Name)
	{
		const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(Name);
		return MeshIndex == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
	};
	// longer arms: the forearm's and the hand's offsets from their parents scaled (local space, so every pose,
	// attack and IK target downstream works with the longer chain)
	if (!FMath::IsNearlyEqual(In.ArmScale, 1.f))
		for (const TCHAR* B : { TEXT("lowerarm_r"), TEXT("lowerarm_l"), TEXT("hand_r"), TEXT("hand_l") })
		{
			const FCompactPoseBoneIndex K = Index(B);
			if (K.IsValid()) Output.Pose[K].SetTranslation(Output.Pose[K].GetTranslation() * In.ArmScale);
		}
	if (In.Kneel.Weight > 0.001f) ApplyKneel(Output);
	const FCompactPoseBoneIndex Pelvis = Index(TEXT("pelvis"));
	FCompactPoseBoneIndex Thigh[2], Calf[2], Foot[2];
	for (int32 I = 0; I < 2; ++I)
	{
		Thigh[I] = Index(ThighBone[I]);
		Calf[I] = Index(CalfBone[I]);
		Foot[I] = Index(FootBone[I]);
		if (!Thigh[I].IsValid() || !Calf[I].IsValid() || !Foot[I].IsValid()) return;
	}
	if (!Pelvis.IsValid()) return;

	const FLGSaddlePose& Ride = In.Saddle;
	if (Ride.Weight > 0.f)
	{
		// Keep the planted leg and hips on the seat. Rotate the shoulders into the blow
		// before solving the wrist, so its reach includes the turn of the trunk.
		FCSPose<FCompactPose> Seated;
		Seated.InitPose(Output.Pose);
		FTransform Hips = Seated.GetComponentSpaceTransform(Pelvis);
		Hips.SetLocation(FMath::Lerp(Hips.GetLocation(), Ride.Pelvis, Ride.Weight));
		const FBoneTransform Seat[] = { FBoneTransform(Pelvis, Hips) };
		Seated.SafeSetCSBoneTransforms(Seat);
		const auto Spine = Index(TEXT("spine_02"));
		if (Spine.IsValid())
		{
			FTransform T = Seated.GetComponentSpaceTransform(Spine);
			T.SetRotation(FQuat(FVector::UpVector, FMath::DegreesToRadians(Ride.Turn)) * T.GetRotation());
			const FBoneTransform Twist[] = { FBoneTransform(Spine, T) };
			Seated.SafeSetCSBoneTransforms(Twist);
		}
		if (Ride.Kick > 0.f)
		{
			const int32 LegIndex = Ride.bKickRight ? 1 : 0;
			FTransform Hip = Seated.GetComponentSpaceTransform(Thigh[LegIndex]);
			FTransform Knee = Seated.GetComponentSpaceTransform(Calf[LegIndex]);
			FTransform Boot = Seated.GetComponentSpaceTransform(Foot[LegIndex]);
			const FQuat Ankle = Knee.GetRotation().Inverse() * Boot.GetRotation();
			AnimationCore::SolveTwoBoneIK(Hip, Knee, Boot, Ride.Knee, FMath::Lerp(Boot.GetLocation(), Ride.Boot, Ride.Kick), false, 1.0, 1.0);
			Boot.SetRotation((Knee.GetRotation() * Ankle).GetNormalized());
			const FBoneTransform Leg[] = { FBoneTransform(Thigh[LegIndex], Hip), FBoneTransform(Calf[LegIndex], Knee), FBoneTransform(Foot[LegIndex], Boot) };
			Seated.SafeSetCSBoneTransforms(Leg);
		}
		FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(Seated), Output.Pose);
	}
	FCSPose<FCompactPose> CS;
	CS.InitPose(Output.Pose);
	if (In.SaddleWeight > 0.f)
	{
		// The saddle pins the pelvis in world space. Express contacts in the same
		// rider frame so bank and pitch move hands and boots with the seat.
		const FVector Hip = CS.GetComponentSpaceTransform(Pelvis).GetLocation();
		const FVector Forward = In.RiderForward;
		const FVector Side = FVector::CrossProduct(FVector::UpVector, Forward);
		auto Solve = [&](FCompactPoseBoneIndex Upper, FCompactPoseBoneIndex Lower, FCompactPoseBoneIndex End,
			const FVector& Pole, const FVector& Contact, float Grip = 1.f)
		{
			if (!Upper.IsValid() || !Lower.IsValid() || !End.IsValid()) return;
			FTransform A = CS.GetComponentSpaceTransform(Upper), B = CS.GetComponentSpaceTransform(Lower), C = CS.GetComponentSpaceTransform(End);
			const FVector Target = FMath::Lerp(C.GetLocation(), Hip + Contact / In.MeshScaleZ, In.SaddleWeight * Grip);
			AnimationCore::SolveTwoBoneIK(A, B, C, Hip + Pole, Target, false, 1., 1.);
			const FBoneTransform Changes[] = { FBoneTransform(Upper, A), FBoneTransform(Lower, B), FBoneTransform(End, C) };
			CS.SafeSetCSBoneTransforms(Changes);
		};
		for (int32 I = 0; I < 2; ++I)
		{
			const FVector Out = Side * (I ? 1. : -1.);
			Solve(Thigh[I], Calf[I], Foot[I], Forward * 60. + Out * 85.,
				Forward * 9. + Out * 49. - FVector::UpVector * 49.);
			Solve(Index(I ? TEXT("upperarm_r") : TEXT("upperarm_l")), Index(I ? TEXT("lowerarm_r") : TEXT("lowerarm_l")),
				Index(I ? TEXT("hand_r") : TEXT("hand_l")), Out * 70. + FVector::UpVector * 18.,
				Forward * 34. + Out * 25. + FVector::UpVector * 10., I ? 1.f - In.SaddleStrike : 1.f);
		}
		FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(CS), Output.Pose);
		return;
	}
	FVector F[2] = { CS.GetComponentSpaceTransform(Foot[0]).GetLocation(), CS.GetComponentSpaceTransform(Foot[1]).GetLocation() };

	// the clip's pace: its planted foot slides back along the travel direction at the clip's own speed
	const float Dt = GetDeltaSeconds();
	const FVector Dir = In.Travel.GetSafeNormal2D();
	const float Speed = static_cast<float>(In.Travel.Size2D());
	const int32 Low = F[0].Z <= F[1].Z ? 0 : 1;
	if (bHavePrev && Dt > 0.f && Speed > 1.f && F[Low].Z < Planted)
	{
		const float Back = static_cast<float>(-FVector::DotProduct(F[Low] - PrevFootCS[Low], Dir)) / Dt;
		if (Back > 0.f) ClipPace = FMath::Lerp(ClipPace, Back, 0.2f);
	}
	PrevFootCS[0] = F[0];
	PrevFootCS[1] = F[1];
	bHavePrev = true;

	// stride matching: stretch each foot's reach from the pelvis along the travel by body speed / clip pace
	float Ratio = 1.f;
	if (In.StrideWeight > 0.01f && ClipPace > 60.f) Ratio = FMath::Clamp(Speed / ClipPace, 0.7f, 1.5f);
	SmoothedRatio = FMath::Lerp(SmoothedRatio, Ratio, 0.15f);
	StrideScale = FMath::Lerp(1.f, SmoothedRatio, In.StrideWeight);
	const float W = In.Weight;
	// (on his knee the legs are the kneel's: no foot is set on the ground a second time)
	if (In.Kneel.Weight > 0.5f || (W < 0.01f && FMath::IsNearlyEqual(StrideScale, 1.f, 0.01f) && In.StrideWeight < 0.01f && Lock[0] <= 0.f && Lock[1] <= 0.f))
	{
		for (int32 I = 0; I < 2; ++I)
		{
			FootHeight[I] = static_cast<float>(F[I].Z) * In.MeshScaleZ;
			FootWorld[I] = GetComponentTransform().TransformPosition(F[I]);
		}
		if (FMath::Abs(In.SpineTurn) > 0.1f || In.Grip > 0.01f || In.Upright > 0.1f || In.ArmsDown[0] > 0.01f || In.ArmsDown[1] > 0.01f || In.bFoldHands || Ride.Weight > 0.f || In.Carry[0] > 0.01f || In.Carry[1] > 0.01f || In.HeadWide < 0.999f || In.HeadSteady > 0.001f || SteadyHead.bLive)
		{
			if (In.Upright > 0.1f) ApplyUpright(CS, Bones);
			ApplyHeadSteady(CS, Bones);
			if (In.QaHeadPitch != 0.f || In.QaHeadYaw != 0.f) ApplyQaHead(CS, Bones);
			if (In.HeadWide < 0.999f) ApplyHeadWide(CS, Bones);
			if (FMath::Abs(In.SpineTurn) > 0.1f) ApplySpineTurn(CS, Bones);
			if (In.ArmsDown[0] > 0.01f || In.ArmsDown[1] > 0.01f) ApplyArmsDown(CS, Bones);
			if (Ride.Weight > 0.f || In.Carry[0] > 0.01f || In.Carry[1] > 0.01f) ApplyCarry(CS, Bones);
			if (In.Grip > 0.01f) ApplyGrip(CS, Bones);
			FoldHands(CS, Bones);
			FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(CS), Output.Pose);
		}
		return;
	}
	const FVector PelvisAt = CS.GetComponentSpaceTransform(Pelvis).GetLocation();
	FVector Target[2];
	for (int32 I = 0; I < 2; ++I)
	{
		const float Along = static_cast<float>(FVector::DotProduct((F[I] - PelvisAt) * FVector(1.f, 1.f, 0.f), Dir));
		Target[I] = F[I] + Dir * Along * (StrideScale - 1.f);
	}

	// foot lock (locomotion only): the lower foot, down near its rest height, holds the world spot it landed on until
	// the clip lifts it or the hold would stretch past 30 cm; the hold eases in and out over a few frames
	const FTransform& C2W = GetComponentTransform();
	for (int32 I = 0; I < 2; ++I)
	{
		const bool bDown = In.StrideWeight > 0.5f && I == Low && F[I].Z < 13.f;
		if (bDown && !bLocked[I])
		{
			bLocked[I] = true;
			LockWorld[I] = C2W.TransformPosition(Target[I]);
		}
		FVector Held = C2W.InverseTransformPosition(LockWorld[I]);
		if (bLocked[I] && (!bDown || FVector::Dist2D(Held, Target[I]) > 30.f)) bLocked[I] = false;
		Lock[I] = FMath::Clamp(Lock[I] + (bLocked[I] ? 0.35f : -0.25f), 0.f, 1.f);
		if (Lock[I] > 0.f)
		{
			Target[I].X = FMath::Lerp(Target[I].X, Held.X, Lock[I]);
			Target[I].Y = FMath::Lerp(Target[I].Y, Held.Y, Lock[I]);
		}
	}
	// the pelvis drops to the lower foot's ground (never rises: the knees bend for the higher one)
	const float Drop = (FMath::Min(0.f, FMath::Min(In.Ground[0], In.Ground[1])) - In.Crouch) * W;
	if (Drop < -0.1f)
	{
		FTransform P = CS.GetComponentSpaceTransform(Pelvis);
		P.AddToTranslation(FVector(0.f, 0.f, Drop));
		const FBoneTransform T[] = { FBoneTransform(Pelvis, P) };
		CS.SafeSetCSBoneTransforms(T);
	}
	for (int32 I = 0; I < 2; ++I)
	{
		// each foot keeps its height in the clip above its own ground
		Target[I].Z = F[I].Z + In.Ground[I] * W;
		FTransform A = CS.GetComponentSpaceTransform(Thigh[I]);
		FTransform B = CS.GetComponentSpaceTransform(Calf[I]);
		FTransform C = CS.GetComponentSpaceTransform(Foot[I]);
		// the knee stays in its plane: aim the pole through the knee, or forward when the leg is straight
		const FVector Mid = (A.GetLocation() + C.GetLocation()) * 0.5;
		FVector Bend = B.GetLocation() - Mid;
		if (Bend.SizeSquared() < 4.0) Bend = FVector(0.f, 1.f, 0.f); // the mannequin faces +Y in component space
		AnimationCore::SolveTwoBoneIK(A, B, C, B.GetLocation() + Bend.GetSafeNormal() * 40.0, Target[I], false, 1.0, 1.0);
		// the sole lies on the slope (up to 24 degrees), most when the foot is down
		const float Down = FMath::Clamp(1.f - (static_cast<float>(F[I].Z) - 8.f) / Planted, 0.f, 1.f);
		const FQuat Full = FQuat::FindBetweenNormals(FVector::UpVector, In.Normal[I].GetSafeNormal());
		const float Angle = FMath::Min(FMath::RadiansToDegrees(Full.GetAngle()), MaxTiltDeg) * W * Down;
		if (Angle > 0.1f) C.SetRotation(FQuat(Full.GetRotationAxis(), FMath::DegreesToRadians(Angle)) * C.GetRotation());
		const FBoneTransform T[] = { FBoneTransform(Thigh[I], A), FBoneTransform(Calf[I], B), FBoneTransform(Foot[I], C) };
		CS.SafeSetCSBoneTransforms(T);
	}
	for (int32 I = 0; I < 2; ++I)
	{
		const FVector After = CS.GetComponentSpaceTransform(Foot[I]).GetLocation();
		FootHeight[I] = static_cast<float>(After.Z - In.Ground[I] * W) * In.MeshScaleZ;
		FootWorld[I] = GetComponentTransform().TransformPosition(After);
	}
	if (In.Upright > 0.1f) ApplyUpright(CS, Bones);
	ApplyHeadSteady(CS, Bones);
	if (In.QaHeadPitch != 0.f || In.QaHeadYaw != 0.f) ApplyQaHead(CS, Bones);
	if (In.HeadWide < 0.999f) ApplyHeadWide(CS, Bones);
	if (FMath::Abs(In.SpineTurn) > 0.1f) ApplySpineTurn(CS, Bones);
	if (In.ArmsDown[0] > 0.01f || In.ArmsDown[1] > 0.01f) ApplyArmsDown(CS, Bones);
	if (Ride.Weight > 0.f || In.Carry[0] > 0.01f || In.Carry[1] > 0.01f) ApplyCarry(CS, Bones);
	if (In.Grip > 0.01f) ApplyGrip(CS, Bones);
	FoldHands(CS, Bones);
	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(CS), Output.Pose);
}

// Part 13: down on one knee (LGCore/LGKneel.h). The trunk, the head and the legs start from the skeleton's own standing pose and
// are set from there, so no clip's bent back comes through; arms and fingers stay what plays, and the wrists' own targets
// come after. The right knee and instep lie on the ground, the left foot stands flat, the head turns to what he looks at
void FLGAnimProxy::ApplyKneel(FPoseContext& Output)
{
	const FLGKneelPose& N = In.Kneel;
	const LGCore::Kneel::FNumbers Num;
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	const auto Index = [&](const TCHAR* Name)
	{
		const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(FName(Name));
		return MeshIndex == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
	};
	const FCompactPoseBoneIndex Pelvis = Index(TEXT("pelvis")), Head = Index(TEXT("head"));
	FCompactPoseBoneIndex Thigh[2], Calf[2], Foot[2];
	for (int32 I = 0; I < 2; ++I)
	{
		Thigh[I] = Index(*ThighBone[I].ToString());
		Calf[I] = Index(*CalfBone[I].ToString());
		Foot[I] = Index(*FootBone[I].ToString());
		if (!Thigh[I].IsValid() || !Calf[I].IsValid() || !Foot[I].IsValid()) return;
	}
	if (!Pelvis.IsValid() || !Head.IsValid()) return;
	const float W = FMath::Clamp(N.Weight, 0.f, 1.f);
	FCompactPose Was;
	if (W < 0.999f) Was.CopyBonesFrom(Output.Pose);
	static const TCHAR* Own[] = { TEXT("root"), TEXT("pelvis"), TEXT("spine_01"), TEXT("spine_02"), TEXT("spine_03"), TEXT("spine_04"), TEXT("spine_05"),
		TEXT("neck_01"), TEXT("neck_02"), TEXT("head"), TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), TEXT("ball_l"), TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), TEXT("ball_r") };
	for (const TCHAR* Name : Own)
		if (const FCompactPoseBoneIndex I = Index(Name); I.IsValid()) Output.Pose[I] = Bones.GetRefPoseTransform(I);
	FCSPose<FCompactPose> K;
	K.InitPose(Output.Pose);
	const auto Set = [&K](FCompactPoseBoneIndex I, const FTransform& T) { const FBoneTransform One[] = { FBoneTransform(I, T) }; K.SafeSetCSBoneTransforms(One); };
	const FVector X(1.f, 0.f, 0.f); // (he faces +Y: a turn about +X leans back, so forward and down are negative)
	// ---- as he stands: the bones' lengths, the ankle's height, how foot and head are turned
	FTransform P = K.GetComponentSpaceTransform(Pelvis);
	const FVector Hip0 = K.GetComponentSpaceTransform(Thigh[0]).GetLocation();
	const float ThighLong = static_cast<float>(FVector::Dist(Hip0, K.GetComponentSpaceTransform(Calf[0]).GetLocation()));
	const float ShinLong = static_cast<float>(FVector::Dist(K.GetComponentSpaceTransform(Calf[0]).GetLocation(), K.GetComponentSpaceTransform(Foot[0]).GetLocation()));
	const float AnkleUp = static_cast<float>(K.GetComponentSpaceTransform(Foot[0]).GetLocation().Z);
	const FQuat FootTurn[2] = { K.GetComponentSpaceTransform(Foot[0]).GetRotation(), K.GetComponentSpaceTransform(Foot[1]).GetRotation() };
	const FQuat HeadTurn = K.GetComponentSpaceTransform(Head).GetRotation();
	if (ThighLong < 1.f || ShinLong < 1.f) return;
	const LGCore::Kneel::FLegs L = LGCore::Kneel::Legs(ThighLong, ShinLong, AnkleUp, Num);
	// ---- the hips: down and a little forward, tipped by their share of the lean
	const FVector HipFromPelvis = Hip0 - P.GetLocation();
	const FQuat Tip(X, FMath::DegreesToRadians(-N.Lean * Num.PelvisShare));
	P.SetRotation((Tip * P.GetRotation()).GetNormalized());
	P.SetLocation(FVector(0.0, L.HipY, L.HipZ) - Tip.RotateVector(FVector(0.0, HipFromPelvis.Y, HipFromPelvis.Z)));
	Set(Pelvis, P);
	// ---- the legs: 0 the left, in front; 1 the right, down
	for (int32 I = 0; I < 2; ++I)
	{
		FTransform A = K.GetComponentSpaceTransform(Thigh[I]), B = K.GetComponentSpaceTransform(Calf[I]), C = K.GetComponentSpaceTransform(Foot[I]);
		const double Side = A.GetLocation().X >= 0.0 ? 1.0 : -1.0;
		const bool bFront = I == 0;
		const FVector Ankle = bFront ? FVector(A.GetLocation().X + Side * Num.FootOut, L.FrontAnkleY, L.FrontAnkleZ) : FVector(A.GetLocation().X + Side * Num.KneeOut, L.DownAnkleY, L.DownAnkleZ);
		const FVector Pole = bFront ? FVector(Ankle.X, L.FrontKneeY + 40.0, L.FrontKneeZ + 40.0) : FVector(Ankle.X, L.DownKneeY + 40.0, L.DownKneeZ - 40.0);
		AnimationCore::SolveTwoBoneIK(A, B, C, Pole, Ankle, false, 1.0, 1.0);
		// (the front sole flat on the ground as he stands on it; the other foot laid back, its instep down)
		C.SetRotation(bFront ? FootTurn[I] : (FQuat(X, FMath::DegreesToRadians(-165.f)) * FootTurn[I]).GetNormalized());
		const FBoneTransform Leg[] = { FBoneTransform(Thigh[I], A), FBoneTransform(Calf[I], B), FBoneTransform(Foot[I], C) };
		K.SafeSetCSBoneTransforms(Leg);
	}
	// ---- the back: the rest of the lean, a third in each bone; the chest breathes, and the neck gives it back so the eyes stay
	const float Each = -N.Lean * (1.f - Num.PelvisShare) / 3.f;
	int32 At = 0;
	for (const TCHAR* Name : { TEXT("spine_01"), TEXT("spine_02"), TEXT("spine_03") })
	{
		const FCompactPoseBoneIndex I = Index(Name);
		++At;
		if (!I.IsValid()) continue;
		FTransform T = K.GetComponentSpaceTransform(I);
		T.SetRotation((FQuat(X, FMath::DegreesToRadians(Each + (At == 3 ? N.Breath : 0.f))) * T.GetRotation()).GetNormalized());
		Set(I, T);
	}
	// ---- the head: to what he looks at, never further than a neck goes, and the nod on top
	const FTransform H = K.GetComponentSpaceTransform(Head);
	const FVector Looks = (H.GetRotation() * HeadTurn.Inverse()).RotateVector(FVector(0.f, 1.f, 0.f));
	const FVector EyesAt = H.GetLocation() + H.GetRotation().RotateVector(HeadTurn.UnrotateVector(FVector(0.f, 8.f, 8.f)));
	const FVector Wants = N.Eyes.IsNearlyZero() ? FVector(0.f, 1.f, 0.f) : (N.Eyes - EyesAt).GetSafeNormal();
	FQuat Turn = FQuat::FindBetweenNormals(Looks.GetSafeNormal(), Wants.IsNearlyZero() ? FVector(0.f, 1.f, 0.f) : Wants);
	if (Turn.GetAngle() > FMath::DegreesToRadians(Num.HeadMost)) Turn = FQuat(Turn.GetRotationAxis(), FMath::DegreesToRadians(Num.HeadMost));
	Turn = (FQuat(X, FMath::DegreesToRadians(-N.Nod - N.Breath)) * Turn).GetNormalized();
	TArray<FCompactPoseBoneIndex, TInlineAllocator<3>> Neck;
	for (const TCHAR* Name : { TEXT("neck_01"), TEXT("neck_02"), TEXT("head") })
		if (const FCompactPoseBoneIndex I = Index(Name); I.IsValid()) Neck.Add(I);
	for (int32 I = 0; I < Neck.Num(); ++I)
	{
		// (a bone takes the ones above it along: a quarter in each bone of the neck, the head takes what is left)
		FTransform T = K.GetComponentSpaceTransform(Neck[I]);
		const float Share = I == Neck.Num() - 1 ? 1.f - 0.25f * I : 0.25f;
		T.SetRotation((FQuat::Slerp(FQuat::Identity, Turn, Share) * T.GetRotation()).GetNormalized());
		Set(Neck[I], T);
	}
	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(K), Output.Pose);
	if (W < 0.999f)
	{
		for (const FCompactPoseBoneIndex I : Output.Pose.ForEachBoneIndex())
		{
			FTransform T = Was[I];
			T.BlendWith(Output.Pose[I], W);
			Output.Pose[I] = T;
		}
		Output.Pose.NormalizeRotations();
	}
}

void FLGAnimProxy::ApplyCarry(FCSPose<FCompactPose>& CS, const FBoneContainer& Bones)
{
	const auto Index = [&](const TCHAR* Name)
	{
		const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(FName(Name));
		return MeshIndex == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
	};
	for (int32 I = 0; I < 2; ++I)
	{
		const bool bRiding = In.Saddle.Weight > 0.f;
		const float W = bRiding ? In.Saddle.Weight : FMath::Clamp(In.Carry[I], 0.f, 1.f);
		const FVector Wrist = bRiding ? In.Saddle.Wrist[I] : In.CarryWrist[I];
		if (W <= 0.01f || Wrist.IsNearlyZero()) continue;
		const FCompactPoseBoneIndex Up = Index(I == 0 ? TEXT("upperarm_r") : TEXT("upperarm_l"));
		const FCompactPoseBoneIndex Lo = Index(I == 0 ? TEXT("lowerarm_r") : TEXT("lowerarm_l"));
		const FCompactPoseBoneIndex Hd = Index(I == 0 ? TEXT("hand_r") : TEXT("hand_l"));
		if (!Up.IsValid() || !Lo.IsValid() || !Hd.IsValid()) continue;
		FTransform A = CS.GetComponentSpaceTransform(Up), B = CS.GetComponentSpaceTransform(Lo), C = CS.GetComponentSpaceTransform(Hd);
		const FQuat Rel = B.GetRotation().Inverse() * C.GetRotation();
		const FVector Target = FMath::Lerp(C.GetLocation(), Wrist, W);
		AnimationCore::SolveTwoBoneIK(A, B, C, bRiding ? In.Saddle.Elbow[I] : In.CarryPole[I], Target, false, 1.0, 1.0);
		// (the hand keeps its turn on the forearm; the grip turns the fist onto its handle after)
		C.SetRotation((B.GetRotation() * Rel).GetNormalized());
		const FBoneTransform T[] = { FBoneTransform(Up, A), FBoneTransform(Lo, B), FBoneTransform(Hd, C) };
		CS.SafeSetCSBoneTransforms(T);
	}
}

void FLGAnimProxy::FoldHands(FCSPose<FCompactPose>& CS, const FBoneContainer& Bones)
{
	// the hands as posed (the gloves and the brands read these), then each hand drawn at a hundredth of its size: the
	// glove is the hand (a glove over the bare hand left skin showing round its palm at every size round 6 tried)
	bHandRecorded = false;
	for (int32 S = 0; S < 2; ++S)
		for (int32 K = 0; K < LGHands::Num; ++K)
		{
			const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(LGHands::Bone(S, K));
			if (MeshIndex == INDEX_NONE) return;
			const FCompactPoseBoneIndex I = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
			if (!I.IsValid()) return;
			HandCS[S][K] = CS.GetComponentSpaceTransform(I);
		}
	bHandRecorded = true;
	if (!In.bFoldHands) return;
	for (int32 S = 0; S < 2; ++S)
	{
		const FCompactPoseBoneIndex I = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Bones.GetPoseBoneIndexForBoneName(LGHands::Bone(S, 0))));
		FTransform T = CS.GetComponentSpaceTransform(I);
		T.SetScale3D(T.GetScale3D() * 0.01f);
		const FBoneTransform BT[] = { FBoneTransform(I, T) };
		CS.SafeSetCSBoneTransforms(BT);
	}
}

void FLGAnimProxy::ApplyArmsDown(FCSPose<FCompactPose>& CS, const FBoneContainer& Bones)
{
	const auto Index = [&](const TCHAR* Name)
	{
		const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(FName(Name));
		return MeshIndex == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
	};
	const FCompactPoseBoneIndex Pelvis = Index(TEXT("pelvis"));
	if (!Pelvis.IsValid()) return;
	const FVector PelvisAt = CS.GetComponentSpaceTransform(Pelvis).GetLocation();
	for (int32 I = 0; I < 2; ++I)
	{
		const float W = FMath::Clamp(In.ArmsDown[I], 0.f, 1.f);
		if (W <= 0.01f) continue;
		const FCompactPoseBoneIndex Up = Index(I == 0 ? TEXT("upperarm_r") : TEXT("upperarm_l"));
		const FCompactPoseBoneIndex Lo = Index(I == 0 ? TEXT("lowerarm_r") : TEXT("lowerarm_l"));
		const FCompactPoseBoneIndex Hd = Index(I == 0 ? TEXT("hand_r") : TEXT("hand_l"));
		if (!Up.IsValid() || !Lo.IsValid() || !Hd.IsValid()) continue;
		FTransform A = CS.GetComponentSpaceTransform(Up), B = CS.GetComponentSpaceTransform(Lo), C = CS.GetComponentSpaceTransform(Hd);
		const FVector S = A.GetLocation();
		const float Len = static_cast<float>(FVector::Dist(S, B.GetLocation()) + FVector::Dist(B.GetLocation(), C.GetLocation()));
		if (Len < 10.f) continue;
		// (the mannequin faces +Y in component space; this arm's outward side is where its shoulder stands from the pelvis)
		const float OutSign = S.X >= PelvisAt.X ? 1.f : -1.f;
		const FVector Out(OutSign, 0.f, 0.f), Fwd(0.f, 1.f, 0.f);
		// the wrist hangs nearly straight below the shoulder (the elbow a little bent), a touch forward and clear of the hip
		const FVector Want = S + FVector(0.f, 0.f, -0.9f * Len) + Fwd * (0.2f * Len) + Out * (0.1f * Len);
		const FVector Target = FMath::Lerp(C.GetLocation(), Want, W);
		const FVector Mid = (S + Target) * 0.5f;
		// the elbow bends back and a little out
		const FVector Pole = Mid - Fwd * 40.f + Out * 15.f;
		// (the hand keeps its turn on the forearm: left as it was, a hand raised at the chest hung with its fist sideways)
		const FQuat Rel = B.GetRotation().Inverse() * C.GetRotation();
		AnimationCore::SolveTwoBoneIK(A, B, C, Pole, Target, false, 1.0, 1.0);
		C.SetRotation(FQuat::Slerp(C.GetRotation(), (B.GetRotation() * Rel).GetNormalized(), W).GetNormalized());
		// the fist turned to hold its brand: the knuckle line (index to little finger) down the handle's line, the palm
		// toward the thigh (the grip's own turn is capped at 100 degrees; a hand hung from a raised pose needs more)
		const FCompactPoseBoneIndex I1 = Index(I == 0 ? TEXT("index_01_r") : TEXT("index_01_l")), P1 = Index(I == 0 ? TEXT("pinky_01_r") : TEXT("pinky_01_l"));
		if (I1.IsValid() && P1.IsValid() && !In.GripAxis[I].IsNearlyZero())
		{
			// (the knuckles where the old hand turn left them, carried to the new hand)
			const FTransform OldC = CS.GetComponentSpaceTransform(Hd);
			const FVector Pi0 = CS.GetComponentSpaceTransform(I1).GetLocation() - OldC.GetLocation(), Pp0 = CS.GetComponentSpaceTransform(P1).GetLocation() - OldC.GetLocation();
			const FQuat Moved = C.GetRotation() * OldC.GetRotation().Inverse();
			const FVector Pi = Moved.RotateVector(Pi0), Pp = Moved.RotateVector(Pp0);
			const FVector Axis = In.GripAxis[I].GetSafeNormal();
			const FQuat Align = FQuat::FindBetweenNormals((Pp - Pi).GetSafeNormal(), Axis);
			FVector Palm = FVector::CrossProduct((Align.RotateVector(Pi) + Align.RotateVector(Pp)) * 0.5f, Align.RotateVector(Pp - Pi)).GetSafeNormal();
			if (I == 0) Palm = -Palm;
			Palm *= In.GripPalmSign;
			const FVector WantPalm = (-Out - Axis * FVector::DotProduct(-Out, Axis)).GetSafeNormal();
			const FVector HavePalm = (Palm - Axis * FVector::DotProduct(Palm, Axis)).GetSafeNormal();
			FQuat Twist = FQuat::Identity;
			if (!WantPalm.IsNearlyZero() && !HavePalm.IsNearlyZero())
			{
				const float Ang = FMath::Atan2(static_cast<float>(FVector::DotProduct(FVector::CrossProduct(HavePalm, WantPalm), Axis)), static_cast<float>(FVector::DotProduct(HavePalm, WantPalm)));
				Twist = FQuat(Axis, Ang);
			}
			const FQuat Full = (Twist * Align).GetNormalized();
			C.SetRotation((FQuat::Slerp(FQuat::Identity, Full, W) * C.GetRotation()).GetNormalized());
		}
		const FBoneTransform T[] = { FBoneTransform(Up, A), FBoneTransform(Lo, B), FBoneTransform(Hd, C) };
		CS.SafeSetCSBoneTransforms(T);
	}
}

void FLGAnimProxy::ApplyUpright(FCSPose<FCompactPose>& CS, const FBoneContainer& Bones)
{
	// the mannequin faces +Y in component space: turning about +X carries what is above a bone back over it
	static const TPair<const TCHAR*, float> Chain[] = { { TEXT("spine_02"), 0.3f }, { TEXT("spine_03"), 0.35f }, { TEXT("neck_01"), 0.35f } };
	for (const TPair<const TCHAR*, float>& B : Chain)
	{
		const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(FName(B.Key));
		if (MeshIndex == INDEX_NONE) continue;
		const FCompactPoseBoneIndex I = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
		if (!I.IsValid()) continue;
		FTransform T = CS.GetComponentSpaceTransform(I);
		T.SetRotation(FQuat(FVector(1.f, 0.f, 0.f), FMath::DegreesToRadians(In.Upright * B.Value)) * T.GetRotation());
		const FBoneTransform BT[] = { FBoneTransform(I, T) };
		CS.SafeSetCSBoneTransforms(BT);
	}
}

void FLGAnimProxy::ApplySpineTurn(FCSPose<FCompactPose>& CS, const FBoneContainer& Bones)
{
	// about the body's own upright, a third in each bone of the back; what hangs on them goes along
	for (const TCHAR* Name : { TEXT("spine_01"), TEXT("spine_02"), TEXT("spine_03") })
	{
		const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(FName(Name));
		if (MeshIndex == INDEX_NONE) continue;
		const FCompactPoseBoneIndex I = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
		if (!I.IsValid()) continue;
		FTransform T = CS.GetComponentSpaceTransform(I);
		T.SetRotation(FQuat(FVector(0.f, 0.f, 1.f), FMath::DegreesToRadians(In.SpineTurn / 3.f)) * T.GetRotation());
		const FBoneTransform BT[] = { FBoneTransform(I, T) };
		CS.SafeSetCSBoneTransforms(BT);
	}
}

void FLGAnimProxy::ApplyQaHead(FCSPose<FCompactPose>& CS, const FBoneContainer& Bones)
{
	// the mannequin faces +Y in component space: about +X a positive turn leans back, so a nod down is negative; the
	// turn is about +Z. Shared as a neck does it: a quarter each in the two neck bones, half in the head
	static const TPair<const TCHAR*, float> Chain[] = { { TEXT("neck_01"), 0.25f }, { TEXT("neck_02"), 0.25f }, { TEXT("head"), 0.5f } };
	for (const TPair<const TCHAR*, float>& B : Chain)
	{
		const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(FName(B.Key));
		if (MeshIndex == INDEX_NONE) continue;
		const FCompactPoseBoneIndex I = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
		if (!I.IsValid()) continue;
		FTransform T = CS.GetComponentSpaceTransform(I);
		const FQuat Turn = FQuat(FVector(0.f, 0.f, 1.f), FMath::DegreesToRadians(In.QaHeadYaw * B.Value)) * FQuat(FVector(1.f, 0.f, 0.f), FMath::DegreesToRadians(-In.QaHeadPitch * B.Value));
		T.SetRotation(Turn * T.GetRotation());
		const FBoneTransform BT[] = { FBoneTransform(I, T) };
		CS.SafeSetCSBoneTransforms(BT);
	}
}

void FLGAnimProxy::ApplyHeadSteady(FCSPose<FCompactPose>& CS, const FBoneContainer& Bones)
{
	// The head as the clips have it this frame (component space, so it turns with his body at once), and a copy of it
	// that follows it slowly (HeadSteadyTau). The head drawn is HeadSteady of the way from the clip's to the copy, never
	// more than HeadSteadyMax from the clip's: a sudden turn of 16 degrees in one frame comes out at about half, a nod of
	// 18 degrees every stride at about half too, and a turn he holds is followed in full. The turn that takes the
	// clip's head there is shared as a neck does it: a quarter each in the two neck bones, half in the head. Nothing
	// below the neck is touched
	const int32 HeadMesh = Bones.GetPoseBoneIndexForBoneName(FName(TEXT("head")));
	const FCompactPoseBoneIndex Head = HeadMesh == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(HeadMesh));
	if (!Head.IsValid()) return;
	// (the numbers are LGCore::Steady's, which the tests run)
	const FQuat Raw = CS.GetComponentSpaceTransform(Head).GetRotation();
	const LGCore::Beard::Q4 T4 = LGCore::Steady::Step(SteadyHead, LGCore::Beard::Q4{ Raw.X, Raw.Y, Raw.Z, Raw.W }, In.HeadSteady, In.HeadSteadyTau, In.HeadSteadyMax, GetDeltaSeconds());
	if (!SteadyHead.bLive) return;
	const FQuat Turn = FQuat(T4.X, T4.Y, T4.Z, T4.W).GetNormalized();
	static const TPair<const TCHAR*, float> Chain[] = { { TEXT("neck_01"), 0.25f }, { TEXT("neck_02"), 0.25f }, { TEXT("head"), 0.5f } };
	for (const TPair<const TCHAR*, float>& B : Chain)
	{
		const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(FName(B.Key));
		if (MeshIndex == INDEX_NONE) continue;
		const FCompactPoseBoneIndex I = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
		if (!I.IsValid()) continue;
		FTransform T = CS.GetComponentSpaceTransform(I);
		T.SetRotation((FQuat::Slerp(FQuat::Identity, Turn, B.Value) * T.GetRotation()).GetNormalized());
		const FBoneTransform BT[] = { FBoneTransform(I, T) };
		CS.SafeSetCSBoneTransforms(BT);
	}
}

void FLGAnimProxy::ApplyHeadWide(FCSPose<FCompactPose>& CS, const FBoneContainer& Bones)
{
	// each bone's own X runs up the neck: its Y and Z, the width and depth, are scaled, a quarter of the way in neck_01,
	// half in neck_02, all of it in the head, parent first (a child is worked out again from its parent, so each is
	// given its own whole scale, not a share on top of its parent's)
	static const TPair<const TCHAR*, float> Chain[] = { { TEXT("neck_01"), 0.25f }, { TEXT("neck_02"), 0.5f }, { TEXT("head"), 1.f } };
	for (const TPair<const TCHAR*, float>& B : Chain)
	{
		const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(FName(B.Key));
		if (MeshIndex == INDEX_NONE) continue;
		const FCompactPoseBoneIndex I = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
		if (!I.IsValid()) continue;
		FTransform T = CS.GetComponentSpaceTransform(I);
		const float S = FMath::Lerp(1.f, FMath::Clamp(In.HeadWide, 0.8f, 1.f), B.Value);
		T.SetScale3D(FVector(1.0, S, S));
		const FBoneTransform BT[] = { FBoneTransform(I, T) };
		CS.SafeSetCSBoneTransforms(BT);
	}
}

void FLGAnimProxy::ApplyGrip(FCSPose<FCompactPose>& CS, const FBoneContainer& Bones)
{
	const auto Index = [&](const FString& Name)
	{
		const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(FName(*Name));
		return MeshIndex == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
	};
	static const TCHAR* Fingers[] = { TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky"), TEXT("thumb") };
	// degrees per joint at a full grip (01 knuckle, 02, 03); the thumb folds less
	static const float Bend[2][3] = { { 62.f, 78.f, 48.f }, { 18.f, 26.f, 20.f } };
	for (const TCHAR* Side : { TEXT("l"), TEXT("r") })
	{
		const FCompactPoseBoneIndex Hand = Index(FString::Printf(TEXT("hand_%s"), Side));
		const FCompactPoseBoneIndex Index1 = Index(FString::Printf(TEXT("index_01_%s"), Side));
		const FCompactPoseBoneIndex Pinky1 = Index(FString::Printf(TEXT("pinky_01_%s"), Side));
		if (!Hand.IsValid() || !Index1.IsValid() || !Pinky1.IsValid()) continue;
		// a carried brand's fist turns at the wrist so its knuckle line (index to little finger) runs down the handle
		const int32 HI = Side[0] == TEXT('r') ? 0 : 1;
		if (In.Saddle.Punch[HI] > 0.f)
		{
			// Aim the knuckles through the jaw, clear of the weapon grip axis.
			FTransform HT = CS.GetComponentSpaceTransform(Hand);
			const FVector Knuckles = (CS.GetComponentSpaceTransform(Index1).GetLocation() + CS.GetComponentSpaceTransform(Pinky1).GetLocation()) * 0.5;
			const FQuat Aim = FQuat::FindBetweenNormals((Knuckles - HT.GetLocation()).GetSafeNormal(), In.Saddle.PunchDirection);
			HT.SetRotation((FQuat::Slerp(FQuat::Identity, Aim, In.Saddle.Punch[HI]) * HT.GetRotation()).GetNormalized());
			const FBoneTransform BT[] = { FBoneTransform(Hand, HT) };
			CS.SafeSetCSBoneTransforms(BT);
		}
		else if (In.GripAxisWeight[HI] > 0.01f && In.Open[HI] < 0.99f)
		{
			const FVector Line = (CS.GetComponentSpaceTransform(Pinky1).GetLocation() - CS.GetComponentSpaceTransform(Index1).GetLocation()).GetSafeNormal();
			const FQuat Full = FQuat::FindBetweenNormals(Line, In.GripAxis[HI].GetSafeNormal());
			const float Angle = FMath::Min(Full.GetAngle(), FMath::DegreesToRadians(In.GripTurnMax)) * FMath::Clamp(In.GripAxisWeight[HI], 0.f, 1.f);
			if (Angle > 0.01f && !Full.GetRotationAxis().IsNearlyZero())
			{
				FTransform HT = CS.GetComponentSpaceTransform(Hand);
				HT.SetRotation(FQuat(Full.GetRotationAxis(), Angle) * HT.GetRotation());
				const FBoneTransform BT[] = { FBoneTransform(Hand, HT) };
				CS.SafeSetCSBoneTransforms(BT);
			}
		}
		// the palm's normal from the hand and the knuckle line; the two hands mirror each other
		const auto PalmOf = [&](FVector& OutAlong)
		{
			const FVector H = CS.GetComponentSpaceTransform(Hand).GetLocation();
			const FVector Pi = CS.GetComponentSpaceTransform(Index1).GetLocation(), Pp = CS.GetComponentSpaceTransform(Pinky1).GetLocation();
			OutAlong = ((Pi + Pp) * 0.5 - H).GetSafeNormal();
			FVector N = FVector::CrossProduct(OutAlong, Pp - Pi).GetSafeNormal();
			if (Side[0] == TEXT('r')) N = -N;
			return N * In.GripPalmSign;
		};
		FVector Along;
		FVector Palm = PalmOf(Along);
		// part 13: a hand held out ("Which hand?", "(line)"): the palm up and the fingers towards whoever is before him. Before, it kept the
		// resting curl of a hand that carries a blade, stood upright before his beard and closed thumb and first finger to a ring
		const float Open = FMath::Clamp(In.Open[HI], 0.f, 1.f);
		if (Open > 0.01f && !Along.IsNearlyZero() && !Palm.IsNearlyZero())
		{
			const FQuat Now = FRotationMatrix::MakeFromXZ(Along, Palm).ToQuat(), Held = FRotationMatrix::MakeFromXZ(In.OpenDir[HI].GetSafeNormal(), FVector::UpVector).ToQuat();
			FTransform HT = CS.GetComponentSpaceTransform(Hand);
			HT.SetRotation((FQuat::Slerp(FQuat::Identity, Held * Now.Inverse(), Open) * HT.GetRotation()).GetNormalized());
			const FBoneTransform BT[] = { FBoneTransform(Hand, HT) };
			CS.SafeSetCSBoneTransforms(BT);
			Palm = PalmOf(Along);
		}
		const float Curl = FMath::Lerp(In.Grip, 0.14f, Open); // (a tenth of a fist: no hand held out is flat as a board)
		for (int32 F = 0; F < 5; ++F)
		{
			const bool bThumb = F == 4;
			FCompactPoseBoneIndex J[3];
			for (int32 K = 0; K < 3; ++K) J[K] = Index(FString::Printf(TEXT("%s_0%d_%s"), Fingers[F], K + 1, Side));
			for (int32 K = 0; K < 3; ++K)
			{
				if (!J[K].IsValid()) break;
				// a carried brand's fist (grip over 0.8) starts from the fingers' bind pose, not the clip's: the idle and
				// walk clips splay the fingers back, and the curl on top of them left an open, spread hand
				if (const float Reset = FMath::Max(FMath::Clamp((In.Grip - 0.8f) / 0.4f, 0.f, 1.f) * In.GripFromBind, Open); Reset > 0.f)
				{
					const FCompactPoseBoneIndex Parent = Bones.GetParentBoneIndex(J[K]);
					if (Parent.IsValid())
					{
						FTransform R = CS.GetComponentSpaceTransform(J[K]);
						const FTransform Bind = Bones.GetRefPoseTransform(J[K]) * CS.GetComponentSpaceTransform(Parent);
						R.SetRotation(FQuat::Slerp(R.GetRotation(), Bind.GetRotation(), Reset).GetNormalized());
						const FBoneTransform RT[] = { FBoneTransform(J[K], R) };
						CS.SafeSetCSBoneTransforms(RT);
					}
				}
				FTransform T = CS.GetComponentSpaceTransform(J[K]);
				const FVector Tip = K < 2 && J[K + 1].IsValid() ? CS.GetComponentSpaceTransform(J[K + 1]).GetLocation() : T.GetLocation() + T.GetRotation().GetAxisX();
				const FVector Dir = (Tip - T.GetLocation()).GetSafeNormal();
				// curling turns the finger's direction toward the palm side
				const FVector Axis = FVector::CrossProduct(Dir, Palm).GetSafeNormal();
				if (Axis.IsNearlyZero()) continue;
				T.SetRotation(FQuat(Axis, FMath::DegreesToRadians(Bend[bThumb ? 1 : 0][K] * Curl)) * T.GetRotation());
				const FBoneTransform BT[] = { FBoneTransform(J[K], T) };
				CS.SafeSetCSBoneTransforms(BT);
			}
		}
	}
}
