// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the story reminder. One local notification, about 20 hours after a session that ended with the story mid-chapter,
// in the game's own voice, naming the part Continue opens. Never more than one pending (one fixed id: a new one replaces
// it), cancelled whenever the game opens, off in Settings with one row. The OS permission (Android 13+, iOS) is asked on the
// title screen, from the second launch on and after the first part is done, never in play or a scene; the Settings row asks
// too when it is switched on. Once in all, whichever comes first.
// The rules here are engine-free (Tests/LGReminderTests.cpp); LGReminderRuntime.cpp runs them, LastGod_UPL.xml (Android) and
// IOS/LGApple.mm (iOS) schedule and cancel.
#pragma once

#include <string>

namespace LGCore
{
	struct Reminder
	{
		// the delay, and the hours it never lands in (local time): a reminder due between 21:00 and 09:00 moves to the
		// nearer edge of the day, never sooner than MinDelay after the session's end (so 16 to 29 h, 20 h most days)
		static constexpr int DelaySeconds = 20 * 3600;
		static constexpr int MinDelaySeconds = 16 * 3600, MaxDelaySeconds = 29 * 3600;
		static constexpr int DayStart = 9 * 3600, DayEnd = 21 * 3600;
		// a session that only opened the menu is no session in the story: this much play in a part first
		static constexpr int MinPlayedSeconds = 60;
		// the platform ids: Android's notification / PendingIntent request code, iOS's request identifier
		static constexpr int AndroidId = 4545;
		static constexpr const char* AppleId = "lg.reminder";
		static constexpr const char* ActivationEvent = "lg_reminder";

		// the OS permission as the platform reports it
		enum EPermission { Unknown = -2, Refused = -1, NotAsked = 0, Allowed = 1 };

		// the save's part and checkpoint: true when Continue opens a part in the middle of a chapter of the Book. False with
		// no story (part 0), at a chapter's end (III, VI, IX "complete": the chapter is done), after the Epilogue, and after
		// a finished Book Two chapter (the next one is not out yet)
		static bool MidChapter(int Part, const std::string& Checkpoint);
		// the part Continue opens from that save (the one the reminder names)
		static int NextPart(int Part, const std::string& Checkpoint);
		// this session's end schedules the reminder: switched on, a phone build, nobody's bot, enough play, mid-chapter, and
		// the phone lets the game notify (Unknown: iOS has not answered yet, and drops it itself if not allowed)
		static bool Due(bool bOn, bool bSupported, bool bAutomated, int PlayedSeconds, int Part, const std::string& Checkpoint, int Permission);
		// seconds from the session's end (its local time of day, 0..86399) to the reminder
		static int DelayFrom(int LocalSecondOfDay);
		// the words: the title, and the body naming the place and the part ("Arin waits in the Rimegorge. Chapter One ·
		// The Drowned Road goes on when you return.")
		static constexpr const char* Title = "The ember still burns";
		static std::string Body(int Part, const std::string& Checkpoint);

		// the OS permission is asked now: switched on, never asked on this install, the OS can still ask, not the first
		// launch, and the first part is done (Reached is the save's furthest part)
		static bool AskDue(bool bOn, bool bAskedBefore, int Launch, int Reached, int Permission);
		static constexpr int AskFromLaunch = 2, AskFromReached = 2;
		// and where: only the title screen's own page, once it has stood for TitleSeconds with nothing over it (the
		// phone's question came up in play before, at the start of Mardun's fight). Clear of a store's own card
		static bool AskHere(bool bTitleScreen, bool bTitlePage, bool bLoading, double PageSeconds)
		{
			return bTitleScreen && bTitlePage && !bLoading && PageSeconds >= TitleSeconds;
		}
		static constexpr double TitleSeconds = 2.0;
		static constexpr double AskAfterReviewSeconds = 60.0;
		// the permission as the game goes by it. Android says "can still ask" after one refusal: the game asked once
		// and never does again, so to it that is Refused, and the Settings row says where to allow it
		static int Known(int PhoneSays, bool bAskedBefore) { return PhoneSays == NotAsked && bAskedBefore ? static_cast<int>(Refused) : PhoneSays; }

		// Settings: "Story reminder   < On >"; the hint names what it sends, or that the phone blocks it
		static constexpr const char* RowLabel = "Story reminder";
		static std::string SettingsRow(bool bOn, int Permission);
		static const char* RowHint(bool bOn, int Permission);
	};
}
