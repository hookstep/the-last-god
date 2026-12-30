// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the story reminder (LGCore/LGReminder): when a session's end schedules it (mid-chapter only, enough play, never a
// bot's run, never without the phone's leave), when it lands (about 20 h, never at night), the words (the game's voice, the
// part Continue opens), the permission's one ask (never the first launch, after the first part, only on the title screen),
// the Settings row, and the wiring on Android, iOS and in the game. Run by Tests/run-tests.sh: reminder-tests <ue5>.
#include "LGCore/LGReminder.h"
#include "LGCore/LGBook.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

static int GChecks = 0, GFailed = 0;
static void Check(bool bOk, const std::string& What)
{
	++GChecks;
	if (!bOk) { ++GFailed; std::printf("FAIL: %s\n", What.c_str()); }
}
static std::string ReadFile(const std::string& P) { std::ifstream F(P); std::stringstream S; S << F.rdbuf(); return S.str(); }
static bool Has(const std::string& Hay, const std::string& Needle) { return Hay.find(Needle) != std::string::npos; }

int main(int Argc, char** Argv)
{
	using R = LGCore::Reminder;

	// mid-chapter
	Check(!R::MidChapter(0, ""), "no story yet: no reminder");
	Check(R::MidChapter(1, "arrival") && R::MidChapter(1, "boss"), "inside part I");
	Check(R::MidChapter(2, "dawn") && R::MidChapter(5, "gate") && R::MidChapter(10, "summer"), "inside parts II, V and the Epilogue");
	Check(!R::MidChapter(3, "complete") && !R::MidChapter(6, "complete") && !R::MidChapter(9, "complete"), "a chapter just finished (III, VI, IX) is no mid-chapter");
	Check(!R::MidChapter(10, "complete"), "the Book finished: no reminder");
	Check(R::MidChapter(4, "complete") && R::MidChapter(7, "complete"), "a part's own end inside a chapter leads on: mid-chapter");
	Check(R::MidChapter(11, "start") && !R::MidChapter(11, "complete"), "Book Two: inside its chapter, not after it");
	Check(R::MidChapter(12, "last") && R::MidChapter(12, "maw2") && !R::MidChapter(12, "complete"), "Book Two's second chapter the same");
	Check(R::MidChapter(13, "last") && R::MidChapter(13, "step") && !R::MidChapter(13, "complete"), "and its third");
	Check(!R::MidChapter(14, "x") && !R::MidChapter(-1, "x"), "an unknown part: none");

	// the part Continue opens
	Check(R::NextPart(5, "gate") == 5, "mid-part: that part");
	Check(R::NextPart(4, "complete") == 5 && R::NextPart(8, "complete") == 9, "a part's end: the next");
	Check(R::NextPart(1, "complete") == 2, "part I's end: part II");
	Check(R::NextPart(11, "start") == 11, "Book Two: its chapter");
	Check(R::NextPart(11, "complete") == 12 && R::NextPart(12, "wall") == 12, "part 11's end: part 12, and part 12 its own");
	Check(R::NextPart(12, "complete") == 13 && R::NextPart(13, "road") == 13 && R::NextPart(13, "complete") == 13, "part 12's end: part 13, the last one there is");

	// due
	const int A = R::Allowed;
	Check(R::Due(true, true, false, 600, 5, "gate", A), "on, played 10 min mid-chapter, allowed: scheduled");
	Check(!R::Due(false, true, false, 600, 5, "gate", A), "switched off in Settings: none");
	Check(!R::Due(true, false, false, 600, 5, "gate", A), "a desktop build: none");
	Check(!R::Due(true, true, true, 600, 5, "gate", A), "a bot's run: none");
	Check(!R::Due(true, true, false, R::MinPlayedSeconds - 1, 5, "gate", A) && R::Due(true, true, false, R::MinPlayedSeconds, 5, "gate", A), "a minute of play first");
	Check(!R::Due(true, true, false, 600, 3, "complete", A), "a chapter finished: none");
	Check(!R::Due(true, true, false, 600, 5, "gate", R::Refused) && !R::Due(true, true, false, 600, 5, "gate", R::NotAsked), "the phone refuses or was never asked: none");
	Check(R::Due(true, true, false, 600, 5, "gate", R::Unknown), "iOS has not answered yet: scheduled (iOS drops it itself if not allowed)");

	// when it lands: about 20 h, never between 21:00 and 09:00 local, never under 16 h or over 29 h
	bool bAllDay = true, bAllRange = true, bMostly20 = true;
	int Twenty = 0;
	for (int S = 0; S < 86400; S += 60)
	{
		const int D = R::DelayFrom(S);
		const int Lands = (S + D) % 86400;
		if (Lands < R::DayStart || Lands > R::DayEnd) { bAllDay = false; std::printf("  lands at %d from %d\n", Lands, S); break; }
		if (D < R::MinDelaySeconds || D > R::MaxDelaySeconds) { bAllRange = false; break; }
		if (D == R::DelaySeconds) ++Twenty;
	}
	bMostly20 = Twenty >= 12 * 60; // half the day's minutes at least
	Check(bAllDay, "every end of a session: the reminder lands between 09:00 and 21:00");
	Check(bAllRange, "every delay is 16 to 29 hours");
	Check(bMostly20, "20 hours exactly for a session ending between 13:00 and 01:00");
	Check(R::DelayFrom(18 * 3600) == 20 * 3600, "18:00 -> 14:00 next day, 20 h");
	Check(R::DelayFrom(1 * 3600) == 20 * 3600, "01:00 -> 21:00, 20 h");
	Check(R::DelayFrom(3 * 3600) == 18 * 3600, "03:00 -> 21:00 the same day (18 h), not 23:00");
	Check(R::DelayFrom(9 * 3600) == 24 * 3600, "09:00 -> 09:00 next day (24 h), not 05:00");
	Check(R::DelayFrom(-60) == R::DelayFrom(86400 - 60) && R::DelayFrom(86400 + 60) == R::DelayFrom(60), "the time of day wraps");

	// the words
	const std::string B5 = R::Body(5, "gate");
	Check(B5 == "Arin waits in Kessa, the Stilled City. Chapter Two \xC2\xB7 The Stilled City goes on when you return.", "part V: " + B5);
	Check(R::Body(2, "gorge") == "Arin waits in the Rimegorge. Chapter One \xC2\xB7 The Drowned Road goes on when you return.", "part II in the gorge: " + R::Body(2, "gorge"));
	Check(Has(R::Body(2, "dawn"), "in Ashen Pass, at dawn") && Has(R::Body(1, "complete"), "in Ashen Pass, at dawn"), "part II's start is Ashen Pass at dawn");
	Check(Has(R::Body(8, "rim"), "on Hallowmount"), "Hallowmount is stood on");
	Check(Has(R::Body(4, "complete"), "Kessa") && Has(R::Body(4, "complete"), "The Stilled City"), "a part's end names the next part");
	Check(R::Body(10, "summer") == "Arin waits in Ashen Pass. Epilogue \xC2\xB7 Embers goes on when you return.", "the Epilogue: " + R::Body(10, "summer"));
	Check(Has(R::Body(11, "start"), "Book Two \xC2\xB7 The Glowing Stone"), "Book Two names its chapter");
	Check(R::Body(12, "hold") == "Arin's road goes on. Book Two \xC2\xB7 The Unwaking Sea waits for you." && R::Body(11, "complete") == R::Body(12, "hold"), "and its second one by its own name: " + R::Body(12, "hold"));
	Check(R::Body(13, "road") == "Arin's road goes on. Book Two \xC2\xB7 The Tamarind Coast waits for you." && R::Body(12, "complete") == R::Body(13, "road"), "and its third: " + R::Body(13, "road"));
	Check(R::Body(14, "x") == "Arin's road goes on when you return.", "a part this build does not know names nothing");
	bool bNamesEvery = true, bShort = true, bClean = true;
	for (int P = 1; P <= 10; ++P)
	{
		const std::string Body = R::Body(P, "x");
		if (!Has(Body, LGCore::Book::PartName(P))) bNamesEvery = false;
		if (Body.size() > 110) bShort = false;
		for (const char* Word : { "AI", "tap", "notification", "Hey", "!", "We miss", "come back" }) if (Has(Body, Word)) bClean = false;
	}
	Check(bNamesEvery, "every part's reminder names that part");
	Check(bShort, "every body fits a lock screen (110 bytes or less)");
	Check(bClean, "the game's own voice: no app talk, no exclamation, no pleading");
	Check(std::string(R::Title) == "The ember still burns", "the title");

	// the permission's ask
	Check(R::AskDue(true, false, 2, 2, R::NotAsked), "launch 2, first part done, never asked: ask");
	Check(!R::AskDue(true, false, 1, 5, R::NotAsked), "never on the first launch");
	Check(!R::AskDue(true, false, 3, 1, R::NotAsked), "not before the first part is done");
	Check(!R::AskDue(true, true, 3, 3, R::NotAsked), "asked once on this install: never again by itself");
	Check(!R::AskDue(false, false, 3, 3, R::NotAsked), "switched off: never asked");
	Check(!R::AskDue(true, false, 3, 3, R::Allowed) && !R::AskDue(true, false, 3, 3, R::Refused) && !R::AskDue(true, false, 3, 3, R::Unknown), "only when the phone can still ask");

	// where it is asked: the title screen's own page, standing for a moment, and nowhere in play
	Check(R::AskHere(true, true, false, R::TitleSeconds) && R::AskHere(true, true, false, 60.0), "the title page, standing: ask");
	Check(!R::AskHere(false, true, false, 60.0) && !R::AskHere(false, false, false, 60.0), "never in play, a fight or a scene, however long");
	Check(!R::AskHere(true, false, false, 60.0), "not over another page (Settings, the paywall, the download)");
	Check(!R::AskHere(true, true, true, 60.0) && !R::AskHere(true, true, false, 0.5), "not over the loading screen, nor as the page comes up");
	// and never twice: Android still offers the question after one refusal
	Check(R::Known(R::NotAsked, false) == R::NotAsked && R::Known(R::NotAsked, true) == R::Refused, "asked once and not granted: refused, whatever the phone still offers");
	Check(R::Known(R::Allowed, true) == R::Allowed && R::Known(R::Refused, true) == R::Refused && R::Known(R::Unknown, true) == R::Unknown, "a granted permission is seen, later too (the phone's settings)");
	Check(!R::AskDue(true, true, 9, 9, R::Known(R::NotAsked, true)), "no second ask by any way");

	// the row
	Check(R::SettingsRow(true, R::Allowed) == "Story reminder   < On >" && R::SettingsRow(false, R::Allowed) == "Story reminder   < Off >", "the row: On / Off");
	Check(R::SettingsRow(true, R::Refused) == "Story reminder   < Blocked >", "the row says when the phone blocks it (1.0.50: short enough for its column; the line under the page says how to allow it)");
	Check(Has(R::RowHint(true, R::Refused), "device's settings") && Has(R::RowHint(true, R::Allowed), "Never more than one"), "the hint");

	// the wiring
	const std::string Ue5 = Argc > 1 ? Argv[1] : "..";
	const std::string Src = Ue5 + "/LastGod/Source/LastGod/";
	const std::string Rt = ReadFile(Src + "Private/LGReminderRuntime.cpp");
	Check(Has(Rt, "TEXT(\"lg.Reminder\"), 1,"), "lg.Reminder: on by default from 1.0.47 (off in 1.0.45 and 1.0.46)");
	Check(Has(Rt, "Reminder::Due(GOn, true, GAutomated, static_cast<int>(GPlayed), GPart, Cp, Perm)"), "the session's end runs the rule");
	Check(Has(Rt, "Reminder::DelayFrom(Local.GetHour() * 3600 + Local.GetMinute() * 60 + Local.GetSecond())"), "the delay from the local time of day");
	Check(Has(Rt, "ApplicationWillEnterBackgroundDelegate.AddLambda([] { SessionEnded(TEXT(\"background\")); })"), "scheduled when the game goes to the background");
	Check(Has(Rt, "GetApplicationWillTerminateDelegate().AddLambda([] { SessionEnded(TEXT(\"quit\")); })"), "and when it quits");
	Check(Has(Rt, "Cancel(TEXT(\"the game opened\"))") && Has(Rt, "Cancel(TEXT(\"the game is back\"))"), "cancelled when the game opens and when it comes back");
	Check(Has(Rt, "Cancel(TEXT(\"the game opened; the reminder is switched off\"))"), "switched off, an old pending one is still cancelled");
	Check(Has(Rt, "Reminder::AskDue(GOn, GAsked, GLaunch, Save ? FMath::Max(Save->Reached, Save->Chapter) : 0, Permission())") && Has(Rt, "GAsked = GetInt(TEXT(\"Asked\")) != 0;"), "the ask's rule");
	{
		// the only two asks: the Settings row the player switches on, and the title screen's, behind the backdrop check and the rule
		size_t Asks = 0;
		for (size_t At = Rt.find("\t\tAsk(TEXT("); At != std::string::npos; At = Rt.find("\t\tAsk(TEXT(", At + 1)) ++Asks;
		const size_t Title = Rt.find("Ask(TEXT(\"on the title screen\"))"), Backdrop = Rt.find("!Mode->IsMenuBackdrop()) { GTitleFor = 0.0; return; }"), Rule = Rt.find("if (!Reminder::AskHere(true, bPage, bLoading, GTitleFor)) return;");
		Check(Asks == 1 && Has(Rt, "if (Permission() == Reminder::NotAsked) Ask(TEXT(\"switched on in Settings\"));"), "two places ask: the title screen and the Settings row");
		Check(Title != std::string::npos && Backdrop < Rule && Rule < Title, "the title screen's ask comes after the backdrop check and the page's rule");
		Check(!Has(Rt, "AnyFoeAlive") && !Has(Rt, "NoteProgress"), "no ask in play is left");
	}
	Check(Has(Rt, "Reminder::Known(GPermission, GAsked)") && Has(Rt, "Reminder::Known(LGApple::ReminderPermission(), GAsked)"), "both phones' answers go through Known");
	Check(Has(Rt, "LGReview::IsPending() || LGReview::SecondsSinceAsk() < Reminder::AskAfterReviewSeconds"), "never on top of the store's rating card");
	Check(Has(Rt, "if (Mode->IsAutomated()) { GAutomated = true;"), "a bot-driven game never schedules or asks");
	const std::string Save = ReadFile(Src + "Private/LGSave.cpp");
	Check(Has(Save, "LGReminder::Init(!Settings || Settings->bReminder, IsBotRun() || ULGTutorialSubsystem::IsAutomatedRun());"), "started with the save subsystem, the Settings switch and a bot's run");
	Check(!Has(Save, "NoteProgress("), "a checkpoint asks nothing");
	Check(Has(ReadFile(Src + "Public/LGSave.h"), "UPROPERTY() bool bReminder = true;"), "the Settings field, on for every older file");
	const std::string Menu = ReadFile(Src + "Private/LGMenu.cpp");
	Check(Has(Menu, "if (LGReminder::Supported()) R.Add(UTF8_TO_TCHAR(LGCore::Reminder::SettingsRow("), "the Settings row, on a phone build with it on");
	Check(Has(Menu, "Set->bReminder = !Set->bReminder; LGReminder::SetEnabled(Set->bReminder);"), "the row switches it");
	Check(Has(ReadFile(Src + "Private/LGGameMode.cpp"), "LGReminder::Tick(this);"), "ticked by the game mode");
	const std::string Upl = ReadFile(Src + "LastGod_UPL.xml");
	Check(Has(Upl, "<addPermission android:name=\"android.permission.POST_NOTIFICATIONS\"/>"), "Android 13+: the notification permission is declared");
	Check(Has(Upl, "com.epicgames.unreal.LocalNotificationReceiver") && Has(Upl, "LG_REMINDER_ID = 4545") && R::AndroidId == 4545, "one fixed id through the engine's receiver");
	Check(Has(Upl, "PendingIntent.FLAG_UPDATE_CURRENT") && Has(Upl, "PendingIntent.FLAG_NO_CREATE") && Has(Upl, "N.cancel(LG_REMINDER_ID)"), "a new one replaces the pending one; cancel takes the alarm and a shown one");
	Check(Has(Upl, "android.os.Build.VERSION.SDK_INT &lt; 33) return;") && Has(Upl, "requestPermissions(new String[] { \"android.permission.POST_NOTIFICATIONS\" }"), "the ask only where Android has one (13+)");
	Check(Has(Upl, "\"local-notification-action\"") && Has(Upl, "\"local-notification-activationEvent\""), "all four extras the receiver needs");
	Check(Has(ReadFile(Src + "Android/res/values/lg_games.xml"), "<string name=\"UEPushChannel\">Story reminder</string>"), "the channel's name in the phone's settings");
	Check(Has(ReadFile(Ue5 + "/LastGod/Build/Android/res/drawable/ic_notification_simple.xml"), "android:fillColor=\"#FFFFFFFF\""), "a white status-bar icon");
	const std::string Mm = ReadFile(Src + "Private/IOS/LGApple.mm");
	Check(Has(Mm, "requestWithIdentifier:[NSString stringWithUTF8String:LGCore::Reminder::AppleId]") && std::string(R::AppleId) == "lg.reminder", "iOS: one fixed identifier");
	Check(Has(Mm, "triggerWithTimeInterval:") && Has(Mm, "repeats:NO"), "iOS: once, after the delay");
	Check(Has(Mm, "removePendingNotificationRequestsWithIdentifiers:Ids") && Has(Mm, "removeDeliveredNotificationsWithIdentifiers:Ids"), "iOS: cancel takes the pending and a shown one");
	Check(Has(Mm, "requestAuthorizationWithOptions:(UNAuthorizationOptionAlert | UNAuthorizationOptionSound)"), "iOS: the ask (no badge)");
	Check(Has(ReadFile(Src + "LastGod.Build.cs"), "\"UserNotifications\""), "iOS: the framework is linked");

	std::printf("reminder: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
