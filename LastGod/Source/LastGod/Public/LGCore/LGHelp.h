// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the quiet help after a defeat. The first tries of an ordinary player must be
// winnable, and nobody is told. One rule for every fight that asks for it, by the place he fights at:
//   Full    Story, or a player who never chose a difficulty (the first start sets Warrior without asking): from the 1st defeat
//   Late    Warrior chosen: from the 2nd
//   None    Godslayer: never
// What help changes: a boss's blows (x 0.8, then x 0.6) and the last third of Arin's health, which lasts longer; in a group
// first how many strike at a time and how close together, then their blows. What it never changes: a foe's health, its
// wind-up or its rest (a slow foe looks weak). No blow is ever made larger. Two steps, not three: a blow of 30 would be 7
// by then, and that is noticed.
// at the Wreckmaw's second stage the moment to PULL its tail widens by the same steps (LGCore::Haul::Window).
// Also here: what "DODGE always answers" rests on, the press kept while he reels (KeepDodge) and the call for DODGE (Ask).
// Engine-free: Tests/LGHelpTests.cpp. The game's side is LGHelpRuntime.h.
#pragma once

#include <map>
#include <string>

#include "LGCore/LGDifficulty.h"

namespace LGCore
{
namespace Help
{
	enum class EFor { Full, Late, None };
	// what a fight asks for. None: its defeats are counted, nothing changes
	enum class EKind { None, Boss, Group };
	// a beat's word "help" in the chapter's file: "boss", "group", anything else none
	EKind KindOf(const std::string& Word);

	EFor For(Difficulty::EMode Mode, bool bChosen);
	// 0, 1 or 2, by the defeats at this place
	int Level(EFor F, int Defeats);

	constexpr float LastShare = 0.3f;  // the last breath: this share of his full health ...
	constexpr float LastTakes = 0.6f;  // ... loses only so much of what falls into it
	bool LastBreath(EKind K, EFor F, int Defeats);
	// a foe's blow on Arin, after the difficulty and its caps, before his guard: whole numbers, at least 1, never more than came in
	// (untouched, to the last digit, where there is no help)
	float Blow(EKind K, EFor F, int Defeats, float Amount, float Health, float MaxHealth);

	// a group's turns (LGCore::GroupPace): how many strike at a time and the seconds between two blows
	struct FPace { int Strikers = 2; float Gap = 1.f; };
	constexpr float GapMore = 0.3f;
	FPace Pace(FPace Own, EFor F, int Defeats);
	// a group without turns of its own (part 12): none at the first try, a group's after a lost one
	bool TurnsAfter(EKind K, EFor F, int Defeats);
	// a fight against a clock ("limit"): so many seconds more after a lost one
	constexpr float LimitMoreS = 10.f;
	float LimitMore(EKind K, EFor F, int Defeats);

	// the defeats by place: "1:Boss", "2:ambush", "2:ambush+" (a beat's second half). Big and small letters are the same place
	// (a packaged game may spell a name otherwise than the editor). They live as long as the app runs and are not saved
	class Counts
	{
	public:
		int Fell(const std::string& Place);  // a defeat by a blow; the new count
		void Won(const std::string& Place);  // forgotten
		int At(const std::string& Place) const;
		void Clear() { By.clear(); }
	private:
		std::map<std::string, int> By;
	};
	// the step key sent when help begins or grows: "boss_help1", "ambush_help2", "ambush_b_help1" (at most 24 signs; "" for 0)
	std::string EventKey(const std::string& Place, int Level);

	// ---- DODGE always answers ----
	// a DODGE pressed while he still reels is kept when this little of it is left (a blow's 0.43 s whole, a broken guard's
	// 0.8 s only at its end), not while something holds him, not on Godslayer
	constexpr float KeepWithin = 0.45f;
	bool KeepDodge(float StaggerLeft, bool bHeld, EFor F);
	// the time his kept press is due (ALGCharacter::PendingDodgeAt, served until 0.2 s after it) as he reels: PendingAt is the
	// one now, bServing the tick that serves it (else a fresh press), bKeep KeepDodge. A kept press waits for the reeling to
	// end however slow the phone's pictures come, and is dropped if a grab or a broken guard comes over it; a press from
	// before the blow stays what it was
	double KeptAt(double PendingAt, double Now, float StaggerLeft, bool bServing, bool bKeep);
	constexpr double Nothing = -9.0;

	// "DODGE is wanted now": asked every tick as long as it is, over by itself a moment after the last time (real seconds), so
	// nothing stays lit after a scene or a defeat
	struct Ask
	{
		static constexpr double Lasts = 0.25;
		double At = Nothing;
		void Now(double T) { At = T; }
		bool On(double T) const { return T >= At && T - At < Lasts; }
	};
}
}
