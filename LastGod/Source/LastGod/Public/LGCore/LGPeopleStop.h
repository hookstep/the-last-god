// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// whoever bumps into a person stops there. The people of
// the story are bodies without collision, so that the lens, the raiders, their ways, blades and hooks pass them as ever; this rule alone
// keeps Arin out of a round of each of them, after his own movement: straight on he stops, off to the side he slides past.
// Nobody is ever locked in: held up with the stick pushed he goes round after GoRoundS, on a side that is open; with no way round the
// person gives way after GiveS, to the shoulder first (SqueezeCm), then wholly, until he is clear.
// No engine here: Tests/LGPeopleStopTests.cpp walks him into them. Flat centimetres; the runtime (LGPeopleStopRuntime.cpp) looks after heights,
// walls and edges.
#pragma once

namespace LGCore
{
namespace PeopleStop
{
	constexpr double BodyCm = 30.0;       // a person's own round, at the size of a man
	constexpr double EaseS = 0.3;         // an overlap that is there already is gone in so long
	constexpr double EaseMostCm = 5.5;    // and by no more than this a frame, however slow the frames
	constexpr double GoRoundS = 0.4;      // held up so long, he goes round
	constexpr double RoundCmS = 170.0;
	constexpr double PastCm = 70.0;       // so far on past the shoulder the way must be open, if there is a side where it is
	constexpr double GiveS = 2.4;        // held up so long with no way round (nobody ever is, in play: a way out of a corner), the person gives way: he gets past at the shoulder
	constexpr double SqueezeCm = 27.0;
	constexpr double ThroughS = 0.35;     // and held up there so long again, not at all any more
	constexpr double GetsOnCmS = 60.0;    // slower than this along the stick is "held up" (or a third of the pace he asks for)
	constexpr double ClearCm = 10.0;      // so far outside the round he is clear, and it stops him again
	constexpr double LetGoS = 0.25;       // the stick let go so long inside a person who gave way: he is eased out after all
	constexpr int Most = 8;               // people near him at once
	constexpr double StepCm = 35.0;       // he steps as high: less than that shared in height is no meeting

	// a body from Low to High, and Arin from his soles to his crown: do they meet at all (a person on the roof above him does not)
	constexpr bool Meets(double Low, double High, double Feet, double Crown) { return High - StepCm >= Feet && Low + StepCm <= Crown; }
	// on his feet, or sitting or kneeling: not lying there beaten, dead, or raised on his hands (Head, Hip: heights of those bones)
	constexpr bool Upright(double Low, double High, double Head, double Hip, double Size) { return High - Low >= 85.0 * Size && Head - Hip >= 20.0 * Size; }

	struct FPt { double X = 0.0, Y = 0.0; };
	struct FBody
	{
		int Id = 0;                       // the same for the same person from frame to frame
		FPt At, Vel;
		double Round = 68.0;              // the person's radius and his own
		bool bWalks = false;              // on the way somewhere: he is not pushed by them, they pass
	};
	// whether his body can go from one place to another (walls, edges): asked only when he begins to go round somebody
	struct FWorld
	{
		virtual ~FWorld() = default;
		virtual bool Open(FPt From, FPt To) const = 0;
	};
	struct FIn
	{
		FPt Was, Now;                     // where the last step left him; where this frame's movement has put him
		FPt Vel;
		FPt Stick;                        // the way he is pushed by the player, length 0..1; 0 while a move, a blow or a scene has him
		double PaceCmS = 590.0;           // how fast he may go now
		double Dt = 0.0;                  // 0: the same frame again (a roll's or a blow's own step after the movement): no clock runs
		const FBody* Bodies = nullptr;
		int Num = 0;
		const FWorld* World = nullptr;
	};
	struct FOut
	{
		FPt At, Vel;
		bool bMoves = false;              // At is not Now
		bool bPushed = false;             // part of it is not his own way back (eased out, led round): the ground there must be looked at
		int Touched = -1, Gave = -1;      // the Id of whom he stopped at / who gave way, on that frame only
	};

	class FRule
	{
	public:
		FOut Step(const FIn& In);
		void Forget();                    // a scene, a ride, a new place: whoever he stands in then is an overlap that was there
		int Stage(int Id) const;          // 0 stops him, 1 at the shoulder, 2 not at all
		bool Rounds() const { return RoundId >= 0; }

	private:
		struct FHold { int Id = -1; double Lim = 0.0, Rate = 0.0, Held = 0.0, Idle = 0.0; int Stage = 0; bool bSaid = false, bSeen = false; };
		FHold Holds[Most];
		int RoundId = -1;
		double RoundSide = 1.0;
		FPt LastWas;
		double LastDt = 0.0;
		FHold* Find(int Id);
		void Side(const FIn& In, const FBody& B, FPt At, FPt Way);
	};
}
}
