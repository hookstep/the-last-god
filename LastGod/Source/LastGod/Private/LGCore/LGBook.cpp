// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGBook.h"
#include "LGCore/LGRules.h"

namespace LGCore
{
	namespace
	{
		const char* const BookRoman[] = { "", "I", "II", "III", "IV", "V", "VI", "VII", "VIII", "IX", "X" };
		const char* const BookParts[] = { "", "First Ember", "The Drowned Road", "The Hearthmother's Ashes", "The Stormteeth",
			"The Stilled City", "The Undernight", "The Long Hall", "The Pale Host", "The Seven Thrones", "Embers" };
		const char* const BookPlaces[] = { "", "Ashen Pass", "The Rimegorge", "The Cinderwood", "The Stormteeth",
			"Kessa, the Stilled City", "The Undernight", "The Long Hall", "Hallowmount", "The Starwound", "Ashen Pass, in summer" };
		const char* const BookWords[] = { "", "One", "Two", "Three" };
		const char* const BookChapterNames[] = { "", "First Ember", "The Veil-Thorns", "The Seven Thrones", "Embers" };
		const std::string BookDot = " \xC2\xB7 ";
		bool ValidPart(int P) { return P >= Book::FirstPart && P <= Book::LastPart; }
	}

	int Book::ChapterOf(int Part)
	{
		if (!ValidPart(Part)) return 0;
		return Part == 10 ? 4 : (Part - 1) / 3 + 1;
	}

	int Book::FirstPartOf(int C) { return C >= 1 && C <= 3 ? (C - 1) * 3 + 1 : C == 4 ? 10 : 0; }
	int Book::LastPartOf(int C) { return C >= 1 && C <= 3 ? C * 3 : C == 4 ? 10 : 0; }

	std::string Book::ChapterCardLine(int C) { return C >= 1 && C <= 3 ? std::string("Chapter ") + BookWords[C] : C == 4 ? "Epilogue" : ""; }
	std::string Book::ChapterCardSub(int C) { return C >= 1 && C <= 4 ? BookChapterNames[C] : ""; }
	std::string Book::ChapterTitle(int C) { return C >= 1 && C <= 4 ? ChapterCardLine(C) + BookDot + ChapterCardSub(C) : ""; }

	std::string Book::PartName(int Part) { return ValidPart(Part) ? BookParts[Part] : ""; }
	std::string Book::PlaceOf(int Part) { return ValidPart(Part) ? BookPlaces[Part] : ""; }

	std::string Book::PlaceOfStart(int Part, const std::string& PartFile)
	{
		if (Part == 2) return PartFile.find("dawn") != std::string::npos ? "Ashen Pass, at dawn" : "The Rimegorge";
		return PlaceOf(Part);
	}

	Book::Card Book::CardFor(int Part, const std::string& PartFile, const std::string& Title, const std::string& Sub)
	{
		Card C;
		C.Title = Title;
		C.Sub = Sub;
		// only the shipped "Chapter <roman>" cards change; the credits ("THE LAST GOD", "Thank you for playing") stay
		if (!ValidPart(Part) || Title != std::string("Chapter ") + BookRoman[Part]) return C;
		if (StartsChapter(Part))
		{
			C.Kind = ECard::Chapter;
			C.Title = ChapterCardLine(ChapterOf(Part));
			C.Sub = ChapterCardSub(ChapterOf(Part));
			return C;
		}
		C.Kind = ECard::Place;
		C.Title = PlaceOfStart(Part, PartFile);
		C.Sub.clear();
		C.Seconds = 2.5f;
		return C;
	}

	std::string Book::PartStamp(int EndedPart)
	{
		if (!ValidPart(EndedPart) || EndedPart == LastPart || EndsChapter(EndedPart)) return "";
		return PlaceOf(EndedPart) + BookDot + "done";
	}

	std::string Book::PlayTime(float Seconds)
	{
		const int Min = Seconds > 0.f ? int(Seconds / 60.f + 0.5f) : 0;
		if (Min < 60) return std::to_string(Min) + " min";
		const int M = Min % 60;
		return std::to_string(Min / 60) + " h " + (M < 10 ? "0" : "") + std::to_string(M) + " min";
	}

	Book::Card Book::CompleteCard(int EndedPart, float PlaySeconds)
	{
		Card C;
		if (!EndsChapter(EndedPart)) return C;
		const int B = ChapterOf(EndedPart);
		C.Kind = ECard::Chapter;
		C.Title = ChapterCardLine(B) + " complete";
		C.Sub = ChapterCardSub(B) + BookDot + PlayTime(PlaySeconds) + " played";
		return C;
	}

	std::string Book::ContinueRow(int Part, const std::string& Checkpoint, bool bBookComplete)
	{
		if (IsBookTwo(Part) && *BookTwoName(Part)) return "Continue  (Book Two" + BookDot + BookTwoName(Part) + ")";
		if (!ValidPart(Part)) return "Continue";
		if (bBookComplete) return "Continue  (Book One complete: replay the Epilogue)";
		std::string Place = PlaceOf(Part);
		if (Part == 1) Place = PartName(1);
		if (Part == 2) Place = Checkpoint == "dawn" ? "Ashen Pass, at dawn" : "The Rimegorge";
		return "Continue  (" + ChapterCardLine(ChapterOf(Part)) + BookDot + Place + ")";
	}

	std::string Book::ContinueRowOfSave(int SavedPart, const std::string& SavedCheckpoint)
	{
		int To = SavedPart;
		std::string Cp;
		ContinueTarget(SavedPart, SavedCheckpoint, To, Cp);
		// (story flow: Book Two's last chapter so far, finished, plays again from its start; the row says so, so its
		// opening is never an unexplained jump back. A finished chapter with one after it reads as that one)
		if (IsBookTwo(SavedPart) && SavedCheckpoint == "complete" && To == SavedPart)
			return "Continue  (Book Two" + BookDot + BookTwoName(To) + ", complete: play it again)";
		return ContinueRow(To, Cp, IsPartComplete(SavedPart, SavedCheckpoint));
	}

	int Book::PartsReachedIn(int C, int ReachedPart)
	{
		const int F = FirstPartOf(C), L = LastPartOf(C);
		if (!F || ReachedPart < F) return 0;
		return (ReachedPart < L ? ReachedPart : L) - F + 1;
	}

	std::string Book::SelectRow(int C, int ReachedPart)
	{
		if (C < 1 || C > Chapters) return "";
		if (!SelectRowOpen(C, ReachedPart)) return ChapterTitle(C) + "   (not reached)";
		const int Total = LastPartOf(C) - FirstPartOf(C) + 1;
		if (Total == 1) return ChapterTitle(C);
		return ChapterTitle(C) + "   (" + std::to_string(PartsReachedIn(C, ReachedPart)) + "/" + std::to_string(Total) + " parts)";
	}

	std::string Book::PartRow(int Part) { return ValidPart(Part) ? std::string(BookRoman[Part]) + BookDot + BookParts[Part] : ""; }

	std::string Book::TitleBlurb()
	{
		// "Book One: Chapter One · First Ember, from Ashen Pass to the Cinderwood. Chapter Two · The Veil-Thorns ..."
		return std::string("A carpenter's son, a chain of seven gods' shackles,\nand a father somewhere beyond the Veil.\n\n")
			+ "Book One. " + ChapterTitle(1) + ": Ashen Pass to the Cinderwood.\n"
			+ ChapterTitle(2) + ": the Stormteeth to the Undernight.\n"
			+ ChapterTitle(3) + ": beyond the Veil.   " + ChapterCardLine(4) + ": home.";
	}

	bool Book::ShowProgressKept(bool bHasSave, bool bSeen, int Chapter, int Reached)
	{
		return bHasSave && !bSeen && (Chapter > 1 || Reached > 1);
	}
}
