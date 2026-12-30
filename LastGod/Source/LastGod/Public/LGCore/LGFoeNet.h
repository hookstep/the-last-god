// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#pragma once
// a net under every fight the story waits for ("until": {"kill": true}). Such a beat ends when none of its
// foes is alive, so one single foe whom nobody can reach (stuck behind a rock, on top of a beam, on a ledge under the road, or
// lost far behind) held the whole part for good. When the last living foes have all been out of reach for WaitS seconds of
// play and nothing happened between them and Arin, they come back to him: onto ground beside him, out of the lens's view (he
// walks in from the side, nobody sees him appear; nor does anything vanish because it stands before the lens). Where there
// is no such ground they wait for the next time; one who is astray (far from where he first stood) counts as beaten then. One
// who is where his fight is does not: there it is Arin who stands on a rock with no room beside him.
//
// It never touches a fight that goes on. The clock starts anew whenever
//   - any of them can be reached (less than HighM over or under him and not more than FarM away)
//   - any of them struck, shot, was struck, is held, thrown, frozen or rises. A blow of one who stands HighM under Arin is a
//     blow at the air (their aim is the plan's) and does not count; an arrow does
//   - any of them came nearer, CloserM at a time
//   - any of them has not noticed Arin yet: that fight is still ahead, he has to walk to it
// and the caller stops it in scenes, while foes are still to come, in fights with a boss, and while Arin is in the air.
// (lg.FoeLedge, LGFoeLedge.h): one who stands at the foot of a ledge under 4 m, or on it over Arin, is out of reach too (bWalled).
// He has looked for a leap all the while and his blows have counted again, so when all are so and nothing has happened for WallS,
// they come. One the lens still sees goes round: he walks out of the picture to the side he is nearer to (Aside), and comes from there.
// Plain C++ (Tests/LGFoeNetTests.cpp); the game's side is ALGChapterDirector::TickFoeNet (switch lg.BeatNet).
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace LGCore
{
	namespace FoeNet
	{
		constexpr double WaitS = 20.0;
		constexpr double HighM = 4.0;
		constexpr double FarM = 25.0;
		constexpr double CloserM = 1.5;
		constexpr double WallS = 12.0; // (the ledge: his patience, LGFoeLedge.h PatienceS + OpenS, and time for one more look and blow)

		struct Foe
		{
			int Id = 0;            // the same body from frame to frame
			double PlanM = 0.0;    // from Arin, on the plan
			double UpM = 0.0;      // his feet over Arin's (under: negative)
			bool bStrikes = false; // winds up or strikes
			bool bShoots = false;  // and it is an arrow or a bolt
			bool bBusy = false;    // struck a moment ago, held, thrown, frozen, rising
			bool bWaits = false;   // has not noticed Arin
			bool bWalled = false;  // a ledge between them (never one who shoots or throws)
		};

		inline bool OutOfReach(const Foe& F) { return F.bWalled || std::fabs(F.UpM) >= HighM || F.PlanM > FarM; }
		inline bool InTheFight(const Foe& F) { return F.bBusy || F.bWaits || F.bShoots || (F.bStrikes && std::fabs(F.UpM) < HighM && !F.bWalled) || !OutOfReach(F); }

		class Net
		{
		public:
			// one frame of play. bStands: Arin stands on the ground (in the air or on the chain nothing is measured and the clock
			// stands still). True once, when they are due
			bool Step(double Dt, bool bStands, const std::vector<Foe>& Living)
			{
				if (Living.empty()) { Reset(); return false; }
				if (!bStands) return false;
				for (const Foe& F : Living) if (InTheFight(F)) { Reset(); return false; }
				bool bNews = false;
				for (const Foe& F : Living)
				{
					Best* B = nullptr;
					for (Best& X : Nearest) if (X.Id == F.Id) B = &X;
					if (!B) { Nearest.push_back({ F.Id, F.PlanM, std::fabs(F.UpM) }); bNews = true; continue; }
					// (against the nearest he has been, so a slow one counts too, and Arin's own steps to and fro count once)
					if (F.PlanM <= B->PlanM - CloserM) { B->PlanM = F.PlanM; bNews = true; }
					if (std::fabs(F.UpM) <= B->UpM - CloserM) { B->UpM = std::fabs(F.UpM); bNews = true; }
				}
				if (bNews) { T = 0.0; return false; }
				T += Dt;
				if (T < (std::all_of(Living.begin(), Living.end(), [](const Foe& F) { return F.bWalled; }) ? WallS : WaitS)) return false;
				Reset();
				return true;
			}
			void Reset() { T = 0.0; Nearest.clear(); }
			double WaitedS() const { return T; }
		private:
			struct Best { int Id; double PlanM, UpM; };
			std::vector<Best> Nearest;
			double T = 0.0;
		};

		// ---- no ground for him near Arin, Tries times in a row: beaten when he is astray, seen from where he first stood
		constexpr int Tries = 2;
		inline bool Astray(double PlanFromHomeM, double UpFromHomeM) { return std::fabs(UpFromHomeM) >= HighM || PlanFromHomeM > FarM; }
		inline bool CountsAsBeaten(int Missed, double PlanFromHomeM, double UpFromHomeM) { return Missed >= Tries && Astray(PlanFromHomeM, UpFromHomeM); }

		// ---- where they come back: a ring of places round Arin, beside him first, then behind, straight ahead last. Ahead is
		// the lens's look on the plan; a place the lens sees is never taken (InView), so they come in from the side of the fight
		constexpr double NearM = 4.0, MidM = 5.5, WideM = 7.0;
		constexpr double WayStepM = 0.5, WayRiseM = 0.6, WayLevelM = 2.0;
		struct Spot { double AheadM, SideM; };
		constexpr int Spots = 24;
		inline Spot SpotOf(int K)
		{
			constexpr double Deg[8] = { 95.0, -95.0, 130.0, -130.0, 165.0, -165.0, 60.0, -60.0 }, Ring[3] = { MidM, WideM, NearM };
			const int I = std::max(0, std::min(K, Spots - 1));
			const double A = Deg[I % 8] * 3.14159265358979 / 180.0, R = Ring[I / 8];
			return { R * std::cos(A), R * std::sin(A) };
		}
		// Whether the lens sees a body there. FwdM, RightM, UpM: the body's middle seen from the lens (metres along its look, to
		// its right, over it); TanHalfW, TanHalfH: the tangents of half its view, across and up; PadM: half the body and a margin.
		// Behind the lens, or past the edge of its view by more than the pad, is out of view
		constexpr double ViewPadM = 1.2;
		inline bool InView(double FwdM, double RightM, double UpM, double TanHalfW, double TanHalfH, double PadM = ViewPadM)
		{
			if (FwdM <= -PadM) return false;
			const double X = std::max(FwdM, 0.0);
			return std::fabs(RightM) - PadM < X * TanHalfW && std::fabs(UpM) - PadM < X * TanHalfH;
		}
		// to which side of the lens's look he walks out of its view, +1 right, -1 left: the nearer one
		inline double Aside(double RightM) { return RightM < 0.0 ? -1.0 : 1.0; }
		constexpr double AsideMps = 3.1;
		// Whether the way from Arin to a place holds: ground every half metre, no step over WayRiseM, never more than WayLevelM
		// over or under his feet. UpM(M, Out): the ground's height over his feet M metres along the way; false: none.
		// OutEndM: the place's own height
		template <typename FGround> inline bool WayHolds(double DistM, FGround&& UpM, double& OutEndM)
		{
			double Last = 0.0;
			const int N = std::max(1, static_cast<int>(std::ceil(DistM / WayStepM - 1e-9)));
			for (int K = 1; K <= N; ++K)
			{
				double Up = 0.0;
				if (!UpM(std::min(DistM, K * WayStepM), Up) || std::fabs(Up - Last) > WayRiseM || std::fabs(Up) > WayLevelM) return false;
				Last = Up;
			}
			OutEndM = Last;
			return true;
		}
	}
}
