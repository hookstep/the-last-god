// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGForge.h"

#include <algorithm>
#include <cmath>

namespace LGCore
{
namespace Forge
{
namespace
{
	constexpr double Pi = 3.14159265358979323846;
	double Clamp01(double V) { return std::min(1.0, std::max(0.0, V)); }
	double Over(double T, double From, double To) { return Clamp01((T - From) / (To - From)); }
	double Mix(double A, double B, double K) { return A + (B - A) * K; }
	V3 Mix(const V3& A, const V3& B, double K) { return { Mix(A.R, B.R, K), Mix(A.U, B.U, K), Mix(A.F, B.F, K) }; }
	V3 Unit(const V3& V)
	{
		const double L = std::sqrt(V.R * V.R + V.U * V.U + V.F * V.F);
		return L > 1e-9 ? V3{ V.R / L, V.U / L, V.F / L } : V3{ 0.0, 1.0, 0.0 };
	}
	constexpr double SwordLong = 0.878; // metres of it above his hand

	// ---- the steel's numbers over the time
	struct FNum { double At, V; };
	struct FLine { const FNum* K; int N; };
	enum { NFront, NSoft, NBehind, NAhead, NKeepFrom, NKeepTo, NRun, NTail, NStay, NStrength, NHeat, NCount };
	struct FRow { double On, Off; FLine L[NCount]; };
#include "LGForgeKeys.inl"
	constexpr int RealBrand = static_cast<int>(EPiece::Count);
	static_assert(sizeof(Rows) / sizeof(Rows[0]) == RealBrand + 1, "one row for each piece and one for the game's own blades");
	double At(const FLine& L, double T, double Else)
	{
		if (!L.K) return Else;
		if (T <= L.K[0].At) return L.K[0].V;
		for (int I = 1; I < L.N; ++I)
			if (T < L.K[I].At) return Mix(L.K[I - 1].V, L.K[I].V, Over(T, L.K[I - 1].At, L.K[I].At));
		return L.K[L.N - 1].V;
	}
	const FRow& RowOf(EPiece P) { return Rows[static_cast<int>(P)]; }
	bool InHand(EPiece P, double T) { return T >= RowOf(P).On && T < RowOf(P).Off; }
}

double Eased(double K)
{
	K = Clamp01(K);
	return K * K * (3.0 - 2.0 * K);
}

V3 PoseAt(const FKey* Keys, int Num, double T)
{
	for (int I = 1; I < Num; ++I)
		if (T <= Keys[I].At) return Mix(Keys[I - 1].P, Keys[I].P, Eased(Over(T, Keys[I - 1].At, Keys[I].At)));
	return Keys[Num - 1].P;
}

V3 HeldAt(int Hand, double T) { return Hand == 0 ? PoseAt(RightFist, T) : PoseAt(LeftFist, T); }

double ApartAt(double T) { return Eased(Over(T, PartsFrom, PartedAt)); }

V3 HalfOff(int Which, double T)
{
	if (Which != 0) return { 0.0, 0.0, 0.0 };
	const V3 R = HeldAt(0, PartsFrom), L = HeldAt(1, PartsFrom);
	const double Left = 1.0 - Eased(Over(T, PartsFrom, PartsFrom + SeamGone));
	return { (L.R - R.R) * Left, (L.U - R.U) * Left, (L.F - R.F) * Left };
}

V3 BladeWay(int Which, double T)
{
	const V3 Whole = Unit(PoseAt(Blade, std::min(T, PartsFrom)));
	if (Which > 1 || T <= PartsFrom) return Whole;
	const double A = HalfLean * Pi / 180.0, Side = Which == 0 ? 1.0 : -1.0;
	return Unit(Mix(Whole, V3{ Side * std::sin(A), std::cos(A), 0.10 }, ApartAt(T)));
}

FLook LookAt(EPiece Piece, double T)
{
	FLook L;
	if (T < Begins || T >= Ends || Piece == EPiece::Count) return L;
	const FRow& R = RowOf(Piece);
	const FLook D;
	L.bShown = T >= R.On && T < R.Off;
	L.Front = At(R.L[NFront], T, D.Front);
	L.Soft = At(R.L[NSoft], T, D.Soft);
	L.Behind = At(R.L[NBehind], T, D.Behind);
	L.Ahead = At(R.L[NAhead], T, D.Ahead);
	L.KeepFrom = At(R.L[NKeepFrom], T, D.KeepFrom);
	L.KeepTo = At(R.L[NKeepTo], T, D.KeepTo);
	L.Run = At(R.L[NRun], T, D.Run);
	L.Tail = At(R.L[NTail], T, D.Tail);
	L.Stay = At(R.L[NStay], T, D.Stay);
	L.Strength = At(R.L[NStrength], T, D.Strength);
	return L;
}

double BladeFire(double T) { return T >= Rows[RealBrand].Off ? 0.0 : At(Rows[RealBrand].L[NHeat], T, 0.0); }

FShine Shine(double Heat)
{
	const double T = Clamp01(Heat), T2 = T * T, T3 = T2 * T, More = std::max(Heat, 1.0);
	return { 3.0 * T2 * (3.0 - 2.0 * T) * (0.3 + 0.7 * T) * More, 0.85 * T3 * (0.4 + 0.6 * T) * More, 0.04 * T3 * T3 * More };
}

FCatch CatchAt(int Hand, double T)
{
	FCatch C;
	const double Late = Hand == 1 ? LeftLater : 0.0;
	// down with what falls, and in again hand over hand
	const double Down = HangInC * Eased(Over(T, FallsFrom, FallsFrom + 0.3));
	C.In = Eased(Over(T, TakesUp + Late, TakenUp + Late));
	C.Edge = Eased(Over(T, EdgeFrom + Late, TakenUp + Late));
	C.Hang = Mix(T < CutD ? Down : HangInD, Held, C.In);
	return C;
}

FHands HandsAt(double T)
{
	FHands H;
	H.bSword = T < CutB;
	H.bSteel = InHand(EPiece::Sword, T);
	H.bHalves = InHand(EPiece::Half, T);
	H.bChains = T >= FallsFrom;
	H.bHangs = T >= FallsFrom && T < TakenUp + LeftLater;
	H.bBlades = T >= CutD;
	H.bWound = T >= CoolAt;
	const FCatch C = CatchAt(0, T);
	H.In = C.In;
	H.Edge = C.Edge;
	H.Hang = C.Hang;
	H.Red = BladeFire(T);
	H.Own = Eased(Over(T, 36.90, CoolAt));
	H.BladeHeat = Mix(1.0, 0.35, Eased(Over(T, CoolsFrom, CoolAt)));
	return H;
}

V3 SwingAt(int Hand, double T)
{
	// a pendulum of the chain and the blade's own middle, driven by what the fist did in the last second (so it is the same at the
	// same second at any rate of pictures): x = -sum of a(t - s) e^(-c s) sin(w s) / w ds
	const double Late = Hand == 1 ? LeftLater : 0.0;
	if (T < FallsFrom || T >= TakenUp + Late) return { 0.0, 0.0, 0.0 };
	constexpr double W = 4.6, C = 2.6, Ds = 1.0 / 40.0, H = 1.0 / 30.0;
	V3 X{ 0.0, 0.0, 0.0 };
	for (int I = 1; I <= 40; ++I)
	{
		const double S = I * Ds, At = T - S;
		if (At < FallsFrom) break;
		const V3 A = HeldAt(Hand, At - H), B = HeldAt(Hand, At), D = HeldAt(Hand, At + H);
		const double G = std::exp(-C * S) * std::sin(W * S) / W * Ds;
		X.R -= G * (A.R - 2.0 * B.R + D.R) / (H * H);
		X.F -= G * (A.F - 2.0 * B.F + D.F) / (H * H);
	}
	// (the cut to the last picture jumps over a moment, and the grip that comes into the fist brings the swing to rest)
	const double Rest = 1.0 - Eased(Over(T, TakesUp + Late, TakenUp + Late));
	const auto Soften = [Rest](double V) { return 0.16 * std::tanh(V / 0.16) * Rest; };
	return { Soften(X.R), 0.0, Soften(X.F) };
}

double SignAt(double T) { return T >= SignFrom && T < Ends ? 1.0 : 0.0; }

double FlameTall(double T)
{
	if (T < LightHome - 0.25 || T >= CoolAt) return 0.0;
	const double Up = T < LightHome ? 6.0 * Eased(Over(T, LightHome - 0.25, LightHome))
		: T < CutC ? Mix(6.0, 14.0, Eased(Over(T, LightHome, CutC)))
		: Mix(14.0, 25.0, Eased(Over(T, CutC, CutC + 0.35)));
	return Up * (1.0 - Eased(Over(T, 36.20, CoolAt)));
}

double GlowAt(double T)
{
	if (T < LightFrom || T >= CoolAt) return 0.0;
	const double Up = Mix(0.35 * Eased(Over(T, LightFrom + 0.45, LightHome)), 1.0, Eased(Over(T, GlowFrom, PartedAt)));
	// (it stays while he looks at his fist: his father's face is lit by it)
	return Up * (1.0 - Eased(Over(T, LooksAtHand, CoolAt)));
}

double TakeWeight(double T) { return T < Begins || T >= Ends ? 0.0 : 1.0 - Eased(Over(T, StandsFrom, Ends)); }

FDrop DropAt(int I, double T)
{
	FDrop D;
	if (I < 0 || I >= Drops) return D;
	// (three at a time in the picture: eight off the whole blade while the lens is close and they are soon below it, then one each tenth)
	constexpr int Close = 8;
	const double Born = I < Close ? Mix(DropsFrom, CutC + 0.02, static_cast<double>(I) / Close) : Mix(CutC + 0.02, DropsTo - 0.05, static_cast<double>(I - Close) / (Drops - 1 - Close)), S = T - Born;
	if (S < 0.0 || S >= DropFalls || T >= Ends) return D;
	// where on the steel it came off: the blade across the picture first, then the halves, then under the fists
	const double Along = 0.22 + 0.62 * (0.5 + 0.5 * std::sin(2.39996 * I));
	const int Hand = I % 2;
	V3 P;
	if (Born < PartsFrom)
	{
		const V3 F = HeldAt(1, Born), W = BladeWay(2, Born);
		P = { F.R + W.R * SwordLong * Along, F.U + W.U * SwordLong * Along - 0.02, F.F + W.F * SwordLong * Along };
	}
	else
	{
		const V3 F = HeldAt(Hand, Born), W = BladeWay(Hand, Born);
		const double Up = Born < FallsFrom ? SwordLong * Along * 0.6 : -0.08;
		P = { F.R + W.R * Up, F.U + W.U * Up - 0.02, F.F + W.F * Up };
	}
	// a thick drop: it lets go slowly and falls a little slower than a stone
	const double Fell = 0.5 * 8.4 * S * S, Out = 0.05 * std::cos(1.7 * I) * S;
	D.At = { P.R + Out, P.U - Fell, P.F + 0.04 * S };
	D.Way = { Out * 0.2, -1.0, 0.0 };
	D.bSeen = D.At.U > 0.01;
	D.Size = Mix(DropLeast, DropMost, 0.5 + 0.5 * std::sin(4.1 * I)) * Eased(Over(S, 0.0, 0.08));
	D.Long = 1.0 + 0.9 * Eased(Over(S, 0.05, 0.40));
	return D;
}

FSpot FatherAt(double T)
{
	const double K = Eased(Over(T, HeatFrom, HeatTo));
	return { Mix(FatherX, FatherAsideX, K), Mix(FatherZ, FatherAsideZ, K) };
}

EAfter AfterAt(double T, bool bShown)
{
	if (!bShown || T < ChainsFrom) return EAfter::Burns;
	return T < RedOut ? EAfter::Cools : EAfter::Stands;
}

FHands CoolsAt(double Since, double LeftAt)
{
	FHands H = HandsAt(Ends);
	const FHands Was = HandsAt(std::max(LeftAt, CoolsFrom));
	const double K = Eased(Over(Since, 0.0, Burn));
	H.bSword = H.bSteel = H.bHalves = H.bHangs = false;
	H.bChains = H.bBlades = H.bWound = true;
	H.Hang = Held;
	H.In = H.Edge = 1.0;
	H.BladeHeat = Mix(Was.BladeHeat, 0.35, K);
	H.Red = Mix(Was.Red, 0.0, K);
	H.Own = Mix(Was.Own, 1.0, K);
	return H;
}

FTaken TakenAt(double T)
{
	// (the way the lens is made for: the-last-god/forge/frame_forge.py, carried())
	FTaken F;
	const double S = std::max(0.0, T - TakenLift);
	F.bLifted = T >= TakenLift;
	F.bHidden = T >= TakenHide;
	F.X = LiesX - 0.05 * S;
	F.Up = LiesUp + (S < 1.6 ? 0.34 * S * S : 0.34 * 2.56 + 1.09 * (S - 1.6));
	F.Z = LiesZ - (S < 2.6 ? 0.16 * S * S * S : 0.16 * 17.576 + 3.24 * (S - 2.6));
	F.ClipAt = std::min(S, TakenClip);
	return F;
}

FAshNow AshAt(int I, double T)
{
	FAshNow N;
	if (I < 0 || I >= AshCards) return N;
	const FAshCard& A = Ash[I];
	const double In = Eased(Over(T, AshFrom + A.Late, AshFrom + A.Late + 1.2)), Out = 1.0 - Eased(Over(T, TakenHide + 0.05, 41.5));
	// (while he lies it creeps in low over the snow; what stands behind him comes up as it lifts him)
	const double Lift = Eased(Over(T, TakenLift - 0.2, TakenLift + 0.6)), Over1 = A.Near > 0.0 ? Eased(Over(T, AshCloses, AshOver)) : 0.0;
	N.Thick = In * Out;
	N.Side = A.Side * (1.0 + 0.5 * (1.0 - In)) * (1.0 - 0.4 * Over1);
	N.Up = A.Up - (A.Near < 0.0 ? 0.6 * (1.0 - Lift) : 0.0) + 1.05 * Over1;
	N.Near = A.Near;
	N.Size = A.Size * (0.75 + 0.25 * In) * (1.0 + 0.6 * Over1);
	N.Roll = A.Roll + (I % 2 ? 14.0 : -14.0) * (T - AshFrom);
	return N;
}

double SonReaches(double T) { return Eased(Over(T, TakenShot - 0.1, TakenShot + 0.7)); }

FCost CostAt(double T)
{
	// draws and triangles beside what the same picture of today holds: he, his gloves, his father, the sword, the chain wound round his
	// forearms (it is there today, before there is one) and the flames, which wait too small to be seen from the scene's opening on
	FCost C;
	const auto Add = [&C](bool bShown, int Draws, int Triangles) { if (bShown) { C.Draws += Draws; C.Triangles += Triangles; } };
	if (T < Begins || T >= Ends) return C;
	const FHands H = HandsAt(T);
	Add(!H.bSword, -2, -918);
	Add(!H.bWound, -2, -7840);
	Add(LookAt(EPiece::Sword, T).bShown, 1, 918);
	Add(LookAt(EPiece::Half, T).bShown, 2, 1624);
	Add(LookAt(EPiece::Flow, T).bShown, 2, 2336);
	Add(LookAt(EPiece::Coil, T).bShown, 2, 7840);
	Add(LookAt(EPiece::Brand, T).bShown, 2, 3082);
	Add(LookAt(EPiece::Fist, T).bShown, 2, 2000);
	Add(LookAt(EPiece::Veins, T).bShown, 1, 4547);
	bool bDrops = false;
	for (int I = 0; I < Drops; ++I) bDrops = bDrops || DropAt(I, T).bSeen;
	Add(bDrops, 1, Drops * 64);
	Add(H.bChains, 2, 2 * 5 * 256);     // the links between fist and blade
	Add(H.bBlades, 8, 3082);            // the game's own blades, four metals each
	return C;
}
}
}
