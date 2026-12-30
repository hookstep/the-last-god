// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the shrine darshan, engine-free so Tests/run-tests.sh checks it. At the old shrine in Chapter One, once
// Veyr is down, Arin reaches the threshold, lays his blades before the shrine and kneels; the screen goes to black and
// the darshan film (Content/Movies/Darshan.mp4, staged as a loose file) plays full screen with no HUD; then the picture
// comes back with Arin at the ember, his blades in his hands again. Once per save (a new play of Chapter One, New Game
// or Chapter Select, plays it again). Hold a skip button (or the phone's skip corner) to skip it. A missing film, or one
// that does not open, skips the beat without a word. Never in a fight: not with a foe within NoFoeWithinM.
// Switch: lg.Darshan (1 on, 0 off). ULGDarshan (LGDarshanRuntime.h) is the Unreal side.
#pragma once

#include <string>

namespace LGCore
{
	namespace Darshan
	{
		// where the film is, under the project's Content folder (Android keeps the case, so this exact name everywhere)
		constexpr const char* MoviePath = "Movies/Darshan.mp4";
		// the threshold: Arin within this of the shrine's ember (JS metres)
		constexpr float ThresholdM = 7.f;
		// never with a foe this near
		constexpr float NoFoeWithinM = 30.f;
		// the stage's first seconds are Veyr's fall and the victory sting
		constexpr float SettleSeconds = 3.f;
		// the beat's own clock (real seconds)
		constexpr float OpenTimeout = 3.f;       // the film opened, or the beat is dropped (he only stood still)
		// 1.0.48: 2.2 s (was 1.3): the lens takes 0.7 s to come round to his side (ULGCameraRig::SetPranamShot), and the
		// kneeling man, his blades and the ember are then held as one picture for a second and a half before the fade
		constexpr float LaySeconds = 2.2f;       // he lays the blades down and kneels
		constexpr float PropsAt = 0.4f;          // the blades leave his hands for the floor
		// he kneels once the blades are on the floor, never before (he lays his weapons down before he kneels)
		constexpr float KneelAt = PropsAt;
		static_assert(KneelAt >= PropsAt && KneelAt < LaySeconds, "the kneel begins after the blades are laid, inside the laying");
		constexpr float FadeOutSeconds = 0.5f;   // to black
		constexpr float FadeInSeconds = 0.6f;    // back from black, at the ember, the blades in his hands
		constexpr float HoldToSkip = 0.8f;       // a skip button held this long
		constexpr float FirstFrameTimeout = 4.f; // playing, and no picture yet
		constexpr float StallTimeout = 4.f;      // the picture stopped while it should play
		constexpr float MaxFilmSeconds = 60.f;   // the film's own length is 35-50 s
		// where play goes on: JS (X, Z) 2 m in front of the ember (inside its 3.3 m reach), facing it
		constexpr double EmberSpotX = 0.0, EmberSpotZ = -31.0;

		// what the world looks like this frame
		struct FWorld
		{
			bool bSwitchOn = true;     // lg.Darshan
			bool bAtShrine = false;    // Chapter One, the stage after Veyr (ELGStage::Altar)
			float StageSeconds = 0.f;
			float EmberM = 1.0e9f;     // Arin to the ember, JS metres
			float NearestFoeM = 1.0e9f; // the nearest living foe, metres (1e9: none)
			bool bSeen = false;        // this save has seen it
			bool bTried = false;       // already tried at this stage (a missing film is not looked for every frame)
			bool bAutomated = false;   // a bot, the benchmark, the chaos run
			bool bBusy = false;        // a scene, a menu, the defeat, the finisher, the hammer's card, in the air, a blow
			bool bTouchedEmber = false; // E at the ember: the beat comes first, whatever the stage's clock says
			bool bCrashHeld = false;   // the film was begun in an earlier launch and never finished (HeldAfterCrash)
		};
		// whether the beat starts now
		bool Due(const FWorld& W);

		// the crash guard: the save marks the film attempted just before it starts (before the media player opens it)
		// and seen when the beat ends watched, skipped or stalled. In the launch that attempted it, a beat cut short
		// may begin again at the next stage. New Game and Chapter One begun again clear both flags
		inline bool HeldAfterCrash(bool bAttempted, bool bSeen, bool bAttemptedThisLaunch) { return bAttempted && !bSeen && !bAttemptedThisLaunch; }
		// an attempt written by a build before 1.0.48 (the save's AttemptVersion below AttemptVersionNow) is not held:
		// on OpenGL ES those builds showed the film black and ended it "failed" (0 frames), which left the save attempted and
		// never seen, so every later launch held it as if it had crashed. Such a save gets the film once more. The next attempt
		// writes AttemptVersionNow with the flag (MarkDarshanAttempted), so a film that does crash again is held as before
		constexpr int AttemptVersionNow = 1;
		inline bool AttemptedOnLoad(bool bAttempted, bool bSeen, int AttemptVersion) { return bAttempted && (bSeen || AttemptVersion >= AttemptVersionNow); }
		// E at the ember while he is busy (a blow recovering, in the air, the hammer's card): the darshan is still owed, so the
		// press waits for it (it begins the first calm frame) instead of ending the chapter
		bool WaitsForCalm(const FWorld& W);
		constexpr float EmberWaitSeconds = 1.5f;

		// Arin's line as he kneels, his short prayer, soft, once in the beat. The blades are on the
		// floor, the kneel begins, and the line begins on that same frame after it: the take's own 50 ms lead-in puts the
		// first word where the kneel's blend reaches the pose (his knee down). It is over before the film: the take ends
		// inside the fade to black, and the film's first bell is at its 0.0 (FilmAt into the laying). The words stand in
		// the lower third for SubtitleSeconds, gone inside the film's own black lead-in, long before the murti. The wind and
		// fire go DuckDb under his voice (the score is already going quiet: the laying silences it)
		namespace Line
		{
			// /Game/Audio/Voice/darshan_pranam
			constexpr const char* Voice = "darshan_pranam";
			constexpr float At = KneelAt;               // into the laying: the kneel's first frame
			constexpr float Seconds = 1.363f;           // the take (24 kHz mono, 16 bit)
			constexpr float WordsFrom = 0.06f, WordsTo = 1.11f; // the words inside the take
			constexpr float FilmAt = LaySeconds + FadeOutSeconds; // the film and its first bell, into the laying
			constexpr float FilmBlackSeconds = 1.f;    // the film opens on black (its first shot at 1.0 s)
			constexpr float SubtitleSeconds = 1.8f;
			constexpr float SubtitleY = 0.86f;          // the words' middle, as a fraction of the screen's height
			constexpr float DuckDb = -4.f;              // the wind and fire under his voice
			constexpr float DuckIn = 0.15f, DuckOut = 0.3f;
			// a frame that comes too late to fit the words before the film says nothing (never with a 0.1 s frame)
			constexpr float LatestAt = FilmAt - WordsTo - 0.1f;
			// the Devanagari face for the Hindi words (SIL OFL 1.1), under Content (Data is staged whole)
			constexpr const char* HindiFont = "Data/Fonts/Mukta-SemiBold.ttf";
			static_assert(At >= KneelAt && At >= PropsAt, "the line comes with the kneel, the blades already down");
			static_assert(At + WordsFrom < LaySeconds, "the first word before the fade to black begins");
			static_assert(At + Seconds <= FilmAt, "the take ends before the film's first bell");
			static_assert(LatestAt >= At + 0.1f && LatestAt + WordsTo < FilmAt, "a late frame still fits the words before the film");
			static_assert(At + SubtitleSeconds <= FilmAt + FilmBlackSeconds, "the words gone before the film's first picture");
			static_assert(SubtitleY > 2.f / 3.f && SubtitleY < 0.95f, "the lower third, clear of the screen's edge");
			static_assert(DuckDb < -1.f && DuckDb > -9.f, "a few dB: the beds stay heard");
			// the words: Devanagari for a Hindi device (when the face is in the build), else Latin letters
			const char* Text(bool bHindi);
			// the device's language is Hindi: "hi", "hi-IN", "hi_IN" (not "hil", not "en-IN")
			bool IsHindi(const std::string& Language);
			// the voice plays at Settings > Voice; at 0 it does not play (and nothing is ducked)
			bool Voiced(float VoiceLevel);
		}

		enum class EPhase { Idle, Opening, Laying, FadeOut, Film, FadeIn, Done };
		enum class EOutcome { None, Watched, Skipped, Missing, Failed, Stalled, Interrupted };
		const char* PhaseName(EPhase P);
		const char* OutcomeName(EOutcome O);
		// the save remembers it (a film that broke after it began counts: it is not forced on the player again)
		bool MarksSeen(EOutcome O);

		// what the film is doing this frame (the Unreal side reads its media player)
		struct FFilm
		{
			bool bOpened = false;   // the source is open
			bool bFailed = false;   // it failed to open, or the player reported an error
			bool bEnded = false;    // it reached its end
			bool bAdvancing = false; // its time moved this frame
			// a new video frame reached the texture the screen draws this frame. A picture is judged by this alone: a player
			// whose clock runs with no frame (sound over black) has no picture
			bool bFrame = false;
			bool bHeld = false;     // paused on purpose: a menu, the world paused, the app in the background
			bool bFoeNear = false;  // a foe came within NoFoeWithinM (only before the film: then the beat stands down)
		};

		// the beat's steps; the Unreal side does what each phase asks (lay the blades, fade, play, put him at the ember)
		struct FBeat
		{
			EPhase Phase = EPhase::Idle;
			EOutcome Outcome = EOutcome::None;
			float T = 0.f;          // seconds in this phase (held time does not count)
			float FilmT = 0.f;      // seconds of picture
			float Waiting = 0.f;    // no first frame yet / stalled, seconds
			float HoldT = 0.f;      // the skip button held
			bool bHolding = false;
			bool bPicture = false;  // a first frame came
			float BlackFrom = 1.f;  // the black's level when FadeIn began (a skip before the film fades from where it was)
			// 1.0.46: seconds since his line began (held time does not count); -1: not said in this beat
			float LineT = -1.f;
			bool bLineBegan = false; // the line began on this step (the Unreal side starts the voice)
			float DuckFrom = 1.f;   // the beds' gain under the line when FadeIn began (they come back from there)

			// begin: bFileThere false (no film staged): Done at once, Missing, nothing changes on screen
			void Start(bool bFileThere);
			// the skip button down or up (a pause, a menu or the background lets go of it too: a release lost under them
			// never skips the film by itself afterwards)
			void Hold(bool bDown) { bHolding = bDown; if (!bDown) HoldT = 0.f; }
			// one frame (real seconds)
			void Step(float Dt, const FFilm& F);
			bool Active() const { return Phase != EPhase::Idle && Phase != EPhase::Done; }
			// his blades on the floor (from PropsAt in Laying until FadeIn begins)
			bool WeaponsLaid() const;
			// he kneels (from KneelAt in Laying until FadeIn begins): never while the blades are still in his hands
			bool Kneels() const;
			// he is held in the scene (no input, no HUD)
			bool Holds() const { return Active(); }
			// the black over the world, 0..1
			float Black() const;
			// the film drawn (and the world not drawn)
			bool ShowsFilm() const { return Phase == EPhase::Film; }
			// the media player should play (else pause)
			bool WantsPlay(const FFilm& F) const { return Phase == EPhase::Film && !F.bHeld; }
			// the skip hint's fill, 0..1
			float SkipFill() const { return HoldT / HoldToSkip; }
			// his line began on this step (once in a beat, on the kneel's frame: Line)
			bool LineBegan() const { return bLineBegan; }
			bool LineSaid() const { return LineT >= 0.f; }
			// its words on screen: SubtitleSeconds from the line, never on the way back, never once the film shows a picture
			bool ShowsLine() const;
			// the wind and fire beds' gain under his voice, 1 when no line (DuckDb under it, in and out by ramps)
			float LineDuck() const;
			void Finish(EOutcome O);
		};

		// a film of Aspect (width / height) fitted inside a ViewW x ViewH screen: whole, centred, never cropped; the rest is
		// black (pillars on a 20:9 or 21:9 phone, bars on a 4:3 tablet)
		struct FRect { float X = 0.f, Y = 0.f, W = 0.f, H = 0.f; };
		FRect Fit(float ViewW, float ViewH, float Aspect);

		// the blades laid flat on the floor by their bounds: the longest side along Arin's right, the thinnest up. Extent:
		// the mesh's half sizes (X, Y, Z). Long, Mid, Short: which local axis is which; MidSign: +1 or -1 so the three
		// make a right-handed frame (MidDir = MidSign * (Up x Right))
		struct FLay { int Long = 0, Mid = 1, Short = 2; int MidSign = 1; };
		FLay LayFlat(float ExtentX, float ExtentY, float ExtentZ);

		// the skip hint's words
		const char* SkipHint(bool bTouch);

		// the darshan's test loop, so a real phone reaches the shrine without 40 minutes of play the launch intent
		// com.google.intent.action.TEST_LOOP with scenario 1 starts a fresh Chapter One at the shrine after Veyr in a
		// save slot of its own (never the player's Part1 or Settings), lets the darshan play as a player sees it, then
		// ends the app with a one-line result. Nothing in the game's menus reaches it; a plain launch never starts it.
		// LGDarshanRuntime.cpp drives it (LGDarshanTestLoop)
		namespace TestLoop
		{
			constexpr const char* Action = "com.google.intent.action.TEST_LOOP";
			constexpr int DarshanScenario = 1;
			// the loop's own save slot (the bots' rule: never the player's Continue); removed when the loop ends
			constexpr const char* SaveSlot = "Part1TestLoop";
			constexpr const char* Checkpoint = "altar";
			// its clock (real seconds)
			constexpr float BootTimeout = 300.f;  // the first map in play (a phone's first launch compiles shaders first)
			constexpr float SettleSeconds = 2.f;  // in play this long, then the shrine is opened
			constexpr float OpenTimeout = 240.f;  // Chapter One's shrine in play after it was opened
			constexpr float NudgeAt = 12.f;       // no darshan yet at the shrine: Arin is put at the ember's spot
			constexpr float BeginTimeout = 30.f;  // no darshan at all
			constexpr float BeatTimeout = 150.f;  // the beat's own watchdogs end it first (MaxFilmSeconds)
			constexpr float LingerSeconds = 4.f;  // the picture back at the ember, then the loop ends

			// (scenario 1 ends 4 s after the film and never saw play go on): three scenarios that stay in play. 2: the
			// darshan as scenario 1, then PlaySeconds of play at the ember with the world drawn, the loop's slot kept.
			// 3: the next launch continues that slot as the title's Continue does: the shrine in play, the film must
			// not start again, PlaySeconds of play, then the slot is removed. 4: Chapter One as 1.0.49 ships it (the
			// mandir played in place of the film): a fresh game at the shrine, PlaySeconds of play. 2 and 3 turn the
			// mandir off for their launch (lg.Mandir 0) so the film is what they test
			constexpr int PlayScenario = 2;
			constexpr int RelaunchScenario = 3;
			constexpr int MandirScenario = 4;
			constexpr int LastScenario = 4;
			constexpr float PlaySeconds = 180.f;
			struct FPlan
			{
				const char* Name = "darshan";
				bool bFilm = true;       // the darshan must begin and end (else it must never begin)
				bool bContinue = false;  // opens the slot as it is (else a fresh Chapter One in it)
				bool bKeepSlot = false;  // the slot stays for the next scenario (else it is removed at the end)
				bool bMandirOff = false; // lg.Mandir 0 for this launch
				float Play = 0.f;        // seconds in play after the shrine (0: scenario 1's linger only)
			};
			FPlan PlanOf(int Scenario);

			// the scenario a launch asks for: 1 to LastScenario for the test-loop action, else 0 (a plain game)
			int ScenarioOf(const std::string& IntentAction, int Scenario);

			enum class EStep { Off, Boot, Opening, Waiting, Beat, Linger, Play, Done };
			enum class EAct { None, OpenShrine, Nudge, Finish };
			const char* StepName(EStep S);

			// what the game shows this frame
			struct FSeen
			{
				bool bInPlay = false;   // a map has begun play, its loading screen is down
				bool bShrine = false;   // Chapter One's stage after Veyr, in play (not the title's backdrop)
				bool bBeat = false;     // the darshan began (and may have ended since)
				bool bEnded = false;    // the darshan ended; Outcome says how
				bool bFilm = false;     // its film is on screen this frame
				bool bNewFrame = false; // a new video frame reached the film's texture this frame
				float FrameMs = 0.f;    // this frame's time
				std::string Outcome;    // LGCore::Darshan::OutcomeName of the ended beat
				// 1.0.46: Arin's line at the kneel, once it came: "voiced", "words_only" (Settings > Voice at 0) or "missing"
				// (the build has no take); empty before
				std::string Line;
			};

			struct FRun
			{
				EStep Step = EStep::Off;
				float T = 0.f, Total = 0.f, Settle = 0.f;
				bool bNudged = false;
				// the beat's outcome (watched, skipped, failed, stalled, ...) or the loop's own (boot_timeout, open_timeout,
				// no_darshan, beat_timeout)
				std::string Outcome;
				float BeganAt = -1.f;   // seconds into the loop
				// while the film was on screen: the game's frames and seconds, the slowest frame, the video frames shown
				int FilmFrames = 0, VideoFrames = 0;
				float FilmSeconds = 0.f, MaxFrameMs = 0.f;
				std::string Line = "none"; // Arin's line (FSeen::Line), "none" if the beat never reached it
				// 1.0.49: the scenario this run plays, and its time in play after the shrine (frames, the slowest one)
				int Scenario = DarshanScenario;
				float PlayT = 0.f, PlayMaxMs = 0.f;
				int PlayFrames = 0;
				void Start(int InScenario = DarshanScenario);
				EAct Tick(float Dt, const FSeen& S);
				bool Passed() const;    // the film watched to its end, frames on screen (and, 2-4, the time in play)
				float GameFps() const { return FilmSeconds > 0.f ? FilmFrames / FilmSeconds : 0.f; }
				float VideoFps() const { return FilmSeconds > 0.f ? VideoFrames / FilmSeconds : 0.f; }
				float PlayFps() const { return PlayT > 0.f ? PlayFrames / PlayT : 0.f; }
			};

			// the result: one JSON object (Profile, the active device profile, shows which tier and RHI rule the phone
			// took) (Error, the engine's own fatal message when the game is about to close itself; empty: none)
			std::string ResultJson(const FRun& R, const std::string& Device, const std::string& Rhi, int MediaBrir, const std::string& Profile = "", const std::string& Error = "");
		}
	}
}
