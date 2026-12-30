// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// traversal and puzzle pieces, placed from a chapter's "items" (ALGPuzzleActor::PlaceAll):
//   seals    [{"id", "x", "z", "yaw", "width"}]  a briar wall grown out of the ground across the path; Ember Surge (F)
//                                                facing it within 10 m burns it away (Chapter I's gate seal is one too)
//   anchors  [{"id", "x", "z", "y", "land": [x, z, 0, y]}]  a post with an iron ring; E within 20 m, facing it and
//                                                short of its landing (LGCore/LGSwing.h), hooks the ring and swings
//                                                Arin across to its landing spot. "y" and the landing's fourth
//                                                number are their heights (m): every post says both
//   blocks   [{"id", "x", "z", "to": [x, z, yaw], "mesh": "ice"|"log", "heavy": bool}]  E within 14 m hooks it and drags
//                                                it to "to" (a bridge, a step); heavy ones need Undertow
//   lanterns [{"x", "z", "voice", "line" | "scene"}]  an Ashbound tithe lantern dropped in the snow: any blow breaks it and
//                                                the warmth inside goes home (Chapter II's dawn)
#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "GameFramework/Actor.h"
#include "LGGameplay.h"
#include "LGCore/LGPuzzleCore.h"
#include "LGCore/LGIronRing.h"
#include "LGPuzzle.generated.h"

class ALGCharacter;
class UStaticMeshComponent;
class UPointLightComponent;
class UBoxComponent;
class ACameraActor;

UCLASS(Abstract)
class LASTGOD_API ALGPuzzleActor : public AActor
{
	GENERATED_BODY()

public:
	ALGPuzzleActor();

	FName Id;
	// the director's "open" action (a seal burned by the story)
	virtual void Open() {}
	// Ember Surge from From facing Yaw; true if this burned
	virtual bool TryBurn(const FVector& From, float Yaw) { return false; }
	// the nearest point of this piece FIRE would burn (a briar wall is a line, not its middle), or false when it is
	// not burnable now; FIRE soft-aims at the nearest one in front of Arin (LGCore::BurnAim)
	virtual bool BurnPoint(const FVector& From, FVector& OutAt) const { return false; }
	// the nearest burnable in front of Arin (within BurnAim::SoftAimDeg, MaxM; with no foe about and within BesideM, whatever
	// way he faces): where its nearest point is; false when none
	static bool NearestBurnable(const ALGCharacter* Arin, FVector& OutAt, float MaxM, bool bNoFoe = false);
	// E: true if this took the press
	virtual bool TryUse(ALGCharacter* Arin) { return false; }
	virtual bool IsDone() const { return false; }
	// QA: what the chapter bot does here ("surge", "use", "reach")
	virtual FString BotVerb() const { return TEXT("reach"); }
	virtual FString PromptText() const { return FString(); }
	// a piece PULL can take with no prompt up (a puzzle protects its idea): where its hook bites and its reach
	virtual bool UseTarget(const ALGCharacter* Arin, FVector& OutAt, float& OutRangeCm) const { return false; }

	static void PlaceAll(UWorld* World, const TSharedPtr<FJsonObject>& Items);
	// the usable piece Arin faces, in reach (E), or null
	static ALGPuzzleActor* FindUsable(const ALGCharacter* Arin);

protected:
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Base;
	UStaticMeshComponent* AddPart(UStaticMesh* Mesh, UMaterialInterface* Mat, const FVector& Rel, const FRotator& Rot, const FVector& Scale, bool bCollide);
	// a ring of round iron (LGCore/LGIronRing.h), worked out here: no asset. Without collision, and drawn from anywhere
	class UProceduralMeshComponent* AddIron(const LGCore::IronRing::FShape& Shape, UMaterialInterface* Mat, const FVector& Rel);
};

UCLASS()
class LASTGOD_API ALGThornSeal : public ALGPuzzleActor
{
	GENERATED_BODY()

public:
	ALGThornSeal();
	void Build(float WidthM);
	virtual void Open() override;
	virtual bool TryBurn(const FVector& From, float Yaw) override;
	virtual bool BurnPoint(const FVector& From, FVector& OutAt) const override;
	virtual bool IsDone() const override { return bBurned; }
	virtual FString BotVerb() const override { return TEXT("surge"); }
	// (the Bellward Seal): the briars catch and shrivel to stubs but the wall still blocks (Scorch), then grow
	// back to whole over Seconds (Regrow); Open still burns it for good
	void Scorch();
	void Regrow(float Seconds);
	// (c11-21: not grown yet: the wall in the ground, nothing in the way, until Regrow)
	void StartSunk();
	bool IsScorched() const { return bScorch || bRegrow; }
	// (P3, the Three Knots): while guarded, FIRE only scorches the wall and it grows back 1.5 s later (TryBurn
	// answers false); the puzzle opens it
	void SetGuarded(bool bOn) { bGuarded = bOn; }
	bool IsGuarded() const { return bGuarded; }

protected:
	virtual void Tick(float DeltaSeconds) override;

private:
	// the tiles shrivelled and sunk by Sink (0 whole .. 1 gone)
	void ApplySink(float Sink);
	bool bScorch = false, bRegrow = false, bGuarded = false;
	float WidthM = 6.f; // the wall's length across the path (Build)
	float ScorchT = 0.f, RegrowT = 0.f, RegrowLen = 2.f, StubSink = 0.f;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Block;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> Glow;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Thorns;
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> Briar;
	TArray<FVector> TileScale;
	TArray<float> TileZ;
	bool bBurned = false;
	float BurnTime = 0.f;
};

// (lg.R37Puzzles, -devR37Puzzles=0|1): the Bellward Seal over
// Chapter I's mountain gate, spawned beside the gate's briar wall. FIRE burns the wall, but it grows back from the crown,
// a briar knot round a rusted shackle on the lintel; PULL hooks the shackle's ember-lit ring and the chain goes taut
// (it holds until FIRE, DODGE or the stick); FIRE once it has settled (1 s) runs the ember up the chain, the crown and
// the wall burn for good and the old watch bell drops onto the path. A hanging lantern by the path shows fire climbing a
// chain once on the way in. The rules (taut hold, the ember's run, the hint ladder, the save record) are engine-free in
// LGCore/LGPuzzleCore.h; this actor is the pieces on screen, the hints and the save.
UCLASS()
class LASTGOD_API ALGBellwardSeal : public ALGPuzzleActor
{
	GENERATED_BODY()

public:
	ALGBellwardSeal();
	// lg.R37Puzzles (default 1) or -devR37Puzzles=0|1: 0 plays the gate as 1.0.28 did
	static bool On();
	// lg.GateHintEarly (default 1) or -devGateHintEarly=0|1, with the seal on: the how-to line when the gate's stage
	// begins, the crown ring pulsing from then, the hint ladder's clock from then (LGCore::HintLadder's early levels), and
	// a checkpoint at the gate (ALGGameMode::BeginStage)
	static bool EarlyHelp();
	// lg.GateHelp (default 1) or -devGateHelp=0|1: an early FIRE is kept and FIRE is ready again when the thorns have grown
	// back (every difficulty); on Story and Warrior also one order at a time, the due button lit from the first second, the ring
	// in the picture, and a gate that gives way in the end (LGCore::BellwardSeal::Ways). 0 as 1.0.49
	static bool GateHelp();
	// lg.GateGoal (default 1) or -devGateGoal=0|1: before the thorns the line and the marker are the gate's own; in
	// Mahadev's court and on the way to it they stay his
	static bool GateGoal();
	bool Goal(const ALGCharacter* Arin, FString& OutLine, FVector& OutAt) const;
	// ALGGameMode::StartPlay, Chapter I: the seal over the gate's wall (null when the switch is off)
	static ALGBellwardSeal* PlaceAtGate(ALGThornSeal* InWall);
	static ALGBellwardSeal* Find(const UWorld* World);
	// ALGGameMode::SurgeAt in the Gate stage: true when the seal owns the gate's FIRE (the plain burn must not run)
	static bool Route(UWorld* World, const FVector& From, float Yaw);

	// the chapter bot's forced end
	virtual void Open() override { ForceSolve(true); }
	// PULL facing the crown: the hook, or a heave while taut
	virtual bool TryUse(ALGCharacter* Arin) override;
	virtual bool IsDone() const override { return !IsActive(); }
	virtual FString BotVerb() const override { return TEXT("kindle"); }
	virtual FString PromptText() const override;

	// armed and not yet solved (Chapter I's Gate stage, the switch on)
	bool IsActive() const;
	bool IsTaut() const { return Core.Hold.IsTaut(); }
	// no chain in the ring and no fire on its way up
	bool IsFree() const { return Core.Hold.State == LGCore::TautHold::EState::Free; }
	bool IsSettled() const { return Core.Hold.IsSettled(); }
	bool IsWallClosed() const { return Core.Wall == LGCore::BellwardSeal::EWall::Closed; }
	int32 HintLevel() const { return Core.Hints.Level; }
	// the crown's ring, its middle (world), and the iron the chain has hold of
	FVector Ring() const;
	FVector Hook() const;
	// PULL from where Arin stands, facing as he does, catches the ring (LGCore::TautHold::InReach)
	bool Reaches(const ALGCharacter* Arin) const;
	// the hint button's next step (console lg.PuzzleHint until the HUD's hint icon exists); false when none is ready
	bool TapHint();
	// solved: bLoud plays the ember, the bell and the log; quiet (a gate already open) just leaves it open
	void ForceSolve(bool bLoud);

protected:
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	void Build(ALGThornSeal* InWall);
	void Arm();
	void Handle(const LGCore::BellwardSeal::Events& E);
	void TickHold(class ALGCharacter* A, float Dt);
	void TickSolve(float Dt);
	void TickVignette(class ALGCharacter* A, float Dt);
	void TickHints(class ALGCharacter* A, float Dt);
	void SayHint(const TCHAR* Scene, const TCHAR* Fallback);
	void LetGo();
	bool Lift(const FVector& Look, float Seconds);
	void SetHighlight(FName Action);
	void Finish();
	// 1.0.50
	bool Elsewhere(const ALGCharacter* A) const;
	void TickGuide(ALGCharacter* A, float Dt, bool bPlay, bool bAtGate);
	void Moment(const TCHAR* Key) const;
	// the gate's one line on the screen: a new one takes the place of the one before, none (nullptr) takes it away
	void Say(const TCHAR* Line, float Seconds);
	class ALGGameMode* Mode() const;

	LGCore::BellwardSeal Core;
	TWeakObjectPtr<ALGThornSeal> Wall;
	TWeakObjectPtr<ALGCharacter> Holder;
	FVector HoldAt = FVector::ZeroVector;
	int32 RollsAt = 0;
	bool bQuiet = false, bDone = false, bLogged = false;
	// after the ember reaches the crown: seconds since, and the bell's fall
	float SolveT = -1.f, BellT = -1.f, BellZ0 = 0.f, BellFloor = 0.f;
	bool bBellLies = false; // (lg.BellDown): BellFloor is the ground under it, and it comes down to lie there
	float FlareLeft = 0.f, SapT = -1.f, BuzzClock = 0.f, SparkClock = 0.f, PullPulse = 0.f, LiftLeft = 0.f;
	// the regrow hint's seconds left (the crown ring pulses)
	float HintLeft = 0.f;
	// (EarlyHelp): the crown ring pulses from the puzzle's start until the chain first catches it; the how-to line
	// once per visit to the map
	bool bRingPulse = false, bHowToShown = false;
	// (lg.GateHelp): bGuide: this player is shown the way (not on Godslayer). What of it is on now: the first look at the
	// ring, a line's and a spoken hint's seconds left (never both at once), the hint that waits its turn, the last press seen,
	// where a climb without a chain began
	bool bGuide = false, bRingShown = false, bNearSaid = false;
	// Arin has said that his hands do not reach the ring; the order that came up while he spoke, given when he has done
	bool bRingSaid = false, bFireDue = false, bPullDue = false;
	float LookWait = 0.f, LineLeft = 0.f, SpeechLeft = 0.f;
	int32 SpeechDue = 0;
	double PressSeen = 0.0;
	FVector ClimbFrom = FVector::ZeroVector;
public:
	float GetHintLeft() const { return HintLeft; }
	float GetFlare() const { return FlareLeft; }
	bool IsRingPulsing() const { return bRingPulse; }
private:
	bool bFacing = false;
	FName HighlightNow = NAME_None;
	int32 LevelShown = 0, SapStep = 0;
	// the vignette: -1 idle, else seconds into a play; bFull runs the flame all the way and bursts the tuft
	float VigT = -1.f, VigRepeat = 0.f;
	bool bVigFull = false, bVigSeen = false;
	FVector VigLow = FVector::ZeroVector, VigHigh = FVector::ZeroVector;

	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Crown;
	UPROPERTY(Transient) TObjectPtr<class UProceduralMeshComponent> Shackle; // (the iron ring and its eye)
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Ember;
	UPROPERTY(Transient) TObjectPtr<class ULGLivingFire> RingFire; // (lg.GateFlame): what burns in the ring instead of Ember
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Bell;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> BellLip;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Strand;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Tuft;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Flame;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> Glow;
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> CrownBriar;
	UPROPERTY(Transient) TObjectPtr<ACameraActor> LiftCam;
};

UCLASS()
class LASTGOD_API ALGTetherAnchor : public ALGPuzzleActor
{
	GENERATED_BODY()

public:
	ALGTetherAnchor();
	void Build(const FVector& InLand);
	virtual bool TryUse(ALGCharacter* Arin) override;
	virtual bool IsDone() const override { return false; }
	virtual FString BotVerb() const override { return TEXT("use"); }
	virtual FString PromptText() const override { return TEXT("Swing · E"); }
	FVector Ring() const;
	const FVector& GetLand() const { return Land; }
	// he hangs on the chain of one of the posts now (his controls come back when it lets him go)
	static bool Carries(const ALGCharacter* Arin);
	// (LGCore/LGSwing.h): the post takes a man standing at InFrom: he is short of its landing, 2 m or more,
	// along the line from the post to the landing. From beyond it there is no prompt and no swing (bSay: the first
	// refusal of a man in reach is logged, once a post)
	bool Offers(const FVector& InFrom, bool bSay = false) const;
	// (LGCore::Swing::Waits, lg.PostWaits): it stands over a gap and the running beat still has a foe on this side of it:
	// no prompt, no lit PULL, no swing until he is down
	bool WaitsForFight() const;
	bool IsOverGap() const { return bOverGap; }
#if !UE_BUILD_SHIPPING
	// QA: ground a step back from the near edge of its gap, and the level way from there to the post
	bool NearLip(FVector& OutLip, FVector& OutToPost) const;
#endif
	// PULL was pressed, a post before Arin would have taken it but waits, and nothing else took it: he reads why, once a fight
	static void SayWaits(const ALGCharacter* Arin);

protected:
	virtual void Tick(float DeltaSeconds) override;

private:
	mutable bool bSaidRefused = false;
	bool bOverGap = false;
	void LookForGap();
	// he stands on the side it swings from (LGCore::Swing::Offers), whatever fight is on
	bool FromHere(const FVector& InFrom) const;
	FVector Land = FVector::ZeroVector, From = FVector::ZeroVector;
	// the arc's low point, lifted over whatever stands between the post and the landing (the arc went through the
	// ground between them: he passed through a rock), and the swings the path had to lift / cut short (QA)
	FVector Low = FVector::ZeroVector;
	TWeakObjectPtr<ALGCharacter> Rider;
	float T = -1.f, Duration = 1.f;
	int32 Lifted = 0, CutShort = 0;
	FVector ArcAt(float U) const;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> Glow;
};

UCLASS()
class LASTGOD_API ALGPullBlock : public ALGPuzzleActor
{
	GENERATED_BODY()

public:
	ALGPullBlock();
	void Build(const FString& Mesh, const FTransform& InTo, bool bInHeavy);
	virtual bool TryUse(ALGCharacter* Arin) override;
	virtual bool IsDone() const override { return bPlaced; }
	virtual FString BotVerb() const override { return TEXT("use"); }
	virtual FString PromptText() const override { return bHeavy ? TEXT("Undertow · E") : TEXT("Pull · E"); }
	// QA (the chapter bot's forced end): straight to its place
	void ForcePlace();

protected:
	virtual void Tick(float DeltaSeconds) override;

private:
	FTransform To, FromXf;
	bool bHeavy = false, bPlaced = false;
	float T = -1.f;
	TWeakObjectPtr<ALGCharacter> Puller;
};

UCLASS()
class LASTGOD_API ALGTitheLantern : public ALGBreakable
{
	GENERATED_BODY()

public:
	ALGTitheLantern();
	void SetVoice(const FString& InVoice, const FString& InLine) { Voice = InVoice; Line = InLine; }
	// (C2-07: a scene of the chapter's "scenes" instead: the freed voice speaks and someone answers)
	void SetScene(const FString& InScene) { Scene = InScene; }
	virtual void Break(const FVector& From) override;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	FString Voice, Line, Scene;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> Light;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Cage;
	float Rise = -1.f;
};
