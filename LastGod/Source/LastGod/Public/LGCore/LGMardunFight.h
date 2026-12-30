// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#pragma once

// The Drowned King's fight as three phases that press Arin, a readable dive, and a prompted beatdown to end it. Engine-free:
// ALGEnemy (LGFoes.cpp, LGMardunRuntime.cpp) runs it, Tests/LGMardunFightTests.cpp checks it.
//
//   phase 1 (100-50%)  slam (red ring: get out of it, or jump its shockwave) and sweep (amber ring: block it as it lands to
//                      parry him), one blow at a time; the shackle-link glows every LinkEvery(1) s
//   phase 2 (50-25%)   he rages (a roar, two heartwood): quicker, two-blow strings, the ice wave; after a freeze breaks he
//                      dives and rises in front of Arin
//   phase 3 (25-10%)   three-blow strings, shorter wind-ups, the link glows more often
//   at FinishAt        he breaks: on his knee, the prompted beatdown (Finish) ends him
//
// The hook on the glowing link freezes him (LGBossStage::FreezeSeconds): blows take TakesFrozen, his own blows and his
// answer to a beating (the Burst) wait. He never flees: no repositions, dodges or vanishes (LGBossMoves profile).
//
// What keeps the fight fair:
//   his pace is his own (Windup, Recover, TimeDilation), with a gap after each attack and an opening after the slam
//   (OpenAfterSlam: his anchor stuck in the ice, blows take TakesOpen) and after a parry (ParryOpen)
//   distance is never safe (Pursuit): kept away, he strides, then leaps at Arin (a red ring where he lands), and between
//   leaps sends the wave down the ice at him; he starts a blow only with Arin in its reach (no swing at air)
//   his blows hurt less (SlamDamage...), the hook pays (a heartwood orb when a freeze breaks) and a fall in his second half
//   brings Arin back to him at half health (ResumeAt), not to a whole Drowned King again

#include <cmath>
#include <string>

namespace LGCore
{
	struct MardunFight
	{
		// ---- phases ----
		static constexpr float Phase2At = 0.50f, Phase3At = 0.25f, FinishAt = 0.10f;
		static int PhaseFor(float HealthFraction) { return HealthFraction > Phase2At ? 1 : HealthFraction > Phase3At ? 2 : 3; }

		// ---- the damage he takes (tuned by fights that a bot played) ----
		// (r2: open (the anchor stuck after his slam, a parry's stagger) a blow counts double; from behind him, rolled
		// through his legs, a little more)
		static constexpr float HealthScale = 1.8f;
		static constexpr float TakesNormal = 0.5f, TakesFire = 0.15f, TakesFrozen = 2.0f, TakesOpen = 1.0f, TakesBehind = 0.7f, BehindDeg = 110.f;
		static float Takes(bool bFrozen, bool bFire, bool bOpen = false, bool bBehind = false)
		{
			return bFrozen ? TakesFrozen : bFire ? TakesFire : bOpen ? TakesOpen : bBehind ? TakesBehind : TakesNormal;
		}

		// ---- the link: first glow FirstLinkAt s into the fight, then LinkEvery(phase) after the last one closed ----
		static constexpr float FirstLinkAt = 4.f, LinkOpenSeconds = 4.f;
		static float LinkEvery(int Phase) { return Phase <= 1 ? 9.f : Phase == 2 ? 8.f : 6.5f; }

		// ---- his blows ----
		// wind-ups by phase (the slam is the longest tell); a string's follow-up blows wind up StringWindup
		static constexpr float SlamWindup = 1.15f, SweepWindup = 0.95f, WaveWindup = 1.4f, StringWindup = 0.7f;
		static float WindupScale(int Phase) { return Phase <= 1 ? 1.f : Phase == 2 ? 0.9f : 0.85f; }
		// r2: his pace is his own, by the difficulty (0 Story, 1 Warrior, 2 Godslayer), never under MinWindup: a thumb on
		// glass sees a tell and answers it in about half a second
		static constexpr float MinWindup = 0.65f;
		static float DiffWindup(int Diff) { return Diff >= 2 ? 0.85f : Diff == 1 ? 0.93f : 1.f; }
		static float DiffRecover(int Diff) { return Diff >= 2 ? 0.8f : Diff == 1 ? 1.f : 1.2f; }
		static float Windup(float Base, int Phase, int Diff) { const float S = Base * WindupScale(Phase) * DiffWindup(Diff); return S < MinWindup ? MinWindup : S; }
		static float Recover(int Phase, int Diff) { return RecoverSeconds(Phase) * DiffRecover(Diff); }
		// everything he does a little quicker from his second phase (his clips, steps and timers; r1 ran 1.15 and 1.3)
		static float TimeDilation(int Phase) { return Phase <= 1 ? 1.f : 1.1f; }
		// how many blows the attack he starts now strings together (Nth attack of the fight, 0-based)
		static int StringFor(int Phase, int Attack) { return Phase <= 1 ? 1 : Phase == 2 ? (Attack % 2 ? 2 : 1) : (Attack % 3 == 2 ? 2 : 3); }
		// the first blow of an attack: phase 1 slam / sweep in turn; phase 2 and 3 a wave every third
		static const char* Opener(int Phase, int Attack) { return Phase >= 2 && Attack % 3 == 2 ? "wave" : Attack % 2 ? "sweep" : "slam"; }
		// a string's next blow: the sweep follows anything, the slam follows the sweep
		static const char* FollowUp(const std::string& Last) { return Last == "sweep" ? "slam" : "sweep"; }
		// between attacks: his recovery, shorter as he weakens (the press)
		static float RecoverSeconds(int Phase) { return Phase <= 1 ? 1.4f : Phase == 2 ? 1.2f : 1.0f; }

		// ---- r2: what his blows do to Arin (before the difficulty's scale and the chapter's caps) and where they reach. r1's
		// 22 / 20 / 15 at Warrior's 1.25 killed him with four blows. The slam and the sweep land on his front only ----
		// (before Warrior's 1.25 and Godslayer's 1.6 on every blow on Arin: expert-after-5 fell to grabs of 18 out of 100;
		// at 10-13 the average thumb fell three times, his grab and the burst after it a third of the blows: avg-after-3)
		static constexpr float SlamDamage = 10.f, SweepDamage = 8.f, WaveDamage = 3.f, LeapDamage = 10.f, GrabDamage = 8.f;
		static constexpr float SlamReachM = 4.6f, SlamArcDeg = 100.f, SlamLiftM = 0.5f;
		static constexpr float SweepReachM = 5.2f, SweepArcDeg = 70.f, SweepLiftM = 1.2f;
		static constexpr float WaveReachM = 9.f, WaveArcDeg = 35.f, WaveLiftM = 0.6f;
		// his wave asks for a step aside, no more: it winds up 1.4 s, takes 3, stays for its last WaveLockS on the line
		// he has drawn, and hits only the lane that is drawn, WaveHalfM either side of that line
		static constexpr float WaveHalfM = 1.5f, WaveLockS = 0.6f;
		static float ReachFor(const std::string& Move) { return Move == "slam" ? SlamReachM : Move == "sweep" ? SweepReachM : Move == "wave" ? WaveReachM : 0.f; }
		// he starts a blow only with Arin inside its reach (r1 swung the slam at a player 6 m off)
		static bool InReach(const std::string& Move, float DistM) { return DistM <= ReachFor(Move); }
		// how far beside the line he faces along (OffDeg: Arin off his facing, 0-180)
		static float AsideM(float DistM, float OffDeg) { return DistM * static_cast<float>(std::sin(OffDeg * 3.14159265f / 180.f)); }
		// a blow lands on Arin: in reach, on its side of him (OffDeg: Arin off his facing), not over it
		static bool Lands(const std::string& Move, float DistM, float OffDeg, float LiftM)
		{
			if (Move == "slam") return DistM < SlamReachM && OffDeg < SlamArcDeg && LiftM < SlamLiftM;
			if (Move == "sweep") return DistM < SweepReachM && OffDeg < SweepArcDeg && LiftM < SweepLiftM;
			if (Move == "wave") return DistM < WaveReachM && OffDeg < WaveArcDeg && AsideM(DistM, OffDeg) < WaveHalfM && LiftM < WaveLiftM;
			return false;
		}
		// the sweep can be parried (an amber ring); the slam, the wave, the leap and the burst cannot (a red one)
		static bool Parryable(const std::string& Move) { return Move == "sweep"; }

		// ---- r2: the openings. His slam buries the anchor in the ice: he stands stuck OpenAfterSlam(phase) s and takes
		// TakesOpen; a parried sweep reels him ParryOpen s the same way. A landing from his leap leaves LeapRecover s ----
		static float OpenAfterSlam(int Phase) { return Phase <= 1 ? 1.6f : Phase == 2 ? 1.3f : 1.1f; }
		static constexpr float ParryOpen = 1.6f, LeapRecover = 1.2f;

		// ---- r2: distance is never safe. Kept KiteM away for FarAfter s, he leaps at Arin (a red ring where he will land,
		// LeapTell s; LeapFromM-LeapToM away, at most every LeapEvery s); between leaps, Arin WaveFromM-WaveReachM off, the
		// wave runs down the ice at him (from half health: the wave is the move his rage adds); further than LeapToM he
		// charges. Never stands, never swings at air ----
		static constexpr float KiteM = 7.f, FarAfter = 0.8f, LeapFromM = 6.f, LeapToM = 18.f, LeapTell = 1.0f, WaveFromM = 5.f, WaveEvery = 5.f;
		static float LeapEvery(int Phase) { return Phase <= 1 ? 5.f : 4.f; }
		// where he aims the leap: Arin's run carried on for the seconds until he lands (cm/s in, cm out), never over
		// LeapLeadMaxM: the ring marks it, so reading it beats running
		static constexpr float LeapLeadMaxM = 8.f;
		struct Lead2 { float X, Y; };
		static Lead2 LeapLead(float VxCm, float VyCm, float Seconds)
		{
			float X = VxCm * Seconds, Y = VyCm * Seconds;
			const float L = static_cast<float>(std::sqrt(X * X + Y * Y)), Max = LeapLeadMaxM * 100.f;
			if (L > Max) { X *= Max / L; Y *= Max / L; }
			return { X, Y };
		}
		// his chase (m/s): a walk in reach, a stride further out, a charge beyond the leap's reach; quicker raging
		// (in reach 4 m/s, a hunter's stride he can keep on Arin with: Arin runs at 6)
		static float ChaseSpeed(float DistM, int Phase) { return (DistM > LeapToM ? 6.f : DistM > KiteM ? 5.f : 4.f) * (Phase <= 1 ? 1.f : 1.1f); }
		enum class EReach { None, Wave, Leap, Charge };
		struct Pursuit
		{
			float FarFor = 0.f, LeapReady = 3.f, WaveReady = 2.f;
			int Leaps = 0, Waves = 0;
			// one tick while he is free to act (chasing or standing): what he does about the distance
			EReach Tick(float Dt, float Now, float DistM, int Phase);
		};

		// ---- r2: the hook pays (a heartwood orb, 15 health, when a freeze breaks), his rage at half health drops two; a
		// fall in his second half brings Arin back to him at ResumeAt of his health, not to a whole Drowned King ----
		static constexpr int HeartwoodOnFreeze = 1, HeartwoodOnRage = 2;
		// (and wherever Arin fell, a little over where she left him: avg-after-6 brought him to 22% and to 14%, each fall put
		// him back to half, 210 s over three attempts; avg-after-8 left him at 52%, 72%, 52% and every fall gave him all of
		// it back, 304 s over four)
		static constexpr float ResumeAt = 0.5f, ResumeMargin = 0.15f;
		static float ResumeHealth(float LowestReached)
		{
			const float At = LowestReached + ResumeMargin;
			return At >= 1.f ? 1.f : LowestReached <= Phase2At && At > ResumeAt ? ResumeAt : At;
		}
		// ---- his last stand: the masher gate never passed r2's final tune. So: fallen LastStandFalls times, with
		// LastStandFoughtS s or more of fighting him in all and LastStandWound of his health or more taken off him, he
		// rises LastStandAt at most (5 points over the beatdown: 14 s of that thumb's blades, 21 if its Fury's fire,
		// which only makes steam, opens the stand) and his blows on Arin count LastStandBlows (in the 40 s before his
		// beatdown the never-hooking thumb lost 4.5 health a second of fight time, b9-nohook and b5-nohook: whole, it
		// lives 22 s; at 0.6, 37). Nothing changes before the second fall: a first attempt and the first retry are
		// r2's. The minute: two quick deaths do not buy it (standing still dies in under 30 s), and the average thumb's
		// line starts at 90 s (two lives of 27 and 29 s, b4-average's and avg-after-9's first, go on to the plain
		// retry). The wound: a runner who never struck finds him whole after any number of falls (the kite gate's 95%+)
		static constexpr int LastStandFalls = 2;
		static constexpr float LastStandFoughtS = 60.f, LastStandWound = 0.10f, LastStandAt = 0.15f, LastStandBlows = 0.6f;
		static bool LastStand(float LowestReached, int Falls, float FoughtS)
		{
			return Falls >= LastStandFalls && FoughtS >= LastStandFoughtS && LowestReached <= 1.f - LastStandWound;
		}
		static float ResumeHealth(float LowestReached, int Falls, float FoughtS)
		{
			const float At = ResumeHealth(LowestReached);
			return LastStand(LowestReached, Falls, FoughtS) && At > LastStandAt ? LastStandAt : At;
		}
		// what the fight remembers from one Drowned King to the next (one session, one map: LGMardunRuntime.cpp): how far down
		// he was brought, Arin's falls to him, the seconds fought (every attempt's fight_s together, the gate's own sum)
		struct Memory
		{
			float Lowest = 1.f, FoughtS = 0.f;
			int Falls = 0;
			// one frame of the fight
			void Fought(float Dt, float HealthFraction) { FoughtS += Dt; if (HealthFraction < Lowest) Lowest = HealthFraction; }
			// a new Drowned King stands up; bRemembered: the last one was fought on this map a short while ago and did not
			// die (a fall brought Arin back). The health he rises with (1: whole) and whether this is his last stand
			float Rises(bool bRemembered, bool& bLastStand)
			{
				bLastStand = false;
				if (!bRemembered) { Forget(); return 1.f; }
				++Falls;
				bLastStand = LastStand(Lowest, Falls, FoughtS);
				return ResumeHealth(Lowest, Falls, FoughtS);
			}
			// he died (or the memory went stale)
			void Forget() { *this = Memory(); }
		};

		// ---- the burst: his answer to a beating (four blows in a row while he is free), a ring of ice round him ----
		static constexpr float BurstTell = 0.75f, BurstReachM = 4.2f, BurstDamage = 8.f, BurstCooldown = 7.f, BurstLiftM = 0.6f;
		static bool BurstHits(float DistM, float ArinLiftM, bool bEvading) { return DistM <= BurstReachM && ArinLiftM < BurstLiftM && !bEvading; }

		// ---- the dive (phases 2 and 3, when a freeze breaks): sinks where he stands, gone, a ring of cracking ice marks
		// where he will come up in front of Arin, then he rises there into a slam. His capsule stays on the ice the whole
		// way (only the body sinks and rises), so the probe holds his feet to the floor outside the dive ----
		enum class EDive { None, Sink, Under, Mark, Rise, Done };
		static constexpr float DiveSink = 0.9f, DiveUnder = 0.4f, DiveMark = 0.9f, DiveRise = 0.6f, DiveDepthCm = 260.f, DiveAheadM = 3.2f, RiseFlatCm = 12.f;
		struct Dive
		{
			EDive Step = EDive::None;
			float T = 0.f;
			bool Active() const { return Step != EDive::None && Step != EDive::Done; }
			bool Hidden() const { return Step == EDive::Under || Step == EDive::Mark; }
			bool MarkUp() const { return Step == EDive::Mark || Step == EDive::Rise; }
			// how far under the ice the body is (cm), eased in and out
			float SinkCm() const;
			void Start() { Step = EDive::Sink; T = 0.f; }
			// moves on; returns the step it entered this tick (None if it stayed)
			EDive Tick(float Dt);
			float Total() const { return DiveSink + DiveUnder + DiveMark + DiveRise; }
		};

		// ---- the finisher: he breaks at FinishAt. Four blows, each its own prompt over him (TAP, SWIPE, HOLD, TAP), each
		// with Arin's own hammer blow; the prompt's window running out swings it anyway, weaker. Nothing waits on the
		// player: the last blow always lands and ends him ----
		enum class EPrompt { Tap, Swipe, Hold };
		struct Beat
		{
			EPrompt Prompt;
			const char* Word;   // the action, big over him
			const char* Line;   // under it
			const char* Clip;   // Arin's blow (H::Blows id; HammerSwing plays its own "<id>b" clip)
			float Len, HitAt;   // the blow as played (s)
			float Shake;        // the kick of a full blow (a weak one half)
		};
		static int Beats() { return 4; }
		static const Beat& BeatAt(int I);
		static constexpr float IntroSeconds = 0.9f, PromptWindow = 1.6f, HoldNeed = 0.35f, KillHold = 1.6f;
		// time while a prompt waits (slowed so it reads), the blows at full speed
		static constexpr float PromptTimeScale = 0.35f;
		static constexpr float WeakShare = 0.5f; // a blow nobody asked for: half the kick, half the stop
		enum class EStep { Off, Intro, Prompt, Blow, Kill, Done };
		enum class EEvent { None, Started, PromptShown, Swing, Hit, Killed, Ended };
		struct Finish
		{
			EStep Step = EStep::Off;
			int Ix = 0;                 // the beat (0-based)
			float T = 0.f, Held = 0.f;
			bool bDown = false, bWeak = false, bStruck = false, bAuto = false;
			int Shown = 0, Landed = 0, Weak = 0;
			float AutoAfter = 0.45f;    // a bot's thumb: passes each prompt this long after it shows
			int AutoMiss = -1;          // QA: the bot lets this beat's window run out (the miss shows its weaker blow)
			bool Active() const { return Step != EStep::Off && Step != EStep::Done; }
			bool PromptUp() const { return Step == EStep::Prompt; }
			const Beat& Current() const { return BeatAt(Ix < Beats() ? Ix : Beats() - 1); }
			float Left() const { return Step == EStep::Prompt ? 1.f - (T / PromptWindow > 1.f ? 1.f : T / PromptWindow) : 0.f; }
			float Fill() const { return Step == EStep::Prompt && Current().Prompt == EPrompt::Hold ? (Held >= HoldNeed ? 1.f : Held / HoldNeed) : -1.f; }
			float TimeScale() const { return Step == EStep::Prompt ? PromptTimeScale : 1.f; }
			EEvent Start(bool bAutoPass);
			// Real: real seconds (the window must not stretch with the slow motion)
			EEvent Tick(float Real);
			EEvent Press();
			EEvent Release();
			EEvent Swipe();
			void Abort() { Step = EStep::Done; bDown = false; }
		private:
			EEvent Pass(bool bAsked);
		};

		// ---- QA: the probe a bot fight reads (LGMardunRuntime.cpp logs it; Tools/mardun_gate.py gates it) ----
		struct Probe
		{
			float FightS = 0.f, NearS = 0.f, DiveS = 0.f, AirS = 0.f;
			int Attacks = 0, Frames = 0, GroundFrames = 0, OffFrames = 0, Dives = 0, Bursts = 0, Strings = 0, Hooks = 0;
			float MaxOffCm = 0.f, MaxBelowCm = 0.f; // feet off the floor on the ground (either way), feet under it anywhere but the dive
			std::string MaxOffWhat;
			int Shown = 0, Landed = 0, Weak = 0;
			bool bFinished = false;
			// r2: what reached Arin (blows that took health, the health they took), what he rolled or was out of reach of,
			// attacks started with Arin out of their reach (none), the openings he gave, his leaps and waves, the seconds
			// he stood while Arin was KiteM+ away (none), and his health when the attempt ended
			int ArinHits = 0, Dodged = 0, Whiffs = 0, AirSwings = 0, Openings = 0, Parries = 0, Leaps = 0, Waves = 0;
			float ArinDamage = 0.f, IdleFarS = 0.f, FarS = 0.f, HpLeftPct = 100.f, IdleRunS = 0.f;
			// a frame of his with Arin KiteM+ away: standing (not moving, no move of his own) counts once it has lasted
			// IdleGraceS (the few frames a stop and a start take are not standing) 1.0.49 (he waited in his arena and
			// the kite gate read 29.6 s "stood while Arin ran"): the standing counts only once Arin has come within
			// MeetM of him in this attempt. Kiting is running from him; walking back to a fight is not
			bool bMet = false;
			static constexpr float MeetM = 12.f;
			void Seen(float DistM) { if (DistM < MeetM) bMet = true; }
			void Far(float Dt, bool bStanding) { FarS += Dt; IdleRunS = bStanding && bMet ? IdleRunS + Dt : 0.f; if (IdleRunS > IdleGraceS) IdleFarS += Dt; }
			static constexpr float IdleGraceS = 0.3f;
			// r2: blade and fire blows that landed before his first hook, and when the hook
			// hint first showed (s into the fight; -1 never)
			int BladeHits = 0;
			float HintS = -1.f;
			// the beatdown: how far (cm, on the ground plane) Arin stands from his stand mark in front of him as the first prompt
			// shows (-1: no prompt shown). Short of it, the four blows play out metres from him while the lens frames the pair
			float StandGapCm = -1.f;
			// the fighting of the attempts before this one (Memory::FoughtS as he rose): a fall brings Arin
			// back to a wounded king, so the verdict's time is all of it, as Tools/mardun_gate.py sums it
			float EarlierS = 0.f;
			double CostS = 0.0; // the probe's own game-thread time (s), for the frame budget
			// one frame: Dt, his distance to Arin (m), whether that is in his reach, the feet's height over the floor (cm,
			// below it negative; bNoFloor: none found under him), whether he is in the dive / in the air (a launch, a leap)
			void Frame(float Dt, float DistM, bool bNear, float FeetOverFloorCm, bool bNoFloor, bool bDive, bool bAir, const std::string& What);
			// the frames of a leap (the smash, the reposition) on which his movement walks on no
			// floor: the engine's stuck landing of his capsule on an edge, which lg.BossLand keeps inside the leap until he is
			// down (LGCore/LGBossLand.h). Frame counts them with the air, as every leap frame; they are counted here too, with
			// the highest of them over the floor, so a run shows how many there were (leap_wedge_frames, leap_wedge_max_cm:
			// Tools/mardun_gate.py reports them and never fails on them)
			int WedgeFrames = 0;
			float WedgeMaxCm = 0.f;
			void Wedge(float FeetOverFloorCm, bool bNoFloor)
			{
				++WedgeFrames;
				if (!bNoFloor && std::fabs(FeetOverFloorCm) > WedgeMaxCm) WedgeMaxCm = std::fabs(FeetOverFloorCm);
			}
			float NearPct() const { return FightS > 0.f ? 100.f * NearS / FightS : 0.f; }
			float AttacksPerMin() const { return FightS > 0.f ? 60.f * Attacks / FightS : 0.f; }
		};
		static constexpr float FeetTolCm = 15.f;
		static constexpr float NearM = 6.f; // "within reach": his slam reaches 4.6 m from his centre, Arin's bot fights at 3.2
		static constexpr float StandGapMaxCm = 60.f; // Arin on his beatdown stand mark at the first prompt, within this
		static std::string Summary(const std::string& Boss, const Probe& P);
		// the gate for one fight (empty when it passes): 45-130 s for a skilled bot (EarlierS counted in), near 60%+, 8+ attacks a minute, feet
		// within FeetTolCm outside the dive, the finisher shown and ended, Arin within StandGapMaxCm of his stand mark at its
		// first prompt
		static std::string Verdict(const Probe& P, float MinS = 45.f, float MaxS = 130.f);
		// r2, the kiting gate (a bot that keeps 9-12 m off and never strikes): the distance must not be safe and running must
		// not win: hit at least once each KiteHitEvery s, leapt at at least once each KiteLeapEvery s, never left standing
		// (IdleFarS) or swinging at air, his health untouched (KiteHpPct+)
		static constexpr float KiteHitEvery = 20.f, KiteLeapEvery = 15.f, KiteIdleS = 1.5f, KiteHpPct = 95.f, KiteMinS = 45.f;
		static std::string VerdictKite(const Probe& P);

		// ---- r2: teaching the hook. The link pulses while it can be hooked; the PULL button pulses and reads HOOK the first
		// HookPromptTimes times it glows with Arin in reach (HookReachM); a plain line tells him to hook it after HintBladeHits
		// blade blows or HintAfterS s without a hook (at once on a fire blow), again every HintEvery s, HintMax times; a hook
		// takes HookDamagePct of his health on the spot (the bar drops: the player sees it pays) and freezes him
		static constexpr int HookPromptTimes = 4, HintBladeHits = 6, HintMax = 3;
		static constexpr float HookReachM = 12.f, HintAfterS = 12.f, HintEvery = 25.f, HookDamagePct = 0.04f;
		static bool WantsHookHint(float FightS, int BladeHits, int Hooks, int HintsShown, float SinceHint, bool bFire)
		{
			if (Hooks > 0 || HintsShown >= HintMax) return false;
			if (HintsShown > 0) return SinceHint >= HintEvery;
			return bFire || BladeHits >= HintBladeHits || FightS >= HintAfterS;
		}
		static constexpr const char* HookHint = "Blades barely hurt him. When the chain in his chest glows blue, hook it · E";
		static constexpr const char* HookHintPlain = "When the chain in his chest glows blue, hook it · E"; // (no blow struck yet)
		static constexpr const char* SteamHint = "Steam! Fire does nothing to him. Hook the glowing chain in his chest · E";
		// the never-hooking gate: a bot that never hooks is told within NoHookHintS s
		static constexpr float NoHookHintS = 20.f;
		static std::string VerdictNoHook(const Probe& P);
	};
}
