// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the steady play camera. Checks each rule on its own numbers: a step eased and a slope, a jump and a fall
// followed as they are; a bad view under 0.35 s left alone and an urgent one taken at once; the guard's moves and its
// blend never a jump; the low-lens rule's pitch taken the short way round and its move eased and held; the arm let go
// slowly; the last clamp turned about his chest (no jump at the band's edge, the boss band's look kept once it holds);
// the phone's recenter only while he moves; then the mandir walk's lamps as the guard saw them, before and after; the gate's
// numbers against Tools/cam_steady_gate.py; and the wiring in ULGCameraRig, ULGCameraGuard and ALGCameraManager (each rule
// behind lg.CamSteady, the old path kept for 0). Run by Tests/run-tests.sh: camsteady-tests <ue5>.
#include "LGCore/LGCamSteady.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

namespace CS = LGCore::CamSteady;

static int GChecks = 0, GFailed = 0;
static void Check(bool bOk, const std::string& What)
{
	++GChecks;
	if (!bOk) { ++GFailed; std::printf("FAIL: %s\n", What.c_str()); }
}
static std::string ReadFile(const std::string& P) { std::ifstream F(P, std::ios::binary); std::stringstream S; S << F.rdbuf(); return S.str(); }
static bool Has(const std::string& Hay, const std::string& Needle) { return Hay.find(Needle) != std::string::npos; }
static int Count(const std::string& Hay, const std::string& Needle)
{
	int N = 0;
	for (size_t P = Hay.find(Needle); P != std::string::npos; P = Hay.find(Needle, P + 1)) ++N;
	return N;
}
static std::string Body(const std::string& Src, const std::string& Sig)
{
	const size_t A = Src.find(Sig);
	if (A == std::string::npos) return std::string();
	const size_t B = Src.find("\n}\n", A);
	return Src.substr(A, B == std::string::npos ? std::string::npos : B - A);
}
static std::string Num(double V) { char B[32]; std::snprintf(B, sizeof B, "%.2f", V); return B; }
static float Dt30() { return 1.f / 30.f; }

// the engine's spring arm lag (USpringArmComponent::UpdateDesiredArmLocation as the game sets it: CameraLagSpeed 15,
// substeps of 1/60 s, each toward a target that walks from the lagged pivot to this frame's): the lagged pivot after Dt
static CS::V3 ArmLag(const CS::V3& Lagged, const CS::V3& Pivot, float Dt)
{
	const double Speed = 15.0, MaxStep = 1.0 / 60.0;
	CS::V3 P = Lagged;
	if (Dt > MaxStep + 1e-6)
	{
		const CS::V3 Move = CS::Mul(CS::Sub(Pivot, Lagged), 1.0 / Dt);
		CS::V3 Target = Lagged;
		for (double Rem = Dt; Rem > 1e-4;)
		{
			const double A = std::min(MaxStep, Rem);
			Target = CS::Add(Target, CS::Mul(Move, A));
			Rem -= A;
			P = CS::Add(P, CS::Mul(CS::Sub(Target, P), std::clamp(A * Speed, 0.0, 1.0)));
		}
		return P;
	}
	return CS::Add(P, CS::Mul(CS::Sub(Pivot, P), std::clamp(static_cast<double>(Dt) * Speed, 0.0, 1.0)));
}
// a play of N frames: Arin's pivot moved Move[k] cm along (DirX, DirY) each frame (0 past the list), the arm 380 cm behind
// a view 19 degrees down with the shoulder 60 cm right, no rule moving the lens; bHold[k]: the arm's lag does not tick that
// frame (a hit's freeze). The lens's distance from the pivot each frame, as camera3 leaves it (the arm's own lagged lens)
// and as camera4's governor does (the plain view following him along the arm, CS::FollowLens, the rest governed)
struct FFollowRun { std::vector<double> Arm, Gov; double MaxArm = 0.0, MaxGov = 0.0, MaxAcross = 0.0; };
static FFollowRun FollowRun(const std::vector<double>& Move, int N, float Dt, double DirX = 1.0, double DirY = 0.0, const std::vector<bool>& Hold = {})
{
	const double Pitch = -19.0, Yaw = 0.0;
	const CS::V3 ArmVec = CS::FromView({ -380.0, 60.0, 0.0 }, Pitch, Yaw);
	CS::V3 Pivot{ 0.0, 0.0, 150.0 }, Lagged = Pivot;
	CS::FGov G;
	FFollowRun R;
	for (int K = 0; K < N; ++K)
	{
		const double M = K < static_cast<int>(Move.size()) ? Move[K] : 0.0;
		Pivot = CS::Add(Pivot, { DirX * M, DirY * M, 0.0 });
		if (!(K < static_cast<int>(Hold.size()) && Hold[K])) Lagged = ArmLag(Lagged, Pivot, Dt);
		const CS::V3 ArmLens = CS::Add(Lagged, ArmVec);
		const CS::V3 Base = CS::FollowLens(ArmLens, Lagged, Pivot);
		// (the rules' lens is the arm's own: its offset from the plain view is the lag along the arm)
		CS::Govern(G, CS::ToView(CS::Sub(ArmLens, Base), Pitch, Yaw), 0.f, 0.f, Dt, false);
		const CS::V3 Lens = CS::Add(Base, CS::FromView(G.Lens, Pitch, Yaw));
		R.Arm.push_back(CS::Size(CS::Sub(ArmLens, Pivot)));
		R.Gov.push_back(CS::Size(CS::Sub(Lens, Pivot)));
		// (across the arm's line the governed lens stands where the arm's does)
		const CS::V3 Line = CS::Mul(CS::Sub(ArmLens, Pivot), 1.0 / std::max(1.0, R.Arm.back())), Off = CS::Sub(Lens, ArmLens);
		R.MaxAcross = std::max(R.MaxAcross, CS::Size(CS::Sub(Off, CS::Mul(Line, CS::Dot(Off, Line)))));
		if (K > 0)
		{
			R.MaxArm = std::max(R.MaxArm, std::fabs(R.Arm[K] - R.Arm[K - 1]));
			R.MaxGov = std::max(R.MaxGov, std::fabs(R.Gov[K] - R.Gov[K - 1]));
		}
	}
	return R;
}

// a walk of N frames at Fps: X along the ground, Z of the capsule's middle, on the ground or not, the floor's normal
struct FFrame { float X, Z; bool bGround; float NX, NZ; };

// the pivot's height each frame (the capsule's plus the rule's offset)
static std::vector<float> Pivot(const std::vector<FFrame>& W, float Fps)
{
	CS::FStep S;
	std::vector<float> Out;
	for (const FFrame& F : W) Out.push_back(F.Z + CS::StepOffset(S, F.X, 0.f, F.Z, F.bGround, F.NX, 0.f, F.NZ, 1.f / Fps));
	return Out;
}
static float MaxStepPerFrame(const std::vector<float>& P)
{
	float M = 0.f;
	for (size_t I = 1; I < P.size(); ++I) M = std::max(M, std::fabs(P[I] - P[I - 1]));
	return M;
}
// the gate's step measure: a frame's change against the median change of the five frames round it
static float MaxPop(const std::vector<float>& P)
{
	float M = 0.f;
	for (size_t I = 3; I + 2 < P.size(); ++I)
	{
		std::vector<float> D;
		for (size_t K = I - 2; K <= I + 2; ++K) D.push_back(P[K] - P[K - 1]);
		std::vector<float> S = D;
		std::sort(S.begin(), S.end());
		M = std::max(M, std::fabs(D[2] - S[2]));
	}
	return M;
}

int main(int Argc, char** Argv)
{
	const std::string Root = Argc > 1 ? Argv[1] : "..";

	// 1. the pivot through a step
	{
		const float Fps = 30.f, V = 590.f;
		// level jog: nothing
		std::vector<FFrame> Flat;
		for (int I = 0; I < 90; ++I) Flat.push_back({ I * V / Fps, 96.f, true, 0.f, 1.f });
		const std::vector<float> PF = Pivot(Flat, Fps);
		bool bZero = true;
		for (size_t I = 0; I < PF.size(); ++I) bZero = bZero && PF[I] == 96.f;
		Check(bZero, "a level jog: the pivot is the capsule's own height every frame");
		// a 35 cm step up (Arin's MaxStepHeight) at frame 30, jogging
		std::vector<FFrame> Up;
		for (int I = 0; I < 90; ++I) Up.push_back({ I * V / Fps, I >= 30 ? 131.f : 96.f, true, 0.f, 1.f });
		const std::vector<float> PU = Pivot(Up, Fps);
		Check(MaxStepPerFrame(PU) <= CS::GateStepPopCm, "a 35 cm step up: the pivot moves at most " + Num(CS::GateStepPopCm) + " cm a frame (" + Num(MaxStepPerFrame(PU)) + "; the capsule 35)");
		Check(PU[30] > 96.f && PU[30] < 105.f, "a 35 cm step up: the first frame takes a fifth of it (" + Num(PU[30] - 96.f) + " cm)");
		Check(std::fabs(PU[30 + 15] - 131.f) < 1.5f && std::fabs(PU[89] - 131.f) < 0.1f, "a 35 cm step up: within 1.5 cm after 0.5 s, there after 2 s");
		bool bMono = true;
		for (size_t I = 31; I < PU.size(); ++I) bMono = bMono && PU[I] >= PU[I - 1] && PU[I] <= 131.f;
		Check(bMono, "a step up: the pivot only rises, never past the step");
		// a 35 cm step down
		std::vector<FFrame> Down;
		for (int I = 0; I < 90; ++I) Down.push_back({ I * V / Fps, I >= 30 ? 61.f : 96.f, true, 0.f, 1.f });
		const std::vector<float> PD = Pivot(Down, Fps);
		Check(MaxStepPerFrame(PD) <= CS::GateStepPopCm && std::fabs(PD[89] - 61.f) < 0.1f, "a 35 cm step down: eased the same way");
		// stairs: five 20 cm steps, one every 30 cm of a 400 cm/s walk
		std::vector<FFrame> St;
		for (int I = 0; I < 120; ++I)
		{
			const float X = I * 400.f / Fps;
			const int Steps = X < 300.f ? 0 : std::min(5, static_cast<int>((X - 300.f) / 30.f) + 1);
			St.push_back({ X, 96.f + 20.f * Steps, true, 0.f, 1.f });
		}
		const std::vector<float> PS = Pivot(St, Fps);
		float Behind = 0.f;
		for (size_t I = 0; I < PS.size(); ++I) Behind = std::max(Behind, St[I].Z - PS[I]);
		std::vector<float> RawS;
		for (const FFrame& F : St) RawS.push_back(F.Z);
		Check(MaxPop(PS) < CS::GateStepPopCm && MaxPop(RawS) >= CS::GateStepPopCm, "five 20 cm stairs: no frame the gate calls a step (" + Num(MaxPop(PS)) + " cm; taken whole " + Num(MaxPop(RawS)) + ")");
		Check(Behind <= CS::StepMaxCm && std::fabs(PS.back() - 196.f) < 0.5f, "five 20 cm stairs: never more than StepMaxCm behind (" + Num(Behind) + " cm), there at the top");
		// a 30 degree ramp, on at frame 20 (that frame's floor is the ramp, its move still level) and off at frame 60 (the
		// floor level again, part of the move still up the ramp), at a jog and at a sprint on a 45 degree one
		for (const float Deg : { 30.f, 45.f })
		{
			const float Sp = Deg > 40.f ? 740.f : V;
			const float Sn = std::sin(Deg * 3.14159265f / 180.f), Cs = std::cos(Deg * 3.14159265f / 180.f), Rise = Sp / Fps * Sn / Cs;
			std::vector<FFrame> Ramp;
			for (int I = 0; I < 90; ++I)
			{
				const bool bOn = I >= 20 && I < 60;
				const float Z = 96.f + Rise * static_cast<float>(std::clamp(I - 20, 0, 40)) - (I == 60 ? Rise * 0.5f : 0.f);
				Ramp.push_back({ I * Sp / Fps, Z, true, bOn ? -Sn : 0.f, bOn ? Cs : 1.f });
			}
			const std::vector<float> PR = Pivot(Ramp, Fps);
			float RampOff = 0.f;
			for (size_t I = 0; I < PR.size(); ++I) RampOff = std::max(RampOff, std::fabs(PR[I] - Ramp[I].Z));
			Check(RampOff < 0.5f + Rise * 0.5f, "a " + Num(Deg) + " degree ramp: followed as it is, on and off it (at most " + Num(RampOff) + " cm off)");
			Check(std::fabs(PR[40] - Ramp[40].Z) < 0.01f && MaxPop(PR) < CS::GateStepPopCm, "on the ramp: no lag, and no frame the gate calls a step");
		}
		// a jump: in the air the offset is nothing, the pivot follows him exactly
		std::vector<FFrame> J;
		for (int I = 0; I < 90; ++I)
		{
			const float T = (I - 30) / Fps;
			const bool bAir = I >= 30 && T < 0.9f;
			J.push_back({ I * V / Fps, bAir ? 96.f + 480.f * (T / 0.9f) * (1.f - T / 0.9f) : 96.f, !bAir, 0.f, 1.f });
		}
		const std::vector<float> PJ = Pivot(J, Fps);
		float JOff = 0.f;
		for (size_t I = 0; I < PJ.size(); ++I) JOff = std::max(JOff, std::fabs(PJ[I] - J[I].Z));
		Check(JOff < 0.01f, "a 1.2 m jump: the pivot follows him exactly, takeoff and landing included (" + Num(JOff) + " cm)");
		// a jump straight after a step: the offset lets go fast in the air
		{
			CS::FStep S;
			float Off = 0.f;
			for (int I = 0; I < 10; ++I) Off = CS::StepOffset(S, I * 20.f, 0.f, 96.f, true, 0.f, 0.f, 1.f, 1.f / 30.f);
			Off = CS::StepOffset(S, 200.f, 0.f, 131.f, true, 0.f, 0.f, 1.f, 1.f / 30.f);
			const float After = Off;
			for (int I = 0; I < 6; ++I) Off = CS::StepOffset(S, 220.f + I * 20.f, 0.f, 140.f + I * 10.f, false, 0.f, 0.f, 1.f, 1.f / 30.f);
			Check(After < -25.f && std::fabs(Off) < 1.5f, "a jump just after a step: the step's offset (" + Num(After) + " cm) is gone 0.2 s into the air (" + Num(Off) + ")");
		}
		// the landing frame is not a step: falling 20 cm in the frame he touches down
		{
			CS::FStep S;
			CS::StepOffset(S, 0.f, 0.f, 600.f, false, 0.f, 0.f, 1.f, 1.f / 30.f);
			for (int I = 1; I < 20; ++I) CS::StepOffset(S, I * 10.f, 0.f, 600.f - I * 20.f, false, 0.f, 0.f, 1.f, 1.f / 30.f);
			const float Off = CS::StepOffset(S, 200.f, 0.f, 200.f, true, 0.f, 0.f, 1.f, 1.f / 30.f);
			Check(Off == 0.f, "the frame he lands is not a step (the fall is followed as it is)");
		}
		// a respawn: taken whole
		{
			CS::FStep S;
			for (int I = 0; I < 5; ++I) CS::StepOffset(S, I * 20.f, 0.f, 96.f, true, 0.f, 0.f, 1.f, 1.f / 30.f);
			Check(CS::StepOffset(S, 5000.f, 0.f, 96.f, true, 0.f, 0.f, 1.f, 1.f / 30.f) == 0.f && CS::StepOffset(S, 5020.f, 0.f, 900.f, true, 0.f, 0.f, 1.f, 1.f / 30.f) == 0.f,
				"a respawn or a scene's cut (over TeleportCm in a frame) is taken whole");
		}
		// the first frame and a zero frame time
		{
			CS::FStep S;
			Check(CS::StepOffset(S, 0.f, 0.f, 500.f, true, 0.f, 0.f, 1.f, 1.f / 30.f) == 0.f && CS::StepOffset(S, 0.f, 0.f, 535.f, true, 0.f, 0.f, 1.f, 0.f) == 0.f, "the first frame and a zero frame time give nothing");
		}
		// at 60 fps (a phone) the same step moves half as far a frame
		std::vector<FFrame> Up60;
		for (int I = 0; I < 180; ++I) Up60.push_back({ I * V / 60.f, I >= 60 ? 131.f : 96.f, true, 0.f, 1.f });
		Check(MaxStepPerFrame(Pivot(Up60, 60.f)) <= CS::GateStepPopCm * 0.5f, "at 60 fps a 35 cm step moves the pivot under 4 cm a frame");
	}

	// 2. when the guard steps in
	{
		auto Engaged = [](int BadFrames, bool bUrgent)
		{
			float BadFor = 0.f;
			int First = -1;
			for (int I = 0; I < 60; ++I)
			{
				const bool bBad = I < BadFrames;
				BadFor = CS::BadTime(BadFor, bBad, 1.f / 30.f);
				if (CS::Engage(BadFor, bBad, bUrgent) && First < 0) First = I;
			}
			return First;
		};
		Check(Engaged(6, false) < 0, "a view bad for 0.2 s (a pillar or a rope passing behind him) is left alone");
		Check(Engaged(10, false) < 0, "a view bad for 0.33 s is left alone");
		const int E = Engaged(20, false);
		Check(E >= 10 && E <= 11, "a view bad for longer is taken after 0.35 s (frame " + std::to_string(E) + ")");
		Check(Engaged(20, true) == 0, "an urgent view (in his capsule, a mesh, 75 cm from his head, a boss, his own look-up) is taken at once");
		Check(Engaged(0, true) < 0, "a fine view is never taken");
		// the mandir walk's lamps as the finder measured them: the guard's tests failed for a few frames at each lamp
		float BadFor = 0.f;
		int Old = 0, New = 0;
		bool bWasOld = false, bWasNew = false;
		for (int I = 0; I < 62 * 30; ++I)
		{
			const float T = I / 30.f;
			bool bBad = false;
			for (const float L : { 3.5f, 10.0f, 13.3f, 19.9f, 32.0f, 43.0f, 48.7f, 61.0f }) bBad = bBad || (T >= L && T < L + 0.2f);
			BadFor = CS::BadTime(BadFor, bBad, 1.f / 30.f);
			const bool bO = bBad, bN = CS::Engage(BadFor, bBad, false);
			Old += bO && !bWasOld;
			New += bN && !bWasNew;
			bWasOld = bO;
			bWasNew = bN;
		}
		Check(Old == 8 && New == 0, "the mandir walk's eight brief occlusions: the old guard rose eight times, the steady one never (" + std::to_string(Old) + ", " + std::to_string(New) + ")");
	}

	// 3. how the guard moves
	{
		Check(CS::GuardEase(true, false) == CS::UrgentEaseS && CS::GuardEase(false, false) == CS::RaiseInS && CS::GuardEase(false, true) == CS::HomeS,
			"the guard eases at 0.12 when urgent, 0.25 in and 0.25 home otherwise");
		// a 20 degree raise taken non-urgently: the view's change a frame, the raise times the blend
		float Raise = 0.f, Mix = 0.f, Was = 0.f, MaxStep = 0.f, OldStep = 0.f, OldRaise = 0.f;
		for (int I = 0; I < 60; ++I)
		{
			const float Dt = 1.f / 30.f;
			Raise += (20.f - Raise) * CS::Damp(CS::GuardEase(false, false), Dt);
			Mix = CS::Mix(Mix, true, false, CS::GuardInS, CS::GuardOutS, Dt);
			const float View = Raise * Mix;
			MaxStep = std::max(MaxStep, std::fabs(View - Was));
			Was = View;
			const float OldWas = OldRaise;
			OldRaise += (20.f - OldRaise) * CS::Damp(0.12f, Dt);
			OldStep = std::max(OldStep, OldRaise - OldWas);
		}
		Check(MaxStep < 1.5f && OldStep > 3.f, "a 20 degree raise: at most " + Num(MaxStep) + " degrees a frame (it was " + Num(OldStep) + ", the first frame)");
		Check(CS::Mix(0.f, true, true, CS::GuardInS, CS::GuardOutS, 1.f / 30.f) == 1.f, "an urgent view's blend is whole at once");
		Check(CS::Mix(0.003f, false, false, CS::GuardInS, CS::GuardOutS, 1.f / 30.f) == 0.f && CS::Mix(0.996f, true, false, CS::GuardInS, CS::GuardOutS, 1.f / 30.f) == 1.f, "the blend ends at 0 and 1");
		float M = 1.f;
		int Frames = 0;
		while (M > 0.f && Frames < 100) { M = CS::Mix(M, false, false, CS::GuardInS, CS::GuardOutS, 1.f / 30.f); ++Frames; }
		Check(Frames > 10 && Frames < 60, "the blend out takes " + std::to_string(Frames) + " frames at 30 fps (not one)");
	}

	// 4. the low-lens rule
	{
		Check(CS::R9Pitch(354.f, 15.f) == -15.f && CS::R9Pitch(-6.f, 15.f) == -15.f, "-6 stored as 354: the 15 degree try is 15 down");
		Check(CS::R9Pitch(340.f, 15.f) == -20.f, "a view already 20 down stays 20 down (the raw 340 took the 15 degree try, raising it)");
		Check(CS::R9Pitch(330.f, 45.f) == -45.f && CS::R9Pitch(10.f, 30.f) == -30.f, "the 30 and 45 degree tries");
		CS::FR9 S;
		float Was = 0.f, MaxJump = 0.f;
		int Held = 0;
		for (int I = 0; I < 120; ++I)
		{
			const bool bOn = CS::R9Step(S, I == 3, 30.f, 1.f / 30.f);
			MaxJump = std::max(MaxJump, std::fabs(S.Mix - Was));
			Was = S.Mix;
			Held += bOn;
		}
		Check(MaxJump < 0.35f, "a single frame's reason: the move eases in (at most " + Num(MaxJump) + " of it a frame; it was all of it)");
		// 0.06 still moved the view a third of the way (5 to 15 degrees) in the frame it began, a pop the gate counts
		Check(MaxJump <= 0.15f, "camera2: the low-lens rule moves at most 0.15 of the way a frame (" + Num(MaxJump) + "; 0.32 at R9InS 0.06)");
		Check(Held >= 9 + 5 && Held < 90 && S.Mix == 0.f, "held 0.3 s after its reason, then eased out (" + std::to_string(Held) + " frames on), and gone");
		Check(S.Down == 30.f, "held at the Down it found");
	}

	// 5. the arm lets go slowly
	{
		Check(CS::Reach(-1.f, 200.f, 1.f / 30.f) == 200.f, "no history: the arm as it is");
		Check(CS::Reach(335.f, 90.f, 1.f / 30.f) == 90.f, "pulled in by something: in at once");
		float R = 90.f, MaxStep = 0.f;
		int Frames = 0;
		while (R < 330.f && Frames < 100) { const float N = CS::Reach(R, 335.f, 1.f / 30.f); MaxStep = std::max(MaxStep, N - R); R = N; ++Frames; }
		Check(MaxStep < 70.f && Frames > 4 && Frames < 20, "let go: back out over " + std::to_string(Frames) + " frames, at most " + Num(MaxStep) + " cm a frame (it was 245 in one)");
		Check(CS::Reach(300.f, 335.f, 1.f / 30.f) < 335.f && CS::Reach(300.f, 335.f, 1.f / 30.f) > 300.f, "never past the arm's own reach");
	}

	// 6. the last clamp
	{
		const CS::V3 Focus{ 100.0, 200.0, 156.0 };
		const double Yaw = 30.0;
		// a lens on the line, turned from -40 to -35: on the line at -35, same distance
		const CS::V3 OnA = CS::OnLine(Focus, Yaw, -40.0, 300.0), OnB = CS::OnLine(Focus, Yaw, -35.0, 300.0);
		const CS::V3 T = CS::TurnAbout(OnA, Focus, Yaw, -40.0, -35.0, 150.0, 1e5);
		Check(CS::Size(CS::Sub(T, OnB)) < 0.01, "a lens on the line turns onto the line at the clamped pitch");
		// Unreal's FRotator(P, Y, 0).Vector()
		const CS::V3 F = CS::Forward(-30.0, 90.0);
		Check(std::fabs(F.X) < 1e-9 && std::fabs(F.Y - std::cos(30.0 * CS::DegToRad)) < 1e-9 && std::fabs(F.Z + 0.5) < 1e-9, "the view's forward vector is Unreal's");
		// a lens 132 cm to the right of the line (the boss look's shoulder): the turn keeps it there and keeps his place
		const CS::V3 Right{ -std::sin(Yaw * CS::DegToRad), std::cos(Yaw * CS::DegToRad), 0.0 };
		const CS::V3 Off = CS::Add(OnA, CS::Mul(Right, 132.0));
		const CS::V3 T2 = CS::TurnAbout(Off, Focus, Yaw, -40.0, -35.0, 150.0, 1e5);
		Check(std::fabs(CS::Dot(CS::Sub(T2, Focus), Right) - 132.0) < 0.01, "a shoulder lens keeps its shoulder through the turn");
		Check(std::fabs(CS::Size(CS::Sub(T2, Focus)) - CS::Size(CS::Sub(Off, Focus))) < 0.01, "and its distance from his chest");
		Check(CS::Size(CS::Sub(CS::TurnAbout(Off, Focus, Yaw, -15.0, -15.0, 150.0, 1e5), Off)) < 1e-9, "no turn, in the distance band: the lens is left where it is");
		const CS::V3 Near = CS::OnLine(Focus, Yaw, -10.0, 90.0);
		Check(std::fabs(CS::Size(CS::Sub(CS::TurnAbout(Near, Focus, Yaw, -10.0, -10.0, 150.0, 700.0), Focus)) - 150.0) < 0.01, "a lens 90 cm off is taken out to 150 along its own line");
		Check(std::fabs(CS::Size(CS::Sub(CS::TurnAbout(CS::OnLine(Focus, Yaw, -10.0, 900.0), Focus, Yaw, -10.0, -10.0, 150.0, 700.0), Focus)) - 700.0) < 0.01, "a boss fight's lens 9 m off comes in to 7 m");
		// the boss band's edge: the guard's raised view at -14.9 and -15.1 by turns, the lens 132 cm right of the line
		double OldJump = 0.0, NewJump = 0.0;
		float Hold = 0.f;
		CS::V3 OldWas = Off, NewWas = Off;
		for (int I = 0; I < 60; ++I)
		{
			const double Was = I % 2 ? -15.1 : -14.9, Want = std::max(-15.0, Was);
			const CS::V3 Free = CS::Add(CS::OnLine(Focus, Yaw, Was, 300.0), CS::Mul(Right, 132.0));
			const bool bClamp = Want != Was;
			const CS::V3 OldL = bClamp ? CS::OnLine(Focus, Yaw, Want, CS::Size(CS::Sub(Free, Focus))) : Free;
			CS::V3 NewL = Free;
			if (bClamp)
			{
				Hold = CS::Mix(Hold, true, false, CS::ClampHoldS, CS::ClampHoldS, 1.f / 30.f);
				NewL = CS::Lerp(CS::TurnAbout(Free, Focus, Yaw, Was, Want, 150.0, 700.0), CS::OnLine(Focus, Yaw, Want, CS::Size(CS::Sub(Free, Focus))), Hold);
			}
			else if (Hold > 0.f)
			{
				Hold = CS::Mix(Hold, false, false, CS::ClampHoldS, CS::ClampHoldS, 1.f / 30.f);
				NewL = CS::Lerp(Free, CS::OnLine(Focus, Yaw, Was, CS::Size(CS::Sub(Free, Focus))), Hold);
			}
			if (I > 0) { OldJump = std::max(OldJump, CS::Size(CS::Sub(OldL, OldWas))); NewJump = std::max(NewJump, CS::Size(CS::Sub(NewL, NewWas))); }
			OldWas = OldL;
			NewWas = NewL;
		}
		Check(OldJump > 120.0 && NewJump < 30.0, "the boss band's edge crossed every frame: the lens jumped " + Num(OldJump) + " cm, now at most " + Num(NewJump));
		// held: onto the line (the boss band's look)
		float H = 0.f;
		for (int I = 0; I < 45; ++I) H = CS::Mix(H, true, false, CS::ClampHoldS, CS::ClampHoldS, 1.f / 30.f);
		Check(H == 1.f, "a clamp held 1.5 s is wholly on the line through his chest (the look it was made for)");
	}

	// 7. the phone's recenter
	Check(!CS::RecenterNow(0.f) && !CS::RecenterNow(60.f) && CS::RecenterNow(100.f) && CS::RecenterNow(590.f), "the recenter only while he moves (100 cm/s or more)");

	// 8. the gate's numbers are Tools/cam_steady_gate.py's
	{
		Check(0.22f < CS::GatePopDeg && CS::GateTiltRmsDeg > 0.19f && CS::GateEpisodeDeg < 12.f && CS::GatePopDeg < 2.0f,
			"the drift (0.22 degrees; the bob band 0.08-0.19 measured) passes; a 12 degree raise fails, and so does each measured pop (every one has a leg of 2.0 degrees or more)");
	}

	// 9. the wiring
	{
		const std::string Src = Root + "/LastGod/Source/LastGod/";
		const std::string Rig = ReadFile(Src + "Private/LGCameraRig.cpp"), RigH = ReadFile(Src + "Public/LGCameraRig.h");
		const std::string G = ReadFile(Src + "Private/LGCameraGuard.cpp"), GH = ReadFile(Src + "Public/LGCameraGuard.h");
		const std::string M = ReadFile(Src + "Private/LGCameraManager.cpp"), MH = ReadFile(Src + "Public/LGCameraManager.h");
		// the switch
		Check(Has(Rig, "CVarCamSteady(TEXT(\"lg.CamSteady\"), 1,") && Has(Rig, "TEXT(\"devCamSteady=\")") && Has(RigH, "static bool SteadyOn();"), "lg.CamSteady, on by default (0: as before), -devCamSteady= too");
		// the rig
		Check(Has(Rig, "StepOffsetZ = LGCore::CamSteady::StepOffset(Step, P.X, P.Y, P.Z, bGround, N.X, N.Y, N.Z, Dt);") && Has(Rig, "Move->CurrentFloor.HitResult.ImpactNormal"),
			"the rig eases the pivot through a step with the rule, from the floor under him");
		Check(Has(Rig, "Arm->TargetOffset = FVector(0.f, 0.f, -Lift * 0.25f + StepOffsetZ) + PranamAhead * PranamMix;"), "the arm's pivot carries the offset (the guard's pivot reads it too)");
		Check(Has(Rig, "LGCore::PitchRecenter(") && Has(Rig, "(!SteadyOn() || LGCore::CamSteady::RecenterNow(Arin->GetVelocity().Size2D()))"), "the phone's recenter runs only while he moves");
		// the guard
		Check(Has(G, "#include \"LGCore/LGCamSteady.h\""), "the guard uses LGCore/LGCamSteady.h");
		const std::string Play = Body(G, "void ULGCameraGuard::Play(");
		Check(Has(Play, "if (bSteady && !bOwnView && !bGiantFrame) SteadyArm(Arm, Root, ArmSock, Dt, POV);") && Has(Play, "const float HeadDist = FVector::Dist(bSteady ? ArmLens : L, Head);"),
			"the arm lets go slowly; the near test reads the arm's own lens");
		Check(Has(Play, "const bool bEngage = bSteady ? CS::Engage(BadFor, bBad, bUrgent) : bBad;") && Has(Play, "if (bEngage || bActive)") && Has(Play, "if (bEngage && SearchCool <= 0.f)"),
			"the guard steps in by the rule (lg.CamSteady 0: on the first bad frame, as before)");
		Check(Has(Play, "const bool bUrgent = !bSteady || bOwnView || Boss != nullptr || bLensInBody || bBuried || CS::HeadUrgent(HeadDist, bCalm);"), "urgent: his capsule, a mesh, 75 cm (camera6: not in calm play), a boss, his own look-up");
		Check(Has(Play, "const float EaseS = bSteady ? CS::GuardEase(bUrgent && bBad, Clear > 0.4f) : 0.12f;") && Has(Play, "Raise += (WantRaise - Raise) * Damp(EaseS, Dt);"), "the guard's turn and raise ease by the rule");
		Check(Has(Play, "GuardMix = CS::Mix(GuardMix, bGuardLens, bUrgent && bBad, CS::GuardInS, CS::GuardOutS, Dt);") && Has(Play, "POV.Location = FMath::Lerp(POV.Location, GLens, GuardMix);"),
			"the guard's view is blended with the arm's");
		Check(Has(Play, "(WorldBetween(W, Chest, L, 0.f, { Arin }) || WorldBetween(W, L, Chest, 0.f, { Arin }))"), "no boss: his head and his chest both hidden to count as behind");
		Check(Has(Play, "CS::R9Pitch(static_cast<float>(Ctrl.Pitch), Down)") && Has(Play, "if (CS::R9Step(R9, bFound, FoundDown, Dt))") && Has(Play, "const FRotator Look = (Aim - Lens).Rotation();"),
			"the low-lens rule: the short way round, eased and held, aimed at a steady point");
		Check(Has(Play, "const FRotator R(FMath::Min(Ctrl.Pitch, -Down), Ctrl.Yaw + Swing, 0.f);") && Has(Play, "const FRotator Look = (Chest - Lens).Rotation();"), "lg.CamSteady 0 keeps the old low-lens rule");
		Check(Has(Play, "if (LGUE3::R9On() && !Boss && !bGiantFrame && !bOwnView)") && Has(Play, "if (bOwnView && Up > 0.f) continue;"), "the player's own look-up still has nothing lowered or nudged (1.0.49 EYE)");
		const std::string Arm = Body(G, "void ULGCameraGuard::SteadyArm(");
		Check(Has(Arm, "ArmReach = CS::Reach(ArmReach, Now, Dt);") && Has(Arm, "Arm->GetUnfixedCameraPosition()") && Has(Arm, "POV.Location -= Dir * (Now - ArmReach);"),
			"the arm's lens comes back out along the engine's own line, the part its probe found clear");
		Check(Has(G, "return A && C && A->IsHidden() && C->IsA<UStaticMeshComponent>() && ULGCameraRig::SteadyOn();") && Count(G, "CollisionOnly(") == 4,
			"a collision-only box (a hidden static mesh actor) hides nothing in the sight tests, the buried-lens test and the clutter count");
		Check(!Has(Body(G, "bool ULGCameraGuard::KeepOutOfWalls("), "CollisionOnly"), "the lens is still kept out of those boxes themselves (the QA's wall test)");
		Check(Has(G, "BandHold = CS::Mix(BandHold, true, false, CS::ClampHoldS, CS::ClampHoldS, Dt);") && Count(G, "CS::TurnAbout(") == 1 && Has(G, "else InOutPOV.Location = Focus - InOutPOV.Rotation.Vector() * Dist;"),
			"the guard's band clamp turns about his chest (lg.CamSteady 0: on the line at once, as before)");
		Check(Has(GH, "float GetGuardMix() const { return GuardMix; }") && Has(GH, "float GetR9Mix() const { return R9.Mix; }"), "the probe can read the guard's shares");
		// the manager
		Check(Has(M, "const FVector Focus = Arin->GetActorLocation() + FVector(0.f, 0.f, 60.f + StepZ);"), "the last clamp's focus eases through a step");
		Check(Has(M, "ClampHold = CS::Mix(ClampHold, true, false, CS::ClampHoldS, CS::ClampHoldS, DeltaTime);") && Has(M, "CS::TurnAbout(MgrV3Of(POV.Location), MgrV3Of(Focus), POV.Rotation.Yaw, Was, Want,")
			&& Has(M, "else POV.Location = Focus - POV.Rotation.Vector() * Dist;"), "the last clamp turns about his chest and eases onto the line (lg.CamSteady 0: as before)");
		Check(Has(M, "LGUE3::SweepLens(GetWorld(), Hit, Focus, POV.Location, ECC_Camera, 12.f, Q)") && Has(MH, "float ClampHold = 0.f;"), "a lens the clamp moved still comes in front of walls (camera3: real ones)");
		// the probe
		const size_t Cache = M.find("if (bChanged) SetCameraCachePOV(POV);"), Probe = M.find("CamProbe f=%llu"), Audit = M.find("if (G) G->AuditFinal(POV);");
		Check(Cache != std::string::npos && Probe != std::string::npos && Audit != std::string::npos && Cache < Probe && Probe < Audit, "the probe logs the final view, after every clamp and the fall hold");
		Check(Has(M, "TEXT(\"CamProbe f=%llu t=%.3f l=%.1f,%.1f,%.1f p=%.2f y=%.2f cp=%.2f cy=%.2f r=%.1f,%.1f,%.1f az=%.1f g=%d v=%.0f m=%s ac=%.2f gb=%d hd=%.0f fo=%.1f sc=%d si=%d sh=%d sy=%.1f su=%.1f sk=%.2f\")"),
			"the probe's line is the one Tools/cam_steady_gate.py reads (camera2: the arm's pitch, the guard's reasons and the lens's distance from his head after m=; camera4: the arm's lag along its line; camera7: covered, in a solid, solids hidden and the way round last)");
		Check(Has(M, "FRotator::NormalizeAxis(Arm ? Arm->PreviousDesiredRot.Pitch : Ctl.Pitch), G ? G->GetProbeWhy() : 0, G ? G->GetProbeHeadCm() : 0.f, G ? G->GetFollowCm() : 0.f, Sc, bSi ? 1 : 0, Sh, Sa.Yaw, Sa.Up, Sa.In);"), "camera2: ac is the pitch the spring arm used this frame");
		Check(Has(M, "TAutoConsoleVariable<int32> CVarCamProbe(TEXT(\"lg.CamProbe\"), 0,") && Has(M, "TEXT(\"devCamProbe\")") && M.find("#if !UE_BUILD_SHIPPING", Cache) < Probe,
			"lg.CamProbe or -devCamProbe, off by default, not in Shipping");
		for (const char* Flag : { "TEXT('G')", "TEXT('R')", "TEXT('C')", "TEXT('A')", "TEXT('W')", "TEXT('N')", "TEXT('E')", "TEXT('U')", "TEXT('D')", "TEXT('B')", "TEXT('F')", "TEXT('K')", "TEXT('S')", "TEXT('L')", "TEXT('Z')", "TEXT('V')", "TEXT('T')", "TEXT('X')" })
			Check(Has(M, Flag), std::string("the probe marks ") + Flag);
	}

	// 10. camera2 (the b16 runs: the flat-ground tilt episodes, the pops and the lens jumps left after 1.0.49's steady camera)
	{
		const float Dt = 1.f / 30.f;
		// a raise stops growing once the view is fine again (the mandir's 34.13 dip: bad for 0.24 s, the raise grew to 17
		// degrees until home and took 1.7 s over 3 degrees)
		Check(CS::RaiseHold(10.f, 20.f, true, false) == 20.f && CS::RaiseHold(10.f, 20.f, false, true) == 20.f, "while the view is bad, and once home, the guard eases to what it wants");
		Check(CS::RaiseHold(10.f, 20.f, false, false) == 10.f && CS::RaiseHold(20.f, 10.f, false, false) == 10.f && CS::RaiseHold(-6.f, 12.f, false, false) == -6.f,
			"between (fine again, not yet home): it never raises further, only less");
		auto Dip = [&](bool bNew, float& Peak)
		{
			float Raise = 0.f, Clear = 0.f, Over = 0.f;
			Peak = 0.f;
			for (int I = 0; I < 150; ++I)
			{
				const bool bBad = I < 7;
				Clear = bBad ? 0.f : Clear + Dt;
				const bool bHome = Clear > 0.4f;
				float Want = bHome ? 0.f : 20.f;
				if (bNew) Want = CS::RaiseHold(Raise, Want, bBad, bHome);
				const float Ease = bNew ? CS::GuardEase(bBad, bHome) : (bBad ? CS::UrgentEaseS : (bHome ? 0.45f : CS::RaiseInS));
				Raise += (Want - Raise) * CS::Damp(Ease, Dt);
				Peak = std::max(Peak, Raise);
				Over += Raise >= CS::GateTiltedDeg ? Dt : 0.f;
			}
			return Over;
		};
		float PeakOld = 0.f, PeakNew = 0.f;
		const float OverOld = Dip(false, PeakOld), OverNew = Dip(true, PeakNew);
		Check(OverOld > 1.3f && PeakOld > 15.f, "the 1.0.49 guard on a 0.24 s bad view: " + Num(PeakOld) + " degrees, " + Num(OverOld) + " s over 3 (the mandir run: 17, 1.73 s)");
		Check(OverNew < 0.7f * OverOld && PeakNew < PeakOld - 3.f, "camera2 on the same: " + Num(PeakNew) + " degrees, " + Num(OverNew) + " s over 3 (the level answer, not tested here, is what keeps flat ground from raising at all)");
		Check(CS::HomeS <= 0.25f, "camera2: home at 0.25 (" + Num(CS::HomeS) + "; 0.45 doubled every dip's way back)");

		// the low-lens rule's try order and its look
		CS::FR9 S;
		float T[4];
		Check(CS::R9Tries(S, T) == 3 && T[0] == 15.f && T[1] == 30.f && T[2] == 45.f, "off: tries 15, 30, 45");
		S.Mix = 0.5f;
		S.Down = 30.f;
		Check(CS::R9Tries(S, T) == 3 && T[0] == 30.f && T[1] == 15.f && T[2] == 45.f, "on at 30: 30 first (the flips 15-30-15 were 13 degree pops)");
		CS::FR9 E;
		float MaxStep = 0.f, Last = -1.f;
		for (int I = 0; I < 60; ++I)
		{
			CS::R9Step(E, true, I < 20 ? 15.f : 45.f, Dt);
			if (Last >= 0.f) MaxStep = std::max(MaxStep, std::fabs(E.DownNow - Last));
			Last = E.DownNow;
		}
		Check(MaxStep < 5.f && std::fabs(E.DownNow - 45.f) < 2.f, "a new try's look eases there (at most " + Num(MaxStep) + " degrees a frame; 30 at once before), there in 1.3 s (" + Num(E.DownNow) + ")");
		for (int I = 0; I < 120; ++I) CS::R9Step(E, false, 15.f, Dt);
		Check(E.Mix == 0.f && E.DownNow == -1.f && E.Reach == -1.f, "gone: its look and reach forgotten");
		Check(!CS::R9MayLook(true, false, 0.3f) && CS::R9MayLook(true, true, 0.3f) && CS::R9MayLook(true, false, 0.f) && !CS::R9MayLook(false, true, 0.f),
			"under the guard it lowers the lens only out of a mesh (two rules turning one view made the ch2 run's 175.65 and 179.30 pops)");

		// the level answer: in along the arm's own line, the pitch kept
		float L[CS::LevelMaxTries];
		Check(CS::LevelTries(300.f, 150.f, L) == 6 && L[0] == 275.f && L[5] == 150.f && CS::LevelTries(160.f, 150.f, L) == 0 && CS::LevelTries(2000.f, 0.f, L) == CS::LevelMaxTries,
			"tries in 25 cm steps, never nearer than the floor, at most 8");
		Check(std::fabs(CS::ReachAtDistance(0, 0, 0, 1, 0, 0, 150.0) - 150.f) < 0.01f && std::fabs(CS::ReachAtDistance(0, 0, 30, -1, 0, 0, 150.0) - 146.97f) < 0.01f
			&& CS::ReachAtDistance(0, 0, 200, -1, 0, 0, 150.0) == 0.f, "the reach that keeps the lens 150 cm from his chest and head");
		float Held = 150.f;
		int Out = 0;
		while (Held >= 0.f && Out < 300) { Held = CS::LevelOut(Held, 300.f, Dt); ++Out; }
		Check(CS::LevelOut(-1.f, 300.f, Dt) == -1.f && Out > 8 && Out < 60, "let go: back out over " + std::to_string(Out) + " frames, then off");
		float Ups[4];
		CS::SearchUps(true, Ups);
		Check(Ups[0] == 0.f && Ups[1] == 10.f && Ups[3] == 40.f && CS::SearchLevelRaiseCost > CS::SearchRaiseCost, "in level play the search tries small raises and pays more for them");
		CS::SearchUps(false, Ups);
		Check(Ups[1] == 20.f && Ups[2] == 40.f && Ups[3] == 55.f, "boss fights, his own look-up and lg.CamSteady 0 keep 0, 20, 40, 55");

		// a respawn, a lock-on, the nudge
		Check(CS::PivotJumped(151, 0, 0) && !CS::PivotJumped(100, 100, 0) && CS::PivotJumped(0, 0, -151) && !CS::PivotJumped(0, 0, 149), "a pivot jump of TeleportCm is a respawn");
		float Lock = 0.f, Now = 0.f, OldStep = 0.f, NewStep = 0.f;
		for (int I = 0; I < 60; ++I)
		{
			const float WasLock = Lock, WasNow = Now;
			Lock += (1.f - Lock) * CS::Damp(0.05f, Dt);
			Now = CS::LockRiseMix(Now, Lock, Dt);
			OldStep = std::max(OldStep, (Lock - WasLock) * 30.f);
			NewStep = std::max(NewStep, (Now - WasNow) * 30.f);
		}
		Check(OldStep >= CS::GateStepPopCm && NewStep < 0.5f * CS::GateStepPopCm && Now > 0.99f, "a lock-on's 30 cm rise: at most " + Num(NewStep) + " cm a frame (" + Num(OldStep) + " before)");
		Check(CS::NudgeWantPitch(-0.45f, 0.7f, false) == 0.f && CS::NudgeWantPitch(-0.55f, 0.7f, false) < 0.f && CS::NudgeWantPitch(-0.45f, 0.7f, true) < 0.f && CS::NudgeWantPitch(-0.35f, 0.7f, true) == 0.f,
			"the nudge starts past -0.5 and holds to -0.4 (on one line it flipped on and off with his stride)");
	}

	// 11. camera2's wiring
	{
		const std::string Src = Root + "/LastGod/Source/LastGod/";
		const std::string G = ReadFile(Src + "Private/LGCameraGuard.cpp"), GH = ReadFile(Src + "Public/LGCameraGuard.h"), Rig = ReadFile(Src + "Private/LGCameraRig.cpp");
		const std::string Play = Body(G, "void ULGCameraGuard::Play("), Clear = Body(G, "void ULGCameraGuard::ClearPlay(");
		Check(Has(GH, "void ClearPlay();") && Has(Clear, "Swing = Raise = WantSwing = WantRaise = SearchCool = Clear = 0.f;") && Has(Clear, "R9 = LGCore::CamSteady::FR9();") && Has(Clear, "Level = LGCore::CamSteady::FLevel();"),
			"ClearPlay forgets the guard's raise, R9 and the level answer");
		Check(Has(G, "if (bCine && ULGCameraRig::SteadyOn()) ClearPlay();") && Count(G, "ClearPlay();") >= 3, "a scene and the end of play forget them (sthan 29.47: a raise left from a scene, -16.6 degrees in one frame)");
		Check(Has(Play, "if (bPlayPivot && !Boss && !bGiantFrame && CS::PivotJumped(Root.X - PlayPivot.X, Root.Y - PlayPivot.Y, Root.Z - PlayPivot.Z))") && Has(Play, "Arm->PreviousDesiredLoc = Root;")
			&& Has(Play, "LGUE3::SweepLens(W, Hit, Root, End, Arm->ProbeChannel, Arm->ProbeSize, QJ)"),
			"a respawn: forgotten, and the lens seated at once where the arm's own probe allows (no fly-in from 11 m); not a boss's grab or blow (b16 ch2: 16 moves of 1.7-2.6 m in a frame in the Drowned fight)");
		// (the jump itself is read once more, earlier, for the giant framing's let-go; the rule's own line is this one)
		Check(Play.find("const bool bGiantFrame = ") < Play.find("if (bPlayPivot && !Boss && !bGiantFrame && CS::PivotJumped(") && Play.find("const ALGEnemy* Boss = nullptr;") < Play.find("if (bPlayPivot && !Boss && !bGiantFrame && CS::PivotJumped("),
			"the boss and the giant framing are known before the jump is judged");
		Check(Has(G, "const bool bKeepTurn = ULGCameraRig::SteadyOn() && !bHandOff;") && Has(G, "if (!bKeepTurn) InOutPOV.Rotation = FRotator(Ctrl.Pitch, Ctrl.Yaw, 0.f);"),
			"R8 moves the lens out of him and keeps the view's turn (the ch2 run's nine 16 degree flickers); lg.CamSteady 0 as before");
		Check(Has(Play, "const bool bLevelPlay = bSteady && !Boss && !bOwnView && !bGiantFrame;") && Has(Play, "const int32 N = CS::LevelTries(R0, MinReach, Tries);")
			&& Has(Play, "POV.Location = Root + Dir * Level.Reach;") && Has(Play, "bBehind = bBuried = false;"),
			"the level answer: a lens hidden or in clutter comes in along the arm before any raise (never in a boss fight or his own look-up)");
		Check(Has(Play, "return !LensInside(W, P, { Arin }) && !LensInWall(W, P, Arin) && LensClutter(W, P, 35.f, { Arin }) < 2 && !(Hid(Head, P) && Hid(Chest, P));"),
			"its lens is out of walls and meshes, and sees his head or his chest");
		Check(Has(Play, "WantRaise = CS::RaiseHold(Raise, WantRaise, bBad, Clear > 0.4f);") && Has(Play, "CS::SearchUps(bLevelPlay, Ups);"), "the raise held once fine; small raises in level play");
		Check(Has(Play, "if (bSteady) Lens = GuardOut(Lens);") && Has(Play, "GLens = GuardOut(GLens);"), "the guard's lens comes back out slowly too");
		Check(Has(Play, "if (bR9Waited && CS::R9MayLook(bLow || Clutter >= 2 || bIn, bIn, GuardMix))") && Has(Play, "const int32 N = CS::R9Tries(R9, Tries);") && Has(Play, "R9Lens(R9.DownNow, Lens);"),
			"R9: not under the guard unless in a mesh, its own try first, its look eased");
		Check(Has(Play, "if (bSteady) WantPitch = CS::NudgeWantPitch(static_cast<float>(Sc.Y), Tv, bNudgeDown);") && Has(Play, "else if (Sc.Y < -0.5f) WantPitch = FMath::RadiansToDegrees(FMath::Atan((Sc.Y + 0.4f) * Tv));"),
			"the nudge reads his body's steady height and holds its own edge (lg.CamSteady 0 as before)");
		Check(Has(Rig, "LockRiseNow = SteadyOn() ? LGCore::CamSteady::LockRiseMix(LockRiseNow, LockLift, Dt) : LockLift;") && Has(Rig, "+ LockRiseNow * LockRise +"), "the lock-on's rise eased in steady play");
	}

	// 12. small
	// things do not push the camera, and every rule's move is eased in and out, at most 4 cm and 1 degree a frame
	{
		// the mandir's pieces (Scripts/build_mandir.py) as the guard measures them: half sizes, the upright one last
		struct FPiece { const char* Name; const char* Mesh; float HX, HY, HZ, R; bool bHidden; bool bSee; };
		const FPiece Pieces[] = {
			{ "a lamp's hidden box (50 x 50 x 240)", "Cube", 25.f, 25.f, 120.f, 125.f, true, false },
			{ "a lamp pillar", "mandir_lamp", 25.f, 25.f, 120.f, 125.f, false, false },
			{ "a porch column (50 x 50 x 340)", "Cube", 25.f, 25.f, 170.f, 172.f, false, false },
			{ "a stand lamp's hidden box", "Cube", 25.f, 25.f, 100.f, 106.f, true, false },
			{ "a bell line's rope (13.6 m of 2.4 cm)", "Cube", 680.f, 1.2f, 1.2f, 680.f, false, true },
			{ "a small bell", "mandir_bell", 9.f, 9.f, 12.f, 18.f, false, true },
			{ "the porch bell", "mandir_bell", 22.f, 22.f, 30.f, 43.f, false, true },
			{ "the tulsi's block", "Cube", 50.f, 50.f, 34.f, 79.f, false, true },
			{ "the tulsi's ledge", "Cube", 60.f, 60.f, 6.f, 85.f, false, true },
			{ "the tulsi plant", "fern-02", 20.f, 20.f, 28.f, 40.f, false, true },
			{ "a well post", "Cylinder", 7.f, 7.f, 70.f, 71.f, false, true },
			{ "the well's windlass (lying)", "Cylinder", 6.f, 100.f, 6.f, 100.f, false, true },
			{ "the gate's toran", "mandir_toran", 170.f, 10.f, 40.f, 175.f, false, true },
			{ "a garland", "mandir_garland_porch", 220.f, 8.f, 30.f, 225.f, false, true },
			{ "the village's banner pole", "banner_pole", 40.f, 40.f, 180.f, 190.f, false, false },
			{ "a barrel", "wooden_barrel_01", 35.f, 35.f, 45.f, 67.f, false, true },
			{ "a pebble", "rock_07", 30.f, 25.f, 20.f, 44.f, false, true },
			{ "a hanging cloth", "Plane_7", 100.f, 1.f, 150.f, 180.f, false, true },
			{ "a gate post's hidden box (90 x 110 x 420)", "Cube", 45.f, 55.f, 210.f, 220.f, true, false },
			{ "the carved gate", "mandir_gate", 250.f, 55.f, 335.f, 420.f, false, false },
			{ "a side wall's hidden skin", "Cube", 17.f, 1380.f, 150.f, 1390.f, true, false },
			{ "the courtyard floor", "Cube", 980.f, 1445.f, 60.f, 1747.f, false, false },
			{ "the hall steps", "Cube", 440.f, 60.f, 30.f, 445.f, false, false },
			{ "the well's ring", "Cylinder", 100.f, 100.f, 40.f, 147.f, false, false },
			{ "the exit's post", "Cube", 45.f, 12.5f, 150.f, 157.f, false, false },
			{ "a castle wall", "SM_castle_wall_scuhi", 30.f, 300.f, 250.f, 400.f, false, false },
			{ "a boulder", "new-boulder-01", 150.f, 140.f, 100.f, 230.f, false, false },
			{ "a fir", "fir-tree-01", 300.f, 300.f, 700.f, 820.f, false, false },
			{ "a burnt log ('urn' inside a word)", "burnt_log_02", 120.f, 20.f, 20.f, 124.f, false, false },
			{ "a hidden thin wall (sheets are drawn things only)", "Cube", 1.f, 500.f, 150.f, 520.f, true, false },
			{ "a floor's thin skin (a slab, not a sheet)", "Plane", 200.f, 200.f, 1.5f, 283.f, false, false },
			{ "the Vishnu murti", "SM_Murti_vishnu_LOD0", 40.f, 30.f, 100.f, 112.f, false, false },
		};
		for (const FPiece& P : Pieces)
		{
			const CS::ESee K = CS::SeeKind(P.Mesh, P.HX, P.HY, P.HZ, P.R, P.bHidden);
			Check(CS::SeeThrough(K) == P.bSee, std::string(P.Name) + (P.bSee ? " is see-through (" : " is real (") + CS::SeeName(K) + ")");
		}
		Check(!CS::SeeThrough(CS::SeeKind("SM_dry_grass_tbbqejqr_VarA", 20.f, 20.f, 20.f, 35.f, false, true)) && !CS::SeeThrough(CS::SeeKind("brand", 3.f, 3.f, 40.f, 40.f, false, false, true)),
			"never foliage instances or a body's own parts");
		// the hide at the lens: in the box or within SeeHideCm of it
		const CS::V3 Lo{ -25.0, -25.0, 0.0 }, Hi{ 25.0, 25.0, 240.0 };
		Check(CS::SeeLensIn({ 0.0, 0.0, 200.0 }, Lo, Hi) && CS::SeeLensIn({ 50.0, 0.0, 200.0 }, Lo, Hi) && !CS::SeeLensIn({ 60.0, 0.0, 200.0 }, Lo, Hi) && !CS::SeeLensIn({ 0.0, 0.0, 280.0 }, Lo, Hi),
			"SeeLensIn maths (no longer a hide rule)");

		// the governor: a rule's lens jumping 100 cm (camera2's level answer: 25-200 cm in one frame) and a 20 degree raise
		// taken at once (an urgent engagement) reach the view at most 4 cm and 1 degree a frame, eased in and out, never past
		const float Dt = 1.f / 30.f;
		CS::FGov Gv;
		CS::Govern(Gv, { 0.0, 0.0, 0.0 }, 0.f, 0.f, Dt, false);
		Check(Gv.bOn && Gv.Lens.X == 0.0 && Gv.Pitch == 0.f, "the first frame takes the rules' own offset (nothing jumps as it starts)");
		std::vector<float> Steps, Turns;
		double PrevX = 0.0;
		float PrevP = 0.f, MaxStep = 0.f, MaxTurn = 0.f, Over = 0.f;
		int Arrive = -1, ArriveP = -1;
		for (int K = 0; K < 150; ++K)
		{
			CS::Govern(Gv, { 100.0, 0.0, 0.0 }, -20.f, 0.f, Dt, false);
			Steps.push_back(static_cast<float>(Gv.Lens.X - PrevX));
			Turns.push_back(PrevP - Gv.Pitch);
			MaxStep = std::max(MaxStep, Steps.back());
			MaxTurn = std::max(MaxTurn, std::fabs(Turns.back()));
			Over = std::max({ Over, static_cast<float>(Gv.Lens.X - 100.0), -20.f - Gv.Pitch });
			if (Arrive < 0 && std::fabs(Gv.Lens.X - 100.0) < 1e-3) Arrive = K;
			if (ArriveP < 0 && std::fabs(Gv.Pitch + 20.f) < 1e-3f) ArriveP = K;
			PrevX = Gv.Lens.X;
			PrevP = Gv.Pitch;
		}
		Check(MaxStep <= CS::GovLensCapCm + 1e-3f && MaxTurn <= CS::GovTurnCapDeg + 1e-3f, "at most 4 cm and 1 degree a frame (" + Num(MaxStep) + " cm, " + Num(MaxTurn) + " deg)");
		Check(Steps[0] < 0.25f * MaxStep && Steps[1] > Steps[0] && Turns[0] < 0.25f * MaxTurn, "eased in: the first frame moves " + Num(Steps[0]) + " cm and " + Num(Turns[0]) + " deg");
		Check(Arrive > 0 && Steps[Arrive] < 1.f && Steps[Arrive - 1] < 1.5f && ArriveP > 0 && Turns[ArriveP] < 0.3f, "eased out: the last frames move under a centimetre and under 0.3 degrees");
		Check(Over <= 1e-4f && Arrive < 45 && ArriveP < 45, "never past the rules' view, and there within 1.5 s (" + std::to_string(Arrive) + ", " + std::to_string(ArriveP) + " frames)");
		// at 60 fps a frame moves half as far; a long frame (0.1 s, a phone's hitch) still 4 cm and 1 degree
		CS::FGov G60;
		CS::Govern(G60, { 0.0, 0.0, 0.0 }, 0.f, 0.f, 1.f / 60.f, false);
		float Max60 = 0.f;
		for (int K = 0; K < 120; ++K) { const double X0 = G60.Lens.X; CS::Govern(G60, { 0.0, 0.0, 300.0 }, 0.f, 0.f, 1.f / 60.f, false); Max60 = std::max(Max60, static_cast<float>(std::fabs(G60.Lens.X - X0) + std::fabs(G60.Lens.Z))); (void)X0; }
		CS::FGov GH;
		CS::Govern(GH, { 0.0, 0.0, 0.0 }, 0.f, 0.f, 0.1f, false);
		float MaxH = 0.f, MaxHT = 0.f;
		for (int K = 0; K < 40; ++K) { const double Z0 = GH.Lens.Z; const float P0 = GH.Pitch; CS::Govern(GH, { 0.0, 0.0, 300.0 }, 30.f, 0.f, 0.1f, false); MaxH = std::max(MaxH, static_cast<float>(GH.Lens.Z - Z0)); MaxHT = std::max(MaxHT, GH.Pitch - P0); }
		Check(MaxH <= CS::GovLensCapCm + 1e-3f && MaxHT <= CS::GovTurnCapDeg + 1e-3f, "a 0.1 s frame still moves at most 4 cm and 1 degree (" + Num(MaxH) + ", " + Num(MaxHT) + ")");
		CS::FGov G60b;
		CS::Govern(G60b, { 0.0, 0.0, 0.0 }, 0.f, 0.f, 1.f / 60.f, false);
		float M60 = 0.f;
		for (int K = 0; K < 120; ++K) { const double Z0 = G60b.Lens.Z; CS::Govern(G60b, { 0.0, 0.0, 300.0 }, 0.f, 0.f, 1.f / 60.f, false); M60 = std::max(M60, static_cast<float>(G60b.Lens.Z - Z0)); }
		Check(M60 <= 2.f + 1e-3f && Max60 > 0.f, "at 60 fps at most 2 cm a frame (" + Num(M60) + ")");
		// the yaw the short way round
		CS::FGov GY;
		CS::Govern(GY, { 0.0, 0.0, 0.0 }, 0.f, 170.f, Dt, false);
		for (int K = 0; K < 60; ++K) CS::Govern(GY, { 0.0, 0.0, 0.0 }, 0.f, -170.f, Dt, false);
		Check(std::fabs(CS::Wrap(GY.Yaw + 170.f)) < 0.01f, "a turn from 170 to -170 goes 20 degrees the short way (" + Num(GY.Yaw) + ")");
		// a true lens-in-wall emergency: the rules' view at once, and the next frames ease from there
		CS::FGov GE;
		CS::Govern(GE, { 0.0, 0.0, 0.0 }, 0.f, 0.f, Dt, false);
		CS::Govern(GE, { -150.0, 0.0, 0.0 }, -5.f, 0.f, Dt, true);
		Check(GE.Lens.X == -150.0 && GE.Pitch == -5.f && GE.LensV.X == 0.0, "a start (or a whole reset) takes the rules' view whole and starts again from rest");
		// the lens in a wall: the rules' lens at once (a wall pulls the arm in 140 cm), the aim still eased
		CS::FGov GW;
		CS::Govern(GW, { 0.0, 0.0, 0.0 }, 0.f, 0.f, Dt, false);
		CS::Govern(GW, { 140.0, 0.0, 0.0 }, -25.f, 0.f, Dt, false);
		CS::GovLensNow(GW, { 140.0, 0.0, 0.0 });
		Check(GW.Lens.X == 140.0 && GW.LensV.X == 0.0 && GW.Pitch > -CS::GovTurnCapDeg - 1e-3f && GW.Pitch < 0.f,
			"a lens-in-wall emergency moves the lens 140 cm at once and the aim only " + Num(-GW.Pitch) + " deg");
		// a jump over a held 20 degree raise: loose, it lets go eased, at most 3 degrees a frame, and is home in under 0.6 s
		CS::FGov GJ;
		CS::Govern(GJ, { 0.0, 0.0, 0.0 }, -20.f, 0.f, Dt, false);
		float JMax = 0.f, JPrev = GJ.Pitch, JFirst = -1.f;
		int JHome = -1;
		for (int K = 0; K < 30; ++K)
		{
			CS::Govern(GJ, { 0.0, 0.0, 0.0 }, 0.f, 0.f, Dt, false, CS::GovLooseMul);
			JMax = std::max(JMax, std::fabs(GJ.Pitch - JPrev));
			if (JFirst < 0.f) JFirst = std::fabs(GJ.Pitch - JPrev);
			JPrev = GJ.Pitch;
			if (JHome < 0 && std::fabs(GJ.Pitch) < 1e-3f) JHome = K;
		}
		Check(JMax <= CS::GovLooseMul * CS::GovTurnCapDeg + 1e-3f && JFirst < JMax && JHome > 0 && JHome < 18,
			"in the air a held raise lets go eased: " + Num(JFirst) + " deg the first frame, at most " + Num(JMax) + ", home in " + std::to_string(JHome + 1) + " frames");
		// the mandir's 45.07 dip as the rules made it (an urgent 20 degree raise in 0.12 s, held 1.2 s, home over 0.45 s):
		// 3 degrees or more a frame before; at most 1 after, and no frame moves more than the governor's cap
		float RulesMax = 0.f, GovMax = 0.f, R = 0.f, RPrev = 0.f;
		CS::FGov GD;
		CS::Govern(GD, { 0.0, 0.0, 0.0 }, 0.f, 0.f, Dt, false);
		float GPrev = 0.f;
		for (int K = 0; K < 120; ++K)
		{
			const float T = K * Dt;
			const float Want = (T >= 0.2f && T < 1.4f) ? -20.f : 0.f;
			R += (Want - R) * CS::Damp(Want < 0.f ? 0.12f : 0.45f, Dt);
			RulesMax = std::max(RulesMax, std::fabs(R - RPrev));
			RPrev = R;
			CS::Govern(GD, { 0.0, 0.0, 0.0 }, R, 0.f, Dt, false);
			GovMax = std::max(GovMax, std::fabs(GD.Pitch - GPrev));
			GPrev = GD.Pitch;
		}
		Check(RulesMax >= 3.f && GovMax <= CS::GovTurnCapDeg + 1e-3f, "the mandir's urgent raise: " + Num(RulesMax) + " degrees a frame as the rules made it, " + Num(GovMax) + " governed");
	}

	// 12b. (verify) what the governor must not cost: a turn, a respawn, him out of the frame or behind a lamp
	{
		const float Dt = Dt30();
		const double TanV = std::tan(26.0 * CS::DegToRad), TanH = TanV * 16.0 / 9.0;
		// the view's frame there and back, and Unreal's axes (right is +Y at yaw 0, up leans back as the view looks up)
		const CS::V3 A = CS::ToView({ 120.0, -40.0, 33.0 }, -17.0, 130.0), B = CS::FromView(A, -17.0, 130.0);
		const CS::V3 R0 = CS::ToView({ 0.0, 1.0, 0.0 }, 0.0, 0.0), U0 = CS::FromView({ 0.0, 0.0, 1.0 }, 30.0, 0.0);
		Check(std::fabs(B.X - 120.0) < 1e-6 && std::fabs(B.Y + 40.0) < 1e-6 && std::fabs(B.Z - 33.0) < 1e-6 && std::fabs(R0.Y - 1.0) < 1e-9 && std::fabs(U0.X + 0.5) < 1e-6 && U0.Z > 0.86,
			"an offset into the view's frame and back");
		// a wall holds the lens 100 cm in along a 305 cm arm while he turns at 220 degrees a second: the governed lens stays on
		// the arm (held in world axes it stood 45 cm and more off it)
		CS::FGov Gv, Gw;
		double Off = 0.0, OffWorld = 0.0;
		for (int K = 0; K < 60; ++K)
		{
			const double Yaw = K < 10 ? 0.0 : (K - 10) * 220.0 * Dt;
			const CS::V3 Want = CS::Mul(CS::Forward(-8.0, Yaw), 100.0);
			CS::Govern(Gv, CS::ToView(Want, -8.0, Yaw), 0.f, 0.f, Dt, false);
			CS::Govern(Gw, Want, 0.f, 0.f, Dt, false);
			Off = std::max(Off, CS::Size(CS::Sub(CS::FromView(Gv.Lens, -8.0, Yaw), Want)));
			OffWorld = std::max(OffWorld, CS::Size(CS::Sub(Gw.Lens, Want)));
		}
		Check(Off < 0.01 && OffWorld > 45.0, "a held pull-in turns with him (" + Num(Off) + " cm off; in world axes " + Num(OffWorld) + ")");
		// a respawn: the plain view of that frame stands 1100 cm off; governed on it, the lens is still flying home 2 s later,
		// governed from the next frame it is there
		CS::FGov Late, Now;
		CS::Govern(Now, { 1100.0, 0.0, 0.0 }, 0.f, 0.f, Dt, false);
		for (int K = 0; K < 60; ++K) { CS::Govern(Now, { 0.0, 0.0, 0.0 }, 0.f, 0.f, Dt, false); CS::Govern(Late, { 0.0, 0.0, 0.0 }, 0.f, 0.f, Dt, false); }
		Check(Now.Lens.X > 800.0 && Late.Lens.X == 0.0, "a respawn governed on its own frame flies in for seconds (" + Num(Now.Lens.X) + " cm left after 2 s); from the next frame, nothing to fly");

		// him in the frame. The guard swings the lens 150 degrees round him and its aim with it in 0.2 s; a wall then takes the
		// lens there at once: the governed aim alone had him out of the frame for over a second
		auto At = [&](const CS::V3& D, float P, float Y, double& X, double& Z)
		{
			const CS::V3 L = CS::ToView(D, P, Y);
			if (L.X <= 1.0) return false;
			X = L.Y / (L.X * TanH);
			Z = L.Z / (L.X * TanV);
			return std::fabs(X) <= 0.92 && std::fabs(Z) <= 0.92;
		};
		int OutKept = 0, OutBare = 0, Late62 = 0;
		float PitchMax = 0.f;
		CS::FGov Kp, Br;
		for (int K = 0; K < 150; ++K)
		{
			const float Ang = K < 10 ? 0.f : std::min(150.f, (K - 10) * 25.f);
			const CS::V3 D = CS::Mul(CS::Forward(-10.0, Ang), 300.0);	// from the rules' lens to him
			for (CS::FGov* G : { &Kp, &Br })
			{
				CS::Govern(*G, { 0.0, 0.0, 0.0 }, 0.f, Ang, Dt, false);
				double X = 9.0, Z = 9.0;
				if (G == &Kp)
				{
					float P = -10.f + G->Pitch, Y = G->Yaw;
					if (CS::GovKeepFrame(D, P, Y, TanH, TanV, 0.0, 0.0, Dt)) { G->Pitch = P + 10.f; G->Yaw = Y; }
					PitchMax = std::max(PitchMax, std::fabs(G->Pitch));
				}
				const bool bIn = At(D, -10.f + G->Pitch, G->Yaw, X, Z);
				if (!bIn) ++(G == &Kp ? OutKept : OutBare);
				if (G == &Kp && K >= 60 && std::fabs(X) > CS::GovKeepXY + 1e-3) ++Late62;
			}
		}
		Check(OutBare > 30 && OutKept == 0 && Late62 == 0, "a big swing: he is out of the frame " + std::to_string(OutBare) + " frames with the aim only governed, " + std::to_string(OutKept) + " with it kept on him");
		Check(PitchMax < 3.f, "and the aim that keeps him there turns, it does not tilt (" + Num(PitchMax) + " degrees at most)");
		// nothing to do while he is well inside; never further in than the rules' own view has him; behind the lens too
		float P = -8.f, Y = 3.f;
		Check(!CS::GovKeepFrame(CS::Mul(CS::Forward(-8.0, 0.0), 300.0), P, Y, TanH, TanV, 0.0, 0.0, Dt) && P == -8.f && Y == 3.f, "well inside the frame: the aim left as it is");
		const CS::V3 Side = CS::Mul(CS::Forward(-8.0, 34.0), 300.0);
		double X = 0.0, Z = 0.0;
		At(Side, -8.f, 0.f, X, Z);
		P = -8.f; Y = 0.f;
		Check(X > CS::GovKeepXY && !CS::GovKeepFrame(Side, P, Y, TanH, TanV, X, Z, Dt), "he stands where the rules' view has him (" + Num(X) + " of the half frame): left there");
		// between the two lines it turns 1 degree a frame at most on top of the governor's own turn (3 in the air), past the outer
		// one at once
		P = -8.f; Y = 0.f;
		const bool bTurn = CS::GovKeepFrame(Side, P, Y, TanH, TanV, 0.0, 0.0, Dt);
		float P3 = -8.f, Y3 = 0.f;
		CS::GovKeepFrame(Side, P3, Y3, TanH, TanV, 0.0, 0.0, Dt, CS::GovLooseMul);
		Check(bTurn && std::fabs(Y - 1.f) < 1e-3f && std::fabs(P + 8.f) < 1e-3f && std::fabs(Y3 - 3.f) < 1e-3f, "past the inner line the aim comes after him 1 degree a frame (" + Num(Y) + "; " + Num(Y3) + " in the air)");
		P = -8.f; Y = 0.f;
		CS::GovKeepFrame(CS::Mul(CS::Forward(-8.0, 100.0), 300.0), P, Y, TanH, TanV, 0.0, 0.0, Dt);
		Check(At(CS::Mul(CS::Forward(-8.0, 100.0), 300.0), P, Y, X, Z) && X < CS::GovEdgeXY, "beside the lens: in the frame on that same frame (" + Num(X) + ")");
		int Bad = 0;
		for (int Yw = -180; Yw < 180; Yw += 15)
			for (int Pt = -60; Pt <= 60; Pt += 10)
			{
				P = -15.f; Y = 0.f;
				CS::GovAimAt(CS::Mul(CS::Forward(Pt, Yw), 200.0), P, Y, TanH, TanV, 0.85, 0.85);
				if (!At(CS::Mul(CS::Forward(Pt, Yw), 200.0), P, Y, X, Z) || std::fabs(X) > 0.851 || std::fabs(Z) > 0.851) ++Bad;
			}
		Check(Bad == 0, "from any side, over or under: the aim turned until he is on the line (" + std::to_string(Bad) + " of 312 not)");

		// the lens on its way across comes no nearer than 150 cm, or than the rules' lens
		const CS::V3 N = CS::GovFloor({ 30.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 }, 300.0), N2 = CS::GovFloor({ 30.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 }, 90.0), N3 = CS::GovFloor({ 200.0, 5.0, 0.0 }, { 0.0, 0.0, 0.0 }, 300.0);
		Check(std::fabs(CS::Size(N) - 150.0) < 1e-6 && std::fabs(CS::Size(N2) - 90.0) < 1e-6 && N3.X == 200.0 && N3.Y == 5.0, "a lens crossing past him keeps 150 cm off, or the rules' own distance");

		// a lamp between the lens and him (its own box; the arm goes out past it): his chest and his head both behind it
		const CS::V3 Lo{ -25.0, -25.0, 0.0 }, Hi{ 25.0, 25.0, 240.0 };
		Check(CS::SegInBox({ -300.0, 0.0, 200.0 }, { 100.0, 0.0, 120.0 }, Lo, Hi) && CS::SegInBox({ -300.0, 0.0, 200.0 }, { 100.0, 0.0, 165.0 }, Lo, Hi)
			&& !CS::SegInBox({ -300.0, 0.0, 200.0 }, { 100.0, 80.0, 120.0 }, Lo, Hi) && !CS::SegInBox({ -300.0, 0.0, 200.0 }, { -60.0, 0.0, 120.0 }, Lo, Hi) && !CS::SegInBox({ -300.0, 0.0, 300.0 }, { 100.0, 0.0, 260.0 }, Lo, Hi)
			&& CS::SegInBox({ 0.0, 0.0, 400.0 }, { 0.0, 0.0, 100.0 }, Lo, Hi) && !CS::SegInBox({ 30.0, 0.0, 400.0 }, { 30.0, 0.0, 100.0 }, Lo, Hi),
			"a lamp covers him only from behind it: not beside it, not past him, not under the line");
		Check(CS::SeeCoverLookS + Dt <= 1.5f, "a thin prop truly covering him goes within 1.5 s, thumb or EYE");
	}

	// 13. camera3's wiring
	{
		const std::string Src = Root + "/LastGod/Source/LastGod/";
		const std::string G = ReadFile(Src + "Private/LGCameraGuard.cpp"), GH = ReadFile(Src + "Public/LGCameraGuard.h"), M = ReadFile(Src + "Private/LGCameraManager.cpp");
		const std::string Play = Body(G, "void ULGCameraGuard::Play("), Gov = Body(G, "bool ULGCameraGuard::Govern("), Tag = Body(G, "void ULGCameraGuard::TagSeeThrough(");
		Check(Has(G, "CVarCamSee(TEXT(\"lg.CamSee\"), 1,") && Has(G, "CVarCamGovern(TEXT(\"lg.CamGovern\"), 1,") && Has(G, "TEXT(\"devCamSee=\")") && Has(G, "TEXT(\"devCamGovern=\")"),
			"lg.CamSee and lg.CamGovern, on by default, -devCamSee= and -devCamGovern= too");
		Check(Has(G, "return ULGCameraRig::SteadyOn() && CVarCamSee.GetValueOnGameThread() != 0;") && Has(G, "return ULGCameraRig::SteadyOn() && CVarCamGovern.GetValueOnGameThread() != 0;")
			&& Has(G, "bool LGUE3::SeeThrough(const UPrimitiveComponent* C) { return C && C->ComponentHasTag(SeeTag()) && SeeOn(); }"),
			"both need lg.CamSteady (0 plays as before)");
		Check(Has(Body(G, "void ULGCameraGuard::SolidifyProps("), "TagSeeThrough(W);") && Has(Tag, "CS::SeeKind(TCHAR_TO_UTF8(*C->GetStaticMesh()->GetName())") && Has(Tag, "C->ComponentTags.AddUnique(SeeTag());")
			&& Has(Tag, "C->GetStaticMesh()->GetBounds().BoxExtent * C->GetComponentScale().GetAbs()") && !Has(Tag, "SetCollisionResponse"),
			"every level mesh classed by its own box and name and tagged; its collision left as the level made it (bodies still stop at a lamp)");
		Check(Has(G, "bool SkipSee(const UPrimitiveComponent* C) { return GSeeSkip && LGUE3::SeeThrough(C); }") && Count(G, "SkipSee(") >= 7,
			"the sight tests, the buried-lens test, the wall and clutter tests and the wall rule pass see-through props");
		Check(Has(Body(G, "bool ULGCameraGuard::KeepOutOfWalls("), "const FSeeSkip SeeScope(true);") && Has(Body(G, "bool ULGCameraGuard::KeepNearClear("), "const FSeeSkip SeeScope(true);")
			&& Has(Play, "const FSeeSkip SeeScope(true);") && Has(Play, "const FSeeSkip CountSee(false);\n		HideProps(") && !Has(Body(G, "void ULGCameraGuard::Measure("), "FSeeSkip"),
			"only while the camera decides: the props hidden between the lens and him and the QA's measures still count them");
		Check(Has(Play, "const bool bReal = LGUE3::SweepLens(W, Hit, Root, Want, Arm->ProbeChannel, Arm->ProbeSize, QA) && Hit.bBlockingHit;") && Has(Play, "POV.Location += Out - ArmSock;")
			&& Play.find("POV.Location += Out - ArmSock;") < Play.find("const FVector ArmLens = POV.Location;"),
			"the engine's arm stopped by a see-through prop is taken out past it before the guard's tests read its lens");
		Check(Count(Play, "LGUE3::SweepLens(W, Hit, Root, End, ECC_Camera, 18.f, QC)") == 3 && Has(Play, "LGUE3::SweepLens(W, Back, End, Root, ECC_Camera, 18.f, QC)") && Has(G, "if (LGUE3::SweepLens(W, Hit, Root, End, ECC_Camera, 15.f, Q)"),
			"the guard's tries, the low-lens rule and the hand-off sweep pass them too");
		Check(Has(G, "if (!SeeThrough(Hit.GetComponent())) return true;") && Has(G, "Q.AddIgnoredComponent(Hit.GetComponent());"), "SweepLens: the first hit that is not a see-through prop");
		// the hide at the lens
		const std::string Hide = Body(G, "void ULGCameraGuard::HideSeeThrough(");
		Check(CS::NearLineCm >= 10.f && CS::NearLineCm <= 25.f && CS::NearBeforeHimCm >= 20.f, "near fade: a ball round the line to him, short of him");
		const std::string HP = Body(G, "void ULGCameraGuard::HideProps("), NearB = Body(G, "void ULGCameraGuard::FadeNearLens("), MR = ReadFile(Src + "Private/LGMandirRuntime.cpp");
		Check(!Has(Hide, "SeeLensIn(") && !Has(Hide, "bNear") && !Has(Hide, "CS::SeeCoverS") && Has(Hide, "if (Over(C, Chest) && Over(C, Head)) bHide = (SeeCover.FindOrAdd(C, 0.f) += Dt) >= CS::SeeCoverLookS;"), "hidden only while it truly covers him, never for the lens near its box; thumb = EYE");
		Check(Has(HP, "C->GetCollisionResponseToChannel(ECC_Pawn) != ECR_Block);") && Has(HP, "if (!PropHidden.Contains(C) && (PropCover.FindOrAdd(C, 0.f) += Dt) < LGCore::CamSteady::SeeCoverLookS) break;") && !Has(HP, "IsFreeLooking() && !PropHidden"), "stuck: only collision-less mounds, never a wall or column; every crossing waits");
		Check(!Has(NearB, "Fan[7]") && !Has(NearB, "240.f") && !Has(NearB, "IsFreeLooking") && Has(NearB, "if (H.bStartPenetrating) continue;") && Has(NearB, "if (H.Distance > Len - CS::NearBeforeHimCm) continue;") && Has(NearB, "if (LGUE3::SeeOn() && !LGUE3::SeeThrough(C)) continue;") && Has(NearB, "C->SweepComponent(H, L, Chest, FQuat::Identity, Wide)") && Has(NearB, "LGCore::IsNearLensOccluder("), "near fade: on the line to him only, in front of him, never behind the lens, same ball for release");
		Check(Has(NearB, "if ((NearCover.FindOrAdd(C, 0.f) += Dt * 3.f) < CS::SeeCoverLookS) continue;") && Has(NearB, "if (!It.Key().IsValid() || !OnLine.Contains(It.Key().Get())) It.RemoveCurrent();") && Has(Body(G, "void ULGCameraGuard::RestoreVfx("), "NearCover.Reset();"),
			"b55o orbit: the near fade waits SeeCoverLookS too (the tulsi's fern blinked as the view swung past), its clock per crossing");
		Check(Count(G, "if (Arin && Arin->IsFreeLooking()) UE_LOG") == 0 && Count(G, "look-hide") == 0, "every hide logged in non-shipping builds, thumb or EYE");
		Check(!CS::SeeThrough(CS::SeeKind("Cube", 25.f, 25.f, 170.f, 172.f, false)) && !CS::SeeThrough(CS::SeeKind("mandir_lamp", 25.f, 25.f, 120.f, 125.f, false)) && !CS::SeeThrough(CS::SeeKind("Cube", 25.f, 25.f, 120.f, 125.f, true)), "pillars and lamp pillars stop the arm, never hidden");
		Check(CS::SeeThrough(CS::SeeKind("Cylinder", 7.f, 7.f, 70.f, 71.f, false)) && CS::SeeThrough(CS::SeeKind("Cube", 15.f, 15.f, 120.f, 122.f, false)) && CS::SeeThrough(CS::SeeKind("mandir_bell", 22.f, 22.f, 30.f, 43.f, false)) && CS::SeeThrough(CS::SeeKind("new-grass-clump-01", 30.f, 30.f, 40.f, 60.f, false)), "fence posts, bells and grass stay see-through (other chapters unchanged)");
		Check(Has(MR, "FAct Orbit(const TCHAR* Name, bool bEye") && Has(MR, "if (bEye) A->BeginFreeLook();") && Has(MR, "Script.Add(Orbit(TEXT(\"bell-thumb\"), false));") && Has(MR, "Script.Add(Orbit(TEXT(\"threshold-thumb\"), false));") && Has(MR, "ORBIT FAIL"), "orbit test turns the thumb's way too; any blink fails");
		Check(CS::SeeCoverLookS >= 1.f && CS::SeeCoverLookS <= 1.5f, "a pillar swung past while he turns the view with EYE stays drawn (1-1.5 s)");
		Check(Has(Hide, "const bool bIn = bOn && ((!LGUE3::SolidOn() && bBody && (Over(C, Chest) || Over(C, Head))) || (SoftProps.Contains(C) && SoftLensIn(C, Lens, 10.f)));") && Has(Hide, "CS::SegInBox(") && Has(Gov, "HideSeeThrough(Arin, POV.Location, T);"), "shown again once off the line (camera7: once the lens is out of the soft thing)");
		Check(Has(Hide, "if (C->bHiddenInGame || (O && O->IsHidden())) continue;") && Has(Hide, "It.Value() > CS::SeeShowS")
			&& Has(Hide, "if (!PropHidden.Contains(C) && !NearHidden.Contains(C)) C->SetHiddenInGame(false);"),
			"a hidden see-through prop is shown again 0.4 s after; never one hidden by the level or another rule");
		Check(Has(Body(G, "void ULGCameraGuard::RestoreVfx("), "RestoreSee();") && Has(G, "if (!PropHidden.Contains(C) && !SeeHidden.Contains(C)) C->SetHiddenInGame(false);")
			&& Has(G, "if (!SeeHidden.Contains(C)) C->SetHiddenInGame(false);"), "a scene shows them again; the other hides do not show one this rule holds");
		// the governor
		Check(Has(G, "GovBaseLens = InOutPOV.Location + (GArm->GetUnfixedCameraPosition() - GArm->GetSocketLocation(USpringArmComponent::SocketName));") && G.find("GovBaseLens = InOutPOV.Location") < G.find("Play(Arin, Dt, InOutPOV);"),
			"the plain view is taken before any rule, with the arm's collision off");
		Check(Has(Gov, "const FRotator Base(ULGCameraRig::ClampPlayPitch(Raw.Pitch, false), Raw.Yaw, 0.f);") && Has(Gov, "const CS::V3 WantOff = CS::ToView(V3Of(POV.Location - BaseLens), Base.Pitch, Base.Yaw);")
			&& Has(Gov, "CS::Govern(Next, WantOff, WantP, WantY, T, false, Loose);") && Has(Gov, "FVector GL = BaseLens + FOf(CS::FromView(Next.Lens, Base.Pitch, Base.Yaw));"),
			"the offset from the band's plain view, in that view's own frame, is governed");
		Check(Has(Gov, "if (In(GL)) bEmergency = true;") && Has(Gov, "else if (const UPrimitiveComponent* B = Behind(GL)) bEmergency = Behind(POV.Location) != B;")
			&& Has(Gov, "else bEmergency = Graze(GL) && !Graze(POV.Location) && !In(POV.Location) && !Behind(POV.Location);") && Has(Gov, "CS::GovLensNow(Next, WantOff);") && Has(Gov, "GL = POV.Location;"),
			"a governed lens in a wall, or behind one the rules' lens is not behind, always takes the rules' lens (6 cm off the wall: not asked to be clear of it); one only close to a wall when the rules' is clear");
		Check(Has(Gov, "return LensInWall(W, L, Arin);") && Has(Gov, "LGUE3::SweepLens(W, Hit, Root, L, Probe, 12.f, Q) || LGUE3::SweepLens(W, Hit, Root, L, ECC_Camera, 12.f, Q)") && Has(Gov, "return WorldBetween(W, Root, L, 0.f, { Arin }, &Hit) ? Hit.GetComponent() : nullptr;")
			&& Has(Gov, "Cap->GetScaledCapsuleRadius() + 10.f"), "the emergencies: in scenery, behind it from his pivot, in him");
		Check(Has(Gov, "CS::GovFloor(V3Of(GL), V3Of(Focus), RulesDist)") && Has(Gov, "CS::GovKeepFrame(V3Of(Focus - GL), KP, KY, TanH, TanV, Rules.X, Rules.Y, T, Loose)") && Has(Gov, "bWhole = !LGCore::Stage::AirHeadInFrame(bSeen, Now.X, Now.Y);")
			&& Gov.find("CS::GovLensNow(Next, WantOff);") < Gov.find("CS::GovKeepFrame("),
			"the governed view keeps him in the frame where the rules' has him there (else the rules' view whole), after the lens is settled");
		Check(Has(Gov, "SincePlay < 0.25f") && Has(Gov, "!bGovMay") && Has(Play, "bGovMay = bLevelPlay;") && Has(Play, "const bool bLevelPlay = bSteady && !Boss && !bOwnView && !bGiantFrame;"),
			"not for a scene's hand-off, a boss fight, the giant framing or his own look-up");
		Check(Has(Gov, "const float Loose = !Move->IsMovingOnGround() || TalkBlend > 0.f ? CS::GovLooseMul : 1.f;") && !Has(Gov, "!Move->IsMovingOnGround() || Arin->IsCinematic()"),
			"in the air and under a spoken line's framing loose, never let go in one frame (a jump over a held raise)");
		Check(Has(Body(G, "void ULGCameraGuard::ClearPlay("), "Gov = LGCore::CamSteady::FGov();\n	bGovMay = bGovBase = false;") && Has(Gov, "|| !bGovBase ||") && Play.find("ClearPlay();") < Play.find("bGovMay = bLevelPlay;"),
			"a scene or a respawn starts the governor again from the rules' view, the frame after (the plain view of a respawn's own frame still stands where he died)");
		Check(Has(Play, "bJumped = true;\n			ClearPlay();") && Has(Play, "&& !bGiantFrame && !bJumped && Arm->IsCollisionFixApplied()"), "nor is a respawn's lens moved by where the arm stood before it");
		const size_t Near = M.find("bChanged |= G->KeepNearClear("), Gv = M.find("bChanged |= G->Govern(Arin, DeltaTime, POV,"), Fall = M.find("if (Arin && Arin->IsFallDying())"), Probe = M.find("CamProbe f=%llu");
		Check(Near != std::string::npos && Gv != std::string::npos && Near < Gv && Gv < Fall && Gv < Probe, "the manager governs after every clamp and wall rule, before the fall hold and the probe");
		Check(Has(M, "Arin->IsCinematic() || Arin->IsFallDying() || bBossNear || bOwnLook"), "not with a boss near, in a fall or his own look");
		Check(Has(M, "Flag(G && G->IsGoverning(), TEXT('V'));") && Has(M, "Flag(G && G->IsSeeThroughFrame(), TEXT('T'));") && Has(M, "G->IsArmPulled(Arm->IsCollisionFixApplied())"),
			"the probe marks V (governed), T (a see-through prop passed or hidden) and A only for a real pull-in");
		std::smatch Mt;
		Check(CS::GovLensCmS * Dt30() <= CS::GovLensCapCm + 1e-3f && CS::GovTurnDegS * Dt30() <= CS::GovTurnCapDeg + 1e-3f, "the governor's speeds are its caps at 30 fps");
	}

	// 14. camera4 (camera3's engine run b26: 227 zoom jumps in Chapter II and 327 in Chapter III, 180 and 268 of them the
	// spring arm's own lag: a blow's 27 cm step in a frame left the lens 14.7 cm behind, a run's end brought it in 12.8 cm,
	// a hit's freeze let it go 16.5): the governor's plain view follows him along the arm, the lag's part of the lens's
	// distance eased like every rule's move
	{
		const float Dt = Dt30();
		// the line and the length
		const CS::V3 Pivot{ 100.0, 0.0, 150.0 }, Lagged{ 70.0, 10.0, 150.0 }, ArmVec = CS::FromView({ -380.0, 60.0, 0.0 }, -19.0, 0.0);
		const CS::V3 ArmLens = CS::Add(Lagged, ArmVec), Base = CS::FollowLens(ArmLens, Lagged, Pivot);
		const CS::V3 L0 = CS::Sub(ArmLens, Pivot), L1 = CS::Sub(Base, Pivot);
		const CS::V3 Cross{ L0.Y * L1.Z - L0.Z * L1.Y, L0.Z * L1.X - L0.X * L1.Z, L0.X * L1.Y - L0.Y * L1.X };
		Check(std::fabs(CS::Size(L1) - CS::Size(ArmVec)) < 1e-6 && CS::Size(Cross) < 1e-3 && CS::Dot(L0, L1) > 0.0,
			"the plain view's lens stands on the line from his pivot through the arm's lens, at the arm's own length");
		Check(std::fabs(CS::FollowLagCm(ArmLens, Lagged, Pivot) - (CS::Size(L0) - CS::Size(ArmVec))) < 1e-4 && CS::FollowLagCm(ArmLens, Lagged, Pivot) > 25.f,
			"the lag's part of the distance: " + Num(CS::FollowLagCm(ArmLens, Lagged, Pivot)) + " cm for a pivot 31.6 cm ahead of the lagged one");
		Check(CS::Size(CS::Sub(CS::FollowLens(CS::Add(Pivot, ArmVec), Pivot, Pivot), CS::Add(Pivot, ArmVec))) < 1e-9 && CS::FollowLagCm(CS::Add(Pivot, ArmVec), Pivot, Pivot) == 0.f,
			"no lag: the arm's own lens");
		Check(CS::Size(CS::Sub(CS::FollowLens(Pivot, Lagged, Pivot), Pivot)) < 1e-9, "a lens at his pivot is left where it is");
		// a blow's step (ch2 31.70 s: 27.0, 25.9 and 15.9 cm in three frames, no velocity)
		const FFollowRun Step = FollowRun({ 0.0, 27.0, 25.9, 15.9 }, 60, Dt);
		Check(Step.MaxArm > 8.0, "camera3, a blow's step: the arm's lagged lens falls " + Num(Step.MaxArm) + " cm behind in one frame (b26: 14.7; the gate's zoom jump is 8)");
		Check(Step.MaxGov <= CS::GovLensCapCm + 1e-3, "camera4: the same step moves the lens " + Num(Step.MaxGov) + " cm a frame at most against his pivot");
		Check(std::fabs(Step.Gov.back() - Step.Arm.back()) < 0.1 && Step.MaxAcross < 0.5, "and it ends on the arm's own lens, never off the arm's line (" + Num(Step.Gov.back() - Step.Arm.back()) + " cm, " + Num(Step.MaxAcross) + " across)");
		// a run with no velocity (19.7 cm a frame for 1.5 s) and its end (24.37 s: 12.8 and 8.3 cm in)
		std::vector<double> RunMove(46, 19.7);
		RunMove[0] = 0.0;
		const FFollowRun Run = FollowRun(RunMove, 120, Dt);
		Check(Run.MaxArm > 8.0 && Run.MaxGov <= CS::GovLensCapCm + 1e-3, "a run's start and its end: " + Num(Run.MaxArm) + " cm a frame on the arm's lens, " + Num(Run.MaxGov) + " governed");
		Check(Run.Arm[45] - Run.Arm[0] > 30.0 && std::fabs(Run.Gov[45] - Run.Arm[45]) < 0.5, "a long run still lets the lens fall back by the lag's own length (" + Num(Run.Arm[45] - Run.Arm[0]) + " cm; governed " + Num(Run.Gov[45] - Run.Gov[0]) + ")");
		bool bIn = true;
		for (size_t K = 47; K < Run.Gov.size(); ++K) bIn = bIn && Run.Gov[K] <= Run.Gov[K - 1] + 1e-6;
		Check(bIn && std::fabs(Run.Gov.back() - Run.Arm.back()) < 0.1, "after the run's end the lens only comes in, to the arm's own");
		// a step toward the lens: no further out than the arm's own length (where the arm's end will stand once it has caught up)
		const FFollowRun Back = FollowRun({ 0.0, -27.0, -25.9, -15.9 }, 60, Dt);
		double Out = 0.0;
		for (const double D : Back.Gov) Out = std::max(Out, D - Back.Gov[0]);
		Check(Back.MaxArm > 8.0 && Back.MaxGov <= CS::GovLensCapCm + 1e-3 && Out < 1e-3, "a step back toward the lens: " + Num(Back.MaxArm) + " cm a frame before, " + Num(Back.MaxGov) + " governed, never past the arm's own length");
		// a hit's freeze (52.72 s: the lag held through the hit's frames, then 16.5 cm in one)
		std::vector<bool> Hold(34, false);
		for (int K = 30; K < 34; ++K) Hold[K] = true;
		const FFollowRun Freeze = FollowRun(std::vector<double>(30, 19.7), 90, Dt, 1.0, 0.0, Hold);
		Check(Freeze.MaxArm > 12.0 && Freeze.MaxGov <= CS::GovLensCapCm + 1e-3, "a hit's freeze: the held lag let go " + Num(Freeze.MaxArm) + " cm in a frame, governed " + Num(Freeze.MaxGov));
		// across the view the lag is the arm's own
		const FFollowRun Side = FollowRun({ 0.0, 27.0, 25.9, 15.9 }, 60, Dt, 0.0, 1.0);
		Check(Side.MaxAcross < 0.5 && Side.MaxGov <= CS::GovLensCapCm + 1e-3, "a step across the view: the lens lags across as the arm does (" + Num(Side.MaxAcross) + " cm off it, " + Num(Side.MaxGov) + " cm a frame)");
		// 60 fps: half the move a frame
		const FFollowRun Fast = FollowRun({ 0.0, 13.5, 13.5, 13.0, 12.9, 8.0, 7.9 }, 120, 1.f / 60.f);
		Check(Fast.MaxGov <= 0.5f * CS::GovLensCapCm + 1e-3, "at 60 fps " + Num(Fast.MaxGov) + " cm a frame at most");
		// the wiring
		const std::string Src = Root + "/LastGod/Source/LastGod/";
		const std::string G = ReadFile(Src + "Private/LGCameraGuard.cpp"), GH = ReadFile(Src + "Public/LGCameraGuard.h"), M = ReadFile(Src + "Private/LGCameraManager.cpp");
		const std::string Gov = Body(G, "bool ULGCameraGuard::Govern(");
		Check(Has(G, "CVarCamFollow(TEXT(\"lg.CamFollow\"), 1,") && Has(G, "TEXT(\"devCamFollow=\")") && Has(G, "return GovernOn() && CVarCamFollow.GetValueOnGameThread() != 0;") && Has(GH, "LASTGOD_API bool FollowOn();"),
			"lg.CamFollow, on by default, -devCamFollow= too; it needs the governor (0 plays camera3)");
		Check(Has(Gov, "const FVector Origin = Arm->PreviousDesiredLoc;") && Has(Gov, "const FVector Pivot = Arm->GetComponentLocation() + Arm->TargetOffset;")
			&& Has(Gov, "const FVector BaseLens = bFollow ? FOf(CS::FollowLens(V3Of(ArmLens), V3Of(Origin), V3Of(Pivot))) : ArmLens;")
			&& Gov.find("const FVector BaseLens = bFollow ?") < Gov.find("const CS::V3 WantOff = CS::ToView(V3Of(POV.Location - BaseLens), Base.Pitch, Base.Yaw);"),
			"the governor's plain view is the arm's lens taken along the line from his pivot (this frame's, the probe's r) to the arm's own length, before the offset is measured");
		Check(Has(Gov, "const FVector Root = Pivot;") && Has(Gov, "++GovEmergencies;\n			bGovEmergency = true;") && Has(Gov, "bGovFrame = bGovEmergency = false;\n	FollowCm = 0.f;")
			&& Has(Gov, "if (bFollow) FollowCm = CS::FollowLagCm(V3Of(ArmLens), V3Of(Origin), V3Of(Pivot));"),
			"the emergencies still measure from his pivot and take the rules' lens whole; the frame's lag and emergency are kept for the probe");
		Check(Has(M, "Flag(G && G->IsGovEmergency(), TEXT('X'));") && Has(M, "G ? G->GetFollowCm() : 0.f, ") && Has(M, "auto Flag = [&](bool bOn, TCHAR Mark) { if (bOn && NMarks < 22) Marks[NMarks++] = Mark; };") && Has(M, "TCHAR Marks[24];"),
			"the probe marks X (an emergency took the rules' lens) and logs fo (the lag along the arm), with room for every mark");
	}

	// 15. camera5 (camera4's engine run b31, Chapter III: 19.50 degrees of own tilt and 301 cm of lens in one frame at
	// 848.736 s, 9.58 and 289 at 867.923 s, each the 14th frame after a retry at the Thornwarden's arena; his head out of the
	// frame 0.37 s from 867.52 s): the dead fight's giant framing is let go on the respawn's frame, so the respawn rule cuts
	// to the plain view and the giant spawned again eases in from nothing
	{
		const float Dt = Dt30();
		// one retry as the game runs it: in the fight (weight 1), the respawn takes the giant on frame 1 and moves his pivot
		// 977 cm (f=26263), the giant is spawned again 14 frames later (f=26277). Each frame: the weight, whether the
		// framing stands in for the guard's rules (over GiantHoldW), whether rule 10's respawn cut fires (no boss, the framing
		// not standing in, the pivot's jump)
		struct FRetry
		{
			std::vector<float> W;
			int Held = 0, CutAt = -1;
		};
		auto Retry = [](bool bLetGo, float FrameDt, int Back)
		{
			FRetry R;
			float W = 1.f;
			for (int F = 1; F <= Back + 20; ++F)
			{
				const bool bGiant = F >= Back, bJump = F == 1 && CS::PivotJumped(-884.2, 414.6, -16.4);
				if (bLetGo && CS::GiantLetGo(bGiant, bJump)) W = 0.f;
				else W = CS::GiantWeight(W, bGiant, FrameDt);
				const bool bFrame = W > CS::GiantHoldW;
				if (F < Back && bFrame) ++R.Held;
				if (!bGiant && !bFrame && bJump) R.CutAt = F;
				R.W.push_back(W);
			}
			return R;
		};
		const FRetry Old = Retry(false, Dt, 15), New = Retry(true, Dt, 15);
		Check(std::fabs(Old.W[0] - 0.936f) < 0.001f && Old.Held == 10 && std::fabs(Old.W[13] - 0.397f) < 0.001f,
			"camera4: the dead giant's framing weighs " + Num(Old.W[0]) + " on the respawn's frame, stands in for the rules for " + std::to_string(Old.Held) + " frames and still weighs " + Num(Old.W[13]) + " when the giant is spawned again");
		Check(Old.CutAt < 0, "camera4: so the respawn rule never fires at a giant's arena (the pivot jumps on one frame only)");
		// the logged view against that arithmetic: the framing's stale turn stood 17.98 degrees off his look (f=26262); the
		// view's yaw on the ten frames after is the weight's share of it (f=26263-26272), and the governor's fo= first
		// shows on the eleventh (f=26273), the frame the weight is under GiantHoldW
		const double Logged[10] = { -16.81, -15.72, -14.70, -13.76, -12.87, -12.04, -11.27, -10.55, -9.88, -9.24 };
		double Worst = 0.0;
		for (int K = 0; K < 10; ++K) Worst = std::max(Worst, std::fabs(Logged[K] - (-17.98 * Old.W[K])));
		Check(Worst < 0.1 && Old.W[9] > CS::GiantHoldW && Old.W[10] < CS::GiantHoldW,
			"the b31 log is that weight: the view's yaw on the ten frames after the respawn is within " + Num(Worst) + " degrees of the weight's share of the stale turn, and the rules come back on the eleventh");
		Check(New.W[0] == 0.f && New.Held == 0 && New.CutAt == 1, "camera5: the framing is let go on the respawn's frame (weight 0) and the respawn rule fires on it");
		float Step = 0.f;
		bool bEase = true;
		for (int K = 14; K + 1 < static_cast<int>(New.W.size()); ++K)
		{
			Step = std::max(Step, New.W[K + 1] - New.W[K]);
			bEase = bEase && New.W[K + 1] > New.W[K];
		}
		Check(New.W[13] == 0.f && std::fabs(New.W[14] - CS::Damp(CS::GiantHalfLife, Dt)) < 1e-6f && New.W[14] < 0.065f && Step <= New.W[14] + 1e-6f && bEase,
			"the giant spawned again eases in from nothing: " + Num(100.0 * New.W[14]) + " % of the way to its framing in the first frame and never more in a frame (camera4: the guard's boss view whole, 301 cm)");
		int Over = 0;
		for (int K = 14; K < static_cast<int>(New.W.size()) && New.W[K] <= CS::GiantHoldW; ++K) ++Over;
		Check(Over == 10 && New.W[14 + Over] > CS::GiantHoldW, "and its framing stands in for the guard's rules again from its eleventh frame, as at a first meeting");
		// what is kept
		Check(!CS::GiantLetGo(true, true) && !CS::GiantLetGo(true, false) && !CS::GiantLetGo(false, false) && CS::GiantLetGo(false, true),
			"only a jump with no giant left: a giant's blow or grab that moves him keeps its framing, and a giant's death with no jump eases out as before");
		Check(std::fabs(CS::GiantWeight(1.f, false, CS::GiantHalfLife) - 0.5f) < 1e-6f && std::fabs(CS::GiantWeight(0.f, true, CS::GiantHalfLife) - 0.5f) < 1e-6f, "the weight's half-life is as it was, in and out (0.35 s)");
		const FRetry Fast = Retry(true, 1.f / 60.f, 29);
		Check(Fast.CutAt == 1 && std::fabs(Fast.W[29] - New.W[14]) < 1e-5f, "at 60 fps the same: the cut on the respawn's frame, the same weight a thirtieth of a second after the giant is back");
		Check(CS::PivotJumped(-884.2, 414.6, -16.4) && !CS::PivotJumped(100.0, 100.0, 0.0) && CS::TeleportCm == 150.f, "b31's respawn (977 cm) is a jump; a run's 20 cm a frame is not");
		// the wiring
		const std::string Src = Root + "/LastGod/Source/LastGod/";
		const std::string G = ReadFile(Src + "Private/LGCameraGuard.cpp"), GH = ReadFile(Src + "Public/LGCameraGuard.h"), M = ReadFile(Src + "Private/LGCameraManager.cpp"), MH = ReadFile(Src + "Public/LGCameraManager.h");
		const std::string Play = Body(G, "void ULGCameraGuard::Play("), Giant = Body(G, "bool ULGCameraGuard::GiantFraming("), Chapter = ReadFile(Src + "Private/LGChapter.cpp");
		Check(Has(G, "CVarCamRetryCut(TEXT(\"lg.CamRetryCut\"), 1,") && Has(G, "TEXT(\"devCamRetryCut=\")") && Has(G, "return ULGCameraRig::SteadyOn() && CVarCamRetryCut.GetValueOnGameThread() != 0;") && Has(GH, "LASTGOD_API bool RetryCutOn();"),
			"lg.CamRetryCut, on by default, -devCamRetryCut= too; it needs lg.CamSteady (0 plays camera4's retries)");
		const size_t Jump = Play.find("const bool bRespawn = LGUE3::RetryCutOn() && bPlayPivot && CS::PivotJumped(Root.X - PlayPivot.X, Root.Y - PlayPivot.Y, Root.Z - PlayPivot.Z);");
		const size_t Frame = Play.find("const bool bGiantFrame = LGUE3::R7On() && GiantFraming(Arin, Dt, POV, bRespawn);"), Rule = Play.find("if (bPlayPivot && !Boss && !bGiantFrame && CS::PivotJumped("), Keep = Play.find("PlayPivot = Root;");
		Check(Jump != std::string::npos && Frame != std::string::npos && Rule != std::string::npos && Keep != std::string::npos && Play.find("const FVector Root = Arm->GetComponentLocation() + Arm->TargetOffset;") < Jump && Jump < Frame && Frame < Rule && Rule < Keep,
			"Play reads the pivot's jump before the giant framing, the framing before the respawn rule, and only then keeps this frame's pivot");
		const size_t LetGo = Giant.find("if (CS::GiantLetGo(G != nullptr, bRespawn))"), Weigh = Giant.find("GiantW = CS::GiantWeight(GiantW, G != nullptr, Dt);");
		Check(LetGo != std::string::npos && Weigh != std::string::npos && LetGo < Weigh && Giant.find("!It->IsDead() && !It->IsHidden()") < LetGo
			&& Has(Giant, "GiantW = 0.f;\n		bGiantInit = GiantInitRot = bGiantViewInit = false;\n		GiantYaw = GiantYawNext = GiantSearchCool = 0.f;\n		return false;") && Has(Giant, "return GiantW > CS::GiantHoldW;") && !Has(Giant, "Damp(0.35f, Dt)"),
			"GiantFraming looks for the giant, lets a framing with none go whole on a respawn (weight, lens, turn, search) and reports no framing; the weight and its hold are the header's");
		Check(Has(GH, "bool GiantFraming(ALGCharacter* Arin, float Dt, FMinimalViewInfo& POV, bool bRespawn);") && Count(G, "GiantFraming(") == 2, "one caller, Play");
		const std::string Resp = Body(Chapter, "void ALGChapterDirector::Respawn()");
		Check(Has(Resp, "for (const TObjectPtr<ALGEnemy>& E : Wave)\n		if (IsValid(E)) E->Destroy();") && Has(Resp, "StartBeat(CheckpointBeat, true);"),
			"the rule's ground: a defeat's respawn destroys the wave (the giant) before the checkpoint's beat starts again");
		const size_t Look = M.find("if (bBossLookAt && LGCore::CamSteady::PivotJumped(At.X - BossLookAt.X, At.Y - BossLookAt.Y, At.Z - BossLookAt.Z)) BossLook = 0.f;");
		Check(Look != std::string::npos && Look < M.find("if ((BossLook -= DeltaTime) <= 0.f && Arin)") && Has(M, "if (Arin && LGUE3::RetryCutOn())") && Has(M, "else bBossLookAt = false;") && Has(MH, "bool bBossLookAt = false;"),
			"the camera manager looks for a boss again on the frame his place jumps (the destroyed boss's mark stayed on for up to 14 frames), behind the same switch");
		Check(Has(M, "BossLook = 0.5f;") && Has(M, "FVector::Dist2D(It->GetActorLocation(), Arin->GetActorLocation()) < 2500.f) { bBossNear = true; break; }"), "its own look, twice a second within 25 m, is as it was");
	}

	// 18. r1049 (phone 168: Mardun out of the frame with Arin near him, the finisher too)
	{
		Check(CS::GiantFitPitch(-5.f, 30.f, -5.f, 25.f, 3.f) == 8.f && CS::GiantFitPitch(10.f, 30.f, -5.f, 25.f, 3.f) == 10.f && CS::GiantFitPitch(20.f, 30.f, -5.f, 25.f, 3.f) == 17.f,
			"the fit moves the view the least that has his crest and his knees 3 degrees inside the frame, and leaves a view that has both alone");
		Check(std::fabs(CS::GiantFitPitch(0.f, 40.f, -10.f, 16.7f, 3.f) - 26.3f) < 1e-3f, "both cannot fit: the head wins");
		const float H = static_cast<float>(2.0 * std::atan(std::tan(25.0 * CS::DegToRad) * 2.16) / CS::DegToRad);
		Check(std::fabs(CS::HalfVDeg(H, 2.16f) - 25.f) < 0.01f, "half the vertical view of the phone's combat FOV (50 tall at 20:9)");
		// phone 168's frame: lens 2.0 m up, Mardun 504 cm tall 7 m away, the boss band's -5
		const float Head = static_cast<float>(std::atan2(504.0 - 200.0, 700.0) / CS::DegToRad), Knee = static_cast<float>(std::atan2(0.28 * 504.0 - 200.0, 700.0) / CS::DegToRad);
		Check(-5.f + 25.f < Head, "the bug: at the boss band's -5 his head is above the frame's top edge");
		const float Fit = CS::GiantFitPitch(-5.f, Head, Knee, 25.f, CS::GiantEdgeDeg);
		Check(Fit + 25.f - CS::GiantEdgeDeg >= Head - 1e-3f && Fit - 25.f + CS::GiantEdgeDeg <= Knee + 1e-3f && Fit <= 25.f, "the fit has him crest to knees, inside the giant band");
		const std::string Src = Root + "/LastGod/Source/LastGod/";
		const std::string G = ReadFile(Src + "Private/LGCameraGuard.cpp"), GH = ReadFile(Src + "Public/LGCameraGuard.h"), M = ReadFile(Src + "Private/LGCameraManager.cpp"), MH = ReadFile(Src + "Public/LGCameraManager.h");
		const std::string Phone = ReadFile(Src + "Public/LGCore/LGPhone.h"), Mar = ReadFile(Src + "Private/LGMardunRuntime.cpp");
		const std::string Giant = Body(G, "bool ULGCameraGuard::GiantFraming("), Fin = Body(Mar, "void ALGEnemy::MardunFinishCamera(");
		Check(Has(Phone, "constexpr float GiantPitchMin = -15.f, GiantPitchMax = 25.f;") && Has(Phone, "float ClampGiantViewPitch(float Pitch);"), "the giant band looks up to 25");
		Check(Has(GH, "bool IsGiantFraming() const { return GiantW > LGCore::CamSteady::GiantHoldW; }"), "the guard says when its giant framing holds the view");
		Check(Has(M, "const bool bGiantView = bBossNear && !bOldBand && !bEye && !bLookUp && GF && GF->IsGiantFraming();")
			&& Has(M, "Want = bGiantView ? LGCore::ClampGiantViewPitch(Was) : bBossNear && !bOldBand && !bEye ? LGCore::ClampBossViewPitch(Was)")
			&& M.find("if (bGiantView)") != std::string::npos && M.find("if (bGiantView)") < M.find("else if (bLookUp && (") && Has(MH, "int32 GiantViews = 0;"),
			"the manager keeps a giant framing's lens and look up (the boss band's -5 on the chest line only for the other bosses)");
		// (merged: the drake's own band goes first and leaves the giant's and the bosses' as they are)
		Check(Has(M, "const bool bDrake = LGDrakeYard::Lens(GetWorld(), Arin->GetActorLocation(), DrakeMin, DrakeMax, DrakeLens) && !bEye && !bLookUp;")
			&& M.find("if (bDrake)") != std::string::npos && M.find("if (bDrake)") < M.find("else if (bGiantView)") && M.find("else if (bGiantView)") < M.find("else if (bLookUp && ("),
			"the manager gives the drake's yard its own band before the giant's, EYE and a look-up left to theirs");
		Check(Has(M, "LGCore::ClampBossViewPitch(") && Has(M, "LGCore::BossLensMax"), "the boss band stays for non-giant bosses");
		const size_t Push = Giant.find("R10GiantPushes"), Sweep = Giant.find("ViewLens = C + (ViewLens - C) * FMath::Max(0.25f, Hit.Time - 0.03f);");
		Check(Push != std::string::npos && Sweep != std::string::npos && Push < Sweep && Has(Giant, "POV.Location = FMath::Lerp(POV.Location, ViewLens, GiantW);"), "the pushed-out giant lens is swept out of walls after the push");
		Check(Has(Giant, "Rt.Pitch = CS::GiantFitPitch(") && Has(Giant, "CS::HalfVDeg(POV.FOV, Aspect())") && Has(Giant, "LGUE3::BodyBox(G)"), "the giant framing tilts so his crest and knees are in the frame");
		Check(Has(Fin, "LGCore::CamSteady::GiantFitPitch(") && Has(Fin, "SetFieldOfView(HFov);") && !Has(Fin, "Fov = 66.f;") && !Has(Fin, "Fov = 58.f;") && Has(Fin, "GetViewportSize(Sz)"),
			"the finisher's FOV is vertical, turned by the phone's aspect, and its view keeps him crest to knees");
		Check(Has(Body(G, "void ULGCameraGuard::FadeNearLens("), "Ow->IsA<ALGEnemy>() || Ow->IsA<ALGCharacter>()") && Has(G, "if (H && (H->IsA<APawn>() || H->IsA<ASkeletalMeshActor>())) { Q.AddIgnoredActor(H); continue; }"),
			"a boss's body is never faded at the lens nor taken for a prop to hide");
		Check(Count(G, "GiantFraming(") == 2, "still one caller of the giant framing");
		// the search picks the lens it always picked and sends no line through the world for one that could not win any
		// more
		{
			const std::string Better = Body(G, "float SeenIfBetter("), Play = Body(G, "void ULGCameraGuard::Play("), Between = Body(G, "bool WorldBetween(");
			const size_t Cannot = Giant.find("if (!bAll && Score(1.f) <= Best) continue;"), Traced = Giant.find("const float Seen = SeenIfBetter("), Wins = Giant.find("if (S > Best) { Best = S; Pick.Back = Back; Pick.Up = Up; Pick.AimK = AimK; Pick.Yaw = Yaw; }");
			Check(Cannot != std::string::npos && Traced != std::string::npos && Wins != std::string::npos && Cannot < Traced && Traced < Wins && Has(Giant, "const FPick Pick = Search(false);"),
				"a lens that would lose with all of him seen is passed over before anything is traced; the first of the best still wins");
			Check(Has(Giant, "- 0.15f * FMath::Abs(Back - Pick.Back) - 0.2f * FMath::Abs(Up - Pick.Up);") && Has(Giant, "FPick Pick{ GiantBack, GiantUp, GiantAimK, GiantYawNext, 0 };"), "a step costs from the best lens so far, as before, starting at the one that is held");
			Check(Count(Better, "if (!bAll && Score(Share()) <= Best) return -1.f;") == 2 && Better.find("LGUE3::SegmentBlocked(") < Better.find("if (!WorldBetween("), "bodies and smoke first, the world last, and no further line once it has lost");
			Check(Has(Play, "if (!bCurrent && S + (bR6 && (Boss || bR7) ? 260.f : 0.f) <= Best) continue;") && Has(Play, "if (bCurrent) CurScore = S;"), "the guard's own search the same way; the place it holds is always measured in full");
			Check(Between.find("if (!OutHit) return true;") < Between.find("Best = Hit;"), "asked only whether something stands between, the first find answers");
		}
		// the giant lens swept from his chest before it is eased (a wall crossing the line pulls it in over a few
		// frames), and the hand-back keeps the swept lens, still out of walls (no pop when the giant goes)
		{
			const size_t Safe = Giant.find("FVector Safe = GiantLens;"), Ease = Giant.find("GiantView += (Safe - GiantView) * Damp(0.1f, Dt);"), Back = Giant.find("else if (bGiantViewInit)");
			Check(Safe != std::string::npos && Ease != std::string::npos && Safe < Ease && Ease < Giant.find("ViewLens = GiantView;"), "the giant view lens: swept, then eased");
			Check(Back != std::string::npos && Giant.find("ViewLens = GiantView;", Back) != std::string::npos && Giant.find("SweepSingleByChannel(Hit, C, GiantView,", Back) != std::string::npos && !Has(Giant, "FVector ViewLens = GiantLens;"),
				"the hand-back: the last swept lens, swept again from his chest, never the raw GiantLens");
			Check(Count(Giant, "bGiantViewInit = false") + Count(Giant, "bGiantViewInit = false;") >= 2 && Has(GH, "bool bGiantViewInit = false;"), "the view lens starts over with the framing");
		}
		// the finisher's crest from the guard's body box, the fitted pitch eased (a raised hammer does not bob it)
		Check(Has(Fin, "const FBox GB = LGUE3::BodyBox(this);") && Has(Fin, "MardunCamPitch = FMath::FInterpTo(MardunCamPitch, FitPitch, Real, 5.f);") && Has(Fin, "if (bCut) MardunCamPitch = FitPitch;") && Has(Fin, "CamRot.Pitch = MardunCamPitch;"),
			"the finisher's pitch: BodyBox, eased, taken whole on a cut");
		// a lens inside two-sided foliage or cloth hides it (the arm passes into them; a screen of leaves)
		{
			Check(CS::SeeSoft("new-grass-clump-01", false) && CS::SeeSoft("fir_sapling", false) && CS::SeeSoft("fir-tree-01", false) && CS::SeeSoft("fern-02", false) && CS::SeeSoft("Plane_7", false)
				&& CS::SeeSoft("SM_dry_grass_tbbqejqr_VarA", false) && CS::SeeSoft("pine_sapling_small", false) && CS::SeeSoft("Cloth", false), "grass, saplings, ferns and the cloth are soft");
			Check(!CS::SeeSoft("SM_FireplaceLogs", false) && !CS::SeeSoft("mandir_bell", false) && !CS::SeeSoft("mandir_lamp", false) && !CS::SeeSoft("mandir_garland_porch", false) && !CS::SeeSoft("rock_07", true)
				&& !CS::SeeSoft("wooden_barrel_01", false) && !CS::SeeSoft("cabin_1", true) && !CS::SeeSoft("mandir_garland_porch", true) && !CS::SeeSoft("mandir_toran", true) && CS::SeeSoft("Cube", true), "never a lamp, a bell, a garland, a log, rock or a hut; a two-sided mesh is soft");
			const CS::V3 GLo{ -30.0, -30.0, 0.0 }, GHi{ 30.0, 30.0, 80.0 };
			Check(CS::SoftLensIn({ 0.0, 0.0, 40.0 }, GLo, GHi) && !CS::SoftLensIn({ 28.0, 0.0, 40.0 }, GLo, GHi) && CS::SoftLensIn({ 28.0, 0.0, 40.0 }, GLo, GHi, 10.f) && !CS::SoftLensIn({ 0.0, 0.0, 120.0 }, GLo, GHi),
				"a grass clump: the lens in its core (0.8 of each half), released 10 cm out");
			const CS::V3 CLo{ -100.0, -0.5, -150.0 }, CHi{ 100.0, 0.5, 150.0 };
			Check(CS::SoftLensIn({ 0.0, 10.0, 0.0 }, CLo, CHi) && !CS::SoftLensIn({ 0.0, 20.0, 0.0 }, CLo, CHi), "a 1 cm cloth: within 15 cm of its sheet");
			Check(CS::SoftLensInS > 0.f && CS::SoftLensInS <= 0.2f, "hidden within 0.2 s of the lens going in (not a full screen of leaves for 1.2 s)");
			const std::string Hide = Body(G, "void ULGCameraGuard::HideSeeThrough(");
			Check(Has(Hide, "if (SoftLensIn(C, Lens, 0.f))") && Has(Hide, "(SoftIn.FindOrAdd(C, 0.f) += Dt) >= CS::SoftLensInS") && Has(Hide, "(SoftProps.Contains(C) && SoftLensIn(C, Lens, 10.f))")
				&& Has(G, "const bool bSoft = LGUE3::SolidOn() ? CS::SolidSoft(MeshName, bTwoSided, bCutOut) : CS::SeeSoft(MeshName, bTwoSided);") && Has(G, "if (bSoft) SoftProps.Add(C);") && Has(G, "bTwoSided = true; bCutOut = bCutOut || Mt->GetBlendMode() != BLEND_Opaque;"), "the soft hide's wiring: tagged once per level, hidden and released by the lens");
			Check(Has(Hide, "lens inside (soft)"), "the soft hide is logged");
		}
	}

	// 19. a passing thing does not tilt the view in calm play (he sets off from the gate or a lamp pillar, the arm
	// comes in for 0.37-0.53 s, and the low-lens rule, the guard and the nudge each looked down for a second after a
	// reason that held 1 to 9 frames)
	{
		const float Dt = Dt30();
		Check(CS::PassAfterS == CS::EngageAfterS, "the wait is rule 2's own 0.35 s");
		// the frames it applies to: md2's four stretches, the arm in for 0.37-0.53 s (the probe's A) and each rule's first frame
		// 0 to 5 frames after the pull began
		{
			float Ago = CS::PassNever;
			Check(!CS::PassCalm(true, false, Ago), "no pull yet: every rule as camera5");
			int CalmFrames = 0;
			for (int I = 0; I < 60; ++I)
			{
				Ago = CS::ArmAgo(Ago, I < 11, Dt);
				if (CS::PassCalm(true, false, Ago)) ++CalmFrames;
			}
			Check(CalmFrames >= 28 && CalmFrames <= 30, "an 11 frame pull (md2 26.17-26.50 s): its frames and 0.6 s after (" + std::to_string(CalmFrames) + " frames)");
			Check(!CS::PassCalm(true, true, 0.f) && !CS::PassCalm(false, false, 0.f) && CS::PassCalm(true, false, 0.f) && CS::PassCalm(true, false, CS::PassArmS) && !CS::PassCalm(true, false, CS::PassArmS + 0.01f),
				"never in a fight, with a boss, in his own look-up or the giant framing; not 0.6 s after the arm is free");
			float Long = CS::PassNever;
			for (int I = 0; I < 100000; ++I) Long = CS::ArmAgo(Long, false, Dt);
			Check(Long == CS::PassNever && CS::ArmAgo(5.f, true, Dt) == 0.f && CS::ArmAgo(0.f, false, -1.f) == 0.f, "the clock stops at PassNever, starts at a pull, never runs back");
			Check(CS::PassArmS >= 4.f * CS::ArmOutS && CS::PassArmS >= 3.f * CS::LevelOutS && CS::PassArmS <= 1.f, "long enough for the arm's and the level answer's let-go, under a second");
		}
		Check(CS::PassWaited(0.f, false) && !CS::PassWaited(0.f, true) && !CS::PassWaited(0.34f, true) && CS::PassWaited(0.35f, true), "in a fight at once; in calm play once the reason is 0.35 s old");
		// the low-lens rule as ULGCameraGuard::Play runs it: a reason for ReasonFrames frames, a lens found whenever it may look.
		// Returns the frames the rule's share of the view was over 0, and the first frame it looked (-1: never)
		auto R9Run = [&](int ReasonFrames, bool bCalm, int GapAt, int& First)
		{
			CS::FR9 S;
			float For = 0.f;
			int On = 0;
			First = -1;
			for (int I = 0; I < 150; ++I)
			{
				const bool bReason = I < ReasonFrames && I != GapAt;
				For = CS::BadTime(For, bReason, Dt);
				const bool bFound = CS::R9Waited(S, For, bCalm) && CS::R9MayLook(bReason, false, 0.f);
				if (bFound && First < 0) First = I;
				if (CS::R9Step(S, bFound, 15.f, Dt)) ++On;
			}
			return On;
		};
		int First = -1;
		const int FightOn = R9Run(2, false, -1, First);
		Check(First == 0 && FightOn >= 45 && FightOn <= 52, "camera5, and still in a fight: two frames of a crowded lens and the rule holds the view " + Num(FightOn / 30.0) + " s (md2: R on 1.63 and 1.67 s, 9.3 and 10.9 degrees down)");
		Check(R9Run(2, true, -1, First) == 0 && First < 0, "calm play: the gate's two frames (md2 73.50 s) never start the rule");
		Check(R9Run(10, true, -1, First) == 0 && First < 0, "calm play: a reason 0.33 s long never starts it");
		const int LongOn = R9Run(40, true, -1, First);
		Check(First >= 10 && First <= 11 && LongOn > 40, "calm play: a lens among the stems for longer is answered from 0.35 s (frame " + std::to_string(First) + ")");
		int FirstGap = -1;
		const int GapOn = R9Run(40, true, 20, FirstGap);
		Check(FirstGap == First && GapOn >= LongOn - 1, "once on, a one-frame gap in its reason does not make it wait again (its answer is held R9HoldS)");
		{
			CS::FR9 S;
			Check(!CS::R9Waited(S, 0.1f, true) && CS::R9Waited(S, 0.1f, false) && CS::R9Waited(S, 0.35f, true), "R9Waited: by the reason's age in calm play");
			S.Hold = 0.1f;
			Check(CS::R9Waited(S, 0.f, true), "R9Waited: an answer still held looks on");
		}
		// the guard: md2 48.27 s, the arm's lens 72, 76, 83, 97, 111, 130 cm from his head (bad: under 150), then covered for
		// three frames more: bad for 9 frames, urgent on the first by the head's 75 cm alone
		const float Hd[9] = { 72.f, 76.f, 83.f, 97.f, 111.f, 130.f, 176.f, 200.f, 241.f };
		auto GuardFirst = [&](bool bCalm, int BadFrames)
		{
			float BadFor = 0.f;
			for (int I = 0; I < 60; ++I)
			{
				const bool bBad = I < BadFrames;
				const bool bUrgent = CS::HeadUrgent(I < 9 ? Hd[I] : 300.f, bCalm);
				BadFor = CS::BadTime(BadFor, bBad, Dt);
				if (CS::Engage(BadFor, bBad, bUrgent)) return I;
			}
			return -1;
		};
		Check(GuardFirst(false, 9) == 0, "camera5, and still in a fight: 72 cm from his head is taken at once (md2: G on 3.5 s, 12.5 degrees down)");
		Check(GuardFirst(true, 9) < 0, "calm play: the centre lamp's nine bad frames pass and the guard never starts");
		const int Late = GuardFirst(true, 30);
		Check(Late >= 10 && Late <= 11, "calm play: his back against a pillar for longer is answered from 0.35 s (frame " + std::to_string(Late) + ")");
		Check(!CS::HeadUrgent(74.f, true) && CS::HeadUrgent(74.f, false) && !CS::HeadUrgent(76.f, false), "HeadUrgent: under 75 cm, out of calm play only");
		// the nudge: his chest under the half-frame's 50 % line for LowFrames frames, then back at 45 % (inside the 40 % hold)
		auto NudgeRun = [&](int LowFrames, bool bCalm, int& First)
		{
			float LowFor = 0.f, Peak = 0.f;
			bool bDown = false;
			First = -1;
			for (int I = 0; I < 90; ++I)
			{
				const float ScY = I < LowFrames ? -0.6f : I < LowFrames + 10 ? -0.45f : -0.2f;
				float Want = CS::NudgeWantPitch(ScY, 0.49f, bDown);
				LowFor = CS::BadTime(LowFor, Want < 0.f, Dt);
				Want = CS::NudgePassPitch(Want, LowFor, bCalm, bDown);
				bDown = Want < 0.f;
				if (bDown && First < 0) First = I;
				Peak = std::min(Peak, Want);
			}
			return Peak;
		};
		int NFirst = -1;
		Check(NudgeRun(8, false, NFirst) < -5.f && NFirst == 0, "camera5, and still in a fight: his chest low for 8 frames turns the view down at once (md2 36.13 s: 3.5 degrees, Z on 0.9 s)");
		Check(NudgeRun(8, true, NFirst) == 0.f && NFirst < 0, "calm play: low for 0.27 s as the arm comes in at a pillar, never a look down");
		Check(NudgeRun(30, true, NFirst) < -5.f && NFirst >= 10 && NFirst <= 11, "calm play: low for longer is answered from 0.35 s (frame " + std::to_string(NFirst) + ")");
		{
			// once down, the 40 % hold is as it was: no second wait
			Check(CS::NudgePassPitch(-3.f, 0.f, true, true) == -3.f && CS::NudgePassPitch(-3.f, 0.f, true, false) == 0.f && CS::NudgePassPitch(-3.f, 0.4f, true, false) == -3.f && CS::NudgePassPitch(0.f, 0.f, true, false) == 0.f,
				"NudgePassPitch: one already down is kept, a new one waits, nothing wanted stays nothing");
		}
		// the wiring
		const std::string Src = Root + "/LastGod/Source/LastGod/";
		const std::string G = ReadFile(Src + "Private/LGCameraGuard.cpp"), GH = ReadFile(Src + "Public/LGCameraGuard.h"), M = ReadFile(Src + "Private/LGCameraManager.cpp");
		const std::string Play = Body(G, "void ULGCameraGuard::Play("), Clear = Body(G, "void ULGCameraGuard::ClearPlay(");
		Check(Has(Play, "const bool bCalm = LGUE3::PassOn() && CS::PassCalm(bLevelPlay, Arin->IsInCombat(Arin->GetCameraRig() ? Arin->GetCameraRig()->CombatRange : 900.f), ArmPullAgo);"),
			"the arm's passing thing: the level answer's play (no boss, not his own look-up, not the giant framing), lg.CamPass on, no foe within the rig's fight range, the arm in or just out");
		Check(Has(Play, "ArmPullAgo = CS::ArmAgo(ArmPullAgo, Arm->IsCollisionFixApplied() && !bArmSeeClear, Dt);") && Has(GH, "bool IsArmPulled(bool bEngine) const { return bEngine && !bArmSeeClear; }")
			&& Play.find("bArmSeeClear = !bReal;") < Play.find("ArmPullAgo = CS::ArmAgo(") && Play.find("ArmPullAgo = CS::ArmAgo(") < Play.find("const bool bCalm = "), "the arm's clock reads the probe's A (a see-through prop passed is no pull), before the rules ask");
		Check(Has(Clear, "ArmPullAgo = LGCore::CamSteady::PassNever;") && Has(GH, "ArmPullAgo = LGCore::CamSteady::PassNever;"), "no pull remembered from before a respawn or a scene");
		Check(Play.find("const bool bLevelPlay = ") < Play.find("const bool bCalm = ") && Play.find("const bool bCalm = ") < Play.find("const bool bUrgent = "), "decided before the guard's urgency, the nudge and the low-lens rule read it");
		Check(Has(Play, "R9For = CS::BadTime(R9For, bLow || Clutter >= 2 || bIn, Dt);") && Has(Play, "const bool bR9Waited = CS::R9Waited(R9, R9For, bCalm);"), "the low-lens rule's reason is timed and waited for");
		Check(Has(Play, "NudgeLowFor = CS::BadTime(NudgeLowFor, WantPitch < 0.f, Dt);") && Has(Play, "CS::NudgePassPitch(WantPitch, NudgeLowFor, bCalm, bNudgeDown)")
			&& Play.find("CS::NudgePassPitch(") < Play.find("bNudgeDown = bSteady && WantPitch < 0.f;") && Play.find("CS::NudgeWantPitch(") < Play.find("CS::NudgePassPitch("), "the nudge's look down waits, before its hold is set; its turn left and right is as it was");
		Check(!Has(Play, "WantYaw = CS::") && Count(Play, "NudgePassPitch") == 1, "only the look down");
		Check(Has(Clear, "R9For = NudgeLowFor = 0.f;") && Has(Play, "R9 = CS::FR9();\n\t\tR9For = 0.f;") && Has(Play, "NudgeYaw = NudgePitch = NudgeLowFor = 0.f;"), "the clocks start over with the play state, with the rule and with the nudge");
		Check(Has(G, "bool LGUE3::PassOn()") && Has(G, "TEXT(\"devCamPass=\")") && Has(G, "return ULGCameraRig::SteadyOn() && CVarCamPass.GetValueOnGameThread() != 0;") && Has(GH, "LASTGOD_API bool PassOn();"),
			"lg.CamPass (-devCamPass=0: camera5 on the same build), under lg.CamSteady");
		Check(Has(GH, "bool IsPassWaiting() const { return bPassFrame; }") && Has(M, "Flag(G && G->IsPassWaiting(), TEXT('P'));") && Has(Play, "ProbeWhy = 0;\n\tbPassFrame = false;"), "the probe's P: a rule held off this frame");
		// a boss fight, his own look-up and the giant framing are not calm play (bLevelPlay), so they keep every urgency
		Check(Has(Play, "const bool bLevelPlay = bSteady && !Boss && !bOwnView && !bGiantFrame;"), "never with a boss, EYE, the look-up or the giant framing");
	}

	// 20. the lens goes round a solid thing
	{
		const float Dt = Dt30();
		// what counts: the village's swing post, a barrel stack, a cairn, a crate; not a rope, a thin pole, a flame, a hidden box
		Check(CS::SolidThing("old_wooden_beam", 18.f, 15.f, 199.f, false) && CS::SolidThing("barrel_stack", 72.f, 44.f, 63.f, false) && CS::SolidThing("SM_Cairn", 47.f, 41.f, 61.f, false)
			&& CS::SolidThing("Cube", 7.f, 7.f, 70.f, false), "the swing post, a barrel stack, a cairn and a fence post are obstacles");
		Check(!CS::SolidThing("mandir_rope", 2.f, 2.f, 120.f, false) && !CS::SolidThing("Cylinder", 5.f, 5.f, 150.f, false) && !CS::SolidThing("lamp_flame", 8.f, 8.f, 14.f, false) && !CS::SolidThing("Cube", 25.f, 25.f, 100.f, true),
			"a rope, a 10 cm pole, a lamp's flame and a collision-only box are not");
		Check(CS::SolidSoft("new-grass-clump-01", false, false) && CS::SolidSoft("fern_02", false, false) && CS::SolidSoft("SM_Card", true, true) && CS::SolidSoft("banner_red", true, false)
			&& !CS::SolidSoft("old_wooden_beam", true, false) && !CS::SolidSoft("barrel_stack", true, true) && !CS::SolidSoft("SM_Crate", true, false) && !CS::SolidSoft("mandir_bell", true, true) && !CS::SolidSoft("SM_Card", false, true),
			"soft: leaves and cloth by name, a two-sided cut-out card; a post, a crate or a barrel is solid though its material is two-sided");
		// (the village's banner poles went from the picture on the first tour: pole and cloth are one mesh)
		Check(!CS::SolidSoft("banner_pole", true, true) && !CS::SolidSoft("SM_Flag_Pole_A", false, false) && CS::SolidSoft("SM_Banner_Cloth", false, false), "a banner on its pole is solid: the pole is a post");
		Check(CS::SolidCovered(true, true, true, false) && CS::SolidCovered(true, true, false, true) && !CS::SolidCovered(true, true, false, false) && !CS::SolidCovered(true, false, true, true) && !CS::SolidCovered(false, true, true, true),
			"covered: his head, his chest and a side of it; not the middle line alone, not his legs");
		Check(CS::SolidCoverS >= 0.5f && CS::SolidCoverS <= CS::SeeCoverLookS && CS::SolidLensCmS < CS::GovLensCmS && CS::SolidTurnDegS < CS::GovTurnDegS && CS::SolidLensAccel < CS::GovLensAccel && CS::SolidTurnAccel < CS::GovTurnAccel,
			"it starts sooner than the hide did (0.6 s against 1.2) and moves under the governor's own speeds");

		// the places: the cheapest first, none twice, never further in than the arm may come, EYE never turned
		{
			CS::FSolidAt T[CS::SolidMaxTries];
			const int N = CS::SolidTries(CS::FSolidAt(), 0.f, 0.5f, false, T);
			bool bSorted = true, bTwice = false;
			int FirstIn = -1, FirstUp = -1;
			for (int I = 0; I < N; ++I)
			{
				if (I && CS::SolidCost(T[I], CS::FSolidAt(), 0.f) < CS::SolidCost(T[I - 1], CS::FSolidAt(), 0.f) - 1e-4f) bSorted = false;
				for (int J = 0; J < I; ++J) bTwice = bTwice || CS::SolidSame(T[I], T[J]);
				if (FirstIn < 0 && T[I].In > 0.f) FirstIn = I;
				if (FirstUp < 0 && T[I].Up > 0.f) FirstUp = I;
			}
			Check(N > 20 && N < CS::SolidMaxTries && bSorted && !bTwice, "the places to try: " + std::to_string(N) + ", the cheapest first, none twice");
			Check(std::fabs(T[0].Yaw) == 8.f && T[1].Yaw == -T[0].Yaw && FirstUp == 4 && FirstIn >= 9 && std::fabs(T[2].Yaw) == 14.f && std::fabs(T[3].Yaw) == 14.f, "a small turn to either side first (8, then 14 degrees); a raise only after those; in along the arm only past a 28 degree turn");
			const int N0 = CS::SolidTries(CS::FSolidAt(), 0.f, 0.f, false, T);
			bool bIn = false;
			for (int I = 0; I < N0; ++I) bIn = bIn || T[I].In > 0.f;
			Check(!bIn && N0 < N, "an arm already at 150 cm from his head comes no further in");
			const CS::FSolidAt Held{ -20.f, 0.f, 0.f };
			CS::SolidTries(Held, -1.f, 0.5f, false, T);
			Check(T[0].Yaw == -8.f && T[1].Yaw < 0.f, "one it holds on his left looks on the left first");
			const int NE = CS::SolidTries(Held, -1.f, 0.7f, true, T);
			bool bTurned = false;
			for (int I = 0; I < NE; ++I) bTurned = bTurned || T[I].Yaw != Held.Yaw || T[I].Up != 0.f || T[I].In <= 0.f;
			Check(NE == 5 && !bTurned, "EYE and the look-up: in along the arm only, the turn it has kept");
			const CS::FSolidAt Odd{ 11.f, 0.f, 0.3f };
			const int NO = CS::SolidTries(Odd, 1.f, 0.5f, false, T);
			int Kept = 0;
			for (int I = 0; I < NO; ++I) Kept += CS::SolidSame(T[I], Odd) ? 1 : 0;
			Check(Kept == 1, "the place it holds is one of them");
		}
		// a place: the pivot keeps its spot on the screen, the lens its distance (or its share of it)
		{
			const CS::V3 Pivot{ 100.0, -50.0, 170.0 }, Lens = CS::Add(Pivot, CS::FromView({ -300.0, 45.0, 12.0 }, -9.0, 130.0));
			int Bad = 0;
			for (const float Yaw : { -65.f, -20.f, 0.f, 14.f, 65.f })
				for (const float Up : { 0.f, 14.f })
					for (const float In : { 0.f, 0.35f })
					{
						float P = -9.f, Y = 130.f;
						const CS::V3 L = CS::SolidPlace(Lens, Pivot, P, Y, CS::FSolidAt{ Yaw, Up, In });
						const CS::V3 A = CS::ToView(CS::Sub(Pivot, Lens), -9.0, 130.0), B = CS::ToView(CS::Sub(Pivot, L), P, Y);
						if (std::fabs(A.Y / A.X - B.Y / B.X) > 1e-6 || std::fabs(A.Z / A.X - B.Z / B.X) > 1e-6 || std::fabs(CS::Size(B) - (1.f - In) * CS::Size(A)) > 1e-3 || std::fabs(P + 9.f + Up) > 1e-4f) ++Bad;
					}
			Check(Bad == 0, "round him, over it or in: he keeps his place on the screen (" + std::to_string(Bad) + " of 20 not)");
		}
		// the way there: never over the caps, however many parts move; there in good time; home the same way
		{
			CS::FSolid S;
			S.Want = CS::FSolidAt{ 50.f, 14.f, 0.35f };
			float Most = 0.f, MostTurn = 0.f, First = -1.f;
			int There = -1;
			for (int I = 0; I < 240; ++I)
			{
				const CS::FSolidAt Was = S.Now;
				const float Go = CS::SolidEase(S, 300.f, Dt);
				if (First < 0.f) First = Go;
				Most = std::max(Most, Go);
				MostTurn = std::max(MostTurn, std::max(std::fabs(S.Now.Yaw - Was.Yaw), std::fabs(S.Now.Up - Was.Up)));
				if (There < 0 && CS::SolidSame(S.Now, S.Want)) There = I;
			}
			Check(Most <= CS::SolidLensCmS * Dt + 1e-3f && MostTurn <= CS::SolidTurnDegS * Dt + 1e-3f && First < 0.6f * Most, "a turn, a raise and a pull in together: " + Num(Most) + " cm and " + Num(MostTurn) + " degrees a frame at most, eased in from " + Num(First));
			Check(There > 0 && There < 110, "and there (" + std::to_string(There) + " frames)");
		}

		// the stage in a world of posts (upright, round) and boxes, as ULGCameraGuard::SolidLens runs it: the arm 300 cm behind
		// his pivot with the shoulder 45 cm right, the view 8 degrees down
		struct FPost { double X, Y, R, Top; };
		struct FBoxT { CS::V3 Lo, Hi; };
		struct FWorldT { std::vector<FPost> Posts; std::vector<FBoxT> Boxes; };
		auto Cross = [](const FWorldT& Wd, const CS::V3& A, const CS::V3& B, double Room)
		{
			for (const FPost& P : Wd.Posts)
			{
				const double DX = B.X - A.X, DY = B.Y - A.Y, FX = A.X - P.X, FY = A.Y - P.Y, R = P.R + Room;
				const double Qa = DX * DX + DY * DY, Qb = 2.0 * (FX * DX + FY * DY), Qc = FX * FX + FY * FY - R * R, Disc = Qb * Qb - 4.0 * Qa * Qc;
				if (Disc < 0.0 || Qa < 1e-9) { if (Qa < 1e-9 && Qc < 0.0 && A.Z < P.Top + Room) return true; continue; }
				const double T0 = std::max(0.0, (-Qb - std::sqrt(Disc)) / (2.0 * Qa)), T1 = std::min(1.0, (-Qb + std::sqrt(Disc)) / (2.0 * Qa));
				if (T0 <= T1 && std::min(A.Z + (B.Z - A.Z) * T0, A.Z + (B.Z - A.Z) * T1) < P.Top + Room) return true;
			}
			for (const FBoxT& X : Wd.Boxes)
				if (CS::SegInBox(A, B, { X.Lo.X - Room, X.Lo.Y - Room, X.Lo.Z - Room }, { X.Hi.X + Room, X.Hi.Y + Room, X.Hi.Z + Room })) return true;
			return false;
		};
		// (MinRate, MaxRate: the final view's turn over the player's own while he turns it; Places: new places taken meanwhile;
		// EndRoom: the room round the lines to his head and chest at the end, cm)
		struct FRunT { float CoverS = 0.f, LongestS = 0.f, MaxStep = 0.f, MaxTurn = 0.f, EndYaw = 0.f, EndUp = 0.f, EndIn = 0.f, MaxYaw = 0.f, MinRate = 1.f, MaxRate = 1.f, EndRoom = 0.f; int Moved = 0, Flips = 0, Settled = -1, Places = 0; bool bEndCovered = false; };
		auto Run = [&](const FWorldT& Wd, float Seconds, auto&& At, auto&& Look, bool bOwn = false, float Arm = 300.f)
		{
			FRunT Out;
			CS::FSolid S;
			float Cover = 0.f, Side = 0.f, WasLook = Look(0.f), WasYaw = 0.f;
			CS::FSolidAt WasWant;
			CS::V3 PrevOff{ 0.0, 0.0, 0.0 };
			for (int I = 0; I < static_cast<int>(Seconds * 30.f); ++I)
			{
				const float T = I * Dt;
				const CS::V3 Feet = At(T);
				const CS::V3 Pivot{ Feet.X, Feet.Y, Feet.Z + 170.0 }, Head{ Feet.X, Feet.Y, Feet.Z + 172.0 }, Chest{ Feet.X, Feet.Y, Feet.Z + 128.0 };
				const float P0 = -8.f, Y0 = Look(T);
				const CS::V3 L0 = CS::Add(Pivot, CS::FromView({ -Arm, 45.0, 10.0 }, P0, Y0));
				auto Covered = [&](const CS::V3& L, float Yaw, double Room)
				{
					const CS::V3 Rt{ -std::sin(Yaw * CS::DegToRad) * CS::SolidSideCm, std::cos(Yaw * CS::DegToRad) * CS::SolidSideCm, 0.0 };
					if (Room > 0.0) return Cross(Wd, L, Head, Room) || Cross(Wd, L, Chest, Room);
					return CS::SolidCovered(Cross(Wd, L, Head, 0.0), Cross(Wd, L, Chest, 0.0), Cross(Wd, L, CS::Sub(Chest, Rt), 0.0), Cross(Wd, L, CS::Add(Chest, Rt), 0.0));
				};
				auto Against = [&](const CS::V3& L, double Room) { return Cross(Wd, L, CS::Add(L, { 0.0, 0.0, 0.01 }), Room); };
				auto Clear = [&](const CS::FSolidAt& A, float Room)
				{
					float P = P0, Y = Y0;
					const CS::V3 L = CS::SolidPlace(L0, Pivot, P, Y, A);
					return !Against(L, Room) && !Covered(L, Y, Room < CS::SolidRoomCm ? Room : CS::SolidSeeCm);
				};
				const bool bCov = Covered(L0, Y0, 0.0), bAg = Against(L0, CS::SolidAgainstCm);
				const float His = (Y0 - WasLook) / Dt;
				WasLook = Y0;
				const float R0 = static_cast<float>(CS::Size(CS::Sub(L0, Pivot)));
				const float Go = CS::SolidStep(S, bCov, bAg, !bCov && !bAg && !Covered(L0, Y0, CS::SolidSeeCm), R0, 1.f - CS::SolidMinCm / R0, bOwn, Dt, Clear, false, std::fabs(His));
				if (std::fabs(His) > CS::SolidTurnsDegS)
				{
					const float Rate = 1.f + (S.Now.Yaw - WasYaw) / Dt / His;
					Out.MinRate = std::min(Out.MinRate, Rate);
					Out.MaxRate = std::max(Out.MaxRate, Rate);
					if (!CS::SolidSame(S.Want, WasWant) && !CS::SolidHome(S.Want)) ++Out.Places;
				}
				WasYaw = S.Now.Yaw;
				WasWant = S.Want;
				float P = P0, Y = Y0;
				const CS::V3 L = CS::SolidPlace(L0, Pivot, P, Y, S.Now);
				const CS::V3 Off = CS::ToView(CS::Sub(L, L0), P0, Y0);
				Out.MaxStep = std::max(Out.MaxStep, static_cast<float>(CS::Size(CS::Sub(Off, PrevOff))));
				PrevOff = Off;
				Out.MaxTurn = std::max(Out.MaxTurn, std::fabs(S.Vel.Yaw) * Dt);
				if (Go > 0.01f) { ++Out.Moved; Out.Settled = I; }
				if (S.Side != 0.f && Side != 0.f && S.Side != Side) ++Out.Flips;
				if (S.Side != 0.f) Side = S.Side;
				const bool bSeen = !Covered(L, Y, 0.0);
				Out.bEndCovered = !bSeen;
				if (!bSeen) { Out.CoverS += Dt; Cover += Dt; Out.LongestS = std::max(Out.LongestS, Cover); }
				else Cover = 0.f;
				Out.MaxYaw = std::max(Out.MaxYaw, std::fabs(S.Now.Yaw));
				for (Out.EndRoom = 0.f; Out.EndRoom < 40.f && !Covered(L, Y, Out.EndRoom + 1.0); Out.EndRoom += 1.f) {}
			}
			Out.EndYaw = S.Now.Yaw; Out.EndUp = S.Now.Up; Out.EndIn = S.Now.In;
			return Out;
		};
		const auto Still = [](float) { return CS::V3{ 0.0, 0.0, 0.0 }; };
		const auto Ahead = [](float) { return 0.f; };
		for (const double D : { 50.0, 70.0, 100.0, 140.0, 200.0, 260.0 })
		{
			const FWorldT Wd{ { { -D * std::cos(8.5 * CS::DegToRad), D * std::sin(8.5 * CS::DegToRad), 18.0, 398.0 } }, {} };
			const FRunT R = Run(Wd, 8.f, Still, Ahead);
			Check(!R.bEndCovered && R.LongestS <= (D < 100.0 ? 2.2f : 1.5f) && R.Settled < 150 && R.Flips == 0,
				"he stops behind the swing post " + Num(D) + " cm from him: seen again after " + Num(R.LongestS) + " s, the lens " + Num(R.EndYaw) + " degrees round it and still from frame " + std::to_string(R.Settled) + ", the post never touched");
			Check(R.MaxStep <= CS::GovLensCapCm && R.MaxTurn <= CS::GovTurnCapDeg, "and no jump: " + Num(R.MaxStep) + " cm and " + Num(R.MaxTurn) + " degrees a frame at most");
			Check(R.EndRoom >= CS::SolidSeeCm - 2.f, "his shoulder is clear of the post's edge too: " + Num(R.EndRoom) + " cm round the lines to his head and chest");
		}
		{
			const FWorldT Wd{ { { -110.0, 16.0, 18.0, 398.0 } }, {} };
			const auto Swing = [](float T) { return std::clamp(T - 5.f, 0.f, 2.f) * 60.f; };
			for (const float Dir : { 1.f, -1.f })
			{
				const FRunT R = Run(Wd, 9.f, Still, [&](float T) { return Dir * Swing(T); });
				Check(R.MaxYaw >= 8.f && R.Places == 0 && R.MinRate >= 1.f - CS::SolidTurnShare - 0.01f && R.MaxRate <= 1.f + CS::SolidTurnShare + 0.01f && std::fabs(R.EndYaw) < 0.01f && !R.bEndCovered,
					"round a post by " + Num(R.MaxYaw) + " degrees, he turns the view " + (Dir > 0.f ? "one way" : "the other") + ": " + Num(R.MinRate * 60.f) + " to " + Num(R.MaxRate * 60.f) + " degrees a second for his 60, no new place meanwhile, home at the end");
			}
			FWorldT Row;
			for (int K = 0; K < 5; ++K) { const double A = CS::DegToRad * (150.0 - 30.0 * K); Row.Posts.push_back({ -150.0 * std::sin(A), 150.0 * std::cos(A), 18.0, 398.0 }); }
			const FRunT P = Run(Row, 9.f, Still, Swing);
			Check(P.Places == 0 && P.MinRate > 0.99f && P.MaxRate < 1.01f, "past a ring of posts: covered " + Num(P.LongestS) + " s at a time, his turn untouched");
			const FWorldT Cart{ {}, { { { -230.0, -260.0, 0.0 }, { -150.0, 260.0, 215.0 } } } };
			const FRunT C = Run(Cart, 6.f, Still, [](float T) { return -45.f + std::clamp(T, 0.f, 3.f) * 30.f; });
			Check(C.LongestS >= CS::SolidTurnCoverS && C.LongestS <= CS::SolidTurnCoverS + 1.2f && C.MaxStep <= CS::GovLensCapCm, "a wide cart the view creeps along: covered " + Num(C.LongestS) + " s, then the lens goes over it or in");
		}
		for (const double V : { 250.0, 450.0, 650.0 })
		{
			FWorldT Wd;
			for (int K = 0; K < 8; ++K) Wd.Posts.push_back({ -150.0 + 20.0 * (K % 3), 250.0 + 400.0 * K, 18.0, 398.0 });
			const FRunT R = Run(Wd, static_cast<float>(3600.0 / V), [V](float T) { return CS::V3{ 0.0, V * T, 0.0 }; }, Ahead);
			Check(R.Moved == 0, "he crosses a row of posts at " + Num(V) + " cm/s: covered " + Num(R.LongestS) + " s at a time, the lens never moves");
		}
		{
			const FWorldT Wd{ { { -140.0, 20.0, 18.0, 398.0 } }, {} };
			const FRunT R = Run(Wd, 9.f, [](float T) { return CS::V3{ 0.0, T < 4.f ? 0.0 : (T - 4.f) * 300.0, 0.0 }; }, Ahead);
			Check(R.MaxYaw >= 8.f && std::fabs(R.EndYaw) < 0.01f && !R.bEndCovered && R.MaxStep <= CS::GovLensCapCm && R.Settled < 210, "he walks on: home again by " + Num(R.Settled / 30.0) + " s, at most " + Num(R.MaxStep) + " cm a frame");
		}
		{
			const FWorldT Wd{ { { -130.0, 15.0, 18.0, 398.0 } }, {} };
			const FRunT R = Run(Wd, 24.f, [](float T) { return CS::V3{ 25.0 * std::sin(1.9 * T), 35.0 * std::sin(1.3 * T), 0.0 }; }, [](float T) { return static_cast<float>(12.0 * std::sin(0.7 * T)); });
			Check(R.LongestS <= 1.6f && R.CoverS <= 24.f * 0.3f && R.MaxStep <= CS::GovLensCapCm && R.Flips <= 6, "a fight round the post: covered " + Num(R.CoverS) + " of 24 s, " + Num(R.LongestS) + " s at the longest, " + std::to_string(R.Flips) + " changes of side, " + Num(R.MaxStep) + " cm a frame");
		}
		{
			const FWorldT Wd{ { { -120.0, 18.0, 18.0, 398.0 }, { -120.0, 78.0, 18.0, 398.0 }, { -120.0, -42.0, 18.0, 398.0 } }, {} };
			const FRunT R = Run(Wd, 8.f, Still, Ahead);
			Check(!R.bEndCovered && R.LongestS <= 2.5f && R.MaxStep <= CS::GovLensCapCm, "three posts in a row behind him: seen after " + Num(R.LongestS) + " s at " + Num(R.EndYaw) + " degrees, in " + Num(R.EndIn));
		}
		{
			const FWorldT Wd{ {}, { { { -230.0, -260.0, 0.0 }, { -150.0, 260.0, 215.0 } } } };
			const FRunT R = Run(Wd, 8.f, Still, Ahead);
			Check(!R.bEndCovered && (R.EndUp > 0.f || R.EndIn > 0.f) && R.LongestS <= 2.5f && R.MaxStep <= CS::GovLensCapCm, "a wide cart: raised " + Num(R.EndUp) + " degrees, in " + Num(R.EndIn) + ", turned " + Num(R.EndYaw) + "; seen after " + Num(R.LongestS) + " s");
		}
		{
			const FWorldT Wd{ {}, { { { -240.0, -900.0, 0.0 }, { -200.0, 900.0, 500.0 } } } };
			const FRunT R = Run(Wd, 8.f, Still, Ahead);
			Check(!R.bEndCovered && R.EndIn > 0.f && R.EndIn <= 0.51f && R.MaxStep <= CS::GovLensCapCm, "a long wall 2 m behind him: in along the arm by " + Num(R.EndIn) + " of its length, still " + Num((1.f - R.EndIn) * 303.5f) + " cm from him");
		}
		{
			const CS::V3 L0 = CS::Add(CS::V3{ 0.0, 0.0, 170.0 }, CS::FromView({ -300.0, 45.0, 10.0 }, -8.0, 0.0));
			const FWorldT Wd{ { { L0.X + 5.0, L0.Y + 20.0, 32.0, 400.0 } }, {} };
			const FRunT R = Run(Wd, 6.f, Still, Ahead), E = Run(Wd, 6.f, Still, Ahead, true);
			Check(R.Moved > 0 && std::fabs(R.EndYaw) + R.EndUp + R.EndIn > 0.f && R.MaxStep <= CS::GovLensCapCm, "the lens at rest in a barrel moves out of it (" + Num(R.EndYaw) + " degrees)");
			Check(E.Moved > 0 && E.MaxYaw == 0.f && E.EndUp == 0.f && E.EndIn > 0.f, "with EYE held it comes in along its arm by " + Num(E.EndIn) + " and never turns");
			const FWorldT Cov{ { { -140.0, 20.0, 18.0, 398.0 } }, {} };
			Check(Run(Cov, 6.f, Still, Ahead, true).Moved == 0, "EYE: a post over Arin does not turn the player's own view");
		}
		// EYE pressed while the lens stands round a post: the turn it has stays, no drift; let go of EYE and it works again
		{
			CS::FSolid S;
			S.Now = S.Want = CS::FSolidAt{ 20.f, 0.f, 0.f };
			S.bOn = true;
			S.CoverFor = CS::SolidCoverS;
			const auto Never = [](const CS::FSolidAt&, float) { return false; };
			for (int I = 0; I < 90; ++I) CS::SolidStep(S, true, false, false, 300.f, 0.5f, true, Dt, Never);
			Check(S.Now.Yaw == 20.f, "EYE pressed with the lens round a post: 3 s later the view has not drifted");
			for (int I = 0; I < 90; ++I) CS::SolidStep(S, false, false, true, 300.f, 0.5f, false, Dt, Never);
			Check(CS::SolidHome(S.Now), "and home once it is let go and the way is clear");
		}
		for (const float Hz : { 60.f, 30.f, 20.f })
		{
			const float Tick = 1.f / Hz;
			const std::string At = " at " + std::to_string(static_cast<int>(Hz)) + " frames a second";
			const auto Never = [](const CS::FSolidAt&, float) { return false; };
			struct FLookUp { float Yaw = 0.f, HomeAt = -1.f, MostStep = 0.f, MostTurn = 0.f, FirstMove = -1.f; bool bBack = false; };
			auto Look = [&](float Yaw, float Seconds, auto&& Walks)
			{
				CS::FSolid S;
				S.Now = S.Want = CS::FSolidAt{ Yaw, 0.f, 0.f };
				S.bOn = true;
				S.CoverFor = CS::SolidCoverS;
				FLookUp Out;
				for (int I = 0; I < static_cast<int>(Seconds * Hz); ++I)
				{
					const float Was = S.Now.Yaw;
					Out.MostStep = std::max(Out.MostStep, CS::SolidStep(S, false, false, true, 300.f, 0.5f, true, Tick, Never, false, 0.f, Walks(I * Tick)));
					Out.MostTurn = std::max(Out.MostTurn, std::fabs(S.Now.Yaw - Was));
					Out.bBack = Out.bBack || std::fabs(S.Now.Yaw) > std::fabs(Was) + 1e-4f;
					if (Out.FirstMove < 0.f && S.Now.Yaw != Was) Out.FirstMove = I * Tick;
					if (Out.HomeAt < 0.f && CS::SolidHome(S.Now)) Out.HomeAt = (I + 1) * Tick;
				}
				Out.Yaw = S.Now.Yaw;
				return Out;
			};
			const auto Runs = [](float) { return true; };
			const auto Stands = [](float) { return false; };
			for (const float Yaw : { 38.f, -65.f })
			{
				const FLookUp W = Look(Yaw, 8.f, Runs), S = Look(Yaw, 30.f, Stands);
				Check(W.Yaw == 0.f && W.HomeAt > CS::SolidHomeS && W.HomeAt < CS::SolidHomeS + std::fabs(Yaw) / std::min(18.f, 0.7f * Hz) + 0.8f && !W.bBack && W.MostStep <= CS::GovLensCapCm + 1e-3f && W.MostTurn <= CS::GovTurnCapDeg + 1e-3f,
					"looking up, " + Num(Yaw) + " degrees round a post left behind: he walks on and it is home after " + Num(W.HomeAt) + " s, at most " + Num(W.MostTurn) + " degrees a frame" + At);
				Check(S.Yaw == Yaw && S.FirstMove < 0.f, "he stands: 30 s later it is still " + Num(S.Yaw) + At);
			}
			const FLookUp P = Look(38.f, 12.f, [](float T) { return T < 2.f || T > 7.f; }), Q = Look(38.f, 6.f, [](float T) { return T < 2.f; });
			Check(Q.Yaw > 1.f && Q.Yaw < 37.f && P.Yaw == 0.f && !P.bBack && P.MostStep <= CS::GovLensCapCm + 1e-3f, "he stops on the way: held at " + Num(Q.Yaw) + ", home once he goes on" + At);
			CS::FSolid In;
			In.Now = In.Want = CS::FSolidAt{ 20.f, 0.f, 0.f };
			In.bOn = true;
			for (int I = 0; I < static_cast<int>(3.f * Hz); ++I) CS::SolidStep(In, false, true, false, 300.f, 0.5f, true, Tick, Never, false, 0.f, true);
			Check(In.Now.Yaw == 20.f && In.bOn, "the lens still against the thing: the turn stays, walking or not" + At);
		}
		// the plain view has room again (its second's clock runs): the place it holds is kept and nothing cheaper looked for; one
		// that has closed (a wall within the governor's 12 cm of it) sends the lens home then and there, to no third place; and a
		// cover that was over before a place was found moves nothing
		{
			CS::FSolid S;
			S.Now = S.Want = CS::FSolidAt{ 20.f, 0.f, 0.f };
			S.bOn = true;
			int Asked = 0, Others = 0;
			auto Holds = [&](const CS::FSolidAt& A, float) { ++Asked; Others += CS::SolidSame(A, CS::FSolidAt{ 20.f, 0.f, 0.f }) ? 0 : 1; return true; };
			for (int I = 0; I < 27; ++I) CS::SolidStep(S, false, false, true, 300.f, 0.5f, false, Dt, Holds);
			Check(S.bOn && S.Now.Yaw == 20.f && Others == 0 && Asked >= 3 && Asked <= 7, "the plain view clear for 0.9 s: the lens stays where it is, " + std::to_string(Asked) + " looks at its place, none at another");
			for (int I = 0; I < 60; ++I) CS::SolidStep(S, false, false, true, 300.f, 0.5f, false, Dt, Holds);
			Check(!S.bOn && CS::SolidHome(S.Now), "and home after the second");
			CS::FSolid C;
			C.Now = C.Want = CS::FSolidAt{ 20.f, 0.f, 0.f };
			C.bOn = true;
			int Third = 0;
			float Most = 0.f, Was = 20.f;
			bool bBack = false;
			// (its place closed, every other place open)
			auto Closed = [](const CS::FSolidAt& A, float) { return !CS::SolidSame(A, CS::FSolidAt{ 20.f, 0.f, 0.f }); };
			for (int I = 0; I < 45; ++I)
			{
				Most = std::max(Most, CS::SolidStep(C, false, false, true, 300.f, 0.5f, false, Dt, Closed));
				Third += !CS::SolidHome(C.Want) && !CS::SolidSame(C.Want, CS::FSolidAt{ 20.f, 0.f, 0.f }) ? 1 : 0;
				bBack = bBack || C.Now.Yaw > Was + 1e-4f;
				Was = C.Now.Yaw;
			}
			Check(Third == 0 && !bBack && CS::SolidHome(C.Now) && Most <= CS::GovLensCapCm, "its place closed with the plain view clear: straight home, eased, by way of no other place (" + std::to_string(Third) + " frames towards one)");
			CS::FSolid N;
			float Moved = 0.f;
			const auto Never = [](const CS::FSolidAt&, float) { return false; };
			for (int I = 0; I < 21; ++I) Moved += CS::SolidStep(N, true, false, false, 300.f, 0.5f, false, Dt, Never);
			for (int I = 0; I < 40; ++I) Moved += CS::SolidStep(N, false, false, true, 300.f, 0.5f, false, Dt, Holds);
			Check(Moved == 0.f && !N.bOn, "he walked clear before a place was found: the view never moved (" + Num(Moved) + " cm)");
		}
		// nothing clear anywhere: it stays where it is (no hunting), and pays for SolidPerFrame places a frame at most
		{
			CS::FSolid S;
			int Most = 0, Now = 0;
			for (int I = 0; I < 150; ++I)
			{
				Now = 0;
				CS::SolidStep(S, true, false, false, 300.f, 0.5f, false, Dt, [&](const CS::FSolidAt&, float) { ++Now; return false; });
				Most = std::max(Most, Now);
			}
			Check(CS::SolidHome(S.Now) && S.bOn && Most == CS::SolidPerFrame, "nothing clear: the view stays, " + std::to_string(Most) + " places tried a frame at most");
			Check(CS::SolidPerFrame <= 4 && CS::SolidMaxTries <= CS::SolidPerFrame * 10 && CS::SolidCalmFrames >= 2 && CS::SolidCalmFrames <= 4, "a phone's frame: 4 places at most, the whole list in a third of a second, and one calm frame in 3 looks at all");
		}
		// the governor passes the stage's move on as it is: within a few centimetres of it all the way, no emergency needed
		{
			CS::FSolid S;
			S.Want = CS::FSolidAt{ 28.f, 0.f, 0.f };
			CS::FGov Gv;
			CS::Govern(Gv, { 0.0, 0.0, 0.0 }, 0.f, 0.f, Dt, false);
			const CS::V3 Pivot{ 0.0, 0.0, 170.0 }, L0 = CS::Add(Pivot, CS::FromView({ -300.0, 45.0, 10.0 }, -8.0, 0.0));
			double Lag = 0.0;
			for (int I = 0; I < 120; ++I)
			{
				CS::SolidEase(S, 300.f, Dt);
				float P = -8.f, Y = 0.f;
				const CS::V3 L = CS::SolidPlace(L0, Pivot, P, Y, S.Now);
				const CS::V3 Off = CS::ToView(CS::Sub(L, L0), -8.0, 0.0);
				CS::Govern(Gv, Off, 0.f, Y, Dt, false);
				Lag = std::max(Lag, CS::Size(CS::Sub(Gv.Lens, Off)));
			}
			Check(Lag < 12.0 && CS::Size(CS::Sub(Gv.Lens, CS::ToView(CS::Sub(L0, L0), 0.0, 0.0))) > 100.0, "through the governor: at most " + Num(Lag) + " cm behind it");
		}
		// an hour of play among 26 posts and 10 crates in a 30 m yard, 60 yards of a minute each: he runs, walks, stops and turns
		// the view as he likes. The lens is to be calm (out once every couple of minutes, no step, no hunting) and he is to be
		// seen: against the plain view, which nothing solid hides from any more
		{
			double Secs = 0.0, Cov = 0.0, PlainCov = 0.0, InS = 0.0, PlainIn = 0.0, Longest = 0.0, MostStep = 0.0, MostTurn = 0.0;
			int Outs = 0, Hunts = 0, Long = 0, PlainLong = 0;
			long Asked = 0;
			for (unsigned Yard = 0; Yard < 60; ++Yard)
			{
				unsigned Seed = 7919u * (Yard + 1u);
				auto U = [&](double A, double B) { Seed = Seed * 1664525u + 1013904223u; return A + (B - A) * ((Seed >> 8) & 0xffffu) / 65535.0; };
				FWorldT Wd;
				for (int I = 0; I < 26; ++I) { const double X = U(-1500.0, 1500.0), Y = U(-1500.0, 1500.0), R = U(8.0, 30.0); Wd.Posts.push_back({ X, Y, R, U(220.0, 420.0) }); }
				for (int I = 0; I < 10; ++I) { const double X = U(-1500.0, 1500.0), Y = U(-1500.0, 1500.0), H = U(35.0, 75.0); Wd.Boxes.push_back({ { X - H, Y - H, 0.0 }, { X + H, Y + H, U(90.0, 190.0) } }); }
				CS::FSolid S;
				CS::FSolidAt PrevWant;
				CS::V3 Feet{ 0.0, 0.0, 0.0 }, To = Feet, PrevOff{ 0.0, 0.0, 0.0 };
				double Speed = 0.0, Wait = 0.0, Yaw = 0.0, StickFor = 0.0, Stick = 0.0, Spell = 0.0, PlainSpell = 0.0, WantAt = -9.0;
				bool bWasOn = false;
				for (int I = 0; I < 1800; ++I)
				{
					const double Left = std::hypot(To.X - Feet.X, To.Y - Feet.Y);
					if (Wait > 0.0) { Wait -= Dt; Speed = 0.0; }
					else if (Left < 20.0) { Wait = U(0.0, 1.0) < 0.6 ? U(0.5, 5.0) : 0.0; To.X = U(-1300.0, 1300.0); To.Y = U(-1300.0, 1300.0); Speed = U(0.0, 1.0) < 0.5 ? 590.0 : 300.0; }
					else
					{
						// (round a post, away from a crate: he walks through neither)
						CS::V3 N = CS::Add(Feet, { (To.X - Feet.X) / Left * Speed * Dt, (To.Y - Feet.Y) / Left * Speed * Dt, 0.0 });
						for (const FPost& P : Wd.Posts) { const double D = std::max(1.0, std::hypot(N.X - P.X, N.Y - P.Y)), Mn = P.R + 38.0; if (D < Mn) { N.X = P.X + (N.X - P.X) / D * Mn + 3.0; N.Y = P.Y + (N.Y - P.Y) / D * Mn; } }
						bool bIn = false;
						for (const FBoxT& X : Wd.Boxes) bIn = bIn || (N.X > X.Lo.X - 36.0 && N.X < X.Hi.X + 36.0 && N.Y > X.Lo.Y - 36.0 && N.Y < X.Hi.Y + 36.0);
						if (bIn) { To.X = U(-1300.0, 1300.0); To.Y = U(-1300.0, 1300.0); } else Feet = N;
					}
					// (his thumb now and then, else the view comes round to where he goes at 45 degrees a second at most)
					if (StickFor <= 0.0 && U(0.0, 1.0) < 0.01) { StickFor = U(0.3, 2.0); Stick = U(-160.0, 160.0); }
					const double WasYaw = Yaw;
					if (StickFor > 0.0) { StickFor -= Dt; Yaw += Stick * Dt; }
					else if (Speed > 0.0) Yaw += std::clamp(static_cast<double>(CS::Wrap(static_cast<float>(std::atan2(To.Y - Feet.Y, To.X - Feet.X) / CS::DegToRad - Yaw))), -45.0 * Dt, 45.0 * Dt);
					const float His = static_cast<float>(std::fabs(Yaw - WasYaw)) / Dt, P0 = -8.f, Y0 = CS::Wrap(static_cast<float>(Yaw));
					const CS::V3 Pivot{ Feet.X, Feet.Y, 170.0 }, Head{ Feet.X, Feet.Y, 172.0 }, Chest{ Feet.X, Feet.Y, 128.0 };
					const CS::V3 L0 = CS::Add(Pivot, CS::FromView({ -300.0, 45.0, 10.0 }, P0, Y0));
					auto Covered = [&](const CS::V3& L, float Yw, double Room)
					{
						const CS::V3 Rt{ -std::sin(Yw * CS::DegToRad) * CS::SolidSideCm, std::cos(Yw * CS::DegToRad) * CS::SolidSideCm, 0.0 };
						if (Room > 0.0) return Cross(Wd, L, Head, Room) || Cross(Wd, L, Chest, Room);
						return CS::SolidCovered(Cross(Wd, L, Head, 0.0), Cross(Wd, L, Chest, 0.0), Cross(Wd, L, CS::Sub(Chest, Rt), 0.0), Cross(Wd, L, CS::Add(Chest, Rt), 0.0));
					};
					auto Against = [&](const CS::V3& L, double Room) { return Cross(Wd, L, CS::Add(L, { 0.0, 0.0, 0.01 }), Room); };
					auto Clear = [&](const CS::FSolidAt& A, float Room)
					{
						++Asked;
						float P = P0, Y = Y0;
						const CS::V3 L = CS::SolidPlace(L0, Pivot, P, Y, A);
						return !Against(L, Room) && !Covered(L, Y, Room < CS::SolidRoomCm ? Room : CS::SolidSeeCm);
					};
					const bool bCov = Covered(L0, Y0, 0.0), bAg = Against(L0, CS::SolidAgainstCm);
					const float R0 = static_cast<float>(CS::Size(CS::Sub(L0, Pivot)));
					CS::SolidStep(S, bCov, bAg, !bCov && !bAg && !Covered(L0, Y0, CS::SolidSeeCm), R0, 1.f - CS::SolidMinCm / R0, false, Dt, Clear, false, His);
					float P = P0, Y = Y0;
					const CS::V3 L = CS::SolidPlace(L0, Pivot, P, Y, S.Now), Off = CS::ToView(CS::Sub(L, L0), P0, Y0);
					MostStep = std::max(MostStep, CS::Size(CS::Sub(Off, PrevOff)));
					PrevOff = Off;
					MostTurn = std::max(MostTurn, static_cast<double>(std::fabs(S.Vel.Yaw)) * Dt);
					Outs += S.bOn && !bWasOn ? 1 : 0;
					bWasOn = S.bOn;
					if (!CS::SolidSame(S.Want, PrevWant)) { Hunts += I * Dt - WantAt < 0.5 ? 1 : 0; WantAt = I * Dt; PrevWant = S.Want; }
					const bool bEnd = Covered(L, Y, 0.0);
					// (a spell of more than 2 s counted once)
					Long += bEnd && Spell <= 2.0 && Spell + Dt > 2.0 ? 1 : 0;
					PlainLong += bCov && PlainSpell <= 2.0 && PlainSpell + Dt > 2.0 ? 1 : 0;
					Spell = bEnd ? Spell + Dt : 0.0;
					PlainSpell = bCov ? PlainSpell + Dt : 0.0;
					Longest = std::max(Longest, Spell);
					Secs += Dt;
					Cov += bEnd ? Dt : 0.f;
					PlainCov += bCov ? Dt : 0.f;
					InS += Against(L, 0.0) ? Dt : 0.f;
					PlainIn += Against(L0, 0.0) ? Dt : 0.f;
				}
			}
			const double Min = Secs / 60.0;
			Check(PlainCov > 1.5 * Cov && Cov < 0.025 * Secs && Longest < 4.5 && Long <= 2 && PlainLong >= 8, "an hour among posts and crates: he is covered " + Num(100.0 * Cov / Secs) + " % of it against " + Num(100.0 * PlainCov / Secs) + " % by the plain view, for more than 2 s " + std::to_string(Long) + " times against " + std::to_string(PlainLong) + " (" + Num(Longest) + " s at the longest)");
			Check(InS <= PlainIn && InS < 0.003 * Secs, "the lens stands in one " + Num(100.0 * InS / Secs) + " % of it against " + Num(100.0 * PlainIn / Secs) + " %");
			Check(Outs > 0 && Outs < Min && Hunts < 0.2 * Min && MostStep <= CS::GovLensCapCm && MostTurn <= CS::GovTurnCapDeg, "the lens leaves the plain view " + Num(Outs / Min) + " times a minute, takes a second place within half a second " + Num(Hunts / Min) + ", " + Num(MostStep) + " cm and " + Num(MostTurn) + " degrees a frame at most");
			Check(Asked < 2.0 * Secs, "and asks about " + Num(Asked / Secs) + " places a second");
		}
		// 20b. foes: none alive is put away; the lens goes round him by a small turn, a raise or a step in, and does not swing about
		Check(CS::SegInPost({ 0.0, 0.0, 100.0 }, { 300.0, 0.0, 100.0 }, 150.0, 20.0, 28.0, 0.0, 200.0) && !CS::SegInPost({ 0.0, 0.0, 100.0 }, { 300.0, 0.0, 100.0 }, 150.0, 30.0, 28.0, 0.0, 200.0)
			&& !CS::SegInPost({ 0.0, 0.0, 260.0 }, { 300.0, 0.0, 220.0 }, 150.0, 0.0, 28.0, 0.0, 200.0) && !CS::SegInPost({ 0.0, 0.0, 100.0 }, { 100.0, 0.0, 100.0 }, 150.0, 0.0, 28.0, 0.0, 200.0),
			"a line through a standing body: beside it, over its head and short of it are clear");
		{
			int Alive = 0;
			for (float Cm : { -20.f, -1.f, 0.f, 3.f, 60.f, 150.f }) Alive += CS::FoeAway(false, Cm) ? 1 : 0;
			Check(Alive == 0, "no living foe is ever put away, the lens inside him or not");
			Check(CS::FoeAway(true, -8.f) && CS::FoeAway(true, 2.f) && !CS::FoeAway(true, 6.f) && !CS::FoeAway(true, 60.f) && !CS::FoeAway(true, 160.f) && CS::FoeDeadCm <= 6.f, "a dead one only while the lens is inside his body or " + Num(CS::FoeDeadCm) + " cm from it (F01's 160 cm)");
		}
		{
			using M = CS::EMay;
			Check(CS::FoePlace({ 28.f, 0.f, 0.f }, M::Small) && CS::FoePlace({ 0.f, 14.f, 0.f }, M::Small) && CS::FoePlace({ 0.f, 0.f, 0.35f }, M::Small) && !CS::FoePlace({ 38.f, 0.f, 0.f }, M::Small) && !CS::FoePlace({ 0.f, 22.f, 0.f }, M::Small) && !CS::FoePlace({ 0.f, 0.f, 0.42f }, M::Small),
				"for a foe: 28 degrees round, 14 over or about a third of the arm in, at most");
			Check(CS::FoePlace({ 14.f, 0.f, 0.f }, M::Lock) && CS::FoePlace({ 0.f, 0.f, 0.36f }, M::Lock) && !CS::FoePlace({ 20.f, 0.f, 0.f }, M::Lock) && !CS::FoePlace({ 0.f, 8.f, 0.f }, M::Lock) && CS::FoePlace({ 65.f, 22.f, 0.5f }, M::Any), "locked on: 14 degrees round at most or in along its own line, never raised; a solid thing: as ever");
			CS::FSolidAt T[CS::SolidMaxTries];
			const int Small = CS::SolidTries({}, 0.f, 0.5f, false, T, M::Small);
			bool bFits = true, bStep = false;
			for (int K = 0; K < Small; ++K) { bFits = bFits && CS::FoePlace(T[K], M::Small); bStep = bStep || (T[K].In > 0.f && T[K].Yaw == 0.f && T[K].Up == 0.f); }
			Check(Small >= 12 && Small <= 24 && bFits && bStep && std::fabs(T[0].Yaw) == 8.f && T[0].Up == 0.f && T[0].In == 0.f, "for a foe " + std::to_string(Small) + " places, the smallest turn first, a step in among them");
			const int Lock = CS::SolidTries({}, 0.f, 0.5f, false, T, M::Lock);
			Check(Lock == 6 && std::fabs(T[0].Yaw) == 8.f && std::fabs(T[3].Yaw) == 14.f && T[4].In == 0.2f && T[5].In == 0.35f, "locked on 6: 8 and 14 degrees either way, then in along the arm");
			const CS::V3 Pivot{ 0.0, 0.0, 145.0 }, Man{ 205.0, 0.0, 128.0 }, L0 = CS::Add(Pivot, CS::FromView({ -355.0, 194.0, 0.0 }, -8.0, 0.0));
			auto Place = [&](const CS::V3& Of, const CS::FSolidAt& At)
			{
				float Pt = -8.f, Yw = 0.f;
				const CS::V3 Lens = CS::SolidPlace(L0, Pivot, Pt, Yw, At); // (by itself: it turns Pt and Yw, and g++ reads them first when all stands in one call)
				const CS::V3 V = CS::ToView(CS::Sub(Of, Lens), Pt, Yw);
				return V.Y / V.X / 1.036 * 0.5;
			};
			double Moved = 0.0, His = 0.0, Gap = 9.0;
			for (int K = 0; K < Lock; ++K)
			{
				Moved = std::max(Moved, std::fabs(Place(Man, T[K]) - Place(Man, {})));
				His = std::max(His, std::fabs(Place(Pivot, T[K]) - Place(Pivot, {})));
				Gap = std::min(Gap, Place(Man, T[K]) - Place(Pivot, T[K]));
			}
			Check(Moved < 0.06 && His < 1e-6 && Gap > 0.03, "and the man he is locked on to stays beside him: he moves by " + Num(static_cast<float>(100.0 * Moved)) + " % of the picture's width at most, Arin not at all, and he never goes behind Arin (" + Num(static_cast<float>(100.0 * Gap)) + " % between them at the least, "
				+ Num(static_cast<float>(100.0 * (Place(Man, {}) - Place(Pivot, {})))) + " in the lock's own view)");
		}
		{
			struct FFoeRun { float CoverS = 0.f, LongestS = 0.f, InS = 0.f, LongestIn = 0.f, MaxStep = 0.f, MaxTurn = 0.f, MaxYaw = 0.f, MaxUp = 0.f, MaxIn = 0.f, Travel = 0.f; int Changes = 0, Back = 0, Side = 0; bool bAtEnd = false; };
			// Foes(t): where they stand. The plain view as it is, the stage, the stage with the lock-on. The heights are the play
			// view's own (a lane fight): the pivot 145 cm over the ground, the lens 195, a foe 200 tall
			enum class EView { Plain, Free, Locked };
			auto RunFoes = [&](float Seconds, auto&& Foes, EView View, float Hz = 30.f, double Right = 45.0, double Back = 300.0)
			{
				FFoeRun Out;
				CS::FSolid S;
				const float Tick = 1.f / Hz;
				float Cover = 0.f, FoeFor = 0.f, Face = 0.f, Dir = 0.f, Ext = 0.f;
				CS::FSolidAt Was;
				CS::V3 PrevOff{ 0.0, 0.0, 0.0 };
				std::vector<CS::V3> Prev;
				const CS::V3 Pivot{ 0.0, 0.0, 145.0 }, Head{ 0.0, 0.0, 172.0 }, Chest{ 0.0, 0.0, 128.0 }, L0 = CS::Add(Pivot, CS::FromView({ -Back, Right, 10.0 }, -8.0, 0.0));
				const float R0 = static_cast<float>(CS::Size(CS::Sub(L0, Pivot)));
				for (int I = 0; I < static_cast<int>(Seconds * Hz); ++I)
				{
					const std::vector<CS::V3> At = Foes(I * Tick);
					std::vector<CS::FFoe> F;
					for (size_t K = 0; K < At.size(); ++K) F.push_back(CS::FoeOf(At[K].X, At[K].Y, 0.0, 200.0, Prev.size() == At.size() ? (At[K].X - Prev[K].X) / Tick : 0.0, Prev.size() == At.size() ? (At[K].Y - Prev[K].Y) / Tick : 0.0));
					Prev = At;
					const CS::TFoes<std::vector<CS::FFoe>> Men(F, Pivot, Head, Chest);
					// (a 20:9 phone's fight view: 50 degrees up and down)
					const CS::FFoeView W0{ L0, -8.f, 0.f, 1.036f, 0.4663f };
					auto ViewAt = [&](const CS::FSolidAt& A) { CS::FFoeView W = W0; W.L = CS::SolidPlace(L0, Pivot, W.Pitch, W.Yaw, A); return W; };
					// (as ULGCameraGuard::SolidLens has it, no solid thing about)
					const CS::EMay May = View == EView::Locked ? CS::EMay::Lock : CS::EMay::Small;
					const CS::V3 LNow = ViewAt(S.Now).L;
					auto Clear = [&](const CS::FSolidAt& A, float Room) { return Room < CS::SolidRoomCm ? FoeFor < CS::SolidCoverS : Men.Clear(LNow, ViewAt(A), Room, S.bLess); };
					const bool bCov = Men.Over(W0, S.bOn), bAt = Men.Fills(W0, S.bOn), bRoom = !bCov && !bAt && !Men.Lines(Men.Now, L0, CS::SolidRoomCm);
					S.Side = Men.Side(ViewAt(S.Now));
					if (View != EView::Plain) CS::SolidStep(S, bCov, bAt, bRoom, R0, 1.f - CS::SolidMinCm / R0, false, Tick, Clear, true, 0.f, false, May, !bCov && Men.Over(W0, true));
					float P = -8.f, Y = 0.f;
					const CS::V3 L = CS::SolidPlace(L0, Pivot, P, Y, S.Now), Off = CS::ToView(CS::Sub(L, L0), -8.0, 0.0);
					const float Go = static_cast<float>(CS::Size(CS::Sub(Off, PrevOff)));
					Out.MaxStep = std::max(Out.MaxStep, Go);
					Out.Travel += Go;
					PrevOff = Off;
					if (!CS::SolidSame(S.Want, Was)) { ++Out.Changes; if (Out.Side == 0 && S.Want.Yaw != 0.f) Out.Side = S.Want.Yaw > 0.f ? 1 : -1; }
					Was = S.Want;
					// (turned back: the turn's own way reversed after 5 degrees or more)
					if (std::fabs(S.Now.Yaw - Ext) > 5.f && (S.Now.Yaw - Ext) * Dir <= 0.f) { Out.Back += Dir != 0.f ? 1 : 0; Dir = S.Now.Yaw > Ext ? 1.f : -1.f; }
					if ((S.Now.Yaw - Ext) * Dir > 0.f) Ext = S.Now.Yaw;
					Out.MaxTurn = std::max(Out.MaxTurn, std::fabs(S.Vel.Yaw) * Tick);
					Out.MaxYaw = std::max(Out.MaxYaw, std::fabs(S.Now.Yaw));
					Out.MaxUp = std::max(Out.MaxUp, S.Now.Up);
					Out.MaxIn = std::max(Out.MaxIn, S.Now.In);
					// (bFace: a man takes 40 parts in a hundred of the picture or more)
					const bool bHid = CS::FoesOver(F, L, Head, Chest), bFace = CS::FoesFill(F, ViewAt(S.Now)) >= 0.4f;
					FoeFor = S.bOn && !CS::SolidHome(S.Want) ? Men.Spent(FoeFor, ViewAt(S.Want), Tick) : 0.f;
					Cover = bHid ? Cover + Tick : 0.f;
					Face = bFace ? Face + Tick : 0.f;
					Out.CoverS += bHid ? Tick : 0.f;
					Out.InS += bFace ? Tick : 0.f;
					Out.LongestS = std::max(Out.LongestS, Cover);
					Out.LongestIn = std::max(Out.LongestIn, Face);
					Out.bAtEnd = CS::FoesFill(F, ViewAt(S.Now)) >= CS::FoeFillRoom || bHid;
				}
				return Out;
			};
			// one who stops halfway between them, 1.5 m in front of the lens (nearer to it than that, it looks over his head)
			const auto Near = [](float) { return std::vector<CS::V3>{ { -150.0, 20.0, 0.0 } }; };
			for (const float Hz : { 60.f, 30.f, 20.f })
			{
				const FFoeRun N0 = RunFoes(6.f, Near, EView::Plain, Hz), N1 = RunFoes(6.f, Near, EView::Free, Hz);
				Check(N0.CoverS > 5.9f && N1.LongestS <= 1.6f && N1.MaxYaw <= CS::FoeTurnDeg && N1.MaxStep <= CS::GovLensCapCm && N1.Changes == 1, "a foe who stops between the lens and him: covered " + Num(N1.LongestS) + " s of 6, then the lens is " + Num(N1.MaxYaw) + " degrees round him, " + std::to_string(static_cast<int>(Hz)) + " frames a second");
			}
			// one who stops in the lens's own place or just ahead of it fills the picture: off him at once, by the least.
			// Beside or behind the lens he is not in
			// the picture: nothing moves
			for (const float Hz : { 60.f, 30.f, 20.f })
			{
				const CS::V3 L0 = CS::Add(CS::V3{ 0.0, 0.0, 145.0 }, CS::FromView({ -300.0, 45.0, 10.0 }, -8.0, 0.0));
				std::string Said;
				bool bOk = true;
				for (const auto& D : { std::pair<double, double>{ 0.0, 0.0 }, { 15.0, 0.0 }, { 30.0, -10.0 }, { 30.0, 10.0 }, { 45.0, 5.0 } })
				{
					const FFoeRun R = RunFoes(6.f, [&](float) { return std::vector<CS::V3>{ { L0.X + D.first, L0.Y + D.second, 0.0 } }; }, EView::Free, Hz);
					bOk = bOk && !R.bAtEnd && R.LongestIn < 0.5f && R.MaxYaw <= CS::FoeTurnDeg && R.MaxUp <= CS::FoeRaiseDeg && R.MaxIn <= CS::FoeStepIn && R.Changes == 1 && R.MaxStep <= CS::GovLensCapCm + 1e-3f && R.MaxTurn <= CS::GovTurnCapDeg + 1e-3f;
					Said += (Said.empty() ? "" : ", ") + Num(R.LongestIn) + " s (" + Num(R.MaxYaw) + " deg, up " + Num(R.MaxUp) + ", in " + Num(R.MaxIn) + ")";
				}
				Check(bOk, "one who stands in the lens or right ahead of it, " + std::to_string(static_cast<int>(Hz)) + " frames a second: 40 parts in a hundred of the picture for " + Said + ", one place taken and kept");
				bool bStill = true;
				for (const auto& D : { std::pair<double, double>{ 0.0, 45.0 }, { 0.0, -45.0 }, { -35.0, 10.0 }, { -60.0, 0.0 } })
				{
					const FFoeRun R = RunFoes(3.f, [&](float) { return std::vector<CS::V3>{ { L0.X + D.first, L0.Y + D.second, 0.0 } }; }, EView::Free, Hz);
					bStill = bStill && R.Travel < 0.01f && R.InS == 0.f;
				}
				Check(bStill, "one who stands beside the lens or behind it is not in the picture: nothing moves");
			}
			// one who runs in from behind the lens to strike at Arin's back and stops in front of it: the lens is on its way before he is there
			{
				const auto RunsIn = [](float T) { return std::vector<CS::V3>{ { -std::max(205.0, 900.0 - 420.0 * T), 62.0, 0.0 } }; };
				const FFoeRun N0 = RunFoes(5.f, RunsIn, EView::Plain, 30.f, 72.0, 235.0), N1 = RunFoes(5.f, RunsIn, EView::Free, 30.f, 72.0, 235.0);
				Check(N0.LongestIn > 2.5f && N1.LongestIn < 0.5f && N1.Changes <= 2, "one who runs in from behind and stops right ahead of the lens: 40 parts in a hundred of the picture for " + Num(N1.LongestIn) + " s (" + Num(N0.LongestIn) + " with the lens left alone)");
			}
			// one passing: nothing moves
			const auto Pass = [](float T) { return std::vector<CS::V3>{ { -180.0, -260.0 + 200.0 * T, 0.0 } }; };
			Check(RunFoes(3.f, Pass, EView::Free).Travel < 0.01f, "a foe who walks past the lens moves nothing");
			// a man who goes slowly round Arin past the lens: it goes the other way, not along with him
			for (const double W : { 12.0, -12.0 })
			{
				const FFoeRun R = RunFoes(5.f, [W](float T) { const double A = CS::DegToRad * (180.0 - 8.5 - W * 0.7 + W * T); return std::vector<CS::V3>{ { 190.0 * std::cos(A), 190.0 * std::sin(A), 0.0 } }; }, EView::Free);
				Check(R.Side != 0 && R.LongestS < 1.7f && R.Changes <= 2, std::string("a man who circles slowly ") + (W > 0.0 ? "one way" : "the other") + ": the lens to the " + (R.Side > 0 ? "right" : "left") + ", covered " + Num(R.LongestS) + " s at the longest, " + std::to_string(R.Changes) + " changes");
			}
			// three men round him, a third of the circle apart, at the distance they fight from (LGEnemy.cpp TickChase: 2.05 m), circling
			// for a minute at any pace either way: no swinging about, and he is seen no less than with the lens left alone
			{
				float WorstBack = 0.f, WorstChanges = 0.f, WorstMore = -1e9f, WorstLong = 0.f, WorstStep = 0.f, Cov = 0.f, Cov0 = 0.f, Travel = 0.f;
				int Runs = 0;
				for (const double W : { -60.0, -40.0, -25.0, -15.0, -8.0, -4.0, 4.0, 8.0, 15.0, 25.0, 40.0, 60.0 })
					for (const double From : { 0.0, 40.0, 80.0 })
					{
						const auto Three = [W, From](float T)
						{
							std::vector<CS::V3> Out;
							for (int K = 0; K < 3; ++K) { const double A = CS::DegToRad * (From + 120.0 * K + W * T), R = 205.0 + 20.0 * std::sin(0.9 * T + 2.1 * K); Out.push_back({ R * std::cos(A), R * std::sin(A), 0.0 }); }
							return Out;
						};
						const FFoeRun P = RunFoes(60.f, Three, EView::Plain), R = RunFoes(60.f, Three, EView::Free);
						WorstBack = std::max(WorstBack, static_cast<float>(R.Back));
						WorstChanges = std::max(WorstChanges, static_cast<float>(R.Changes));
						WorstMore = std::max(WorstMore, R.CoverS - P.CoverS);
						WorstLong = std::max(WorstLong, R.LongestS);
						WorstStep = std::max(WorstStep, R.MaxStep);
						Cov += R.CoverS; Cov0 += P.CoverS; Travel += R.Travel; ++Runs;
						if (std::getenv("LGFOES")) std::printf("  three at %5.0f deg/s from %2.0f: covered %.1f s (plain %.1f), longest %.2f (%.2f), changes %d, back %d, yaw %.0f up %.0f in %.2f, %.0f cm/s, in the face %.1f s (%.1f)\n", W, From, R.CoverS, P.CoverS, R.LongestS, P.LongestS, R.Changes, R.Back, R.MaxYaw, R.MaxUp, R.MaxIn, R.Travel / 60.f, R.InS, P.InS);
					}
				Check(WorstBack <= 8.f && WorstChanges <= 16.f && WorstMore <= 1.5f && Cov < Cov0 && WorstStep <= CS::GovLensCapCm,
					"three men circling him, " + std::to_string(Runs) + " minutes at 4 to 60 degrees a second: turned back " + Num(WorstBack) + " times a minute at most, " + Num(WorstChanges) + " changes of place, covered " + Num(Cov / Runs) + " s a minute (" + Num(Cov0 / Runs) + " with the lens left alone), the lens " + Num(Travel / Runs / 60.f) + " cm a second on average");
			}
			// a ring of five about him for a minute, each on his own way round
			const auto Ring = [](float T)
			{
				std::vector<CS::V3> Out;
				for (int K = 0; K < 5; ++K)
				{
					const double A = 1.2566 * K + 0.55 * std::sin(0.31 * T + K) + (K % 2 ? 0.35 : -0.3) * T * 0.6, R = 170.0 + 70.0 * std::sin(0.5 * T + 1.7 * K);
					Out.push_back({ R * std::cos(A), R * std::sin(A), 0.0 });
				}
				return Out;
			};
			const FFoeRun R0 = RunFoes(60.f, Ring, EView::Plain), R1 = RunFoes(60.f, Ring, EView::Free);
			Check(R1.CoverS <= R0.CoverS * 0.9f && R1.MaxStep <= CS::GovLensCapCm && R1.Changes <= 12, "five foes round him for a minute: covered " + Num(R1.CoverS) + " s (" + Num(R0.CoverS) + " with the lens left alone), " + std::to_string(R1.Changes)
				+ " changes of place, the lens " + Num(R1.Travel / 60.f) + " cm a second on average");
			// a fight on the phone, nobody locked on or locked on (bLock: LGCameraRig.cpp), by the foes' own rules (LGEnemy.cpp TickChase with lg.FoeAggro 2: every one of them
			// comes in at 3.1 to 5.4 m/s, stops 2.05 m from Arin, slides off a neighbour nearer than 100 degrees at up to 1.7 m/s, winds
			// up, strikes, rests) and the auto camera's (LGPhone.cpp AutoFrameTurn), Arin at the nearest one, thrown about by a dodge
			// every few seconds. Ten seeds of ten minutes: the whole of it is made up here, the numbers are the rule's, not the game's
			{
				struct FFight { double S = 0.0, Half = 0.0, HalfL = 0.0, CovS = 0.0, CovL = 0.0, Off = 0.0, Step = 0.0; int HalfN = 0, CovN = 0, Put = 0, Changes = 0, Back = 0; };
				enum class EDoes { Chase, Windup, Strike, Rest, Struck, Down, Dead };
				struct FMan { double X = 0.0, Y = 0.0, VX = 0.0, VY = 0.0, Left = 0.0, KX = 0.0, KY = 0.0; EDoes Does = EDoes::Chase; int Hits = 0; bool bPut = false; double Clear = 0.0; };
				auto Fight = [&](int Men, unsigned Seed, double Seconds, bool bRule, bool bLock)
				{
					// (a plain generator of its own: the same fight on every machine)
					unsigned long long Rnd = 88172645463325252ull + Seed * 2654435761ull;
					auto U = [&](double A, double B) { Rnd ^= Rnd << 13; Rnd ^= Rnd >> 7; Rnd ^= Rnd << 17; return A + (B - A) * static_cast<double>(Rnd >> 11) / 9007199254740992.0; };
					FFight Out;
					std::vector<FMan> M(static_cast<size_t>(Men));
					double AX = 0.0, AY = 0.0, Yaw = 0.0, Dodge = 0.0, DX = 0.0, DY = 0.0, NextDodge = 4.0, Swing = 0.0, Cov = 0.0, Half = 0.0;
					auto Come = [&](FMan& F) { const double A = U(0.0, 6.283), R = U(700.0, 1000.0); F = FMan(); F.X = AX + R * std::cos(A); F.Y = AY + R * std::sin(A); };
					for (FMan& F : M) Come(F);
					FMan* Locked = nullptr;
					CS::FSolid S;
					CS::FSolidAt Was;
					float FoeFor = 0.f, Ext = 0.f, Dir = 0.f;
					const double T = 1.0 / 30.0, Pi = 3.14159265358979;
					auto Up = [](const FMan& F) { return F.Does != EDoes::Dead && F.Does != EDoes::Down; };
					for (double Time = 0.0; Time < Seconds; Time += T)
					{
						FMan* Near = nullptr;
						double D0 = 1e9;
						for (FMan& F : M) if (const double D = std::hypot(F.X - AX, F.Y - AY); Up(F) && D < D0) { D0 = D; Near = &F; }
						double AVX = 0.0, AVY = 0.0;
						if (Dodge > 0.0) { Dodge -= T; AVX = DX; AVY = DY; }
						else if (Time > NextDodge) { const double A = U(0.0, 6.283); DX = 700.0 * std::cos(A); DY = 700.0 * std::sin(A); Dodge = 0.5; NextDodge = Time + U(2.5, 7.0); }
						else if (Near)
						{
							const double UX = (Near->X - AX) / D0, UY = (Near->Y - AY) / D0, V = D0 > 230.0 ? 450.0 : D0 > 140.0 ? 90.0 : 0.0;
							AVX = UX * V;
							AVY = UY * V;
							Swing -= D0 > 230.0 ? 0.0 : T;
							if (D0 <= 230.0 && Swing <= 0.0)
							{
								Swing = 0.55;
								if (U(0.0, 1.0) < 0.6)
								{
									if (++Near->Hits > 6) { Near->Does = EDoes::Dead; Near->Left = 2.2; }
									else if (U(0.0, 1.0) < 0.25) { Near->Does = EDoes::Down; Near->Left = 2.2; Near->KX = UX * 520.0; Near->KY = UY * 520.0; }
									else { Near->Does = EDoes::Struck; Near->Left = 0.45; Near->KX = UX * 180.0; Near->KY = UY * 180.0; }
								}
							}
						}
						AX += AVX * T;
						AY += AVY * T;
						for (FMan& F : M)
						{
							const double OX = F.X, OY = F.Y, D = std::max(1.0, std::hypot(AX - F.X, AY - F.Y)), UX = (AX - F.X) / D, UY = (AY - F.Y) / D;
							double WX = 0.0, WY = 0.0;
							F.Left -= T;
							const bool bDone = F.Left <= 0.0;
							if (F.Does == EDoes::Chase)
							{
								if (D > 205.0) { const double V = D < 450.0 ? 420.0 : D > 600.0 ? 540.0 : 310.0; WX = UX * V; WY = UY * V; }
								if (D < 450.0)
								{
									double Slide = 0.0;
									const double Mine = std::atan2(F.Y - AY, F.X - AX);
									for (const FMan& O : M)
									{
										if (&O == &F || O.Does == EDoes::Dead) continue;
										const double Da = std::remainder(std::atan2(O.Y - AY, O.X - AX) - Mine, 2.0 * Pi);
										if (std::fabs(Da) < 1.75) Slide -= (Da >= 0.0 ? 1.0 : -1.0) * (1.75 - std::fabs(Da)) * 140.0;
									}
									Slide = std::clamp(Slide, -170.0, 170.0);
									WX += UY * Slide;
									WY -= UX * Slide;
								}
								if (D <= 215.0 && bDone) { F.Does = EDoes::Windup; F.Left = U(0.45, 0.8); }
							}
							else if (F.Does == EDoes::Windup) { if (bDone) { F.Does = EDoes::Strike; F.Left = 0.25; } }
							else if (F.Does == EDoes::Strike) { if (D > 120.0) { WX = UX * 260.0; WY = UY * 260.0; } if (bDone) { F.Does = EDoes::Rest; F.Left = U(0.6, 1.2); } }
							else if (F.Does == EDoes::Dead) { if (bDone) { Come(F); continue; } }
							else
							{
								if (F.Does == EDoes::Struck || (F.Does == EDoes::Down && F.Left > 1.7)) { WX = F.KX; WY = F.KY; }
								if (bDone) { F.Does = EDoes::Chase; F.Left = U(0.0, 0.5); }
							}
							F.X += WX * T;
							F.Y += WY * T;
							for (const FMan& O : M)
								if (const double E = std::hypot(F.X - O.X, F.Y - O.Y); &O != &F && O.Does != EDoes::Dead && F.Does != EDoes::Dead && E < 80.0 && E > 0.1) { F.X += (F.X - O.X) / E * (80.0 - E) * 0.5; F.Y += (F.Y - O.Y) / E * (80.0 - E) * 0.5; }
							F.VX = (F.X - OX) / T;
							F.VY = (F.Y - OY) / T;
						}
						const double YawWas = Yaw, Off0 = Near ? CS::Wrap(static_cast<float>(std::atan2(Near->Y - AY, Near->X - AX) / CS::DegToRad - Yaw)) : 0.0;
						if (!Locked || Locked->Does == EDoes::Dead) Locked = Near;
						if (bLock && Locked) Yaw = CS::Wrap(static_cast<float>(Yaw + CS::Wrap(static_cast<float>(std::atan2(Locked->Y - AY, Locked->X - AX) / CS::DegToRad - Yaw)) * (1.0 - std::pow(0.5, T / 0.07))));
						else if (!bLock && std::fabs(Off0) > 35.0) Yaw = CS::Wrap(static_cast<float>(Yaw + (Off0 - (Off0 > 0.0 ? 35.0 : -35.0)) * (1.0 - std::pow(0.5, T / 0.5))));
						const double Rate = CS::Wrap(static_cast<float>(Yaw - YawWas)) / T;
						// (the fight's own arm, 235 back and 72 to the right, or the lock's, and a 20:9 phone's frame)
						const double Right = bLock ? 142.0 + 45.0 * std::clamp(3.2 - (Locked ? std::hypot(Locked->X - AX, Locked->Y - AY) : 320.0) / 100.0, 0.0, 1.2) : 72.0, Pt = bLock ? -8.0 : -6.0;
						const CS::V3 Pivot{ AX, AY, 145.0 }, Head{ AX, AY, 172.0 }, Chest{ AX, AY, 128.0 };
						const CS::FFoeView W0{ CS::Add(Pivot, CS::FromView({ bLock ? -355.0 : -235.0, Right, bLock ? 0.0 : 25.0 }, Pt, Yaw)), static_cast<float>(Pt), static_cast<float>(Yaw), 1.036f, 0.4663f };
						auto ViewAt = [&](const CS::FSolidAt& A) { CS::FFoeView W = W0; W.L = CS::SolidPlace(W0.L, Pivot, W.Pitch, W.Yaw, A); return W; };
						const float R0 = static_cast<float>(CS::Size(CS::Sub(W0.L, Pivot)));
						std::vector<CS::FFoe> F, All;
						for (FMan& O : M)
						{
							if (!Up(O)) { O.bPut = false; continue; }
							All.push_back(CS::FoeOf(O.X, O.Y, 0.0, 200.0, 0.0, 0.0));
							if (std::hypot(O.X - AX, O.Y - AY) < R0 + 150.0) F.push_back(CS::FoeOf(O.X, O.Y, 0.0, 200.0, O.VX - AVX, O.VY - AVY, Rate, O.X - AX, O.Y - AY));
							// (how many living men the older rule would put away)
							const double SX = AX - W0.L.X, SY = AY - W0.L.Y, K = std::clamp(((O.X - W0.L.X) * SX + (O.Y - W0.L.Y) * SY) / (SX * SX + SY * SY), 0.0, 1.0);
							const bool bPuts = std::hypot(O.X - W0.L.X, O.Y - W0.L.Y) < 160.0 || (K > 0.02 && K < 0.85 && std::hypot(W0.L.X + SX * K - O.X, W0.L.Y + SY * K - O.Y) < 90.0);
							O.Clear = bPuts ? 0.0 : O.Clear + T;
							if (bPuts && !O.bPut) { O.bPut = true; ++Out.Put; }
							else if (O.bPut && O.Clear >= 0.25) O.bPut = false;
						}
						const CS::FSolidAt NowWas = S.Now;
						if (bRule)
						{
							const CS::TFoes<std::vector<CS::FFoe>> About(F, Pivot, Head, Chest);
							const CS::V3 LNow = ViewAt(S.Now).L;
							auto Clear = [&](const CS::FSolidAt& A, float Room) { return Room < CS::SolidRoomCm ? FoeFor < CS::SolidCoverS : About.Clear(LNow, ViewAt(A), Room, S.bLess); };
							const bool bCov = About.Over(W0, S.bOn), bAt = About.Fills(W0, S.bOn);
							S.Side = About.Side(ViewAt(S.Now));
							CS::SolidStep(S, bCov, bAt, !bCov && !bAt && !About.Lines(About.Now, W0.L, CS::SolidRoomCm), R0, 1.f - CS::SolidMinCm / R0, false, static_cast<float>(T), Clear, !F.empty(), static_cast<float>(std::fabs(Rate)), false, bLock ? CS::EMay::Lock : CS::EMay::Small, !bCov && About.Over(W0, true));
							FoeFor = S.bOn && !CS::SolidHome(S.Want) ? About.Spent(FoeFor, ViewAt(S.Want), static_cast<float>(T)) : 0.f;
						}
						const CS::FFoeView W = ViewAt(S.Now);
						// (the stage's own step: this frame's view at the place it had and at the one it has)
						Out.Step = std::max(Out.Step, CS::Size(CS::Sub(W.L, ViewAt(NowWas).L)));
						Out.S += T;
						Out.Off += CS::SolidHome(S.Now) ? 0.0 : T;
						if (!CS::SolidSame(S.Want, Was)) { ++Out.Changes; Was = S.Want; }
						if (std::fabs(S.Now.Yaw - Ext) > 5.f && (S.Now.Yaw - Ext) * Dir <= 0.f) { Out.Back += Dir != 0.f ? 1 : 0; Dir = S.Now.Yaw > Ext ? 1.f : -1.f; }
						if ((S.Now.Yaw - Ext) * Dir > 0.f) Ext = S.Now.Yaw;
						const bool bHalf = CS::FoesFill(All, W) >= 0.5f, bHid = CS::FoesOver(All, W.L, Head, Chest);
						Out.HalfN += bHalf && Half <= 0.5 && Half + T > 0.5 ? 1 : 0;
						Half = bHalf ? Half + T : 0.0;
						Out.CovN += bHid && Cov <= 1.0 && Cov + T > 1.0 ? 1 : 0;
						Cov = bHid ? Cov + T : 0.0;
						Out.Half += bHalf ? T : 0.0;
						Out.CovS += bHid ? T : 0.0;
						Out.HalfL = std::max(Out.HalfL, Half);
						Out.CovL = std::max(Out.CovL, Cov);
					}
					return Out;
				};
				for (const bool bLock : { false, true })
				for (const int Men : { 2, 3, 4 })
				{
					FFight P, R;
					auto Sum = [](FFight& A, const FFight& B) { A.S += B.S; A.Half += B.Half; A.CovS += B.CovS; A.Off += B.Off; A.HalfN += B.HalfN; A.CovN += B.CovN; A.Put += B.Put; A.Changes += B.Changes; A.Back += B.Back; A.HalfL = std::max(A.HalfL, B.HalfL); A.CovL = std::max(A.CovL, B.CovL); A.Step = std::max(A.Step, B.Step); };
					for (unsigned Seed = 1; Seed <= 10; ++Seed) { Sum(P, Fight(Men, Seed, 600.0, false, bLock)); Sum(R, Fight(Men, Seed, 600.0, true, bLock)); }
					const double Mins = R.S / 60.0;
					auto N = [&](double V) { return Num(static_cast<float>(V)); };
					const std::string Said = std::string(bLock ? "locked on, " : "") + std::to_string(Men) + " men by their own rules, " + N(Mins) + " minutes: half the picture for more than half a second " + std::to_string(R.HalfN) + " times (" + std::to_string(P.HalfN) + " with the lens left alone), " + N(R.HalfL) + " s the longest (" + N(P.HalfL)
						+ "); Arin covered " + N(100.0 * R.CovS / R.S) + " % (" + N(100.0 * P.CovS / P.S) + "), for more than a second " + std::to_string(R.CovN) + " times (" + std::to_string(P.CovN) + "), " + N(R.CovL) + " s the longest (" + N(P.CovL) + "); the lens moves " + N(R.Changes / Mins) + " times a minute, turns back " + N(R.Back / Mins)
						+ ", off the plain view " + N(100.0 * R.Off / R.S) + " % of the time, " + N(R.Step) + " cm a frame at most; the older rule would put away " + N(P.Put / Mins) + " living men a minute";
					if (std::getenv("LGFOES")) std::printf("  %s\n", Said.c_str());
					// (locked on, the lens stands 4 m off, and what a man takes is Arin; not locked on, 2.5 m, and he takes the picture)
					Check((bLock ? R.HalfN == 0 && R.CovN <= 0.7 * P.CovN && R.CovL < P.CovL : R.HalfN <= 1 && P.HalfN >= 5 && R.HalfL < 1.0) && R.CovS < P.CovS && R.Changes / Mins <= 3.0 && R.Back / Mins <= 2.0 && R.Step <= CS::GovLensCapCm + 1e-3, Said);
				}
			}
			// locked on: whatever they do, the view stays the lock's
			{
				const auto Behind = [](float) { return std::vector<CS::V3>{ { -300.0, 175.0, 0.0 } }; };
				const FFoeRun A = RunFoes(60.f, Ring, EView::Locked, 30.f, 150.0, 295.0), B = RunFoes(6.f, Near, EView::Locked, 30.f, 150.0, 295.0), C = RunFoes(6.f, Behind, EView::Locked, 30.f, 150.0, 295.0);
				const float Yaw = std::max({ A.MaxYaw, B.MaxYaw, C.MaxYaw });
				Check(Yaw <= CS::FoeLockDeg + 0.01f && A.MaxUp == 0.f && B.MaxUp == 0.f && C.MaxUp == 0.f && std::max({ A.MaxIn, B.MaxIn, C.MaxIn }) <= CS::FoeStepIn && A.MaxStep <= CS::GovLensCapCm, "locked on, foes about him: turned by " + Num(Yaw) + " degrees at most, never raised, in by " + Num(A.MaxIn) + " at most");
				Check(!C.bAtEnd && C.LongestIn < 0.5f && C.Changes == 1, "one who stands in the lens: 40 parts in a hundred of the picture for " + Num(C.LongestIn) + " s (" + Num(C.MaxYaw) + " degrees, in " + Num(C.MaxIn) + ")");
				// one who takes his stand on the line from Arin to the lens (what the made-up fights showed: covered for up to six seconds)
				const auto Stands = [](float) { return std::vector<CS::V3>{ { -205.0 * 0.8914, 205.0 * 0.4532, 0.0 } }; };
				const FFoeRun S0 = RunFoes(6.f, Stands, EView::Plain, 30.f, 150.0, 295.0), S1 = RunFoes(6.f, Stands, EView::Locked, 30.f, 150.0, 295.0);
				Check(S0.LongestS > 5.9f && S1.LongestS < 1.5f && S1.Changes == 1 && S1.MaxStep <= CS::GovLensCapCm, "one who takes his stand on the line from Arin to the lens: Arin seen again after " + Num(S1.LongestS) + " s (" + Num(S1.MaxYaw) + " degrees), covered for all " + Num(S0.LongestS) + " s with the lens left alone");
				// (a turn taken for a foe before the lock: home at once, eased)
				CS::FSolid S;
				S.Now = S.Want = CS::FSolidAt{ 20.f, 0.f, 0.f };
				S.bOn = true;
				S.CoverFor = CS::FoeLockCoverS;
				float Most = 0.f;
				for (int I = 0; I < 60; ++I) Most = std::max(Most, CS::SolidStep(S, true, false, false, 300.f, 0.5f, false, Dt, [](const CS::FSolidAt&, float) { return false; }, true, 0.f, false, CS::EMay::Lock));
				Check(S.Now.Yaw == CS::FoeLockDeg && Most <= CS::GovLensCapCm, "locking on while the lens stands further round a foe than a lock-on lets it: it comes back to what that lets it, eased, the foe still there");
				// the clock: a man who looks like passing stops it, a clear view turns it back
				CS::FSolid K;
				for (int I = 0; I < 6; ++I) CS::SolidClock(K, true, false, false, Dt, CS::FoeInS, CS::FoeHomeS, CS::FoeLockCoverS);
				const float Was = K.CoverFor;
				for (int I = 0; I < 30; ++I) CS::SolidClock(K, false, false, false, Dt, CS::FoeInS, CS::FoeHomeS, CS::FoeLockCoverS, true);
				const float Stood = K.CoverFor;
				CS::SolidClock(K, false, false, false, Dt, CS::FoeInS, CS::FoeHomeS, CS::FoeLockCoverS);
				Check(Was > 0.f && Stood == Was && K.CoverFor < Was && !K.bOn, "a man who looks like passing stops the clock, he does not turn it back; a clear view does");
			}
		}
		// a wall's edge on the way (SolidShare): no step as it leaves home, before the wall within the governor's cap a frame
		{
			for (float Hz : { 30.f, 60.f })
			{
				const float Tick = 1.f / Hz, Line = 320.f, Cap = CS::SolidShareCmS * Tick;
				const std::string At = " at " + std::to_string(static_cast<int>(Hz)) + " frames a second";
				// (the bell and the lane: the plain view's own line meets the same thing 47 cm short of its lens; the old rule cut there)
				float Worst = 0.f;
				for (float Free : { 0.1f, 0.35f, 0.6f, 0.85f, 0.99f }) Worst = std::max(Worst, 1.f - CS::SolidShare(1.f, Free, Free, Line, Tick));
				Check(Worst < 1e-6f && Line - CS::Reach(-1.f, 0.85f * Line, Tick) > 47.f, "what the plain view's own line meets takes nothing (the old rule: 48 cm in one frame)" + At);
				// (the place is further in along the same line than the thing: more of its shorter line is free)
				Check(CS::SolidShare(1.f, 0.8f / 0.88f, 0.8f, 0.88f * Line, Tick) == 1.f, "a place nearer on the same line takes nothing either" + At);
				// a wall's edge for half a second, the plain view clear
				float S = 1.f, Step = 0.f, Low = 1.f;
				int32_t In = -1, Home = -1;
				for (int K = 0; K < static_cast<int>(3.f * Hz); ++K)
				{
					const float Want = K < static_cast<int>(1.5f * Hz) ? 0.7f : 1.f, N = CS::SolidShare(S, Want, 1.f, Line, Tick);
					Step = std::max(Step, std::fabs(N - S) * Line);
					S = N;
					Low = std::min(Low, S);
					if (In < 0 && S <= 0.7f + 1e-4f) In = K;
					if (Home < 0 && K >= static_cast<int>(1.5f * Hz) && S >= 1.f) Home = K - static_cast<int>(1.5f * Hz);
				}
				Check(Step <= Cap + 1e-3f && Cap <= CS::GovLensCapCm + 1e-3f && Low >= 0.7f - 1e-4f && In > 0 && Home > 0 && S == 1.f,
					"96 cm short of its lens for a wall's edge: at most " + Num(Step) + " cm a frame, there in " + Num(In / Hz) + " s, all of it back in " + Num(Home / Hz) + " s" + At);
			}
			// a wall within the governor's 12 cm of a lens off the plain view: the least of the way to the rules' lens that clears it
			{
				// (the tour: the governed lens 5 cm into those 12 cm, the rules' lens 44 cm away)
				int Asked = 0;
				const float Way = CS::GovLeast([&](float Share) { ++Asked; return Share * 44.f > 5.f; });
				Check(Way * 44.f <= 11.f + 1e-3f && Way * 44.f > 5.f && Asked == 1, "a wall that 5 cm clear costs " + Num(Way * 44.f) + " cm, not the 44 to the rules' lens");
				Asked = 0;
				Check(CS::GovLeast([&](float) { ++Asked; return false; }) == 1.f && Asked == CS::GovLeastSteps - 1, "nothing clear on the way: the rules' lens whole, as ever");
			}
			Check(CS::SolidShare(0.36f, 0.f, 1.f, 100.f, 1.f) == CS::SolidShareMin && CS::SolidShare(1.f, 0.f, 0.f, 0.f, 0.f) <= 1.f && CS::SolidShare(0.5f, 1.f, 1.f, 300.f, 0.f) == 0.5f, "never under " + Num(CS::SolidShareMin) + " of the line, and nothing moves in no time");
		}
		// the wiring
		{
			const std::string Src = Root + "/LastGod/Source/LastGod/";
			const std::string G = ReadFile(Src + "Private/LGCameraGuard.cpp"), GH = ReadFile(Src + "Public/LGCameraGuard.h"), M = ReadFile(Src + "Private/LGCameraManager.cpp"), Rig = ReadFile(Src + "Private/LGCameraRig.cpp");
			Check(Has(G, "TEXT(\"lg.CamSolid\"), 1,") && Has(G, "TEXT(\"devCamSolid=\"), V)) CVarCamSolid->Set(V, ECVF_SetByCommandline);") && Has(G, "return SeeOn() && CVarCamSolid.GetValueOnGameThread() != 0;"),
				"lg.CamSolid, on by default; -devCamSolid=0 plays camera6's hides");
			// after every rule of the play view and the spoken line's framing; before the band's clamp, the Drumback's framing and the wall rules
			const std::string Mod = Body(G, "bool ULGCameraGuard::ModifyCamera(");
			const size_t Talk = Mod.find("if (TalkFrame(Arin, D, Dt, InOutPOV)"), Stage = Mod.find("SolidLens(Arin, Dt, InOutPOV);"), Drum = Mod.find("Mount->FrameFight(InOutPOV);"), Fade = Mod.find("FadeNearLens(W, Arin, InOutPOV, Dt);"), Brand = Mod.find("BrandLens(Arin, Dt, InOutPOV);");
			// (the Drumback's own lens: set here after the stage, or by the manager after every rule, the guard standing aside and the
			// stage forgotten while that lens owns the view)
			const size_t Own = Mod.find("Mount->OwnsLens()"), OwnEnd = Own == std::string::npos ? Own : Mod.find("return false;", Own);
			const bool bDrumHere = Drum != std::string::npos && Stage < Drum && Drum < Fade;
			const bool bDrumAfter = Drum == std::string::npos && Own != std::string::npos && OwnEnd != std::string::npos && OwnEnd < Stage && Has(Mod.substr(Own, OwnEnd - Own), "ClearPlay();") && Has(M, "Mount->FrameFight(POV);");
			Check(Count(G, "SolidLens(Arin, Dt, InOutPOV);") == 1 && Talk != std::string::npos && Stage != std::string::npos && Fade != std::string::npos && Brand != std::string::npos && Brand < Talk && Talk < Stage && Stage < Fade && (bDrumHere || bDrumAfter),
				"the stage runs once a frame, last of the play view's own rules, before the Drumback's framing");
			const size_t Gate = Mod.rfind("if (PCM->GetViewTarget() == Arin && !Arin->IsCinematic())", Stage);
			Check(Gate != std::string::npos && Stage - Gate < 900, "in play only: never on a scene's shot");
			const std::string L = Body(G, "void ULGCameraGuard::SolidLens("), Clear = Body(G, "void ULGCameraGuard::ClearPlay(");
			Check(Has(L, "if (!LGUE3::SolidOn() || !Arm || !bGovBase || !LGUE3::BodyPoints(Arin, Head, Chest, Height))") && Has(Clear, "SolidWay = LGCore::CamSteady::FSolid();") && Has(Clear, "SolidReach = 1.f;") && Has(Clear, "bSolidFrame = false;"),
				"a respawn, a scene or the switch clears it: nothing is carried into the next view");
			Check(Has(L, "TalkBlend > 0.f || SincePlay < 0.25f || Arin->IsFallDying() || LGDrakeYard::Lens(W, Arin->GetActorLocation(), DrakeMin, DrakeMax, DrakeLens)") && Has(L, "if (bAside) { SolidWay.bOn = false; SolidWay.CoverFor = SolidWay.InFor = 0.f; }"),
				"it stands down, eased home, under a spoken line, a scene's hand-off, a fall and the drake's own lens");
			Check(Has(L, "LGUE3::SweepLens(W, Hit, Pivot, L, ECC_Camera, Room < CS::SolidRoomCm ? CS::SolidWallKeepCm : CS::SolidWallCm, Q)") && Has(Body(G, "bool ULGCameraGuard::Govern("), "LGUE3::SweepLens(W, Hit, Root, L, Probe, 12.f, Q)")
				&& CS::SolidWallKeepCm > 12.f && CS::SolidWallCm > CS::SolidWallKeepCm + 2.f && CS::SolidWallCm < 20.f && Has(ReadFile(Root + "/LastGod/Source/LastGod/Private/LGCharacter.cpp"), "SpringArm->ProbeSize = 20.f;"),
				"the place it goes to stands " + Num(CS::SolidWallCm) + " cm off a wall and is held to " + Num(CS::SolidWallKeepCm) + ", past the governor's 12 cm");
			Check(Has(L, "if (!SolidWay.bOn && SolidWay.CoverFor <= 0.f && SolidWay.InFor <= 0.f && CS::SolidHome(SolidWay.Now) && SolidReach >= 1.f && ++SolidSkip % CS::SolidCalmFrames) return;") && Has(L, "SolidPlainYaw = Y0;") && Has(Clear, "SolidPlainYaw = 1000.f;")
				&& L.find("SolidPlainYaw = Y0;") < L.find("++SolidSkip"), "a calm frame costs nothing, and the plain view's turn is still followed on it");
			Check(Has(L, "CS::SolidStep(SolidWay, bCovered, bAgainst, bRoom, R0, MaxIn, bOwnView, Dt, PlaceOk, Bodies.Num() > 0, TurnDegS, !Arin->IsFreeLooking() && CS::RecenterNow(Arin->GetVelocity().Size2D()), SolidMay, bFoePasses);") && Has(L, "CS::SolidPlace(V3Of(L0), V3Of(Pivot), P, Y, SolidWay.Now)") && Has(L, "LensInWall(W, L, Arin) || LensInside(W, L, { Arin })")
				&& Has(L, "ULGCameraRig::ClampPlayPitch(P, false)"),
				"it goes only to a place clear of walls and inside the pitch band");
			Check(Has(L, "SolidReach = CS::SolidShare(SolidReach, Share, Share < 1.f ? Free(L0, R0) : 1.f, Full, Dt);") && Has(L, "L = Pivot + Off * SolidReach;") && Has(L, "if (CS::SolidHome(SolidWay.Now) && SolidReach >= 1.f) { SolidFoeFor = 0.f; return; }"),
				"it comes in before a wall on the way, against what the plain view's own line meets, and is home only once that is let out");
			{
				// (only off the plain view, only for a lens near a wall and not in or behind it: every other emergency is the governor's as it was)
				const std::string Gov = Body(G, "bool ULGCameraGuard::Govern(");
				const size_t Least = Gov.find("if (bEmergency && bSolidFrame && !In(GL) && !Behind(GL))"), Whole = Gov.find("CS::GovLensNow(Next, WantOff);");
				Check(Least != std::string::npos && Whole != std::string::npos && Least < Whole && Count(Gov, "CS::GovLeast(") == 1 && Has(Gov, "return !Graze(L) && !In(L) && !Behind(L); });") && Has(Gov, "if (Way < 1.f)"),
					"by a wall the stage's lens gives way by the least that clears it, before the governor's own emergency");
			}
			Check(!Has(L, "SetHiddenInGame") && !Has(L, "SetVisibility") && !Has(L, "SetActorHiddenInGame"), "the stage hides nothing");
			// the hides: nothing solid in play while the switch is on
			const std::string See = Body(G, "void ULGCameraGuard::HideSeeThrough("), Props = Body(G, "void ULGCameraGuard::HideProps("), Near = Body(G, "void ULGCameraGuard::FadeNearLens(");
			const size_t Soft = See.find("lens inside (soft)"), Stop = See.find("if (LGUE3::SolidOn()) continue;"), Cover = See.find("cover%s");
			Check(Soft != std::string::npos && Stop != std::string::npos && Cover != std::string::npos && Soft < Stop && Stop < Cover && Count(See, "SetHiddenInGame(true)") == 2,
				"HideSeeThrough: a soft thing the lens is inside of may go; the cover hide is behind the switch");
			Check(Has(Props, "const bool bHides = !LGUE3::SolidOn();") && Has(Props, "for (int32 K = 0; K < 3 && bHides; ++K)") && Count(Props, "SetHiddenInGame(true)") == 1, "HideProps: hides nothing while the switch is on");
			Check(Has(Near, "if (LGUE3::SolidOn() && NearHidden.Num() == 0) return;") && Has(Near, "if (bHides) W->SweepMultiByObjectType(") && Count(Near, "SetHiddenInGame(true)") == 1, "FadeNearLens: hides nothing while the switch is on, and shows what it had hidden");
			// (a fire of the level's own stays, whatever lit it: placed in the map, a cairn's flame, a yard's fire pit)
			{
				const std::string Fx = Body(G, "void ULGCameraGuard::HideVfx(");
				const size_t Level = Fx.find("if (LGUE3::SolidOn() && O && (O->IsA<ALGCheckpoint>() || O->IsA<AStaticMeshActor>())) continue;"), Goes = Fx.find("Comps[I]->SetHiddenInGame(true);");
				Check(Has(Fx, "if (O && O->IsA<ANiagaraActor>()) continue;") && Level != std::string::npos && Goes != std::string::npos && Level < Goes && Count(Fx, "SetHiddenInGame(true)") == 1,
					"HideVfx: a cairn's flame and a yard's fire pit stay lit as the view passes them");
			}
			// (every other hide in the guard is a scene's (CineHidden), a fight effect's (HideVfx) or the lights' own: a new one has to be looked at here)
			Check(Count(G, "SetHiddenInGame(true)") == 9, "the guard's hides are the nine known ones: " + std::to_string(Count(G, "SetHiddenInGame(true)")));
			Check(Count(Rig, "SetHiddenInGame(true)") == 1 && Has(Rig, "CamRig hide foe"), "the rig hides foes only, and logs each");
			const std::string Occ = Body(Rig, "void ULGCameraRig::UpdateOcclusion(");
			const size_t Stay = Occ.find("if (bStay)"), Old = Occ.find("bool bOcclude = FVector::Dist2D(Lens, At) < R + 70.f");
			Check(Has(Occ, "const bool bStay = LGUE3::FoesOn() && !bCine;") && Has(Occ, "if (E->IsDead() && E->GetMesh() && E->GetMesh()->Bounds.GetBox().ExpandBy(10.f).IsInsideOrOn(Lens) && LGCore::CamSteady::FoeAway(true, LGUE3::BodyCm(E, Lens))) Now.Add(E);") && Stay != std::string::npos && Old != std::string::npos && Stay < Old
				&& Occ.substr(Stay, Old - Stay).find("Now.Add(E);") == Occ.substr(Stay, Old - Stay).rfind("Now.Add(E);") && Has(Occ.substr(Stay, Old - Stay), "continue;"),
				"lg.CamFoes: in play a dead foe alone is put away, the lens inside his body; a scene's shot and the switch at 0 keep F01's rule");
			Check(Has(G, "TEXT(\"lg.CamFoes\"),") && Has(G, "TEXT(\"devCamFoes=\"), V)) CVarCamFoes->Set(V, ECVF_SetByCommandline);") && Has(G, "return SolidOn() && CVarCamFoes.GetValueOnGameThread() != 0;"), "lg.CamFoes, on its own switch, only with lg.CamSolid");
			Check(Has(G, "CVarCamFoes(TEXT(\"lg.CamFoes\"), 1,"), "lg.CamFoes is on");
			Check(Has(L, "const bool bFoeOver = !bOwnView && Men.Over(View0, SolidWay.bOn), bFoeAt = Men.Fills(View0, SolidWay.bOn), bFoePasses = !bFoeOver && !bOwnView && Men.Over(View0, true);") && Has(L, "bOwnView ? CS::FoesFill(Men.Soon, ViewAt(At)) >= CS::FoeFillRoom : !Men.Clear(LensNow, ViewAt(At), Room, SolidMay == CS::EMay::Any || SolidWay.bLess)) return false;")
				&& Has(L, "SolidFoeFor = SolidWay.bOn && !CS::SolidHome(SolidWay.Want) ? Men.Spent(SolidFoeFor, ViewAt(SolidWay.Want), Dt) : 0.f;") && Has(L, "TanH / FMath::Max(0.1f, Aspect()) };") && Has(Clear, "SolidFoeFor = 0.f;") && Has(Clear, "SolidMay = LGCore::CamSteady::EMay::Any;"),
				"the stage goes round a foe by the rules above, and forgets him with the view");
			// a burned stone stood between the lens and Veyr for 3.5 s: a boss is owed to the picture as Arin is
			Check(LGCore::CamSteady::SolidOwesBoss(600.f, 10.f, 45.f) && !LGCore::CamSteady::SolidOwesBoss(2500.f, 10.f, 45.f) && !LGCore::CamSteady::SolidOwesBoss(600.f, 44.f, 45.f), "a boss near enough to fight and in the picture is owed to it; one far off or at its edge is not");
			Check(Has(L, "const bool bThing = bArinOver || bBossHid") && Has(L, "if (!bArinOver && BossOver(L,") && Has(L, "&& !BossOver(L0, CS::SolidKeepCm)"), "what stands over the boss is gone round, to a place that shows him too, and the way home waits until he is free");
			Check(Has(L, "!bAside && !bOwnShot && !bOwnView && SolidBoss(Arin, POV, BossHead, BossChest)"), "never against his own hand, nor in a shot of its own");
			Check(Has(L, "if (bThing || bInThing) SolidMay = CS::EMay::Any;") && Has(L, "const CS::EMay FoeMay = Arin->GetLockTarget() ? CS::EMay::Lock : CS::EMay::Small;") && Has(L, "SolidMay, bFoePasses);"), "a solid thing in the way as well: the solid thing's places; locked on, for a foe fewer; one who looks like passing stops the clock");
			Check(Has(L, "const bool bOwnShot = (Fin && Fin->InFinisher()) || Arin->IsFinisherScene() || (Arin->GetCameraRig() && Arin->GetCameraRig()->HasOwnShot());") && Has(L, "if (!bAside && !bOwnShot && LGUE3::FoesOn()) FoeBodies(Arin, Pivot, R0 + 150.f, RateDegS, Bodies);")
				&& Has(ReadFile(Root + "/LastGod/Source/LastGod/Public/LGCameraRig.h"), "bool HasOwnShot() const { return PranamMix > 0.01f || SpinMix > 0.05f || CloseMix > 0.01f || WideMix > 0.01f || DeathPull > 0.01f; }"),
				"a finisher, the cyclone, the pranam and his death keep their own framing: nothing done for a foe there");
			const std::string Tag = Body(G, "void ULGCameraGuard::TagSeeThrough(");
			Check(Has(Tag, "SolidProps.Reset();") && Has(Tag, "if (bThing) SolidProps.Add(C);") && Has(Tag, "const bool bThing = CS::SolidThing(MeshName,"), "the obstacles the arm passes are kept once a level");
			Check(Has(M, "Flag(G && G->IsRoundSolid(), TEXT('O'));") && Has(M, "if (G) G->SolidCensus(Arin, POV.Location, Sc, bSi, Sh);") && Has(GH, "bool IsRoundSolid() const { return bSolidFrame; }"), "the probe marks O and counts what is covered and hidden, from the final view");
		}
	}

	std::printf("cam steady tests: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed == 0 ? 0 : 1;
}
