// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// EYE (free look), engine-free. Held (the EYE button on a phone, Left Alt or the D-pad's down on a pad), the camera
// orbits on its own: the drag or the right stick turns it a full 360 degrees around Arin and up and down (EyePitchMin
// .. EyePitchMax, its own band, not the play one), while Arin keeps going the way he was going (the stick and the auto-run steer by the yaw latched at the press,
// not by the camera). Let go, the camera eases back to that yaw and pitch over ReturnSeconds and the two are one again.
// No first-person view: the lens stays on its arm behind and around him.
//   ALGCharacter keeps one Orbit: BeginFreeLook / EndFreeLook from the button, Tick each frame, MoveYaw for the stick.
//   ULGCameraRig leaves the control rotation alone while Active (no lock-on pull, no auto-frame, no recenter).
#pragma once

namespace LGCore
{
namespace FreeLook
{
	constexpr double ReturnSeconds = 0.25;
	// held,
	// EYE looks from 60 degrees down to 65 up (the sky, the peaks, anything flying over him; 68 in the first EYE tour left
	// his head on the frame's bottom edge in the 20:9 phone frame). The play drag keeps its own
	// band (LGPhone.h PitchMin .. PitchMax) and its recenter; a boss fight's and a scene's bands are not EYE's
	constexpr float EyePitchMin = -60.f, EyePitchMax = 65.f;
	// the lens opens this many vertical degrees while EYE is held (the play lens is 52), eased in and out over EyeFovEase s
	constexpr float EyeFovAdd = 6.f, EyeFovEase = 0.2f;
	float ClampEyePitch(float Pitch);
	// the band in force: EYE's while it is held or easing back (Active), else the play band
	float ClampLookPitch(float Pitch, bool bEyeActive);
	constexpr float PitchMaxBefore = 25.f;

	// the look-up lens. Looking up, a lens kept on its arm behind his head goes under the ground (at the old +25 the
	// arm's end stood at his heels; the camera guard then pitched the view back down to look at him from above, so the drag
	// "never went up"). Instead, the further the view tilts up, the lower and nearer behind him the lens comes, the way a
	// third-person action game does it: from LookUpFullPitch up it stands LookUpBackCm behind his axis and LookUpLensCm over
	// his feet, his head and shoulders along the bottom of the frame and the sky above them. At level or below nothing
	// changes. LookUp gives the spring arm that puts the lens there, from the arm's length and its pivot's height at rest:
	// Length (cm), PivotZ (the pivot over his feet, cm: it only comes down, never above where it rests, so the arm starts
	// inside his capsule) and LensUp (the socket's Z: the lens raised along the view's own up, which puts him low in the
	// frame); Share 0 .. 1 how far into the look-up it is
	constexpr float LookUpFullPitch = 62.f, LookUpBackCm = 105.f, LookUpLensCm = 25.f, LookUpPivotCm = 100.f;
	struct FArm { float Length = 0.f, PivotZ = 0.f, LensUp = 0.f, Share = 0.f; };
	FArm LookUp(float Pitch, float RestLength, float RestPivotZ);
	// where an arm leaves the lens, seen from the side: Back cm behind his axis (along the view's yaw) and Up cm over his feet
	void LensFromFeet(const FArm& Arm, float Pitch, float& Back, float& Up);
	// where a point Z cm over his feet on his axis shows on the screen through that lens: -1 the frame's bottom, 1 its top
	// (TanHalfV: the tangent of half the vertical view)
	float ScreenY(const FArm& Arm, float Pitch, float Z, float TanHalfV);
	// the ease of the way back, 0..1 -> 0..1 (smoothstep: no jolt at either end)
	float Ease(float T);
	// the yaw from A to B by the shorter way round, at T (0..1); degrees, the result in (-180, 180]
	float LerpYaw(float A, float B, float T);
	// an angle in (-180, 180]
	float Wrap(float Deg);

	class Orbit
	{
	public:
		// the button goes down: the control's yaw and pitch now are Arin's way (a press during the way back keeps the way
		// latched at the first press, so a quick re-press never turns him)
		void Begin(float ControlYaw, float ControlPitch, double T);
		// the button comes up with the camera at ViewYaw / ViewPitch: the way back starts
		void End(float ViewYaw, float ViewPitch, double T);
		// a cutscene, a menu, death, focus lost: everything stops at once (Out: the way to put the camera back to)
		bool Cancel(float& OutYaw, float& OutPitch);
		// during the way back: the camera's yaw and pitch this frame (true; the call that reaches home ends the orbit); false
		// when there is no way back running
		bool Step(double T, float& OutYaw, float& OutPitch);
		bool Held() const { return State == EState::Held; }
		bool Returning() const { return State == EState::Returning; }
		// held or on its way back: the stick steers by MoveYaw, the camera rig keeps its hands off
		bool Active() const { return State != EState::Off; }
		float MoveYaw() const { return LatchYaw; }
		float MovePitch() const { return LatchPitch; }
		// the yaw the stick steers by: the latched one while active, else the control's own
		float BasisYaw(float ControlYaw) const { return Active() ? LatchYaw : ControlYaw; }
		int Uses() const { return Presses; }
	private:
		enum class EState { Off, Held, Returning };
		EState State = EState::Off;
		float LatchYaw = 0.f, LatchPitch = 0.f, FromYaw = 0.f, FromPitch = 0.f;
		double ReturnAt = 0.0;
		int Presses = 0;
	};
}
}
