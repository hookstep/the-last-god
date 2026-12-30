// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGFatherRuntime.h"

#include "LGPeopleStopRuntime.h"
#include "Animation/AnimSequenceBase.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/SkeletalMeshActor.h"
#include "BonePose.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "LGAnim.h"
#include "LGAudio.h"
#include "LGChapter.h"
#include "LGCharacter.h"
#include "LGEnemy.h"
#include "LGFX.h"
#include "LGFaceComponent.h"
#include "LGFootsteps.h"
#include "LGForgeRuntime.h"
#include "LGGameMode.h"
#include "LGLivingFireRuntime.h"
#include "LGTetherComponent.h"
#include "LGTutorial.h"
#include "LGTypes.h"
#include "LastGod.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/Paths.h"
#include "Sound/SoundWave.h"

namespace FR = LGCore::FatherRaid;

static TAutoConsoleVariable<int32> CVarFatherRaid(TEXT("lg.FatherRaid"), 1, TEXT("1.0.50, Chapter One: the father walks, takes a burning log and holds the lane to the houses in the first raid (LGCore/LGFatherRaid.h); 0: he stands by the well with his arms folded, as 1.0.49"), ECVF_Default);
static TAutoConsoleVariable<int32> CVarFatherStruck(TEXT("lg.FatherStruck"), 1, TEXT("1.0.50, Chapter One: a blow meant for his son catches the father in the first raid and he goes down where his scene finds him; 0: no blow does, he comes back when the raid is won and goes down by the well"), ECVF_Default);

static TAutoConsoleVariable<int32> CVarFatherSword(TEXT("lg.FatherSword"), 1, TEXT("1.0.50, Chapter One: the father has his sword and gives it to Arin on his words, Arin's hands empty until then, and it becomes the chains as the scene ends; 0: no sword is seen and Arin holds the chains all the while, as 1.0.49"), ECVF_Default);
static TAutoConsoleVariable<int32> CVarRaidersWait(TEXT("lg.RaidersWait"), 1, TEXT("1.0.50, Chapter One: the first raid's three raiders are not in the pictures of its scene and stand there from the first picture of play; 0: they stand in the scene like posts, as 1.0.49"), ECVF_Default);

namespace
{
	FR::V2 ToPlan(const FVector& P) { return { P.Y / 100.0, -P.X / 100.0 }; }
	FVector FromPlan(FR::V2 P, double Z) { FVector At = LG::FromJs(P.X, 0.0, P.Z); At.Z = Z; return At; }

	FCompactPoseBoneIndex FatherBone(const FBoneContainer& Bones, FName Name)
	{
		const int32 Mesh = Bones.GetPoseBoneIndexForBoneName(Name);
		return Mesh == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Mesh));
	}

	// ---- the hand, as its own bones say it, in the hand bone's frame: along the knuckles to the thumb's side, out of the palm,
	// to the fingers, the middle of what a closed fist holds; and that fist (one hinge a finger, bent from the body's own rest)
	struct FFatherHand
	{
		bool bOk = false;
		FVector Thumbward = FVector::ForwardVector, Palm = FVector::UpVector, Fingers = FVector::RightVector, Middle = FVector::ZeroVector;
		FVector Glove = FVector::ZeroVector; // the middle of what Arin's glove holds when it is closed, in the body's centimetres
		TArray<FLGFistJoint> Fist;
	};

	FTransform BoneAtRest(const FReferenceSkeleton& Ref, int32 BoneIndex)
	{
		FTransform T = FTransform::Identity;
		for (int32 B = BoneIndex; B != INDEX_NONE; B = Ref.GetParentIndex(B)) T = T * Ref.GetRefBonePose()[B];
		return T;
	}

	FFatherHand HandOf(const USkeletalMesh* Mesh, const TCHAR* Side)
	{
		FFatherHand H;
		if (!Mesh) return H;
		const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
		const auto Find = [&Ref, Side](const TCHAR* Name) { return Ref.FindBoneIndex(FName(*FString::Printf(TEXT("%s_%s"), Name, Side))); };
		const int32 Wrist = Find(TEXT("hand")), Index = Find(TEXT("index_01")), Pinky = Find(TEXT("pinky_01")), Thumb = Find(TEXT("thumb_01"));
		if (Wrist == INDEX_NONE || Index == INDEX_NONE || Pinky == INDEX_NONE || Thumb == INDEX_NONE) return H;
		const FTransform W = BoneAtRest(Ref, Wrist);
		const auto In = [&Ref, &W](int32 B) { return W.InverseTransformPosition(BoneAtRest(Ref, B).GetLocation()); };
		const FVector I = In(Index), P = In(Pinky), Knuckles = (I + P) * 0.5;
		H.Thumbward = (I - P).GetSafeNormal();
		H.Palm = FVector::CrossProduct(Knuckles, P - I).GetSafeNormal();
		if (FVector::DotProduct(H.Palm, In(Thumb) - Knuckles * 0.5) < 0.0) H.Palm = -H.Palm;
		H.Fingers = Knuckles.GetSafeNormal();
		H.Middle = Knuckles * 0.86 + H.Palm * 1.9;
		// (LGTetherComponent.cpp, PlaceFists: 1 cm past the knuckles and 2.2 cm in toward the palm, for a hand with 8.8 cm to them)
		H.Glove = (Knuckles * (9.8 / 8.8) + H.Palm * (2.2 / 8.8 * Knuckles.Size())) * W.GetScale3D();
		static const TCHAR* const Names[] = { TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky"), TEXT("thumb") };
		static const double Bend[2][3] = { { 60.0, 70.0, 45.0 }, { 12.0, 28.0, 28.0 } };
		for (int32 F = 0; F < 5; ++F)
		{
			const bool bThumb = F == 4;
			int32 J[3];
			FTransform Rest[3];
			bool bAll = true;
			for (int32 K = 0; K < 3; ++K)
			{
				J[K] = Find(*FString::Printf(TEXT("%s_0%d"), Names[F], K + 1));
				if (J[K] == INDEX_NONE) { bAll = false; break; }
				Rest[K] = BoneAtRest(Ref, J[K]);
			}
			if (!bAll) continue;
			// (the thumb comes over what the fingers hold)
			const FVector Way = (Rest[1].GetLocation() - Rest[0].GetLocation()).GetSafeNormal();
			const FVector To = bThumb ? W.TransformPosition(Knuckles + H.Palm * 5.2 + H.Thumbward * 1.5) - Rest[0].GetLocation() : W.TransformVectorNoScale(H.Palm);
			const FVector Hinge = FVector::CrossProduct(Way, To).GetSafeNormal();
			FQuat Above = BoneAtRest(Ref, Ref.GetParentIndex(J[0])).GetRotation();
			double Sum = 0.0;
			for (int32 K = 0; K < 3; ++K)
			{
				Sum += Bend[bThumb ? 1 : 0][K];
				const FQuat Bent = FQuat(Hinge, FMath::DegreesToRadians(Sum)) * Rest[K].GetRotation();
				H.Fist.Add({ Ref.GetBoneName(J[K]), (Above.Inverse() * Bent).GetNormalized() });
				Above = Bent;
			}
		}
		H.bOk = true;
		return H;
	}

	// where a thing is when its own Axis points along ToAxis, its own Side as near to ToSide as it can, and its own point Grip at At
	FTransform HeldSo(const FVector& Axis, const FVector& Side, const FVector& Grip, const FVector& ToAxis, const FVector& ToSide, const FVector& At)
	{
		const FQuat From = FRotationMatrix::MakeFromXZ(Axis, Side).ToQuat(), To = FRotationMatrix::MakeFromXZ(ToAxis, ToSide).ToQuat();
		const FQuat R = (To * From.Inverse()).GetNormalized();
		return FTransform(R, At - R.RotateVector(Grip));
	}

	// ---- the log: a scanned branch, 77 cm long and charred; measured in the mesh's own frame (cm): the place his hand holds, 17 cm
	// from its thin end, the way from there to the thick end, and that end, where it burns
	const FVector LogGripAt(35.6, -22.0, 6.1), LogAxis = FVector(2.4, 52.0, -1.6).GetSafeNormal(), LogSide(0.0, 0.0, 1.0), LogEnd(38.0, 34.0, 5.7);
	constexpr float GrabFor = 0.18f, FlameOut = 0.8f;
	// the sword gone up in the fire from its point to the hilt (seconds), and the tongues it burns with: how far along it each one
	// stands (cm; 0 his left hand, below 0 his right), how high it burns (cm) and its colour
	constexpr float BurnFor = 0.42f;
	using EFlame = LGCore::LivingFire::EFlame;
	struct FGiftTongue { float Along, Tall; EFlame Colour; };
	const FGiftTongue Tongues[] = {
		{ 14.f, 26.f, EFlame::Red }, { 26.f, 34.f, EFlame::Body }, { 40.f, 38.f, EFlame::Red }, { 50.f, 26.f, EFlame::Heart }, { 62.f, 32.f, EFlame::Body }, { 76.f, 24.f, EFlame::Red },
		{ 0.f, 26.f, EFlame::Body }, { -1.f, 26.f, EFlame::Body } };
	// the burning end of his branch: where each tongue stands (the branch's own frame, cm), how high it burns and its colour (the
	// lamp's own one is cream in the open)
	struct FLogTongue { FVector On; float Tall; EFlame Colour; };
	const FLogTongue LogTongues[] = {
		{ FVector(37.2, 33.0, 8.0), 42.f, EFlame::Body }, { FVector(38.0, 26.5, 7.0), 27.f, EFlame::Red }, { FVector(39.8, 38.5, 7.0), 31.f, EFlame::Red },
		{ FVector(38.6, 36.0, 7.5), 24.f, EFlame::Heart }, { FVector(36.6, 29.5, 7.5), 18.f, EFlame::Heart } };
	// how broad the tongues' cards are for their height (ULGLivingFire::Tongue). The sword's stand in a row and are broad enough to run together
	constexpr float LogBroad = 0.62f, GiftBroad = 0.95f;
	// the hand that holds nothing is as open as a hand at rest, not stretched out flat (a share of the closed one)
	constexpr float LooseHand = 0.3f;
	const FName WaitsUnseen(TEXT("LGWaitsUnseen"));

	template <class T> T* FatherAsset(const TCHAR* Path) { return LoadObject<T>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet); }

	// a thing he holds: drawn, never hit, and nothing the lens takes for a wall (LGSolid and the scenes' lens look at parts
	// without collision only)
	void FatherProp(UStaticMeshComponent* C, UStaticMesh* Mesh, const USkeletalMeshComponent* Body)
	{
		C->SetStaticMesh(Mesh);
		C->SetMobility(EComponentMobility::Movable);
		C->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		C->SetCollisionResponseToAllChannels(ECR_Ignore);
		C->SetGenerateOverlapEvents(false);
		C->SetCanEverAffectNavigation(false);
		if (Body) C->LightingChannels = Body->LightingChannels;
	}

	// the sword's two metals. Its own in the project (MI_SwordSteel, MI_SwordIron) have lost the material they were made from, and
	// the engine's grey checker was drawn on the blade; it wears the metals of the chains it becomes: the bright steel of their
	// edge without its glow, and the dark iron of their cuffs. Gives back the blade's, which can glow
	UMaterialInstanceDynamic* ForgeSword(UStaticMeshComponent* S)
	{
		UMaterialInterface* Edge = FatherAsset<UMaterialInterface>(TEXT("/Game/Tethers/V2/MI_TetherV2_Edge.MI_TetherV2_Edge"));
		UMaterialInterface* Iron = FatherAsset<UMaterialInterface>(TEXT("/Game/Tethers/V2/MI_TetherV2_Iron.MI_TetherV2_Iron"));
		const int32 Blade = S->GetMaterialIndex(TEXT("Steel")), Guard = S->GetMaterialIndex(TEXT("Iron"));
		if (Iron && Guard != INDEX_NONE) S->SetMaterial(Guard, Iron);
		UMaterialInstanceDynamic* Steel = Edge && Blade != INDEX_NONE ? UMaterialInstanceDynamic::Create(Edge, S) : nullptr;
		if (!Steel) { UE_LOG(LogLastGod, Warning, TEXT("Father: no steel for the sword (blade %d, guard %d)"), Blade, Guard); return nullptr; }
		Steel->SetVectorParameterValue(TEXT("Tone"), FLinearColor(0.40f, 0.42f, 0.46f));
		Steel->SetVectorParameterValue(TEXT("Sheen"), FLinearColor(0.62f, 0.70f, 0.80f));
		Steel->SetScalarParameterValue(TEXT("SelfLit"), 0.16f);
		Steel->SetScalarParameterValue(TEXT("GlowRest"), 0.f);
		S->SetMaterial(Blade, Steel);
		return Steel;
	}
}

// ---------------------------------------------------------------- the anim instance
void ULGFatherAnim::Setup(const TArray<TObjectPtr<UAnimSequenceBase>>& InClips, const TArray<FLGFistJoint>& Joints, const TArray<FLGFistJoint>& Free)
{
	Clips = InClips;
	FLGFatherProxy& Proxy = GetProxyOnGameThread<FLGFatherProxy>();
	Proxy.Joints = Joints;
	Proxy.Free = Free;
	Proxy.Num = 0;
}

void ULGFatherAnim::Show(const FR::FPlan& Plan, float HeadShare, float Fist)
{
	FR::FShow S[FR::MaxShow];
	const int Num = Plan.Show(S);
	FLGFatherProxy& Proxy = GetProxyOnGameThread<FLGFatherProxy>();
	Proxy.Num = 0;
	const auto Fill = [this](FLGFatherProxy::FLay& L, FR::EClip Which, double At, double Share)
	{
		const int32 C = static_cast<int32>(Which);
		L.Clip = Clips.IsValidIndex(C) ? Clips[C].Get() : nullptr;
		if (!L.Clip) return false;
		// (the plan counts in the clip's length as it was measured; the asset may be a frame longer or shorter)
		const float Len = L.Clip->GetPlayLength();
		L.At = FMath::Clamp(static_cast<float>(At / FR::ClipOf(Which).Seconds) * Len, 0.f, Len);
		L.Share = static_cast<float>(Share);
		return true;
	};
	for (int I = 0; I < Num; ++I)
		if (Fill(Proxy.Lay[Proxy.Num], S[I].Clip, S[I].At, S[I].Share)) ++Proxy.Num;
	Fill(Proxy.Arm, FR::EClip::Offer, Plan.HeldAt, Plan.HeldOut());
	Proxy.HeadYaw = static_cast<float>(Plan.HeadYaw) * HeadShare;
	Proxy.Fist = Fist;
	// (where his hands meet the snow, the clips have them)
	Proxy.Loose = LooseHand * FMath::Clamp(1.f - static_cast<float>(Plan.WeightOf(FR::EClip::Fall) + Plan.WeightOf(FR::EClip::Prop)), 0.f, 1.f);
}

void ULGFatherAnim::Hold(const UAnimSequenceBase* Clip, float At)
{
	if (!Clip) return;
	FLGFatherProxy& Proxy = GetProxyOnGameThread<FLGFatherProxy>();
	Proxy.Lay[0].Clip = Clip;
	Proxy.Lay[0].At = FMath::Clamp(At, 0.f, Clip->GetPlayLength());
	Proxy.Lay[0].Share = 1.f;
	Proxy.Num = 1;
	Proxy.Arm.Share = 0.f;
	Proxy.HeadYaw = 0.f;
}

bool FLGFatherProxy::Evaluate(FPoseContext& Output)
{
	Output.ResetToRefPose();
	if (Num <= 0 || !Lay[0].Clip) return true;
	{
		FAnimationPoseData First(Output);
		Lay[0].Clip->GetAnimationPose(First, FAnimExtractContext(static_cast<double>(Lay[0].At)));
	}
	for (int32 K = 1; K < Num; ++K)
	{
		if (!Lay[K].Clip || Lay[K].Share <= 0.001f) continue;
		FPoseContext Over(Output);
		Over.ResetToRefPose();
		FAnimationPoseData Next(Over);
		Lay[K].Clip->GetAnimationPose(Next, FAnimExtractContext(static_cast<double>(Lay[K].At)));
		for (const FCompactPoseBoneIndex I : Output.Pose.ForEachBoneIndex()) Output.Pose[I].BlendWith(Over.Pose[I], FMath::Min(1.f, Lay[K].Share));
	}
	Output.Pose.NormalizeRotations();
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	if (Arm.Clip && Arm.Share > 0.001f)
	{
		// the sword held out: his right arm from the collar bone to the fingers; his legs, his back and his head stay in the walk
		FPoseContext Over(Output);
		Over.ResetToRefPose();
		FAnimationPoseData Out(Over);
		Arm.Clip->GetAnimationPose(Out, FAnimExtractContext(static_cast<double>(Arm.At)));
		const FCompactPoseBoneIndex Collar = FatherBone(Bones, TEXT("clavicle_r"));
		if (Collar.IsValid())
			for (const FCompactPoseBoneIndex I : Output.Pose.ForEachBoneIndex())
				if (I == Collar || Bones.BoneIsChildOf(I, Collar)) Output.Pose[I].BlendWith(Over.Pose[I], FMath::Min(1.f, Arm.Share));
		Output.Pose.NormalizeRotations();
	}
	const auto Close = [&Output, &Bones](const TArray<FLGFistJoint>& Hand, float Share)
	{
		if (Share <= 0.001f) return;
		for (const FLGFistJoint& J : Hand)
		{
			const FCompactPoseBoneIndex I = FatherBone(Bones, J.Bone);
			if (I.IsValid()) Output.Pose[I].SetRotation(FQuat::Slerp(Output.Pose[I].GetRotation(), J.Turn, FMath::Min(1.f, Share)).GetNormalized());
		}
	};
	// the clips have carried his finger bones to the back of his wrist (measured the knuckles 5 cm from it, on the body
	// they are 9): his hand stood up like a waving one and the sword hung under it. Both hands are the body's own from the wrist on,
	// and close from there
	for (const TCHAR* Side : { TEXT("hand_r"), TEXT("hand_l") })
	{
		const FCompactPoseBoneIndex Wrist = FatherBone(Bones, Side);
		if (!Wrist.IsValid()) continue;
		for (const FCompactPoseBoneIndex I : Output.Pose.ForEachBoneIndex())
			if (I != Wrist && Bones.BoneIsChildOf(I, Wrist)) Output.Pose[I] = Output.Pose.GetRefPose(I);
	}
	Close(Joints, FMath::Max(Fist, Loose));
	Close(Free, Loose);
	if (FMath::Abs(HeadYaw) > 0.05f)
	{
		// (as the scene people's: a quarter of the turn in each neck bone, half in the head; the body looks along +Y)
		FCSPose<FCompactPose> CS;
		CS.InitPose(Output.Pose);
		static const TPair<const TCHAR*, float> Chain[] = { { TEXT("neck_01"), 0.25f }, { TEXT("neck_02"), 0.25f }, { TEXT("head"), 0.5f } };
		for (const TPair<const TCHAR*, float>& B : Chain)
		{
			const FCompactPoseBoneIndex I = FatherBone(Bones, FName(B.Key));
			if (!I.IsValid()) continue;
			FTransform T = CS.GetComponentSpaceTransform(I);
			T.SetRotation((FQuat(FVector(0.f, 0.f, 1.f), FMath::DegreesToRadians(HeadYaw * B.Value)) * T.GetRotation()).GetNormalized());
			const FBoneTransform BT[] = { FBoneTransform(I, T) };
			CS.SafeSetCSBoneTransforms(BT);
		}
		FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(CS), Output.Pose);
	}
	return true;
}

// ---------------------------------------------------------------- his body
ULGFatherBody::ULGFatherBody()
{
	PrimaryComponentTick.bCanEverTick = false; // (the game mode ticks him with the chapter)
}

ULGFatherBody* ULGFatherBody::Take(ASkeletalMeshActor* Father)
{
	USkeletalMeshComponent* C = Father ? Father->GetSkeletalMeshComponent() : nullptr;
	if (!C) return nullptr;
	if (ULGFatherBody* Have = Father->FindComponentByClass<ULGFatherBody>()) return Have;
	TArray<TObjectPtr<UAnimSequenceBase>> Loaded;
	for (int I = 0; I < static_cast<int>(FR::EClip::Count); ++I)
	{
		const FString Path = UTF8_TO_TCHAR(FR::ClipOf(static_cast<FR::EClip>(I)).Path);
		UAnimSequenceBase* A = FatherAsset<UAnimSequenceBase>(*FString::Printf(TEXT("/Game/Characters/Anims/%s.%s"), *Path, *FPaths::GetBaseFilename(Path)));
		if (!A || A->GetPlayLength() <= 0.f)
		{
			UE_LOG(LogLastGod, Warning, TEXT("Father: no clip %s, he stays as the map has him"), *Path);
			return nullptr;
		}
		Loaded.Add(A);
	}
	const FFatherHand Right = HandOf(C->GetSkeletalMeshAsset(), TEXT("r")), Left = HandOf(C->GetSkeletalMeshAsset(), TEXT("l"));
	if (!Right.bOk)
	{
		UE_LOG(LogLastGod, Warning, TEXT("Father: %s has no hand to hold anything with, he stays as the map has him"), *GetNameSafe(C->GetSkeletalMeshAsset()));
		return nullptr;
	}
	ULGFatherBody* B = NewObject<ULGFatherBody>(Father, TEXT("FatherBody"));
	B->Body = C;
	B->Clips = MoveTemp(Loaded);
	B->Joints = Right.Fist;
	B->Free = Left.Fist;
	B->GroundZ = static_cast<float>(Father->GetActorLocation().Z);
	B->BuildSword();
	if (B->Sword) B->Sword->SetRelativeTransform(HeldSo(FVector(1.0, 0.0, 0.0), FVector(0.0, 0.0, 1.0), FVector::ZeroVector, Right.Thumbward, Right.Fingers, Right.Middle));
	B->LogGrip = HeldSo(LogAxis, LogSide, LogGripAt, Right.Thumbward, Right.Fingers, Right.Middle);
	B->RegisterComponent();
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision); // (the lens, the raiders and their blades pass him as they did; Arin stops at him, LGPeopleStopRuntime.h)
	ULGPeopleStop::Name(Father, TEXT("the father"));
	// (a scene can cut to him: his pose is this frame's then too)
	C->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	B->BuildLog();
	UE_LOG(LogLastGod, Log, TEXT("Father: %s is his body, %d clips, %d finger joints, a log %s"), *Father->GetName(), B->Clips.Num(), B->Joints.Num(), B->Log ? TEXT("in the fire") : TEXT("missing"));
	return B;
}

bool ULGFatherBody::Install()
{
	if (!Body) return false;
	Body->SetAnimInstanceClass(ULGFatherAnim::StaticClass());
	ULGFatherAnim* Anim = Cast<ULGFatherAnim>(Body->GetAnimInstance());
	if (!Anim) return false;
	Anim->Setup(Clips, Joints, Free);
	return true;
}

void ULGFatherBody::Start(FR::EStart How, const FVector& Arin)
{
	Plan.Start(How, ToPlan(Arin));
	bHandedOver = bBreathes = false;
	LastAct = Plan.Act;
	RaidFor = StillMost = 0.f;
	Fist = Plan.bLog || HoldsSword() ? 1.f : 0.f;
	if (Sword) Sword->SetVisibility(Plan.bSword);
	if (!Install()) return;
	Place(true, 0.f, {});
	if (Log)
	{
		LogFire = 1.f;
		Log->SetVisibility(How != FR::EStart::Lying, true); // (a save from after the raid: he has dropped it long since)
		if (Plan.bLog) HoldLog(true);
		else
		{
			LogIs = ELog::InFire;
			Log->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
			Log->SetWorldTransform(LogAtRest());
		}
	}
	if (ULGFatherAnim* Anim = Cast<ULGFatherAnim>(Body->GetAnimInstance())) Anim->Show(Plan, 1.f, Fist);
	Body->TickAnimation(0.f, false);
	Body->RefreshBoneTransforms();
	UE_LOG(LogLastGod, Log, TEXT("Father: starts to %s at JS (%.2f, %.2f), ground %.1f cm"), UTF8_TO_TCHAR(FR::NameOf(Plan.Act)), Plan.At.X, Plan.At.Z, GroundZ);
}

bool ULGFatherBody::Ground(const FVector& At, const TArray<AActor*>& Others, float& OutZ) const
{
	// (the ground's own channel, as Arin and the raiders are set on it; never a man, a crate or a stone: no step he takes is
	// higher than a third of a metre)
	const UWorld* W = GetWorld();
	if (!W) return false;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LGFatherGround), true, GetOwner());
	for (const AActor* O : Others) if (O) Q.AddIgnoredActor(O);
	for (const ECollisionChannel Channel : { ECC_WorldStatic, ECC_Visibility })
	{
		FHitResult Hit;
		if (W->LineTraceSingleByChannel(Hit, At + FVector(0.f, 0.f, 100.f), At - FVector(0.f, 0.f, 150.f), Channel, Q) && FMath::Abs(Hit.ImpactPoint.Z - At.Z) < 35.0)
		{
			OutZ = static_cast<float>(Hit.ImpactPoint.Z);
			return true;
		}
	}
	return false;
}

void ULGFatherBody::Place(bool bCut, float Dt, const TArray<AActor*>& Others)
{
	float Z = GroundZ;
	if (Ground(FromPlan(Plan.At, GroundZ), Others, Z)) GroundZ = bCut ? Z : FMath::FInterpTo(GroundZ, Z, Dt, 14.f);
	GetOwner()->SetActorLocationAndRotation(FromPlan(Plan.At, GroundZ), FRotator(0.f, static_cast<float>(Plan.Yaw), 0.f), false, nullptr, bCut ? ETeleportType::TeleportPhysics : ETeleportType::None);
}

void ULGFatherBody::Step(const FR::FWorld& World, const TArray<AActor*>& Others, bool bQuiet)
{
	if (bHandedOver || !Body) return;
	const float Dt = static_cast<float>(World.Dt);
	Plan.Step(World);
	Place(World.bCut || Plan.Now.bPlaced, Dt, Others);
	if (World.bCut && LogIs == ELog::InFire && Log) Log->SetWorldTransform(LogAtRest());
	if (World.bRaid)
	{
		RaidFor += Dt;
		StillMost = FMath::Max(StillMost, static_cast<float>(Plan.StillFor()));
	}
	if (Plan.Act != LastAct)
	{
		LastAct = Plan.Act;
		UE_LOG(LogLastGod, Log, TEXT("Father: %s at JS (%.2f, %.2f), %.1f s into the raid, never still for more than %.2f s of it"), UTF8_TO_TCHAR(FR::NameOf(Plan.Act)), Plan.At.X, Plan.At.Z, RaidFor, StillMost);
	}
	if (Plan.Now.bHit) ULGFaceComponent::Event(GetOwner(), LGCore::Face::EEvent::Hit); // (his face shows it)
	if (Plan.Now.bGrab) HoldLog(false);
	if (Plan.Now.bDrop) DropLog();
	TickLog(Dt);
	if (Sword) Sword->SetVisibility(Plan.bSword);
	Fist = FMath::FInterpConstantTo(Fist, Plan.bLog || HoldsSword() ? 1.f : 0.f, Dt, 8.f);
	if (ULGFatherAnim* Anim = Cast<ULGFatherAnim>(Body->GetAnimInstance()))
	{
		Anim->Show(Plan, 1.f, Fist);
		if (Plan.Act == FR::EAct::Forge && World.ForgeTime >= 0.0 && Forge) Anim->Hold(Forge->FatherClip(), static_cast<float>(World.ForgeTime - LGCore::Forge::Begins));
	}
	Sounds(bQuiet);
}

void ULGFatherBody::HandOver()
{
	if (bHandedOver) return;
	if (Sword) Sword->SetVisibility(false);
	if (LogIs == ELog::InHand) DropLog();
	if (LogIs == ELog::Falls) { LogT = LogFallFor; LogFire = 0.f; TickLog(0.f); }
	// (the game mode lays him as he is turned: LayFather keeps his yaw)
	GetOwner()->SetActorRotation(FRotator(0.f, static_cast<float>(FR::FallYaw), 0.f), ETeleportType::TeleportPhysics);
	bHandedOver = true;
	bBreathes = false;
	// (a raid won far up the lane: his strength has left him short of the well, and the scene's first cut lays him by it as it sets Arin beside him)
	UE_LOG(LogLastGod, Log, TEXT("Father: his scene begins, he %s, %.1f m from where its first cut lays him (%s)"), HasFallen() ? TEXT("lies") : TEXT("was still on his feet"), FMath::Sqrt(FMath::Square(Plan.At.X - FR::FallAt.X) + FMath::Square(Plan.At.Z - FR::FallAt.Z)), UTF8_TO_TCHAR(FR::NameOf(Plan.Act)));
}

void ULGFatherBody::Breathe(float Dt)
{
	if (!bHandedOver || !Body) return;
	const bool bFirst = !bBreathes;
	if (bFirst)
	{
		// (LayFather holds the get-up clip on one picture: the same picture here, with his breath in it)
		Plan.Start(FR::EStart::Lying);
		if (!Install()) { Body = nullptr; return; }
		bBreathes = true;
	}
	FR::FWorld W;
	W.Dt = Dt;
	W.bWon = true;
	Plan.Step(W);
	// (his head as he lies: his scene's lenses are set on his face)
	if (ULGFatherAnim* Anim = Cast<ULGFatherAnim>(Body->GetAnimInstance())) Anim->Show(Plan, 0.f, 0.f);
	if (!bFirst) return;
	// (his new anim instance has shown nothing yet and his body has ticked already in this frame: without this he would stand
	// upright with his arms out in the first picture of his own scene)
	Body->TickAnimation(0.f, false);
	Body->RefreshBoneTransforms();
}

bool ULGFatherBody::Carry(const UAnimSequenceBase* Clip, float At)
{
	ULGFatherAnim* Anim = bBreathes && Body ? Cast<ULGFatherAnim>(Body->GetAnimInstance()) : nullptr;
	if (Anim) Anim->Hold(Clip, At);
	return Anim != nullptr;
}

void ULGFatherBody::Rest(const AActor* Father)
{
	if (!Father) return;
	for (UActorComponent* C : Father->GetComponents())
		if (C) C->SetComponentTickEnabled(false);
}

void ULGFatherBody::Sounds(bool bQuiet)
{
	const FR::FNow& N = Plan.Now;
	if (bQuiet) return;
	UWorld* W = GetWorld();
	const FVector Feet = GetOwner()->GetActorLocation();
	const FVector Hand = Body->GetSocketLocation(TEXT("hand_r"));
	if (N.bFoot) LGAudio::Event(this, FName(*(TEXT("foestep.") + LGFootsteps::SurfaceAt(W, Feet + FVector(0.f, 0.f, 10.f), GetOwner()).ToString())), Feet, 0.6f, TEXT("father"));
	if (N.bGrab) LGAudio::Play(this, Hand, { TEXT("fire_surge_0"), TEXT("fire_surge_1") }, 0.3f, 1.f);
	if (N.bSwing)
	{
		LGAudio::Event(this, TEXT("swing.heavy"), Hand, 0.7f, TEXT("father"));
		LGAudio::Play(this, Hand, { TEXT("fire_surge_0"), TEXT("fire_surge_1") }, 0.22f, 2.f);
	}
	if (N.bHit)
	{
		// (the blow comes from where he turns to: the raider in front of him)
		const FVector Chest = Feet + FVector(0.f, 0.f, 125.f), From = LG::FromJs(FMath::Cos(FMath::DegreesToRadians(Plan.Yaw)), 0.0, FMath::Sin(FMath::DegreesToRadians(Plan.Yaw))).GetSafeNormal();
		LGAudio::Event(this, TEXT("hit.flesh"), Chest, 0.9f, TEXT("father"));
		if (ULGFXSubsystem* FX = W ? W->GetSubsystem<ULGFXSubsystem>() : nullptr) FX->SpawnHit(TEXT("Arin"), GetOwner(), Chest + From * 18.f, -From, 0.8f); // (the blow his fall is told by: it is to be seen)
	}
	if (N.bLand) LGAudio::Event(this, TEXT("foe.bodyfall"), Feet, 0.8f, TEXT("father"));
}

// ---------------------------------------------------------------- the sword
void ULGFatherBody::BuildSword()
{
	if (CVarFatherSword.GetValueOnGameThread() == 0) return;
	// (the one in the project: along its own +X from the grip, the blade's width along Z)
	UStaticMesh* Mesh = FatherAsset<UStaticMesh>(TEXT("/Game/Weapons/SM_FatherSword.SM_FatherSword"));
	if (!Mesh) { UE_LOG(LogLastGod, Warning, TEXT("Father: no sword to give")); return; }
	Sword = NewObject<UStaticMeshComponent>(GetOwner(), TEXT("FatherOwnSword"));
	FatherProp(Sword, Mesh, Body);
	Sword->SetupAttachment(Body, TEXT("hand_r"));
	Sword->SetAbsolute(false, false, true);
	ForgeSword(Sword);
	Sword->RegisterComponent();
}

bool ULGFatherBody::EmptyHands(ALGCharacter* Arin, const ALGChapterDirector* Director)
{
	Forge = nullptr;
	if (!Sword || !Arin || !Arin->GetFatherSword() || !Arin->GetMesh()) return false;
	const FFatherHand Left = HandOf(Arin->GetMesh()->GetSkeletalMeshAsset(), TEXT("l"));
	if (!Left.bOk) return false;
	GiftGrip = HeldSo(FVector(1.0, 0.0, 0.0), FVector(0.0, 0.0, 1.0), FVector::ZeroVector, Left.Thumbward, Left.Fingers, Left.Glove * Arin->GetMesh()->GetComponentScale());
	Gift = EGift::Empty;
	GiftT = 0.f;
	BuildGiftFire();
	GiftSound = FatherAsset<USoundWave>(TEXT("/Game/Audio/Waves/clank_0.clank_0"));
	Arin->SceneHands(true);
	// (LGForgeRuntime.h): and in this same scene his own fire makes the chains of it, where everything for that is here
	if (GiftFire) Forge = ULGForge::Prepare(Arin);
	if (Forge) Forge->Open(Director, GiftFire);
	else if (ULGTetherComponent* Hands = Arin->GetTethers())
	{
		// (nor is a chain wound round his arms in a scene in which he has none yet)
		FLGForgeHands None;
		None.bWoundAway = None.bCuffsAway = true;
		Hands->SetForge(None);
	}
	UE_LOG(LogLastGod, Log, TEXT("Father: Arin's hands are empty until he is given the sword%s"), Forge ? TEXT(", and the blades are born in this scene") : TEXT(""));
	return Forge != nullptr;
}

void ULGFatherBody::PassSword(ALGCharacter* Arin)
{
	if (!Arin || Gift != EGift::Empty) return;
	if (Plan.Now.bReach) LGAnim::Play(Arin, TEXT("interact"), 2.0f); // (one reach of the left hand, out from 0.6 to 1.07 s of it)
	if (!Plan.Now.bGive) return;
	{
		// (how the sword lies in his fist: from the hand's own bone, in centimetres; the grip belongs between the knuckles and the tips)
		const FTransform H = Body->GetSocketTransform(TEXT("hand_r"));
		const auto In = [&H](const FVector& P) { return H.GetRotation().UnrotateVector(P - H.GetLocation()); };
		UE_LOG(LogLastGod, Log, TEXT("Father: his fist: elbow %s, the grip at %s, first knuckles %s and %s, finger tips %s and %s, thumb %s"), *In(Body->GetSocketLocation(TEXT("lowerarm_r"))).ToCompactString(), *In(Sword->GetComponentLocation()).ToCompactString(),
			*In(Body->GetSocketLocation(TEXT("index_01_r"))).ToCompactString(), *In(Body->GetSocketLocation(TEXT("pinky_01_r"))).ToCompactString(), *In(Body->GetSocketLocation(TEXT("index_03_r"))).ToCompactString(),
			*In(Body->GetSocketLocation(TEXT("pinky_03_r"))).ToCompactString(), *In(Body->GetSocketLocation(TEXT("thumb_03_r"))).ToCompactString());
	}
	UStaticMeshComponent* S = Arin->GetFatherSword();
	USkeletalMeshComponent* M = Arin->GetMesh();
	const FTransform Hand = M->GetSocketTransform(TEXT("hand_l"));
	GiftFrom = Sword->GetComponentTransform().GetRelativeTransform(FTransform(Hand.GetRotation(), Hand.GetLocation()));
	Gift = EGift::Held;
	GiftT = 0.f;
	S->AttachToComponent(M, FAttachmentTransformRules::KeepRelativeTransform, TEXT("hand_l"));
	FatherProp(S, Sword->GetStaticMesh(), M);
	GiftSteel = ForgeSword(S);
	S->SetAbsolute(false, false, true);
	S->SetRelativeTransform(GiftNow(Arin));
	S->MarkRenderStateDirty();
	Arin->bFatherSwordShown = true;
	S->SetVisibility(true);
	if (ULGTetherComponent* Hands = Arin->GetTethers()) Hands->SetSceneFist(1, true); // (his left hand closes round it)
	LGAudio::Play(this, S->GetComponentLocation(), { TEXT("clank_0") }, 0.22f, 1.f);
	UE_LOG(LogLastGod, Log, TEXT("Father: the sword goes from his hand into Arin's, %.0f cm from the one grip to the other"), FVector::Dist(GiftFrom.GetLocation(), GiftGrip.GetLocation()));
}

FTransform ULGFatherBody::GiftNow(const ALGCharacter* Arin) const
{
	// in the frame of Arin's left hand: from where his father's hand left it into his own fist, and from there its point sinks
	// toward the ground with his arm (held as his hand has it, it ended level, the point at his father's belt)
	const FTransform Hand = Arin->GetMesh()->GetSocketTransform(TEXT("hand_l"));
	const float K = FMath::SmoothStep(0.f, 1.f, FMath::Clamp(GiftT / static_cast<float>(FR::TakeFor), 0.f, 1.f));
	FQuat Turn = FQuat::Slerp(GiftFrom.GetRotation(), GiftGrip.GetRotation(), K);
	const FVector Blade = Hand.TransformVectorNoScale(Turn.GetAxisX()), Down = FVector::DownVector;
	const double ToDown = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Blade, Down), -1.0, 1.0)));
	const FVector Hinge = Hand.InverseTransformVectorNoScale(FVector::CrossProduct(Blade, Down).GetSafeNormal());
	if (!Hinge.IsNearlyZero()) Turn = FQuat(Hinge, FMath::DegreesToRadians(FMath::Min(FR::BladeDown(GiftT), ToDown))) * Turn;
	// (under his gloves the bones of his hands are drawn a hundredth their size: what is meant in centimetres is divided by the
	// size the bone has now, as the hammer's place in his hand is, ALGCharacter::PlaceHammer)
	const FVector Size = Hand.GetScale3D(), At = FMath::Lerp(GiftFrom.GetLocation(), GiftGrip.GetLocation(), K);
	const auto Safe = [](double V) { return FMath::Abs(V) < 1e-4 ? 1e-4 : V; };
	return FTransform(Turn.GetNormalized(), FVector(At.X / Safe(Size.X), At.Y / Safe(Size.Y), At.Z / Safe(Size.Z)));
}

void ULGFatherBody::TickSword(ALGCharacter* Arin, bool bInScene, float Dt, double SceneT)
{
	if (Gift == EGift::None || !Arin) return;
	UStaticMeshComponent* S = Arin->GetFatherSword();
	GiftT += Dt;
	if (bInScene && Gift != EGift::Burns)
	{
		if (Forge) Forge->Step(SceneT);
		const bool bForged = Forge && Forge->HasBegun();
		if (!bForged || !Forge->Hands().bChains) Arin->SceneHands(true); // (whatever has shown the chains meanwhile: he has none yet)
		else Arin->SceneHands(false);
		if (bForged)
		{
			// (there the sword lies as his two fists hold it, LGForgeRuntime.cpp; and gives way to the one that can glow)
			Arin->bFatherSwordShown = Gift == EGift::Held && Forge->Hands().bSword;
			if (S) S->SetVisibility(Arin->bFatherSwordShown);
		}
		else if (Gift == EGift::Held && S) S->SetRelativeTransform(GiftNow(Arin));
		return;
	}
	if (Gift != EGift::Burns && Forge)
	{
		// he has the chains already, seen to the end or skipped with the sword gone: nothing burns and nothing sounds again
		Forge->SceneOver();
		if (Forge->Left() != LGCore::Forge::EAfter::Burns)
		{
			Gift = EGift::None;
			if (S) { S->SetVisibility(false); S->SetCollisionEnabled(ECollisionEnabled::NoCollision); }
			Arin->bFatherSwordShown = false;
			Arin->SceneHands(false);
			return;
		}
	}
	if (Gift != EGift::Burns)
	{
		// the scene is over (or skipped): what he holds goes up in his own fire and the chains are in his hands
		bGiftBurns = Gift == EGift::Held && S;
		if (ULGTetherComponent* Hands = Arin->GetTethers()) { Hands->SetSceneFist(1, false); Hands->SetForge(FLGForgeHands()); } // (his fists are the chains' own again)
		Arin->SceneHands(false);
		LGAudio::Event(this, TEXT("surge"), Arin->GetMesh()->GetSocketLocation(TEXT("hand_l")), 0.5f, TEXT("the sword becomes the chains"));
		UE_LOG(LogLastGod, Log, TEXT("Father: the scene is over, %s"), bGiftBurns ? TEXT("the sword goes up in Arin's fire and the chains are in his hands") : TEXT("the chains are in Arin's hands"));
		Gift = EGift::Burns;
		GiftT = 0.f;
	}
	const float K = FMath::Clamp(GiftT / BurnFor, 0.f, 1.f);
	if (bGiftBurns && S)
	{
		// (it glows through, and shrinks from its point to the hilt)
		S->SetWorldScale3D(FVector(FMath::Max(0.04f, 1.f - K), 1.f - 0.4f * K, 1.f - 0.4f * K));
		if (GiftSteel) GiftSteel->SetScalarParameterValue(TEXT("Heat"), 2.6f * FMath::Min(1.f, K / 0.3f));
	}
	BurnGift(Arin, K);
	if (K < 1.f) return;
	Gift = EGift::None;
	if (!bGiftBurns || !S) return;
	Arin->bFatherSwordShown = false;
	S->SetVisibility(false);
	S->SetWorldScale3D(FVector::OneVector);
	S->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ULGFatherBody::BuildGiftFire()
{
	// (made while the scene opens: nothing is built in the first frame of play)
	if (!GiftFire) GiftFire = ULGLivingFire::Lend(Body);
	if (!GiftFire) { UE_LOG(LogLastGod, Warning, TEXT("Father: no flame for the sword to go up in")); return; }
	// and drawn from here on, too small to be seen: what the phone has to prepare for a new kind of drawing it does now
	const FVector At = Body->GetSocketLocation(TEXT("hand_r"));
	std::vector<LGCore::LivingFire::FLick> Now;
	for (int32 I = 0; I < UE_ARRAY_COUNT(Tongues); ++I) Now.push_back(ULGLivingFire::Tongue(At, At, FVector::UpVector, 0.02f, GiftBroad, Tongues[I].Colour, I));
	GiftFire->Say(At, MoveTemp(Now));
}

void ULGFatherBody::BurnGift(const ALGCharacter* Arin, float K)
{
	// tongues of the living fire along the blade, drawn in to the hilt with it, and one in each of his hands
	if (!GiftFire) return;
	const USkeletalMeshComponent* M = Arin->GetMesh();
	const UStaticMeshComponent* S = bGiftBurns ? Arin->GetFatherSword() : nullptr;
	const float High = FMath::Min(1.f, K / 0.15f) * (1.f - FMath::SmoothStep(0.45f, 1.f, K));
	const FVector Foot = M->GetSocketLocation(TEXT("hand_l"));
	std::vector<LGCore::LivingFire::FLick> Now;
	for (int32 I = 0; I < UE_ARRAY_COUNT(Tongues); ++I)
	{
		const FGiftTongue& T = Tongues[I];
		const FVector At = T.Along > 0.f ? (S ? S->GetComponentTransform().TransformPosition(FVector(T.Along, 0.f, 0.f)) : Foot) : T.Along < 0.f ? M->GetSocketLocation(TEXT("hand_r")) : Foot;
		Now.push_back(ULGLivingFire::Tongue(Foot, At, FVector::UpVector, T.Along <= 0.f || S ? T.Tall * High : 0.f, GiftBroad, T.Colour, I));
	}
	GiftFire->Say(Foot, MoveTemp(Now));
}

// ---------------------------------------------------------------- the burning log
void ULGFatherBody::BuildLog()
{
	UStaticMesh* Branch = FatherAsset<UStaticMesh>(TEXT("/Game/Environment/Scans/dry_branches_medium_01/dry_branches_medium_01/StaticMeshes/dry_branches_medium_01_c.dry_branches_medium_01_c"));
	if (!Branch) { UE_LOG(LogLastGod, Warning, TEXT("Father: no branch to burn")); return; }
	Log = NewObject<UStaticMeshComponent>(GetOwner(), TEXT("FatherLog"));
	FatherProp(Log, Branch, Body);
	if (UMaterialInterface* Char = FatherAsset<UMaterialInterface>(TEXT("/Game/Materials/Forest/MI_Charred_dry_branches_medium_01.MI_Charred_dry_branches_medium_01")))
		for (int32 I = 0; I < Log->GetNumMaterials(); ++I) Log->SetMaterial(I, Char);
	Log->RegisterComponent();
	LogFlames = ULGLivingFire::Lend(Log);
	if (!LogFlames) UE_LOG(LogLastGod, Warning, TEXT("Father: his log has no flame"));
}

FTransform ULGFatherBody::LogAtRest() const
{
	// level over the fire's stones, its handle out to him, its thick end in the flames
	const FR::V2 H = FR::LogHandle();
	float Z = GroundZ;
	Ground(FromPlan(FR::PullAt, GroundZ), {}, Z);
	const FVector At = FromPlan(H, Z + 100.0 * FR::GrabUp), In = FromPlan(FR::Fire, At.Z) - At;
	return HeldSo(LogAxis, LogSide, LogGripAt, (In.GetSafeNormal() - FVector(0.0, 0.0, 0.105)).GetSafeNormal(), FVector::UpVector, At);
}

void ULGFatherBody::HoldLog(bool bAtOnce)
{
	if (!Log) return;
	const FTransform Hand = Body->GetSocketTransform(TEXT("hand_r"));
	LogFrom = bAtOnce ? LogGrip : Log->GetComponentTransform().GetRelativeTransform(Hand);
	LogT = bAtOnce ? GrabFor : 0.f;
	LogIs = ELog::InHand;
	Log->AttachToComponent(Body, FAttachmentTransformRules::KeepRelativeTransform, TEXT("hand_r"));
	Log->SetRelativeTransform(LogFrom);
	Log->SetVisibility(true, true);
	LogFire = 1.f;
	if (!LogSound) LogSound = LGAudio::Loop(this, Log, TEXT("fire_loop"), 0.4f, 900.f);
}

void ULGFatherBody::DropLog()
{
	if (!Log || LogIs != ELog::InHand) return;
	LogFrom = Log->GetComponentTransform();
	Log->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	const FVector Points = LogFrom.TransformVectorNoScale(LogAxis), Right = -GetOwner()->GetActorForwardVector();
	FVector Flat = FVector(Points.X, Points.Y, 0.0).GetSafeNormal();
	if (Flat.IsNearlyZero()) Flat = GetOwner()->GetActorRightVector();
	const FVector Grip = LogFrom.TransformPosition(LogGripAt);
	const FVector Down(Grip.X + Right.X * 28.0, Grip.Y + Right.Y * 28.0, GroundZ + 5.0);
	LogTo = HeldSo(LogAxis, LogSide, LogGripAt, Flat, FVector::UpVector, Down);
	LogFallFor = FMath::Sqrt(2.f * FMath::Max(10.f, static_cast<float>(Grip.Z - Down.Z)) / 980.f);
	LogT = 0.f;
	LogIs = ELog::Falls;
	LGAudio::StopLoop(LogSound, 0.5f);
}

void ULGFatherBody::TickLog(float Dt)
{
	if (!Log) return;
	LogT += Dt;
	if (LogIs == ELog::InHand && LogT - Dt < GrabFor)
	{
		// out of the fire and into his fist
		FTransform T;
		T.Blend(LogFrom, LogGrip, FMath::SmoothStep(0.f, 1.f, FMath::Clamp(LogT / GrabFor, 0.f, 1.f)));
		Log->SetRelativeTransform(T);
	}
	if (LogIs == ELog::Falls)
	{
		const float K = FMath::Clamp(LogT / FMath::Max(0.05f, LogFallFor), 0.f, 1.f);
		FTransform T;
		T.Blend(LogFrom, LogTo, K);
		FVector At = T.GetLocation();
		At.Z = FMath::Lerp(LogFrom.GetLocation().Z, LogTo.GetLocation().Z, K * K);
		T.SetLocation(At);
		Log->SetWorldTransform(T);
		if (K >= 1.f)
		{
			LogIs = ELog::Lies;
			if (Dt > 0.f) LGAudio::Event(this, TEXT("hit.wood"), At, 0.6f, TEXT("the father's log"));
		}
	}
	if (LogIs == ELog::Falls || LogIs == ELog::Lies) LogFire = FMath::Max(0.f, LogFire - Dt / FlameOut);
	if (!LogFlames) return;
	// the flames stand up from it and lean back from the way it is swung
	const FVector End = Log->GetComponentTransform().TransformPosition(LogEnd);
	const FVector Speed = Dt > 0.f ? ((End - FlameWas) / Dt).GetClampedToMaxSize(900.0) : FVector::ZeroVector;
	FlameWas = End;
	FlameWind = FMath::VInterpTo(FlameWind, Speed, Dt, 12.f);
	const FVector Up = (FVector(0.0, 0.0, 420.0) - FlameWind).GetSafeNormal();
	std::vector<LGCore::LivingFire::FLick> Now;
	for (int32 I = 0; I < UE_ARRAY_COUNT(LogTongues); ++I)
		Now.push_back(ULGLivingFire::Tongue(End, Log->GetComponentTransform().TransformPosition(LogTongues[I].On), Up, Log->IsVisible() ? LogTongues[I].Tall * LogFire : 0.f, LogBroad, LogTongues[I].Colour, I));
	LogFlames->Say(End, MoveTemp(Now));
}

// ---------------------------------------------------------------- the raiders of the first raid
void LGFirstRaid::KeepOut(const TArray<TObjectPtr<ALGEnemy>>& Raiders)
{
	if (CVarRaidersWait.GetValueOnGameThread() == 0) return;
	for (ALGEnemy* E : Raiders)
	{
		if (!IsValid(E)) continue;
		E->Tags.AddUnique(WaitsUnseen); // (also one who is hidden already: they come in together)
		E->SetActorHiddenInGame(true);
		E->PrestreamTextures(20.f, true); // (what is not seen loses its textures: theirs are to be sharp in their first picture)
	}
}

void LGFirstRaid::LetIn(const TArray<TObjectPtr<ALGEnemy>>& Raiders)
{
	int32 In = 0;
	for (ALGEnemy* E : Raiders)
	{
		if (!IsValid(E) || E->Tags.Remove(WaitsUnseen) == 0) continue;
		E->SetActorHiddenInGame(false);
		// (a body nobody saw has not been posed for a while: as he stands now, for the picture this frame draws)
		TInlineComponentArray<USkeletalMeshComponent*> Bodies(E);
		for (USkeletalMeshComponent* B : Bodies) if (B->IsVisible()) B->RefreshBoneTransforms();
		++In;
	}
	if (In > 0) UE_LOG(LogLastGod, Log, TEXT("First raid: its scene is over, %d raiders stand where they were put"), In);
}

// ---------------------------------------------------------------- the chapter's side (LGGameMode.h)
void ALGGameMode::StageFatherRaid(ELGStage NewStage)
{
	if (Chapter != 1 || CVarFatherRaid.GetValueOnGameThread() == 0 || bFatherTaken || bFatherLaid) return;
	if (NewStage != ELGStage::Arrival && NewStage != ELGStage::Attack && NewStage != ELGStage::Father) return;
	const bool bFirst = !FatherRaid;
	if (bFirst)
	{
		ASkeletalMeshActor* F = FindFatherBody();
		FatherRaid = ULGFatherBody::Take(F);
		if (!FatherRaid) return;
		FatherBody = F; // (he leaves the marker he is looked for at: LayFather, TakeFather)
		if (NewStage != ELGStage::Father && !bRestartingFight) ULGForge::Prepare(GetArin()); // (read now, behind the loading card, not as the scene opens)
	}
	const FVector Son = LG::FromJs(FR::Son.X, 0.0, FR::Son.Z);
	if (NewStage == ELGStage::Attack && bRestartingFight) FatherRaid->Start(FR::EStart::Post, Son);
	else if (NewStage == ELGStage::Father && bFirst) FatherRaid->Start(FR::EStart::Lying, Son);
	else if (NewStage == ELGStage::Arrival || bFirst) FatherRaid->Start(FR::EStart::Watch, Son);
}

void ALGGameMode::TickFatherRaid(float Dt)
{
	ALGCharacter* A = GetArin();
	const bool bScene = Director && Director->InCutscene(), bRaidScene = bScene && Director->GetCutName() == TEXT("LS_C1_Attack");
	// (with his father in the raid or without. The director ticks after this and ends its scene in the frame its time runs out:
	// they stand in that very picture, not one later)
	if (Stage == ELGStage::Attack && (!bRaidScene || Director->SceneEndsNow(Dt))) LGFirstRaid::LetIn(Foes);
	if (!FatherRaid || !A || Dt <= 0.f) return;
	// (the second of the scene this very picture shows: the lens is cut to it already, and the director comes after this)
	const double SceneNow = bRaidScene ? Director->GetSceneTimeNow(Dt) : -1.0;
	FatherRaid->TickSword(A, bRaidScene, Dt, SceneNow); // (first, and always: nothing below may leave Arin's hands empty)
	if (Stage > ELGStage::Awakening) return;
	const AActor* F = FatherRaid->GetOwner();
	if (!F || F->IsHidden()) return;
	if (FatherRaid->IsHandedOver())
	{
		// (a fall in his scene has its own clock: TickFatherFall)
		if (Stage == ELGStage::Awakening && bFatherLaid && FatherFallT < 0.f) FatherRaid->Breathe(Dt);
		return;
	}
	FR::FWorld W;
	W.Dt = Dt;
	W.SceneTime = bRaidScene ? Director->GetSceneTime() : -1.0;
	W.ForgeTime = bRaidScene && FatherRaid->HasForge() ? SceneNow : -1.0;
	W.bCut = bRaidScene && !bFatherSceneWas;
	bFatherSceneWas = bRaidScene;
	W.bRaid = Stage == ELGStage::Attack && !bScene && !A->IsCinematic();
	W.bWon = Stage == ELGStage::Father;
	const ULGTutorialSubsystem* Lessons = GetWorld()->GetSubsystem<ULGTutorialSubsystem>();
	W.bTeaching = Lessons && Lessons->HoldsLastRaider();
	W.bMayBeStruck = CVarFatherStruck.GetValueOnGameThread() != 0;
	W.Arin = ToPlan(A->GetActorLocation());
	W.Lens = W.Arin;
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager)
	{
		W.Lens = ToPlan(PC->PlayerCameraManager->GetCameraLocation());
		W.LensYaw = PC->PlayerCameraManager->GetCameraRotation().Yaw - 90.0;
	}
	TArray<FR::FFoe, TInlineAllocator<8>> Raiders;
	TArray<AActor*> Others;
	Others.Add(A);
	for (TActorIterator<ALGEnemy> It(GetWorld()); It; ++It)
	{
		Others.Add(*It);
		if (It->IsDead() || It->IsDummy() || It->IsHidden()) continue;
		const FVector Go = It->GetVelocity();
		FR::FFoe& R = Raiders.AddDefaulted_GetRef();
		R.At = ToPlan(It->GetActorLocation());
		R.Yaw = It->GetActorRotation().Yaw - 90.0;
		R.Go = { Go.Y / 100.0, -Go.X / 100.0 };
		// (the raider's own blow lands from 0.06 s on: ALGEnemy::TickStrike)
		const ELGFoeState Does = It->GetFoeState();
		R.bBlow = Does == ELGFoeState::Strike && It->GetAttackTime() >= 0.06f && It->GetAttackTime() <= 0.2f;
		R.bRaised = Does == ELGFoeState::Windup;
		R.bDown = Does == ELGFoeState::Air || Does == ELGFoeState::Down || Does == ELGFoeState::Getup || Does == ELGFoeState::Finished || Does == ELGFoeState::Held;
	}
	W.Foes = Raiders.GetData();
	W.NumFoes = Raiders.Num();
	FatherRaid->Step(W, Others, bMenuBackdrop);
	FatherRaid->PassSword(A);
}

bool ALGGameMode::FatherInWay(const FVector& From, const FVector& To) const
{
	if (!FatherRaid || bFatherTaken || !FatherRaid->GetOwner()) return false;
	const FVector F = FatherRaid->GetOwner()->GetActorLocation();
	return FMath::PointDistToSegment(FVector(F.X, F.Y, 0.0), FVector(From.X, From.Y, 0.0), FVector(To.X, To.Y, 0.0)) < 110.0;
}

bool ALGGameMode::FatherStillUp() const
{
	// the raid is won and he is on his way down: his scene waits for him, and never longer than this
	constexpr float WaitMost = 12.f;
	return Stage == ELGStage::Father && FatherRaid && !FatherRaid->IsHandedOver() && StageTime < WaitMost && !FatherRaid->GetPlan().ReadyForScene();
}
