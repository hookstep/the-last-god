// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Mahadev's open court, the rules (engine-free; Tests/LGShivaTests.cpp). The concept made a played moment: Arin leaves the Vishnu courtyard by its east gate once his
// blades are his again, a lane of diyas runs north beside the hall to a ruined court behind it, and there Mahadev sits in
// stone, twelve metres tall on a carved plinth, looking down the court at the gate. He walks up the court under the
// player's hand (a low lens lifts to the figure as he faces it), holds E at the flags before the stair: the blades are laid,
// he kneels, and the lens rises from beside him up the figure to the face and holds.
// Whole from arriving to leaving: the gate frames him from the forecourt
// on (Plan::GateLens); after the face the lens is low beside the kneeling Arin, he small at the picture's edge and Mahadev rising
// over him in the full light; Arin stands, his blades on his back again, and the lit court is his to walk in (EAct::Stay) until he
// goes out by the gate, Mahadev at his back (FDarshan::bAxis); past it the screen goes to black, and the road on is Chapter One's
// end. From the forecourt on he walks there, upright and calm, his hands empty, and none of the play's bars are up (FDarshan::Strolls).
// What does not bend: the murti never moves, speaks, fights or glows; no words are drawn over it
// (the bow's mark sits on the flags; Objective shows a line only where it is clear of him on every screen); in the bow and on
// the way out nothing of the play is on the picture at all (Bare); no foe within the court (the mandir's keep-off already
// holds all the ground behind the ember); his blades stay sheathed inside the court and lie on the flags through the kneel.
// The first morning: up the lane the chapter's overcast opens into a pale, misty morning
// (OpenAt); at the lane's end a cut to a far wide (ForeLens), the canyon gone, the figure before the mist over a dark paved court
// and he small on his way to its gate (StageAt); and over the bow the light grows and falls through the trees while the diyas
// catch row by row (FDarshan::Warm). All of it goes back with him.
// Switch: lg.ShivaCourt (1 by default from 1.0.49, see LGShivaRuntime.cpp; a level that does not load leaves the court off).
#pragma once

#include "LGCore/LGMandir.h"

#include <cstdint>
#include <utility>
#include <vector>

namespace LGCore
{
	namespace Shiva
	{
		using Mandir::FLens;
		using Mandir::FPoint;
		using Mandir::FRect;
		using Mandir::FSpot;

		namespace Plan
		{
			// f: metres past the ember along the mandir's axis (z = EmberZ - f), as LGCore::Mandir::Plan
			constexpr double ZOf(double F) { return Mandir::Plan::ZOf(F); }
			constexpr double FOf(double Z) { return Mandir::Plan::FOf(Z); }
			constexpr double WalkFloorY = Mandir::Plan::CourtFloorY; // the east walk's own level
			// the lane's paving, one low step over the walk, and the forecourt's, one down from it: over the village's land under
			// them (3.016 at the most in the lane, 2.93 behind the hall; measured at the walk's level its snow came up through both)
			constexpr double LaneFloorY = 3.02, ForeFloorY = 2.96;
			constexpr double FloorY = 3.0;   // the court's flags (the ground there reaches 2.97)
			// the lane: from the east walk's north edge (f 18.6) to the forecourt behind the hall
			constexpr double LaneX0 = 11.0, LaneX1 = 12.6;
			constexpr double WalkNorthF = Mandir::Plan::ExitF + Mandir::Plan::ExitHalfF + 0.1; // the east walk's north edge
			constexpr double ForecourtF0 = 40.0, ForecourtF1 = 42.0, ForecourtX0 = -1.0;
			// the court inside its walls
			constexpr double CourtX0 = -7.0, CourtX1 = 11.0, CourtF0 = 42.0, CourtF1 = 61.0;
			constexpr FRect Court = { CourtX0, CourtX1, ZOf(CourtF1), ZOf(CourtF0) };
			constexpr double WallThick = 0.7;
			// the gate in the front wall, on the court's axis
			constexpr double AxisX = 2.0, GateHalfX = 3.0;
			// the figure: its middle, its size (SM_Murti_Mahadev, the fifth: 12.0 tall, 10.5 wide, 8.2 deep, on its own lotus seat;
			// the seat is low, 1.7 of the 12: at 3.1 it read as a drum with him on it), on a carved plinth with a stair of a man's own
			// measure, by which he is seen to be as big as he is (three tiers of 0.6 m read as three ordinary steps, and shrank him)
			constexpr double MurtiF = 55.6;
			constexpr FSpot MurtiAt = { AxisX, ZOf(MurtiF) };
			constexpr double MurtiTall = 12.0, MurtiWide = 10.5, MurtiDeep = 8.2;
			constexpr double SeatFootHalfX = 5.0, SeatFootHalfF = 3.65;       // the lotus seat where it stands on the plinth
			constexpr int StairSteps = 9;
			constexpr double StairRise = 0.2;
			constexpr double PlinthUp = StairSteps * StairRise;               // 1.8
			constexpr double PlinthTopHalfX = 5.4, PlinthTopHalfF = 3.7;      // its top, round the seat's foot
			constexpr double PlinthHalfX = 6.6, PlinthFrontF = 50.7, PlinthBackF = 60.5;   // the slab it stands on
			constexpr double StairFootF = 49.8;                               // as near as anyone comes to him
			constexpr double MurtiBaseY = FloorY + PlinthUp;
			// measured on SM_Murti_Mahadev (murti-v5 murti.json): his eyes, of his height from the pitha's foot (9.24 m of 12; the jata
			// rises above them), and his face's front (his nose's tip 1.57 m before the pitha's middle, his lids 1.08)
			constexpr double FaceUp = 0.770;
			constexpr double FaceFrontF = MurtiF - 1.3;
			constexpr double FaceY = MurtiBaseY + FaceUp * MurtiTall;
			// the sun's light on him, degrees: 0 up the court, negative left; and its height. From the upper left and before him, as in the design film (130 and 30 there): his brow, his nose, his lips and his chest are read, his other side lies in the
			// sky's soft light, and from the held lens on that side a last patch of the sun still stands under his far eye. The serpent's hood stands at his right shoulder with its top under his chin: from this height its shadow
			// falls on the shoulder, never on the face (from 15 degrees it lay over half of it)
			constexpr double SunFromAz = -130.0, SunFromEl = 33.0;
			// the flags where he lays the blades and kneels (facing +f, the figure), and the reach of the hold: before the rangoli's near edge,
			// his front foot half a metre ahead of him still off it. Nobody kneels on a rangoli (47.6 had his foot and knee on its petals)
			constexpr double RangoliF = 48.3, RangoliR = 1.05;       // (build_shiva_court.py RANGOLI_F, RANGOLI_R)
			constexpr double BowF = 46.72;
			constexpr FSpot BowAt = { AxisX, ZOf(BowF) };
			constexpr double BowReachM = 1.4;
			constexpr double BladesAheadM = 0.6;
			// what stands before him (Scripts/blender_shiva_props.py): the two stepped lamp towers either side of the stair, up to his lap;
			// Nandi, facing him; the lingam under its dripping pot; the trishul planted at his left (the player's right)
			constexpr FSpot TowerAt[2] = { { AxisX - 5.1, ZOf(49.5) }, { AxisX + 5.1, ZOf(49.5) } };
			constexpr double TowerTall = 5.53, TowerHalf = 1.10;      // (as laid: the piece's 4.61 and 0.92 by TOWER_SIZE)
			// (he sits just within the gate, turned 16 degrees to look up at him; half his breadth and depth as he stands turned)
			constexpr FSpot NandiAt = { AxisX + 4.5, ZOf(45.8) };
			constexpr double NandiTurn = 16.0, NandiHalfX = 1.58, NandiHalfF = 2.26;
			constexpr FSpot LingamAt = { AxisX - 6.0, ZOf(46.3) };
			constexpr double LingamHalf = 0.76;
			constexpr FSpot TrishulAt = { AxisX + 8.0, ZOf(55.0) };          // (clear of the held face's picture on the widest phone)
			constexpr double TrishulTall = 11.72, TrishulHalf = 1.37;         // as high as his eyes; its three blades' half width
			// the gate's opening, and its two bells under the lintel, rung once as he first comes through
			constexpr double GateUp = 5.6;
			constexpr FSpot BellAt = { AxisX, ZOf(CourtF0) };
			constexpr double BellsX = 1.9, BellMouthUp = 4.1;

			// the darshan's times
			constexpr float HoldSeconds = Mandir::Plan::BowHoldSeconds;     // E held at the flags
			constexpr float PropsAt = Darshan::PropsAt, KneelAt = Darshan::KneelAt;
			// shot 2 (the blades leave his hands at PropsAt, a slow kneel, then the lens held 1 s on the blades on the
			// flags. The court's own laying, longer than the threshold's (Darshan::LaySeconds 2.2 s)
			constexpr float KneelDownSeconds = 2.6f;
			constexpr float BladesHoldSeconds = 1.0f;
			constexpr float LaySeconds = KneelAt + KneelDownSeconds + BladesHoldSeconds;
			constexpr float BladesShotAt = LaySeconds - BladesHoldSeconds;
			// the shots: 1 the walk up to him, 2 the laying close, 3 the bow wide and locked, 4 from beside him kneeling up to the
			// face, 5 the face held, 6 low behind the kneeling Arin, all of him over him, 7 Arin stands. Field of view in degrees as the engine takes it
			// (horizontal at 16:9)
			constexpr float BowSeconds = 7.0f;       // shot 3: the far wide, locked: he bows, the sky warms and the diyas catch
			constexpr float CreepSeconds = 2.4f;     // shot 4: low beside the kneeling Arin, all of Mahadev over him, creeping on,
			constexpr float CraneSeconds = 9.0f;     // and in one slow rise up him to the face
			constexpr float FaceSeconds = 3.0f;      // shot 5: held on the head and shoulders, no move, no words
			constexpr float BesideSeconds = 3.5f;    // shot 6: low and far behind the kneeling Arin, he small before the stair, all of Mahadev over him; locked
			// the sky and the rim warm, and the diyas catch row by row, over this from the bow's first frame
			constexpr float WarmSeconds = 7.0f;
			// the drone under the bow: this long to come up, this much of it left in the lit court, and the birds this much quieter by it
			constexpr float DroneRise = 5.0f;
			constexpr double DroneAfter = 0.6, MorningUnder = 0.7;
			// the bow's lamps, small clusters either side of his way, from him toward the lens (build_shiva_court.py AVENUE_F): where each
			// pair stands, and how warm it is when it catches
			constexpr int Rows = 7;
			constexpr double RowF[Rows] = { 46.9, 45.7, 44.5, 43.3, 40.9, 39.7, 38.5 };
			constexpr double RowAt(int R) { return (0.30 + 0.62 * R / (Rows - 1)) / 1.06; }
			constexpr double LaneOpen = 0.75;        // how far the clouds have broken by the lane's top; the rest at the cut to the forecourt
			constexpr float RiseSeconds = 3.2f;      // shot 7: from the stair, he stands, his blades his again
			constexpr float StandAt = 0.4f, StandSeconds = 2.2f;   // the kneel played back, from StandAt on
			constexpr float HoldToSkip = Darshan::HoldToSkip;
			constexpr float NoFoeWithinM = Darshan::NoFoeWithinM;
			// shot 2: a low three-quarter on him laying the blades and kneeling (from 1.4 m up his head was tucked into
			// his chest and the pelt a blob): 3.0 m off, 0.7 m up, 40 degrees off his front (his right), looking a
			// little up at him so his face reads; the aim comes down with him as he kneels (LayAimFromUp to LayAimToUp)
			constexpr double LayLensM = 3.0, LayLensUp = 0.7, LayLensOffDeg = 40.0;
			constexpr double LayAimFromUp = 1.0, LayAimToUp = 0.45;     // (down to his blades and the rangoli's rim before him)
			constexpr float LayFov = 55.f;
			// then 1 s on the blades on the flags (BladesAheadM before him): low at his left, close, looking down on them
			constexpr FLens BladesLens = { { AxisX - 1.3, ZOf(BowF + 1.5), FloorY + 0.6 }, { AxisX + 0.05, ZOf(BowF + BladesAheadM + 0.15), FloorY + 0.08 } };
			constexpr float BladesFov = 50.f;
			// the first sight of him whole, and the way up to him, and the way out again (it was a 96 degree lens from inside
			// the gate, in which nothing told how big he is): on the court's axis, low, 7 m before the gate, where the Vishnu hall
			// stands (gone while it runs: EStage::Gate). The carved gate frames all of him, Arin small in it between the lamps.
			// It takes him on the forecourt as he comes to the axis and keeps him up to the flags and the stair's foot; off it to
			// the side, the approach. Once he has bowed it has him again as he walks out (GateLensTakes)
			constexpr FLens GateLens = { { AxisX, ZOf(35.1), FloorY + 0.65 }, { AxisX, ZOf(MurtiF), FloorY + 6.0 } };
			constexpr float GateFov = 76.f;
			constexpr double GateTakesX = 2.4;                        // on the forecourt: so near the axis,
			constexpr double GateKeepsX0 = ForecourtX0, GateKeepsX1 = AxisX + 3.6;   // and between these from then on
			constexpr double GateLensHalfX = 3.2, GateLensSpread = 0.35, GateSpreadF = 44.0;   // in the court: this far either side, wider the further in, always seen through the gate
			constexpr double GateHoldF = PlinthFrontF;
			// after the bow: taken from here on, near the axis and turned to the gate; kept half a metre further in
			constexpr double OutF = 45.8, OutSlackF = 0.6, OutTurnDeg = 60.0;
			// shot 3: the wide, locked, a man's eye low, 25 m before him, he as large in it as in the design film: the figure whole under the pale sky, the
			// wall, the lit stair, both lamp towers and the trishul in it, Arin a small back at its foot between two dark bell racks. The
			// lens stands where the Vishnu hall is: the hall, the court's gate and its front wall are out of the scene while it runs and
			// through the rise (EStage::Scene)
			constexpr FLens BowLens = { { AxisX + 0.1, ZOf(30.7), FloorY + 0.9 }, { AxisX, ZOf(MurtiF), FloorY + 6.7 } };
			constexpr float BowFov = 74.f;
			// the bell racks that frame it, either side of his way: there for it alone (RacksStand)
			constexpr double RackX = 3.1, RackF = 37.3;
			// shot 4: low behind the kneeling Arin, off the axis to his left hand's side (Mahadev's right), he whole at the picture's foot and
			// all of Mahadev over him, the stair, the towers, Nandi at the right edge (CraneFrom to CraneMid, a creep); then up over him and
			// across, past the lap and the hands to the face. The lens is tilted at every moment so that the top of his hair has sky over it
			// (CraneSkyFrom to CraneSkyTo of the frame's height), so his face is in the picture from its first frame to its last
			constexpr FPoint CraneFrom = { AxisX - 2.0, ZOf(36.8), FloorY + 0.5 }, CraneMid = { AxisX - 2.05, ZOf(37.2), FloorY + 0.85 };
			// it ends as in the design film: a three-quarter from his left, away from the sun, so the light comes across his brow and
			// his cheek and the near side of his face lies in the morning's shade (from the sun's own side he was evenly lit, and flat);
			// under the face and looking up at it (the lids are cast down: level, they read as shut)
			constexpr FPoint CraneTo = { AxisX + 3.7, ZOf(44.4), FaceY - 2.74 };
			constexpr double CraneAside = 0.85;      // how far left of his axis it aims by then: he stands a little right of the picture's middle, the morning's trees and the hood at its left
			constexpr double CraneSkyFrom = 0.07, CraneSkyTo = 0.055;
			constexpr float CraneFov = 74.f;  // (it closes to the face's as it rises)
			// shot 5: the face, the lens where the rise ended
			constexpr float FaceFov = 37.f;   // the rise's own as it ends (his head whole, the jata and the moon in it with a hand of sky over them, the serpent's hood at its left: 7.5 m across), so the hold is no jump cut
			// shot 6 (the design film's own answer to how great he is): from low over the paving, more than twice as far back as he
			// bows, a little to his right: Arin kneels small before the stair, his back to it, and all of Mahadev rises over him,
			// upright and calm, the trishul whole at his side, between the two lamp towers, the pools of the lamps before it. The gate and
			// the racks are away, as in the bow. (Before, 9.6 m from him: his lap filled the picture and the towers fell over. And before
			// that over Mahadev's knee down at Arin: a view from his own side is not ours to take)
			constexpr FLens BesideLens = { { AxisX + 1.0, ZOf(36.0), FloorY + 0.35 }, { AxisX - 1.019, ZOf(55.213), FloorY + 5.526 } };
			constexpr float BesideFov = 72.f;
			// shot 7: from the stair, a man's height, Arin's face as he stands, the gate and its bells, the lamps and the evening
			// behind him; the aim goes up with his head
			constexpr FPoint RiseAt = { AxisX - 0.55, ZOf(50.3), FloorY + 1.50 };
			constexpr double RiseAimX = AxisX + 0.1, RiseAimFromUp = 0.75, RiseAimToUp = 1.30;
			constexpr float RiseFov = 56.f;
			// shot 1, the approach: inside the court off the gate's lens (its sides) and facing the figure, the play lens comes down
			// behind him (4 m back, 0.6 m up) and opens and tilts until the figure is whole in it, ApproachSky of the frame's height
			// open over the top of his hair (it was 35 degrees at a set tilt, and close by it showed only the pitha). Beside the
			// figure it tilts no further than keeps Arin himself in the frame, chest and head
			constexpr double ApproachBackM = 4.0, ApproachUpM = 0.6;
			constexpr double ApproachSky = 0.10, ApproachTiltMaxDeg = 32.0;
			constexpr double HairF = MurtiF + 0.2;       // where the top of his hair stands
			constexpr float ApproachFov = 84.f;
			// the way there, up the lane (the play lens in the 1.6 m lane sat on his shoulder in the dark): a lens over
			// the walls, behind him and high, wide enough that he is no more than a quarter of the frame Up it comes
			// tilted until the top of Mahadev's hair has WaySky of the frame's height open over it, the whole way to
			// the forecourt's cut (it looked down the lane at a set tilt, and from half way his head was out of the
			// picture), and no further than keeps Arin's feet WayFeet of it off the frame's foot. Where it cannot stand
			// all of WayBackM behind him (the courtyard's gate) it stands WayRise higher for each metre short
			constexpr double WayBackM = 8.0, WayUpM = 2.6, WayAheadM = 7.0, WayMinF = 15.5, WayRise = 1.5;
			constexpr double WaySky = 0.07, WayFeet = 0.05;
			constexpr double WayTurnDeg = 5.0;           // turned this far off the lane's line toward him, so his seat is whole at the left on a 4:3 screen too
			constexpr double WaySideM = 0.6;             // and this far right of the lane's middle, over its paving: the wall at the left took a third of the picture
			constexpr float WayFov = 80.f;
			// the forecourt: at the lane's end a cut to a locked wide, low, from out east of the lane where the canyon's
			// wall was: he small on his way along the front to the gate at the left, the bell in it, the figure whole at the right
			// against the open sky. (Before: a lens behind him down the forecourt's length, which saw a gate post and the west slope.)
			// He is on it from ForeInF, and off it back down the lane at ForeOutF (apart, so he cannot flicker between the two)
			constexpr FLens ForeLens = { { 18.0, ZOf(37.6), FloorY + 1.2 }, { 18.0 - 8.192, ZOf(37.6 + 5.736), FloorY + 1.2 + 1.8 } };   // 55 degrees left of the court's axis, 10 up
			constexpr float ForeFov = 74.f;
			constexpr double ForeInF = ForecourtF0 + 0.3, ForeOutF = ForecourtF0 - 0.5;
			// where he stands if the court's level goes while he is in it: on the east walk, out of the courtyard's gate, the road
			// on before him (the parapet closes the lane again)
			constexpr FSpot WalkSpot = { 10.6, ZOf(Mandir::Plan::ExitF) };
			// the stick under the locked lenses (degrees, 0 is up the court): up is into the picture. On the forecourt it stands
			// between the lens's own way (-55) and the ways he has there (-90 along the front, 0 in at the gate): left, up and
			// all between them take him along the front to the gate, and none back into the lane's mouth beside him
			constexpr double LaneHeadingDeg = 0.0, ForeHeadingDeg = -20.0, GateHeadingDeg = 0.0;
			constexpr double StickTurnDeg = 35.0, StickIdle = 0.2;
			// his outline from the front, metres over the pitha's foot and either side of his middle, with room to spare: where
			// nothing may be written (his mesh has no collision, so its bounds as the HUD asks for them are empty)
			struct FSlab { double HalfX, FromY, ToY; };
			constexpr FSlab Outline[] = { { 5.4, 0.0, 2.0 }, { 5.05, 2.0, 4.0 }, { 3.85, 4.0, 7.0 }, { 2.85, 7.0, 10.0 }, { 1.3, 10.0, MurtiTall } };
			// the court's end: past the gate a fade to black before Chapter One's ending takes the screen, and back up from it
			constexpr float EndFadeSeconds = 1.0f, EndHoldSeconds = 0.35f, EndRiseSeconds = 1.0f;
			// stood in the lit court this long after the bow, a line says where the way goes on. It stands GoalSeconds, as the bow's own
			// does from his first step in, and comes back every GoalEvery for one who has not found the way
			constexpr float StayLineAt = 8.0f;
			constexpr float GoalSeconds = 7.0f, GoalEvery = 45.0f;
			constexpr double ApproachRampM = 2.5;                     // past the gate, before the lens is all lifted
			// out of the Vishnu courtyard's east gate (the play lens sat on the back of his head against the gate's
			// wall): a clean wide from up the lane looking back at the gate, he comes out and turns up the lane toward it; at
			// ExitLensToF a cut to the lane's lens behind him (from f 25 it had to let him go at 19.3, where the lane's lens still stood
			// high over the gate looking down, and swooped 35 degrees in half a second as he went on)
			constexpr FLens ExitLens = { { LaneX1 - 0.3, ZOf(28.0), WalkFloorY + 2.4 }, { 10.6, ZOf(Mandir::Plan::ExitF), WalkFloorY + 1.0 } };
			constexpr float ExitFov = 70.f;
			// from the courtyard wall's own line on, through its gate; back in, the slack past it. (From x 8.0, a metre inside, it had
			// him along the wall up to 5 m beside the gate and whenever he passed before it: the lane in the picture and he not)
			constexpr double ExitLensFromX = Mandir::Plan::Court.X1, ExitLensSlack = 0.2, ExitLensToF = 22.6;
			constexpr double ApproachFloorF = CourtF0 + WallThick;    // the lens never goes back through the front wall

			static_assert(StairFootF > BowF + BowReachM + 0.7 && StairFootF < PlinthFrontF, "the flags before the stair, clear of the bow's reach");
			static_assert(PlinthBackF < CourtF1, "the plinth inside the back wall");
			static_assert(PlinthFrontF < MurtiF - PlinthTopHalfF && PlinthBackF > MurtiF + PlinthTopHalfF && SeatFootHalfF <= PlinthTopHalfF && SeatFootHalfX <= PlinthTopHalfX && MurtiWide / 2 <= PlinthTopHalfX && MurtiDeep / 2 <= PlinthTopHalfF + 0.5, "the figure on the plinth's top (the tiger's head of his pelt and the petals behind lean over its edge)");
			static_assert(AxisX - PlinthHalfX > CourtX0 && AxisX + PlinthHalfX < CourtX1, "the plinth inside the side walls");
			static_assert(OutF < BowF - 0.9, "the lens of the way out waits until he has left the place he knelt at");
			static_assert(BowF + 0.52 < RangoliF - RangoliR && BowF + BladesAheadM < RangoliF, "he kneels before the rangoli's edge, his front foot too, his blades laid at it");
			static_assert(LaneX1 > CourtX1 && LaneX0 <= CourtX1, "the lane meets the forecourt at the court's east end");
			static_assert(Mandir::Plan::KeepOff.Has(CourtX0, ZOf(CourtF1)) && Mandir::Plan::KeepOff.Has(CourtX1, ZOf(CourtF0)), "no foe in the court: the mandir's keep-off holds it");
			static_assert(BowF - ApproachBackM > ApproachFloorF, "the approach lens is inside the court at the flags");
		}

		// his own words as he first comes in at the gate: what the bow will do, as its prompt names only the bow. Before the bow, never in it: from the laying on nothing is written on the picture. They stand at the picture's
		// foot: in the gate's lens on the paving before Arin's feet, under the ring on the flags
		namespace Line
		{
			// /Game/Audio/Voice/shiva_blades_01; no take in a build: the words alone
			constexpr const char* Voice = "shiva_blades_01";
			constexpr const char* Words = "I lay my blades down at your feet.";
			constexpr float At = 0.6f;          // seconds after he comes in (the gate's bell first)
			constexpr float Seconds = 3.4f;     // the words on the picture
			constexpr double TopY = 0.915, FootY = 0.951, HalfX = 0.24;   // down the screen, and either side of its middle at the widest
			// 1.0.50, in Hindi: the face's letters stand lower in a taller line, so it begins higher: its ink from HindiInkY to FootY
			constexpr float Scale = 1.45f, PhoneScale = 1.2f, HindiPt = 11.f;   // (points on a picture 720 high, times the scales)
			constexpr double HindiTopY = 0.8995, HindiInkY = 0.905;
		}

		// Stay: bowed, the lit court his to walk in, until he goes out by the gate. Leave: past it, the screen going to black on the
		// gate's lens (EndFadeSeconds, EndHoldSeconds), he still walking; the chapter's ending has the screen then (the runtime ends it there)
		enum class EAct : uint8_t { Walk, Laying, Bow, Crane, Face, Beside, Rise, Stay, Leave, Done };
		enum class EEvent : uint8_t { None, Entered, BowBegun, BladesLaid, RowLit, CraneBegun, Skipped, BladesTaken, Done };
		const char* EventName(EEvent E);

		struct FWorld
		{
			double X = 0.0, Z = 0.0;            // Arin, JS metres
			double YawDeg = 0.0;                // the way he faces (0 up the court)
			float NearestFoeM = 1.0e9f;
			bool bHeld = false;                 // a menu, a scene: nothing is offered
			bool bOpen = false;                 // the Vishnu courtyard's east gate stands open (his blades his again)
		};

		// The stick under a locked lens. A cut asks for the new lens's heading; a stick held through it keeps the way it had, so
		// that no cut turns him round, until it is let go or turned well away (Plan::StickTurnDeg)
		struct FStickTurn
		{
			bool bWait = false;
			double YawDeg = 0.0;
			void Cut(double ToYawDeg, double StickX, double StickY);
			bool Step(double StickX, double StickY);   // true once: take YawDeg now
		private:
			double HeldX = 0.0, HeldY = 0.0;
		};

		// the way a lens looks (degrees, 0 up the court, negative left)
		double HeadingDeg(const FLens& L);
		// where the objective's line ends across the screen (0 to 1): LGHUD.cpp's Objective, 17 point from 48 units in (21 from
		// 110 on a phone) on a plate 12 units wider, on a screen 1080 units high
		double LineEnd(int Letters, double Aspect, bool bTouch);

		// inside the court's walls / on the lane or in the forecourt
		bool InCourt(double X, double Z);
		bool OnTheWay(double X, double Z);

		// what stands round him. Chapter: the village as it is. Way (from the cut onto the lane's lens): the court's own sky
		// over the canyon, its closed north end gone. Court (from the cut to the forecourt's wide): the whole canyon gone, the
		// wide paved court to the ridges, the mandir behind him. Gate (while the gate's lens has him, and in the laying): the mandir
		// gone too, an avenue of lamps up to the gate where it stands. Lit (bowed, until the chapter goes on): that, and the rows of
		// diyas down the wide court. Scene (the bow's far wide, the rise and the face): the rows, the court's gate and front wall gone,
		// whose place those lenses look through. It only ever changes at a cut of the lens
		enum class EStage : uint8_t { Chapter, Way, Court, Gate, Lit, Scene };

		struct FDarshan
		{
			EAct Act = EAct::Walk;
			float T = 0.f;          // seconds in the act
			float HoldT = 0.f;      // the bow's hold
			bool bHolding = false;
			int RowsLit = 0;        // of the bow's rows of diyas, how many have caught (EEvent::RowLit, one each)
			float SkipT = 0.f;      // the skip's hold
			bool bSkipDown = false;
			bool bFore = false;     // off the lane and on the forecourt (Plan::ForeLens has him)
			bool bAxis = false;     // Plan::GateLens has him: before the gate and up to the flags; and once he has bowed, on his way out
			bool bEntered = false;  // came through the gate (the bells rang)
			bool bBowed = false;    // bowed in this visit, his blades his again
			bool bDone = false;     // out by the gate after it: the chapter goes on
			float LineT = -1.f;     // seconds since he first came in (-1: not yet), for his words there (Line)
			bool bLineDue = false;  // his voice is to begin (the runtime plays it once and clears this)

			static constexpr int Capacity = 16;
			EEvent Q[Capacity] = {};
			int First = 0, Count = 0;
			void Push(EEvent E);
			bool Pop(EEvent& Out);

			// the bow is offered: the gate open, not yet bowed, within the reach of the flags, no foe near, nothing held
			bool Offered(const FWorld& W) const;
			// E or USE down / up at the flags; during the crane and the face hold: the skip
			void Hold(bool bDown);
			void Step(float Dt, const FWorld& W);
			// he is held in the scene: from the laying until he stands again
			bool Holds() const { return Act >= EAct::Laying && Act <= EAct::Rise; }
			// nothing of the play is on the picture: in the scene, and on his way out from the cut onto the gate's lens to the black
			bool Bare() const { return Holds() || (Act == EAct::Stay && bAxis) || Act == EAct::Leave; }
			// at Mahadev's court, from the cut onto the forecourt until the chapter goes on: he goes at a walk however far the stick is
			// pushed, upright and calm, his hands empty, and none of the play's own signs are on the picture
			bool Strolls(const FWorld& W) const;
			// from the east gate's threshold on none of the play's bars and "ready" words are up
			bool Quiet(const FWorld& W) const;
			// the screen is black and the chapter goes on (or it had already)
			void LetGo() { if (Act == EAct::Leave) { Act = EAct::Done; T = 0.f; } }
			// his words are on the picture: never in the scene, however late he came in or soon he bowed
			bool LineShows() const { return LineT >= Line::At && LineT < Line::At + Line::Seconds && Act == EAct::Walk; }
			bool Kneels() const { return (Act == EAct::Laying && T >= Plan::KneelAt) || (Act >= EAct::Bow && Act <= EAct::Beside); }
			// how much of the kneel is left as he stands (1 kneeling, 0 on his feet); under 0: he is not standing up
			float KneelLeft() const;
			bool BladesDown() const { return (Act == EAct::Laying && T >= Plan::PropsAt) || (Act >= EAct::Bow && Act <= EAct::Beside); }
			// his blades sheathed: anywhere in the court, and wherever he strolls before it (and in the scene, and on his way out)
			bool Sheathed(const FWorld& W) const { return Holds() || bBowed || InCourt(W.X, W.Z) || Strolls(W); }
			// the skip is offered from the bow until he stands (the laying is short and is the player's own act)
			bool OnCrane() const { return Act >= EAct::Bow && Act <= EAct::Beside; }
			// the pair of bell racks before the far wide stands for it alone: the rise goes up where they stood, and by the gate, which is
			// gone for it, they would stand in the forecourt he has just come along
			bool RacksStand() const { return Act == EAct::Bow; }
			// how near the lens has come to his face, 0 to 1: up the rise and through the hold; 0 again at the cut from it
			float Near() const;
			// 0 to 1 over WarmSeconds from the bow's first frame, and 1 from there on (a skip too)
			float Warm() const;
			float BowFill() const;
			float SkipFill() const;
			// the scene's lens now and its field of view (false: not in the scene): shots 2 to 7
			bool Lens(FLens& Out, float* OutFov = nullptr) const;
		private:
			void Stand();
		};

		EStage StageAt(const FDarshan& D, const FWorld& W);
		// a phone's buttons: from the cut to the forecourt's wide until the chapter goes on only USE and pause stand (with the stick and
		// RUN, which are no buttons of these layouts). The others would lie on Mahadev, and there is nothing to strike or dodge before him.
		// Action is the button's own name in LGTouch.cpp, Simple's ("Pull") or Classic's ("IA_Pull"); both layouts ask here
		bool TouchShows(const FDarshan& D, const FWorld& W, const char* Action);
		// how far the clouds have broken: 0 the chapter's overcast (the lane's foot and before it), 1 the morning (the court)
		float OpenAt(const FDarshan& D, const FWorld& W);
		// what is heard of the place, each 0 to 1 of its own loudness. The morning (air in the leaves, a few birds) comes with the light
		// up the lane and stands back a little while the drone is there; the drone (a tanpura) comes up under the bow and stays,
		// softer, while the lit court is his. Both are gone when the screen is black
		struct FHeard { float Morning = 0.f, Drone = 0.f; };
		FHeard HeardAt(const FDarshan& D, const FWorld& W);

		// the rise at T seconds into it (the creep, then eased in and out): the lens's point and aim, and its field of view
		FLens CraneAt(float T, float* OutFov = nullptr);
		// shot 7's lens on him standing up (the aim goes up with his head)
		FLens RiseLens(float T);
		// shot 2's lens on him laying the blades at the flags, T seconds into the laying (the aim follows him down)
		FLens LayLens(float T = 0.f);
		// the gate's lens takes him, or keeps him (bWas). Before the bow: on the forecourt as he comes to the axis, and up the court
		// to the stair's foot, as wide as he is seen through the gate; off it at the sides it takes him again half a metre further
		// in, so it never flickers at its edge. After it: once he has turned to the gate and set out for it
		bool GateLensTakes(double X, double Z, bool bWas);
		bool GateLensTakesOut(double X, double Z, double YawDeg, bool bWas);
		// the east gate's wide holds him: through the Vishnu courtyard's east gate and the first steps up the lane, never in the
		// courtyard itself (bWas: it had him the frame before)
		bool ExitLensHolds(double X, double Z, bool bWas = false);
		// a camera occluder: a box (JS metres, min/max) is in the way of the lens at Cam looking at Target, or the lens is in
		// it. Trees on the village side are hidden for the lens while this holds (never the court's own pieces)
		struct FBox { FPoint Min, Max; };
		bool Occludes(const FBox& B, const FPoint& Cam, const FPoint& Target, double Pad = 0.4);
		// a mesh that may be hidden from the lens when it is in the way (trees, firs, bushes: soft, the village's own)
		bool SoftOccluder(const char* MeshName);
		// the approach: how much of the lifted lens (0..1) for Arin at (X, Z) facing YawDeg (Unreal yaw: 0 is +f)
		float ApproachWeight(double X, double Z, double YawDeg);
		// the lifted lens for Arin's feet at (X, FeetY, Z) facing YawDeg: behind him, low, looking at the figure's chest
		FLens ApproachLens(double X, double FeetY, double Z, double YawDeg);
		// the lane's lens, behind him up its length, and its weight (1 on the way; the forecourt's is ForeLens, locked)
		float WayWeight(double X, double Z);
		FLens WayLens(double X, double FeetY, double Z);
		// the Vishnu hall's far line (LGCore::Mandir::FScene::ConfineZ) binds before the hall only: on the lane and in the
		// court behind it he is free of it
		bool HallLineBinds(double X, double Z);
		// the road east: with the court in the map it runs through the court, so walking out of the courtyard is not the end
		inline bool ExitEndsChapter(bool bCourt) { return !bCourt; }
		// the court's level on its way. It is 49 MB, held until then from the map's first picture, on the title screen too, and
		// nobody needs it before Veyr has fallen. Loading it and showing it are two steps: his topknot stands over the Vishnu hall's roof,
		// so a court that came in while the lamps are being lit would put a head up over it. It is shown in the bow inside the hall,
		// where roof and wall hide it. And the way out waits for it: a level that comes late must not be a chapter that ends without him.
		// Every end of it is latched, so that nothing that comes later changes the way under his feet; and each is told once in the log
		struct FComing
		{
			// Waits: Veyr stands, not asked for. Coming: asked for. The rest are its ends: In (shown, its pieces found, the parapet open),
			// Failed (it did not load, or is no court), NoLevel (this build has none), GaveUp (not in after GateWaitMost),
			// Off (lg.ShivaCourt 0), Gone (it was in and went: a test's)
			enum class EHow : uint8_t { Waits, Coming, In, Failed, NoLevel, GaveUp, Off, Gone };
			static constexpr float GateWaitMost = 8.f;     // seconds, his blades taken up again: the longest the east gate waits
			static constexpr float SettleMost = 1.f;       // and this much on top where the level stands already and its last pictures of work run
			static constexpr float ShowFrom = 1.f;         // seconds into the bow: its first picture, a cut, is the scene's alone
			static constexpr float LookAwayMost = 4.f;     // out in the courtyard a late one waits this long for a lens that is not on him
			EHow How = EHow::Waits;
			bool bAtOnce = false;       // his save stands behind the bow: shown as soon as it is loaded, behind the card, as 1.0.50
			bool bShown = false;        // told to show
			float WaitT = 0.f;          // seconds the way out has waited

			// the stage after Veyr begins, and its scene stands at S already (Idle: walked to)
			void Begin(Mandir::EStage S) { if (!WayReady() && S >= Mandir::EStage::Complete) bAtOnce = true; }
			// that stage runs (bAltar), by whatever way it began: true once, when the level is to be asked for now
			bool Ask(bool bAltar, bool bOn);
			// an end of it: taken once, from Coming (GaveUp from Waits too: a way out never waits for what nobody asked for)
			bool End(EHow E);
			// it was in and has gone: the way out stays decided
			void Went() { if (How == EHow::In) How = EHow::Gone; }
			// one frame. bHeld: a card, a menu. bStands: the level is loaded and shown. bWaits: the gate is shut on
			// him; or, a save having found it open, he is out on the east walk
			void Step(float Dt, Mandir::EStage S, bool bHeld, bool bStands, bool bWaits);
			// may it be shown in this frame. ActT: seconds in the act. bLensOnHim: the play lens looks his way
			bool ShowNow(Mandir::EStage S, Mandir::EAct Act, float ActT, bool bLensOnHim) const;
			// the bow's lens stands still and the level is not loaded yet: it may take more of each picture's time (bLoaded: it is)
			bool Hurries(Mandir::EAct Act, float ActT, bool bLoaded) const;
			// the east gate may open, and the line behind it means what it says: decided, for good
			bool WayReady() const { return How != EHow::Waits && How != EHow::Coming; }
		};
		// one plain line for each, and why a chapter that ends without the bow before him does
		const char* Tell(FComing::EHow How);

		// the objective after the Vishnu bow, until he is out of the court again; empty where there is to be none: in the lane
		// and off the gate's lens in the court the line at the top left would cross him on some screen (a tablet's first). (In the
		// lit court after the bow the view is his: there the HUD itself keeps the line off Mahadev, ULGMandir::ShivaCovers)
		const char* Objective(const FDarshan& D, double X, double Z);

		// the map's play area (JS x, z corners) grown by the lane, the forecourt and the court: spliced in at the east walk's
		// north edge, (8.8, z) to (15.2, z). Unchanged when that edge is not in the polygon
		using FCorner = std::pair<double, double>;
		std::vector<FCorner> GrowArea(const std::vector<FCorner>& Map, bool* bOutGrown = nullptr);
	}
}
