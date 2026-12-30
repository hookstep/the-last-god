// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGAutoPreset.h"
#include "LastGod.h"
#include "LGChapter.h"
#include "LGCharacter.h"
#include "LGCore/LGAutoPreset.h"
#include "LGCore/LGControlsWire.h"
#include "LGGameMode.h"
#include "LGGameplay.h"
#include "LGHUD.h"
#include "LGMenu.h"
#include "LGPacks.h"
#include "LGRuleName.h"
#include "LGSave.h"
#include "DeviceProfiles/DeviceProfile.h"
#include "DeviceProfiles/DeviceProfileManager.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMemory.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CoreDelegates.h"
#include "Misc/Paths.h"
#include "PipelineStateCache.h"
#include "ShaderPipelineCache.h"

namespace LGAutoPreset
{
	namespace AP = LGCore::AutoPreset;
	namespace P = LGCore::Preset;

	static AP::FWatch GWatch;
	static P::EPreset GSay = P::None; // the line still to be said (in the choice file as well: he may leave before)
	static double GCalm = 0.0, GPoll = 0.0;
	static bool GSpoilt = false;      // this window was not all play
	static int32 GBuilding = 0;

	// the choice file with another line in it, or without one; written only when that changes it
	// (ULGSaveSubsystem::ApplyPreset writes it whole at every pick, so a pick by hand takes the game's lines away)
	static void Rewrite(const std::string& Was, const std::string& Now)
	{
		if (Now != Was) ULGSaveSubsystem::WriteChoice(Now);
	}

	static ULGSaveSubsystem* SavesOf(const UWorld* World)
	{
		const UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
		return GI ? GI->GetSubsystem<ULGSaveSubsystem>() : nullptr;
	}

	static int32 MaxQuality()
	{
		const IConsoleVariable* Cap = IConsoleManager::Get().FindConsoleVariable(TEXT("lg.QualityCap"));
		return Cap ? Cap->GetInt() : 3;
	}

	static AP::FMoment MomentOf(const UWorld* World, bool bAskFight)
	{
		AP::FMoment M;
		const ALGGameMode* Mode = World ? World->GetAuthGameMode<ALGGameMode>() : nullptr;
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
		const ALGCharacter* Arin = PC ? Cast<ALGCharacter>(PC->GetPawn()) : nullptr;
		const ULGMenuWidget* Menus = Hud ? Hud->GetMenus() : nullptr;
		// (between two maps there is nothing to stand on yet: neither a loading card nor play)
		if (!Mode || !Hud || !Menus) { M.bOtherPage = true; return M; }
		M.bLoading = Hud->IsLoadingGateUp();
		M.bPausePage = Menus->GetPage() == ELGMenuPage::Pause;
		M.bOtherPage = !M.bPausePage && (Menus->IsOpen() || Mode->IsMenuBackdrop() || UGameplayStatics::IsGamePaused(World));
		// (a scene as the play HUD knows it, LGHUD.cpp: it hides the notices there, and the line would run out unread)
		const ALGChapterDirector* Tells = Mode->GetDirector();
		M.bScene = !Arin || Arin->IsCinematic() || Arin->IsFinisherScene() || (Tells && (Tells->InCutscene() || Tells->FullCardUp())) || (GEngine && GEngine->GameViewport && GEngine->GameViewport->bDisableWorldRendering);
		M.bFight = bAskFight && (Mode->AnyFoeAlive(2500.f) || ALGGameMode::GreatFightOn(World));
		return M;
	}

	void MarkOwn()
	{
		const std::string Text = ULGSaveSubsystem::ReadChoice();
		Rewrite(Text, AP::MarkOwn(Text));
	}

	static AP::FRows RowsOf(const ULGSettingsSave* Set)
	{
		AP::FRows R;
		R.Quality = Set->Quality;
		R.Resolution = Set->ResolutionScale;
		R.Effects = Set->EffectsLevel;
		R.bQualityAuto = Set->bQualityAuto;
		R.bAdaptive = Set->bAdaptive;
		R.bFrameRateChosen = Set->bFrameRateChosen;
		R.bHDTextures = LGPacks::HDUserOn();
		return R;
	}

	void TakeOldChoice(const ULGSettingsSave* Set)
	{
		const UDeviceProfile* Active = UDeviceProfileManager::Get().GetActiveProfile();
		if (!Set || !Active) return;
		const FString Saved = FPaths::ProjectSavedDir();
		// (GetStatData: on Android the engine's GetTimeStamp knows only the files of the package's own list, and none written since)
		const FDateTime Chosen = IFileManager::Get().GetStatData(*(Saved / TEXT("GraphicsPreset.txt"))).ModificationTime, HDOff = IFileManager::Get().GetStatData(*(Saved / TEXT("HDTextures.off"))).ModificationTime;
		AP::FOldChoice C;
		C.File = ULGSaveSubsystem::ReadChoice();
		C.Profile = LG::RuleWord(Active->GetFName());
		C.MemoryGB = static_cast<int>((FPlatformMemory::GetConstants().TotalPhysical + (512ull << 20)) >> 30); // (as LGMenu.cpp's RecommendedPreset)
		C.LagCards = Set->LagCardsShown;
		C.bNewPlayer = Set->HudLessons == LGCore::Wire::HudNewPlayer;
		// (a file that is not there has no time)
		C.bSameSecond = Chosen > FDateTime::MinValue() && HDOff > FDateTime::MinValue() && Chosen.ToUnixTimestamp() == HDOff.ToUnixTimestamp();
		C.Rows = RowsOf(Set);
		if (!AP::WasFirstStart(C, MaxQuality())) return;
		// (with the cap, as every file of this version has it: so this is asked of an old file only)
		Rewrite(C.File, P::WithCap(AP::MarkOwn(C.File), MaxQuality()));
		UE_LOG(LogLastGod, Log, TEXT("Graphics: the saved HD is an older version's first start's, not picked by hand: the game's own from here on"));
	}

	bool IsOwn(const UWorld* World)
	{
		const ULGSaveSubsystem* Saves = SavesOf(World);
		const ULGSettingsSave* Set = Saves ? Saves->GetSettings() : nullptr;
		if (!Set || !AP::IsOwn(ULGSaveSubsystem::ReadChoice())) return false;
		return !AP::TouchedByHand(P::Clamp(ULGSaveSubsystem::SavedPreset()), RowsOf(Set), MaxQuality());
	}

	void Asked()
	{
		const std::string Text = ULGSaveSubsystem::ReadChoice();
		Rewrite(Text, AP::TakeMark(AP::TakeSay(Text)));
	}

	void Window(double Seconds, double Fps, int32 Thermal)
	{
		AP::FWindow N;
		N.Seconds = Seconds;
		N.Fps = Fps;
		N.Thermal = Thermal;
		N.bPlay = !GSpoilt;
		N.Building = GBuilding;
		GSpoilt = false;
		GBuilding = 0;
		const bool bWas = GWatch.bDue;
		if (AP::Feed(GWatch, N) != bWas)
			UE_LOG(LogLastGod, Log, TEXT("Graphics: the game's own preset is %s (%d of the last %d windows slow, %.1f fps)"), GWatch.bDue ? TEXT("too heavy: one lower at the next loading or pause") : TEXT("well again"), AP::SlowIn(GWatch), GWatch.Seen, Fps);
	}

	void Tick(UWorld* World, double Dt)
	{
		if (GWatch.bDone && GSay == P::None) return;
		// (the foes are looked for only when it matters: this runs every frame, on the slowest phones)
		const AP::FMoment M = MomentOf(World, GWatch.bDue || GSay != P::None);
		if (M.bLoading || M.bPausePage || M.bOtherPage || M.bScene) GSpoilt = true;
		if ((GPoll -= Dt) <= 0.0)
		{
			GPoll = 0.5;
			if (FShaderPipelineCache::NumPrecompilesRemaining() + PipelineStateCache::NumActivePrecacheRequests() > 0) ++GBuilding;
		}
		if (GWatch.bDue && !GWatch.bDone && AP::MayStep(M))
		{
			// (read again now: he may have picked one since)
			ULGSaveSubsystem* Saves = SavesOf(World);
			const P::EPreset InUse = P::Clamp(ULGSaveSubsystem::SavedPreset()), To = AP::Next(InUse, IsOwn(World), MaxQuality());
			GWatch.bDue = false;
			GWatch.bDone = true;
			if (To == P::None || !Saves) return;
			// (behind the loading card the card warms the foes' bodies itself, at the new preset; in the pause they are warmed as
			// after a pick by hand)
			Saves->ApplyPreset(To, M.bLoading ? nullptr : World);
			// (a full disk left the old choice standing: nothing to add to that one)
			if (const std::string Text = ULGSaveSubsystem::ReadChoice(); P::ParseFile(Text) == To) Rewrite(Text, AP::MarkSay(AP::MarkOwn(Text)));
			GSay = To;
			GCalm = 0.0;
			UE_LOG(LogLastGod, Log, TEXT("Graphics: slow for a minute of play on %s, set to %s (%s)"), UTF8_TO_TCHAR(P::Name(InUse)), UTF8_TO_TCHAR(P::Name(To)), M.bLoading ? TEXT("loading") : TEXT("pause"));
			return;
		}
		if (GSay == P::None) return;
		GCalm = AP::MaySay(M) ? GCalm + Dt : 0.0;
		if (GCalm < AP::SayAfter) return;
		// (he has picked another meanwhile, in the same pause: there is nothing to tell him)
		if (P::Clamp(ULGSaveSubsystem::SavedPreset()) == GSay && IsOwn(World))
			if (ULGProgressSubsystem* Progress = World->GetSubsystem<ULGProgressSubsystem>())
				Progress->Toast(UTF8_TO_TCHAR(AP::Line(GSay).c_str()), ULGProgressSubsystem::Amber, static_cast<float>(AP::SayFor));
		GSay = P::None;
		const std::string Text = ULGSaveSubsystem::ReadChoice();
		Rewrite(Text, AP::TakeSay(Text));
	}

	void MapLoaded()
	{
		static bool bListens = false;
		if (!bListens)
		{
			bListens = true;
			FCoreDelegates::ApplicationHasEnteredForegroundDelegate.AddLambda([] { AP::Back(GWatch); GSpoilt = true; });
			// (the last start took the step and he left before play went on: he is told now)
			if (const std::string Text = ULGSaveSubsystem::ReadChoice(); AP::ToSay(Text)) GSay = P::ParseFile(Text);
		}
		AP::MapLoaded(GWatch);
		GSpoilt = true;
		GCalm = 0.0;
	}
}
