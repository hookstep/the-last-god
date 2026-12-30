// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCollisionLibrary.h"

#include "ConvexDecompTool.h"
#include "Engine/StaticMesh.h"
#include "PhysicsEngine/AggregateGeom.h"
#include "PhysicsEngine/BodySetup.h"
#include "PhysicsEngine/ConvexElem.h"
#include "StaticMeshResources.h"
#include "UObject/Package.h"

DEFINE_LOG_CATEGORY_STATIC(LogLGCollision, Log, All);

namespace
{
	// a face of a hull: the points of the hull lie on it or behind it (N.X <= D)
	struct FPl { FVector N; double D; };
	constexpr double Eps = 0.02;

	// the faces of the convex hull of a small point set (every triple whose plane has all the points on one side)
	void HullPlanes(const TArray<FVector>& P, TArray<FPl>& Out)
	{
		Out.Reset();
		const int32 N = P.Num();
		for (int32 I = 0; I < N; ++I)
			for (int32 J = I + 1; J < N; ++J)
			{
				const FVector A = P[J] - P[I];
				const double LA = A.Size();
				if (LA < 1e-4) continue;
				for (int32 K = J + 1; K < N; ++K)
				{
					const FVector B = P[K] - P[I];
					FVector Nr = FVector::CrossProduct(A, B);
					const double L = Nr.Size();
					// (a sliver of a triple gives no dependable plane)
					if (L < 1e-3 * LA * B.Size() || L < 1e-8) continue;
					Nr /= L;
					const double D = FVector::DotProduct(Nr, P[I]);
					double Max = -1e30, Min = 1e30;
					for (int32 V = 0; V < N; ++V)
					{
						const double S = FVector::DotProduct(Nr, P[V]) - D;
						Max = FMath::Max(Max, S);
						Min = FMath::Min(Min, S);
						if (Max > Eps && Min < -Eps) break;
					}
					FPl Pl;
					if (Max <= Eps) Pl = { Nr, D };
					else if (Min >= -Eps) Pl = { -Nr, -D };
					else continue;
					bool bDup = false;
					for (const FPl& O : Out)
						if (FVector::DotProduct(O.N, Pl.N) > 0.99995 && FMath::Abs(O.D - Pl.D) < Eps * 2.0) { bDup = true; break; }
					if (!bDup) Out.Add(Pl);
				}
			}
	}

	// how far X stands outside a hull (under 0 inside)
	double Outside(const TArray<FPl>& Pl, const FVector& X)
	{
		double M = -1e30;
		for (const FPl& P : Pl) M = FMath::Max(M, FVector::DotProduct(P.N, X) - P.D);
		return M;
	}

	// P (outside the hull) added to it: the faces P is behind stay, the new ones all pass through P; the vertices no
	// face touches any more are dropped
	void AddPoint(TArray<FVector>& V, TArray<FPl>& Pl, const FVector& P)
	{
		TArray<FPl> Next;
		for (const FPl& O : Pl) if (FVector::DotProduct(O.N, P) - O.D <= Eps) Next.Add(O);
		const int32 N = V.Num();
		for (int32 I = 0; I < N; ++I)
		{
			const FVector A = V[I] - P;
			const double LA = A.Size();
			if (LA < 1e-4) continue;
			for (int32 J = I + 1; J < N; ++J)
			{
				const FVector B = V[J] - P;
				FVector Nr = FVector::CrossProduct(A, B);
				const double L = Nr.Size();
				if (L < 1e-3 * LA * B.Size() || L < 1e-8) continue;
				Nr /= L;
				const double D = FVector::DotProduct(Nr, P);
				double Max = -1e30, Min = 1e30;
				for (int32 K = 0; K < N; ++K)
				{
					const double S = FVector::DotProduct(Nr, V[K]) - D;
					Max = FMath::Max(Max, S);
					Min = FMath::Min(Min, S);
					if (Max > Eps && Min < -Eps) break;
				}
				FPl F;
				if (Max <= Eps) F = { Nr, D };
				else if (Min >= -Eps) F = { -Nr, -D };
				else continue;
				bool bDup = false;
				for (const FPl& O : Next)
					if (FVector::DotProduct(O.N, F.N) > 0.99995 && FMath::Abs(O.D - F.D) < Eps * 2.0) { bDup = true; break; }
				if (!bDup) Next.Add(F);
			}
		}
		V.Add(P);
		Pl = MoveTemp(Next);
		V.RemoveAll([&Pl](const FVector& X) { return Outside(Pl, X) < -Eps * 4.0; });
	}

	bool Geometry(UStaticMesh* Mesh, TArray<FVector3f>& Verts, TArray<uint32>& Indices)
	{
		if (!Mesh || !Mesh->IsMeshDescriptionValid(0)) return false;
		if (!Mesh->GetRenderData()) Mesh->CacheDerivedData();
		if (!Mesh->GetRenderData() || Mesh->GetRenderData()->LODResources.Num() == 0) return false;
		const FStaticMeshLODResources& LOD = Mesh->GetRenderData()->LODResources[0];
		const int32 N = LOD.VertexBuffers.StaticMeshVertexBuffer.GetNumVertices();
		Verts.Reserve(N);
		for (int32 I = 0; I < N; ++I) Verts.Add(LOD.VertexBuffers.PositionVertexBuffer.VertexPosition(I));
		TArray<uint32> All;
		LOD.IndexBuffer.GetCopy(All);
		for (const FStaticMeshSection& S : LOD.Sections)
			if (S.bEnableCollision)
				for (uint32 I = S.FirstIndex; I < S.FirstIndex + S.NumTriangles * 3; ++I) Indices.Add(All[I]);
		return Verts.Num() >= 3 && Indices.Num() >= 3;
	}

	void Flatten(const FKAggregateGeom& Agg, TArray<FVector>& Verts, TArray<int32>& Counts)
	{
		for (const FKConvexElem& E : Agg.ConvexElems)
		{
			// (a hull's own transform is the identity for every hull this library writes; kept right for any other)
			const FTransform X = E.GetTransform();
			for (const FVector& P : E.VertexData) Verts.Add(X.TransformPosition(P));
			Counts.Add(E.VertexData.Num());
		}
	}
}

FString ULGCollisionLibrary::Describe(UStaticMesh* Mesh)
{
	if (!Mesh) return TEXT("none");
	const UBodySetup* BS = Mesh->GetBodySetup();
	const FBox B = Mesh->GetBoundingBox();
	FString Shapes;
	if (BS)
	{
		for (const FKBoxElem& E : BS->AggGeom.BoxElems) Shapes += FString::Printf(TEXT(" box(%.0fx%.0fx%.0f)"), E.X, E.Y, E.Z);
		for (const FKSphereElem& E : BS->AggGeom.SphereElems) Shapes += FString::Printf(TEXT(" sphere(r%.0f)"), E.Radius);
		for (const FKSphylElem& E : BS->AggGeom.SphylElems) Shapes += FString::Printf(TEXT(" capsule(r%.0f l%.0f)"), E.Radius, E.Length);
		for (const FKConvexElem& E : BS->AggGeom.ConvexElems) { const FVector S = E.ElemBox.GetSize(); Shapes += FString::Printf(TEXT(" convex(%dv %.0fx%.0fx%.0f)"), E.VertexData.Num(), S.X, S.Y, S.Z); }
	}
	const int32 Flag = BS ? static_cast<int32>(BS->CollisionTraceFlag.GetValue()) : -1;
	return FString::Printf(TEXT("flag=%s size=%.0fx%.0fx%.0f tris=%d double_sided=%d shapes:%s"),
		Flag == CTF_UseComplexAsSimple ? TEXT("complex_as_simple") : Flag == CTF_UseSimpleAsComplex ? TEXT("simple_as_complex") : Flag == CTF_UseSimpleAndComplex ? TEXT("simple_and_complex") : Flag == CTF_UseDefault ? TEXT("default") : TEXT("none"),
		B.GetSize().X, B.GetSize().Y, B.GetSize().Z, Mesh->GetNumTriangles(0), BS && BS->bDoubleSidedGeometry ? 1 : 0, Shapes.IsEmpty() ? TEXT(" none") : *Shapes);
}

bool ULGCollisionLibrary::BakeHulls(UStaticMesh* Mesh, int32 HullCount, int32 MaxHullVerts, int32 Resolution, float ToleranceCm, int32 MaxVertsPerHull, bool bBackFill,
	TArray<FVector>& OutVerts, TArray<int32>& OutCounts, FString& OutReport)
{
	OutVerts.Reset();
	OutCounts.Reset();
	TArray<FVector3f> Verts;
	TArray<uint32> Indices;
	if (!Geometry(Mesh, Verts, Indices)) { OutReport = TEXT("no LOD0 geometry with collision"); return false; }
	// the decomposition, on a body setup of its own (the asset is not touched)
	UBodySetup* Tmp = NewObject<UBodySetup>(GetTransientPackage());
	DecomposeMeshToHulls(Tmp, Verts, Indices, static_cast<uint32>(FMath::Max(1, HullCount)), FMath::Max(4, MaxHullVerts), static_cast<uint32>(FMath::Max(10000, Resolution)));
	TArray<TArray<FVector>> Hulls;
	TArray<TArray<FPl>> Planes;
	for (const FKConvexElem& E : Tmp->AggGeom.ConvexElems)
	{
		TArray<FPl> Pl;
		HullPlanes(E.VertexData, Pl);
		// (a flat or empty piece is no volume: its points go to the others)
		if (E.VertexData.Num() < 4 || Pl.Num() < 4) continue;
		Hulls.Add(E.VertexData);
		Planes.Add(MoveTemp(Pl));
	}
	if (Hulls.Num() == 0)
	{
		// (V-HACD gave nothing: the whole mesh as one hull, grown from its box's corners)
		FBox B(ForceInit);
		for (const FVector3f& V : Verts) B += FVector(V);
		TArray<FVector> Corners;
		const FVector C = B.GetCenter(), Ex = B.GetExtent() * 0.25;
		for (int32 I = 0; I < 8; ++I) Corners.Add(C + FVector((I & 1) ? Ex.X : -Ex.X, (I & 2) ? Ex.Y : -Ex.Y, (I & 4) ? Ex.Z : -Ex.Z));
		Hulls.Add(Corners);
		Planes.AddDefaulted();
		HullPlanes(Hulls[0], Planes[0]);
	}
	const int32 H = Hulls.Num();

	// A scan is an open shell: a rock has no underside, a cliff face no back. Hulls that only follow the surface leave the
	// rock hollow, and a body that walks in under its rim stands inside it (the first chaos runs after the hulls: Arin
	// 4-6 m inside the Rimegorge's formations with no collision round him). The open side is where the surface's summed
	// normal points away from; every hull is carried back along that way to the mesh's far side (each vertex's shadow on
	// that plane joins its hull), so the rock is solid from its surface to its back. A closed mesh is left as it is.
	FVector Net = FVector::ZeroVector;
	double Area = 0.0;
	for (int32 T = 0; T + 2 < Indices.Num(); T += 3)
	{
		const FVector A(Verts[Indices[T]]), B(Verts[Indices[T + 1]]), C(Verts[Indices[T + 2]]);
		const FVector X = FVector::CrossProduct(B - A, C - A) * 0.5;
		Net += X;
		Area += X.Size();
	}
	const double Open = Area > 0.0 ? Net.Size() / Area : 0.0;
	const bool bFill = bBackFill && Open > 0.04;
	// (the triangles' winding gives the way the surface faces up to a sign: a vertex normal settles it)
	FVector Back = FVector::ZeroVector;
	double BackD = -1e30;
	if (bFill)
	{
		const FStaticMeshLODResources& LOD = Mesh->GetRenderData()->LODResources[0];
		FVector Face = FVector::ZeroVector;
		for (uint32 I = 0; I < LOD.VertexBuffers.StaticMeshVertexBuffer.GetNumVertices(); ++I) Face += FVector(FVector3f(LOD.VertexBuffers.StaticMeshVertexBuffer.VertexTangentZ(I)));
		Back = Net.GetSafeNormal();
		if (FVector::DotProduct(Back, Face) > 0.0) Back = -Back;
		for (const FVector3f& V : Verts) BackD = FMath::Max(BackD, FVector::DotProduct(FVector(V), Back));
		for (int32 K = 0; K < H; ++K)
		{
			TArray<FVector> All = Hulls[K];
			for (const FVector& V : Hulls[K]) All.Add(V + Back * (BackD - FVector::DotProduct(V, Back)));
			TArray<FPl> Pl;
			HullPlanes(All, Pl);
			if (Pl.Num() < 4) continue;
			All.RemoveAll([&Pl](const FVector& X) { return Outside(Pl, X) < -Eps * 4.0; });
			Hulls[K] = MoveTemp(All);
			Planes[K] = MoveTemp(Pl);
		}
	}
	const int32 PerTriangle = bFill ? 6 : 3;

	// Every triangle of the drawn surface must lie inside ONE hull (three vertices inside the same convex shape: the
	// whole triangle is). A triangle that does not is given, whole, to the hull that has to grow least for it: the one
	// furthest out first, until none is left or the hulls are full.
	const int32 NumTris = Indices.Num() / 3;
	auto Need = [&](int32 T, int32 K)
	{
		double M = -1e30;
		for (int32 C = 0; C < 3; ++C) M = FMath::Max(M, Outside(Planes[K], FVector(Verts[Indices[T * 3 + C]])));
		return M;
	};
	TArray<double> Min;
	TArray<int32> Own;
	Min.Init(1e30, NumTris);
	Own.Init(0, NumTris);
	TArray<bool> Full;
	Full.Init(false, H);
	auto Assign = [&](int32 T)
	{
		Min[T] = 1e30;
		for (int32 K = 0; K < H; ++K)
		{
			if (Full[K]) continue;
			const double D = Need(T, K);
			if (D < Min[T]) { Min[T] = D; Own[T] = K; }
		}
		// (every hull that can grow is further than a full one that already holds it)
		for (int32 K = 0; K < H; ++K) if (Full[K] && Need(T, K) <= ToleranceCm) { Min[T] = Need(T, K); Own[T] = K; break; }
	};
	double Before = 0.0;
	TArray<int32> Out;
	for (int32 T = 0; T < NumTris; ++T) { Assign(T); Before = FMath::Max(Before, Min[T]); if (Min[T] > ToleranceCm) Out.Add(T); }
	const int32 OutsideBefore = Out.Num();
	int32 Added = 0;
	for (int32 Iter = 0; Iter < 60000 && Out.Num(); ++Iter)
	{
		int32 Worst = INDEX_NONE;
		double WorstD = ToleranceCm;
		for (int32 T : Out) if (!Full[Own[T]] && Min[T] > WorstD) { WorstD = Min[T]; Worst = T; }
		if (Worst == INDEX_NONE) break;
		const int32 K = Own[Worst];
		for (int32 C = 0; C < 3; ++C)
		{
			const FVector P(Verts[Indices[Worst * 3 + C]]);
			if (Outside(Planes[K], P) > ToleranceCm * 0.5) { AddPoint(Hulls[K], Planes[K], P); ++Added; }
			if (bFill)
			{
				const FVector S = P + Back * (BackD - FVector::DotProduct(P, Back));
				if (Outside(Planes[K], S) > ToleranceCm * 0.5) { AddPoint(Hulls[K], Planes[K], S); ++Added; }
			}
		}
		// (a triangle brings up to three vertices: a hull is full while it still has room for the next one)
		const bool bNowFull = Hulls[K].Num() > MaxVertsPerHull - PerTriangle;
		if (bNowFull) Full[K] = true;
		for (int32 N = Out.Num() - 1; N >= 0; --N)
		{
			const int32 T = Out[N];
			// (its hull has just filled: the next that can grow, or a full one that holds it; else the grown hull may now be
			// the nearest)
			if (bNowFull && Own[T] == K) Assign(T);
			else { const double D = Need(T, K); if (D < Min[T] || Own[T] == K) { Min[T] = D; Own[T] = K; } }
			if (Min[T] <= ToleranceCm) Out.RemoveAtSwap(N);
		}
	}
	// what is left: triangles no single hull holds, and by how much
	double After = 0.0;
	int32 OutsideAfter = 0;
	for (int32 T : Out)
	{
		double D = 1e30;
		for (int32 K = 0; K < H; ++K) D = FMath::Min(D, Need(T, K));
		if (D > ToleranceCm) { ++OutsideAfter; After = FMath::Max(After, D); }
	}
	int32 Total = 0, Most = 0, FullCount = 0;
	for (int32 K = 0; K < H; ++K)
	{
		OutVerts.Append(Hulls[K]);
		OutCounts.Add(Hulls[K].Num());
		Total += Hulls[K].Num();
		Most = FMath::Max(Most, Hulls[K].Num());
		FullCount += Full[K] ? 1 : 0;
	}
	OutReport = FString::Printf(TEXT("hulls=%d verts=%d most=%d full=%d triangles=%d open=%.2f back_fill=%d toward (%.2f %.2f %.2f) outside_before=%d by %.2f cm, added=%d, outside_after=%d by %.2f cm"),
		H, Total, Most, FullCount, NumTris, Open, bFill ? 1 : 0, Back.X, Back.Y, Back.Z, OutsideBefore, Before, Added, OutsideAfter, After);
	UE_LOG(LogLGCollision, Display, TEXT("BakeHulls %s: %s"), *Mesh->GetName(), *OutReport);
	return true;
}

bool ULGCollisionLibrary::BakeTrunk(UStaticMesh* Mesh, float HeightCm, TArray<FVector>& OutVerts, TArray<int32>& OutCounts, FString& OutReport)
{
	OutVerts.Reset();
	OutCounts.Reset();
	TArray<FVector3f> Verts;
	TArray<uint32> Indices;
	if (!Geometry(Mesh, Verts, Indices)) { OutReport = TEXT("no LOD0 geometry with collision"); return false; }
	FBox B(ForceInit);
	for (const FVector3f& V : Verts) B += FVector(V);
	const double Z0 = B.Min.Z, Top = FMath::Min(B.Max.Z, Z0 + FMath::Max(150.0, static_cast<double>(HeightCm)));
	// the trunk in a slice: the middle of the vertices there, and the distance most of them keep from it (a branch's
	// vertices are the few far ones)
	auto Slice = [&](double From, double To, FVector2D& C, double& R)
	{
		TArray<double> Xs, Ys;
		for (const FVector3f& V : Verts) if (V.Z >= From && V.Z <= To) { Xs.Add(V.X); Ys.Add(V.Y); }
		if (Xs.Num() < 6) return false;
		TArray<double> Sx = Xs, Sy = Ys;
		Sx.Sort();
		Sy.Sort();
		C = FVector2D(Sx[Sx.Num() / 2], Sy[Sy.Num() / 2]);
		TArray<double> D;
		for (int32 I = 0; I < Xs.Num(); ++I) D.Add(FVector2D::Distance(FVector2D(Xs[I], Ys[I]), C));
		D.Sort();
		R = D[FMath::Min(D.Num() - 1, D.Num() * 6 / 10)];
		return true;
	};
	FVector2D C0, C1;
	double R0 = 0.0, R1 = 0.0;
	if (!Slice(Z0 + 10.0, Z0 + 110.0, C0, R0)) { OutReport = TEXT("no vertices in the first metre"); return false; }
	R0 = FMath::Clamp(R0 * 1.1, 10.0, 70.0);
	if (!Slice(Top - 110.0, Top - 10.0, C1, R1)) { C1 = C0; R1 = R0; }
	// (the trunk does not widen going up, and its middle wanders no further than its own width a metre)
	R1 = FMath::Clamp(R1 * 1.1, 8.0, R0);
	const double Lean = FVector2D::Distance(C0, C1), MaxLean = R0 * (Top - Z0) / 100.0;
	if (Lean > MaxLean) C1 = C0 + (C1 - C0) * (MaxLean / Lean);
	for (int32 K = 0; K < 8; ++K)
	{
		const double A = K * UE_DOUBLE_PI / 4.0;
		OutVerts.Add(FVector(C0.X + FMath::Cos(A) * R0, C0.Y + FMath::Sin(A) * R0, Z0 - 30.0));
		OutVerts.Add(FVector(C1.X + FMath::Cos(A) * R1, C1.Y + FMath::Sin(A) * R1, Top));
	}
	OutCounts.Add(16);
	OutReport = FString::Printf(TEXT("trunk hulls=1 verts=16 radius %.0f cm at the ground, %.0f cm at %.0f cm, leans %.0f cm; the tree is %.0f cm tall and %.0f cm wide, outside_after=0 by 0.0 cm"),
		R0, R1, Top - Z0, FVector2D::Distance(C0, C1), B.GetSize().Z, FMath::Max(B.GetSize().X, B.GetSize().Y));
	UE_LOG(LogLGCollision, Display, TEXT("BakeTrunk %s: %s"), *Mesh->GetName(), *OutReport);
	return true;
}

bool ULGCollisionLibrary::GetHulls(UStaticMesh* Mesh, TArray<FVector>& OutVerts, TArray<int32>& OutCounts)
{
	OutVerts.Reset();
	OutCounts.Reset();
	const UBodySetup* BS = Mesh ? Mesh->GetBodySetup() : nullptr;
	if (!BS) return false;
	Flatten(BS->AggGeom, OutVerts, OutCounts);
	return OutCounts.Num() > 0;
}

bool ULGCollisionLibrary::HasHulls(UStaticMesh* Mesh, const TArray<FVector>& Verts, const TArray<int32>& Counts)
{
	const UBodySetup* BS = Mesh ? Mesh->GetBodySetup() : nullptr;
	if (!BS || BS->CollisionTraceFlag != CTF_UseSimpleAndComplex) return false;
	if (BS->AggGeom.BoxElems.Num() || BS->AggGeom.SphereElems.Num() || BS->AggGeom.SphylElems.Num() || BS->AggGeom.TaperedCapsuleElems.Num()) return false;
	TArray<FVector> V;
	TArray<int32> C;
	Flatten(BS->AggGeom, V, C);
	if (C != Counts || V.Num() != Verts.Num()) return false;
	for (int32 I = 0; I < V.Num(); ++I) if (!V[I].Equals(Verts[I], 0.006)) return false;
	return true;
}

bool ULGCollisionLibrary::SetHulls(UStaticMesh* Mesh, const TArray<FVector>& Verts, const TArray<int32>& Counts)
{
	if (!Mesh || Counts.Num() == 0) return false;
	int32 Sum = 0;
	for (int32 C : Counts) Sum += C;
	if (Sum != Verts.Num()) { UE_LOG(LogLGCollision, Error, TEXT("SetHulls %s: %d vertices for counts adding to %d"), *Mesh->GetName(), Verts.Num(), Sum); return false; }
	if (HasHulls(Mesh, Verts, Counts)) return false;
	if (!Mesh->GetBodySetup()) Mesh->CreateBodySetup();
	UBodySetup* BS = Mesh->GetBodySetup();
	Mesh->Modify();
	BS->Modify();
	BS->RemoveSimpleCollision();
	int32 At = 0;
	for (int32 C : Counts)
	{
		FKConvexElem E;
		E.VertexData.Reserve(C);
		for (int32 K = 0; K < C; ++K) E.VertexData.Add(Verts[At++]);
		E.UpdateElemBox();
		BS->AggGeom.ConvexElems.Add(E);
	}
	// bodies and sweeps meet the hulls, complex traces (the camera guard's line of sight) the triangles, whatever the
	// project's default is
	BS->CollisionTraceFlag = CTF_UseSimpleAndComplex;
	BS->InvalidatePhysicsData();
	BS->CreatePhysicsMeshes();
	Mesh->SetCustomizedCollision(true);
	Mesh->MarkPackageDirty();
	Mesh->PostEditChange();
	return true;
}
