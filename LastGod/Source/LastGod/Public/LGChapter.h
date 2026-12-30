// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Chapters II and III run as data (Content/Data/Chapters/<part>.json) through ALGChapterDirector; Chapter I
// keeps its hand-written stages in ALGGameMode. A part is a list of beats. Each beat shows an objective, runs its
// "enter" actions, waits for its "until" trigger, then runs its "exit" actions and moves on. Positions are JS metres
// (x right, z toward the start camera; y up, traced to the ground when absent), as Gameplay.json and the level builders.
//
// actions   {"say": [[speaker, line, voice?], ...]}      in-play lines: subtitles (and voice when the wave exists)
//           {"sequence": "LS_x", "lines": [[t, speaker, line, voice?], ...], "seconds": s}   a Sequencer cutscene
//             "people": [{"name", "mesh", "anim", "at": [x, y, z], "to"?, "yaw"?, "scale"?, "ice"?}]   UE-3: the scene's
//             speakers in their bodies (the sequences' own spawnables never spawned in r4: Saska, Tallow, Fenk and
//             the rising Mardun were never on screen), moving from at to to over the first 60% of the scene
//             "moveAnim": the clip they play from "rise_after" on (they set off), "restAnim": and once they are there
//           {"spawn": [{"kind": "Drowned", "at": [x, z], "hp": 60, "rise": true}, ...]}
//           {"unlock": "tethers" | "undertow" | "hearthbrand"}   {"open": "<seal or gate id>"}   {"toast": "..."}
//           {"title": "...", "sub": "..."}   {"look": "Look_x.json"}   {"place": [x, z, yaw]} (Arin)
//           {"travel": {"chapter": 3, "checkpoint": "..."}}   {"end": true} (Part 1 complete)
//           {"music": "explore" | "mix" | "boss_intro" | "silence" | "ending", "mix": "village|grief|mountain|wood",
//            "at": s, "fade": s}   the score (ULGMusicSubsystem); a sequence's "music": [[t, event, a?, b?], ...]
//           fires events at cutscene times (the raid's bell, the awakening's forge); a part's "music": {"mix": ...}
//           is the explore mix it returns to
// until     {"reach": [x, z, r]}  {"kill": true}  {"interact": [x, z, r], "prompt": "..."}  {"lanterns": n}
//           {"seal": "<id>"}  {"block": "<id>"}  {"boss": true}  {"time": s}  {"talk": true} (the lines are done)
//           {"puzzle": "<id>"}  1.0.31: an ALGChapterPuzzle (LGPuzzleBook.h) solved
// checkpoint [x, z, yaw]: the beat is a save point; a defeat respawns there with the beat's waves again
// retry [x, z, yaw]: UE-3, the same at a boss arena's entrance (lg.UE3; r4 had none there); a scene already seen that a
//            respawn plays again is skipped
#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "GameFramework/Actor.h"
#include "LGTypes.h"
#include "LGTalkRuntime.h"
#include "LGCore/LGThornFight.h"
#include "LGCore/LGBeat.h"
#include "LGCore/LGHelp.h"
#include "LGCore/LGSwing.h"
#include "LGCore/LGFoeNet.h"
#include <vector>
#include "LGChapter.generated.h"

class ALGCharacter;
class ALGEnemy;
class ALevelSequenceActor;
class ULevelSequencePlayer;
class USoundBase;
class FLGSeaChapter;

// one line on screen (the HUD reads the director's current line)
struct FLGLine
{
	FString Speaker, Text, Voice;
	float Seconds = 3.f;
	float At = 0.f;   // cutscene time it starts (in-play lines: queued)
	// a scene line whose sequence shot shows what the line is about (Arin sending the beast off, the beast walking away):
	// the shot grammar keeps that keyed shot while it shows the speaker's face (data: a fifth element "keyed")
	bool bKeyed = false;
	// a scene line whose sequence shot is about something else than the speaker's face (the beast walking off past the old
	// woman as she says "(line)"): that shot is kept while the speaker is on screen (data: a fifth element "wide")
	bool bWide = false;
	// (LGCore/LGSceneLens.h, SK-15): the talk lamp on the speaker's face in a kept shot, lux (data: a sixth element, a
	// number after "keyed" or "wide"; 0, or none: no lamp, as before; the close-ups' own lamp gives 6)
	float KeyLux = 0.f;
	// the bark it was queued for, SayLinesOnce; a retry that drops it unsaid gives the bark back
	FString OnceKey;
};

UCLASS()
class LASTGOD_API ALGChapterDirector : public AActor
{
	GENERATED_BODY()

public:
	ALGChapterDirector();

	// loads Content/Data/Chapters/<Part>.json; Checkpoint picks the beat to start from ("" the first)
	bool Begin(int32 InChapter, const FString& InPart, const FString& Checkpoint);

	// what the HUD shows
	// (the Drumback's line, or the drake fight's, while it runs: what to do on its beat changes with it)
	FText GetObjective() const;
	// (lg.CleanCuts): this scene begins and ends on a clean cut; and, until its first line has the view (FramingLine), that
	// line, if it keeps the shot keyed for it: the scene opens on it
	bool CleanCuts() const;
	// Arin at rest at once, behind a hard cut: calm, his arms his own (a scene's first picture, the Drumback's last shot)
	static void StandAtRest(class ALGCharacter* Hero);
	// a scene with "stow" is on: what he puts down in it does not bring the blades back (ULGCarry::Chains)
	bool SceneStows() const { return bSceneStow; }
	const FLGLine* OpeningLine() const;
	// (lg.ViewAfter, LGCore/LGViewAfter.h): he and the view turned to the beat's goal, at once, the lens where nothing is in its way:
	// the first picture of play after a scene (ViewAfterScene), and the look tour's at a beat without one. False: the beat has no such place
	bool LookToGoal();
	// this beat wants nothing of him but to listen, or it is over and the next one waits for its last word: only there may the lens
	// leave the player's own place to frame the two who talk (ULGCameraGuard::TalkFrame)
	bool OnlyListens() const;
	// the prompt of a thing to be done by hand only where the press is answered (Interact): "Talk to her · USE" stood there 47 m off
	FText GetPrompt() const;
	const FLGLine* CurrentLine() const { return LineLeft > 0.f ? &Line : nullptr; }
	const FLGLine* FramingLine() const;
	// (LGCore/LGSceneLens.h, the second reading): what the lens asks of a scene while nobody speaks: when its picture
	// before T and after it is cut (seconds), whether somebody of it has yet to come up out of the ground, whether a body is
	// one of the scene's own (its people, Arin, whoever says a line of it), and the talk lamp of the shot at hand
	// (KeptText: a marked line that was judged, and bKept: that it kept its shot)
	void ShotAt(float T, float& OutFrom, float& OutTo) const;
	// (the scene's data says "raise": one of its shots, keyed too low for where its people stand, is raised as a whole)
	void RaiseShot(struct FMinimalViewInfo& View) const;
	bool StillBelow(const AActor* Who) const;
	void SceneBodies(TArray<AActor*>& Out) const;
	float ShotLamp(const FString& KeptText, bool bKept, AActor*& OutWho) const;
	// (the scene's data says "holdShots": its shots stand to the next cut)
	bool HoldsShots() const { return bHoldShots; }
	// (lip sync): when the current line began (world seconds), whether its voice is playing, and a count that
	// changes with every new line
	double LineStartedAt() const { return LineStart; }
	bool LineVoiced() const { return bLineVoiced; }
	int32 LineSerial() const { return LineCount; }
	bool InCutscene() const { return CutsceneLeft > 0.f; }
	// part 12: which of the scene's "keepShots" is on now, -1: none (the shot rules have the lens)
	int32 KeptShot() const;
	// ... and the line said in it, if one is (LGCore/LGSceneLens.h, KeptLine): only its lamp belongs to that shot
	const FLGLine* KeptLine(int32 Keep) const;
	float CinemaBars() const { return Bars; }
	const FString& GetTitle() const { return Title; }
	const FString& GetSubtitle() const { return TitleSub; }
	float TitleAlpha() const;
	// (LGCore/LGSceneLens.h, SK-14; lg.CleanCard): a card whose picture fills the screen is up: no button and no goal
	// line over it
	bool FullCardUp() const;
	// a place card (lower left, small) rather than a chapter card
	bool IsTitlePlace() const { return bTitlePlace; }
	bool IsIntroTitle() const { return bIntroTitle; }
	// the part that just ended and leads into the next map (the part stamp; Chapter I's end calls it too)
	static void NoteArrival(int32 FromPart, const FString& FromFile);
	int32 GetChapter() const { return Chapter; }
	const FString& GetBeatId() const { return BeatId; }
	// (LGHelpRuntime.h): where a defeat of this beat is counted ("2:ambush"), and what the beat asks of the quiet help:
	// its word "help" ("boss" or "group"), or "group" for one with a "pace"
	FString HelpPlace() const;
	LGCore::Help::EKind HelpKind() const;

	// game events
	void OnFoeKilled(ALGEnemy* Foe);
	bool Interact(ALGCharacter* Arin);
	void OnSurge(const FVector& From, float Yaw);
	void OnLanternFreed();
	void OnBlockPlaced(FName Id);
	void OnArinDefeated();
	// a respawn after a defeat: the checkpoint's spot, its waves again
	void Respawn();
	void SkipCutscene();
	// the Thornwarden's strands torn so far, kept across a defeat's retry (this director's life)
	LGCore::ThornFight::Memory ThornMemory;
	// Chapter I: a named scene of its "scenes" (lines, a cutscene); returns the seconds it runs. From opens its
	// cutscene that many seconds in (the first play's raid, LGCore::Flow::FirstRaidFrom), its lines from there on
	float RunScene(const FString& Name, float From = 0.f);
	// (LGWaitStory.h): a line of a scene said on the loading card before it, in the scene's own words and voice (the
	// HUD shows CurrentLine there too; the director itself does not tick while the card holds the game). How long the voice
	// is, 0 without it; then the line begun, and ended as the card goes
	float CardLineSeconds(const FString& Scene, const FString& Voice) const;
	bool SayOnCard(const FString& Scene, const FString& Voice);
	void EndCardLine();
	// a voice take already heard elsewhere in this play (the mandir's line): a scene's line with it is left out
	void DropVoice(const FString& Voice) { DroppedVoices.Add(Voice); }
	// QA (-devPeekScene): any cutscene by name, without its lines
	void PlaySequenceByName(const FString& Name, float Seconds);
	bool HasOwnLook() const { return bOwnLook; }
	// the scene playing and the bodies its sequence spawned (the speakers the camera guard frames)
	const FString& GetCutName() const { return CutName; }
	// the time into its sequence the scene playing opened at
	float GetSceneOpenedAt() const { return SceneOpenedAt; }
	const TArray<TWeakObjectPtr<AActor>>& GetCutActors() const { return CutActors; }
	int32 GetRespawns() const { return Respawns; }
	AActor* FindCutPerson(const FString& Name) const
	{
		const TWeakObjectPtr<AActor>* P = CutPeople.Find(Name);
		if (P && P->IsValid()) return P->Get();
		// or the one waiting in play (Saska at her hut's door before her scene, LGCore::Stage)
		const TWeakObjectPtr<AActor>* W = WaitPeople.Find(Name);
		return W ? W->Get() : nullptr;
	}
	// (LGCore::Stage): the scene's focal person or foe, the one Arin was turned to as it began, and how far off
	// him Arin faced once turned (degrees); the scene gate reads them on the scene's first frame
	AActor* GetSceneFocal() const { return SceneFocal.Get(); }
	const FString& GetSceneFocalName() const { return SceneFocalName; }
	bool SceneStartUnaudited() const { return bStartAudit && InCutscene(); }
	void NoteSceneStartAudited() { bStartAudit = false; }
	// (and the first line the focal one speaks, for a scene that opens on someone else: narration, Arin)
	bool FocalLineUnaudited() const { return bFocalLineAudit && InCutscene(); }
	void NoteFocalLineAudited() { bFocalLineAudit = false; }
	bool IsWalkingIn() const { return WalkLeft > 0.f; }
	bool IsStaging() const;
	float GetSceneTime() const { return CutsceneTime; }
	// (the second of the scene that this frame's picture shows, for whoever ticks before the chapter does: its film is there already)
	float GetSceneTimeNow(float Dt) const;
	// (LGCore/LGForge.h): "forgeFrom" in a scene's data: from that second on the blades are born. Said before the scene is run:
	// everything it takes is here. Else the scene ends at that second, as 1.0.50's did, and what is said behind it is said over play
	void SetForgeShown(bool bOn) { bForgeShown = bOn; }
	bool InForge() const;
	// (LS_C1_Awakening, "keepIf": "father_carried": its kept shot is of his father carried off; without the clip of it the scene is as it was)
	void SetFatherCarried(bool bOn) { bFatherCarried = bOn; }
	float GetSceneLeft() const { return CutsceneLeft; }
	// whoever ticks before the chapter does asks: does its scene end in this very picture (Tick's own sum: a clean cut takes a
	// picture and a half of what is left)
	bool SceneEndsNow(float Dt) const;
	// the waypoint over the goal hides once Arin is this close (metres): 6 for a place to reach, in reach of a place to use
	float GoalHideMetres() const;
	int32 GetRetrySkips() const { return RetrySkips; }
	// a beat is over and the next one's scene waits (a last line, a boss's fall): nothing to do, nowhere to go
	bool IsHoldingNext() const { return bNextAfterScene; }
	// a foe called into the fight by another (the later bosses' helpers) is one of the beat's own: a retry takes it
	// away, and it falls with its boss
	void AddToWave(ALGEnemy* E) { if (E) Wave.AddUnique(E); }
	// how dark a scene has made the view (0..1; LS_C3_Dark, "every flame in the temple went out")
	float GetDarkness() const { return Darkness; }

	// QA (-devPeek): the spots worth a look: every checkpoint and every place a beat sends Arin, with a yaw
	TArray<TPair<FVector2D, float>> PeekSpots() const;
	// QA (the chapter bot): where to go and what to do next
	bool GetGoal(FVector& OutAt, FString& OutKind) const;
	// where the way arrow points for that goal, and the view after a scene turns (LGCore/LGViewAfter.h). False: at nothing now
	bool MarkGoal(FVector& InOutAt, const FString& Kind) const;
	int32 BeatIndex() const { return Index; }
	// the index of the beat with this id (-1 when the part has none): a puzzle knows whether its beat is ahead,
	// playing or past (a Continue from a later checkpoint finds it solved)
	int32 BeatIndexOf(const FString& Id) const;
	int32 NumBeats() const { return Beats.Num(); }
	// (LGCore/LGDeath.h): this part's checkpoints in beat order, as (id, label) for the "YOU FELL" page's chooser,
	// and the id of the one a defeat restarts at (empty before the first)
	TArray<TPair<FString, FString>> CheckpointList() const;
	FString CheckpointId() const { return Beats.IsValidIndex(CheckpointBeat) ? Beats[CheckpointBeat]->GetStringField(TEXT("id")) : FString(); }
	bool IsFinished() const { return bFinished; }
	TArray<TWeakObjectPtr<ALGEnemy>> Alive() const;
	// (LGCore::Swing::Waits): the running beat ends only when its foes are down ("kill": some alive, still to come or a
	// second half waiting; "boss": he lives). Where they stand or will come in, on the plan in metres
	bool WaitsForFoes(std::vector<LGCore::Swing::P2>& OutFoes) const;
	// a toast at most once in a try of the running fight. True when it was said now
	bool SayOnceAFight(const FString& Text);
	// a foe of this beat's wave from a spawn entry ({kind, at, hp, name}): the Drumback's gate guards and its drummer on foot
	ALGEnemy* SpawnFoeFromJson(const TSharedPtr<FJsonObject>& O);

	// part 12 on: the lake's own keys (LGChapterSea.h); null in parts 1 to 11
	FLGSeaChapter* GetSea() const { return Sea.Get(); }

	static FVector Js(double X, double Z, double Y = TNumericLimits<double>::Lowest());

protected:
	virtual void Tick(float DeltaSeconds) override;

private:
	friend class FLGSeaChapter;
	TSharedPtr<FLGSeaChapter> Sea;
	void StartBeat(int32 NewIndex, bool bFromCheckpoint);
	void RunActions(const TArray<TSharedPtr<FJsonValue>>* Actions);
	void RunAction(const TSharedPtr<FJsonObject>& A);
	void Say(const TArray<TSharedPtr<FJsonValue>>& Lines);
	void PlaySequence(const TSharedPtr<FJsonObject>& A);
	void EndSequence(bool bSkipped = false);
	void SpawnWave(const TArray<TSharedPtr<FJsonValue>>& Spawns);
	bool SpawnOne(const TSharedPtr<FJsonObject>& O);
	void SpawnPending();
	// (LGCore/LGBeat.h): the beat's turns and heal (its "pace", or its "then" for the second half), its objective, and the
	// second half coming in as the first goes down
	void SetTurns(const TSharedPtr<FJsonObject>& B);
	void SetObjective(const TSharedPtr<FJsonObject>& From);
	bool FirstHalfDown() const;
	void BringSecondHalf();
	LGCore::Beat::Halves Halves;
	bool bBeatPace = false;    // this beat has set the foes' pace: it is this beat's to clear
	bool bHoldSpawns = false;  // the first half is won already: the beat's enter brings nobody
	TArray<TSharedPtr<FJsonObject>> PendingSpawns; // a wave's foes still to come (lg.SpawnPerFrame)
	void PlaceItems();
	bool Done(float Dt);
	void Next();
	// whether a beat's "enter" plays a scene (Next holds it behind a scene its previous beat's exit started)
	static bool OpensOnScene(const TSharedPtr<FJsonObject>& B);
	bool bNextAfterScene = false;
	// that beat also waits for the lines the exit said and for a boss's fall, not only for a scene. HeldFor: the
	// seconds of play waited; bHeldBoss: a boss fell at this beat's end; ExitSaid: the lines its exit queued that no
	// scene of the exit dropped. No blow takes Arin's last health meanwhile (FloorBefore: put back after)
	float HeldFor = 0.f, FloorBefore = 0.f;
	bool bHeldBoss = false, bHeldFloor = false;
	int32 ExitSaid = 0;
	// (A9, A20): "until": {"interact", "work": s}: the press is done once his hands have been at it that long
	float WorkLeft = 0.f;
	// (and "breaks": [x, z, x, z, ...]: what stands at these places goes down with the blow, one after the other)
	TArray<FVector2D> Breaking;
	int32 Broken = 0;
	float BreakingFor = -1.f;
	void TickWork(float Dt);
	// (c11-21): {"gateSeal": true, "after": s, "grow": s}: the thorns that grow across the mountain gate, "after" seconds
	// into the scene that follows; without "grow" the wall stands whole at once (one that stands already is left)
	TWeakObjectPtr<class ALGThornSeal> GrowSeal;
	float GrowIn = -1.f, GrowFor = 3.f;
	void GrowGateSeal(float Seconds);
	void BreakAt(const FVector2D& Place);
	void HoldNext(bool bBossDown);
	void EndHold();
	ALGCharacter* Arin() const;
	ALGEnemy* BossAlive() const;

	int32 Chapter = 2;
	FString Part;
	TSharedPtr<FJsonObject> Root;
	TArray<TSharedPtr<FJsonObject>> Beats;
	int32 Index = -1;
	FString BeatId;
	TSharedPtr<FJsonObject> Until;
	float BeatTime = 0.f;
	// how long the beat's "kill" has stood met (its "linger" seconds are waited out before the beat ends)
	float KillClearFor = 0.f;
	bool bFightToastSaid = false; // (SayOnceAFight; a retry is a new try)
	// 1.0.50 (LGCore/LGFoeNet.h, lg.BeatNet): the last foes of a fight to the last foe, out of reach for 20 s, come back to Arin
	LGCore::FoeNet::Net FoeNet;
	TArray<TWeakObjectPtr<ALGEnemy>> NetDue; // (due, and waiting for the lens to look away from where they are)
	bool WaitsForKill() const;
	void TickFoeNet(float Dt);
	float NetHealth = 0.f; // (Arin's, a frame ago)
	bool NetSpot(ALGEnemy* Foe, const TArray<FVector>& Taken, FVector& OutAt) const;
#if !UE_BUILD_SHIPPING
	// QA, the proof runs: -devQAFoeOver=<beat>, -devQAPostWaits=<beat> (TickFallQA)
	void TickFallQA();
	int32 FallQAStep = 0;
	float FallQAAt = 0.f;
#endif
	TArray<TSharedPtr<FJsonValue>> AfterSceneSpawns;
	bool bFinished = false;
	// the "drowned" action holds the fallen boss in view,
	// sinking him to the chest in his own ice (LGCore::BossStage::DrownedSink); a scene person with "atBoss" stands in
	// for him there afterwards
	TWeakObjectPtr<AActor> DrownedBody;
	FVector DrownedAt = FVector::ZeroVector;
	float DrownedT = -1.f;
	bool bHaveDrownedAt = false;
	// the arenas dressed from Content/Data/Arenas.json ("arena" action), once per map
	TSet<FString> ArenasMade;
public:
	void MakeArena(const FString& Key);
	// a death after the gate starts the fight again there (LGCore::Drumback::RestartBeat), against the drummer and the
	// guards the ride had left on foot (their places in the beat's list). Set as the gate goes down (ALGDrumback), cleared
	// when the beast is let go ("drumbackLeave")
	bool bDrumbackResume = false;
	TArray<int32> DrumbackOnFoot;
	int32 DrumbackDefeats = 0; // how often he has fallen in it (LGCore::Drumback::TuningFor: the help after two)
	// 1.0.51: the three of them into the save with the yard's checkpoint, and out of it as the fight is put up (LGCore::Drumback::FKept)
	void KeepDrumback() const;
	void RecallDrumback();
	// the same without a director (the QA look shots): once per world and key
	static void MakeArenaIn(UWorld* World, const FString& Key);
	// ("clearArena"): an arena's props taken down again (the Drumback's sand yard, left when its beat ends), so it
	// can be made again
	void ClearArena(const FString& Key);
	// ("scenery": "hide" / "show"): the map's own scenery while a place of its own stands far off it (the
	// Drumback's sand yard): every placed mesh, decal, local light, fog lump and effect of the level hidden, the sky dome
	// with them ("sky": true), the falling snow on Arin's lens off and the snow's kick swapped for Dust (an NS path);
	// "show" puts back exactly what this hid
	// ("back": true on "show": Arin set down again where he stood when it was hidden, if he stood within 60 m of the
	// hide's "home" [x, z, yaw] then (a checkpoint inside the place puts him there first); else at home itself)
	// Keep: an arena whose props stay up; every other arena's props are hidden with the map's
	void HideScenery(bool bHide, bool bSky, const FString& Dust, bool bBack = false, const FString& Keep = FString());
	bool IsSceneryHidden() const { return bSceneryHidden; }
	// (the Drumback's barks, chapter11.json "drumback": {"barks": {event: [line, ...]}}): lines said in play, as a
	// beat's "say" action. SayLinesOnce says them only the first time Key comes in this run of the chapter: a death's
	// restart of the beat (Respawn) never says a bark again, so no line is heard twice (one still waiting unsaid in the queue
	// at the restart is given back). True when they were queued.
	void SayLines(const TArray<TSharedPtr<FJsonValue>>& Lines) { Say(Lines); }
	// (C567-16): a line the fight itself calls for: the running beat's "barks": {key: [[speaker, text, voice], ...]}, said once
	void Bark(const FString& Key);
	bool SayLinesOnce(const FString& Key, const TArray<TSharedPtr<FJsonValue>>& Lines);
	bool HasSaidOnce(const FString& Key) const { return SaidOnce.Contains(Key); }
private:
	TSet<FString> SaidOnce;
	// a travel waits until the wave's last corpse has had 2.5 s to fall (the map changed under bodies mid-fall:
	// the Remnants into the Rimegorge at the end of Chapter II's dawn)
	float TravelLeft = -1.f;
	int32 TravelChapter = 0;
	FString TravelCheckpoint;
	void Travel();
	bool bOwnLook = false;
	double KillY = -1e9;
	float FallCooldown = 0.f;

	FText Objective, Prompt;
	FString ObjectiveFormat;
	int32 LanternsFreed = 0, LanternsNeed = 0;
	TSet<FName> Opened, Placed;
	bool bInteracted = false;
	// Book Two: a beat's "limit" (s): the timed rescues; past it the checkpoint again with "fail" as the toast;
	// "{left}" in the objective counts down. "hints": [[s, speaker, line], ...] said once each, by beat time
	float BeatLimit = 0.f;
	FString FailLine;
	bool bLimitFailed = false;
	TArray<TSharedPtr<FJsonValue>> Hints;
	int32 HintsSaid = 0;

	// lines
	TArray<FLGLine> Queue;
	FLGLine Line;
	float LineLeft = 0.f;
	double LineStart = -1.0;
	bool bLineVoiced = false;
	int32 LineCount = 0;
	UPROPERTY(Transient) TObjectPtr<USoundBase> LineSound;
	// the recorded line playing now, so a skip can stop it (it was fired and forgotten: a skipped scene's line
	// talked on over the fight with the music still ducked under it)
	TWeakObjectPtr<class UAudioComponent> LineVoice;
	void StopLineVoice();

	// cutscene
	float CutsceneLeft = 0.f, CutsceneTime = 0.f, Bars = 0.f;
	// how far the film (the sequence) is.
	float FilmTime = 0.f;
	// (LGCore::Flow::FilmHeld): on how many frames of this scene the film was set back to the scene's clock
	int32 FilmHolds = 0;
	// RunScene's opening time for the sequence it starts, and the time the last one opened at (0 = its start)
	float SceneFrom = 0.f, SceneOpenedAt = 0.f;
	// (LGCore/LGForge.h, "forgeFrom"): everything the forge takes is here; this scene ends before it; the second it begins at
	bool bForgeShown = false, bCutShort = false, bFatherCarried = false;
	float ForgeFrom = 0.f;
	double SecondsOf(const TSharedPtr<FJsonObject>& A, double Without) const;
	TArray<FLGLine> CutLines;
	TArray<float> CutTimes;   // when the film's picture is cut, seconds (its camera cuts)
	bool bHoldShots = false;
	TArray<FVector4> CutRaises;   // "raise": a second of the shot, metres up, degrees on the tilt, metres back
	TSet<FString> DroppedVoices;
	// the cutscene's music events (time, event, a, b) and its name
	struct FLGCutMusic { float At = 0.f; FString Event; float A = 0.f, B = 0.f; };
	TArray<FLGCutMusic> CutMusic;
	FString CutName;
	bool bCutPlaying = false;
	// the scene's fades (time, amount, seconds), whether one is on, and the darkness now (0..1)
	TArray<FVector> CutFades;
	// part 12, a scene's own rules in the data. "keepShots": [[from, to], ...] the shot in the sequence stays as it is set,
	// whoever speaks or nobody; "do": [[t, action], ...] a chapter action at that second (a person in another pose at a cut,
	// a light set free); "faces": [[t, name or [x, z]], ...] whom or what Arin is turned to from there on
	TArray<FVector2D> CutKeep;
	TArray<TPair<float, TSharedPtr<FJsonObject>>> CutDo;
	struct FLGCutFace { float At = 0.f; FString Who; FVector Spot = FVector::ZeroVector; };
	TArray<FLGCutFace> CutFaces;
	bool bCutFaded = false;
	float Darkness = 0.f, DarkFrom = 0.f, DarkTo = 0.f, DarkTime = 1.f, DarkAge = 0.f;
	// the skeletal bodies before the sequence started, the ones it spawned; scenes seen (at which respawn count)
	TSet<TWeakObjectPtr<AActor>> CutBefore;
	TArray<TWeakObjectPtr<AActor>> CutActors;
	bool bCutScanned = false;
	TMap<FString, TWeakObjectPtr<AActor>> CutPeople;
	struct FCutMove { TWeakObjectPtr<AActor> Who; FVector From, To; float Seconds = 0.f, Delay = 0.f; FString Sound; };
	TArray<FCutMove> CutMoves;
	// a scene person's next clip and when it starts (their "moveAnim", then "restAnim"; LGCore::BeatHold::ClipTimes):
	// 'And Veyr began to walk toward it' played over a man standing still
	struct FCutAnim { TWeakObjectPtr<AActor> Who; float At = 0.f; FString Clip; };
	TArray<FCutAnim> CutAnims;
	// whose cold mist goes, and when ("mistUntil")
	struct FCutMist { TWeakObjectPtr<AActor> Who; float Until = 0.f; bool bDone = false; };
	TArray<FCutMist> CutMists;
	void TickCutAnims();
	// Arin faces the one speaking to him (and, while he speaks, the one he answers)
	void TurnArinToSpeaker(float Dt);
	// a scene is over and play has not had its first picture yet (EndSequence); its data gave the way he looks ("faceAfter") or
	// the seconds the lens takes back to him ("blendAfter")
	void ViewAfterScene();
	bool bViewAfter = false, bViewKeepsYaw = false, bViewBlends = false;
	TWeakObjectPtr<AActor> FaceListener;
	float CutSeconds = 1.f;
	// bWait: people who wait in play, not in a scene ("wait": [...]; a scene's own person by the same name takes
	// their place); a scene's person with "stay" stays after it (WaitPeople)
	void SpawnPeople(const TArray<TSharedPtr<FJsonValue>>& People, bool bWait = false);
	TMap<FString, TWeakObjectPtr<AActor>> WaitPeople;
	TSet<FString> StayNames, BossPeople;
	// where each boss's scene body stood when its scene ended (a spawn's "atScene": its name puts the boss there, no
	// pop from the scene's body to the data's mark)
	TMap<FString, FVector> SceneBossAt;
	// (a person who stays: the clip they wait in once the scene is over, "stayAnim"; else the scene's own goes on)
	TMap<FString, FString> StayAnims;
	// (LGTalkRuntime.h): the scene people's rest, gestures and looks for the scene playing (its clock: CutsceneTime),
	// or for an in-play line said by someone waiting (its clock from TalkLineStart, world time)
	LGTalk::FScene Talk;
	// (LGCore::Talk::StandAt): the scene's speakers stood within talking distance of Arin, before he turns to them
	void StandSpeakers(const TArray<TSharedPtr<FJsonValue>>& People);
	double TalkLineStart = -1.0;
	// (LGCore::Stage: Arin stayed turned away in a scene): the scene's focal
	// person or foe and Arin turned to it as the scene begins; a foe's scene walks him onto his mark first
	void StageBefore(const TSharedPtr<FJsonObject>& A);
	void StageScene(const TSharedPtr<FJsonObject>& A);
	AActor* FindFocal(const TSharedPtr<FJsonObject>& A, FString& OutWho) const;
	void FaceArin(AActor* Focal, bool bWalk);
	// a scene's "stow": empty hands from its start (A) to its end or its skip (null)
	void StowForScene(const TSharedPtr<FJsonObject>& A);
	bool bSceneStow = false, bSceneHammer = false;
	// part 12: a scene's "lensLights": the people's three lights turn with the lens that is seen; where they hang else, set while they do
	void LightsForScene(const TSharedPtr<FJsonObject>& A);
	TWeakObjectPtr<class USceneComponent> LensLightsHome;
	void TickStage(float Dt);
	TWeakObjectPtr<AActor> SceneFocal;
	FString SceneFocalName;
	TSharedPtr<FJsonObject> StageAction;
	bool bFocalPending = false, bStartAudit = false, bFocalLineAudit = false;
	FVector WalkMark = FVector::ZeroVector, WalkDir = FVector::ForwardVector;
	float WalkLeft = 0.f;
	// a "place" action earlier in the same actions (its yaw is the data's own), and the way Arin was last seen walking
	bool bPlacedInActions = false;
	float LastWalkYaw = 0.f;
	bool bHaveWalkYaw = false;
	FVector WalkSeenAt = FVector::ZeroVector;
	float WalkSeenFor = 0.f;
public:
	// QA (the scene gate's start tour): the way Arin walked in, as a player's would have been
	void SetWalkYaw(float Yaw) { LastWalkYaw = Yaw; bHaveWalkYaw = true; }
	// QA: start a beat by its index (the start tour jumps from one scene to the next), and end a scene now
	void TourStartBeat(int32 I) { StartBeat(I, false); }
	void TourEndScene() { if (InCutscene()) EndSequence(true); }
	void TourClearWave();
	void TourHush() { Queue.Reset(); EndCardLine(); } // (the look tour: the words of the beat it leaves are over with it)
	// 1.0.50 QA (LGLookTour.h): the exit of the beat being played, for a scene in it, without going on to the next; what the
	// beats before To leave behind for those after them (LGCore::Looks::Lasting), each side of a beat once (Did: 1 its enter,
	// 2 its exit); the part's data and who stands in its scenes
	void TourExitBeat();
	void TourPass(int32 To, TArray<uint8>& Did);
	const TSharedPtr<FJsonObject>& TourRoot() const { return Root; }
	const TMap<FString, TWeakObjectPtr<AActor>>& TourCutPeople() const { return CutPeople; }
	const TMap<FString, TWeakObjectPtr<AActor>>& TourWaitPeople() const { return WaitPeople; }
	const TArray<TSharedPtr<FJsonObject>>& GetBeats() const { return Beats; }
	const TSharedPtr<FJsonObject>& GetRoot() const { return Root; }
private:
	// scenery with no collision near the scene's people (snow drifts, planks, hut props) blocks the lens's queries
	// for the scene, so the camera guard sees it; put back as it was after
	TArray<TWeakObjectPtr<class UPrimitiveComponent>> SceneSolid;
	void SolidifyScene(bool bOn);
	TMap<FString, int32> SeenCuts;
	// a place's caption once in the chapter (a death elsewhere in it no longer keeps it off)
	TSet<FString> ShownCaptions;
	TMap<FString, int32> SaidLines; // voice id (or text) -> Respawns when first queued
	int32 Respawns = 0, RetrySkips = 0;
	static bool CheckpointOf(const TSharedPtr<FJsonObject>& B, double& X, double& Z, double& Yaw);
	UPROPERTY(Transient) TObjectPtr<ALevelSequenceActor> SequenceActor;
	UPROPERTY(Transient) TObjectPtr<ULevelSequencePlayer> SequencePlayer;
	// the chapter's scenes, loaded with the chapter (no hitch as each begins)
	UPROPERTY(Transient) TArray<TObjectPtr<class ULevelSequence>> Preloaded;
	// (a 6.6 s freeze as the first scene began, opening.mp4 35.5 s): every voice line and every
	// scene person's body the chapter uses, loaded and drawn once (out of sight) under the loading gate
	UPROPERTY(Transient) TArray<TObjectPtr<UObject>> PreloadedObjects;
	UPROPERTY(Transient) TArray<TObjectPtr<AActor>> WarmBodies;
	float WarmLeft = 0.f;
	// the view through a scene's kind of camera for the map's first second, under the loading gate, so that view's draw
	// states are built then
	UPROPERTY(Transient) TObjectPtr<AActor> WarmCamera;
	void PrewarmScenes(const FString& Text);
	// the chapter's scenes, voice lines, clips and sound takes are requested asynchronously, so that the game answers
	// while they load; the loading gate waits for them (PrewarmsPending), and the bodies and the scene camera are
	// warmed when they are in. lg.PrewarmAsync 0 loads them synchronously
	TSharedPtr<struct FStreamableHandle> PrewarmHandle;
	TSet<FString> PrewarmBodies;
	double PrewarmT0 = 0.0;
	bool bPrewarmCounted = false;
	bool PrewarmAsync(const FString& Text);
	void OnPrewarmLoaded();
	// the paths the chapter's text names (scenes first), and the scene people's bodies
	static void CollectPrewarm(const FString& Text, TArray<FSoftObjectPath>& OutPaths, TSet<FString>& OutBodies);
	// what a chapter's beats put up later, loaded with the rest under the loading gate so the beat never loads it on
	// its first frame: every arena's props its "arena" actions name (their meshes bring their materials and textures)
	// and, for a chapter with a Drumback, its body, clips, gear and the sand yard's effects
	static void CollectBeatAssets(const FString& Text, TArray<FString>& OutCandidates);
	// what follows the loads: the effects, the scene people drawn out of sight, the scene camera's first view
	void PrewarmWarmUp(const TSet<FString>& Bodies, bool bCamera);
	void PrewarmDone();
	// the Drumback's own prewarmed assets let go after its beat ("drumbackGone")
	void ReleaseDrumbackAssets();
public:
	// chapter loads still waiting for their assets (the loading gate stays up while any is)
	static int32 PrewarmsPending();
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:

	// title card
	FString Title, TitleSub;
	float TitleTime = -1.f;
	// v2 Drumback ("dustFade"): the view under the sand's colour, held, then cleared (the yard's swaps)
	float DustFadeHold = -1.f, DustFadeIn = 0.7f;
	bool bBeatFromCheckpoint = false;
	FLinearColor DustFadeColor = FLinearColor(0.78f, 0.66f, 0.5f);
	float TitleSeconds = 5.f;
	bool bTitlePlace = false;
	bool bIntroTitle = false;
	float StoodZ = NAN; // the height he last stood at, for the goal's mark (LGCore/LGViewAfter.h)
	bool bPeace = false; // the beat's "peace": his blades are away (StartBeat)
	void ShowCard(const FString& InTitle, const FString& InSub, float Seconds, bool bPlace);

	// the checkpoint of this part
	int32 CheckpointBeat = 0;
	FVector CheckpointAt = FVector::ZeroVector;
	float CheckpointYaw = 0.f;

	UPROPERTY(Transient) TArray<TObjectPtr<ALGEnemy>> Wave;
	// Book Two Chapter I's played war-buffalo fight (LGDrumbackRuntime.h), placed by its beat's enter action
	TWeakObjectPtr<class ALGDrumback> Drumback;
	// the actors HideScenery hid (shown again by "show", a restart, or the director's end) and the lens's snow it stopped
	TArray<TWeakObjectPtr<AActor>> SceneryHidden;
	TWeakObjectPtr<class UNiagaraComponent> SnowFallHidden;
	// hidden is not gone: the ones whose collision it turned off and the effects it paused, put back on "show"
	TArray<TWeakObjectPtr<AActor>> SceneryNoCollide;
	TArray<TWeakObjectPtr<class UNiagaraComponent>> SceneryPaused;
	bool bSceneryHidden = false;
	FVector SceneryArinAt = FVector::ZeroVector;
	float SceneryArinYaw = 0.f;
	bool bSceneryArinHome = false;
	double SceneryHome[3] = { 0.0, 0.0, 0.0 };
	bool bSceneryHasHome = false;
	// Chapter IV's drake fight (LGDrakeFightActor.h), placed by its beat's "drake" action
	TWeakObjectPtr<class ALGDrakeFight> DrakeFight;
};
