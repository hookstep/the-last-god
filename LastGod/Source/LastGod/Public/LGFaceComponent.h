// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Arin's living face. Sets SKM_Arin's face morph targets (LGFaceMorphs) each tick from the engine-free rule in
// LGCore/LGFace.h: idle blinks, Anger on heavy blows and finishers (the combo's OnMoveStarted), Pain on a blow taken
// (the health's OnDamaged), Roar on FURY (the combo's Fury turning on) and on a line in a boss fight, the jaw on Arin's
// own lines, and each cutscene's moods from Content/Data/Faces.json (Grief over the dying father). Only while the face
// is on screen and near the lens (6.5 m on a low phone, 12 m otherwise; a cutscene always); off that, the morphs are
// cleared once and nothing more is done. A phone renders them through the CPU morph path (r.MorphTarget.Mode needs SM5
// for the GPU path), which only touches the few hundred face vertices of the targets that are on.
// QA: "lg.Face <Neutral|Fierce|Anger|Roar|Pain|Grief|Blink|Off> [weight]" forces an expression.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LGCore/LGFace.h"
#include "LGFaceComponent.generated.h"

class ACharacter;
class USkeletalMeshComponent;

UCLASS(ClassGroup = (LastGod))
class LASTGOD_API ULGFaceComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	ULGFaceComponent();

	// finds or adds the face on a character whose mesh has the face targets (Arin); null otherwise
	static ULGFaceComponent* Attach(ACharacter* Owner);
	// the father, a placed body on SKM_Arin: no resting scowl, his own moods through LS_C1_Awakening
	// (Content/Data/Faces.json "father": pain, grief, his last words moving his jaw, the eyes closing as the cold leaves
	// his hands); null when the mesh has no face targets
	static ULGFaceComponent* AttachFather(AActor* Owner, USkeletalMeshComponent* Mesh);
	// an event on this actor's face, if it has one (FURY from ALGCharacter::FuryRoar, and anything scripted)
	static void Event(AActor* Who, LGCore::Face::EEvent E);
	// Wave 2 QA (-devMorphAB=<seconds>): the morph cost measured on the phone itself. Every face (Arin, the father, Mardun)
	// drops its morph targets in alternate windows, so the engine skips its CPU morph update there; Perf.csv's morph_ab
	// column says which window each second was in. -1 = not measuring, 0 = morphs off, 1 = morphs on
	static int32 MorphABState();
	// Wave 2: frames any face had morphs set, in play and in a scene (the bot report's morph_play_frames / morph_cut_frames)
	static int32 MorphPlayFrames, MorphCutFrames;
	// a scene owns the view (a sequence or the director's cutscene): the camera's view target is not the player's pawn
	static bool SceneView(const UWorld* World);
	// a voice line's lip track (Content/Data/LipSync.csv), null when it has none
	static const LGCore::Face::LipTrack* LipFor(const FString& Voice);
	// the jaw (0..TalkMax) of Speaker while the director's
	// current line is his and its voice plays, from the voice's loudness; 0 otherwise
	static float SpeechJaw(const UWorld* World, const FString& Speaker);
	// whoever sets a speaking face's JawOpen this frame reports the value it set (-1: the speaker has no mouth rig), for
	// the lip-sync gate (LipGate lines)
	static void NoteJaw(const FString& Speaker, float Applied);

	void Trigger(LGCore::Face::EEvent E);
	void Hold(LGCore::Face::EExpr E, float Weight);
	// QA: a fixed expression (Off clears it); Blink holds the lids shut
	void Force(const FString& Expr, float Weight);
	bool IsDriving() const { return bApplied; }
	// the long beard's hang: the weights on its three corrective morphs now, and the head's nod and turn from the chest
	// they come from (degrees; QA reads them)
	const LGCore::Face::BeardHang& GetBeard() const { return Beard; }
	float GetBeardDown() const { return BeardDown; }
	float GetBeardRight() const { return BeardRight; }
	bool HasBeardMorphs() const { return bBeardMorphs; }
	const LGCore::Face::Weights& GetShown() const { return Shown; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;

private:
	UFUNCTION() void OnMove(FName MoveId);
	UFUNCTION() void OnDamaged(float Amount, float Remaining);
	void TickScene(double Now);
	void LoadCues();
	USkeletalMeshComponent* FaceMesh() const;

	LGCore::Face::State State;
	LGCore::Face::Weights Shown;
	FName MorphNames[LGCore::Face::NumMorphs];
	bool bApplied = false, bWasFury = false, bBound = false;
	// the long beard's hang (LGCore/LGFace BeardTarget): only on a head whose mesh has the three morphs
	void TickBeard(USkeletalMeshComponent* Mesh, float DeltaTime);
	LGCore::Face::BeardHang Beard;
	TWeakObjectPtr<const class USkeletalMesh> BeardAsset;
	bool bBeardMorphs = false, bBeardApplied = false;
	float BeardDown = 0.f, BeardRight = 0.f;
	// cutscene moods: scene -> cues (seconds, expression, weight)
	struct FCue { float At = 0.f; LGCore::Face::EExpr Expr = LGCore::Face::EExpr::Neutral; float Weight = 0.f; };
	TMap<FString, TArray<FCue>> Cues;
	// the father's role (his mesh, his cues, his speaker name, when his eyes close)
	bool bFather = false;
	TWeakObjectPtr<USkeletalMeshComponent> OwnMesh;
	FString OwnScene, OwnSpeaker;
	TArray<FCue> OwnCues;
	float CloseAt = -1.f;
	FString CutName;
	double CutStart = 0.0;
	int32 CueIndex = 0;
	FString LastLine;
	// the jaw of a speaker with no face component of his own (people, bosses but Mardun, the captain), and the
	// lip-sync gate's measure of the line on now (Arin's component runs both)
	void TickOtherSpeaker(double Now);
	void TickLipGate(double Now);
	TWeakObjectPtr<USkeletalMeshComponent> OtherJawMesh;
	// part 13, the first look: "the Girl's brows are always angry: she hopes, wonders, doubts, grieves". The moods of a scene's other
	// people, by the line that is on: Faces.json, "moods" (a mood's shape keys by their own names) and "people" (voice id: who gets
	// which mood; it holds until that person's next one or the scene's end). Arin's component runs it, as it runs their jaws
	void LoadMoods();
	void TickMoods(float Dt);
	struct FMoodOn { FString Who; TMap<FName, float> Want, Shown; TWeakObjectPtr<USkeletalMeshComponent> Mesh; };
	TArray<FMoodOn> MoodsOn;
	TMap<FString, TMap<FName, float>> MoodPoses;
	TMap<FString, TArray<TPair<FString, FString>>> MoodCues;
	FString MoodLine;
	bool bMoodsRead = false;
	int32 GateSerial = -1;
	FString GateSpeaker, GateVoice;
	double GateStart = 0.0;
	float GateEnd = 0.f, GateDurMin = 1.f, GateDurMax = -1.f, GateAftMin = 1.f, GateAftMax = -1.f;
	int32 GateDurFrames = 0, GateAftFrames = 0, GateNoRig = 0, GateFaceFrames = 0;
	bool bGateTrack = false, bGateVoiced = false;
	// QA force
	bool bForced = false;
	LGCore::Face::Weights Forced;
};
