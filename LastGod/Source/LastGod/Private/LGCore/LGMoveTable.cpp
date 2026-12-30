// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGMoveTable.h"

#include <cstdlib>
#include <cmath>

namespace LGCore
{
	std::vector<std::vector<std::string>> ParseCsv(const std::string& Text)
	{
		std::vector<std::vector<std::string>> Rows;
		std::vector<std::string> Row;
		std::string Field;
		bool bQuoted = false, bAny = false;
		for (size_t I = 0; I < Text.size(); ++I)
		{
			const char C = Text[I];
			if (bQuoted)
			{
				if (C == '"')
				{
					if (I + 1 < Text.size() && Text[I + 1] == '"') { Field += '"'; ++I; }
					else bQuoted = false;
				}
				else Field += C;
				continue;
			}
			if (C == '"') { bQuoted = true; bAny = true; }
			else if (C == ',') { Row.push_back(Field); Field.clear(); bAny = true; }
			else if (C == '\n' || C == '\r')
			{
				if (C == '\r' && I + 1 < Text.size() && Text[I + 1] == '\n') ++I;
				if (bAny || !Field.empty()) { Row.push_back(Field); Rows.push_back(Row); }
				Row.clear(); Field.clear(); bAny = false;
			}
			else { Field += C; bAny = true; }
		}
		if (bAny || !Field.empty()) { Row.push_back(Field); Rows.push_back(Row); }
		return Rows;
	}

	bool ParseStagger(const std::string& S, EStagger& Out)
	{
		static const std::pair<const char*, EStagger> Names[] = { {"Flinch", EStagger::Flinch}, {"Stagger", EStagger::Stagger}, {"Heavy", EStagger::Heavy}, {"Knockdown", EStagger::Knockdown}, {"Launch", EStagger::Launch} };
		for (const auto& N : Names) if (S == N.first) { Out = N.second; return true; }
		return false;
	}

	namespace
	{
		struct Reader
		{
			const FieldMap& F;
			std::string* Error;
			const std::string* Get(const std::string& Key) const
			{
				auto It = F.find(Key);
				return It == F.end() ? nullptr : &It->second;
			}
			void Fail(const std::string& Key, const std::string& Value) const
			{
				if (Error && Error->empty()) *Error = "bad value for " + Key + ": '" + Value + "'";
			}
			void Num(const char* Key, double& Out) const
			{
				const std::string* V = Get(Key);
				if (!V || V->empty()) return;
				char* End = nullptr;
				const double D = std::strtod(V->c_str(), &End);
				if (End == V->c_str()) Fail(Key, *V); else Out = D;
			}
			void Flag(const char* Key, bool& Out) const
			{
				const std::string* V = Get(Key);
				if (!V) V = Get(std::string("b") + Key);
				if (!V || V->empty()) return;
				if (*V == "True" || *V == "true" || *V == "1") Out = true;
				else if (*V == "False" || *V == "false" || *V == "0") Out = false;
				else Fail(Key, *V);
			}
			void Text(const char* Key, std::string& Out) const
			{
				if (const std::string* V = Get(Key)) Out = *V;
			}
			// a move id column: "None" and "" both mean no move
			void Id(const char* Key, std::string& Out) const
			{
				if (const std::string* V = Get(Key)) Out = (*V == "None") ? std::string() : *V;
			}
			void Stagger(const char* Key, EStagger& Out) const
			{
				const std::string* V = Get(Key);
				if (V && !V->empty() && !ParseStagger(*V, Out)) Fail(Key, *V);
			}
			std::vector<double> List(const char* Key) const
			{
				std::vector<double> Out;
				const std::string* V = Get(Key);
				if (!V) return Out;
				const char* P = V->c_str();
				while (*P)
				{
					char* End = nullptr;
					const double D = std::strtod(P, &End);
					if (End == P) break;
					Out.push_back(D);
					P = End;
					while (*P == ';' || *P == ' ') ++P;
				}
				return Out;
			}
		};

		EPathKind ParseKind(const std::string& S)
		{
			if (S == "Arc") return EPathKind::Arc;
			if (S == "Slam") return EPathKind::Slam;
			if (S == "Rise") return EPathKind::Rise;
			if (S == "Thrust") return EPathKind::Thrust;
			if (S == "Spin") return EPathKind::Spin;
			if (S == "SpinRise") return EPathKind::SpinRise;
			return EPathKind::None;
		}
	}

	MoveSpec MoveSpecFromFields(const FieldMap& Fields, std::string* Error)
	{
		const Reader R{ Fields, Error };
		MoveSpec M;
		R.Text("Name", M.Id);
		R.Text("DisplayName", M.Name);
		R.Text("Input", M.Input);
		R.Text("StringName", M.StringName);
		R.Text("Unlock", M.Unlock);
		if (const std::string* W = R.Get("Weapon")) M.Weapon = (*W == "Sword") ? EWeapon::Sword : EWeapon::Tethers;
		R.Flag("Air", M.bAir);
		R.Flag("Legacy", M.bLegacy);
		R.Num("Startup", M.Startup); R.Num("Active", M.Active); R.Num("Recovery", M.Recovery); R.Num("Total", M.Total);
		R.Num("ChainOpen", M.ChainOpen); R.Num("ChainAt", M.ChainAt); R.Num("FlyStart", M.FlyStart); R.Num("FlyEnd", M.FlyEnd);
		R.Id("NextL", M.NextL); R.Id("NextH", M.NextH); R.Id("HoldL", M.HoldL); R.Id("HoldH", M.HoldH);
		R.Num("CancelDodge", M.CancelDodge); R.Num("CancelJump", M.CancelJump); R.Num("CancelBlock", M.CancelBlock);
		R.Num("Damage", M.Damage); R.Stagger("Stagger", M.Stagger);
		R.Num("Push", M.Push); R.Num("Launch", M.Launch); R.Num("Lift", M.Lift); R.Num("HitStop", M.HitStop); R.Num("Width", M.Width);
		R.Num("Cost", M.Cost); R.Num("Drain", M.Drain); R.Num("MoveSpeed", M.MoveSpeed); R.Num("Range", M.Range);
		R.Num("Lunge", M.Lunge); R.Num("Hop", M.Hop); R.Num("Plunge", M.Plunge);
		R.Flag("Loop", M.bLoop); R.Flag("Follow", M.bFollow); R.Flag("Crack", M.bCrack); R.Flag("FuryTrail", M.bFuryTrail);
		if (const std::string* H = R.Get("Hook")) M.Hook = *H == "Haul" ? EHook::Haul : *H == "Auto" ? EHook::Auto : *H == "Zip" ? EHook::Zip : EHook::None;
		R.Num("SpinTurns", M.SpinTurns); R.Num("SpinRate", M.SpinRate); R.Num("SpinFrom", M.SpinFrom); R.Num("SpinTo", M.SpinTo);
		if (const std::string* C = R.Get("SpinCurve"))
		{
			const char* P = C->c_str();
			while (*P)
			{
				char* End = nullptr;
				const double T = std::strtod(P, &End);
				if (End == P || *End != ':') break;
				P = End + 1;
				const double D = std::strtod(P, &End);
				if (End == P) break;
				M.SpinCurve.emplace_back(T, D);
				P = End;
				while (*P == ';') ++P;
			}
		}
		R.Num("NudgeSide", M.NudgeSide); R.Num("NudgeUp", M.NudgeUp); R.Num("NudgeIn", M.NudgeIn);
		double HeadCount = 0;
		R.Num("HeadCount", HeadCount);
		for (int K = 0; K < static_cast<int>(HeadCount) && K < 2; ++K)
		{
			const std::string P = "H" + std::to_string(K);
			HeadSpec H;
			if (const std::string* Hand = R.Get(P + "Hand")) H.Hand = *Hand == "Right" ? EHand::Right : *Hand == "Left" ? EHand::Left : EHand::None;
			if (const std::string* Kind = R.Get(P + "Kind")) H.Kind = ParseKind(*Kind);
			R.Num((P + "From").c_str(), H.From); R.Num((P + "To").c_str(), H.To); R.Num((P + "Inner").c_str(), H.Inner); R.Num((P + "Reach").c_str(), H.Reach);
			R.Num((P + "Y0").c_str(), H.Y0); R.Num((P + "Y1").c_str(), H.Y1); R.Num((P + "Side").c_str(), H.Side); R.Num((P + "Pivot").c_str(), H.Pivot);
			R.Num((P + "Angle").c_str(), H.Angle); R.Num((P + "Phase").c_str(), H.Phase);
			R.Num((P + "FlyStart").c_str(), H.FlyStart); R.Num((P + "FlyEnd").c_str(), H.FlyEnd);
			R.Num((P + "ActiveStart").c_str(), H.ActiveStart); R.Num((P + "ActiveEnd").c_str(), H.ActiveEnd);
			if (H.Kind == EPathKind::None && Error && Error->empty()) *Error = M.Id + ": head " + std::to_string(K) + " has no path kind";
			M.Heads.push_back(H);
		}
		R.Num("AreaAt", M.Area.At); R.Num("AreaForward", M.Area.Forward); R.Num("AreaRadius", M.Area.Radius);
		R.Num("AreaDamage", M.Area.Damage); R.Stagger("AreaStagger", M.Area.Stagger); R.Num("AreaPush", M.Area.Push);
		M.ContactTimes = R.List("ContactTimes");
		M.ContactDamage = R.List("ContactDamage");
		R.Text("Vfx", M.Vfx); R.Text("Cam", M.Cam); R.Text("Line", M.Line);
		DeriveFrameData(M);
		return M;
	}

	void DeriveFrameData(MoveSpec& M)
	{
		// Always the same arithmetic in the same order, so comparisons at the edge of a frame agree bit for bit
		// however the CSV or a DataTable rounded the derived columns (0.14 + 0.14 + 0.02 is 0.30000000000000004).
		if (!M.bLegacy)
		{
			// total, and the chain window / point of each move
			M.Total = M.Startup + M.Active + M.Recovery;
			M.ChainOpen = M.Startup - 0.1 > 0 ? M.Startup - 0.1 : 0;
			M.ChainAt = M.Startup + M.Active + 0.02;
			return;
		}
		// the sword's own string: windows read off its contacts; Total (the clip's
		// duration) and ChainAt stay as authored
		if (M.ContactTimes.empty()) return;
		const double First = M.ContactTimes.front(), Last = M.ContactTimes.back();
		M.Startup = First - 0.06 > 0.05 ? First - 0.06 : 0.05;
		M.Active = Last - First + 0.12;
		M.Recovery = M.Total - Last - 0.06 > 0 ? M.Total - Last - 0.06 : 0;
		M.ChainOpen = 0.14;
		M.CancelDodge = M.Id == "heavy" ? Last : First;
		M.CancelJump = Last + 0.1;
		M.CancelBlock = First;
	}

	bool MoveTable::LoadMovesetCsv(const std::string& Text, std::string* Error)
	{
		const auto Rows = ParseCsv(Text);
		if (Rows.size() < 2) { if (Error) *Error = "Moveset.csv: no rows"; return false; }
		const auto& Header = Rows[0];
		for (size_t N = 1; N < Rows.size(); ++N)
		{
			FieldMap Fields;
			for (size_t C = 0; C < Header.size() && C < Rows[N].size(); ++C) Fields[Header[C]] = Rows[N][C];
			std::string Err;
			MoveSpec M = MoveSpecFromFields(Fields, &Err);
			if (!Err.empty()) { if (Error) *Error = "Moveset.csv row " + std::to_string(N) + ": " + Err; return false; }
			Add(std::move(M));
		}
		return true;
	}

	bool MoveTable::LoadRootsCsv(const std::string& Text, std::string* Error)
	{
		const auto Rows = ParseCsv(Text);
		if (Rows.size() < 2) { if (Error) *Error = "Roots.csv: no rows"; return false; }
		const auto& Header = Rows[0];
		for (size_t N = 1; N < Rows.size(); ++N)
		{
			FieldMap F;
			for (size_t C = 0; C < Header.size() && C < Rows[N].size(); ++C) F[Header[C]] = Rows[N][C] == "None" ? std::string() : Rows[N][C];
			Roots& R = F["Name"] == "Sword" ? SwordRoots : TetherRoots;
			R = Roots{ F["L"], F["H"], F["AirL"], F["AirH"], F["Pull"], F["AirPull"] };
		}
		return true;
	}

	void MoveTable::Add(MoveSpec Move)
	{
		auto It = IdToIndex.find(Move.Id);
		if (It != IdToIndex.end()) { Moves[It->second] = std::move(Move); return; }
		IdToIndex[Move.Id] = static_cast<int>(Moves.size());
		Moves.push_back(std::move(Move));
	}

	int MoveTable::IndexOf(const std::string& Id) const
	{
		auto It = IdToIndex.find(Id);
		return It == IdToIndex.end() ? -1 : It->second;
	}

	const MoveSpec* MoveTable::Find(const std::string& Id) const
	{
		const int I = IndexOf(Id);
		return I < 0 ? nullptr : &Moves[I];
	}

	const std::string& MoveTable::RootMove(EButton Button, EWeapon Weapon, bool bAir) const
	{
		const Roots& R = RootsFor(Weapon);
		if (Button == EButton::Light) return bAir ? R.AirL : R.L;
		return bAir ? R.AirH : R.H;
	}

	int LoadTuningCsv(const std::string& Text, Tuning& Out, std::vector<std::string>* Changed)
	{
		const std::pair<const char*, double*> Doubles[] = {
			{"Combo.buffer", &Out.Buffer}, {"Combo.holdL", &Out.HoldL}, {"Combo.holdH", &Out.HoldH},
			{"Stagger.flinch", &Out.StaggerFlinch}, {"Stagger.stagger", &Out.StaggerStagger}, {"Stagger.heavy", &Out.StaggerHeavy},
			{"Stagger.knockdown", &Out.StaggerKnockdown}, {"Stagger.getup", &Out.StaggerGetup},
			{"Air.gravityRise", &Out.GravityRise}, {"Air.gravityFall", &Out.GravityFall}, {"Air.terminal", &Out.Terminal},
			{"Air.jumpSpeed", &Out.JumpSpeed}, {"Air.holdGravity", &Out.HoldGravity}, {"Air.holdTime", &Out.HoldTime},
			{"Air.holdFrom", &Out.HoldFrom}, {"Air.takeoff", &Out.Takeoff}, {"Air.doubleSpeed", &Out.DoubleSpeed},
			{"Air.doubleAfter", &Out.DoubleAfter}, {"Air.coyote", &Out.Coyote}, {"Air.buffer", &Out.JumpBuffer},
			{"Air.airAccel", &Out.AirAccel}, {"Air.airMax", &Out.AirMax}, {"Air.airDrag", &Out.AirDrag},
			{"Air.glideFall", &Out.GlideFall}, {"Air.glideSpeed", &Out.GlideSpeed}, {"Air.glideDrain", &Out.GlideDrain},
			{"Air.glideMinStamina", &Out.GlideMinStamina}, {"Air.glideEase", &Out.GlideEase}, {"Air.glideAfter", &Out.GlideAfter},
			{"Air.hardLanding", &Out.HardLanding}, {"Air.softLandTime", &Out.SoftLandTime}, {"Air.hardLandTime", &Out.HardLandTime},
			{"Air.hardLandRollAfter", &Out.HardLandRollAfter}, {"Air.airMoveGravity", &Out.AirMoveGravity}, {"Air.airLift", &Out.AirLift},
			{"Air.stepDown", &Out.StepDown}, {"Air.foeGravity", &Out.FoeGravity}, {"Air.juggleDecay", &Out.JuggleDecay},
			{"Fury.gainDealt", &Out.FuryGainDealt}, {"Fury.gainTaken", &Out.FuryGainTaken}, {"Fury.parry", &Out.FuryParry},
			{"Fury.perfect", &Out.FuryPerfect}, {"Fury.duration", &Out.FuryDuration}, {"Fury.roar", &Out.FuryRoar},
			{"Fury.damage", &Out.FuryDamage}, {"Fury.taken", &Out.FuryTaken}, {"Fury.burst.radius", &Out.FuryBurstRadius},
			{"Fury.burst.damage", &Out.FuryBurstDamage}, {"Fury.burst.push", &Out.FuryBurstPush},
			{"Guard.arc", &Out.GuardArc}, {"Guard.chip", &Out.GuardChip}, {"Guard.cost", &Out.GuardCost}, {"Guard.heavyCost", &Out.GuardHeavyCost},
			{"Guard.slide", &Out.GuardSlide}, {"Guard.breakStagger", &Out.GuardBreakStagger}, {"Guard.parryWindow", &Out.ParryWindow},
			{"Guard.parryLockout", &Out.ParryLockout}, {"Guard.parryStagger", &Out.ParryStagger}, {"Guard.speed", &Out.GuardSpeed},
			{"Sidestep.duration", &Out.SidestepDuration}, {"Sidestep.distance", &Out.SidestepDistance}, {"Sidestep.immune.0", &Out.SidestepImmuneFrom},
			{"Sidestep.immune.1", &Out.SidestepImmuneTo}, {"Sidestep.cost", &Out.SidestepCost}, {"Sidestep.attackAfter", &Out.SidestepAttackAfter},
			{"Dodge.invincible", &Out.DodgeInvincible}, {"Dodge.cost", &Out.DodgeCost},
			{"Stamina.max", &Out.StaminaMax}, {"Stamina.regenIdle", &Out.RegenIdle}, {"Stamina.regenAttack", &Out.RegenAttack}, {"Stamina.regenRoll", &Out.RegenRoll},
			{"Move.walk", &Out.Walk}, {"Move.jog", &Out.Jog}, {"Move.sprint", &Out.Sprint}, {"Move.accel", &Out.Accel}, {"Move.brake", &Out.Brake},
			{"Move.turnRate", &Out.TurnRate}, {"Move.turnInPlace", &Out.TurnInPlace},
		};
		int Matched = 0;
		const auto Rows = ParseCsv(Text);
		for (size_t N = 1; N < Rows.size(); ++N)
		{
			if (Rows[N].size() < 2) continue;
			const std::string& Key = Rows[N][0];
			const double V = std::strtod(Rows[N][1].c_str(), nullptr);
			if (Key == "Air.maxAirLights")
			{
				++Matched;
				if (Changed && static_cast<int>(V) != Out.MaxAirLights) Changed->push_back(Key);
				Out.MaxAirLights = static_cast<int>(V);
				continue;
			}
			for (const auto& D : Doubles)
			{
				if (Key != D.first) continue;
				++Matched;
				if (Changed && std::fabs(*D.second - V) > 1e-9) Changed->push_back(Key);
				*D.second = V;
			}
		}
		return Matched;
	}
}
