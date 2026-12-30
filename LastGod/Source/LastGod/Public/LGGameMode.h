// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Chapter I flow: arrival -> the raiders' attack -> back to the father -> the awakening (the Cinder
// Tethers are forged) -> the hunter's trial -> burn the thorn seal at the gate -> the ascent -> Veyr, the Hollow Warden
// -> the shrine's ember. Checkpoints at arrival, trial and boss; 1.0.45 adds the raid won (father), the
// gate (lg.GateHintEarly) and the shrine after Veyr (altar). A defeat restarts from the last one.
// The greybox map only dresses the village, so `-devStart=attack` (or the console `lg.Start attack`) jumps straight to
// the fight; `-devShots=<dir>` photographs the look loop's shot types and quits; `-devBot=<json>` runs the move bot.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "LGTypes.h"
#include "LGMoveBot.h"
#include "LGChapterBot.h"
#include "LGQABot.h"
#include "LGSaveCheck.h"
#include "LGCore/LGFoeBrain.h"
#include "LGCore/LGHelp.h"
#include "LGCore/LGRaidGrace.h"
#include "LGGameMode.generated.h"

class ALGCharacter;
class ALGEnemy;
class UAudioComponent;
class ULGMusicSubsystem;
class ULGDarshan;

// the performance benchmark (LGBenchmark.h) runs the game unattended, as the bots do
namespace LGBench { LASTGOD_API bool Active(); LASTGOD_API bool HoldsDirector(); }
namespace LGChaos { LASTGOD_API bool Active(); LASTGOD_API bool Driving(); }
namespace LGMandirWalk { LASTGOD_API bool Active(); }
namespace LGCore { namespace Mandir { struct FSaved; } }
class ULGMandir;

UCLASS()
class LASTGOD_API ALGGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ALGGameMode();

	UFUNCTION(BlueprintPure, Category = "Chapter") ELGStage GetStage() const { return Stage; }
	UFUNCTION(BlueprintPure, Category = "Chapter") FText GetObjective() const;
	// (an off-screen objective marker): where the objective is (the well, the shrine, the gate, a
	// chapter beat's place or piece); false in a fight, a scene, or when it has no place
	bool GetObjectiveTarget(FVector& Out) const;
	// the father of the first raid stands on the way from From to To (he has no collision: a sweep passes him)
	bool FatherInWay(const FVector& From, const FVector& To) const;
	// how near the goal the objective marker hides (cm): a goal to use keeps it until Arin is within reach
	float GetObjectiveHideCm() const;
	// the village well (where the father stands, and lies after the raid), on the ground at Arin's height
	FVector GetWellWorld() const;
	// a living foe (not a practice dummy) within that distance of Arin
	bool AnyFoeAlive(float WithinCm) const;
	// one of the four great fights is on whose foe is no living ALGEnemy for it (the dragon and its knight, the war-beast, the
	// Wreckmaw, a later boss): AnyFoeAlive does not see them, and a card, an offer or the store's sheet could open in the middle of one
	static bool GreatFightOn(const UWorld* World);
	UFUNCTION(BlueprintPure, Category = "Chapter") FText GetPrompt() const;
	UFUNCTION(BlueprintCallable, Category = "Chapter") void BeginStage(ELGStage NewStage);
	// Chapter One opened at a saved checkpoint (Continue, Chapter Select, the YOU FELL page, lg.Start, -devStart=): its
	// stage by LGCore::Flow::StageOfCheckpoint; the gate and the shrine after Veyr also place Arin (PlaceAtCheckpoint)
	void OpenCheckpoint(const FString& Name);

	// E near the well / the shrine; returns true if it did something.
	bool Interact(ALGCharacter* Arin);
	// F: the Ember Surge reached the thorn seal.
	void SurgeAt(const FVector& From, float Yaw);
	void OnFoeKilled(ALGEnemy* Foe);
	void OnArinDefeated();
	bool IsGateOpen() const { return bGateOpen; }
	// (lg.Darshan, LGDarshanRuntime.h): the darshan at the old shrine holds Arin; the skip buttons go to it while it does
	bool DarshanHolds() const;
	void DarshanHold(bool bDown);
	// this save has seen it (once per save; a new play of Chapter One clears it: ULGSaveSubsystem::Checkpoint)
	bool IsDarshanSeen() const;
	void MarkDarshanSeen();
	// crash guard (LGCore::Darshan::HeldAfterCrash): the film about to start, marked in the save first; and whether a
	// film begun in an earlier launch never finished (then it is not started again)
	void MarkDarshanAttempted();
	bool IsDarshanHeldAfterCrash() const;

	ALGEnemy* SpawnFoe(ELGFoeKind Kind, double JsX, double JsZ, float Health, const FString& LookKey = FString());
	// (LGCore/LGVeyr.h): Veyr's phase now (the objective line) and the furthest reached in this fight (a defeat
	// restarts there); a fresh Boss stage (not a retry) starts at 1
	void NoteVeyrPhase(int32 InPhase);
	int32 GetVeyrPhaseReached() const { return VeyrPhaseReached; }

	// Part 1
	class ALGChapterDirector* GetDirector() const { return Director; }
	// the end of a Book Two chapter: the closing card, then the title menu
	void EndBookTwoChapter();
	bool IsDirected() const { return Director != nullptr && Stage == ELGStage::Directed; }
	int32 GetChapter() const { return Chapter; }
	// a new player's first start waits behind the loading card for the raid's scene (LGWaitStory.h)
	bool IsColdOpenPending() const { return bColdOpenPending; }
	bool IsFirstPlay() const { return bFirstPlay; }
	// (LGHelpRuntime.h): where a defeat is counted ("1:Boss", "2:ambush"; empty before a part's first beat), and what
	// the fight there asks of the quiet help
	FString HelpPlace() const;
	LGCore::Help::EKind HelpKind() const;
	// the title screen: the main menu over Chapter I's village, seen from its own camera
	bool IsMenuBackdrop() const { return bMenuBackdrop; }
	// Arin at JS (X, Z) facing UE yaw YawDeg (the chapters' data); OwnY: the mark's own height in metres, when its data says
	// one (a checkpoint's fourth number, LGCore::Fall::MarkFromUpM)
	void PlaceArinJs(double X, double Z, double YawDeg, bool bNearArin = false, double OwnY = TNumericLimits<double>::Lowest());
	// the end of Chapter III: the closing card, then the main menu
	void EndPart1();
	// QA: a part ends (travel or the end of Part 1): the chapter bot writes its report
	void OnPartEnd() { if (ChapterBot) ChapterBot->OnPartEnd(); }
	// (LGCore::Flow, "Next part"): the card at the end of a Book One part, when a player can play the next one;
	// true when it opened (the caller then leaves the map to the card's Continue). Switch: lg.NextPartCard
	bool OpenNextPartCard(int32 EndedPart, int32 NextPart, const FString& PartCheckpoint);
	// Esc: the pause menu (true if it took the press)
	bool OnPausePressed();
	// back from a call or another app in the middle of play: the pause page stands there, and after its Resume no foe
	// begins or lands a blow for a moment (LGCore::Controls::ReturnPauses, ReturnGrace)
	void PauseOnReturn();
	// a return stands behind black until the textures it asked for are in, and nothing waits for them (LGCore::Controls::ReturnShows)
	void HoldOnReturn();
	bool IsReturnHeld() const { return ReturnAt >= 0.0; }
	void OnPageClosed();
	void SkipCinematic();
	void BurnGateSeal();
	// (c11-21): the briar wall across the mountain gate again; null when one stands there unburned
	class ALGThornSeal* RaiseGateSeal(bool bSunk);
	// the shrine ember's white disc on the unbloomed tiers (LGGameMode.cpp)
	void TameShrineEmber();
	// the father's forearm sections drawn with the plain-skin material for their own UV layout
	void DressFatherArms();
	bool bFatherArmsDressed = false;
	bool IsAutomated() const { return MoveBot.IsValid() || bChapterBot || QABot.IsValid() || LGBench::Active() || LGChaos::Driving() || LGMandirWalk::Active(); }
	// the mandir and the sthan as played places (LGMandirRuntime.h, lg.Mandir): made on first use in Chapter One when the map
	// holds their pieces. FindMandir: the one made, if any
	ULGMandir* GetMandir();
	const ULGMandir* FindMandir() const { return Mandir; }
	// E or USE down or up on a bow's spot: true when the bow took it (ALGCharacter::OnAction)
	bool BowHoldTakes(bool bPressed);
	// a bow takes a hold where Arin stands now: the phone's USE stays down with the thumb (LGTouch.cpp)
	bool BowHoldOffered() const;
	// a mandir tap is offered where Arin stands (the phone's USE lights)
	bool MandirOffers() const;
	// his first death in the chapter after the mandir: the second life, true when he stands back up (ALGCharacter::Defeated)
	bool TakeSecondLife();
	bool IsDefeatShowing() const { return DefeatTimer >= 0.f; }
	// the part is won: its last scene and closing card, until the next page or map
	bool IsPartEnding() const { return Stage == ELGStage::Complete || CompleteTimer > 0.f || EndTimer >= 0.f; }
	// the part's foe bodies dressed behind the loading screen; ALGHUD::TickLoadingGate calls it once the map's own
	// pipelines are compiled
	void WarmArinEffectsUnderGate();
	int32 WarmFoeBodiesUnderGate(int32 Step = -1);
	// (lg.WarmFury, lg.GateDrawSeconds: the weakest phones' profile): what the first FURY and the first slam throw.
	// Their pipelines are asked for in the gate's first frames (AskForFuryUnderGate: true when it has just asked), or with the
	// bodies' where there is no gate; while the gate waits, DrawFuryUnderGate runs the effects once in front of the lens behind
	// its black card, the world still paused, and EndFuryUnderGate takes them away again
	bool AskForFuryUnderGate();
	bool GateDrawsFury() const;
	void DrawFuryUnderGate();
	void EndFuryUnderGate();
	double LastFoeWarmAt = -1.0e9; // FPlatformTime seconds of the last WarmFoeBodiesUnderGate
	int32 WarmStep = -1;           // the walk's re-warm: the step due (0 Arin's effects, n the n-th look), -1 none
	double WarmStepAt = 0.0;
	// (LGCore/LGDeath.h): the "YOU FELL" page's choices. Retry: on his feet at the last checkpoint (the 1.0.34
	// respawn) out of a short fade; At: this chapter opened again at a checkpoint the player reached (the current one is a
	// Retry); Title: the title screen. FallenCheckpoints: the reached checkpoints of this part as (id, label), in order,
	// and the current one's id
	void FallenRetry();
	void FallenAt(const FString& Id);
	void FallenTitle();
	void FallenCheckpoints(TArray<TPair<FString, FString>>& Out, FString& Current) const;
	bool IsFallenMoment() const { return DefeatTimer >= 0.f && bDeathScreen; }
	bool bChapterBot = false;
	// RC: Chapter I is only the backdrop behind the main menu: its arrival must not overwrite the Continue save
	bool bMenuBackdrop = false;
	// QA (-devPeek=<dir>): Arin at each of the chapter's spots in turn, a screenshot from his camera at each, then quit
	FString PeekDir;
	int32 PeekIndex = -1;
	float PeekTimer = 0.f;
	// -devProfileGPU=<s>: seconds left until the one GPU profile (-1 before the command line is read, 0 off or done)
	float ProfileGPUAt = -1.f;

	UPROPERTY(EditAnywhere, Category = "Chapter") TSubclassOf<ALGEnemy> EnemyClass;

protected:
	virtual void StartPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	friend class FLGMoveBot;
	friend class FLGQABot;
	friend class ALGPlayBounds;
	friend class FLGChapterBot;
	friend class FLGSaveCheck;
	friend class ULGPerfSubsystem; // (the perf log counts the foes in view and drawn)
	friend class ULGBenchSubsystem; // (the performance benchmark stages its fights)
	friend struct FLGChaosAccess; // (QA: the chaos run places Arin, spawns and clears foes; LGChaos.cpp)
	friend class ULGDarshan; // (the darshan places Arin at the ember and kneels him as the awakening does)
	friend class ULGMandir; // (the mandir kneels him, writes the shrine's checkpoint and reads the run's kind)
	friend class ALGDrumback; // (the Drumback's ride holds him on its back: Chapter XI part 11)
	TUniquePtr<FLGChapterBot> ChapterBot;
	// QA (-devSaveCheck=<dir of .sav files>): each save loaded as a launch would, its lines written, then quit
	TUniquePtr<FLGSaveCheck> SaveCheck;
	ALGCharacter* GetArin() const;
	// the ground under a spot nearest the height Who stands at (within 40 m), else the top surface
	float GroundNear(const FVector& At, const AActor* Who) const;
	void PlaceArin(double JsX, double JsZ, double JsYaw);
	// the father falls in the raid: from the awakening on he lies by the well where its shots look
	void LayFather();
	static float FatherPropT();
	// the awakening's staging: the father down, Arin knelt at his side (the roar waits for the ash-rising shot)
	void StageAwakening();
	bool bKneelWas = false;
	FString KneelMontageWas;
	bool bFatherLaid = false;
	// the father's face (ULGFaceComponent::AttachFather) and his fall at the start of the dying scene:
	// he crumples (UAL1 Death01), then raises himself onto his hands to speak (the get-up clip up to FatherPropT) instead
	// of the scene cutting from him standing to him lying (lg.R39FatherFall)
	void FaceFather();
	void TickFatherFall(float Dt);
	bool bFatherFaced = false, bFatherFalls = false;
	float FatherFallT = -1.f, FatherFallLen = 0.f;
	TWeakObjectPtr<class ASkeletalMeshActor> FatherBody;
	FDelegateHandle ResumeHandle;
	bool bReturnPause = false; // the page open now came up by PauseOnReturn
	double ReturnAt = -1.0; // since when a return is held behind black (FPlatformTime::Seconds); under 0, none is
	bool TickReturn(); // true while it is held
	void ClearFoes();

	// a defeat: a beat of slow motion, fade to black, back on his feet at the last cairn of this fight (or the
	// fight's own start), fade in; everything carried is kept
	void TickDefeat(float RealDt);
	// the player's death moment (slow motion, the lens back, the colour drained, then the page); bots keep the
	// automatic respawn above (LGCore::Death::UseScreen)
	void TickDeathMoment();
	void EndDeathMoment();
	bool bDeathScreen = false, bDeathScreenShown = false;
	void RespawnArin();

	UPROPERTY(Transient) TObjectPtr<class ALGChapterDirector> Director;
	// the briar wall across Chapter I's mountain gate
	UPROPERTY(Transient) TObjectPtr<class ALGThornSeal> GateSeal;
	// the title screen's shot of the village
	UPROPERTY(Transient) TObjectPtr<class ACameraActor> MenuCamera;
	FVector MenuCamBase = FVector::ZeroVector;
	float MenuShotTime = 0.f;
	void SpawnMenuCamera();
	int32 Chapter = 1;
	float CompleteTimer = -1.f, EndTimer = -1.f;
	void StartDirected(const FString& Checkpoint);
	void SaveChapterOne(ELGStage At);
	// BeginStage runs for a checkpoint being opened (OpenCheckpoint), not for play reaching the stage
	bool bLoadingCheckpoint = false;
	// a stage opened from its checkpoint that does not place Arin itself (the gate, the shrine after Veyr: LGCore::Flow::
	// PlacesOnLoad): Arin on the ground there facing on up the path, and at the shrine what Veyr's fall left (the gate open,
	// no foe, the Warden's hammer the save carries, the mountain's music)
	void PlaceAtCheckpoint(ELGStage At);
	// what the save carries put back into this map's progress, and Arin's health at its bound maximum
	void RestoreCarried();

	ELGStage Stage = ELGStage::Arrival;
	ELGStage Checkpoint = ELGStage::Arrival;
	// the darshan (made the first time Arin stands at the shrine after Veyr); TickDarshan asks it each frame there
	// and when E is pressed at the ember (bTouchedEmber); true when the beat began. bOutWaits: it did not begin only because
	// Arin is busy (LGCore::Darshan::WaitsForCalm)
	UPROPERTY(Transient) TObjectPtr<ULGDarshan> Darshan;
	bool TickDarshan(bool bTouchedEmber, bool* bOutWaits = nullptr);
	// the stage clock at an E at the ember that waits for the darshan (-1: none); a new stage clears it
	float DarshanEmberAt = -1.f;
	bool bDarshanSeenHere = false; // (a run with no save: seen in this session)
	bool bDarshanHeldNoted = false; // (crash guard: the held film noted once)
	// the mandir (LGMandirRuntime.h); the save's word on it (a fresh one for the scripted walk)
	UPROPERTY(Transient) TObjectPtr<ULGMandir> Mandir;
	bool bMandirTried = false;
	LGCore::Mandir::FSaved SavedMandir() const;
	bool MandirDoneBefore() const;
	// (LGCore/LGFoeBrain.h rule 11): deaths in a row on one beat
	// (the beat's place in the chapter, its stage in Chapter One: a defeat steps back to the checkpoint and the count stays)
	int32 HelpBeatIndex() const;
	void ApplyHelp();
	void TickHelp();
	void TickTrial(float Dt); // (the hunter's trial never stands still)
	LGCore::FoeBrain::HelpBook HelpDied;
	float StageTime = 0.f, DefeatTimer = -1.f, CinematicLeft = 0.f, TrialEmpty = 0.f;
	// a staged boss's retry from the stage reached (KeepBossStage before the checkpoint's beat comes again, ApplyBossStage after)
	void KeepBossStage();
	void ApplyBossStage(float Dt);
	FString RetryBossName;
	float RetryBossShare = 1.f, RetryBossLeft = 0.f;
	bool bFadedOut = false, bRespawned = false;
	// a fight restarted after a death skips its intro cutscene (the 33 s raid intro replayed every death)
	bool bRestartingFight = false;
	// (LGCore/LGFlow.h, lg.FirstFightFast): a new install's first play, decided when the arrival begins: Arin starts
	// closer to the well and the raid's scene opens at the chains. The first fight's time from launch is logged (and sent as
	// the "raid_fight" step) once the raid's scene hands over
	bool bFirstPlay = false;
	// (LGCore::Flow::FirstRaid): this raid is the player's first (the practice not finished when it began)
	bool bFirstRaid = false;
	// (LGCore::Flow::FatherSceneDue): seconds of play on the Father stage, the loading gate down and no scene running
	float FatherCalm = 0.f;
	bool bFirstFightPending = false;
	// the raider whose place in the fight is between Arin and his father: not in the scene in which the sword is brought,
	// there from the first moment of play (TickFirstFight)
	TWeakObjectPtr<ALGEnemy> RaiderAfterScene;
	double ArrivalAt = 0.0;
	void TickFirstFight();
	LGCore::RaidGrace RaidGrace; // 1.0.52
	void TickRaidGrace();
	// (LGCore::Flow::ColdOpen, lg.ColdOpen): a first play's arrival hands straight to the raid's scene once the
	// loading gate is down
	bool bColdOpenPending = false;
	void TickColdOpen();
	// (LGCore::Flow::FirstLookKey, FirstTouchKey): two moments of a first play for the events: 0 the first picture
	// after the loading card, 1 the controls, 2 his first own touch, 3 both sent
	int32 FirstMoment = 0, FirstFingers = 0;
	double FirstHandsAt = 0.0;
	void TickFirstMoments();
	bool ToldOnCard() const;
	// (LGCore::Flow, "Father taken", lg.FatherTaken): the embers rise from him in the awakening's narration, and
	// from the next shot on (and every later stage of Chapter One) his body is hidden
	bool bFatherTaken = false;
	TWeakObjectPtr<class UNiagaraComponent> FatherAsh;
	// (lg.FatherTakenAsh 1): the black ash that lifts him: cards of the game's own dark smoke on an actor of their own
	TWeakObjectPtr<AActor> AshCloud;
	void RaiseAsh();
	void TickAsh(float Since);
	void EndAsh();
	void TickFatherTaken(float Dt);
	class ASkeletalMeshActor* FindFatherBody() const;
	void TakeFather(bool bInScene);
	// (LGCore/LGForge.h, TakenAt): the ash lifts him alive and carries him off up the lane before his son's eyes: the clip of it
	// (null: not in this build, and he goes inside the cloud as before), and where he lay when it took him
	UPROPERTY(Transient) TObjectPtr<class UAnimSequenceBase> CarriedClip;
	FVector CarriedFrom = FVector::ZeroVector;
	double AshGroundZ = 0.0;
	bool bCarried = false, bSonReaches = false;
	void CarryFather(float Dt);
	void EndCarry();
	// (LGFatherRuntime.h, lg.FatherRaid): what he does in the raid instead of standing by the well with his arms
	// folded. FatherStillUp: the raid is won and he is not down yet: his scene, its key and its prompt wait for him
	void StageFatherRaid(ELGStage NewStage);
	void TickFatherRaid(float Dt);
	bool FatherStillUp() const;
	UPROPERTY(Transient) TObjectPtr<class ULGFatherBody> FatherRaid;
	bool bFatherSceneWas = false;
	bool bGateOpen = false;
	int32 VeyrPhase = 1, VeyrPhaseReached = 1;
	UPROPERTY(Transient) TArray<TObjectPtr<ALGEnemy>> Foes;
	// (ULGFoeMeshComponent): every foe body Bosses.json dresses, drawn 40 m under Arin's start for 3 s in the first
	// seconds of play (one each half second), so its pipelines compile in the background before the foe walks into view
	void WarmFoeBodies();
	UPROPERTY(Transient) TArray<TObjectPtr<AActor>> WarmFoes;
	// (lg.WarmKeep): the assets the warmed bodies and effects loaded (meshes, their materials up the parent chain, anim
	// classes, effect systems), held for the map's life.
	UPROPERTY(Transient) TArray<TObjectPtr<UObject>> WarmKeep;
	void KeepWarmAssets(const AActor* A);
	void KeepWarmAsset(UObject* O);
	void WarmFuryUnderGate(const FVector& Under, const FVector& Ground);
	void FuryEffects(TArray<class UNiagaraSystem*>& OutSystems, TArray<class UMaterialInterface*>& OutDecals);
	bool bFuryAsked = false;
	TArray<TWeakObjectPtr<UObject>> GateDrawn; // the components and actors DrawFuryUnderGate made

	// the move bot (-devBot=<report.json>), or its shot mode for the look loop (-devShots=<dir>)
	FString ShotsDir;
	TUniquePtr<FLGMoveBot> MoveBot;
	// QA (-devQA=<dir> -devQAMode=bounds|deaths|scenes)
	TUniquePtr<FLGQABot> QABot;
	// the map's play area (Content/Data/Bounds.json)
	UPROPERTY(Transient) TObjectPtr<class ALGPlayBounds> PlayBounds;
	// the score (null behind the title screen, whose world only plays the title theme), and the wind and fire loops
	// with their own volumes, lowered under the music
	ULGMusicSubsystem* Music() const;
	TArray<TPair<TWeakObjectPtr<UAudioComponent>, float>> AmbienceLoops;
	// the place's bed (and its on-ice bed), the spot sounds
	void StartAmbience();
public:
	void SetAir(const FString& Name);
	// part 13: how much of that bed is heard now, 0 to 1 (rain that begins with single drops). The next SetAir begins with all of it
	void AirShare(float Share);
	static FName AwakeningKneel(); // the clip Arin kneels in
private:
	FString AirName;
	bool bAmbience = false;
	// on a phone's renderer (or with -devPhoneTrim on a desktop) the floor decals and the far smoke plumes go
	// (they drew as dark square tiles and floating slabs there), and a shipping build shows no engine debug text
	void TrimForPhone();
	void TickAmbience(float Dt);
	TArray<FName> AmbSpots;
	int32 BedIndex = -1, IceIndex = -1;
	float AmbienceVol = 0.8f, IceMix = 0.f, IceCheck = 0.f, SpotLeft = 8.f;
};
