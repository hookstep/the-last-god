// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// what the maps' own pieces need to look finished, as rows of text in Content/Data/SetMends.json: a barrel stack
// that stands on a roof, a blockout cube that is a table, a wall turned across the way. ULGSetMends puts them right once, as
// a map starts; no map is saved for it. This is the part without the engine: what a row says, and which of a map's pieces it
// means. A piece is known by its mesh and the place it stands at, never by its number: numbers move when a map is saved.
//   <item> set  <mesh> <x>,<y>,<z> [at=x,y,z] [by=cm up] [rot=pitch,yaw,roll] [scale=s | x,y,z] [mesh=] [mat=] [but=] [num=] [solid=] [shadow=] [draw=]
//   <item> gone <mesh> <x>,<y>,<z>
//   <item> add  <mesh> <x>,<y>,<z> [rot=] [scale=] [mat=] [but=] [num=] [solid=1] [shadow=1] [draw=0]
#pragma once

#include <string>
#include <utility>
#include <vector>

namespace LGCore::SetMends
{
	enum class EDo { Set, Gone, Add };

	struct FVec { double X = 0.0, Y = 0.0, Z = 0.0; };

	struct FRow
	{
		std::string Item;          // the item of the list it answers
		EDo Do = EDo::Set;
		std::string Mesh;          // the short name of the mesh it wears today (Add: of the new one)
		FVec Where;                // where it stands today, cm (Add: where it goes)
		bool bAt = false, bRot = false, bScale = false, bTint = false;
		FVec At, Rot, Scale{ 1.0, 1.0, 1.0 };
		double By = 0.0;           // cm up from where it stands
		std::string NewMesh, Mat, But;   // But: a slot whose name holds this keeps its own material
		std::vector<std::pair<std::string, double>> Nums;   // the material's own numbers
		FVec Tint;                 // and its colour
		int Solid = -1, Shadow = -1, Draw = -1;   // -1: as it is
	};

	// false and why (Error) when the row is not one this knows; every word must be one of the above
	bool Parse(const std::string& Line, FRow& Out, std::string* Error = nullptr);

	struct FThing { std::string Mesh; FVec At; };
	constexpr int None = -1, Many = -2;
	// the one piece the row means: its mesh, not more than TolCm from its place. None: nothing there; Many: more than one
	int Find(const FRow& Row, const std::vector<FThing>& Things, double TolCm);
}
