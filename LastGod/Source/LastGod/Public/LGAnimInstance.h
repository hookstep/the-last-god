// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// body movement for Arin and the foes. ABP_LastGodArin / ABP_LastGodFoe are reparented onto this class
// (Scripts/import_characters.py reparent_abps); their graph (locomotion and the move montages) runs unchanged, then
// this instance works on its pose, natively:
//   stride matching  the clip's planted foot slides back at the clip's own pace; when the body moves at another speed
//                    the stride is stretched or shortened along the travel direction so the planted foot keeps still
//   foot IK          each foot onto the ground traced under it (two-bone IK thigh-calf-foot, the knee kept in its
//                    plane), the pelvis lowered to the lower foot, the sole tilted to the slope; faded out in the air,
//                    during the roll and while a foot swings
// It also measures how fast a planted foot slides in the world (QA: the move bot reports it as foot slide).
#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "BonePose.h"
#include "LGClipMix.h"
#include "LGCore/LGSteady.h"
#include "LGAnimInstance.generated.h"

// Seated combat keeps the riding clip under the upper body. Targets are component-space
// snapshots taken on the game thread, never reads from another mesh on an animation worker.
struct FLGSaddlePose
{
	float Weight = 0.f, Kick = 0.f, Turn = 0.f;
	bool bKickRight = false;
	FVector Wrist[2] = { FVector::ZeroVector, FVector::ZeroVector };
	FVector Elbow[2] = { FVector::ZeroVector, FVector::ZeroVector };
	float Punch[2] = {};
	FVector PunchDirection = FVector::ZeroVector;
	FVector Pelvis = FVector::ZeroVector, Boot = FVector::ZeroVector, Knee = FVector::ZeroVector;
};

// part 13 (FLGCoast::TickPose sets it; the numbers: LGCore/LGKneel.h): he is down on one knee before somebody. Trunk, legs
// and head are made by hand over whatever plays, the arms stay the wrists' own (FinWant). All in component space
struct FLGKneelPose
{
	float Weight = 0.f;                  // 0..1, how much of it shows
	float Lean = 14.f;                   // degrees his back leans forward
	float Nod = 0.f;                     // degrees his head is bent down on top of the look
	float Breath = 0.f;                  // degrees his chest is raised just now
	FVector Eyes = FVector::ZeroVector;  // what he looks at; zero: straight before him
};

// what the game thread traced this frame, for the evaluation
struct FLGFootInput
{
	FLGKneelPose Kneel;
	FLGSaddlePose Saddle;
	// a take held on him over whatever the graph plays (ULGAnimInstance::Take), and how much of it shows
	FLGClipMix Take;
	float TakeWeight = 0.f;
	float Weight = 0.f;            // 0..1, the whole IK pass
	float Ground[2] = { 0.f, 0.f };   // cm, the ground under each foot relative to the capsule's base (mesh space)
	FVector Normal[2] = { FVector::UpVector, FVector::UpVector }; // component space
	FVector Travel = FVector::ZeroVector; // component space, cm/s (horizontal)
	float StrideWeight = 0.f;      // 0..1: locomotion only (no montage, grounded, moving)
	float Grip = 0.f, GripPalmSign = 1.f;
	// a carried brand's handle line (component space; 0 right hand, 1 left) the fist turns to, and how much
	FVector GripAxis[2] = { FVector::DownVector, FVector::DownVector };
	float GripAxisWeight[2] = { 0.f, 0.f };
	float GripFromBind = 1.f;
	// part 13: a hand held out open (0 right, 1 left): the palm up, the fingers nearly straight along OpenDir (component space), whatever the grip is
	float Open[2] = { 0.f, 0.f };
	FVector OpenDir[2] = { FVector::ZeroVector, FVector::ZeroVector };
	float Upright = 0.f;              // degrees, already weighted by the ready stance's presence
	float MeshScaleZ = 1.f;
	float Crouch = 0.f;             // cm the pelvis sinks in a fight (the foot IK bends the knees to keep the soles down)
	// round 7: how much each arm (0 right, 1 left) hangs relaxed at the side with its carried brand (0 the clip's arm)
	float ArmsDown[2] = { 0.f, 0.f };
	// fold the hands' own skin away (the hand bone drawn at a hundredth of its size) under the gloves
	bool bFoldHands = false;
	float SaddleWeight = 0.f, SaddleStrike = 0.f;
	FVector RiderForward = FVector::ForwardVector;
	// (blade spec v2, 3 and 4): each arm (0 right, 1 left) solved by two-bone IK to a wrist target and an elbow pole
	// (component space) with this weight: the carried pose's grip centre and the guard's "Brands High"; the fist's turn
	// onto its handle may go to 180 degrees
	float Carry[2] = { 0.f, 0.f };
	FVector CarryWrist[2] = { FVector::ZeroVector, FVector::ZeroVector }, CarryPole[2] = { FVector::ZeroVector, FVector::ZeroVector };
	float GripTurnMax = 100.f;
	bool bNoCrouch = false;
	// the arms' length (upper arm and forearm together, 1 = the skeleton's own)
	float ArmScale = 1.f;
	// QA (the head's pose set): the head nodded down and turned by these degrees, shared over neck_01, neck_02 and
	// head, on top of whatever plays; 0 in play
	float SpineTurn = 0.f; // part 13
	float QaHeadPitch = 0.f, QaHeadYaw = 0.f;
	// the head's own width and depth against its height (1 = as the mesh's scale leaves it): see ULGAnimInstance::HeadWide
	float HeadWide = 1.f;
	// how much of the head's steadying applies (0 none), how slowly the steadied head follows the clip's, seconds,
	// and the furthest it may stand from the clip's, degrees: see ULGAnimInstance::HeadSteady
	float HeadSteady = 0.f, HeadSteadyTau = 0.25f, HeadSteadyMax = 15.f;
};

// the hand and its fifteen finger bones (index, middle, ring, little finger, thumb; 01-03), per side
namespace LGHands
{
	constexpr int32 Num = 16;
	LASTGOD_API FName Bone(int32 Side, int32 K);
	LASTGOD_API int32 Find(const FName& Name, int32& Side);
}

struct FLGAnimProxy : public FAnimInstanceProxy
{
	FLGAnimProxy() = default;
	explicit FLGAnimProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	FLGFootInput In;
	// written by the evaluation, read back on the game thread
	FVector FootWorld[2] = { FVector::ZeroVector, FVector::ZeroVector };
	float FootHeight[2] = { 0.f, 0.f };   // cm above the component base, after IK
	float ClipPace = 0.f;                 // cm/s: how fast the clip's planted foot slides back (before matching)
	float StrideScale = 1.f;
	// the hands' bones as posed, before the fold (component space; 0 right, 1 left)
	FTransform HandCS[2][LGHands::Num];
	bool bHandRecorded = false;

protected:
	virtual bool Evaluate_WithRoot(FPoseContext& Output, FAnimNode_Base* InRootNode) override;

private:
	void ApplyBody(FPoseContext& Output);
	void ApplyGrip(FCSPose<FCompactPose>& CS, const FBoneContainer& Bones);
	void ApplyUpright(FCSPose<FCompactPose>& CS, const FBoneContainer& Bones);
	void ApplyKneel(FPoseContext& Output); // part 13
	void ApplySpineTurn(FCSPose<FCompactPose>& CS, const FBoneContainer& Bones); // part 13: COVER
	void ApplyQaHead(FCSPose<FCompactPose>& CS, const FBoneContainer& Bones);
	void ApplyHeadWide(FCSPose<FCompactPose>& CS, const FBoneContainer& Bones);
	void ApplyHeadSteady(FCSPose<FCompactPose>& CS, const FBoneContainer& Bones);
	// (the slowly following copy of the head, component space: LGCore/LGSteady.h)
	LGCore::Steady::State SteadyHead;
	void ApplyArmsDown(FCSPose<FCompactPose>& CS, const FBoneContainer& Bones);
	void ApplyCarry(FCSPose<FCompactPose>& CS, const FBoneContainer& Bones);
	void FoldHands(FCSPose<FCompactPose>& CS, const FBoneContainer& Bones);
	FVector PrevFootCS[2] = { FVector::ZeroVector, FVector::ZeroVector };
	bool bHavePrev = false;
	// foot lock: a stance foot holds its world spot until the clip lifts it (Lock = how much of the hold applies)
	bool bLocked[2] = { false, false };
	FVector LockWorld[2] = { FVector::ZeroVector, FVector::ZeroVector };
	float Lock[2] = { 0.f, 0.f };
	float SmoothedRatio = 1.f;
};

UCLASS(Blueprintable)
class LASTGOD_API ULGAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body") bool bFootIK = true;
	// v3: a paired scene's clips are keyed on one flat floor; the feet's own ground would shift each pelvis
	bool bSceneClips = false;
	FLGSaddlePose Saddle;
	// a take: clips at the clock their owner keeps (ALGDrumback: the concept film's own motion on
	// the war-beast's back), laid over the graph's pose by this much. At 1 the body is the take's exactly, but for his grip
	// and his head's width: no foot IK, no carried arms, the skeleton's own arm length, as the film's body has them
	FLGClipMix Take;
	float TakeWeight = 0.f;
	// a lower, loaded stance while fighting (loops 31-35: "the hero stays upright with almost no knee bend")
	UPROPERTY(EditAnywhere, Category = "Body") float CrouchReady = 9.f;
	UPROPERTY(EditAnywhere, Category = "Body") float CrouchStrike = 15.f;
	float CrouchNow = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body") bool bStrideMatching = true;
	// true while the body hangs under a driver mesh with a pose (LGMotion.h): the AnimBP's locomotion then
	// retargets the driver's motion matching instead of its own state machine, and stride matching stands down
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Body") bool bUseDriver = false;
	// the hands close into a grip (0 open as the clip has them .. 1 a full fist): the retargeted clips hold the
	// fingers flat and splayed, which read as a mannequin's in every close shot
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body") float Grip = 0.8f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body") float GripPalmSign = 1.f;
	// (ULGTetherComponent sets them): each fist turns at the wrist (up to 100 degrees) so the line across its knuckles,
	// index to little finger, runs along the carried brand's handle (component space; 0 right, 1 left; weight 0..1)
	FVector GripAxisCS[2] = { FVector::DownVector, FVector::DownVector };
	float GripAxisWeight[2] = { 0.f, 0.f };
	// 1 (default) closes a carried brand's fist from the fingers' bind pose; 0 curls on top of the clip's
	float GripFromBind = 1.f;
	// (ULGTetherComponent sets it): each arm (0 right, 1 left) carries its brand relaxed at the side: the shoulder
	// down to a nearly straight arm, the fist at the hip a little forward and out (the idle clip held the left fist at the
	// chest); eased in only while no montage plays (attacks, the guard and the ready stance keep the clip's arms)
	bool bArmsDownWanted[2] = { false, false };
	float ArmsDownNow[2] = { 0.f, 0.f };
	// (ULGTetherComponent sets it): the hands' skin folded away under the gloves; the bones as posed before the fold
	// stay readable (HandBoneLocation), so the gloves and the brands follow the real fist
	bool bFoldHands = false;
	float SaddleWeight = 0.f, SaddleStrike = 0.f;
	bool HandBoneLocation(const FName& Name, FVector& Out) const;
	// (ULGTetherComponent sets them): per arm, the wanted IK weight (eased here: up over Rise seconds, down over
	// Fall), the wrist target and the elbow pole in component space; no fight crouch (the guard keeps the idle stance)
	float CarryWanted[2] = { 0.f, 0.f }, CarryNow[2] = { 0.f, 0.f }, CarryRise[2] = { 0.1f, 0.1f }, CarryFall[2] = { 0.16f, 0.16f };
	// part 13 (FLGCoast::TickPose): a hand held out open, 0 or 1, and where its fingers point; it opens as the Fin arm comes up
	float OpenWant[2] = { 0.f, 0.f }, OpenNow[2] = { 0.f, 0.f };
	FVector OpenDirCS[2] = { FVector::ZeroVector, FVector::ZeroVector };
	FVector CarryWristCS[2] = { FVector::ZeroVector, FVector::ZeroVector }, CarryPoleCS[2] = { FVector::ZeroVector, FVector::ZeroVector };
	float GripTurnMax = 100.f;
	bool bNoCrouch = false;
	// v3 (the Warden's finisher, LGHammerV3Runtime.cpp): each wrist held on the haft, over whatever the chains'
	// carry asks for (applied last, whatever order the two tick in): the wanted weight (eased in 0.1 s), the wrist target,
	// the elbow pole and the knuckles' line, component space
	float FinWant[2] = { 0.f, 0.f }, FinNow[2] = { 0.f, 0.f };
	// part 13, COVER: his shoulders turned over what he carries (degrees; eased here)
	float SpineTurn = 0.f, SpineTurnNow = 0.f;
	// part 13: on one knee before the Girl (FLGCoast::TickPose)
	FLGKneelPose Kneel;
	FVector FinWristCS[2] = { FVector::ZeroVector, FVector::ZeroVector }, FinPoleCS[2] = { FVector::ZeroVector, FVector::ZeroVector }, FinAxisCS[2] = { FVector::DownVector, FVector::DownVector };
	// degrees the spine and neck are straightened back while the standing ready stance plays (its capture leans
	// forward with the head bowed: "a limp lean" in the hero close-ups); Arin sets it, the foes keep 0
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body") float Upright = 0.f;
	// the elbow and the wrist set out along
	// their bones by this factor, before the grip, carry and foot IK see the pose; Arin sets it, the foes keep 1
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body") float ArmScale = 1.f;
	// QA only (LGTouch's "head_pose <down> <turn>"): the head nodded down and turned, degrees, for a head's clipping checks
	float QaHeadPitch = 0.f, QaHeadYaw = 0.f;
	// Arin's body mesh is scaled 1.12 wide and deep by 1.07 tall, and a head on it was drawn 4.7% wider for its
	// height than it was modelled. With the v7 head the head bone's own width and depth are scaled by this (1.07 / 1.12),
	// half of it in neck_02 and a quarter in neck_01, so the head keeps its modelled proportions and the neck eases into
	// the body's. 1 = off: every other head and every other character
	float HeadWide = 1.f;
	// (his head "keeps moving or shaking"): in the run the clips throw the head about, a nod of 18 degrees
	// every stride and up to 16 degrees in one frame at a start, a swerve or a stop. While he moves on the ground and is
	// not striking, the head (with its two neck bones) is drawn part of the way to a slowly following copy of itself, so
	// it stays more level while the body below keeps every frame of its motion. 0 = off: the foes and every other body.
	// Arin sets it; lg.HeadSteady scales it (0 = the clips' own head, for a before and after)
	float HeadSteady = 0.f;
	float HeadSteadyNow = 0.f;

	// QA: the stance foot's slide over the ground (cm/s: per quarter-second step, the slowest foot's world speed,
	// smoothed), and the clip's pace / the stride scale in use
	float GetFootSlide() const { return FootSlide; }
	float GetStrideScale() const { return StrideScale; }
	float GetClipPace() const { return ClipPace; }
	// each foot's height over the ground (cm, after IK) and world position from the last evaluation (0 right,
	// 1 left); false before the body has been evaluated
	bool GetFeet(float OutHeight[2], FVector OutWorld[2]) const
	{
		for (int32 I = 0; I < 2; ++I) { OutHeight[I] = FootHeightGame[I]; OutWorld[I] = FootWorldGame[I]; }
		return bFeetGame;
	}
	float FootHeightGame[2] = { 0.f, 0.f };
	FVector FootWorldGame[2] = { FVector::ZeroVector, FVector::ZeroVector };
	bool bFeetGame = false;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FLGAnimProxy(this); }
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override { delete static_cast<FLGAnimProxy*>(InProxy); }
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual void NativePostEvaluateAnimation() override;

private:
	FTransform HandCSGame[2][LGHands::Num];
	bool bHandGame = false;
	float Smoothed[2] = { 0.f, 0.f };
	float FeetUpFor = 0.f;     // (development only: how long a foot has been held as high as it goes)
	float Weight = 0.f;
	FVector PrevFootWorld[2] = { FVector::ZeroVector, FVector::ZeroVector };
	float FootSlide = 0.f, StrideScale = 1.f, ClipPace = 0.f;
	// the slowest foot's world speed within the current quarter second (one step): ~0 when the stance foot holds
	float WindowMin = 1e6f, WindowTime = 0.f;
	float UprightWeight = 0.f;
	float DebugTimer = 0.f;
};
