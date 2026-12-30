// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGFace.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>

namespace LGCore
{
namespace Face
{
	namespace
	{
		float FaceClamp01(float X) { return X < 0.f ? 0.f : X > 1.f ? 1.f : X; }
		float FaceSmooth(float X) { X = FaceClamp01(X); return X * X * (3.f - 2.f * X); }
		uint32_t FaceHash(uint32_t X)
		{
			X ^= X >> 16; X *= 0x7feb352du; X ^= X >> 15; X *= 0x846ca68bu; X ^= X >> 16;
			return X;
		}
	}

	const char* MorphName(EMorph M)
	{
		static const char* N[] = { "BrowDown_L", "BrowDown_R", "BrowUp", "BrowInner", "JawOpen", "MouthSnarl", "LipCornerDown", "Blink_L", "Blink_R", "Squint_L", "Squint_R", "Roar" };
		const int I = static_cast<int>(M);
		return I >= 0 && I < NumMorphs ? N[I] : "";
	}

	const char* ExprName(EExpr E)
	{
		static const char* N[] = { "Neutral", "Fierce", "Anger", "Roar", "Pain", "Grief" };
		const int I = static_cast<int>(E);
		return I >= 0 && I < static_cast<int>(EExpr::Count) ? N[I] : "";
	}

	EExpr ExprFromName(const std::string& Name, bool* bOk)
	{
		std::string L;
		for (char C : Name) L += static_cast<char>(std::tolower(static_cast<unsigned char>(C)));
		for (int I = 0; I < static_cast<int>(EExpr::Count); ++I)
		{
			std::string N = ExprName(static_cast<EExpr>(I));
			for (char& C : N) C = static_cast<char>(std::tolower(static_cast<unsigned char>(C)));
			if (N == L) { if (bOk) *bOk = true; return static_cast<EExpr>(I); }
		}
		if (bOk) *bOk = false;
		return EExpr::Neutral;
	}

	bool Weights::AnyAbove(float Eps) const
	{
		for (float X : W) if (X > Eps) return true;
		return false;
	}

	Weights Pose(EExpr E)
	{
		Weights P;
		switch (E)
		{
		case EExpr::Fierce:
			P[EMorph::BrowDown_L] = P[EMorph::BrowDown_R] = 0.45f;
			P[EMorph::Squint_L] = P[EMorph::Squint_R] = 0.3f;
			P[EMorph::MouthSnarl] = 0.12f;
			break;
		case EExpr::Anger:
			P[EMorph::BrowDown_L] = P[EMorph::BrowDown_R] = 1.f;
			P[EMorph::MouthSnarl] = 0.9f;
			P[EMorph::Squint_L] = P[EMorph::Squint_R] = 0.6f;
			P[EMorph::JawOpen] = 0.15f;
			break;
		case EExpr::Roar:
			P[EMorph::Roar] = 1.f;
			break;
		case EExpr::Pain:
			P[EMorph::BrowInner] = 1.f;
			P[EMorph::BrowUp] = 0.3f;
			P[EMorph::Squint_L] = P[EMorph::Squint_R] = 1.f;
			P[EMorph::JawOpen] = 0.4f;
			P[EMorph::LipCornerDown] = 0.6f;
			break;
		case EExpr::Grief:
			P[EMorph::BrowInner] = 1.f;
			P[EMorph::LipCornerDown] = 1.f;
			P[EMorph::Blink_L] = P[EMorph::Blink_R] = 0.45f;
			break;
		default: break;
		}
		return P;
	}

	EventRule RuleFor(EEvent E)
	{
		switch (E)
		{
		case EEvent::Heavy: return { EExpr::Anger, 0.85f, 0.08f, 0.35f, 0.5f, 1 };
		case EEvent::Finisher: return { EExpr::Anger, 1.f, 0.08f, 0.9f, 0.6f, 2 };
		case EEvent::Fury: return { EExpr::Roar, 1.f, 0.15f, 1.1f, 0.6f, 3 };
		case EEvent::BossBark: return { EExpr::Roar, 0.9f, 0.12f, 0.8f, 0.5f, 3 };
		case EEvent::Hit: return { EExpr::Pain, 0.9f, 0.04f, 0.25f, 0.45f, 2 };
		default: return { EExpr::Neutral, 0.f, 0.1f, 0.f, 0.1f, 0 };
		}
	}

	EEvent MoveEvent(const std::string& Input, const std::string& StringName)
	{
		if (StringName == "finisher" || StringName == "grab" || StringName == "power") return EEvent::Finisher;
		// the last press of the input is the heavy button ("H", "L L H", "air L L H", "hold H", "E then H")
		size_t End = Input.find_last_not_of(' ');
		if (End != std::string::npos && Input[End] == 'H' && (End == 0 || Input[End - 1] == ' ')) return EEvent::Heavy;
		return EEvent::Count;
	}

	float BlinkCurve(double T)
	{
		if (T < 0.0 || T >= BlinkLength) return 0.f;
		if (T < BlinkClose) return FaceSmooth(static_cast<float>(T / BlinkClose));
		if (T < BlinkClose + BlinkHold) return 1.f;
		return 1.f - FaceSmooth(static_cast<float>((T - BlinkClose - BlinkHold) / BlinkOpen));
	}

	float AudioJaw(const LipTrack& L, double T)
	{
		if (T < 0.0 || T >= L.End || L.Levels.empty() || L.Hz <= 0.f) return 0.f;
		const auto Level = [&L](size_t I) -> float
		{
			if (I >= L.Levels.size()) return 0.f;
			const char C = L.Levels[I];
			const int V = C >= '0' && C <= '9' ? C - '0' : C >= 'a' && C <= 'f' ? C - 'a' + 10 : C >= 'A' && C <= 'F' ? C - 'A' + 10 : 0;
			return static_cast<float>(V) / 15.f;
		};
		const double F = T * L.Hz;
		const size_t I = static_cast<size_t>(F);
		const float K = static_cast<float>(F - static_cast<double>(I));
		return TalkMax * (Level(I) + (Level(I + 1) - Level(I)) * K);
	}

	bool ParseLipRow(const std::string& Row, std::string& Voice, LipTrack& Out)
	{
		size_t A = Row.find(','), B = A == std::string::npos ? A : Row.find(',', A + 1), C = B == std::string::npos ? B : Row.find(',', B + 1);
		if (C == std::string::npos || A == 0) return false;
		char* EndP = nullptr;
		const std::string HzS = Row.substr(A + 1, B - A - 1), EndS = Row.substr(B + 1, C - B - 1);
		const float Hz = std::strtof(HzS.c_str(), &EndP);
		if (EndP == HzS.c_str() || Hz <= 0.f) return false;
		const float End = std::strtof(EndS.c_str(), &EndP);
		if (EndP == EndS.c_str() || End < 0.f) return false;
		std::string Levels = Row.substr(C + 1);
		while (!Levels.empty() && (Levels.back() == '\r' || Levels.back() == '\n' || Levels.back() == ' ')) Levels.pop_back();
		for (char Ch : Levels) if (!std::isxdigit(static_cast<unsigned char>(Ch))) return false;
		Voice = Row.substr(0, A);
		Out.Hz = Hz; Out.End = End; Out.Levels = std::move(Levels);
		return true;
	}

	float Random01(State& S)
	{
		S.Seed = S.Seed * 1664525u + 1013904223u;
		return static_cast<float>(FaceHash(S.Seed) & 0xffffffu) / static_cast<float>(0x1000000);
	}

	void Reset(State& S, double Now, uint32_t Seed)
	{
		S = State();
		S.Seed = Seed ? Seed : 0x2545F491u;
		S.NextBlink = Now + 0.8 + 1.2 * Random01(S);
	}

	float EventStrength(const State& S, double Now)
	{
		if (S.Event == EEvent::Count) return 0.f;
		const EventRule R = RuleFor(S.Event);
		const double T = Now - S.EventStart;
		if (T < 0.0) return 0.f;
		if (T < R.Attack) return R.Peak * FaceSmooth(static_cast<float>(T / R.Attack));
		if (T < R.Attack + R.Hold) return R.Peak;
		return R.Peak * (1.f - FaceSmooth(static_cast<float>((T - R.Attack - R.Hold) / R.Release)));
	}

	bool ExpressionHoldsJaw(const State& S, double Now)
	{
		return S.Event != EEvent::Count && EventStrength(S, Now) > 0.f && Pose(RuleFor(S.Event).Expr)[EMorph::JawOpen] > 0.f;
	}

	bool Trigger(State& S, EEvent E, double Now)
	{
		if (E == EEvent::Count) return false;
		if (S.Event != EEvent::Count)
		{
			const EventRule Cur = RuleFor(S.Event);
			const bool bHolding = Now - S.EventStart < Cur.Attack + Cur.Hold;
			if (bHolding && Cur.Priority > RuleFor(E).Priority) return false;
		}
		S.Event = E;
		S.EventStart = Now;
		return true;
	}

	void Hold(State& S, EExpr E, float Weight)
	{
		if (Weight <= 0.f || E == EExpr::Neutral) { S.HeldTarget = 0.f; return; }
		S.Held = E;
		S.HeldTarget = FaceClamp01(Weight);
	}

	void Talk(State& S, bool bTalking, double Now, const LipTrack* Track)
	{
		if (!bTalking) { S.TalkStart = -1.0; S.TalkTrack = nullptr; }
		else if (S.TalkStart < 0.0 || Track != S.TalkTrack) { S.TalkStart = Now; S.TalkTrack = Track; }
	}

	void BlinkSoon(State& S, double Now)
	{
		const double At = Now + 0.35 + 0.5 * Random01(S);
		if (S.NextBlink > At || S.NextBlink < Now - 5.0) S.NextBlink = At;
	}

	Weights Tick(State& S, double Now, float Dt)
	{
		// blinks (a clock that jumped, a load or a long pause, starts a fresh wait rather than a burst of blinks)
		if (S.NextBlink > Now + BlinkMax + 1.0 || S.NextBlink < Now - 5.0) S.NextBlink = Now + BlinkMin * Random01(S);
		if (S.DoubleAt >= 0.0 && Now >= S.DoubleAt)
		{
			S.BlinkStart = Now;
			S.DoubleAt = -1.0;
			++S.Blinks;
			++S.Doubles;
		}
		else if (Now >= S.NextBlink)
		{
			S.BlinkStart = Now;
			++S.Blinks;
			if (Random01(S) < DoubleChance) S.DoubleAt = Now + BlinkLength + DoubleGapMin + (DoubleGapMax - DoubleGapMin) * Random01(S);
			S.NextBlink = Now + BlinkMin + (BlinkMax - BlinkMin) * Random01(S);
		}

		// the held mood: a new one waits for the old one to blend out
		const float Step = Dt > 0.f ? Dt / HeldBlend : 0.f;
		if (S.Held != S.HeldShown && S.HeldNow > 0.f) S.HeldNow = std::max(0.f, S.HeldNow - Step);
		else
		{
			S.HeldShown = S.Held;
			S.HeldNow = S.HeldNow < S.HeldTarget ? std::min(S.HeldTarget, S.HeldNow + Step) : std::max(S.HeldTarget, S.HeldNow - Step);
		}

		Weights Out;
		const float Ev = EventStrength(S, Now);
		if (Ev <= 0.f && Now - S.EventStart > 0.0) S.Event = EEvent::Count;
		const float Rest = (S.bInFight ? RestFight : RestCalm) * S.RestScale * (1.f - S.HeldNow) * (1.f - std::min(1.f, Ev));
		const Weights F = Pose(EExpr::Fierce), H = Pose(S.HeldShown);
		const Weights E = S.Event != EEvent::Count ? Pose(RuleFor(S.Event).Expr) : Weights();
		for (int I = 0; I < NumMorphs; ++I)
			Out.W[I] = FaceClamp01(std::max({ F.W[I] * Rest, H.W[I] * S.HeldNow, E.W[I] * Ev }));
		const float Lids = BlinkCurve(Now - S.BlinkStart);
		Out[EMorph::Blink_L] = std::max(Out[EMorph::Blink_L], Lids);
		Out[EMorph::Blink_R] = std::max(Out[EMorph::Blink_R], Lids);
		// lids closing for good (the father), blended so they never snap
		if (S.Lids != S.LidsTarget)
		{
			const float LidStep = LidsRate * (Dt > 0.f ? Dt : 0.f);
			S.Lids = S.Lids < S.LidsTarget ? std::min(S.LidsTarget, S.Lids + LidStep) : std::max(S.LidsTarget, S.Lids - LidStep);
		}
		Out[EMorph::Blink_L] = std::max(Out[EMorph::Blink_L], S.Lids);
		Out[EMorph::Blink_R] = std::max(Out[EMorph::Blink_R], S.Lids);
		if (S.TalkStart >= 0.0 && S.TalkTrack && Out[EMorph::Roar] < 0.3f) Out[EMorph::JawOpen] = std::max(Out[EMorph::JawOpen], AudioJaw(*S.TalkTrack, Now - S.TalkStart));
		return Out;
	}

	BeardHang BeardTarget(float DownDeg, float TurnRightDeg, float FwdAt30, float SwingAt60, float DeadDeg, float MaxWeight)
	{
		const auto Past = [DeadDeg](float D) { return D > DeadDeg ? D - DeadDeg : 0.f; };
		const auto Cap = [MaxWeight](float W) { return W < 0.f ? 0.f : W > MaxWeight ? MaxWeight : W; };
		BeardHang T;
		T.Fwd = Cap(Past(DownDeg) / (30.f - DeadDeg) * FwdAt30);
		T.SwingL = Cap(Past(TurnRightDeg) / (60.f - DeadDeg) * SwingAt60);
		T.SwingR = Cap(Past(-TurnRightDeg) / (60.f - DeadDeg) * SwingAt60);
		return T;
	}

	BeardHang BeardEase(const BeardHang& Now, const BeardHang& Target, float Dt, float Rate)
	{
		const float K = Dt > 0.f ? std::min(1.f, Dt * Rate) : 0.f;
		BeardHang Out;
		Out.Fwd = Now.Fwd + (Target.Fwd - Now.Fwd) * K;
		Out.SwingL = Now.SwingL + (Target.SwingL - Now.SwingL) * K;
		Out.SwingR = Now.SwingR + (Target.SwingR - Now.SwingR) * K;
		return Out;
	}

	bool Drive(bool bRendered, float DistanceCm, bool bLowTier, bool bCutscene, bool bEventLive)
	{
		if (!bRendered) return false;
		if (bCutscene) return true;
		if (bLowTier || !bEventLive) return false;
		return DistanceCm <= NearCm;
	}

	void CloseEyes(State& S, float Target)
	{
		S.LidsTarget = Target < 0.f ? 0.f : Target > 1.f ? 1.f : Target;
	}

	int CueAt(const Cue* Cues, int Count, float T)
	{
		int Found = -1;
		for (int I = 0; I < Count; ++I)
			if (Cues[I].At <= T) Found = I;
		return Found;
	}
}
}
