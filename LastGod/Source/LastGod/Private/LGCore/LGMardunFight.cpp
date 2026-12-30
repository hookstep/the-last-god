// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGMardunFight.h"

#include "LGCore/LGHammer.h"

#include <cmath>
#include <cstdio>

namespace LGCore
{
	namespace
	{
		float Smooth(float X) { X = X < 0.f ? 0.f : X > 1.f ? 1.f : X; return X * X * (3.f - 2.f * X); }
	}

	// ---------------- the dive ----------------
	float MardunFight::Dive::SinkCm() const
	{
		switch (Step)
		{
		case EDive::Sink: return DiveDepthCm * Smooth(T / DiveSink);
		case EDive::Under:
		case EDive::Mark: return DiveDepthCm;
		case EDive::Rise: return DiveDepthCm * (1.f - Smooth(T / DiveRise));
		default: return 0.f;
		}
	}

	MardunFight::EDive MardunFight::Dive::Tick(float Dt)
	{
		if (!Active()) return EDive::None;
		T += Dt;
		const float Len = Step == EDive::Sink ? DiveSink : Step == EDive::Under ? DiveUnder : Step == EDive::Mark ? DiveMark : DiveRise;
		if (T < Len) return EDive::None;
		T -= Len;
		Step = Step == EDive::Sink ? EDive::Under : Step == EDive::Under ? EDive::Mark : Step == EDive::Mark ? EDive::Rise : EDive::Done;
		if (Step == EDive::Done) T = 0.f;
		return Step;
	}

	// ---------------- r2: the distance ----------------
	MardunFight::EReach MardunFight::Pursuit::Tick(float Dt, float Now, float DistM, int Phase)
	{
		FarFor = DistM >= KiteM ? FarFor + Dt : 0.f;
		// kept away: the leap, the red ring where he will land
		if (FarFor >= FarAfter && DistM >= LeapFromM && DistM <= LeapToM && Now >= LeapReady)
		{
			LeapReady = Now + LeapEvery(Phase);
			WaveReady = WaveReady > Now + 2.f ? WaveReady : Now + 2.f; // (not the wave on top of the landing)
			FarFor = 0.f;
			++Leaps;
			return EReach::Leap;
		}
		// between leaps, off his blows' reach but in the wave's: down the ice at him (the wave is his rage's: half health on)
		if (Phase >= 2 && DistM >= WaveFromM && DistM <= WaveReachM - 0.5f && Now >= WaveReady)
		{
			WaveReady = Now + WaveEvery;
			++Waves;
			return EReach::Wave;
		}
		return DistM > LeapToM ? EReach::Charge : EReach::None;
	}

	// ---------------- the finisher ----------------
	const MardunFight::Beat& MardunFight::BeatAt(int I)
	{
		// Arin's own hammer blows as the string plays them (H::Blows): the side swing, the backhand, the overhead, the slam
		auto Make = [](EPrompt P, const char* Word, const char* Line, const char* Clip, float Shake)
		{
			const Hammer::Blow* B = Hammer::Find(Clip);
			return Beat{ P, Word, Line, Clip, B ? B->Total : 0.8f, B ? B->HitAt : 0.4f, Shake };
		};
		static const Beat Table[4] = {
			Make(EPrompt::Tap, "BREAK", "Knock his guard aside", "HM1", 0.6f),
			Make(EPrompt::Swipe, "SWEEP", "Take him off his feet", "HM2", 0.7f),
			Make(EPrompt::Hold, "CRACK", "Into the shackle-link", "HM3", 0.9f),
			Make(EPrompt::Tap, "SHATTER", "End the Drowned King", "HMS", 1.2f),
		};
		return Table[I < 0 ? 0 : I > 3 ? 3 : I];
	}

	MardunFight::EEvent MardunFight::Finish::Start(bool bAutoPass)
	{
		Step = EStep::Intro;
		Ix = 0;
		T = Held = 0.f;
		bDown = bWeak = bStruck = false;
		bAuto = bAutoPass;
		Shown = Landed = Weak = 0;
		return EEvent::Started;
	}

	MardunFight::EEvent MardunFight::Finish::Pass(bool bAsked)
	{
		bWeak = !bAsked;
		if (bAsked) ++Landed; else ++Weak;
		Step = EStep::Blow;
		T = 0.f;
		Held = 0.f;
		bStruck = false;
		return EEvent::Swing;
	}

	MardunFight::EEvent MardunFight::Finish::Tick(float Real)
	{
		if (!Active()) return EEvent::None;
		T += Real;
		switch (Step)
		{
		case EStep::Intro:
			if (T < IntroSeconds) return EEvent::None;
			Step = EStep::Prompt;
			T = 0.f;
			++Shown;
			return EEvent::PromptShown;
		case EStep::Prompt:
			if (bDown && Current().Prompt == EPrompt::Hold) { Held += Real; if (Held >= HoldNeed) return Pass(true); }
			if (bAuto && Ix != AutoMiss && T >= AutoAfter) return Pass(true);
			// (the window ran out: the blow falls anyway, weaker; nothing waits on the player)
			if (T >= PromptWindow) return Pass(false);
			return EEvent::None;
		case EStep::Blow:
			if (!bStruck && T >= Current().HitAt)
			{
				bStruck = true;
				if (Ix + 1 >= Beats()) { Step = EStep::Kill; T = 0.f; return EEvent::Killed; }
				return EEvent::Hit;
			}
			if (T >= Current().Len)
			{
				++Ix;
				Step = EStep::Prompt;
				T = 0.f;
				Held = 0.f;
				++Shown;
				return EEvent::PromptShown;
			}
			return EEvent::None;
		case EStep::Kill:
			if (T < KillHold) return EEvent::None;
			Step = EStep::Done;
			return EEvent::Ended;
		default:
			return EEvent::None;
		}
	}

	MardunFight::EEvent MardunFight::Finish::Press()
	{
		bDown = true;
		if (Step != EStep::Prompt || bAuto) return EEvent::None;
		if (Current().Prompt == EPrompt::Tap) return Pass(true);
		return EEvent::None; // (a hold fills in Tick; a swipe wants the drag or DODGE)
	}

	MardunFight::EEvent MardunFight::Finish::Release()
	{
		bDown = false;
		if (Step == EStep::Prompt && Current().Prompt == EPrompt::Hold) Held = 0.f; // (let go early: hold again)
		return EEvent::None;
	}

	MardunFight::EEvent MardunFight::Finish::Swipe()
	{
		if (Step != EStep::Prompt || bAuto) return EEvent::None;
		if (Current().Prompt == EPrompt::Swipe) return Pass(true);
		return EEvent::None;
	}

	// ---------------- QA ----------------
	void MardunFight::Probe::Frame(float Dt, float DistM, bool bNear, float FeetOverFloorCm, bool bNoFloor, bool bDive, bool bAir, const std::string& What)
	{
		(void)DistM;
		FightS += Dt;
		if (bNear) NearS += Dt;
		++Frames;
		if (bDive) { DiveS += Dt; return; }
		if (bNoFloor) return;
		if (FeetOverFloorCm < 0.f && -FeetOverFloorCm > MaxBelowCm) MaxBelowCm = -FeetOverFloorCm;
		if (bAir) { AirS += Dt; return; }
		++GroundFrames;
		const float Off = std::fabs(FeetOverFloorCm);
		if (Off > FeetTolCm) ++OffFrames;
		if (Off > MaxOffCm) { MaxOffCm = Off; MaxOffWhat = What; }
	}

	std::string MardunFight::Summary(const std::string& Boss, const Probe& P)
	{
		// (leap_wedge_frames and leap_wedge_max_cm last, Probe::Wedge; the buffer holds the longest line)
		char B[1200];
		std::snprintf(B, sizeof(B), "MardunFight: %s summary fight_s=%.1f near_pct=%.1f attacks=%d apm=%.1f strings=%d bursts=%d dives=%d hooks=%d dive_s=%.1f air_s=%.1f frames=%d ground_frames=%d feet_max_off_cm=%.1f feet_max_below_cm=%.1f feet_off_frames=%d worst=%s prompts_shown=%d prompts_landed=%d prompts_weak=%d finished=%d"
			" arin_hits=%d arin_damage=%.0f dodged=%d whiffs=%d air_swings=%d openings=%d parries=%d leaps=%d waves=%d far_s=%.1f idle_far_s=%.1f hp_left_pct=%.1f blade_hits=%d hook_hint_s=%.1f stand_gap_cm=%.1f probe_us=%.1f"
			" leap_wedge_frames=%d leap_wedge_max_cm=%.1f",
			Boss.c_str(), P.FightS, P.NearPct(), P.Attacks, P.AttacksPerMin(), P.Strings, P.Bursts, P.Dives, P.Hooks, P.DiveS, P.AirS, P.Frames, P.GroundFrames, P.MaxOffCm, P.MaxBelowCm, P.OffFrames,
			P.MaxOffWhat.empty() ? "-" : P.MaxOffWhat.c_str(), P.Shown, P.Landed, P.Weak, P.bFinished ? 1 : 0,
			P.ArinHits, P.ArinDamage, P.Dodged, P.Whiffs, P.AirSwings, P.Openings, P.Parries, P.Leaps, P.Waves, P.FarS, P.IdleFarS, P.HpLeftPct, P.BladeHits, P.HintS, P.StandGapCm, P.Frames > 0 ? P.CostS / P.Frames * 1e6 : 0.0,
			P.WedgeFrames, P.WedgeMaxCm);
		return B;
	}

	std::string MardunFight::VerdictNoHook(const Probe& P)
	{
		char B[160];
		if (P.HintS < 0.f) { std::snprintf(B, sizeof(B), "no hook hint in %.0f s without a hook", P.FightS); return B; }
		if (P.HintS > NoHookHintS) { std::snprintf(B, sizeof(B), "the hook hint came %.0f s in (%.0f at most)", P.HintS, NoHookHintS); return B; }
		return std::string();
	}

	std::string MardunFight::Verdict(const Probe& P, float MinS, float MaxS)
	{
		std::string Why;
		auto Add = [&Why](const std::string& S) { Why += (Why.empty() ? "" : "; ") + S; };
		char B[160];
		// (over all the attempts, as the gate tool counts it: his last stand alone is 20 s)
		const float AllS = P.FightS + P.EarlierS;
		if (AllS < MinS || AllS > MaxS) { std::snprintf(B, sizeof(B), "the fight took %.0f s (%.0f-%.0f)", AllS, MinS, MaxS); Add(B); }
		if (P.NearPct() < 60.f) { std::snprintf(B, sizeof(B), "in reach %.0f%% of the fight (60%%+)", P.NearPct()); Add(B); }
		if (P.AttacksPerMin() < 8.f) { std::snprintf(B, sizeof(B), "%.1f attacks a minute (8+)", P.AttacksPerMin()); Add(B); }
		if (P.MaxOffCm > FeetTolCm || P.MaxBelowCm > FeetTolCm) { std::snprintf(B, sizeof(B), "feet %.0f cm off the floor, %.0f cm under it (%.0f cm at most)", P.MaxOffCm, P.MaxBelowCm, FeetTolCm); Add(B); }
		if (!P.bFinished) Add("no finisher");
		else if (P.Shown < Beats()) { std::snprintf(B, sizeof(B), "%d finisher prompts shown (%d)", P.Shown, Beats()); Add(B); }
		// (the beatdown's blows land with no reach check: Arin short of his mark swings at air while the lens frames the pair)
		if (P.Shown > 0 && P.StandGapCm < 0.f) Add("no stand gap measured at the first prompt");
		else if (P.Shown > 0 && P.StandGapCm > StandGapMaxCm) { std::snprintf(B, sizeof(B), "Arin %.0f cm off his stand mark at the first prompt (%.0f at most)", P.StandGapCm, StandGapMaxCm); Add(B); }
		if (P.AirSwings > 0) { std::snprintf(B, sizeof(B), "%d attacks started with Arin out of their reach (none)", P.AirSwings); Add(B); }
		return Why;
	}

	std::string MardunFight::VerdictKite(const Probe& P)
	{
		std::string Why;
		auto Add = [&Why](const std::string& S) { Why += (Why.empty() ? "" : "; ") + S; };
		char B[200];
		if (P.FightS < KiteMinS) { std::snprintf(B, sizeof(B), "kited only %.0f s (%.0f+)", P.FightS, KiteMinS); Add(B); return Why; }
		const int NeedHits = static_cast<int>(P.FightS / KiteHitEvery), NeedLeaps = static_cast<int>(P.FightS / KiteLeapEvery);
		if (P.ArinHits < NeedHits) { std::snprintf(B, sizeof(B), "running away was hit %d times in %.0f s (%d+): distance is safe", P.ArinHits, P.FightS, NeedHits); Add(B); }
		if (P.Leaps < NeedLeaps) { std::snprintf(B, sizeof(B), "%d leaps at the runner in %.0f s (%d+)", P.Leaps, P.FightS, NeedLeaps); Add(B); }
		if (P.IdleFarS > KiteIdleS) { std::snprintf(B, sizeof(B), "stood %.1f s with Arin %.0f m+ away (%.1f at most)", P.IdleFarS, KiteM, KiteIdleS); Add(B); }
		if (P.AirSwings > 0) { std::snprintf(B, sizeof(B), "%d swings at air", P.AirSwings); Add(B); }
		if (P.HpLeftPct < KiteHpPct || P.bFinished) { std::snprintf(B, sizeof(B), "running won: his health %.0f%% (%.0f%%+)", P.HpLeftPct, KiteHpPct); Add(B); }
		return Why;
	}
}
