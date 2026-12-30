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
#include "LGCore/LGGraphicsPreset.h"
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
	UPROPERTY() bool bHammer = false;       // the Warden's hammer, wrenched from Veyr (LGCore/LGHammer.h)
	UPROPERTY() FString HammerSkin;         // its skin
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
	// (LGCore/LGDarshan.h): the shrine's darshan was seen in this play of Chapter One (once per save; Chapter One
	// begun again, by New Game or Chapter Select, plays it again). False in every save written before 1.0.45
	UPROPERTY() bool bDarshanSeen = false;
	// (LGCore::Darshan::HeldAfterCrash): its film was begun in this play of Chapter One (written just before the media
	// player opens it). Attempted and not seen on a later launch: the film is not started again. False in every older save
	UPROPERTY() bool bDarshanAttempted = false;
	UPROPERTY() int32 DarshanAttemptVersion = 0;
	// the Vishnu mandir after Veyr, as its rules save it (LGCore::Mandir::FSaved: the stage, the seven lamps as bits, the
	// rewards given once), the Mahadev sthan's bow in the village (LGCore::Mandir::Sthan::FSaved), and the second life the
	// mandir's rewards give for the next chapter (LGCore::Mandir::UseSecondLife). Zero in every older save; Chapter One
	// begun again clears the first four
	UPROPERTY() int32 MandirStage = 0;
	UPROPERTY() int32 MandirLamps = 0;
	UPROPERTY() bool bMandirRewards = false;
	UPROPERTY() bool bSthanBowed = false;
	UPROPERTY() int32 MandirSecondLives = 0;
	// LGCore::Mandir::SaveVersionNow once a build with the mandir has written the fields above (Chapter One begun
	// again, or the mandir's own save). 0 in every older save: one already past the shrine finds the scene done
	// (LGCore::Mandir::PastItBefore)
	UPROPERTY() int32 MandirVersion = 0;
	// (LGCore::Drumback::FKept): the war-beast's yard, not won yet: how often he has fallen there, and its gate down.
	// Empty in every older save, at any other checkpoint and once the fight is won
	UPROPERTY() FString Drumback;
	// (LGCore::Wreckmaw::KeptAt): the boats still tied to the Wreckmaw at its own checkpoints; 0 anywhere else
	UPROPERTY() int32 Wreckmaw = 0;
};

UCLASS()
class LASTGOD_API ULGSettingsSave : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Quality = 2;           // scalability 0 low .. 3 epic
	UPROPERTY() TMap<FName, FKey> Keys;      // IA_* -> its keyboard key (the defaults when absent)
	UPROPERTY() bool bSubtitles = true;
	UPROPERTY() int32 SubtitleLanguage = 0;  // (LGCore::ESubtitleChoice): 0 not chosen (the phone's language), 1 English, 2 Hindi
	UPROPERTY() bool bHindiOfferSeen = false; // he began or continued a game past the title page's offer of Hindi: not made again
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
	// 1.0.39 (mobile-shooter assists, Settings > Controls): auto-run (push the stick to the top and hold, or its toggle),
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
	// 1.0.45 (LGCore::Wire::HudLessonsAtLoad): 0 not decided (every file written before 1.0.45), 1 a new player: RUN, EYE,
	// FURY, FIRE and JUMP come onto the screen as their cards fire (CardsSeen), 2 every button as before
	UPROPERTY() int32 HudLessons = 0;
	// (LGCore/LGDifficulty.h): 0 Story (what every file written before 1.0.31 loads), 1 Warrior; asked once at
	// the first New Game, changeable in Settings
	// (2 Godslayer. The field and its type are unchanged: an older file loads as it always did, and a build from
	// before Godslayer reads a 2 as Story)
	UPROPERTY() int32 Difficulty = 0;
	UPROPERTY() bool bDifficultyAsked = false;
	// (LGCore/LGHelp.h): the player himself picked Difficulty. The first start sets Warrior without asking, and every
	// file from before has false: such a player gets the quiet help as early as on Story
	UPROPERTY() bool bDifficultyChosen = false;
	// the title page's one-time line after Book One on Story or Warrior ("Too easy? Try Warrior or Godslayer in
	// Settings") was shown. False in every file written before it
	UPROPERTY() bool bHarderHintSeen = false;
	UPROPERTY() bool bHDNoticeSeen = false;  // the one-time "HD textures are downloading" notice was shown
	// 1.0.31 W1d (LGCore/LGGraphics.h): Settings > Graphics. A file written before has neither field: 100 % and Auto
	UPROPERTY() int32 ResolutionScale = 100; // 70 / 80 / 90 / 100 % of the device profile's backbuffer
	UPROPERTY() int32 EffectsLevel = -1;     // -1 Auto (Graphics quality), 0 Low .. 3 Epic
	// what he wears ("" = the default)
	UPROPERTY() FString EquipBlade;
	UPROPERTY() FString EquipTrail;
	UPROPERTY() FString EquipOutfit;
	UPROPERTY() int32 GraphicsPreset = -1;
	UPROPERTY() int32 LagCardsShown = 0;
	// the dates that go with the optional account (LGCore::Account::DatesToSave); when the progress last went to the
	// cloud save
	UPROPERTY() FString ShopDates;
	UPROPERTY() int64 CloudUploadedAt = 0;
	// (LGCore/LGEvents.h): Settings > Share anonymous usage. On in every file written before it and on a new
	// install; off sends nothing and drops what was waiting
	UPROPERTY() bool bShareUsage = true;
	// (LGCore/LGReminder.h): Settings > Story reminder, one local notification about a day after a session that ended
	// mid-chapter. On in every file written before it and on a new install (nothing is sent until the phone allows it)
	UPROPERTY() bool bReminder = true;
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
	// and runs it until the player picks (lg.Default60, the same file)
	static bool Default60();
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
	// that file whole. Written beside it and moved over it, so a write cut short (a full disk, the app killed) leaves the
	// one that stands (LGAutoPreset writes its own lines with this too)
	static std::string ReadChoice();
	static bool WriteChoice(const std::string& Text);
	// picks a preset: the Graphics rows it stands for, the HD texture pack on or off, the file written, applied at once
	void ApplyPreset(int32 Preset, UWorld* World);
	// a fine row on the Graphics page moved away from the preset in use
	bool PresetIsCustom() const;
	// what holds the presets on this phone (lg.QualityCap of its profile, whether it can draw the HD textures), and the
	// highest level the quality and effects rows are applied at: the cap once a preset was picked (as ULGPerfSubsystem::ApplyStep)
	static LGCore::Preset::FPhone PresetPhone();
	int32 LevelCeiling() const;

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
	// part 13: who goes home (LGCore/LGCoast.h, four words in the same list). The old ones go, these are kept; the next checkpoint writes them
	void KeepChoice(const TArray<FString>& Words);

	// a secret found (kept for good, written at once when bWrite) and whether it was
	void MarkSecret(const FString& Id, bool bWrite);
	bool HasSecret(const FString& Id) const;
	// the shrine's darshan seen in this play of Chapter One (written at once when bWrite)
	void MarkDarshanSeen(bool bWrite);
	bool IsDarshanSeen() const { return Save && Save->bDarshanSeen; }
	// crash guard: its film about to start (written at once when bWrite), and whether a save says so; this launch's
	// own attempt (the subsystem lives as long as the app) never holds the film back (LGCore::Darshan::HeldAfterCrash)
	void MarkDarshanAttempted(bool bWrite);
	bool IsDarshanAttempted() const { return Save && Save->bDarshanAttempted; }
	bool bDarshanAttemptedThisLaunch = false;
	// the mandir (LGMandirRuntime.h): its rules' save, the sthan's bow, the second life (written at once when bWrite; never
	// from a bot's run, the screenshot tour or the title's backdrop: the game mode decides bWrite)
	void SaveMandir(uint8 Stage, uint8 Lamps, bool bRewards, bool bWrite);
	void SaveSthan(bool bBowed, bool bWrite);
	void GiveSecondLives(int32 Lives, bool bWrite);
	// a fall in the war-beast's yard, or its gate broken: with the yard's checkpoint, written at once
	void KeepDrumback(const FString& Text);
	// boats torn off the Wreckmaw: with its checkpoint, written at once
	void KeepWreckmaw(int32 StillTied);
	// the second life spent: true once while the save holds one (written at once when bWrite)
	bool TakeSecondLife(bool bWrite);
	// Story or Warrior (QA: -devDifficulty=story|warrior overrides the settings, so bot runs are repeatable)
	// (or Godslayer, -devDifficulty=godslayer)
	static LGCore::Difficulty::EMode Difficulty(const UObject* WorldContext);
	void SetDifficulty(LGCore::Difficulty::EMode Mode);
	// whether the player chose it himself (QA: -devChose=0|1)
	static bool DifficultyChosen(const UObject* WorldContext);

	// powers woken so far (the director and the character read them)
	bool bUndertow = false, bHearthbrand = false, bGalehook = false;
	bool bHammer = false;
	FString HammerSkin;
	float PlaySeconds = 0.f;

private:
	void RegrantPreset();
	UPROPERTY(Transient) TObjectPtr<ULGSaveGame> Save;
	UPROPERTY(Transient) TObjectPtr<ULGSettingsSave> Settings;
	int32 DeviceQuality = 1;
};
