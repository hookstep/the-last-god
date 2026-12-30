// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Mahadev's open court, the rules (LGCore/LGShiva.h). Every number is in its Plan.
#include "LGCore/LGShiva.h"
#include "LGCore/LGRuleWord.h"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <initializer_list>
#include <string>

namespace LGCore
{
	namespace Shiva
	{
		namespace
		{
			constexpr double Pi = 3.14159265358979323846;
			float Clamp01(float V) { return V < 0.f ? 0.f : V > 1.f ? 1.f : V; }
			double Lerp(double A, double B, double U) { return A + (B - A) * U; }
			FPoint LerpP(const FPoint& A, const FPoint& B, double U) { return { Lerp(A.X, B.X, U), Lerp(A.Z, B.Z, U), Lerp(A.Y, B.Y, U) }; }
			float Smooth(float U) { U = Clamp01(U); return U * U * (3.f - 2.f * U); }
		}

		const char* EventName(EEvent E)
		{
			switch (E)
			{
			case EEvent::Entered: return "shiva_court_entered";
			case EEvent::BowBegun: return "shiva_bow";
			case EEvent::BladesLaid: return "shiva_blades_laid";
			case EEvent::RowLit: return "shiva_row_lit";
			case EEvent::CraneBegun: return "shiva_crane";
			case EEvent::Skipped: return "shiva_skipped";
			case EEvent::BladesTaken: return "shiva_blades_taken";
			case EEvent::Done: return "shiva_done";
			default: return "none";
			}
		}

		bool InCourt(double X, double Z)
		{
			return Plan::Court.Has(X, Z);
		}

		bool OnTheWay(double X, double Z)
		{
			const double F = Plan::FOf(Z);
			const bool bLane = X >= Plan::LaneX0 && X <= Plan::LaneX1 && F >= Plan::WalkNorthF && F <= Plan::ForecourtF1;
			const bool bFore = X >= Plan::ForecourtX0 && X <= Plan::LaneX1 && F >= Plan::ForecourtF0 && F <= Plan::ForecourtF1;
			return bLane || bFore;
		}

		void FDarshan::Push(EEvent E)
		{
			if (Count >= Capacity) { First = (First + 1) % Capacity; --Count; }
			Q[(First + Count) % Capacity] = E;
			++Count;
		}

		bool FDarshan::Pop(EEvent& Out)
		{
			if (Count == 0) return false;
			Out = Q[First];
			First = (First + 1) % Capacity;
			--Count;
			return true;
		}

		void FStickTurn::Cut(double ToYawDeg, double StickX, double StickY)
		{
			bWait = true;
			YawDeg = ToYawDeg;
			HeldX = StickX;
			HeldY = StickY;
		}

		bool FStickTurn::Step(double StickX, double StickY)
		{
			if (!bWait) return false;
			const double Held = std::hypot(HeldX, HeldY), Now = std::hypot(StickX, StickY);
			if (Held > Plan::StickIdle && Now > Plan::StickIdle && (HeldX * StickX + HeldY * StickY) / (Held * Now) > std::cos(Plan::StickTurnDeg * Pi / 180.0)) return false;
			bWait = false;
			return true;
		}

		double HeadingDeg(const FLens& L)
		{
			return std::atan2(L.Aim.X - L.At.X, Plan::FOf(L.Aim.Z) - Plan::FOf(L.At.Z)) * 180.0 / Pi;
		}

		double LineEnd(int Letters, double Aspect, bool bTouch)
		{
			// (a letter is 0.613 units wide for each point of its size: measured in the captures at 17 point)
			return ((bTouch ? 110.0 : 48.0) + 0.613 * (bTouch ? 21.0 : 17.0) * Letters + 12.0) / (1080.0 * Aspect);
		}

		bool FDarshan::Offered(const FWorld& W) const
		{
			if (Act != EAct::Walk || !W.bOpen || W.bHeld || W.NearestFoeM < Plan::NoFoeWithinM) return false;
			const double Dx = W.X - Plan::BowAt.X, Dz = W.Z - Plan::BowAt.Z;
			return Dx * Dx + Dz * Dz <= Plan::BowReachM * Plan::BowReachM;
		}

		void FDarshan::Hold(bool bDown)
		{
			if (OnCrane()) { bSkipDown = bDown; if (!bDown) SkipT = 0.f; return; }
			bHolding = bDown && Act == EAct::Walk;
			if (!bHolding) HoldT = 0.f;
		}

		void FDarshan::Step(float Dt, const FWorld& W)
		{
			if (Dt < 0.f) Dt = 0.f;
			if (!bEntered && W.bOpen && InCourt(W.X, W.Z)) { bEntered = true; LineT = 0.f; Push(EEvent::Entered); }
			if (LineT >= 0.f)
			{
				const float Was = LineT;
				LineT += Dt;
				if (Was < Line::At && LineT >= Line::At && Act == EAct::Walk) bLineDue = true;
			}
			// (one lens at a time: the gate's before the forecourt's; off the gate's to the east the forecourt's has him at once)
			const bool bWasFore = bFore || bAxis;
			bAxis = Act == EAct::Walk ? W.bOpen && GateLensTakes(W.X, W.Z, bAxis) : Act == EAct::Leave || (Act == EAct::Stay && GateLensTakesOut(W.X, W.Z, W.YawDeg, bAxis));
			bFore = Act == EAct::Walk && !bAxis && W.bOpen && OnTheWay(W.X, W.Z) && Plan::FOf(W.Z) >= (bWasFore ? Plan::ForeOutF : Plan::ForeInF);
			switch (Act)
			{
			case EAct::Walk:
				if (bHolding && Offered(W))
				{
					HoldT += Dt;
					if (HoldT >= Plan::HoldSeconds) { bHolding = false; HoldT = 0.f; Act = EAct::Laying; T = 0.f; RowsLit = 0; Push(EEvent::BowBegun); }
				}
				else if (bHolding && !Offered(W)) { bHolding = false; HoldT = 0.f; }
				return;
			case EAct::Laying:
			{
				const float Was = T;
				T += Dt;
				if (Was < Plan::PropsAt && T >= Plan::PropsAt) Push(EEvent::BladesLaid);
				if (T >= Plan::LaySeconds) { Act = EAct::Bow; T = 0.f; }
				return;
			}
			case EAct::Bow:
			case EAct::Crane:
			case EAct::Face:
			case EAct::Beside:
				if (bSkipDown) SkipT += Dt;
				if (SkipT >= Plan::HoldToSkip) { bSkipDown = false; SkipT = 0.f; Push(EEvent::Skipped); Stand(); return; }
				T += Dt;
				while (Act == EAct::Bow && RowsLit < Plan::Rows && Warm() >= Plan::RowAt(RowsLit)) { ++RowsLit; Push(EEvent::RowLit); }
				if (Act == EAct::Bow && T >= Plan::BowSeconds) { Act = EAct::Crane; T = 0.f; Push(EEvent::CraneBegun); }
				else if (Act == EAct::Crane && T >= Plan::CraneSeconds) { Act = EAct::Face; T = 0.f; }
				else if (Act == EAct::Face && T >= Plan::FaceSeconds) { Act = EAct::Beside; T = 0.f; }
				else if (Act == EAct::Beside && T >= Plan::BesideSeconds) { Act = EAct::Rise; T = 0.f; }
				return;
			case EAct::Rise:
				T += Dt;
				if (T >= Plan::RiseSeconds) Stand();
				return;
			case EAct::Stay:
				T += Dt;
				// (its one opening is the gate; were he set down anywhere else, the way goes on all the same)
				if (!InCourt(W.X, W.Z)) { Act = EAct::Leave; T = 0.f; bAxis = bDone = true; Push(EEvent::Done); }
				return;
			case EAct::Leave:
				// (its own end too: were the chapter never to go on, the gate's lens does not keep him for good)
				T += Dt;
				if (T >= Plan::EndFadeSeconds + Plan::EndHoldSeconds + 1.f) LetGo();
				return;
			case EAct::Done:
				bAxis = false;
				return;
			}
		}

		// on his feet, his blades his again, the lit court his to walk in
		void FDarshan::Stand()
		{
			Act = EAct::Stay;
			T = 0.f;
			bBowed = true;
			bAxis = false;
			Push(EEvent::BladesTaken);
		}

		float FDarshan::KneelLeft() const
		{
			return Act == EAct::Rise ? 1.f - Smooth((T - Plan::StandAt) / Plan::StandSeconds) : -1.f;
		}

		float FDarshan::Warm() const
		{
			switch (Act)
			{
			case EAct::Bow: return Smooth(T / Plan::WarmSeconds);
			case EAct::Crane: return Smooth((Plan::BowSeconds + T) / Plan::WarmSeconds);
			case EAct::Walk: case EAct::Laying: return 0.f;
			default: return 1.f;
			}
		}

		EStage StageAt(const FDarshan& D, const FWorld& W)
		{
			if (D.Act == EAct::Laying) return EStage::Gate;
			if (D.Act == EAct::Bow || D.Act == EAct::Crane || D.Act == EAct::Face || D.Act == EAct::Beside) return EStage::Scene;
			if (D.Act != EAct::Walk) return EStage::Lit;
			if (!W.bOpen) return EStage::Chapter;
			// (bAxis and bFore are the last step's: a man set down somewhere else since then has left that ground already)
			const bool bCourt = InCourt(W.X, W.Z), bWay = OnTheWay(W.X, W.Z);
			if (D.bAxis && (bCourt || bWay)) return EStage::Gate;
			if (bCourt || (D.bFore && bWay)) return EStage::Court;
			// (the east gate's wide looks back down at the gate until ExitLensToF: the change waits for the cut off it)
			return bWay && Plan::FOf(W.Z) >= Plan::ExitLensToF ? EStage::Way : EStage::Chapter;
		}

		bool FDarshan::Strolls(const FWorld& W) const
		{
			return Act != EAct::Done && StageAt(*this, W) >= EStage::Court;
		}

		bool FDarshan::Quiet(const FWorld& W) const
		{
			if (Act == EAct::Done) return false;
			if (StageAt(*this, W) >= EStage::Way) return true;
			// (and under the east gate's own wide already, his first sight of the lane: they go and come with that lens's cuts)
			return Act == EAct::Walk && W.bOpen && (OnTheWay(W.X, W.Z) || ExitLensHolds(W.X, W.Z));
		}

		bool TouchShows(const FDarshan& D, const FWorld& W, const char* Action)
		{
			// (in any spelling: the button's name comes from the game, LGCore/LGRuleWord.h)
			return StageAt(D, W) < EStage::Court || SameWord(Action, "Pull") || SameWord(Action, "IA_Pull") || SameWord(Action, "Pause") || SameWord(Action, "IA_Pause");
		}

		float OpenAt(const FDarshan& D, const FWorld& W)
		{
			const EStage S = StageAt(D, W);
			if (S == EStage::Chapter) return 0.f;
			if (S != EStage::Way) return 1.f;
			return static_cast<float>(Plan::LaneOpen) * Smooth(static_cast<float>((Plan::FOf(W.Z) - Plan::ExitLensToF) / (Plan::ForecourtF0 - Plan::ExitLensToF)));
		}

		FHeard HeardAt(const FDarshan& D, const FWorld& W)
		{
			FHeard H;
			if (D.Act == EAct::Done) return H;
			H.Morning = OpenAt(D, W);
			H.Drone = D.Act == EAct::Bow ? Smooth(static_cast<float>(D.T / Plan::DroneRise)) : D.Act > EAct::Bow && D.Act <= EAct::Rise ? 1.f : D.Act >= EAct::Stay ? static_cast<float>(Plan::DroneAfter) : 0.f;
			// the screen darkens as he goes, and the place with it
			const float Left = D.Act == EAct::Leave ? 1.f - Clamp01(static_cast<float>(D.T / Plan::EndFadeSeconds)) : 1.f;
			H.Morning *= Left * static_cast<float>(1.0 - (1.0 - Plan::MorningUnder) * H.Drone);
			H.Drone *= Left;
			return H;
		}

		float FDarshan::BowFill() const { return Clamp01(HoldT / Plan::HoldSeconds); }
		float FDarshan::SkipFill() const { return OnCrane() ? Clamp01(SkipT / Plan::HoldToSkip) : 0.f; }
		float FDarshan::Near() const { return Act == EAct::Face ? 1.f : Act == EAct::Crane ? static_cast<float>(Smooth((T - Plan::CreepSeconds) / (Plan::CraneSeconds - Plan::CreepSeconds))) : 0.f; }

		FLens CraneAt(float T, float* OutFov)
		{
			// the creep: moving from its first frame, a little faster at its end; then the rise, eased in and out
			const double C = Clamp01(T / Plan::CreepSeconds), R = Smooth((T - Plan::CreepSeconds) / (Plan::CraneSeconds - Plan::CreepSeconds));
			const FPoint At = R > 0.0 ? LerpP(Plan::CraneMid, Plan::CraneTo, R) : LerpP(Plan::CraneFrom, Plan::CraneMid, 0.5 * C * (C + 1.0));
			const double Fov = Lerp(Plan::CraneFov, Plan::FaceFov, R), Sky = Lerp(Plan::CraneSkyFrom, Plan::CraneSkyTo, R);
			// up the axis, a little to its left by the end, tilted until the top of his hair has Sky of the frame's height over it
			// (Deep: how far before the lens it stands, along the way the lens looks)
			const double AimX = Plan::AxisX - Plan::CraneAside * R, Dx = AimX - At.X, Df = Plan::MurtiF - Plan::FOf(At.Z), Far = std::hypot(Df, Dx);
			const double Deep = ((Plan::HairF - Plan::FOf(At.Z)) * Df + (Plan::AxisX - At.X) * Dx) / Far;
			const double Pitch = std::atan2(Plan::MurtiBaseY + Plan::MurtiTall - At.Y, Deep) - std::atan(std::tan(Fov * Pi / 360.0) * 9.0 / 16.0 * (1.0 - 2.0 * Sky));
			if (OutFov) *OutFov = static_cast<float>(Fov);
			return { At, { AimX, Plan::ZOf(Plan::MurtiF), At.Y + std::tan(Pitch) * Far } };
		}

		FLens RiseLens(float T)
		{
			const double U = Smooth((T - Plan::StandAt) / Plan::StandSeconds);
			return { Plan::RiseAt, { Plan::RiseAimX, Plan::ZOf(Plan::BowF), Plan::FloorY + Lerp(Plan::RiseAimFromUp, Plan::RiseAimToUp, U) } };
		}

		FLens LayLens(float T)
		{
			// in front of him at his right, 40 degrees off his front (he faces +f), low, a little up at him; the aim comes down
			// with him over the kneel
			const double R = Plan::LayLensOffDeg * Pi / 180.0;
			const FPoint At = { Plan::BowAt.X + Plan::LayLensM * std::sin(R), Plan::ZOf(Plan::BowF + Plan::LayLensM * std::cos(R)), Plan::FloorY + Plan::LayLensUp };
			const double K = Smooth(Clamp01((T - Plan::KneelAt) / Plan::KneelDownSeconds));
			return { At, { Plan::BowAt.X, Plan::ZOf(Plan::BowF + 0.35), Plan::FloorY + Plan::LayAimFromUp + (Plan::LayAimToUp - Plan::LayAimFromUp) * K } };
		}

		bool GateLensTakes(double X, double Z, bool bWas)
		{
			const double F = Plan::FOf(Z), Off = std::fabs(X - Plan::AxisX);
			if (InCourt(X, Z)) return F < Plan::GateHoldF && Off <= Plan::GateLensHalfX + Plan::GateLensSpread * (F - Plan::GateSpreadF) - (bWas ? 0.0 : 0.5);
			if (!OnTheWay(X, Z)) return false;
			return bWas ? F >= Plan::ForecourtF0 && X >= Plan::GateKeepsX0 && X <= Plan::GateKeepsX1 : F >= Plan::ForeInF && Off <= Plan::GateTakesX;
		}

		bool GateLensTakesOut(double X, double Z, double YawDeg, bool bWas)
		{
			if (!InCourt(X, Z)) return false;
			const double F = Plan::FOf(Z), Off = std::fabs(X - Plan::AxisX);
			if (bWas) return F <= Plan::OutF + Plan::OutSlackF && Off <= Plan::GateLensHalfX;
			return F <= Plan::OutF && Off <= Plan::GateTakesX && std::fabs(std::remainder(YawDeg - 180.0, 360.0)) < Plan::OutTurnDeg;
		}

		bool ExitLensHolds(double X, double Z, bool bWas)
		{
			const double F = Plan::FOf(Z);
			return X >= Plan::ExitLensFromX - (bWas ? Plan::ExitLensSlack : 0.0) && X <= Plan::LaneX1 + 1.0 && F >= Mandir::Plan::ExitF - Mandir::Plan::ExitHalfF - 0.3 && F < Plan::ExitLensToF;
		}

		bool Occludes(const FBox& B, const FPoint& Cam, const FPoint& Target, double Pad)
		{
			const double Lo[3] = { B.Min.X - Pad, B.Min.Z - Pad, B.Min.Y - Pad }, Hi[3] = { B.Max.X + Pad, B.Max.Z + Pad, B.Max.Y + Pad };
			const double P0[3] = { Cam.X, Cam.Z, Cam.Y }, P1[3] = { Target.X, Target.Z, Target.Y };
			// the segment from the lens to him against the padded box (slabs)
			double T0 = 0.0, T1 = 1.0;
			for (int K = 0; K < 3; ++K)
			{
				const double D = P1[K] - P0[K];
				if (std::fabs(D) < 1e-12)
				{
					if (P0[K] < Lo[K] || P0[K] > Hi[K]) return false;
					continue;
				}
				double A = (Lo[K] - P0[K]) / D, Bv = (Hi[K] - P0[K]) / D;
				if (A > Bv) std::swap(A, Bv);
				T0 = std::max(T0, A);
				T1 = std::min(T1, Bv);
				if (T0 > T1) return false;
			}
			return true;
		}

		bool SoftOccluder(const char* MeshName)
		{
			if (!MeshName) return false;
			std::string S(MeshName);
			for (char& C : S) C = static_cast<char>(std::tolower(static_cast<unsigned char>(C)));
			for (const char* W : { "fir", "tree", "pine", "spruce", "bush", "shrub", "branch", "conifer" })
				if (S.find(W) != std::string::npos) return true;
			return false;
		}

		bool FDarshan::Lens(FLens& Out, float* OutFov) const
		{
			float Fov = 0.f;
			switch (Act)
			{
			case EAct::Laying:
				if (T < Plan::BladesShotAt) { Out = LayLens(T); Fov = Plan::LayFov; }
				else { Out = Plan::BladesLens; Fov = Plan::BladesFov; }
				break;
			case EAct::Bow: Out = Plan::BowLens; Fov = Plan::BowFov; break;
			case EAct::Crane: Out = CraneAt(T, &Fov); break;
			case EAct::Face: Out = CraneAt(Plan::CraneSeconds, &Fov); break;
			case EAct::Beside: Out = Plan::BesideLens; Fov = Plan::BesideFov; break;
			case EAct::Rise: Out = RiseLens(T); Fov = Plan::RiseFov; break;
			default: return false;
			}
			if (OutFov) *OutFov = Fov;
			return true;
		}

		float ApproachWeight(double X, double Z, double YawDeg)
		{
			if (!InCourt(X, Z)) return 0.f;
			const double F = Plan::FOf(Z);
			// facing the figure: Unreal yaw 0 is +f (JS -z); the bearing from him to the figure's middle
			const double Dx = Plan::MurtiAt.X - X, Df = Plan::MurtiF - F;
			if (Df <= 0.5) return 0.f;
			const double Bearing = std::atan2(Dx, Df) * 180.0 / Pi;
			double Off = std::fmod(YawDeg - Bearing + 540.0, 360.0) - 180.0;
			Off = std::fabs(Off);
			const float Facing = Off >= 70.0 ? 0.f : static_cast<float>(std::cos(Off / 70.0 * Pi / 2.0));
			// in from the gate over ApproachRampM, and only where the lens behind him is still inside the court
			const float In = Clamp01(static_cast<float>((F - Plan::CourtF0) / Plan::ApproachRampM));
			const double CamF = F - Plan::ApproachBackM * std::cos(YawDeg * Pi / 180.0);
			const float Room = Clamp01(static_cast<float>((CamF - Plan::ApproachFloorF) / 1.0 + 1.0));
			return Smooth(Facing) * Smooth(In) * Room;
		}

		FLens ApproachLens(double X, double FeetY, double Z, double YawDeg)
		{
			const double R = YawDeg * Pi / 180.0;
			const double Df = std::cos(R), Dx = std::sin(R);
			const double F = Plan::FOf(Z);
			double CamF = F - Plan::ApproachBackM * Df;
			if (CamF < Plan::ApproachFloorF) CamF = Plan::ApproachFloorF;
			const FPoint At = { X - Plan::ApproachBackM * Dx, Plan::ZOf(CamF), FeetY + Plan::ApproachUpM };
			// the aim's bearing: half where he faces (the stick still turns the lens), half the figure's middle
			const double Bx = Plan::MurtiAt.X - At.X, Bf = Plan::MurtiF - CamF, Bl = std::sqrt(Bx * Bx + Bf * Bf) + 1e-9;
			double Hx = 0.5 * Dx + 0.5 * Bx / Bl, Hf = 0.5 * Df + 0.5 * Bf / Bl;
			const double Hl = std::sqrt(Hx * Hx + Hf * Hf) + 1e-9;
			Hx /= Hl; Hf /= Hl;
			// tilted up until the top of his hair has ApproachSky of the frame's height over it (measured along the way the lens
			// looks: off its middle a point stands higher in the frame)
			const double Ahead = std::max((Plan::MurtiAt.X - At.X) * Hx + (Plan::HairF - CamF) * Hf, 1.0);
			const double Half = std::tan(Plan::ApproachFov * Pi / 360.0) * 9.0 / 16.0;
			const double Tilt = std::min(std::atan2(Plan::MurtiBaseY + Plan::MurtiTall - At.Y, Ahead) - std::atan(Half * (1.0 - 2.0 * Plan::ApproachSky)), Plan::ApproachTiltMaxDeg * Pi / 180.0);
			const double Reach = 10.0;
			const FPoint Aim = { At.X + Reach * Hx, Plan::ZOf(CamF + Reach * Hf), At.Y + Reach * std::tan(Tilt) };
			return { At, Aim };
		}

		float WayWeight(double X, double Z)
		{
			// on the way only: at the gate it is a hard cut to the gate's lens (GateLensTakes), never a pan over the wall
			return OnTheWay(X, Z) ? 1.f : 0.f;
		}

		FLens WayLens(double X, double FeetY, double Z)
		{
			// up the lane: from behind, down its length
			const double F = Plan::FOf(Z), Mid = 0.5 * (Plan::LaneX0 + Plan::LaneX1);
			const double LaneF = std::max(F - Plan::WayBackM, Plan::WayMinF), LaneShort = LaneF - (F - Plan::WayBackM);
			const FPoint At = { Mid + Plan::WaySideM, Plan::ZOf(LaneF), FeetY + Plan::WayUpM + Plan::WayRise * LaneShort }, Want = { Mid + Plan::WaySideM, Plan::ZOf(F + Plan::WayAheadM), FeetY + 0.9 };
			// he is kept in the frame, feet to head (at the lane's foot and its corner the lens rose over him and looked
			// past him, and he was under the frame): the aim turned and tilted no further than leaves him inside it
			const double Hh = Plan::WayFov * Pi / 360.0, Half = std::tan(Hh) * 9.0 / 16.0, Vh = std::atan(Half), Margin = 0.1;
			const double Wx = Want.X - At.X, Wf = Plan::FOf(Want.Z) - Plan::FOf(At.Z), Wd = std::hypot(Wx, Wf) + 1e-9;
			double Yaw = std::atan2(Wx, Wf) - Plan::WayTurnDeg * Pi / 180.0, Pitch = std::atan2(Want.Y - At.Y, Wd);
			const double Px = X - At.X, Pf = F - Plan::FOf(At.Z), Pd = std::hypot(Px, Pf);
			if (Pd > 0.3)
			{
				const double Bearing = std::atan2(Px, Pf);
				double Off = std::remainder(Bearing - Yaw, 2.0 * Pi);
				const double Room = Hh - Margin;
				if (Off > Room) Yaw = Bearing - Room;
				else if (Off < -Room) Yaw = Bearing + Room;
			}
			const double Feet = std::atan2(FeetY + 0.05 - At.Y, std::max(Pd, 0.3)), Head = std::atan2(FeetY + 1.8 - At.Y, std::max(Pd, 0.3));
			// and tilted up until Mahadev's hair has sky over it (measured along the way the lens looks, as ApproachLens does)
			const double Ahead = std::max((Plan::MurtiAt.X - At.X) * std::sin(Yaw) + (Plan::HairF - Plan::FOf(At.Z)) * std::cos(Yaw), 1.0);
			Pitch = std::max(Pitch, std::atan2(Plan::MurtiBaseY + Plan::MurtiTall - At.Y, Ahead) - std::atan(Half * (1.0 - 2.0 * Plan::WaySky)));
			Pitch = std::min(Pitch, Feet + std::atan(Half * (1.0 - 2.0 * Plan::WayFeet)));
			Pitch = std::max(Pitch, Head - Vh + Margin);
			const double R = 10.0;
			const FPoint Aim = { At.X + R * std::cos(Pitch) * std::sin(Yaw), Plan::ZOf(Plan::FOf(At.Z) + R * std::cos(Pitch) * std::cos(Yaw)), At.Y + R * std::sin(Pitch) };
			return { At, Aim };
		}

		bool HallLineBinds(double X, double Z)
		{
			// the hall: x -4.4..4.4 (its walls), f up to its back wall
			return std::fabs(X) <= 5.0 && Plan::FOf(Z) <= 39.5;
		}

		bool FComing::Ask(bool bAltar, bool bOn)
		{
			if (!bAltar || How != EHow::Waits) return false;
			How = bOn ? EHow::Coming : EHow::Off;
			return bOn;
		}

		bool FComing::End(EHow E)
		{
			if (E <= EHow::Coming || !(How == EHow::Coming || (How == EHow::Waits && E == EHow::GaveUp))) return false;
			How = E;
			return true;
		}

		void FComing::Step(float Dt, Mandir::EStage S, bool bHeld, bool bStands, bool bWaits)
		{
			if (WayReady() || bHeld || !bWaits || Dt <= 0.f || S != Mandir::EStage::BladesTaken) return;
			WaitT += Dt;
			if (WaitT >= GateWaitMost + (bStands ? SettleMost : 0.f)) End(EHow::GaveUp);
		}

		bool FComing::ShowNow(Mandir::EStage S, Mandir::EAct Act, float ActT, bool bLensOnHim) const
		{
			if (How != EHow::Coming) return false;
			if (bAtOnce || S == Mandir::EStage::Complete) return true;      // (Complete: still inside the hall, his blades on its threshold)
			if (S == Mandir::EStage::BladesTaken) return !bLensOnHim || WaitT >= LookAwayMost;
			return Act == Mandir::EAct::Voice || (Act == Mandir::EAct::BowSettle && ActT >= ShowFrom);
		}

		bool FComing::Hurries(Mandir::EAct Act, float ActT, bool bLoaded) const
		{
			return How == EHow::Coming && !bLoaded && Act == Mandir::EAct::BowSettle && ActT >= ShowFrom;
		}

		const char* Tell(FComing::EHow How)
		{
			switch (How)
			{
			case FComing::EHow::Waits: return "its level waits until Veyr has fallen";
			case FComing::EHow::Coming: return "its level is on its way";
			case FComing::EHow::In: return "its level is in";
			case FComing::EHow::Failed: return "FAILED: its level did not come in";
			case FComing::EHow::NoLevel: return "FAILED: no such level in this build";
			case FComing::EHow::GaveUp: return "GAVE UP: its level was not in when the longest wait was over";
			case FComing::EHow::Off: return "lg.ShivaCourt is 0";
			case FComing::EHow::Gone: return "its level was in and has gone";
			}
			return "";
		}

		const char* Objective(const FDarshan& D, double X, double Z)
		{
			if (D.Bare() || D.bDone) return nullptr;
			// (a goal stands for its first seconds only, and comes back now and then for one who has not found it)
			auto Now = [](float T) { return T >= 0.f && std::fmod(T, Plan::GoalEvery) < Plan::GoalSeconds; };
			if (D.Act == EAct::Stay) return Now(D.T - Plan::StayLineAt) ? "Go out by the gate" : "";
			if (InCourt(X, Z)) return D.bAxis && Now(D.LineT) ? "Bow before Mahadev · hold E" : "";
			return !D.bFore && !D.bAxis && OnTheWay(X, Z) && Plan::FOf(Z) >= Plan::ExitLensToF ? "" : "Go on to Mahadev's court";
		}

		std::vector<FCorner> GrowArea(const std::vector<FCorner>& Map, bool* bOutGrown)
		{
			if (bOutGrown) *bOutGrown = false;
			const double Zn = Plan::ZOf(Plan::WalkNorthF);
			auto Near = [](double A, double B) { return std::fabs(A - B) < 0.05; };
			const size_t N = Map.size();
			for (size_t I = 0; I < N; ++I)
			{
				const FCorner& A = Map[I];
				const FCorner& B = Map[(I + 1) % N];
				// the east walk's north edge, west to east (the polygon's own winding: inside to the south of it)
				if (!(Near(A.second, Zn) && Near(B.second, Zn) && A.first < Plan::LaneX0 && B.first > Plan::LaneX1)) continue;
				const double Zf0 = Plan::ZOf(Plan::ForecourtF0), Zf1 = Plan::ZOf(Plan::ForecourtF1), Zc1 = Plan::ZOf(Plan::CourtF1);
				std::vector<FCorner> Out(Map.begin(), Map.begin() + static_cast<std::ptrdiff_t>(I) + 1);
				for (const FCorner& C : std::initializer_list<FCorner>{
						{ Plan::LaneX0, Zn }, { Plan::LaneX0, Zf0 }, { Plan::ForecourtX0, Zf0 }, { Plan::ForecourtX0, Zf1 },
						{ Plan::CourtX0, Zf1 }, { Plan::CourtX0, Zc1 }, { Plan::CourtX1, Zc1 }, { Plan::CourtX1, Zf1 },
						{ Plan::LaneX1, Zf1 }, { Plan::LaneX1, Zn } })
					Out.push_back(C);
				Out.insert(Out.end(), Map.begin() + static_cast<std::ptrdiff_t>(I) + 1, Map.end());
				if (bOutGrown) *bOutGrown = true;
				return Out;
			}
			return Map;
		}
	}
}
