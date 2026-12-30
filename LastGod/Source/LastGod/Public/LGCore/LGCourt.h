// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The courts' life (a courtyard to play in, not a film), engine-free so Tests/run-tests.sh checks it
// (Tests/LGCourtTests.cpp). Every number is in LGCore/LGMandir.h's Plan, "pass 3".
//   A  the Mahadev sthan's own court in the village: he rings its bell, then the bow is offered (the first time a step
//      of the story: the objective leads him there before the mountain gate); the cow tethered in its corner he may
//      feed (gau seva) for a small heal, then she rests a while
//   B  the Vishnu mandir's courtyard: two lines of small bells he rings by crossing them on the run, the tulsi's diyas
//      that catch from the fire he carries as he passes, every lit diya leaning out of his way and flaring with the bell,
//      and the way on: once his blades are his again the east gate opens, a path of diyas lights to it, and walking out
//      past the exit line Chapter One goes on (no film, no button)
// What does not bend (LGMandir.h): nothing here moves a murti or draws over one; the cow and the bells are offered only
// with no living foe within NoFoeWithinM; nothing is offered while the game is held.
#pragma once

#include "LGCore/LGMandir.h"

namespace LGCore
{
	namespace Mandir
	{
		namespace Court
		{
			// ---- A, the sthan's court
			// what one interact button would do there (Bow is a hold, the others a tap)
			enum class ESthanOffer : uint8_t { None, Bell, Cow, Bow };
			// where the bell's mark is drawn: its pull ring (above the paving at FloorY); and the cow's: above her head
			FPoint SthanBellAnchor(double FloorY = Plan::SthanFloorY);
			FPoint CowAnchor(double FloorY = Plan::SthanFloorY);

			struct FSthanCourt
			{
				bool bRung = false;       // the bell struck in this visit (not saved): the bow is offered after it
				int Strikes = 0;
				bool bReaching = false;   // his hand up to the pull ring
				float ReachT = 0.f;
				bool bStruck = false;
				bool bFeeding = false;    // the roti held out to her; he stands
				float FeedT = 0.f;
				double FeedFromX = 0.0, FeedFromZ = 0.0;  // where he stood when he held it out
				float RestT = -1.f;       // seconds since she last ate (-1: not yet in this visit)
				FEvents Events;

				// no living foe within NoFoeWithinM, nothing held (any stage: the village is calm before the raid too)
				static bool Calm(const Sthan::FWorld& W);
				bool CanTapBell(const Sthan::FWorld& W) const;
				bool CanFeed(const Sthan::FWorld& W) const;
				bool CowRested() const { return RestT < 0.f || RestT >= Plan::CowRestSeconds; }
				// the bell, the cow, or the bow (the nearer of what is offered; the bow on a tie, then the bell)
				ESthanOffer Offer(const Sthan::FWorld& W, const Sthan::FBow& Bow) const;
				// a tap: the bell or the cow, whichever Offer says (never the bow: that is a hold). True when taken
				bool Tap(const Sthan::FWorld& W, const Sthan::FBow& Bow);
				void Step(float Dt, const Sthan::FWorld& W);
				// the world the bow reads: the bell's state put in
				Sthan::FWorld ForBow(Sthan::FWorld W) const { W.bBellRung = bRung; return W; }
				bool Holds() const { return bFeeding; }
				// (lg.HolyHands): whether his blades are put away: from the first thing he does here (bAct: his hand up to the
				// bell, her feeding, the bow) until he has left the court or a foe comes near. bWas: they were a frame ago, and he
				// has not taken them up since
				static bool HandsFree(const Sthan::FWorld& W, bool bAct, bool bWas);
				// the feed's own lens (ELens::Feed) while she eats, from where he stood: false when she is not being fed.
				// FloorY: the court's floor (the runtime's SthanGroundY)
				// (and false, the play lens kept, where no fixed lens sees her head past him: FeedLensHidden)
				bool FeedLens(FLens& Out, double FloorY) const;
				// a feed from (X, Z) along her flank where he stands within Plan::FeedLensLineClearM of both lenses' lines to
				// her head: he would hide it from either
				static bool FeedLensHidden(double X, double Z);
				// its points for a feed from (X, Z): Plan::FeedLensFront west of Plan::FeedLensSplitX, else Plan::FeedLensBehind
				// unless (X, Z) stands within Plan::FeedLensLineClearM of its line to her head (he would hide it: the front lens);
				// aimed at the middle of what it frames (his head's top and his feet there, Plan::FeedFrameCow): the centre of
				// their spread across and up and down, as seen from the lens
				static FLens FeedLensFrom(double X, double Z, double FloorY);
				// she turns her head to him
				static bool CowLooks(const Sthan::FWorld& W);
				// the heal at the end of a feeding, of his whole health
				static float Heal() { return Plan::CowHealFraction; }
			};
			// one frame of her turn toward him (degrees, her body about her pivot; Rate in degrees a second, carried from frame to
			// frame so the ease never snaps): toward Want (the angle to him, 0 when she does not look), held to
			// Plan::CowTurnMaxDeg, at Plan::CowTurnEase; while she eats toward 0 at Plan::CowEatTurnEase. A critically damped
			// ease: from rest it starts at no speed and never passes its target
			void CowTurnStep(float& Turn, float& Rate, float Want, bool bEating, float Dt);

			// ---- B, the Vishnu mandir's courtyard
			// the bells on the lines: all of them, line 0's first. Their mouths (y above the courtyard floor)
			int ChimeCount();
			int ChimesOn(int Line);
			FPoint ChimeAt(int Index);
			// the diyas: the tulsi's first (NumTulsiDiyas), then the path's in pairs from the hall's steps to the exit line
			int PathPairs();
			int DiyaCount();
			bool IsTulsiDiya(int Index);
			FSpot DiyaAt(int Index);
			// inside the courtyard (its floor) or outside on the ground
			bool DiyaInside(int Index);

			struct FWorld
			{
				double X = 0.0, Z = 0.0;     // Arin, JS metres
				bool bHeld = false;
				bool bCarriesFire = false;   // FScene::CarriesFire
				EStage Stage = EStage::Idle; // the scene's
				// 1.0.51: what the way out leads to is decided (LGCore::Shiva::FComing::WayReady: Mahadev's court is in, or will not come).
				// Until then the gate stays shut, and the line behind one that a save found open is not taken
				bool bWayReady = true;
			};

			struct FCourtyard
			{
				static constexpr int MaxChimes = 48, MaxDiyas = 40;
				float ChimeT[MaxChimes];      // seconds since each bell rang (large: still)
				float ChimeHit[MaxChimes];    // how hard (0..1: the nearest to the crossing 1)
				bool Lit[MaxDiyas] = {};
				float Wake[MaxDiyas] = {};    // 0..1, how far the flame leans out of his way
				float LeanX[MaxDiyas] = {}, LeanZ[MaxDiyas] = {}; // the way it leans (a unit vector, JS x and z)
				float Flare = 0.f;            // 0..1, every lit flame together (the bell)
				float PathT = -1.f;           // seconds since the bow's end lit the path (-1: not yet)
				float ExitT = -1.f;           // seconds since the east gate began to open (-1: shut): his blades back and the way ready
				bool bExitReached = false;
				bool bHasPrev = false;
				double PrevX = 0.0, PrevZ = 0.0;
				FEvents Events;

				FCourtyard();
				void Step(float Dt, const FWorld& W);
				// the mandir's bell rang: every lit flame flares
				void OnBell() { Flare = 1.f; }
				// from a save: the tulsi's diyas lit once the bell has rung (the seven lit and the fire carried round), the path
				// lit once the bow is over, the gate open once his blades are back. No event
				void Restore(EStage Stage);

				// a bell's swing, 0 still to 1 (its ring's strength, fading over ChimeSwingSeconds)
				float Swing(int Index) const;
				bool DiyaLit(int Index) const { return Index >= 0 && Index < DiyaCount() && Lit[Index]; }
				// the path's pairs lit so far
				int PathLit() const;
				// the east gate's leaves, 0 shut to 1 open
				float ExitOpen() const;
				bool ExitPassable() const { return ExitT >= 0.f; }

			private:
				void RingCrossing(int Line, double CrossAlong, double Speed);
			};
		}
	}
}
