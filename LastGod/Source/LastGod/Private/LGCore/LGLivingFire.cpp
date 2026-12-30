// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGLivingFire.h"

#include <algorithm>
#include <cmath>

namespace LGCore
{
namespace LivingFire
{
	namespace
	{
		constexpr double Tau = 6.283185307179586;
		double Clamp01(double V) { return std::min(1.0, std::max(0.0, V)); }
		double Smooth(double T) { T = Clamp01(T); return T * T * (3.0 - 2.0 * T); }
		double Part(double V) { return V - std::floor(V); }

		// one tongue in rest: where it stands round the logs, how wide and tall its card is, how often it licks up in a second.
		// The card's own picture narrows quickly to its tip: a flame reads half as wide as its card (first drawing: needles)
		struct FRest { double Angle, Out, Foot, Wide, Tall, Rate, Phase, Lean; };
		constexpr FRest Rest[Bodies + Hearts] = {
			// the tall one in the middle, three round it, two low wide ones that close the gaps
			{ 0.0, 1.5, 2.5, 31.0, 55.0, 1.15, 0.00, 0.04 },
			{ 28.0, 10.0, 2.5, 26.0, 41.0, 1.55, 0.37, 0.18 },
			{ 118.0, 9.0, 2.5, 27.0, 46.0, 1.35, 0.71, 0.13 },
			{ 205.0, 10.5, 2.5, 25.0, 35.0, 1.75, 0.12, 0.20 },
			{ 75.0, 11.0, 2.5, 29.0, 28.0, 1.95, 0.48, 0.20 },
			{ 262.0, 11.0, 2.5, 29.0, 26.0, 1.85, 0.85, 0.22 },
			// the heart, low and close
			{ 60.0, 3.0, 3.0, 31.0, 38.0, 1.70, 0.25, 0.04 },
			{ 185.0, 7.0, 3.0, 24.0, 29.0, 2.10, 0.62, 0.12 },
			{ 300.0, 7.0, 3.0, 23.0, 26.0, 2.30, 0.05, 0.12 },
		};
		// a tongue's lick: it climbs for two thirds of its time and falls back faster (0 low, 1 high)
		double Lick(double P)
		{
			P = Part(P);
			return P < 0.64 ? Smooth(P / 0.64) : Smooth((1.0 - P) / 0.36);
		}
	}

	void FVoice::Tick(double Dt, double Loud)
	{
		Loud = Clamp01(Loud);
		const double Seconds = Loud > Level ? 0.07 : 0.22;
		Level += (Loud - Level) * (1.0 - std::exp(-std::max(0.0, Dt) / Seconds));
	}

	double Swell(double Clock, double Voice)
	{
		return 1.0 + BreathLift * std::sin(Tau * Clock / BreathSeconds) + VoiceLift * Clamp01(Voice);
	}

	FTongue Tongue(int I, double Clock, double Voice)
	{
		FTongue T;
		if (I < 0 || I >= All) return T;
		const double S = Swell(Clock, Voice);
		if (KindOf(I) == EKind::Loose)
		{
			// it grows inside the tall tongue's tip, comes loose, climbs and is gone before it stops
			const int K = I - Bodies - Hearts;
			const FTongue Tall = Tongue(0, Clock, Voice);
			const double P = Part(Clock * 0.83 + K / 3.0), Turn = Part(std::floor(Clock * 0.83 + K / 3.0) * 0.618 + K * 0.27) * Tau;
			const double Size = Smooth(P / 0.18) * (1.0 - Smooth((P - 0.18) / 0.82));
			const double Up = P * (1.55 - 0.55 * P);
			T.X = Tall.X + Tall.TipX * 0.75 + std::cos(Turn) * 7.0 * P;
			T.Y = Tall.Y + Tall.TipY * 0.75 + std::sin(Turn) * 7.0 * P;
			T.Z = Tall.Z + Tall.Tall * 0.60 + 27.0 * Up;
			T.Wide = 12.0 * Size;
			T.Tall = 17.0 * Size;
			T.TipX = std::sin(Clock * 5.1 + K * 2.1) * 3.0 * Size;
			T.TipY = std::cos(Clock * 4.3 + K * 1.7) * 3.0 * Size;
			return T;
		}
		const FRest& R = Rest[I];
		const double A = R.Angle * Tau / 360.0, L = Lick(Clock * R.Rate + R.Phase);
		// (and a slow drift of its own, so that no two licks of a tongue are the same)
		const double Own = 0.07 * std::sin(Clock * 0.9 + I * 2.4) + 0.05 * std::sin(Clock * 2.3 + I * 1.1);
		const double High = (0.66 + 0.34 * L + Own) * S;
		T.Tall = R.Tall * High;
		// tall is thin, low is wide: it stretches, it does not grow
		T.Wide = R.Wide * (1.10 - 0.18 * L) * (0.94 + 0.06 * S);
		T.X = std::cos(A) * R.Out + 0.8 * std::sin(Clock * 1.7 + I * 1.9);
		T.Y = std::sin(A) * R.Out + 0.8 * std::cos(Clock * 1.4 + I * 2.6);
		T.Z = R.Foot;
		// (the tips hang together over the middle, each wanders, and the air of the mountain moves all of them as one; the heart
		// is deeper in the logs and feels less of it)
		const double In = R.Lean * T.Tall, Wander = 0.09 * T.Tall, Air = (KindOf(I) == EKind::Heart ? 0.7 : 1.0) * T.Tall;
		T.TipX = -std::cos(A) * In + Wander * std::sin(Clock * 2.9 + I * 1.3) + Air * (0.10 * std::sin(Clock * 0.71 + 0.4) + 0.07 * std::sin(Clock * 1.93));
		T.TipY = -std::sin(A) * In + Wander * std::cos(Clock * 2.5 + I * 2.2) + Air * (0.10 * std::cos(Clock * 0.57) + 0.07 * std::sin(Clock * 2.21 + 1.0));
		return T;
	}

	double Painted(double Up)
	{
		return 0.40 * std::pow(1.0 - Clamp01(Up), 1.4) + 0.03;
	}

	void Ribbon(const FLick& Lick, double Clock, const FSpot& Lens, FPoint (&Out)[Points])
	{
		const FTongue& T = Lick.T;
		const double Long = std::sqrt(T.TipX * T.TipX + T.TipY * T.TipY + T.Tall * T.Tall);
		// across it: square to its own way up and to the way to the lens
		const double Lx = Lens.X - T.X - 0.5 * T.TipX, Ly = Lens.Y - T.Y - 0.5 * T.TipY, Lz = Lens.Z - T.Z - 0.5 * T.Tall;
		double Sx = T.TipY * Lz - T.Tall * Ly, Sy = T.Tall * Lx - T.TipX * Lz, Sz = T.TipX * Ly - T.TipY * Lx;
		const double Square = std::sqrt(Sx * Sx + Sy * Sy + Sz * Sz);
		// (a lens that looks right down on it sees its tip: any side will do)
		if (Square > 1e-6 * (1.0 + Long)) { Sx /= Square; Sy /= Square; Sz /= Square; }
		else { Sx = 1.0; Sy = Sz = 0.0; }
		const double Own = Lick.Own * 0.37, Fast = 1.0 + 0.13 * std::sin(Lick.Own * 2.1);
		// (the heart is three that stand close: as wide as the others they were one yellow ball)
		const double Belly = T.Wide * (Lick.Colour == EFlame::Heart ? 0.25 : 0.33);
		for (int R = 0; R < Rows; ++R)
		{
			const double H = static_cast<double>(R) / (Rows - 1), Hang = H * std::sqrt(H);
			// its foot stays where it stands, its tip swings the most; both waves run up it
			const double Bend = Long * (0.105 * std::pow(H, 1.3) * std::sin(Tau * (0.80 * H - 1.45 * Fast * Clock + Own))
				+ 0.040 * H * std::sin(Tau * (1.8 * H - 2.5 * Fast * Clock + 2.3 * Own)));
			// half as wide as it is seen: a narrow foot, its belly low down, a long way in to the point
			const double In = std::pow(Clamp01((H - 0.20) / 0.80), 1.25);
			const double Seen = Belly * (0.62 + 0.38 * Smooth(H / 0.20)) * (1.0 - In)
				* (1.0 + 0.24 * Smooth(H / 0.3) * std::sin(Tau * (1.15 * H - 1.75 * Fast * Clock + 1.7 * Own)));
			// as much of the card as the painted flame needs there, with its sway
			const double Card = Painted(H) + PaintedSway * H, Half = Seen * Card / Painted(H);
			for (int C = 0; C < Columns; ++C)
			{
				const double S = 2.0 * C / (Columns - 1) - 1.0, Out1 = Bend + Half * S;
				Out[R * Columns + C] = { T.X + T.TipX * Hang + Sx * Out1, T.Y + T.TipY * Hang + Sy * Out1, T.Z + T.Tall * H + Sz * Out1, 0.5 + Card * S, 1.0 - H };
			}
		}
	}

	FLick LickOf(int I, double Clock, double Voice)
	{
		FLick L;
		L.Own = I;
		if (I < All)
		{
			L.T = Tongue(I, Clock, Voice);
			L.Colour = FlameOf(std::max(0, I));
			return L;
		}
		// a spark: out of the flames, up and outward, gone before it is high
		const int K = I - All;
		const double At = Clock * (0.42 + 0.05 * (K % 4)) + K * 0.381, P = Part(At), Turn = Part(std::floor(At) * 0.618 + K * 0.27) * Tau;
		const double Size = Smooth(P / 0.1) * (1.0 - Smooth((P - 0.55) / 0.45)), Off = 4.0 + 5.0 * P + 6.0 * P * P;
		L.Colour = EFlame::Heart;
		L.T.X = std::cos(Turn) * Off + 3.0 * std::sin(Clock * 3.1 + K * 1.7) * P;
		L.T.Y = std::sin(Turn) * Off + 3.0 * std::cos(Clock * 2.7 + K * 2.3) * P;
		L.T.Z = 16.0 + 78.0 * Swell(Clock, Voice) * P * (1.25 - 0.25 * P);
		L.T.Wide = 1.6 * Size;
		L.T.Tall = 1.6 * Size;
		return L;
	}

	double Bright(EFlame Flame, double Clock, double Voice)
	{
		const double V = Clamp01(Voice), F = 1.0 + 0.05 * std::sin(Clock * 7.3) + 0.03 * std::sin(Clock * 13.1 + 0.7);
		return HueOf(Flame).Bright * (1.0 + 0.35 * V) * F;
	}

	bool CloseShot(const FSpot& Lens, FSpot& Out)
	{
		const double Dx = KeyedTo.X - KeyedFrom.X, Dy = KeyedTo.Y - KeyedFrom.Y, Dz = KeyedTo.Z - KeyedFrom.Z;
		const double U = Clamp01(((Lens.X - KeyedFrom.X) * Dx + (Lens.Y - KeyedFrom.Y) * Dy + (Lens.Z - KeyedFrom.Z) * Dz) / (Dx * Dx + Dy * Dy + Dz * Dz));
		const double Ox = Lens.X - KeyedFrom.X - U * Dx, Oy = Lens.Y - KeyedFrom.Y - U * Dy, Oz = Lens.Z - KeyedFrom.Z - U * Dz;
		if (Ox * Ox + Oy * Oy + Oz * Oz > KeyedWithin * KeyedWithin) return false;
		Out.X = CloseFrom.X + U * (CloseTo.X - CloseFrom.X);
		Out.Y = CloseFrom.Y + U * (CloseTo.Y - CloseFrom.Y);
		Out.Z = CloseFrom.Z + U * (CloseTo.Z - CloseFrom.Z);
		return true;
	}

	double Light(double Clock, double Voice)
	{
		return 0.86 + 0.08 * std::sin(Clock * 7.3) + 0.04 * std::sin(Clock * 13.1 + 0.7) + 0.02 * std::sin(Clock * 23.0 + 2.3) + 0.55 * Clamp01(Voice);
	}
}
}
