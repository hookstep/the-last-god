// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Five foes stand round one hero, and the program prints who does what. No engine and no picture, only the game's own rule
// for whose turn it is (LGCore/LGFoeBrain.h, StrikeBook).
//
//   python3 try.py fight              on Warrior, the difficulty the game recommends
//   python3 try.py fight godslayer    or story
//
// The rule in short: nobody strikes when he likes. Before a foe lifts his weapon he books the moment his blow will LAND.
// A moment too close to another blow is not free, so he waits. That is why five foes feel fair.
//
// Change a number, run it again and look at what the foes do now. Three to begin with, all in Private/LGCore/LGFoeBrain.cpp:
//   ClearGap     the pause between two groups of blows (story 1.25 s, warrior 1.05 s, godslayer 0.90 s)
//   GroupCap     how many blows may land in one group
//   TellFloor    how long a foe shows that he is about to strike
#include "LGCore/LGFoeBrain.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

using namespace LGCore::FoeBrain;

namespace
{
	constexpr int Foes = 5, Chapter = 4;
	constexpr float Seconds = 12.f, FrameS = 1.f / 60.f, CharacterS = 0.2f;
	constexpr float RollS = 0.8f;   // the hero's roll
	constexpr float ReachM = 2.f, WalkMps = 3.f;

	enum class EDoes { Walks, Waits, Lifts, Rests };
	struct FFoe
	{
		EDoes Does = EDoes::Walks;
		float DistanceM = 0.f, YawDeg = 0.f;
		float AskedAt = 0.f;   // since when he waits for his turn
		float Until = 0.f;     // when what he does now ends
		std::string Row;       // what we print
	};
}

int main(int Argc, char** Argv)
{
	const EMode Mode = Argc > 1 && !std::strcmp(Argv[1], "godslayer") ? EMode::Godslayer : Argc > 1 && !std::strcmp(Argv[1], "story") ? EMode::Story : EMode::Warrior;
	// the same fight every time and on every computer, so that you see only what you changed
	std::mt19937 Dice(5);
	const auto Roll = [&Dice] { return static_cast<float>(Dice() / 4294967296.0); };

	std::vector<FFoe> All(Foes);
	for (int I = 0; I < Foes; ++I)
	{
		All[I].DistanceM = 4.f + 1.5f * I;
		All[I].YawDeg = I * 360.f / Foes;
	}

	StrikeBook Book;
	std::vector<float> Landed;
	const float Clear = ClearGap(Mode, Foes);
	const int Cap = GroupCap(Mode, Chapter, 0, Foes);
	const int Frames = static_cast<int>(Seconds / FrameS), Every = static_cast<int>(CharacterS / FrameS + 0.5f);

	for (int Frame = 0; Frame < Frames; ++Frame)
	{
		const float Now = Frame * FrameS;
		bool bLands[Foes] = {};
		Book.Prune(Now);
		for (int I = 0; I < Foes; ++I)
		{
			FFoe& Me = All[I];
			switch (Me.Does)
			{
			case EDoes::Walks:
				Me.DistanceM -= WalkMps * FrameS;
				if (Me.DistanceM > ReachM) break;
				Me.Does = EDoes::Waits;
				Me.AskedAt = Now;
				break;
			case EDoes::Waits:
			{
				// from lifting the weapon to the blow: the tell, then a moment until it touches
				const float Lead = TellFloor(Mode, ETell::First) + ContactAfter(EBlow::Strike, ReachM);
				StrikeBook::Entry Mine;
				Mine.Foe = I + 1;
				Mine.YawDeg = Me.YawDeg;
				Mine.Asked = Me.AskedAt;
				float StillToWait = 0.f;
				// the rule: may I begin now?
				if (!Book.Ask(Mine, Now, Lead, Clear, Cap, StillToWait)) break;
				Me.Does = EDoes::Lifts;
				Me.Until = Now + Lead;
				break;
			}
			case EDoes::Lifts:
				if (Now < Me.Until) break;
				bLands[I] = true;
				Landed.push_back(Now);
				Me.Does = EDoes::Rests;
				Me.Until = Now + RestFloor(Mode, EFoe::Raider, EBlow::Strike, false, false) + Roll();
				break;
			case EDoes::Rests:
				if (Now < Me.Until) break;
				Me.Does = EDoes::Walks;
				Me.DistanceM = ReachM + 1.f; // (the hero has moved on)
				break;
			}
			if (Frame % Every == 0) Me.Row += Me.Does == EDoes::Walks ? '>' : Me.Does == EDoes::Waits ? '.' : Me.Does == EDoes::Lifts ? 'w' : '-';
			if (bLands[I]) Me.Row.back() = 'X';
		}
	}

	float Shortest = Seconds;
	int Together = 0;
	for (size_t I = 1; I < Landed.size(); ++I)
	{
		const float Gap = Landed[I] - Landed[I - 1];
		if (Gap <= StrikeBook::Pair + FrameS) ++Together; else Shortest = std::min(Shortest, Gap);
	}
	std::printf("Five foes round one hero, %.0f seconds. One character is a fifth of a second.\n\n", static_cast<double>(Seconds));
	for (int I = 0; I < Foes; ++I) std::printf("  foe %d  %s\n", I + 1, All[I].Row.c_str());
	std::printf("\n  >  walks up to the hero     .  waits for his turn\n");
	std::printf("  w  lifts his weapon         X  strikes             -  stands open: hit him now\n\n");
	std::printf("%d blows, %d of them together with another one, so that one roll avoids both.\n", static_cast<int>(Landed.size()), Together);
	std::printf("The shortest pause: %.2f s. The hero's roll takes %.2f s%s\n", static_cast<double>(Shortest), static_cast<double>(RollS),
		Shortest >= RollS ? ", so he can always get away." : ": he CANNOT get away from every blow.");
	return 0;
}
