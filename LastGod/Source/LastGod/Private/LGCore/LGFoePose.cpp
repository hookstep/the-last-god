// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// what a foe shows in his opening (LGCore/LGFoePose.h).
#include "LGCore/LGFoePose.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace LGCore::FoePose
{
	namespace
	{
		using B = EBody;
		using M = EMoment;
		constexpr ERole Head = ERole::Head, Stretch = ERole::Stretch, Loop = ERole::Loop, Sway = ERole::Sway, Tail = ERole::Tail;

		// The windows are measured from the clips' raw keys (how high the head is, where the hands are), not seen in the engine.
		// The getting up is the part to look at first: it starts where the head leaves its lowest and ends where he stands. A 1 at
		// the end of a row: his second way of doing it
		constexpr Row Table[] = {
			//  who, when                       part     clip                                from   to     rate  boss  blend
			// Veyr, a later boss: bent double over the hammer, then he wrenches it up; or he hangs on it where it struck, panting
			{ B::Hollow, M::Rest,               Tail,    "Swing_In_Air_120fps",              0.70f, 1.70f, 1.00f, 0.f,   0.15f },
			{ B::Hollow, M::RestHeavy,          Tail,    "Swing3_Return2Idle_Medium",        0.00f, 1.03f, 1.00f, 0.f,   0.10f },
			{ B::Hollow, M::Spent,              Loop,    "Stun_Loop",                        0.00f, 2.03f, 1.00f, 0.f,   0.25f },
			{ B::Hollow, M::Spent,              Tail,    "Swing3_Return2Idle_Medium",        0.30f, 1.03f, 1.50f, 0.f,   0.25f },
			{ B::Hollow, M::Spent,              Sway,    "Swing3_Return2Idle_Medium",        0.00f, 0.35f, 0.50f, 0.f,   0.15f, 1 },
			{ B::Hollow, M::Spent,              Tail,    "Swing3_Return2Idle_Medium",        0.35f, 1.03f, 1.45f, 0.f,   0.f,   1 },
			{ B::Hollow, M::SpentShort,         Loop,    "Stun_Loop",                        0.00f, 2.03f, 1.00f, 0.f,   0.20f },
			{ B::Hollow, M::SpentShort,         Tail,    "Swing3_Return2Idle_Medium",        0.40f, 1.05f, 1.60f, 0.f,   0.22f },
			{ B::Hollow, M::SpentShort,         Sway,    "Swing3_Return2Idle_Medium",        0.00f, 0.35f, 0.60f, 0.f,   0.15f, 1 },
			{ B::Hollow, M::SpentShort,         Tail,    "Swing3_Return2Idle_Medium",        0.35f, 1.05f, 1.70f, 0.f,   0.f,   1 },
			// (his open chest: thrown back with the hollow bare. Bent double he would hide what Arin has to strike)
			{ B::Hollow, M::Chest,              Stretch, "Knock_back",                       0.00f, 2.65f, 1.00f, 0.f,   0.30f },
			{ B::Hollow, M::Chest,              Tail,    "Stun_Loop",                        0.00f, 0.32f, 1.00f, 0.f,   0.30f },
			{ B::Hollow, M::Chest,              Tail,    "Swing3_Return2Idle_Medium",        0.10f, 1.03f, 1.00f, 0.f,   0.30f },
			// (his howl: the arm goes up, then he rears back and the wind goes into the hollow. The hammer comes only at the end)
			{ B::Hollow, M::Gather,             Head,    "Subjugation",                      0.00f, 1.05f, 1.00f, 0.f,   0.25f },
			{ B::Hollow, M::Gather,             Stretch, "Knock_back",                       1.00f, 2.65f, 1.00f, 0.f,   0.35f },
			{ B::Hollow, M::Turn,               Stretch, "Subjugation",                      0.00f, 2.86f, 1.00f, 0.f,   0.20f },
			{ B::Hollow, M::Roar,               Stretch, "Cast",                             0.05f, 1.30f, 1.00f, 0.f,   0.15f },
			{ B::Hollow, M::Reach,              Head,    "Soul_Siphon",                      0.05f, 0.30f, 1.00f, 0.f,   0.15f },
			{ B::Hollow, M::Reach,              Stretch, "Soul_Siphon",                      0.30f, 1.10f, 1.00f, 0.f,   0.f },
			{ B::Hollow, M::Dodge,              Stretch, "Jump_Recovery",                    0.02f, 0.60f, 1.00f, 0.f,   0.08f },
			// Mardun: on one knee over the anchor, then up like a wall. His stun starts in its lowest second. Stuck he heaves at it
			{ B::Mardun, M::Rest,               Tail,    "PrimaryAttack_LA_Recovery",        0.00f, 0.83f, 1.00f, 0.f,   0.10f },
			{ B::Mardun, M::RestHeavy,          Tail,    "PrimaryAttack_RA_Recovery",        0.00f, 0.83f, 1.00f, 0.f,   0.10f },
			{ B::Mardun, M::Spent,              Loop,    "Stun_Idle",                        2.60f, 5.23f, 1.00f, 0.f,   0.25f },
			{ B::Mardun, M::Spent,              Tail,    "PrimaryAttack_RA_Recovery",        0.30f, 0.83f, 1.00f, 0.f,   0.30f },
			{ B::Mardun, M::Spent,              Sway,    "Jump_Land",                        0.16f, 0.32f, 0.25f, 0.f,   0.22f, 1 },
			{ B::Mardun, M::Spent,              Tail,    "Jump_Land",                        0.32f, 0.82f, 1.00f, 0.f,   0.f,   1 },
			{ B::Mardun, M::SpentShort,         Stretch, "Jump_Land",                        0.16f, 0.32f, 1.00f, 0.f,   0.20f },
			{ B::Mardun, M::SpentShort,         Tail,    "Jump_Land",                        0.32f, 0.82f, 1.10f, 0.f,   0.f },
			{ B::Mardun, M::Stuck,              Sway,    "SelectScreen_Emote",               1.00f, 1.55f, 0.60f, 0.f,   0.25f },
			{ B::Mardun, M::Stuck,              Tail,    "SelectScreen_Emote",               1.55f, 1.82f, 0.80f, 0.f,   0.f },
			{ B::Mardun, M::Stuck,              Tail,    "PrimaryAttack_RA_Recovery",        0.56f, 0.83f, 0.95f, 0.f,   0.20f },
			{ B::Mardun, M::Broken,             Loop,    "Stun_Idle",                        2.60f, 5.23f, 1.00f, 0.f,   0.25f },
			{ B::Mardun, M::Broken,             Tail,    "Ultimate_Roar",                    0.27f, 1.40f, 1.00f, 0.f,   0.20f },
			{ B::Mardun, M::Roar,               Stretch, "Ultimate_Roar",                    0.00f, 1.40f, 1.00f, 0.f,   0.15f },
			{ B::Mardun, M::Reach,              Head,    "Cast",                             0.00f, 0.15f, 0.75f, 0.f,   0.15f },
			{ B::Mardun, M::Reach,              Stretch, "Cast",                             0.15f, 0.45f, 1.00f, 0.f,   0.f },
			// the Thornwarden, a later boss: thrown down on one arm, the head hanging, or swaying on his legs with his arms in the dirt; then
			// he heaves head and shoulders up, his feet where they stand (Respawn, from 0.6 s on: before that he falls out of the
			// sky). After a plain blow he only draws his arm back
			{ B::Briar, M::Rest,                Tail,    "Ability_RipNToss_Cancel",          0.00f, 0.46f, 0.62f, 0.f,   0.20f },
			{ B::Briar, M::SpentShort,          Head,    "Ability_Enrage_End",               0.18f, 0.40f, 1.00f, 0.f,   0.22f },
			{ B::Briar, M::SpentShort,          Sway,    "Ability_Enrage_End",               0.40f, 0.90f, 0.90f, 0.f,   0.f },
			{ B::Briar, M::SpentShort,          Tail,    "Respawn",                          0.68f, 1.30f, 1.15f, 0.f,   0.22f },
			{ B::Briar, M::Spent,               Head,    "Ability_Enrage_End",               0.18f, 0.40f, 1.00f, 0.f,   0.25f },
			{ B::Briar, M::Spent,               Sway,    "Ability_Enrage_End",               0.40f, 0.90f, 0.75f, 0.f,   0.f },
			{ B::Briar, M::Spent,               Tail,    "Respawn",                          0.66f, 1.30f, 1.05f, 0.f,   0.25f },
			{ B::Briar, M::Spent,               Loop,    "Stun_Idle",                        1.25f, 3.66f, 1.00f, 0.f,   0.28f, 1 },
			{ B::Briar, M::Spent,               Tail,    "Respawn",                          0.66f, 1.30f, 1.05f, 0.f,   0.30f, 1 },
			{ B::Briar, M::Held,                Head,    "Ability_Enrage_End",               0.15f, 0.40f, 1.00f, 0.f,   0.25f },
			{ B::Briar, M::Held,                Loop,    "Stun_Idle",                        1.35f, 3.66f, 1.00f, 0.f,   0.28f },
			{ B::Briar, M::Held,                Tail,    "Respawn",                          0.62f, 1.30f, 0.90f, 0.f,   0.30f },
			{ B::Briar, M::Roar,                Stretch, "Ability_Energize",                 0.00f, 1.26f, 0.80f, 0.f,   0.20f },
			{ B::Briar, M::Reach,               Head,    "Ability_Energize",                 0.00f, 0.15f, 0.75f, 0.f,   0.15f },
			{ B::Briar, M::Reach,               Stretch, "Ability_Energize",                 0.15f, 0.65f, 1.00f, 0.f,   0.f },
			{ B::Briar, M::Dodge,               Stretch, "TravelMode_Bwd_Start",             0.10f, 0.75f, 1.00f, 0.f,   0.10f },
			// a raider, a Rimeshell, a later boss: his knees give, the sword trails; then he sets its point in the ground and pushes himself up
			// on it, or heaves it over his shoulder as he comes up. (never Ability_R before 0.50: a blow)
			{ B::Ashblade, M::Rest,             Tail,    "PrimaryAttack_A_Slow_Recovery",    0.00f, 0.93f, 1.00f, 0.f,   0.10f },
			{ B::Ashblade, M::RestHeavy,        Tail,    "PrimaryAttack_C_Slow_Recovery",    0.00f, 0.96f, 1.00f, 0.f,   0.10f },
			{ B::Ashblade, M::Spent,            Head,    "Stun_Start",                       0.30f, 0.50f, 1.00f, 0.f,   0.22f },
			{ B::Ashblade, M::Spent,            Loop,    "Stun_Loop",                        0.00f, 2.00f, 1.00f, 0.f,   0.10f },
			{ B::Ashblade, M::Spent,            Tail,    "Ability_R",                        0.85f, 1.25f, 0.94f, 0.75f, 0.25f },
			{ B::Ashblade, M::Spent,            Head,    "Stun_Start",                       0.30f, 0.50f, 1.00f, 0.f,   0.22f, 1 },
			{ B::Ashblade, M::Spent,            Loop,    "Stun_Loop",                        1.00f, 2.00f, 1.00f, 0.f,   0.12f, 1 },
			{ B::Ashblade, M::Spent,            Tail,    "Stun_Start",                       0.50f, 0.16f, 0.80f, 0.66f, 0.12f, 1 },
			{ B::Ashblade, M::Held,             Head,    "Stun_Start",                       0.00f, 0.50f, 1.00f, 0.f,   0.10f },
			{ B::Ashblade, M::Held,             Loop,    "Stun_Loop",                        0.00f, 2.00f, 1.00f, 0.f,   0.10f },
			{ B::Ashblade, M::Held,             Tail,    "Ability_R",                        0.85f, 1.25f, 0.60f, 0.f,   0.25f },
			{ B::Ashblade, M::Guard,            Head,    "Ability_RMB",                      0.50f, 1.05f, 1.00f, 0.f,   0.12f },
			{ B::Ashblade, M::Roar,             Stretch, "Ability_RMB",                      0.00f, 1.20f, 1.00f, 0.f,   0.15f },
			{ B::Ashblade, M::Reach,            Head,    "Ability_RMB",                      0.00f, 0.15f, 0.75f, 0.f,   0.15f },
			{ B::Ashblade, M::Reach,            Stretch, "Ability_RMB",                      0.15f, 0.42f, 1.00f, 0.f,   0.f },
			{ B::Ashblade, M::Stop,             Loop,    "Ability_Q_Targeting",              0.00f, 3.53f, 1.00f, 0.f,   0.30f },
			{ B::Ashblade, M::Dodge,            Stretch, "Jump_Recovery",                    0.05f, 0.55f, 1.00f, 0.f,   0.08f },
			// a raider, a Rimeshell, a later boss: on one knee over the sword lying before him, or bowed over its point in the ground, a
			// hand on his knee, his feet where they stood. (never Ability_R before 0.93: a leap; never Ultimate_Part1 after 0.95:
			// the sword goes up again)
			{ B::Ashguard, M::Rest,             Tail,    "Attack_A_Slow_Recovery",           0.00f, 0.83f, 1.00f, 0.f,   0.12f },
			{ B::Ashguard, M::RestHeavy,        Tail,    "Attack_C_Slow_Recovery",           0.00f, 0.63f, 1.00f, 0.f,   0.10f },
			{ B::Ashguard, M::Spent,            Sway,    "Ability_R",                        1.00f, 1.24f, 0.40f, 0.f,   0.22f },
			{ B::Ashguard, M::Spent,            Tail,    "Ability_R",                        1.24f, 1.70f, 1.15f, 0.88f, 0.f },
			{ B::Ashguard, M::Spent,            Head,    "Ultimate_Part1",                   0.36f, 0.52f, 0.80f, 0.f,   0.22f, 1 },
			{ B::Ashguard, M::Spent,            Sway,    "Ultimate_Part1",                   0.52f, 0.62f, 0.15f, 0.f,   0.f,   1 },
			{ B::Ashguard, M::Spent,            Tail,    "Jump_Recovery",                    0.25f, 0.68f, 1.10f, 0.90f, 0.25f, 1 },
			{ B::Ashguard, M::Held,             Sway,    "Ability_R",                        1.00f, 1.24f, 0.25f, 0.f,   0.25f },
			{ B::Ashguard, M::Held,             Tail,    "Ability_R",                        1.24f, 1.70f, 0.66f, 0.f,   0.f },
			{ B::Ashguard, M::Guard,            Head,    "Deflect_InPlace",                  0.00f, 0.60f, 1.10f, 0.f,   0.05f },
			{ B::Ashguard, M::Roar,             Stretch, "Cast",                             0.05f, 1.10f, 1.00f, 0.f,   0.15f },
			{ B::Ashguard, M::Reach,            Head,    "Cast",                             0.00f, 0.21f, 0.75f, 0.f,   0.15f },
			{ B::Ashguard, M::Reach,            Stretch, "Cast",                             0.21f, 0.70f, 1.00f, 0.f,   0.f },
			{ B::Ashguard, M::Stop,             Stretch, "Ability_Q",                        0.40f, 0.93f, 0.80f, 0.f,   0.25f },
			{ B::Ashguard, M::Dodge,            Stretch, "Jump_Recovery",                    0.05f, 0.70f, 1.00f, 0.f,   0.10f },
			// a raider, a Rimeshell, the later bosses: one knee over the axe, or bent double on it. (never R_Intro before 0.43: it
			// looks like a new blow)
			{ B::Ashmaid, M::Rest,              Tail,    "Primary_Melee_A_slow_Recovery",    0.40f, 1.30f, 1.00f, 0.f,   0.15f },
			{ B::Ashmaid, M::RestHeavy,         Tail,    "Primary_Melee_C_slow_Recovery",    0.30f, 1.20f, 1.00f, 0.f,   0.15f },
			{ B::Ashmaid, M::Spent,             Sway,    "R_Intro",                          0.55f, 1.08f, 0.70f, 0.f,   0.25f },
			{ B::Ashmaid, M::Spent,             Tail,    "R_Intro",                          1.08f, 1.50f, 1.05f, 0.84f, 0.f },
			{ B::Ashmaid, M::Spent,             Head,    "Stun_start",                       0.60f, 1.00f, 1.20f, 0.f,   0.22f, 1 },
			{ B::Ashmaid, M::Spent,             Sway,    "Stun_Idle",                        0.40f, 0.95f, 0.85f, 0.f,   0.15f, 1 },
			{ B::Ashmaid, M::Spent,             Tail,    "R_Intro",                          1.00f, 1.50f, 1.20f, 0.95f, 0.25f, 1 },
			{ B::Ashmaid, M::Held,              Head,    "Stun_start",                       0.40f, 1.00f, 1.00f, 0.f,   0.10f },
			{ B::Ashmaid, M::Held,              Sway,    "Stun_Idle",                        0.20f, 1.20f, 1.35f, 0.f,   0.15f },
			{ B::Ashmaid, M::Held,              Tail,    "R_Intro",                          1.00f, 1.50f, 0.72f, 0.f,   0.25f },
			{ B::Ashmaid, M::Guard,             Head,    "RMB_intro",                        0.30f, 0.83f, 1.00f, 0.f,   0.10f },
			{ B::Ashmaid, M::GuardBroken,       Stretch, "RMB_HitReact",                     0.00f, 1.50f, 1.25f, 0.f,   0.08f },
			{ B::Ashmaid, M::Roar,              Stretch, "Cast",                             0.00f, 1.30f, 1.00f, 0.f,   0.15f },
			{ B::Ashmaid, M::Reach,             Head,    "Cast",                             0.00f, 0.24f, 0.90f, 0.f,   0.15f },
			{ B::Ashmaid, M::Reach,             Stretch, "Cast",                             0.24f, 0.71f, 1.00f, 0.f,   0.f },
			{ B::Ashmaid, M::Stop,              Head,    "RMB_intro",                        0.00f, 0.60f, 1.00f, 0.f,   0.15f },
			{ B::Ashmaid, M::Stop,              Stretch, "RMB_intro",                        0.60f, 0.83f, 1.00f, 0.f,   0.f },
			{ B::Ashmaid, M::Dodge,             Stretch, "Jog_Bwd_Start",                    0.05f, 0.60f, 1.00f, 0.f,   0.10f },
			// the mannequin's: clips that ship already. The shield comes up before it strikes, and stays up while he stands
			{ B::Shieldbearer, M::Rest,         Tail,    "OverhandThrow",                    0.45f, 1.33f, 0.95f, 0.f,   0.25f },
			{ B::Shieldbearer, M::Rest,         Tail,    "Sword_Regular_B_Rec",              0.42f, 0.95f, 0.80f, 0.f,   0.22f, 1 },
			{ B::Shieldbearer, M::Spent,        Stretch, "Fixing_Kneeling",                  3.60f, 4.30f, 1.00f, 0.f,   0.30f },
			{ B::Shieldbearer, M::Spent,        Tail,    "Fixing_Kneeling",                  4.30f, 4.78f, 1.20f, 0.f,   0.f },
			{ B::Shieldbearer, M::Spent,        Sway,    "Jump_Land",                        0.16f, 0.33f, 0.30f, 0.f,   0.25f, 1 },
			{ B::Shieldbearer, M::Spent,        Tail,    "Jump_Land",                        0.33f, 0.91f, 1.25f, 0.f,   0.f,   1 },
			{ B::Shieldbearer, M::Held,         Head,    "Fixing_Kneeling",                  3.60f, 3.90f, 1.00f, 0.f,   0.30f },
			{ B::Shieldbearer, M::Held,         Sway,    "Fixing_Kneeling",                  3.90f, 4.30f, 0.70f, 0.f,   0.f },
			{ B::Shieldbearer, M::Held,         Tail,    "Fixing_Kneeling",                  4.30f, 4.78f, 0.80f, 0.f,   0.f },
			{ B::Shieldbearer, M::Guard,        Head,    "Shield_OneShot",                   0.00f, 0.83f, 1.00f, 0.f,   0.06f },
			{ B::Shieldbearer, M::Gather,       Head,    "Shield_OneShot",                   0.00f, 0.15f, 0.80f, 0.f,   0.12f },
			{ B::Shieldbearer, M::Gather,       Stretch, "Shield_OneShot",                   0.15f, 0.50f, 1.00f, 0.f,   0.f },
			{ B::Shieldbearer, M::Stop,         Loop,    "Idle_Shield_Loop",                 0.00f, 2.50f, 1.00f, 0.f,   0.25f },
			{ B::Shieldbearer, M::GuardBroken,  Head,    "Idle_Shield_Break",                0.00f, 0.14f, 1.00f, 0.f,   0.08f },
			{ B::Shieldbearer, M::GuardBroken,  Stretch, "Idle_Shield_Break",                0.14f, 0.42f, 0.36f, 0.f,   0.f },
			{ B::Shieldbearer, M::GuardBroken,  Tail,    "Idle_Shield_Break",                0.42f, 0.75f, 1.20f, 0.f,   0.f },
			{ B::Warden, M::Rest,               Tail,    "OverhandThrow",                    0.45f, 1.33f, 0.95f, 0.f,   0.25f },
			{ B::Warden, M::Rest,               Tail,    "Sword_Regular_B_Rec",              0.42f, 0.95f, 0.80f, 0.f,   0.22f, 1 },
			{ B::Warden, M::Spent,              Stretch, "Fixing_Kneeling",                  3.60f, 4.30f, 1.00f, 0.f,   0.30f },
			{ B::Warden, M::Spent,              Tail,    "Fixing_Kneeling",                  4.30f, 4.78f, 1.20f, 0.f,   0.f },
			{ B::Warden, M::Spent,              Sway,    "Jump_Land",                        0.16f, 0.33f, 0.30f, 0.f,   0.25f, 1 },
			{ B::Warden, M::Spent,              Tail,    "Jump_Land",                        0.33f, 0.91f, 1.25f, 0.f,   0.f,   1 },
			{ B::Warden, M::Held,               Head,    "Fixing_Kneeling",                  3.60f, 3.90f, 1.00f, 0.f,   0.30f },
			{ B::Warden, M::Held,               Sway,    "Fixing_Kneeling",                  3.90f, 4.30f, 0.70f, 0.f,   0.f },
			{ B::Warden, M::Held,               Tail,    "Fixing_Kneeling",                  4.30f, 4.78f, 0.80f, 0.f,   0.f },
			// the archer. The project has no bow clip, but a throw begins as a shot does: his bow is in the left hand, and by
			// 0.20 the left arm is out at the shoulder's height and the right hand a forearm behind it. Drawn slowly it is his
			// draw. After the shot the arms sink, the hand goes back over the shoulder for the next arrow, and comes to the
			// string: that is the end of it (the last part runs backwards)
			{ B::Wickeye, M::Rest,              Tail,    "OverhandThrow",                    0.45f, 1.33f, 0.95f, 0.f,   0.25f },
			{ B::Wickeye, M::Draw,              Head,    "OverhandThrow",                    0.02f, 0.13f, 0.45f, 0.f,   0.15f },
			{ B::Wickeye, M::Draw,              Stretch, "OverhandThrow",                    0.13f, 0.20f, 1.00f, 0.f,   0.f },
			{ B::Wickeye, M::Reload,            Head,    "OverhandThrow",                    0.20f, 0.06f, 0.70f, 0.f,   0.06f },
			{ B::Wickeye, M::Reload,            Stretch, "OverhandThrow",                    0.06f, 0.23f, 0.50f, 0.f,   0.f },
			{ B::Wickeye, M::Reload,            Tail,    "OverhandThrow",                    0.23f, 0.10f, 0.45f, 0.f,   0.f },
			{ B::Wickeye, M::Held,              Head,    "Fixing_Kneeling",                  3.60f, 3.90f, 1.00f, 0.f,   0.30f },
			{ B::Wickeye, M::Held,              Sway,    "Fixing_Kneeling",                  3.90f, 4.30f, 0.70f, 0.f,   0.f },
			{ B::Wickeye, M::Held,              Tail,    "Fixing_Kneeling",                  4.30f, 4.78f, 0.80f, 0.f,   0.f },
			// his hand is in the earth, and he tugs at his own roots; or both his knees are, and he gropes for them
			{ B::Thornling, M::Rest,            Tail,    "OverhandThrow",                    0.45f, 1.33f, 0.95f, 0.f,   0.25f },
			{ B::Thornling, M::Rest,            Tail,    "Sword_Regular_B_Rec",              0.42f, 0.95f, 0.80f, 0.f,   0.22f, 1 },
			{ B::Thornling, M::Spent,           Stretch, "Farm_Harvest",                     0.70f, 1.53f, 1.00f, 0.f,   0.25f },
			{ B::Thornling, M::Spent,           Tail,    "Farm_Harvest",                     1.53f, 2.00f, 1.20f, 0.f,   0.f },
			{ B::Thornling, M::Spent,           Stretch, "Farm_PlantSeed",                   0.95f, 1.80f, 1.00f, 0.f,   0.25f, 1 },
			{ B::Thornling, M::Spent,           Tail,    "Farm_PlantSeed",                   1.80f, 2.30f, 1.20f, 0.f,   0.f,   1 },
			{ B::Thornling, M::Held,            Sway,    "Farm_Harvest",                     0.70f, 1.53f, 0.80f, 0.f,   0.25f },
			{ B::Thornling, M::Held,            Tail,    "Farm_Harvest",                     1.53f, 2.00f, 0.80f, 0.f,   0.f },
			// he grabbed at air and hangs bent over after his own arms, or went down on his hands
			{ B::Drowned, M::Rest,              Tail,    "Zombie_Scratch",                   0.67f, 1.60f, 0.93f, 0.f,   0.22f },
			{ B::Drowned, M::Rest,              Tail,    "OverhandThrow",                    0.45f, 1.33f, 0.95f, 0.f,   0.25f, 1 },
			{ B::Drowned, M::Spent,             Stretch, "Zombie_Scratch",                   0.67f, 1.10f, 1.00f, 0.f,   0.22f },
			{ B::Drowned, M::Spent,             Tail,    "Zombie_Scratch",                   1.10f, 1.50f, 1.00f, 0.f,   0.f },
			{ B::Drowned, M::Spent,             Sway,    "jump_land_hard",                   0.42f, 0.57f, 0.20f, 0.f,   0.25f, 1 },
			{ B::Drowned, M::Spent,             Tail,    "jump_land_hard",                   0.57f, 0.87f, 0.65f, 0.f,   0.f,   1 },
			{ B::Drowned, M::Held,              Sway,    "Zombie_Scratch",                   0.80f, 1.10f, 0.35f, 0.f,   0.25f },
			{ B::Drowned, M::Held,              Tail,    "Zombie_Scratch",                   1.10f, 1.50f, 0.70f, 0.f,   0.f },
			{ B::Drowned, M::Rise,              Stretch, "LayToIdle",                        0.30f, 1.50f, 1.00f, 0.f,   0.f },
		};

		// (None: any body on the mannequin. Only: this blow alone; Count: all of them. The heavy_m the mannequin's heavy key
		// names is three swings, two of them after the blow has counted: sword_m_c is one overhead. Mardun's slam: he drives the
		// anchor down and it stays there, he is bent over it from the blow on; at 1.92 s he has it out)
		struct SwingRow { EBlow Only; Swing S; };
		constexpr SwingRow SwingTable[] = {
			{ EBlow::Count, { B::Hollow,   false, "Foe_Strike", "Swing1_Medium",          0.10f, 0.25f, 1.13f, 0.18f } },
			{ EBlow::Count, { B::Hollow,   true,  "Foe_Heavy",  "Swing3_Medium",          0.10f, 0.22f, 1.13f } },
			{ EBlow::Count, { B::Mardun,   false, "Foe_Strike", "PrimaryAttack_LA",       0.13f, 0.24f, 1.13f } },
			{ EBlow::Count, { B::Mardun,   true,  "Foe_Heavy",  "PrimaryAttack_RA",       0.13f, 0.23f, 1.13f } },
			{ EBlow::Count, { B::Briar,    false, "Foe_Strike", "Attack_Biped_Melee_A",   0.19f, 0.31f, 1.00f } },
			{ EBlow::Slam,  { B::Mardun,   true,  "Pose_SelectScreen_Emote", "SelectScreen_Emote", 0.57f, 0.79f, 5.40f, FallFrom, 1.90f } },
			{ EBlow::Count, { B::Briar,    true,  "Foe_Heavy",  "Ability_RMB_Smash",      0.17f, 0.50f, 1.17f, 0.12f } },
			{ EBlow::Count, { B::Ashblade, false, "Foe_Strike", "PrimaryAttack_A_Slow",   0.04f, 0.18f, 1.20f } },
			{ EBlow::Count, { B::Ashblade, true,  "Foe_Heavy",  "PrimaryAttack_C_Slow",   0.07f, 0.18f, 1.27f } },
			{ EBlow::Count, { B::Ashguard, false, "Foe_Strike", "Attack_A_Med",           0.11f, 0.27f, 0.80f } },
			{ EBlow::Count, { B::Ashguard, true,  "Foe_Heavy",  "Attack_C_Slow",          0.08f, 0.15f, 0.80f } },
			{ EBlow::Count, { B::Ashmaid,  false, "Foe_Strike", "Primary_Melee_A_slow",   0.38f, 0.48f, 1.27f } },
			{ EBlow::Count, { B::Ashmaid,  true,  "Foe_Heavy",  "Primary_Melee_C_slow",   0.25f, 0.38f, 1.13f } },
			{ EBlow::Fire,  { B::Warden,   false, "Pose_OverhandThrow", "OverhandThrow",  0.22f, 0.36f, 1.33f } },
			{ EBlow::Bash,  { B::Shieldbearer, true, "Pose_Shield_Dash", "Shield_Dash",   0.02f, 0.10f, 1.10f } },
			{ EBlow::Grab,  { B::Drowned,  false, "Pose_Zombie_Scratch", "Zombie_Scratch", 0.47f, 0.59f, 1.80f } },
			{ EBlow::Spray, { B::Drowned,  false, "Pose_Zombie_Scratch", "Zombie_Scratch", 0.47f, 0.59f, 1.80f } },
			{ EBlow::Count, { B::None,     false, "Foe_Strike", "sword_m_a",              0.42f, 0.70f, 1.23f } },
			{ EBlow::Count, { B::None,     true,  "Pose_sword_m_c", "sword_m_c",          0.66f, 0.83f, 1.27f } },
		};

		// what a body without rows of its own for a moment shows instead (Count: nothing)
		constexpr EMoment Instead(EMoment X)
		{
			switch (X)
			{
			case M::Threat: case M::Turn: return M::Roar;
			case M::RestHeavy: case M::Spent: case M::Reload: return M::Rest;
			case M::SpentShort: case M::Chest: case M::Stuck: case M::Held: case M::GuardBroken: return M::Spent;
			case M::Broken: return M::Held;
			default: return M::Count;
			}
		}
		constexpr float RaiseMost = 2.f, SwingMost = 2.5f; // (a clip played faster than this is a blur, not a blow)
		constexpr float LeastMove = 0.4f; // (a part drawn out to less than this share of its clip's own speed looks like a picture, or a roar in slow motion)
		float Clamp(float X, float Lo, float Hi) { return X < Lo ? Lo : X > Hi ? Hi : X; }
		// where the clip is a share A of the way through the window
		float Within(const Row& R, float A) { return R.From + (R.To - R.From) * Clamp(A, 0.f, 1.f); }
		// a name out of the game, in whatever spelling a packaged game gives it back
		bool SameName(const char* A, const char* B)
		{
			const auto Low = [](char C) { return C >= 'A' && C <= 'Z' ? static_cast<char>(C - 'A' + 'a') : C; };
			for (; *A && Low(*A) == Low(*B); ++A, ++B) {}
			return Low(*A) == Low(*B);
		}
	}

	EBody BodyOf(const char* Hero, EFoe F)
	{
		if (Hero && *Hero)
		{
			static constexpr struct { const char* N; EBody B; } T[] = { { "Hollow", B::Hollow }, { "Drowned", B::Mardun }, { "Briar", B::Briar }, { "Ashblade", B::Ashblade }, { "Ashguard", B::Ashguard }, { "Ashmaid", B::Ashmaid } };
			for (const auto& R : T) if (SameName(Hero, R.N)) return R.B;
			return B::None; // (a hero body nobody has given clips to: he plays as he did)
		}
		switch (F)
		{
		case EFoe::Wickeye: return B::Wickeye;
		case EFoe::Shieldbearer: return B::Shieldbearer;
		case EFoe::Drowned: return B::Drowned;
		case EFoe::Thornling: return B::Thornling;
		case EFoe::Warden: case EFoe::Raider: case EFoe::Rimeshell: return B::Warden; // (a raider whose own body did not load)
		default: return B::None;
		}
	}
	bool HeroBody(EBody X) { return X >= B::Hollow && X <= B::Ashmaid; }
	const char* NameOf(EBody X)
	{
		static constexpr const char* N[static_cast<int>(B::Count)] = { "", "Hollow", "Drowned", "Briar", "Ashblade", "Ashguard", "Ashmaid", "small Drowned", "Shieldbearer", "Warden", "Wickeye", "Thornling" };
		return X < B::Count ? N[static_cast<int>(X)] : "";
	}
	const char* NameOf(EMoment X)
	{
		static constexpr const char* N[static_cast<int>(M::Count)] = { "none", "rest", "rest_heavy", "spent", "spent_short", "chest", "stuck", "held", "broken", "guard", "guard_broken", "roar", "reach", "stop", "draw", "reload", "rise", "threat", "gather", "turn", "dodge" };
		return X < M::Count ? N[static_cast<int>(X)] : "";
	}
	const Row* Rows(int& N) { N = static_cast<int>(sizeof(Table) / sizeof(Table[0])); return Table; }

	// ---- a pose ----
	float Plan::HeadSeconds() const { float S = 0.f; for (int I = 0; I < N; ++I) if (R[I]->Role == Head) S += Seconds(I); return S; }
	float Plan::TailSeconds() const { float S = 0.f; for (int I = 0; I < N; ++I) if (R[I]->Role == Tail) S += Seconds(I); return S; }
	int Plan::Middle() const { for (int I = 0; I < N; ++I) if (R[I]->Role != Head && R[I]->Role != Tail) return I; return -1; }

	Plan Exactly(EBody X, EMoment When, bool bBoss, int Way)
	{
		Plan P;
		P.bBoss = bBoss;
		if (X == B::None) return P;
		for (const Row& R : Table) if (R.Body == X && R.Moment == When && R.Way == Way && P.N < Plan::Most) P.R[P.N++] = &R;
		return P;
	}
	Plan PlanOf(EBody X, EMoment When, bool bBoss, int Way)
	{
		for (int I = 0; When != M::Count && I < 5; ++I, When = Instead(When))
		{
			Plan P = Exactly(X, When, bBoss, Way);
			if (P.Empty() && Way > 0) P = Exactly(X, When, bBoss, 0);
			if (!P.Empty()) return P;
		}
		return Exactly(B::None, M::None, bBoss, 0);
	}
	int WayOf(EBody X, EMoment When, bool bBoss, int Nth, const char* const* Others, int NOthers)
	{
		if (PlanOf(X, When, bBoss, 1).Way() != 1) return 0;
		const int Mine = (Nth % 2 + 2) % 2;
		int Same[2] = { 0, 0 };
		for (const int W : { 0, 1 })
			for (int I = 0; I < NOthers; ++I)
				if (Others[I] && !std::strcmp(Others[I], PlanOf(X, When, bBoss, W).R[0]->Clip)) ++Same[W];
		return Same[Mine] <= Same[1 - Mine] ? Mine : 1 - Mine;
	}
	void Vary(Plan& P, int FoeId, int Nth)
	{
		if (P.bBoss) return;
		// (three numbers from 0 to 1 that lie far apart for neighbours in the count)
		const auto Of = [&](float A, float C) { const float X = static_cast<float>(FoeId % 1024) * A + static_cast<float>(Nth % 1024) * C; return X - std::floor(X); };
		P.Wait = 0.15f * Of(0.618034f, 0.381966f);
		P.Tempo = 0.92f + 0.2f * Of(0.754878f, 0.569840f);
		P.Beat = Of(0.569840f, 0.754878f);
	}

	Frame Player::Step(float Dt, float Left)
	{
		Frame F;
		if (!bOn) return F;
		Due = Left;
		if (Left <= 0.f) { Stop(); return F; }
		Age += Dt;
		const float HeadS = P.HeadSeconds(), TailS = P.TailSeconds(), In = Age - P.Wait; // (In: since it is his turn to go down)
		if (I < 0 && In < 0.f && Left > TailS) return F;
		const int Mid = P.Middle(), Was = I;
		const bool bUp = Was >= 0 && P.R[Was]->Role == Tail; // (once he gets up he does not go down again)
		int Now = -1;
		float X = Pos;
		if (TailS > 0.f && (bUp || Left <= TailS))
		{
			float After = 0.f; // (the seconds of the parts behind this one)
			for (int K = P.N - 1; K >= 0 && P.R[K]->Role == Tail; --K)
			{
				Now = K;
				if (Left <= After + P.Seconds(K) || K == 0 || P.R[K - 1]->Role != Tail) break;
				After += P.Seconds(K);
			}
			if (bUp && Now < Was) Now = Was;
			const Row& R = *P.R[Now];
			X = Within(R, 1.f - (Left - After) / P.Seconds(Now));
			if (Now == Was && (X - Pos) * (R.To - R.From) < 0.f) X = Pos;
		}
		else if (In < HeadS)
		{
			float Before = 0.f;
			for (int K = 0; K < P.N && P.R[K]->Role == Head; ++K)
			{
				Now = K;
				if (In < Before + P.Seconds(K)) break;
				Before += P.Seconds(K);
			}
			X = Within(*P.R[Now], (In - Before) / P.Seconds(Now));
		}
		else if (Mid >= 0)
		{
			Now = Mid;
			const Row& R = *P.R[Mid];
			const float For = std::max(0.f, Left - TailS); // (what is left of this part)
			const bool bIn = Now != Was;
			if (R.Role == Stretch)
			{
				// (never hurried: with little time it starts nearer its end)
				if (bIn) X = Within(R, 1.f - For * 1.6f / std::max(0.01f, std::fabs(R.To - R.From)));
				else X = Pos + (R.To - Pos) * (Dt / std::max(1e-4f, For + Dt));
			}
			else if (R.Role == Loop)
			{
				X = bIn ? R.From + P.Beat * (R.To - R.From) : Pos + Dt * R.Rate;
				while (X >= R.To && R.To > 0.f) X -= R.To;
			}
			else
			{
				Way = bIn ? 0.f : Way + Dt;
				const float One = (R.To - R.From) / std::max(0.01f, R.Rate);
				X = R.From + (R.To - R.From) * (0.5f - 0.5f * std::cos(3.14159265f * Way / One));
			}
		}
		else if (TailS > 0.f) return F; // (not yet: whatever he was doing runs on until his moment comes)
		else { Stop(); return F; }      // (a guard, or a pose of heads alone: it is over)

		const Row& R = *P.R[Now];
		F.Part = &R;
		// (from one part into the next inside one clip: more than a picture's worth and it would be a jerk, up to 27 cm of Mardun at
		// size 1, and he is 2.4 times that)
		F.bNew = !Clip || std::strcmp(Clip, R.Clip) != 0 || (Now != Was && std::fabs(X - Shown) > 0.03f);
		if (F.bNew)
		{
			F.Blend = !Clip && R.Blend < 0.18f && Was >= 0 ? 0.18f : R.Blend > 0.f ? R.Blend : 0.15f; // (back after a reel: softly)
			if (R.Role == Tail) F.Blend = std::min(F.Blend, std::max(0.08f, Left * 0.45f));
		}
		F.At = X;
		I = Now;
		Pos = Shown = X;
		Clip = R.Clip;
		return F;
	}
	bool Player::Outlived(float Left) const
	{
		if (!bOn || Due < 0.f || Left <= Due + LongerBy) return false;
		if (Rising())
		{
			float Up = std::fabs(P.R[I]->To - Pos) / P.RateOf(I);
			for (int K = I + 1; K < P.N; ++K) Up += P.Seconds(K);
			return Left - Up > StandMost;
		}
		// not yet: how long the part before his getting up would have to last, and what is left of it to show
		const int Mid = P.Middle();
		const float TailS = P.TailSeconds(), For = Left - TailS - (I >= 0 && I == Mid ? 0.f : std::max(0.f, P.Wait + P.HeadSeconds() - Age));
		if (For <= StandMost) return false;
		if (Mid < 0) return TailS > 0.f; // (at the end of his swing he waits for his ending)
		const Row& R = *P.R[Mid];
		return R.Role == Stretch && std::fabs(R.To - (I == Mid ? Pos : R.From)) < LeastMove * For;
	}
	bool Player::GoesBack(float Left) const
	{
		const float TailS = P.TailSeconds();
		return bOn && I >= 0 && P.R[I]->Role != Tail && TailS > 0.f && Left >= TailS + BackFrom;
	}

	// ---- which one ----
	EMoment PickRest(EFoe F, EBlow W, bool bString, bool bMissed, float T, bool bHeavySwing, bool bRed)
	{
		const EMoment Short = bHeavySwing ? M::RestHeavy : M::Rest;
		if (F == EFoe::Boss)
		{
			if (T < BossShortFrom || !(bString || bRed || FoeBrain::IsRed(W, true) || T >= BossSpentFrom)) return Short;
			return !bMissed ? M::Threat : T < BossSpentFrom ? M::SpentShort : M::Spent;
		}
		if (W == EBlow::WickBolt) return M::Reload;
		// a blow that found him, or his guard, cost its owner nothing: he takes his weapon back and stays dangerous. (A shell's
		// weight, a string, thorns, a shot and a lob always cost something)
		const bool bCost = bMissed || bString || F == EFoe::Rimeshell || W == EBlow::Thorns || W == EBlow::Fire;
		return T >= (bCost ? SpentFrom : 1.6f) ? M::Spent : Short;
	}
	bool Falls(EMoment X) { return X == M::Spent || X == M::SpentShort; }
	EMoment PickOwed(bool bBoss, float Left)
	{
		if (Left < OwedFrom) return M::None;
		return Left >= HeldFrom ? M::Held : bBoss && Left < BossSpentFrom ? M::SpentShort : M::Spent;
	}
	bool Fills(const Plan& P, float Left)
	{
		const float TailS = P.TailSeconds();
		const int Mid = P.Middle();
		if (P.Empty() || TailS <= 0.f) return false;
		if (Mid < 0) return Left <= P.HeadSeconds() + TailS + StandMost;
		const Row& R = *P.R[Mid];
		return Left >= TailS + BackFrom && (R.Role != Stretch || std::fabs(R.To - R.From) >= LeastMove * (Left - TailS - P.HeadSeconds()));
	}
	EMoment Back(EBody X, EMoment When, bool bBoss, bool bHeavySwing, float Left)
	{
		if (Left < BackFrom) return M::None;
		const EMoment Up = bHeavySwing ? M::RestHeavy : M::Rest;
		for (const EMoment Now : { When, Up, PickOwed(bBoss, Left), M::Held }) if (Now != M::None && Fills(PlanOf(X, Now, bBoss), Left)) return Now;
		return Up;
	}
	EMoment Anew(EMoment When, bool bBoss, float Left)
	{
		if (When == M::Chest || When == M::Stuck || When == M::Broken || When == M::GuardBroken || When == M::Reload) return When; // (if it fills his time: Back)
		const EMoment Now = PickOwed(bBoss, Left);
		return Now == M::None ? M::Rest : Now;
	}

	// ---- the swing on its blow ----
	const Swing* Swings(int& N)
	{
		static Swing All[sizeof(SwingTable) / sizeof(SwingTable[0])];
		N = 0;
		for (const SwingRow& R : SwingTable) All[N++] = R.S;
		return All;
	}
	const Swing* SwingOf(EBody X, EBlow W, bool bHeavy)
	{
		if (X == B::None || W == EBlow::WickBolt) return nullptr;
		for (const SwingRow& R : SwingTable) if (R.Only == W && R.S.Body == X) return &R.S;
		const EBody Whose = HeroBody(X) ? X : B::None;
		for (const SwingRow& R : SwingTable) if (R.Only == EBlow::Count && R.S.Body == Whose && R.S.bHeavy == bHeavy) return &R.S;
		return nullptr;
	}
	float StrokeS(const Swing& S, float Size)
	{
		const float Own = S.Land - S.Down;
		return Size <= 1.05f ? Own : Clamp(Own * std::sqrt(Size), 0.12f, std::max(0.30f, Own));
	}
	SwingStart StartSwing(const Swing& S, float Lead, float Size)
	{
		SwingStart Out;
		const float Stroke = StrokeS(S, Size), Raise = Lead - Stroke;
		if (Raise <= 0.f) { Out.From = std::max(0.f, S.Land - std::max(0.f, Lead)); return Out; }
		// the weapon goes up through the tell and is there for the flash: in a long one it is no quicker up, or it would stand in
		// the air like a picture. With little time it starts part of the way up: never a blur
		Out.Rate = std::min(RaiseMost, S.Down / Raise);
		Out.From = std::max(0.f, S.Down - Out.Rate * Raise);
		Out.Blend = Clamp(std::max(0.6f * Raise, Raise - 0.28f), 0.06f, 0.9f);
		return Out;
	}
	float SwingRate(const Swing& S, float At, float Left, float Size)
	{
		if (Left <= 0.f || At >= S.Land) return 1.f;
		const float Stroke = StrokeS(S, Size);
		if (At < S.Down && Left > Stroke) return std::min(SwingMost, (S.Down - At) / (Left - Stroke));
		return Clamp((S.Land - At) / Left, 0.5f, SwingMost);
	}

	// ---- killed on his knees ----
	int PartOf(const char* Bone)
	{
		if (!std::strcmp(Bone, "pelvis") || !std::strcmp(Bone, "head")) return 2;
		// (nothing behind the number or the side: no spine_cloth_bk_l_01, no lowerarm_twist_01_l)
		const auto After = [Bone](const char* What) { const size_t L = std::strlen(What); return std::strncmp(Bone, What, L) ? nullptr : Bone + L; };
		for (const char* K : { "spine_0", "neck_0" }) if (const char* R = After(K)) return *R >= '1' && *R <= '9' && !R[1] ? 2 : 0;
		for (const char* K : { "clavicle_", "upperarm_", "lowerarm_", "hand_", "thigh_", "calf_", "foot_" }) if (const char* R = After(K)) return (*R == 'l' || *R == 'r') && !R[1] ? 1 : 0;
		return 0;
	}
	float Lean::Deg() const { return std::sqrt(X * X + Y * Y); }
	float Topple::Seconds(float Size) { return 0.5f * std::sqrt(std::max(1.f, Size)); }
	Lean Topple::At(float Gone) const { return { From.X + (To.X - From.X) * Gone, From.Y + (To.Y - From.Y) * Gone }; }
	float Topple::Up(float Gone) const
	{
		const float A = Clamp(Gone, 0.f, 1.f) * static_cast<float>(Steps - 1);
		const int I = std::min(static_cast<int>(A), Steps - 2);
		return Raised[I] + (Raised[I + 1] - Raised[I]) * (A - static_cast<float>(I));
	}
	namespace
	{
		struct Span { float Top = -1e9f, Low = 1e9f, Limb = 1e9f; };
		Span Turned(const Joint* J, int N, Lean L)
		{
			const float Deg = L.Deg(), C = std::cos(Deg * 0.0174533f), S = Deg > 0.01f ? std::sin(Deg * 0.0174533f) / Deg : 0.f;
			Span A;
			for (int K = 0; K < N; ++K)
			{
				const float Z = J[K].Z * C - (J[K].X * L.X + J[K].Y * L.Y) * S;
				if (!J[K].bTrunk) { A.Limb = std::min(A.Limb, Z); continue; }
				A.Top = std::max(A.Top, Z);
				A.Low = std::min(A.Low, Z);
			}
			return A;
		}
	}
	Topple ToppleOf(const Joint* J, int N, Lean From, Lean Away)
	{
		const float Reel = From.Deg(), Now = Turned(J, N, From).Top;
		Lean Ways[5] = { Away, { -Away.Y, Away.X }, { Away.Y, -Away.X }, { -Away.X, -Away.Y } };
		int NWays = 4;
		if (Reel > 10.f) Ways[NWays++] = { From.X / Reel, From.Y / Reel };
		Topple Best;
		float Least = 1e9f;
		for (int W = 0; W < NWays; ++W)
			for (const float Deg : { 45.f, 60.f, 75.f, 85.f })
			{
				Topple T;
				T.From = From;
				T.To = { Ways[W].X * Deg, Ways[W].Y * Deg };
				float High = Now, End = Now;
				for (int I = 1; I < Topple::Steps; ++I)
				{
					const Span A = Turned(J, N, T.At(static_cast<float>(I) / static_cast<float>(Topple::Steps - 1)));
					T.Raised[I] = std::max(0.f, std::max(Topple::TrunkCm - A.Low, -Topple::LimbCm - A.Limb));
					End = A.Top + T.Raised[I];
					High = std::max(High, End);
				}
				// (his head does not come up on the way over: 1.0.49's rule)
				const float Bad = (High - Now) * 4.f + End - (W == 4 ? Topple::KeepCm : 0.f);
				if (Bad < Least) { Least = Bad; Best = T; }
			}
		return Best;
	}

	// ---- on foot ----
	bool Prowls(EFoe F, float WantMps, float DistM, bool bHeldBack)
	{
		switch (F)
		{
		case EFoe::Raider: case EFoe::Rimeshell: case EFoe::Shieldbearer: case EFoe::Thornling: case EFoe::Drowned: break;
		default: return false; // (the lantern and the bow stay upright, and a boss never stoops to him)
		}
		// (the crouched clips go 2 m/s, and the driver plays them up to 1.4 times as fast. The Drowned come at 3.0: they shuffle)
		return WantMps > 0.3f && WantMps <= (F == EFoe::Drowned ? 3.05f : ProwlMostMps) && (bHeldBack || DistM <= ProwlFromM);
	}
	bool Prowl::Step(bool bNow, float WantMps, float Dt)
	{
		For = bNow == bOn ? 0.f : For + Dt;
		if (For >= (!bOn ? DownS : WantMps <= 0.3f ? StandS : UpS)) { bOn = bNow; For = 0.f; }
		return bOn;
	}
	float LessonPace::Step(float Dt, int FoeId, float OffDeg, float LessDeg, float MoreDeg)
	{
		if (Side == 0.f)
		{
			// away from whoever is close, else back to the middle of the picture; of two in the middle one goes each way
			Side = LessDeg < RoomDeg && LessDeg <= MoreDeg ? -1.f : MoreDeg < RoomDeg ? 1.f : OffDeg > 20.f ? 1.f : OffDeg < -20.f ? -1.f : FoeId % 2 ? 1.f : -1.f;
			T = 0.6f * static_cast<float>(FoeId % 4); // (and they do not all stop at once)
		}
		T += Dt;
		const float Ahead = Side > 0.f ? LessDeg : MoreDeg, Behind = Side > 0.f ? MoreDeg : LessDeg;
		const bool bOut = OffDeg * Side < -ArcDeg, bBlocked = Ahead < RoomDeg && Behind > Ahead;
		if (!bStop)
		{
			if (T < WalkS && Ahead >= NearDeg && !(T >= LeastS && (bOut || bBlocked))) return Side * Mps;
			bStop = true;
			T = 0.f;
		}
		else if (T >= StopS)
		{
			bStop = false;
			T = 0.f;
			if (bOut || (bBlocked && OffDeg * -Side >= -ArcDeg)) Side = -Side;
			return Side * Mps;
		}
		return 0.f;
	}
}
