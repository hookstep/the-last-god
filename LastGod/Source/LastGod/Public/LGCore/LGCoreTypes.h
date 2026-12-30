// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The plain types that the rules of the game share: a move, its blades, its numbers. No engine type, so the combos, the paths
// of the blades and the jumps can be tested without Unreal.
// Units: seconds, metres, degrees. MOVE SPACE = +Z forward along Arin's facing when the move starts, +X to his LEFT, +Y up from
// his feet. LGCore::ToUnreal turns that into Unreal's own (centimetres, X forward, Y right, Z up). Times are doubles, so a
// comparison at the edge of a frame comes out the same on every computer.
#pragma once

#include <string>
#include <vector>
#include <utility>

namespace LGCore
{
	enum class EStagger : unsigned char { Flinch, Stagger, Heavy, Knockdown, Launch };
	enum class EPathKind : unsigned char { None, Arc, Slam, Rise, Thrust, Spin, SpinRise };
	enum class EHook : unsigned char { None, Haul, Auto, Zip };
	enum class EWeapon : unsigned char { Tethers, Sword };
	enum class EHand : unsigned char { None, Right, Left };
	enum class EButton : unsigned char { Light, Heavy, Jump };
	enum class ECancel : unsigned char { Dodge, Jump, Block };

	struct Vec3 { double X = 0, Y = 0, Z = 0; };

	// Move space (metres, +X left, +Y up, +Z forward) to Unreal (centimetres, +X forward, +Y right, +Z up).
	inline Vec3 ToUnreal(const Vec3& M) { return Vec3{ M.Z * 100.0, -M.X * 100.0, M.Y * 100.0 }; }

	// One blade head ("brand") of a move: which hand throws it and the path its head follows.
	struct HeadSpec
	{
		EHand Hand = EHand::None;
		EPathKind Kind = EPathKind::None;
		double From = 0, To = 0, Inner = 1, Reach = 1, Y0 = 0, Y1 = 0, Side = 0, Pivot = 0, Angle = 0, Phase = 0;
		// a head may carry its own fly / active window; negative = use the move's
		double FlyStart = -1, FlyEnd = -1, ActiveStart = -1, ActiveEnd = -1;
	};

	// A shockwave fired by a move: at a move time, or on touchdown (At == AtLand).
	struct AreaSpec
	{
		static constexpr double None = -1, AtLand = -2;
		double At = None, Forward = 0, Radius = 0, Damage = 0, Push = 0;
		EStagger Stagger = EStagger::Flinch;
		bool Valid() const { return At != None; }
	};

	// A move's frame data (one row of Content/Data/Moveset.csv). Empty strings mean "no follow-up".
	struct MoveSpec
	{
		std::string Id, Name, Input, StringName, Unlock;
		EWeapon Weapon = EWeapon::Tethers;
		bool bAir = false, bLegacy = false;
		double Startup = 0, Active = 0, Recovery = 0, Total = 0, ChainOpen = 0, ChainAt = 0, FlyStart = 0, FlyEnd = 0;
		std::string NextL, NextH, HoldL, HoldH;
		double CancelDodge = 9, CancelJump = 9, CancelBlock = 9;
		double Damage = 0;
		EStagger Stagger = EStagger::Flinch;
		double Push = 0, Launch = 0, Lift = 0, HitStop = 0, Width = 0.7, Cost = 0, Drain = 0, MoveSpeed = 0, Range = 0, Lunge = 0, Hop = 0, Plunge = 0;
		bool bLoop = false, bFollow = false, bCrack = false, bFuryTrail = false;
		EHook Hook = EHook::None;
		double SpinTurns = 0, SpinRate = 0, SpinFrom = 0, SpinTo = 0;
		std::vector<std::pair<double, double>> SpinCurve; // [moveTime, degrees] (Rising Pyre's captured yaw)
		double NudgeSide = 0, NudgeUp = 0, NudgeIn = 0;
		std::vector<HeadSpec> Heads;
		AreaSpec Area;
		std::vector<double> ContactTimes, ContactDamage; // legacy sword string only
		std::string Vfx, Cam, Line;

		bool HasSpin() const { return SpinTurns != 0 || SpinRate != 0 || !SpinCurve.empty(); }
		const std::string& Next(EButton B) const { return B == EButton::Light ? NextL : NextH; }
	};

	// The live part of a move that its paths depend on: a held loop's release, a plunge's touchdown.
	struct MoveState
	{
		bool bReleased = false;
		double ReleasedAt = 0, Turn0 = 0, EndTurn = 0;
		bool bLanded = false;
		double LandT = 0;
	};

	// Root moves by weapon and stance.
	struct Roots
	{
		std::string L, H, AirL, AirH, Pull, AirPull;
	};

	// Global tuning. The tests check each default against Content/Data/Tuning.csv.
	struct Tuning
	{
		// combo
		double Buffer = 0.25, HoldL = 0.28, HoldH = 0.32;
		// foe reactions
		double StaggerFlinch = 0.35, StaggerStagger = 0.6, StaggerHeavy = 0.9, StaggerKnockdown = 1.4, StaggerGetup = 0.6;
		// traversal
		double GravityRise = 24, GravityFall = 32, Terminal = 22, JumpSpeed = 8.76, HoldGravity = 0.55, HoldTime = 0.26, HoldFrom = 0.06, Takeoff = 0.05;
		double DoubleSpeed = 7.59, DoubleAfter = 0.1, Coyote = 0.12, JumpBuffer = 0.15, AirAccel = 14, AirMax = 5.9, AirDrag = 1.2;
		double GlideFall = 2.2, GlideSpeed = 6, GlideDrain = 20, GlideMinStamina = 5, GlideEase = 6, GlideAfter = 0.25;
		double HardLanding = 3.2, SoftLandTime = 0.08, HardLandTime = 0.32, HardLandRollAfter = 0.12;
		double AirMoveGravity = 0.3, AirLift = 1.2, StepDown = 0.35, FoeGravity = 18, JuggleDecay = 0.88;
		int MaxAirLights = 6;
		// Ash Fury
		double FuryGainDealt = 0.35, FuryGainTaken = 0.5, FuryParry = 15, FuryPerfect = 8, FuryDuration = 10, FuryRoar = 0.5, FuryDamage = 1.4, FuryTaken = 0.7;
		double FuryBurstRadius = 4, FuryBurstDamage = 12, FuryBurstPush = 2.5;
		// guard and parry
		double GuardArc = 1.05, GuardChip = 0.15, GuardCost = 12, GuardHeavyCost = 22, GuardSlide = 0.6, GuardBreakStagger = 0.8;
		double ParryWindow = 0.2, ParryLockout = 0.4, ParryStagger = 1.3, GuardSpeed = 1.6;
		// Flicker Step and Ash Roll
		double SidestepDuration = 0.26, SidestepDistance = 2.2, SidestepImmuneFrom = 0.02, SidestepImmuneTo = 0.16, SidestepCost = 10, SidestepAttackAfter = 0.18;
		double DodgeInvincible = 0.46, DodgeCost = 23;
		// stamina
		double StaminaMax = 100, RegenIdle = 24, RegenAttack = 4, RegenRoll = 10;
		// locomotion
		double Walk = 1.6, Jog = 5.9, Sprint = 7.4, Accel = 30, Brake = 36, TurnRate = 14, TurnInPlace = 9;
	};

	inline const char* ToString(EStagger S)
	{
		switch (S)
		{
		case EStagger::Flinch: return "Flinch";
		case EStagger::Stagger: return "Stagger";
		case EStagger::Heavy: return "Heavy";
		case EStagger::Knockdown: return "Knockdown";
		case EStagger::Launch: return "Launch";
		}
		return "Flinch";
	}
}
