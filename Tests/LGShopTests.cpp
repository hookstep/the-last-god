// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The open stand-in for the shop (LGCore/LGShop.h): Chapter One can be played, nothing is sold, and the menu always has a
// page to show and a row that leads back. Run by Tests/run-tests.sh.
#include "LGCore/LGShop.h"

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
static std::string ReadFile(const std::string& Path)
{
	std::ifstream F(Path);
	std::stringstream S;
	S << F.rdbuf();
	return S.str();
}
static bool Has(const std::string& Hay, const std::string& Needle) { return Hay.find(Needle) != std::string::npos; }

int main(int Argc, char** Argv)
{
	using LGCore::Shop;
	using B = Shop::EBuild;
	const std::string Src = std::string(Argc > 1 ? Argv[1] : ".") + "/LastGod/Source/LastGod/";

	// --- what can be played
	for (int Part = 1; Part <= 13; ++Part)
	{
		const std::string P = " (part " + std::to_string(Part) + ")";
		Check(Shop::CanPlay(Part) == (Part <= 3), "Chapter One can be played, the rest is not here" + P);
		Check(Shop::StartPart(B::Open, Part) == (Part <= 3 ? Part : 1) && Shop::StartHeld(B::Open, Part) == (Part > 3), "a start from outside never opens a part that is not here" + P);
		Check(Shop::StartPart(B::Store, Part) == Part, "a build with a shop starts what was asked" + P);
	}
	Check(Shop::ShowsContinue(B::Open, true) && !Shop::ShowsContinue(B::Open, false), "Continue stands on the title page only where it can go on");

	// --- nothing is sold
	Check(Shop::Catalogue().empty() && !Shop::Find(Shop::FullGameId) && !Shop::Sells(B::Open) && !Shop::ShowsAccount(B::Open), "the catalogue is empty and nothing is for sale");
	Check(Shop::Owned().Has(Shop::DefaultBlade) && !Shop::Owned().Has(Shop::FullGameId), "his own blade is his, and nothing else is owned");
	Check(Shop::FlowLine(Shop::EFlow::Idle).empty() && !Shop::FlowLine(Shop::EFlow::Failed).empty(), "a quiet store says nothing, one that is asked says that it is not there");

	// --- the pages
	const auto Rows = Shop::BookTwoRows(B::Open, Shop::Owned(), 0);
	Check(Rows.size() == static_cast<size_t>(Shop::BookTwoChaptersLive) + 1 && Rows.back() == "Back", "Book Two: its chapters, then the way back");
	for (size_t I = 0; I + 1 < Rows.size(); ++I)
		Check(Has(Rows[I], Shop::ChapterName(Shop::BookTwoFirstPart + static_cast<int>(I))) && Has(Rows[I], Shop::NotHereTag), "a chapter of Book Two says that it is not here: " + Rows[I]);
	Check(Shop::ChapterRow(B::Open, 1, "row", "Chapter One") == "row" && Has(Shop::ChapterRow(B::Open, 4, "row", "Chapter Two"), Shop::NotHereTag), "Chapter Select: Chapter One as it is, the later ones marked");
	Check(Shop::EndsWithCard(B::Open) && *Shop::EndCardTitle && Has(Shop::EndCardBody, "Chapter One"), "the closing card has words");
	const Shop::FStrip S = Shop::PreviewStrip(2400.f, 1080.f, 80.f, 12.f);
	Check(S.X + S.W <= 1200.f - 80.f + 0.01f && S.H < 1080.f && S.Has(S.X + 1.f, S.Y + 1.f) && !S.Has(S.X - 1.f, S.Y), "the picture's box stands inside the screen, at its right margin");

	// --- the menu asks these rules
	const std::string Menu = ReadFile(Src + "Private/LGMenu.cpp"), Mode = ReadFile(Src + "Private/LGGameMode.cpp"), Save = ReadFile(Src + "Private/LGSave.cpp");
	Check(Has(Menu, "LGCore::Shop::EndsWithCard(LGShopRuntime::Build())") && Has(Menu, "LGCore::Shop::EndCardRow") && Has(Menu, "LGCore::Shop::EndCardBody"), "the menu shows the closing card with its row");
	Check(Has(Menu, "!LGCore::Shop::Sells(LGShopRuntime::Build())))"), "the title page has no Shop row where nothing is sold");
	Check(Has(Menu, "|| LGCore::Shop::PartNotHere(LGShopRuntime::Build(), LGCore::Book::FirstPartOf(C))"), "a chapter that is not here cannot be opened");
	Check(Has(Mode, "LGCore::Shop::StartHeld(LGShopRuntime::Build(), Chapter)"), "the game mode holds a start to what is here");
	Check(Has(Save, "if (!LGShopRuntime::CanPlay(Chapter))"), "every way into a chapter asks CanPlay");

	std::printf("shop: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
