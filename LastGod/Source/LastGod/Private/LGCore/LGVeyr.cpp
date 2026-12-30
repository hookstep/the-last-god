// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGVeyr.h"

#include <cmath>

namespace LGCore
{
	const char* VeyrFight::Name(EAttack A)
	{
		switch (A)
		{
		case EAttack::Feint: return "feint";
		case EAttack::FollowUp: return "follow-up";
		case EAttack::Sweep: return "sweep";
		case EAttack::Howl: return "howl";
		default: return "strike";
		}
	}

	VeyrFight::EAttack VeyrFight::Pick(int Phase, int Swing, bool bStandOff, bool bFair)
	{
		if (Swing < 0) Swing = 0;
		if (Phase <= 1) return !bFair && Swing % 3 == 2 ? EAttack::Feint : EAttack::Strike;
		if (Phase == 2)
		{
			if (bStandOff) return EAttack::Sweep;
			static constexpr EAttack Cycle[3] = { EAttack::Strike, EAttack::FollowUp, EAttack::Sweep };
			return bFair && Swing % 3 == 1 ? EAttack::Feint : Cycle[Swing % 3];
		}
		// phase 3: the howl opens it and comes back every fourth swing; a stand-off between draws the sweep
		if (Swing % 4 == 0) return EAttack::Howl;
		if (bStandOff) return EAttack::Sweep;
		static constexpr EAttack Cycle[3] = { EAttack::Strike, EAttack::Sweep, EAttack::FollowUp };
		return Cycle[(Swing % 4) - 1];
	}

	VeyrFight::Tell VeyrFight::TellFor(EAttack A, float StrikeWindup)
	{
		Tell T;
		T.Windup = StrikeWindup;
		switch (A)
		{
		case EAttack::Feint: T.Windup = FeintWindup; break;
		case EAttack::FollowUp: T.bFollowUp = true; break;
		case EAttack::Sweep: T.Windup = SweepWindup; T.bUnblockable = true; T.bRed = true; break;
		case EAttack::Howl: T.Windup = HowlSeconds; T.bUnblockable = true; T.bRed = true; break;
		default: break;
		}
		return T;
	}

	float VeyrFight::FeintGlow(float T)
	{
		if (T <= 0.f) return 0.f;
		// the false peak: up to 1 by FeintFlareAt, down to 0.2 by FeintFlareEnd
		if (T < FeintFlareAt) return T / FeintFlareAt;
		if (T < FeintFlareEnd) return 1.f - 0.8f * (T - FeintFlareAt) / (FeintFlareEnd - FeintFlareAt);
		// the true rise: 0.2 to 1 over the rest of the wind-up
		const float U = (T - FeintFlareEnd) / (FeintWindup - FeintFlareEnd);
		return 0.2f + 0.8f * (U > 1.f ? 1.f : U);
	}

	bool VeyrFight::SweepHits(float DistM, float OffDeg, bool bRolling, float LiftM)
	{
		if (bRolling || LiftM >= 0.6f) return false;
		return DistM <= SweepReachM && std::fabs(OffDeg) <= SweepArcDeg * 0.5f + 20.f;
	}

	const char* VeyrFight::Objective(int Phase)
	{
		switch (Phase)
		{
		case 2: return "Veyr presses. DODGE through the red sweep";
		case 3: return "Veyr howls. DODGE through the wave, then hit his open chest";
		default: return "Defeat Veyr, the Hollow Warden";
		}
	}

	const char* VeyrFight::TurnLine(int Phase)
	{
		return Phase == 3 ? "Enough! I have been cold for twenty-three years. Give me that fire!"
			: "You fight like your father. I know every blow he taught you.";
	}

	int VeyrFight::State::OnHealth(float Fraction)
	{
		const int Want = PhaseFor(Fraction);
		if (Want <= Phase) return 0;
		Phase = Want;
		if (Phase > Reached) Reached = Phase;
		Swings = 0;
		TurnLeft = TurnSeconds;
		return Phase;
	}

	float VeyrFight::ClampDamage(const State& S, float Health, float MaxHealth, float Damage)
	{
		if (Damage <= 0.f || MaxHealth <= 0.f) return 0.f;
		if (S.InTurn()) return 0.f;
		if (S.Phase >= 3) return Damage;
		// the floor this phase cannot be pushed under in one blow: just under the next threshold, so the turn starts
		const float Floor = MaxHealth * (S.Phase == 1 ? Phase2At : Phase3At) - 0.5f;
		if (Health - Damage >= Floor) return Damage;
		const float Room = Health - Floor;
		return Room > 0.f ? Room : 0.f;
	}

	bool VeyrFight::DodgeLit(float BlowIn, Help::EFor F, int Defeats, int Evades)
	{
		if (BlowIn < 0.f || BlowIn > LitWithin || Evades >= LitUntilEvades) return false;
		return F == Help::EFor::Full || (F == Help::EFor::Late && Defeats >= 1);
	}

	void VeyrFight::DodgeWatch::Tick(float BlowIn, bool bRolling, float Health)
	{
		if (BlowIn >= 0.f && BlowIn <= LitWithin)
		{
			if (!bNear) { bNear = true; bRolled = false; HealthWas = Health; }
			bRolled = bRolled || bRolling;
			LastIn = BlowIn;
			return;
		}
		// (LastIn: the last picture before it fell, also at 10 a second; more was left: he was broken off, or time slowed under a
		// perfect dodge and the same blow comes near again)
		if (bNear && bRolled && LastIn <= 0.12f && Health >= HealthWas) ++Evades;
		bNear = false;
	}
}
