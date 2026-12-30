// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The combos: which move starts when the player presses a button. No engine type in it, so it runs in a test and in any game.
//
// What goes in, in this order each frame:
//     M.bGrounded, M.bFree, M.Stamina     on the ground or not, free to attack, how much strength is left
//     M.Press(EButton::Light)             a button went down. M.Release(...) when it comes up
//     M.Tick(Dt)                          the seconds since the last frame
// What comes out: calls of ComboHost, which you write. OnMoveStarted (play its animation), OnSweep (where the blade is now:
// ask your engine what it touches, and call NotifyConnected for a hit), OnArea (a blow around him), OnMoveEnded.
// A press that comes too early is kept for a quarter of a second (InputBuffer) and fires as soon as the move allows it.
//
// The least that runs:
//     MoveTable Moves; Moves.LoadMovesetCsv(MovesetText); Moves.LoadRootsCsv(RootsText);
//     ComboMachine M; M.Init(&Moves, Tuning()); M.SetHost(&MyHost); M.Weapon = EWeapon::Tethers;
//     M.Press(EButton::Light); M.Release(EButton::Light);
//     for (int Frame = 0; Frame < 60; ++Frame) M.Tick(1.0 / 60);
//
// It needs LGComboCore.cpp, LGMoveTable and LGMovePath (.h and .cpp), LGCoreTypes.h, and the tables Moveset.csv and Roots.csv.
// Examples/Combo.cpp is a whole small program (python3 try.py combo), docs/USE-IT-IN-YOUR-GAME.md has the units.
// In our game ULGComboComponent owns one ComboMachine.
#pragma once

#include "LGCoreTypes.h"
#include "LGMoveTable.h"

#include <set>

namespace LGCore
{
	// Presses are kept for Life seconds and fire as soon as the current action allows them.
	class InputBuffer
	{
	public:
		struct Item { EButton Button; double Time; int Serial; };
		explicit InputBuffer(double InLife = 0.25) : Life(InLife) {}
		void Push(EButton Button, double Time) { Items.push_back(Item{ Button, Time, ++Serial }); }
		void Expire(double Now);
		// the oldest live press of one of the buttons (Jump excluded unless asked)
		const Item* Find(double Now, bool bAttacks, bool bJump = false);
		void Remove(int ItemSerial);
		// every live attack press, oldest first (copies)
		std::vector<Item> Attacks(double Now) { Expire(Now); std::vector<Item> Out; for (const Item& I : Items) if (I.Button != EButton::Jump) Out.push_back(I); return Out; }
		void Clear() { Items.clear(); }
		double Life;
	private:
		std::vector<Item> Items;
		int Serial = 0;
	};

	enum class EPressAction : unsigned char { Wait, Queue, Chain, Root };
	struct PressResult { EPressAction Action = EPressAction::Wait; std::string Id; };

	// what a buffered attack press does while `Frame` has played for T seconds.
	PressResult ResolvePress(const MoveSpec& Frame, double T, EButton Button, const MoveTable& Table, EWeapon Weapon, bool bAir);
	// held L -> Cyclone at the end of a light's active window; held H -> launcher at HoldH.
	// HeldL / HeldH are seconds held, negative when up. Returns "" when nothing converts.
	std::string HoldConversion(const MoveSpec& Frame, double T, double HeldL, double HeldH, const Tuning& K);
	// dodge / jump / block may cut a move short from their cancel time on (9 = never).
	bool CanCancel(const MoveSpec& Frame, double T, ECancel Kind);

	// Same direction pressed twice within Window seconds (the Flicker Step).
	class DoubleTap
	{
	public:
		explicit DoubleTap(double InWindow = 0.25) : Window(InWindow) {}
		bool Press(int Dir, double Time);
	private:
		double Window;
		double Last[8] = { -1e9, -1e9, -1e9, -1e9, -1e9, -1e9, -1e9, -1e9 };
	};

	// Hits within Window seconds of each other build the count; a pause or a blow on Arin ends it.
	class ComboCounter
	{
	public:
		explicit ComboCounter(double InWindow = 2) : Window(InWindow) {}
		int Hit(double Time);
		int Update(double Time);
		void Reset() { Count = 0; }
		int Count = 0, Best = 0;
	private:
		double Window, Last = -9;
	};

	// What the machine asks of its owner. All callbacks run synchronously inside Press / Tick.
	class ComboHost
	{
	public:
		virtual ~ComboHost() = default;
		virtual void OnMoveStarted(const MoveSpec& /*Move*/, double /*Keep*/) {}
		virtual void OnMoveEnded(const MoveSpec& /*Move*/, bool /*bInterrupted*/) {}
		// One chain to sweep: from the hand to Head (move space), sub-step time Tb, sweep pass id for one-hit-per-pass.
		virtual void OnSweep(const MoveSpec& /*Move*/, int /*HeadIndex*/, int /*Pass*/, const Vec3& /*Head*/, double /*Tb*/) {}
		// A slam's head reached the ground (once per brand).
		virtual void OnCrack(const MoveSpec& /*Move*/, int /*HeadIndex*/, const Vec3& /*Head*/) {}
		virtual void OnArea(const MoveSpec& /*Move*/, const AreaSpec& /*Area*/) {}
		// A launcher whose H was still held at contact: leap after the foe.
		virtual void OnFollowLeap(const MoveSpec& /*Move*/) {}
		virtual void OnTired(const MoveSpec& /*Move*/) {}
	};

	class ComboMachine
	{
	public:
		struct Active
		{
			int Move = -1;
			double Time = 0, Started = 0;
			int Queued = -1; // 0 = L, 1 = H, -1 = none
			bool bConverted = false, bConnected = false, bFollowed = false;
			int HeldAtContact = -1; // -1 unknown, 0 released, 1 held
			bool bCracked[2] = { false, false };
			bool bAreaFired = false;
			MoveState State;
		};

		void Init(const MoveTable* InTable, const Tuning& InTuning) { Table = InTable; K = InTuning; Buffer.Life = K.Buffer; }
		void SetHost(ComboHost* InHost) { Host = InHost; }

		// Owner state, set before Press / Tick.
		EWeapon Weapon = EWeapon::Sword;
		bool bGrounded = true;
		// free to attack: not rolling, reeling, casting, roaring, taking off, zipping or locked by a hard landing
		bool bFree = true;
		double Stamina = 100;
		// no juggled foe near Arin: jump + L starts Kindling Dive (AJ) instead of the air string's A1
		bool bAirSolo = false;
		// moves not bought yet at the burned stone (ids). A locked move never starts and never ends the move
		// that would have chained or converted into it; empty (the default and the move bot) locks nothing.
		std::set<std::string> Locked;
		bool IsLocked(const std::string& Id) const { return !Locked.empty() && Locked.count(Id) > 0; }

		bool Press(EButton Button);
		void Release(EButton Button);
		// one frame, in this order: clock, held timers, holdStep, serveBuffer, then the move advances.
		void Tick(double Dt);
		// Touchdown: a plunge records its landing, any other air move ends.
		void NotifyLanded();
		// A blow of the current move landed (launchers then decide whether to leap after the foe).
		void NotifyConnected();
		// Dodge / jump / block / stagger / zip: end the move now. Returns false if the move cannot be cancelled yet.
		bool TryCancel(ECancel Kind);
		void Interrupt();
		// his hands take another weapon (the hammer drawn for him): the move ends as TryCancel ends it and every press this
		// machine still keeps goes with it, buffered, queued or held, so no blade blow starts with the hammer out. False: the move
		// cannot be cut yet, and nothing is changed. bWaited: a press was waiting: it is the new weapon's
		bool HandOver(ECancel Kind, bool& bWaited);
		void ResetAirLights() { AirLights = 0; }
		// starts a move at once. Used for Tether Pull / Skyhook (E) which skip the buffer
		bool StartMove(const std::string& Id, double Keep = 0);

		bool IsAttacking() const { return Current.Move >= 0; }
		const MoveSpec* CurrentMove() const { return Current.Move >= 0 ? &Table->At(Current.Move) : nullptr; }
		const Active& GetActive() const { return Current; }
		Active& Mutable() { return Current; }
		double Now() const { return Elapsed; }
		double HeldL() const { return Held[0]; }
		double HeldH() const { return Held[1]; }
		int AirLightsUsed() const { return AirLights; }
		// The body's yaw offset from the move's start facing (degrees), for spinning moves.
		double SpinOffset() const;

	private:
		bool ServeBuffer();
		bool ChainInto(const std::string& Id, int Button);
		void HoldStep();
		void Advance(double Dt);
		void End(bool bInterrupted);

		const MoveTable* Table = nullptr;
		ComboHost* Host = nullptr;
		Tuning K;
		InputBuffer Buffer;
		Active Current;
		double Elapsed = 0;
		double Held[2] = { -1, -1 };
		int AirLights = 0;
	};
}
