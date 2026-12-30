// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Bare feet on holy ground, the rule (engine-free; Tests/LGBareFeetTests.cpp; the Unreal side is LGBareFeetRuntime.h). Arin takes his
// footwear off where he lays his blades down, at the threshold of Narayan's temple, and has it on again when he takes them up;
// and he takes it off before the gate of Mahadev's court, until the road goes on. Where all he lays down at that threshold lies is here too.
// One function says where it is, BootsAt: play, every scene, a skip, a load, a return after a death all go by it. It reads the
// two places' own states (LGMandir.h, LGShiva.h), so nothing more is saved, and it says so nowhere else on the map.
// How the change is hidden is FChange's: at once where the picture is another one anyway (a cut, a black screen, the first
// picture, he was set down elsewhere); in a picture that goes on, under a short dip to black.
#pragma once

#include "LGCore/LGMandir.h"
#include "LGCore/LGShiva.h"

namespace LGCore
{
	namespace BareFeet
	{
		// where his footwear is: on him; beside his blades at the temple's threshold; outside the gate of Mahadev's court
		enum class EBoots : unsigned char { On, Threshold, Gate };

		namespace Plan
		{
			// what he lays down at Narayan's door, his weapons first: left and right of his way, never across it, so that he steps over
			// none of them, going in or coming out. On either side a blade, its ring beside his way (the hand that lays it is there), its
			// point away from it and a little away from the murti (BackDeg off the threshold's own line), its edge too; the Warden's
			// hammer beyond the left one, its head out. Their near ends, metres from the axis; WayHalfX of it on either side stays free
			constexpr double WayHalfX = 0.5;
			constexpr double BladeX = 0.58, BladeF = 28.3, BackDeg = 10.0;
			constexpr double HammerX = 0.62, HammerF = 28.74;
			// (before Mahadev the blades lie across at the rangoli's edge, he goes no further; the hammer, too long for that place, at his left
			// side, its head back toward the gate: how far off the axis, how far ahead of where he kneels its near end is)
			constexpr double CourtHammerX = 0.66, CourtHammerAhead = 0.4;
			// (the hammer is the one part drawn of the Warden's whole mesh: its box there, cm, its head at the far end of its y)
			constexpr double HammerLo[3] = { -92.8, -134.6, 100.3 }, HammerHi[3] = { -63.2, 172.6, 161.9 };
			// where it stands: the middle of the pair, and how far its toes are turned from up the axis toward +x (degrees). Beyond the
			// point of his right blade; and at the foot of the gate's right post, between it and the standing lamp, which
			// he has just come past: never before a murti
			constexpr Mandir::FSpot DoorAt = { 1.55, Mandir::Plan::ZOf(BladeF - 0.05) };
			constexpr double DoorTurnDeg = -6.0;
			constexpr Mandir::FSpot GateAt = { 5.08, Mandir::Plan::ZOf(41.34) };
			constexpr double GateTurnDeg = -4.0;
			constexpr double PairHalfX = 0.13, PairHalfF = 0.17;   // (its size on the floor, Scripts/blender_arin_feet.py)
			// the dip: to black, black (the change is in its first picture), back; seconds. For another's fade it waits so long
			constexpr float InSeconds = 0.13f, BlackSeconds = 0.05f, OutSeconds = 0.22f, WaitMost = 2.f;
			// further than this in one picture he did not walk: he was set down there
			constexpr double JumpM = 2.5;
			// a bare step is this much of a booted one's loudness
			constexpr float StepLevel = 0.4f;
		}

		// bAltar: Chapter One's stage after Veyr runs, the one these places belong to. bShiva: the court stands (its level is in)
		EBoots BootsAt(bool bAltar, const Mandir::FScene& Temple, bool bShiva, const Shiva::FDarshan& Court, const Shiva::FWorld& W);
		// the pair he has taken off is on the picture: the one outside the gate not while the bow has the forecourt cleared for its wide
		bool PairShows(EBoots Where, const Shiva::FDarshan& Court);

		// one weapon on the floor, before Narayan's door or in the court: its near end, the way it points from there, and the way its edge does (level, one long; z
		// as the level's: away from the murti is plus)
		enum class ELain : unsigned char { RightBlade, LeftBlade, Hammer, CourtHammer };
		struct FLain { Mandir::FSpot Near, Out, Edge; };
		FLain LainAt(ELain What);

		// what a picture is, as far as the change asks
		struct FSeen
		{
			bool bCut = false;         // its lens is cut to in this very picture
			bool bBlack = false;       // the screen is black, whoever made it so
			bool bOther = false;       // another's fade is on the screen
			bool bCard = false;        // the loading screen stands before it: nobody sees him, and it goes when the phone has built all it was asked for
			bool bReady = true;        // his feet can be drawn: they are in, and the phone has built what it draws them with. Until then he keeps his boots on, but behind the loading screen
			double X = 0.0, Z = 0.0;   // where he stands, JS metres
		};

		struct FChange
		{
			EBoots Now = EBoots::On;   // what the picture shows
			// one picture; true: Now changed in it
			bool Step(float Dt, EBoots Want, const FSeen& S);
			// how black the dip has the screen, 0 to 1 (1 in the picture of the change and for BlackSeconds)
			float Black() const;
			bool Dips() const { return T >= 0.f; }

		private:
			float T = -1.f;            // seconds into the dip; -1: none
			float WaitT = 0.f;         // waiting for another's fade
			bool bOwed = false;        // bare behind the loading screen, his feet still to be built
			bool bAny = false;         // there was a picture before this one,
			double X = 0.0, Z = 0.0;   // and he stood here in it
		};
	}
}
