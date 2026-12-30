// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// a beat's group fight. Part II's first groups were too much at once: five foes, each on its own clock, and a Rimeshell nobody knew the answer to. No foe is taken away or made
// weaker; what changes is when they strike and when they come.
//   "pace": {"strikers": n, "gap": s, "grace": s, "heal": true}   so many strike at a time (LGCore::GroupPace), nobody before the
//             grace is over; "heal" gives him his health back as the beat begins
//   "then": {"spawn": [...], "objective": "...", "grace": s, "heal": true}   the group's second half: it comes in the moment the
//             first is down, as reinforcement. A first half won stays won: after a defeat he meets only the second
// Godslayer has none of it: no turns, no heal, both halves at once.
// Also here: when the HAMMER button lights up, and the press that would put the hammer away as Arin draws it himself.
// Engine-free: Tests/LGBeatTests.cpp. The game's side is ALGChapterDirector and LGHammerRuntime.cpp (switch lg.BeatPace).
#pragma once

#include <algorithm>
#include <cmath>
#include <set>
#include <string>
#include <vector>

#include "LGCore/LGDifficulty.h"
#include "LGCore/LGHelp.h"

namespace LGCore
{
namespace Beat
{
	inline bool Applies(bool bOn, Difficulty::EMode Mode) { return bOn && Mode != Difficulty::EMode::Godslayer; }

	constexpr float StoryGap = 1.25f;
	// the beat's own turns on this difficulty, before the quiet help (Help::Pace)
	inline Help::FPace Own(int Strikers, float Gap, Difficulty::EMode Mode) { return { Strikers, Mode == Difficulty::EMode::Story ? Gap * StoryGap : Gap }; }

	constexpr float HealShare = 0.6f;
	// his health as the fight begins: whole for him who is helped early, HealShare of it for him who chose Warrior; never less than he has
	inline float Healed(Help::EFor F, float Health, float MaxHealth)
	{
		if (F == Help::EFor::None) return Health;
		return std::max(Health, F == Help::EFor::Full ? MaxHealth : HealShare * MaxHealth);
	}

	// which foes a beat brings as it begins. Whole: all of them (no second half, or halves are off)
	enum class EWave { Whole, First, Second };
	class Halves
	{
	public:
		// bThen: the beat has a second half; bOn: Applies; bFromCheckpoint: a retry or a start at this beat, not walked into
		EWave Begin(const std::string& InId, bool bThen, bool bOn, bool bFromCheckpoint)
		{
			Id = InId;
			bTwo = bThen && bOn;
			if (!bFromCheckpoint) Won.erase(Id);
			bSecond = bTwo && Won.count(Id) > 0;
			return !bTwo ? EWave::Whole : bSecond ? EWave::Second : EWave::First;
		}
		// the second half has not come: the beat is not over, however few are left
		bool Waits() const { return bTwo && !bSecond; }
		void FirstDown() { if (Waits()) { bSecond = true; Won.insert(Id); } }
		bool InSecond() const { return bSecond; }
	private:
		std::string Id;
		bool bTwo = false, bSecond = false;
		std::set<std::string> Won; // this visit to the map: not saved
	};

	// where the second half comes in: their own marks, but never on top of him. A mark he stands within ClearMetres of is given up
	// for the nearest of the beat's other marks (Rest: the first half's, ground a foe has stood on) that is clear and free; none
	// is: the furthest from him
	struct FMark { double X = 0.0, Z = 0.0; };
	constexpr double ClearMetres = 5.0;
	inline double Apart(const FMark& A, const FMark& B) { return std::hypot(A.X - B.X, A.Z - B.Z); }
	inline std::vector<FMark> ComeAt(const std::vector<FMark>& Then, const std::vector<FMark>& Rest, const FMark& Arin)
	{
		std::vector<FMark> Out = Then, Free = Rest;
		for (FMark& Mine : Out)
		{
			if (Free.empty() || Apart(Mine, Arin) >= ClearMetres) continue;
			size_t Best = 0;
			const auto Score = [&](const FMark& P) { return Apart(P, Arin) >= ClearMetres ? Apart(P, Mine) - 1000.0 : -Apart(P, Arin); };
			for (size_t I = 1; I < Free.size(); ++I) if (Score(Free[I]) < Score(Free[Best])) Best = I;
			if (Apart(Free[Best], Arin) <= Apart(Mine, Arin)) continue;
			std::swap(Mine, Free[Best]);
		}
		return Out;
	}

	// the lantern to break shows its marker until he stands before it (6 m, a place to reach, hid the first of them, 3 m off)
	constexpr float LanternHideMetres = 2.f;

	// ---- the hammer ----
	constexpr float HammerLitMetres = 15.f;
	// HAMMER is lit: it is his, on his back, and a shell stands near that no blade breaks
	inline bool HammerLit(bool bOn, bool bOwned, bool bOut, bool bShellNear) { return bOn && bOwned && !bOut && bShellNear; }
	// HAMMER pressed in the middle of a blow or while he reels is kept this long (the longest wait: the heavy blow's first half second)
	constexpr float HammerKeptSeconds = 0.6f;
	// the player who understood just as Arin drew it himself: his press comes a moment later and would put it away again
	constexpr double DrawnFor = 1.0;
	inline bool PressUndoesDraw(bool bOut, double Now, double DrawnAt) { return bOut && Now >= DrawnAt && Now - DrawnAt < DrawnFor; }
}
}
