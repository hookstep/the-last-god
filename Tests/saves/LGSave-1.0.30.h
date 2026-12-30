// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// save/continue and settings.
//   ULGSaveGame      one slot ("Part1"): the chapter and its last checkpoint, what Arin carries (frost-sap, fragments,
//                    segments, upgrade levels, the moves still locked, the powers woken) and the play time
//   ULGSettingsSave  its own slot ("Settings"): graphics quality, the keyboard bindings, subtitles, volume, music
//   ULGSaveSubsystem (game instance, so it outlives a map change) snapshots ULGProgressSubsystem into the save at every
//                    checkpoint and restores it when a chapter map starts, and applies the settings
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "InputCoreTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "LGSave.generated.h"

class ULGProgressSubsystem;

UCLASS()
class LASTGOD_API ULGSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Chapter = 1;           // 1..3
	// round 13: the furthest chapter opened (a replay of an earlier one keeps it). A save written before this field
	// loads with 1 and ULGSaveSubsystem::Adopt raises it to the save's own chapter
	UPROPERTY() int32 Reached = 1;
	UPROPERTY() FString Checkpoint;          // Chapter I: the stage name; II-III: the beat id
	UPROPERTY() int32 Sap = 0;
	UPROPERTY() TArray<int32> Fragments;
	UPROPERTY() TArray<int32> Segments;
	UPROPERTY() TMap<FName, int32> Levels;
	UPROPERTY() TArray<FString> Locked;
	UPROPERTY() bool bTethers = false;
	UPROPERTY() bool bUndertow = false;
	UPROPERTY() bool bHearthbrand = false;
	// Part 2: the Galehook, woken on a later boss's spire
	UPROPERTY() bool bGalehook = false;
	UPROPERTY() float PlaySeconds = 0.f;
	UPROPERTY() FDateTime Saved;
	// (the puzzles, LGCore/LGPuzzleCore.h PuzzleSave): the layout of the puzzle fields (0: a save from before
	// 1.0.29, which has none of them and loads with every puzzle unsolved), the puzzles solved in this play of their
	// chapter (a Continue finds the gate open; the chapter's first checkpoint closes it again), and one record per puzzle
	// ever solved ("bellward|142|2|0": seconds, highest automatic hint, hint-button steps)
	UPROPERTY() int32 PuzzleVersion = 0;
	UPROPERTY() TArray<FString> Solved;
	UPROPERTY() TArray<FString> PuzzleLog;
};

UCLASS()
class LASTGOD_API ULGSettingsSave : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Quality = 2;           // scalability 0 low .. 3 epic
	UPROPERTY() TMap<FName, FKey> Keys;      // IA_* -> its keyboard key (the defaults when absent)
	UPROPERTY() bool bSubtitles = true;
	UPROPERTY() float Volume = 1.f;
	UPROPERTY() float Music = 1.f;           // the score's level, 1 / 0.6 / 0.3 / 0
	UPROPERTY() float Effects = 1.f;         // effects, footsteps, interface and ambience
	UPROPERTY() float VoiceLevel = 1.f;      // the spoken lines
	// round 24 (the reel's players): the phone's own settings
	UPROPERTY() bool bQualityAuto = true;    // the device profile's level (Android_Low .. Epic) until a level is picked
	UPROPERTY() int32 FrameRate = 30;        // 30 or 60 (a phone; the Mac is uncapped)
	UPROPERTY() bool bAdaptive = true;       // resolution and effects step down while the frame rate sags or the phone heats
	UPROPERTY() float ButtonScale = 1.f;     // the touch buttons' size, 0.8 .. 1.4
	UPROPERTY() TMap<FName, FVector2D> ButtonOffsets; // IA_* -> its centre moved from the default, in UI units
	UPROPERTY() bool bHaptics = true;        // a buzz on sword and chain hits
	UPROPERTY() bool bJumpButton = false;    // a JUMP button besides the flick up
	UPROPERTY() bool bAutoCamera = true;     // the lens turns toward the nearest foe in a fight
	UPROPERTY() float CameraShake = 0.35f;   // Settings > Camera shake: hit shake, kicks and the handheld drift, 0 .. 1
	UPROPERTY() bool bTutorialDone = false;  // the opening's practice prompts were all done once
	UPROPERTY() int32 Version = 0;           // 24: written by 1.0.15 (a file without it keeps a hand-picked quality)
};

UCLASS()
class LASTGOD_API ULGSaveSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	bool HasSave() const { return Save != nullptr; }
	// takes a loaded save (or none) as the current one: the powers and the play time it carries, the furthest chapter
	void Adopt(ULGSaveGame* Loaded);
	// QA (-devSaveCheck=): the save file's bytes as the current save; false if they are not a save of this game
	bool AdoptBytes(const TArray<uint8>& Bytes);
	// QA: the slot read again from the disk, as the next launch will find it
	bool ReloadSlot();
	const ULGSaveGame* GetSave() const { return Save; }
	ULGSettingsSave* GetSettings() const { return Settings; }
	// the scalability level this phone's device profile picked (Settings > Graphics quality > Auto)
	int32 GetDeviceQuality() const { return DeviceQuality; }

	// a new game: an empty save at Chapter I's start
	void NewGame();
	// writes what Arin carries and where he stands in the story
	void Checkpoint(int32 Chapter, const FString& Where, const ULGProgressSubsystem* Progress);
	// puts the save's carried things back into a fresh world's progress
	void Restore(ULGProgressSubsystem* Progress) const;
	void SaveSettings();
	void ApplySettings(UWorld* World) const;

	// the map a chapter starts on, and the URL options that pick its part and checkpoint
	static FString MapOfChapter(int32 Chapter);
	// opens a chapter (Continue, Chapter Select, the end of a chapter)
	void OpenChapter(UObject* WorldContext, int32 Chapter, const FString& Checkpoint);

	// the chapter / checkpoint the next map should start at (set by OpenChapter, read once by the game mode)
	int32 PendingChapter = 0;
	FString PendingCheckpoint;
	bool bPendingRestore = false;

	// a puzzle solved: into the save's Solved list and its log, and the slot written at once when bWrite (the
	// player's own run, not a bot's or the title screen's), so a Continue finds it solved
	void MarkPuzzle(const FString& Id, int32 Seconds, int32 Level, int32 Taps, bool bWrite);
	// whether the save says this puzzle is solved in the current play of its chapter (false for a save before 1.0.29)
	bool IsPuzzleSolved(const FString& Id) const;

	// powers woken so far (the director and the character read them)
	bool bUndertow = false, bHearthbrand = false, bGalehook = false;
	float PlaySeconds = 0.f;

private:
	UPROPERTY(Transient) TObjectPtr<ULGSaveGame> Save;
	UPROPERTY(Transient) TObjectPtr<ULGSettingsSave> Settings;
	int32 DeviceQuality = 1;
};
