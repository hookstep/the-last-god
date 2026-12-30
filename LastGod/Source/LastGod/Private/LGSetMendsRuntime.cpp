// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGSetMendsRuntime.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "LGArenaDress.h"
#include "LGCore/LGPropRules.h"
#include "LastGod.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace SM = LGCore::SetMends;

static TAutoConsoleVariable<int32> CVarSetMends(TEXT("lg.SetMends"), 1, TEXT("1.0.50: Content/Data/SetMends.json puts a map's unfinished pieces right as it starts. 0: the map as it was saved. Read when a map starts"));

namespace
{
	FVector MendVec(const SM::FVec& V) { return FVector(V.X, V.Y, V.Z); }
	FRotator MendRot(const SM::FVec& V) { return FRotator(V.X, V.Y, V.Z); }

	FString Paint(const SM::FRow& Row)
	{
		FString How;
		for (const std::pair<std::string, double>& N : Row.Nums) How += FString::Printf(TEXT("|%s:%g"), UTF8_TO_TCHAR(N.first.c_str()), N.second);
		if (Row.bTint) How += FString::Printf(TEXT("|%g,%g,%g"), Row.Tint.X, Row.Tint.Y, Row.Tint.Z);
		return How;
	}

	// solid as the level's own pieces are (Scripts/collision_fix.py): rock, wall and hut stop bodies and the lens, a snow mound
	// bodies alone; anything else stops bodies and the lens passes it
	void MendSolid(UStaticMeshComponent* C, bool bSolid)
	{
		using EKind = LGCore::PropRules::EKind;
		if (!bSolid || !C->GetStaticMesh()) { C->SetCollisionProfileName(TEXT("NoCollision")); return; }
		const FBoxSphereBounds B = C->GetStaticMesh()->GetBounds().TransformBy(C->GetComponentTransform());
		const EKind Kind = LGCore::PropRules::KindOf(TCHAR_TO_UTF8(*C->GetStaticMesh()->GetName()), static_cast<float>(B.BoxExtent.Z) * 2.f);
		C->SetCollisionProfileName(Kind == EKind::Solid || Kind == EKind::Arch ? TEXT("LGScenery") : Kind == EKind::Mound ? TEXT("LGMound") : TEXT("BlockAll"));
		if (Kind != EKind::Solid && Kind != EKind::Arch && Kind != EKind::Mound) C->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	}
}

FName ULGSetMends::Tag() { return FName(TEXT("LGSetMend")); }

template <typename T> T* ULGSetMends::Asset(const std::string& Short)
{
	const FString Key = UTF8_TO_TCHAR(Short.c_str());
	if (const TObjectPtr<UObject>* Had = Loaded.Find(Key)) return Cast<T>(Had->Get());
	const FString* Path = Paths.Find(Key);
	const double T0 = FPlatformTime::Seconds();
	T* A = Path ? LoadObject<T>(nullptr, *(*Path + TEXT(".") + FPaths::GetBaseFilename(*Path)), nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr;
	Loading += FPlatformTime::Seconds() - T0;
	if (!A) UE_LOG(LogLastGod, Warning, TEXT("SetMends: %s is not in this build"), Path ? **Path : *Key);
	Loaded.Add(Key, A);
	return A;
}

void ULGSetMends::Dress(UStaticMeshComponent* C, const SM::FRow& Row)
{
	if (!Row.Mat.empty())
		if (UMaterialInterface* M = Asset<UMaterialInterface>(Row.Mat))
		{
			const TArray<FName> Slots = Row.But.empty() ? TArray<FName>() : C->GetMaterialSlotNames();
			for (int32 I = 0; I < C->GetNumMaterials(); ++I)
				if (!Slots.IsValidIndex(I) || !Slots[I].ToString().Contains(UTF8_TO_TCHAR(Row.But.c_str()))) C->SetMaterial(I, M);
		}
	if (Row.Nums.size() || Row.bTint)
	{
		// (pieces painted alike share one instance of the material, so they can share one body as well)
		const FString How = Paint(Row);
		for (int32 I = 0; I < C->GetNumMaterials(); ++I)
			if (UMaterialInterface* M = C->GetMaterial(I))
			{
				TObjectPtr<UMaterialInstanceDynamic>& D = Painted.FindOrAdd(M->GetPathName() + How);
				if (!D)
				{
					D = UMaterialInstanceDynamic::Create(M, this);
					for (const std::pair<std::string, double>& N : Row.Nums) D->SetScalarParameterValue(UTF8_TO_TCHAR(N.first.c_str()), static_cast<float>(N.second));
					if (Row.bTint) D->SetVectorParameterValue(TEXT("Tint"), FLinearColor(static_cast<float>(Row.Tint.X), static_cast<float>(Row.Tint.Y), static_cast<float>(Row.Tint.Z)));
				}
				C->SetMaterial(I, D);
			}
	}
	if (Row.Shadow >= 0) C->SetCastShadow(Row.Shadow != 0);
	if (Row.Draw >= 0) C->SetVisibility(Row.Draw != 0);
	if (Row.Solid >= 0) MendSolid(C, Row.Solid != 0);
}

// (before the engine registers the level's components: UWorld::InitWorld makes the subsystems, InitializeActorsForPlay
// registers after it. So a piece that never moves in play is moved here without becoming a movable one)
void ULGSetMends::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (CVarSetMends.GetValueOnGameThread() == 0) return;
	const UWorld* World = GetWorld();
	if (!World || !World->PersistentLevel) return;
	const double T0 = FPlatformTime::Seconds();
	Read(UWorld::RemovePIEPrefix(World->GetName()));
	Spent = FPlatformTime::Seconds() - T0;
}

void ULGSetMends::Read(const FString& Map)
{
	FString Text;
	TSharedPtr<FJsonObject> Root;
	const TSharedPtr<FJsonObject>* Maps = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
	// (a map with nothing to mend: the shrine's own, a test's)
	if (!FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / TEXT("Data/SetMends.json"))) || !Text.Contains(TEXT("\"") + Map + TEXT("\""), ESearchCase::CaseSensitive)) return;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid() || !Root->TryGetObjectField(TEXT("maps"), Maps) || !(*Maps)->TryGetArrayField(Map, Rows)) return;
	Root->TryGetNumberField(TEXT("tolerance"), Tolerance);
	for (const TCHAR* Key : { TEXT("meshes"), TEXT("materials") })
		if (const TSharedPtr<FJsonObject>* Names = nullptr; Root->TryGetObjectField(Key, Names))
			for (const auto& N : (*Names)->Values) Paths.Add(FString(*N.Key), N.Value->AsString());
	bDone = true;
	// the level's pieces, by mesh
	struct FKind { std::vector<SM::FThing> Things; TArray<AStaticMeshActor*> Actors; };
	TMap<FString, FKind> Kinds;
	for (AActor* A : GetWorld()->PersistentLevel->Actors)
	{
		AStaticMeshActor* S = Cast<AStaticMeshActor>(A);
		const UStaticMeshComponent* C = S ? S->GetStaticMeshComponent() : nullptr;
		if (!C || !C->GetStaticMesh()) continue;
		const FVector P = C->GetRelativeLocation();
		const FString N = C->GetStaticMesh()->GetName();
		FKind& K = Kinds.FindOrAdd(N);
		K.Things.push_back({ TCHAR_TO_UTF8(*N.ToLower()), { P.X, P.Y, P.Z } });
		K.Actors.Add(S);
	}
	FString Lost;
	for (const TSharedPtr<FJsonValue>& V : *Rows)
	{
		SM::FRow Row;
		std::string Why;
		if (!SM::Parse(TCHAR_TO_UTF8(*V->AsString()), Row, &Why)) { UE_LOG(LogLastGod, Error, TEXT("SetMends: %s"), UTF8_TO_TCHAR(Why.c_str())); continue; }
		if (Row.Do == SM::EDo::Add) { Adds.push_back(Row); continue; }
		const FKind* K = Kinds.Find(UTF8_TO_TCHAR(Row.Mesh.c_str()));
		const int At = K ? SM::Find(Row, K->Things, Tolerance) : SM::None;
		if (At < 0)
		{
			if (++Missing <= 12) Lost += FString::Printf(TEXT(" %s %s (%.0f, %.0f, %.0f)%s,"), UTF8_TO_TCHAR(Row.Item.c_str()), UTF8_TO_TCHAR(Row.Mesh.c_str()), Row.Where.X, Row.Where.Y, Row.Where.Z, At == SM::Many ? TEXT(" twice") : TEXT(""));
			continue;
		}
		AStaticMeshActor* S = K->Actors[At];
		if (Row.Do == SM::EDo::Gone) { Gone.Add(S); continue; }
		UStaticMeshComponent* C = S->GetStaticMeshComponent();
		if (!Row.NewMesh.empty())
		{
			UStaticMesh* M = Asset<UStaticMesh>(Row.NewMesh);
			if (!M) continue;
			C->EmptyOverrideMaterials();
			C->SetStaticMesh(M);
		}
		if (Row.bAt) C->SetRelativeLocation_Direct(MendVec(Row.At));
		else if (Row.By != 0.0) C->SetRelativeLocation_Direct(C->GetRelativeLocation() + FVector(0.0, 0.0, Row.By));
		if (Row.bRot) C->SetRelativeRotation_Direct(MendRot(Row.Rot));
		if (Row.bScale) C->SetRelativeScale3D_Direct(MendVec(Row.Scale));
		C->UpdateComponentToWorld();
		Dress(C, Row);
		++Set;
	}
	if (Missing) UE_LOG(LogLastGod, Warning, TEXT("SetMends: %s: %d rows found no piece of theirs and were left out:%s"), *Map, Missing, *Lost);
}

AStaticMeshActor* ULGSetMends::Spawn(UWorld& World, const SM::FRow& Row)
{
	UStaticMesh* M = Asset<UStaticMesh>(Row.Mesh);
	if (!M) return nullptr;
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	P.ObjectFlags |= RF_Transient;
	AStaticMeshActor* A = World.SpawnActor<AStaticMeshActor>(MendVec(Row.Where), MendRot(Row.Rot), P);
	if (!A) return nullptr;
	A->Tags.Add(Tag());
	UStaticMeshComponent* C = A->GetStaticMeshComponent();
	// (as the map's own pieces: fixed, and registered once, whole)
	C->UnregisterComponent();
	C->SetStaticMesh(M);
	C->SetRelativeScale3D_Direct(MendVec(Row.Scale));
	C->UpdateComponentToWorld();
	C->bAffectDistanceFieldLighting = false;
	C->SetCanEverAffectNavigation(false);
	C->SetCastShadow(Row.Shadow > 0);
	MendSolid(C, Row.Solid > 0);
	// (our own modelled things come with one flat colour a slot; the maps' builder gives them the village's wood, cloth and iron)
	if (M->GetPathName().StartsWith(TEXT("/Game/Environment/Props/"))) LGArenaDress::EnvSlots(C);
	Dress(C, Row);
	C->RegisterComponent();
	return A;
}

// many of one kind near each other, that stop nothing (planks on the tables, drifts along a wall): one body, one draw. Solid
// pieces and lone ones stand by themselves: the camera guard and the lens judge them one by one
void ULGSetMends::Lay(UWorld& World)
{
	TMap<FString, TArray<int32>> Heaps;
	for (int32 I = 0; I < static_cast<int32>(Adds.size()); ++I)
	{
		const SM::FRow& R = Adds[I];
		FString Key = FString::FromInt(I);
		if (R.Solid <= 0 && R.Draw != 0)
			Key = FString::Printf(TEXT("%s|%s|%s%s|%d|%d|%d"), UTF8_TO_TCHAR(R.Mesh.c_str()), UTF8_TO_TCHAR(R.Mat.c_str()), UTF8_TO_TCHAR(R.But.c_str()), *Paint(R), R.Shadow, FMath::FloorToInt32(R.Where.X / 4000.0), FMath::FloorToInt32(R.Where.Y / 4000.0));
		Heaps.FindOrAdd(Key).Add(I);
	}
	for (const TPair<FString, TArray<int32>>& H : Heaps)
	{
		AStaticMeshActor* First = Spawn(World, Adds[H.Value[0]]);
		++Bodies;
		if (!First || H.Value.Num() < 2) continue;
		UStaticMeshComponent* C = First->GetStaticMeshComponent();
		bool bMany = true;
		for (UMaterialInterface* M : C->GetMaterials()) bMany &= M && M->GetMaterial() && M->GetMaterial()->GetUsageByFlag(MATUSAGE_InstancedStaticMeshes);
		if (!bMany)
		{
			for (int32 I = 1; I < H.Value.Num(); ++I, ++Bodies) Spawn(World, Adds[H.Value[I]]);
			continue;
		}
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		P.ObjectFlags |= RF_Transient;
		AActor* A = World.SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, P);
		if (!A) continue;
		A->Tags.Add(Tag());
		UInstancedStaticMeshComponent* I = NewObject<UInstancedStaticMeshComponent>(A);
		I->SetMobility(EComponentMobility::Static);
		I->SetStaticMesh(C->GetStaticMesh());
		for (int32 K = 0; K < C->GetNumMaterials(); ++K) I->SetMaterial(K, C->GetMaterial(K));
		I->SetCollisionProfileName(TEXT("NoCollision"));
		I->SetCanEverAffectNavigation(false);
		I->bAffectDistanceFieldLighting = false;
		I->SetCastShadow(C->CastShadow);
		A->SetRootComponent(I);
		I->SetWorldTransform(FTransform::Identity);   // (its pieces are placed in the world's own frame)
		for (const int32 K : H.Value) I->AddInstance(FTransform(MendRot(Adds[K].Rot), MendVec(Adds[K].Where), MendVec(Adds[K].Scale)), true);
		I->RegisterComponent();
		World.DestroyActor(First);
	}
}

void ULGSetMends::OnWorldComponentsUpdated(UWorld& World)
{
	Super::OnWorldComponentsUpdated(World);
	if (!bDone) return;
	bDone = false;
	const double T0 = FPlatformTime::Seconds();
	for (AStaticMeshActor* A : Gone) if (A) World.DestroyActor(A);
	Lay(World);
	UE_LOG(LogLastGod, Log, TEXT("SetMends: %s: %d pieces put right, %d taken away, %d new in %d bodies, %d rows without their piece (%.1f ms, %.1f of them to load what the map does not hold)"),
		*World.GetName(), Set, Gone.Num(), static_cast<int32>(Adds.size()), Bodies, Missing, (Spent + FPlatformTime::Seconds() - T0) * 1000.0, Loading * 1000.0);
	Gone.Reset();
	Adds.clear();
	Loaded.Reset();
	Painted.Reset();
}
