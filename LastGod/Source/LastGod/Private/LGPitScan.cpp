// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// QA: finds every pit in the loaded chapter and walks Arin into each one.
// 1. A 2 m grid of downward traces 260 m round his start gives the ground's height; a priority flood from the grid's
//    edge fills every basin; a cell under its basin's water by 1.2 m or more is pit floor (LGCore::Pit::PitRise), and
//    connected cells make one pit (a walled square larger than 400 m2 is a yard, not a pit).
// 2. For each pit: Arin is set on its deepest cell and pushes towards its lowest rim for LGCore::Pit::PitGateSeconds.
//    Out = he stands outside the pit's cells. Each frame the lens is checked for being inside geometry; three frames
//    read the screen's mean luminance, against the same read on open ground at the start.
// Writes <dir>/pits-<map>.json and quits. Tools/pit_gate.py judges it.
// Compiled out of Shipping: a store build carries no test (Tools/shipping_strip_gate.py).
#include "LGPitScan.h"

#if !UE_BUILD_SHIPPING
#include "LGCharacter.h"
#include "LGChapter.h"
#include "LGGameMode.h"
#include "LGPlayBounds.h"
#include "LastGod.h"
#include "LGCore/LGPit.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Engine.h"
#include "Engine/OverlapResult.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "ImageUtils.h"

namespace
{
	constexpr float GridStep = 200.f;      // cm
	constexpr int32 GridHalf = 260;        // cells each way: 520 m (a chapter is up to 480 m long)
	constexpr int32 GridN = GridHalf * 2 + 1;
	constexpr int32 GridTracesPerTick = 8000;
	constexpr float GridNoGround = -1.0e7f;
	constexpr int32 GridMaxPitCells = 100; // 400 m2
	constexpr int32 GridMaxPits = 60;

	bool ULGFaceComponentFreeSceneCheck(const UWorld* W)
	{
		const APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
		return PC && PC->PlayerCameraManager && PC->PlayerCameraManager->GetViewTarget() != PC->GetPawn();
	}

	// the screen's mean luminance arrives with the next frame's screenshot (UGameViewportClient::OnScreenshotCaptured:
	// bound, the engine hands the bitmap over and writes no file; -RenderOffscreen's viewport has no pixels to read)
	int32 GLumaPit = -2, GLumaSlot = 0;
	TFunction<void(float)> GLumaSink;
	void RequestLuma() { FScreenshotRequest::RequestScreenshot(false, false); }
	// the ground round Arin: the middle 60% of the screen's lower 60% (sky and the HUD's edges left out)
	FVector MeanGround(int32 W, int32 H, const TArray<FColor>& Px)
	{
		FVector Sum = FVector::ZeroVector;
		int32 Count = 0;
		if (W <= 0 || H <= 0 || Px.Num() < W * H) return FVector(-1.f);
		for (int32 Y = H * 2 / 5; Y < H; Y += 7)
			for (int32 X = W / 5; X < W * 4 / 5; X += 7) { const FColor& C = Px[Y * W + X]; Sum += FVector(C.R, C.G, C.B) / 255.0; ++Count; }
		return Count ? Sum / Count : FVector(-1.f);
	}
	float MeanLuma(const TArray<FColor>& Px)
	{
		double Sum = 0.0;
		int32 Count = 0;
		for (int32 I = 0; I < Px.Num(); I += 37) { const FColor& C = Px[I]; Sum += (0.2126 * C.R + 0.7152 * C.G + 0.0722 * C.B) / 255.0; ++Count; }
		return Count ? static_cast<float>(Sum / Count) : -1.f;
	}
	// the screen's middle (the middle 40% each way), where the lens looks from the rim into the pit
	FVector MeanMiddle(int32 W, int32 H, const TArray<FColor>& Px)
	{
		FVector Sum = FVector::ZeroVector;
		int32 Count = 0;
		if (W <= 0 || H <= 0 || Px.Num() < W * H) return FVector(-1.f);
		for (int32 Y = H * 3 / 10; Y < H * 7 / 10; Y += 5)
			for (int32 X = W * 3 / 10; X < W * 7 / 10; X += 5) { const FColor& C = Px[Y * W + X]; Sum += FVector(C.R, C.G, C.B) / 255.0; ++Count; }
		return Count ? Sum / Count : FVector(-1.f);
	}
	constexpr int32 GRimShot = -100; // GLumaPit at or under this: the rim view of pit GRimShot - GLumaPit
}

bool FLGPitScan::IsOn()
{
	static const bool bOn = FCString::Strifind(LGLaunch::Line(), TEXT("devPitScan=")) != nullptr;
	return bOn;
}

void FLGPitScan::Tick(ALGCharacter* A, float Dt)
{
	if (bDone || !A) return;
	UWorld* W = A->GetWorld();
	T += Dt;
	if (Phase == 0)
	{
		if (T < 4.f) return;
		FParse::Value(LGLaunch::Line(), TEXT("devPitScan="), Dir);
		IFileManager::Get().MakeDirectory(*Dir, true);
		Origin = A->GetActorLocation();
		RimMap = UGameplayStatics::GetCurrentLevelName(W);
		Height.Init(GridNoGround, GridN * GridN);
		UGameViewportClient::OnScreenshotCaptured().AddLambda([this](int32 SW, int32 SH, const TArray<FColor>& Px)
		{
			const float V = MeanLuma(Px);
			const FVector G = MeanGround(SW, SH, Px);
			if (GLumaPit <= GRimShot)
			{
				const int32 I = GRimShot - GLumaPit;
				if (!Pits.IsValidIndex(I)) return;
				Pits[I].RimLuma = V;
				Pits[I].RimRgb = MeanMiddle(SW, SH, Px);
				TArray64<uint8> Png;
				FImageUtils::PNGCompressImageArray(SW, SH, TArrayView64<const FColor>(Px.GetData(), Px.Num()), Png);
				FFileHelper::SaveArrayToFile(Png, *FPaths::Combine(Dir, FString::Printf(TEXT("pit-%s-%d.png"), *RimMap, I)));
				return;
			}
			if (GLumaPit == -1) { BaseLuma = V; BaseRgb = G; }
			else if (Pits.IsValidIndex(GLumaPit) && Pits[GLumaPit].Luma.IsValidIndex(GLumaSlot)) { Pits[GLumaPit].Luma[GLumaSlot] = V; Pits[GLumaPit].Rgb = G; }
		});
		GLumaPit = -1;
		RequestLuma();
		Phase = 1;
		Next = 0;
		UE_LOG(LogLastGod, Log, TEXT("PitScan: tracing %d cells round %s, open-ground luminance %.3f"), GridN * GridN, *Origin.ToCompactString(), BaseLuma);
		return;
	}
	if (Phase == 1)
	{
		// a walk out from where the chapter starts, cell by cell (2 m): each step traces down from 2.5 m over the ground he
		// stands on, so a tree's crown, an arch or a roof overhead is never taken for ground, and a face over 2.5 m stops him
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LGPitScan), false, A);
		const ALGPlayBounds* B = ALGPlayBounds::Get(W);
		const bool bBounds = B && B->HasArea();
		if (Next == 0)
		{
			const int32 Start = GridHalf * GridN + GridHalf;
			Height[Start] = Origin.Z - A->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			Open.Add(Start);
			// (and from open terrain every 10 m inside the play area: a swing, a glide or the ice slab crosses what no walk
			// does, so every part of the chapter is walked from its own ground; the first thing a trace from the sky meets is
			// taken only when it is the terrain itself, never a crown, a roof or a rock over it)
			int32 Seeds = 0;
			for (int32 Y = 0; Y < GridN; Y += 5)
				for (int32 X = 0; X < GridN; X += 5)
				{
					const int32 I = Y * GridN + X;
					const FVector At = Origin + FVector((X - GridHalf) * GridStep, (Y - GridHalf) * GridStep, 0.f);
					if (Height[I] > GridNoGround || (bBounds && B->OutsideBy(At) > 0.f)) continue;
					FHitResult H;
					if (!W->LineTraceSingleByChannel(H, At + FVector(0.f, 0.f, 20000.f), At - FVector(0.f, 0.f, 20000.f), ECC_Pawn, Q) || H.ImpactNormal.Z < 0.7f || !H.GetComponent()) continue;
					const FString Name = H.GetActor() ? H.GetActor()->GetName() + H.GetComponent()->GetName() : H.GetComponent()->GetName();
					const UStaticMeshComponent* SM = Cast<UStaticMeshComponent>(H.GetComponent());
					if (!Name.Contains(TEXT("terrain")) && !(SM && SM->GetStaticMesh() && SM->GetStaticMesh()->GetName().Contains(TEXT("terrain")))) continue;
					Height[I] = H.ImpactPoint.Z;
					Open.Add(I);
					++Seeds;
				}
			UE_LOG(LogLastGod, Log, TEXT("PitScan: the walk starts from Arin and %d open-terrain seeds"), Seeds);
			Next = 1;
		}
		for (int32 K = 0; K < GridTracesPerTick / 4 && Open.Num(); ++K)
		{
			const int32 C = Open.Pop(EAllowShrinking::No);
			const int32 X = C % GridN, Y = C / GridN;
			const int32 Nb[4] = { C - 1, C + 1, C - GridN, C + GridN };
			const bool Ok[4] = { X > 0, X < GridN - 1, Y > 0, Y < GridN - 1 };
			for (int32 J = 0; J < 4; ++J)
			{
				if (!Ok[J] || Height[Nb[J]] > GridNoGround) continue;
				const FVector At = Origin + FVector((Nb[J] % GridN - GridHalf) * GridStep, (Nb[J] / GridN - GridHalf) * GridStep, Height[C] - Origin.Z);
				if (bBounds && B->OutsideBy(At) > 1.f) continue;
				FHitResult H;
				if (!W->LineTraceSingleByChannel(H, At + FVector(0.f, 0.f, 250.f), At - FVector(0.f, 0.f, 6000.f), ECC_Pawn, Q) || H.bStartPenetrating
					|| H.ImpactNormal.Z < 0.5f || Cast<APawn>(H.GetActor()) || H.ImpactPoint.Z - Height[C] > LGCore::Pit::PitRise * 100.f + 70.f)
					continue;
				Height[Nb[J]] = H.ImpactPoint.Z;
				Open.Add(Nb[J]);
			}
		}
		if (Open.Num() == 0)
		{
			Flood();
			Phase = 2;
			Pit = -1;
		}
		return;
	}
	// (a scene owns Arin: skip it, the pits are walked in play)
	if (A->IsCinematic() || ULGFaceComponentFreeSceneCheck(W))
	{
		if (ALGGameMode* GM = W->GetAuthGameMode<ALGGameMode>(); GM && GM->GetDirector() && GM->GetDirector()->InCutscene()) GM->GetDirector()->SkipCutscene();
		return;
	}
	if (Phase == 2)
	{
		// the next pit: set him on its deepest cell
		if (Pit >= 0) Finish(A);
		if (++Pit >= Pits.Num() || Pit >= GridMaxPits) { Write(W); return; }
		// first on its rim a moment (his last safe ground), then dropped in over its deepest cell, as a player falls in
		FPit& P = Pits[Pit];
		A->SetActorLocation(P.Rim + FVector(0.f, 0.f, 100.f), false, nullptr, ETeleportType::TeleportPhysics);
		A->GetCharacterMovement()->StopMovementImmediately();
		HopsAt = A->PitHops;
		OutsAt = A->PitOuts;
		PitT = 0.f;
		Phase = 4;
		return;
	}
	if (Phase == 4)
	{
		FPit& P = Pits[Pit];
		// on the rim: the lens turned at the deepest cell, as a player looks into it, and one frame kept (a PNG and the
		// colour of the screen's middle)
		if (PitT < 0.8f)
		{
			const FVector To = P.Deep - A->GetActorLocation();
			const float Pitch = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(To.Z, To.Size2D())), -60.f, -15.f);
			if (AController* C = A->GetController()) C->SetControlRotation(FRotator(Pitch, To.Rotation().Yaw, 0.f));
			const float Was = PitT;
			PitT += Dt;
			// (Arin and what he carries hidden for that frame: the screen's middle is the pit, not his lit body)
			TArray<AActor*> Carried;
			A->GetAttachedActors(Carried, true, true);
			A->SetActorHiddenInGame(PitT < 0.75f);
			for (AActor* C : Carried) if (C) C->SetActorHiddenInGame(PitT < 0.75f);
			if (Was < 0.6f && PitT >= 0.6f) { GLumaPit = GRimShot - Pit; RequestLuma(); }
			return;
		}
		if (PitT < 100.f)
		{
			A->SetActorLocation(FVector(P.Deep.X, P.Deep.Y, P.Brim + 150.f), false, nullptr, ETeleportType::TeleportPhysics);
			A->GetCharacterMovement()->StopMovementImmediately();
			A->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
			PitT = 100.f;
			return;
		}
		// (the clock starts as he lands; 10 s of falling at most)
		if (A->GetCharacterMovement()->IsMovingOnGround() || PitT > 110.f) { PitT = 0.f; Phase = 3; }
		return;
	}
	if (Phase == 3)
	{
		FPit& P = Pits[Pit];
		PitT += Dt;
		// (half a second to land before the push)
		if (PitT > 0.5f)
		{
			const FVector D = (P.Rim - A->GetActorLocation()).GetSafeNormal2D();
			const FVector L = FRotator(0.f, A->GetMoveBasisYaw(), 0.f).UnrotateVector(D);
			A->BotMove(FVector2D(L.Y, L.X));
		}
		const float Run = PitT - 0.5f;
		// (out: on ground again with his feet up at the pit's brim, its water line, within 60 cm; or back on the rim by the rescue)
		const float Feet = A->GetActorLocation().Z - A->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		if (P.OutAt < 0.f && Run > 0.f && A->GetCharacterMovement()->IsMovingOnGround() && (Feet >= P.Brim - 60.f || A->PitOuts > OutsAt) && !InPitCells(P, A->GetActorLocation())) P.OutAt = Run;
		if (const APlayerController* PC = W->GetFirstPlayerController(); PC && PC->PlayerCameraManager && Run > 0.f)
		{
			TArray<FOverlapResult> Hits;
			FCollisionQueryParams CQ(SCENE_QUERY_STAT(LGPitCam), false, A);
			if (W->OverlapMultiByChannel(Hits, PC->PlayerCameraManager->GetCameraLocation(), FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(8.f), CQ))
				for (const FOverlapResult& O : Hits) if (O.bBlockingHit && O.GetActor() && !Cast<APawn>(O.GetActor())) { ++P.CamInside; break; }
			++P.Frames;
		}
		// (the screen is read only while he stands in the pit: once a fall-back has set him on the rim its fade is no pit)
		const bool bInside = P.OutAt < 0.f && A->PitOuts == OutsAt && InPitCells(P, A->GetActorLocation());
		for (float At : { 1.0f, 2.5f, 4.0f })
			if (bInside && Run >= At && Run - Dt < At) { P.Luma.Add(-1.f); GLumaPit = Pit; GLumaSlot = P.Luma.Num() - 1; RequestLuma(); }
		if (Run >= LGCore::Pit::PitGateSeconds || (P.OutAt >= 0.f && Run >= P.OutAt + 0.6f)) Phase = 2;
	}
}

bool FLGPitScan::InPitCells(const FPit& P, const FVector& Where) const
{
	const int32 X = FMath::RoundToInt((Where.X - Origin.X) / GridStep) + GridHalf, Y = FMath::RoundToInt((Where.Y - Origin.Y) / GridStep) + GridHalf;
	return X >= 0 && Y >= 0 && X < GridN && Y < GridN && P.Cells.Contains(Y * GridN + X);
}

void FLGPitScan::Flood()
{
	// cells he walks between both ways (a step of 1.9 m at most) make one place; a place with no step out of it, down or
	// level, to another place is a trap: a small one (GridMaxPitCells) is a pit, a big one is the chapter's end or a yard
	constexpr float GridWalkRise = LGCore::Pit::PitRise * 100.f + 70.f; // (named apart: the unity build puts LGMandirRuntime's Walk beside it)
	TArray<int32> Comp;
	Comp.Init(-1, GridN * GridN);
	TArray<TArray<int32>> Places;
	int32 Reached = 0;
	for (int32 I = 0; I < GridN * GridN; ++I)
	{
		if (Height[I] <= GridNoGround) continue;
		++Reached;
		if (Comp[I] >= 0) continue;
		TArray<int32>& Cells = Places.AddDefaulted_GetRef();
		TArray<int32> Stack = { I };
		Comp[I] = Places.Num() - 1;
		while (Stack.Num())
		{
			const int32 C = Stack.Pop(EAllowShrinking::No);
			Cells.Add(C);
			const int32 X = C % GridN, Y = C / GridN;
			const int32 Nb[4] = { C - 1, C + 1, C - GridN, C + GridN };
			const bool Ok[4] = { X > 0, X < GridN - 1, Y > 0, Y < GridN - 1 };
			for (int32 K = 0; K < 4; ++K)
				if (Ok[K] && Comp[Nb[K]] < 0 && Height[Nb[K]] > GridNoGround && FMath::Abs(Height[Nb[K]] - Height[C]) <= GridWalkRise) { Comp[Nb[K]] = Comp[I]; Stack.Add(Nb[K]); }
		}
	}
	const int32 StartPlace = Comp[GridHalf * GridN + GridHalf];
	int32 BigTraps = 0;
	for (int32 Pl = 0; Pl < Places.Num(); ++Pl)
	{
		if (Pl == StartPlace) continue;
		const TArray<int32>& Cells = Places[Pl];
		bool bExit = false;
		float RimZ = TNumericLimits<float>::Max();
		FPit P;
		float Low = TNumericLimits<float>::Max();
		for (int32 C : Cells)
		{
			const int32 X = C % GridN, Y = C / GridN;
			const int32 Nb[4] = { C - 1, C + 1, C - GridN, C + GridN };
			const bool Ok[4] = { X > 0, X < GridN - 1, Y > 0, Y < GridN - 1 };
			for (int32 K = 0; K < 4 && !bExit; ++K)
			{
				if (!Ok[K] || Height[Nb[K]] <= GridNoGround || Comp[Nb[K]] == Pl) continue;
				if (Height[Nb[K]] - Height[C] <= GridWalkRise) bExit = true;
				else if (Height[Nb[K]] < RimZ) { RimZ = Height[Nb[K]]; P.Rim = Origin + FVector((Nb[K] % GridN - GridHalf) * GridStep, (Nb[K] / GridN - GridHalf) * GridStep, Height[Nb[K]] - Origin.Z); }
			}
			if (bExit) break;
			if (Height[C] < Low) { Low = Height[C]; P.Deep = Origin + FVector((X - GridHalf) * GridStep, (Y - GridHalf) * GridStep, Height[C] - Origin.Z); }
		}
		if (bExit || RimZ == TNumericLimits<float>::Max()) continue;
		if (Cells.Num() > GridMaxPitCells) { ++BigTraps; continue; }
		P.Cells.Append(Cells);
		P.Brim = RimZ;
		P.Depth = (RimZ - Low) / 100.f;
		Pits.Add(MoveTemp(P));
	}
	Yards = BigTraps;
	Pits.Sort([](const FPit& L, const FPit& R) { return L.Depth > R.Depth; });
	UE_LOG(LogLastGod, Log, TEXT("PitScan: the walk reaches %d cells (%d places); %d pits with no step out, %d big closed places skipped"), Reached, Places.Num(), Pits.Num(), BigTraps);
}

void FLGPitScan::Finish(ALGCharacter* A)
{
	A->BotMove(FVector2D::ZeroVector);
	FPit& P = Pits[Pit];
	P.Hops = A->PitHops - HopsAt;
	P.Outs = A->PitOuts - OutsAt;
	UE_LOG(LogLastGod, Log, TEXT("PitScan: pit %d at %s depth %.1f m, %d cells: out %s, hops %d, rescues %d, lens inside %d of %d frames"),
		Pit, *P.Deep.ToCompactString(), P.Depth, P.Cells.Num(), P.OutAt >= 0.f ? *FString::Printf(TEXT("%.1f s"), P.OutAt) : TEXT("never"), P.Hops, P.Outs, P.CamInside, P.Frames);
}

void FLGPitScan::Write(UWorld* W)
{
	bDone = true;
	const FString Map = W ? UGameplayStatics::GetCurrentLevelName(W) : FString(TEXT("map"));
	FString J = FString::Printf(TEXT("{\"map\": \"%s\", \"gate_seconds\": %.1f, \"base_luma\": %.3f, \"base_rgb\": [%.3f, %.3f, %.3f], \"grid_m\": %.0f, \"pits\": ["), *Map, LGCore::Pit::PitGateSeconds, BaseLuma, BaseRgb.X, BaseRgb.Y, BaseRgb.Z, GridStep / 100.f);
	for (int32 I = 0; I < Pits.Num() && I < GridMaxPits; ++I)
	{
		const FPit& P = Pits[I];
		FString L;
		for (float V : P.Luma) L += FString::Printf(TEXT("%s%.3f"), L.IsEmpty() ? TEXT("") : TEXT(", "), V);
		J += FString::Printf(TEXT("%s\n {\"at\": [%.0f, %.0f, %.0f], \"depth_m\": %.2f, \"cells\": %d, \"out_s\": %.2f, \"hops\": %d, \"rescues\": %d, \"cam_inside_frames\": %d, \"frames\": %d, \"luma\": [%s], \"rgb\": [%.3f, %.3f, %.3f], \"rim_luma\": %.3f, \"rim_rgb\": [%.3f, %.3f, %.3f]}"),
			I ? TEXT(",") : TEXT(""), P.Deep.X, P.Deep.Y, P.Deep.Z, P.Depth, P.Cells.Num(), P.OutAt, P.Hops, P.Outs, P.CamInside, P.Frames, *L, P.Rgb.X, P.Rgb.Y, P.Rgb.Z, P.RimLuma, P.RimRgb.X, P.RimRgb.Y, P.RimRgb.Z);
	}
	J += FString::Printf(TEXT("\n], \"pits_found\": %d, \"yards_skipped\": %d}\n"), Pits.Num(), Yards);
	FFileHelper::SaveStringToFile(J, *FPaths::Combine(Dir, FString::Printf(TEXT("pits-%s.json"), *Map)));
	UE_LOG(LogLastGod, Log, TEXT("PitScan: done, %d pits, report in %s"), Pits.Num(), *Dir);
	FGenericPlatformMisc::RequestExit(false);
}
#endif
