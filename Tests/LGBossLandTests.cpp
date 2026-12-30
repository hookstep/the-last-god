// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// That leap shocked at t=15.60 where every whole leap from t=13.90 shocks at 15.77: he met the shard about 0.68 s into
// the 0.85 s arc, short of the aim. The frames on which the engine leaves him wedged on an edge inside a leap are
// counted (Probe::Wedge), not judged. Run by Tests/run-tests.sh: boss-land-tests <ue5>.
#include "LGCore/LGBossLand.h"
#include "LGCore/LGBossMoves.h"
#include "LGCore/LGFeet.h"
#include "LGCore/LGMardunFight.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

static int GChecks = 0, GFailed = 0;
static void Check(bool bOk, const std::string& What)
{
	++GChecks;
	if (!bOk) { ++GFailed; std::printf("FAIL: %s\n", What.c_str()); }
}
static std::string ReadFile(const std::string& P) { std::ifstream F(P); std::stringstream S; S << F.rdbuf(); return S.str(); }
static bool Has(const std::string& Hay, const std::string& Needle) { return Hay.find(Needle) != std::string::npos; }
static bool Near(float A, float B, float Tol = 0.05f) { return std::fabs(A - B) < Tol; }
static std::string Num(float V) { char B[32]; std::snprintf(B, sizeof(B), "%.0f", V); return B; }
static bool EndsWith(const std::string& S, const std::string& End) { return S.size() >= End.size() && S.compare(S.size() - End.size(), End.size(), End) == 0; }

namespace BL = LGCore::BossLand;
namespace Ft = LGCore::Feet;
static const float Wz = 0.71f;          // (a foe's walkable floor, the engine's 44.8 degrees)
static const float MardunR = 108.f;     // (Mardun's capsule: 45 x 100 cm at his scale 2.4, ALGEnemy's InitCapsuleSize)
static const float MardunHalf = 240.f;
static const float ArinR = 38.f;        // (ALGCharacter's capsule)
static const float Pi = 3.14159265f;
static const float Grav = 980.f;        // (a foe's gravity: the engine's, GravityScale 1)
static const float AirT = LGCore::BossMoves::LeapAir;

// a spot whose footprint reads Gap[0] under the axis and Gap[1..8] round it
static BL::Spot Spot(float TouchOut, float Nz, const float* Gap)
{
	BL::Spot S;
	S.bRests = true;
	S.TouchOutCm = TouchOut;
	S.TouchNormalZ = Nz;
	S.N = 1 + BL::FootPoints;
	for (int I = 0; I < S.N; ++I) { S.bHit[I] = true; S.GapCm[I] = Gap[I]; }
	return S;
}
// a capsule of radius R resting on a plane DegUp steep: where it touches it, and its footprint over it (the capsule's foot
// is R (sec - 1) over the plane under its axis; each footprint point higher or lower by its run up the slope)
static BL::Spot OnSlope(float R, float Deg)
{
	const float A = Deg * Pi / 180.f, Axis = R * (1.f / std::cos(A) - 1.f);
	float Gap[1 + BL::FootPoints];
	Gap[0] = Axis;
	for (int K = 1; K <= BL::FootPoints; ++K)
		Gap[K] = Axis - BL::FootShare * R * std::cos((K - 1) * 2.f * Pi / BL::FootPoints) * std::tan(A);
	return Spot(R * std::sin(A), std::cos(A), Gap);
}
// the rule the game had: a leap ended at the first frame the movement was not falling
static bool OldLanded(float MoveT, float MinT, float MaxT, bool bFalling) { return (MoveT > MinT && !bFalling) || MoveT > MaxT; }

// ---- a world for the search: the lake ice at z 0, boxes standing on it (a ridge shard, a rock, a hump), and his capsule's
// queries done by geometry: set down from RiseCm over the ice, a chord of the arc swept (sampled every 4 cm, ArcSkinCm
// inside his capsule, as LGSolid::PathClear), the floor under a footprint point ----
struct Box { float X0, X1, Y0, Y1, Top; };
struct Scene
{
	std::vector<Box> Boxes;
	float R = MardunR, Half = MardunHalf;
	static float Dxy(const Box& B, float X, float Y)
	{
		const float Dx = std::fmax(std::fmax(B.X0 - X, 0.f), X - B.X1), Dy = std::fmax(std::fmax(B.Y0 - Y, 0.f), Y - B.Y1);
		return std::sqrt(Dx * Dx + Dy * Dy);
	}
	// his capsule set down at (X, Y): where its centre rests (Zc), what it rests on and how far out
	BL::Spot SetDown(float X, float Y, float& Zc) const
	{
		BL::Spot S;
		Zc = Half;
		for (const Box& B : Boxes)
		{
			const float D = Dxy(B, X, Y);
			if (D >= R) continue;
			const float Up = std::sqrt(R * R - D * D), Z = B.Top + Up - R + Half;
			if (Z > Zc) { Zc = Z; S.TouchOutCm = D; S.TouchNormalZ = Up / R; }
		}
		S.bInside = Zc > Half + BL::RiseCm;
		S.bRests = !S.bInside;
		return S;
	}
	float FloorAt(float X, float Y, float FromZ) const
	{
		float Z = 0.f;
		for (const Box& B : Boxes)
			if (X >= B.X0 && X <= B.X1 && Y >= B.Y0 && Y <= B.Y1 && B.Top <= FromZ) Z = std::fmax(Z, B.Top);
		return Z;
	}
	// a capsule (radius Rr, half height Hh) centred at C meets the ice or a box
	bool Hits(const BL::V3& C, float Rr, float Hh) const
	{
		if (C.Z - Hh < 0.f) return true;
		const float Lo = C.Z - (Hh - Rr);
		for (const Box& B : Boxes)
		{
			const float Dz = Lo <= B.Top ? 0.f : Lo - B.Top, D = Dxy(B, C.X, C.Y);
			if (D * D + Dz * Dz < Rr * Rr) return true;
		}
		return false;
	}
	bool SegClear(const BL::V3& A, const BL::V3& B) const
	{
		const float L = std::sqrt((B.X - A.X) * (B.X - A.X) + (B.Y - A.Y) * (B.Y - A.Y) + (B.Z - A.Z) * (B.Z - A.Z));
		const int N = 1 + static_cast<int>(L / 4.f);
		for (int K = 0; K <= N; ++K)
		{
			const float U = static_cast<float>(K) / N;
			if (Hits({ A.X + (B.X - A.X) * U, A.Y + (B.Y - A.Y) * U, A.Z + (B.Z - A.Z) * U }, R - BL::ArcSkinCm, Half - BL::ArcSkinCm)) return false;
		}
		return true;
	}
	// the arc itself (not its chords), finely: the check of a spot the search chose
	bool ParabolaClear(const BL::V3& From, const BL::V3& To) const
	{
		for (int K = 1; K < 400; ++K)
			if (Hits(BL::ArcAt(From, To, AirT, Grav, AirT * K / 400.f), R - BL::ArcSkinCm, Half - BL::ArcSkinCm)) return false;
		return true;
	}
	// where along the arc his whole capsule (no skin) first meets something: the share of the arc, and his foot's height
	// over the ice there; 1 when it never does
	float FirstTouch(const BL::V3& From, const BL::V3& To, float& FootCm) const
	{
		FootCm = 0.f;
		for (int K = 1; K < 400; ++K)
		{
			const BL::V3 C = BL::ArcAt(From, To, AirT, Grav, AirT * K / 400.f);
			bool bTouch = false;
			for (const Box& B : Boxes)
			{
				const float Lo = C.Z - (Half - R), Dz = Lo <= B.Top ? 0.f : Lo - B.Top, D = Dxy(B, C.X, C.Y);
				if (D * D + Dz * Dz < R * R) bTouch = true;
			}
			if (bTouch) { FootCm = C.Z - Half; return K / 400.f; }
		}
		return 1.f;
	}
};

// the search (LGCore::BossLand::Choose) in a scene, the leap from (0, 0) on the ice to the aim (AimX, AimY) on it
struct Found
{
	BL::Pick P;
	BL::V3 At;           // where his capsule's centre rests on the spot chosen (the aim's when none)
	float MovedCm = 0.f;
	bool bStands = false, bArcClear = false;
};
static Found Search(const Scene& W, float AimX, float AimY)
{
	const BL::V3 From{ 0.f, 0.f, W.Half };
	const float Heading = std::atan2(AimY - From.Y, AimX - From.X);
	BL::V3 Rest[BL::SpotMax];
	Found F;
	F.P = BL::Choose(W.R, Wz,
		[&](int I)
		{
			float Ox = 0.f, Oy = 0.f, Zc = 0.f;
			BL::SpotOffset(I, W.R, Heading, Ox, Oy);
			const BL::Spot S = W.SetDown(AimX + Ox, AimY + Oy, Zc);
			Rest[I] = { AimX + Ox, AimY + Oy, Zc };
			return S;
		},
		[&](int I, int K) { return W.SegClear(BL::ArcAt(From, Rest[I], AirT, Grav, AirT * K / BL::ArcSteps), BL::ArcAt(From, Rest[I], AirT, Grav, AirT * (K + 1) / BL::ArcSteps)); },
		[&](int I, int K, float& GapCm)
		{
			float Ox = 0.f, Oy = 0.f;
			BL::FootOffset(K, W.R, Ox, Oy);
			GapCm = (Rest[I].Z - W.Half) - W.FloorAt(Rest[I].X + Ox, Rest[I].Y + Oy, Rest[I].Z);
			return true;
		});
	F.At = F.P.Spot >= 0 ? Rest[F.P.Spot] : BL::V3{ AimX, AimY, W.Half };
	F.MovedCm = std::sqrt((F.At.X - AimX) * (F.At.X - AimX) + (F.At.Y - AimY) * (F.At.Y - AimY));
	if (F.P.Spot >= 0)
	{
		// (checked again from scratch: his whole body stands there, the arc there is clear)
		float Zc = 0.f;
		BL::Spot S = W.SetDown(F.At.X, F.At.Y, Zc);
		S.N = 1 + BL::FootPoints;
		for (int K = 0; K < S.N; ++K)
		{
			float Ox = 0.f, Oy = 0.f;
			BL::FootOffset(K, W.R, Ox, Oy);
			S.bHit[K] = true;
			S.GapCm[K] = (Zc - W.Half) - W.FloorAt(F.At.X + Ox, F.At.Y + Oy, Zc);
		}
		F.bStands = BL::Judge(S, W.R, Wz) == BL::EVerdict::Stands;
		F.bArcClear = W.ParabolaClear(From, F.At);
	}
	return F;
}
// shard.patch's search, as it was: every spot judged whole in turn (the aim, then the rings out, at the world's own
// angles), the arc swept for at most Cap of those that stand (0: no cap), the first that stood when none is clear.
// The distance it moved the landing; bClear: the spot it took is reached clear
static float OldSearch(const Scene& W, float AimX, float AimY, int Cap, bool& bClear)
{
	const BL::V3 From{ 0.f, 0.f, W.Half };
	bool bStood = false;
	float FirstCm = 0.f;
	int Swept = 0;
	bClear = false;
	for (int I = 0; I < BL::SpotCount(); ++I)
	{
		float Ox = 0.f, Oy = 0.f, Zc = 0.f;
		BL::SpotOffset(I, W.R, 0.f, Ox, Oy);
		BL::Spot S = W.SetDown(AimX + Ox, AimY + Oy, Zc);
		if (S.bRests && S.TouchOutCm <= Ft::PerchRadiusCm(W.R) && S.TouchNormalZ >= Wz)
		{
			S.N = 1 + BL::FootPoints;
			for (int K = 0; K < S.N; ++K)
			{
				float Fx = 0.f, Fy = 0.f;
				BL::FootOffset(K, W.R, Fx, Fy);
				S.bHit[K] = true;
				S.GapCm[K] = (Zc - W.Half) - W.FloorAt(AimX + Ox + Fx, AimY + Oy + Fy, Zc);
			}
		}
		if (BL::Judge(S, W.R, Wz) != BL::EVerdict::Stands) continue;
		const float D = std::sqrt(Ox * Ox + Oy * Oy);
		if (!bStood) { bStood = true; FirstCm = D; }
		if (Cap > 0 && ++Swept > Cap) break;
		const BL::V3 To{ AimX + Ox, AimY + Oy, Zc };
		bool bOk = true;
		for (int K = 0; K < BL::ArcSteps && bOk; ++K)
			bOk = W.SegClear(BL::ArcAt(From, To, AirT, Grav, AirT * K / BL::ArcSteps), BL::ArcAt(From, To, AirT, Grav, AirT * (K + 1) / BL::ArcSteps));
		if (bOk) { bClear = true; return D; }
	}
	return bStood ? FirstCm : 0.f;
}
// a ridge shard across the leap's line (+x), its near face at X0, Depth deep, Width across (centred on Y), Top high
static Box Shard(float X0, float Depth, float Width, float Top, float Y = 0.f) { return Box{ X0, X0 + Depth, Y - 0.5f * Width, Y + 0.5f * Width, Top }; }

int main(int Argc, char** Argv)
{
	const std::string Ue5 = Argc > 1 ? Argv[1] : ".";

	// ---- one line: the gate's ----
	Check(BL::StandCm == LGCore::MardunFight::FeetTolCm && BL::StandCm == Ft::TolCm && BL::StandCm == 15.f, "a spot stands within the gate's own 15 cm (LGCore::MardunFight::FeetTolCm), not a looser line");
	Check(Near(Ft::PerchRadiusCm(MardunR), 54.f), "Mardun's perch radius is 54 cm, the kite lane's lg.BossPerch");

	// ---- a spot: his whole body on one floor ----
	{
		// the floor under foot_l 25.0 cm (the rock's skirt), under foot_r 40.3 cm (the ice); spread 35 cm
		const float Gap[] = { 2.2f, 25.f, 25.f, 25.f, 33.f, 40.3f, 40.3f, 40.3f, 33.f };
		const BL::Spot Hump = Spot(22.f, 0.95f, Gap);
		Check(Ft::RimHolds(MardunR, 22.f, 2.2f, 45.f), "b14-kitefall: the engine's rule stands him on the hump (22 cm out, within 54): lg.BossPerch could not stop it");
		Check(BL::Seat(Hump, MardunR, Wz) == BL::EVerdict::Stands && BL::Judge(Hump, MardunR, Wz) == BL::EVerdict::Broken, "b14-kitefall: his capsule rests on the hump, but with his feet 25 and 40 cm over its skirt and the ice it is no landing spot");
	}
	{
		// an edge: what holds his capsule 92 cm out, steep. Set down there, the movement gives him no floor; it is no
		// spot.
		const float Gap[] = { 59.4f, 66.9f, 66.9f, 66.9f, 30.f, 5.f, 30.f, 66.9f, 66.9f };
		Check(BL::Seat(Spot(92.f, 0.52f, Gap), MardunR, Wz) == BL::EVerdict::Rim, "a capsule held 92 cm out of 108 on an edge is an edge, no landing spot");
		Check(BL::Judge(Spot(40.f, 0.9f, Gap), MardunR, Wz) == BL::EVerdict::Broken, "a shard under his axis with the ice 66.9 cm under his feet is broken ground");
		// the lake ice: flat within a couple of cm under the whole footprint
		const float Ice[] = { 0.f, 1.f, 2.2f, 1.5f, 0.5f, -1.f, 0.f, 2.2f, 1.f };
		Check(BL::Judge(Spot(0.f, 1.f, Ice), MardunR, Wz) == BL::EVerdict::Stands, "the glasswater's ice stands");
		// a slab's lip: 12 cm under part of the footprint stands, 20 cm does not (the gate's 15)
		const float Lip12[] = { 0.f, 0.f, 0.f, 12.f, 12.f, 12.f, 0.f, 0.f, 0.f };
		const float Lip20[] = { 0.f, 0.f, 0.f, 20.f, 20.f, 20.f, 0.f, 0.f, 0.f };
		Check(BL::Judge(Spot(0.f, 1.f, Lip12), MardunR, Wz) == BL::EVerdict::Stands, "a 12 cm lip under one side stands (within the gate's 15)");
		Check(BL::Judge(Spot(0.f, 1.f, Lip20), MardunR, Wz) == BL::EVerdict::Broken, "a 20 cm lip under one side does not (a foot 20 cm in the air)");
		const float Up20[] = { 0.f, 0.f, 0.f, -20.f, -20.f, -20.f, 0.f, 0.f, 0.f };
		Check(BL::Judge(Spot(0.f, 1.f, Up20), MardunR, Wz) == BL::EVerdict::Broken, "a rock 20 cm over his foot under one side is broken ground (a foot in it)");
		BL::Spot Hole = Spot(0.f, 1.f, Ice);
		Hole.bHit[4] = false;
		Check(BL::Judge(Hole, MardunR, Wz) == BL::EVerdict::Broken, "a point of his footprint over a drop: no spot");
		BL::Spot Few = Spot(0.f, 1.f, Ice);
		Few.N = 1;
		Check(BL::Judge(Few, MardunR, Wz) == BL::EVerdict::Broken, "a spot whose footprint was not read is not taken");
		Check(BL::Judge(Spot(20.f, 0.6f, Ice), MardunR, Wz) == BL::EVerdict::Steep, "a face steeper than he walks is no spot");
		BL::Spot In;
		In.bInside = true;
		Check(BL::Judge(In, MardunR, Wz) == BL::EVerdict::Inside, "a spot with a rock over it (the look starts inside it) is no spot");
		Check(BL::Judge(BL::Spot(), MardunR, Wz) == BL::EVerdict::NoFloor, "a spot over a drop is no spot");
		Check(std::string(BL::VerdictName(BL::EVerdict::Rim)) == "an edge" && std::string(BL::VerdictName(BL::EVerdict::Broken)) == "broken ground", "the log names what was wrong with the aim");
		Check(BL::PointStands(true, 15.f) && !BL::PointStands(true, 15.5f) && !BL::PointStands(true, -15.5f) && !BL::PointStands(false, 0.f), "a footprint point stands within 15 cm either way, and only over something");
	}
	{
		// slopes: the same rule for any body. Mardun's 1.51 m footprint stands on up to about 10 degrees, Arin's 0.53 m on 20
		Check(BL::Judge(OnSlope(MardunR, 8.f), MardunR, Wz) == BL::EVerdict::Stands, "Mardun stands on an 8 degree slope");
		Check(BL::Judge(OnSlope(MardunR, 12.f), MardunR, Wz) == BL::EVerdict::Broken, "Mardun's feet would be over 15 cm off a 12 degree slope: no leap lands there");
		Check(BL::Judge(OnSlope(MardunR, 35.f), MardunR, Wz) == BL::EVerdict::Rim, "on 35 degrees the slope touches him 62 cm out: an edge");
		Check(BL::Judge(OnSlope(ArinR, 20.f), ArinR, Wz) == BL::EVerdict::Stands, "a player's body stands on 20 degrees by the same rule");
		Check(BL::Judge(OnSlope(ArinR, 30.f), ArinR, Wz) == BL::EVerdict::Broken, "and not on 30 (a foot 21 cm off it)");
	}

	// ---- the spots and the order they are looked at ----
	{
		Check(BL::SpotCount() == 1 + BL::Rings * BL::RingDirs && BL::SpotCount() == 41, "41 spots: the aim and five rings of eight");
		float X = 1.f, Y = 1.f;
		BL::SpotOffset(0, MardunR, 0.3f, X, Y);
		Check(X == 0.f && Y == 0.f, "spot 0 is the aim");
		float Far = 0.f;
		bool bDistinct = true;
		for (int I = 1; I < BL::SpotCount(); ++I)
		{
			BL::SpotOffset(I, MardunR, 0.f, X, Y);
			Far = std::fmax(Far, std::sqrt(X * X + Y * Y));
			Check(Near(std::sqrt(X * X + Y * Y), BL::RingShare[BL::RingOf(I)] * MardunR, 0.5f), "spot " + std::to_string(I) + " lies on its ring");
			for (int J = 1; J < I; ++J)
			{
				float X2 = 0.f, Y2 = 0.f;
				BL::SpotOffset(J, MardunR, 0.f, X2, Y2);
				if (std::fabs(X - X2) < 1.f && std::fabs(Y - Y2) < 1.f) bDistinct = false;
			}
		}
		Check(bDistinct, "no spot twice");
		Check(Near(Far, 3.f * MardunR, 0.5f) && Far < LGCore::BossMoves::ShockReachM * 100.f, "Mardun's ring moves 3.24 m at most, inside his shock's 4.5 m: who stood in the first ring is still in reach");
		// the directions are the leap's own: direction 0 beyond the aim, 2 to its left, 4 short of it, 6 to its right
		const float H = 0.9f;
		BL::SpotOffset(1 + 0, MardunR, H, X, Y);
		Check(Near(std::atan2(Y, X), H, 0.01f), "direction 0 of the nearest ring lies beyond the aim, along the leap");
		BL::SpotOffset(1 + 4, MardunR, H, X, Y);
		Check(Near(X, -0.5f * MardunR * std::cos(H), 0.5f) && Near(Y, -0.5f * MardunR * std::sin(H), 0.5f), "direction 4 lies short of it, back toward him");
		BL::SpotOffset(1 + 2, MardunR, H, X, Y);
		Check(Near(std::atan2(Y, X), H + 0.5f * Pi, 0.01f), "direction 2 to its left");
		float Ax = 0.f, Ay = 0.f, Bx = 0.f, By = 0.f;
		BL::SpotOffset(1, MardunR, 0.f, Ax, Ay);
		BL::SpotOffset(1 + BL::RingDirs, MardunR, 0.f, Bx, By);
		Check(std::fabs(std::atan2(Ay, Ax) - std::atan2(By, Bx)) > 0.3f, "each ring turned half a step from the one before");
		BL::SpotOffset(BL::SpotCount(), MardunR, 0.f, X, Y);
		Check(X == 0.f && Y == 0.f, "past the last spot: none");
		// the order: the aim, then each ring nearest first, its four quarters (beyond, short, left, right) before the rest;
		// every spot once
		bool bAll = true, bNearFirst = true;
		int Seen[BL::SpotMax] = {};
		for (int K = 0; K < BL::SpotCount(); ++K)
		{
			const int I = BL::SpotInOrder(K);
			if (I < 0 || I >= BL::SpotMax || Seen[I]++) bAll = false;
			if (K > 0 && BL::RingOf(I) < BL::RingOf(BL::SpotInOrder(K - 1))) bNearFirst = false;
		}
		Check(bAll && BL::SpotInOrder(0) == 0, "the aim first, then every spot once");
		Check(bNearFirst, "ring by ring, nearest first");
		bool bQuarters = true;
		const int Quarters[4] = { 0, 4, 2, 6 };
		for (int Ring = 0; Ring < BL::Rings; ++Ring)
			for (int J = 0; J < 4; ++J)
				if (BL::SpotInOrder(1 + Ring * BL::RingDirs + J) != 1 + Ring * BL::RingDirs + Quarters[J]) bQuarters = false;
		Check(bQuarters, "in each ring the quarters first: beyond, short, left, right");
	}

	// ---- the arc: the leap's own launch ----
	{
		const BL::V3 From{ 100.f, -50.f, 216.f }, To{ 900.f, 350.f, 180.f };
		for (const float G : { 980.f, 980.f * 18.f / 9.8f })
		{
			const float T = LGCore::BossMoves::LeapAir;
			const BL::V3 A0 = BL::ArcAt(From, To, T, G, 0.f), A1 = BL::ArcAt(From, To, T, G, T);
			Check(Near(A0.X, From.X) && Near(A0.Y, From.Y) && Near(A0.Z, From.Z) && Near(A1.X, To.X) && Near(A1.Y, To.Y) && Near(A1.Z, To.Z), "the arc starts where he stands and ends on the spot");
			// TickBossMoves' launch: (Dx / T, Dy / T, G T / 2 + Dz / T), then falling by G
			const float Vz = 0.5f * G * T + (To.Z - From.Z) / T;
			bool bSame = true;
			for (int K = 1; K < 10; ++K)
			{
				const float t = T * K / 10.f, Z = From.Z + Vz * t - 0.5f * G * t * t;
				if (!Near(BL::ArcAt(From, To, T, G, t).Z, Z, 0.1f)) bSame = false;
			}
			Check(bSame, "the arc swept is the one his launch flies");
			Check(BL::ArcAt(From, To, T, G, 0.5f * T).Z > std::fmax(From.Z, To.Z), "it rises over both ends");
		}
	}

	// ---- the search's own order and cost, on queries that answer as told ----
	{
		// (Down: rests or not; Chord: clear or not; Under: the floor within the line or not. Counts what was asked)
		struct Told
		{
			bool bAimRests = true;
			int Blocked = -1;     // the chord every arc is blocked at (-1: none)
			int BrokenAt = -1;    // the footprint point every spot is broken at (-1: none)
			int ClearOnly = -1;   // the one spot whose arc is clear (-1: as Blocked says for all)
			bool bAimBroken = false;
		};
		auto Ask = [](const Told& Tl, int& Calls)
		{
			Calls = 0;
			return BL::Choose(MardunR, Wz,
				[&Tl, &Calls](int I) { ++Calls; BL::Spot S; S.bRests = I != 0 || Tl.bAimRests; return S; },
				[&Tl, &Calls](int I, int K) { ++Calls; return Tl.ClearOnly >= 0 ? I == Tl.ClearOnly : K != Tl.Blocked; },
				[&Tl, &Calls](int I, int K, float& GapCm) { ++Calls; GapCm = (K == Tl.BrokenAt || (I == 0 && Tl.bAimBroken && K == 0)) ? 40.f : 1.f; return true; });
		};
		int Asked = 0;
		// the common leap: the aim stands on clear ground, its arc clear. Set down, eight chords, nine footprint points
		BL::Pick P = Ask(Told{}, Asked);
		Check(P.Spot == 0 && P.bClear && P.Looked == 1 && P.Arcs == 1 && P.Queries == 18 && Asked == 18, "the aim standing and reached clear: taken, in 18 queries (" + std::to_string(P.Queries) + ")");
		Check(BL::QueryBudget == 398 && BL::SpotQueriesMax == 18, "one spot takes 18 queries at most, a search 398 (shard.patch's took about 460 at most)");
		// the worst for the queries: everything rests, every arc clear, every footprint broken at its last point. The
		// order still reaches every ring, each with its four arcs, and stays within the budget
		Told Worst;
		Worst.BrokenAt = BL::FootPoints;
		P = Ask(Worst, Asked);
		bool bEvery = true;
		for (int Ring = 0; Ring < BL::Rings; ++Ring) bEvery = bEvery && P.ArcsIn[Ring] == BL::ArcsPerRing;
		Check(bEvery && P.Looked == 41 && P.Queries <= BL::QueryBudget && Asked == P.Queries, "the worst case: all 41 spots set down, every ring's four arcs swept, " + std::to_string(P.Queries) + " queries of " + std::to_string(BL::QueryBudget));
		Check(P.Spot < 0 && P.Queries == BL::QueryBudget && P.bBudget, "and with nothing standing, as aimed (the fallback had no queries left)");
		// every spot stands, every arc blocked at its launch chord (the last swept): the aim, its arc meeting scenery
		Told Walled;
		Walled.Blocked = 0;
		P = Ask(Walled, Asked);
		bEvery = true;
		for (int Ring = 0; Ring < BL::Rings; ++Ring) bEvery = bEvery && P.ArcsIn[Ring] == BL::ArcsPerRing;
		Check(P.Spot == 0 && !P.bClear && P.AimIs == BL::EVerdict::Stands && !P.bAimArcClear && bEvery && P.Queries <= BL::QueryBudget, "no arc clear anywhere: the aim (it stands), every ring tried, " + std::to_string(P.Queries) + " queries");
		// the aim on nothing, no arc clear: the nearest spot that stands (the nearest ring's, beyond the aim)
		Told NoAim;
		NoAim.bAimRests = false;
		NoAim.Blocked = BL::ArcSteps - 1;
		P = Ask(NoAim, Asked);
		Check(P.Spot == BL::SpotInOrder(1) && P.Spot == 1 && !P.bClear && P.AimIs == BL::EVerdict::NoFloor && P.Queries <= BL::QueryBudget, "the aim over a drop and no arc clear: the nearest spot that stands");
		// one spot only reached clear, in the third ring to the left: found (shard.patch's six arcs went to the aim and the
		// nearest ring)
		Told One;
		One.ClearOnly = 1 + 2 * BL::RingDirs + 2;
		P = Ask(One, Asked);
		Check(P.Spot == One.ClearOnly && P.bClear && P.ArcsIn[0] == BL::ArcsPerRing && P.ArcsIn[1] == BL::ArcsPerRing && P.ArcsIn[2] == 3, "a clear arc only in the third ring is found, after four arcs in each nearer ring (" + std::to_string(P.Queries) + " queries)");
		// the aim's footprint is read even when its arc is blocked, so the log says it stood
		Told AimBroken;
		AimBroken.bAimBroken = true;
		P = Ask(AimBroken, Asked);
		Check(P.AimIs == BL::EVerdict::Broken && P.Spot == BL::SpotInOrder(1) && P.bClear, "the aim on broken ground: the nearest ring's first spot, reached clear");
	}

	// the arc meets a ridge shard short of a standing aim ----
	{
		// The leap's timing places it (the aim was not logged): a whole leap from 13.90 shocks at 15.77, this one at 15.60,
		// so he met the shard 0.68 s into the 0.85 s arc (0.8 of it), the arc then about 57 cm over the line to the aim; the
		// probe read his capsule held 92 cm out on the shard's edge and his foot 59.4 cm over the ice. So the shard's top
		// edge stood 92 cm ahead of his axis at 0.8 of the arc, about 108 cm over the ice. The aim, a kiter's lead past
		// where Arin was (8.3 m off at the leap's start, a lead of up to 8 m), on clear ice beyond it. Leaps of 13 to 16 m
		for (const float D : { 1300.f, 1400.f, 1600.f })
			for (const float Across : { 0.f, 70.f })
			{
				const std::string Tag = "b14-kite, a " + Num(D / 100.f) + " m leap" + (Across > 0.f ? ", the shard off the line" : "") + ": ";
				Scene W;
				W.Boxes.push_back(Shard(0.8f * D + 92.f, 40.f, 300.f, 108.f, Across));
				const BL::V3 From{ 0.f, 0.f, W.Half }, Aim{ D, 0.f, W.Half };
				float Zc = 0.f, FootCm = 0.f;
				const BL::Spot AimSpot = W.SetDown(D, 0.f, Zc);
				const float Touch = W.FirstTouch(From, Aim, FootCm);
				Check(BL::Seat(AimSpot, W.R, Wz) == BL::EVerdict::Stands && Zc == W.Half, Tag + "the aim is clear ice");
				Check(Touch > 0.74f && Touch < 0.84f && FootCm > 45.f && FootCm < 70.f, Tag + "its arc meets the shard at " + Num(100.f * Touch) + "% of the way, his foot " + Num(FootCm) + " cm up (b14-kite: 80%, 59.4 cm)");
				bool bOldClear = false;
				const float Old = OldSearch(W, D, 0.f, 6, bOldClear);
				Check(Old == 0.f && !bOldClear, Tag + "shard.patch's search left it at the aim (its six arcs within 54 cm of it, all meeting the shard): moved " + Num(Old) + " cm");
				const Found F = Search(W, D, 0.f);
				Check(F.P.Spot > 0 && F.P.bClear && F.bStands && F.bArcClear, Tag + "now it comes down where his body stands, reached clear (" + Num(F.MovedCm) + " cm from the aim)");
				Check(F.P.AimIs == BL::EVerdict::Stands && !F.P.bAimArcClear, Tag + "and the log says the aim stood and its arc met scenery");
				Check(F.MovedCm <= 3.f * W.R + 0.5f && F.MovedCm < LGCore::BossMoves::ShockReachM * 100.f, Tag + "within 3.24 m: a player at the aim is still in his shock's 4.5 m");
				Check(F.P.Queries <= 120, Tag + "in " + std::to_string(F.P.Queries) + " queries (120 at most here)");
			}
		// the wedged frame itself: walking, the floor not walkable (the shard's edge). Not a landing; the next frames are the
		// leap's until he stands on the ice
		const float MinT = 0.25f, MaxT = LGCore::BossMoves::LeapAir + 0.8f;
		Check(OldLanded(0.68f, MinT, MaxT, false), "(the old rule ended the leap on the wedged frame: the shock, the recovery, the probe's grounded frame 59.4 cm up)");
		Check(!BL::Landed(0.68f, MinT, MaxT, false, true), "b14-kite: walking with no floor under him (the engine's stuck landing) is not a landing");
	}

	// ---- the verifier's shards (verify, capsim.py): a shard short of a clear aim, across a 8-12 m leap ----
	{
		int Cases = 0, Exists = 0, OldFound = 0, NewFound = 0, NewMissed = 0, MaxQ = 0, SumQ = 0;
		for (const float D : { 800.f, 1000.f, 1200.f })
			for (const float GapCm : { 115.f, 150.f, 200.f })
				for (const float Depth : { 60.f, 150.f })
					for (const float Width : { 150.f, 300.f, 600.f })
						for (const float Top : { 60.f, 90.f })
						{
							Scene W;
							W.Boxes.push_back(Shard(D - GapCm - Depth, Depth, Width, Top));
							const BL::V3 From{ 0.f, 0.f, W.Half }, Aim{ D, 0.f, W.Half };
							float Zc = 0.f;
							if (BL::Seat(W.SetDown(D, 0.f, Zc), W.R, Wz) != BL::EVerdict::Stands || W.ParabolaClear(From, Aim)) continue;
							++Cases;
							bool bClear = false;
							OldSearch(W, D, 0.f, 0, bClear);
							Exists += bClear;
							OldSearch(W, D, 0.f, 6, bClear);
							OldFound += bClear;
							const Found F = Search(W, D, 0.f);
							const bool bNew = F.P.bClear && F.bStands && F.bArcClear;
							NewFound += bNew;
							if (bClear && !bNew) ++NewMissed;
							MaxQ = F.P.Queries > MaxQ ? F.P.Queries : MaxQ;
							SumQ += F.P.Queries;
						}
		const std::string Counts = std::to_string(Cases) + " shards across the arc short of a standing aim: a clear spot exists in " + std::to_string(Exists) + ", shard.patch found " + std::to_string(OldFound) + ", now " + std::to_string(NewFound);
		Check(Cases >= 90 && OldFound * 4 < Cases, Counts + " (shard.patch's six arcs found few)");
		Check(NewFound == Exists && NewMissed == 0, Counts + " (now every one that exists)");
		Check(MaxQ <= BL::QueryBudget && Cases > 0 && SumQ / Cases <= 120, Counts + ", " + std::to_string(Cases ? SumQ / Cases : 0) + " queries on average, " + std::to_string(MaxQ) + " at most");
	}

	// a hump of rock under the aim ----
	{
		// the hump (40 cm, a small top) 22 cm from the aim's axis on the rock's skirt (12 cm) to one side; the ice beyond
		Scene W;
		W.Boxes.push_back(Box{ 1000.f + 22.f, 1000.f + 52.f, -15.f, 15.f, 40.f });
		W.Boxes.push_back(Box{ 1000.f - 60.f, 1000.f + 160.f, 0.f, 200.f, 12.f });
		float Zc = 0.f;
		const BL::Spot S = W.SetDown(1000.f, 0.f, Zc);
		Check(BL::Seat(S, W.R, Wz) == BL::EVerdict::Stands && Near(S.TouchOutCm, 22.f, 0.5f) && Zc - W.Half > 30.f, "b14-kitefall: his capsule set down on the aim rests on the hump 22 cm out, its foot " + Num(Zc - W.Half) + " cm over the ice");
		const Found F = Search(W, 1000.f, 0.f);
		Check(F.P.AimIs == BL::EVerdict::Broken && F.P.Spot > 0 && F.P.bClear && F.bStands && F.bArcClear && F.MovedCm <= 2.f * W.R + 0.5f, "b14-kitefall: the aim is broken ground; he comes down " + Num(F.MovedCm) + " cm off it where his body stands, reached clear");
		bool bOldClear = false;
		Check(OldSearch(W, 1000.f, 0.f, 6, bOldClear) > 0.f && bOldClear, "(shard.patch's search moved this one too: its arc was clear)");
	}

	// ---- when the leap is over ----
	{
		const float MinT = 0.25f, MaxT = LGCore::BossMoves::LeapAir + 0.8f;
		Check(!BL::Landed(0.7f, MinT, MaxT, true, false), "falling again off the edge: still in the leap");
		Check(BL::Landed(0.8f, MinT, MaxT, false, false), "stood on the ice: over");
		Check(!BL::Landed(0.2f, MinT, MaxT, false, false), "not before he has left the ground");
		Check(BL::Landed(MaxT + 0.01f, MinT, MaxT, false, true) && BL::Landed(MaxT + 0.01f, MinT, MaxT, true, false), "never longer than its time out, as before");
		Check(BL::Landed(0.5f, 0.3f, 1.4f, false, false) && !BL::Landed(0.5f, 0.3f, 1.4f, false, true), "a reposition's leap the same");
	}

	// ---- the wedged frames: counted, not judged ----
	{
		using MF = LGCore::MardunFight;
		MF::Probe P;
		P.Frame(1.f / 30.f, 9.f, false, 2.f, false, false, false, "chase@1.0s");
		// two frames inside the leap on the shard's edge: air to the probe, and counted on their own
		P.Frame(1.f / 30.f, 9.f, false, 59.4f, false, false, true, std::string());
		P.Wedge(59.4f, false);
		P.Frame(1.f / 30.f, 9.f, false, 61.f, false, false, true, std::string());
		P.Wedge(61.f, false);
		P.Wedge(0.f, true);
		Check(P.WedgeFrames == 3 && Near(P.WedgeMaxCm, 61.f) && P.OffFrames == 0 && P.GroundFrames == 1 && P.MaxOffCm < 3.f, "wedged leap frames are counted (3, 61 cm at most), and judged as air: no off frame");
		Check(MF::Verdict(P).find("feet") == std::string::npos && MF::VerdictKite(P).find("feet") == std::string::npos, "the verdicts do not fail on them");
		const std::string Line = MF::Summary("Mardun", P);
		Check(EndsWith(Line, " leap_wedge_frames=3 leap_wedge_max_cm=61.0"), "the summary ends with them: " + Line.substr(Line.size() > 60 ? Line.size() - 60 : 0));
		// the longest line still ends with them (the buffer is big enough)
		MF::Probe Big;
		Big.FightS = 99999.f; Big.Frames = 999999999; Big.GroundFrames = 999999999; Big.OffFrames = 999999999; Big.Attacks = 999999999; Big.MaxOffCm = 99999.f; Big.MaxBelowCm = 99999.f;
		Big.MaxOffWhat = "recover/frozen/burst@99999.9s"; Big.ArinHits = 999999999; Big.ArinDamage = 999999.f; Big.Dodged = Big.Whiffs = Big.AirSwings = Big.Openings = Big.Parries = Big.Leaps = Big.Waves = 999999999;
		Big.Shown = Big.Landed = Big.Weak = Big.Strings = Big.Bursts = Big.Dives = Big.Hooks = Big.BladeHits = 999999999;
		Big.WedgeFrames = 999999999; Big.WedgeMaxCm = 99999.f;
		const std::string Long = MF::Summary("Mardun_v05_Drowned", Big);
		Check(EndsWith(Long, " leap_wedge_frames=999999999 leap_wedge_max_cm=99999.0") && Long.size() < 1199, "the longest summary is whole (" + std::to_string(Long.size()) + " characters)");
	}

	// ---- the wiring ----
	{
		const std::string Run = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGBossMovesRuntime.cpp"), Enemy = ReadFile(Ue5 + "/LastGod/Source/LastGod/Public/LGEnemy.h"),
			Mardun = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGMardunRuntime.cpp");
		Check(Has(Run, "#include \"LGCore/LGBossLand.h\"") && Has(Run, "TEXT(\"lg.BossLand\"), 1,"), "lg.BossLand, on by default");
		const size_t Lead = Run.find("BossMoveTo += FVector(Lead.X, Lead.Y, 0.f);"), Pick = Run.find("if (BossMoveT >= Tell * 0.5f && !bBossLandPicked)"),
			Moved = Run.find("BossMoveTo = BossLandingFor(BossMoveTo);"), Ring = Run.find("ShowBossRing(BossMoveTo, BMv::ShockReachM, 0.5f + 0.5f * FMath::Sin(BossMoveT * 18.f));"),
			Launch = Run.find("LaunchCharacter(FVector(D.X / T, D.Y / T, 0.5f * G * T + D.Z / T), true, true);");
		Check(Lead != std::string::npos && Pick != std::string::npos && Moved != std::string::npos && Ring != std::string::npos && Launch != std::string::npos && Lead < Pick && Pick < Moved && Moved < Ring && Ring < Launch,
			"when the ring stops following Arin it moves once to where he stands, before it is shown and before the launch flies there");
		Check(Has(Run, "BossMoveFrom = GetActorLocation();\n\tbBossLandPicked = false;"), "every leap looks for its own spot");
		Check(Has(Run, "if (LGCore::BossLand::Landed(BossMoveT, 0.25f, BMv::LeapAir + 0.8f, GetCharacterMovement()->IsFalling(), BossNoFloor()))")
			&& Has(Run, "if (LGCore::BossLand::Landed(BossMoveT, 0.3f, 1.4f, GetCharacterMovement()->IsFalling(), BossNoFloor()))"), "the leap smash and the reposition end on a floor");
		Check(!Has(Run, "(BossMoveT > 0.25f && !GetCharacterMovement()->IsFalling())") && !Has(Run, "(BossMoveT > 0.3f && !GetCharacterMovement()->IsFalling())"), "no leap ends at the first touch any more");
		Check(Has(Run, "return Mv && Mv->IsMovingOnGround() && !Mv->CurrentFloor.IsWalkableFloor();") && Has(Run, "return CVarBossLand.GetValueOnGameThread() != 0 && BossWedged();"), "wedged: walking on what the movement does not stand him on; a leap waits through it under lg.BossLand");
		// the search is LGCore::BossLand::Choose, on the leap's own heading, with the engine's sweeps and traces
		Check(Has(Run, "const BL::Pick Pk = BL::Choose(R, WalkableZ,") && Has(Run, "BL::SpotOffset(I, R, Heading, Ox, Oy);") && Has(Run, "FMath::Atan2(Aim.Y - From.Y, Aim.X - From.X)"), "the search tested here is the one the game runs, its spots turned to the leap");
		Check(Has(Run, "S.bInside = bDown && Hit.bStartPenetrating;") && Has(Run, "S.TouchOutCm = static_cast<float>(FVector::Dist2D(Hit.ImpactPoint, Rests[I]));") && Has(Run, "BL::FootOffset(K, R, Ox, Oy);"),
			"each spot: his capsule set down on it, where it touches, the floor round his footprint");
		Check(Has(Run, "BL::ArcAt(F3, T3, AirT, Grav, AirT * K / BL::ArcSteps)") && Has(Run, "LGSolid::PathClear(this, FVector(A0.X, A0.Y, A0.Z), FVector(A1.X, A1.Y, A1.Z), BL::ArcSkinCm)"), "the arc's chords swept clear of the scenery");
		Check(!Has(Run, "Swept > 6"), "no cap that lets the nearest ring use up the arcs");
		Check(Has(Run, "TEXT(\"BossMoves: %s leap lands %.0f cm from its aim%s (the aim: %s; %s)\")") && Has(Run, "TEXT(\", its arc meets scenery\")") && Has(Run, "lands as aimed\")")
			&& Has(Run, "TEXT(\"%d spots looked at, %d arcs, %d queries, %.0f us%s\")"), "the log says where a leap was moved, why, and what the search cost");
		Check(Has(Enemy, "FVector BossLandingFor(const FVector& Aim);") && Has(Enemy, "bool BossWedged() const;") && Has(Enemy, "bool BossNoFloor() const;") && Has(Enemy, "bool bBossLandPicked = false;"), "ALGEnemy declares them");
		// the probe and the gate: a leap's frames are air, every frame after it is judged at 15 cm; the wedged ones counted
		Check(Has(Mardun, "const bool bLeap = BossMove == LGCore::BossMoves::EMove::Reposition || BossMove == LGCore::BossMoves::EMove::LeapSmash || BossMove == LGCore::BossMoves::EMove::Vanish;"), "the probe's leap frames are as before");
		Check(Has(Mardun, "if ((BossMove == LGCore::BossMoves::EMove::Reposition || BossMove == LGCore::BossMoves::EMove::LeapSmash) && !bDive && BossWedged())") && Has(Mardun, "MardunProbe.Wedge(Over, bNoFloor);")
			&& Has(Mardun, "FeetProbe: %s wedged in a leap"), "the probe counts a leap's wedged frames and logs the first three");
		Check(Has(Mardun, "leap_wedge_frames=%d leap_wedge_max_cm=%.1f (%s)\"), *LookKey(), P.Frames"), "every other boss's feet summary carries them too");
	}

	std::printf("boss land: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
