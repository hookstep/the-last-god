// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The courts' life (LGCore/LGCourt.h). No numbers here: they are LGMandir.h's Plan, "pass 3".
#include "LGCore/LGCourt.h"

#include <algorithm>
#include <cmath>

namespace LGCore
{
	namespace Mandir
	{
		// the village shrine's bow: its lens, and whether an ease to or from it keeps him in the picture
		namespace Sthan
		{
			FLens BowLens(const FPoint& Feet, double GroundY)
			{
				FPoint Pts[16];
				int N = 0;
				for (int I = 0; I < 8; ++I)
				{
					const double Side = I & 1 ? 1.0 : -1.0, Deep = I & 2 ? 1.0 : -1.0;
					const FRect& B = Plan::SthanShrineBase;
					Pts[N++] = { Feet.X + Side * Plan::BowArinHalfWide, Feet.Z + Deep * Plan::BowArinHalfWide, Feet.Y + (I & 4 ? Plan::BowArinTop : 0.0) };
					Pts[N++] = { I & 1 ? B.X1 : B.X0, I & 2 ? B.Z1 : B.Z0, GroundY + (I & 4 ? Plan::SthanShrineTop : Plan::SthanShrineFoot) };
				}
				return AimedAtMiddle({ Plan::SthanLensAt.X, Plan::SthanLensAt.Z, GroundY + Plan::SthanLensUp }, Pts, N);
			}

			bool EaseKeepsHim(const FView& From, const FView& To, const FPoint& Feet, double Aspect)
			{
				constexpr double Pi = 3.14159265358979323846;
				struct FTurn { double Yaw, Pitch; };
				auto Turn = [](const FLens& L)
				{
					const double Dx = L.Aim.X - L.At.X, Dz = L.Aim.Z - L.At.Z;
					return FTurn{ std::atan2(Dx, Dz), std::atan2(L.Aim.Y - L.At.Y, std::hypot(Dx, Dz)) };
				};
				const FTurn A = Turn(From.Lens), B = Turn(To.Lens);
				const double Round = std::remainder(B.Yaw - A.Yaw, 2.0 * Pi);
				constexpr int Steps = 48;
				for (int I = 0; I <= Steps; ++I)
				{
					const double S = static_cast<double>(I) / Steps;
					const FPoint At = { From.Lens.At.X + S * (To.Lens.At.X - From.Lens.At.X), From.Lens.At.Z + S * (To.Lens.At.Z - From.Lens.At.Z), From.Lens.At.Y + S * (To.Lens.At.Y - From.Lens.At.Y) };
					if (std::hypot(At.X - Feet.X, At.Z - Feet.Z) < Plan::BowEaseClearM) return false;
					const double Yaw = A.Yaw + S * Round, Pitch = A.Pitch + S * (B.Pitch - A.Pitch), TanV = std::tan((From.VerticalDeg + S * (To.VerticalDeg - From.VerticalDeg)) / 2.0 * Pi / 180.0);
					for (const double Up : { Plan::BowWaistUp, Plan::BowChestUp })
					{
						const double Dx = Feet.X - At.X, Dz = Feet.Z - At.Z, Dy = Feet.Y + Up - At.Y;
						const double Ahead = Dx * std::sin(Yaw) + Dz * std::cos(Yaw), Side = Dx * std::cos(Yaw) - Dz * std::sin(Yaw);
						const double Deep = Ahead * std::cos(Pitch) + Dy * std::sin(Pitch), High = Dy * std::cos(Pitch) - Ahead * std::sin(Pitch);
						if (Deep <= 0.0 || std::fabs(High) > Deep * TanV || std::fabs(Side) > Deep * TanV * Aspect) return false;
					}
				}
				return true;
			}
		}

		namespace Court
		{
			namespace
			{
				double Away(double X, double Z, const FSpot& S) { return std::hypot(X - S.X, Z - S.Z); }
				double Len(const Plan::FLine& L) { return std::hypot(L.B.X - L.A.X, L.B.Z - L.A.Z); }
				// the path's two legs
				double Leg1() { return std::hypot(Plan::PathTurn.X - Plan::PathFrom.X, Plan::PathTurn.Z - Plan::PathFrom.Z); }
				double Leg2() { return std::hypot(Plan::PathTo.X - Plan::PathTurn.X, Plan::PathTo.Z - Plan::PathTurn.Z); }
				// the first pair stands a metre along, so no pair stands in the gate's own opening
				constexpr double PathStart = 1.0;
				constexpr double TeleportM = 3.0; // further than this in one frame: a placement, not a run
			}

			// ---- A
			FPoint SthanBellAnchor(double FloorY) { return { Plan::SthanBellAt.X, Plan::SthanBellAt.Z, FloorY + Plan::SthanPullUp }; }
			FPoint CowAnchor(double FloorY) { return { Plan::CowHeadAt.X, Plan::CowHeadAt.Z, FloorY + 1.6 }; }

			bool FSthanCourt::Calm(const Sthan::FWorld& W) { return !W.bHeld && W.NearestFoeM > Plan::NoFoeWithinM; }

			bool FSthanCourt::CanTapBell(const Sthan::FWorld& W) const
			{
				return Calm(W) && !bReaching && !bFeeding && Away(W.X, W.Z, Plan::SthanBellAt) <= Plan::SthanBellReachM;
			}

			bool FSthanCourt::CanFeed(const Sthan::FWorld& W) const
			{
				return Calm(W) && !bReaching && !bFeeding && CowRested() && Away(W.X, W.Z, Plan::CowHeadAt) <= Plan::CowFeedReachM;
			}

			ESthanOffer FSthanCourt::Offer(const Sthan::FWorld& W, const Sthan::FBow& Bow) const
			{
				ESthanOffer Best = ESthanOffer::None;
				double BestD = 1e18;
				// in this order, so a tie keeps the earlier: the bow, the bell, the cow
				if (!bReaching && !bFeeding && (Bow.Offered(ForBow(W)) || (Bow.bHolding && !Bow.bSettling)))
				{
					Best = ESthanOffer::Bow;
					BestD = Away(W.X, W.Z, Plan::SthanBowAt);
				}
				// (the bell and the cow are never both in reach:, her head moved out of the bell's)
				if (CanTapBell(W) && Away(W.X, W.Z, Plan::SthanBellAt) < BestD)
				{
					Best = ESthanOffer::Bell;
					BestD = Away(W.X, W.Z, Plan::SthanBellAt);
				}
				if (CanFeed(W) && Away(W.X, W.Z, Plan::CowHeadAt) < BestD) Best = ESthanOffer::Cow;
				return Best;
			}

			bool FSthanCourt::Tap(const Sthan::FWorld& W, const Sthan::FBow& Bow)
			{
				switch (Offer(W, Bow))
				{
				case ESthanOffer::Bell:
					bReaching = true;
					ReachT = 0.f;
					bStruck = false;
					return true;
				case ESthanOffer::Cow:
					bFeeding = true;
					FeedT = 0.f;
					FeedFromX = W.X;
					FeedFromZ = W.Z;
					Events.Push(EEvent::CowFeedBegun);
					return true;
				default:
					return false;
				}
			}

			void FSthanCourt::Step(float Dt, const Sthan::FWorld& W)
			{
				if (Dt < 0.f || W.bHeld) return;
				if (RestT >= 0.f && !bFeeding) RestT += Dt;
				if (bReaching)
				{
					ReachT += Dt;
					if (!bStruck && Away(W.X, W.Z, Plan::SthanBellAt) > Plan::SthanBellDropM) bReaching = false;
					else
					{
						if (!bStruck && ReachT >= Plan::StrikeAt)
						{
							bStruck = true;
							bRung = true;
							++Strikes;
							Events.Push(EEvent::SthanBellRung);
						}
						if (ReachT >= Plan::ReachSeconds) bReaching = false;
					}
				}
				if (bFeeding)
				{
					if (W.NearestFoeM <= Plan::NoFoeWithinM || Away(W.X, W.Z, Plan::CowHeadAt) > Plan::CowFeedDropM)
					{
						bFeeding = false;
						FeedT = 0.f;
						Events.Push(EEvent::CowFeedDropped);
						return;
					}
					FeedT += Dt;
					if (FeedT >= Plan::CowFeedSeconds)
					{
						bFeeding = false;
						FeedT = 0.f;
						RestT = 0.f;
						Events.Push(EEvent::CowFed);
					}
				}
			}

			bool FSthanCourt::HandsFree(const Sthan::FWorld& W, bool bAct, bool bWas)
			{
				if (W.NearestFoeM <= Plan::NoFoeWithinM) return false;
				constexpr double R = Plan::SthanYardRound;
				const FRect& C = Plan::SthanCourt;
				return bAct || (bWas && W.X >= C.X0 - R && W.X <= C.X1 + R && W.Z >= C.Z0 - R && W.Z <= C.Z1 + R);
			}

			bool FSthanCourt::CowLooks(const Sthan::FWorld& W) { return Away(W.X, W.Z, Plan::CowHeadAt) <= Plan::CowLooksWithinM; }

			void CowTurnStep(float& Turn, float& Rate, float Want, bool bEating, float Dt)
			{
				if (!(Dt > 0.f)) return;
				const float Target = bEating ? 0.f : std::clamp(Want, -Plan::CowTurnMaxDeg, Plan::CowTurnMaxDeg);
				const float Ease = bEating ? Plan::CowEatTurnEase : Plan::CowTurnEase;
				// (the exact step of x'' = -2w x' - w^2 x over Dt: stable at any frame time)
				const float Off = Turn - Target, Push = (Rate + Ease * Off) * Dt, Fall = std::exp(-Ease * Dt);
				Rate = (Rate - Ease * Push) * Fall;
				Turn = Target + (Off + Push) * Fall;
			}

			namespace
			{
				// how far (X, Z) stands off a lens's line to her head, on the ground
				double OffFeedLine(const FPoint& Lens, double X, double Z)
				{
					const double Ax = Lens.X, Az = Lens.Z;
					const double Dx = Plan::CowHeadAt.X - Ax, Dz = Plan::CowHeadAt.Z - Az;
					const double T = std::clamp(((X - Ax) * Dx + (Z - Az) * Dz) / (Dx * Dx + Dz * Dz), 0.0, 1.0);
					return std::hypot(Ax + T * Dx - X, Az + T * Dz - Z);
				}
			}

			FLens FSthanCourt::FeedLensFrom(double X, double Z, double FloorY)
			{
				// (the behind lens along her flank, unless he would stand in its line to her head)
				const bool bBehind = X >= Plan::FeedLensSplitX && OffFeedLine(Plan::FeedLensBehind, X, Z) > Plan::FeedLensLineClearM;
				const FPoint& P = bBehind ? Plan::FeedLensBehind : Plan::FeedLensFront;
				// what it holds: his head's top and his feet where he stood, then hers (Plan::FeedFrameCow)
				FPoint Pts[Plan::NumFeedFrame] = { { X, Z, FloorY + Plan::FeedArinTop }, { X, Z, FloorY + Plan::FeedArinFoot } };
				for (int I = 0; I < Plan::NumFeedFrameCow; ++I)
					Pts[Plan::NumFeedFrame - Plan::NumFeedFrameCow + I] = { Plan::FeedFrameCow[I].X, Plan::FeedFrameCow[I].Z, FloorY + Plan::FeedFrameCow[I].Y };
				return AimedAtMiddle({ P.X, P.Z, FloorY + P.Y }, Pts, Plan::NumFeedFrame);
			}

			bool FSthanCourt::FeedLensHidden(double X, double Z)
			{
				return X >= Plan::FeedLensSplitX && OffFeedLine(Plan::FeedLensBehind, X, Z) <= Plan::FeedLensLineClearM && OffFeedLine(Plan::FeedLensFront, X, Z) <= Plan::FeedLensLineClearM;
			}

			bool FSthanCourt::FeedLens(FLens& Out, double FloorY) const
			{
				if (!bFeeding || FeedLensHidden(FeedFromX, FeedFromZ)) return false;
				Out = FeedLensFrom(FeedFromX, FeedFromZ, FloorY);
				return true;
			}

			// ---- B
			int ChimesOn(int Line)
			{
				if (Line < 0 || Line >= Plan::NumChimeLines) return 0;
				return static_cast<int>(std::floor(Len(Plan::ChimeLine[Line]) / Plan::ChimeSpacingM + 1e-9)) + 1;
			}

			int ChimeCount()
			{
				int N = 0;
				for (int L = 0; L < Plan::NumChimeLines; ++L) N += ChimesOn(L);
				return N;
			}

			namespace
			{
				// the line of a bell and its place on it (-1 when there is none)
				int LineOf(int Index, int& K)
				{
					if (Index < 0) return -1;
					for (int L = 0; L < Plan::NumChimeLines; ++L)
					{
						if (Index < ChimesOn(L)) { K = Index; return L; }
						Index -= ChimesOn(L);
					}
					return -1;
				}
				int FirstOf(int Line)
				{
					int N = 0;
					for (int L = 0; L < Line; ++L) N += ChimesOn(L);
					return N;
				}
			}

			FPoint ChimeAt(int Index)
			{
				int K = 0;
				const int L = LineOf(Index, K);
				if (L < 0) return {};
				const Plan::FLine& Ln = Plan::ChimeLine[L];
				const double T = ChimesOn(L) > 1 ? static_cast<double>(K) / (ChimesOn(L) - 1) : 0.5;
				return { Ln.A.X + (Ln.B.X - Ln.A.X) * T, Ln.A.Z + (Ln.B.Z - Ln.A.Z) * T, Plan::ChimeMouthUp };
			}

			int PathPairs() { return static_cast<int>(std::floor((Leg1() + Leg2() - PathStart) / Plan::PathSpacingM + 1e-9)) + 1; }
			int DiyaCount() { return Plan::NumTulsiDiyas + 2 * PathPairs(); }
			bool IsTulsiDiya(int Index) { return Index >= 0 && Index < Plan::NumTulsiDiyas; }

			FSpot DiyaAt(int Index)
			{
				if (IsTulsiDiya(Index))
				{
					const double A = Index * 2.0 * 3.14159265358979323846 / Plan::NumTulsiDiyas;
					return { Plan::TulsiAt.X + Plan::TulsiDiyaRadius * std::cos(A), Plan::TulsiAt.Z + Plan::TulsiDiyaRadius * std::sin(A) };
				}
				const int P = (Index - Plan::NumTulsiDiyas) / 2, Side = (Index - Plan::NumTulsiDiyas) % 2 == 0 ? -1 : 1;
				if (Index < 0 || P >= PathPairs()) return {};
				const double S = PathStart + P * Plan::PathSpacingM;
				const FSpot& A = S <= Leg1() ? Plan::PathFrom : Plan::PathTurn;
				const FSpot& B = S <= Leg1() ? Plan::PathTurn : Plan::PathTo;
				const double U = S <= Leg1() ? S / Leg1() : (S - Leg1()) / Leg2();
				const double L = std::hypot(B.X - A.X, B.Z - A.Z);
				const double Dx = (B.X - A.X) / L, Dz = (B.Z - A.Z) / L;
				// left of the way (Side -1) and right (+1): the way turned a quarter
				return { A.X + (B.X - A.X) * U - Dz * Plan::PathHalfWide * Side, A.Z + (B.Z - A.Z) * U + Dx * Plan::PathHalfWide * Side };
			}

			bool DiyaInside(int Index)
			{
				const FSpot S = DiyaAt(Index);
				return Plan::Court.Has(S.X, S.Z);
			}

			FCourtyard::FCourtyard()
			{
				std::fill(std::begin(ChimeT), std::end(ChimeT), 1.0e9f);
				std::fill(std::begin(ChimeHit), std::end(ChimeHit), 0.f);
			}

			float FCourtyard::Swing(int Index) const
			{
				if (Index < 0 || Index >= ChimeCount() || ChimeT[Index] >= Plan::ChimeSwingSeconds) return 0.f;
				return ChimeHit[Index] * (1.f - ChimeT[Index] / Plan::ChimeSwingSeconds);
			}

			int FCourtyard::PathLit() const
			{
				if (PathT < 0.f) return 0;
				return std::min(PathPairs(), static_cast<int>(std::floor(PathT / Plan::PathLightEvery)) + 1);
			}

			float FCourtyard::ExitOpen() const
			{
				if (ExitT < 0.f) return 0.f;
				return std::min(1.f, ExitT / Plan::ExitOpenSeconds);
			}

			void FCourtyard::RingCrossing(int Line, double CrossAlong, double Speed)
			{
				(void)Speed;
				const int N = ChimesOn(Line), First = FirstOf(Line);
				const double L = Len(Plan::ChimeLine[Line]);
				for (int K = 0; K < N; ++K)
				{
					const double Along = N > 1 ? L * K / (N - 1) : L / 2;
					const double D = std::fabs(Along - CrossAlong);
					if (D > Plan::ChimeRingAlongM || ChimeT[First + K] < Plan::ChimeRestSeconds) continue;
					ChimeT[First + K] = 0.f;
					ChimeHit[First + K] = static_cast<float>(1.0 - 0.5 * D / Plan::ChimeRingAlongM);
					Events.Push(EEvent::ChimeRung, First + K);
				}
			}

			void FCourtyard::Step(float Dt, const FWorld& W)
			{
				if (Dt < 0.f || W.bHeld) return;
				const int NC = ChimeCount(), ND = DiyaCount();
				for (int I = 0; I < NC; ++I) ChimeT[I] = std::min(ChimeT[I] + Dt, 1.0e9f);
				Flare = std::max(0.f, Flare - Plan::DiyaFlareFall * Dt);
				for (int I = 0; I < ND; ++I) Wake[I] = std::max(0.f, Wake[I] - Plan::DiyaWakeFall * Dt);

				// his move this frame
				double Vx = 0.0, Vz = 0.0, Speed = 0.0;
				const bool bMoved = bHasPrev && std::hypot(W.X - PrevX, W.Z - PrevZ) <= TeleportM && Dt > 0.f;
				if (bMoved)
				{
					Vx = (W.X - PrevX) / Dt;
					Vz = (W.Z - PrevZ) / Dt;
					Speed = std::hypot(Vx, Vz);
				}
				// the bell lines: a crossing between last frame and this one, on the run
				if (bMoved && Speed >= Plan::ChimeMinSpeed)
				{
					for (int L = 0; L < Plan::NumChimeLines; ++L)
					{
						const Plan::FLine& Ln = Plan::ChimeLine[L];
						const double Ex = Ln.B.X - Ln.A.X, Ez = Ln.B.Z - Ln.A.Z;
						const double S0 = Ex * (PrevZ - Ln.A.Z) - Ez * (PrevX - Ln.A.X);
						const double S1 = Ex * (W.Z - Ln.A.Z) - Ez * (W.X - Ln.A.X);
						if (!((S0 < 0.0 && S1 >= 0.0) || (S0 > 0.0 && S1 <= 0.0))) continue;
						// where the move meets the line, along it
						const double T = S0 / (S0 - S1);
						const double Cx = PrevX + (W.X - PrevX) * T, Cz = PrevZ + (W.Z - PrevZ) * T;
						const double L2 = Ex * Ex + Ez * Ez;
						const double U = ((Cx - Ln.A.X) * Ex + (Cz - Ln.A.Z) * Ez) / L2;
						if (U < 0.0 || U > 1.0) continue;
						RingCrossing(L, U * std::sqrt(L2), Speed);
					}
				}
				// the tulsi's diyas catch from the fire he carries
				if (W.bCarriesFire)
					for (int I = 0; I < Plan::NumTulsiDiyas; ++I)
					{
						if (Lit[I]) continue;
						const FSpot S = DiyaAt(I);
						if (std::hypot(W.X - S.X, W.Z - S.Z) > Plan::DiyaCatchM) continue;
						Lit[I] = true;
						Events.Push(EEvent::DiyaCaught, I);
					}
				// the way on: the path from the bow's end, the gate once his blades are back and what it leads to is decided
				if (W.Stage >= EStage::Complete && PathT < 0.f) PathT = 0.f;
				else if (PathT >= 0.f) PathT = std::min(PathT + Dt, 1.0e9f);
				for (int P = 0; P < PathLit(); ++P) Lit[Plan::NumTulsiDiyas + 2 * P] = Lit[Plan::NumTulsiDiyas + 2 * P + 1] = true;
				if (W.Stage == EStage::BladesTaken && W.bWayReady && ExitT < 0.f)
				{
					ExitT = 0.f;
					Events.Push(EEvent::ExitOpening);
				}
				else if (ExitT >= 0.f) ExitT = std::min(ExitT + Dt, 1.0e9f);
				if (ExitPassable() && W.bWayReady && !bExitReached && Plan::ExitPast.Has(W.X, W.Z))
				{
					bExitReached = true;
					Events.Push(EEvent::ExitReached);
				}
				// the lit flames lean out of his way
				if (bMoved && Speed >= Plan::ChimeMinSpeed)
					for (int I = 0; I < ND; ++I)
					{
						if (!Lit[I]) continue;
						const FSpot S = DiyaAt(I);
						const double D = std::hypot(W.X - S.X, W.Z - S.Z);
						if (D > Plan::DiyaWakeM) continue;
						const float Wk = static_cast<float>(1.0 - D / Plan::DiyaWakeM);
						if (Wk <= Wake[I]) continue;
						Wake[I] = Wk;
						LeanX[I] = static_cast<float>(Vx / Speed);
						LeanZ[I] = static_cast<float>(Vz / Speed);
					}
				PrevX = W.X;
				PrevZ = W.Z;
				bHasPrev = true;
			}

			void FCourtyard::Restore(EStage Stage)
			{
				*this = FCourtyard();
				if (Stage >= EStage::BellRung) for (int I = 0; I < Plan::NumTulsiDiyas; ++I) Lit[I] = true;
				if (Stage >= EStage::Complete)
				{
					PathT = 1.0e6f;
					for (int I = Plan::NumTulsiDiyas; I < DiyaCount(); ++I) Lit[I] = true;
				}
				if (Stage == EStage::BladesTaken) ExitT = Plan::ExitOpenSeconds;
			}
		}
	}
}
