// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Story / Warrior, chosen once at New Game and changeable in Settings
// (ULGSettingsSave::Difficulty, a file written before 1.0.31 loads 0 = Story). Engine-free so Tests checks it.
//   Story    the fights exactly as 1.0.30 tuned them (every scale 1, the 0.2 s parry window)
//   Warrior  foes hit harder (x1.25, the caps raised with them so a capped boss blow still grows), last longer (x1.2,
//            bosses x1.15), wind up a little quicker and recover sooner (they press), and the parry window is tighter
// 1.0.39 (a player who finished Book One: the foes were too easy): a third mode above Warrior.
//   Godslayer  foes hit x1.6 (the caps with them), last x1.5 (bosses x1.4), wind up quicker still (never under 0.5 s),
//            recover and come again sooner, two may swing at once (a third threat with an archer), chain a second blow
//            more often (a boss one swing in three), the parry window is 0.12 s, and the fallen drop half the heartwood
// Story and Warrior play exactly as before: every number Godslayer adds is 1 (or the old constant) for them.
#pragma once

#include <cmath>
#include <string>

namespace LGCore
{
	struct Difficulty
	{
		enum class EMode { Story = 0, Warrior = 1, Godslayer = 2 };
		static constexpr int Count = 3;

		// the settings save's number: 1 is Warrior, 2 Godslayer, anything else (0, an old file's missing field) Story.
		// A build from before Godslayer reads a 2 as Story (its FromSave knew only 1), so a file carried back still loads
		static EMode FromSave(int Value) { return Value == 1 ? EMode::Warrior : Value == 2 ? EMode::Godslayer : EMode::Story; }
		static int ToSave(EMode M) { return M == EMode::Warrior ? 1 : M == EMode::Godslayer ? 2 : 0; }
		// Settings and the pause menu step through the three (Dir < 0: back), round and round
		static EMode Next(EMode M, int Dir = 1) { return FromSave((ToSave(M) + (Dir < 0 ? Count - 1 : 1)) % Count); }
		static const char* Name(EMode M) { return M == EMode::Warrior ? "Warrior" : M == EMode::Godslayer ? "Godslayer" : "Story"; }
		// -devDifficulty=story|warrior|godslayer (or 0|1|2), any case: the save's number, -1 when it is none of them
		static int FromName(const char* Text);
		// one line under each choice on the New Game card, and the card's whole text (each mode's line, then CardBody)
		static const char* Blurb(EMode M);
		// "too easy"): the New Game card marks Warrior as the recommended mode and opens on its row; Story stays the
		// first row and plays exactly as before
		static constexpr EMode Recommended = EMode::Warrior;
		static std::string CardRow(EMode M) { return std::string(Name(M)) + (M == Recommended ? " (recommended)" : ""); }
		static std::string CardText();
		// the New Game card's own title and its question
		static constexpr const char* CardTitle = "How do you want to fight?";
		static constexpr const char* CardBody = "You can change this any time in Settings. Your progress is always kept.";
		// the card is asked once, at the first New Game after the update (bAsked = ULGSettingsSave::bDifficultyAsked)
		static bool ShouldAsk(bool bAsked) { return !bAsked; }

		// where a player finds it. The row's label is the same on the Settings page and the pause menu
		// ("Difficulty   < Warrior >": either half of it steps to the next mode), and Settings says what the mode in use does
		static constexpr const char* RowLabel = "Difficulty";
		// Settings: "Difficulty   < Story 1/3 >" (a setting row: the "   <" is what the menu reads as one)
		static std::string SettingsRow(EMode M);
		// the pause menu: "Difficulty: Story" (a plain row: a pick opens Settings on the row above)
		static std::string PauseRow(EMode M);
		static const char* SettingsLine(EMode M);
		// the title page's one-time row once Book One is finished on Story or Warrior ("" on Godslayer: nothing harder)
		static const char* HarderHint(EMode M);
		static bool ShowHarderHint(bool bBookOneDone, EMode M, bool bSeen) { return bBookOneDone && !bSeen && M != EMode::Godslayer; }

		// a foe's blow on Arin (before the chapter curve rounds and caps it)
		static float DamageScale(EMode M) { return M == EMode::Warrior ? 1.25f : M == EMode::Godslayer ? 1.6f : 1.f; }
		// the caps (12% / 25% / 30% of Arin's health) grow with the blows on Warrior and Godslayer
		static float CapScale(EMode M) { return DamageScale(M); }
		// a foe's health at spawn (a Godslayer boss x1.6, was 1.4: the bot lost no life to five of the nine bosses on
		// it)
		static float HealthScale(EMode M, bool bBoss) { return M == EMode::Warrior ? (bBoss ? 1.3f : 1.2f) : M == EMode::Godslayer ? (bBoss ? 1.6f : 1.5f) : 1.f; }
		// a wind-up's length (never under MinWindup: every blow stays readable)
		static float WindupScale(EMode M) { return M == EMode::Warrior ? 0.9f : M == EMode::Godslayer ? 0.8f : 1.f; }
		static constexpr float MinWindup = 0.5f;
		static float Windup(EMode M, float Seconds);
		// the pause after a swing before the foe comes again
		static float RecoverScale(EMode M) { return M == EMode::Warrior ? 0.8f : M == EMode::Godslayer ? 0.65f : 1.f; }
		// the parry window that opens on a guard press (Story keeps 1.0.30's 0.2 s)
		static float ParryWindow(EMode M, float Base) { return M == EMode::Warrior ? Base * 0.7f : M == EMode::Godslayer ? Base * 0.6f : Base; }

		// ---- Godslayer only (Story and Warrior: 1, or the constant they always had) ----
		// the gap after a strike before the next blow of its slot (LGCore::StrikeGap)
		static float GapScale(EMode M) { return M == EMode::Godslayer ? 0.6f : 1.f; }
		// how many melee foes may press at once, and the most threats (wind-ups and strikes, the boss and an archer
		// included) at one time (LGCore::TokenRules; 1 and 2 are 1.0.29's)
		static int MeleeSlots(EMode M) { return M == EMode::Godslayer ? 2 : 1; }
		static int ThreatCap(EMode M) { return M == EMode::Godslayer ? 3 : 2; }
		// (foes stood in front of Arin, drifted left and right and never attacked): the
		// pressing foes (lg.FoeAggro 1). Two melee foes press at once on Story and Warrior (the second 0.4 s behind the
		// first), three on Godslayer; the cap of threats grows by one with them (an archer still fits). The rest wait
		// closer and circle less (AggroStrafe), and come in sooner after a blow (AggroGapScale)
		static int AggroMeleeSlots(EMode M) { return M == EMode::Godslayer ? 3 : 2; }
		static int AggroThreatCap(EMode M) { return M == EMode::Godslayer ? 4 : 3; }
		static float AggroGapScale(EMode M) { return M == EMode::Godslayer ? 0.5f : M == EMode::Warrior ? 0.75f : 0.85f; }
		static constexpr float AggroStrafe = 0.35f;   // (waiting foes circled at 0.7)
		static constexpr float AggroRingIn = 0.4f;    // metres closer than the ring (2.5-3.5 m: 2.1-3.1 m)
		// ---- (foes attack freely): lg.FoeAggro 2, the unleashed foes. No attack slots and no cap of threats on any difficulty: every foe in
		// reach attacks on its own clock (its recovery), and nobody waits on a shared gap. Nobody circles: a foe out of reach
		// runs in and commits, and foes near Arin spread round him (they surround and flank instead of queuing in front).
		// What stays: every wind-up's tell (the glow and the sound) and the off-screen red arrow, so a hit can be read
		static bool Unleashed(int AggroLevel) { return AggroLevel >= 2; }
		// a foe's pause after its blow, of the one it had (Story 0.6, Warrior 0.5, Godslayer 0.35)
		static float UnleashedRecover(EMode M) { return M == EMode::Godslayer ? 0.35f : M == EMode::Warrior ? 0.5f : 0.6f; }
		// wind-ups: Story as before, Warrior x0.85, Godslayer x0.7 and the shortest floor (0.45 s; 0.5 s on the others)
		static float UnleashedWindupScale(EMode M) { return M == EMode::Godslayer ? 0.7f : M == EMode::Warrior ? 0.85f : 1.f; }
		static float UnleashedMinWindup(EMode M) { return M == EMode::Godslayer ? 0.45f : MinWindup; }
		static float UnleashedWindup(EMode M, float Seconds, float Pace);
		// combos: the chance a regular foe strings blows, and the most blows after the first (Story 1, Warrior 2, Godslayer 3)
		static float UnleashedComboChance(EMode M) { return M == EMode::Godslayer ? 0.8f : M == EMode::Warrior ? 0.6f : 0.45f; }
		static int UnleashedComboMax(EMode M) { return M == EMode::Godslayer ? 3 : M == EMode::Warrior ? 2 : 1; }
		// how many follow-up blows a combo gets: Roll in [0,1) picks 1..ComboMax evenly
		static int ComboBlows(EMode M, double Roll);
		// a delayed swing: the wind-up held a beat longer (the tell runs on), so a dodge or a guard mashed on the tell goes
		// early. Never on a punish (below)
		static float DelayedSwingChance(EMode M) { return M == EMode::Godslayer ? 0.35f : M == EMode::Warrior ? 0.25f : 0.15f; }
		static constexpr float DelayedSwingExtra = 0.35f;
		// aggression rises as the group thins: the pace (x recovery and wind-up) with this many regular foes standing
		static float ThinningPace(int Alive) { return Alive <= 1 ? 0.65f : Alive == 2 ? 0.8f : Alive == 3 ? 0.9f : 1.f; }
		// a regular foe's guard: struck by a light blow at least GuardFresh after the last one (a masher's blows come ~1 s
		// apart, and fell between a 0.9 s string and a 1 s fresh guard: neither ever fired) while
		// it is closing in and facing Arin, it may turn the blow aside and strike back at once. Never in the opening village
		// fight, never a heavy, a power move, fire or a launch, never while it attacks, recovers, reels or flies. A string
		// that lands keeps landing: mashing into a fresh foe is what it punishes
		static float GuardChance(EMode M) { return M == EMode::Godslayer ? 0.4f : M == EMode::Warrior ? 0.3f : 0.2f; }
		static constexpr float GuardFresh = 0.6f;
		static constexpr float GuardTakes = 0.1f;   // of the blow, through the guard
		// what a blow takes through the guard, and whether the guard holds it. One that would take his last health does
		// not: the blow lands whole and he dies of it like any other, so that his death is always told
		static float ThroughGuard(float Blow) { return std::floor(Blow * GuardTakes + 0.5f); }
		static bool GuardHolds(float Health, float Blow) { return ThroughGuard(Blow) < Health; }
		// a punish: Arin heals (a heartwood orb) or swings at nothing near a foe, and that foe comes in from as far as
		// PunishReach with a quicker wind-up (x PunishWindup) and no delay
		static constexpr float PunishReach = 4.1f;
		static constexpr float PunishWindup = 0.8f;
		static constexpr float OpeningAfterHeal = 0.8f;
		// a whiff: Arin's string is on and this foe has not been struck for this long
		static constexpr float WhiffAfter = 0.6f;

		// ---- defense (a foe under blows only stood and took them). A
		// regular foe struck again and again (each blow within ComboGap of the last) meets the next blow once ComboBreakAfter
		// have landed: it guards, rolls away, steps back or steps aside by its role, then strikes back. Never while it is
		// thrown, down, held, open to a grab or its poise is broken (what the player earned is kept), never in the opening
		// village fight. A guard turns a light blow; a heavy blow breaks it (the foe reels open). Bosses keep their armour
		// against light blows (they never reel from them) and, after BossBreakAfter in a row, cut their recovery short and
		// answer at once, armoured against a heavy for BossArmour seconds
		enum class EDefense { None, Guard, Roll, BackStep, SideStep };
		enum class ERole { Fodder, Skirmisher, Brute, Ranged, Elite };
		static int ComboBreakAfter(EMode M) { return M == EMode::Godslayer ? 2 : 3; }
		static float ComboBreakChance(EMode M) { return M == EMode::Godslayer ? 0.95f : M == EMode::Warrior ? 0.9f : 0.8f; }
		static constexpr float ComboGap = 1.6f;
		// an elite reeled once stands through every blow but a power move, fury or a wall for this long (it reeled 40-50%
		// of the Raincaller Captain's fight under a masher, 2-4 attacks a minute)
		static constexpr float EliteArmour = 2.5f;
		static constexpr float EliteMaxReel = 1.2f; // (under the 1.6 s poise-break reel, renewed a frame before it ends)
		static int BossBreakAfter(EMode M) { return M == EMode::Godslayer ? 3 : M == EMode::Warrior ? 4 : 5; }
		static constexpr float BossArmour = 1.5f;
		// the role's answer for a roll in [0,1): fodder guards or steps, a skirmisher steps aside or rolls, a brute guards,
		// the ranged back off, an elite guards or sidesteps
		static EDefense PickDefense(ERole R, double Roll);
		// how an evasion moves the body (m/s for Seconds; untouchable meanwhile) and the guard's share of a light blow
		static float EvadeSpeed(EDefense D) { return D == EDefense::Roll ? 7.5f : D == EDefense::SideStep ? 6.5f : D == EDefense::BackStep ? 6.f : 0.f; }
		static constexpr float EvadeSeconds = 0.32f;
		// between blows a regular foe sometimes repositions: one quick step aside as its recovery ends (not a circling idle)
		static constexpr float RepositionChance = 0.35f;
		static constexpr float RepositionSpeed = 4.5f;
		static float UnleashedSpeed(EMode M) { return M == EMode::Godslayer ? 1.25f : M == EMode::Warrior ? 1.15f : 1.1f; }
		// (on the iPhone 16: chasing foes at 6.21 m/s, the speed gate's p95 at 621 cm/s): a foe's run
		// with the Unleashed boost on it is held to MaxChaseMps, under Arin's 5.9 m/s jog, so he can still outrun what
		// chases him and the charge reads as a charge, not a slide
		static constexpr float MaxChaseMps = 5.4f;
		static float ChaseMps(float BaseMps, EMode M, bool bUnleashed) { const float V = BaseMps * (bUnleashed ? UnleashedSpeed(M) : 1.f); return V < MaxChaseMps ? V : MaxChaseMps; }

		// a second melee foe starts its wind-up only this long after the first began (two blows never land as one)
		static constexpr float SecondBlowAfter = 0.4f;
		// a regular foe's chance to chain a second blow (35%), and a boss's quick second blow one swing in three
		static float ComboChance(EMode M) { return M == EMode::Godslayer ? 0.55f : 0.35f; }
		static bool BossFollowUp(EMode M) { return M == EMode::Godslayer; }
		static constexpr float BossFollowUpWindup = 0.55f; // (Veyr's own follow-up: slower to read than a raider's 0.42 s)
		// 1.0.40 (Godslayer must be genuinely hard; the chapter bot lost no life to the later bosses or
		// a later boss on it): the held windows a hook opens on the Part 2 bosses (frozen, dragged into the light, blinded, the
		// ledger open) last 0.7 of their time on Godslayer, so a boss is beaten more in the open than while it is held
		static float BossOpenScale(EMode M) { return M == EMode::Godslayer ? 0.7f : 1.f; }
		// the heartwood (healing) orbs of a drop of Count: Godslayer drops half. Carry holds the half owed between drops,
		// so single orbs come every second time (start it at 0; Story and Warrior never touch it)
		static int HeartwoodDrop(EMode M, int Orbs, int& Carry);
	};
}
