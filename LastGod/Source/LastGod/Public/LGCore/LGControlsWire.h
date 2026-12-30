// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the glue between the engine-free controls / guides cores and the Unreal game, kept engine-free so it is tested
// (Tests/LGWireTests.cpp, run by run-controls-tests.sh):
//   Migrate        the settings file on the first 1.0.31 launch: a 1.0.30 (v1) layout loads as the new default, the
//                  scheme, and whether the one-time "new controls" card shows (existing players only)
//   HintTracker    turns what the game sees each frame (fight, health, prompt, Fury, moves used, defeats) into
//                  LGGuides' Struggle counters and picks the hint to show (LGGuides::Pick), learning moves for good
//   MoveOfNote / MoveOfInput   which move a game note ("roll", "parry") or a moveset input ("L L H") is
//   StepLine / StepButton / CardLine   the practice's lines (English or Hinglish) and the in-world one-time cards
//   ControlsPage   Settings / Pause > Controls in the Simple scheme's words
#pragma once

#include "LGCore/LGControls.h"
#include "LGCore/LGGuides.h"

#include <string>

namespace LGCore
{
namespace Wire
{
	// ---- settings migration ----
	enum class EScheme : int { Classic = 0, Simple = 1 };
	struct SettingsIn
	{
		int LayoutVersion = 0;         // 0: a file written before 1.0.31 (or a new install), 2: 1.0.31
		std::string LayoutText;        // Controls::SaveLayout's text
		int Scheme = -1;               // -1: never chosen
		float ButtonScale = 1.f;       // global Button size (kept: it is a preference, not a button's place)
		bool bTutorialDone = false;    // the 1.0.30 practice was played
		bool bHasSave = false;         // a story save exists
		bool bCardSeen = false;        // the "new controls" card was answered
	};
	struct SettingsOut
	{
		int LayoutVersion = 2;
		std::string LayoutText;
		int Scheme = static_cast<int>(EScheme::Simple);
		bool bShowCard = false;        // an existing player on the first 1.0.31 launch: "Use new controls" / "Keep classic"
		bool bChanged = false;         // the file must be written
	};
	SettingsOut Migrate(const SettingsIn& In);
	// the layout a settings file holds (defaults on garbage, the global scale on top)
	Controls::Custom LayoutOf(const std::string& Text);

	// ---- the hints' trigger wiring ----
	inline unsigned Bit(Guides::EMove M) { return 1u << static_cast<int>(M); }
	// a game note (ALGCharacter's action counts, "roll", "parry", "fury_r"...) as the move it shows the player used; -1 none
	int MoveOfNote(const std::string& Note);
	// a moveset input's last press as the move: "L L H" -> Heavy, "L" -> Attack, "hold L" -> Fire (Ember Cyclone on the
	// phone), "E" -> Pull, "hold Q + F" -> Block; -1 none
	int MoveOfInput(const std::string& Input);

	struct Frame
	{
		float Dt = 0.f;
		bool bAlive = true;
		bool bInFight = false;         // a living foe within the fight range
		float HealthFrac = 1.f;
		bool bPromptUp = false;        // a USE prompt is on screen
		bool bFarMarkedFoe = false;    // PULL's bracket is on a foe 5 m+ away
		bool bFuryFull = false;
		bool bHasFire = false, bHasTethers = false;
		bool bBusy = false;            // a cutscene, a menu, the practice, a spoken line
	};
	class HintTracker
	{
	public:
		Guides::HintState St;
		Guides::Struggle S;
		// UsedMask: the moves used this frame (Bit(EMove)); a used move is learned for good and resets its counters
		void Tick(const Frame& F, unsigned UsedMask);
		void OnDeath(Guides::EDeath Cause);
		// the hint to show now (None most of the time); marks it shown
		Guides::EHint Poll(double Now);
		unsigned Learned() const { return St.Learned; }
	private:
		bool bWasFight = false, bFightHeavy = false, bFightFire = false;
	};

	// ---- the practice and the one-time cards ----
	// the practice line for a step, at most 7 words (spec section 6); a repeat (bRetry) leads with "Like this:"
	std::string StepLine(Controls::EStep S, bool bHinglish, bool bRetry);
	// the button a step rings: -1 the stick, -2 none, else a Controls::ETouch
	int StepButton(Controls::EStep S);
	// (Look, the EYE button's card, after the others so the saved bits keep their meaning)
	enum class ECard : int { Use, Jump, Fire, Fury, Powers, AutoRun, AutoAttack, Look, Count };
	// what Ash Fury really does, in one place (Tests/LGWireTests.cpp checks these against LGComboComponent.cpp's
	// FuryDuration / FuryDamage and LGCharacter.cpp's FuryTaken): blows hurt 1.4x, blows taken 0.7x with no stagger, a full
	// bar burns 10 s (the bar drains 10 a second, so a part bar burns less)
	constexpr double FuryDamageMul = 1.4, FuryTakenMul = 0.7, FuryMaxSeconds = 10.0;
	// "+40% damage, 30% less damage taken, 10 s" from the numbers; the activation toast opens "FURY: ", the card "FURY is full: tap it. "
	std::string FuryEffect(double DamageMul, double TakenMul, double Seconds, bool bHinglish, bool bShort = false);
	std::string FuryToast(double Seconds);
	std::string CardLine(ECard C, bool bHinglish);
	// the "new controls" card's text (existing players, first 1.0.31 launch)
	std::string NewControlsCard();

	// ---- a new player's screen shows only the buttons he has been taught ---- RUN (the auto-run toggle), EYE, FURY,
	// FIRE and JUMP stay off the screen until the one-time card that teaches each has fired
	// (ULGSettingsSave::CardsSeen, kept with the settings: once shown, shown for good); the interact button (USE /
	// PULL) shows only with something in reach. ATTACK, DODGE and pause are always there.
	constexpr int HudUndecided = 0;   // a file from before 1.0.45, or a new install not yet looked at
	constexpr int HudNewPlayer = 1;   // buttons appear as they are taught
	constexpr int HudEverything = 2;
	// an install that already has a save, has played a practice or has seen any card keeps every button
	int HudLessonsAtLoad(int Saved, bool bHasSave, bool bTutorialDone, bool bPracticeDone, int CardsSeen);
	// the card that brings a button onto the screen (ECard::Count: none, it is always there)
	ECard CardOf(Controls::ETouch B);
	inline bool CardSeen(int CardsSeen, ECard C) { return (CardsSeen >> static_cast<int>(C)) & 1; }
	// Controls::HudState::Shown. An automated run (the bots, the checks) sees every button: no card fires there
	unsigned HudShown(int HudLessons, int CardsSeen, bool bAutomatedRun);
	// the RUN toggle beside the stick (not a Controls::ETouch): with the auto-run card
	bool HudRunShown(int HudLessons, int CardsSeen, bool bAutomatedRun);
	// Controls::HudState::bUseInReachOnly
	bool HudUseInReachOnly(int HudLessons, bool bAutomatedRun);
	// the EYE card: only for a new player (nobody else gets a new line), once JUMP has been taught, out of a fight, with
	// no prompt up and no other card in the last CardGap seconds
	constexpr double CardGap = 15.0;
	bool LookCardDue(int HudLessons, int CardsSeen, bool bFoeNear, bool bPrompt, bool bPracticeDone, double Now, double LastCardAt);

	// ---- the key a desktop line names is the key that does it ----
	// The move list writes a light blow as L and a heavy one as H; on a keyboard those blows are J and K, and L is the
	// roll. The practice said "Press L (left mouse)" and the Controls page "L / left mouse  light": a player who pressed
	// L rolled. Every line that tells a desktop player what to press now takes the names from here: the default key of
	// each action (Tests/LGWireTests.cpp holds them against ALGCharacter::BuildInput's table), the player's own key
	// where Settings > Key Bindings changed it (LGKeyNames.cpp), or the pad's button when a pad is plugged in
	enum class EInput { Keys, Gamepad, Touch };
	struct KeyNames { std::string Light = "J", Heavy = "K", Roll = "L", Pull = "E", Guard = "Q", Surge = "F", Fury = "R", Jump = "Space", Lock = "Tab"; };
	// "IA_Light" -> "J" (empty: an action with no key of its own)
	std::string DefaultKey(const std::string& Action);
	std::string PadButton(const std::string& Action);
	KeyNames PadNames();
	enum class EPractice { Combo, Pull, DodgeNow };
	std::string PracticeLine(EPractice P, EInput In, const KeyNames& K);
	// the Burned Stone's header keys and the move list's footer, in the same names
	std::string StoneKeysLine(EInput In, const KeyNames& K);
	// the HUD's ember-power labels (guard with light, heavy, surge): "Q+J", "Q+K", "Q+F" on the default keys
	std::string PowerKey(int Power, const KeyNames& K);

	// ---- the Controls page ----
	std::string ControlsPage(bool bTouch, bool bSimple);
	// the desktop page with the keys as they are bound now
	std::string ControlsPageKeys(const KeyNames& K);

	// ---- the auto-target steers the combo (spec 3.4: walk toward a foe and the blows go to him) ----
	// A move's aim (ULGComboComponent::AimTarget): the tap-picked (locked) foe, then the soft target the HUD's corners
	// show, each a step past the move's reach (ExtraM: SoftReachExtraM on the Simple controls, 0 on Classic and for bots);
	// else the nearest foe in front within reach. -1 = none: the swing goes where he faces
	struct AimCand { bool bLocked = false, bSoft = false; float DistM = 0.f, OffDeg = 0.f, Score = 0.f; };
	constexpr float SoftReachExtraM = 1.5f, AimFrontDeg = 91.67f; // (1.6 rad)
	int AimPick(const AimCand* C, int N, float ReachM, float ExtraM);
	// the step a move without a lunge takes toward a picked / soft target standing past its reach (over the move's
	// startup, swept so it never passes through him): what closes the gap to ReachM - 0.5 m, at most ExtraM; 0 for a lunge
	float AimStepM(float DistM, float ReachM, float LungeM, float ExtraM);
}
}
