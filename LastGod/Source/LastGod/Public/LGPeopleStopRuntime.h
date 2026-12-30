// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// (whoever walks into a person stops there): Arin kept out of the people of the
// story, who are bodies without collision (the rule and its numbers: LGCore/LGPeopleStop.h). One place for all of them: the father, a
// scene's people who wait or stay, those who walk along, the seated, the map's villagers: every ASkeletalMeshActor of human shape as it
// is spawned or comes with a level, and the few that are actors of their own. Foes have capsules and are none of its business.
// It runs right after his movement and before his body is posed, and once more after a roll's or a blow's own step (ALGCharacter::Tick).
// lg.PeopleStop 0: as before, he walks through everybody.
// QA (not in a store build): -devPeopleWalk=<file.tsv> walks him at everybody near him from four sides, PASS or FAIL each, and quits.
//   -devPeopleWalkAt=<s> (6) of play first; -devPeopleWalkRange=<m> (60) round him; -devPeopleWalkWait=<s> (240) until somebody is there
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LGCore/LGPeopleStop.h"
#include "LGPeopleStopRuntime.generated.h"

class ALGCharacter;
class ULevel;
class UPrimitiveComponent;
class USkeletalMesh;

UCLASS()
class LASTGOD_API ULGPeopleStop : public UActorComponent
{
	GENERATED_BODY()

public:
	ULGPeopleStop();
	static void Install(ALGCharacter* Arin);
	// a roll, a step aside, a knock or a lunge has moved him since: the same frame again
	static void After(ALGCharacter* Arin);
	// Body's name in the log lines (a tag of its own; any actor)
	static void Name(AActor* Body, const FString& Who);

	virtual void TickComponent(float Dt, ELevelTick Type, FActorComponentTickFunction* Tick) override;

protected:
	virtual void OnRegister() override;
	virtual void OnUnregister() override;

private:
	struct FPerson
	{
		TWeakObjectPtr<AActor> Who;
		TWeakObjectPtr<UPrimitiveComponent> Body;
		TWeakObjectPtr<const USkeletalMesh> Mesh;      // the bones below are this one's
		int32 Id = 0, Pelvis = INDEX_NONE, Head = INDEX_NONE, FootL = INDEX_NONE, FootR = INDEX_NONE;
		bool bHuman = false, bOff = false, bTouched = false, bGave = false;
		FVector2D Off = FVector2D::ZeroVector;         // his middle, from the actor's place (one who sits is behind his feet)
		FVector2D Was = FVector2D::ZeroVector;
		uint64 SeenAt = 0;
		double WalksUntil = 0.0;
	};
	ALGCharacter* Arin() const;
	bool Active() const;
	void Take(AActor* A);
	void TakeAll();
	void OnLevel(ULevel* Level, UWorld* World);
	bool Stands(FPerson& P, float Dt, float FeetZ, float HeadZ, LGCore::PeopleStop::FBody& Out);
	void Run(float Dt);
	void Move(const LGCore::PeopleStop::FOut& Out, const LGCore::PeopleStop::FBody* Near, int32 Num);
	FString NameOf(const FPerson& P) const;

	TArray<FPerson> People;
	LGCore::PeopleStop::FRule Rule;
	FVector Last = FVector::ZeroVector;
	int32 NextId = 1;
	bool bOn = false;
	FDelegateHandle Spawned, LevelIn;
#if !UE_BUILD_SHIPPING
	friend struct FLGPeopleWalk;
#endif
};
