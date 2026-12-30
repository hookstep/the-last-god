// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGTalkRuntime.h"

#include "Animation/AnimSequenceBase.h"
#include "Animation/AnimationPoseData.h"
#include "BonePose.h"
#include "Animation/SkeletalMeshActor.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Camera/PlayerCameraManager.h"
#include "Kismet/GameplayStatics.h"
#include "LGCameraGuard.h"
#include "LGChapter.h"
#include "LastGod.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "UObject/UObjectIterator.h"

namespace TK = LGCore::Talk;

static TAutoConsoleVariable<int32> CVarTalkBody(TEXT("lg.TalkBody"), 1, TEXT("r1049: the scene people rest and make a few gestures on their lines (LGCore/LGTalk.h); 0: the talking loop throughout, as before"), ECVF_Default);

namespace
{
	UAnimSequenceBase* LoadClip(const char* Name)
	{
		if (!Name || !*Name) return nullptr;
		const FString N = UTF8_TO_TCHAR(Name);
		return LoadObject<UAnimSequenceBase>(nullptr, *FString::Printf(TEXT("/Game/Characters/Anims/Retargeted/%s.%s"), *N, *N), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	// a scene person's own body (not the head or the hood dressed onto it)
	USkeletalMeshComponent* BodyMesh(AActor* A)
	{
		if (ASkeletalMeshActor* S = Cast<ASkeletalMeshActor>(A)) return S->GetSkeletalMeshComponent();
		return A ? A->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
	}
	FCompactPoseBoneIndex Bone(const FBoneContainer& Bones, const TCHAR* Name)
	{
		const int32 Mesh = Bones.GetPoseBoneIndexForBoneName(FName(Name));
		return Mesh == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Mesh));
	}

	// QA film (-devTalkFilm=<dir>)
	struct FFilm
	{
		bool bRead = false;
		FString Dir;
		int32 Frame = 0;
		bool bStarted = false, bDone = false;
		float QuitIn = -1.f;
		FString Rows, Cams;
	};
	FFilm GFilm;
	const FString& FilmDir()
	{
		if (!GFilm.bRead)
		{
			GFilm.bRead = true;
			if (FParse::Value(LGLaunch::Line(), TEXT("devTalkFilm="), GFilm.Dir)) IFileManager::Get().MakeDirectory(*GFilm.Dir, true);
		}
		return GFilm.Dir;
	}
}

// ---------------------------------------------------------------- the anim instance
void ULGTalkAnim::Setup(UAnimSequenceBase* InRest, const TArray<UAnimSequenceBase*>& InGestures, float Phase)
{
	RestClip = InRest;
	GestureClips.Reset();
	for (UAnimSequenceBase* G : InGestures) GestureClips.Add(G);
	RestClock = InRest ? Phase * InRest->GetPlayLength() : 0.f;
	FLGTalkProxy& Proxy = GetProxyOnGameThread<FLGTalkProxy>();
	Proxy.Rest = RestClip;
	Proxy.RestTime = RestClock;
	Proxy.Gesture = nullptr;
	Proxy.GestureWeight = 0.f;
}

void ULGTalkAnim::Drive(int32 Kind, float ClipTime, float Weight, float HeadYaw, float HeadPitch)
{
	FLGTalkProxy& Proxy = GetProxyOnGameThread<FLGTalkProxy>();
	Proxy.Gesture = GestureClips.IsValidIndex(Kind) ? GestureClips[Kind].Get() : nullptr;
	Proxy.GestureTime = ClipTime;
	Proxy.GestureWeight = Proxy.Gesture ? Weight : 0.f;
	Proxy.HeadYaw = HeadYaw;
	Proxy.HeadPitch = HeadPitch;
}

void ULGTalkAnim::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	RestClock += DeltaSeconds * static_cast<float>(TK::RestRate);
	FLGTalkProxy& Proxy = GetProxyOnGameThread<FLGTalkProxy>();
	Proxy.Rest = RestClip;
	Proxy.RestTime = RestClock;
	Folk.Clock += DeltaSeconds;
	Proxy.Folk = Folk;
}

bool FLGTalkProxy::Evaluate(FPoseContext& Output)
{
	Output.ResetToRefPose();
	if (!Rest || Rest->GetPlayLength() <= 0.f) return true;
	{
		FAnimationPoseData RestPose(Output);
		Rest->GetAnimationPose(RestPose, FAnimExtractContext(double(FMath::Fmod(RestTime, Rest->GetPlayLength()))));
	}
	// (part 13: weight on one leg, the arms at the body; the gesture and the head's turn come over it)
	if (Folk.Stance != 0) LGFolk::Apply(Output.Pose, Folk);
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	if (Gesture && GestureWeight > 0.001f)
	{
		// the gesture over the left arm only (its clavicle and everything under it, the hand's fingers with it), and a
		// quarter of it in the upper spine so the body goes with the arm; the legs, the hips and the other arm stay at rest
		FPoseContext Stroke(Output);
		FAnimationPoseData StrokePose(Stroke);
		Gesture->GetAnimationPose(StrokePose, FAnimExtractContext(double(FMath::Clamp(GestureTime, 0.f, Gesture->GetPlayLength()))));
		const FCompactPoseBoneIndex Clav = Bone(Bones, TEXT("clavicle_l"));
		const FCompactPoseBoneIndex Spine[] = { Bone(Bones, TEXT("spine_02")), Bone(Bones, TEXT("spine_03")), Bone(Bones, TEXT("spine_04")), Bone(Bones, TEXT("spine_05")) };
		for (const auto I : Output.Pose.ForEachBoneIndex())
		{
			if (Clav.IsValid() && (I == Clav || Bones.BoneIsChildOf(I, Clav))) { Output.Pose[I].BlendWith(Stroke.Pose[I], GestureWeight); continue; }
			for (const FCompactPoseBoneIndex& S : Spine)
				if (S.IsValid() && I == S) { Output.Pose[I].BlendWith(Stroke.Pose[I], GestureWeight * 0.25f); break; }
		}
	}
	if (FMath::Abs(HeadYaw) > 0.01f || FMath::Abs(HeadPitch) > 0.01f)
	{
		// the head to the one looked at, shared as a neck does it (a quarter in each neck bone, half in the head); the
		// mannequin faces +Y in component space: the turn is about +Z, a look up about +X
		FCSPose<FCompactPose> CS;
		CS.InitPose(Output.Pose);
		static const TPair<const TCHAR*, float> Chain[] = { { TEXT("neck_01"), 0.25f }, { TEXT("neck_02"), 0.25f }, { TEXT("head"), 0.5f } };
		for (const TPair<const TCHAR*, float>& B : Chain)
		{
			const FCompactPoseBoneIndex I = Bone(Bones, B.Key);
			if (!I.IsValid()) continue;
			FTransform T = CS.GetComponentSpaceTransform(I);
			const FQuat Turn = FQuat(FVector(0.f, 0.f, 1.f), FMath::DegreesToRadians(HeadYaw * B.Value)) * FQuat(FVector(1.f, 0.f, 0.f), FMath::DegreesToRadians(HeadPitch * B.Value));
			T.SetRotation((Turn * T.GetRotation()).GetNormalized());
			const FBoneTransform BT[] = { FBoneTransform(I, T) };
			CS.SafeSetCSBoneTransforms(BT);
		}
		FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(CS), Output.Pose);
	}
	return true;
}

// ---------------------------------------------------------------- the director's side
bool LGTalk::On() { return CVarTalkBody.GetValueOnGameThread() != 0; }

bool LGTalk::Takes(const FString& Anim)
{
	return On() && Anim == UTF8_TO_TCHAR(TK::TalkLoopClip);
}

bool LGTalk::Dress(USkeletalMeshComponent* C, const FString& Name)
{
	if (!C) return false;
	const std::string Who = TCHAR_TO_UTF8(*Name);
	UAnimSequenceBase* Rest = LoadClip(TK::ClipOf(TK::RestFor(Who)));
	TArray<UAnimSequenceBase*> Gestures;
	for (TK::Kind K : { TK::Kind::None, TK::Kind::Offer, TK::Kind::Point, TK::Kind::Chest })
	{
		UAnimSequenceBase* G = LoadClip(TK::ClipOf(K));
		if (K != TK::Kind::None && !G) { UE_LOG(LogLastGod, Warning, TEXT("Talk: %s: no clip %s"), *Name, UTF8_TO_TCHAR(TK::ClipOf(K))); return false; }
		Gestures.Add(G);
	}
	if (!Rest) { UE_LOG(LogLastGod, Warning, TEXT("Talk: %s: no rest clip"), *Name); return false; }
	C->SetAnimInstanceClass(ULGTalkAnim::StaticClass());
	ULGTalkAnim* Anim = Cast<ULGTalkAnim>(C->GetAnimInstance());
	if (!Anim) return false;
	// (each person from their own point in the clip: two people side by side never breathe in step)
	const TK::Plan One = TK::Make({}, { Who });
	Anim->Setup(Rest, Gestures, !One.People.empty() ? static_cast<float>(One.People[0].RestPhase) : 0.f);
	// (the camera can cut to the new speaker in this very tick, before the body has ever ticked)
	C->TickAnimation(0.f, false);
	C->RefreshBoneTransforms();
	UE_LOG(LogLastGod, Log, TEXT("Talk: %s rests in %s"), *Name, *Rest->GetName());
	return true;
}

void LGTalk::FScene::Begin(const TArray<FLGLine>& Lines, const TMap<FString, TWeakObjectPtr<AActor>>& People, const TMap<FString, TWeakObjectPtr<AActor>>& More)
{
	End();
	std::vector<TK::Line> Ls;
	for (const FLGLine& L : Lines)
	{
		TK::Line N;
		N.At = L.At;
		N.Seconds = L.Seconds;
		N.Speaker = TCHAR_TO_UTF8(*L.Speaker);
		N.Text = TCHAR_TO_UTF8(*L.Text);
		Ls.push_back(N);
	}
	std::vector<std::string> Names;
	for (const TMap<FString, TWeakObjectPtr<AActor>>* Map : { &People, &More })
		for (const TPair<FString, TWeakObjectPtr<AActor>>& P : *Map)
		{
			const USkeletalMeshComponent* C = BodyMesh(P.Value.Get());
			if (!C || !Cast<ULGTalkAnim>(C->GetAnimInstance()) || Bodies.Contains(P.Key)) continue;
			Bodies.Add(P.Key, P.Value);
			Names.push_back(TCHAR_TO_UTF8(*P.Key));
		}
	if (!Bodies.Num()) return;
	Plan = TK::Make(Ls, Names);
	bActive = true;
	for (const TK::Cast& C : Plan.People)
		UE_LOG(LogLastGod, Log, TEXT("Talk: %s: %d gesture(s), %d head beat(s) and nod(s), %s"), UTF8_TO_TCHAR(C.Name.c_str()), static_cast<int32>(C.Gestures.size()), static_cast<int32>(C.Nods.size()),
			C.R == TK::Rest::Still ? TEXT("still (no gestures)") : TEXT("at rest"));
}

void LGTalk::FScene::Take(const FString& Name, AActor* Body)
{
	if (TWeakObjectPtr<AActor>* Was = bActive ? Bodies.Find(Name) : nullptr) *Was = Body;
}

void LGTalk::FScene::Tick(UWorld* World, float Clock, float Dt)
{
	if (!bActive || !World) return;
	// the staged scene: no visible character at the world's origin (LGCore::Talk::AtOrigin); logged for the gates
	if (!bOriginChecked)
	{
		bOriginChecked = true;
		int32 AtZero = 0;
		for (TObjectIterator<USkeletalMeshComponent> It; It; ++It)
		{
			const USkeletalMeshComponent* K = *It;
			if (!K || K->GetWorld() != World || !K->IsRegistered() || !K->IsVisible() || K->bHiddenInGame || (K->GetOwner() && K->GetOwner()->IsHidden())) continue;
			if (!K->GetSkeletalMeshAsset() || K->GetBoneIndex(TEXT("head")) == INDEX_NONE) continue;
			const FVector L = K->GetComponentLocation();
			if (!TK::AtOrigin(L.X, L.Y, L.Z)) continue;
			++AtZero;
			UE_LOG(LogLastGod, Warning, TEXT("TalkStage: %s (%s) stands at the world's origin"), *GetNameSafe(K->GetOwner()), *K->GetName());
		}
		UE_LOG(LogLastGod, Log, TEXT("TalkStage: %d visible bodies within 1 m of the world's origin"), AtZero);
	}
	const bool bFilm = !FilmDir().IsEmpty() && GFilm.bStarted && !GFilm.bDone;
	for (const TK::Cast& C : Plan.People)
	{
		const FString Name = UTF8_TO_TCHAR(C.Name.c_str());
		const TWeakObjectPtr<AActor>* Body = Bodies.Find(Name);
		AActor* A = Body ? Body->Get() : nullptr;
		USkeletalMeshComponent* Mesh = BodyMesh(A);
		ULGTalkAnim* Anim = Mesh ? Cast<ULGTalkAnim>(Mesh->GetAnimInstance()) : nullptr;
		if (!Anim) continue;
		const TK::Pose P = TK::At(C, Clock);
		// the head: to the one this person looks at (their head, or their body's top), in the body's own frame
		float WantYaw = 0.f, WantPitch = 0.f;
		const FString Look = UTF8_TO_TCHAR(TK::LookAt(Plan, C.Name, Clock).c_str());
		if (AActor* Other = Look.IsEmpty() ? nullptr : LGUE3::SpeakerBody(World, Look); Other && Other != A)
		{
			FVector OtherHead, OtherChest;
			float OtherHeight = 0.f;
			if (!LGUE3::BodyPoints(Other, OtherHead, OtherChest, OtherHeight)) OtherHead = Other->GetActorLocation() + FVector(0, 0, 60.f);
			const FVector Head = Mesh->DoesSocketExist(TEXT("head")) ? Mesh->GetSocketLocation(TEXT("head")) : A->GetActorLocation() + FVector(0, 0, 150.f);
			const FVector To = OtherHead - Head;
			const FVector Fwd = Mesh->GetComponentTransform().TransformVectorNoScale(FVector(0.f, 1.f, 0.f)).GetSafeNormal2D();
			const float Delta = FMath::FindDeltaAngleDegrees(Fwd.Rotation().Yaw, To.Rotation().Yaw);
			// (someone behind: not over the shoulder, the head stays ahead)
			if (FMath::Abs(Delta) <= 110.f)
			{
				const float MaxYaw = static_cast<float>(TK::Speaking(Plan, C.Name, Clock) ? TK::SpeakerMaxYaw : TK::LookMaxYaw);
				WantYaw = FMath::Clamp(Delta, -MaxYaw, MaxYaw);
				WantPitch = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(To.Z, FMath::Max(1.0, To.Size2D()))) * 0.7f, -static_cast<float>(TK::LookMaxPitch), static_cast<float>(TK::LookMaxPitch));
			}
		}
		Anim->LookYaw = static_cast<float>(TK::Ease(Anim->LookYaw, WantYaw, Dt));
		Anim->LookPitch = static_cast<float>(TK::Ease(Anim->LookPitch, WantPitch, Dt));
		const float Pitch = Anim->LookPitch - static_cast<float>(P.NodDeg);
		Anim->Drive(static_cast<int32>(P.K), static_cast<float>(P.ClipTime), static_cast<float>(P.Weight), Anim->LookYaw, Pitch);
		if (bFilm)
			GFilm.Rows += FString::Printf(TEXT("{\"frame\":%d,\"t\":%.3f,\"who\":\"%s\",\"kind\":%d,\"weight\":%.3f,\"clip\":%.3f,\"yaw\":%.2f,\"pitch\":%.2f,\"look\":\"%s\"}\n"),
				GFilm.Frame, Clock, *Name, static_cast<int32>(P.K), P.Weight, P.ClipTime, Anim->LookYaw, Pitch, *Look);
	}
}

void LGTalk::FScene::End()
{
	for (const TPair<FString, TWeakObjectPtr<AActor>>& B : Bodies)
		if (AActor* A = B.Value.Get())
			if (USkeletalMeshComponent* Mesh = BodyMesh(A))
				if (ULGTalkAnim* Anim = Cast<ULGTalkAnim>(Mesh->GetAnimInstance())) Anim->Drive(0, 0.f, 0.f, Anim->LookYaw, Anim->LookPitch);
	Bodies.Reset();
	bOriginChecked = false;
	Plan = TK::Plan();
	bActive = false;
}

void LGTalk::FilmTick(UWorld* World, bool bInScene)
{
#if !UE_BUILD_SHIPPING   // (-devTalkFilm= is a recorder for our own runs: a store build writes no files and takes no shots)
	const FString& Dir = FilmDir();
	if (Dir.IsEmpty() || !World || (GFilm.bDone && GFilm.QuitIn < 0.f)) return;
	if (GFilm.QuitIn >= 0.f)
	{
		if ((GFilm.QuitIn -= FApp::GetDeltaTime()) < 0.f) FGenericPlatformMisc::RequestExit(false);
		return;
	}
	if (bInScene)
	{
		GFilm.bStarted = true;
		// (and the view each frame was drawn from, after every camera rule: cam.tsv, frame, location, rotation, fov)
		if (const APlayerCameraManager* PCM = UGameplayStatics::GetPlayerCameraManager(World, 0))
		{
			const FMinimalViewInfo V = PCM->GetCameraCacheView();
			GFilm.Cams += FString::Printf(TEXT("%d\t%.1f\t%.1f\t%.1f\t%.2f\t%.2f\t%.1f\n"), GFilm.Frame, V.Location.X, V.Location.Y, V.Location.Z, V.Rotation.Pitch, V.Rotation.Yaw, V.FOV);
		}
		FScreenshotRequest::RequestScreenshot(FPaths::Combine(Dir, FString::Printf(TEXT("f%05d.png"), GFilm.Frame++)), true, false);
		return;
	}
	if (GFilm.bStarted)
	{
		GFilm.bDone = true;
		FFileHelper::SaveStringToFile(GFilm.Rows, *FPaths::Combine(Dir, TEXT("talk.jsonl")));
		FFileHelper::SaveStringToFile(GFilm.Cams, *FPaths::Combine(Dir, TEXT("cam.tsv")));
		FFileHelper::SaveStringToFile(FString::Printf(TEXT("%d frames, lg.TalkBody %d\n"), GFilm.Frame, CVarTalkBody.GetValueOnGameThread()), *FPaths::Combine(Dir, TEXT("film-done.txt")));
		UE_LOG(LogLastGod, Log, TEXT("Talk film: %d frames in %s"), GFilm.Frame, *Dir);
		GFilm.QuitIn = 1.f;
	}
#endif
}
