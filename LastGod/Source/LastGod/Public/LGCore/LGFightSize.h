// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The governor's steps round a fight (Android at 30 fps). Engine-free (Tests/LGPaceTests.cpp); ULGPerfSubsystem feeds it.
//
// The ladder of LGRules.h (GovernorStepGuarded) wants to see a gain soon after each small step, or it takes the step back. A fight is too
// uneven to show that. Here, while the picture waits for the graphics chip (the game's and the render thread have time left):
//   - steps are taken until it holds, two at once far under the target, and none is taken back as "nothing gained";
//   - none is given back while a fight lasts, so the size never goes back and forth within one;
//   - what a fight needed is kept, on the phone too: the next fight begins there, in its first frame.
// Where a thread fills the frame, and for heat, the old ladder goes on. The iPhone keeps that ladder and its own pace (LGPace.h).
#pragma once

#include "LGCore/LGRules.h"

#include <algorithm>
#include <cstdlib>
#include <string>

namespace LGCore
{
	namespace FightSize
	{
		// the game's or the render thread over this share of the frame: they are waited for, not the chip; unless the chip itself was at work for
		// nearly all of it (a render thread's time may hold a wait for the chip)
		constexpr double ThreadShare = 0.7, ChipShare = 0.95;
		// under this share of the target a step at every window (4 s), under the second two at once
		constexpr double FarUnder = 0.6, VeryFar = 0.4;
		constexpr double Sag = 0.88; // (GovernorStep's)
		// a fight is over when no foe has stood near for this long (a raid comes in waves)
		constexpr double GoneSeconds = 12.0, NearCm = 2500.0;
		// after it, good windows for a step back up to what the walk is known to hold; past that GovernorStep's eight, and twice as many after
		// each one that did not hold a minute
		constexpr int BackGood = 2, HeldWindows = 15;
		// fights without one slow window before the next begins a step higher; twice as many after each time that was too much
		constexpr int EasyFights = 2, EasyWindows = 3;
		// never fewer lines than this, unless the player's own choice draws fewer: a face, a blade and a ring can still be told apart
		constexpr int LeastLines = 300;

		struct FWindow
		{
			double Fps = 0.0, Target = 30.0;
			int Thermal = 0;                                // 0 none ..; -1 unknown
			double GameMs = 0.0, RenderMs = 0.0, FrameMs = 0.0; // the two threads' work and the time, over the same frames
			double ChipMs = 0.0;                                // the chip's, where the phone tells it
		};
		inline bool WaitsForChip(const FWindow& W) { return std::max(W.GameMs, W.RenderMs) < W.FrameMs * ThreadShare || (W.ChipMs > 0.0 && W.ChipMs >= W.FrameMs * ChipShare); }

		struct FState
		{
			int Walk = 0, Fight = 0;          // the steps found, kept from one start to the next
			bool bIn = false;                 // a fight is on
			int Windows = 0, Slow = 0;        // this fight's
			int Easy = 0, TooMuch = 0;        // easy fights in a row; times a higher size did not do
			bool bTried = false;
			int SinceUp = 1000, Failed = 0, Rounds = 0; // the walk's
		};

		inline int Twice(int Times) { return 1 << std::max(0, std::min(4, Times)); }

		// nothing was found on this phone yet: its class's own first step (lg.StartStep, a device profile's; 0 the full size), for the walk
		// and for the first fight. Where the picture holds there, both go back up as any found step does
		inline int Starts(FState& S, int Step)
		{
			S.Walk = S.Fight = std::max(0, std::min(GovernorMaxStep, Step));
			return S.Walk;
		}

		// a fight begins: at the step the last ones needed
		inline int Begins(FState& S, int Step)
		{
			S.bIn = true;
			S.Windows = S.Slow = 0;
			return std::max(0, std::min(GovernorMaxStep, std::max(Step, S.Fight)));
		}

		inline void Ends(FState& S)
		{
			S.bIn = false;
			if (S.Slow > 0) { S.Easy = 0; return; }
			if (S.Fight <= 0 || S.Windows < EasyWindows) return;
			if (++S.Easy < EasyFights * Twice(S.TooMuch)) return;
			S.Easy = 0;
			S.bTried = true;
			--S.Fight;
		}

		// one window of play; the step from now on
		inline int Feed(FState& S, int Step, const FWindow& W, int& Bad, int& Good, GovernorMemory& Mem)
		{
			const bool bHot = W.Thermal >= 2;
			const int WasGood = Good;
			int Next = Step;
			if (bHot || !WaitsForChip(W)) Next = GovernorStepGuarded(Step, W.Fps, W.Target, W.Thermal, Bad, Good, Mem);
			else
			{
				Mem = GovernorMemory{};
				if (W.Target > 0.0 && W.Fps < W.Target * FarUnder)
				{
					Bad = Good = 0;
					Next = std::min(GovernorMaxStep, Step + (W.Fps < W.Target * VeryFar ? 2 : 1));
				}
				else Next = GovernorStep(Step, W.Fps, W.Target, W.Thermal, Bad, Good);
			}
			if (S.bIn)
			{
				++S.Windows;
				if (W.Fps < W.Target * Sag) ++S.Slow;
				Good = 0;
				Next = std::max(Step, Next); // never up within a fight
				if (Next > S.Fight && Next > Step && !bHot)
				{
					S.Fight = Next;
					S.Easy = 0;
					if (S.bTried) { S.bTried = false; ++S.TooMuch; }
				}
				return Next;
			}
			++S.SinceUp;
			if (Next == Step && Step > S.Walk && Good >= BackGood && !bHot) { Good = 0; return Step - 1; }
			if (Next < Step && WasGood >= 7) // (GovernorStep's eight good windows)
			{
				if (++S.Rounds < Twice(S.Failed)) return Step;
				S.Rounds = S.SinceUp = 0;
				S.Walk = std::min(S.Walk, Next);
			}
			else if (Next > Step && !bHot)
			{
				S.Rounds = 0;
				if (S.SinceUp <= HeldWindows) ++S.Failed;
				S.SinceUp = 1000;
				S.Walk = Next;
			}
			return Next;
		}

		// the screen percentage a step may use: never under LeastLines of a view this tall, unless the size without any step (Full) is already
		inline float Percent(float Full, float Cut, int ViewLines)
		{
			const float Least = ViewLines > 0 ? 100.f * static_cast<float>(LeastLines) / static_cast<float>(ViewLines) : 0.f;
			return std::min(Full, std::max(Cut, Least));
		}

		// Saved/GovernorSteps.txt, outside the saves (no backup takes it to another phone); For: the phone and the graphics choice it was found with
		inline std::string Kept(const FState& S, const std::string& For)
		{
			return "walk " + std::to_string(S.Walk) + "\nfight " + std::to_string(S.Fight) + "\nfor " + For + "\n";
		}
		inline bool Read(FState& S, const std::string& Text, const std::string& For)
		{
			const auto Line = [&Text](const char* Name) -> std::string
			{
				const std::string Key(Name);
				size_t At = Text.compare(0, Key.size(), Key) == 0 ? 0 : Text.find("\n" + Key);
				if (At == std::string::npos) return std::string();
				At += Key.size() + (At ? 1 : 0);
				size_t End = Text.find('\n', At);
				if (End == std::string::npos) End = Text.size();
				while (End > At && Text[End - 1] == '\r') --End;
				return Text.substr(At, End - At);
			};
			const auto Step = [](const std::string& V) { return V.size() == 1 && V[0] >= '0' && V[0] <= '0' + GovernorMaxStep ? V[0] - '0' : 0; };
			S = FState();
			if (For.empty() || Line("for ") != For) return false;
			S.Walk = Step(Line("walk "));
			S.Fight = Step(Line("fight "));
			return true;
		}
	}
}
