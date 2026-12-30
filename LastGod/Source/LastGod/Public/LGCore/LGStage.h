// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Story staging: how a scene begins. Engine-free (Tests/LGStageTests.cpp).
//   - Every scene begins with Arin turned to its focal person or foe (FocalLine: the first line spoken by someone with a body
//     who is not Arin; the data's "focus" names another). In a foe's scene he walks the last metres onto his mark first
//     (WalkIn): he walks in, the foe is in front of him, the fight starts
//   - The waypoint over a place to use (a door to knock on) stays until Arin is in reach of it (MarkerHideMetres)
//   - In the air (the chain swing, a jump) the view keeps his head in the frame (AirHeadInFrame, the frame the gate measures;
//     AirTilt, the tilt that brings it back)
#pragma once

#include <string>
#include <vector>

namespace LGCore
{
	namespace Stage
	{
		// the scene gate: on a scene's first frame Arin faces his focal subject within this many degrees
		constexpr float FaceToleranceDeg = 20.f;
		// a foe's scene: Arin walks this far onto his mark, at this share of his run, for at most this long
		constexpr float WalkInMetres = 2.5f;
		constexpr float WalkInMinMetres = 1.0f;
		constexpr float WalkInInput = 0.45f;
		constexpr float WalkInMaxSeconds = 2.5f;
		// the mark is reached within this many metres
		constexpr float WalkInArriveMetres = 0.25f;
		// a reach goal's waypoint went out at 6 m; a goal to use keeps it until Arin is this close past its reach
		constexpr float MarkerHideReachMetres = 6.f;
		constexpr float MarkerHideUseSlackMetres = 0.5f;
		// a scene plays where Arin stands. A "place" in its beat moves him at most the reach of the
		// trigger that began it plus this; farther, or after a fight or a timer, it says what is there ("why")
		constexpr float PlaceSlackMetres = 1.f;
		// a boss spawned "atScene" stands where its scene's body stood if that is within this of its
		// data mark (the mark's clearance of the scenery is tested; a body turned off the line by Arin's facing is not)
		constexpr double AtSceneMaxMetres = 0.5;
		// the air framing: the head's height on screen it brings back to (-1 bottom .. 1 top), the tilt it may use per
		// frame at most (degrees), and the frame the gate holds the head inside (a margin off each edge)
		constexpr float AirHeadWantY = 0.30f;
		constexpr float AirTiltMaxDeg = 35.f;
		constexpr float AirFrameMargin = 0.08f;
		// (the 20:9 air tour: a rock pulled the lens in for a frame and his head dropped under the frame before the
		// framing had begun to blend): a head out of the frame this very frame is caught in it, the blend at once at least
		// this far; and a lens a wall pulled in is turned again from where it then stands, within this pitch band
		constexpr float AirCatchBlend = 0.5f;
		constexpr float AirReaimMinPitch = -55.f;
		constexpr float AirReaimMaxPitch = 30.f;

		struct FLineWho
		{
			std::string Speaker;
			bool bBody = false;   // a body stands in the scene for this speaker (a person, a boss, the father)
		};

		// the line whose speaker the scene turns Arin to: the first spoken by someone with a body who is not Arin; -1 none
		// (narration, the fire's voice and Arin alone have no one to face)
		int FocalLine(const std::vector<FLineWho>& Lines);

		// the yaw in degrees (-180..180] from a point to another on the ground (the engine's x forward, y right)
		float YawTo(double Dx, double Dy);

		// how far one yaw is off another, 0..180
		float YawOff(float From, float To);

		// the metres Arin walks onto his mark: the data's own ("walkIn": m; 0 off), or WalkInMetres for a foe's scene and
		// none for a person's; never more than the room clear behind him, and none when that leaves less than
		// WalkInMinMetres
		float WalkIn(bool bFoe, bool bHasData, double DataMetres, double ClearMetres);

		// a point on screen (normalised: -1..1 left to right, -1..1 bottom to top) inside the frame, Margin off each edge
		bool InFrame(float X, float Y, float Margin);

		// the gate's verdict on a scene's first frame: a scene with a focal subject passes when Arin faces it within
		// FaceToleranceDeg and it is in the frame; a scene with none (narration over a place) has nothing to judge
		bool StartPasses(bool bHasFocal, float YawOffDeg, bool bFocalInFrame);

		// the waypoint over a goal hides once Arin is this close (metres): a reach goal at 6 m as before, a goal to use
		// (a door to knock on, someone to talk to) only once he is in reach of it
		float MarkerHideMetres(bool bUse, double ReachMetres);
		// whether a scene's place may move Arin this far: within its trigger's reach and PlaceSlackMetres, or a reason given
		bool PlaceOk(bool bTrigger, double TriggerReachMetres, double MovedMetres, bool bWhy);

		// the air framing: whether the head projected at (X, Y) is in the frame the gate holds (projected false: behind
		// the lens)
		bool AirHeadInFrame(bool bProjected, float X, float Y);

		// the pitch (degrees, up positive) that brings a head seen at height Y on screen back to AirHeadWantY, for a lens
		// with this vertical half-angle tangent (TanV); 0 when the head is already in the frame
		float AirTilt(bool bProjected, float X, float Y, float TanV);
	}
}
