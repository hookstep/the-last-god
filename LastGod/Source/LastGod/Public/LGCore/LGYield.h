// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The hired men of the coast, engine-free so Tests/LGYieldTests.cpp checks them. NOBODY DIES: beaten, a man
// lets his weapon fall, backs off to the edge and crouches there, in sight. He is kept at 1 health and is no corpse, and from the
// blow that beat him on nobody counts, aims at or strikes him, so a wave ends when the last has given up.
// The rest are his jobs, one at a time: he has lost Arin in steam and strikes where he saw him last; he goes for a pot that stands
// alone. Any blow stops the second. The runtime (LGCoastFoe.cpp) moves the body and says what is true; these say what he does.
#pragma once

#include <string>
#include <vector>

namespace LGCore
{
namespace Yield
{
	constexpr float Floor = 1.f;               // no blow takes him under it
	inline bool Beaten(float Health) { return Health <= Floor; }

	// Content/Data/CoastFoe.json; metres, seconds, m/s
	struct FNumbers
	{
		// giving up: he stands so long, backs off so fast, and crouches where he is after so long
		float StandS = 0.6f, BackMs = 1.7f, BackMostS = 4.f;
		// the place: at least so far from Arin and at most so far; apart from the others; inside the edge; clear of what Arin needs
		float ClearM = 3.5f, SeenM = 14.f, ApartM = 1.4f, EdgeM = 0.5f, KeepM = 1.6f;
		// people who move in the picture at most, and how the first to give up goes out
		float PictureMost = 10.f, PictureM = 40.f, LeaveMs = 2.4f, LeaveMostS = 9.f;
		// at the water, when all forty are full
		float DrinkS = 2.6f, DrinkM = 1.3f, DrinkMostS = 8.f; // (so long he walks to it; no further, he crouches where he is)
		// a man with a load: one strikes at a time, his blows this far apart
		float Strikers = 1.f, GapStoryS = 2.2f, GapWarriorS = 1.7f, GapGodslayerS = 1.3f;
		// a pot that stands with Arin further off than AwayM: after WaitS one goes for it, from within ReachM of it he strikes WindS later,
		// and again EveryS after the blow before. Struck, he reels HurtS and leaves it alone for AgainS
		float PotAwayM = 2.f, PotWaitS = 2.f, PotSeeM = 14.f, PotReachM = 1.25f, PotMs = 3.4f, PotWindS = 1.2f, PotEveryS = 2.4f, PotHurtS = 0.8f, PotAgainS = 4.f;
		float StepEveryS = 1.5f;               // the steps' pots, all of them together
		// he has lost him: how he walks to where he saw him, from where he strikes, how long before, how long until the next
		float LostMs = 2.f, LostReachM = 1.3f, LostWindS = 0.7f, LostAgainS = 1.1f;
		float WildM = 1.5f, WildHurts = 20.f, WildStaggerS = 0.8f; // whoever of his own stands there gets it
		// salt on him: so many HEAVY open it; his wind-up takes so many times as long, and a high blow of his sticks in the ground
		float CrustHeavies = 3.f, CrustSlow = 1.35f, CrustStickS = 1.2f;
		// one of the freed dead nearer than this: he backs away and strikes nobody. (+) 3 with the shelter fight; 0: off
		float FearM = 0.f;
	};
	bool SetNumber(FNumbers& N, const std::string& Name, float Value); // false: no such number
	std::vector<std::string> NumberNames();
	float NumberOf(const FNumbers& N, const std::string& Name);
	float GapOf(const FNumbers& N, int Mode);      // 0 Story, 1 Warrior, 2 Godslayer

	// ---------------- giving up ----------------
	enum class EStep { Fights, Stands, Backs, Drinks, Crouches, Leaves, Gone };
	const char* StepName(EStep S);
	class FMan
	{
	public:
		// the blow that beat him, or the end of the fight for all. True the first time: now he leaves the count
		bool GiveUp(int InOrder, bool bInDrink = false);
		// one step on. bOnFeet: he is not thrown, down or reeling. bThere: at his place, or he gets no further
		void Tick(float Dt, const FNumbers& N, bool bOnFeet, bool bThere);
		void Settle();                             // a scene begins: down where he stands, at once
		void Leave();                              // he makes room
		bool HasYielded() const { return Step != EStep::Fights; }
		EStep At() const { return Step; }
		int Order() const { return Nth; }
		bool Drinks() const { return bDrink; }
		float For() const { return Clock; }        // seconds in this step
	private:
		void Go(EStep To) { Step = To; Clock = 0.f; }
		EStep Step = EStep::Fights;
		int Nth = 0;
		float Clock = 0.f;
		bool bDrink = false;
	};
	// who goes out: indices into Men, the first to give up first, as many as are over the picture's most. InPicture: everybody who
	// moves in it, those who crouch among them, those already on their way out not
	std::vector<int> TooMany(const std::vector<FMan>& Men, int InPicture, int Most);

	// ---------------- where he crouches ----------------
	struct FPoint { float X = 0.f, Z = 0.f; };
	struct FKeep { FPoint At; float R = 0.f; };    // a place he stays out of
	bool Inside(const std::vector<FPoint>& Shape, FPoint P);
	float EdgeDist(const std::vector<FPoint>& Shape, FPoint P);
	// the nearest good place at the edge: inside Shape (no shape: anywhere), clear of Arin, of the others and of Keep, not behind Arin
	// from where he stands. False: none, he crouches where he is
	bool PlaceFor(const std::vector<FPoint>& Shape, FPoint Man, FPoint Arin, const std::vector<FKeep>& Keep, const FNumbers& N, FPoint& Out);

	// ---------------- a pot that stands alone ----------------
	enum class EDid { Nothing, Starts, Winds, Strikes, GivesOver };
	class FPotJob
	{
	public:
		// bPot: one stands there and Arin is far enough from it. bStands: one stands there. bReach: he is at it. bFree: he may
		// (on his feet, not lost, nobody else at it). EveryS: PotEveryS or StepEveryS
		EDid Tick(float Dt, const FNumbers& N, bool bPot, bool bStands, bool bReach, bool bFree, float EveryS);
		// any blow at him, whatever it did: true when it stopped him
		bool Struck(const FNumbers& N);
		void Drop();
		bool Runs() const { return Now != EAt::Waits; }
		bool Winding() const { return Now == EAt::Winds; }
		float Left() const { return Now == EAt::Winds ? Clock : 0.f; } // seconds until the blow
	private:
		enum class EAt { Waits, Goes, Winds, Rests } Now = EAt::Waits;
		float Clock = 0.f, Seen = 0.f, Quiet = 0.f;
	};

	// ---------------- lost in steam ----------------
	class FLostJob
	{
	public:
		// bLost: he has lost him (E's clock). bReach: near enough to where he saw him last. bFree: on his feet
		EDid Tick(float Dt, const FNumbers& N, bool bLost, bool bReach, bool bFree);
		void Struck() { if (Now == EAt::Winds) Now = EAt::Goes; }
		bool Runs() const { return Now != EAt::Waits; }
		bool Winding() const { return Now == EAt::Winds; }
		bool Walks() const { return Now == EAt::Goes; }
	private:
		enum class EAt { Waits, Goes, Winds, Rests } Now = EAt::Waits;
		float Clock = 0.f;
	};
	// a blow struck at At, going that way: does it meet a man there? Never himself (the runtime leaves him out)
	inline bool WildMeets(const FNumbers& N, FPoint At, FPoint Other) { const float X = Other.X - At.X, Z = Other.Z - At.Z; return X * X + Z * Z <= N.WildM * N.WildM; }
}
}
