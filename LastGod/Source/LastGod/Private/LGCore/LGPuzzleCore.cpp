// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGPuzzleCore.h"
#include "LGCore/LGRuleWord.h"

#include <algorithm>
#include <cstdlib>

namespace LGCore
{
	// ---------------------------------------------------------------- the taut hold
	bool TautHold::InReach(float DistM, float OffDeg)
	{
		return DistM >= 0.f && DistM <= MaxRangeM && OffDeg <= Cone(DistM) && OffDeg >= -Cone(DistM);
	}

	bool TautHold::Hook(float DistM, float OffDeg)
	{
		if (State != EState::Free || !InReach(DistM, OffDeg)) return false;
		State = EState::Taut;
		Held = 0.f;
		return true;
	}

	void TautHold::StickAtHook(float X, float Y)
	{
		PushX = X;
		PushY = Y;
		bOldPush = X * X + Y * Y > StickPush * StickPush;
	}

	bool TautHold::StickLetsGo(float X, float Y)
	{
		const float L2 = X * X + Y * Y;
		if (L2 <= StickPush * StickPush) { bOldPush = false; return false; }
		if (!bOldPush || Held > OldPushSeconds) return true;
		// (still the push he ran up with, wandering a little under the thumb)
		return X * PushX + Y * PushY < TurnedCos * std::sqrt(L2 * (PushX * PushX + PushY * PushY));
	}

	bool TautHold::Heave()
	{
		if (State != EState::Taut) return false;
		++Heaves;
		return true;
	}

	bool TautHold::Fire()
	{
		if (State != EState::Taut) return false;
		if (Held < SettleSeconds)
		{
			State = EState::Free;
			Held = 0.f;
			return false;
		}
		State = EState::Running;
		return true;
	}

	bool TautHold::Release()
	{
		if (State != EState::Taut) return false;
		State = EState::Free;
		Held = 0.f;
		return true;
	}

	float TautHold::CuffHeat() const
	{
		if (State == EState::Free) return 0.f;
		if (State == EState::Running) return 1.f;
		return std::min(1.f, 0.25f + 0.75f * Held / 4.f);
	}

	float TautHold::Shake() const
	{
		if (State != EState::Taut) return 0.f;
		return std::max(0.f, 1.f - Held / SettleSeconds);
	}

	// ---------------------------------------------------------------- the ember along the chain
	bool ChainFire::Tick(float Dt)
	{
		if (T < 0.f || T >= RunSeconds) return false;
		T += std::max(0.f, Dt);
		return T >= RunSeconds;
	}

	float ChainFire::Front() const
	{
		if (T < 0.f) return -1.f;
		const float U = std::min(1.f, T / RunSeconds);
		return bBackward ? 1.f - U : U;
	}

	int ChainFire::LitLinks(int Links) const
	{
		if (T < 0.f || Links <= 0) return 0;
		const float Done = std::min(1.f, T / RunSeconds);
		const int N = static_cast<int>(Done * static_cast<float>(Links) + 1e-4f);
		return std::min(Links, std::max(0, N));
	}

	float ChainFire::Glow(float U) const
	{
		const float F = Front();
		if (F < 0.f) return 0.f;
		// distance behind the front, in the direction the ember has already passed
		const float Behind = bBackward ? U - F : F - U;
		if (Behind < -1e-4f) return 0.f;
		if (HasArrived()) return 1.f;
		return std::max(0.25f, 1.f - Behind / 0.25f * 0.75f);
	}

	// ---------------------------------------------------------------- the hint ladder
	int HintLadder::Due() const
	{
		if (Setting == ESetting::Off || !bClock) return Level;
		int L = Level;
		if (Regrowths >= Level1Regrowths || (bEarly && Clock >= LevelSeconds(1))) L = std::max(L, 1);
		if (Clock >= LevelSeconds(2)) L = std::max(L, 2);
		if (Clock >= LevelSeconds(3) || EmptyHolds >= Level3EmptyHolds) L = std::max(L, 3);
		return L;
	}

	float HintLadder::LevelSeconds(int ForLevel) const
	{
		if (Setting == ESetting::Off) return -1.f;
		if (bEarly) return (ForLevel <= 1 ? EarlyLevel1Seconds : ForLevel == 2 ? EarlyLevel2Seconds : EarlyLevel3Seconds) * Scale();
		return ForLevel <= 1 ? 0.f : (ForLevel == 2 ? Level2Seconds : Level3Seconds) * Scale();
	}

	int HintLadder::Tick(float Dt, bool bActive)
	{
		if (bActive)
		{
			const float Step = std::min(MaxStep, std::max(0.f, Dt));
			Since += Step;
			if (bClock) Clock += Step;
		}
		const int D = Due();
		if (D <= Level) return 0;
		Level = D;
		return Level;
	}

	bool HintLadder::ButtonReady() const
	{
		if (Setting == ESetting::Off || Taps >= ButtonSteps) return false;
		return Taps == 0 || Since - LastTapAt >= ButtonGap;
	}

	int HintLadder::Tap()
	{
		if (!ButtonReady()) return 0;
		LastTapAt = Since;
		return ++Taps;
	}

	void HintLadder::Reset(ESetting S, bool bEarlyClock)
	{
		Setting = S;
		bEarly = bEarlyClock;
		bClock = bEarlyClock;
		Clock = Since = LastTapAt = 0.f;
		Regrowths = EmptyHolds = Level = Taps = 0;
	}

	// ---------------------------------------------------------------- the Bellward Seal
	BellwardSeal::Ways BellwardSeal::WaysFor(Help::EFor F)
	{
		Ways W;
		if (F == Help::EFor::Full) { W.Fires = 2; W.AnyFireS = 25.f; W.SelfLightS = 15.f; W.PressS = 40.f; }
		else if (F == Help::EFor::Late) { W.Fires = 3; W.AnyFireS = 40.f; W.SelfLightS = 25.f; W.PressS = 70.f; }
		return W;
	}

	void BellwardSeal::Arm(HintLadder::ESetting Setting, bool bEarlyHelp, Ways InWay, bool bInKeepsFire)
	{
		Wall = EWall::Closed;
		WallT = 0.f;
		Hold.Reset();
		Fire.Reset();
		Hints.Reset(Setting, bEarlyHelp);
		bArmed = true;
		bSolved = false;
		Seconds = 0.f;
		Burns = WrongTries = 0;
		bKeepsFire = bInKeepsFire;
		bFireWaits = bClimbing = false;
		Way = InWay;
		AtGate = 0.f;
		WallFires = 0;
	}

	void BellwardSeal::Give(Events& E)
	{
		if (!Hold.IsTaut())
		{
			// (no chain: the wall catches where he stands and the fire goes up it)
			E.bClimb = bClimbing = true;
			if (Wall == EWall::Closed)
			{
				Wall = EWall::Burnt;
				WallT = 0.f;
				++Burns;
				E.bBurn = true;
			}
		}
		bFireWaits = false;
		Hold.State = TautHold::EState::Running;
		Fire.Start();
		E.bRun = true;
	}

	BellwardSeal::Events BellwardSeal::OnPress()
	{
		Events E;
		if (!PressDue() || Hold.IsRunning()) return E;
		Give(E);
		E.bByPress = true;
		return E;
	}

		void BurnAim::NearestOnSegment(float Px, float Py, float Ax, float Ay, float Bx, float By, float& Qx, float& Qy)
	{
		const float Dx = Bx - Ax, Dy = By - Ay;
		const float L2 = Dx * Dx + Dy * Dy;
		float T = L2 > 1e-9f ? ((Px - Ax) * Dx + (Py - Ay) * Dy) / L2 : 0.f;
		T = T < 0.f ? 0.f : T > 1.f ? 1.f : T;
		Qx = Ax + Dx * T;
		Qy = Ay + Dy * T;
	}

	bool BurnAim::InReach(float DistM, float OffDeg, float MaxM)
	{
		return DistM >= 0.f && DistM <= MaxM && OffDeg >= 0.f && OffDeg <= ConeDeg;
	}

	bool BurnAim::SoftAim(float DistM, float SignedOffDeg, float& TurnDeg, float MaxM, bool bNoFoe)
	{
		const float Off = SignedOffDeg < 0.f ? -SignedOffDeg : SignedOffDeg;
		if (DistM < 0.f || DistM > MaxM || (Off > SoftAimDeg && !(bNoFoe && DistM <= BesideM))) return false;
		TurnDeg = SignedOffDeg;
		return true;
	}

BellwardSeal::Events BellwardSeal::OnFire(bool bWallInReach)
	{
		Events E;
		if (!bArmed || bSolved || Hold.IsRunning()) return E;
		if (Hold.IsTaut())
		{
			// "PULL, then FIRE" done as fast as a thumb goes: the chain fell off and no word said why. The press is
			// kept and carried out the moment the hold has settled (Tick)
			if (bKeepsFire && !Hold.IsSettled())
			{
				E.bEarly = !bFireWaits;
				bFireWaits = true;
				return E;
			}
			if (Hold.Fire())
			{
				Fire.Start();
				E.bRun = true;
				return E;
			}
			// (too soon after the hook: the hold drops, and the cone of fire still reaches what is in front)
			E.bDropped = true;
			++WrongTries;
			Hints.OnEmptyHold();
		}
		// he who only knows FIRE gets through as well
		if (bWallInReach)
		{
			++WallFires;
			if (Way.Any() && (WallFires >= Way.Fires || AtGate >= Way.AnyFireS))
			{
				Give(E);
				E.bByFire = true;
				return E;
			}
		}
		if (Wall == EWall::Closed && bWallInReach)
		{
			Wall = EWall::Burnt;
			WallT = 0.f;
			++Burns;
			++WrongTries;
			E.bBurn = true;
		}
		return E;
	}

	BellwardSeal::Events BellwardSeal::OnPull(float DistM, float OffDeg)
	{
		Events E;
		if (!bArmed || bSolved || Hold.IsRunning()) return E;
		if (Hold.IsTaut())
		{
			if (Hold.Heave()) { E.bHeave = true; ++WrongTries; }
			return E;
		}
		E.bTaut = Hold.Hook(DistM, OffDeg);
		if (E.bTaut) bFireWaits = false;
		return E;
	}

	BellwardSeal::Events BellwardSeal::OnLetGo()
	{
		Events E;
		if (!bArmed || bSolved) return E;
		bFireWaits = false;
		if (Hold.Release())
		{
			E.bDropped = true;
			Hints.OnEmptyHold();
		}
		return E;
	}

	BellwardSeal::Events BellwardSeal::Tick(float Dt, bool bActive, bool bAtGate)
	{
		Events E;
		if (!bArmed || bSolved) return E;
		const float Step = std::max(0.f, Dt);
		if (bActive) Seconds += std::min(HintLadder::MaxStep, Step);
		if (bActive && bAtGate) AtGate += std::min(HintLadder::MaxStep, Step);
		const bool bWasSettled = Hold.IsSettled();
		Hold.Tick(Step);
		E.bSettled = !bWasSettled && Hold.IsSettled();
		if (Hold.IsSettled() && bFireWaits) Give(E);
		else if (Hold.IsTaut() && Way.SelfLightS > 0.f && AtGate >= Way.SelfLightS && Hold.Held >= HeldS)
		{
			Give(E);
			E.bByChain = true;
		}
		// (nothing grows back under a fire that climbs)
		if (!bClimbing && (Wall == EWall::Burnt || Wall == EWall::Regrowing))
		{
			WallT += Step;
			if (Wall == EWall::Burnt && WallT >= OpenLook)
			{
				Wall = EWall::Regrowing;
				WallT = 0.f;
				Hints.OnRegrowth();
				E.bRegrow = true;
				E.bFirstRegrow = Hints.Regrowths == 1;
			}
			else if (Wall == EWall::Regrowing && WallT >= RegrowSeconds)
			{
				Wall = EWall::Closed;
				WallT = 0.f;
				E.bClosed = true;
			}
		}
		if (Hold.IsRunning() && Fire.Tick(Step))
		{
			bSolved = true;
			Wall = EWall::Gone;
			Hold.Reset();
			E.bSolved = true;
			return E;
		}
		// (where the gate helps, the hints count play at the gate only: they were spoken and spent in Mahadev's court)
		E.Level = Hints.Tick(Step, bActive && (!Way.Any() || bAtGate));
		return E;
	}

	void BellwardSeal::ForceSolve()
	{
		bArmed = true;
		bSolved = true;
		bFireWaits = bClimbing = false;
		Wall = EWall::Gone;
		Hold.Reset();
		Fire.T = ChainFire::RunSeconds;
	}

	// ---------------------------------------------------------------- the save's puzzle fields
	int PuzzleSave::ChapterOf(const std::string& Id)
	{
		// (part numbers: the save's Chapter 1..10)
		if (Id == Bellward) return 1;
		if (Id == FireIce) return 2;
		if (Id == Knots || Id == Relay) return 3;
		if (Id.compare(0, 5, "ch13.") == 0) return 13; // (who goes home, LGCore/LGCoast.h: no puzzle, only kept with them)
		return 0;
	}

	std::string PuzzleSave::Encode(const PuzzleRecord& R)
	{
		return R.Id + "|" + std::to_string(std::max(0, R.Seconds)) + "|" + std::to_string(std::max(0, R.Level)) + "|" + std::to_string(std::max(0, R.Taps));
	}

	bool PuzzleSave::Decode(const std::string& S, PuzzleRecord& Out)
	{
		std::vector<std::string> Parts;
		size_t From = 0;
		while (true)
		{
			const size_t Bar = S.find('|', From);
			Parts.push_back(S.substr(From, Bar == std::string::npos ? std::string::npos : Bar - From));
			if (Bar == std::string::npos) break;
			From = Bar + 1;
		}
		if (Parts.size() != 4 || Parts[0].empty()) return false;
		int Nums[3] = { 0, 0, 0 };
		for (int I = 0; I < 3; ++I)
		{
			const std::string& P = Parts[static_cast<size_t>(I) + 1];
			if (P.empty() || P.size() > 9 || P.find_first_not_of("0123456789") != std::string::npos) return false;
			Nums[I] = std::atoi(P.c_str());
		}
		Out.Id = Parts[0];
		Out.Seconds = Nums[0];
		Out.Level = Nums[1];
		Out.Taps = Nums[2];
		return true;
	}

	std::vector<std::string> PuzzleSave::SolvedOnLoad(int StoredVersion, const std::vector<std::string>& Solved)
	{
		std::vector<std::string> Out;
		if (StoredVersion < Version) return Out;
		// (the ids are small letters; a save that got one in another spelling from a packaged game keeps its puzzle)
		for (const std::string& As : Solved)
			if (const std::string Id = RuleWord(As); ChapterOf(Id) > 0 && !IsSolved(Out, Id)) Out.push_back(Id);
		return Out;
	}

	bool PuzzleSave::IsSolved(const std::vector<std::string>& Solved, const std::string& Id)
	{
		return std::find(Solved.begin(), Solved.end(), Id) != Solved.end();
	}

	void PuzzleSave::MarkSolved(std::vector<std::string>& Solved, const std::string& Id)
	{
		if (!Id.empty() && !IsSolved(Solved, Id)) Solved.push_back(Id);
	}

	void PuzzleSave::Log(std::vector<std::string>& Lines, const PuzzleRecord& R)
	{
		if (R.Id.empty()) return;
		for (std::string& L : Lines)
		{
			PuzzleRecord Old;
			if (!Decode(L, Old) || !SameWord(Old.Id, R.Id.c_str())) continue;
			const bool bBetter = (R.Unaided() && !Old.Unaided()) || (R.Unaided() == Old.Unaided() && R.Seconds < Old.Seconds);
			if (bBetter) L = Encode(R);
			return;
		}
		Lines.push_back(Encode(R));
	}

	void PuzzleSave::OnCheckpoint(std::vector<std::string>& Solved, int Chapter, const std::string& Checkpoint)
	{
		// (Chapter I's arrival; 1.0.31: the gorge's first beat, which a replay of part II passes after its dawn,
		// and the Cinderwood's)
		const bool bFirst = (Chapter == 1 && Checkpoint == "arrival") || (Chapter == 2 && Checkpoint == "rim") || (Chapter == 3 && Checkpoint == "snowline") || (Chapter == 13 && Checkpoint == "last");
		if (!bFirst) return;
		Solved.erase(std::remove_if(Solved.begin(), Solved.end(), [Chapter](const std::string& Id) { return ChapterOf(Id) == Chapter; }), Solved.end());
	}

	// ---------------------------------------------------------------- the timed hint ladder
	void TimedHints::Reset(HintLadder::ESetting S, float Level1Seconds)
	{
		Setting = S;
		L1 = Level1Seconds;
		L2 = Level1Seconds * 2.f;
		L3 = Level1Seconds * 3.3f;
		bClock = false;
		Clock = LastTapAt = 0.f;
		Level = Taps = 0;
	}

	int TimedHints::Due() const
	{
		if (Setting == HintLadder::ESetting::Off || !bClock) return Level;
		const float K = Scale();
		int Want = Clock >= L3 * K ? 3 : Clock >= L2 * K ? 2 : Clock >= L1 * K ? 1 : 0;
		return Want > Level ? Want : Level;
	}

	int TimedHints::Tick(float Dt, bool bActive)
	{
		if (!bClock || !bActive || Dt <= 0.f) return 0;
		Clock += Dt > HintLadder::MaxStep ? HintLadder::MaxStep : Dt;
		const int Want = Due();
		if (Want <= Level) return 0;
		Level = Want;
		return Level;
	}

	bool TimedHints::ButtonReady() const
	{
		if (!ButtonShown() || Taps >= ButtonSteps) return false;
		return Taps == 0 || Clock - LastTapAt >= Gap;
	}

	int TimedHints::Tap()
	{
		if (!ButtonReady()) return 0;
		bClock = true;
		LastTapAt = Clock;
		return ++Taps;
	}

	// ---------------------------------------------------------------- P2 · Fire Makes Ice
	void FireIce::Arm(HintLadder::ESetting S)
	{
		Bridge = EBridge::None;
		T = Seconds = 0.f;
		bArmed = true;
		bSolved = false;
		Pours = Misses = 0;
		Hints.Reset(S, HintL1);
		Hints.Start();
	}

	FireIce::Events FireIce::OnFire(bool bFallInReach)
	{
		Events E;
		if (!bArmed || bSolved) return E;
		if (!bFallInReach) { ++Misses; E.bMiss = true; return E; }
		// a fall poured again while the bridge stands tops it up (its hold starts over); while it forms nothing changes
		if (Bridge == EBridge::Forming) return E;
		++Pours;
		E.bPour = true;
		if (Bridge == EBridge::Solid) { T = 0.f; return E; }
		Bridge = EBridge::Forming;
		T = 0.f;
		return E;
	}

	FireIce::Events FireIce::OnReachedFar()
	{
		Events E;
		if (!bArmed || bSolved) return E;
		bSolved = true;
		E.bSolved = true;
		return E;
	}

	FireIce::Events FireIce::Tick(float Dt, bool bActive, bool bArinOnBridge)
	{
		Events E;
		if (!bArmed || Dt <= 0.f) return E;
		if (!bSolved && bActive) Seconds += Dt;
		if (!bSolved) E.Level = Hints.Tick(Dt, bActive);
		switch (Bridge)
		{
		case EBridge::Forming:
			T += Dt;
			if (T >= FormSeconds) { Bridge = EBridge::Solid; T = 0.f; E.bFormed = true; }
			break;
		case EBridge::Solid:
			// (never under Arin's feet, and never once he is over: the far side's checkpoint does not need it)
			if (bArinOnBridge || bSolved) break;
			T += Dt;
			if (T >= HoldSeconds) { Bridge = EBridge::Melting; T = 0.f; E.bMelt = true; }
			break;
		case EBridge::Melting:
			T += Dt;
			if (T >= MeltSeconds) { Bridge = EBridge::None; T = 0.f; E.bGone = true; }
			break;
		default:
			break;
		}
		return E;
	}

	float FireIce::Grown() const
	{
		switch (Bridge)
		{
		case EBridge::Forming: return T >= FormSeconds ? 1.f : T / FormSeconds;
		case EBridge::Solid: return 1.f;
		case EBridge::Melting: return T >= MeltSeconds ? 0.f : 1.f - T / MeltSeconds;
		default: return 0.f;
		}
	}

	// ---------------------------------------------------------------- P3 · The Three Knots
	void ThreeKnots::Arm(HintLadder::ESetting S)
	{
		for (int I = 0; I < Count; ++I) { Dead[I] = false; DeadLeft[I] = 0.f; }
		bFailShown = bTrunkMoved = bSolved = false;
		bArmed = true;
		Seconds = 0.f;
		Burns = WallTries = 0;
		Hints.Reset(S, HintL1);
		Hints.Start();
	}

	int ThreeKnots::Alive() const
	{
		int N = 0;
		for (int I = 0; I < Count; ++I) N += Dead[I] ? 0 : 1;
		return N;
	}

	ThreeKnots::Events ThreeKnots::OnFire(int KnotsInReach, bool bWallInReach, bool bHeartInReach)
	{
		Events E;
		if (!bArmed || bSolved) return E;
		if (bTrunkMoved && bHeartInReach)
		{
			bSolved = true;
			for (int I = 0; I < Count; ++I) { Dead[I] = true; DeadLeft[I] = 0.f; }
			E.bSolved = true;
			return E;
		}
		for (int I = 0; I < Count; ++I)
		{
			if (!(KnotsInReach & (1 << I)) || Dead[I]) continue;
			Dead[I] = true;
			// the first knot ever burned stays dead long enough to see what brings it back; then 1 s
			DeadLeft[I] = bFailShown || Burns > 0 ? Regrow : FirstDead;
			++Burns;
			E.Burned |= 1 << I;
		}
		if (E.Burned) return E;
		if (bWallInReach) { ++WallTries; E.bWall = true; return E; }
		E.bMiss = true;
		return E;
	}

	ThreeKnots::Events ThreeKnots::OnPullTrunk()
	{
		Events E;
		if (!bArmed || bSolved || bTrunkMoved) return E;
		bTrunkMoved = true;
		E.bTrunk = true;
		return E;
	}

	ThreeKnots::Events ThreeKnots::Tick(float Dt, bool bActive)
	{
		Events E;
		if (!bArmed || bSolved || Dt <= 0.f) return E;
		if (bActive) Seconds += Dt;
		E.Level = Hints.Tick(Dt, bActive);
		for (int I = 0; I < Count; ++I)
		{
			if (!Dead[I]) continue;
			DeadLeft[I] -= Dt;
			if (DeadLeft[I] > 0.f) continue;
			// the heart lives: the sap runs out from under the trunk and the knot grows back
			Dead[I] = false;
			DeadLeft[I] = 0.f;
			E.Regrew |= 1 << I;
			if (!bFailShown) { bFailShown = true; E.bFirstFail = true; }
		}
		return E;
	}

	// ---------------------------------------------------------------- P4 · The Relay Stair
	void RelayStair::Arm(HintLadder::ESetting S)
	{
		bBrazierLit = bLogLit = bLogMoving = bLogPlaced = bSolved = false;
		bArmed = true;
		RunT = CrossT = -1.f;
		Seconds = 0.f;
		Misses = 0;
		Hints.Reset(S, HintL1);
		Hints.Start();
	}

	RelayStair::Events RelayStair::OnFire(bool bBrazierInReach, bool bLogInReach, bool bLampFaced)
	{
		Events E;
		if (!bArmed || bSolved) return E;
		if (bLogInReach && !bLogLit && !bLogMoving) { bLogLit = true; E.bLogLit = true; }
		if (bBrazierInReach && !bBrazierLit) { bBrazierLit = true; RunT = 0.f; E.bBrazier = true; }
		if (!E.bLogLit && !E.bBrazier) { ++Misses; E.bMiss = true; (void)bLampFaced; }
		return E;
	}

	RelayStair::Events RelayStair::OnPullLog()
	{
		Events E;
		if (!bArmed || bSolved || bLogPlaced || bLogMoving) return E;
		bLogMoving = true;
		E.bLogMoving = true;
		return E;
	}

	RelayStair::Events RelayStair::OnLogPlaced()
	{
		Events E;
		if (!bArmed || bSolved || bLogPlaced) return E;
		bLogMoving = false;
		bLogPlaced = true;
		E.bLogPlaced = true;
		return E;
	}

	RelayStair::Events RelayStair::Tick(float Dt, bool bActive)
	{
		Events E;
		if (!bArmed || bSolved || Dt <= 0.f) return E;
		if (bActive) Seconds += Dt;
		E.Level = Hints.Tick(Dt, bActive);
		if (RunT >= 0.f && RunT < RunSeconds)
		{
			RunT += Dt;
			if (RunT >= RunSeconds) { RunT = RunSeconds; E.bReachedGap = true; }
		}
		// an unlit log in the cradle catches from the guttering runner
		if (bLogPlaced && !bLogLit && AtGap()) { bLogLit = true; E.bLogLit = true; }
		if (bLogPlaced && bLogLit && CrossT < 0.f) { CrossT = 0.f; E.bCross = true; }
		if (CrossT >= 0.f)
		{
			CrossT += Dt;
			if (CrossT >= CrossSeconds) { bSolved = true; E.bSolved = true; }
		}
		return E;
	}

	// ---------------------------------------------------------------- secrets and the card's counts
	std::vector<std::string> Secrets::OnLoad(const std::vector<std::string>& Stored)
	{
		std::vector<std::string> Out;
		for (const std::string& As : Stored)
			if (const std::string Id = RuleWord(As); Known(Id) && std::find(Out.begin(), Out.end(), Id) == Out.end()) Out.push_back(Id);
		return Out;
	}

	int Secrets::StarPoints(const std::vector<std::string>& Found)
	{
		int N = 0;
		for (const std::string& Id : OnLoad(Found)) N += IsStarPoint(Id) ? 1 : 0;
		return N;
	}

	std::string Secrets::FoundToast(const std::string& Id, const std::vector<std::string>& FoundIncludingIt)
	{
		if (IsStarPoint(Id)) return "A star point \xC2\xB7 " + std::to_string(StarPoints(FoundIncludingIt)) + " of " + std::to_string(StarPointsInBook);
		if (Id == Bell) return "Secret found \xC2\xB7 The Drowned Bell";
		return "Secret found";
	}

	bool SecretRing::OnFire()
	{
		if (bFound || !Hold.IsSettled()) { Hold.Release(); return false; }
		Hold.Fire();
		Fire.Start();
		return true;
	}

	bool SecretRing::Tick(float Dt)
	{
		Hold.Tick(Dt);
		if (!Fire.Tick(Dt)) return false;
		bFound = true;
		Hold.Reset();
		return true;
	}

	std::vector<std::string> PuzzleTally::PuzzlesOf(int BookChapter)
	{
		if (BookChapter == 1) return { PuzzleSave::Bellward, PuzzleSave::FireIce, PuzzleSave::Knots, PuzzleSave::Relay };
		return {};
	}

	std::vector<std::string> PuzzleTally::SecretsOf(int BookChapter)
	{
		if (BookChapter == 1) return { Secrets::Star2, Secrets::Bell, Secrets::Star3 };
		return {};
	}

	int PuzzleTally::Count(const std::vector<std::string>& Of, const std::vector<std::string>& Have)
	{
		int N = 0;
		for (const std::string& Id : Of) N += std::find(Have.begin(), Have.end(), Id) != Have.end() ? 1 : 0;
		return N;
	}

	std::string PuzzleTally::CardLine(int BookChapter, const std::vector<std::string>& Solved, const std::vector<std::string>& Found)
	{
		const std::vector<std::string> P = PuzzlesOf(BookChapter), S = SecretsOf(BookChapter);
		if (P.empty()) return std::string();
		return "Puzzles " + std::to_string(Count(P, Solved)) + "/" + std::to_string(P.size()) + " \xC2\xB7 Secrets " + std::to_string(Count(S, Found)) + "/" + std::to_string(S.size());
	}
}
