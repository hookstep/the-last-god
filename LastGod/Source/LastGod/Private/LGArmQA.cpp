// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// QA (-devArmQA=<dir>): Arin's arms at idle, jog and sprint. He stands 4 s, jogs 6 s and sprints 6 s on a wide
// circle; in each gait the arms are measured on the visible body (component space: upper arm, forearm, shoulder-to-
// wrist reach and how far the elbow folds it, the wrist's drop below the shoulder and its distance out from the body)
// against the same on the hidden reference skeleton (the motion-matching driver), each over the body's own height, and
// a still is shot from the side and from the front. Writes <dir>/arms.jsonl and <dir>/<gait>-<side|front>.png, then
// quits.
#include "LGArmQA.h"
#include "LastGod.h"
#include "LGCharacter.h"

#include "Camera/CameraActor.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

namespace
{
	struct FArm { float Upper = 0, Fore = 0, Reach = 0, Drop = 0, Out = 0; };

	bool Measure(const USkeletalMeshComponent* M, int32 Side, FArm& A, float& Height)
	{
		if (!M) return false;
		const TCHAR* S = Side == 0 ? TEXT("_r") : TEXT("_l");
		const FName Up(*(FString(TEXT("upperarm")) + S)), Lo(*(FString(TEXT("lowerarm")) + S)), Ha(*(FString(TEXT("hand")) + S));
		if (M->GetBoneIndex(Up) == INDEX_NONE || M->GetBoneIndex(Ha) == INDEX_NONE) return false;
		const FVector U = M->GetSocketTransform(Up, RTS_Component).GetLocation(), L = M->GetSocketTransform(Lo, RTS_Component).GetLocation(), H = M->GetSocketTransform(Ha, RTS_Component).GetLocation();
		const FVector Pel = M->GetSocketTransform(TEXT("pelvis"), RTS_Component).GetLocation();
		const FVector Head = M->GetSocketTransform(TEXT("head"), RTS_Component).GetLocation();
		A.Upper = static_cast<float>(FVector::Dist(U, L));
		A.Fore = static_cast<float>(FVector::Dist(L, H));
		A.Reach = static_cast<float>(FVector::Dist(U, H));
		A.Drop = static_cast<float>(U.Z - H.Z);
		A.Out = static_cast<float>(FVector::Dist2D(H, Pel));
		// the body's height: feet (component base) to the head bone
		Height = static_cast<float>(Head.Z);
		return true;
	}

	FString Json(const TCHAR* Who, const FArm& A, float H)
	{
		return FString::Printf(TEXT("\"%s\":{\"upper\":%.2f,\"fore\":%.2f,\"length\":%.2f,\"reach\":%.2f,\"fold\":%.3f,\"drop\":%.2f,\"out\":%.2f,\"height\":%.2f,\"length_over_height\":%.4f,\"reach_over_height\":%.4f}"),
			Who, A.Upper, A.Fore, A.Upper + A.Fore, A.Reach, A.Upper + A.Fore > 0 ? A.Reach / (A.Upper + A.Fore) : 0.f, A.Drop, A.Out, H, H > 0 ? (A.Upper + A.Fore) / H : 0.f, H > 0 ? A.Reach / H : 0.f);
	}
}

bool FLGArmQA::IsOn()
{
#if !UE_BUILD_SHIPPING // store builds carry no test writers (Tools/shipping_strip_gate.py)
	static const bool bOn = FParse::Param(LGLaunch::Line(), TEXT("devArmQA")) || FCString::Strifind(LGLaunch::Line(), TEXT("devArmQA=")) != nullptr;
#else
	static const bool bOn = false;
#endif
	return bOn;
}

void FLGArmQA::Tick(ALGCharacter* A, float Dt)
{
	if (!A || bDone) return;
	if (Dir.IsEmpty())
	{
#if !UE_BUILD_SHIPPING // store builds carry no test writers (Tools/shipping_strip_gate.py)
		FParse::Value(LGLaunch::Line(), TEXT("devArmQA="), Dir);
#endif
		IFileManager::Get().MakeDirectory(*Dir, true);
	}
	if (A->IsCinematic()) return;
	APlayerController* PC = Cast<APlayerController>(A->GetController());
	if (!PC) return;
	T += Dt;
	// the gaits: 0-4 s idle, 4-10 s jog, 10-16 s sprint; the circle turns 50 degrees a second (a 7-8 m circle, in the open)
	const int32 Gait = T < 4.f ? 0 : T < 10.f ? 1 : T < 16.f ? 2 : 3;
	if (Gait == 3)
	{
		A->BotMove(FVector2D::ZeroVector);
		A->SetSprintForQA(false);
		bDone = true;
#if !UE_BUILD_SHIPPING // store builds carry no test writers (Tools/shipping_strip_gate.py)
		FFileHelper::SaveStringToFile(Lines, *FPaths::Combine(Dir, TEXT("arms.jsonl")));
#endif
		UE_LOG(LogLastGod, Log, TEXT("LGArmQA: done, %s"), *Dir);
		FGenericPlatformMisc::RequestExit(false);
		return;
	}
	// each gait from the same open spot (the first circle ended against the gorge wall)
	if (T <= Dt) Start = A->GetActorLocation();
	if (Gait != LastGait)
	{
		LastGait = Gait;
		A->SetActorLocation(Start, false, nullptr, ETeleportType::TeleportPhysics);
		Heading = A->GetActorRotation().Yaw;
	}
	if (Gait > 0)
	{
		Heading += 50.f * Dt;
		const FRotator Yaw(0.f, Heading, 0.f);
		// world direction as the move input (forward = camera forward: the QA camera is not the play camera, so the input
		// is given in the character's own frame: always ahead, the body turns with the heading)
		A->SetActorRotation(Yaw);
		PC->SetControlRotation(Yaw);
		A->BotMove(FVector2D(0.f, 1.f));
		A->SetSprintForQA(Gait == 2);
	}
	// the stills: a camera beside him (his right) and before him, at chest height, 4.5 m off
	if (!Cam) Cam = A->GetWorld()->SpawnActor<ACameraActor>(A->GetActorLocation(), FRotator::ZeroRotator);
	const float Phase = Gait == 0 ? T : Gait == 1 ? T - 4.f : T - 10.f;
	const bool bFront = FMath::Fmod(Phase, 2.f) >= 1.f;
	const FVector Fwd = A->GetActorForwardVector(), Right = A->GetActorRightVector();
	const FVector Chest = A->GetActorLocation() + FVector(0, 0, 20.f);
	const FVector From = Chest + (bFront ? Fwd : Right) * 450.f;
	Cam->SetActorLocationAndRotation(From, (Chest - From).Rotation());
	if (PC->GetViewTarget() != Cam) PC->SetViewTarget(Cam);
	// measure every frame of the gait's second half; a still of each side at its middle
	const TCHAR* Names[3] = { TEXT("idle"), TEXT("jog"), TEXT("sprint") };
	const float Len = Gait == 0 ? 4.f : 6.f;
	if (Phase > Len * 0.5f)
	{
		USkeletalMeshComponent* Body = A->GetMesh();
		USkeletalMeshComponent* Ref = nullptr;
		TArray<USkeletalMeshComponent*> Meshes;
		A->GetComponents<USkeletalMeshComponent>(Meshes);
		for (USkeletalMeshComponent* M : Meshes)
			if (M != Body && !M->ComponentHasTag(TEXT("LGProp")) && M->GetBoneIndex(TEXT("upperarm_l")) != INDEX_NONE && M->GetBoneIndex(TEXT("hand_l")) != INDEX_NONE) { Ref = M; break; }
		for (int32 Side = 0; Side < 2; ++Side)
		{
			FArm B, R;
			float HB = 0, HR = 0;
			if (!Measure(Body, Side, B, HB)) continue;
			const bool bRef = Measure(Ref, Side, R, HR);
			Lines += FString::Printf(TEXT("{\"t\":%.3f,\"gait\":\"%s\",\"speed\":%.2f,\"side\":\"%s\",%s%s%s}\n"), T, Names[Gait], A->GetVelocity().Size2D() / 100.f, Side ? TEXT("left") : TEXT("right"),
				*Json(TEXT("body"), B, HB), bRef ? TEXT(",") : TEXT(""), bRef ? *Json(TEXT("reference"), R, HR) : TEXT(""));
		}
	}
	const float ShotAt = Len * 0.5f + 0.5f;
	for (int32 K = 0; K < 2; ++K)
	{
		// (the side still in an odd half-second window, the front one in an even one, after the camera has moved)
		const float At = ShotAt + K * 1.0f + 0.4f;
		const FString Key = FString::Printf(TEXT("%s-%s"), Names[Gait], ((static_cast<int32>(FMath::FloorToFloat(At)) % 2) == 1) ? TEXT("front") : TEXT("side"));
		if (Phase >= At && !Shot.Contains(Key))
		{
			Shot.Add(Key);
			FScreenshotRequest::RequestScreenshot(FPaths::Combine(Dir, Key + TEXT(".png")), false, false);
		}
	}
}
