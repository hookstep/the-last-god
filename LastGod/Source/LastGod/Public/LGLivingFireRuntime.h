// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Chapter One: the fire that speaks, stood up in the game. How it burns is LGCore/LGLivingFire.h (tested with no
// engine: Tests/LGChapterOneTests.cpp); this draws what that says in the temple's own flame material and lets it follow the voice
// that speaks from it. No particles, no new light, no new material; a whole fire is one mesh with three draws, one a colour.
//   KindleShrine   the old shrine's altar: the smooth yellow ball gives way to a fire in a ring of stones, from the level's
//                  start (Veyr's talk looks at it through the arch, and two later chapters come back to this place)
//   Stand, Burn    and the ring on the mountain gate's crown (LGPuzzle.cpp, lg.GateFlame), a small one without stones
//   Lend, Say      flames somebody else moves: the father's burning branch, the sword that becomes the chains (LGFatherRuntime.cpp)
// lg.LivingFire 0: the ball with its halo, as 1.0.49 showed it.
// lg.FireShot 0: the ending's second shot as it is keyed, past the fire.
#pragma once

#include <vector>
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LGCore/LGLivingFire.h"
#include "LGLivingFireRuntime.generated.h"

class UMaterialInstanceDynamic;
struct FMinimalViewInfo;
class UPointLightComponent;
class UProceduralMeshComponent;
class USceneComponent;
class UStaticMeshComponent;

UCLASS()
class LASTGOD_API ULGLivingFire : public UActorComponent
{
	GENERATED_BODY()

public:
	ULGLivingFire();
	static bool On();
	// its parts carry this: the rules that take a small thing away from between the lens and Arin leave it alone
	static FName StoryTag();
	// a fire that speaks is what this view is of: near, and in the middle of the picture
	static bool InShot(const UWorld* World, const FVector& Lens, const FRotator& Rot);
	// Chapter One's ending: its second shot, keyed past the fire, is taken on the fire (lg.FireShot; LGCore::LivingFire::CloseShot)
	static void AimEnding(const FString& Scene, FMinimalViewInfo& View);
	// a fire on Under's actor, its foot at Foot (world); Size 1 is the altar's, 70 cm in rest. Null, and nothing changed, when
	// the flame's material is not in this build
	static ULGLivingFire* Stand(USceneComponent* Under, const FVector& Foot, float Size, bool bStones);
	// flames on Under's actor that whoever has asked for them moves: what Say was told last is drawn, turned to the lens, until it
	// is told something else. At: the world place its centimetres count from
	static ULGLivingFire* Lend(USceneComponent* Under);
	void Say(const FVector& At, std::vector<LGCore::LivingFire::FLick> Now);
	// one tongue of such a fire: At its foot (world), Count what Say counts from, Up the way it burns, Tall how high (cm; 0: none),
	// Broad its card's width for its height (a flame is seen two thirds as wide as its card), Own: each bends in a time of its own
	static LGCore::LivingFire::FLick Tongue(const FVector& Count, const FVector& At, const FVector& Up, float Tall, float Broad, LGCore::LivingFire::EFlame Colour, int32 Own);
	// the flame's material in one of its colours, as bright as in rest
	static UMaterialInstanceDynamic* FlameIn(UObject* Outer, LGCore::LivingFire::EFlame Colour);
	// the ember ball of the old shrine gives way to a fire (again after the first time: it finds it burning). True while one burns
	static bool KindleShrine(UWorld* World);
	// how big it burns, times its own size; 0: out
	void Burn(double InTimes);
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	bool Weave(AActor* Owner, USceneComponent* Under);
	void Place();
	void Draw(const std::vector<LGCore::LivingFire::FLick>& Now, double Scale);
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Skin;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> FlameLooks; // (one for each LGCore::LivingFire::EFlame)
	TWeakObjectPtr<UPointLightComponent> Glow;
	TWeakObjectPtr<UStaticMeshComponent> Ball;   // what stood there before, hidden
	FVector Foot = FVector::ZeroVector;
	float Size = 1.f;
	bool bSpeaks = false, bLent = false;
	std::vector<LGCore::LivingFire::FLick> Told;
	TArray<float> SeenTo;                        // how far off each of them is seen, cm (0: from anywhere)
	double Clock = 0.0, Times = 1.0;
	LGCore::LivingFire::FVoice Voice;
	float Spoke = 0.f, Quiet = 0.f, Loudest = 0.f; // one line in the log for each time it has spoken
};
