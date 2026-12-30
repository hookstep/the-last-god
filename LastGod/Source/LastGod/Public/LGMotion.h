// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the bodies' locomotion runs on the Game Animation Sample's motion matching (Epic's sample, not in this repository). Each character carries a hidden driver mesh (the sample's UEFN mannequin) running ABP_LGDriver,
// which the LGBuildAnimBP commandlet builds: a motion matching node over the sample's dense standing databases (picked
// here every update by movement state and gait) under a pose history that predicts the trajectory from the character
// movement, then a DefaultSlot for the sample's own montages (the ragdoll get-ups). The visible body (Arin's or a
// raider's mesh, attached under the driver) retargets that pose through RTG_UEFN_to_UE5_Mannequin in its own AnimBP,
// under its move montages and the native foot IK of ULGAnimInstance.
#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimNodeReference.h"
#include "Animation/AnimExecutionContext.h"
#include "LGMotion.generated.h"

class UPoseSearchDatabase;
class USkeletalMeshComponent;
class ACharacter;

UCLASS(Blueprintable)
class LASTGOD_API ULGDriverAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	// bound to the motion matching node's update (BlueprintThreadSafe): hands it the databases for this frame
	UFUNCTION(BlueprintCallable, Category = "LastGod", meta = (BlueprintThreadSafe))
	void UpdateMotionMatching(const FAnimUpdateContext& Context, const FAnimNodeReference& Node);

	// what the update picked (QA / the move bot): 0 idle, 1 walk, 2 run, 3 sprint
	int32 GetGait() const { return Gait; }

	// (LGFoeBody.cpp): whoever waits near Arin or comes on slowly goes crouched, on the sample's crouched walk, which
	// ships already and which nothing used; at the gaits of a walk and a slow run, and through a short stop, until it is given back
	void SetProwl(bool bOn) { bProwl = bOn; }
	static void AddReferencedObjects(UObject* InThis, FReferenceCollector& Collector);

protected:
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual void NativePostEvaluateAnimation() override;

private:
	UPROPERTY(Transient) TArray<TObjectPtr<UPoseSearchDatabase>> IdleSet;
	UPROPERTY(Transient) TArray<TObjectPtr<UPoseSearchDatabase>> WalkSet;
	UPROPERTY(Transient) TArray<TObjectPtr<UPoseSearchDatabase>> RunSet;
	UPROPERTY(Transient) TArray<TObjectPtr<UPoseSearchDatabase>> SprintSet;
	// standing still and not turning, the search keeps
	// to the standing idles; with the turns and stops in reach it looped Stand_Turn_045 on a body that never turned
	UPROPERTY(Transient) TArray<TObjectPtr<UPoseSearchDatabase>> CalmSet;
	// (AddReferencedObjects holds these, they are no properties: a cooked ABP_LGDriver is read by the order of this class's
	// properties, and one more would garble it in a test app that gets new code beside its old data, tools/app-update.sh)
	TArray<TObjectPtr<UPoseSearchDatabase>> ProwlSet, ProwlIdleSet;
	TArray<TObjectPtr<UPoseSearchDatabase>> StopSet; // (the stops and the idles, without the turns: LGCore::Stride::Stand)
	// written on the game thread, read by the thread-safe update
	int32 Gait = 0;
	bool bProwl = false;
	float StillTime = 0.f, LastYaw = 0.f, YawRate = 0.f;
	bool bCalm = false, bYawSeen = false;
	bool bTurns = false;
	// QA (lg.MotionMatchingDebug 1): what the node picked last update, logged by the game thread
	FString Picked;
	float PickedCost = 0.f, LogTimer = 0.f;
};

namespace LGMotion
{
	// the hidden driver mesh for a character (constructor): the visible GetMesh() is re-attached under it at
	// identity, so the driver takes the mesh's old offset from the capsule
	LASTGOD_API USkeletalMeshComponent* CreateDriver(ACharacter* Owner);
	// BeginPlay: gives the driver the sample's mannequin and ABP_LGDriver (lg.MotionMatching 0 leaves it empty, and the
	// body runs its v0.3 locomotion); false when either is missing
	LASTGOD_API bool SetupDriver(ACharacter* Owner);
	// the visible body's yaw under its parent: -90 under the capsule (the mannequin faces +Y), 0 under the driver
	LASTGOD_API float BodyBaseYaw(const USkeletalMeshComponent* Mesh);
	// sets the visible body's offset and rotation as they were authored, relative to the capsule (the lean, the strike
	// commit, the foe's reel), whichever parent it hangs under; Loc unset keeps where it is now
	LASTGOD_API void SetBodyActorSpace(USkeletalMeshComponent* Mesh, const FQuat& Rot, const FVector* Loc = nullptr);
	// plays one of the sample's montages on the driver (the get-ups); the body follows through the retarget
	LASTGOD_API float PlayOnDriver(ACharacter* Owner, const TCHAR* MontagePath, float Rate = 1.f);
	// a knockdown: the get-up capture held on its first frame (lying), then resumed to finish in Seconds; false/0 when
	// there is no driver pose
	LASTGOD_API bool HoldOnDriver(ACharacter* Owner, const TCHAR* MontagePath, float BlendIn = -1.f);
	LASTGOD_API float ResumeOnDriver(ACharacter* Owner, float Seconds);
	LASTGOD_API void StopOnDriver(ACharacter* Owner, float BlendOut = 0.25f);
	// a body killed where it lies: the driver's montage (the held get-up) paused where it is; its position (s),
	// or -1 when the driver plays none. SetPositionOnDriver moves the paused montage (the corpse sinks back down).
	LASTGOD_API float PauseOnDriver(ACharacter* Owner);
	LASTGOD_API void SetPositionOnDriver(ACharacter* Owner, float Position);
	// the driver's active montage weight (0..1; 1 with no montage), so a held frame is frozen only once fully in
	LASTGOD_API float DriverMontageWeight(ACharacter* Owner);
	// the driver's active (not blending out) montage position (s), or -1 when it plays none; nothing is paused
	LASTGOD_API float DriverMontagePosition(ACharacter* Owner);
	// a sample sequence looped on the driver's DefaultSlot (the airborne flail)
	LASTGOD_API bool LoopOnDriver(ACharacter* Owner, const TCHAR* SequencePath, float BlendIn = 0.12f);
	// the crouched walk on or off (ULGDriverAnimInstance::SetProwl); nothing without a driver: he walks upright
	LASTGOD_API void SetProwl(ACharacter* Owner, bool bOn);
}
