// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// iOS: App Store calls (LGApple.mm). Declared on every platform, defined only for iOS; callers guard with PLATFORM_IOS.
#pragma once

#include "CoreMinimal.h"

#if PLATFORM_IOS
namespace LGApple
{
	void RequestReview();
	// a line in the device log (os_log, public), for the usage events' counts and HTTP status: never an id
	void DeviceLog(const FString& Line);
	FString InstalledVersion();
	FString SystemVersion();
	void OpenAppStore();
	// keeps the app running in the background for a few seconds (the usage events' session end goes out)
	void HoldBackgroundTime(double Seconds);
	// the story reminder (LGReminderRuntime.cpp; rules in LGCore/LGReminder.h): one UNUserNotificationCenter request with a
	// fixed identifier (a new one replaces the one pending), the permission's state as iOS last answered it
	// (LGCore::Reminder::EPermission; asked again by ReminderRefresh) and its one-time question
	void ReminderSchedule(double DelaySeconds, const FString& Title, const FString& Body);
	void ReminderCancel();
	void ReminderRefresh();
	int32 ReminderPermission();
	void ReminderAsk();
	// a file the device's iCloud / computer backups must leave out (Saved/GraphicsPreset.txt: a reinstall asks again)
	void ExcludeFromBackup(const FString& Path);
	bool IsSandboxReceipt();
	// the player record: "iPhone17,3", and when the app's data folder was made (unix seconds, 0 unknown)
	FString DeviceModel();
	int64 InstallDate();
	// (LG_IOS_GAMECENTER): Game Center sign-in and GameKit saved games (answers go to LGAccountRuntime::Note*)
	void GameCenterSignIn(bool bInteractive);
	// the identity signature for the player record (fetchItemsForIdentityVerificationSignature) -> LGAccountRuntime::NoteAuth
	void GameCenterIdentity();
	void CloudLoad();
	void CloudSave(const TArray<uint8>& Bytes, const FString& Description);
}
#endif
