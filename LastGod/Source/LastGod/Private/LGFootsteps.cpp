// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGFootsteps.h"
#include "LastGod.h"
#include "LGAnimInstance.h"
#include "LGAudio.h"
#include "LGBareFeetRuntime.h"

#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	struct FSurfaces
	{
		TMap<FString, FName> Defaults;
		TArray<TPair<FString, FName>> Rules;
		bool bLoaded = false;
	};

	const FSurfaces& Table()
	{
		static FSurfaces T;
		if (T.bLoaded) return T;
		T.bLoaded = true;
		FString Text;
		TSharedPtr<FJsonObject> Root;
		if (!FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / TEXT("Data/Surfaces.json"))) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root) return T;
		const TSharedPtr<FJsonObject>* D = nullptr;
		if (Root->TryGetObjectField(TEXT("defaults"), D))
			for (const TPair<FString, TSharedPtr<FJsonValue>> It : (*D)->Values) T.Defaults.Add(It.Key, FName(*It.Value->AsString()));
		const TArray<TSharedPtr<FJsonValue>>* R = nullptr;
		if (Root->TryGetArrayField(TEXT("rules"), R))
			for (const TSharedPtr<FJsonValue>& V : *R)
				if (const TSharedPtr<FJsonObject> O = V->AsObject())
					T.Rules.Emplace(O->GetStringField(TEXT("match")).ToLower(), FName(*O->GetStringField(TEXT("surface"))));
		return T;
	}
}

namespace LGFootsteps
{
	FName SurfaceAt(const UWorld* World, const FVector& At, const AActor* Ignore, FString* What)
	{
		const FSurfaces& T = Table();
		FName Default = TEXT("snow");
		if (World)
			if (const FName* D = T.Defaults.Find(World->GetMapName().Replace(*World->StreamingLevelsPrefix, TEXT("")))) Default = *D;
		if (!World) return Default;
		FHitResult Hit;
		FCollisionQueryParams Q(TEXT("LGFootstep"), false, Ignore);
		Q.bReturnPhysicalMaterial = true;
		if (!World->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 40.f), At - FVector(0, 0, 120.f), ECC_Visibility, Q))
		{
			if (What) *What = TEXT("(nothing under the foot: the map's default)");
			return Default;
		}
		FString Names;
		if (const UPhysicalMaterial* PM = Hit.PhysMaterial.Get()) Names += PM->GetName() + TEXT(" ");
		if (const UPrimitiveComponent* C = Hit.GetComponent())
			if (const UMaterialInterface* M = C->GetMaterial(FMath::Max<int32>(0, Hit.ElementIndex))) Names += M->GetName() + TEXT(" ");
		if (const UStaticMeshComponent* SM = Cast<UStaticMeshComponent>(Hit.GetComponent()); SM && SM->GetStaticMesh()) Names += SM->GetStaticMesh()->GetName() + TEXT(" ");
		if (const UPrimitiveComponent* C = Hit.GetComponent()) Names += C->GetName() + TEXT(" ");
		if (const AActor* A = Hit.GetActor()) Names += A->GetName();
		const FString Low = Names.ToLower();
		for (const TPair<FString, FName>& R : T.Rules)
			if (Low.Contains(R.Key))
			{
				if (What) *What = Names;
				return R.Value;
			}
		if (What) *What = Names + TEXT(" (default)");
		return Default;
	}

	void Tick(ACharacter* Body, FState& S, float Dt, bool bCanStep, const TCHAR* Family, bool bGiant)
	{
		if (!Body || Dt <= 0.f) return;
		const UCharacterMovementComponent* Move = Body->GetCharacterMovement();
		const bool bGrounded = Move && Move->IsMovingOnGround();
		const float Speed = Body->GetVelocity().Size2D() / 100.f;
		const bool bWalking = bGrounded && bCanStep && Speed > 0.4f;
		// the level by gait: a walk, a jog, a sprint
		const float Gait = Speed < 2.5f ? 0.55f : Speed < 6.5f ? 0.8f : 1.f;
		const FString Gaits = Speed < 2.5f ? TEXT("walk") : Speed < 6.5f ? TEXT("jog") : TEXT("sprint");
		auto Step = [&](const FVector& Foot, int32 Side)
		{
			FString What;
			const FName Surface = SurfaceAt(Body->GetWorld(), Foot, Body, &What);
			const FName Ev = bGiant ? FName(TEXT("step.giant")) : FName(*FString::Printf(TEXT("%s.%s"), Family, *Surface.ToString()));
			const FString Detail = FString::Printf(TEXT("%s %s %s %.1f m/s | %s"), *Surface.ToString(), Side ? TEXT("left") : TEXT("right"), *Gaits, Speed, *What);
			if (FCString::Strcmp(Family, TEXT("step")) == 0) LGAudio::Cause(Body, TEXT("arin.plant"), Foot, Detail);
			LGAudio::Event(Body, Ev, Foot, Gait * FLGBareFeet::StepLevel(Body), Detail);
		};
		float H[2];
		FVector W[2];
		const ULGAnimInstance* Anim = Body->GetMesh() ? Cast<ULGAnimInstance>(Body->GetMesh()->GetAnimInstance()) : nullptr;
		const bool bFeet = Anim && Anim->GetFeet(H, W);
		// QA: the feet four times a second while Arin moves
		static float DbgLeft = 0.f;
		if (LGAudio::QAOn() && FCString::Strcmp(Family, TEXT("step")) == 0 && (DbgLeft -= Dt) <= 0.f)
		{
			DbgLeft = 0.25f;
			LGAudio::Cause(Body, TEXT("dbg.feet"), Body->GetActorLocation(), FString::Printf(TEXT("H %.1f %.1f"), bFeet ? H[0] : -1.f, bFeet ? H[1] : -1.f));
		}
		if (bFeet)
		{
			for (int32 I = 0; I < 2; ++I)
			{
				// the sole's resting height: the lowest lately, let up slowly (a slope, a crouch)
				S.Rest[I] = FMath::Min(S.Rest[I] + 4.f * Dt, H[I]);
				if (S.Plant[I].Update(H[I] - S.Rest[I], bWalking) && bWalking) Step(W[I], I);
			}
			return;
		}
		// no evaluated feet: one step per stride by distance (0.7 m walking, 1.0 m jogging, 1.3 m running; a giant 1.8 m)
		if (!bWalking) { S.Accum = 0.f; return; }
		S.Accum += Speed * 100.f * Dt;
		const float Stride = (bGiant ? 180.f : Speed < 2.5f ? 70.f : Speed < 6.5f ? 100.f : 130.f);
		if (S.Accum >= Stride)
		{
			S.Accum = 0.f;
			S.NextFoot = 1 - S.NextFoot;
			Step(Body->GetActorLocation() - FVector(0, 0, Body->GetSimpleCollisionHalfHeight()), S.NextFoot);
		}
	}
}
