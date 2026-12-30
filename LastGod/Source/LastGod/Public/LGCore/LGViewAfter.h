// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the first picture of play after a scene. Play
// begins with the lens at its own distance behind him, he and the view turned to the goal, whoever speaks first in the frame if that can
// be, nobody between the lens and him. The angles tried and what each costs stand here, with no engine (Tests/LGViewAfterTests.cpp);
// ALGChapterDirector::LookToGoal gives them the world's walls and people.
#pragma once

#include <cmath>

namespace LGCore
{
namespace ViewAfter
{
	constexpr float PitchDeg = -6.f;           // the view a stage, a checkpoint and a scene give him
	constexpr float ArmCm = 335.f;             // the lens arm of quiet play (ULGCameraRig: 275 and 60 cm behind him), a wall may shorten it
	constexpr float ShortCm = 250.f;           // an arm shorter than this brings the lens nearer than about 2 m to his head
	constexpr float GoalNearCm = 200.f;        // a goal nearer than this has no direction: he stands at it
	constexpr float AheadCm = 260.f;           // a wall nearer than this before him fills the picture
	constexpr float EdgeDeg = 33.f;            // so far from the picture's middle a thing is well in it (82 degrees across)
	constexpr float TalkWaitS = 4.f;           // the lens frames two who talk no sooner than this after a scene, and only where he has nothing to do
	constexpr float TalkBackCm = 225.f, TalkSideCm = 75.f; // and then from here: never in his neck (it was 170 and 55)
	constexpr float HiddenCm = 48.f;           // half his width with the pelt and what he carries: a goal behind it is not seen
	constexpr float UnderM = 0.8f;             // what is so far under the ice nobody sees: no arrow points at it, no view turns to it
	constexpr float NoHeightCm = 250.f;        // (and one of exactly 0 so far off)
	constexpr float SkyCm = 600.f;             // a goal of the data has no height of its own: farther off than this it is taken at his
	constexpr float HiddenToCm = 1200.f;       // so near him that it matters: farther off it is small beside him, and the lens stays straight behind
	constexpr float BackDeg = 75.f;            // in play he turns so far round to a voice, and no farther: his back stays to the lens
	// the angles round the way to the goal, the nearest first
	constexpr float Offs[] = { 0.f, 10.f, -10.f, 20.f, -20.f, 31.f, -31.f, 45.f, -45.f, 60.f, -60.f, 80.f, -80.f };
	constexpr int NumOffs = static_cast<int>(sizeof(Offs) / sizeof(Offs[0]));

	inline float Turn(float FromDeg, float ToDeg)
	{
		float D = std::fmod(ToDeg - FromDeg, 360.f);
		if (D > 180.f) D -= 360.f;
		if (D < -180.f) D += 360.f;
		return D;
	}

	// one angle, as the world answers it
	struct FTry
	{
		float OffDeg = 0.f;        // from the way to the goal
		bool bGoal = true;         // there is a goal, and a direction to it
		float Arm = ArmCm;         // how far behind him the lens comes before a wall
		float Ahead = 1000.f;      // how far it is to a wall before him
		int Before = 0;            // people between the lens and him
		int Close = 0;             // people so near before the lens that they fill the picture
		bool bVoice = false;       // somebody says the first line, and stands near
		float VoiceDeg = 0.f;      // where, from the way to the goal
		bool bBehind = false;      // the goal stands behind his own body
	};
	inline float Cost(const FTry& T)
	{
		const float Off = std::fabs(T.OffDeg);
		float C = Off * 0.03f;
		if (T.bGoal && Off > EdgeDeg) C += 3.f;                                               // the goal leaves the picture
		if (T.bGoal && T.bBehind) C += 1.f;                                                   // or stands behind his own back
		if (T.Arm < ShortCm) C += (ShortCm - T.Arm) / 20.f;                                   // the lens comes into his neck
		if (T.Ahead < AheadCm) C += (AheadCm - T.Ahead) / 100.f;
		C += 5.f * static_cast<float>(T.Before) + 2.5f * static_cast<float>(T.Close);
		if (T.bVoice && std::fabs(Turn(T.OffDeg, T.VoiceDeg)) > EdgeDeg) C += 1.2f;           // whoever speaks is out of it
		return C;
	}
	inline int Best(const FTry* T, int Num)
	{
		int B = -1;
		float Least = 0.f;
		for (int I = 0; I < Num; ++I)
			if (const float C = Cost(T[I]); B < 0 || C < Least - 1e-4f) { B = I; Least = C; }
		return B;
	}

	// a person as the lens sees them: Front cm before it along the view, Side cm to the right of its middle. ArmLong and ArinSide: Arin,
	// the same way. bBefore: they cover him; bClose: they stand nearer than he does and fill a good part of the picture
	inline void Person(float Front, float Side, float ArmLong, float ArinSide, bool& bBefore, bool& bClose)
	{
		constexpr float Half = 34.f, HalfTan = 0.87f;       // half a man's width; half the picture's, a metre off
		bBefore = Front > 20.f && Front < ArmLong - 25.f && std::fabs(Side - ArinSide * Front / std::fmax(1.f, ArmLong)) < Half * (1.f + Front / std::fmax(1.f, ArmLong));
		bClose = !bBefore && Front > 0.f && Front < 210.f && std::fabs(Side) - Half < Front * HalfTan;
	}

	// a goal hidden by his own body, both as the lens sees them (Person's terms): the ring to PULL lay on his elbow, his shoulder, his
	// face (part 12, 23, 33 and 41). Far off it comes clear of him by itself, he stands left of the picture's middle
	inline bool Behind(float Front, float Side, float ArmLong, float ArinSide)
	{
		const float Arm = std::fmax(1.f, ArmLong);
		return Front > Arm && Front < Arm + HiddenToCm && std::fabs(Side / Front - ArinSide / Arm) < HiddenCm / Arm;
	}

	// a way of dashes: he stands at its next edge, or has left it for the far end (all three along the ground, cm)
	inline bool OnTheWay(float ToEdge, float ToEnd, float EdgeToEnd) { return ToEdge < GoalNearCm || ToEnd < EdgeToEnd; }

	// the height of a goal the data gives as a place on the map (0 there, and the frozen lake lies 56 m under 0: the arrow pointed into
	// the sky, up under the spoken words, part 12, 22 and 51)
	// (exactly 0 is a place without a height, and nearer than that already it hung in the air: 5 m over the floor of the long hall
	// in part 7, 3.6 m over the kiln's in part 3)
	// (His: where he stands, not where a jump has him: at the top of one he is 2.6 to 3.1 m over a floor at 0, and the mark hopped up with him)
	inline float StoodZ(float Last, float Now, bool bInAir) { return bInAir && Last == Last ? Last : Now; } // (none yet: not a number)
	inline float GoalZ(float Goal, float His) { return std::fabs(Goal - His) > (Goal == 0.f ? NoHeightCm : SkyCm) ? His : Goal; }

	// a voice in play: the way he turns to it, seen from ViewDeg. Whoever is seen from behind stays so: round to the side the voice is on,
	// as far as BackDeg (without it he stood with his face to the lens)
	inline float TurnTo(float VoiceDeg, float ViewDeg, float NowDeg)
	{
		const float Is = Turn(ViewDeg, NowDeg), Want = Turn(ViewDeg, VoiceDeg);
		if (std::fabs(Is) > BackDeg + 3.f || std::fabs(Want) <= BackDeg) return VoiceDeg;
		// (straight behind the lens there is no side: the one he is turned to already)
		const float Way = std::fabs(Want) > 150.f && std::fabs(Is) > 5.f ? Is : Want;
		return ViewDeg + (Way < 0.f ? -BackDeg : BackDeg);
	}
}
}
