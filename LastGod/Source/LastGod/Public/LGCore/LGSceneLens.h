// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#pragma once
// (the scenes reviewed shot by shot, items SK-02, SK-03, SK-05, SK-13, SK-14, SK-15): small rules of what a lens
// shows, with no engine in them (Tests/LGSceneLensTests.cpp). ULGCameraGuard, ULGCameraRig, ULGTouchWidget and ULGHudWidget
// give them the world's numbers.
#include <algorithm>
#include <cmath>
#include <string>

namespace LGCore
{
	namespace SceneLens
	{
		// ---- SK-05: the hearth stays. The rules that clear props out of a scene's lens put the hearth away as well,
		// and what was left was an empty floor
		// (a mesh by its name, lower case: a ring of stones with a fire in it is what the shot is of, or the light it is lit by)
		inline bool StaysInScene(const std::string& LowerName) { return LowerName.find("firepit") != std::string::npos; }
		// an effect at the lens: any within this of its middle goes; one whose bounds hold the lens goes too, but not a hearth's
		// or a torch's fire (its bounds are metres wide, its flame is not)
		constexpr float EffectAtLensCm = 120.f;
		inline bool HidesEffect(bool bLensInBounds, float DistCm, bool bGroundFire) { return DistCm < EffectAtLensCm || (bLensInBounds && !bGroundFire); }

		// ---- SK-03: a line said by nobody in the picture (the storyteller, a voice) keeps the shot somebody keyed for it: a
		// line marked "keyed" or "wide" is never filmed as the medium shot of Arin or turned to whoever stands nearest
		inline bool KeepsOwnShot(bool bKeyed, bool bWide, bool bSpeakerHasBody) { return !bSpeakerHasBody && (bKeyed || bWide); }

		// ---- (part 13): whose lamp a kept shot has. The scene's last line stays the last one begun for ever after it is said, and so its
		// lamp stood on in the silent shot behind it: set for a child's face seven metres off (3.2 lux there, 148 candles) it stood under a
		// metre from Arin's chest, and he turned to white and gold. A kept shot has the lamp of a line of its own only: the last one begun in
		// it, before that the first one to come in it; none where nobody speaks. (The silent head of a shot is kept to a moment before its
		// words begin: they are its own.) At: when each line begins, in order; -1: none
		inline int KeptLine(const float* At, int Count, float From, float To, float Now)
		{
			int Mine = -1;
			for (int I = 0; I < Count; ++I)
			{
				if (At[I] < From - 0.02f || At[I] >= To + 0.1f) continue;
				if (Mine < 0 || Now + 0.25f >= At[I]) Mine = I;
			}
			return Mine;
		}

		// ---- a scene's own cut under a kept line. Between two keyed shots the sequence can be in between for one step of
		// its 30 a second, a view that is in neither shot: the lens before it stays that long, and then the new shot is seen. (It
		// stayed as long as the line was the scene's, so the face of the one who listens, after or under the words, never came)
		constexpr float CutStepS = 0.04f;
		inline bool BetweenShots(float HeldS) { return HeldS < CutStepS; }

		// ---- SK-02: a boss's signature shot with Arin in it
		// the angles round the boss, from the line to Arin: nearly behind him first, then the three-quarter views as before
		constexpr float SigOffs[] = { 12.f, -12.f, 20.f, -20.f, 35.f, -35.f, 55.f, -55.f, 75.f, -75.f, 0.f };
		// (1.5: he stands far from a boss of a man's size, and only so far out are both in the frame)
		constexpr float SigReach[] = { 1.f, 0.8f, 1.25f, 1.5f };
		// Arin's head, across the half width: in this band he stands beside the boss, clear of him and of the edge
		constexpr float SigInLo = 0.35f, SigInHi = 0.65f, SigEdge = 0.75f;
		constexpr float SigBefore = 0.2f;       // nearer the middle than this he stands before the boss himself
		constexpr float SigArinMinCm = 500.f;   // nearer than this he is a back that fills the frame
		constexpr float SigArinWorth = 6.f, SigBeforeCost = 7.f, SigClearWorth = 20.f, SigHiddenCost = 40.f;
		// scenery over Arin (a tree close to the lens hid him for a second of the three: he was asked for by one line to
		// his head, from the first picture's lens alone). Asked now of the whole push-in, with room round the lines to his head
		// and chest: worse than any place where he is out of the frame or before the boss, better than no shot. Scenery that
		// close to the lines to the boss costs a little too
		constexpr float SigSceneryCost = 11.f, SigTightCost = 2.f, SigRoomCm = 20.f, SigPushIn = 0.12f;
		constexpr float SigAlong[] = { 0.f, 0.5f, 1.f };	// where on the push-in it is asked
		constexpr float SigShoulderCm = 35.f;   // his half width: the frame's edge must not cut him

		struct FSigPlace { bool bInFrame = false; float X = 9.f, HalfWidth = 0.f, Depth = 0.f; };
		// where a man stands in a lens on the ground plane: the lens looks at the boss (the origin) from Off degrees round and
		// Reach cm out, he stands DistCm from the boss on the line the angle is counted from. X: across the half width
		inline FSigPlace SigPlace(float OffDeg, float ReachCm, float DistCm, float HTan)
		{
			const float O = OffDeg * 3.14159265f / 180.f;
			FSigPlace P;
			P.Depth = ReachCm - DistCm * std::cos(O);
			if (P.Depth < 10.f) return P;
			P.X = -DistCm * std::sin(O) / (P.Depth * HTan);
			P.HalfWidth = SigShoulderCm / (P.Depth * HTan);
			P.bInFrame = std::fabs(P.X) + P.HalfWidth < 1.f;
			return P;
		}
		// what Arin is worth to a shot: +6 beside the boss, -6 off the frame, cut by its edge or in its outer quarter, a little
		// worse with his back before the boss; hidden by the boss: never. AtStart, AtEnd: his place as the 3 s begin and at the end of the slow push-in (he drifts outward)
		inline float SigArinScore(const FSigPlace& AtStart, const FSigPlace& AtEnd, float LensToHeadCm, bool bBossOverHim)
		{
			if (bBossOverHim) return -SigHiddenCost;
			for (const FSigPlace* P : { &AtStart, &AtEnd }) if (!P->bInFrame || std::fabs(P->X) > SigEdge) return -SigArinWorth;
			const float Lo = std::min(std::fabs(AtStart.X), std::fabs(AtEnd.X)), Hi = std::max(std::fabs(AtStart.X), std::fabs(AtEnd.X));
			if (Lo < SigBefore) return -SigBeforeCost;
			return Lo >= SigInLo && Hi <= SigInHi && LensToHeadCm >= SigArinMinCm ? SigArinWorth : 0.f;
		}
		// ... with the scenery: bOverArin, something within SigRoomCm of the lines to him; bOverBoss, the same of the boss
		inline float SigSeen(float ArinScore, bool bOverArin, bool bOverBoss)
		{
			const bool bInShot = ArinScore > -SigArinWorth;
			return (bInShot && bOverArin ? -SigSceneryCost : ArinScore) - (bOverBoss ? SigTightCost : 0.f);
		}
		// the whole of it: a clear view of the boss before all else, then Arin, then the three-quarter view as before
		inline float SigScore(bool bClear, float ArinScore, float OffDeg, float Reach)
		{
			return (bClear ? SigClearWorth : 0.f) + ArinScore - std::fabs(std::fabs(OffDeg) - 35.f) / 40.f - std::fabs(Reach - 1.f) * 2.f;
		}
		// the buttons in its 3 s: gone at once, on their way back 0.2 s before he can move
		// (SigSeconds: how long ALGEnemy::TickSignature holds him)
		constexpr float SigSeconds = 3.f, SigButtonsBackS = 0.2f;
		inline bool SigHidesButtons(float SecondsLeft) { return SecondsLeft > SigButtonsBackS; }

		// ---- SK-14: a card whose picture fills the screen has no button and no goal line over it (a place card stands small at
		// the left of the play view, an introduction's title over its scene: those keep what they have)
		inline bool FullCard(float TitleAlpha, bool bPlaceCard, bool bIntroTitle, bool bHasArt) { return TitleAlpha > 0.01f && bHasArt && !bPlaceCard && !bIntroTitle; }

		// ---- SK-15: the talk lamp in a kept shot. Lux at the face, by the line's sixth element (0: no lamp, as before)
		constexpr float TalkLux = 6.f, KeyLuxMost = 12.f;
		inline float LampLux(double Said) { return Said > 0.0 ? std::min(static_cast<float>(Said), KeyLuxMost) : 0.f; }
		inline float LampCandelas(float Lux, float Metres) { return std::min(std::max(Lux * Metres * Metres, 1.f), 900.f); }

		// ---- SK-13: on a steep way up the view looks no more than 8 degrees down, or the slope fills the frame and the one who
		// stands above is cut off by its top. ALGCameraManager holds the last view to it, whatever tilted it
		constexpr float ClimbAheadCm[] = { 800.f, 900.f, 1000.f };
		constexpr float ClimbRiseCm = 100.f, ClimbFloorZ = 0.5f, ClimbPitchMin = -8.f, ClimbBlendS = 0.5f, ClimbLookS = 0.15f, ClimbHoldS = 1.2f;
		constexpr double ClimbFingerS = 2.5;   // the player's own drag counts this long (LGCore::PitchRecenterAfter)
		// the ground ahead is a climb: two of the three places stand over a metre higher (one alone is a rock or a crate)
		inline bool IsClimb(const float* RiseCm, const bool* bGround, int N)
		{
			int Up = 0;
			for (int I = 0; I < N; ++I) if (bGround[I] && RiseCm[I] > ClimbRiseCm) ++Up;
			return Up >= 2;
		}
		// a landing or one broken step does not let the view down between two flights: it holds for 1.2 s after the last climb seen
		// (part 4 walked by the bot: without it the view went up and down again within a second, 9 times)
		inline bool ClimbHolds(float& HoldS, bool bSeen, float Dt)
		{
			HoldS = bSeen ? ClimbHoldS : std::max(0.f, HoldS - Dt);
			return HoldS > 0.f;
		}
		// 0 .. 1 over half a second, either way
		inline float ClimbMix(float Mix, bool bClimb, float Dt) { return std::min(1.f, std::max(0.f, Mix + (bClimb ? Dt : -Dt) / ClimbBlendS)); }
		// how far down the view may look now: 8 degrees, or as far as his own finger has turned it (eased, so neither the
		// first touch nor the 2.5 s after the last one shows as a step)
		inline float ClimbFloor(float Floor, float ControlPitch, bool bFinger, float Dt)
		{
			const float Want = bFinger ? std::min(ClimbPitchMin, ControlPitch) : ClimbPitchMin;
			return Floor + (Want - Floor) * (1.f - std::pow(2.f, -Dt / 0.1f));
		}
		// the pitch to show: a view that looks less far down than the floor is left alone
		inline float ClimbPitch(float Pitch, float Floor, float Mix)
		{
			const float S = Mix * Mix * (3.f - 2.f * Mix);
			return Pitch >= Floor ? Pitch : Pitch + (Floor - Pitch) * S;
		}

		// ---- the second reading, 1: nothing goes away before the player's eyes. What stands in a scene's way is
		// put away in a shot's first moment, or while the picture does not show it; else it stays, and the lens finds its way
		constexpr float FreshCutS = 0.15f;
		inline bool MayPutAway(bool bFreshCut, bool bInLastPicture) { return bFreshCut || !bInLastPicture; }
		// a point from the lens: ahead, to the right, up
		struct FAhead { double X = 0.0, Y = 0.0, Z = 0.0; };
		// whether any of a box lies in the picture: its eight corners (bit 0, 1, 2: the far side of the first, second and third
		// axis). Its corners before the lens by the rectangle they fill, and points of it (a box the lens stands beside has
		// corners behind it, and a wall may fill the picture with no corner in it)
		inline bool BoxInPicture(const FAhead (&P)[8], double HTan, double VTan)
		{
			int Front = 0;
			double Lo[2] = { 1e9, 1e9 }, Hi[2] = { -1e9, -1e9 };
			for (const FAhead& C : P)
			{
				if (C.X <= 1.0) continue;
				++Front;
				const double S[2] = { C.Y / (C.X * HTan), C.Z / (C.X * VTan) };
				for (int K = 0; K < 2; ++K) { Lo[K] = std::min(Lo[K], S[K]); Hi[K] = std::max(Hi[K], S[K]); }
			}
			if (Front == 0) return false;
			if (Front == 8) return Hi[0] > -1.0 && Lo[0] < 1.0 && Hi[1] > -1.0 && Lo[1] < 1.0;
			for (int I = 0; I < 125; ++I)
			{
				const double T[3] = { (I % 5) / 4.0, (I / 5 % 5) / 4.0, (I / 25) / 4.0 };
				FAhead Q;
				for (int K = 0; K < 8; ++K)
				{
					const double W = (K & 1 ? T[0] : 1.0 - T[0]) * (K & 2 ? T[1] : 1.0 - T[1]) * (K & 4 ? T[2] : 1.0 - T[2]);
					Q.X += P[K].X * W; Q.Y += P[K].Y * W; Q.Z += P[K].Z * W;
				}
				if (Q.X > 1.0 && std::fabs(Q.Y) < Q.X * HTan && std::fabs(Q.Z) < Q.X * VTan) return true;
			}
			return false;
		}

		// ---- 2: whom a shot may be taken to be of while nobody speaks: one of the scene's own, seen in the picture, who has
		// come up already. Not a cow, nor a neighbour of an earlier beat down the lane, nor Mardun waiting under the ice
		// (nor somebody farther off than a scene is large)
		constexpr float SubjectFarCm = 1500.f;
		inline bool MayBeSubject(bool bOfTheScene, bool bInPicture, bool bStillBelow, float DistCm) { return bOfTheScene && bInPicture && !bStillBelow && DistCm < SubjectFarCm; }

		// (and no look at the listener that the scene's end cuts off: at the end of the long table and of the empty chair it stood for
		// 0.15 s, a white face for four pictures)
		constexpr float ReactLeastS = 0.6f;
		inline bool ReactionFits(float SceneLeftS) { return SceneLeftS >= ReactLeastS; }

		// ---- 3: the lamp on a face while nobody speaks is the lamp of the line said in the same shot (or, before the first, of
		// the one to come): a kept line's own (none unless it asks), a close-up's 6. It went on in every silence, and a face that
		// spoke in the set's own light turned white for the 0.15 s before the cut
		struct FShotLine { float At = 0.f, Ends = 0.f, Lux = 0.f; };
		constexpr float SameShotS = 0.05f;
		// (LampNone: no line in this shot. LampLeave: a voice's line that leaves the lamp as it finds it. Which: the line)
		constexpr float LampNone = -1.f, LampLeave = -2.f;
		inline float ShotLamp(const FShotLine* Lines, int N, float ShotFrom, float ShotTo, float Now, int& Which)
		{
			Which = -1;
			for (int I = 0; I < N; ++I)
			{
				if (Lines[I].Ends < ShotFrom + SameShotS || Lines[I].At > ShotTo - SameShotS) continue;
				if (Lines[I].At <= Now) Which = I;
				else if (Which < 0 && Lines[I].Lux != LampLeave) { Which = I; break; }
			}
			return Which < 0 ? LampNone : Lines[Which].Lux;
		}

		// ---- 4: a shot of nobody is lifted over what crowds its lens only when the view from up there is freer (shares of the
		// picture in which nothing stands within 8 m): the lantern in the snow lay in a free picture, and lifted it was a dark wall
		constexpr float LiftGain = 0.15f;
		inline bool LiftHelps(float FreeKeyed, float FreeLifted) { return FreeLifted > FreeKeyed + LiftGain; }

		// ---- how far a scene's lens may be stepped out of what it stands in: in a shot that stands (nobody seen speaks, its line is
		// kept, its scene holds its shots) a little and no more, else never up to the one it looks at. Where that is not enough it
		// stays where it was keyed: one picture was taken from 21 m before its man, on a cow
		constexpr float StandsCm = 60.f, ClearMostCm = 360.f, SubjectRoomCm = 120.f;
		inline float ClearMay(bool bStands, bool bSubject, float SubjectCm)
		{
			const float Most = bStands ? StandsCm : ClearMostCm;
			return bSubject ? std::max(0.f, std::min(Most, SubjectCm - SubjectRoomCm)) : Most;
		}

		// ---- a kept line whose speaker is out of its picture is judged again until the scene has stood this long: the bodies take
		// their places in its first moment
		constexpr float RiseS = 0.8f;
		inline bool StillRising(float SinceOpenedS) { return SinceOpenedS < RiseS; }

		// ---- the last pictures  ("raise"): one shot of a scene stands higher than its film was keyed, from cut to cut.
		// "(line)", and the shot of the links on Arin's wrists was 1.8 s of a man without a head, from chest to
		// thigh: from further back and higher it is the man who wears them. At: a second that lies in the shot
		struct FRaise { float At = 0.f, UpCm = 0.f, Tilt = 0.f, BackCm = 0.f; };
		inline FRaise RaiseOf(const FRaise* All, int N, float ShotFrom, float ShotTo)
		{
			for (int I = 0; I < N; ++I) if (All[I].At >= ShotFrom && All[I].At < ShotTo) return All[I];
			return FRaise();
		}

		// ---- 5 ("mistUntil"): a boss's mist goes with the film's cut nearest its second (within FreshCutS), so that it is not
		// there one picture and gone the next in the same shot: 0.05 s before the cut to a later boss's face or after it was 1 to 3
		// pictures of a mist going before the eyes
		inline float MistEnds(float Until, const float* Cuts, int N)
		{
			float Best = Until, Off = FreshCutS;
			for (int I = 0; I < N; ++I)
				if (const float Gap = std::fabs(Cuts[I] - Until); Gap <= Off) { Off = Gap; Best = Cuts[I]; }
			return Best;
		}
	}
}
