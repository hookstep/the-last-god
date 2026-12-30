// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// whole fights, played
// by a novice, an average and an expert thumb against the foe groups of the chapters, once by 1.0.49's rules (lg.FoeRules 0)
// and once by the new ones (LGCore/LGFoeBrain.h). It prints both and holds the new ones to the targets. Then what their
// rests look like (LGCore/LGFoePose.h): how often a boss is down, and how often two show the same thing at the same time.
//
// A MODEL, not the game: flat ground, a point for each body, no camera, no launches, no finishers. What is the game's own:
// every wind-up, rest, reach, speed, combo chance, damage, cap, poise and defence number (LGDifficulty.h, LGDamageCurve.h,
// LGPoise.h, LGVeyr.h, LGMardunFight.h, LGThornFight.h, LGFoeBrain.h, and the numbers of ALGEnemy::TickChase / TickStrike /
// TickKindStrike named beside them). What is assumed: the three thumbs (Skill). To keep the assumption honest a fourth player
// copies the game's own expert bot, and his hits a minute by the old rules are printed beside what that bot really took on
// the Mac (docs in the design notes).
// Run by Tests/run-tests.sh: foe-fight-tests <ue5> [fights per cell].
#include "LGCore/LGFoeBrain.h"
#include "LGCore/LGBossMoves.h"
#include "LGCore/LGDamageCurve.h"
#include "LGCore/LGFoePose.h"
#include "LGCore/LGMardunFight.h"
#include "LGCore/LGPoise.h"
#include "LGCore/LGRules.h"
#include "LGCore/LGThornFight.h"
#include "LGCore/LGVeyr.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace LGCore::FoeBrain;
using LGCore::DamageCurve;
using LGCore::Difficulty;
using LGCore::Poise;

static int GChecks = 0, GFailed = 0;
static void Check(bool bOk, const std::string& What)
{
	++GChecks;
	if (!bOk) { ++GFailed; std::printf("FAIL: %s\n", What.c_str()); }
}

namespace
{
	constexpr float Pi = 3.14159265f, Dt = 1.f / 50.f;
	struct Rng
	{
		unsigned S;
		explicit Rng(unsigned X) : S(X * 2654435761u + 12345u) {}
		unsigned Next() { S ^= S << 13; S ^= S >> 17; S ^= S << 5; return S; }
		float U() { return static_cast<float>(Next() & 0xffffff) / 16777216.f; }
		float U(float A, float B) { return A + (B - A) * U(); }
		float N(float Mean, float Sd) { float X = 0.f; for (int I = 0; I < 6; ++I) X += U(); return Mean + (X - 3.f) * 1.414f * Sd; }
		bool P(float Chance) { return U() < Chance; }
	};
	float Deg(float Rad) { return Rad * 180.f / Pi; }
	float WrapR(float A) { while (A > Pi) A -= 2.f * Pi; while (A < -Pi) A += 2.f * Pi; return A; }

	// ---- the thumbs ----
	struct Skill
	{
		const char* Name;
		float Notice;      // sees a tell in front of him at all
		float React, ReactSd;
		float Patience;    // times his answer to the blow instead of answering at once
		float TimingSd;    // how well (with a cue to press on; without one it is 1.8 times as loose)
		float GuardShare;  // of his answers
		float ParryAim;    // of his guards he times for a parry
		float RedRead;     // knows that red must be rolled
		float Greed;       // finishes his blow before he answers
		float Tap;         // seconds between his blows
		float Pause;       // of the openings he lets go by
		float Hook;        // of a boss's glowing windows he pulls (every one holds him open 3.5 s: LGFoes.cpp's Cooldown 9 s, ExposedLeft)
	};
	const Skill Novice{ "novice", 0.62f, 0.48f, 0.12f, 0.25f, 0.16f, 0.30f, 0.05f, 0.55f, 0.35f, 0.50f, 0.25f, 0.35f };
	const Skill Average{ "average", 0.84f, 0.36f, 0.09f, 0.60f, 0.10f, 0.35f, 0.20f, 0.85f, 0.15f, 0.42f, 0.12f, 0.6f };
	const Skill Expert{ "expert", 0.97f, 0.27f, 0.05f, 0.92f, 0.05f, 0.35f, 0.70f, 0.98f, 0.04f, 0.36f, 0.04f, 0.9f };
	// the chapter bot's expert profile as it plays today: a late, uniform answer to wind-ups close by, rolls only half of them
	const Skill Bot{ "bot", 0.60f, 0.40f, 0.10f, 0.0f, 0.10f, 0.30f, 0.30f, 0.60f, 0.30f, 0.45f, 0.10f, 0.9f };
	Skill Guarder() { Skill S = Expert; S.Name = "guards only"; S.GuardShare = 1.f; S.RedRead = 0.f; return S; }
	Skill Roller() { Skill S = Expert; S.Name = "rolls only"; S.GuardShare = 0.f; S.Patience = 0.f; return S; }

	// ---- the groups (Content/Data/Chapters, ALGGameMode's waves; health before the mode) ----
	enum class EB { None, Veyr, Mardun, Thorn };
	// Back: metres behind the first of them (Content/Data/Chapters: they come one after another, not in a line)
	struct Who { EFoe F; float Hp; float Back = 0.f; EB B = EB::None; };
	// BotHits: hits a minute the game's expert bot took here on Warrior (medians of its recorded runs; 0: none)
	struct Group { const char* Name; int Chapter; bool bVillage; std::vector<Who> W; float BotHits = 0.f, BotAttacks = 0.f, BotLands = 0.f, BotWins = 0.f; };
	std::vector<Group> Groups()
	{
		const EFoe Ra = EFoe::Raider, Sh = EFoe::Shieldbearer, Wa = EFoe::Warden, Wi = EFoe::Wickeye, Dr = EFoe::Drowned, Th = EFoe::Thornling, Ri = EFoe::Rimeshell, Bo = EFoe::Boss;
		return {
			{ "I the village: 3 raiders", 1, true, { { Ra, 60 }, { Ra, 75, 7 }, { Ra, 75, 17 } }, 22.f, 59.f, 36.f, 78.f },
			{ "I the trial: archer", 1, false, { { Wi, 104 } }, 9.f, 26.f, 51.f, 100.f },
			{ "I Veyr", 1, false, { { Bo, 330, 0, EB::Veyr } }, 8.f, 17.f, 42.f, 28.f },
			{ "II patrol: raider shield warden", 2, false, { { Ra, 128 }, { Sh, 142, 4 }, { Wa, 120, 8 } }, 29.f, 67.f, 83.f, 64.f },
			{ "II ambush: 5 with a Rimeshell", 2, false, { { Ra, 128 }, { Ri, 140, 2 }, { Ra, 128, 4 }, { Sh, 142, 6 }, { Wa, 120, 10 } }, 24.f, 91.f, 71.f, 75.f },
			{ "II 4 Drowned and a raider", 2, false, { { Dr, 98 }, { Dr, 98, 4 }, { Dr, 98, 10 }, { Dr, 98, 14 }, { Ra, 128, 18 } }, 19.f, 48.f, 48.f, 57.f },
			{ "II lantern line: 7", 2, false, { { Dr, 105 }, { Dr, 105, 2 }, { Sh, 150, 6 }, { Sh, 150, 6 }, { Wa, 128, 12 }, { Wa, 128, 14 }, { Wa, 128, 20 } }, 35.f, 107.f, 96.f, 26.f },
			{ "II Mardun", 2, false, { { Bo, 1500, 0, EB::Mardun } }, 7.f, 8.f, 72.f, 100.f },
			{ "III 3 Thornlings", 3, false, { { Th, 105 }, { Th, 105, 4 }, { Th, 105, 8 } }, 31.f, 76.f, 69.f, 55.f },
			{ "III 2 shields warden thornling", 3, false, { { Sh, 142 }, { Sh, 142, 2 }, { Th, 105, 6 }, { Wa, 120, 10 } }, 24.f, 62.f, 70.f, 27.f },
			{ "III the Thornwarden", 3, false, { { Bo, 900, 0, EB::Thorn } }, 7.f, 16.f, 50.f, 100.f },
		};
	}

	enum class ES { Chase, Windup, Strike, Recover, Stagger, Evade, Rush };
	struct Foe
	{
		Who W;
		ES S = ES::Chase;
		float X = 0.f, Y = 0.f, Face = 0.f, Hp = 0.f, HpMax = 0.f, T = 0.f, Tell = 0.f, Elapsed = 0.f, Contact = 0.f, V = 0.f;
		EBlow B = EBlow::Strike;
		bool bMove = false, bLunge = false, bHit = false, bLanded = false, bPunished = false, bCounter = false, bString = false, bHeld = false, bSmash = false, bAwake = false;
		int ComboLeft = 0, Swings = 0, InRow = 0, Lobs = 0, Shield = 7, Answer = 0;
		float SinceHit = 9.f, Cooldown = 1.f, Broken = 0.f, Idle = 0.f, Stand = 0.f, Wait = 0.f, Asked = 0.f, Tx = 0.f, Ty = 0.f, Power = 5.f, Window = 9.f, EscapeAt = 0.f, FriendAt = -9.f, Turned = 0.f;
		int Plan = 0; // 0 none 1 lunge 2 combo 3 single 4 the other of a kind's two blows
		float HoldFor = 0.f;
		Poise P;
		// a boss's own moves are the game's (LGCore::BossMoves::State::Decide): escapes, dodges, the grab, the leap, the vanish or
		// rush, Mardun's burst
		LGCore::BossMoves::State Moves;
		LGCore::BossMoves::Profile Prof;
		float Gx = 0.f, Gy = 0.f; // how it goes, m/s
		float Untouched = 0.f, HookedTill = -9.f;
		bool bCalled = false;
		BossPicker Pick;
		RushPath R;
		// the player's answer to its present blow
		int Ans = 0; // 0 none 1 roll 2 guard
		float AnsAt = 0.f;
		bool bParry = false, bPatient = false;
		bool bBoss() const { return W.F == EFoe::Boss; }
	};
	struct Shot { float At, X, Y, R, Damage; int From; bool bWick; float Px, Py; };
	const char* BossKey(EB B) { switch (B) { case EB::Veyr: return "Veyr"; case EB::Mardun: return "Mardun"; case EB::Thorn: return "Thornwarden"; default: return ""; } }

	struct Result { bool bWon = false; float Seconds = 0.f, HpLost = 0.f, Quiet = 0.f, Dead = 0.f, LongestStand = 0.f, LongestWait = 0.f, HitsPlayer = 0.f; int Hits = 0, Attacks = 0; int Together = 0, Three = 0, Bolts = 0, Stopped = 0, Cut = 0; };

	// what he shows in a rest: At it began, From on it is seen (a short recovery waits for its moment), Till it ends
	namespace FP = LGCore::FoePose;
	struct Showing { float At = 0.f, From = 0.f, Till = 0.f; int Foe = 0; FP::EBody Body = FP::EBody::None; FP::EMoment M = FP::EMoment::None; const char* Clip = nullptr; bool bLanded = false; };
	// (a clip's name is its own pack's: the Ashblade's stun is not the Ashguard's. The mannequins share theirs)
	bool Alike(const Showing& A, const Showing& B) { return A.Clip && B.Clip && !std::strcmp(A.Clip, B.Clip) && (A.Body == B.Body || (!FP::HeroBody(A.Body) && !FP::HeroBody(B.Body))); }
	FP::EBody BodyIn(const Who& W, int FoeId) // (Scripts/build_v06.py: who wears what; the raiders by their number, ALGEnemy::ApplyHeroBody)
	{
		if (W.F == EFoe::Boss)
			switch (W.B)
			{
			case EB::Veyr: return FP::EBody::Hollow;
			case EB::Mardun: return FP::EBody::Mardun;
			case EB::Thorn: return FP::EBody::Briar;
			default: return FP::EBody::Ashmaid;
			}
		if (W.F == EFoe::Raider || W.F == EFoe::Rimeshell) return FoeId % 3 == 0 ? FP::EBody::Ashblade : FoeId % 3 == 1 ? FP::EBody::Ashguard : FP::EBody::Ashmaid;
		return FP::BodyOf("", W.F);
	}

	struct Fight
	{
		const Group& G;
		const Skill& Sk;
		EMode M;
		int Rules;
		Rng R;
		std::vector<Foe> F;
		std::vector<Shot> Shots;
		StrikeBook Book;
		HabitBook Habit;
		float Now = 0.f, Hp, HpMax, St = 100.f, X = 0.f, Y = 0.f, Face = 0.f, Vx = 0.f, Vy = 0.f;
		float Roll = -9.f, RollX = 0.f, RollY = 0.f, Imm = 0.f, Stag = 0.f, Swing = -1.f, Breathe = 0.f, GuardTo = -9.f, GuardFace = 0.f, ParryTo = -9.f, Slow = 0.f, Rested = 0.f, NextSwing = 0.f, LastRollAt = -9.f, LastGuardAt = -9.f, BackTill = -9.f, NextPull = 0.f, Fury = 0.f, FuryTill = -9.f, NextFire = 3.f, Casting = 0.f;
		int Leaves = 0; // the leap whose ring he is running out of
		bool bBossChased = false;
		int Chain = 0;
		bool bSwingHit = false, bSwingHeavy = false;
		Result Out;
		std::vector<float> LandTimes;
		struct Came { float At; int Foe; };
		std::vector<Came> Coming; // when each blow came to land, met or not
		std::vector<Showing> Poses;
		std::vector<ES> Were;
		std::vector<int> Nth;

		Fight(const Group& InG, const Skill& InS, EMode InM, int InRules, unsigned Seed) : G(InG), Sk(InS), M(InM), Rules(InRules), R(Seed)
		{
			// (the chapter bot starts every chapter with 100: ALGChapterBot's reports)
			// (the record is kept from beat to beat: he brings his habit with him)
			if (Sk.GuardShare >= 1.f || Sk.GuardShare <= 0.f) for (int I = 0; I < HabitBook::Window; ++I) Habit.Note(Sk.GuardShare >= 1.f ? EAnswer::Guard : EAnswer::Roll);
			HpMax = Sk.Name == Bot.Name ? 100.f : DamageCurve::ExpectedMaxHealth(G.Chapter);
			Hp = HpMax;
			F.reserve(16); // (Id() counts from the first)
			for (size_t I = 0; I < G.W.size(); ++I)
			{
				const Who& W = G.W[I];
				const float A = (static_cast<float>(I) - static_cast<float>(G.W.size() - 1) * 0.5f) * 0.35f + R.U(-0.2f, 0.2f), D = W.F == EFoe::Boss ? 7.f : R.U(7.5f, 9.f) + W.Back;
				Stand(W, std::cos(A) * D, std::sin(A) * D);
			}
		}
		void Stand(const Who& W, float AtX, float AtY)
		{
				Foe E;
				E.W = W;
				E.bAwake = E.W.F == EFoe::Boss;
				E.X = AtX;
				E.Y = AtY;
				E.Face = std::atan2(Y - AtY, X - AtX);
				if (E.bBoss()) E.Prof = LGCore::BossMoves::ProfileFor(BossKey(W.B));
				E.HpMax = E.W.Hp * Difficulty::HealthScale(M, E.bBoss()) * (E.bBoss() ? 1.f : DamageCurve::RegularHealthScale(G.Chapter));
				if (E.W.B == EB::Veyr) E.HpMax *= LGCore::VeyrTuningFor(1, true).HealthScale * LGCore::VeyrFight::HealthScale;
				E.Hp = E.HpMax;
				using A2 = Poise::EArch;
				const A2 Arch = E.W.F == EFoe::Raider || E.W.F == EFoe::Rimeshell ? A2::Raider : E.W.F == EFoe::Wickeye ? A2::Wickeye : E.W.F == EFoe::Shieldbearer ? A2::Shieldbearer : E.W.F == EFoe::Warden ? A2::Warden : E.W.F == EFoe::Drowned ? A2::Drowned : E.W.F == EFoe::Thornling ? A2::Thornling : A2::Other;
				E.P.Reset(Poise::MaxFor(Arch));
				E.Cooldown = R.U(0.5f, 1.5f);
				E.Asked = -1.f;
				F.push_back(E);
		}
		bool On(ERule K) const { return Has(Rules, K); }
		int Alive(bool bRegularOnly) const { int N = 0; for (const Foe& E : F) if (E.Hp > 0.f && !(bRegularOnly && E.bBoss())) ++N; return N; }
		int Shooters() const { int N = 0; for (const Foe& E : F) if (E.Hp > 0.f && (E.W.F == EFoe::Warden || E.W.F == EFoe::Wickeye)) ++N; return N; }
		float Dist(const Foe& E) const { return std::hypot(E.X - X, E.Y - Y); }
		// degrees Arin stands off the foe's nose, and the foe off Arin's sight
		float OffNose(const Foe& E) const { return std::fabs(Deg(WrapR(std::atan2(Y - E.Y, X - E.X) - E.Face))); }
		float OffSight(const Foe& E) const { return std::fabs(Deg(WrapR(std::atan2(E.Y - Y, E.X - X) - Face))); }
		float Pace(const Foe& E) const { return E.bBoss() ? 1.f : Difficulty::ThinningPace(Alive(true)); }
		int BossPhase(const Foe& E) const { return E.W.B == EB::Veyr ? LGCore::VeyrFight::PhaseFor(E.Hp / E.HpMax) : LGCore::BossMoves::PhaseFor(E.Hp / E.HpMax); }
		float Clock(const Foe& E) const { return !E.bBoss() || E.W.B == EB::Veyr || E.W.B == EB::Mardun || E.W.B == EB::Thorn ? 1.f : LGCore::BossMoves::SpeedScale(BossPhase(E)); }
		bool OwnFight(const Foe& E) const { return E.W.B == EB::Mardun || E.W.B == EB::Thorn; }
		EBoss List(const Foe& E) const
		{
			switch (E.W.B) { case EB::Thorn: return EBoss::Thornwarden; default: return EBoss::None; }
		}

		// ---- what a blow does ----
		static float RawDamage(const Foe& E, EBlow B, int Phase, bool bVillage)
		{
			if (E.W.B == EB::Mardun) return B == EBlow::Slam ? 10.f : 8.f;
			if (E.W.B == EB::Thorn) return B == EBlow::Slam ? 12.f : B == EBlow::Sweep ? 9.f : 10.f;
			switch (B)
			{
			case EBlow::Strike: case EBlow::Lunge: return E.bBoss() ? LGCore::VeyrTuningFor(Phase, true).Damage : bVillage ? 10.f : 14.f;
			case EBlow::Heavy: return 32.f;
			case EBlow::Smash: return SmashDamage;
			case EBlow::Grab: return E.bBoss() ? 22.f : 16.f;
			case EBlow::Bash: return 16.f;
			case EBlow::Spray: return 9.f;
			case EBlow::Fire: case EBlow::WickBolt: return 14.f;
			case EBlow::Thorns: return 15.f;
			case EBlow::Slam: return 22.f;
			case EBlow::Sweep: return E.W.B == EB::Veyr ? 26.f : 20.f;
			case EBlow::Wave: return 15.f;
			case EBlow::Gale: return 14.f;
			case EBlow::Still: return 12.f;
			case EBlow::Bolt: case EBlow::RushBlow: return 24.f;
			default: return 24.f;
			}
		}
		bool Reaches(const Foe& E) const
		{
			const float D = Dist(E), Off = OffNose(E), Lane = On(Distance) ? LaneHalfDeg : 35.f;
			switch (E.B)
			{
			case EBlow::Strike: case EBlow::Lunge: return D < 2.8f && Off < 68.75f;
			case EBlow::RushBlow: return D < 3.2f && Off < 70.f;
			case EBlow::Leap: return D < LGCore::BossMoves::ShockReachM;
			case EBlow::Heavy: return D < 5.f;
			case EBlow::Smash: return D < SmashReachM && Off < 60.f;
			case EBlow::Grab: return D < (E.bBoss() ? 2.3f : 2.2f) && Off < 60.f;
			case EBlow::Bash: return D < 1.9f && Off < 60.f;
			case EBlow::Spray: return D < 3.2f && Off < 50.f;
			case EBlow::Slam: return D < 4.6f;
			case EBlow::Sweep: return D < 5.2f && Off < 70.f;
			case EBlow::Wave: return D < 9.f && Off < Lane;
			case EBlow::Gale: return D < 10.f && Off < Lane;
			case EBlow::Still: return std::hypot(X - E.Tx, Y - E.Ty) < 3.2f;
			case EBlow::Bolt: return std::hypot(X - E.Tx, Y - E.Ty) < 2.6f;
			case EBlow::Thorns:
			{
				// the line from the foe to where he stood, 1.1 m each side
				const float Lx = E.Tx - E.X, Ly = E.Ty - E.Y, L = std::max(0.1f, std::hypot(Lx, Ly)), Px = X - E.X, Py = Y - E.Y;
				const float Along = (Px * Lx + Py * Ly) / L, Side = std::fabs(Px * Ly - Py * Lx) / L;
				return Along > 0.f && Along < L + 1.1f && Side < 1.1f;
			}
			default: return false;
			}
		}
		void Hurt(Foe* E, float Raw, bool bRed, bool bBoss, float FromX, float FromY)
		{
			// ALGEnemy::CurveBlow and ALGCharacter::ReceiveEnemyHit
			LandTimes.push_back(Now);
			const float From = std::atan2(FromY - Y, FromX - X);
			const bool bFront = !bRed && Swing < 0.f && Now - Roll >= 0.8f && std::fabs(Deg(WrapR(GuardFace - From))) < 60.2f;
			if (bFront && Now <= ParryTo && E)
			{
				E->S = ES::Stagger;
				E->T = 1.3f;
				E->ComboLeft = 0;
				Book.Drop(Id(*E));
				St = std::min(100.f, St + 10.f);
				ParryTo = -9.f;
				Breathe = std::max(Breathe, Now + 0.8f);
				if (On(Turns)) { Book.Breathe(ParryBreather); Imm = std::max(Imm, ParryImmune); }
				if (E->Answer) Habit.AnswerBeaten();
				return;
			}
			if (Imm > 0.f)
			{
				if (E && Now - Roll < 0.26f + 0.06f) { E->bPunished = true; St = std::min(100.f, St + 20.f); if (On(Openings)) { Breathe = std::max(Breathe, Now + PerfectBreather); if (On(Turns)) Book.Breathe(PerfectBreather); } }
				if (E && E->Answer) Habit.AnswerBeaten();
				return;
			}
			const float C = Difficulty::DamageScale(M);
			float D = DamageCurve::Blow(Raw * C, G.Chapter, DamageCurve::Classify(bBoss, bRed), HpMax * C);
			if (On(Tells)) D = CapBlow(D, bBoss, HpMax);
			const bool bFury = Now < FuryTill;
			if (bFury) D = std::max(1.f, std::round(D * 0.7f)); // (LGCharacter.cpp FuryTaken)
			if (E) E->bLanded = true;
			if (E && E->Answer) Habit.AnswerLanded();
			if (bFront && Now <= GuardTo)
			{
				St -= bBoss ? 22.f : 12.f;
				D = std::max(1.f, std::round(D * 0.15f));
				Hp -= D;
				Out.HpLost += D;
				if (St <= 0.f) { St = 0.f; Stag = 0.8f; GuardTo = -9.f; }
				return;
			}
			Hp -= D;
			Out.HpLost += D;
			++Out.Hits;
			if (bFury) { Imm = 0.35f; return; } // (and nothing staggers him)
			Fury = std::min(100.f, Fury + D * 0.5f);
			Stag = 0.43f;
			Casting = 0.f;
			Imm = 0.6f;
			GuardTo = -9.f;
			Swing = -1.f;
			Chain = 0;
		}
		bool InFlight(const Foe& E) const { for (const Shot& X1 : Shots) if (X1.From == Id(E)) return true; return false; }
		int Id(const Foe& E) const { return static_cast<int>(&E - F.data()) + 1; }

		// ---- the player's answer to a tell that begins now ----
		void Notice(Foe& E, float LandIn, bool bRed)
		{
			E.Ans = 0;
			const bool bGlow = On(Tells), bPlain = E.B == EBlow::Strike || E.B == EBlow::Lunge || E.B == EBlow::Bash;
			float P = Sk.Notice * (OffSight(E) < 70.f ? 1.f : OffSight(E) < 110.f ? 0.75f : 0.45f);
			if (!bGlow && bPlain) P *= 0.8f; // (no glow on it: only the clip and the sound)
			if (!R.P(P)) return;
			const float Read = bGlow ? Sk.RedRead : Sk.RedRead * 0.7f; // (blue, white and orange glows, and none on the bash)
			const bool bKnows = bRed && R.P(Read);
			E.Ans = bKnows ? 1 : R.P(Sk.GuardShare) ? 2 : 1;
			const float React = std::max(0.18f, R.N(Sk.React, Sk.ReactSd));
			E.bPatient = R.P(Sk.Patience);
			E.bParry = E.Ans == 2 && !bRed && R.P(Sk.ParryAim);
			float At = React;
			// a cue at a fixed time before the blow is something to press on; without it he guesses from the clip
			const float Sd = Sk.TimingSd * (bGlow ? 1.f : 1.8f), Window = Difficulty::ParryWindow(M, 0.2f);
			if (E.bParry) At = std::max(React, LandIn - Window * 0.5f + R.N(0.f, Sd));
			else if (E.bPatient && E.Ans == 1) At = std::max(React, LandIn - 0.22f + R.N(0.f, Sd));
			E.AnsAt = Now + At;
		}

		// ---- foes ----
		float OldWindup(const Foe& E, float Base) const { return E.W.B == EB::Mardun ? Base : Difficulty::UnleashedWindup(M, Base, Pace(E)); }
		void Begin(Foe& E, EBlow B, float Base, bool bString, float Hold)
		{
			const float C = Clock(E);
			float T = OldWindup(E, Base);
			if (E.W.B == EB::Thorn) T = std::max(T, LGCore::ThornFight::MinTell);
			const bool bRed = IsRed(B, E.bBoss()) && !(E.W.B == EB::Veyr && B == EBlow::Strike);
			if (On(Tells)) T = LGCore::FoeBrain::Tell(M, TellKind(B, E.bBoss(), bString), T, C, 1.f);
			T = T / C + Hold;
			E.Contact = ContactAfter(B, Dist(E));
			if (E.B == EBlow::RushBlow && !On(Tells)) T = Base;
			if (On(Turns) && !bString)
			{
				// booked: it lands when it said it would (a frame or two either way)
				for (int I = 0; I < Book.N; ++I) if (Book.E[I].Foe == Id(E) && Book.E[I].bStarted && Book.E[I].At > Now) T = std::max(T, Book.E[I].At - Now - E.Contact);
			}
			E.B = B;
			E.bMove = false;
			E.S = ES::Windup;
			E.T = E.Tell = T;
			E.Elapsed = 0.f;
			E.bHit = E.bLanded = false;
			E.bString = bString;
			E.Tx = X;
			E.Ty = Y;
			if (E.Wait > Out.LongestWait) Out.LongestWait = E.Wait;
			E.Wait = 0.f;
			E.Asked = -1.f;
			++Out.Attacks;
			++E.Swings;
			Notice(E, T + E.Contact, bRed);
		}
		// may it start (rule 1's book, or 1.0.49's breather)
		bool May(Foe& E, EBlow B, float Base, float& WaitS)
		{
			WaitS = 0.f;
			if (!On(Turns)) return Now >= Breathe;
			StrikeBook::Entry X1;
			X1.Foe = Id(E);
			X1.YawDeg = Deg(std::atan2(E.Y - Y, E.X - X));
			X1.bShooter = B == EBlow::Fire || B == EBlow::WickBolt;
			X1.bSeen = OffSight(E) < 100.f;
			if (E.Asked < 0.f) E.Asked = Now;
			X1.Asked = E.Asked;
			const float C = Clock(E);
			float T = OldWindup(E, Base);
			if (On(Tells)) T = LGCore::FoeBrain::Tell(M, TellKind(B, E.bBoss(), false), T, C, 1.f);
			return Book.Ask(X1, Now, T / C + E.HoldFor + ContactAfter(B, Dist(E)), ClearGap(M, Alive(false), Shooters()), GroupCap(M, G.Chapter, 0, Alive(false)), WaitS);
		}
		void Move(Foe& E, float Tx, float Ty, float Mps)
		{
			const float Dx = Tx - E.X, Dy = Ty - E.Y, D = std::hypot(Dx, Dy);
			if (D < 1e-3f) { E.V = 0.f; return; }
			const float Step = std::min(D, Mps * Dt);
			E.X += Dx / D * Step;
			E.Y += Dy / D * Step;
			E.V = Step / Dt;
		}
		// a move of his own: its tell is on no mode's clock; by rule 1 it stands in the book and waits while others are in the air
		void BeginMove(Foe& E, EBlow B, float TellS, float ContactS)
		{
			float Wait = 0.f;
			if (On(Turns))
			{
				StrikeBook::Entry En;
				En.Foe = Id(E);
				En.At = Now + TellS + ContactS;
				En.YawDeg = Deg(std::atan2(E.Y - Y, E.X - X));
				Wait = std::max(0.f, Book.Claim(En, ClearGap(M, Alive(false), Shooters()), GroupCap(M, G.Chapter, 0, Alive(false))) - En.At);
			}
			E.B = B;
			E.S = ES::Windup;
			E.T = E.Tell = TellS + Wait;
			E.Contact = ContactS;
			E.Elapsed = 0.f;
			E.bHit = E.bLanded = E.bString = false;
			E.bMove = true;
			E.ComboLeft = 0;
			E.Tx = X;
			E.Ty = Y;
			++Out.Attacks;
			Notice(E, E.Tell + ContactS, true);
		}
		// LGCore::BossMoves::State::Decide, asked as ALGEnemy::TickBossMoves asks it. True: he moves
		bool TickMoves(Foe& E, float D)
		{
			using BM = LGCore::BossMoves;
			E.Untouched = std::max(0.f, E.Untouched - Dt);
			const bool bBusy = E.S == ES::Evade || E.S == ES::Rush || (E.bMove && (E.S == ES::Windup || E.S == ES::Strike));
			E.Moves.Account(Dt, false, false);
			if (bBusy) return false;
			BM::Input In;
			In.Dt = Dt;
			In.Now = Now;
			In.DistM = D;
			In.HealthFraction = E.Hp / E.HpMax;
			In.bFree = E.S == ES::Chase || E.S == ES::Recover;
			In.bArinAttackStarts = Swing >= 0.f && Swing < Dt * 1.5f;
			In.Roll = R.U();
			In.bOpening = On(Openings) && E.S == ES::Recover;
			const bool bRests = E.S == ES::Recover;
			const float C = Clock(E);
			const BM::EMove Mv = E.Moves.Decide(In, E.Prof);
			if (Mv == BM::EMove::None) return false;
			if (bRests && Mv != BM::EMove::Burst) ++Out.Cut;
			Book.Drop(Id(E));
			E.Plan = 0;
			E.Asked = -1.f;
			const float A = std::atan2(E.Y - Y, E.X - X);
			switch (Mv)
			{
			case BM::EMove::Dodge: { E.S = ES::Evade; E.T = 0.5f / C; E.Untouched = 0.45f; const float To = A + (R.P(0.5f) ? 0.7f : -0.7f), Far = D + 1.2f; E.X = X + std::cos(To) * Far; E.Y = Y + std::sin(To) * Far; break; }
			case BM::EMove::Reposition: { E.S = ES::Evade; E.T = 0.6f; E.Untouched = 0.7f; const float To = A + R.U(-0.6f, 0.6f), Far = R.U(4.5f, 6.5f); E.X = X + std::cos(To) * Far; E.Y = Y + std::sin(To) * Far; break; }
			case BM::EMove::Grab: BeginMove(E, EBlow::Grab, BM::GrabTell / C, BM::GrabLunge / C); break;
			case BM::EMove::LeapSmash: BeginMove(E, EBlow::Leap, BM::LeapTell / C, BM::LeapAir / C); break;
			case BM::EMove::Burst: BeginMove(E, EBlow::Heavy, LGCore::MardunFight::BurstTell, 0.08f); break;
			case BM::EMove::Vanish:
				E.S = ES::Rush;
				if (On(Rush))
				{
					E.R = RushPath::From(D, Deg(A), Deg(Face), R.U());
					E.T = E.R.Seconds;
					if (On(Turns)) { StrikeBook::Entry En; En.Foe = Id(E); En.YawDeg = Deg(A); En.At = Now + E.T + 0.1f + TellFloor(M, ETell::Red) + 0.06f; Book.Claim(En, ClearGap(M, Alive(false), Shooters()), GroupCap(M, G.Chapter, 0, Alive(false))); }
				}
				else E.T = BM::VanishFade + BM::VanishGone;
				break;
			default: break;
			}
			return true;
		}
		void TickBoss(Foe& E, float D)
		{
			const int Ph = BossPhase(E);
			const EBoss Lst = List(E);
			E.Pick.Tick(Dt, D);
			if (E.Window <= 0.f)
			{
				E.Window = 9.f;
				if (R.P(Sk.Hook)) { E.S = ES::Stagger; E.T = 3.5f; E.HookedTill = Now + 3.5f; Book.Drop(Id(E)); if (OwnFight(E)) Hp = std::min(HpMax, Hp + 15.f); return; } // (MF::HeartwoodOnFreeze, TF::HeartwoodOnPull)
			}
			// which blow, how long, and from where
			EBlow B = EBlow::Strike;
			float Base = 1.f, Reach = 2.1f * 1.35f;
			if (E.W.B == EB::Veyr) { Base = LGCore::VeyrTuningFor(Ph, true).Windup; if (E.Swings % 4 == 3) { B = EBlow::Sweep; Base = 0.95f; Reach = 3.6f; } if (Ph == 3 && E.Swings % 5 == 0) { B = EBlow::Heavy; Base = 3.f; } }
			else if (E.W.B == EB::Mardun)
			{
				using MF = LGCore::MardunFight;
				const std::string O = MF::Opener(MF::PhaseFor(E.Hp / E.HpMax), E.Swings);
				B = O == "slam" ? EBlow::Slam : O == "wave" ? EBlow::Wave : EBlow::Sweep;
				Base = MF::Windup(B == EBlow::Slam ? MF::SlamWindup : B == EBlow::Wave ? MF::WaveWindup : MF::SweepWindup, MF::PhaseFor(E.Hp / E.HpMax), Difficulty::ToSave(M));
				Reach = B == EBlow::Slam ? 4.2f : 4.8f;
			}
			else
			{
				static const EBlow Cy[7][3] = { { EBlow::Bolt, EBlow::Sweep, EBlow::Gale }, { EBlow::Still, EBlow::Sweep, EBlow::Slam }, { EBlow::Gale, EBlow::Sweep, EBlow::Slam }, { EBlow::Still, EBlow::Sweep, EBlow::Gale }, { EBlow::Slam, EBlow::Sweep, EBlow::Wave }, { EBlow::Bolt, EBlow::Gale, EBlow::Sweep }, { EBlow::Slam, EBlow::Sweep, EBlow::Thorns } };
				B = Cy[static_cast<int>(Lst) - 1][E.Swings % 3];
			}
			auto BaseOf = [](EBlow K) { return K == EBlow::Slam || K == EBlow::Bolt || K == EBlow::Still ? 1.15f : 0.92f; };
			const bool bByRange = On(Distance) && Lst != EBoss::None;
			if (!OwnFight(E) && E.W.B != EB::Veyr) Base = BaseOf(B);
			if (E.W.B == EB::Thorn) Base = B == EBlow::Thorns ? 1.1f : 0.95f;
			bool bWant = D <= Reach + (E.Idle > 1.5f ? 1.5f : 0.f);
			if (bByRange)
			{
				bWant = D < NearM || E.Pick.MayReachOut(D);
				if (E.Plan == 0 && bWant) { BossPicker Try = E.Pick; if (Try.Choose(Lst, D, R.U(), R.U(), B)) { E.Plan = 10 + static_cast<int>(B); E.Pick = Try; } else bWant = false; }
				if (E.Plan >= 10) { B = static_cast<EBlow>(E.Plan - 10); if (D > BossReach(Lst, B)) { E.Plan = 0; bWant = false; } }
				Base = BaseOf(B);
			}
			float W;
			if (bWant && May(E, B, Base, W))
			{
				E.Plan = 0;
				E.Idle = 0.f;
				const float Fwd = std::max(0.f, D - 1.9f);
				(void)Fwd;
				Begin(E, B, Base, false, 0.f);
				// the strings
				if (E.W.B == EB::Veyr && B == EBlow::Strike) E.ComboLeft = Ph >= 2 ? 2 : 1;
				else if (E.W.B == EB::Mardun) E.ComboLeft = B == EBlow::Wave ? 0 : LGCore::MardunFight::StringFor(LGCore::MardunFight::PhaseFor(E.Hp / E.HpMax), E.Swings) - 1;
				else E.ComboLeft = 0;
				return;
			}
			const float Mps = E.W.B == EB::Mardun ? LGCore::MardunFight::ChaseSpeed(D, 1) : Difficulty::ChaseMps(2.4f, M, true);
			if (D > Reach - 0.3f) Move(E, X, Y, Mps * Clock(E));
		}
		bool Shelter(const Foe& E, Vec2& At) const
		{
			float Best = 12.f;
			if (On(Gaits)) for (const Foe& O : F) if (O.Hp > 0.f && O.W.F == EFoe::Shieldbearer && O.Shield > 0) { const float D = std::hypot(O.X - E.X, O.Y - E.Y); Vec2 P; if (D < Best && ShelterAt(E.W.F, { X, Y }, { O.X, O.Y }, { E.X, E.Y }, P)) { Best = D; At = P; } }
			return Best < 12.f;
		}
		void TickChase(Foe& E)
		{
			const float D = Dist(E);
			E.V = 0.f;
			if (!E.bAwake && D > 17.f) return; // (ELGFoeState::Idle)
			E.bAwake = true;
			E.Idle += Dt;
			E.Cooldown -= Dt;
			// it turns to him
			const float Turn = (On(Gaits) ? TurnDegS(E.W.F) : 258.f) / 180.f * Pi * Dt;
			E.Face = WrapR(E.Face + std::max(-Turn, std::min(Turn, WrapR(std::atan2(Y - E.Y, X - E.X) - E.Face))));
			if (E.bBoss()) { TickBoss(E, D); return; }
			const float Ang = std::atan2(E.Y - Y, E.X - X);
			// ---- the shooters
			if (E.W.F == EFoe::Wickeye)
			{
				float W = 0.f;
				const bool bNear = D < 6.f;
				int Aside = 0;
				if (On(OwnBlows) && E.Cooldown <= 0.3f && !bNear) for (const Foe& O : F) if (&O != &E && O.Hp > 0.f && !O.bBoss() && !Aside) Aside = WillBeInWay({ E.X, E.Y }, { X, Y }, { O.X, O.Y }, { O.Gx, O.Gy });
				if (E.Cooldown <= 0.f && !Aside && D < 16.f && (!bNear || E.Idle > 1.f) && May(E, EBlow::WickBolt, 1.3f, W))
				{
					// (its draw is its own 1.3 s, on no mode's clock)
					E.B = EBlow::WickBolt;
					Begin(E, EBlow::WickBolt, 1.3f, false, 0.f);
					E.Idle = 0.f;
					if (E.Tell < 1.3f) { const float Add = 1.3f - E.Tell; E.T += Add; E.Tell += Add; E.AnsAt += Add; }
					return;
				}
				if (bNear) Move(E, X + std::cos(Ang) * 9.f, Y + std::sin(Ang) * 9.f, 3.1f);
				else if (Vec2 P; Aside) Move(E, E.X + std::sin(std::atan2(Y - E.Y, X - E.X)) * static_cast<float>(Aside), E.Y - std::cos(std::atan2(Y - E.Y, X - E.X)) * static_cast<float>(Aside), 3.f);
				else if (Shelter(E, P) && std::hypot(P.X - E.X, P.Y - E.Y) > 0.8f) Move(E, P.X, P.Y, 3.f);
				else if (D > 13.f) Move(E, X, Y, 3.1f);
				else Move(E, X + std::cos(Ang + 0.4f) * D, Y + std::sin(Ang + 0.4f) * D, 1.6f);
				return;
			}
			if (E.W.F == EFoe::Warden && D > 4.5f && D < 13.f)
			{
				float W = 0.f;
				if (E.Cooldown <= 0.f && May(E, EBlow::Fire, 0.85f, W)) { E.Cooldown = 2.f; E.Idle = 0.f; Begin(E, EBlow::Fire, 0.85f, false, 0.f); return; }
				if (Vec2 P; Shelter(E, P) && std::hypot(P.X - E.X, P.Y - E.Y) > 0.6f) { Move(E, P.X, P.Y, 3.1f); return; }
				if (On(Turns)) { Move(E, X + std::cos(Ang + 0.3f) * std::max(6.f, D), Y + std::sin(Ang + 0.3f) * std::max(6.f, D), 1.6f); return; }
			}
			if (E.W.F == EFoe::Thornling && D > 3.5f && D < 10.f && E.Cooldown <= 0.f)
			{
				float W = 0.f;
				if (May(E, EBlow::Thorns, 0.95f, W)) { E.Cooldown = 2.6f; E.Idle = 0.f; Begin(E, EBlow::Thorns, 0.95f, false, 0.f); return; }
			}
			// ---- the plan
			const bool bWhiff = Swing >= 0.f && E.SinceHit > Difficulty::WhiffAfter;
			if (E.Plan == 0)
			{
				if (E.W.F == EFoe::Drowned) E.Plan = R.P(0.65f) ? 3 : 4;
				else if (E.W.F == EFoe::Shieldbearer && E.Shield > 0) E.Plan = 3;
				else E.Plan = D > 3.3f && R.P(0.4f) ? 1 : R.P(Difficulty::UnleashedComboChance(M)) ? 2 : 3;
				E.HoldFor = 0.f;
				E.Answer = 0;
				E.bSmash = false;
				if (!On(Turns) && R.P(Difficulty::DelayedSwingChance(M))) E.HoldFor = Difficulty::DelayedSwingExtra;
				// rule 6: one foe answers a habit
				if (On(Habits) && G.Chapter > 1)
				{
					const EHabit H = Habit.Ready(M, true);
					if (H == EHabit::Rolls) { E.HoldFor = HeldBlow; E.Answer = 2; Habit.Answered(H); }
					else if (H == EHabit::Guards && (E.W.F == EFoe::Raider || E.W.F == EFoe::Rimeshell)) { E.bSmash = true; E.Plan = 3; E.Answer = 1; Habit.Answered(H); }
					else if (H == EHabit::Guards && E.W.F == EFoe::Drowned) { E.Plan = 3; E.Answer = 1; Habit.Answered(H); }
				}
			}
			EBlow B = E.bSmash ? EBlow::Smash : EBlow::Strike;
			float Base = 0.85f;
			if (E.W.F == EFoe::Drowned) { B = E.Plan == 4 ? EBlow::Spray : EBlow::Grab; Base = E.Plan == 4 ? 0.7f : 1.05f; }
			else if (E.W.F == EFoe::Shieldbearer && E.Shield > 0) { B = EBlow::Bash; Base = 0.75f; }
			else if (E.Plan == 1) { B = EBlow::Lunge; Base = 0.8f; }
			if (E.W.F == EFoe::Rimeshell) Base *= 1.35f;
			const bool bLeap = B == EBlow::Lunge || (On(Gaits) && (B == EBlow::Grab || B == EBlow::Bash));
			float From = B == EBlow::Lunge ? 4.1f : 2.15f;
			if (On(Gaits)) From = std::max(From, AttackFrom(E.W.F, B));
			const bool bPunish = E.bCounter ? D <= Difficulty::PunishReach : bWhiff && D <= 2.15f;
			if (bPunish && !On(Turns)) { Base *= Difficulty::PunishWindup; E.HoldFor = 0.f; }
						// by the new rules it asks as soon as it can lunge, and lunges from its flank
			const float AskFrom = On(Turns) ? std::max(From, 4.1f) : From;
			if (D <= AskFrom)
			{
				E.Wait += Dt;
				float W = 0.f;
				const EBlow Asks = On(Turns) && D > From && B == EBlow::Strike ? EBlow::Lunge : B;
				if (May(E, Asks, Base, W))
				{
					E.Idle = 0.f;
					E.bCounter = false;
					E.ComboLeft = E.Plan == 2 && E.W.F != EFoe::Rimeshell ? Difficulty::ComboBlows(M, R.U()) : 0;
					if (On(Turns)) E.ComboLeft = StringBlows(M, Alive(false), E.ComboLeft);
					E.Plan = 0;
					const float Hold = E.HoldFor;
					E.HoldFor = 0.f;
					Begin(E, Asks, Base, false, Hold);
					return;
				}
				if (On(Turns) && W > 0.15f)
				{
					// not yet: to a flank, and never still
					int Index = 0;
					for (const Foe& O : F) if (&O != &E && O.Hp > 0.f && O.S == ES::Chase && O.Asked >= 0.f && (O.Asked < E.Asked || (O.Asked == E.Asked && Id(O) < Id(E)))) ++Index;
					const float Rel = WrapR(Ang - Face);
					const Spot P = FlankSpot(Index, Rel >= 0.f ? 1 : -1, Now - E.Asked);
					const float To = Face + P.YawDeg / 180.f * Pi, Step = std::max(-0.6f, std::min(0.6f, WrapR(To - Ang)));
					const float Gx = X + std::cos(Ang + Step) * P.RadiusM, Gy = Y + std::sin(Ang + Step) * P.RadiusM;
					const float Gap = std::hypot(X + std::cos(To) * P.RadiusM - E.X, Y + std::sin(To) * P.RadiusM - E.Y);
					Move(E, Gx, Gy, Difficulty::ChaseMps(std::min(FlankSpeed(Gap), On(Gaits) ? std::max(2.4f, GaitMps(E.W.F, 6.f)) : 5.4f), M, true));
					return;
				}
			}
			const float Mps = On(Gaits) ? GaitMps(E.W.F, D) : D < 4.5f ? 4.2f : D > 6.f ? 5.4f : 3.1f;
			if (D > (bLeap ? From - 0.1f : 2.05f)) Move(E, X, Y, Difficulty::ChaseMps(Mps, M, true));
			// it spreads from its neighbours
			for (const Foe& O : F)
			{
				if (&O == &E || O.Hp <= 0.f || D > 4.5f) continue;
				const float Da = WrapR(Ang - std::atan2(O.Y - Y, O.X - X));
				if (std::fabs(Da) < 1.f) { const float A = Ang + (Da >= 0.f ? 1.f : -1.f) * 1.2f * Dt / std::max(1.f, D); E.X = X + std::cos(A) * D; E.Y = Y + std::sin(A) * D; E.V = std::max(E.V, 1.2f); }
			}
		}
		// what he did about a blow meant for him, whether it reached him or not
		void NoteAnswer() { Habit.Note(Now - LastRollAt < HabitBook::AnswerWindow ? EAnswer::Roll : Now - LastGuardAt < HabitBook::AnswerWindow || Now <= GuardTo ? EAnswer::Guard : EAnswer::None); }
		void Land(Foe& E)
		{
			if (E.B != EBlow::Fire && E.B != EBlow::WickBolt) NoteAnswer();
			E.bHit = true;
			if (E.B != EBlow::Fire && E.B != EBlow::WickBolt) Coming.push_back({ Now, Id(E) });
			const bool bRed = IsRed(E.B, E.bBoss()) && !(E.W.B == EB::Veyr && E.B == EBlow::Strike);
			const int Ph = BossPhase(E);
			if (E.B == EBlow::Fire)
			{
				const Vec2 To = On(Aim) ? LobAt({ X, Y }, { Vx, Vy }, E.Lobs) : Vec2{ X + Vx * 0.45f, Y + Vy * 0.45f };
				++E.Lobs;
				Shots.push_back({ Now + LobFlight, To.X, To.Y, LobBlastM, 14.f, Id(E), false, E.X, E.Y });
				return;
			}
			if (E.B == EBlow::WickBolt) 
			{
				// straight down the line he locked, as far as Arin stands off
				const float A = std::atan2(E.Ty - E.Y, E.Tx - E.X), L = Dist(E);
				++Out.Bolts;
				Shots.push_back({ Now + L / 26.f, E.X + std::cos(A) * L, E.Y + std::sin(A) * L, 1.1f, 14.f, Id(E), true, E.X, E.Y });
				return;
			}
			if (Reaches(E)) Hurt(&E, RawDamage(E, E.B, Ph, G.bVillage), bRed, E.bBoss(), E.X, E.Y);
			// rule 9: his friends in the way of it
			if (On(OwnBlows) && HurtsFriends(E.B)) Friends(E.B, E, E.X, E.Y);
		}
		// how far O stands off a bolt's flight
		static float Off(const Shot& S, const Foe& O) { const float Dx = S.X - S.Px, Dy = S.Y - S.Py, L = std::max(0.1f, std::hypot(Dx, Dy)); return std::fabs((O.Y - S.Py) * Dx - (O.X - S.Px) * Dy) / L; }
		void Struck(Foe& O)
		{
			O.FriendAt = Now;
			O.Hp -= FriendHurt(O.Hp);
			O.S = ES::Stagger;
			O.T = FriendStagger;
			Book.Drop(Id(O));
		}
		void Friends(EBlow B, const Foe& By, float Fx, float Fy)
		{
			for (Foe& O : F)
			{
				if (&O == &By || O.Hp <= 0.f || O.bBoss() || Now - O.FriendAt < FriendEvery) continue;
				const float Dx = O.X - Fx, Dy = O.Y - Fy, Off = std::fabs(Deg(WrapR(std::atan2(Dy, Dx) - By.Face)));
				if (!FriendInBlow(B, std::hypot(Dx, Dy), Off)) continue;
				Struck(O);
			}
		}
		void TickFoe(Foe& E)
		{
			if (E.Hp <= 0.f) return;
			const float C = Clock(E);
			E.SinceHit += Dt;
			E.Window -= Dt;
			E.P.Tick(Dt);
			E.T -= Dt;
			const float D = Dist(E);
			if (E.bBoss() && TickMoves(E, D)) return;
			switch (E.S)
			{
			case ES::Chase: TickChase(E); break;
			case ES::Windup:
				E.Elapsed += Dt;
				E.V = 0.f;
				if (E.B == EBlow::WickBolt && E.Elapsed <= 0.8f) { E.Tx = X; E.Ty = Y; } // (his aim follows Arin until the line turns solid, LGCore::Wickeye::Phase)
				// (ALGEnemy::TickWickeye: the line would turn solid now; a friend in it, and the bow comes down)
				if (E.B == EBlow::WickBolt && On(OwnBlows) && E.Elapsed >= 0.8f && E.Elapsed - Dt < 0.8f)
				{
					bool bIn = false;
					for (const Foe& O : F) bIn = bIn || (&O != &E && O.Hp > 0.f && !O.bBoss() && WillBeInWay({ E.X, E.Y }, { X, Y }, { O.X, O.Y }, { O.Gx, O.Gy }));
					if (bIn) { E.S = ES::Chase; E.Cooldown = BowDownS; E.Ans = 0; E.Asked = -1.f; Book.Drop(Id(E)); break; }
				}
				if (E.B == EBlow::Leap && E.Elapsed < 0.5f * E.Tell) { E.Tx = X; E.Ty = Y; }
				if (E.T > 0.25f) { const float Turn = 1.5f * Dt * C; E.Face = WrapR(E.Face + std::max(-Turn, std::min(Turn, WrapR(std::atan2(Y - E.Y, X - E.X) - E.Face)))); }
				if (E.T <= 0.f) { E.S = ES::Strike; E.Elapsed = 0.f; E.T = E.bMove ? E.Contact + 0.05f : E.bBoss() ? 0.7f : E.B == EBlow::Grab ? 0.55f : E.B == EBlow::Bash ? 0.5f : E.B == EBlow::Strike || E.B == EBlow::Lunge ? 0.32f : 0.4f; }
				break;
			case ES::Strike:
			{
				E.Elapsed += Dt;
				const float Ang = std::atan2(Y - E.Y, X - E.X);
				if (E.B == EBlow::Leap) { const float Left = std::max(Dt, E.Contact - E.Elapsed + Dt), K = std::min(1.f, Dt / Left); E.X += (E.Tx - E.X) * K; E.Y += (E.Ty - E.Y) * K; }
				if ((E.B == EBlow::Lunge && E.Elapsed < 0.24f && D > 1.35f) || (E.B == EBlow::Grab && E.Elapsed < 0.3f && D > 1.3f) || (E.B == EBlow::Bash && E.Elapsed < 0.3f && D > 1.3f) || (E.bBoss() && E.B == EBlow::Strike && E.Elapsed < 0.3f && D > 1.8f))
				{
					const float V = E.B == EBlow::Lunge ? 9.f : E.B == EBlow::Bash ? 8.5f : 7.f;
					E.X += std::cos(Ang) * V * Dt;
					E.Y += std::sin(Ang) * V * Dt;
				}
				if (!E.bHit && E.Elapsed >= (E.B == EBlow::Fire || E.B == EBlow::WickBolt ? 0.08f : E.bMove ? E.Contact : ContactAfter(E.B, D))) Land(E);
				if (E.T > 0.f) break;
				if (E.ComboLeft > 0 && (D < 3.6f || !On(Turns)))
				{
					--E.ComboLeft;
					const bool bM = E.W.B == EB::Mardun;
					const float Base = bM ? LGCore::MardunFight::StringWindup : E.bBoss() ? 0.55f : 0.42f;
					const EBlow Nx = bM ? (E.B == EBlow::Sweep ? EBlow::Slam : EBlow::Sweep) : EBlow::Strike;
					bool bMay = true;
					if (On(Turns))
					{
						// a string's next blow fits in the book, or the string ends there
						StrikeBook::Entry En;
						En.Foe = Id(E);
						En.YawDeg = Deg(std::atan2(E.Y - Y, E.X - X));
						En.bSeen = OffSight(E) < 100.f;
						En.bStarted = true;
						En.Asked = Now;
						const float T = LGCore::FoeBrain::Tell(M, TellKind(Nx, E.bBoss(), true), OldWindup(E, Base), C, 1.f) / C;
						En.At = Now + T + ContactAfter(Nx, D);
						bMay = Book.Fits(En, ClearGap(M, Alive(false), Shooters()), GroupCap(M, G.Chapter, 0, Alive(false))) && Book.N < StrikeBook::Most;
						if (bMay) Book.E[Book.N++] = En;
					}
					if (bMay) { Begin(E, Nx, Base, true, 0.f); break; }
				}
				const bool bRed = IsRed(E.B, E.bBoss());
				float Old = E.bBoss() ? (E.W.B == EB::Veyr ? LGCore::VeyrTuningFor(BossPhase(E), true).Recover : E.W.B == EB::Mardun ? LGCore::MardunFight::Recover(LGCore::MardunFight::PhaseFor(E.Hp / E.HpMax), Difficulty::ToSave(M)) : 1.1f) : (E.B == EBlow::Strike || E.B == EBlow::Lunge ? 1.05f : 1.f);
				if (E.B == EBlow::WickBolt) Old = 1.f;
				if (!On(Openings) && E.bPunished) Old += 0.45f;
				if (E.W.F == EFoe::Rimeshell) Old += 0.6f;
				if (E.W.B != EB::Mardun && E.B != EBlow::WickBolt) Old *= Difficulty::UnleashedRecover(M) * Pace(E);
				float T = Old;
				if (On(Openings)) T = LGCore::FoeBrain::Rest(M, E.W.F, E.B, E.bString || (E.bBoss() && bRed), !E.bLanded, E.bPunished, Old, C, 1.f);
				if (E.bMove && !On(Openings)) T = 0.9f * Difficulty::UnleashedRecover(M);
				E.bMove = false;
				if (E.W.B == EB::Mardun && E.B == EBlow::Slam) T = std::max(T, LGCore::MardunFight::OpenAfterSlam(LGCore::MardunFight::PhaseFor(E.Hp / E.HpMax)));
				E.S = ES::Recover;
				E.T = T / C;
				E.bPunished = false;
				if (E.W.F == EFoe::Wickeye) E.Cooldown = E.T;
				break;
			}
			case ES::Recover: case ES::Stagger: case ES::Evade:
				E.V = 0.f;
				if (E.T <= 0.f) { E.S = ES::Chase; E.Asked = -1.f; if (Now < E.HookedTill) { E.S = ES::Stagger; E.T = E.HookedTill - Now; } } // (he leapt aside in the hook's hold: it still holds him there)
				break;
			case ES::Rush:
				if (On(Rush)) { float Rm, A; E.R.At(E.R.Seconds - E.T, Rm, A); E.X = X + std::cos(A / 180.f * Pi) * Rm; E.Y = Y + std::sin(A / 180.f * Pi) * Rm; E.V = 5.f; }
				if (E.T <= 0.f)
				{
					if (!On(Rush)) { const float A = Face + R.U(-2.4f, 2.4f); E.X = X + std::cos(A) * 2.2f; E.Y = Y + std::sin(A) * 2.2f; } // (LGCore::BossMoves::VanishAtM, out of the dark)
					E.Face = std::atan2(Y - E.Y, X - E.X);
					E.B = EBlow::RushBlow;
					Begin(E, EBlow::RushBlow, On(Tells) ? 0.4f : LGCore::BossMoves::VanishStrike, false, 0.f);
				}
				break;
			}
			// in reach and doing nothing at all
			const bool bStands = E.S == ES::Chase && E.V < 0.5f && D <= 4.1f;
			E.Stand = bStands ? E.Stand + Dt : 0.f;
			Out.LongestStand = std::max(Out.LongestStand, E.Stand);
		}

		// ---- Arin ----
		void StrikeFoe(Foe& E, bool bHeavy)
		{
			// (the Mac runs: a foe's health over the blows that landed on it: 19-26 on regular foes, 15-16 on bosses)
			float Dm = E.bBoss() ? (bHeavy ? 26.f : 14.5f) : bHeavy ? 35.f : 20.5f;
			if (Now < FuryTill) Dm *= 1.4f; // (LGComboComponent.cpp FuryDamage, FuryGainDealt)
			else Fury = std::min(100.f, Fury + Dm * 0.35f);
			E.InRow = E.SinceHit < Difficulty::ComboGap ? E.InRow + 1 : 1;
			const float Fresh = E.SinceHit;
			E.SinceHit = 0.f;
			const bool bOpen = E.S == ES::Recover && On(Openings);
			if (E.bBoss())
			{
				if (E.S == ES::Rush && !On(Rush)) return;
				if (E.S == ES::Rush && bHeavy) { E.S = ES::Stagger; E.T = RushStunnedFor; }
				// (ALGEnemy::TryDefend and NoteBossStruck: past four in a row, or mid-escape, the blade passes him by)
				using BM = LGCore::BossMoves;
				if (E.Untouched > 0.f || (E.Moves.InRow >= BM::MaxHitsInRow && Now - E.Moves.LastHit <= BM::HitGap)) return;
				if (!E.Prof.bEscapes && Now < E.HookedTill) { E.Moves.InRow = 0; E.Moves.LastHit = Now; }
				else if (E.Moves.OnHit(Now) && E.Prof.bEscapes && !bOpen) E.Untouched = 0.5f;
				++Out.HitsPlayer;
				E.Hp -= Dm;
				return;
			}
			++Out.HitsPlayer;
			// the shield takes it, until it breaks
			if (E.W.F == EFoe::Shieldbearer && E.Shield > 0 && OffNose(E) < 70.f && !(E.S == ES::Stagger) && !(bOpen && !E.bLanded)) { E.Shield -= bHeavy ? 2 : 1; Dm *= 0.15f; }
			// defences
			if (!G.bVillage && !bOpen && E.S != ES::Strike && E.S != ES::Stagger && E.S != ES::Evade && !E.P.IsBroken() && !(E.S == ES::Windup && E.Elapsed > 0.6f * E.Tell))
			{
				const bool bGuard = !bHeavy && E.S == ES::Chase && Fresh >= Difficulty::GuardFresh && R.P(Difficulty::GuardChance(M));
				if (bGuard || (E.InRow > Difficulty::ComboBreakAfter(M) && R.P(Difficulty::ComboBreakChance(M))))
				{
					E.Hp -= bGuard ? Dm * 0.1f : 0.f;
					E.InRow = 0;
					E.S = ES::Evade;
					E.T = Difficulty::EvadeSeconds;
					E.bCounter = true;
					E.Asked = -1.f;
					Book.Drop(Id(E));
					if (!bGuard) { const float A = std::atan2(E.Y - Y, E.X - X) + R.U(-0.7f, 0.7f); E.X = X + std::cos(A) * 3.6f; E.Y = Y + std::sin(A) * 3.6f; }
					return;
				}
			}
			E.Hp -= Dm;
			const Poise::EBlow Pb = bHeavy ? Poise::EBlow::Heavy : Poise::EBlow::Light;
			const bool bWas = E.P.IsBroken(), bBroke = E.P.Apply(Pb);
			if (Poise::Interrupts(Pb, bBroke, bWas, E.S == ES::Windup || E.S == ES::Strike, false)) { E.S = ES::Stagger; E.T = bBroke ? Poise::BreakStagger : 0.6f; E.ComboLeft = 0; E.Plan = 0; Book.Drop(Id(E)); }
			if (E.Hp <= 0.f) Fell(E);
		}
		void Fell(const Foe& E)
		{
			Book.Drop(Id(E));
			Hp = std::min(HpMax, Hp + (M == EMode::Godslayer ? 7.5f : 15.f) * (E.W.F == EFoe::Wickeye ? 2.f : 1.f));
		}
		void TickArin()
		{
			Imm = std::max(0.f, Imm - Dt);
			Stag = std::max(0.f, Stag - Dt);
			Slow = std::max(0.f, Slow - Dt);
			Vx = Vy = 0.f;
			const bool bRolling = Now - Roll < 0.8f, bGuard = Now <= GuardTo;
			St = std::min(100.f, St + Dt * (Swing >= 0.f ? 4.f : bRolling ? 10.f : bGuard ? 0.f : 24.f));
			if (bRolling) { const float K = Now - Roll < 0.5f ? 3.3f / 0.5f : 0.f; Vx = RollX * K; Vy = RollY * K; X += Vx * Dt; Y += Vy * Dt; return; }
			if (Stag > 0.f) return;
			// an answer that is due
			Foe* Due = nullptr;
			for (Foe& E : F)
				if (E.Hp > 0.f && E.Ans && Now >= E.AnsAt && (E.S == ES::Windup || (E.S == ES::Strike && !E.bHit) || InFlight(E)) && (!Due || E.AnsAt < Due->AnsAt)) Due = &E;
			for (Foe& E : F) if (E.Hp > 0.f && E.Ans && Now > E.AnsAt + 0.9f) E.Ans = 0;
			const bool bHeld = Swing >= 0.f && Swing < (Sk.Greed > 0.1f ? 0.26f : 0.16f);
			if (Due && !bHeld)
			{
				const float Range = Dist(*Due);
				const bool bCould = Due->B == EBlow::Fire || Due->B == EBlow::WickBolt || Due->bBoss() ? Range < 14.f : Range < 5.f;
				const float A = std::atan2(Due->Y - Y, Due->X - X);
				if (!bCould) Due->Ans = 0;
				// a leap's ring lies on the ground from the start of its tell and holds still for the second half: who answers it early
				// does not roll on the spot, he runs out of it (LGBossMovesRuntime.cpp, LeapSmash)
				else if (Due->B == EBlow::Leap && Due->Ans == 1 && !Due->bPatient) { Leaves = Id(*Due); Due->Ans = 0; Swing = -1.f; GuardTo = -9.f; }
				else if (Due->Ans == 1 && St >= 23.f)
				{
					St -= 23.f;
					Roll = LastRollAt = Now;
					Imm = std::max(Imm, 0.46f);
					const float Way = A + Pi + R.U(-1.2f, 1.2f);
					RollX = std::cos(Way);
					RollY = std::sin(Way);
					Swing = -1.f;
					GuardTo = -9.f;
					Due->Ans = 0;
					Face = A;
					return;
				}
				else if (Due->Ans == 2)
				{
					Swing = -1.f;
					GuardFace = Face = A;
					LastGuardAt = Now;
					ParryTo = Now + Difficulty::ParryWindow(M, 0.2f);
					GuardTo = Now + 0.55f + (Due->bParry ? 0.f : 0.35f);
					Due->Ans = 0;
				}
				else Due->Ans = 0;
			}
			if (Now <= GuardTo) return;
			if (Leaves)
			{
				const Foe& L = F[static_cast<size_t>(Leaves - 1)];
				if (L.Hp <= 0.f || L.B != EBlow::Leap || (L.S != ES::Windup && L.S != ES::Strike) || L.bHit) Leaves = 0;
				else
				{
					const float Dx = X - L.Tx, Dy = Y - L.Ty, A = std::hypot(Dx, Dy) > 0.2f ? std::atan2(Dy, Dx) : std::atan2(Y - L.Y, X - L.X);
					if (std::hypot(Dx, Dy) > LGCore::BossMoves::ShockReachM + 0.4f) return;
					Vx = std::cos(A) * 5.9f;
					Vy = std::sin(A) * 5.9f;
					X += Vx * Dt;
					Y += Vy * Dt;
					return;
				}
			}
			// FURY when it is full, FIRE when it is ready (ALGCharacter::SurgeFire: a cone 12 m ahead, 48, every 4.5 s, a cast of 0.65 s;
			// his from the end of Chapter I), if the thumb thinks of them
			if (Fury >= 100.f && R.P(Sk.Hook * 0.05f)) { Fury = 0.f; FuryTill = Now + 10.f; }
			if (Casting > 0.f) { Casting -= Dt; return; }
			if (G.Chapter > 1 && Now >= NextFire && Swing < 0.f && R.P(Sk.Hook * 0.03f))
			{
				bool bAny = false;
				for (Foe& E : F) if (E.Hp > 0.f && Dist(E) < 12.f && OffSight(E) < 37.f && !(E.S == ES::Rush && !On(Rush)))
				{
					bAny = true;
					E.Hp -= 48.f;
					if (E.Hp <= 0.f) Fell(E);
				}
				if (bAny) { NextFire = Now + 4.5f; Casting = 0.65f; Chain = 0; return; }
			}
			// who to strike: the open one near him, else the nearest, a shooter when he is the last or close
			Foe* To = nullptr;
			float Best = 1e9f;
			for (Foe& E : F)
			{
				if (E.Hp <= 0.f) continue;
				if (E.S == ES::Rush && !On(Rush)) continue;
				const float Sc = Dist(E) - (E.S == ES::Recover || E.S == ES::Stagger ? 1.5f : 0.f) + E.Hp / E.HpMax * 0.6f;
				if (Sc < Best) { Best = Sc; To = &E; }
			}
			if (!To) return;
			const float A = std::atan2(To->Y - Y, To->X - X), D = Dist(*To);
			const float Ease = std::max(-7.f * Dt, std::min(7.f * Dt, WrapR(A - Face)));
			Face = WrapR(Face + Ease);
			// a mark on the ground under him: he steps out of it if he reads it
			if (Swing >= 0.f)
			{
				Swing += Dt;
				if (!bSwingHit && Swing >= 0.16f) { bSwingHit = true; for (Foe& E : F) if (E.Hp > 0.f && Dist(E) < 2.9f && (&E == To || OffSight(E) < 55.f)) StrikeFoe(E, bSwingHeavy); /* his blow sweeps: HandleSweep */ }
				if (Swing >= (bSwingHeavy ? Sk.Tap * 1.5f : Sk.Tap)) { Swing = -1.f; if (Chain >= 5) { Chain = 0; NextSwing = Now + 0.35f; } }
				return;
			}
			// he holds his blow when a tell he means to answer is close to landing
			bool bWaits = false;
			for (const Foe& E : F) if (E.Hp > 0.f && E.Ans && E.S == ES::Windup && E.AnsAt - Now < 0.35f && Dist(E) < 5.f) bWaits = true;
			if (bWaits && !R.P(Sk.Greed * 0.2f)) return;
			if (To->bBoss())
			{
				const bool bC = To->S == ES::Chase;
				if (bC && !bBossChased && R.P(0.7f)) BackTill = Now + 2.5f;
				if (!bC && To->S != ES::Windup) BackTill = -9.f;
				bBossChased = bC;
			}
			// PULL takes a shield off him (ALGCharacter's counters), if the thumb knows it
			if (To->W.F == EFoe::Shieldbearer && To->Shield > 0 && D < 8.f && Now >= NextPull)
			{
				NextPull = Now + 4.f;
				if (R.P(Sk.Hook)) { To->Shield = 0; To->S = ES::Stagger; To->T = 0.8f; Book.Drop(Id(*To)); NextSwing = Now + 0.5f; return; }
			}
			if (D < 2.5f && !(To->bBoss() && Now < BackTill))
			{
				if (Now < NextSwing) return;
				if (Chain == 0 && R.P(Sk.Pause)) { NextSwing = Now + 0.4f; return; }
				Swing = 0.f;
				bSwingHit = false;
				++Chain;
				bSwingHeavy = Chain == 4 && R.P(0.6f);
				return;
			}
			if (To->bBoss() && Now < BackTill && D < 6.f)
			{
				// hit and step back: he lets the boss come
				Vx = -std::cos(A) * 3.f;
				Vy = -std::sin(A) * 3.f;
				X += Vx * Dt;
				Y += Vy * Dt;
				return;
			}
			if (To->bBoss() && Now < BackTill) return;
			const float V = 5.9f * (Slow > 0.f ? 0.6f : 1.f);
			Vx = std::cos(A) * V;
			Vy = std::sin(A) * V;
			X += Vx * Dt;
			Y += Vy * Dt;
		}
		// a defeat by a boss starts again at the phase reached, Arin whole (LGVeyr.h "A defeat"); how many tries it took
		int RunTries(int Most)
		{
			float Frac = 1.f;
			for (int T = 1; T <= Most; ++T)
			{
				if (T > 1)
				{
					const float Start = LGCore::VeyrFight::StartFraction(LGCore::VeyrFight::PhaseFor(Frac));
					const unsigned Seed = R.Next();
					Fight Again(G, Sk, M, Rules, Seed);
					Again.F[0].Hp = Again.F[0].HpMax * Start;
					if (Again.Run().bWon) return T;
					Frac = std::min(Frac, Again.F[0].Hp / Again.F[0].HpMax);
				}
				else if (Run().bWon) return T;
				else Frac = F[0].Hp / F[0].HpMax;
			}
			return Most + 1;
		}
		// asked for as ALGEnemy::ShowRest, WayNow and ShowPose do
		void NotePoses()
		{
			Were.resize(F.size(), ES::Chase);
			Nth.resize(F.size(), 0);
			for (size_t K = 0; K < F.size(); ++K)
			{
				const Foe& E = F[K];
				const ES Was = Were[K];
				Were[K] = E.Hp > 0.f ? E.S : ES::Chase;
				if (Were[K] != ES::Recover || Was == ES::Recover) continue;
				const int Foe_ = static_cast<int>(K);
				const bool bBoss = E.bBoss(), bRed = IsRed(E.B, bBoss) || (E.W.B == EB::Veyr && E.B == EBlow::Sweep);
				const bool bHeavy = bBoss ? E.B != EBlow::Sweep && E.B != EBlow::Strike && E.B != EBlow::Grab : E.B == EBlow::Bash || E.B == EBlow::Smash;
				const FP::EBody B = BodyIn(E.W, Foe_);
				Showing S;
				S.M = FP::PickRest(E.W.F, E.B, E.bString, !E.bLanded, E.T, bHeavy, bRed);
				const char* Others[16];
				int N = 0;
				for (const Showing& O : Poses) if (!bBoss && N < 16 && O.Foe != Foe_ && O.Clip && Now - O.At < 0.6f && O.Till > Now) Others[N++] = O.Clip;
				FP::Plan P = FP::PlanOf(B, S.M, bBoss, FP::WayOf(B, S.M, bBoss, Foe_ + Nth[K], Others, N));
				FP::Vary(P, Foe_, Nth[K]++);
				S.At = Now;
				S.Till = Now + E.T;
				S.From = Now + (P.Middle() < 0 && P.HeadSeconds() <= 0.f ? std::max(0.f, E.T - P.TailSeconds()) : P.Wait);
				S.Foe = Foe_;
				S.Clip = P.Empty() ? nullptr : P.R[0]->Clip;
				S.Body = B;
				S.bLanded = E.bLanded;
				Poses.push_back(S);
			}
		}
		Result Run()
		{
			int Frames = 0, Quiet = 0, Dead = 0;
			const float Limit = 240.f;
			const bool bBossFight = F[0].bBoss(); // (the chapters' "until": a boss's beat is over when he falls)
			auto Over = [&] { return bBossFight ? F[0].Hp <= 0.f : Alive(false) == 0; };
			while (Now < Limit && Hp > 0.f && !Over())
			{
				Now += Dt;
				if (On(Turns)) Book.Prune(Now);
				float Near = 99.f;
				for (const Foe& E : F) if (E.Hp > 0.f) Near = std::min(Near, Dist(E));
				Habit.Tick(Dt, Near);
				TickArin();
				for (Foe& E : F)
				{
					const float Wx = E.X, Wy = E.Y;
					TickFoe(E);
					E.Gx = (E.X - Wx) / Dt;
					E.Gy = (E.Y - Wy) / Dt;
					if (std::hypot(E.Gx, E.Gy) > 8.f) E.Gx = E.Gy = 0.f; // (a dodge is one step here)
				}
				for (size_t I = 0; I < Shots.size();)
				{
					const Shot S = Shots[I];
					if (Now < S.At) { ++I; continue; }
					Shots.erase(Shots.begin() + static_cast<long>(I));
					Foe& By = F[static_cast<size_t>(S.From - 1)];
					NoteAnswer();
					Coming.push_back({ Now, S.From });
					// (ALGFireOrb::Tick: a bolt ends on the first foe within 75 cm of its flight)
					if (S.bWick && On(OwnBlows))
					{
						Foe* In = nullptr;
						for (Foe& O : F) if (&O != &By && O.Hp > 0.f && !O.bBoss() && InWay({ S.Px, S.Py }, { S.X, S.Y }, { O.X, O.Y }) && Off(S, O) < BoltHalfM && (!In || std::hypot(O.X - S.Px, O.Y - S.Py) < std::hypot(In->X - S.Px, In->Y - S.Py))) In = &O;
						if (In) { ++Out.Stopped; if (Now - In->FriendAt >= FriendEvery) Struck(*In); continue; }
					}
					if (std::hypot(X - S.X, Y - S.Y) < S.R) Hurt(nullptr, S.Damage, false, false, S.Px, S.Py);
					if (On(OwnBlows)) Friends(S.bWick ? EBlow::WickBolt : EBlow::Fire, By, S.X, S.Y);
				}
				++Frames;
				if (On(Openings)) NotePoses();
				bool bThreat = !Shots.empty(), bAny = bThreat;
				for (const Foe& E : F)
				{
					if (E.Hp <= 0.f) continue;
					bThreat = bThreat || E.S == ES::Windup || E.S == ES::Strike;
					bAny = bAny || E.S == ES::Windup || E.S == ES::Strike || E.S == ES::Rush || E.S == ES::Evade || E.V >= 0.5f;
				}
				Quiet += bThreat ? 0 : 1;
				Dead += bAny ? 0 : 1;
			}
			Out.bWon = Hp > 0.f && Over();
			Out.Seconds = Now;
			Out.Quiet = static_cast<float>(Quiet) / static_cast<float>(std::max(1, Frames));
			Out.Dead = static_cast<float>(Dead) / static_cast<float>(std::max(1, Frames));
			for (size_t I = 1; I < LandTimes.size(); ++I) { const float D = LandTimes[I] - LandTimes[I - 1]; if (D > 0.30f && D < 0.80f) ++Out.Together; }
			// three foes whose blows came to land within one roll
			for (size_t I = 0; I < Coming.size(); ++I)
			{
				int Who[3] = { Coming[I].Foe, 0, 0 }, N = 1;
				for (size_t K = I + 1; K < Coming.size() && Coming[K].At - Coming[I].At <= StrikeBook::Pair + 0.1f; ++K) if (N < 3 && Coming[K].Foe != Who[0] && Coming[K].Foe != Who[1]) Who[N++] = Coming[K].Foe;
				if (N >= 3) ++Out.Three;
			}
			return Out;
		}
	};

	struct Cell { float Win = 0.f, Seconds = 0.f, Hits = 0.f, Quiet = 0.f, Dead = 0.f, Stand = 0.f, StandWorst = 0.f, Wait = 0.f, HpMin = 0.f, HitsMin = 0.f, Awkward = 0.f, AttMin = 0.f, LandMin = 0.f; int Three = 0, Bolts = 0, Stopped = 0, Cut = 0; };
	Cell Play(const Group& G, const Skill& S, EMode M, int Rules, int N)
	{
		Cell C;
		float T = 0.f, Hp = 0.f;
		std::vector<float> Waits;
		for (int I = 0; I < N; ++I)
		{
			const Result R = Fight(G, S, M, Rules, static_cast<unsigned>(I * 7919 + 17)).Run();
			C.Win += R.bWon ? 1.f : 0.f;
			C.Seconds += R.Seconds;
			C.Hits += static_cast<float>(R.Hits);
			C.Quiet += R.Quiet;
			C.Dead += R.Dead;
			C.Stand += R.LongestStand;
			C.StandWorst = std::max(C.StandWorst, R.LongestStand);
			C.Awkward += static_cast<float>(R.Together);
			C.Three += R.Three;
			C.Bolts += R.Bolts;
			C.Stopped += R.Stopped;
			C.Cut += R.Cut;
			C.AttMin += static_cast<float>(R.Attacks);
			C.LandMin += R.HitsPlayer;
			Waits.push_back(R.LongestWait);
			T += R.Seconds;
			Hp += R.HpLost;
		}
		const float K = 1.f / static_cast<float>(N);
		std::sort(Waits.begin(), Waits.end());
		C.Wait = Waits[Waits.size() * 95 / 100];
		C.HpMin = Hp / T * 60.f;
		C.HitsMin = C.Hits / T * 60.f;
		C.Awkward = C.Awkward / T * 60.f;
		C.AttMin = C.AttMin / T * 60.f;
		C.LandMin = C.LandMin / T * 60.f;
		C.Win *= K; C.Seconds *= K; C.Hits *= K; C.Quiet *= K; C.Dead *= K; C.Stand *= K;
		return C;
	}
	std::string Name(const Group& G, const Skill& S, EMode M) { return std::string(G.Name) + ", " + S.Name + ", " + Difficulty::Name(M); }
}

int main(int Argc, char** Argv)
{
	const int N = Argc > 2 ? std::max(20, std::atoi(Argv[2])) : 200;
	const bool bAll = Argc > 3;
	const std::vector<Group> Gs = Groups();
	for (EMode M : { EMode::Story, EMode::Warrior, EMode::Godslayer })
	{
		if (M == EMode::Godslayer && !bAll) continue;
		std::printf("%s: %d fights a cell; before (lg.FoeRules 0) -> after\n%-36s %-8s | %-13s | %-13s | %-13s | %-13s | %-13s | %-13s\n", Difficulty::Name(M), N, "group", "player", "wins %", "seconds", "hits taken", "no threat %", "nobody acts %", "stands s (max)");
		for (const Group& G : Gs)
			for (const Skill* S : { &Novice, &Average, &Expert })
			{
				const Cell A = Play(G, *S, M, 0, N), B = Play(G, *S, M, All, N);
				std::printf("%-36s %-8s | %4.0f -> %4.0f  | %4.0f -> %4.0f  | %4.1f -> %4.1f  | %4.0f -> %4.0f  | %4.1f -> %4.1f  | %4.1f -> %4.1f  wait95 %.1f\n", G.Name, S->Name, A.Win * 100.f, B.Win * 100.f, A.Seconds, B.Seconds, A.Hits, B.Hits, A.Quiet * 100.f, B.Quiet * 100.f, A.Dead * 100.f, B.Dead * 100.f, A.StandWorst, B.StandWorst, B.Wait);
				Check(B.StandWorst <= 2.f, "no foe stands in reach for more than 2 s: " + Name(G, *S, M));
				// a boss's own moves and the foes he calls keep the limit too, nothing of his cuts his rest, and an
				// archer does not shoot his shield
				if (G.W[0].F == EFoe::Boss || B.Bolts > 0) std::printf("    three at once %d -> %d, rests cut %d -> %d, bolts on a friend %d of %d\n", A.Three, B.Three, A.Cut, B.Cut, B.Stopped, B.Bolts);
				if (GroupCap(M, G.Chapter, 0, static_cast<int>(G.W.size())) < 3) Check(B.Three == 0, "never three blows within one roll where the limit is two: " + Name(G, *S, M));
				Check(B.Cut == 0, "no boss leaves his opening: " + Name(G, *S, M));
				// (those left are friends who fight at Arin's side and cross the line in its last half second: rule 9
				// as it is meant.)
				Check(B.Stopped * 6 <= B.Bolts, "at most one bolt in six ends on a friend: " + Name(G, *S, M));
				if (S == &Expert) Check(B.Win >= 0.95f, "an expert wins at least 95%: " + Name(G, *S, M));
				if (S == &Average) Check(B.Win >= 0.75f, "an average player wins at least 75%: " + Name(G, *S, M));
				if (S == &Novice && G.Chapter == 1)
				{
					// a novice's mode is Story: at the first try. On Warrior Veyr may take him three (he keeps the phase he reached)
					float Three = B.Win;
					if (G.W[0].B == EB::Veyr)
					{
						float Was = 0.f;
						Three = 0.f;
						for (int I = 0; I < N; ++I) { Three += Fight(G, *S, M, All, static_cast<unsigned>(I * 7919 + 17)).RunTries(3) <= 3 ? 1.f : 0.f; Was += Fight(G, *S, M, 0, static_cast<unsigned>(I * 7919 + 17)).RunTries(3) <= 3 ? 1.f : 0.f; }
						Three /= static_cast<float>(N);
						std::printf("    (within three tries, from the phase reached: %.0f -> %.0f%%)\n", Was * 100.f / static_cast<float>(N), Three * 100.f);
					}
					Check((M == EMode::Story ? B.Win : Three) >= 0.50f, "a novice wins at least half of Chapter I: " + Name(G, *S, M));
				}
			}
	}
	// the model beside the game: the bot's hits a minute by the old rules
	std::printf("the model against the game, old rules, Warrior: the expert bot, a minute (model / Mac runs)\n");
	float Off = 0.f, Kn = 0.f;
	for (const Group& G : Gs)
	{
		if (G.BotHits <= 0.f) continue;
		const Cell A = Play(G, Bot, EMode::Warrior, 0, N);
		std::printf("  %-36s hits taken %5.1f / %5.1f   attacks %5.1f / %5.1f   lands %5.1f / %5.1f   health a hit %4.1f   wins %3.0f / %3.0f%%  (%.0f s)\n", G.Name, A.HitsMin, G.BotHits, A.AttMin, G.BotAttacks, A.LandMin, G.BotLands, A.HpMin / std::max(0.1f, A.HitsMin), A.Win * 100.f, G.BotWins, A.Seconds);
		Off += std::fabs(std::log(std::max(1.f, A.HitsMin) / G.BotHits));
		Kn += 1.f;
	}
	std::printf("  typical error: a factor of %.2f\n", std::exp(Off / Kn));
	// one habit is punished
	for (int I : { 3, 5, 9 })
	{
		const Cell A = Play(Gs[static_cast<size_t>(I)], Expert, EMode::Warrior, All, N), Gu = Play(Gs[static_cast<size_t>(I)], Guarder(), EMode::Warrior, All, N), Ro = Play(Gs[static_cast<size_t>(I)], Roller(), EMode::Warrior, All, N), G0 = Play(Gs[static_cast<size_t>(I)], Guarder(), EMode::Warrior, All & ~static_cast<int>(Habits), N), R0 = Play(Gs[static_cast<size_t>(I)], Roller(), EMode::Warrior, All & ~static_cast<int>(Habits), N);
		std::printf("  %-36s health lost a minute: mixes %.0f, only guards %.0f (without rule 6 %.0f), only rolls %.0f (without rule 6 %.0f)\n", Gs[static_cast<size_t>(I)].Name, A.HpMin, Gu.HpMin, G0.HpMin, Ro.HpMin, R0.HpMin);
	}
	// what the rests look like. (a boss went down after every blow, 9 to 16 times a minute, one in four of them after a
	// blow that had hit Arin; two of three Thornlings knelt and rose in step in 97 fights of 100, two at the lantern
	// line in 82)
	std::printf("what the rests look like, an average player, %d fights a cell\n", std::max(20, N / 2));
	for (EMode M : { EMode::Story, EMode::Warrior, EMode::Godslayer })
		for (const Group& G : Gs)
		{
			const bool bBoss = G.W[0].F == EFoe::Boss;
			const int Fights = std::max(20, N / 2);
			int Rests = 0, Bare = 0, Down = 0, DownLanded = 0, Roars = 0, InStep = 0, DownInStep = 0;
			float Min = 0.f;
			for (int I = 0; I < Fights; ++I)
			{
				Fight F(G, Average, M, All, static_cast<unsigned>(I * 7919 + 17));
				Min += F.Run().Seconds / 60.f;
				bool bStep = false, bDownStep = false;
				for (size_t A = 0; A < F.Poses.size(); ++A)
				{
					const Showing& S = F.Poses[A];
					Bare += S.Clip == nullptr;
					if (!bBoss || S.Foe == 0) { ++Rests; Down += FP::Falls(S.M); DownLanded += FP::Falls(S.M) && S.bLanded; Roars += S.M == FP::EMoment::Threat; }
					for (size_t K = A + 1; K < F.Poses.size() && F.Poses[K].At < S.At + 2.f; ++K)
					{
						const Showing& O = F.Poses[K];
						if (O.Foe == S.Foe || !Alike(S, O) || std::fabs(S.From - O.From) >= 0.35f) continue;
						bStep = true;
						bDownStep = bDownStep || (FP::Falls(S.M) && FP::Falls(O.M));
					}
				}
				InStep += bStep;
				DownInStep += bDownStep;
			}
			const std::string Who_ = Name(G, Average, M);
			Check(Rests > 0 && Bare == 0, "every rest shows something: " + Who_ + ": " + std::to_string(Bare) + " of " + std::to_string(Rests) + " do not");
			if (bBoss)
			{
				const float A = static_cast<float>(Down) / Min;
				std::printf("  %-9s %-36s down %4.1f times a minute, roars over Arin %3.1f, of %4.1f rests\n", Difficulty::Name(M), G.Name, A, static_cast<float>(Roars) / Min, static_cast<float>(Rests) / Min);
				Check(DownLanded == 0, "a blow that hit Arin never takes a boss off his feet: " + Who_);
				Check(A >= 4.f && A <= 15.f, "a boss is down now and then, not after everything: " + Who_ + ": " + std::to_string(A) + " a minute");
				Check(Down * 100 <= Rests * 80, "and he has another thing to show: " + Who_);
			}
			else if (G.W.size() > 1)
			{
				std::printf("  %-9s %-36s two begin the same within a third of a second in %3d%% of the fights, down together in %d%%\n", Difficulty::Name(M), G.Name, InStep * 100 / Fights, DownInStep * 100 / Fights);
				Check(InStep * 4 <= Fights, "no dancers: " + Who_ + ": in " + std::to_string(InStep) + " fights of " + std::to_string(Fights));
				Check(DownInStep * 20 <= Fights, "nobody kneels beside a man who does the same: " + Who_ + ": in " + std::to_string(DownInStep) + " fights of " + std::to_string(Fights));
			}
		}
	std::printf("foe fights: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
