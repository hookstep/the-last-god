// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// What the chapter bot sees coming in a fight, from part 12 on (LGChapterBot): of all who wind up near him the blow
// that lands first, not only the one of the foe he fights; the ring on the ground before a thrown fire bursts in it;
// and the moment at which a sure hand rolls. The parts before 12 keep the old eyes, their tables stay comparable
// (-devBotEyes=1 opens them anywhere, 0 shuts them). Plain C++: Tests/LGBotSeaTests.cpp.
#pragma once

#include "LGCore/LGPoise.h"

namespace LGCore
{
	namespace BotEyes
	{
		constexpr int FromChapter = 12;
		constexpr float RollSafeS = 0.46f; // a roll's immunity, from its first moment (LGCharacter's DodgeInvincible)
		constexpr float LeadS = 0.34f;     // the expert rolls so long before the blow lands
		constexpr float StillS = 0.22f;    // and strikes no more for so long before that: a blow in the air holds the roll back
		constexpr float OthersP = 0.6f;    // of the blows of men he does not fight he answers this share of what he answers else
		constexpr float RingMoreM = 0.3f;  // a ring he stands this close to is his too

		struct FComing
		{
			float LandsS = -1.f; // seconds until it lands
			bool bFought = false, bSeen = true, bReaches = true;
		};
		// which of them he answers: the one that lands first of those that reach him; a foe outside the picture only the expert minds. -1: none
		inline int First(const FComing* C, int N, bool bExpert)
		{
			int Best = -1;
			for (int I = 0; I < N; ++I)
				if (C[I].LandsS >= 0.f && C[I].bReaches && (C[I].bSeen || C[I].bFought || bExpert) && (Best < 0 || C[I].LandsS < C[Best].LandsS)) Best = I;
			return Best;
		}
		enum class ERoll { NotYet, Still, Now };
		inline ERoll Timed(float LandsS) { return LandsS <= LeadS ? ERoll::Now : LandsS <= LeadS + StillS ? ERoll::Still : ERoll::NotYet; }
		inline bool Covers(float LandsS) { return LandsS >= 0.f && LandsS <= RollSafeS; }
		// a ring on the ground: how long after it shows he rolls out of it (A, B: two throws of a die, 0 to 1); below 0: he does not see it
		inline float RingAnswerS(const BotSkill& S, float A, float B)
		{
			if (A >= S.RollP) return -1.f;
			return S.ReactS > 0.f ? S.ReactS + B * S.ReactJitterS : S.RollP > 0.5f ? 0.25f + 0.1f * B : 0.4f + 0.4f * B;
		}
	}
}
