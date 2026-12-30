// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// (9.1), engine-free so Tests/run-tests.sh checks it: the blows
// on Arin by chapter and their caps.
//   - a regular foe's blow scales by its chapter's factor: the 9.1 raider blow over 1.0.28's raider blow (14), so each
//     archetype keeps its place relative to the raider (a Drowned spray stays well under a Shieldbearer bash)
//   - bosses keep their own authored blows (each is already one chapter's fight); only the caps touch them
//   - every blow is capped as a share of Arin's CURRENT maximum health: regular 12%, boss 25%, boss unblockable 30%
//   - Plan B (cap of 2 threats in every chapter): regular foes' health +15% from Chapter III, so fights keep their length
// Chapter X and the Part 2 chapters past the table play Chapter IX's values; anything under I plays I.
#pragma once

namespace LGCore
{
	struct DamageCurve
	{
		enum class EBlow { Regular, Boss, BossUnblockable };

		static constexpr float BaseRaiderBlow = 14.f; // a raider hit for 14 in every chapter after the village
		static constexpr int LastTableChapter = 9;

		// Book Two (part 11 on) opens a new book: its first chapter plays Chapter III's blows (Arin starts it with
		// a woodcutter's hatchet, the Tethers on the stone), not Chapter IX's. Its second (part 12) plays Chapter IV's: a raider
		// hits for 17 where he hit for 16, about one step up as in Book One; what is new in it is the lake, not the numbers.
		// Its third (part 13) stays there: its men have the health of part 12's (110), and what is new is that his hands are full.
		// A part past the last entry plays the last entry
		static constexpr int BookTwoFirstPart = 11, BookTwoEntries = 3;
		static int BookTwoTableChapter(int Part)
		{
			static constexpr int Table[BookTwoEntries] = { 3, 4, 4 };
			return Table[Part - BookTwoFirstPart < BookTwoEntries ? Part - BookTwoFirstPart : BookTwoEntries - 1];
		}
		static int ClampChapter(int Chapter) { return Chapter >= BookTwoFirstPart ? BookTwoTableChapter(Chapter) : Chapter < 1 ? 1 : Chapter > LastTableChapter ? LastTableChapter : Chapter; }

		// 9.1: the regular raider blow, Chapters I-IX
		static float RaiderBlow(int Chapter)
		{
			static constexpr float Table[LastTableChapter] = { 12.f, 15.f, 16.f, 17.f, 18.f, 20.f, 21.f, 23.f, 24.f };
			return Table[ClampChapter(Chapter) - 1];
		}

		// 9.1: Arin's expected maximum health (100 + 25 per heartwood segment found by then)
		static float ExpectedMaxHealth(int Chapter)
		{
			static constexpr float Table[LastTableChapter] = { 100.f, 125.f, 150.f, 150.f, 150.f, 175.f, 175.f, 200.f, 200.f };
			return Table[ClampChapter(Chapter) - 1];
		}

		// a regular foe's blow multiplier in this chapter (Chapter I: 12 / 14)
		static float ChapterFactor(int Chapter) { return RaiderBlow(Chapter) / BaseRaiderBlow; }

		// Plan B (4.3): regular foes' health +15% from Chapter III
		static float RegularHealthScale(int Chapter) { return ClampChapter(Chapter) >= 3 ? 1.15f : 1.f; }

		// P8: the cap as a share of Arin's maximum health
		static float CapShare(EBlow Which) { return Which == EBlow::Regular ? 0.12f : Which == EBlow::Boss ? 0.25f : 0.30f; }

		// the cap in health points, rounded down so a blow never passes the share (12% of 112 is 13, not 13.44)
		static float Cap(EBlow Which, float ArinMaxHealth)
		{
			const float C = static_cast<float>(static_cast<int>(CapShare(Which) * ArinMaxHealth + 1e-4f));
			return C < 1.f ? 1.f : C;
		}

		// the blow that lands: Base is the foe's own number, scaled by the chapter for a regular foe, rounded to
		// a whole point, then capped (never under 1)
		static float Blow(float Base, int Chapter, EBlow Kind, float ArinMaxHealth)
		{
			if (Base <= 0.f) return 0.f;
			const float Scaled = Kind == EBlow::Regular ? Base * ChapterFactor(Chapter) : Base;
			float Out = static_cast<float>(static_cast<int>(Scaled + 0.5f));
			const float C = Cap(Kind, ArinMaxHealth);
			if (Out > C) Out = C;
			return Out < 1.f ? 1.f : Out;
		}

		static EBlow Classify(bool bBoss, bool bUnblockable) { return !bBoss ? EBlow::Regular : bUnblockable ? EBlow::BossUnblockable : EBlow::Boss; }
	};
}
