// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGAutoplay.h"
#include <algorithm>
#include <cmath>

namespace LGCore
{
namespace Auto
{
	const char* CancelName(ECancel C)
	{
		switch (C)
		{
		case ECancel::Stick: return "stick";
		case ECancel::Dodge: return "dodge";
		case ECancel::Scene: return "scene";
		case ECancel::Interact: return "interact";
		case ECancel::Toggle: return "toggle";
		case ECancel::Ledge: return "ledge";
		case ECancel::Wall: return "wall";
		case ECancel::Kill: return "kill volume";
		case ECancel::Menu: return "menu";
		case ECancel::Disabled: return "setting off";
		case ECancel::Died: return "died";
		case ECancel::Gesture: return "tap";
		case ECancel::TurnedAway: return "turned away";
		case ECancel::NoFoes: return "no foes near";
		default: return "none";
		}
	}

	void AutoRun::Tick(double T, bool bFinger, float Push, float AngleFromUp, bool bEnabled)
	{
		Now = T;
		if (!bEnabled)
		{
			if (S != ERunState::Idle) Cancel(ECancel::Disabled);
			HeldSince = -1.0;
			return;
		}
		const bool bAtTop = bFinger && Push >= RunPushMin && AngleFromUp <= RunConeDeg;
		if (S == ERunState::Running) return; // a finger on the stick is the caller's Cancel(Stick), not this
		if (bAtTop)
		{
			if (HeldSince < 0.0) HeldSince = T;
			if (S == ERunState::Idle && T - HeldSince >= RunHoldSeconds) { S = ERunState::Armed; ++NLocks; }
		}
		else
		{
			// let go while armed: it runs on; slid off the top before the lock: nothing
			if (S == ERunState::Armed && !bFinger) { S = ERunState::Running; HeldSince = -1.0; return; }
			if (S == ERunState::Armed && bFinger) { S = ERunState::Idle; HeldSince = -1.0; Last = ECancel::None; return; }
			HeldSince = -1.0;
		}
	}

	void AutoRun::Toggle(bool bEnabled)
	{
		if (S != ERunState::Idle) { Cancel(ECancel::Toggle); return; }
		if (!bEnabled) return;
		S = ERunState::Running;
		++NLocks;
		HeldSince = -1.0;
	}

	void AutoRun::Cancel(ECancel Why)
	{
		if (S == ERunState::Idle) return;
		S = ERunState::Idle;
		HeldSince = -1.0;
		Last = Why;
		++NCancels;
	}

	float AutoRun::Charge(double T) const
	{
		if (HeldSince < 0.0) return 0.f;
		return static_cast<float>(std::min(1.0, std::max(0.0, (T - HeldSince) / RunHoldSeconds)));
	}

	bool RunProgress::Tick(double T, float X, float Y, float SpeedCmS, float RunSpeedCmS, bool bLocked)
	{
		if (!bArmed)
		{
			if (T - StartedAt >= GraceSeconds && RunSpeedCmS > 0.f && SpeedCmS >= RunSpeedCmS * ArmSpeedShare)
			{
				bArmed = true;
				WindowAt = T;
				MarkX = X;
				MarkY = Y;
				return false;
			}
			return T - StartedAt >= NeverStartedSeconds && !bLocked; // never got going
		}
		if (bLocked) { WindowAt = T; MarkX = X; MarkY = Y; return false; }
		if (T - WindowAt < WindowSeconds) return false;
		const float Dx = X - MarkX, Dy = Y - MarkY;
		const bool bStuck = Dx * Dx + Dy * Dy < MinMoveCm * MinMoveCm;
		WindowAt = T;
		MarkX = X;
		MarkY = Y;
		return bStuck;
	}

	ECancel RunStop(bool bGround, float DropCmBelowFeet, bool bWall, bool bKill)
	{
		if (bKill) return ECancel::Kill;
		if (bWall) return ECancel::Wall;
		if (!bGround || DropCmBelowFeet > DropCm) return ECancel::Ledge;
		return ECancel::None;
	}

	bool IsLockSwipe(float TravelUp, float TravelSide, double Age)
	{
		return TravelUp >= SwipeUpMin && std::fabs(TravelSide) <= TravelUp * 0.8f && Age <= 1.5;
	}

	void AutoAttack::Lock(bool bEnabled)
	{
		if (!bEnabled || bOn) return;
		bOn = true;
		LastSwing = -9.0;
		++NLocks;
	}

	void AutoAttack::Stop(ECancel Why)
	{
		if (!bOn) return;
		bOn = false;
		Last = Why;
	}

	AttackOut AutoAttack::Tick(double T, const AttackIn& In)
	{
		AttackOut Out;
		if (!bOn) return Out;
		if (In.bDead) { Stop(ECancel::Died); Out.Stop = ECancel::Died; return Out; }
		if (In.bScene) { Stop(ECancel::Scene); Out.Stop = ECancel::Scene; return Out; }
		if (In.bMenu) { Stop(ECancel::Menu); Out.Stop = ECancel::Menu; return Out; }
		if (In.StickAwayDeg != 999.f && In.StickAwayDeg > TurnAwayDeg) { Stop(ECancel::TurnedAway); Out.Stop = ECancel::TurnedAway; return Out; }
		if (!In.bTargetAlive)
		{
			if (In.NearestFoeM > OtherFoeM) { Stop(ECancel::NoFoes); Out.Stop = ECancel::NoFoes; }
			return Out; // another foe is near: wait for the soft lock to pick him
		}
		if (In.TargetM <= ReachM && T - LastSwing >= CadenceSeconds)
		{
			LastSwing = T;
			++NSwings;
			Out.bSwing = true;
		}
		return Out;
	}

	bool LootWants(bool bEnabled, float DistM, bool bOpened, bool bGrounded, bool bBusy, float NearestFoeM)
	{
		return bEnabled && !bOpened && bGrounded && !bBusy && DistM <= LootM && NearestFoeM > LootFoeM;
	}

	int NextTarget(const Cand* Foes, int N, int DeadId)
	{
		int Best = -1;
		float BestM = NextTargetM + 1.f;
		for (int I = 0; I < N; ++I)
			if (Foes[I].bAlive && Foes[I].Id != DeadId && Foes[I].DistM <= NextTargetM && Foes[I].DistM < BestM) { BestM = Foes[I].DistM; Best = Foes[I].Id; }
		return Best;
	}

	bool DodgeAssist(const DodgeIn& In)
	{
		return In.bEnabled && In.bStory && !In.bBusy && In.bFoeFacesMe && In.FoeM <= DodgeRangeM && In.WindupLeftS >= DodgeWindowMin && In.WindupLeftS <= DodgeWindowMax && In.SinceLast >= DodgeCooldown;
	}

	bool AutoInteract::Tick(double T, bool bEnabled, bool bPromptUp, bool bStill, bool bBusy)
	{
		if (!bEnabled || !bPromptUp || bBusy) { Since = -1.0; bDone = bPromptUp ? bDone : false; return false; }
		if (!bStill) { Since = -1.0; return false; }
		if (bDone) return false;
		if (Since < 0.0) Since = T;
		if (T - Since >= InteractHoldSeconds) { bDone = true; ++N; return true; }
		return false;
	}

	Spot ToggleSpot(float W, float H, bool bMirror)
	{
		// above the floating stick's resting place, in its zone (the left 45% of the width, lower 62% starts at 0.38 H): the
		// stick rests lower, so the button sits just over the zone's top edge, 150 units in from the screen's edge
		Spot S{ 150.f, H * 0.38f - 100.f, ToggleDiameter };
		if (bMirror) S.X = W - S.X;
		return S;
	}
}
}
