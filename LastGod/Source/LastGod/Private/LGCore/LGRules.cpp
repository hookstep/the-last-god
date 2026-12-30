// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGRules.h"
#include "LGCore/LGRuleWord.h"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace LGCore
{
	namespace
	{
		int ClampChapter(int Chapter) { return std::min(LastChapter, std::max(FirstChapter, Chapter)); }
		const char* NewGameText = "New Game";
	}

	int ReachedOnLoad(int Reached, int Chapter)
	{
		return ClampChapter(IsBookTwo(Chapter) ? Reached : std::max(Reached, Chapter));
	}

	int ReachedAfter(int Reached, int WasChapter, int NowChapter)
	{
		return ClampChapter(std::max(Reached, std::max(IsBookTwo(WasChapter) ? 0 : WasChapter, IsBookTwo(NowChapter) ? 0 : NowChapter)));
	}

	int BookTwoReachedAfter(int BookTwoReached, int Chapter, bool bFinished)
	{
		if (!IsBookTwo(Chapter)) return BookTwoReached;
		return std::max(BookTwoReached, bFinished && Chapter < BookTwoLastChapter ? Chapter + 1 : Chapter);
	}

	int BookTwoReachedOnLoad(int BookTwoReached, int Chapter, const std::string& Checkpoint, const std::vector<std::string>& CheckpointsSeen)
	{
		int Out = BookTwoReachedAfter(BookTwoReached, Chapter, Checkpoint == "complete");
		for (int C = BookTwoFirstChapter; C < BookTwoLastChapter; ++C)
			if (std::find(CheckpointsSeen.begin(), CheckpointsSeen.end(), std::to_string(C) + "|complete") != CheckpointsSeen.end()) Out = BookTwoReachedAfter(Out, C, true);
		return Out;
	}

	bool CarriesLockList(int LockedMoves, int UpgradesOwned, int Sap)
	{
		return LockedMoves > 0 || UpgradesOwned > 0 || Sap > 0;
	}

	float MaxHealthWith(int HeartwoodSegments)
	{
		return 100.f + 25.f * static_cast<float>(std::max(0, HeartwoodSegments));
	}

	bool IsPartComplete(int Chapter, const std::string& Checkpoint)
	{
		return Chapter == LastChapter && Checkpoint == "complete";
	}

	std::string ContinueRow(int Chapter, const std::string& Checkpoint)
	{
		if (IsPartComplete(Chapter, Checkpoint)) return "Continue  (Chapter " + std::to_string(Chapter) + " complete: replay it)";
		int To = Chapter;
		std::string Cp;
		ContinueTarget(Chapter, Checkpoint, To, Cp);
		return "Continue  (Chapter " + std::to_string(To) + ")";
	}

	void ContinueTarget(int Chapter, const std::string& Checkpoint, int& OutChapter, std::string& OutCheckpoint)
	{
		// an ending written by a build that stopped at that chapter leads on into the next one's first checkpoint
		static const char* const Firsts[] = { "arrival", "dawn", "snowline", "foot", "gate", "adit", "road", "rim", "descent", "summer" };
		if (Checkpoint == "complete" && Chapter >= Part1LastChapter && Chapter < LastChapter)
		{
			OutChapter = Chapter + 1;
			OutCheckpoint = Firsts[Chapter];
			return;
		}
		// a finished Book Two chapter leads on the same way (every save that finished part 11 before part 12 was there too, and
		// part 12 before part 13); the last one plays again from its start
		static const char* const BookTwoFirsts[] = { "roof", "last", "last" };
		static_assert(sizeof(BookTwoFirsts) / sizeof(BookTwoFirsts[0]) == BookTwoLastChapter - BookTwoFirstChapter + 1, "a first checkpoint for every Book Two chapter");
		if (IsBookTwo(Chapter) && Checkpoint == "complete")
		{
			const bool bNext = Chapter < BookTwoLastChapter;
			OutChapter = bNext ? Chapter + 1 : Chapter;
			OutCheckpoint = bNext ? BookTwoFirsts[Chapter + 1 - BookTwoFirstChapter] : "";
			return;
		}
		OutChapter = Chapter;
		OutCheckpoint = Checkpoint;
	}

	bool NewGameGate::Pick(bool bHasSave)
	{
		if (bHasSave && !bArmed)
		{
			bArmed = true;
			return false;
		}
		bArmed = false;
		return true;
	}

	std::string NewGameGate::Row() const
	{
		return bArmed ? std::string(NewGameText) + "  (erases your save: choose again)" : NewGameText;
	}

	bool NewGameGate::IsRow(const std::string& Row)
	{
		return Row.compare(0, std::char_traits<char>::length(NewGameText), NewGameText) == 0;
	}

	float PhoneFrameRate(int Asked)
	{
		return Asked >= 60 ? 60.f : PhoneFrameLimit;
	}

	int GovernorStep(int Step, double Fps, double Target, int Thermal, int& Bad, int& Good)
	{
		Step = std::max(0, std::min(GovernorMaxStep, Step));
		if (Thermal >= 3)
		{
			Bad = Good = 0;
			return std::min(GovernorMaxStep, Step + 1);
		}
		const bool bSag = Target > 0.0 && Fps < Target * 0.88;
		if (bSag || Thermal == 2)
		{
			Good = 0;
			if (++Bad >= 2) { Bad = 0; return std::min(GovernorMaxStep, Step + 1); }
			return Step;
		}
		Bad = 0;
		// (a phone that is warm (light) holds the step it is on: stepping back up while it heats undid the cut a
		// moment before the next sag, and the phone kept climbing toward moderate)
		if (Target > 0.0 && Fps >= Target * 0.96 && Thermal <= 0)
		{
			if (++Good >= 8) { Good = 0; return std::max(0, Step - 1); }
		}
		else Good = 0;
		return Step;
	}

	int GovernorStepGuarded(int Step, double Fps, double Target, int Thermal, int& Bad, int& Good, GovernorMemory& Mem)
	{
		// a sag step waiting to show what it bought
		if (Mem.FpsBefore > 0.0)
		{
			if (Fps >= Mem.FpsBefore * 1.05 || Fps >= Target * 0.96) Mem = GovernorMemory{ 0.0, 0, Mem.bNoGain };
			else if (++Mem.Waited >= 3)
			{
				// nothing gained: the step goes back and sags no longer step down
				Mem = GovernorMemory{ 0.0, 0, true };
				Bad = Good = 0;
				return std::max(0, Step - 1);
			}
		}
		const bool bHot = Thermal >= 2;
		// (while a step is still showing what it bought, a sag does not step again)
		if (Mem.FpsBefore > 0.0 && !bHot) { Bad = 0; Good = 0; return Step; }
		if (Mem.bNoGain && !bHot)
		{
			// sags are the CPU's: only the steady run back up counts
			Bad = 0;
			if (Target > 0.0 && Fps >= Target * 0.96 && Thermal <= 1) { if (++Good >= 8) { Good = 0; return std::max(0, Step - 1); } }
			else Good = 0;
			return Step;
		}
		const int Next = GovernorStep(Step, Fps, Target, Thermal, Bad, Good);
		if (Next > Step && !bHot && Mem.FpsBefore <= 0.0) Mem = GovernorMemory{ Fps, 0, Mem.bNoGain };
		return Next;
	}

	GovernorCut GovernorCutAt(int Step)
	{
		switch (std::max(0, std::min(GovernorMaxStep, Step)))
		{
		case 0: return { 100, 0, 0, 0, 0, false };
		case 1: return { 95, 1, 0, 0, 1, false };
		case 2: return { 85, 1, 1, 1, 1, false };
		case 3: return { 75, 2, 2, 1, 2, false };
		default: return { 65, 2, 2, 2, 2, true };
		}
	}

	float PhoneDrawDistance(float BoundsRadius, float Share, float ViewScale)
	{
		if (BoundsRadius <= 0.f || BoundsRadius >= AlwaysDrawnRadius || Share <= 0.f) return 0.f;
		const float HalfTall = std::tan(PlayLensTall * 0.5f * 3.14159265f / 180.f);
		return BoundsRadius / (Share * 0.01f * HalfTall * (ViewScale > 0.05f ? ViewScale : 0.05f));
	}

	float UsedDrawDistance(float BoundsRadius, float DrawDistance)
	{
		if (DrawDistance <= 0.f) return DrawDistance;
		const float Live = BoundsRadius < 100.f ? 3500.f : BoundsRadius < 300.f ? 7000.f : 14000.f;
		return DrawDistance > Live ? DrawDistance : Live;
	}

	bool PhoneMeasures(float BoundsRadius, bool bShownAtStart)
	{
		return BoundsRadius >= SmallPiece || (bShownAtStart && BoundsRadius >= NoSizeYet);
	}

	bool PhoneShadowless(float BoundsRadius, bool bStandsAlone)
	{
		return BoundsRadius > 0.f && BoundsRadius < (bStandsAlone ? 20.f : 60.f);
	}

	float ShadeSoftEnd(float Share, float EngineTimes)
	{
		return EngineTimes > 0.f ? std::min(1.f, Share / EngineTimes) : Share;
	}

	std::string PhoneInput(const std::string& Input)
	{
		std::istringstream In(Input);
		std::string Word, Out;
		while (In >> Word)
		{
			if (Word == "L") Word = "LIGHT";
			else if (Word == "H") Word = "HEAVY";
			else if (Word == "E") Word = "PULL";
			// the phone's guard is DODGE held
			else if (Word == "Q") Word = "DODGE";
			else if (Word == "F") Word = "FIRE";
			// (a button too: "jump then LIGHT" drew no strip at all on Classic's Moves page)
			else if (Word == "jump") Word = "JUMP";
			if (!Out.empty()) Out += ' ';
			Out += Word;
		}
		return Out;
	}

	std::vector<std::string> Pages(const std::string& Text, int MaxLines)
	{
		std::vector<std::string> Lines;
		{
			std::istringstream In(Text);
			std::string Line;
			while (std::getline(In, Line))
			{
				if (!Line.empty() && Line.back() == '\r') Line.pop_back();
				Lines.push_back(Line);
			}
		}
		std::vector<std::string> Out;
		const std::string Break = "\f";
		const int N = static_cast<int>(Lines.size()), Max = std::max(1, MaxLines);
		int At = 0;
		while (At < N)
		{
			while (At < N && Lines[At].empty()) ++At;
			if (At >= N) break;
			if (Lines[At] == Break) { ++At; continue; }
			int End = std::min(N, At + Max);
			bool bForced = false;
			for (int I = At; I < End && !bForced; ++I)
				if (Lines[I] == Break) { End = I; bForced = true; }
			if (!bForced && End < N && Lines[End] != Break)
				for (int I = End; I > At + Max / 2; --I)
					if (Lines[I].empty() || Lines[I - 1].empty()) { End = I; break; }
			int Last = End;
			while (Last > At && Lines[Last - 1].empty()) --Last;
			std::string Page;
			for (int I = At; I < Last; ++I) Page += Lines[I] + "\n";
			Out.push_back(Page);
			At = End;
		}
		return Out;
	}

	int ChapterOfMap(const std::string& MapName)
	{
		// (in any spelling: a map's name is the engine's, LGCore/LGRuleWord.h)
		const std::string Map = RuleWord(MapName);
		for (int C = LastChapter; C >= 2; --C)
			if (Map.find("chapter" + std::to_string(C) + "_") != std::string::npos) return C;
		return Map.find("chapter1_") != std::string::npos ? 1 : 0;
	}

	std::string PartOf(const std::string& MapName, int Chapter)
	{
		if (Chapter == 10) return "chapter10";
		if (IsBookTwo(Chapter)) return "chapter" + std::to_string(Chapter);
		const int OnMap = ChapterOfMap(MapName);
		if (OnMap >= 2) return "chapter" + std::to_string(OnMap);
		return Chapter == 1 ? "chapter1" : "chapter2_dawn";
	}

	bool IsBossLook(const std::string& Key)
	{
		for (const char* B : { "Veyr", "Mardun", "Thornwarden" })
			if (Key == B) return true;
		return false;
	}

	std::vector<std::string> FoeLooksOfPart(int Chapter, const std::string& PartJson, bool bBosses)
	{
		std::vector<std::string> Out;
		auto Add = [&Out, bBosses](const std::string& Key) { if (!bBosses && IsBossLook(Key)) return; for (const std::string& K : Out) if (K == Key) return; Out.push_back(Key); };
		auto AddKind = [&Add](const std::string& Kind)
		{
			if (Kind == "Raider") { Add("Raider0"); Add("Raider1"); Add("Raider2"); }
			else if (Kind == "Shield") Add("Shieldbearer");
			else if (!Kind.empty()) Add(Kind);
		};
		if (Chapter == 1) for (const char* K : { "Raider", "Hunter", "Veyr" }) AddKind(K);
		// (from part 12 on the level's own pieces have a "kind" too, in small letters: a strike mark's "solid" and "hollow" ice)
		const bool bThings = Chapter > BookTwoFirstChapter;
		const std::string Tag = "\"kind\"";
		for (size_t At = PartJson.find(Tag); At != std::string::npos; At = PartJson.find(Tag, At + Tag.size()))
		{
			size_t Q = PartJson.find('"', PartJson.find(':', At + Tag.size()));
			if (Q == std::string::npos) break;
			const size_t E = PartJson.find('"', Q + 1);
			if (E == std::string::npos) break;
			if (bThings && PartJson[Q + 1] >= 'a' && PartJson[Q + 1] <= 'z') continue;
			AddKind(PartJson.substr(Q + 1, E - Q - 1));
		}
		return Out;
	}

	VeyrTuning VeyrTuningFor(int Phase, bool bHard)
	{
		const bool P2 = Phase >= 2;
		if (!bHard) return { 1.f, P2 ? 28.f : 24.f, 28.f, P2 ? 0.76f : 1.f, P2 ? 1.f : 1.25f, 1.9f, false, false, 0.f, 0.f };
		// (tried and too hard for a first boss: 30/35 damage, 2.8/3.4 s poise, a lunge after 1.2 s: the casual bot died
		// three times; 27/31 damage, 2.4/2.8 s poise, a lunge after 2 s: the rolling bot died three times. The blows
		// keep 1.0.26's damage: the fight is harder because he can no longer be stun-locked and fights back)
		return { 1.25f, P2 ? 28.f : 24.f, 28.f, P2 ? 0.72f : 0.94f, P2 ? 0.95f : 1.15f, P2 ? 2.6f : 2.2f, P2, true, 0.f, 0.f };
	}
}
