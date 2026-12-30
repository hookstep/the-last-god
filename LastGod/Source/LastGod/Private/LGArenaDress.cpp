// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGArenaDress.h"
#include "LGCore/LGLamp.h"
#include "LGFlamesRuntime.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraSystem.h"
#include "ProceduralMeshComponent.h"

int32 LGArenaDress::EnvSlots(UStaticMeshComponent* C)
{
	if (!C) return 0;
	static const TCHAR* Keys[] = { TEXT("Stone"), TEXT("Timber"), TEXT("Planks"), TEXT("Roof"), TEXT("Snow"), TEXT("Iron"), TEXT("Cloth"), TEXT("Leather"), TEXT("Ash") };
	int32 Set = 0;
	const TArray<FName> Slots = C->GetMaterialSlotNames();
	for (int32 I = 0; I < Slots.Num(); ++I)
		for (const TCHAR* K : Keys)
			if (Slots[I].ToString().Contains(K))
			{
				const FString Path = FString::Printf(TEXT("/Game/Materials/MI_Env%s.MI_Env%s"), K, K);
				if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet)) { C->SetMaterial(C->GetMaterialIndex(Slots[I]), M); ++Set; }
				break;
			}
	return Set;
}

void LGArenaDress::FireAndLight(AActor* Owner, UStaticMeshComponent* C, float FireScale, float Candelas, float RadiusCm, const FLinearColor& Colour)
{
	if (!Owner || !C) return;
	// (the village's pits: the flame a quarter metre over the ring's foot, its light 1.2 m up, 45 cd over 9 m)
	const FVector Foot = C->Bounds.Origin - FVector(0.f, 0.f, C->Bounds.BoxExtent.Z);
	if (FireScale > 0.f && LGFlames::On()) LGFlames::InRing(Owner, C, FMath::Clamp(FireScale, 0.6f, 1.3f)); // (lg.Fire)
	else if (FireScale > 0.f)
		if (UNiagaraSystem* Fire = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/VFX/NS_Fire.NS_Fire"), nullptr, LOAD_NoWarn | LOAD_Quiet))
			UNiagaraFunctionLibrary::SpawnSystemAttached(Fire, C, NAME_None, Foot + FVector(0.f, 0.f, 25.f * FireScale), FRotator::ZeroRotator, FVector(FireScale), EAttachLocation::KeepWorldPosition, false, ENCPoolMethod::None);
	if (Candelas > 0.f && RadiusCm > 0.f)
	{
		UPointLightComponent* L = NewObject<UPointLightComponent>(Owner);
		L->SetupAttachment(C);
		L->RegisterComponent();
		L->SetWorldLocation(Foot + FVector(0.f, 0.f, 120.f));
		L->SetIntensityUnits(ELightUnits::Candelas);
		L->SetIntensity(Candelas);
		L->SetLightColor(Colour);
		L->SetAttenuationRadius(RadiusCm);
		L->SetSourceRadius(30.f);
		L->SetCastShadows(false);
		L->SetVolumetricScatteringIntensity(0.f);
	}
}

// a thin column of smoke over a fire, to be seen from far down the path. The smoke alone of the village's own fire (the last
// emitter of NS_Fire, Scripts/vfx_spec.json: CPU sprites with a material that brings its own light), one over the other, each
// wider: it is cooked and drawn on every phone. The examples pack's NS_Smoke_Plume is neither: a phone drew it as brown slabs
// hanging in the air and ALGGameMode::TrimForPhone takes it away there
static TAutoConsoleVariable<int32> CVarArenaSmoke(TEXT("lg.ArenaSmoke"), 1, TEXT("1.0.51: an arena's fire with \"smoke\" in the data has a column of it over it; 0: none, as 1.0.50"));
static void Smoke(UStaticMeshComponent* C, float Size)
{
	UNiagaraSystem* Fire = CVarArenaSmoke.GetValueOnGameThread() != 0 ? LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/VFX/NS_Fire.NS_Fire"), nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr;
	if (!Fire || Size <= 0.f) return;
	const FVector Foot = C->Bounds.Origin - FVector(0.f, 0.f, C->Bounds.BoxExtent.Z);
	const TArray<FNiagaraEmitterHandle>& Parts = Fire->GetEmitterHandles();
	// (some 15 m high, a stage every 2 m, its clouds are no wider for the scale: the slope before the lake hides its first 7 from where Arin says he sees it, 45 m away)
	for (int32 K = 0; K < 7; ++K)
		if (UNiagaraComponent* N = UNiagaraFunctionLibrary::SpawnSystemAttached(Fire, C, NAME_None, Foot + FVector(0.f, 0.f, (130.f + 200.f * K) * Size), FRotator::ZeroRotator, FVector(Size * (1.f + 0.2f * K)), EAttachLocation::KeepWorldPosition, false, ENCPoolMethod::None))
		{
			N->ComponentTags.Add(LGArenaDress::SmokeTag());
			for (int32 I = 0; I + 1 < Parts.Num(); ++I) N->SetEmitterEnable(Parts[I].GetName(), false);
		}
}

// "lantern": true: the prop's own mesh is the flame, and round it stands the iron of a lantern (LGCore/LGLamp.h, one piece) with
// a soft halo in it, as in the tithe lanterns. It lights nothing. On Saska's sledge a bare glowing cube stood for it
static void Lantern(AActor* Owner, UStaticMeshComponent* Flame)
{
	const LGCore::Lamp::FShape Shape = LGCore::Lamp::Cage();
	TArray<FVector> At, Out;
	TArray<FVector2D> Uv;
	TArray<FProcMeshTangent> Along;
	for (const LGCore::IronRing::FVertex& P : Shape.At)
	{
		At.Emplace(P.X, P.Y, P.Z);
		Out.Emplace(P.Nx, P.Ny, P.Nz);
		Uv.Emplace(P.U, P.V);
		Along.Emplace(FVector(P.Tx, P.Ty, P.Tz), false);
	}
	TArray<int32> Tri;
	for (const int T : Shape.Tri) Tri.Add(T);
	UProceduralMeshComponent* Iron = NewObject<UProceduralMeshComponent>(Owner);
	Iron->SetupAttachment(Flame);
	Iron->SetAbsolute(false, false, true); // (the flame is a ball drawn long: its scale is its own)
	Iron->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Iron->SetGenerateOverlapEvents(false);
	Iron->SetCanEverAffectNavigation(false);
	Iron->SetCastShadow(false);
	Iron->RegisterComponent();
	Iron->SetWorldScale3D(FVector::OneVector);
	Iron->CreateMeshSection(0, At, Tri, Out, Uv, {}, Along, false);
	if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/MI_EnvIron.MI_EnvIron"), nullptr, LOAD_NoWarn | LOAD_Quiet)) Iron->SetMaterial(0, M);
	UMaterialInterface* Soft = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Orb.M_Orb"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Soft) return;
	UStaticMeshComponent* Halo = NewObject<UStaticMeshComponent>(Owner);
	Halo->SetStaticMesh(Flame->GetStaticMesh());
	Halo->SetupAttachment(Flame);
	Halo->SetAbsolute(false, false, true);
	Halo->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Halo->SetCastShadow(false);
	Halo->RegisterComponent();
	Halo->SetWorldScale3D(FVector(0.19f));
	if (UMaterialInstanceDynamic* M = Halo->CreateDynamicMaterialInstance(0, Soft))
	{
		M->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.42f, 0.76f, 1.f));
		M->SetScalarParameterValue(TEXT("Intensity"), 0.8f);
		M->SetScalarParameterValue(TEXT("Falloff"), 3.f);
	}
}

void LGArenaDress::Extras(AActor* Owner, UStaticMeshComponent* C, const TSharedPtr<FJsonObject>& P)
{
	if (!P.IsValid() || !C) return;
	bool bEnv = false;
	if (P->TryGetBoolField(TEXT("env"), bEnv) && bEnv) EnvSlots(C);
	// "stays": true: a scene speaks of it (the shrine stone, the father's hood): never put away for its lens (LGCameraGuard.cpp)
	if (bool bStays = false; P->TryGetBoolField(TEXT("stays"), bStays) && bStays) C->ComponentTags.AddUnique(TEXT("LGStays"));
	// "always": true: never taken for hidden behind something (its bounds six times as wide): a rock close by the lens was judged by
	// the shot before and missing from a cut's first pictures, a black hole
	if (bool bAlways = false; P->TryGetBoolField(TEXT("always"), bAlways) && bAlways) C->SetBoundsScale(6.f);
	double Fire = 0.0;
	P->TryGetNumberField(TEXT("fire"), Fire);
	const TArray<TSharedPtr<FJsonValue>>* Light = nullptr;
	float Cd = 0.f, Rad = 0.f;
	if (P->TryGetArrayField(TEXT("light"), Light) && Light->Num() >= 2) { Cd = static_cast<float>((*Light)[0]->AsNumber()); Rad = static_cast<float>((*Light)[1]->AsNumber()); }
	// (part 12: a colour of its own after the two, 0 to 1 each: a lantern on the ice, the first of the sun)
	FLinearColor Own = Ember();
	if (Light && Light->Num() >= 5) Own = FLinearColor((*Light)[2]->AsNumber(), (*Light)[3]->AsNumber(), (*Light)[4]->AsNumber());
	if (Fire > 0.0 || Cd > 0.f) FireAndLight(Owner, C, static_cast<float>(Fire), Cd, Rad, Own);
	if (double Size = 0.0; P->TryGetNumberField(TEXT("smoke"), Size)) Smoke(C, static_cast<float>(Size));
	if (bool bLantern = false; P->TryGetBoolField(TEXT("lantern"), bLantern) && bLantern) Lantern(Owner, C);
	// "swap": {"from": a slot's material name, "to": a material path}: every slot wearing "from" wears "to" (the
	// Drumback yard's flat near-black "iron" on its banner poles read untextured beside its stone and sand)
	const TSharedPtr<FJsonObject>* Swap = nullptr;
	FString From, To;
	if (P->TryGetObjectField(TEXT("swap"), Swap) && (*Swap)->TryGetStringField(TEXT("from"), From) && (*Swap)->TryGetStringField(TEXT("to"), To))
		if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, *To, nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			int32 Swapped = 0;
			for (int32 I = 0; I < C->GetNumMaterials(); ++I)
				if (const UMaterialInterface* Was = C->GetMaterial(I); Was && Was->GetName() == From) { C->SetMaterial(I, M); ++Swapped; }
			UE_LOG(LogTemp, Log, TEXT("ArenaDress: %s wears %s on %d slots that wore %s"), *GetNameSafe(C->GetStaticMesh()), *M->GetName(), Swapped, *From);
		}
	// "wear": {a slot's material name: {"to": a material path, "tint": [r, g, b], "snow": 0..1}}: the same for a slot
	// that needs a cloth of its own colour (the Drumback yard's banners were a flat red)
	const TSharedPtr<FJsonObject>* Wear = nullptr;
	if (P->TryGetObjectField(TEXT("wear"), Wear))
		for (const auto& W : (*Wear)->Values)
		{
			const TSharedPtr<FJsonObject>* What = nullptr;
			FString Path;
			if (!W.Value->TryGetObject(What) || !(*What)->TryGetStringField(TEXT("to"), Path)) continue;
			UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (!M) continue;
			for (int32 I = 0; I < C->GetNumMaterials(); ++I)
			{
				if (const UMaterialInterface* Was = C->GetMaterial(I); !Was || Was->GetName() != FString(*W.Key)) continue;
				UMaterialInstanceDynamic* D = C->CreateDynamicMaterialInstance(I, M);
				if (!D) continue;
				const TArray<TSharedPtr<FJsonValue>>* T = nullptr;
				double Snow = 0.0;
				if ((*What)->TryGetArrayField(TEXT("tint"), T) && T->Num() == 3) D->SetVectorParameterValue(TEXT("Tint"), FLinearColor((*T)[0]->AsNumber(), (*T)[1]->AsNumber(), (*T)[2]->AsNumber()));
				if ((*What)->TryGetNumberField(TEXT("snow"), Snow)) { D->SetScalarParameterValue(TEXT("SnowAmount"), static_cast<float>(Snow)); D->SetScalarParameterValue(TEXT("Frost"), 0.f); }
			}
		}
	// "dry": true: no snow settles on it and no rime climbs it (M_SnowTop's SnowAmount and Frost at nothing): the village's
	// firewood and barrels standing in a yard of sand under the sun
	bool bDry = false;
	if (P->TryGetBoolField(TEXT("dry"), bDry) && bDry)
	{
		const TArray<FName> Slots = C->GetMaterialSlotNames();
		for (int32 I = 0; I < C->GetNumMaterials(); ++I)
		{
			// (a modelled cap of snow, a slot of its own, is one more log or stave: it wears the wood under it)
			if (I > 0 && Slots.IsValidIndex(I) && Slots[I] == TEXT("Snow")) { C->SetMaterial(I, C->GetMaterial(0)); continue; }
			float Snow = 0.f;
			UMaterialInterface* M = C->GetMaterial(I);
			if (!M || !M->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("SnowAmount")), Snow)) continue;
			if (UMaterialInstanceDynamic* D = C->CreateDynamicMaterialInstance(I, M))
			{
				D->SetScalarParameterValue(TEXT("SnowAmount"), 0.f);
				D->SetScalarParameterValue(TEXT("Frost"), 0.f);
			}
		}
	}
}
