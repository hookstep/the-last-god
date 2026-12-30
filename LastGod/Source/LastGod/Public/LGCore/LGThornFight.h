// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#pragma once

// 1.0.49. What the Mac
// logs showed: of 20 chapter III runs no Arin who could still die ever killed the Thornwarden. 13 wins came only after the bot
// was made unkillable on its 4th try; attempts 1-3 lasted 12-15 s each. Three faults stacked:
//   Arin died in 4 blows (slam and thorns 28 unblockable on Warrior, the grab 28, the sweep 25; after each tail pull it raged
//   for 6 s with no gap between its attacks), the kill path was nearly closed (the tail only from behind, while the boss kept
//   turning at 258 deg/s in Chase, could grab or vanish out of the window, and repositioned 7-11 times a fight), and the
//   bot burned on a step counter and walked through the boss's capsule to a point behind it.
// The fight now, engine-free (ALGEnemy runs it: LGFoes.cpp, LGBossMovesRuntime.cpp, LGEnemy.cpp; the chapter bot plays it,
// LGChapterBot.cpp; Tests/LGThornFightTests.cpp checks it; Tools/thornwarden_gate.py judges a bot run):
//   BurnsForTail burns (FIRE), each within BurnWindowS of the last, sag the stems: the knot's tail shows for TailOpenS and
//   the boss stands staggered (no turn, no power move) while it does; PULL from its side or back (TakeFromDeg off its nose,
//   within ReachM) tears UnravelShare of its health away and drops a heartwood orb, and only the last of its four strands
//   ends it (Takes); it rages for FuryS after, never two attacks closer than
//   FuryMinGap; it stands and fights (no escapes, circling or vanish), every wind-up shows at least MinTell, its blows hurt
//   less (Warrior lands 15 / 11 / 13 / 13), a roll through the slam or the thorns takes nothing, and blade cuts regrow at
//   RegrowPerS unless it burns

#include <cmath>
#include <cstdio>
#include <string>

namespace LGCore
{
	struct ThornFight
	{
		// ---- its blows (before the difficulty's scale: Warrior x1.25 lands 15 / 11 / 13 / 13) ----
		static constexpr float SlamDamage = 12.f, SweepDamage = 9.f, ThornsDamage = 10.f, GrabDamage = 10.f;
		// every wind-up shows at least this long, on every mode (Godslayer's 0.6 scale took the slam under it)
		static constexpr float MinTell = 0.8f;
		// a roll begun in a wind-up's last RollCountsS beats its blow, the whole blow, as a roll beats
		// Mardun's grab anywhere in its lunge (the blows land after the tell, past the roll's 0.46 s of immunity: of 11 hits
		// on the expert bot, 2 came mid-roll and 5 just after one)
		static constexpr float RollCountsS = 0.5f;
		// the bot (34 side-steps, 10 of 10 grabs caught: every roll spent on its blows, 23 stamina each, none left
		// for its grab): it side-steps a blow only with two rolls of stamina, and with none left (or mid-roll) it jumps its
		// grab in the lunge's last moment (a lifted Arin is not caught: BossMoves::GrabCatches)
		static constexpr float BotStepStamina = 46.f, BotGrabJumpS = 0.2f;
		// the masher beats on the bared tail this long before it rounds to the side and pulls
		static constexpr float BotMashS = 2.f;
		// the masher, this tail window (1-based) and S s into it: beat on it (else play on: round its side and PULL)
		static bool BotMashNow(int MashWindows, int Window, float S) { return MashWindows >= 0 && (Window <= MashWindows || S < BotMashS); }
		// ---- after a defeat (the whole kill path is FIRE and PULL, and a thumb that only strikes has neither). Level:
		// LGCore::Help::Level at this fight (0 on the first
		// try, and always on Godslayer), so the first try is won by burning and pulling or not at all. From level 1 on:
		//   the blade frays the knot: CutForTail of its maximum health cut since the last tail (the cuts that grow back and
		//   those its strands hold off count too; none while it rages) sags the stems as three burns do, and
		//   BlowsToTear blows on the bared tail tear the strand as a PULL does, from any side.
		// Fire is still three times as quick; a blade never makes the strands fewer
		static float CutForTail(int Level) { return Level <= 0 ? 0.f : Level == 1 ? 0.50f : 0.35f; }
		static int BlowsToTear(int Level) { return Level <= 0 ? 0 : Level == 1 ? 8 : 6; }
		static bool BladeSags(int Level, float CutSince, float MaxHealth) { return Level > 0 && MaxHealth > 0.f && CutSince >= CutForTail(Level) * MaxHealth; }
		static bool BladeTears(int Level, bool bTailOpen, int Struck) { return bTailOpen && Level > 0 && Struck >= BlowsToTear(Level); }
		static bool RollBeats(bool bWindup, float TellLeft, bool bRolling) { return bWindup && bRolling && TellLeft <= RollCountsS; }
		// ---- the kill path ----
		static constexpr float FireCooldownS = 4.5f; // ALGCharacter::SurgeFire
		static constexpr float BurnWindowS = 8.f;    // each burn keeps the stack 8 s: 3.5 s past FIRE's cooldown (it had 1.5)
		// b56t: with two burns the expert bot killed it in 26 s; three burns sag its stems (it learns the fire)
		static constexpr int BurnsForTail = 3;
		static constexpr float TailOpenS = 6.f;      // the tail shows and it stands staggered (was 4 s, in Chase)
		static constexpr float TakeFromDeg = 75.f;   // its side counts: Arin at least 105 deg off its nose (FoeFront)
		static constexpr float ReachM = 6.f;         // PULL's reach to the tail
		static constexpr float UnravelShare = 0.30f; // of its maximum health, each pull
		// two heartwood orbs (15 each) at Arin's side each pull (b57j3: one left the expert bot 13 health short in the last
		// cycle; on the true clock its fights run 76-99 s with 109-143 damage taken)
		static constexpr int HeartwoodOnPull = 2;
		// ---- its pace ----
		static constexpr float FuryS = 6.f;          // rages after a pull (6 s as before, now with FuryMinGap between its attacks)
		static constexpr float FuryMinGap = 1.0f;    // never two attacks closer than this while raging (was none)
		static constexpr float AfterGrabGap = 2.0f;  // after its grab
		static constexpr float RegrowPerS = 8.f;     // cut stems grow back unless it burns (was 14/s)
		// the next attack's cooldown while it rages: pulled down to FuryMinGap, never under what is left of AfterGrabGap
		// (the rage's clamp ran every tick and cut the 2 s after its grab to 1 s)
		static float RageCooldown(float Cooldown, float AfterGrabLeft)
		{
			const float Floor = AfterGrabLeft > FuryMinGap ? AfterGrabLeft : FuryMinGap;
			return Cooldown < Floor ? Cooldown : Floor;
		}

		// ---- what the player is told, every pull cycle (on a phone the tail's line read "PULL (PULL)", and after
		// the first pull no line said to burn it again: its bar sat at 5% then 2.5% for pulls 2-4, "it never dies").
		// Keyboard words; LGTouch::Words (LGCore::PhoneWords) names the phone's buttons: (E) PULL, (F) FIRE ----
		enum class EHint { BurnAgain, TailShows, Unravelled, RageSpent, BurnInRage, BladesHeld, StillTorn, TailCut };
		static constexpr float BladeHintEveryS = 8.f, RageHintEveryS = 4.f;
		static std::string Hint(EHint H, int Unravels, int BurnStacks)
		{
			const int Left = UnravelsToKill() - Unravels;
			const int Burns = BurnsForTail - BurnStacks;
			char B[200];
			switch (H)
			{
			case EHint::BurnAgain:
				std::snprintf(B, sizeof(B), "Burn it again (F): %d more and its stems sag", Burns);
				return B;
			case EHint::TailShows: return "The stems sag: the knot's tail shows. Get to its side and pull its tail (E)";
			case EHint::TailCut: return "The stems sag: the knot's tail shows. Pull it (E) or strike it";
			case EHint::Unravelled:
				if (Left == 1) return "It unravels: one strand left. Survive its rage, then burn it (F)";
				std::snprintf(B, sizeof(B), "It unravels: %d strands left. Survive its rage, then burn it (F)", Left);
				return B;
			case EHint::RageSpent:
				std::snprintf(B, sizeof(B), "Its rage is spent: burn it (F) %d times to bare the tail again", BurnsForTail);
				return B;
			case EHint::BurnInRage: return "It rages: fire can't sag its stems yet. Survive, then burn it (F)";
			case EHint::StillTorn:
				if (Left == 1) return "The knot is still torn: one strand left. Burn it (F)";
				std::snprintf(B, sizeof(B), "The knot is still torn: %d strands left. Burn it (F)", Left);
				return B;
			case EHint::BladesHeld: return "Blades can't finish it: burn it (F), then pull its tail (E)";
			}
			return std::string();
		}
		// which hint a burn brings (none while the tail shows: its own line is up)
		static bool HintOnBurn(bool bOpensTail, bool bRaging, bool bTailOpen, EHint& Out)
		{
			if (bTailOpen) return false;
			Out = bOpensTail ? EHint::TailShows : bRaging ? EHint::BurnInRage : EHint::BurnAgain;
			return true;
		}
		// a blade held at its strands' floor (it took less than it was dealt) tells the way, once every BladeHintEveryS
		static bool HintOnBlade(float Dealt, float Took, float SinceLastS) { return Took + 0.01f < Dealt && SinceLastS >= BladeHintEveryS; }

		// ---- the bared tail's record (each window: how long it showed, the blows on it, the most in a row) ----
		struct Tail
		{
			float OpenFor = 0.f;
			int Struck = 0, MostInRow = 0;
			void Open() { OpenFor = 0.f; Struck = 0; MostInRow = 0; }
			void Hit(int InRow) { ++Struck; if (InRow > MostInRow) MostInRow = InRow; }
		};
		static std::string TailClosedLine(const Tail& T)
		{
			char B[160];
			std::snprintf(B, sizeof(B), "ThornFight: the tail closes unpulled after %.1f s (struck %d times while it showed, most %d in a row)", T.OpenFor, T.Struck, T.MostInRow);
			return B;
		}

		// FoeFront: the angle off its nose to Arin (0 in front of it, 180 behind)
		static bool CanTakeTail(bool bOpen, float FoeFrontDeg, float DistM) { return bOpen && FoeFrontDeg >= 180.f - TakeFromDeg && DistM <= ReachM; }
		static int UnravelsToKill() { return static_cast<int>(std::ceil(1.f / UnravelShare - 1e-4f)); }
		// blades and fire took it from 10% to nothing after its second pull (26 s). Only the tail ends it: until its
		// last strand is pulled the knot holds StrandFloor of its health per strand left (blades, fire and the pulls before
		// the last never take it under), and the last pull ends it
		static constexpr float StrandHold = 0.025f;
		static float StrandFloor(int Unravels) { const int Left = UnravelsToKill() - Unravels; return Left > 0 ? StrandHold * static_cast<float>(Left) : 0.f; }
		// what a blow, a burn or a pull may take (health points) with Unravels pulled so far; bPull: the pull itself
		static float Takes(float Amount, float Health, float MaxHealth, int Unravels, bool bPull)
		{
			if (bPull && Unravels + 1 >= UnravelsToKill()) return Health;
			const float Floor = MaxHealth * StrandFloor(bPull ? Unravels + 1 : Unravels);
			const float Room = Health - Floor;
			return Room <= 0.f ? 0.f : (Amount < Room ? Amount : Room);
		}
		// (a defeat with three strands torn gave back a whole knot, four pulls again): what the fight
		// remembers from one Thornwarden to the next. ALGChapterDirector holds it: a defeat's retry keeps the director, while a
		// chapter started again, another chapter, the title or a new launch makes a new one, whole. Forgotten when it dies
		struct Memory
		{
			int Torn = 0;
			void Pulled(int Unravels) { const int Most = UnravelsToKill() - 1; Torn = Unravels < 0 ? 0 : Unravels > Most ? Most : Unravels; }
			void Forget() { Torn = 0; }
		};
		// the health it rises with, those strands torn: what the pulls alone took (blade cuts have grown back)
		static float RiseHealth(int Torn) { return 1.f - UnravelShare * static_cast<float>(Torn); }
		// the bot burns whenever FIRE is ready, the tail is hidden and it is not raging (two burns always fall in the window)
		static bool BotBurnNow(bool bFireReady, bool bTailOpen, bool bRaging) { return bFireReady && !bTailOpen && !bRaging; }
		// the blow that lands on Arin: its own number times the mode's scale (the chapter curve's boss caps are above all of these)
		static float Landed(float Damage, float ModeScale) { return std::floor(Damage * ModeScale + 0.5f); }
		// hits from full health (blows of Damage) to his death
		static int HitsToKill(float Health, float Damage) { return Damage <= 0.f ? 1 << 20 : static_cast<int>(std::ceil(Health / Damage - 1e-4f)); }
		// the next waypoint on a ring of RadiusCm round the boss (Fx, Fy), StepDeg further round from Arin (Ax, Ay) toward
		// TargetYawDeg: the side or the back is reached round the boss, never through its capsule
		static void OrbitStep(float Fx, float Fy, float Ax, float Ay, float TargetYawDeg, float RadiusCm, float StepDeg, float& Ox, float& Oy)
		{
			constexpr float Deg = 57.2957795f;
			const float Cur = std::atan2(Ay - Fy, Ax - Fx) * Deg;
			const float D = std::fmod(TargetYawDeg - Cur + 540.f, 360.f) - 180.f;
			const float Next = (Cur + (std::fabs(D) < StepDeg ? D : (D > 0.f ? StepDeg : -StepDeg))) / Deg;
			Ox = Fx + RadiusCm * std::cos(Next);
			Oy = Fy + RadiusCm * std::sin(Next);
		}
		// ---- the fight's own record (one ThornFight summary line per attempt; Tools/thornwarden_gate.py reads it) ----
		struct Probe
		{
			float FightS = 0.f, ArinDamage = 0.f, Blade = 0.f, Fire = 0.f, Regrown = 0.f, LowestFrac = 1.f;
			int Burns = 0, Tails = 0, Pulls = 0, RefusedFront = 0, RefusedClosed = 0, Unravels = 0, ArinHits = 0, Dodged = 0, Grabs = 0;
			int TailsClosed = 0, TailMostInRow = 0; // windows that closed unpulled; the most blows in a row on a bared tail
		};
		static std::string Summary(const Probe& P, float HealthFrac)
		{
			char B[460];
			std::snprintf(B, sizeof(B), "ThornFight: Thornwarden summary fight_s=%.1f burns=%d tails=%d pulls=%d refused_front=%d refused_closed=%d unravels=%d health_pct=%.0f lowest_pct=%.0f blade=%.0f fire=%.0f regrown=%.0f arin_hits=%d arin_damage=%.0f dodged=%d grabs=%d tails_closed=%d tail_in_row=%d",
				P.FightS, P.Burns, P.Tails, P.Pulls, P.RefusedFront, P.RefusedClosed, P.Unravels, HealthFrac * 100.f, P.LowestFrac * 100.f, P.Blade, P.Fire, P.Regrown, P.ArinHits, P.ArinDamage, P.Dodged, P.Grabs, P.TailsClosed, P.TailMostInRow);
			return B;
		}
		// the health line's step: one line each time its health crosses a tenth
		static int HealthStep(float HealthFrac) { return static_cast<int>(std::ceil(HealthFrac * 10.f - 1e-4f)); }
		// the side of the boss nearer Arin: its facing (deg) plus or minus 120, the one fewer degrees round from where he stands
		static float SideYaw(float FacingDeg, float Fx, float Fy, float Ax, float Ay)
		{
			constexpr float Deg = 57.2957795f;
			const float Cur = std::atan2(Ay - Fy, Ax - Fx) * Deg;
			auto Off = [Cur](float Y) { return std::fabs(std::fmod(Y - Cur + 540.f, 360.f) - 180.f); };
			return Off(FacingDeg + 120.f) <= Off(FacingDeg - 120.f) ? FacingDeg + 120.f : FacingDeg - 120.f;
		}
	};
}
