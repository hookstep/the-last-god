// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
//
// THE LATER CHAPTERS' OWN RULES ARE NOT IN THIS REPOSITORY. This file stands in for them, so that the shared code compiles
// and runs without them. Everything here answers "nothing of that kind is going on". You never have to change it.
// Its partner for the Unreal side is LGLaterOpen.h.
#pragma once

#include <string>
#include <vector>

namespace LGCore
{
	namespace Drumback
	{
		// what a save keeps of that fight
		struct FKept { int Falls = 0; bool bGate = false; std::vector<int> OnFoot; };
		inline std::string KeptText(const FKept&) { return std::string(); }
		inline FKept KeptFrom(const std::string&) { return FKept(); }
		inline bool KeptAt(int, const std::string&) { return false; }
		enum class EPhase { None, ArinThrown, Calm };
		struct FScene { EPhase Phase = EPhase::None; float PhaseT = 0.f, Speed = 0.f; bool InSaddle() const { return false; } };
		constexpr float GuardChaseMps = 5.f, BeastHalfLength = 1.f, BeastHalfWidth = 0.5f;
		inline bool Intercept(float, float) { return false; }
	}
	namespace Wreckmaw { inline bool KeptAt(int, const std::string&) { return false; } }
	namespace Sea { inline bool Plays(int) { return false; } }
	namespace Ice
	{
		// the shake of the picture as something heavy breaks: Left 1..0, T seconds, Along 0 sideways, 1 up
		constexpr float JumpShakeCm = 0.f, JumpFades = 1.6f;
		inline float JumpShake(float, float, int) { return 0.f; }
		struct FSpot { float X = 0.f, Z = 0.f; };
		struct FDeck { FSpot At; float UpCm = 0.f; };
		constexpr float DeckNearM = 1.f;
		inline float Apart(FSpot, FSpot) { return 1000.f; }
	}
	namespace Coast
	{
		// the words of the one button there. Own: that part has nothing to say, the game's own word stands
		enum class EWord { Own, Dark, Mend, Kindle, Pour, Give, Lift, SetDown };
		enum class ELoad { None };
		inline bool ThumbOnly(EWord W) { return W != EWord::Own; }
		inline bool Loads(const std::string& ClipKey, bool bStands) { return bStands || ClipKey.compare(0, 6, "carry_") != 0; }
		inline bool MayWin(bool, bool) { return true; }
		inline bool IsSaveWord(const std::string&) { return false; }
	}
	namespace Carry
	{
		struct FRow { bool bStripes = false; };
		inline FRow RowOf(Coast::ELoad) { return FRow(); }
	}
}
