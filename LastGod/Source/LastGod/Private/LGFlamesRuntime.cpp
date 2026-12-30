// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGFlamesRuntime.h"
#include "LGArenaDress.h"
#include "LastGod.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/PointLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "NiagaraComponent.h"
#include "LocalVertexFactory.h"
#include "MaterialDomain.h"
#include "PSOPrecache.h"
#include "PhysicsEngine/BodySetup.h"
#include "ProceduralMeshComponent.h"
#include "Rendering/ColorVertexBuffer.h"
#include "Rendering/PositionVertexBuffer.h"
#include "Rendering/StaticMeshVertexBuffer.h"
#include "StaticMeshResources.h"
#include "Scalability.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/StrongObjectPtr.h"

namespace FL = LGCore::Flames;

namespace LGFlamesRun
{
	TAutoConsoleVariable<int32> CVarFire(TEXT("lg.Fire"), 1, TEXT("1: the game's own fire (cards of tongues that cover what is behind them), 0: as before 1.0.50 (NS_Fire and the glowing balls), 2: ours even with an older material (to look at places only). Read when a fire is lit."));
	TAutoConsoleVariable<int32> CVarCards(TEXT("lg.FireCards"), -1, TEXT("How many tongues a fire has: -1 by the phone's effects level, 0 few, 1 all."));
	int32 GSeed = 0;

	// (custom primitive data, in the material's order)
	enum { DataLitAt = 0, DataEndsAt = 1, DataDiesIn = 2, DataLeanAt = 3, DataSizeAt = 6, DataBrightAt = 7 };
	constexpr float Never = 1.0e7f;
	constexpr float NoLonger = 0.03f;

	// one instance for every fire, so its numbers can be tuned in Data/FX.json "flame" without the editor
	UMaterialInterface* Material()
	{
		static TStrongObjectPtr<UMaterialInterface> M;
		static bool bTried = false;
		if (bTried) return M.Get();
		bTried = true;
		UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/VFX/Fire/M_FX_Fire.M_FX_Fire"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Base) { UE_LOG(LogLastGod, Warning, TEXT("Fire: M_FX_Fire is not in this build, the old fires burn")); return nullptr; }
		// (the cards are cut for the sheet that came with "Threads": with an older material they would be wrong, so then the old fires burn; lg.Fire 2 takes it all the same)
		float Has = 0.f;
		if (CVarFire.GetValueOnGameThread() < 2 && !Base->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Threads")), Has))
		{
			UE_LOG(LogLastGod, Warning, TEXT("Fire: M_FX_Fire is older than the code (Scripts/build_fire.py has to be run in the editor), the old fires burn"));
			return nullptr;
		}
		UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(Base, GetTransientPackage());
		FString Text;
		TSharedPtr<FJsonObject> Root;
		int32 N = 0;
		if (FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / TEXT("Data/FX.json"))) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) && Root.IsValid())
			if (const TSharedPtr<FJsonObject>* F; Root->TryGetObjectField(TEXT("flame"), F))
				for (const auto& It : (*F)->Values)
				{
					double V = 0.0;
					const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
					if (It.Value->TryGetNumber(V)) { D->SetScalarParameterValue(FName(*It.Key), static_cast<float>(V)); ++N; }
					else if (It.Value->TryGetArray(A) && A->Num() >= 3) { D->SetVectorParameterValue(FName(*It.Key), FLinearColor((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber(), 1.f)); ++N; }
				}
		UE_LOG(LogLastGod, Log, TEXT("Fire: our own, %d numbers of it from FX.json"), N);
		M.Reset(D);
		return D;
	}

	bool Under(const UWorld* W, const FVector& At, FHitResult& Hit, float From = 150.f, float To = 400.f)
	{
		return W && W->LineTraceSingleByObjectType(Hit, At + FVector(0.f, 0.f, From), At - FVector(0.f, 0.f, To), FCollisionObjectQueryParams(ECC_WorldStatic));
	}

	UPrimitiveComponent* RingAt(UWorld* W, const FVector& At, bool& bOutBowl)
	{
		UPrimitiveComponent* Best = nullptr;
		double Near = 120.0;
		for (TActorIterator<AActor> A(W); A; ++A)
		{
			if (FVector::Dist2D(A->GetActorLocation(), At) > 1500.0 && !A->GetRootComponent()) continue;
			TInlineComponentArray<UStaticMeshComponent*> Meshes(*A);
			for (UStaticMeshComponent* M : Meshes)
			{
				if (!M->GetStaticMesh() || FMath::Abs(M->Bounds.Origin.Z - At.Z) > 250.0) continue;
				const FString Name = M->GetStaticMesh()->GetName();
				const bool bBowl = Name.Contains(TEXT("stone_fire_pit"));
				if (!bBowl && !Name.Contains(TEXT("firepit"))) continue;
				const double D = FVector::Dist2D(M->Bounds.Origin, At);
				if (D < Near) { Near = D; Best = M; bOutBowl = bBowl; }
			}
		}
		return Best;
	}

	// where the wood of a stump burns: its highest parts near the fire's own place, found on the mesh itself (On: up to four, metres
	// from From, the highest first). Null: nothing there that a ray can meet
	UPrimitiveComponent* WoodAt(UWorld* W, const FVector& At, const FVector& From, float* On, int32& Places)
	{
		Places = 0;
		UStaticMeshComponent* Wood = nullptr;
		double Near = 170.0;
		for (TActorIterator<AActor> A(W); A; ++A)
		{
			TInlineComponentArray<UStaticMeshComponent*> Meshes(*A);
			for (UStaticMeshComponent* M : Meshes)
			{
				if (!M->GetStaticMesh() || !M->IsVisible() || FMath::Abs(M->Bounds.Origin.Z - At.Z) > 250.0) continue;
				const FString Name = M->GetStaticMesh()->GetName();
				if (!Name.Contains(TEXT("stump")) && !Name.Contains(TEXT("root")) && !Name.Contains(TEXT("branch")) && !Name.Contains(TEXT("trunk"))) continue;
				const double D = FVector::Dist2D(M->Bounds.Origin, At);
				if (D < Near) { Near = D; Wood = M; }
			}
		}
		if (!Wood) return nullptr;
		TArray<FVector> Hits;
		const FBoxSphereBounds& B = Wood->Bounds;
		const double Top = B.Origin.Z + B.BoxExtent.Z + 20.0, Low = B.Origin.Z - B.BoxExtent.Z - 20.0, Reach = 90.0;
		FCollisionQueryParams Q(NAME_None, true);
		for (double X = -Reach; X <= Reach; X += 9.0)
			for (double Y = -Reach; Y <= Reach; Y += 9.0)
			{
				const FVector P(At.X + X, At.Y + Y, 0.0);
				FHitResult H;
				float Snow = -1.0e9f;
				if (!Wood->LineTraceComponent(H, FVector(P.X, P.Y, Top), FVector(P.X, P.Y, Low), Q)) continue;
				// (only what stands out of the snow)
				FHitResult Beneath;
				FCollisionQueryParams Not(NAME_None, false, Wood->GetOwner());
				if (W->LineTraceSingleByObjectType(Beneath, FVector(P.X, P.Y, Top + 100.0), FVector(P.X, P.Y, Low - 200.0), FCollisionObjectQueryParams(ECC_WorldStatic), Not)) Snow = static_cast<float>(Beneath.ImpactPoint.Z);
				if (H.ImpactPoint.Z > Snow + 6.f) Hits.Add(H.ImpactPoint);
			}
		// (a place has wood on at least three sides: a flame on a single twig stands in the air)
		TArray<FVector> Good;
		for (const FVector& P : Hits)
		{
			int32 Beside = 0;
			for (const FVector& O : Hits) if (!O.Equals(P) && FVector::Dist2D(O, P) < 13.0 && FMath::Abs(O.Z - P.Z) < 11.0) ++Beside;
			if (Beside >= 3) Good.Add(P);
		}
		Good.Sort([](const FVector& L, const FVector& R) { return L.Z > R.Z; });
		for (const FVector& P : Good)
		{
			bool bFree = Places < 4;
			for (int32 I = 0; bFree && I < Places; ++I) bFree = FVector2D(On[3 * I] * 100.f + From.X - P.X, On[3 * I + 1] * 100.f + From.Y - P.Y).Size() > 15.0;
			// (and all of them on one end of it)
			if (bFree && Places) bFree = FVector2D(On[0] * 100.f + From.X - P.X, On[1] * 100.f + From.Y - P.Y).Size() < 55.0;
			if (!bFree) continue;
			On[3 * Places] = static_cast<float>(P.X - From.X) / 100.f; On[3 * Places + 1] = static_cast<float>(P.Y - From.Y) / 100.f; On[3 * Places + 2] = static_cast<float>(P.Z - From.Z) / 100.f;
			++Places;
		}
		return Places ? Wood : nullptr;
	}

	UStaticMeshComponent* LayRing(AActor* Owner, const FVector& Ground, const FVector& Normal, float Scale, float Yaw)
	{
		UStaticMesh* SM = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Environment/Props/stone_ring_firepit/stone_ring_firepit/StaticMeshes/stone_ring_firepit.stone_ring_firepit"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!SM) return nullptr;
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Owner);
		C->SetStaticMesh(SM);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision); // (nobody's way changes by it)
		C->SetCanEverAffectNavigation(false);
		C->SetUsingAbsoluteLocation(true);
		C->SetUsingAbsoluteRotation(true);
		C->SetUsingAbsoluteScale(true);
		C->SetupAttachment(Owner->GetRootComponent());
		C->RegisterComponent();
		const FQuat Q = FQuat::FindBetweenNormals(FVector::UpVector, Normal) * FQuat(FVector::UpVector, FMath::DegreesToRadians(Yaw));
		C->SetWorldScale3D(FVector(Scale));
		C->SetWorldLocationAndRotation(Ground - FVector(0.f, 0.f, 2.f), Q);
		LGArenaDress::EnvSlots(C);
		return C;
	}

	// no snow lies on stones and logs with a fire between them, only what is left of it on the outside
	void Melt(UPrimitiveComponent* Ring)
	{
		for (int32 I = 0; Ring && I < Ring->GetNumMaterials(); ++I)
		{
			UMaterialInterface* M = Ring->GetMaterial(I);
			float Snow = 0.f;
			if (!M || Cast<UMaterialInstanceDynamic>(M) || !M->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("SnowAmount")), Snow) || Snow <= 0.f) continue;
			if (UMaterialInstanceDynamic* D = Ring->CreateDynamicMaterialInstance(I, M))
			{
				D->SetScalarParameterValue(TEXT("SnowAmount"), Snow * 0.12f);
				D->SetScalarParameterValue(TEXT("Frost"), 0.f);
			}
		}
	}

	// the warm light of a fire that was moved goes with it (only one that may move)
	// the light of a fire that moves: the nearest one within 4.5 m (a map's light may hang well over its fire and may be made to stand still)
	int32 LightsTo(UWorld* W, const FVector& From, const FVector& To)
	{
		UPointLightComponent* Best = nullptr;
		double Near = 450.0;
		for (TActorIterator<AActor> A(W); A; ++A)
		{
			TInlineComponentArray<UPointLightComponent*> Lights(*A);
			for (UPointLightComponent* L : Lights)
				if (const double D = FVector::Dist(L->GetComponentLocation(), From); D < Near) { Near = D; Best = L; }
		}
		if (!Best) return 0;
		if (Best->Mobility != EComponentMobility::Movable) Best->SetMobility(EComponentMobility::Movable);
		Best->SetWorldLocation(To + FVector(0.f, 0.f, 110.f));
		return 1;
	}
}
using namespace LGFlamesRun;

void ULGFireMesh::CollectPSOPrecacheData(const FPSOPrecacheParams& Base, FMaterialInterfacePSOPrecacheParamsList& Out)
{
	UMaterialInterface* M = GetMaterial(0);
	if (!M) return;
	const FVertexFactoryType* Type = &FLocalVertexFactory::StaticType;
	FMaterialInterfacePSOPrecacheParams& P = Out[Out.AddDefaulted()];
	P.MaterialInterface = M;
	P.PSOPrecacheParams = Base;
	P.PSOPrecacheParams.bCastShadow = false;
	if (Type->SupportsManualVertexFetch(GMaxRHIFeatureLevel)) { P.VertexFactoryDataList.Add(FPSOPrecacheVertexFactoryData(Type)); return; }
	// (the vertices as the procedural mesh lays them out: place, two tangents, colour, four pairs of numbers; one vertex says it all)
	static FVertexDeclarationElementList Elements;
	if (Elements.Num() == 0)
	{
		FStaticMeshVertexBuffers B;
		B.PositionVertexBuffer.Init(1);
		B.StaticMeshVertexBuffer.Init(1, 4);
		B.ColorVertexBuffer.Init(1);
		FLocalVertexFactory::FDataType Data;
		B.InitComponentVF(nullptr, 0, false, Data);
		FLocalVertexFactory::GetVertexElements(GMaxRHIFeatureLevel, EVertexInputStreamType::Default, false, Data, Elements);
	}
	P.VertexFactoryDataList.Add(FPSOPrecacheVertexFactoryData(Type, Elements));
}

bool LGFlames::GroundAt(const UWorld* W, const FVector& P, float Up, float Down, float& OutZ)
{
	TArray<FHitResult> Hits;
	if (!W || !W->LineTraceMultiByObjectType(Hits, P + FVector(0.f, 0.f, Up), P - FVector(0.f, 0.f, Down), FCollisionObjectQueryParams(ECC_WorldStatic))) return false;
	for (const FHitResult& H : Hits)
		if (!H.bStartPenetrating && H.ImpactNormal.Z > 0.3f) { OutZ = static_cast<float>(H.ImpactPoint.Z); return true; }
	return false;
}

bool LGFlames::On() { return CVarFire.GetValueOnGameThread() != 0 && Material() != nullptr; }

bool LGFlames::Low()
{
	const int32 C = CVarCards.GetValueOnGameThread();
	return C == 0 || (C < 0 && Scalability::GetQualityLevels().EffectsQuality <= 1);
}

UProceduralMeshComponent* LGFlames::Light(AActor* Owner, USceneComponent* Parent, FName Bone, const FVector& At, float Yaw, const std::vector<FL::Card>& Cards, float Size, float Seconds, float Out, float Bright)
{
	UMaterialInterface* M = Material();
	if (!Owner || !Owner->GetWorld() || !M || Cards.empty()) return nullptr;
	std::vector<FL::Vertex> V;
	std::vector<int> T;
	FL::Mesh(Cards, V, T);
	TArray<FVector> P, N;
	TArray<FVector2D> UV[4];
	TArray<FColor> C;
	TArray<int32> I;
	const int32 Count = static_cast<int32>(V.size());
	P.Reserve(Count);
	C.Reserve(Count);
	for (const FL::Vertex& Q : V)
	{
		P.Emplace(Q.P[0] * 100.f, Q.P[1] * 100.f, Q.P[2] * 100.f);
		N.Emplace(0.f, 0.f, 1.f);
		for (int32 K = 0; K < 4; ++K) UV[K].Emplace(Q.UV[K][0], Q.UV[K][1]);
		C.Emplace(Q.C[0], Q.C[1], Q.C[2], Q.C[3]);
	}
	I.Append(T.data(), static_cast<int32>(T.size()));
	UProceduralMeshComponent* F = NewObject<ULGFireMesh>(Owner);
	F->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	F->SetCanEverAffectNavigation(false);
	F->SetCastShadow(false);
	F->SetReceivesDecals(false);
	F->bAffectDistanceFieldLighting = false;
	F->bUseAsyncCooking = true;
	F->SetUsingAbsoluteRotation(true);
	F->SetUsingAbsoluteScale(true);
	if (Parent) F->SetupAttachment(Parent, Bone);
	else { F->SetUsingAbsoluteLocation(true); if (Owner->GetRootComponent()) F->SetupAttachment(Owner->GetRootComponent()); }
	F->SetMaterial(0, M);
	const float Now = static_cast<float>(Owner->GetWorld()->GetTimeSeconds());
	F->SetCustomPrimitiveDataFloat(DataLitAt, Now);
	F->SetCustomPrimitiveDataFloat(DataEndsAt, Seconds < 0.f ? Never : Now + Seconds);
	F->SetCustomPrimitiveDataFloat(DataDiesIn, Out);
	F->SetCustomPrimitiveDataVector3(DataLeanAt, FVector::ZeroVector);
	F->SetCustomPrimitiveDataFloat(DataSizeAt, Size);
	F->SetCustomPrimitiveDataFloat(DataBrightAt, Bright);
	F->ComponentTags.Add(FName(TEXT("LGFire"), FL::Tongues(Cards) + 1)); // (the count of its tongues, for the gates)
	F->RegisterComponent();
	F->CreateMeshSection(0, P, I, N, UV[0], UV[1], UV[2], UV[3], C, TArray<FProcMeshTangent>(), false);
	F->SetWorldScale3D(FVector(Size));
	F->SetWorldRotation(FRotator(0.f, Yaw, 0.f));
	if (!Parent || Bone.IsNone()) F->SetWorldLocation(At);
	else F->SetRelativeLocation(At);
	return F;
}

void LGFlames::Burn(UPrimitiveComponent* F, float Seconds, float Out)
{
	if (!F || !F->GetWorld()) return;
	F->SetCustomPrimitiveDataFloat(DataEndsAt, static_cast<float>(F->GetWorld()->GetTimeSeconds()) + Seconds);
	F->SetCustomPrimitiveDataFloat(DataDiesIn, Out);
}

void LGFlames::Again(UPrimitiveComponent* F, float Seconds, float Out)
{
	if (!F || !F->GetWorld()) return;
	F->SetCustomPrimitiveDataFloat(DataLitAt, static_cast<float>(F->GetWorld()->GetTimeSeconds()));
	Burn(F, Seconds, Out);
}

void LGFlames::Lean(UPrimitiveComponent* F, const FVector& L)
{
	if (!F) return;
	const TArray<float>& D = F->GetCustomPrimitiveData().Data;
	if (D.Num() > DataLeanAt + 2 && FMath::Abs(D[DataLeanAt] - L.X) < 0.02 && FMath::Abs(D[DataLeanAt + 1] - L.Y) < 0.02 && FMath::Abs(D[DataLeanAt + 2] - L.Z) < 0.02) return;
	F->SetCustomPrimitiveDataVector3(DataLeanAt, L);
}

int32 LGFlames::TonguesOf(const UPrimitiveComponent* F)
{
	if (F) for (const FName& T : F->ComponentTags) if (T.GetComparisonIndex() == FName(TEXT("LGFire")).GetComparisonIndex()) return T.GetNumber() - 1;
	return 0;
}

void LGFlames::InRing(AActor* Owner, UPrimitiveComponent* Ring, float Strength)
{
	if (!Owner || !Ring) return;
	// (Seyra's hearth: the piece that carries the fire is laid small in the ash of the map's own great ring. The fire is the great one's)
	double Wider = 1.5 * Ring->Bounds.BoxExtent.X;
	bool bGreat = false;
	for (TActorIterator<AActor> A(Owner->GetWorld()); A; ++A)
	{
		TInlineComponentArray<UStaticMeshComponent*> Meshes(*A);
		for (UStaticMeshComponent* M : Meshes)
			if (M != Ring && M->GetStaticMesh() && M->Bounds.BoxExtent.X > Wider && M->GetStaticMesh()->GetName().Contains(TEXT("firepit")) && FVector::Dist(M->Bounds.Origin, Ring->Bounds.Origin) < 80.0)
			{
				Ring->SetVisibility(false);
				Ring = M;
				Wider = M->Bounds.BoxExtent.X;
				bGreat = true;
				UE_LOG(LogLastGod, Log, TEXT("Fire: the great ring's own, %.1f m across"), Wider / 50.0);
			}
	}
	Melt(Ring);
	const FBoxSphereBounds& B = Ring->Bounds;
	const float Wide = static_cast<float>(FMath::Min(B.BoxExtent.X, B.BoxExtent.Y)) / 100.f; // the ring's outer half width, m
	const float R = Wide * 0.55f, Tall = FMath::Clamp(R * 2.9f * Strength, 0.35f, 1.7f);
	const FVector Foot(B.Origin.X, B.Origin.Y, B.Origin.Z - B.BoxExtent.Z);
	Light(Owner, nullptr, NAME_None, Foot + FVector(0.f, 0.f, FMath::Min(12.f, static_cast<float>(B.BoxExtent.Z) * 0.5f)), 0.f, FL::Bed(R, Tall, Low(), ++GSeed));
	// (she speaks from it: a second, tall fire stands in the middle of the wide one)
	if (bGreat) Light(Owner, nullptr, NAME_None, Foot + FVector(0.f, 0.f, FMath::Min(20.f, static_cast<float>(B.BoxExtent.Z) * 0.6f)), 0.f, FL::Bed(R * 0.45f, 1.7f, Low(), ++GSeed));
}

bool LGFlames::Relight(UNiagaraComponent* Old)
{
	// (once for each: a scene that opens a map with a boss's own fire, part 8's, has the level gone over before the game mode does it, and
	// ten fires were lit twice, one inside the other)
	static const FName Relit(TEXT("LGRelit"));
	if (Old && Old->ComponentHasTag(Relit)) return true;
	UWorld* W = Old ? Old->GetWorld() : nullptr;
	AActor* Owner = Old ? Old->GetOwner() : nullptr;
	if (!W || !Owner || !W->IsGameWorld() || !On()) return false;
	FVector At = Old->GetComponentLocation();
	const float Scale = static_cast<float>(Old->GetComponentScale().X);
	const int32 Seed = ++GSeed;
	bool bBowl = false;
	UPrimitiveComponent* Ring = RingAt(W, At, bBowl);
	const TCHAR* Kind = TEXT("");
	if (Ring)
	{
		Kind = bBowl ? TEXT("a brazier") : TEXT("a ring with logs");
		if (bBowl)
		{
			// (a bowl of stones and nothing in it: the ring's logs, laid small inside it)
			const FBoxSphereBounds& B = Ring->Bounds;
			const float Wide = static_cast<float>(FMath::Min(B.BoxExtent.X, B.BoxExtent.Y));
			UStaticMeshComponent* In = LayRing(Owner, FVector(B.Origin.X, B.Origin.Y, B.Origin.Z - B.BoxExtent.Z * 0.8), FVector::UpVector, 1.f, Seed * 47.f);
			if (In)
			{
				In->SetWorldScale3D(FVector(Wide * 0.6f / FMath::Max(1.f, static_cast<float>(In->GetStaticMesh()->GetBounds().BoxExtent.X))));
				InRing(Owner, In, 1.15f);
			}
			else InRing(Owner, Ring, 1.f);
		}
		else InRing(Owner, Ring, FMath::Lerp(0.8f, 1.f, FMath::Clamp(Scale, 0.f, 1.f)));
	}
	else if (Scale >= 0.5f)
	{
		// a flame on bare snow: it gets the stones and the wood the village's fires have. One stands inside a rock: it comes out
		// to the nearest flat, open ground
		FHitResult G;
		const auto Open = [&](const FVector& P, FHitResult& H) { FHitResult Roof; return Under(W, P, H, 60.f) && H.ImpactNormal.Z > 0.93f && H.ImpactPoint.Z < P.Z + 25.f && !W->LineTraceSingleByObjectType(Roof, H.ImpactPoint + FVector(0, 0, 900.f), H.ImpactPoint + FVector(0, 0, 40.f), FCollisionObjectQueryParams(ECC_WorldStatic)); };
		bool bIn = Under(W, At, G, 60.f) && G.ImpactPoint.Z > At.Z + 5.f;
		if (bIn)
			for (float Far = 150.f; bIn && Far <= 450.f; Far += 75.f)
				for (int32 K = 0; bIn && K < 12; ++K)
				{
					const FVector P = At + FVector(FMath::Cos(K * UE_PI / 6.f), FMath::Sin(K * UE_PI / 6.f), 0.f) * Far;
					FHitResult H, Edge;
					// (and the stones round it stand free too)
					if (Open(P, H) && Open(P + FVector(70, 0, 0), Edge) && Open(P - FVector(70, 0, 0), Edge) && Open(P + FVector(0, 70, 0), Edge) && Open(P - FVector(0, 70, 0), Edge)) { G = H; bIn = false; Kind = TEXT("a ring laid beside the rock it stood in"); }
				}
		if (!G.bBlockingHit) return false;
		if (*Kind)
		{
			const int32 Moved = LightsTo(W, At, G.ImpactPoint);
			UE_LOG(LogLastGod, Log, TEXT("Fire: %s goes from js [%.1f, %.1f] to [%.1f, %.1f], %d lights with it"), *Owner->GetName(), At.Y / 100.0, -At.X / 100.0, G.ImpactPoint.Y / 100.0, -G.ImpactPoint.X / 100.0, Moved);
			At = G.ImpactPoint;
		}
		if (!*Kind) Kind = bIn ? TEXT("a ring laid on the rock") : TEXT("a ring laid under it");
		UStaticMeshComponent* Laid = LayRing(Owner, G.ImpactPoint, G.ImpactNormal, FMath::Clamp(Scale, 0.7f, 1.f), Seed * 47.f);
		const float Wide = Laid ? static_cast<float>(Laid->Bounds.BoxExtent.X) / 100.f : 0.6f;
		const FVector Nor = G.ImpactNormal;
		Light(Owner, nullptr, NAME_None, G.ImpactPoint, 0.f, FL::Ground(Wide * 0.75f, static_cast<float>(-Nor.X / Nor.Z), static_cast<float>(-Nor.Y / Nor.Z), Seed));
		if (Laid) InRing(Owner, Laid, 1.f);
		else Light(Owner, nullptr, NAME_None, G.ImpactPoint, 0.f, FL::Bed(0.4f, 1.f, Low(), Seed));
	}
	else
	{
		// a stump that still burns: on its top, not inside it, and never over loose branches in the air
		FHitResult G;
		if (!Under(W, At, G, 120.f)) return false;
		Kind = TEXT("a stump");
		float On[12];
		int32 Places = 0;
		if (UPrimitiveComponent* Wood = WoodAt(W, At, G.ImpactPoint, On, Places)) { Kind = TEXT("a stump, on its wood"); UE_LOG(LogLastGod, Log, TEXT("Fire: %d places on %s"), Places, *GetNameSafe(Cast<UStaticMeshComponent>(Wood)->GetStaticMesh())); }
		Light(Owner, nullptr, NAME_None, G.ImpactPoint, Places ? 0.f : Seed * 61.f, FL::Smoulder(0.34f, Low(), Seed, Places ? On : nullptr, Places));
		At = G.ImpactPoint + (Places ? FVector(On[0], On[1], On[2]) * 100.f : FVector::ZeroVector);
	}
	// (the old one stays where it is, dark: the crackle at each fire goes by its name)
	Old->ComponentTags.Add(Relit);
	Old->Deactivate();
	Old->SetVisibility(false);
	UE_LOG(LogLastGod, Log, TEXT("Fire: %s relit at js [%.1f, %.2f, %.1f], scale %.2f, %s"), *Owner->GetName(), At.Y / 100.0, At.Z / 100.0, -At.X / 100.0, Scale, Kind);
	return true;
}
