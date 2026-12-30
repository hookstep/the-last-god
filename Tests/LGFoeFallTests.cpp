// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// a foe that falls into a chasm (LGCore/LGFoeFall.h). The rule, frame by frame at four frame rates and with hitches:
// an uppercut, a juggle and a jump down a step are nothing; thrown or run over the lip he is gone in the air or dead on
// landing; carried down, set down elsewhere, risen out of the snow or come into the world in the air he never is. Then its
// wiring in ALGEnemy. Run by Tests/run-tests.sh: foe-fall-tests <ue5>.
#include "LGCore/LGFoeFall.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>

namespace FF = LGCore::FoeFall;
using FF::EFoot;

static int GChecks = 0, GFailed = 0;
static void Check(bool bOk, const std::string& What)
{
	++GChecks;
	if (!bOk) { ++GFailed; std::printf("FAIL: %s\n", What.c_str()); }
}
static std::string ReadFile(const std::string& P) { std::ifstream F(P, std::ios::binary); std::stringstream S; S << F.rdbuf(); return S.str(); }
static bool Has(const std::string& Hay, const std::string& Needle) { return Hay.find(Needle) != std::string::npos; }
static std::string Body(const std::string& Src, const std::string& Sig)
{
	const size_t A = Src.find(Sig);
	if (A == std::string::npos) return std::string();
	const size_t B = Src.find("\n}\n", A);
	return Src.substr(A, B == std::string::npos ? std::string::npos : B - A);
}

// A body as the engine moves one: the movement's step first (its Landed too), then the foe's own frame
struct Sim
{
	double Z = 0.0, V = 0.0, G = 18.0, Floor = 0.0, Dt = 1.0 / 60.0;
	bool bAir = false;
	int Frame = 0;
	bool bHitches = false;
	FF::Watch W;
	enum EEnd { Lives, InAir, OnLanding } End = Lives;
	double DiedUnder = 0.0;

	double Step() { ++Frame; return bHitches && Frame % 7 == 0 ? 0.25 : Dt; }
	void Stand(double Seconds) { bAir = false; V = 0.0; for (double T = 0.0; T < Seconds; ) { const double D = Step(); W.See(EFoot::Ground, Z, 0.0, D); T += D; } }
	// off the ground with this speed upward, until he lands on Floor or is dead (Limit: seconds)
	void Fly(double Up, double Limit = 12.0)
	{
		bAir = true; V = Up;
		for (double T = 0.0; T < Limit && End == Lives && bAir; )
		{
			const double D = Step();
			const double V0 = V;
			V = std::max(V - G * D, -40.0);
			Z += 0.5 * (V0 + V) * D;
			T += D;
			if (Z <= Floor)
			{
				Z = Floor; bAir = false;
				if (W.LandsDead(Z, -V)) { End = OnLanding; DiedUnder = W.UnderM(Z); }
				V = 0.0;
				if (End == Lives) W.See(EFoot::Ground, Z, 0.0, D);
				return;
			}
			W.See(EFoot::Air, Z, V, D);
			if (W.Gone(EFoot::Air, Z)) { End = InAir; DiedUnder = W.UnderM(Z); }
		}
	}
};

int main(int Argc, char** Argv)
{
	const std::string Ue5 = Argc > 1 ? Argv[1] : "..";

	// ---- the numbers
	Check(FF::AirDropM == 12.0 && FF::LandDropM == 4.0 && FF::SetDownM == 1.5, "12 m in the air, 4 m on landing, a step of 1.5 m is somebody's hand");
	Check(std::fabs(FF::LandSpeedMs(4.0) - 0.8 * std::sqrt(2.0 * 9.8 * 4.0)) < 1e-9 && FF::LandSpeedMs(-1.0) == 0.0, "a landing counts from 0.8 of a free fall's speed");

	struct Rate { const char* Name; double Dt; bool bHitches; };
	const Rate Rates[] = { { "120 fps", 1.0 / 120.0, false }, { "60 fps", 1.0 / 60.0, false }, { "30 fps", 1.0 / 30.0, false }, { "15 fps", 1.0 / 15.0, false }, { "60 fps with quarter-second hitches", 1.0 / 60.0, true } };
	for (const Rate& R : Rates)
	{
		const std::string At = std::string(" (") + R.Name + ")";
		const auto New = [&](double Floor, double G = 18.0) { Sim S; S.Dt = R.Dt; S.bHitches = R.bHitches; S.Floor = Floor; S.G = G; return S; };

		// what is nothing: whatever goes up and comes down on its own ground, however high
		for (const double Up : { 4.0, 9.0, 16.0, 22.0 })
		{
			Sim S = New(0.0); S.Stand(0.5); S.Fly(Up); S.Fly(Up * 0.8);
			Check(S.End == Sim::Lives, "launched " + std::to_string(Up) + " m/s and down on the same ground, twice: he lives" + At);
		}
		// a step, a ledge under 4 m, also from the top of a juggle
		{ Sim S = New(-3.5); S.Stand(0.5); S.Fly(0.0); Check(S.End == Sim::Lives, "off a ledge of 3.5 m: he lives" + At); }
		{ Sim S = New(-3.5); S.Stand(0.5); S.Fly(12.0); Check(S.End == Sim::Lives, "launched 4 m up and down a ledge of 3.5 m: he lives" + At); }
		// the depth: a floor 4.5, 8 and 11 m down kills on landing; 14 m (part 2's second gap) and no floor at all in the air
		for (const double Deep : { 4.5, 8.0, 11.0 })
		{
			Sim S = New(-Deep); S.Stand(0.5); S.Fly(0.0);
			Check(S.End == Sim::OnLanding && std::fabs(S.DiedUnder - Deep) < 1e-6, "off a lip " + std::to_string(Deep) + " m high: dead on landing" + At);
			Sim T = New(-Deep, 9.8); T.Stand(0.5); T.Fly(5.0);
			Check(T.End == Sim::OnLanding, "thrown over it at the world's own gravity: dead on landing" + At);
		}
		for (const double Deep : { 14.0, 30.0, 106.0, 10000.0 })
		{
			Sim S = New(-Deep); S.Stand(0.5); S.Fly(6.0);
			const bool bLate = R.bHitches || R.Dt > 0.05; // (a long frame may take him from over 12 m to the floor in one step: dead on landing)
			Check(S.End == Sim::InAir || (bLate && S.End == Sim::OnLanding), "over the lip of a chasm " + std::to_string(Deep) + " m deep: gone" + At);
			Check(S.DiedUnder >= FF::AirDropM && S.DiedUnder < FF::AirDropM + 40.0 * 0.25 + 1.0, "about 12 m under the lip, not at the bottom" + At);
		}
		// into the depth in two bounds: the second's ground is the first's landing
		{ Sim S = New(-3.0); S.Stand(0.5); S.Fly(0.0); S.Floor = -6.0; S.Fly(0.0); Check(S.End == Sim::Lives, "down two ledges of 3 m one after the other: he lives" + At); }
	}

	// ---- a body slid down a slope in the air's state, slowly: no fall
	{
		FF::Watch W;
		W.See(EFoot::Ground, 0.0, 0.0, 0.016);
		double Z = 0.0;
		for (int I = 0; I < 200; ++I) { Z -= 3.0 * 0.016; W.See(EFoot::Air, Z, -3.0, 0.016); }
		Check(Z < -9.0 && !W.LandsDead(Z, 3.0) && !W.Gone(EFoot::Air, Z), "9.6 m down a slope at 3 m/s: he lives");
	}
	// ---- carried
	{
		FF::Watch W;
		W.See(EFoot::Ground, 0.0, 0.0, 0.016);
		for (int I = 1; I <= 30; ++I) W.See(EFoot::Carried, -1.0 * I, 0.0, 0.016);
		W.See(EFoot::Air, -30.5, -1.0, 0.016);
		Check(W.UnderM(-30.5) < 1.0 && !W.Gone(EFoot::Air, -30.5), "taken 30 m down in somebody's hand and let go: measured from there");
		W.See(EFoot::Carried, -28.0, 0.0, 0.016);
		Check(W.UnderM(-30.0) == 0.0, "lifted again: the lower place stays");
	}
	{
		// held over the gap (the chain's lift, a throw): his ground is the lip's
		FF::Watch W;
		W.See(EFoot::Ground, 0.0, 0.0, 0.016);
		W.See(EFoot::Carried, 1.5, 0.0, 0.016);
		double Z = 1.5;
		double V = 0.0;
		bool bGone = false;
		for (int I = 0; I < 300 && !bGone; ++I) { V -= 18.0 * 0.016; Z += V * 0.016; W.See(EFoot::Air, Z, V, 0.016); bGone = W.Gone(EFoot::Air, Z); }
		Check(bGone && Z < -12.0 && Z > -13.5, "held at the edge and thrown over it: gone 12 m under the lip");
	}
	// ---- set down elsewhere by a scene, a respawn or the net: no fall, and the watch starts anew where he stands
	{
		FF::Watch W;
		W.See(EFoot::Ground, 0.0, 0.0, 0.016);
		W.See(EFoot::Air, -40.0, 0.0, 0.016);
		Check(!W.Known() && !W.Gone(EFoot::Air, -40.0) && !W.LandsDead(-40.5, 20.0), "40 m lower from one frame to the next: he was set down, he lives");
		W.See(EFoot::Air, -40.4, -1.0, 0.016);
		Check(!W.Known() && !W.LandsDead(-40.5, 20.0), "and lands there alive");
		W.See(EFoot::Ground, -40.5, 0.0, 0.016);
		Check(W.Known() && W.UnderM(-40.5) == 0.0, "from there on it is his ground");
		W.See(EFoot::Ground, -80.0, 0.0, 0.016);
		Check(W.UnderM(-80.0) == 0.0, "set down on ground 40 m lower: his ground at once");
		W.Forget();
		Check(!W.Known() && !W.Gone(EFoot::Air, -200.0), "Forget: nothing to measure from");
	}
	// ---- into the world in the air (a mark over a slope, a drop-in), and out of the snow
	{
		FF::Watch W;
		double Z = 50.0, V = 0.0;
		bool bDied = false;
		while (Z > 0.0) { V = std::max(V - 9.8 * 0.016, -40.0); Z += V * 0.016; W.See(EFoot::Air, Z, V, 0.016); bDied |= W.Gone(EFoot::Air, Z); }
		Check(!bDied && !W.LandsDead(0.0, -V), "spawned 50 m over the ground: he lands and lives");
		FF::Watch S;
		for (int I = 0; I < 90; ++I) S.See(EFoot::Carried, -2.0 + I * 2.0 / 90.0, 0.0, 0.016);
		S.See(EFoot::Ground, 0.0, 0.0, 0.016);
		Check(S.Known() && S.UnderM(0.0) == 0.0, "risen out of the snow: his ground is where he stands");
	}

	// ---- the wiring
	{
		const std::string Src = Ue5 + "/LastGod/Source/LastGod/";
		const std::string En = ReadFile(Src + "Private/LGEnemy.cpp"), Eh = ReadFile(Src + "Public/LGEnemy.h");
		const std::string Tick = Body(En, "void ALGEnemy::Tick("), Land = Body(En, "void ALGEnemy::Landed("), Watch = Body(En, "bool ALGEnemy::WatchFall("), Foot = Body(En, "LGCore::FoeFall::EFoot ALGEnemy::Foot()"), Die = Body(En, "void ALGEnemy::DieUnstruck("), Fell = Body(En, "void ALGEnemy::DieOfFall(");
		Check(Has(Eh, "#include \"LGCore/LGFoeFall.h\"") && Has(Eh, "LGCore::FoeFall::Watch FallWatch;"), "every foe has the watch");
		Check(Has(En, "TEXT(\"lg.FoeFall\"), 1,") && Has(En, "CVarFoeFall.GetValueOnGameThread() != 0"), "lg.FoeFall 1 is the default, 0 the before run");
		const size_t Stop = Tick.find("if (Dt <= 0.f) return; // hit-stop"), Ask = Tick.find("if (WatchFall(DeltaSeconds)) return;"), Since = Tick.find("SinceStruck += Dt;");
		Check(Stop != std::string::npos && Ask != std::string::npos && Since != std::string::npos && Stop < Ask && Ask < Since, "Tick feeds it every frame with the frame's true length, before anything returns early");
		Check(Has(En, "!HoldsForScene() && !bDummy && State != ELGFoeState::Held"), "never a boss, a headliner, a dummy or one in Arin's hands");
		Check(Has(Foot, "RiseLeft > 0.f") && Has(Foot, "ELGFoeState::Held") && Has(Foot, "CurrentFloor.IsWalkableFloor()"), "held and rising are Carried, ground is a floor he can walk on");
		Check(Has(Watch, "FallWatch.See(Now, Feet, GetVelocity().Z / 100.0, Dt);") && Has(Watch, "FallWatch.Gone(Now, Feet)") && Has(Watch, "if (IsDead()) return false;"), "WatchFall asks the rule, never for a dead one");
		const size_t Deep = Land.find("FallWatch.LandsDead(Feet, Speed)"), Spike = Land.find("if (bSpiked && !IsDead())"), Out = Land.find("if (!bAir) return;");
		Check(Deep != std::string::npos && Spike != std::string::npos && Out != std::string::npos && Deep < Out && Out < Spike, "Landed asks it before the slam's bounce, for one who ran over the edge too");
		Check(Die.find("Health->SetFloor(0.f);") < Die.find("Health->ApplyDamage(") && Die.find("Health->ApplyDamage(") < Die.find("Die(Hit"), "his health goes before his death (IsDead reads it), and Die tells the fight (OnFoeKilled)");
		Check(Has(Fell, "DieUnstruck(TEXT(\"fell\"));") && Has(Fell, "LGFall: %s (%s) fell to his death"), "one line in the log for each");
		Check(Has(Body(En, "void ALGEnemy::Die(const FLGHit& Hit"), "if (bFallDeath)"), "his orbs lie at the edge he fell from");
	}

	std::printf("foe-fall tests: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
