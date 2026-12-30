// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGGameplay.h"
#include "LGFlamesRuntime.h"
#include "LGAttackTokenSubsystem.h"
#include "LGMusic.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "LastGod.h"
#include "LGAnim.h"
#include "LGAudio.h"
#include "LGCharacter.h"
#include "LGComboComponent.h"
#include "LGEnemy.h"
#include "LGGameMode.h"
#include "LGHealthComponent.h"
#include "LGCore/LGDifficulty.h"
#include "LGCore/LGItems.h"
#include "LGCore/LGPhone.h"
#include "LGSave.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

const FLinearColor ULGProgressSubsystem::Amber(1.f, 0.62f, 0.22f, 1.f);
const FLinearColor ULGProgressSubsystem::Ember(1.f, 0.2f, 0.07f, 1.f);
const FLinearColor ULGProgressSubsystem::FrostBlue(0.62f, 0.84f, 1.f, 1.f);

namespace
{
	ULGProgressSubsystem* Progress(const UObject* Ctx)
	{
		const UWorld* W = Ctx ? Ctx->GetWorld() : nullptr;
		return W ? W->GetSubsystem<ULGProgressSubsystem>() : nullptr;
	}

	ALGCharacter* ArinOf(const UObject* Ctx)
	{
		return Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(Ctx, 0));
	}

	template <class T>
	T* LoadQuiet(const TCHAR* Path)
	{
		return LoadObject<T>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	UStaticMesh* GameplayMesh(const TCHAR* Name, const TCHAR* Fallback)
	{
		if (UStaticMesh* M = LoadQuiet<UStaticMesh>(*FString::Printf(TEXT("/Game/Gameplay/%s.%s"), Name, Name))) return M;
		return LoadQuiet<UStaticMesh>(Fallback);
	}

	// v0.2's slot convention: a slot named Stone / Planks / Iron / ... takes MI_Env<Slot>; an Ember slot gets a glowing
	// instance of M_Ember the caller can drive (its "Ember" colour)
	UMaterialInstanceDynamic* ApplySlots(UStaticMeshComponent* C, const FLinearColor& EmberColor)
	{
		UMaterialInstanceDynamic* EmberMid = nullptr;
		const UStaticMesh* SM = C ? C->GetStaticMesh() : nullptr;
		if (!SM) return nullptr;
		static const TCHAR* Keys[] = { TEXT("Stone"), TEXT("Timber"), TEXT("Planks"), TEXT("Roof"), TEXT("Snow"), TEXT("Iron"), TEXT("Cloth"), TEXT("Leather"), TEXT("Ash"), TEXT("Clay") };
		const TArray<FStaticMaterial>& Mats = SM->GetStaticMaterials();
		for (int32 I = 0; I < Mats.Num(); ++I)
		{
			const FString Slot = Mats[I].MaterialSlotName.ToString();
			if (Slot.Contains(TEXT("Ember")))
			{
				if (UMaterialInterface* Base = LoadQuiet<UMaterialInterface>(TEXT("/Game/Materials/M_Ember.M_Ember")))
				{
					EmberMid = UMaterialInstanceDynamic::Create(Base, C);
					EmberMid->SetVectorParameterValue(TEXT("Ember"), EmberColor);
					C->SetMaterial(I, EmberMid);
				}
				continue;
			}
			for (const TCHAR* K : Keys)
				if (Slot.Contains(K))
				{
					if (UMaterialInterface* MI = LoadQuiet<UMaterialInterface>(*FString::Printf(TEXT("/Game/Materials/MI_Env%s.MI_Env%s"), K, K))) C->SetMaterial(I, MI);
					break;
				}
		}
		return EmberMid;
	}

	// the ground (static world) under a point, cm
	float GroundUnder(const UWorld* W, const FVector& P, float Fallback)
	{
		FHitResult Hit;
		if (W && W->LineTraceSingleByObjectType(Hit, P + FVector(0, 0, 300.f), P - FVector(0, 0, 1500.f), FCollisionObjectQueryParams(ECC_WorldStatic))) return Hit.ImpactPoint.Z;
		return Fallback;
	}

	// where an item of the data stands, cm (LGCore/LGItems.h). 1.0.48 set it by GroundUnder from
	// 20 m over sea level, whose own window made that 23 m down to 5 m, and at sea level when that met nothing: every item on
	// lower or higher ground stood at 0, in the air or in the ground. Now from 2 m over its own height ("y", metres) down to
	// 30 m under it, so a beam, a roof or an overhang over it is never its floor; with no height of its own, or when that
	// meets nothing, from 120 m down to 150 m under sea level. The same query as before (simple collision, object type
	// WorldStatic: terrain, rock, cliff, wall, hut, snow mound, beam; the items themselves are WorldDynamic). A trace that
	// starts inside a solid, or meets nothing, is logged; bOnFloor says whether it was set on a floor met
	float ItemFloor(const UWorld* W, double JsX, double JsZ, double OwnY, const TCHAR* What, bool& bOnFloor)
	{
		namespace I = LGCore::Items;
		const bool bOwn = OwnY > TNumericLimits<double>::Lowest();
		const float Own = bOwn ? static_cast<float>(OwnY) : 0.f;
		const FVector At = LG::FromJs(JsX, 0.0, JsZ);
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LGItemFloor), false);
		auto Trace = [&](const I::FWindow& Win, FHitResult& Hit)
		{
			return W && W->LineTraceSingleByObjectType(Hit, FVector(At.X, At.Y, Win.FromM * 100.f), FVector(At.X, At.Y, Win.ToM * 100.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q);
		};
		bOnFloor = false;
		FHitResult Hit;
		const I::FWindow Near = I::Window(bOwn, Own);
		const I::ESeat How = I::Judge(Trace(Near, Hit), Hit.bStartPenetrating);
		if (How == I::ESeat::Floor)
		{
			bOnFloor = true;
			// (one line an item, Tools/item_seat.py --log reads them against the data)
			if (bOwn)
			{
				UE_LOG(LogLastGod, Log, TEXT("Gameplay: %s at JS (%.2f, %.2f) on the floor at %.2f m (its own %.2f m, %s)"), What, JsX, JsZ, Hit.ImpactPoint.Z / 100.0, Own, *GetNameSafe(Hit.GetActor()));
			}
			else UE_LOG(LogLastGod, Log, TEXT("Gameplay: %s at JS (%.2f, %.2f) has no height of its own: on the first floor from %.0f m, %.2f m (%s)"), What, JsX, JsZ, Near.FromM, Hit.ImpactPoint.Z / 100.0, *GetNameSafe(Hit.GetActor()));
			return I::SeatCm(How, static_cast<float>(Hit.ImpactPoint.Z), bOwn, Own);
		}
		if (How == I::ESeat::Inside)
		{
			// (props, b23): a hut's or rock's collision box reaches out over the ground beside it, so the
			// trace starts in it though the item stands clear of the drawn mesh. Look past each solid it starts in (4 at most);
			// a floor within PastSolidOkM of the item's own height is its floor, anything else leaves it at its own height
			FHitResult Past = Hit;
			for (int32 K = 0; K < 4 && Past.bStartPenetrating && Past.GetComponent(); ++K)
			{
				UE_LOG(LogLastGod, Log, TEXT("Gameplay: %s at JS (%.2f, %.2f): its trace starts in %s, looked past it"), What, JsX, JsZ, *GetNameSafe(Past.GetActor()));
				Q.AddIgnoredComponent(Past.GetComponent());
				Past = FHitResult();
				if (!Trace(Near, Past)) break;
			}
			const bool bPastFloor = Past.bBlockingHit && !Past.bStartPenetrating;
			if (I::PastSolid(bPastFloor, static_cast<float>(Past.ImpactPoint.Z / 100.0), bOwn, Own))
			{
				bOnFloor = true;
				UE_LOG(LogLastGod, Log, TEXT("Gameplay: %s at JS (%.2f, %.2f) on the floor at %.2f m (its own %.2f m, %s)"), What, JsX, JsZ, Past.ImpactPoint.Z / 100.0, Own, *GetNameSafe(Past.GetActor()));
				return I::SeatCm(I::ESeat::Floor, static_cast<float>(Past.ImpactPoint.Z), bOwn, Own);
			}
			UE_LOG(LogLastGod, Warning, TEXT("Gameplay: %s at JS (%.2f, %.2f): its floor trace starts inside %s at %.2f m; set at %.2f m"), What, JsX, JsZ, *GetNameSafe(Hit.GetActor()), Near.FromM, I::SeatCm(How, 0.f, bOwn, Own) / 100.f);
			return I::SeatCm(How, 0.f, bOwn, Own);
		}
		// (nothing near its own height: no collision there yet, or its height is off; once more from the top)
		const I::FWindow All = I::Window(false, 0.f);
		FHitResult Wide;
		if (bOwn && I::Judge(Trace(All, Wide), Wide.bStartPenetrating) == I::ESeat::Floor)
		{
			bOnFloor = true;
			UE_LOG(LogLastGod, Warning, TEXT("Gameplay: %s at JS (%.2f, %.2f): no floor from %.2f m down to %.2f m; on the first from %.0f m, %.2f m (%s)"), What, JsX, JsZ, Near.FromM, Near.ToM, All.FromM, Wide.ImpactPoint.Z / 100.0, *GetNameSafe(Wide.GetActor()));
			return I::SeatCm(I::ESeat::Floor, static_cast<float>(Wide.ImpactPoint.Z), bOwn, Own);
		}
		UE_LOG(LogLastGod, Warning, TEXT("Gameplay: %s at JS (%.2f, %.2f): no floor under it from %.0f m down to %.0f m; set at %.2f m"), What, JsX, JsZ, All.FromM, All.ToM, I::SeatCm(I::ESeat::Missed, 0.f, bOwn, Own) / 100.f);
		return I::SeatCm(I::ESeat::Missed, 0.f, bOwn, Own);
	}

	UStaticMeshComponent* MakeMesh(AActor* Owner, FName Name, USceneComponent* Parent)
	{
		UStaticMeshComponent* C = Owner->CreateDefaultSubobject<UStaticMeshComponent>(Name);
		if (Parent) C->SetupAttachment(Parent);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetGenerateOverlapEvents(false);
		C->bAffectDistanceFieldLighting = false;
		return C;
	}

	UPointLightComponent* MakeLight(AActor* Owner, FName Name, USceneComponent* Parent, const FLinearColor& Color, float Radius)
	{
		UPointLightComponent* L = Owner->CreateDefaultSubobject<UPointLightComponent>(Name);
		L->SetupAttachment(Parent);
		L->SetIntensityUnits(ELightUnits::Candelas);
		L->SetIntensity(0.f);
		L->SetLightColor(Color);
		L->SetAttenuationRadius(Radius);
		L->SetCastShadows(false);
		L->SetSourceRadius(12.f);
		return L;
	}
}

// ================================================================ progress
const TArray<FLGUpgrade>& ULGProgressSubsystem::Upgrades()
{
	static const TArray<FLGUpgrade> List = {
		{ TEXT("edge"), TEXT("Tether Edge"), TEXT("Every Tether blow bites 15% deeper"), { 30, 60, 100 }, NAME_None, {} },
		{ TEXT("reach"), TEXT("Long Chain"), TEXT("The chains fly 12% farther"), { 40, 80 }, NAME_None, {} },
		{ TEXT("cyclone"), TEXT("Ember Cyclone"), TEXT("Hold L: whirl both burning chains around you"), { 25 }, NAME_None, { TEXT("CY") } },
		{ TEXT("pull"), TEXT("Tether Pull"), TEXT("E: hook a foe and haul it in (in the air: Skyhook)"), { 40 }, TEXT("cyclone"), { TEXT("TP"), TEXT("SH") } },
		{ TEXT("starfall"), TEXT("Starfall"), TEXT("Air H: plunge with both brands and burst on landing"), { 60 }, TEXT("pull"), { TEXT("SF") } },
	};
	return List;
}

int32 ULGProgressSubsystem::CostOf(int32 Index) const
{
	if (!Upgrades().IsValidIndex(Index)) return 0;
	const FLGUpgrade& U = Upgrades()[Index];
	const int32 L = LevelOf(U.Id);
	return U.Costs.IsValidIndex(L) ? U.Costs[L] : 0;
}

FString ULGProgressSubsystem::WhyNot(int32 Index) const
{
	if (!Upgrades().IsValidIndex(Index)) return TEXT("-");
	const FLGUpgrade& U = Upgrades()[Index];
	if (LevelOf(U.Id) >= U.Costs.Num()) return TEXT("owned");
	if (U.Requires != NAME_None && LevelOf(U.Requires) == 0)
	{
		const FLGUpgrade* R = Upgrades().FindByPredicate([&](const FLGUpgrade& X) { return X.Id == U.Requires; });
		return FString::Printf(TEXT("needs %s"), R ? *R->Name : *U.Requires.ToString());
	}
	if (Sap < CostOf(Index)) return FString::Printf(TEXT("needs %d frost-sap"), CostOf(Index));
	return FString();
}

bool ULGProgressSubsystem::Buy(int32 Index)
{
	if (!WhyNot(Index).IsEmpty()) return false;
	const FLGUpgrade& U = Upgrades()[Index];
	Sap -= CostOf(Index);
	const int32 L = ++Levels.FindOrAdd(U.Id);
	Note(TEXT("upgrade"));
	for (const FString& M : U.Moves) Locked.Remove(M);
	if (U.Moves.Num() > 0)
	{
		Note(TEXT("unlock"));
		PushLocks();
		Toast(FString::Printf(TEXT("%s awakened"), *U.Name), Ember, 3.f);
	}
	else Toast(FString::Printf(TEXT("%s %s"), *U.Name, *FString::ChrN(L, TEXT('I'))), FrostBlue, 3.f);
	Flash[2] = 1.f;
	return true;
}

void ULGProgressSubsystem::LockStartingMoves()
{
	Locked.Reset();
	for (const FLGUpgrade& U : Upgrades())
		if (LevelOf(U.Id) == 0)
			for (const FString& M : U.Moves) Locked.Add(M);
	PushLocks();
}

void ULGProgressSubsystem::UnlockAll()
{
	Locked.Reset();
	PushLocks();
}

void ULGProgressSubsystem::PushLocks() const
{
	if (ALGCharacter* A = ArinOf(this))
		if (ULGComboComponent* C = A->GetCombo()) C->SetLockedMoves(Locked);
}

void ULGProgressSubsystem::AddSap(int32 Amount)
{
	Sap += Amount;
	Flash[2] = 1.f;
}

bool ULGProgressSubsystem::AddFragment(ELGFragment Kind)
{
	const int32 K = static_cast<int32>(Kind);
	if (K <= 0 || K > 2) return false;
	Note(TEXT("fragment"));
	const bool bHealth = Kind == ELGFragment::Health;
	const FString What = bHealth ? TEXT("Heartwood") : TEXT("Ashen");
	if (++Fragments[K] < 3)
	{
		Toast(FString::Printf(TEXT("%s fragment  %d / 3"), *What, Fragments[K]), bHealth ? Amber : Ember, 3.f);
		return false;
	}
	Fragments[K] = 0;
	++Segments[K];
	Note(TEXT("segment"));
	Toast(bHealth ? TEXT("Heartwood bound: health grows") : TEXT("Ash bound: Fury grows"), bHealth ? Amber : Ember, 3.6f);
	if (ALGCharacter* A = ArinOf(this))
	{
		if (bHealth) A->GetHealth()->ResetHealth(MaxHealth());
		else A->GetCombo()->AddFury(25.f);
	}
	Flash[bHealth ? 0 : 1] = 1.f;
	LGAudio::Play(this, ArinOf(this) ? ArinOf(this)->GetActorLocation() : FVector::ZeroVector, { TEXT("segment") }, 0.9f, 0.f);
	return true;
}

void ULGProgressSubsystem::Toast(const FString& Text, const FLinearColor& Color, float Seconds, const FString& Voice)
{
	// (the same notice again renews the one that stands there: "The shield splits" stood twice, one under the other)
	for (FToast& T : Toasts)
		if (T.Text == Text)
		{
			LGCore::ToastRenewed(T.Left, T.Total, Seconds);
			return;
		}
	if (Toasts.Num() >= 3) Toasts.RemoveAt(0);
	Toasts.Add({ Text, Color, Seconds, Seconds, Voice });
}

void ULGProgressSubsystem::TickToasts(float Dt)
{
	for (int32 I = Toasts.Num() - 1; I >= 0; --I)
		if ((Toasts[I].Left -= Dt) <= 0.f) Toasts.RemoveAt(I);
	for (float& F : Flash) F = FMath::Max(0.f, F - Dt * 2.5f);
}

AActor* ULGProgressSubsystem::NearestInteractable(const ALGCharacter* Arin, FString* Prompt) const
{
	if (!Arin) return nullptr;
	const FVector P = Arin->GetActorLocation();
	AActor* Best = nullptr;
	float BestD = 1e9f;
	for (const TWeakObjectPtr<AActor>& W : Interactables)
	{
		AActor* A = W.Get();
		if (!A) continue;
		float Reach = 0.f;
		if (const ALGChest* C = Cast<ALGChest>(A)) Reach = C->IsOpened() ? 0.f : C->GetReachCm();
		else if (const ALGUpgradeStone* S = Cast<ALGUpgradeStone>(A)) Reach = S->GetReachCm();
		const float D = FVector::Dist2D(A->GetActorLocation(), P);
		if (D < Reach && FMath::Abs(A->GetActorLocation().Z - P.Z) < 220.f && D < BestD)
		{
			// (a burned stone is quiet while a foe is near: in Veyr's fight it took PULL's button and only said no)
			if (A->IsA<ALGUpgradeStone>())
				if (const ALGEnemy* Threat = Arin->NearestFoe(900.f); Threat && !Threat->IsDummy()) continue;
			Best = A;
			BestD = D;
		}
	}
	if (Prompt && Best)
	{
		if (const ALGChest* C = Cast<ALGChest>(Best)) *Prompt = C->IsMarked() ? TEXT("E · Open the marked chest") : TEXT("E · Open the cache");
		else *Prompt = TEXT("E · Offer frost-sap at the burned stone");
	}
	return Best;
}

void ULGProgressSubsystem::SpawnOrbs(const FVector& At, int32 Heartwood, int32 Rage, int32 SapOrbs, int32 SapEach)
{
	UWorld* W = GetWorld();
	if (!W) return;
	const auto One = [&](ELGOrbKind Kind, int32 Value)
	{
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const float Yaw = FMath::FRandRange(0.f, 360.f);
		const FVector Out = FRotator(0.f, Yaw, 0.f).Vector() * FMath::FRandRange(120.f, 300.f);
		if (ALGOrb* O = W->SpawnActor<ALGOrb>(At + FVector(0, 0, 50.f), FRotator::ZeroRotator, P))
			O->Init(Kind, Value, Out + FVector(0, 0, FMath::FRandRange(380.f, 560.f)));
	};
	// healing is scarce on Godslayer (Story and Warrior: every orb, as before)
	// 1.0.50 rule 11: after four deaths on one beat, one orb more, once a try
	if (Heartwood > 0) if (ULGAttackTokenSubsystem* Tokens = W->GetSubsystem<ULGAttackTokenSubsystem>(); Tokens && Tokens->TakeExtraOrb()) ++Heartwood;
	Heartwood = LGCore::Difficulty::HeartwoodDrop(ULGSaveSubsystem::Difficulty(this), Heartwood, HeartwoodCarry);
	for (int32 I = 0; I < Heartwood; ++I) One(ELGOrbKind::Heartwood, 15);
	for (int32 I = 0; I < Rage; ++I) One(ELGOrbKind::Rage, 12);
	for (int32 I = 0; I < SapOrbs; ++I) One(ELGOrbKind::FrostSap, SapEach);
}

void ULGProgressSubsystem::PlaceFromData()
{
	if (bPlaced) return;
	bPlaced = true;
	UWorld* W = GetWorld();
	FString Text;
	if (!W || !FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / TEXT("Data/Gameplay.json"))))
	{
		UE_LOG(LogLastGod, Warning, TEXT("Gameplay: Content/Data/Gameplay.json missing, nothing placed"));
		return;
	}
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) return;
	PlaceFromJson(Root);
}

void ULGProgressSubsystem::PlaceFromJson(const TSharedPtr<FJsonObject>& Root, const TCHAR* From)
{
	UWorld* W = GetWorld();
	if (!W || !Root.IsValid()) return;
	bPlaced = true;
	int32 Made = 0, OnFloor = 0;
	const auto Each = [&](const TCHAR* Key, TFunctionRef<AActor*(const TSharedPtr<FJsonObject>&, const FVector&, const FRotator&)> Spawn)
	{
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		if (!Root->TryGetArrayField(Key, Arr)) return;
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			if (!O) continue;
			const double X = O->GetNumberField(TEXT("x")), Z = O->GetNumberField(TEXT("z"));
			// on its floor, looked for from over its own height when it says one (ItemFloor)
			double OwnY = TNumericLimits<double>::Lowest();
			O->TryGetNumberField(TEXT("y"), OwnY);
			bool bOnFloor = false;
			FVector At = LG::FromJs(X, 0.0, Z);
			At.Z = ItemFloor(W, X, Z, OwnY, Key, bOnFloor);
			OnFloor += bOnFloor ? 1 : 0;
			double Yaw = 0.0;
			O->TryGetNumberField(TEXT("yaw"), Yaw);
			if (Spawn(O, At, FRotator(0.f, static_cast<float>(Yaw), 0.f))) ++Made;
		}
	};
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Each(TEXT("urns"), [&](const TSharedPtr<FJsonObject>& O, const FVector& At, const FRotator& R) -> AActor*
	{
		ALGBreakable* B = W->SpawnActor<ALGBreakable>(At, R, P);
		FString C;
		if (B && O->TryGetStringField(TEXT("contents"), C)) B->Setup(C);
		return B;
	});
	Each(TEXT("caches"), [&](const TSharedPtr<FJsonObject>&, const FVector& At, const FRotator& R) -> AActor*
	{
		ALGChest* C = W->SpawnActor<ALGChest>(At, R, P);
		if (C) C->Setup(false, ELGFragment::None);
		return C;
	});
	Each(TEXT("chests"), [&](const TSharedPtr<FJsonObject>& O, const FVector& At, const FRotator& R) -> AActor*
	{
		ALGChest* C = W->SpawnActor<ALGChest>(At, R, P);
		if (C) C->Setup(true, O->GetStringField(TEXT("fragment")) == TEXT("rage") ? ELGFragment::Rage : ELGFragment::Health);
		return C;
	});
	Each(TEXT("stones"), [&](const TSharedPtr<FJsonObject>&, const FVector& At, const FRotator& R) -> AActor* { return W->SpawnActor<ALGUpgradeStone>(At, R, P); });
	Each(TEXT("cairns"), [&](const TSharedPtr<FJsonObject>& O, const FVector& At, const FRotator& R) -> AActor*
	{
		ALGCheckpoint* C = W->SpawnActor<ALGCheckpoint>(At, R, P);
		if (!C) return nullptr;
		const FString S = O->GetStringField(TEXT("stage"));
		bool bLit = false;
		O->TryGetBoolField(TEXT("lit"), bLit);
		C->Setup(S == TEXT("boss") ? ELGStage::Boss : S == TEXT("trial") ? ELGStage::Trial : ELGStage::Attack, bLit);
		return C;
	});
	UE_LOG(LogLastGod, Log, TEXT("Gameplay: %d things placed from %s, %d on the floor met"), Made, From ? From : TEXT("?"), OnFloor);
}

// ================================================================ orbs
ALGOrb::ALGOrb()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Core = MakeMesh(this, TEXT("Core"), RootComponent);
	Halo = MakeMesh(this, TEXT("Halo"), RootComponent);
	if (UStaticMesh* Sphere = LoadQuiet<UStaticMesh>(TEXT("/Engine/BasicShapes/Sphere.Sphere")))
	{
		Core->SetStaticMesh(Sphere);
		Halo->SetStaticMesh(Sphere);
	}
	// (a small hot core that fades to its rim inside a faint halo; it was one flat colour right to its edge)
	Core->SetRelativeScale3D(FVector(0.07f));
	// loop 29: a smaller, less hot halo, so the orb reads as its colour (a white 42 cm sphere bloomed into "a
	// placeholder glowing billboard orb", loop 28, all three scorers)
	Halo->SetRelativeScale3D(FVector(0.24f));
	Core->SetCastShadow(false);
	Halo->SetCastShadow(false);
}

void ALGOrb::Init(ELGOrbKind InKind, int32 InValue, const FVector& Velocity)
{
	Kind = InKind;
	Value = InValue;
	Vel = Velocity;
	Phase = FMath::FRandRange(0.f, 6.28f);
	GroundZ = GroundUnder(GetWorld(), GetActorLocation(), GetActorLocation().Z - 60.f);
	const FLinearColor C = Kind == ELGOrbKind::Heartwood ? ULGProgressSubsystem::Amber : Kind == ELGOrbKind::Rage ? ULGProgressSubsystem::Ember : ULGProgressSubsystem::FrostBlue;
	if (UMaterialInterface* M = LoadQuiet<UMaterialInterface>(TEXT("/Game/Materials/M_Orb.M_Orb")))
	{
		UMaterialInstanceDynamic* A = UMaterialInstanceDynamic::Create(M, this);
		A->SetVectorParameterValue(TEXT("Color"), C);
		A->SetScalarParameterValue(TEXT("Intensity"), 5.f);
		A->SetScalarParameterValue(TEXT("Falloff"), 2.5f);
		Core->SetMaterial(0, A);
		CoreMat = A;
		UMaterialInstanceDynamic* B = UMaterialInstanceDynamic::Create(M, this);
		B->SetVectorParameterValue(TEXT("Color"), C);
		B->SetScalarParameterValue(TEXT("Intensity"), 0.45f);
		B->SetScalarParameterValue(TEXT("Falloff"), 4.5f);
		Halo->SetMaterial(0, B);
		HaloMat = B;
	}
	if (Kind == ELGOrbKind::FrostSap) Core->SetRelativeScale3D(FVector(0.055f));
}

void ALGOrb::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Dt = FMath::Min(DeltaSeconds, 0.05f);
	Age += Dt;
	FVector P = GetActorLocation();
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager && CoreMat && HaloMat)
	{
		const float K = FMath::Clamp((FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(), P) - 120.f) / 250.f, 0.f, 1.f);
		CoreMat->SetScalarParameterValue(TEXT("Intensity"), 5.f * K);
		HaloMat->SetScalarParameterValue(TEXT("Intensity"), 0.7f * K);
	}
	ALGCharacter* A = ArinOf(this);
	if (!bHoming && A && Age > 0.55f && !A->GetHealth()->IsDead())
	{
		const float D = FVector::Dist(A->GetActorLocation(), P);
		const ULGProgressSubsystem* Prog = Progress(this);
		const bool bWants = Kind == ELGOrbKind::FrostSap ||
			(Kind == ELGOrbKind::Heartwood && A->GetHealth()->GetHealth() < A->GetHealth()->GetMaxHealth() - 0.5f) ||
			(Kind == ELGOrbKind::Rage && !A->GetCombo()->IsFuryActive() && A->GetCombo()->GetFury() < (Prog ? Prog->FuryMax() : 100.f) - 0.5f);
		if (bWants && D < (Kind == ELGOrbKind::FrostSap ? 800.f : 520.f)) bHoming = true;
	}
	if (bHoming && A)
	{
		// drawn in, faster the longer it flies, curving onto Arin's chest
		const FVector To = A->GetActorLocation() + FVector(0, 0, 25.f) - P;
		const float Speed = FMath::Min(2200.f, 380.f + 2600.f * (Age - 0.55f));
		Vel = FMath::VInterpTo(Vel, To.GetSafeNormal() * Speed, Dt, 9.f);
		P += Vel * Dt;
		SetActorLocation(P);
		if (To.Size() < 75.f) Absorb(A);
		return;
	}
	if (!bSettled)
	{
		Vel.Z -= 980.f * Dt;
		P += Vel * Dt;
		if (P.Z < GroundZ + 32.f && Vel.Z < 0.f)
		{
			P.Z = GroundZ + 32.f;
			Vel *= FVector(0.45f, 0.45f, -0.35f);
			GroundZ = GroundUnder(GetWorld(), P, GroundZ);
			if (FMath::Abs(Vel.Z) < 110.f) bSettled = true;
		}
	}
	else
	{
		// hovering: a slow bob and a breathing halo
		P.Z = FMath::FInterpTo(P.Z, GroundZ + 42.f + 7.f * FMath::Sin(Age * 2.4f + Phase), Dt, 6.f);
	}
	SetActorLocation(P);
	Halo->SetRelativeScale3D(FVector(0.27f + 0.035f * FMath::Sin(Age * 5.f + Phase)));
}

void ALGOrb::Absorb(ALGCharacter* A)
{
	ULGProgressSubsystem* Prog = Progress(this);
	switch (Kind)
	{
	case ELGOrbKind::Heartwood:
		A->GetHealth()->Heal(static_cast<float>(Value));
		// taking a heartwood orb opens Arin; the foes near him punish it (LGCore::Difficulty::OpeningAfterHeal)
		if (ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>()) Tokens->NoteOpening(LGCore::Difficulty::OpeningAfterHeal);
		LGAudio::Play(this, GetActorLocation(), { TEXT("orb_health") }, 0.5f, 1.f);
		if (Prog) { Prog->Note(TEXT("orb_health")); Prog->Flash[0] = 1.f; }
		break;
	case ELGOrbKind::Rage:
		A->GetCombo()->AddFury(static_cast<float>(Value));
		LGAudio::Play(this, GetActorLocation(), { TEXT("orb_rage") }, 0.5f, 1.f);
		if (Prog) { Prog->Note(TEXT("orb_rage")); Prog->Flash[1] = 1.f; }
		break;
	case ELGOrbKind::FrostSap:
		if (Prog) { Prog->AddSap(Value); Prog->Note(TEXT("orb_sap")); }
		LGAudio::Play(this, GetActorLocation(), { TEXT("orb_sap") }, 0.4f, 2.f);
		break;
	}
	Destroy();
}

// ================================================================ urns
ALGBreakable::ALGBreakable()
{
	PrimaryActorTick.bCanEverTick = true;
	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	RootComponent = Body;
	Body->SetStaticMesh(GameplayMesh(TEXT("SM_Urn"), TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
	Body->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Body->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Body->bAffectDistanceFieldLighting = false;
}

void ALGBreakable::BeginPlay()
{
	Super::BeginPlay();
	if (!LoadQuiet<UStaticMesh>(TEXT("/Game/Gameplay/SM_Urn.SM_Urn"))) Body->SetWorldScale3D(FVector(0.42f, 0.42f, 0.55f));
	ApplySlots(Body, FLinearColor::Black);
	if (ULGProgressSubsystem* P = Progress(this)) P->Breakables.Add(this);
	SetActorTickEnabled(false);
}

bool ALGBreakable::TestSegment(const FVector& A, const FVector& B, float WidthCm) const
{
	if (bBroken) return false;
	// against a post from the ground to waist height, not one point at the pot's middle: a chain swept from the
	// hand (1.2 m up) out to the head passed over a pot or a tithe lantern on the ground two metres off and left it whole
	FVector P, Q;
	FMath::SegmentDistToSegmentSafe(A, B, GetActorLocation() + FVector(0, 0, 10.f), GetActorLocation() + FVector(0, 0, 100.f), P, Q);
	return FVector::Dist(P, Q) < GetRadiusCm() + WidthCm;
}

void ALGBreakable::Break(const FVector& From)
{
	if (bBroken) return;
	bBroken = true;
	Since = 0.f;
	Body->SetVisibility(false);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	LGAudio::Play(this, GetActorLocation(), { TEXT("urn_break") }, 0.85f, 1.5f);
	if (ULGProgressSubsystem* P = Progress(this))
	{
		P->Note(TEXT("urn"));
		const FVector At = GetActorLocation() + FVector(0, 0, 25.f);
		if (Contents == TEXT("heartwood")) P->SpawnOrbs(At, 2, 0, 1, 3);
		else if (Contents == TEXT("rage")) P->SpawnOrbs(At, 0, 2, 1, 3);
		else if (Contents == TEXT("sap")) P->SpawnOrbs(At, 0, 0, 3, 5);
		else P->SpawnOrbs(At, 1, 1, 2, 4);
	}
	// six clay shards thrown away from the blow, tumbling, bouncing once on the ground (hand-integrated: the shards
	// carry no physics bodies)
	const FVector Away = (GetActorLocation() - From).GetSafeNormal2D();
	for (int32 I = 0; I < 6; ++I)
	{
		UStaticMeshComponent* S = NewObject<UStaticMeshComponent>(this);
		S->SetStaticMesh(GameplayMesh(*FString::Printf(TEXT("SM_UrnShard_%d"), I), TEXT("/Engine/BasicShapes/Cube.Cube")));
		S->SetupAttachment(RootComponent);
		S->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		S->SetCastShadow(true);
		S->RegisterComponent();
		S->SetUsingAbsoluteLocation(true);
		S->SetUsingAbsoluteRotation(true);
		S->SetUsingAbsoluteScale(true);
		const float Yaw = I * 60.f + FMath::FRandRange(-20.f, 20.f);
		S->SetWorldLocation(GetActorLocation() + FRotator(0.f, Yaw, 0.f).Vector() * 12.f + FVector(0, 0, 12.f + 8.f * (I % 3)));
		S->SetWorldScale3D(LoadQuiet<UStaticMesh>(TEXT("/Game/Gameplay/SM_UrnShard_0.SM_UrnShard_0")) ? FVector(1.f) : FVector(0.12f, 0.09f, 0.05f));
		ApplySlots(S, FLinearColor::Black);
		Shards.Add(S);
		// mostly away from the blow, fanned round the urn, and up
		const FVector Out = (FRotator(0.f, Yaw, 0.f).Vector() + Away * 1.2f).GetSafeNormal2D();
		ShardVel.Add(Out * FMath::FRandRange(180.f, 380.f) + FVector(0, 0, FMath::FRandRange(260.f, 480.f)));
	}
	SetActorTickEnabled(true);
}

void ALGBreakable::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bBroken) return;
	const float Dt = FMath::Min(DeltaSeconds, 0.05f);
	Since += Dt;
	const float Ground = GetActorLocation().Z + 3.f;
	for (int32 I = 0; I < Shards.Num(); ++I)
	{
		UStaticMeshComponent* S = Shards[I];
		if (!S) continue;
		FVector* V = &ShardVel[I];
		FVector P = S->GetComponentLocation();
		if (P.Z > Ground || V->Z > 0.f)
		{
			V->Z -= 980.f * Dt;
			P += *V * Dt;
			S->AddWorldRotation(FRotator(V->Size() * 0.9f * Dt, V->Size() * 0.6f * Dt, 0.f));
			if (P.Z < Ground && V->Z < 0.f)
			{
				P.Z = Ground;
				*V *= FVector(0.35f, 0.35f, -0.25f);
				if (FMath::Abs(V->Z) < 60.f) *V = FVector(0, 0, -1.f);
			}
			S->SetWorldLocation(P);
		}
		// the shards sink into the snow after a few seconds
		if (Since > 4.f) S->SetWorldLocation(P - FVector(0, 0, 8.f * Dt));
		if (Since > 6.f)
		{
			S->DestroyComponent();
			Shards[I] = nullptr;
		}
	}
	if (Since > 6.2f) SetActorTickEnabled(false);
}

// ================================================================ chests
ALGChest::ALGChest()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Frame = CreateDefaultSubobject<USceneComponent>(TEXT("Frame"));
	Frame->SetupAttachment(Root);
	Body = MakeMesh(this, TEXT("Body"), Frame);
	Body->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Body->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Hinge = CreateDefaultSubobject<USceneComponent>(TEXT("Hinge"));
	Hinge->SetupAttachment(Frame);
	Lid = MakeMesh(this, TEXT("Lid"), Hinge);
	Glow = MakeLight(this, TEXT("Glow"), Root, FLinearColor(1.f, 0.7f, 0.36f), 420.f);
	Glow->SetRelativeLocation(FVector(0, 0, 55.f));
}

void ALGChest::Setup(bool bInMarked, ELGFragment InFragment)
{
	bMarked = bInMarked;
	Fragment = InFragment;
}

void ALGChest::BeginPlay()
{
	Super::BeginPlay();
	const TCHAR* BodyName = bMarked ? TEXT("SM_Chest_Body") : TEXT("SM_Cache_Body");
	const TCHAR* LidName = bMarked ? TEXT("SM_Chest_Lid") : TEXT("SM_Cache_Lid");
	Body->SetStaticMesh(GameplayMesh(BodyName, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Lid->SetStaticMesh(GameplayMesh(LidName, TEXT("/Engine/BasicShapes/Cube.Cube")));
	// the lid's origin is on the hinge line: Content/Data/Gameplay.json "rig" says where that line sits on the body
	// (cm, the body's frame) and which local axis it turns about
	FVector HingeAt(0.f, -22.f, 45.f);
	FString Axis = TEXT("X");
	float Sign = 1.f;
	FString Text;
	if (FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / TEXT("Data/Gameplay.json"))))
	{
		TSharedPtr<FJsonObject> Root0;
		const TSharedPtr<FJsonObject>* Rig = nullptr;
		if (FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root0) && Root0.IsValid() && Root0->TryGetObjectField(TEXT("rig"), Rig))
		{
			const TSharedPtr<FJsonObject>* R = nullptr;
			if ((*Rig)->TryGetObjectField(bMarked ? TEXT("chest") : TEXT("cache"), R))
			{
				const TArray<TSharedPtr<FJsonValue>>* H = nullptr;
				if ((*R)->TryGetArrayField(TEXT("hinge"), H) && H->Num() == 3) HingeAt = FVector((*H)[0]->AsNumber(), (*H)[1]->AsNumber(), (*H)[2]->AsNumber());
				(*R)->TryGetStringField(TEXT("axis"), Axis);
				double S = 1.0;
				if ((*R)->TryGetNumberField(TEXT("sign"), S)) Sign = static_cast<float>(S);
			}
		}
	}
	HingeAxis = Axis == TEXT("Y") ? 1 : Axis == TEXT("Z") ? 2 : 0;
	HingeSign = Sign;
	// the import's axes are read off the lid itself (its origin is on the hinge, its boards run toward the front):
	// the hinge sits on the opposite side of the body, the lid opens the way that lifts its middle, and the Frame
	// turns that front onto the actor's +X
	if (const UStaticMesh* LM = Lid->GetStaticMesh(); LM && LoadQuiet<UStaticMesh>(*FString::Printf(TEXT("/Game/Gameplay/%s.%s"), LidName, LidName)))
	{
		const FVector C = LM->GetBoundingBox().GetCenter();
		const bool bAlongY = FMath::Abs(C.Y) >= FMath::Abs(C.X);
		const double Out = bAlongY ? C.Y : C.X;
		const double Back = (Out > 0.0 ? -1.0 : 1.0) * FMath::Abs(HingeAt.Y);
		HingeAt = bAlongY ? FVector(0.0, Back, HingeAt.Z) : FVector(Back, 0.0, HingeAt.Z);
		HingeAxis = bAlongY ? 0 : 1;
		const FRotator Test = HingeAxis == 0 ? FRotator(0.f, 0.f, 60.f) : FRotator(60.f, 0.f, 0.f);
		HingeSign = Test.RotateVector(C).Z > C.Z ? 1.f : -1.f;
		Frame->SetRelativeRotation(FRotator(0.f, bAlongY ? (Out > 0.0 ? -90.f : 90.f) : (Out > 0.0 ? 0.f : 180.f), 0.f));
	}
	Hinge->SetRelativeLocation(HingeAt);
	if (!LoadQuiet<UStaticMesh>(*FString::Printf(TEXT("/Game/Gameplay/%s.%s"), BodyName, BodyName)))
	{
		Body->SetRelativeScale3D(bMarked ? FVector(1.15f, 0.62f, 0.5f) : FVector(0.85f, 0.5f, 0.38f));
		Body->SetRelativeLocation(FVector(0, 0, bMarked ? 25.f : 19.f));
		Lid->SetRelativeScale3D(bMarked ? FVector(1.15f, 0.62f, 0.12f) : FVector(0.85f, 0.5f, 0.08f));
		Lid->SetRelativeLocation(FVector(0, -HingeAt.Y, 0.f));
	}
	Sigil = ApplySlots(Body, FLinearColor(2.4f, 0.55f, 0.08f));
	ApplySlots(Lid, FLinearColor(2.4f, 0.55f, 0.08f));
	Glow->SetLightColor(bMarked ? FLinearColor(1.f, 0.48f, 0.18f) : FLinearColor(1.f, 0.72f, 0.38f));
	if (ULGProgressSubsystem* P = Progress(this)) P->Interactables.Add(this);
}

void ALGChest::Open(ALGCharacter* Arin)
{
	if (bOpened) return;
	bOpened = true;
	OpenTime = 0.f;
	LGAudio::Play(this, GetActorLocation(), { bMarked ? TEXT("chest_open") : TEXT("cache_open") }, 0.95f, 0.5f);
	if (bMarked) ULGMusicSubsystem::Discovery(this, TEXT("marked chest"));
	if (ULGProgressSubsystem* P = Progress(this)) P->Note(TEXT("chest"));
	if (Arin) Arin->PlayInteract(this, bMarked ? 1.25f : 0.95f);
}

void ALGChest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Dt = FMath::Min(DeltaSeconds, 0.05f);
	const float Now = GetWorld()->GetTimeSeconds();
	if (Sigil) Sigil->SetVectorParameterValue(TEXT("Ember"), FLinearColor(2.4f, 0.55f, 0.08f) * (bOpened ? 0.25f : 0.75f + 0.25f * FMath::Sin(Now * 2.2f)));
	if (OpenTime < 0.f) return;
	OpenTime += Dt;
	const float T = OpenTime;
	// the lid: a held breath (it rattles and lifts a hand's breadth), then it swings up and over, overshoots, settles
	float Deg = 0.f;
	const float Hold = bMarked ? 0.3f : 0.18f, Swing = bMarked ? 0.55f : 0.42f;
	if (T < Hold) Deg = 4.f * (T / Hold) + 1.5f * FMath::Sin(T * 70.f);
	else
	{
		const float U = FMath::Clamp((T - Hold) / Swing, 0.f, 1.f);
		const float C1 = 1.9f, C3 = C1 + 1.f;
		const float Back = 1.f + C3 * FMath::Pow(U - 1.f, 3.f) + C1 * FMath::Pow(U - 1.f, 2.f); // ease-out-back
		Deg = 4.f + (104.f - 4.f) * Back;
	}
	FRotator R = FRotator::ZeroRotator;
	(HingeAxis == 0 ? R.Roll : HingeAxis == 1 ? R.Pitch : R.Yaw) = HingeSign * Deg;
	Hinge->SetRelativeRotation(R);
	// the light inside: dark until the lid parts, a warm flare as it swings, then a low glow
	const float Peak = bMarked ? 70.f : 32.f;
	const float L = T < Hold ? 0.f : T < Hold + 0.25f ? Peak * (T - Hold) / 0.25f : FMath::Lerp(Peak * 0.12f, Peak, FMath::Exp(-(T - Hold - 0.25f) * 2.2f));
	Glow->SetIntensity(L);
	if (!bSpilled && T > Hold + 0.3f)
	{
		bSpilled = true;
		if (ULGProgressSubsystem* P = Progress(this))
		{
			const FVector At = GetActorLocation() + FVector(0, 0, 55.f);
			if (bMarked) P->SpawnOrbs(At, 1, 1, 4, 5);
			else P->SpawnOrbs(At, 1, 1, 3, 4);
		}
	}
	if (bMarked && !bRewarded && T > Hold + 0.55f)
	{
		bRewarded = true;
		if (ULGProgressSubsystem* P = Progress(this))
		{
			LGAudio::Play(this, GetActorLocation(), { TEXT("fragment") }, 0.8f, 0.f);
			ULGMusicSubsystem::Discovery(this, TEXT("fragment"));
			P->AddFragment(Fragment);
		}
	}
	if (T > 3.f) SetActorTickEnabled(bMarked);
}

// ================================================================ the burned stone
ALGUpgradeStone::ALGUpgradeStone()
{
	PrimaryActorTick.bCanEverTick = true;
	Stone = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Stone"));
	RootComponent = Stone;
	Stone->SetStaticMesh(GameplayMesh(TEXT("SM_BurnedStone"), TEXT("/Engine/BasicShapes/Cone.Cone")));
	Stone->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Stone->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Glow = MakeLight(this, TEXT("Glow"), Stone, FLinearColor(1.f, 0.4f, 0.14f), 700.f);
	Glow->SetRelativeLocation(FVector(0, 0, 150.f));
}

void ALGUpgradeStone::BeginPlay()
{
	Super::BeginPlay();
	if (!LoadQuiet<UStaticMesh>(TEXT("/Game/Gameplay/SM_BurnedStone.SM_BurnedStone"))) Stone->SetWorldScale3D(FVector(1.1f, 1.1f, 2.3f));
	Runes = ApplySlots(Stone, FLinearColor(2.f, 0.45f, 0.06f));
	if (ULGProgressSubsystem* P = Progress(this)) P->Interactables.Add(this);
}

void ALGUpgradeStone::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Time += DeltaSeconds;
	// the channels breathe like coals
	const float K = 0.75f + 0.18f * FMath::Sin(Time * 1.7f) + 0.07f * FMath::Sin(Time * 6.3f + 1.f);
	if (Runes) Runes->SetVectorParameterValue(TEXT("Ember"), FLinearColor(2.f, 0.45f, 0.06f) * K);
	Glow->SetIntensity(16.f * K);
}

// ================================================================ cairns
ALGCheckpoint::ALGCheckpoint()
{
	PrimaryActorTick.bCanEverTick = true;
	Cairn = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Cairn"));
	RootComponent = Cairn;
	Cairn->SetStaticMesh(GameplayMesh(TEXT("SM_Cairn"), TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
	Cairn->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Cairn->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Glow = MakeLight(this, TEXT("Glow"), Cairn, FLinearColor(1.f, 0.5f, 0.2f), 650.f);
	Glow->SetRelativeLocation(FVector(0, 0, 150.f));
}

void ALGCheckpoint::BeginPlay()
{
	Super::BeginPlay();
	if (!LoadQuiet<UStaticMesh>(TEXT("/Game/Gameplay/SM_Cairn.SM_Cairn"))) Cairn->SetWorldScale3D(FVector(0.7f, 0.7f, 1.2f));
	Coals = ApplySlots(Cairn, FLinearColor(0.08f, 0.02f, 0.005f));
	// its caps of snow had the colour of the snow behind them, so the stones over them hung in the air: stone with a
	// thin powder on it
	if (UMaterialInterface* Stone = LoadQuiet<UMaterialInterface>(TEXT("/Game/Materials/MI_EnvStone.MI_EnvStone")))
	{
		const TArray<FName> Slots = Cairn->GetMaterialSlotNames();
		for (int32 I = 0; I < Slots.Num(); ++I)
			if (Slots[I].ToString().Contains(TEXT("Snow")))
				if (UMaterialInstanceDynamic* M = Cairn->CreateDynamicMaterialInstance(I, Stone)) M->SetScalarParameterValue(TEXT("SnowAmount"), 0.25f);
	}
	if (bStartLit) Light(true);
}

void ALGCheckpoint::Light(bool bQuiet)
{
	if (bLit) return;
	bLit = true;
	LitTime = 0.f;
	const float Top = Cairn->GetStaticMesh() ? Cairn->Bounds.BoxExtent.Z * 2.f : 120.f;
	// (lg.Fire): coals and a low fire in the bowl on its top
	if (LGFlames::On())
		LGFlames::Light(this, Cairn, NAME_None, Cairn->GetComponentTransform().TransformPosition(FVector(0.f, 0.f, Top - 8.f)), 0.f, LGCore::Flames::Bed(0.19f, 0.62f, LGFlames::Low(), static_cast<int32>(GetUniqueID() & 255), false));
	else if (UNiagaraSystem* Fire = LoadQuiet<UNiagaraSystem>(TEXT("/Game/VFX/NS_Fire.NS_Fire")))
		Flame = UNiagaraFunctionLibrary::SpawnSystemAttached(Fire, Cairn, NAME_None, FVector(0, 0, Top - 8.f), FRotator::ZeroRotator, FVector(0.42f), EAttachLocation::KeepRelativeOffset, true, ENCPoolMethod::None);
	Glow->SetRelativeLocation(FVector(0, 0, Top + 25.f));
	if (ULGProgressSubsystem* P = Progress(this))
	{
		P->bHasCheckpoint = true;
		P->CheckpointAt = GetActorLocation() + GetActorForwardVector() * 170.f;
		P->CheckpointYaw = GetActorRotation().Yaw;
		P->CheckpointStage = Stage;
		if (!bQuiet)
		{
			P->Note(TEXT("checkpoint"));
			const ALGGameMode* M = GetWorld()->GetAuthGameMode<ALGGameMode>();
			P->Toast(UTF8_TO_TCHAR(LGCore::Items::CairnWords(M && M->IsDirected())), ULGProgressSubsystem::Amber, 3.f);
		}
	}
	if (!bQuiet) LGAudio::Play(this, GetActorLocation(), { TEXT("checkpoint") }, 0.8f, 0.5f);
}

void ALGCheckpoint::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bLit)
	{
		if (const ALGCharacter* A = ArinOf(this))
			if (!A->GetHealth()->IsDead() && FVector::Dist2D(A->GetActorLocation(), GetActorLocation()) < 300.f) Light(false);
		return;
	}
	LitTime += DeltaSeconds;
	// a flare as it catches, then the steady bowl fire
	const float Flare = FMath::Exp(-LitTime * 2.5f);
	const float Flicker = 0.85f + 0.15f * FMath::Sin(LitTime * 9.f) * FMath::Sin(LitTime * 3.7f + 0.6f);
	Glow->SetIntensity((14.f + 50.f * Flare) * Flicker);
	if (Coals) Coals->SetVectorParameterValue(TEXT("Ember"), FLinearColor(2.6f, 0.6f, 0.08f) * Flicker);
}
