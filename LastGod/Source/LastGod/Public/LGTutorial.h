// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// (players:  the lessons went too fast): the opening teaches one thing at a time, each a short
// practice that waits for the player to do it. On the way to the well: move and look (a hint, nothing waits). In the
// raid on the village, while the raiders hold back:
//   1  a combo        LIGHT three times in a row
//   2  Tether Pull    PULL a raider in from a distance
//   3  dodge timing   a raider strikes; time slows as its blow comes and waits for DODGE
// then the raid goes on as before. The lesson's line takes the objective's place, and on a phone the button it teaches
// pulses. Once done (Settings: bTutorialDone) a new game does not teach again; the bots skip it unless -devTutorial.
// 1.0.31 (the Simple phone controls): on a phone with lg.R39Controls the opening teaches one button at a time instead,
// by LGCore::Controls::NextStep: walk, ATTACK, hold ATTACK, DODGE, hold DODGE, the context button at the first PULL, a
// tap on an enemy. (every button stays on screen) A step that times out repeats once with a ghost thumb, then moves on.
// English or Hinglish (Settings > Controls). ULGGuideSubsystem: the guides after the practice (LGCore/LGGuides.h
// through LGControlsWire::HintTracker): a hint only when the player struggles with a move never used (and never again
// once used), the in-world one-time cards (USE, JUMP, FIRE, FURY, the ember powers) and the death screen's tip.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "LGCore/LGControls.h"
#include "LGCore/LGControlsWire.h"
#include "LGTutorial.generated.h"

class ALGCharacter;

UENUM()
enum class ELGLesson : uint8 { None, Walk, Wait, Combo, Pull, Dodge, Done, Simple };

UCLASS()
class LASTGOD_API ULGTutorialSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	// Chapter I's arrival: the walk-and-look hint (only on a first play)
	void BeginWalk();
	// the raid begins (not a retry): the practice waits for its cutscene to end
	void BeginRaid();
	// a defeat or a new stage: no lesson stays half done (time runs at its own speed again)
	void Abort();
	// the raid won in the middle of a lesson (the last raider may fall now): the practice counts as done. Abort saves nothing
	void RaidWon();

	bool IsTeaching() const { return Lesson == ELGLesson::Combo || Lesson == ELGLesson::Pull || Lesson == ELGLesson::Dodge || (Lesson == ELGLesson::Simple && Step != LGCore::Controls::EStep::Move); }
	// the last raider is kept on his feet by the lesson now, or by one still to come. After that he may fall although a lesson
	// is up, so his father comes to help
	bool HoldsLastRaider() const;
	// the buttons on screen now: every one
	unsigned GetTaughtMask() const;
	LGCore::Controls::EStep GetStep() const { return Step; }
	// a bot, a capture or a check is running (no practice, no cards, no hints)
	static bool IsAutomatedRun();
	ELGLesson GetLesson() const { return Lesson; }
	// the lesson's line (the objective's place); empty when none
	FText GetLine() const;
	// (lg.LessonPace): a line of the story waits off the screen while a button is taught (its voice is heard): four
	// lines of it lay over the first seconds of the first fight. On the phone's practice only (ULGHudWidget)
	bool QuietsStory() const;
	// the button a lesson of the phone's practice is about (LGCore::Controls::ETouch), -1 for none: its words stand there
	int32 LessonButton() const;
	// lessons finished in this world (QA)
	int32 Finished = 0;

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableInEditor() const override { return false; }

private:
	static bool Wanted(const UWorld* World);
	void Go(ELGLesson Next);
	void Highlight(FName Action) const;
	ALGCharacter* Arin() const;
	void BringRaiderIntoOpen();

	ELGLesson Lesson = ELGLesson::None;
	float LessonTime = 0.f, Pause = 0.f;
	int32 PullsAt = 0, SlipsAt = 0, RollsAt = 0, HurtAt = 0;
	bool bSlowed = false, bTooLate = false;
	FVector WalkFrom = FVector::ZeroVector;
	float WalkYaw = 0.f, WalkTurned = 0.f;
	// Simple practice
	bool SimpleWanted() const;
	void TickSimple(float Dt, class ALGCharacter* A, const TArray<class ALGEnemy*>& Alive);
	void GoStep(LGCore::Controls::EStep Next);
	void HighlightStep();
	int32 Lights(const class ALGCharacter* A, bool bHeavy) const;
	LGCore::Controls::EStep Step = LGCore::Controls::EStep::Done;
	bool bSimpleRun = false, bRetried = false;
	bool bPacedRaid = false; // the raid's turns are the practice's (LGCore::Controls::PracticeTurns), and its to clear
	void TakeTurns();
#if !UE_BUILD_SHIPPING // QA: a thumb on DODGE in its lesson (-devLessonPress=<seconds held>, -devLessonPressAt=<seconds into the step>)
	void PressForQA(float Dt, const class ALGCharacter* A, class ULGTouchWidget* Touch);
	float PressHold = -1.f, PressAt = 0.5f, PressAge = -1.f;
	int32 PressRolls = 0;
	bool bPressDown = false, bPressDone = false;
#endif
	LGCore::Controls::StepIn At; // the counters when the step began
	FVector StepFrom = FVector::ZeroVector;
};

// the guides after the practice (see the header)
UCLASS()
class LASTGOD_API ULGGuideSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableInEditor() const override { return false; }
	// the defeat's tip (empty when none): the HUD draws it over the fade to black
	const FString& GetDeathTip() const { return DeathTip; }
	float GetDeathTipAge() const { return DeathAge; }
	// the world time the last one-time card came up
	double GetLastCardAt() const { return LastCardAt; }
	// QA
	int32 HintsShown = 0, CardsShown = 0;
	// how far Arin has walked (the auto-run card waits for a player who would use it)
	double WalkedCm = 0.0;
	FVector LastWalkPos = FVector::ZeroVector;
	bool bWalkInit = false;
	FString LastHint;

private:
	void Card(LGCore::Wire::ECard C, class ULGSettingsSave* Set);
	LGCore::Wire::HintTracker Tracker;
	TMap<FString, int32> NotesSeen, UseSeen;
	bool bWasDead = false, bWasPrompt = false, bInit = false;
	int32 GuardBreaksAt = 0;
	double GuardBrokeAt = -9.0;
	double LastCardAt = -99.0; // the world time of the last one-time card (the EYE card keeps clear of it)
	float DeathAge = 99.f, PromptCalm = 0.f;
	FString DeathTip;
	int32 Seed = 0;
};
