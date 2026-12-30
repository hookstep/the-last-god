// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGFaceMorphsCommandlet.h"

#include "Animation/MorphTarget.h"
#include "Engine/SkeletalMesh.h"
#include "MeshDescription.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Rendering/SkeletalMeshModel.h"
#include "SkeletalMeshAttributes.h"
#include "SkeletalMeshTypes.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogLGFace, Log, All);

ULGFaceMorphsCommandlet::ULGFaceMorphsCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

namespace
{
	void List(const USkeletalMesh* Mesh)
	{
		FString Names;
		for (const UMorphTarget* M : Mesh->GetMorphTargets()) Names += (M ? M->GetName() : FString(TEXT("?"))) + TEXT(" ");
		UE_LOG(LogLGFace, Display, TEXT("LGFaceMorphs %s: LODs %d, morph targets %d: %s"), *Mesh->GetName(), Mesh->GetLODNum(), Mesh->GetMorphTargets().Num(), *Names);
	}
}

int32 ULGFaceMorphsCommandlet::Main(const FString& Params)
{
	FString MeshPath = TEXT("/Game/Characters/V02/Arin/SKM_Arin");
	FParse::Value(*Params, TEXT("-mesh="), MeshPath);
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, *MeshPath);
	if (!Mesh) { UE_LOG(LogLGFace, Error, TEXT("LGFaceMorphs: no skeletal mesh at %s"), *MeshPath); return 1; }
	List(Mesh);
	FMeshDescription* MD = Mesh->GetMeshDescription(0);
	if (!MD) { UE_LOG(LogLGFace, Error, TEXT("LGFaceMorphs: LOD0 has no mesh description")); return 1; }
	UE_LOG(LogLGFace, Display, TEXT("LGFaceMorphs: LOD0 vertices %d, vertex instances %d, triangles %d"), MD->Vertices().Num(), MD->VertexInstances().Num(), MD->Triangles().Num());

	FString File;
	if (FParse::Value(*Params, TEXT("-dump="), File))
	{
		FSkeletalMeshConstAttributes Attr(*MD);
		const TVertexAttributesConstRef<FVector3f> Pos = Attr.GetVertexPositions();
		TArray<FString> Lines;
		Lines.Add(FString::Printf(TEXT("%d"), MD->Vertices().GetArraySize()));
		for (int32 I = 0; I < MD->Vertices().GetArraySize(); ++I)
		{
			const FVertexID V(I);
			if (!MD->Vertices().IsValid(V)) { Lines.Add(TEXT("x")); continue; }
			const FVector3f P = Pos[V];
			Lines.Add(FString::Printf(TEXT("%.4f %.4f %.4f"), P.X, P.Y, P.Z));
		}
		FFileHelper::SaveStringArrayToFile(Lines, *File);
		UE_LOG(LogLGFace, Display, TEXT("LGFaceMorphs: dumped %d vertices to %s"), Lines.Num() - 1, *File);
		return 0;
	}
	if (!FParse::Value(*Params, TEXT("-apply="), File)) return 0;

	TArray<FString> Lines;
	if (!FFileHelper::LoadFileToStringArray(Lines, *File)) { UE_LOG(LogLGFace, Error, TEXT("LGFaceMorphs: cannot read %s"), *File); return 1; }
	TMap<FName, TArray<TPair<int32, FVector3f>>> Targets;
	TArray<FName> Order;
	TArray<TPair<int32, FVector3f>>* Cur = nullptr;
	for (const FString& L : Lines)
	{
		TArray<FString> T;
		L.ParseIntoArrayWS(T);
		if (T.Num() == 2 && T[0] == TEXT("T")) { const FName N(*T[1]); Order.Add(N); Cur = &Targets.Add(N); continue; }
		if (T.Num() == 4 && Cur) Cur->Add({ FCString::Atoi(*T[0]), FVector3f(FCString::Atof(*T[1]), FCString::Atof(*T[2]), FCString::Atof(*T[3])) });
	}

	int32 Written = 0;
	{
		FScopedSkeletalMeshPostEditChange PostEditChangeScope(Mesh);
		Mesh->Modify();
		FSkeletalMeshAttributes Attr(*MD);
		for (const FName& Name : Order)
		{
			if (Attr.HasMorphTargetPositionsAttribute(Name)) Attr.UnregisterMorphTargetAttribute(Name);
			if (!Attr.RegisterMorphTargetAttribute(Name, false)) { UE_LOG(LogLGFace, Error, TEXT("LGFaceMorphs: cannot register %s"), *Name.ToString()); return 1; }
			TVertexAttributesRef<FVector3f> D = Attr.GetVertexMorphPositionDelta(Name);
			for (const TPair<int32, FVector3f>& P : Targets[Name])
			{
				const FVertexID V(P.Key);
				if (!MD->Vertices().IsValid(V)) continue;
				D[V] = P.Value;
				++Written;
			}
			UE_LOG(LogLGFace, Display, TEXT("LGFaceMorphs: %s %d vertices"), *Name.ToString(), Targets[Name].Num());
		}
		Mesh->CommitMeshDescription(0);
	}
	List(Mesh);
	UPackage* Package = Mesh->GetOutermost();
	Package->MarkPackageDirty();
	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Public | RF_Standalone;
	Args.SaveFlags = SAVE_NoError;
	const FString PackageFile = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
	const bool bSaved = UPackage::SavePackage(Package, Mesh, *PackageFile, Args);
	UE_LOG(LogLGFace, Display, TEXT("LGFaceMorphs: %d deltas written, %d morph targets on the asset, saved %d"), Written, Mesh->GetMorphTargets().Num(), bSaved);
	return bSaved && Mesh->GetMorphTargets().Num() >= Order.Num() ? 0 : 1;
}
