// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// guides: engine-free checks of the struggle hints, the loading and death tips and the Moves page's phone words
// (LGCore/LGGuides.h). Same style as LGControlsTests.cpp. Built and run by Tests/run-controls-tests.sh.
#include "LGCore/LGGuides.h"
#include "LGCore/LGPhone.h"
#include "LGCore/LGMoveTable.h"
#include "LGCore/LGMenuLayout.h"
#include "LGCore/LGNotices.h"
#include "LGCore/LGRules.h"
#include "LGMenuFont.h"

#include <cctype>
#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace LGCore::Guides;

namespace
{
	int Checks = 0, Failures = 0;
	std::string Group;
	void Check(bool bOk, const std::string& What)
	{
		++Checks;
		if (bOk) return;
		if (++Failures <= 60) std::printf("  FAIL [%s] %s\n", Group.c_str(), What.c_str());
	}
	bool Has(const std::string& S, const std::string& Sub) { return S.find(Sub) != std::string::npos; }
	const char* HintName(EHint H)
	{
		static const char* N[] = { "Block", "Dodge", "Use", "Pull", "Fury", "Heavy", "Fire", "None" };
		return N[static_cast<int>(H)];
	}
	// a struggle that calls for exactly this hint
	Struggle Only(EHint H)
	{
		Struggle S;
		S.bHasFire = S.bHasTethers = true;
		switch (H)
		{
		case EHint::Block: S.BlockableDeaths = BlockDeaths; break;
		case EHint::Dodge: S.UnblockableDeaths = DodgeDeaths; break;
		case EHint::Use: S.StuckAtPrompt = PromptSeconds; break;
		case EHint::Pull: S.FarFoeNoPull = FarFoeSeconds; break;
		case EHint::Fury: S.FuryFullUnused = FurySeconds; break;
		case EHint::Heavy: S.FightsNoHeavy = NoHeavyFights; break;
		case EHint::Fire: S.FightsNoFire = NoFireFights; break;
		default: break;
		}
		return S;
	}
	const EHint All[] = { EHint::Block, EHint::Dodge, EHint::Use, EHint::Pull, EHint::Fury, EHint::Heavy, EHint::Fire };
}

int main(int argc, char** argv)
{
	const std::string Ue5 = argc > 1 ? argv[1] : ".";

	Group = "triggers";
	{
		// nothing struggling: no hint, ever
		Check(Pick(Struggle(), HintState(), 1000.0) == EHint::None, "a player who is doing fine gets no hint");
		for (EHint H : All)
		{
			const std::string N = HintName(H);
			Check(Wants(H, Only(H)), N + ": its own struggle calls for it");
			Check(Pick(Only(H), HintState(), 1000.0) == H, N + ": picked when it is the only struggle");
			for (EHint O : All) if (O != H) Check(!Wants(O, Only(H)), N + "'s struggle does not call for " + HintName(O));
		}
		// one short of each threshold: no hint
		Struggle S; S.bHasFire = S.bHasTethers = true;
		S.BlockableDeaths = BlockDeaths - 1; S.UnblockableDeaths = DodgeDeaths - 1; S.LowHealthNoDodge = LowHealthSeconds - 0.1f;
		S.StuckAtPrompt = PromptSeconds - 0.1f; S.FarFoeNoPull = FarFoeSeconds - 0.1f; S.FuryFullUnused = FurySeconds - 0.1f;
		S.FightsNoHeavy = NoHeavyFights - 1; S.FightsNoFire = NoFireFights - 1;
		Check(Pick(S, HintState(), 1000.0) == EHint::None, "every struggle one short of its threshold: no hint");
		// the thresholds themselves (spec: 2 deaths, 8 s low health, 15 s at a prompt, 20 s far foe / Fury, 3 fights)
		Check(BlockDeaths == 2 && DodgeDeaths == 2 && NoHeavyFights == 3 && NoFireFights == 3, "death and fight thresholds 2 / 2 / 3 / 3");
		Check(LowHealthSeconds == 8.f && PromptSeconds == 15.f && FarFoeSeconds == 20.f && FurySeconds == 20.f, "time thresholds 8 / 15 / 20 / 20 s");
		// low health without a dodge is the dodge hint's second trigger
		Struggle L; L.LowHealthNoDodge = LowHealthSeconds;
		Check(Pick(L, HintState(), 1000.0) == EHint::Dodge, "8 s at low health without a roll or block: the dodge hint");
		// FIRE and PULL hints wait for the power
		Struggle F = Only(EHint::Fire); F.bHasFire = false;
		Check(Pick(F, HintState(), 1000.0) == EHint::None, "no FIRE hint before the ember wakes");
		Struggle P = Only(EHint::Pull); P.bHasTethers = false;
		Check(Pick(P, HintState(), 1000.0) == EHint::None, "no PULL hint before the chains wake");
		// busy (a scene, a menu, the practice): nothing
		for (EHint H : All) { Struggle B = Only(H); B.bBusy = true; Check(Pick(B, HintState(), 1000.0) == EHint::None, std::string(HintName(H)) + ": not during a scene, menu or practice"); }
		// survival first: block before heavy, dodge before fire
		Struggle M = Only(EHint::Heavy); M.BlockableDeaths = BlockDeaths;
		Check(Pick(M, HintState(), 1000.0) == EHint::Block, "two struggles: the survival hint (block) comes before heavy");
		Struggle N = Only(EHint::Fire); N.UnblockableDeaths = DodgeDeaths;
		Check(Pick(N, HintState(), 1000.0) == EHint::Dodge, "two struggles: dodge before fire");
	}

	Group = "stop-once-used";
	{
		for (EHint H : All)
		{
			HintState St;
			St.Learned = Learn(0, RetiredBy(H));
			Check(Pick(Only(H), St, 1000.0) == EHint::None, std::string(HintName(H)) + ": never shown once its move has been used");
			// a learned move does not hide the other hints
			for (EHint O : All) if (O != H) Check(Pick(Only(O), St, 1000.0) == O, std::string(HintName(O)) + " still shows after learning " + MoveName(RetiredBy(H)));
		}
		// every hint is retired by a distinct move
		std::set<int> Seen;
		for (EHint H : All) Seen.insert(static_cast<int>(RetiredBy(H)));
		Check(Seen.size() == 7, "seven hints, seven different moves retire them");
		// learning is a bit mask that fits the settings int, and learning twice is harmless
		unsigned Mask = 0;
		for (int M = 0; M < static_cast<int>(EMove::Count); ++M) Mask = Learn(Learn(Mask, static_cast<EMove>(M)), static_cast<EMove>(M));
		Check(Mask == (1u << static_cast<int>(EMove::Count)) - 1u, "every move learned once fills exactly the low bits");
		for (int M = 0; M < static_cast<int>(EMove::Count); ++M) Check(Learned(Mask, static_cast<EMove>(M)) && !Learned(0, static_cast<EMove>(M)), std::string("Learned() reads ") + MoveName(static_cast<EMove>(M)));
		// all learned: no hint whatever the struggle
		HintState Done; Done.Learned = Mask;
		Struggle Worst; Worst.bHasFire = Worst.bHasTethers = true; Worst.BlockableDeaths = 9; Worst.UnblockableDeaths = 9; Worst.StuckAtPrompt = 99; Worst.FarFoeNoPull = 99; Worst.FuryFullUnused = 99; Worst.FightsNoHeavy = 9; Worst.FightsNoFire = 9;
		Check(Pick(Worst, Done, 1000.0) == EHint::None, "a player who has used every move never sees a hint");
	}

	Group = "cooldown";
	{
		HintState St;
		MarkShown(St, EHint::Block, 100.0);
		Check(St.Shown == 1 && St.LastAny == 100.0, "MarkShown counts and stamps");
		// another hint inside the global cooldown: no
		Check(Pick(Only(EHint::Heavy), St, 100.0 + GlobalCooldown - 0.5) == EHint::None, "no second hint within 45 s of the last");
		Check(Pick(Only(EHint::Heavy), St, 100.0 + GlobalCooldown) == EHint::Heavy, "a different hint at 45 s");
		// the same hint inside its own cooldown: no, even after the global one
		Check(Pick(Only(EHint::Block), St, 100.0 + GlobalCooldown + 1.0) == EHint::None, "the same hint not again within 120 s");
		Check(Pick(Only(EHint::Block), St, 100.0 + HintCooldown) == EHint::Block, "the same hint again after 120 s if still struggling");
		// a hint on cooldown does not block a lower one
		Struggle Two = Only(EHint::Block); Two.FightsNoHeavy = NoHeavyFights;
		Check(Pick(Two, St, 100.0 + GlobalCooldown + 1.0) == EHint::Heavy, "block on its own cooldown: heavy shows instead");
		MarkShown(St, EHint::None, 500.0);
		Check(St.Shown == 1, "marking None changes nothing");
	}

	Group = "cap";
	{
		HintState St;
		double T = 0;
		int Got = 0;
		for (int I = 0; I < 20; ++I)
		{
			T += HintCooldown + 1.0;
			for (EHint H : All)
			{
				const EHint P = Pick(Only(H), St, T);
				if (P != EHint::None) { MarkShown(St, P, T); ++Got; T += GlobalCooldown; }
			}
		}
		Check(Got == SessionCap && SessionCap == 4, "at most 4 hints in a session, however much the player struggles");
		Check(Pick(Only(EHint::Block), St, T + 9999.0) == EHint::None, "the cap holds hours later in the same session");
		HintState Fresh; Fresh.Learned = St.Learned;
		Check(Pick(Only(EHint::Block), Fresh, 0.0) == EHint::Block, "a new session starts the count again");
	}

	Group = "lines";
	{
		for (EHint H : All)
		{
			const std::string N = HintName(H);
			const std::string T = HintLine(H, true, false), K = HintLine(H, false, false), G = HintLine(H, true, true);
			Check(!T.empty() && !K.empty() && !G.empty(), N + ": a line for phone, keys and Hinglish");
			Check(T.size() <= 70 && G.size() <= 70 && K.size() <= 70, N + ": short enough for one toast line (70)");
			for (const char* Key : { " Q ", " Shift", " press ", "right mouse" }) Check(!Has(T, Key) && !Has(G, Key), N + ": the phone line names no key (" + Key + ")");
			for (const char* Btn : { "DODGE", "ATTACK", "PULL", "FIRE", "FURY", "USE" }) Check(!Has(K, Btn), N + ": the keyboard line names no phone button (" + Btn + ")");
		}
		// (with the Galehook PULL carries Arin to a foe more than 7 m off: the hint for a far foe says hook, not drag)
		Check(Has(HintLine(EHint::Pull, true, false), "hook a far foe") && Has(HintLine(EHint::Pull, false, false), "hook a far foe")
			&& !Has(HintLine(EHint::Pull, true, false), "drag") && !Has(HintLine(EHint::Pull, false, false), "drag") && !Has(HintLine(EHint::Pull, true, true), "kheench"),
			"the PULL hint for a far foe does not promise that he comes to Arin");
		Check(Has(HintLine(EHint::Block, true, false), "hold DODGE"), "the block hint teaches hold DODGE");
		Check(Has(HintLine(EHint::Heavy, true, false), "hold ATTACK"), "the heavy hint teaches hold ATTACK");
		Check(Has(HintLine(EHint::Fury, true, false), "FURY"), "the Fury hint names the FURY button");
		Check(HintLine(EHint::None, true, false).empty(), "None has no line");
	}

	Group = "tips";
	{
		// causes
		Check(DeathCause(true, true, true, 5, true) == EDeath::Fall, "a fall is a fall, whatever else");
		Check(DeathCause(false, true, false, 1, true) == EDeath::Boss, "a boss's blow");
		Check(DeathCause(false, false, true, 5, true) == EDeath::Unblockable, "an unblockable blow before a crowd");
		Check(DeathCause(false, false, false, 3, true) == EDeath::Crowd, "three foes near: the crowd");
		Check(DeathCause(false, false, false, 2, true) == EDeath::Blockable, "one or two foes, a plain blow: blockable");
		Check(DeathCause(false, false, false, 0, false) == EDeath::Unknown, "no blow seen: unknown");
		// death tips teach what killed him, the unlearned move first
		Check(Has(DeathTip(EDeath::Blockable, 7, true, 0), "hold DODGE"), "a blockable death, block never used: hold DODGE first");
		Check(Has(DeathTip(EDeath::Unblockable, 7, true, 0), "DODGE"), "an unblockable death, roll never used: DODGE first");
		Check(Has(DeathTip(EDeath::Fall, 7, true, 0), "JUMP"), "a fall, jump never used: the jump tip");
		Check(Has(DeathTip(EDeath::Blockable, 7, false, 0), "Q"), "on keys the block tip names Q");
		// rotation once learned
		std::set<std::string> Rot;
		for (int S = 0; S < 9; ++S) Rot.insert(DeathTip(EDeath::Boss, S, true, ~0u));
		Check(Rot.size() == 3, "boss tips rotate through 3 lines");
		for (int C = 0; C <= static_cast<int>(EDeath::Crowd); ++C)
			for (int S = -3; S < 6; ++S) Check(!DeathTip(static_cast<EDeath>(C), S, true, ~0u).empty() && !DeathTip(static_cast<EDeath>(C), S, false, 0).empty(), "a death tip for every cause and seed (" + std::to_string(C) + ", " + std::to_string(S) + ")");
		// loading tips: only what the player has
		for (int S = 0; S < 40; ++S)
		{
			const std::string T = LoadingTip(1, S, true);
			Check(!Has(T, "FIRE") && !Has(T, "FURY") && !Has(T, "Undertow") && !Has(T, "Hearthbrand"), "Part 1 loading tips name no power not yet woken (seed " + std::to_string(S) + ")");
		}
		std::set<std::string> Late;
		for (int S = 0; S < 40; ++S) Late.insert(LoadingTip(9, S, true));
		Check(Late.size() == 14, "Part 9: all 14 loading tips rotate");
		Check(!LoadingTip(0, -5, true).empty() && !LoadingTip(99, 123456, false).empty(), "out-of-range part or seed still gives a tip");
		// pools: no empty tip, phone tips name no keys, key tips name no phone buttons
		for (const std::string& T : AllTips(true))
		{
			Check(!T.empty() && T.size() <= 70, "phone tip short and not empty: " + T);
			for (const char* Key : { "Shift", " Q ", "Hold Q", "Space", "Tab", "press F", "press R", "press E" }) Check(!Has(T, Key), "phone tip names no key (" + std::string(Key) + "): " + T);
		}
		for (const std::string& T : AllTips(false))
		{
			Check(!T.empty() && T.size() <= 70, "key tip short and not empty: " + T);
			for (const char* Btn : { "DODGE", "ATTACK", "PULL", "FURY", "swipe", "Swipe", "thumb" }) Check(!Has(T, Btn), "key tip names no phone button (" + std::string(Btn) + "): " + T);
		}
	}

	Group = "moves-page";
	{
		Check(SimpleInput("L") == "ATTACK", "L -> ATTACK");
		Check(SimpleInput("L L H") == "ATTACK ATTACK hold ATTACK", "L L H -> ATTACK ATTACK hold ATTACK");
		Check(SimpleInput("H L") == "hold ATTACK ATTACK", "H L -> hold ATTACK ATTACK");
		Check(SimpleInput("hold L") == "hold FIRE", "hold L (Ember Cyclone) -> hold FIRE");
		Check(SimpleInput("hold H") == "hold ATTACK long", "hold H (Updraft) -> hold ATTACK long");
		Check(SimpleInput("hold Q + L") == "hold DODGE, rest on ATTACK", "Cinder Maelstrom");
		Check(SimpleInput("hold Q + H") == "hold DODGE, rest on ATTACK long", "Rift Brand");
		Check(SimpleInput("hold Q + F") == "hold DODGE, rest on FIRE", "Pyreshard");
		Check(SimpleInput("air E") == "air PULL", "air E -> air PULL");
		Check(SimpleInput("jump then L") == "JUMP then ATTACK", "Kindling Dive");
		Check(SimpleInput("E then H") == "PULL then hold ATTACK", "Cinder Hurl");
		// every move of the moveset reads in phone words: no bare L / H / E / Q / F letter left
		std::ifstream In(Ue5 + "/LastGod/Content/Data/Moveset.csv");
		std::string Line;
		int Rows = 0;
		std::getline(In, Line);
		while (std::getline(In, Line))
		{
			std::stringstream S(Line);
			std::string Id, Name, Input;
			std::getline(S, Id, ','); std::getline(S, Name, ','); std::getline(S, Input, ',');
			if (Input.empty()) continue;
			++Rows;
			std::stringstream W(SimpleInput(Input));
			bool bBare = false;
			for (std::string Tok; W >> Tok;) bBare = bBare || Tok == "L" || Tok == "H" || Tok == "E" || Tok == "Q" || Tok == "F";
			Check(!bBare, Id + " (" + Input + ") reads in phone words: " + SimpleInput(Input));
		}
		Check(Rows >= 30, "the Moves page covers the whole moveset (" + std::to_string(Rows) + " moves)");
	}

	Group = "moves-illustration";
	{
		auto Str = [](const Diagram& D)
		{
			std::string O;
			for (const Glyph& G : D.Steps)
			{
				if (!O.empty()) O += ' ';
				O += G.Kind == EGlyph::Button ? "[" + G.Label + (G.Mark == EMark::Tap ? "" : std::string(":") + MarkWord(G.Mark)) + "]" : "<" + G.Label + ">";
			}
			if (!D.Note.empty()) O += " / " + D.Note;
			return O;
		};
		Check(Str(MoveDiagram("ATTACK ATTACK hold ATTACK")) == "[ATTACK] [ATTACK] [ATTACK:hold]", "L L H drawn as two taps and a hold: " + Str(MoveDiagram("ATTACK ATTACK hold ATTACK")));
		Check(Str(MoveDiagram("hold ATTACK long")) == "[ATTACK:hold long]", "Updraft drawn as a long hold");
		Check(Str(MoveDiagram("hold DODGE, rest on FIRE")) == "[DODGE:hold] <+> [FIRE:rest on]", "Pyreshard drawn as DODGE held + FIRE: " + Str(MoveDiagram("hold DODGE, rest on FIRE")));
		Check(Str(MoveDiagram("hold DODGE, rest on ATTACK long")) == "[DODGE:hold] <+> [ATTACK:rest on long]", "Rift Brand drawn as DODGE held + ATTACK held long: " + Str(MoveDiagram("hold DODGE, rest on ATTACK long")));
		Check(Str(MoveDiagram("air PULL")) == "<in the air> [PULL]", "Skyhook drawn in the air");
		Check(Str(MoveDiagram("PULL then hold ATTACK")) == "[PULL] <then> [ATTACK:hold]", "Cinder Hurl drawn as PULL then a hold");
		Check(Str(MoveDiagram("PULL on an open foe (near)")) == "[PULL] / on an open foe (near)", "Hearthbreak's words after the button are the note");
		Check(Str(MoveDiagram("hold DODGE + FIRE")) == "[DODGE:hold] <+> [FIRE:rest on]", "classic phone words: hold DODGE + FIRE");
		Check(Str(MoveDiagram("hold Q + F")) == "[Q:hold] <+> [F:rest on]", "keyboard letters drawn too");
		Check(MoveDiagram("").Steps.empty() && MoveDiagram("").Note.empty(), "nothing in, nothing drawn");
		Check(std::string(MarkWord(EMark::Tap)) == "tap" && std::string(MarkWord(EMark::Hold)) == "hold" && std::string(MarkWord(EMark::Rest)) == "rest on", "mark words");
		// every move of the moveset gets an illustration: at least one button, no more than 8 glyphs, every button a
		// phone button on the Simple page, the note never names a key
		std::ifstream In(Ue5 + "/LastGod/Content/Data/Moveset.csv");
		std::string Line;
		int Rows = 0;
		std::getline(In, Line);
		while (std::getline(In, Line))
		{
			std::stringstream S(Line);
			std::string Id, Name, Input;
			std::getline(S, Id, ','); std::getline(S, Name, ','); std::getline(S, Input, ',');
			if (Input.empty()) continue;
			++Rows;
			const Diagram D = MoveDiagram(SimpleInput(Input));
			int Buttons = 0;
			bool bPhone = true;
			for (const Glyph& G : D.Steps)
				if (G.Kind == EGlyph::Button)
				{
					++Buttons;
					bPhone = bPhone && (G.Label == "ATTACK" || G.Label == "DODGE" || G.Label == "FIRE" || G.Label == "PULL" || G.Label == "USE" || G.Label == "JUMP" || G.Label == "FURY");
				}
			Check(Buttons >= 1 && D.Steps.size() <= 8, Id + " has an illustration of 1..8 glyphs: " + Str(D));
			Check(bPhone, Id + " is drawn with the phone's Simple buttons only: " + Str(D));
			std::stringstream NW(D.Note);
			bool bKey = false;
			for (std::string Tok; NW >> Tok;) bKey = bKey || (Tok.size() == 1 && Tok[0] >= 'A' && Tok[0] <= 'Z');
			Check(!bKey, Id + " note names no key: " + D.Note);
		}
		Check(Rows >= 30, "every move illustrated (" + std::to_string(Rows) + ")");
		// the paging keeps every row above the footer
		Check(MovesTop + MovesPerPage * MoveRowH + 16.f <= MenuFooterY, "a page of moves ends above the menu's footer");
		Check(MovesTop + MovesExtrasH + 16.f <= MenuFooterY, "the last page's extras end above the footer");
		// the band behind the selected row holds the row's text (24 px in, about 11.5 px a letter at 18 pt)
		{
			bool bFits = true;
			for (const char* Row : { "Continue", "Chapter Select", "Book Two \xC2\xB7 Chapter I \xC2\xB7 The Glowing Stone   (not in this repository)", "Book Two \xC2\xB7 Chapter III \xC2\xB7 The Tamarind Coast   (finish Chapter II first)", "Chapter Three \xC2\xB7 The Drowned Stair   (not in this repository)", "Chapter Two   (not in this repository)" })
			{
				int Letters = 0;
				for (const char* C = Row; *C; ++C) if ((static_cast<unsigned char>(*C) & 0xC0) != 0x80) ++Letters;
				bFits = bFits && MenuBandWidth(Letters, false) >= MenuRowInsetPx + MenuLetterPx * static_cast<float>(Letters);
			}
			Check(bFits && MenuBandWidth(10, false) == 420.f && MenuBandWidth(40, false) == 520.f && MenuBandWidth(10, true) == 520.f && MenuBandWidth(61, false) > 690.f && MenuBandWidth(61, false) < 760.f, "the menu's band is as wide as its row: the locked chapters' \"(not in this repository)\" rows fit inside it");
		}
		Check(MovePages(0) == 1 && MovePages(6) == 1 && MovePages(7) == 2 && MovePages(30) == 5 && MovePages(31) == 6, "page count");
		int F = 0, E = 0;
		MovePageRange(30, 0, F, E); Check(F == 0 && E == 6, "page 1 = moves 0..5");
		MovePageRange(31, 5, F, E); Check(F == 30 && E == 31, "last page holds the last move");
		MovePageRange(31, 6, F, E); Check(F == 0 && E == 6, "Next page past the end wraps to the first");
		MovePageRange(31, -1, F, E); Check(F == 30 && E == 31, "a negative page wraps to the last");
		MovePageRange(0, 0, F, E); Check(F == 0 && E == 0, "no moves: an empty page");
		int Seen = 0;
		for (int P = 0; P < MovePages(31); ++P) { MovePageRange(31, P, F, E); Seen += E - F; Check(E - F <= MovesPerPage, "a page holds at most MovesPerPage"); }
		Check(Seen == 31, "every move is on exactly one page");
	}

	// ---- the burned stone's list and the Moves page say a move in the controls the player holds ----
	Group = "how-to";
	{
		// the examples
		Check(HowSentence("L L H", EScheme::Touch) == "Tap ATTACK \xC3\x97" "2, then hold ATTACK", "LLH on a phone: 'Tap ATTACK x2, then hold ATTACK' (" + HowSentence("L L H", EScheme::Touch) + ")");
		Check(HowSentence("L L H", EScheme::Gamepad) == "X X Y", "LLH on a pad keeps its notation in the pad's glyphs: X X Y");
		Check(HowSentence("L L H", EScheme::Keys) == "L L H", "on a keyboard the letters stay");
		Check(HowSentence("H H", EScheme::Touch) == "Hold ATTACK, then hold ATTACK", "HH on a phone: hold = heavy, twice");
		Check(HowSentence("hold L", EScheme::Touch) == "Hold FIRE", "the Ember Cyclone (hold L) is hold FIRE on a phone");
		Check(HowSentence("hold H", EScheme::Touch) == "Hold ATTACK until the ring turns gold", "the Updraft (hold H) is a long hold on ATTACK");
		Check(HowSentence("hold Q + F", EScheme::Touch) == "Hold DODGE and rest your thumb on FIRE", "the Pyreshard: hold DODGE, rest on FIRE");
		Check(HowSentence("air L L H", EScheme::Touch) == "In the air: tap ATTACK \xC3\x97" "2, then hold ATTACK", "air strings say 'in the air'");
		Check(HowSentence("jump then L", EScheme::Touch) == "Tap JUMP, then tap ATTACK", "a jump is its own button");
		Check(HowSentence("E on an open foe (near)", EScheme::Touch) == "Tap PULL on an open foe (near)", "the note after the buttons is kept");
		Check(PadGlyph("L") == "X" && PadGlyph("H") == "Y" && PadGlyph("jump") == "A" && PadGlyph("E") == "RT" && PadGlyph("Q") == "LT" && PadGlyph("F") == "RB" && PadGlyph("Z").empty(), "the pad's glyphs follow IA_* bindings in LGCharacter.cpp");
		// every Tethers move in the moveset: its touch sentence names only phone buttons, never a keyboard letter, and says something
		std::ifstream F(Ue5 + "/LastGod/Content/Data/Moveset.csv");
		std::stringstream Buf;
		Buf << F.rdbuf();
		LGCore::MoveTable T;
		Check(T.LoadMovesetCsv(Buf.str()), "Moveset.csv loads");
		int Moves = 0;
		const std::set<std::string> Buttons = { "ATTACK", "DODGE", "FIRE", "PULL", "JUMP", "USE", "FURY" };
		for (const LGCore::MoveSpec& M : T.All())
		{
			if (M.Weapon != LGCore::EWeapon::Tethers) continue;
			++Moves;
			const std::string Touch = HowSentence(M.Input, EScheme::Touch), Pad = HowSentence(M.Input, EScheme::Gamepad);
			bool bNamesButton = false, bLetter = false;
			std::istringstream In(Touch);
			for (std::string W; In >> W;)
			{
				while (!W.empty() && (W.back() == ',' || W.back() == ':')) W.pop_back();
				bNamesButton = bNamesButton || Buttons.count(W) > 0;
				bLetter = bLetter || W == "L" || W == "H" || W == "E" || W == "Q" || W == "F" || W == "R";
			}
			Check(bNamesButton && !bLetter, M.Id + " (" + M.Input + "): the touch words name a button and no key letter: " + Touch);
			Check(!Pad.empty() && Pad != M.Input, M.Id + ": the pad's glyphs differ from the keyboard letters: " + Pad);
			// repeats folded ("Tap ATTACK x2"), never the raw 'ATTACK ATTACK'
			Check(!Has(Touch, "ATTACK, then tap ATTACK") || Has(M.Input, "H"), M.Id + ": repeated taps are counted: " + Touch);
		}
		Check(Moves >= 20, "the Tethers list is walked (" + std::to_string(Moves) + " moves)");
		// the same strip on the Classic layout, in its own buttons: at the burned stone the upgrade's line said "Hold LIGHT"
		// and the strip under it "hold FIRE"
		Check(HowSentence("hold L", EScheme::Touch, false) == "Hold LIGHT", "the Ember Cyclone on Classic is LIGHT held");
		Check(HowSentence("L L H", EScheme::Touch, false) == "Tap LIGHT \xC3\x97" "2, then tap HEAVY", "LLH on Classic (" + HowSentence("L L H", EScheme::Touch, false) + ")");
		Check(HowSentence("jump then L", EScheme::Touch, false) == "Tap JUMP, then tap LIGHT", "Kindling Dive on Classic (" + HowSentence("jump then L", EScheme::Touch, false) + ")");
		Check(HowSentence("hold Q + F", EScheme::Touch, false) == "Hold DODGE and rest your thumb on FIRE", "the Pyreshard on Classic (" + HowSentence("hold Q + F", EScheme::Touch, false) + ")");
		const std::set<std::string> ClassicButtons = { "LIGHT", "HEAVY", "DODGE", "FIRE", "PULL", "JUMP" };
		for (const LGCore::MoveSpec& M : T.All())
		{
			Check(HowSentence(M.Input, EScheme::Touch, true) == HowSentence(M.Input, EScheme::Touch) && HowSentence(M.Input, EScheme::Gamepad, false) == HowSentence(M.Input, EScheme::Gamepad)
				&& HowSentence(M.Input, EScheme::Keys, false) == M.Input, M.Id + ": Simple, a pad and a keyboard read as before");
			if (M.Weapon != LGCore::EWeapon::Tethers) continue;
			const Diagram D = HowDiagram(M.Input, EScheme::Touch, false), Page = MoveDiagram(LGCore::LayoutInput(M.Input, false));
			int Named = 0;
			bool bOnlyHis = true;
			for (const Glyph& G : D.Steps)
				if (G.Kind == EGlyph::Button) { ++Named; bOnlyHis = bOnlyHis && ClassicButtons.count(G.Label.substr(0, G.Label.find(' '))) > 0; }
			const std::string Said = HowSentence(M.Input, EScheme::Touch, false);
			Check(Named > 0 && bOnlyHis && !Has(Said, "ATTACK"), M.Id + " (" + M.Input + ") on Classic: buttons Classic has: " + Said);
			std::set<std::string> OnStrip, OnPage;
			for (const Glyph& G : D.Steps) if (G.Kind == EGlyph::Button) OnStrip.insert(G.Label.substr(0, G.Label.find(' ')));
			for (const Glyph& G : Page.Steps) if (G.Kind == EGlyph::Button) OnPage.insert(G.Label);
			Check(OnStrip == OnPage, M.Id + ": the stone and the Moves page name the same buttons");
		}
		// the HUD's stone menu and the Moves page use the tested words, and the old raw list is gone
		std::ifstream H(Ue5 + "/LastGod/Source/LastGod/Private/LGHUD.cpp");
		std::stringstream HB;
		HB << H.rdbuf();
		Check(Has(HB.str(), "G::HowDiagram(") && !Has(HB.str(), "UTF8_TO_TCHAR(M.Input.c_str()), UTF8_TO_TCHAR(M.Name.c_str()), bLocked"), "the stone menu draws moves with HowDiagram, not the raw input strings");
		Check(Has(HB.str(), "G::HowDiagram(M->Input, Scheme, bSimple)") && Has(HB.str(), "G::HowSentence(M->Input, Scheme, bSimple)") && Has(HB.str(), "LGTouch::IsOn() ? 1 : 0, bSimple ? 1 : 0);"),
			"in the layout in use, and built again when the layout is changed");
	}

	// pages-6: the Move List names no key a phone lacks, and the tips send players to a row that exists
	Group = "move list words";
	{
		std::ifstream F(Ue5 + "/LastGod/Content/Data/Moveset.csv");
		std::stringstream Buf;
		Buf << F.rdbuf();
		LGCore::MoveTable T;
		Check(T.LoadMovesetCsv(Buf.str()), "Moveset.csv loads");
		int Bare = 0;
		std::string Which;
		for (const LGCore::MoveSpec& M : T.All())
			for (const std::string& Line : { M.Line, MoveLineWords(M.Line) })
			{
				std::string Word;
				for (std::size_t I = 0; I <= Line.size(); ++I)
				{
					const char C = I < Line.size() ? Line[I] : ' ';
					if (std::isalpha(static_cast<unsigned char>(C))) { Word += C; continue; }
					if (Word == "H" || Word == "L" || Word == "E" || Word == "F" || Word == "Q") { ++Bare; Which += M.Id + " "; }
					Word.clear();
				}
			}
		Check(Bare == 0, "no line of Moveset.csv names a key (H, L, E, F, Q) as a word of its own: " + Which);
		// (the table the engine imported before this change still says them: the page prints MoveLineWords)
		Check(MoveLineWords("Both brands scoop a foe off the ground and throw it high for an air string; keep H held to leap after it.") == "Both brands scoop a foe off the ground and throw it high for an air string; keep the button held to leap after it."
			&& MoveLineWords("Dive from a jump with both brands; keep pressing L or H to carry the string on landing.") == "Dive from a jump with both brands; keep striking to carry the string on landing."
			&& MoveLineWords("Seize an open foe by the throat and smash it into the ground. H while lifting: Cinder Hurl.") == "Seize an open foe by the throat and smash it into the ground. A heavy blow while lifting: Cinder Hurl.",
			"the three old lines read without keys");
		std::ifstream Gs(Ue5 + "/LastGod/Source/LastGod/Private/LGCore/LGGuides.cpp");
		std::stringstream GB;
		GB << Gs.rdbuf();
		std::ifstream Ms(Ue5 + "/LastGod/Source/LastGod/Private/LGMenu.cpp");
		std::stringstream MB;
		MB << Ms.rdbuf();
		Check(!Has(GB.str(), "Pause > Moves\"") && Has(GB.str(), "Pause > Move List") && Has(MB.str(), "TEXT(\"Move List\")"), "the tips name the row 'Move List' that the pause and Settings pages have");
		Check(Has(MB.str(), "LGCore::Guides::MoveLineWords(M.Line)"), "wiring: the Move List prints MoveLineWords");
	}

	// pages-6: every description of the Move List, its last page and the notices end inside the screen and above the
	// foot line, measured in the face they are drawn in (Roboto Bold), as LGMenu.cpp lays them out
	Group = "move list on the screen";
	{
		namespace ML = LGCore::MenuLayout;
		const auto File = [&](const std::string& P) { std::ifstream F(Ue5 + P); std::stringstream B; B << F.rdbuf(); return B.str(); };
		const std::string Menu = File("/LastGod/Source/LastGod/Private/LGMenu.cpp");
		LGCore::MoveTable T;
		Check(T.LoadMovesetCsv(File("/LastGod/Content/Data/Moveset.csv")), "Moveset.csv loads");
		// (the last page's words, every power woken, out of the source: Simple's, then Classic's)
		const std::size_t E0 = Menu.find("FString ULGMenuWidget::MoveExtras() const"), E1 = Menu.find("return Out;", E0);
		std::string Extras[2], Woken;
		{
			std::vector<std::string> Lit;
			for (std::size_t At = Menu.find("TEXT(\"", E0); At != std::string::npos && At < E1; At = Menu.find("TEXT(\"", At + 1))
			{
				std::string S = Menu.substr(At + 6, Menu.find("\")", At) - At - 6);
				for (std::size_t N = S.find("\\n"); N != std::string::npos; N = S.find("\\n")) S.replace(N, 2, "\n");
				Lit.push_back(S);
			}
			Check(Lit.size() == 7 && Has(Lit[0], "PULL: Tether Pull") && Has(Lit[2], "FURY: Ash Fury") && Has(Lit[6], "Galehook (woken)"), "the last page's words are read, the three powers among them");
			if (Lit.size() == 7) { Woken = Lit[4] + Lit[5] + Lit[6]; Extras[0] = Lit[0] + Lit[1] + Woken; Extras[1] = Lit[2] + Woken; }
		}
		struct Phone { const char* Name; float Wpx, Hpx, Dpi, SidePt, BarPt, ShortPt; };
		const Phone Phones[] = { { "iPhone 16", 2556, 1179, 460, 59, 21, 393 }, { "iPhone 16 Pro Max", 2868, 1320, 460, 59, 21, 440 }, { "iPhone 13 mini", 2340, 1080, 476, 50, 21, 375 },
			{ "iPhone SE", 1334, 750, 326, 0, 0, 375 }, { "Android 6.1 in", 2340, 1080, 420, 0, 0, 0 }, { "Android 1600x720", 1600, 720, 270, 0, 0, 0 }, { "iPad 4:3", 2048, 1536, 264, 0, 20, 768 },
			{ "iPad 11 in", 2388, 1668, 264, 0, 20, 834 } };
		const auto Wide10 = [](const std::string& S) { return LGMenuFont::Width(S, MoveLineSize); };
		const int Moves = static_cast<int>(T.All().size());
		for (const Phone& Ph : Phones)
		{
			const float Slate = Ph.Hpx / 1080.f, W = Ph.Wpx / Slate, U = (Ph.Dpi / 160.f) / Slate, Edge = W * 0.5f;
			ML::FInsets Safe;
			if (Ph.ShortPt > 0.f) { const float PerPt = 1080.f / Ph.ShortPt; Safe.L = Safe.R = Ph.SidePt * PerPt; Safe.B = Ph.BarPt * PerPt; }
			const ML::FLayout L = ML::Compute(3, W, 1080.f, U, false, false, Safe); // (Next page, Previous page or Back)
			const std::string At = std::string(Ph.Name) + ": ";
			int Broken = 0;
			for (const bool bSimple : { true, false })
			{
				for (int Page = 0; Page < MovePages(Moves); ++Page)
				{
					int First = 0, End = 0;
					MovePageRange(Moves, Page, First, End);
					float Y = MovesTop;
					for (int I = First; I < End; ++I)
					{
						const LGCore::MoveSpec& M = T.All()[I];
						const std::string Words = LGCore::LayoutInput(M.Input, bSimple), Whole = Words + "   -   " + MoveLineWords(M.Line);
						const std::vector<std::string> Lines = WrapLine(Whole, MoveLineRoom(L.Right), Wide10);
						std::string Back;
						for (const std::string& One : Lines)
						{
							Back += One;
							const float EndX = MovesPanelX + MoveLineX + Wide10(One.substr(0, One.find_last_not_of(' ') + 1));
							if (EndX > L.Right + 0.5f) Check(false, At + M.Name + " ends " + std::to_string(static_cast<int>(EndX - L.Right)) + " units past the safe edge (the screen's is " + std::to_string(static_cast<int>(Edge)) + ")");
						}
						Broken += Lines.size() > 1;
						Check(Back == Whole, At + "no word of " + M.Name + " is lost");
						// (the strip under it, as ShowMoves places it: pills, signs, the note)
						const Diagram D = MoveDiagram(Words);
						float X = 0.f;
						for (const Glyph& G : D.Steps) X += G.Kind == EGlyph::Button ? 30.f + 8.f * static_cast<float>(G.Label.size()) : G.Kind == EGlyph::Air ? 92.f : G.Kind == EGlyph::Plus ? 20.f : 40.f;
						Check(MovesPanelX + X + 4.f + Wide10(D.Note) <= L.Right, At + "the buttons of " + M.Name + " end inside the screen");
						Y += MoveRowTall(static_cast<int>(Lines.size()));
					}
					Check(Y <= L.HintY, At + "page " + std::to_string(Page + 1) + " ends above the foot line: " + std::to_string(static_cast<int>(Y)) + " of " + std::to_string(static_cast<int>(L.HintY)));
				}
				// the last page: beside the rows, wrapped at the safe edge, 12 sp
				const int Pt = ML::FontFor(12.f, U);
				const float X = L.ListRight() + L.ColGap, Room = std::max(200.f, L.Right - X);
				Check(X + Room <= L.Right + 0.5f, At + "the last page's words have room beside the rows");
				int Rows = 0;
				std::stringstream Ss(Extras[bSimple ? 0 : 1]);
				for (std::string One; std::getline(Ss, One);) Rows += static_cast<int>(WrapLine(One, Room, [Pt](const std::string& S) { return LGMenuFont::Width(S, Pt); }).size());
				const float Low = L.Top + static_cast<float>(Rows) * static_cast<float>(Pt) * 4.f / 3.f * 1.172f;
				Check(Rows >= 5 && Low <= L.HintY, At + (bSimple ? "Simple" : "Classic") + ": the last page with all three powers ends above the foot line: " + std::to_string(static_cast<int>(Low)) + " of " + std::to_string(static_cast<int>(L.HintY)));
			}
			std::printf("  move list, %s: %d descriptions of %d on more than one line\n", Ph.Name, Broken, 2 * Moves);
		}
		Check(Has(Menu, "LGCore::Guides::WrapLine(std::string(TCHAR_TO_UTF8(*Words)) + \"   -   \" + LGCore::Guides::MoveLineWords(M.Line), Room, LineWidth)") && Has(Menu, "MoveLineRoom(LGTouch::IsOn() ? TouchLayout(Rows().Num()).Right"), "wiring: LGMenu.cpp lays the Move List out by these rules");
	}

	// the pages are made of the lines as they are drawn, as many as stand above the help line, on every screen
	Group = "the notices' pages";
	{
		namespace ML = LGCore::MenuLayout;
		const auto File = [&](const std::string& P) { std::ifstream F(Ue5 + P); std::stringstream B; B << F.rdbuf(); return B.str(); };
		const std::string Text = File("/LICENSE"), Menu = File("/LastGod/Source/LastGod/Private/LGMenu.cpp");
		const auto WordsOf = [](const std::string& T) { std::istringstream In(T); std::vector<std::string> W; for (std::string One; In >> One;) W.push_back(One); return W; };
		const auto LinesOf = [](const std::string& T) { std::istringstream In(T); std::vector<std::string> L; for (std::string One; std::getline(In, One);) L.push_back(One); return L; };
		Check(WordsOf(Text).size() > 800, "a long text is read");
		// every line inside the width, every page inside its lines, every word once and in order
		const auto Good = [&](const std::string& At, const std::string& T, float Room, int Max, const auto& Width) -> int
		{
			const std::vector<std::string> Pg = NoticePages(T, Room, Max, Width);
			std::string Whole;
			int Wide = 0, Tall = 0, Edge = 0;
			for (const std::string& P : Pg)
			{
				const std::vector<std::string> L = LinesOf(P);
				Tall += static_cast<int>(L.size()) > Max;
				Edge += L.empty() || L.front().empty() || L.back().empty();
				for (const std::string& One : L) Wide += Width(One) > Room + 0.01f;
				Whole += P;
			}
			Check(!Pg.empty() && Wide == 0, At + "no line is wider than the page (" + std::to_string(Wide) + " are)");
			Check(Tall == 0 && Edge == 0, At + "no page has more than " + std::to_string(Max) + " lines, none begins or ends with an empty one");
			// (an address wider than a phone's page goes on in the next line: there the letters are compared)
			int Broken = 0;
			std::string Mine, His;
			for (const std::string& One : WordsOf(T)) { Broken += Width("  " + One) > Room; His += One; }
			for (const std::string& One : WordsOf(Whole)) Mine += One;
			Check(Mine == His && Broken <= 1 && WordsOf(Whole).size() <= WordsOf(T).size() + 2 * static_cast<std::size_t>(Broken) && (Broken > 0 || WordsOf(Whole) == WordsOf(T)), At + "every word is there once and in its place");
			return static_cast<int>(Pg.size());
		};
		struct Screen { const char* Name; float Wpx, Hpx, Dpi, SidePt, BarPt, ShortPt; };
		const Screen Screens[] = { { "iPhone 16", 2556, 1179, 460, 59, 21, 393 }, { "iPhone 16 Pro Max", 2868, 1320, 460, 59, 21, 440 }, { "iPhone 13 mini", 2340, 1080, 476, 50, 21, 375 },
			{ "iPhone SE", 1334, 750, 326, 0, 0, 375 }, { "Android 6.1 in", 2340, 1080, 420, 0, 0, 0 }, { "Android 1600x720", 1600, 720, 270, 0, 0, 0 }, { "iPad 4:3", 2048, 1536, 264, 0, 20, 768 },
			{ "iPad 11 in", 2388, 1668, 264, 0, 20, 834 } };
		for (const Screen& Sc : Screens)
		{
			const float Slate = Sc.Hpx / 1080.f, W = Sc.Wpx / Slate, U = (Sc.Dpi / 160.f) / Slate;
			ML::FInsets Safe;
			if (Sc.ShortPt > 0.f) { const float PerPt = 1080.f / Sc.ShortPt; Safe.L = Safe.R = Sc.SidePt * PerPt; Safe.B = Sc.BarPt * PerPt; }
			ML::FLayout L = ML::Compute(2, W, 1080.f, U, false, false, Safe);
			L.ColW = std::min(L.ColW, NoticesRowsDp * U); // (as ULGMenuWidget::TouchLayout)
			const int Pt = ML::FontFor(NoticesSp, U);
			const float LineH = std::ceil(static_cast<float>(Pt) * 4.f / 3.f * 1.172f) + 1.f, RowW = LGMenuFont::Width("Next page   (88 / 88)", L.RowPt);
			const float Foot[] = { L.HintY, L.HintY - 0.4f * static_cast<float>(L.HintPt) * 4.f / 3.f }; // (the second: a phone that draws a smaller picture)
			for (const float HintTop : Foot)
			{
				const FNoticesBox B = NoticesOnPhone(L, RowW, HintTop, Pt, LineH);
				const std::string At = std::string(Sc.Name) + ": ";
				const float BandEnd = L.Left + ML::BandWidth(L.ColW, RowW, U);
				Check(B.X > BandEnd && B.X + B.Room <= L.Right + 0.5f, At + "the notices stand between the rows' band and the safe edge");
				Check(B.Y >= L.Top && B.Y + static_cast<float>(B.Lines) * LineH <= HintTop - 6.f * U, At + "a full page ends clear above the help line");
				Check(B.Lines >= 12 && B.Room >= 25.f * static_cast<float>(Pt) * 4.f / 3.f * 0.53f, At + "a page holds " + std::to_string(B.Lines) + " lines of " + std::to_string(static_cast<int>(B.Room)) + " units: enough to read");
				Good(At, Text, B.Room, B.Lines, [Pt](const std::string& T) { return LGMenuFont::Width(T, Pt); });
			}
		}
		// the computer: 16:9, 16:10, 4:3, 21:9, at the size the notices have there
		for (const float Wide : { 1920.f, 1728.f, 1440.f, 2520.f })
		{
			const float LineH = std::ceil(static_cast<float>(MenuDensePt) * 4.f / 3.f * 1.172f) + 1.f;
			const FNoticesBox B = NoticesOnDesktop(Wide * 0.5f, LineH);
			const std::string At = "computer " + std::to_string(static_cast<int>(Wide)) + " wide: ";
			Check(B.X + B.Room <= Wide * 0.5f - 10.f && B.Y + static_cast<float>(B.Lines) * LineH < MenuFooterY, At + "inside the screen, above the key hints");
			Good(At, Text, B.Room, B.Lines, [](const std::string& T) { return LGMenuFont::Width(T, MenuDensePt); });
		}
		// by letters, one unit each
		const auto Letters = [](const std::string& T) { return static_cast<float>(T.size()); };
		for (const int Room : { 1, 2, 3, 7, 20, 40, 400 }) for (const int Max : { 1, 2, 5, 30 })
		{
			std::string Whole, Flat;
			std::size_t Wide = 0, Tall = 0;
			for (const std::string& P : NoticePages(Text, static_cast<float>(Room), Max, Letters))
			{
				const std::vector<std::string> L = LinesOf(P);
				Tall += static_cast<int>(L.size()) > Max;
				for (const std::string& One : L) Wide += static_cast<int>(One.size()) > std::max(Room, 3); // (a list's further line: two spaces and at least one letter)
				Whole += P;
			}
			for (const char C : Text) if (C > ' ') Flat += C;
			Whole.erase(std::remove_if(Whole.begin(), Whole.end(), [](char C) { return C <= ' '; }), Whole.end());
			Check(Whole == Flat && Wide == 0 && Tall == 0, "a page " + std::to_string(Room) + " letters wide and " + std::to_string(Max) + " lines high: a word that is wider goes on in the next line, no letter lost");
		}
		using Strings = std::vector<std::string>;
		Check(NoticePages("one two\nthree four\n\nfive\n", 13.f, 9, Letters) == Strings({ "one two three\nfour\n\nfive\n" }), "a paragraph's lines are joined, a blank line stays");
		Check(NoticePages("- a b\n  c d\n- e\n", 5.f, 9, Letters) == Strings({ "- a b\n  c d\n- e\n" }) && NoticePages("- a b\r\n  c d\r\n", 99.f, 9, Letters) == Strings({ "- a b c d\n" }), "a list keeps its lines, what goes on stands two spaces in");
		Check(NoticePages("abcdefgh ij\n", 3.f, 2, Letters) == Strings({ "abc\ndef\n", "gh\nij\n" }) && NoticePages("\u0905\u0906", 0.f, 9, Letters) == Strings({ "\u0905\n\u0906\n" }), "a word wider than the page is broken between letters, never inside one");
		Check(NoticePages("(a.b/cd/ef-gh):", 9.f, 9, Letters) == Strings({ "(a.b/cd/\nef-gh):\n" }), "an address is broken after a stroke where it has one");
		Check(NoticePages("a\n\f\nb\n", 9.f, 9, Letters) == Strings({ "a\n", "b\n" }) && NoticePages("", 9.f, 9, Letters).empty() && NoticePages("a b", 9.f, 9, Letters) == Strings({ "a b\n" }), "a form feed ends the page; nothing makes no page; a last line without an end is kept");
		Check(Has(Menu, "LGCore::Guides::NoticePages(TCHAR_TO_UTF8(*Text), Now.Box.Room, Now.Box.Lines") && Has(Menu, "LGCore::Guides::NoticesOnPhone(L, ") && Has(Menu, "LGCore::Guides::NoticesOnDesktop(")
			&& Has(Menu, "GetMaxCharacterHeight(Font, Now.Scale)") && Has(Menu, "S->SetPosition(FVector2D(GNotices.Box.X, GNotices.Box.Y));\n\t\tBodyText->SetWrapTextAt(0.f);"), "wiring: the menu makes the pages by these rules from the drawn font, and does not wrap them a second time");
		Check(Has(Menu, "S->SetPosition(FVector2D(RowsLeft, LGCore::Guides::MenuFooterY));") && !Has(Menu, "360.f : LGCore::Guides::MenuFooterY") && Has(Menu, "NoticePage = FMath::Clamp(NoticePage, 0, NoticePages().Num() - 1)"), "wiring: the help line stands where every page has it; the page number is held inside the pages there are");
	}

	std::printf("guides: %d checks, %d failed\n", Checks, Failures);
	return Failures == 0 ? 0 : 1;
}
