// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// engine-free so Tests/run-tests.sh checks it:
//   TautHold      a Tether hooked on a rooted ring: taut, settles in 1 s, held until FIRE, DODGE or the stick (no timer)
//   ChainFire     the ember running along a taut chain in 0.6 s, from Arin's cuff to the ring (or back, for later puzzles)
//   HintLadder    the automatic hints (the second regrowth, 100 s, 180 s or three empty holds; Late doubles the timers)
//                 and the hint button's three steps (the first at once, each later one 20 s after the last)
//   BellwardSeal  Chapter I's mountain gate: a briar wall that regrows from its crown; only FIRE up a taut chain hooked
//                 on the crown's ring burns it for good
//   PuzzleSave    the save's puzzle fields (PuzzleVersion, Solved, PuzzleLog): records, versions, a chapter replayed
#pragma once

#include <string>
#include <vector>

#include "LGCore/LGHelp.h"

namespace LGCore
{
	// (at Chapter I's briar gate FIRE burned nothing with Arin standing next to it, only from far back):
	// FIRE is judged against the NEAREST POINT of a burnable (a briar wall is a line across the path, up to 9.4 m wide),
	// not its middle, so a thumb beside the wall at 0.5 m reaches it exactly as one 10 m back does; and a FIRE with a
	// burnable in front of Arin (SoftAimDeg either side) first turns him to it (soft aim), as it already does for a foe.
	// Flat metres and degrees; the UE side feeds it ALGPuzzleActor::BurnPoint
	struct BurnAim
	{
		static constexpr float MinReachM = 0.5f, MaxReachM = 10.f, ConeDeg = 50.f, SoftAimDeg = 100.f;
		// at the wall itself (within BesideM) a player may stand with his shoulder or his back to it and press FIRE:
		// with no foe about the turn takes him round to it whatever way he faces (with one, the flame is the foe's as before)
		static constexpr float BesideM = 2.f;
		// the point of segment A-B nearest to P (all flat, metres)
		static void NearestOnSegment(float Px, float Py, float Ax, float Ay, float Bx, float By, float& Qx, float& Qy);
		// FIRE reaches a burnable DistM away (to its nearest point) and OffDeg off Arin's facing: anywhere from touching
		// (MinReachM is the nearest a player can stand: the wall's own collision) out to MaxM, inside the cone
		static bool InReach(float DistM, float OffDeg, float MaxM = MaxReachM);
		// soft aim: a burnable within MaxM and SoftAimDeg of the facing turns Arin to it; the turn in degrees (signed off)
		static bool SoftAim(float DistM, float SignedOffDeg, float& TurnDeg, float MaxM = MaxReachM, bool bNoFoe = false);
	};

	struct TautHold
	{
		enum class EState { Free, Taut, Running };
		static constexpr float SettleSeconds = 1.f;
		static constexpr float MaxRangeM = 16.f, ConeDeg = 35.f;
		// from near too. Near the ring he looks past it (at the wall's end it hangs over his shoulder), so within NearM
		// it is taken up to NearConeDeg off his facing (as BurnAim's soft aim: the hook turns him to it), and within
		// UnderM whichever way he faces
		static constexpr float NearM = 8.f, NearConeDeg = 100.f, UnderM = 1.5f;
		static float Cone(float DistM) { return DistM <= UnderM ? 180.f : DistM <= NearM ? NearConeDeg : ConeDeg; }
		// the ring is in the hook's reach: up to 16 m (flat) and within the cone of Arin's facing
		static bool InReach(float DistM, float OffDeg);

		EState State = EState::Free;
		float Held = 0.f;
		int Heaves = 0;
		bool IsTaut() const { return State == EState::Taut; }
		bool IsSettled() const { return State == EState::Taut && Held >= SettleSeconds; }
		bool IsRunning() const { return State == EState::Running; }
		// PULL at the ring: true when the chain catches and goes taut
		bool Hook(float DistM, float OffDeg);
		// PULL again while taut: a heave (the ring stays rooted); true if it was taut
		bool Heave();
		// FIRE while taut: true when the hold has settled (the ember runs: Running); before that the hold just drops
		bool Fire();
		// DODGE or the stick: the hold drops; true if it was taut
		bool Release();
		// the stick under the hold. A push lets the chain go, it is how he walks off. That push counts only once the
		// stick has come to rest, or points another way (60 degrees), or goes on for OldPushSeconds; until then he
		// stands planted (ALGCharacter::Plant)
		static constexpr float StickPush = 0.3f, TurnedCos = 0.5f, OldPushSeconds = 4.f;
		float PushX = 0.f, PushY = 0.f;
		bool bOldPush = false;
		void StickAtHook(float X, float Y);
		// one tick of the stick while taut: true when it lets go
		bool StickLetsGo(float X, float Y);
		void Tick(float Dt) { if (State == EState::Taut) Held += Dt; }
		// the links at the cuffs warm as the hold goes on: 0.25 at the hook, 1 after 4 s
		float CuffHeat() const;
		// the creak and shake down the chain while it settles: 1 at the hook, 0 once settled
		float Shake() const;
		void Reset() { State = EState::Free; Held = 0.f; Heaves = 0; bOldPush = false; }
	};

	struct ChainFire
	{
		static constexpr float RunSeconds = 0.6f;
		float T = -1.f;
		bool bBackward = false; // from the far end toward Arin (fire arriving at the ring first)
		void Start(bool bFromFarEnd = false) { T = 0.f; bBackward = bFromFarEnd; }
		bool IsRunning() const { return T >= 0.f && T < RunSeconds; }
		bool HasArrived() const { return T >= RunSeconds; }
		// advances; true on the tick the ember reaches the far end
		bool Tick(float Dt);
		// where the front is along the chain: 0 at Arin's cuff .. 1 at the ring (it runs 1 to 0 when bBackward); -1 idle
		float Front() const;
		// how many of Links links are alight
		int LitLinks(int Links) const;
		// a link's glow at fraction U along the chain (0 cuff, 1 ring): 1 at the front, a 25% tail fading behind, 0 ahead
		float Glow(float U) const;
		void Reset() { T = -1.f; bBackward = false; }
	};

	struct HintLadder
	{
		enum class ESetting { Standard, Late, Off };
		static constexpr int Level1Regrowths = 2;
		static constexpr float Level2Seconds = 100.f, Level3Seconds = 180.f;
		static constexpr int Level3EmptyHolds = 3;
		static constexpr int ButtonSteps = 3;
		static constexpr float ButtonGap = 20.f;
		// one frame never counts for more than this (an app back from the background, a hitch)
		static constexpr float MaxStep = 0.25f;
		static ESetting Parse(int Value) { return Value == 1 ? ESetting::Late : Value == 2 ? ESetting::Off : ESetting::Standard; }

		// (lg.GateHintEarly): the early ladder's
		// clock runs from the puzzle's start, not from the first regrowth, and its levels come at these (Late doubles them;
		// a second regrowth and three empty holds still raise them sooner)
		static constexpr float EarlyLevel1Seconds = 20.f, EarlyLevel2Seconds = 40.f, EarlyLevel3Seconds = 60.f;

		ESetting Setting = ESetting::Standard;
		bool bClock = false;
		bool bEarly = false; // the early ladder (Reset's bEarlyClock)
		float Clock = 0.f;  // active play since the first regrowth (the automatic ladder; the early ladder: since the start)
		float Since = 0.f;  // active play since the puzzle started (the button)
		int Regrowths = 0, EmptyHolds = 0, Level = 0, Taps = 0;
		float LastTapAt = 0.f;
		float Scale() const { return Setting == ESetting::Late ? 2.f : 1.f; }
		// the wall grew back: the first one starts the clock
		void OnRegrowth() { ++Regrowths; bClock = true; }
		// a taut hold let go without the ember run
		void OnEmptyHold() { ++EmptyHolds; }
		// the level the rules call for now (never below the one reached; 0 while Off or before the first regrowth)
		int Due() const;
		// advances active play (bActive false: the pause menu, a cutscene) and raises Level; the new level when it rose
		// this tick, else 0
		int Tick(float Dt, bool bActive);
		bool ButtonShown() const { return Setting != ESetting::Off; }
		bool ButtonReady() const;
		// a tap on the hint button: the step it gives (1..3), 0 when none is ready
		int Tap();
		// hints shown in all (automatic levels reached and button steps taken)
		int Shown() const { return Level + Taps; }
		// bEarlyClock: the early ladder (its clock running from now)
		void Reset(ESetting S, bool bEarlyClock = false);
		// the active play after which the clock alone reaches Level (1..3); 0 where only a regrowth or a hold raises it (the
		// standard ladder's level 1), -1 while Off
		float LevelSeconds(int ForLevel) const;
	};

	// how the gate gives way, by how long he has been at it (AtGate) and what he has tried; 0 never
	struct SealWays
	{
		int Fires = 0;          // the so-manieth FIRE at the wall climbs to the crown and opens it ...
		float AnyFireS = 0.f;   // ... or any FIRE from here on
		float SelfLightS = 0.f; // from here on a chain held for HeldS lights by itself
		float PressS = 0.f;     // from here on his next press of ATTACK, FIRE or PULL opens it, whichever way he faces
		bool Any() const { return Fires > 0; }
	};

	struct BellwardSeal
	{
		enum class EWall { Closed, Burnt, Regrowing, Gone };
		static constexpr float OpenLook = 1.5f;      // after a plain FIRE the path looks open this long (the wall still blocks)
		static constexpr float RegrowSeconds = 2.f;  // then it grows back from the crown
		// 1.0.38: the first time it grows back, a plain line says what
		// opens it, and the crown ring pulses for HintSeconds
		static constexpr const char* RegrowHint = "The briars regrow. PULL the crown ring, then FIRE up the chain.";
		static constexpr float HintSeconds = 10.f;
		// (lg.GateHintEarly): what opens it, as a hint line when the puzzle starts (the objective stays), the crown
		// ring pulsing from then until the chain first catches it
		static constexpr const char* HowTo = "PULL the crown ring, then FIRE up the chain.";
		static constexpr float HowToSeconds = 8.f;
		// hooked from nearer than this, the lens looks up the chain to the ring (5.3 m up) for this long
		static constexpr float LookUpM = 4.f, LookUpSeconds = 2.f;
		// (lg.GateHelp): Help at the first gate. One order at a time, in the words of
		// the buttons; the button that is due glows from the first second; and the gate gives way in the end, by his own press.
		// The lines above stay for Godslayer
		static constexpr const char* PullLine = "PULL the ring";
		static constexpr const char* RegrowPull = "It grows back. PULL the ring.";
		static constexpr const char* NowFire = "Now FIRE!";
		static constexpr const char* GoalPull = "Open the gate: PULL the ring";
		static constexpr const char* GoalFire = "FIRE!";
		static constexpr float NowFireSeconds = 2.5f, RegrowPullSeconds = 6.f;
		// the ring over the wall is brought into the picture when he first comes this near, and a hook from nearer than this
		// always looks up the chain (LookUpM before); so near the gate's own goal may show (lg.GateGoal)
		static constexpr float NearRingM = 9.f, RingLookSeconds = 1.2f;
		// once the fire runs up (the chain or the wall) the lens is back on him before the bell falls (RunSeconds + 0.5 s), at eight
		// pictures a second as well
		static constexpr float ClimbLookSeconds = 0.8f;
		using Ways = SealWays;
		static constexpr float HeldS = 2.f;
		// Story or never chose: early; Warrior chosen: later; Godslayer: never
		static Ways WaysFor(Help::EFor F);
		static constexpr float FireReachM = 10.f, FireConeDeg = 50.f;
		static bool WallInReach(float DistM, float OffDeg) { return DistM <= FireReachM && OffDeg <= FireConeDeg; }

		struct Events
		{
			bool bBurn = false;        // a plain FIRE burned the wall (it will grow back)
			bool bRegrow = false;      // the wall starts to grow back from the crown
			bool bFirstRegrow = false; // ... for the first time (the one camera tilt up to the crown)
			bool bClosed = false;      // the wall is whole again
			bool bTaut = false;        // the chain caught the crown's ring and went taut
			bool bHeave = false;       // PULL again while taut: the crown creaks and stays
			bool bDropped = false;     // a taut hold let go without the ember run
			bool bRun = false;         // FIRE on a settled hold: the ember starts up the chain
			bool bSolved = false;      // the ember reached the crown: the gate is open
			int Level = 0;             // an automatic hint level reached this tick (1..3)
			// 1.0.50
			bool bEarly = false;       // FIRE before the hold had settled: kept, the ember runs as soon as it has
			bool bSettled = false;     // the hold has settled
			bool bClimb = false;       // with bRun: no chain there, the fire climbs from the wall to the crown
			bool bByFire = false, bByChain = false, bByPress = false; // with bRun: the gate gave way, and by which rule
			bool Any() const { return bBurn || bRegrow || bClosed || bTaut || bHeave || bDropped || bRun || bSolved || bEarly || bSettled || Level > 0; }
		};

		EWall Wall = EWall::Closed;
		float WallT = 0.f;
		TautHold Hold;
		ChainFire Fire;
		HintLadder Hints;
		bool bArmed = false, bSolved = false;
		float Seconds = 0.f;  // active play from the start of the puzzle to the solve
		int Burns = 0, WrongTries = 0;
		// an early FIRE is kept, and one is waiting now
		bool bKeepsFire = true, bFireWaits = false;
		// how it gives way, the seconds of play at the gate itself, the FIREs at the wall, the climb without a chain
		Ways Way;
		float AtGate = 0.f;
		int WallFires = 0;
		bool bClimbing = false;

		// the puzzle starts (the Gate stage): everything back to its start, the hint setting applied; bEarlyHelp (lg.GateHintEarly): the early ladder, its clock running from now
		void Arm(HintLadder::ESetting Setting, bool bEarlyHelp = false, Ways InWay = Ways(), bool bInKeepsFire = true);
		// FIRE (Ember Surge); bWallInReach: the wall within FireReachM and FireConeDeg of Arin's facing
		Events OnFire(bool bWallInReach);
		// PULL with the crown's ring DistM away (flat) and OffDeg off Arin's facing
		Events OnPull(float DistM, float OffDeg);
		// DODGE or the stick while the chain is held
		Events OnLetGo();
		// a new press of ATTACK, FIRE or PULL at the gate: opens it once PressDue
		Events OnPress();
		bool PressDue() const { return bArmed && !bSolved && Way.PressS > 0.f && AtGate >= Way.PressS; }
		// bAtGate: he plays within reach of the wall and is about nothing else (the clock of the ways)
		Events Tick(float Dt, bool bActive, bool bAtGate = false);
		// the bot's forced end, or a gate already opened in this play of the chapter
		void ForceSolve();
		bool IsWallBlocking() const { return Wall != EWall::Gone; }
	private:
		// the ember starts: up the chain that hangs there, or without one from the wall up to the crown
		void Give(Events& E);
	};

	// the hint ladder of the puzzles after the hook, on timers scaled to
	// each one's target time: level 1 an environmental nudge, level 2 a companion line, level 3 the line with the button
	// cue; the hint button's three steps, the first at once and each later one Gap seconds after the last. Late doubles
	// the timers, Off has neither. The clock starts with the puzzle (Start) and counts active play only
	struct TimedHints
	{
		static constexpr int ButtonSteps = 3;
		static constexpr float Gap = 45.f;
		HintLadder::ESetting Setting = HintLadder::ESetting::Standard;
		float L1 = 45.f, L2 = 90.f, L3 = 150.f;
		bool bClock = false;
		float Clock = 0.f, LastTapAt = 0.f;
		int Level = 0, Taps = 0;
		float Scale() const { return Setting == HintLadder::ESetting::Late ? 2.f : 1.f; }
		// the level 1 time sets the rest: level 2 at twice it, level 3 at 3.3 times it
		void Reset(HintLadder::ESetting S, float Level1Seconds);
		void Start() { bClock = true; }
		int Due() const;
		// the new level when it rose this tick, else 0
		int Tick(float Dt, bool bActive);
		bool ButtonShown() const { return Setting != HintLadder::ESetting::Off; }
		bool ButtonReady() const;
		int Tap();
		int Shown() const { return Level + Taps; }
	};

	// P2 · Fire Makes Ice (the Rimegorge, chapter2 beat "pull"): a 7 m gap and a frozen waterfall beside it. FIRE at the
	// fall melts it; the water pours over the gap and the gorge wind freezes it into an arched bridge in 3 s. The bridge
	// holds 20 s (never melting while Arin stands on it), drips away in 2 s, and the fall can be melted again. Solved
	// when Arin reaches the far side
	struct FireIce
	{
		static constexpr float FireReachM = 10.f, FireConeDeg = 50.f;
		static constexpr float FormSeconds = 3.f, HoldSeconds = 20.f, MeltSeconds = 2.f, DripWarn = 4.f;
		static constexpr float HintL1 = 45.f;
		enum class EBridge { None, Forming, Solid, Melting };
		struct Events
		{
			bool bPour = false, bFormed = false, bMelt = false, bGone = false, bSolved = false, bMiss = false;
			int Level = 0;
		};
		EBridge Bridge = EBridge::None;
		float T = 0.f, Seconds = 0.f;
		bool bArmed = false, bSolved = false;
		int Pours = 0, Misses = 0;
		TimedHints Hints;
		void Arm(HintLadder::ESetting S);
		// FIRE; bFallInReach: the fall within FireReachM and FireConeDeg of Arin's facing
		Events OnFire(bool bFallInReach);
		// Arin fell short trying to jump the gap (a wrong try the game answers: the checkpoint is a step back)
		void OnFellShort() { ++Misses; }
		Events OnReachedFar();
		Events Tick(float Dt, bool bActive, bool bArinOnBridge);
		// collision is on once the bridge has frozen through, until it starts to drip away
		bool IsWalkable() const { return Bridge == EBridge::Solid; }
		// how much of the arch is there (0..1): grows while forming, shrinks while melting
		float Grown() const;
		// the drips in its last DripWarn seconds (0..1)
		float Dripping() const { return Bridge == EBridge::Solid && T > HoldSeconds - DripWarn ? (T - (HoldSeconds - DripWarn)) / DripWarn : 0.f; }
		void ForceSolve() { bSolved = true; Bridge = EBridge::Solid; T = 0.f; }
	};

	// P3 · The Three Knots (the Cinderwood, chapter3 beat "seal3"): the black wall is fed by three briar knots on burnt
	// stumps round the clearing; glowing sap lines run from each to a fallen trunk across the middle. A knot burned
	// stays dead 5 s the first time (then the trunk heaves and sap runs out to it), 1 s after that: every knot grows
	// back while the root-heart under the trunk lives, so speed never solves it. The wall burns and grows back. PULL the
	// trunk aside and FIRE at the heart: the knots and the wall wither together
	struct ThreeKnots
	{
		static constexpr int Count = 3;
		static constexpr float FirstDead = 5.f, Regrow = 1.f, HintL1 = 45.f;
		struct Events
		{
			int Burned = 0;            // knots burned this call (bit per knot)
			int Regrew = 0;            // knots grown back this tick (bit per knot)
			bool bFirstFail = false;   // the first regrowth: the trunk heaves, a bright sap pulse
			bool bWall = false;        // FIRE at the wall: it scorches and grows back
			bool bTrunk = false;       // the trunk dragged aside, the heart bare
			bool bSolved = false;
			bool bMiss = false;        // FIRE at nothing that answers
			int Level = 0;
		};
		bool Dead[Count] = { false, false, false };
		float DeadLeft[Count] = { 0.f, 0.f, 0.f };
		bool bFailShown = false, bTrunkMoved = false, bArmed = false, bSolved = false;
		float Seconds = 0.f;
		int Burns = 0, WallTries = 0;
		TimedHints Hints;
		void Arm(HintLadder::ESetting S);
		// FIRE: which knots are in reach (bit per knot), the wall, the heart (only reachable once the trunk is moved)
		Events OnFire(int KnotsInReach, bool bWallInReach, bool bHeartInReach);
		Events OnPullTrunk();
		Events Tick(float Dt, bool bActive);
		int Alive() const;
		void ForceSolve() { bSolved = bTrunkMoved = true; for (int I = 0; I < Count; ++I) { Dead[I] = true; DeadLeft[I] = 0.f; } }
	};

	// P4 · The Relay Stair (Seyra's temple, chapter3 beat "relay", before the Thornwarden): the gate opens only when the
	// hearth-lamp over it burns. A brazier at the stair's foot feeds a dry briar runner up the gate column, broken where
	// the stair fell; a dry log lies on the ledge under the break. FIRE the brazier: the runner burns up to the break and
	// gutters there. The log, PULLed into the break's cradle, carries the fire across: lit first (FIRE at it), or unlit,
	// catching from the guttering runner. FIRE never reaches the lamp itself
	struct RelayStair
	{
		static constexpr float RunSeconds = 2.5f, CrossSeconds = 1.5f, HintL1 = 60.f;
		struct Events
		{
			bool bBrazier = false, bLogLit = false, bLogMoving = false, bLogPlaced = false;
			bool bReachedGap = false, bCross = false, bSolved = false, bMiss = false;
			int Level = 0;
		};
		bool bBrazierLit = false, bLogLit = false, bLogMoving = false, bLogPlaced = false, bArmed = false, bSolved = false;
		float RunT = -1.f, CrossT = -1.f, Seconds = 0.f;
		int Misses = 0;
		TimedHints Hints;
		void Arm(HintLadder::ESetting S);
		bool AtGap() const { return RunT >= RunSeconds; }
		// FIRE: at the brazier, at the log (where it lies or in the cradle), or up at the lamp (out of reach: a miss)
		Events OnFire(bool bBrazierInReach, bool bLogInReach, bool bLampFaced);
		// PULL the log: it rises into the cradle (the engine animates it, then calls OnLogPlaced)
		Events OnPullLog();
		Events OnLogPlaced();
		Events Tick(float Dt, bool bActive);
		// the runner's burnt length (0..1 of the way up to the break)
		float RunFront() const { return RunT < 0.f ? 0.f : RunT >= RunSeconds ? 1.f : RunT / RunSeconds; }
		// which of the runner's pieces glow while Lit of them have caught: the last two, the rest is burnt black
		static bool FrontGlows(int Piece, int Lit) { return Piece < Lit && Piece >= Lit - 2; }
		void ForceSolve() { bSolved = bLogPlaced = bLogLit = bBrazierLit = true; bLogMoving = false; RunT = RunSeconds; CrossT = CrossSeconds; }
	};

	// the Book's secrets (section 4), found once and kept for good (ULGSaveGame::Secrets; a save from before 1.0.31 has
	// none). Chapter One has three: the star stones of parts II and III (two points of S1's seven) and S2, the Drowned
	// Bell. A shimmer of embers in the air within 5 m says "something is here" without saying what
	struct Secrets
	{
		static constexpr float ShimmerM = 5.f;
		static constexpr int StarPointsInBook = 7;
		static constexpr const char* Star2 = "s1_star2";
		static constexpr const char* Star3 = "s1_star3";
		static constexpr const char* Bell = "s2_bell";
		static bool Known(const std::string& Id) { return Id == Star2 || Id == Star3 || Id == Bell; }
		static bool IsStarPoint(const std::string& Id) { return Id == Star2 || Id == Star3; }
		static bool Shimmer(float DistM, bool bFound) { return !bFound && DistM <= ShimmerM; }
		// the Secrets list as the game reads it: unknown ids and repeats dropped
		static std::vector<std::string> OnLoad(const std::vector<std::string>& Stored);
		static int StarPoints(const std::vector<std::string>& Found);
		// what the find says ("A star point · 2 of 7" / "The Drowned Bell")
		static std::string FoundToast(const std::string& Id, const std::vector<std::string>& FoundIncludingIt);
	};

	// a secret lit by Emberline: a rooted ring (the Bellward rule) whose chain carries FIRE down to what it holds
	struct SecretRing
	{
		TautHold Hold;
		ChainFire Fire;
		bool bFound = false;
		// PULL at the ring; true when the chain went taut
		bool OnPull(float DistM, float OffDeg) { return !bFound && Hold.Hook(DistM, OffDeg); }
		// FIRE: true when the ember starts down the settled chain (an unsettled hold just drops)
		bool OnFire();
		// true on the tick the ember arrives (found)
		bool Tick(float Dt);
	};

	// the chapter-complete card's counts: "Puzzles 3/4 · Secrets 1/3"
	struct PuzzleTally
	{
		// the puzzles and secrets of a Book chapter (One: the hook, P2, P3, P4; the star stones of II and III and S2)
		static std::vector<std::string> PuzzlesOf(int BookChapter);
		static std::vector<std::string> SecretsOf(int BookChapter);
		static int Count(const std::vector<std::string>& Of, const std::vector<std::string>& Have);
		// "" for a chapter with no puzzles yet
		static std::string CardLine(int BookChapter, const std::vector<std::string>& Solved, const std::vector<std::string>& Found);
	};

	struct PuzzleRecord
	{
		std::string Id;
		int Seconds = 0, Level = 0, Taps = 0;
		bool Unaided() const { return Taps == 0; }
	};

	struct PuzzleSave
	{
		// ULGSaveGame::PuzzleVersion as 1.0.29 writes it; 0 is a save from before the puzzles (no puzzle fields)
		static constexpr int Version = 1;
		static constexpr const char* Bellward = "bellward";
		// Chapter One's other three (parts II and III)
		static constexpr const char* FireIce = "p2_fireice";
		static constexpr const char* Knots = "p3_knots";
		static constexpr const char* Relay = "p4_relay";
		// the chapter a puzzle sits in (0: not a puzzle this build knows)
		static int ChapterOf(const std::string& Id);
		// "bellward|142|2|0": id, seconds, highest automatic level, button steps
		static std::string Encode(const PuzzleRecord& R);
		static bool Decode(const std::string& S, PuzzleRecord& Out);
		// the Solved list as the game reads it: nothing from a save before Version, unknown ids and repeats dropped
		static std::vector<std::string> SolvedOnLoad(int StoredVersion, const std::vector<std::string>& Solved);
		static bool IsSolved(const std::vector<std::string>& Solved, const std::string& Id);
		static void MarkSolved(std::vector<std::string>& Solved, const std::string& Id);
		// one record per puzzle in the log: an unaided solve beats an aided one, then the faster one
		static void Log(std::vector<std::string>& Lines, const PuzzleRecord& R);
		// a checkpoint is written: at a chapter's first checkpoint (a New Game, a Chapter Select replay) that chapter's
		// puzzles close again for the new play; the log keeps them
		static void OnCheckpoint(std::vector<std::string>& Solved, int Chapter, const std::string& Checkpoint);
	};
}
