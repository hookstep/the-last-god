// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Arin's face, engine-free (ULGFaceComponent reads it each tick and sets SKM_Arin's morph targets;
// Tests/LGFaceTests.cpp checks it):
//   Blinks       every 2.5-6 s, now and then a double blink; a blink closes in 0.07 s, holds 0.04 s, opens in 0.12 s
//   Events       a heavy blow or a finisher scowls (Anger), FURY and a boss fight's bark roar (Roar), a blow taken winces
//                (Pain); each rises, holds and decays; a stronger event takes over a weaker one, a weaker one waits
//   Held         a cutscene's mood (Grief over the dying father, Anger, Fierce...) blended in and out over 0.4 s
//   Rest         the icon's resting scowl: Fierce at 0.25 out of a fight, 0.5 in one
//   Talk         the jaw while Arin's own line plays, from the voice's own loudness (LipTrack)
//   Drive        morphs only when the face is on screen and near the lens (closer on a low phone); a cutscene always
// The morph targets are the ones LGFaceMorphs wrote into SKM_Arin.
#pragma once

#include <cstdint>
#include <string>

namespace LGCore
{
namespace Face
{
	enum class EMorph : int { BrowDown_L, BrowDown_R, BrowUp, BrowInner, JawOpen, MouthSnarl, LipCornerDown, Blink_L, Blink_R, Squint_L, Squint_R, Roar, Count };
	constexpr int NumMorphs = static_cast<int>(EMorph::Count);
	const char* MorphName(EMorph M);

	enum class EExpr : int { Neutral, Fierce, Anger, Roar, Pain, Grief, Count };
	const char* ExprName(EExpr E);
	// "grief", "Grief" -> Grief; Neutral for an unknown name (bOk false)
	EExpr ExprFromName(const std::string& Name, bool* bOk = nullptr);

	struct Weights
	{
		float W[NumMorphs] = {};
		float& operator[](EMorph M) { return W[static_cast<int>(M)]; }
		float operator[](EMorph M) const { return W[static_cast<int>(M)]; }
		bool AnyAbove(float Eps) const;
	};
	// an expression at full strength, as morph weights (0..1)
	Weights Pose(EExpr E);

	enum class EEvent : int { Heavy, Finisher, Fury, BossBark, Hit, Count };
	struct EventRule { EExpr Expr; float Peak, Attack, Hold, Release; int Priority; };
	EventRule RuleFor(EEvent E);
	// a move that has just started (its Moveset.csv Input and StringName): Heavy, Finisher, or Count for none
	EEvent MoveEvent(const std::string& Input, const std::string& StringName);

	// part 13: a mood of a scene's other people comes and goes in about half a second: one
	// shape key's weight this frame, on its way from Shown to Want, never past it
	constexpr float MoodPerSecond = 2.2f;
	inline float MoodStep(float Shown, float Want, float Dt)
	{
		const float Step = MoodPerSecond * (Dt > 0.f ? Dt : 0.f);
		return Want > Shown ? (Shown + Step < Want ? Shown + Step : Want) : (Shown - Step > Want ? Shown - Step : Want);
	}

	// blink timing
	constexpr double BlinkMin = 2.5, BlinkMax = 6.0, DoubleChance = 0.22, DoubleGapMin = 0.16, DoubleGapMax = 0.28;
	constexpr double BlinkClose = 0.07, BlinkHold = 0.04, BlinkOpen = 0.12;
	constexpr double BlinkLength = BlinkClose + BlinkHold + BlinkOpen;
	// how closed the lids are (0..1) at T seconds into a blink
	float BlinkCurve(double T);
	// the jaw follows the voice. Content/Data/LipSync.csv (Tools/lip_env.py) holds each voice line's loudness,
	// one hex digit (0 shut .. f wide) a frame at Hz, and End, the last voiced frame: the mouth opens with each syllable,
	// shuts in the pauses, and stops on the last syllable. A line with no voice file leaves the mouth still (it moved on a
	// made-up rhythm for as long as the subtitle stayed up, seconds after the voice had ended)
	constexpr float TalkMax = 0.3f;
	struct LipTrack { std::string Levels; float Hz = 30.f; float End = 0.f; };
	// the jaw at T seconds into the line (0..TalkMax), 0 before it and from End on
	float AudioJaw(const LipTrack& L, double T);
	// one LipSync.csv row "Voice,Hz,End,Levels"; false for the header or a malformed row
	bool ParseLipRow(const std::string& Row, std::string& Voice, LipTrack& Out);

	constexpr float HeldBlend = 0.4f;     // seconds to blend a cutscene's mood in or out
	constexpr float RestCalm = 0.25f, RestFight = 0.5f;

	struct State
	{
		uint32_t Seed = 0x2545F491u;
		double NextBlink = 1.5;          // game seconds
		double BlinkStart = -10.0;
		double DoubleAt = -1.0;          // a pending second blink (game seconds), -1 when none
		// the event playing
		EEvent Event = EEvent::Count;
		double EventStart = -10.0;
		// the cutscene's held mood: target and current strength
		EExpr Held = EExpr::Neutral;
		float HeldTarget = 0.f, HeldNow = 0.f;
		EExpr HeldShown = EExpr::Neutral; // the mood blending out while a new one blends in
		// talking: the line's start (game seconds), -1 when silent, and its voice's track (none: the mouth stays still)
		double TalkStart = -1.0;
		const LipTrack* TalkTrack = nullptr;
		bool bInFight = false;
		int Blinks = 0, Doubles = 0;      // QA counts
		// 1.0.31 (the father, GAP 15): another face on SKM_Arin. RestScale 0 drops Arin's resting scowl; Lids holds the
		// eyes shut (0 open .. 1 shut), blended at LidsRate a second toward LidsTarget, for a face whose life has gone
		float RestScale = 1.f;
		float Lids = 0.f, LidsTarget = 0.f;
	};

	float Random01(State& S);
	void Reset(State& S, double Now, uint32_t Seed);
	// an event at Now; false if a stronger one is still holding
	bool Trigger(State& S, EEvent E, double Now);
	// a cutscene's mood (Weight 0 lets it go)
	void Hold(State& S, EExpr E, float Weight);
	// a new Track (the next line, even the same speaker's) restarts the line at Now
	void Talk(State& S, bool bTalking, double Now, const LipTrack* Track = nullptr);
	// the event's strength now (0..Peak), 0 once it has decayed
	float EventStrength(const State& S, double Now);
	// (the Rimegorge audit: Arin's "(line)" failed the lip gate, his jaw at 0.36 after the voice): a live
	// event whose expression opens the jaw (a wince at a blow taken, a heavy's scowl) owns the jaw then; the lip gate leaves
	// those frames out, as they are a face, not speech
	bool ExpressionHoldsJaw(const State& S, double Now);
	// advances blinks and blends and returns the weights to show
	Weights Tick(State& S, double Now, float Dt);
	// close the eyes slowly (1) or open them (0); the lids take 1 / LidsRate seconds to get there
	constexpr float LidsRate = 0.8f;
	void CloseEyes(State& S, float Target);

	// the dying father's face through LS_C1_Awakening. Content/Data/Faces.json "father" holds his cues
	// ([seconds, expression, weight], as the scenes') and the moment his eyes close; CueAt picks the cue in force
	struct Cue { float At = 0.f; EExpr Expr = EExpr::Neutral; float Weight = 0.f; };
	// the last cue at or before T (index), -1 before the first
	int CueAt(const Cue* Cues, int Count, float T);

	// this face's line has just begun, and with it the scene's shot of it: its next blink is brought forward to
	// 0.35..0.85 s from now (never pushed back). A line is 4 to 6 s and blinks come 2.5 to 6 s apart, so a whole close-up
	// could pass on an unblinking stare, which reads as a frozen face
	void BlinkSoon(State& S, double Now);

	// The long beard's hang. A beard 11 cm long skinned to the head follows a nod into the chest and a turn into
	// the mantle's fur. Its mesh carries three corrective morph targets, Beard_Fwd (the hanging part forward, away from the
	// chest), Beard_SwingL and Beard_SwingR (toward his left, his right), and the head's turn from the chest sets them: a
	// nod down pushes it forward, a turn to his right leaves it back toward his left, so it hangs over the sternum.
	struct BeardHang { float Fwd = 0.f, SwingL = 0.f, SwingR = 0.f; };
	// DownDeg: the head nodded down from the chest, degrees (up is negative); TurnRightDeg: turned to his right (left is
	// negative). FwdAt30 and SwingAt60 are the weights at 30 degrees of nod and 60 of turn; under DeadDeg nothing is set,
	// so a straight run costs no morph update. A weight may pass 1 (the morphs are a plain shear of the hanging part,
	// 40 mm at the tip per unit) up to MaxWeight: his fighting stance alone holds the head 30 degrees off the chest, and
	// a look over the shoulder from it is 80. At 2 the beard cleared the fur there but dragged into a diagonal slab, and
	// at 1.4 it still read as sheared; from v7r the beard is tucked clear of the collar by itself, so the hang stops at 1
	BeardHang BeardTarget(float DownDeg, float TurnRightDeg, float FwdAt30 = 1.f, float SwingAt60 = 1.f, float DeadDeg = 10.f, float MaxWeight = 1.f);
	// eased toward the target at Rate per second (about a tenth of a second to follow a turn), never past it
	BeardHang BeardEase(const BeardHang& Now, const BeardHang& Target, float Dt, float Rate = 10.f);

	// should the morphs be driven this frame (else they are cleared once and left alone) (So in play, where the face is
	// ~4 m from the lens, only a loud event (FURY's roar or a boss bark; not a heavy's scowl or a wince, which come
	// every few seconds) drives it, on a high phone only; blinks and the resting scowl are for the close-ups of the
	// cutscenes, which every tier still gets)
	constexpr float NearCm = 1200.f, NearCmLow = 650.f;
	bool Drive(bool bRendered, float DistanceCm, bool bLowTier, bool bCutscene, bool bEventLive);
}
}
