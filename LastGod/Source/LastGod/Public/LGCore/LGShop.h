// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The open stand-in for the shop's rules. The part of the game that sells and checks purchases is not in this repository.
//
// Here nothing is for sale and nothing is asked: Chapter One (parts 1 to 3) can be played, and behind it stands one card that
// says where this repository ends. What the menu, the saves and the usage events ask of a shop is answered in this header:
//   CanPlay      a fixed answer: parts 1 to 3
//   Sells        a fixed answer: no
//   rows, texts  what the menu writes on the pages of Book Two and on the closing card
//   Product ...  the shapes of the data that a shop works with, so that the menu compiles. The catalogue is empty
// Who builds a game of his own on this can write his own shop behind the same names. Tests/LGShopTests.cpp holds it.
#pragma once

#include "LGCore/LGRules.h"

#include <map>
#include <set>
#include <string>
#include <vector>

namespace LGCore
{
	struct Shop
	{
		// --- what can be played
		static constexpr int LastPartHere = 3;      // Chapter One: the village, the gorge, the thorn wood
		static constexpr int BookOneLastPart = 10;
		static constexpr int BookTwoFirstPart = BookTwoFirstChapter;
		static constexpr int BookTwoChaptersLive = BookTwoLastChapter - BookTwoFirstChapter + 1;
		static bool CanPlay(int Part) { return Part <= LastPartHere; }

		// Store: a build with a shop in it. Open: this repository
		enum class EBuild { Store, Open };
		static bool Sells(EBuild B) { return B == EBuild::Store; }
		static bool ShowsAccount(EBuild B) { return B == EBuild::Store; }   // the optional sign-in's row in Settings
		static bool EndsWithCard(EBuild B) { return B == EBuild::Open; }    // the closing card stands behind Chapter One
		static bool PartNotHere(EBuild B, int Part) { return B == EBuild::Open && !CanPlay(Part); }
		// a start asked for from outside the menus (a map option): a part that is not here opens Chapter One
		static int StartPart(EBuild B, int Part) { return PartNotHere(B, Part) ? 1 : Part; }
		static bool StartHeld(EBuild B, int Part) { return StartPart(B, Part) != Part; }
		static bool ShowsContinue(EBuild B, bool bTargetPlayable) { return B == EBuild::Store || bTargetPlayable; }

		// --- the words
		static constexpr const char* EndCardTitle = "The story goes on in the game";
		static constexpr const char* EndCardBody = "This repository ends here, with Chapter One. The later chapters are in the released game.";
		static constexpr const char* EndCardRow = "Back";
		static constexpr const char* NotHereTag = "   (not in this repository)";
		static constexpr const char* BookTwoEntryRow = "Book Two";
		static std::string BookTwoEntry(EBuild B) { return B == EBuild::Open ? std::string(BookTwoEntryRow) + NotHereTag : std::string(BookTwoEntryRow); }
		static std::string ChapterRow(EBuild B, int FirstPart, const std::string& Row, const std::string& Title) { return PartNotHere(B, FirstPart) ? Title + NotHereTag : Row; }
		static std::string ChapterName(int Part) { return BookTwoName(Part); }
		static std::string BookTwoBlurb(EBuild) { return "Across the sea, a second star fell. Book Two follows Arin south."; }

		// --- the shapes of a shop's data. Nothing is for sale here
		enum class EKind { Unlock, Blade, Trail, Outfit };
		struct Product
		{
			const char* Id;       // the store's id for it
			const char* Name;     // what the row shows
			EKind Kind;
			const char* PriceInr; // list prices as text
			const char* PriceUsd;
			const char* Card;     // one line under the row
			float Tint[3];        // the colour, 0..1
		};
		static const std::vector<Product>& Catalogue() { static const std::vector<Product> Empty; return Empty; }
		static const Product* Find(const std::string& Id)
		{
			for (const Product& P : Catalogue()) if (Id == P.Id) return &P;
			return nullptr;
		}
		static constexpr const char* FullGameId = "full_game";
		static constexpr const char* DefaultBlade = "bld_default";
		static constexpr const char* DefaultTrail = "trl_default";
		static constexpr const char* DefaultOutfit = "out_default";
		static bool IsDefault(const std::string& Id) { return Id == DefaultBlade || Id == DefaultTrail || Id == DefaultOutfit; }
		struct Owned
		{
			std::set<std::string> Ids;
			bool Has(const std::string& Id) const { return IsDefault(Id) || Ids.count(Id) > 0; }
		};
		struct Equipped
		{
			std::string Blade = DefaultBlade, Trail = DefaultTrail, Outfit = DefaultOutfit;
		};

		// how a purchase or a restore stands
		enum class EFlow { Idle, Asking, Pending, Done, Cancelled, Failed, RestoreCancelled, Restored, NothingToRestore };
		static std::string FlowLine(EFlow F) { return F == EFlow::Idle ? "" : "There is no store in this build."; }

		// the page's rows
		enum class ERow { Product, Try, TryArmed, Defaults, Restore, Back };
		struct FRow
		{
			std::string Text;
			ERow Act = ERow::Back;
			std::string Id; // the product the row is about
		};
		static constexpr const char* RestoreRow = "Restore purchases";
		static std::vector<std::string> BookTwoRows(EBuild B, const Owned&, int)
		{
			static const char* const Roman[] = { "I", "II", "III", "IV", "V", "VI", "VII", "VIII", "IX", "X" };
			std::vector<std::string> R;
			for (int N = 0; N < BookTwoChaptersLive && N < 10; ++N)
				R.push_back(std::string("Book Two \xC2\xB7 Chapter ") + Roman[N] + " \xC2\xB7 " + ChapterName(BookTwoFirstPart + N) + (B == EBuild::Open ? NotHereTag : ""));
			R.push_back(EndCardRow);
			return R;
		}
		static std::vector<std::string> BookTwoRowsUnsold() { return BookTwoRows(EBuild::Open, Owned(), 0); }
		static std::string BookTwoSelectRow(int Part, const Owned& O, bool, const std::string&) { return BookTwoRows(EBuild::Store, O, 0)[static_cast<size_t>(Part - BookTwoFirstPart)]; }
		static bool BookTwoPartOpen(int, int) { return false; }
		static std::string PaywallTitle() { return EndCardTitle; }
		static std::string PaywallBody() { return EndCardBody; }
		static std::string PaywallBuyRow(const std::string&) { return EndCardRow; }
		static constexpr const char* PaywallLaterRow = "Not now";
		static bool PaywallPlaysOn(int PaywallPart) { return PaywallPart > 0 && PaywallPart != BookTwoFirstPart; }
		static bool ShowsBookTwoPreview(EBuild, bool, bool) { return false; }
		static constexpr const char* BookTwoPreviewLine = "Book Two";
		static constexpr const char* BookTwoPreviewArt = "";
		static constexpr float BookTwoPreviewWide = 640.f, BookTwoPreviewHigh = 1096.f, BookTwoPreviewShare = 0.62f; // (three 16:9 stills, one over the other)

		// --- a picture of the marked row, down the right of the page. The box is real, the pictures are not here
		static constexpr float SwatchBack = 0.35f, SwatchBand = 0.34f;
		struct FPreview
		{
			bool bShow = false, bArt = false;
			std::string Art, Name, Card;
			float Swatch[3] = { 0.f, 0.f, 0.f };
		};
		static FPreview PreviewOf(const std::string&, bool) { return FPreview(); }
		static std::string PreviewArt(const std::string&) { return std::string(); }
		static std::string PreviewRowId(const FRow&) { return std::string(); }
		static bool ShowsItemPreview(EBuild, bool, int) { return false; }
		struct FStrip
		{
			float X = 0.f, Y = 0.f, W = 0.f, H = 0.f;
			bool Has(float Px, float Py) const { return Px >= X && Px < X + W && Py >= Y && Py < Y + H; }
		};
		// the box from the screen's centre: at the right margin, Drop under the middle
		static FStrip PreviewStrip(float ScreenW, float ScreenH, float Margin, float Drop)
		{
			FStrip S;
			S.H = ScreenH * BookTwoPreviewShare;
			S.W = S.H * BookTwoPreviewWide / BookTwoPreviewHigh;
			S.X = ScreenW * 0.5f - Margin - S.W;
			S.Y = -S.H * 0.5f + Drop;
			return S;
		}
		static float PreviewColumn(float ColW, int, float, float, const FStrip&, float) { return ColW; }
		static bool PreviewFits(float ListRight, const FStrip& S, float Gap) { return ListRight <= S.X - Gap + 0.5f; }
		static constexpr const char* ShopNote = "";
		static constexpr const char* ShopTapHint = "";
		static std::string ShopCard(const FRow&, bool) { return std::string(); }
		static bool TapOnlyMarks(const FRow&, const std::string&, const Owned&, double) { return true; }

		// --- one free fight with a blade: not here
		struct FTry
		{
			std::set<std::string> Used;
			std::string Id;
		};
		static std::string TryNext(const std::string& Id, int, const Owned&, const FTry&) { return Id; }
		static std::string TryOfferTitle(const Product& P, bool) { return P.Name; }
		static std::string TryOfferBuyRow(const std::string&) { return EndCardRow; }
		static constexpr const char* TryOfferLaterRow = PaywallLaterRow;
		static constexpr const char* TryOfferOwnedRow = EndCardRow;
		static constexpr const char* TryOfferNote = "";
	};
}
