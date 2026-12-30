// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// each foot of a boss on its own ground (LGCore/LGLegs.h: the reach, the body down to the lower foot's ground, a foot's
// rise, its ease, the measure of a placed foot), and the wiring in ALGEnemy and its mesh. The numbers are the runs'
// own: each foot as the probe's line names it, its gap (the sole less the surface, the body's drop in it), the
// surface's normal z, the bone's height over the sole (the line's "the bone N cm over it" less the gap). The skeletons'
// lengths are the assets' own reference poses (bossik2 verify/skel.txt: SKM_Mardun thigh 60.29 + shin 31.48, hip to
// ankle 91.70, drawn at 2.4; SKM_Briar 41.95 + 37.00, 72.89, at 2.1). Run by Tests/run-tests.sh: legs-tests <ue5>.
#include "LGCore/LGLegs.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>

static int GChecks = 0, GFailed = 0;
static void Check(bool bOk, const std::string& What)
{
	++GChecks;
	if (!bOk) { ++GFailed; std::printf("FAIL: %s\n", What.c_str()); }
}
static std::string ReadFile(const std::string& P) { std::ifstream F(P); std::stringstream S; S << F.rdbuf(); return S.str(); }
static bool Has(const std::string& Hay, const std::string& Needle) { return Hay.find(Needle) != std::string::npos; }
static bool Near(float A, float B, float Tol = 0.05f) { return std::fabs(A - B) < Tol; }
static std::string Str(float V) { char B[32]; std::snprintf(B, sizeof B, "%.1f", V); return B; }

namespace Ft = LGCore::Feet;
namespace Lg = LGCore::Legs;
static const float Wz = 0.71f; // (a foe's walkable floor, the engine's 44.8 degrees)
static const float Dt30 = 1.f / 30.f;

// the feet measure as ALGEnemy::PlantedFootCm takes it for Mardun (the old rule: a stride's lift, the floor the bare
// measure found kept), each foot's gap at the body's own sole, its bone over that sole; Up: the rise each leg took (the
// bones are then the placed ones, the clip's own heights those less the rise). With no rise: the measure as it was
static Ft::Measure MardunReads(const Ft::Foot* Raw, const float* BoneOverSole, float AnkleCm, const float* Up)
{
	Ft::Foot Seen[2] = { Lg::Placed(Raw[0], Up[0], Wz), Lg::Placed(Raw[1], Up[1], Wz) };
	const Ft::Measure Mp = Ft::Planted(Seen, 2, Wz);
	const float Clip[2] = { BoneOverSole[0] - Up[0], BoneOverSole[1] - Up[1] };
	Ft::Foot Lifted[2] = { Seen[0], Seen[1] };
	Ft::StrideLift(Lifted, Clip, AnkleCm, 2);
	if (Ft::StrideKeepsFloor(Mp, Ft::Planted(Lifted, 2, Wz))) { Seen[0] = Lifted[0]; Seen[1] = Lifted[1]; }
	return Ft::Planted(Seen, 2, Wz);
}
// the same for a boss on the broken-ground rule (Lift, with the hop)
static Ft::Measure GroundReads(const Ft::Foot* Raw, const float* BoneOverSole, float AnkleCm, const float* Up)
{
	Ft::Foot Seen[2] = { Raw[0], Raw[1] };
	const float Clip[2] = { BoneOverSole[0] - Up[0], BoneOverSole[1] - Up[1] };
	Ft::Lift(Seen, Clip, AnkleCm, 2);
	for (int K = 0; K < 2; ++K) Seen[K] = Lg::Placed(Seen[K], Up[K], Wz);
	return Ft::Planted(Seen, 2, Wz);
}

static unsigned GSeed = 20261215u;
static float Rnd(float Lo, float Hi) { GSeed = GSeed * 1664525u + 1013904223u; return Lo + (Hi - Lo) * static_cast<float>((GSeed >> 8) & 0xFFFF) / 65535.f; }

int main(int Argc, char** Argv)
{
	const std::string Ue5 = Argc > 1 ? Argv[1] : ".";
	const Lg::Reach Mardun = Lg::ReachOf(91.77f * 2.4f, 91.70f * 2.4f), Thorn = Lg::ReachOf(78.95f * 2.1f, 72.89f * 2.1f);

	// ---- the reach ----
	Check(Near(Thorn.DownCm, 49.7f) && Near(Thorn.UpCm, 39.8f) && Near(Thorn.BendCm, 78.5f, 0.1f),
		"the Thornwarden's reach is the prediction's: 50 cm down, 40 up (49.7, 39.8 on his 165.8 cm leg), the knee folding 78.5 at most (" + Str(Thorn.DownCm) + ", " + Str(Thorn.UpCm) + ", " + Str(Thorn.BendCm) + ")");
	Check(Near(Mardun.DownCm, Ft::GroundDownCm) && Near(Mardun.UpCm, 52.9f) && Near(Mardun.BendCm, 121.f, 0.1f),
		"Mardun's on his 220 cm leg: 52.9 cm up, the down held to the broken-ground rule's 60, the knee 121 (" + Str(Mardun.DownCm) + ", " + Str(Mardun.UpCm) + ", " + Str(Mardun.BendCm) + ")");
	Check(Thorn.DownCm + Thorn.UpCm > Thorn.BendCm && Near(Lg::FoldRoomCm(0.45f * 100.f, 100.f), 0.f) && Near(Lg::FoldRoomCm(30.f, 100.f), 0.f),
		"the knee's fold is its own limit (the Thornwarden's down and up together are past it), none left with hip to ankle at 0.45 of the leg");

	// ---- one flat floor: nothing is asked of a leg ----
	{
		// (a capsule rides 2.2 cm over its floor: every flat line's "stands on ..., 2.2 cm")
		const Lg::Ground Flat[2] = { { true, -2.2f, 0.f }, { true, -2.2f, 40.f } };
		Check(Near(Lg::PelvisCm(Flat, 2, Thorn), -2.2f), "on a flat floor the body comes down the capsule's 2.2 cm, as the rule before brought it");
		bool bNone = true;
		for (const float Body : { 0.f, -1.1f, -2.2f })
			for (const Lg::Ground& G : Flat) bNone = bNone && Lg::RiseWantCm(G, Thorn, Body) == 0.f && Lg::RiseWantCm(G, Mardun, Body) == 0.f;
		Check(bNone, "and no foot is set up, planted or lifted, while the snap eases the body down to it: the pose is the clip's");
		Check(Near(Lg::RiseWantCm(Flat[0], Mardun, -10.f), 7.8f), "(a body taken under its floor has its feet kept on the floor)");
		const Ft::Foot F = { true, 2.2f, 0.93f, 7.f, -3.f };
		const Ft::Foot P = Lg::Placed(F, 0.f, Wz);
		Check(P.bHit == F.bHit && P.GapCm == F.GapCm && P.NormalZ == F.NormalZ && P.LiftCm == F.LiftCm && P.PoseCm == F.PoseCm, "a foot with no rise is the foot the measure had: every number as before");
	}

	// Mardun's foot_r in the shore rock's skirt ----
	{
		// game.log:1991-1995, chase@47.7-47.8s, frames 453-457: his capsule on the lake ice, the body 0.6 cm down; foot_l in a
		// stride 1.6 cm over the ice (the bone 134.4, 118.1, 100.0, 85.8, 73.7 over it); foot_r (measured) 16.7, 19.5, 20.4,
		// 20.1, 18.2 cm under StaticMeshActor_470 (normal z 0.91-0.94; the bone 41.2, 38.9, 37.9, 38.2, 39.8 over it).
		// FeetProbe: Mardun ankle 55.4 cm (game.log:1910)
		const float Body = -0.6f, Ankle = 55.4f;
		const float R[5] = { -16.7f, -19.5f, -20.4f, -20.1f, -18.2f }, Nz[5] = { 0.91f, 0.94f, 0.94f, 0.94f, 0.94f };
		const float BoneL[5] = { 134.4f, 118.1f, 100.f, 85.8f, 73.7f }, BoneR[5] = { 41.2f, 38.9f, 37.9f, 38.2f, 39.8f };
		bool bWas = true, bNow = true, bSeq = true;
		std::string Said, SaidSeq;
		float Rise = 0.f, Worst = 0.f;
		for (int I = 0; I < 5; ++I)
		{
			const Ft::Foot Raw[2] = { { true, 1.6f, 1.f }, { true, R[I], Nz[I] } };
			const float Bone[2] = { BoneL[I] - 1.6f, BoneR[I] - R[I] };
			const float None[2] = { 0.f, 0.f };
			const Ft::Measure Was = MardunReads(Raw, Bone, Ankle, None);
			bWas = bWas && Near(Was.PlantedCm, R[I]) && Was.By == 1;
			// the ground over the capsule's foot: the body's drop out of the gap
			const Lg::Ground Under[2] = { { true, Body - 1.6f, 0.f }, { true, Body - R[I], 0.f } };
			const float Up[2] = { Lg::RiseWantCm(Under[0], Mardun, Body), Lg::RiseWantCm(Under[1], Mardun, Body) };
			const float BonePlaced[2] = { Bone[0] + Up[0], Bone[1] + Up[1] };
			const Ft::Measure Now = MardunReads(Raw, BonePlaced, Ankle, Up);
			bNow = bNow && Up[0] == 0.f && Near(Up[1], -R[I]) && Near(Lg::LeftCm(Under[1], Body, Up[1]), 0.f) && Near(Now.PlantedCm, 0.f) && Now.By == 1 && !Now.bNoFloor;
			Said += " " + Str(Was.PlantedCm) + ">" + Str(Now.PlantedCm);
			// the frames in a row, the rise eased as the pose eases it (30 fps): up at once, down at 20 a second
			Rise = Lg::Step(Rise, Up[1], Dt30);
			const float Left = Lg::LeftCm(Under[1], Body, Rise);
			bSeq = bSeq && Left > -0.05f && Left < 1.f;
			Worst = std::max(Worst, std::fabs(Left));
			SaidSeq += " " + Str(Left);
		}
		Check(bWas, "b27-kitefall's five lines read as they were logged with no leg placed: 16.7, 19.5, 20.4, 20.1, 18.2 cm under, by foot_r");
		Check(bNow, "with foot_r set up by what the rock rises over his sole (16.7-20.4 cm of the 52.9 his leg reaches) every one reads 0.0, foot_r on the rock, foot_l's stride the clip's:" + Said);
		Check(bSeq && Worst < 1.f, "frame by frame at 30 fps the foot is never in the rock and at most 0.6 cm over it as the rock falls away under it (" + Str(Worst) + "):" + SaidSeq);
		// the snap on those frames is the snap b13 proved: it reads the grounds, not the placed feet, and they are 18-22 cm
		// apart, so it leaves the body at its capsule, as the lines show (body -0.6)
		const Ft::Foot Raw[2] = { { true, 1.6f, 1.f }, { true, -20.4f, 0.94f } };
		Check(Ft::Planted(Raw, 2, Wz).SpreadCm > 12.f, "the old rule's snap still takes it for broken ground: Mardun's body stays where b13 proved it");
	}

	// the same fault, and what the measure's own rule makes of a foot left over a dip ----
	{
		// game.log:1883-1887 and :1957, chase@29.0-29.4s: the body 3.7 cm down, foot_l (measured) 16.0, 17.1, 18.0, 18.7, 19.2
		// and 21.7 cm under StaticMeshActor_455 (0.95), foot_r 4.3 cm over the lake ice
		const float Body = -3.7f;
		bool bAll = true;
		for (const float Gap : { -16.f, -17.1f, -18.f, -18.7f, -19.2f, -21.7f })
		{
			const Lg::Ground Under[2] = { { true, Body - Gap, 0.f }, { true, Body - 4.3f, 0.f } };
			const float Up[2] = { Lg::RiseWantCm(Under[0], Mardun, Body), Lg::RiseWantCm(Under[1], Mardun, Body) };
			const Ft::Foot Seen[2] = { Lg::Placed({ true, Gap, 0.95f }, Up[0], Wz), Lg::Placed({ true, 4.3f, 1.f }, Up[1], Wz) };
			bAll = bAll && Near(Up[0], -Gap) && Up[1] == 0.f && Near(Ft::Planted(Seen, 2, Wz).PlantedCm, 0.f);
		}
		Check(bAll, "b16-kite's 16.0-21.7 cm under the rock StaticMeshActor_455: foot_l set up onto it, 0.0");
		// :1956, chase@29.7s, "highest 21.6 cm over": his capsule on the rock, foot_l 39.8 cm under its top (a prop: over the
		// 30 cm the measure took for a floor), foot_r (measured) 21.6 cm over the ice
		const Ft::Foot Raw[2] = { { true, -39.8f, 0.96f }, { true, 21.6f, 1.f } };
		Check(Near(Ft::Planted(Raw, 2, Wz).PlantedCm, 21.6f), "b16-kite's 21.6 cm over reads as logged with no leg placed");
		const Lg::Ground Under[2] = { { true, Body + 39.8f, 0.f }, { true, Body - 21.6f, 0.f } };
		const float Up[2] = { Lg::RiseWantCm(Under[0], Mardun, Body), Lg::RiseWantCm(Under[1], Mardun, Body) };
		const Ft::Foot Seen[2] = { Lg::Placed(Raw[0], Up[0], Wz), Lg::Placed(Raw[1], Up[1], Wz) };
		Check(Near(Up[0], 39.8f) && Up[1] == 0.f && Near(Ft::Planted(Seen, 2, Wz).PlantedCm, 0.f) && Near(Lg::LeftCm(Under[1], Body, Up[1]), 21.6f),
			"foot_l set 39.8 cm up onto the rock's top (36.1 over his capsule's foot, within the 52.9): the measure reads 0.0 by its own rule, a foot over a dip is not off the ground; foot_r still stands 21.6 cm over the ice (Mardun's body stays on the old rule)");
		Check(Near(Lg::PelvisCm(Under, 2, Mardun), -25.3f) && Near(Lg::RiseWantCm(Under[0], Mardun, -25.3f), 61.4f) && Near(Lg::LeftCm(Under[1], -25.3f, 0.f), 0.f),
			"on the broken-ground rule (lg.FeetGround 3) his body would come 25.3 cm down to the ice and foot_l fold 61.4 cm up: both feet on their ground");
	}

	// the Thornwarden at the fire pit's rim and by the snow drift ----
	{
		// the ground under each foot over the capsule's foot, the body's drop out (from the run logs): :1911-1913 the pit's rim under foot_r, :1921-1929 the drift, :1931 the pit again
		struct Line { int At; float L, R, LiftR; };
		const Line Lines[] = { { 1911, -5.0f, 25.1f, 0.f }, { 1912, -5.6f, 26.5f, 0.6f }, { 1913, -6.3f, 26.7f, 2.f }, { 1921, -0.1f, -28.6f, 11.f }, { 1922, -0.2f, -28.6f, 11.f },
			{ 1928, -0.6f, -28.6f, 10.9f }, { 1929, -3.6f, -28.6f, 7.7f }, { 1931, -15.9f, 14.1f, 16.4f } };
		bool bAll = true;
		float Deepest = 0.f, Fold = 0.f;
		for (const Line& X : Lines)
		{
			const Lg::Ground Under[2] = { { true, X.L, 0.f }, { true, X.R, X.LiftR } };
			const float Body = Lg::PelvisCm(Under, 2, Thorn);
			const float Up[2] = { Lg::RiseWantCm(Under[0], Thorn, Body), Lg::RiseWantCm(Under[1], Thorn, Body) };
			bAll = bAll && Near(Body, std::min(X.L, X.R)) && Near(Lg::LeftCm(Under[0], Body, Up[0]), 0.f) && Near(Lg::LeftCm(Under[1], Body, Up[1]), 0.f);
			Deepest = std::min(Deepest, Body);
			Fold = std::max(Fold, std::max(Up[0], Up[1]));
		}
		Check(bAll && Near(Deepest, -28.6f) && Near(Fold, 33.f) && Fold < Thorn.BendCm,
			"on each of s8-feet-ch3's eight modelled lines (15.3-28.6 cm off as logged) the body comes down to the lower foot's ground, 28.6 cm at most, the other foot folds up to 33.0 cm, and both feet are on their ground: 0.0 left (" + Str(Deepest) + ", " + Str(Fold) + ")");
		// :1925, recover@17.1s, the one line the prediction did not model: foot_l 2.5 cm under the drift's side (normal z 0.28),
		// the body 0.1 cm down; foot_r 28.6 cm over the temple floor, lifted 15.4 cm
		const Lg::Ground Drift[2] = { { true, 2.4f, 0.f }, { true, -28.7f, 15.4f } };
		const float Body = Lg::PelvisCm(Drift, 2, Thorn);
		const float Up = Lg::RiseWantCm(Drift[0], Thorn, Body);
		Check(Near(Body, -28.7f) && Near(Up, 31.1f), "a steep face within his reach is ground to a leg (the drift's side): the body 28.7 cm down to the floor, foot_l set 31.1 cm up on the drift");
		// (each bone over the body's own sole: over the surface less the gap, 43.8 + 2.5 and 90.2 - 28.6; foot_l's with its rise)
		const float Bone[2] = { 46.3f + Up, 61.6f };
		const Ft::Foot Raw[2] = { { true, Body - 2.4f, 0.28f }, { true, Body + 28.7f, 1.f } };
		const float Ups[2] = { Up, 0.f };
		const Ft::Measure M = GroundReads(Raw, Bone, 37.9f, Ups);
		Check(!M.bNoFloor && Near(M.PlantedCm, 0.f), "and both feet read on their ground (a foot the leg set on a steep face stands on it: it is no side of something beside him any more)");
		// the body's way down, frame by frame at 30 fps (eased at 20 a second), from standing level: the higher foot's rise
		// is taken at once, so it never goes into its ground while the body comes down
		float B = 0.f, Rise = 0.f;
		bool bNever = true;
		std::string Said;
		for (int F = 0; F < 6; ++F)
		{
			B += (-28.7f - B) * std::min(1.f, Dt30 * Ft::GroundEasePerS);
			Rise = Lg::Step(Rise, Lg::RiseWantCm(Drift[0], Thorn, B), Dt30);
			bNever = bNever && Near(Lg::LeftCm(Drift[0], B, Rise), 0.f);
			Said += " " + Str(Lg::LeftCm(Drift[1], B, 0.f));
		}
		Check(bNever, "while the body eases down the higher foot stays on its ground every frame; the lower one is over its floor by" + Said + " cm (a foot over a dip)");
	}

	// ---- the body: never up, never past a knee, a shin or a thing beside him ----
	{
		const Lg::Ground Up2[2] = { { true, 12.f, 0.f }, { true, 30.f, 0.f } };
		Check(Lg::PelvisCm(Up2, 2, Thorn) == 0.f && Near(Lg::RiseWantCm(Up2[0], Thorn, 0.f), 12.f) && Near(Lg::RiseWantCm(Up2[1], Thorn, 0.f), 30.f), "both grounds over the capsule's foot: the body stays, both knees fold");
		const Lg::Ground Deep[2] = { { true, 0.f, 0.f }, { true, -300.f, 0.f } };
		Check(Near(Lg::PelvisCm(Deep, 2, Thorn), -Thorn.DownCm) && Near(Lg::RiseWantCm(Deep[0], Thorn, -Thorn.DownCm), Thorn.DownCm) && Lg::RiseWantCm(Deep[1], Thorn, -Thorn.DownCm) == 0.f,
			"a foot over a drop: the body down by his reach and no further, the other knee folding by it");
		const Lg::Ground Split[2] = { { true, 39.f, 0.f }, { true, -49.f, 0.f } };
		Check(Near(Lg::PelvisCm(Split, 2, Thorn), -(Thorn.BendCm - 39.f)) && Near(Lg::RiseWantCm(Split[0], Thorn, Lg::PelvisCm(Split, 2, Thorn)), Thorn.BendCm),
			"39 cm up under one foot and 49 down under the other is past his knee's fold: the body stops where the higher foot still reaches its ground");
		const Lg::Ground Pit[2] = { { true, -0.1f, 0.f }, { true, -28.6f, 0.f } };
		Check(Near(Lg::PelvisCm(Pit, 2, Thorn, 12.f), -12.f) && Lg::PelvisCm(Pit, 2, Thorn, 0.f) == 0.f, "never further than his knees and shins allow over what holds his capsule (feet3's room)");
		const Lg::Ground Tall[2] = { { true, 100.f, 0.f }, { true, -28.6f, 0.f } };
		Check(!Lg::Steps(Tall[0], Thorn) && Lg::RiseWantCm(Tall[0], Thorn, 0.f) == 0.f && Lg::PelvisCm(Tall, 2, Thorn) == 0.f,
			"what stands higher than he steps (a column drum 100 cm up) is beside him: no leg goes up it, and the body is not brought down with a foot under it (the gate fails there, as before)");
		const Lg::Ground TallLifted[2] = { { true, 45.f, 60.f }, { true, -28.6f, 0.f } };
		Check(Near(Lg::PelvisCm(TallLifted, 2, Thorn), -28.6f), "unless the clip lifts that foot clear of it");
		const Lg::Ground None[2] = { { false, 0.f, 0.f }, { false, 0.f, 0.f } };
		Check(Lg::PelvisCm(None, 2, Thorn) == 0.f && Lg::RiseWantCm(None[0], Thorn, -20.f) == 0.f, "nothing under his feet: nothing moves");
	}

	// ---- a rise the pose cuts short ----
	{
		const Ft::Foot Side = { true, -25.f, 0.58f }, Prop = { true, -45.f, 0.95f }, Floor = { true, -20.f, 0.95f };
		const Ft::Foot S1 = Lg::Placed(Side, 11.f, Wz), P1 = Lg::Placed(Prop, 25.f, Wz), F1 = Lg::Placed(Floor, 11.f, Wz);
		Check(S1.GapCm == Side.GapCm && S1.NormalZ == Side.NormalZ && Ft::KindOf(S1, Wz) == Ft::EKind::Side, "a foot by a steep face its leg could not set it onto (11 cm of 25) is still beside it: read as before");
		Check(P1.GapCm == Prop.GapCm && Ft::KindOf(P1, Wz) == Ft::EKind::Prop, "a foot under a prop's top its leg could not reach (25 cm of 45) is still under a prop: read as before, not as 20 cm in a floor");
		Check(Near(F1.GapCm, -9.f) && Ft::KindOf(F1, Wz) == Ft::EKind::Floor, "a foot in its floor reads what the rise left (9 cm of 20): a sink still, and a smaller one");
		const Ft::Foot S2 = Lg::Placed(Side, 25.f, Wz), P2 = Lg::Placed(Prop, 45.f, Wz);
		Check(Near(S2.GapCm, 0.f) && Ft::KindOf(S2, Wz) == Ft::EKind::Floor && Near(P2.GapCm, 0.f) && Ft::KindOf(P2, Wz) == Ft::EKind::Floor, "set onto it, either stands on it");
		const Ft::Foot S3 = Lg::Placed(Side, 24.7f, Wz);
		Check(Near(S3.GapCm, -0.3f) && Ft::KindOf(S3, Wz) == Ft::EKind::Floor && Near(Ft::InCm(S3), -0.3f), "and a foot set onto a steep face to within half a centimetre stands on it and reads its own 0.3 cm: it is not passed over as the side of something beside him");
	}

	// ---- the ease ----
	{
		Check(Lg::Step(0.f, 20.4f, Dt30) == 20.4f && Lg::Step(0.f, 20.4f, 1.f / 60.f) == 20.4f && Lg::Step(3.f, 20.4f, 1.3f * Dt30) == 20.4f, "up at once at 30 and at 60 fps, at every pace of a boss: a foot is never left in the ground for a frame");
		Check(Near(Lg::Step(30.f, 0.f, Dt30), 10.f) && Near(Lg::Step(30.f, 0.f, 1.f / 60.f), 20.f), "down at the broken-ground rule's 20 a second: two thirds of the way a frame at 30 fps");
		Check(Lg::Step(12.f, 30.f, 0.f) == 12.f && Lg::Step(12.f, 0.f, 0.f) == 12.f, "held through a hit-stop (no time: no move)");
		Check(Lg::DownPerS == Ft::GroundEasePerS, "one speed down for the body and the feet");
	}

	// ---- any ground: what the rules guarantee ----
	{
		int Bad = 0, Worse = 0, Cases = 0;
		for (int I = 0; I < 60000; ++I)
		{
			const Lg::Reach& R = I % 2 ? Mardun : Thorn;
			Lg::Ground G[2];
			for (Lg::Ground& X : G) { X.bHit = Rnd(0.f, 1.f) > 0.03f; X.Cm = Rnd(-140.f, 110.f); X.LiftCm = Rnd(0.f, 1.f) > 0.6f ? Rnd(0.f, 90.f) : 0.f; }
			const float Room = Rnd(0.f, 1.f) > 0.8f ? Rnd(0.f, 70.f) : 1e9f;
			// the body: by this rule (a boss on the broken-ground rule), or wherever the old snap has it (Mardun: 0 to 30 down)
			const bool bOwn = I % 3 != 0;
			const float Body = bOwn ? Lg::PelvisCm(G, 2, R, Room) : -Rnd(0.f, 30.f);
			if (Body > 0.f || Body < -R.DownCm - 0.01f || (bOwn && -Body > Room + 0.01f)) ++Bad;
			float NoneDown = 0.f;
			for (int K = 0; K < 2; ++K)
			{
				const float Up = Lg::RiseWantCm(G[K], R, Body);
				if (Up < 0.f || Up > R.BendCm + 0.01f) ++Bad;
				if (!Lg::Steps(G[K], R)) { if (Up != 0.f) ++Bad; continue; }
				const float Left = Lg::LeftCm(G[K], Body, Up);
				// a foot whose ground he steps on is never left in it, but for what his knee cannot fold (only where the body is
				// not this rule's); and is on it whenever that ground is not under the body's own sole
				if (bOwn && Left < -0.01f) ++Bad;
				if (!bOwn && Left < -0.01f && Up < R.BendCm - 0.01f) ++Bad;
				if (G[K].Cm >= Body && Up < R.BendCm - 0.01f && std::fabs(Left) > 0.01f) ++Bad;
				NoneDown = std::min(NoneDown, G[K].Cm);
			}
			// the measure of the placed feet is never further off the floor than of the feet as they were (same body)
			const Ft::Foot Raw[2] = { { G[0].bHit, Body - G[0].Cm, Rnd(0.5f, 1.f), G[0].LiftCm }, { G[1].bHit, Body - G[1].Cm, Rnd(0.5f, 1.f), G[1].LiftCm } };
			// (the rise as the pose takes it: sometimes short of the rule's, the clip's own knee already folded)
			const float Took[2] = { Lg::RiseWantCm(G[0], R, Body) * (I % 5 == 0 ? Rnd(0.f, 1.f) : 1.f), Lg::RiseWantCm(G[1], R, Body) * (I % 7 == 0 ? Rnd(0.f, 1.f) : 1.f) };
			const Ft::Foot Set[2] = { Lg::Placed(Raw[0], Took[0], Wz), Lg::Placed(Raw[1], Took[1], Wz) };
			const Ft::Measure A = Ft::Planted(Raw, 2, Wz), B = Ft::Planted(Set, 2, Wz);
			if (!A.bNoFloor && !B.bNoFloor) { ++Cases; if (std::fabs(B.PlantedCm) > std::fabs(A.PlantedCm) + Lg::SetCm + 0.01f) ++Worse; }
			if (!A.bNoFloor && B.bNoFloor) ++Bad;
		}
		Check(Bad == 0, "over 60,000 random pairs of grounds, on both skeletons: the body never up, never past its reach or its legs' room; a rise never under 0 or past the knee's fold; no leg up what he does not step on; a foot on a ground he steps on never left in it (" + std::to_string(Bad) + " broken)");
		Check(Worse == 0 && Cases > 20000, "and the measure of the placed feet, the rise taken whole or cut short by the pose, never reads further off the floor than the measure of the same feet unplaced (past the 0.5 cm a set foot may be in), nor loses a floor it had (" + std::to_string(Worse) + " of " + std::to_string(Cases) + ")");
	}

	// ---- the wiring ----
	const std::string Src = Ue5 + "/LastGod/Source/LastGod/";
	const std::string Run = ReadFile(Src + "Private/LGMardunRuntime.cpp"), Hdr = ReadFile(Src + "Public/LGEnemy.h"), Legs = ReadFile(Src + "Public/LGCore/LGLegs.h");
	{
		Check(Has(Run, "TEXT(\"lg.BossLegs\"), 1,") && Has(Hdr, "bool BossLegsOn() const;")
			&& Has(Run, "if (V <= 0 || !(V >= 2 ? IsBoss() || IsGiant() : Kind == ELGFoeKind::Mardun || Kind == ELGFoeKind::Thornwarden)) return false;"),
			"lg.BossLegs 1: Mardun and the Thornwarden only (2: every boss and giant with drawn legs, 0: none)");
		Check(Has(Run, "return !(M && Cast<ULGAnimInstance>(M->GetAnimInstance()));"), "and never a body whose own AnimBP places its feet already (the raider bodies' ULGAnimInstance)");
		const size_t On = Run.find("bool ALGEnemy::BossLegsOn() const"), Hollow = Run.find("if (Kind == ELGFoeKind::Veyr) return false;", On), Var = Run.find("CVarBossLegs.GetValueOnGameThread()", On);
		Check(On != std::string::npos && Hollow != std::string::npos && Var != std::string::npos && Hollow < Var, "never Veyr, whatever the variable says: the Hollow body draws no legs");
		Check(Has(Run, "RD->LODRenderData[0].ActiveBoneIndices.Contains(static_cast<FBoneIndexType>(LegsBone[3 * K + 2]))") && Has(Run, "Ref.GetParentIndex(LegsBone[3 * K + 1]) == LegsBone[3 * K] && Ref.GetParentIndex(LegsBone[3 * K + 2]) == LegsBone[3 * K + 1]"),
			"and no body whose foot bones skin nothing, or whose thigh, calf and foot are not one chain");
		// the pose: set as the body's pose is finished, in the buffer about to be shown
		const size_t Fin = Run.find("void ULGFoeMeshComponent::FinalizeBoneTransform()"), Flip = Run.find("if (bNeedToFlipSpaceBaseBuffers)", Fin), Call = Run.find("Foe->PlaceLegs(GetEditableComponentSpaceTransforms());", Fin), Sup = Run.find("Super::FinalizeBoneTransform();", Fin);
		Check(Fin != std::string::npos && Flip != std::string::npos && Call != std::string::npos && Sup != std::string::npos && Flip < Call && Call < Sup && Sup - Fin < 1400
			&& Has(Hdr, "virtual void FinalizeBoneTransform() override;") && Has(Hdr, "void PlaceLegs(TArray<FTransform>& Pose);"),
			"the foe's mesh sets his legs in the pose it is about to show, only when there is a new one, before the engine shows it");
		const size_t Place = Run.find("void ALGEnemy::PlaceLegs(TArray<FTransform>& Pose)"), End = Run.find("// ---------------- the probe ----------------", Place);
		const std::string Body = Place != std::string::npos && End != std::string::npos ? Run.substr(Place, End - Place) : std::string();
		Check(Has(Body, "LegsUpCm[0] = LegsUpCm[1] = 0.f;") && Has(Body, "const bool bOn = bLegsOn && GFrameCounter - LegsSaidAt <= 1;") && Has(Body, "if (bIdle || !W || !M || !LegsBones()) { LegsRiseCm[0] = LegsRiseCm[1] = 0.f; return; }"),
			"nothing is touched while no leg is asked for; the legs are on only while the snap's tick says so, frame by frame");
		Check(Has(Body, "LegsSet[K].GapCm = Base + Body - static_cast<float>(Hit.ImpactPoint.Z);") && Has(Body, "LegsSet[K].NormalZ = static_cast<float>(Hit.ImpactNormal.Z);") && Has(Body, "LegsSet[K].ClipCm = static_cast<float>(At.Z) - (Base + Body);")
			&& Has(Body, "LegsSet[K].UpCm = LegsUpCm[K];") && Has(Body, "LegsSetAt = GFrameCounter;"),
			"and each foot is kept as this pass traced and set it (its gap at the body's sole, the clip's bone over the sole, the rise the pose took): the frame as it is drawn");
		Check(Has(Body, "FloorTrace(W, this, Hit, FVector(At.X, At.Y, C.Z + Half), FVector(At.X, At.Y, C.Z - Half - 800.f), FeetQuery()) && !Hit.bStartPenetrating")
			&& Has(Body, "Under = { true, static_cast<float>(Hit.ImpactPoint.Z) - Base, 0.f };") && Has(Body, "const float Want = bOn ? LGCore::Legs::RiseWantCm(Under, Reach, Body) : 0.f;") && Has(Body, "LegsRiseCm[K] = LGCore::Legs::Step(LegsRiseCm[K], Want, Dt);"),
			"each foot's ground traced as the feet measure traces it, under the foot where this frame's clip has it; the rise by the rule, eased");
		Check(Has(Body, "LGCore::Legs::FoldRoomCm(Sc * static_cast<float>(FVector::Dist(Hip, Ankle)), LegsLegCm * Sc)") && Has(Body, "AnimationCore::SolveTwoBoneIK(TA, TB, TC, Knee + Bend.GetSafeNormal() * 40.0, Ankle + UpCS * (Up / Sc), false, 1.0, 1.0);")
			&& Has(Body, "if (J != INDEX_NONE) Put(I, Pose[I].GetRelativeTransform(Was[J]) * Pose[Moved[J]]);") && Has(Body, "LegsUpCm[K] = static_cast<float>(FVector::DotProduct(TC.GetLocation() - Ankle, UpCS)) * Sc;"),
			"the knee folds by two-bone IK, no further than this frame's clip leaves it; what hangs from the leg goes with it; what the pose took is kept for the measure");
		Check(Has(Body, "* CustomTimeDilation;"), "on the boss's own clock (his pace, a hit-stop)");
	}
	{
		const size_t Snap = Run.find("void ALGEnemy::TickFeetSnap(float Dt)"), End = Run.find("// ---------------- his legs on their own ground ----------------", Snap);
		const std::string Body = Snap != std::string::npos && End != std::string::npos ? Run.substr(Snap, End - Snap) : std::string();
		Check(Has(Body, "bLegsOn = BossLegsOn() && !IsDead() && !IsHidden() && bStanding && Lie < 0.05f && FrozenLeft <= 0.f && !MardunDive.Active() && !MardunFinish.Active()\n\t\t&& RiseLeft <= 0.f && SubmergeLeft <= 0.f && Move && Move->IsMovingOnGround() && LegsBones();")
			&& Has(Body, "LegsSaidAt = GFrameCounter;") && Has(Body, "if (!CVarFeetSnap.GetValueOnGameThread()) { bLegsOn = false; return; }"),
			"his legs are placed on his feet on the ground only: not dead, hidden, lying, frozen, in the dive, the beatdown or the air");
		const size_t Old = Body.find("if (!bGround)\n\t{"), New = Body.find("else if (bFeet && bLegsOn)"), Ground = Body.find("else if (bFeet && !bNoFloor)");
		Check(Old != std::string::npos && New != std::string::npos && Ground != std::string::npos && Old < New && New < Ground
			&& Has(Body, "Under[K] = { FootSeen[K].bHit, Drop - FootSeen[K].GapCm, FootSeen[K].LiftCm };") && Has(Body, "Want = LGCore::Legs::PelvisCm(Under, 2, Reach);")
			&& Has(Body, "if (Want < -1.f) Want = LGCore::Legs::PelvisCm(Under, 2, Reach, LegRoomCm(Drop));"),
			"Mardun's body stays on the rule b13 proved (the old snap comes first); a boss on the broken-ground rule comes down to the lower foot's ground, by the grounds under his feet, his knees and shins kept");
		Check(Has(Body, "-FMath::Clamp(Bare - FeetSnapCm, 0.f, FeetSnapMaxCm)") && Has(Run, "if (Spread && bLegs) *Spread = Mb.SpreadCm;") && Has(Run, "if (Bare) *Bare = Mb.PlantedCm;"),
			"the old rule's snap reads the grounds (the bare measure, the spread), never the placed feet");
		Check(Has(Body, "PlantedCached = Planted + (FeetSnapCm - Was);\n") && Has(Body, "if (bFeetAsSet || (bGround && bLegsOn)) PlantedCached = Planted;"),
			"the probe's reading takes the body's move as before (Mardun with no foot set up: b25's numbers to the bit), but for feet read as the pose pass set them, and for a body on the legs' own rule: its move is the legs' to take");
		Check(Has(Body, "if (BossLegsOn() && !bLegsOrdered) { GetMesh()->AddTickPrerequisiteActor(this); bLegsOrdered = true; }") && Has(Body, "if (bLegsOn && LegsPassAt == GFrameCounter) ++LegsLate;"),
			"his mesh ticks after him, so the legs are set to the body's height as this frame's snap leaves it; a frame the other way round is counted");
		Check(Legs.find("constexpr float DownShare = 0.30f, UpShare = 0.24f;") != std::string::npos && Thorn.DownCm <= Ft::GroundDownCm && Mardun.DownCm <= Ft::GroundDownCm
			&& Has(Body, ": FMath::Clamp(BodyDropCm(), bGround ? -LGCore::Feet::GroundDownCm : -FeetSnapMaxCm, 0.f);"),
			"the body's reach down stays within what the snap takes up from another owner (60 cm)");
	}
	{
		// the measure: the placed feet
		const size_t Fn = Run.find("bool ALGEnemy::PlantedFootCm("), End = Run.find("float ALGEnemy::FeetOverFloorCm(", Fn);
		const std::string Body = Fn != std::string::npos && End != std::string::npos ? Run.substr(Fn, End - Fn) : std::string();
		const size_t Mb = Body.find("const LGCore::Feet::Measure Mb = LGCore::Feet::Planted(Seen, 2, WalkableZ);"), Set = Body.find("Seen[K] = LGCore::Legs::Placed(Seen[K], Up, WalkableZ);"), Ms = Body.find("const LGCore::Feet::Measure Ms = LGCore::Feet::Planted(Seen, 2, WalkableZ);"),
			Rec = Body.find("Seen[K] = { LegsSet[K].bHit, LegsSet[K].GapCm, LegsSet[K].NormalZ }; BoneOverSole[K] = LegsSet[K].ClipCm;");
		Check(Mb != std::string::npos && Set != std::string::npos && Ms != std::string::npos && Rec != std::string::npos && Mb < Rec && Rec < Set && Set < Ms && Has(Body, "const bool bLegs = BossLegsOn();")
			&& Has(Body, "const bool bSet = bLegs && GFrameCounter - LegsSetAt <= 1 && (LegsSet[0].UpCm >= LGCore::Legs::SetCm || LegsSet[1].UpCm >= LGCore::Legs::SetCm);") && Has(Body, "const float Up = bSet ? LegsSet[K].UpCm : LegsUp[K];") && Has(Body, "FootSeen[K].LeftCm = Seen[K].GapCm + Up;"),
			"the feet probe measures the placed feet: where a leg has set a foot up, each foot as the pose pass traced and set it on the last frame drawn, the rise its leg took in its gap; after the bare measure the snap reads, before the measure the probe reads; with no foot set up, by the traces and the numbers as before");
		Check(Has(Body, "float BoneOverSole[2] = { static_cast<float>(FootSeen[0].At.Z) - Sole - LegsUp[0], static_cast<float>(FootSeen[1].At.Z) - Sole - LegsUp[1] };") && !Has(Body, "static_cast<float>(FootSeen[1].At.Z) - Sole }")
			&& Has(Body, "const float LegsUp[2] = { bLegs ? LegsUpCm[0] : 0.f, bLegs ? LegsUpCm[1] : 0.f };"),
			"what the clip lifts is read from the clip's own bone heights (the placed bones less the rise): a rise is no lift");
		Check(Has(Run, "TEXT(\", set %.1f cm up by its leg: %.1f cm %s it\")") && Has(Run, "TEXT(\"FeetProbe: %s legs placed (lg.BossLegs): each foot up to %.1f cm up onto its ground, the knee folding %.1f cm at most (leg %.1f cm); the body %s\")")
			&& Has(Run, "TEXT(\"FeetProbe: %s legs not placed (%s)\")") && Has(Run, "TEXT(\"FeetProbe: %s legs set_frames=%d most_up_cm=%.1f late_frames=%d\")"),
			"the lines say it: each foot's rise and what it leaves, the reach once a fight, the frames a leg set a foot up");
		Check(Has(Hdr, "float GapCm = 0.f, NormalZ = 1.f, BoneOverCm = 0.f, LiftCm = 0.f, PoseCm = 0.f, UpCm = 0.f, LeftCm = 0.f;") && Has(Run, "FMath::Abs(Ft.LeftCm), Ft.LeftCm < 0.f ? TEXT(\"under\") : TEXT(\"over\")"),
			"a foot's line keeps its gap as traced (the body's sole less the surface); the rise and what it leaves beside it");
	}

	std::printf("legs: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
