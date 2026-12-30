// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGReminderRuntime.h"
#include "LGCore/LGReminder.h"
#include "LGGameMode.h"
#include "LGHUD.h"
#include "LGMenu.h"
#include "LGReview.h"
#include "LGSave.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/CoreDelegates.h"
#include "Misc/DateTime.h"
#if PLATFORM_ANDROID
#include "Android/AndroidApplication.h"
#include "Android/AndroidJNI.h"
#include <android/log.h>
#define LG_REMINDER_LOG(Fmt, ...) __android_log_print(ANDROID_LOG_INFO, "LastGod", "%s", TCHAR_TO_UTF8(*FString::Printf(Fmt, ##__VA_ARGS__)))
#elif PLATFORM_IOS
#include "LGApple.h"
#define LG_REMINDER_LOG(Fmt, ...) LGApple::DeviceLog(FString::Printf(Fmt, ##__VA_ARGS__))
#else
#define LG_REMINDER_LOG(Fmt, ...) UE_LOG(LogTemp, Log, Fmt, ##__VA_ARGS__)
#endif

// 0 (DefaultEngine.ini [SystemSettings] or a device profile) switches all of it off again
static TAutoConsoleVariable<int32> CVarReminder(TEXT("lg.Reminder"), 1,
	TEXT("1.0.45: the story reminder (one local notification about 20 h after a session that ended mid-chapter; the Settings row; the OS permission's ask). 0: none of it"));

namespace LGReminder
{
	using LGCore::Reminder;
	static const TCHAR* Section = TEXT("LastGod.Reminder");
	static bool GInit = false, GOn = true, GAutomated = false;
	static bool GAsked = false; // the phone's question was put once on this install (kept in the settings ini)
	static double GPlayed = 0.0, GTitleFor = 0.0;
	static int32 GPart = 0, GLaunch = 0;
	static FString GCheckpoint;
	static int32 GPermission = Reminder::Unknown;
	static double GPermissionAt = -1.0e9;

	static int32 GetInt(const TCHAR* Key)
	{
		int32 V = 0;
		GConfig->GetInt(Section, Key, V, GGameUserSettingsIni);
		return V;
	}

	static void SetInt(const TCHAR* Key, int32 V)
	{
		GConfig->SetInt(Section, Key, V, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}

	bool Supported()
	{
		return (PLATFORM_ANDROID || PLATFORM_IOS) && CVarReminder.GetValueOnGameThread() != 0;
	}

	int32 Permission()
	{
		if (!Supported()) return Reminder::Unknown;
#if PLATFORM_ANDROID
		// (a JNI call; the Settings page reads it as it draws, so once a second at most)
		const double Now = FPlatformTime::Seconds();
		if (Now - GPermissionAt >= 1.0)
		{
			GPermissionAt = Now;
			if (JNIEnv* Env = FAndroidApplication::GetJavaEnv())
			{
				static jmethodID M = FJavaWrapper::FindMethod(Env, FJavaWrapper::GameActivityClassID, "AndroidThunkJava_LGReminderPermission", "()I", false);
				if (M) GPermission = FJavaWrapper::CallIntMethod(Env, FJavaWrapper::GameActivityThis, M);
			}
		}
		return Reminder::Known(GPermission, GAsked);
#elif PLATFORM_IOS
		// (iOS answers asynchronously: the last answer, asked again at launch, on return and after the ask)
		return Reminder::Known(LGApple::ReminderPermission(), GAsked);
#else
		return Reminder::Unknown;
#endif
	}

	static void Refresh()
	{
		GPermissionAt = -1.0e9;
#if PLATFORM_IOS
		LGApple::ReminderRefresh();
#endif
	}

	static void Cancel(const TCHAR* Why)
	{
#if PLATFORM_ANDROID
		if (JNIEnv* Env = FAndroidApplication::GetJavaEnv())
		{
			static jmethodID M = FJavaWrapper::FindMethod(Env, FJavaWrapper::GameActivityClassID, "AndroidThunkJava_LGReminderCancel", "()V", false);
			if (M) FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, M);
		}
#elif PLATFORM_IOS
		LGApple::ReminderCancel();
#endif
		LG_REMINDER_LOG(TEXT("LGReminder: cancelled (%s)"), Why);
	}

	static bool Schedule(int32 DelaySeconds, const FString& Title, const FString& Body)
	{
#if PLATFORM_ANDROID
		if (JNIEnv* Env = FAndroidApplication::GetJavaEnv())
		{
			static jmethodID M = FJavaWrapper::FindMethod(Env, FJavaWrapper::GameActivityClassID, "AndroidThunkJava_LGReminderSchedule", "(JLjava/lang/String;Ljava/lang/String;)Z", false);
			if (!M) return false;
			auto JTitle = FJavaHelper::ToJavaString(Env, Title);
			auto JBody = FJavaHelper::ToJavaString(Env, Body);
			return FJavaWrapper::CallBooleanMethod(Env, FJavaWrapper::GameActivityThis, M, static_cast<jlong>(DelaySeconds), *JTitle, *JBody);
		}
		return false;
#elif PLATFORM_IOS
		LGApple::ReminderSchedule(static_cast<double>(DelaySeconds), Title, Body);
		return true;
#else
		return false;
#endif
	}

	static void Ask(const TCHAR* Why)
	{
		GAsked = true;
		SetInt(TEXT("Asked"), 1);
		LG_REMINDER_LOG(TEXT("LGReminder: asking for the notification permission (%s, launch %d)"), Why, GLaunch);
#if PLATFORM_ANDROID
		if (JNIEnv* Env = FAndroidApplication::GetJavaEnv())
		{
			static jmethodID M = FJavaWrapper::FindMethod(Env, FJavaWrapper::GameActivityClassID, "AndroidThunkJava_LGReminderAsk", "()V", false);
			if (M) FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, M);
		}
#elif PLATFORM_IOS
		LGApple::ReminderAsk();
#endif
		GPermissionAt = -1.0e9;
	}

	// the session's end: background (a phone's home button, a call, the app switcher) or quit
	static void SessionEnded(const TCHAR* How)
	{
		if (!GInit || !Supported()) return;
		const std::string Cp = TCHAR_TO_UTF8(*GCheckpoint);
		const int32 Perm = Permission();
		if (!Reminder::Due(GOn, true, GAutomated, static_cast<int>(GPlayed), GPart, Cp, Perm))
		{
			LG_REMINDER_LOG(TEXT("LGReminder: none at this end (%s: %s, part %d at %s, %.0f s played, permission %d)"), How, GOn ? TEXT("on") : TEXT("off"), GPart, *GCheckpoint, GPlayed, Perm);
			return;
		}
		const FDateTime Local = FDateTime::Now();
		const int32 Delay = Reminder::DelayFrom(Local.GetHour() * 3600 + Local.GetMinute() * 60 + Local.GetSecond());
		const FString Body = UTF8_TO_TCHAR(Reminder::Body(GPart, Cp).c_str());
		const bool bOk = Schedule(Delay, UTF8_TO_TCHAR(Reminder::Title), Body);
		LG_REMINDER_LOG(TEXT("LGReminder: %s in %d s (%.1f h, %s): %s"), bOk ? TEXT("scheduled") : TEXT("NOT scheduled"), Delay, Delay / 3600.0, How, *Body);
	}

	void Init(bool bOn, bool bAutomatedRun)
	{
		if (GInit) return;
		GInit = true;
		GOn = bOn;
		GAutomated = bAutomatedRun;
#if PLATFORM_ANDROID || PLATFORM_IOS
		if (CVarReminder.GetValueOnGameThread() == 0) { Cancel(TEXT("the game opened; the reminder is switched off")); return; }
#endif
		if (!Supported()) return;
		GAsked = GetInt(TEXT("Asked")) != 0;
		if (!GAutomated)
		{
			GLaunch = GetInt(TEXT("Launches")) + 1;
			SetInt(TEXT("Launches"), GLaunch);
		}
		// the game is open: the one pending goes (and one already shown leaves the shade)
		Cancel(TEXT("the game opened"));
		Refresh();
		FCoreDelegates::ApplicationWillEnterBackgroundDelegate.AddLambda([] { SessionEnded(TEXT("background")); });
		FCoreDelegates::ApplicationHasEnteredForegroundDelegate.AddLambda([] { if (Supported()) { Cancel(TEXT("the game is back")); Refresh(); } });
		FCoreDelegates::GetApplicationWillTerminateDelegate().AddLambda([] { SessionEnded(TEXT("quit")); });
		LG_REMINDER_LOG(TEXT("LGReminder: %s (launch %d%s)"), GOn ? TEXT("on") : TEXT("off in Settings"), GLaunch, GAutomated ? TEXT(", a bot's run: never scheduled") : TEXT(""));
	}

	void SetEnabled(bool bOn)
	{
		GOn = bOn;
		if (!Supported() || GAutomated) return;
		LG_REMINDER_LOG(TEXT("LGReminder: switched %s in Settings"), bOn ? TEXT("on") : TEXT("off"));
		if (!bOn) { Cancel(TEXT("switched off")); return; }
		// the phone's own question now, if it was never put (Permission says Refused after it)
		if (Permission() == Reminder::NotAsked) Ask(TEXT("switched on in Settings"));
	}

	void Tick(ALGGameMode* Mode)
	{
		if (!GInit || !Mode || !Supported()) return;
		UWorld* World = Mode->GetWorld();
		if (!World) return;
		// where the save stands (a checkpoint, a New Game and Chapter Select all move it)
		const UGameInstance* GI = Mode->GetGameInstance();
		const ULGSaveSubsystem* Saves = GI ? GI->GetSubsystem<ULGSaveSubsystem>() : nullptr;
		const ULGSaveGame* Save = Saves ? Saves->GetSave() : nullptr;
		GPart = Save ? Save->Chapter : 0;
		GCheckpoint = Save ? Save->Checkpoint : FString();
		if (Mode->IsAutomated()) { GAutomated = true; return; }
		if (!Mode->IsMenuBackdrop() && !World->IsPaused()) GPlayed += FMath::Min(FApp::GetDeltaTime(), 0.25);
		// the phone's question, on the title screen's own page and nowhere else (it waited for a calm moment in play,
		// and a fight that began as it came up had it over its first blow), never on top of the store's card
		if (GAutomated || GAsked || !GOn || !Mode->IsMenuBackdrop()) { GTitleFor = 0.0; return; }
		const APlayerController* PC = UGameplayStatics::GetPlayerController(Mode, 0);
		const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
		const ULGMenuWidget* Menu = Hud ? Hud->GetMenus() : nullptr;
		const bool bPage = Menu && Menu->GetPage() == ELGMenuPage::Main, bLoading = !Hud || Hud->IsLoadingGateUp();
		GTitleFor = bPage && !bLoading ? GTitleFor + FMath::Min(FApp::GetDeltaTime(), 0.25) : 0.0;
		if (!Reminder::AskHere(true, bPage, bLoading, GTitleFor)) return;
		if (LGReview::IsPending() || LGReview::SecondsSinceAsk() < Reminder::AskAfterReviewSeconds) return;
		if (!Reminder::AskDue(GOn, GAsked, GLaunch, Save ? FMath::Max(Save->Reached, Save->Chapter) : 0, Permission())) return;
		Ask(TEXT("on the title screen"));
	}
}
