// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// QA: the looks (LGLooks.h): pictures of named moments of a part, one run for the whole part. Here the plan of one
// stop (a beat, a stage of Chapter I or a named scene) and its pictures, free of the engine: Tests/LGLooksTests.cpp plays it.
#pragma once
#include <algorithm>
#include <string>
#include <vector>

namespace LGCore
{
namespace Looks
{
	// what a look's seconds count from
	enum class EClock
	{
		Scene,   // "sec": the scene's own clock, the one its keys and lines are written in; in a stop with no scene the play's
		Play,    // "play": since the beat is played, its scene over
		Line,    // "line" with "sec": since that voice id is said, on past its end
		Down     // "down": since the last foe of the beat fell, on into what comes after it
	};

	// a lens of the look's own stands this many frames before its picture (exposure and antialiasing settle on it), and Arin
	// stands this long at a place of the look's own (the arm swings in behind him, a prompt comes up)
	constexpr int LensFrames = 8;
	constexpr float PlaceSeconds = 1.2f;
	// given up: a scene that never came, a line nobody said, a stop that ran on this long past its last look
	constexpr float NoSceneSeconds = 6.f, LineWaitSeconds = 45.f, StopPastSeconds = 150.f;

	// A jump over a beat carries out what that beat leaves behind for those after it, each once, through the game's own
	// RunAction (ALGChapterDirector::TourPass); all the rest is over with its beat. (the scenery the drum yard hides was
	// not shown again after a jump, so twenty pictures of part 11 stood in a village without ground.) Of "unlock" the chains
	// last, of a scene's "people" those who stay. A word in no list is a new one nobody has judged: Tests/look_tour_test.py
	// reads every part's data and asks for it
	constexpr const char* Lasting[] = { "arena", "clearArena", "scenery", "sky", "dust", "home", "keep", "back", "look", "lock", "open", "place", "why", "wait", "saved", "drumbackGone", "gateSeal", "boats", "below", "calls",
		"stand", "weather", "rain", "through", "air", "cloth", "carry", "stones", "walk", "qessal", "pose" };
	constexpr const char* HalfLasting[] = { "unlock", "people" };
	constexpr const char* OverWithBeat[] = { "about", "after", "afterScene", "blendAfter", "faceAfter", "stow", "caption", "drake", "drowned", "drumback", "drumbackLeave", "dustFade", "end", "face", "fade", "focus", "from",
		"grow", "grows", "heal", "heard", "holdShots", "introSeconds", "lensLights", "lines", "mix", "music", "raise", "say", "seconds", "sequence", "snow", "spawn", "sub", "title", "toast", "travel", "walkIn",
		"alive", "at", "do", "faces", "guard", "hulls", "keepShots", "lights", "slip", "tremor", "waves", "wreckmaw", "choice", "firstHome" };

	// Where Arin stands as a beat of part 12 begins: the last place the beats before it brought him to. A beat jumped
	// to was shown with him where the one before it had left him. Of each beat the data's metres: the "place" of its
	// exit and of its enter, where its "until" is fulfilled (to reach, to use, to strike, the far end of a way), and
	// its checkpoint or retry mark
	struct FMark { bool bHas = false; double X = 0.0, Z = 0.0; };
	struct FStretch { FMark Enter, Until, Exit, Save; };
	inline FMark BeginsAt(const std::vector<FStretch>& Beats, int I)
	{
		const int N = static_cast<int>(Beats.size());
		for (int J = std::min(I, N); J >= 0; --J)
		{
			if (J > 0 && Beats[J - 1].Exit.bHas) return Beats[J - 1].Exit;
			if (J > 0 && Beats[J - 1].Until.bHas) return Beats[J - 1].Until;
			if (J < N && Beats[J].Save.bHas) return Beats[J].Save;
			if (J > 0 && Beats[J - 1].Enter.bHas) return Beats[J - 1].Enter;
		}
		return FMark();
	}

	// Is what a body's line met something a player sees it go through? Not a piece that is not drawn; not a box that stands in for
	// the shape of a hollow thing (who sits in a boat is inside the box, not in its planks); and not the ground a man kneels or
	// sits on: a joint lies up to KneelCm under it, and "gap" says how he stands. NormalUp: the surface's, 1 for a floor; UnderCm:
	// how far the line's lower end is under that surface (part 12: "goes through Cube" for everybody who knelt)
	constexpr float KneelCm = 12.f;
	inline bool ThroughSeen(bool bDrawn, bool bBoxFor, float NormalUp, float UnderCm) { return bDrawn && !bBoxFor && !(NormalUp > 0.7f && UnderCm < KneelCm); }

	struct FLook
	{
		EClock Clock = EClock::Scene;
		float At = 0.f;
		std::string Line;                    // EClock::Line: the voice id
		bool bLens = false, bPlace = false;  // a lens, or a place for Arin, of the look's own
		bool bDone = false;
		std::string Missed;                  // why there is no picture of it
		float LineAge = -1.f;                // since its line was said, -1 not yet
	};

	// one frame as the game has it
	struct FNow
	{
		bool bScene = false;                 // a scene runs (where the stop names one, that one)
		float SceneT = 0.f, PlayT = 0.f, LineT = 0.f;
		float DownT = -1.f;                  // since the beat's last foe fell, -1 while one stands
		std::string Line;                    // the voice id on the screen, "" none
	};

	// what to do on this frame: put Arin at look Place's mark, stand look Lens's own lens, take look Take's picture (-1 none)
	struct FStep
	{
		int Place = -1, Lens = -1, Take = -1;
		bool bOver = false;                  // every look taken or given up
	};

	struct FStop
	{
		std::vector<FLook> Looks;
		bool bOpensOnScene = true;           // its data opens it on a scene
		bool bPatient = false;               // the bot plays: what has not come yet may still come

		FStep Step(const FNow& N, float Dt)
		{
			FStep Out;
			T += Dt;
			if (N.bScene) { bSeen = true; SceneLast = N.SceneT; }
			for (FLook& L : Looks)
				if (L.Clock == EClock::Line)
				{
					if (L.LineAge < 0.f && !L.Line.empty() && N.Line == L.Line) L.LineAge = N.LineT;
					else if (L.LineAge >= 0.f) L.LineAge += Dt;
				}
			for (size_t I = 0; I < Looks.size(); ++I)
				if (!Looks[I].bDone)
				{
					const std::string Why = WhyMissed(Looks[I], N);
					if (Why.empty()) continue;
					Looks[I].bDone = true;
					Looks[I].Missed = Why;
					if (Held == static_cast<int>(I)) Held = -1;
				}
			// (one look at a time, the most overdue first: two of the same second come one after the other)
			if (Held < 0)
			{
				float Best = 0.f;
				for (size_t I = 0; I < Looks.size(); ++I)
				{
					float C = 0.f;
					if (Looks[I].bDone || !ClockOf(Looks[I], N, C)) continue;
					const float Late = C - (Looks[I].At - Lead(Looks[I], Dt));
					if (Late < -1e-4f || (Held >= 0 && Late <= Best + 1e-4f)) continue;
					Held = static_cast<int>(I);
					Best = Late;
				}
				if (Held >= 0)
				{
					HeldFrames = 0;
					HeldS = 0.f;
					if (Looks[Held].bPlace) Out.Place = Held;
				}
			}
			if (Held >= 0)
			{
				FLook& L = Looks[Held];
				float C = 0.f;
				if (HeldFrames > 0) HeldS += Dt;
				++HeldFrames;
				if (L.bLens) Out.Lens = Held;
				if (ClockOf(L, N, C) && C >= L.At - 1e-4f && (!L.bLens || HeldFrames > LensFrames) && (!L.bPlace || HeldS >= PlaceSeconds))
				{
					Out.Take = Held;
					L.bDone = true;
					Held = -1;
				}
			}
			Out.bOver = Held < 0 && std::all_of(Looks.begin(), Looks.end(), [](const FLook& L) { return L.bDone; });
			return Out;
		}

		// the seconds before its own that a look is got ready in
		static float Lead(const FLook& L, float Dt) { return std::max(L.bPlace ? PlaceSeconds : 0.f, L.bLens ? static_cast<float>(LensFrames) * Dt : 0.f); }

		// how long this stop may last at the most
		float Limit() const
		{
			float Last = 0.f;
			for (const FLook& L : Looks) Last = std::max(Last, L.At);
			return Last + StopPastSeconds;
		}

	private:
		int Held = -1, HeldFrames = 0;
		float HeldS = 0.f, T = 0.f, SceneLast = 0.f;
		bool bSeen = false;

		// a look's clock, false while it does not run
		bool ClockOf(const FLook& L, const FNow& N, float& Out) const
		{
			switch (L.Clock)
			{
			case EClock::Line: Out = L.LineAge; return L.LineAge >= 0.f;
			case EClock::Down: Out = N.DownT; return N.DownT >= 0.f;
			case EClock::Play: Out = N.PlayT; return !N.bScene && (bSeen || !bOpensOnScene);
			default: break;
			}
			Out = bOpensOnScene ? N.SceneT : N.PlayT;
			return bOpensOnScene ? N.bScene : true;
		}

		std::string WhyMissed(const FLook& L, const FNow& N) const
		{
			if (!bPatient && T > Limit()) return "its stop was given up after " + Secs(T) + " s";
			if (L.Clock == EClock::Scene && bOpensOnScene)
			{
				if (bSeen && !N.bScene) return "the scene was over at " + Secs(SceneLast) + " s";
				if (!bSeen && !bPatient && T > NoSceneSeconds) return "no scene ran";
			}
			if (L.Clock == EClock::Play && bOpensOnScene && !bSeen && !bPatient && T > NoSceneSeconds && !N.bScene) return "no scene ran before its play";
			if (L.Clock == EClock::Line && L.LineAge < 0.f && !bPatient && !N.bScene && (bSeen || !bOpensOnScene || T > NoSceneSeconds) && N.PlayT > LineWaitSeconds) return "its line was not said";
			return std::string();
		}

		static std::string Secs(float S)
		{
			const int Tenths = static_cast<int>(S * 10.f + 0.5f);
			return std::to_string(Tenths / 10) + "." + std::to_string(Tenths % 10);
		}
	};
}
}
