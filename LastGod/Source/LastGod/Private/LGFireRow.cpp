// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// QA: fires side by side at one place, and a census of every fire a map holds (not in Shipping).
//   -devFireRow=<file.json>   a row of fires over the ground of the map, 1.80 m posts between them for the size
//   -devFireCount             once a second: how many fires burn at once and how many sprites they draw
//   -devFireCensus            one log line for each fire of the map: where it is, how far over the ground, what it burns on
// The file: {"part of the world": "...", "at": [x, z], "along": [1, 0], "step": 1.7, "after": 2, "posts": true, "items": [
//   {"system": "/Game/VFX/NS_Fire.NS_Fire", "scale": 1, "up": 0.25, "on": 1.6, "off": 0.6,          a Niagara system (on/off: lit
//    "material": "...", "scalars": {"Intensity": 0.3}, "vectors": {"CoreTint": [1,1,1]}},           again and again, as a hit does)
//   {"burn": 1.0, "every": 1.7},                                                                    ALGBurnFlame, FIRE's burn on a foe
//   {"flame": "bed|smoulder|wave|wall|body|thrown", "radius": 0.4, "tall": 1.1},                       the game's own fire (LGFlames.h), with "body" on that body
//   {"mesh": "...", "material": "...", "scale": [1,1,2], "copies": 3, "wide": 0.3, "vectors": {}},  cards of a mesh
//   {"body": "/Game/...SKM", ...}                                                                   any of them with a body in it
// ] }. metres, x and z as in the game's data. "material" on a system is worn by its first sprite renderer from then on (the asset
// itself is changed, so two items of one system wear the same).
#include "CoreMinimal.h"
#include "LastGod.h"

#if !UE_BUILD_SHIPPING
#include "LGFlamesRuntime.h"
#include "LGSurgeFX.h"
#include "LGTypes.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/DelayedAutoRegister.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "NiagaraComponent.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraEmitterInstance.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSpriteRendererProperties.h"
#include "NiagaraSystem.h"
#include "NiagaraSystemInstance.h"
#include "NiagaraSystemInstanceController.h"
#include "ProceduralMeshComponent.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "TimerManager.h"
#include "UObject/UObjectIterator.h"

namespace LGFireRowRun
{
	double Num(const TSharedPtr<FJsonObject>& O, const TCHAR* Key, double Or) { double V = Or; O->TryGetNumberField(Key, V); return V; }
	FVector2D Two(const TSharedPtr<FJsonObject>& O, const TCHAR* Key, FVector2D Or)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		return O->TryGetArrayField(Key, A) && A->Num() >= 2 ? FVector2D((*A)[0]->AsNumber(), (*A)[1]->AsNumber()) : Or;
	}
	FVector OnGround(UWorld* W, const FVector& At, float From = 400.f)
	{
		FHitResult Hit;
		return W->LineTraceSingleByObjectType(Hit, At + FVector(0, 0, From), At - FVector(0, 0, 3000.f), FCollisionObjectQueryParams(ECC_WorldStatic)) ? Hit.ImpactPoint : At;
	}
	UMaterialInstanceDynamic* Dressed(const TSharedPtr<FJsonObject>& O, UMaterialInterface* Base, UObject* Outer)
	{
		if (!Base) return nullptr;
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, Outer);
		const TSharedPtr<FJsonObject>* P = nullptr;
		if (O->TryGetObjectField(TEXT("scalars"), P)) for (const auto& It : (*P)->Values) M->SetScalarParameterValue(FName(*It.Key), It.Value->AsNumber());
		if (O->TryGetObjectField(TEXT("vectors"), P))
			for (const auto& It : (*P)->Values)
				if (const TArray<TSharedPtr<FJsonValue>>& A = It.Value->AsArray(); A.Num() >= 3) M->SetVectorParameterValue(FName(*It.Key), FLinearColor(A[0]->AsNumber(), A[1]->AsNumber(), A[2]->AsNumber(), 1.f));
		M->AddToRoot();
		return M;
	}
	UMaterialInterface* MaterialOf(const TSharedPtr<FJsonObject>& O)
	{
		FString Path;
		return O->TryGetStringField(TEXT("material"), Path) ? LoadObject<UMaterialInterface>(nullptr, *Path) : nullptr;
	}
	// what each sprite renderer of a system wears; the first one is dressed anew when the item asks for it
	void Sprites(UNiagaraSystem* Sys, const TSharedPtr<FJsonObject>& O)
	{
		const bool bDress = O->HasField(TEXT("material")) || O->HasField(TEXT("scalars")) || O->HasField(TEXT("vectors")) || O->HasField(TEXT("pivot")) || O->HasField(TEXT("upright"));
		bool bFirst = true;
		for (FNiagaraEmitterHandle& H : Sys->GetEmitterHandles())
			if (FVersionedNiagaraEmitterData* E = H.GetEmitterData())
				for (UNiagaraRendererProperties* R : E->GetRenderers())
					if (UNiagaraSpriteRendererProperties* S = Cast<UNiagaraSpriteRendererProperties>(R))
					{
						UE_LOG(LogLastGod, Log, TEXT("FireRow: %s: emitter %s (%s, on %d) wears %s, sub image %gx%g, aligned %d, facing %d"), *Sys->GetName(), *H.GetName().ToString(),
							E->SimTarget == ENiagaraSimTarget::CPUSim ? TEXT("CPU") : TEXT("GPU"), H.GetIsEnabled(), *GetNameSafe(S->Material), S->SubImageSize.X, S->SubImageSize.Y, static_cast<int32>(S->Alignment), static_cast<int32>(S->FacingMode));
						if (!bDress || !bFirst) continue;
						bFirst = false;
						UMaterialInterface* Base = MaterialOf(O);
						S->Material = Dressed(O, Base ? Base : S->Material.Get(), GetTransientPackage());
						// (our flames are born turned by any angle from 0 to 360 degrees; pointed along their own way up they stand)
						bool bUpright = false;
						if (O->TryGetBoolField(TEXT("upright"), bUpright) && bUpright) S->Alignment = ENiagaraSpriteAlignment::VelocityAligned;
						S->PivotInUVSpace = Two(O, TEXT("pivot"), S->PivotInUVSpace);
					}
	}

	void Lay(UWorld* W, const TSharedPtr<FJsonObject>& Root)
	{
		const FVector2D At = Two(Root, TEXT("at"), FVector2D::ZeroVector), Along = Two(Root, TEXT("along"), FVector2D(1.0, 0.0)).GetSafeNormal();
		const double Step = Num(Root, TEXT("step"), 1.7);
		const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
		if (!Root->TryGetArrayField(TEXT("items"), Items)) return;
		AActor* Holder = W->SpawnActor<AActor>();
		USceneComponent* Top = NewObject<USceneComponent>(Holder);
		Holder->SetRootComponent(Top);
		Top->RegisterComponent();
		const auto Mesh = [&](const TCHAR* Path, const FVector& Where, const FRotator& Rot, const FVector& Scale, UMaterialInterface* Mat)
		{
			UStaticMesh* SM = LoadObject<UStaticMesh>(nullptr, Path);
			if (!SM) { UE_LOG(LogLastGod, Warning, TEXT("FireRow: no mesh %s"), Path); return; }
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Holder);
			C->SetStaticMesh(SM);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCastShadow(false);
			C->SetupAttachment(Top);
			C->RegisterComponent();
			C->SetWorldLocationAndRotation(Where, Rot);
			C->SetWorldScale3D(Scale);
			if (Mat) for (int32 I = 0; I < C->GetNumMaterials(); ++I) C->SetMaterial(I, Mat);
		};
		bool bPosts = true;
		Root->TryGetBoolField(TEXT("posts"), bPosts);
		for (int32 I = 0; I < Items->Num(); ++I)
		{
			const TSharedPtr<FJsonObject> O = (*Items)[I]->AsObject();
			if (!O.IsValid()) continue;
			const double Off = (I - 0.5 * (Items->Num() - 1)) * Step;
			const FVector Foot = OnGround(W, LG::FromJs(At.X + Along.X * Off, 0.0, At.Y + Along.Y * Off));
			const FVector Side = (LG::FromJs(Along.X, 0.0, Along.Y)).GetSafeNormal();
			// (a post 1.80 m tall and 4 cm wide beside each, so a size can be read off the picture)
			if (bPosts) Mesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), Foot + Side * Step * 50.0 + FVector(0, 0, 90.f), FRotator::ZeroRotator, FVector(0.04f, 0.04f, 1.8f), nullptr);
			FString Path;
			USkeletalMeshComponent* Man = nullptr;
			if (O->TryGetStringField(TEXT("body"), Path))
				if (USkeletalMesh* SK = LoadObject<USkeletalMesh>(nullptr, *Path))
				{
					USkeletalMeshComponent* C = NewObject<USkeletalMeshComponent>(Holder);
					C->SetSkeletalMesh(SK);
					C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					C->SetupAttachment(Top);
					C->RegisterComponent();
					C->SetWorldLocationAndRotation(Foot, FRotator(0.f, Num(O, TEXT("yaw"), 0.0), 0.f));
					Man = C;
				}
			const FVector Where = Foot + FVector(0, 0, 100.0 * Num(O, TEXT("up"), 0.25));
			const float Scale = O->HasTypedField<EJson::Number>(TEXT("scale")) ? static_cast<float>(Num(O, TEXT("scale"), 1.0)) : 1.f;
			UE_LOG(LogLastGod, Log, TEXT("FireRow: item %d at %s"), I, *Where.ToCompactString());
			if (O->TryGetStringField(TEXT("system"), Path))
			{
				UNiagaraSystem* Sys = LoadObject<UNiagaraSystem>(nullptr, *Path);
				if (!Sys) { UE_LOG(LogLastGod, Warning, TEXT("FireRow: no system %s"), *Path); continue; }
				Sprites(Sys, O);
				UNiagaraComponent* N = UNiagaraFunctionLibrary::SpawnSystemAtLocation(W, Sys, Where, FRotator::ZeroRotator, FVector(Scale), false, true, ENCPoolMethod::None);
				const float On = Num(O, TEXT("on"), 0.0), Dark = Num(O, TEXT("off"), 0.6);
				if (N && On > 0.f)
				{
					// lit for On seconds, dark for Dark, again and again
					const TWeakObjectPtr<UNiagaraComponent> P(N);
					FTimerHandle H1, H2;
					W->GetTimerManager().SetTimer(H1, FTimerDelegate::CreateLambda([P]() { if (P.IsValid()) P->Activate(true); }), On + Dark, true, 0.01f);
					W->GetTimerManager().SetTimer(H2, FTimerDelegate::CreateLambda([P]() { if (P.IsValid()) P->Deactivate(); }), On + Dark, true, On);
				}
			}
			else if (O->TryGetStringField(TEXT("flame"), Path))
			{
				namespace FL = LGCore::Flames;
				const TWeakObjectPtr<UWorld> P(W);
				const float R = Num(O, TEXT("radius"), 0.4), Tall = Num(O, TEXT("tall"), 1.1), Yaw = Num(O, TEXT("yaw"), 0.0), On = Num(O, TEXT("on"), -1.0);
				const auto Lit = [P, Holder, Where, Path, R, Tall, Yaw, On, I]()
				{
					if (!P.IsValid()) return;
					const bool bLow = LGFlames::Low();
					LGFlames::Light(Holder, nullptr, NAME_None, Where, Yaw, Path == TEXT("wave") ? FL::Wave(R * 2.5f, bLow, nullptr, I) : Path == TEXT("wall") ? FL::Wall(R * 2.f, Tall, bLow, I) : Path == TEXT("thrown") ? FL::Thrown(1.f, bLow, I)
						: Path == TEXT("smoulder") ? FL::Smoulder(R, bLow, I) : FL::Bed(R, Tall, bLow, I), 1.f, On);
				};
				FTimerHandle H;
				if (On > 0.f) W->GetTimerManager().SetTimer(H, FTimerDelegate::CreateLambda(Lit), On + Num(O, TEXT("off"), 0.6), true, 0.01f);
				else Lit();
			}
			else if (O->HasField(TEXT("burn")))
			{
				const TWeakObjectPtr<UWorld> P(W);
				const float Size = Num(O, TEXT("burn"), 1.0), Secs = Num(O, TEXT("seconds"), 1.6);
				FTimerHandle H;
				W->GetTimerManager().SetTimer(H, FTimerDelegate::CreateLambda([P, Where, Size, Secs, Man]() { if (P.IsValid()) ALGBurnFlame::Spawn(P.Get(), Where, Size, Secs, Man); }), Num(O, TEXT("every"), 1.7), true, 0.01f);
			}
			else if (O->TryGetStringField(TEXT("mesh"), Path))
			{
				const TArray<TSharedPtr<FJsonValue>>* S3 = nullptr;
				FVector S(Scale);
				if (O->TryGetArrayField(TEXT("scale"), S3) && S3->Num() >= 3) S = FVector((*S3)[0]->AsNumber(), (*S3)[1]->AsNumber(), (*S3)[2]->AsNumber());
				const int32 Copies = FMath::Clamp(static_cast<int32>(Num(O, TEXT("copies"), 1)), 1, 24);
				const double Wide = 100.0 * Num(O, TEXT("wide"), 0.25), High = 100.0 * Num(O, TEXT("high"), 0.0);
				UStaticMesh* SM = LoadObject<UStaticMesh>(nullptr, *Path);
				UMaterialInterface* Base = MaterialOf(O);
				if (!Base && SM) Base = SM->GetMaterial(0);
				UMaterialInterface* Mat = O->HasField(TEXT("scalars")) || O->HasField(TEXT("vectors")) ? Dressed(O, Base, GetTransientPackage()) : Base;
				for (int32 K = 0; K < Copies; ++K)
				{
					const double Turn = K * 2.39996, R = Copies > 1 ? Wide * FMath::Sqrt((K + 0.5) / Copies) : 0.0, F = 0.75 + 0.5 * FMath::Frac(K * 0.618);
					Mesh(*Path, Where + FVector(FMath::Cos(Turn) * R, FMath::Sin(Turn) * R, High * FMath::Frac(K * 0.382)), FRotator(0.f, K * 67.f, 0.f), S * F, Mat);
				}
			}
		}
	}

	// every fire of the map: 1 of its NS_Fire components or lights hangs in the air, is under the snow or burns on nothing?
	void Census(UWorld* W)
	{
		for (TActorIterator<AActor> It(W); It; ++It)
		{
			TArray<UNiagaraComponent*> Comps;
			It->GetComponents(Comps);
			for (const UNiagaraComponent* N : Comps)
			{
				if (!N->GetAsset()) continue;
				const FString Name = N->GetAsset()->GetName();
				if (!Name.Contains(TEXT("Fire")) && !Name.Contains(TEXT("Flame")) && !Name.Contains(TEXT("Ember"))) continue;
				const FVector P = N->GetComponentLocation(), G = OnGround(W, P, 2500.f);
				FHitResult Down;
				const bool bDown = W->LineTraceSingleByObjectType(Down, P + FVector(0, 0, 60.f), P - FVector(0, 0, 3000.f), FCollisionObjectQueryParams(ECC_WorldStatic));
				FString Near;
				for (TActorIterator<AActor> B(W); B; ++B)
				{
					TInlineComponentArray<UStaticMeshComponent*> Meshes(*B);
					for (const UStaticMeshComponent* M : Meshes)
						if (M->GetStaticMesh() && M->Bounds.BoxExtent.GetMax() < 600.0 && FVector::Dist2D(M->Bounds.Origin, P) < 120.0 && FMath::Abs(M->Bounds.Origin.Z - P.Z) < 250.0) Near += M->GetStaticMesh()->GetName() + TEXT(" ");
				}
				UE_LOG(LogLastGod, Log, TEXT("FireCensus: %s scale %.2f at js [%.1f, %.2f, %.1f], %.2f m over what is under it (%s), %.2f m over the top of everything there; within 1.2 m: %s"), *Name, N->GetComponentScale().X,
					P.Y / 100.0, P.Z / 100.0, -P.X / 100.0, bDown ? (P.Z - Down.ImpactPoint.Z) / 100.0 : -99.0, *GetNameSafe(bDown ? Down.GetActor() : nullptr), (P.Z - G.Z) / 100.0, Near.IsEmpty() ? TEXT("nothing") : *Near);
			}
		}
	}

	// how many fires burn at once, and how many flame, spark and smoke sprites they draw: once a second the most since the last line
	void Count(UWorld* W)
	{
		static double Said = 0.0;
		static int32 MostFires = 0, MostSprites = 0, BestFires = 0, BestSprites = 0;
		static FString What;
		int32 Fires = 0, Sprites = 0;
		TMap<FString, FIntPoint> Of;
		for (TObjectIterator<UNiagaraComponent> It; It; ++It)
		{
			if (It->GetWorld() != W || !It->GetAsset() || !It->IsVisible()) continue;
			const FString Name = (It->GetAsset()->GetPathName().Contains(TEXT("NiagaraExamples")) ? TEXT("pack ") : TEXT("")) + It->GetAsset()->GetName();
			if (!Name.Contains(TEXT("Fire")) && !Name.Contains(TEXT("Flame")) && !Name.Contains(TEXT("Ember")) && !Name.Contains(TEXT("Burn"))) continue;
			const FNiagaraSystemInstanceControllerConstPtr C = It->GetSystemInstanceController();
			const FNiagaraSystemInstance* I = C.IsValid() ? C->GetSystemInstance_Unsafe() : nullptr;
			if (!I) continue;
			int32 N = 0;
			for (const FNiagaraEmitterInstanceRef& E : I->GetEmitters()) N += E->GetNumParticles();
			if (N <= 0) continue;
			++Fires;
			Sprites += N;
			FIntPoint& O = Of.FindOrAdd(Name);
			++O.X;
			O.Y += N;
		}
		// our own fires: how many are being drawn, and their tongues
		for (TObjectIterator<UProceduralMeshComponent> It; It; ++It)
		{
			if (It->GetWorld() != W || !It->IsVisible()) continue;
			const int32 N = LGFlames::TonguesOf(*It);
			const TArray<float>& D = It->GetCustomPrimitiveData().Data;
			if (N <= 0 || D.Num() < 3 || W->GetTimeSeconds() > D[1] + D[2]) continue;
			++Fires;
			Sprites += N;
			FIntPoint& O = Of.FindOrAdd(TEXT("own tongues"));
			++O.X;
			O.Y += N;
		}
		if (Sprites > MostSprites)
		{
			MostSprites = Sprites;
			What.Reset();
			for (const TPair<FString, FIntPoint>& O : Of) What += FString::Printf(TEXT(" %s x%d = %d"), *O.Key, O.Value.X, O.Value.Y);
		}
		MostFires = FMath::Max(MostFires, Fires);
		if (W->GetTimeSeconds() - Said < 1.0 && W->GetTimeSeconds() >= Said) return;
		Said = W->GetTimeSeconds();
		BestFires = FMath::Max(BestFires, MostFires);
		BestSprites = FMath::Max(BestSprites, MostSprites);
		UE_LOG(LogLastGod, Log, TEXT("FireCount: %.1f s: %d fires, %d sprites (%s ); the most so far %d fires, %d sprites"), Said, MostFires, MostSprites, *What, BestFires, BestSprites);
		MostFires = MostSprites = 0;
		What.Reset();
	}

	// (early: at the end of the engine's start the first map is already up and its actors are past this call)
	FDelayedAutoRegisterHelper Register(EDelayedRegisterRunPhase::ObjectSystemReady, []()
	{
		FString File;
		const bool bCensus = FParse::Param(LGLaunch::Line(), TEXT("devFireCensus")), bCount = FParse::Param(LGLaunch::Line(), TEXT("devFireCount"));
		if (!FParse::Value(LGLaunch::Line(), TEXT("devFireRow="), File) && !bCensus && !bCount) return;
		FWorldDelegates::OnWorldInitializedActors.AddLambda([File, bCensus, bCount](const FActorsInitializedParams& P)
		{
			UWorld* W = P.World;
			if (!W || !W->IsGameWorld()) return;
			const TWeakObjectPtr<UWorld> Own = W; // the timers belong to the game, not to the map: they outlive the first map
			FTimerHandle H1, H2, H3;
			if (bCount) W->GetTimerManager().SetTimer(H3, FTimerDelegate::CreateLambda([Own]() { if (Own.IsValid()) Count(Own.Get()); }), 0.05f, true);
			if (bCensus) W->GetTimerManager().SetTimer(H1, FTimerDelegate::CreateLambda([Own]() { if (Own.IsValid()) Census(Own.Get()); }), 1.5f, false);
			FString Text;
			TSharedPtr<FJsonObject> Root;
			if (File.IsEmpty()) return;
			if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) { UE_LOG(LogLastGod, Error, TEXT("FireRow: %s is not read"), *File); return; }
			W->GetTimerManager().SetTimer(H2, FTimerDelegate::CreateLambda([Own, Root]() { if (Own.IsValid()) Lay(Own.Get(), Root); }), FMath::Max(0.1f, static_cast<float>(Num(Root, TEXT("after"), 1.0))), false);
		});
	});
}
#endif
