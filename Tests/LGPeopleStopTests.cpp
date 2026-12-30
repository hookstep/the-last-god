// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Arin walked into the people of the story (LGCore/LGPeopleStop.h) by a small copy of his own movement (its acceleration,
// friction and pace), at 10, 30 and 60 pictures a second: he stops, slides past, goes round, is eased out, and is never locked in. Then
// that the game asks the rule where it must (LGPeopleStopRuntime.cpp and its callers).
// Run by Tests/run-tests.sh: people-stop-tests <ue5>.
#include "LGCore/LGPeopleStop.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace PS = LGCore::PeopleStop;
using PS::FPt;

static int GChecks = 0, GFailed = 0;
static void Check(bool bOk, const std::string& What)
{
	++GChecks;
	if (!bOk) { ++GFailed; std::printf("FAIL: %s\n", What.c_str()); }
}

namespace
{
	constexpr double Pi = 3.14159265358979323846, His = 38.0;
	std::string Num(double V) { char B[32]; std::snprintf(B, sizeof(B), "%.1f", V); return B; }
	double Far(FPt A, FPt B) { return std::hypot(A.X - B.X, A.Y - B.Y); }
	struct FWall { double Nx, Ny, D; };   // open where Nx x + Ny y >= D

	struct FSim : PS::FWorld
	{
		std::vector<PS::FBody> People;
		std::vector<FWall> Walls;
		std::vector<PS::FBody> Things;        // furniture: round, never gives way
		PS::FRule Rule;
		FPt At, Vel;
		double Fps = 60.0, Pace = 590.0, T = 0.0;
		double Least = 1e9, MostStep = 0.0, MostDeep = 0.0, MostTurn = 0.0;
		int Touched = 0, Gave = 0;
		bool bFirst = true;

		bool Clear(FPt P) const { for (const FWall& W : Walls) if (W.Nx * P.X + W.Ny * P.Y < W.D + His - 0.01) return false; for (const PS::FBody& B : Things) if (Far(P, B.At) < B.Round - 0.01) return false; return true; }
		bool Open(FPt A, FPt B) const override { for (int K = 0; K <= 20; ++K) if (!Clear({ A.X + (B.X - A.X) * K / 20.0, A.Y + (B.Y - A.Y) * K / 20.0 })) return false; return true; }
		void Frame(FPt Stick)
		{
			const double Dt = 1.0 / Fps;
			// his own movement (CharacterMovement's: friction turns the speed to the stick, then the acceleration)
			const double S = std::hypot(Stick.X, Stick.Y), Speed = std::hypot(Vel.X, Vel.Y);
			if (S > 0.01)
			{
				const double K = std::min(Dt * 8.0, 1.0);
				Vel = { Vel.X - (Vel.X - Stick.X / S * Speed) * K + Stick.X * 3000.0 * Dt, Vel.Y - (Vel.Y - Stick.Y / S * Speed) * K + Stick.Y * 3000.0 * Dt };
				const double V = std::hypot(Vel.X, Vel.Y);
				if (V > Pace) Vel = { Vel.X * Pace / V, Vel.Y * Pace / V };
			}
			else { const double V = std::max(0.0, Speed - 3600.0 * Dt); Vel = Speed > 0.0 ? FPt{ Vel.X / Speed * V, Vel.Y / Speed * V } : FPt(); }
			FPt Now{ At.X + Vel.X * Dt, At.Y + Vel.Y * Dt };
			for (const FWall& W : Walls)
				if (const double In = W.D + His - (W.Nx * Now.X + W.Ny * Now.Y); In > 0.0) { Now.X += W.Nx * In; Now.Y += W.Ny * In; }
			for (const PS::FBody& B : Things)
				if (const double F = Far(Now, B.At); F < B.Round && F > 0.01) { Now.X = B.At.X + (Now.X - B.At.X) / F * B.Round; Now.Y = B.At.Y + (Now.Y - B.At.Y) / F * B.Round; }
			for (PS::FBody& B : People) { B.At.X += B.Vel.X * Dt; B.At.Y += B.Vel.Y * Dt; }
			PS::FIn I;
			I.Was = At; I.Now = Now; I.Vel = Vel; I.Stick = Stick; I.PaceCmS = Pace; I.Dt = Dt;
			I.Bodies = People.data(); I.Num = static_cast<int>(People.size()); I.World = this;
			const PS::FOut O = Rule.Step(I);
			// (as the runtime puts him: a place in a wall is not taken, he stays where the last frame had him)
			const FPt Put = Clear(O.At) ? O.At : At;
			const double Step = Far(Put, At);
			MostStep = std::max(MostStep, Step);
			for (const PS::FBody& B : People)
			{
				Least = std::min(Least, Far(Put, B.At));
				if (Rule.Stage(B.Id) == 0) MostDeep = std::max(MostDeep, B.Round - Far(Put, B.At));
			}
			Touched += O.Touched >= 0; Gave += O.Gave >= 0;
			At = Put; Vel = O.Vel; T += Dt;
		}
		void Run(FPt Stick, double S) { const int N = static_cast<int>(std::lround(S * Fps)); for (int K = 0; K < N; ++K) Frame(Stick); }
	};
	PS::FBody Man(int Id, double X, double Y) { PS::FBody B; B.Id = Id; B.At = { X, Y }; return B; }
	std::string Read(const std::string& Path) { std::ifstream F(Path); std::stringstream S; S << F.rdbuf(); return S.str(); }
}

int main(int Argc, char** Argv)
{
	using LGCore::PeopleStop::Meets; using LGCore::PeopleStop::Upright;
	// different heights: Arin's soles at 0, his crown at 192
	Check(Meets(0, 180, 0, 192), "one on the same ground is met");
	Check(Meets(30, 210, 0, 192) && Meets(-30, 150, 0, 192), "and one a step higher or lower");
	Check(!Meets(192, 372, 0, 192) && !Meets(300, 480, 0, 192), "one on the roof above him is not");
	Check(!Meets(-180, 0, 0, 192) && !Meets(-4000, -3820, 0, 192), "nor one under his feet, nor a body kept under the world");
	Check(!Meets(0, 180, 150, 342), "nor one he has jumped over");
	Check(Upright(0, 180, 166, 95, 1) && Upright(0, 120, 106, 45, 1), "one who stands or sits is a person to stop at");
	Check(!Upright(0, 40, 20, 15, 1) && !Upright(0, 60, 46, 35, 1), "one who lies there is not");
	Check(Upright(0, 126, 116, 66, 0.7) && !Upright(0, 40, 30, 10, 0.7), "and a child by its own size");
	for (const double Fps : { 10.0, 30.0, 60.0 })
	{
		const std::string At = " at " + Num(Fps) + " pictures a second";
		{
			// straight on: he stops, and stands still there
			FSim S; S.Fps = Fps; S.People = { Man(1, 200, 0) };
			double T = 0.0;
			while (S.Touched == 0 && T < 2.0) { S.Frame({ 1, 0 }); T += 1.0 / Fps; }
			Check(S.Touched == 1 && std::fabs(Far(S.At, S.People[0].At) - 68.0) < 0.1, "straight on he stops at the person's round" + At + ", " + Num(Far(S.At, S.People[0].At)));
			Check(std::hypot(S.Vel.X, S.Vel.Y) < 1.0, "and his speed is gone" + At);
			const FPt Stood = S.At;
			S.Run({ 1, 0 }, 0.25);
			Check(Far(S.At, Stood) < 0.1, "he does not tremble there" + At + ", " + Num(Far(S.At, Stood)));
			S.Run({ 0, 0 }, 1.0);
			Check(Far(S.At, Stood) < 0.1, "nor when the stick is let go" + At);
			S.Run({ -1, 0 }, 0.5);
			Check(Far(S.At, S.People[0].At) > 150.0, "and he walks away at once" + At);
		}
		{
			// held on: he goes round, never through
			FSim S; S.Fps = Fps; S.People = { Man(1, 200, 0) };
			S.Run({ 1, 0 }, 2.2);
			Check(S.At.X > 300.0 && S.Gave == 0 && S.MostDeep < 2.0, "the stick held on he goes round the person" + At + ", x " + Num(S.At.X) + ", " + Num(S.MostDeep) + " cm deep");
		}
		for (const double Side : { -1.0, 1.0 })
		{
			// a bench at the person's shoulder, on either side: he goes round by the other (Saska in part 2, Edrun in part 10: he ran into it and stayed)
			FSim S; S.Fps = Fps; S.People = { Man(1, 200, 0) };
			for (int K = 0; K < 8; ++K) { S.Things.push_back(Man(0, 285, Side * (45 + K * 40))); S.Things.back().Round = 58.0; }
			S.Run({ 1, 0 }, 3.0);
			Check(S.At.X > 320.0 && S.Gave == 0 && S.MostDeep < 2.0, "a bench beside the person: he goes round on the other side" + At + ", x " + Num(S.At.X) + ", y " + Num(S.At.Y));
		}
		for (const double Off : { 20.0, 40.0, 60.0 })
		{
			FSim S; S.Fps = Fps; S.People = { Man(1, 200, Off) };
			S.Run({ 1, 0 }, 1.3);
			Check(S.At.X > 270.0 && S.At.Y < 0.0 && S.MostDeep < 2.0 && S.Gave == 0, "off to the side by " + Num(Off) + " he slides past" + At + ", x " + Num(S.At.X));
		}
		for (int K = 0; K < 16; ++K)
			for (const double Off : { 0.0, 7.0, -33.0 })
				for (const double Pace : { 160.0, 590.0, 740.0 })
				{
					const double A = K * Pi / 8.0;
					const FPt W{ std::cos(A), std::sin(A) };
					FSim S; S.Fps = Fps; S.Pace = Pace; S.People = { Man(1, 500, -300) };
					S.At = { 500 - W.X * 220.0 - W.Y * Off, -300 - W.Y * 220.0 + W.X * Off };
					S.Run(W, 6.0);
					const double On = (S.At.X - 500) * W.X + (S.At.Y + 300) * W.Y;
					Check(S.MostDeep < 2.0 && S.Gave == 0, "from side " + std::to_string(K) + " never deeper than 2 cm" + At + ": " + Num(S.MostDeep));
					Check(On > 100.0, "from side " + std::to_string(K) + " he gets by" + At + ", pace " + Num(Pace) + ": " + Num(On));
				}
		for (const double Deep : { 5.0, 30.0, 60.0, 68.0 })
		{
			// an overlap that is there: eased out
			FSim S; S.Fps = Fps; S.People = { Man(1, 100, 100) };
			S.At = { 100 + (68.0 - Deep) * 0.6, 100 + (68.0 - Deep) * 0.8 };
			S.Run({ 0, 0 }, Fps < 20.0 ? 1.4 : 0.45);
			Check(std::fabs(Far(S.At, S.People[0].At) - 68.0) < 0.1, Num(Deep) + " cm of overlap are gone" + At + ", " + Num(Far(S.At, S.People[0].At)));
			Check(S.MostStep <= 6.0, "by no step over 6 cm" + At + ": " + Num(S.MostStep));
		}
		{
			// and with a wall behind him he stays where he is, still, and can walk off
			FSim S; S.Fps = Fps; S.People = { Man(1, 0, 0) }; S.Walls = { { -1, 0, -90 } };
			S.At = { 45, 0 };
			S.Run({ 0, 0 }, 1.0);
			Check(S.At.X <= 52.01 && S.Clear(S.At) && S.MostStep <= 6.0, "a wall behind him: he is not pushed into it" + At);
			S.Run({ 0, 1 }, 1.5);
			Check(S.At.Y > 200.0, "and he walks off between wall and person" + At + ", y " + Num(S.At.Y));
		}
		{
			// a passage no wider than the person's round: the person gives way
			FSim S; S.Fps = Fps; S.People = { Man(1, 200, 0) }; S.Walls = { { 0, 1, -60 }, { 0, -1, -60 } };
			S.Run({ 1, 0 }, 1.0);
			Check(S.At.X < 140.0 && S.Gave == 0, "in a narrow passage he is stopped first" + At + ", x " + Num(S.At.X));
			S.Run({ 1, 0 }, 1.0);
			Check(S.At.X < 140.0 && S.Gave == 0, "nor is anybody run through by leaning on them for two seconds" + At + ", x " + Num(S.At.X));
			S.Run({ 1, 0 }, 2.9);
			Check(S.At.X > 290.0 && S.Gave == 1, "then the person gives way" + At + ", x " + Num(S.At.X));
			S.Run({ -1, 0 }, 0.4);
			Check(S.Rule.Stage(1) == 0 && S.At.X > 267.0, "and stops him again once he was clear" + At + ", x " + Num(S.At.X));
		}
		{
			// let go inside one who gave way: eased out
			FSim S; S.Fps = Fps; S.People = { Man(1, 200, 0) }; S.Walls = { { 0, 1, -60 }, { 0, -1, -60 } };
			while (S.Gave == 0 && S.T < 4.0) S.Frame({ 1, 0 });
			S.Run({ 1, 0 }, 0.2);
			S.Run({ 0, 0 }, 1.8);
			Check(Far(S.At, S.People[0].At) > 67.0, "the stick let go inside a person he is eased out" + At + ", " + Num(Far(S.At, S.People[0].At)));
		}
		for (const double Gap : { 60.0, 80.0, 100.0, 130.0 })
			for (const bool bWalled : { false, true })
			{
				// two side by side, no room for him between them
				FSim S; S.Fps = Fps; S.People = { Man(1, 200, -Gap / 2), Man(2, 200, Gap / 2) };
				if (bWalled) S.Walls = { { 0, 1, -Gap / 2 - 40 }, { 0, -1, -Gap / 2 - 40 } };
				S.Run({ 1, 0 }, 0.6);
				const FPt Stood = S.At;
				S.Frame({ 1, 0 }); S.Frame({ 1, 0 });
				Check(Far(S.At, Stood) < 2.0 * 590.0 / Fps * 0.35 + 0.1 && (S.Rule.Rounds() || Far(S.At, Stood) < 0.6), "between two he stands still or goes round" + At + ", " + Num(Far(S.At, Stood)));
				double T = 0.0;
				while (S.At.X < 280.0 && T < 6.0) { S.Frame({ 1, 0 }); T += 1.0 / Fps; }
				Check(T < 4.0, "two people " + Num(Gap) + " cm apart" + (bWalled ? ", walls beside them," : "") + " do not hold him for good" + At + ": " + Num(T) + " s");
				Check(S.MostDeep < 2.0, "and until they give way he is in neither" + At + ": " + Num(S.MostDeep));
			}
		{
			// a goal inside the person (a mark on the same spot): he gets there
			FSim S; S.Fps = Fps; S.People = { Man(1, 200, 0) };
			double T = 0.0;
			while (Far(S.At, { 200, 0 }) > (Fps < 20.0 ? 35.0 : 20.0) && T < 6.0)   // (ten pictures a second: 59 cm a step)
			 { const double L = Far(S.At, { 200, 0 }); S.Frame({ (200 - S.At.X) / L, -S.At.Y / L }); T += 1.0 / Fps; }
			Check(T < 4.0, "a mark on the person's own spot can be reached" + At + ": " + Num(T) + " s");
		}
		{
			// one who walks into him passes him: he is not carried along
			FSim S; S.Fps = Fps; S.People = { Man(1, 0, 5) };
			S.People[0].Vel = { 140, 0 }; S.People[0].bWalks = true; S.At = { 200, 0 };
			S.Run({ 0, 0 }, 3.0);
			Check(Far(S.At, { 200, 0 }) < 0.1, "a walker passes him and does not take him along" + At + ", " + Num(Far(S.At, { 200, 0 })));
		}
		for (const double Off : { 0.0, 6.0, 30.0 })
		{
			// a companion steps back into him while he is pushed that way: neither goes through the other
			FSim S; S.Fps = Fps; S.People = { Man(1, 260, Off) };
			S.People[0].Vel = { -140, 0 }; S.People[0].bWalks = true;
			S.Run({ 1, 0 }, 1.6);
			Check(S.Least > 50.0, "one who walks into him while he is pushed is not run through" + At + ", off " + Num(Off) + ": " + Num(S.Least) + " cm");
		}
		{
			// behind one who walks: at his pace, not through him
			FSim S; S.Fps = Fps; S.People = { Man(1, 200, 0) };
			S.People[0].Vel = { 140, 0 }; S.People[0].bWalks = true;
			S.Run({ 1, 0 }, 1.5);
			Check(S.MostDeep < 2.0 && S.At.X > 250.0, "behind a walker he keeps behind" + At + ", x " + Num(S.At.X) + ", " + Num(S.MostDeep) + " cm deep");
		}
		{
			// a step of the same frame (a roll of 3.3 m in 0.8 s): never out on the other side
			FSim S; S.Fps = Fps; S.People = { Man(1, 100, 0) };
			PS::FIn I; I.Was = { 0, 0 }; I.Now = { 160, 3 }; I.Bodies = S.People.data(); I.Num = 1;
			const PS::FOut O = S.Rule.Step(I);
			Check(O.At.X < 100.0 && Far(O.At, { 100, 0 }) > 67.9 && O.Touched < 0, "a long step ends before the person" + At + ", x " + Num(O.At.X));
		}
	}
	{
		// more people than the rule looks at, and none: nothing breaks
		FSim S;
		for (int K = 0; K < 14; ++K) S.People.push_back(Man(K + 1, 150 + 20.0 * K, (K % 3) * 50.0 - 50.0));
		S.Run({ 1, 0 }, 8.0);
		Check(std::isfinite(S.At.X) && S.At.X > 600.0, "through a crowd he gets in time, x " + Num(S.At.X));
		S.People.clear();
		S.Run({ 1, 0 }, 0.5);
		Check(S.Vel.X > 500.0, "alone he runs as ever");
	}

	// ---------------- the wiring
	const std::string Src = std::string(Argc > 1 ? Argv[1] : ".") + "/LastGod/Source/LastGod/Private/";
	const auto Has = [&](const char* File, const char* What) { return Read(Src + File).find(What) != std::string::npos; };
	Check(Has("LGCharacter.cpp", "ULGPeopleStop::Install(this);"), "Arin has the rule from the start");
	Check(Has("LGCharacter.cpp", "ULGPeopleStop::After(this);"), "and it is asked again after a roll's, a step's and a blow's own move");
	Check(Has("LGPeopleStopRuntime.cpp", "TEXT(\"lg.PeopleStop\"), 1,"), "the switch is there, and on");
	for (const char* Off : { "IsCinematic()", "IsSeized()", "IsHoldingAirPose()", "IsFinisherScene()", "IsFallDying()", "GetAttachParentActor()", "IsHidden()" })
		Check(Has("LGPeopleStopRuntime.cpp", Off), std::string("off while ") + Off);
	Check(!Has("LGPeopleStopRuntime.cpp", "SetCollision"), "no collision channel is touched");
	Check(Has("LGPeopleStopRuntime.cpp", "LGSolid::SweepTo("), "every move of it is swept");
	Check(Has("LGPeopleStopRuntime.cpp", "ALGBlackWater::Wets("), "the black water is no ground to be eased on to");
	Check(Has("LGPeopleStopRuntime.cpp", "Driver->AddTickPrerequisiteComponent(C)"), "his steps are taken from the speed the rule left him");
	Check(Has("LGPeopleStopRuntime.cpp", "!Out.bPushed && !PeopleFloor(A, Now, Feet, Z)"), "he does not slide along a person off an edge");
	Check(Has("LGChapter.cpp", "StartsWith(TEXT(\"SM_Coast_Seated\"))) ULGPeopleStop::Name("), "the seated dead of the coast are people too");
	std::printf("people stop: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
