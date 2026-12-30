// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGEditorLibrary.h"

#include "Materials/Material.h"
#include "Materials/MaterialExpression.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "AnimationRuntime.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "RenderingThread.h"
#include "ShaderCompiler.h"
#include "AssetCompilingManager.h"
#include "ContentStreaming.h"
#include "Engine/SkinnedAssetCommon.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "LODUtilities.h"
#include "Interfaces/ITargetPlatformManagerModule.h"

bool ULGEditorLibrary::ConnectDisplacement(UMaterial* Material, UMaterialExpression* Expression, int32 OutputIndex, float Magnitude, float Center)
{
	if (!Material || !Expression) return false;
	Material->Modify();
	Material->GetEditorOnlyData()->Displacement.Connect(OutputIndex, Expression);
	Material->bEnableTessellation = true;
	Material->DisplacementScaling.Magnitude = Magnitude;
	Material->DisplacementScaling.Center = Center;
	Material->MarkPackageDirty();
	return true;
}

int32 ULGEditorLibrary::PoseMorphs(USkeletalMeshComponent* Component, const TMap<FName, float>& Weights)
{
	USkeletalMesh* Mesh = Component ? Component->GetSkeletalMeshAsset() : nullptr;
	if (!Mesh) return 0;
	Component->ClearMorphTargets();
	for (const TPair<FName, float>& W : Weights) Component->SetMorphTarget(W.Key, W.Value, true);
	Component->ActiveMorphTargets.Empty();
	Component->MorphTargetWeights.Reset();
	Component->MorphTargetWeights.SetNumZeroed(Mesh->GetMorphTargets().Num());
	TMap<FName, float> On;
	for (const TPair<FName, float>& W : Weights) if (FMath::Abs(W.Value) > 0.001f) On.Add(W.Key, W.Value);
	FAnimationRuntime::AppendActiveMorphTargets(Mesh, On, Component->ActiveMorphTargets, Component->MorphTargetWeights);
	Component->MarkRenderDynamicDataDirty();
	if (UWorld* World = Component->GetWorld()) World->SendAllEndOfFrameUpdates();
	FlushRenderingCommands();
	return Component->ActiveMorphTargets.Num();
}

void ULGEditorLibrary::FinishCompiling()
{
	FAssetCompilingManager::Get().FinishAllCompilation();
	if (GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
	IStreamingManager::Get().StreamAllResources(10.f);
	FlushRenderingCommands();
}

int32 ULGEditorLibrary::PendingCompiles()
{
	return (GShaderCompilingManager ? GShaderCompilingManager->GetNumRemainingJobs() : 0) + FAssetCompilingManager::Get().GetNumRemainingAssets();
}

TArray<float> ULGEditorLibrary::GetSkeletalLODScreenSizes(USkeletalMesh* Mesh)
{
	TArray<float> Out;
	if (!Mesh) return Out;
	for (int32 I = 0; I < Mesh->GetLODNum(); ++I)
		if (const FSkeletalMeshLODInfo* Info = Mesh->GetLODInfo(I)) Out.Add(Info->ScreenSize.Default);
	return Out;
}

void ULGEditorLibrary::SetSkeletalLODScreenSizes(USkeletalMesh* Mesh, const TArray<float>& Sizes)
{
	if (!Mesh) return;
	Mesh->Modify();
	for (int32 I = 0; I < Mesh->GetLODNum() && I < Sizes.Num(); ++I)
		if (FSkeletalMeshLODInfo* Info = Mesh->GetLODInfo(I)) Info->ScreenSize.Default = Sizes[I];
	Mesh->MarkPackageDirty();
}

TArray<int32> ULGEditorLibrary::GetSkeletalLODTriangles(USkeletalMesh* Mesh)
{
	TArray<int32> Out;
	const FSkeletalMeshRenderData* RD = Mesh ? Mesh->GetResourceForRendering() : nullptr;
	if (!RD) return Out;
	for (const FSkeletalMeshLODRenderData& L : RD->LODRenderData)
	{
		int32 T = 0;
		for (const FSkelMeshRenderSection& S : L.RenderSections) T += S.NumTriangles;
		Out.Add(T);
	}
	return Out;
}

int32 ULGEditorLibrary::GenerateSkeletalLODs(USkeletalMesh* Mesh, const TArray<float>& TrianglePercent, const TArray<float>& ScreenSizes)
{
	if (!Mesh || TrianglePercent.Num() < 1) return 0;
	Mesh->Modify();
	const int32 Want = TrianglePercent.Num();
	while (Mesh->GetLODNum() < Want) Mesh->AddLODInfo();
	for (int32 I = 1; I < Want; ++I)
		if (FSkeletalMeshLODInfo* Info = Mesh->GetLODInfo(I))
		{
			Info->ReductionSettings.NumOfTrianglesPercentage = TrianglePercent[I];
			Info->ReductionSettings.TerminationCriterion = SMTC_NumOfTriangles;
			Info->ReductionSettings.BaseLOD = 0;
			Info->bHasBeenSimplified = true;
		}
	FSkeletalMeshUpdateContext Ctx;
	Ctx.SkeletalMesh = Mesh;
	for (int32 I = 1; I < Want; ++I) FLODUtilities::SimplifySkeletalMeshLOD(Ctx, I, GetTargetPlatformManagerRef().GetRunningTargetPlatform(), false);
	SetSkeletalLODScreenSizes(Mesh, ScreenSizes);
	Mesh->PostEditChange();
	return Mesh->GetLODNum();
}

bool ULGEditorLibrary::SetClipSkeleton(UAnimSequence* Clip, USkeleton* Skeleton)
{
	if (!Clip || !Skeleton) return false;
	if (Clip->GetSkeleton() == Skeleton) return true;
	// (every bone the clip moves must be on the new skeleton: ReplaceSkeleton drops the tracks of those that are not)
	if (const USkeleton* Old = Clip->GetSkeleton())
		for (int32 I = 0; I < Old->GetReferenceSkeleton().GetRawBoneNum(); ++I)
			if (Skeleton->GetReferenceSkeleton().FindRawBoneIndex(Old->GetReferenceSkeleton().GetBoneName(I)) == INDEX_NONE)
			{
				UE_LOG(LogTemp, Warning, TEXT("[LastGod] SetClipSkeleton: %s has no bone %s, %s stays as it is"), *Skeleton->GetName(), *Old->GetReferenceSkeleton().GetBoneName(I).ToString(), *Clip->GetName());
				return false;
			}
	Clip->Modify();
	Clip->ReplaceSkeleton(Skeleton, false);
	Clip->MarkPackageDirty();
	return Clip->GetSkeleton() == Skeleton;
}
