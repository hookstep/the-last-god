// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGPeopleStop.h"

#include <algorithm>
#include <cmath>

namespace LGCore
{
namespace PeopleStop
{
	namespace
	{
		FPt PsAdd(FPt A, FPt B, double K = 1.0) { return { A.X + B.X * K, A.Y + B.Y * K }; }
		double PsDot(FPt A, FPt B) { return A.X * B.X + A.Y * B.Y; }
		double PsLen(FPt A) { return std::hypot(A.X, A.Y); }
		double PsFar(FPt A, FPt B) { return std::hypot(A.X - B.X, A.Y - B.Y); }
		// from the person to him; right on their middle: back where he came from
		FPt PsOut(FPt At, FPt Body, FPt Else)
		{
			FPt D{ At.X - Body.X, At.Y - Body.Y };
			double L = PsLen(D);
			if (L < 0.01) { D = Else; L = PsLen(D); }
			return L < 1e-6 ? FPt{ 1.0, 0.0 } : FPt{ D.X / L, D.Y / L };
		}
	}

	void FRule::Forget()
	{
		for (FHold& H : Holds) H = FHold();
		RoundId = -1;
		LastDt = 0.0;
	}

	int FRule::Stage(int Id) const
	{
		for (const FHold& H : Holds) if (H.Id == Id) return H.Stage;
		return 0;
	}

	FRule::FHold* FRule::Find(int Id)
	{
		FHold* Free = nullptr;
		for (FHold& H : Holds)
		{
			if (H.Id == Id) return &H;
			if (H.Id < 0 && !Free) Free = &H;
		}
		if (Free) { *Free = FHold(); Free->Id = Id; }
		return Free;
	}

	// which way round: the side he leans to if it is open, else the other, else none (then the person gives way)
	void FRule::Side(const FIn& In, const FBody& B, FPt At, FPt Way)
	{
		const FPt N = PsOut(At, B.At, { -Way.X, -Way.Y });
		const double Lean = N.X * Way.Y - N.Y * Way.X;   // (which of the two ways along the round goes with the stick)
		const double First = Lean > 1e-6 ? -1.0 : 1.0;
		// (first a side where the way goes on past the person; if furniture stands there on both, any side where there is room at the shoulder)
		for (const bool bOn : { true, false })
			for (const double S : { First, -First })
			{
				// beside the person, seen along the stick: over the shoulder on that side
				const FPt Beside = PsAdd(B.At, { -Way.Y * S, Way.X * S }, B.Round + 2.0), Past = PsAdd(Beside, Way, PastCm);
				bool bOpen = true;
				for (int I = 0; I < In.Num && bOpen; ++I) if (In.Bodies[I].Id != B.Id && (PsFar(Beside, In.Bodies[I].At) < In.Bodies[I].Round || (bOn && PsFar(Past, In.Bodies[I].At) < In.Bodies[I].Round))) bOpen = false;
				if (!bOpen || (In.World && (!In.World->Open(At, Beside) || (bOn && !In.World->Open(Beside, Past))))) continue;
				RoundId = B.Id;
				RoundSide = S;
				return;
			}
	}

	FOut FRule::Step(const FIn& In)
	{
		FOut Out;
		const double Push = std::min(1.0, PsLen(In.Stick));
		const FPt Way = Push > 0.05 ? FPt{ In.Stick.X / PsLen(In.Stick), In.Stick.Y / PsLen(In.Stick) } : FPt();
		const bool bClock = In.Dt > 0.0;
		const int Num = std::min(In.Num, Most);
		double Lim[Most];
		FHold* H[Most];

		// ---------------- how near each lets him now
		for (FHold& Q : Holds) Q.bSeen = false;
		for (int I = 0; I < Num; ++I)
		{
			const FBody& B = In.Bodies[I];
			for (FHold& Q : Holds) if (Q.Id == B.Id) Q.bSeen = true;
		}
		for (FHold& Q : Holds) if (Q.Id >= 0 && !Q.bSeen) { if (RoundId == Q.Id) RoundId = -1; Q = FHold(); }
		bool bEased = false;
		int Led = -1;
		for (int I = 0; I < Num; ++I)
		{
			const FBody& B = In.Bodies[I];
			H[I] = Find(B.Id);
			Lim[I] = 0.0;
			if (!H[I]) continue;
			FHold& Q = *H[I];
			const double Was = PsFar(In.Was, B.At);
			if (Q.Stage == 0)
			{
				// (never nearer than he was; inside already: out of it by and by; one who walks passes him while he stands,
				// but with the stick pushed he is let through nobody: a companion who steps back into him was a way through them)
				double L = std::min(B.Round, Was);
				if (B.Round - L < 0.02) { L = B.Round; Q.Rate = 0.0; }
				else if (bClock && (!B.bWalks || Push > 0.05))
				{
					Q.Rate = std::max(Q.Rate, (B.Round - L) / EaseS);
					L = std::min(B.Round, L + std::min(EaseMostCm, Q.Rate * In.Dt) + (B.bWalks ? PsLen(B.Vel) * In.Dt : 0.0));   // (and the step the walker made into him)
					bEased = true;
				}
				Lim[I] = L;
			}
			else
			{
				const double Goal = Q.Stage == 1 ? std::min(SqueezeCm, B.Round) : 0.0;
				if (bClock) Q.Lim = std::max(Goal, Q.Lim - 260.0 * In.Dt);
				Lim[I] = std::min(Q.Lim, Was);
			}
		}

		// ---------------- his way, stopped at the first round it meets, on along it with what is left
		FPt P = In.Was;
		FPt D{ In.Now.X - In.Was.X, In.Now.Y - In.Was.Y };
		if (bClock && RoundId >= 0 && Push > 0.05)
			for (int I = 0; I < Num; ++I)
				if (In.Bodies[I].Id == RoundId && Lim[I] > 0.0 && PsFar(P, In.Bodies[I].At) < Lim[I] + 6.0)
				{
					const FPt N = PsOut(P, In.Bodies[I].At, { -Way.X, -Way.Y });
					if (PsDot(N, Way) > -0.1) break;   // (past the shoulder: the stick does the rest)
					// (along the round, to the shoulder on the chosen side)
					FPt T{ -N.Y, N.X };
					if (PsDot(T, { -Way.Y * RoundSide, Way.X * RoundSide }) < 0.0) T = { -T.X, -T.Y };
					const double Want = std::min(RoundCmS, In.PaceCmS) * Push * In.Dt, Has = PsDot(D, T);
					if (Has < Want) { D = PsAdd(D, T, Want - Has); bEased = true; Led = I; }
				}
		FPt Met[5];
		const FPt Meant = D;
		for (int Pass = 0; Pass < 5 && PsLen(D) > 1e-9; ++Pass)
		{
			double First = 1.0;
			int Who = -1;
			for (int I = 0; I < Num; ++I)
			{
				if (Lim[I] <= 0.0) continue;
				const FPt R{ P.X - In.Bodies[I].At.X, P.Y - In.Bodies[I].At.Y };
				const double A = PsDot(D, D), Hb = PsDot(R, D), C = PsDot(R, R) - Lim[I] * Lim[I];
				if (Hb >= -1e-9) continue;             // (away from them, or along)
				double T = 0.0;
				if (C > 1e-6)
				{
					const double Q = Hb * Hb - A * C;
					if (Q <= 0.0) continue;
					T = (-Hb - std::sqrt(Q)) / A;
				}
				if (T < First) { First = T; Who = I; }
			}
			P = PsAdd(P, D, First);
			if (Who < 0) break;
			D = { D.X * (1.0 - First), D.Y * (1.0 - First) };
			const FPt N = PsOut(P, In.Bodies[Who].At, { -D.X, -D.Y });
			const double Into = PsDot(D, N);
			if (Into < 0.0) D = PsAdd(D, N, -Into);
			// (in the pocket between two: what one leaves of it goes into the other, or back, so there is none)
			if (PsDot(D, Meant) <= 0.0) break;
			for (int K = 0; K < Pass; ++K) if (PsDot(D, Met[K]) < -1e-9) { D = FPt(); break; }
			Met[Pass] = N;
		}
		// (led along the round, not off it: a coarse frame's straight piece ends outside)
		if (Led >= 0)
			if (const double F = PsFar(P, In.Bodies[Led].At); F > Lim[Led] && F < Lim[Led] + 12.0)
				if (const FPt N = PsOut(P, In.Bodies[Led].At, { -Way.X, -Way.Y }); PsDot(N, Way) < -0.1) P = PsAdd(P, N, Lim[Led] - F);
		// (eased out, and what the straight pieces of the way along a round left)
		for (int Pass = 0; Pass < 6; ++Pass)
		{
			bool bAny = false;
			for (int I = 0; I < Num; ++I)
				if (const double F = PsFar(P, In.Bodies[I].At); Lim[I] > 0.0 && F < Lim[I] - 0.005)
				{
					const FPt N = PsOut(P, In.Bodies[I].At, Push > 0.05 ? FPt{ -Way.X, -Way.Y } : FPt{ -In.Vel.X, -In.Vel.Y });
					P = PsAdd(P, N, Lim[I] - F);
					bAny = true;
				}
			if (!bAny) break;
		}
		// (between two who both push him he would be handed to and fro: he stays where he was, and they give way in time)
		for (int I = 0; I < Num; ++I)
			if (Lim[I] > 0.0 && PsFar(P, In.Bodies[I].At) < Lim[I] - 1.0) { P = In.Was; break; }

		// ---------------- his speed: nothing of it into a person (after one who walks away, theirs)
		FPt V = In.Vel;
		for (int Pass = 0; Pass < 3; ++Pass)
			for (int I = 0; I < Num; ++I)
				if (Lim[I] > 0.0 && PsFar(P, In.Bodies[I].At) < Lim[I] + 0.5)
				{
					const FPt N = PsOut(P, In.Bodies[I].At, { -Way.X, -Way.Y });
					const double Into = PsDot(V, N) - std::min(0.0, PsDot(In.Bodies[I].Vel, N));
					if (Into < -0.01) V = Pass < 2 ? PsAdd(V, N, -Into) : FPt();   // (a third time: between two)
				}

		// ---------------- the clocks
		if (bClock)
		{
			// (what he really went since the last clocked frame: a place this rule gave him may have been a wall)
			const double On = LastDt > 0.0 ? PsDot({ In.Was.X - LastWas.X, In.Was.Y - LastWas.Y }, Way) / LastDt : 1e9;
			LastWas = In.Was;
			LastDt = In.Dt;
			const bool bHeldUp = Push > 0.05 && On < std::min(GetsOnCmS, In.PaceCmS * Push * 0.35);
			for (int I = 0; I < Num; ++I)
			{
				if (!H[I]) continue;
				FHold& Q = *H[I];
				const FBody& B = In.Bodies[I];
				const double F = PsFar(P, B.At);
				if (F > B.Round + ClearCm)
				{
					if (RoundId == B.Id) RoundId = -1;
					const bool bSaid = Q.bSaid;
					Q = FHold();
					Q.Id = B.Id;
					Q.bSaid = bSaid;
					continue;
				}
				const FPt N = PsOut(P, B.At, { -Way.X, -Way.Y });
				const bool bAgainst = Push > 0.05 && Lim[I] > 0.0 && F < Lim[I] + 4.0 && PsDot(N, Way) < -0.15;
				if (bAgainst && F < Lim[I] + 0.5 && Q.Stage == 0 && !Q.bSaid) { Q.bSaid = true; Out.Touched = B.Id; }
				// (held up but a hand's breadth off, led round on a coarse frame: the clock waits)
				if (bAgainst && bHeldUp) Q.Held += In.Dt;
				else if (!bHeldUp) Q.Held = std::max(0.0, Q.Held - In.Dt * (Push > 0.05 ? 1.0 : 3.0));
				Q.Idle = Push > 0.05 ? 0.0 : Q.Idle + In.Dt;
				if (Q.Stage > 0 && Q.Idle > LetGoS) { Q.Stage = 0; Q.Held = 0.0; Q.Rate = 0.0; continue; }
				if (Q.Stage == 0 && Q.Held >= GoRoundS && RoundId < 0) Side(In, B, P, Way);
				if (Q.Stage == 0 && Q.Held >= GiveS) { Q.Stage = 1; Q.Lim = std::min(B.Round, F); Q.Held = 0.0; Out.Gave = B.Id; }
				else if (Q.Stage == 1 && Q.Held >= ThroughS) { Q.Stage = 2; Q.Held = 0.0; }
			}
			if (Push <= 0.05) RoundId = -1;
		}
		Out.At = P;
		Out.Vel = V;
		Out.bMoves = PsFar(P, In.Now) > 0.01;
		Out.bPushed = bEased && Out.bMoves;
		return Out;
	}
}
}
