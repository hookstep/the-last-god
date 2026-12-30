// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGLivingFireRuntime.h"

#include "Camera/CameraTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/PointLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "LGFaceComponent.h"
#include "LGTypes.h"
#include "LastGod.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "UObject/UObjectIterator.h"

namespace LFire = LGCore::LivingFire;

static TAutoConsoleVariable<int32> CVarLivingFire(TEXT("lg.LivingFire"), 1, TEXT("1.0.50, Chapter One: a fire burns on the old shrine's altar and moves with the voice that speaks from it (LGCore/LGLivingFire.h); 0: the smooth yellow ball with its halo, as 1.0.49. Read when the level starts and when Veyr is down"), ECVF_Default);
static TAutoConsoleVariable<int32> CVarFireShot(TEXT("lg.FireShot"), 1, TEXT("1.0.50: while the fire speaks in Chapter One's ending the lens is on the fire (LGCore/LGLivingFire.h, CloseShot); 0: the shot as it is keyed, on a wall and a cliff beside it"), ECVF_Default);
static TAutoConsoleVariable<float> CVarLivingFireLight(TEXT("lg.LivingFireLight"), 14.f, TEXT("The altar's light in rest, candela (the ball had 40: it burned the stone under it white)"), ECVF_Default);
static TAutoConsoleVariable<float> CVarLivingFireBright(TEXT("lg.LivingFireBright"), 1.f, TEXT("The living fire's brightness, times this"), ECVF_Default);

namespace
{
	// the loudest a spoken line's track goes (LipSync.csv)
	constexpr float FullLoud = 0.3f;

	// what lies behind is drawn first: a mesh draws its sections in their order
	constexpr LFire::EFlame FlamesInOrder[] = { LFire::EFlame::Red, LFire::EFlame::Body, LFire::EFlame::Heart };

	template <class T> T* FireAsset(const TCHAR* Path) { return LoadObject<T>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet); }

	UStaticMeshComponent* FirePart(AActor* Owner, USceneComponent* Under, UStaticMesh* Mesh)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Owner);
		C->SetStaticMesh(Mesh);
		C->SetMobility(EComponentMobility::Movable);
		// (it stops nothing and no lens: a part without any collision would be made solid for the lens, LGSolid::SolidifyProp)
		C->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		C->SetCollisionResponseToAllChannels(ECR_Ignore);
		C->SetGenerateOverlapEvents(false);
		C->SetCanEverAffectNavigation(false);
		C->SetCastShadow(false);
		C->ComponentTags.Add(ULGLivingFire::StoryTag());
		C->SetupAttachment(Under);
		// (the ball it hangs on is scaled to 0.32)
		C->SetAbsolute(true, true, true);
		return C;
	}
}

ULGLivingFire::ULGLivingFire()
{
	PrimaryComponentTick.bCanEverTick = true;
	// (after this picture's lens is placed: the flames are turned to it, also in the first picture after a cut)
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

bool ULGLivingFire::On()
{
	return CVarLivingFire.GetValueOnGameThread() != 0;
}

FName ULGLivingFire::StoryTag()
{
	static const FName Tag(TEXT("LGStoryFire"));
	return Tag;
}

bool ULGLivingFire::InShot(const UWorld* World, const FVector& Lens, const FRotator& Rot)
{
	if (!World || !On()) return false;
	for (TObjectIterator<ULGLivingFire> It; It; ++It)
	{
		if (!It->bSpeaks || !It->IsRegistered() || It->GetWorld() != World) continue;
		const FVector To = It->Foot + FVector(0.0, 0.0, 0.5 * LFire::RestTall * It->Size) - Lens;
		if (LFire::ShotIsOfIt(To.Size(), FVector::DotProduct(To.GetSafeNormal(), Rot.Vector()))) return true;
	}
	return false;
}

void ULGLivingFire::AimEnding(const FString& Scene, FMinimalViewInfo& View)
{
	if (Scene != TEXT("LS_C1_Ending") || !On() || CVarFireShot.GetValueOnGameThread() == 0) return;
	LFire::FSpot To;
	if (!LFire::CloseShot({ View.Location.Y / 100.0, View.Location.Z / 100.0, -View.Location.X / 100.0 }, To)) return;
	const FVector Look = LG::FromJs(LFire::CloseLook.X, LFire::CloseLook.Y, LFire::CloseLook.Z);
	View.Location = LG::FromJs(To.X, To.Y, To.Z);
	View.Rotation = (Look - View.Location).Rotation();
	if (View.PostProcessSettings.bOverride_DepthOfFieldFocalDistance) View.PostProcessSettings.DepthOfFieldFocalDistance = FVector::Dist(View.Location, Look);
}

UMaterialInstanceDynamic* ULGLivingFire::FlameIn(UObject* Outer, LFire::EFlame Colour)
{
	UMaterialInterface* Flame = FireAsset<UMaterialInterface>(TEXT("/Game/Mandir/M_MandirFlame.M_MandirFlame"));
	UMaterialInstanceDynamic* M = Flame ? UMaterialInstanceDynamic::Create(Flame, Outer) : nullptr;
	if (!M) return nullptr;
	const LFire::FHue H = LFire::HueOf(Colour);
	M->SetVectorParameterValue(TEXT("Outer"), FLinearColor(static_cast<float>(H.Outer[0]), static_cast<float>(H.Outer[1]), static_cast<float>(H.Outer[2])));
	M->SetVectorParameterValue(TEXT("Core"), FLinearColor(static_cast<float>(H.Core[0]), static_cast<float>(H.Core[1]), static_cast<float>(H.Core[2])));
	M->SetScalarParameterValue(TEXT("Brightness"), static_cast<float>(H.Bright));
	return M;
}

ULGLivingFire* ULGLivingFire::Stand(USceneComponent* Under, const FVector& InFoot, float InSize, bool bStones)
{
	AActor* Owner = Under ? Under->GetOwner() : nullptr;
	if (!Owner) return nullptr;
	ULGLivingFire* F = NewObject<ULGLivingFire>(Owner);
	F->Foot = InFoot;
	F->Size = InSize;
	if (!F->Weave(Owner, Under)) return nullptr;
	// (each fire its own clock: two of them never lick up together)
	F->Clock = FMath::Fmod(FMath::Abs(InFoot.X * 0.031 + InFoot.Y * 0.017), 40.0);
	if (UStaticMesh* Ring = bStones ? FireAsset<UStaticMesh>(TEXT("/Game/Environment/Props/stone_ring_firepit/stone_ring_firepit/StaticMeshes/stone_ring_firepit.stone_ring_firepit")) : nullptr)
	{
		UStaticMeshComponent* C = FirePart(Owner, Under, Ring);
		C->SetWorldTransform(FTransform(FQuat::Identity, InFoot, FVector(LFire::RingScale * InSize)));
		C->RegisterComponent();
	}
	for (int32 I = 0; I < LFire::Licks; ++I)
	{
		// (from far off the tall tongues are the fire: the small ones and the sparks have shrunk away by then, nobody misses them)
		const LFire::EKind Kind = LFire::KindOf(I);
		F->SeenTo.Add((Kind == LFire::EKind::Loose ? 2500.f : Kind == LFire::EKind::Heart || I >= 4 ? 4500.f : 0.f) * FMath::Min(1.f, InSize));
	}
	F->Place();
	F->RegisterComponent();
	return F;
}

ULGLivingFire* ULGLivingFire::Lend(USceneComponent* Under)
{
	AActor* Owner = Under ? Under->GetOwner() : nullptr;
	if (!Owner) return nullptr;
	ULGLivingFire* F = NewObject<ULGLivingFire>(Owner);
	F->bLent = true;
	if (!F->Weave(Owner, Under)) return nullptr;
	F->Skin->SetVisibility(false);
	F->RegisterComponent();
	return F;
}

void ULGLivingFire::Say(const FVector& At, std::vector<LFire::FLick> Now)
{
	if (!Skin) return;
	Foot = At;
	Told = MoveTemp(Now);
	bool bBurns = false;
	for (const LFire::FLick& L : Told) bBurns |= L.T.Wide > 0.0;
	Skin->SetVisibility(bBurns);
	Skin->SetWorldLocation(Foot);
}

LFire::FLick ULGLivingFire::Tongue(const FVector& Count, const FVector& At, const FVector& Up, float Tall, float Broad, LFire::EFlame Colour, int32 Own)
{
	LFire::FLick L;
	const FVector O = At - Count, Tip = Up * Tall;
	L.T.X = O.X; L.T.Y = O.Y; L.T.Z = O.Z;
	L.T.TipX = Tip.X; L.T.TipY = Tip.Y; L.T.Tall = Tip.Z;
	L.T.Wide = Broad * Tall;
	L.Colour = Colour;
	L.Own = Own;
	return L;
}

bool ULGLivingFire::Weave(AActor* Owner, USceneComponent* Under)
{
	for (int32 I = 0; I < LFire::Flames; ++I) FlameLooks.Add(FlameIn(this, static_cast<LFire::EFlame>(I)));
	if (FlameLooks.Contains(nullptr))
	{
		UE_LOG(LogLastGod, Warning, TEXT("LivingFire: no fire on %s, the flame's material is missing"), *GetNameSafe(Owner));
		return false;
	}
	Skin = NewObject<UProceduralMeshComponent>(Owner);
	Skin->SetMobility(EComponentMobility::Movable);
	Skin->SetCollisionEnabled(ECollisionEnabled::NoCollision); // (the rules that make a prop solid for the lens look at static meshes only)
	Skin->SetGenerateOverlapEvents(false);
	Skin->SetCanEverAffectNavigation(false);
	Skin->SetCastShadow(false);
	Skin->ComponentTags.Add(StoryTag());
	Skin->SetupAttachment(Under);
	// (the altar's ball it hangs on is scaled to 0.32)
	Skin->SetAbsolute(true, true, true);
	for (int32 S = 0; S < UE_ARRAY_COUNT(FlamesInOrder); ++S) Skin->SetMaterial(S, FlameLooks[static_cast<int32>(FlamesInOrder[S])]);
	Skin->RegisterComponent();
	Skin->SetWorldTransform(FTransform(Foot));
	return true;
}

void ULGLivingFire::Draw(const std::vector<LFire::FLick>& Now, double Scale)
{
	if (!Skin || Scale <= 0.0) return;
	const APlayerCameraManager* Eye = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const FVector From = (Eye ? Eye->GetCameraLocation() - Foot : FVector(300.0, 0.0, 60.0)) / Scale;
	TArray<FVector> At;
	TArray<FVector2D> On;
	for (int32 S = 0; S < UE_ARRAY_COUNT(FlamesInOrder); ++S)
	{
		At.Reset();
		On.Reset();
		for (const LFire::FLick& L : Now)
		{
			if (L.Colour != FlamesInOrder[S]) continue;
			LFire::FPoint P[LFire::Points];
			LFire::Ribbon(L, Clock, { From.X, From.Y, From.Z }, P);
			for (const LFire::FPoint& Q : P) { At.Emplace(Q.X * Scale, Q.Y * Scale, Q.Z * Scale); On.Emplace(Q.U, Q.V); }
		}
		const FProcMeshSection* Was = Skin->GetProcMeshSection(S);
		if (Was && Was->ProcVertexBuffer.Num() == At.Num())
		{
			if (At.Num()) Skin->UpdateMeshSection(S, At, {}, On, {}, {});
			continue;
		}
		TArray<int32> Tri;
		for (int32 First = 0; First < At.Num(); First += LFire::Points)
			for (int32 R = 0; R + 1 < LFire::Rows; ++R)
				for (int32 C = 0; C + 1 < LFire::Columns; ++C)
				{
					const int32 A = First + R * LFire::Columns + C, B = A + LFire::Columns;
					Tri.Append({ A, A + 1, B + 1, A, B + 1, B });
				}
		Skin->CreateMeshSection(S, At, Tri, {}, On, {}, {}, false);
	}
}

bool ULGLivingFire::KindleShrine(UWorld* World)
{
	if (!World || !On()) return false;
	const UMaterialInterface* Ember = FireAsset<UMaterialInterface>(TEXT("/Game/Materials/M_Ember.M_Ember"));
	if (!Ember) return false;
	for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
	{
		if (It->FindComponentByClass<ULGLivingFire>()) return true;
		UStaticMeshComponent* C = It->GetStaticMeshComponent();
		if (!C || C->GetNumMaterials() != 1 || C->GetMaterial(0) != Ember) continue;
		// the altar's top: the first stone under the ball (it stands 18 cm under the ball's middle)
		const FVector Mid = C->Bounds.Origin;
		FVector Top = Mid - FVector(0.f, 0.f, 18.5f);
		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, Mid, Mid - FVector(0.f, 0.f, 40.f), ECC_WorldStatic, FCollisionQueryParams(SCENE_QUERY_STAT(LGLivingFire), false, *It)) && !Hit.bStartPenetrating) Top = Hit.ImpactPoint;
		ULGLivingFire* F = Stand(C, Top, 1.f, true);
		if (!F) return false;
		F->bSpeaks = true;
		// only the ball itself goes. Its actor stays where it is: the mark on Arin's forehead warms to it (LGCharacter.cpp TickMark)
		F->Ball = C;
		C->SetVisibility(false, false);
		for (TActorIterator<APointLight> L(World); L; ++L)
			if (UPointLightComponent* P = Cast<UPointLightComponent>(L->GetLightComponent()); P && FVector::Dist(P->GetComponentLocation(), Top) < 150.f) F->Glow = P;
		// a horned skull and two leg bones of the wild shrine that stood here lay a step from it, in the picture as it speaks:
		// not beside this fire
		int32 Bones = 0;
		for (TActorIterator<AStaticMeshActor> B(World); B; ++B)
			if (const UStaticMeshComponent* M = B->GetStaticMeshComponent(); M && M->GetStaticMesh() && FVector::Dist2D(B->GetActorLocation(), Top) < 300.f)
				if (const FString Name = M->GetStaticMesh()->GetName(); Name.Contains(TEXT("animal_skull")) || Name.Contains(TEXT("animal_leg_bone")))
				{
					B->SetActorHiddenInGame(true);
					B->SetActorEnableCollision(false);
					++Bones;
				}
		UE_LOG(LogLastGod, Log, TEXT("LivingFire: a fire burns on the altar at %s, %d tongues, light %s, %d bones put away"), *Top.ToCompactString(), LFire::All, F->Glow.IsValid() ? TEXT("its own") : TEXT("none"), Bones);
		return true;
	}
	return false;
}

void ULGLivingFire::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (bLent)
	{
		if (!Skin || !Skin->IsVisible()) return;
		Clock += DeltaTime;
		Draw(Told, 1.0);
		return;
	}
	// (whatever shows a place's things again after it hid them, a court left behind: the ball stays gone)
	if (UStaticMeshComponent* B = Ball.Get(); B && B->GetVisibleFlag()) B->SetVisibility(false, false);
	float Loud = 0.f;
	if (bSpeaks)
	{
		static const FString Names[] = { TEXT("The fire"), TEXT("A voice in the fire") };
		for (const FString& Who : Names) Loud = FMath::Max(Loud, ULGFaceComponent::SpeechJaw(GetWorld(), Who) / FullLoud);
	}
	Voice.Tick(DeltaTime, Loud);
	if (Loud > 0.02f) { Spoke += DeltaTime + Quiet; Quiet = 0.f; Loudest = FMath::Max(Loudest, static_cast<float>(Voice.Level)); }
	else if (Spoke > 0.f && (Quiet += DeltaTime) > 1.f)
	{
		UE_LOG(LogLastGod, Log, TEXT("LivingFire: it spoke for %.1f s and rose %.0f%% with its voice"), Spoke, 100.0 * (LFire::Swell(0.0, Loudest) - 1.0));
		Spoke = Quiet = Loudest = 0.f;
	}
	// out of the picture it waits as it stands (its clock with it: it never comes back into the picture in a jump); before the
	// lens it burns on, so that the first picture after a cut shows it turned to the new lens and not to the last one
	bool bBefore = false;
	if (const APlayerCameraManager* Eye = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		const FVector To = Foot - Eye->GetCameraLocation();
		bBefore = To.SizeSquared() < FMath::Square(6000.0) && FVector::DotProduct(To.GetSafeNormal(), Eye->GetCameraRotation().Vector()) > 0.6;
	}
	if (!Skin || (!bBefore && !Skin->WasRecentlyRendered(0.25f) && Voice.Level < 0.01)) return;
	Clock += DeltaTime;
	Place();
}

void ULGLivingFire::Burn(double InTimes)
{
	const bool bWas = Times > 0.0, bIs = InTimes > 0.0;
	Times = FMath::Max(0.0, InTimes);
	if (UPrimitiveComponent* C = Skin; C && bWas != bIs) C->SetVisibility(bIs);
}

void ULGLivingFire::Place()
{
	if (Times <= 0.0) return;
	const double V = Voice.Level, More = CVarLivingFireBright.GetValueOnGameThread();
	Told.resize(LFire::Licks);
	const APlayerCameraManager* Eye = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const double Off = Eye ? FVector::Dist(Eye->GetCameraLocation(), Foot) : 0.0;
	for (int32 I = 0; I < LFire::Licks; ++I)
	{
		Told[I] = LFire::LickOf(I, Clock, V);
		const double Shows = LFire::Shows(Off, SeenTo.IsValidIndex(I) ? SeenTo[I] : 0.f);
		Told[I].T.Wide *= Shows;
		Told[I].T.Tall *= Shows;
	}
	Draw(Told, Size * Times);
	for (int32 I = 0; I < FlameLooks.Num(); ++I)
		if (FlameLooks[I]) FlameLooks[I]->SetScalarParameterValue(TEXT("Brightness"), static_cast<float>(LFire::Bright(static_cast<LFire::EFlame>(I), Clock, V) * More));
	if (UPointLightComponent* L = Glow.Get()) L->SetIntensity(static_cast<float>(CVarLivingFireLight.GetValueOnGameThread() * LFire::Light(Clock, V)));
}
