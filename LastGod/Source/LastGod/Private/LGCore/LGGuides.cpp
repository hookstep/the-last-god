// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGGuides.h"
#include "LGCore/LGPhone.h"
#include <sstream>
#include <cstdlib>
#include <cctype>
#include <cstring>
#include <utility>

namespace LGCore
{
namespace Guides
{
	const char* MoveName(EMove M)
	{
		switch (M)
		{
		case EMove::Attack: return "attack";
		case EMove::Heavy: return "heavy";
		case EMove::Dodge: return "dodge";
		case EMove::Block: return "block";
		case EMove::Pull: return "pull";
		case EMove::Use: return "use";
		case EMove::Fire: return "fire";
		case EMove::Fury: return "fury";
		case EMove::Jump: return "jump";
		default: return "?";
		}
	}

	EMove RetiredBy(EHint H)
	{
		switch (H)
		{
		case EHint::Block: return EMove::Block;
		case EHint::Dodge: return EMove::Dodge;
		case EHint::Use: return EMove::Use;
		case EHint::Pull: return EMove::Pull;
		case EHint::Fury: return EMove::Fury;
		case EHint::Heavy: return EMove::Heavy;
		case EHint::Fire: return EMove::Fire;
		default: return EMove::Count;
		}
	}

	bool Wants(EHint H, const Struggle& S)
	{
		switch (H)
		{
		case EHint::Block: return S.BlockableDeaths >= BlockDeaths;
		case EHint::Dodge: return S.UnblockableDeaths >= DodgeDeaths || S.LowHealthNoDodge >= LowHealthSeconds;
		case EHint::Use: return S.StuckAtPrompt >= PromptSeconds;
		case EHint::Pull: return S.bHasTethers && S.FarFoeNoPull >= FarFoeSeconds;
		case EHint::Fury: return S.FuryFullUnused >= FurySeconds;
		case EHint::Heavy: return S.FightsNoHeavy >= NoHeavyFights;
		case EHint::Fire: return S.bHasFire && S.FightsNoFire >= NoFireFights;
		default: return false;
		}
	}

	EHint Pick(const Struggle& S, const HintState& St, double Now)
	{
		if (S.bBusy || St.Shown >= SessionCap || Now - St.LastAny < GlobalCooldown) return EHint::None;
		for (int I = 0; I < static_cast<int>(EHint::None); ++I)
		{
			const EHint H = static_cast<EHint>(I);
			if (Learned(St.Learned, RetiredBy(H))) continue;
			if (Now - St.Last[I] < HintCooldown) continue;
			if (Wants(H, S)) return H;
		}
		return EHint::None;
	}

	void MarkShown(HintState& St, EHint H, double Now)
	{
		if (H == EHint::None) return;
		++St.Shown;
		St.LastAny = Now;
		St.Last[static_cast<int>(H)] = Now;
	}

	std::string HintLine(EHint H, bool bTouch, bool bHinglish)
	{
		if (bTouch && bHinglish)
		{
			switch (H)
			{
			case EHint::Block: return "Tip: DODGE hold karo = block. Waar se theek pehle = parry";
			case EHint::Dodge: return "Tip: DODGE tap karo, roll karke bacho";
			case EHint::Use: return "Tip: USE dabao";
			case EHint::Pull: return "Tip: door wale dushman pe PULL dabao";
			case EHint::Fury: return "Tip: FURY taiyaar hai, tap karo";
			case EHint::Heavy: return "Tip: ATTACK hold karo = heavy, guard tod do";
			case EHint::Fire: return "Tip: FIRE tap karo, bheed jala do";
			default: return std::string();
			}
		}
		if (bTouch)
		{
			switch (H)
			{
			case EHint::Block: return "Tip: hold DODGE to block. Block just as the blow lands to parry";
			case EHint::Dodge: return "Tip: red blows can't be blocked. Tap DODGE to roll clear";
			case EHint::Use: return "Tip: tap USE";
			case EHint::Pull: return "Tip: tap PULL to hook a far foe";
			case EHint::Fury: return "Tip: FURY is ready. Tap it";
			case EHint::Heavy: return "Tip: hold ATTACK for a heavy blow. It breaks guards";
			case EHint::Fire: return "Tip: tap FIRE to burn a crowd";
			default: return std::string();
			}
		}
		switch (H)
		{
		case EHint::Block: return "Tip: hold Q to block. Block just as the blow lands to parry";
		case EHint::Dodge: return "Tip: red blows can't be blocked. Press Shift to roll clear";
		case EHint::Use: return "Tip: press E";
		case EHint::Pull: return "Tip: press E to hook a far foe";
		case EHint::Fury: return "Tip: Fury is ready. Press R";
		case EHint::Heavy: return "Tip: K (right mouse) is a heavy blow. It breaks guards";
		case EHint::Fire: return "Tip: press F to burn a crowd";
		default: return std::string();
		}
	}

	EDeath DeathCause(bool bFell, bool bBoss, bool bUnblockable, int FoesNear, bool bHadBlow)
	{
		if (bFell) return EDeath::Fall;
		if (!bHadBlow) return EDeath::Unknown;
		if (bBoss) return EDeath::Boss;
		if (bUnblockable) return EDeath::Unblockable;
		if (FoesNear >= 3) return EDeath::Crowd;
		return EDeath::Blockable;
	}

	namespace
	{
		struct Tip { const char* Touch; const char* Keys; int FromPart; };
		// general tips for the loading screen
		const Tip Loading[] = {
			{ "Tap ATTACK in a rhythm for a longer combo", "Press J in a rhythm for a longer combo", 1 },
			{ "Hold ATTACK for a heavy blow: it breaks guards", "K (right mouse) is a heavy blow: it breaks guards", 1 },
			{ "Hold DODGE to block. Block just as a blow lands to parry", "Hold Q to block. Block just as a blow lands to parry", 1 },
			{ "Red blows can't be blocked: tap DODGE to roll", "Red blows can't be blocked: Shift rolls you clear", 1 },
			{ "Tap JUMP to jump, any time. Hold it in the air to glide", "Space jumps. Hold it in the air to glide", 1 },
			{ "Tap an enemy to pick him. Tap him again to let go", "Tab locks on to the nearest foe", 1 },
			{ "Burned stones buy upgrades with frost-sap", "Burned stones buy upgrades with frost-sap", 1 },
			{ "Every move is in Pause > Move List", "Every move is in Pause > Move List", 1 },
			{ "Tap FIRE to burn thorn seals and crowds", "F burns thorn seals and crowds", 2 },
			{ "Hold FIRE to spin a ring of embers", "Hold Q and press J: a ring of embers", 2 },
			{ "Block, then rest your thumb on FIRE: Pyreshard", "Hold Q and press F: Pyreshard", 2 },
			{ "When FURY shows, tap it: Arin can't be stopped for a while", "When the Fury bar is full, press R", 2 },
			{ "PULL drags heavy shields away once Undertow wakes", "E drags heavy shields away once Undertow wakes", 3 },
			{ "Hearthbrand marks burst when you tap FIRE", "Hearthbrand marks burst when you press F", 4 },
		};
		const Tip Death[][3] = {
			// Unknown
			{ { "Checkpoints save often: you start close by", "Checkpoints save often: you start close by", 0 },
			  { "Burned stones buy more health with frost-sap", "Burned stones buy more health with frost-sap", 0 },
			  { "Every move is in Pause > Move List", "Every move is in Pause > Move List", 0 } },
			// Blockable
			{ { "Next time, hold DODGE to block that blow", "Next time, hold Q to block that blow", 0 },
			  { "Block just as the blow lands: a parry opens him up", "Block just as the blow lands: a parry opens him up", 0 },
			  { "Watch for the wind-up, then roll behind him", "Watch for the wind-up, then roll behind him", 0 } },
			// Unblockable
			{ { "Red blows break any block: tap DODGE to roll", "Red blows break any block: Shift to roll", 0 },
			  { "Roll toward the foe, not away, to land behind him", "Roll toward the foe, not away, to land behind him", 0 },
			  { "A roll at the last moment slows time", "A roll at the last moment slows time", 0 } },
			// Fall
			{ { "Tap JUMP. Hold it in the air to glide over gaps", "Space to jump. Hold it to glide over gaps", 0 },
			  { "PULL on a ring post swings you across", "E on a ring post swings you across", 0 },
			  { "Take gaps slowly: push the stick only part way to walk", "Take gaps slowly: hold the walk key", 0 } },
			// Boss
			{ { "Bosses glow before their big blows: roll then", "Bosses glow before their big blows: roll then", 0 },
			  { "When a boss shows a weak point, PULL it", "When a boss shows a weak point, press E", 0 },
			  { "Save FURY for a boss's open moment", "Save Fury for a boss's open moment", 0 } },
			// Crowd
			{ { "Keep moving: don't let them surround you", "Keep moving: don't let them surround you", 0 },
			  { "Tap FIRE to burn the whole crowd", "F burns the whole crowd", 0 },
			  { "PULL a near foe out of the pack", "E pulls a near foe out of the pack", 0 } },
		};
		std::string Pick(const Tip& T, bool bTouch) { return bTouch ? T.Touch : T.Keys; }
	}

	std::string LoadingTip(int Part, int Seed, bool bTouch)
	{
		std::vector<const Tip*> Ok;
		for (const Tip& T : Loading) if (Part >= T.FromPart) Ok.push_back(&T);
		if (Ok.empty()) Ok.push_back(&Loading[0]);
		const int N = static_cast<int>(Ok.size());
		const int I = ((Seed % N) + N) % N;
		return Pick(*Ok[I], bTouch);
	}

	std::string DeathTip(EDeath Cause, int Seed, bool bTouch, unsigned LearnedMask)
	{
		const int C = static_cast<int>(Cause);
		// a move the player has never used, and the death is about it: that tip first
		if (Cause == EDeath::Blockable && !Learned(LearnedMask, EMove::Block)) return Pick(Death[C][0], bTouch);
		if (Cause == EDeath::Unblockable && !Learned(LearnedMask, EMove::Dodge)) return Pick(Death[C][0], bTouch);
		if (Cause == EDeath::Fall && !Learned(LearnedMask, EMove::Jump)) return Pick(Death[C][0], bTouch);
		const int I = ((Seed % 3) + 3) % 3;
		return Pick(Death[C][I], bTouch);
	}

	std::vector<std::string> AllTips(bool bTouch)
	{
		std::vector<std::string> Out;
		for (const Tip& T : Loading) Out.push_back(Pick(T, bTouch));
		for (const auto& Row : Death) for (const Tip& T : Row) Out.push_back(Pick(T, bTouch));
		for (int H = 0; H < static_cast<int>(EHint::None); ++H)
		{
			Out.push_back(HintLine(static_cast<EHint>(H), bTouch, false));
			if (bTouch) Out.push_back(HintLine(static_cast<EHint>(H), true, true));
		}
		return Out;
	}

	bool IsButtonWord(const std::string& W)
	{
		static const char* Buttons[] = { "ATTACK", "DODGE", "FIRE", "PULL", "USE", "JUMP", "FURY", "LIGHT", "HEAVY", "GUARD", "L", "H", "E", "Q", "F", "R" };
		for (const char* B : Buttons) if (W == B) return true;
		return false;
	}

	const char* MarkWord(EMark M)
	{
		switch (M)
		{
		case EMark::Hold: return "hold";
		case EMark::HoldLong: return "hold long";
		case EMark::Rest: return "rest on";
		case EMark::RestLong: return "rest on long";
		default: return "tap";
		}
	}

	Diagram MoveDiagram(const std::string& Words)
	{
		Diagram D;
		std::vector<std::string> Tok;
		{
			std::istringstream In(Words);
			for (std::string W; In >> W;) Tok.push_back(W);
		}
		EMark Pending = EMark::Tap;
		for (size_t I = 0; I < Tok.size(); ++I)
		{
			std::string W = Tok[I];
			if (!W.empty() && W.back() == ',') W.pop_back();
			if (W == "air") D.Steps.push_back({ EGlyph::Air, "in the air", EMark::Tap });
			else if (W == "then") D.Steps.push_back({ EGlyph::Then, "then", EMark::Tap });
			else if (W == "+") D.Steps.push_back({ EGlyph::Plus, "+", EMark::Tap });
			else if (W == "hold") Pending = EMark::Hold;
			else if (W == "rest" && I + 1 < Tok.size() && Tok[I + 1] == "on")
			{
				// "hold DODGE, rest on FIRE": the two are pressed together
				if (!D.Steps.empty() && D.Steps.back().Kind == EGlyph::Button) D.Steps.push_back({ EGlyph::Plus, "+", EMark::Tap });
				Pending = EMark::Rest;
				++I;
			}
			else if (IsButtonWord(W))
			{
				Glyph G{ EGlyph::Button, W, Pending };
				if ((Pending == EMark::Hold || Pending == EMark::Rest) && I + 1 < Tok.size() && Tok[I + 1] == "long") { G.Mark = Pending == EMark::Hold ? EMark::HoldLong : EMark::RestLong; ++I; }
				// (a keyboard "hold Q + F": the button after the "+" is pressed while the first is held)
				if (Pending == EMark::Tap && !D.Steps.empty() && D.Steps.back().Kind == EGlyph::Plus) G.Mark = EMark::Rest;
				D.Steps.push_back(G);
				Pending = EMark::Tap;
			}
			else
			{
				// the rest is the note: "on an open foe (near)", "(Undertow woken)"
				for (size_t K = I; K < Tok.size(); ++K) D.Note += (K > I ? " " : "") + Tok[K];
				break;
			}
		}
		return D;
	}

	std::string MoveLineWords(const std::string& Line)
	{
		static const std::pair<const char*, const char*> Swaps[] = {
			{ "keep H held to leap after it", "keep the button held to leap after it" },
			{ "keep pressing L or H to carry the string on landing", "keep striking to carry the string on landing" },
			{ "H while lifting: Cinder Hurl", "A heavy blow while lifting: Cinder Hurl" },
		};
		std::string Out = Line;
		for (const auto& S : Swaps)
			for (std::size_t At = Out.find(S.first); At != std::string::npos; At = Out.find(S.first, At + std::strlen(S.second)))
				Out.replace(At, std::strlen(S.first), S.second);
		return Out;
	}

	int MovePages(int Moves) { return Moves <= 0 ? 1 : (Moves + MovesPerPage - 1) / MovesPerPage; }

	void MovePageRange(int Moves, int Page, int& First, int& End)
	{
		const int N = MovePages(Moves);
		Page = ((Page % N) + N) % N;
		First = Page * MovesPerPage;
		End = First + MovesPerPage < Moves ? First + MovesPerPage : (Moves > 0 ? Moves : 0);
		if (First > End) First = End;
	}

	std::string SimpleInput(const std::string& Input)
	{
		// the whole-input specials first (FIRE held is Ember Cyclone on the phone; the ember powers rest on a button)
		if (Input == "hold L") return "hold FIRE";
		if (Input == "hold H") return "hold ATTACK long";
		if (Input == "hold Q + L") return "hold DODGE, rest on ATTACK";
		if (Input == "hold Q + H") return "hold DODGE, rest on ATTACK long";
		if (Input == "hold Q + F") return "hold DODGE, rest on FIRE";
		std::istringstream In(Input);
		std::string Word, Out;
		while (In >> Word)
		{
			if (Word == "L") Word = "ATTACK";
			else if (Word == "H") Word = "hold ATTACK";
			else if (Word == "E") Word = "PULL";
			else if (Word == "Q") Word = "hold DODGE";
			else if (Word == "F") Word = "FIRE";
			else if (Word == "jump") Word = "JUMP";
			if (!Out.empty()) Out += ' ';
			Out += Word;
		}
		return Out;
	}

	std::string PadGlyph(const std::string& T)
	{
		if (T == "L") return "X";
		if (T == "H") return "Y";
		if (T == "E") return "RT";
		if (T == "Q") return "LT";
		if (T == "F") return "RB";
		if (T == "R") return "D-pad up";
		if (T == "jump") return "A";
		return std::string();
	}

	Diagram HowDiagram(const std::string& KeyInput, EScheme Scheme, bool bSimple)
	{
		Diagram D;
		if (Scheme == EScheme::Touch)
		{
			const Diagram Raw = MoveDiagram(LayoutInput(KeyInput, bSimple));
			D.Note = Raw.Note;
			for (const Glyph& G : Raw.Steps)
			{
				// "ATTACK ATTACK" -> one "ATTACK x2"; only identical taps in a row fold
				if (G.Kind == EGlyph::Button && G.Mark == EMark::Tap && !D.Steps.empty() && D.Steps.back().Kind == EGlyph::Button && D.Steps.back().Mark == EMark::Tap)
				{
					std::string& L = D.Steps.back().Label;
					const size_t X = L.find(" \xC3\x97");
					const std::string Base = X == std::string::npos ? L : L.substr(0, X);
					if (Base == G.Label)
					{
						const int N = X == std::string::npos ? 2 : std::atoi(L.c_str() + X + 3) + 1;
						L = Base + " \xC3\x97" + std::to_string(N);
						continue;
					}
				}
				D.Steps.push_back(G);
			}
			return D;
		}
		// the pad: each keyboard token in its glyph, the marks as they were
		std::istringstream In(KeyInput);
		EMark Pending = EMark::Tap;
		std::vector<std::string> Tok;
		for (std::string W; In >> W;) Tok.push_back(W);
		for (size_t I = 0; I < Tok.size(); ++I)
		{
			std::string W = Tok[I];
			if (W == "air") D.Steps.push_back({ EGlyph::Air, "in the air", EMark::Tap });
			else if (W == "then") D.Steps.push_back({ EGlyph::Then, "then", EMark::Tap });
			else if (W == "+") D.Steps.push_back({ EGlyph::Plus, "+", EMark::Tap });
			else if (W == "hold") Pending = EMark::Hold;
			else if (!PadGlyph(W).empty())
			{
				D.Steps.push_back({ EGlyph::Button, PadGlyph(W), Pending });
				Pending = EMark::Tap;
			}
			else { for (size_t K = I; K < Tok.size(); ++K) D.Note += (K > I ? " " : "") + Tok[K]; break; }
		}
		return D;
	}

	std::string HowSentence(const std::string& KeyInput, EScheme Scheme, bool bSimple)
	{
		if (Scheme == EScheme::Keys) return KeyInput;
		const Diagram D = HowDiagram(KeyInput, Scheme, bSimple);
		std::string Out;
		bool bAir = false, bJoined = false;
		for (size_t I = 0; I < D.Steps.size(); ++I)
		{
			const Glyph& G = D.Steps[I];
			if (G.Kind == EGlyph::Air) { bAir = true; continue; }
			if (G.Kind == EGlyph::Then) { Out += ", then "; bJoined = true; continue; }
			if (G.Kind == EGlyph::Plus) { Out += Scheme == EScheme::Touch ? " and " : " + "; bJoined = true; continue; }
			if (Scheme == EScheme::Gamepad)
			{
				Out += (G.Mark == EMark::Hold ? "hold " : "") + G.Label;
				if (I + 1 < D.Steps.size() && D.Steps[I + 1].Kind == EGlyph::Button) Out += " ";
				continue;
			}
			// touch: the verb leads each part, a button after a button is "then", "ATTACK x2" is tapped twice
			const bool bAfterJoin = bJoined;
			if (!Out.empty() && !bAfterJoin) Out += ", then ";
			bJoined = false;
			std::string Base = G.Label, Times;
			if (const size_t X = Base.find(" \xC3\x97"); X != std::string::npos) { Times = Base.substr(X); Base = Base.substr(0, X); }
			switch (G.Mark)
			{
			case EMark::Tap: Out += "tap " + Base + Times; break;
			case EMark::Hold: Out += "hold " + Base + Times; break;
			case EMark::HoldLong: Out += "hold " + Base + " until the ring turns gold"; break;
			case EMark::Rest: Out += "rest your thumb on " + Base; break;
			default: Out += "rest your thumb on " + Base + " a little longer"; break;
			}
		}
		if (Out.empty()) return KeyInput;
		if (bAir) Out = "in the air: " + Out;
		if (!D.Note.empty()) Out += " " + D.Note;
		Out[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(Out[0])));
		return Out;
	}
}
}
