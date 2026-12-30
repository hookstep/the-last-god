// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGBenchmark.h"
#include "LastGod.h"
#include "LGCharacter.h"
#include "LGChapter.h"
#include "LGEnemy.h"
#include "LGGameMode.h"
#include "LGHealthComponent.h"
#include "LGHUD.h"
#include "LGLookSubsystem.h"
#include "LGMandirRuntime.h"
#include "LGPacks.h"
#include "LGPerf.h"
#include "LGSave.h"
#include "LGTypes.h"
#include "LGCore/LGBench.h"
#include "LGCore/LGGraphicsPreset.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "DeviceProfiles/DeviceProfileManager.h"
#include "Dom/JsonObject.h"
#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/GameUserSettings.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/DateTime.h"
#include "Misc/EngineVersion.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "RHI.h"
#include "RHIStats.h"
#include "RenderTimer.h"
#include "Scalability.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "UnrealClient.h"

CSV_DEFINE_CATEGORY(LGBench, true);

namespace B = LGCore::Bench;

namespace
{
	bool GHoldDirector = false, GHoldCourt = false;

	FString Str(const char* S) { return UTF8_TO_TCHAR(S); }

	float CVarFloat(const TCHAR* Name)
	{
		const IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name);
		return V ? V->GetFloat() : -1.f;
	}

	FString JsonText(const TSharedPtr<FJsonObject>& O)
	{
		FString Out;
		const TSharedRef<TJsonWriter<>> W = TJsonWriterFactory<>::Create(&Out);
		FJsonSerializer::Serialize(O.ToSharedRef(), W);
		return Out;
	}

	// the part's spots in beat order: checkpoints, places a beat puts Arin, reach and interact points (JS metres x, z)
	TArray<FVector2D> PartSpots(const FString& Part)
	{
		TArray<FVector2D> Out;
		FString Text;
		TSharedPtr<FJsonObject> Root;
		if (!FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / TEXT("Data/Chapters") / (Part + TEXT(".json"))))) return Out;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) return Out;
		auto Add = [&Out](const TArray<TSharedPtr<FJsonValue>>* A)
		{
			if (!A || A->Num() < 2) return;
			const FVector2D P((*A)[0]->AsNumber(), (*A)[1]->AsNumber());
			if (Out.Num() && FVector2D::Distance(Out.Last(), P) < 3.0) return;
			Out.Add(P);
		};
		const TArray<TSharedPtr<FJsonValue>>* Beats = nullptr;
		if (!Root->TryGetArrayField(TEXT("beats"), Beats)) return Out;
		for (const TSharedPtr<FJsonValue>& BV : *Beats)
		{
			const TSharedPtr<FJsonObject> Beat = BV->AsObject();
			if (!Beat) continue;
			const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
			if (Beat->TryGetArrayField(TEXT("checkpoint"), A)) Add(A);
			for (const TCHAR* Key : { TEXT("enter"), TEXT("exit") })
			{
				const TArray<TSharedPtr<FJsonValue>>* Acts = nullptr;
				if (!Beat->TryGetArrayField(Key, Acts)) continue;
				for (const TSharedPtr<FJsonValue>& V : *Acts)
					if (const TSharedPtr<FJsonObject> O = V->AsObject(); O && O->TryGetArrayField(TEXT("place"), A)) Add(A);
			}
			const TSharedPtr<FJsonObject>* U = nullptr;
			if (Beat->TryGetObjectField(TEXT("until"), U))
				for (const TCHAR* Key : { TEXT("reach"), TEXT("interact") })
					if ((*U)->TryGetArrayField(Key, A)) Add(A);
		}
		return Out;
	}

	FString PartLook(const FString& Part)
	{
		FString Text, Look;
		TSharedPtr<FJsonObject> Root;
		if (FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / TEXT("Data/Chapters") / (Part + TEXT(".json"))))
			&& FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) && Root.IsValid())
			Root->TryGetStringField(TEXT("look"), Look);
		return Look;
	}

	void Tap(ALGCharacter* A, const TCHAR* Action)
	{
		A->BotPress(FName(Action));
		A->BotRelease(FName(Action));
	}

	// UE (cm) to the chapters' JS metres (LG::FromJs: UE = (-z, x, y) * 100)
	void ToJs(const FVector& P, double& X, double& Z) { X = P.Y / 100.0; Z = -P.X / 100.0; }
}

bool LGBench::Active()
{
	static const bool bActive = []
	{
		FString Spec;
		return FParse::Value(LGLaunch::Line(), TEXT("devBenchmark="), Spec, false) && !Spec.IsEmpty();
	}();
	return bActive;
}

bool LGBench::HoldsDirector() { return GHoldDirector; }
bool LGBench::HoldsCourt() { return GHoldCourt; }

void LGBench::ReadTrigger()
{
	const FString Path = FPaths::Combine(ULGPerfSubsystem::Dir(), TEXT("Benchmark.txt"));
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path)) return;
	// (read once: the next launch by hand is a plain game)
	IFileManager::Get().Delete(*Path);
	const std::string Switches = B::TriggerToCommandLine(TCHAR_TO_UTF8(*Text));
	if (Switches.empty()) return;
	LGLaunch::AddFromTrigger(UTF8_TO_TCHAR(Switches.c_str()));
	UE_LOG(LogLastGod, Log, TEXT("Bench: trigger file read:%s"), UTF8_TO_TCHAR(Switches.c_str()));
	// cvars=lg.Name:value,... sets the game's own lg. switches for this launch only (a store build reads no
	// console and no ini overrides; the engine's own variables are never touched from here)
	FString CVars;
	if (FParse::Value(LGLaunch::Line(), TEXT("devCVars="), CVars, false))
	{
		TArray<FString> Pairs;
		CVars.ParseIntoArray(Pairs, TEXT(","));
		for (const FString& Pair : Pairs)
		{
			FString Name, Value;
			if (!Pair.Split(TEXT(":"), &Name, &Value)) continue;
			// a Development build takes the engine's variables too (r., fx., a., p., ShowFlag.: the GPU and CPU
			// ablations), set at console priority so the governor's own writes do not undo them; Shipping keeps lg. only
			const bool bGame = Name.StartsWith(TEXT("lg."));
			if (!bGame && UE_BUILD_SHIPPING) continue;
			if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(*Name))
			{
				V->Set(*Value, bGame ? ECVF_SetByCode : ECVF_SetByConsole);
				UE_LOG(LogLastGod, Log, TEXT("Bench: %s = %s"), *Name, *V->GetString());
			}
		}
	}
}

void ULGBenchSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<ULGSaveSubsystem>();
	Collection.InitializeDependency<ULGPerfSubsystem>();
	if (!LGBench::Active()) return;
	const TCHAR* C = LGLaunch::Line();
	FString Spec;
	FParse::Value(C, TEXT("devBenchmark="), Spec, false);
	FParse::Value(C, TEXT("devBenchPreset="), PresetName);
	FParse::Value(C, TEXT("devBenchRun="), RunId);
	float V = 0.f;
	if (FParse::Value(C, TEXT("devBenchSeconds="), V)) Seconds = FMath::Clamp(V, 2.f, B::MaxSeconds);
	if (FParse::Value(C, TEXT("devBenchWarmup="), V)) Warmup = FMath::Clamp(V, 0.f, 30.f);
	int32 Gov = 0;
	FParse::Value(C, TEXT("devBenchGovernor="), Gov);
	bGovernor = Gov != 0;
	OutDir = FPaths::Combine(ULGPerfSubsystem::Dir(), TEXT("Bench"));
	// (an earlier run's files go first: on Android 11+ adb's shell cannot delete what the game wrote there). the last
	// run is kept in "before"
	IFileManager& Files = IFileManager::Get();
	const FString Before = FPaths::Combine(OutDir, TEXT("before"));
	const bool bKeep = Files.FileExists(*FPaths::Combine(OutDir, TEXT("bench.json")));
	if (bKeep) Files.DeleteDirectory(*Before, false, true);
	Files.MakeDirectory(*Before, true);
	TArray<FString> Earlier;
	Files.FindFiles(Earlier, *FPaths::Combine(OutDir, TEXT("*")), true, false);
	for (const FString& F : Earlier)
		if (!bKeep || !Files.Move(*FPaths::Combine(Before, F), *FPaths::Combine(OutDir, F))) Files.Delete(*FPaths::Combine(OutDir, F));
	bList = Spec == TEXT("list");
	std::vector<std::string> Bad;
	for (const B::FAsk& A : B::Ask(TCHAR_TO_UTF8(*Spec), Bad))
	{
		Queue.Add(A.Scene);
		LGBench::FAsk& Mine = Asked.AddDefaulted_GetRef();
		Mine.Out = UTF8_TO_TCHAR(A.Out.c_str());
		for (const auto& Var : A.CVars) Mine.CVars.Emplace(FString(UTF8_TO_TCHAR(Var.first.c_str())), FString(UTF8_TO_TCHAR(Var.second.c_str())));
	}
	for (const std::string& U : Bad) if (!bList) Unknown.Add(UTF8_TO_TCHAR(U.c_str()));
	OldPreset = ULGSaveSubsystem::SavedPreset();
	MapLoaded = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &ULGBenchSubsystem::OnMapLoaded);
	bOn = true;
	UE_LOG(LogLastGod, Log, TEXT("Bench: %d scenes (%s), preset %s, %.0f s each after %.0f s warm-up, into %s"), Queue.Num(), *Spec, PresetName.IsEmpty() ? TEXT("as set") : *PresetName, Seconds, Warmup, *OutDir);
}

void ULGBenchSubsystem::Deinitialize()
{
	if (MapLoaded.IsValid()) FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(MapLoaded);
	bOn = false;
	GHoldDirector = GHoldCourt = false;
	Super::Deinitialize();
}

TStatId ULGBenchSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULGBenchSubsystem, STATGROUP_Tickables);
}

void ULGBenchSubsystem::OnMapLoaded(UWorld* World)
{
	LoadedWorld = World;
	LoadedAt = FPlatformTime::Seconds();
}

void ULGBenchSubsystem::Tick(float DeltaTime)
{
	if (!bOn) return;
	UWorld* W = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	// (real seconds: a hit-stop slows the world, not the frames)
	const float Real = FMath::Clamp(static_cast<float>(FApp::GetDeltaTime()), 0.f, B::MaxFrameS), Dt = FMath::Min(Real, 1.f);
	PhaseT += Dt;
	using P = LGBench::EPhase;
	switch (Phase)
	{
	case P::Start:
	{
		if (!W || !W->HasBegunPlay() || PhaseT < 1.0) return;
		if (bList) { WriteList(); Phase = P::Done; PhaseT = 0.0; return; }
		ULGSaveSubsystem* Save = GetGameInstance()->GetSubsystem<ULGSaveSubsystem>();
		if (!PresetName.IsEmpty() && Save)
			for (int32 I = 0; I < LGCore::Preset::Count; ++I)
				if (PresetName.Equals(Str(LGCore::Preset::Name(static_cast<LGCore::Preset::EPreset>(I))), ESearchCase::IgnoreCase))
				{
					Save->ApplyPreset(I, W);
					bPresetDone = true;
				}
		if (!PresetName.IsEmpty() && !bPresetDone) Notes.Add(FString::Printf(TEXT("unknown preset %s"), *PresetName));
		if (ULGPerfSubsystem* Perf = GetGameInstance()->GetSubsystem<ULGPerfSubsystem>()) Perf->SetBenchHold(!bGovernor);
		RunMeta = SceneMeta(W);
		RunMeta->SetStringField(TEXT("started"), FDateTime::UtcNow().ToIso8601());
		Phase = Queue.Num() ? P::Open : P::Done;
		PhaseT = 0.0;
		if (!Queue.Num()) Finish();
		return;
	}
	case P::Open:
		OpenScene(W);
		return;
	case P::Load:
		if (W && LoadedWorld.Get() == W && W->HasBegunPlay() && FPackageName::GetShortName(W->GetMapName()).Contains(TargetMap) && FPlatformTime::Seconds() - LoadedAt > 0.5)
		{
			LoadSeconds = LoadedAt - LoadStart;
			if (ULGSaveSubsystem* Save = GetGameInstance()->GetSubsystem<ULGSaveSubsystem>()) Save->ApplySettings(W);
			if (ULGPerfSubsystem* Perf = GetGameInstance()->GetSubsystem<ULGPerfSubsystem>()) Perf->SetBenchHold(!bGovernor);
			Phase = P::Stage;
			PhaseT = 0.0;
		}
		else if (PhaseT > 180.0) EndScene(TEXT("map did not open"));
		return;
	case P::Stage:
	{
		// the loading screen first (its PSO compiles): a scene is measured as it is played, after it; how long it stood is
		// the scene's gate_s
		const APlayerController* GPC = W ? W->GetFirstPlayerController() : nullptr;
		const ALGHUD* Hud = GPC ? Cast<ALGHUD>(GPC->GetHUD()) : nullptr;
		if (Hud && Hud->IsLoadingGateUp() && PhaseT < 60.0) return;
		if (!bGateDone) { bGateDone = true; GateSeconds = Hud ? Hud->GetGateSeconds() : 0.0; PhaseT = 0.0; }
		if (StageScene(W, Dt))
		{
			StageSeconds = PhaseT;
			// (a cutscene is measured from its first frame: its warm-up is what a player sees too)
			Phase = Queue[Index]->Kind == B::EKind::Cutscene || Warmup <= 0.f ? P::Capture : P::Warm;
			PhaseT = 0.0;
			if (Phase == P::Capture) BeginCapture();
		}
		else if (PhaseT > B::StageTimeout) EndScene(TEXT("not staged"));
		return;
	}
	case P::Warm:
		SceneTick(W, Dt);
		Record(W, 0, Real);
		if (PhaseT >= Warmup) { Phase = P::Capture; PhaseT = 0.0; BeginCapture(); }
		return;
	case P::Capture:
	{
		SceneTick(W, Dt);
		Record(W, 1, Real);
#if !UE_BUILD_SHIPPING
		// -devBenchProfileGPU: one GPU pass breakdown (ProfileGPU, to the log) halfway through each scene
		if (PhaseT >= Seconds * 0.5 && PhaseT - Dt < Seconds * 0.5 && GEngine && FParse::Param(LGLaunch::Line(), TEXT("devBenchProfileGPU")))
		{
			UE_LOG(LogLastGod, Log, TEXT("Bench: ProfileGPU in %s"), *Str(Queue[Index]->Name));
			GEngine->Exec(W, TEXT("ProfileGPU"));
		}
#endif
		const ALGGameMode* Mode = W ? W->GetAuthGameMode<ALGGameMode>() : nullptr;
		const bool bSceneOver = Queue[Index]->Kind == B::EKind::Cutscene && PhaseT > 3.0 && !InScene(Mode, Mode ? Mode->GetArin() : nullptr);
		if (PhaseT >= Seconds || bSceneOver) EndScene(bSceneOver ? TEXT("ok (the cutscene ended)") : TEXT("ok"));
		return;
	}
	case P::Done:
		// (the engine's CSV file is written on its own thread)
		if (PhaseT > 3.0)
		{
			bOn = false;
			UE_LOG(LogLastGod, Log, TEXT("Bench: done, quitting"));
			FPlatformMisc::RequestExit(false, TEXT("LGBench"));
		}
		return;
	}
}

void ULGBenchSubsystem::OpenScene(UWorld* World)
{
	if (!World) return;
	const B::FScene& S = *Queue[Index];
	const FString Beat = Str(S.Beat);
	FString Map = ULGSaveSubsystem::MapOfChapter(S.Chapter);
	// (as ULGSaveSubsystem::OpenChapter: a Chapter II beat past the dawn ruins is on the gorge map)
	if (S.Chapter == 2 && !Beat.IsEmpty() && !Beat.StartsWith(TEXT("dawn"))) Map = TEXT("/Game/Maps/L_Chapter2_Rimegorge");
	FString Line;
	if (!LGPacks::PrepareMap(Map, Line))
	{
		// its chapter pack is still on its way (Play, or bundletool's local testing)
		PackWait += FApp::GetDeltaTime();
		if (PackWait > 180.0) { PackWait = 0.0; EndScene(FString::Printf(TEXT("chapter pack not available: %s"), *Line)); }
		return;
	}
	PackWait = 0.0;
	Rows.Reset();
	Notes.Reset();
	Path.Reset();
	PathLen.Reset();
	SetSceneCVars();
	Frame = LastInView = LastDrawn = BotStep = Spawned = Skips = 0;
	PeakMemMB = 0.0;
	ALGEnemy::ResetCorpseStats(); // killed foes counted per scene (corpse_* in bench.json)
	AttacksAtStart = ALGEnemy::AttackStarts();
	bPlaced = bArinDown = bSawScene = bGateDone = false;
	GateSeconds = 0.0;
	TopUpCool = BotCool = 0.f;
	Cam.Reset();
	GHoldDirector = S.Kind == B::EKind::Fly;
	GHoldCourt = S.Kind == B::EKind::Shrine;
	TargetMap = FPackageName::GetShortName(Map);
	LoadedWorld.Reset();
	LoadStart = FPlatformTime::Seconds();
	Phase = LGBench::EPhase::Load;
	PhaseT = 0.0;
	UE_LOG(LogLastGod, Log, TEXT("Bench: scene %d/%d %s (%s, chapter %d at '%s', %s)"), Index + 1, Queue.Num(), *Str(S.Name), *Str(B::KindName(S.Kind)), S.Chapter, *Beat, *Map);
	UGameplayStatics::OpenLevel(World, FName(*Map), true, FString::Printf(TEXT("devChapter=%d?devCheckpoint=%s"), S.Chapter, *Beat));
}

// before the map opens, so that what is read at a spawn or a load takes them too. The engine's variables at console
// priority, as in ReadTrigger; a store build sets the game's own only
void ULGBenchSubsystem::SetSceneCVars()
{
	OldCVars.Reset();
	for (const auto& V : Asked[Index].CVars)
	{
		const bool bGame = V.Key.StartsWith(TEXT("lg."));
#if UE_BUILD_SHIPPING
		if (!bGame) { Notes.Add(FString::Printf(TEXT("%s not set: a store build takes lg. variables only"), *V.Key)); continue; }
#endif
		IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(*V.Key);
		if (!Var) { Notes.Add(FString::Printf(TEXT("%s: no such variable"), *V.Key)); continue; }
		OldCVars.Emplace(V.Key, Var->GetString());
		Var->Set(*V.Value, bGame ? ECVF_SetByCode : ECVF_SetByConsole);
		Notes.Add(FString::Printf(TEXT("%s = %s (was %s)"), *V.Key, *Var->GetString(), *OldCVars.Last().Value));
		UE_LOG(LogLastGod, Log, TEXT("Bench: %s = %s (was %s)"), *V.Key, *Var->GetString(), *OldCVars.Last().Value);
	}
}

void ULGBenchSubsystem::PutBackCVars()
{
	for (int32 I = OldCVars.Num() - 1; I >= 0; --I)
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(*OldCVars[I].Key))
		{
			// (the priority goes back too, where the engine keeps the earlier ones; then the value is made sure of)
			const EConsoleVariableFlags By = OldCVars[I].Key.StartsWith(TEXT("lg.")) ? ECVF_SetByCode : ECVF_SetByConsole;
			Var->Unset(By);
			if (Var->GetString() != OldCVars[I].Value) Var->Set(*OldCVars[I].Value, By);
		}
	OldCVars.Reset();
}

bool ULGBenchSubsystem::InScene(const ALGGameMode* Mode, const ALGCharacter* Arin) const
{
	return (Mode && Mode->GetDirector() && Mode->GetDirector()->InCutscene()) || (Arin && Arin->IsCinematic());
}

int32 ULGBenchSubsystem::AliveFoes(const ALGGameMode* Mode) const
{
	int32 N = 0;
	if (Mode)
		for (const TObjectPtr<ALGEnemy>& E : Mode->Foes)
			if (IsValid(E) && !E->IsDead()) ++N;
	return N;
}

bool ULGBenchSubsystem::StageScene(UWorld* World, float Dt)
{
	ALGGameMode* Mode = World ? World->GetAuthGameMode<ALGGameMode>() : nullptr;
	ALGCharacter* Arin = Mode ? Mode->GetArin() : nullptr;
	if (!Mode || !Arin) return false;
	const B::FScene& S = *Queue[Index];
	if (Arin->GetHealth() && Arin->GetHealth()->GetFraction() < 0.6f) Arin->GetHealth()->ResetHealth();
	switch (S.Kind)
	{
	case B::EKind::Fly:
		if (!bPlaced)
		{
			BuildPath(World, Mode);
			bPlaced = true;
		}
		if (InScene(Mode, Arin)) { Mode->SkipCinematic(); ++Skips; }
		FlyCamera(World);
		return PhaseT > 1.5;
	case B::EKind::Cutscene:
		return InScene(Mode, Arin);
	case B::EKind::Court:
		return ULGMandir::BenchCourtStands(Mode, Arin, bPlaced) && PhaseT > 1.5;
	case B::EKind::Shrine:
		return ULGMandir::BenchShrineStands(Mode, Arin, bPlaced) && PhaseT > 1.5;
	case B::EKind::Boss:
	case B::EKind::Fight:
	{
		// the scene before the fight is skipped, as a returning player skips it
		if (InScene(Mode, Arin)) { Mode->SkipCinematic(); ++Skips; return false; }
		ALGEnemy* Foe = Target(Mode, Arin);
		if (!Foe || (S.Kind == B::EKind::Boss && !Foe->IsBoss())) return false;
		if (!bPlaced)
		{
			// Arin is set down at fight distance, facing the boss (or the wave's middle)
			FVector Mid = Foe->GetActorLocation();
			if (S.Kind == B::EKind::Fight)
			{
				FVector Sum = FVector::ZeroVector;
				int32 N = 0;
				for (const TObjectPtr<ALGEnemy>& E : Mode->Foes) if (IsValid(E) && !E->IsDead()) { Sum += E->GetActorLocation(); ++N; }
				if (N) Mid = Sum / N;
			}
			FVector Away = (Arin->GetActorLocation() - Mid).GetSafeNormal2D();
			if (Away.IsNearlyZero()) Away = FVector(1, 0, 0);
			const FVector At = Mid + Away * (S.Kind == B::EKind::Boss ? B::BossStandOffM : 5.f) * 100.f;
			double X, Z;
			ToJs(At, X, Z);
			Mode->PlaceArinJs(X, Z, (-Away).Rotation().Yaw);
			bPlaced = true;
			PhaseT = 0.0;
			return false;
		}
		if (S.Kind == B::EKind::Fight) TopUp(Mode, Arin);
		return PhaseT > 1.5;
	}
	}
	return false;
}

void ULGBenchSubsystem::BuildPath(UWorld* World, ALGGameMode* Mode)
{
	const B::FScene& S = *Queue[Index];
	const FString Part = *S.Path ? Str(S.Path) : Str(B::PartFile(S.Chapter, S.Beat).c_str());
	// the part's look, as its director would have applied it (the flythrough runs no beats)
	if (S.Chapter >= 2)
		if (const FString Look = PartLook(Str(B::PartFile(S.Chapter, S.Beat).c_str())); !Look.IsEmpty())
			if (ULGLookSubsystem* L = World->GetSubsystem<ULGLookSubsystem>()) L->Apply(FPaths::ProjectContentDir() / TEXT("Data") / Look);
	TArray<FVector2D> Spots = PartSpots(Part);
	const int32 From = FMath::Clamp(S.PathFrom, 0, FMath::Max(0, Spots.Num() - 1));
	const int32 To = S.PathTo < 0 ? Spots.Num() - 1 : FMath::Clamp(S.PathTo, From, Spots.Num() - 1);
	for (int32 I = From; I <= To && Spots.IsValidIndex(I); ++I)
	{
		FVector P = LG::FromJs(Spots[I].X, 0.0, Spots[I].Y);
		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, P + FVector(0, 0, 9000.f), P - FVector(0, 0, 9000.f), ECC_WorldStatic, FCollisionQueryParams(SCENE_QUERY_STAT(LGBenchPath), true))) P.Z = Hit.ImpactPoint.Z;
		else if (Path.Num()) P.Z = Path.Last().Z - 300.f;
		Path.Add(P + FVector(0, 0, 300.f));
	}
	if (Path.Num())
	{
		double X, Z;
		ToJs(Path[0], X, Z);
		const float Yaw = Path.Num() > 1 ? (Path[1] - Path[0]).Rotation().Yaw : 0.f;
		Mode->PlaceArinJs(X, Z, Yaw);
	}
	// (too few spots: a 12 m circle round Arin)
	if (Path.Num() < 2)
	{
		Notes.Add(FString::Printf(TEXT("%d spots in %s: an orbit round Arin"), Path.Num(), *Part));
		const FVector C = Mode->GetArin() ? Mode->GetArin()->GetActorLocation() : FVector::ZeroVector;
		Path.Reset();
		for (int32 I = 0; I <= 16; ++I) Path.Add(C + FRotator(0.f, I * 22.5f, 0.f).Vector() * 1200.f + FVector(0, 0, 250.f));
	}
	PathLen.Add(0.f);
	for (int32 I = 1; I < Path.Num(); ++I) PathLen.Add(PathLen.Last() + FVector::Dist(Path[I - 1], Path[I]));
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Cam = World->SpawnActor<ACameraActor>(Path[0], FRotator::ZeroRotator, SP);
	if (Cam.IsValid()) Cam->GetCameraComponent()->SetFieldOfView(75.f);
	Notes.Add(FString::Printf(TEXT("path: %d spots of %s, %.0f m"), Path.Num(), *Part, PathLen.Last() / 100.f));
}

void ULGBenchSubsystem::FlyCamera(UWorld* World)
{
	if (!Cam.IsValid() || Path.Num() < 2) return;
	// position by the capture's clock (warm-up and capture both: the same frames on every run), the look 15 m ahead
	const bool bCapturing = Phase == LGBench::EPhase::Capture;
	const float Total = PathLen.Last();
	const float Clock = Phase == LGBench::EPhase::Warm ? 0.f : bCapturing ? static_cast<float>(PhaseT) : 0.f;
	auto At = [&](float D)
	{
		D = FMath::Clamp(D, 0.f, Total);
		int32 I = 1;
		while (I < PathLen.Num() - 1 && PathLen[I] < D) ++I;
		const float Seg = FMath::Max(1.f, PathLen[I] - PathLen[I - 1]);
		return FMath::Lerp(Path[I - 1], Path[I], (D - PathLen[I - 1]) / Seg);
	};
	const float D = Total * FMath::Clamp(Clock / FMath::Max(1.f, Seconds), 0.f, 1.f);
	const FVector Here = At(D);
	FVector Ahead = At(D + 1500.f);
	if (FVector::Dist(Ahead, Here) < 100.f) Ahead = Here + (Path.Last() - Path[Path.Num() - 2]).GetSafeNormal() * 1500.f;
	FRotator R = (Ahead - Here).Rotation();
	R.Pitch = FMath::Clamp(R.Pitch, -25.f, 10.f) - 8.f;
	R.Roll = 0.f;
	Cam->SetActorLocationAndRotation(Here, R);
	if (APlayerController* PC = World->GetFirstPlayerController(); PC && PC->GetViewTarget() != Cam.Get()) PC->SetViewTarget(Cam.Get());
}

ALGEnemy* ULGBenchSubsystem::Target(const ALGGameMode* Mode, const ALGCharacter* Arin) const
{
	ALGEnemy* Best = nullptr;
	float BestD = TNumericLimits<float>::Max();
	for (const TObjectPtr<ALGEnemy>& E : Mode->Foes)
	{
		if (!IsValid(E) || E->IsDead() || E->IsHidden()) continue;
		// (a boss scene fights the boss)
		const float D = FVector::DistSquared(E->GetActorLocation(), Arin->GetActorLocation()) * (E->IsBoss() ? 0.01f : 1.f);
		if (D < BestD) { BestD = D; Best = E.Get(); }
	}
	return Best;
}

void ULGBenchSubsystem::TopUp(ALGGameMode* Mode, const ALGCharacter* Arin)
{
	const B::FScene& S = *Queue[Index];
	TopUpCool -= static_cast<float>(FApp::GetDeltaTime());
	if (S.Foes <= 0 || TopUpCool > 0.f) return;
	TopUpCool = 2.f;
	TArray<ALGEnemy*> Kinds;
	for (const TObjectPtr<ALGEnemy>& E : Mode->Foes) if (IsValid(E) && !E->IsDead() && !E->IsBoss()) Kinds.Add(E.Get());
	if (!Kinds.Num()) return;
	// the wave's own kinds, on a ring 6-9 m round Arin, at the same angles every run
	for (int32 N = AliveFoes(Mode); N < S.Foes; ++N, ++Spawned)
	{
		const ALGEnemy* Like = Kinds[Spawned % Kinds.Num()];
		const FVector At = Arin->GetActorLocation() + FRotator(0.f, Spawned * 137.5f, 0.f).Vector() * (600.f + 100.f * (Spawned % 4));
		double X, Z;
		ToJs(At, X, Z);
		const float Hp = Like->GetHealth() ? Like->GetHealth()->GetMaxHealth() : 100.f;
		if (!Mode->SpawnFoe(Like->GetKind(), X, Z, Hp)) break;
	}
}

void ULGBenchSubsystem::Fight(ALGCharacter* A, ALGEnemy* Foe, float Dt)
{
	if (!Foe) { A->BotMove(FVector2D::ZeroVector); return; }
	if (A->GetLockTarget() != Foe) A->BotLockOn(Foe);
	const FVector To = (Foe->GetActorLocation() - A->GetActorLocation()) * FVector(1, 1, 0);
	const float Dist = To.Size() / 100.f;
	const float Reach = Foe->IsBoss() ? 2.6f * Foe->BossReachScale() : 2.f;
	if (Dist > Reach)
	{
		// the stick toward the foe, read against the view's yaw as a player's thumb is
		const FVector Way = To.GetSafeNormal();
		const float Yaw = A->GetControlRotation().Yaw;
		const FVector Fwd = FRotator(0.f, Yaw, 0.f).Vector(), Right = FRotator(0.f, Yaw + 90.f, 0.f).Vector();
		A->BotMove(FVector2D(FVector::DotProduct(Way, Right), FVector::DotProduct(Way, Fwd)).GetSafeNormal());
		return;
	}
	A->BotMove(FVector2D::ZeroVector);
	BotCool -= Dt;
	if (BotCool > 0.f) return;
	A->SetActorRotation(FRotator(0.f, To.Rotation().Yaw, 0.f));
	// light, light, light, heavy; the Ash Fury now and then (its effects are part of what is measured); a boss's opening
	const bool bHeavy = BotStep % 4 == 3;
	if (Foe->IsBoss() && Foe->IsExposed() && BotStep % 6 == 5) Tap(A, TEXT("IA_Pull"));
	else Tap(A, bHeavy ? TEXT("IA_Heavy") : TEXT("IA_Light"));
	if (BotStep % 24 == 23) Tap(A, TEXT("IA_Fury"));
	++BotStep;
	BotCool = bHeavy ? 0.6f : 0.28f;
}

void ULGBenchSubsystem::SceneTick(UWorld* World, float Dt)
{
	ALGGameMode* Mode = World ? World->GetAuthGameMode<ALGGameMode>() : nullptr;
	ALGCharacter* Arin = Mode ? Mode->GetArin() : nullptr;
	if (!Mode || !Arin) return;
	const B::FScene& S = *Queue[Index];
	// Arin cannot fall in a benchmark (a defeat would end the fight being measured)
	if (ULGHealthComponent* H = Arin->GetHealth())
	{
		if (H->GetFraction() <= 0.f && !bArinDown) { bArinDown = true; Notes.Add(FString::Printf(TEXT("Arin fell %.1f s in"), PhaseT)); }
		if (H->GetFraction() < 0.6f) H->ResetHealth();
	}
	switch (S.Kind)
	{
	case B::EKind::Fly:
		if (InScene(Mode, Arin)) { Mode->SkipCinematic(); ++Skips; }
		FlyCamera(World);
		break;
	case B::EKind::Cutscene:
		bSawScene = bSawScene || InScene(Mode, Arin);
		break;
	case B::EKind::Court:
		if (Phase == LGBench::EPhase::Capture) ULGMandir::BenchCourt(Mode, Arin, BotStep);
		break;
	case B::EKind::Shrine:
		if (Phase != LGBench::EPhase::Capture) break;
		GHoldCourt = false;
		ULGMandir::BenchShrine(Mode, Arin, BotStep, Dt);
		break;
	case B::EKind::Boss:
	case B::EKind::Fight:
	{
		if (InScene(Mode, Arin)) { Mode->SkipCinematic(); ++Skips; Arin->BotMove(FVector2D::ZeroVector); break; }
		// the foes are kept above a quarter of their health: the fight lasts the whole capture. Not Veyr while
		// lg.QAVeyrHealth holds him low (a QA run that must reach his finisher; default 0)
		static const IConsoleVariable* QAVeyr = IConsoleManager::Get().FindConsoleVariable(TEXT("lg.QAVeyrHealth"));
		const bool bQAVeyr = QAVeyr && QAVeyr->GetFloat() > 0.f;
		for (const TObjectPtr<ALGEnemy>& E : Mode->Foes)
			if (IsValid(E) && !E->IsDead() && !(bQAVeyr && E->GetKind() == ELGFoeKind::Veyr) && E->GetHealth() && E->GetHealth()->GetFraction() < B::KeepAlive) E->GetHealth()->ResetHealth();
		if (S.Kind == B::EKind::Fight) TopUp(Mode, Arin);
		Fight(Arin, Target(Mode, Arin), Dt);
		break;
	}
	}
}

void ULGBenchSubsystem::Record(UWorld* World, uint8 InPhase, float Dt)
{
	LGBench::FRow R;
	R.Phase = InPhase;
	R.T = Rows.Num() ? Rows.Last().T + Dt : 0.f;
	if (Rows.Num() && Rows.Last().Phase != InPhase) R.T = 0.f;
	R.FrameMs = Dt * 1000.f;
	R.GameMs = FPlatformTime::ToMilliseconds(GGameThreadTime);
	R.RenderMs = FPlatformTime::ToMilliseconds(GRenderThreadTime);
	R.GpuMs = FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0));
	// (on OpenGL the driver's own work is done on this thread; 0 where the RHI has none)
	R.RhiMs = FPlatformTime::ToMilliseconds(GRHIThreadTime);
	R.Draws = GNumDrawCallsRHI[0];
	R.Prims = GNumPrimitivesDrawnRHI[0];
	R.ScreenPct = CVarFloat(TEXT("r.ScreenPercentage"));
	// (memory every tenth frame: the platform's stats read the process status)
	R.MemMB = Rows.Num() ? Rows.Last().MemMB : 0.f;
	if (Frame % 10 == 0)
	{
		const FPlatformMemoryStats M = FPlatformMemory::GetStats();
		R.MemMB = static_cast<float>(M.UsedPhysical / (1024.0 * 1024.0));
		PeakMemMB = FMath::Max(PeakMemMB, static_cast<double>(R.MemMB));
	}
	const ALGGameMode* Mode = World ? World->GetAuthGameMode<ALGGameMode>() : nullptr;
	R.Cine = InScene(Mode, Mode ? Mode->GetArin() : nullptr) ? 1 : 0;
	R.Alive = R.InView = R.Drawn = -1;
	// the invisible-foe probe four times a second at 30 fps (every eighth frame)
	if (Frame % 8 == 0)
	{
		int32 InView = 0, Drawn = 0;
		ULGPerfSubsystem::ProbeFoes(World, InView, Drawn);
		R.Alive = static_cast<int16>(AliveFoes(Mode));
		R.InView = static_cast<int16>(InView);
		R.Drawn = static_cast<int16>(Drawn);
		CSV_CUSTOM_STAT(LGBench, FoesInView, InView, ECsvCustomStatOp::Set);
		CSV_CUSTOM_STAT(LGBench, FoesDrawn, Drawn, ECsvCustomStatOp::Set);
	}
	CSV_CUSTOM_STAT(LGBench, ScreenPercent, R.ScreenPct, ECsvCustomStatOp::Set);
	CSV_CUSTOM_STAT(LGBench, Cutscene, static_cast<int32>(R.Cine), ECsvCustomStatOp::Set);
	++Frame;
	Rows.Add(R);
}

void ULGBenchSubsystem::BeginCapture()
{
#if CSV_PROFILER
	if (FCsvProfiler* P = FCsvProfiler::Get())
	{
		const B::FScene& S = *Queue[Index];
		P->BeginCapture(-1, OutDir, Asked[Index].Out + TEXT(".prof.csv"));
		CSV_METADATA(TEXT("LGScene"), *Str(S.Name));
		CSV_METADATA(TEXT("LGPreset"), PresetName.IsEmpty() ? TEXT("as set") : *PresetName);
	}
#endif
}

TSharedPtr<FJsonObject> ULGBenchSubsystem::SceneMeta(UWorld* World) const
{
	TSharedPtr<FJsonObject> O = MakeShared<FJsonObject>();
	O->SetStringField(TEXT("device_profile"), UDeviceProfileManager::Get().GetActiveDeviceProfileName());
	O->SetStringField(TEXT("preset"), Str(LGCore::Preset::Name(LGCore::Preset::Clamp(ULGSaveSubsystem::SavedPreset()))));
	O->SetStringField(TEXT("preset_asked"), PresetName);
	O->SetStringField(TEXT("build"), LexToString(FApp::GetBuildConfiguration()));
	O->SetStringField(TEXT("platform"), UGameplayStatics::GetPlatformName());
	O->SetStringField(TEXT("rhi"), GDynamicRHI ? GDynamicRHI->GetName() : TEXT(""));
	O->SetStringField(TEXT("gpu"), GRHIAdapterName);
	O->SetStringField(TEXT("engine"), FEngineVersion::Current().ToString(EVersionComponent::Patch));
	FString Version;
	GConfig->GetString(TEXT("/Script/AndroidRuntimeSettings.AndroidRuntimeSettings"), TEXT("VersionDisplayName"), Version, GEngineIni);
	O->SetStringField(TEXT("version"), Version);
	O->SetStringField(TEXT("run"), RunId);
	O->SetBoolField(TEXT("csv_profiler"), CSV_PROFILER != 0);
	O->SetBoolField(TEXT("governor"), bGovernor);
	O->SetNumberField(TEXT("seconds"), Seconds);
	O->SetNumberField(TEXT("warmup"), Warmup);
	const Scalability::FQualityLevels Q = Scalability::GetQualityLevels();
	TSharedPtr<FJsonObject> QO = MakeShared<FJsonObject>();
	QO->SetNumberField(TEXT("view_distance"), Q.ViewDistanceQuality);
	QO->SetNumberField(TEXT("shadows"), Q.ShadowQuality);
	QO->SetNumberField(TEXT("post"), Q.PostProcessQuality);
	QO->SetNumberField(TEXT("textures"), Q.TextureQuality);
	QO->SetNumberField(TEXT("effects"), Q.EffectsQuality);
	QO->SetNumberField(TEXT("foliage"), Q.FoliageQuality);
	QO->SetNumberField(TEXT("shading"), Q.ShadingQuality);
	O->SetObjectField(TEXT("quality"), QO);
	const float SP = CVarFloat(TEXT("r.ScreenPercentage"));
	O->SetNumberField(TEXT("screen_percentage"), SP);
	O->SetNumberField(TEXT("mobile_content_scale"), CVarFloat(TEXT("r.MobileContentScaleFactor")));
	O->SetNumberField(TEXT("quality_cap"), CVarFloat(TEXT("lg.QualityCap")));
	FIntPoint Size(0, 0);
	if (GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport) Size = GEngine->GameViewport->Viewport->GetSizeXY();
	O->SetNumberField(TEXT("viewport_w"), Size.X);
	O->SetNumberField(TEXT("viewport_h"), Size.Y);
	O->SetNumberField(TEXT("render_w"), FMath::RoundToInt(Size.X * FMath::Max(SP, 0.f) / 100.f));
	O->SetNumberField(TEXT("render_h"), FMath::RoundToInt(Size.Y * FMath::Max(SP, 0.f) / 100.f));
	if (const UGameUserSettings* G = GEngine ? GEngine->GetGameUserSettings() : nullptr) O->SetNumberField(TEXT("frame_cap"), G->GetFrameRateLimit());
	O->SetNumberField(TEXT("thermal"), static_cast<int32>(FPlatformMisc::GetDeviceThermalState()));
	if (const ULGPerfSubsystem* Perf = GetGameInstance()->GetSubsystem<ULGPerfSubsystem>()) O->SetNumberField(TEXT("governor_step"), Perf->GetStep());
	if (World) O->SetStringField(TEXT("map"), FPackageName::GetShortName(World->GetMapName()));
	return O;
}

void ULGBenchSubsystem::EndScene(const FString& Status)
{
	const B::FScene& S = *Queue[Index];
	const FString Name = Asked[Index].Out;
	UWorld* W = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
#if CSV_PROFILER
	if (FCsvProfiler* P = FCsvProfiler::Get(); P && FCsvProfiler::IsCapturing()) P->EndCapture();
#endif
	// the frames, written after the capture (no file work while it measures)
	FString Csv = TEXT("t,phase,frame_ms,game_ms,render_ms,gpu_ms,draws,prims,mem_mb,foes_alive,foes_in_view,foes_drawn,cine,screen_pct,rhi_ms\n");
	Csv.Reserve(Rows.Num() * 80);
	auto Opt = [](int16 V) { return V < 0 ? FString() : FString::FromInt(V); };
	for (const LGBench::FRow& R : Rows)
		Csv += FString::Printf(TEXT("%.4f,%s,%.2f,%.2f,%.2f,%.2f,%d,%d,%.0f,%s,%s,%s,%d,%.0f,%.2f\n"), R.T, R.Phase ? TEXT("c") : TEXT("w"), R.FrameMs, R.GameMs, R.RenderMs, R.GpuMs, R.Draws, R.Prims, R.MemMB,
			*Opt(R.Alive), *Opt(R.InView), *Opt(R.Drawn), R.Cine, R.ScreenPct, R.RhiMs);
	const bool bFrames = Rows.Num() > 0;
	if (bFrames) FFileHelper::SaveStringToFile(Csv, *FPaths::Combine(OutDir, Name + TEXT(".csv")));
	TSharedPtr<FJsonObject> O = SceneMeta(W);
	O->SetStringField(TEXT("name"), Name);
	O->SetStringField(TEXT("scene"), Str(S.Name));
	{
		// the scene's own console variables, as they stood while it was measured
		TSharedPtr<FJsonObject> CV = MakeShared<FJsonObject>();
		for (const auto& V : Asked[Index].CVars)
			if (const IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(*V.Key)) CV->SetStringField(V.Key, Var->GetString());
		O->SetObjectField(TEXT("cvars"), CV);
	}
	O->SetStringField(TEXT("kind"), Str(B::KindName(S.Kind)));
	O->SetStringField(TEXT("what"), Str(S.What));
	O->SetNumberField(TEXT("chapter"), S.Chapter);
	O->SetStringField(TEXT("beat"), Str(S.Beat));
	O->SetStringField(TEXT("status"), Status);
	O->SetBoolField(TEXT("ok"), Status.StartsWith(TEXT("ok")));
	O->SetStringField(TEXT("csv"), bFrames ? Name + TEXT(".csv") : FString());
	O->SetNumberField(TEXT("load_s"), LoadSeconds);
	O->SetNumberField(TEXT("stage_s"), StageSeconds);
	O->SetNumberField(TEXT("gate_s"), GateSeconds);
	O->SetNumberField(TEXT("captured_s"), Phase == LGBench::EPhase::Capture ? PhaseT : 0.0);
	O->SetNumberField(TEXT("frames"), Rows.Num());
	O->SetNumberField(TEXT("mem_peak_mb"), PeakMemMB);
	O->SetNumberField(TEXT("process_peak_mb"), static_cast<double>(FPlatformMemory::GetStats().PeakUsedPhysical) / (1024.0 * 1024.0));
	O->SetNumberField(TEXT("foes_target"), S.Foes);
	O->SetNumberField(TEXT("foes_spawned"), Spawned);
	O->SetNumberField(TEXT("cutscenes_skipped"), Skips);
	O->SetBoolField(TEXT("arin_fell"), bArinDown);
	O->SetNumberField(TEXT("foe_attacks"), ALGEnemy::AttackStarts() - AttacksAtStart);
	// how long killed foes stayed (blow to gone); a foe still lying there counts by how long it has been dead.
	// The perf gate fails a scene over LGCore::FoeFinish::GateLimit (3.5 s)
	{
		int32 Gone = 0, Over = 0;
		float MaxS = 0.f;
		ALGEnemy::CorpseStats(W, Gone, MaxS, Over);
		O->SetNumberField(TEXT("corpse_count"), Gone);
		O->SetNumberField(TEXT("corpse_max_s"), MaxS);
		O->SetNumberField(TEXT("corpse_over_limit"), Over);
	}
	TArray<TSharedPtr<FJsonValue>> N;
	for (const FString& Line : Notes) N.Add(MakeShared<FJsonValueString>(Line));
	O->SetArrayField(TEXT("notes"), N);
	Results.Add(MakeShared<FJsonValueObject>(O));
	UE_LOG(LogLastGod, Log, TEXT("Bench: %s %s, %d frames, load %.1f s"), *Name, *Status, Rows.Num(), LoadSeconds);
	Rows.Reset();
	PutBackCVars();
	WriteRun(false);
	++Index;
	PhaseT = 0.0;
	if (Index < Queue.Num()) Phase = LGBench::EPhase::Open;
	else Finish();
}

void ULGBenchSubsystem::WriteRun(bool bFinished) const
{
	TSharedPtr<FJsonObject> O = RunMeta.IsValid() ? RunMeta : MakeShared<FJsonObject>();
	O->SetBoolField(TEXT("finished"), bFinished);
	if (bFinished) O->SetStringField(TEXT("ended"), FDateTime::UtcNow().ToIso8601());
	O->SetArrayField(TEXT("scenes"), Results);
	TArray<TSharedPtr<FJsonValue>> U;
	for (const FString& Name : Unknown) U.Add(MakeShared<FJsonValueString>(Name));
	O->SetArrayField(TEXT("unknown_scenes"), U);
	TArray<TSharedPtr<FJsonValue>> Names;
	for (const LGBench::FAsk& A : Asked) Names.Add(MakeShared<FJsonValueString>(A.Out));
	O->SetArrayField(TEXT("asked"), Names);
	FFileHelper::SaveStringToFile(JsonText(O), *FPaths::Combine(OutDir, TEXT("bench.json")));
}

void ULGBenchSubsystem::WriteList() const
{
	TArray<TSharedPtr<FJsonValue>> All;
	for (const B::FScene& S : B::Scenes())
	{
		TSharedPtr<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("name"), Str(S.Name));
		O->SetStringField(TEXT("kind"), Str(B::KindName(S.Kind)));
		O->SetNumberField(TEXT("chapter"), S.Chapter);
		O->SetStringField(TEXT("beat"), Str(S.Beat));
		O->SetStringField(TEXT("what"), Str(S.What));
		All.Add(MakeShared<FJsonValueObject>(O));
	}
	TSharedPtr<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetArrayField(TEXT("scenes"), All);
	FFileHelper::SaveStringToFile(JsonText(Root), *FPaths::Combine(OutDir, TEXT("bench-scenes.json")));
}

void ULGBenchSubsystem::Finish()
{
	GHoldDirector = GHoldCourt = false;
	// the player's own preset back (a fresh install had none: the bench's stays)
	if (bPresetDone && OldPreset >= 0)
		if (ULGSaveSubsystem* Save = GetGameInstance()->GetSubsystem<ULGSaveSubsystem>()) Save->ApplyPreset(OldPreset, GetGameInstance()->GetWorld());
	if (ULGPerfSubsystem* Perf = GetGameInstance()->GetSubsystem<ULGPerfSubsystem>()) Perf->SetBenchHold(false);
	WriteRun(true);
	Phase = LGBench::EPhase::Done;
	PhaseT = 0.0;
}
