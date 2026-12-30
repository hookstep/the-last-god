// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The mandir as a played scene, engine-free so Tests/run-tests.sh checks it (Tests/LGMandirTests.cpp). The design and
// every number: the design notes ("Plan to scale" and "Lamp pillar and bell"). Two places
// in two parts of Chapter One, both played, no film:
//   A  the Mahadev sthan beside the village lane, before the mountain gate. With the court clear he may hold to bow; the
//      lens settles, then full health and a checkpoint. Optional: nothing else reads it (Sthan::FBow)
//   B  the Vishnu mandir behind the old shrine, after Veyr. He takes the fire from the ember in a small diya, lights the
//      courtyard's seven lamps in any order, rings the bell (the doors open), lays his blades at the threshold and bows
//      on the bow stone; the lens settles, the voice beyond the fire answers him, and the rewards come once (FScene)
// What does not bend: neither murti moves, speaks, fights or glows, and no prompt is anchored on one (the bow's prompt
// sits on the bow stone); nothing is offered with a living foe within 30 m; the settle and the voice line can be skipped
// by a hold, the lamps, the bell and the bow cannot; the rewards are never lost and never given twice; he is never
// sheathed or without his blades where a foe can be (the wind takes the flame below the ember; he does not leave the
// gate while his blades lie on the threshold).
// These are the rules only. Nothing here reads or writes the save file or knows the engine: FSaved and Restore are what a
// later piece stores, and the positions, lens points, keep-off rectangles and prompt anchors are data for that piece.
#pragma once

#include "LGCore/LGDarshan.h"
#include "LGCore/LGFlow.h"

#include <cmath>
#include <cstdint>

namespace LGCore
{
	namespace Mandir
	{
		// a spot on the ground and a point above it, in the game's JS metres (x right, z toward the start camera, uphill
		// is -z, y up; Unreal = (-z, x, y) x 100)
		struct FSpot { double X = 0.0, Z = 0.0; };
		struct FPoint { double X = 0.0, Z = 0.0, Y = 0.0; };
		struct FRect
		{
			double X0 = 0.0, X1 = 0.0, Z0 = 0.0, Z1 = 0.0; // X0 <= X1, Z0 <= Z1
			constexpr bool Has(double X, double Z) const { return X >= X0 && X <= X1 && Z >= Z0 && Z <= Z1; }
		};
		// where a lens stands and what it looks at
		struct FLens { FPoint At, Aim; };

		// the seven lamps, in the order of the save's mask (bit 0 is L1)
		namespace Lamp { enum { L1, R1, L2, R2, L3, R3, C7, Count }; }
		constexpr int NumLamps = Lamp::Count;
		constexpr uint8_t AllLamps = static_cast<uint8_t>((1u << NumLamps) - 1u);

		// ---- the plan: every number of both places, here and nowhere else (LGMandir.cpp holds none)
		namespace Plan
		{
			// B's frame: f is metres past the ember along the axis (x 0), so z = EmberZ - f
			constexpr double EmberX = 0.0, EmberZ = Flow::EmberZ;
			constexpr double ZOf(double F) { return EmberZ - F; }
			constexpr double FOf(double Z) { return EmberZ - Z; }
			constexpr FRect RectF(double X0, double X1, double F0, double F1) { return FRect{ X0, X1, ZOf(F1), ZOf(F0) }; }
			// floors (JS y): the courtyard flush with the old platform's top; the porch and the hall three 0.2 m steps up
			constexpr double CourtFloorY = 2.93, HallFloorY = 3.53;

			// --- B, the Vishnu mandir
			// the fire: taken at the ember as today (he stands 2 m short of it, inside its reach)
			constexpr FSpot EmberAt = { EmberX, EmberZ };
			constexpr FSpot StandAt = { Darshan::EmberSpotX, ZOf(-2.0) };
			constexpr double FireReachM = 3.3;
			// the wind: carried further down the path than this (f below it, 6 m downhill of the ember) the flame goes out.
			// Foes are held to the ember's line, so he is never sheathed where one can reach him
			constexpr double FireOutF = -6.0;
			// the courtyard inside its walls (18 x 24 m); its front line is the gate's inside: with his blades on the threshold
			// he is held on this side of it
			constexpr double GateInsideF = 1.8;
			constexpr FRect Court = RectF(-9.0, 9.0, GateInsideF, 25.8);
			// the lamp pillars: two lines closing in toward the hall, the seventh on the axis
			constexpr FSpot LampAt[NumLamps] = {
				{ -7.0, ZOf(5.5) }, { 7.0, ZOf(5.5) },   // L1, R1
				{ -6.0, ZOf(12.5) }, { 6.0, ZOf(12.5) }, // L2, R2
				{ -4.5, ZOf(19.5) }, { 4.5, ZOf(19.5) }, // L3, R3
				{ 0.0, ZOf(22.5) } };                    // C7
			constexpr double PillarSide = 0.5;           // a square box, full height
			constexpr double BowlRimUp = 2.06, FlameUp = 2.12; // the brass diya's rim and the flame's centre, above the courtyard floor
			constexpr double LampReachM = 2.2;           // a tap within this of the pillar (on the ground)
			constexpr double LampDropM = 2.6;            // further than this before the flame catches: the reach is dropped
			constexpr float ReachSeconds = 0.6f;         // the diya lifted to the wick; the flame catches at its end
			constexpr float LampRiseSeconds = 0.8f;      // a caught lamp's own level, 0 to 1
			// what each lamp brings back: its side of the courtyard between two lines; the seventh the steps, the porch, the
			// bell and the hall's front
			constexpr FRect LampZone[NumLamps] = {
				RectF(-9.0, 0.0, GateInsideF, 9.0), RectF(0.0, 9.0, GateInsideF, 9.0),
				RectF(-9.0, 0.0, 9.0, 16.0), RectF(0.0, 9.0, 9.0, 16.0),
				RectF(-9.0, 0.0, 16.0, 25.8), RectF(0.0, 9.0, 16.0, 25.8),
				RectF(-4.4, 4.4, 25.8, 29.4) };
			// the porch: open sides, four columns on its front line (the inner pair's inside faces bound the view from V)
			constexpr double PorchFrontF = 27.0;
			constexpr FRect Porch = RectF(-4.4, 4.4, PorchFrontF, 29.4);
			constexpr double ColumnLineF = 27.3, ColumnInnerX = 2.9, ColumnSide = 0.5;
			constexpr double ColumnFaceX = ColumnInnerX - ColumnSide / 2;
			// the bell, hung from the front beam (heights above the porch floor). It is tapped from the porch floor only
			// (f PorchFrontF or more): from the courtyard, three steps down, the ring is 2.65 m above his feet
			constexpr FSpot BellAt = { 0.0, ZOf(27.4) };
			constexpr double BellMouthUp = 2.25, PullRingUp = 2.05;
			constexpr double BellReachM = 2.0;
			constexpr double BellDropM = 2.4;            // the lamps' slack (0.4 m): further than this before the strike, no strike
			constexpr float StrikeAt = 0.35f;            // into the reach
			constexpr float DoorsDelay = 0.6f, DoorsSeconds = 2.5f; // after the first strike, and how long the leaves take
			constexpr float DoorsOpenAt = DoorsDelay + DoorsSeconds;
			// the threshold: his blades (and the diya) laid 0.8 m before the door
			constexpr double BladesF = 28.6;
			constexpr FSpot BladesAt = { 0.0, ZOf(BladesF) };
			constexpr double BladesReachM = 1.5;
			// the laying, as long as the 1.0.48 pranam: he kneels from KneelAt. the blades leave his fists at PropsAt, as he bends
			// down with them, go on down with his hands and lie on the floor LayDownSeconds later, when his hands are lowest (they lay
			// there while he still stood upright: seen in the film, on the floor at 6.45 s of the walk and he bent from
			// 6.98 on)
			constexpr float LaySeconds = Darshan::LaySeconds, KneelAt = Darshan::KneelAt;
			constexpr float PropsAt = KneelAt + 0.35f, LayDownSeconds = 0.42f;
			// the door: he does not cross its line until the blades are laid
			constexpr double DoorF = 29.4, DoorHalfX = 2.0;
			// the hall inside (8 x 8.8 m), the bow stone, the line he never passes
			constexpr FRect Hall = RectF(-4.0, 4.0, 29.9, 38.7);
			constexpr double BowF = 33.0;
			constexpr FSpot BowAt = { 0.0, ZOf(BowF) };
			constexpr double BowReachM = 1.2;
			constexpr double StopF = 35.2;
			constexpr float BowHoldSeconds = 2.0f;       // held without letting go
			constexpr float BowSettleSeconds = 9.0f;     // on lens A1
			constexpr float VoiceSeconds = 6.5f;         // on lens V: the take's own length when the Unreal side has it
			constexpr float HoldToSkip = Darshan::HoldToSkip;
			// the murti: the relief at its own size on its pedestal, behind the inner wall's opening
			constexpr double MurtiF = 37.4;
			constexpr FSpot MurtiAt = { 0.0, ZOf(MurtiF) };
			constexpr double MurtiTall = 4.4, PedestalTall = 0.6;
			constexpr double OpeningHalfX = 1.3, InnerWallF = 35.5;
			// (the bow in the film of 1.0.49: the crown, the garland and the lamps are lit and the face is black; the hall's
			// lights hang 2.4 m under it and more): while he is in the hall the scene's one moving light stands before the face, a
			// little over it and to its side, and reaches the murti and its niche, not him. The murti itself is not touched.
			// FaceAt: measured in that picture (lens A1; the pedestal and the left lamp come out within 10 cm of the level's)
			constexpr FPoint FaceAt = { 0.0, ZOf(37.6), HallFloorY + 4.12 };
			// (seen, with one point of light at 0.9 m to the side: a small gleam on the cheek and the rest black. The stone
			// is black and polished: it gives back one part in seventy, and is seen by its gleam. So the light stands nearer the middle
			// and is as wide as a tray of lamps, and the gleam lies over brow, nose, cheeks and lips)
			constexpr FPoint FaceLightAt = { 0.6, ZOf(35.9), HallFloorY + 4.5 };
			constexpr float FaceLightWideCm = 60.f;
			constexpr float FaceLightReachM = 3.6f, FaceLightSeconds = 1.5f;
			// the lenses (the play lens's 52 degrees top to bottom; starting numbers, judged on captures). A1, the bow: beside the door,
			// low, the murti whole and Arin from the back. V, the voice line: in the inner opening, past the line he never
			// passes, looking back down the axis at the seventh flame, the murti behind the lens (placed directly, the
			// camera's collision probe off: the inner wall is 0.1 m behind it)
			constexpr double LensFovDeg = 52.0;
			constexpr FLens LensA1 = { { 1.3, ZOf(30.6), HallFloorY + 1.0 }, { MurtiAt.X, MurtiAt.Z, HallFloorY + 3.0 } };
			constexpr FLens LensV = { { 0.0, ZOf(35.4), HallFloorY + 1.6 }, { LampAt[Lamp::C7].X, LampAt[Lamp::C7].Z, CourtFloorY + FlameUp } };
			// the laying at the threshold: a cut to it, an ease back behind him. From the courtyard before the porch's steps, to his
			// right and behind him, as high over the porch's floor as his belt and level: he stands and bends at the left, a blade on the
			// threshold on either side of him, the diya and what he wore on his feet by the right one (LGCore/LGBareFeet.h), and through both
			// doorways Narayan whole, crown to foot, right of him on every screen from 4:3 to 20:9 (Tests/LGBareFeetTests.cpp). (The 1.0.48 shot swung round to his side and cut Narayan's
			// head off. What changes on him for the holy ground, his feet and what lies beside him, changes in this cut)
			constexpr FLens LensLay = { { 1.7, ZOf(25.5), HallFloorY + 0.95 }, { -0.25, ZOf(30.1), HallFloorY + 0.95 } };
			// where he stands for it, facing the door, and how the play lens then looks at the hall from behind him (degrees)
			constexpr FSpot LayStandAt = { 0.0, ZOf(BladesF - 0.6) };
			constexpr double LayViewPitchDeg = -8.0;
			// foes: never with one this near; and none ever past the ember's line: all the ground behind it, cliff to cliff,
			// back to the terrain's back wall
			constexpr float NoFoeWithinM = Darshan::NoFoeWithinM;
			constexpr FRect KeepOff = { -18.0, 18.0, -97.0, EmberZ };
			// the mandir's ground at dusk (the runtime's grade) from a metre before the ember on, across the courtyard
			constexpr double DuskFromF = -1.0;
			// the rewards' second life: one, and what he stands back up with
			constexpr int SecondLives = 1;
			constexpr float SecondLifeHealth = 0.30f;

			// --- A, the Mahadev sthan (x, z: the village has no axis of its own)
			// he bows on the ground at the foot of the steps, facing +x; he does not step onto the platform
			constexpr FSpot SthanBowAt = { 7.4, -1.6 };
			constexpr double SthanReachM = 1.5;
			constexpr float SthanHoldSeconds = BowHoldSeconds, SthanSettleSeconds = 6.0f;
			constexpr FRect SthanPlatform = { 8.5, 12.5, -3.8, 0.6 };
			constexpr FSpot SthanMurtiAt = { 12.0, -1.6 };
			// its lens (heights above the ground at the bow spot): outside the court's opening, over its steps, looking in
			// between the bell's posts and under the bell. (Until then it stood in the court's corner, 2.2 m from the bow spot
			// and aimed at the murti, or right beside a man who bowed as the offer came: his back at the bottom edge for the 6 s,
			// and less of him the squarer the screen.) From here his whole height, kneeling or standing, and the whole murti on
			// its base are inside the picture from every spot he can bow on, 52 degrees top to bottom on every screen
			// (LensFieldOfView), and neither hides the other. Aimed at the middle of the two (Sthan::BowLens)
			constexpr FSpot SthanLensAt = { 3.4, -2.0 };
			constexpr double SthanLensUp = 1.8;
			// what it holds: him, his feet to over his head and as wide as he kneels; the murti from its base's foot to its top
			// (above that ground: the platform 0.43 up, the base 0.5, the lingam 1.15; Scripts/build_mandir.py sthan())
			constexpr double BowArinTop = 1.95, BowArinHalfWide = 0.35;
			constexpr FRect SthanShrineBase = { 11.35, 12.65, -2.45, -0.75 };
			constexpr double SthanShrineFoot = 0.43, SthanShrineTop = 0.43 + 0.5 + 1.15;
			constexpr float SthanLensInSeconds = 1.2f, SthanLensOutSeconds = 0.8f;
			// (an ease keeps this much of him in the picture, waist to chest, kneeling or standing, and never comes nearer to him)
			constexpr double BowWaistUp = 0.8, BowChestUp = 1.15, BowEaseClearM = 0.6;
			constexpr double SthanGroundY = 0.25;
			// foes cannot enter: pass 3, the whole court and its wall, not only the platform (no hits, no blood)
			constexpr FRect SthanKeepOff = { 4.2, 14.2, -4.6, 2.1 };

			// --- pass 3 (the sthan a played place of its own, the mandir's courtyard alive): the courts' life,
			// played by LGCore/LGCourt.h
			// A's court: a low stone wall round the platform (inner faces on this rectangle), paved, its one opening on the lane
			// side square on the sthan's axis. Between the fourth house (its wall at z 2.15) and the gate fence (z -5)
			constexpr FRect SthanCourt = { 4.8, 13.6, -4.0, 1.5 };
			constexpr double SthanCourtWallUp = 0.9, SthanCourtWallThick = 0.4;
			// (Court::FSthanCourt::HandsFree): how far round the court his blades stay put away: the bell is rung from the
			// lane's side of the opening, SthanBellReachM from it
			constexpr double SthanYardRound = 1.6;
			// he goes down on his knees in this long, the sthan's bow, the hall's laying and Mahadev's court alike (the
			// kneel's clip is a held pose with no way down in it: it came in over 0.06 s, standing in one frame and kneeling two on)
			constexpr float KneelEaseSeconds = 0.8f;
			constexpr double SthanOpeningZ0 = -2.6, SthanOpeningZ1 = -0.6;
			constexpr double SthanFloorY = 0.32;       // the paving's top (the lane at 0.04: one low step in at the opening)
			// its bell, hung in the opening from a beam on two posts set on the wall's ends (heights above the paving). Rung with
			// the interact button from the ground, as the mandir's bell is: a reach, the strike StrikeAt into it
			constexpr FSpot SthanBellAt = { 5.0, -1.6 };
			constexpr double SthanBellMouthUp = 2.15, SthanPullUp = 1.95;
			constexpr double SthanBellReachM = 1.4, SthanBellDropM = 1.8;
			// Nandi, on the platform at the top of the steps, on the axis, facing the murti (+x); low enough that the bow's lens
			// sees the murti's base over his back
			constexpr FSpot NandiAt = { 9.1, -1.6 };
			constexpr double NandiTall = 0.62, NandiLong = 1.0;
			constexpr double PlatformTopY = 0.75, SthanPedestalUp = 0.5; // the murti's base: platform top to its top
			// the cow, tethered along the court's north wall, facing the lane (-x); fed at her head (gau seva): a short act he
			// stands for, a small heal at its end, then she rests a while. (moved 0.9 m east and 0.4 m to the wall, her
			// head out of the bell's reach and 1.3 m from its post: fed from beside the post, the camera's arm swung through
			// it into his head on the turn to the bow, and her body filled the frame behind him on the way)
			constexpr FSpot CowAt = { 7.4, 0.95 };
			constexpr FSpot CowHeadAt = { 6.35, 0.95 };
			constexpr double CowLong = 2.1, CowWide = 0.75;
			constexpr double CowFeedReachM = 1.4, CowFeedDropM = 1.9;
			constexpr float CowFeedSeconds = 2.6f;
			constexpr float CowHealFraction = 0.15f;   // of his whole health
			constexpr float CowRestSeconds = 60.f;
			constexpr double CowLooksWithinM = 5.0;    // she turns her head to him
			// her turn toward him (Court::CowTurnStep, her body about her pivot): at most CowTurnMaxDeg, a critically damped ease
			// of CowTurnEase a second; while she eats back to straight at CowEatTurnEase (under 2 degrees by the end of her eat
			// clip's 0.5 s bow), so her muzzle comes down in her trough, which the build places under it as the clip lowers it
			// straight ahead
			constexpr float CowTurnMaxDeg = 25.f;
			constexpr float CowTurnEase = 3.f, CowEatTurnEase = 9.f;
			// the feed's own lens (after play-3: the play lens behind him over the lane wall framed the wall and the
			// log house, her not at all: sthan_03_cow). Two fixed points in the open over the court (Y above its
			// floor), the one taken by where he stands when he holds out the roti: west of FeedLensSplitX (the way in
			// from the opening, the walk's spot) the front lens over the paving 1.5 m off the south wall, him
			// three-quarter and her side; along her flank the behind lens (first over the platform's front south of her
			// rump line; moved, below), unless he stands within FeedLensLineClearM (his capsule's radius) of its line
			// to her head: then the front lens. (with her turn held at 0 while she eats, the old behind lens at (9.5,
			// 0.1, 3.0) saw her head only through her own body; from no one point east of her is her head clear of both
			// her body and him from every spot on her flank, short of a crane 55 degrees and more down on them.) Aimed
			// at the middle of the frame points (his head's top and his feet where he stands; her muzzle up and down at
			// the trough, her head, her withers), framed 52 degrees top to bottom in 16:9 and 9:16 alike
			// (LensFieldOfView). Tests/LGCourtTests.cpp walks every spot she can be fed from, in both shapes. (her
			// muzzle measured, CowEatMuzzle* below: down in the eat clip it is 0.5 m behind her nose, a quarter metre
			// before her chest, and from (9.7, -0.9, 3.2) the line to it ran 0.061 m into her torso. The behind lens is
			// moved south and down, to over the platform's south-east, 1.5 m off the murti's side and off the south
			// wall's coping: the nearest point in the open from which that line passes her torso by 0.10 m and more
			// (0.111). It sees her from 45 degrees off her tail, so more of her flank lies in its line: there the front
			// lens; and where he would stand in the front lens's line too, at her shoulder, no fixed lens sees her head
			// past him and the play lens stays, Court::FSthanCourt::FeedLensHidden. No point in the open over the court
			// gives 0.10 m with neither: Tests/LGCourtTests.cpp counts each kind of spot)
			constexpr FPoint FeedLensFront = { 8.2, -3.0, 2.1 };
			constexpr FPoint FeedLensBehind = { 11.0, -3.8, 2.5 };
			constexpr double FeedLensSplitX = CowHeadAt.X - 0.25;
			constexpr double FeedLensLineClearM = 0.38;
			constexpr double FeedArinTop = 1.95, FeedArinFoot = 0.05;  // his capsule stands 1.92 m
			// her muzzle as it was measured on her deformed mesh (sthan/prep_cow.py, written to the design notes:
			// muzzle_behind_nose_m, muzzle_up_m, idle_muzzle_up_m; play-4): down in the eat clip it is 0.506 m behind
			// her rest nose (CowHeadAt; a bowed neck swings it back toward her chest) and 0.415 m up, at her idle 0.808
			// m up. (the points here were guesses, the eat one 0.2 m behind her nose; with the measured one the old
			// behind lens's line to it ran 0.061 m into her torso.) Tests/LGCourtTests.cpp fails if these and cow.json
			// differ by more than 0.05 m
			constexpr double CowEatMuzzleBehindNoseM = 0.506, CowEatMuzzleUp = 0.415, CowIdleMuzzleUp = 0.808;
			constexpr int NumFeedFrameCow = 4;
			constexpr FPoint FeedFrameCow[NumFeedFrameCow] = {
				{ CowHeadAt.X + 0.04, CowHeadAt.Z, CowIdleMuzzleUp },  // her muzzle at her idle (its vertices are her face's front 0.08 m)
				{ CowHeadAt.X + CowEatMuzzleBehindNoseM, CowHeadAt.Z, CowEatMuzzleUp },  // down at the trough in the eat clip
				{ CowHeadAt.X + 0.1, CowHeadAt.Z, 1.2 },   // her head's top
				{ CowHeadAt.X + 0.65, CowHeadAt.Z, 1.33 }, // her withers, the hump
			};
			constexpr int NumFeedFrame = 2 + NumFeedFrameCow;   // his head's top and his feet, then hers
			constexpr float FeedLensBlendSeconds = 0.5f;        // in and out: the feed is CowFeedSeconds long

			// B's courtyard
			// two lines of small bells strung across it between the lamp pillars (L1-R1, L2-R2), their mouths low enough to
			// brush his head: crossing a line on the run rings the bells nearest the crossing. No button
			struct FLine { FSpot A, B; };
			constexpr int NumChimeLines = 2;
			constexpr FLine ChimeLine[NumChimeLines] = {
				{ { -6.6, ZOf(5.5) }, { 6.6, ZOf(5.5) } },
				{ { -5.6, ZOf(12.5) }, { 5.6, ZOf(12.5) } } };
			constexpr double ChimeSpacingM = 0.7;
			constexpr double ChimeMouthUp = 1.9, ChimeRopeUp = 2.35; // above the courtyard floor
			constexpr double ChimeRingAlongM = 0.9;  // bells this near the crossing, along the line, ring
			constexpr float ChimeRestSeconds = 0.5f; // a bell rings again only after this
			constexpr float ChimeSwingSeconds = 2.5f;
			constexpr float ChimeMinSpeed = 1.0f;    // m/s: walking through rings them too; standing on the line does not
			// the tulsi platform on the axis between the two lines, and the well on the right side between R1 and R2
			constexpr FSpot TulsiAt = { 0.0, ZOf(9.0) };
			constexpr double TulsiSide = 1.2, TulsiUp = 0.9;
			constexpr FSpot WellAt = { 7.4, ZOf(9.0) };
			constexpr double WellRadius = 1.0;
			// the diyas round the tulsi's top: dark until he carries the fire past them (within DiyaCatchM, no button)
			constexpr int NumTulsiDiyas = 8;
			constexpr double TulsiDiyaRadius = 0.5, DiyaCatchM = 1.0;
			// every lit diya leans out of his way as he passes (within DiyaWakeM, moving) and flares with the bell
			constexpr double DiyaWakeM = 1.2;
			constexpr float DiyaWakeFall = 2.0f, DiyaFlareFall = 1.0f; // per second
			// the way on (no cut): once he has his blades back a gate in the east wall opens, and pairs of diyas light one by one
			// from the hall's steps to it; through it and past the exit line outside, Chapter One goes on into Chapter Two
			constexpr double ExitF = 17.5, ExitHalfF = 1.0;  // the gate in the east wall (x Court.X1)
			constexpr double ExitLineX = 13.8;
			constexpr FRect ExitPast = { ExitLineX, ExitLineX + 6.0, ZOf(ExitF + 2.5), ZOf(ExitF - 2.5) };
			constexpr FSpot PathFrom = { 2.5, ZOf(24.0) }, PathTurn = { 2.5, ZOf(ExitF) }, PathTo = { 13.4, ZOf(ExitF) }; // inside R3, then east
			constexpr double PathSpacingM = 2.2, PathHalfWide = 0.9;
			constexpr float PathLightEvery = 0.3f;   // seconds between pairs, from the bow's end
			constexpr float ExitOpenSeconds = 2.0f;

			static_assert(SthanCourt.X0 > 2.02 + 1.0 && SthanCourt.Z1 + SthanCourtWallThick < 2.15 && SthanCourt.Z0 - SthanCourtWallThick >= -4.45 && SthanCourt.Z0 < SthanPlatform.Z0, "the court stands clear of the lane, the fourth house and the gate fence (z -4.45 to -5.55), round the platform");
			static_assert(SthanKeepOff.X0 < SthanCourt.X0 - SthanCourtWallThick && SthanKeepOff.X1 > SthanCourt.X1 + SthanCourtWallThick && SthanKeepOff.Z0 < SthanCourt.Z0 - SthanCourtWallThick && SthanKeepOff.Z1 > SthanCourt.Z1 + SthanCourtWallThick, "no foe stands inside the court or on its wall");
			static_assert(SthanOpeningZ0 < SthanBowAt.Z && SthanBowAt.Z < SthanOpeningZ1, "the opening is square on the sthan's axis");
			static_assert(ExitF - ExitHalfF > FOf(LampAt[Lamp::R2].Z) + PillarSide && ExitF + ExitHalfF < FOf(LampAt[Lamp::R3].Z), "the east gate opens between the second and third lamp lines");

			static_assert(StandAt.Z == Darshan::EmberSpotZ, "the fire is taken where he stands at the ember today");
			static_assert(FireOutF < -FireReachM, "the wind does not take the flame where it can be taken");
			static_assert(GateInsideF > 0.0 && GateInsideF < FOf(LampAt[Lamp::L1].Z) - LampDropM, "the gate's inside line is past the ember and short of every lamp's reach");
			static_assert(PorchFrontF < FOf(BellAt.Z) && PorchFrontF > FOf(BellAt.Z) - BellReachM, "the bell hangs over the porch, and its reach alone would take in courtyard floor");
			static_assert(LampDropM > LampReachM && BellDropM > BellReachM, "a reach is dropped only from outside the tap's own reach");
			static_assert(StrikeAt < ReachSeconds, "the strike lands inside the reach");
			static_assert(BladesF < DoorF && DoorF < BowF && BowF + BowReachM < StopF && StopF < InnerWallF && InnerWallF < MurtiF, "the threshold, the door, the bow stone, the line he never passes, the inner wall, the murti: in that order up the axis");
			static_assert(HoldToSkip < BowHoldSeconds, "the skip is a shorter hold than the bow");
			static_assert(PropsAt > KneelAt && PropsAt + LayDownSeconds < LaySeconds, "he bends, then the blades leave his hands, and they lie before he rises");
		}

		// ---- what happens: plain events for the Unreal side and the usage events to listen to (no strings on the way)
		enum class EEvent : uint8_t
		{
			None,
			FireTaken,      // the diya lit from the ember: weapons sheathed from here
			FireOut,        // the wind took the flame, carried below the ember (before the bell he may take it again)
			LampCaught,     // a flame caught (Index: the lamp)
			Dropped,        // a reach or the laying dropped, or a laying undone outside the gate: the blades still his
			                // (Index: the lamp; -1 the bell or the blades)
			BellRung,       // a strike landed (every strike)
			DoorsStarted,   // the leaves begin to open (once)
			DoorsOpen,      // fully back against the wall (once)
			BladesLaid,     // the blades and the diya on the threshold: the hall is open to him
			BowBegun,       // the hold complete: he bows, lens A1
			BowDone,        // the settle over (its time, a skip or a foe)
			VoiceBegun,     // the voice line, lens V
			Skipped,        // the settle or the voice line skipped by a hold
			RewardsGranted, // once in a save: full health, a checkpoint, the second life, the road to Chapter Two
			BladesTaken,    // on the way out: weapons allowed again
			SthanBowBegun, SthanBowDone, SthanSkipped,
			SthanRewardsGranted, // once in a save: full health, a checkpoint
			// pass 3, the courts' life (LGCore/LGCourt.h)
			SthanBellRung,  // the sthan's bell struck (every strike)
			CowFeedBegun,   // he holds out the roti to the cow
			CowFed,         // she has eaten: the small heal
			CowFeedDropped, // a foe came near or he walked off: no heal
			ChimeRung,      // a small bell rang as he passed (Index: the bell)
			DiyaCaught,     // a tulsi diya caught from the fire he carries (Index: the diya)
			ExitOpening,    // the east gate begins to open, the path's diyas lit
			ExitReached     // he walked out on the road east: Chapter One goes on
		};
		constexpr int EventCount = 27;
		static_assert(static_cast<int>(EEvent::ExitReached) + 1 == EventCount, "EventCount follows EEvent");
		struct FEvent { EEvent Kind = EEvent::None; int Index = -1; };
		// a short key for the usage events and the log (a-z, 0-9 and _, 24 at most, a letter first); never on a tick's path
		const char* EventName(EEvent E);
		// a small fixed queue: Push while stepping, Pop from the listener every frame. Nothing is allocated. Full, the oldest
		// gives way and Lost counts it (a listener that reads each frame never sees one: a scene's whole run is under Capacity)
		struct FEvents
		{
			static constexpr int Capacity = 24;
			FEvent Q[Capacity];
			int First = 0, Count = 0, Lost = 0;
			void Push(EEvent Kind, int Index = -1);
			bool Pop(FEvent& Out);
		};

		// what a place gives when its bow is done
		struct FRewards { bool bFullHealth = false, bCheckpoint = false; int SecondLives = 0; bool bRoadToChapterTwo = false; };
		constexpr FRewards MandirRewards = { true, true, Plan::SecondLives, true };
		constexpr FRewards SthanRewards = { true, true, 0, false };
		// the second life, on his first death in the next chapter: true once (he stands back up with SecondLifeHealth of his
		// health), then never
		inline bool UseSecondLife(int& Left) { if (Left <= 0) return false; --Left; return true; }

		// the lens a state wants; Play is the camera rig's own. Pranam: the laying at the threshold (Plan::LensLay). Feed: the
		// sthan's cow eating (its points from where he stood: Court::FSthanCourt::FeedLens)
		enum class ELens : uint8_t { Play, Pranam, A1, V, Sthan, Feed };
		// is the moving light at the murti's face (Plan::FaceLightAt) and not at the newest flame: F his place up the axis.
		// From the door in, through the bow; not in lens V, which looks back at the seventh flame and has its glow
		inline bool FaceLit(double F, float DoorsOpen, ELens L) { return DoorsOpen > 0.f && F > Plan::DoorF && L != ELens::V; }
		// the words said in here stand at the lower edge, as in every scene; in lens V, where his bowed head is there (it was
		// under them), at the top, over the porch's dark ceiling
		inline bool WordsAtTop(ELens L) { return L == ELens::V; }
		// its points: false for Play and Feed. SthanGroundY: the lane's ground at the sthan (JS y)
		bool LensPoints(ELens L, FLens& Out, double SthanGroundY = Plan::SthanGroundY);
		// the field of view (degrees, as a camera takes it) that shows VerticalDeg top to bottom on any screen. The engine
		// reads a camera's FieldOfView as horizontal at the camera's own AspectRatio (16:9 unless set) and, under the
		// project's AspectRatio_MaintainYFOV (UE 5.8 BaseEngine.ini [/Script/Engine.LocalPlayer]), keeps the vertical that
		// gives: tan(v/2) = tan(h/2) / CameraAspect (CameraStackTypes.cpp), whatever the viewport's shape. So h =
		// 2 atan(tan(v/2) CameraAspect): 81.86 for 52 degrees, in 16:9 and in 9:16 alike
		inline double LensFieldOfView(double VerticalDeg, double CameraAspect = 16.0 / 9.0)
		{
			constexpr double Deg = 3.14159265358979323846 / 180.0;
			return 2.0 * std::atan(std::tan(VerticalDeg * Deg / 2.0) * CameraAspect) / Deg;
		}
		// the vertical field a camera shows under that rule: the inverse
		inline double LensVerticalDeg(double FieldOfViewDeg, double CameraAspect = 16.0 / 9.0)
		{
			constexpr double Deg = 3.14159265358979323846 / 180.0;
			return CameraAspect > 0.0 ? 2.0 * std::atan(std::tan(FieldOfViewDeg * Deg / 2.0) / CameraAspect) / Deg : FieldOfViewDeg;
		}
		// a lens at At aimed at the middle of what it is to hold: the centre of Pts' spread across (round from +z toward +x)
		// and up and down, as seen from At (the aim point as far off as the first of them)
		inline FLens AimedAtMiddle(const FPoint& At, const FPoint* Pts, int Count)
		{
			constexpr double Pi = 3.14159265358979323846;
			double Az0 = 0.0, AzLo = 0.0, AzHi = 0.0, ElLo = 0.0, ElHi = 0.0;
			for (int I = 0; I < Count; ++I)
			{
				const double Dx = Pts[I].X - At.X, Dz = Pts[I].Z - At.Z;
				const double A = I == 0 ? std::atan2(Dx, Dz) : Az0 + std::remainder(std::atan2(Dx, Dz) - Az0, 2.0 * Pi);
				const double E = std::atan2(Pts[I].Y - At.Y, std::hypot(Dx, Dz));
				if (I == 0) Az0 = AzLo = AzHi = A, ElLo = ElHi = E;
				AzLo = std::fmin(AzLo, A);
				AzHi = std::fmax(AzHi, A);
				ElLo = std::fmin(ElLo, E);
				ElHi = std::fmax(ElHi, E);
			}
			const double Az = (AzLo + AzHi) / 2.0, El = (ElLo + ElHi) / 2.0, D = Count > 0 ? std::hypot(Pts[0].X - At.X, Pts[0].Z - At.Z) : 1.0;
			FLens L;
			L.At = At;
			L.Aim = { At.X + std::sin(Az) * std::cos(El) * D, At.Z + std::cos(Az) * std::cos(El) * D, At.Y + std::sin(El) * D };
			return L;
		}

		// ---- B, the Vishnu mandir
		// what the save keeps of it, in order
		enum class EStage : uint8_t
		{
			Idle,        // the fire not in his hand: not taken yet, or taken by the wind (the lamps he lit stay lit)
			Carrying,    // the diya in his left hand, weapons sheathed; the lamps as the mask says
			BellRung,    // all seven lit and the bell struck: the doors open
			BladesLaid,  // blades and diya on the threshold, the hall open to him; not yet bowed
			Complete,    // bowed, answered, the rewards given; the blades still on the threshold
			BladesTaken  // he walked back out with them: the scene is over, the lamps stay lit
		};
		constexpr int StageCount = 6;
		static_assert(static_cast<int>(EStage::BladesTaken) + 1 == StageCount, "StageCount follows EStage");
		const char* StageName(EStage S);
		// what he is doing this frame (never saved: a quit in the middle of one comes back before it)
		enum class EAct : uint8_t { None, LampReach, BellReach, Laying, BowSettle, Voice };
		// what one interact button would do where he stands (Bow is a hold, the others a tap)
		enum class EOffer : uint8_t { None, Fire, Lamp, Bell, Blades, Bow };
		struct FOffer { EOffer Kind = EOffer::None; int Index = -1; };
		// where an offer's mark is drawn (JS metres, y as it stands in the level): the ember, the lamp's bowl, the bell's
		// pull ring, the blades' place on the threshold floor, the bow stone. Never the murti
		FPoint PromptAnchor(EOffer O, int Index = -1);
		// each lamp's flame (its centre)
		FPoint FlameAt(int Index);

		// Where the line that says what to do next stands: never over a murti. Its own place is the picture's upper left; while a
		// murti is there it goes low, over the USE button it names (a phone) or where a prompt stands; with a murti there too it is
		// not drawn. Back up only once the upper left has been clear for BackSeconds, so a turn of the head does not throw it
		// to and fro. ("Bow on the stone" was hidden for as long as Vishnu stood in the upper left: found)
		enum class ELineAt : uint8_t { Top, OverUse, Low, Nowhere };
		struct FLinePlace
		{
			static constexpr float BackSeconds = 1.2f;
			// (His: a god's figure is in that part of the picture.) Bit by bit: he is in the upper left; the USE button is drawn with room
			// over it, he is there; a prompt stands low already, he is there
			struct FSeen { bool bTopHis = false, bUse = false, bUseHis = false, bLowTaken = false, bLowHis = false; };
			ELineAt At = ELineAt::Top;
			float ClearFor = 0.f;      // seconds the upper left has been clear
			ELineAt Step(float Dt, const FSeen& S);
		};

		// the world this frame
		struct FWorld
		{
			double X = 0.0, Z = 0.0;     // Arin, JS metres
			bool bVeyrDead = false;      // Chapter One, the stage after Veyr (ELGStage::Altar)
			float NearestFoeM = 1.0e9f;  // the nearest living foe, metres (1e9: none)
			bool bHeld = false;          // a menu, the world paused, the app in the background: nothing moves
		};
		// Veyr dead and no living foe within NoFoeWithinM (at exactly 30 m it is still too near), nothing held
		bool Calm(const FWorld& W);

		// what must be saved, and all of it: a quit in the middle comes back with the same lamps lit, the doors open if the
		// bell had rung, the blades where they were. FSaved() is a save that has not been there. The diya is not saved: a
		// relaunch after the bell has it in his hand again, the fire with it, whether or not the wind had taken the flame
		struct FSaved
		{
			uint8_t Stage = 0;       // EStage
			uint8_t Lamps = 0;       // bit Lamp::L1 .. Lamp::C7
			bool bRewards = false;   // given: never again in this save
		};

		// a save from a build before the mandir that had already gone past the shrine (in this play of Chapter One
		// the ember was taken: the darshan seen or begun; or Chapter One finished) is never held at the shrine. Its scene
		// stands done (DoneBefore: the seven lit, the doors open, the blades his, the bow over) and nothing is given for it.
		// The save's mark (LGSave.h MandirVersion) is SaveVersionNow once a mandir build has written its fields; a marked
		// save, or one with any mandir field set, is the mandir's own and plays as it left it
		constexpr int SaveVersionNow = 1;
		constexpr int ChapterAfter = 2;
		bool PastItBefore(const FSaved& Saved, int MandirVersion, bool bDarshanSeen, bool bDarshanAttempted, int Reached);
		FSaved DoneBefore();

		// no foe stands inside either place: a foe found in a keep-off rectangle (Plan::KeepOff with the mandir in the map,
		// Plan::SthanKeepOff with the sthan) is put on its nearest edge, KeepOffMarginM beyond it. Out: the point
		// (unchanged, and false, when it is outside them)
		constexpr double KeepOffMarginM = 0.3;
		bool KeepFoeOff(double X, double Z, bool bMandir, bool bSthan, double& OutX, double& OutZ);
		// before the scene (Veyr's fight and all before it) Arin too stays this side of the ember's line (KeepOff's near
		// edge): z as it is, or that line
		double BeforeTheScene(double Z);
		// whether that line holds him at a stage of Chapter One: before the Altar only. (play-3: walked out past the
		// courtyard's exit line he is in Complete, 17.5 m beyond the ember's line, and was put back on it every frame, into
		// the east cliff's mesh at UE (3300, 1383, 391): "stuck and failed to move", the walk aborted. Complete's own film
		// has its own camera and needs him nowhere)
		constexpr bool HeldBeforeTheScene(Flow::EStage S) { return S < Flow::EStage::Altar; }

		struct FScene
		{
			EStage Stage = EStage::Idle;
			uint8_t Lit = 0;         // the lamps lit (FSaved::Lamps)
			bool bRewards = false;
			EAct Act = EAct::None;
			float T = 0.f;           // seconds in this act (held time does not count)
			int Reaching = -1;       // LampReach: the lamp
			bool bStruck = false;    // BellReach: this reach's strike has landed
			float LampT[NumLamps] = {}; // seconds since each flame caught, up to LampRiseSeconds
			float DoorT = -1.f;      // seconds since the first strike, up to DoorsOpenAt; -1: never rung
			bool bFireOut = false;   // the wind took the flame after the bell had rung: he goes on without the diya (not saved)
			float HoldT = 0.f;       // the bow's hold, or the skip's
			bool bHolding = false;
			bool bSkipPress = false; // this press began inside the settle or the voice line (the bow's own hold never skips)
			// the voice line's length: the Unreal side sets the take's own before the bow (0: no line, straight to the rewards)
			float VoiceSeconds = Plan::VoiceSeconds;
			FEvents Events;

			// -- taps: each true when it was taken (CanX says so beforehand; a mark is drawn only where CanX holds)
			// the game's own E at the ember: he carries the fire from here (again, if the wind took it before the bell)
			bool CanTakeFire(const FWorld& W) const;
			bool TakeFire(const FWorld& W);
			// a lamp: he carries the fire, it is dark, he is within LampReachM of its pillar, no other reach is playing
			bool CanTapLamp(int Index, const FWorld& W) const;
			bool TapLamp(int Index, const FWorld& W);
			// the bell: no mark until all seven are lit; tapped from the porch floor; its first strike opens the doors, and
			// from that strike it takes no tap (E on the porch while the doors opened rang it again)
			bool BellMarked() const { return Lit == AllLamps; }
			bool BellStruck() const { return DoorT >= 0.f; }
			bool CanTapBell(const FWorld& W) const;
			bool TapBell(const FWorld& W);
			// the blades laid at the threshold, once the doors are fully open: from within BladesReachM of their place, or from
			// anywhere on the porch the bell is rung from (the porch floor within BellReachM of the bell)
			bool CanLayBlades(const FWorld& W) const;
			bool LayBlades(const FWorld& W);
			// the bow: the blades laid, on the bow stone. A hold, not a tap
			bool BowOffered(const FWorld& W) const;
			// one interact button: what it would do here (the bell and the blades are never offered together: the bell
			// before its first strike, the blades once the doors stand open), and doing it. Tap is false for Bow (that is Hold)
			FOffer Offer(const FWorld& W) const;
			bool Tap(const FWorld& W);
			// the hold button down or up: the bow (BowHoldSeconds on the stone, letting go starts it again), then the skip
			// (HoldToSkip in the settle or the voice line, from a press made inside them)
			void Hold(bool bDown);
			// one frame (real seconds)
			void Step(float Dt, const FWorld& W);

			// -- what the Unreal side reads
			bool LampLit(int Index) const { return Index >= 0 && Index < NumLamps && (Lit & (1u << Index)) != 0; }
			int LitCount() const;
			// a lamp's own level, 0 dark to 1: it rises over LampRiseSeconds from the catch (a restored lamp is at 1)
			float LampLevel(int Index) const;
			// the door leaves, 0 shut to 1 fully back against the wall
			float DoorsOpen() const;
			bool DoorsFullyOpen() const { return DoorT >= Plan::DoorsOpenAt; }
			// the diya in his left hand, alight: from the ember until it is set down with the blades, or until the wind takes
			// the flame (carried below FireOutF: before the bell he is Idle again, the lamps kept; after it he goes on without)
			bool CarriesFire() const { return Stage == EStage::Carrying || (Stage == EStage::BellRung && !bFireOut); }
			bool DiyaSetDown() const { return Stage >= EStage::BladesLaid && !bFireOut; }
			// blades may be drawn: they are on him, he does not carry the fire, and either the scene has not begun or is over
			// (Idle, BladesTaken) or he stands downhill of the ember's line (the bell rung and the flame gone: sheathed inside
			// the mandir, free below it). Never in the hall
			bool WeaponsAllowed(const FWorld& W) const;
			// the blades lie on the threshold (from PropsAt into the laying until he takes them back)
			bool BladesOnFloor() const;
			// what lies there without his hands being seen to put it down: the hammer, the diya. In the laying's cut already
			bool LaidDown() const { return Act == EAct::Laying || BladesOnFloor(); }
			// he kneels: in the laying, the blades going down with him, and through the bow's settle and the voice line
			bool Kneels() const;
			// he is held in the scene (no move input): the laying, the settle, the voice line
			bool Holds() const { return Act == EAct::Laying || Act == EAct::BowSettle || Act == EAct::Voice; }
			bool Complete() const { return Stage >= EStage::Complete; }
			ELens Lens() const;
			// the hold's fill, 0..1: the bow's while it is offered, the skip's in the settle and the voice line
			float BowFill() const;
			float SkipFill() const;
			// how far up the axis he may stand (f): the door's line until the blades are laid and again once he has taken
			// them back (he is never in the hall armed), the stop line in between
			double FarthestF() const;
			// he does not leave his blades behind: while they lie on the threshold he is held inside the gate (f no less than
			// GateInsideF). Found outside it all the same, Step gives them back to him
			bool KeptInsideGate() const { return BladesOnFloor(); }
			// a wanted z held to those lines (walls and jambs are the level's own)
			double ConfineZ(double Z) const;

			// -- the save
			FSaved Save() const;
			// from a save: lit lamps at their full level, the doors fully open if the bell had rung, the diya his again, no
			// act, no event. A save that cannot be (rewards with an early stage, a late stage with none, the bell rung with a
			// lamp dark) is settled so the rewards are neither lost nor given twice
			void Restore(const FSaved& S);

		private:
			void EndAct();
			void AdvanceDoors(float Dt);
			void Grant();
		};

		// ---- A, the Mahadev sthan
		namespace Sthan
		{
			struct FWorld
			{
				double X = 0.0, Z = 0.0;                        // Arin, JS metres
				Flow::EStage Stage = Flow::EStage::Arrival;    // Chapter One's stage
				float NearestFoeM = 1.0e9f;
				bool bHeld = false;
				// the bow is offered once the court's bell has rung in this visit (LGCore/LGCourt.h); true where the
				// court has no bell
				bool bBellRung = true;
			};
			// the court is clear and the climb not yet begun: Gate or Ascent (the boss stage ends it), no living foe within
			// NoFoeWithinM
			bool Calm(const FWorld& W);
			// where the bow's prompt is drawn: the bow spot on the ground, never the murti
			FPoint PromptAnchor(double GroundY = Plan::SthanGroundY);
			// the lens of the bow for a man whose feet are at Feet
			FLens BowLens(const FPoint& Feet, double GroundY = Plan::SthanGroundY);
			// a picture as the engine blends it: where the lens is, what it looks at, its field top to bottom
			struct FView { FLens Lens; double VerticalDeg = Plan::LensFovDeg; };
			// the ease between the play lens and the bow's keeps his body, waist to chest, in the picture all the way on a screen
			// of this shape, and never passes through him. False (the player had the lens before his face, or far round): a cut
			bool EaseKeepsHim(const FView& From, const FView& To, const FPoint& Feet, double Aspect);
			// its checkpoint is the gate's own, written only while the gate is shut (Gate). In the ascent the seal is burned
			// and "gate" would have him burn it again on a reload: there the bow heals and is kept once, and the save's
			// checkpoint stays as it was
			bool GivesCheckpoint(Flow::EStage Stage);

			struct FSaved { bool bDone = false; };

			struct FBow
			{
				bool bDone = false;      // bowed in this save: never offered again
				bool bSettling = false;  // the lens on the murti, he is held
				float T = 0.f;           // seconds of the settle
				float HoldT = 0.f;
				bool bHolding = false;
				bool bSkipPress = false;
				FEvents Events;

				// calm, not yet bowed in this save, within SthanReachM of the bow spot
				bool Offered(const FWorld& W) const;
				void Hold(bool bDown);
				void Step(float Dt, const FWorld& W);
				bool Holds() const { return bSettling; }
				bool Kneels() const { return bSettling; }
				ELens Lens() const { return bSettling ? ELens::Sthan : ELens::Play; }
				float BowFill() const;
				float SkipFill() const;
				FSaved Save() const { FSaved S; S.bDone = bDone; return S; }
				void Restore(const FSaved& S);

			private:
				void Grant();
			};
		}
	}
}
