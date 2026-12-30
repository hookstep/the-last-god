// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGSave.h"
#include "LGCore/LGControlsWire.h"
#include "LGGameMode.h"
#include "LGHelpRuntime.h"
#include "TimerManager.h"
#include "LGWarpScreen.h"
#include "LGCore/LGWarp.h"
#include "LGCore/LGBook.h"
#include "LGCore/LGDeath.h"
#include "LGCore/LGLaterRules.h"
#include "LGPacks.h"
#include "LGAutoPreset.h"
#include "HAL/PlatformFileManager.h"
#include "LGHUD.h"
#include "LGMenu.h"
#include "GameFramework/PlayerController.h"
#include "LGGameplay.h"
#include "Containers/Ticker.h"
#include "LGPerf.h"
#include "LGTouch.h"
#include "LGAudio.h"
#include "LastGod.h"
#include "LGGameplay.h"
#include "LGCore/LGRules.h"
#include "LGCore/LGPuzzleCore.h"
#include "LGCore/LGGraphics.h"
#include "LGCore/LGGraphicsPreset.h"
#include "LGApple.h"
#include "LGEventsRuntime.h"
#include "LGReminderRuntime.h"
#include "LGShopRuntime.h"
#include "LGCore/LGShop.h"
#include "LGTutorial.h"
#include "LGDarshanTestLoop.h"
#include "LGCore/LGDarshan.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/IConsoleManager.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/GameUserSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundClass.h"
#include "LGMusic.h"
#include "LGCore/LGMandir.h"
#include "AudioDevice.h"
#include "Scalability.h"
#include "HAL/PlatformFramePacer.h"

namespace
{
	const TCHAR* SlotSettings = TEXT("Settings");
	// RC: the bots (-devBot, -devChapterBot, -devPeek) play from a clean slate in a slot of their own: they neither
	// load the player's story flags (after a chapter-bot run past Mardun the move bot's Tether Pull came out as
	// Undertow) nor overwrite the player's Continue
	bool IsBotRun()
	{
		// the darshan's test loop saves as a bot's run does (its own slot: SlotPart1), every build
		if (LGDarshanTestLoop::Active()) return true;
#if UE_BUILD_SHIPPING // store builds carry no test writers (Tools/shipping_strip_gate.py)
		// (the benchmark, a store build's only automated run, keeps to the bots' slot: never the player's Continue)
		FString Dir;
		return FParse::Value(LGLaunch::Line(), TEXT("devBenchmark="), Dir);
#else
		FString Dir;
		const TCHAR* C = LGLaunch::Line();
		return FParse::Value(C, TEXT("devBot="), Dir) || FParse::Value(C, TEXT("devChapterBot="), Dir) || FParse::Param(C, TEXT("devChapterBot")) || FParse::Value(C, TEXT("devPeek="), Dir) || FParse::Value(C, TEXT("devQA="), Dir)
			|| FParse::Value(C, TEXT("devMusicQA="), Dir) // the music QA's New Game
			|| FParse::Value(C, TEXT("devTouchBot="), Dir) // the phone controls' fight
			|| FParse::Value(C, TEXT("devSaveCheck="), Dir) // the save check loads its own files
			|| FParse::Value(C, TEXT("devBenchmark="), Dir) // the performance benchmark (LGBenchmark.h)
			|| FParse::Value(C, TEXT("devChaos="), Dir) || FParse::Value(C, TEXT("devChaosRevisit="), Dir) // the chaos run
			|| FParse::Value(C, TEXT("devMandirWalk="), Dir) // the mandir's scripted walk and its capture (LGMandirRuntime.cpp)
			|| FParse::Value(C, TEXT("devStartTour="), Dir) || FParse::Value(C, TEXT("devAirTour="), Dir) // the story tours (LGStoryTour.h)
			|| FParse::Value(C, TEXT("devLookTour="), Dir) // the look tour (LGLookTour.h)
			|| FParse::Value(C, TEXT("devCamSolidTour="), Dir) // the camera's solid tour (LGCameraQA.h)
			|| FParse::Value(C, TEXT("devDeathE2E="), Dir) // the death E2E plays in the bots' slot
			|| FParse::Value(C, TEXT("devDrakeYard="), Dir); // the drake yard's test fight
#endif
	}
	const TCHAR* SlotPart1()
	{
		// the darshan's test loop (LGDarshanTestLoop.h) has a slot of its own, never the player's or the bots'
		if (LGDarshanTestLoop::Active()) { static const FString Loop = UTF8_TO_TCHAR(LGCore::Darshan::TestLoop::SaveSlot); return *Loop; }
		if (IsBotRun()) return TEXT("Part1Bot");
		return TEXT("Part1");
	}
}

void ULGSaveSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	{
		ULGSaveGame* Loaded = IsBotRun() ? nullptr : Cast<ULGSaveGame>(UGameplayStatics::LoadGameFromSlot(SlotPart1(), 0));
		Adopt(Loaded);
	}
	// a phone's first quality is its device profile's level (Android_Low .. Epic), not the desktop's High;
	// round 24: kept as the Auto level (read before any setting is applied over it)
	{
		const int32 Level = Scalability::GetQualityLevels().GetSingleQualityLevel();
		DeviceQuality = Level >= 0 ? FMath::Clamp(Level, 0, 3) : 1;
	}
	Settings = Cast<ULGSettingsSave>(UGameplayStatics::LoadGameFromSlot(SlotSettings, 0));
	if (!Settings)
	{
		Settings = Cast<ULGSettingsSave>(UGameplayStatics::CreateSaveGameObject(ULGSettingsSave::StaticClass()));
#if PLATFORM_ANDROID || PLATFORM_IOS
		if (Settings) Settings->Quality = DeviceQuality;
#endif
		if (Settings) Settings->Version = 24;
	}
	else if (Settings->Version < 24)
	{
		// a settings file from before 1.0.15: a quality the player picked by hand stays picked; one that is the device's
		// own level becomes Auto
		Settings->bQualityAuto = Settings->Quality == DeviceQuality;
		Settings->Version = 24;
	}
#if !(PLATFORM_ANDROID || PLATFORM_IOS)
	// (Auto is a phone's device profile; a desktop keeps its picked level)
	if (Settings && !LGTouch::IsOn()) Settings->bQualityAuto = false;
#endif
	if (!IsBotRun()) RegrantPreset();
	if (!IsBotRun()) LGAutoPreset::TakeOldChoice(Settings); // (the first start's HD of 1.0.52 on a PowerVR B-Series)
	// 1.0.39: the anonymous usage events (LGCore/LGEvents.h): session_start, unless Settings switched them off. A bot's
	// run is nobody's session
	LGEventsRuntime::Init(!Settings || Settings->bShareUsage, IsBotRun() || ULGTutorialSubsystem::IsAutomatedRun());
	// the story reminder: the one pending is cancelled now the game is open; the session's end may schedule it
	LGReminder::Init(!Settings || Settings->bReminder, IsBotRun() || ULGTutorialSubsystem::IsAutomatedRun());
	// who gets the new player's screen (buttons appear as they are taught) is decided once, here, before any
	// new game can write a save: an install with a save, a practice played or a card seen keeps every button
	if (Settings && Settings->HudLessons == LGCore::Wire::HudUndecided && !IsBotRun())
	{
		Settings->HudLessons = LGCore::Wire::HudLessonsAtLoad(Settings->HudLessons, Save != nullptr, Settings->bTutorialDone, Settings->bSimplePracticeDone, Settings->CardsSeen);
		SaveSettings();
	}
}

void ULGSaveSubsystem::Adopt(ULGSaveGame* Loaded)
{
	Save = Loaded;
	bUndertow = Save && Save->bUndertow;
	bHearthbrand = Save && Save->bHearthbrand;
	bGalehook = Save && Save->bGalehook;
	bHammer = Save && Save->bHammer;
	HammerSkin = Save ? Save->HammerSkin : FString();
	PlaySeconds = Save ? Save->PlaySeconds : 0.f;
	// a 1.0.4 save has no Reached (it loads as 1): the chapter it stands in is the furthest it opened
	if (Save) Save->Reached = LGCore::ReachedOnLoad(Save->Reached, Save->Chapter);
	// parts 12 and 13: a save that finished the part before on an older build has the next chapter open (LGCore::BookTwoReachedOnLoad)
	if (Save)
	{
		std::vector<std::string> Seen;
		for (const FString& S : Save->CheckpointsSeen) Seen.push_back(TCHAR_TO_UTF8(*S));
		Save->BookTwoReached = LGCore::BookTwoReachedOnLoad(Save->BookTwoReached, Save->Chapter, TCHAR_TO_UTF8(*Save->Checkpoint), Seen);
	}
#if !UE_BUILD_SHIPPING
	// launched once with -devOpenAll opens every chapter in the player's own save and writes it (store builds never)
	// (written only when it opened something, so an iOS build whose packaged command line carries the flag
	// does not write on every adopt, a cloud copy's included)
	if (Save && !IsBotRun() && FParse::Param(LGLaunch::Line(), TEXT("devOpenAll")) && (Save->Reached < LGCore::Shop::BookOneLastPart || Save->BookTwoReached < LGCore::BookTwoLastChapter))
	{
		Save->Reached = FMath::Max(Save->Reached, LGCore::Shop::BookOneLastPart);
		Save->BookTwoReached = FMath::Max(Save->BookTwoReached, LGCore::BookTwoLastChapter);
		UGameplayStatics::SaveGameToSlot(Save, SlotPart1(), 0);
		UE_LOG(LogTemp, Log, TEXT("Save: -devOpenAll: every chapter open (Reached %d, Book Two %d), written"), Save->Reached, Save->BookTwoReached);
	}
#endif
	if (Save) LGPacks::NoteReached(Save->Reached);
	// a save from before the puzzles has no puzzle fields (PuzzleVersion 0): every puzzle unsolved
	if (Save)
	{
		std::vector<std::string> Ids;
		for (const FString& S : Save->Solved) Ids.push_back(TCHAR_TO_UTF8(*S));
		Save->Solved.Reset();
		for (const std::string& S : LGCore::PuzzleSave::SolvedOnLoad(Save->PuzzleVersion, Ids)) Save->Solved.Add(UTF8_TO_TCHAR(S.c_str()));
		// the secrets found (a save before 1.0.31 has none); unknown ids dropped
		std::vector<std::string> Found;
		for (const FString& S : Save->Secrets) Found.push_back(TCHAR_TO_UTF8(*S));
		Save->Secrets.Reset();
		for (const std::string& S : LGCore::Secrets::OnLoad(Found)) Save->Secrets.Add(UTF8_TO_TCHAR(S.c_str()));
		Save->bDarshanAttempted = LGCore::Darshan::AttemptedOnLoad(Save->bDarshanAttempted, Save->bDarshanSeen, Save->DarshanAttemptVersion);
	}
}

bool ULGSaveSubsystem::AdoptBytes(const TArray<uint8>& Bytes)
{
	ULGSaveGame* Loaded = Cast<ULGSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
	if (Loaded) Adopt(Loaded);
	return Loaded != nullptr;
}

bool ULGSaveSubsystem::SaveBytes(TArray<uint8>& Out) const
{
	Out.Reset();
	return Save && UGameplayStatics::SaveGameToMemory(Save, Out) && Out.Num() > 0;
}

bool ULGSaveSubsystem::AdoptCloudBytes(const TArray<uint8>& Bytes)
{
	ULGSaveGame* Loaded = Cast<ULGSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
	if (!Loaded) return false;
	if (!UGameplayStatics::SaveDataToSlot(Bytes, SlotPart1(), 0)) return false;
	Adopt(Loaded);
	return true;
}

bool ULGSaveSubsystem::ReloadSlot()
{
	Adopt(Cast<ULGSaveGame>(UGameplayStatics::LoadGameFromSlot(SlotPart1(), 0)));
	return Save != nullptr;
}

void ULGSaveSubsystem::NewGame()
{
	// secrets are found once and kept for good
	const TArray<FString> Kept = Save ? Save->Secrets : TArray<FString>();
	Save = Cast<ULGSaveGame>(UGameplayStatics::CreateSaveGameObject(ULGSaveGame::StaticClass()));
	Save->Secrets = Kept;
	bUndertow = bHearthbrand = bGalehook = false;
	bHammer = false;
	HammerSkin.Reset();
	PlaySeconds = 0.f;
	bDarshanAttemptedThisLaunch = false; // (the new save's own flags start false)
	LGHelp::Forget(); // (the defeats of the last game are not this one's)
	Save->Chapter = 1;
	Save->Checkpoint = TEXT("arrival");
	Save->PuzzleVersion = LGCore::PuzzleSave::Version;
	Save->bBookChaptersSeen = true;
	Save->Saved = FDateTime::Now();
	UGameplayStatics::SaveGameToSlot(Save, SlotPart1(), 0);
}

bool ULGSaveSubsystem::TakeProgressKept()
{
	if (!Save || !LGCore::Book::ShowProgressKept(true, Save->bBookChaptersSeen, Save->Chapter, Save->Reached))
	{
		if (Save) Save->bBookChaptersSeen = true;
		return false;
	}
	Save->bBookChaptersSeen = true;
	UGameplayStatics::SaveGameToSlot(Save, SlotPart1(), 0);
	return true;
}

void ULGSaveSubsystem::Checkpoint(int32 Chapter, const FString& Where, const ULGProgressSubsystem* Progress)
{
	// a checkpoint reached is a step of its part (anonymous; once per launch for each)
	LGEventsRuntime::StageReached(Chapter, Where);
	if (!Save)
		Save = Cast<ULGSaveGame>(UGameplayStatics::CreateSaveGameObject(ULGSaveGame::StaticClass()));
	// a replay of an earlier chapter keeps the furthest one opened (Chapter Select reads it)
	Save->Reached = LGCore::ReachedAfter(Save->Reached, Save->Chapter, Chapter);
	Save->BookTwoReached = LGCore::BookTwoReachedAfter(Save->BookTwoReached, Chapter, Where == TEXT("complete"));
	LGPacks::NoteReached(Save->Reached);
	LGEventsRuntime::ChapterReached(Chapter); // once per part per install
	Save->Chapter = Chapter;
	Save->Checkpoint = Where;
	if (!LGCore::Drumback::KeptAt(Chapter, TCHAR_TO_UTF8(*Where))) Save->Drumback.Reset(); // (only the yard's own checkpoint keeps it)
	if (!LGCore::Wreckmaw::KeptAt(Chapter, TCHAR_TO_UTF8(*Where))) Save->Wreckmaw = 0; // (and only the boss's own its boats)
	NoteCheckpointSeen(Chapter, Where);
	// Chapter One begun again (its first checkpoint: New Game, Chapter Select) plays the shrine's darshan again (and
	// forgets an attempt that never finished: LGCore::Darshan::HeldAfterCrash)
	if (Chapter == 1 && Where == TEXT("arrival")) { Save->bDarshanSeen = false; Save->bDarshanAttempted = false; bDarshanAttemptedThisLaunch = false; }
	// (and the mandir and the sthan as nobody has been there; a second life not yet spent is kept)
	if (Chapter == 1 && Where == TEXT("arrival")) { Save->MandirStage = 0; Save->MandirLamps = 0; Save->bMandirRewards = false; Save->bSthanBowed = false; Save->MandirVersion = LGCore::Mandir::SaveVersionNow; }
	// the puzzle fields' layout, and a chapter begun again from its first checkpoint closes its puzzles
	{
		std::vector<std::string> Ids;
		for (const FString& S : Save->Solved) Ids.push_back(TCHAR_TO_UTF8(*S));
		LGCore::PuzzleSave::OnCheckpoint(Ids, Chapter, TCHAR_TO_UTF8(*Where));
		Save->Solved.Reset();
		for (const std::string& S : Ids) Save->Solved.Add(UTF8_TO_TCHAR(S.c_str()));
		Save->PuzzleVersion = LGCore::PuzzleSave::Version;
	}
	if (Progress)
	{
		Save->Sap = Progress->Sap;
		Save->Fragments = { Progress->Fragments[0], Progress->Fragments[1], Progress->Fragments[2] };
		Save->Segments = { Progress->Segments[0], Progress->Segments[1], Progress->Segments[2] };
		Save->Levels = Progress->Levels;
		Save->Locked = Progress->GetLocked().Array();
	}
	Save->bUndertow = bUndertow;
	Save->bHearthbrand = bHearthbrand;
	Save->bGalehook = bGalehook;
	Save->bHammer = bHammer;
	Save->HammerSkin = HammerSkin;
	Save->PlaySeconds = PlaySeconds;
	Save->Saved = FDateTime::Now();
	const bool bOk = UGameplayStatics::SaveGameToSlot(Save, SlotPart1(), 0);
	UE_LOG(LogLastGod, Log, TEXT("Save: chapter %d at %s (%d sap, %.0f s played) %s"), Chapter, *Where, Save->Sap, PlaySeconds, bOk ? TEXT("written") : TEXT("FAILED"));
}

void ULGSaveSubsystem::NoteCheckpointSeen(int32 Chapter, const FString& Where)
{
	if (!Save) return;
	std::vector<std::string> Seen;
	for (const FString& S : Save->CheckpointsSeen) Seen.push_back(TCHAR_TO_UTF8(*S));
	LGCore::Death::NoteSeen(Seen, Chapter, TCHAR_TO_UTF8(*Where));
	Save->CheckpointsSeen.Reset();
	for (const std::string& S : Seen) Save->CheckpointsSeen.Add(UTF8_TO_TCHAR(S.c_str()));
}

void ULGSaveSubsystem::MarkPuzzle(const FString& Id, int32 Seconds, int32 Level, int32 Taps, bool bWrite)
{
	if (!Save) return;
	const std::string Key = TCHAR_TO_UTF8(*Id);
	Save->Solved.AddUnique(Id);
	std::vector<std::string> Lines;
	for (const FString& S : Save->PuzzleLog) Lines.push_back(TCHAR_TO_UTF8(*S));
	LGCore::PuzzleRecord R;
	R.Id = Key;
	R.Seconds = Seconds;
	R.Level = Level;
	R.Taps = Taps;
	LGCore::PuzzleSave::Log(Lines, R);
	Save->PuzzleLog.Reset();
	for (const std::string& S : Lines) Save->PuzzleLog.Add(UTF8_TO_TCHAR(S.c_str()));
	Save->PuzzleVersion = LGCore::PuzzleSave::Version;
	if (!bWrite) return;
	const bool bOk = UGameplayStatics::SaveGameToSlot(Save, SlotPart1(), 0);
	UE_LOG(LogLastGod, Log, TEXT("Save: puzzle %s solved (%d s, hint level %d, %d button steps) %s"), *Id, Seconds, Level, Taps, bOk ? TEXT("written") : TEXT("FAILED"));
}

void ULGSaveSubsystem::KeepChoice(const TArray<FString>& Words)
{
	if (!Save) return;
	Save->Solved.RemoveAll([](const FString& S) { return LGCore::Coast::IsSaveWord(TCHAR_TO_UTF8(*S)); });
	Save->Solved.Append(Words);
	Save->PuzzleVersion = LGCore::PuzzleSave::Version;
}

void ULGSaveSubsystem::MarkSecret(const FString& Id, bool bWrite)
{
	if (!Save || Save->Secrets.Contains(Id)) return;
	Save->Secrets.Add(Id);
	if (!bWrite) return;
	const bool bOk = UGameplayStatics::SaveGameToSlot(Save, SlotPart1(), 0);
	UE_LOG(LogLastGod, Log, TEXT("Save: secret %s found (%d in all) %s"), *Id, Save->Secrets.Num(), bOk ? TEXT("written") : TEXT("FAILED"));
}

bool ULGSaveSubsystem::HasSecret(const FString& Id) const
{
	return Save && Save->Secrets.Contains(Id);
}

void ULGSaveSubsystem::MarkDarshanSeen(bool bWrite)
{
	if (!Save || Save->bDarshanSeen) return;
	Save->bDarshanSeen = true;
	if (!bWrite) return;
	const bool bOk = UGameplayStatics::SaveGameToSlot(Save, SlotPart1(), 0);
	UE_LOG(LogLastGod, Log, TEXT("Save: the shrine's darshan seen %s"), bOk ? TEXT("written") : TEXT("FAILED"));
}

void ULGSaveSubsystem::SaveMandir(uint8 Stage, uint8 Lamps, bool bRewards, bool bWrite)
{
	if (!Save || (Save->MandirStage == Stage && Save->MandirLamps == Lamps && Save->bMandirRewards == bRewards && Save->MandirVersion == LGCore::Mandir::SaveVersionNow)) return;
	Save->MandirVersion = LGCore::Mandir::SaveVersionNow;
	Save->MandirStage = Stage;
	Save->MandirLamps = Lamps;
	Save->bMandirRewards = bRewards;
	if (!bWrite) return;
	const bool bOk = UGameplayStatics::SaveGameToSlot(Save, SlotPart1(), 0);
	UE_LOG(LogLastGod, Log, TEXT("Save: the mandir at stage %d, lamps %02x, rewards %d %s"), Stage, Lamps, bRewards ? 1 : 0, bOk ? TEXT("written") : TEXT("FAILED"));
}

void ULGSaveSubsystem::SaveSthan(bool bBowed, bool bWrite)
{
	if (!Save || Save->bSthanBowed == bBowed) return;
	Save->bSthanBowed = bBowed;
	if (!bWrite) return;
	const bool bOk = UGameplayStatics::SaveGameToSlot(Save, SlotPart1(), 0);
	UE_LOG(LogLastGod, Log, TEXT("Save: the sthan's bow %s"), bOk ? TEXT("written") : TEXT("FAILED"));
}

void ULGSaveSubsystem::GiveSecondLives(int32 Lives, bool bWrite)
{
	if (!Save || Save->MandirSecondLives == Lives) return;
	Save->MandirSecondLives = Lives;
	if (!bWrite) return;
	const bool bOk = UGameplayStatics::SaveGameToSlot(Save, SlotPart1(), 0);
	UE_LOG(LogLastGod, Log, TEXT("Save: %d second life %s"), Lives, bOk ? TEXT("written") : TEXT("FAILED"));
}

void ULGSaveSubsystem::KeepDrumback(const FString& Text)
{
	if (!Save || Save->Drumback == Text || !LGCore::Drumback::KeptAt(Save->Chapter, TCHAR_TO_UTF8(*Save->Checkpoint))) return;
	Save->Drumback = Text;
	const bool bOk = UGameplayStatics::SaveGameToSlot(Save, SlotPart1(), 0);
	UE_LOG(LogLastGod, Log, TEXT("Save: the war-beast's yard (falls, gate down, guards on foot) %s %s"), *Text, bOk ? TEXT("written") : TEXT("FAILED"));
}

void ULGSaveSubsystem::KeepWreckmaw(int32 StillTied)
{
	if (!Save || Save->Wreckmaw == StillTied || !LGCore::Wreckmaw::KeptAt(Save->Chapter, TCHAR_TO_UTF8(*Save->Checkpoint))) return;
	Save->Wreckmaw = StillTied;
	const bool bOk = UGameplayStatics::SaveGameToSlot(Save, SlotPart1(), 0);
	UE_LOG(LogLastGod, Log, TEXT("Save: %d boats still tied to the Wreckmaw %s"), StillTied, bOk ? TEXT("written") : TEXT("FAILED"));
}

bool ULGSaveSubsystem::TakeSecondLife(bool bWrite)
{
	if (!Save || !LGCore::Mandir::UseSecondLife(Save->MandirSecondLives)) return false;
	if (bWrite)
	{
		const bool bOk = UGameplayStatics::SaveGameToSlot(Save, SlotPart1(), 0);
		UE_LOG(LogLastGod, Log, TEXT("Save: the second life spent %s"), bOk ? TEXT("written") : TEXT("FAILED"));
	}
	return true;
}

void ULGSaveSubsystem::MarkDarshanAttempted(bool bWrite)
{
	bDarshanAttemptedThisLaunch = true;
	if (!Save || Save->bDarshanAttempted) return;
	Save->bDarshanAttempted = true;
	Save->DarshanAttemptVersion = LGCore::Darshan::AttemptVersionNow; // (this attempt is held if it never ends)
	if (!bWrite) return;
	// (written before the film opens: a crash or a freeze in it cannot lose the mark)
	const bool bOk = UGameplayStatics::SaveGameToSlot(Save, SlotPart1(), 0);
	UE_LOG(LogLastGod, Log, TEXT("Save: the shrine's darshan attempted %s"), bOk ? TEXT("written") : TEXT("FAILED"));
}

LGCore::Difficulty::EMode ULGSaveSubsystem::Difficulty(const UObject* WorldContext)
{
	static const int32 Cmd = []
	{
		FString V;
		if (!FParse::Value(LGLaunch::Line(), TEXT("devDifficulty="), V)) return -1;
		// (story | warrior | godslayer, or 0 | 1 | 2; anything else plays Story, as an unknown word always did)
		const int32 N = LGCore::Difficulty::FromName(TCHAR_TO_UTF8(*V));
		return N >= 0 ? N : 0;
	}();
	if (Cmd >= 0) return LGCore::Difficulty::FromSave(Cmd);
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	const UGameInstance* GI = W ? W->GetGameInstance() : nullptr;
	const ULGSaveSubsystem* S = GI ? GI->GetSubsystem<ULGSaveSubsystem>() : nullptr;
	return LGCore::Difficulty::FromSave(S && S->Settings ? S->Settings->Difficulty : 0);
}

void ULGSaveSubsystem::SetDifficulty(LGCore::Difficulty::EMode Mode)
{
	if (!Settings) return;
	Settings->Difficulty = LGCore::Difficulty::ToSave(Mode);
	Settings->bDifficultyAsked = true;
	Settings->bDifficultyChosen = true; // (not by the first start, which takes it back: ULGMenuWidget::QuickStartFirstLaunch)
	SaveSettings();
	UE_LOG(LogLastGod, Log, TEXT("Settings: difficulty %s"), UTF8_TO_TCHAR(LGCore::Difficulty::Name(Mode)));
}

bool ULGSaveSubsystem::DifficultyChosen(const UObject* WorldContext)
{
#if !UE_BUILD_SHIPPING
	static const int32 Cmd = [] { int32 V = -1; return FParse::Value(LGLaunch::Line(), TEXT("devChose="), V) ? V : -1; }();
	if (Cmd >= 0) return Cmd != 0;
#endif
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	const UGameInstance* GI = W ? W->GetGameInstance() : nullptr;
	const ULGSaveSubsystem* S = GI ? GI->GetSubsystem<ULGSaveSubsystem>() : nullptr;
	return S && S->Settings && S->Settings->bDifficultyChosen;
}

bool ULGSaveSubsystem::IsPuzzleSolved(const FString& Id) const
{
	return Save && Save->PuzzleVersion >= LGCore::PuzzleSave::Version && Save->Solved.Contains(Id);
}

void ULGSaveSubsystem::Restore(ULGProgressSubsystem* Progress) const
{
	if (!Save || !Progress) return;
	Progress->Sap = Save->Sap;
	for (int32 I = 0; I < 3; ++I)
	{
		Progress->Fragments[I] = Save->Fragments.IsValidIndex(I) ? Save->Fragments[I] : 0;
		Progress->Segments[I] = Save->Segments.IsValidIndex(I) ? Save->Segments[I] : 0;
	}
	Progress->Levels = Save->Levels;
	// a save no checkpoint has written yet (New Game, Chapter Select on a fresh install) has no lock list of
	// its own: the starting locks stand (its empty list read as "every move unlocked")
	if (LGCore::CarriesLockList(Save->Locked.Num(), Save->Levels.Num(), Save->Sap)) Progress->SetLocked(TSet<FString>(Save->Locked));
}

void ULGSaveSubsystem::SaveSettings()
{
	// Automated play may change difficulty or performance preferences in memory.
	// Keep the player's settings intact, just as progress uses the separate bot slot.
	if (IsBotRun()) return;
	if (LGDarshanTestLoop::Active()) return;
	if (Settings) UGameplayStatics::SaveGameToSlot(Settings, SlotSettings, 0);
}

// 1 on the phones whose device profile allows 60 fps (Android_High / Android_Epic set it), 0 on every
// other Android tier; 1 where no profile sets it (iOS, a desktop)
// 1.0.36 r49: the highest quality and effects level a Graphics preset may set on this device (set per device profile: 1 on
// the low-end profiles; LGCore::Preset::Of(P, MaxQuality))
static TAutoConsoleVariable<int32> CVarPresetMaxQuality(TEXT("lg.QualityCap"), 3, TEXT("the highest scalability level a Graphics preset sets on this device (set per device profile)"), ECVF_Default);
static TAutoConsoleVariable<int32> CVarAllow60(TEXT("lg.Allow60"), 1, TEXT("1: Settings > Graphics offers 60 fps (set per device profile)"), ECVF_Default);

// 60 until the player picks; the others that offer it, the iPads, start at 30
static TAutoConsoleVariable<int32> CVarDefault60(TEXT("lg.Default60"), 0, TEXT("1: 60 fps until the player picks a frame rate (set per device profile)"), ECVF_Default);

bool ULGSaveSubsystem::Allow60()
{
	return CVarAllow60.GetValueOnGameThread() != 0;
}

bool ULGSaveSubsystem::Default60()
{
	return CVarDefault60.GetValueOnGameThread() != 0;
}

TArray<int32> ULGSaveSubsystem::DisplayHz()
{
	static TArray<int32> Hz;
	if (Hz.Num() == 0)
	{
#if PLATFORM_ANDROID
		Hz = FAndroidMisc::GetSupportedNativeDisplayRefreshRates();
#elif PLATFORM_IOS
		// (what the engine's pacer reaches, not what the screen could show: it ends at 60 while bEnableDynamicMaxFPS is
		// off. A ProMotion iPhone was offered 90 and 120, ran them at 60, and LGCore/LGPace.h counted every frame as late)
		const int32 Max = static_cast<int32>(FPlatformRHIFramePacer::GetMaxRefreshRate());
		Hz = Max >= 120 ? TArray<int32>{ 60, 90, 120 } : TArray<int32>{ FMath::Max(Max, 60) };
#else
		Hz = { 60 };
#endif
		if (Hz.Num() == 0) Hz = { 60 };
	}
	return Hz;
}

std::vector<int> ULGSaveSubsystem::FrameChoices()
{
	std::vector<int> Hz;
	for (int32 H : DisplayHz()) Hz.push_back(H);
	return LGCore::Graphics::FrameChoices(Allow60(), Hz);
}

int32 ULGSaveSubsystem::FrameRateOf(const ULGSettingsSave* Set)
{
	return LGCore::Graphics::EffectiveFrameRate(Set ? Set->FrameRate : 30, Set && Set->bFrameRateChosen, Default60(), FrameChoices());
}

void ULGSaveSubsystem::ApplyFrameRate(UGameUserSettings* S, int32 Rate)
{
#if PLATFORM_ANDROID || PLATFORM_IOS
	if (S) S->SetFrameRateLimit(static_cast<float>(Rate));
	// the display paced at that rate (a 90 / 120 Hz screen runs a 90 / 120 mode; 30 on a 90 Hz screen is every third refresh)
	static int32 Paced = 0;
	if (Paced != Rate && FPlatformRHIFramePacer::SupportsFramePace(Rate)) { FPlatformRHIFramePacer::SetFramePace(Rate); Paced = Rate; }
#else
	(void)S; (void)Rate;
#endif
}

// ---- the Graphics preset (LGCore/LGGraphicsPreset.h)
namespace
{
	// (Saved/, not Saved/SaveGames/: Auto Backup takes only SaveGames, Build/Android/res/xml/lg_backup_rules.xml)
	FString PresetFile() { return FPaths::ProjectSavedDir() / TEXT("GraphicsPreset.txt"); }
	int32 GPresetCache = -2; // -2: not read yet
}

std::string ULGSaveSubsystem::ReadChoice()
{
	FString Text;
	return FFileHelper::LoadFileToString(Text, *PresetFile()) ? std::string(TCHAR_TO_UTF8(*Text)) : std::string();
}

bool ULGSaveSubsystem::WriteChoice(const std::string& Text)
{
	const FString Path = PresetFile(), Side = Path + TEXT(".tmp");
	// (the platform's own move, a rename that takes the old file's place in one step: IFileManager::Move deletes the old one first)
	IPlatformFile& Disk = FPlatformFileManager::Get().GetPlatformFile();
	bool bWritten = FFileHelper::SaveStringToFile(FString(UTF8_TO_TCHAR(Text.c_str())), *Side);
#if PLATFORM_WINDOWS // (whose move refuses where a file stands)
	if (bWritten) Disk.DeleteFile(*Path);
#endif
	bWritten = bWritten && Disk.MoveFile(*Path, *Side);
	if (!bWritten) Disk.DeleteFile(*Side);
#if PLATFORM_IOS
	if (bWritten) LGApple::ExcludeFromBackup(Path);
#endif
	return bWritten;
}

LGCore::Preset::FPhone ULGSaveSubsystem::PresetPhone()
{
	LGCore::Preset::FPhone Phone;
	Phone.Cap = FMath::Clamp(CVarPresetMaxQuality.GetValueOnGameThread(), 0, 3);
	Phone.bTextures = LGPacks::HDCapable();
	return Phone;
}

int32 ULGSaveSubsystem::LevelCeiling() const
{
	return Settings && Settings->GraphicsPreset >= 0 ? PresetPhone().Cap : 3;
}

// a saved HD that the cap held to Balanced's picture is given to him by the version that lifts the cap
void ULGSaveSubsystem::RegrantPreset()
{
	namespace P = LGCore::Preset;
	const P::EPreset InFile = P::Clamp(SavedPreset());
	const int32 Cap = PresetPhone().Cap;
	// (first: a file that is there and says nothing. The settings slot knows, and no player is asked again before his game)
	if (const P::EPreset Slot = P::FromDisk(InFile, FPaths::FileExists(PresetFile()), Settings ? Settings->GraphicsPreset : P::None); Slot != InFile)
	{
		GPresetCache = Slot;
		const bool bWritten = WriteChoice(P::FileText(Slot, Cap));
		UE_LOG(LogLastGod, Log, TEXT("Graphics: the choice file says nothing: %s from the settings%s"), UTF8_TO_TCHAR(P::Name(Slot)), bWritten ? TEXT("") : TEXT(", the file could not be written"));
		return;
	}
	const P::EPreset Saved = InFile;
	const std::string Text = ReadChoice();
	if (!Settings || Saved == P::None || Text.empty()) return;
	const P::ERegrant Do = P::Regrant(Saved, P::ParseCap(Text), Cap, Settings->Quality, Settings->bQualityAuto, Settings->ResolutionScale, Settings->EffectsLevel);
	if (Do == P::ERegrant::Nothing) return;
	if (Do == P::ERegrant::Raise)
	{
		const P::FSpec S = P::Of(Saved, Cap);
		Settings->Quality = S.Overall;
		Settings->ResolutionScale = S.Resolution;
		Settings->EffectsLevel = S.Effects;
		SaveSettings();
		UE_LOG(LogLastGod, Log, TEXT("Graphics: this version lifts the cap to %d: %s now at quality %d, resolution %d%%, effects %d"), Cap, UTF8_TO_TCHAR(P::Name(Saved)), S.Overall, S.Resolution, S.Effects);
	}
	WriteChoice(P::WithCap(Text, Cap));
}

int32 ULGSaveSubsystem::SavedPreset()
{
	if (GPresetCache == -2) GPresetCache = int32(LGCore::Preset::ParseFile(ReadChoice()));
	return GPresetCache;
}

void ULGSaveSubsystem::ApplyPreset(int32 Preset, UWorld* World)
{
	namespace P = LGCore::Preset;
	const P::EPreset Pick = P::Clamp(Preset);
	if (Pick == P::None || !Settings) return;
	const int32 Cap = CVarPresetMaxQuality.GetValueOnGameThread();
	const P::FSpec S = P::Of(Pick, Cap);
	// the rows of Settings > Graphics it stands for (the shadows follow Quality in ULGPerfSubsystem::ApplyStep)
	Settings->bQualityAuto = false;
	Settings->Quality = S.Overall;
	Settings->ResolutionScale = S.Resolution;
	Settings->EffectsLevel = S.Effects;
	// (a preset leaves the frame rate alone: Settings > Graphics > Frame rate is the player's own)
	Settings->GraphicsPreset = Pick;
	// (the preset's own HD prompt replaces GAP 7's one-time "HD textures are downloading" notice)
	Settings->bHDNoticeSeen = true;
	LGPacks::SetHDUserOn(S.bHDTextures);
	const bool bWritten = WriteChoice(P::FileText(Pick, FMath::Clamp(Cap, 0, 3)));
	GPresetCache = Pick;
	SaveSettings();
	ApplySettings(World);
	// the first-launch Graphics page is chosen over the loaded village, after the loading gate warmed the foes' bodies
	// at the default preset; the new preset's scalability asks for other pipelines, compiled when the foes first came
	// into view. Warm them again, a tick after the new settings are live, so they compile in the background before the
	// practice
	if (World)
		World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(World, [World]()
		{
			if (ALGGameMode* Mode = World->GetAuthGameMode<ALGGameMode>()) Mode->WarmFoeBodiesUnderGate();
		}));
	UE_LOG(LogLastGod, Log, TEXT("Graphics: preset %s (quality %d, resolution %d%%, effects %d, %d fps, HD textures %s)%s"), UTF8_TO_TCHAR(P::Name(Pick)), S.Overall, S.Resolution,
		S.Effects, S.Fps, S.bHDTextures ? TEXT("on") : TEXT("off"), bWritten ? TEXT("") : TEXT(", the choice file could not be written"));
}

bool ULGSaveSubsystem::PresetIsCustom() const
{
	const int32 P = SavedPreset();
	if (P < 0 || !Settings) return false;
	return LGCore::Preset::IsCustom(LGCore::Preset::Clamp(P), Settings->Quality, Settings->bQualityAuto, Settings->ResolutionScale, Settings->EffectsLevel,
		LGPacks::HDUserOn(), PresetPhone());
}

void ULGSaveSubsystem::ApplySettings(UWorld* World) const
{
	if (!Settings) return;
	if (UGameUserSettings* S = GEngine ? GEngine->GetGameUserSettings() : nullptr)
	{
		// (a preset's level is held to this device's cap, lg.QualityCap, a save from before the cap too)
		const int32 Q = FMath::Clamp(Settings->Quality, 0, 3);
		S->SetOverallScalabilityLevel(Settings->bQualityAuto ? DeviceQuality : Settings->GraphicsPreset >= 0 ? FMath::Min(Q, FMath::Clamp(CVarPresetMaxQuality.GetValueOnGameThread(), 0, 3)) : Q);
#if PLATFORM_ANDROID || PLATFORM_IOS
		// the phone's 30 fps. The user settings' frame limit (none by default) replaces the device profile's
		// t.MaxFPS every time they are applied, so the limit is set here as well; round 24: or 60 when the player asks
		// (60 only where the device profile allows it, LGCore::Graphics::FrameCap)
		// (30 / 60 / 90 / 120, the player's own pick or the device's default, apart from the presets)
		ApplyFrameRate(S, FrameRateOf(Settings));
#endif
		// quality only: ApplySettings also re-applies the window mode, and on macOS switching to
		// fullscreen during BeginPlay can wait forever on the Space transition (black window, hang)
		S->ApplyNonResolutionSettings();
		S->SaveSettings();
	}
	if (World)
		if (FAudioDeviceHandle Audio = World->GetAudioDevice())
			Audio->SetTransientPrimaryVolume(FMath::Clamp(Settings->Volume, 0.f, 1.f) * LGAudio::MixGain());
	if (ULGMusicSubsystem* M = GetGameInstance()->GetSubsystem<ULGMusicSubsystem>()) M->SetVolume(Settings->Music);
	LGAudio::SetVolumes(Settings->Effects, Settings->VoiceLevel);
	// the frame-rate governor's own steps go back on top of the level just applied
	if (ULGPerfSubsystem* Perf = GetGameInstance()->GetSubsystem<ULGPerfSubsystem>()) Perf->Reapply();
}

FString ULGSaveSubsystem::MapOfChapter(int32 Chapter)
{
	// Chapter II opens in the ruins of Ashen Pass at dawn (the village map, its second part), then the Rimegorge
	switch (Chapter)
	{
	case 2: return TEXT("/Game/Maps/L_Chapter1_Village");
	case 3: return TEXT("/Game/Maps/L_Chapter3_Cinderwood");
	case 4: return TEXT("/Game/Maps/L_Chapter4_Stormteeth");
	case 5: return TEXT("/Game/Maps/L_Chapter5_Kessa");
	case 6: return TEXT("/Game/Maps/L_Chapter6_Undernight");
	case 7: return TEXT("/Game/Maps/L_Chapter7_LongHall");
	case 8: return TEXT("/Game/Maps/L_Chapter8_Hallowmount");
	case 9: return TEXT("/Game/Maps/L_Chapter9_Starwound");
	case 10: return TEXT("/Game/Maps/L_Chapter1_Village");
	case 11: return TEXT("/Game/Maps/L_Chapter1_Village");
	// Book Two, Chapter II: the Rimegorge's lake, Glasswater (in the first download, as part 2's map)
	case 12: return TEXT("/Game/Maps/L_Chapter2_Rimegorge");
	// Book Two, Chapter III: the coast stands on ground of its own on the same map, far south of the lake (z 446 to 614)
	case 13: return TEXT("/Game/Maps/L_Chapter2_Rimegorge");
	default: return TEXT("/Game/Maps/L_Chapter1_Village");
	}
}

void ULGSaveSubsystem::OpenChapter(UObject* WorldContext, int32 Chapter, const FString& Checkpoint)
{
	// a part that cannot be played here (LGCore::Shop::CanPlay) ends at the closing card. Every way in passes here: the
	// end of a part, Continue, Chapter Select. (Checked before chapter_reached: a part not opened is not reached)
	if (!LGShopRuntime::CanPlay(Chapter))
	{
		const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
		const APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
		const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
		ULGMenuWidget* Menu = Hud ? Hud->GetMenus() : nullptr;
		UE_LOG(LogLastGod, Log, TEXT("Open chapter %d: not in this build, the closing card instead"), Chapter);
		if (Menu) { Menu->OpenPaywallFor(Chapter, Checkpoint, true); return; }
		// (no menu to show it on: the title screen)
		UGameplayStatics::OpenLevel(WorldContext, FName(TEXT("/Game/Maps/L_Chapter1_Village")), true, TEXT("devMenu=1"));
		return;
	}
	PendingChapter = Chapter;
	PendingCheckpoint = Checkpoint;
	bPendingRestore = true;
	// chapter_reached, the first time this install opens the part (Book One 1..10 free, Book Two 11.. paid)
	LGEventsRuntime::ChapterReached(Chapter);
	FString Map = MapOfChapter(Chapter);
	// a Chapter II checkpoint past the dawn ruins lives on the gorge map
	if (Chapter == 2 && !Checkpoint.IsEmpty() && !Checkpoint.StartsWith(TEXT("dawn"))) Map = TEXT("/Game/Maps/L_Chapter2_Rimegorge");
	UE_LOG(LogLastGod, Log, TEXT("Open chapter %d at '%s' (%s)"), Chapter, *Checkpoint, *Map);
	const FString Options = FString::Printf(TEXT("devChapter=%d?devCheckpoint=%s"), Chapter, *Checkpoint);
	// chapter maps 2-9 come in Play packs. while the pack downloads, or when it cannot (offline, no space,
	// failed), the gate (a menu page, so the village behind the title or the chapter's end cannot be played) shows the
	// reason, with Retry and Back once it is blocked; the map opens by itself the moment the pack is in
	FString Line;
	// the warp carries the player into the chapter (it plays on over the next map's first moment)
	if (LGPacks::PrepareMap(Map, Line)) { LGWarp::PlayOnNextMap(LGCore::Warp::ChapterSeconds, LGCore::Warp::ChapterBackdrop); UGameplayStatics::OpenLevel(WorldContext, FName(*Map), true, Options); return; }
	TWeakObjectPtr<UObject> Ctx(WorldContext);
	auto MenuOf = [](const UObject* C) -> ULGMenuWidget*
	{
		const UWorld* W = C ? C->GetWorld() : nullptr;
		const APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
		const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
		return Hud ? Hud->GetMenus() : nullptr;
	};
	auto Show = [Ctx](const FString& L)
	{
		if (UWorld* W = Ctx.IsValid() ? Ctx->GetWorld() : nullptr)
			if (ULGProgressSubsystem* P = W->GetSubsystem<ULGProgressSubsystem>())
				if (!L.IsEmpty()) P->Toast(L, ULGProgressSubsystem::Amber, 1.2f);
	};
	if (ULGMenuWidget* Menu = MenuOf(WorldContext)) Menu->OpenGate(Map, Line, LGPacks::BlockOf(Map));
	else Show(Line);
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Ctx, Map, Options, Show, MenuOf](float) mutable
	{
		if (!Ctx.IsValid()) return false;
		ULGMenuWidget* Menu = MenuOf(Ctx.Get());
		// (Back on the gate: the player left; the poll stops)
		if (Menu && !Menu->IsGateFor(Map)) return false;
		FString L;
		if (LGPacks::PrepareMap(Map, L))
		{
			if (Menu) Menu->Close();
			UGameplayStatics::OpenLevel(Ctx.Get(), FName(*Map), true, Options);
			return false;
		}
		const int32 Block = LGPacks::BlockOf(Map);
		if (Menu) { Menu->UpdateGate(L, Block); return true; }
		Show(L);
		return Block == 0;
	}), 1.0f);
}
