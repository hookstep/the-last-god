// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGBeard.h"

#include <algorithm>
#include <cmath>

namespace LGCore
{
namespace Beard
{
	namespace
	{
		const double Pi = 3.14159265358979323846;
		V3 Add(const V3& A, const V3& B) { return V3{ A.X + B.X, A.Y + B.Y, A.Z + B.Z }; }
		V3 Sub(const V3& A, const V3& B) { return V3{ A.X - B.X, A.Y - B.Y, A.Z - B.Z }; }
		V3 Mul(const V3& A, double S) { return V3{ A.X * S, A.Y * S, A.Z * S }; }
		double Dot(const V3& A, const V3& B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }
		V3 Cross(const V3& A, const V3& B) { return V3{ A.Y * B.Z - A.Z * B.Y, A.Z * B.X - A.X * B.Z, A.X * B.Y - A.Y * B.X }; }
		double Len(const V3& A) { return std::sqrt(Dot(A, A)); }
		V3 Unit(const V3& A, const V3& Else)
		{
			const double L = Len(A);
			return L > 1e-9 ? Mul(A, 1.0 / L) : Else;
		}
		Q4 UnitQ(const Q4& Q)
		{
			const double L = std::sqrt(Q.X * Q.X + Q.Y * Q.Y + Q.Z * Q.Z + Q.W * Q.W);
			return L > 1e-12 ? Q4{ Q.X / L, Q.Y / L, Q.Z / L, Q.W / L } : Q4();
		}
		double Clamp(double V, double A, double B) { return std::max(A, std::min(B, V)); }
	}

	V3 Rotate(const Q4& Q, const V3& V)
	{
		const V3 U{ Q.X, Q.Y, Q.Z };
		const V3 T = Mul(Cross(U, V), 2.0);
		return Add(Add(V, Mul(T, Q.W)), Cross(U, T));
	}

	Q4 Mul(const Q4& A, const Q4& B)
	{
		return Q4{ A.W * B.X + A.X * B.W + A.Y * B.Z - A.Z * B.Y,
		           A.W * B.Y - A.X * B.Z + A.Y * B.W + A.Z * B.X,
		           A.W * B.Z + A.X * B.Y - A.Y * B.X + A.Z * B.W,
		           A.W * B.W - A.X * B.X - A.Y * B.Y - A.Z * B.Z };
	}

	Q4 Between(const V3& From, const V3& To)
	{
		const V3 A = Unit(From, V3{ 0.0, 0.0, -1.0 }), B = Unit(To, V3{ 0.0, 0.0, -1.0 });
		const double W = 1.0 + Dot(A, B);
		if (W < 1e-9)
		{
			// (opposite: half a turn about any axis square to both)
			const V3 Side = std::fabs(A.X) < 0.9 ? V3{ 1.0, 0.0, 0.0 } : V3{ 0.0, 1.0, 0.0 };
			const V3 Axis = Unit(Cross(A, Side), V3{ 0.0, 1.0, 0.0 });
			return Q4{ Axis.X, Axis.Y, Axis.Z, 0.0 };
		}
		const V3 C = Cross(A, B);
		return UnitQ(Q4{ C.X, C.Y, C.Z, W });
	}

	double AngleDeg(const Q4& Q)
	{
		return 2.0 * std::acos(Clamp(std::fabs(Q.W), 0.0, 1.0)) * 180.0 / Pi;
	}

	Q4 Part(const Q4& Q, double T)
	{
		Q4 N = UnitQ(Q);
		if (N.W < 0.0) N = Q4{ -N.X, -N.Y, -N.Z, -N.W };
		const double Half = std::acos(Clamp(N.W, -1.0, 1.0));
		const double S = std::sin(Half);
		if (S < 1e-9) return Q4();
		const double H2 = Half * T, K = std::sin(H2) / S;
		return Q4{ N.X * K, N.Y * K, N.Z * K, std::cos(H2) };
	}

	void SwingTwist(const Q4& Q, const V3& Axis, Q4& Swing, Q4& Twist)
	{
		const Q4 N = UnitQ(Q);
		const double Along = N.X * Axis.X + N.Y * Axis.Y + N.Z * Axis.Z;
		const double L = std::sqrt(Along * Along + N.W * N.W);
		Twist = L > 1e-9 ? Q4{ Axis.X * Along / L, Axis.Y * Along / L, Axis.Z * Along / L, N.W / L } : Q4();
		Swing = Mul(N, Q4{ -Twist.X, -Twist.Y, -Twist.Z, Twist.W });
	}

	Capsule Chest(double HalfWidth)
	{
		Capsule C;
		C.A = V3{ -HalfWidth, -3.8, 130.9 };
		C.B = V3{ HalfWidth, -3.8, 130.9 };
		C.R = 19.5 + 0.8;
		return C;
	}

	Capsule Shoulder(bool bLeft)
	{
		const double Side = bLeft ? 1.0 : -1.0;
		Capsule C;
		C.A = V3{ 0.83 * Side, -9.83, 152.0 };
		C.B = V3{ 19.33 * Side, -4.17, 141.83 };
		C.R = 8.63 + 0.8;
		return C;
	}

	double UpperArmRadius() { return 7.5 + 0.8; }
	double ForearmRadius() { return 5.0 + 0.8; }

	namespace
	{
		V3 Nearest(const Capsule& C, const V3& P)
		{
			const V3 AB = Sub(C.B, C.A);
			const double L2 = Dot(AB, AB);
			const double T = L2 > 1e-12 ? Clamp(Dot(Sub(P, C.A), AB) / L2, 0.0, 1.0) : 0.0;
			return Add(C.A, Mul(AB, T));
		}
	}

	double Outside(const Capsule& C, const V3& P)
	{
		return Len(Sub(P, Nearest(C, P))) - C.R;
	}

	Pose Step(Chain& C, const Rest& R, const Params& P, const Capsule* Bodies, int Count, const V3& Chin, const Q4& HeadFromChest, const V3& Accel, double Dt)
	{
		const Capsule None;
		const Capsule& Body = Count > 0 && Bodies ? Bodies[0] : None;
		if (!Bodies) Count = 0;
		const V3 Down{ 0.0, 0.0, -1.0 }, Ahead{ 0.0, 1.0, 0.0 };
		V3 Bone[3];
		double Length[3], Share[3], Moved[3];
		double Sum = 0.0, Weighed = 0.0;
		for (int K = 0; K < 3; ++K)
		{
			const V3 B = Sub(R.J[K + 1], R.J[K]);
			Length[K] = std::max(Len(B), 1e-3);
			Bone[K] = Unit(B, Down);
			// (round G: each bone takes its share of the lean and of the turn about the chin, so the hang curves away from
			// the head in three steps where it broke at beard_01; Moved: how much of a rigid turn's travel the joint at
			// this bone's end gets from a shared one)
			Share[K] = Clamp(P.Share[K], 0.0, 1.0);
			Sum += Length[K];
			Weighed += Share[K] * Length[K];
			Moved[K] = std::max(Weighed / Sum, 0.05);
		}
		// the head's nod down from the chest, and the lean forward: the hang turned about the head's own left-right axis.
		// Its measure (at the tip): Bias, PerDown more per degree of nod, and then as much more as brings the lower two
		// joints' bodies out of the chest, up to BiasMax
		const V3 Facing = Rotate(HeadFromChest, Ahead);
		const double DownDeg = std::asin(Clamp(-Facing.Z, -1.0, 1.0)) * 180.0 / Pi;
		const V3 Across = Rotate(HeadFromChest, V3{ 1.0, 0.0, 0.0 });
		const auto Follows = [&](int K, double LeanDeg, const Q4& Swing)
		{
			const double Half = LeanDeg * Share[K] * Pi / 360.0;
			const Q4 Lean{ Across.X * std::sin(Half), Across.Y * std::sin(Half), Across.Z * std::sin(Half), std::cos(Half) };
			return Mul(Part(Swing, Share[K]), Mul(Lean, HeadFromChest));
		};
		const Q4 Still;
		const auto Least = [&](double Deg)
		{
			V3 At = Chin;
			double Low = 1e9;
			for (int K = 0; K < 3; ++K)
			{
				At = Add(At, Mul(Rotate(Follows(K, Deg, Still), Bone[K]), Length[K]));
				if (K > 0) Low = std::min(Low, Outside(Body, At) - std::max(P.Body[K], 0.0));
			}
			return Low;
		};
		// (a head tipped up takes the lean back, and past none the hang drops a little toward the chest, as its weight
		// would have it; and the more the head is turned to the side, the less of the extra lean is spent: there the turn
		// about the chin, below, finds the way out)
		const double Base = DownDeg >= 0.0 ? P.Bias + P.PerDown * DownDeg : std::max(P.Bias + P.PerUp * DownDeg, -P.DropMax);
		const double Flat = std::sqrt(Facing.X * Facing.X + Facing.Y * Facing.Y);
		const double Forward = Flat > 1e-6 ? Clamp((Facing.Y / Flat - 0.35) / 0.5, 0.0, 1.0) : 1.0;
		double LeanDeg = std::min(Base, P.BiasMax);
		const double Cap = LeanDeg + Forward * std::max(P.BiasMax - LeanDeg, 0.0);
		if (Count > 0 && Least(LeanDeg) < 0.0 && LeanDeg < Cap)
		{
			double Lo = LeanDeg, Hi = LeanDeg;
			while (Hi < Cap && Least(Hi) < 0.0) { Lo = Hi; Hi = std::min(Cap, Hi + 4.0); }
			if (Least(Hi) >= 0.0)
				for (int I = 0; I < 6; ++I)
				{
					const double Mid = 0.5 * (Lo + Hi);
					if (Least(Mid) < 0.0) Lo = Mid; else Hi = Mid;
				}
			LeanDeg = Hi;
		}
		// then the hang turned about the chin by the least turn that takes its lower joints out of every capsule: each
		// time, the joint deepest in one is moved straight out of it (round F: with the chin carried over a shoulder the
		// hang lay inside it, under the fur)
		Q4 Swing;
		for (int It = 0; It < 14 && Count > 0; ++It)
		{
			V3 At = Chin, Deep, Away;
			double Worst = -1e-4;
			int Which = -1;
			for (int K = 0; K < 3; ++K)
			{
				At = Add(At, Mul(Rotate(Follows(K, LeanDeg, Swing), Bone[K]), Length[K]));
				for (int B = 0; K > 0 && B < Count; ++B)
				{
					if (Bodies[B].R <= 0.0) continue;
					const V3 N = Nearest(Bodies[B], At);
					const double D = Len(Sub(At, N)) - Bodies[B].R - std::max(P.Body[K], 0.0);
					if (D < Worst)
					{
						Worst = D; Deep = At; Which = K;
						Away = Unit(Sub(At, N), Ahead);
						// (out of a shoulder or an arm never means into the chest: a joint caught between an arm and the
						// chest goes out over the arm, in front, not back and forth between the two)
						if (B > 0)
						{
							const V3 Front = Unit(Sub(At, Nearest(Body, At)), Ahead);
							const double In = Dot(Away, Front);
							if (In < 0.0) Away = Unit(Sub(Away, Mul(Front, 2.0 * In)), Front);
						}
					}
				}
			}
			if (Which < 0) break;
			const V3 Arm = Sub(Deep, Chin);
			const double Reach = Len(Arm);
			const V3 Along = Unit(Arm, Down);
			const V3 Side = Sub(Away, Mul(Along, Dot(Along, Away)));
			const double Square = Len(Side);
			if (Reach < 1e-3 || Square < 0.2) break;   // (straight out along the hang: no turn about the chin helps)
			const double Turn = std::min(-Worst / (Reach * Square * Moved[Which]) * 1.05, 10.0 * Pi / 180.0);
			const V3 Axis = Unit(Cross(Along, Mul(Side, 1.0 / Square)), Across);
			const Q4 Next = Mul(Q4{ Axis.X * std::sin(Turn / 2), Axis.Y * std::sin(Turn / 2), Axis.Z * std::sin(Turn / 2), std::cos(Turn / 2) }, Swing);
			const double Total = AngleDeg(Next);
			if (Total > P.SwingMax)
			{
				Swing = Part(Next, std::max(P.SwingMax, 0.0) / Total);
				break;
			}
			Swing = Next;
		}
		// where each joint belongs: rigid on the head, leaned and turned clear by its share, chained down from the chin
		Q4 Follow[3];
		V3 Dir[3], Hang[3];
		V3 At = Chin;
		for (int K = 0; K < 3; ++K)
		{
			Follow[K] = Follows(K, LeanDeg, Swing);
			Dir[K] = Rotate(Follow[K], Bone[K]);
			Hang[K] = At = Add(At, Mul(Dir[K], Length[K]));
		}
		const auto Out = [&](const V3& Q, int K)
		{
			// out of the capsules, straight away from each one's axis, by the beard's body behind this joint; the first
			// joint is not held (it is the beard under the chin, which lies on the throat and the collar bones as made),
			// nor is a joint whose own place is inside one: where the lean and the turn have run out, bending the hang
			// joint by joint to make up for it crumples it
			if (K == 0) return Q;
			V3 Held = Q;
			for (int B = 0; B < Count; ++B)
			{
				if (Bodies[B].R <= 0.0 || Outside(Bodies[B], Hang[K]) < std::max(P.Body[K], 0.0)) continue;
				const V3 N = Nearest(Bodies[B], Held);
				const V3 Off = Sub(Held, N);
				const double Need = Bodies[B].R + std::max(P.Body[K], 0.0);
				if (Len(Off) < Need) Held = Add(N, Mul(Unit(Off, Ahead), Need));
			}
			return Held;
		};
		const auto Hold = [&](V3* J)
		{
			// the joints held, chin to tip: pushed out of the capsules (a swing can carry one in), then each at its bone's
			// length from the one above and inside its cone, which win: a bone is never stretched or folded back
			const double Cone = Clamp(P.ConeDeg, 0.0, 179.0) * Pi / 180.0;
			V3 Above = Chin;
			for (int K = 0; K < 3; ++K)
			{
				V3 Q = J[K];
				for (int Slide = 0; Slide < 3; ++Slide) Q = Add(Above, Mul(Unit(Sub(Out(Q, K), Above), Dir[K]), Length[K]));
				V3 D = Unit(Sub(Q, Above), Dir[K]);
				const double Off = std::acos(Clamp(Dot(D, Dir[K]), -1.0, 1.0));
				if (Off > Cone) D = Rotate(Part(Between(Dir[K], D), Cone / Off), Dir[K]);
				J[K] = Above = Add(Above, Mul(D, Length[K]));
			}
		};
		if (!C.bLive || Len(Sub(C.P[0], Hang[0])) > P.Reset)
		{
			for (int K = 0; K < 3; ++K) { C.P[K] = Hang[K]; C.Vel[K] = V3(); }
			C.bLive = true;
		}
		const double Frame = Clamp(Dt, 0.0, 0.1);
		const int Steps = std::max(1, std::min(6, static_cast<int>(std::ceil(Frame * 60.0 - 1e-6))));
		const double H = Frame / Steps;
		V3 Push = Mul(Accel, -P.Inertia);
		const double PushLen = Len(Push);
		if (PushLen > P.MaxAccel * P.Inertia && PushLen > 0.0) Push = Mul(Push, P.MaxAccel * P.Inertia / PushLen);
		if (H > 1e-6)
			for (int S = 0; S < Steps; ++S)
			{
				V3 Was[3];
				for (int K = 0; K < 3; ++K)
				{
					Was[K] = C.P[K];
					const V3 A = Add(Add(Mul(Sub(Hang[K], C.P[K]), P.Rate * P.Rate), Mul(C.Vel[K], -2.0 * P.Damping * P.Rate)), Push);
					C.Vel[K] = Add(C.Vel[K], Mul(A, H));
					C.P[K] = Add(C.P[K], Mul(C.Vel[K], H));
				}
				Hold(C.P);
				for (int K = 0; K < 3; ++K) C.Vel[K] = Mul(Sub(C.P[K], Was[K]), 1.0 / H);
			}
		else Hold(C.P);
		Pose Result;
		Result.J[0] = Chin;
		Result.MinClear = 1e9;
		Result.LeanDeg = LeanDeg;
		Result.DownDeg = DownDeg;
		Result.SwingDeg = AngleDeg(Swing);
		for (int B = 0; B < 8; ++B) Result.Clear[B] = 1e9;
		for (int K = 0; K < 3; ++K)
		{
			Result.J[K + 1] = C.P[K];
			// the bone's turn: the head's, leaned and turned by its share, then the shortest turn onto where it lies
			Result.Turn[K] = Mul(Between(Dir[K], Sub(Result.J[K + 1], Result.J[K])), Follow[K]);
			for (int B = 0; K > 0 && B < Count; ++B)
			{
				if (Bodies[B].R <= 0.0) continue;
				const double D = Outside(Bodies[B], C.P[K]) - std::max(P.Body[K], 0.0);
				Result.MinClear = std::min(Result.MinClear, D);
				if (B < 8) Result.Clear[B] = std::min(Result.Clear[B], D);
			}
		}
		return Result;
	}
}
}
