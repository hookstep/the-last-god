// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// A head with bones of its own (the long beard's chain, beard_01..03, from v7t).
//
// Arin's heads are separate meshes that take the body's pose as leader-pose followers, and the renderer draws a
// follower's extra bones rigid in their reference pose: nothing can move them. So a head that has the beard's chain
// runs this pose instead: every bone the body has is copied from the body's finished pose of the same frame, in
// component space, bone for bone by name (the head ticks after the body; the result on those bones is the follower's,
// to the last bit, so the neck's join holds), and the beard's three bones are hung by LGCore/LGBeard.h.
// Heads without the chain stay leader-pose followers (LG::AttachMetaFace picks).
#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "LGCore/LGBeard.h"
#include "LGHeadAnimInstance.generated.h"

struct FLGHeadAnimProxy : public FAnimInstanceProxy
{
	FLGHeadAnimProxy() = default;
	explicit FLGHeadAnimProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	// set on the game thread before each evaluation (ULGHeadAnimInstance::NativeUpdateAnimation)
	TArray<FTransform> Leader;      // the body's bones this frame, component space
	TArray<int32> Map;              // this mesh's bone -> the body's, or INDEX_NONE
	int32 BeardBone[3] = { INDEX_NONE, INDEX_NONE, INDEX_NONE };
	FTransform BeardCS[3];
	bool bBeard = false;

protected:
	virtual bool Evaluate(FPoseContext& Output) override;
};

UCLASS()
class LASTGOD_API ULGHeadAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	// the body whose pose this head takes (once, from LG::AttachMetaFace)
	void Follow(USkeletalMeshComponent* InBody);
	bool HasBeardBones() const { return bBeardBones; }
	// is the chain hung this frame (lg.BeardBones), or rigid on the head
	bool IsBeardHung() const { return bHung; }
	// QA: the least distance of the chain's joints' bodies from the chest (cm), the joints in the chest's frame, the
	// head's turn against the chest, its nod down, and the first bone's lean forward (degrees)
	float BeardClear = 0.f, BeardLean = 0.f, BeardDown = 0.f;
	// (round F) the turn about the chin that took the hang out of the chest and the shoulders, and how clear the lower
	// joints are of each: the chest, his left shoulder, his right
	float BeardSwing = 0.f;
	float BeardClearOf[3] = { 0.f, 0.f, 0.f };
	// (round G) the arms: how much of their capsules the chain is held out of (0 with lg.BeardArms off and out of a
	// swing, 1 in one with it on), and the least the lower joints stood clear of an arm's full capsule since QA last
	// asked (ArmLowTake reads it and starts again)
	float BeardArms = 0.f;
	float BeardArmLow = 1e9f;
	float ArmLowTake() { const float V = BeardArmLow; BeardArmLow = 1e9f; return V; }
	// the same over the frames he was swinging, how many those were, and in how many of them the chain was held out
	// of the arms' whole capsules
	float BeardArmLowIn = 1e9f;
	int32 BeardArmFrames = 0, BeardSwingFrames = 0;
	FString BeardArmWorst;
	FString ArmInTake() { const FString S = FString::Printf(TEXT("%.2f over %d frames swinging, %d of them held out of the arms; worst: %s"), BeardArmLowIn, BeardSwingFrames, BeardArmFrames, *BeardArmWorst); BeardArmLowIn = 1e9f; BeardArmFrames = BeardSwingFrames = 0; BeardArmWorst.Reset(); return S; }
	FVector BeardTip = FVector::ZeroVector;
	FVector BeardJoint[4] = { FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector };   // the chest's frame
	float BeardBoneTurn[3] = { 0.f, 0.f, 0.f };   // each bone's turn from its reference orientation, degrees
	float BeardTurnDeg = 0.f;

	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FLGHeadAnimProxy(this); }
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override { delete static_cast<FLGHeadAnimProxy*>(InProxy); }

private:
	void Bind();
	TWeakObjectPtr<USkeletalMeshComponent> Body;
	TWeakObjectPtr<const USkeletalMesh> BoundHead, BoundBody;
	TArray<int32> Map;
	int32 BeardBone[3] = { INDEX_NONE, INDEX_NONE, INDEX_NONE };
	// the chain's bones as they rest, this mesh's component space; which of each bone's own axes runs along it
	FTransform BeardRef[3];
	int32 BeardLong[3] = { 0, 0, 0 };
	int32 BodyHead = INDEX_NONE, BodyChest = INDEX_NONE;
	FTransform BodyHeadRef, BodyChestRef;
	// the shoulders' capsules ride spine_05 at the neck's end and each clavicle at the arm's
	int32 BodyNeckBase = INDEX_NONE, BodyClavicle[2] = { INDEX_NONE, INDEX_NONE };
	FTransform BodyNeckBaseRef, BodyClavicleRef[2];
	// the arms' joints, left then right: shoulder, elbow, wrist
	int32 BodyArm[2][3] = { { INDEX_NONE, INDEX_NONE, INDEX_NONE }, { INDEX_NONE, INDEX_NONE, INDEX_NONE } };
	bool bBeardBones = false, bHung = false;
	LGCore::Beard::Rest Rest;
	LGCore::Beard::Chain Chain;
	FVector ChinWas = FVector::ZeroVector, ChinVel = FVector::ZeroVector;
	bool bChinWas = false;
};
