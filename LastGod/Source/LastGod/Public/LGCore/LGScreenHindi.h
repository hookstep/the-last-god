// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// what stands on the screen in Hindi, when the subtitles are: goals, prompts, notices, cards. The spoken lines had their Hindi,
// the order what to do had none. The block "screen" of Content/Data/Subtitles_hi.json holds them, each by its English words, and a text
// that is not there stays in English. No engine here (Tests/LGScreenHindiTests.cpp); LGHUD.cpp draws them, in the captions' own face.
//   - the button a line names at its end or its beginning ("Swing across · E", "(F)", "E · Speak to Father") is no part of the words: it
//     is put behind the Hindi again as this player presses it, on a phone the button's name (as LGCore::PhoneWords says it in English),
//     with keys the key; a Hindi line that names the button itself is not told twice;
//   - a number may be another each second ("reach him · 34 s"): the file says {left}, and the number goes where the Hindi has it;
//   - HEAVY is held ATTACK in the Simple layout, as in LGCore::LayoutWords. In Hindi it always stands by itself, behind a dot or at the
//     sentence's end, so that both read well.
#pragma once

#include "LGCore/LGPhone.h"

#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

namespace LGCore
{
class FScreenHindi
{
public:
	// how he plays now. PullWord: the word on PULL when it is another ("HOOK", "LIFT")
	struct FHands { bool bPhone = true, bSimple = true; std::string PullWord; };

	void Add(const std::string& English, const std::string& Hindi)
	{
		FEntry E;
		E.Hindi = Hindi;
		FPress P;
		const std::string K = Key(English, E.Names, P);
		if (!K.empty() && !Hindi.empty()) Table[K] = E;
	}

	std::size_t Num() const { return Table.size(); }

	// the words for an English text as the game has it (before LGTouch::Words); false: it has none, and stays as it is
	bool Find(const std::string& English, const FHands& H, std::string& Out) const
	{
		if (One(English, H, Out)) return true;
		// (a lesson shown again: LGCore::Wire::PracticeLine)
		const std::string Again = "Like this: ";
		if (English.compare(0, Again.size(), Again) == 0 && One(English.substr(Again.size()), H, Out)) { Out = "\xE0\xA4\x90\xE0\xA4\xB8\xE0\xA5\x87: " + Out; return true; }
		// (a goal with its counter in the row under it, and a card's row made of parts, "The Rimegorge \xC2\xB7 done": each by itself, and only
		// when every one of them is there: never half a line in each language)
		return Parts(English, "\n", H, Out) || Parts(English, Dot, H, Out);
	}

private:
	struct FEntry { std::string Hindi; std::vector<std::string> Names; };
	struct FPress { char Key = 0; bool bHold = false, bFirst = false; };
	std::unordered_map<std::string, FEntry> Table;

	static constexpr const char* Dot = " \xC2\xB7 ";
	static constexpr const char* Held = " \xE0\xA4\xA6\xE0\xA4\xAC\xE0\xA4\xBE\xE0\xA4\x8F \xE0\xA4\xB0\xE0\xA4\x96\xE0\xA5\x8B"; // " दबाए रखो"

	static bool Ends(const std::string& S, const std::string& T) { return S.size() >= T.size() && S.compare(S.size() - T.size(), T.size(), T) == 0; }
	static void Swap(std::string& S, const std::string& From, const std::string& To)
	{
		for (std::size_t At = S.find(From); At != std::string::npos; At = S.find(From, At + To.size())) S.replace(At, From.size(), To);
	}

	bool Parts(const std::string& Line, const std::string& By, const FHands& H, std::string& Out) const
	{
		if (Line.find(By) == std::string::npos) return false;
		std::string All;
		for (std::size_t At = 0;;)
		{
			const std::size_t End = Line.find(By, At);
			const std::string Part = Line.substr(At, End == std::string::npos ? End : End - At);
			std::string Words;
			if (!One(Part, H, Words) && !(By != Dot && Parts(Part, Dot, H, Words))) return false;
			All += (At ? By : std::string()) + Words;
			if (End == std::string::npos) break;
			At = End + By.size();
		}
		Out = All;
		return true;
	}

	// a line without its button, every number and every {name} a '#': Fills holds them in their order
	static std::string Key(const std::string& Line, std::vector<std::string>& Fills, FPress& P)
	{
		std::string S = Line;
		for (const char K : { 'E', 'F' })
		{
			const std::string First = std::string(1, K) + Dot;
			if (!P.Key && S.compare(0, First.size(), First) == 0) { P.Key = K; P.bFirst = true; S = S.substr(First.size()); }
			const std::string Tails[] = { std::string(Dot) + "hold " + K, std::string(Dot) + K, std::string(" (") + K + ")" };
			for (int I = 0; I < 3 && !P.Key; ++I)
				if (Ends(S, Tails[I])) { P.Key = K; P.bHold = I == 0; S = S.substr(0, S.size() - Tails[I].size()); }
		}
		std::string Out;
		for (std::size_t I = 0; I < S.size();)
		{
			std::size_t J = I;
			while (J < S.size() && S[J] >= '0' && S[J] <= '9') ++J;
			if (J == I && S[I] == '{') if (const std::size_t C = S.find('}', I); C != std::string::npos) J = C + 1;
			if (J == I) { Out += S[I++]; continue; }
			Fills.push_back(S.substr(I, J - I));
			Out += '#';
			I = J;
		}
		return Out;
	}

	bool One(const std::string& English, const FHands& H, std::string& Out) const
	{
		std::vector<std::string> Now;
		FPress P;
		const auto It = Table.find(Key(English, Now, P));
		if (It == Table.end()) return false;
		const FEntry& E = It->second;
		std::string S = E.Hindi;
		for (std::size_t I = 0; I < E.Names.size() && I < Now.size(); ++I)
			if (E.Names[I][0] == '{') Swap(S, E.Names[I], Now[I]);
		if (H.bPhone)
		{
			std::string Lower = English;
			for (char& C : Lower) if (C >= 'A' && C <= 'Z') C = static_cast<char>(C - 'A' + 'a');
			std::string B = P.Key == 'F' ? "FIRE" : P.Key == 'E' ? PhoneButtonForE(Lower) : "";
			if (B == "PULL" && !H.PullWord.empty()) B = H.PullWord;
			// (a prompt that begins with its key has no button's name on a phone: the button lights)
			if (!B.empty() && !P.bFirst && S.find(B) == std::string::npos) S += Dot + B + (P.bHold ? Held : "");
			if (H.bSimple)
			{
				Swap(S, std::string("HEAVY") + Held, std::string("ATTACK") + Held);
				Swap(S, "HEAVY", std::string("ATTACK") + Held);
			}
		}
		else if (P.Key) S = P.bFirst ? std::string(1, P.Key) + Dot + S : S + Dot + P.Key + (P.bHold ? Held : "");
		Out = S;
		return true;
	}
};
}
