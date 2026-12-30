// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Held, EYE looks from 60 down to 65 up (68 until the 20:9 run); the play drag reaches 40 up. Looking up, the lens
// comes down low behind Arin and in (LookUp): this checks, over every rest arm the rig uses (combat 235 .. sprint 335
// cm) and the play and EYE lenses, that the lens never goes under his feet's level or into his body, that his head
// stays in the frame and he never fills it, that the arm meets the rest arm at level (no jump as a drag crosses it) and
// changes smoothly; then the wiring in the rig, the guard, the camera manager and the touch layer. Run by
// Tests/run-tests.sh: eye-tests <ue5>.
#include "LGCore/LGFreeLook.h"
#include "LGCore/LGPhone.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

static int GChecks = 0, GFailed = 0;
static void Check(bool bOk, const std::string& What)
{
	++GChecks;
	if (!bOk) { ++GFailed; std::printf("FAIL: %s\n", What.c_str()); }
}
static std::string ReadFile(const std::string& P) { std::ifstream F(P, std::ios::binary); std::stringstream S; S << F.rdbuf(); return S.str(); }
static bool Has(const std::string& Hay, const std::string& Needle) { return Hay.find(Needle) != std::string::npos; }

int main(int Argc, char** Argv)
{
	using namespace LGCore;
	namespace FL = LGCore::FreeLook;
	const std::string Root = Argc > 1 ? Argv[1] : "..";
	const double Pi = 3.14159265358979323846;

	// ---- the bands ----
	Check(FL::EyePitchMax >= 65.f && FL::EyePitchMax <= 70.f, "EYE looks up 65 .. 70 degrees (the brief)");
	Check(FL::EyePitchMin <= -55.f && FL::EyePitchMin >= -62.f, "EYE looks down about 60 degrees");
	Check(FL::ClampEyePitch(89.f) == FL::EyePitchMax && FL::ClampEyePitch(-89.f) == FL::EyePitchMin && FL::ClampEyePitch(30.f) == 30.f, "the EYE band clamps");
	Check(FL::ClampEyePitch(NAN) == 0.f, "a broken pitch is level, not NaN");
	Check(FL::ClampLookPitch(60.f, true) == 60.f && FL::ClampLookPitch(60.f, false) == PitchMax, "EYE held: its own band; let go: the play band");
	Check(FL::ClampLookPitch(-50.f, true) == -50.f && FL::ClampLookPitch(-50.f, false) == PitchMin, "EYE looks further down than the play drag");
	Check(PitchMax >= 35.f && PitchMax <= 40.f, "the play drag's top is 35 .. 40 up (was 25)");
	Check(FL::PitchMaxBefore == 25.f, "the before run's band is 1.0.48's");
	Check(RestPitchMax == -5.f && RestPitchMin == -20.f, "the rest band (where the recenter brings the view) is unchanged");

	// ---- the look-up lens ----
	const float Head = 168.f, Chest = 130.f, CapR = 38.f, CapTop = 192.f;
	int Cases = 0, HeadIn = 0;
	float WorstHeadY = 0.f, MinHeadDist = 1e9f, MinUp = 1e9f, MaxJump = 0.f;
	for (const float Rest : { 235.f, 275.f, 305.f, 335.f, 395.f })
		for (const float Fov : { 48.f, 52.f, 58.f })
		{
			const float TanV = static_cast<float>(std::tan(Fov * 0.5 * Pi / 180.0));
			FL::FArm Prev = FL::LookUp(0.f, Rest, 142.f);
			Check(Prev.Length == Rest && Prev.PivotZ == 142.f && Prev.LensUp == 0.f && Prev.Share == 0.f, "level: the arm is the rest arm, unchanged");
			const FL::FArm Down = FL::LookUp(-30.f, Rest, 142.f);
			Check(Down.Length == Rest && Down.PivotZ == 142.f && Down.LensUp == 0.f, "looking down: the arm is the rest arm, unchanged");
			for (float P = 0.25f; P <= FL::EyePitchMax + 0.01f; P += 0.25f)
			{
				const FL::FArm A = FL::LookUp(P, Rest, 142.f);
				float Back = 0.f, Up = 0.f;
				FL::LensFromFeet(A, P, Back, Up);
				++Cases;
				// smooth: a quarter degree more moves the lens a few cm at most
				float PB = 0.f, PU = 0.f;
				FL::LensFromFeet(Prev, P - 0.25f, PB, PU);
				const float Jump = std::hypot(Back - PB, Up - PU);
				MaxJump = std::max(MaxJump, Jump);
				Prev = A;
				Check(A.PivotZ <= 142.f + 1e-3f && A.PivotZ >= FL::LookUpPivotCm - 1e-3f, "the pivot only comes down, to 1 m over his feet at most");
				Check(Up >= FL::LookUpLensCm - 0.5f, "the lens never goes lower than LookUpLensCm (25 cm) over his feet (the arm's probe slides it along the ground)");
				Check(Back >= CapR + 40.f, "the lens stays behind him, out of his body");
				MinUp = std::min(MinUp, Up);
				const float HeadDist = std::hypot(Back, Head - Up);
				MinHeadDist = std::min(MinHeadDist, HeadDist);
				Check(HeadDist >= 150.f, "his head stays 1.5 m from the lens (he never fills the frame)");
				const float Y = FL::ScreenY(A, P, Head, TanV), Yc = FL::ScreenY(A, P, Chest, TanV);
				if (P >= 15.f)
				{
					// looking up: his head and shoulders along the bottom of the frame, the sky over them
					if (Y >= -0.92f && Y <= 0.f) ++HeadIn;
					WorstHeadY = std::min(WorstHeadY, Y);
					Check(Y >= -0.92f && Y <= 0.f, "looking up, his head is in the frame's lower half (the air frame's margin)");
					Check(Yc <= Y, "his chest is below his head on screen");
				}
				(void)CapTop;
			}
		}
	Check(MaxJump < 6.f, "the lens moves smoothly with the view (under 6 cm per quarter degree)");
	// (the 20:9 EYE run, r6: in the game the look-up arm stood 116-120 cm behind his feet where the model put 105, and his
	// head point 160 cm up; with 68 up his head reached y -0.97 at the open sites and -1.08 by a wall. At EyePitchMax with
	// the arm 15 cm longer than modelled and the head 10 cm lower, through the QA's 20:9 frame (horizontal 90-92 degrees),
	// his head keeps a margin from the frame's bottom)
	{
		float WorstQa = 0.f;
		for (const float Rest : { 235.f, 275.f, 335.f, 395.f })
			for (const float HFov : { 84.f, 90.f, 92.f })
			{
				const double TanV = std::tan(HFov * 0.5 * Pi / 180.0) / 2.22;
				const FL::FArm A = FL::LookUp(FL::EyePitchMax, Rest, 142.f);
				float Back = 0.f, Up = 0.f;
				FL::LensFromFeet(A, FL::EyePitchMax, Back, Up);
				const double ToHead = std::atan2(158.0 - Up, Back + 15.0) * 180.0 / Pi;
				WorstQa = std::min(WorstQa, static_cast<float>(std::tan((ToHead - FL::EyePitchMax) * Pi / 180.0) / TanV));
			}
		std::printf("look-up in the 20:9 frame with the game's longer arm: lowest head y %.2f at %.0f up\n", WorstQa, FL::EyePitchMax);
		Check(WorstQa >= -0.8f, "at the top of EYE, in the 20:9 frame with the arm as the game stands it, his head is 10% of the frame or more from its bottom");
	}
	std::printf("look-up lens: %d cases, head in frame %d of the >=15 deg ones, lowest head y %.2f, nearest head %.0f cm, lowest lens %.0f cm, largest step %.1f cm\n",
		Cases, HeadIn, WorstHeadY, MinHeadDist, MinUp, MaxJump);
	// the old arm, for the record: at the old 25 up the 335 cm arm put the lens at his heels (under the ground beyond a slope)
	{
		const double P = 25.0 * Pi / 180.0;
		const double OldUp = 142.0 - 335.0 * std::sin(P);
		Check(OldUp < 0.62 * 180.0, "1.0.48: at 25 up the plain arm's lens stood under his hips, the guard's 'low lens' rule pitched it down");
		const FL::FArm A = FL::LookUp(25.f, 335.f, 142.f);
		float Back = 0.f, Up = 0.f;
		FL::LensFromFeet(A, 25.f, Back, Up);
		std::printf("at 25 up: 1.0.48 lens %.0f cm over his feet, %.0f cm behind; 1.0.49 %.0f over, %.0f behind\n", OldUp, 335.0 * std::cos(P), Up, Back);
	}

	// ---- the wiring ----
	const std::string Src = Root + "/LastGod/Source/LastGod/Private/";
	const std::string Rig = ReadFile(Src + "LGCameraRig.cpp"), Guard = ReadFile(Src + "LGCameraGuard.cpp"), Mgr = ReadFile(Src + "LGCameraManager.cpp"), Touch = ReadFile(Src + "LGTouch.cpp");
	Check(Has(Rig, "PitchWant = ClampPlayPitch(Pit, bFreeLook);"), "the rig holds the control pitch in EYE's band while EYE is on");
	Check(Has(Rig, "LGCore::FreeLook::LookUp(Pit, Arm->TargetArmLength, PivotHeight)"), "the rig brings the lens down behind him for a view tilted up");
	Check(Has(Rig, "Arm->SocketOffset.Z += Up.LensUp;") && Has(Rig, "Arm->TargetArmLength = Up.Length;"), "the arm takes the look-up length and lift");
	Check(Has(Rig, "ViewPitchMax = bEye ? LGCore::FreeLook::EyePitchMax"), "the camera manager's input limit is EYE's while it is on (the drag reaches EyePitchMax)");
	Check(Has(Rig, "LGCore::FreeLook::EyeFovAdd * EyeMix"), "the lens opens a little while EYE is held");
	Check(Has(Guard, "if (LGUE3::R9On() && !Boss && !bGiantFrame && !bOwnView)"), "the guard's low-lens rule (it pitched every look-up back down) stands down for the player's own look-up");
	Check(Has(Guard, "if (bR6 && !bOwnView)"), "the guard's chest nudge stands down for the player's own look-up");
	Check(Has(Guard, "if (bOwnView && Up > 0.f) continue;"), "the guard's search never lowers the player's look-up view (round him only)");
	Check(Has(Guard, "LensInside(W, Lens, { Arin }) || LensInWall(W, Lens, Arin) || LensClutter(W, Lens, 35.f, { Arin }) >= 2) continue;"), "a look-up lens in a mesh, or just inside a wall's face, comes in along its arm instead");
	Check(Has(Mgr, "ULGCameraRig::ClampPlayPitch(Was, bEye)") && Has(Mgr, "bLookUp ? 60.f : 150.f"), "the final view keeps EYE's band and the look-up's near lens");
	// (the first EYE tour: the lens under the ground on 134 frames at the top, and a downward view thrown to the top)
	Check(Has(Mgr, "if (bLookUp && (!FMath::IsNearlyEqual(Was, Want, 0.01f) || Was2 < Dist - 1.f))") && Has(Mgr, "else if (!bLookUp &&"),
		"a final clamp of a look-up turns the view only and keeps its low lens (not re-placed along the view through his chest)");
	Check(Has(Guard, "SCENE_QUERY_STAT(LGEyeLensSweep)") && Has(Guard, "POV.Location = Root + (Lc - Root) * FMath::Max(0.f, T - 0.03f);"),
		"with no clear place along its arm, the EYE lens stands in front of the first thing the arm's line meets");
	Check(Has(Guard, "FRotator::NormalizeAxis(Delta.Pitch) * 0.5f") && !Has(Guard, "+ Delta.Pitch * 0.5f"),
		"the guard's turn adds the rig's drift the short way round (a view 60 down is pitch 300 on the controller)");
	{
		// why: at the top the look-up lens stands 25 cm over his feet, 1.05 m behind; put back along the view through his
		// chest at the same distance (the play band's clamp) it is at the ground or under it, for every rest arm (the
		// first EYE tour, with the lens then at 38 cm and 1.2 m: 8 cm under his feet)
		bool bUnder = true, bOver = true;
		for (const float Rest : { 235.f, 275.f, 335.f })
		{
			const FL::FArm A = FL::LookUp(68.f, Rest, 142.f);
			float Back = 0.f, Up = 0.f;
			FL::LensFromFeet(A, 68.f, Back, Up);
			const double FocusZ = 156.0, Dist = std::sqrt(Back * Back + (FocusZ - Up) * (FocusZ - Up));
			const double P = 68.0 * 3.14159265358979 / 180.0;
			bOver = bOver && Up > 20.f;
			bUnder = bUnder && FocusZ - Dist * std::sin(P) < Up - 15.0 && FocusZ - Dist * std::sin(P) < 5.0;
		}
		Check(bOver && bUnder, "the look-up lens is over his feet, and the old clamp's place for it was at the ground or under it");
	}
	Check(Has(Touch, "A->BotPress(TEXT(\"IA_FreeLook\"));") && Has(Touch, "if (A) PendingLook += L - F->Last;"), "the EYE button holds free look and its finger's drag turns the view");
	std::printf("eye tests: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
