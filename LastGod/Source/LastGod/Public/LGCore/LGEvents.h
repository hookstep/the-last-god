// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// anonymous usage events, engine-free so the tests check them. A build made from this repository sends none: DefaultUrl is empty.
// The rules:
//   - only the events of the list Names, nothing else
//   - every batch carries: a random install id made on this device (never the player id, an advertising id or a device id; kept in
//     Saved/Events.txt, which no backup restores, so a reinstall is a new id), the platform, the app version; every event its time.
//     A purchase names the product and the item's list-price band, never the amount or currency
//   - no name, email, location or device model; no IP address is stored
//   - Settings > Share anonymous usage: off queues nothing, sends nothing and drops what was waiting
//   - events wait in a small queue that survives a restart, go out in batches only when the phone is online, and a failed send backs
//     off; nothing here ever waits on the network or blocks play
#pragma once

#include "LGCore/LGShop.h"

#include <string>
#include <utility>
#include <vector>

namespace LGCore
{
	struct Events
	{
		static constexpr const char* SessionStart = "session_start";
		static constexpr const char* ChapterReached = "chapter_reached";
		static constexpr const char* PaidGateSeen = "paid_gate_seen";
		static constexpr const char* ShopOpened = "shop_opened";
		static constexpr const char* PurchaseStarted = "purchase_started";
		static constexpr const char* PurchaseCompleted = "purchase_completed";
		static constexpr const char* PurchaseFailed = "purchase_failed";
		static constexpr const char* PurchaseCancelled = "purchase_cancelled";
		static constexpr const char* RestoreCompleted = "restore_completed";
		// the last session ended without the app being closed or sent to the background (a crash, a kill by the
		// system while in front, a freeze the player gave up on): sent at the next launch, with the part it was in (no stack,
		// no device model)
		static constexpr const char* UncleanExit = "unclean_exit";
		// a story step reached (Chapter One's stages and its
		// practice steps, every part's checkpoints) and a death, each with its part and a short step key ("st")
		static constexpr const char* StageReached = "stage_reached";
		static constexpr const char* PlayerDied = "player_died";
		// a heartbeat each time a session's time in front passes a mark
		// (HeartbeatMarks: 30 s, 1 min, 2, 5, 10 ... then every half hour), carrying those seconds ("s") and the part it is
		// in when it is in one. The last mark a session sent is how long it lasted; a session killed or left for good
		// still sent every mark before it. Time in the background is not counted
		static constexpr const char* SessionHeartbeat = "session_heartbeat";
		// a session ends when the app goes to the background (Android's pause, iOS's background) or quits. It carries the
		// seconds in front so far ("s", 0 allowed), the part and step it was in, and how it ended ("how": "bg" / "quit");
		// a background end sends at once (Flush) instead of waiting for company
		static constexpr const char* SessionEnd = "session_end";
		static constexpr const char* EndBackground = "bg";
		static constexpr const char* EndQuit = "quit";
		static const std::vector<std::string>& Names();
		static bool IsName(const std::string& Name);

		// the batch goes to DefaultUrl by POST. Empty here: a build made from this repository collects and sends nothing
		static constexpr const char* DefaultUrl = "";

		// --- the Settings row and its one line
		static constexpr const char* RowLabel = "Share anonymous usage";
		static std::string SettingsRow(bool bOn) { return std::string(RowLabel) + (bOn ? "   < On >" : "   < Off >"); }
		// unclean_exit is sent only with CrashReports on; the line under the row names it only then
		static constexpr bool CrashReports = false;
		static constexpr const char* RowHint = CrashReports ? "Counts chapters, shop visits, purchase steps and crashes. No name, account or device ID." : "Counts progress, deaths, shop visits and purchase steps. No name, account or device ID.";
		// where nothing is sold there is no purchase to count (LGCore::Shop::Sells)
		static constexpr const char* RowHintNoStore = "Counts progress, deaths and play time. No name, account or device ID.";
		static const char* RowHintFor(bool bGameSells) { return bGameSells ? RowHint : RowHintNoStore; }

		// --- one event. Only the fields its kind uses are sent
		struct Event
		{
			std::string Name;
			long long At = 0;      // unix seconds, the device's clock
			int Chapter = 0;       // chapter_reached: the part (Book One 1..10, Book Two 11..)
			std::string Sku;       // purchase_*: the store product id
			std::string Store;     // purchase_completed: "play" / "app_store" ("test": the QA store)
			std::string Tier;      // purchase_completed: the item's list-price band (PriceTier)
			std::string Reason;    // purchase_failed / purchase_cancelled: a short code (BillingReason)
			std::string From;      // paid_gate_seen / shop_opened: the page it was opened from
			int Items = -1;        // restore_completed: how many paid items the store returned
		};
		static Event SessionEvent(long long Now);
		static Event ChapterEvent(int Part, long long Now);
		static Event PaidGateEvent(const std::string& From, long long Now);
		static Event ShopEvent(const std::string& From, long long Now);
		static Event StartedEvent(const std::string& Sku, long long Now);
		static Event CompletedEvent(const std::string& Sku, const std::string& Store, long long Now);
		static Event FailedEvent(const std::string& Sku, const std::string& Reason, long long Now);
		static Event CancelledEvent(const std::string& Sku, const std::string& Reason, long long Now);
		static Event RestoredEvent(int Items, long long Now);
		static Event UncleanExitEvent(int Part, long long Now);
		// (the step key rides in From on the device and goes out as "st": a-z, 0-9 and _ only, 24 at most, a letter first)
		static Event StageEvent(int Part, const std::string& Stage, long long Now);
		static Event DiedEvent(int Part, const std::string& Stage, long long Now);
		static std::string StageKey(const std::string& S);
		// (the seconds ride in Items on the device and go out as "s"; Part 0 = not in a chapter: no "ch"; the step the
		// part is at, when it has one, rides in From and goes out as "st", as a stage_reached's does)
		static Event HeartbeatEvent(int Seconds, int Part, long long Now) { return HeartbeatEvent(Seconds, Part, std::string(), Now); }
		static Event HeartbeatEvent(int Seconds, int Part, const std::string& Stage, long long Now);
		// (How rides in Reason and goes out as "how"; Seconds may be 0: the app left the screen within its first second)
		static Event SessionEndEvent(int Seconds, int Part, const std::string& Stage, const std::string& How, long long Now);
		static bool IsEndHow(const std::string& How) { return How == EndBackground || How == EndQuit; }
		static bool IsSessionEvent(const std::string& Name) { return Name == SessionHeartbeat || Name == SessionEnd; }
		static constexpr int HeartbeatMaxSeconds = 6 * 3600; // nothing is sent past six hours in front
		// 1.0.45: the mark after Seconds: 30, then every minute (60, 120, 180 ...) to six hours; 0 past the last one
		static constexpr int HeartbeatEverySeconds = 60;
		static int NextHeartbeatMark(int Seconds);
		// a launch's heartbeats (one session of six hours sends 361; a launch can hold more than one session)
		static constexpr size_t MaxHeartbeatsPerSession = 400;
		// heartbeats waiting together at most (a long offline stretch keeps the newest; the other events are never pushed
		// out by them)
		static constexpr size_t MaxQueuedHeartbeats = 30;
		// a heartbeat alone waits this long for company (the next heartbeat, a step), so a quiet minute of play is one
		// request every two minutes, not every minute; any other event, or the app leaving the screen, sends sooner
		static constexpr long long HeartbeatBatchDelaySeconds = 60;
		// the events that carry a part and a step key ("ch" and "st")
		static bool CarriesStep(const std::string& Name) { return IsStepEvent(Name) || Name == SessionHeartbeat || Name == SessionEnd; }
		// a session's clock: the seconds in front so far and the last mark sent. A step longer than MaxTickSeconds was
		// not play (the app was in the background, or stalled) and is left out
		static constexpr double MaxTickSeconds = 5.0;
		struct PlayClock { double Seconds = 0.0; int LastMark = 0; };
		// adds one tick; the mark just passed (to send as a heartbeat), or 0. One mark a tick at most
		static int AdvanceClock(PlayClock& C, double DeltaSeconds);
		static bool IsStepEvent(const std::string& Name) { return Name == StageReached || Name == PlayerDied; }
		// the marker a running session keeps in Saved/ ("running <part>" in front, "bg <part>" in the background); a launch
		// that finds "running" reports the last session as an unclean exit. Part 0: not in a chapter (the title, a menu)
		static std::string MarkerText(bool bForeground, int Part) { return std::string(bForeground ? "running " : "bg ") + std::to_string(Part < 0 ? 0 : Part); }
		// the part of an unclean exit the marker records, or -1 when it records none (no file, a clean background, damage)
		static int UncleanPart(const std::string& Marker);

		// the item's list-price band from the catalogue's US price ("$4.99" -> "t499"); "" for an unknown product. It is
		// the band the item is listed in, not what this player paid (no amount, no currency, so no country)
		static std::string PriceTier(const std::string& Sku);
		// Play Billing's response code as a reason ("network_error", "item_unavailable"...); the game's own codes:
		// NotReady (the store had not answered or does not list the product), Threw (the purchase call failed)
		static constexpr int ReasonNotReady = 1001, ReasonThrew = 1002;
		static constexpr const char* ReasonUserCancelled = "user_cancelled";
		static constexpr const char* ReasonStoreError = "store_error";       // a store that gives no code (StoreKit's glue)
		static constexpr const char* ReasonAlreadyOwned = "already_owned";
		static constexpr int BillingAlreadyOwned = 7;
		static std::string BillingReason(int Code);
		// a value as it may go into the batch: lower-case letters, digits, '_', '.', '-', at most 32 characters
		static std::string Clean(const std::string& S);
		// what the end of a purchase flow means here: the store confirmed the product (Completed), the player backed out
		// (Cancelled), or it did not go through (Failed, with the reason). bOwned: the store's answers now hold the
		// product that was started. "Already owned" ends the flow as done for the player, but no sale happened: Failed
		// with ReasonAlreadyOwned. A flow that says done for a product the store has not confirmed is another product's:
		// no outcome yet. A flow still asking or pending has none either (None).
		// (LGShopRuntime also reports purchase_completed straight from the store's purchase callback, whatever page the
		// player is on by then: a started purchase is completed at most once.)
		enum class EOutcome { None, Completed, Failed, Cancelled };
		static EOutcome Outcome(Shop::EFlow Flow, int ReasonCode, bool bOwned, std::string& OutReason);
		// a second tap on the same product while its sheet is opening is the same purchase, not a new purchase_started
		static bool IsSameAttempt(const std::string& OpenSku, Shop::EFlow Flow, const std::string& Sku) { return !OpenSku.empty() && OpenSku == Sku && Flow == Shop::EFlow::Asking; }
		// the app version as it goes into the batch: "1.0.39", or "0.0.0" when the platform gave none (the service refuses
		// anything else, and a refused batch is dropped)
		static std::string Version(const std::string& V);

		// --- the install id: 32 hex characters from 16 random bytes the device makes once
		static std::string InstallIdFrom(const unsigned char Random[16]);
		static bool IsInstallId(const std::string& Id);

		// --- the queue
		static constexpr size_t MaxQueued = 200;        // a long offline stretch keeps the newest
		static constexpr size_t MaxBatch = 25;          // events in one request
		static constexpr size_t MaxPerSession = 40;     // of one name in one launch (a looping page never floods it)
		// every step and moment of the whole game is this one name (stage_reached), each sent once a launch
		static constexpr size_t MaxStepsPerSession = 200;
		static constexpr long long BatchDelaySeconds = 10;   // events wait this long for company
		static constexpr long long BackoffSeconds = 30, BackoffMaxSeconds = 3600;
		static constexpr long long SessionGapSeconds = 1800; // back from the background after this long: a new session
		struct Queue
		{
			std::string InstallId;
			bool bEnabled = true;
			unsigned long long ChaptersSent = 0; // bit N: chapter_reached for part N was queued once on this install
			std::vector<Event> Pending;
			// this launch only (never saved)
			size_t InFlight = 0;                 // events in the request that is out now
			long long ReadyAt = 0, NextTryAt = 0;
			int Failures = 0;
			std::vector<std::pair<std::string, size_t>> Counts;
			// the service refused a batch that held a heartbeat or a session end: none is queued again this launch
			bool bNoSessionEvents = false;
		};
		// false: nothing was queued (sharing is off, no install id, an unknown name, or this launch's cap for the name)
		static bool Add(Queue& Q, const Event& E, long long Now);
		// the first time this install reaches a part: queues chapter_reached (false ever after)
		static bool AddChapter(Queue& Q, int Part, long long Now);
		// a session: at launch, and when the game comes back after SessionGapSeconds in the background (a purchase sheet or
		// a glance at a message is the same session, however long the play before it)
		static bool NewSessionAfterBackground(long long BackgroundAt, long long Now) { return BackgroundAt > 0 && (Now < BackgroundAt || Now - BackgroundAt >= SessionGapSeconds); }
		static bool AddSession(Queue& Q, long long Now);
		// off: what was waiting is dropped and nothing more is queued or sent
		static void SetEnabled(Queue& Q, bool bOn);
		static bool ShouldSend(const Queue& Q, long long Now, bool bOnline);
		// what is waiting goes with the next send, without its batch delay (a failed send's back-off still holds)
		static void Flush(Queue& Q, long long Now) { if (!Q.Pending.empty() && Q.ReadyAt > Now) Q.ReadyAt = Now; }
		// the next request's body ("" when there is nothing to send); marks its events as out until OnResult
		static std::string TakeBatch(Queue& Q, const std::string& Platform, const std::string& AppVersion, bool bTest);
		// refused again, it is dropped as any refused batch. Anything else is not the service answering (0 = no answer,
		// 429 its rate limit, 5xx, and a 200 / 403 / 404 from whatever stands at the address if the service is away):
		// the batch is kept and the next try waits longer each time
		static bool IsStored(int HttpStatus) { return HttpStatus == 204; }
		static bool IsRefused(int HttpStatus) { return HttpStatus == 400 || HttpStatus == 413 || HttpStatus == 422; }
		static void OnResult(Queue& Q, int HttpStatus, long long Now);
		// a request out longer than this never answered: the queue treats it as failed (nothing can wedge it)
		static constexpr long long RequestTimeoutSeconds = 60;
		static long long Backoff(int Failures);

		// Saved/Events.txt and back; anything malformed is dropped (a bad file is an empty queue with a new id)
		static std::string ToFile(const Queue& Q);
		static Queue FromFile(const std::string& Text);
		// one event as JSON ({"n":"purchase_started","t":1764500000,"sku":"full_game"})
		static std::string EventJson(const Event& E);
	};
}
