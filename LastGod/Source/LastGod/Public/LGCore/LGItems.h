// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the urns, caches, marked chests, burned stones and cairns the data places
// (Content/Data/Gameplay.json, Chapter I's; a part's own "items" in Content/Data/Chapters/<part>.json), engine-free.
//
// Whose they are. Gameplay.json is Chapter I's village path. 1.0.48 placed it from ALGGameMode::StartPlay in every map,
// before it knew the map's chapter, and the part's director then placed the part's own items too: every Book map's log
// said "19 things placed from Gameplay.json" and then the part's own, the Undernight's road had Chapter I's cairn, two
// urns and its marked chest on it, and the village's other parts (Chapter II's dawn, X, XI) two urns standing in two of
// Chapter I's. Gameplay.json is placed only where Chapter I plays on its own map.
//
// Where they stand. Every item was set by GroundUnder from 20 m over sea level, whose own trace runs 3 m up and 15 m down:
// from 23 m to 5 m over sea level, and at sea level when it met nothing. An item on lower or higher ground stood at 0: in
// the air over the Undernight's sunken road (up to 30 m), the Starwound's (50 m) and the Rimegorge's, buried in the
// Stormteeth's ridge (56 m) and Kessa's street, under the village's snow at the shrine end (2 m); one under a cliff's
// top in the window stood on the cliff. Now an item with a height of its own (its data's "y", metres: the floor it stands
// on, written from the level by Tools/item_seat.py) is set on the first floor met from FromUpM over that height down to
// LookDownM under it, never from the sky, so a beam, a roof, a crown or an overhang over it is not its floor; one with none
// on the first floor met from TopM down to BottomM under sea level (every play area's floor is in it: they run from the
// Stormteeth's abyss at -90 m to its spire at 58 m). A trace that starts inside a solid or meets
// nothing leaves it at its own height (sea level with none), and the log says so. Tests/LGItemsTests.cpp holds the rules
// and the wiring, Tests/item_seat_test.py every part's data against the level file.
#pragma once

namespace LGCore
{
	namespace Items
	{
		// Content/Data/Gameplay.json, only where Chapter I plays (Chapter) on Chapter I's own map (MapChapter:
		// LGCore::ChapterOfMap of the loaded map)
		inline bool PlacesChapterOneItems(int MapChapter, int Chapter) { return MapChapter == 1 && Chapter == 1; }

		constexpr float FromUpM = 2.f;      // over its own height: a mound under it is met, the Undernight's beam (6.6 m) is not
		constexpr float LookDownM = 30.f;   // under its own height
		constexpr float TopM = 120.f;       // with no height of its own: from here
		constexpr float BottomM = 150.f;    // down to this far under sea level
		constexpr float SinkCm = 2.f;       // set this far into the floor met (no gap under its foot), as before

		struct FWindow
		{
			float FromM = 0.f;
			float ToM = 0.f;
		};

		// the trace's window (metres over sea level): with its own height, from FromUpM over it down to LookDownM under
		// it; with none (or when that met nothing), the map's whole height
		inline FWindow Window(bool bOwn, float OwnM)
		{
			FWindow W;
			W.FromM = bOwn ? OwnM + FromUpM : TopM;
			W.ToM = bOwn ? OwnM - LookDownM : -BottomM;
			return W;
		}

		enum class ESeat
		{
			Floor,     // the trace met a floor: set on it
			Inside,    // it started inside a solid (a rock or a wall stands where the item is): left at its own height
			Missed     // it met nothing (no collision there yet, or no ground in the window)
		};

		inline ESeat Judge(bool bHit, bool bStartPenetrating)
		{
			return !bHit ? ESeat::Missed : bStartPenetrating ? ESeat::Inside : ESeat::Floor;
		}

		// (props, b23): the trace began in a solid whose collision reaches over the item's spot (the
		// village huts' boxes); past it, a floor this near the item's own height is its floor (the village's heights are an
		// estimate, 0.41 m off at worst)
		constexpr float PastSolidOkM = 0.6f;
		inline bool PastSolid(bool bFloor, float FloorM, bool bOwn, float OwnM)
		{
			const float D = FloorM - OwnM;
			return bFloor && bOwn && (D < 0.f ? -D : D) <= PastSolidOkM;
		}

		// the item's height, cm: on the floor met (HitCm) sunk SinkCm; else its own height; else sea level
		inline float SeatCm(ESeat How, float HitCm, bool bOwn, float OwnM)
		{
			if (How == ESeat::Floor) return HitCm - SinkCm;
			return bOwn ? OwnM * 100.f : 0.f;
		}

		// what a cairn says as it catches. Only Chapter I puts a beaten Arin back at one (ALGGameMode::RespawnArin); in a
		// part the director runs a defeat goes to its beat's save point, up to 49 m short of the cairn, and nothing reads the
		// cairn: there it promises nothing (27 cairns of parts 2 to 9 did)
		inline const char* CairnWords(bool bDirected)
		{
			return bDirected ? "Cairn lit" : "Cairn lit \xC2\xB7 the ember will remember this place";
		}
	}
}
