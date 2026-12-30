// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// (the sweep s4 ): Veyr's and the Thornwarden's feet on broken ground (LGCore/LGFeet.h: Lift, InCm, GroundWantCm), and
// the wiring in ALGEnemy, the gate and the data. The numbers are the s4 logs' own, each foot as the probe's line names
// it: its gap (the sole less the surface, the body's drop in it), the surface's normal z, the bone's height over the
// sole (the line's "the bone N cm over it" less the gap). Mardun keeps the rule b13 proved (lg.FeetGround 1 leaves him
// out). (a stride's lift measured from a planted bone's height, not from a foot the pose holds low; the knees and shins
// over what holds him; the probe's worst runs; lg.FeetGround 1 the Thornwarden only, Veyr off it since b37) Run by
// Tests/run-tests.sh: feet-ground-tests <ue5>.
#include "LGCore/LGFeet.h"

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
static bool Near(float A, float B) { return std::fabs(A - B) < 0.05f; }

namespace Ft = LGCore::Feet;
static const float Wz = 0.71f; // (a foe's walkable floor, the engine's 44.8 degrees)

// two feet as a probe line names them, the pose read from the bones (AnkleCm 0: not known)
struct Pair
{
	Ft::Foot F[2];
	Pair(float GapL, float NzL, float BoneL, float GapR, float NzR, float BoneR, float AnkleCm)
	{
		F[0] = { true, GapL, NzL };
		F[1] = { true, GapR, NzR };
		const float Bone[2] = { BoneL, BoneR };
		Ft::Lift(F, Bone, AnkleCm, 2);
	}
	// at the capsule's own height: the body's drop taken out of the gaps
	Pair Capsule(float DropCm) const { Pair P = *this; for (Ft::Foot& G : P.F) G.GapCm -= DropCm; return P; }
	// the measure once the body is at Want (cm, 0 or negative) under the capsule
	float After(float Want) const { Pair P = *this; for (Ft::Foot& G : P.F) G.GapCm += Want; return Ft::Planted(P.F, 2, Wz).PlantedCm; }
	float Now() const { return Ft::Planted(F, 2, Wz).PlantedCm; }
};

int main(int Argc, char** Argv)
{
	const std::string Ue5 = Argc > 1 ? Argv[1] : ".";
	// ---- the measure, with no pose given, is the measure as it was (Mardun, and every boss with lg.FeetGround 0) ----
	{
		const Ft::Foot F[2] = { { true, 0.4f, 1.f }, { true, -12.f, 1.f } };
		Check(Near(Ft::Planted(F, 2, Wz).PlantedCm, -12.f) && Near(Ft::InCm(F[1]), -12.f), "no lift given: a surface over the sole reads as before");
		const Ft::Foot G[2] = { { true, 22.f, 1.f }, { true, 6.f, 1.f } };
		Check(Near(Ft::Planted(G, 2, Wz).PlantedCm, 6.f), "and the higher floor still counts (a foot over a dip is not off the ground)");
	}
	// ---- a stride's lifted foot: the bone over the other foot's ----
	{
		// game.log:2378, Veyr chase: foot_l 3.5 cm under the terrain (bone 31.1 over the sole), foot_r 15.1 under (bone 75.1)
		const Pair P(-3.5f, 0.99f, 31.1f, -15.1f, 0.99f, 75.1f, 0.f);
		Check(Near(P.F[0].LiftCm, 0.f) && Near(P.F[1].LiftCm, 44.f) && Near(P.Now(), -3.5f), "2378: foot_r's bone 44 cm over foot_l's is not 15.1 cm in the ground; foot_l's 3.5 is the reading");
		// game.log:2373: foot_l 6.0 over (bone 33.0), foot_r 17.1 under (bone 49.9): in it by 0.2
		const Pair Q(6.f, 1.f, 33.f, -17.1f, 0.99f, 49.9f, 0.f);
		Check(Near(Q.Now(), -0.2f), "2373: a foot lifted 16.9 cm over a surface 17.1 cm over the sole is in it by 0.2, not 17.1");
		// game.log:2450: foot_l 23.0 under a mossy rock (bone 58.7), foot_r 4.4 under the terrain (bone 33.2)
		const Pair R(-23.f, 0.99f, 58.7f, -4.4f, 0.99f, 33.2f, 0.f);
		Check(Near(R.Now(), -4.4f), "2450: the foot over the rock is lifted 25.5 cm; the planted one reads 4.4");
	}
	// ---- a hop: both feet off the sole. With the reference pose's foot height, each bone over a planted one ----
	{
		// game.log:2342, Veyr's windup: foot_l 9.8 under the snow bank's side (normal z 0.55, bone 102.9 over the sole), foot_r
		// 43.0 under its top (0.90, bone 87.5). A planted bone of his stands 29-36 cm over the sole (2225-2230, 2373-2381)
		const Pair Bare(-9.8f, 0.55f, 102.9f, -43.f, 0.90f, 87.5f, 0.f);
		Check(Near(Bare.Now(), -43.f), "2342 without the reference pose: 43 cm under, as s4 read it (the bones agree within 15.4 cm: no stride tells it)");
		const Pair Hop(-9.8f, 0.55f, 102.9f, -43.f, 0.90f, 87.5f, 31.f);
		Check(Near(Hop.F[1].LiftCm, 87.5f - 31.f - Ft::TolCm) && Near(Hop.Now(), -1.5f), "with it (31 cm): foot_r's sole is 56.5 cm over the sole, 41.5 counted, in the bank by 1.5");
		// game.log:2266 (windup): foot_l 15.4 over the terrain (bone 74.7), foot_r 25.0 under the bank (0.92, bone 71.4)
		const Pair Hop2(15.4f, 1.f, 74.7f, -25.f, 0.92f, 71.4f, 31.f);
		Check(Near(Hop2.Now(), 0.f), "2266: 25 cm \"under\" the bank in a hop reads 0");
		// game.log:2621 (recover): foot_l 27.0 under the bank (0.90, bone 151.2), foot_r 9.1 over the terrain (151.6)
		const Pair Up(-27.f, 0.90f, 151.2f, 9.1f, 0.99f, 151.6f, 31.f);
		Check(Near(Up.Now(), 0.f), "2621: both bones 151 cm over the sole are not 27 cm in the bank");
		// a reference pose off by the gate's line lets no sink through: a planted foot (bone 31) 20 cm in a bank, the pose
		// read 15 cm low (16)
		const Pair Sunk(-20.f, 0.95f, 31.f, 30.f, 1.f, 31.f, 16.f);
		Check(Near(Sunk.F[0].LiftCm, 0.f) && Near(Sunk.Now(), -20.f), "a reference pose 15 cm low still reads a planted foot 20 cm in a bank as 20");
		const Pair Low(-20.f, 0.95f, 31.f, 30.f, 1.f, 31.f, 0.f);
		Check(Near(Low.Now(), Sunk.Now()), "(as with no reference pose)");
	}
	// ---- a foot the pose holds low is no planted foot to measure the other's lift from ----
	{
		// its bone 9 cm over a planted one's puts its sole 16 cm in. From the planted height (31 less the gate's 15 at
		// the lowest) the lift is 24: in by 1. (The rest is the gate's own 15 the reference pose is held to, as for a
		// hop)
		const Pair P(0.f, 1.f, 11.f, -25.f, 0.95f, 40.f, 31.f);
		const float Bones[2] = { 11.f, 40.f }, Planted[2] = { 33.f, 75.f }, Hop[2] = { 88.f, 103.f };
		Check(Near(Ft::PlantCm(Bones, 31.f, 2), 16.f) && Near(Ft::PlantCm(Planted, 31.f, 2), 33.f) && Near(Ft::PlantCm(Hop, 31.f, 2), 46.f) && Near(Ft::PlantCm(Bones, 0.f, 2), 11.f),
			"the planted height: the lowest bone, held within 15 cm of the reference pose's (16 here; 33 in a stride, 46 in a hop; none known: the lowest)");
		Check(Near(P.F[1].LiftCm, 24.f) && Near(P.Now(), -1.f), "the review's case: foot_r lifted 24 cm, in the bank by 1 (before: lifted 29, in it by 0)");
		// its bone is under a planted one's, so it is no higher than a planted foot: 30 in, a failure
		const Pair G(0.f, 1.f, -4.6f, -30.f, 0.95f, 14.f, 31.f);
		Check(Near(G.F[1].LiftCm, 0.f) && Near(G.Now(), -30.f) && -G.Now() > Ft::TolCm, "a foot over a bank beside one the pose holds low: 30 cm in, over the gate's 15 (before: 11.4)");
		// the bound, for every pair of bones and every reference pose: a lift is never more than the bone over a planted
		// foot held 15 cm low, nor less than over one held 15 cm high; with no reference pose the lift between the feet
		std::srand(1049);
		int Bad = 0;
		for (int K = 0; K < 20000; ++K)
		{
			auto U = []() { return static_cast<float>(static_cast<double>(std::rand()) / static_cast<double>(RAND_MAX)); };
			const float B0 = -20.f + 160.f * U(), B1 = -20.f + 160.f * U(), A = (K % 4 == 0) ? 0.f : 3.f + 60.f * U();
			Ft::Foot F[2] = { { true, 0.f, 1.f }, { true, 0.f, 1.f } };
			const float Bone[2] = { B0, B1 };
			Ft::Lift(F, Bone, A, 2);
			for (int I = 0; I < 2; ++I)
			{
				const float Lo = std::fmin(B0, B1);
				if (A > 0.f && (F[I].LiftCm > std::fmax(0.f, Bone[I] - (A - Ft::TolCm)) + 1e-3f || F[I].LiftCm < std::fmax(0.f, Bone[I] - A - Ft::TolCm) - 1e-3f)) ++Bad;
				if (A == 0.f && std::fabs(F[I].LiftCm - (Bone[I] - Lo)) > 1e-3f) ++Bad;
				if (F[I].PoseCm > 0.f || (A > 0.f && std::fabs(F[I].PoseCm - std::fmin(0.f, Bone[I] - A)) > 1e-3f) || (A == 0.f && F[I].PoseCm != 0.f)) ++Bad;
			}
		}
		Check(Bad == 0, "every lift between the bone over a planted foot 15 cm high and 15 cm low; none known: between the feet, as before (" + std::to_string(Bad) + " off)");
		// a stride as s4 logged them is read as before: a planted bone within 15 cm of the reference pose's is the base
		const Pair S(-3.5f, 0.99f, 31.1f, -15.1f, 0.99f, 75.1f, 31.f);
		Check(Near(S.F[1].LiftCm, 44.f) && Near(S.Now(), -3.5f), "2378 with the reference pose: as without it");
	}
	// ---- the body on broken ground (GroundWantCm, at the capsule's own height) ----
	{
		// game.log:2291, Veyr on the mossy rock StaticMeshActor_548: feet 54.1 and 43.7 cm over the terrain beside it,
		// the body 8.0 down; bones 43.1 and 36.2 over the sole
		const Pair P = Pair(54.1f, 0.98f, 43.1f, 43.7f, 0.98f, 36.2f, 0.f).Capsule(-8.f);
		const float W = Ft::GroundWantCm(P.F, 2, Wz);
		Check(Near(W, -51.7f) && Near(P.After(W), 0.f), "2291: the body comes down 51.7 cm off the rock's height, the lower foot onto the terrain");
		Check(std::fabs(P.F[0].GapCm - P.F[1].GapCm) > 10.f, "(the feet disagree by 10.4 cm: the snap's old rule, within FeetAgreeCm 12 and SnapMaxCm 30, left him there)");
		// game.log:2341, on the snow hill and the terrain: 55.5 and 55.4 over, the body 8.0 down
		const Pair H = Pair(55.5f, 0.88f, -4.6f, 55.4f, 1.f, 14.9f, 0.f).Capsule(-8.f);
		Check(Near(Ft::GroundWantCm(H.F, 2, Wz), -Ft::GroundDownCm), "2341: no further than GroundDownCm (60: his 45 cm step and the gate's 15)");
		// the same with the reference pose: foot_l's bone is 4.6 cm under the sole where a planted one is 31 over, so its
		// sole is 35.6 cm lower than the capsule's: the body comes down no more than takes that foot 15 into the hill
		const Pair HP = Pair(55.5f, 0.88f, -4.6f, 55.4f, 1.f, 14.9f, 31.f).Capsule(-8.f);
		Check(Near(HP.F[0].PoseCm, -35.6f) && Near(Ft::GroundWantCm(HP.F, 2, Wz), -(63.5f - 35.6f + Ft::TolCm)), "2341 with the pose: down 42.9, not onto a foot the pose already holds low");
		// game.log:2451: foot_l 8.1 under the embankment's side (0.52), foot_r 21.0 over the terrain, the body 0.8 down
		const Pair S = Pair(-8.1f, 0.52f, 41.7f, 21.f, 0.96f, 41.6f, 0.f).Capsule(-0.8f);
		const float WS = Ft::GroundWantCm(S.F, 2, Wz);
		Check(Near(WS, -7.8f) && Near(S.After(WS), 14.f), "2451: no foot more than 15 cm into a bank's side: down 7.8, 14.0 over");
		// game.log:2225 (a dodge at frame 568, the body left 11.9 down): foot_l 10.1 under, foot_r 15.5 under (bone 13.6 over)
		const Pair D = Pair(-10.1f, 1.f, 35.6f, -15.5f, 1.f, 49.2f, 0.f).Capsule(-11.9f);
		const float WD = Ft::GroundWantCm(D.F, 2, Wz);
		Check(Near(WD, 0.f) && Near(D.After(WD), 0.f), "2225: on flat terrain the body goes back up to the capsule, the feet on it");
		// never above the capsule: a planted foot 25 cm in a bank (the s4 line 2621's numbers with no hop)
		const Pair In = Pair(-25.f, 0.92f, 31.f, 15.f, 1.f, 31.f, 0.f);
		Check(Ft::GroundWantCm(In.F, 2, Wz) <= 0.f && Near(Ft::GroundWantCm(In.F, 2, Wz), 0.f), "a foot in a bank: the body stays at the capsule, never above it");
		// no floor under his feet (sides only): back to the capsule
		const Pair Sd = Pair(-5.f, 0.4f, 31.f, -6.f, 0.4f, 31.f, 0.f);
		Check(Near(Ft::GroundWantCm(Sd.F, 2, Wz), 0.f), "sides only: no floor, the capsule's height");
		const Pair Dr = Pair(-6.3f, 0.45f, 23.7f, 35.4f, 1.f, 29.4f, 0.f).Capsule(-3.f);
		const float WR = Ft::GroundWantCm(Dr.F, 2, Wz);
		Check(Near(WR, -11.7f) && Dr.After(WR) > Ft::TolCm, "4766: one foot against the drum's side, the other over the floor: down 11.7, still 26.7 over (the gate fails it, as it should)");
		// game.log:4541, the hearth's edge: foot_l 34.5 over the temple floor, foot_r 16.1 under the ring's side (0.42)
		const Pair E = Pair(34.5f, 1.f, 40.2f, -16.1f, 0.42f, 40.5f, 0.f);
		Check(Ft::GroundWantCm(E.F, 2, Wz) > -1.f && E.After(Ft::GroundWantCm(E.F, 2, Wz)) > Ft::TolCm, "4541: a foot already in the ring's side: the body stays, 34.5 over");
	}
	// ---- the knees and shins over what holds him (ShinRoomCm, GroundWantCm's RoomCm) ----
	{
		Check(Near(Ft::ShinClearCm(65.25f), 9.79f) && Near(Ft::ShinClearCm(94.5f), 14.18f), "a leg's half-thickness: 0.15 of the capsule's radius (Veyr 9.8 cm, the Thornwarden 14.2)");
		const Pair P = Pair(54.1f, 0.98f, 43.1f, 43.7f, 0.98f, 36.2f, 0.f).Capsule(-8.f);
		Check(Near(Ft::GroundWantCm(P.F, 2, Wz, 1e9f), -51.7f), "no legs measured: 2291 as before, down 51.7");
		// a rock under his shins (a made-up one, the s4 lines trace only the feet): its top 2 cm over the capsule's foot under
		// the middle of foot_l's shin, the shin's middle 50 cm over the sole: the body comes down 50 - 2 - 9.8 = 38.2 cm
		const Ft::Shin Legs[4] = { { true, -2.f, 50.f }, { true, 40.f, 80.f }, { false, 0.f, 0.f }, { true, 52.f, 48.f } };
		const float Room = Ft::ShinRoomCm(Legs, 4, Ft::ShinClearCm(65.25f));
		Check(Near(Room, 38.21f) && Near(Ft::GroundWantCm(P.F, 2, Wz, Room), -38.21f), "a rock under a shin: down only until the shin, its half-thickness kept, meets the rock's top");
		Check(Near(Ft::GroundWantCm(P.F, 2, Wz, 0.f), 0.f) && Near(Ft::GroundWantCm(P.F, 2, Wz, -5.f), 0.f), "a shin already at the rock: the body stays at the capsule, never above it");
		const Ft::Shin Clear[2] = { { true, 51.7f, 60.f }, { false, 0.f, 0.f } };
		Check(Near(Ft::GroundWantCm(P.F, 2, Wz, Ft::ShinRoomCm(Clear, 2, 9.8f)), -51.7f), "over the ground beside the rock the legs allow all of it");
		const Ft::Shin None[2] = {};
		Check(Ft::ShinRoomCm(None, 2, 9.8f) > 1e8f, "nothing traced: no limit");
	}
	{
		Ft::Runs R;
		int Lines = 0;
		auto Run = [&](float Cm, int Frames) { for (int I = 0; I < Frames; ++I) Lines += R.Frame(Cm + 0.1f * I, true) >= 0; R.Frame(0.f, false); };
		Run(20.f, 15);   // idle on the hearth at his spawn, 15 frames
		Run(8.f, 3); Run(9.f, 2); Run(10.f, 4);
		Run(54.7f, 6);   // the column drum, game.log:4766
		Run(30.f, 3);
		Run(7.6f, 2);    // a small one, once five are kept: kept out
		int Order[Ft::Runs::Keep];
		const int N = R.Worst(Order);
		Check(N == 5 && Near(R.Cm[Order[0]], 55.2f) && R.Frames[Order[0]] == 6 && Near(R.Cm[Order[1]], 30.2f) && Near(R.Cm[Order[2]], 21.4f) && R.Frames[Order[2]] == 15 && Near(R.Cm[Order[3]], 10.3f) && Near(R.Cm[Order[4]], 9.1f),
			"the five worst runs, worst first, each with its frames: the drum's 55.2 over 6 frames first, the spawn's 21.4 over 15 third");
		Check(Lines == 15 + 3 + 2 + 4 + 6 + 3, "a line only as a kept run gets worse (" + std::to_string(Lines) + ")");
		Ft::Runs Q;
		Q.Frame(20.f, true); Q.Frame(25.f, true); Q.Frame(0.f, false); Q.Frame(20.f, true);
		Check(Q.N == 2 && Near(Q.Cm[0], 25.f) && Q.Frames[0] == 2 && Q.Frames[1] == 1, "a frame that does not count ends the run");
	}
	// ---- the body in the air of his own leap ---- Mardun's old rule, frame by frame at 30 fps: on the heaved slab the
	// snap had eased his body 21.2 cm down (StaticMeshActor_486, his capsule held 40 cm out); the smash's tell (1.0 s
	// on his feet) and its flight (0.85 s) are not the snap's; on the landing frame on the flat lake ice, the leap
	// still running, the probe reads his soles at the capsule's 2.2 cm over its floor plus the body's drop. The log:
	// 19.0 cm under, body -21.2, spread 0, mode 1
	{
		const float Dt = 1.f / 30.f, HoverCm = 2.2f, SlabDrop = -21.2f;
		auto Interp = [](float Cur, float Tgt, float D, float Speed) { const float Dist = Tgt - Cur; if (Dist * Dist < 1e-8f) return Tgt; return Cur + Dist * std::min(std::max(D * Speed, 0.f), 1.f); };
		// a leap: Tell frames on his feet, Air frames falling; returns the body's drop on the landing frame (the move still on)
		auto Leap = [&](bool bGroundRule, int Tell, int Air, float Drop, float* TellDrop)
		{
			for (int I = 0; I < Tell; ++I)
				if (Ft::LeapAirBodyBack(bGroundRule, true, false)) Drop = Interp(Drop, 0.f, Dt, 20.f); // (never: on his feet the move's frames are the move's)
			if (TellDrop) *TellDrop = Drop;
			for (int I = 0; I < Air; ++I)
				if (Ft::LeapAirBodyBack(bGroundRule, true, true)) Drop = Interp(Drop, 0.f, Dt, Drop < 0.f ? 20.f : 8.f);
			return Drop;
		};
		float TellDrop = 0.f;
		const float Smash = Leap(false, 30, 26, SlabDrop, &TellDrop);
		const float Reading = HoverCm + Smash;
		Check(Near(TellDrop, SlabDrop), "through the tell on his feet the body keeps the drop the snap gave it (b13's rule)");
		Check(Reading >= -Ft::TolCm && Reading <= Ft::TolCm && std::fabs(Smash) < 0.5f,
			"b17-kite's landing: the body back at its capsule after the smash's 0.85 s in the air, his soles " + std::to_string(Reading) + " cm off the ice (the log: -19.0; 15 at most)");
		const float Hop = Leap(false, 0, 4, SlabDrop, nullptr);
		Check(HoverCm + Hop >= -Ft::TolCm, "and after a reposition cut to four frames in the air (" + std::to_string(HoverCm + Hop) + " cm)");
		Check(!Ft::LeapAirBodyBack(false, false, true) && !Ft::LeapAirBodyBack(false, true, false), "only his own leap, only in the air: a fall or a knock off a ledge is not the snap's");
		Check(!Ft::LeapAirBodyBack(true, true, true), "the broken-ground rule's bosses already have the air (bAirOwn), unchanged");
		Check(Near(HoverCm + SlabDrop, -19.f), "without it the landing reads -19.0 cm, b17-kite's deepest");
	}
	// ---- a stride's lifted foot on Mardun's measure ---- Mardun's old rule, each frame as its line names it the gap,
	// the normal z, and the bone over the sole (the line's "the bone N cm over it" less the gap). The probe's reading
	// is the measure the snap made, plus the snap's move on that frame: on :1874 the body went from -4.2 to -1.4 cm
	// (eased to its capsule at 20/s, 30 fps), so the reading is the measured foot's -19.0 plus 2.8; on :1876 the body
	// was at its capsule already
	{
		// the measure as ALGEnemy::PlantedFootCm takes it off lg.FeetGround: with no pose, or with the stride's lift when that
		// keeps the bare measure's floor (StrideKeepsFloor)
		auto Stride = [](Ft::Foot* F, const float* Bone, float AnkleCm, bool bStride)
		{
			const Ft::Measure Mb = Ft::Planted(F, 2, Wz);
			if (!bStride) return Mb;
			Ft::Foot L[2] = { F[0], F[1] };
			Ft::StrideLift(L, Bone, AnkleCm, 2);
			if (!Ft::StrideKeepsFloor(Mb, Ft::Planted(L, 2, Wz))) return Mb;
			F[0] = L[0];
			F[1] = L[1];
			return Ft::Planted(F, 2, Wz);
		};
		// the reading: the measure with the stride's lift or with no pose, plus the snap's move
		auto Read = [&Stride](float GapL, float NzL, float BoneL, float GapR, float NzR, float BoneR, float AnkleCm, bool bStride, float MoveCm)
		{
			Ft::Foot F[2] = { { true, GapL, NzL }, { true, GapR, NzR } };
			const float Bone[2] = { BoneL, BoneR };
			return Stride(F, Bone, AnkleCm, bStride).PlantedCm + MoveCm;
		};
		// the broken-ground rule's measure (Lift, with the hop) of the same feet, for the comparisons below
		auto ReadLift = [](float GapL, float NzL, float BoneL, float GapR, float NzR, float BoneR, float AnkleCm)
		{
			Ft::Foot F[2] = { { true, GapL, NzL }, { true, GapR, NzR } };
			const float Bone[2] = { BoneL, BoneR };
			Ft::Lift(F, Bone, AnkleCm, 2);
			return Ft::Planted(F, 2, Wz).PlantedCm;
		};
		const float Dt = 1.f / 30.f;
		auto Interp = [](float Cur, float Tgt, float D, float Speed) { const float Dist = Tgt - Cur; if (Dist * Dist < 1e-8f) return Tgt; return Cur + Dist * std::min(std::max(D * Speed, 0.f), 1.f); };
		// :1874 foot_l (measured) 19.0 under StaticMeshActor_432 [SM_ice_cliff] (0.75, the bone 77.2 over it), foot_r 2.0 under
		// the lake ice (1.00, 36.7); :1876 foot_l 17.5 under the slab (0.75, 64.6), foot_r 2.1 over the ice (1.00, 44.6)
		const float L1[6] = { -19.f, 0.75f, 96.2f, -2.f, 1.f, 38.7f }, L2[6] = { -17.5f, 0.75f, 82.1f, 2.1f, 1.f, 42.5f };
		const float Move1 = Interp(-4.2f, 0.f, Dt, 20.f) - -4.2f;
		Check(Near(Move1, 2.8f), "the replay: on :1874 the snap eased the body from -4.2 to -1.4 cm, the line's \"body -1.4\" (" + std::to_string(Move1) + ")");
		const float Bare1 = Read(L1[0], L1[1], L1[2], L1[3], L1[4], L1[5], 0.f, false, Move1), Bare2 = Read(L2[0], L2[1], L2[2], L2[3], L2[4], L2[5], 0.f, false, 0.f);
		Check(Near(Bare1, -16.2f) && Near(Bare2, -17.5f) && Bare2 < -Ft::TolCm,
			"with no pose the measure reads as b18-kite logged it: 16.2 and 17.5 cm under, past the gate's 15 (" + std::to_string(Bare1) + ", " + std::to_string(Bare2) + ")");
		bool bAll = true;
		std::string Said;
		for (const float Ankle : { 0.f, 20.f, 30.f, 38.7f, 45.f, 55.f, 64.f })
		{
			const float S1 = Read(L1[0], L1[1], L1[2], L1[3], L1[4], L1[5], Ankle, true, Move1), S2 = Read(L2[0], L2[1], L2[2], L2[3], L2[4], L2[5], Ankle, true, 0.f);
			bAll = bAll && Near(S1, 0.8f) && S2 >= -0.05f && S2 <= 2.15f;
			Said += " " + std::to_string(S1) + "/" + std::to_string(S2);
		}
		Check(bAll, "with the stride's lift: foot_l's bone 57.5 and 39.6 cm over foot_r's clears the slab's 19.0 and 17.5, and foot_r on the ice is the reading: +0.8, and 0.0 (the lifted foot touching the slab at most) to foot_r's own 2.1, whatever his reference pose's ankle up to 64 cm:" + Said);
		{
			Ft::Foot F[2] = { { true, L2[0], L2[1] }, { true, L2[3], L2[4] } };
			const float Bone[2] = { L2[2], L2[5] };
			Ft::StrideLift(F, Bone, 0.f, 2);
			Check(Near(F[0].LiftCm, 82.1f - 42.5f - Ft::HeelCm) && Near(F[1].LiftCm, 0.f), "foot_l lifted 24.6 cm (its bone 39.6 over foot_r's, less a heel's 15), foot_r none: the planted foot is the lower bone");
		}
		// the snap on those frames is the snap b13 proved: it reads the feet with no pose, and they disagree by more than 12 cm
		// (the slab's skirt under one foot), so it leaves the body at its capsule, as the lines show (body -1.4, then -0.0)
		{
			Ft::Foot B[2] = { { true, L1[0], L1[1] }, { true, L1[3], L1[4] } }, S[2] = { { true, L1[0], L1[1] }, { true, L1[3], L1[4] } };
			const float Bone[2] = { L1[2], L1[5] };
			Ft::StrideLift(S, Bone, 0.f, 2);
			Ft::Foot B2[2] = { { true, L2[0], L2[1] }, { true, L2[3], L2[4] } };
			const float AgreeCm = 12.f; // (ALGEnemy::FeetAgreeCm, pinned in Tests/LGMardunFightTests.cpp)
			Check(Near(Ft::Planted(B, 2, Wz).SpreadCm, 17.f) && Near(Ft::Planted(S, 2, Wz).SpreadCm, 17.f) && Near(Ft::Planted(B2, 2, Wz).SpreadCm, 19.6f) && Ft::Planted(B2, 2, Wz).SpreadCm > AgreeCm,
				"the floors under his feet spread 17.0 and 19.6 cm with the pose or without: broken ground to the old snap, which wants the body at its capsule");
		}
		// every other Mardun line in the batch's runs (to b18) reads as it did, but one: the stride's lift changes only
		// a foot whose bone is more than a heel's 15 cm over the planted one.
		bAll = true;
		for (const float Ankle : { 0.f, 30.f, 40.f, 50.f, 60.f }) bAll = bAll && Near(Read(-19.f, 1.f, 57.f, -19.f, 1.f, 203.3f, Ankle, true, 0.f), -19.f);
		Check(bAll && Near(ReadLift(-19.f, 1.f, 57.f, -19.f, 1.f, 203.3f, 30.f), -7.f), "b17-kite's landing still reads 19.0 cm under at every ankle (Lift with the hop: 7.0): a body under the floor reads as deep as its lowest foot");
		// b18-nohook deepest (chase@215.4s): foot_l 10.7 under a heaved slab's top (StaticMeshActor_430, 0.98, bone 48.9 over it),
		// foot_r 0.0 over the ice (60.2): both bones at a planted foot's height
		bAll = true;
		for (const float Ankle : { 0.f, 30.f, 40.f, 50.f, 60.f }) bAll = bAll && Near(Read(-10.7f, 0.98f, 59.6f, 0.f, 1.f, 60.2f, Ankle, true, 0.f), -10.7f);
		Check(bAll && Near(ReadLift(-10.7f, 0.98f, 59.6f, 0.f, 1.f, 60.2f, 30.f), 0.f), "b18-nohook's 10.7 cm in a slab with both feet planted reads 10.7 at every ankle (Lift with the hop at 30: 0.0)");
		// foot_l (measured) 16.0-19.2 under the tundra rock StaticMeshActor_455 (0.95), its bone 13.1 down to 1.9 cm
		// over foot_r's on the ice: a foot coming down into the rock, under a heel's height over the other. Read as
		// they were (Lift with no ankle: 2.9 cm for the first)
		const float B16[5][3] = { { -16.f, 54.6f, 61.8f }, { -17.1f, 51.4f, 62.1f }, { -18.f, 48.1f, 62.5f }, { -18.7f, 44.6f, 62.9f }, { -19.2f, 41.7f, 63.3f } };
		bAll = true;
		for (const auto& W : B16)
			for (const float Ankle : { 0.f, 40.f, 60.f })
				bAll = bAll && Near(Read(W[0], 0.95f, W[1] - W[0], 4.3f, 1.f, W[2] - 4.3f, Ankle, true, 0.f), W[0]);
		Check(bAll && Near(ReadLift(-16.f, 0.95f, 70.6f, 4.3f, 1.f, 57.5f, 0.f), -2.9f), "b16-kite's five warnings on the tundra rock read 16.0-19.2 cm under as they did (a stride's 2-13 cm is a heel's, not a lift)");
		// That one was the burst's case too: a foot kicked high over a prop
		Check(Near(Read(0.f, 1.f, 61.5f, -12.5f, 0.99f, 195.9f, 0.f, false, 1.4f), -11.1f) && Near(Read(0.f, 1.f, 61.5f, -12.5f, 0.99f, 195.9f, 0.f, true, 1.4f), 1.4f),
			"b13-kite's deepest 11.1 cm was a foot lifted 134 cm over a beam: +1.4 now (foot_l on the ice the reading)");
		// bounds over 20000 random pairs (floors and sides within PropCm of the sole): never deeper than with no pose, no foot
		// lifted more than the broken-ground rule's Lift lifts it, the same as with no pose when no bone is a heel over the planted
		// one, no lift for the lowest bone, and a body sunk in one floor with both feet (props too) reads as deep as it is
		std::srand(1049);
		auto U = [](float A, float B) { return A + (B - A) * static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX); };
		int Deeper = 0, Looser = 0, Moved = 0, Hidden = 0, Lent = 0, Floor = 0;
		for (int I = 0; I < 20000; ++I)
		{
			const float Ankle = I % 3 == 0 ? 0.f : U(20.f, 80.f);
			const float Bone[2] = { U(-10.f, 200.f), U(-10.f, 200.f) }, Gap[2] = { U(-Ft::PropCm, 40.f), U(-Ft::PropCm, 40.f) }, Nz[2] = { U(0.5f, 1.f), U(0.5f, 1.f) };
			Ft::Foot Bare[2] = { { true, Gap[0], Nz[0] }, { true, Gap[1], Nz[1] } }, S[2] = { Bare[0], Bare[1] }, L[2] = { Bare[0], Bare[1] }, T[2] = { Bare[0], Bare[1] };
			Ft::StrideLift(S, Bone, Ankle, 2);
			Ft::Lift(L, Bone, Ankle, 2);
			if (S[0].LiftCm > L[0].LiftCm + 1e-4f || S[1].LiftCm > L[1].LiftCm + 1e-4f) ++Looser;
			const Ft::Measure Mb = Ft::Planted(Bare, 2, Wz), Ms = Stride(T, Bone, Ankle, true);
			const float Plant = Ft::StridePlantCm(Bone, Ankle, 2);
			const bool bNoLift = std::max(Bone[0], Bone[1]) <= Plant + Ft::HeelCm;
			if (Ms.bNoFloor != Mb.bNoFloor) ++Floor;
			else if (!Mb.bNoFloor)
			{
				if (Ms.PlantedCm < Mb.PlantedCm - 1e-4f) ++Deeper;
				if (bNoLift && std::fabs(Ms.PlantedCm - Mb.PlantedCm) > 1e-4f) ++Moved;
			}
			const int Lowest = Bone[0] <= Bone[1] ? 0 : 1;
			if (S[Lowest].LiftCm != 0.f) ++Lent;
			const float D = U(0.f, 40.f);
			Ft::Foot Sunk[2] = { { true, -D, 1.f }, { true, -D, 1.f } };
			Ft::StrideLift(Sunk, Bone, Ankle, 2);
			if (!Near(Ft::Planted(Sunk, 2, Wz).PlantedCm, -D)) ++Hidden;
		}
		Check(Deeper == 0 && Looser == 0 && Moved == 0 && Lent == 0 && Hidden == 0 && Floor == 0,
			"20000 random feet: never deeper than with no pose (" + std::to_string(Deeper) + "), no foot lifted more than Lift lifts it (" + std::to_string(Looser) + "), as before with no bone a heel over the planted one ("
			+ std::to_string(Moved) + "), no lift for the lowest bone (" + std::to_string(Lent) + "), a body sunk in one floor reads its depth (" + std::to_string(Hidden) + "), the bare measure's floor kept (" + std::to_string(Floor) + ")");
		// the lift never takes his floor away: foot_r planted over a steep side (normal z 0.5), foot_l lifted 45 cm over a floor
		// 3 cm under his sole. Under a rule that counts a lifted foot only where it is in what is under it (the veyr lane's
		// Standing) the lifted measure finds no floor; the bare one, the snap's, does, and the feet stay bare
		{
			Ft::Foot F[2] = { { true, 3.f, 1.f }, { true, -5.f, 0.5f } };
			const float Bone[2] = { 100.f, 40.f };
			const Ft::Measure Mb = Ft::Planted(F, 2, Wz), Ms = Stride(F, Bone, 0.f, true);
			Ft::Measure NoFloor;
			Check(!Mb.bNoFloor && !Ms.bNoFloor && Near(Ms.PlantedCm, 3.f) && Ft::StrideKeepsFloor(Mb, Mb) && !Ft::StrideKeepsFloor(Mb, NoFloor),
				"a stride's lift never takes away the floor the measure with no pose found: the snap's early return and the probe's floor stay as they were");
		}
		// a foot the pose holds low lends the other nothing past what the reference pose allows (feet3's rule kept)
		{
			Ft::Foot F[2] = { { true, 0.f, 1.f }, { true, -20.f, 1.f } };
			const float Bone[2] = { -4.6f, 40.f };
			Ft::StrideLift(F, Bone, 40.f, 2);
			Check(Near(F[1].LiftCm, 0.f) && Near(Ft::Planted(F, 2, Wz).PlantedCm, -20.f), "a foot held 4.6 cm under the sole with the ankle at 40: the other, at a planted height, gets no lift and reads its 20 cm in");
		}
	}
	// ---- the wiring ----
	const std::string Src = Ue5 + "/LastGod/Source/LastGod/";
	const std::string Run = ReadFile(Src + "Private/LGMardunRuntime.cpp"), Hdr = ReadFile(Src + "Public/LGEnemy.h"), Feet = ReadFile(Src + "Public/LGCore/LGFeet.h");
	Check(Has(Run, "TEXT(\"lg.FeetGround\"), 1,") && Has(Run, "if (V >= 3) return true;\n\tif (V == 2) return Kind != ELGFoeKind::Mardun;\n") && Has(Run, "\treturn V == 1 && Kind == ELGFoeKind::Thornwarden;")
		&& Has(Hdr, "bool FeetGroundOn() const;"), "lg.FeetGround 1: the Thornwarden only (b37: Veyr, a body with no legs, stays on his capsule) (2: every boss and giant but Mardun, 3: him too, 0: none)");
	{
		const size_t Snap = Run.find("void ALGEnemy::TickFeetSnap(float Dt)");
		const size_t End = Snap == std::string::npos ? std::string::npos : Run.find("\n}\n", Snap);
		const std::string Body = End == std::string::npos ? std::string() : Run.substr(Snap, End - Snap);
		const size_t Old = Body.find("if (!bGround)\n\t{"), OldRule = Body.find("Want = Spread <= FeetAgreeCm ? -FMath::Clamp(Bare - FeetSnapCm, 0.f, FeetSnapMaxCm) : 0.f;");
		const size_t New = Body.find("else if (bFeet && !bNoFloor)"), NewRule = Body.find("Want = LGCore::Feet::GroundWantCm(Own, 2, Move->GetWalkableFloorZ());");
		Check(Old != std::string::npos && OldRule != std::string::npos && Old < OldRule && OldRule < New && New < NewRule, "Mardun's snap is the one b13 proved; the broken-ground rule is the other branch");
		Check(Has(Body, "Own[K] = { FootSeen[K].bHit, FootSeen[K].GapCm - Drop, FootSeen[K].NormalZ, FootSeen[K].LiftCm, FootSeen[K].PoseCm };") && Has(Body, "const float Drop = BodyDropCm();"),
			"the ground rule reads each foot at the capsule's own height, with its pose");
		Check(Has(Body, "bGround ? LGCore::Feet::GroundEasePerS : (Want > FeetSnapCm ? 20.f : 8.f)"), "eased at 20 both ways on broken ground, as before for Mardun");
		Check(Has(Body, "&& RiseLeft <= 0.f && SubmergeLeft <= 0.f && (bGround || bHemRule || BossMove == LGCore::BossMoves::EMove::None) && !((bGround || bHemRule) && bHolding);") && Has(Body, "const bool bAirOwn = bGround && bOwn && Move && !Move->IsMovingOnGround();"),
			"through a power move on his feet, and up to the capsule in the air (s4-feet-ch1 game.log:2224-2230, the dodge)");
		Check(Has(Body, "const bool bHolding = BossMove == LGCore::BossMoves::EMove::Grab && BossMoveStep >= 2;"), "but not while his grab holds Arin: the body keeps its drop from the catch to the slam");
		const size_t Want = Body.find("Want = LGCore::Feet::GroundWantCm(Own, 2, Move->GetWalkableFloorZ());"), Legs = Body.find("if (Want < -1.f) Want = LGCore::Feet::GroundWantCm(Own, 2, Move->GetWalkableFloorZ(), LegRoomCm(Drop));");
		Check(Want != std::string::npos && Legs != std::string::npos && Want < Legs && Legs < Body.find("const float Was = FeetSnapCm;"), "and never so far that a knee or a shin goes into what is under him, traced only when the body is to come down");
		Check(Has(Body, ": FMath::Clamp(BodyDropCm(), bGround ? -LGCore::Feet::GroundDownCm : -FeetSnapMaxCm, 0.f);") && Has(Body, "? FMath::Clamp(BodyDropCm(), -LGCore::Hem::LiftMaxCm, LGCore::Hem::LiftMaxCm)"), "taking the body up from where another owner leaves it, as far as each rule reaches (a shroud's hem lift both ways)");
		Check(Has(Body, "if (bFeet && !bNoFloor)\n\t{\n\t\tPlantedCached = Planted + (FeetSnapCm - Was);"), "the probe reuses only a measure the snap made");
		const size_t LeapAir = Body.find("const bool bLeapAir = !IsDead() && !IsHidden() && bStanding && Lie < 0.05f && FrozenLeft <= 0.f && !MardunDive.Active() && !MardunFinish.Active()\n\t\t&& RiseLeft <= 0.f && SubmergeLeft <= 0.f && Move && LGCore::Feet::LeapAirBodyBack(bGround, bLeapMove, Move->IsFalling());");
		const size_t Back = Body.find("if (bLeapAir) Want = 0.f;"), Was = Body.find("const float Was = FeetSnapCm;"), Legs2 = Body.find("LegRoomCm(Drop));");
		Check(LeapAir != std::string::npos && Has(Body, "const bool bLeapMove = BossMove == LGCore::BossMoves::EMove::LeapSmash || BossMove == LGCore::BossMoves::EMove::Reposition;")
			&& Has(Body, "if (!bMine && !bAirOwn && !bLeapAir)") && Has(Body, "(!bGround && bNoFloor && !bLeapAir)") && Back != std::string::npos && Legs2 < Back && Back < Was,
			"in the air of his own leap the old rule's body goes back to its capsule (b17-kite: 19.0 cm under on the landing)");
	}
	{
		const size_t Lift = Run.find("LGCore::Feet::Lift(Seen, BoneOverSole, FootAnkleCm(), 2);"), Gate = Run.rfind("if (FeetGroundOn())", Lift), Ms = Run.find("const LGCore::Feet::Measure Ms = LGCore::Feet::Planted(Seen, 2, WalkableZ);");
		Check(Lift != std::string::npos && Gate != std::string::npos && Lift - Gate < 200 && Lift < Ms, "the pose goes into the measure under lg.FeetGround only, before the measure");
		const size_t Stride = Run.find("const bool bStride = !FeetGroundOn() && Kind == ELGFoeKind::Mardun;"), MbAt = Run.find("const LGCore::Feet::Measure Mb = LGCore::Feet::Planted(Seen, 2, WalkableZ);"),
			BareAt = Run.find("if (Bare) *Bare = Mb.PlantedCm;"), StrideIf = Run.find("if (bStride)\n\t{", Stride), StrideAt = Run.find("LGCore::Feet::StrideLift(Lifted, BoneOverSole, FootAnkleCm(), 2);"),
			KeepAt = Run.find("if (LGCore::Feet::StrideKeepsFloor(Mp, LGCore::Feet::Planted(Lifted, 2, WalkableZ)))\n\t\t\tfor (int32 K = 0; K < 2; ++K) { Seen[K] = Lifted[K]; FootSeen[K].LiftCm = Seen[K].LiftCm; }");
		// (Mp is Mb unless his legs are placed, lg.BossLegs; then it is the same measure of the placed feet, with no pose)
		Check(Has(Run, "const LGCore::Feet::Measure Mp = bLegs ? LGCore::Feet::Planted(Seen, 2, WalkableZ) : Mb;"), "the floor a stride's lift must keep is the bare measure's, of the feet as placed when his legs place them");
		Check(Stride != std::string::npos && MbAt != std::string::npos && BareAt != std::string::npos && StrideAt != std::string::npos && StrideIf != std::string::npos && KeepAt != std::string::npos
			&& Lift < Stride && Stride < MbAt && MbAt < BareAt && BareAt < StrideIf && StrideIf < StrideAt && StrideAt < KeepAt && KeepAt < Ms,
			"Mardun's measure off lg.FeetGround counts a stride's lift where it keeps the bare measure's floor, the measure with no pose kept first for the snap");
		Check(Has(Run, "bool ALGEnemy::PlantedFootCm(float& Planted, bool& bNoFloor, float* Spread, float* Bare) const") && Has(Hdr, "bool PlantedFootCm(float& Planted, bool& bNoFloor, float* Spread = nullptr, float* Bare = nullptr) const;")
			&& Has(Run, "const bool bFeet = bMine && PlantedFootCm(Planted, bNoFloor, &Spread, &Bare);") && Has(Run, "-FMath::Clamp(Bare - FeetSnapCm, 0.f, FeetSnapMaxCm)") && !Has(Run, "-FMath::Clamp(Planted - FeetSnapCm"),
			"the old rule's snap moves the body by the measure with no pose, as b13 proved it; the probe reads the measure");
		Check(Has(Run, "if (MardunProbe.Frames == 0 && (FeetGroundOn() || bMardun))"), "the probe logs Mardun's ankle too, once a fight");
		Check(Has(Run, "static_cast<float>(FootSeen[0].At.Z) - Sole") && Has(Run, "FootSeen[K].At = F;\n"), "each bone over the sole, the bones read for both feet");
		Check(Has(Run, "FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, I).GetLocation().Z * M->GetComponentScale().Z") && Has(Run, "return Lo >= 3.f && Lo <= 0.5f * GetCapsuleComponent()->GetScaledCapsuleHalfHeight() ? Lo : 0.f;"),
			"the ankle from the body's own reference pose, as drawn; a pose not stood on its soles reads none");
		Check(Has(Run, "TEXT(\"FeetProbe: %s ankle %.1f cm (the reference pose's foot bones over its soles, drawn at %.2f)\")") && Has(Run, "TEXT(\", lifted %.1f cm\")") && Has(Run, "TEXT(\", held %.1f cm low\")"),
			"the QA lines say the ankle and what the pose did to each foot");
		Check(Has(Feet, "struct Foot { bool bHit = false; float GapCm = 0.f; float NormalZ = 1.f; float LiftCm = 0.f; float PoseCm = 0.f; };"), "a foot with no pose given is the foot as before");
		Check(Has(Run, "static const FName Calf[2] = { TEXT(\"calf_l\"), TEXT(\"calf_r\") }, Foot[2] = { TEXT(\"foot_l\"), TEXT(\"foot_r\") };") && Has(Run, "const FVector Knee = M->GetBoneLocation(Calf[K]), Mid = 0.5 * (Knee + M->GetBoneLocation(Foot[K]));")
			&& Has(Run, "LGCore::Feet::ShinRoomCm(Legs, 4, LGCore::Feet::ShinClearCm(GetCapsuleComponent()->GetScaledCapsuleRadius()))"), "the legs traced under each knee and each shin's middle, as a foot is");
		// the probe: the worst runs for every boss and giant but Mardun, logged after the summary whatever the warnings spent
		const size_t Probe = Run.find("void ALGEnemy::TickMardunProbe("), Runs = Run.find("const int32 Slot = FeetRuns.Frame(FMath::Abs(Over), !bDive && !bInAir && !bNoFloor && FMath::Abs(Over) > LGCore::Feet::RunCm);"), NotHim = Run.rfind("if (!bMardun)", Runs);
		Check(Probe != std::string::npos && Runs != std::string::npos && NotHim != std::string::npos && Probe < NotHim && Runs - NotHim < 40 && Has(Run, "if (Slot >= 0) FeetWorst[Slot] = LineNow();"), "the probe keeps the worst runs, Mardun's lines as b13 judged them");
		Check(Has(Run, "TEXT(\"FeetProbe: %s worst %d/%d (%d frame(s) in a row over %.1f cm) %s\")"), "the summary logs them, worst first");
		const std::string Moves = ReadFile(Src + "Private/LGBossMovesRuntime.cpp");
		Check(Has(Moves, "(GetCapsuleComponent()->GetScaledCapsuleRadius() + 55.f) + FVector(0, 0, FeetGroundOn() ? BodyDropCm() : 0.f);"), "the grab holds Arin in front of the body as drawn (its drop), only under lg.FeetGround");
	}
	std::printf("feet ground: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
