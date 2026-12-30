// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// guides, engine-free (ULGGuideSubsystem and the HUD call these; Tests/LGGuidesTests.cpp checks them):
//   Hints        a contextual hint only when the player struggles with a move they have never used, and never again
//                once they use it; at most one each GlobalCooldown seconds, each hint at most once each HintCooldown
//                seconds, and SessionCap hints a session
//   Tips         a loading-screen tip and a death-screen tip (by what killed Arin), in phone words on a phone
//   SimpleInput  a move's input from the moveset (L, H, E, Q, F, hold, air) in the 1.0.31 phone buttons' words
#pragma once

#include <algorithm>
#include <string>
#include <vector>

namespace LGCore
{
namespace Guides
{
	// the moves the hints teach; a move the player has used once is "learned" for good (Settings: HintsLearned)
	enum class EMove : int { Attack, Heavy, Dodge, Block, Pull, Use, Fire, Fury, Jump, Count };
	const char* MoveName(EMove M);
	inline bool Learned(unsigned Mask, EMove M) { return (Mask >> static_cast<int>(M)) & 1u; }
	inline unsigned Learn(unsigned Mask, EMove M) { return Mask | (1u << static_cast<int>(M)); }

	enum class EHint : int { Block, Dodge, Use, Pull, Fury, Heavy, Fire, None };
	// the move whose first use retires a hint for good
	EMove RetiredBy(EHint H);

	// what the game saw since the hint's own counter last reset (ULGGuideSubsystem keeps these)
	struct Struggle
	{
		int BlockableDeaths = 0;      // defeats in a row whose last blow could have been blocked
		int UnblockableDeaths = 0;    // defeats in a row whose last blow had to be dodged (an unblockable or a grab)
		float LowHealthNoDodge = 0.f; // seconds below 30% health in a fight without a roll or a block
		float StuckAtPrompt = 0.f;    // seconds a USE prompt has been up without the press
		float FarFoeNoPull = 0.f;     // seconds a marked foe stood 5 m+ away in a fight and no pull was thrown
		float FuryFullUnused = 0.f;   // seconds the Fury meter sat full
		int FightsNoHeavy = 0;        // fights won in a row without a heavy
		int FightsNoFire = 0;         // fights won in a row without FIRE (after the ember wakes)
		bool bHasFire = false, bHasTethers = false;
		bool bBusy = false;           // a cutscene, a menu, the practice or a scene's line: no hint now
	};
	constexpr int BlockDeaths = 2, DodgeDeaths = 2, NoHeavyFights = 3, NoFireFights = 3;
	constexpr float LowHealthSeconds = 8.f, PromptSeconds = 15.f, FarFoeSeconds = 20.f, FurySeconds = 20.f;
	constexpr double GlobalCooldown = 45.0, HintCooldown = 120.0;
	constexpr int SessionCap = 4;

	// does this struggle call for this hint (ignoring learned moves and cooldowns)
	bool Wants(EHint H, const Struggle& S);

	struct HintState
	{
		unsigned Learned = 0;       // persisted
		int Shown = 0;              // this session
		double LastAny = -1e9;
		double Last[static_cast<int>(EHint::None)] = { -1e9, -1e9, -1e9, -1e9, -1e9, -1e9, -1e9 };
	};
	// the hint to show now (survival first: Block, Dodge, then Use, Pull, Fury, Heavy, Fire), or None
	EHint Pick(const Struggle& S, const HintState& St, double Now);
	void MarkShown(HintState& St, EHint H, double Now);
	// the hint's line: phone words on a phone (the context button's word is passed in: USE or PULL), keys on a desktop
	std::string HintLine(EHint H, bool bTouch, bool bHinglish);

	// ---- tips ----
	enum class EDeath { Unknown, Blockable, Unblockable, Fall, Boss, Crowd };
	// what killed Arin: a fall, else a boss's blow, else an unblockable blow, else three or more foes on him, else a blow
	EDeath DeathCause(bool bFell, bool bBoss, bool bUnblockable, int FoesNear, bool bHadBlow);
	// a tip for the loading screen: rotates with Seed, only tips about what the player has by this part of the Book
	// (Part 1..10: FIRE, FURY and the powers from Part 2 on, Undertow from Part 3, Hearthbrand from Part 4)
	std::string LoadingTip(int Part, int Seed, bool bTouch);
	// a tip for the defeat: about what killed him, rotating with Seed; a move the player has not learned comes first
	std::string DeathTip(EDeath Cause, int Seed, bool bTouch, unsigned LearnedMask);
	// every tip in the pool (tests: none is empty, none names a key on a phone or a button on a desktop)
	std::vector<std::string> AllTips(bool bTouch);

	// ---- the Moves page ----
	// "L L H" -> "ATTACK ATTACK hold ATTACK", "hold Q + F" -> "hold DODGE, rest on FIRE", "air E" -> "air PULL"
	std::string SimpleInput(const std::string& Input);

	// the Moves page's illustration: a move's input words drawn as a strip of button glyphs with tap / hold marks.
	// Words are SimpleInput's, PhoneInput's or the keyboard's letters: "hold DODGE, rest on FIRE" -> [DODGE hold] [+]
	// [FIRE rest]; "air ATTACK ATTACK" -> [in the air] [ATTACK] [ATTACK]; "PULL then hold ATTACK" -> [PULL] [then]
	// [ATTACK hold]; whatever follows the buttons ("on an open foe (near)") is the glyph strip's note
	enum class EGlyph { Button, Air, Then, Plus };
	enum class EMark { Tap, Hold, HoldLong, Rest, RestLong };
	struct Glyph { EGlyph Kind = EGlyph::Button; std::string Label; EMark Mark = EMark::Tap; };
	struct Diagram { std::vector<Glyph> Steps; std::string Note; };
	Diagram MoveDiagram(const std::string& Words);
	bool IsButtonWord(const std::string& Word);
	const char* MarkWord(EMark M); // "tap", "hold", "hold long", "rest on", "rest on long"
	// ---- a move's input said to the player in the controls they hold (the burned stone's list, the Moves page) ----
	// The moveset's own strings are the keyboard's letters ("L L H": J J K). Nobody on a phone has an L or an H, so:
	//   Touch    the buttons' words with their marks, repeats counted:  "Tap ATTACK x2, then hold ATTACK"
	//   Gamepad  the notation kept, in the pad's glyphs (X on the left face button, Y on the top, A, RT, LT, RB):  "X X Y"
	//   Keys     the letters as they are (a desktop with no pad)
	// Where a move cannot be done on touch the touch words say what does it instead (hold ATTACK for H, hold FIRE for the
	// Cyclone); LGCore tests walk every Tethers move and fail one whose touch words name a key
	enum class EScheme { Keys, Touch, Gamepad };
	// Touch asks the layout in use as well (LGCore::LayoutInput, the Moves page's words): Classic has LIGHT and HEAVY, no
	// ATTACK, and its Cyclone is LIGHT held
	// the glyph strip for a move in a scheme: Touch steps with "x2" folded into the label ("ATTACK x2"), Gamepad steps the pad's glyphs
	Diagram HowDiagram(const std::string& KeyInput, EScheme Scheme, bool bSimple = true);
	// the same as one sentence: "Tap ATTACK x2, then hold ATTACK" / "X X Y" / "L L H"
	std::string HowSentence(const std::string& KeyInput, EScheme Scheme, bool bSimple = true);
	// "L" -> "X": one keyboard token in the pad's glyph ("" when it has none); jump A, L X, H Y, E RT, Q LT, F RB, R DPad-up
	std::string PadGlyph(const std::string& KeyToken);

	// the page is paged (the list's last lines ran under the footer): MovesPerPage rows of
	// MoveRowH from MovesTop, ending above the footer (MenuFooterY) with a gap; the last page also has the extras text
	constexpr int MovesPerPage = 6;
	constexpr float MovesTop = -230.f, MoveRowH = 64.f, MenuFooterY = 300.f, MovesExtrasH = 110.f;
	// the desktop menu's band behind the selected row: wide enough for the row's text (18 pt: 10.7 px a letter measured
	// on the Book Two page, drawn 24 px in). past 44 letters the band grows with the row (the locked chapters'
	// rows, up to 66 letters)
	constexpr float MenuLetterPx = 10.7f, MenuRowInsetPx = 24.f;
	inline float MenuBandWidth(int Chars, bool bMany) { return Chars > 44 ? MenuRowInsetPx + 16.f + 11.f * static_cast<float>(Chars) : (bMany || Chars > 36) ? 520.f : 420.f; }
	// (the Windows pass at 1080p: the page's notes and the key hints were 11 and 12 pt, letters 9-10
	// px tall): the desktop menu's small print is 14 pt (about 14 px of letter at 1080p, and it scales with the screen).
	// The move list's last lines and the notices keep 11 pt: they are set to fit their pages at that size
	constexpr int MenuSmallPt = 14, MenuDensePt = 11;
	constexpr float MenuSideWrap = 980.f; // the notes right of the rows: wrapped inside the screen (they start 40 left of its centre)
	inline int MenuBodyPt(bool bDensePage) { return bDensePage ? MenuDensePt : MenuSmallPt; }
	int MovePages(int Moves);                               // >= 1
	void MovePageRange(int Moves, int Page, int& First, int& End); // [First, End) of the moves on that page (wraps Page)
	// 1.0.50, pages-6: a move's line in words a phone and a keyboard share: three lines of the table named the keys H and L
	// ("keep H held", "keep pressing L or H", "H while lifting"), which a phone does not have. The Move List prints this
	std::string MoveLineWords(const std::string& Line);
	// pages-6 (tablets: 19 of 30 descriptions ran off a 4:3 screen): what a move does is broken into lines inside the
	// screen, and the moves under it stand lower by the lines it took. Where every line fits, nothing moves.
	// MovesPanelX: the page's left edge from the screen's middle; MoveLineX: where a description starts on it
	constexpr float MovesPanelX = -40.f, MoveLineX = 200.f, MoveLineH = 16.f;
	constexpr int MoveLineSize = 10;
	inline float MoveLineRoom(float Right) { return std::max(200.f, Right - MovesPanelX - MoveLineX); }
	inline float MoveRowTall(int Lines) { return MoveRowH + MoveLineH * static_cast<float>(std::max(1, Lines) - 1); }
	// Width(text): its drawn width. Broken at spaces only
	template <class FWidth>
	std::vector<std::string> WrapLine(const std::string& T, float Room, FWidth&& Width)
	{
		std::vector<std::string> Out(1);
		for (std::size_t I = 0; I < T.size();)
		{
			std::size_t E = T.find(' ', I);
			E = E == std::string::npos ? T.size() : T.find_first_not_of(' ', E);
			if (E == std::string::npos) E = T.size();
			const std::string Word = T.substr(I, E - I);
			const std::string Bare = Word.substr(0, Word.find_last_not_of(' ') + 1);
			if (!Out.back().empty() && Width(Out.back() + Bare) > Room) Out.emplace_back();
			Out.back() += Word;
			I = E;
		}
		return Out;
	}
	// the notices (Licences) are a page of small print 980 wide: on a narrow screen it starts further left, but never over the
	// rows (RowsEnd), and is wrapped at the screen's edge
	inline float NoticesX(float Right, float RowsEnd) { return std::max(RowsEnd, std::min(MovesPanelX, Right - MenuSideWrap)); }
	inline float NoticesWrap(float Right, float X) { return std::min(MenuSideWrap, Right - X); }
}
}
