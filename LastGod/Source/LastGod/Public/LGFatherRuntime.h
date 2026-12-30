// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Chapter One: the father's body. What he does, where and when is LGCore/LGFatherRaid.h (tested with no engine:
// Tests/LGFatherRaidTests.cpp); this plays it and decides nothing.
//   ULGFatherAnim   his anim instance: the plan's clips laid over one another, the arm that holds the sword out over them, his
//                   head turned to what he looks at, his right hand closed round what it holds and the free one loose
//   ULGFatherBody   on the body the map stands by the well: moves him over the ground, holds the burning log, makes his sounds
//   LGFirstRaid     the raid's three raiders are not in the pictures of its scene, and there from the first picture of play
// ALGGameMode carries the plan along with the chapter's stages: StageFatherRaid, TickFatherRaid, FatherStillUp (all three in
// LGFatherRuntime.cpp).
// lg.FatherRaid 0: he stands by the well with his arms folded, as the map saved him and as 1.0.49 showed him.
// lg.FatherStruck 0: no blow of the raid catches him; the raid won, he comes back and goes down by the well.
// lg.FatherSword 0: he has no sword to give, and Arin holds the burning chains through the whole of the raid's scene.
// lg.RaidersWait 0: the three stand in the scene like posts, one in the lane, one between father and son.
#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Components/ActorComponent.h"
#include "LGCore/LGFatherRaid.h"
#include "LGFatherRuntime.generated.h"

class ALGCharacter;
class ALGEnemy;
class ASkeletalMeshActor;
class UAnimSequenceBase;
class UAudioComponent;
class UMaterialInstanceDynamic;
class USkeletalMesh;
class USkeletalMeshComponent;
class USoundWave;
class UStaticMeshComponent;

// a finger's joint bent round what the hand holds: its turn in its parent's frame
struct FLGFistJoint
{
	FName Bone;
	FQuat Turn = FQuat::Identity;
};

struct FLGFatherProxy : public FAnimInstanceProxy
{
	FLGFatherProxy() = default;
	explicit FLGFatherProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}
	struct FLay
	{
		const UAnimSequenceBase* Clip = nullptr;
		float At = 0.f, Share = 1.f;
	};
	FLay Lay[LGCore::FatherRaid::MaxShow];
	int32 Num = 0;
	FLay Arm{ nullptr, 0.f, 0.f };           // over all of them, on his right arm alone: the sword held out while he walks
	float HeadYaw = 0.f, Fist = 0.f, Loose = 0.f;
	TArray<FLGFistJoint> Joints, Free;       // the closed right hand; the left one, bent only as much as a hand at rest is
	virtual bool Evaluate(FPoseContext& Output) override;
};

UCLASS()
class LASTGOD_API ULGFatherAnim : public UAnimInstance
{
	GENERATED_BODY()

public:
	// the plan's clips in its own order, and the joints of the closed hand and of the free one
	void Setup(const TArray<TObjectPtr<UAnimSequenceBase>>& InClips, const TArray<FLGFistJoint>& Joints, const TArray<FLGFistJoint>& Free);
	// this step of the plan; Fist 0..1: how far his right hand is closed
	void Show(const LGCore::FatherRaid::FPlan& Plan, float HeadShare, float Fist);
	// after Show: this clip alone in place of the plan's, at this second of it (his hands stay his own, as over them all)
	void Hold(const UAnimSequenceBase* Clip, float At);
	UPROPERTY() TArray<TObjectPtr<UAnimSequenceBase>> Clips;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FLGFatherProxy(this); }
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override { delete static_cast<FLGFatherProxy*>(InProxy); }
};

UCLASS()
class LASTGOD_API ULGFatherBody : public UActorComponent
{
	GENERATED_BODY()

public:
	ULGFatherBody();
	// on the map's father; nullptr when a clip or a bone is missing (he then stays as the map has him)
	static ULGFatherBody* Take(ASkeletalMeshActor* Father);
	void Start(LGCore::FatherRaid::EStart How, const FVector& Arin);
	// one frame of the plan. Others: the bodies his footing looks through; bQuiet: behind the title he makes no sound
	void Step(const LGCore::FatherRaid::FWorld& World, const TArray<AActor*>& Others, bool bQuiet);
	const LGCore::FatherRaid::FPlan& GetPlan() const { return Plan; }
	// he went down in the raid and lies where his scene looks for him
	bool HasFallen() const { return Plan.IsHurt() && Plan.ReadyForScene(); }
	// his scene has begun: the game mode lays him (ALGGameMode::LayFather); Breathe: and from then on he breathes where he lies
	void HandOver();
	void Breathe(float Dt);
	bool IsHandedOver() const { return bHandedOver; }
	// he has been taken up the mountain and is not seen again in this chapter: nothing of him is worked on any more
	static void Rest(const AActor* Father);

	// ---- his sword: in his hand from the level's start, in his son's from the scene's word on, and as the scene ends it goes
	// up in Arin's own fire and the chains are there ("(line)")
	// the raid's scene begins: Arin's hands are empty. True: the blades are born in it (LGForgeRuntime.h)
	bool EmptyHands(ALGCharacter* Arin, const class ALGChapterDirector* Director);
	bool HasForge() const { return Forge != nullptr; }
	// the ash has him (LS_C1_Awakening): this clip alone, at this second of it, after Breathe. False: he is not posed here
	bool Carry(const UAnimSequenceBase* Clip, float At);
	// right after a step of the plan: Arin puts his hand out, the sword changes hands in the same picture
	void PassSword(ALGCharacter* Arin);
	// every frame, whatever becomes of his father: Arin's hands are his own again once the scene is over or skipped
	// (SceneT: the raid scene's second in this frame's picture)
	void TickSword(ALGCharacter* Arin, bool bInScene, float Dt, double SceneT);

private:
	bool Install();
	void Place(bool bCut, float Dt, const TArray<AActor*>& Others);
	bool Ground(const FVector& At, const TArray<AActor*>& Others, float& OutZ) const;
	void Sounds(bool bQuiet);
	void BuildSword();
	bool HoldsSword() const { return Sword && Plan.bSword; }
	FTransform GiftNow(const ALGCharacter* Arin) const;
	void BuildGiftFire();
	void BurnGift(const ALGCharacter* Arin, float K);
	void BuildLog();
	FTransform LogAtRest() const;
	void HoldLog(bool bAtOnce);
	void DropLog();
	void TickLog(float Dt);

	LGCore::FatherRaid::FPlan Plan;
	LGCore::FatherRaid::EAct LastAct = LGCore::FatherRaid::EAct::Watch;
	bool bHandedOver = false, bBreathes = false;
	float GroundZ = 0.f, Fist = 0.f, RaidFor = 0.f, StillMost = 0.f;
	UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> Body;
	UPROPERTY(Transient) TArray<TObjectPtr<UAnimSequenceBase>> Clips;
	TArray<FLGFistJoint> Joints, Free;

	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Sword;
	// Arin's side of it: his hands empty, the sword in his left hand, the sword burning away
	enum class EGift : uint8 { None, Empty, Held, Burns };
	EGift Gift = EGift::None;
	bool bGiftBurns = false;                 // (he had it when the scene ended)
	float GiftT = 0.f;
	FTransform GiftFrom, GiftGrip;           // the sword in Arin's hand, in centimetres: where his father's hand left it, and its place in his fist
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GiftSteel; // its blade: it glows as it burns
	UPROPERTY(Transient) TObjectPtr<class ULGLivingFire> GiftFire;
	UPROPERTY(Transient) TObjectPtr<class ULGForge> Forge; // (this raid's scene shows it; null: it ends before it)
	UPROPERTY(Transient) TObjectPtr<USoundWave> GiftSound; // (kept from before the scene on: no file is read in the picture the sword changes hands in)

	// the burning log: in the fire, in his hand, on the ground
	enum class ELog : uint8 { InFire, InHand, Falls, Lies };
	ELog LogIs = ELog::InFire;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Log;
	UPROPERTY(Transient) TObjectPtr<class ULGLivingFire> LogFlames;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> LogSound;
	FTransform LogGrip, LogFrom, LogTo;      // its place in his hand; where a move of it starts and ends
	float LogT = 0.f, LogFire = 1.f, LogFallFor = 0.4f;
	FVector FlameWas = FVector::ZeroVector, FlameWind = FVector::ZeroVector;
};

namespace LGFirstRaid
{
	// right after they are put into the level, the scene about to begin: they wait unseen
	LASTGOD_API void KeepOut(const TArray<TObjectPtr<ALGEnemy>>& Raiders);
	// the scene is over, skipped, or was never there: they stand where they were put (nothing for whoever did not wait)
	LASTGOD_API void LetIn(const TArray<TObjectPtr<ALGEnemy>>& Raiders);
}
