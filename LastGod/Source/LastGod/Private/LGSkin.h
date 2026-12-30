// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#pragma once

#include "Components/StaticMeshComponent.h"
#include "CoreMinimal.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "Misc/Paths.h"

// what a thing the code builds is seen as. The plain shape stays (it is the thing's solid body, what the lens, the
// hook and the fire aim at, and what the rules move), undrawn; real pieces hang on it and go where it goes. They stop
// nothing: no foot, no lens, no ray
namespace LGSkin
{
	template <class T> T* Asset(const TCHAR* Path)
	{
		return LoadObject<T>(nullptr, *FString::Printf(TEXT("%s.%s"), Path, *FPaths::GetCleanFilename(Path)), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	inline UStaticMesh* Scan(const TCHAR* Key) { return Asset<UStaticMesh>(*FString::Printf(TEXT("/Game/Environment/Megascans/%s/SM_%s"), Key, Key)); }
	inline UStaticMesh* Prop(const TCHAR* Key) { return Asset<UStaticMesh>(*FString::Printf(TEXT("/Game/Environment/Scans/%s/%s/StaticMeshes/%s"), Key, Key, Key)); }
	inline UStaticMesh* Shape(const TCHAR* Name) { return Asset<UStaticMesh>(*FString::Printf(TEXT("/Engine/BasicShapes/%s"), Name)); }
	inline UMaterialInterface* Mat(const TCHAR* Path) { return Asset<UMaterialInterface>(Path); }

	// a piece on a body, at a place of the world; its size is its own, however the body is scaled. No mesh: nothing
	inline UStaticMeshComponent* Hang(USceneComponent* On, UStaticMesh* Mesh, UMaterialInterface* Mat, const FVector& At, const FQuat& Turn, const FVector& Scale)
	{
		AActor* Owner = On ? On->GetOwner() : nullptr;
		if (!Owner || !Mesh) return nullptr;
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Owner);
		C->SetStaticMesh(Mesh);
		C->SetMobility(EComponentMobility::Movable);
		if (Mat)
			for (int32 I = 0; I < C->GetNumMaterials(); ++I) C->SetMaterial(I, Mat);
		// (not "no collision": such a piece is made solid for the lens, LGSolid::SolidifyProp)
		C->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		C->SetCollisionResponseToAllChannels(ECR_Ignore);
		C->SetGenerateOverlapEvents(false);
		C->SetCanEverAffectNavigation(false);
		C->SetCastShadow(false);
		C->SetupAttachment(On);
		C->SetAbsolute(false, false, true);
		C->SetWorldTransform(FTransform(Turn, At, Scale));
		C->RegisterComponent();
		return C;
	}
	inline UStaticMeshComponent* Hang(USceneComponent* On, UStaticMesh* Mesh, UMaterialInterface* Mat, const FVector& At, const FRotator& Turn, const FVector& Scale) { return Hang(On, Mesh, Mat, At, Turn.Quaternion(), Scale); }

	// the same by the middle of its box and the size it shall have along its own axes, cm
	inline UStaticMeshComponent* Fit(USceneComponent* On, UStaticMesh* Mesh, UMaterialInterface* Mat, const FVector& Middle, const FQuat& Turn, const FVector& Size)
	{
		if (!Mesh) return nullptr;
		const FBoxSphereBounds B = Mesh->GetBounds();
		const FVector S = Size / (B.BoxExtent * 2.0).ComponentMax(FVector(0.1));
		return Hang(On, Mesh, Mat, Middle - Turn.RotateVector(B.Origin * S), Turn, S);
	}

	// the body is no longer drawn, if there is something to see in its place
	inline void Bare(UStaticMeshComponent* Body, const UStaticMeshComponent* Seen)
	{
		if (Body && Seen) Body->SetVisibility(false);
	}
}
