// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// gameplay: engine-free checks of the Story / Warrior choice (LGCore/LGDifficulty.h), Veyr's three phases
// (LGCore/LGVeyr.h), Chapter One's puzzles P2-P4, the secrets and the chapter card's counts (LGCore/LGPuzzleCore.h), the
// father's face (LGCore/LGFace.h lids and rest), and the data that carries them: Content/Data/Chapters/chapter2.json and
// chapter3.json (the puzzle beats, their checkpoints, goal-not-method objective lines, the pieces' items, the hint
// lines), chapter1.json (Veyr's turn lines) and Faces.json (the father's cues). Built and run by Tests/run-tests.sh.
#include "LGCore/LGDifficulty.h"
#include "LGCore/LGFace.h"
#include "LGCore/LGPuzzleCore.h"
#include "LGCore/LGVeyr.h"
#include "LGCore/LGFXCap.h"
#include "LGCore/LGMenuLayout.h"
#include "LGCore/LGMenuValues.h"
#include "LGMenuFont.h"
#include "LGCore/LGAccount.h"
#include "LGCore/LGEvents.h"
#include "LGCore/LGReminder.h"
#include "LGCore/LGTier.h"
#include "LGCore/LGGraphics.h"
#include "LGCore/LGGraphicsPreset.h"
#include "LGCore/LGBook.h"
#include "LGCore/LGPropRules.h"
#include "LGCore/LGRules.h"

#include <cmath>
#include <cstring>
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace LGCore;

namespace
{
	int Checks = 0, Failures = 0;
	std::string Group;
	void Check(bool bOk, const std::string& What)
	{
		++Checks;
		if (bOk) return;
		if (++Failures <= 80) std::printf("  FAIL [%s] %s\n", Group.c_str(), What.c_str());
	}
	std::string Num(double X) { char B[32]; std::snprintf(B, sizeof B, "%.3f", X); return B; }
	std::string Read(const std::string& Path)
	{
		std::ifstream F(Path);
		std::stringstream S;
		S << F.rdbuf();
		return S.str();
	}
	bool Near(double A, double B, double Eps = 1e-3) { return std::fabs(A - B) <= Eps; }
}

int main(int Argc, char** Argv)
{
	const std::string Ue5 = Argc > 1 ? Argv[1] : ".";

	// touch rows >= 48 dp (40 dp on the 15-row page), text ~18 sp, on the phones the gate covers and an iPhone 16 Pro
	// Max-class screen 1.0.34 r45 every centred card has its own art, the credits none
	{
		namespace ML = LGCore::MenuLayout;
		Check(ML::FitFont(33, 20, 1000.f, 2.47f) == 33, "a short row keeps its size");
		Check(ML::FitFont(33, 60, 1000.f, 2.47f) < 33 && ML::FitFont(33, 60, 1000.f, 2.47f) * 4.f / 3.f / 2.47f >= 13.9f, "a long row shrinks to fit, not under 14 sp");
	}
	// (a player walked through the village's rocks and huts): the scenery kinds that stop a body
	Group = "solid props";
	{
		namespace PR = LGCore::PropRules;
		for (const char* M : { "SM_rocky_snow_pile_xfwgbg0qx", "SM_rocky_snow_pile_vcytca0fa", "SM_ice_cliff_veipbcmcb", "SM_ice_cliff_uhpocesfa", "SM_massive_tundra_rock_formation_wd4icipcb", "new-boulder-01", "cabin_3", "SM_wooden_barrel_tmgpcg2fa", "fence_run", "SM_mossy_stone_wall_ujyjbehqx", "sled", "SM_industrial_brickruin_door_arch_brick_straight_02_vczkbbc" })
			Check(PR::BlocksBodies(M, 150.f), std::string(M) + " stops Arin");
		for (const char* M : { "SM_wheat_grass_tdcrdbur_VarA", "SM_tree_branch_pcsvq", "SM_thatching_grass_uddmcgbia_VarF", "Plane", "banner_pole" })
			Check(!PR::BlocksBodies(M, 150.f), std::string(M) + " stays passable");
		Check(!PR::BlocksBodies("SM_rocky_snow_pile_xfwgbg0qx", 60.f), "a rock under knee height is stepped over, not a wall");
		// snow mounds knee high and up are solid (Chapter One's village, Book Two's first snow, the Cinderwood, the
		// Starwound's clumps); a low drift is waded through
		for (const char* M : { "SM_snow_embankment_uhvjae0fa", "SM_snow_hill_vdbmabvva", "SM_snow_pile_xgxhcjxqx", "SM_snow_clump_xe0nfaoqx", "SM_snow_drift_a" })
		{
			Check(PR::IsSnowMound(M), std::string(M) + " is a snow mound");
			Check(PR::BlocksBodies(M, 50.f) && PR::BlocksBodies(M, 64.f) && PR::BlocksBodies(M, 260.f), std::string(M) + " knee high or more stops Arin");
			Check(!PR::BlocksBodies(M, 49.f) && !PR::BlocksBodies(M, 30.f), std::string(M) + " under knee height is waded through");
		}
		Check(PR::MinMoundHeightCm > 35.f, "a mound that blocks is taller than Arin's step (35 cm): never a stutter on a low drift");
		for (const char* M : { "SM_rocky_snow_pile_xfwgbg0qx", "SM_snow_covered_pine", "SM_wheat_grass_tdcrdbur_VarA", "Snowfall_Card" })
			Check(!PR::IsSnowMound(M), std::string(M) + " is not a snow mound");
		Check(PR::BlocksBodies("SM_rocky_snow_pile_xfwgbg0qx", 90.f), "rock under snow stays rock");
		// a wall with a doorway gets a box per pillar; the doorway stays open
		Check(PR::IsDoorArch("SM_industrial_brickruin_door_arch_brick_straight_02_vczkbbc") && PR::IsDoorArch("stone_archway_01") && PR::IsDoorArch("arch_ruin") && PR::IsDoorArch("SM_gate_arch"), "the doorway walls are found by name");
		Check(!PR::IsDoorArch("ML_ArchitectureRock") && !PR::IsDoorArch("SM_industrial_brickruin_wall_brick_straight_02_vdcjagy") && !PR::IsDoorArch("Khaimera_Lore_Spirit_Archer") && !PR::IsDoorArch("SM_search_marker"), "architecture, archers and plain walls are not doorways");
		{
			// the village's arch: 5.2 m along Y, 2.56 m deep (its world box), traced: solid at both ends, the doorway open
			std::vector<bool> Solid(24, false);
			for (int I = 0; I < 7; ++I) Solid[I] = Solid[23 - I] = true;
			const auto Bx = PR::ArchPillars(-128.f, -260.f, 0.f, 128.f, 260.f, 492.f, Solid);
			Check(Bx.size() == 2, "two pillars from the traces");
			bool bDoorOpen = true, bEndsCovered = Bx.size() == 2;
			for (const auto& B : Bx)
			{
				if (B.Cy - B.Ey < 40.f && B.Cy + B.Ey > -40.f) bDoorOpen = false; // anything over the middle 0.8 m seals it
				Check(B.Ex < 128.f && B.Ex > 100.f && B.Ez == 246.f && B.Cz == 246.f, "a pillar spans the wall's thickness (90%) and height");
			}
			bEndsCovered = bEndsCovered && std::fabs(Bx[0].Cy - Bx[0].Ey - (-260.f)) < 0.5f && std::fabs(Bx[1].Cy + Bx[1].Ey - 260.f) < 0.5f;
			Check(bDoorOpen, "the doorway between the pillars stays open");
			Check(bEndsCovered, "the pillars reach the wall's ends");
			Check(std::fabs(Bx[0].Cy + Bx[0].Ey - (-260.f + 520.f * 7.f / 24.f)) < 0.5f, "a pillar stops where the traces found the opening");
		}
		{
			// along X, three solid runs (a wall with two doorways), and a sliver too thin to be a pillar
			std::vector<bool> Solid = { true, true, false, false, true, true, false, false, true, true };
			Check(PR::ArchPillars(0.f, 0.f, 0.f, 1000.f, 50.f, 300.f, Solid).size() == 3, "every solid run is a box, both doorways open");
			Check(PR::ArchPillars(0.f, 0.f, 0.f, 1000.f, 50.f, 300.f, Solid)[1].Cx == 500.f, "the middle run where it was traced");
			std::vector<bool> Sliver(100, false); Sliver[0] = true; Sliver[99] = true; Sliver[50] = true;
			Check(PR::ArchPillars(0.f, 0.f, 0.f, 1000.f, 50.f, 300.f, Sliver).size() == 0, "runs under 15 cm are left out");
		}
		for (const bool bAll : { false, true })
		{
			// the traces could not tell (no surface to trace, or the opening missed): the end shares, never a sealed doorway
			const auto Bx = PR::ArchPillars(-128.f, -260.f, 0.f, 128.f, 260.f, 492.f, std::vector<bool>(24, bAll));
			Check(Bx.size() == 2 && Bx[0].Cy + Bx[0].Ey < -260.f + 520.f * 0.3f && Bx[1].Cy - Bx[1].Ey > 260.f - 520.f * 0.3f, std::string("untraceable (") + (bAll ? "all solid" : "none solid") + "): the two end pillars, the middle open");
		}
		Check(PR::ArchPillars(0.f, 0.f, 0.f, 0.f, 0.f, 0.f, {}).empty(), "an empty mesh gets no box");
		std::ifstream Src(Ue5 + "/LastGod/Source/LastGod/Private/LGCameraGuard.cpp");
		std::stringstream Ss; Ss << Src.rdbuf();
		// (one prop's rules moved to LGSolid::SolidifyProp, which the guard's pass and the arenas' props go through)
		std::ifstream SolidSrc(Ue5 + "/LastGod/Source/LastGod/Private/LGSolid.cpp");
		std::stringstream Solid; Solid << SolidSrc.rdbuf();
		Check(Solid.str().find("PropRules::BlocksBodies(") != std::string::npos && Solid.str().find("SetCollisionResponseToChannel(ECC_Pawn, ECR_Block)") != std::string::npos && Ss.str().find("LGSolid::SolidifyProp(C)") != std::string::npos, "the guard's props pass applies it");
		Check(Ss.str().find("PropRules::ArchPillars(") != std::string::npos && Ss.str().find("AddArchPillars(W);") != std::string::npos && Ss.str().find("TEXT(\"LGArchPillar\")") != std::string::npos, "the guard gives the doorway walls their pillars");
		{
			// the pillar boxes are on the pawn channel only: the lens, the chains and the gameplay traces never meet them
			const std::string G = Ss.str();
			const size_t A = G.find("void ULGCameraGuard::AddArchPillars"), B = G.find("void ULGCameraGuard::KeyLight");
			const std::string Body = A != std::string::npos && B != std::string::npos && B > A ? G.substr(A, B - A) : "";
			Check(Body.find("SetCollisionResponseToAllChannels(ECR_Ignore)") != std::string::npos && Body.find("SetCollisionResponseToChannel(ECC_Pawn, ECR_Block)") != std::string::npos && Body.find("ECR_Block") == Body.rfind("ECR_Block"), "pillar boxes block bodies and nothing else");
			Check(Body.find("devNoArchPillars") != std::string::npos && Body.find("#if !UE_BUILD_SHIPPING") != std::string::npos, "the QA switch is compiled out of release");
		}
	}
	// "THE LAST" was all of the title most phones showed. What is drawn is read from the two files as the phone reads
	// them, on the shapes it is sold on (short side in dp, long over short)
	Group = "Android start picture";
	Group = "card art";
	{
		using B = LGCore::Book;
		Check(std::string(B::CardArt("Chapter Two", "The Veil-Thorns")) == "Ch2" && std::string(B::CardArt("Chapter Three", "")) == "Ch3", "Book One's chapter cards");
		Check(std::string(B::CardArt("Chapter One complete", "First Ember \xC2\xB7 1 h 04 min played")) == "Ch1", "the chapter-complete card wears its chapter's art");
		Check(std::string(B::CardArt("Epilogue", "Embers")) == "Ep" && std::string(B::CardArt("Chapter X", "")) == "Ep", "the epilogue");
		Check(std::string(B::CardArt("Book Two", "The Second Star")) == "B2" && std::string(B::CardArt("Chapter I", "The Glowing Stone")) == "B2" && std::string(B::CardArt("Chapter I \xC2\xB7 The Glowing Stone", "")) == "B2", "Book Two's cards");
		// its third chapter, first and last card
		Check(std::string(B::CardArt("Book Two \xC2\xB7 Chapter III", "The Tamarind Coast")) == "B2C3" && std::string(B::CardArt("Book Two \xC2\xB7 Chapter III complete", "The Tamarind Coast")) == "B2C3" && std::string(B::CardArt("Next \xC2\xB7 Chapter IV, The Sevenmouths", "")) == "B2C3", "the shore's own picture, held through its two last cards");
		Check(std::string(B::CardArt("Book Two \xC2\xB7 Chapter II", "The Unwaking Sea")) == "B2" && std::string(B::CardArt("Book Two \xC2\xB7 Chapter II complete", "")) == "B2" && std::string(B::CardArt("Next \xC2\xB7 Chapter III, The Tamarind Coast", "")) == "B2", "the second keeps the Book's, and holds it through its two last cards");
		Check(std::string(B::CardArt("Book Two \xC2\xB7 Chapter I complete", "")) == "B2" && std::string(B::CardArt("Next \xC2\xB7 Chapter II, The Unwaking Sea", "")) == "B2", "and the first chapter keeps the Book's");
		// the words of a card and their band lie over no face of its picture. The faces as measured in the pictures (2048 x 922,
		// shares of the height, hair to chin), on every shape the picture is cut to: up to 2048: 922 its height is the screen's, on a
		// wider screen (21:9) its top and foot are cut off
		{
			struct FFace { const char* Title; const char* Sub; const char* Whose; float Top, Foot; };
			const FFace Faces[] = { { "Epilogue", "Embers", "Arin", 0.448f, 0.52f }, { "Epilogue", "Embers", "his father", 0.606f, 0.70f }, { "Epilogue", "Embers", "the bell", 0.12f, 0.245f },
				{ "Book Two \xC2\xB7 Chapter III", "The Tamarind Coast", "the carved face", 0.f, 0.43f }, { "Book Two \xC2\xB7 Chapter III complete", "The Tamarind Coast", "Arin", 0.58f, 0.75f } };
			for (const FFace& F : Faces)
				for (const float Wide : { 4.f / 3.f, 16.f / 9.f, 20.f / 9.f, 21.f / 9.f })
				{
					const float Over = Wide * 922.f / 2048.f > 1.f ? Wide * 922.f / 2048.f : 1.f, Y = B::CardWordsY(B::CardArt(F.Title, F.Sub));
					const float Top = 0.5f + (F.Top - 0.5f) * Over, Foot = 0.5f + (F.Foot - 0.5f) * Over;
					Check(Y + B::CardBandDown <= Top + 0.002f || Y - B::CardBandUp >= Foot - 0.002f, std::string("the band of '") + F.Title + "' is clear of " + F.Whose + " at " + std::to_string(Wide));
				}
			Check(B::CardWordsY("Ch1") == B::CardWords && B::CardWordsY("B2") == B::CardWords && B::CardWordsY("") == B::CardWords, "the other cards keep their place");
			std::ifstream In(Ue5 + "/LastGod/Source/LastGod/Private/LGHUD.cpp");
			const std::string Hud((std::istreambuf_iterator<char>(In)), std::istreambuf_iterator<char>());
			Check(Hud.find("PS->SetAnchors(FAnchors(0.5f, CardY));") != std::string::npos && Hud.find("bPlaceCard ? 0.62f : CardY));") != std::string::npos && Hud.find("(Intro.bSubTop ? 0.f : 1.f) : CardY));") != std::string::npos
				&& Hud.find("FVector2D(0.f, 22.f), FVector2D(4000.f, 150.f)") != std::string::npos, "the band and both rows go together, the band as high as the plan takes it");
		}
		Check(std::string(B::CardArt("THE LAST GOD", "")).empty() && std::string(B::CardArt("Thank you for playing", "")).empty() && std::string(B::CardArt("THE RAINCALLER CAPTAIN", "")).empty(), "credits and a boss's name card keep the scene");
		Check(std::string(B::CardArt("Book Two begins", "The Glowing Stone")).empty() && std::string(B::CardArt("The saga continues", "She threw two")).empty() && std::string(B::CardArt("Book Two \xC2\xB7 Chapter I", "The Glowing Stone")) == "B2",
			"Book One's last card says Book Two and still keeps the fire scene; part 11's own card has its picture");
		for (int Part = B::FirstPart; Part <= B::LastPart; ++Part)
			if (B::StartsChapter(Part) && Part > 1)
			{
				const B::Card C = B::CardFor(Part, "", "x", "");
				Check(C.Kind != B::ECard::Chapter || std::string(B::CardArt(C.Title, C.Sub)).size() > 0, "part " + std::to_string(Part) + "'s chapter card has art (" + C.Title + ")");
			}
	}

	// the band behind the selected row is never shorter than the row (the locked chapters' long rows on a phone)
	Group = "touch menu band";
	{
		namespace ML = LGCore::MenuLayout;
		Check(ML::BandWidth(500.f, 0.f, 2.f) == 500.f && ML::BandWidth(500.f, 300.f, 2.f) == 500.f, "a short row keeps the column's band");
		Check(ML::BandWidth(500.f, 700.f, 2.f) == 700.f + (ML::SelInsetDp + ML::BandTailDp) * 2.f, "a long row's band runs from its left to past its last letter");
		const float Scales[] = { 1.f, 1.6f, 2.47f, 2.875f };
		for (const float U : Scales)
			for (const float ColW : { 300.f, 520.f * U, 900.f })
				for (const float TextW : { 0.f, 200.f, 520.f * U - 10.f, 800.f, 1400.f })
				{
					const float B = ML::BandWidth(ColW, TextW, U);
					Check(B >= ColW && B >= ML::SelInsetDp * U + TextW + ML::BandTailDp * U - 0.01f, "the band covers its column and its row's text");
				}
		// the title page and Chapter Select on the phones the gate covers: the longest rows the game draws, at the size
		// the layout fits them to, end inside the band
		struct Scr { float Wpx, Hpx, Dpi; };
		for (const Scr& Sc : { Scr{ 1920, 1080, 400 }, Scr{ 2400, 1080, 395 }, Scr{ 2520, 1080, 400 }, Scr{ 2556, 1179, 460 }, Scr{ 1600, 720, 270 } })
		{
			const float Slate = Sc.Hpx / 1080.f, W = Sc.Wpx / Slate, H = Sc.Hpx / Slate, U = (Sc.Dpi / 160.f) / Slate;
			for (const char* Row : { "Chapter Two   (not in this repository)", "Book Two   (not in this repository)", "Book Two \xC2\xB7 Chapter I \xC2\xB7 The Glowing Stone   (not in this repository)", "Book Two \xC2\xB7 Chapter III \xC2\xB7 The Tamarind Coast   (finish Chapter II first)", "Continue  (Chapter Two \xC2\xB7 Kessa, the Stilled City)" })
				for (const bool bOne : { false, true })
				{
					const ML::FLayout L = ML::Compute(6, W, H, U, false, bOne);
					const int Chars = static_cast<int>(std::string(Row).size());
					const float MaxW = L.Cols == 1 ? W * 0.5f - ML::MarginDp * U - (L.RowX(0) + 18.f * U) : L.ColW - 24.f * U;
					const int Pt = ML::FitFont(L.RowPt, Chars, MaxW, U);
					const float TextW = ML::EstTextWidth(Chars, Pt);
					Check(L.RowX(0) + ML::SelInsetDp * U + TextW <= L.RowX(0) + ML::BandWidth(L.ColW, TextW, U), std::string("the band reaches the end of: ") + Row);
				}
		}
		const std::string Menu = Read(Ue5 + "/LastGod/Source/LastGod/Private/LGMenu.cpp");
		// the rows that hold a setting share one size, so the selected row is measured at the size it is drawn at, after
		// the smallest size any setting row needs is known
		const size_t Shared = Menu.find("if (HoldsSetting(I) && !Fit.bTwoLines) SettingPt = FMath::Min(SettingPt, Fit.Pt);"), Drawn = Menu.find("const int32 Pt = HoldsSetting(I) && !bTwo ? SettingPt : Fits[I].Pt;");
		const size_t Sel = Menu.find("if (I == Index) SelTextW = DrawnW;"), Band = Menu.find("S->SetSize(FVector2D(ML::BandWidth(L.ColW, SelTextW, U), L.BandH));");
		Check(Shared != std::string::npos && Drawn != std::string::npos && Sel != std::string::npos && Band != std::string::npos && Shared < Drawn && Drawn < Sel && Sel < Band
			&& Menu.find("return static_cast<float>(Measure->Measure(Text, F).X);") != std::string::npos
			&& Menu.find("(bSel ? ML::SelInsetDp : ML::RowInsetDp) * U") != std::string::npos, "wiring: the phone menu sizes the band from the selected row's measured width, the row drawn at the rule's inset");
		Check(Shared != std::string::npos && Menu.find("auto HoldsSetting = [&](int32 I) { return R[I].Contains(TEXT(\"   <\")); };") != std::string::npos,
			"wiring: every row that holds a setting is drawn at one size, the smallest any of them needs on one line");
	}

	// every text any row of Settings or Graphics can show, at the size ML::FitRow gives it, stays inside its own column
	// (ML::RowRoom) on the phones the game is sold for, the smallest included, with one row more than today (the
	// Subtitles row's third
	// value  does not add one, a cloud offer adds two); and a tap on the visible value takes the row
	Group = "settings rows fit their frame";
	{
		namespace ML = LGCore::MenuLayout;
		// a width model of the menu's bold face, a little wider than Roboto Bold (em = size x 4/3 Slate units)
		auto Em = [](unsigned char C) -> float
		{
			if (C >= 0x80) return C >= 0xC0 ? 0.62f : 0.f;
			if (std::strchr("il.,:;'!|", C)) return 0.28f;
			if (std::strchr("fjtr", C)) return 0.40f;
			if (C == ' ') return 0.26f;
			if (std::strchr("()/[]", C)) return 0.37f;
			if (C == '<' || C == '>') return 0.54f;
			if (C == 'm' || C == 'w') return 0.90f;
			if (C == 'M' || C == 'W') return 0.94f;
			if (C == '%') return 0.78f;
			if (C >= 'A' && C <= 'Z') return 0.68f;
			if (C >= '0' && C <= '9') return 0.59f;
			return 0.58f;
		};
		auto Wide = [&](const std::string& T, int Pt) { float E = 0.f; for (const unsigned char C : T) E += Em(C); return E * Pt * 4.f / 3.f; };
		auto Lines = [](const std::string& T) { const ML::FSplit At = ML::SplitRow(T.c_str(), static_cast<int>(T.size())); return At.At < 0 ? std::vector<std::string>{ T } : std::vector<std::string>{ T.substr(0, At.At), T.substr(At.At + At.Skip) }; };
		auto Drawn = [&](const std::string& T, int Pt, bool bTwo) { if (!bTwo) return Wide(T, Pt); float M = 0.f; for (const std::string& L : Lines(T)) M = std::max(M, Wide(L, Pt)); return M; };
		std::vector<std::string> Settings = { "Graphics", "Controls", "Move List", "Licences", "Back", "Volume   < 100% >", "Music   < 100% >", "Effects   < 100% >", "Voice   < 100% >",
			"Subtitles   < On >", "Subtitles   < Off >", "Subtitles   < English >", "Subtitles   < Hindi >", LGCore::Tier::HDSettingRow(true), LGCore::Tier::HDSettingRow(false),
			LGCore::Events::SettingsRow(true), LGCore::Events::SettingsRow(false), "Keep this device's progress", "Tap again to replace this device's progress" };
		for (int M = 0; M < LGCore::Difficulty::Count; ++M) Settings.push_back(LGCore::Difficulty::SettingsRow(LGCore::Difficulty::FromSave(M)));
		for (const bool bIos : { false, true })
			for (const auto St : { LGCore::Account::EState::Off, LGCore::Account::EState::SigningIn, LGCore::Account::EState::SignedIn, LGCore::Account::EState::Unavailable })
				for (const bool bOffer : { false, true }) Settings.push_back(LGCore::Account::SettingsRow(St, bOffer, bIos));
		for (const bool bOn : { false, true })
			for (int Perm = 0; Perm < 4; ++Perm) Settings.push_back(LGCore::Reminder::SettingsRow(bOn, Perm));
		{
			LGCore::Account::SaveMeta Far; Far.bExists = true; Far.Reached = 18; Far.PlaySeconds = 99 * 3600 + 59 * 60;
			Settings.push_back(LGCore::Account::OfferRow(Far));
			Far.Reached = 5; Settings.push_back(LGCore::Account::OfferRow(Far));
		}
		std::vector<std::string> Graphics = { "Graphics quality   < Auto >", "Graphics quality   < Medium >", LGCore::Graphics::ResolutionRow(100), LGCore::Graphics::EffectsRow(LGCore::Graphics::EffectsAuto),
			LGCore::Graphics::EffectsRow(1), LGCore::Graphics::FrameRow(60, true), "Frame rate   30 fps", "Adaptive quality   < Off >", "Back" };
		for (int P = 0; P < LGCore::Preset::Count; ++P) Graphics.push_back(LGCore::Preset::PageRow(static_cast<LGCore::Preset::EPreset>(P), static_cast<LGCore::Preset::EPreset>(P), false));
		// (the grey rows of a phone its profile holds)
		for (int P = LGCore::Preset::HD; P < LGCore::Preset::Count; ++P) Graphics.push_back(LGCore::Preset::PageRow(static_cast<LGCore::Preset::EPreset>(P), LGCore::Preset::Balanced, false, { 1, false }));
		Check(Lines(Graphics.back()).size() == 2 && Lines(Graphics.back())[0] == "Ultra" && Lines(Graphics.back())[1] == "Needs a faster device", "a grey preset breaks at its dot: its name over the reason");
		// landscape screens: pixels, dpi, the safe area in points (sides, home bar) and points across the short side
		struct Phone { const char* Name; float Wpx, Hpx, Dpi, SidePt, BarPt, ShortPt; };
		const Phone Phones[] = { { "iPhone 16", 2556, 1179, 460, 59, 21, 393 }, { "iPhone 16 Pro Max", 2868, 1320, 460, 59, 21, 440 }, { "iPhone 13 mini", 2340, 1080, 476, 50, 21, 375 },
			{ "iPhone SE", 1334, 750, 326, 0, 0, 375 }, { "Android 6.1 in", 2340, 1080, 420, 0, 0, 0 }, { "Android 1600x720", 1600, 720, 270, 0, 0, 0 }, { "iPad 4:3", 2048, 1536, 264, 0, 20, 768 },
			{ "iPad 11 in", 2388, 1668, 264, 0, 20, 834 } };
		float Worst = -1e9f;
		std::string WorstAt;
		int TwoLine16 = 0;
		for (const Phone& Ph : Phones)
		{
			const float Slate = Ph.Hpx / 1080.f, W = Ph.Wpx / Slate, H = 1080.f, U = (Ph.Dpi / 160.f) / Slate;
			ML::FInsets Safe;
			if (Ph.ShortPt > 0.f) { const float PerPt = 1080.f / Ph.ShortPt; Safe.L = Safe.R = Ph.SidePt * PerPt; Safe.B = Ph.BarPt * PerPt; }
			for (const bool bGraphics : { false, true })
				for (int N = bGraphics ? 9 : 13; N <= (bGraphics ? 10 : 18); ++N)
				{
					ML::FLayout L = ML::Compute(N, W, H, U, true, false, Safe);
					if (L.Cols >= 3) L = ML::Compute(N, W, H, U, false, false, Safe);
					const std::vector<std::string>& Texts = bGraphics ? Graphics : Settings;
					for (int I = 0; I < N; ++I)
						for (const std::string& T : Texts)
						{
							const bool bSetting = ML::SplitRow(T.c_str(), static_cast<int>(T.size())).At >= 0;
							const float Room = ML::RowRoom(L, I);
							const ML::FRowFit F = ML::FitRow(L.RowPt, Room, L.BandH, U, bSetting, [&](int Pt, bool bTwo) { return Drawn(T, Pt, bTwo); });
							const float Over = Drawn(T, F.Pt, F.bTwoLines) - Room;
							if (Over > Worst) { Worst = Over; WorstAt = std::string(Ph.Name) + ", " + std::to_string(N) + " rows, row " + std::to_string(I) + ": " + T + " at " + Num(F.Pt * 4.f / 3.f / U) + " sp"; }
							const float Sp = F.Pt * 4.f / 3.f / U;
							if (Over > 0.f || Sp < ML::RowFloorSp - 0.8f || (F.bTwoLines && 2.f * ML::TwoLineLead * F.Pt * 4.f / 3.f > L.BandH + 0.5f))
								Check(false, std::string(Ph.Name) + " " + std::to_string(N) + " rows, row " + std::to_string(I) + " '" + T + "': " + Num(Over / U) + " dp past its frame at " + Num(Sp) + " sp" + (F.bTwoLines ? " on two lines" : ""));
							if (std::string(Ph.Name) == "iPhone 16" && !bGraphics && N == 14 && I == 13 && F.bTwoLines) ++TwoLine16;
							const float Right = L.RowX(I) + ML::SelInsetDp * U + Drawn(T, F.Pt, F.bTwoLines) + ML::BandTailDp * U;
							std::vector<float> Ends(static_cast<std::size_t>(N), L.RowX(0));
							Ends[static_cast<std::size_t>(I)] = Right;
							const float Y = L.RowY(I) + L.RowH * 0.5f;
							if (L.Hit(Right - ML::BandTailDp * U - 2.f, Y, N, Ends.data()) != I || L.Hit((L.RowX(I) + Right) * 0.5f, Y, N, Ends.data()) != I)
								Check(false, std::string(Ph.Name) + " " + std::to_string(N) + " rows: a tap on the value of row " + std::to_string(I) + " '" + T + "' misses it");
						}
					if (L.Cols > 1 || L.bBeside)
						for (int I = 0; I < N; ++I) Check(ML::RowRoom(L, I) + (ML::SelInsetDp + ML::BandTailDp) * U <= L.ColW + 0.01f, std::string(Ph.Name) + ": row " + std::to_string(I) + " has no room past its column");
				}
		}
		std::printf("  settings rows: the closest any row comes to its frame's end: %s dp (%s)\n", Num(Worst).c_str(), WorstAt.c_str());
		Check(Worst <= 0.f, "every Settings and Graphics row inside its frame; closest: " + WorstAt);
		std::printf("  settings rows: texts on two lines in the iPhone 16's last row of 14: %d\n", TwoLine16);
		{
			const float Slate = 1179.f / 1080.f, W = 2556.f / Slate, U = (460.f / 160.f) / Slate;
			const ML::FLayout L = ML::Compute(5, W, 1080.f, U, true, false);
			Check(L.Cols == 1 && L.bBeside && ML::RowRoom(L, 0) < L.ColW && ML::RowRoom(L, 0) < L.Right - L.RowX(0) - 300.f, "one column with notes beside: a row's room ends at its column, not at the screen's edge");
		}
		// the widget draws what these rules say
		const std::string MenuSrc = Read(Ue5 + "/LastGod/Source/LastGod/Private/LGMenu.cpp");
		Check(MenuSrc.find("ML::FitRow(L.RowPt, ML::RowRoom(L, I), L.BandH, U, ML::SplitRow(*R[I], R[I].Len()).At >= 0,") != std::string::npos, "wiring: LGMenu.cpp fits each row with ML::FitRow in ML::RowRoom");
		Check(MenuSrc.find("T->SetText(FText::FromString(Lines.Key + TEXT(\"\\n\") + Lines.Value));") != std::string::npos, "wiring: a row FitRow splits is drawn as name over value");
		Check(MenuSrc.find("Hit = L.Hit(static_cast<float>(Offset.X), static_cast<float>(Offset.Y), R.Num(), GRowRight.Num() == R.Num() ? GRowRight.GetData() : nullptr);") != std::string::npos
			&& MenuSrc.find("GRowRight.Add(L.RowX(I) + Inset + DrawnW + ML::BandTailDp * U);") != std::string::npos, "wiring: a tap takes a row as far as its words are drawn");
		Check(MenuSrc.find("const float MaxW = L.Cols == 1 ? L.Right - (L.RowX(I) + 18.f * U) : L.ColW - 24.f * U;") == std::string::npos, "the old room (to the screen's edge, over the notes) is gone");
		Check(MenuSrc.find("(bPhone ? FString(TEXT(\"Auto\")) :") != std::string::npos && MenuSrc.find("Auto quality: %s on this device.") != std::string::npos, "Graphics on a phone: '< Auto >', the level in the page's text");
	}

	// every value of every setting on every screen: a tap on the drawn "<" turns it down and one on ">" up,
	// a finger that stays on ">" goes on turning it up, and neither the row's lines nor its size depend on the value
	Group = "a setting's arrows";
	{
		namespace ML = LGCore::MenuLayout;
		const std::string MenuSrc = Read(Ue5 + "/LastGod/Source/LastGod/Private/LGMenu.cpp");
		const auto Holds = [](const std::vector<std::string>& V, const std::string& S) { return std::find(V.begin(), V.end(), S) != V.end(); };
		std::vector<std::string> Names = { "Graphics quality", "Visual effects", "Resolution", "Frame rate", "Adaptive quality", "HD textures", "Subtitles", "Volume", "Music", "Effects", "Voice", "Controls", "Hand", "Hold time",
			"Guard", "Button size", "Opacity", "Extra HEAVY", "Extra BLOCK", "Vibration", "Auto camera", "Auto-run", "Auto-attack", "Auto-loot", "Auto-target", "Auto-dodge (Story)", "Auto-interact", "Jump button", "Practice language",
			"Camera shake", LGCore::Difficulty::RowLabel, LGCore::Account::RowLabel, LGCore::Account::RowLabelIos, LGCore::Events::RowLabel, LGCore::Reminder::RowLabel };
		// the table holds what the game's own rows say: those of the rules, and the words LGMenu.cpp writes itself
		std::vector<std::string> Real = { LGCore::Graphics::EffectsRow(LGCore::Graphics::EffectsAuto), LGCore::Graphics::FrameRow(120, { 30, 60, 90, 120 }), LGCore::Tier::HDSettingRow(true), LGCore::Events::SettingsRow(false), LGCore::Reminder::SettingsRow(true, LGCore::Reminder::Refused) };
		for (int E = 0; E < 4; ++E) Real.push_back(LGCore::Graphics::EffectsRow(E));
		for (int P = 0; P <= 100; P += 5) Real.push_back(LGCore::Graphics::ResolutionRow(P));
		for (int M = 0; M < LGCore::Difficulty::Count; ++M) Real.push_back(LGCore::Difficulty::SettingsRow(LGCore::Difficulty::FromSave(M)));
		for (std::size_t At = MenuSrc.find("   < %s >\""); At != std::string::npos; At = MenuSrc.find("   < %s >\"", At + 1))
		{
			const std::size_t From = MenuSrc.rfind('"', At) + 1, End = MenuSrc.find('\n', At);
			const std::string Name = MenuSrc.substr(From, At - From);
			Check(Holds(Names, Name), "the test knows the row '" + Name + "'");
			for (std::size_t T = MenuSrc.find("TEXT(\"", At); T < End; T = MenuSrc.find("TEXT(\"", T + 1))
			{
				const std::string V = MenuSrc.substr(T + 6, MenuSrc.find('"', T + 6) - T - 6);
				if (V.find('<') != std::string::npos) break;
				Real.push_back(Name + "   < " + V + " >");
			}
		}
		for (const std::string& Row : Real) { const std::string V = ML::SettingValue(Row); Check(Holds(ML::SettingValues(ML::SettingName(Row)), V.substr(2, V.size() - 4)), "the table holds '" + Row + "'"); }
		struct Phone { const char* Name; float Wpx, Hpx, Dpi, SidePt, BarPt, ShortPt; };
		const Phone Phones[] = { { "iPhone 16", 2556, 1179, 460, 59, 21, 393 }, { "iPhone 16 Pro Max", 2868, 1320, 460, 59, 21, 440 }, { "iPhone 13 mini", 2340, 1080, 476, 50, 21, 375 },
			{ "iPhone SE", 1334, 750, 326, 0, 0, 375 }, { "Android 6.1 in", 2340, 1080, 420, 0, 0, 0 }, { "Android 1600x720", 1600, 720, 270, 0, 0, 0 }, { "iPad 4:3", 2048, 1536, 264, 0, 20, 768 },
			{ "iPad 11 in", 2388, 1668, 264, 0, 20, 834 } };
		const auto Apart = [&](const ML::FLayout& L, int Pt) { const float Line = Pt * 4.f / 3.f * ML::TwoLineLead * ML::PairLead; return Line * 1.25f <= L.RowH - Line; };
		int Taps = 0, OldWrong = 0, OldJumps = 0;
		for (const Phone& Ph : Phones)
		{
			const float Slate = Ph.Hpx / 1080.f, W = Ph.Wpx / Slate, U = (Ph.Dpi / 160.f) / Slate;
			ML::FInsets Safe;
			if (Ph.ShortPt > 0.f) { const float PerPt = 1080.f / Ph.ShortPt; Safe.L = Safe.R = Ph.SidePt * PerPt; Safe.B = Ph.BarPt * PerPt; }
			for (const int N : { 7, 9, 10, 13, 14, 16, 18, 21 })
			{
				ML::FLayout L = ML::Compute(N, W, 1080.f, U, true, false, Safe);
				if (L.Cols >= 3) L = ML::Compute(N, W, 1080.f, U, false, false, Safe);
				for (int I = 0; I < N; ++I)
					for (const std::string& Name : Names)
					{
						const auto FitOf = [&](const std::string& Row, bool bWidest)
						{
							const std::string T = bWidest ? ML::WidestRow(Row, [&](const std::string& S) { return LGMenuFont::Width(S, L.RowPt); }) : Row;
							return ML::FitRow(L.RowPt, ML::RowRoom(L, I), L.BandH, U, true, [&](int Pt, bool bTwo) { return bTwo ? std::max(LGMenuFont::Width(ML::SettingName(T), Pt), LGMenuFont::Width(ML::SettingValue(T), Pt)) : LGMenuFont::Width(T, Pt); });
						};
						const std::vector<std::string> Values = ML::SettingValues(Name);
						const ML::FRowFit First = FitOf(Name + "   < " + Values[0] + " >", true), OldFirst = FitOf(Name + "   < " + Values[0] + " >", false);
						float LastUp = -1.f;
						const bool bAccount = Name == LGCore::Account::RowLabel || Name == LGCore::Account::RowLabelIos;
						for (std::size_t Vi = 0; Vi < Values.size(); ++Vi)
						{
							const std::string Row = Name + "   < " + Values[Vi] + " >", Val = ML::SettingValue(Row), Tag = std::string(Ph.Name) + ", " + std::to_string(N) + " rows, row " + std::to_string(I) + " '" + Row + "'";
							const ML::FRowFit F = FitOf(Row, true);
							if (F.bTwoLines && !Apart(L, F.Pt)) Check(false, Tag + ": its second line stands nearer to the next row than to its first");
							if (F.bTwoLines != First.bTwoLines || F.Pt != First.Pt) Check(false, Tag + ": its lines or its size depend on the value");
							OldJumps += FitOf(Row, false).bTwoLines != OldFirst.bTwoLines;
							const float ValW = LGMenuFont::Width(Val, F.Pt), RowW = LGMenuFont::Width(Row, F.Pt), Half = 0.5f * LGMenuFont::Width("<", F.Pt);
							if ((F.bTwoLines ? std::max(LGMenuFont::Width(Name, F.Pt), ValW) : RowW) > ML::RowRoom(L, I) + 0.5f) Check(false, Tag + " runs out of its frame");
							for (const bool bSel : { false, true })
							{
								const float X = L.RowX(I) + (bSel ? ML::SelInsetDp : ML::RowInsetDp) * U, Start = F.bTwoLines ? X : X + RowW - ValW;
								const float Down = Start + Half, Up = Start + ValW - Half, Mid = ML::ValueMid(X, RowW, ValW, F.bTwoLines);
								const float Y = L.RowY(I) + L.RowH * 0.5f;
								if (!(Down < Mid) || Up < Mid) Check(false, Tag + ": an arrow turns it the wrong way");
								if (L.Hit(Down, Y, N) != I || L.Hit(Up, Y, N) != I) Check(false, Tag + ": a tap on an arrow misses the row");
								if (bSel && !bAccount && LastUp > 0.f && LastUp + L.RowX(I) < Mid) Check(false, Tag + ": a finger resting on '>' turns it down again");
								const float OldMid = L.RowX(I) + L.ColW * 0.5f;
								OldWrong += (Down >= OldMid) + (Up < OldMid);
								Taps += 2;
							}
							LastUp = (F.bTwoLines ? ML::SelInsetDp * U : ML::SelInsetDp * U + RowW - ValW) + ValW - Half;
						}
					}
			}
		}
		std::printf("  a setting's arrows: %d taps on 8 screens; by the column's middle %d of them went the wrong way; fitted by the value shown, %d rows changed their lines\n", Taps, OldWrong, OldJumps);
		Check(Taps > 10000 && OldWrong > 0 && OldJumps > 0, "the old rules fail here (the test sees the fault it is for)");
		// the row that was marked is found again by its plain words, not by the two lines it is drawn on
		const std::vector<std::string> Now = { "Graphics", "Use cloud save", "Story reminder   < On >" };
		Check(LGCore::Account::MarkedRow(Now, "Story reminder   < On >", 1) == 2 && LGCore::Account::MarkedRow(Now, "Story reminder\n< On >", 1) == 1, "a marked row is known by its plain words only");
		Check(MenuSrc.find("GRowValue.Add(FVector2D(ML::ValueMid(L.RowX(I) + Inset, DrawnW, ValueW, bTwo), ValueW));") != std::string::npos && MenuSrc.find("GRowValue.Num() == R.Num() && GRowValue[Hit].Y > 0.0 ? static_cast<float>(GRowValue[Hit].X)") != std::string::npos
			&& MenuSrc.find("Along > 0.5f ? 0.42 : -0.42) * GRowValue[Row].Y") != std::string::npos, "wiring: LGMenu.cpp keeps the middle of each value as drawn; taps and the bot use it");
		Check(MenuSrc.find("[&](int32 Pt, bool bTwo) { return FitWidth(I, Pt, bTwo); });") != std::string::npos && MenuSrc.find("ML::WidestRow(TCHAR_TO_UTF8(*R[I])") != std::string::npos, "wiring: a row is fitted by its widest value");
		Check(MenuSrc.find("T->SetLineHeightPercentage(bTwo ? ML::PairLead : 1.f);") != std::string::npos, "wiring: the two lines of a row stand close");
		Check(MenuSrc.find("GRowWords.IsValidIndex(Index) ? std::string(TCHAR_TO_UTF8(*GRowWords[Index]))") != std::string::npos && MenuSrc.find("	GRowWords = R;") != std::string::npos, "wiring: the marked row's plain words are kept");
	}

	Group = "touch menu";
	{
		namespace ML = LGCore::MenuLayout;
		struct Scr { const char* Name; float Wpx, Hpx, Dpi; };
		const Scr Screens[] = { { "1920x1080 400dpi", 1920, 1080, 400 }, { "2400x1080 395dpi", 2400, 1080, 395 }, { "2520x1080 400dpi", 2520, 1080, 400 }, { "2556x1179 iPhone 460dpi", 2556, 1179, 460 }, { "1600x720 270dpi", 1600, 720, 270 } };
		for (const Scr& Sc : Screens)
		{
			const float Slate = Sc.Hpx / 1080.f;
			const float W = Sc.Wpx / Slate, H = Sc.Hpx / Slate, U = (Sc.Dpi / 160.f) / Slate;
			for (const int N : { 3, 7, 12, 15, 21 })
				for (const bool bBody : { false, true })
				{
					const ML::FLayout L = ML::Compute(N, W, H, U, bBody);
					const std::string Tag = std::string(Sc.Name) + " " + std::to_string(N) + " rows" + (bBody ? " + text" : "");
					const float RowDp = L.RowH / U;
					Check(RowDp >= (N <= 12 ? 48.f : 40.f) - 0.01f, Tag + ": a row is " + Num(RowDp) + " dp");
					Check(L.RowPt * 4.f / 3.f / U >= 17.f, Tag + ": text " + Num(L.RowPt * 4.f / 3.f / U) + " sp");
					bool bIn = true;
					for (int I = 0; I < N; ++I) bIn = bIn && L.RowX(I) >= -W * 0.5f && L.RowX(I) + L.ColW <= W * 0.5f && L.RowY(I) >= -H * 0.5f && L.RowY(I) + L.RowH <= L.HintY + 1.f;
					Check(bIn, Tag + ": every row on screen and above the hint");
					Check(L.ColW / U >= (L.Cols == 3 && bBody ? 140.f : 180.f), Tag + ": a column " + Num(L.ColW / U) + " dp wide (" + std::to_string(L.Cols) + " columns)");
					if (bBody) Check(W * 0.5f - ML::MarginDp * U - (L.ListRight() + L.ColGap) >= 200.f, Tag + ": room for the page's text");
					bool bHit = true;
					for (int I = 0; I < N; ++I) bHit = bHit && L.Hit(L.RowX(I) + L.ColW * 0.35f, L.RowY(I) + L.RowH * 0.5f, N) == I;
					Check(bHit, Tag + ": a tap on each row's tap point picks that row");
					const ML::FLayout One = ML::Compute(N, W, H, U, false, true);
					if (N <= 8) Check(One.Cols == 1 && One.RowH / U >= 40.f - 0.01f, Tag + ": the title page's list stays one column, rows >= 40 dp");
				}
		}
		struct Small { float Wdp, Hdp; };
		for (const Small& Sm : { Small{ 568, 320 }, Small{ 640, 360 }, Small{ 780, 360 }, Small{ 851, 393 }, Small{ 932, 430 }, Small{ 1024, 768 }, Small{ 1280, 800 } })
			for (const float Hole : { 0.f, 40.f, 62.f })
			{
				if (Sm.Wdp < 600.f && Hole > 50.f) continue;
				const float U = 1080.f / Sm.Hdp, W = Sm.Wdp * U, H = 1080.f;
				ML::FInsets Safe;
				Safe.L = Safe.R = Hole * U;
				Safe.B = Hole > 0.f ? 21.f * U : 0.f;
				const std::string Tag = Num(Sm.Wdp) + "x" + Num(Sm.Hdp) + " dp, hole " + Num(Hole);
				for (const int N : { 7, 8, 9 })
				{
					const ML::FLayout L = ML::Compute(N, W, H, U, false, true, Safe);
					bool bIn = L.RowH / U >= 40.f - 0.01f && L.Cols <= 2;
					for (int I = 0; I < N; ++I) bIn = bIn && L.RowX(I) >= -W * 0.5f + Safe.L && L.RowX(I) + L.ColW <= W * 0.5f - Safe.R + 0.5f && L.RowY(I) + L.RowH <= L.HintY + 1.f && L.Hit(L.RowX(I) + L.ColW * 0.35f, L.RowY(I) + L.RowH * 0.5f, N) == I;
					Check(bIn, Tag + ": " + std::to_string(N) + " rows on the title page stand on the screen without scrolling, 40 dp each");
				}
				const ML::FPlate P = ML::OfferPlate(W, U, Safe);
				Check(P.X + P.W <= W - Safe.R - 8.f * U && P.Y >= 8.f * U && P.H / U >= 48.f && P.X >= W * 0.5f + 0.235f * H * (Sm.Wdp / Sm.Hdp >= 1.9f || Hole == 0.f ? 1.f : 0.8f), Tag + ": the Hindi plate stands inside the safe area, a thumb high, right of the game's name");
				Check(P.Y + P.H < H * 0.25f && P.Pt * 4.f / 3.f / U >= 14.f, Tag + ": at the top, far from the skip hint at the foot; its words can be read");
			}
	}

	// r45
	Group = "mardun mist";
	{
		namespace FC = LGCore::FXCap;
		Check(FC::MaxLiveMist == 1, "one cold mist alive at a time");
		Check(FC::RetireBeforeSpawn(0) == 0 && FC::RetireBeforeSpawn(1) == 1 && FC::RetireBeforeSpawn(5) == 5, "a new mist retires every older one");
		bool bSmall = true;
		for (float St = 0.f; St <= 1.f; St += 0.05f) bSmall = bSmall && FC::PulseMistScale(St) <= FC::MistScaleMax && FC::PulseMistScale(St) >= 0.5f;
		Check(bSmall && FC::MistScaleMax <= 0.9f, "a freeze pulse's mist stays at 0.5-0.9 (it was 1.2-2.2)");
		Check(FC::MistScale(2.f) == FC::MistScaleMax, "the drowned giant's 2.0 mist is capped too");
		Check(FC::MistLife <= 2.f, "a spawned mist stops within 2 s");
		Check(!FC::CloudAllowed(10.0, 9.5) && FC::CloudAllowed(10.0, 9.0) && FC::CloudAllowed(10.0, -1.0), "his blows make at most one steam cloud per 0.8 s");
		Check(FC::HitCloudScaleMax <= 0.7f, "a blow's steam at most 0.7 (it was 2.0-2.8)");
		std::ifstream Fx(Ue5 + "/LastGod/Content/Data/FX.json");
		std::stringstream Ss; Ss << Fx.rdbuf();
		const std::string FxText = Ss.str();
		const std::size_t M = FxText.find("\"mardunMist\"");
		const std::string MistBlock = M == std::string::npos ? std::string() : FxText.substr(M, FxText.find(']', M) - M);
		Check(MistBlock.find("\"ground\": true") != std::string::npos, "the mist is laid at the ground, not at his chest");
		std::ifstream Src(Ue5 + "/LastGod/Source/LastGod/Private/LGFX.cpp");
		std::stringstream Ss2; Ss2 << Src.rdbuf();
		const std::string FxCpp = Ss2.str();
		Check(FxCpp.find("RetireBeforeSpawn(LiveMist.Num())") != std::string::npos && FxCpp.find("FC::MistLife") != std::string::npos && FxCpp.find("CloudAllowed(") != std::string::npos, "LGFX applies the caps");
	}

	// the swapped-in fire is born on its own disc. The perf change that keeps Niagara from setting it up again every
	// frame may tell it where to look, never take the disc away
	Group = "fire on its own disc";
	{
		const auto Holds = [](const std::string& Code)
		{
			const std::size_t At = Code.find("int32 SampleOwnDisc("), End = At == std::string::npos ? At : Code.find("\n\t}\n", At);
			if (End == std::string::npos) return false;
			const std::string Fn = Code.substr(At, End - At);
			return Fn.find("TEXT(\"DefaultMeshOnly\")") != std::string::npos && Fn.find("SetIntPropertyValue(") != std::string::npos && Fn.find("SetObjectPropertyValue") == std::string::npos
				&& Code.find("SampleOwnDisc(To, ") != std::string::npos;
		};
		std::ifstream Src(Ue5 + "/LastGod/Source/LastGod/Private/LGFX.cpp");
		std::stringstream Ss; Ss << Src.rdbuf();
		const std::string FxCpp = Ss.str();
		Check(Holds(FxCpp), "LGFX tells the fire to use its default mesh and leaves that mesh with it");
		std::string Without = FxCpp;
		const std::string Kept = "OutOn = GetNameSafe(Default->GetObjectPropertyValue_InContainer(*It));";
		const std::size_t K = Without.find(Kept);
		Check(K != std::string::npos, "the log names the mesh the fire is born on");
		if (K != std::string::npos) Without.replace(K, Kept.size(), "Default->SetObjectPropertyValue_InContainer(*It, nullptr);");
		Check(!Holds(Without), "1.0.49's line, which took the disc away, is refused");
		std::ifstream Fx(Ue5 + "/LastGod/Content/Data/FX.json");
		std::stringstream Ss2; Ss2 << Fx.rdbuf();
		Check(Ss2.str().find("NS_Fire.NS_Fire") != std::string::npos, "the fire that is swapped in is still the one with the disc");
	}

	Group = "difficulty";
	{
		using D = Difficulty;
		Check(D::FromSave(0) == D::EMode::Story && D::FromSave(1) == D::EMode::Warrior, "0 is Story, 1 Warrior");
		Check(D::FromSave(-1) == D::EMode::Story && D::FromSave(7) == D::EMode::Story, "an old file's missing or odd value is Story");
		Check(D::ToSave(D::EMode::Warrior) == 1 && D::ToSave(D::EMode::Story) == 0, "saved as 0 / 1");
		// (three modes, stepped through in Settings; LGDifficultyTests holds Godslayer and the save's numbers)
		Check(D::Next(D::EMode::Story) == D::EMode::Warrior && D::Next(D::EMode::Warrior, -1) == D::EMode::Story, "Settings steps between them");
		Check(std::string(D::Name(D::EMode::Story)) == "Story" && std::string(D::Name(D::EMode::Warrior)) == "Warrior", "names");
		Check(D::ShouldAsk(false) && !D::ShouldAsk(true), "asked once");
		// Story is exactly 1.0.30
		Check(D::DamageScale(D::EMode::Story) == 1.f && D::CapScale(D::EMode::Story) == 1.f && D::HealthScale(D::EMode::Story, true) == 1.f
			&& D::HealthScale(D::EMode::Story, false) == 1.f && D::RecoverScale(D::EMode::Story) == 1.f && D::WindupScale(D::EMode::Story) == 1.f, "Story: every scale 1");
		Check(D::ParryWindow(D::EMode::Story, 0.2f) == 0.2f, "Story: the 0.2 s parry window");
		Check(D::Windup(D::EMode::Story, 0.94f) == 0.94f, "Story: wind-ups untouched");
		// Warrior is harder on every axis it names
		Check(D::DamageScale(D::EMode::Warrior) > 1.f && D::CapScale(D::EMode::Warrior) == D::DamageScale(D::EMode::Warrior), "Warrior: more damage, caps grow with it");
		Check(D::HealthScale(D::EMode::Warrior, false) > 1.f && D::HealthScale(D::EMode::Warrior, true) > 1.f, "Warrior: more health");
		Check(D::RecoverScale(D::EMode::Warrior) < 1.f, "Warrior: shorter recoveries (more aggression)");
		Check(D::ParryWindow(D::EMode::Warrior, 0.2f) < 0.2f && D::ParryWindow(D::EMode::Warrior, 0.2f) >= 0.12f, "Warrior: a tighter parry window, never under 0.12 s");
		Check(D::Windup(D::EMode::Warrior, 0.94f) < 0.94f && D::Windup(D::EMode::Warrior, 0.94f) >= D::MinWindup, "Warrior: quicker wind-up, floored");
		Check(D::Windup(D::EMode::Warrior, 0.52f) == D::MinWindup && D::Windup(D::EMode::Warrior, 0.42f) == 0.42f, "Warrior: the floor never lengthens a short wind-up");
		Check(std::string(D::Blurb(D::EMode::Story)).size() > 20 && std::string(D::Blurb(D::EMode::Warrior)).size() > 20, "blurbs");
		// a capped boss blow still grows on Warrior: 28 x 1.25 = 35 against 25% x 1.25 of 100 = 31
		const float StoryBlow = std::fmin(28.f, std::floor(0.25f * 100.f));
		const float WarriorBlow = std::fmin(28.f * D::DamageScale(D::EMode::Warrior), std::floor(0.25f * 100.f * D::CapScale(D::EMode::Warrior)));
		Check(WarriorBlow > StoryBlow, "a capped boss blow grows on Warrior (" + Num(StoryBlow) + " -> " + Num(WarriorBlow) + ")");
	}

	Group = "veyr";
	{
		using V = VeyrFight;
		Check(V::PhaseFor(1.f) == 1 && V::PhaseFor(0.66f) == 1 && V::PhaseFor(0.65f) == 2 && V::PhaseFor(0.31f) == 2 && V::PhaseFor(0.30f) == 3 && V::PhaseFor(0.f) == 3, "phase thresholds 65% / 30%");
		Check(V::StartFraction(1) == 1.f && V::StartFraction(2) == V::Phase2At && V::StartFraction(3) == V::Phase3At, "phase start health");
		// phase 1: strike, strike, feint
		Check(V::Pick(1, 0, false) == V::EAttack::Strike && V::Pick(1, 1, false) == V::EAttack::Strike && V::Pick(1, 2, false) == V::EAttack::Feint && V::Pick(1, 5, false) == V::EAttack::Feint, "phase 1: every third swing a feint");
		Check(V::Pick(1, 1, true) == V::EAttack::Strike, "phase 1: no sweep for a stand-off");
		// phase 2: strike, follow-up, sweep; a stand-off draws the sweep
		Check(V::Pick(2, 0, false) == V::EAttack::Strike && V::Pick(2, 1, false) == V::EAttack::FollowUp && V::Pick(2, 2, false) == V::EAttack::Sweep, "phase 2 cycle");
		Check(V::Pick(2, 0, true) == V::EAttack::Sweep, "phase 2: a stand-off draws the sweep");
		// phase 3: the howl opens it and every fourth swing
		Check(V::Pick(3, 0, false) == V::EAttack::Howl && V::Pick(3, 4, true) == V::EAttack::Howl && V::Pick(3, 8, false) == V::EAttack::Howl, "phase 3: a howl first and every fourth swing");
		int Howls = 0, Sweeps = 0;
		for (int I = 1; I < 4; ++I) { Howls += V::Pick(3, I, false) == V::EAttack::Howl; Sweeps += V::Pick(3, I, false) == V::EAttack::Sweep; }
		Check(Howls == 0 && Sweeps == 1, "phase 3: between howls one sweep among them");
		Check(V::Pick(3, 2, true) == V::EAttack::Sweep, "phase 3: a stand-off between howls draws the sweep");
		// each phase has its own attack: the feint only in 1, the sweep from 2, the howl only in 3
		bool bFeint23 = false, bSweep1 = false, bHowl12 = false;
		for (int I = 0; I < 24; ++I)
		{
			bFeint23 |= V::Pick(2, I, I % 2) == V::EAttack::Feint || V::Pick(3, I, I % 2) == V::EAttack::Feint;
			bSweep1 |= V::Pick(1, I, I % 2) == V::EAttack::Sweep;
			bHowl12 |= V::Pick(1, I, I % 2) == V::EAttack::Howl || V::Pick(2, I, I % 2) == V::EAttack::Howl;
		}
		Check(!bFeint23 && !bSweep1 && !bHowl12, "phase-specific attacks stay in their phase");
		// fair (Story and Warrior): each phase its own idea
		{
			bool bP1 = true, bP3 = true, bFollow2 = false;
			for (int I = 0; I < 24; ++I)
			{
				bP1 &= V::Pick(1, I, I % 2, true) == V::EAttack::Strike;
				bFollow2 |= V::Pick(2, I, false, true) == V::EAttack::FollowUp;
				bP3 &= V::Pick(3, I, I % 2, true) == V::Pick(3, I, I % 2);
			}
			Check(bP1, "fair: phase 1 is the plain blow alone (and the leap): no feint");
			Check(!bFollow2 && V::Pick(2, 0, false, true) == V::EAttack::Strike && V::Pick(2, 1, false, true) == V::EAttack::Feint && V::Pick(2, 2, false, true) == V::EAttack::Sweep && V::Pick(2, 1, true, true) == V::EAttack::Sweep, "fair: phase 2 has the feint in the follow-up's place, a stand-off still draws the sweep");
			Check(bP3, "fair: phase 3 as it was");
			Check(V::HealthScaleFor(false) == V::HealthScale && V::HealthScaleFor(true) == 1.1f, "fair: his health x1.1, Godslayer's x1.3");
			Check(V::ChainTakes(1, true) == 0.7f && V::ChainTakes(2, true) == 0.35f && V::ChainTakes(3, true) == 0.35f && V::ChainTakes(1, false) == 0.35f, "fair: the chain bites in phase 1 only");
			Check(V::FirstLeap(Help::EFor::Full) == 9.f && V::FirstLeap(Help::EFor::Late) == 9.f && V::FirstLeap(Help::EFor::None) == 4.f, "the first leap 9 s into the fight, 4 s on Godslayer");
			Check(V::RealPace(1.f, 1.f / 30.f) == 1.f && V::RealPace(1.3f, 1.f / 60.f) == 1.3f && std::fabs(V::RealPace(1.3f, 0.1f) - 0.5f) < 1e-4f && V::RealPace(0.f, 0.03f) == 0.05f, "the light goes by his clock: his pace at 30 pictures a second, the pictures' on a slow phone");
			Check(std::string(V::Objective(3)).find("DODGE through the wave") != std::string::npos, "phase 3: the line and the toast say the same");
			Check(V::FirstSwing + VeyrTuningFor(2, true).Windup >= 3.f, "fair: no blow in the first 3 s of a try");
			Check(V::TurnHeartwood * 15 == 45, "45 health at each turn");
			// DODGE lights up at the same moment before every blow
			using F = Help::EFor;
			Check(V::DodgeLit(0.f, F::Full, 0, 0) && V::DodgeLit(0.6f, F::Full, 0, 0) && !V::DodgeLit(0.61f, F::Full, 0, 0) && !V::DodgeLit(-1.f, F::Full, 0, 0), "lit for the last 0.6 s before a blow, never without one");
			Check(!V::DodgeLit(0.3f, F::Full, 0, 3) && V::DodgeLit(0.3f, F::Full, 0, 2), "until three blows are rolled out of");
			Check(!V::DodgeLit(0.3f, F::Late, 0, 0) && V::DodgeLit(0.3f, F::Late, 1, 0) && !V::DodgeLit(0.3f, F::Late, 1, 3), "a chosen Warrior: from the first defeat");
			Check(!V::DodgeLit(0.3f, F::None, 0, 0) && !V::DodgeLit(0.3f, F::None, 9, 0), "Godslayer: never");
			for (const float Dt : { 1.f / 60.f, 1.f / 30.f, 0.1f })
			{
				const auto Blow = [Dt](V::DodgeWatch& W, bool bRoll, float After, float BreakAt = -1.f)
				{
					for (float In = 1.f; In > 0.f && In > BreakAt; In -= Dt) W.Tick(In, bRoll && In < 0.4f, 100.f);
					W.Tick(-1.f, false, After);
				};
				V::DodgeWatch W;
				Blow(W, true, 100.f);
				Check(W.Evades == 1, "a blow rolled out of counts (" + Num(Dt) + " s a picture)");
				Blow(W, false, 70.f);
				Blow(W, true, 70.f);
				Check(W.Evades == 1, "a blow that landed does not");
				Blow(W, false, 100.f);
				Check(W.Evades == 1, "nor one that missed without a roll");
				Blow(W, true, 100.f, 0.3f);
				Check(W.Evades == 1, "nor one broken off before it fell");
				Blow(W, true, 100.f);
				Blow(W, true, 100.f);
				Check(W.Evades == 3, "three rolls, and the light has done its work");
			}
		}
		// tells
		const V::Tell TS = V::TellFor(V::EAttack::Strike, 0.94f), TF = V::TellFor(V::EAttack::Feint, 0.94f), TW = V::TellFor(V::EAttack::Sweep, 0.72f), TH = V::TellFor(V::EAttack::Howl, 0.72f), TU = V::TellFor(V::EAttack::FollowUp, 0.72f);
		Check(TS.Windup == 0.94f && !TS.bRed && !TS.bUnblockable, "strike: the phase's own wind-up, amber, blockable");
		Check(TF.Windup > TS.Windup + 0.3f && !TF.bRed, "feint: a longer amber wind-up");
		Check(TW.bRed && TW.bUnblockable && TW.Windup >= 0.9f, "sweep: red, unblockable, readable (>= 0.9 s)");
		Check(TH.bRed && TH.Windup == V::HowlSeconds, "howl: red, 3 s");
		Check(TU.bFollowUp && !TU.bRed, "follow-up: a second blow");
		// the feint's glow: a false peak, a dip, then the true rise
		Check(Near(V::FeintGlow(V::FeintFlareAt), 1.f) && V::FeintGlow(V::FeintFlareEnd) < 0.3f && V::FeintGlow(V::FeintWindup) >= 0.99f, "feint glow: peak, dip, rise");
		Check(V::FeintGlow(0.f) == 0.f && V::FeintGlow(V::FeintWindup + 1.f) <= 1.f, "feint glow bounds");
		float Prev = V::FeintGlow(V::FeintFlareEnd);
		bool bRising = true;
		for (float T = V::FeintFlareEnd + 0.05f; T <= V::FeintWindup; T += 0.05f) { bRising &= V::FeintGlow(T) >= Prev - 1e-5f; Prev = V::FeintGlow(T); }
		Check(bRising, "feint glow rises steadily to the blow");
		// the sweep
		Check(V::SweepHits(3.5f, 10.f, false, 0.f) && !V::SweepHits(4.5f, 0.f, false, 0.f), "sweep reach 4 m");
		Check(!V::SweepHits(2.f, 0.f, true, 0.f), "sweep: a roll goes through it");
		Check(!V::SweepHits(2.f, 0.f, false, 0.8f), "sweep: a jump clears it");
		Check(!V::SweepHits(2.f, 120.f, false, 0.f), "sweep: behind him is safe");
		// the howl
		Check(Near(V::HowlPull(4.f, 0.1f), 0.15f) && V::HowlPull(7.f, 0.1f) == 0.f && V::HowlPull(1.f, 0.1f) == 0.f, "howl drags 1.5 m/s within 6 m, never into him");
		Check(Near(V::HowlPull(1.25f, 0.1f), 0.05f), "howl stops 1.2 m from him");
		float D = 5.5f, Pulled = 0.f;
		for (float T = 0.f; T < V::HowlSeconds; T += 0.05f) { const float P = V::HowlPull(D, 0.05f); D -= P; Pulled += P; }
		Check(Pulled > 4.f && D >= 1.2f, "a 3 s howl from 5.5 m drags him ~4.3 m (" + Num(Pulled) + ")");
		Check(V::ShockHits(4.f, 0.f) && !V::ShockHits(5.5f, 0.f) && !V::ShockHits(3.f, 0.5f), "shockwave: 5 m, jumped at 0.45 m");
		Check(V::HealthScale >= 1.f && V::HealthScale <= 1.5f, "his health grows for the longer fight, within reason");
		Check(V::ShockDamage <= 32.f && V::PyreBindShare == 0.2f && V::ChestSeconds >= 3.5f, "shock damage, Pyre Bind 20%, chest 4 s");
		// objectives and lines
		for (int P = 1; P <= 3; ++P)
		{
			const std::string O = V::Objective(P);
			Check(!O.empty() && O.find(" \xC2\xB7 ") == std::string::npos, "phase " + std::to_string(P) + " objective has no button name");
		}
		Check(std::string(V::Objective(1)).find("Veyr") != std::string::npos, "phase 1 objective names him");
		for (int P = 2; P <= 3; ++P) Check(std::string(V::Objective(P)).find("DODGE through") != std::string::npos && std::string(V::Objective(P)).find("Roll") == std::string::npos, "phase " + std::to_string(P) + ": the button's own word");
		Check(std::string(V::TurnLine(2)) != V::TurnLine(3), "two turn lines");
		// the state: turns, never skipping a phase, retries
		V::State S;
		Check(S.OnHealth(0.9f) == 0 && S.Phase == 1, "no turn at 90%");
		Check(S.OnHealth(0.6f) == 2 && S.Phase == 2 && S.InTurn() && S.Swings == 0, "65%: the turn to phase 2");
		Check(V::ClampDamage(S, 60.f, 100.f, 30.f) == 0.f, "no damage during the turn");
		for (int I = 0; I < 61; ++I) S.Tick(0.05f);
		Check(!S.InTurn(), "the turn lasts 3 s");
		Check(S.NextAttack(false) == V::EAttack::Strike && S.NextAttack(false) == V::EAttack::FollowUp && S.Swings == 2, "phase 2 swings counted from the turn");
		Check(S.OnHealth(0.62f) == 0, "no second turn inside a phase");
		V::State S1;
		Check(V::ClampDamage(S1, 70.f, 100.f, 30.f) <= 70.f - 64.5f + 1e-3f && V::ClampDamage(S1, 70.f, 100.f, 30.f) > 0.f, "a big blow stops just under 65% (the turn plays)");
		Check(V::ClampDamage(S1, 90.f, 100.f, 10.f) == 10.f, "an ordinary blow lands whole");
		S1.OnHealth(0.645f);
		for (int I = 0; I < 70; ++I) S1.Tick(0.05f);
		Check(V::ClampDamage(S1, 64.5f, 100.f, 50.f) > 0.f && 64.5f - V::ClampDamage(S1, 64.5f, 100.f, 50.f) >= 29.4f, "phase 2 cannot be skipped past 30%");
		V::State S3;
		S3.StartAt(3);
		Check(V::ClampDamage(S3, 20.f, 100.f, 50.f) == 50.f, "phase 3: blows land whole");
		Check(S3.Phase == 3 && S3.Reached == 3 && !S3.InTurn() && S3.NextAttack(false) == V::EAttack::Howl, "a retry at phase 3 opens with the howl, no turn");
		Check(V::RetryHealth(2, 412.f) == 412.f * V::Phase2At && V::RetryHealth(1, 412.f) == 412.f, "retry health");
		V::State Sk;
		Check(Sk.OnHealth(0.1f) == 3 && Sk.Reached == 3, "a jump straight to 10% lands in phase 3");
		Sk.StartAt(9);
		Check(Sk.Phase == 3, "StartAt clamps");
	}

	Group = "timed hints";
	{
		TimedHints H;
		H.Reset(HintLadder::ESetting::Standard, 45.f);
		Check(H.Due() == 0 && H.Level == 0, "nothing before the clock");
		H.Start();
		int Rose = 0;
		for (float T = 0.f; T < 44.f; T += 0.1f) Rose += H.Tick(0.1f, true) ? 1 : 0;
		Check(Rose == 0 && H.Level == 0, "level 1 not before 45 s");
		for (float T = 0.f; T < 2.f; T += 0.1f) H.Tick(0.1f, true);
		Check(H.Level == 1, "level 1 at 45 s");
		for (float T = 0.f; T < 60.f; T += 0.1f) H.Tick(0.1f, false);
		Check(H.Level == 1, "paused play does not count");
		for (float T = 0.f; T < 50.f; T += 0.1f) H.Tick(0.1f, true);
		Check(H.Level == 2, "level 2 at 90 s");
		for (float T = 0.f; T < 60.f; T += 0.1f) H.Tick(0.1f, true);
		Check(H.Level == 3, "level 3 at ~150 s");
		H.Tick(5.f, true);
		Check(H.Clock < 160.f, "a hitch counts at most 0.25 s");
		TimedHints B;
		B.Reset(HintLadder::ESetting::Standard, 60.f);
		B.Start();
		Check(B.Tap() == 1 && B.Tap() == 0, "button: step 1 at once, then wait");
		for (float T = 0.f; T < 44.f; T += 0.1f) B.Tick(0.1f, true);
		Check(B.Tap() == 0, "button: not before 45 s");
		for (float T = 0.f; T < 1.5f; T += 0.1f) B.Tick(0.1f, true);
		Check(B.Tap() == 2, "button: step 2 at 45 s");
		for (float T = 0.f; T < 46.f; T += 0.1f) B.Tick(0.1f, true);
		Check(B.Tap() == 3 && B.Tap() == 0 && B.Shown() >= 3, "button: three steps only");
		TimedHints L;
		L.Reset(HintLadder::ESetting::Late, 45.f);
		L.Start();
		for (float T = 0.f; T < 80.f; T += 0.1f) L.Tick(0.1f, true);
		Check(L.Level == 0, "Late: level 1 not before 90 s");
		TimedHints O;
		O.Reset(HintLadder::ESetting::Off, 45.f);
		O.Start();
		for (float T = 0.f; T < 400.f; T += 0.1f) O.Tick(0.1f, true);
		Check(O.Level == 0 && !O.ButtonShown() && O.Tap() == 0, "Off: no hints, no button");
	}

	Group = "P2 fire makes ice";
	{
		FireIce P;
		P.Arm(HintLadder::ESetting::Standard);
		Check(!P.IsWalkable() && P.Grown() == 0.f, "no bridge at the start");
		Check(P.OnFire(false).bMiss && P.Misses == 1 && P.Bridge == FireIce::EBridge::None, "FIRE away from the fall: a miss, nothing forms");
		P.OnFellShort();
		Check(P.Misses == 2 && !P.bSolved, "a jump that falls short does not solve");
		Check(P.OnFire(true).bPour && P.Bridge == FireIce::EBridge::Forming && !P.IsWalkable(), "FIRE at the fall: it pours, the bridge forms");
		Check(!P.OnFire(true).bPour, "FIRE again while it forms changes nothing");
		FireIce::Events Seen;
		for (int I = 0; I < 62; ++I) { const FireIce::Events E = P.Tick(0.05f, true, false); Seen.bFormed |= E.bFormed; }
		Check(Seen.bFormed && P.IsWalkable() && P.Grown() == 1.f, "frozen through in 3 s: walkable");
		for (int I = 0; I < 300; ++I) P.Tick(0.05f, true, true);
		Check(P.IsWalkable(), "it never melts under Arin");
		Seen = FireIce::Events();
		for (int I = 0; I < 410; ++I) { const FireIce::Events E = P.Tick(0.05f, true, false); Seen.bMelt |= E.bMelt; }
		Check(Seen.bMelt && !P.IsWalkable(), "after 20 s it starts to drip away (no collision)");
		Seen = FireIce::Events();
		for (int I = 0; I < 50; ++I) { const FireIce::Events E = P.Tick(0.05f, true, false); Seen.bGone |= E.bGone; }
		Check(Seen.bGone && P.Bridge == FireIce::EBridge::None, "gone after 2 s");
		Check(P.OnFire(true).bPour, "and the fall can be melted again");
		for (int I = 0; I < 70; ++I) P.Tick(0.05f, true, false);
		for (int I = 0; I < 330; ++I) P.Tick(0.05f, true, false);
		Check(P.Dripping() > 0.f || !P.IsWalkable(), "drips warn before it goes");
		FireIce R;
		R.Arm(HintLadder::ESetting::Standard);
		R.OnFire(true);
		for (int I = 0; I < 70; ++I) R.Tick(0.05f, true, false);
		for (int I = 0; I < 300; ++I) R.Tick(0.05f, true, false);
		const float Before = R.T;
		Check(R.OnFire(true).bPour && R.T < Before, "FIRE at the fall while it stands tops it up");
		Check(R.OnReachedFar().bSolved && R.bSolved && !R.OnReachedFar().bSolved, "reaching the far side solves it, once");
		for (int I = 0; I < 1000; ++I) R.Tick(0.05f, true, false);
		Check(R.IsWalkable(), "once solved the bridge stays");
		FireIce H;
		H.Arm(HintLadder::ESetting::Standard);
		int Max = 0;
		for (int I = 0; I < 4000; ++I) { const int L = H.Tick(0.05f, true, false).Level; Max = L > Max ? L : Max; }
		Check(Max == 3 && H.Seconds > 150.f, "an idle player sees hint levels 1-3");
		FireIce F;
		F.Arm(HintLadder::ESetting::Off);
		F.ForceSolve();
		Check(F.bSolved && F.IsWalkable(), "forced: solved, the bridge up");
		// the naive path: 120 s of FIRE spam away from the fall never forms a bridge
		FireIce N;
		N.Arm(HintLadder::ESetting::Standard);
		for (int I = 0; I < 2400; ++I) { if (I % 20 == 0) N.OnFire(false); N.Tick(0.05f, true, false); }
		Check(!N.IsWalkable() && !N.bSolved, "naive: FIRE spam elsewhere never bridges");
	}

	Group = "P3 three knots";
	{
		ThreeKnots K;
		K.Arm(HintLadder::ESetting::Standard);
		Check(K.Alive() == 3, "three knots");
		Check(K.OnFire(0, true, false).bWall && K.WallTries == 1, "FIRE at the wall: it answers (and grows back)");
		ThreeKnots::Events E = K.OnFire(0b001, false, false);
		Check(E.Burned == 1 && K.Alive() == 2 && K.DeadLeft[0] == ThreeKnots::FirstDead, "the first knot burned stays dead 5 s");
		ThreeKnots::Events Seen;
		for (int I = 0; I < 98; ++I) { const ThreeKnots::Events T = K.Tick(0.05f, true); Seen.Regrew |= T.Regrew; Seen.bFirstFail |= T.bFirstFail; }
		Check(!Seen.Regrew && !K.bFailShown, "not before 5 s");
		for (int I = 0; I < 4; ++I) { const ThreeKnots::Events T = K.Tick(0.05f, true); Seen.Regrew |= T.Regrew; Seen.bFirstFail |= T.bFirstFail; }
		Check(Seen.Regrew == 1 && Seen.bFirstFail && K.Alive() == 3, "then the trunk heaves and it grows back");
		K.OnFire(0b110, false, false);
		Check(K.Alive() == 1 && K.DeadLeft[1] == ThreeKnots::Regrow && K.DeadLeft[2] == ThreeKnots::Regrow, "later burns: 1 s");
		K.OnFire(0b001, false, false);
		Check(K.Alive() == 0, "all three dead at once ...");
		for (int I = 0; I < 25; ++I) K.Tick(0.05f, true);
		Check(K.Alive() == 3 && !K.bSolved, "... still grow back: speed never solves it");
		Check(K.OnFire(0, false, true).bMiss && !K.bSolved, "the heart cannot be burned under the trunk");
		Check(K.OnPullTrunk().bTrunk && K.bTrunkMoved && !K.OnPullTrunk().bTrunk, "PULL the trunk aside, once");
		Check(K.OnFire(0b111, true, true).bSolved && K.bSolved && K.Alive() == 0, "FIRE at the bare heart: solved, every knot withers");
		Check(K.OnFire(0b111, true, true).Burned == 0, "nothing after the solve");
		// the naive path: 120 s of every knot in every order
		ThreeKnots N;
		N.Arm(HintLadder::ESetting::Standard);
		for (int I = 0; I < 2400; ++I) { if (I % 7 == 0) N.OnFire(1 << (I % 3), I % 2, true); N.Tick(0.05f, true); }
		Check(!N.bSolved, "naive: burning the knots and the wall never solves it");
		ThreeKnots H;
		H.Arm(HintLadder::ESetting::Standard);
		int Max = 0;
		for (int I = 0; I < 4000; ++I) { const int L = H.Tick(0.05f, true).Level; Max = L > Max ? L : Max; }
		Check(Max == 3, "idle: hint levels 1-3");
		ThreeKnots F;
		F.Arm(HintLadder::ESetting::Standard);
		F.ForceSolve();
		Check(F.bSolved && F.Alive() == 0, "forced");
	}

	Group = "P4 relay stair";
	{
		RelayStair R;
		R.Arm(HintLadder::ESetting::Standard);
		Check(R.OnFire(false, false, true).bMiss && R.Misses == 1, "FIRE up at the lamp: out of reach, a miss");
		Check(R.OnFire(true, false, false).bBrazier && R.bBrazierLit, "FIRE the brazier: the runner catches");
		RelayStair::Events Seen;
		for (int I = 0; I < 60; ++I) { const RelayStair::Events E = R.Tick(0.05f, true); Seen.bReachedGap |= E.bReachedGap; Seen.bSolved |= E.bSolved; }
		Check(Seen.bReachedGap && R.AtGap() && !Seen.bSolved && R.RunFront() == 1.f, "it burns up to the break in 2.5 s and gutters there");
		{
			bool bTwo = true;
			for (int Lit = -1; Lit <= 8; ++Lit)
			{
				int Glows = 0;
				for (int K = 0; K < 8; ++K) Glows += RelayStair::FrontGlows(K, Lit);
				bTwo &= Glows == (Lit < 0 ? 0 : Lit < 2 ? Lit : 2);
			}
			Check(bTwo && RelayStair::FrontGlows(7, 8) && !RelayStair::FrontGlows(5, 8), "only the fire's front glows on the runner, never the whole of it (it stood as a flat orange bar over the lamps), and burnt out none of it");
		}
		for (int I = 0; I < 2400; ++I) R.Tick(0.05f, true);
		Check(!R.bSolved, "the runner alone never reaches the lamp");
		Check(R.OnPullLog().bLogMoving && !R.OnPullLog().bLogMoving, "PULL the log: it rises to the cradle, once");
		Check(R.OnLogPlaced().bLogPlaced, "in the cradle");
		Seen = RelayStair::Events();
		for (int I = 0; I < 40; ++I) { const RelayStair::Events E = R.Tick(0.05f, true); Seen.bLogLit |= E.bLogLit; Seen.bCross |= E.bCross; Seen.bSolved |= E.bSolved; }
		Check(Seen.bLogLit && Seen.bCross && Seen.bSolved && R.bSolved, "an unlit log catches from the runner and carries the fire across");
		RelayStair L;
		L.Arm(HintLadder::ESetting::Standard);
		Check(L.OnFire(false, true, false).bLogLit, "FIRE at the log where it lies: it burns");
		L.OnPullLog();
		Check(!L.OnFire(false, true, false).bLogLit, "a moving log takes no new fire");
		L.OnLogPlaced();
		bool bSolved = false;
		for (int I = 0; I < 40; ++I) bSolved |= L.Tick(0.05f, true).bSolved;
		Check(bSolved, "a lit log in the cradle carries the fire on its own");
		RelayStair U;
		U.Arm(HintLadder::ESetting::Standard);
		U.OnPullLog();
		U.OnLogPlaced();
		for (int I = 0; I < 100; ++I) U.Tick(0.05f, true);
		Check(!U.bSolved, "an unlit log with a dark runner does nothing");
		U.OnFire(true, false, false);
		for (int I = 0; I < 100; ++I) U.Tick(0.05f, true);
		Check(U.bSolved, "light the brazier after: the runner reaches the log, the fire crosses");
		RelayStair N;
		N.Arm(HintLadder::ESetting::Standard);
		for (int I = 0; I < 2400; ++I) { if (I % 10 == 0) N.OnFire(I % 20 == 0, false, true); N.Tick(0.05f, true); }
		Check(!N.bSolved, "naive: FIRE spam never lights the lamp");
		RelayStair F;
		F.Arm(HintLadder::ESetting::Standard);
		F.ForceSolve();
		Check(F.bSolved && F.bLogPlaced, "forced");
		RelayStair H;
		H.Arm(HintLadder::ESetting::Standard);
		int Max = 0;
		for (int I = 0; I < 5000; ++I) { const int Lv = H.Tick(0.05f, true).Level; Max = Lv > Max ? Lv : Max; }
		Check(Max == 3, "idle: hint levels 1-3");
	}

	Group = "secrets";
	{
		Check(Secrets::Known("s1_star2") && Secrets::Known("s2_bell") && !Secrets::Known("s9"), "known ids");
		Check(Secrets::OnLoad({}).empty(), "an old save loads with no secrets");
		Check(Secrets::OnLoad({ "s2_bell", "x", "s2_bell", "s1_star3" }) == std::vector<std::string>{ "s2_bell", "s1_star3" }, "unknown ids and repeats dropped");
		Check(Secrets::StarPoints({ "s1_star2", "s2_bell", "s1_star3" }) == 2, "two star points");
		Check(Secrets::Shimmer(4.f, false) && !Secrets::Shimmer(6.f, false) && !Secrets::Shimmer(1.f, true), "the shimmer: within 5 m, until found");
		Check(Secrets::FoundToast("s1_star2", { "s1_star2" }).find("1 of 7") != std::string::npos, "a star point counts toward seven");
		Check(Secrets::FoundToast("s2_bell", { "s2_bell" }).find("Drowned Bell") != std::string::npos, "the bell names itself");
		SecretRing R;
		Check(!R.OnPull(20.f, 0.f) && R.OnPull(8.f, 5.f), "the rooted ring: within 16 m");
		Check(!R.OnFire() && !R.Hold.IsTaut(), "FIRE before it settles drops the hold");
		R.OnPull(8.f, 5.f);
		for (int I = 0; I < 22; ++I) R.Tick(0.05f);
		Check(R.OnFire(), "settled: the ember runs");
		bool bFound = false;
		for (int I = 0; I < 14; ++I) bFound |= R.Tick(0.05f);
		Check(bFound && R.bFound && !R.OnPull(8.f, 0.f), "found in 0.6 s, then done");
	}

	Group = "tally and save";
	{
		Check(PuzzleSave::ChapterOf("p2_fireice") == 2 && PuzzleSave::ChapterOf("p3_knots") == 3 && PuzzleSave::ChapterOf("p4_relay") == 3, "the new puzzles' parts");
		Check(PuzzleSave::SolvedOnLoad(PuzzleSave::Version, { "p2_fireice", "p4_relay", "zz" }) == std::vector<std::string>{ "p2_fireice", "p4_relay" }, "the new ids survive a load");
		Check(PuzzleSave::SolvedOnLoad(0, { "p2_fireice" }).empty(), "an old save loads them unsolved");
		std::vector<std::string> Play = { "bellward", "p2_fireice", "p3_knots", "p4_relay" };
		PuzzleSave::OnCheckpoint(Play, 2, "drowned");
		PuzzleSave::OnCheckpoint(Play, 3, "kiln");
		Check(Play.size() == 4, "a mid-part checkpoint keeps them");
		PuzzleSave::OnCheckpoint(Play, 2, "rim");
		Check(Play.size() == 3 && !PuzzleSave::IsSolved(Play, "p2_fireice"), "the gorge from its start closes P2");
		PuzzleSave::OnCheckpoint(Play, 3, "snowline");
		Check(Play == std::vector<std::string>{ "bellward" }, "the Cinderwood from its start closes P3 and P4");
		Check(PuzzleTally::PuzzlesOf(1).size() == 4 && PuzzleTally::SecretsOf(1).size() == 3 && PuzzleTally::PuzzlesOf(2).empty(), "Chapter One: 4 puzzles, 3 secrets");
		Check(PuzzleTally::CardLine(1, { "bellward", "p3_knots" }, { "s2_bell" }) == "Puzzles 2/4 \xC2\xB7 Secrets 1/3", "the card line");
		Check(PuzzleTally::CardLine(1, {}, {}) == "Puzzles 0/4 \xC2\xB7 Secrets 0/3", "the card line, nothing found");
		Check(PuzzleTally::CardLine(2, { "bellward" }, {}).empty(), "no line for a chapter without puzzles yet");
	}

	Group = "father's face";
	{
		Face::State S;
		Face::Reset(S, 0.0, 7u);
		S.RestScale = 0.f;
		Face::Weights W = Face::Tick(S, 0.5, 0.016f);
		Check(W[Face::EMorph::BrowDown_L] < 0.01f && W[Face::EMorph::MouthSnarl] < 0.01f, "RestScale 0: no resting scowl");
		Face::State A;
		Face::Reset(A, 0.0, 7u);
		W = Face::Tick(A, 0.5, 0.016f);
		Check(W[Face::EMorph::BrowDown_L] > 0.05f, "Arin keeps his resting scowl");
		Face::CloseEyes(S, 1.f);
		W = Face::Tick(S, 0.6, 0.1f);
		Check(W[Face::EMorph::Blink_L] > 0.05f && W[Face::EMorph::Blink_L] < 0.2f, "the lids start to close, slowly");
		for (int I = 0; I < 20; ++I) W = Face::Tick(S, 0.7 + I * 0.1, 0.1f);
		Check(W[Face::EMorph::Blink_L] >= 0.99f && W[Face::EMorph::Blink_R] >= 0.99f, "shut after ~1.3 s, and they stay");
		Face::CloseEyes(S, 0.f);
		for (int I = 0; I < 20; ++I) W = Face::Tick(S, 3.0 + I * 0.1, 0.1f);
		Check(S.Lids == 0.f, "opened again");
		const Face::Cue Cues[3] = { { 0.f, Face::EExpr::Pain, 0.8f }, { 4.f, Face::EExpr::Grief, 0.7f }, { 13.f, Face::EExpr::Grief, 1.f } };
		Check(Face::CueAt(Cues, 3, -1.f) == -1 && Face::CueAt(Cues, 3, 0.f) == 0 && Face::CueAt(Cues, 3, 5.f) == 1 && Face::CueAt(Cues, 3, 99.f) == 2, "the cue in force");
	}

	Group = "data";

	// ---- the briar gate burns from beside it ("FIRE doesn't burn the gate next to it, only from far back") ----
	Group = "burn reach";
	{
		const float Pi = 3.14159265f;
		const float Half = 4.7f;
		int Spots = 0, OldHit = 0, NewHit = 0, SoftHit = 0, Missed = 0;
		for (float X = -12.f; X <= 12.f; X += 0.5f)
			for (float D = 0.5f; D <= 10.f; D += 0.25f)
			{
				++Spots;
				const float Ax = X, Ay = -D, FacingDeg = 90.f;
				const float OldDist = std::sqrt(Ax * Ax + Ay * Ay), OldOff = std::fabs(std::fmod(std::atan2(-Ay, -Ax) * 180.f / Pi - FacingDeg + 540.f, 360.f) - 180.f);
				const bool bOld = OldDist <= 10.f && OldOff <= 50.f;
				float Qx, Qy;
				BurnAim::NearestOnSegment(Ax, Ay, -Half, 0.f, Half, 0.f, Qx, Qy);
				const float Dist = std::sqrt((Qx - Ax) * (Qx - Ax) + (Qy - Ay) * (Qy - Ay));
				const float Signed = std::fmod(std::atan2(Qy - Ay, Qx - Ax) * 180.f / Pi - FacingDeg + 540.f, 360.f) - 180.f;
				const bool bNew = BurnAim::InReach(Dist, std::fabs(Signed));
				float Turn = 0.f;
				const bool bSoft = BurnAim::SoftAim(Dist, Signed, Turn) && BurnAim::InReach(Dist, std::fabs(Signed - Turn));
				OldHit += bOld; NewHit += bNew; SoftHit += bSoft;
				if (Dist <= 10.f && std::fabs(Signed) <= 100.f && !bSoft) ++Missed;
				if (bOld && !bSoft) ++Missed;
			}
		Check(Missed == 0, "burn reach: every spot with the wall within 10 m and 100 degrees burns after the soft aim, and nothing 1.0.37 burned stops (" + std::to_string(Missed) + " missed of " + std::to_string(Spots) + ")");
		Check(NewHit > OldHit && SoftHit > NewHit, "burn reach: the nearest-point rule reaches more spots than the middle's cone, and the soft aim more again (" + std::to_string(OldHit) + " -> " + std::to_string(NewHit) + " -> " + std::to_string(SoftHit) + ")");
		// the spot: 1 m from the wall, 4 m along it, facing the wall
		{
			float Qx, Qy;
			BurnAim::NearestOnSegment(4.f, -1.f, -Half, 0.f, Half, 0.f, Qx, Qy);
			const float Dist = std::sqrt((Qx - 4.f) * (Qx - 4.f) + (Qy + 1.f) * (Qy + 1.f));
			Check(Near(Dist, 1.0) && BurnAim::InReach(Dist, 0.f), "burn reach: 1 m from the wall, 4 m from its middle, facing it: burns");
			const float OldOff = std::atan2(4.f, 1.f) * 180.f / Pi;
			Check(OldOff > BurnAim::ConeDeg, "(the same spot was 76 degrees off the wall's middle: out of the old cone)");
		}
		// 0.5 m from the wall's end, beside it (nearest point 69 degrees off): the cone alone misses, the soft aim burns
		{
			float Qx, Qy;
			BurnAim::NearestOnSegment(6.f, -0.5f, -Half, 0.f, Half, 0.f, Qx, Qy);
			const float Dist = std::sqrt((Qx - 6.f) * (Qx - 6.f) + (Qy + 0.5f) * (Qy + 0.5f));
			const float Signed = std::fmod(std::atan2(Qy + 0.5f, Qx - 6.f) * 180.f / Pi - 90.f + 540.f, 360.f) - 180.f;
			float Turn = 0.f;
			Check(!BurnAim::InReach(Dist, std::fabs(Signed)) && BurnAim::SoftAim(Dist, Signed, Turn) && BurnAim::InReach(Dist, 0.f), "burn reach: at the wall's end, 0.5 m out, the soft aim turns Arin and it burns");
		}
		float NoTurn = 0.f;
		Check(!BurnAim::SoftAim(3.f, 150.f, NoTurn) && !BurnAim::SoftAim(10.5f, 0.f, NoTurn), "burn reach: no soft aim at a wall behind him or past 10 m");
		Check(BurnAim::MinReachM == 0.5f && BurnAim::MaxReachM == 10.f, "burn reach: from 0.5 m to 10 m");
		// at the wall itself, whatever way he faces, as long as no foe is about (seal-near-2: 70 degrees off the gate's
		// middle is 104 off the wall's nearest point, and the flame went sideways)
		{
			int Dark = 0, Tries = 0;
			for (float X = -Half; X <= Half + 0.01f; X += 0.235f)
				for (float D = 0.5f; D <= BurnAim::BesideM + 0.01f; D += 0.25f)
					for (float Facing = -180.f; Facing < 180.f; Facing += 10.f)
					{
						float Qx, Qy, Turn = 0.f;
						BurnAim::NearestOnSegment(X, -D, -Half, 0.f, Half, 0.f, Qx, Qy);
						const float Dist = std::sqrt((Qx - X) * (Qx - X) + (Qy + D) * (Qy + D));
						const float Signed = std::fmod(std::atan2(Qy + D, Qx - X) * 180.f / Pi - Facing + 900.f, 360.f) - 180.f;
						++Tries;
						if (!BurnAim::SoftAim(Dist, Signed, Turn, BurnAim::MaxReachM, true) || !BurnAim::InReach(Dist, std::fabs(Signed - Turn))) ++Dark;
					}
			Check(Tries > 10000 && Dark == 0, "burn reach: alone within 2 m of the wall FIRE lights it from every spot and every facing (" + std::to_string(Dark) + " of " + std::to_string(Tries) + " do not)");
			float T = 0.f;
			Check(!BurnAim::SoftAim(1.f, 170.f, T, BurnAim::MaxReachM, false) && BurnAim::SoftAim(1.f, 90.f, T, BurnAim::MaxReachM, false), "burn reach: with a foe about, the wall behind his back stays out of it (the flame is the foe's), the one beside him as before");
			Check(!BurnAim::SoftAim(2.5f, 150.f, T, BurnAim::MaxReachM, true) && BurnAim::SoftAim(2.5f, 90.f, T, BurnAim::MaxReachM, true), "burn reach: past 2 m he has to look its way, as before");
		}
		// the wiring: the seal, the plain gate and the Bellward route all judge the nearest point, FIRE soft-aims, and a bot burns close
		const std::string Pz = Read(Ue5 + "/LastGod/Source/LastGod/Private/LGPuzzle.cpp"), Gm = Read(Ue5 + "/LastGod/Source/LastGod/Private/LGGameMode.cpp"), Ch = Read(Ue5 + "/LastGod/Source/LastGod/Private/LGCharacter.cpp");
		Check(Pz.find("BurnPoint(From, P);") != std::string::npos && Pz.find("S->Wall->BurnPoint(From, WallAt);") != std::string::npos && Gm.find("GateSeal->BurnPoint(From, GateUE);") != std::string::npos, "burn reach: ThornSeal::TryBurn, the Bellward route and the gate's plain burn use the wall's nearest point");
		Check(Ch.find("ALGPuzzleActor::NearestBurnable(this, BurnAt, LGCore::BurnAim::MaxReachM, !AimFoe)") != std::string::npos, "burn reach: SurgeFire soft-aims at the nearest burnable, the wall at his back only with no foe about");
		Check(Read(Ue5 + "/LastGod/Source/LastGod/Private/LGChapterBot.cpp").find("devBotBurnClose") != std::string::npos, "burn reach: the chapter bot has a close-range burn (-devBotBurnClose)");
	}

	// ---- a skipped scene ends its stage's wait; a timed beat's clock runs only in play ----
	{
		using namespace LGCore;
		Check(StageClockAfterSkip(27.4f, AwakeningSkipTail) == AwakeningSkipTail && StageClockAfterSkip(0.1f, AwakeningSkipTail) == 0.1f, "a skipped awakening: the trial begins 0.3 s later (never later than it would have)");
		Check(StageClockAfterSkip(21.f, EndingSkipTail) == EndingSkipTail && StageClockAfterSkip(1.2f, EndingSkipTail) == 1.2f, "a skipped ending: Chapter II opens after the 3 s tail");
		Check(AwakeningSkipTail > 0.f && AwakeningSkipTail <= 0.5f && EndingSkipTail == 3.f, "the tails: a moment for the awakening, the ending's own 3 s");
		Check(!BeatClockRuns(75.f, true) && BeatClockRuns(75.f, false), "a timed beat's clock waits out the scene that opens it");
		Check(BeatClockRuns(0.f, true) && BeatClockRuns(0.f, false), "a beat with no limit counts through its scenes, as before");
		const std::string Gm = Read(Ue5 + "/LastGod/Source/LastGod/Private/LGGameMode.cpp"), Chap = Read(Ue5 + "/LastGod/Source/LastGod/Private/LGChapter.cpp");
		Check(Gm.find("if (Stage == ELGStage::Awakening) CinematicLeft = LGCore::StageClockAfterSkip(CinematicLeft, LGCore::AwakeningSkipTail);") != std::string::npos
			&& Gm.find("CompleteTimer = LGCore::StageClockAfterSkip(CompleteTimer, LGCore::EndingSkipTail);") != std::string::npos
			&& Gm.find("const bool bWasScene = Director && Director->InCutscene();") != std::string::npos, "SkipCinematic cuts the awakening's and the ending's clocks when it ended a scene");
		// a skipped scene's line stops speaking and the music's duck ends with it
		{
			const std::string Mus = Read(Ue5 + "/LastGod/Source/LastGod/Private/LGMusic.cpp"), ChapH = Read(Ue5 + "/LastGod/Source/LastGod/Public/LGChapter.h");
			Check(SkipVoiceFade > 0.05f && SkipVoiceFade <= 0.3f, "a skipped line fades in 0.15 s (no click, no talking on)");
			Check(Chap.find("UGameplayStatics::PlaySound2D(this, V, LGAudio::VoiceVolume())") == std::string::npos && ChapH.find("TWeakObjectPtr<class UAudioComponent> LineVoice;") != std::string::npos, "the director keeps the playing line (no fire-and-forget voice)");
			size_t Kept = 0;
			for (size_t At = Chap.find("LineVoice = UGameplayStatics::SpawnSound2D(this, V, LGAudio::VoiceVolume());"); At != std::string::npos; At = Chap.find("LineVoice = UGameplayStatics::SpawnSound2D(this, V, LGAudio::VoiceVolume());", At + 1)) ++Kept;
			Check(Kept == 3, "the scene's lines, the lines in play and the line on the first loading card (1.0.50) are kept");
			Check(Chap.find("if (bSkipped) StopLineVoice();") != std::string::npos && Chap.find("else if (LineLeft > 0.f) { LineLeft = 0.01f; StopLineVoice(); }") != std::string::npos, "a skipped scene and a skipped line both stop the voice");
			Check(Chap.find("Voice->FadeOut(LGCore::SkipVoiceFade, 0.f);") != std::string::npos && Chap.find("ULGMusicSubsystem::VoiceCut(this, LGCore::SkipVoiceFade);") != std::string::npos
				&& Mus.find("M->VoiceUntil = FMath::Min(M->VoiceUntil, M->Now() + FMath::Max(0.f, FadeSeconds));") != std::string::npos, "the voice fades and the duck ends with it (never extended)");
		}
		Check(Chap.find("if (LGCore::BeatClockRuns(BeatLimit, CutsceneLeft > 0.f)) BeatTime += Dt;") != std::string::npos && Chap.find("\tBeatTime += Dt;\n\tif (Done(Dt)) Next();") == std::string::npos, "the director's beat clock asks BeatClockRuns");
	}

	std::printf("gameplay: %d checks, %d failed\n", Checks, Failures);
	return Failures ? 1 : 0;
}
