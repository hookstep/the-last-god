// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Release round 2: each map's play area as data.
// Content/Data/Bounds.json (Tools/make-bounds.py) holds, per map, one or more polygons in JS metres whose union is
// where Arin may go. At map start ALGPlayBounds lays an invisible wall along every edge of that union (thin boxes that
// block pawns only: Arin and the foes; the camera, traces and projectiles pass), dresses the edges that would otherwise
// stand in open ground with the map's own barrier props (rockfalls in the canyon, briar thickets in the Cinderwood),
// and keeps a safety net: a body found outside the area (a teleport, a throw through a gap) is put back inside, and a
// fall below the map's kill height counts as a defeat (Chapter I had none).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LGCore/LGPlayWalls.h"
#include "LGPlayBounds.generated.h"

UCLASS()
class LASTGOD_API ALGPlayBounds : public AActor
{
	GENERATED_BODY()

public:
	ALGPlayBounds();

	// reads Bounds.json for this world's map; false when the map has no entry
	bool Build();
	virtual void Tick(float DeltaSeconds) override;

	// metres outside the play area (0 inside), for a world point
	float OutsideBy(const FVector& World) const;
	// the nearest point inside the play area, Inset metres in from its edge (world, at the point's own height)
	FVector NearestInside(const FVector& World, float Inset) const;
	bool HasArea() const { return Areas.Num() > 0; }
	double GetKillY() const { return KillY; }
	int32 NumWalls() const { return Walls; }
	int32 NumProps() const { return Props; }
	// QA (the chaos run picks its places inside them): the play area's polygons, JS metres (x, z)
	const TArray<TArray<FVector2D>>& GetAreas() const { return Areas; }

	static ALGPlayBounds* Get(const UWorld* World);
	// (the Drumback's sand yard, put up off the village's ground): a place of its own stands in for the map's play
	// area while it is up (one polygon, JS metres), so the safety net keeps Arin and the foes in it and does not pull
	// them back to the village; the map's own area again after
	void SetStandIn(const TArray<FVector2D>& Poly);
	// (Mahadev's open court behind the Vishnu hall, lg.ShivaCourt): one of the map's areas replaced by a grown one
	// (LGCore::Shiva::GrowArea) and every wall laid again along the union's edges; the dressing stays as it was
	void Regrow(int32 Area, const TArray<FVector2D>& Poly);
	void ClearStandIn();
	bool HasStandIn() const { return bStandIn; }
	// the barrier props it dressed the edges with (a place standing far off hides them with the map's scenery)
	static FName PropTag() { return TEXT("LGBoundsProp"); }

private:
	// one piece of area Area's edge: its walls by LGCore/LGPlayWalls.h, and one of them, run on so far past either end
	void AddWalls(const std::vector<LGCore::PlayWalls::FPoly>& All, int32 Area, const FVector2D& A, const FVector2D& B);
	void AddWall(const FVector2D& A, const FVector2D& B, float PastA, float PastB);
	void Dress(const FVector2D& A, const FVector2D& B, const FString& Kind, FRandomStream& Rng);
	bool InsideAny(const FVector2D& P, int32 Skip = -1) const;
	float GroundZ(const FVector2D& JsXZ, float Fallback) const;

	TArray<TArray<FVector2D>> Areas; // JS metres (x, z)
	TArray<TArray<FVector2D>> MapAreas; // the map's own while a stand-in is up
	bool bStandIn = false;
	struct FDressing { FString Kind; FBox2D Box; };
	TArray<FDressing> Dressings;
	double KillY = -1e9;
	int32 Walls = 0, Props = 0, PropsSkipped = 0;
	float FallCooldown = 0.f;
	UPROPERTY(Transient) TArray<TObjectPtr<class UBoxComponent>> WallBoxes;
};
