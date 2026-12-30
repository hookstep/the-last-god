// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGPuzzle.h"
#include "LGFlamesRuntime.h"
#include "LGSurgeFX.h"
#include "LastGod.h"
#include "LGAudio.h"
#include "LGMusic.h"
#include "LGChapter.h"
#include "LGCharacter.h"
#include "LGFX.h"
#include "LGGameMode.h"
#include "LGSave.h"
#include "LGTetherComponent.h"
#include "LGHUD.h"
#include "LGLivingFireRuntime.h"
#include "LGGameplay.h"
#include "LGTouch.h"
#include "LGPuzzleBook.h"
#include "LGSolid.h"
#include "LGHelpRuntime.h"
#include "LGEventsRuntime.h"
#include "LGCore/LGMandir.h"
#include "LGCore/LGSwing.h"
#include "LGCore/LGBellFall.h"

#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "ProceduralMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "LGSkin.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundBase.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	template <typename T> T* Load(const TCHAR* Path) { return LoadObject<T>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet); }
	UStaticMesh* Scan(const TCHAR* Key) { return Load<UStaticMesh>(*FString::Printf(TEXT("/Game/Environment/Megascans/%s/SM_%s.SM_%s"), Key, Key, Key)); }
	UMaterialInterface* ScanMat(const TCHAR* Key) { return Load<UMaterialInterface>(*FString::Printf(TEXT("/Game/Environment/Megascans/%s/MI_%s.MI_%s"), Key, Key, Key)); }

	ALGChapterDirector* Director(const UObject* Ctx)
	{
		if (const ALGGameMode* M = Ctx->GetWorld()->GetAuthGameMode<ALGGameMode>()) return M->GetDirector();
		return nullptr;
	}

	FVector Ground(UWorld* W, const FVector& At)
	{
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LGPuzzleGround), false);
		// (Part 2: Chapter IV's spire stands 58 m up: its pieces trace from 90 m)
		const float Top = W->GetMapName().Contains(TEXT("Chapter4")) ? 9000.f : 3000.f;
		if (W->LineTraceSingleByObjectType(Hit, At + FVector(0, 0, Top), At - FVector(0, 0, 6000.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q))
			return Hit.ImpactPoint;
		return At;
	}

	// the ground itself and nothing that stands on it: the village's terrain is a mesh among the others, and the ray
	// above stops at the first of them (the sign by the gate stood on a hut's roof)
	FVector Terrain(UWorld* W, const FVector& At)
	{
		TArray<FHitResult> Hits;
		if (W->LineTraceMultiByObjectType(Hits, At + FVector(0, 0, 3000.f), At - FVector(0, 0, 6000.f), FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(LGPuzzleTerrain), false)))
			for (const FHitResult& H : Hits)
				if (const UStaticMeshComponent* C = Cast<UStaticMeshComponent>(H.GetComponent()); C && C->GetStaticMesh() && C->GetStaticMesh()->GetName().StartsWith(TEXT("terrain_"))) return H.ImpactPoint;
		return Ground(W, At);
	}

	bool InFront(const ALGCharacter* A, const FVector& At, float RangeCm, float ConeDeg)
	{
		const FVector D = (At - A->GetActorLocation()) * FVector(1, 1, 0);
		if (D.Size() > RangeCm) return false;
		const FVector F = A->GetActorForwardVector().GetSafeNormal2D();
		return FVector::DotProduct(F, D.GetSafeNormal()) > FMath::Cos(FMath::DegreesToRadians(ConeDeg));
	}
}

// ---------------------------------------------------------------- base
ALGPuzzleActor::ALGPuzzleActor()
{
	PrimaryActorTick.bCanEverTick = true;
	Base = CreateDefaultSubobject<USceneComponent>(TEXT("Base"));
	RootComponent = Base;
}

UStaticMeshComponent* ALGPuzzleActor::AddPart(UStaticMesh* Mesh, UMaterialInterface* Mat, const FVector& Rel, const FRotator& Rot, const FVector& Scale, bool bCollide)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	C->SetStaticMesh(Mesh);
	if (Mat) C->SetMaterial(0, Mat);
	C->SetupAttachment(Base);
	C->SetRelativeLocationAndRotation(Rel, Rot);
	C->SetRelativeScale3D(Scale);
	C->SetCollisionEnabled(bCollide ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	if (bCollide) C->SetCollisionProfileName(TEXT("BlockAll"));
	C->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	C->bAffectDistanceFieldLighting = false;
	C->RegisterComponent();
	return C;
}

UProceduralMeshComponent* ALGPuzzleActor::AddIron(const LGCore::IronRing::FShape& Shape, UMaterialInterface* Mat, const FVector& Rel)
{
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
	UProceduralMeshComponent* C = NewObject<UProceduralMeshComponent>(this);
	C->SetupAttachment(Base);
	C->SetRelativeLocation(Rel);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetGenerateOverlapEvents(false);
	C->SetCanEverAffectNavigation(false);
	C->SetCastShadow(false);
	C->RegisterComponent();
	C->CreateMeshSection(0, At, Tri, Out, Uv, {}, Along, false);
	if (Mat) C->SetMaterial(0, Mat);
	return C;
}

void ALGPuzzleActor::PlaceAll(UWorld* W, const TSharedPtr<FJsonObject>& Items)
{
	if (!W || !Items.IsValid()) return;
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	int32 Made = 0;
	const auto Each = [&](const TCHAR* Key, TFunctionRef<void(const TSharedPtr<FJsonObject>&, const FVector&, float)> Make)
	{
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		if (!Items->TryGetArrayField(Key, Arr)) return;
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			if (!O) continue;
			double Y = 0.0, Yaw = 0.0;
			FVector At = ALGChapterDirector::Js(O->GetNumberField(TEXT("x")), O->GetNumberField(TEXT("z")));
			At = O->TryGetNumberField(TEXT("y"), Y) ? At + FVector(0, 0, Y * 100.0) : Ground(W, At);
			O->TryGetNumberField(TEXT("yaw"), Yaw);
			Make(O, At, static_cast<float>(Yaw));
			++Made;
		}
	};
	auto IdOf = [](const TSharedPtr<FJsonObject>& O) { FString S; O->TryGetStringField(TEXT("id"), S); return FName(*S); };
	auto Vec = [&](const TSharedPtr<FJsonObject>& O, const TCHAR* Key, double& Yaw) -> FVector
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (!O->TryGetArrayField(Key, A) || A->Num() < 2) return FVector::ZeroVector;
		Yaw = A->Num() > 2 ? (*A)[2]->AsNumber() : 0.0;
		// a fourth number is the height (m): a block's place over a gap is not on the ground under it
		if (A->Num() > 3) return ALGChapterDirector::Js((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[3]->AsNumber());
		return Ground(W, ALGChapterDirector::Js((*A)[0]->AsNumber(), (*A)[1]->AsNumber()));
	};
	Each(TEXT("seals"), [&](const TSharedPtr<FJsonObject>& O, const FVector& At, float Yaw)
	{
		if (ALGThornSeal* S = W->SpawnActor<ALGThornSeal>(At, FRotator(0.f, Yaw, 0.f), P))
		{
			double Width = 6.0;
			O->TryGetNumberField(TEXT("width"), Width);
			S->Id = IdOf(O);
			S->Build(static_cast<float>(Width));
		}
	});
	Each(TEXT("anchors"), [&](const TSharedPtr<FJsonObject>& O, const FVector& At, float Yaw)
	{
		if (ALGTetherAnchor* A = W->SpawnActor<ALGTetherAnchor>(At, FRotator(0.f, Yaw, 0.f), P))
		{
			double Unused;
			A->Id = IdOf(O);
			A->Build(Vec(O, TEXT("land"), Unused));
		}
	});
	Each(TEXT("blocks"), [&](const TSharedPtr<FJsonObject>& O, const FVector& At, float Yaw)
	{
		if (ALGPullBlock* B = W->SpawnActor<ALGPullBlock>(At, FRotator(0.f, Yaw, 0.f), P))
		{
			double ToYaw = 0.0;
			const FVector To = Vec(O, TEXT("to"), ToYaw);
			FString Mesh = TEXT("ice");
			O->TryGetStringField(TEXT("mesh"), Mesh);
			bool bHeavy = false;
			O->TryGetBoolField(TEXT("heavy"), bHeavy);
			B->Id = IdOf(O);
			B->Build(Mesh, FTransform(FRotator(0.f, static_cast<float>(ToYaw), 0.f), To), bHeavy);
		}
	});
	Each(TEXT("lanterns"), [&](const TSharedPtr<FJsonObject>& O, const FVector& At, float Yaw)
	{
		if (ALGTitheLantern* L = W->SpawnActor<ALGTitheLantern>(At, FRotator(0.f, Yaw, 0.f), P))
		{
			FString Voice, Line, Scene;
			O->TryGetStringField(TEXT("voice"), Voice);
			O->TryGetStringField(TEXT("line"), Line);
			L->SetVoice(Voice, Line);
			if (O->TryGetStringField(TEXT("scene"), Scene)) L->SetScene(Scene);
		}
	});
	// Chapter One's puzzles after the hook and the secrets (LGPuzzleBook.h)
	Made += ALGChapterPuzzle::PlaceAll(W, Items);
	UE_LOG(LogLastGod, Log, TEXT("Puzzle pieces: %d placed"), Made);
}

ALGPuzzleActor* ALGPuzzleActor::FindUsable(const ALGCharacter* Arin)
{
	if (!Arin) return nullptr;
	ALGPuzzleActor* Best = nullptr;
	float BestD = 1e12f;
	for (TActorIterator<ALGPuzzleActor> It(Arin->GetWorld()); It; ++It)
	{
		const ALGTetherAnchor* Anchor = Cast<ALGTetherAnchor>(*It);
		// the Bellward Seal's crown takes PULL with no prompt up (its prompt waits for hint level 1), within 16 m
		// and 35 degrees of the ring. from near too, by the hook's own rule
		// (TautHold::InReach): a PULL that is lit is a PULL that answers
		const ALGBellwardSeal* Seal = Cast<ALGBellwardSeal>(*It);
		// a puzzle piece or a secret PULL can take without a prompt
		FVector Own = FVector::ZeroVector;
		float OwnRange = 0.f;
		const bool bOwn = !It->IsDone() && It->UseTarget(Arin, Own, OwnRange);
		if (It->IsDone() || (It->PromptText().IsEmpty() && !Seal && !bOwn)) continue;
		const FVector At = bOwn ? Own : Anchor ? Anchor->Ring() : Seal ? Seal->Ring() : It->GetActorLocation();
		const float Range = bOwn ? OwnRange : Anchor ? 2000.f : 1400.f;
		// (a puzzle piece within 2.5 m takes PULL whichever way Arin faces: on the Three Knots' trunk the piece was
		// under his feet and never "in front")
		const bool bClose = bOwn && FVector::Dist2D(At, Arin->GetActorLocation()) < 250.f;
		if (Seal) { if (!Seal->Reaches(Arin)) continue; }
		else if (!bClose && !InFront(Arin, At, Range, 50.f)) continue;
		// a post takes only a man short of its landing (LGCore/LGSwing.h): from beyond it the prompt, the lit
		// PULL and the press are the grab's and the Tether Pull's
		if (Anchor && !Anchor->Offers(Arin->GetActorLocation(), true)) continue;
		const float D = FVector::DistSquared(At, Arin->GetActorLocation());
		if (D < BestD) { BestD = D; Best = *It; }
	}
	return Best;
}

// ---------------------------------------------------------------- the thorn seal
ALGThornSeal::ALGThornSeal()
{
	Block = CreateDefaultSubobject<UBoxComponent>(TEXT("Block"));
	Block->SetupAttachment(Base);
	Block->SetCollisionProfileName(TEXT("BlockAll"));
	// the lens stops at the seal (it went into the briars for ~6 s of a fight beside it, Arin hidden)
	Block->SetCollisionResponseToChannel(ECC_Camera, ECR_Block);
}

void ALGThornSeal::Build(float InWidthM)
{
	WidthM = InWidthM;
	// v0.4 hung scanned branches 0.5-2.4 m in the air ("big black branches floating across the lane")
	UStaticMesh* Tile = Load<UStaticMesh>(TEXT("/Game/Environment/Forest/SM_ThornSeal.SM_ThornSeal"));
	if (UMaterialInterface* Mat = Load<UMaterialInterface>(TEXT("/Game/Bosses/Materials/MI_ThornSeal.MI_ThornSeal"))) Briar = UMaterialInstanceDynamic::Create(Mat, this);
	if (Tile)
	{
		const int32 N = FMath::Clamp(FMath::RoundToInt(WidthM / 6.f), 1, 6);
		const float W = WidthM / N;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LGSealGround), false, this);
		for (int32 K = 0; K < N; ++K)
		{
			FVector Rel(((K * 37) % 3 - 1) * 12.f, (-WidthM * 0.5f + W * (K + 0.5f)) * 100.f, 0.f);
			const FVector At = GetActorTransform().TransformPosition(Rel);
			FHitResult Hit;
			// (from under a gate's lintel, not above it)
			// (a stone of the gate that reaches over the start of the ray is not the ground: the wall stood on its shoulder)
			for (int32 Try = 0; Try < 4 && GetWorld()->LineTraceSingleByObjectType(Hit, At + FVector(0, 0, 250.f), At - FVector(0, 0, 600.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q); ++Try)
			{
				if (!Hit.bStartPenetrating) { Rel.Z = Hit.ImpactPoint.Z - GetActorLocation().Z; break; }
				Q.AddIgnoredComponent(Hit.GetComponent());
			}
			const FVector Scale(1.f, W / 6.f, 0.94f + 0.06f * ((K * 53) % 3));
			UStaticMeshComponent* C = AddPart(Tile, Briar, Rel, FRotator(0.f, (K % 2 ? 180.f : 0.f) + ((K * 29) % 7 - 3) * 1.5f, 0.f), Scale, false);
			Thorns.Add(C);
			TileScale.Add(Scale);
			TileZ.Add(Rel.Z);
		}
	}
	else
	{
		UStaticMesh* Cyl = Load<UStaticMesh>(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
		for (int32 K = 0; K < 8; ++K)
		{
			const FVector Scale(0.25f, 0.25f, 3.f);
			Thorns.Add(AddPart(Cyl, nullptr, FVector(0.f, (K / 7.f - 0.5f) * WidthM * 100.f, 150.f), FRotator(0.f, 0.f, (K % 2 ? 30.f : -30.f)), Scale, false));
			TileScale.Add(Scale);
			TileZ.Add(150.f);
		}
	}
	// as deep as the briars (stems 0.3 m either side of the line, barbs and arcs beyond): an 80 cm box let Arin and the
	// lens walk half into the thorns on the phone
	Block->SetBoxExtent(FVector(90.f, WidthM * 50.f, 160.f));
	Block->SetRelativeLocation(FVector(0, 0, 150.f));
	Glow = NewObject<UPointLightComponent>(this);
	Glow->SetupAttachment(Base);
	Glow->SetRelativeLocation(FVector(-60.f, 0, 140.f));
	Glow->SetIntensity(6.f);
	Glow->SetIntensityUnits(ELightUnits::Candelas);
	Glow->SetLightColor(FLinearColor(1.f, 0.32f, 0.08f));
	Glow->SetAttenuationRadius(420.f);
	Glow->SetCastShadows(false);
	Glow->RegisterComponent();
}

void ALGThornSeal::Open()
{
	if (bBurned) return;
	bBurned = true;
	// (from the stubs a scorch left, not from a whole wall)
	BurnTime = (bScorch || bRegrow) ? 0.45f + 1.1f * StubSink : 0.f;
	bScorch = bRegrow = false;
	Block->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>())
	{
		FX->Spawn(TEXT("fury"), GetActorLocation(), GetActorRotation(), 1.f, 1.2f);
		for (const UStaticMeshComponent* C : Thorns)
			if (C) FX->Spawn(TEXT("crack"), C->GetComponentLocation() + FVector(0, 0, 60.f), GetActorRotation(), 0.7f, 0.9f);
	}
	// the briars burn where a LowEnd phone can see it: a hit flash and a flame on every tile (no Niagara, no light)
	for (const UStaticMeshComponent* C : Thorns)
		if (C) ALGBurnFlame::Spawn(GetWorld(), C->GetComponentLocation() + FVector(0, 0, 90.f), 1.5f, 2.4f);
	LGAudio::Play(this, GetActorLocation(), { TEXT("burst"), TEXT("fire_surge_1") }, 1.f, 0.8f);
}

bool ALGThornSeal::BurnPoint(const FVector& From, FVector& OutAt) const
{
	if (bBurned) return false;
	// the wall runs along the actor's Y axis, WidthM across (its box is WidthM * 50 cm either side of the middle)
	const FVector C = GetActorLocation(), Half = GetActorRightVector() * (WidthM * 50.f);
	float Qx, Qy;
	LGCore::BurnAim::NearestOnSegment(static_cast<float>(From.X), static_cast<float>(From.Y), static_cast<float>(C.X - Half.X), static_cast<float>(C.Y - Half.Y),
		static_cast<float>(C.X + Half.X), static_cast<float>(C.Y + Half.Y), Qx, Qy);
	OutAt = FVector(Qx, Qy, C.Z);
	return true;
}

bool ALGPuzzleActor::NearestBurnable(const ALGCharacter* Arin, FVector& OutAt, float MaxM, bool bNoFoe)
{
	if (!Arin) return false;
	float BestM = MaxM + 1.f;
	for (TActorIterator<ALGPuzzleActor> It(Arin->GetWorld()); It; ++It)
	{
		FVector P;
		// (the seal3 touch bot: a guarded wall, fed by something else, does not pull the aim: FIRE at the Three
		// Knots' bared heart turned Arin to the wall beside it, the flame only scorched the wall and the puzzle never solved)
		if (const ALGThornSeal* Ws = Cast<ALGThornSeal>(*It); Ws && Ws->IsGuarded()) continue;
		if (!It->BurnPoint(Arin->GetActorLocation(), P)) continue;
		const FVector D = (P - Arin->GetActorLocation()) * FVector(1, 1, 0);
		const float DistM = static_cast<float>(D.Size()) / 100.f;
		// (standing on the point itself: any facing will do)
		const float Off = DistM < 0.05f ? 0.f : FMath::FindDeltaAngleDegrees(Arin->GetActorRotation().Yaw, D.Rotation().Yaw);
		float Turn;
		if (LGCore::BurnAim::SoftAim(DistM, Off, Turn, MaxM, bNoFoe) && DistM < BestM) { BestM = DistM; OutAt = P; }
	}
	return BestM <= MaxM;
}

bool ALGThornSeal::TryBurn(const FVector& From, float Yaw)
{
	if (bBurned) return false;
	// the nearest point of the wall, not its middle (a thumb beside a 9 m wall was "out of the cone" of its middle)
	FVector P = GetActorLocation();
	BurnPoint(From, P);
	const FVector D = (P - From) * FVector(1, 1, 0);
	const float Off = D.SizeSquared() < 25.f ? 0.f : FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, D.Rotation().Yaw));
	if (!LGCore::BurnAim::InReach(static_cast<float>(D.Size()) / 100.f, Off)) return false;
	// (P3): something else feeds it: it scorches and grows back
	if (bGuarded)
	{
		if (!bScorch && !bRegrow) Scorch();
		return false;
	}
	Open();
	return true;
}

void ALGThornSeal::ApplySink(float Sink)
{
	for (int32 I = 0; I < Thorns.Num(); ++I)
		if (UStaticMeshComponent* C = Thorns[I])
		{
			const FVector S = TileScale[I];
			C->SetRelativeScale3D(FVector(S.X * (1.f - 0.3f * Sink), S.Y * (1.f - 0.15f * Sink), S.Z * FMath::Square(1.f - Sink) + 0.001f));
			FVector L = C->GetRelativeLocation();
			L.Z = TileZ[I] - 50.f * Sink;
			C->SetRelativeLocation(L);
		}
}

void ALGThornSeal::Scorch()
{
	if (bBurned) return;
	bScorch = true;
	bRegrow = false;
	ScorchT = 0.f;
	StubSink = 0.f;
	SetActorTickEnabled(true);
	if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>())
	{
		FX->Spawn(TEXT("fury"), GetActorLocation(), GetActorRotation(), 0.8f, 1.f);
		for (const UStaticMeshComponent* C : Thorns)
			if (C) FX->Spawn(TEXT("crack"), C->GetComponentLocation() + FVector(0, 0, 60.f), GetActorRotation(), 0.6f, 0.8f);
	}
	for (const UStaticMeshComponent* C : Thorns)
		if (C) ALGBurnFlame::Spawn(GetWorld(), C->GetComponentLocation() + FVector(0, 0, 70.f), 1.2f, 1.6f);
	LGAudio::Play(this, GetActorLocation(), { TEXT("burst") }, 1.f, 0.8f);
}

void ALGThornSeal::StartSunk()
{
	StubSink = 1.f;
	ApplySink(1.f);
	if (Briar) Briar->SetScalarParameterValue(TEXT("Burn"), 1.4f);
	if (Glow) Glow->SetIntensity(0.f);
	Block->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ALGThornSeal::Regrow(float Seconds)
{
	if (bBurned) return;
	bScorch = false;
	bRegrow = true;
	Block->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics); // (a wall that started in the ground, StartSunk)
	RegrowT = 0.f;
	RegrowLen = FMath::Max(0.1f, Seconds);
}

void ALGThornSeal::Tick(float Dt)
{
	Super::Tick(Dt);
	if (!bBurned)
	{
		// a scorch shrivels the briars to stubs that still hold the path; a regrowth brings them back whole
		if (bScorch)
		{
			ScorchT += Dt;
			// (a guarded wall grows back by itself, 1.5 s after the burn)
			if (bGuarded && ScorchT >= 1.5f) { Regrow(2.f); return; }
			if (Briar) Briar->SetScalarParameterValue(TEXT("Burn"), FMath::Clamp(ScorchT / 0.5f, 0.f, 1.f) * 1.4f);
			StubSink = 0.8f * FMath::Clamp((ScorchT - 0.45f) / 1.1f, 0.f, 1.f);
			ApplySink(StubSink);
			if (Glow) Glow->SetIntensity(6.f + 60.f * FMath::Sin(PI * FMath::Min(1.f, ScorchT / 1.4f)));
		}
		else if (bRegrow)
		{
			RegrowT += Dt;
			const float U = FMath::SmoothStep(0.f, 1.f, FMath::Clamp(RegrowT / RegrowLen, 0.f, 1.f));
			if (Briar) Briar->SetScalarParameterValue(TEXT("Burn"), 1.4f * (1.f - U));
			ApplySink(StubSink * (1.f - U));
			if (RegrowT >= RegrowLen)
			{
				bRegrow = false;
				StubSink = 0.f;
				ApplySink(0.f);
				if (Glow) Glow->SetIntensity(6.f);
			}
		}
		return;
	}
	BurnTime += Dt;
	// the briars catch along every crack (0.5 s), then shrivel and sink back into the ground they grew from
	if (Briar) Briar->SetScalarParameterValue(TEXT("Burn"), FMath::Clamp(BurnTime / 0.5f, 0.f, 1.f) * 1.4f);
	const float Sink = FMath::Clamp((BurnTime - 0.45f) / 1.1f, 0.f, 1.f);
	ApplySink(Sink);
	if (Glow) Glow->SetIntensity(6.f + 60.f * FMath::Sin(PI * FMath::Min(1.f, BurnTime / 1.4f)));
	if (BurnTime > 1.7f) SetActorHiddenInGame(true), SetActorTickEnabled(false);
}

// ---------------------------------------------------------------- the anchor post
static TAutoConsoleVariable<int32> CVarSwingRule(TEXT("lg.SwingRule"), 1, TEXT("1.0.49 batch: a swing post takes only a man short of its landing (2 m or more along the post-to-landing line), and the arc's path is checked with his own body past its first chord; 0 as before (any side, a body 4 cm thinner on every chord: the before run)"));

ALGTetherAnchor::ALGTetherAnchor() {}

bool ALGTetherAnchor::Offers(const FVector& InFrom, bool bSay) const
{
	if (CVarSwingRule.GetValueOnGameThread() == 0) return true;
	const FVector Post = GetActorLocation();
	const LGCore::Swing::P2 Man{ InFrom.X / 100.0, InFrom.Y / 100.0 }, At{ Post.X / 100.0, Post.Y / 100.0 }, To{ Land.X / 100.0, Land.Y / 100.0 };
	if (LGCore::Swing::Offers(Man, At, To)) return !WaitsForFight(); // (and no fight of this side is left behind)
	if (bSay && !bSaidRefused)
	{
		bSaidRefused = true;
		UE_LOG(LogLastGod, Log, TEXT("Swing %s: not offered at %s, %.0f cm short of its landing along the post's line (%.0f or more is its take-off side)"), *GetName(), *InFrom.ToCompactString(),
			LGCore::Swing::ShortOfLandingM(Man, At, To) * 100.0, LGCore::Swing::MinShortM * 100.f);
	}
	return false;
}

// (LGCore::Swing::Waits)
static TAutoConsoleVariable<int32> CVarPostWaits(TEXT("lg.PostWaits"), 1, TEXT("1.0.50: a swing post over a gap takes nobody while the beat waits for its foes and one of them is on this side of the gap (0: as before, PULL in the middle of a fight could carry Arin off, his foes behind him or in the chasm)"));

static LGCore::Swing::P2 PlanM(const FVector& V) { return { V.X / 100.0, V.Y / 100.0 }; }

void ALGTetherAnchor::LookForGap()
{
	const FVector Foot = GetActorLocation(), Back = (Foot - Land).GetSafeNormal2D();
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LGPostGap), false, this);
	double AtM = 0.0;
	bOverGap = !Back.IsNearlyZero() && LGCore::Swing::OverGap([&](double M)
	{
		const FVector P = Foot + Back * (M * 100.0);
		FHitResult Hit;
		return GetWorld()->LineTraceSingleByChannel(Hit, P + FVector(0, 0, 200.0), P - FVector(0, 0, LGCore::Swing::GapDeepM * 100.0), ECC_Pawn, Q);
	}, &AtM);
	if (bOverGap)
	{
		UE_LOG(LogLastGod, Log, TEXT("Swing %s (%s): over a gap (nothing within %.0f m under it %.1f m before the post): it waits for a fight on this side"), *GetName(), *Id.ToString(), LGCore::Swing::GapDeepM, AtM);
	}
	else
	{
		UE_LOG(LogLastGod, Log, TEXT("Swing %s (%s): on level ground, it waits for no fight"), *GetName(), *Id.ToString());
	}
}

#if !UE_BUILD_SHIPPING
bool ALGTetherAnchor::NearLip(FVector& OutLip, FVector& OutToPost) const
{
	const FVector Foot = GetActorLocation(), Back = (Foot - Land).GetSafeNormal2D();
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LGPostLip), false, this);
	bool bGap = false;
	int32 Held = 0;
	for (double M = 0.5; M <= 30.0; M += 0.5)
	{
		const FVector P = Foot + Back * (M * 100.0);
		FHitResult Hit;
		const bool bGround = GetWorld()->LineTraceSingleByChannel(Hit, P + FVector(0, 0, 400.0), P - FVector(0, 0, 500.0), ECC_Pawn, Q) && Hit.ImpactNormal.Z > 0.7;
		if (!bGround) { bGap = true; Held = 0; continue; }
		// (a metre and a half of ground in a row: he stands, the edge a step before him)
		if (bGap && ++Held >= 3) { OutLip = Hit.ImpactPoint; OutToPost = -Back; return true; }
	}
	return false;
}
#endif

bool ALGTetherAnchor::FromHere(const FVector& InFrom) const { return LGCore::Swing::Offers(PlanM(InFrom), PlanM(GetActorLocation()), PlanM(Land)); }

bool ALGTetherAnchor::WaitsForFight() const
{
	if (!bOverGap || CVarPostWaits.GetValueOnGameThread() == 0) return false;
	const ALGGameMode* Mode = GetWorld()->GetAuthGameMode<ALGGameMode>();
	const ALGChapterDirector* Story = Mode ? Mode->GetDirector() : nullptr;
	std::vector<LGCore::Swing::P2> Foes;
	const bool bBeatWaits = Story && Story->WaitsForFoes(Foes);
	return LGCore::Swing::Waits(bOverGap, bBeatWaits, Foes, PlanM(GetActorLocation()), PlanM(Land));
}

void ALGTetherAnchor::SayWaits(const ALGCharacter* Arin)
{
	ALGGameMode* Mode = Arin ? Arin->GetWorld()->GetAuthGameMode<ALGGameMode>() : nullptr;
	ALGChapterDirector* Story = Mode ? Mode->GetDirector() : nullptr;
	if (!Story) return;
	for (TActorIterator<ALGTetherAnchor> It(Arin->GetWorld()); It; ++It)
		if (It->FromHere(Arin->GetActorLocation()) && InFront(Arin, It->Ring(), 2000.f, 50.f) && It->WaitsForFight())
		{
			if (!Story->SayOnceAFight(TEXT("Finish the fight first"))) return;
			LGAudio::Play(*It, Arin->GetActorLocation(), { TEXT("denied") }, 0.6f, 0.f);
			UE_LOG(LogLastGod, Log, TEXT("Swing %s: PULL at %s, it waits: a foe of %s is still on this side"), *It->GetName(), *Arin->GetActorLocation().ToCompactString(), *Story->GetBeatId());
			return;
		}
}

FVector ALGTetherAnchor::Ring() const { return GetActorLocation() + FVector(0, 0, 330.f); }

FVector ALGTetherAnchor::ArcAt(float U) const
{
	U = FMath::Clamp(U, 0.f, 1.f);
	return FMath::Lerp(FMath::Lerp(From, Low, U), FMath::Lerp(Low, Land + FVector(0, 0, 110.f), U), U);
}

void ALGTetherAnchor::Build(const FVector& InLand)
{
	Land = InLand.IsZero() ? GetActorLocation() + GetActorForwardVector() * 600.f : InLand;
	// where each post and its landing were seated, by the data's own heights or by the trace. One line a post: a run of
	// any chapter says the heights its data should carry (the village's two rings are the last seated by the trace; no
	// run had read them)
	UE_LOG(LogLastGod, Log, TEXT("Swing %s (%s): post at %s, its landing at %s"), *GetName(), *Id.ToString(), *GetActorLocation().ToCompactString(), *Land.ToCompactString());
	LookForGap(); // (before its own parts stand there)
	UStaticMesh* Beam = Scan(TEXT("old_wooden_beam_vkbfadf"));
	UStaticMesh* Cyl = Load<UStaticMesh>(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UMaterialInterface* Iron = Load<UMaterialInterface>(TEXT("/Game/Materials/MI_EnvIron.MI_EnvIron"));
	if (Beam) AddPart(Beam, ScanMat(TEXT("old_wooden_beam_vkbfadf")), FVector(0, 0, 160.f), FRotator(90.f, 0.f, 0.f), FVector(1.f, 1.f, 1.f), true);
	else AddPart(Cyl, nullptr, FVector(0, 0, 170.f), FRotator::ZeroRotator, FVector(0.3f, 0.3f, 3.4f), true);
	// the iron ring the brand bites, with a faint ember so it reads from across a gap
	// 1.0.50: what says "a post to swing from" and not "a beam somebody stuck in the snow": a ring of round iron before the post
	// (LGCore/LGIronRing.h; it was a full plate in it) with a link in it, a cross arm with its brace and a torn rag, stones round
	// the foot. The post stays where it is and none of this stops anything: the swings are measured on it
	AddIron(LGCore::IronRing::Post(), Iron, FVector(24.f, 0, 330.f));
	{
		const FTransform Xf = GetActorTransform();
		auto On = [&](UStaticMesh* M, UMaterialInterface* Mat, const FVector& Rel, const FRotator& R, const FVector& Size) { return LGSkin::Fit(Base, M, Mat, Xf.TransformPosition(Rel), Xf.GetRotation() * R.Quaternion(), Size); };
		UMaterialInterface* Bark = ScanMat(TEXT("old_wooden_beam_vkbfadf"));
		On(LGSkin::Asset<UStaticMesh>(TEXT("/Game/Bosses/SM_ShackleLink")), Iron, FVector(24.f, 0, 304.f), FRotator(0.f, 0.f, 0.f), FVector(16.f, 5.f, 25.f));
		On(Beam, Bark, FVector(0, 0, 352.f), FRotator(0.f, 90.f, 0.f), FVector(155.f, 24.f, 21.f));
		On(Beam, Bark, FVector(0, 38.f, 318.f), FRotator(45.f, -90.f, 0.f), FVector(95.f, 13.f, 12.f));
		// (the rag: three strips of unlike length, each a little turned)
		UMaterialInterface* Cloth = LGSkin::Mat(TEXT("/Game/Materials/MI_EnvCloth"));
		for (const FVector4f& S : { FVector4f(-43.f, 11.f, 66.f, 3.f), FVector4f(-54.f, 8.f, 41.f, -6.f), FVector4f(-63.f, 9.f, 54.f, 7.f) })
			On(LGSkin::Shape(TEXT("Cube")), Cloth, FVector(S.W * 0.4f, S.X, 342.f - S.Z * 0.5f), FRotator(0.f, 90.f + S.W * 3.f, S.W), FVector(S.Y, 1.2f, S.Z));
		UStaticMesh* Stone = LGSkin::Prop(TEXT("new-boulder-01"));
		UMaterialInterface* Grey = LGSkin::Mat(TEXT("/Game/Materials/MI_EnvStone"));   // (its own picture is a warm brown)
		On(Stone, Grey, FVector(26.f, 20.f, 8.f), FRotator(0.f, 40.f, 0.f), FVector(44.f, 62.f, 38.f));
		On(Stone, Grey, FVector(-30.f, 8.f, 6.f), FRotator(0.f, 170.f, 0.f), FVector(48.f, 58.f, 33.f));
		On(Stone, Grey, FVector(4.f, -34.f, 5.f), FRotator(0.f, 285.f, 0.f), FVector(38.f, 52.f, 30.f));
	}
	Glow = NewObject<UPointLightComponent>(this);
	Glow->SetupAttachment(Base);
	Glow->SetRelativeLocation(FVector(0, 0, 330.f));
	Glow->SetIntensity(3.f);
	Glow->SetIntensityUnits(ELightUnits::Candelas);
	Glow->SetLightColor(FLinearColor(1.f, 0.42f, 0.12f));
	Glow->SetAttenuationRadius(260.f);
	Glow->SetCastShadows(false);
	Glow->RegisterComponent();
}

bool ALGTetherAnchor::TryUse(ALGCharacter* Arin)
{
	if (!Arin || T >= 0.f || !Offers(Arin->GetActorLocation(), true)) return false;
	Rider = Arin;
	From = Arin->GetActorLocation();
	T = 0.f;
	Duration = FMath::Clamp(static_cast<float>(FVector::Dist(From, Land)) / 900.f, 0.8f, 1.6f);
	// a pendulum arc under the ring, its low point 1.2 m under the line between him and the landing; lifted, a step at
	// a time, until a body can travel the whole arc without passing through the ground or a rock (and if none can, the
	// highest; each step of the swing is swept as well and it ends where something stops it) (past the first chord the
	// body of the check is his own and 1 cm more, LGCore::Swing::PathSkinCm.)
	{
		const FVector Mid = (From + Land) * 0.5f;
		const bool bOwnBody = CVarSwingRule.GetValueOnGameThread() != 0;
		const int32 Chords = LGCore::Swing::PathChords;
		for (const float Up : { -120.f, -40.f, 60.f, 180.f, 320.f, 500.f })
		{
			Low = Mid + FVector(0, 0, Up);
			bool bClear = true;
			for (int32 K = 0; K < Chords && bClear; ++K)
				bClear = LGSolid::PathClear(Arin, ArcAt(static_cast<float>(K) / Chords), ArcAt(static_cast<float>(K + 1) / Chords), bOwnBody ? LGCore::Swing::PathSkinCm(K) : LGCore::Swing::StartSkinCm, this);
			if (bClear) break;
		}
		if (Low.Z > Mid.Z - 119.f) { ++Lifted; UE_LOG(LogLastGod, Log, TEXT("Swing %s: the arc lifted %.0f cm over the ground between post and landing"), *GetName(), Low.Z - (Mid.Z - 120.f)); }
	}
	Arin->SetCinematic(true);
	Arin->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
	Arin->GetCharacterMovement()->StopMovementImmediately();
	// the hook bites the ring, then the swing's rush of air
	LGAudio::Cause(this, TEXT("tether.ring"), Ring());
	LGAudio::Event(this, TEXT("hook_bite"), Ring(), 0.9f, TEXT("ring"));
	LGAudio::Event(this, TEXT("tether_swing"), From, 1.f, TEXT("ring"));
	return true;
}

bool ALGTetherAnchor::Carries(const ALGCharacter* Arin)
{
	if (!Arin) return false;
	for (TActorIterator<ALGTetherAnchor> It(Arin->GetWorld()); It; ++It)
		if (It->T >= 0.f && It->Rider.Get() == Arin) return true;
	return false;
}

void ALGTetherAnchor::Tick(float Dt)
{
	Super::Tick(Dt);
	if (T < 0.f) return;
	ALGCharacter* A = Rider.Get();
	if (!A) { T = -1.f; return; }
	T += Dt / Duration;
	const float U = FMath::Min(T, 1.f);
	// a pendulum arc under the ring: down through the low point and up onto the far side (swept, upright, in the
	// air pose; the low point lifted clear of the ground in TryUse)
	const FVector P = ArcAt(U);
	const FVector Dir = (Land - From).GetSafeNormal2D();
	const FRotator Face(0.f, Dir.IsNearlyZero() ? A->GetActorRotation().Yaw : Dir.Rotation().Yaw, 0.f);
	const FVector Was = A->GetActorLocation();
	const float Went = LGSolid::SweepTo(A, P, &Face, this);
	// (his air pose, its clip time from the arc's own vertical speed: hanging from the chain, not standing in the air)
	A->HoldAirPose(Dt > 0.f ? static_cast<float>(A->GetActorLocation().Z - Was.Z) / Dt / 100.f : 0.f);
	if (ULGTetherComponent* Tethers = A->FindComponentByClass<ULGTetherComponent>()) Tethers->SetHead(1, U < 0.95f, Ring());
	if (Went < 0.999f && T < 1.f)
	{
		// (something in the way the path check missed: the swing ends here and he drops, rather than pass through it)
		++CutShort;
		UE_LOG(LogLastGod, Warning, TEXT("Swing %s: cut short at %.0f%% (scenery in the way at %s)"), *GetName(), U * 100.f, *A->GetActorLocation().ToCompactString());
		T = 1.f;
	}
	if (T >= 1.f)
	{
		T = -1.f;
		A->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
		// (a scene that began while he was in the air keeps the controls; its end gives them back)
		const ALGGameMode* Mode = GetWorld()->GetAuthGameMode<ALGGameMode>();
		if (!(Mode && Mode->GetDirector() && Mode->GetDirector()->InCutscene())) A->SetCinematic(false);
		// where every swing lets him go, against its landing (0 cm when the arc was flown whole). A swing that crossed
		// left no line at all, so no gate could ask for one: the Rimegorge's two posts sat on the cliffs over the path
		// from 1.0.39 on and nothing read it (Tools/fall_gate.py does)
		UE_LOG(LogLastGod, Log, TEXT("Swing %s: let go at %s, %.0f cm from its landing"), *GetName(), *A->GetActorLocation().ToCompactString(), FVector::Dist(A->GetActorLocation(), Land + FVector(0, 0, 110.f)));
		if (ULGTetherComponent* Tethers = A->FindComponentByClass<ULGTetherComponent>()) Tethers->SetHead(1, false, Ring());
		if (ULGProgressSubsystem* Pr = GetWorld()->GetSubsystem<ULGProgressSubsystem>()) Pr->Note(TEXT("swing"));
	}
}

// ---------------------------------------------------------------- the pull block
ALGPullBlock::ALGPullBlock() {}

void ALGPullBlock::Build(const FString& Mesh, const FTransform& InTo, bool bInHeavy)
{
	To = InTo;
	bHeavy = bInHeavy;
	// a slab of lake ice or a burned trunk, 11 m long along its yaw: long enough to bridge a 9 m gap
	UStaticMesh* Cube = Load<UStaticMesh>(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Mesh == TEXT("log"))
	{
		UMaterialInterface* Bark = ScanMat(TEXT("old_wooden_beam_vkbfadf"));
		// (2.2 m wide, was 1.1, with an unseen knee-high rail along each side: on a phone the log was a
		// tightrope over Chapter III's ravine, and a fall there sent the player back before the briar nest's fight)
		UStaticMeshComponent* Walk = AddPart(Cube, Bark, FVector(0, 0, 45.f), FRotator::ZeroRotator, FVector(11.f, 2.2f, 0.9f), true);
		// three burned trunks side by side, their backs where the walk is, the cuff for the hook at the near end
		UStaticMesh* Trunk = LGSkin::Prop(TEXT("dead_tree_trunk_02"));
		if (Trunk)
		{
			const FTransform Xf = GetActorTransform();
			UMaterialInterface* Char = LGSkin::Mat(TEXT("/Game/Materials/Forest/MI_Charred_dead_tree_trunk_02"));
			for (int32 K = 0; K < 3; ++K)
				LGSkin::Bare(Walk, LGSkin::Fit(Base, Trunk, Char, Xf.TransformPosition(FVector(K == 1 ? 14.f : -10.f * K, (K - 1) * 72.f, K == 1 ? 40.f : 36.f)), Xf.GetRotation() * FRotator(0.f, K == 1 ? 180.f : 0.f, 0.f).Quaternion(), FVector(1100.f - 60.f * (K % 2), 104.f, 108.f)));
			for (const float End : { -1.f, 1.f })
				LGSkin::Fit(Base, LGSkin::Asset<UStaticMesh>(TEXT("/Game/Tethers/SM_TetherCuff")), LGSkin::Mat(TEXT("/Game/Materials/MI_EnvIron")), Xf.TransformPosition(FVector(End * 505.f, 0.f, 70.f)), Xf.GetRotation(), FVector(16.f, 74.f, 74.f));
		}
		for (const float Side : { -1.f, 1.f })
			if (UStaticMeshComponent* Rail = AddPart(Cube, nullptr, FVector(0.f, Side * 116.f, 140.f), FRotator::ZeroRotator, FVector(10.6f, 0.1f, 1.0f), true))
				Rail->SetHiddenInGame(true);
		if (UStaticMesh* Beam = Trunk ? nullptr : Scan(TEXT("old_wooden_beam_vkbfadf")))
			for (int32 K = 0; K < 3; ++K) AddPart(Beam, Bark, FVector((K - 1) * 330.f, 0.f, 95.f), FRotator(0.f, 90.f * (K % 2), 0.f), FVector(0.9f), false);
	}
	else AddPart(Cube, ScanMat(TEXT("ice_cliff_uhpocesfa")), FVector(0, 0, 0.f), FRotator::ZeroRotator, FVector(11.f, 3.6f, 0.7f), true);
}

void ALGPullBlock::ForcePlace()
{
	if (bPlaced) return;
	SetActorTransform(To);
	bPlaced = true;
	T = -1.f;
	if (ALGChapterDirector* D = Director(this)) D->OnBlockPlaced(Id);
}

bool ALGPullBlock::TryUse(ALGCharacter* Arin)
{
	if (!Arin || bPlaced || T >= 0.f) return false;
	if (bHeavy)
	{
		const ULGSaveSubsystem* S = GetGameInstance()->GetSubsystem<ULGSaveSubsystem>();
		if (!S || !S->bUndertow)
		{
			if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>()) P->Toast(TEXT("Too heavy for the chain alone"), ULGProgressSubsystem::FrostBlue, 2.4f);
			return true;
		}
	}
	Puller = Arin;
	FromXf = GetActorTransform();
	T = 0.f;
	LGAudio::Play(this, GetActorLocation(), { TEXT("clank_2") }, 1.f, 0.8f);
	return true;
}

void ALGPullBlock::Tick(float Dt)
{
	Super::Tick(Dt);
	if (T < 0.f) return;
	T += Dt / 1.2f;
	const float U = FMath::SmoothStep(0.f, 1.f, FMath::Min(T, 1.f));
	SetActorLocationAndRotation(FMath::Lerp(FromXf.GetLocation(), To.GetLocation(), U), FQuat::Slerp(FromXf.GetRotation(), To.GetRotation(), U));
	if (ALGCharacter* A = Puller.Get())
		if (ULGTetherComponent* Tethers = A->FindComponentByClass<ULGTetherComponent>()) Tethers->SetHead(0, T < 0.95f, GetActorLocation() + FVector(0, 0, 60.f));
	if (T >= 1.f)
	{
		T = -1.f;
		bPlaced = true;
		if (ALGCharacter* A = Puller.Get())
			if (ULGTetherComponent* Tethers = A->FindComponentByClass<ULGTetherComponent>()) Tethers->SetHead(0, false, GetActorLocation());
		if (ALGChapterDirector* D = Director(this)) D->OnBlockPlaced(Id);
		if (ULGProgressSubsystem* Pr = GetWorld()->GetSubsystem<ULGProgressSubsystem>()) Pr->Note(TEXT("pull"));
		LGAudio::Play(this, GetActorLocation(), { TEXT("burst") }, 0.6f, 0.7f);
	}
}

// ---------------------------------------------------------------- the tithe lantern
ALGTitheLantern::ALGTitheLantern() {}

void ALGTitheLantern::BeginPlay()
{
	Super::BeginPlay();
	// an iron cage on its side with a hearth-coloured warmth inside (the Ashbound's lantern, dropped in the fight)
	UStaticMesh* Cyl = Load<UStaticMesh>(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Ball = Load<UStaticMesh>(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UMaterialInterface* Iron = Load<UMaterialInterface>(TEXT("/Game/Materials/MI_EnvIron.MI_EnvIron"));
	UMaterialInterface* Glow = Load<UMaterialInterface>(TEXT("/Game/Materials/M_LanternGlow.M_LanternGlow"));
	GetBody()->SetVisibility(false);
	auto Part = [&](UStaticMesh* M, UMaterialInterface* Mat, const FVector& Rel, const FRotator& R, const FVector& S)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetStaticMesh(M);
		if (Mat) C->SetMaterial(0, Mat);
		C->SetupAttachment(GetRootComponent());
		C->SetRelativeLocationAndRotation(Rel, R);
		C->SetAbsolute(false, false, true);
		C->SetWorldScale3D(S);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->RegisterComponent();
		Cage.Add(C);
	};
	// (a small flame with a soft halo round it, where a ball of one even colour filled the cage)
	Part(Ball, Glow, FVector(0, 0, 16.f), FRotator::ZeroRotator, FVector(0.07f, 0.07f, 0.11f));
	Part(Ball, nullptr, FVector(0, 0, 16.f), FRotator::ZeroRotator, FVector(0.17f));
	if (UMaterialInterface* Soft = Load<UMaterialInterface>(TEXT("/Game/Materials/M_Orb.M_Orb")))
		if (UMaterialInstanceDynamic* M = Cage.Last()->CreateDynamicMaterialInstance(0, Soft))
		{
			M->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.42f, 0.76f, 1.f));
			M->SetScalarParameterValue(TEXT("Intensity"), 0.8f);
			M->SetScalarParameterValue(TEXT("Falloff"), 3.f);
		}
	Cage.Last()->SetCastShadow(false);
	for (int32 K = 0; K < 4; ++K)
		Part(Cyl, Iron, FVector(FMath::Cos(K * HALF_PI) * 9.f, FMath::Sin(K * HALF_PI) * 9.f, 16.f), FRotator(0.f, 0.f, 0.f), FVector(0.025f, 0.025f, 0.34f));
	Part(Cyl, Iron, FVector(0, 0, 34.f), FRotator::ZeroRotator, FVector(0.22f, 0.22f, 0.03f));
	Part(Cyl, Iron, FVector(0, 0, 0.f), FRotator::ZeroRotator, FVector(0.22f, 0.22f, 0.03f));
	Light = NewObject<UPointLightComponent>(this);
	Light->SetupAttachment(GetRootComponent());
	Light->SetRelativeLocation(FVector(0, 0, 18.f));
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetIntensity(2.2f);
	Light->SetLightColor(FLinearColor(0.55f, 0.8f, 1.f));   // (the flame's own colour, as the lantern on its bearer; it was warm)
	Light->SetAttenuationRadius(300.f);
	Light->SetCastShadows(false);
	Light->RegisterComponent();
}

void ALGTitheLantern::Break(const FVector& From)
{
	if (IsBroken()) return;
	Super::Break(From);
	for (UStaticMeshComponent* C : Cage)
		if (C) C->SetVisibility(false);
	// the warmth goes home: the light rises and thins out over three seconds
	Rise = 0.f;
	SetActorTickEnabled(true);
	if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>())
	{
		P->Note(TEXT("lantern"));
		ULGMusicSubsystem::Discovery(this, TEXT("lantern freed"));
		if (!Line.IsEmpty()) P->Toast(Line, ULGProgressSubsystem::Amber, 3.6f, Voice);
	}
	if (!Voice.IsEmpty())
		if (USoundBase* V = Load<USoundBase>(*FString::Printf(TEXT("/Game/Audio/Voice/%s.%s"), *Voice, *Voice)))
		{
			UGameplayStatics::PlaySoundAtLocation(this, V, GetActorLocation(), LGAudio::VoiceVolume());
			ULGMusicSubsystem::Voice(this, V);
		}
	if (ALGChapterDirector* D = Director(this))
	{
		// (C2-07: a light with someone to answer it: her words and his, in turn)
		if (!Scene.IsEmpty()) D->RunScene(Scene);
		D->OnLanternFreed();
	}
}

void ALGTitheLantern::Tick(float Dt)
{
	Super::Tick(Dt);
	if (Rise < 0.f || !Light) return;
	Rise += Dt;
	Light->SetRelativeLocation(FVector(0, 0, 18.f + Rise * 120.f));
	Light->SetIntensity(FMath::Max(0.f, 14.f * FMath::Sin(PI * FMath::Min(1.f, Rise / 3.f))));
	if (Rise > 3.f) Light->SetVisibility(false);
}

// ---------------------------------------------------------------- the Bellward Seal
namespace
{
	TAutoConsoleVariable<int32> CVarR37Puzzles(TEXT("lg.R37Puzzles"), 1, TEXT("1.0.29: the Bellward Seal at Chapter I's mountain gate (the wall grows back from its crown; PULL the crown, then FIRE up the taut chain), its hints and its save record; 0 plays the gate as 1.0.28"));
	TAutoConsoleVariable<int32> CVarPuzzleHints(TEXT("lg.PuzzleHints"), 0, TEXT("1.0.29 puzzle hints: 0 standard, 1 late (the automatic timers doubled), 2 off (no automatic hints, no hint button)"));
	TAutoConsoleVariable<int32> CVarGateHintEarly(TEXT("lg.GateHintEarly"), 1, TEXT("1.0.45: the Bellward Seal's help from the start of the gate's stage (the how-to line, the crown ring pulsing, the hint ladder at 20/40/60 s of play, late 40/80/120) and a checkpoint at the gate; 0 as 1.0.44 (help after the wall grows back, no gate checkpoint)"));
	TAutoConsoleVariable<int32> CVarGateHelp(TEXT("lg.GateHelp"), 1, TEXT("1.0.50: the Bellward Seal keeps a FIRE pressed before the chain holds, lights the due button, shows the ring and gives way in the end (LGCore::BellwardSeal::Ways; on Godslayer only the kept FIRE and FIRE ready again as the thorns close). 0 as 1.0.49. Read when the gate's stage begins"));
	TAutoConsoleVariable<int32> CVarGateGoal(TEXT("lg.GateGoal"), 1, TEXT("1.0.50: within 9 m of the ring, outside Mahadev's court, the objective and its marker are the gate's own (needs lg.GateHelp 1)"));
	int32 PuzzleCmdInt(const TCHAR* Key) { int32 V = -1; FParse::Value(LGLaunch::Line(), Key, V); return V; }
	FAutoConsoleCommandWithWorld PuzzleHintCommand(TEXT("lg.PuzzleHint"), TEXT("1.0.29: the hint button's next step at the puzzle in play"),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			// (or the Chapter One puzzle in play, P2-P4)
			ALGBellwardSeal* S = ALGBellwardSeal::Find(World);
			if (S && S->IsActive()) S->TapHint();
			else if (ALGChapterPuzzle* P = ALGChapterPuzzle::FindActive(World)) P->TapHint();
		}));

	// the pieces, in cm from the seal's root on the gate's ground (Scripts/build_chapter1.py: the lintel's beam runs
	// about 4.3-4.9 m up, its posts at +-4.9 m; the path comes from -X, Arin's side)
	const FVector CrownRel(-10.f, 0.f, 470.f);  // the briar knot sits on the lintel (1.8 m wide, 1.2 m tall)
	const FVector RingRel(-110.f, 0.f, 530.f);  // the shackle's ring faces the path, 5.3 m up: out of every jump's reach (a metre before the
	                                            // briar knot's middle, at 65 cm its foremost stems crossed the ring)
	const FVector BellRel(-70.f, 0.f, 345.f);   // the watch bell hangs under the lintel in front of the wall
	const FVector2D VignetteJs(-4.5, -1.0);     // the hanging lantern beside the path (JS metres; 1.0.50: off the last west hut's roof)
	const TCHAR* BellwardId = TEXT("bellward");
}

bool ALGBellwardSeal::On()
{
	static const int32 Cmd = PuzzleCmdInt(TEXT("devR37Puzzles="));
	return Cmd >= 0 ? Cmd != 0 : CVarR37Puzzles.GetValueOnGameThread() != 0;
}

bool ALGBellwardSeal::EarlyHelp()
{
	static const int32 Cmd = PuzzleCmdInt(TEXT("devGateHintEarly="));
	return On() && (Cmd >= 0 ? Cmd != 0 : CVarGateHintEarly.GetValueOnGameThread() != 0);
}

bool ALGBellwardSeal::GateHelp()
{
	static const int32 Cmd = PuzzleCmdInt(TEXT("devGateHelp="));
	return On() && (Cmd >= 0 ? Cmd != 0 : CVarGateHelp.GetValueOnGameThread() != 0);
}

bool ALGBellwardSeal::GateGoal()
{
	static const int32 Cmd = PuzzleCmdInt(TEXT("devGateGoal="));
	return GateHelp() && (Cmd >= 0 ? Cmd != 0 : CVarGateGoal.GetValueOnGameThread() != 0);
}

bool ALGBellwardSeal::Elsewhere(const ALGCharacter* A) const
{
	// Mahadev's sthan lies beside the thorns: in its court, or where its bell, the cow or the bow is offered, every button is the
	// place's, and the gate keeps still
	const ALGGameMode* M = Mode();
	if (!A || A->IsSheathed() || (M && M->MandirOffers())) return true;
	const FVector P = A->GetActorLocation();
	return LGCore::Mandir::Plan::SthanCourt.Has(P.Y / 100.0, -P.X / 100.0);
}

bool ALGBellwardSeal::Goal(const ALGCharacter* Arin, FString& OutLine, FVector& OutAt) const
{
	if (!bGuide || !Arin || !IsActive() || Elsewhere(Arin)) return false;
	if (FVector::Dist2D(Ring(), Arin->GetActorLocation()) > LGCore::BellwardSeal::NearRingM * 100.f) return false;
	const bool bPull = Core.Hold.State == LGCore::TautHold::EState::Free;
	OutLine = bPull ? UTF8_TO_TCHAR(LGCore::BellwardSeal::GoalPull) : UTF8_TO_TCHAR(LGCore::BellwardSeal::GoalFire);
	OutAt = Ring();
	return true;
}

void ALGBellwardSeal::Moment(const TCHAR* Key) const
{
	UE_LOG(LogLastGod, Log, TEXT("Puzzle: Bellward Seal: %s at %.1f s, %.1f s at the gate"), Key, Core.Seconds, Core.AtGate);
	LGEventsRuntime::MomentReached(1, Key);
}

void ALGBellwardSeal::Say(const TCHAR* Line, float Seconds)
{
	ULGProgressSubsystem* Prog = GetWorld()->GetSubsystem<ULGProgressSubsystem>();
	if (!Prog) return;
	Prog->Toasts.RemoveAll([](const ULGProgressSubsystem::FToast& T) { return T.Text == UTF8_TO_TCHAR(LGCore::BellwardSeal::RegrowPull) || T.Text == UTF8_TO_TCHAR(LGCore::BellwardSeal::NowFire); });
	LineLeft = Line ? Seconds : 0.f;
	if (Line) Prog->Toast(Line, ULGProgressSubsystem::Amber, Seconds);
}

ALGBellwardSeal::ALGBellwardSeal()
{
	// after the combo (pre-physics) puts the chains back in the hands and before the Tethers draw (post-update work), so
	// the taut chain this seal holds on the ring is the one drawn
	PrimaryActorTick.TickGroup = TG_PostPhysics;
}

ALGBellwardSeal* ALGBellwardSeal::PlaceAtGate(ALGThornSeal* InWall)
{
	if (!On() || !InWall || !InWall->GetWorld()) return nullptr;
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ALGBellwardSeal* S = InWall->GetWorld()->SpawnActor<ALGBellwardSeal>(InWall->GetActorLocation(), InWall->GetActorRotation(), P);
	if (S)
	{
		S->Id = FName(BellwardId);
		S->Build(InWall);
		UE_LOG(LogLastGod, Log, TEXT("Puzzle: Bellward Seal placed at the gate (%.0f, %.0f, %.0f), ring %.1f m up"), S->GetActorLocation().X, S->GetActorLocation().Y, S->GetActorLocation().Z, RingRel.Z / 100.f);
	}
	return S;
}

ALGBellwardSeal* ALGBellwardSeal::Find(const UWorld* World)
{
	if (!World) return nullptr;
	TActorIterator<ALGBellwardSeal> It(World);
	return It ? *It : nullptr;
}

ALGGameMode* ALGBellwardSeal::Mode() const
{
	return GetWorld() ? GetWorld()->GetAuthGameMode<ALGGameMode>() : nullptr;
}

FVector ALGBellwardSeal::Ring() const
{
	return GetActorTransform().TransformPosition(RingRel);
}

FVector ALGBellwardSeal::Hook() const
{
	return GetActorTransform().TransformPosition(RingRel - FVector(LGCore::IronRing::GateIron, 0.f, LGCore::IronRing::GateR));
}

bool ALGBellwardSeal::IsActive() const
{
	const ALGGameMode* M = Mode();
	return On() && Core.bArmed && !Core.bSolved && M && M->GetStage() == ELGStage::Gate;
}

FString ALGBellwardSeal::PromptText() const
{
	// one order, from the first second, in the button's own word
	if (bGuide)
	{
		const ALGCharacter* A = Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
		return IsActive() && Core.Hold.State == LGCore::TautHold::EState::Free && !Elsewhere(A) ? FString(UTF8_TO_TCHAR(LGCore::BellwardSeal::PullLine)) : FString();
	}
	// hint level 1 points at the reach, never at the fire
	if (IsActive() && Core.Hints.Level >= 1 && !Core.Hold.IsTaut() && !Core.Hold.IsRunning()) return TEXT("Reach the crown · PULL");
	return FString();
}

static TAutoConsoleVariable<int32> CVarGateFlame(TEXT("lg.GateFlame"), 1, TEXT("1.0.50: in the ring on the mountain gate's crown burns a flame (LGCore/LGLivingFire.h) instead of a smooth glowing ball; it leaps where the ball swelled. 0: the ball. Read when the level starts"));

void ALGBellwardSeal::Build(ALGThornSeal* InWall)
{
	Wall = InWall;
	UStaticMesh* Tile = Load<UStaticMesh>(TEXT("/Game/Environment/Forest/SM_ThornSeal.SM_ThornSeal"));
	UStaticMesh* Cyl = Load<UStaticMesh>(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Ball = Load<UStaticMesh>(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UStaticMesh* Cone = Load<UStaticMesh>(TEXT("/Engine/BasicShapes/Cone.Cone"));
	UMaterialInterface* Iron = Load<UMaterialInterface>(TEXT("/Game/Materials/MI_EnvIron.MI_EnvIron"));
	UMaterialInterface* Lamp = Load<UMaterialInterface>(TEXT("/Game/Materials/M_LanternGlow.M_LanternGlow"));
	if (UMaterialInterface* Mat = Load<UMaterialInterface>(TEXT("/Game/Bosses/Materials/MI_ThornSeal.MI_ThornSeal"))) CrownBriar = UMaterialInstanceDynamic::Create(Mat, this);
	// the crown: a dense briar knot on the lintel round a rusted shackle whose open ring faces the path, lit ember orange
	// (the sign, from here on, for "the Tethers can hold this")
	if (Tile) Crown = AddPart(Tile, CrownBriar, CrownRel, FRotator::ZeroRotator, FVector(2.f, 0.3f, 0.4f), false);
	else if (Ball) Crown = AddPart(Ball, CrownBriar, CrownRel + FVector(0, 0, 60.f), FRotator::ZeroRotator, FVector(1.2f, 1.8f, 1.2f), false);
	// (a real ring in its eye on the beam, the sky and the briar seen through it: a full plate here, lit from a hand's
	// width, was a glowing ball from the path)
	Shackle = AddIron(LGCore::IronRing::Gate(), Iron, RingRel);
	const FTransform Xf = GetActorTransform();
	auto On = [&](USceneComponent* To, UStaticMesh* M, UMaterialInterface* Mat, const FVector& Rel, const FVector& Size) { return LGSkin::Fit(To, M, Mat, Xf.TransformPosition(Rel), Xf.GetRotation(), Size); };
	if (Ball) Ember = AddPart(Ball, Lamp, RingRel + FVector(-8.f, 0.f, 0.f), FRotator::ZeroRotator, FVector(0.28f), false);
	if (Ember && CVarGateFlame.GetValueOnGameThread() != 0)
	{
		RingFire = ULGLivingFire::Stand(Base, GetActorTransform().TransformPosition(RingRel - FVector(0.f, 0.f, LGCore::LivingFire::CrownFoot)), LGCore::LivingFire::CrownSize, false);
		if (RingFire) Ember->SetVisibility(false);
	}
	Glow = NewObject<UPointLightComponent>(this);
	Glow->SetupAttachment(Base);
	Glow->SetRelativeLocation(RingRel - FVector(LGCore::IronRing::LightBefore, 0.f, LGCore::IronRing::LightUnder));
	Glow->SetIntensityUnits(ELightUnits::Candelas);
	Glow->SetIntensity(LGCore::IronRing::LightRest);
	Glow->SetLightColor(FLinearColor(1.f, 0.42f, 0.12f));
	Glow->SetAttenuationRadius(380.f);
	Glow->SetCastShadows(false);
	Glow->RegisterComponent();
	// the old mountain-watch bell, strung up in briar under the lintel (the raid's bell's twin)
	if (Cone) Bell = AddPart(Cone, Iron, BellRel, FRotator::ZeroRotator, FVector(1.f, 1.f, 1.1f), false);
	if (Cyl)
	{
		BellLip = AddPart(Cyl, Iron, BellRel - FVector(0, 0, 55.f), FRotator::ZeroRotator, FVector(1.08f, 1.08f, 0.07f), false);
		// a bell's shape: a round shoulder over the cone's point, a second ring for the flare, a clapper, a link to hang by
		if (Bell)
		{
			On(Bell, Ball, Iron, BellRel - FVector(0, 0, 8.f), FVector(70.f, 70.f, 92.f));
			On(Bell, Cyl, Iron, BellRel - FVector(0, 0, 43.f), FVector(100.f, 100.f, 5.f));
			On(Bell, Cyl, Iron, BellRel - FVector(0, 0, 58.f), FVector(4.f, 4.f, 26.f));
			On(Bell, Ball, Iron, BellRel - FVector(0, 0, 70.f), FVector(16.f, 16.f, 18.f));
			On(Bell, LGSkin::Asset<UStaticMesh>(TEXT("/Game/Bosses/SM_ShackleLink")), Iron, BellRel + FVector(0, 0, 68.f), FVector(20.f, 6.f, 30.f));
		}
		Strand = AddPart(Cyl, CrownBriar, BellRel + FVector(0, 0, 75.f), FRotator::ZeroRotator, FVector(0.06f, 0.06f, 0.4f), false);
	}
	// the vignette: a post with an arm, an iron chain hanging from a briar tuft on the arm, an Ashbound lantern at its foot
	const FVector VigWorld = Terrain(GetWorld(), ALGChapterDirector::Js(VignetteJs.X, VignetteJs.Y));
	const FVector V = GetActorTransform().InverseTransformPosition(VigWorld);
	const FVector Out = GetActorTransform().InverseTransformVector(FVector(0.f, 1.f, 0.f)).GetSafeNormal2D() * (VignetteJs.X < 0.0 ? 1.f : -1.f);
	UStaticMesh* Beam = Scan(TEXT("old_wooden_beam_vkbfadf"));
	UMaterialInterface* Bark = ScanMat(TEXT("old_wooden_beam_vkbfadf"));
	if (Beam)
	{
		AddPart(Beam, Bark, V + FVector(0, 0, 160.f), FRotator(90.f, 0.f, 0.f), FVector(1.f), false);
		AddPart(Beam, Bark, V + Out * 88.f + FVector(0, 0, 360.f), FRotator(0.f, Out.Rotation().Yaw, 0.f), FVector(0.4f, 0.8f, 0.8f), false);
	}
	else if (Cyl) AddPart(Cyl, nullptr, V + FVector(0, 0, 180.f), FRotator::ZeroRotator, FVector(0.25f, 0.25f, 3.6f), false);
	const FVector ArmEnd = V + Out * 170.f;
	if (Tile) Tuft = AddPart(Tile, CrownBriar, ArmEnd + FVector(0, 0, 362.f), FRotator::ZeroRotator, FVector(0.5f, 0.08f, 0.14f), false);
	if (Cyl)
		for (int32 K = 0; K < 7; ++K)
			AddPart(Cyl, Iron, ArmEnd + FVector(0, 0, 345.f - K * 20.f), FRotator(0.f, 0.f, K % 2 ? 8.f : -8.f), FVector(0.05f, 0.05f, 0.17f), false);
	if (Ball)
	{
		// (as the Tithe's lanterns: a small flame in a soft halo)
		AddPart(Ball, Lamp, ArmEnd + FVector(0, 0, 200.f), FRotator::ZeroRotator, FVector(0.08f, 0.08f, 0.13f), false);
		if (UMaterialInterface* Soft = Load<UMaterialInterface>(TEXT("/Game/Materials/M_Orb.M_Orb")))
			if (UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Soft, this))
			{
				M->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.42f, 0.76f, 1.f));
				M->SetScalarParameterValue(TEXT("Intensity"), 0.8f);
				M->SetScalarParameterValue(TEXT("Falloff"), 3.f);
				AddPart(Ball, M, ArmEnd + FVector(0, 0, 200.f), FRotator::ZeroRotator, FVector(0.2f), false);
			}
	}
	if (Cyl)
	{
		for (int32 K = 0; K < 4; ++K)
			AddPart(Cyl, Iron, ArmEnd + FVector(FMath::Cos(K * HALF_PI) * 13.f, FMath::Sin(K * HALF_PI) * 13.f, 200.f), FRotator::ZeroRotator, FVector(0.035f, 0.035f, 0.5f), false);
		AddPart(Cyl, Iron, ArmEnd + FVector(0, 0, 226.f), FRotator::ZeroRotator, FVector(0.32f, 0.32f, 0.04f), false);
		AddPart(Cyl, Iron, ArmEnd + FVector(0, 0, 174.f), FRotator::ZeroRotator, FVector(0.32f, 0.32f, 0.04f), false);
	}
	if (Ball)
	{
		Flame = AddPart(Ball, Lamp, ArmEnd + FVector(0, 0, 230.f), FRotator::ZeroRotator, FVector(0.1f), false);
		Flame->SetVisibility(false);
	}
	VigLow = GetActorTransform().TransformPosition(ArmEnd + FVector(0, 0, 230.f));
	VigHigh = GetActorTransform().TransformPosition(ArmEnd + FVector(0, 0, 352.f));
	// (no piece of the seal blocks the lens: the wall's own box does)
	TArray<UStaticMeshComponent*> Parts;
	GetComponents<UStaticMeshComponent>(Parts);
	for (UStaticMeshComponent* C : Parts) C->SetCastShadow(false);
}

void ALGBellwardSeal::Arm()
{
	const LGCore::HintLadder::ESetting Setting = LGCore::HintLadder::Parse(CVarPuzzleHints.GetValueOnGameThread());
	const bool bEarly = EarlyHelp();
	const bool bHelp = GateHelp();
	const LGCore::Help::EFor For = bHelp ? LGHelp::For(this) : LGCore::Help::EFor::None;
	Core.Arm(Setting, bEarly, LGCore::BellwardSeal::WaysFor(For), bHelp);
	bGuide = For != LGCore::Help::EFor::None;
	bRingShown = bNearSaid = false;
	bRingSaid = bFireDue = bPullDue = false;
	LookWait = 1.f;
	LineLeft = SpeechLeft = 0.f;
	SpeechDue = 0;
	PressSeen = FPlatformTime::Seconds();
	LevelShown = 0;
	PullPulse = FlareLeft = 0.f;
	bFacing = false;
	bRingPulse = false;
	// a gate opened in this play of the chapter (a Continue after the solve): open at once, the bell already down
	const ULGSaveSubsystem* S = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
	if (S && S->IsPuzzleSolved(BellwardId))
	{
		UE_LOG(LogLastGod, Log, TEXT("Puzzle: Bellward Seal already solved in this play (save): the gate stays open"));
		ForceSolve(false);
		return;
	}
	// (lg.GateHintEarly): what opens it from the start, not after the wall first
	// grows back: the line (as 1.0.38's regrow line, whatever the hint setting), the crown ring pulsing until the chain
	// catches it, and the ladder's clock running from now (its levels by the setting: Late later, Off none)
	if (bEarly)
	{
		bRingPulse = true;
		if (!bGuide && !bHowToShown)
		{
			bHowToShown = true;
			if (ULGProgressSubsystem* Prog = GetWorld()->GetSubsystem<ULGProgressSubsystem>())
				Prog->Toast(UTF8_TO_TCHAR(LGCore::BellwardSeal::HowTo), ULGProgressSubsystem::Amber, LGCore::BellwardSeal::HowToSeconds);
		}
	}
	UE_LOG(LogLastGod, Log, TEXT("Puzzle: Bellward Seal armed (hints %s%s; help: %s)"), Setting == LGCore::HintLadder::ESetting::Late ? TEXT("late") : Setting == LGCore::HintLadder::ESetting::Off ? TEXT("off") : TEXT("standard"),
		bEarly ? TEXT(", early: the how-to line, the ring pulsing, the ladder from now") : TEXT(""),
		!bHelp ? TEXT("off") : For == LGCore::Help::EFor::Full ? TEXT("early") : For == LGCore::Help::EFor::Late ? TEXT("late") : TEXT("none, an early FIRE is kept"));
}

bool ALGBellwardSeal::Route(UWorld* World, const FVector& From, float Yaw)
{
	if (!On()) return false;
	ALGBellwardSeal* S = Find(World);
	if (!S) return false;
	const ALGGameMode* M = S->Mode();
	if (!S->Core.bArmed && !S->bDone && M && M->GetStage() == ELGStage::Gate) S->Arm();
	// (solved and opening, or open: the gate is the seal's, the plain burn stays out of it)
	if (!S->IsActive()) return true;
	// the wall's nearest point (it is 9.4 m across): beside it at 0.5 m reaches it as 10 m back does
	FVector WallAt = S->Wall.IsValid() ? S->Wall->GetActorLocation() : S->GetActorLocation();
	if (S->Wall.IsValid()) S->Wall->BurnPoint(From, WallAt);
	const FVector D = (WallAt - From) * FVector(1, 1, 0);
	const float Off = D.SizeSquared() < 25.f ? 0.f : FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, D.Rotation().Yaw));
	S->Handle(S->Core.OnFire(LGCore::BurnAim::InReach(static_cast<float>(D.Size()) / 100.f, Off)));
	return true;
}

bool ALGBellwardSeal::Reaches(const ALGCharacter* Arin) const
{
	if (!Arin || !IsActive()) return false;
	const FVector D = (Ring() - Arin->GetActorLocation()) * FVector(1, 1, 0);
	return LGCore::TautHold::InReach(static_cast<float>(D.Size()) / 100.f, FMath::Abs(FMath::FindDeltaAngleDegrees(Arin->GetActorRotation().Yaw, D.Rotation().Yaw)));
}

bool ALGBellwardSeal::TryUse(ALGCharacter* Arin)
{
	if (!Arin || !IsActive()) return false;
	const FVector D = (Ring() - Arin->GetActorLocation()) * FVector(1, 1, 0);
	const float DistM = static_cast<float>(D.Size()) / 100.f;
	const float Off = FMath::Abs(FMath::FindDeltaAngleDegrees(Arin->GetActorRotation().Yaw, D.Rotation().Yaw));
	const bool bWasHeld = Core.Hold.IsTaut() || Core.Hold.IsRunning();
	const LGCore::BellwardSeal::Events E = Core.OnPull(DistM, Off);
	if (E.bTaut)
	{
		// Arin plants his feet facing the crown; FIRE is ready the moment the hold settles
		Holder = Arin;
		HoldAt = Arin->GetActorLocation();
		RollsAt = Arin->GetActionCounts().FindRef(TEXT("roll"));
		Arin->SetActorRotation(FRotator(0.f, D.Rotation().Yaw, 0.f));
		Arin->GetCharacterMovement()->StopMovementImmediately();
		// (the thumb may still be on the stick: that push does not tear the chain loose, and he stands planted)
		const FVector2D Stick = Arin->GetMoveInput();
		Core.Hold.StickAtHook(static_cast<float>(Stick.X), static_cast<float>(Stick.Y));
		Arin->Plant();
		Arin->ResetFireCooldown();
		UE_LOG(LogLastGod, Log, TEXT("Puzzle: Bellward Seal: the chain bites the crown's ring from %.1f m, %.0f degrees off, the stick %s"), DistM, Off, Core.Hold.bOldPush ? TEXT("still pushed") : TEXT("at rest"));
		// hooked from near, the ring is over the top of the picture: the lens looks up the chain to it, as it does when
		// the wall first grows back (FIRE is ready within that look)
		// (LookUpM; with the help on from everywhere the ring is out of the picture, NearRingM)
		if (DistM < (bGuide ? LGCore::BellwardSeal::NearRingM : LGCore::BellwardSeal::LookUpM)) Lift(Ring(), LGCore::BellwardSeal::LookUpSeconds);
	}
	Handle(E);
	return E.Any() || bWasHeld;
}

void ALGBellwardSeal::LetGo()
{
	Handle(Core.OnLetGo());
	if (ALGCharacter* A = Holder.Get())
		if (ULGTetherComponent* T = A->GetTethers(); T && !Core.Hold.IsRunning()) T->SetHead(1, false, Ring());
	if (!Core.Hold.IsRunning()) Holder.Reset();
}

void ALGBellwardSeal::Handle(const LGCore::BellwardSeal::Events& E)
{
	ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>();
	const FVector CrownAt = GetActorTransform().TransformPosition(CrownRel + FVector(0, 0, 60.f));
	if (E.bBurn)
	{
		if (ALGThornSeal* W = Wall.Get()) W->Scorch();
		LGTouch::Buzz(this, 60, 0.5f);
	}
	if (E.bBurn && !E.bByPress) Moment(TEXT("gate_fire"));
	if (E.bEarly) Moment(TEXT("gate_early"));
	if (E.bEarly && bGuide) Say(nullptr, 0.f); // (his FIRE is taken: the line has done its work)
	if (E.bSettled) Moment(TEXT("gate_held"));
	// the thorns are back: so is FIRE (the second tap was dead for 4.5 s, and no word why)
	if (E.bClosed && Core.bKeepsFire)
		if (ALGCharacter* A = Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(this, 0))) A->ResetFireCooldown();
	if (E.bRegrow)
	{
		// the sap-light runs down from the crown through the burnt stalks, with its own sound and a buzz
		if (ALGThornSeal* W = Wall.Get()) W->Regrow(LGCore::BellwardSeal::RegrowSeconds);
		SapT = 0.f;
		SapStep = 0;
		LGAudio::Play(this, CrownAt, { TEXT("thorn_erupt_0"), TEXT("thorn_erupt_1") }, 0.9f, 0.6f);
		LGTouch::Buzz(this, 45, 0.35f);
		if (Core.Hints.Level >= 1) FlareLeft = 1.f;
		// (once: where the problem is, never what to do)
		if (E.bFirstRegrow) Lift(Ring(), bGuide ? LGCore::BellwardSeal::RingLookSeconds : 1.5f);
		// ... and, the first time, what to do: players stood at the wall firing at it (LGCore::BellwardSeal::RegrowHint);
		// the crown ring pulses while the line is up
		if (E.bFirstRegrow)
		{
			ULGProgressSubsystem* Prog = GetWorld()->GetSubsystem<ULGProgressSubsystem>();
			if (Prog && !bGuide) Prog->Toast(UTF8_TO_TCHAR(LGCore::BellwardSeal::RegrowHint), ULGProgressSubsystem::Amber, 6.f);
			// (not while he has pulled already, nor over a spoken hint)
			else if (bGuide && Core.Hold.State == LGCore::TautHold::EState::Free && SpeechLeft <= 0.f)
				Say(UTF8_TO_TCHAR(LGCore::BellwardSeal::RegrowPull), LGCore::BellwardSeal::RegrowPullSeconds);
			else if (bGuide) bPullDue = true;
			HintLeft = LGCore::BellwardSeal::HintSeconds;
		}
	}
	if (E.bTaut)
	{
		// (the ring found, its pulse from the start ends)
		bRingPulse = false;
		LGAudio::Event(this, TEXT("hook_bite"), Ring(), 0.9f, TEXT("crown"));
		LGAudio::Play(this, Ring(), { TEXT("chain_rattle_0"), TEXT("chain_rattle_2") }, 0.9f, 0.6f);
		LGTouch::Buzz(this, 80, 0.6f);
		BuzzClock = 0.5f;
		Moment(TEXT("gate_pull"));
		if (bGuide && SpeechLeft <= 0.f) Say(UTF8_TO_TCHAR(LGCore::BellwardSeal::NowFire), LGCore::BellwardSeal::NowFireSeconds);
		else if (bGuide) bFireDue = true;
	}
	if (E.bHeave)
	{
		// the crown creaks and a few thorns rain down; it stays rooted
		if (FX) FX->Spawn(TEXT("crack"), CrownAt, GetActorRotation(), 0.5f, 0.7f);
		LGAudio::Play(this, CrownAt, { TEXT("amb_wood_creak_1"), TEXT("amb_wood_creak_2") }, 1.f, 0.5f);
		LGTouch::Buzz(this, 60, 0.5f);
	}
	if (E.bDropped)
	{
		if (bGuide) Say(nullptr, 0.f); // (the chain is off: FIRE is no longer the word)
		if (ALGCharacter* A = Holder.Get())
			if (ULGTetherComponent* T = A->GetTethers()) T->SetHead(1, false, Ring());
		Holder.Reset();
		LGAudio::Play(this, Ring(), { TEXT("chain_rattle_3") }, 0.6f, 0.6f);
	}
	if (E.bRun)
	{
		SparkClock = 0.f;
		if (const ALGCharacter* A = Holder.Get()) LGAudio::Play(this, A->GetActorLocation(), { TEXT("fire_surge_0"), TEXT("fire_surge_1") }, 1.f, 0.4f);
		LGTouch::Buzz(this, 120, 0.8f);
		if (E.bClimb)
		{
			// no chain there: the wall has caught, and the fire goes up it from where he stands, the lens after it
			const ALGCharacter* A = Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
			ClimbFrom = GetActorLocation();
			if (A && Wall.IsValid()) Wall->BurnPoint(A->GetActorLocation(), ClimbFrom);
			ClimbFrom += GetActorForwardVector() * -60.f + FVector(0, 0, 60.f);
			LGAudio::Play(this, ClimbFrom, { TEXT("fire_surge_0"), TEXT("fire_surge_1") }, 1.f, 0.4f);
			Lift(Ring(), LGCore::BellwardSeal::ClimbLookSeconds);
		}
		// (a look at the ring that is still on ends before the bell falls, or the bell's own look is refused)
		if (LiftLeft > 0.f) LiftLeft = FMath::Min(LiftLeft, LGCore::BellwardSeal::ClimbLookSeconds);
		if (bGuide) Say(nullptr, 0.f); // (done: no order stands over the opening gate)
		if (E.bByFire) Moment(TEXT("gate_help_fire"));
		if (E.bByChain) Moment(TEXT("gate_help_chain"));
		if (E.bByPress) Moment(TEXT("gate_help_press"));
		UE_LOG(LogLastGod, Log, TEXT("Puzzle: Bellward Seal: the ember runs up %s"), E.bClimb ? TEXT("the wall") : TEXT("the taut chain"));
	}
	if (E.bSolved)
	{
		SolveT = 0.f;
		if (FX) FX->Spawn(TEXT("fury"), CrownAt, GetActorRotation(), 1.f, 0.8f);
		LGAudio::Play(this, CrownAt, { TEXT("impact_fire_0"), TEXT("impact_fire_1"), TEXT("impact_fire_2") }, 1.f, 0.4f);
	}
	for (int32 L = LevelShown + 1; L <= E.Level; ++L)
	{
		UE_LOG(LogLastGod, Log, TEXT("Puzzle: Bellward Seal hint level %d at %.0f s (%d regrowths, %d empty holds)"), L, Core.Hints.Clock, Core.Hints.Regrowths, Core.Hints.EmptyHolds);
		if (L == 1) FlareLeft = 1.f;
		else if (bGuide) SpeechDue = L == 2 && bRingSaid ? SpeechDue : L; // (TickGuide says it: never over a line; the ring's own words once)
		else if (L == 2) SayHint(TEXT("bellward_crown"), TEXT("Up there. My hands can't reach that ring. My chain can."));
		else if (L == 3)
		{
			SayHint(TEXT("bellward_forge"), TEXT("These chains were made in fire. Fire can run up them."));
			VigT = 0.f;
			bVigFull = true;
			VigRepeat = 8.f;
		}
	}
	if (E.Level > LevelShown) LevelShown = E.Level;
}

void ALGBellwardSeal::SayHint(const TCHAR* Scene, const TCHAR* Fallback)
{
	// Arin's own words (the fire does not speak before the altar), on the HUD's line plate through Chapter I's director; a toast when there is none
	ALGGameMode* M = Mode();
	if (ALGChapterDirector* D = M ? M->GetDirector() : nullptr) D->RunScene(Scene);
	else if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>()) P->Toast(Fallback, ULGProgressSubsystem::Amber, 5.f);
}

bool ALGBellwardSeal::TapHint()
{
	if (!IsActive()) return false;
	ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>();
	const int32 Step = Core.Hints.Tap();
	if (Step == 0)
	{
		if (P && Core.Hints.ButtonShown()) P->Toast(TEXT("Keep thinking. Another hint soon."), ULGProgressSubsystem::Amber, 2.5f);
		return false;
	}
	static const TCHAR* Steps[] = { TEXT("Look at what feeds the wall"), TEXT("Your chain can reach it"), TEXT("PULL, then FIRE while the chain holds") };
	if (P) P->Toast(Steps[FMath::Clamp(Step - 1, 0, 2)], ULGProgressSubsystem::Amber, 4.5f);
	if (Step == 1) FlareLeft = 1.5f;
	if (Step == 2) PullPulse = 2.f;
	UE_LOG(LogLastGod, Log, TEXT("Puzzle: Bellward Seal hint button step %d at %.0f s"), Step, Core.Hints.Since);
	return true;
}

void ALGBellwardSeal::SetHighlight(FName Action)
{
	if (HighlightNow == Action && Action.IsNone()) return;
	const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
	ULGTouchWidget* T = Hud ? Hud->GetTouch() : nullptr;
	if (!T) return; // (not up yet: asked again next tick)
	if (HighlightNow == Action && !T->GetHighlight().IsNone()) return; // (lit again if somebody has put it out)
	// (put out only its own light, not one that somebody else has lit since)
	if (!Action.IsNone() || T->GetHighlight() == HighlightNow) T->SetHighlight(Action);
	HighlightNow = Action;
}

bool ALGBellwardSeal::Lift(const FVector& Look, float Seconds)
{
	ALGCharacter* A = Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (!A || !PC || A->IsCinematic() || PC->GetViewTarget() != A) return false;
	if (!LiftCam)
	{
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		LiftCam = GetWorld()->SpawnActor<ACameraActor>(P);
		if (!LiftCam) return false;
		LiftCam->GetCameraComponent()->SetFieldOfView(70.f);
		LiftCam->GetCameraComponent()->bConstrainAspectRatio = false;
	}
	// from behind Arin's shoulder, tilted up at the crown (or the falling bell); control stays with the player
	const FVector Back = (A->GetActorLocation() - Look).GetSafeNormal2D();
	const FVector Eye = A->GetActorLocation() + Back * 260.f + FVector(0.f, 0.f, 150.f);
	LiftCam->SetActorLocationAndRotation(Eye, (Look - Eye).Rotation());
	PC->SetViewTargetWithBlend(LiftCam.Get(), 0.35f);
	LiftLeft = Seconds;
	return true;
}

// (LGCore/LGBellFall.h): the bell and its lip as the rule says, in the seal's own space
static TAutoConsoleVariable<int32> CVarBellDown(TEXT("lg.BellDown"), 1, TEXT("1.0.51: the gate's watch bell comes down onto the ground and lies there, beside the middle of the lane; 0: as 1.0.50, it stops half a metre over the seal's foot, in the air where the lane falls away"));
static void PoseBell(UStaticMeshComponent* Bell, UStaticMeshComponent* Lip, const LGCore::BellFall::Pose& P)
{
	const FRotator Turn(0.f, 0.f, P.Roll);
	const FVector At(BellRel.X - LGCore::BellFall::OutCm * P.Share, LGCore::BellFall::AsideCm * P.Share, P.Z);
	if (Bell) Bell->SetRelativeLocationAndRotation(At, Turn);
	if (Lip) Lip->SetRelativeLocationAndRotation(At + Turn.RotateVector(FVector(0.f, 0.f, -LGCore::BellFall::HalfHighCm)), Turn);
}

// the ground where it will lie, in the seal's own space; false: none (it goes out of sight then, never into the air)
static bool BellGround(const AActor* Seal, const AActor* Wall, float& OutZ)
{
	const FTransform& X = Seal->GetActorTransform();
	const FVector Over = X.TransformPosition(FVector(BellRel.X - LGCore::BellFall::OutCm, LGCore::BellFall::AsideCm, BellRel.Z - 100.f));
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LGBellGround), false, Seal);
	if (Wall) Q.AddIgnoredActor(Wall);
	FHitResult Hit;
	if (!Seal->GetWorld()->LineTraceSingleByObjectType(Hit, Over, Over - FVector(0.f, 0.f, 2500.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q)) return false;
	OutZ = static_cast<float>(X.InverseTransformPosition(Hit.ImpactPoint).Z);
	UE_LOG(LogLastGod, Log, TEXT("Puzzle: the watch bell's ground is %.0f cm from the seal's foot (%s)"), OutZ, *GetNameSafe(Hit.GetActor()));
	return true;
}

void ALGBellwardSeal::ForceSolve(bool bLoud)
{
	if (bDone || SolveT >= 0.f) return;
	if (Core.Hold.IsTaut()) LetGo();
	Core.ForceSolve();
	bQuiet = !bLoud;
	if (bLoud)
	{
		SolveT = 0.f;
		UE_LOG(LogLastGod, Log, TEXT("Puzzle: Bellward Seal forced open"));
		return;
	}
	// open already: the crown burnt out, the bell lying on the path, the wall gone
	if (CrownBriar) CrownBriar->SetScalarParameterValue(TEXT("Burn"), 1.4f);
	if (Crown) Crown->SetRelativeScale3D(Crown->GetRelativeScale3D() * FVector(0.8f, 0.85f, 0.25f));
	if (Strand) Strand->SetVisibility(false);
	float GroundZ = 0.f;
	const bool bLies = CVarBellDown.GetValueOnGameThread() != 0;
	if (bLies && BellGround(this, Wall.Get(), GroundZ)) PoseBell(Bell, BellLip, LGCore::BellFall::Lying(GroundZ));
	else
	{
		if (Bell) Bell->SetRelativeLocationAndRotation(FVector(BellRel.X - 60.f, 30.f, 55.f), FRotator(0.f, 0.f, 70.f));
		if (BellLip) BellLip->SetVisibility(false);
		if (bLies && Bell) Bell->SetVisibility(false);
	}
	if (ALGGameMode* M = Mode()) M->BurnGateSeal();
	Finish();
}

void ALGBellwardSeal::Finish()
{
	if (bDone) return;
	bDone = true;
	SetHighlight(NAME_None);
	ALGGameMode* M = Mode();
	if (!bQuiet && !bLogged)
	{
		bLogged = true;
		const int32 Secs = FMath::RoundToInt(Core.Seconds);
		UE_LOG(LogLastGod, Log, TEXT("Puzzle: Bellward Seal solved in %.1f s, hints shown %d (automatic level %d, hint button steps %d, wrong tries %d, burns %d)%s"),
			Core.Seconds, Core.Hints.Shown(), Core.Hints.Level, Core.Hints.Taps, Core.WrongTries, Core.Burns, Core.Hints.Taps == 0 ? TEXT(" unaided") : TEXT(""));
		if (ULGSaveSubsystem* S = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr)
			S->MarkPuzzle(BellwardId, Secs, Core.Hints.Level, Core.Hints.Taps, M && !M->IsAutomated() && !M->bMenuBackdrop);
		if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>()) P->Note(TEXT("puzzle"));
	}
	if (M && M->GetStage() == ELGStage::Gate) M->BeginStage(ELGStage::Ascent);
}

void ALGBellwardSeal::TickHold(ALGCharacter* A, float Dt)
{
	ALGCharacter* H = Holder.Get();
	if (Core.Hold.IsTaut())
	{
		// it holds until FIRE, DODGE or the stick: no timer
		// (but not the push he ran up with, TautHold::StickLetsGo)
		const FVector2D Stick = H ? H->GetMoveInput() : FVector2D::ZeroVector;
		const bool bStick = H && Core.Hold.StickLetsGo(static_cast<float>(Stick.X), static_cast<float>(Stick.Y));
		const bool bMoved = H && FVector::Dist2D(H->GetActorLocation(), HoldAt) > 80.f;
		const bool bRolled = H && H->GetActionCounts().FindRef(TEXT("roll")) > RollsAt;
		// (nor anything the thumbs do in the second while his FIRE waits for the hold)
		if (!H || H != A || (!Core.bFireWaits && (bStick || bMoved || bRolled)) || H->IsCinematic())
		{
			UE_LOG(LogLastGod, Log, TEXT("Puzzle: Bellward Seal: the chain comes loose after %.2f s (%s)"), Core.Hold.Held, bStick ? TEXT("the stick") : bRolled ? TEXT("a roll") : bMoved ? TEXT("he was moved") : TEXT("a scene"));
			LetGo();
			return;
		}
		H->Plant();
		// the creak and a visible shake down the chain while it settles, then a light rhythmic buzz
		const float Shake = Core.Hold.Shake();
		const float T = static_cast<float>(GetWorld()->GetTimeSeconds());
		const FVector Wobble = FVector(0.f, FMath::Sin(T * 41.f) * 7.f, FMath::Cos(T * 33.f) * 5.f) * Shake;
		if (ULGTetherComponent* Tethers = H->GetTethers()) Tethers->SetHead(1, true, Hook() + Wobble);
		if ((BuzzClock -= Dt) <= 0.f)
		{
			BuzzClock = 0.5f;
			LGTouch::Buzz(this, 22, 0.25f);
			if (Shake > 0.f) LGAudio::Play(this, Ring(), { TEXT("chain_rattle_1") }, 0.5f, 0.8f);
		}
	}
	else if (Core.bClimbing && Core.Hold.IsRunning())
	{
		// the fire on its way up the wall to the crown, with no chain: sparks and a flame that stays, every 0.1 s
		if ((SparkClock -= Dt) > 0.f) return;
		SparkClock = 0.1f;
		const FVector At = FMath::Lerp(ClimbFrom, Ring(), FMath::Clamp(Core.Fire.Front(), 0.f, 1.f));
		if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Spawn(TEXT("crack"), At, FRotator::ZeroRotator, 0.4f, 0.6f);
		ALGBurnFlame::Spawn(GetWorld(), At, 0.8f, 0.9f, nullptr, -1.f, true); // (just there: asked for the ground under it the upper ones hung 60 cm behind the fire's front)
	}
	else if (Core.Hold.IsRunning() && H)
	{
		// the ember climbs the links: a burst of sparks at its front every 0.1 s
		ULGTetherComponent* Tethers = H->GetTethers();
		if (!Tethers) return;
		Tethers->SetHead(1, true, Hook());
		if ((SparkClock -= Dt) > 0.f) return;
		SparkClock = 0.1f;
		TArray<FVector> Pts;
		Tethers->ChainPoints(1, Pts);
		const float F = FMath::Clamp(Core.Fire.Front(), 0.f, 1.f);
		FVector At = FMath::Lerp(H->GetActorLocation() + FVector(0, 0, 110.f), Ring(), F);
		if (Pts.Num() >= 2)
		{
			const float Idx = F * (Pts.Num() - 1);
			const int32 I0 = FMath::Clamp(FMath::FloorToInt(Idx), 0, Pts.Num() - 2);
			At = FMath::Lerp(Pts[I0], Pts[I0 + 1], Idx - I0);
		}
		Tethers->BrandHit(At);
	}
}

void ALGBellwardSeal::TickHints(ALGCharacter* A, float Dt)
{
	if (!A) return;
	// level 1: the PULL button pulses once each time Arin comes to face the crown in reach
	const bool bFace = Reaches(A);
	if (bFace && !bFacing && Core.Hints.Level >= 1) PullPulse = 1.4f;
	bFacing = bFace;
	PullPulse = FMath::Max(0.f, PullPulse - Dt);
	FName Want = NAME_None;
	// the button that is due now glows, from the first second
	if (bGuide)
	{
		if (Elsewhere(A)) {}
		else if (Core.Hold.IsTaut()) { if (!Core.bFireWaits) Want = TEXT("IA_Surge"); }
		else if (bFace && !Core.Hold.IsRunning()) Want = TEXT("IA_Pull");
		SetHighlight(Want);
		return;
	}
	// level 3: while the chain is taut the FIRE button pulses, as the opening's lessons do
	if (Core.Hints.Level >= 3 && Core.Hold.IsTaut()) Want = TEXT("IA_Surge");
	else if (PullPulse > 0.f && !Core.Hold.IsTaut() && !Core.Hold.IsRunning()) Want = TEXT("IA_Pull");
	SetHighlight(Want);
}

void ALGBellwardSeal::TickGuide(ALGCharacter* A, float Dt, bool bPlay, bool bAtGate)
{
	// his presses, the last one of each button: after the gate has given up, the next one opens it
	double Newest = PressSeen;
	if (A)
		for (const TCHAR* Name : { TEXT("IA_Light"), TEXT("IA_Heavy"), TEXT("IA_Surge"), TEXT("IA_Fury"), TEXT("IA_Pull"), TEXT("IA_Tether") })
			if (const double* At = A->GetActionPressedAt().Find(FName(Name))) Newest = FMath::Max(Newest, *At);
	const bool bPressed = Newest > PressSeen;
	PressSeen = Newest;
	if (bAtGate && !bNearSaid) { bNearSaid = true; Moment(TEXT("gate_near")); }
	if (bPressed && bAtGate && Core.PressDue()) Handle(Core.OnPress());
	if (!bGuide || !A) return;
	LineLeft = FMath::Max(0.f, LineLeft - Dt);
	SpeechLeft = FMath::Max(0.f, SpeechLeft - Dt);
	LookWait = FMath::Max(0.f, LookWait - Dt);
	const bool bFree = Core.Hold.State == LGCore::TautHold::EState::Free;
	// the ring is out of the picture from 8 m on: he is shown it once as he comes (and once more when the thorns first grow back)
	if (!bRingShown && bPlay && bFree && LookWait <= 0.f && !Elsewhere(A) && FVector::Dist2D(Ring(), A->GetActorLocation()) <= LGCore::BellwardSeal::NearRingM * 100.f)
	{
		bRingShown = Lift(Ring(), LGCore::BellwardSeal::RingLookSeconds);
		// and he says what he sees while it is in the picture, not at the second hint, when most have gone
		if (bRingShown)
		{
			Moment(TEXT("gate_ring"));
			if (!bRingSaid && SpeechDue == 0) SpeechDue = 2;
		}
	}
	// a spoken hint waits for the line on the screen and for the chain; the later one replaces the earlier
	if (SpeechDue > 0 && bPlay && bAtGate && bFree && LineLeft <= 0.f && SpeechLeft <= 0.f)
	{
		if (SpeechDue == 2)
		{
			SayHint(TEXT("bellward_crown"), TEXT("Up there. My hands can't reach that ring. My chain can."));
			bRingSaid = true;
		}
		else
		{
			SayHint(TEXT("bellward_forge"), TEXT("These chains were made in fire. Fire can run up them."));
			VigT = 0.f;
			bVigFull = true;
			VigRepeat = 8.f;
		}
		SpeechDue = 0;
		SpeechLeft = 5.f;
	}
	// who pulls or burns while he speaks loses no order: it comes when he has done, if it still holds
	if ((bFireDue || bPullDue) && bPlay && SpeechLeft <= 0.f)
	{
		if (Core.Hold.IsTaut() && bFireDue && !Core.bFireWaits) Say(UTF8_TO_TCHAR(LGCore::BellwardSeal::NowFire), LGCore::BellwardSeal::NowFireSeconds);
		else if (bFree && bPullDue) Say(UTF8_TO_TCHAR(LGCore::BellwardSeal::RegrowPull), LGCore::BellwardSeal::RegrowPullSeconds);
		bFireDue = bPullDue = false;
	}
}

void ALGBellwardSeal::TickVignette(ALGCharacter* A, float Dt)
{
	if (!Flame) return;
	// once on the way in from the trial ground: the flame creeps a little way up the chain, the tuft smoulders
	const ALGGameMode* M = Mode();
	if (!bVigSeen && A && M && M->GetStage() == ELGStage::Gate && FVector::Dist2D(A->GetActorLocation(), VigLow) < 900.f && VigT < 0.f)
	{
		bVigSeen = true;
		VigT = 0.f;
		bVigFull = false;
	}
	// from hint level 3, all the way, every 8 s while the puzzle waits
	if (bVigFull && VigT < 0.f && IsActive() && (VigRepeat -= Dt) <= 0.f) { VigT = 0.f; VigRepeat = 8.f; }
	if (VigT < 0.f) return;
	const float Prev = VigT;
	VigT += Dt;
	const float Climb = bVigFull ? 1.4f : 1.2f;
	const float U = FMath::Clamp(VigT / Climb, 0.f, 1.f) * (bVigFull ? 1.f : 0.45f);
	Flame->SetVisibility(VigT < Climb + 0.2f);
	Flame->SetWorldLocation(FMath::Lerp(VigLow, VigHigh, U));
	Flame->SetWorldScale3D(FVector(0.09f + 0.03f * FMath::Sin(VigT * 23.f)));
	ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>();
	if (Prev < Climb && VigT >= Climb && FX)
	{
		if (bVigFull)
		{
			FX->Spawn(TEXT("crack"), VigHigh, FRotator::ZeroRotator, 0.6f, 0.6f);
			if (Tuft) Tuft->SetVisibility(false);
			LGAudio::Play(this, VigHigh, { TEXT("burst") }, 0.6f, 0.6f);
		}
		else FX->Spawn(TEXT("crack"), VigHigh, FRotator::ZeroRotator, 0.2f, 0.35f);
	}
	// (the tuft grows back)
	if (bVigFull && VigT > 3.f && Tuft) Tuft->SetVisibility(true);
	if (VigT > (bVigFull ? 3.2f : 1.6f)) { VigT = -1.f; Flame->SetVisibility(false); }
}

void ALGBellwardSeal::TickSolve(float Dt)
{
	if (SolveT < 0.f) return;
	const float Prev = SolveT;
	SolveT += Dt;
	// the crown catches, then fire pours down through the whole wall with no regrowth
	if (CrownBriar) CrownBriar->SetScalarParameterValue(TEXT("Burn"), FMath::Clamp(SolveT / 0.5f, 0.f, 1.f) * 1.4f);
	// (lg.Fire): and the crown's flames are seen, along its whole width
	if (Crown && Prev <= 0.f && LGFlames::On())
		for (const float Side : { -0.32f, 0.f, 0.32f })
			LGFlames::Light(this, nullptr, NAME_None, Crown->Bounds.Origin + GetActorRightVector() * (Side * 2.0 * FVector2D(Crown->Bounds.BoxExtent).GetMax()) - FVector(0.f, 0.f, Crown->Bounds.BoxExtent.Z), static_cast<float>(GetActorRotation().Yaw), LGCore::Flames::Wall(1.f, 1.5f, LGFlames::Low(), 7 + static_cast<int32>(Side * 10.f)), 1.f, 1.3f, 0.5f);
	if (Crown && SolveT > 0.5f)
	{
		const float K = 1.f - 0.75f * FMath::Clamp((SolveT - 0.5f) / 1.f, 0.f, 1.f);
		Crown->SetRelativeScale3D(FVector(2.f * (0.8f + 0.2f * K), 0.3f * (0.85f + 0.15f * K), 0.4f * K));
	}
	if (Prev < 0.3f && SolveT >= 0.3f)
		if (ALGCharacter* A = Holder.Get())
		{
			if (ULGTetherComponent* T = A->GetTethers()) T->SetHead(1, false, Ring());
			Holder.Reset();
		}
	if (Prev < 0.5f && SolveT >= 0.5f)
	{
		if (ALGGameMode* M = Mode()) M->BurnGateSeal();
		// the briar holding the bell burns through: it drops onto the path stones (a 2 s lift to watch it fall)
		if (Strand) Strand->SetVisibility(false);
		BellT = 0.f;
		BellZ0 = BellRel.Z;
		BellFloor = 55.f;
		bBellLies = CVarBellDown.GetValueOnGameThread() != 0 && BellGround(this, Wall.Get(), BellFloor);
		if (Bell) Lift(Bell->GetComponentLocation() - FVector(0, 0, 150.f), 2.f);
	}
	if (BellT >= 0.f && Bell)
	{
		BellT += Dt;
		const float Z = BellZ0 - 0.5f * 980.f * BellT * BellT;
		const LGCore::BellFall::Pose Falls = LGCore::BellFall::At(BellT, BellZ0, BellFloor);
		if (bBellLies ? Falls.bDown : Z <= BellFloor)
		{
			if (bBellLies) PoseBell(Bell, BellLip, Falls);
			else
			{
				Bell->SetRelativeLocationAndRotation(FVector(BellRel.X, BellRel.Y, BellFloor), FRotator(0.f, 0.f, 9.f));
				if (BellLip) BellLip->SetRelativeLocationAndRotation(FVector(BellRel.X, BellRel.Y, BellFloor - 55.f), FRotator(0.f, 0.f, 9.f));
			}
			BellT = -1.f;
			const FVector At = Bell->GetComponentLocation();
			// it rings out across the valley: the clang, a heavy buzz, and snow shaken off the arch for muted play
			LGAudio::Play(this, At, { TEXT("clank_0"), TEXT("clank_1") }, 1.f, 0.f);
			LGAudio::Play(this, At, { TEXT("slam") }, 0.8f, 0.f);
			LGTouch::Buzz(this, 150, 0.9f);
			if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>())
			{
				FX->Spawn(TEXT("crack"), At, FRotator::ZeroRotator, 0.8f, 1.f);
				FX->Spawn(TEXT("crack"), GetActorTransform().TransformPosition(CrownRel + FVector(0, -300.f, 20.f)), FRotator::ZeroRotator, 0.4f, 0.8f);
				FX->Spawn(TEXT("crack"), GetActorTransform().TransformPosition(CrownRel + FVector(0, 300.f, 20.f)), FRotator::ZeroRotator, 0.4f, 0.8f);
			}
			ULGMusicSubsystem::Discovery(this, TEXT("the bell rings"));
		}
		else if (bBellLies) PoseBell(Bell, BellLip, Falls);
		else
		{
			Bell->SetRelativeLocation(FVector(BellRel.X, BellRel.Y, Z));
			if (BellLip) BellLip->SetRelativeLocation(FVector(BellRel.X, BellRel.Y, Z - 55.f));
		}
	}
	if (SolveT >= 1.6f && !bDone) Finish();
	if (SolveT > 3.f && BellT < 0.f) SolveT = -2.f;
}

void ALGBellwardSeal::Tick(float Dt)
{
	Super::Tick(Dt);
	ALGGameMode* M = Mode();
	if (!M || !On())
	{
		SetHighlight(NAME_None);
		return;
	}
	ALGCharacter* A = Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	const ELGStage St = M->GetStage();
	if (bDone && St == ELGStage::Gate && SolveT < 0.f)
	{
		// (back at the gate after a defeat replayed the trial: it is still open)
		M->BeginStage(ELGStage::Ascent);
	}
	else if (!Core.bArmed && !bDone)
	{
		if (St == ELGStage::Gate) Arm();
		// a checkpoint past the gate (the boss): open, the bell down
		else if (St > ELGStage::Gate && St != ELGStage::Directed) ForceSolve(false);
	}
	else if (Core.bArmed && !Core.bSolved && St != ELGStage::Gate)
	{
		// left half done (a defeat, a stage jump): back to its start, the ladder too
		if (Core.Hold.IsTaut()) LetGo();
		Core.bArmed = false;
		SetHighlight(NAME_None);
	}
	if (IsActive())
	{
		// the difficulty may be changed in the pause menu while he stands here; what he has done and his time here stay
		const LGCore::Help::EFor ForNow = Core.bKeepsFire ? LGHelp::For(this) : LGCore::Help::EFor::None; // (bKeepsFire: lg.GateHelp, as Arm read it)
		Core.Way = LGCore::BellwardSeal::WaysFor(ForNow);
		bGuide = ForNow != LGCore::Help::EFor::None;
		// the hint clock counts active play only: not in the pause menu (no tick), a cutscene or the stone's menu
		const bool bPlay = A && !A->IsCinematic() && !A->IsMenuOpen() && !(M->GetDirector() && M->GetDirector()->InCutscene());
		// (and the gate's own clock only while he is at it: within FIRE's reach of the wall, outside Mahadev's court)
		FVector WallAt = GetActorLocation();
		if (A && Wall.IsValid()) Wall->BurnPoint(A->GetActorLocation(), WallAt);
		const bool bAtGate = bPlay && !Elsewhere(A) && FVector::Dist2D(WallAt, A->GetActorLocation()) <= LGCore::BellwardSeal::FireReachM * 100.f;
		TickGuide(A, Dt, bPlay, bAtGate);
		TickHold(A, Dt);
		Handle(Core.Tick(Dt, bPlay, bAtGate));
		if (IsActive()) TickHints(A, Dt);
	}
	else if (Core.Hold.IsRunning() || SolveT >= 0.f) TickHold(A, Dt);
	TickSolve(Dt);
	TickVignette(A, Dt);
	// the ring's ember: brighter as the hold goes on, a 1 s flare at each regrowth from hint level 1
	FlareLeft = FMath::Max(0.f, FlareLeft - Dt);
	// (the hint's pulse on the crown ring: the ring's glow and ember swell and ease twice a second; 1.0.45: from the puzzle's
	// start too, while it is in play and the chain has not caught the ring)
	if (bRingPulse && !IsActive()) bRingPulse = false;
	if (HintLeft > 0.f || bRingPulse)
	{
		HintLeft = FMath::Max(0.f, HintLeft - Dt);
		FlareLeft = FMath::Max(FlareLeft, 0.35f + 0.35f * FMath::Sin(GetWorld()->GetTimeSeconds() * 4.f * PI));
	}
	if (Glow) Glow->SetIntensity(bDone || Core.bSolved ? 0.f : LGCore::IronRing::LightRest + LGCore::IronRing::LightHeat * Core.Hold.CuffHeat() + LGCore::IronRing::LightFlare * FlareLeft);
	if (Ember) Ember->SetRelativeScale3D(FVector(bDone || Core.bSolved ? 0.001f : 0.28f * (1.f + 0.6f * FlareLeft + 0.2f * Core.Hold.CuffHeat())));
	if (RingFire) RingFire->Burn(bDone || Core.bSolved ? 0.0 : LGCore::LivingFire::CrownBurn(FlareLeft, Core.Hold.CuffHeat()));
	// the sap-light running down from the crown at a regrowth
	if (SapT >= 0.f)
	{
		SapT += Dt;
		while (SapStep < 5 && SapT >= SapStep * 0.1f)
		{
			const FVector From = GetActorTransform().TransformPosition(CrownRel + FVector(0, 0, 40.f)), To = GetActorTransform().TransformPosition(FVector(0, 0, 150.f));
			if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Spawn(TEXT("crack"), FMath::Lerp(From, To, SapStep / 4.f), FRotator::ZeroRotator, 0.3f, 0.5f);
			++SapStep;
		}
		if (SapStep >= 5) SapT = -1.f;
	}
	// the camera lift ends: back to Arin's own lens
	if (LiftLeft > 0.f && (LiftLeft -= Dt) <= 0.f)
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0); PC && A && PC->GetViewTarget() == LiftCam.Get()) PC->SetViewTargetWithBlend(A, 0.35f);
}

void ALGBellwardSeal::EndPlay(const EEndPlayReason::Type Reason)
{
	SetHighlight(NAME_None);
	if (LiftCam)
	{
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0); PC && PC->GetViewTarget() == LiftCam.Get())
			if (APawn* P = PC->GetPawn()) PC->SetViewTarget(P);
		LiftCam->Destroy();
		LiftCam = nullptr;
	}
	Super::EndPlay(Reason);
}
