// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Reads the tables of moves (Content/Data/Moveset.csv, Roots.csv, Tuning.csv) into plain structs. A table row can come
// from a CSV file or from an Unreal DataTable: both go through MoveSpecFromFields, so the game and the tests read a
// move in one and the same way
#pragma once

#include "LGCoreTypes.h"
#include <algorithm>
#include <cctype>
#include <map>

namespace LGCore
{
	// Column name -> text, in any spelling: a packaged Unreal game keeps one spelling for each name, so "Air" can come
	// back as "air"
	struct CaseInsensitiveLess
	{
		bool operator()(const std::string& A, const std::string& B) const
		{
			return std::lexicographical_compare(A.begin(), A.end(), B.begin(), B.end(),
				[](unsigned char X, unsigned char Y) { return std::tolower(X) < std::tolower(Y); });
		}
	};
	using FieldMap = std::map<std::string, std::string, CaseInsensitiveLess>;

	// RFC 4180 CSV: quoted fields, doubled quotes, commas and newlines inside quotes. Returns rows of fields.
	std::vector<std::vector<std::string>> ParseCsv(const std::string& Text);

	// Builds a move from header -> text pairs. Bool columns accept a leading "b" (UE's naming). Unknown or missing
	// numeric fields keep their defaults; Error gets the first malformed value.
	MoveSpec MoveSpecFromFields(const FieldMap& Fields, std::string* Error = nullptr);
	// Recomputes the derived columns (Total, ChainOpen, ChainAt; a legacy move's windows) from the others.
	void DeriveFrameData(MoveSpec& M);

	class MoveTable
	{
	public:
		bool LoadMovesetCsv(const std::string& Text, std::string* Error = nullptr);
		bool LoadRootsCsv(const std::string& Text, std::string* Error = nullptr);
		void Add(MoveSpec Move);

		int Num() const { return static_cast<int>(Moves.size()); }
		int IndexOf(const std::string& Id) const;
		const MoveSpec* Find(const std::string& Id) const;
		const MoveSpec& At(int Index) const { return Moves[Index]; }
		const std::vector<MoveSpec>& All() const { return Moves; }

		// the move that a button starts from rest
		const std::string& RootMove(EButton Button, EWeapon Weapon, bool bAir) const;
		const Roots& RootsFor(EWeapon Weapon) const { return Weapon == EWeapon::Tethers ? TetherRoots : SwordRoots; }

	private:
		std::vector<MoveSpec> Moves;
		std::map<std::string, int> IdToIndex;
		Roots TetherRoots{ "L1", "H1", "A1", "SF", "TP", "SH" };
		Roots SwordRoots{ "a", "heavy", "As1", "SFs", "", "" };
	};

	// Tuning.csv (Name,Value). Fills the known keys; returns how many matched and lists the ones whose value differs
	// from the compiled default (for the drift test).
	int LoadTuningCsv(const std::string& Text, Tuning& Out, std::vector<std::string>* Changed = nullptr);

	bool ParseStagger(const std::string& S, EStagger& Out);
}
