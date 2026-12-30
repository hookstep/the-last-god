// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGPuzzleBook.h"
#include "LGSkin.h"
#include "LastGod.h"
#include "LGAudio.h"
#include "LGChapter.h"
#include "LGLaterOpen.h"
#include "LGCharacter.h"
#include "LGFX.h"
#include "LGGameMode.h"
#include "LGGameplay.h"
#include "LGHUD.h"
#include "LGRuleName.h"
#include "LGSave.h"
#include "LGTetherComponent.h"
#include "LGTouch.h"
#include "LGCore/LGBook.h"
#include "LGFlamesRuntime.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#include <algorithm>

namespace
{
	template <typename T> T* PBLoad(const TCHAR* Path) { return LoadObject<T>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet); }
	UStaticMesh* PBShape(const TCHAR* Name) { return PBLoad<UStaticMesh>(*FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Name, Name)); }
	UMaterialInterface* PBScanMat(const TCHAR* Key) { return PBLoad<UMaterialInterface>(*FString::Printf(TEXT("/Game/Environment/Megascans/%s/MI_%s.MI_%s"), Key, Key, Key)); }
	// (a skin's piece that shall take its body's size with it)
	void Grows(UStaticMeshComponent* C)
	{
		const FTransform At = C->GetComponentTransform();
		C->SetAbsolute(false, false, false);
		C->SetWorldTransform(At);
	}
	UMaterialInterface* PBIceMat() { return PBScanMat(TEXT("ice_cliff_uhpocesfa")); }
	UMaterialInterface* PBBarkMat() { return PBScanMat(TEXT("old_wooden_beam_vkbfadf")); }
	UMaterialInterface* PBBriarMat() { return PBLoad<UMaterialInterface>(TEXT("/Game/Bosses/Materials/MI_ThornSeal.MI_ThornSeal")); }
	UMaterialInterface* PBIronMat() { return PBLoad<UMaterialInterface>(TEXT("/Game/Materials/MI_EnvIron.MI_EnvIron")); }
	UMaterialInterface* PBGlowMat() { return PBLoad<UMaterialInterface>(TEXT("/Game/Materials/M_LanternGlow.M_LanternGlow")); }
	UMaterialInterface* PBStoneMat()
	{
		if (UMaterialInterface* M = PBLoad<UMaterialInterface>(TEXT("/Game/Environment/Forest/Materials/MI_TempleStone.MI_TempleStone"))) return M;
		return PBIronMat();
	}
	const FLinearColor PBEmberGlow(6.f, 1.4f, 0.3f), PBSapGlow(4.f, 1.6f, 0.35f), PBDimGlow(0.6f, 0.15f, 0.04f), PBIceGlow(0.6f, 1.6f, 3.f);

	int32 PBHintSetting() { static IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("lg.PuzzleHints")); return V ? V->GetInt() : 0; }

	FVector PBJsVec(const TSharedPtr<FJsonObject>& O, const TCHAR* Key, double* Third = nullptr, double* Fourth = nullptr)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (!O->TryGetArrayField(Key, A) || A->Num() < 2) return FVector::ZeroVector;
		if (Third) *Third = A->Num() > 2 ? (*A)[2]->AsNumber() : 0.0;
		if (Fourth) *Fourth = A->Num() > 3 ? (*A)[3]->AsNumber() : TNumericLimits<double>::Lowest();
		return ALGChapterDirector::Js((*A)[0]->AsNumber(), (*A)[1]->AsNumber());
	}

}

// ---------------------------------------------------------------- the shared puzzle
ALGChapterPuzzle::ALGChapterPuzzle()
{
	PrimaryActorTick.TickGroup = TG_PostPhysics;
}

int32 ALGChapterPuzzle::PlaceAll(UWorld* W, const TSharedPtr<FJsonObject>& Items)
{
	if (!W || !Items.IsValid()) return 0;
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
			const bool bY = O->TryGetNumberField(TEXT("y"), Y);
			FVector At = bY ? ALGChapterDirector::Js(O->GetNumberField(TEXT("x")), O->GetNumberField(TEXT("z")), Y) : ALGChapterDirector::Js(O->GetNumberField(TEXT("x")), O->GetNumberField(TEXT("z")));
			if (!bY)
			{
				FHitResult Hit;
				if (W->LineTraceSingleByObjectType(Hit, At + FVector(0, 0, 3000.f), At - FVector(0, 0, 6000.f), FCollisionObjectQueryParams(ECC_WorldStatic))) At = Hit.ImpactPoint;
			}
			O->TryGetNumberField(TEXT("yaw"), Yaw);
			Make(O, At, static_cast<float>(Yaw));
			++Made;
		}
	};
	auto Spawn = [&](UClass* Class, const TSharedPtr<FJsonObject>& O, const FVector& At, float Yaw, const TCHAR* Prefix)
	{
		ALGChapterPuzzle* Pz = Cast<ALGChapterPuzzle>(W->SpawnActor(Class, &At, nullptr, P));
		if (!Pz) return;
		FString S;
		O->TryGetStringField(TEXT("id"), S);
		Pz->Id = FName(*S);
		Pz->HintPrefix = Prefix;
		Pz->SetActorRotation(FRotator(0.f, Yaw, 0.f));
		Pz->Build(O);
		UE_LOG(LogLastGod, Log, TEXT("Puzzle: %s (%s) placed at (%.0f, %.0f, %.0f)"), Pz->Title(), *S, At.X, At.Y, At.Z);
	};
	Each(TEXT("fireice"), [&](const TSharedPtr<FJsonObject>& O, const FVector& At, float Yaw) { Spawn(ALGFireIce::StaticClass(), O, At, Yaw, TEXT("p2")); });
	Each(TEXT("knots"), [&](const TSharedPtr<FJsonObject>& O, const FVector& At, float Yaw) { Spawn(ALGThreeKnots::StaticClass(), O, At, Yaw, TEXT("p3")); });
	Each(TEXT("relay"), [&](const TSharedPtr<FJsonObject>& O, const FVector& At, float Yaw) { Spawn(ALGRelayStair::StaticClass(), O, At, Yaw, TEXT("p4")); });
	Each(TEXT("secrets"), [&](const TSharedPtr<FJsonObject>& O, const FVector& At, float Yaw)
	{
		if (ALGSecret* S = W->SpawnActor<ALGSecret>(At, FRotator(0.f, Yaw, 0.f), P))
		{
			FString Id, Kind = TEXT("ring");
			O->TryGetStringField(TEXT("id"), Id);
			O->TryGetStringField(TEXT("kind"), Kind);
			S->Id = FName(*Id);
			S->Build(Kind);
		}
	});
	Made += FLGSeaChapter::PlaceAll(W, Items); // (part 12: hulls, strikes, hollows, waters, saltways)
	return Made;
}

ALGChapterPuzzle* ALGChapterPuzzle::FindById(const UWorld* World, FName InId)
{
	if (!World) return nullptr;
	for (TActorIterator<ALGChapterPuzzle> It(World); It; ++It)
		if (It->Id == InId) return *It;
	return nullptr;
}

ALGChapterPuzzle* ALGChapterPuzzle::FindActive(const UWorld* World)
{
	if (!World) return nullptr;
	for (TActorIterator<ALGChapterPuzzle> It(World); It; ++It)
		if (It->IsActive()) return *It;
	return nullptr;
}

bool ALGChapterPuzzle::IsSolvedIn(const UWorld* World, FName InId)
{
	const ALGChapterPuzzle* P = FindById(World, InId);
	// (a part without the piece, a build that dropped it: never a beat that waits for ever)
	return !P || P->IsSolved();
}

FString ALGChapterPuzzle::CardSuffix(const UObject* WorldContext, int32 EndedPart)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	const ULGSaveSubsystem* S = W && W->GetGameInstance() ? W->GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
	const ULGSaveGame* G = S ? S->GetSave() : nullptr;
	std::vector<std::string> Solved, Found;
	if (G)
	{
		for (const FString& X : G->Solved) Solved.push_back(TCHAR_TO_UTF8(*X));
		for (const FString& X : G->Secrets) Found.push_back(TCHAR_TO_UTF8(*X));
	}
	const std::string Line = LGCore::PuzzleTally::CardLine(LGCore::Book::ChapterOf(EndedPart), Solved, Found);
	return Line.empty() ? FString() : FString(TEXT(" · ")) + UTF8_TO_TCHAR(Line.c_str());
}

ALGChapterDirector* ALGChapterPuzzle::Director() const
{
	const ALGGameMode* M = Mode();
	return M ? M->GetDirector() : nullptr;
}

ALGGameMode* ALGChapterPuzzle::Mode() const
{
	return GetWorld() ? GetWorld()->GetAuthGameMode<ALGGameMode>() : nullptr;
}

bool ALGChapterPuzzle::InFront(const ALGCharacter* A, const FVector& At, float RangeM, float ConeDeg)
{
	if (!A) return false;
	const FVector D = (At - A->GetActorLocation()) * FVector(1, 1, 0);
	if (D.Size() > RangeM * 100.f) return false;
	if (D.Size() < 60.f) return true;
	return FMath::Abs(FMath::FindDeltaAngleDegrees(A->GetActorRotation().Yaw, D.Rotation().Yaw)) <= ConeDeg;
}

UStaticMeshComponent* ALGChapterPuzzle::Part(UStaticMesh* Mesh, UMaterialInterface* Mat, const FVector& WorldAt, const FRotator& Rot, const FVector& Scale, bool bCollide)
{
	UStaticMeshComponent* C = AddPart(Mesh, Mat, FVector::ZeroVector, FRotator::ZeroRotator, Scale, bCollide);
	if (!C) return nullptr;
	C->SetWorldLocationAndRotation(WorldAt, Rot);
	C->SetCastShadow(false);
	return C;
}

UMaterialInstanceDynamic* ALGChapterPuzzle::Glow(UStaticMeshComponent* C, const FLinearColor& Color)
{
	if (!C) return nullptr;
	UMaterialInstanceDynamic* M = Cast<UMaterialInstanceDynamic>(C->GetMaterial(0));
	if (!M)
		if (UMaterialInterface* G = PBGlowMat()) M = C->CreateDynamicMaterialInstance(0, G);
	if (M) M->SetVectorParameterValue(TEXT("Glow"), Color);
	return M;
}

FVector ALGChapterPuzzle::GroundAt(const FVector& At) const
{
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LGPuzzleBookGround), false, this);
	// (from high over the point: a JS spot carries no height, and the gorge's ledges lie 36 m down)
	if (GetWorld()->LineTraceSingleByObjectType(Hit, At + FVector(0, 0, 3000.f), At - FVector(0, 0, 9000.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q)) return Hit.ImpactPoint;
	return At;
}

FString ALGChapterPuzzle::HintScene(int32 Level) const
{
	return FString::Printf(TEXT("%s_hint%d"), *HintPrefix, Level);
}

void ALGChapterPuzzle::SayScene(const FString& Scene)
{
	if (ALGChapterDirector* D = Director()) D->RunScene(Scene);
}

void ALGChapterPuzzle::SetHighlight(FName Action)
{
	if (HighlightNow == Action) return;
	HighlightNow = Action;
	const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
	if (ULGTouchWidget* T = Hud ? Hud->GetTouch() : nullptr) T->SetHighlight(Action);
}

bool ALGChapterPuzzle::TapHint()
{
	if (!IsActive()) return false;
	ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>();
	const int32 Step = Hints().Tap();
	if (Step == 0)
	{
		if (P && Hints().ButtonShown()) P->Toast(TEXT("Keep thinking. Another hint soon."), ULGProgressSubsystem::Amber, 2.5f);
		return false;
	}
	if (P) P->Toast(ButtonStep(Step), ULGProgressSubsystem::Amber, 4.5f);
	FlareLeft = 1.5f;
	UE_LOG(LogLastGod, Log, TEXT("Puzzle: %s hint button step %d at %.0f s"), Title(), Step, Hints().Clock);
	return true;
}

void ALGChapterPuzzle::ForceSolve(bool bLoud)
{
	if (bSolvedNow) return;
	bQuiet = !bLoud;
	SolveCore();
	if (bLoud) UE_LOG(LogLastGod, Log, TEXT("Puzzle: %s forced"), Title());
	ShowSolved();
	Solved();
}

void ALGChapterPuzzle::Solved()
{
	if (bSolvedNow) return;
	bSolvedNow = true;
	SetHighlight(NAME_None);
	if (bQuiet || bLogged || !bArmed) return;
	bLogged = true;
	const LGCore::TimedHints& H = Hints();
	UE_LOG(LogLastGod, Log, TEXT("Puzzle: %s solved in %.1f s, hints shown %d (automatic level %d, hint button steps %d, wrong tries %d)%s"),
		Title(), CoreSeconds(), H.Shown(), H.Level, H.Taps, CoreMisses(), H.Taps == 0 ? TEXT(" unaided") : TEXT(""));
	const ALGGameMode* M = Mode();
	if (ULGSaveSubsystem* S = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr)
		S->MarkPuzzle(UTF8_TO_TCHAR(LG::RuleWord(Id).c_str()), FMath::RoundToInt(CoreSeconds()), H.Level, H.Taps, M && !M->IsAutomated() && !M->bMenuBackdrop);
	if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>()) P->Note(TEXT("puzzle"));
	LGTouch::Buzz(this, 120, 0.8f);
}

void ALGChapterPuzzle::Tick(float Dt)
{
	Super::Tick(Dt);
	ALGChapterDirector* D = Director();
	if (!D) return;
	ALGCharacter* A = Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	const int32 Mine = Beat.IsEmpty() ? -1 : D->BeatIndexOf(Beat);
	const int32 Now = D->BeatIndex();
	if (!bSolvedNow)
	{
		if (Mine >= 0 && Now > Mine) ForceSolve(false);
		else if (Mine >= 0 && Now == Mine && !bArmed)
		{
			bArmed = true;
			ArmCore(LGCore::HintLadder::Parse(PBHintSetting()));
			LevelShown = 0;
			// solved already in this play of the part (a Continue at its checkpoint after the solve): it stays solved
			const ULGSaveSubsystem* S = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
			if (S && S->IsPuzzleSolved(Id.ToString()))
			{
				UE_LOG(LogLastGod, Log, TEXT("Puzzle: %s already solved in this play (save)"), Title());
				ForceSolve(false);
			}
			else UE_LOG(LogLastGod, Log, TEXT("Puzzle: %s armed"), Title());
		}
	}
	if (!IsActive())
	{
		TickPuzzle(A, Dt, false);
		return;
	}
	const ALGGameMode* M = Mode();
	const bool bPlay = A && !A->IsCinematic() && !A->IsMenuOpen() && !D->InCutscene();
	TickPuzzle(A, Dt, bPlay);
	const int32 L = Hints().Level;
	for (int32 K = LevelShown + 1; K <= L; ++K)
	{
		UE_LOG(LogLastGod, Log, TEXT("Puzzle: %s hint level %d at %.0f s"), Title(), K, Hints().Clock);
		if (K >= 2) SayScene(HintScene(K));
		OnLevel(K);
	}
	LevelShown = FMath::Max(LevelShown, L);
	FlareLeft = FMath::Max(0.f, FlareLeft - Dt);
	(void)M;
}

void ALGChapterPuzzle::EndPlay(const EEndPlayReason::Type Reason)
{
	SetHighlight(NAME_None);
	Super::EndPlay(Reason);
}

// ---------------------------------------------------------------- P2 · Fire Makes Ice
void ALGFireIce::Build(const TSharedPtr<FJsonObject>& O)
{
	Beat = TEXT("pull");
	FallAt = GetActorLocation();
	double BridgeYaw = 0.0, BridgeY = 0.0;
	FVector B = PBJsVec(O, TEXT("bridge"), &BridgeYaw, &BridgeY);
	if (BridgeY > TNumericLimits<double>::Lowest()) B.Z = BridgeY * 100.0;
	BridgeXf = FTransform(FRotator(0.f, static_cast<float>(BridgeYaw), 0.f), B);
	FarAt = GroundAt(PBJsVec(O, TEXT("far")) + FVector(0, 0, B.Z));
	TeachAt = PBJsVec(O, TEXT("teach"));
	if (!TeachAt.IsZero()) TeachAt = GroundAt(TeachAt);
	UStaticMesh* Cube = PBShape(TEXT("Cube"));
	UStaticMesh* Cone = PBShape(TEXT("Cone"));
	UMaterialInterface* Ice = PBIceMat();
	// the frozen fall: a 7 m column of ice on the near cliff, its foot bent out toward the gap
	const FVector ToGap = (B - FallAt).GetSafeNormal2D();
	Fall = Part(Cube, Ice, FallAt + FVector(0, 0, 250.f), FRotator(0.f, ToGap.Rotation().Yaw, 4.f), FVector(1.4f, 1.6f, 7.f), true);
	FallFoot = Part(Cube, Ice, FallAt + ToGap * 120.f + FVector(0, 0, -40.f), FRotator(-35.f, ToGap.Rotation().Yaw, 0.f), FVector(1.8f, 1.4f, 0.6f), false);
	// what is seen of them: two ice scans back to back for the fall, thin (their cut sides are bare), one
	// to the path he comes down, one to the far cliff; broken ice where it meets the ground (the scans'
	// good side is their +Y: Scripts/megascans_facing.json)
	const float GapYaw = static_cast<float>(ToGap.Rotation().Yaw);
	FallSkin.Reset();
	if (UStaticMesh* Sheet = LGSkin::Scan(TEXT("ice_cliff_uhupbgxfa")))
	{
		for (int32 K = 0; K < 2; ++K)
			if (UStaticMeshComponent* C = LGSkin::Hang(Base, Sheet, nullptr, FallAt + FRotator(0.f, GapYaw - 113.f + 180.f * K, 0.f).RotateVector(FVector(42.f, 0.f, -105.f)), FRotator(0.f, GapYaw + 157.f + 180.f * K, 0.f), K ? FVector(0.44f, 0.36f, 1.15f) : FVector(0.5f, 0.4f, 1.42f))) FallSkin.Add(C);
		LGSkin::Bare(Fall, FallSkin.Num() ? FallSkin[0].Get() : nullptr);
	}
	UStaticMesh* Shards = LGSkin::Asset<UStaticMesh>(TEXT("/Game/Bosses/SM_IceShards"));
	UStaticMesh* BigShards = LGSkin::Asset<UStaticMesh>(TEXT("/Game/Bosses/SM_IceShardsBig"));
	UMaterialInterface* Clear = LGSkin::Mat(TEXT("/Game/Materials/MI_GorgeIce"));
	for (int32 K = 0; K < 3; ++K)
		LGSkin::Bare(FallFoot, LGSkin::Hang(Base, BigShards, Clear, FallAt + FRotator(0.f, GapYaw + 70.f * (K - 1), 0.f).RotateVector(FVector(95.f, 0.f, -45.f)), FRotator(-14.f, GapYaw + 70.f * (K - 1), 0.f), FVector(1.5f, 1.5f, K == 1 ? 1.5f : 1.1f)));
	// level 1's icicle, growing from the fall out over the gap
	Lean = Part(Cone, Ice, FallAt + ToGap * 150.f + FVector(0, 0, 60.f), FRotator(-80.f, ToGap.Rotation().Yaw, 0.f), FVector(1.f), false);
	if (Lean)
	{
		// (what hangs on it grows with it)
		if (UStaticMeshComponent* C = LGSkin::Fit(Lean, Shards, Clear, Lean->GetComponentLocation(), Lean->GetComponentQuat(), FVector(100.f, 80.f, 100.f))) { Grows(C); LGSkin::Bare(Lean, C); }
		Lean->SetRelativeScale3D(FVector(0.001f));
	}
	// the bridge, where the shipped slab went; collision only once it has frozen through
	Bridge = Part(Cube, Ice, B, BridgeXf.Rotator(), FVector(11.f, 3.6f, 0.7f), true);
	if (Bridge) { Bridge->SetCollisionEnabled(ECollisionEnabled::NoCollision); Bridge->SetVisibility(false); }
	// (three sheets of frozen fall laid flat, face up, their backs down in the gap)
	BridgeSkin.Reset();
	if (UStaticMesh* Sheet = LGSkin::Scan(TEXT("ice_cliff_veipbcmcb")))
		for (int32 K = 0; K < 3; ++K)
			if (UStaticMeshComponent* C = LGSkin::Hang(Base, Sheet, nullptr, B, FRotator::ZeroRotator, FVector(0.6f, 0.3f, 0.78f))) { C->SetVisibility(false); BridgeSkin.Add(C); }
	// the lesson on the path down: an icicle over the path, and the ice its drips make
	if (!TeachAt.IsZero())
	{
		Icicle = Part(Cone, Ice, TeachAt + FVector(0, 0, 260.f), FRotator(180.f, 0.f, 0.f), FVector(0.35f, 0.35f, 0.9f), false);
		if (Icicle)
		{
			// (a cluster of them; they melt with it)
			const FVector I0 = Icicle->GetComponentLocation();
			for (int32 K = 0; K < 3; ++K)
				if (UStaticMeshComponent* C = LGSkin::Fit(Icicle, Shards, Clear, I0 + FVector(K == 1 ? 14.f : K == 2 ? -13.f : 0.f, K == 2 ? 9.f : -4.f * K, K ? 14.f + 6.f * K : 0.f), FQuat(FVector::UpVector, 1.9 * K) * Icicle->GetComponentQuat(), FVector(K ? 22.f : 34.f, K ? 20.f : 30.f, K ? 62.f - 8.f * K : 96.f))) { Grows(C); LGSkin::Bare(Icicle, C); }
		}
		Patch = Part(Cube, Ice, TeachAt + FVector(0, 0, 3.f), FRotator::ZeroRotator, FVector(1.6f, 1.6f, 0.05f), false);
		if (Patch) Patch->SetVisibility(false);
	}
}

void ALGFireIce::ShowBridge()
{
	if (!Bridge) return;
	const float G = Core.Grown();
	if (!BridgeSkin.Num()) Bridge->SetVisibility(G > 0.01f);
	// (it grows out from the near cliff along its length, and thins as it melts)
	Bridge->SetRelativeScale3D(FVector(FMath::Max(0.05f, 11.f * G), 3.6f, 0.7f * (Core.Bridge == LGCore::FireIce::EBridge::Melting ? G : 1.f)));
	const FVector Axis = BridgeXf.GetRotation().GetForwardVector();
	const FVector NearEnd = BridgeXf.GetLocation() + Axis * 550.f * (FVector::DistSquared2D(BridgeXf.GetLocation() + Axis * 550.f, FallAt) < FVector::DistSquared2D(BridgeXf.GetLocation() - Axis * 550.f, FallAt) ? 1.f : -1.f);
	const FVector Dir = (BridgeXf.GetLocation() - NearEnd).GetSafeNormal();
	Bridge->SetWorldLocation(NearEnd + Dir * 550.f * FMath::Max(0.05f, G));
	if (BridgeSkin.Num())
	{
		// (what is seen of it grows as the body does: each sheet's own length by how far the ice has come, thinner as it melts;
		// it is moved only while it changes)
		const float Thin = Core.Bridge == LGCore::FireIce::EBridge::Melting ? FMath::Max(0.15f, G) : 1.f;
		if (FMath::Abs(G - SkinGrown) < 0.002f && FMath::Abs(Thin - SkinThin) < 0.002f) { Bridge->SetCollisionEnabled(Core.IsWalkable() ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision); return; }
		SkinGrown = G;
		SkinThin = Thin;
		const float Len = FMath::Max(0.05f, G);
		const FBoxSphereBounds MB = BridgeSkin[0]->GetStaticMesh()->GetBounds();
		for (int32 K = 0; K < BridgeSkin.Num(); ++K)
		{
			UStaticMeshComponent* C = BridgeSkin[K];
			if (!C) continue;
			C->SetVisibility(G > 0.01f);
			// (its good side, +Y, up: a quarter turn about its length; the middle one the other way round)
			const FQuat Turn = FRotationMatrix::MakeFromXY(K == 1 ? -Dir : Dir, FVector::UpVector).ToQuat();
			const FVector S(0.6f * Len, 0.3f * Thin, 0.78f);
			const FVector Top = NearEnd + Dir * (190.f + 360.f * K) * Len + FVector(0, 0, 0.5f * 70.f * Thin + BridgeSkinUp);
			C->SetWorldTransform(FTransform(Turn, Top - Turn.RotateVector((MB.Origin + FVector(0, MB.BoxExtent.Y, 0)) * S), S));
		}
	}
	Bridge->SetCollisionEnabled(Core.IsWalkable() ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
}

// the fall's body so many metres tall (7 whole, 4.5 poured out), and what is seen of it with it, from its foot
void ALGFireIce::ShowFall(float TallM)
{
	if (Fall) Fall->SetRelativeScale3D(FVector(1.4f, 1.6f, TallM));
	for (int32 K = 0; K < FallSkin.Num(); ++K)
		if (UStaticMeshComponent* C = FallSkin[K]) { FVector S = C->GetRelativeScale3D(); S.Z = (K ? 1.15f : 1.42f) * TallM / 7.f; C->SetRelativeScale3D(S); }
}

void ALGFireIce::ShowSolved()
{
	ShowBridge();
	ShowFall(4.5f);
	SetHighlight(NAME_None);
}

bool ALGFireIce::TryBurn(const FVector& From, float Yaw)
{
	const ALGCharacter* A = Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	// the lesson on the path: any FIRE that reaches the icicle drips it into a patch of ice, once
	if (!bTaught && Icicle && !TeachAt.IsZero() && InFront(A, TeachAt, 10.f, 50.f))
	{
		bTaught = true;
		if (Patch) Patch->SetVisibility(true);
		if (Icicle) Icicle->SetRelativeScale3D(FVector(0.25f, 0.25f, 0.5f));
		if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Spawn(TEXT("crack"), TeachAt + FVector(0, 0, 30.f), FRotator::ZeroRotator, 0.6f, 0.8f);
		LGAudio::Play(this, TeachAt, { TEXT("impact_ice_0"), TEXT("impact_ice_1") }, 0.8f, 0.6f);
		UE_LOG(LogLastGod, Log, TEXT("Puzzle: Fire Makes Ice: the path's icicle drips into ice"));
	}
	if (!IsActive()) return false;
	Handle(Core.OnFire(InFront(A, FallAt, LGCore::FireIce::FireReachM, LGCore::FireIce::FireConeDeg)));
	return false;
}

void ALGFireIce::Handle(const LGCore::FireIce::Events& E)
{
	ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>();
	if (E.bPour)
	{
		// the fall melts, the water pours out over the gap, the wind freezes it as it goes
		PourLeft = LGCore::FireIce::FormSeconds;
		ShowFall(4.5f);
		if (FX) { FX->Spawn(TEXT("mardunMist"), FallAt + FVector(0, 0, 200.f), GetActorRotation(), 1.f, 1.2f); FX->Spawn(TEXT("crack"), FallAt + FVector(0, 0, 300.f), GetActorRotation(), 0.8f, 1.f); }
		LGAudio::Play(this, FallAt, { TEXT("impact_ice_0"), TEXT("impact_ice_1"), TEXT("impact_ice_2") }, 1.f, 0.6f);
		LGTouch::Buzz(this, 70, 0.5f);
		UE_LOG(LogLastGod, Log, TEXT("Puzzle: Fire Makes Ice: the fall pours (%d)"), Core.Pours);
	}
	if (E.bFormed)
	{
		if (FX) FX->Spawn(TEXT("crack"), BridgeXf.GetLocation() + FVector(0, 0, 40.f), GetActorRotation(), 1.f, 1.4f);
		LGAudio::Play(this, BridgeXf.GetLocation(), { TEXT("impact_ice_2") }, 1.f, 0.5f);
		UE_LOG(LogLastGod, Log, TEXT("Puzzle: Fire Makes Ice: the bridge has frozen through"));
	}
	if (E.bMelt)
	{
		if (FX) FX->Spawn(TEXT("mardunMist"), BridgeXf.GetLocation(), GetActorRotation(), 0.6f, 1.f);
		UE_LOG(LogLastGod, Log, TEXT("Puzzle: Fire Makes Ice: the bridge drips away"));
	}
	if (E.bGone) ShowFall(7.f);
	if (E.bSolved) Solved();
}

void ALGFireIce::TickPuzzle(ALGCharacter* A, float Dt, bool bPlay)
{
	if (!bArmed && !bSolvedNow) return;
	// on the bridge: within its footprint and not far under its top
	bool bOn = false;
	if (A && Core.Bridge != LGCore::FireIce::EBridge::None)
	{
		const FVector L = BridgeXf.InverseTransformPosition(A->GetActorLocation());
		bOn = FMath::Abs(L.X) < 620.f && FMath::Abs(L.Y) < 230.f && L.Z > -60.f && L.Z < 300.f;
	}
	const LGCore::FireIce::Events E = Core.Tick(Dt, bPlay, bOn);
	Handle(E);
	ShowBridge();
	if (IsActive() && A && FVector::Dist2D(A->GetActorLocation(), FarAt) < 280.f && FMath::Abs(A->GetActorLocation().Z - FarAt.Z) < 400.f) Handle(Core.OnReachedFar());
	// a fall short of the far side (below the bridge's line): a wrong try the game answers with the checkpoint
	const bool bNowBelow = A && A->GetActorLocation().Z < BridgeXf.GetLocation().Z - 600.f && !bOn;
	if (IsActive() && bNowBelow && !bBelow) Core.OnFellShort();
	bBelow = bNowBelow;
	// level 1's icicle grows out over the gap; drips while the bridge nears its end
	if (Lean) Lean->SetRelativeScale3D(FVector(FMath::Max(0.001f, 0.5f * LeanGrow), FMath::Max(0.001f, 0.5f * LeanGrow), FMath::Max(0.001f, 2.2f * LeanGrow)));
	if (LevelShown >= 1 && LeanGrow < 1.f) LeanGrow = FMath::Min(1.f, LeanGrow + Dt / 6.f);
	if (Core.Dripping() > 0.f && (DripClock -= Dt) <= 0.f)
	{
		DripClock = 0.6f - 0.4f * Core.Dripping();
		if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Spawn(TEXT("crack"), BridgeXf.GetLocation() + FVector(FMath::FRandRange(-400.f, 400.f), 0.f, -30.f), FRotator::ZeroRotator, 0.3f, 0.5f);
	}
	// level 3 (and the button's last step): FIRE pulses while Arin faces the fall in reach
	if (IsActive() && A)
	{
		const bool bFace = InFront(A, FallAt, LGCore::FireIce::FireReachM, LGCore::FireIce::FireConeDeg);
		SetHighlight((Core.Hints.Level >= 3 || Core.Hints.Taps >= 3) && bFace && Core.Bridge == LGCore::FireIce::EBridge::None ? FName(TEXT("IA_Surge")) : FName(NAME_None));
		if (FlareLeft > 0.f && (DripClock -= Dt) <= 0.f)
		{
			DripClock = 0.3f;
			if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Spawn(TEXT("crack"), FallAt + FVector(0, 0, FMath::FRandRange(80.f, 560.f)), FRotator::ZeroRotator, 0.3f, 0.6f);
		}
	}
}

void ALGFireIce::OnLevel(int32 Level)
{
	if (Level == 1) LeanGrow = 0.05f;
}

const TCHAR* ALGFireIce::ButtonStep(int32 Step) const
{
	static const TCHAR* Steps[] = { TEXT("Look at the frozen fall beside the gap"), TEXT("Water freezes fast in this wind"), TEXT("FIRE at the fall, then cross while the ice holds") };
	return Steps[FMath::Clamp(Step - 1, 0, 2)];
}

bool ALGFireIce::BotStep(const ALGCharacter* A, FVector& At, float& StopCm, FVector& FaceAt, FName& Action) const
{
	if (!A || !IsActive()) return false;
	const FVector Axis = BridgeXf.GetRotation().GetForwardVector();
	FVector NearEnd = BridgeXf.GetLocation() + Axis * 520.f, FarEnd = BridgeXf.GetLocation() - Axis * 520.f;
	if (FVector::DistSquared2D(NearEnd, FarAt) < FVector::DistSquared2D(FarEnd, FarAt)) Swap(NearEnd, FarEnd);
	const bool bPast = FVector::Dist2D(A->GetActorLocation(), FarAt) < FVector::Dist2D(NearEnd, FarAt) - 150.f;
	if (Core.IsWalkable())
	{
		// over the bridge end to end, then onto the far side
		Action = NAME_None;
		StopCm = 120.f;
		At = bPast ? FarAt : NearEnd;
		FaceAt = FarAt;
		if (!bPast && FVector::Dist2D(A->GetActorLocation(), NearEnd) < 200.f) At = FarAt;
		return true;
	}
	if (Core.Bridge == LGCore::FireIce::EBridge::Forming) { At = A->GetActorLocation(); StopCm = 50.f; FaceAt = FarAt; Action = NAME_None; return true; }
	// melt the fall: from the near end's side, facing it
	At = FallAt;
	StopCm = 600.f;
	FaceAt = FallAt;
	Action = TEXT("IA_Surge");
	return true;
}

// ---------------------------------------------------------------- P3 · The Three Knots
void ALGThreeKnots::Build(const TSharedPtr<FJsonObject>& O)
{
	Beat = TEXT("seal3");
	FString S;
	O->TryGetStringField(TEXT("seal"), S);
	WallId = FName(*S);
	double Radius = 4.5;
	O->TryGetNumberField(TEXT("radius"), Radius);
	double TY = 0.0, ToY = 0.0;
	const FVector T0 = GroundAt(PBJsVec(O, TEXT("trunk"), &TY)), T1 = GroundAt(PBJsVec(O, TEXT("trunkTo"), &ToY));
	TrunkFrom = FTransform(FRotator(0.f, static_cast<float>(TY), 0.f), T0);
	TrunkTo = FTransform(FRotator(0.f, static_cast<float>(ToY), 0.f), T1);
	UStaticMesh* Cyl = PBShape(TEXT("Cylinder"));
	UStaticMesh* Ball = PBShape(TEXT("Sphere"));
	UStaticMesh* Cube = PBShape(TEXT("Cube"));
	UMaterialInterface* Bark = PBBarkMat();
	UMaterialInterface* Briar = PBBriarMat();
	const FVector C = GetActorLocation();
	for (int32 K = 0; K < LGCore::ThreeKnots::Count; ++K)
	{
		// 120 degrees apart, the first away from the path in (so no one spot holds all three in a Surge's cone)
		const float A = FMath::DegreesToRadians(90.f + 120.f * K);
		KnotAt[K] = GroundAt(C + FVector(FMath::Cos(A), FMath::Sin(A), 0.f) * Radius * 100.f);
		UStaticMeshComponent* Post = Part(Cyl, Bark, KnotAt[K] + FVector(0, 0, 40.f), FRotator::ZeroRotator, FVector(0.7f, 0.7f, 0.8f), true);
		// (a burned stump, and the knot two briar tangles through each other; what hangs on the knot shrinks with it)
		LGSkin::Bare(Post, LGSkin::Fit(Post, LGSkin::Prop(TEXT("tree_stump_01")), LGSkin::Mat(TEXT("/Game/Materials/Forest/MI_Charred_tree_stump_01")), KnotAt[K] + FVector(0, 0, 38.f), FRotator(0.f, 70.f * K, 0.f).Quaternion(), FVector(98.f, 104.f, 92.f)));
		UStaticMeshComponent* Knot = Part(Ball, Briar, KnotAt[K] + FVector(0, 0, 110.f), FRotator(0.f, 37.f * K, 0.f), FVector(1.1f, 1.1f, 0.9f), false);
		Knots.Add(Knot);
		for (int32 J = 0; Knot && J < 2; ++J)
			if (UStaticMeshComponent* T = LGSkin::Fit(Knot, LGSkin::Asset<UStaticMesh>(TEXT("/Game/Environment/Forest/SM_ThornSeal")), Briar, Knot->GetComponentLocation(), Knot->GetComponentQuat() * FRotator(0.f, 90.f * J, 0.f).Quaternion(), FVector(62.f, 124.f, 96.f))) { Grows(T); LGSkin::Bare(Knot, T); }
		// the sap line in the ash, knot to the middle
		for (int32 J = 1; J <= 4; ++J)
		{
			const FVector P = FMath::Lerp(KnotAt[K], T0, J / 5.f);
			UStaticMeshComponent* L = Part(Cube, nullptr, GroundAt(P) + FVector(0, 0, 3.f), (T0 - KnotAt[K]).Rotation(), FVector(0.8f, 0.12f, 0.02f), false);
			Glow(L, PBDimGlow);
			Sap.Add(L);
		}
	}
	Trunk = Part(Cube, Bark, T0 + FVector(0, 0, 55.f), TrunkFrom.Rotator(), FVector(6.f, 1.1f, 1.1f), true);
	if (Trunk) LGSkin::Bare(Trunk, LGSkin::Fit(Trunk, LGSkin::Prop(TEXT("dead_tree_trunk_02")), LGSkin::Mat(TEXT("/Game/Materials/Forest/MI_Charred_dead_tree_trunk_02")), T0 + FVector(0, 0, 53.f), TrunkFrom.GetRotation(), FVector(610.f, 118.f, 116.f)));
	Heart = Part(Ball, nullptr, HeartAt(), FRotator::ZeroRotator, FVector(0.9f), false);
	Glow(Heart, PBEmberGlow);
	if (Heart) Heart->SetVisibility(false);
	// the knots feed the wall from the start: FIRE at it before the beat (from the ravine's far side) only scorches it too
	for (TActorIterator<ALGThornSeal> It(GetWorld()); It; ++It)
		if (It->Id == WallId) { Wall = *It; It->SetGuarded(true); }
}

void ALGThreeKnots::ArmCore(LGCore::HintLadder::ESetting Setting)
{
	Core.Arm(Setting);
	for (TActorIterator<ALGThornSeal> It(GetWorld()); It; ++It)
		if (It->Id == WallId) { Wall = *It; It->SetGuarded(true); }
}

bool ALGThreeKnots::UseTarget(const ALGCharacter* Arin, FVector& OutAt, float& OutRangeCm) const
{
	if (!IsActive() || Core.bTrunkMoved || TrunkT >= 0.f) return false;
	// (the trunk's nearest point, not its middle: a player on the trunk or past its middle faced away from the
	// middle and got no PULL)
	OutAt = Arin ? TrunkPointNear(Arin->GetActorLocation()) : TrunkFrom.GetLocation();
	OutRangeCm = 1400.f;
	return true;
}

bool ALGThreeKnots::BurnPoint(const FVector& From, FVector& OutAt) const
{
	if (!IsActive()) return false;
	if (Core.bTrunkMoved && TrunkT < 0.f) { OutAt = HeartAt(); return true; }
	float Best = 1e12f;
	for (int32 K = 0; K < LGCore::ThreeKnots::Count; ++K)
	{
		if (Core.Dead[K]) continue;
		const float D = static_cast<float>(FVector::DistSquared2D(From, KnotAt[K]));
		if (D < Best) { Best = D; OutAt = KnotAt[K]; }
	}
	return Best < 1e11f;
}

FVector ALGThreeKnots::TrunkPointNear(const FVector& P) const
{
	// the trunk is the 6 m cube along its own X (Build: scale 6 x 1.1 x 1.1)
	const FVector C = TrunkFrom.GetLocation(), X = TrunkFrom.GetRotation().GetForwardVector().GetSafeNormal2D();
	const float S = FMath::Clamp(static_cast<float>(FVector::DotProduct(P - C, X)), -280.f, 280.f);
	return C + X * S;
}

bool ALGThreeKnots::TryUse(ALGCharacter* Arin)
{
	if (!Arin || !IsActive() || Core.bTrunkMoved || TrunkT >= 0.f) return false;
	Handle(Core.OnPullTrunk());
	Puller = Arin;
	TrunkT = 0.f;
	LGAudio::Play(this, TrunkFrom.GetLocation(), { TEXT("clank_2") }, 1.f, 0.8f);
	return true;
}

bool ALGThreeKnots::TryBurn(const FVector& From, float Yaw)
{
	if (!IsActive()) return false;
	const ALGCharacter* A = Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	int32 Bits = 0;
	for (int32 K = 0; K < LGCore::ThreeKnots::Count; ++K)
		if (InFront(A, KnotAt[K], 10.f, 50.f)) Bits |= 1 << K;
	const bool bWall = Wall.IsValid() && InFront(A, Wall->GetActorLocation(), 10.f, 50.f);
	const bool bHeart = Core.bTrunkMoved && TrunkT < 0.f && InFront(A, HeartAt(), 10.f, 50.f);
	Handle(Core.OnFire(Bits, bWall, bHeart));
	return false;
}

void ALGThreeKnots::Handle(const LGCore::ThreeKnots::Events& E)
{
	ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>();
	for (int32 K = 0; K < LGCore::ThreeKnots::Count; ++K)
	{
		if (E.Burned & (1 << K))
		{
			if (Knots.IsValidIndex(K) && Knots[K]) Knots[K]->SetRelativeScale3D(FVector(0.35f, 0.35f, 0.2f));
			if (FX) FX->Spawn(TEXT("fury"), KnotAt[K] + FVector(0, 0, 100.f), FRotator::ZeroRotator, 0.6f, 0.6f);
			LGAudio::Play(this, KnotAt[K], { TEXT("burst") }, 0.7f, 0.8f);
		}
		if (E.Regrew & (1 << K))
		{
			if (Knots.IsValidIndex(K) && Knots[K]) Knots[K]->SetRelativeScale3D(FVector(1.1f, 1.1f, 0.9f));
			LGAudio::Play(this, KnotAt[K], { TEXT("thorn_erupt_0"), TEXT("thorn_erupt_1") }, 0.8f, 0.6f);
			// the sap runs out from under the trunk to it; from level 1 embers jump off the trunk as it passes
			SapT = 0.f;
			SapTo = K;
			if (FX && LevelShown >= 1) FX->Spawn(TEXT("crack"), TrunkFrom.GetLocation() + FVector(0, 0, 90.f), FRotator::ZeroRotator, 0.6f, 0.8f);
		}
	}
	if (E.bFirstFail)
	{
		// the first regrowth: the trunk heaves and a bright pulse runs to the burned knot
		HeaveT = 0.f;
		LGTouch::Buzz(this, 60, 0.5f);
		UE_LOG(LogLastGod, Log, TEXT("Puzzle: The Three Knots: the first knot grows back, the trunk heaves"));
	}
	if (E.bTrunk) UE_LOG(LogLastGod, Log, TEXT("Puzzle: The Three Knots: the trunk dragged aside, the root-heart bare"));
	if (E.bSolved)
	{
		for (int32 K = 0; K < LGCore::ThreeKnots::Count; ++K)
		{
			if (Knots.IsValidIndex(K) && Knots[K]) Knots[K]->SetRelativeScale3D(FVector(0.25f, 0.25f, 0.1f));
			if (FX) FX->Spawn(TEXT("fury"), KnotAt[K] + FVector(0, 0, 100.f), FRotator::ZeroRotator, 0.8f, 0.8f);
		}
		if (FX) FX->Spawn(TEXT("fury"), HeartAt(), FRotator::ZeroRotator, 1.f, 1.f);
		LGAudio::Play(this, HeartAt(), { TEXT("impact_fire_0"), TEXT("impact_fire_1") }, 1.f, 0.5f);
		ShowSolved();
		Solved();
	}
}

void ALGThreeKnots::ShowSolved()
{
	for (UStaticMeshComponent* K : Knots) if (K) K->SetRelativeScale3D(FVector(0.25f, 0.25f, 0.1f));
	for (UStaticMeshComponent* L : Sap) Glow(L, FLinearColor::Black);
	if (Heart) Heart->SetVisibility(false);
	if (Trunk && TrunkT < 0.f) Trunk->SetWorldLocationAndRotation(TrunkTo.GetLocation() + FVector(0, 0, 55.f), TrunkTo.Rotator());
	if (ALGThornSeal* W = Wall.Get()) { W->SetGuarded(false); W->Open(); }
	else
		for (TActorIterator<ALGThornSeal> It(GetWorld()); It; ++It)
			if (It->Id == WallId) { It->SetGuarded(false); It->Open(); }
	SetHighlight(NAME_None);
}

void ALGThreeKnots::TickPuzzle(ALGCharacter* A, float Dt, bool bPlay)
{
	if (IsActive()) Handle(Core.Tick(Dt, bPlay));
	// the trunk dragged aside on the chain
	if (TrunkT >= 0.f && Trunk)
	{
		TrunkT += Dt / 1.2f;
		const float U = FMath::SmoothStep(0.f, 1.f, FMath::Min(TrunkT, 1.f));
		Trunk->SetWorldLocationAndRotation(FMath::Lerp(TrunkFrom.GetLocation(), TrunkTo.GetLocation(), U) + FVector(0, 0, 55.f), FQuat::Slerp(TrunkFrom.GetRotation(), TrunkTo.GetRotation(), U));
		if (ALGCharacter* P = Puller.Get())
			if (ULGTetherComponent* T = P->GetTethers()) T->SetHead(0, TrunkT < 0.95f, Trunk->GetComponentLocation());
		if (TrunkT >= 1.f)
		{
			TrunkT = -1.f;
			if (Heart) Heart->SetVisibility(true);
			if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Spawn(TEXT("crack"), HeartAt(), FRotator::ZeroRotator, 0.8f, 1.f);
		}
	}
	// the heave: a hop of the trunk
	if (HeaveT >= 0.f && Trunk && !Core.bTrunkMoved)
	{
		HeaveT += Dt;
		Trunk->SetWorldLocation(TrunkFrom.GetLocation() + FVector(0, 0, 55.f + 30.f * FMath::Sin(FMath::Min(HeaveT / 0.5f, 1.f) * PI)));
		if (HeaveT > 0.5f) HeaveT = -1.f;
	}
	// the sap lines: dim, a bright pulse running to a knot as it regrows
	if (!bSolvedNow)
	{
		if (SapT >= 0.f) SapT += Dt;
		for (int32 I = 0; I < Sap.Num(); ++I)
		{
			const int32 K = I / 4, J = I % 4;
			float B = 0.15f + 0.1f * FMath::Sin(GetWorld()->GetTimeSeconds() * 3.f + K);
			if (SapT >= 0.f && K == SapTo) B = FMath::Max(B, FMath::Clamp(1.f - FMath::Abs(SapT * 6.f - (4 - J)), 0.f, 1.f));
			if (FlareLeft > 0.f) B = FMath::Max(B, 0.8f);
			Glow(Sap[I], PBSapGlow * B);
		}
		if (SapT > 1.f) SapT = -1.f;
		if (Heart && Heart->IsVisible()) Heart->SetRelativeScale3D(FVector(0.9f + 0.12f * FMath::Sin(GetWorld()->GetTimeSeconds() * 5.f)));
	}
	// level 3 (or the button's last step): PULL pulses facing the trunk, then FIRE facing the bare heart
	if (IsActive() && A)
	{
		FName Want = NAME_None;
		const bool bCue = Core.Hints.Level >= 3 || Core.Hints.Taps >= 2;
		if (bCue && !Core.bTrunkMoved && InFront(A, TrunkFrom.GetLocation(), 14.f, 50.f)) Want = TEXT("IA_Pull");
		else if ((Core.Hints.Level >= 3 || Core.Hints.Taps >= 3) && Core.bTrunkMoved && InFront(A, HeartAt(), 10.f, 50.f)) Want = TEXT("IA_Surge");
		SetHighlight(Want);
	}
}

void ALGThreeKnots::OnLevel(int32 Level)
{
	if (Level == 1 && Trunk) HeaveT = 0.f;
}

const TCHAR* ALGThreeKnots::ButtonStep(int32 Step) const
{
	static const TCHAR* Steps[] = { TEXT("Follow the glowing sap to where it meets"), TEXT("PULL what lies across the meeting point"), TEXT("FIRE at what it hid") };
	return Steps[FMath::Clamp(Step - 1, 0, 2)];
}

bool ALGThreeKnots::BotStep(const ALGCharacter* A, FVector& At, float& StopCm, FVector& FaceAt, FName& Action) const
{
	if (!A || !IsActive()) return false;
	if (TrunkT >= 0.f) { At = A->GetActorLocation(); StopCm = 50.f; FaceAt = HeartAt(); Action = NAME_None; return true; }
	if (!Core.bTrunkMoved) { At = TrunkFrom.GetLocation(); StopCm = 700.f; FaceAt = TrunkFrom.GetLocation(); Action = TEXT("IA_Pull"); return true; }
	At = HeartAt();
	StopCm = 450.f;
	FaceAt = HeartAt();
	Action = TEXT("IA_Surge");
	return true;
}

// ---------------------------------------------------------------- P4 · The Relay Stair
void ALGRelayStair::Build(const TSharedPtr<FJsonObject>& O)
{
	Beat = TEXT("relay");
	BrazierAt = GetActorLocation();
	double LogYaw = 0.0, CradleUp = 2.6, LampUp = 6.0, Width = 4.4;
	const FVector L0 = GroundAt(PBJsVec(O, TEXT("log"), &LogYaw));
	CradleAt = GroundAt(PBJsVec(O, TEXT("cradle"), &CradleUp));
	CradleAt.Z += CradleUp * 100.0;
	LampAt = GroundAt(PBJsVec(O, TEXT("lamp"), &LampUp));
	LampAt.Z += LampUp * 100.0;
	// (the floor of the gateway. The ray from above stopped at the gate's lintel, and the door stood on top of it)
	DoorAt = PBJsVec(O, TEXT("door"), &Width);
	{
		const FVector From(DoorAt.X, DoorAt.Y, GroundAt(DoorAt - FVector(260.f, 0.f, 0.f)).Z + 200.f);
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LGRelayDoor), false, this);
		DoorAt = GetWorld()->LineTraceSingleByObjectType(Hit, From, From - FVector(0, 0, 600.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q) ? FVector(Hit.ImpactPoint) : From - FVector(0, 0, 200.f);
	}
	DoorWidth = static_cast<float>(Width);
	LogFrom = FTransform(FRotator(0.f, static_cast<float>(LogYaw), 0.f), L0 + FVector(0, 0, 25.f));
	UStaticMesh* Cyl = PBShape(TEXT("Cylinder"));
	UStaticMesh* Ball = PBShape(TEXT("Sphere"));
	UStaticMesh* Cube = PBShape(TEXT("Cube"));
	UStaticMesh* Cone = PBShape(TEXT("Cone"));
	UMaterialInterface* Briar = PBBriarMat();
	UMaterialInterface* Iron = PBIronMat();
	// the brazier at the stair's foot
	Brazier = Part(Cyl, Iron, BrazierAt + FVector(0, 0, 45.f), FRotator::ZeroRotator, FVector(0.9f, 0.9f, 0.9f), true);
	// (an iron bowl on a stem in a ring of stones)
	if (UStaticMeshComponent* Bowl = LGSkin::Fit(Brazier, Cyl, Iron, BrazierAt + FVector(0, 0, 84.f), FQuat::Identity, FVector(86.f, 86.f, 12.f)))
	{
		LGSkin::Bare(Brazier, Bowl);
		LGSkin::Fit(Brazier, Cyl, Iron, BrazierAt + FVector(0, 0, 73.f), FQuat::Identity, FVector(58.f, 58.f, 12.f));
		LGSkin::Fit(Brazier, Cyl, Iron, BrazierAt + FVector(0, 0, 38.f), FQuat::Identity, FVector(13.f, 13.f, 78.f));
		LGSkin::Hang(Brazier, LGSkin::Prop(TEXT("stone_fire_pit")), nullptr, BrazierAt - FVector(0, 0, 3.f), FRotator(0.f, 25.f, 0.f), FVector(0.75f));
	}
	BrazierFlame = Part(Cone, nullptr, BrazierAt + FVector(0, 0, 120.f), FRotator::ZeroRotator, FVector(0.6f, 0.6f, 0.9f), false);
	Glow(BrazierFlame, PBEmberGlow);
	if (BrazierFlame) BrazierFlame->SetVisibility(false);
	// the runner: briar from the brazier up to the break, and from the break up the gate column to the lamp
	auto Runner = [&](const FVector& From, const FVector& To, int32 N, TArray<TObjectPtr<UStaticMeshComponent>>& Out)
	{
		for (int32 K = 0; K < N; ++K)
		{
			const FVector P = FMath::Lerp(From, To, (K + 0.5f) / N);
			const FRotator R = (To - From).Rotation() + FRotator(-90.f, 0.f, 0.f);
			Out.Add(Part(Cyl, Briar, P, R, FVector(0.12f, 0.12f, FVector::Dist(From, To) / N / 100.f * 1.05f), false));
		}
	};
	const FVector BreakLow = CradleAt - (CradleAt - BrazierAt).GetSafeNormal() * 110.f;
	const FVector BreakHigh = CradleAt + (LampAt - CradleAt).GetSafeNormal() * 110.f;
	Runner(BrazierAt + FVector(0, 0, 90.f), BreakLow, 8, Lower);
	Runner(BreakHigh, LampAt - FVector(0, 0, 40.f), 8, Upper);
	// the cradle in the break, the dry log on the ledge below it
	Part(Cyl, Iron, CradleAt - FVector(0, 0, 30.f), (LampAt - BrazierAt).Rotation() + FRotator(0.f, 90.f, 90.f), FVector(0.7f, 0.7f, 0.05f), false);
	// (and the iron post that carries it, 30 cm in the ground: the dish hung in the air. No collision, as the dish)
	const float PostCm = static_cast<float>(CradleUp) * 100.f;
	Part(Cyl, Iron, CradleAt - FVector(0, 0, 30.f + PostCm * 0.5f), FRotator::ZeroRotator, FVector(0.1f, 0.1f, PostCm / 100.f), false);
	LogTo = FTransform((BreakHigh - BreakLow).Rotation(), CradleAt);
	Log = Part(Cube, PBBarkMat(), LogFrom.GetLocation(), LogFrom.Rotator(), FVector(2.2f, 0.45f, 0.45f), true);
	if (Log) LGSkin::Bare(Log, LGSkin::Fit(Log, LGSkin::Prop(TEXT("dead_tree_trunk_02")), LGSkin::Mat(TEXT("/Game/Materials/Forest/MI_Charred_dead_tree_trunk_02")), LogFrom.GetLocation(), LogFrom.GetRotation(), FVector(228.f, 46.f, 46.f)));
	LogFlame = Part(Cone, nullptr, LogFrom.GetLocation() + FVector(0, 0, 60.f), FRotator::ZeroRotator, FVector(0.4f, 0.4f, 0.6f), false);
	Glow(LogFlame, PBEmberGlow);
	if (LogFlame) LogFlame->SetVisibility(false);
	// the hearth-lamp over the gate, dark for 23 years, and the gate itself
	// (a small flame in a cage of two iron rings, not a ball)
	Lamp = Part(Ball, nullptr, LampAt, FRotator::ZeroRotator, FVector(0.35f), false);
	for (int32 K = 0; Lamp && K < 2; ++K) LGSkin::Fit(Lamp, LGSkin::Asset<UStaticMesh>(TEXT("/Game/Tethers/SM_TetherCuff")), Iron, LampAt, FRotator(0.f, 90.f * K, 0.f).Quaternion(), FVector(9.f, 72.f, 72.f));
	Glow(Lamp, PBDimGlow);
	LampLight = NewObject<UPointLightComponent>(this);
	LampLight->SetupAttachment(Base);
	LampLight->RegisterComponent();
	LampLight->SetWorldLocation(LampAt);
	LampLight->SetIntensityUnits(ELightUnits::Candelas);
	LampLight->SetIntensity(0.f);
	LampLight->SetLightColor(FLinearColor(1.f, 0.5f, 0.15f));
	LampLight->SetAttenuationRadius(900.f);
	LampLight->SetCastShadows(false);
	// (thin along the path, as wide as the gap between the gate's columns: JS x is UE Y)
	Door = Part(Cube, PBStoneMat(), DoorAt + FVector(0, 0, 210.f), FRotator::ZeroRotator, FVector(0.4f, DoorWidth, 4.2f), true);
	// (two courses of the castle's wall, their good side to the way he comes; they sink with it)
	if (UStaticMesh* Course = Door ? LGSkin::Scan(TEXT("castle_wall_sbxuw")) : nullptr)
		for (int32 K = 0; K < 4; ++K)
			LGSkin::Bare(Door, LGSkin::Fit(Door, Course, nullptr, DoorAt + FVector(0.f, (K % 2 ? 0.25f : -0.25f) * DoorWidth * 100.f, K / 2 ? 312.f : 104.f), FRotator(0.f, 90.f, 0.f).Quaternion(), FVector(DoorWidth * 54.f, 46.f, 222.f)));
}

void ALGRelayStair::Light(UStaticMeshComponent* C, bool bOn)
{
	if (!C) return;
	if (bOn) Glow(C, PBEmberGlow);
	else if (UMaterialInterface* B = PBBriarMat()) C->SetMaterial(0, B);
}

// the fire runs along the briar and leaves it black: only its front glows (the whole runner did, for good: a flat orange
// bar from the lamp over the gate down to the bowls). Lit < 0: burnt out
void ALGRelayStair::Run(const TArray<TObjectPtr<UStaticMeshComponent>>& Runner, int32 Lit)
{
	for (int32 K = 0; K < Runner.Num(); ++K) Light(Runner[K], LGCore::RelayStair::FrontGlows(K, Lit));
}

// the game's own fire where a cone of one even orange stood; it goes with the cone (the log is carried)
void ALGRelayStair::Kindle(UStaticMeshComponent* Cone, float Radius, float Tall)
{
	if (!Cone) return;
	if (!LGFlames::On()) { Cone->SetVisibility(true); return; }
	Cone->SetVisibility(false);
	if (Cone->GetNumChildrenComponents() > 0) return;
	const float Foot = 50.f * Cone->GetComponentScale().Z;
	LGFlames::Light(this, Cone, NAME_None, Cone->GetComponentLocation() - FVector(0.f, 0.f, Foot), 0.f, LGCore::Flames::Bed(Radius, Tall, LGFlames::Low(), static_cast<int32>(GetUniqueID() & 255), false));
}

bool ALGRelayStair::UseTarget(const ALGCharacter* Arin, FVector& OutAt, float& OutRangeCm) const
{
	if (!IsActive() || Core.bLogPlaced || Core.bLogMoving) return false;
	OutAt = LogFrom.GetLocation();
	OutRangeCm = 1400.f;
	return true;
}

bool ALGRelayStair::TryUse(ALGCharacter* Arin)
{
	if (!Arin || !IsActive()) return false;
	const LGCore::RelayStair::Events E = Core.OnPullLog();
	if (!E.bLogMoving) return false;
	Puller = Arin;
	LogT = 0.f;
	LGAudio::Play(this, LogFrom.GetLocation(), { TEXT("clank_2") }, 1.f, 0.8f);
	Handle(E);
	return true;
}

bool ALGRelayStair::TryBurn(const FVector& From, float Yaw)
{
	if (!IsActive()) return false;
	const ALGCharacter* A = Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	const FVector LogNow = Log ? Log->GetComponentLocation() : LogFrom.GetLocation();
	Handle(Core.OnFire(InFront(A, BrazierAt, 10.f, 50.f), InFront(A, LogNow, 10.f, 50.f), InFront(A, LampAt, 14.f, 40.f)));
	return false;
}

void ALGRelayStair::Handle(const LGCore::RelayStair::Events& E)
{
	ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>();
	if (E.bBrazier)
	{
		Kindle(BrazierFlame, 0.3f, 0.75f);
		if (FX) FX->Spawn(TEXT("fury"), BrazierAt + FVector(0, 0, 100.f), FRotator::ZeroRotator, 0.7f, 0.7f);
		LGAudio::Play(this, BrazierAt, { TEXT("fire_surge_0"), TEXT("fire_surge_1") }, 1.f, 0.4f);
		UE_LOG(LogLastGod, Log, TEXT("Puzzle: The Relay Stair: the brazier catches, the runner burns up toward the break"));
	}
	if (E.bLogLit)
	{
		Kindle(LogFlame, 0.24f, 0.55f);
		if (FX && Log) FX->Spawn(TEXT("fury"), Log->GetComponentLocation(), FRotator::ZeroRotator, 0.5f, 0.5f);
		UE_LOG(LogLastGod, Log, TEXT("Puzzle: The Relay Stair: the log burns"));
	}
	if (E.bReachedGap) UE_LOG(LogLastGod, Log, TEXT("Puzzle: The Relay Stair: the runner gutters at the break"));
	if (E.bLogPlaced) UE_LOG(LogLastGod, Log, TEXT("Puzzle: The Relay Stair: the log sits in the cradle"));
	if (E.bCross) LGAudio::Play(this, CradleAt, { TEXT("fire_surge_0") }, 1.f, 0.4f);
	if (E.bMiss && FX)
	{
		// FIRE thrown up at the lamp falls short: sparks drop back down
		const ALGCharacter* A = Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
		if (A && InFront(A, LampAt, 14.f, 40.f)) FX->Spawn(TEXT("crack"), FMath::Lerp(A->GetActorLocation(), LampAt, 0.5f) - FVector(0, 0, 100.f), FRotator::ZeroRotator, 0.5f, 0.6f);
	}
	if (E.bSolved)
	{
		if (FX) FX->Spawn(TEXT("fury"), LampAt, FRotator::ZeroRotator, 1.f, 1.f);
		LGAudio::Play(this, LampAt, { TEXT("impact_fire_0"), TEXT("impact_fire_1") }, 1.f, 0.5f);
		ShowSolved();
		Solved();
	}
}

void ALGRelayStair::ShowSolved()
{
	Run(Lower, -1);
	Run(Upper, -1);
	Kindle(BrazierFlame, 0.3f, 0.75f);
	if (Log && LogT < 0.f) Log->SetWorldLocationAndRotation(LogTo.GetLocation(), LogTo.Rotator());
	if (LogFlame && Log) { LogFlame->SetWorldLocation(Log->GetComponentLocation() + FVector(0, 0, 50.f)); Kindle(LogFlame, 0.24f, 0.55f); }
	Glow(Lamp, PBEmberGlow * 1.5f);
	if (LampLight) LampLight->SetIntensity(40.f);
	if (Door) Door->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (bQuiet) { DoorSink = 1.f; if (Door) Door->SetVisibility(false, true); }
	SetHighlight(NAME_None);
}

void ALGRelayStair::TickPuzzle(ALGCharacter* A, float Dt, bool bPlay)
{
	if (IsActive()) Handle(Core.Tick(Dt, bPlay));
	// the log rising into the cradle on the chain
	if (LogT >= 0.f && Log)
	{
		LogT += Dt / 1.2f;
		const float U = FMath::SmoothStep(0.f, 1.f, FMath::Min(LogT, 1.f));
		const FVector P = FMath::Lerp(LogFrom.GetLocation(), LogTo.GetLocation(), U) + FVector(0, 0, 80.f * FMath::Sin(U * PI));
		Log->SetWorldLocationAndRotation(P, FQuat::Slerp(LogFrom.GetRotation(), LogTo.GetRotation(), U));
		if (LogFlame) LogFlame->SetWorldLocation(P + FVector(0, 0, 50.f));
		if (ALGCharacter* Pl = Puller.Get())
			if (ULGTetherComponent* T = Pl->GetTethers()) T->SetHead(0, LogT < 0.95f, P);
		if (LogT >= 1.f) { LogT = -1.f; Handle(Core.OnLogPlaced()); }
	}
	// the runner's burning front, and the sparks it drops at the break onto the log's ledge
	if (!bSolvedNow)
	{
		const int32 Lit = FMath::RoundToInt(Core.RunFront() * Lower.Num());
		if (Lit != LitLow) { LitLow = Lit; Run(Lower, Lit); }
		const int32 Up = Core.CrossT >= 0.f ? FMath::RoundToInt(FMath::Clamp(Core.CrossT / LGCore::RelayStair::CrossSeconds, 0.f, 1.f) * Upper.Num()) : 0;
		if (Up != LitUp) { LitUp = Up; Run(Upper, Up); }
		if ((SparkClock -= Dt) <= 0.f)
		{
			SparkClock = 0.8f;
			ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>();
			if (FX && Core.AtGap() && !Core.bLogPlaced) FX->Spawn(TEXT("crack"), CradleAt - FVector(0, 0, 60.f), FRotator::ZeroRotator, 0.3f, 0.5f);
			// level 1: the sparks reach the log and it smokes for a moment
			if (FX && LevelShown >= 1 && !Core.bLogPlaced && !Core.bLogLit && Log && FMath::FRand() < 0.35f) FX->Spawn(TEXT("crack"), Log->GetComponentLocation() + FVector(0, 0, 30.f), FRotator::ZeroRotator, 0.35f, 0.5f);
		}
	}
	// the gate sinks into the stair once the lamp burns
	if (bSolvedNow && Door && DoorSink < 1.f)
	{
		DoorSink = FMath::Min(1.f, DoorSink + Dt / 2.f);
		Door->SetWorldLocation(DoorAt + FVector(0, 0, 210.f - 430.f * DoorSink));
		if (DoorSink >= 1.f) Door->SetVisibility(false, true);
	}
	if (IsActive() && A)
	{
		const bool bCue = Core.Hints.Level >= 3 || Core.Hints.Taps >= 3;
		SetHighlight(bCue && !Core.bLogPlaced && !Core.bLogMoving && InFront(A, LogFrom.GetLocation(), 14.f, 50.f) ? FName(TEXT("IA_Pull")) : FName(NAME_None));
	}
}

void ALGRelayStair::OnLevel(int32 Level)
{
	if (Level == 1) SparkClock = 0.f;
}

const TCHAR* ALGRelayStair::ButtonStep(int32 Step) const
{
	static const TCHAR* Steps[] = { TEXT("Look where the dry runner breaks"), TEXT("Something here could bridge the break"), TEXT("PULL the log into the gap") };
	return Steps[FMath::Clamp(Step - 1, 0, 2)];
}

bool ALGRelayStair::BotStep(const ALGCharacter* A, FVector& At, float& StopCm, FVector& FaceAt, FName& Action) const
{
	if (!A || !IsActive()) return false;
	if (!Core.bBrazierLit) { At = BrazierAt; StopCm = 450.f; FaceAt = BrazierAt; Action = TEXT("IA_Surge"); return true; }
	if (!Core.bLogPlaced && !Core.bLogMoving) { At = LogFrom.GetLocation(); StopCm = 600.f; FaceAt = LogFrom.GetLocation(); Action = TEXT("IA_Pull"); return true; }
	At = A->GetActorLocation();
	StopCm = 50.f;
	FaceAt = LampAt;
	Action = NAME_None;
	return true;
}

// ---------------------------------------------------------------- the secrets
ALGSecret::ALGSecret()
{
	PrimaryActorTick.TickGroup = TG_PostPhysics;
}

FVector ALGSecret::RingAt() const
{
	return GetActorLocation() + FVector(0, 0, 330.f);
}

void ALGSecret::Build(const FString& Kind)
{
	bStump = Kind == TEXT("stump");
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	UStaticMesh* Ball = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	UMaterialInterface* Iron = PBIronMat();
	UMaterialInterface* Stonem = PBStoneMat();
	UMaterialInterface* G = PBGlowMat();
	// the rune stone, its carved mark dark until it is lit
	Stone = AddPart(Cube, Stonem, FVector(0, 0, 70.f), FRotator(0.f, 0.f, 3.f), FVector(0.9f, 0.45f, 1.4f), true);
	Mark = AddPart(Ball, nullptr, FVector(-24.f, 0, 95.f), FRotator::ZeroRotator, FVector(0.28f, 0.28f, 0.28f), false);
	if (Mark && G) if (UMaterialInstanceDynamic* M = Mark->CreateDynamicMaterialInstance(0, G)) M->SetVectorParameterValue(TEXT("Glow"), PBDimGlow);
	if (bStump)
	{
		// a burnt stump over its root-heart, dragged aside on the chain
		Stump = AddPart(Cyl, PBBarkMat(), FVector(-150.f, 0, 45.f), FRotator::ZeroRotator, FVector(0.9f, 0.9f, 0.9f), true);
		Heart = AddPart(Ball, nullptr, FVector(-150.f, 0, 25.f), FRotator::ZeroRotator, FVector(0.6f), false);
		if (Heart && G) if (UMaterialInstanceDynamic* M = Heart->CreateDynamicMaterialInstance(0, G)) M->SetVectorParameterValue(TEXT("Glow"), PBEmberGlow);
		if (Heart) Heart->SetVisibility(false);
	}
	else
	{
		// a rooted ring on a leaning iron post over the stone (the Bellward rule: rusted, wound round, ember-lit)
		AddPart(Cyl, Iron, FVector(30.f, 0, 170.f), FRotator(0.f, 0.f, 0.f), FVector(0.12f, 0.12f, 3.2f), true);
		AddPart(Cyl, Iron, FVector(0, 0, 330.f), FRotator(90.f, 0.f, 0.f), FVector(0.42f, 0.42f, 0.06f), false);
		if (UStaticMeshComponent* E = AddPart(Ball, nullptr, FVector(0, 0, 330.f), FRotator::ZeroRotator, FVector(0.2f), false))
			if (G) if (UMaterialInstanceDynamic* M = E->CreateDynamicMaterialInstance(0, G)) M->SetVectorParameterValue(TEXT("Glow"), PBEmberGlow * 0.5f);
	}
	const ULGSaveSubsystem* S = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
	if (S && S->HasSecret(Id.ToString())) Found(false);
}

bool ALGSecret::UseTarget(const ALGCharacter* Arin, FVector& OutAt, float& OutRangeCm) const
{
	if (IsDone() || !Arin) return false;
	if (bStump)
	{
		if (bStumpMoved || StumpT >= 0.f) return false;
		OutAt = GetActorTransform().TransformPosition(FVector(-150.f, 0, 45.f));
		OutRangeCm = 1400.f;
		return true;
	}
	if (Ring.Hold.IsTaut() || Ring.Hold.IsRunning()) return false;
	OutAt = RingAt();
	OutRangeCm = LGCore::TautHold::MaxRangeM * 100.f;
	return true;
}

bool ALGSecret::TryUse(ALGCharacter* Arin)
{
	if (!Arin || IsDone()) return false;
	if (bStump)
	{
		if (bStumpMoved || StumpT >= 0.f) return false;
		StumpT = 0.f;
		Holder = Arin;
		LGAudio::Play(this, GetActorLocation(), { TEXT("clank_2") }, 1.f, 0.8f);
		return true;
	}
	const FVector D = (RingAt() - Arin->GetActorLocation()) * FVector(1, 1, 0);
	const float Off = FMath::Abs(FMath::FindDeltaAngleDegrees(Arin->GetActorRotation().Yaw, D.Rotation().Yaw));
	if (!Ring.OnPull(static_cast<float>(D.Size()) / 100.f, Off)) return false;
	Holder = Arin;
	HoldAt = Arin->GetActorLocation();
	RollsAt = Arin->GetActionCounts().FindRef(TEXT("roll"));
	// (as at the Bellward Seal, the push he ran up with does not tear the chain loose)
	const FVector2D Stick = Arin->GetMoveInput();
	Ring.Hold.StickAtHook(static_cast<float>(Stick.X), static_cast<float>(Stick.Y));
	Arin->Plant();
	Arin->GetCharacterMovement()->StopMovementImmediately();
	LGAudio::Event(this, TEXT("hook_bite"), RingAt(), 0.9f, TEXT("secret ring"));
	LGTouch::Buzz(this, 80, 0.6f);
	return true;
}

bool ALGSecret::TryBurn(const FVector& From, float Yaw)
{
	if (IsDone()) return false;
	const ALGCharacter* A = Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (bStump)
	{
		const FVector H = GetActorTransform().TransformPosition(FVector(-150.f, 0, 25.f));
		if (bStumpMoved && A && FVector::Dist2D(A->GetActorLocation(), H) < 1000.f && FMath::Abs(FMath::FindDeltaAngleDegrees(A->GetActorRotation().Yaw, (H - A->GetActorLocation()).Rotation().Yaw)) < 50.f) Found(true);
		return false;
	}
	if (Holder.IsValid() && Ring.Hold.IsTaut())
	{
		if (Ring.OnFire()) LGAudio::Play(this, Holder->GetActorLocation(), { TEXT("fire_surge_0"), TEXT("fire_surge_1") }, 1.f, 0.4f);
		else LetGo();
	}
	return false;
}

void ALGSecret::LetGo()
{
	Ring.Hold.Release();
	if (ALGCharacter* A = Holder.Get())
		if (ULGTetherComponent* T = A->GetTethers()) T->SetHead(1, false, RingAt());
	Holder.Reset();
}

void ALGSecret::Found(bool bLoud)
{
	if (bFound) return;
	bFound = true;
	Ring.bFound = true;
	if (Mark)
		if (UMaterialInstanceDynamic* M = Cast<UMaterialInstanceDynamic>(Mark->GetMaterial(0))) M->SetVectorParameterValue(TEXT("Glow"), PBEmberGlow * (bLoud ? 2.f : 1.f));
	if (Heart) Heart->SetVisibility(false);
	if (!bLoud) return;
	if (ALGCharacter* A = Holder.Get())
		if (ULGTetherComponent* T = A->GetTethers()) T->SetHead(1, false, RingAt());
	ULGSaveSubsystem* S = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
	const ALGGameMode* M = GetWorld()->GetAuthGameMode<ALGGameMode>();
	if (S) S->MarkSecret(UTF8_TO_TCHAR(LG::RuleWord(Id).c_str()), M && !M->IsAutomated());
	std::vector<std::string> All;
	if (S && S->GetSave()) for (const FString& X : S->GetSave()->Secrets) All.push_back(TCHAR_TO_UTF8(*X));
	const std::string Key = LG::RuleWord(Id);
	if (std::find(All.begin(), All.end(), Key) == All.end()) All.push_back(Key);
	ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>();
	if (P)
	{
		P->Toast(UTF8_TO_TCHAR(LGCore::Secrets::FoundToast(Key, All).c_str()), ULGProgressSubsystem::Amber, 4.f);
		P->SpawnOrbs(GetActorLocation() + FVector(0, 0, 80.f), 0, 1, 6, 5);
		P->Note(TEXT("secret"));
	}
	if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Spawn(TEXT("shockwave"), GetActorLocation(), GetActorRotation(), 0.6f, 1.f);
	LGAudio::Play(this, GetActorLocation(), { TEXT("impact_fire_0") }, 0.9f, 0.5f);
	// S2: the bell rings under the ice, and Saska remembers it
	if (Key == LGCore::Secrets::Bell)
		if (const ALGGameMode* Gm = GetWorld()->GetAuthGameMode<ALGGameMode>())
			if (ALGChapterDirector* D = Gm->GetDirector()) D->RunScene(TEXT("s2_found"));
	UE_LOG(LogLastGod, Log, TEXT("Secret: %s found"), *Id.ToString());
}

void ALGSecret::Tick(float Dt)
{
	Super::Tick(Dt);
	ALGCharacter* A = Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	// the shimmer within 5 m: something is here
	if (A && LGCore::Secrets::Shimmer(static_cast<float>(FVector::Dist2D(A->GetActorLocation(), GetActorLocation())) / 100.f, IsDone()) && (ShimmerClock -= Dt) <= 0.f)
	{
		ShimmerClock = 1.2f;
		if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>())
			FX->Spawn(TEXT("crack"), GetActorLocation() + FVector(FMath::FRandRange(-120.f, 120.f), FMath::FRandRange(-120.f, 120.f), FMath::FRandRange(80.f, 220.f)), FRotator::ZeroRotator, 0.2f, 0.4f);
	}
	if (bStump && StumpT >= 0.f && Stump)
	{
		StumpT += Dt / 1.f;
		const float U = FMath::SmoothStep(0.f, 1.f, FMath::Min(StumpT, 1.f));
		Stump->SetRelativeLocationAndRotation(FVector(-150.f, 160.f * U, 45.f - 20.f * U), FRotator(0.f, 0.f, 80.f * U));
		if (ALGCharacter* H = Holder.Get())
			if (ULGTetherComponent* T = H->GetTethers()) T->SetHead(0, StumpT < 0.95f, Stump->GetComponentLocation());
		if (StumpT >= 1.f) { StumpT = -1.f; bStumpMoved = true; if (Heart) Heart->SetVisibility(true); }
	}
	if (bStump || IsDone()) return;
	// the rooted ring's taut hold: it lets go on the stick, a roll or a step; the ember runs down to the stone
	ALGCharacter* H = Holder.Get();
	if (Ring.Hold.IsTaut())
	{
		const FVector2D Stick = H ? H->GetMoveInput() : FVector2D::ZeroVector;
		const bool bLeft = !H || Ring.Hold.StickLetsGo(static_cast<float>(Stick.X), static_cast<float>(Stick.Y)) || FVector::Dist2D(H->GetActorLocation(), HoldAt) > 80.f || H->GetActionCounts().FindRef(TEXT("roll")) > RollsAt || H->IsCinematic();
		if (bLeft) { LetGo(); return; }
		H->Plant();
		if (ULGTetherComponent* T = H->GetTethers()) T->SetHead(1, true, RingAt());
	}
	if (Ring.Hold.IsRunning() && H)
		if (ULGTetherComponent* T = H->GetTethers())
		{
			T->SetHead(1, true, RingAt());
			if ((SparkClock -= Dt) <= 0.f) { SparkClock = 0.1f; T->BrandHit(FMath::Lerp(H->GetActorLocation() + FVector(0, 0, 110.f), RingAt(), FMath::Clamp(Ring.Fire.Front(), 0.f, 1.f))); }
		}
	if (Ring.Tick(Dt)) Found(true);
}
