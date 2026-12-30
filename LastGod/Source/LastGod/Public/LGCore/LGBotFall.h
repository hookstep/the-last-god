// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The glasswater is the gorge's floor: a kiter on its ice has no 13 m drop to go off, so the run never showed the
// death, the respawn by the gap, the director's retry at mardun_rise with his rising scene skipped, or the fight going
// on after them. QA only (-devBotFallAt=<s>, compiled out of Shipping like every -LG test switch): that far into a boss
// fight the chapter bot walks Arin to the nearest drop the fall death treats as deadly and on over its edge, as a
// player who runs from the fight would. Nothing kills him but the fall: the landing (LethalDropM), a chapter pit or the
// void, judged by ALGCharacter as in play.
//
// The search: a grid of CellCm cells round Arin, walked out from his own cell cheapest first (Dijkstra, 8 ways, no
// corner cut), each cell's ground found by a probe from the ground it is walked to from (Probe(X, Y, FromZCm): a trace
// down from just over the highest step up from it; from the top of the map, as the fall tour's grid reads it, the Rimegorge's overhanging cliffs
// stand 40 m over the path and close it). A cell is gone onto when its ground is no more than a jump over the last one's
// (StepUpCm: the lake side of the third chasm is a lip of rocks 2 m up, that players come down from their swing and nobody
// walks up; FJump's double jump clears it) or a safe hop under it, and his body goes from the one to the other clear of
// everything at the height of the higher (Clear(...): in the engine a capsule sweep, LGSolid::PathClear; a probe that
// starts inside the mountain's sheet of ground sees nothing under it, and only the sweep tells that wall from a drop). The
// first cell taken off the queue with a deadly edge is the nearest by the way there: on one of the four ways, DropCells
// cells beyond it with no floor (nothing, ground LethalDropM + MarginM under it, or a face too steep to stand on falling
// away), the last and all but one of them deadly, that his body goes out over clear; and two cells of level ground behind
// it that he walks up over (the fall tour's approach, LevelCm).
// Engine-free: the bot runs it on traces (LGChapterBot.cpp), Tests/LGBotFallTests.cpp on made-up worlds and on the
// Rimegorge's own terrain and hulls (Tests/botfall_world.py).
//
// engine run b27 found no way: "no deadly drop by steps he jumps for sure (4519 cells, 10561 probes)", then "no deadly
// drop within 260 m ... (4533 cells, 10610 probes): no fall to show". Nothing closes the arena (the play area's walls
// stand on its outer edge only, the glasswater's 65 props stand in a ring round JS (0, -405)). The search never left
// the ice. Its probe asked for his body's room 3 cm over the ground it met, and a capsule 3 cm over a slope is in the
// slope from 29 degrees up: the story's own path comes down to the lake at 30 degrees (7 m down in 12, JS z -288 to
// -300), so every cell across the gorge's mouth read "no room". Tests/LGBotFallWorld.h asks the engine's three queries
// of the level file (the terrain's triangles, every hull in its place, the play area's walls, the arena's props) and
// gives b27's numbers with that rule: 4614 cells, 10654 probes, none past JS z -302. Three changes:
//   - the room for his body is asked BodyUpCm over the ground, the height the sweep already used (he steps 35 cm and
//     walks slopes to 50 degrees: 20 cm of rise under his capsule's foot);
//   - ground 16 m down that has no room to stand (the foot of a chasm's own wall, 23 m under the third chasm's rim on
//     every cell of it) is as deadly as ground that has: Deadly() takes a Blocked probe's depth;
//   - when neither look finds a walk, a third (ELook::Set) goes by the ground alone: the second look's steps, through
//     cells with no room for his body, with no sweep on the way. It finds the nearest deadly edge with a clear approach
//     for the bot to set him down at (LGSolid::Place, said, counted as a teleport); he still walks off it himself. Its
//     steps are a walk's on purpose: with steps to 9 m it took the top of a shore rock 20 m over the ice, 60 m off,
//     where the respawn by the gap would leave him with no way down but the same fall. With b27's rule it finds the
//     third chasm's rim, as the walk does with the room asked right.
#pragma once

#include "LGCore/LGFall.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <functional>
#include <queue>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace LGCore
{
	namespace BotFall
	{
		constexpr float CellCm = 200.f;
		constexpr int RadiusCells = 130;       // 260 m each way from where he stands when it starts
		constexpr float OverStepCm = 40.f;     // a probe starts this far over the highest step up from the ground it is walked to from
		constexpr float DownCm = 3000.f;       // and looks this far under it; nothing there is Void
		constexpr float StepUpCm = 240.f;      // the most the ground rises from one cell to the next (a held jump tops 2.25 m, FJump's 3.1)
		constexpr float StepUpHighCm = 330.f;  // and in a second look when the first finds nothing: more than he may make, the set-down
		                                       // of WalkLimitS behind it
		constexpr float StepDownCm = 350.f;    // and falls: a hop down under the hard landing's 4 m (LGFall.h HardLandM)
		constexpr float BodyUpCm = 30.f;       // his body's room on the ground a probe meets, and on the way between two cells, is asked this
		                                       // far over the ground (asked 3 cm over it, the path's own 30 degree slope had none)
		constexpr float LevelCm = 120.f;       // the fall tour's approach: the two cells behind the edge within this
		constexpr float RimCm = 50.f;          // the rim's break may stand this much over the edge's own cell
		constexpr float MarginM = 3.f;         // deadly: LethalDropM and this more (the fall tour's 13.1 m edge_1 left him alive)
		constexpr int DropCells = 3;           // cells with no floor beyond the edge (6 m, the fall tour's two 3 m cells)
		constexpr int ProbesPerTick = 400;     // traces a game frame spends on it; the bot kites on while it looks
		constexpr int MaxPops = 60000;
		constexpr float WaypointCm = 120.f;    // a cell of the way reached
		constexpr float OffPathCm = 600.f;     // knocked further off the way than this: the way is looked for again
		constexpr int Replans = 6;
		constexpr float WalkLimitS = 90.f;     // then he is set down on the approach, as the fall tour sets him (said, counted)
		constexpr float OverLimitS = 6.f;      // walking off the edge and still on his feet: that edge is no good
		constexpr float AliveAfterS = 1.f;     // down on his feet this long after leaving the ground, and not dying: he lived
		constexpr int Tries = 3;               // edges tried before it gives up
		constexpr float BackNearCm = 300.f;    // the walk back ends this near where the walk out began
		constexpr float BackLimitS = 120.f;

		// what a probe meets: ground he stands on (its height), a slope he cannot (normal under 0.7, the fall tour's), nothing
		// within DownCm, rock where it starts or no room for his body on the ground it meets, a cell outside the play area
		enum class EKind : uint8_t { Ground, Steep, Void, Blocked, Outside };
		struct FProbe
		{
			EKind Kind = EKind::Void;
			float ZCm = 0.f;
		};
		inline FProbe Ground(float ZCm) { return { EKind::Ground, ZCm }; }

		inline bool StepOk(float FromZCm, const FProbe& To, float UpCm = StepUpCm) { return To.Kind == EKind::Ground && To.ZCm - FromZCm <= UpCm && FromZCm - To.ZCm <= StepDownCm; }
		// what a step costs: 10 a cell, 14 a diagonal one, more for a ledge up (a jump) or down over 1.5 m (37 degrees: less is a
		// slope he walks)
		inline int StepCost(float FromZCm, float ToZCm, bool bDiagonal)
		{
			const float Rise = ToZCm - FromZCm;
			return (bDiagonal ? 14 : 10) + (Rise > 150.f ? 15 : Rise < -150.f ? 5 : 0);
		}
		// a fall from FromZCm onto this kills him (no ground within DownCm counts: past 30 m, the void or the kill height).
		// Ground that far down with no room to stand on it kills as well (a Blocked probe gives the ground it met, or its own
		// start when that was in rock, which is over him and never this deep)
		inline bool Deadly(float FromZCm, const FProbe& Below)
		{
			return Below.Kind == EKind::Void || ((Below.Kind == EKind::Ground || Below.Kind == EKind::Steep || Below.Kind == EKind::Blocked) && Below.ZCm <= FromZCm - (Fall::LethalDropM + MarginM) * 100.f);
		}
		// nothing there he stays up on: deadly, or a face too steep to stand on, his height or lower (the break of a chasm's
		// rim: he goes off it). The fall counts from the last ground he stood on (LGCharacter's PeakZ)
		inline bool NoFloor(float FromZCm, const FProbe& Below) { return Deadly(FromZCm, Below) || (Below.Kind == EKind::Steep && Below.ZCm <= FromZCm + RimCm); }
		// -devBotFallAt=<s>: s seconds into a boss fight (the bot's own clock from its first look at the boss); under 0: off
		inline bool Due(float FightS, float AtS) { return AtS >= 0.f && FightS >= AtS; }

		// the bot's steps. Armed: waits for the fight's second; Scan: the search runs (the bot kites on); Walk: the way to the
		// edge; Over: on the edge, walking off it; Dying: the fall death, until the respawn; Back: the way walked back to
		// where it began (the respawn by the gap leaves him on the rim, 150 m from the arena); Done: kiting as before
		enum class EPhase : uint8_t { Off, Armed, Scan, Walk, Over, Dying, Back, Done };
		inline const char* Name(EPhase P)
		{
			switch (P)
			{
			case EPhase::Off: return "off";
			case EPhase::Armed: return "armed";
			case EPhase::Scan: return "scan";
			case EPhase::Walk: return "walk";
			case EPhase::Over: return "over";
			case EPhase::Dying: return "dying";
			case EPhase::Back: return "back";
			case EPhase::Done: return "done";
			}
			return "?";
		}
		// the bot drives Arin itself in these (the kite and its 75 s end wait)
		inline bool Drives(EPhase P) { return P == EPhase::Walk || P == EPhase::Over || P == EPhase::Dying || P == EPhase::Back; }
		inline bool HoldsKiteEnd(EPhase P) { return P == EPhase::Scan || Drives(P); }
		// on the edge: off it and down on his feet AliveAfterS, not dying (a ledge under it); or OverLimitS walking into it
		// and never off the ground (a lip, a wall the grid did not see)
		inline bool LandedAlive(bool bLeftGround, bool bOnGround, bool bDying, float OnGroundS) { return bLeftGround && bOnGround && !bDying && OnGroundS >= AliveAfterS; }
		inline bool EdgeRefused(bool bLeftGround, float OverS) { return !bLeftGround && OverS >= OverLimitS; }
		// the cell of a way nearest (X, Y) within MaxCm, or -1 (Xs, Ys: the way's cells, cm)
		inline int NearestOnWay(const std::vector<float>& Xs, const std::vector<float>& Ys, float X, float Y, float MaxCm)
		{
			int Best = -1;
			float BestD = MaxCm * MaxCm;
			for (size_t I = 0; I < Xs.size() && I < Ys.size(); ++I)
			{
				const float D = (Xs[I] - X) * (Xs[I] - X) + (Ys[I] - Y) * (Ys[I] - Y);
				if (D <= BestD) { BestD = D; Best = static_cast<int>(I); }
			}
			return Best;
		}

		// the jump up a ledge on the way: the first press held (a tap tops 1.6 m, a hold 2.25), Ember Step pressed at the top
		// (+1.2 m) and let go at once (held, it would glide, and a glide's height is no fall: LGCharacter), over on the ground
		constexpr float JumpRiseCm = 35.f;     // CharacterMovement's MaxStepHeight: a lower ledge is walked up
		constexpr float JumpNearCm = 320.f, JumpSlowCms = 120.f, JumpBlockedS = 0.2f, JumpAnywayS = 0.6f;
		constexpr float JumpHoldS = 0.32f, DoubleFromS = 0.35f, DoubleTopCms = 150.f, TapS = 0.07f, JumpGiveUpS = 2.5f;
		constexpr int JumpTries = 4;           // at one place; then the bot's own stuck hop
		// stopped on the way by a ledge near and over him; or by something lower that stops him longer (a rock between two cells)
		inline bool WantsJump(float RiseCm, float DistCm, float SpeedCms, float BlockedS) { return DistCm < JumpNearCm && SpeedCms < JumpSlowCms && BlockedS >= (RiseCm > JumpRiseCm ? JumpBlockedS : JumpAnywayS); }
		enum class EKey : uint8_t { None, Press, Release };
		struct FJump
		{
			float T = -1.f, DoubleT = -1.f;
			bool bHeld = false, bDoubled = false, bAirborne = false;
			bool Active() const { return T >= 0.f; }
			void Begin() { *this = FJump(); T = 0.f; }
			// one frame: his vertical speed (cm/s), whether he stands on the ground; what to do with the jump key
			EKey Step(float Dt, float VzCms, bool bOnGround)
			{
				if (!Active()) return EKey::None;
				if (T == 0.f) { T = 1e-4f; bHeld = true; return EKey::Press; }
				T += Dt;
				bAirborne = bAirborne || !bOnGround;
				if (bHeld && (bDoubled ? T - DoubleT >= TapS : T >= JumpHoldS)) { bHeld = false; return EKey::Release; }
				if (!bHeld && !bDoubled && bAirborne && !bOnGround && T >= DoubleFromS && VzCms <= DoubleTopCms) { bDoubled = bHeld = true; DoubleT = T; return EKey::Press; }
				if (T >= JumpGiveUpS || (bAirborne && bOnGround)) { const bool bLetGo = bHeld; *this = FJump(); if (bLetGo) return EKey::Release; }
				return EKey::None;
			}
		};

		constexpr int DX[4] = { 1, -1, 0, 0 }, DY[4] = { 0, 0, 1, -1 };

		// the three looks. Sure: steps he jumps for sure; High: steps to StepUpHighCm, more than he may make (the set-down of
		// WalkLimitS is behind it); Set: the second look's steps by the ground alone (through cells with no room for his
		// body, no sweep between two cells), for a set-down on the edge's approach
		enum class ELook : uint8_t { Sure, High, Set };
		inline ELook NextLook(ELook L) { return L == ELook::Sure ? ELook::High : ELook::Set; }

		// the edge found: its cell (X, Y from his start cell), the way off it (DX[Dir], DY[Dir]), its ground, the drop
		// (cm; -1 for no ground under it), the two cells behind it and their ground, and the walk to it
		struct FEdge
		{
			int X = 0, Y = 0, Dir = 0;
			float ZCm = 0.f, DropCm = -1.f;
			int B1X = 0, B1Y = 0, B2X = 0, B2Y = 0;
			float B1ZCm = 0.f, B2ZCm = 0.f;
			int Cost = 0; // StepCost: 10 a cell, 14 a diagonal one, more for a jump up or a hop down
		};

		class FSearch
		{
		public:
			enum class EState : uint8_t { Idle, Searching, Found, None };

			explicit FSearch(int InRadius = RadiusCells) : Radius(InRadius), Side(2 * InRadius + 1) {}

			// from his own cell (0, 0) and the ground under him. (OX, OY): that cell on the world's own grid of CellCm, so an edge
			// that refused him is the same edge in a search begun from another cell
			void Start(float StartZCm, int InOX = 0, int InOY = 0, ELook InLook = ELook::Sure)
			{
				Mode = InLook;
				OX = InOX;
				OY = InOY;
				const size_t N = static_cast<size_t>(Side) * static_cast<size_t>(Side);
				Cost.assign(N, INT_MAX);
				Prev.assign(N, -1);
				Z.assign(N, 0.f);
				Done.assign(N, 0);
				Room.assign(N, 1);
				Cache.clear();
				Queue = decltype(Queue)();
				Pops = ProbesMade = Sweeps = 0;
				Edge = FEdge();
				const int S = Index(0, 0);
				Cost[S] = 0;
				Z[S] = StartZCm;
				Queue.push({ 0, S });
				State = EState::Searching;
			}
			// an edge that refused him (its cell in this search): never chosen again, by this search or the next one's
			void Exclude(int X, int Y, int Dir) { Bad.insert(Key(X + OX, Y + OY, Dir)); }
			bool Excluded(int X, int Y, int Dir) const { return Bad.count(Key(X + OX, Y + OY, Dir)) > 0; }

			ELook GetLook() const { return Mode; }
			bool IsHigh() const { return Mode == ELook::High; }
			bool IsSet() const { return Mode == ELook::Set; }
			float StepUp() const { return Mode == ELook::Sure ? StepUpCm : StepUpHighCm; }
			float ProbeUp() const { return StepUp() + OverStepCm; }

			// Probe(X, Y, FromZCm) -> FProbe, from ProbeUp() over it; Clear(FromX, FromY, FromZCm, ToX, ToY, ToZCm) -> bool (his body from the one
			// ground to the other, clear). Runs until about Budget new probes and sweeps are made (a cell's look is not cut in
			// two), the edge is found or nothing is left
			template <typename FProbeFn, typename FClearFn> EState Run(FProbeFn&& Probe, FClearFn&& Clear, int Budget)
			{
				const int Before = ProbesMade;
				while (State == EState::Searching && ProbesMade - Before < Budget)
				{
					if (Queue.empty() || Pops >= MaxPops) { State = EState::None; break; }
					const std::pair<int, int> Top = Queue.top();
					Queue.pop();
					const int I = Top.second;
					if (Done[static_cast<size_t>(I)] || Top.first != Cost[static_cast<size_t>(I)]) continue;
					Done[static_cast<size_t>(I)] = 1;
					++Pops;
					const int X = XOf(I), Y = YOf(I);
					const float H = Z[static_cast<size_t>(I)];
					if (Room[static_cast<size_t>(I)] && EdgeAt(Probe, Clear, X, Y, H)) { State = EState::Found; break; }
					// on: the eight cells round it, a diagonal only past two open sides
					FProbe Near[4];
					for (int K = 0; K < 4; ++K)
					{
						Near[K] = Look(Probe, X + DX[K], Y + DY[K], H);
						Relax(Clear, I, X + DX[K], Y + DY[K], H, Near[K], false);
					}
					for (int A = 0; A < 2; ++A)
						for (int B = 2; B < 4; ++B)
						{
							if (!Steps(H, Near[A]) || !Steps(H, Near[B])) continue;
							const FProbe D = Look(Probe, X + DX[A], Y + DY[B], H);
							Relax(Clear, I, X + DX[A], Y + DY[B], H, D, true);
						}
				}
				return State;
			}

			EState GetState() const { return State; }
			const FEdge& Found() const { return Edge; }
			int GetPops() const { return Pops; }
			int GetProbes() const { return ProbesMade; }
			int GetSweeps() const { return Sweeps; }
			bool Reached(int X, int Y) const { return In(X, Y) && Cost[static_cast<size_t>(Index(X, Y))] != INT_MAX; }
			int CostOf(int X, int Y) const { return In(X, Y) ? Cost[static_cast<size_t>(Index(X, Y))] : INT_MAX; }
			float GroundOf(int X, int Y) const { return In(X, Y) ? Z[static_cast<size_t>(Index(X, Y))] : 0.f; }

			// the cells from his start to (X, Y), the start first; empty when it was never reached
			std::vector<std::pair<int, int>> WayTo(int X, int Y) const
			{
				std::vector<std::pair<int, int>> Out;
				if (!Reached(X, Y)) return Out;
				for (int I = Index(X, Y); I >= 0; I = Prev[static_cast<size_t>(I)]) Out.push_back({ XOf(I), YOf(I) });
				std::reverse(Out.begin(), Out.end());
				return Out;
			}
			// the walk to the edge found: to the second cell behind it and over the first up to the edge (he comes up to it
			// straight, the fall tour's two level cells) when the way there does not go over the edge itself, else to the first,
			// else straight to the edge
			std::vector<std::pair<int, int>> Walk() const
			{
				if (State != EState::Found) return {};
				const FEdge& E = Edge;
				const std::pair<int, int> At(E.X, E.Y), B1(E.B1X, E.B1Y), B2(E.B2X, E.B2Y);
				auto Past = [&](const std::vector<std::pair<int, int>>& W) { return std::find(W.begin(), W.end(), At) != W.end(); };
				std::vector<std::pair<int, int>> Out = WayTo(E.B2X, E.B2Y);
				if (!Out.empty() && !Past(Out)) { if (Out.back() != B1) Out.push_back(B1); Out.push_back(At); return Out; }
				Out = WayTo(E.B1X, E.B1Y);
				if (!Out.empty() && !Past(Out)) { Out.push_back(At); return Out; }
				return WayTo(E.X, E.Y);
			}
			// the ground of a cell of Walk(): its own, or the approach's for the two cells behind the edge
			float WalkZ(int X, int Y) const
			{
				if (X == Edge.B1X && Y == Edge.B1Y) return Edge.B1ZCm;
				if (X == Edge.B2X && Y == Edge.B2Y && !Reached(X, Y)) return Edge.B2ZCm;
				return GroundOf(X, Y);
			}

		private:
			int Radius, Side;
			EState State = EState::Idle;
			std::vector<int> Cost, Prev;
			std::vector<float> Z;
			std::vector<uint8_t> Done, Room; // Room: 0 for a cell the third look went through with no room for his body
			std::priority_queue<std::pair<int, int>, std::vector<std::pair<int, int>>, std::greater<std::pair<int, int>>> Queue;
			std::unordered_map<long long, FProbe> Cache;
			std::unordered_set<long long> Bad;
			int OX = 0, OY = 0;
			int Pops = 0, ProbesMade = 0, Sweeps = 0;
			ELook Mode = ELook::Sure;
			FEdge Edge;

			bool In(int X, int Y) const { return X >= -Radius && X <= Radius && Y >= -Radius && Y <= Radius; }
			int Index(int X, int Y) const { return (Y + Radius) * Side + (X + Radius); }
			int XOf(int I) const { return I % Side - Radius; }
			int YOf(int I) const { return I / Side - Radius; }
			static long long Key(int X, int Y, int Dir) { return (static_cast<long long>(X + 32768) << 34) | (static_cast<long long>(Y + 32768) << 2) | Dir; }

			// one probe, kept by the cell and the half metre it was made from (a flat lake is looked at once a cell)
			template <typename FProbeFn> FProbe Look(FProbeFn&& Probe, int X, int Y, float FromZCm)
			{
				if (!In(X, Y)) return { EKind::Outside, 0.f };
				const long long K = (static_cast<long long>(Index(X, Y)) << 24) ^ static_cast<long long>(static_cast<int>(std::floor(FromZCm / 50.f)) + (1 << 23));
				const auto It = Cache.find(K);
				if (It != Cache.end()) return It->second;
				++ProbesMade;
				const FProbe P = Probe(X, Y, FromZCm);
				Cache.emplace(K, P);
				return P;
			}
			template <typename FClearFn> bool Sweep(FClearFn&& Clear, int X0, int Y0, float Z0, int X1, int Y1, float Z1)
			{
				++Sweeps;
				++ProbesMade;
				return Clear(X0, Y0, Z0, X1, Y1, Z1);
			}
			// a step the look takes: ground within its step up and a hop down; the third look also goes through ground with no
			// room for his body (Blocked, the ground it met: a start in rock reads over its step up)
			bool Steps(float FromZCm, const FProbe& P) const
			{
				if (StepOk(FromZCm, P, StepUp())) return true;
				return Mode == ELook::Set && P.Kind == EKind::Blocked && P.ZCm - FromZCm <= StepUp() && FromZCm - P.ZCm <= StepDownCm;
			}
			template <typename FClearFn> void Relax(FClearFn&& Clear, int From, int X, int Y, float FromZCm, const FProbe& P, bool bDiagonal)
			{
				if (!In(X, Y) || !Steps(FromZCm, P)) return;
				const size_t I = static_cast<size_t>(Index(X, Y));
				if (Done[I]) return;
				const int C = Cost[static_cast<size_t>(From)] + StepCost(FromZCm, P.ZCm, bDiagonal);
				if (C >= Cost[I]) return;
				if (Mode != ELook::Set && !Sweep(Clear, XOf(From), YOf(From), FromZCm, X, Y, P.ZCm)) return;
				Cost[I] = C;
				Prev[I] = From;
				Z[I] = P.ZCm;
				Room[I] = P.Kind == EKind::Ground ? 1 : 0;
				Queue.push({ C, static_cast<int>(I) });
			}
			// a deadly edge at (X, Y) on one of the four ways: DropCells cells with no floor beyond (the last deadly, one of the
			// others at most a face too steep) that his body goes out over clear (a probe started inside a wall of the ground's
			// sheet saw nothing under it), two level cells behind it that he walks over to it
			template <typename FProbeFn, typename FClearFn> bool EdgeAt(FProbeFn&& Probe, FClearFn&& Clear, int X, int Y, float H)
			{
				for (int K = 0; K < 4; ++K)
				{
					if (Excluded(X, Y, K)) continue;
					bool bDrop = true, bLast = false;
					int Faces = 0;
					float Drop = -1.f;
					for (int S = 1; S <= DropCells && bDrop; ++S)
					{
						const FProbe P = Look(Probe, X + S * DX[K], Y + S * DY[K], H);
						bLast = Deadly(H, P);
						bDrop = NoFloor(H, P);
						if (bDrop && !bLast) ++Faces;
						if (bLast && P.Kind != EKind::Void) Drop = std::max(Drop, H - P.ZCm);
					}
					if (!bDrop || !bLast || Faces > 1) continue;
					const FProbe B1 = Look(Probe, X - DX[K], Y - DY[K], H);
					if (B1.Kind != EKind::Ground || std::fabs(B1.ZCm - H) > LevelCm) continue;
					const FProbe B2 = Look(Probe, X - 2 * DX[K], Y - 2 * DY[K], B1.ZCm);
					if (B2.Kind != EKind::Ground || std::fabs(B2.ZCm - B1.ZCm) > LevelCm) continue;
					if (!Sweep(Clear, X, Y, H, X + 2 * DX[K], Y + 2 * DY[K], H) || !Sweep(Clear, X - 2 * DX[K], Y - 2 * DY[K], B2.ZCm, X - DX[K], Y - DY[K], B1.ZCm)
						|| !Sweep(Clear, X - DX[K], Y - DY[K], B1.ZCm, X, Y, H)) continue;
					Edge.X = X; Edge.Y = Y; Edge.Dir = K; Edge.ZCm = H; Edge.DropCm = Drop;
					Edge.B1X = X - DX[K]; Edge.B1Y = Y - DY[K]; Edge.B1ZCm = B1.ZCm;
					Edge.B2X = X - 2 * DX[K]; Edge.B2Y = Y - 2 * DY[K]; Edge.B2ZCm = B2.ZCm;
					Edge.Cost = CostOf(X, Y);
					return true;
				}
				return false;
			}
		};
	}
}
