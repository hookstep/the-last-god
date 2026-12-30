// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// how a scene is skipped, engine-free so Tests/LGSkipHoldTests.cpp checks it. Now:
//   - a skip button (or a finger in the skip corner) is held HoldSeconds; a tap only lights the hint
//   - in a scene's first DeafSeconds no press counts, and one that was down before their end counts only once it was lifted (a
//     HEAVY or a guard begun as the fight ended is held by nature); the hint then says so: lift, then hold
//   - a pause, a call or the background lets go of every hold: nothing skips by itself afterwards
//   - a page that comes by itself over a fight takes no press in its first PageDeafSeconds, nor one that began before them
// The mandir's and the darshan's own holds (LGDarshan, LGMandir, LGShiva) do not use this.
// ALGCharacter feeds it (SetCinematic, OnAction, SkipFinger, Tick), ULGHudWidget draws it, ULGMenuWidget asks FPage.
#pragma once

#include "LGCore/LGDarshan.h"

namespace LGCore
{
	namespace SkipHold
	{
		constexpr float HoldSeconds = Darshan::HoldToSkip; // one hold for every scene of the game
		constexpr float DeafSeconds = 1.0f;                // a scene's first moment: the thumb is still in the fight
		constexpr float LightSeconds = 1.5f;               // how long a tap lights the hint
		constexpr float TapSeconds = 0.35f;                // a tap is over by then
		constexpr float LongestStep = 0.1f;                // a slow frame counts as this much
		constexpr float Interrupted = 1.0f;                // a frame this long was no frame: the app was away
		constexpr float PageDeafSeconds = 0.6f;            // a page that came by itself
		constexpr float QuietSeconds = 1.0f;               // a thumb that pressed nothing for this long is at rest
		static_assert(HoldSeconds > 0.5f && HoldSeconds < 1.5f, "longer than any tap, short enough to be found");

		struct FMachine
		{
			static constexpr int MostHeld = 12;
			struct FHeld { int Id = 0; float T = 0.f; bool bFresh = false, bEarly = false; };
			FHeld Held[MostHeld];
			int Num = 0;
			bool bScene = false;
			float Age = 0.f;
			float LightLeft = 0.f;

			// a scene begins (also right after another one, with no play between them): whatever is down is not for it
			void Begin() { bScene = true; Age = 0.f; Num = 0; LightLeft = 0.f; }
			void End() { bScene = false; Age = 0.f; Num = 0; LightLeft = 0.f; }
			bool Listens() const { return bScene && Age >= DeafSeconds; }
			// a skip button or a finger, each by its own id (in the first moment it is only noted, for the hint: it never skips)
			void Down(int Id)
			{
				Up(Id);
				if (!bScene) return;
				if (Listens()) LightLeft = LightSeconds;
				if (Num < MostHeld) { Held[Num].Id = Id; Held[Num].T = 0.f; Held[Num].bFresh = true; Held[Num].bEarly = !Listens(); ++Num; }
			}
			void Up(int Id)
			{
				for (int I = 0; I < Num; ++I)
					if (Held[I].Id == Id) { Held[I] = Held[--Num]; return; }
			}
			// a pause, a menu, a call: what is down now counts again only after it was lifted
			void LetGo() { Num = 0; }
			// one frame (real seconds); true once, on the frame a hold is complete
			bool Step(float Dt)
			{
				if (!bScene || !(Dt > 0.f)) return false;
				if (Dt >= Interrupted) LetGo();
				if (Dt > LongestStep) Dt = LongestStep;
				Age += Dt;
				LightLeft = LightLeft > Dt ? LightLeft - Dt : 0.f;
				bool bDone = false;
				for (int I = 0; I < Num; ++I)
				{
					// (the frame it came in on began before it)
					if (Held[I].bFresh) { Held[I].bFresh = false; continue; }
					Held[I].T += Dt;
					bDone = bDone || (!Held[I].bEarly && Held[I].T >= HoldSeconds - 0.0005f);
				}
				if (bDone) LetGo();
				return bDone;
			}
			// the bar: the longest hold, 0..1 (two fingers never add up)
			float Fill() const
			{
				float Most = 0.f;
				for (int I = 0; I < Num; ++I) if (!Held[I].bEarly && Held[I].T > Most) Most = Held[I].T;
				return Most >= HoldSeconds ? 1.f : Most / HoldSeconds;
			}
			// something is held that was pressed too early, longer than a tap, and nothing that counts
			bool Early() const
			{
				bool bAny = false;
				for (int I = 0; I < Num; ++I) { if (!Held[I].bEarly) return false; bAny = bAny || Held[I].T >= TapSeconds; }
				return bAny;
			}
			bool Counts() const { for (int I = 0; I < Num; ++I) if (!Held[I].bEarly) return true; return false; }
			// the hint's light, 0..1: full while something is held, fading after a tap
			float Light() const { return Counts() || Early() || LightLeft >= 0.5f ? 1.f : LightLeft / 0.5f; }
		};

		// on a screen this narrow (a 4:3 tablet, units of 1080 high) a full line of the subtitle reaches under the hint: it stands
		// this much higher there, over two lines
		constexpr float NarrowUnits = 1680.f, NarrowUp = 108.f;
		inline float HintUp(float WideUnits) { return WideUnits > 100.f && WideUnits < NarrowUnits ? NarrowUp : 0.f; }

		// the phone's skip corner, bottom right. On such a screen it grows just far enough to hold the hint's words, and no
		// further: with Hand: Left the stick rests at (W - 240, H - 270), and a stick is held by nature, so its middle stays
		// outside. In the temple scenes (bOwnHold: they have their own hint, lower) the corner is what it always was
		constexpr float CornerWide = 420.f, CornerHigh = 170.f, CornerGrow = 45.f;
		inline bool InCorner(float X, float Y, float W, float H, bool bOwnHold)
		{
			return X > W - CornerWide && Y > H - CornerHigh - (!bOwnHold && HintUp(W) > 0.f ? CornerGrow : 0.f);
		}

		// where the hint is drawn, units up from the bottom edge. On a phone the words lie where the thumb presses, so the bar is
		// not under them as on a monitor but over the thumb, and comes only with a press
		constexpr float HintRight = 48.f, WordsUpTouch = 64.f, WordsUpKeys = 48.f, BarUpTouch = 230.f, BarUpKeys = 40.f;
		constexpr int WordsSizeTouch = 22, WordsSizeKeys = 14;
		// the phone's short buzz: once a press has lasted longer than a tap does, and again as the scene is skipped
		constexpr float BuzzAt = 0.25f; // (of the bar)
		inline bool BuzzNow(float FillWas, float FillIs) { return FillWas < BuzzAt && FillIs >= BuzzAt; }

		inline const char* Hint(bool bTouch, bool bEarly = false)
		{
			if (bEarly) return bTouch ? "Lift, then hold" : "Let go, then hold to skip";
			return bTouch ? "Hold to skip" : "Hold Space / E to skip";
		}

		// a menu page. One that came by itself is deaf for its first moment; one the player opened is as quick as ever
		struct FPage
		{
			bool bItself = false;
			float Age = 0.f;
			void Open(bool bByItself) { bItself = bByItself; Age = 0.f; }
			void Step(float Dt) { if (Dt > 0.f) Age += Dt > LongestStep ? LongestStep : Dt; }
			// whether a press that begins now counts
			bool Takes() const { return !bItself || Age >= PageDeafSeconds; }
			// how far its rows have come up, 0..1: fully there just as they begin to answer
			float Shown() const { return Takes() ? 1.f : Age / PageDeafSeconds; }
		};

		// the store's own sheet cannot be told to wait, so it is not asked for over a hammering thumb
		inline bool ThumbQuiet(double SinceLastPress) { return SinceLastPress >= static_cast<double>(QuietSeconds); }
	}
}
