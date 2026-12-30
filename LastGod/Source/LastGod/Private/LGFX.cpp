// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGFX.h"
#include "LGArenaDress.h"
#include "LGFlamesRuntime.h"
#include "LGCore/LGFXCap.h"
#include "LGCore/LGBlood.h"
#include "HAL/IConsoleManager.h"
#include "Components/DecalComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TimerManager.h"
#include "LGCameraGuard.h"
#include "LastGod.h"

#include "Dom/JsonObject.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "NiagaraSystem.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/UnrealType.h"
#include "UObject/UObjectIterator.h"

namespace
{
	// perf: the swapped-in fire samples "the mesh it is attached to" from the CPU. The village's fire rings keep no CPU
	// copy of their triangles, so the look-up failed and Niagara set the source up again and rebound the scripts on
	// every frame of every fire (18,529 times in one drake run on the iPhone). Told once to take only its default mesh
	// (the asset's own disc, SM_Disk, which keeps its CPU copy) it finds that at the first look and is left alone.
	// 1.0.50: the disc stays with it. 1.0.49 took it away too, and a fire with nothing to be born on shows no flames:
	// the three pits of the first village stood there with their light and a thread of smoke only. Reflection, because
	// Niagara keeps the class's header to itself.
	TAutoConsoleVariable<int32> CVarFireNoMesh(TEXT("lg.FXFireNoMesh"), 1, TEXT("1: the swapped-in fire is born on its own disc and does not look for the mesh it hangs on (that one never had its triangles)."));

	int32 SampleOwnDisc(const UNiagaraSystem* System, FString& OutOn)
	{
		if (!CVarFireNoMesh.GetValueOnGameThread()) return 0;
		UClass* Source = FindObject<UClass>(nullptr, TEXT("/Script/Niagara.NiagaraDataInterfaceStaticMesh"));
		const FEnumProperty* Mode = Source ? FindFProperty<FEnumProperty>(Source, TEXT("SourceMode")) : nullptr;
		const FObjectPropertyBase* Default = Source ? FindFProperty<FObjectPropertyBase>(Source, TEXT("DefaultMesh")) : nullptr;
		const int64 Only = Mode ? Mode->GetEnum()->GetValueByNameString(TEXT("DefaultMeshOnly")) : INDEX_NONE;
		if (!Default || Only == INDEX_NONE) return -1;
		int32 N = 0;
		for (FThreadSafeObjectIterator It(Source); It; ++It)
		{
			if (!It->IsIn(System)) continue;
			Mode->GetUnderlyingProperty()->SetIntPropertyValue(Mode->ContainerPtrToValuePtr<void>(*It), Only);
			OutOn = GetNameSafe(Default->GetObjectPropertyValue_InContainer(*It));
			++N;
		}
		return N;
	}
}

void ULGFXSubsystem::Load()
{
	bLoaded = true;
	Events.Reset();
	FString Text;
	const FString File = FPaths::ProjectContentDir() / TEXT("Data/FX.json");
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) return;
	int32 Count = 0;
	for (const TPair<FString, TSharedPtr<FJsonValue>> Ev : Root->Values)
	{
		if (Ev.Key.StartsWith(TEXT("_")) || Ev.Key == TEXT("replace") || Ev.Value->Type != EJson::Array) continue;
		FLGFXEvent& Out = Events.Add(FName(*Ev.Key));
		for (const TSharedPtr<FJsonValue>& V : Ev.Value->AsArray())
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			if (!O.IsValid()) continue;
			FLGFXLayer L;
			L.System = LoadObject<UNiagaraSystem>(nullptr, *O->GetStringField(TEXT("system")), nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (!L.System) { UE_LOG(LogLastGod, Warning, TEXT("FX: %s: no system %s"), *Ev.Key, *O->GetStringField(TEXT("system"))); continue; }
			O->TryGetNumberField(TEXT("scale"), L.Scale);
			O->TryGetNumberField(TEXT("weightScale"), L.WeightScale);
			O->TryGetNumberField(TEXT("minWeight"), L.MinWeight);
			O->TryGetNumberField(TEXT("up"), L.Up);
			// cm along the blow (negative: back toward the attacker, where the contact is)
			O->TryGetNumberField(TEXT("along"), L.Along);
			O->TryGetBoolField(TEXT("ground"), L.bGround);
			O->TryGetBoolField(TEXT("faceBlow"), L.bFaceBlow);
			if (const TSharedPtr<FJsonObject>* C; O->TryGetObjectField(TEXT("colors"), C))
				for (const auto& It : (*C)->Values)
				{
					const TArray<TSharedPtr<FJsonValue>>& A = It.Value->AsArray();
					if (A.Num() >= 3) L.Colors.Add(FName(*It.Key), FLinearColor(A[0]->AsNumber(), A[1]->AsNumber(), A[2]->AsNumber(), A.Num() > 3 ? A[3]->AsNumber() : 1.0));
				}
			if (const TSharedPtr<FJsonObject>* F; O->TryGetObjectField(TEXT("floats"), F))
				for (const auto& It : (*F)->Values) L.Floats.Add(FName(*It.Key), It.Value->AsNumber());
			Out.Layers.Add(L);
			++Count;
		}
	}
	int32 Swapped = 0;
	if (const TSharedPtr<FJsonObject>* Rep; Root->TryGetObjectField(TEXT("replace"), Rep))
		for (const auto& It : (*Rep)->Values)
		{
			UNiagaraSystem* To = LoadObject<UNiagaraSystem>(nullptr, *It.Value->AsString(), nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (!To) continue;
			if (GetWorld()->IsGameWorld())
			{
				FString On;
				const int32 Sources = SampleOwnDisc(To, On);
				UE_LOG(LogLastGod, Log, TEXT("FX: %s: %d mesh sources on its own mesh (%s)"), *To->GetName(), Sources, *On);
			}
			for (TActorIterator<AActor> A(GetWorld()); A; ++A)
			{
				TArray<UNiagaraComponent*> Comps;
				A->GetComponents(Comps);
				for (UNiagaraComponent* N : Comps)
					// (not an arena's smoke. A Continue at Saska's hut puts the arena up before this runs, and each stage of the
					// column, up to 13 m over the fire, was lit as a fire of its own)
					if (N->GetAsset() && !N->ComponentHasTag(LGArenaDress::SmokeTag()) && N->GetAsset()->GetName() == FString(*It.Key))
					{
						++Swapped;
						// (lg.Fire): ours burns there, on wood and stones, and the old one stays dark
						if (It.Key == TEXT("NS_Fire") && LGFlames::Relight(N)) continue;
						N->SetAsset(To);
						N->Activate(true);
					}
			}
		}
	UE_LOG(LogLastGod, Log, TEXT("FX: %d layers in %d events, %d level systems swapped"), Count, Events.Num(), Swapped);
}

UNiagaraSystem* ULGFXSubsystem::Ground(UNiagaraSystem* System) const
{
	return GroundDust && System && System->GetFName() == TEXT("NS_SnowKick") ? GroundDust.Get() : System;
}

UNiagaraSystem* ULGFXSubsystem::GroundOf(const UObject* Ctx, UNiagaraSystem* System)
{
	const UWorld* W = Ctx ? Ctx->GetWorld() : nullptr;
	const ULGFXSubsystem* FX = W ? W->GetSubsystem<ULGFXSubsystem>() : nullptr;
	return FX ? FX->Ground(System) : System;
}

void ULGFXSubsystem::SystemsOf(FName Event, TArray<UNiagaraSystem*>& Out)
{
	if (!bLoaded) Load();
	if (const FLGFXEvent* E = Events.Find(Event))
		for (const FLGFXLayer& L : E->Layers)
			if (L.System) Out.AddUnique(Ground(L.System));
}

void ULGFXSubsystem::Spawn(FName Event, const FVector& At, const FRotator& Rot, float Weight, float Scale, float Faster)
{
	if (!bLoaded) Load();
	const FLGFXEvent* E = Events.Find(Event);
	if (!E) return;
	// (the Mardun fight went all smoke): one cold mist at a time, small, short-lived; his hits' and slams'
	// steam and mist at most one cloud every LGCore::FXCap::CloudGap seconds and small
	namespace FC = LGCore::FXCap;
	const bool bMist = Event == TEXT("mardunMist");
	const bool bMardunBlow = Event == TEXT("mardunHit") || Event == TEXT("mardunSlam");
	const double Now = GetWorld()->GetTimeSeconds();
	if (bMist)
	{
		LiveMist.RemoveAll([](const TWeakObjectPtr<UNiagaraComponent>& W) { return !W.IsValid() || !W->IsActive(); });
		for (int32 Retire = FC::RetireBeforeSpawn(LiveMist.Num()); Retire > 0 && LiveMist.Num(); --Retire)
		{
			if (UNiagaraComponent* Old = LiveMist[0].Get()) Old->Deactivate();
			LiveMist.RemoveAt(0);
		}
		Scale = FC::MistScale(Scale);
	}
	bool bCloudMade = false;
	const double* Last = bMardunBlow ? LastCloud.Find(Event) : nullptr;
	const bool bCloudOk = !bMardunBlow || FC::CloudAllowed(Now, Last ? *Last : -1.0);
	for (const FLGFXLayer& L : E->Layers)
	{
		if (!L.System || Weight < L.MinWeight) continue;
		const bool bCloudLayer = bMardunBlow && (L.System->GetName().Contains(TEXT("Steam")) || L.System->GetName().Contains(TEXT("Mist")));
		if (bCloudLayer && !bCloudOk) continue;
		// (no flipbook fireball core on a blow: sparks, snow and grit carry it)
		if (Event == TEXT("hit") && LGUE3::R6On() && L.System->GetName().Contains(TEXT("HitCore"))) continue;
		// (and on a blow, only the ground's kick: the spark burst's soft glow sprites, the concrete impact's flash
		// and the smoke read as a fireball round the brand; the brand's own 20 sparks (ULGTetherComponent::BrandHit) carry
		// the contact)
		if (Event == TEXT("hit") && LGUE3::R7On() && !L.bGround) continue;
		// (blade spec v2 11: a blow kicks only snow and grit: no smoke, no haze, no impact flash)
		if (Event == TEXT("hit") && LGUE3::R8On() && !L.System->GetName().Contains(TEXT("SnowKick"))) continue;
		FVector Where = At + FVector(0, 0, L.Up) + Rot.Vector() * L.Along;
		if (L.bGround)
		{
			FHitResult Hit;
			if (GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 150.f), At - FVector(0, 0, 400.f), ECC_Visibility)) Where = Hit.ImpactPoint + FVector(0, 0, L.Up);
		}
		float S = Scale * (L.Scale + L.WeightScale * Weight);
		// a burst that would stand between the lens and Arin (the Thornwarden's slams: an explosion covered him at
		// 140 s, smoke at 103.5 s, fire glare under the boss at 142 s) is made smaller and moved off the line from the lens
		// to his chest, so he stays readable; sparks, snow and grit pass (they are see-through)
		if (LGUE3::R8On() && Event != TEXT("hit"))
		{
			const FString Nm = L.System->GetName();
			const bool bOpaque = Nm.Contains(TEXT("Explosion")) || Nm.Contains(TEXT("Smoke")) || Nm.Contains(TEXT("Fire")) || Nm.Contains(TEXT("Flame")) || Nm.Contains(TEXT("Steam")) || Nm.Contains(TEXT("EmberImpact")) || Nm.Contains(TEXT("IceBurst")) || Nm.Contains(TEXT("Impact")) || Nm.Contains(TEXT("Mist"));
			const APawn* P = UGameplayStatics::GetPlayerPawn(this, 0);
			const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
			if (bOpaque && P && PC && PC->PlayerCameraManager && FVector::Dist(P->GetActorLocation(), Where) < 700.f)
			{
				S *= 0.6f;
				const FVector Lens = PC->PlayerCameraManager->GetCameraLocation();
				const FVector Chest = P->GetActorLocation() + FVector(0.f, 0.f, 30.f);
				const float R = 70.f * S; // (the bursts' own size at scale 1 is about 0.7 m across their dense part)
				const FVector Q = FMath::ClosestPointOnSegment(Where, Lens, Chest);
				FVector Off = (Where - Q) * FVector(1.f, 1.f, 0.f);
				if (Off.SizeSquared() < 1.f) Off = FVector::CrossProduct(Chest - Lens, FVector::UpVector);
				const float D = static_cast<float>(FVector::Dist(Where, Q));
				if (D < R) Where += Off.GetSafeNormal() * (R - D + 20.f);
			}
		}
		// a giant's hit and slam bursts within 7 m of Arin are pushed to the far side of the contact, away from him
		// by their own size and 60 cm (the contact is beyond his chest from the lens, so round 8's nudge off the lens line
		// moved nothing and the cloud spread back over him), the hit burst at most 1.2
		if (LGUE3::R11On() && (Event == TEXT("thornHit") || Event == TEXT("thornSlam") || Event == TEXT("mardunHit") || Event == TEXT("mardunSlam")))
		{
			const FString Nm = L.System->GetName();
			const bool bCloud = Nm.Contains(TEXT("EmberImpact")) || Nm.Contains(TEXT("Impact")) || Nm.Contains(TEXT("Smoke")) || Nm.Contains(TEXT("Steam")) || Nm.Contains(TEXT("Mist")) || Nm.Contains(TEXT("Burst")) || Nm.Contains(TEXT("Kick"));
			if (Event.ToString().EndsWith(TEXT("Hit"))) S = FMath::Min(S, 1.2f);
			if (const APawn* P = UGameplayStatics::GetPlayerPawn(this, 0); P && bCloud && !Nm.Contains(TEXT("Spark")))
			{
				const FVector Chest = P->GetActorLocation() + FVector(0.f, 0.f, 30.f);
				if (FVector::Dist(Chest, Where) < 700.f)
				{
					FVector Away = (Where - Chest) * FVector(1.f, 1.f, 0.f);
					if (Away.SizeSquared() < 900.f) Away = Rot.Vector() * FVector(1.f, 1.f, 0.f);
					Away = Away.GetSafeNormal();
					const float R = 70.f * S;
					const float D = static_cast<float>(FVector::Dist2D(Where, Chest));
					if (!Away.IsNearlyZero() && D < R + 60.f) Where += Away * (R + 60.f - D);
				}
			}
		}
		if (bCloudLayer) S = FMath::Min(S, FC::HitCloudScaleMax);
		if (bMist) S = FMath::Min(S, FC::MistScaleMax);
		UNiagaraComponent* N = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Ground(L.System), Where, L.bFaceBlow ? Rot : FRotator::ZeroRotator, FVector(S), true, true, ENCPoolMethod::AutoRelease);
		if (!N) continue;
		N->SetCustomTimeDilation(Faster); // (always: one from the pool still has its last one's)
		if (bCloudLayer) bCloudMade = true;
		if (bMist)
		{
			LiveMist.Add(N);
			FTimerHandle H;
			const TWeakObjectPtr<UNiagaraComponent> W(N);
			GetWorld()->GetTimerManager().SetTimer(H, FTimerDelegate::CreateLambda([W]() { if (UNiagaraComponent* C = W.Get()) C->Deactivate(); }), FC::MistLife, false);
		}
		for (const auto& C : L.Colors) N->SetVariableLinearColor(C.Key, C.Value);
		for (const auto& F : L.Floats) N->SetVariableFloat(F.Key, F.Value);
	}
	if (bCloudMade) LastCloud.Add(Event, Now);
}

TArray<UNiagaraComponent*> ULGFXSubsystem::SpawnAttached(FName Event, USceneComponent* Parent, FName Socket, float Scale)
{
	TArray<UNiagaraComponent*> Out;
	if (!bLoaded) Load();
	const FLGFXEvent* E = Events.Find(Event);
	if (!E || !Parent) return Out;
	for (const FLGFXLayer& L : E->Layers)
	{
		if (!L.System) continue;
		UNiagaraComponent* N = UNiagaraFunctionLibrary::SpawnSystemAttached(L.System, Parent, Socket, FVector(0, 0, L.Up), FRotator::ZeroRotator, FVector(Scale * L.Scale), EAttachLocation::KeepRelativeOffset, true, ENCPoolMethod::None);
		if (!N) continue;
		for (const auto& C : L.Colors) N->SetVariableLinearColor(C.Key, C.Value);
		for (const auto& F : L.Floats) N->SetVariableFloat(F.Key, F.Value);
		Out.Add(N);
	}
	return Out;
}

// blood and hit spurts by kind, small and within a budget (LGCore/LGBlood.h)
static TAutoConsoleVariable<int32> CVarHitBlood(TEXT("lg.HitBlood"), 1, TEXT("1.0.42 bisect: 0 = no hit spurts and no marks (1.0.41 blood off)"));
static TAutoConsoleVariable<int32> CVarPrewarmHits(TEXT("lg.Prewarm"), 1, TEXT("1.0.42 bisect: 0 = the loading gate does not warm the hit spurts and the mark (WarmHitEffects)"));

bool ULGFXSubsystem::SpawnHit(const FString& Kind, const AActor* Body, const FVector& At, const FVector& BlowDir, float Weight, float BodyScale)
{
	if (CVarHitBlood.GetValueOnGameThread() == 0) return false;
	namespace B = LGCore::Blood;
	const B::EBlood Type = B::BloodOf(TCHAR_TO_UTF8(*Kind));
	const char* Ev = B::EventOf(Type);
	if (!Ev || !GetWorld()) return false;
	const double Now = GetWorld()->GetTimeSeconds();
	BloodTimes.RemoveAll([Now](double T) { return Now - T > B::SpurtLife; });
	if (LastSpurt.Num() > 64) for (auto It = LastSpurt.CreateIterator(); It; ++It) if (!It.Key().IsValid()) It.RemoveCurrent();
	if (LastMark.Num() > 64) for (auto It = LastMark.CreateIterator(); It; ++It) if (!It.Key().IsValid()) It.RemoveCurrent();
	const TWeakObjectPtr<const AActor> Key(Body);
	const double* Last = LastSpurt.Find(Key);
	if (!B::SpurtAllowed(BloodTimes.Num(), Now, Last ? *Last : -1.0)) return false;
	// out of the wound along the blow, a little upward (the spurt systems burst along +X; gravity brings the drops down)
	FVector Dir = BlowDir.GetSafeNormal2D();
	if (Dir.IsNearlyZero()) Dir = FVector::ForwardVector;
	const FRotator Rot = (Dir + FVector(0.f, 0.f, 0.45f)).GetSafeNormal().Rotation();
	const float W = FMath::Clamp(Weight, 0.f, 1.f);
	const float Size1 = FMath::Clamp(BodyScale, 1.f, 2.5f);
	Spawn(FName(UTF8_TO_TCHAR(Ev)), At, Rot, W, B::SpurtScale(W) * Size1);
#if !UE_BUILD_SHIPPING
	UE_LOG(LogLastGod, Log, TEXT("HitFX: %s %s w=%.2f live=%d"), *Kind, UTF8_TO_TCHAR(Ev), W, BloodTimes.Num() + 1);
#endif
	BloodTimes.Add(Now);
	LastSpurt.Add(Key, Now);
	// the mark: a palm-sized splash on the ground just past the body, fading over MarkLife
	const double* LastM = LastMark.Find(Key);
	if (!B::MarkAllowed(Type, Now, LastM ? *LastM : -1.0)) return true;
	if (!MarkMaterial) MarkMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/VFX/Materials/MD_BloodMark.MD_BloodMark"));
	if (!MarkMaterial) return true;
	TObjectPtr<UMaterialInstanceDynamic>& Mid = MarkTints.FindOrAdd(static_cast<int32>(Type));
	if (!Mid)
	{
		Mid = UMaterialInstanceDynamic::Create(MarkMaterial, this);
		const B::Tint T = B::MarkTint(Type);
		Mid->SetVectorParameterValue(TEXT("Color"), FLinearColor(T.R, T.G, T.B, 1.f));
	}
	FHitResult Ground;
	const FVector Foot = At + Dir * 45.f;
	if (!GetWorld()->LineTraceSingleByChannel(Ground, Foot + FVector(0, 0, 60.f), Foot - FVector(0, 0, 400.f), ECC_Visibility)) return true;
	LiveMarks.RemoveAll([](const TWeakObjectPtr<UDecalComponent>& M) { return !M.IsValid(); });
	while (LiveMarks.Num() >= B::MaxMarks)
	{
		if (UDecalComponent* Old = LiveMarks[0].Get()) Old->DestroyComponent();
		LiveMarks.RemoveAt(0);
	}
	const float Size = B::MarkSize(W) * FMath::Min(Size1, 1.6f);
	if (UDecalComponent* D = UGameplayStatics::SpawnDecalAtLocation(this, Mid, FVector(40.f, Size, Size), Ground.ImpactPoint, FRotator(-90.f, FMath::FRandRange(0.f, 360.f), 0.f), B::MarkLife + 0.5f))
	{
		D->SetFadeOut(0.8f, B::MarkLife - 0.8f, false);
		LiveMarks.Add(D);
	}
	LastMark.Add(Key, Now);
	return true;
}

void ULGFXSubsystem::WarmHitEffects(const FVector& Under, const FVector& Ground)
{
	if (CVarPrewarmHits.GetValueOnGameThread() == 0) return;
	if (!bLoaded) Load();
	namespace B = LGCore::Blood;
	for (B::EBlood T : { B::EBlood::Red, B::EBlood::Dark, B::EBlood::Ichor, B::EBlood::StoneDust, B::EBlood::IceShards })
		if (const FLGFXEvent* E = Events.Find(FName(UTF8_TO_TCHAR(B::EventOf(T)))))
			for (const FLGFXLayer& L : E->Layers)
				if (L.System) UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, L.System, Under, FRotator::ZeroRotator, FVector(1.f), true, true, ENCPoolMethod::AutoRelease);
	// the Drumback's sand yard's six (NS_SandKick, SandPuff, SandPlume, SandBurst, GritHit, BloodHit: its footfalls,
	// the gore, the blows, the gate) are compiled here too, not on its first footfall mid-charge
	for (const char* Ev : LGCore::FXCap::WarmedYardEvents)
		if (const FLGFXEvent* E = Events.Find(FName(UTF8_TO_TCHAR(Ev))))
			for (const FLGFXLayer& L : E->Layers)
				if (L.System) UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, L.System, Under, FRotator::ZeroRotator, FVector(1.f), true, true, ENCPoolMethod::AutoRelease);
	if (!MarkMaterial) MarkMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/VFX/Materials/MD_BloodMark.MD_BloodMark"));
	if (MarkMaterial)
		if (UDecalComponent* D = UGameplayStatics::SpawnDecalAtLocation(this, MarkMaterial, FVector(40.f, 20.f, 20.f), Ground, FRotator(-90.f, 0.f, 0.f), 0.3f))
			D->SetFadeOut(0.f, 0.3f, false);
}
