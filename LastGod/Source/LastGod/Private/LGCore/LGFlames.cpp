// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGFlames.h"

#include <algorithm>
#include <cmath>

namespace LGCore
{
namespace Flames
{
	namespace
	{
		// how much of a fire's full width its picture holds: the sheet leaves the empty air at both sides out (Tools/flame_sheet.py CUT)
		constexpr float FireCut = 0.64f;
		// (a number 0..1 that looks like chance and is the same every time)
		float Dice(int Seed, int N)
		{
			const float V = std::sin(static_cast<float>(Seed * 37 + N) * 12.9898f + 4.137f) * 437.585f;
			return V - std::floor(V);
		}
		Card Make(EKind K, float X, float Y, float Z, float W, float H, float Phase, float Push, float Heat, bool bMirror = false)
		{
			Card C;
			C.Kind = K; C.X = X; C.Y = Y; C.Z = Z; C.W = K == EKind::Fire ? W * FireCut : W; C.H = H; C.Phase = Phase; C.Push = Push; C.Heat = Heat; C.bMirror = bMirror;
			return C;
		}
		bool Lies(EKind K) { return K >= EKind::Coals; }
		void Embers(std::vector<Card>& Out, int N, float Z, float Stray, float Climb, int Seed)
		{
			for (int I = 0; I < N; ++I)
				Out.push_back(Make(EKind::Ember, 0.f, (Dice(Seed, 60 + I) - 0.5f) * Stray, Z, Stray * (0.5f + 0.7f * Dice(Seed, 70 + I)), Climb * (0.55f + 0.6f * Dice(Seed, 80 + I)), Dice(Seed, 90 + I), 0.05f, 1.f));
		}
		std::uint8_t Byte(float V) { return static_cast<std::uint8_t>(std::lround(std::min(1.f, std::max(0.f, V)) * 255.f)); }
	}

	std::vector<Card> Bed(float R, float Tall, bool bLow, int Seed, bool bInStones)
	{
		std::vector<Card> Out;
		// the ground inside the stones is black, not snow; the coals lie on it
		if (bInStones) Out.push_back(Make(EKind::Soot, 0.f, 0.f, 0.005f, R * 3.5f, R * 3.5f, Dice(Seed, 7), 0.f, 1.f, Dice(Seed, 9) > 0.5f));
		Out.push_back(Make(EKind::Coals, 0.f, 0.f, 0.015f, R * 1.7f, R * 1.7f, Dice(Seed, 1), 0.f, 1.f));
		// from the back to the front: the walls behind burn redder and taller, the front one is low and bright. Their beats lie a
		// third apart, so one of them always stands well over the stones
		const float W = R * 2.7f, P = Dice(Seed, 4);
		const auto Beat = [P](float K) { const float V = P + K; return V - std::floor(V); };
		if (!bLow) Out.push_back(Make(EKind::Fire, 0.f, 0.f, 0.f, W * 0.95f, Tall * 1.06f, Beat(0.33f), -R * 0.42f, 0.35f, Dice(Seed, 3) > 0.5f));
		Out.push_back(Make(EKind::Fire, 0.f, 0.f, 0.f, W, Tall * 0.96f, P, 0.f, 0.75f, Dice(Seed, 3) <= 0.5f));
		Out.push_back(Make(EKind::Fire, 0.f, 0.f, 0.f, W * 0.76f, Tall * 0.70f, Beat(0.66f), R * 0.40f, 1.f, Dice(Seed, 6) > 0.5f));
		Embers(Out, bLow ? 3 : 8, Tall * 0.35f, R * 0.7f, Tall * 1.5f, Seed);
		return Out;
	}

	std::vector<Card> Ground(float R, float SlopeX, float SlopeY, int Seed)
	{
		std::vector<Card> Out;
		Card Wet = Make(EKind::Soot, 0.f, 0.f, 0.04f, R * 4.6f, R * 4.6f, Dice(Seed, 8), 0.06f, 1.f, Dice(Seed, 9) > 0.5f);
		Wet.Much = 0.85f; Wet.SlopeX = SlopeX; Wet.SlopeY = SlopeY;
		Out.push_back(Wet);
		return Out;
	}

	std::vector<Card> Smoulder(float R, bool bLow, int Seed, const float* On, int Places)
	{
		std::vector<Card> Out;
		// (no bed of coals: it lay on the snow beside the wood. The wood's own cracks glow)
		const int N = bLow ? 2 : 4;
		for (int I = 0; I < N; ++I)
		{
			const float A = 6.2832f * (static_cast<float>(I) * 0.31f + Dice(Seed, I)), T = (I ? 0.34f : 0.55f) + 0.22f * Dice(Seed, 10 + I);
			const bool bAt = On && Places > 0;
			const float* Q = bAt ? On + 3 * (I % Places) : nullptr;
			const float Off = bAt ? (I < Places ? 0.f : 0.07f) : R * 0.12f;
			Out.push_back(Make(EKind::Lick, (Q ? Q[0] : 0.f) + Off * std::cos(A), (Q ? Q[1] : 0.f) + Off * std::sin(A), (Q ? Q[2] : 0.f) - 0.12f * T - 0.04f, T * 0.62f, T, Dice(Seed, 20 + I), 0.05f + 0.02f * static_cast<float>(I), 0.55f + 0.4f * Dice(Seed, 30 + I), I % 2 == 0));
		}
		Embers(Out, bLow ? 2 : 4, (On && Places > 0 ? On[2] : 0.f) + 0.15f, R * 0.5f, 0.9f, Seed);
		return Out;
	}

	std::vector<Card> Body(int Part, float S, bool bLow, int Seed, float Flare)
	{
		std::vector<Card> Out;
		const float P = Dice(Seed, 40 + Part);
		if (Part == 0)
		{
			// (behind his shoulders: his own head and chest hide its foot, never the other way round; wide enough to stand out on both
			// sides of the armour, for the lens stands behind Arin and sees him from the front)
			if (Flare >= 0.f)
			{
				Card C = Make(EKind::Fire, -0.20f * S, 0.f, -0.45f * S, 1.45f * S, 1.95f * S, Dice(Seed, 48), -0.16f * S, 0.8f, P <= 0.5f);
				C.Delay = std::min(0.25f, Flare); C.Life = FlareSeconds;
				Out.push_back(C);
			}
			Out.push_back(Make(EKind::Fire, -0.14f * S, 0.f, -0.06f * S, (bLow ? 1.35f : 1.60f) * S, 1.40f * S, P, -0.12f * S, 0.75f, P > 0.5f));
			Out.push_back(Make(EKind::Lick, -0.10f * S, 0.30f * S, -0.02f * S, 0.48f * S, 0.80f * S, Dice(Seed, 46), 0.f, 0.7f, true)); // (the weapon's side: behind the shoulder)
			Out.push_back(Make(EKind::Lick, 0.f, -0.30f * S, -0.02f * S, 0.58f * S, 0.95f * S, Dice(Seed, 45), 0.12f * S, 0.95f));
			Embers(Out, bLow ? 2 : 6, 0.3f * S, 0.4f * S, 0.9f * S, Seed);
		}
		else if (Part == 1)
		{
			Out.push_back(Make(EKind::Lick, 0.f, -0.13f * S, -0.30f * S, 0.54f * S, 0.84f * S, P, 0.30f * S, 0.95f, P > 0.5f));
			if (!bLow) Out.push_back(Make(EKind::Lick, 0.f, 0.17f * S, -0.12f * S, 0.28f * S, 0.46f * S, Dice(Seed, 47), 0.26f * S, 0.8f));
		}
		else if (Part == 2 && !bLow)
			Out.push_back(Make(EKind::Lick, 0.f, -0.06f * S, -0.12f * S, 0.52f * S, 0.82f * S, P, 0.17f * S, 0.9f, P > 0.5f));
		else if (Part == 3 && !bLow)
		{
			Card C = Make(EKind::Warm, 0.f, 0.f, 0.05f, 2.0f * S, 2.0f * S, P, 0.10f, 1.f);
			C.Much = 0.30f;
			Out.push_back(C);
		}
		return Out;
	}

	std::vector<Card> Own(bool bChest, float S, bool bLow, int Seed)
	{
		std::vector<Card> Out;
		const float P = Dice(Seed, 100);
		if (bChest)
		{
			// (its foot is in the core, 0.2 across the half, and it stands out over it: before the core nothing holds it up)
			Out.push_back(Make(EKind::Lick, 0.f, 0.f, 0.08f * S, 0.24f * S, 0.38f * S, P, 0.12f * S, 0.8f, P > 0.5f));
			return Out;
		}
		// (behind the shoulder, so his head and his arm hide its foot; the lick a little higher and to the other side of it)
		const float Side = Dice(Seed, 101) > 0.5f ? 1.f : -1.f;
		Out.push_back(Make(EKind::Fire, -0.12f * S, 0.f, -0.06f * S, (bLow ? 0.66f : 0.80f) * S, 0.72f * S, P, -0.08f * S, 0.75f, P > 0.5f));
		if (!bLow) Out.push_back(Make(EKind::Lick, -0.06f * S, 0.13f * S * Side, 0.f, 0.28f * S, 0.46f * S, Dice(Seed, 102), 0.f, 0.9f, Side > 0.f));
		Embers(Out, bLow ? 2 : 4, 0.2f * S, 0.25f * S, 0.8f * S, Seed);
		return Out;
	}

	std::vector<Card> Hero(int Part, bool bLow, int Seed)
	{
		std::vector<Card> Out;
		const float P = Dice(Seed, 50 + Part);
		if (Part == 0)
		{
			Out.push_back(Make(EKind::Lick, -0.05f, 0.17f, -0.10f, 0.32f, 0.52f, P, 0.14f, 0.95f, P > 0.5f));
			if (!bLow) Out.push_back(Make(EKind::Lick, -0.05f, -0.17f, -0.06f, 0.27f, 0.44f, Dice(Seed, 54), 0.14f, 0.85f));
			Embers(Out, bLow ? 2 : 5, 0.1f, 0.5f, 1.1f, Seed);
		}
		else if (Part == 1 && !bLow)
			Out.push_back(Make(EKind::Lick, 0.f, 0.f, -0.05f, 0.26f, 0.42f, P, 0.10f, 0.85f, P > 0.5f));
		else if (Part == 2 && !bLow)
		{
			Card C = Make(EKind::Warm, 0.f, 0.f, 0.05f, 2.4f, 2.4f, P, 0.10f, 1.f);
			C.Much = 0.28f;
			Out.push_back(C);
		}
		return Out;
	}

	std::vector<Card> Blade(float Long, bool bLow, int Seed)
	{
		std::vector<Card> Out;
		const int N = bLow ? 3 : 6;
		for (int I = 0; I < N; ++I)
		{
			// (shorter toward the tip; the first two on the chain and at the guard)
			const float U = (static_cast<float>(I) + 0.35f * Dice(Seed, I)) / static_cast<float>(N), T = 0.46f - 0.14f * U + 0.10f * Dice(Seed, 10 + I);
			Out.push_back(Make(EKind::Lick, (-0.12f + 1.10f * U) * Long, 0.f, 0.f, T * 0.58f, T, Dice(Seed, 20 + I), 0.05f, 0.75f + 0.25f * Dice(Seed, 30 + I), I % 2 == 0));
		}
		return Out;
	}

	std::vector<Card> Hands(bool bLow, int Seed)
	{
		std::vector<Card> Out;
		for (int I = 0; I < (bLow ? 1 : 2); ++I)
		{
			Card C = Make(EKind::Lick, 0.05f * static_cast<float>(I), 0.f, -0.10f, 0.32f - 0.08f * static_cast<float>(I), 0.55f - 0.14f * static_cast<float>(I), Dice(Seed, I), 0.06f * static_cast<float>(I), 1.f, I == 0);
			C.Life = 0.26f;
			Out.push_back(C);
		}
		return Out;
	}

	float WaveStepAt(int Step)
	{
		static const float At[WaveSteps] = { 1.15f, 1.95f, 2.85f, 3.85f, 5.0f, 6.3f, 7.7f };
		return At[std::max(0, std::min(WaveSteps - 1, Step))];
	}
	float WaveDelay(int Step)
	{
		static const float At[WaveSteps] = { 0.f, 0.035f, 0.07f, 0.11f, 0.155f, 0.205f, 0.26f };
		return At[std::max(0, std::min(WaveSteps - 1, Step))];
	}
	float WaveWide(float At) { return std::max(1.f, 1.f + 0.74f * (std::min(At, 6.f) - 1.15f)); }
	float WaveLane(int Step, int Lane) { return static_cast<float>(Lane - WaveLanes / 2) * 0.42f * WaveWide(WaveStepAt(Step)); }

	std::vector<Card> Wave(float Strength, bool bLow, const float* Ground, int Seed, float SurgeAt)
	{
		std::vector<Card> Out, Up;
		const float S = std::min(1.5f, std::max(0.6f, Strength));
		// (Fury's is taller by all of it, wider by half of it: the blow reaches no further than without)
		const float SW = 1.f + 0.5f * (S - 1.f);
		const auto At = [Ground](int Lane, int K) { return Ground ? Ground[Lane * WaveSteps + K] : 0.f; };
		// how high the ground is there, between the three lanes and the steps
		const auto Z = [At](float X, float Y)
		{
			int K = 0;
			while (K < WaveSteps - 2 && X > WaveStepAt(K + 1)) ++K;
			const float T = std::min(1.f, std::max(0.f, (X - WaveStepAt(K)) / (WaveStepAt(K + 1) - WaveStepAt(K))));
			const int L = Y < 0.f ? 0 : 2;
			const auto Row = [&](int J) { const float U = std::min(1.f, std::fabs(Y / WaveLane(J, 2))); return At(1, J) * (1.f - U) + At(L, J) * U; };
			return Row(K) * (1.f - T) + Row(K + 1) * T;
		};
		const auto Lay = [&](EKind Kind, float X, float W, float H, int N)
		{
			Card C = Make(Kind, X, 0.f, Z(X, 0.f) + (Kind == EKind::Soot ? 0.035f : 0.05f), W, H, Dice(Seed, N), Kind == EKind::Soot ? 0.12f : 0.15f, 1.f, Dice(Seed, N + 5) > 0.5f);
			C.SlopeX = (Z(X + 0.6f, 0.f) - Z(X - 0.6f, 0.f)) / 1.2f;
			C.SlopeY = (Z(X, 0.4f * W) - Z(X, -0.4f * W)) / (0.8f * W);
			return C;
		};
		// what lies on the ground first. Its warm light goes with the front, and is gone before the ground comes up black, so that the
		// two never lie on each other (they made a red-brown that read as blood)
		if (!bLow)
		{
			Card C = Lay(EKind::Warm, 3.3f, 3.9f * SW, 4.2f, 17);
			C.Delay = 0.02f; C.Life = 0.28f; C.Much = 0.7f;
			Out.push_back(C);
		}
		for (int I = 0; I < (bLow ? 2 : 3); ++I)
		{
			const float X = bLow ? 2.1f + 2.2f * static_cast<float>(I) : 1.9f + 1.75f * static_cast<float>(I);
			Card C = Lay(EKind::Soot, X, std::min(3.8f, WaveWide(X) * 1.35f) * SW, bLow ? 3.4f : 3.2f, 7 + I);
			C.Delay = 0.52f + 0.10f * static_cast<float>(I); C.Life = SootSeconds - 0.8f; C.Much = 0.80f;
			Out.push_back(C);
		}
		// the front: rows of tongues that open like the blow's cone, a little out of line, with gaps to see through; the last two rows
		// low and thin. One tall surge stands up at the first foe it reaches, just behind him, so that he is seen before it
		static const float Tall[WaveSteps] = { 1.05f, 1.25f, 1.38f, 1.48f, 1.45f, 1.05f, 0.75f };
		static const int Many[2][WaveSteps] = { { 1, 2, 2, 3, 4, 3, 2 }, { 1, 1, 2, 2, 2, 2, 0 } };
		int N = 0;
		for (int K = 0; K < WaveSteps; ++K)
			for (int J = 0; J < Many[bLow][K]; ++J, ++N)
			{
				const int Row = Many[bLow][K];
				const float Wide = WaveWide(WaveStepAt(K)) * SW, W = (bLow ? 1.95f : 1.75f) * SW * (K == 6 ? 0.8f : 1.f), Own = W * FireCut;
				const float U = Row == 1 ? 0.f : 2.f * static_cast<float>(J) / static_cast<float>(Row - 1) - 1.f;
				const float Y = U * 0.5f * std::max(0.f, Wide - Own * 0.8f) + (K % 2 ? 0.13f : -0.13f) + 0.24f * (Dice(Seed, 20 + N) - 0.5f);
				const float X = WaveStepAt(K) - 0.10f * U * U * WaveStepAt(K) + 0.34f * (Dice(Seed, 45 + N) - 0.5f);
				Card C = Make(EKind::Fire, std::max(1.05f, X), Y, 0.f, W, Tall[K] * (0.88f + 0.26f * Dice(Seed, 70 + N)) * S, Dice(Seed, 95 + N), 0.f, 0.66f + 0.34f * Dice(Seed, 120 + N), (K + J) % 2 == 0);
				C.Z = Z(C.X, C.Y) - 0.03f;
				C.Delay = WaveDelay(K) + 0.03f * Dice(Seed, 145 + N);
				C.Life = 0.56f + 0.10f * Dice(Seed, 170 + N) - (K > 4 ? 0.10f : 0.f);
				Up.push_back(C);
			}
		{
			const float X = SurgeAt > 0.f ? std::min(6.f, std::max(1.35f, SurgeAt + 0.25f)) : 4.4f;
			Card C = Make(EKind::Fire, X, 0.f, Z(X, 0.f) - 0.03f, 1.9f * SW, 2.35f * std::min(1.15f, S), Dice(Seed, 171), 0.f, 1.f, Dice(Seed, 172) > 0.5f);
			C.Delay = 0.031f * X; C.Life = 0.62f;
			Up.push_back(C);
		}
		// at his own feet, beside him and never before him: it leaves from there
		for (const float Side : { -1.f, 1.f })
		{
			Card C = Make(EKind::Lick, 0.80f, Side * 0.60f, 0.f, 0.56f, 0.95f * std::min(1.2f, S), Dice(Seed, 173 + (Side > 0.f)), 0.f, 1.f, Side > 0.f);
			C.Life = 0.30f;
			Up.push_back(C);
		}
		// (they are drawn in this order and the lens stands behind Arin: the farthest first)
		std::stable_sort(Up.begin(), Up.end(), [](const Card& A, const Card& B) { return A.X > B.X; });
		Out.insert(Out.end(), Up.begin(), Up.end());
		for (int I = 0; I < (bLow ? 10 : 30); ++I)
		{
			const int K = I % WaveSteps;
			const float Y = (Dice(Seed, 200 + I) - 0.5f) * WaveWide(WaveStepAt(K));
			Card C = Make(EKind::Ember, WaveStepAt(K), Y, Z(WaveStepAt(K), Y) + 0.1f, 0.5f, (0.7f + 1.1f * Dice(Seed, 230 + I)) * S, Dice(Seed, 260 + I), 0.f, 1.f);
			C.Delay = WaveDelay(K) + 0.08f * Dice(Seed, 290 + I);
			C.Life = 0.45f + 0.4f * Dice(Seed, 320 + I);
			Out.push_back(C);
		}
		return Out;
	}

	std::vector<Card> Ring(float Radius, bool bLow, float SlopeX, float SlopeY, int Seed)
	{
		std::vector<Card> Out, Up;
		if (!bLow)
		{
			Card C = Make(EKind::Warm, 0.f, 0.f, 0.05f, Radius * 1.7f, Radius * 1.7f, 0.f, 0.15f, 1.f);
			C.Life = 0.30f; C.Much = 0.4f; C.SlopeX = SlopeX; C.SlopeY = SlopeY;
			Out.push_back(C);
		}
		static const float At[4] = { 0.30f, 0.52f, 0.75f, 0.96f }, Tall[4] = { 1.05f, 1.30f, 1.50f, 1.40f };
		static const int Many[2][4] = { { 5, 7, 10, 13 }, { 0, 5, 0, 8 } };
		int N = 0;
		for (int K = 0; K < 4; ++K)
			for (int J = 0; J < Many[bLow][K]; ++J, ++N)
			{
				const float A = 6.2832f * (static_cast<float>(J) + 0.5f * static_cast<float>(K % 2) + 0.3f * (Dice(Seed, N) - 0.5f)) / static_cast<float>(Many[bLow][K]), R = Radius * (At[K] + 0.05f * (Dice(Seed, 40 + N) - 0.5f));
				const float X = R * std::cos(A), Y = R * std::sin(A);
				// (between the lens and Arin it stays at his shins, and nothing burns in the lens)
				if (X < -0.62f * Radius) continue;
				Card C = Make(EKind::Fire, X, Y, X * SlopeX + Y * SlopeY - 0.03f, 1.75f, Tall[K] * (0.88f + 0.24f * Dice(Seed, 80 + N)) * (X < -0.4f && std::fabs(Y) < 1.f ? 0.5f : 1.f), Dice(Seed, 120 + N), 0.f, 0.68f + 0.32f * Dice(Seed, 160 + N), J % 2 == 0);
				C.Delay = 0.045f * static_cast<float>(K);
				C.Life = 0.50f + 0.06f * Dice(Seed, 200 + N);
				Up.push_back(C);
			}
		std::stable_sort(Up.begin(), Up.end(), [](const Card& A, const Card& B) { return A.X > B.X; });
		Out.insert(Out.end(), Up.begin(), Up.end());
		for (int I = 0; I < (bLow ? 8 : 24); ++I)
		{
			const float A = 6.2832f * Dice(Seed, 240 + I), R = Radius * (0.3f + 0.6f * Dice(Seed, 270 + I));
			Card C = Make(EKind::Ember, R * std::cos(A), R * std::sin(A), 0.1f, 0.6f, 0.7f + 1.0f * Dice(Seed, 300 + I), Dice(Seed, 330 + I), 0.f, 1.f);
			C.Delay = 0.25f * R / Radius; C.Life = 0.4f + 0.3f * Dice(Seed, 360 + I);
			Out.push_back(C);
		}
		return Out;
	}

	std::vector<Card> Wall(float Width, float Tall, bool bLow, int Seed)
	{
		std::vector<Card> Out;
		Out.push_back(Make(EKind::Fire, 0.f, 0.f, 0.f, Width * 1.35f, Tall, Dice(Seed, 2), 0.02f, 0.7f, Dice(Seed, 3) > 0.5f));
		if (!bLow)
		{
			Out.push_back(Make(EKind::Fire, 0.f, 0.f, Tall * 0.05f, Width * 0.95f, Tall * 0.6f, Dice(Seed, 4), 0.22f, 1.f, Dice(Seed, 3) <= 0.5f));
			Out.push_back(Make(EKind::Lick, 0.f, Width * 0.35f, Tall * 0.35f, 0.34f, 0.6f, Dice(Seed, 5), 0.18f, 0.8f));
			Out.push_back(Make(EKind::Lick, 0.f, -Width * 0.33f, Tall * 0.28f, 0.30f, 0.52f, Dice(Seed, 6), 0.2f, 0.9f, true));
			Embers(Out, 6, Tall * 0.4f, Width * 0.5f, Tall * 0.9f, Seed);
		}
		return Out;
	}

	std::vector<Card> Thrown(float S, bool bLow, int Seed)
	{
		std::vector<Card> Out;
		if (!bLow) Out.push_back(Make(EKind::Fire, 0.f, 0.f, -0.10f * S, 0.62f * S, 0.95f * S, Dice(Seed, 2), -0.05f, 0.35f));
		Out.push_back(Make(EKind::Fire, 0.f, 0.f, -0.12f * S, 0.52f * S, 0.66f * S, Dice(Seed, 3), 0.05f, 1.f, true));
		Embers(Out, bLow ? 2 : 5, 0.f, 0.25f * S, 0.8f * S, Seed);
		return Out;
	}

	float Area(const std::vector<Card>& Cards)
	{
		float A = 0.f;
		for (const Card& C : Cards)
			if (C.Kind == EKind::Fire || C.Kind == EKind::Lick) A += C.W * C.H;
		return A;
	}

	float Lying(const std::vector<Card>& Cards)
	{
		float A = 0.f;
		for (const Card& C : Cards)
			if (Lies(C.Kind)) A += C.W * C.H;
		return A;
	}

	int Tongues(const std::vector<Card>& Cards)
	{
		int N = 0;
		for (const Card& C : Cards) N += C.Kind == EKind::Fire ? 5 : C.Kind == EKind::Lick ? 1 : 0;
		return N;
	}

	void Mesh(const std::vector<Card>& Cards, std::vector<Vertex>& V, std::vector<int>& T)
	{
		V.clear();
		T.clear();
		float Lo[3] = { 1e9f, 1e9f, 1e9f }, Hi[3] = { -1e9f, -1e9f, -1e9f };
		for (const Card& C : Cards)
		{
			const bool bLies = Lies(C.Kind), bEmber = C.Kind == EKind::Ember;
			const int Rows = bLies || bEmber ? 1 : Segments;
			const int First = static_cast<int>(V.size());
			for (int R = 0; R <= Rows; ++R)
				for (int S = 0; S < 2; ++S)
				{
					const float U = S ? 0.5f : -0.5f, Up = static_cast<float>(R) / static_cast<float>(Rows);
					Vertex Q;
					Q.P[0] = C.X; Q.P[1] = C.Y; Q.P[2] = C.Z;
					// (a card on the ground lies where it lies: turned so that its top is away from Arin)
					if (bLies) { Q.P[0] += (Up - 0.5f) * C.H; Q.P[1] += U * C.W; Q.P[2] += (Up - 0.5f) * C.H * C.SlopeX + U * C.W * C.SlopeY; }
					Q.UV[0][0] = U; Q.UV[0][1] = Up;
					Q.UV[1][0] = C.W; Q.UV[1][1] = C.H;
					Q.UV[2][0] = C.Phase; Q.UV[2][1] = C.Delay;
					Q.UV[3][0] = static_cast<float>(static_cast<int>(C.Kind)); Q.UV[3][1] = C.Push;
					Q.C[0] = Byte(C.Heat); Q.C[1] = C.bMirror ? 255 : 0; Q.C[2] = Byte(C.Life / MaxLife); Q.C[3] = Byte(C.Much);
					V.push_back(Q);
				}
			for (int R = 0; R < Rows; ++R)
			{
				const int A = First + R * 2;
				T.insert(T.end(), { A, A + 2, A + 1, A + 1, A + 2, A + 3 });
			}
			const float Side = bLies ? 0.5f * std::max(C.W, C.H) : bEmber ? 1.6f * C.W + 0.2f : 0.75f * C.W + 0.35f * C.H + std::fabs(C.Push);
			const float Rise = 0.5f * (std::fabs(C.SlopeX) * C.H + std::fabs(C.SlopeY) * C.W);
			const float Top = bLies ? 0.1f + Rise : 1.25f * C.H + 0.1f;
			const float A[3] = { C.X - Side, C.Y - Side, C.Z - 0.1f - Rise }, B[3] = { C.X + Side, C.Y + Side, C.Z + Top };
			for (int K = 0; K < 3; ++K) { Lo[K] = std::min(Lo[K], A[K]); Hi[K] = std::max(Hi[K], B[K]); }
		}
		if (Cards.empty()) return;
		for (const float* B : { Lo, Hi })
		{
			Vertex Q{};
			for (int K = 0; K < 3; ++K) Q.P[K] = B[K];
			V.push_back(Q);
		}
	}
}
}
