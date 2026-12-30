// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the scene people's talk (their hands and fingers never rested while they spoke). The rules are LGCore/LGTalk.h (tested: Tests/LGTalkTests.cpp);
// this is their body:
//   ULGTalkAnim     a scene person's anim instance: the rest clip looping (the plain idle) at its own calm pace, one
//                   gesture clip blended over the left arm (clavicle down, a quarter of it in
//                   the upper spine) by the plan's weight at the plan's clip time, and the head turned to whoever the
//                   plan says the person looks at, with the plan's nods and beats
//   LGTalk::FScene  a scene's (or an in-play line's) plan: made from its lines and the people in it, ticked with the
//                   scene's own clock by the director
// lg.TalkBody 0: the people play UAL1 Idle_Talking_Loop throughout as before (the before of a before/after).
// QA: -devTalkFilm=<dir> writes every frame of the first scene that plays (with its subtitles) as <dir>/f00000.png..., and
// <dir>/talk.jsonl (each frame, each person: the gesture, its weight and clip time, the head's turn); the game quits
// after it.
#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "LGCore/LGTalk.h"
#include "LGLaterOpen.h"
#include "LGTalkRuntime.generated.h"

class UAnimSequenceBase;
class USkeletalMeshComponent;
struct FLGLine;

struct FLGTalkProxy : public FAnimInstanceProxy
{
	FLGTalkProxy() = default;
	explicit FLGTalkProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}
	const UAnimSequenceBase* Rest = nullptr;
	const UAnimSequenceBase* Gesture = nullptr;
	float RestTime = 0.f, GestureTime = 0.f, GestureWeight = 0.f, HeadYaw = 0.f, HeadPitch = 0.f;
	FLGFolkIn Folk; // (part 13: how he stands under it, LGFolkRuntime.h; Stance 0: as the rest clip has him)
	virtual bool Evaluate(FPoseContext& Output) override;
};

UCLASS()
class LASTGOD_API ULGTalkAnim : public UAnimInstance
{
	GENERATED_BODY()
public:
	// the rest clip, the gesture clips (by LGCore::Talk::Kind), where in the rest clip this person starts (0..1)
	void Setup(UAnimSequenceBase* InRest, const TArray<UAnimSequenceBase*>& InGestures, float Phase);
	// this frame: the gesture (a Kind), its clip time and weight, the head's turn and pitch (degrees, up positive)
	void Drive(int32 Kind, float ClipTime, float Weight, float HeadYaw, float HeadPitch);
	// the head's eased turn (the scene keeps it between frames here, on the body)
	float LookYaw = 0.f, LookPitch = 0.f;
	// part 13 ("folk" on a person who speaks): the legs, the hips and the arms of somebody who stands and waits, under the gestures
	FLGFolkIn Folk;
	UPROPERTY() TObjectPtr<UAnimSequenceBase> RestClip;
	UPROPERTY() TArray<TObjectPtr<UAnimSequenceBase>> GestureClips;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FLGTalkProxy(this); }
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override { delete static_cast<FLGTalkProxy*>(InProxy); }
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

private:
	float RestClock = 0.f;
};

namespace LGTalk
{
	LASTGOD_API bool On();
	// a scene person's clip that the talk body plays instead (the talking loop)
	LASTGOD_API bool Takes(const FString& Anim);
	// the person's body on the talk anim instance with their rest and gesture clips; false (nothing changed) when a clip
	// is missing
	LASTGOD_API bool Dress(USkeletalMeshComponent* C, const FString& Name);

	class LASTGOD_API FScene
	{
	public:
		// the plan for these lines (At: seconds on the clock Tick is given) and these people (the ones on the talk body)
		void Begin(const TArray<FLGLine>& Lines, const TMap<FString, TWeakObjectPtr<AActor>>& People, const TMap<FString, TWeakObjectPtr<AActor>>& More);
		// this person has a new body from now on (nobody of the plan by that name: nothing)
		void Take(const FString& Name, AActor* Body);
		void Tick(UWorld* World, float Clock, float Dt);
		// the plan is over: the hands left at rest (the heads stay where they look)
		void End();
		bool IsActive() const { return bActive; }

	private:
		LGCore::Talk::Plan Plan;
		TMap<FString, TWeakObjectPtr<AActor>> Bodies;
		bool bActive = false;
		bool bOriginChecked = false; // the staged scene's check for bodies at the world's origin, once
	};

	// QA (-devTalkFilm=<dir>): a frame of the scene playing, every tick; the game quits once it is over
	LASTGOD_API void FilmTick(UWorld* World, bool bInScene);
}
