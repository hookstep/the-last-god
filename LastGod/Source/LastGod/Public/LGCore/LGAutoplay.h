// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// (the touch assists of mobile shooters): auto-run and auto-attack, engine-free.
//   AutoRun      push the stick past 90% of its ring toward the top and hold it there 0.6 s: the lock icon shows above the
//                stick (Armed); let go and Arin keeps running forward, steering with the camera (Running). The small toggle
//                beside the stick starts and stops it too. Any stick touch, DODGE, a scene or talk line, an interact press,
//                a menu, and the ground ahead (a wall, a ledge, a fall or kill volume) cancel it.
//   AutoAttack   a swipe up on ATTACK, let go: auto-attack locks (a lock glyph and ring on the button). While locked it taps
//                the light chain at its own cadence at the soft-locked foe in reach, and nothing else: never FURY, never FIRE.
//                A tap on ATTACK, DODGE, a stick push that turns away from the target, the target dying with no other foe
//                within 6 m, a scene or a menu stop it.
// The touch layer (LGTouch.cpp) feeds these the facts each frame and does what they say.
#pragma once

namespace LGCore
{
namespace Auto
{
	enum class ECancel : int { None, Stick, Dodge, Scene, Interact, Toggle, Ledge, Wall, Kill, Menu, Disabled, Died, Gesture, TurnedAway, NoFoes };
	const char* CancelName(ECancel C);

	// ---- auto-run ----
	constexpr float RunPushMin = 0.90f;      // the stick's offset as a share of its ring: "past about 90%"
	constexpr float RunConeDeg = 25.f;       // toward the top edge: within this many degrees of straight up
	constexpr double RunHoldSeconds = 0.6;   // held there this long: the lock shows
	// ground probes ahead (cm): a step up or down of at most StepCm is ground; a drop past DropCm, no ground at all, a wall
	// within WallCm, or a kill volume ahead is where it stops
	constexpr float ProbeAheadCm = 240.f, StepCm = 45.f, DropCm = 90.f, WallCm = 100.f; // (a run is 6 m/s: the probe is the braking distance and more)

	enum class ERunState : int { Idle, Armed, Running };
	class AutoRun
	{
	public:
		// one frame. bFinger: a finger is on the stick; Push: its offset over the ring (0..1+); AngleFromUp: degrees off
		// straight up (0 = up, 180 = down); bEnabled: Settings > Controls > Auto-run
		void Tick(double T, bool bFinger, float Push, float AngleFromUp, bool bEnabled);
		// the toggle button beside the stick: starts the run (Armed is skipped), or stops it
		void Toggle(bool bEnabled);
		void Cancel(ECancel Why);
		ERunState State() const { return S; }
		bool Running() const { return S == ERunState::Running; }
		bool LockShown() const { return S != ERunState::Idle; }       // the lock icon above the stick
		float Charge(double T) const;                                 // 0..1 toward the lock while held at the top
		ECancel LastCancel() const { return Last; }
		int Locks() const { return NLocks; }
		int Cancels() const { return NCancels; }
	private:
		ERunState S = ERunState::Idle;
		double HeldSince = -1.0, Now = 0.0;
		ECancel Last = ECancel::None;
		int NLocks = 0, NCancels = 0;
	};

	// a run that stopped moving without the probe naming why (a prop, a fence): "no progress is a wall". It must never
	// fire while Arin is still getting up to speed it arms only after GraceSeconds of running AND once the ground speed
	// has first reached ArmSpeedShare of the run speed; the WindowSeconds window starts there; a montage or root-motion
	// lock (dodge, stagger, a cast) resets the window; a run that never got going stops after NeverStartedSeconds (the
	// input is not reaching him)
	constexpr double GraceSeconds = 1.0, WindowSeconds = 0.6, NeverStartedSeconds = 3.0;
	constexpr float ArmSpeedShare = 0.6f, MinMoveCm = 40.f;
	class RunProgress
	{
	public:
		void Start(double T) { StartedAt = T; bArmed = false; WindowAt = -1.0; }
		// true when the run has made no progress (see above); call every frame of a run
		bool Tick(double T, float X, float Y, float SpeedCmS, float RunSpeedCmS, bool bLocked);
		bool Armed() const { return bArmed; }
	private:
		double StartedAt = 0.0, WindowAt = -1.0;
		bool bArmed = false;
		float MarkX = 0.f, MarkY = 0.f;
	};

	// what the ground ahead says about a step of ProbeAheadCm: bGround false = no floor found under the probe; DropCm the
	// fall from Arin's feet to the floor found (negative = a step up); bWall = something blocks the capsule within WallCm;
	// bKill = a kill volume or the chapter's kill height is at or under the floor found. None = clear
	ECancel RunStop(bool bGround, float DropCmBelowFeet, bool bWall, bool bKill);

	// ---- auto-attack ----
	constexpr float SwipeUpMin = 70.f;       // units up on ATTACK, let go: the lock (the flick must be mostly vertical)
	constexpr float ReachM = 4.0f;           // swings at a foe within this (the combo's soft lock closes the rest)
	constexpr double CadenceSeconds = 0.32;  // one light tap this often: the chain's own timing takes it from there
	constexpr float OtherFoeM = 6.f;         // the target gone: another foe within this keeps it going
	constexpr float TurnAwayDeg = 100.f;     // a stick push this far off the way to the target stops it
	// ATTACK lifted after a drag: the lock gesture? (TravelUp, TravelSide in units, the finger's age in seconds)
	bool IsLockSwipe(float TravelUp, float TravelSide, double Age);
	struct AttackIn
	{
		bool bTargetAlive = false;
		float TargetM = 1e9f;        // flat distance to the soft-locked foe
		float NearestFoeM = 1e9f;    // the nearest live foe of any kind
		float StickAwayDeg = 999.f;  // the stick's way against the way to the target; 999 = centred
		bool bScene = false, bMenu = false, bDead = false;
	};
	struct AttackOut { bool bSwing = false; ECancel Stop = ECancel::None; };
	class AutoAttack
	{
	public:
		void Lock(bool bEnabled);
		void Stop(ECancel Why);
		bool On() const { return bOn; }
		// one frame: whether to tap the light now, or why it stopped (then Stop is already applied)
		AttackOut Tick(double T, const AttackIn& In);
		ECancel LastCancel() const { return Last; }
		int Swings() const { return NSwings; }
		int Locks() const { return NLocks; }
		// what it may press, ever: IA_Light and nothing else (the tests read this)
		static const char* Action() { return "IA_Light"; }
	private:
		bool bOn = false;
		double LastSwing = -9.0;
		ECancel Last = ECancel::None;
		int NSwings = 0, NLocks = 0;
	};

	// ---- auto-loot: a chest or cache opens itself when Arin stands within 2 m, out of a fight ----
	constexpr float LootM = 2.0f, LootFoeM = 9.f;
	bool LootWants(bool bEnabled, float DistM, bool bOpened, bool bGrounded, bool bBusy, float NearestFoeM);

	// ---- auto-target: the lock passes to the next nearest live foe when the locked one dies ----
	constexpr float NextTargetM = 12.f;
	struct Cand { int Id = -1; float DistM = 1e9f; bool bAlive = true; };
	// the nearest live foe within NextTargetM other than DeadId (the one that just died); -1 when none
	int NextTarget(const Cand* Foes, int N, int DeadId);

	// ---- auto-dodge assist (Story difficulty, optional): a roll in the last part of a foe's telegraph ----
	constexpr float DodgeWindowMax = 0.30f, DodgeWindowMin = 0.08f, DodgeRangeM = 3.5f;
	constexpr double DodgeCooldown = 2.0;
	struct DodgeIn
	{
		bool bEnabled = false, bStory = false, bBusy = false, bFoeFacesMe = false;
		float WindupLeftS = 9.f, FoeM = 99.f;
		double SinceLast = 99.0;
	};
	bool DodgeAssist(const DodgeIn& In);

	// ---- auto-interact: standing still in a prompt for 1 s presses it (optional, default off) ----
	constexpr double InteractHoldSeconds = 1.0;
	class AutoInteract
	{
	public:
		// true once per prompt, InteractHoldSeconds after Arin stood still in it
		bool Tick(double T, bool bEnabled, bool bPromptUp, bool bStill, bool bBusy);
		int Fired() const { return N; }
	private:
		double Since = -1.0;
		bool bDone = false;
		int N = 0;
	};

	// ---- the toggle button's place: beside the stick, in the stick's own zone, above where the floating stick rests ----
	struct Spot { float X, Y, D; };
	Spot ToggleSpot(float W, float H, bool bMirror);
	constexpr float ToggleDiameter = 112.f;
}
}
