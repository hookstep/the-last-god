// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGReminder.h"
#include "LGCore/LGBook.h"
#include "LGCore/LGRules.h"

namespace LGCore
{
	namespace
	{
		const std::string ReminderDot = " \xC2\xB7 ";
		// where Arin stands in each part, as the sentence says it
		const char* const ReminderWhere[] = { "", "in Ashen Pass", "in the Rimegorge", "in the Cinderwood", "in the Stormteeth",
			"in Kessa, the Stilled City", "in the Undernight", "in the Long Hall", "on Hallowmount", "in the Starwound", "in Ashen Pass" };
	}

	bool Reminder::MidChapter(int Part, const std::string& Checkpoint)
	{
		if (IsBookTwo(Part)) return Part <= BookTwoLastChapter && Checkpoint != "complete";
		if (Part < Book::FirstPart || Part > Book::LastPart) return false;
		if (Checkpoint != "complete") return true;
		// an ending: the Epilogue's is the Book's, III / VI / IX close a chapter; any other part's leads on into the next
		return Part != Book::LastPart && !Book::EndsChapter(Part);
	}

	int Reminder::NextPart(int Part, const std::string& Checkpoint)
	{
		int To = Part;
		std::string Cp;
		ContinueTarget(Part, Checkpoint, To, Cp);
		if (Checkpoint == "complete" && To == Part && !IsBookTwo(Part) && Part < Book::LastPart) To = Part + 1;
		return To;
	}

	bool Reminder::Due(bool bOn, bool bSupported, bool bAutomated, int PlayedSeconds, int Part, const std::string& Checkpoint, int Permission)
	{
		return bOn && bSupported && !bAutomated && PlayedSeconds >= MinPlayedSeconds && MidChapter(Part, Checkpoint) && Permission != Refused && Permission != NotAsked;
	}

	int Reminder::DelayFrom(int LocalSecondOfDay)
	{
		const int Day = 24 * 3600;
		const int Now = ((LocalSecondOfDay % Day) + Day) % Day;
		const int Lands = (Now + DelaySeconds) % Day;
		if (Lands >= DayStart && Lands <= DayEnd) return DelaySeconds;
		// the night: back to 21:00 when that is still MinDelay away and nearer, else on to 09:00
		const int Back = Lands > DayEnd ? Lands - DayEnd : Lands + (Day - DayEnd);
		const int On = Lands < DayStart ? DayStart - Lands : Day - Lands + DayStart;
		if (DelaySeconds - Back >= MinDelaySeconds && Back <= On) return DelaySeconds - Back;
		return DelaySeconds + On;
	}

	std::string Reminder::Body(int Part, const std::string& Checkpoint)
	{
		const int N = NextPart(Part, Checkpoint);
		if (IsBookTwo(N) && *BookTwoName(N)) return "Arin's road goes on. Book Two" + ReminderDot + BookTwoName(N) + " waits for you.";
		if (N < Book::FirstPart || N > Book::LastPart) return "Arin's road goes on when you return.";
		std::string Where = ReminderWhere[N];
		// part II opens in Ashen Pass at dawn, then goes down into the Rimegorge
		if (N == 2 && (N != Part || Checkpoint == "dawn")) Where = "in Ashen Pass, at dawn";
		return "Arin waits " + Where + ". " + Book::ChapterCardLine(Book::ChapterOf(N)) + ReminderDot + Book::PartName(N) + " goes on when you return.";
	}

	bool Reminder::AskDue(bool bOn, bool bAskedBefore, int Launch, int Reached, int Permission)
	{
		return bOn && !bAskedBefore && Permission == NotAsked && Launch >= AskFromLaunch && Reached >= AskFromReached;
	}

	std::string Reminder::SettingsRow(bool bOn, int Permission)
	{
		const char* State = !bOn ? "Off" : Permission == Refused ? "Blocked" : "On";
		return std::string(RowLabel) + "   < " + State + " >";
	}

	const char* Reminder::RowHint(bool bOn, int Permission)
	{
		if (bOn && Permission == Refused) return "Notifications for the game are off in the device's settings: allow them there to get the reminder";
		return "One notification, about a day after you stop mid-chapter, naming where Arin waits. Never more than one";
	}
}
