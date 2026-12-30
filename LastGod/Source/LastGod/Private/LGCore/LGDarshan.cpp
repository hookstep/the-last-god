// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGDarshan.h"

#include <cctype>
#include <cmath>
#include <cstdio>

namespace LGCore
{
	namespace Darshan
	{
		bool Due(const FWorld& W)
		{
			if (!W.bSwitchOn || !W.bAtShrine || W.bSeen || W.bCrashHeld || W.bTried || W.bAutomated || W.bBusy) return false;
			// (a foe within 30 m: never; at exactly 30 m it is still too near)
			if (W.NearestFoeM <= NoFoeWithinM) return false;
			if (W.bTouchedEmber) return true;
			return W.StageSeconds >= SettleSeconds && W.EmberM <= ThresholdM;
		}

		bool WaitsForCalm(const FWorld& W)
		{
			if (!W.bBusy || Due(W)) return false;
			FWorld Calm = W;
			Calm.bBusy = false;
			return Due(Calm);
		}

		const char* PhaseName(EPhase P)
		{
			switch (P)
			{
			case EPhase::Idle: return "idle";
			case EPhase::Opening: return "opening";
			case EPhase::Laying: return "laying";
			case EPhase::FadeOut: return "fade_out";
			case EPhase::Film: return "film";
			case EPhase::FadeIn: return "fade_in";
			case EPhase::Done: return "done";
			}
			return "?";
		}

		const char* OutcomeName(EOutcome O)
		{
			switch (O)
			{
			case EOutcome::None: return "none";
			case EOutcome::Watched: return "watched";
			case EOutcome::Skipped: return "skipped";
			case EOutcome::Missing: return "missing";
			case EOutcome::Failed: return "failed";
			case EOutcome::Stalled: return "stalled";
			case EOutcome::Interrupted: return "interrupted";
			}
			return "?";
		}

		bool MarksSeen(EOutcome O)
		{
			return O == EOutcome::Watched || O == EOutcome::Skipped || O == EOutcome::Stalled;
		}

		void FBeat::Start(bool bFileThere)
		{
			*this = FBeat();
			if (!bFileThere) { Phase = EPhase::Done; Outcome = EOutcome::Missing; return; }
			Phase = EPhase::Opening;
		}

		void FBeat::Finish(EOutcome O)
		{
			if (Outcome == EOutcome::None) Outcome = O;
			// (before the blades left his hands there is nothing to undo: done at once)
			if (Phase == EPhase::Opening || (Phase == EPhase::Laying && T < PropsAt)) { Phase = EPhase::Done; return; }
			BlackFrom = Black();
			DuckFrom = LineDuck();
			Phase = EPhase::FadeIn;
			T = 0.f;
		}

		bool FBeat::WeaponsLaid() const
		{
			return (Phase == EPhase::Laying && T >= PropsAt) || Phase == EPhase::FadeOut || Phase == EPhase::Film;
		}

		bool FBeat::Kneels() const
		{
			return (Phase == EPhase::Laying && T >= KneelAt) || Phase == EPhase::FadeOut || Phase == EPhase::Film;
		}

		float FBeat::Black() const
		{
			switch (Phase)
			{
			case EPhase::FadeOut: return T >= FadeOutSeconds ? 1.f : T / FadeOutSeconds;
			case EPhase::Film: return 1.f;
			case EPhase::FadeIn: { const float K = T >= FadeInSeconds ? 1.f : T / FadeInSeconds; return BlackFrom * (1.f - K); }
			default: return 0.f;
			}
		}

		bool FBeat::ShowsLine() const
		{
			if (LineT < 0.f || LineT >= Line::SubtitleSeconds) return false;
			if (Phase == EPhase::Laying || Phase == EPhase::FadeOut) return true;
			// (the film's clock starts with this phase or after it: under FilmBlackSeconds of this phase it is still black)
			return Phase == EPhase::Film && T < Line::FilmBlackSeconds;
		}

		float FBeat::LineDuck() const
		{
			if (LineT < 0.f || !Active()) return 1.f;
			const float Low = std::pow(10.f, Line::DuckDb / 20.f);
			// on the way back (a skip cut the voice): from where it was to none
			if (Phase == EPhase::FadeIn) return DuckFrom + (1.f - DuckFrom) * (T >= Line::DuckOut ? 1.f : T / Line::DuckOut);
			float K = 0.f;
			if (LineT < Line::DuckIn) K = LineT / Line::DuckIn;
			else if (LineT < Line::Seconds) K = 1.f;
			else if (LineT < Line::Seconds + Line::DuckOut) K = 1.f - (LineT - Line::Seconds) / Line::DuckOut;
			return 1.f + (Low - 1.f) * K;
		}

		namespace Line
		{
			const char* Text(bool bHindi)
			{
				return bHindi ? "\xE0\xA4\xAA\xE0\xA5\x8D\xE0\xA4\xB0\xE0\xA4\xA3\xE0\xA4\xBE\xE0\xA4\xAE \xE0\xA4\xAA\xE0\xA5\x8D\xE0\xA4\xB0\xE0\xA4\xAD\xE0\xA5\x81" : "Pranam, Prabhu";
			}

			bool IsHindi(const std::string& Language)
			{
				if (Language.size() < 2) return false;
				const char A = static_cast<char>(std::tolower(static_cast<unsigned char>(Language[0])));
				const char B = static_cast<char>(std::tolower(static_cast<unsigned char>(Language[1])));
				return A == 'h' && B == 'i' && (Language.size() == 2 || Language[2] == '-' || Language[2] == '_');
			}

			bool Voiced(float VoiceLevel)
			{
				return VoiceLevel > 0.001f;
			}
		}

		void FBeat::Step(float Dt, const FFilm& F)
		{
			bLineBegan = false;
			if (!Active() || Dt < 0.f) return;
			// held (a menu, the world paused, the app in the background): nothing moves, and the skip hold is let go (its release
			// may never come: the menu takes the key, the phone drops the finger)
			if (F.bHeld) { HoldT = 0.f; bHolding = false; return; }
			if (F.bFailed && Phase != EPhase::FadeIn)
			{
				Finish(bPicture ? EOutcome::Stalled : EOutcome::Failed);
				return;
			}
			// a skip held long enough (once the blades are down: before that the beat has not begun to be seen)
			if (bHolding && (Phase == EPhase::Laying || Phase == EPhase::FadeOut || Phase == EPhase::Film))
			{
				HoldT += Dt;
				if (HoldT >= HoldToSkip) { HoldT = 0.f; bHolding = false; Finish(EOutcome::Skipped); return; }
			}
			T += Dt;
			if (LineT >= 0.f) LineT += Dt;
			switch (Phase)
			{
			case EPhase::Opening:
				if (F.bFoeNear) { Finish(EOutcome::Interrupted); return; }
				if (F.bOpened) { Phase = EPhase::Laying; T = 0.f; }
				else if (T >= OpenTimeout) Finish(EOutcome::Failed);
				break;
			case EPhase::Laying:
				if (F.bFoeNear) { Finish(EOutcome::Interrupted); return; }
				// his line with the kneel (Kneels() from the same moment), once in the beat
				if (LineT < 0.f && T >= Line::At && T <= Line::LatestAt && Kneels()) { LineT = 0.f; bLineBegan = true; }
				if (T >= LaySeconds) { Phase = EPhase::FadeOut; T = 0.f; }
				break;
			case EPhase::FadeOut:
				if (F.bFoeNear) { Finish(EOutcome::Interrupted); return; }
				if (T >= FadeOutSeconds) { Phase = EPhase::Film; T = 0.f; Waiting = 0.f; }
				break;
			case EPhase::Film:
				// (an end with no frame ever shown was never watched: sound over black)
				if (F.bEnded) { Finish(bPicture ? EOutcome::Watched : EOutcome::Failed); return; }
				// a picture: frames reaching the screen's texture, not the player's clock (it runs with no frame too)
				if (F.bFrame) { bPicture = true; Waiting = 0.f; }
				else Waiting += Dt;
				if (bPicture && F.bAdvancing) FilmT += Dt;
				if (!bPicture && Waiting >= FirstFrameTimeout) { Finish(EOutcome::Failed); return; }
				if (bPicture && Waiting >= StallTimeout) { Finish(EOutcome::Stalled); return; }
				if (T >= MaxFilmSeconds) { Finish(EOutcome::Stalled); return; }
				break;
			case EPhase::FadeIn:
				if (T >= FadeInSeconds) Phase = EPhase::Done;
				break;
			default:
				break;
			}
		}

		FRect Fit(float ViewW, float ViewH, float Aspect)
		{
			FRect R;
			if (ViewW <= 0.f || ViewH <= 0.f || Aspect <= 0.f) return R;
			if (ViewW / ViewH > Aspect)
			{
				// wider than the film: pillars left and right
				R.H = ViewH;
				R.W = ViewH * Aspect;
			}
			else
			{
				// taller: bars above and below
				R.W = ViewW;
				R.H = ViewW / Aspect;
			}
			R.X = (ViewW - R.W) * 0.5f;
			R.Y = (ViewH - R.H) * 0.5f;
			return R;
		}

		FLay LayFlat(float ExtentX, float ExtentY, float ExtentZ)
		{
			const float E[3] = { ExtentX, ExtentY, ExtentZ };
			FLay L;
			L.Long = 0;
			for (int I = 1; I < 3; ++I) if (E[I] > E[L.Long]) L.Long = I;
			L.Short = L.Long == 2 ? 1 : 2;
			for (int I = 0; I < 3; ++I) if (I != L.Long && E[I] < E[L.Short]) L.Short = I;
			L.Mid = 3 - L.Long - L.Short;
			// (Long, Mid, Short) in the order X, Y, Z (or a rotation of it): Mid = Short x Long; else the opposite
			L.MidSign = L.Mid == (L.Long + 1) % 3 ? 1 : -1;
			return L;
		}

		const char* SkipHint(bool bTouch)
		{
			return bTouch ? "Hold here to skip" : "Hold Space / E to skip";
		}

		namespace TestLoop
		{
			FPlan PlanOf(int Scenario)
			{
				FPlan P;
				switch (Scenario)
				{
				case PlayScenario: P.Name = "darshan_play"; P.bKeepSlot = true; P.bMandirOff = true; P.Play = PlaySeconds; break;
				case RelaunchScenario: P.Name = "relaunch"; P.bFilm = false; P.bContinue = true; P.bMandirOff = true; P.Play = PlaySeconds; break;
				case MandirScenario: P.Name = "mandir_play"; P.bFilm = false; P.Play = PlaySeconds; break;
				default: break;
				}
				return P;
			}

			int ScenarioOf(const std::string& IntentAction, int Scenario)
			{
				return IntentAction == Action && Scenario >= DarshanScenario && Scenario <= LastScenario ? Scenario : 0;
			}

			const char* StepName(EStep S)
			{
				switch (S)
				{
				case EStep::Off: return "off";
				case EStep::Boot: return "boot";
				case EStep::Opening: return "opening";
				case EStep::Waiting: return "waiting";
				case EStep::Beat: return "beat";
				case EStep::Linger: return "linger";
				case EStep::Play: return "play";
				case EStep::Done: return "done";
				}
				return "?";
			}

			void FRun::Start(int InScenario)
			{
				*this = FRun();
				Scenario = InScenario >= DarshanScenario && InScenario <= LastScenario ? InScenario : DarshanScenario;
				Step = EStep::Boot;
			}

			EAct FRun::Tick(float Dt, const FSeen& S)
			{
				if (Step == EStep::Off || Step == EStep::Done || Dt < 0.f) return EAct::None;
				T += Dt;
				Total += Dt;
				if (!S.Line.empty()) Line = S.Line;
				auto Fail = [this](const char* Why) { Outcome = Why; Step = EStep::Done; return EAct::Finish; };
				const FPlan Plan = PlanOf(Scenario);
				// the darshan began (on its own at the threshold, or after the nudge): its frames are counted from here
				// (3 and 4 must never see it: a film that starts again after a relaunch, or with the mandir there, fails)
				if (S.bBeat && Step != EStep::Beat && Step != EStep::Linger && Step != EStep::Play && Step != EStep::Done)
				{
					if (!Plan.bFilm) { BeganAt = Total; return Fail("film_started"); }
					Step = EStep::Beat; T = 0.f; BeganAt = Total;
				}
				if (S.bBeat && !Plan.bFilm && Step == EStep::Play) { BeganAt = Total; return Fail("film_started"); }
				switch (Step)
				{
				case EStep::Boot:
					// (any first map: the title's backdrop on a phone; it only has to be in play, SettleSeconds on end, to open
					// the shrine from)
					if (!S.bInPlay) { Settle = 0.f; return Total >= BootTimeout ? Fail("boot_timeout") : EAct::None; }
					Settle += Dt;
					if (Settle < SettleSeconds) return EAct::None;
					Step = EStep::Opening;
					T = 0.f;
					return EAct::OpenShrine;
				case EStep::Opening:
					if (S.bShrine) { Step = EStep::Waiting; T = 0.f; return EAct::None; }
					return T >= OpenTimeout ? Fail("open_timeout") : EAct::None;
				case EStep::Waiting:
					if (!bNudged && T >= NudgeAt) { bNudged = true; return EAct::Nudge; }
					// (3 and 4: at the ember's spot with no film by the time one would have begun: play goes on)
					if (!Plan.bFilm && T >= BeginTimeout) { Step = EStep::Play; T = 0.f; return EAct::None; }
					return T >= BeginTimeout ? Fail("no_darshan") : EAct::None;
				case EStep::Beat:
					if (S.bFilm)
					{
						++FilmFrames;
						FilmSeconds += Dt;
						if (S.bNewFrame) ++VideoFrames;
						if (S.FrameMs > MaxFrameMs) MaxFrameMs = S.FrameMs;
					}
					if (S.bEnded) { Outcome = S.Outcome.empty() ? "none" : S.Outcome; Step = Plan.Play > 0.f ? EStep::Play : EStep::Linger; T = 0.f; return EAct::None; }
					return T >= BeatTimeout ? Fail("beat_timeout") : EAct::None;
				case EStep::Linger:
					if (T < LingerSeconds) return EAct::None;
					Step = EStep::Done;
					return EAct::Finish;
				case EStep::Play:
					// (the game's frames while a map is in play; a loading screen or the title is no play)
					if (S.bInPlay)
					{
						PlayT += Dt;
						++PlayFrames;
						if (S.FrameMs > PlayMaxMs) PlayMaxMs = S.FrameMs;
					}
					if (PlayT < Plan.Play) return T >= Plan.Play + OpenTimeout ? Fail("play_timeout") : EAct::None;
					if (!Plan.bFilm) Outcome = "played";
					Step = EStep::Done;
					return EAct::Finish;
				default:
					return EAct::None;
				}
			}

			bool FRun::Passed() const
			{
				const FPlan Plan = PlanOf(Scenario);
				const bool bPlayed = PlayT >= Plan.Play;
				if (!Plan.bFilm) return Outcome == "played" && bPlayed;
				return Outcome == "watched" && VideoFrames > 0 && bPlayed;
			}

			std::string ResultJson(const FRun& R, const std::string& Device, const std::string& Rhi, int MediaBrir, const std::string& Profile, const std::string& Error)
			{
				auto Quote = [](const std::string& S)
				{
					std::string Q = "\"";
					for (char C : S)
					{
						if (C == '"' || C == '\\') { Q += '\\'; Q += C; }
						else if (static_cast<unsigned char>(C) < 0x20) Q += ' ';
						else Q += C;
					}
					return Q + "\"";
				};
				auto Num = [](float V, int Places)
				{
					char B[32];
					std::snprintf(B, sizeof(B), "%.*f", Places, static_cast<double>(V));
					return std::string(B);
				};
				std::string J = "{\"scenario\":" + std::to_string(R.Scenario);
				J += ",\"name\":" + Quote(PlanOf(R.Scenario).Name);
				J += ",\"pass\":" + std::string(R.Passed() ? "true" : "false");
				J += ",\"outcome\":" + Quote(R.Outcome.empty() ? std::string("none") : R.Outcome);
				J += ",\"began_s\":" + Num(R.BeganAt, 1);
				J += ",\"film_s\":" + Num(R.FilmSeconds, 1);
				J += ",\"video_frames\":" + std::to_string(R.VideoFrames);
				J += ",\"video_fps\":" + Num(R.VideoFps(), 1);
				J += ",\"game_fps\":" + Num(R.GameFps(), 1);
				J += ",\"max_frame_ms\":" + Num(R.MaxFrameMs, 0);
				J += ",\"total_s\":" + Num(R.Total, 1);
				J += ",\"nudged\":" + std::string(R.bNudged ? "true" : "false");
				J += ",\"device\":" + Quote(Device);
				J += ",\"rhi\":" + Quote(Rhi);
				J += ",\"media_brir\":" + std::to_string(MediaBrir);
				J += ",\"line\":" + Quote(R.Line);
				J += ",\"profile\":" + Quote(Profile);
				// the time in play after the shrine (scenarios 2-4), and the engine's fatal message if it is closing
				J += ",\"play_s\":" + Num(R.PlayT, 1);
				J += ",\"play_fps\":" + Num(R.PlayFps(), 1);
				J += ",\"play_max_ms\":" + Num(R.PlayMaxMs, 0);
				if (!Error.empty()) J += ",\"error\":" + Quote(Error);
				return J + "}";
			}
		}
	}
}
