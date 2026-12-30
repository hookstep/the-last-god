// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGComboCore.h"
#include "LGCore/LGMovePath.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace LGCore
{
	// ---- InputBuffer ----
	void InputBuffer::Expire(double Now)
	{
		Items.erase(std::remove_if(Items.begin(), Items.end(), [&](const Item& I) { return Now - I.Time > Life; }), Items.end());
	}

	const InputBuffer::Item* InputBuffer::Find(double Now, bool bAttacks, bool bJump)
	{
		Expire(Now);
		for (const Item& I : Items)
		{
			const bool bAttack = I.Button != EButton::Jump;
			if ((bAttack && bAttacks) || (!bAttack && bJump)) return &I;
		}
		return nullptr;
	}

	void InputBuffer::Remove(int ItemSerial)
	{
		Items.erase(std::remove_if(Items.begin(), Items.end(), [&](const Item& I) { return I.Serial == ItemSerial; }), Items.end());
	}

	// ---- rules ----
	PressResult ResolvePress(const MoveSpec& Frame, double T, EButton Button, const MoveTable& Table, EWeapon Weapon, bool bAir)
	{
		const std::string& Next = Frame.Next(Button);
		if (!Next.empty())
		{
			if (T < Frame.ChainOpen) return PressResult{ EPressAction::Wait, {} };
			return PressResult{ T >= Frame.ChainAt ? EPressAction::Chain : EPressAction::Queue, Next };
		}
		// no follow-up for this input: it starts that input's root move once the current one has nearly finished
		if (T >= Frame.Total - 0.1) return PressResult{ EPressAction::Root, Table.RootMove(Button, Weapon, bAir) };
		return PressResult{ EPressAction::Wait, {} };
	}

	std::string HoldConversion(const MoveSpec& Frame, double T, double HeldL, double HeldH, const Tuning& K)
	{
		if (!Frame.HoldL.empty() && HeldL >= K.HoldL && T >= Frame.Startup + Frame.Active) return Frame.HoldL;
		// a held heavy converts to the launcher only while it is still winding up (it converted at any time,
		// so a normal held press during the string launched and leapt)
		if (!Frame.HoldH.empty() && HeldH >= K.HoldH && T < Frame.Startup + 0.03) return Frame.HoldH;
		return {};
	}

	bool CanCancel(const MoveSpec& Frame, double T, ECancel Kind)
	{
		const double At = Kind == ECancel::Dodge ? Frame.CancelDodge : Kind == ECancel::Jump ? Frame.CancelJump : Frame.CancelBlock;
		return T >= At;
	}

	bool DoubleTap::Press(int Dir, double Time)
	{
		if (Dir < 0 || Dir >= 8) return false;
		const bool bHit = Last[Dir] > -1e8 && Time - Last[Dir] <= Window;
		Last[Dir] = bHit ? -1e9 : Time;
		return bHit;
	}

	int ComboCounter::Hit(double Time)
	{
		Count = Time - Last <= Window ? Count + 1 : 1;
		Last = Time;
		Best = std::max(Best, Count);
		return Count;
	}

	int ComboCounter::Update(double Time)
	{
		if (Count && Time - Last > Window) Count = 0;
		return Count;
	}

	// ---- ComboMachine ----
	bool ComboMachine::Press(EButton Button)
	{
		if (Button == EButton::Jump) return false;
		Held[Button == EButton::Light ? 0 : 1] = 0;
		Buffer.Push(Button, Elapsed);
		return ServeBuffer();
	}

	void ComboMachine::Release(EButton Button)
	{
		if (Button != EButton::Jump) Held[Button == EButton::Light ? 0 : 1] = -1;
	}

	void ComboMachine::Tick(double Dt)
	{
		Elapsed += Dt;
		for (double& H : Held) if (H >= 0) H += Dt;
		HoldStep();
		ServeBuffer();
		if (Current.Move >= 0) Advance(Dt);
	}

	bool ComboMachine::ServeBuffer()
	{
		if (!bFree || !Table) return false;
		if (Current.Move >= 0)
		{
			const MoveSpec& F = Table->At(Current.Move);
			// the first live press that does something now (a stray press that has to wait no longer blocks
			// a valid one behind it)
			if (Current.Queued < 0)
				for (const InputBuffer::Item& Item : Buffer.Attacks(Elapsed))
				{
					const PressResult R = ResolvePress(F, Current.Time, Item.Button, *Table, Weapon, !bGrounded);
					const int Button = Item.Button == EButton::Light ? 0 : 1;
					if (R.Action == EPressAction::Queue || R.Action == EPressAction::Chain)
					{
						Current.Queued = Button;
						Buffer.Remove(Item.Serial);
						break;
					}
					if (R.Action == EPressAction::Root)
					{
						Buffer.Remove(Item.Serial);
						return ChainInto(R.Id, Button);
					}
				}
			if (Current.Queued >= 0 && Current.Time >= F.ChainAt)
			{
				const int Q = Current.Queued;
				return ChainInto(F.Next(Q == 0 ? EButton::Light : EButton::Heavy), Q);
			}
			return false;
		}
		const InputBuffer::Item* Item = Buffer.Find(Elapsed, true);
		if (!Item) return false;
		const EButton B = Item->Button;
		Buffer.Remove(Item->Serial);
		std::string Root = Table->RootMove(B, Weapon, !bGrounded);
		if (bAirSolo && !bGrounded && B == EButton::Light && Weapon == EWeapon::Tethers && Table->Find("AJ") && !IsLocked("AJ")) Root = "AJ";
		return ChainInto(Root, B == EButton::Light ? 0 : 1);
	}

	bool ComboMachine::ChainInto(const std::string& Id, int Button)
	{
		const MoveSpec* M = Id.empty() ? nullptr : Table->Find(Id);
		if (!M || IsLocked(Id)) return false;
		// (spec F6): a follow-up that cannot start in this state (a ground move queued from the air) waits, queued,
		// instead of ending the current move for nothing (Kindling Dive's L / H carry on once it lands)
		if (!M->bLegacy && M->bAir == bGrounded) return false;
		// at most six air lights per airtime (a Skyhook resets it)
		if (!bGrounded && M->bAir && Button == 0 && AirLights >= K.MaxAirLights) return false;
		// a buffered heavy counts its hold from the move it starts, not from the press
		if (Button == 1 && Held[1] >= 0) Held[1] = 0;
		if (Current.Move >= 0) End(true);
		return StartMove(Id);
	}

	bool ComboMachine::StartMove(const std::string& Id, double Keep)
	{
		const int Index = Table ? Table->IndexOf(Id) : -1;
		if (Index < 0 || IsLocked(Id)) return false;
		const MoveSpec& M = Table->At(Index);
		if (!M.bLegacy && M.Weapon != Weapon) return false;
		if (!M.bLegacy && M.bAir == bGrounded) return false;
		if (M.bLegacy && !bGrounded) return false;
		if (Keep == 0 && Stamina < M.Cost)
		{
			if (Host) Host->OnTired(M);
			return false;
		}
		if (Keep == 0) Stamina -= M.Cost;
		if (Current.Move >= 0) End(true);
		Current = Active{};
		Current.Move = Index;
		Current.Time = Keep;
		Current.Started = Elapsed - Keep;
		if (M.bAir && M.Input.rfind("air L", 0) == 0) ++AirLights;
		if (Host) Host->OnMoveStarted(M, Keep);
		return true;
	}

	void ComboMachine::HoldStep()
	{
		if (Current.Move < 0 || Current.bConverted) return;
		const MoveSpec& F = Table->At(Current.Move);
		const std::string Id = HoldConversion(F, Current.Time, Held[0], Held[1], K);
		if (Id.empty() || !bGrounded || IsLocked(Id)) return;
		const MoveSpec* To = Table->Find(Id);
		if (!To || (To->Weapon != Weapon && !To->bLegacy)) return;
		Current.bConverted = true;
		const double Keep = Id == F.HoldH ? Current.Time : 0; // the launcher keeps the heavy's shared wind-up
		const double Spent = Stamina;
		End(true);
		if (!StartMove(Id, Keep) && Keep != 0) Stamina = Spent;
	}

	void ComboMachine::Advance(double Dt)
	{
		const MoveSpec& M = Table->At(Current.Move);
		const double T0 = Current.Time;
		Current.Time += Dt;
		const double T = Current.Time;
		MoveState& St = Current.State;

		if (M.bLegacy)
		{
			// the father's v0.9 string: an arc sweep round each contact, one pass per contact
			for (int K3 = 1; K3 <= 3; ++K3)
			{
				const double Tb = T0 + Dt * K3 / 3;
				for (size_t C = 0; C < M.ContactTimes.size(); ++C)
				{
					if (std::fabs(Tb - M.ContactTimes[C]) > 0.06) continue;
					Vec3 Head;
					const double Tp = M.Startup + M.Active * Clamp01((Tb - M.ContactTimes[C] + 0.06) / 0.12);
					if (Host && HeadAt(M, 0, Tp, nullptr, Head)) Host->OnSweep(M, 0, static_cast<int>(C), Head, Tb);
				}
			}
			if (T >= M.Total) End(false);
			return;
		}

		if (M.bLoop && !St.bReleased)
		{
			// the Cyclone spins while L is held (stamina drains); release, an empty bar or its max time wind it down
			Stamina = std::max(0.0, Stamina - M.Drain * Dt);
			if ((Held[0] < 0 && T >= M.Startup) || Stamina <= 0 || T >= M.Startup + M.Active)
			{
				St.bReleased = true;
				St.ReleasedAt = T;
				St.Turn0 = SpinAngle(M, T);
				St.EndTurn = std::ceil(St.Turn0 / 360 + 0.25) * 360;
			}
		}

		const double Inf = std::numeric_limits<double>::infinity();
		const double ActiveEnd = St.bReleased ? St.ReleasedAt : M.Plunge > 0 ? (St.bLanded ? St.LandT : Inf) : M.Startup + M.Active;
		for (int K3 = 1; K3 <= 3 && Current.Move >= 0; ++K3)
		{
			const double Tb = T0 + Dt * K3 / 3;
			if (Tb < M.Startup || Tb > ActiveEnd) continue;
			for (int I = 0; I < static_cast<int>(M.Heads.size()); ++I)
			{
				Vec3 Head;
				if (!HeadAt(M, I, Tb, &St, Head)) continue;
				if (M.bCrack && Head.Y <= 0.1 && I < 2 && !Current.bCracked[I] && M.Plunge <= 0)
				{
					Current.bCracked[I] = true;
					if (Host) Host->OnCrack(M, I, Head);
				}
				if (Host) Host->OnSweep(M, I, PassOf(M, I, Tb, &St), Head, Tb);
			}
		}
		if (Current.Move < 0) return;

		if (M.Area.Valid() && !Current.bAreaFired && (M.Area.At == AreaSpec::AtLand ? St.bLanded : T >= M.Area.At))
		{
			Current.bAreaFired = true;
			if (Host) Host->OnArea(M, M.Area);
		}

		// launchers: H still held when the blow lands and Arin leaps after his foe as the window closes
		if (M.bFollow && Current.bConnected && Current.HeldAtContact < 0) Current.HeldAtContact = Held[1] >= 0 ? 1 : 0;
		if (M.bFollow && !Current.bFollowed && T >= M.Startup + M.Active)
		{
			Current.bFollowed = true;
			if (Current.HeldAtContact == 1 && bGrounded)
			{
				End(false);
				if (Host) Host->OnFollowLeap(M);
				return;
			}
		}

		const double EndAt = M.bLoop ? (St.bReleased ? St.ReleasedAt + M.Recovery : Inf)
			: M.Plunge > 0 ? (St.bLanded ? St.LandT + M.Active + M.Recovery : Inf)
			: M.Total;
		if (T >= EndAt) End(false);
	}

	void ComboMachine::NotifyLanded()
	{
		AirLights = 0;
		if (Current.Move < 0) return;
		const MoveSpec& M = Table->At(Current.Move);
		if (M.Plunge > 0)
		{
			Current.State.bLanded = true;
			Current.State.LandT = Current.Time;
			return;
		}
		if (M.bAir)
		{
			// release AIR-09: a light pressed just before touchdown (still in its startup, nothing hit) is not lost:
			// the same press goes back in the buffer and starts the ground root on the next tick
			const bool bRequeue = !Current.bConnected && Current.Time < M.Startup && M.Input.rfind("air L", 0) == 0;
			End(true);
			if (bRequeue) Buffer.Push(EButton::Light, Elapsed);
		}
	}

	void ComboMachine::NotifyConnected()
	{
		if (Current.Move < 0) return;
		Current.bConnected = true;
		// a launcher reads H at the contact itself: the sweep that connects runs after Advance's own check, and the
		// hit-stop then freezes the next ticks, so a release during the freeze cancelled the leap (the v0.1 packaged
		// air-string bug: at 20-30 fps the freeze outlasted the bot's 0.52 s hold)
		const MoveSpec& M = Table->At(Current.Move);
		if (M.bFollow && Current.HeldAtContact < 0) Current.HeldAtContact = Held[1] >= 0 ? 1 : 0;
	}

	bool ComboMachine::TryCancel(ECancel Kind)
	{
		if (Current.Move < 0) return true;
		if (!CanCancel(Table->At(Current.Move), Current.Time, Kind)) return false;
		End(true);
		return true;
	}

	bool ComboMachine::HandOver(ECancel Kind, bool& bWaited)
	{
		const bool bPress = (Current.Move >= 0 && Current.Queued >= 0) || !Buffer.Attacks(Elapsed).empty();
		bWaited = false;
		if (!TryCancel(Kind)) return false;
		bWaited = bPress;
		Buffer.Clear();
		Held[0] = Held[1] = -1; // (the finger that is still down lifts for the other weapon: Release never comes here)
		return true;
	}

	void ComboMachine::Interrupt()
	{
		if (Current.Move >= 0) End(true);
	}

	double ComboMachine::SpinOffset() const
	{
		if (Current.Move < 0) return 0;
		const MoveSpec& M = Table->At(Current.Move);
		return M.HasSpin() ? SpinDeg(M, Current.Time, &Current.State) : 0;
	}

	void ComboMachine::End(bool bInterrupted)
	{
		if (Current.Move < 0) return;
		const MoveSpec& M = Table->At(Current.Move);
		Current = Active{};
		if (Host) Host->OnMoveEnded(M, bInterrupted);
	}
}
