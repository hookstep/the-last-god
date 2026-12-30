// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// QA for the story staging (LGCore::Stage): the scene gate's start tour and air tour (LGStoryTour.h).
#include "LGStoryTour.h"
#include "LastGod.h"
#include "LGChapter.h"
#include "LGCharacter.h"
#include "LGCore/LGLookPlan.h"
#include "LGEnemy.h"
#include "LGGameMode.h"
#include "LGPuzzle.h"
#include "LGTypes.h"

#include "Dom/JsonObject.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if !UE_BUILD_SHIPPING
namespace
{
	// the view pitches each airborne moment is tried from (degrees: level, down at him, up at him)
	constexpr float AirPitches[] = { -6.f, -35.f, 18.f };
	constexpr int32 NumAirPitches = 3;
	struct FTour
	{
		bool bRead = false, bYaw = false, bAirTour = false;
		FString StartDir, AirDir, AuditDir;
		int32 Phase = 0, K = -1, Count = 0, Scenes = 0, NoScene = 0, Shots = 0;
		float T = 0.f, Held = -1.f, Yaw = 0.f, Glide0 = 0.f;
		int32 YawN = 0;
		TArray<int32> Items;
		TArray<ELGStage> Ch1;
		TArray<TWeakObjectPtr<ALGTetherAnchor>> Anchors;
	};
	// (named Tour, not S: in a unity file with LGSurgeFX.cpp a namespace-level S shadows its locals)
	FTour Tour;

	void Read()
	{
		if (Tour.bRead) return;
		Tour.bRead = true;
		const TCHAR* C = LGLaunch::Line();
		FParse::Value(C, TEXT("devStartTour="), Tour.StartDir);
		Tour.bAirTour = FParse::Value(C, TEXT("devAirTour="), Tour.AirDir);
		FParse::Value(C, TEXT("devSceneAudit="), Tour.AuditDir);
		Tour.bYaw = !Tour.StartDir.IsEmpty() || FParse::Param(C, TEXT("devSceneYawRandom"));
		// (the scene audit's chapter bot also records the airborne rows into its own folder)
		if (Tour.AirDir.IsEmpty() && !Tour.AuditDir.IsEmpty()) Tour.AirDir = Tour.AuditDir;
		for (const FString* D : { &Tour.StartDir, &Tour.AirDir }) if (!D->IsEmpty()) IFileManager::Get().MakeDirectory(**D, true);
	}

	bool Num2(const TSharedPtr<FJsonObject>& O, const TCHAR* Key, double& X, double& Z)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (!O.IsValid() || !O->TryGetArrayField(Key, A) || A->Num() < 2) return false;
		X = (*A)[0]->AsNumber();
		Z = (*A)[1]->AsNumber();
		return true;
	}

	bool HasScene(const TSharedPtr<FJsonObject>& B)
	{
		const TArray<TSharedPtr<FJsonValue>>* Enter = nullptr;
		if (!B->TryGetArrayField(TEXT("enter"), Enter)) return false;
		bool bSeq = false;
		for (const TSharedPtr<FJsonValue>& V : *Enter)
			if (const TSharedPtr<FJsonObject> A = V->AsObject())
			{
				if (A->HasField(TEXT("travel")) || A->HasField(TEXT("end"))) return false;
				bSeq |= A->HasField(TEXT("sequence"));
			}
		return bSeq;
	}

	void Finish(UWorld* W, const FString& Dir, const FString& What)
	{
		FFileHelper::SaveStringToFile(What, *(Dir / TEXT("tour-done.txt")));
		UE_LOG(LogLastGod, Log, TEXT("StoryTour: done, %s"), *What);
		Tour.Phase = 99;
		FGenericPlatformMisc::RequestExit(false);
	}
}

bool LGStoryTour::RandomYaw() { Read(); return Tour.bYaw; }
float LGStoryTour::NextYaw()
{
	// the golden angle round the circle: every scene a different way, the same ways on every run
	Tour.Yaw = FMath::Fmod(97.f + 137.508f * static_cast<float>(++Tour.YawN), 360.f) - 180.f;
	return Tour.Yaw;
}
float LGStoryTour::LastYaw() { return Tour.Yaw; }
const FString& LGStoryTour::AirDir() { Read(); return Tour.AirDir; }
const FString& LGStoryTour::StartDir() { Read(); return Tour.StartDir.IsEmpty() ? Tour.AuditDir : Tour.StartDir; }
bool LGStoryTour::HoldsBeats() { Read(); return !Tour.StartDir.IsEmpty() || Tour.bAirTour; }

// part 12 (LGCore::Looks::BeginsAt): the place where an "until" is fulfilled, one of "all" too; "block": the strike mark or the
// far end of the saltway of that id (a boat is hauled from where he stands, and is no place to stand)
static bool EndsAt(const TSharedPtr<FJsonObject>& Until, const TSharedPtr<FJsonObject>& Items, double& X, double& Z)
{
	if (!Until.IsValid()) return false;
	if (Num2(Until, TEXT("reach"), X, Z) || Num2(Until, TEXT("interact"), X, Z)) return true;
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (Until->TryGetArrayField(TEXT("all"), List)) for (const TSharedPtr<FJsonValue>& V : *List) if (EndsAt(V->AsObject(), Items, X, Z)) return true;
	FString Id, Own;
	if (!Items.IsValid() || !Until->TryGetStringField(TEXT("block"), Id)) return false;
	for (const TCHAR* Key : { TEXT("strikes"), TEXT("saltways") })
		if (Items->TryGetArrayField(Key, List))
			for (const TSharedPtr<FJsonValue>& V : *List)
			{
				const TSharedPtr<FJsonObject> E = V->AsObject();
				if (!E.IsValid() || !E->TryGetStringField(TEXT("id"), Own) || Own != Id) continue;
				const TArray<TSharedPtr<FJsonValue>>* Land = nullptr;
				if (!E->TryGetArrayField(TEXT("land"), Land)) return E->TryGetNumberField(TEXT("x"), X) && E->TryGetNumberField(TEXT("z"), Z);
				const TArray<TSharedPtr<FJsonValue>>* Last = nullptr;
				if (!Land->Num() || !Land->Last()->TryGetArray(Last) || Last->Num() < 2) return false;
				X = (*Last)[0]->AsNumber();
				Z = (*Last)[1]->AsNumber();
				return true;
			}
	return false;
}

bool LGStoryTour::TriggerAt(const TArray<TSharedPtr<FJsonObject>>& Beats, int32 I, double& X, double& Z, const TSharedPtr<FJsonObject>& Root)
{
	if (Root.IsValid() && Root->HasField(TEXT("seaY")))
	{
		using LGCore::Looks::FMark;
		const TSharedPtr<FJsonObject>* Items = nullptr;
		Root->TryGetObjectField(TEXT("items"), Items);
		const auto Placed = [](const TSharedPtr<FJsonObject>& B, const TCHAR* Side)
		{
			FMark M;
			const TArray<TSharedPtr<FJsonValue>>* Acts = nullptr;
			if (B->TryGetArrayField(Side, Acts)) for (const TSharedPtr<FJsonValue>& V : *Acts) if (V->AsObject().IsValid()) M.bHas |= Num2(V->AsObject(), TEXT("place"), M.X, M.Z);
			return M;
		};
		std::vector<LGCore::Looks::FStretch> Way;
		for (const TSharedPtr<FJsonObject>& B : Beats)
		{
			LGCore::Looks::FStretch S;
			const TSharedPtr<FJsonObject>* U = nullptr;
			S.Enter = Placed(B, TEXT("enter"));
			S.Exit = Placed(B, TEXT("exit"));
			S.Until.bHas = B->TryGetObjectField(TEXT("until"), U) && EndsAt(*U, Items ? *Items : nullptr, S.Until.X, S.Until.Z);
			S.Save.bHas = Num2(B, TEXT("checkpoint"), S.Save.X, S.Save.Z) || Num2(B, TEXT("retry"), S.Save.X, S.Save.Z);
			Way.push_back(S);
		}
		const FMark At = LGCore::Looks::BeginsAt(Way, I);
		X = At.X;
		Z = At.Z;
		return At.bHas;
	}
	if (Beats.IsValidIndex(I - 1))
	{
		const TSharedPtr<FJsonObject>* U = nullptr;
		if (Beats[I - 1]->TryGetObjectField(TEXT("until"), U) && (Num2(*U, TEXT("reach"), X, Z) || Num2(*U, TEXT("interact"), X, Z))) return true;
	}
	for (int32 J = FMath::Min(I, Beats.Num() - 1); J >= 0; --J)
		if (Num2(Beats[J], TEXT("checkpoint"), X, Z) || Num2(Beats[J], TEXT("retry"), X, Z)) return true;
	return false;
}

void LGStoryTour::Tick(ALGChapterDirector* D, float Dt)
{
	Read();
	const bool bStart = !Tour.StartDir.IsEmpty();
	const bool bAir = !bStart && Tour.bAirTour;
	if ((!bStart && !bAir) || !D || Tour.Phase == 99) return;
	UWorld* W = D->GetWorld();
	ALGCharacter* A = W ? Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(W, 0)) : nullptr;
	ALGGameMode* M = W ? W->GetAuthGameMode<ALGGameMode>() : nullptr;
	if (!A || !M) return;
	Tour.T += Dt;
	switch (Tour.Phase)
	{
	case 0:
	{
		if (Tour.T < 6.f || ALGChapterDirector::PrewarmsPending() > 0) return;
		if (bStart)
		{
			if (D->GetChapter() == 1) Tour.Ch1 = { ELGStage::Attack, ELGStage::Awakening, ELGStage::Boss, ELGStage::Complete };
			else for (int32 I = 0; I < D->GetBeats().Num(); ++I) if (HasScene(D->GetBeats()[I])) Tour.Items.Add(I);
			Tour.Count = D->GetChapter() == 1 ? Tour.Ch1.Num() : Tour.Items.Num();
		}
		else
		{
			// (every chain swing, a jump with its double, and a glide (the double held), each from three views a player leaves
			// the ground with: level, looking down at him, looking up)
			for (TActorIterator<ALGTetherAnchor> It(W); It; ++It) Tour.Anchors.Add(*It);
			Tour.Count = (Tour.Anchors.Num() + 2) * NumAirPitches;
		}
		UE_LOG(LogLastGod, Log, TEXT("StoryTour: %s, %d to go"), bStart ? TEXT("scene starts") : TEXT("airborne moments"), Tour.Count);
		Tour.Phase = 1;
		Tour.T = 0.f;
		return;
	}
	case 1:
	{
		D->TourEndScene();
		D->TourClearWave();
		if (++Tour.K >= Tour.Count)
		{
			Finish(W, bStart ? Tour.StartDir : Tour.AirDir, FString::Printf(TEXT("%d items, %d scenes started, %d without a scene\n"), Tour.Count, Tour.Scenes, Tour.NoScene));
			return;
		}
		if (bStart && D->GetChapter() != 1)
		{
			double X = 0.0, Z = 0.0, PX = 0.0, PZ = 0.0;
			const TArray<TSharedPtr<FJsonObject>>& Beats = D->GetBeats();
			if (TriggerAt(Beats, Tour.Items[Tour.K], X, Z, D->TourRoot()))
			{
				// (the way a player walks in: from the place before the trigger to the trigger)
				if (Tour.Items[Tour.K] > 1 && TriggerAt(Beats, Tour.Items[Tour.K] - 1, PX, PZ, D->TourRoot()) && FMath::Square(X - PX) + FMath::Square(Z - PZ) > 9.0)
				{
					const FVector From = ALGChapterDirector::Js(PX, PZ, 0.0), To = ALGChapterDirector::Js(X, Z, 0.0);
					D->SetWalkYaw((To - From).Rotation().Yaw);
				}
				M->PlaceArinJs(X, Z, A->GetActorRotation().Yaw, true);
			}
		}
		else if (bStart)
		{
			// (Chapter I: the game mode's own stages; the foes of one never stand in the next)
			for (TActorIterator<ALGEnemy> It(W); It; ++It) It->Destroy();
		}
		else if (Tour.K / NumAirPitches < Tour.Anchors.Num())
		{
			if (ALGTetherAnchor* An = Tour.Anchors[Tour.K / NumAirPitches].Get())
			{
				const FVector To = (An->GetLand() - An->GetActorLocation()).GetSafeNormal2D();
				const FVector At = An->GetActorLocation() - To * 150.f;
				const FVector Js = FVector(At.Y / 100.0, 0.0, -At.X / 100.0);
				M->PlaceArinJs(Js.X, Js.Z, To.Rotation().Yaw, true);
			}
		}
		Tour.Phase = 2;
		Tour.T = 0.f;
		return;
	}
	case 2:
	{
		if (Tour.T < 0.8f) return;
		if (bStart)
		{
			if (D->GetChapter() == 1) M->BeginStage(Tour.Ch1[Tour.K]);
			else D->TourStartBeat(Tour.Items[Tour.K]);
		}
		else
		{
			// (the view as the player left it: one of the three pitches, his own yaw)
			if (APlayerController* PC = UGameplayStatics::GetPlayerController(W, 0)) PC->SetControlRotation(FRotator(AirPitches[Tour.K % NumAirPitches], PC->GetControlRotation().Yaw, 0.f));
			const int32 Mo = Tour.K / NumAirPitches;
			if (Mo < Tour.Anchors.Num()) { if (ALGTetherAnchor* An = Tour.Anchors[Mo].Get()) An->TryUse(A); }
			else A->BotPress(TEXT("IA_Jump"));
			Tour.Glide0 = A->GetGlideSeconds();
		}
		Tour.Phase = 3;
		Tour.T = 0.f;
		Tour.Held = -1.f;
		return;
	}
	case 3:
	{
		if (!bStart)
		{
			// (the jump: held a moment, let go, pressed again in the air for the second, let go)
			const int32 Mo = Tour.K / NumAirPitches;
			if (Mo >= Tour.Anchors.Num())
			{
				// (the glide: the second press held until he is down)
				const float Let = Mo == Tour.Anchors.Num() ? 0.8f : 2.9f;
				if (Tour.T > 0.25f && Tour.T - Dt <= 0.25f) A->BotRelease(TEXT("IA_Jump"));
				if (Tour.T > 0.55f && Tour.T - Dt <= 0.55f) A->BotPress(TEXT("IA_Jump"));
				if (Tour.T > Let && Tour.T - Dt <= Let) A->BotRelease(TEXT("IA_Jump"));
			}
			if (Tour.T > (Mo > Tour.Anchors.Num() ? 3.6f : 3.f))
			{
				// (what the moment was, so the air rows can be read against it: a glide is a fall in the rows)
				UE_LOG(LogLastGod, Log, TEXT("StoryTour: air moment %d of %d: %s, pitch %.0f, %.2f s gliding"), Tour.K + 1, Tour.Count,
					Mo < Tour.Anchors.Num() ? TEXT("swing") : Mo == Tour.Anchors.Num() ? TEXT("jump and double") : TEXT("glide"), AirPitches[Tour.K % NumAirPitches], A->GetGlideSeconds() - Tour.Glide0);
				Tour.Phase = 1;
				Tour.T = 0.f;
			}
			return;
		}
		if (!D->InCutscene() && Tour.Held < 0.f)
		{
			if (Tour.T > 5.f) { ++Tour.NoScene; UE_LOG(LogLastGod, Warning, TEXT("StoryTour: item %d started no scene"), Tour.K); Tour.Phase = 1; Tour.T = 0.f; }
			return;
		}
		if (Tour.Held < 0.f && !D->SceneStartUnaudited()) { Tour.Held = 0.f; ++Tour.Scenes; }
		if (Tour.Held >= 0.f && (Tour.Held += Dt) > 2.2f) { Tour.Phase = 1; Tour.T = 0.f; }
		if (Tour.T > 12.f) { Tour.Phase = 1; Tour.T = 0.f; }
		return;
	}
	default: return;
	}
}
#else
bool LGStoryTour::RandomYaw() { return false; }
float LGStoryTour::NextYaw() { return 0.f; }
float LGStoryTour::LastYaw() { return 0.f; }
const FString& LGStoryTour::AirDir() { static const FString None; return None; }
const FString& LGStoryTour::StartDir() { static const FString None; return None; }
bool LGStoryTour::HoldsBeats() { return false; }
bool LGStoryTour::TriggerAt(const TArray<TSharedPtr<FJsonObject>>&, int32, double&, double&, const TSharedPtr<FJsonObject>&) { return false; }
void LGStoryTour::Tick(ALGChapterDirector*, float) {}
#endif
