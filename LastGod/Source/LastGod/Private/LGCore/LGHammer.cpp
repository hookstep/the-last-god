// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGHammer.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <map>
#include <memory>

namespace LGCore
{
namespace Hammer
{
	const char* PromptWord(EPrompt P)
	{
		switch (P)
		{
		case EPrompt::Mash: return "RESIST";
		case EPrompt::Swipe: return "TWIST";
		case EPrompt::Hold: return "RIP";
		case EPrompt::Tap: return "STRIKE";
		}
		return "STRIKE";
	}

	const char* PromptInput(EPrompt P)
	{
		switch (P)
		{
		case EPrompt::Mash: return "TAP FAST";
		case EPrompt::Swipe: return "SWIPE";
		case EPrompt::Hold: return "HOLD";
		case EPrompt::Tap: return "TAP";
		}
		return "TAP";
	}

	const char* PromptLine(EPrompt P)
	{
		switch (P)
		{
		case EPrompt::Mash: return "Hold his hammer off";
		case EPrompt::Swipe: return "Twist the haft in his grip";
		case EPrompt::Hold: return "Rip it from his hands";
		case EPrompt::Tap: return "Bring it down on him";
		}
		return "";
	}

	// ---------------- the finisher ----------------
	std::vector<EPrompt> Finisher::Steps() const
	{
		if (StrikeAlone()) return { EPrompt::Tap };
		return { EPrompt::Mash, EPrompt::Swipe, EPrompt::Hold, EPrompt::Tap };
	}

	EPrompt Finisher::Current() const
	{
		const std::vector<EPrompt> S = Steps();
		return S[Step < 0 ? 0 : Step >= static_cast<int>(S.size()) ? static_cast<int>(S.size()) - 1 : Step];
	}

	float Finisher::Window() const
	{
		if (StrikeAlone()) return StrikeAloneWindow;
		// (v3: STRIKE's window is what is left of the rip's clip)
		if (bV3 && Current() == EPrompt::Tap) return V3TapWindow;
		float W = TapWindow;
		switch (Current())
		{
		case EPrompt::Mash: W = MashWindow; break;
		case EPrompt::Swipe: W = SwipeWindow; break;
		case EPrompt::Hold: W = HoldWindow; break;
		case EPrompt::Tap: W = TapWindow; break;
		}
		const int Widen = Fails < WidenMaxMisses ? Fails : WidenMaxMisses;
		return W * (1.f + WidenPerMiss * static_cast<float>(Widen));
	}

	const Blow* Finisher::PoundBlow() const
	{
		// (through PoundOrder, five blows on three clips; it clamped BlowIx to the three)
		return &Blows()[static_cast<size_t>(PoundClip(BlowIx))];
	}
	float Finisher::SwingLen() const { return PoundBlow()->Total; }
	float Finisher::SwingHitAt() const { return PoundHitAt(BlowIx); }

	float Finisher::Left() const
	{
		if (PoundWaits()) return T < PoundWindow ? 1.f - T / PoundWindow : 0.f;
		if (Phase == EPhase::Spin && bTapOpen) return T < V3RipSeconds ? 1.f - (T - V3TapAt) / V3TapWindow : 0.f;
		if (Phase != EPhase::Prompt) return 0.f;
		const float W = Window();
		return W > 0.f && T < W ? 1.f - T / W : 0.f;
	}

	float Finisher::Fill() const
	{
		if (Phase != EPhase::Prompt) return -1.f;
		if (Current() == EPrompt::Mash) return Mashes >= MashNeed ? 1.f : static_cast<float>(Mashes) / static_cast<float>(MashNeed);
		if (Current() == EPrompt::Hold) return HoldFill();
		return -1.f;
	}

	float Finisher::TimeScale() const
	{
		// v3: whole time, always (no accents: nothing in the scene slows or stops)
		if (bV3) return 1.f;
		switch (Phase)
		{
		case EPhase::Catch: return T < CatchAt ? 1.f - (1.f - PromptTimeScale) * (T / CatchAt) : PromptTimeScale;
		case EPhase::Beat: case EPhase::Prompt: return PromptTimeScale;
		case EPhase::Spin: return SpinTimeScale;
		default: return 1.f;
		}
	}

	int Finisher::Shot() const
	{
		switch (Phase)
		{
		case EPhase::Catch: case EPhase::Beat: case EPhase::Prompt: case EPhase::Spin: case EPhase::Pound: return 1;
		case EPhase::Won: return 2;
		default: return 0;
		}
	}

	bool Finisher::CanStart(int VeyrPhase, float HealthFraction, float DistM, bool bArinFree) const
	{
		return Phase == EPhase::Idle && !bWon && Cool <= 0.f && VeyrPhase >= 3 && HealthFraction > 0.f && HealthFraction <= TriggerFraction + 0.001f && DistM <= ArmRangeM && bArinFree;
	}

	EEvent Finisher::Start(bool bAutoPass)
	{
		if (Phase != EPhase::Idle || bWon) return EEvent::None;
		// always from the first beat: his slam, caught
		Phase = EPhase::Catch;
		Step = 0;
		Mashes = 0;
		T = Held = AutoMash = 0.f;
		bDown = bCaught = false;
		bRipStrike = bSwapped = bTapOpen = false;
		TapT = V3RipSeconds;
		BlowIx = PoundBlows = Landed = Weak = 0;
		bSwing = bLanded = bWeak = bPoundNext = bQueued = false;
		StumbleT = PoundT = 0.f;
		KnockT = -1.f;
		bAuto = bAutoPass;
		++Starts;
		return EEvent::Started;
	}

	bool Finisher::HammerWithArin() const
	{
		if (!bV3) return false;
		switch (Phase)
		{
		case EPhase::Spin: return T >= V3SwapAt;
		case EPhase::Prompt: return false; // (v3 has no STRIKE that waits: it is asked inside the rip)
		case EPhase::Won: case EPhase::Pound: return true;
		default: return false;
		}
	}

	EEvent Finisher::Pass()
	{
		// v3, the STRIKE alone: the hammer is still his; the rip plays first and the blow follows it (Tick: Spin -> Won)
		if (bV3 && StrikeAlone() && !bRipStrike)
		{
			bRipStrike = true;
			T = Held = AutoMash = 0.f;
			Mashes = 0;
			bDown = false;
			Phase = EPhase::Spin;
			return EEvent::StepPassed;
		}
		TapT = Phase == EPhase::Spin && bTapOpen ? T : V3RipSeconds;
		++Step;
		T = Held = AutoMash = 0.f;
		Mashes = 0;
		bDown = bTapOpen = false;
		if (Step >= static_cast<int>(Steps().size()))
		{
			// v3: the tap asks for the first blow of the beatdown; it falls once the hammer is up (Tick: Spin -> Pound)
			if (bV3) { bPoundNext = true; Phase = EPhase::Spin; T = TapT; return EEvent::StepPassed; }
			Phase = EPhase::Won;
			bWon = true;
			return EEvent::Won;
		}
		// RIP passed: the spin carries straight into STRIKE
		Phase = Current() == EPrompt::Tap && !StrikeAlone() ? EPhase::Spin : EPhase::Beat;
		return EEvent::StepPassed;
	}

	EEvent Finisher::ToPound()
	{
		StumbleT = T;
		PoundBlows = StrikeAlone() ? PoundBlowsAssist : PoundBlowsFull;
		BlowIx = Landed = Weak = 0;
		PoundT = 0.f;
		KnockT = -1.f;
		bPoundNext = bTapOpen = bQueued = false;
		Phase = EPhase::Pound;
		return Swing(false);
	}

	EEvent Finisher::Swing(bool bUnasked)
	{
		bSwing = true;
		bLanded = bQueued = false;
		bWeak = bUnasked;
		T = 0.f;
		return EEvent::BlowSwung;
	}

	EEvent Finisher::PoundTap()
	{
		// the prompt waits: the blow swings now
		if (!bSwing) return Swing(false);
		// a blow in the air: the tap asks for the next, which cuts this one short once it has landed (Tick). One
		// at most, and none past the last blow before the kill: that one plays out and the kill follows it unasked
		if (BlowIx + 1 < PoundBlows) bQueued = true;
		return EEvent::None;
	}

	EEvent Finisher::Fail()
	{
		++Fails;
		Phase = EPhase::Shoved;
		T = Held = AutoMash = 0.f;
		Mashes = 0;
		bDown = bTapOpen = false;
		bSwing = bLanded = bWeak = bPoundNext = bQueued = false;
		KnockT = -1.f;
		return EEvent::Failed;
	}

	EEvent Finisher::Tick(float Real, float Scene)
	{
		if (Real < 0.f) Real = 0.f;
		if (Scene < 0.f) Scene = 0.f;
		// (v2 and the prompts: real seconds; v3's beats: the bodies' clock)
		const float Dt = bV3 && Phase != EPhase::Prompt && Phase != EPhase::Idle && Phase != EPhase::Cooldown ? Scene : Real;
		switch (Phase)
		{
		case EPhase::Idle:
			Cool = Cool > Dt ? Cool - Dt : 0.f;
			return EEvent::None;
		case EPhase::Catch:
			T += Dt;
			if (!bCaught && T >= CatchAtT()) { bCaught = true; return EEvent::Caught; }
			if (T >= CatchLen()) { Phase = EPhase::Prompt; T = 0.f; Held = 0.f; return EEvent::PromptShown; }
			return EEvent::None;
		case EPhase::Beat:
			T += Dt;
			if (T >= BeatLen()) { Phase = EPhase::Prompt; T = 0.f; Held = 0.f; return EEvent::PromptShown; }
			return EEvent::None;
		case EPhase::Spin:
			T += Dt;
			if (bV3 && !bSwapped && T >= V3SwapAt) { bSwapped = true; return EEvent::Spun; }
			// (STRIKE was tapped; the first blow of the beatdown once the hammer is up)
			if (bPoundNext) { if (T >= V3PoundFrom) return ToPound(); return EEvent::None; }
			// v3: STRIKE asked while he stumbles; the bot taps it AutoAfter in (inside the window whatever the cvar says)
			if (bV3 && !bRipStrike && !bTapOpen && T >= V3TapAt && T < SpinLen()) { bTapOpen = true; return EEvent::PromptShown; }
			if (bTapOpen && bAuto && !AutoMisses() && T - V3TapAt >= (AutoAfter < V3TapWindow - 0.15f ? AutoAfter : V3TapWindow - 0.15f)) return Pass();
			if (T >= SpinLen())
			{
				// (v3, the STRIKE alone: the rip is done, the blow falls)
				// (one blow of the beatdown first, then the kill)
				if (bRipStrike) { Step = static_cast<int>(Steps().size()); return ToPound(); }
				// (v3: he has his feet again and no blow came: a miss, live)
				if (bV3) return Fail();
				Phase = EPhase::Prompt; T = 0.f; Held = 0.f; return EEvent::PromptShown;
			}
			return EEvent::None;
		case EPhase::Prompt:
			T += Dt;
			if (bAuto && !AutoMisses() && T >= AutoAfter)
			{
				// (the bot's thumb: RESIST tapped eight times a second, RIP held through, TWIST and STRIKE given at once)
				if (Current() == EPrompt::Mash)
				{
					AutoMash += Dt;
					if (AutoMash >= 0.125f) { AutoMash = 0.f; const EEvent E = Press(); if (E != EEvent::None) return E; }
				}
				else if (Current() == EPrompt::Hold) { bDown = true; Held += Dt; if (Held >= HoldNeed) return Pass(); }
				else return Pass();
				if (T >= Window()) return Fail();
				return EEvent::None;
			}
			if (Current() == EPrompt::Hold && bDown)
			{
				Held += Dt;
				if (Held >= HoldNeed) return Pass();
			}
			if (T >= Window()) return Fail();
			return EEvent::None;
		case EPhase::Pound:
			// (his knock runs on from the last landing, across a chained blow's start: KnockT)
			if (KnockT >= 0.f) KnockT += Scene;
			if (bSwing)
			{
				T += Scene;
				PoundT += Scene;
				if (!bLanded && T >= SwingHitAt()) { bLanded = true; ++Landed; if (bWeak) ++Weak; KnockT = T - SwingHitAt(); return EEvent::BlowLanded; }
				// the next blow asked for (by a tap in the air, or a bot's thumb as this one lands) starts
				// PoundChainAfter after the landing: this blow's recovery is cut, no ready stance between the two. The last
				// blow before the kill is never cut (nothing can be queued past it)
				if (bLanded && BlowIx + 1 < PoundBlows)
				{
					if (bAuto && !AutoMisses()) bQueued = true;
					if (bQueued && T >= SwingHitAt() + PoundChainAfter) { ++BlowIx; return Swing(false); }
				}
				if (T >= SwingLen())
				{
					++BlowIx;
					bSwing = false;
					T = 0.f;
					// the beatdown is done: the killing blow follows it, unasked (the spin and the throw)
					if (BlowIx >= PoundBlows) { TapT = StumbleT + PoundT; Phase = EPhase::Won; bWon = true; return EEvent::Won; }
					return EEvent::PromptShown;
				}
				return EEvent::None;
			}
			T += Real;
			PoundT += Scene;
			// (a bot's thumb asks in the air and so never waits here; inside the window in any case, whatever AutoAfter is)
			if (bAuto && !AutoMisses() && T >= (AutoAfter < PoundWindow - 0.15f ? AutoAfter : PoundWindow - 0.15f)) return Swing(false);
			// nobody asked: the blow falls anyway, weaker (never a miss, never a wait for good: PoundWindow)
			if (T >= PoundWindow) return Swing(true);
			return EEvent::None;
		case EPhase::Won:
			T += bV3 ? Dt * V3KillPace(T) : Dt;
			if (T >= WonLen()) { Phase = EPhase::Done; return EEvent::Finished; }
			return EEvent::None;
		case EPhase::Shoved:
			T += Dt;
			if (T >= ShoveSeconds) { Phase = EPhase::Cooldown; T = 0.f; }
			return EEvent::None;
		case EPhase::Cooldown:
			T += Dt;
			if (T >= RearmSeconds) { Phase = EPhase::Idle; T = 0.f; Cool = 0.f; return EEvent::Rearmed; }
			return EEvent::None;
		case EPhase::Done:
			return EEvent::None;
		}
		return EEvent::None;
	}

	EEvent Finisher::Press()
	{
		if (Phase == EPhase::Spin && bTapOpen) return Pass();
		if (Phase == EPhase::Pound) return PoundTap();
		if (Phase != EPhase::Prompt) return EEvent::None;
		bDown = true;
		switch (Current())
		{
		case EPrompt::Mash:
			++Mashes;
			return Mashes >= MashNeed ? Pass() : EEvent::Mashed;
		case EPrompt::Tap:
			return Pass();
		default:
			return EEvent::None;
		}
	}

	EEvent Finisher::Release()
	{
		bDown = false;
		// a RIP let go early keeps what it held (press again to go on): the window decides, never the release
		return EEvent::None;
	}

	EEvent Finisher::Swipe()
	{
		if (Phase == EPhase::Pound) return PoundTap();
		if (Phase != EPhase::Prompt) return EEvent::None;
		if (Current() == EPrompt::Swipe || (Current() == EPrompt::Tap && StrikeAlone())) return Pass();
		return EEvent::None;
	}

	void Finisher::Abort()
	{
		if (Phase == EPhase::Done || Phase == EPhase::Idle || Phase == EPhase::Cooldown) return;
		if (Phase == EPhase::Won) { Phase = EPhase::Done; return; }
		Phase = EPhase::Cooldown;
		T = Held = AutoMash = 0.f;
		Mashes = 0;
		bDown = bTapOpen = false;
		bSwing = bLanded = bWeak = bPoundNext = bQueued = false;
		KnockT = -1.f;
	}

	// ---------------- v3 ----------------
	int StruggleLevel(const Finisher& F)
	{
		if (F.Phase == EPhase::Prompt && F.Current() == EPrompt::Mash && !F.StrikeAlone())
		{
			const float Fill = F.Fill();
			return Fill < 0.3f ? 0 : Fill < 0.6f ? 1 : 2;
		}
		if (F.Phase == EPhase::Catch) return 0;
		if (F.Phase == EPhase::Prompt && F.StrikeAlone()) return 1;
		return 2;
	}

	Cue3 CueV3(const Finisher& F)
	{
		Cue3 C;
		static const char* ArinStrain[3] = { "FinA_StrL", "FinA_StrM", "FinA_StrH" };
		static const char* VeyrStrain[3] = { "FinV_StrL", "FinV_StrM", "FinV_StrH" };
		switch (F.Phase)
		{
		case EPhase::Catch: C = { "FinA_Catch", "FinV_Catch", false, EShot3::Catch }; break;
		case EPhase::Beat:
			if (F.Step >= 2) C = { "FinA_Twist", "FinV_Twist", false, EShot3::Twist };
			else C = { ArinStrain[2], VeyrStrain[2], true, EShot3::Struggle };
			break;
		case EPhase::Prompt:
		{
			if (F.StrikeAlone()) { C = { ArinStrain[1], VeyrStrain[1], true, EShot3::Struggle }; break; }
			switch (F.Current())
			{
			case EPrompt::Mash: { const int L = StruggleLevel(F); C = { ArinStrain[L], VeyrStrain[L], true, EShot3::Struggle }; break; }
			case EPrompt::Swipe: C = { ArinStrain[2], VeyrStrain[2], true, EShot3::Struggle }; break;
			case EPrompt::Hold: C = { "FinA_Tug", "FinV_Tug", true, EShot3::Tug }; break;
			case EPrompt::Tap: C = { "FinA_Ready", "FinV_Reel", true, EShot3::Ready }; break;
			}
			break;
		}
		case EPhase::Spin: C = { "FinA_Rip", "FinV_Rip", false, EShot3::Rip }; break;
		case EPhase::Pound:
		{
			// Arin: the hammer's own blow, or the ready loop while the next is asked for. Veyr: reeling throughout; each
			// blow that lands starts his reel again and knocks him back a step (V3VeyrBack), then he sways forward.
			// (Not his body's hit reactions: they are additive clips, and played whole they folded him flat: run b2)
			// (a chained blow's clip takes over from the last one's straight away, never through the ready loop)
			static const char* Swings[3] = { "HM1b", "HM2b", "HM3b" };
			if (F.bSwing) C = { Swings[PoundClip(F.BlowIx)], "FinV_Reel", false, EShot3::Pound };
			else C = { "FinA_Ready", "FinV_Reel", true, EShot3::Pound };
			break;
		}
		case EPhase::Won: C = { "FinA_Strike", "FinV_Thrown", false, EShot3::Kill }; break;
		default: break;
		}
		return C;
	}

	std::vector<std::string> V3Keys()
	{
		return { "FinA_Catch", "FinA_StrL", "FinA_StrM", "FinA_StrH", "FinA_Twist", "FinA_Tug", "FinA_Rip", "FinA_Ready", "FinA_Strike",
			"FinV_Catch", "FinV_StrL", "FinV_StrM", "FinV_StrH", "FinV_Twist", "FinV_Tug", "FinV_Rip", "FinV_Reel", "FinV_Thrown" };
	}

	float V3ClipSeconds(const std::string& Key)
	{
		// (the beatdown: the hammer's own blows at their own length; his hit reactions short)
		if (Key.size() == 4 && Key[0] == 'H' && Key[1] == 'M' && Key[3] == 'b') { if (const Blow* B = Find(Key.substr(0, 3))) return B->Total; }
		const std::string K = Key.size() > 5 ? Key.substr(5) : Key; // past "FinA_" / "FinV_"
		if (K == "Catch") return V3CatchSeconds;
		if (K == "StrL" || K == "StrM" || K == "StrH" || K == "Tug") return 1.f;
		if (K == "Twist") return V3TwistSeconds;
		if (K == "Rip") return V3RipSeconds;
		if (K == "Ready" || K == "Reel") return 1.2f;
		if (K == "Strike" || K == "Thrown") return V3WonClipSeconds;
		return 1.f;
	}

	float V3ClipRate(const std::string& Key)
	{
		if (Key.size() == 4 && Key[0] == 'H' && Key[1] == 'M' && Key[3] == 'b') { if (const Blow* B = Find(Key.substr(0, 3))) return B->Rate; }
		return 0.f;
	}

	namespace
	{
		float Sm(float X) { X = X < 0.f ? 0.f : X > 1.f ? 1.f : X; return X * X * (3.f - 2.f * X); }
		float Out2(float X) { X = X < 0.f ? 0.f : X > 1.f ? 1.f : X; return 1.f - (1.f - X) * (1.f - X); }
		// (real cm, as the clips were keyed: Tools/finisher's travel curves, mirrored here)
		constexpr float RipBack = 140.f, ThrowBack = 240.f, StrikeStep = 167.5f;
		// the beatdown: Arin closes on him as the first blow winds up (to about where the killing blow lands), and each
		// blow that lands drives the two of them a little further on together. (42 cm over the whole beatdown, as
		// three blows of 14 drove them; five of 14 would carry the pair 70 cm, further toward the scenery behind him)
		constexpr float PoundStep = 150.f, PoundDrive = 42.f / static_cast<float>(PoundBlowsFull);
		// and the knock itself: he is thrown back this far as a blow lands and sways forward again inside 0.4 s
		constexpr float PoundRecoil = 34.f, PoundRecoilSeconds = 0.4f;
	}

	float V3VeyrBack(const Finisher& F)
	{
		switch (F.Phase)
		{
		case EPhase::Spin: return RipBack * Out2((F.T - V3SwapAt) / 0.75f);
		case EPhase::Prompt: return F.Current() == EPrompt::Tap && !F.StrikeAlone() ? RipBack : 0.f;
		// (the stumble he was in when STRIKE was tapped runs on to its end under the blow: no step in his place)
		case EPhase::Pound:
		{
			// (on the time since the last landing, which runs on into a chained blow: on the swing's own clock the
			// knock fell to nothing the frame the next blow cut in, a 30 cm snap toward Arin)
			float Recoil = 0.f;
			if (F.KnockT >= 0.f)
			{
				const float X = F.KnockT / PoundRecoilSeconds;
				Recoil = X < 0.2f ? PoundRecoil * Out2(X / 0.2f) : PoundRecoil * (1.f - Sm((X - 0.2f) / 0.8f));
			}
			return RipBack * Out2((F.StumbleT + F.PoundT - V3SwapAt) / 0.75f) + PoundDrive * static_cast<float>(F.Landed) + Recoil;
		}
		case EPhase::Won: return RipBack * Out2((F.TapT + F.T - V3SwapAt) / 0.75f) + PoundDrive * static_cast<float>(F.Landed) + ThrowBack * Out2((F.T - V3KillAt) / 0.8f);
		default: return 0.f;
		}
	}

	float V3ArinFwd(const Finisher& F)
	{
		// (his leap into the blow: airborne while the actor travels, so no foot slides)
		const float Drive = PoundDrive * static_cast<float>(F.Landed);
		if (F.Phase == EPhase::Pound) return PoundStep * Sm(F.PoundT / 0.35f) + Drive;
		if (F.Phase != EPhase::Won) return 0.f;
		// (after a beatdown he is already close: the leap carries him the rest of the way, never back)
		const float From = F.PoundBlows > 0 ? PoundStep : 0.f;
		return From + Drive + (StrikeStep - From) * Sm((F.T - 0.16f) / 0.7f);
	}

	float V3BowWeight(const Finisher& F)
	{
		if (F.Phase == EPhase::Pound) return Sm(F.PoundT / 0.35f);
		if (F.Phase == EPhase::Won && F.PoundBlows > 0) return 1.f - Sm((F.T - V3KillAt) / 0.25f);
		return 0.f;
	}

	Shot3 V3ShotParams(EShot3 Shot, float T, float PairCm)
	{
		// yaw from the line Arin -> Veyr (negative: the lens on Arin's left, where the haft and both pairs of hands are
		// in the open), then cm: back from the pair's middle, along the line, up; the look point along and up; the FOV
		Shot3 S;
		(void)PairCm;
		switch (Shot)
		{
		case EShot3::Catch:    // wide and low as the slam rises over him, pushing in as it falls
			S = { -104.f, 900.f - 300.f * Sm(T / 1.3f), -30.f, 55.f, 20.f, 250.f - 80.f * Sm(T / 1.2f), 58.f }; break;
		case EShot3::Struggle: // the two-shot, pushing in on the strain
			S = { -100.f, 540.f - 90.f * Sm(T / 2.4f), -50.f, 85.f, -50.f, 130.f, 50.f }; break;
		case EShot3::Twist:    // round toward Arin's front as he wrenches it
			S = { -100.f + 22.f * Sm(T / 0.8f), 520.f, -50.f, 100.f, -50.f, 125.f, 50.f }; break;
		case EShot3::Tug:      // the drift goes on, slower
			S = { -78.f + 4.f * (T < 3.f ? T : 3.f), 540.f, -50.f, 110.f, -40.f, 125.f, 50.f }; break;
		case EShot3::Rip:      // in profile, pulling out wide as Veyr is thrown back and the hammer comes up
			S = { -92.f, 600.f + 130.f * Sm((T - 0.25f) / 0.5f), -20.f, 90.f, 0.f, 145.f + 40.f * Sm((T - 0.25f) / 0.5f), 56.f }; break;
		case EShot3::Ready:    // from behind his right shoulder and well out to the side: the hammer's broad face in his hands, the
			// giant spent beyond it (from straight behind him the head was edge-on, a thin pole over his shoulder: run f12)
			S = { -90.f, 380.f, -330.f, 120.f, -33.f, 150.f, 62.f }; break;
		case EShot3::Kill:     // the wide low shot: the leap, the blow, the fall; then a slow push toward where he lies
			S = { -97.f - 7.f * Sm((T - 1.5f) / 1.1f), 560.f + 140.f * Sm((T - 0.75f) / 0.6f) - 90.f * Sm((T - 1.5f) / 1.1f), 30.f, 45.f, 50.f + 50.f * Sm((T - 1.5f) / 1.1f), 200.f - 70.f * Sm((T - 0.9f) / 0.8f), 62.f }; break;
		case EShot3::Pound:    // in profile and near: the hammer's arc and where it meets him, both bodies whole
			S = { -94.f, 560.f - 50.f * Sm(T / 2.f), 20.f, 95.f, 30.f, 150.f, 54.f }; break;
		default: break;
		}
		return S;
	}

	float ClampToFloor(float Health, float MaxHealth, float Damage, int VeyrPhase, bool bWon)
	{
		if (bWon || VeyrPhase < 3 || Damage <= 0.f) return Damage;
		const float Floor = MaxHealth * TriggerFraction;
		const float Room = Health - Floor;
		return Room <= 0.f ? 0.f : (Damage < Room ? Damage : Room);
	}

	// ---------------- the weapon ----------------
	const std::vector<Blow>& Blows()
	{
		// heavy: each blow longer than the chains' (0.6 s), the slam the longest; the third and the slam break guards.
		// (as played: the keyed length and strike over the rate, SideSwingRate for HM1 and HM2, OverheadRate for HM3)
		static const std::vector<Blow> B = {
			{ "HM1", "HM1", 0.85f / SideSwingRate, 0.45f / SideSwingRate, 22.f, 2.6f, 130.f, 0.6f, false, false, SideSwingRate },
			{ "HM2", "HM2", 0.9f / SideSwingRate, 0.5f / SideSwingRate, 26.f, 2.6f, 130.f, 0.7f, false, false, SideSwingRate },
			{ "HM3", "HM3", 1.15f / OverheadRate, 0.65f / OverheadRate, 38.f, 2.8f, 150.f, 1.4f, true, false, OverheadRate },
			{ "HMS", "HMS", 1.3f, 0.75f, 52.f, 3.5f, 360.f, 1.8f, true, true, 1.f },
		};
		return B;
	}

	const Blow* Find(const std::string& Id)
	{
		for (const Blow& B : Blows()) if (Id == B.Id) return &B;
		return nullptr;
	}

	const Blow* Combo::Current() const
	{
		if (Step <= 0 || Step > 4) return nullptr;
		return &Blows()[static_cast<size_t>(Step - 1)];
	}

	EAct Combo::Light()
	{
		if (Step == 0)
		{
			// (inside the grace the string goes on where it was; else it starts again)
			Step = bString4 && Grace > 0.f && Next >= 2 && Next <= StringBlows ? Next : 1;
			Next = 0;
			Grace = 0.f;
			T = 0.f; bStruck = false; bQueued = false;
			return ActFor(Step);
		}
		if (Step >= 1 && Step < StringLen()) { bQueued = true; return EAct::None; }
		return EAct::None;
	}

	EAct Combo::HeavyUp()
	{
		if (!bCharging) return EAct::None;
		bCharging = false;
		if (Step != 0) return EAct::None;
		if (Charge >= ChargeNeed) { Step = 4; T = 0.f; bStruck = false; bQueued = false; Charge = 0.f; Next = 0; Grace = 0.f; return EAct::Slam; }
		Charge = 0.f;
		return Light();
	}

	EAct Combo::Tick(float Dt)
	{
		if (bCharging) Charge += Dt;
		const Blow* B = Current();
		if (!B)
		{
			// (between blows: the string's place is kept ComboGrace s, then it is over)
			if (Grace > 0.f && (Grace -= Dt) <= 0.f) { Grace = 0.f; Next = 0; }
			return EAct::None;
		}
		T += Dt;
		if (!bStruck && T >= B->HitAt) { bStruck = true; return EAct::Strike; }
		// the queued blow cuts this one's recovery ChainOpen after it strikes (it waited for the clip's end)
		if (bQueued && Step < StringLen() && bStruck && T >= ChainAt(*B)) { ++Step; T = 0.f; bStruck = false; bQueued = false; return ActFor(Step); }
		if (T >= B->Total)
		{
			// the string's next blow waits ComboGrace s (the slam ends it)
			Next = bString4 && Step < StringBlows ? Step + 1 : 0;
			Grace = Next ? ComboGrace : 0.f;
			Step = 0;
			T = 0.f;
			bQueued = bStruck = false;
		}
		return EAct::None;
	}

	// ---------------- the attack buffer and the carry ----------------
	EAct AttackBuffer::Serve(Combo& C, float Dt, float Life, const Gate& G)
	{
		if (!Has()) return EAct::None;
		if (G.bVoid || Age > Life) { Clear(); return EAct::None; }
		// (Age: how long before this tick it was pressed. A press made this frame is served at 0)
		if (G.bFree)
		{
			if (Press == EPress::Heavy)
			{
				// a tap (let go before he was free): the plain first blow a free tap is, or nothing with a string in the air
				if (bTap || !G.bHeavyHeld) { const bool bFirst = C.Step == 0; Clear(); return bFirst ? C.Light() : EAct::None; }
				// (the charge starts only between strings: a string still in the air keeps it waiting while it lives)
				if (C.Step == 0) { Clear(); C.HeavyDown(); return EAct::None; }
			}
			// LIGHT: the string's first blow, or the next one queued while a first or second blow is in the air (never a
			// restart); the third blow and the slam take no queue, so the press waits for the string's end while it lives
			else if (C.Step == 0 || (C.Step >= 1 && C.Step < C.StringLen() && !C.bQueued)) { Clear(); return C.Light(); }
		}
		Age += Dt;
		return EAct::None;
	}

	bool Carry::Rests(float Dt, bool bBusy, bool bStaggered, bool bFree, bool bResting)
	{
		if (bBusy) { bWasBusy = true; HoldLeft = HoldAfterBlow; return false; }
		if (bWasBusy) { bWasBusy = false; HoldLeft = HoldAfterBlow; }
		if (bStaggered) return bResting;
		if (!bFree) return false;
		HoldLeft = std::max(0.f, HoldLeft - Dt);
		return HoldLeft <= 0.f;
	}

	float GripEaseAt(float T)
	{
		const float U = std::min(1.f, std::max(0.f, T / GripEase));
		return U * U * (3.f - 2.f * U);
	}

	Vec3 Rotate(const Quat& Q, const Vec3& V)
	{
		// (Unreal's FQuat::RotateVector: V + W*TT + Q x TT, with TT = 2 Q x V)
		const Vec3 TT{ 2.0 * (Q.Y * V.Z - Q.Z * V.Y), 2.0 * (Q.Z * V.X - Q.X * V.Z), 2.0 * (Q.X * V.Y - Q.Y * V.X) };
		return Vec3{ V.X + Q.W * TT.X + (Q.Y * TT.Z - Q.Z * TT.Y), V.Y + Q.W * TT.Y + (Q.Z * TT.X - Q.X * TT.Z), V.Z + Q.W * TT.Z + (Q.X * TT.Y - Q.Y * TT.X) };
	}

	Quat Slerp(const Quat& A, const Quat& B, double T)
	{
		// (Unreal's FQuat::Slerp: the short way round, nearly parallel ends blended straight, then normalised)
		double Cos = A.X * B.X + A.Y * B.Y + A.Z * B.Z + A.W * B.W;
		const double Sign = Cos < 0.0 ? -1.0 : 1.0;
		Cos *= Sign;
		double S0 = 1.0 - T, S1 = T;
		if (Cos < 0.9999)
		{
			const double Omega = std::acos(Cos), Inv = 1.0 / std::sin(Omega);
			S0 = std::sin((1.0 - T) * Omega) * Inv;
			S1 = std::sin(T * Omega) * Inv;
		}
		S1 *= Sign;
		Quat Q{ S0 * A.X + S1 * B.X, S0 * A.Y + S1 * B.Y, S0 * A.Z + S1 * B.Z, S0 * A.W + S1 * B.W };
		const double N = std::sqrt(Q.X * Q.X + Q.Y * Q.Y + Q.Z * Q.Z + Q.W * Q.W);
		if (N > 1e-12) { Q.X /= N; Q.Y /= N; Q.Z /= N; Q.W /= N; }
		return Q;
	}

	Pose TurnAboutFist(const Pose& From, const Pose& To, const Vec3& Arm, double RotT, double PosT)
	{
		Pose P;
		P.Rot = Slerp(From.Rot, To.Rot, RotT);
		const Vec3 F0 = Rotate(From.Rot, Arm), F1 = Rotate(To.Rot, Arm), R = Rotate(P.Rot, Arm);
		auto Mix = [PosT](double A, double B) { return A + (B - A) * PosT; };
		const Vec3 Fist{ Mix(From.Pos.X + F0.X, To.Pos.X + F1.X), Mix(From.Pos.Y + F0.Y, To.Pos.Y + F1.Y), Mix(From.Pos.Z + F0.Z, To.Pos.Z + F1.Z) };
		P.Pos = Vec3{ Fist.X - R.X, Fist.Y - R.Y, Fist.Z - R.Z };
		return P;
	}

	Quat Mul(const Quat& A, const Quat& B)
	{
		return Quat{ A.W * B.X + A.X * B.W + A.Y * B.Z - A.Z * B.Y, A.W * B.Y - A.X * B.Z + A.Y * B.W + A.Z * B.X, A.W * B.Z + A.X * B.Y - A.Y * B.X + A.Z * B.W, A.W * B.W - A.X * B.X - A.Y * B.Y - A.Z * B.Z };
	}

	Quat AxisAngle(const Vec3& Axis, double Radians)
	{
		const double S = std::sin(Radians * 0.5);
		return Quat{ Axis.X * S, Axis.Y * S, Axis.Z * S, std::cos(Radians * 0.5) };
	}

	double TurnBetween(const Quat& A, const Quat& B)
	{
		const double D = std::fabs(A.X * B.X + A.Y * B.Y + A.Z * B.Z + A.W * B.W);
		return 2.0 * std::acos(std::min(1.0, D));
	}

	namespace
	{
		double Dot3(const Vec3& A, const Vec3& B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }
		Vec3 Cross3(const Vec3& A, const Vec3& B) { return Vec3{ A.Y * B.Z - A.Z * B.Y, A.Z * B.X - A.X * B.Z, A.X * B.Y - A.Y * B.X }; }
		Vec3 Unit3(const Vec3& V) { const double N = std::sqrt(Dot3(V, V)); return N > 1e-12 ? Vec3{ V.X / N, V.Y / N, V.Z / N } : Vec3{}; }
		Quat Conj(const Quat& Q) { return Quat{ -Q.X, -Q.Y, -Q.Z, Q.W }; }
		// the lowest the head comes along a swing of Haft about Axis by Angle (sampled finely: once a move)
		double LowestOn(const Vec3& Haft, const Vec3& Axis, double Angle, const Vec3& Up)
		{
			double Low = 2.0;
			for (int I = 0; I <= 96; ++I) Low = std::min(Low, Dot3(Rotate(AxisAngle(Axis, Angle * I / 96.0), Haft), Up));
			return Low;
		}
	}

	double HeadHeight(const Quat& Q, const Vec3& Up) { return Dot3(Rotate(Q, HaftHead()), Up); }

	ChestRoute PlanChestRoute(const Quat& From, const Quat& To, const Vec3& Up)
	{
		ChestRoute R;
		R.From = From;
		R.To = To;
		const Vec3 A = Unit3(Rotate(From, HaftHead())), B = Unit3(Rotate(To, HaftHead()));
		R.Haft = A;
		const Vec3 N = Cross3(A, B);
		const double Sin = std::sqrt(Dot3(N, N)), Cos = Dot3(A, B);
		if (Sin > 1e-9) R.Axis = Vec3{ N.X / Sin, N.Y / Sin, N.Z / Sin };
		else
		{
			// (in line or opposite: any axis across the haft; opposite, the one that swings the head up through the top)
			Vec3 K = Cross3(A, Up);
			if (Dot3(K, K) < 1e-12) K = Cross3(A, Vec3{ 1.0, 0.0, 0.0 });
			if (Dot3(K, K) < 1e-12) K = Cross3(A, Vec3{ 0.0, 1.0, 0.0 });
			R.Axis = Unit3(K);
		}
		const double Short = std::atan2(Sin, Cos), Long = Short - 2.0 * 3.14159265358979323846;
		const double LowShort = LowestOn(A, R.Axis, Short, Up), LowLong = LowestOn(A, R.Axis, Long, Up);
		R.bOver = LowLong > LowShort + 1e-3;
		R.Swing = R.bOver ? Long : Short;
		// the roll left once the haft is on the rest's line: about the rest's haft, the short way
		const Quat Swung = Mul(AxisAngle(R.Axis, R.Swing), From);
		Quat Left = Mul(To, Conj(Swung));
		if (Left.W < 0.0) Left = Quat{ -Left.X, -Left.Y, -Left.Z, -Left.W };
		const double SinHalf = Dot3(Vec3{ Left.X, Left.Y, Left.Z }, B);
		R.Twist = 2.0 * std::atan2(SinHalf, Left.W);
		// (the swing's axis is always across the haft, so the turn's rate is the two's root sum of squares: exact, and an
		// upper bound on any frame's turn. |Swing| + |Twist| overstated it by up to 1.41x, and moves ran 0.25 s)
		const double Turn = std::sqrt(R.Swing * R.Swing + R.Twist * R.Twist) * 180.0 / 3.14159265358979323846;
		R.Time = std::max(RestRise, float(EaseSteepest * Turn / (30.0 * MaxTurnStep)));
		return R;
	}

	Quat ChestTurnAt(const ChestRoute& R, double T)
	{
		// (rolled about its own line at the switch, then swung: the haft stays on the great circle)
		return Mul(AxisAngle(R.Axis, R.Swing * T), Mul(AxisAngle(R.Haft, R.Twist * T), R.From));
	}

	GripMove::Frame GripMove::Step(float Dt)
	{
		Frame F;
		if (bToRest)
		{
			if (bStarted) T += std::max(0.f, Dt);
			bStarted = true;
			const float U = std::min(1.f, std::max(0.f, T / Rise));
			F.Rot = U * U * (3.f - 2.f * U);
			// (r4: once turned, the haft slides from his fist onto the rest over RestSettle, the IK's last gap with it, and
			// is laid the frame after it got there, so laying it moves nothing; it was dropped there in one frame)
			F.bDone = bSlid;
			const float P = std::min(1.f, std::max(0.f, (T - Rise) / RestSettle));
			F.Pos = F.bDone ? 1.f : P * P * (3.f - 2.f * P);
			bSlid = P >= 1.f;
			return F;
		}
		else
		{
			F.Pos = F.Rot = GripEaseAt(T);
			F.bDone = F.Pos >= 1.f;
		}
		T += std::max(0.f, Dt);
		return F;
	}

	// ---------------- the shell ----------------
	int ShellDamage(const std::string& MoveId)
	{
		if (MoveId == "HM1" || MoveId == "HM2") return 1;
		if (MoveId == "HM3" || MoveId == "HMS") return 2;
		return 0;
	}

	EShellHit Shell::Hit(const std::string& MoveId)
	{
		if (Left <= 0) return EShellHit::Open;
		const int D = ShellDamage(MoveId);
		if (D <= 0) { ++Glances; return EShellHit::Glance; }
		Left = Left > D ? Left - D : 0;
		return Left == 0 ? EShellHit::Crack : EShellHit::Chip;
	}

	// ---------------- the data ----------------
	const Skin* WeaponData::FindSkin(const std::string& Id) const
	{
		for (const Skin& S : Skins) if (S.Id == Id) return &S;
		return Skins.empty() ? nullptr : &Skins.front();
	}

	namespace
	{
		struct JVal
		{
			enum EKind { Null, Bool, Num, Str, Arr, Obj } Kind = Null;
			bool B = false;
			double N = 0.0;
			std::string S;
			std::vector<JVal> A;
			std::map<std::string, JVal> O;
		};
		struct JReader
		{
			const std::string& Src;
			size_t P = 0;
			bool bBad = false;
			explicit JReader(const std::string& In) : Src(In) {}
			void Ws() { while (P < Src.size() && std::isspace(static_cast<unsigned char>(Src[P]))) ++P; }
			bool Eat(char C) { Ws(); if (P < Src.size() && Src[P] == C) { ++P; return true; } return false; }
			std::string Str()
			{
				std::string Out;
				if (!Eat('"')) { bBad = true; return Out; }
				while (P < Src.size() && Src[P] != '"')
				{
					if (Src[P] == '\\' && P + 1 < Src.size()) { ++P; const char E = Src[P]; Out += E == 'n' ? '\n' : E == 't' ? '\t' : E; ++P; continue; }
					Out += Src[P++];
				}
				if (P >= Src.size()) bBad = true; else ++P;
				return Out;
			}
			JVal Val(int Depth)
			{
				JVal V;
				Ws();
				if (Depth > 32 || P >= Src.size()) { bBad = true; return V; }
				const char C = Src[P];
				if (C == '{')
				{
					++P;
					V.Kind = JVal::Obj;
					if (Eat('}')) return V;
					do { Ws(); std::string K = Str(); if (!Eat(':')) { bBad = true; return V; } V.O[K] = Val(Depth + 1); if (bBad) return V; } while (Eat(','));
					if (!Eat('}')) bBad = true;
				}
				else if (C == '[')
				{
					++P;
					V.Kind = JVal::Arr;
					if (Eat(']')) return V;
					do { V.A.push_back(Val(Depth + 1)); if (bBad) return V; } while (Eat(','));
					if (!Eat(']')) bBad = true;
				}
				else if (C == '"') { V.Kind = JVal::Str; V.S = Str(); }
				else if (Src.compare(P, 4, "true") == 0) { V.Kind = JVal::Bool; V.B = true; P += 4; }
				else if (Src.compare(P, 5, "false") == 0) { V.Kind = JVal::Bool; P += 5; }
				else if (Src.compare(P, 4, "null") == 0) { P += 4; }
				else
				{
					char* End = nullptr;
					V.N = std::strtod(Src.c_str() + P, &End);
					if (End == Src.c_str() + P) { bBad = true; return V; }
					V.Kind = JVal::Num;
					P = static_cast<size_t>(End - Src.c_str());
				}
				return V;
			}
		};
		const JVal* Get(const JVal& O, const char* K) { auto It = O.O.find(K); return It == O.O.end() ? nullptr : &It->second; }
		std::string GetStr(const JVal& O, const char* K) { const JVal* V = Get(O, K); return V && V->Kind == JVal::Str ? V->S : std::string(); }
		void GetVec(const JVal& O, const char* K, float Out[3]) { const JVal* V = Get(O, K); if (V && V->Kind == JVal::Arr) for (size_t I = 0; I < 3 && I < V->A.size(); ++I) Out[I] = static_cast<float>(V->A[I].N); }
	}

	bool ParseWeapons(const std::string& Json, WeaponData& Out, std::string* Err)
	{
		JReader R(Json);
		const JVal Root = R.Val(0);
		if (R.bBad || Root.Kind != JVal::Obj) { if (Err) *Err = "not a JSON object"; return false; }
		const JVal* H = Get(Root, "hammer");
		if (!H || H->Kind != JVal::Obj) { if (Err) *Err = "no \"hammer\""; return false; }
		Out = WeaponData();
		Out.Mesh = GetStr(*H, "mesh");
		Out.Slot = GetStr(*H, "slot");
		Out.Bone = GetStr(*H, "bone");
		Out.Socket = GetStr(*H, "socket");
		if (const JVal* S = Get(*H, "scale"); S && S->Kind == JVal::Num) Out.Scale = static_cast<float>(S->N);
		GetVec(*H, "offset", Out.Offset);
		GetVec(*H, "rot", Out.Rot);
		if (const JVal* Sk = Get(*H, "skins"); Sk && Sk->Kind == JVal::Arr)
			for (const JVal& V : Sk->A)
			{
				if (V.Kind != JVal::Obj) continue;
				Skin S;
				S.Id = GetStr(V, "id");
				S.Name = GetStr(V, "name");
				S.Material = GetStr(V, "material");
				if (const JVal* P = Get(V, "paid"); P && P->Kind == JVal::Bool) S.bPaid = P->B;
				if (!S.Id.empty()) Out.Skins.push_back(S);
			}
		if (Out.Mesh.empty() || Out.Slot.empty() || Out.Socket.empty()) { if (Err) *Err = "the hammer needs mesh, slot and socket"; return false; }
		if (Out.Scale <= 0.f || Out.Scale > 2.f) { if (Err) *Err = "scale out of 0..2"; return false; }
		if (Out.Skins.empty()) { if (Err) *Err = "no skins (the default one is needed)"; return false; }
		return true;
	}
}
}
