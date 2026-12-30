// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// which collision-less scenery must stop a body. The camera guard's round-6 pass made every prop without collision
// answer only its own props channel, so Arin and the foes walked through rocks, rock piles and ice cliffs the level had
// left without collision. Solid kinds at least knee high now block pawns too; grass, branches, thatch and soft snow
// mounds stay passable. Engine-free: LGCameraGuard.cpp applies it, the unit tests hold it.
#pragma once

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <string>
#include <vector>

namespace LGCore::PropRules
{
	constexpr float MinSolidHeightCm = 80.f;

	// the word lists, one place (Scripts/collision_rules.py holds the same lists for the editor scripts:
	// Tests/collision_data_test.py compares them word for word)
	inline constexpr const char* HardWords[] = { "rock", "boulder", "stone" };
	inline constexpr const char* SoftWords[] = { "grass", "branch", "thatch", "leaf", "leaves", "fern", "bush", "sapling", "cloth", "banner", "rope", "chain", "plane", "card", "decal", "fog", "smoke", "water" };
	inline constexpr const char* SolidWords[] = { "rock", "boulder", "stone", "cliff", "pile", "wall", "hut", "cabin", "house", "barrel", "crate", "fence", "cart", "sled", "arch", "ruin", "pillar", "column", "log_", "logs", "_log", "statue", "altar", "well" };
	inline constexpr const char* MoundWords[] = { "snow_pile", "snow_hill", "snow_embankment", "snow_clump", "snow_mound", "drift" };
	// a standing tree (its trunk stops a body, its crown does not): a tree or a pine that is not one of these
	inline constexpr const char* TreeWords[] = { "tree", "pine" };
	inline constexpr const char* NotTreeWords[] = { "trunk", "stump", "root", "sapling", "branch", "log", "debris", "bark" };
	inline constexpr const char* GroundWords[] = { "terrain", "ground", "floor", "landscape", "lake", "ice_sheet", "road", "path", "bridge", "stair", "step", "deck", "platform" };
	template <size_t N> inline bool HasAny(const std::string& S, const char* const (&Words)[N])
	{
		for (const char* W : Words) if (S.find(W) != std::string::npos) return true;
		return false;
	}

	inline std::string Lower(std::string S) { std::transform(S.begin(), S.end(), S.begin(), [](unsigned char C) { return static_cast<char>(std::tolower(C)); }); return S; }
	// (players walked through the snow mounds of Chapter One's village, the first-snow village of Book Two and the
	// Cinderwood edge): a mound of snow knee high or more is solid too. Its collision is the mesh's own surface, so Arin
	// walks up a gentle one and is stopped by a steep one; under knee height he wades through it as before (Arin steps
	// 35 cm, so a low drift would only make him stutter)
	constexpr float MinMoundHeightCm = 50.f;

	// a mound of loose snow (not rock under snow: "rocky_snow_pile" is rock)
	inline bool IsSnowMound(const std::string& MeshName)
	{
		const std::string N = Lower(MeshName);
		if (N.find("snow") == std::string::npos || N.find("rock") != std::string::npos) return false;
		return HasAny(N, MoundWords);
	}

	// (players walked through the walls beside the doorway of the brick ruin's arch): a wall with a doorway in it.
	// Its pillars get their own boxes (ArchPillars), so the doorway between them stays open
	inline bool IsDoorArch(const std::string& MeshName)
	{
		const std::string N = Lower(MeshName);
		if (N.find("door_arch") != std::string::npos || N.find("archway") != std::string::npos || N.find("gate_arch") != std::string::npos) return true;
		// "arch" as a word of the name ("_arch_", "arch_" at the start, "_arch" at the end), never "architecture"
		const size_t At = N.find("arch");
		if (At == std::string::npos) return false;
		const bool bBefore = At == 0 || N[At - 1] == '_' || N[At - 1] == '-';
		const bool bAfter = At + 4 == N.size() || N[At + 4] == '_' || N[At + 4] == '-';
		return bBefore && bAfter;
	}


	// the pieces of Mahadev's court (Scripts/blender_shiva_props.py) stay as their level has them. Where one of
	// them stops a body the level has boxes of its own for it (build_shiva_court.py, "Solid"); and what grows there (shiva_green)
	// is one mesh with one hull round it, over the whole floor and 1.85 m high
	inline bool OwnBoxes(const std::string& MeshName) { return Lower(MeshName).rfind("shiva_", 0) == 0; }

	// MeshName: the static mesh's name; HeightCm: its height in the world
	inline bool BlocksBodies(const std::string& MeshName, float HeightCm)
	{
		if (IsSnowMound(MeshName)) return HeightCm >= MinMoundHeightCm;
		if (HeightCm < MinSolidHeightCm) return false;
		const std::string N = Lower(MeshName);
		// (rock in the snow is rock: "rocky_snow_pile")
		if (HasAny(N, HardWords)) return true;
		if (HasAny(N, SoftWords)) return false;
		return HasAny(N, SolidWords);
	}

	// what a piece of scenery is to a body. The audit and the fix scripts (Scripts/collision_rules.py keeps the same
	// word lists: Tests/LGCollisionTests.cpp compares them), the walk-into probe and the chaos run's incident watch share it.
	//   Ground  walked on (the terrains, floors, bridges): its own triangles stay its collision
	//   Arch    a wall with a doorway          Mound  loose snow, knee high and up
	//   Solid   stops a body (BlocksBodies)    Low    solid by name, under knee height: stepped over
	//   Soft    passable by design (grass, cloth, cards)      Other  nothing in the rules names it
	//   Tree    a standing tree: a hull round its trunk, nothing round its crown (the chaos run found Arin wedged between
	//           the one convex hull each whole tree had, crown and all, in the Cinderwood and at the village's firs)
	enum class EKind { Ground, Arch, Mound, Solid, Low, Soft, Other, Tree };
	inline bool IsHard(const std::string& N) { return HasAny(N, HardWords); }
	inline bool IsSoft(const std::string& N) { return HasAny(N, SoftWords); }
	inline bool IsSolidName(const std::string& N) { return HasAny(N, SolidWords); }
	inline bool IsGround(const std::string& MeshName)
	{
		const std::string N = Lower(MeshName);
		return !IsHard(N) && HasAny(N, GroundWords);
	}
	inline bool IsTree(const std::string& MeshName)
	{
		const std::string N = Lower(MeshName);
		return HasAny(N, TreeWords) && !HasAny(N, NotTreeWords) && !IsHard(N);
	}
	inline EKind KindOf(const std::string& MeshName, float HeightCm)
	{
		const std::string N = Lower(MeshName);
		if (IsGround(N)) return EKind::Ground;
		if (IsTree(N)) return EKind::Tree;
		if (IsDoorArch(N)) return EKind::Arch;
		if (IsSnowMound(N)) return HeightCm >= MinMoundHeightCm ? EKind::Mound : EKind::Low;
		if (BlocksBodies(N, HeightCm)) return EKind::Solid;
		if (IsHard(N) || (!IsSoft(N) && IsSolidName(N))) return EKind::Low;
		if (IsSoft(N)) return EKind::Soft;
		return EKind::Other;
	}
	inline const char* KindName(EKind K)
	{
		switch (K) { case EKind::Ground: return "ground"; case EKind::Arch: return "arch"; case EKind::Mound: return "mound"; case EKind::Solid: return "solid"; case EKind::Low: return "low"; case EKind::Soft: return "soft"; case EKind::Tree: return "tree"; default: return "other"; }
	}

	// the pillars of a wall with a doorway, as boxes in the mesh's own space. The wall runs along its longer
	// horizontal side. Solid: the wall, sampled at Samples even steps along that side (centres at (i + 0.5) / Samples of its
	// length) by a trace through its thickness at knee and at chest height, true where both meet the mesh. Each run of solid
	// samples is a box over the wall's whole thickness (90%, so no face of it stands proud of the stones) and height. The
	// doorway is never sealed: when the samples cannot tell (none solid: the mesh has no collision surface to trace; all
	// solid: the opening was missed), the boxes are the two end pillars, each EndPillarShare of the length, and the middle
	// stays open
	struct Box { float Cx, Cy, Cz, Ex, Ey, Ez; };
	constexpr float EndPillarShare = 0.28f;
	constexpr float MinRunCm = 15.f;
	inline std::vector<Box> ArchPillars(float MinX, float MinY, float MinZ, float MaxX, float MaxY, float MaxZ, const std::vector<bool>& Solid)
	{
		std::vector<Box> Out;
		const bool bAlongX = (MaxX - MinX) >= (MaxY - MinY);
		const float L0 = bAlongX ? MinX : MinY, L1 = bAlongX ? MaxX : MaxY;
		const float D0 = bAlongX ? MinY : MinX, D1 = bAlongX ? MaxY : MaxX;
		const float Len = L1 - L0;
		if (Len <= 0.f || MaxZ <= MinZ) return Out;
		const float DepthC = (D0 + D1) * 0.5f, DepthE = (D1 - D0) * 0.5f * 0.9f;
		const float Cz = (MinZ + MaxZ) * 0.5f, Ez = (MaxZ - MinZ) * 0.5f;
		auto Add = [&](float A, float B)
		{
			if (B - A < MinRunCm) return;
			const float C = (A + B) * 0.5f, E = (B - A) * 0.5f;
			Out.push_back(bAlongX ? Box{ C, DepthC, Cz, E, DepthE, Ez } : Box{ DepthC, C, Cz, DepthE, E, Ez });
		};
		size_t NSolid = 0;
		for (bool B : Solid) NSolid += B ? 1 : 0;
		if (NSolid == 0 || NSolid == Solid.size())
		{
			Add(L0, L0 + Len * EndPillarShare);
			Add(L1 - Len * EndPillarShare, L1);
			return Out;
		}
		const float Step = Len / static_cast<float>(Solid.size());
		size_t I = 0;
		while (I < Solid.size())
		{
			if (!Solid[I]) { ++I; continue; }
			size_t J = I;
			while (J < Solid.size() && Solid[J]) ++J;
			// (a run reaches the wall's end when it starts or stops at the first or the last sample)
			Add(I == 0 ? L0 : L0 + Step * static_cast<float>(I), J == Solid.size() ? L1 : L0 + Step * static_cast<float>(J));
			I = J;
		}
		return Out;
	}
}
