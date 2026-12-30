// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// iOS: the App Store side of LGReview and LGUpdate (Objective-C++, compiled for iOS only: 1.0.33 moved it into
// Private/IOS, which UBT leaves out of the Android build; at Private/ it broke the Android compile, "Objective-C was
// disabled in PCH file").
//   RequestReview     Apple's in-app rating prompt (SKStoreReviewController) in the active window scene; iOS decides
//                     whether anything shows (at most 3 times a year per user)
//   InstalledVersion  CFBundleShortVersionString of this build ("1.0.31")
//   SystemVersion     the device's iOS version ("18.2")
//   OpenAppStore      the App Store app's page for the game (the update card's "Update now")
#include "../LGApple.h"

#if PLATFORM_IOS
#import <Foundation/Foundation.h>
#import <StoreKit/StoreKit.h>
#import <UIKit/UIKit.h>
#import <UserNotifications/UserNotifications.h>
#include <atomic>
#include <os/log.h>
#include "LGCore/LGReminder.h"
#include "LGCore/LGStore.h"

namespace LGApple
{
	void DeviceLog(const FString& Line) { os_log(OS_LOG_DEFAULT, "LastGod: %{public}s", TCHAR_TO_UTF8(*Line)); }

	void RequestReview()
	{
		dispatch_async(dispatch_get_main_queue(), ^{
			UIWindowScene* Active = nil;
			for (UIScene* Scene in [UIApplication sharedApplication].connectedScenes)
				if (Scene.activationState == UISceneActivationStateForegroundActive && [Scene isKindOfClass:[UIWindowScene class]])
				{
					Active = (UIWindowScene*)Scene;
					break;
				}
			if (Active) [SKStoreReviewController requestReviewInScene:Active];
		});
	}

	FString InstalledVersion()
	{
		NSString* V = [[NSBundle mainBundle] objectForInfoDictionaryKey:@"CFBundleShortVersionString"];
		return V ? FString(UTF8_TO_TCHAR([V UTF8String])) : FString();
	}

	FString SystemVersion()
	{
		NSString* V = [UIDevice currentDevice].systemVersion;
		return V ? FString(UTF8_TO_TCHAR([V UTF8String])) : FString();
	}

	void OpenAppStore()
	{
		NSString* Url = [NSString stringWithUTF8String:LGCore::Store::AppStorePage];
		dispatch_async(dispatch_get_main_queue(), ^{
			NSURL* U = [NSURL URLWithString:Url];
			if (U) [[UIApplication sharedApplication] openURL:U options:@{} completionHandler:nil];
		});
	}

	// a few seconds of background time for the usage events' last request (the session's end). Ended after
	// Seconds, or earlier when iOS says the time is up; never longer than iOS allows
	void HoldBackgroundTime(double Seconds)
	{
		const double Hold = Seconds > 0.0 && Seconds < 25.0 ? Seconds : 10.0;
		dispatch_async(dispatch_get_main_queue(), ^{
			UIApplication* App = [UIApplication sharedApplication];
			__block UIBackgroundTaskIdentifier Task = UIBackgroundTaskInvalid;
			void (^End)(void) = ^{
				if (Task != UIBackgroundTaskInvalid) { [App endBackgroundTask:Task]; Task = UIBackgroundTaskInvalid; }
			};
			Task = [App beginBackgroundTaskWithName:@"LGEventsSessionEnd" expirationHandler:End];
			dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(Hold * NSEC_PER_SEC)), dispatch_get_main_queue(), End);
		});
	}

	// ---- the story reminder. The engine's app delegate is the notification centre's delegate and asks for nothing
	// at launch; the game asks once, at its own moment (LGReminder::Tick, or the Settings row switched on)
	static std::atomic<int32> GReminderPermission{ LGCore::Reminder::Unknown };

	static int32 ReminderStateOf(UNAuthorizationStatus Status)
	{
		if (Status == UNAuthorizationStatusNotDetermined) return LGCore::Reminder::NotAsked;
		if (Status == UNAuthorizationStatusAuthorized || Status == UNAuthorizationStatusProvisional || Status == UNAuthorizationStatusEphemeral) return LGCore::Reminder::Allowed;
		return LGCore::Reminder::Refused;
	}

	void ReminderRefresh()
	{
		[[UNUserNotificationCenter currentNotificationCenter] getNotificationSettingsWithCompletionHandler:^(UNNotificationSettings* Settings) {
			GReminderPermission.store(Settings ? ReminderStateOf(Settings.authorizationStatus) : LGCore::Reminder::Unknown);
		}];
	}

	int32 ReminderPermission() { return GReminderPermission.load(); }

	void ReminderAsk()
	{
		[[UNUserNotificationCenter currentNotificationCenter] requestAuthorizationWithOptions:(UNAuthorizationOptionAlert | UNAuthorizationOptionSound)
			completionHandler:^(BOOL bGranted, NSError* Error) {
				GReminderPermission.store(bGranted ? LGCore::Reminder::Allowed : LGCore::Reminder::Refused);
				os_log(OS_LOG_DEFAULT, "LastGod: LGReminder: notifications %{public}s", bGranted ? "allowed" : "not allowed");
			}];
	}

	void ReminderSchedule(double DelaySeconds, const FString& Title, const FString& Body)
	{
		@autoreleasepool
		{
			UNMutableNotificationContent* Content = [[[UNMutableNotificationContent alloc] init] autorelease];
			Content.title = [NSString stringWithUTF8String:TCHAR_TO_UTF8(*Title)];
			Content.body = [NSString stringWithUTF8String:TCHAR_TO_UTF8(*Body)];
			Content.sound = [UNNotificationSound defaultSound];
			// (the engine's delegate notes a tap that opens the game by this key)
			Content.userInfo = @{ @"ActivationEvent": [NSString stringWithUTF8String:LGCore::Reminder::ActivationEvent] };
			UNTimeIntervalNotificationTrigger* Trigger = [UNTimeIntervalNotificationTrigger triggerWithTimeInterval:(DelaySeconds > 60.0 ? DelaySeconds : 60.0) repeats:NO];
			UNNotificationRequest* Request = [UNNotificationRequest requestWithIdentifier:[NSString stringWithUTF8String:LGCore::Reminder::AppleId] content:Content trigger:Trigger];
			[[UNUserNotificationCenter currentNotificationCenter] addNotificationRequest:Request withCompletionHandler:^(NSError* Error) {
				if (Error) os_log(OS_LOG_DEFAULT, "LastGod: LGReminder: not scheduled: %{public}s", [[Error localizedDescription] UTF8String]);
			}];
		}
		// (a few seconds of background time so the request reaches the notification service before the app is suspended)
		HoldBackgroundTime(5.0);
	}

	void ReminderCancel()
	{
		@autoreleasepool
		{
			NSArray<NSString*>* Ids = @[ [NSString stringWithUTF8String:LGCore::Reminder::AppleId] ];
			UNUserNotificationCenter* Center = [UNUserNotificationCenter currentNotificationCenter];
			[Center removePendingNotificationRequestsWithIdentifiers:Ids];
			[Center removeDeliveredNotificationsWithIdentifiers:Ids];
		}
	}
}

// ---- a file left out of the device's backups (the Graphics preset: reinstalling the game asks again)
namespace LGApple
{
	void ExcludeFromBackup(const FString& Path)
	{
		@autoreleasepool
		{
			NSURL* Url = [NSURL fileURLWithPath:[NSString stringWithUTF8String:TCHAR_TO_UTF8(*Path)]];
			NSError* Error = nil;
			if (Url && ![Url setResourceValue:@YES forKey:NSURLIsExcludedFromBackupKey error:&Error])
				NSLog(@"LastGod: could not exclude %@ from backups: %@", Url, Error);
		}
	}

	bool IsSandboxReceipt()
	{
		@autoreleasepool
		{
			// "sandboxReceipt" under TestFlight, App Review and development; "receipt" for a copy from the App Store
			NSURL* Url = [[NSBundle mainBundle] appStoreReceiptURL];
			return Url != nil && [[Url lastPathComponent] isEqualToString:@"sandboxReceipt"];
		}
	}
}

#endif

// ---- the device facts for the player record, and Game Center (LG_IOS_GAMECENTER)
#if PLATFORM_IOS
#include <sys/utsname.h>
#include "LGAccountRuntime.h"
#include "LGCore/LGAccount.h"
#ifndef LG_IOS_GAMECENTER
#define LG_IOS_GAMECENTER 0
#endif
#if LG_IOS_GAMECENTER
#import <GameKit/GameKit.h>
#endif

namespace LGApple
{
	FString DeviceModel()
	{
		struct utsname U;
		uname(&U);
		return FString(UTF8_TO_TCHAR(U.machine));
	}

	int64 InstallDate()
	{
		NSURL* Docs = [[[NSFileManager defaultManager] URLsForDirectory:NSDocumentDirectory inDomains:NSUserDomainMask] firstObject];
		NSDictionary* A = Docs ? [[NSFileManager defaultManager] attributesOfItemAtPath:Docs.path error:nil] : nil;
		NSDate* D = A[NSFileCreationDate];
		return D ? (int64)D.timeIntervalSince1970 : 0;
	}

#if LG_IOS_GAMECENTER
	void GameCenterSignIn(bool bInteractive)
	{
		dispatch_async(dispatch_get_main_queue(), ^{
			LGAccountRuntime::NotePlayer(FString(), 1);
			[GKLocalPlayer localPlayer].authenticateHandler = ^(UIViewController* Sheet, NSError* Error) {
				if (Sheet)
				{
					// at launch the game never shows Game Center's sheet; only the Settings row asks for it
					if (bInteractive)
					{
						UIViewController* Root = [UIApplication sharedApplication].connectedScenes.allObjects.count ? ((UIWindowScene*)[UIApplication sharedApplication].connectedScenes.allObjects.firstObject).keyWindow.rootViewController : nil;
						if (Root) { [Root presentViewController:Sheet animated:YES completion:nil]; return; }
					}
					LGAccountRuntime::NotePlayer(FString(), 0);
					return;
				}
				GKLocalPlayer* P = [GKLocalPlayer localPlayer];
				if (P.isAuthenticated && P.gamePlayerID.length > 0) LGAccountRuntime::NotePlayer(FString(UTF8_TO_TCHAR([P.gamePlayerID UTF8String])), 2);
				else LGAccountRuntime::NotePlayer(FString(), Error && Error.code == GKErrorNotSupported ? 3 : 0);
			};
		});
	}

	void GameCenterIdentity()
	{
		GKLocalPlayer* P = [GKLocalPlayer localPlayer];
		if (!P.isAuthenticated) { LGAccountRuntime::NoteAuth(FString()); return; }
		[P fetchItemsForIdentityVerificationSignature:^(NSURL* KeyUrl, NSData* Signature, NSData* Salt, uint64_t Timestamp, NSError* Error) {
			if (Error || !KeyUrl || !Signature || !Salt) { LGAccountRuntime::NoteAuth(FString()); return; }
			const std::string J = LGCore::Account::GameCenterAuthJson([P.teamPlayerID UTF8String], [KeyUrl.absoluteString UTF8String],
				[[Signature base64EncodedStringWithOptions:0] UTF8String], [[Salt base64EncodedStringWithOptions:0] UTF8String], (long long)Timestamp);
			LGAccountRuntime::NoteAuth(FString(UTF8_TO_TCHAR(J.c_str())));
		}];
	}

	// a GameKit saved game holds "<meta>\n<save bytes>" (LGCore::Account::MetaToString first, so the choice needs no parsing of the save)
	void CloudLoad()
	{
		[[GKLocalPlayer localPlayer] fetchSavedGamesWithCompletionHandler:^(NSArray<GKSavedGame*>* Games, NSError* Error) {
			if (Error) { LGAccountRuntime::NoteCloudLoaded(TArray<uint8>(), FString(), false, false); return; }
			GKSavedGame* Best = nil;
			for (GKSavedGame* G in Games)
				if ([G.name isEqualToString:@"progress"] && (!Best || [G.modificationDate compare:Best.modificationDate] == NSOrderedDescending)) Best = G;
			if (!Best) { LGAccountRuntime::NoteCloudLoaded(TArray<uint8>(), FString(), false, true); return; }
			[Best loadDataWithCompletionHandler:^(NSData* Data, NSError* E2) {
				if (E2 || !Data) { LGAccountRuntime::NoteCloudLoaded(TArray<uint8>(), FString(), false, false); return; }
				const uint8* B = (const uint8*)Data.bytes;
				NSUInteger Nl = 0;
				while (Nl < Data.length && Nl < 256 && B[Nl] != '\n') ++Nl;
				// (no meta line: not a save this game wrote, or a broken one: not ok, so nothing is uploaded over it)
				if (Nl >= Data.length || Nl >= 256) { LGAccountRuntime::NoteCloudLoaded(TArray<uint8>(), FString(), false, Data.length == 0); return; }
				const FString Meta = FString(UTF8_TO_TCHAR(std::string((const char*)B, Nl).c_str()));
				TArray<uint8> Save;
				Save.Append(B + Nl + 1, (int32)(Data.length - Nl - 1));
				LGAccountRuntime::NoteCloudLoaded(Save, Meta, Save.Num() > 0, true);
			}];
		}];
	}

	void CloudSave(const TArray<uint8>& Bytes, const FString& Description)
	{
		NSMutableData* D = [NSMutableData dataWithData:[[NSString stringWithUTF8String:TCHAR_TO_UTF8(*Description)] dataUsingEncoding:NSUTF8StringEncoding]];
		[D appendBytes:"\n" length:1];
		[D appendBytes:Bytes.GetData() length:Bytes.Num()];
		[[GKLocalPlayer localPlayer] saveGameData:D withName:@"progress" completionHandler:^(GKSavedGame* Saved, NSError* Error) {
			LGAccountRuntime::NoteCloudSaved(Error == nil);
		}];
	}
#else
	void GameCenterSignIn(bool) { LGAccountRuntime::NotePlayer(FString(), 3); }
	void GameCenterIdentity() { LGAccountRuntime::NoteAuth(FString()); }
	void CloudLoad() {}
	void CloudSave(const TArray<uint8>&, const FString&) { LGAccountRuntime::NoteCloudSaved(false); }
#endif
}
#endif
