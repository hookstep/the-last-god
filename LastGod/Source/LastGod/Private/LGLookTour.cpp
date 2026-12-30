// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// QA: the look tour (LGLookTour.h); what is taken when is decided in LGCore/LGLookPlan.h.
#include "LGLookTour.h"
#include "LastGod.h"

#if !UE_BUILD_SHIPPING
#include "LGCameraGuard.h"
#include "LGChapter.h"
#include "LGLaterOpen.h"
#include "LGCharacter.h"
#include "LGCore/LGLookPlan.h"
#include "LGEnemy.h"
#include "LGGameMode.h"
#include "LGHealthComponent.h"
#include "LGStoryTour.h"
#include "LGTypes.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "PhysicsEngine/BodySetup.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/UObjectIterator.h"
#include "UnrealClient.h"

namespace LGLookTourRun
{
	using FActs = TArray<TSharedPtr<FJsonValue>>;

	// one picture as it was asked for
	struct FAsk
	{
		int32 No = 0;
		FString File, Name, What, Clock;
		float At = 0.f;
		// its own lens: from a point at a point (their heights over the ground, if it says so), before a person's face, or
		// on a thing of the map by its mesh's or effect's name
		bool bFrom = false, bGround = false, bWhole = false, bHud = true;
		FVector From = FVector::ZeroVector, To = FVector::ZeroVector;
		FString Who, Thing;
		float Turn = 0.f, Dist = 0.f, Up = 0.f, Fov = 0.f;
		// its own place for Arin (the data's metres and yaw)
		bool bPlace = false, bPlaceYaw = false;
		double PX = 0.0, PZ = 0.0, PYaw = 0.0;
	};

	enum class EStop : uint8 { Beat, Exit, Stage, Scene };

	// one place of the part to go to, and the pictures wanted there
	struct FPlace
	{
		EStop Kind = EStop::Beat;
		int32 Beat = -1;                          // Beat, Exit
		ELGStage Stage = ELGStage::Arrival;       // Stage (Chapter I)
		FString Scene, Cut, Key;                  // Scene: its name; the sequence that must run ("" any); what it is called
		LGCore::Looks::FStop Plan;
		TArray<int32> Asks;
		float PlayT = 0.f, DownT = -1.f;          // seconds of play here; since its last foe fell (-1: not yet)
		bool bFoes = false, bOver = false;
	};

	struct FRun
	{
		bool bRead = false, bOn = false, bBot = false, bBuilt = false, bNumbers = false;
		FString File, Dir;
		TArray<FAsk> Asks;
		TArray<TSharedPtr<FJsonObject>> Raw;
		TArray<FPlace> Places;
		int32 Phase = 0, K = -1, Taken = 0, Missed = 0;
		TArray<uint8> Did;	// (which side of which beat has been carried out: ALGChapterDirector::TourPass)
		float T = 0.f;
		// this frame, from Tick to Final
		int32 LensAsk = -1, TakeAsk = -1, TakePlace = -1;
		FString Thing;
		FBox ThingAt = FBox(ForceInit);
		bool bLensUp = false;
	};
	FRun Run;

	const TCHAR* const StopNames[] = { TEXT("beat"), TEXT("exit"), TEXT("stage"), TEXT("scene") };
	const TCHAR* const ClockNames[] = { TEXT("sec"), TEXT("play"), TEXT("line"), TEXT("down") };

	FString Esc(const FString& S) { return S.Replace(TEXT("\\"), TEXT("\\\\")).Replace(TEXT("\""), TEXT("\\\"")).Replace(TEXT("\n"), TEXT(" ")).Replace(TEXT("\r"), TEXT("")); }
	void Row(const FString& Line) { FFileHelper::SaveStringToFile(Line + TEXT("\n"), *(Run.Dir / TEXT("looks.jsonl")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append); }
	// (the data's own metres: x, height, z)
	FString Js(const FVector& P) { return FString::Printf(TEXT("[%.2f,%.2f,%.2f]"), P.Y / 100.0, P.Z / 100.0, -P.X / 100.0); }

	void Miss(const FAsk& A, const FString& Why)
	{
		++Run.Missed;
		UE_LOG(LogLastGod, Warning, TEXT("LookTour: no picture %s: %s"), *A.File, *Why);
		Row(FString::Printf(TEXT("{\"n\":%d,\"name\":\"%s\",\"missed\":\"%s\",\"what\":\"%s\"}"), A.No, *Esc(A.File), *Esc(Why), *Esc(A.What)));
	}

	bool Vec3(const TSharedPtr<FJsonObject>& O, const TCHAR* Key, FVector& Out)
	{
		const FActs* A = nullptr;
		if (!O->TryGetArrayField(Key, A) || A->Num() < 3) return false;
		Out = LG::FromJs((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber());
		return true;
	}

	float Num(const TSharedPtr<FJsonObject>& O, const TCHAR* Key, float Else)
	{
		double V = 0.0;
		return O->TryGetNumberField(Key, V) ? static_cast<float>(V) : Else;
	}

	FString Str(const TSharedPtr<FJsonObject>& O, const TCHAR* Key)
	{
		FString S;
		O->TryGetStringField(Key, S);
		return S;
	}

	// a look's seconds: one number, or a row of them (one picture each)
	TArray<float> Seconds(const TSharedPtr<FJsonObject>& O, const TCHAR* Key)
	{
		TArray<float> Out;
		const FActs* A = nullptr;
		double V = 0.0;
		if (O->TryGetArrayField(Key, A)) for (const TSharedPtr<FJsonValue>& E : *A) Out.Add(static_cast<float>(E->AsNumber()));
		else if (O->TryGetNumberField(Key, V)) Out.Add(static_cast<float>(V));
		return Out;
	}

	void Read()
	{
		if (Run.bRead) return;
		Run.bRead = true;
		// (-devSceneRows=<looks.json>: the same tour for its numbers alone, without a picture: LGCameraGuard.cpp, SceneSeen)
		Run.bNumbers = FParse::Value(LGLaunch::Line(), TEXT("devSceneRows="), Run.File);
		if ((!Run.bNumbers && !FParse::Value(LGLaunch::Line(), TEXT("devLookTour="), Run.File)) || Run.File.IsEmpty()) return;
		Run.bOn = true;
		FString BotDir;
		Run.bBot = FParse::Value(LGLaunch::Line(), TEXT("devChapterBot="), BotDir);
		Run.File = FPaths::ConvertRelativePathToFull(Run.File);
		Run.Dir = FPaths::GetPath(Run.File);
		IFileManager::Get().MakeDirectory(*(Run.Dir / TEXT("shots")), true);
		IFileManager::Get().Delete(*(Run.Dir / TEXT("looks.jsonl")), false, false, true);
		IFileManager::Get().Delete(*(Run.Dir / TEXT("looks-done.txt")), false, false, true);
		FString Text;
		TSharedPtr<FJsonValue> Root;
		const FActs* List = nullptr;
		if (FFileHelper::LoadFileToString(Text, *Run.File) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) && Root.IsValid())
			if (const TSharedPtr<FJsonObject>* O = nullptr; Root->TryGetArray(List) || (Root->TryGetObject(O) && (*O)->TryGetArrayField(TEXT("looks"), List)))
				for (const TSharedPtr<FJsonValue>& V : *List) if (V->AsObject().IsValid()) Run.Raw.Add(V->AsObject());
		UE_LOG(LogLastGod, Log, TEXT("LookTour: %d looks in %s, %s"), Run.Raw.Num(), *Run.File, Run.bBot ? TEXT("taken as the bot comes by") : TEXT("one beat after the other"));
	}

	// is this text anywhere in the data under V (a sequence's name, a line's voice id)
	bool Holds(const TSharedPtr<FJsonValue>& V, const FString& What)
	{
		if (!V.IsValid()) return false;
		if (V->Type == EJson::String) return V->AsString() == What;
		if (V->Type == EJson::Array) { for (const TSharedPtr<FJsonValue>& E : V->AsArray()) if (Holds(E, What)) return true; }
		else if (V->Type == EJson::Object) { for (const auto& P : V->AsObject()->Values) if (Holds(P.Value, What)) return true; }
		return false;
	}
	bool Holds(const FActs* A, const FString& What)
	{
		if (A) for (const TSharedPtr<FJsonValue>& E : *A) if (Holds(E, What)) return true;
		return false;
	}
	const FActs* Acts(const TSharedPtr<FJsonObject>& B, const TCHAR* Key) { const FActs* A = nullptr; return B->TryGetArrayField(Key, A) ? A : nullptr; }
	// the sequence a list of actions plays, "" none
	FString CutOf(const FActs* A)
	{
		FString S;
		if (A) for (const TSharedPtr<FJsonValue>& V : *A) if (V->AsObject().IsValid() && V->AsObject()->TryGetStringField(TEXT("sequence"), S)) return S;
		return FString();
	}
	const FActs* NamedScene(const ALGChapterDirector* D, const FString& Name)
	{
		const TSharedPtr<FJsonObject>* Scenes = nullptr;
		const FActs* A = nullptr;
		return D->TourRoot().IsValid() && D->TourRoot()->TryGetObjectField(TEXT("scenes"), Scenes) && (*Scenes)->TryGetArrayField(Name, A) ? A : nullptr;
	}
	// Chapter I has no beats: the game mode's stage that plays a named scene ("ending" is the stage Complete's)
	bool StageOf(const FString& Name, ELGStage& Out)
	{
		const int64 V = StaticEnum<ELGStage>()->GetValueByNameString(Name == TEXT("ending") ? FString(TEXT("Complete")) : Name);
		if (V == INDEX_NONE || V >= static_cast<int64>(ELGStage::Directed)) return false;
		Out = static_cast<ELGStage>(V);
		return true;
	}

	// where a look is taken: "at" a beat, a sequence, a stage or a named scene; without "at" where its line is said
	bool Resolve(const ALGChapterDirector* D, const FString& At, const FString& Line, FPlace& Out, FString& Why)
	{
		const TArray<TSharedPtr<FJsonObject>>& Beats = D->GetBeats();
		const bool bChapter1 = D->GetChapter() == 1;
		const FString& What = At.IsEmpty() ? Line : At;
		if (What.IsEmpty()) { Why = TEXT("it names no beat, scene or line"); return false; }
		auto InScene = [&](const FString& Name)
		{
			Out.Key = Name;
			Out.Cut = CutOf(NamedScene(D, Name));
			Out.Scene = Name;
			Out.Kind = bChapter1 && StageOf(Name, Out.Stage) ? EStop::Stage : EStop::Scene;
			return true;
		};
		if (!At.IsEmpty())
		{
			for (int32 I = 0; I < Beats.Num(); ++I)
				if (Beats[I]->GetStringField(TEXT("id")) == At) { Out.Kind = EStop::Beat; Out.Beat = I; Out.Key = At; Out.Cut = CutOf(Acts(Beats[I], TEXT("enter"))); return true; }
			if (bChapter1 && StageOf(At, Out.Stage)) { Out.Kind = EStop::Stage; Out.Key = At; Out.Cut = CutOf(NamedScene(D, At)); return true; }
			if (NamedScene(D, At)) return InScene(At);
		}
		for (int32 I = 0; I < Beats.Num(); ++I)
			for (const TCHAR* Side : { TEXT("enter"), TEXT("hints"), TEXT("exit") })
				if (const FActs* A = Acts(Beats[I], Side); Holds(A, What))
				{
					const bool bExit = FCString::Strcmp(Side, TEXT("exit")) == 0;
					Out.Kind = bExit ? EStop::Exit : EStop::Beat;
					Out.Beat = I;
					Out.Key = Beats[I]->GetStringField(TEXT("id"));
					Out.Cut = CutOf(Acts(Beats[I], bExit ? TEXT("exit") : TEXT("enter")));
					return true;
				}
		const TSharedPtr<FJsonObject>* Scenes = nullptr;
		if (D->TourRoot().IsValid() && D->TourRoot()->TryGetObjectField(TEXT("scenes"), Scenes))
			for (const auto& P : (*Scenes)->Values) if (Holds(P.Value, What)) return InScene(FString(P.Key));
		// (a line the code says itself: only a run with the bot comes by it)
		if (At.IsEmpty() && Run.bBot) { Out.Kind = EStop::Scene; Out.Key = Line; return true; }
		Why = FString::Printf(TEXT("%s is no beat, scene or line of this part"), *What);
		return false;
	}

	void Build(ALGChapterDirector* D)
	{
		Run.bBuilt = true;
		for (int32 N = 0; N < Run.Raw.Num(); ++N)
		{
			const TSharedPtr<FJsonObject>& O = Run.Raw[N];
			const FString Line = Str(O, TEXT("line")), Name = Str(O, TEXT("name")).IsEmpty() ? FString(TEXT("look")) : Str(O, TEXT("name"));
			TArray<TPair<LGCore::Looks::EClock, float>> Times;
			for (const float S : Seconds(O, TEXT("sec"))) Times.Emplace(Line.IsEmpty() ? LGCore::Looks::EClock::Scene : LGCore::Looks::EClock::Line, S);
			for (const float S : Seconds(O, TEXT("play"))) Times.Emplace(LGCore::Looks::EClock::Play, S);
			for (const float S : Seconds(O, TEXT("down"))) Times.Emplace(LGCore::Looks::EClock::Down, S);
			if (!Times.Num()) Times.Emplace(Line.IsEmpty() ? LGCore::Looks::EClock::Scene : LGCore::Looks::EClock::Line, 1.f);
			FPlace P;
			FString Why;
			const bool bFound = Resolve(D, Str(O, TEXT("at")), Line, P, Why);
			FPlace* To = nullptr;
			if (bFound)
			{
				for (FPlace& Q : Run.Places) if (Q.Kind == P.Kind && Q.Key == P.Key && Q.Cut == P.Cut) { To = &Q; break; }
				if (!To)
				{
					P.Plan.bOpensOnScene = !P.Cut.IsEmpty();
					P.Plan.bPatient = Run.bBot;
					To = &Run.Places[Run.Places.Add(P)];
				}
			}
			for (int32 I = 0; I < Times.Num(); ++I)
			{
				FAsk A;
				A.No = N + 1;
				A.Name = Name;
				A.What = Str(O, TEXT("what"));
				FString Safe;
				for (const TCHAR C : Name) Safe.AppendChar(FChar::IsAlnum(C) && C < 128 ? C : TEXT('-'));
				A.File = FString::Printf(TEXT("%02d%s-%s"), N + 1, Times.Num() > 1 ? *FString::Chr(static_cast<TCHAR>(TEXT('a') + FMath::Min(I, 25))) : TEXT(""), *Safe);
				A.At = Times[I].Value;
				A.Clock = ClockNames[static_cast<int32>(Times[I].Key)];
				A.bFrom = Vec3(O, TEXT("from"), A.From) && Vec3(O, TEXT("look"), A.To);
				O->TryGetBoolField(TEXT("ground"), A.bGround);
				A.Who = Str(O, TEXT("who"));
				A.Thing = Str(O, TEXT("thing"));
				O->TryGetBoolField(TEXT("whole"), A.bWhole);
				O->TryGetBoolField(TEXT("hud"), A.bHud);
				A.Turn = Num(O, TEXT("turn"), 0.f);
				A.Dist = Num(O, TEXT("dist"), 0.f);
				A.Up = Num(O, TEXT("up"), 0.f);
				A.Fov = Num(O, TEXT("fov"), 0.f);
				if (const FActs* Pl = nullptr; O->TryGetArrayField(TEXT("place"), Pl) && Pl->Num() >= 2)
				{
					A.bPlace = true;
					A.PX = (*Pl)[0]->AsNumber();
					A.PZ = (*Pl)[1]->AsNumber();
					if (Pl->Num() > 2) { A.bPlaceYaw = true; A.PYaw = (*Pl)[2]->AsNumber(); }
				}
				if (!To) { Miss(A, Why); continue; }
				LGCore::Looks::FLook L;
				L.Clock = Times[I].Key;
				L.At = A.At;
				L.Line = TCHAR_TO_UTF8(*Line);
				L.bLens = A.bFrom || !A.Who.IsEmpty() || !A.Thing.IsEmpty();
				L.bPlace = A.bPlace;
				To->Plan.Looks.push_back(L);
				To->Asks.Add(Run.Asks.Add(A));
			}
		}
		// (in the order the part is played, so that what an earlier beat builds stands: beats and their exits, then the rest)
		if (!Run.bBot)
			Run.Places.StableSort([](const FPlace& A, const FPlace& B)
			{
				auto Of = [](const FPlace& P) { return P.Kind == EStop::Beat ? P.Beat * 2 : P.Kind == EStop::Exit ? P.Beat * 2 + 1 : P.Kind == EStop::Stage ? static_cast<int32>(P.Stage) : 100000; };
				return Of(A) < Of(B);
			});
		UE_LOG(LogLastGod, Log, TEXT("LookTour: %d pictures at %d places"), Run.Asks.Num(), Run.Places.Num());
	}

	AActor* Body(const ALGChapterDirector* D, const FString& Name)
	{
		UWorld* W = D->GetWorld();
		if (Name == TEXT("Arin")) return UGameplayStatics::GetPlayerPawn(W, 0);
		if (AActor* P = D->FindCutPerson(Name)) return P;
		if (Name == TEXT("boss")) { for (TActorIterator<ALGEnemy> It(W); It; ++It) if (It->IsBoss() && !It->IsHidden()) return *It; return nullptr; }
		return LGUE3::SpeakerBody(W, Name);
	}

	// the thing nearest to Arin whose mesh's or effect's name holds this text: where it stands and how large it is
	bool Thing(const ALGChapterDirector* D, const FString& Name, FString& OutName, FBox& Out)
	{
		const UWorld* W = D->GetWorld();
		const APawn* Arin = UGameplayStatics::GetPlayerPawn(W, 0);
		const FVector Near = Arin ? Arin->GetActorLocation() : FVector::ZeroVector;
		double Best = -1.0;
		auto Try = [&](const FString& Called, const FBox& B)
		{
			const double Dd = FVector::DistSquared(B.GetCenter(), Near);
			if (Best >= 0.0 && Dd >= Best) return;
			Best = Dd;
			OutName = Called;
			Out = B;
		};
		for (TObjectIterator<UPrimitiveComponent> It; It; ++It)
		{
			if (It->GetWorld() != W || !It->IsRegistered() || !It->IsVisible()) continue;
			if (const UStaticMeshComponent* S = Cast<UStaticMeshComponent>(*It))
			{
				const UStaticMesh* Mesh = S->GetStaticMesh();
				if (!Mesh || !Mesh->GetName().Contains(Name)) continue;
				if (const UInstancedStaticMeshComponent* I = Cast<UInstancedStaticMeshComponent>(S))
				{
					FTransform T;
					for (int32 N = 0; N < I->GetInstanceCount(); ++N) if (I->GetInstanceTransform(N, T, true)) Try(Mesh->GetName(), Mesh->GetBoundingBox().TransformBy(T));
				}
				else Try(Mesh->GetName(), Mesh->GetBoundingBox().TransformBy(S->GetComponentTransform()));
			}
			else if (const UNiagaraComponent* F = Cast<UNiagaraComponent>(*It))
			{
				if (F->GetAsset() && F->GetAsset()->GetName().Contains(Name)) Try(F->GetAsset()->GetName() + (F->IsActive() ? TEXT("") : TEXT(" (out)")), FBox::BuildAABB(F->GetComponentLocation() + FVector(0.f, 0.f, 50.f), FVector(60.f)));
			}
		}
		return Best >= 0.0;
	}

	// a point whose height is over the ground: of all that lies there one under the other (a roof, a beam, the snow) the one
	// nearest to the height Arin stands at
	FVector OverGround(const ALGChapterDirector* D, const FVector& P)
	{
		const ACharacter* Arin = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(D->GetWorld(), 0));
		const double Feet = Arin ? Arin->GetActorLocation().Z - Arin->GetSimpleCollisionHalfHeight() : 0.0;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LGLookGround), true, Arin);
		double Best = Feet, From = Feet + 700.0;
		bool bAny = false;
		for (int32 N = 0; N < 40; ++N)
		{
			FHitResult Hit;
			if (!D->GetWorld()->LineTraceSingleByChannel(Hit, FVector(P.X, P.Y, From), FVector(P.X, P.Y, Feet - 6000.0), ECC_WorldStatic, Q)) break;
			if (!Hit.bStartPenetrating && (!bAny || FMath::Abs(Hit.ImpactPoint.Z - Feet) < FMath::Abs(Best - Feet))) { Best = Hit.ImpactPoint.Z; bAny = true; }
			From = FMath::Min(From, Hit.ImpactPoint.Z) - 25.0;
		}
		return FVector(P.X, P.Y, Best + P.Z);
	}

	float Aspect()
	{
		FVector2D Size(0.0, 0.0);
		if (GEngine && GEngine->GameViewport) GEngine->GameViewport->GetViewportSize(Size);
		return Size.Y > 1.0 ? static_cast<float>(Size.X / Size.Y) : 16.f / 9.f;
	}

	// a look's own lens; false when the person or the thing it asks for is not there
	bool OwnLens(const ALGChapterDirector* D, const FAsk& A, FMinimalViewInfo& POV)
	{
		FVector At = A.From, To = A.To;
		// (High: half the picture's height for each unit of distance. A phone's picture is more than twice as wide as high:
		// the distances are made from it, so that a whole body fits from head to feet on every shape)
		const float Fov = A.Fov > 0.f ? A.Fov : A.bWhole ? 60.f : A.Thing.IsEmpty() ? 40.f : 50.f;
		const float High = FMath::Tan(FMath::DegreesToRadians(Fov * 0.5f)) / FMath::Max(1.f, Aspect());
		if (A.bFrom && A.bGround) { At = OverGround(D, At); To = OverGround(D, To); }
		else if (!A.Thing.IsEmpty())
		{
			FString Name;
			FBox B(ForceInit);
			if (!Thing(D, A.Thing, Name, B)) return false;
			const APawn* Arin = UGameplayStatics::GetPlayerPawn(D->GetWorld(), 0);
			To = B.GetCenter();
			FVector Way = Arin ? Arin->GetActorLocation() - To : FVector::ForwardVector;
			Way.Z = 0.f;
			Way = Way.GetSafeNormal(1e-4, FVector::ForwardVector).RotateAngleAxis(A.Turn, FVector::UpVector);
			const float Dist = A.Dist > 0.f ? A.Dist * 100.f : FMath::Clamp(static_cast<float>(B.GetExtent().Size()) * 0.8f / High, 180.f, 2500.f);
			At = To + Way * Dist + FVector(0.f, 0.f, A.Up != 0.f ? A.Up * 100.f : Dist * 0.45f);
			if (Name != Run.Thing) { Run.Thing = Name; Run.ThingAt = B; }
		}
		else if (!A.bFrom)
		{
			const AActor* B = Body(D, A.Who);
			FVector Head, Chest, Eye, Face;
			float Height = 180.f, Scale = 1.f;
			if (!B || !LGUE3::BodyPoints(B, Head, Chest, Height)) return false;
			const bool bFace = LGUE3::EyePoint(B, Eye, Face, Scale);
			FVector Way = bFace ? Face : B->GetActorForwardVector();
			Way.Z = 0.f;
			Way = Way.GetSafeNormal(1e-4, B->GetActorForwardVector()).RotateAngleAxis(A.Turn, FVector::UpVector);
			To = A.bWhole ? FVector(Chest.X, Chest.Y, Head.Z - Height * 0.46f) : bFace ? Eye : Head;
			At = To + Way * (A.Dist > 0.f ? A.Dist * 100.f : Height * (A.bWhole ? 0.62f : 0.105f) / High) + FVector(0.f, 0.f, A.Up * 100.f);
		}
		POV.Location = At;
		POV.Rotation = (To - At).Rotation();
		POV.FOV = Fov;
		// (a scene's camera keeps its focus on its own subject: everything sharp here)
		POV.PostProcessSettings.bOverride_DepthOfFieldFstop = true;
		POV.PostProcessSettings.DepthOfFieldFstop = 32.f;
		POV.PostProcessSettings.bOverride_DepthOfFieldFocalDistance = true;
		POV.PostProcessSettings.DepthOfFieldFocalDistance = 0.f;
		return true;
	}

	// how high P is over the ground under it, in cm; with none under it, how deep it is under the ground over it (below 0): the
	// two Raincallers of LS_B2C1_Stone, and the lens on them, stood 1.8 m under the path
	bool OverCm(const UWorld* W, const FVector& P, double Down, double Up, const FCollisionQueryParams& Q, double& Out)
	{
		FHitResult Hit;
		if (!W->LineTraceSingleByChannel(Hit, P, P - FVector(0.0, 0.0, Down), ECC_WorldStatic, Q) && !W->LineTraceSingleByChannel(Hit, P + FVector(0.0, 0.0, Up), P, ECC_WorldStatic, Q)) return false;
		Out = P.Z - Hit.ImpactPoint.Z;
		return true;
	}

	// how somebody stands: "gap": the lower ankle over the ground in cm, for his size (about 10 for one who stands, below 0 in the
	// ground, null with none within 4 m), and "through": the thing of the map that his trunk, an upper arm or a thigh goes through
	// where a player sees it (LGCore::Looks::ThroughSeen); "unseen": the first thing met that nobody sees, for the record
	FString Stands(const UWorld* W, const AActor* Body, const FCollisionQueryParams& Q)
	{
		const USkeletalMeshComponent* C = nullptr;
		TInlineComponentArray<USkeletalMeshComponent*> Parts(Body);
		for (const USkeletalMeshComponent* P : Parts)
			if (!C && P && P->IsVisible() && P->GetSkeletalMeshAsset() && P->GetBoneIndex(TEXT("pelvis")) != INDEX_NONE && P->GetBoneIndex(TEXT("foot_l")) != INDEX_NONE && P->GetBoneIndex(TEXT("foot_r")) != INDEX_NONE) C = P;
		if (!C) return TEXT("\"gap\":null,\"hip\":null,\"thigh\":null,\"seat\":null,\"through\":\"\",\"unseen\":\"\"");
		const float Size = FMath::Max(0.3f, static_cast<float>(C->GetComponentScale().Z));
		const FVector Hip = C->GetBoneLocation(TEXT("pelvis"));
		FHitResult Hit;
		FString Gap = TEXT("null"), Seat = TEXT("null"), Through, Unseen;
		const double Foot = FMath::Min(C->GetBoneLocation(TEXT("foot_l")).Z, C->GetBoneLocation(TEXT("foot_r")).Z);
		if (double HipOver = 0.0; OverCm(W, Hip, 400.0 * Size, 400.0 * Size, Q, HipOver))
		{
			Gap = FString::Printf(TEXT("%.0f"), (Foot - Hip.Z + HipOver) / Size);
			Seat = FString::Printf(TEXT("%.0f"), HipOver / Size);
		}
		// (who sits, 1.0.51: "hip": the hip over the lower ankle, "thigh": how far the more level of his thighs is from hanging straight
		// down, "seat": what lies under the hip, how far. A man on a bench has the bench there: he is not 43 cm under the ground)
		double Thigh = 0.0;
		static const TCHAR* const Thighs[][2] = { { TEXT("thigh_l"), TEXT("calf_l") }, { TEXT("thigh_r"), TEXT("calf_r") } };
		for (const TCHAR* const (&T)[2] : Thighs)
			if (C->GetBoneIndex(T[0]) != INDEX_NONE && C->GetBoneIndex(T[1]) != INDEX_NONE)
				Thigh = FMath::Max(Thigh, FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(-(C->GetBoneLocation(T[1]) - C->GetBoneLocation(T[0])).GetSafeNormal().Z, -1.0, 1.0))));
		static const TCHAR* const Lines[][2] = { { TEXT("pelvis"), TEXT("spine_03") }, { TEXT("spine_03"), TEXT("head") }, { TEXT("spine_03"), TEXT("upperarm_l") }, { TEXT("spine_03"), TEXT("upperarm_r") },
			{ TEXT("upperarm_l"), TEXT("lowerarm_l") }, { TEXT("upperarm_r"), TEXT("lowerarm_r") }, { TEXT("thigh_l"), TEXT("calf_l") }, { TEXT("thigh_r"), TEXT("calf_r") } };
		for (const TCHAR* const (&L)[2] : Lines)
		{
			const FName A(L[0]), B(L[1]);
			if (!Through.IsEmpty() || C->GetBoneIndex(A) == INDEX_NONE || C->GetBoneIndex(B) == INDEX_NONE) continue;
			const FVector From = C->GetBoneLocation(A), To = C->GetBoneLocation(B);
			// (a surface is only met from its front: both ways; and what a scene makes solid for the lens alone)
			for (const ECollisionChannel Channel : { ECC_WorldStatic, ECC_Camera })
				for (const bool bBack : { false, true })
				{
					// (what nobody sees is stepped over, and what lies behind it is asked)
					FCollisionQueryParams Rest = Q;
					for (int32 N = 0; N < 6 && Through.IsEmpty() && W->LineTraceSingleByChannel(Hit, bBack ? To : From, bBack ? From : To, Channel, Rest); ++N)
					{
						const UPrimitiveComponent* Part = Hit.GetComponent();
						if (!Part) break;
						const UStaticMeshComponent* M = Cast<UStaticMeshComponent>(Part);
						const UStaticMesh* Mesh = M ? M->GetStaticMesh() : nullptr;
						const FString Name = Mesh ? Mesh->GetName() : GetNameSafe(Hit.GetActor());
						const bool bDrawn = Part->IsVisible() && !Part->bHiddenInGame && Part->bRenderInMainPass && !(Hit.GetActor() && Hit.GetActor()->IsHidden());
						const bool bBoxFor = Mesh && Mesh->GetBodySetup() && Mesh->GetBodySetup()->GetCollisionTraceFlag() == CTF_UseSimpleAsComplex;
						const double Under = FMath::Max(FVector::DotProduct(Hit.ImpactPoint - From, Hit.ImpactNormal), FVector::DotProduct(Hit.ImpactPoint - To, Hit.ImpactNormal));
						if (LGCore::Looks::ThroughSeen(bDrawn, bBoxFor, static_cast<float>(Hit.ImpactNormal.Z), static_cast<float>(Under))) Through = Name;
						else if (Unseen.IsEmpty()) Unseen = Name;
						Rest.AddIgnoredComponent(Part);
					}
				}
		}
		return FString::Printf(TEXT("\"gap\":%s,\"hip\":%.0f,\"thigh\":%.0f,\"seat\":%s,\"through\":\"%s\",\"unseen\":\"%s\""), *Gap, (Hip.Z - Foot) / Size, Thigh, *Seat, *Esc(Through), *Esc(Unseen));
	}

	// what crosses a face on its way to the lens, a rope or a part of the place: nine points of the face, how many of them are behind a
	// thing that is drawn, and its name (people are judged with the rest of the body; one's own hood is one's own)
	int32 FaceCrossed(const UWorld* W, const AActor* Body, const FVector& Lens, const FVector& Eye, float Scale, const FCollisionQueryParams& Q, FString& OutBy)
	{
		const FVector To = (Eye - Lens).GetSafeNormal(), Right = FVector::CrossProduct(FVector::UpVector, To).GetSafeNormal(), Up = FVector::CrossProduct(To, Right);
		// (a rope, a bar, a strap: such dressing has no collision, so no line finds it. What is long and thin fills its own box, and the
		// box is asked instead: the rope across the father's face at the lake)
		TArray<const UStaticMeshComponent*, TInlineAllocator<16>> Thin;
		for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
		{
			const UStaticMeshComponent* M = *It;
			if (M->GetWorld() != W || !M->GetStaticMesh() || M->IsA<UInstancedStaticMeshComponent>() || !M->IsVisible() || M->bHiddenInGame || !M->bRenderInMainPass || !M->GetOwner() || M->GetOwner()->IsHidden()
				|| M->GetCollisionEnabled() != ECollisionEnabled::NoCollision || FMath::PointDistToSegment(M->Bounds.Origin, Lens, Eye) > M->Bounds.SphereRadius + 20.f) continue;
			FVector Size = M->GetStaticMesh()->GetBoundingBox().GetSize() * M->GetComponentScale().GetAbs();
			if (Size.X + Size.Y + Size.Z - Size.GetMax() - Size.GetMin() < 14.0 && M->GetOwner() != Body) Thin.Add(M);
		}
		int32 Num = 0;
		for (int32 Y = -1; Y <= 1; ++Y)
			for (int32 X = -1; X <= 1; ++X)
			{
				const FVector P = Eye + Right * (X * 6.f * Scale) + Up * ((Y * 7.f - 3.f) * Scale) - To * (4.f * Scale);
				bool bHit = false;
				for (const UStaticMeshComponent* M : Thin)
				{
					const FTransform& T = M->GetComponentTransform();
					const FVector A = T.InverseTransformPosition(Lens), B = T.InverseTransformPosition(P);
					if (bHit || !FMath::LineBoxIntersection(M->GetStaticMesh()->GetBoundingBox(), A, B, B - A)) continue;
					bHit = true;
					OutBy = M->GetStaticMesh()->GetName();
				}
				for (const ECollisionChannel Channel : { ECC_WorldStatic, ECC_Camera })
				{
					FHitResult Hit;
					if (bHit || !W->LineTraceSingleByChannel(Hit, Lens, P, Channel, Q)) continue;
					const UPrimitiveComponent* Part = Hit.GetComponent();
					if (!Part || !Part->IsVisible() || Part->bHiddenInGame || !Part->bRenderInMainPass || (Hit.GetActor() && Hit.GetActor()->IsHidden())) continue;
					const UStaticMeshComponent* M = Cast<UStaticMeshComponent>(Part);
					bHit = true;
					OutBy = M && M->GetStaticMesh() ? M->GetStaticMesh()->GetName() : GetNameSafe(Hit.GetActor());
				}
				Num += bHit;
			}
		return Num;
	}

	// who stands where in the picture: [across, up] from -1 to 1 for the head and the feet, the way the face looks (the data's
	// yaw) and how far that is off Arin and off the lens, and how much of the body is seen
	FString People(const ALGChapterDirector* D, const FMinimalViewInfo& V)
	{
		UWorld* W = D->GetWorld();
		const AActor* Arin = UGameplayStatics::GetPlayerPawn(W, 0);
		TArray<TPair<FString, const AActor*>> All;
		auto Add = [&All](const FString& Name, const AActor* A) { if (A && !A->IsHidden() && !All.ContainsByPredicate([A](const TPair<FString, const AActor*>& P) { return P.Value == A; })) All.Emplace(Name, A); };
		Add(TEXT("Arin"), Arin);
		for (const auto* Map : { &D->TourCutPeople(), &D->TourWaitPeople() }) for (const auto& P : *Map) Add(P.Key, P.Value.Get());
		for (TActorIterator<ALGEnemy> It(W); It; ++It) if (All.Num() < 14 && FVector::Dist(It->GetActorLocation(), V.Location) < 6000.f) Add(It->LookKey() + (It->IsDead() ? TEXT(" (dead)") : TEXT("")), *It);
		const float Asp = Aspect();
		FCollisionQueryParams Ground(SCENE_QUERY_STAT(LGLookStands), true);
		for (const TPair<FString, const AActor*>& P : All) Ground.AddIgnoredActor(P.Value);
		for (TActorIterator<ALGEnemy> It(W); It; ++It) Ground.AddIgnoredActor(*It);
		FString Out;
		for (const TPair<FString, const AActor*>& P : All)
		{
			FVector Head, Chest, Eye, Face;
			float Height = 180.f, Scale = 1.f;
			if (!LGUE3::BodyPoints(P.Value, Head, Chest, Height)) continue;
			FVector2D H(9.f, 9.f), F(9.f, 9.f);
			const FVector Feet(Chest.X, Chest.Y, LGUE3::BodyBox(P.Value).Min.Z);
			const bool bH = LGUE3::Project(Head, V.Location, V.Rotation, V.FOV, Asp, H), bF = LGUE3::Project(Feet, V.Location, V.Rotation, V.FOV, Asp, F);
			TArray<LGUE3::FCapsule> Others;
			for (const TPair<FString, const AActor*>& Q : All) if (Q.Value != P.Value) LGUE3::BodyCapsules(Q.Value, Others);
			const LGUE3::FBodySeen Seen = LGUE3::ArinSeen(W, P.Value, V.Location, V.Rotation, V.FOV, Asp, Others);
			FString Looks = TEXT("null");
			if (LGUE3::EyePoint(P.Value, Eye, Face, Scale))
			{
				auto Off = [&Face, &Eye](const FVector& To) { const FVector N = (To - Eye).GetSafeNormal(); return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(static_cast<float>(FVector::DotProduct(Face, N)), -1.f, 1.f))); };
				FString By;
				const int32 Hid = bH ? FaceCrossed(W, P.Value, V.Location, Eye, Scale, Ground, By) : 0;
				Looks = FString::Printf(TEXT("{\"yaw\":%.0f,\"pitch\":%.0f,\"off_arin\":%s,\"off_lens\":%.0f,\"hid\":%d,\"by\":\"%s\"}"), Face.Rotation().Yaw, FRotator::NormalizeAxis(Face.Rotation().Pitch),
					Arin && P.Value != Arin ? *FString::Printf(TEXT("%.0f"), Off(Arin->GetActorLocation() + FVector(0.f, 0.f, 60.f))) : TEXT("null"), Off(V.Location), Hid, *Esc(By));
			}
			auto XY = [](bool b, const FVector2D& S) { return b ? FString::Printf(TEXT("[%.2f,%.2f]"), S.X, S.Y) : FString(TEXT("null")); };
			Out += FString::Printf(TEXT("%s{\"name\":\"%s\",\"at\":%s,\"yaw\":%.0f,\"m\":%.1f,\"head\":%s,\"feet\":%s,\"in\":%d,\"seen\":%d,\"of\":%d,\"face\":%s,%s}"), Out.IsEmpty() ? TEXT("") : TEXT(","), *Esc(P.Key), *Js(Feet),
				FRotator::NormalizeAxis(P.Value->GetActorRotation().Yaw), FVector::Dist(Head, V.Location) / 100.f, *XY(bH, H), *XY(bF, F), Seen.InFrame, Seen.Visible, Seen.Points, *Looks, *Stands(W, P.Value, Ground));
		}
		return Out;
	}

	// a beat that begins on a boat: its deck is there from the beat's start on, he was set down on the ice under it
	void OntoDeck(const UWorld* W, ALGCharacter* A)
	{
		std::vector<LGCore::Ice::FDeck> Decks;
		for (TActorIterator<ALGSaltway> It(W); It; ++It) if (It->IsSeaLive()) It->Decks(Decks);
		const FVector P = A->GetActorLocation();
		for (const LGCore::Ice::FDeck& D : Decks)
			if (LGCore::Ice::Apart(D.At, { static_cast<float>(P.Y / 100.0), static_cast<float>(-P.X / 100.0) }) < LGCore::Ice::DeckNearM)
			{
				const FVector On = FLGSeaChapter::Ground(A->GetWorld(), D.At.X, D.At.Z) + FVector(0.0, 0.0, D.UpCm + A->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.f);
				A->TeleportTo(On, A->GetActorRotation(), false, true);
				A->FallFromHere();
				return;
			}
	}

	void Finish()
	{
		const FString Said = FString::Printf(TEXT("%d pictures, %d missed"), Run.Taken, Run.Missed);
		FFileHelper::SaveStringToFile(Said + TEXT("\n"), *(Run.Dir / TEXT("looks-done.txt")));
		UE_LOG(LogLastGod, Log, TEXT("LookTour: done, %s"), *Said);
		Run.Phase = 99;
		FGenericPlatformMisc::RequestExit(false);
	}

	// the foes still on their feet (Chapter I's are the game mode's, the others the director's own wave)
	int32 Standing(const ALGChapterDirector* D)
	{
		if (D->GetChapter() != 1) return D->Alive().Num();
		int32 N = 0;
		for (TActorIterator<ALGEnemy> It(D->GetWorld()); It; ++It) N += !It->IsDead() && !It->IsHidden() ? 1 : 0;
		return N;
	}

	// one frame of a stop: its plan's word carried out
	void Play(ALGChapterDirector* D, ALGGameMode* M, ALGCharacter* A, int32 I, float Dt)
	{
		FPlace& P = Run.Places[I];
		const bool bCut = D->InCutscene() && (P.Cut.IsEmpty() || D->GetCutName() == P.Cut);
		if (!D->InCutscene()) P.PlayT += Dt;
		if (P.DownT >= 0.f) P.DownT += Dt;
		else if (Standing(D) > 0) P.bFoes = true;
		else if (P.bFoes) P.DownT = 0.f;
		LGCore::Looks::FNow Now;
		Now.bScene = bCut;
		Now.SceneT = D->GetSceneTime();
		Now.PlayT = P.PlayT;
		Now.DownT = P.DownT;
		if (const FLGLine* L = D->CurrentLine()) { Now.Line = TCHAR_TO_UTF8(*L->Voice); Now.LineT = static_cast<float>(D->GetWorld()->GetTimeSeconds() - D->LineStartedAt()); }
		TArray<bool> Was;
		for (const LGCore::Looks::FLook& L : P.Plan.Looks) Was.Add(L.bDone);
		const LGCore::Looks::FStep S = P.Plan.Step(Now, Dt);
		for (int32 N = 0; N < P.Asks.Num(); ++N) if (!Was[N] && !P.Plan.Looks[N].Missed.empty()) Miss(Run.Asks[P.Asks[N]], UTF8_TO_TCHAR(P.Plan.Looks[N].Missed.c_str()));
		if (S.Place >= 0) { const FAsk& K = Run.Asks[P.Asks[S.Place]]; M->PlaceArinJs(K.PX, K.PZ, K.bPlaceYaw ? K.PYaw : A->GetActorRotation().Yaw, true); }
		if (S.Lens >= 0) Run.LensAsk = P.Asks[S.Lens];
		if (S.Take >= 0) { Run.TakeAsk = P.Asks[S.Take]; Run.TakePlace = I; }
		P.bOver = S.bOver;
	}
}

bool LGLookTour::HoldsBeats() { LGLookTourRun::Read(); return LGLookTourRun::Run.bOn && !LGLookTourRun::Run.bBot; }

void LGLookTour::Tick(ALGChapterDirector* D, float Dt)
{
	using namespace LGLookTourRun;
	Read();
	if (!Run.bOn || !D || Run.Phase == 99) return;
	UWorld* W = D->GetWorld();
	ALGCharacter* A = W ? Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(W, 0)) : nullptr;
	ALGGameMode* M = W ? W->GetAuthGameMode<ALGGameMode>() : nullptr;
	if (!A || !M) return;
	Run.LensAsk = Run.TakeAsk = Run.TakePlace = -1;
	Run.T += Dt;
	if (Run.bBot)
	{
		if (!Run.bBuilt) Build(D);
		for (int32 I = 0; I < Run.Places.Num() && Run.TakeAsk < 0 && Run.LensAsk < 0; ++I)
		{
			const FPlace& P = Run.Places[I];
			// (once its last foe is down a place goes on being looked at, whatever beat comes after)
			const bool bHere = P.DownT >= 0.f || (P.Kind == EStop::Stage ? M->GetStage() == P.Stage : P.Kind == EStop::Scene || D->GetBeatId() == P.Key);
			if (bHere && !P.bOver) Play(D, M, A, I, Dt);
		}
		return;
	}
	// (the foes of a fight that is only looked at do not end the run)
	if (A->GetHealth() && A->GetHealth()->GetFraction() < 0.5f) A->GetHealth()->ResetHealth();
	switch (Run.Phase)
	{
	case 0:
		if (Run.T < 6.f || ALGChapterDirector::PrewarmsPending() > 0) return;
		Build(D);
		Run.Phase = 1;
		return;
	case 1:
	{
		D->TourEndScene();
		D->TourClearWave();
		// (nor the lines of the beat it leaves: each picture of part 12's ice had the words of the one before under it, and the
		// lens still on who said them)
		D->TourHush();
		if (++Run.K >= Run.Places.Num()) { Finish(); return; }
		const FPlace& P = Run.Places[Run.K];
		if (P.Kind == EStop::Beat || P.Kind == EStop::Exit)
		{
			// (what the beats before it leave behind is there, and Arin comes to its trigger the way a player walks in)
			D->TourPass(P.Beat, Run.Did);
			if (Run.Did.IsValidIndex(P.Beat)) Run.Did[P.Beat] |= P.Kind == EStop::Exit ? 3 : 1;
			const int32 From = P.Kind == EStop::Exit ? P.Beat + 1 : P.Beat;
			double X = 0.0, Z = 0.0, PX = 0.0, PZ = 0.0;
			if (LGStoryTour::TriggerAt(D->GetBeats(), From, X, Z, D->TourRoot()))
			{
				if (From > 1 && LGStoryTour::TriggerAt(D->GetBeats(), From - 1, PX, PZ, D->TourRoot()) && FMath::Square(X - PX) + FMath::Square(Z - PZ) > 9.0)
					D->SetWalkYaw((ALGChapterDirector::Js(X, Z, 0.0) - ALGChapterDirector::Js(PX, PZ, 0.0)).Rotation().Yaw);
				M->PlaceArinJs(X, Z, A->GetActorRotation().Yaw, true);
			}
		}
		else if (P.Kind == EStop::Stage)
			for (TActorIterator<ALGEnemy> It(W); It; ++It) It->Destroy();
		Run.Phase = 2;
		Run.T = 0.f;
		return;
	}
	case 2:
	{
		if (Run.T < 0.8f) return;
		const FPlace& P = Run.Places[Run.K];
		UE_LOG(LogLastGod, Log, TEXT("LookTour: place %d of %d: %s %s, %d pictures"), Run.K + 1, Run.Places.Num(), StopNames[static_cast<int32>(P.Kind)], *P.Key, P.Asks.Num());
		if (P.Kind == EStop::Stage) M->BeginStage(P.Stage);
		else if (P.Kind == EStop::Scene) D->RunScene(P.Scene);
		else
		{
			D->TourStartBeat(P.Beat);
			if (!D->InCutscene()) OntoDeck(W, A);
			// (a player walks to a beat with his face to what he goes to: he was set down with the back to it, part 12's ice)
			if (!D->InCutscene()) D->LookToGoal();
			if (P.Kind == EStop::Exit) { D->TourEndScene(); D->TourClearWave(); D->TourExitBeat(); }
		}
		Run.Phase = 3;
		Run.T = 0.f;
		return;
	}
	case 3:
		// (its last picture is asked for in this frame's Final: the next place waits a frame)
		if (Run.Places[Run.K].bOver) { Run.Phase = 1; return; }
		Play(D, M, A, Run.K, Dt);
		return;
	default: return;
	}
}

bool LGLookTour::Final(APlayerCameraManager* PCM, FMinimalViewInfo& POV)
{
	using namespace LGLookTourRun;
	if (!Run.bOn || !PCM) return false;
	const ALGGameMode* M = PCM->GetWorld() ? PCM->GetWorld()->GetAuthGameMode<ALGGameMode>() : nullptr;
	const ALGChapterDirector* D = M ? M->GetDirector() : nullptr;
	bool bMine = false, bNobody = false;
	Run.Thing.Reset();
	if (D && Run.LensAsk >= 0) { bMine = OwnLens(D, Run.Asks[Run.LensAsk], POV); bNobody = !bMine; }
	// (the frame the lens changes hands is a cut: no smear of the view before it)
	if (bMine != Run.bLensUp) PCM->SetGameCameraCutThisFrame();
	Run.bLensUp = bMine;
	if (!D || Run.TakeAsk < 0) return bMine;
	const FAsk& A = Run.Asks[Run.TakeAsk];
	const FPlace& P = Run.Places[Run.TakePlace];
	Run.TakeAsk = -1;
	if (bNobody) { Miss(A, A.Thing.IsEmpty() ? FString::Printf(TEXT("nobody called %s is there"), *A.Who) : FString::Printf(TEXT("no %s stands in the map now"), *A.Thing)); return bMine; }
	const FString Name = A.File + TEXT(".png");
	if (!Run.bNumbers) FScreenshotRequest::RequestScreenshot(Run.Dir / TEXT("shots") / Name, A.bHud, false);
	++Run.Taken;
	const FLGLine* L = D->CurrentLine();
	const APawn* Arin = UGameplayStatics::GetPlayerPawn(PCM->GetWorld(), 0);
	// (the lens over the ground, below 0 under it)
	double Over = 0.0;
	FCollisionQueryParams Bare(SCENE_QUERY_STAT(LGLookLens), true, Arin);
	for (TActorIterator<ALGEnemy> It(PCM->GetWorld()); It; ++It) Bare.AddIgnoredActor(*It);
	const bool bOver = OverCm(PCM->GetWorld(), POV.Location, 20000.0, 1000.0, Bare, Over);
	// (in play: where he is to go, for the lens after a scene)
	FVector GoalAt = FVector::ZeroVector;
	FString GoalKind;
	const bool bGoal = !D->InCutscene() && (M->GetObjectiveTarget(GoalAt) || (D->GetGoal(GoalAt, GoalKind) && D->MarkGoal(GoalAt, GoalKind)));
	Row(FString::Printf(TEXT("{\"n\":%d,\"name\":\"%s\",\"file\":\"%s\",\"at\":\"%s %s\",\"clock\":\"%s\",\"asked\":%.2f,\"beat\":\"%s\",\"scene\":\"%s\",\"scene_s\":%.2f,\"play_s\":%.2f,"), A.No, *Esc(A.File), *Esc(Name),
			StopNames[static_cast<int32>(P.Kind)], *Esc(P.Key), *A.Clock, A.At, *Esc(D->GetBeatId()), D->InCutscene() ? *Esc(D->GetCutName()) : TEXT(""), D->InCutscene() ? D->GetSceneTime() : 0.f, P.PlayT)
		+ FString::Printf(TEXT("\"line\":\"%s\",\"speaker\":\"%s\",\"text\":\"%s\",\"line_s\":%.2f,\"objective\":\"%s\",\"prompt\":\"%s\","), L ? *Esc(L->Voice) : TEXT(""), L ? *Esc(L->Speaker) : TEXT(""), L ? *Esc(L->Text) : TEXT(""),
			L ? static_cast<float>(PCM->GetWorld()->GetTimeSeconds() - D->LineStartedAt()) : 0.f, *Esc(D->GetObjective().ToString()), *Esc(D->GetPrompt().ToString()))
		+ (A.Thing.IsEmpty() ? FString() : FString::Printf(TEXT("\"thing\":\"%s\",\"thing_at\":%s,\"thing_size\":[%.2f,%.2f,%.2f],"), *Esc(Run.Thing), *Js(Run.ThingAt.GetCenter()), Run.ThingAt.GetSize().Y / 100.0, Run.ThingAt.GetSize().Z / 100.0, Run.ThingAt.GetSize().X / 100.0))
		+ (bGoal ? FString::Printf(TEXT("\"goal\":%s,\"goal_kind\":\"%s\","), *Js(GoalAt), *Esc(GoalKind)) : FString())
		+ FString::Printf(TEXT("\"own_lens\":%s,\"lens\":%s,\"pitch\":%.1f,\"yaw\":%.1f,\"fov\":%.1f,\"arin\":%s,\"lens_over\":%s,\"people\":["), bMine ? TEXT("true") : TEXT("false"), *Js(POV.Location), FRotator::NormalizeAxis(POV.Rotation.Pitch),
			FRotator::NormalizeAxis(POV.Rotation.Yaw), POV.FOV, Arin ? *Js(Arin->GetActorLocation()) : TEXT("null"), bOver ? *FString::Printf(TEXT("%.0f"), Over) : TEXT("null"))
		+ People(D, POV) + FString::Printf(TEXT("],\"what\":\"%s\"}"), *Esc(A.What)));
	UE_LOG(LogLastGod, Log, TEXT("LookTour: picture %s (%s %s, %s %.2f)"), *Name, StopNames[static_cast<int32>(P.Kind)], *P.Key, *A.Clock, A.At);
	return bMine;
}
#else
void LGLookTour::Tick(ALGChapterDirector*, float) {}
bool LGLookTour::Final(APlayerCameraManager*, FMinimalViewInfo&) { return false; }
bool LGLookTour::HoldsBeats() { return false; }
#endif
