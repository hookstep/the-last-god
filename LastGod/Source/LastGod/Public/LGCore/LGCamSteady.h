// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#pragma once
// The camera holds still while the hero walks. It moves when the player turns it, or when something real is in the way.
// This file says how much it may move by itself, and how slowly: a step under his feet, a pillar beside him, a rope over
// his head. Without such rules the picture tips and jumps a little all the time, and the player feels ill.
//
// Each rule below stands alone. It takes plain numbers (a height, an angle, a time) and gives back the eased ones:
//   - a step or a stair is taken over a tenth of a second, not in one frame
//   - a test that fails for one frame moves nothing: it has to fail for a while first
//   - a thing that blocked the view lets go of the lens slowly
//   - the player's own look up or down stays where he left it
// Units: centimetres and degrees, seconds for the times. Plain C++ (Tests/LGCamSteadyTests.cpp). ULGCameraRig, ULGCameraGuard and
// ALGCameraManager use it in the game. lg.CamProbe 1 writes one line for each frame, and the numbers at the bottom are its limits.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>

namespace LGCore
{
	namespace CamSteady
	{
		// the camera code's ease: the share of the way covered in Dt for a half-life
		inline float Damp(float HalfLife, float Dt) { return 1.f - std::pow(2.f, -Dt / std::max(1e-4f, HalfLife)); }
		// an angle in -180..180 (a controller keeps -6 as 354)
		inline float Wrap(float Deg)
		{
			float D = std::fmod(Deg + 180.f, 360.f);
			if (D < 0.f) D += 360.f;
			return D - 180.f;
		}

		// 1. The pivot through a step. A frame's rise or drop on the ground beyond what the floor's own slope gives along the
		// move (a level floor: none; a stair's tread is level; the frame he goes onto or off a slope, anything between what
		// the floor he left and the floor he is on give) is a step: the pivot takes it over StepHalfLife instead of in one
		// frame. A slope is followed as it is (no lag walking up a ramp). In the air the eased part lets go fast, so a
		// jump, a fall and a swing are followed as they happen; the frame he lands is not a step. A move over TeleportCm in
		// one frame (a respawn, a checkpoint, a scene's cut) is taken whole.
		constexpr float StepHalfLife = 0.10f;
		constexpr float StepAirHalfLife = 0.04f;
		constexpr float StepMaxCm = 60.f;
		constexpr float TeleportCm = 150.f;
		struct FStep
		{
			float X = 0.f, Y = 0.f, Z = 0.f, Off = 0.f;
			bool bLive = false, bGround = false;
			// the floor's normal last frame
			float NX = 0.f, NY = 0.f, NZ = 1.f;
		};
		// the rise a floor with normal N gives along a move (DX, DY); 0 for no floor or one steeper than 60 degrees
		inline float Along(float NX, float NY, float NZ, float DX, float DY)
		{
			const float NL = std::sqrt(NX * NX + NY * NY + NZ * NZ);
			return NL > 1e-4f && NZ / NL > 0.5f ? -(NX * DX + NY * DY) / NZ : 0.f;
		}
		// the offset to add to the pivot's height this frame (eased minus raw: under him just after a step up, over him after
		// a step down, 0 on a level floor and in the air). N: the floor's normal (any length; ignored off the ground)
		inline float StepOffset(FStep& S, float X, float Y, float Z, bool bGrounded, float NX, float NY, float NZ, float Dt)
		{
			if (!S.bLive || !(Dt > 0.f))
			{
				S = FStep{ X, Y, Z, 0.f, true, bGrounded, NX, NY, NZ };
				return 0.f;
			}
			const float DX = X - S.X, DY = Y - S.Y, DZ = Z - S.Z;
			const bool bWasGround = S.bGround;
			const float PX = S.NX, PY = S.NY, PZ = S.NZ;
			S.X = X; S.Y = Y; S.Z = Z; S.bGround = bGrounded;
			S.NX = NX; S.NY = NY; S.NZ = NZ;
			if (std::fabs(DZ) > TeleportCm || std::sqrt(DX * DX + DY * DY) > TeleportCm)
			{
				S.Off = 0.f;
				return 0.f;
			}
			if (bGrounded && bWasGround)
			{
				const float A0 = Along(PX, PY, PZ, DX, DY), A1 = Along(NX, NY, NZ, DX, DY);
				const float Lo = std::min(A0, A1), Hi = std::max(A0, A1);
				S.Off -= DZ > Hi ? DZ - Hi : DZ < Lo ? DZ - Lo : 0.f;
				S.Off *= 1.f - Damp(StepHalfLife, Dt);
			}
			else S.Off *= 1.f - Damp(StepAirHalfLife, Dt);
			S.Off = std::clamp(S.Off, -StepMaxCm, StepMaxCm);
			if (std::fabs(S.Off) < 0.05f) S.Off = 0.f;
			return S.Off;
		}

		// 2. When the guard steps in. A view that fails its tests for under EngageAfterS is left alone (a pillar, a bell
		// rope or a lamp passing behind him); an urgent one is taken at once, as before: the lens inside his capsule or a
		// mesh, within UrgentHeadCm of his head, a boss in the fight, the player's own look-up.
		constexpr float EngageAfterS = 0.35f;
		constexpr float UrgentHeadCm = 75.f;
		inline float BadTime(float BadFor, bool bBad, float Dt) { return bBad ? BadFor + Dt : 0.f; }
		inline bool Engage(float BadFor, bool bBad, bool bUrgent) { return bBad && (bUrgent || BadFor >= EngageAfterS); }

		// 3. How the guard moves. Its turn and raise ease in over RaiseInS and home over HomeS (urgent: the old 0.12), and
		// its whole view is blended with the arm's (GuardInS in, GuardOutS out) so its first and last frames never jump.
		// (home over 0.25 s, not 0.45: on the b16 mandir walk each guard dip lasted 2.6-2.9 s, 1.7 s of it tilted 3
		// degrees or more, against 1.1-1.2 s and 0.8-1.0 s before lg.CamSteady; from a 20 degree raise 0.25 moves under 1.8
		// degrees a frame. And once the view it answers is fine again its raise and turn grow no further (RaiseHold): the
		// mandir's 34 s dip was bad for 0.24 s, and the raise went on growing for the 0.4 s it waits before going home)
		constexpr float RaiseInS = 0.25f, HomeS = 0.25f, UrgentEaseS = 0.12f;
		// the raise or turn to ease toward this frame: Want, or while the view is fine again and before home, no further out
		// than it is (Cur)
		inline float RaiseHold(float Cur, float Want, bool bBad, bool bHome)
		{
			if (bBad || bHome) return Want;
			return std::fabs(Want) > std::fabs(Cur) ? Cur : Want;
		}
		constexpr float GuardInS = 0.12f, GuardOutS = 0.22f;
		inline float GuardEase(bool bUrgent, bool bHome) { return bUrgent ? UrgentEaseS : bHome ? HomeS : RaiseInS; }
		// a 0..1 share eased toward 1 while on (at once when bAtOnce) and toward 0 while off
		inline float Mix(float M, bool bOn, bool bAtOnce, float InS, float OutS, float Dt)
		{
			if (bOn && bAtOnce) return 1.f;
			M += ((bOn ? 1.f : 0.f) - M) * Damp(bOn ? InS : OutS, Dt);
			return M < 0.005f ? 0.f : M > 0.995f ? 1.f : M;
		}

		// 4. The low-lens rule: its tries at the control pitch taken the short way round, at least Down below
		// level; the move eased in over R9InS, held R9HoldS after its reason passes, eased out over R9OutS; aimed at a
		// steady point on his axis at chest height (eased over R9AimS), never the chest bone that sways with each step.
		// camera2 (16 of the after runs' pops were this rule's): it eases in over 0.15 s, not 0.06 (a third of its move in
		// the first frame was a 2-7 degree pop); the try in use is tried first and kept while it still works (the rule flicked
		// between its 45 and 15 degree tries, 11-16 degrees in a frame, and back); the lens stands at a Down eased toward the
		// one found (R9DownS), and its reach along that line comes in at once and goes out over ArmOutS (the sweep's raw hit
		// moved it up to 1 m in a frame); and while the guard holds any share of the view it looks only for a lens inside a mesh
		// (its raised lens among the lamps and ropes, crowded or low, tripped the rule, which looked down a further 15-30 degrees
		// from it, to the band's -35 floor: the 27 degree dips; the guard's own search now leaves crowded places out)
		constexpr float R9InS = 0.15f, R9HoldS = 0.30f, R9OutS = 0.18f, R9AimS = 0.30f, R9DownS = 0.15f;
		inline float R9Pitch(float CtrlPitch, float Down) { return std::min(Wrap(CtrlPitch), -Down); }
		struct FR9
		{
			// DownNow: the eased Down the lens stands at (-1: none yet); Reach: the lens's eased reach from the pivot (-1: none)
			float Mix = 0.f, Hold = 0.f, Down = 15.f, DownNow = -1.f, Reach = -1.f;
		};
		// the order of this frame's tries: while the rule is on, the Down in use first, then 15, 30, 45; returns how many
		inline int R9Tries(const FR9& S, float Out[4])
		{
			int N = 0;
			if (S.Mix > 0.f) Out[N++] = S.Down;
			for (const float D : { 15.f, 30.f, 45.f })
				if (!(S.Mix > 0.f && D == S.Down)) Out[N++] = D;
			return N;
		}
		// bFound: the rule found a lens at Down this frame. True while the rule's lens should still be blended in
		inline bool R9Step(FR9& S, bool bFound, float Down, float Dt)
		{
			if (bFound) { S.Hold = R9HoldS; S.Down = Down; }
			else S.Hold = std::max(0.f, S.Hold - Dt);
			const bool bOn = S.Hold > 0.f;
			S.Mix = Mix(S.Mix, bOn, false, R9InS, R9OutS, Dt);
			if (S.Mix <= 0.f)
			{
				S.DownNow = S.Reach = -1.f;
				return false;
			}
			S.DownNow = S.DownNow < 0.f ? S.Down : S.DownNow + (S.Down - S.DownNow) * Damp(R9DownS, Dt);
			return true;
		}
		// may the rule look this frame: for any of its reasons, or only a lens inside a mesh (bInside) while the guard's view
		// holds any share of the picture
		inline bool R9MayLook(bool bReason, bool bInside, float GuardShare) { return bReason && (bInside || !(GuardShare > 0.f)); }

		// 5. The spring arm lets go slowly: pulled in by something, the lens comes in at once (no wall seen through), and
		// back out over ArmOutS once it has passed (the engine let go in one frame). Cur < 0: no history, take the target.
		constexpr float ArmOutS = 0.08f;
		inline float Reach(float Cur, float Target, float Dt)
		{
			if (Cur < 0.f || Target <= Cur) return Target;
			return Cur + (Target - Cur) * Damp(ArmOutS, Dt);
		}

		// 6. The camera manager's last clamp. A view clamped to the pitch band turns about his chest by the clamp's own
		// angle (TurnAbout: the shoulder's place kept, nothing jumps) and eases onto the line through his chest over
		// ClampHoldS while the clamp holds (the look the boss band was made for), and off it the same way after.
		constexpr float ClampHoldS = 0.12f;
		struct V3
		{
			double X = 0.0, Y = 0.0, Z = 0.0;
		};
		inline V3 Add(const V3& A, const V3& B) { return { A.X + B.X, A.Y + B.Y, A.Z + B.Z }; }
		inline V3 Sub(const V3& A, const V3& B) { return { A.X - B.X, A.Y - B.Y, A.Z - B.Z }; }
		inline V3 Mul(const V3& A, double K) { return { A.X * K, A.Y * K, A.Z * K }; }
		inline double Dot(const V3& A, const V3& B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }
		inline double Size(const V3& A) { return std::sqrt(Dot(A, A)); }
		inline V3 Lerp(const V3& A, const V3& B, double T) { return Add(A, Mul(Sub(B, A), T)); }
		constexpr double DegToRad = 3.14159265358979323846 / 180.0;
		// a view's forward vector (Unreal's FRotator(Pitch, Yaw, 0).Vector())
		inline V3 Forward(double PitchDeg, double YawDeg)
		{
			const double P = PitchDeg * DegToRad, Y = YawDeg * DegToRad;
			return { std::cos(P) * std::cos(Y), std::cos(P) * std::sin(Y), std::sin(P) };
		}
		// the lens on the line through the focus, Dist back along a view at Pitch, Yaw
		inline V3 OnLine(const V3& Focus, double YawDeg, double PitchDeg, double Dist) { return Sub(Focus, Mul(Forward(PitchDeg, YawDeg), Dist)); }
		// the lens turned about the focus as the view turns from FromPitch to ToPitch (about the level axis across the view
		// at Yaw), its distance from the focus then held in MinDist..MaxDist
		inline V3 TurnAbout(const V3& Lens, const V3& Focus, double YawDeg, double FromPitch, double ToPitch, double MinDist, double MaxDist)
		{
			const double Y = YawDeg * DegToRad, A = (ToPitch - FromPitch) * DegToRad;
			const V3 F{ std::cos(Y), std::sin(Y), 0.0 }, R{ -std::sin(Y), std::cos(Y), 0.0 }, U{ 0.0, 0.0, 1.0 };
			const V3 V = Sub(Lens, Focus);
			const double f = Dot(V, F), r = Dot(V, R), u = Dot(V, U);
			const double f2 = f * std::cos(A) - u * std::sin(A), u2 = f * std::sin(A) + u * std::cos(A);
			V3 W = Add(Add(Mul(F, f2), Mul(R, r)), Mul(U, u2));
			const double L = Size(W);
			if (L > 1e-6)
			{
				const double Want = std::clamp(L, MinDist, std::max(MinDist, MaxDist));
				W = Mul(W, Want / L);
			}
			return Add(Focus, W);
		}

		// 7. (a phone with Auto camera on) the vertical look's recenter (LGCore::PitchRecenter) brings a view the thumb
		// left above or below the rest band back only while Arin moves, RecenterMinCms or faster over the ground: a
		// view he tilted up at a murti or a ledge while standing stays where he put it.
		constexpr float RecenterMinCms = 100.f;
		inline bool RecenterNow(float GroundSpeedCms) { return GroundSpeedCms >= RecenterMinCms; }

		// 8. The gate (Tools/cam_steady_gate.py holds the same numbers; Tests/LGCamSteadyTests.cpp checks they agree).
		// On the probe's play frames: own tilt: the view's pitch less the control pitch (what the camera added by
		// itself; the player's and the bot's own look is not counted), taken the short way round; flat walk: on the
		// ground, moving at WalkMinCms or more, the capsule's height steady (its frame-to-frame change under
		// FlatCapsuleCm), no scene, no EYE or look-up, no drag in the last 2.5 s, no boss, no fall hold, no hit kick,
		// runs of WindowS or longer; a tilt episode: a run of flat-walk frames whose own tilt stands EpisodeDeg or more
		// off its WindowS centred mean. Passes when: flat walk lasted MinWalkS or more (else NOT PROVEN), its own
		// tilt's high-pass RMS is at most TiltRmsDeg, tilt episodes are at most EpisodesPerMin a minute of flat walk,
		// no play frame's own tilt jumps PopDeg or more against the median of the frames round it (5 frames), no ground
		// frame's pivot height jumps StepPopCm or more against the median round it. Why these: the rig's handheld drift
		// moves the pitch by at most 0.22 degrees and the lens by 0.6 cm, slowly, at the default shake (35%); the bob
		// band (1.4-2 Hz) of the mandir walk's clean stretches measured 0.08-0.19 degrees A step eased at StepHalfLife
		// moves the pivot 7 cm in its first frame at 30 fps for the highest step Arin climbs (35 cm), and 35 cm raw
		constexpr float GateWalkMinCms = 100.f, GateFlatCapsuleCm = 1.5f, GateWindowS = 1.0f, GateMinWalkS = 20.f;
		constexpr float GateTiltRmsDeg = 0.30f, GateEpisodeDeg = 2.0f, GateEpisodesPerMin = 0.5f;
		constexpr float GatePopDeg = 1.5f, GateStepPopCm = 8.f;
		// a pop must show against both this frame's control pitch and the last frame's (the view follows a look the
		// bot sets after the arm has ticked one frame late: 22 of ch2's 39 pops were that, none a jolt a player sees); and
		// reported, not judged: dips of the raw own tilt on the ground of GateDipDeg or more, each counted once, and the
		// seconds tilted GateTiltedDeg or more (what a player notices; the 1 s high-pass counted one dip two or three times)
		constexpr float GateDipDeg = 5.f, GateTiltedDeg = 3.f;

		// 9. camera2, the level answer (engine runs: with the rules above the mandir walk still tilted down 12-27
		// degrees four times in 22 s of flat walk, 7 gate episodes; each began with the guard taking the view at once, as for an
		// urgent view, and raising it 20 degrees, its smallest raise; the probe did not say which test had failed, gb= does now).
		// A play view (no boss, not his own look-up, not the giant framing, not in his capsule) whose lens is buried in a mesh,
		// crowded by two or more meshes, or has his head and his chest both hidden, is first answered along the arm's own line:
		// the lens comes in toward the pivot LevelStepCm at a time to the first place that is clear (not in a mesh or a wall's
		// face, not crowded, his head or his chest seen), no nearer his chest than LevelMinFocusCm (the camera manager's own
		// floor, which would push it back out) nor his head than the guard's near test, and the view keeps its turn: nothing
		// tilts. The arm's line from its pivot is the line the engine's own probe swept, so the lens never goes into a wall that
		// way (ULGCameraGuard::KeepOutOfWalls still checks it last). The place is held while the arm's own lens is still bad and
		// let back out over LevelOutS once it is fine. Only when the line has no clear place does the guard turn the view, and
		// then its search tries a 10 degree raise before 20 (SearchUps)
		constexpr float LevelStepCm = 25.f, LevelMinFocusCm = 150.f, LevelOutS = 0.15f;
		constexpr int LevelMaxTries = 8;
		// the reaches to try, nearest last: From less one step, two steps ... down to MinReach; returns how many
		inline int LevelTries(float From, float MinReach, float Out[LevelMaxTries])
		{
			int N = 0;
			for (float R = From - LevelStepCm; R >= MinReach - 0.01f && N < LevelMaxTries; R -= LevelStepCm) Out[N++] = R;
			return N;
		}
		// the reach along a line from the pivot (direction D, unit) past which it stands Want or more from a point (P: the pivot
		// less that point); 0 if the whole line is that far
		inline float ReachAtDistance(const double PX, const double PY, const double PZ, const double DX, const double DY, const double DZ, double Want)
		{
			const double B = PX * DX + PY * DY + PZ * DZ, C = PX * PX + PY * PY + PZ * PZ - Want * Want;
			const double Disc = B * B - C;
			return Disc <= 0.0 ? 0.f : static_cast<float>(std::max(0.0, -B + std::sqrt(Disc)));
		}
		struct FLevel
		{
			// the reach held along the arm's line (cm from the pivot; -1: none)
			float Reach = -1.f;
		};
		// a held reach let back out toward the arm's own (R0) while the arm's lens is fine; -1 once it is there
		inline float LevelOut(float Held, float R0, float Dt)
		{
			if (Held < 0.f || Held >= R0 - 1.f) return -1.f;
			return Held + (R0 - Held) * Damp(LevelOutS, Dt);
		}
		// the guard's search, when the level answer found nothing: its raises (and with no boss in steady play a 10 degree one
		// first, in place of 55, which only a boss fight needs), what a degree of raise costs against a cm of room and a degree
		// of turn (0.45: a turn round him beats a raise that clears as much), and what a crowded place (LensClutter 2 or more)
		// costs
		constexpr float SearchRaiseCost = 0.6f, SearchLevelRaiseCost = 1.0f, SearchClutterCost = 200.f;
		inline void SearchUps(bool bLevelPlay, float Out[4])
		{
			Out[0] = 0.f;
			Out[1] = bLevelPlay ? 10.f : 20.f;
			Out[2] = bLevelPlay ? 20.f : 40.f;
			Out[3] = bLevelPlay ? 40.f : 55.f;
		}

		// 10. the guard's lens along its own line comes in at once and goes out over ArmOutS (Reach, rule 5): its sweep
		// took the hit's distance whole each frame (the b16 after runs' lens jumps under G: 9 to 126 cm a frame). A lens put on
		// a rock's outside (swept back from the arm's end, the arm starting inside it) is taken as it is.
		// The guard's play state is cleared when the play view is not Arin's (a raise and a turn left from before a scene came
		// back whole at the next urgent step: the sthan, 16.7 degrees in a frame) and when his pivot moves TeleportCm in a
		// frame (a respawn), and then the spring arm's lag is let go too (the lens flew in from where he died, 11 m in 0.1 s,
		// with the low-lens rule still on from before: the b16 ch2 respawns' pops and tilt episodes)
		inline bool PivotJumped(double DX, double DY, double DZ) { return std::sqrt(DX * DX + DY * DY) > TeleportCm || std::fabs(DZ) > TeleportCm; }

		// 11. a lock-on's pivot rise (the look's LockRise, 30 cm in the Rimegorge) eases over LockRiseS instead of with
		// the lock itself (0.05 s half-life: 11.1 cm in the first frame at 30 fps, seen 9 times in the b16 ch2 run, two of them
		// steps the gate failed); 4.3 cm at 0.15
		constexpr float LockRiseS = 0.15f;
		inline float LockRiseMix(float Cur, float Want, float Dt) { return Cur + (Want - Cur) * Damp(LockRiseS, Dt); }

		// 12. the frame-keeping nudge measured on a steady point on his axis at chest height, eased over
		// NudgeAimS, and once it looks down it holds until that point is back at 40% of the half-frame (it let go at 50%, the
		// edge it starts at). b16 ch2: 110 of its 138 swings of the view on the ground had no probe flag, dips of up to 12
		// degrees with a turn of up to 10, standing in fights; that shape is this nudge's, most likely the chest bone that sways
		// with each blow crossing the 50% line (not proven: the probe had no flag for it; Z now).
		// ScY: the point on the screen (-1 bottom .. 1 top); TanV: the tangent of half the vertical field. Degrees, down < 0
		constexpr float NudgeAimS = 0.6f;
		inline float NudgeWantPitch(float ScY, float TanV, bool bWasDown)
		{
			if (ScY < -0.5f || (bWasDown && ScY < -0.4f)) return static_cast<float>(std::atan((ScY + 0.4f) * TanV) * 180.0 / 3.14159265358979323846);
			return 0.f;
		}

		// 14. small things do not push the camera. A lamp pillar, a rope, a bell, the tulsi, an urn or a banner is
		// see-through to every camera rule: the spring arm's probe passes it (ULGCameraGuard re-decides the arm's hit), it never
		// buries the lens, hides his head or crowds the lens, and while the lens stands in it or within SeeHideCm of it the
		// guard hides it (its collision for bodies stays). Walls, rock, the gate, floors and big props are real, as before.
		// Shape: the component's own box (its mesh's bounds times its scale) as half sizes, HZ along the local axis nearest
		// the world's up. Collision-only blockers (hidden actors: the mandir's lamp boxes) are see-through as posts, small
		// boxes and rods only; a visible prop also as a sheet (a cloth or banner, 3 cm or thinner) or by its mesh's name
		enum class ESee { Real, Post, Small, Rod, Sheet, Named };
		constexpr float SeePostHalfCm = 40.f, SeePostTallHalfCm = 300.f, SeeSmallHalfCm = 75.f, SeeRodHalfCm = 8.f, SeeRodSecondHalfCm = 12.f;
		constexpr float SeeSheetHalfCm = 3.f, SeeSheetMaxHalfCm = 750.f, SeeSlabHalfCm = 100.f, SeeNamedRadiusCm = 250.f, SeeThinRadiusCm = 1500.f;
		// (a pillar or a lamp pillar, both footprint halves 20-40 cm, upright and at least twice as
		// tall as wide, at least 2 m, is real: the arm stops at it, it is never hidden. A fence post, a rod or a bell stays see-through)
		constexpr float SeeColumnHalfCm = 20.f, SeeColumnTallHalfCm = 100.f;
		// (a see-through prop the lens stands in or within this of is hidden, and shown again SeeShowS after the lens left)
		constexpr float SeeHideCm = 30.f, SeeShowS = 0.4f;
		// never see-through, whatever its size: what is walked on, rock and stone, walls and buildings, doors and gates, a
		// murti or an altar (a small rock under 40 cm each way is a pebble: see-through)
		inline constexpr const char* SeeNeverWords[] = { "terrain", "ground", "floor", "landscape", "road", "path", "bridge", "stair", "step", "deck", "platform", "cliff", "wall", "hut", "house", "cabin", "ruin", "arch", "door", "gate", "statue", "murti", "altar", "lingam", "nandi", "prabhavali", "throne" };
		inline constexpr const char* SeeHardWords[] = { "rock", "boulder", "stone" };
		// small things by name, under SeeNamedRadiusCm (the second list only at the start of a word: "urn" is not "burnt")
		inline constexpr const char* SeeSmallWords[] = { "lamp", "bell", "diya", "lantern", "candle", "incense", "trishul", "plant", "fern", "flower", "tulsi", "basket", "sack", "barrel", "torch", "flame", "bowl", "kalash", "bucket", "vase" };
		inline constexpr const char* SeeSmallWordStarts[] = { "urn", "pot", "jar", "post", "pole" };
		// thin things by name, under SeeThinRadiusCm
		inline constexpr const char* SeeThinWords[] = { "rope", "chain", "banner", "flag", "cloth", "garland", "toran", "curtain", "wire", "string", "ribbon", "streamer" };
		inline std::string SeeLower(std::string S)
		{
			for (char& C : S) C = static_cast<char>(std::tolower(static_cast<unsigned char>(C)));
			return S;
		}
		template <std::size_t N> inline bool SeeHas(const std::string& S, const char* const (&Words)[N], bool bWordStart = false)
		{
			for (const char* Wd : Words)
				for (std::size_t At = S.find(Wd); At != std::string::npos; At = S.find(Wd, At + 1))
					if (!bWordStart || At == 0 || !std::isalpha(static_cast<unsigned char>(S[At - 1]))) return true;
			return false;
		}
		// MeshName: the static mesh's name; HX, HY, HZ: half sizes (cm), HZ the upright one; Radius: its bounds' sphere (cm);
		// bHiddenOwner: its actor is hidden in the game (collision only); bInstanced: an instanced mesh (foliage); bBody: a
		// pawn's or a skeletal actor's part
		inline ESee SeeKind(const std::string& MeshName, float HX, float HY, float HZ, float Radius, bool bHiddenOwner, bool bInstanced = false, bool bBody = false)
		{
			if (bInstanced || bBody || !(HX >= 0.f && HY >= 0.f && HZ >= 0.f)) return ESee::Real;
			const std::string N = SeeLower(MeshName);
			const float H[3] = { HX, HY, HZ };
			float S[3] = { HX, HY, HZ };
			std::sort(S, S + 3);
			const float Foot = std::max(H[0], H[1]);
			if (SeeHas(N, SeeNeverWords)) return ESee::Real;
			if (SeeHas(N, SeeHardWords)) return S[2] <= SeePostHalfCm ? ESee::Small : ESee::Real;
			if (std::min(H[0], H[1]) >= SeeColumnHalfCm && Foot <= SeePostHalfCm && HZ >= SeeColumnTallHalfCm && HZ >= 2.f * Foot) return ESee::Real;
			if (!bHiddenOwner && Radius <= SeeNamedRadiusCm && (SeeHas(N, SeeSmallWords) || SeeHas(N, SeeSmallWordStarts, true))) return ESee::Named;
			if (!bHiddenOwner && Radius <= SeeThinRadiusCm && SeeHas(N, SeeThinWords)) return ESee::Named;
			if (Foot <= SeePostHalfCm && HZ <= SeePostTallHalfCm && HZ >= Foot) return ESee::Post;
			if (S[2] <= SeeSmallHalfCm) return ESee::Small;
			if (S[0] <= SeeRodHalfCm && S[1] <= SeeRodSecondHalfCm && Radius <= SeeThinRadiusCm) return ESee::Rod;
			// (a sheet standing or hanging, not a slab lying flat: a floor's skin is never one)
			const bool bSlab = HZ <= SeeSheetHalfCm && std::min(H[0], H[1]) > SeeSlabHalfCm;
			if (!bHiddenOwner && S[0] <= SeeSheetHalfCm && S[2] <= SeeSheetMaxHalfCm && !bSlab) return ESee::Sheet;
			return ESee::Real;
		}
		inline bool SeeThrough(ESee K) { return K != ESee::Real; }
		inline const char* SeeName(ESee K)
		{
			switch (K) { case ESee::Post: return "post"; case ESee::Small: return "small"; case ESee::Rod: return "rod"; case ESee::Sheet: return "sheet"; case ESee::Named: return "named"; default: return "real"; }
		}
		// the lens within SeeHideCm of a see-through prop's box (its world box's corners: Min, Max): it is hidden
		inline bool SeeLensIn(const V3& L, const V3& Min, const V3& Max, float Margin = SeeHideCm)
		{
			return L.X >= Min.X - Margin && L.X <= Max.X + Margin && L.Y >= Min.Y - Margin && L.Y <= Max.Y + Margin && L.Z >= Min.Z - Margin && L.Z <= Max.Z + Margin;
		}
		// (a see-through prop
		// that stands between the final lens and both his head and his chest is hidden only after this long, for every cover,
		// the thumb's turn and EYE's alike: a prop he swings past stays drawn, one he stops behind still goes, until neither is
		// behind it for SeeShowS)
		constexpr float SeeCoverLookS = 1.2f;
		// (the near fade takes only a thin prop within NearLineCm of the line from the lens
		// to his chest or head, and short of him by NearBeforeHimCm; nothing beside, past or behind the lens)
		constexpr float NearLineCm = 15.f, NearBeforeHimCm = 40.f;
		// (two-sided foliage and cloth, the grass clumps, fir saplings, ferns and Plane_7's cloth, stay
		// see-through and the arm passes into them; a lens inside one shows a screen of leaves, not its back faces. Such a
		// soft prop, by its mesh's name or a two-sided material, is hidden once the lens has stood inside its core for
		// SoftLensInS, and drawn again SeeShowS after the lens left it by 10 cm. Never a lamp, a bell or a garland, which would blink for a lens near their box)
		inline constexpr const char* SoftWords[] = { "grass", "fern", "plant", "fir-", "fir_", "sapling", "bush", "shrub", "leaf", "leaves", "foliage", "tulsi", "reed", "hedge", "cloth", "curtain", "banner", "flag", "plane" };
		constexpr float SoftLensInS = 0.1f, SoftCoreShare = 0.8f, SoftMinHalfCm = 15.f;
		inline bool SeeSoft(const std::string& MeshName, bool bTwoSided)
		{
			const std::string N = SeeLower(MeshName);
			if (SeeHas(N, SeeNeverWords) || SeeHas(N, SeeHardWords) || ((SeeHas(N, SeeSmallWords) || SeeHas(N, SeeThinWords)) && !SeeHas(N, SoftWords))) return false;
			return bTwoSided || SeeHas(N, SoftWords, true);
		}
		// the lens inside a soft prop's core: its mesh's own box (local space, Min..Max), each half shrunk to SoftCoreShare
		// but never thinner than SoftMinHalfCm (a cloth's 1 cm), widened by Margin for the release
		inline bool SoftLensIn(const V3& LocalLens, const V3& Min, const V3& Max, float Margin = 0.f)
		{
			const double C[3] = { 0.5 * (Min.X + Max.X), 0.5 * (Min.Y + Max.Y), 0.5 * (Min.Z + Max.Z) }, H[3] = { 0.5 * (Max.X - Min.X), 0.5 * (Max.Y - Min.Y), 0.5 * (Max.Z - Min.Z) }, P[3] = { LocalLens.X, LocalLens.Y, LocalLens.Z };
			for (int I = 0; I < 3; ++I)
				if (std::fabs(P[I] - C[I]) > std::max(H[I] * SoftCoreShare, static_cast<double>(SoftMinHalfCm)) + Margin) return false;
			return true;
		}
		// a segment through a box (the prop's own space: a mesh no ray can meet)
		inline bool SegInBox(const V3& A, const V3& B, const V3& Min, const V3& Max)
		{
			const double P[3] = { A.X, A.Y, A.Z }, D[3] = { B.X - A.X, B.Y - A.Y, B.Z - A.Z }, Lo[3] = { Min.X, Min.Y, Min.Z }, Hi[3] = { Max.X, Max.Y, Max.Z };
			double T0 = 0.0, T1 = 1.0;
			for (int I = 0; I < 3; ++I)
			{
				if (std::fabs(D[I]) < 1e-9)
				{
					if (P[I] < Lo[I] || P[I] > Hi[I]) return false;
					continue;
				}
				const double U0 = (Lo[I] - P[I]) / D[I], U1 = (Hi[I] - P[I]) / D[I];
				T0 = std::max(T0, std::min(U0, U1));
				T1 = std::min(T1, std::max(U0, U1));
				if (T0 > T1) return false;
			}
			return true;
		}

		// 15. every rule's move of the play view eased in and out, at most GovLensCapCm and GovTurnCapDeg a frame.
		// The camera manager's last word (ALGCameraManager::DoUpdateCamera) holds the view's offset from the plain view (the
		// arm at the player's look, the band's pitch, no collision: ULGCameraGuard::Govern) to what the rules made of it, and
		// moves that offset toward the rules' with a speed that grows by GovLensAccel / GovTurnAccel a second (eased in), at
		// most GovLensCmS / GovTurnDegS (4 cm and 1 degree a frame at 30 fps), and slows on the braking curve sqrt(2 A d) as it
		// arrives (eased out). The guard's raise, its turn, the low-lens rule, the level answer, the nudge, the arm's let-go
		// and the band clamp all go through it. Not through it: a true lens-in-wall emergency (the governed lens inside
		// scenery, behind it from the pivot or inside him: the rules' lens is taken whole and its offset starts again from
		// rest there, GovLensNow; the turn stays governed: a wall moves the lens, never the aim), and the views it stands down for (a boss near, EYE and the look-up, a scene or a blend, a fall, the giant
		// framing, a scene's hand-off). In the air and under a spoken line's framing it governs loose (GovLooseMul times the
		// speeds, the accelerations and the caps: off flat ground the rules' view must not lag), and so lets go of an offset it
		// holds as he jumps over, never in one frame
		constexpr float GovLensCmS = 120.f, GovLensAccel = 480.f, GovLensCapCm = 4.f;
		constexpr float GovTurnDegS = 30.f, GovTurnAccel = 120.f, GovTurnCapDeg = 1.f;
		constexpr float GovLooseMul = 3.f;
		// one governed value: X toward Want, its speed V (per second) eased in by Accel, at most VMax and Cap a frame, slowing
		// on the braking curve; never past Want. Returns the move made this frame
		inline float GovStep(float& X, float& V, float Want, float Dt, float VMax, float Accel, float Cap)
		{
			const float T = std::max(1e-4f, Dt);
			const float D = Want - X;
			// (the braking curve a frame at a time: the speed that stops at Want slowing by Accel each frame)
			const float Half = 0.5f * Accel * T;
			const float Brake = std::sqrt(Half * Half + 2.f * Accel * std::fabs(D)) - Half;
			const float VWant = (D >= 0.f ? 1.f : -1.f) * std::min(VMax, Brake);
			V += std::max(-Accel * T, std::min(Accel * T, VWant - V));
			const float StepCap = std::min(Cap, VMax * T);
			float Step = std::max(-StepCap, std::min(StepCap, V * T));
			if ((D >= 0.f && Step > D) || (D <= 0.f && Step < D)) Step = D;
			X += Step;
			V = Step / T;
			return Step;
		}
		// the same for a point (the lens's offset): along the line to Want
		inline float GovStep3(V3& X, V3& V, const V3& Want, float Dt, float VMax, float Accel, float Cap)
		{
			const float T = std::max(1e-4f, Dt);
			const V3 D = Sub(Want, X);
			const double Dl = Size(D);
			const double Half = 0.5 * Accel * T;
			const float Brake = static_cast<float>(std::sqrt(Half * Half + 2.0 * Accel * Dl) - Half);
			const V3 VWant = Dl > 1e-6 ? Mul(D, std::min(VMax, Brake) / Dl) : V3{ 0.0, 0.0, 0.0 };
			V3 Dv = Sub(VWant, V);
			const double Dvl = Size(Dv);
			if (Dvl > Accel * T) Dv = Mul(Dv, Accel * T / Dvl);
			V = Add(V, Dv);
			V3 Step = Mul(V, T);
			const double Sl = Size(Step), StepCap = std::min(Cap, VMax * T);
			if (Sl > StepCap) Step = Mul(Step, StepCap / Sl);
			// (arrived: never past it)
			if (Size(Step) >= Dl) Step = D;
			X = Add(X, Step);
			V = Mul(Step, 1.0 / T);
			return static_cast<float>(Size(Step));
		}
		struct FGov
		{
			// the lens's offset from the plain view's (cm, in the plain view's own frame: forward, right, up; held in world axes
			// a lens 100 cm in along the arm stood 45 cm off as the player turned at 90 degrees a second) and the view's pitch
			// and yaw offsets (degrees), each with its speed; bOn: governing (false: the next frame starts from the rules'
			// offset, nothing jumps)
			V3 Lens{ 0.0, 0.0, 0.0 }, LensV{ 0.0, 0.0, 0.0 };
			float Pitch = 0.f, PitchV = 0.f, Yaw = 0.f, YawV = 0.f;
			bool bOn = false;
		};
		// a true lens-in-wall emergency: the rules' lens whole, from rest (after Govern's step, which keeps the turn's)
		inline void GovLensNow(FGov& Gov, const V3& WantLens)
		{
			Gov.Lens = WantLens;
			Gov.LensV = V3{ 0.0, 0.0, 0.0 };
		}
		// the least of the way from the governed lens to the rules' that Clear(share of it) lets pass, in eighths; 1: whole.
		// While the lens stands off the plain view to go round a solid thing, a wall that comes within the governor's 12 cm of it asks
		// for that much and no more (the village tours: he ran from behind a post into a house, and the lens went 37 and 44
		// cm in one frame, eight times what cleared the wall)
		constexpr int GovLeastSteps = 8;
		template <typename F> inline float GovLeast(F&& Clear)
		{
			for (int K = 1; K < GovLeastSteps; ++K)
				if (Clear(static_cast<float>(K) / GovLeastSteps)) return static_cast<float>(K) / GovLeastSteps;
			return 1.f;
		}
		// a frame: the rules' offsets in, the governed ones out (Gov holds them). bEmergency: the rules' view is taken whole;
		// Mul: the speeds, accelerations and caps times this (1 on flat ground, GovLooseMul in the air)
		inline void Govern(FGov& Gov, const V3& WantLens, float WantPitch, float WantYaw, float Dt, bool bEmergency, float Mul = 1.f)
		{
			if (!Gov.bOn || bEmergency)
			{
				Gov.Lens = WantLens;
				Gov.Pitch = WantPitch;
				Gov.Yaw = WantYaw;
				Gov.LensV = V3{ 0.0, 0.0, 0.0 };
				Gov.PitchV = Gov.YawV = 0.f;
				Gov.bOn = true;
				return;
			}
			const float M = std::max(1.f, Mul);
			GovStep3(Gov.Lens, Gov.LensV, WantLens, Dt, M * GovLensCmS, M * GovLensAccel, M * GovLensCapCm);
			GovStep(Gov.Pitch, Gov.PitchV, WantPitch, Dt, M * GovTurnDegS, M * GovTurnAccel, M * GovTurnCapDeg);
			// (the yaw the short way round)
			const float Yw = Gov.Yaw + Wrap(WantYaw - Gov.Yaw);
			GovStep(Gov.Yaw, Gov.YawV, Yw, Dt, M * GovTurnDegS, M * GovTurnAccel, M * GovTurnCapDeg);
			Gov.Yaw = Wrap(Gov.Yaw);
		}
		// a view's frame (Unreal's FRotator(Pitch, Yaw, 0)): a vector from the world's axes into forward, right, up and back
		inline V3 ToView(const V3& D, double PitchDeg, double YawDeg)
		{
			const double P = PitchDeg * DegToRad, Y = YawDeg * DegToRad;
			return { Dot(D, Forward(PitchDeg, YawDeg)), Dot(D, V3{ -std::sin(Y), std::cos(Y), 0.0 }), Dot(D, V3{ -std::sin(P) * std::cos(Y), -std::sin(P) * std::sin(Y), std::cos(P) }) };
		}
		inline V3 FromView(const V3& L, double PitchDeg, double YawDeg)
		{
			const double P = PitchDeg * DegToRad, Y = YawDeg * DegToRad;
			return Add(Add(Mul(Forward(PitchDeg, YawDeg), L.X), Mul(V3{ -std::sin(Y), std::cos(Y), 0.0 }, L.Y)), Mul(V3{ -std::sin(P) * std::cos(Y), -std::sin(P) * std::sin(Y), std::cos(P) }, L.Z));
		}
		// (verify) Arin kept in the frame: the lens and the aim are governed apart, and a lens taken at once (an
		// emergency) or a big swing of the guard's left the governed aim 30-100 degrees off him for up to 4 s in the b16 ch2
		// replay (158.80), 0.4 s in ch1's and the sthan's. Where the governed view has his steady point past GovKeepXY of the
		// half frame (or past where the rules' own view has it, if that is further) the aim turns toward the view that puts it
		// back on that line, GovKeepDegS on top of the governor's own turn; past GovEdgeXY it is put back on that line at once
		constexpr float GovKeepXY = 0.62f, GovEdgeXY = 0.85f, GovKeepDegS = 30.f;
		// the aim turned just enough to have a point no further out than LimX, LimY of the half frame: the yaw first, the pitch
		// as it is (a lens at his side needs a turn, not a tilt), then both if he is still over or under it. D: the point less
		// the lens; Pitch, Yaw: the view's, turned in place; true when it turned them
		inline bool GovAimAt(const V3& D, float& Pitch, float& Yaw, double TanH, double TanV, double LimX, double LimY)
		{
			const double Dl = Size(D), Dh = std::hypot(D.X, D.Y), To = std::atan2(D.Y, D.X);
			if (Dl < 1.0 || TanH <= 0.0 || TanV <= 0.0) return false;
			// (beside or behind the lens: the side it is on, past the limit)
			auto Seen = [&](double& X, double& Y)
			{
				const V3 L = ToView(D, Pitch, Yaw);
				const double F = std::max(L.X, 0.02 * Dl);
				X = L.Y / (F * TanH);
				Y = L.Z / (F * TanV);
				return L.X > 0.02 * Dl;
			};
			double X = 0.0, Y = 0.0;
			bool bFront = Seen(X, Y), bTurned = false;
			if ((!bFront || std::fabs(X) > LimX + 1e-6) && Dh > 1.0)
			{
				const double P = Pitch * DegToRad, K = LimX * TanH, R = Dh * std::sqrt(1.0 + K * K * std::cos(P) * std::cos(P));
				const double A = std::atan(K * std::cos(P)) + std::asin(std::clamp(K * std::sin(P) * D.Z / R, -1.0, 1.0));
				Yaw = Wrap(static_cast<float>((To - (X >= 0.0 ? A : -A)) / DegToRad));
				bTurned = true;
				bFront = Seen(X, Y);
			}
			if (bFront && std::fabs(X) <= LimX + 1e-3 && std::fabs(Y) <= LimY + 1e-6) return bTurned;
			// the level view (no roll) that shows D at (C, B) of the half frame's tangents
			const double C = std::clamp(X, -LimX, LimX) * TanH, B = std::clamp(Y, -LimY, LimY) * TanV, K = std::sqrt(1.0 + B * B);
			const double P = std::asin(std::clamp(std::sqrt(1.0 + B * B + C * C) * (D.Z / Dl) / K, -1.0, 1.0)) - std::atan(B);
			Pitch = static_cast<float>(P / DegToRad);
			Yaw = Wrap(static_cast<float>((To - std::atan2(C, std::cos(P) - std::sin(P) * B)) / DegToRad));
			return true;
		}
		// RulesX, RulesY: where the rules' view has the point; Mul: the governor's (GovLooseMul in the air)
		inline bool GovKeepFrame(const V3& D, float& Pitch, float& Yaw, double TanH, double TanV, double RulesX, double RulesY, float Dt, float Mul = 1.f)
		{
			const double X = std::fabs(RulesX), Y = std::fabs(RulesY);
			const bool bEdge = GovAimAt(D, Pitch, Yaw, TanH, TanV, std::max<double>(GovEdgeXY, X), std::max<double>(GovEdgeXY, Y));
			float P = Pitch, Q = Yaw;
			if (!GovAimAt(D, P, Q, TanH, TanV, std::max<double>(GovKeepXY, X), std::max<double>(GovKeepXY, Y))) return bEdge;
			const float Cap = std::max(1.f, Mul) * std::min(GovTurnCapDeg, GovKeepDegS * std::max(0.f, Dt));
			Pitch += std::max(-Cap, std::min(Cap, P - Pitch));
			Yaw = Wrap(Yaw + std::max(-Cap, std::min(Cap, Wrap(Q - Yaw))));
			return true;
		}
		// (verify) the governed lens on its way across (a guard's swing of 100 degrees and more, the straight line
		// between) no nearer his steady point than the camera manager's own floor, GovFloorCm, or than the rules' lens where
		// that stands nearer. And a rules' lens taken at once that stands within GovCloseCm is taken with its aim: so close up
		// the aim that keeps him in the frame turns as far as the rules' own
		constexpr float GovFloorCm = 150.f, GovCloseCm = 75.f;
		inline V3 GovFloor(const V3& Lens, const V3& Point, double RulesDist)
		{
			const V3 D = Sub(Lens, Point);
			const double L = Size(D), Min = std::min<double>(GovFloorCm, RulesDist);
			return L >= Min || L < 1e-3 ? Lens : Add(Point, Mul(D, Min / L));
		}

		// 16. camera4 (227 zoom jumps in Chapter II against camera2's 147 and 327 in Chapter III against 193, a zoom
		// jump being a ground frame with the control still whose lens moves 8 cm or more nearer to or further from the
		// arm's pivot). 180 and 268 of them were the spring arm's own lag (CameraLagSpeed 15: at 30 fps the lens closes
		// a third of the gap to his pivot each frame), which the governor held the view to: a blow's step moved him
		// 27.0 cm in a frame and left the lens 14.7 cm further from him that frame and 10.0 the next (ch2 31.70 s), the
		// end of a run brought it back in 12.8 and 8.3 cm (24.37 s), a hit's freeze held it and then let it go 16.5 and
		// 10.4 cm (52.72 s). Before camera3 most of the first kind was taken up by accident: rule 5 measures the arm's
		// reach from his unlagged pivot and let it out over ArmOutS (the same step in b16: 3.7 cm), and the governor,
		// holding the lens to the arm's own, gave it back whole. The rule: the governor's plain view follows him along
		// the arm. Its lens stands on the line from his pivot (where he is this frame) through the arm's own lens, at
		// the arm's own length (that lens's distance from the lagged pivot), so what the lag adds to or takes from the
		// lens's distance is part of the governed offset, eased in and out at 4 cm a frame like every rule's move: a
		// step, a roll, a knock, a run's start and stop and a hit's freeze no longer change his size in the frame in
		// one frame, and a long run still lets the lens fall back by the lag's own length. Across the arm the lag is as
		// it was (FollowLens moves the lens along that line only). An emergency still takes the rules' lens whole. Not
		// where the governor stands down (a boss near, EYE, a scene: the arm's lag there is as it was), and not the
		// rig's own changes of the arm's length (its fight, explore and sprint lengths, a hit's 16 % punch-in): those
		// reach the lens as the rig eases them. lg.CamFollow (needs lg.CamGovern), 1 by default; the probe's fo= is the
		// lag along the arm taken into the offset this frame (cm)
		inline V3 FollowLens(const V3& ArmLens, const V3& LaggedPivot, const V3& Pivot)
		{
			const V3 Line = Sub(ArmLens, Pivot);
			const double Now = Size(Line), Own = Size(Sub(ArmLens, LaggedPivot));
			// (a lens at his pivot has no line to move along)
			if (Now < 1.0 || Own < 1.0) return ArmLens;
			return Add(Pivot, Mul(Line, Own / Now));
		}
		// what the lag adds to the lens's distance from his pivot this frame (cm; over 0: left behind as he moves away)
		inline float FollowLagCm(const V3& ArmLens, const V3& LaggedPivot, const V3& Pivot)
		{
			return static_cast<float>(Size(Sub(ArmLens, Pivot)) - Size(Sub(ArmLens, LaggedPivot)));
		}

		// 17. camera5 (at 848.736 s the view's own tilt moved 19.50 degrees and the lens 301 cm in one frame, at
		// 867.923 s 9.58 degrees and 289 cm, and for 0.37 s from 867.52 s his head was out of the frame). Both are the
		// 14th frame after a retry at the Thornwarden's arena. A defeat's respawn destroys the wave
		// (ALGChapterDirector::Respawn), the giant with it, and the giant's own framing eases out by its weight, a
		// GiantHalfLife half-life: 0.94 on the respawn's frame and over GiantHoldW for ten frames, its lens and its
		// turn still those of the place he died, 7 to 14 m back (the view stood 15 to 138 degrees off his look in b31's
		// three retries). Over GiantHoldW the framing stands in for the guard's rules, so rule 10's respawn cut was
		// held off on the one frame it can fire, and the play state, the arm's lag and that stale lens all flew in
		// together through him. Half a second later (the retry beat's "time": 0.5) the giant is spawned again 13 m
		// ahead with the weight at 0.40: the guard takes its boss view at once (urgent) from wherever that flight
		// stood. The same frame moved the lens 143 to 369 cm in all twelve Thornwarden retries of the four cameras'
		// runs (b28c2, b26, b31); how far the view tilted with it (0 to 19.7 degrees) went with where the flight stood
		// and whether the camera manager's twice-a-second boss mark was still on. The rule: a giant's framing with no
		// giant left is let go at once on the frame his pivot moves TeleportCm (the respawn): weight 0, its lens and
		// turn forgotten, so rule 10 clears the play state and takes the arm's own end that frame, as at every other
		// respawn, under the retry's black. The giant spawned again then eases in from weight 0 as at the first meeting
		// (827.65-827.85 s, its first seven frames: the lens's distance from his pivot 4.5 cm and the pitch 0.13
		// degrees a frame at most, 6.4 % of the way a frame; the boss band's clamp that starts after them is the camera
		// manager's own and as it was). A giant still there when his pivot jumps (its blows and grabs move him 1.7 to
		// 2.6 m in a frame) keeps its framing. The camera manager looks for a boss again on the same frame, so the
		// frames after a retry are marked and judged as the plain play they are. lg.CamRetryCut, 1 by default (0:
		// camera4)
		constexpr float GiantHalfLife = 0.35f;
		constexpr float GiantHoldW = 0.5f;
		inline bool GiantLetGo(bool bGiant, bool bPivotJumped) { return !bGiant && bPivotJumped; }
		inline float GiantWeight(float W, bool bGiant, float Dt) { return W + ((bGiant ? 1.f : 0.f) - W) * Damp(GiantHalfLife, Dt); }

		// 18. r1049 (phone 168: Mardun went out of the picture when Arin came close, the finisher too): a
		// giant whole in the frame, crest to knees. HeadDeg/KneeDeg are the elevations (degrees) of his top and his knees
		// from the lens; the pitch is moved the least that puts both GiantEdgeDeg inside the frame's top and bottom edges;
		// when both cannot fit, the head wins
		constexpr float GiantEdgeDeg = 3.f, GiantKneeShare = 0.28f;
		inline float HalfVDeg(float HFovDeg, float Aspect)
		{
			return static_cast<float>(std::atan(std::tan(HFovDeg * 0.5 * DegToRad) / std::max(0.1f, Aspect)) / DegToRad);
		}
		inline float GiantFitPitch(float Pitch, float HeadDeg, float KneeDeg, float HalfV, float Edge)
		{
			const float Lo = HeadDeg - (HalfV - Edge), Hi = KneeDeg + (HalfV - Edge);
			return Lo <= Hi ? std::clamp(Pitch, Lo, Hi) : Lo;
		}

		// 19. camera6. Every flat-walk frame tilted a degree or more carried R, G or Z, in four stretches, each the
		// first second of a walk he sets off on with something real just behind the lens: the gate (26.17 s and 73.47
		// s) and, since pillars stop the arm, the lamp pillars R2 (36.13 s) and C7 (48.27 s). The spring arm comes in
		// for 0.37 to 0.53 s and what each rule tests is wrong for a few frames of that: two or more meshes round the
		// lens for 2 frames (the low-lens rule: a 9.3 and a 10.9 degree dip, the rule on for 1.63 and 1.67 s), the lens
		// 72 cm from his head for 1 frame (the guard, at once: 12.5 degrees down, on for 3.5 s), his chest low in the
		// frame for under 0.3 s (the nudge: 3.5 degrees, 0.9 s). Each answer is eased in and held and goes through the
		// governor at a degree a frame, so it arrives after its reason has gone: all a player sees of it is the dip.
		// Rule 2 already leaves a view bad for under EngageAfterS alone ("a pillar passing behind him"); these three
		// went round it. The rule: while something real has the spring arm pulled in and for PassArmS after it lets go,
		// in the level answer's play (no boss, not his own look-up, not the giant framing) with no foe within the rig's
		// fight range, a reason must hold PassAfterS before the low-lens rule looks or the nudge tilts the view down,
		// and a lens near his head is not urgent by that alone (his capsule and a mesh still are): it waits
		// EngageAfterS like every other bad view. A rule already on keeps its answer without waiting again. Everywhere
		// else (a fight, a boss, a lens the arm did not bring in: the briars that answer only the props channel, a low
		// lens on a slope) and for the nudge's turn left and right every rule is as it was. lg.CamPass, 1 by default
		// (0: camera5); the probe's P marks a frame on which one of the three was held off
		constexpr float PassAfterS = EngageAfterS;
		// (the arm's own let-go eases over ArmOutS, 0.3 s to the last centimetres, and the level answer's over LevelOutS: the
		// rules read a lens still on its way out for that long after the arm's probe is free)
		constexpr float PassArmS = 0.6f;
		// the seconds since something real last had the spring arm pulled in (0 while it has; PassNever: not yet)
		constexpr float PassNever = 1000.f;
		inline float ArmAgo(float Ago, bool bPulled, float Dt) { return bPulled ? 0.f : std::min(PassNever, Ago + std::max(0.f, Dt)); }
		// is this frame the arm's passing thing: the level answer's play, no fight, the arm in now or within PassArmS
		inline bool PassCalm(bool bLevelPlay, bool bFight, float ArmAgoS) { return bLevelPlay && !bFight && ArmAgoS <= PassArmS; }
		// has a reason that has held For seconds waited long enough to be answered (at once when the frame is not PassCalm's)
		inline bool PassWaited(float For, bool bCalm) { return !bCalm || For >= PassAfterS; }
		// the low-lens rule: may it look this frame. Its reason has held ReasonFor (BadTime); a rule still holding its answer
		// (found within R9HoldS) does not wait again
		inline bool R9Waited(const FR9& S, float ReasonFor, bool bCalm) { return S.Hold > 0.f || PassWaited(ReasonFor, bCalm); }
		// the guard: is a lens this near his head urgent by that alone
		inline bool HeadUrgent(float HeadCm, bool bCalm) { return !bCalm && HeadCm < UrgentHeadCm; }
		// the nudge's downward turn (Want, degrees, down < 0; NudgeWantPitch): wanted for LowFor seconds; one already looking
		// down (bWasDown) is kept
		inline float NudgePassPitch(float Want, float LowFor, bool bCalm, bool bWasDown) { return Want < 0.f && !bWasDown && !PassWaited(LowFor, bCalm) ? 0.f : Want; }

		// 20. camera7. Nothing
		// solid is hidden in play any more, by any rule: the lens goes round it. What still goes is a soft prop (leaves, cloth)
		// the lens stands inside of (SoftLensIn).
		// Not by making small things real to the arm again: each post that passes behind him would pull the lens in and let it out (the view pumps), so the arm still passes them. The view's last stage in play
		// (ULGCameraGuard::SolidLens) looks at the view the other rules made, the plain one:
		//   - his head and his chest and one side of it all behind something drawn for SolidCoverS (a post passing behind him
		//     as he walks is over in 0.1-0.3 s: no move), or the lens in or against a solid thing for SolidInS;
		//   - then the nearest clear place, the cheapest first (SolidTries): a small turn about him, a bigger one, a raise over
		//     something low, in along the arm only when none of those will do, never nearer his head than SolidMinCm;
		//   - reached at SolidLensCmS and SolidTurnDegS at most, eased in and out (SolidEase), under the governor's own caps, so
		//     the governor passes it on as it is and a boss fight, where the governor stands down, has no jump either;
		//   - held while the plain view is still covered, and eased home once that has had room for SolidHomeS (nothing cheaper is
		//     looked for in that second; home at once if the place it holds closes, or if none had been taken yet);
		//   - while the view is being turned faster than SolidTurnsDegS (his thumb on the look stick, or the follow) no new place is
		//     taken: the post is out of the picture by itself in 0.3 s, and going round it meanwhile sped his own turn up and
		//     slowed it down (the first tour: 60 degrees a second on the stick, 48 to 81 on the screen). A cover that
		//     lasts SolidTurnCoverS through the turn is gone round all the same. A place it holds goes home as soon as the plain
		//     view has room, at SolidTurnShare of his turn, where it is not told from it.
		// The turn is about the arm's pivot with the aim turned the same angle (SolidPlace): he keeps his place on the screen.
		// With EYE or the look-up the view is the player's: never turned for a cover, only a lens resting in a solid comes in
		// along its arm. lg.CamSolid, 1 by default (0: camera6, the hides as they were); the probe's O marks a frame it moved
		constexpr float SolidCoverS = 0.6f, SolidInS = 0.25f, SolidHomeS = 1.f, SolidLeak = 2.f, SolidSearchS = 0.15f;
		// room: round the lens and round the lines to his head and chest at the place it goes to, and at the place it holds
		// (SolidSeeCm: round those lines at a new place, so that his shoulder is clear of the post's edge too)
		constexpr float SolidRoomCm = 12.f, SolidSeeCm = 15.f, SolidKeepCm = 6.f, SolidAgainstCm = 10.f, SolidShortCm = 40.f;
		constexpr float SolidSideCm = 14.f, SolidMinCm = 150.f, SolidOwnMinCm = 60.f;
		// room from walls and the rest of what is real to the arm: at a new place, at the one it holds. The governor takes a lens
		// within 12 cm of a wall for an emergency and the rules' lens whole: one 38 cm step in the second tour, a place held 6 cm
		// off a wall as he ran into another (the arm's own ball: 20 cm)
		constexpr float SolidWallCm = 16.f, SolidWallKeepCm = 12.5f;
		constexpr float SolidLensCmS = 110.f, SolidLensAccel = 440.f, SolidTurnDegS = 28.f, SolidTurnAccel = 112.f;
		// the way from one clear place to the next past something real: the lens stops before it on its line from the pivot. The
		// answer is the share of that line kept (1: all of it). Free, PlainFree: how much of the line is free, and of the plain
		// view's own: what the plain view itself passes or stops at is no news, so the stage leaves home without a step. In and
		// out at SolidShareCmS at most, out no faster than the arm lets go. (It came in at once, against nothing: 14 cm in a frame
		// as he looked round by the mandir's bell and 7 on its lane; with EYE the governor caps nothing)
		constexpr float SolidShareCmS = 120.f, SolidShareMin = 0.35f;
		inline float SolidShare(float Cur, float Free, float PlainFree, float LineCm, float Dt)
		{
			const float Want = std::clamp(Free / std::max(0.01f, std::min(1.f, PlainFree)), SolidShareMin, 1.f);
			const float Cap = SolidShareCmS * std::max(0.f, Dt) / std::max(1.f, LineCm);
			if (Want < Cur) return std::max(Want, Cur - Cap);
			const float Out = std::min(Want, Cur + std::min(Cap, (Want - Cur) * Damp(ArmOutS, Dt)));
			return Want >= 1.f && (1.f - Out) * LineCm < 0.5f ? 1.f : Out;
		}
		constexpr float SolidTurnsDegS = 25.f, SolidTurnShare = 0.33f, SolidTurnCoverS = 1.2f;
		// with nothing in the way and the plain view on the screen, one frame in this many looks (a phone's frame)
		constexpr int SolidCalmFrames = 3;
		// a boss is owed to the picture as Arin is, while he is near enough to fight and stands in the middle nine tenths
		// of it: a solid thing over him (his head, his chest and a side of it, for SolidCoverS) is gone round as one over Arin is
		constexpr float SolidBossCm = 1800.f, SolidBossShare = 0.9f;
		inline bool SolidOwesBoss(float FromArinCm, float OffDeg, float HalfFovDeg) { return FromArinCm < SolidBossCm && OffDeg < HalfFovDeg * SolidBossShare; }
		// a rope, a wire or a thin rod (its second half size under this) hides nothing of him a player misses
		constexpr float SolidThinHalfCm = 6.f;
		inline bool SolidThin(float HX, float HY, float HZ)
		{
			float S[3] = { HX, HY, HZ };
			std::sort(S, S + 3);
			return S[1] < SolidThinHalfCm;
		}
		// a flame's mesh is an effect, not a thing
		inline constexpr const char* SolidNotWords[] = { "flame", "fire", "smoke", "ember", "glow" };
		inline bool SolidThing(const std::string& MeshName, float HX, float HY, float HZ, bool bHiddenOwner)
		{
			return !bHiddenOwner && !SolidThin(HX, HY, HZ) && !SeeHas(SeeLower(MeshName), SolidNotWords);
		}
		// what may still go while the lens stands inside it: leaves and cloth. By name (SeeSoft); by its material only when that
		// is two-sided and cut out (leaf cards, a net): the packs' posts, crates and barrels come two-sided as well, and those
		// are solid. A banner on its pole is one mesh, and the pole is a post: solid
		inline constexpr const char* SolidPoleWords[] = { "pole", "post", "mast" };
		inline bool SolidSoft(const std::string& MeshName, bool bTwoSided, bool bCutOut) { return SeeSoft(MeshName, bTwoSided && bCutOut) && !SeeHas(SeeLower(MeshName), SolidPoleWords); }
		// is he covered: his head, his chest and at least one side of it (SolidSideCm either way across the view) all behind
		// something (a 14 cm pole halfway to him hides the middle line alone: he stands on both sides of it)
		inline bool SolidCovered(bool bHead, bool bChest, bool bLeft, bool bRight) { return bHead && bChest && (bLeft || bRight); }
		// a place off the plain view: turned Yaw degrees about the arm's pivot, raised Up degrees over it, In of the way to it
		struct FSolidAt { float Yaw = 0.f, Up = 0.f, In = 0.f; };
		inline bool SolidSame(const FSolidAt& A, const FSolidAt& B) { return std::fabs(A.Yaw - B.Yaw) < 0.01f && std::fabs(A.Up - B.Up) < 0.01f && std::fabs(A.In - B.In) < 0.001f; }
		inline bool SolidHome(const FSolidAt& A) { return SolidSame(A, FSolidAt()); }
		struct FSolid
		{
			// the clocks (s): covered, in or against a solid, room again, in the way all through a turn of the view; the search's wait
			float CoverFor = 0.f, InFor = 0.f, FreeFor = 0.f, TurnFor = 0.f, Cool = 0.f;
			// where it is, how fast it moves (a second), where it goes; the next place to try; the side it last took (-1, 0, 1)
			FSolidAt Now, Vel, Want;
			int Try = 0;
			float Side = 0.f;
			bool bOn = false;
			// no place was clear of the foes with room: the next look takes one that is merely better (EMay::Small, Lock)
			bool bLess = false;
		};
		// a frame's clocks: true while the lens is to stand off the plain view. A clear frame takes back SolidLeak covered ones
		// (leaves and a swaying body flicker); bRoom: the plain view clear with room round it; InS: how long in or against
		// something before it moves; ForS: how long the plain view has to have had room before it goes home; CoverS: how long
		// covered before it moves; bPasses: covered by a man who looks like passing (20b): the clock stands
		inline bool SolidClock(FSolid& S, bool bCovered, bool bAgainst, bool bRoom, float Dt, float InS = SolidInS, float ForS = SolidHomeS, float CoverS = SolidCoverS, bool bPasses = false)
		{
			const float T = std::max(0.f, Dt);
			S.CoverFor = bCovered ? std::min(CoverS, S.CoverFor + T) : bPasses ? S.CoverFor : std::max(0.f, S.CoverFor - SolidLeak * T);
			S.InFor = bAgainst ? std::min(SolidInS, S.InFor + T) : std::max(0.f, S.InFor - SolidLeak * T);
			S.FreeFor = bRoom && !bCovered && !bAgainst ? S.FreeFor + T : 0.f;
			if (S.CoverFor >= CoverS - 1e-4f || S.InFor >= InS - 1e-4f) S.bOn = true;
			else if (S.bOn && S.FreeFor >= ForS)
			{
				S.bOn = S.bLess = false;
				S.Want = FSolidAt();
				S.Try = 0;
				S.Cool = 0.f;
			}
			return S.bOn;
		}
		// what a place costs (degrees of turn): a turn past 28 degrees three times (his stick is the player's look's, not
		// the turned view's), a raise 2.6 times a turn, a fifth of the arm's length as much
		// as 40 degrees, a change of place and of side a little (SideDeg)
		inline float SolidCost(const FSolidAt& A, const FSolidAt& Held, float Side, float SideDeg = 4.f)
		{
			return std::fabs(A.Yaw) + 2.f * std::max(0.f, std::fabs(A.Yaw) - 28.f) + 2.6f * A.Up + 200.f * A.In + 0.3f * std::fabs(A.Yaw - Held.Yaw) + 0.3f * std::fabs(A.Up - Held.Up) + 30.f * std::fabs(A.In - Held.In)
				+ (Side != 0.f && A.Yaw * Side < 0.f ? SideDeg : 0.f);
		}
		// how far it may go for what is in the way: Any round a solid thing; Small round a foe (20b, FoePlace); Lock round a foe
		// while the view is a lock-on's: a turn so small that the man he is locked on to keeps his place beside him, or in along the arm
		enum class EMay : int { Any, Small, Lock };
		constexpr float FoeTurnDeg = 28.f, FoeLockDeg = 14.f, FoeRaiseDeg = 14.f, FoeStepIn = 0.36f, FoeSideDeg = 12.f;
		// a foe's own times: in the picture this long before the lens moves, over Arin this long while the view is a lock-on's (the
		// lens stands 4 m off there and is twice as long on its way round), off quicker by this much, home this long after him
		constexpr float FoeInS = 0.05f, FoeLockCoverS = 0.3f, FoeQuick = 2.f, FoeHomeS = 2.5f;
		inline bool FoePlace(const FSolidAt& A, EMay May)
		{
			if (May == EMay::Any) return true;
			return A.In <= FoeStepIn + 1e-4f && std::fabs(A.Yaw) <= (May == EMay::Lock ? FoeLockDeg : FoeTurnDeg) + 0.01f && A.Up <= (May == EMay::Lock ? 0.f : FoeRaiseDeg) + 0.01f;
		}
		// the places to try, the cheapest first; the count. MaxIn: how far in the arm may come (the share of the way that leaves
		// SolidMinCm); bOwnLook: EYE or the look-up, in along the arm only
		constexpr int SolidMaxTries = 40;
		inline int SolidTries(const FSolidAt& Held, float Side, float MaxIn, bool bOwnLook, FSolidAt (&Out)[SolidMaxTries], EMay May = EMay::Any)
		{
			int N = 0;
			auto Put = [&](float Yaw, float Up, float In) { if (N < SolidMaxTries && In <= MaxIn + 1e-4f && FoePlace({ Yaw, Up, In }, May)) Out[N++] = FSolidAt{ Yaw, Up, In }; };
			if (bOwnLook)
			{
				for (const float In : { 0.12f, 0.24f, 0.36f, 0.48f, 0.6f }) Out[N] = FSolidAt{ Held.Yaw, 0.f, In }, N += In <= MaxIn + 1e-4f ? 1 : 0;
				return N;
			}
			for (const float Y : { 8.f, 14.f, 20.f, 28.f, 38.f, 50.f, 65.f }) { Put(Y, 0.f, 0.f); Put(-Y, 0.f, 0.f); }
			for (const float U : { 8.f, 14.f, 22.f }) Put(0.f, U, 0.f);
			for (const float In : { 0.2f, 0.35f, 0.42f, 0.5f }) Put(0.f, 0.f, In);
			for (const float Y : { 20.f, 38.f })
				for (const float S : { 1.f, -1.f }) { Put(S * Y, 12.f, 0.f); Put(S * Y, 0.f, 0.3f); Put(S * Y, 0.f, 0.5f); }
			if (!SolidHome(Held) && Held.In <= MaxIn + 1e-4f)
			{
				bool bIn = false;
				for (int K = 0; K < N; ++K) bIn = bIn || SolidSame(Out[K], Held);
				if (!bIn) Put(Held.Yaw, Held.Up, Held.In);
			}
			// (the other side of a foe is across his face)
			const float SideDeg = May == EMay::Any ? 4.f : FoeSideDeg;
			std::stable_sort(Out, Out + N, [&](const FSolidAt& A, const FSolidAt& B) { return SolidCost(A, Held, Side, SideDeg) < SolidCost(B, Held, Side, SideDeg); });
			return N;
		}
		// the view at a place: the pivot keeps its spot on the screen (the lens's offset from it turned with the view and
		// shortened along its own line). Pitch, Yaw: the plain view's; back out: the place's
		inline V3 SolidPlace(const V3& Lens, const V3& Pivot, float& Pitch, float& Yaw, const FSolidAt& At)
		{
			const V3 D = ToView(Sub(Lens, Pivot), Pitch, Yaw);
			Pitch -= At.Up;
			Yaw = Wrap(Yaw + At.Yaw);
			return Add(Pivot, FromView(Mul(D, 1.0 - std::clamp(At.In, 0.f, 0.95f)), Pitch, Yaw));
		}
		// a frame of the way there or home: each part eased (GovStep), the lens never faster than SolidLensCmS and the governor's
		// cap a frame however many parts move, the turn never faster than MaxTurn. Dist: the plain view's lens from the
		// pivot (cm). Returns the lens's own travel at that distance (cm; a lens on its way in turns on a shorter arm: less)
		inline float SolidEase(FSolid& S, float Dist, float Dt, float MaxTurn = SolidTurnDegS, float Quick = 1.f)
		{
			const float T = std::max(1e-4f, Dt), R = std::max(60.f, Dist), Rad = static_cast<float>(DegToRad) * R;
			const float V = std::min(MaxTurn, SolidLensCmS / Rad), A = Quick * std::min(SolidTurnAccel, SolidLensAccel / Rad);
			const FSolidAt Was = S.Now;
			GovStep(S.Now.Yaw, S.Vel.Yaw, S.Want.Yaw, T, V, A, GovTurnCapDeg);
			GovStep(S.Now.Up, S.Vel.Up, S.Want.Up, T, V, A, GovTurnCapDeg);
			GovStep(S.Now.In, S.Vel.In, S.Want.In, T, SolidLensCmS / R, Quick * SolidLensAccel / R, GovLensCapCm / R);
			const float DY = S.Now.Yaw - Was.Yaw, DU = S.Now.Up - Was.Up, DI = S.Now.In - Was.In;
			const float Go = std::sqrt((DY * DY + DU * DU) * Rad * Rad + DI * DI * R * R), Cap = std::min(GovLensCapCm, SolidLensCmS * T);
			if (Go <= Cap) return Go;
			const float K = Cap / Go;
			S.Now = FSolidAt{ Was.Yaw + DY * K, Was.Up + DU * K, Was.In + DI * K };
			S.Vel = FSolidAt{ S.Vel.Yaw * K, S.Vel.Up * K, S.Vel.In * K };
			return Cap;
		}
		// the stage's frame: the clocks, the search (SolidPerFrame places a frame at most, so a phone's frame never pays for the
		// whole list; the place it holds is kept while it works and nothing cheaper is clear; with nothing clear it stays where
		// it is and looks again in SolidStuckS), the way there. Clear(At, Room): that place clear, Room cm round it.
		// bOwnLook: EYE or the look-up: the turn it has is kept as it is (the view must not drift under the player's thumb), a
		// raise let go, in along the arm only. Once the way round has ended it is taken home as he walks on (bWalksOn: he moves
		// and EYE is not held): the stick runs by his own look, not by the turned view, and the view stood up to 65 degrees off
		// it for as long as he looked up. While he stands it is kept: home would be back behind the post. bStay (foes about him,
		// FoesOn): the place it has is kept while it is clear and nothing cheaper looked for: in a fight the cheapest place
		// changes with every step of theirs, and the view would wander.
		// TurnDegS: how fast the plain view itself turns. bPasses: SolidClock. Returns the lens's own travel (cm)
		// (a foe's: most fail the test that costs nothing)
		constexpr int SolidPerFrame = 4, FoePerFrame = 9;
		constexpr float SolidStuckS = 0.4f;
		template <typename F> inline float SolidStep(FSolid& S, bool bCovered, bool bAgainst, bool bRoom, float Dist, float MaxIn, bool bOwnLook, float Dt, F&& Clear, bool bStay = false, float TurnDegS = 0.f, bool bWalksOn = false, EMay May = EMay::Any, bool bPasses = false)
		{
			const bool bTurns = !bOwnLook && May == EMay::Any && TurnDegS > SolidTurnsDegS, bFree = !bOwnLook && bRoom && !bCovered && !bAgainst;
			S.TurnFor = bTurns && (bCovered || bAgainst) ? S.TurnFor + std::max(0.f, Dt) : 0.f;
			const bool bHis = bTurns && S.TurnFor < SolidTurnCoverS;
			bool bOn = SolidClock(S, bCovered && !bOwnLook, bAgainst, bRoom, Dt, May == EMay::Any ? SolidInS : FoeInS, May == EMay::Any ? SolidHomeS : FoeHomeS, May == EMay::Lock ? FoeLockCoverS : SolidCoverS, bPasses && !bOwnLook);
			S.Cool -= std::max(0.f, Dt);
			if (bOn && bFree)
			{
				// the plain view has room again: the place it holds is kept till the clock sends it home, nothing cheaper looked
				// for; while he turns the view, once that place has closed, or with none taken yet, it goes home now
				bool bKeep = !bHis && !SolidHome(S.Want);
				if (bKeep && S.Cool <= 0.f) { bKeep = Clear(S.Want, SolidKeepCm); S.Cool = SolidSearchS; }
				S.Try = 0;
				if (!bKeep)
				{
					S.bOn = bOn = false;
					S.Cool = 0.f;
					if (bHis) S.CoverFor = S.InFor = 0.f;
				}
			}
			if (!bOn) S.Want = FSolidAt();
			if (bOwnLook)
			{
				if (S.bOn || !bWalksOn) { S.Want.Yaw = S.Now.Yaw; S.Vel.Yaw = 0.f; }
				S.Want.Up = 0.f;
			}
			// (a foe in the way of a lock-on's view: a wider turn or a raise taken before the lock comes back to what that lets it)
			else if (May == EMay::Lock) { S.Want.Yaw = std::clamp(S.Want.Yaw, -FoeLockDeg, FoeLockDeg); S.Want.Up = 0.f; }
			if (bOn && !bFree && !bHis && S.Cool <= 0.f)
			{
				FSolidAt Tries[SolidMaxTries];
				const int N = SolidTries(S.Want, S.Side, MaxIn, bOwnLook, Tries, May);
				bool bFound = bStay && !bOwnLook && S.Try == 0 && !SolidHome(S.Want) && Clear(S.Want, SolidKeepCm);
				for (int K = 0; K < (May == EMay::Any ? SolidPerFrame : FoePerFrame) && !bFound && S.Try < N; ++K, ++S.Try)
				{
					const FSolidAt& A = Tries[S.Try];
					if (!Clear(A, SolidSame(A, S.Want) ? SolidKeepCm : SolidRoomCm)) continue;
					bFound = true;
					S.Want = A;
					if (std::fabs(A.Yaw) > 0.5f) S.Side = A.Yaw > 0.f ? 1.f : -1.f;
				}
				if (bFound || S.Try >= N)
				{
					S.bLess = !bFound && May != EMay::Any && !S.bLess;
					S.Cool = bFound ? SolidSearchS : S.bLess ? 0.f : SolidStuckS;
					S.Try = 0;
				}
			}
			return SolidEase(S, Dist, Dt, bTurns ? std::min(SolidTurnDegS, SolidTurnShare * TurnDegS) : SolidTurnDegS, May == EMay::Any || !S.bOn ? 1.f : FoeQuick);
		}

		// 20b. foes. Release F01 put a
		// whole foe away at once when he came within 90 cm of the line from the lens to Arin, or within 160 cm of the lens: 13 men
		// in 177 s of fighting at the lane and the gate, 4 of them alive. In play no living foe is put away any more, whatever he
		// stands in front of; a dead one only while the lens is really inside his body as it lies (FoeAway). What the lens does:
		//   - one who only passes is let past: he is out of the way before the lens could get anywhere. He counts if he will still
		//     be there a moment on, the way he goes now (FoeSoonS, FoeLaterS; the view's own turn is in it); if not, his clock stands;
		//   - one who stands over Arin for SolidCoverS (FoeLockCoverS locked on) is gone round by the least move that clears him,
		//     FoeTurnDeg round, FoeRaiseDeg over or FoeStepIn in at most (EMay::Small): more would be another view of the fight, and
		//     he will have moved before the lens got there;
		//   - one who fills the picture (FoeFillMax of it) is worse than one who is gone, half a second of him at the most: the
		//     lens moves at once (FoeInS), quicker (FoeQuick), and FoeSoonS before he gets there if he is on his way to it;
		//   - to a place clear of every man about him where they will be when it gets there: past a man who circles on his far
		//     side, not along with him; and never through a man on the way;
		//   - that place is kept while it serves, through a man who crosses it, and FoeHomeS after the last of them has left the plain
		//     view, nothing cheaper looked for: three men round him do not swing the view about;
		//   - locked on, the view stays the lock's: the lens goes FoeLockDeg round at most, or in along its own line (EMay::Lock), so
		//     the man he is locked on to keeps his place beside him, a twentieth of the picture either way. A finisher's shot is its
		//     own: there it does nothing for a foe;
		//   - nothing clear: he stays in the picture, the view stays where it is, and either of them moves on.
		constexpr float FoeCoverCm = 28.f, FoeNearCm = 40.f, FoeWayCm = 45.f, FoeDeadCm = 5.f;
		constexpr float FoeSoonS = 0.35f, FoeLaterS = 0.8f, FoeSpeedCms = 250.f, FoeStopCm = 195.f;
		constexpr float FoeFillMax = 0.35f, FoeFillRoom = 0.22f;
		// is a foe put away in play. BodyCm: the lens from the surface of his body in the pose it is in (cm; under 0: inside)
		inline bool FoeAway(bool bDead, float BodyCm) { return bDead && BodyCm < FoeDeadCm; }
		// where a man stands (his axis, his feet and his top) and the way he goes in the view's own frame (cm, cm/s): against Arin's
		// own way, and against the view as it turns about him (RateDegS, OffX, OffY: the man from the pivot)
		struct FFoe { double X = 0.0, Y = 0.0, FeetZ = 0.0, TopZ = 0.0, VX = 0.0, VY = 0.0; };
		inline FFoe FoeOf(double X, double Y, double FeetZ, double TopZ, double VX, double VY, double RateDegS = 0.0, double OffX = 0.0, double OffY = 0.0)
		{
			VX += RateDegS * DegToRad * OffY;
			VY -= RateDegS * DegToRad * OffX;
			const double V = std::hypot(VX, VY), K = V > FoeSpeedCms ? FoeSpeedCms / V : 1.0;
			return { X, Y, FeetZ, TopZ, VX * K, VY * K };
		}
		// where he will be After s from now: he comes no nearer to Arin (the pivot) than they stop to strike
		inline FFoe FoeThen(FFoe F, const V3& Pivot, double After)
		{
			const double Was = std::hypot(F.X - Pivot.X, F.Y - Pivot.Y);
			F.X += F.VX * After;
			F.Y += F.VY * After;
			const double D = std::hypot(F.X - Pivot.X, F.Y - Pivot.Y), Least = std::min(static_cast<double>(FoeStopCm), Was);
			if (D < Least && D > 1.0)
			{
				F.X = Pivot.X + (F.X - Pivot.X) * Least / D;
				F.Y = Pivot.Y + (F.Y - Pivot.Y) * Least / D;
			}
			return F;
		}
		// a segment through an upright post (a standing body): Radius round X, Y, FeetZ to TopZ
		inline bool SegInPost(const V3& A, const V3& B, double X, double Y, double Radius, double FeetZ, double TopZ)
		{
			const double DX = B.X - A.X, DY = B.Y - A.Y, FX = A.X - X, FY = A.Y - Y, Qa = DX * DX + DY * DY, Qb = FX * DX + FY * DY, Qc = FX * FX + FY * FY - Radius * Radius;
			double T0 = 0.0, T1 = 1.0;
			if (Qa < 1e-9) { if (Qc > 0.0) return false; }
			else
			{
				const double Disc = Qb * Qb - Qa * Qc;
				if (Disc < 0.0) return false;
				T0 = std::max(0.0, (-Qb - std::sqrt(Disc)) / Qa);
				T1 = std::min(1.0, (-Qb + std::sqrt(Disc)) / Qa);
				if (T0 > T1) return false;
			}
			const double Z0 = A.Z + (B.Z - A.Z) * T0, Z1 = A.Z + (B.Z - A.Z) * T1;
			return std::min(Z0, Z1) < TopZ && std::max(Z0, Z1) > FeetZ;
		}
		// does one of them stand between a lens and a point, Room cm of air asked round him
		template <typename C> inline bool FoesHide(const C& Foes, const V3& L, const V3& P, double Room)
		{
			for (const FFoe& F : Foes) if (SegInPost(L, P, F.X, F.Y, FoeCoverCm + Room, F.FeetZ, F.TopZ + Room)) return true;
			return false;
		}
		// is Arin covered by them (SolidCovered: his head, his chest and a side of it, SolidSideCm across the view)
		template <typename C> inline bool FoesOver(const C& Foes, const V3& L, const V3& Head, const V3& Chest)
		{
			const double DX = Chest.X - L.X, DY = Chest.Y - L.Y, D = std::max(1.0, std::hypot(DX, DY));
			const V3 Rt{ -DY / D * SolidSideCm, DX / D * SolidSideCm, 0.0 };
			return FoesHide(Foes, L, Head, 0.0) && FoesHide(Foes, L, Chest, 0.0) && (FoesHide(Foes, L, Sub(Chest, Rt), 0.0) || FoesHide(Foes, L, Add(Chest, Rt), 0.0));
		}
		// a view: where the lens stands, where it looks, half the frame across and up (tangents)
		struct FFoeView { V3 L; float Pitch = 0.f, Yaw = 0.f, TanH = 1.f, TanV = 0.5f; };
		// how much of the picture a man takes (0 to 1; his whole width up to his head, so a little over what is drawn of him; the
		// lens in him: all of it)
		inline float FoeFill(const FFoe& F, const FFoeView& W)
		{
			const double DX = F.X - W.L.X, DY = F.Y - W.L.Y, D = std::hypot(DX, DY);
			if (D <= FoeCoverCm) return W.L.Z > F.FeetZ && W.L.Z < F.TopZ ? 1.f : 0.f;
			const double C = std::cos(W.Yaw * DegToRad), S = std::sin(W.Yaw * DegToRad), At = std::atan2(DY * C - DX * S, DX * C + DY * S), Half = std::asin(FoeCoverCm / D);
			auto Across = [&](double A) { return std::clamp(std::tan(std::clamp(A, -1.55, 1.55)) / W.TanH, -1.0, 1.0); };
			auto Up = [&](double Z) { return std::clamp(std::tan(std::clamp(std::atan2(Z - W.L.Z, D) - W.Pitch * DegToRad, -1.55, 1.55)) / W.TanV, -1.0, 1.0); };
			return static_cast<float>(std::max(0.0, Across(At + Half) - Across(At - Half)) * std::max(0.0, Up(F.TopZ) - Up(F.FeetZ)) * 0.25);
		}
		template <typename C> inline float FoesFill(const C& Foes, const FFoeView& W)
		{
			float Most = 0.f;
			for (const FFoe& F : Foes) Most = std::max(Most, FoeFill(F, W));
			return Most;
		}
		// the men about him in one frame: now, and where they will be FoeSoonS and FoeLaterS on (C: a list of FFoe)
		template <typename C> struct TFoes
		{
			C Now, Soon, Later;
			V3 Head, Chest;
			TFoes(const C& Foes, const V3& Pivot, const V3& InHead, const V3& InChest) : Now(Foes), Soon(Foes), Later(Foes), Head(InHead), Chest(InChest)
			{
				for (FFoe& F : Soon) F = FoeThen(F, Pivot, FoeSoonS);
				for (FFoe& F : Later) F = FoeThen(F, Pivot, FoeLaterS);
			}
			// is one over Arin, does one fill the picture, seen from W, and will he still. bOn: the lens is off the plain view
			// already, so one who only passes counts too and one who takes much of the picture is enough
			bool Over(const FFoeView& W, bool bOn) const { return FoesOver(Now, W.L, Head, Chest) && (bOn || FoesOver(Later, W.L, Head, Chest)); }
			bool Fills(const FFoeView& W, bool bOn) const
			{
				if (bOn) return FoesFill(Now, W) >= FoeFillRoom;
				return FoesFill(Soon, W) >= FoeFillMax && (FoesFill(Now, W) >= FoeFillMax || FoesFill(Later, W) >= FoeFillMax);
			}
			// is a line to his head or his chest within Room cm of one of them
			bool Lines(const C& Foes, const V3& L, double Room) const { return FoesHide(Foes, L, Head, Room) || FoesHide(Foes, L, Chest, Room); }
			// is a new place, reached from From, clear of them when the lens gets there, with none on the way. bLess: he is not
			// covered there and none fills the picture. That is all that is asked round a solid thing (the post stands there for
			// good, the men do not), and of a second look when no place was clear of them all
			bool Clear(const V3& From, const FFoeView& W, double Room, bool bLess) const
			{
				if (bLess) return FoesFill(Soon, W) < FoeFillMax && !FoesOver(Soon, W.L, Head, Chest);
				for (const C* Men : { &Now, &Soon })
					for (const FFoe& F : *Men) if (std::hypot(From.X - F.X, From.Y - F.Y) > FoeWayCm && SegInPost(From, W.L, F.X, F.Y, FoeWayCm, F.FeetZ, F.TopZ)) return false;
				for (const FFoe& F : Soon) if (std::hypot(W.L.X - F.X, W.L.Y - F.Y) < FoeNearCm && W.L.Z < F.TopZ + FoeNearCm * 0.5f) return false;
				return FoesFill(Soon, W) < FoeFillRoom && !Lines(Soon, W.L, Room);
			}
			// the way the view turns to have the man who takes the most of the picture leave it on the side he is on (1: he stands to
			// the right, the lens goes left; 0: nobody in it)
			float Side(const FFoeView& W) const
			{
				float Most = 0.f, Out = 0.f;
				for (const FFoe& F : Soon)
				{
					const float Fill = FoeFill(F, W);
					if (Fill <= Most) continue;
					Most = Fill;
					Out = (F.Y - W.L.Y) * std::cos(W.Yaw * DegToRad) - (F.X - W.L.X) * std::sin(W.Yaw * DegToRad) > 0.0 ? 1.f : -1.f;
				}
				return Out;
			}
			// the place it goes to or holds, W, has served: its clock (SolidCoverS of it: look for another). One over Arin counts
			// as it is, one who fills the picture as fast as he does in the plain view
			float Spent(float Was, const FFoeView& W, float Dt) const { return Fills(W, false) ? Was + Dt * SolidCoverS / FoeInS : Over(W, false) ? Was + Dt : 0.f; }
		};

		// 13. camera2, the probe's gb= field (ALGCameraManager): why the guard's tests failed this frame
		// (near: the arm's lens within 1.5 m of his head; behind: his head, and with no boss his chest too, hidden from it;
		// buried: it is in a mesh; covered: too little of him seen; in body: in his capsule; urgent: taken at once; level: the
		// level answer holds it; boss: a boss in the fight; head near: within UrgentHeadCm; clutter: two meshes or more round it)
		enum EGuardWhy : int { WhyNear = 1, WhyBehind = 2, WhyBuried = 4, WhyCovered = 8, WhyInBody = 16, WhyUrgent = 32, WhyLevel = 64, WhyBoss = 128, WhyHeadNear = 256, WhyClutter = 512 };
	}
}
