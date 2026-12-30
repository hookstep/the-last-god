// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#pragma once

#include <cstddef>
#include <string>
#include <vector>

// How the scene people carry themselves while they talk (their hands and fingers never rested while they spoke). Engine-free, so the tests
// run the game's own numbers.
//
//
// Now a person rests (the plain idle's breathing and weight shift, the hands relaxed at the sides) and, on some
// of the lines they say, makes one gesture that lands on the line's stressed word and settles back:
//   Offer  an open hand out to the listener (UAL1 Interact: the left hand out to 52 cm in front, held, and back)
//   Point  a smaller, quicker reach toward what the line is about ("that", "those", "there": Interact again)
//   Chest  the left hand to the chest ("I", "my": UAL2 Consume, stopped short of the mouth by its weight)
// The elder (Edrun) makes none: his head marks his lines. (on the Mac: UAL2 Idle_FoldArms_Loop on the Arin body
// he wears gripped the far shoulder at full weight, and at 0.8 held both forearms out in front of the chest, the very
// hovering hands this replaces: he rests with his hands at his sides.)
// A gesture is one stroke, never a loop: its clip time runs up once, holds, and runs back once, and outside it the hands
// are the rest pose's. The listeners look at whoever speaks; the speaker at the one spoken to (a name in the line, else
// Arin: the lens is with him); the one spoken to gives one small nod near the end of a longer line; the speaker gives a
// small head beat on the stress of a line without a gesture.
namespace LGCore
{
namespace Talk
{
	// Hang: rests and gestures; Still: the elder, who rests and makes no gesture (his head marks his lines)
	enum class Rest : int { Hang, Still };
	enum class Kind : int { None, Offer, Point, Chest };

	// the clips (Content/Characters/Anims/Retargeted)
	constexpr const char* TalkLoopClip = "UAL1_Standard_Anim_Armature_Idle_Talking_Loop";
	constexpr const char* HangClip = "UAL1_Standard_Anim_Armature_Idle_Loop";
	const char* ClipOf(Kind K);
	const char* ClipOf(Rest R);

	// one stretch of a gesture: the clip's time runs From -> To over Seconds (From == To: held still)
	struct Phase { double From = 0.0, To = 0.0, Seconds = 0.0; };
	struct Shape { Phase Rise, Hold, Fall; double Peak = 0.0; };
	const Shape& ShapeOf(Kind K);
	inline double Length(const Shape& S) { return S.Rise.Seconds + S.Hold.Seconds + S.Fall.Seconds; }

	// a line is long enough for a gesture: this many words and seconds
	constexpr int MinWords = 5;
	constexpr double MinLineSeconds = 2.4;
	// one person's gestures: at least this far apart (apex to apex), and never on two of their lines running
	constexpr double MinGap = 6.0;
	// the gesture's apex this long before the stressed word is said (the stroke leads the word a little)
	constexpr double ApexLead = 0.12;
	// the weight eases in and out over this at the gesture's two ends (the clips start and end at rest)
	constexpr double EdgeRamp = 0.22;
	// the speaker's head beat on a stress without a gesture, the addressee's nod, degrees and seconds
	constexpr double BeatDeg = 2.5, BeatSeconds = 0.55;
	constexpr double NodDeg = 4.0, NodSeconds = 0.75;
	// the head's turn to the one it looks at: eased (seconds to cover most of a change), and the most it turns
	constexpr double LookTau = 0.35, LookMaxYaw = 35.0, LookMaxPitch = 12.0;
	// the rest clip: slower than its own pace (a calm breath), each person from their own point in it
	constexpr double RestRate = 0.85;

	struct Line
	{
		double At = 0.0, Seconds = 0.0;
		std::string Speaker, Text;
	};
	struct Gesture
	{
		int Line = -1;
		Kind K = Kind::None;
		double Start = 0.0, Apex = 0.0, End = 0.0;
	};
	struct Nod
	{
		int Line = -1;
		double Start = 0.0, Seconds = 0.0, Deg = 0.0;   // Deg > 0: the head down and back up
	};
	struct Cast
	{
		std::string Name;
		Rest R = Rest::Hang;
		double RestPhase = 0.0;   // 0..1 into the rest clip
		std::vector<Gesture> Gestures;
		std::vector<Nod> Nods;    // the speaker's beats and the listener's nods
	};
	struct Plan
	{
		std::vector<Line> Lines;
		std::vector<double> Ends;   // each line's end: its own seconds, cut by the next line's start
		std::vector<Cast> People;
		const Cast* Find(const std::string& Name) const;
	};

	Rest RestFor(const std::string& Name);
	int Words(const std::string& Text);
	// the byte where the line's stressed word starts (the last content word of its first sentence of three words or more,
	// names and small words left out); std::string::npos when it has none
	size_t Stress(const std::string& Text);
	// when a byte of the line is said (spread evenly over its seconds)
	double SaidAt(const Line& L, double End, size_t Byte);
	Kind KindFor(const std::string& Text, Rest R, Kind Last);

	// who a line is said to: a name said in it; else Arin (the scenes are played to him); Arin's own lines to the last one
	// who spoke before him (else the next)
	std::string Addressee(const Plan& P, int I);

	Plan Make(const std::vector<Line>& Lines, const std::vector<std::string>& People);

	struct Pose
	{
		Kind K = Kind::None;
		double ClipTime = 0.0;   // in the gesture's clip
		double Weight = 0.0;     // the gesture over the rest pose (0: the rest pose's hands alone)
		double NodDeg = 0.0;     // the head down by this (beats and nods)
	};
	Pose At(const Cast& C, double T);
	// the one a person looks at, at T: the speaker while someone else speaks; while they speak, the one they speak to;
	// between lines, the last one who spoke to them (or whom they spoke to). Empty: look ahead
	std::string LookAt(const Plan& P, const std::string& Who, double T);
	// true while Who is saying a line (its time, and 0.3 s after)
	bool Speaking(const Plan& P, const std::string& Who, double T);
	// (the speaker's own turn stays small, a glance, and the listeners turn fully)
	constexpr double SpeakerMaxYaw = 12.0;
	// a warm-up foe body stood at the world's origin behind Saska): once a scene is staged, no visible character stands
	// within OriginClearCm of the world's origin, where a body nobody placed ends up
	constexpr double OriginClearCm = 100.0;
	inline bool AtOrigin(double X, double Y, double Z) { return X * X + Y * Y + Z * Z <= OriginClearCm * OriginClearCm; }

	// --- where the speakers stand. A person who speaks in the scene and stands farther from Arin than ConverseFar (or
	// nearer than ConverseNear) is stood ConverseAt from him (1.6 m: LGTwoShotTests measures that her face then sits
	// toward a third of a wide screen, at 2 m on its edge), on the ground, turned to him: on the line from him to where
	// the data put them, else up to ConverseTurnMaxDeg round from it; never within ConverseClear of another body, never
	// within ConverseSpreadDeg of another speaker's bearing from Arin. Someone farther than ConverseReach (the Drummer
	// shouting from up the lane), a boss, a body that moves or rises in its scene, a person held still on a frame, or
	// one marked "keep" stays put.
	constexpr double ConverseNear = 1.5, ConverseFar = 2.0, ConverseAt = 1.6, ConverseReach = 12.0;
	constexpr double ConverseClear = 0.9, ConverseSpreadDeg = 50.0, ConverseTurnStepDeg = 15.0, ConverseTurnMaxDeg = 75.0;
	struct Spot { double X = 0.0, Y = 0.0; };   // metres on the ground
	// the places to try for one speaker, best first (empty: they stay); Others: every other body in the scene as it now
	// stands (the speakers already placed at their new places), OtherSpeakers: which of Others speak
	std::vector<Spot> StandAt(const Spot& Arin, const Spot& Me, const std::vector<Spot>& Others, const std::vector<bool>& OtherSpeakers);
	bool ShouldStand(double MetresFromArin);
	// the eased head turn toward a wanted angle (degrees), one step
	double Ease(double Now, double Want, double Dt);
}
}
