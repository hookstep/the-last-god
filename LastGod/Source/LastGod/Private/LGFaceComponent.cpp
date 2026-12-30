// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGFaceComponent.h"
#include "LGHeadAnimInstance.h"

#include "LastGod.h"
#include "LGChapter.h"
#include "LGCharacter.h"
#include "LGComboComponent.h"
#include "LGEnemy.h"
#include "LGGameMode.h"
#include "LGHealthComponent.h"
#include "LGCameraGuard.h"
#include "LGPerf.h"
#include "AnimationRuntime.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

using namespace LGCore;

namespace
{
	const FName HeadBone(TEXT("head"));

	FAutoConsoleCommandWithWorldAndArgs GFaceCommand(
		TEXT("lg.Face"),
		TEXT("Arin's face: lg.Face <Neutral|Fierce|Anger|Roar|Pain|Grief|Blink|Off> [weight 0..1]"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (!World) return;
			const FString Expr = Args.Num() ? Args[0] : TEXT("Off");
			const float W = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 1.f;
			for (TActorIterator<ACharacter> It(World); It; ++It)
				if (ULGFaceComponent* F = It->FindComponentByClass<ULGFaceComponent>()) F->Force(Expr, W);
		}));
}

ULGFaceComponent::ULGFaceComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	for (int32 I = 0; I < Face::NumMorphs; ++I) MorphNames[I] = FName(UTF8_TO_TCHAR(Face::MorphName(static_cast<Face::EMorph>(I))));
}

ULGFaceComponent* ULGFaceComponent::Attach(ACharacter* Owner)
{
	if (!Owner || !Owner->GetMesh()) return nullptr;
	if (ULGFaceComponent* Have = Owner->FindComponentByClass<ULGFaceComponent>()) return Have;
	const USkeletalMesh* Mesh = Owner->GetMesh()->GetSkeletalMeshAsset();
	if (!Mesh || !Mesh->FindMorphTarget(TEXT("Blink_L")))
	{
		UE_LOG(LogLastGod, Log, TEXT("Face: %s has no face morph targets, the face stays still"), Mesh ? *Mesh->GetName() : TEXT("no mesh"));
		return nullptr;
	}
	ULGFaceComponent* F = NewObject<ULGFaceComponent>(Owner, TEXT("Face"));
	F->RegisterComponent();
	UE_LOG(LogLastGod, Log, TEXT("Face: %s, %d morph targets"), *Mesh->GetName(), Mesh->GetMorphTargets().Num());
	return F;
}

ULGFaceComponent* ULGFaceComponent::AttachFather(AActor* Owner, USkeletalMeshComponent* Mesh)
{
	if (!Owner || !Mesh) return nullptr;
	if (ULGFaceComponent* Have = Owner->FindComponentByClass<ULGFaceComponent>()) return Have;
	const USkeletalMesh* Asset = Mesh->GetSkeletalMeshAsset();
	if (!Asset || !Asset->FindMorphTarget(TEXT("Blink_L")))
	{
		UE_LOG(LogLastGod, Log, TEXT("Face: the father's %s has no face morph targets, his face stays still"), Asset ? *Asset->GetName() : TEXT("no mesh"));
		return nullptr;
	}
	ULGFaceComponent* F = NewObject<ULGFaceComponent>(Owner, TEXT("FatherFace"));
	F->bFather = true;
	F->OwnMesh = Mesh;
	F->RegisterComponent();
	UE_LOG(LogLastGod, Log, TEXT("Face: the father on %s, %d morph targets, %d cues in %s, eyes close at %.1f s"), *Asset->GetName(), Asset->GetMorphTargets().Num(), F->OwnCues.Num(), *F->OwnScene, F->CloseAt);
	return F;
}

int32 ULGFaceComponent::MorphPlayFrames = 0;
int32 ULGFaceComponent::MorphCutFrames = 0;

bool ULGFaceComponent::SceneView(const UWorld* World)
{
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	return PC && PC->PlayerCameraManager && PC->PlayerCameraManager->GetViewTarget() != PC->GetPawn();
}

int32 ULGFaceComponent::MorphABState()
{
	static const float Window = [] { float W = 0.f; FParse::Value(LGLaunch::Line(), TEXT("devMorphAB="), W); return W; }();
	if (Window <= 0.f) return -1;
	return (static_cast<int64>(FPlatformTime::Seconds() / Window) & 1) ? 0 : 1;
}

void ULGFaceComponent::Event(AActor* Who, Face::EEvent E)
{
	if (ULGFaceComponent* F = Who ? Who->FindComponentByClass<ULGFaceComponent>() : nullptr) F->Trigger(E);
}

void ULGFaceComponent::BeginPlay()
{
	Super::BeginPlay();
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	Face::Reset(State, Now, GetUniqueID() * 2654435761u + 1u);
	// the father has no resting scowl (that is Arin's icon face)
	if (bFather) State.RestScale = 0.f;
	if (const ALGCharacter* C = Cast<ALGCharacter>(GetOwner()))
	{
		if (ULGComboComponent* Combo = C->GetCombo()) Combo->OnMoveStarted.AddDynamic(this, &ULGFaceComponent::OnMove);
		if (ULGHealthComponent* H = C->GetHealth()) H->OnDamaged.AddDynamic(this, &ULGFaceComponent::OnDamaged);
	}
	LoadCues();
}

const Face::LipTrack* ULGFaceComponent::LipFor(const FString& Voice)
{
	// every voice line's loudness, read once (Content/Data/LipSync.csv, Tools/lip_env.py); the map is never
	// added to after, so the pointers it hands out stay good for the game's life
	static TMap<FString, Face::LipTrack> Tracks;
	static bool bLoaded = false;
	if (!bLoaded)
	{
		bLoaded = true;
		TArray<FString> Rows;
		if (FFileHelper::LoadFileToStringArray(Rows, *(FPaths::ProjectContentDir() / TEXT("Data/LipSync.csv"))))
			for (const FString& R : Rows)
			{
				std::string Name;
				Face::LipTrack T;
				if (Face::ParseLipRow(TCHAR_TO_UTF8(*R), Name, T)) Tracks.Add(UTF8_TO_TCHAR(Name.c_str()), MoveTemp(T));
			}
		UE_LOG(LogLastGod, Log, TEXT("Face: %d voice lines carry a lip track"), Tracks.Num());
	}
	return Voice.IsEmpty() ? nullptr : Tracks.Find(Voice);
}

void ULGFaceComponent::LoadCues()
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / TEXT("Data/Faces.json")))) return;
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) return;
	const TSharedPtr<FJsonObject>* Scenes = nullptr;
	// the father's own block (his scene, his cues, his speaker, when his eyes close)
	const TSharedPtr<FJsonObject>* Father = nullptr;
	if (bFather && Root->TryGetObjectField(TEXT("father"), Father))
	{
		(*Father)->TryGetStringField(TEXT("scene"), OwnScene);
		(*Father)->TryGetStringField(TEXT("speaker"), OwnSpeaker);
		double C = -1.0;
		if ((*Father)->TryGetNumberField(TEXT("closeAt"), C)) CloseAt = static_cast<float>(C);
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if ((*Father)->TryGetArrayField(TEXT("cues"), List))
			for (const TSharedPtr<FJsonValue>& V : *List)
			{
				const TArray<TSharedPtr<FJsonValue>>& L = V->AsArray();
				if (L.Num() < 3) continue;
				FCue Cue;
				Cue.At = static_cast<float>(L[0]->AsNumber());
				Cue.Expr = Face::ExprFromName(TCHAR_TO_UTF8(*L[1]->AsString()));
				Cue.Weight = static_cast<float>(L[2]->AsNumber());
				OwnCues.Add(Cue);
			}
		Cues.Add(OwnScene, OwnCues);
		return;
	}
	if (!Root->TryGetObjectField(TEXT("scenes"), Scenes)) return;
	for (const TPair<FString, TSharedPtr<FJsonValue>> It : (*Scenes)->Values)
	{
		TArray<FCue>& List = Cues.Add(It.Key);
		for (const TSharedPtr<FJsonValue>& V : It.Value->AsArray())
		{
			const TArray<TSharedPtr<FJsonValue>>& L = V->AsArray();
			if (L.Num() < 3) continue;
			FCue C;
			C.At = static_cast<float>(L[0]->AsNumber());
			C.Expr = Face::ExprFromName(TCHAR_TO_UTF8(*L[1]->AsString()));
			C.Weight = static_cast<float>(L[2]->AsNumber());
			List.Add(C);
		}
	}
}

void ULGFaceComponent::Trigger(Face::EEvent E)
{
	if (UWorld* W = GetWorld()) Face::Trigger(State, E, W->GetTimeSeconds());
}

void ULGFaceComponent::Hold(Face::EExpr E, float Weight)
{
	Face::Hold(State, E, Weight);
}

void ULGFaceComponent::Force(const FString& Expr, float Weight)
{
	bForced = !Expr.Equals(TEXT("Off"), ESearchCase::IgnoreCase);
	Forced = Face::Weights();
	if (!bForced) return;
	if (Expr.Equals(TEXT("Blink"), ESearchCase::IgnoreCase))
	{
		Forced[Face::EMorph::Blink_L] = Forced[Face::EMorph::Blink_R] = FMath::Clamp(Weight, 0.f, 1.f);
		return;
	}
	// (one morph target by its own name: "lg.Face JawOpen 1", for a head's pose checks)
	for (int32 I = 0; I < Face::NumMorphs; ++I)
		if (Expr.Equals(MorphNames[I].ToString(), ESearchCase::IgnoreCase)) { Forced.W[I] = FMath::Clamp(Weight, 0.f, 1.f); return; }
	const Face::Weights P = Face::Pose(Face::ExprFromName(TCHAR_TO_UTF8(*Expr)));
	for (int32 I = 0; I < Face::NumMorphs; ++I) Forced.W[I] = P.W[I] * FMath::Clamp(Weight, 0.f, 1.f);
}

void ULGFaceComponent::OnMove(FName MoveId)
{
	const ALGCharacter* C = Cast<ALGCharacter>(GetOwner());
	const ULGComboComponent* Combo = C ? C->GetCombo() : nullptr;
	if (const MoveSpec* M = Combo ? Combo->GetCurrentMove() : nullptr) Trigger(Face::MoveEvent(M->Input, M->StringName));
}

void ULGFaceComponent::OnDamaged(float Amount, float Remaining)
{
	if (Amount > 0.5f) Trigger(Face::EEvent::Hit);
}

USkeletalMeshComponent* ULGFaceComponent::FaceMesh() const
{
	if (OwnMesh.IsValid()) return OwnMesh.Get();
	// a person's own face component carries the morphs when there is one
	if (const AActor* O = GetOwner())
	{
		const TArray<UActorComponent*> Faces = O->GetComponentsByTag(USkeletalMeshComponent::StaticClass(), TEXT("MetaFace"));
		if (Faces.Num() > 0) return Cast<USkeletalMeshComponent>(Faces[0]);
	}
	const ACharacter* C = Cast<ACharacter>(GetOwner());
	return C ? C->GetMesh() : nullptr;
}

static TAutoConsoleVariable<int32> CVarPlayLip(TEXT("lg.PlayLip"), 1, TEXT("1.0.42 bisect: 0 = no lip sync outside cutscenes (in-play lines, boss taunts)"));

void ULGFaceComponent::TickScene(double Now)
{
	const ALGGameMode* Mode = GetWorld()->GetAuthGameMode<ALGGameMode>();
	const ALGChapterDirector* Dir = Mode ? Mode->GetDirector() : nullptr;
	const bool bCut = Dir && Dir->InCutscene();
	if (bCut)
	{
		if (Dir->GetCutName() != CutName)
		{
			CutName = Dir->GetCutName();
			// (the cues are times in the sequence, and a scene may open past its start: the cold open's LS_C1_Attack
			// opens at the bell, 20.67 s in)
			CutStart = Now - Dir->GetSceneOpenedAt();
			CueIndex = 0;
			Face::Hold(State, Face::EExpr::Neutral, 0.f);
		}
		if (const TArray<FCue>* List = Cues.Find(CutName))
			while (CueIndex < List->Num() && (*List)[CueIndex].At <= Now - CutStart)
			{
				Face::Hold(State, (*List)[CueIndex].Expr, (*List)[CueIndex].Weight);
				++CueIndex;
			}
	}
	else if (!CutName.IsEmpty())
	{
		CutName.Empty();
		Face::Hold(State, Face::EExpr::Neutral, 0.f);
	}
	// the father's eyes close as the cold leaves his hands (and open again for any later scene)
	if (bFather) Face::CloseEyes(State, bCut && CutName == OwnScene && CloseAt >= 0.f && Now - CutStart >= CloseAt ? 1.f : State.LidsTarget);
	const FLGLine* L = Dir ? Dir->CurrentLine() : nullptr;
	// his line starts, and the scene's shot comes onto his face with it: he blinks soon after (the face is in the frustum
	// through the other speaker's shot too, so "newly on screen" cannot tell the cut; the line can)
	const bool bSpeaking = L && L->Speaker == (bFather ? OwnSpeaker : FString(TEXT("Arin")));
	if (bSpeaking && State.TalkStart < 0.0) Face::BlinkSoon(State, Now);
	// the jaw follows the line's own voice, and is still once it ends (or for a line with no voice)
	// (and only while its voice plays, timed from the line's own start)
	const bool bVoiced = bSpeaking && Dir && Dir->LineVoiced() && (bCut || CVarPlayLip.GetValueOnGameThread() != 0);
	Face::Talk(State, bVoiced, Now, bVoiced ? LipFor(L->Voice) : nullptr);
	if (bVoiced) State.TalkStart = Dir->LineStartedAt();
	if (bFather) return;
	// a line in a boss fight (the boss's taunt or Arin's answer): he roars back
	if (!L) LastLine.Reset();
	else if (L->Text != LastLine)
	{
		LastLine = L->Text;
		if (!bCut && !L->Speaker.IsEmpty())
			for (TActorIterator<ALGEnemy> It(GetWorld()); It; ++It)
				if (It->IsBoss() && !It->IsDead() && !It->IsHidden() && FVector::DistSquared(It->GetActorLocation(), GetOwner()->GetActorLocation()) < FMath::Square(4000.f))
				{
					Face::Trigger(State, Face::EEvent::BossBark, Now);
					break;
				}
	}
}

namespace
{
	// the speakers whose jaw an expression held this frame (the lip gate leaves the frame out)
	TSet<FString>& JawFaceNotes() { static TSet<FString> M; return M; }
}

void ULGFaceComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	USkeletalMeshComponent* Mesh = FaceMesh();
	UWorld* World = GetWorld();
	if (!Mesh || !World) return;
	const double Now = World->GetTimeSeconds();
	if (const ALGCharacter* C = Cast<ALGCharacter>(GetOwner()))
	{
		const bool bFury = C->GetCombo() && C->GetCombo()->IsFuryActive();
		if (bFury && !bWasFury) Face::Trigger(State, Face::EEvent::Fury, Now);
		bWasFury = bFury;
		State.bInFight = C->IsInCombat(1500.f);
	}
	TickScene(Now);
	Shown = bForced ? Forced : Face::Tick(State, Now, DeltaTime);

	// on screen and near the lens only
	const APlayerController* PC = World->GetFirstPlayerController();
	const FVector Lens = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : Mesh->GetComponentLocation();
	const FVector Head = Mesh->DoesSocketExist(HeadBone) ? Mesh->GetSocketLocation(HeadBone) : Mesh->Bounds.Origin;
	static IConsoleVariable* Quality = IConsoleManager::Get().FindConsoleVariable(TEXT("r.MaterialQualityLevel"));
	// (or a hot phone, its effects cut to 0 by the governor: the materials' quality no longer goes down with them, LGPerf.cpp, HoldMapSwitches)
	static const IConsoleVariable* Effects = IConsoleManager::Get().FindConsoleVariable(TEXT("sg.EffectsQuality"));
	const bool bLow = (Quality && Quality->GetInt() == 0) || (Effects && Effects->GetInt() == 0);
	const ALGGameMode* Mode = World->GetAuthGameMode<ALGGameMode>();
	const bool bCut = (Mode && Mode->GetDirector() && Mode->GetDirector()->InCutscene()) || SceneView(World);
	// (in play only FURY's roar and a boss fight's bark: rare and short; the frequent ones (heavies, finishers, winces) cost
	// the CPU morph path every few seconds of a fight)
	const bool bLoudEvent = (State.Event == Face::EEvent::Fury || State.Event == Face::EEvent::BossBark) && Face::EventStrength(State, Now) > 0.f;
	if (MorphABState() == 0)
	{
		if (bApplied) Mesh->ClearMorphTargets();
		bApplied = false;
	}
	// a voiced line now drives the face on every tier while it is seen within 18 m (one short line at a time: the CPU
	// morph cost is bounded by the line)
	else if (bForced || Face::Drive(Mesh->WasRecentlyRendered(0.25f), static_cast<float>(FVector::Dist(Lens, Head)), bLow, bCut, bLoudEvent)
		|| (State.TalkStart >= 0.0 && State.TalkTrack && Mesh->WasRecentlyRendered(0.25f) && FVector::Dist(Lens, Head) <= 1800.f))
	{
		for (int32 I = 0; I < Face::NumMorphs; ++I) Mesh->SetMorphTarget(MorphNames[I], Shown.W[I], true);
		bApplied = true;
		++(bCut ? MorphCutFrames : MorphPlayFrames);
	}
	else if (bApplied)
	{
		Mesh->ClearMorphTargets();
		bApplied = false;
	}
	// the lip-sync gate reads the jaw this face shows (its morph as set, 0 when none is)
	// (not while a wince or a scowl holds the jaw open: a face, not speech; counted apart, LGCore::Face::ExpressionHoldsJaw)
	if (State.TalkStart >= 0.0)
	{
		const FString Who = bFather ? OwnSpeaker : FString(TEXT("Arin"));
		if (bApplied && !bForced && Face::ExpressionHoldsJaw(State, Now)) JawFaceNotes().Add(Who);
		else NoteJaw(Who, bApplied ? Shown.W[static_cast<int32>(Face::EMorph::JawOpen)] : 0.f);
	}
	if (!bFather)
	{
		TickBeard(Mesh, DeltaTime);
		TickOtherSpeaker(Now);
		TickMoods(DeltaTime);
		TickLipGate(Now);
	}
}

namespace
{
	TMap<FString, float>& JawNotes() { static TMap<FString, float> M; return M; }
}

float ULGFaceComponent::SpeechJaw(const UWorld* World, const FString& Speaker)
{
	const ALGGameMode* Mode = World ? World->GetAuthGameMode<ALGGameMode>() : nullptr;
	const ALGChapterDirector* Dir = Mode ? Mode->GetDirector() : nullptr;
	const FLGLine* L = Dir ? Dir->CurrentLine() : nullptr;
	if (!L || L->Speaker != Speaker || !Dir->LineVoiced()) return 0.f;
	const Face::LipTrack* T = LipFor(L->Voice);
	return T ? Face::AudioJaw(*T, World->GetTimeSeconds() - Dir->LineStartedAt()) : 0.f;
}

void ULGFaceComponent::NoteJaw(const FString& Speaker, float Applied)
{
	float& V = JawNotes().FindOrAdd(Speaker, -2.f);
	V = FMath::Max(V, Applied);
}

void ULGFaceComponent::TickOtherSpeaker(double Now)
{
	const UWorld* W = GetWorld();
	const ALGGameMode* Mode = W ? W->GetAuthGameMode<ALGGameMode>() : nullptr;
	const ALGChapterDirector* Dir = Mode ? Mode->GetDirector() : nullptr;
	const FLGLine* L = Dir ? Dir->CurrentLine() : nullptr;
	USkeletalMeshComponent* Jaw = nullptr;
	// (Arin's own face and the father's run themselves; the fighting Mardun's face block sets his jaw, LGFoes.cpp; the
	// Mardun a scene spawns, rising from the water, is a plain body and talks here)
	if (L && Dir->LineVoiced() && !L->Speaker.IsEmpty() && L->Speaker != TEXT("Arin"))
		if (AActor* Body = LGUE3::SpeakerBody(W, L->Speaker); Body && !Body->FindComponentByClass<ULGFaceComponent>() && !(Cast<ALGEnemy>(Body) && Cast<ALGEnemy>(Body)->GetKind() == ELGFoeKind::Mardun))
		{
			static const FName JawName(TEXT("JawOpen"));
			TInlineComponentArray<USkeletalMeshComponent*> Meshes(Body);
			// (a person's own head first: the body under it keeps a jaw morph on a head that is not drawn)
			for (USkeletalMeshComponent* M : Meshes)
				if (M && M->ComponentHasTag(TEXT("MetaFace")) && M->GetSkeletalMeshAsset() && M->GetSkeletalMeshAsset()->FindMorphTarget(JawName)) { Jaw = M; break; }
			if (!Jaw)
				for (USkeletalMeshComponent* M : Meshes)
					if (M && M->GetSkeletalMeshAsset() && M->GetSkeletalMeshAsset()->FindMorphTarget(JawName)) { Jaw = M; break; }
			if (!Jaw) NoteJaw(L->Speaker, -1.f);
		}
	if (OtherJawMesh.IsValid() && OtherJawMesh.Get() != Jaw) OtherJawMesh->SetMorphTarget(TEXT("JawOpen"), 0.f);
	OtherJawMesh = Jaw;
	if (!Jaw) return;
	const float J = Jaw->WasRecentlyRendered(0.25f) ? SpeechJaw(W, L->Speaker) : 0.f;
	Jaw->SetMorphTarget(TEXT("JawOpen"), J);
	NoteJaw(L->Speaker, J);
}

void ULGFaceComponent::LoadMoods()
{
	bMoodsRead = true;
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / TEXT("Data/Faces.json"))) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) return;
	const TSharedPtr<FJsonObject>* Poses = nullptr;
	const TSharedPtr<FJsonObject>* People = nullptr;
	if (Root->TryGetObjectField(TEXT("moods"), Poses))
		for (const TPair<FString, TSharedPtr<FJsonValue>> It : (*Poses)->Values)
		{
			const TSharedPtr<FJsonObject>* Keys = nullptr;
			if (!It.Value.IsValid() || !It.Value->TryGetObject(Keys)) continue;
			TMap<FName, float>& Pose = MoodPoses.Add(It.Key);
			for (const TPair<FString, TSharedPtr<FJsonValue>> K : (*Keys)->Values) Pose.Add(FName(*K.Key), FMath::Clamp(static_cast<float>(K.Value->AsNumber()), 0.f, 1.f));
		}
	if (Root->TryGetObjectField(TEXT("people"), People))
		for (const TPair<FString, TSharedPtr<FJsonValue>> It : (*People)->Values)
		{
			const TSharedPtr<FJsonObject>* Who = nullptr;
			if (!It.Value.IsValid() || !It.Value->TryGetObject(Who)) continue;
			TArray<TPair<FString, FString>>& List = MoodCues.Add(It.Key);
			for (const TPair<FString, TSharedPtr<FJsonValue>> K : (*Who)->Values) List.Emplace(K.Key, K.Value->AsString());
		}
}

void ULGFaceComponent::TickMoods(float Dt)
{
	const UWorld* W = GetWorld();
	const ALGGameMode* Mode = W ? W->GetAuthGameMode<ALGGameMode>() : nullptr;
	const ALGChapterDirector* Dir = Mode ? Mode->GetDirector() : nullptr;
	if (!Dir || !Dir->InCutscene())
	{
		// (the scene is over: every face it moved lets go)
		for (FMoodOn& M : MoodsOn)
			if (M.Mesh.IsValid()) for (const TPair<FName, float>& K : M.Shown) M.Mesh->SetMorphTarget(K.Key, 0.f);
		MoodsOn.Reset();
		MoodLine.Reset();
		return;
	}
	if (!bMoodsRead) LoadMoods();
	if (MoodCues.Num() == 0) return;
	if (const FLGLine* L = Dir->CurrentLine(); L && !L->Voice.IsEmpty() && L->Voice != MoodLine)
	{
		MoodLine = L->Voice;
		if (const TArray<TPair<FString, FString>>* Asked = MoodCues.Find(MoodLine))
			for (const TPair<FString, FString>& Cue : *Asked)
			{
				FMoodOn* On = MoodsOn.FindByPredicate([&Cue](const FMoodOn& M) { return M.Who == Cue.Key; });
				if (!On) { On = &MoodsOn.AddDefaulted_GetRef(); On->Who = Cue.Key; }
				const TMap<FName, float>* Pose = MoodPoses.Find(Cue.Value);
				On->Want = Pose ? *Pose : TMap<FName, float>();
				for (const TPair<FName, float>& K : On->Want) On->Shown.FindOrAdd(K.Key);
			}
	}
	for (FMoodOn& M : MoodsOn)
	{
		// (whoever stands under that name now: a scene puts its people up anew at a cut)
		USkeletalMeshComponent* Head = nullptr;
		if (AActor* Body = Dir->FindCutPerson(M.Who))
		{
			TInlineComponentArray<USkeletalMeshComponent*> Meshes(Body);
			for (USkeletalMeshComponent* C : Meshes) if (C && C->ComponentHasTag(TEXT("MetaFace"))) { Head = C; break; }
		}
		if (!Head) continue;
		M.Mesh = Head;
		for (TPair<FName, float>& K : M.Shown)
		{
			const float* Want = M.Want.Find(K.Key);
			K.Value = LGCore::Face::MoodStep(K.Value, Want ? *Want : 0.f, Dt);
			Head->SetMorphTarget(K.Key, K.Value);
		}
	}
}

// Who speaks from behind a cloth: no jaw to move, and none to see. The gate lists his lines as covered, not as failed
static bool MouthCovered(const FString& Speaker) { return Speaker == TEXT("Raincaller Drummer"); }

void ULGFaceComponent::TickLipGate(double Now)
{
	const UWorld* W = GetWorld();
	const ALGGameMode* Mode = W ? W->GetAuthGameMode<ALGGameMode>() : nullptr;
	const ALGChapterDirector* Dir = Mode ? Mode->GetDirector() : nullptr;
	const FLGLine* L = Dir ? Dir->CurrentLine() : nullptr;
	const int32 Serial = L ? Dir->LineSerial() : -1;
	if (Serial != GateSerial)
	{
		// the line before ends: one LipGate line (motion = the jaw's max - min; "after" from 0.3 s past the voice's end)
		if (GateSerial >= 0 && !GateSpeaker.IsEmpty() && bGateVoiced)
		{
			if (GateFaceFrames) UE_LOG(LogLastGod, Log, TEXT("LipGate: %s %s: %d frames left out, a wince or scowl held the jaw"), *GateSpeaker, *GateVoice, GateFaceFrames);
			const FString Out = FString::Printf(TEXT("LipGate,%s,%s,%d,%.2f,%.3f,%d,%.3f,%d,%d,%d"), *GateSpeaker, *GateVoice, bGateTrack ? 1 : 0, GateEnd,
				GateDurFrames ? GateDurMax - GateDurMin : 0.f, GateDurFrames, GateAftFrames ? GateAftMax - GateAftMin : 0.f, GateAftFrames, GateNoRig, MouthCovered(GateSpeaker) ? 1 : 0);
			UE_LOG(LogLastGod, Log, TEXT("%s"), *Out);
			ULGPerfSubsystem::Note(this, TEXT("LipGate.csv"), Out);
		}
		GateSerial = Serial;
		GateSpeaker = L ? L->Speaker : FString();
		GateVoice = L ? L->Voice : FString();
		bGateVoiced = L && Dir->LineVoiced();
		const Face::LipTrack* T = L ? LipFor(L->Voice) : nullptr;
		bGateTrack = T != nullptr;
		GateEnd = T ? T->End : 0.f;
		GateStart = L ? Dir->LineStartedAt() : Now;
		GateDurMin = GateAftMin = 1.f;
		GateDurMax = GateAftMax = -1.f;
		GateDurFrames = GateAftFrames = GateNoRig = GateFaceFrames = 0;
	}
	const float* V = GateSpeaker.IsEmpty() ? nullptr : JawNotes().Find(GateSpeaker);
	if (!GateSpeaker.IsEmpty() && JawFaceNotes().Contains(GateSpeaker)) ++GateFaceFrames;
	else if (V && *V > -1.5f)
	{
		if (*V < 0.f) ++GateNoRig;
		else
		{
			const double Age = Now - GateStart;
			if (Age < GateEnd) { GateDurMin = FMath::Min(GateDurMin, *V); GateDurMax = FMath::Max(GateDurMax, *V); ++GateDurFrames; }
			else if (Age > GateEnd + 0.3) { GateAftMin = FMath::Min(GateAftMin, *V); GateAftMax = FMath::Max(GateAftMax, *V); ++GateAftFrames; }
		}
	}
	JawNotes().Reset();
	JawFaceNotes().Reset();
}

// lg.BeardHang 0 turns the long beard's hang off; lg.BeardFwd and lg.BeardSwing are its weights at 30 degrees of nod and
// 60 of turn (calibrated on the pose set)
static TAutoConsoleVariable<int32> CVarBeardHang(TEXT("lg.BeardHang"), 1, TEXT("The long beard hangs: its corrective morphs follow the head's turn from the chest (0 = off)"));
static TAutoConsoleVariable<float> CVarBeardFwd(TEXT("lg.BeardFwd"), 1.f, TEXT("Beard_Fwd at 30 degrees of nod from the chest"));
static TAutoConsoleVariable<float> CVarBeardSwing(TEXT("lg.BeardSwing"), 1.f, TEXT("Beard_SwingL / Beard_SwingR at 60 degrees of turn from the chest"));
static TAutoConsoleVariable<float> CVarBeardDead(TEXT("lg.BeardDead"), 10.f, TEXT("Degrees of nod or turn from the chest under which the beard's hang sets nothing"));
static TAutoConsoleVariable<float> CVarBeardMax(TEXT("lg.BeardMax"), 1.f, TEXT("The highest weight the beard's hang gives a morph (1 = 40 mm at the tip)"));

void ULGFaceComponent::TickBeard(USkeletalMeshComponent* Mesh, float DeltaTime)
{
	static const FName FwdName(TEXT("Beard_Fwd")), LeftName(TEXT("Beard_SwingL")), RightName(TEXT("Beard_SwingR")), ChestBone(TEXT("spine_05"));
	const USkeletalMesh* Asset = Mesh->GetSkeletalMeshAsset();
	if (Asset != BeardAsset.Get())
	{
		BeardAsset = Asset;
		bBeardMorphs = Asset && Asset->FindMorphTarget(FwdName) && Asset->FindMorphTarget(LeftName) && Asset->FindMorphTarget(RightName);
		Beard = Face::BeardHang();
		bBeardApplied = false;
	}
	if (!bBeardMorphs) return;
	// the head's turn from the chest: each bone's turn from its reference pose in component space, the chest's taken off
	// the head's. The mesh faces +Y; his left is +X
	Face::BeardHang Target;
	BeardDown = BeardRight = 0.f;
	const ACharacter* C = Cast<ACharacter>(GetOwner());
	const USkeletalMeshComponent* Body = C ? C->GetMesh() : nullptr;
	const USkeletalMesh* BodyAsset = Body ? Body->GetSkeletalMeshAsset() : nullptr;
	// (v7t: a head whose beard hangs from its bone chain needs no corrective morphs; they stay for lg.BeardBones 0)
	const ULGHeadAnimInstance* Chain = Cast<ULGHeadAnimInstance>(Mesh->GetAnimInstance());
	if (BodyAsset && CVarBeardHang.GetValueOnGameThread() != 0 && MorphABState() != 0 && !(Chain && Chain->IsBeardHung()))
	{
		const int32 Hi = Body->GetBoneIndex(HeadBone), Ci = Body->GetBoneIndex(ChestBone);
		if (Hi != INDEX_NONE && Ci != INDEX_NONE)
		{
			const FReferenceSkeleton& Ref = BodyAsset->GetRefSkeleton();
			const FQuat HeadTurn = Body->GetSocketTransform(HeadBone, RTS_Component).GetRotation() * FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, Hi).GetRotation().Inverse();
			const FQuat ChestTurn = Body->GetSocketTransform(ChestBone, RTS_Component).GetRotation() * FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, Ci).GetRotation().Inverse();
			const FVector Fwd = (ChestTurn.Inverse() * HeadTurn).RotateVector(FVector::RightVector);
			BeardDown = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(-Fwd.Z, -1.0, 1.0)));
			BeardRight = FMath::RadiansToDegrees(FMath::Atan2(-Fwd.X, Fwd.Y));
			Target = Face::BeardTarget(BeardDown, BeardRight, CVarBeardFwd.GetValueOnGameThread(), CVarBeardSwing.GetValueOnGameThread(), CVarBeardDead.GetValueOnGameThread(), CVarBeardMax.GetValueOnGameThread());
		}
	}
	Beard = Face::BeardEase(Beard, Target, DeltaTime);
	const bool bAny = Beard.Fwd > 0.01f || Beard.SwingL > 0.01f || Beard.SwingR > 0.01f;
	if (bAny || bBeardApplied)
	{
		Mesh->SetMorphTarget(FwdName, bAny ? Beard.Fwd : 0.f, true);
		Mesh->SetMorphTarget(LeftName, bAny ? Beard.SwingL : 0.f, true);
		Mesh->SetMorphTarget(RightName, bAny ? Beard.SwingR : 0.f, true);
		bBeardApplied = bAny;
	}
}
