// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGPlayBounds.h"
#include "LGLaterOpen.h"
#include "LGSkin.h"
#include "LGSolid.h"

#include "LastGod.h"
#include "LGCharacter.h"
#include "LGEnemy.h"
#include "LGGameMode.h"
#include "LGTypes.h"

#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	FVector2D ToJs(const FVector& W) { return FVector2D(W.Y / 100.0, -W.X / 100.0); }

	// the nearest point to P on segment AB
	FVector2D ClosestOnSegment(const FVector2D& P, const FVector2D& A, const FVector2D& B)
	{
		const FVector2D AB = B - A;
		const double L2 = AB.SizeSquared();
		const double T = L2 > 1e-9 ? FMath::Clamp(FVector2D::DotProduct(P - A, AB) / L2, 0.0, 1.0) : 0.0;
		return A + AB * T;
	}

	bool InPolygon(const TArray<FVector2D>& Poly, const FVector2D& P)
	{
		bool bIn = false;
		for (int32 I = 0, J = Poly.Num() - 1; I < Poly.Num(); J = I++)
		{
			const FVector2D& A = Poly[I];
			const FVector2D& B = Poly[J];
			if ((A.Y > P.Y) != (B.Y > P.Y) && P.X < (B.X - A.X) * (P.Y - A.Y) / (B.Y - A.Y) + A.X) bIn = !bIn;
		}
		return bIn;
	}

	// the areas as the walls' rule reads them (LGCore/LGPlayWalls.h)
	std::vector<LGCore::PlayWalls::FPoly> ForWalls(const TArray<TArray<FVector2D>>& Areas)
	{
		std::vector<LGCore::PlayWalls::FPoly> Out;
		for (const TArray<FVector2D>& Poly : Areas)
		{
			Out.emplace_back();
			for (const FVector2D& P : Poly) Out.back().push_back({ P.X, P.Y });
		}
		return Out;
	}
}

ALGPlayBounds::ALGPlayBounds()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetActorHiddenInGame(true);
}

ALGPlayBounds* ALGPlayBounds::Get(const UWorld* World)
{
	if (!World) return nullptr;
	TActorIterator<ALGPlayBounds> It(const_cast<UWorld*>(World));
	return It ? *It : nullptr;
}

void ALGPlayBounds::SetStandIn(const TArray<FVector2D>& Poly)
{
	if (Poly.Num() < 3) return;
	if (!bStandIn) MapAreas = Areas;
	bStandIn = true;
	Areas.Reset();
	Areas.Add(Poly);
	UE_LOG(LogLastGod, Log, TEXT("Play bounds: a place of its own stands in for the map's area (%d corners)"), Poly.Num());
}

void ALGPlayBounds::Regrow(int32 Area, const TArray<FVector2D>& Poly)
{
	if (bStandIn || !Areas.IsValidIndex(Area) || Poly.Num() < 3) return;
	Areas[Area] = Poly;
	for (UBoxComponent* B : WallBoxes)
		if (IsValid(B)) B->DestroyComponent();
	WallBoxes.Reset();
	Walls = 0;
	const std::vector<LGCore::PlayWalls::FPoly> All = ForWalls(Areas);
	for (int32 K = 0; K < Areas.Num(); ++K)
	{
		const TArray<FVector2D>& P = Areas[K];
		for (int32 I = 0, J = P.Num() - 1; I < P.Num(); J = I++)
		{
			const FVector2D A = P[J], B = P[I];
			const int32 N = LGCore::PlayWalls::Pieces({ A.X, A.Y }, { B.X, B.Y });
			for (int32 S = 0; S < N; ++S) AddWalls(All, K, A + (B - A) * (double(S) / N), A + (B - A) * (double(S + 1) / N));
		}
	}
	UE_LOG(LogLastGod, Log, TEXT("Play bounds: area %d grown to %d corners, %d wall pieces laid again"), Area, Poly.Num(), Walls);
}

void ALGPlayBounds::ClearStandIn()
{
	if (!bStandIn) return;
	Areas = MapAreas;
	MapAreas.Reset();
	bStandIn = false;
	UE_LOG(LogLastGod, Log, TEXT("Play bounds: the map's own area again (%d areas)"), Areas.Num());
}

bool ALGPlayBounds::InsideAny(const FVector2D& P, int32 Skip) const
{
	for (int32 I = 0; I < Areas.Num(); ++I)
		if (I != Skip && InPolygon(Areas[I], P)) return true;
	return false;
}

float ALGPlayBounds::OutsideBy(const FVector& World) const
{
	if (Areas.Num() == 0) return 0.f;
	const FVector2D P = ToJs(World);
	if (InsideAny(P)) return 0.f;
	double Best = 1e18;
	for (const TArray<FVector2D>& Poly : Areas)
		for (int32 I = 0, J = Poly.Num() - 1; I < Poly.Num(); J = I++)
			Best = FMath::Min(Best, FVector2D::Distance(P, ClosestOnSegment(P, Poly[J], Poly[I])));
	return static_cast<float>(Best);
}

FVector ALGPlayBounds::NearestInside(const FVector& World, float Inset) const
{
	const FVector2D P = ToJs(World);
	FVector2D Best = P, BestDir = FVector2D::ZeroVector;
	double BestD = 1e18;
	for (int32 K = 0; K < Areas.Num(); ++K)
	{
		const TArray<FVector2D>& Poly = Areas[K];
		for (int32 I = 0, J = Poly.Num() - 1; I < Poly.Num(); J = I++)
		{
			const FVector2D C = ClosestOnSegment(P, Poly[J], Poly[I]);
			const double D = FVector2D::Distance(P, C);
			if (D < BestD)
			{
				BestD = D;
				Best = C;
				// inward: the edge's normal toward the polygon's inside
				const FVector2D E = (Poly[I] - Poly[J]).GetSafeNormal();
				FVector2D N(-E.Y, E.X);
				if (!InPolygon(Poly, C + N * 0.05)) N = -N;
				BestDir = N;
			}
		}
	}
	const FVector2D In = Best + BestDir * Inset;
	return FVector(-In.Y * 100.0, In.X * 100.0, World.Z);
}

float ALGPlayBounds::GroundZ(const FVector2D& Js, float Fallback) const
{
	const FVector At(-Js.Y * 100.0, Js.X * 100.0, 0.0);
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LGBoundsGround), false, this);
	if (GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 20000.f), At - FVector(0, 0, 20000.f), ECC_WorldStatic, Q)) return static_cast<float>(Hit.ImpactPoint.Z);
	return Fallback;
}

bool ALGPlayBounds::Build()
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / TEXT("Data/Bounds.json")))) return false;
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) return false;
	const TSharedPtr<FJsonObject>* Maps = nullptr;
	const TSharedPtr<FJsonObject>* Map = nullptr;
	FString Name = GetWorld()->GetMapName();
	Name.RemoveFromStart(GetWorld()->StreamingLevelsPrefix);
	if (!Root->TryGetObjectField(TEXT("maps"), Maps) || !(*Maps)->TryGetObjectField(Name, Map)) return false;
	(*Map)->TryGetNumberField(TEXT("killY"), KillY);
	const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
	if ((*Map)->TryGetArrayField(TEXT("areas"), Arr))
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			TArray<FVector2D>& Poly = Areas.AddDefaulted_GetRef();
			for (const TSharedPtr<FJsonValue>& Pt : V->AsArray())
			{
				const TArray<TSharedPtr<FJsonValue>>& XZ = Pt->AsArray();
				if (XZ.Num() >= 2) Poly.Add(FVector2D(XZ[0]->AsNumber(), XZ[1]->AsNumber()));
			}
			if (Poly.Num() < 3) Areas.Pop();
		}
	if ((*Map)->TryGetArrayField(TEXT("dress"), Arr))
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			if (!O) continue;
			FDressing D;
			D.Kind = O->GetStringField(TEXT("kind"));
			D.Box = FBox2D(FVector2D(O->GetNumberField(TEXT("x0")), O->GetNumberField(TEXT("z0"))), FVector2D(O->GetNumberField(TEXT("x1")), O->GetNumberField(TEXT("z1"))));
			Dressings.Add(D);
		}
	// walls along every edge of the union, in pieces of at most 4 m (what of a piece is inside another area is an inner seam)
	const std::vector<LGCore::PlayWalls::FPoly> All = ForWalls(Areas);
	FRandomStream Rng(9119);
	for (int32 K = 0; K < Areas.Num(); ++K)
	{
		const TArray<FVector2D>& Poly = Areas[K];
		for (int32 I = 0, J = Poly.Num() - 1; I < Poly.Num(); J = I++)
		{
			const FVector2D A = Poly[J], B = Poly[I];
			const int32 N = LGCore::PlayWalls::Pieces({ A.X, A.Y }, { B.X, B.Y });
			for (int32 S = 0; S < N; ++S)
			{
				const FVector2D P0 = A + (B - A) * (double(S) / N), P1 = A + (B - A) * (double(S + 1) / N);
				AddWalls(All, K, P0, P1);
				if (InsideAny((P0 + P1) * 0.5, K)) continue; // (the barrier props stand as they stood, by the whole piece)
				for (const FDressing& D : Dressings)
					if (D.Box.IsInside((P0 + P1) * 0.5)) { Dress(P0, P1, D.Kind, Rng); break; }
			}
		}
	}
	UE_LOG(LogLastGod, Log, TEXT("Play bounds %s: %d areas, %d wall pieces, %d barrier props (%d left out: inside a play area), kill height %s"), *Name, Areas.Num(), Walls, Props, PropsSkipped,
		KillY > -1e8 ? *FString::Printf(TEXT("%.0f m"), KillY) : TEXT("(the chapter's)"));
	return Areas.Num() > 0;
}

void ALGPlayBounds::AddWalls(const std::vector<LGCore::PlayWalls::FPoly>& All, int32 Area, const FVector2D& A, const FVector2D& B)
{
	std::vector<LGCore::PlayWalls::FPiece> Laid;
	LGCore::PlayWalls::Lay(All, static_cast<size_t>(Area), { A.X, A.Y }, { B.X, B.Y }, Laid);
	for (const LGCore::PlayWalls::FPiece& P : Laid) AddWall(FVector2D(P.A.X, P.A.Y), FVector2D(P.B.X, P.B.Y), P.PastA, P.PastB);
}

void ALGPlayBounds::AddWall(const FVector2D& A, const FVector2D& B, float PastA, float PastB)
{
	const FVector2D Mid = (A + B) * 0.5;
	const float Z0 = GroundZ(A, 0.f), Z1 = GroundZ(B, Z0), Zm = GroundZ(Mid, Z0);
	const float Lo = FMath::Min3(Z0, Z1, Zm) - 4500.f, Hi = FMath::Max3(Z0, Z1, Zm) + 2500.f; // down past a chasm floor, up over a double jump and a glide
	const FVector WA(-A.Y * 100.0, A.X * 100.0, 0.0), WB(-B.Y * 100.0, B.X * 100.0, 0.0);
	const FVector Along = (WB - WA), Shift = Along.GetSafeNormal() * ((PastB - PastA) * 0.5);
	UBoxComponent* Box = NewObject<UBoxComponent>(this);
	Box->SetupAttachment(RootComponent);
	Box->SetBoxExtent(FVector(Along.Size() * 0.5f + (PastA + PastB) * 0.5f, LGCore::PlayWalls::HalfThickCm, (Hi - Lo) * 0.5f), false);
	Box->SetWorldLocationAndRotation(FVector((WA.X + WB.X) * 0.5, (WA.Y + WB.Y) * 0.5, (Lo + Hi) * 0.5) + Shift, Along.Rotation());
	Box->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Box->SetCollisionObjectType(ECC_WorldStatic);
	Box->SetCollisionResponseToAllChannels(ECR_Ignore);
	Box->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	// and the lens (it went into the briars and rockfalls past the wall, Arin hidden for ~6 s)
	Box->SetCollisionResponseToChannel(ECC_Camera, ECR_Block);
	Box->SetCanEverAffectNavigation(false);
	Box->SetGenerateOverlapEvents(false);
	Box->SetHiddenInGame(true);
	Box->RegisterComponent();
	WallBoxes.Add(Box);
	++Walls;
}

void ALGPlayBounds::Dress(const FVector2D& A, const FVector2D& B, const FString& Kind, FRandomStream& Rng)
{
	// a barrier the eye reads as the world's edge, standing just outside the wall
	const FVector2D Mid = (A + B) * 0.5, E = (B - A).GetSafeNormal();
	FVector2D Out(-E.Y, E.X);
	if (InsideAny(Mid + Out * 0.3)) Out = -Out;
	struct FPick { const TCHAR* Mesh; const TCHAR* Mat; float H0, H1, Back; bool bLie; };
	TArray<FPick> Picks;
	if (Kind == TEXT("briar"))
	{
		// 2.2 m out, not 1.2 (less 0.4 of jitter): the tiles' arcs reach about a metre either side of their line, so
		// the near ones stood inside the wall and Arin and the lens walked into the briars on the phone
		Picks.Add({ TEXT("/Game/Environment/Forest/SM_ThornSeal.SM_ThornSeal"), TEXT("/Game/Bosses/Materials/MI_ThornSeal.MI_ThornSeal"), 3.2f, 5.0f, 2.2f, false });
		if (Rng.FRand() < 0.3f) Picks.Add({ TEXT("/Game/Environment/Forest/SM_BurnedPine_B.SM_BurnedPine_B"), TEXT("/Game/Materials/Forest/MI_BurnedPine_Trunk.MI_BurnedPine_Trunk"), 0.f, 0.f, 3.f, true });
	}
	else // rockfall
	{
		Picks.Add({ Rng.FRand() < 0.5f ? TEXT("/Game/Environment/Megascans/rocky_snow_pile_xfwgbg0qx/SM_rocky_snow_pile_xfwgbg0qx.SM_rocky_snow_pile_xfwgbg0qx") : TEXT("/Game/Environment/Megascans/rocky_snow_pile_vcytca0fa/SM_rocky_snow_pile_vcytca0fa.SM_rocky_snow_pile_vcytca0fa"), nullptr, 2.4f, 3.6f, 1.6f, false });
		if (Rng.FRand() < 0.55f) Picks.Add({ TEXT("/Game/Environment/Megascans/massive_tundra_rock_formation_wd4icipcb/SM_massive_tundra_rock_formation_wd4icipcb.SM_massive_tundra_rock_formation_wd4icipcb"), nullptr, 5.5f, 9.0f, 4.5f, false });
	}
	const float EdgeYaw = FMath::RadiansToDegrees(FMath::Atan2(B.X - A.X, -(B.Y - A.Y)));
	for (const FPick& P : Picks)
	{
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, P.Mesh, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Mesh) continue;
		const float Jitter = Rng.FRandRange(P.Mat && !P.bLie ? 0.f : -0.4f, 0.8f), Slide = Rng.FRandRange(-1.f, 1.f);
		const FBox MB = Mesh->GetBoundingBox();
		const float MeshH = FMath::Max(1.f, static_cast<float>(MB.Max.Z - MB.Min.Z));
		FRotator R(0.f, Rng.FRandRange(0.f, 360.f), 0.f);
		UMaterialInterface* Over = nullptr;   // (in place of P.Mat)
		FVector Scale(Rng.FRandRange(P.H0, P.H1) * 100.f / MeshH);
		// a free-turned rock stands out by its own half-width (a 9 m formation 4.5 m out overhung the play area)
		const float HalfW = !P.Mat && !P.bLie ? 0.5f * static_cast<float>(FMath::Max(MB.Max.X - MB.Min.X, MB.Max.Y - MB.Min.Y)) * static_cast<float>(Scale.Z) / 100.f : 0.f;
		const FVector2D At = Mid + Out * (FMath::Max(P.Back, HalfW + 0.3f) + Jitter) + E * Slide;
		if (P.Mat && !P.bLie)
		{
			// a briar tile at its own length and depth along the wall, grown 3-5 m tall
			R.Yaw = EdgeYaw + (Rng.FRand() < 0.5f ? 180.f : 0.f) + Rng.FRandRange(-14.f, 14.f);
			Scale = FVector(Rng.FRandRange(1.0f, 1.3f), Rng.FRandRange(1.0f, 1.25f), Scale.Z);
		}
		if (P.bLie) { R = FRotator(Rng.FRandRange(84.f, 89.f), EdgeYaw + Rng.FRandRange(-30.f, 30.f), 0.f); Scale = FVector(Rng.FRandRange(0.8f, 1.1f)); }
		// Chapter III's fence was one tile at one height the whole way round: each its own height, and every fifth a
		// burned trunk lying in the gap. By a number of the place, not of the stream: what stands where stays as it was
		if (P.Mat && !P.bLie && GetWorld()->GetMapName().Contains(TEXT("Chapter3")))
		{
			const uint32 Own = GetTypeHash(FIntPoint(FMath::RoundToInt32(At.X * 10.0), FMath::RoundToInt32(At.Y * 10.0)));
			const float U = static_cast<float>(Own % 1000u) / 999.f;
			UStaticMesh* Trunk = (Own / 1000u) % 5u == 0u ? LGSkin::Prop(TEXT("dead_tree_trunk_02")) : nullptr;
			UMaterialInterface* Char = Trunk ? LGSkin::Mat(TEXT("/Game/Materials/Forest/MI_Charred_dead_tree_trunk_02")) : nullptr;
			if (Trunk && Char) { Mesh = Trunk; Over = Char; R = FRotator(6.f + 12.f * U, EdgeYaw + (U < 0.5f ? 12.f : 168.f), 0.f); Scale = FVector(1.5f + 0.4f * U, 1.2f, 1.2f); }
			else Scale.Z *= 0.6f + U;
		}
		const float S = static_cast<float>(Scale.Z);
		const float Z = P.bLie ? GroundZ(At, 0.f) + 25.f : GroundZ(At, 0.f) - static_cast<float>(Mesh->GetBoundingBox().Min.Z) * S - 0.12f * (Over ? 60.f : MeshH) * S; // sunk 12% into the snow
		// 1.0.39: never inside a play area. Out of one area's edge can be into the next one's (where two areas meet,
		// past the seam); a barrier there was only drawn while it had no collision, and solid it closed the story's way
		// on (the chapter bot stopped at Chapter 4's second gap, the Kessa court, the Undernight hall, the dawn's
		// huts).
		{
			const float Ring = FMath::Max(1.f, HalfW * 0.7f);
			bool bIn = InsideAny(At);
			for (int32 K = 0; K < 8 && !bIn; ++K) bIn = InsideAny(At + FVector2D(FMath::Cos(K * UE_PI / 4.0), FMath::Sin(K * UE_PI / 4.0)) * Ring);
			if (bIn) { ++PropsSkipped; continue; }
		}
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AStaticMeshActor* Prop = GetWorld()->SpawnActor<AStaticMeshActor>(FVector(-At.Y * 100.0, At.X * 100.0, Z), R, SP);
		if (!Prop) continue;
		Prop->Tags.Add(PropTag());
		UStaticMeshComponent* C = Prop->GetStaticMeshComponent();
		C->SetMobility(EComponentMobility::Movable);
		C->SetStaticMesh(Mesh);
		C->SetWorldScale3D(Scale);
		if (P.Mat)
			if (UMaterialInterface* M = Over ? Over : LoadObject<UMaterialInterface>(nullptr, P.Mat, nullptr, LOAD_NoWarn | LOAD_Quiet))
				for (int32 I = 0; I < C->GetNumMaterials(); ++I) C->SetMaterial(I, M);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		// (the Rimegorge sweep: four of these rocks let a body 3-6 m in): its collision now, the frame it stands.
		// Left for the camera guard's pass a frame later, a scene that opens on the first frame (LS_C2_Gorge) gave the
		// rocks round it a lens-only body first; the guard's pass skips a prop that has one, and the scene's end took
		// it away again, so the rocks by the opening scene never stopped anything
		LGSolid::SolidifyProp(C);
		C->SetCastShadow(true);
		++Props;
	}
}

void ALGPlayBounds::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Areas.Num() == 0) return;
	FallCooldown = FMath::Max(0.f, FallCooldown - DeltaSeconds);
	ALGGameMode* Mode = GetWorld()->GetAuthGameMode<ALGGameMode>();
	ALGCharacter* A = Mode ? Mode->GetArin() : nullptr;
	if (A && FallCooldown <= 0.f && KillY > -1e8 && A->GetActorLocation().Z < KillY * 100.0)
	{
		FallCooldown = 5.f;
		// back on his last ground when he has one (a fall is not the checkpoint again)
		// (in play his death, the lens watching from the edge, and the respawn by the gap; the bots keep the rescue)
		if (A->FellOutOfPlay(TEXT("kill_height"))) FallCooldown = A->IsFallDying() ? 5.f : 1.f;
		else Mode->OnArinDefeated();
	}
	// the safety net: whoever is outside (a teleport, a throw, a swing) comes back in
	auto Pull = [this](ACharacter* C, float Slack)
	{
		if (!C) return false;
		const FVector P = C->GetActorLocation();
		if (OutsideBy(P) <= Slack) return false;
		FVector In = NearestInside(P, 0.6f);
		// on the ground under the spot it comes back to (traced from 4 m over the body: from 15 m it found the
		// gorge's cliff top and put Arin 17 m up) (the outside height over lower ground put a body under
		// the slope), swept from there so it never ends inside a rock; its rise kept (a juggle by a wall was snapped down)
		const float Half = C->GetCapsuleComponent() ? C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
		FHitResult Ground;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LGBoundsPull), false, C);
		if (GetWorld()->LineTraceSingleByChannel(Ground, FVector(In.X, In.Y, P.Z + 400.f), FVector(In.X, In.Y, P.Z - 5000.f), ECC_WorldStatic, Q))
			In.Z = FMath::Max(P.Z, Ground.ImpactPoint.Z + Half + 2.f);
		// (set down only where the body stands clear; a pull that finds no room leaves it for the next frame)
		if (!LGSolid::Place(C, In, nullptr, 170.f)) return false;
		if (UCharacterMovementComponent* M = C->GetCharacterMovement()) M->Velocity = FVector(0.f, 0.f, M->Velocity.Z);
		return true;
	};
	// The flight path leaves the walkable polygon. Pulling the attached rider
	// here moves him hundreds of metres off his seat before the camera updates.
	if (A && !Cast<ALGDrakeFight>(A->GetAttachParentActor()) && Pull(A, 0.75f)) UE_LOG(LogLastGod, Log, TEXT("Play bounds: Arin put back inside at %s"), *A->GetActorLocation().ToCompactString());
	if (Mode)
		for (ALGEnemy* E : Mode->Foes)
			if (IsValid(E) && !E->IsDead() && !E->IsHeld()) Pull(E, 1.0f); // (a held foe is Arin's to place)
}
