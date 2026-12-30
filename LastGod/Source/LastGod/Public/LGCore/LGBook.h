// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Book One told in three chapters and an epilogue.
// Presentation only: the ten shipped parts keep their maps, chapter numbers (ULGSaveGame::Chapter 1..10), checkpoint ids
// and bot keys. Only what the player reads changes: the title cards, Chapter Select, the Continue row, a place card at
// the parts that no longer open a chapter, a part stamp, a chapter-complete card, and a one-time "progress kept" toast.
// Engine-free so Tests/run-tests.sh checks it.
#pragma once

#include <string>

namespace LGCore
{
	struct Book
	{
		static constexpr int FirstPart = 1, LastPart = 10;
		static constexpr int Chapters = 4; // One, Two, Three, the Epilogue

		// 1..3 = Chapter One..Three, 4 = the Epilogue, 0 = not a Book One part
		static int ChapterOf(int Part);
		static int FirstPartOf(int BookChapter);
		static int LastPartOf(int BookChapter);
		// "Chapter One · First Ember" ... "Epilogue · Embers"
		static std::string ChapterTitle(int BookChapter);
		// the card's two lines: "Chapter One" / "First Ember", "Epilogue" / "Embers"
		static std::string ChapterCardLine(int BookChapter);
		static std::string ChapterCardSub(int BookChapter);
		// the shipped part's own name ("The Stilled City") and the place a part plays in ("Kessa, the Stilled City")
		static std::string PartName(int Part);
		static std::string PlaceOf(int Part);
		// part II has two maps: its dawn ruins (the part's start, chapter2_dawn) and the gorge (chapter2)
		static std::string PlaceOfStart(int Part, const std::string& PartFile);

		static bool StartsChapter(int Part) { return Part == 1 || Part == 4 || Part == 7 || Part == 10; }
		static bool EndsChapter(int Part) { return Part == 3 || Part == 6 || Part == 9; }

		// what a data chapter's "title" action becomes. Chapter = the full centred card (5 s, at parts I, IV, VII, X),
		// Place = a place card in the lower left (2.5 s), Keep = shown as written (the credits)
		enum class ECard { Keep, Chapter, Place };
		struct Card { ECard Kind = ECard::Keep; std::string Title, Sub; float Seconds = 5.f; };
		static Card CardFor(int Part, const std::string& PartFile, const std::string& Title, const std::string& Sub);
		// the art behind a centred card, by its lines ("Ch1", "Ch2", "Ch3", "Ep", "B2"; "" = none: the credits)
		static const char* CardArt(const std::string& Title, const std::string& Sub)
		{
			auto Has = [](const std::string& S, const char* W) { return S.find(W) != std::string::npos; };
			// (the last card of Book One's credits: the scene stays)
			if (Title == "Book Two begins") return "";
			// the third chapter of Book Two has a picture of its own, the red shore under the carved face (the war beast in its
			// gorge stood behind "The Tamarind Coast"). "Next" keeps the picture of the chapter it closes: the two cards are one after the
			// other. (LGHUD shows B2 while the picture is not in the game)
			if (Title.rfind("Next \xC2\xB7 Chapter IV", 0) == 0 || (Has(Title, "Book Two") && Has(Title, "Chapter III"))) return "B2C3";
			if (Has(Title, "Book Two") || Has(Sub, "Book Two") || Title == "Chapter I" || Title.rfind("Chapter I \xC2\xB7", 0) == 0) return "B2";
			// (part 12: "Next · Chapter II, The Unwaking Sea" and its like: only Book Two's chapters hand on with such a card, Book
			// One's next part has a page of its own. Without this the picture goes out halfway through the closing cards)
			if (Title.rfind("Next \xC2\xB7 Chapter ", 0) == 0) return "B2";
			if (Title.rfind("Chapter One", 0) == 0) return "Ch1";
			if (Title.rfind("Chapter Two", 0) == 0) return "Ch2";
			if (Title.rfind("Chapter Three", 0) == 0) return "Ch3";
			if (Title.rfind("Epilogue", 0) == 0 || Title == "Chapter X") return "Ep";
			return "";
		}

		// how far down the screen the words of a card stand (a share of its height; the band reaches from 0.049 over it to
		// 0.09 under it). In the middle they lay over a face in two of the pictures: there they stand clear of it
		static constexpr float CardWords = 0.42f, CardBandUp = 0.0491f, CardBandDown = 0.0899f;
		static float CardWordsY(const std::string& Art) { return Art == "Ep" ? 0.33f : Art == "B2C3" ? 0.488f : CardWords; }

		// the stamp shown when the next part opens: "The Rimegorge · done" ("" when the part ended a chapter: that has its card)
		static std::string PartStamp(int EndedPart);
		// the chapter-complete card at the end of III, VI and IX: "Chapter One complete" / "First Ember · 1 h 04 min played"
		static Card CompleteCard(int EndedPart, float PlaySeconds);
		static std::string PlayTime(float Seconds); // "38 min", "1 h 04 min"

		// the title menu's Continue row: "Continue  (Chapter Two · Kessa, the Stilled City)"; Part/Checkpoint are what
		// LGCore::ContinueTarget resolves to. Always starts with "Continue" (the menu and the bots pick it by that)
		static std::string ContinueRow(int ContinuePart, const std::string& Checkpoint, bool bBookComplete);
		// the row for a save as it stands (its part and checkpoint, resolved by LGCore::ContinueTarget); a finished Book
		// Two chapter says it plays again from its start
		static std::string ContinueRowOfSave(int SavedPart, const std::string& SavedCheckpoint);

		// Chapter Select: one row per Book chapter (unreached ones say so), the parts of an opened chapter (only the parts
		// reached), and a locked "Book Two · Coming soon" card that cannot be opened (nothing is sold: it is not built yet)
		static std::string SelectRow(int BookChapter, int ReachedPart);
		static bool SelectRowOpen(int BookChapter, int ReachedPart) { return BookChapter >= 1 && BookChapter <= Chapters && FirstPartOf(BookChapter) <= ReachedPart; }
		static int PartsReachedIn(int BookChapter, int ReachedPart); // how many of the chapter's parts the player can replay
		static std::string PartRow(int Part);                        // "IV · The Stormteeth"
		static constexpr const char* ComingSoonRow = "Book Two \xC2\xB7 Coming soon  (locked)";
		static bool IsComingSoonRow(const std::string& Row) { return Row.find("Coming soon") != std::string::npos; }

		// the title screen's blurb under its rows, in the Book's chapters (it still said "Part 1 / Part 2")
		static std::string TitleBlurb();

		// the one-time toast for a player whose save was written before the Book was told in three chapters
		static constexpr const char* ProgressKeptToast = "Book One is now told in three chapters. Your progress is kept.";
		// bSeen = ULGSaveGame::bBookChaptersSeen (false in every save written before 1.0.31; a new game sets it)
		static bool ShowProgressKept(bool bHasSave, bool bSeen, int Chapter, int Reached);
		// when it shows (it was drawn behind the one-time "new controls" card and lost): None, Now at the
		// part's start, or AfterCard = kept until that card is answered, then shown (the card goes first)
		enum class EToastWhen { None, Now, AfterCard };
		static EToastWhen ProgressKeptWhen(bool bDue, bool bCardPending) { return !bDue ? EToastWhen::None : bCardPending ? EToastWhen::AfterCard : EToastWhen::Now; }
		// it speaks of Book One: shown only in one of Book One's parts (a Book Two part, Chapter Select's QA starts included,
		// leaves it for later)
		static bool ProgressKeptIn(int Part) { return Part >= FirstPart && Part <= LastPart; }
	};
}
