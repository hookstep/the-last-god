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

#include <vector>

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "InputCoreTypes.h"
#include "LGCore/LGDifficulty.h"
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
	// (LGCore/LGBook.h): Book One is told in three chapters. False in every save written before 1.0.31, so a
	// player mid-Book sees "Your progress is kept" once; a new game, and that toast, set it
	UPROPERTY() bool bBookChaptersSeen = false;
	// (LGCore/LGPuzzleCore.h Secrets): the secrets found, kept for good (a New Game carries them over). Empty in
	// every save written before 1.0.31
	UPROPERTY() TArray<FString> Secrets;
	// the furthest Book Two chapter opened (0: none). Book One's Reached never counts it
	UPROPERTY() int32 BookTwoReached = 0;
	// (LGCore/LGDeath.h): every checkpoint reached, "<part>|<id>", so the "YOU FELL" page can offer any of this
	// chapter's checkpoints the player has been to. Empty in every save written before 1.0.35 (then only the current one)
	UPROPERTY() TArray<FString> CheckpointsSeen;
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
	UPROPERTY() int32 FrameRate = 30;        // 30 / 60 / 90 / 120 (a phone; the Mac is uncapped)
	UPROPERTY() bool bFrameRateChosen = false; // the player picked FrameRate on the row (else the device's default)
	UPROPERTY() bool bAdaptive = true;       // resolution and effects step down while the frame rate sags or the phone heats
	UPROPERTY() float ButtonScale = 1.f;     // the touch buttons' size, 0.8 .. 1.4
	UPROPERTY() TMap<FName, FVector2D> ButtonOffsets; // IA_* -> its centre moved from the default, in UI units
	UPROPERTY() bool bHaptics = true;        // a buzz on sword and chain hits
	UPROPERTY() bool bJumpButton = false;    // a JUMP button besides the flick up
	UPROPERTY() bool bAutoCamera = true;     // the lens turns toward the nearest foe in a fight
	UPROPERTY() float CameraShake = 0.35f;   // Settings > Camera shake: hit shake, kicks and the handheld drift, 0 .. 1
	UPROPERTY() bool bTutorialDone = false;  // the opening's practice prompts were all done once
	UPROPERTY() int32 Version = 0;           // 24: written by 1.0.15 (a file without it keeps a hand-picked quality)
	// 1.0.31 (LGCore/LGControls.h + LGControlsWire.h): the Simple phone controls. A file
	// written before 1.0.31 has LayoutVersion 0: LGControlsWire::Migrate drops its IA_* offsets (the layout is the new
	// default, the global size kept) and, for an existing player, shows the "new controls" card once
	UPROPERTY() int32 ControlScheme = -1;    // 1 Simple, 0 Classic, -1 never chosen (Simple)
	UPROPERTY() int32 LayoutVersion = 0;     // 2: LayoutText is LGCore::Controls::SaveLayout's text
	UPROPERTY() FString LayoutText;          // mirror, global size, each button's own size and move (per device)
	UPROPERTY() bool bMirror = false;        // left hand: the buttons on the left, the stick on the right
	UPROPERTY() TMap<FName, float> ButtonSizes; // (a copy of LayoutText's per-button sizes, for QA readers)
	UPROPERTY() float HoldTime = 0.25f;      // ATTACK / FIRE held this long is a heavy / Ember Cyclone (0.20 .. 0.40)
	// 1.0.39 (assists, Settings > Controls): auto-run (push the stick to the top and hold, or its toggle),
	// auto-attack (swipe up on ATTACK), loot opened within 2 m, the next foe locked when a locked one dies, an auto-dodge in the
	// telegraph window (Story only) and an interact pressed after 1 s in a prompt. The last two default off
	UPROPERTY() bool bAutoRun = true;
	UPROPERTY() bool bAutoAttack = true;
	UPROPERTY() bool bAutoLoot = true;
	UPROPERTY() bool bAutoTarget = true;
	UPROPERTY() bool bAutoDodge = false;
	UPROPERTY() bool bAutoInteract = false;
	UPROPERTY() bool bGuardToggle = false;   // a centred DODGE tap raises BLOCK, the next drops it
	UPROPERTY() float ButtonOpacity = 0.85f; // 0.4 .. 1
	UPROPERTY() bool bExtraHeavy = false;    // (spec 7): its own HEAVY button (a tap is a heavy blow, no hold)
	UPROPERTY() bool bExtraBlock = false;    // its own BLOCK button (tap: guard up, tap again: down)
	UPROPERTY() int32 PracticeLanguage = 0;  // 0 English, 1 Hinglish (Latin script)
	UPROPERTY() bool bNewControlsSeen = false; // the one-time "new controls" card was answered
	UPROPERTY() int32 HintsLearned = 0;      // LGGuides::EMove bits: a move used once never gets its hint again
	UPROPERTY() int32 CardsSeen = 0;         // LGControlsWire::ECard bits: the in-world one-time cards shown
	UPROPERTY() bool bSimplePracticeDone = false; // the 1.0.31 one-button-at-a-time practice was finished once
	// 1.0.31 (LGCore/LGDifficulty.h): 0 Story (what every file written before 1.0.31 loads), 1 Warrior; asked once at
	// the first New Game, changeable in Settings
	UPROPERTY() int32 Difficulty = 0;
	UPROPERTY() bool bDifficultyAsked = false;
	UPROPERTY() bool bHDNoticeSeen = false;  // the one-time "HD textures are downloading" notice was shown
	// 1.0.31 W1d (LGCore/LGGraphics.h): Settings > Graphics. A file written before has neither field: 100 % and Auto
	UPROPERTY() int32 ResolutionScale = 100; // 70 / 80 / 90 / 100 % of the device profile's backbuffer
	UPROPERTY() int32 EffectsLevel = -1;     // -1 Auto (Graphics quality), 0 Low .. 3 Epic
	// what he wears ("" = the default)
	UPROPERTY() FString EquipBlade;
	UPROPERTY() FString EquipTrail;
	UPROPERTY() FString EquipOutfit;
	// (LGCore/LGGraphicsPreset.h): the preset last picked (-1 none; a copy for the Settings page: the choice that
	// counts is Saved/GraphicsPreset.txt, which no backup restores) and how many lag cards were shown (3 at most)
	UPROPERTY() int32 GraphicsPreset = -1;
	UPROPERTY() int32 LagCardsShown = 0;
	// the dates that go with the optional account (LGCore::Account::DatesToSave); when the progress last went to the
	// cloud save
	UPROPERTY() FString ShopDates;
	UPROPERTY() int64 CloudUploadedAt = 0;
	// (LGCore/LGEvents.h): Settings > Share anonymous usage. On in every file written before it and on a new
	// install; off sends nothing and drops what was waiting
	UPROPERTY() bool bShareUsage = true;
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
	// (LGAccountRuntime, cloud save): the current save's bytes; a cloud copy checked, written over the slot and taken
	// as the current save (false, and nothing written, when the bytes are not a save of this game)
	bool SaveBytes(TArray<uint8>& Out) const;
	bool AdoptCloudBytes(const TArray<uint8>& Bytes);
	const ULGSaveGame* GetSave() const { return Save; }
	ULGSettingsSave* GetSettings() const { return Settings; }
	// the scalability level this phone's device profile picked (Settings > Graphics quality > Auto)
	int32 GetDeviceQuality() const { return DeviceQuality; }
	// the device profile lets this phone run at 60 fps (lg.Allow60, Config/DefaultDeviceProfiles.ini)
	static bool Allow60();
	// Frame rate 30 / 60 / 90 / 120 (LGCore::Graphics::FrameChoices): the rates this screen can show, the choices
	// this device offers, and the rate a settings file runs at (its own pick, else the device's default)
	static TArray<int32> DisplayHz();
	static std::vector<int> FrameChoices();
	static int32 FrameRateOf(const class ULGSettingsSave* Set);
	// the frame limit and the display's pace for that rate (Swappy on Android, CADisplayLink on iOS)
	static void ApplyFrameRate(class UGameUserSettings* S, int32 Rate);
	// (LGCore/LGGraphicsPreset.h): the Graphics preset the player picked on this install (an LGCore::Preset::EPreset,
	// -1 = none yet: the first-launch page shows). Read from Saved/GraphicsPreset.txt, outside Saved/SaveGames, so neither
	// Android Auto Backup nor an iOS backup brings it back after a reinstall
	static int32 SavedPreset();
	// picks a preset: the Graphics rows it stands for, the HD texture pack on or off, the file written, applied at once
	void ApplyPreset(int32 Preset, UWorld* World);
	// a fine row on the Graphics page moved away from the preset in use
	bool PresetIsCustom() const;

	// a new game: an empty save at Chapter I's start
	void NewGame();
	// true once for a save written before Book One was told in three chapters (then marks it seen and writes it)
	bool TakeProgressKept();
	// writes what Arin carries and where he stands in the story
	void Checkpoint(int32 Chapter, const FString& Where, const ULGProgressSubsystem* Progress);
	// the checkpoints the save has reached (LGCore::Death::Reached reads them), and one marked reached without a
	// save being written (the death E2E seeds an earlier checkpoint with it)
	TArray<FString> GetCheckpointsSeen() const { return Save ? Save->CheckpointsSeen : TArray<FString>(); }
	void NoteCheckpointSeen(int32 Chapter, const FString& Where);
	// puts the save's carried things back into a fresh world's progress
	void Restore(ULGProgressSubsystem* Progress) const;
	void SaveSettings();
	void ApplySettings(UWorld* World) const;

	// the map a chapter starts on, and the URL options that pick its part and checkpoint
	static FString MapOfChapter(int32 Chapter);
	// opens a chapter (Continue, Chapter Select, the end of a chapter)
	void OpenChapter(UObject* WorldContext, int32 Chapter, const FString& Checkpoint);
	// the player left the chapter-pack gate with Back: nothing is pending any more (the save is untouched)
	void CancelOpen() { PendingChapter = 0; PendingCheckpoint.Reset(); bPendingRestore = false; }

	// the chapter / checkpoint the next map should start at (set by OpenChapter, read once by the game mode)
	int32 PendingChapter = 0;
	FString PendingCheckpoint;
	bool bPendingRestore = false;

	// a puzzle solved: into the save's Solved list and its log, and the slot written at once when bWrite (the
	// player's own run, not a bot's or the title screen's), so a Continue finds it solved
	void MarkPuzzle(const FString& Id, int32 Seconds, int32 Level, int32 Taps, bool bWrite);
	// whether the save says this puzzle is solved in the current play of its chapter (false for a save before 1.0.29)
	bool IsPuzzleSolved(const FString& Id) const;

	// a secret found (kept for good, written at once when bWrite) and whether it was
	void MarkSecret(const FString& Id, bool bWrite);
	bool HasSecret(const FString& Id) const;
	// Story or Warrior (QA: -devDifficulty=story|warrior overrides the settings, so bot runs are repeatable)
	static LGCore::Difficulty::EMode Difficulty(const UObject* WorldContext);
	void SetDifficulty(LGCore::Difficulty::EMode Mode);

	// powers woken so far (the director and the character read them)
	bool bUndertow = false, bHearthbrand = false, bGalehook = false;
	float PlaySeconds = 0.f;

private:
	UPROPERTY(Transient) TObjectPtr<ULGSaveGame> Save;
	UPROPERTY(Transient) TObjectPtr<ULGSettingsSave> Settings;
	int32 DeviceQuality = 1;
};
