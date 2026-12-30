// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGPoise.h"
#include <cstring>

namespace LGCore
{
	float Poise::MaxFor(EArch Arch)
	{
		switch (Arch)
		{
		case EArch::Raider: return 45.f;
		case EArch::Wickeye: return 24.f;
		case EArch::Shieldbearer: return 60.f;
		case EArch::ShieldbearerBare: return 30.f;
		case EArch::Warden: return 30.f;
		case EArch::Drowned: return 50.f;
		case EArch::Thornling: return 45.f;
		default: return 40.f;
		}
	}

	float Poise::DamageFor(EBlow Blow)
	{
		switch (Blow)
		{
		case EBlow::Light: return LightDamage;
		case EBlow::Heavy: return HeavyDamage;
		case EBlow::Surge: return SurgeDamage;
		case EBlow::Power: return PowerDamage;
		case EBlow::Parry: return 1e6f;
		}
		return 0.f;
	}

	bool Poise::Apply(EBlow Blow)
	{
		if (IsBroken()) return false;
		SinceBlow = 0.f;
		Value -= DamageFor(Blow);
		if (Value > 0.f) return false;
		Value = 0.f;
		BrokenLeft = BreakStagger;
		return true;
	}

	void Poise::Tick(float Dt)
	{
		SinceBlow += Dt;
		if (BrokenLeft > 0.f)
		{
			BrokenLeft -= Dt;
			if (BrokenLeft <= 0.f) { BrokenLeft = 0.f; Value = Max; SinceBlow = 99.f; }
			return;
		}
		if (SinceBlow >= RefillDelay) Value = Max;
	}

	bool Poise::Interrupts(EBlow Blow, bool bBrokeNow, bool bAlreadyBroken, bool bAttacking, bool bAir)
	{
		if (bAir || bBrokeNow || Blow == EBlow::Parry) return true;
		// broken: the 1.6 s stagger is running; a light blow does not restart it, a heavy one may launch or floor it
		if (bAlreadyBroken) return Blow != EBlow::Light;
		if (bAttacking) return false;
		return Blow != EBlow::Light;
	}

	int PullPick::Choose(const Candidate* C, int N, float MoveRangeM)
	{
		int Lens = -1;
		for (int I = 0; I < N; ++I)
			if (C[I].bLens && C[I].DistM < LensRangeM && C[I].OffDeg <= LensConeDeg && (Lens < 0 || C[I].DistM < C[Lens].DistM)) Lens = I;
		if (Lens >= 0) return Lens;
		int Locked = -1;
		for (int I = 0; I < N; ++I) if (C[I].bLocked && C[I].DistM < MoveRangeM) Locked = I;
		if (Locked >= 0) return Locked; // its weak point if open, else its body: the same foe either way
		const float Range = MoveRangeM < RangeM ? MoveRangeM : RangeM;
		int Best = -1, Rank = 9;
		float BestD = 1e9f;
		for (int I = 0; I < N; ++I)
		{
			const Candidate& K = C[I];
			const bool bFront = K.DistM < Range && K.OffDeg <= ConeDeg;
			const int R = bFront && K.bWeakOpen && K.bBoss ? 1 : bFront && K.bWeakOpen ? 2 : bFront && K.bFlyer ? 3 : K.DistM < MoveRangeM ? 4 : 9;
			if (R < Rank || (R == Rank && K.DistM < BestD)) { Rank = R; Best = I; BestD = K.DistM; }
		}
		return Rank < 9 ? Best : -1;
	}

	BotSkill BotSkill::For(EProfile P)
	{
		BotSkill S;
		switch (P)
		{
		case EProfile::Expert: S.RollP = 0.9f; S.ParryP = 0.7f; S.bCounters = true; break;
		case EProfile::Casual: S.RollP = 0.15f; S.ParryP = 0.1f; S.bCounters = true; S.bWaitForToast = true; break;
		case EProfile::Masher: S.RollP = 0.f; S.ParryP = 0.f; S.bCounters = false; break;
		case EProfile::Idle: S.RollP = 0.f; S.ParryP = 0.f; S.bCounters = false; S.bIdle = true; break;
		case EProfile::Average: S.RollP = 0.55f; S.ParryP = 0.25f; S.bCounters = true; S.bWaitForToast = true; S.ReactS = 0.35f; S.ReactJitterS = 0.4f; S.TapEvery = 0.34f; S.bRollAway = true; S.HookP = 0.6f; S.HookReactS = 0.6f; S.HookJitterS = 0.8f; break;
		case EProfile::Kite: S.RollP = 0.f; S.ParryP = 0.f; S.bCounters = false; S.bKite = true; break;
		default: break;
		}
		switch (P)
		{
		case EProfile::Expert: S.CueMissP = 0.05f; S.CueReactS = 0.22f; S.CueJitterS = 0.15f; break;
		case EProfile::Average: S.CueMissP = 0.15f; S.CueReactS = 0.4f; S.CueJitterS = 0.35f; break;
		case EProfile::Casual: S.CueMissP = 0.3f; S.CueReactS = 0.5f; S.CueJitterS = 0.45f; break;
		case EProfile::Masher: S.CueWrongP = 0.5f; S.CueReactS = 0.15f; S.CueJitterS = 0.25f; break;
		default: break;
		}
		return S;
	}

	BotSkill::EProfile BotSkill::Parse(const char* Name)
	{
		if (!Name) return EProfile::Default;
		if (!std::strcmp(Name, "expert")) return EProfile::Expert;
		if (!std::strcmp(Name, "casual")) return EProfile::Casual;
		if (!std::strcmp(Name, "masher")) return EProfile::Masher;
		if (!std::strcmp(Name, "idle")) return EProfile::Idle;
		if (!std::strcmp(Name, "average")) return EProfile::Average;
		if (!std::strcmp(Name, "kite")) return EProfile::Kite;
		return EProfile::Default;
	}

	const char* BotSkill::Name(EProfile P)
	{
		switch (P)
		{
		case EProfile::Expert: return "expert";
		case EProfile::Casual: return "casual";
		case EProfile::Masher: return "masher";
		case EProfile::Idle: return "idle";
		case EProfile::Average: return "average";
		case EProfile::Kite: return "kite";
		default: return "default";
		}
	}
}
