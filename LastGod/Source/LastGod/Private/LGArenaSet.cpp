// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGArenaSet.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "LGArenaDress.h"
#include "LGCore/LGPropRules.h"
#include "LGTypes.h"
#include "LastGod.h"
#include "Materials/MaterialInterface.h"

namespace
{
	FString SetName(const TSharedPtr<FJsonObject>& P)
	{
		FString S;
		if (P.IsValid()) P->TryGetStringField(TEXT("set"), S);
		return S;
	}
	FVector SetThree(const TSharedPtr<FJsonObject>& P, const TCHAR* Key, const FVector& Or)
	{
		const TArray<TSharedPtr<FJsonValue>>* V = nullptr;
		return P->TryGetArrayField(Key, V) && V->Num() >= 3 ? FVector((*V)[0]->AsNumber(), (*V)[1]->AsNumber(), (*V)[2]->AsNumber()) : Or;
	}
	// (a cooked game has no shader for an instanced mesh in a material that was not made for it: it would come out grey)
	bool SetCan(const UStaticMesh* Mesh)
	{
		for (const FStaticMaterial& S : Mesh->GetStaticMaterials())
			if (!S.MaterialInterface || !S.MaterialInterface->CheckMaterialUsage_Concurrent(MATUSAGE_InstancedStaticMeshes)) return false;
		return true;
	}
}

ALGArenaSet::ALGArenaSet(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UInstancedStaticMeshComponent>(AStaticMeshActor::StaticMeshComponentName))
{
}

bool ALGArenaSet::Take(UWorld* World, const TSharedPtr<FJsonObject>& Entry, const TSharedPtr<FJsonObject>& Prop, UStaticMesh* Mesh, const FName& Tag)
{
	const FString Name = SetName(Prop);
	const TArray<TSharedPtr<FJsonValue>>* Props = nullptr;
	if (!World || !Mesh || Name.IsEmpty() || !Entry.IsValid() || !Entry->TryGetArrayField(TEXT("props"), Props) || !SetCan(Mesh)) return false;
	TArray<TSharedPtr<FJsonObject>> All;
	for (const TSharedPtr<FJsonValue>& V : *Props)
		if (const TSharedPtr<FJsonObject> P = V.IsValid() ? V->AsObject() : nullptr; SetName(P) == Name) All.Add(P);
	if (!All.Num() || All[0] != Prop) return All.Num() > 0;      // (the first of them has put it up)

	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SP.ObjectFlags |= RF_Transient;
	const FVector First = SetThree(Prop, TEXT("at"), FVector::ZeroVector);
	ALGArenaSet* A = World->SpawnActor<ALGArenaSet>(LG::FromJs(First.X, First.Y, First.Z), FRotator::ZeroRotator, SP);
	UInstancedStaticMeshComponent* C = A ? Cast<UInstancedStaticMeshComponent>(A->GetStaticMeshComponent()) : nullptr;
	if (!C)
	{
		if (A) A->Destroy();
		UE_LOG(LogLastGod, Warning, TEXT("ArenaSet: %s cannot be drawn as one"), *Name);
		return false;
	}
	A->Tags.Add(Tag);
	C->SetMobility(EComponentMobility::Movable);
	C->SetStaticMesh(Mesh);
	TArray<FTransform> Where;
	float High = 0.f;
	for (const TSharedPtr<FJsonObject>& P : All)
	{
		const FVector At = SetThree(P, TEXT("at"), First), R = SetThree(P, TEXT("rot"), FVector::ZeroVector), S = SetThree(P, TEXT("scale"), FVector::OneVector);
		Where.Add(FTransform(FRotator(R.X, R.Y, R.Z), LG::FromJs(At.X, At.Y, At.Z), S));
		High = FMath::Max(High, static_cast<float>(Mesh->GetBounds().BoxExtent.Z * S.Z) * 2.f);
	}
	C->AddInstances(Where, false, true);
	// (from here on as MakeArenaIn does with a prop)
	bool bCollide = false, bShadow = true;
	Prop->TryGetBoolField(TEXT("collide"), bCollide);
	Prop->TryGetBoolField(TEXT("shadow"), bShadow);
	C->SetCollisionEnabled(bCollide ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	const LGCore::PropRules::EKind Kind = LGCore::PropRules::KindOf(TCHAR_TO_UTF8(*Mesh->GetName()), High);
	if (!bCollide || (Kind != LGCore::PropRules::EKind::Solid && Kind != LGCore::PropRules::EKind::Arch)) C->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	C->SetCastShadow(bShadow);
	C->bAffectDistanceFieldLighting = false;
	LGArenaDress::Extras(A, C, Prop);
	Lens(C, Prop);
	UE_LOG(LogLastGod, Log, TEXT("ArenaSet: %s: %d of %s drawn as one"), *Name, C->GetInstanceCount(), *Mesh->GetName());
	return true;
}

void ALGArenaSet::Lens(UStaticMeshComponent* C, const TSharedPtr<FJsonObject>& Prop)
{
	bool bLens = false;
	if (C && Prop.IsValid() && Prop->TryGetBoolField(TEXT("lens"), bLens) && bLens && C->GetCollisionEnabled() != ECollisionEnabled::NoCollision)
		C->SetCollisionResponseToChannel(ECC_Camera, ECR_Block);
}
