// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// What a foe thinks: eleven rules. Each is its own bit in lg.FoeRules (0: none of them), and a pure function or a small record
// here, so Tests/LGFoeBrainTests.cpp checks the rules and Tests/LGFoeFightTests.cpp fights whole groups with them; the runtime
// (ALGEnemy, ULGAttackTokenSubsystem) only asks. Every number in threes is Story / Warrior / Godslayer.
//   1 Turns      a foe books the moment its blow lands: two within one roll, then a gap; a waiting foe runs to a flank
//   2 Tells      the shortest tell of a blow, its colour, and a flash that always comes 0.45 s before it lands
//   3 Openings   the rest after a foe's last blow, never cut; longer when it missed
//   4 Distance   a boss picks from what reaches Arin, and closes the gap at a run
//   5 Rush       a boss does not vanish, he runs round Arin in plain sight
//   6 Habits     ten of twelve answers the same: one foe answers it
//   7 Gaits      each kind moves its own way
//   8 Aim        shooters need sight, lead a runner, and every third lob cuts off the way out
//   9 OwnBlows   a foe's big blow staggers the foes it meets
//   10 Howl      Veyr's howl is choked by striking the flame in his chest
//   11 Help      after three deaths on a beat, a little more time (Story, half of it on Warrior)
#pragma once

#include "LGCore/LGDifficulty.h"

#include <cmath>

namespace LGCore::FoeBrain
{
	using EMode = Difficulty::EMode;

	// ---- lg.FoeRules ----
	enum ERule : int
	{
		Turns = 1, Tells = 2, Openings = 4, Distance = 8, Rush = 16, Habits = 32, Gaits = 64, Aim = 128, OwnBlows = 256, Howl = 512, Help = 1024,
		All = 2047
	};
	constexpr bool Has(int Rules, ERule R) { return (Rules & R) != 0; }
	constexpr float Pick(EMode M, float Story, float Warrior, float Godslayer) { return M == EMode::Godslayer ? Godslayer : M == EMode::Warrior ? Warrior : Story; }

	enum class EFoe { Raider, Rimeshell, Wickeye, Shieldbearer, Warden, Drowned, Thornling, Boss };
	// the blows by the names ALGEnemy::KindAttack uses ("" is a plain blow, "lunge" a plain blow that leaps the gap)
	enum class EBlow { Strike, Lunge, Heavy, Smash, Bash, Grab, Spray, Knife, Fire, WickBolt, Thorns, Slam, Sweep, Wave, Gale, Still, Bolt, Leap, RushBlow, Count };
	EBlow BlowOf(const char* KindAttack, bool bLunge, bool bHeavy);
	const char* NameOf(EBlow B);

	// ---- 2. every blow tells the truth ----
	enum class ETell { First, String, Red };
	// red: a guard does not hold it (roll it, or leave its mark). Amber: guard, parry or roll
	bool IsRed(EBlow B, bool bBoss);
	ETell TellKind(EBlow B, bool bBoss, bool bString);
	// the shortest tell in real seconds; it is put on last, after the mode, the pace and a boss's speed-up
	float TellFloor(EMode M, ETell T);
	// the wind-up's timer: Old is 1.0.49's number, Clock the foe's own time (a boss in his last phase runs at 1.3), Help
	// rule 11's share. Never shorter than the floor in the player's seconds
	float Tell(EMode M, ETell T, float Old, float Clock, float Help);
	// from the end of the wind-up to the blow landing
	float ContactAfter(EBlow B, float DistM);
	// the flash: this long before the blow lands, on every blow of every foe, held ones too
	constexpr float FlashLead = 0.45f, FlashLasts = 0.12f;
	inline float FlashAt(float TellS, float Contact) { return TellS + Contact - FlashLead; }
	// the glow through a wind-up, 0..1 of full: dim and rising, full at the flash, then on until it lands
	float Glow(float Elapsed, float TellS, float Contact);
	constexpr float RedGlowScale = 2.f;
	// the clip is as long as the real tell: its contact frame stands at the same share of it whatever the mode made of the
	// wind-up. Authored and Tail are the numbers the old call used (0.85 s, and 0.32 + 0.6 s after it)
	float ClipSeconds(float Authored, float Tail, float Contact, float TellS);
	// no blow takes more than this share of Arin's full health
	constexpr float RegularCap = 0.25f, BossCap = 0.40f;
	inline float CapBlow(float Blow, bool bBoss, float MaxHealth) { const float C = (bBoss ? BossCap : RegularCap) * MaxHealth; return Blow > C ? C : Blow; }
	// the arrow at the screen's edge for a foe winding up out of sight
	// (by the blow. Only a thrower's reached past 9 m; a Thornling's thorns run 10 m, and the gods' gale, stillness and bolt come
	// from as far: they struck from outside the picture with no arrow)
	inline bool ComesFromAfar(EBlow B) { return B == EBlow::Fire || B == EBlow::WickBolt || B == EBlow::Thorns || B == EBlow::Gale || B == EBlow::Still || B == EBlow::Bolt || B == EBlow::Wave; }
	inline float ArrowReachCm(EBlow B) { return ComesFromAfar(B) ? 1800.f : 900.f; }

	// ---- 3. every attack ends in an opening ----
	// the rest after the last blow, in the player's seconds. bMissed: it met nothing (or, for a line, a lob or a shot, always)
	// those a boss calls to his side carry this much (120 before): two more in his fight, and still one an average thumb wins
	float RestFloor(EMode M, EFoe F, EBlow B, bool bString, bool bMissed);
	// the recovery's timer: Old is 1.0.49's (already cut by the mode and the pace); a perfect dodge adds its whole 0.45 s
	float Rest(EMode M, EFoe F, EBlow B, bool bString, bool bMissed, bool bPerfect, float Old, float Clock, float Help);
	constexpr float PerfectRest = 0.45f, PerfectBreather = 0.4f, ParryBreather = 0.8f, ParryImmune = 0.35f;

	// ---- 1. take turns to land, never to think ----
	// the gap between two groups of blows, and the most blows in one group
	float ClearGap(EMode M, int Alive, int Shooters = 0);
	// (Alive: how many foes live: three only out of a crowd of five or more)
	int GroupCap(EMode M, int Chapter, int HelpStep, int Alive = 8);
	// a string's later blows by the number alive (Old: 1.0.49's roll)
	int StringBlows(EMode M, int Alive, int Old);

	struct StrikeBook
	{
		static constexpr float Pair = 0.30f;     // one roll (0.46 s safe) meets both
		static constexpr float Floor = 0.80f;    // a roll's length: the next blow may be met by the next roll
		static constexpr float PairArcDeg = 100.f, LookAheadS = 6.f;
		static constexpr int Most = 16;
		// Asked: since when this foe has waited for its turn (the longest wait goes first)
		struct Entry { float At = -99.f; int Foe = 0; float YawDeg = 0.f; bool bShooter = false, bSeen = true, bStarted = false; float Asked = 0.f; };
		Entry E[Most];
		int N = 0;

		static float Turn(float A, float B) { const float D = std::fabs(std::fmod(A - B, 360.f)); return D > 180.f ? 360.f - D : D; }
		// may this blow land at X.At? Clear: the gap between groups; Cap: blows in one group (3 only with one shooter)
		// bOverYounger: past the bookings, not yet begun, of foes that have waited less
		bool Fits(const Entry& X, float Clear, int Cap, bool bOverYounger = false) const;
		// the first free moment from X.At on, booked; -1: none within LookAheadS (the foe asks again). A booking of a
		// foe that has waited less gives way, and that foe asks again
		float Reserve(Entry X, float Clear, int Cap);
		void Drop(int Foe);
		void DropWaiting(int Foe);       // only what it has not started
		void Prune(float Now);
		void Breathe(float S);           // a parry: every blow not yet wound up waits S longer
		int Find(int Foe) const;         // its next blow not yet started (-1: none)
		void Slide(int Foe, float At);   // a started blow lands later than booked (hit-stop, a held blow)
		void Clear() { N = 0; }

		// may this foe start now? Lead: its tell and the blow's way to Arin. Books the first free moment the first time, says
		// yes when that moment is Lead away. WaitS: how long it still has to wait
		bool Ask(const Entry& Me, float Now, float Lead, float ClearS, int Cap, float& WaitS);
		static constexpr float Late = 0.12f; // (a frame or two late still lands in its place)
		// a blow that does not wait its turn (a boss's leap, his grab, his blow out of the rush): those booked and not yet
		// begun give way and ask again, but a blow already in the air is never joined out of turn: it lands at the first
		// moment from X.At on that is free of them, and its tell is that much longer. Returns when (-1: nowhere in 6 s)
		float Claim(Entry X, float Clear, int Cap);
		void Landed(int Foe, float Now); // it came down sooner than booked: the gap is counted from here
	};
	// a fight with a pace of its own (nearly every beat of the story) books no turns: there two blows never begin closer
	// together than its gap, one second. That alone is not enough: a slow blow and a quick one can still land 0.3 to
	// 0.8 s apart, and the second meets Arin as he comes out of the roll from the first. So: when Me's blow may land,
	// with those of Air on their way: with one of them, where one
	// roll meets both, or a roll's length clear of it. Never sooner than its own tell
	float ClearOfRoll(const StrikeBook::Entry& Me, StrikeBook Air);

	// where a foe whose turn has not come goes: a place on Arin's flank it can lunge from, never still
	constexpr float FlankNear = 3.3f, FlankFar = 3.9f, ProwlMps = 1.6f;
	struct Spot { float YawDeg = 0.f, RadiusM = 3.6f; };
	// Index: this foe's place among those waiting; Side: the side it stands on now (+1 / -1). Off Arin's view line
	Spot FlankSpot(int Index, int Side, float WaitedS);
	// its speed on the way (M/s): it runs, then prowls, and never stands
	float FlankSpeed(float GapM);

	// the slide round Arin that keeps two foes apart, so that the group surrounds him instead of queuing in front (LGEnemy.cpp,
	// TickChase; lg.FoeSpread). Counted as the runtime counts it, along FVector(-U.Y, U.X) with U the way from the foe to Arin:
	// a foe at the angle A round him has U = (-cos A, -sin A), so that way is (sin A, -cos A), the way on which his own angle
	// FALLS. DaRad is the neighbour's angle less his own: a neighbour ahead of him (DaRad > 0) must push him to the falling
	// side, a POSITIVE slide. (With the sign turned round neighbours would draw together.) M/s; 0 from SpreadRad (100
	// degrees) on. Two on one angle part by their numbers
	constexpr float SpreadRad = 1.75f, SpreadGain = 1.4f, SpreadMost = 1.7f;
	float SlideApart(float DaRad, int FoeId, int OtherId);

	// ---- 4. bosses choose by distance ----
	enum class EBoss { None, Thornwarden };
	EBoss BossOf(const char* Name);
	constexpr float NearM = 3.5f, MiddleM = 6.f, FarM = 12.f;
	struct MoveList { EBlow B[3] = { EBlow::Strike, EBlow::Strike, EBlow::Strike }; int N = 0; };
	MoveList BossMovesAt(EBoss W, float DistM);
	float BossReach(EBoss W, EBlow B);
	constexpr float LaneHalfDeg = 18.f;      // the gale and the wave (35 before): the lane the mark shows
	struct BossPicker
	{
		float Used[static_cast<int>(EBlow::Count)] = {};
		float Clock = 0.f;
		EBlow Last = EBlow::Count;
		int Row = 0;
		float FarFor = 0.f, SinceRanged = 99.f;
		void Tick(float Dt, float DistM);
		// a blow for this distance: the one used longest ago, one time in three another; never a third time running unless it
		// stands alone in the list. Rolls in [0,1)
		bool Choose(EBoss W, float DistM, float Roll, float Roll2, EBlow& Out);
		// may a ranged blow start: Arin has been out of near reach for 0.8 s, and 2.5 s have passed since the last
		bool MayReachOut(float DistM) const;
		static constexpr float FarAfter = 0.8f, RangedEvery = 2.5f, OtherChance = 0.3f;
	};

	// ---- 5. no boss vanishes ----
	struct RushPath
	{
		static constexpr float MostMps = 9.f, ShortS = 0.9f, LandM = 2.6f;
		float R0 = 0.f, A0 = 0.f, R1 = LandM, A1 = 0.f, Seconds = ShortS; // round Arin: metres, degrees
		// from where he stands (metres and yaw from Arin) to a place 90-110 degrees off Arin's facing, the nearer side
		static RushPath From(float DistM, float YawDeg, float FacingDeg, float Roll);
		void At(float T, float& DistM, float& YawDeg) const;
	};
	constexpr float RushBlockedAfter = 0.4f, RushStunnedFor = 0.8f;

	// ---- 6. they read a habit ----
	enum class EAnswer { None, Guard, Roll };
	enum class EHabit { None, Guards, Rolls, Runs, SameString };
	struct HabitBook
	{
		static constexpr int Window = 12, On = 10, Off = 7;
		static constexpr float QuietStart = 10.f, SleepAfterTwo = 20.f, AnswerWindow = 0.6f;
		EAnswer Ring[Window] = {};
		int Count = 0, Head = 0;
		EHabit Now = EHabit::None;   // guards or rolls
		bool bRuns = false, bSame = false;
		float FightS = 0.f, SinceAnswer = 99.f, SleepLeft = 0.f, AwayFor[7] = {};
		int Beaten = 0;
		EHabit LastAnswered = EHabit::None;
		int Strings[4] = { -1, -1, -1, -1 };
		void Reset() { *this = HabitBook(); }
		// what Arin did about a blow that has just come to land
		void Note(EAnswer A);
		// a string's first three moves as one number (light 1, heavy 2: 111, 112 ...)
		void NoteString(int First3);
		// NearestM: the nearest foe
		void Tick(float Dt, float NearestM);
		// the habit one foe may answer now (None: nobody does); bAllowed: not Chapter I, not the practice, help step under 3
		EHabit Ready(EMode M, bool bAllowed) const;
		void Answered(EHabit H);
		void AnswerBeaten() { if (++Beaten >= 2) { Beaten = 0; SleepLeft = SleepAfterTwo; } }
		void AnswerLanded() { Beaten = 0; }
		static float AnswerEvery(EMode M) { return Pick(M, 10.f, 6.f, 4.f); }
	};
	constexpr float HeldBlow = 0.35f, CutOffAhead = 1.f, GuardUpEarly = 0.3f, SmashOpen = 1.4f, GuardBreakOpen = 1.2f;
	constexpr float SmashDamage = 16.f, SmashReachM = 2.4f;
	const char* HabitLine(EHabit H);

	// ---- 7. each kind moves its own way ----
	// before the mode's multiplier and the 5.4 m/s cap (Difficulty::ChaseMps puts both on)
	float GaitMps(EFoe F, float DistM);
	float AttackFrom(EFoe F, EBlow B);       // metres
	float TurnDegS(EFoe F);                  // his turn while he chases (258 for all)
	// a shooter's place by a living shield: behind the bearer's shoulder, so that its line to Arin passes BesideShieldM from
	// him (a bolt ends on whoever stands within BoltHalfM of it), and only where a shooter still wants to stand
	constexpr float BesideShieldM = 1.15f, BoltHalfM = 0.75f, BoltClearM = 1.f, ShelterMostM = 12.5f, BowDownS = 0.4f; // (BowDownS: a friend walked into the line before it turned solid: the bow comes down, and up again so much later)
	struct Vec2 { float X = 0.f, Y = 0.f; };
	// those who wait share one arc of 40 degrees, and the slide above is not for them: their walk is the flank's own. In a
	// model with bodies (Tests/LGFoePoseTests.cpp) they rubbed shoulders half of the time they waited. Within KeepFromM each
	// steps away from the other. M/s, added to the walk by MindChase under lg.FoeSpread
	constexpr float KeepFromM = 1.4f, KeepMostMps = 2.4f, KeepBodyM = 0.9f; // (0.9: two capsules touch)
	Vec2 KeepApart(const Vec2& Me, const Vec2& Other);
	inline float ShelterLeastM(EFoe F) { return F == EFoe::Wickeye ? 8.f : 6.f; }
	bool ShelterAt(EFoe F, const Vec2& Arin, const Vec2& Shield, const Vec2& Me, Vec2& Out);
	// does P stand in the way of a bolt from A to B (0: no; else the side of the line it stands on, +1 left / -1 right)
	int InWay(const Vec2& A, const Vec2& B, const Vec2& P);
	// or will he, going on at V m/s, before the bolt is past him (the solid line's half second and its flight)
	int WillBeInWay(const Vec2& A, const Vec2& B, const Vec2& P, const Vec2& V);
	constexpr float BehindShieldM = 1.5f, GrabBurstS = 0.3f, GrabBurstMps = 7.f, BashBurstMps = 8.5f;

	// ---- 8. shooters aim ----
	constexpr float LobFlight = 0.9f, MostLead = 5.f, CutOffM = 2.5f, SightEvery = 0.2f, LobBlastM = 2.3f;
	// where the lob comes down: Arin's place, his speed (m/s), and the number of this lob (every third cuts him off)
	Vec2 LobAt(const Vec2& Arin, const Vec2& Speed, int Lob);
	inline bool IsCutOff(int Lob) { return Lob % 3 == 2; }
	// without a clear line to Arin: round and in, more in the longer it lasts, each way longer than the last, so that no rock
	// is too wide to get round. Shares of its walk (across him, towards him) after BlindS seconds without sight
	struct Step { float Across = 0.f, In = 0.f; };
	Step SeekStep(float BlindS, int Seed);
	constexpr float SeekMps = 3.f, SeekInAfter = 2.5f;

	// the marks on the ground (a boss's ring, arc or lane): what this frame has to do. Heights are traced when a mark is laid
	// and when it has moved far enough for the ground under it to differ; between, it only slides or only glows
	struct MarkPlace { float X = 0.f, Y = 0.f, Yaw = 0.f, SizeM = 0.f, ArcDeg = 180.f; bool bLine = false; };
	enum class EMarkWork { Glow, Slide, Trace };
	struct MarkState
	{
		static constexpr float SlideM = 0.02f, SlideDeg = 0.5f, TraceM = 0.5f, TraceDeg = 10.f;
		MarkPlace At, Traced;
		bool bUp = false;
		void Down() { bUp = false; }
		EMarkWork Need(const MarkPlace& P);
	};

	// ---- 9. their own blows hurt them ----
	constexpr float FriendStagger = 0.8f, FriendDamage = 20.f, FriendEvery = 3.f;
	bool HurtsFriends(EBlow B);
	bool FriendInBlow(EBlow B, float DistM, float OffDeg);
	inline float FriendHurt(float Health) { return Health <= 1.f ? 0.f : Health - 1.f < FriendDamage ? Health - 1.f : FriendDamage; }

	// ---- 10. choke the howl ----
	struct HowlChoke
	{
		static constexpr float ReachM = 2.5f, FrontDeg = 70.f;
		static constexpr int Need = 3;
		int Count = 0;
		bool Struck(bool bHeavy, float DistM, float OffDeg)
		{
			if (DistM > ReachM || OffDeg > FrontDeg || Count >= Need) return false;
			Count += bHeavy ? 2 : 1;
			return Count >= Need;
		}
	};
	constexpr const char* HowlLine = "Run in and strike the flame, or jump the wave";

	// ---- 11. quiet help after three deaths ----
	struct HelpStep { float Tells = 1.f, Rests = 1.f, FoeHealth = 1.f; bool bNoHabits = false; int FewerInGroup = 0, ExtraOrbs = 0; };
	HelpStep HelpFor(EMode M, int Deaths);
	// the deaths on each beat not yet passed. A defeat puts Arin back to the checkpoint, often a beat or more before the one
	// that beat him: the count stays until he has gone past the beat he died on
	struct HelpBook
	{
		static constexpr int Most = 6;
		struct Entry { int Chapter = 0, Beat = 0, Deaths = 0; };
		Entry E[Most];
		int N = 0;
		void Died(int Chapter, int Beat);
		bool Reached(int Chapter, int Beat); // true when something was passed (and so forgotten)
		int Deaths() const { int D = 0; for (int I = 0; I < N; ++I) D = E[I].Deaths > D ? E[I].Deaths : D; return D; }
	};
}
