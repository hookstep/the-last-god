// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#pragma once

// The birth of the blades (G10; engine-free, so the tests run the game's own numbers).
// His father's sword lies in Arin's hands. The fire is his own: it lights the sign on his forehead, runs from his chest down both
// arms into his fists, and the steel softens there. He pulls his fists apart, the blade parts lengthwise in two, each half runs
// round its forearm and hardens link by link into a chain, and what is left falls past the fist and takes the blade's shape.
// It is the raid scene's last 5.5 s: LS_C1_Attack from Begins to Ends, four shots, A to D.
// This file is the contract's: the clock, the poses the clip, the steel and the lens are all made
// for, and the names of the assets. Whoever changes a number here tells the other two makers.
// Metres and seconds; Arin's frame: to his right, up from his soles, ahead of him.
namespace LGCore
{
namespace Forge
{
	struct V3 { double R, U, F; };
	struct FKey { double At; V3 P; };

	// ---- the clock, in seconds of the scene (pictures of 30 a second: 969, 1008, 1050, 1095, 1134) ----
	constexpr double Begins = 32.30;      // A: from the front, belt up; the scene ends here when the forge cannot be shown (today's way)
	constexpr double CutB = 33.60;        // B: the blade across the picture
	constexpr double CutC = 35.00;        // C: belt up again, the lens draws back to the blades' points
	constexpr double CutD = 36.50;        // D: all of him, from low
	constexpr double Ends = 37.80;        // play
	constexpr double Seconds = Ends - Begins;
	// A: the sign, then the light under his skin, before the steel shows anything
	constexpr double SignFrom = 32.35, SignFull = 32.65;
	constexpr double LightFrom = 32.55;   // it leaves the breastbone
	constexpr double LightHome = 33.40;   // it is in his fists
	constexpr double Lowers = 33.28, Lowered = 33.60;   // the blade comes down across him, to be seen whole in B
	// B: the glow climbs from the grip to the point, dark, red, orange, nearly white; then it begins to run
	constexpr double GlowFrom = 33.55, GlowAtPoint = 34.65, RunsFrom = 34.45;
	// C
	constexpr double RaisesFrom = 35.00;  // the blade stands up again
	constexpr double PartsFrom = 35.18;   // the seam opens; from here on there is no sword
	constexpr double PartedAt = 35.50;    // his fists are apart, a half in each
	constexpr double WindsFrom = 35.50, WoundAt = 36.05;       // the steel runs round the forearms, wrist to elbow
	constexpr double HardensFrom = 35.68, HardAt = 36.25;      // and is chain behind that, link after link
	constexpr double FallsFrom = 35.95, ShapeAt = 36.45;       // the rest falls past the fist, the blade takes shape from its ring to its point
	// D
	constexpr double CoolsFrom = 36.45, CoolAt = 37.60;        // Heat 1.2 down to what the blades carry in play
	constexpr double LooksAtHand = 36.75, LooksUp = 37.20;     // at his right fist, then up
	// the chains run in while he still looks at his fist, link by link, and the grips are in his fists as he looks up (the clip's fist gives as
	// each lands: the right one at TakenUp, the left one LeftLater); the blade turns from its flat to its edge only in the last third of that
	// way (EdgeFrom), still red, and is cold at RedOut
	constexpr double TakesUp = 36.90, TakenUp = 37.20;
	constexpr double EdgeFrom = 37.10, RedOut = 37.76, LeftLater = 0.067;
	constexpr double StandsFrom = 37.50;                       // the clip's hold on him fades (TakeWeight 1 to 0) over the last 0.3 s
	// skipped: from here on he gets the chains as they stand (hot, cooling over Burn), no sword; earlier today's 0.42 s of fire
	constexpr double ChainsFrom = PartsFrom;
	constexpr double Burn = 0.42;

	// ---- the poses (eased between two keys: t*t*(3 - 2t)); each point is the middle of the fist's grip, not the wrist ----
	constexpr FKey RightFist[] = {
		{ 32.30, { 0.03, 1.08, 0.34 } }, { 33.28, { 0.03, 1.08, 0.34 } }, { 33.60, { -0.32, 1.05, 0.34 } }, { 35.00, { -0.32, 1.05, 0.34 } },
		{ 35.18, { -0.02, 1.16, 0.36 } }, { 35.50, { 0.50, 1.42, 0.28 } }, { 36.40, { 0.50, 1.42, 0.28 } }, { 36.65, { 0.38, 1.18, 0.24 } },
		{ 36.90, { 0.30, 1.36, 0.40 } }, { 37.25, { 0.30, 1.36, 0.40 } }, { 37.45, { 0.234, 1.17, 0.195 } }, { 37.80, { 0.234, 1.17, 0.195 } } };
	constexpr FKey LeftFist[] = {
		{ 32.30, { 0.04, 1.15, 0.35 } }, { 33.28, { 0.04, 1.15, 0.35 } }, { 33.60, { -0.26, 1.09, 0.35 } }, { 35.00, { -0.26, 1.09, 0.35 } },
		{ 35.18, { 0.02, 1.22, 0.36 } }, { 35.50, { -0.50, 1.42, 0.28 } }, { 36.40, { -0.50, 1.42, 0.28 } }, { 36.65, { -0.36, 1.18, 0.24 } },
		{ 37.25, { -0.36, 1.18, 0.24 } }, { 37.45, { -0.234, 1.17, 0.195 } }, { 37.80, { -0.234, 1.17, 0.195 } } };
	// the way from the left fist to the sword's point (not of length 1); from PartsFrom each half stands on its own fist, leaning HalfLean out
	constexpr FKey Blade[] = {
		{ 32.30, { 0.26, 0.96, 0.12 } }, { 33.28, { 0.26, 0.96, 0.12 } }, { 33.60, { 0.88, 0.42, 0.12 } }, { 35.00, { 0.88, 0.42, 0.12 } }, { 35.18, { 0.05, 0.99, 0.12 } } };
	constexpr double HalfLean = 15.0;     // degrees
	// how far under the middle of the fist the blade's ring hangs on its chain
	constexpr double HangInC = 0.14, HangInD = 0.24;

	// ---- where they stand (JS metres: x right, z down the path; Arin looks up the path, yaw 0) ----
	constexpr double SonX = 0.0, SonZ = 19.0;
	constexpr double FatherX = -0.90, FatherZ = 19.62;         // half a step behind his son and beside him: his whole head stands clear of the fur (at -0.46 one saw a shoulder without a head)
	constexpr double HeatFrom = 36.50, HeatTo = 36.95;         // the heat makes him give way a step
	constexpr double FatherAsideX = -1.42, FatherAsideZ = 19.78; // where play finds him, 1.62 m from Arin (his KeepOff is 1.2); as long a way as the two steps of his clip

	// ---- his father carried off alive (LS_C1_Awakening) ----
	constexpr double TakenLift = 35.60;   // the ash has him off the ground
	constexpr double TakenShot = 36.20;   // the lens behind Arin (to the scene's end, 41.5)
	constexpr double TakenHide = 40.90;   // 16 m off and small: out of sight here, no longer inside the cloud beside the well

	// ---- the names (makers: B the clips, C the steel). One missing: today's short way, whole ----
	constexpr const char* ClipArin = "/Game/Characters/Anims/Forge/A_Forge_Arin";       // 5.5 s, 166 pictures
	constexpr const char* ClipFather = "/Game/Characters/Anims/Forge/A_Forge_Father";   // 5.5 s, 166 pictures
	constexpr const char* ClipTaken = "/Game/Characters/Anims/Forge/A_Forge_Taken";     // 5.3 s, 160 pictures, from TakenLift
	constexpr const char* MeshHalfR = "/Game/Tethers/Forge/SM_Forge_HalfR";
	constexpr const char* MeshHalfL = "/Game/Tethers/Forge/SM_Forge_HalfL";
	constexpr const char* MeshSword = "/Game/Tethers/Forge/SM_Forge_Sword";
	constexpr const char* MeshFlow = "/Game/Tethers/Forge/SM_Forge_Flow";
	constexpr const char* MeshCoil = "/Game/Tethers/Forge/SM_Forge_Coil";
	constexpr const char* MeshBrand = "/Game/Tethers/Forge/SM_Forge_Brand";
	constexpr const char* MeshDrop = "/Game/Tethers/Forge/SM_Forge_Drop";
	constexpr const char* MeshVeins = "/Game/Tethers/Forge/SKM_Forge_Veins";
	constexpr const char* MeshFist = "/Game/Tethers/Forge/SM_Forge_Fist";
	constexpr const char* MatSteel = "/Game/Tethers/Forge/MI_Forge_Steel";
	constexpr const char* MatIron = "/Game/Tethers/Forge/MI_Forge_Iron";
	constexpr const char* MatVeins = "/Game/Tethers/Forge/MI_Forge_Veins";

	// ================================================================ the rules (Private/LGCore/LGForge.cpp, Tests/LGForgeTests.cpp)
	// Everything here is asked with a second of the scene and answers the same whoever asks and however often: a slow phone, a held
	// picture and a scene opened late show the same thing at the same second.

	// how long the raid's scene is: the data's own seconds when the forge is shown, else up to where the forge would begin (From:
	// the action's "forgeFrom"). The director, the stage's clock and the tests all ask here
	constexpr double SceneSeconds(double Data, double From, bool bShown) { return From > 0.0 && From < Data && !bShown ? From : Data; }
	// a line of that scene is said in it, or (the forge not shown) over the play behind it
	constexpr bool SaidOverPlay(double At, double From, bool bShown) { return From > 0.0 && !bShown && At >= From; }

	double Eased(double K);                             // t*t*(3 - 2t), held at both ends
	V3 PoseAt(const FKey* Keys, int Num, double T);
	template <int N> V3 PoseAt(const FKey (&Keys)[N], double T) { return PoseAt(Keys, N, T); }
	V3 HeldAt(int Hand, double T);                      // the middle of a fist's grip: 0 the right one, 1 the left
	// the sword and its halves: the way from the grip to the point (length 1). Hand 0 or 1: that half, from PartsFrom; 2: the sword
	V3 BladeWay(int Which, double T);
	// how far his fists and the two halves' ways have parted, 0 to 1
	double ApartAt(double T);
	// each half is in its own fist from the first picture on. The sword stood in the left one: what the right half's place is off his right
	// fist at the seam (under 10 cm) goes within SeamGone. Added to the middle of the fist of that half, 0 the right one, 1 the left
	constexpr double SeamGone = 0.10;
	V3 HalfOff(int Which, double T);

	// ---- what is drawn of it
	enum class EPiece : int { Sword, Half, Flow, Coil, Brand, Fist, Veins, Count };
	// M_Forge_Steel's numbers for a piece: the front of the heat on its way (UV1.x) and how soft it is, the heat behind and ahead of it,
	// what of the piece there is, how much its surface runs. Veins and fists wear M_Forge_Veins: the front of the light, how long it stays
	// bright behind it, how much of it stays, how strong it is. The values over the time are the steel's maker's (LGForgeKeys.inl, written
	// by Scripts/forge_keys.py from the design notes: his film is drawn from the same)
	struct FLook
	{
		bool bShown = false;
		double Front = 0.0, Soft = 0.15, Behind = 0.0, Ahead = 0.0, KeepFrom = 0.0, KeepTo = 1.0, Run = 0.0;
		double Tail = 0.35, Stay = 0.0, Strength = 1.0;
	};
	FLook LookAt(EPiece Piece, double T);
	// the heat of the game's own blades from CutD on, in the same measure (0.9 orange, 0.5 red, 0 cold), and the light steel of a heat
	// gives: dark red, red, orange, warm yellow; more is brighter, never paler (Scripts/import_forge_steel.py, ramp)
	double BladeFire(double T);
	struct FShine { double R = 0.0, G = 0.0, B = 0.0; };
	FShine Shine(double Heat);

	// ---- what he has in his hands. Never nothing, never sword and chains together (HandsAt is asked at every second by the tests)
	struct FHands
	{
		bool bSword = false;     // his father's own sword (LGCharacter's FatherSword)
		bool bSteel = false;     // the same as SM_Forge_Sword, which can glow
		bool bHalves = false;
		bool bChains = false;    // the chain component is on: links, blades
		bool bHangs = false;     // the blades hang from the fists on their chains; else they are in them
		bool bBlades = false;    // the game's own blades are seen (before that SM_Forge_Brand stands in their place)
		bool bWound = false;     // the game's own wound chain is on his forearms, and the cuff (before: SM_Forge_Coil)
		double Hang = 0.0;       // metres from the middle of the fist down to the blade's ring; in the fist it stands Held over it
		double In = 0.0;         // how far the grip has come into the fist, 0 hangs, 1 held
		double Edge = 0.0;       // how far the blade has turned from its flat, to the lens, to its edge ahead, as it is carried in play
		double BladeHeat = 0.0;  // what the chains' own heat is told
		double Red = 0.0;        // the heat the fire has left in a blade (BladeFire, Shine)
		double Own = 0.0;        // and how much is the blades' own: one goes as the other comes
	};
	FHands HandsAt(double T);   // (Hang, In and Edge: the right one's)
	// a blade on its way into the fist: 0 the right one, 1 the left, a moment later
	struct FCatch { double Hang = 0.0, In = 0.0, Edge = 0.0; };
	FCatch CatchAt(int Hand, double T);
	constexpr double Held = -0.085;                     // (the carried blade's ring is this far above the middle of the fist)
	// a blade on its chain is a weight: it stays behind when the fist goes and swings back when it stands. Where its ring hangs off
	// the plumb line under the fist, metres to his right and ahead
	V3 SwingAt(int Hand, double T);

	// ---- the light. All of it only rises and then only falls: no flash, nothing that flickers faster than three times a second
	double SignAt(double T);                            // the mark on his forehead is asked for, 0 or 1 (LGMark eases it)
	constexpr double SignEase = SignFull - SignFrom;
	double FlameTall(double T);                         // centimetres: the living flame in each fist
	double GlowAt(double T);                            // 0 to 1: the lamp at each fist
	constexpr double GlowMost = 9.0, GlowReach = 2.6;   // candela and metres of it, a lamp without a shadow on the two men only
	constexpr double FlickerHz = 1.7, FlickerPart = 0.05;

	// ---- how much of him the clip holds, and what play's own stance under it may do from StandsFrom on
	double TakeWeight(double T);
	constexpr bool Stands(double T) { return T >= StandsFrom && T < Ends; }

	// ---- the drops: they come off the running blade and fall, each one its own way, by the clock alone
	constexpr int Drops = 22;
	constexpr double DropsFrom = RunsFrom + 0.05, DropsTo = 36.40, DropFalls = 0.62;
	constexpr double DropLeast = 1.7, DropMost = 2.6;   // (of SM_Forge_Drop, whose belly is 0.7 cm: nobody sees one as big as it would be)
	// (Long: how many times its own length it is drawn along its way, the tail of what falls fast)
	struct FDrop { bool bSeen = false; V3 At{ 0.0, 0.0, 0.0 }, Way{ 0.0, 0.0, -1.0 }; double Size = 1.0, Long = 1.0; };
	FDrop DropAt(int I, double T);

	// ---- his father
	struct FSpot { double X = 0.0, Z = 0.0; };
	FSpot FatherAt(double T);
	constexpr double FatherYaw = -90.0;                 // (degrees of his plan, LGFatherRaid.h) up the lane, as his son stands

	// ---- the scene is over, or skipped, at a second of it
	enum class EAfter : int
	{
		Burns,   // the sword goes up in his fire in Burn seconds and the chains are in his hands (today's way)
		Cools,   // the chains and the blades stand and are still hot: they cool over Burn
		Stands,  // everything has been seen: he stands with them
	};
	EAfter AfterAt(double T, bool bShown);
	// (the glow of what cools after a skip, by the seconds since: Heat, Red and Own as in FHands)
	FHands CoolsAt(double Since, double LeftAt);

	// ---- the sounds: once each, as the clock passes them
	struct FSound { double At; const char* Event; double Loud; };
	constexpr FSound Sounds[] = { { LightFrom, "surge", 0.32 }, { PartsFrom + 0.02, "clank_0", 0.5 }, { ShapeAt, "surge", 0.5 } };
	constexpr bool Passed(double At, double Was, double Now) { return Was < At && Now >= At; }

	// ---- his father in the ash (LS_C1_Awakening), by the second of that scene
	struct FTaken { bool bLifted = false, bHidden = false; double X = 0.0, Up = 0.0, Z = 0.0, ClipAt = 0.0; };
	// (the middle of him, Up over the ground)
	FTaken TakenAt(double T);
	constexpr double TakenClip = 5.3, LiesX = 0.10, LiesZ = 14.2, LiesUp = 0.45;
	// the ash that carries him: cards that ride with him, metres from his middle (Side to the lens's right, Up, Near toward the lens).
	// Half of them stand behind him, the others under him: none of those comes up on him further than AshUnder over his middle, so his
	// face and his arm are free, until he is far off and the ash closes over him (AshCloses to TakenHide): then he is hidden in it
	struct FAshCard { double Side, Up, Near, Size, Late, Roll; };
	constexpr FAshCard Ash[] = {
		{ 0.0, 0.25, -0.70, 2.2, 0.0, 0.0 }, { -0.7, 0.10, -0.60, 1.9, 0.1, 100.0 }, { 0.75, 0.15, -0.60, 2.0, 0.15, 205.0 }, { 0.2, 0.75, -0.90, 1.7, 0.35, 290.0 },
		{ -0.45, -0.75, 0.35, 1.0, 0.05, 250.0 }, { 0.45, -0.80, 0.35, 1.1, 0.12, 330.0 }, { 0.0, -0.85, 0.45, 1.2, 0.2, 40.0 }, { 0.1, -1.05, 0.30, 1.3, 0.3, 160.0 } };
	constexpr int AshCards = 8;
	constexpr double AshFrom = 34.85, AshUnder = 0.10, AshCloses = 40.30, AshOver = 40.85;
	struct FAshNow { double Side = 0.0, Up = 0.0, Near = 0.0, Size = 1.0, Thick = 0.0, Roll = 0.0; };
	FAshNow AshAt(int I, double T);
	// his son's hand: the reach is played from here on and held where it is stretched out
	constexpr double SonFrom = TakenShot + 0.05, SonReach = 2.0, SonHolds = SonFrom + 0.85;
	// how far his son has turned after him and put his arm out, 0 to 1
	double SonReaches(double T);

	// ---- the budget of its pictures over today's
	struct FCost { int Draws = 0, Triangles = 0; };
	FCost CostAt(double T);
	constexpr int MostDraws = 12, MostTriangles = 16000;
}
}
