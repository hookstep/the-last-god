// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGFatherRaid.h"

#include "LGCore/LGForge.h"

#include <algorithm>
#include <cmath>

namespace LGCore
{
namespace FatherRaid
{
namespace
{
	constexpr double Pi = 3.14159265358979323846;
	double Rad(double D) { return D * Pi / 180.0; }
	double Wrap(double D)
	{
		D = std::fmod(D, 360.0);
		if (D > 180.0) D -= 360.0;
		if (D <= -180.0) D += 360.0;
		return D;
	}
	V2 Dir(double Yaw) { return { std::cos(Rad(Yaw)), std::sin(Rad(Yaw)) }; }
	V2 Along(V2 A, V2 D, double S) { return { A.X + D.X * S, A.Z + D.Z * S }; }
	double Dist(V2 A, V2 B) { return std::hypot(A.X - B.X, A.Z - B.Z); }
	double YawTo(V2 A, V2 B) { return std::atan2(B.Z - A.Z, B.X - A.X) * 180.0 / Pi; }
	double Clamp(double V, double Lo, double Hi) { return std::min(Hi, std::max(Lo, V)); }
	double Toward(double V, double To, double Most) { return V + Clamp(To - V, -Most, Most); }
	double Ease(double T) { T = Clamp(T, 0.0, 1.0); return T * T * (3.0 - 2.0 * T); }

	// ---------------------------------------------------------------- the yard: what he walks round (measured from the level's
	// own props, his body included). The snow bank and the planks are low, but a foot on them would leave the ground
	struct FDisc { double X, Z, R; };
	constexpr FDisc Yard[] = {
		{ -4.0, 10.0, 1.15 },                                                                 // the fire
		{ -3.2, 11.0, 0.90 }, { -4.0, 11.9, 0.95 }, { -4.9, 12.9, 0.95 }, { -5.8, 13.9, 0.95 }, // the snow bank
		{ -2.7, 9.95, 0.55 }, { -2.1, 10.85, 0.55 },                                          // planks on the ground
		{ -4.0, 15.9, 1.00 }, { -5.3, 17.3, 2.00 }, { -3.8, 18.5, 0.75 }, { -3.9, 19.8, 1.00 }, // crates, the stall, the barrels, the rack
		{ 2.8, 16.0, 1.75 }, { 4.3, 11.4, 1.90 }, { 5.0, 16.0, 1.20 },                        // the well, the cart, the other fire
	};
	// (and the trodden lane beyond it, up to the gate and down the path his son comes by: the level's builder keeps it clear
	// of everything to 3 m from its middle, Scripts/build_chapter1.py and build_wilds.py)
	bool InYard(V2 P) { return (P.X > -6.4 && P.X < 2.8 && P.Z > 5.2 && P.Z < 20.6) || (std::fabs(P.X) < 2.4 && P.Z > -1.0 && P.Z < 27.0); }
	bool In(V2 P, V2 From, V2 C, double R) // (from inside one, the way out is free)
	{
		const double X = P.X - C.X, Z = P.Z - C.Z;
		return X * X + Z * Z < R * R && Dist(P, C) < Dist(From, C) - 0.02;
	}
	bool Blocked(V2 P, V2 From, double Extra)
	{
		if (!InYard(P) && InYard(From)) return true;
		for (const FDisc& D : Yard)
			if (In(P, From, { D.X, D.Z }, D.R + Extra)) return true;
		return false;
	}
	bool Stands(V2 P) { return !Blocked(P, { 1e6, 1e6 }, 0.0) && InYard(P); } // ground a man can stand on

	// ---------------------------------------------------------------- the walk: one round of Walk_Loop is 1.30 m, one of
	// Jog_Fwd_Loop 5.0 m, the left foot down at the start of both and the right one half way
	constexpr double WalkStride = 1.30, RunStride = 5.0;
	double Stride(double R) { return WalkStride + (RunStride - WalkStride) * R; }
	constexpr double SlowBeat = 0.36, StrollBeat = 0.75, StepBeat = 0.85, BriskBeat = 0.95, BriskRun = 0.16, RunBeat = 1.22, RunRun = 0.55;

	// ---------------------------------------------------------------- the steps inside a blow and a hit, metres along his
	// facing: where the foot on the ground says the body is (measured from the clips)
	constexpr double CutTravel[][2] = { { 0.0, 0.0 }, { 0.033, 0.02 }, { 0.067, 0.14 }, { 0.10, 0.28 }, { 0.133, 0.42 }, { 0.167, 0.56 }, { 0.20, 0.67 }, { 0.233, 0.75 }, { 0.267, 0.82 }, { 0.30, 0.87 }, { 0.333, 0.91 }, { 0.367, 0.92 }, { 0.433, 0.92 } };
	constexpr double CutBackTravel[][2] = { { 0.0, 0.0 }, { 0.133, 0.03 }, { 0.267, 0.06 }, { 0.40, 0.14 }, { 0.533, 0.23 }, { 0.667, 0.29 }, { 0.80, 0.31 }, { 0.967, 0.32 } };
	constexpr double StruckTravel[][2] = { { 0.0, 0.0 }, { 0.20, -0.08 }, { 0.30, -0.16 }, { 0.40, -0.28 }, { 0.50, -0.39 }, { 0.60, -0.46 }, { 0.70, -0.53 }, { 0.80, -0.60 }, { 0.90, -0.67 }, { 1.00, -0.75 }, { 1.10, -0.82 }, { 1.567, -0.82 } };
	template <int Num> double Read(const double (&T)[Num][2], double At)
	{
		if (At <= T[0][0]) return T[0][1];
		for (int I = 1; I < Num; ++I)
			if (At <= T[I][0]) return T[I - 1][1] + (T[I][1] - T[I - 1][1]) * (At - T[I - 1][0]) / (T[I][0] - T[I - 1][0]);
		return T[Num - 1][1];
	}

	// on his way to the fire he passes east of the planks and comes at it from below
	constexpr V2 LaneTurn{ -1.25, 10.2 };

	// the lying body: the fall ends with his hips 0.55 m behind his feet's place, the clip he raises himself in starts with them
	// 0.24 m behind it: he starts his fall this much ahead of FallAt and the change of clips takes it back
	constexpr double LieShift = 0.31;
	V2 FallStart() { return Along(FallAt, Dir(FallYaw), LieShift); }
	// somebody stands where he would lie: his feet at the place he falls from, his head 1.5 m behind them
	bool OnThePlace(V2 P)
	{
		const V2 From = FallStart(), D = Dir(FallYaw + 180.0);
		const double S = Clamp((P.X - From.X) * D.X + (P.Z - From.Z) * D.Z, -0.1, 1.5);
		return Dist(P, Along(From, D, S)) < 0.75;
	}

	constexpr double PropAt = 0.55;   // raised on his arms (ALGGameMode::FatherPropT)

	// ---------------------------------------------------------------- a way that also ends in a direction: an arc, a straight, an
	// arc, no turn tighter than R (he always walks forward, so his feet never slide). The shortest of the four
	struct FWay
	{
		double Length = 1e9;   // metres to go
		double Arc = 0.0;      // degrees of the first arc still to turn, + to his right
		double Straight = 0.0, Last = 0.0; // the metres after it, and the last arc's degrees
	};
	double Circle(double A)
	{
		A = std::fmod(A, 2.0 * Pi);
		if (A < 0.0) A += 2.0 * Pi;
		return A > 2.0 * Pi - 0.35 ? A - 2.0 * Pi : A;   // (a little past it is a little back, not a whole circle)
	}
	FWay WayTo(V2 From, double FromYaw, V2 To, double ToYaw, double R)
	{
		const double Dx = (To.X - From.X) / R, Dz = (To.Z - From.Z) / R, D = std::hypot(Dx, Dz), Th = D > 1e-9 ? std::atan2(Dz, Dx) : 0.0;
		const double A = Rad(FromYaw) - Th, B = Rad(ToYaw) - Th, Sa = std::sin(A), Sb = std::sin(B), Ca = std::cos(A), Cb = std::cos(B), Cab = std::cos(A - B);
		FWay Best;
		const auto Try = [&](double T, double P, double Q, int Side, int Side2)
		{
			const double Len = (std::fabs(T) + P + std::fabs(Q)) * R;
			if (Len < Best.Length) Best = { Len, Side * T * 180.0 / Pi, P * R, Side2 * Q * 180.0 / Pi };
		};
		double P2 = 2.0 + D * D - 2.0 * Cab + 2.0 * D * (Sa - Sb);
		if (P2 >= 0.0) { const double H = std::atan2(Cb - Ca, D + Sa - Sb); Try(Circle(H - A), std::sqrt(P2), Circle(B - H), 1, 1); }
		P2 = 2.0 + D * D - 2.0 * Cab + 2.0 * D * (Sb - Sa);
		if (P2 >= 0.0) { const double H = std::atan2(Ca - Cb, D - Sa + Sb); Try(Circle(A - H), std::sqrt(P2), Circle(H - B), -1, -1); }
		P2 = -2.0 + D * D + 2.0 * Cab + 2.0 * D * (Sa + Sb);
		if (P2 >= 0.0) { const double P = std::sqrt(P2), H = std::atan2(-Ca - Cb, D + Sa + Sb) - std::atan2(-2.0, P); Try(Circle(H - A), P, Circle(H - B), 1, -1); }
		P2 = -2.0 + D * D + 2.0 * Cab - 2.0 * D * (Sa + Sb);
		if (P2 >= 0.0) { const double P = std::sqrt(P2), H = std::atan2(Ca + Cb, D - Sa - Sb) - std::atan2(2.0, P); Try(Circle(A - H), P, Circle(B - H), -1, 1); }
		return Best;
	}
	// true when every step along it is free
	template <typename FFree> bool AllFree(V2 P, double Yaw, const FWay& Way, double R, FFree Free)
	{
		const double Bend = 180.0 / Pi / R;
		const auto Leg = [&](double Metres, double Turn)
		{
			for (double Left = Metres; Left > 1e-6; Left -= 0.12)
			{
				const double S = std::min(0.12, Left);
				Yaw += Turn * S * 0.5;
				P = Along(P, Dir(Yaw), S);
				Yaw += Turn * S * 0.5;
				if (!Free(P)) return false;
			}
			return true;
		};
		return Leg(std::fabs(Way.Arc) / Bend, Way.Arc < 0.0 ? -Bend : Bend) && Leg(Way.Straight, 0.0) && Leg(std::fabs(Way.Last) / Bend, Way.Last < 0.0 ? -Bend : Bend);
	}
	constexpr double PullRate = 1.5;
	constexpr double HitTurns = 66.0, HitTurnsIn = 0.18; // degrees a blow wrenches him round at the most, and in how many seconds
	constexpr double BentTurn = 0.46;   // metres: the tightest round he walks, bent
}

const FClip& ClipOf(EClip C)
{
	static const FClip Clips[static_cast<int>(EClip::Count)] = {
		{ "Retargeted/UAL1_Standard_Anim_Armature_Idle_Loop", 2.5, 0.0, true },
		{ "Retargeted/UAL1_Standard_Anim_Armature_Walk_Loop", 1.333, WalkStride, true },
		{ "Retargeted/UAL1_Standard_Anim_Armature_Jog_Fwd_Loop", 0.933, RunStride, true },
		{ "Retargeted/UAL2_Standard_Armature_Sword_Block", 1.233, 0.0, false },
		{ "Retargeted/UAL2_Standard_Armature_Sword_Regular_A", 0.433, 0.0, false },
		{ "Retargeted/UAL2_Standard_Armature_Sword_Regular_A_Rec", 0.967, 0.0, false },
		{ "Retargeted/UAL2_Standard_Armature_Idle_Lantern_Loop", 2.5, 0.0, true },
		{ "Retargeted/UAL2_Standard_Armature_Farm_Harvest", 2.5, 0.0, false },
		{ "V10/V10_Clips_Anim_Armature_turn_l", 1.70, 0.0, false },
		{ "V10/V10_Clips_Anim_Armature_turn_r", 1.70, 0.0, false },
		{ "V10/V10_Clips_Anim_Armature_knock_h", 1.567, 0.0, false },
		{ "Retargeted/UAL2_Standard_Armature_Zombie_Walk_Fwd_Loop", 1.333, 1.40, true },
		{ "Retargeted/UAL1_Standard_Anim_Armature_Death01", 2.40, 0.0, false },
		{ "Retargeted/UAL2_Standard_Armature_LayToIdle", 1.533, 0.0, false },
	};
	return Clips[static_cast<int>(C)];
}

double TravelOf(EClip C, double At)
{
	switch (C)
	{
	case EClip::Cut: return Read(CutTravel, At);
	case EClip::CutBack: return Read(CutBackTravel, At);
	case EClip::Struck: return Read(StruckTravel, At);
	default: return 0.0;
	}
}

double BladeDown(double SinceGiven) { return BladeSinks * Ease((SinceGiven - TakeFor) / 0.5); }

const char* NameOf(EAct A)
{
	static const char* const Names[] = { "watch", "bring", "give", "behind his son at the forge", "fetch", "pull", "hold", "help", "struck", "return", "stagger", "fall", "down" };
	return Names[static_cast<int>(A)];
}

V2 LogHandle()
{
	// where his right hand is as it closes (Farm_Harvest at GrabAt: the fist 0.35 m ahead, 0.13 m to his right, GrabUp high)
	const double Y = YawTo(PullAt, Fire);
	return Along(Along(PullAt, Dir(Y), 0.35), Dir(Y + 90.0), 0.13);
}

// ---------------------------------------------------------------- the picture
double FPlan::FLayer::Share() const { return In <= 0.0 ? 1.0 : Ease(Age / In); }

void FPlan::Lay(EClip C, double In, double From, double Rate)
{
	if (N > 0 && L[N - 1].Clip == C && ClipOf(C).bLoop) return;
	if (N == MaxLayers)
	{
		for (int I = 1; I < N; ++I) L[I - 1] = L[I];
		--N;
	}
	FLayer& A = L[N++];
	A = FLayer();
	A.Clip = C;
	A.At = From;
	A.Rate = Rate;
	A.In = N == 1 ? 0.0 : In;
}

int FPlan::Show(FShow (&Out)[MaxShow]) const
{
	int K = 0;
	for (int I = 0; I < N && K < MaxShow; ++I)
	{
		const FLayer& A = L[I];
		const FClip& C = ClipOf(A.Clip);
		const double S = I == 0 ? 1.0 : A.Share();
		if (S <= 0.001) continue;
		if (A.Clip == EClip::Walk)
		{
			// the walk and the run keep step (the same foot down at the same part of the round), the run's part laid over
			const double Round = A.At - std::floor(A.At), Fast = S * Run;
			Out[K++] = { EClip::Walk, Round * C.Seconds, Fast < 0.999 ? S * (1.0 - Run) / (1.0 - Fast) : 0.0 };
			if (Fast > 0.001 && K < MaxShow) Out[K++] = { EClip::Jog, Round * ClipOf(EClip::Jog).Seconds, Fast };
			continue;
		}
		Out[K++] = { A.Clip, C.bLoop ? A.At - std::floor(A.At / C.Seconds) * C.Seconds : Clamp(A.At, 0.0, C.Seconds), S };
	}
	return K;
}

double FPlan::WeightOf(EClip C) const
{
	FShow S[MaxShow];
	const int K = Show(S);
	double Left = 1.0, W = 0.0;
	for (int I = K - 1; I >= 0; --I)
	{
		const double Part = I == 0 ? 1.0 : S[I].Share;
		if (S[I].Clip == C) W += Left * Part;
		Left *= 1.0 - Part;
	}
	return W;
}

double FPlan::HeldOut() const { return Ease(Held); }

void FPlan::Advance(double Dt)
{
	// (the arm goes on in the clip he stands in when he has come up: once that is the whole pose there is nothing to lay over it)
	HeldAt = Held > 0.0 ? std::fmod(HeldAt + Dt, ClipOf(EClip::Offer).Seconds) : 0.0;
	if (Act != EAct::Bring && (Act != EAct::Give || WeightOf(EClip::Offer) > 0.999)) Held = Act == EAct::Give ? 0.0 : std::max(0.0, Held - Dt / 0.2);
	Beat = Toward(Beat, WantBeat * Hold, (Hold < 0.2 ? 6.0 : 3.6) * Dt);
	Run = Toward(Run, Hold < 1.0 ? 0.0 : WantRun, 1.9 * Dt);
	Hold = 1.0;
	double Left = 1.0, Way = 0.0;
	for (int I = N - 1; I >= 0; --I)
	{
		FLayer& A = L[I];
		const double Before = I == 0 ? 1.0 : A.Share();
		A.Age += Dt;
		const double S = I == 0 ? 1.0 : A.Share(), W = Left * S;
		const FClip& C = ClipOf(A.Clip);
		const double Was = A.At;
		if (A.Clip == EClip::Walk)
		{
			A.At += Beat * Dt;
			Way += W * Beat * Stride(Run) * Dt;
			// (a foot comes down at the start of the round and half way through it)
			if (W > 0.5 && std::floor(A.At * 2.0) != std::floor(Was * 2.0)) Now.bFoot = true;
		}
		else if (A.Clip == EClip::Wounded)
		{
			A.At += A.Rate * Dt;
			Way += W * C.Stride / C.Seconds * A.Rate * Dt;
			if (W > 0.5 && std::floor(A.At / C.Seconds * 2.0) != std::floor(Was / C.Seconds * 2.0)) Now.bFoot = true;
		}
		else if (A.Clip == EClip::Guard)
		{
			// down into the guard, then the log sways a little before him for as long as he holds it
			A.At += A.Rate * Dt;
			if (A.At > 0.30 && A.Rate > 0.5) A.Rate = 0.34;
			if (A.At > 0.58 && A.Rate > 0.0) A.Rate = -0.34;
			if (A.At < 0.28 && A.Rate < 0.0) A.Rate = 0.34;
		}
		else if (A.Clip == EClip::Prop)
		{
			// up onto his arms, then his breath
			if (SwayT <= 0.0 && A.At < PropAt) A.At = std::min(PropAt, A.At + (0.25 + 1.1 * Ease((PropAt + 0.12 - A.At) / 0.4)) * Dt);
			else { SwayT += Dt; A.At = PropAt + 0.016 * std::sin(SwayT * 2.0 * Pi / 2.9); }
			Way -= LieShift * (S - Before);
		}
		else
		{
			A.At += A.Rate * Dt;
			if (!C.bLoop) A.At = Clamp(A.At, 0.0, C.Seconds);
			Way += W * (TravelOf(A.Clip, A.At) - TravelOf(A.Clip, Was));
		}
		Left *= 1.0 - S;
	}
	At = Along(At, Dir(Yaw), Way);
	LastSpeed = Dt > 0.0 ? Way / Dt : 0.0;
	for (int I = N - 1; I > 0; --I)
		if (L[I].Share() >= 1.0)
		{
			for (int K = I; K < N; ++K) L[K - I] = L[K];
			N -= I;
			break;
		}
	const double Quiet = WeightOf(EClip::Idle) + WeightOf(EClip::Guard) + WeightOf(EClip::Offer);
	Still = Quiet > 0.7 ? Still + Dt : 0.0;
}

// ---------------------------------------------------------------- the ground
bool FPlan::Hits(const FWorld& W, V2 P, V2 From, double Extra, double In0, double Keep) const
{
	if (Blocked(P, From, Extra)) return true;
	if (Act < EAct::Fetch) return false;
	if (In(P, From, W.Arin, Keep + 0.15 + Extra) || In(P, From, W.Lens, Keep + 0.15 + Extra)) return true;
	// (a raider who runs is looked for where he will be when he himself is there)
	for (int I = 0; I < W.NumFoes; ++I)
		if (In(P, From, Along(W.Foes[I].At, W.Foes[I].Go, In0), 1.15 + Extra)) return true;
	return false;
}

double FPlan::Steer(const FWorld& W, V2 To) const
{
	const double Pace = std::max(0.9, std::fabs(LastSpeed)), Straight = YawTo(At, To), Look = std::min(Dist(At, To), 1.6 + 0.75 * Pace);
	double Best = Straight, BestCost = 1e9;
	for (int K = 0; K <= 32; ++K)
	{
		const double Off = ((K + 1) / 2) * 10.0 * (K % 2 ? 1.0 : -1.0), H = Straight + Off;
		double Free = Look, Open = Look;
		for (double S = 0.15; S <= Look; S += 0.15)
		{
			const V2 P = Along(At, Dir(H), S);
			if (Open == Look && Blocked(P, At, 0.0)) Open = S - 0.15;
			if (Free == Look && Hits(W, P, At, 0.0, S / Pace)) { Free = S - 0.15; break; }
		}
		// (what stands in the yard weighs more than a man who will have moved)
		const double Cost = std::fabs(Off) / 60.0 + (Look > 0.0 ? 5.0 * (1.0 - Open / Look) + 3.0 * (1.0 - Free / Look) : 0.0) + std::fabs(Wrap(H - Yaw)) / 200.0;
		if (Cost < BestCost - 1e-9) { BestCost = Cost; Best = H; }
	}
	return Best;
}

bool FPlan::Clear(const FWorld& W, double Metres) const
{
	const V2 D = Dir(Metres < 0.0 ? Yaw + 180.0 : Yaw);
	for (double S = 0.2; S <= std::fabs(Metres) + 0.1; S += 0.2)
		if (Hits(W, Along(At, D, S), At, 0.1, 0.0, Act == EAct::Help ? KeepBeside : KeepOff)) return false;
	return true;
}

const FFoe* FPlan::Nearest(const FWorld& W, V2 To) const
{
	const FFoe* Best = nullptr;
	for (int I = 0; I < W.NumFoes; ++I)
		if (!Best || Dist(W.Foes[I].At, To) < Dist(Best->At, To)) Best = &W.Foes[I];
	return Best;
}

V2 FPlan::BestPost(const FWorld& W) const
{
	// the lane is held where the player can see it: some five metres from his son, on the houses' side, inside the
	// picture and never between the lens and Arin; clear of the yard's things and of the raiders
	const double Near = Dist(W.Lens, W.Arin), ToHim = YawTo(W.Lens, W.Arin);
	V2 Best = Post;
	double BestCost = 1e9;
	for (double X = -3.0; X <= 1.51; X += 0.5)
		for (double Z = 4.0; Z <= 22.01; Z += 0.5)
		{
			const V2 P{ X, Z };
			bool bFree = InYard(P);
			for (const FDisc& D : Yard)
				if (Dist(P, { D.X, D.Z }) < D.R + 0.25) { bFree = false; break; }
			if (!bFree) continue;
			const double ToSon = Dist(P, W.Arin), ToLens = Dist(P, W.Lens);
			double Cost = std::fabs(ToSon - 4.8) + (ToSon < 2.8 ? 6.0 : 0.0) + 0.22 * Dist(P, Lane) + 0.30 * Dist(P, At);
			if (Near > 0.5)
			{
				const double Way = YawTo(W.Lens, P), Off = std::fabs(Wrap(Way - W.LensYaw)), Past = std::fabs(Wrap(Way - ToHim));
				Cost += std::max(0.0, Off - 24.0) / 9.0;
				if (Past < 12.0) Cost += (12.0 - Past) / 8.0;
				if (ToLens < Near + 1.0) Cost += Off < 45.0 ? 5.0 : 2.0;
			}
			for (int I = 0; I < W.NumFoes; ++I) Cost += 1.8 * std::max(0.0, 2.7 - Dist(P, W.Foes[I].At));
			// (one raider left: near enough to strike at him with the fire)
			if (W.NumFoes == 1) Cost += 0.8 * std::max(0.0, Dist(P, W.Foes[0].At) - 3.3);
			if (Cost < BestCost) { BestCost = Cost; Best = P; }
		}
	return Best;
}

bool FPlan::HelpAt(const FWorld& W, const FFoe& R, V2& Out) const
{
	// beside the raider's line to Arin, inside his blow's reach and out of Arin's way: whichever side is nearer and free.
	// Only ground he can stand on: with the fight outside the yard there is none, and he holds the lane instead
	const double To = YawTo(R.At, W.Arin);
	double BestCost = 5.9;
	for (const double Side : { -52.0, 52.0, -40.0, 40.0 })
		for (const double Off : { 2.35, 2.1 })
		{
			const V2 P = Along(R.At, Dir(To + Side), Off);
			if (!Stands(P)) continue;
			double Cost = 0.5 * Dist(P, At) + 0.12 * Dist(P, FallAt) + (std::fabs(Side) < 45.0 ? 0.6 : 0.0) + (Off < 2.2 ? 0.3 : 0.0);
			if (Dist(P, W.Arin) < KeepOff + 0.1) Cost += 6.0;
			if (Dist(P, W.Lens) < KeepOff + 0.4) Cost += 6.0;
			// (and nothing behind him that the blow would throw him into)
			if (Blocked(Along(P, Dir(YawTo(R.At, P)), 0.82), P, 0.0)) Cost += 1.5;
			if (Cost < BestCost) { BestCost = Cost; Out = P; }
		}
	return BestCost < 5.9;
}

bool FPlan::CutFits(const FWorld& W, const FFoe& R) const
{
	// the fire at the raider who is near: the log's end sweeps 1.8 m ahead of where he stood, he himself comes 0.92 m forward
	const double D = Dist(At, R.At);
	const bool bBeside = Act == EAct::Help;
	if (!bLog || SinceCut <= CutPause || D <= (bBeside ? 1.95 : 2.35) || D >= 3.7) return false;
	if (Dist(Along(At, Dir(Yaw), 1.25), W.Arin) <= KeepOff + (bBeside ? 0.1 : 0.3)) return false;
	return bBeside ? !Blocked(Along(At, Dir(Yaw), 1.0), At, 0.0) && !Blocked(Along(At, Dir(Yaw), 0.5), At, 0.0) : Clear(W, 1.0);
}

bool FPlan::FireIsFree(const FWorld& W) const
{
	if (Dist(W.Arin, PullAt) < KeepOff + 0.3 || Dist(W.Lens, PullAt) < KeepOff + 0.3) return false;
	for (int I = 0; I < W.NumFoes; ++I)
		if (Dist(W.Foes[I].At, PullAt) < 1.6) return false;
	return true;
}

// ---------------------------------------------------------------- what he does with his body
void FPlan::Stand(double For) { Do = EDo::Stand; DoT = 0.0; DoFor = For; WantBeat = 0.0; WantRun = 0.0; Lay(EClip::Idle, 0.24); }
void FPlan::Guard(double For)
{
	Do = EDo::Guard; DoT = 0.0; DoFor = For; WantBeat = 0.0; WantRun = 0.0;
	if (N > 0 && L[N - 1].Clip == EClip::Guard) return;
	Lay(EClip::Guard, 0.20, 0.0, 1.25);
}
void FPlan::LookAtBlade(double For) { Do = EDo::Look; DoT = 0.0; DoFor = For; WantBeat = 0.0; WantRun = 0.0; Lay(EClip::Offer, 0.45, HeldAt); }

void FPlan::Turn(double To)
{
	Do = EDo::Turn;
	DoT = 0.0;
	Yaw0 = Yaw;
	Yaw1 = Yaw + Wrap(To - Yaw);
	DoFor = Clamp(std::fabs(Yaw1 - Yaw0) / 175.0, 0.32, 1.0);
	WantBeat = 0.0;
	WantRun = 0.0;
	Lay(Yaw1 > Yaw0 ? EClip::TurnR : EClip::TurnL, 0.12, 0.20, 1.35 / DoFor);
}

void FPlan::Go(V2 To, double InBeat, double InRun)
{
	Do = EDo::Go;
	DoT = 0.0;
	Goal = To;
	WantBeat = InBeat;
	WantRun = InRun;
	Turnabout = 0;
	// (standing with his back to it: he turns on his feet first)
	const double Off = Wrap(YawTo(At, To) - Yaw);
	if (std::fabs(Off) > 80.0 && std::fabs(LastSpeed) < 0.6)
	{
		Turn(Yaw + Off);
		Do = EDo::Go;
		Turnabout = 1;
		Goal = To;
		Yaw0 = Yaw;
		Beat = 0.0;
		WantBeat = InBeat;
		WantRun = InRun;
		return;
	}
	if (N == 0 || L[N - 1].Clip != EClip::Walk) { Beat = std::max(0.0, InBeat * 0.6); Lay(EClip::Walk, 0.18); }
}

void FPlan::Walk(double InBeat, double InRun)
{
	Do = EDo::Go;
	DoT = 0.0;
	Turnabout = 0;
	WantBeat = InBeat;
	WantRun = InRun;
	if (N == 0 || L[N - 1].Clip != EClip::Walk) { Beat = InBeat * 0.6; Lay(EClip::Walk, 0.18); }
}

void FPlan::StepBy(double Metres)
{
	Do = EDo::Step;
	DoT = 0.0;
	StepLeft = std::fabs(Metres);
	WantBeat = Metres < 0.0 ? -StepBeat : StepBeat;
	WantRun = 0.0;
	if (N == 0 || L[N - 1].Clip != EClip::Walk) { Beat = WantBeat * 0.6; Lay(EClip::Walk, 0.16); }
}

void FPlan::CutAt()
{
	Do = EDo::Cut;
	DoT = 0.0;
	SinceCut = 0.0;
	CutPause = 2.7 + 0.9 * std::sin(Clock * 2.9);
	bSwung = false;
	WantBeat = 0.0;
	WantRun = 0.0;
	Lay(EClip::Cut, 0.10, 0.0, 0.88);
}

bool FPlan::Doing(const FWorld& W)
{
	const double Dt = W.Dt;
	const FFoe* R = Nearest(W, At);
	switch (Do)
	{
	case EDo::Stand:
	case EDo::Guard:
	case EDo::Look:
		// (his feet stay: the little he turns with a raider who moves is the waist's)
		if (R && Act >= EAct::Hold) Yaw = Wrap(Yaw + Clamp(Wrap(YawTo(At, R->At) - Yaw), -16.0 * Dt, 16.0 * Dt));
		return DoT >= DoFor;
	case EDo::Turn:
		Yaw = Wrap(Yaw0 + (Yaw1 - Yaw0) * Ease(DoT / DoFor));
		return DoT >= DoFor;
	case EDo::Go:
	{
		if (Turnabout == 1)
		{
			Yaw = Wrap(Yaw0 + (Yaw1 - Yaw0) * Ease(DoT / DoFor));
			if (DoT < DoFor * 0.85) return false;
			Turnabout = 0;
			DoT = 0.0;
			Beat = WantBeat * 0.5;
			Lay(EClip::Walk, 0.2);
			return false;
		}
		const double D = Dist(At, Goal), Off = Wrap(Steer(W, Goal) - Yaw), Most = (Run > 0.25 ? 230.0 : 170.0) * Dt;
		Yaw = Wrap(Yaw + Clamp(Off, -Most, Most));
		if (D < 1.5 && WantRun > 0.2 && !bPassing) { WantRun = 0.0; WantBeat = BriskBeat; }
		// (short steps while he comes round, so that he does not swing out wide)
		Hold = std::fabs(Off) > 35.0 ? 0.55 : 1.0;
		// (and nearly none while something of the yard stands right before him: he turns away from it first)
		if (std::fabs(Off) > 6.0 && Blocked(Along(At, Dir(Yaw), 0.22 + 0.30 * std::fabs(LastSpeed)), At, 0.0)) Hold = 0.10;
		return D < 0.10 + std::fabs(LastSpeed) * 0.13 || DoT > 9.0;
	}
	case EDo::Step:
	{
		// (stepping, his feet leave the ground: he turns with the raider as he goes)
		if (R && Act >= EAct::Hold) Yaw = Wrap(Yaw + Clamp(Wrap(YawTo(At, R->At) - Yaw), -85.0 * Dt, 85.0 * Dt));
		StepLeft -= std::fabs(LastSpeed) * Dt;
		if (!Clear(W, WantBeat < 0.0 ? -0.2 : 0.2)) return true;
		return StepLeft <= std::fabs(LastSpeed) * 0.12 || DoT > 2.2;
	}
	case EDo::Cut:
	{
		FLayer& A = L[N - 1];
		if (A.Clip == EClip::Cut)
		{
			if (R && DoT < 0.2) Yaw = Wrap(Yaw + Clamp(Wrap(YawTo(At, R->At) - Yaw), -200.0 * Dt, 200.0 * Dt));
			if (!bSwung && A.At >= 0.17) { bSwung = true; Now.bSwing = true; }
			if (A.At >= 0.43) Lay(EClip::CutBack, 0.05);
			return false;
		}
		return A.Clip != EClip::CutBack || A.At >= 0.72;
	}
	case EDo::Pull:
	{
		FLayer& A = L[N - 1];
		if (DoT < 0.35) Yaw = Wrap(Yaw + Clamp(Wrap(YawTo(At, Fire) - Yaw), -60.0 * Dt, 60.0 * Dt));
		if (!bGrabbed && A.Clip == EClip::Pull && A.At >= GrabAt) { bGrabbed = true; bLog = true; Now.bGrab = true; }
		return A.Clip != EClip::Pull || A.At >= 2.12;
	}
	case EDo::Struck:
	{
		if (DoT < HitTurnsIn) Yaw = Wrap(Yaw + Clamp(Wrap(YawTo(At, HurtFrom) - Yaw), -HitTurns / HitTurnsIn * Dt, HitTurns / HitTurnsIn * Dt));
		if (bLog && DoT >= 0.09) { bLog = false; Now.bDrop = true; }
		return DoT >= 1.32;
	}
	default:
		return true;
	}
}

bool FPlan::Crowded(const FWorld& W)
{
	if (Do != EDo::Stand && Do != EDo::Guard && Do != EDo::Look && !(Do == EDo::Step && WantBeat > 0.0)) return false;
	V2 Who;
	double Worst = 0.0;
	const auto Ask = [&](V2 P, double R) { const double In = R - Dist(P, At); if (In > Worst) { Worst = In; Who = P; } };
	const double Keep = Act == EAct::Help ? KeepBeside : KeepOff;
	Ask(W.Arin, Keep + 0.25);
	Ask(W.Lens, Keep + 0.25);
	for (int I = 0; I < W.NumFoes; ++I) Ask(W.Foes[I].At, Act == EAct::Help ? 1.0 : 1.55);
	if (Worst <= 0.0) return false;
	const double Off = Wrap(YawTo(At, Who) - Yaw);
	if (std::fabs(Off) < 80.0 && Clear(W, -(Worst + 0.7))) { StepBy(-(Worst + 0.7)); return true; }
	// the freest way out
	double Best = Yaw, BestCost = 1e9;
	for (int K = 0; K < 24; ++K)
	{
		const double H = K * 15.0;
		double Free = 0.0;
		for (double S = 0.2; S <= 1.8; S += 0.2) { if (Hits(W, Along(At, Dir(H), S), At)) break; Free = S; }
		const double Cost = (1.8 - Free) * 2.0 + std::fabs(Wrap(H - Yaw)) / 120.0 - 1.4 * Dist(Along(At, Dir(H), std::max(0.4, Free)), Who);
		if (Cost < BestCost) { BestCost = Cost; Best = H; }
	}
	Go(Along(At, Dir(Best), 1.6), BriskBeat, BriskRun);
	return true;
}

// ---------------------------------------------------------------- the acts
void FPlan::Begin(EAct A)
{
	Act = A;
	ActT = 0.0;
}

void FPlan::DoWatch(const FWorld& W)
{
	const bool bNear = Dist(W.Arin, At) < 9.0;
	if (!Doing(W)) return;
	if (Do == EDo::Go || Do == EDo::Turn)
	{
		Stand(1.3 + 0.3 * std::sin(Clock * 1.7));
		return;
	}
	if (!bNear)
	{
		Go(Dist(At, Marker) < 0.6 ? Ahead : Marker, StrollBeat, 0.0);
		return;
	}
	if (Dist(At, Marker) > 0.4) { Go(Marker, StrollBeat, 0.0); return; }
	const double Off = Wrap(YawTo(At, W.Arin) - Yaw);
	if (std::fabs(Off) > 22.0) { Turn(Yaw + Off); return; }
	if (Do == EDo::Stand) LookAtBlade(1.6);
	else Stand(1.5);
}

void FPlan::ToTheFire()
{
	Begin(EAct::Fetch);
	bPassing = true;
	Go(LaneTurn, RunBeat, RunRun);
}

void FPlan::DoBring(const FWorld& W)
{
	const double T = W.SceneTime;
	const bool bDone = Doing(W);
	const double ToSon = Dist(At, W.Arin), Off = Wrap(YawTo(At, W.Arin) - Yaw);
	if (Act == EAct::Give)
	{
		if (bSword && T >= Changes) { bSword = false; Now.bGive = true; }
		if (!bSword && T >= Changes + 0.35 && Do == EDo::Look) Stand(9.0);
		// his last word is "Go!", and he goes too
		// (unless the fire in his son is about to take the sword: he stays and sees it, and goes as that is over)
		if (!bSword && T >= Goes && W.ForgeTime < 0.0) ToTheFire();
		return;
	}
	if (T < TurnsBack)
	{
		if (T < SceneOpens + 0.6) return;
		if (Do == EDo::Stand && Dist(At, Ahead) > 0.4) Go(Ahead, StrollBeat, 0.0);
		else if (bDone && Do != EDo::Guard) Guard(9.0);
		return;
	}
	const bool bToSon = Do == EDo::Go && Dist(Goal, W.Arin) < GiveGap + 0.4;
	if (!bToSon)
	{
		// round to his son and up to SeenGap from him, where he waits for the picture that cuts to the two
		if (Do == EDo::Turn && !bDone) return;
		if (std::fabs(Off) > 12.0) { Turn(Yaw + Off); return; }
		if (ToSon > SeenGap + 0.3 || T >= SeenFrom - 0.12) Go(Along(W.Arin, Dir(YawTo(W.Arin, At)), GiveGap - 0.15), StrollBeat, 0.0);
		else if (Do != EDo::Stand) Stand(9.0);
		return;
	}
	// he comes on slowly as it cuts (the lens for the two is chosen then, and one that holds them both is found only while they are
	// this far apart); "take my sword": it comes out before him with his first word, and he walks the last steps up quickly
	if (Do == EDo::Go && T >= SaysIt) { WantBeat = BriskBeat; WantRun = BriskRun; Held = std::min(1.0, Held + W.Dt / HoldsOutIn); }
	else if (Do == EDo::Go && T >= SeenFrom - 0.12) WantBeat = SlowBeat;
	else if (Do == EDo::Go && ToSon < SeenGap + 0.12 * std::fabs(LastSpeed)) { Stand(9.0); return; }
	if (ToSon < GiveGap + 0.02 + 0.08 * std::fabs(LastSpeed) || bDone) { Begin(EAct::Give); LookAtBlade(9.0); }
}

void FPlan::DoHold(const FWorld& W)
{
	if (PostT > 0.5) { PostT = 0.0; Post = BestPost(W); }
	if (Crowded(W)) return;
	if (!Doing(W))
	{
		if (Do == EDo::Go && Dist(Goal, Post) > 0.8 && Dist(At, Post) > 1.0) Goal = Post;
		return;
	}
	const FFoe* R = Nearest(W, At);
	const double ToPost = Dist(At, Post), Face = R ? YawTo(At, R->At) : YawTo(At, W.Arin), Off = Wrap(Face - Yaw), D = R ? Dist(At, R->At) : 99.0;
	// (his own blow struck, or the raider before him and his post behind: he gives ground with his face to that one)
	const bool bBehind = D < 4.6 && std::fabs(Off) < 40.0 && std::fabs(Wrap(YawTo(At, Post) - Yaw)) > 115.0;
	if ((Do == EDo::Cut || (ToPost > 1.7 && bBehind)) && Clear(W, -1.1)) { StepBy(-1.1); return; }
	if (ToPost > 1.7) { Go(Post, ToPost > 3.4 ? RunBeat : BriskBeat, ToPost > 3.4 ? RunRun : BriskRun); return; }
	if (std::fabs(Off) > (Do == EDo::Guard ? 26.0 : 38.0)) { Turn(Yaw + Off); return; }
	if (R && CutFits(W, *R)) { CutAt(); return; }
	if (Do == EDo::Cut) { Guard(0.6); return; }
	const double Nearer = std::min(D - 2.9, 1.2);
	if (R && D >= 3.7 && D < 6.0 && SinceCut > 1.2 && Do != EDo::Step && Dist(Along(At, Dir(Yaw), Nearer), Post) < 1.6 && Clear(W, Nearer)) { StepBy(Nearer); return; }
	if (Do == EDo::Guard)
	{
		// never long on one spot: a step back from it or a step in
		if (ToPost > 0.9 && Clear(W, -0.7)) StepBy(-0.7);
		else if (Clear(W, 0.6) && D > 3.0) StepBy(0.6);
		else if (Clear(W, -0.7)) StepBy(-0.7);
		else Go(Along(At, Dir(Steer(W, Lane)), 1.2), StepBeat, 0.0);
		return;
	}
	Guard(0.75 + 0.35 * (0.5 + 0.5 * std::sin(Clock * 2.3)));
}

void FPlan::DoHelp(const FWorld& W)
{
	const FFoe* R = Nearest(W, At);
	const auto BackToTheLane = [&](double For) { Begin(EAct::Hold); HelpIn = For; PostT = 9.0; DoHold(W); };
	V2 H;
	if (!R || !HelpAt(W, *R, H)) { BackToTheLane(1.2); return; } // (nowhere beside him: and not to and fro)
	const double ToH = Dist(At, H), D = Dist(At, R->At), Off = Wrap(YawTo(At, R->At) - Yaw);
	// (the axe goes up and he is under it: he stops and turns to meet it)
	const bool bUnder = R->bRaised && D < BlowReach - 0.1 && std::fabs(Wrap(YawTo(R->At, At) - R->Yaw)) < BlowHalfAngle - 8.0 && Dist(At, W.Arin) > 0.75 && Dist(At, W.Lens) > 0.75;
	if (!bUnder && Crowded(W)) return;
	if (!Doing(W))
	{
		if (Do == EDo::Go && bUnder && Turnabout == 0 && DoT > 0.3) { if (std::fabs(Off) > 24.0) Turn(Yaw + Off); else Guard(0.5); }
		else if (Do == EDo::Go) Goal = H;
		return;
	}
	// (his own blow struck, or too near that axe: he comes back out from under it with his face to it, and does not turn his back)
	if (Do == EDo::Cut || (D < 1.75 && std::fabs(Off) < 60.0))
	{
		const double Back = Clamp(2.25 - D, 0.4, 1.3);
		if (Clear(W, -Back)) { StepBy(-Back); return; }
	}
	// (his weapon up: the step in between, and quick)
	if (!bUnder && ToH > (R->bRaised ? 0.45 : 0.75) && (D > BlowReach - 0.1 || ToH > 0.75)) { const bool bRun = ToH > 2.2 || (R->bRaised && ToH > 1.0); Go(H, bRun ? RunBeat : BriskBeat, bRun ? RunRun : BriskRun); return; }
	if (std::fabs(Off) > 24.0) { Turn(Yaw + Off); return; }
	if (CutFits(W, *R)) { CutAt(); return; }
	if (Do != EDo::Guard) { Guard(R->bRaised ? 0.5 : 0.8); return; }
	// never long on one spot, also where he has no room for a blow, and never out of his reach
	const bool bLong = Still > 1.0;
	if ((bLong || D < 2.15) && Clear(W, -0.35)) StepBy(-0.35);
	else if ((bLong || D > 2.3) && Clear(W, 0.3)) StepBy(0.35);
	else if (bLong) BackToTheLane(3.0);
	else Guard(0.4);
}

void FPlan::ToTheWell(const FWorld& W, double R)
{
	// one step of the way to the place where he goes down, round to the direction he will lie in
	const FWay To = WayTo(At, Yaw, FallStart(), FallYaw, R);
	WayLeft = To.Length;
	double Arc = To.Arc;
	// (never through his son, the lens, a raider who still stands, or what stands in the yard: then he looks for a way round)
	const V2 From = At;
	const bool bFree = AllFree(At, Yaw, To, R, [&](V2 P)
	{
		if (Blocked(P, From, 0.0) || In(P, From, W.Arin, 0.85) || In(P, From, W.Lens, 0.85)) return false;
		for (int I = 0; I < W.NumFoes; ++I)
			if (In(P, From, W.Foes[I].At, 1.0)) return false;
		return true;
	});
	if (!bFree)
	{
		Arc = Wrap(Steer(W, FallStart()) - Yaw);
		// (his son, or something of the yard, stands in the shorter turn: round by the other side, and he keeps to it)
		if (std::fabs(Arc) > 40.0)
		{
			const auto Into = [&](double A)
			{
				// how far into any of them that turn would take him (metres)
				double Most = 0.0;
				FWay Turned;
				Turned.Arc = A;
				AllFree(At, Yaw, Turned, R, [&](V2 P)
				{
					for (const FDisc& D : Yard)
						if (In(P, From, { D.X, D.Z }, D.R)) Most = std::max(Most, D.R - Dist(P, { D.X, D.Z }));
					if (In(P, From, W.Arin, 0.75)) Most = std::max(Most, 0.75 - Dist(P, W.Arin));
					return true;
				});
				return Most;
			};
			const double Other = Arc > 0.0 ? Arc - 360.0 : Arc + 360.0, Here = Into(Arc), There = Into(Other);
			if (Turns * Arc < 0.0 ? There < Here + 0.05 : There < Here - 0.05) Arc = Other;
			Turns = Arc < 0.0 ? -1 : 1;
		}
		else Turns = 0;
	}
	else Turns = 0;
	const double Most = std::min(std::fabs(LastSpeed) / R * 180.0 / Pi, 190.0) * StepDt;
	Yaw = Wrap(Yaw + Clamp(Arc, -Most, Most));
}

void FPlan::Blow(const FWorld& W, V2 From)
{
	// it wrenches him round to face it and throws him 0.82 m back: a little to the side where his son stands behind him, or
	// something of the yard
	const double Face = YawTo(At, From);
	double Least = 2.9;
	for (double Off = -60.0; Off <= 60.1; Off += 15.0)
	{
		const double Turned = std::fabs(Wrap(Face + Off - Yaw));
		const V2 Lands = Along(At, Dir(Face + Off + 180.0), 0.82), HalfWay = Along(At, Dir(Face + Off + 180.0), 0.4);
		if (Turned > HitTurns || Blocked(Lands, At, -0.2)) continue;
		const double Cost = std::fabs(Off) / 60.0 + Turned / 200.0 + 4.0 * std::max(0.0, KeepOff - std::min(Dist(Lands, W.Arin), Dist(HalfWay, W.Arin))) + (Blocked(Lands, At, 0.0) ? 2.0 : 0.0);
		if (Cost < Least) { Least = Cost; HurtFrom = Along(At, Dir(Face + Off), 1.0); }
	}
	Now.bHit = true;
	// (it catches him from behind, or he has no ground at his back: it doubles him over where he is)
	if (Least > 2.8) { Bend(); return; }
	Begin(EAct::Struck);
	Do = EDo::Struck;
	DoT = 0.0;
	WantBeat = WantRun = 0.0;
	Lay(EClip::Struck, 0.07);
}

void FPlan::Bend()
{
	if (bLog) { bLog = false; Now.bDrop = true; }
	Begin(EAct::Stagger);
	Do = EDo::Wounded;
	DoT = 0.0;
	WantBeat = WantRun = 0.0;
	Lay(EClip::Wounded, 0.45, 0.0, 1.0);
}

void FPlan::DoStagger(const FWorld& W)
{
	// bent over, swaying, a little slower with every step
	ToTheWell(W, BentTurn);
	FLayer& A = L[N - 1];
	if (A.Clip == EClip::Wounded) A.Rate = Clamp(0.86 + 0.09 * WayLeft, 0.86, 1.25) * (1.0 + 0.09 * std::sin(ActT * 4.1));
	const bool bThere = WayLeft < 0.09 || (Dist(At, FallStart()) < 0.24 && std::fabs(Wrap(FallYaw - Yaw)) < 28.0);
	// (his son stands on that very spot: he goes down before him, and while the fight goes on gives him time to leave it. His
	// scene lays him where it wants him, on its first cut)
	const bool bTaken = OnThePlace(W.Arin) && Dist(At, W.Arin) < KeepOff + 0.6 && (W.bWon || ActT > 4.0);
	if (!bThere && !bTaken && ActT < (W.bWon ? StaggerWon : StaggerMost)) return;
	Begin(EAct::Fall);
	Do = EDo::Fall;
	DoT = 0.0;
	bLanded = false;
	Yaw0 = Yaw;
	Yaw1 = bThere ? Yaw + Wrap(FallYaw - Yaw) : Yaw;
	Goal = bThere ? FallStart() : At;
	Lay(EClip::Fall, 0.28);
}

void FPlan::Head(const FWorld& W)
{
	double Want = 0.0;
	const auto At2 = [&](V2 P) { return Dist(P, At) > 0.3 ? Wrap(YawTo(At, P) - Yaw) : 0.0; };
	switch (Act)
	{
	case EAct::Watch: Want = Dist(W.Arin, At) < 9.0 ? At2(W.Arin) : 28.0 * std::sin(Clock * 0.8); break;
	case EAct::Bring: Want = W.SceneTime < TurnsBack ? 24.0 * std::sin(Clock * 0.9) : At2(W.Arin); break;
	case EAct::Give: Want = At2(W.Arin); break;
	case EAct::Forge:
	case EAct::Pull: Want = 0.0; break;
	case EAct::Fetch:
	case EAct::Hold:
	case EAct::Help:
	{
		// the raider, and now and then a look at his son
		const FFoe* R = Nearest(W, At);
		Want = R && std::fmod(Clock, 4.3) > 0.8 ? At2(R->At) : At2(W.Arin);
		if (Act == EAct::Fetch && std::fabs(Want) > 80.0) Want = 0.0;
		break;
	}
	case EAct::Return:
	case EAct::Stagger:
	case EAct::Down: Want = At2(W.Arin); break;
	default: break;
	}
	if (std::fabs(Want) > 115.0) Want = 0.0;
	Want = Clamp(Want, -58.0, 58.0) * (1.0 - 0.75 * Clamp(WeightOf(EClip::Cut) + WeightOf(EClip::CutBack) + WeightOf(EClip::Pull), 0.0, 1.0));
	HeadYaw = Toward(HeadYaw, Want, 210.0 * W.Dt);
}

bool FPlan::ReadyForScene() const
{
	return Act == EAct::Down || (Act == EAct::Fall && ActT >= SceneReadyAt) || Act < EAct::Fetch;
}

void FPlan::Start(EStart How, V2 Arin)
{
	*this = FPlan();
	if (How == EStart::Post)
	{
		FWorld W;
		W.Arin = Arin;
		W.Lens = Along(Arin, Dir(90.0), 3.6);
		bSword = false;
		bGrabbed = true;
		bLog = true;
		At = Lane;
		Post = Lane;
		At = Post = BestPost(W);
		Yaw = YawTo(At, Arin);
		Begin(EAct::Hold);
		Guard(0.6);
		L[0].At = 0.30;
	}
	else if (How == EStart::Lying)
	{
		bSword = bLog = false;
		bGrabbed = bLanded = true;
		At = FallAt;
		Yaw = FallYaw;
		Begin(EAct::Down);
		Do = EDo::Down;
		Lay(EClip::Prop, 0.0, PropAt);
		SwayT = 0.001;
	}
	else
	{
		Post = Lane;
		Stand(1.2);
	}
}

void FPlan::Step(const FWorld& In)
{
	Now = FNow();
	if (N == 0) Start(EStart::Watch);
	FWorld W = In;
	double Left = std::min(In.Dt, 0.5);
	do
	{
		W.Dt = std::min(Left, 1.0 / 30.0);
		Left -= W.Dt;
		if (In.SceneTime >= 0.0) W.SceneTime = In.SceneTime - Left;
		Small(W);
		W.bCut = false;
	}
	while (Left > 1e-6);
}

void FPlan::Small(const FWorld& W)
{
	const double Dt = W.Dt;
	StepDt = Dt;
	Clock += Dt;
	ActT += Dt;
	DoT += Dt;
	SinceCut += Dt;
	PostT += Dt;
	HelpIn = std::max(0.0, HelpIn - Dt);

	// what the story asks of him now
	if (Act == EAct::Watch && W.SceneTime >= SceneOpens - 0.05)
	{
		Begin(EAct::Bring);
		if (W.bCut) { N = 0; At = Marker; Yaw = GateYaw; Beat = Run = LastSpeed = 0.0; }
		Stand(9.0);
		// (a scene that opens later in its own clock, its first words told over the loading card: he is where he would be by then)
		if (W.bCut && W.SceneTime > SceneOpens + 0.5)
		{
			FWorld Ago;
			Ago.Dt = 1.0 / 30.0;
			Ago.Arin = Ago.Lens = Son;
			for (Ago.SceneTime = SceneOpens; Ago.SceneTime < W.SceneTime - Dt; Ago.SceneTime += Ago.Dt) Small(Ago);
			const bool bGave = Now.bGive;
			Now = FNow();
			Now.bGive = bGave;
			bReached = false; // (his son's hand goes out now, if the sword is still to be given)
			StepDt = Dt;
		}
	}
	if (W.bRaid && Act < EAct::Fetch)
	{
		// (the scene skipped: the sword is given all the same)
		if (bSword) { bSword = false; Now.bGive = true; }
		ToTheFire();
	}
	// the raid is won in the step the last raider falls in. That one's axe was meant for his son: whoever stands this near goes
	// down under it with him; and if nobody stood near enough, the wound he hid bends him there and then
	if (W.bWon && Act >= EAct::Fetch && Act <= EAct::Help)
	{
		const double D = Dist(LastFoe.At, At);
		const bool bUnder = bLastFoe && !LastFoe.bDown && (D < LastSwing || (D < LastSwingAhead && std::fabs(Wrap(YawTo(LastFoe.At, At) - LastFoe.Yaw)) < LastSwingHalf));
		if (bUnder && W.bMayBeStruck && Act >= EAct::Hold) Blow(W, LastFoe.At);
		else Begin(EAct::Return);
	}

	// the blow that was meant for his son (not while the practice still teaches: he would lie dying through a lesson)
	if (W.bRaid && W.bMayBeStruck && !W.bTeaching && (Act == EAct::Help || (Act == EAct::Hold && W.NumFoes == 1)))
		for (int I = 0; I < W.NumFoes; ++I)
		{
			const FFoe& R = W.Foes[I];
			if (R.bBlow && Dist(R.At, At) <= BlowReach && std::fabs(Wrap(YawTo(R.At, At) - R.Yaw)) <= BlowHalfAngle) { Blow(W, R.At); break; }
		}
	bLastFoe = bLastFoe || W.NumFoes > 0;
	if (const FFoe* R = Nearest(W, At)) LastFoe = *R;

	// (LGCore/LGForge.h): from the cut to his son's front on he stands behind him, and the heat makes him give way a step
	if ((Act == EAct::Give || Act == EAct::Bring) && W.ForgeTime >= Forge::Begins)
	{
		if (bSword) { bSword = false; Now.bGive = true; }
		Begin(EAct::Forge);
		N = 0;
		Beat = Run = LastSpeed = Held = 0.0;
		Stand(9.0);
		Now.bPlaced = true;
	}
	switch (Act)
	{
	case EAct::Forge:
	{
		if (W.ForgeTime < 0.0) break; // (over, and the raid not begun yet: he stands)
		const Forge::FSpot S = Forge::FatherAt(W.ForgeTime);
		At = { S.X, S.Z };
		Yaw = Forge::FatherYaw;
		if (DoT > 6.0) Stand(9.0);
		break;
	}
	case EAct::Watch: DoWatch(W); break;
	case EAct::Bring:
	case EAct::Give:
		// (due from its second on, not only in the one picture that holds it: he reads the scene's clock a picture late, and where a
		// picture was shorter than the last one the second fell between the two: on a Mac in real time his son's hand hung at his side
		// in four of five runs, and the sword flew half a metre into it)
		if (bSword && !bReached && W.SceneTime >= ArinReaches && W.SceneTime < Changes) Now.bReach = bReached = true;
		DoBring(W);
		break;
	case EAct::Fetch:
	{
		// (past the planks he makes for the fire without a stop)
		const bool bDone = Doing(W);
		if (bPassing) { if (Dist(At, LaneTurn) < 1.3 || At.Z < LaneTurn.Z + 0.4) { bPassing = false; Goal = PullAt; } }
		// (somebody stands before the fire: he holds the lane with his bare hands and comes back for the log when it is free)
		else if ((Dist(At, PullAt) < 3.0 && Dist(At, PullAt) > GrabFrom && !FireIsFree(W)) || (bDone && Dist(At, PullAt) > GrabFrom)) { Begin(EAct::Hold); PostT = 9.0; }
		else if (bDone)
		{
			Begin(EAct::Pull);
			const double Off = Wrap(YawTo(At, Fire) - Yaw);
			if (std::fabs(Off) > 25.0) Turn(Yaw + Off);
			else { Do = EDo::Pull; DoT = 0.0; WantBeat = WantRun = 0.0; Lay(EClip::Pull, 0.25, 0.15, PullRate); }
		}
		break;
	}
	case EAct::Pull:
		if (!Doing(W)) break;
		if (Do == EDo::Turn) { Do = EDo::Pull; DoT = 0.0; Lay(EClip::Pull, 0.22, 0.15, PullRate); }
		else { Begin(EAct::Hold); PostT = 9.0; DoHold(W); }
		break;
	case EAct::Hold:
		if (!bLog && ActT > 1.5 && FireIsFree(W)) ToTheFire();
		// (while the practice teaches he stays off the raider it is taught on)
		else if (V2 H; bLog && W.NumFoes == 1 && !W.bTeaching && Do != EDo::Cut && HelpIn <= 0.0 && HelpAt(W, W.Foes[0], H)) { Begin(EAct::Help); DoHelp(W); }
		else DoHold(W);
		break;
	case EAct::Help: DoHelp(W); break;
	case EAct::Struck:
		if (Doing(W)) { Begin(EAct::Stagger); Do = EDo::Wounded; Lay(EClip::Wounded, 0.35, 0.0, 0.9); }
		break;
	case EAct::Return:
		// (a cut he is in runs out first)
		if (Do != EDo::Cut || Doing(W)) Bend();
		break;
	case EAct::Stagger: DoStagger(W); break;
	case EAct::Fall:
	{
		// (the knees give: the little that is missing to his place goes with them)
		const double T0 = Clamp((DoT - Dt) / 0.7, 0.0, 1.0), T1 = Clamp(DoT / 0.7, 0.0, 1.0);
		const double Part = Ease(T0) < 1.0 ? (Ease(T1) - Ease(T0)) / (1.0 - Ease(T0)) : 1.0;
		if (DoT <= 0.75)
		{
			At = { At.X + (Goal.X - At.X) * Part, At.Z + (Goal.Z - At.Z) * Part };
			Yaw = Wrap(Yaw0 + (Yaw1 - Yaw0) * Ease(T1));
		}
		if (!bLanded && DoT >= 1.0) { bLanded = true; Now.bLand = true; }
		if (DoT >= 2.05) { Begin(EAct::Down); Do = EDo::Down; SwayT = 0.0; Lay(EClip::Prop, 0.5); }
		break;
	}
	case EAct::Down: break;
	}
	Advance(Dt);
	Head(W);
}
}
}
