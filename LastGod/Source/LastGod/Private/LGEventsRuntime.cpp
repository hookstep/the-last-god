// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGEventsRuntime.h"
#include "LastGod.h"
#include "LGAccountRuntime.h"
#include "LGShopRuntime.h"
#include "Containers/Ticker.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#if PLATFORM_IOS
#include "LGApple.h"
#endif

#include <atomic>

// a line in the device log on every build (Shipping compiles UE_LOG out): counts and the HTTP status, never an id
#undef LG_DEVICE_LOG // (three files define it: one unity blob of the editor target held two, 1.0.42)
#if PLATFORM_ANDROID
#include <android/log.h>
#define LG_DEVICE_LOG(Fmt, ...) __android_log_print(ANDROID_LOG_INFO, "LastGod", "%s", TCHAR_TO_UTF8(*FString::Printf(Fmt, ##__VA_ARGS__)))
#elif PLATFORM_IOS
// (os_log lives in LGApple.mm: <os/log.h> pulls in <mach-o/loader.h>, whose PLATFORM_IOS 2 / PLATFORM_VISIONOS 11 overwrite
// the engine's own macros for every later file of the unity blob; IOSAppDelegate.h then took its visionOS branch)
#define LG_DEVICE_LOG(Fmt, ...) LGApple::DeviceLog(*FString::Printf(Fmt, ##__VA_ARGS__))
#else
#define LG_DEVICE_LOG(Fmt, ...) UE_LOG(LogTemp, Log, Fmt, ##__VA_ARGS__)
#endif

namespace LGEventsRuntime
{
	using LGCore::Events;
	namespace
	{
		Events::Queue GQ;
		bool bInit = false, bActive = false, bTest = false;
		FString GUrl;
		// a request's answer arrives through the HTTP module: handed to the ticker, which owns the queue
		FCriticalSection GLock;
		TArray<TPair<int32, int32>> GResults; // (the request's generation, its HTTP status)
		// raised when the request that is out stops counting (sharing switched off, or it never answered): its answer,
		// if it still comes, is ignored
		int32 GGeneration = 0;
		int64 GSentAt = 0;
		// set by the app's background / foreground delegates (not always the game thread), read by the ticker
		std::atomic<int64> GBackgroundAt{ 0 };
		std::atomic<bool> GForeground{ false };

		int64 Now() { return FDateTime::UtcNow().ToUnixTimestamp(); }
		// this session's time in front (Events::AdvanceClock) and when the ticker last ran; the part is GPart below
		Events::PlayClock GClock;
		double GLastTickAt = 0.0;
		void Heartbeat();
		// (Saved/, not Saved/SaveGames/: Android Auto Backup takes only SaveGames, and iOS is told to leave it out, so the
		// install id never travels to another phone or survives a reinstall)
		FString File() { return FPaths::ProjectSavedDir() / TEXT("Events.txt"); }

		void Save()
		{
			const FString Path = File();
			const bool bWritten = FFileHelper::SaveStringToFile(FString(UTF8_TO_TCHAR(Events::ToFile(GQ).c_str())), *Path);
#if PLATFORM_IOS
			if (bWritten) LGApple::ExcludeFromBackup(Path);
#else
			(void)bWritten;
#endif
		}

		bool Online()
		{
			const ENetworkConnectionType Net = FPlatformMisc::GetNetworkConnectionType();
			return Net != ENetworkConnectionType::None && Net != ENetworkConnectionType::AirplaneMode;
		}

		const char* Platform() { return PLATFORM_IOS ? "ios" : PLATFORM_ANDROID ? "android" : "desktop"; }

		void Send()
		{
			const std::string Body = Events::TakeBatch(GQ, Platform(), TCHAR_TO_UTF8(*LGAccountRuntime::AppVersion()), bTest);
			if (Body.empty()) return;
			GSentAt = Now();
			TSharedRef<IHttpRequest, ESPMode::ThreadSafe> R = FHttpModule::Get().CreateRequest();
			R->SetURL(GUrl);
			R->SetVerb(TEXT("POST"));
			R->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
			// (the engine's own User-Agent names the OS version; the service needs none of it)
			R->SetHeader(TEXT("User-Agent"), TEXT("TheLastGod"));
			R->SetContentAsString(UTF8_TO_TCHAR(Body.c_str()));
			R->SetTimeout(15.f);
			const int32 Generation = GGeneration;
			const int32 Count = static_cast<int32>(GQ.InFlight);
			R->OnProcessRequestComplete().BindLambda([Generation, Count](FHttpRequestPtr, FHttpResponsePtr Resp, bool bOk)
			{
				const int32 Code = bOk && Resp.IsValid() ? Resp->GetResponseCode() : 0;
				LG_DEVICE_LOG(TEXT("LGEvents: %d events, http %d"), Count, Code);
				FScopeLock L(&GLock);
				GResults.Emplace(Generation, Code);
			});
			// (a request that cannot even start answers through the same delegate; if it never does, Tick's timeout frees the queue)
			R->ProcessRequest();
		}

		bool Tick(float)
		{
			TArray<TPair<int32, int32>> Results;
			{
				FScopeLock L(&GLock);
				Results = MoveTemp(GResults);
				GResults.Reset();
			}
			const int64 T = Now();
			for (const TPair<int32, int32>& R : Results)
			{
				if (R.Key != GGeneration || GQ.InFlight == 0) continue;
				Events::OnResult(GQ, R.Value, T);
				Save();
			}
			// a request that never answered: counted as failed, and its late answer (if any) ignored
			if (GQ.InFlight > 0 && (T - GSentAt > Events::RequestTimeoutSeconds || T < GSentAt))
			{
				++GGeneration;
				Events::OnResult(GQ, 0, T);
				Save();
			}
			// back after half an hour in the background: a new session
			// (a new session counts its time in front from zero)
			if (GForeground.exchange(false) && Events::NewSessionAfterBackground(GBackgroundAt.exchange(0), T))
			{
				GClock = Events::PlayClock();
				if (Events::AddSession(GQ, T)) Save();
			}
			Heartbeat();
			if (Events::ShouldSend(GQ, T, true) && Online()) Send();
			return true;
		}

		void Track(const Events::Event& E)
		{
			if (bActive && Events::Add(GQ, E, Now())) Save();
		}

		// the running-session marker (LGCore::Events::MarkerText): the part a session is in and whether it is in front
		std::atomic<int32> GPart{ 0 };
		FString MarkerFile() { return FPaths::ProjectSavedDir() / TEXT("Running.txt"); }
		// the last step reached and its part (game thread only), for the heartbeat's and the session end's "st"
		FString GStage;
		int32 GStagePart = 0;
		std::string CurrentStage() { return GStagePart > 0 && GStagePart == GPart.load() ? std::string(TCHAR_TO_UTF8(*GStage)) : std::string(); }
		// session_heartbeat when the session's time in front passes a mark (30 s, then every minute), with the part
		// and step it is at. Through Track like every other event: nothing when sharing is off, in a bot run or in a build
		// that sends nothing, and marked as test data with the rest
		void Heartbeat()
		{
			const double At = FPlatformTime::Seconds();
			const double Delta = GLastTickAt > 0.0 ? At - GLastTickAt : 0.0;
			GLastTickAt = At;
			if (const int Mark = Events::AdvanceClock(GClock, Delta)) Track(Events::HeartbeatEvent(Mark, GPart.load(), CurrentStage(), Now()));
		}
		// session_end, once each time the app leaves the screen or quits (game thread: both platforms broadcast the
		// background delegate there). A background end goes out at once, while the app still has the network: the queue is
		// flushed past its batch delay, and iOS is asked for a few seconds of background time for the request
		// (lg.EventsSessionEnd 0 sends no session_end and flushes nothing)
		TAutoConsoleVariable<int32> CVarSessionEnd(TEXT("lg.EventsSessionEnd"), 1, TEXT("1.0.45: send session_end when the app goes to the background or quits, and flush the queue then (0 = off)"));
		bool bEnded = false;
		void EndSession(const char* How)
		{
			if (!bActive || bEnded || CVarSessionEnd.GetValueOnGameThread() == 0) return;
			bEnded = true;
			const int64 T = Now();
			Track(Events::SessionEndEvent(static_cast<int>(GClock.Seconds), GPart.load(), CurrentStage(), How, T));
			if (FCStringAnsi::Strcmp(How, Events::EndBackground) != 0) return;
			Events::Flush(GQ, T);
			if (!Events::ShouldSend(GQ, T, true) || !Online()) return;
#if PLATFORM_IOS
			LGApple::HoldBackgroundTime(10.0);
#endif
			Send();
		}
		void WriteMarker(bool bForeground)
		{
			FFileHelper::SaveStringToFile(FString(UTF8_TO_TCHAR(Events::MarkerText(bForeground, GPart.load()).c_str())), *MarkerFile());
		}
	}

	void Init(bool bShare, bool bAutomatedRun)
	{
		if (bInit) return;
		bInit = true;
		GUrl = UTF8_TO_TCHAR(Events::DefaultUrl);
#if UE_BUILD_SHIPPING
		// a player's copy on a phone. One that the store did not install (Android: adb, a test lab) or that runs against
		// the store's sandbox (iOS: TestFlight, App Review) sends as test data, so a reviewer's purchase is never a sale
		bActive = PLATFORM_ANDROID || PLATFORM_IOS;
#if PLATFORM_IOS
		bTest = LGApple::IsSandboxReceipt();
#else
		bTest = PLATFORM_ANDROID && !LGShopRuntime::InstalledByStore();
#endif
#else
		// QA only: a Development / Test build sends nothing unless asked, and then only as test data
		FString QA;
		FParse::Value(LGLaunch::Line(), TEXT("devEventsQA="), QA);
		for (const FString& Dir : { FPaths::ProjectSavedDir(), FPaths::ProjectPersistentDownloadDir() })
			if (QA.IsEmpty() && FFileHelper::LoadFileToString(QA, *(Dir / TEXT("EventsQA.txt")))) QA.TrimStartAndEndInline();
		bActive = QA.StartsWith(TEXT("send"));
		bTest = true;
		FString Url;
		if (FParse::Value(LGLaunch::Line(), TEXT("devEventsUrl="), Url) && Url.StartsWith(TEXT("http"))) GUrl = Url;
#endif
		if (bAutomatedRun) bActive = false;
		if (GUrl.IsEmpty()) bActive = false; // no address: nothing is collected and nothing is sent
		if (!bActive) return;

		FString Text;
		if (FFileHelper::LoadFileToString(Text, *File())) GQ = Events::FromFile(TCHAR_TO_UTF8(*Text));
		if (!Events::IsInstallId(GQ.InstallId))
		{
			// the install id: random, made here once; it is no player id, device id or advertising id
			const FGuid A = FGuid::NewGuid(), B = FGuid::NewGuid();
			const uint32 Words[4] = { A.A ^ B.D, A.B ^ B.C, A.C ^ B.B, A.D ^ B.A };
			unsigned char Bytes[16];
			FMemory::Memcpy(Bytes, Words, 16);
			GQ = Events::Queue();
			GQ.InstallId = Events::InstallIdFrom(Bytes);
		}
		GQ.bEnabled = true;
		Events::SetEnabled(GQ, bShare);
		Events::AddSession(GQ, Now());
		// the last session left its marker in front (no close, no background): an unclean exit, with its part
		// (off while Events::CrashReports is false: no marker is written and nothing is sent)
		if (Events::CrashReports)
		{
			FString Marker;
			if (FFileHelper::LoadFileToString(Marker, *MarkerFile()))
				if (const int32 Part = Events::UncleanPart(TCHAR_TO_UTF8(*Marker.TrimStartAndEnd())); Part >= 0)
				{
					Events::Add(GQ, Events::UncleanExitEvent(Part, Now()), Now());
					LG_DEVICE_LOG(TEXT("LGEvents: the last session ended unexpectedly (part %d)"), Part);
				}
			WriteMarker(true);
			FCoreDelegates::OnPreExit.AddLambda([] { IFileManager::Get().Delete(*MarkerFile(), false, true, true); });
		}
		Save();
		FCoreDelegates::ApplicationWillEnterBackgroundDelegate.AddLambda([] { GBackgroundAt = FDateTime::UtcNow().ToUnixTimestamp(); if (Events::CrashReports) WriteMarker(false); EndSession(Events::EndBackground); });
		FCoreDelegates::ApplicationHasEnteredForegroundDelegate.AddLambda([] { GForeground = true; bEnded = false; if (Events::CrashReports) WriteMarker(true); });
		// (quitting: queued and kept in the file, sent at the next launch; nothing waits on the network while closing)
		FCoreDelegates::GetApplicationWillTerminateDelegate().AddLambda([] { EndSession(Events::EndQuit); });
		FCoreDelegates::OnPreExit.AddLambda([] { EndSession(Events::EndQuit); });
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Tick), 1.0f);
		LG_DEVICE_LOG(TEXT("LGEvents: on (%s%s), %d waiting"), bShare ? TEXT("sharing") : TEXT("sharing off"), bTest ? TEXT(", test data") : TEXT(""), static_cast<int32>(GQ.Pending.size()));
	}

	void SetEnabled(bool bOn)
	{
		if (!bActive || GQ.bEnabled == bOn) return;
		if (!bOn) ++GGeneration;
		Events::SetEnabled(GQ, bOn);
		// (switched back on: this launch counts as a session again)
		if (bOn) Events::AddSession(GQ, Now());
		Save();
	}

	void ChapterReached(int32 Part)
	{
		if (bActive && Part != GPart.load()) { GPart = Part; if (GStagePart != Part) { GStage.Reset(); GStagePart = 0; } if (Events::CrashReports) WriteMarker(true); }
		if (bActive && Events::AddChapter(GQ, Part, Now())) Save();
	}

	void PaidGateSeen(const TCHAR* From) { Track(Events::PaidGateEvent(TCHAR_TO_UTF8(From), Now())); }
	void ShopOpened(const TCHAR* From) { Track(Events::ShopEvent(TCHAR_TO_UTF8(From), Now())); }
	void PurchaseStarted(const FString& Sku) { Track(Events::StartedEvent(TCHAR_TO_UTF8(*Sku), Now())); }
	void PurchaseCompleted(const FString& Sku, bool bTestStore)
	{
		Track(Events::CompletedEvent(TCHAR_TO_UTF8(*Sku), bTestStore ? "test" : PLATFORM_IOS ? "app_store" : "play", Now()));
	}
	void PurchaseFailed(const FString& Sku, const std::string& Reason) { Track(Events::FailedEvent(TCHAR_TO_UTF8(*Sku), Reason, Now())); }
	void PurchaseCancelled(const FString& Sku, const std::string& Reason) { Track(Events::CancelledEvent(TCHAR_TO_UTF8(*Sku), Reason, Now())); }
	void RestoreCompleted(int32 Items) { Track(Events::RestoredEvent(Items, Now())); }
	void StageReached(int32 Part, const FString& Stage)
	{
		// the step the player is at now, for the heartbeat and the session end (every time, sent or not)
		if (!Stage.IsEmpty()) { GStage = Stage; GStagePart = Part; }
		static TSet<FString> Sent; // (a checkpoint reloaded after a death is the same step: once per launch)
		const FString Key = FString::Printf(TEXT("%d|%s"), Part, *Stage.ToLower());
		if (Stage.IsEmpty() || Sent.Contains(Key)) return;
		Sent.Add(Key);
		Track(Events::StageEvent(Part, TCHAR_TO_UTF8(*Stage), Now()));
	}
	void SceneSeen(int32 Part, const FString& Key)
	{
		if (Key.IsEmpty()) return;
		const FString At = GStage;
		const int32 AtPart = GStagePart;
		StageReached(Part, Key);
		GStage = At;
		GStagePart = AtPart;
	}
	void MomentReached(int32 Part, const FString& Key)
	{
		static TSet<FString> Sent;
		if (Key.IsEmpty() || Sent.Contains(Key)) return;
		Sent.Add(Key);
		Track(Events::StageEvent(Part, TCHAR_TO_UTF8(*Key), Now()));
	}
	void PlayerDied(int32 Part, const FString& Stage) { Track(Events::DiedEvent(Part, TCHAR_TO_UTF8(*Stage), Now())); }
}
