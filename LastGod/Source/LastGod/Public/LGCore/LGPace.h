// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The pace of a phone that may run over 30 fps: it holds its rate, or it holds a steady 30; it never wobbles between
// the two. Engine-free (Tests/LGPaceTests.cpp). ULGPerfSubsystem feeds it a window a second and does what it says; at 30 the
// older ladder (LGRules.h, GovernorStepGuarded) goes on as before.
//
// What counts is how many frames came late, past their refresh, and not how long the phone worked on them: it slows its
// clock to fill the time a frame has.
#pragma once

#include <algorithm>
#include <vector>

namespace LGCore
{
	namespace Pace
	{
		constexpr int SteadyRate = 30;

		// The sizes over 30 fps (per cent of the full size): the one the device starts from (lg.PaceSize, set per
		// device profile), then equal steps down to the smallest; and the levels each takes off shadows, effects,
		// post-processing and view distance. The first is set with the rate itself, so the size counted from is the
		// size drawn, and every step down draws fewer pixels than the one before. Pixels first: over 30 fps the phone
		// waits for its GPU, not for draw calls, and another level of shadows or post-processing can stop a frame for
		// the pipelines it compiles, so the levels go only with the last size
		struct FCut { int ScreenPercent; int Shadows; int Effects; int Post; int View; };
		constexpr int SmallestSize = 2, SmallestPercent = 70, SmallestStep = 8;
		// the start where no profile sets one (87, 78, 70), and the range a profile may set (100: 100, 85, 70)
		constexpr int StartSize = 87, StartLeast = 86, StartMost = 100;
		inline FCut CutAt(int Size, int Start = StartSize)
		{
			const int I = std::max(0, std::min(SmallestSize, Size)), From = std::max(StartLeast, std::min(StartMost, Start));
			const int Levels = I == SmallestSize ? 1 : 0;
			return { From - ((From - SmallestPercent) * I + SmallestSize - 1) / SmallestSize, Levels, Levels, Levels, Levels };
		}

		// more than one frame in twenty late over this long: a size down, and at the smallest size the rate goes to 30
		constexpr double LateShare = 0.05, LateSeconds = 3.0;
		// a frame is late when it came this much after the one before it, in frames of the rate it runs at
		constexpr double LateFrames = 1.25;
		inline double LateAfter(int Rate) { return LateFrames / std::max(1, Rate); }
		// no late frames for this long: a size up; doubled after each size that did not hold
		constexpr double GrowSeconds = 30.0;
		// at 30, this long with room (not warm, no late frames) before the rate rises again; doubled after each rise that failed
		constexpr double RoomSeconds = 60.0, RoomSecondsMost = 480.0;
		// the player's rate held this long clears its failures; the full size held this long clears the sizes'
		constexpr double HeldSeconds = 180.0;
		// the thermal state that takes the rate down at once (iOS "serious", Android "moderate"), and the warmest that is room
		constexpr int ThermalSerious = 2, ThermalRoom = 1;
		// the 30 ladder's step after a drop for heat: 85 % and one level off everything. 30 fps at the full size draws as many
		// pixels a second as 60 at the smallest, and would not cool it
		constexpr int StepAfterHeat = 2;

		struct FWindow
		{
			double Seconds = 1.0;
			int Frames = 0, Late = 0;
			int Thermal = 0;     // 0 none ..; -1 unknown (reads as none)
			bool bHelped = false; // at 30: held there by the 30 ladder's cuts (what heat left on does not count): no room
		};

		struct FState
		{
			int Ceiling = SteadyRate; // the player's pick, or the device's default: never paced over it
			int Rate = SteadyRate;    // what the phone is paced at
			int Size = 0;             // 0 the start, SmallestSize the smallest; over 30
			int Falls = 0;            // drops to a lower rate since the last one that was held
			int Shrinks = 0;          // sizes left at this rate since the last one that was held
			double Seconds = 0.0;     // the late frames counted over this long
			int Frames = 0, Late = 0;
			double Clean = 0.0;       // seconds with no late share, since the last change
			double Held = 0.0;        // seconds at this rate
			double Still = 0.0;       // seconds at this size
			bool bHeat = false;       // the last drop was for heat
		};

		inline double Doubled(double Seconds, int Times)
		{
			for (int I = 1; I < Times && Seconds < RoomSecondsMost; ++I) Seconds *= 2.0;
			return std::min(Seconds, RoomSecondsMost);
		}
		inline double RoomNeeded(int Falls) { return Doubled(RoomSeconds, Falls); }
		inline double GrowNeeded(int Shrinks) { return Doubled(GrowSeconds, Shrinks); }
		inline int RateBelow(int Rate) { return Rate > 60 ? 60 : SteadyRate; }
		inline int RateAbove(int Rate, int Ceiling) { return Rate < 60 ? std::min(60, Ceiling) : Ceiling; }

		inline void Recount(FState& S) { S.Seconds = S.Clean = 0.0; S.Frames = S.Late = 0; }
		inline void SetSize(FState& S, int Size) { S.Size = Size; S.Still = 0.0; Recount(S); }
		inline void SetRate(FState& S, int Rate, int Size) { S.Rate = Rate; S.Held = 0.0; S.Shrinks = 0; SetSize(S, Size); }

		// the player's rate (his pick, or the default): taken at once, whatever the governor had done; the same one again changes
		// nothing, so applying the settings does not undo a drop
		inline bool SetCeiling(FState& S, int Ceiling)
		{
			Ceiling = std::max(SteadyRate, Ceiling);
			if (Ceiling == S.Ceiling) return false;
			S = FState();
			S.Ceiling = S.Rate = Ceiling;
			return true;
		}

		// back to the player's rate at the first size (Adaptive quality turned off, the benchmark); true when that changed anything
		inline bool Release(FState& S)
		{
			const bool bMoved = S.Rate != S.Ceiling || S.Size != 0;
			const int Ceiling = S.Ceiling;
			S = FState();
			S.Ceiling = S.Rate = Ceiling;
			return bMoved;
		}

		// another map is another scene: the wait to rise is the first one again, the rate stays as it is
		inline void MapLoaded(FState& S) { S.Falls = std::min(S.Falls, 1); S.Shrinks = std::min(S.Shrinks, 1); Recount(S); }
		// (its first seconds are not judged: what it still loads and compiles says nothing about its frame rate)
		constexpr double SettleSeconds = 6.0;

		inline void Drop(FState& S, int Rate, bool bHeat)
		{
			SetRate(S, Rate, 0);
			S.bHeat = bHeat;
			++S.Falls;
		}

		// one window of play (a second); true when the rate or the size changed. A window that says nothing about the scene (a
		// loading screen, a film, the first seconds of a map) is not fed
		inline bool Feed(FState& S, const FWindow& W)
		{
			if (S.Ceiling <= SteadyRate || W.Seconds <= 0.0 || W.Frames <= 0) return false;
			S.Held += W.Seconds;
			S.Still += W.Seconds;
			const bool bOver = S.Rate > SteadyRate;
			if (bOver && W.Thermal >= ThermalSerious) { Drop(S, SteadyRate, true); return true; }
			const bool bLateNow = W.Late > W.Frames * LateShare;
			S.Clean = bLateNow || (!bOver && (W.Thermal > ThermalRoom || W.bHelped)) ? 0.0 : S.Clean + W.Seconds;
			if (!bOver)
			{
				if (S.Clean < RoomNeeded(S.Falls)) return false;
				// (up at the smallest size: a scene that still cannot hold it is left again after one count)
				SetRate(S, RateAbove(S.Rate, S.Ceiling), SmallestSize);
				return true;
			}
			if (S.Rate == S.Ceiling && S.Held >= HeldSeconds) S.Falls = 0;
			if (S.Size == 0 && S.Still >= HeldSeconds) S.Shrinks = 0;
			S.Seconds += W.Seconds;
			S.Frames += W.Frames;
			S.Late += W.Late;
			if (S.Seconds >= LateSeconds)
			{
				const bool bLate = S.Late > S.Frames * LateShare;
				S.Seconds = 0.0;
				S.Frames = S.Late = 0;
				if (bLate)
				{
					if (S.Size < SmallestSize) { ++S.Shrinks; SetSize(S, S.Size + 1); }
					else Drop(S, RateBelow(S.Rate), false);
					return true;
				}
			}
			if (S.Size > 0)
			{
				if (S.Clean < GrowNeeded(S.Shrinks)) return false;
				SetSize(S, S.Size - 1);
				return true;
			}
			// (from 60 toward a picked 90 or 120: the same wait as from 30)
			if (S.Rate >= S.Ceiling || S.Clean < RoomNeeded(S.Falls)) return false;
			SetRate(S, RateAbove(S.Rate, S.Ceiling), SmallestSize);
			return true;
		}

		// the title screen, the menus and the pause run at 30 whatever the player picked: nothing there needs more, and it
		// is where a phone cools down. Only over 30 is there anything to hold; the size, the levels and what the pace has learnt
		// stay as they are, so play goes on at its own rate from the next frame. Never while a scene plays (a pause in one
		// too), a film, the loading screen (it loads by the frame) or a measurement
		constexpr int MenuRate = 30;
		struct FMoment
		{
			bool bTitle = false, bMenu = false; // the title screen; a menu page or the pause menu over the game
			bool bScene = false, bFilm = false, bLoading = false, bMeasured = false;
		};
		inline int RateNow(const FMoment& M, int PlayRate)
		{
			const bool bRest = (M.bTitle || (M.bMenu && !M.bScene)) && !M.bFilm && !M.bLoading && !M.bMeasured;
			return bRest ? std::min(MenuRate, PlayRate) : PlayRate;
		}
		// the screen's own mode for a rate, as the engine's pacers choose it: the slowest that is a whole multiple of it; 0 none
		inline int ScreenModeFor(const std::vector<int>& Hz, int Rate)
		{
			int Best = 0;
			for (const int H : Hz)
				if (Rate > 0 && H > 0 && H % Rate == 0 && (Best == 0 || H < Best)) Best = H;
			return Best;
		}
		// the display is paced at the menu's rate too (every picture held as long as the next) only where the screen stays in the
		// mode it plays in: to change the mode can blank the picture for a moment. Elsewhere the game alone draws less often
		inline bool PaceScreen(const std::vector<int>& Hz, int PlayRate) { return ScreenModeFor(Hz, PlayRate) != 0 && ScreenModeFor(Hz, MenuRate) == ScreenModeFor(Hz, PlayRate); }
		// after the menu: the second it closes in is not judged
		constexpr double MenuSettleSeconds = 1.5;

		// Android: finished pictures held back by the display's pacer alone (Swappy, the engine's). It learns the
		// screen's refresh from its own threads' wake-ups Pictures in a row that each stood longer than asked while the
		// work left time over: its threads are made anew (LGPerf.cpp) and begin again with the screen's true refresh
		constexpr double HeldOver = 1.12;  // held: it stood this many times the interval asked for or longer ...
		constexpr double HeldBusy = 0.75;  // ... and the longest of game, render and GPU took less than this share of that, and less than the interval
		constexpr double HeldMost = 0.2;   // (a stop this long is a loading or a pause, not the pacer)
		constexpr int HeldInARow = 5;      // (one that came in time takes two back)
		// not again for this long, twice as long each time it was needed again within HeldCalm: then the pacer is not what holds them
		constexpr double AnewRest = 1.0, AnewRestMost = 32.0, HeldCalm = 6.0;
		struct FHeld { int Count = 0, Times = 0; double Rest = 0.0, Next = AnewRest, Since = 1.0e9; };
		inline bool FeedHeld(FHeld& H, double Dt, int Rate, double Busy)
		{
			H.Since += Dt;
			if ((H.Rest -= Dt) > 0.0) return false;
			H.Rest = 0.0;
			const double Asked = 1.0 / std::max(1, Rate);
			const bool bHeld = Dt >= Asked * HeldOver && Dt < HeldMost && Busy > 0.0 && Busy < Dt * HeldBusy && Busy < Asked;
			H.Count = bHeld ? H.Count + 1 : std::max(0, H.Count - 2);
			if (H.Count < HeldInARow) return false;
			H.Next = H.Since < H.Next + HeldCalm ? std::min(AnewRestMost, H.Next * 2.0) : AnewRest;
			H.Rest = H.Next;
			H.Since = 0.0;
			H.Count = 0;
			++H.Times;
			return true;
		}

		// QA (-devPaceCycle=<seconds>, never in a store build): every size and the way down to 30 and up again, one change after
		// the other, so a capture shows what each costs
		constexpr int CycleSteps = SmallestSize * 2 + 2;
		inline void Cycle(FState& S, int Step)
		{
			const int N = Step % CycleSteps;
			if (N < SmallestSize) SetSize(S, N + 1);
			else if (N == SmallestSize) SetRate(S, SteadyRate, 0);
			else if (N == SmallestSize + 1) SetRate(S, S.Ceiling, SmallestSize);
			else SetSize(S, CycleSteps - 1 - N);
		}
	}
}
