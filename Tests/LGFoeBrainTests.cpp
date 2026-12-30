// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the eleven rules of
// LGCore/LGFoeBrain.h, one by one, and their wiring in the runtime. The whole fights are in LGFoeFightTests.cpp.
// Run by Tests/run-tests.sh: foe-brain-tests <ue5>.
#include "LGCore/LGFoeBrain.h"
#include "LGCore/LGDamageCurve.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <random>
#include <sstream>
#include <string>
#include <vector>

using namespace LGCore::FoeBrain;
using LGCore::DamageCurve;
using LGCore::Difficulty;

static int GChecks = 0, GFailed = 0;
static void Check(bool bOk, const std::string& What)
{
	++GChecks;
	if (!bOk) { ++GFailed; std::printf("FAIL: %s\n", What.c_str()); }
}
static std::string ReadFile(const std::string& P) { std::ifstream F(P); std::stringstream S; S << F.rdbuf(); return S.str(); }
static bool Has(const std::string& Hay, const std::string& Needle) { return Hay.find(Needle) != std::string::npos; }
static std::string S(double V) { char B[32]; std::snprintf(B, sizeof(B), "%.2f", V); return B; }

static const EMode Modes[] = { EMode::Story, EMode::Warrior, EMode::Godslayer };
static const EBlow Blows[] = { EBlow::Strike, EBlow::Lunge, EBlow::Heavy, EBlow::Smash, EBlow::Bash, EBlow::Grab, EBlow::Spray, EBlow::Knife, EBlow::Fire, EBlow::WickBolt, EBlow::Thorns, EBlow::Slam, EBlow::Sweep, EBlow::Wave, EBlow::Gale, EBlow::Still, EBlow::Bolt, EBlow::Leap, EBlow::RushBlow };
static const EFoe Foes[] = { EFoe::Raider, EFoe::Rimeshell, EFoe::Wickeye, EFoe::Shieldbearer, EFoe::Warden, EFoe::Drowned, EFoe::Thornling, EFoe::Boss };
// one function's text, from its first line to the brace that ends it
static std::string Body(const std::string& Text, const std::string& From)
{
	const size_t A = Text.find(From), Z = A == std::string::npos ? A : Text.find("\n}", A);
	return A == std::string::npos ? std::string() : Text.substr(A, Z == std::string::npos ? Z : Z - A);
}

// ---- 1: foes that ask, wind up, strike, rest and move about, for 90 s at 30 frames
static void Turns_()
{
	std::mt19937 R(50);
	auto U = [&R](float A, float B) { return std::uniform_real_distribution<float>(A, B)(R); };
	long long Landed = 0, BadGap = 0, BadCap = 0, BadPair = 0, BadThree = 0;
	std::vector<float> WaitsOne, WaitsTwo;
	for (int Seed = 0; Seed < 400; ++Seed)
	{
		const EMode M = Modes[Seed % 3];
		const int Chapter = Seed % 4 == 0 ? 1 : Seed % 4 == 3 ? 8 : 4, Foe = Chapter == 1 ? 1 + Seed / 4 % 3 : 1 + Seed / 4 % 7, Cap = GroupCap(M, Chapter, 0);
		const float Clear = ClearGap(M, Foe);
		struct F { int State = 0; float T = 0.f, Yaw = 0.f, Wait = 0.f, Lead = 0.f, Asked = 0.f; bool bShooter = false; };
		std::vector<F> Fs(static_cast<size_t>(Foe));
		for (size_t I = 0; I < Fs.size(); ++I) { Fs[I].Yaw = U(-130.f, 130.f); Fs[I].T = U(0.f, 1.f); Fs[I].State = 2; Fs[I].bShooter = Foe > 3 && I % 4 == 3; }
		StrikeBook B;
		struct L { float At, Yaw; bool bShooter, bSeen; };
		std::vector<L> Done;
		for (float Now = 0.f; Now < 90.f; Now += 1.f / 30.f)
		{
			B.Prune(Now);
			for (size_t I = 0; I < Fs.size(); ++I)
			{
				F& X = Fs[I];
				X.Yaw = std::max(-130.f, std::min(130.f, X.Yaw + U(-3.f, 3.f))); // (round Arin's front and flanks: FlankSpot)
				if (X.State == 0)
				{
					StrikeBook::Entry E;
					E.Foe = static_cast<int>(I) + 1;
					E.YawDeg = X.Yaw;
					E.bShooter = X.bShooter;
					if (X.Wait == 0.f) X.Asked = Now;
					E.Asked = X.Asked;
					E.bSeen = std::fabs(std::remainder(X.Yaw, 360.f)) < 100.f;
					X.Lead = TellFloor(M, X.bShooter ? ETell::First : ETell::Red) + ContactAfter(X.bShooter ? EBlow::Fire : EBlow::Grab, 6.f);
					float W = 0.f;
					if (B.Ask(E, Now, X.Lead, Clear, Cap, W))
					{
						(Chapter == 1 ? WaitsOne : WaitsTwo).push_back(X.Wait);
						float At = -1.f;
						for (int K = 0; K < B.N; ++K) if (B.E[K].Foe == E.Foe && B.E[K].bStarted) At = std::max(At, B.E[K].At);
						Done.push_back({ At, X.Yaw, X.bShooter, E.bSeen });
						X.State = 1;
						X.T = X.Lead;
						X.Wait = 0.f;
					}
					else X.Wait += 1.f / 30.f;
				}
				else if ((X.T -= 1.f / 30.f) <= 0.f)
				{
					if (X.State == 1) { X.State = 2; X.T = Pick(M, 1.f, 0.85f, 0.7f); }
					else X.State = 0;
				}
			}
		}
		for (size_t I = 0; I < Done.size(); ++I)
		{
			++Landed;
			int G = 1, Shoot = Done[I].bShooter ? 1 : 0;
			for (size_t J = 0; J < Done.size(); ++J)
			{
				if (I == J) continue;
				const float D = std::fabs(Done[J].At - Done[I].At);
				if (D > 0.305f && D < 0.795f) ++BadGap;
				if (D > 0.305f) continue;
				if (Done[J].At >= Done[I].At) { ++G; Shoot += Done[J].bShooter ? 1 : 0; }
				if (StrikeBook::Turn(Done[I].Yaw, Done[J].Yaw) > 100.f + 20.f || !Done[I].bSeen || !Done[J].bSeen) ++BadPair;
			}
			if (G > Cap) ++BadCap;
			if (G == 3 && Shoot != 1) ++BadThree;
		}
	}
	auto P95 = [](std::vector<float>& V) { std::sort(V.begin(), V.end()); return V.empty() ? 0.f : V[V.size() * 95 / 100]; };
	Check(Landed > 20000, "1: the book was worked (" + std::to_string(Landed) + " blows)");
	Check(BadGap == 0, "1: no two blows land 0.30-0.80 s apart (" + std::to_string(BadGap) + ")");
	Check(BadCap == 0, "1: never more blows in one group than its cap (" + std::to_string(BadCap) + ")");
	Check(BadPair == 0, "1: a pair is seen and stands within 100 degrees (" + std::to_string(BadPair) + ")");
	Check(BadThree == 0, "1: three at once only with exactly one shooter (" + std::to_string(BadThree) + ")");
	const float One = P95(WaitsOne), Two = P95(WaitsTwo);
	std::printf("turns: %lld blows booked, waits of 95%%: %.2f s in Chapter I (three foes), %.2f s later (up to seven, all in reach); longest %.2f / %.2f s\n", Landed, One, Two, WaitsOne.back(), WaitsTwo.back());
	Check(One <= 3.f, "1: 95% start within 3 s in Chapter I (" + S(One) + ")");
	Check(Two <= 3.f, "1: 95% start within 3 s later (" + S(Two) + ")");
	Check(WaitsTwo.back() <= 6.f, "1: nobody starves (" + S(WaitsTwo.back()) + ")");
	for (EMode M : Modes)
	{
		Check(GroupCap(M, 1, 0) == 1 && GroupCap(M, 2, 0) == 2 && GroupCap(M, 7, 0) == 2 && GroupCap(M, 11, 0) == 2, "1: one blow a group in Chapter I, two later");
		Check(GroupCap(M, 9, 0) == (M == EMode::Story ? 2 : 3) && GroupCap(M, 9, 0, 5) == GroupCap(M, 9, 0) && GroupCap(M, 9, 0, 4) == 2, "1: three only late, never on Story, and only out of five or more");
		Check(GroupCap(M, 2, 5) == 1, "1: help never takes the last blower");
		for (int A = 1; A <= 9; ++A) Check(ClearGap(M, A) >= 0.80f, "1: a gap is never under a roll's length");
		Check(ClearGap(M, 4, 2) > ClearGap(M, 4, 1) + 0.2f && ClearGap(M, 7, 2) <= 1.25f, "1: two shooters alive: a longer gap, none in a crowd of six");
		for (int A = 4; A <= 9; ++A) Check(StringBlows(M, A, 3) == 0, "1: no strings with four or more alive");
		Check(StringBlows(M, 1, 3) == 3 && StringBlows(M, 3, 3) == (M == EMode::Story ? 0 : 1), "1: strings by the number alive");
	}
	// a parry's breather moves what has not begun, and only that
	StrikeBook B;
	B.E[0] = { 1.f, 1, 0.f, false, true, true };
	B.E[1] = { 2.f, 2, 0.f, false, true, false };
	B.N = 2;
	B.Breathe(0.8f);
	Check(B.E[0].At == 1.f && std::fabs(B.E[1].At - 2.8f) < 1e-4f, "1: a parry pushes back only the blows not yet wound up");
	// the flank: 60-100 degrees off his view line, in lunge reach, and moving
	for (int I = 0; I < 8; ++I)
		for (int Side : { -1, 1 })
		{
			float WasYaw = 0.f, Moved = 0.f;
			for (int T = 0; T <= 40; ++T)
			{
				const Spot P = FlankSpot(I, Side, T * 0.1f);
				Check(std::fabs(P.YawDeg) >= 60.f && std::fabs(P.YawDeg) <= 100.f && P.RadiusM >= FlankNear && P.RadiusM <= FlankFar && P.YawDeg * static_cast<float>(Side) > 0.f, "1: a waiting foe's place");
				if (T) Moved += std::fabs(P.YawDeg - WasYaw) / 57.3f * P.RadiusM;
				WasYaw = P.YawDeg;
			}
			Check(Moved > 1.5f, "1: a waiting foe prowls (" + S(Moved) + " m in 4 s)");
		}
	for (float G = 0.f; G < 6.f; G += 0.1f) Check(FlankSpeed(G) >= ProwlMps && FlankSpeed(G) <= Difficulty::MaxChaseMps, "1: a waiting foe never stands and never outruns the cap");
}

// ---- 1, with few pictures a second: ALGEnemy::Tick takes at most 0.05 s a picture off a wind-up, and
// ALGCharacter::Tick off Arin's roll. The same
// play as above at 60 to 8 pictures a second, a blow noted when its wind-up really ends, in those seconds (Arin's own), and the book fed
// the clock the runtime gives it. bCut: the fight's own seconds, else the world's. Returns the share of blows 0.30 to 0.80 s after another
static double SlowTurns_(float Fps, int Foe, int Chapter, bool bCut, long long& Landed, float& Worst)
{
	std::mt19937 R(1950);
	auto U = [&R](float A, float B) { return std::uniform_real_distribution<float>(A, B)(R); };
	long long Bad = 0;
	Landed = 0;
	Worst = 9.f;
	for (int Seed = 0; Seed < 60; ++Seed)
	{
		const EMode M = Modes[Seed % 3];
		const int Cap = GroupCap(M, Chapter, 0);
		const float Clear = ClearGap(M, Foe);
		struct F { int State = 2; float T = 0.f, Yaw = 0.f, Asked = -1.f; };
		std::vector<F> Fs(static_cast<size_t>(Foe));
		for (F& X : Fs) { X.Yaw = U(-90.f, 90.f); X.T = U(0.f, 1.f); }
		StrikeBook B;
		std::vector<double> Down;
		double World = 0.0, Fight = 0.0;
		while (Fight < 60.0)
		{
			// (a picture is never quite as long as the one before; the engine puts it on the world's clock before anybody ticks)
			const float Real = U(0.85f, 1.15f) / Fps, Dt = std::min(Real, 0.05f);
			World += static_cast<double>(Real);
			const float Now = static_cast<float>(bCut ? Fight : World);
			for (size_t I = 0; I < Fs.size(); ++I)
			{
				F& X = Fs[I];
				if (X.State != 0)
				{
					if ((X.T -= Dt) > 0.f) continue;
					if (X.State == 1) { Down.push_back(Fight); X.State = 2; X.T = Pick(M, 1.f, 0.85f, 0.7f); }
					else X.State = 0;
					continue;
				}
				StrikeBook::Entry E;
				E.Foe = static_cast<int>(I) + 1;
				E.YawDeg = X.Yaw;
				if (X.Asked < 0.f) X.Asked = Now;
				E.Asked = X.Asked;
				const float Lead = TellFloor(M, ETell::First) + ContactAfter(EBlow::Strike, 2.f);
				float W = 0.f;
				if (!B.Ask(E, Now, Lead, Clear, Cap, W)) continue;
				// (it lands when it was booked to, never sooner: ALGEnemy::MindWindup)
				X.T = Lead;
				for (int K = 0; K < B.N; ++K) if (B.E[K].Foe == E.Foe && B.E[K].bStarted && B.E[K].At > Now) X.T = std::max(X.T, B.E[K].At - Now);
				X.State = 1;
				X.Asked = -1.f;
			}
			// the book's own tick comes after the foes', and reads the time they read
			B.Prune(Now);
			Fight += static_cast<double>(Dt);
		}
		// (a blow comes down with a picture, so up to 0.05 s off its moment)
		for (size_t I = 1; I < Down.size(); ++I)
		{
			++Landed;
			const float Gap = static_cast<float>(Down[I] - Down[I - 1]);
			if (Gap > StrikeBook::Pair + 0.051f && Gap < StrikeBook::Floor - 0.001f) ++Bad;
			if (Gap > StrikeBook::Pair + 0.051f) Worst = std::min(Worst, Gap);
		}
	}
	return Landed ? 100.0 * static_cast<double>(Bad) / static_cast<double>(Landed) : 100.0;
}
static void SlowPhones_(const std::string& Root)
{
	const std::string D = Root + "/LastGod/Source/LastGod/Private/", Tok = ReadFile(D + "LGAttackTokenSubsystem.cpp"), Tick = Body(Tok, "void ULGAttackTokenSubsystem::Tick(float DeltaTime)");
	const size_t Add = Tick.find("\n\tFightClock += FMath::Min(DeltaTime, 0.05f);");
	const bool bCut = Has(Body(Tok, "double ULGAttackTokenSubsystem::GetGameTime() const"), "return FightClock;") && Add != std::string::npos;
	Check(bCut && !Has(Tok, "GetTimeSeconds()"), "1 wired: the book counts the fight's own seconds, at most 0.05 a picture, and nothing in it the world's");
	Check(Add != std::string::npos && Tick.find("TickMind(DeltaTime)") < Add && Tick.find(';', Add) == Tick.rfind(';') && !Has(Tick, "return;"), "1 wired: they pass last of all in its tick and on every picture, so the foes and the book read one time");
	Check(Has(Body(ReadFile(D + "LGEnemy.cpp"), "void ALGEnemy::Tick(float DeltaSeconds)"), "const float Dt = FMath::Min(DeltaSeconds, 0.05f);") && Has(Body(ReadFile(D + "LGCharacter.cpp"), "void ALGCharacter::Tick(float DeltaSeconds)"), "const float Dt = FMath::Min(DeltaSeconds, 0.05f);"),
		"1 wired: the same cut as a wind-up's and as his roll's");
	std::string Said;
	for (const float Fps : { 60.f, 30.f, 16.f, 8.f })
		for (const int Foe : { 3, 5 })
			for (const int Chapter : { 1, 4 })
			{
				long long Landed = 0, Then = 0;
				float Worst = 0.f, Old = 0.f;
				const double Bad = SlowTurns_(Fps, Foe, Chapter, bCut, Landed, Worst), World = SlowTurns_(Fps, Foe, Chapter, false, Then, Old);
				const std::string Where = S(Fps) + " pictures a second, " + std::to_string(Foe) + " foes, " + (Chapter == 1 ? "Chapter I" : "later");
				Check(Landed > 1500 && Bad == 0.0, "1: no two blows land 0.30-0.80 s apart for him at " + Where + " (" + S(Bad) + "% do, the nearest " + S(Worst) + " s)");
				Check(Fps > 20.f ? World == 0.0 : World > 5.0, "1: and by the world's seconds they would below 20 pictures a second, at " + Where + " (" + S(World) + "%)");
				if (Foe == 5) Said += (Said.empty() ? "" : ", ") + S(Fps) + (Chapter == 1 ? " I " : " later ") + S(Bad) + "/" + S(World);
			}
	std::printf("turns on slow phones, five foes, %% of blows 0.30-0.80 s apart, now/by the world's seconds: %s\n", Said.c_str());
}

static void Tells_()
{
	int InTime[3] = {}, Tried[3] = {};
	for (int Mi = 0; Mi < 3; ++Mi)
	{
		const EMode M = Modes[Mi];
		for (EBlow B : Blows)
			for (bool bBoss : { false, true })
				for (bool bString : { false, true })
					for (int Alive = 1; Alive <= 8; ++Alive)
						for (float Clock : { 1.f, 1.15f, 1.3f })
							for (float Authored : { 0.42f, 0.55f, 0.75f, 0.85f, 1.05f, 1.2f })
							{
								const ETell K = TellKind(B, bBoss, bString);
								const float Old = Difficulty::UnleashedWindup(M, Authored, Difficulty::ThinningPace(Alive));
								const float T = Tell(M, K, Old, Clock, 1.f), Real = T / Clock;
								Check(Real >= TellFloor(M, K) - 1e-4f && Real >= Old / Clock - 1e-4f && Real >= 0.5f, "2: the tell is never under its floor");
								const float C = ContactAfter(B, 10.f);
								Check(std::fabs(T + C - FlashAt(T, C) - 0.45f) < 1e-4f, "2: the flash is 0.45 s before the blow");
								Check(std::fabs((T + C) / ClipSeconds(0.85f, 0.92f, C, T) - (0.85f + C) / 1.77f) < 1e-3f, "2: the clip's contact stands at one share of it");
							}
		// the average thumb: an answer 0.35-0.75 s after the tell begins
		for (int I = 0; I <= 400; ++I)
		{
			const float Press = 0.35f + 0.4f * static_cast<float>(I) / 400.f, Land = TellFloor(M, ETell::First) + 0.06f;
			++Tried[Mi];
			if (Press <= Land && Press + 0.46f >= Land) ++InTime[Mi];
		}
	}
	std::printf("tells: an answer 0.35-0.75 s after the tell begins rolls %d%% / %d%% / %d%% of first blows (Story / Warrior / Godslayer); before, a raider's 0.42 s follow-up: 32%%\n", InTime[0] * 100 / Tried[0], InTime[1] * 100 / Tried[1], InTime[2] * 100 / Tried[2]);
	Check(InTime[0] * 100 >= Tried[0] * 85 && InTime[1] == Tried[1], "2: an answer 0.35-0.75 s after the tell rolls every first blow on Warrior, and on Story all but the earliest");
	// the thumb that waits for the flash: any answer up to 0.45 s after it rolls, whatever the tell
	for (float Press = 0.f; Press <= 0.45f; Press += 0.01f) Check(FlashLead - Press >= -1e-4f && FlashLead - Press <= 0.46f, "2: an answer to the flash rolls in time");
	Check(InTime[2] * 100 >= Tried[2] * 75, "2: and three in four on Godslayer (" + std::to_string(InTime[2] * 100 / Tried[2]) + "%)");
	// the glow: rises dim, jumps at the flash
	Check(Glow(0.f, 0.8f, 0.06f) < 0.45f && Glow(0.40f, 0.8f, 0.06f) <= 0.71f && Glow(0.42f, 0.8f, 0.06f) == 1.f && Glow(0.7f, 0.8f, 0.06f) < 1.f, "2: the glow jumps at the flash and nowhere else");
	Check(Glow(0.5f, 1.15f, 0.06f) < 0.75f, "2: a held blow stays dim until its true flash");
	// the colours: red is what a guard does not hold (ALGEnemy::TickKindStrike's unblockable blows)
	for (EBlow B : { EBlow::Bash, EBlow::Grab, EBlow::Thorns, EBlow::Slam, EBlow::Wave, EBlow::Gale, EBlow::Bolt, EBlow::Leap, EBlow::RushBlow, EBlow::Smash }) Check(IsRed(B, true) && IsRed(B, false), std::string("2: red: ") + NameOf(B));
	for (EBlow B : { EBlow::Strike, EBlow::Lunge, EBlow::Spray, EBlow::Knife, EBlow::Fire, EBlow::WickBolt, EBlow::Sweep, EBlow::Still }) Check(!IsRed(B, false), std::string("2: amber: ") + NameOf(B));
	for (EBlow B : Blows) if (B != EBlow::Strike && B != EBlow::Lunge && B != EBlow::Heavy) Check(BlowOf(NameOf(B), false, false) == B, std::string("2: its name reads back: ") + NameOf(B));
	for (EBlow B : Blows) { const std::string N = NameOf(B); Check(std::none_of(N.begin(), N.end(), [](char C) { return C >= 'A' && C <= 'Z'; }), "2: the rules write a blow in small letters, so a lowered name finds it: " + N); }
	Check(BlowOf("None", true, false) == EBlow::Lunge && BlowOf("", false, true) == EBlow::Heavy && BlowOf(nullptr, false, false) == EBlow::Strike, "2: the plain blows");
	// the damage: every chapter, mode and authored blow
	float WorstFoe = 0.f, WorstBoss = 0.f, WorstBossWas = 0.f;
	for (EMode M : Modes)
		for (int Ch = 1; Ch <= 14; ++Ch)
			for (float Base = 5.f; Base <= 40.f; Base += 1.f)
				for (bool bBoss : { false, true })
					for (bool bRed : { false, true })
						for (float Max = 100.f; Max <= 250.f; Max += 25.f)
						{
							const float Was = DamageCurve::Blow(Base * Difficulty::DamageScale(M), Ch, DamageCurve::Classify(bBoss, bRed), Max * Difficulty::CapScale(M));
							const float Now = CapBlow(Was, bBoss, Max);
							(bBoss ? WorstBoss : WorstFoe) = std::max(bBoss ? WorstBoss : WorstFoe, Now / Max);
							if (bBoss) WorstBossWas = std::max(WorstBossWas, Was / Max);
						}
	Check(WorstFoe <= 0.25f && WorstBoss <= 0.40f, "2: no blow over a quarter, no boss blow over 40% (" + S(WorstFoe) + ", " + S(WorstBoss) + ")");
	std::printf("tells: worst blow of a foe %.0f%% of full health, of a boss %.0f%% (%.0f%% before)\n", WorstFoe * 100.f, WorstBoss * 100.f, WorstBossWas * 100.f);
}

static void Openings_()
{
	for (EMode M : Modes)
	{
		for (EFoe F : Foes)
			for (EBlow B : Blows)
				for (bool bString : { false, true })
					for (int Alive = 1; Alive <= 8; ++Alive)
						for (float Clock : { 1.f, 1.3f })
						{
							const float Old = 1.05f * Difficulty::UnleashedRecover(M) * Difficulty::ThinningPace(Alive);
							const float Hit = Rest(M, F, B, bString, false, false, Old, Clock, 1.f) / Clock, Miss = Rest(M, F, B, bString, true, false, Old, Clock, 1.f) / Clock, Perfect = Rest(M, F, B, bString, true, true, Old, Clock, 1.f) / Clock;
							Check(Hit >= Pick(M, 1.f, 0.85f, 0.7f) - 1e-4f || (F == EFoe::Boss && Hit >= Pick(M, 1.f, 1.f, 0.8f) - 1e-4f), "3: the rest is never cut");
							Check(Miss >= Hit - 1e-4f, "3: a miss never rests shorter than a hit");
							Check(std::fabs(Perfect - Miss - 0.45f) < 1e-3f, "3: a perfect dodge adds its whole 0.45 s");
							Check(Hit >= 0.34f * 2.f, "3: two light taps fit in every rest");
						}
		Check(RestFloor(M, EFoe::Raider, EBlow::Lunge, false, true) >= 1.2f && RestFloor(M, EFoe::Shieldbearer, EBlow::Bash, false, true) >= 1.4f && RestFloor(M, EFoe::Drowned, EBlow::Grab, false, true) >= 1.5f && RestFloor(M, EFoe::Thornling, EBlow::Thorns, false, false) >= 1.3f && RestFloor(M, EFoe::Wickeye, EBlow::WickBolt, false, false) >= 1.3f && RestFloor(M, EFoe::Warden, EBlow::Fire, false, false) >= 1.f && RestFloor(M, EFoe::Rimeshell, EBlow::Strike, false, false) >= 1.5f, "3: each kind's own mistake");
		Check(RestFloor(M, EFoe::Boss, EBlow::Slam, false, false) > RestFloor(M, EFoe::Boss, EBlow::Sweep, false, false) && RestFloor(M, EFoe::Boss, EBlow::Sweep, true, false) > RestFloor(M, EFoe::Boss, EBlow::Sweep, false, false), "3: a boss rests longer after a red blow or a string");
	}
}

static void Distance_()
{
	std::mt19937 R(4);
	auto U = [&R] { return std::uniform_real_distribution<float>(0.f, 1.f)(R); };
	const EBoss Bosses[] = { EBoss::Thornwarden };
	for (EBoss W : Bosses)
	{
		for (float D = 1.f; D <= 12.f; D += 0.5f)
		{
			const MoveList L = BossMovesAt(W, D);
			if (L.N == 0) { Check(D > 9.f && (W == EBoss::Thornwarden), "4: an empty list only beyond a lane's reach (" + S(D) + ")"); continue; }
			BossPicker P;
			int Seen[3] = {}, Row = 1;
			EBlow Last = EBlow::Count;
			bool bReach = true, bRow = true;
			for (int I = 0; I < 1000; ++I)
			{
				EBlow B = EBlow::Strike;
				if (!P.Choose(W, D, U(), U(), B)) { bReach = false; break; }
				bReach = bReach && D <= BossReach(W, B);
				Row = B == Last ? Row + 1 : 1;
				Last = B;
				if (L.N > 1 && Row > 2) bRow = false;
				for (int K = 0; K < L.N; ++K) if (L.B[K] == B) ++Seen[K];
			}
			Check(bReach, "4: every blow picked reaches him (" + S(D) + " m)");
			Check(bRow, "4: never the same three times running (" + S(D) + " m)");
			for (int K = 0; K < L.N; ++K) Check(Seen[K] > 150, "4: every listed blow is used (" + S(D) + " m, " + NameOf(L.B[K]) + " " + std::to_string(Seen[K]) + ")");
		}
		// a player who stays at 9 m
		BossPicker P;
		float Longest = 0.f, Since = 0.f;
		for (float T = 0.f; T < 60.f; T += 1.f / 30.f)
		{
			P.Tick(1.f / 30.f, 9.f);
			Since += 1.f / 30.f;
			EBlow B;
			if (P.MayReachOut(9.f) && P.Choose(W, 9.f, U(), U(), B)) { Longest = std::max(Longest, Since); Since = -(TellFloor(EMode::Story, ETell::Red) + 0.7f + 1.6f); }
		}
		Check(Longest < 6.f, "4: at 9 m a blow comes at least every 6 s (" + S(Longest) + ")");
	}
	Check(BossOf("Thornwarden_v05") == EBoss::Thornwarden && BossOf("Raider2") == EBoss::None && BossOf("Mardun") == EBoss::None && BossOf("Veyr") == EBoss::None, "4: whose list it is");
	BossPicker P;
	for (int I = 0; I < 20; ++I) P.Tick(1.f / 30.f, 5.f);
	Check(!P.MayReachOut(5.f), "4: 0.67 s out of reach is not yet running away");
	for (int I = 0; I < 6; ++I) P.Tick(1.f / 30.f, 5.f);
	Check(P.MayReachOut(5.f), "4: 0.87 s is");
}

static void Rush_()
{
	for (float D = 1.f; D <= 10.f; D += 0.5f)
		for (int Yaw = -180; Yaw < 180; Yaw += 15)
			for (int Face = -180; Face < 180; Face += 45)
				for (float Roll : { 0.f, 0.5f, 1.f })
				{
					const RushPath P = RushPath::From(D, static_cast<float>(Yaw), static_cast<float>(Face), Roll);
					float R, A;
					P.At(P.Seconds, R, A);
					Check(R >= 2.f && R <= 3.2f, "5: he comes to 2-3.2 m");
					const float Off = StrikeBook::Turn(A, static_cast<float>(Face));
					Check(Off >= 89.f && Off <= 101.f, "5: at the edge of Arin's sight, not behind him (" + S(Off) + ")");
					float Px = 0.f, Py = 0.f, Fast = 0.f, Closest = 99.f;
					const int N = static_cast<int>(P.Seconds * 60.f);
					for (int I = 0; I <= N; ++I)
					{
						P.At(static_cast<float>(I) / 60.f, R, A);
						const float X = R * std::cos(A / 57.29578f), Y = R * std::sin(A / 57.29578f);
						if (I) Fast = std::max(Fast, std::hypot(X - Px, Y - Py) * 60.f);
						Px = X; Py = Y;
						Closest = std::min(Closest, R);
					}
					Check(Fast <= 9.05f, "5: never faster than 9 m/s (" + S(Fast) + " from " + S(D) + " m)");
					Check(Closest >= std::min(D, 2.5f) - 0.01f, "5: he runs round Arin, not through him");
					Check(P.Seconds <= (D > 6.f ? 2.1f : 1.6f), "5: and is there soon (" + S(P.Seconds) + ")");
				}
}

static void Habits_()
{
	std::mt19937 R(6);
	auto U = [&R] { return std::uniform_real_distribution<float>(0.f, 1.f)(R); };
	auto Misread = [&](float G, float Ro)
	{
		int Read = 0;
		for (int F = 0; F < 20000; ++F)
		{
			HabitBook H;
			bool bRead = false;
			for (int I = 0; I < 30; ++I) { const float X = U(); H.Note(X < G ? EAnswer::Guard : X < G + Ro ? EAnswer::Roll : EAnswer::None); bRead = bRead || H.Now != EHabit::None; }
			Read += bRead ? 1 : 0;
		}
		return Read / 200.f;
	};
	const float Mixed = Misread(0.4f, 0.4f), Leans = Misread(0.5f, 0.3f);
	std::printf("habits: a mixed player (40/40/20) misread in %.1f%% of fights, one who leans (50/30/20) in %.1f%%\n", Mixed, Leans);
	Check(Mixed < 6.f, "6: a player who mixes is left alone (" + S(Mixed) + "%)");
	HabitBook H;
	int Caught = 0;
	for (int I = 0; I < 14 && H.Now == EHabit::None; ++I) { H.Note(EAnswer::Guard); ++Caught; }
	Check(H.Now == EHabit::Guards && Caught <= 14, "6: one who always guards is caught (" + std::to_string(Caught) + " blows)");
	for (int I = 0; I < 5; ++I) H.Note(EAnswer::Roll);
	Check(H.Now == EHabit::Guards, "6: 7 of 12 still a habit");
	H.Note(EAnswer::Roll);
	Check(H.Now == EHabit::None, "6: under 7 of 12 it is not");
	HabitBook Q;
	for (int I = 0; I < 12; ++I) Q.Note(EAnswer::Roll);
	Check(Q.Ready(EMode::Warrior, true) == EHabit::None, "6: nothing in a fight's first 10 s");
	for (int I = 0; I < 330; ++I) Q.Tick(1.f / 30.f, 2.f);
	Check(Q.Ready(EMode::Warrior, true) == EHabit::Rolls, "6: then the habit is answered");
	Check(Q.Ready(EMode::Warrior, false) == EHabit::None, "6: never in Chapter I or the practice");
	Q.Answered(EHabit::Rolls);
	for (int I = 0; I < 300; ++I) Q.Tick(1.f / 30.f, 2.f);
	Check(Q.Ready(EMode::Warrior, true) == EHabit::None, "6: never the same answer twice running");
	for (int I = 0; I < 90; ++I) Q.Tick(1.f / 30.f, 2.f);
	Check(Q.Ready(EMode::Warrior, true) == EHabit::Rolls, "6: a habit he keeps is answered again after twice the gap");
	Q.LastAnswered = EHabit::None;
	Q.SinceAnswer = 5.f;
	Check(Q.Ready(EMode::Warrior, true) == EHabit::None && Q.Ready(EMode::Godslayer, true) == EHabit::Rolls, "6: the gap between answers by mode");
	Q.SinceAnswer = 99.f;
	Q.AnswerBeaten();
	Check(Q.Ready(EMode::Warrior, true) == EHabit::Rolls, "6: beaten once it tries again");
	Q.AnswerBeaten();
	Check(Q.Ready(EMode::Warrior, true) == EHabit::None, "6: beaten twice it sleeps");
	for (int I = 0; I < 620; ++I) Q.Tick(1.f / 30.f, 2.f);
	Check(Q.Ready(EMode::Warrior, true) == EHabit::Rolls, "6: for 20 s");
	HabitBook K;
	for (int I = 0; I < 30 * 12; ++I) K.Tick(1.f / 30.f, I % 180 < 130 ? 8.f : 3.f);
	Check(K.bRuns, "6: over 6 m for 4 of 6 s is running");
	for (int I = 0; I < 30 * 6; ++I) K.Tick(1.f / 30.f, 3.f);
	Check(!K.bRuns, "6: and coming back ends it");
	K.NoteString(111); K.NoteString(111); K.NoteString(112);
	Check(!K.bSame, "6: three strings are not yet a habit");
	K.NoteString(111);
	Check(K.bSame, "6: three of four the same are");
	K.NoteString(121); K.NoteString(112);
	Check(!K.bSame, "6: until he changes it");
	for (EHabit X : { EHabit::Guards, EHabit::Rolls, EHabit::Runs, EHabit::SameString }) Check(std::string(HabitLine(X)).size() > 20, "6: each has its line");
}

static void Gaits_()
{
	for (EMode M : Modes)
		for (EFoe F : Foes)
			for (float D = 1.f; D < 16.f; D += 0.25f) Check(Difficulty::ChaseMps(GaitMps(F, D), M, true) <= 5.4f && GaitMps(F, D) >= 1.8f, "7: every speed under the cap");
	for (float D = 7.f; D > 4.6f; D -= 0.1f) Check(GaitMps(EFoe::Raider, D) == 5.4f, "7: a raider's charge has no dip");
	Check(5.9f / 3.f * 57.3f - TurnDegS(EFoe::Shieldbearer) < 0.f || 5.9f / 3.f * 57.3f > 100.f, "7: circling at 3 m");
	// a player circling him at 2.4 m (just out of his bash) at a jog gets round the shield
	{
		float Mine = 0.f, His = 0.f, Worst = 0.f;
		for (float T = 0.f; T < 3.f; T += 1.f / 60.f)
		{
			Mine += 5.9f / 2.4f * 57.3f / 60.f;
			const float D = std::remainder(Mine - His, 360.f);
			His += std::min(TurnDegS(EFoe::Shieldbearer) / 60.f, std::max(-TurnDegS(EFoe::Shieldbearer) / 60.f, D));
			Worst = std::max(Worst, std::fabs(std::remainder(Mine - His, 360.f)));
		}
		Check(Worst > 60.f, "7: a player who circles close gets past the shield's edge in 3 s (" + S(Worst) + " degrees)");
	}
	Check(ContactAfter(EBlow::Grab, 0.f) * GrabBurstMps + 2.2f >= AttackFrom(EFoe::Drowned, EBlow::Grab), "7: the Drowned's burst can reach from where it starts");
	Check(ContactAfter(EBlow::Bash, 0.f) * BashBurstMps + 1.9f >= AttackFrom(EFoe::Shieldbearer, EBlow::Bash), "7: and the bash");
	Check(ContactAfter(EBlow::Lunge, 0.f) * 9.f + 2.8f >= AttackFrom(EFoe::Raider, EBlow::Lunge), "7: and the lunge");
}

static void Aim_()
{
	const Vec2 At{ 0.f, 0.f };
	for (int Lob = 0; Lob < 9; ++Lob)
	{
		const Vec2 V{ 5.9f, 0.f };
		const Vec2 To = LobAt(At, V, Lob);
		const float Straight = 5.9f * LobFlight, A = 60.f / 57.29578f;
		const Vec2 Turned{ Straight * std::cos(A), Straight * std::sin(A) };
		if (!IsCutOff(Lob))
		{
			Check(std::hypot(To.X - Straight, To.Y) < LobBlastM, "8: a straight runner is caught");
			Check(std::hypot(To.X - Turned.X, To.Y - Turned.Y) > LobBlastM, "8: one who turns 60 degrees is not");
		}
		else Check(To.X <= MostLead + 1e-3f, "8: the lead is held to 5 m");
		const Vec2 Walk = LobAt(At, { 2.f, 0.f }, Lob);
		if (IsCutOff(Lob)) Check(std::fabs(Walk.X - 2.f * LobFlight - CutOffM) < 1e-3f, "8: the third lob falls past him");
		Check(LobAt(At, { 0.1f, 0.f }, Lob).X == 0.f, "8: at a man who stands, the lob is his place");
	}
	Check(IsCutOff(2) && IsCutOff(5) && !IsCutOff(0) && !IsCutOff(1) && !IsCutOff(3), "8: every third lob");
}

static void OwnBlows_()
{
	for (float H = 1.f; H < 150.f; H += 1.f) Check(H - FriendHurt(H) >= 1.f && FriendHurt(H) <= 20.f, "9: a friend's blow never kills");
	Check(FriendHurt(0.5f) == 0.f, "9: nor under one point");
	for (EBlow B : { EBlow::Strike, EBlow::Lunge, EBlow::Grab, EBlow::Spray, EBlow::Thorns, EBlow::Bolt }) Check(!HurtsFriends(B) && !FriendInBlow(B, 0.5f, 0.f), "9: the small blows spare friends");
	Check(FriendInBlow(EBlow::Bash, 1.5f, 20.f) && !FriendInBlow(EBlow::Bash, 2.5f, 20.f) && !FriendInBlow(EBlow::Bash, 1.5f, 80.f), "9: the bash's area");
	Check(FriendInBlow(EBlow::Gale, 9.f, 10.f) && !FriendInBlow(EBlow::Gale, 9.f, 25.f), "9: the gale's lane");
	Check(FriendEvery > FriendStagger, "9: nobody is held in it");
}

static void Howl_()
{
	auto Run = [](std::initializer_list<bool> Heavy, float D, float Off) { HowlChoke H; bool b = false; for (bool X : Heavy) b = H.Struck(X, D, Off) || b; return b; };
	Check(Run({ false, false, false }, 2.f, 10.f) && Run({ false, true }, 2.f, 10.f) && Run({ true, true }, 2.f, 10.f), "10: three lights, or a light and a heavy, choke the howl");
	Check(!Run({ false, false }, 2.f, 10.f) && !Run({ true }, 2.f, 10.f), "10: two lights do not, nor one heavy");
	Check(!Run({ true, true, true }, 2.6f, 0.f) && !Run({ true, true, true }, 2.f, 71.f), "10: from beyond 2.5 m or from behind nothing counts");
	HowlChoke H;
	int Broke = 0;
	for (int I = 0; I < 9; ++I) Broke += H.Struck(false, 1.5f, 0.f) ? 1 : 0;
	Check(Broke == 1 && H.Count == 3, "10: it breaks once, and the count stops at three");
}

static void Help_()
{
	for (EMode M : Modes)
		for (int D = 0; D < 12; ++D)
		{
			const HelpStep H = HelpFor(M, D);
			Check(H.Tells >= 1.f && H.Rests >= 1.f && H.FoeHealth <= 1.f && H.FoeHealth >= 0.9f, "11: help only gives time");
			if (M == EMode::Godslayer || D < 3) Check(H.Tells == 1.f && H.Rests == 1.f && H.FoeHealth == 1.f && !H.bNoHabits && H.FewerInGroup == 0 && H.ExtraOrbs == 0, "11: none on Godslayer, none before the third death");
			else Check(H.bNoHabits && H.Tells > 1.f, "11: from the third death");
			for (int C = 1; C <= 13; ++C) Check(GroupCap(M, C, H.FewerInGroup) >= 1, "11: a group keeps one blower");
			Check(Tell(M, ETell::First, 0.5f, 1.f, H.Tells) >= TellFloor(M, ETell::First), "11: the shortest tells still hold");
		}
	const HelpStep S3 = HelpFor(EMode::Story, 3), S5 = HelpFor(EMode::Story, 5), W3 = HelpFor(EMode::Warrior, 3), W5 = HelpFor(EMode::Warrior, 5);
	Check(S3.Tells == 1.15f && S3.Rests == 1.2f && S5.Tells == 1.25f && S5.FoeHealth == 0.9f && S5.FewerInGroup == 1 && S5.ExtraOrbs == 1, "11: Story's table");
	Check(W3.Tells == 1.07f && W3.Rests == 1.1f && W5.Tells == 1.12f && W5.FoeHealth == 0.95f && W5.FewerInGroup == 0, "11: Warrior's table");
}

// ---- the runtime asks these rules, each behind its own switch
static void Claims_()
{
	// a boss's leap, grab and blow out of the rush do not ask; two called foes ask as ever. Never three within one roll
	unsigned S = 7u;
	auto U = [&S] { S ^= S << 13; S ^= S >> 17; S ^= S << 5; return static_cast<float>(S & 0xffffff) / 16777216.f; };
	int Boss = 0, Theirs = 0, Late = 0;
	for (int Run = 0; Run < 200; ++Run)
	{
		StrikeBook K;
		const float Clear = ClearGap(EMode::Warrior, 3);
		std::vector<std::pair<float, int>> Lands;
		float NextBoss = 1.f + 3.f * U(), BossAt = -1.f, At[2] = { -1.f, -1.f }, Asked[2] = { 0.f, 0.f };
		for (float Now = 0.f; Now < 60.f; Now += 0.02f)
		{
			K.Prune(Now);
			if (BossAt < 0.f && Now >= NextBoss)
			{
				StrikeBook::Entry X; X.Foe = 1; X.At = Now + 1.25f; X.YawDeg = 0.f;
				BossAt = K.Claim(X, Clear, 2);
				Check(BossAt >= Now + 1.25f - 1e-3f, "1: a claimed blow is never sooner than its own tell");
				if (BossAt > Now + 1.27f) ++Late;
				Check(BossAt < Now + 1.25f + 1.4f, "1: and it does not wait long");
			}
			if (BossAt > 0.f && Now >= BossAt) { K.Landed(1, Now); Lands.push_back({ Now, 1 }); BossAt = -1.f; NextBoss = Now + 1.5f + 3.f * U(); ++Boss; }
			for (int I = 0; I < 2; ++I)
			{
				if (At[I] < 0.f && Now >= Asked[I])
				{
					StrikeBook::Entry X; X.Foe = 2 + I; X.YawDeg = I ? 60.f : -60.f; X.bSeen = true; X.Asked = Asked[I];
					float Wait = 0.f;
					if (K.Ask(X, Now, 0.76f, Clear, 2, Wait)) At[I] = Now + 0.76f;
				}
				if (At[I] > 0.f && Now >= At[I]) { Lands.push_back({ Now, 2 + I }); At[I] = -1.f; Asked[I] = Now + 0.85f; ++Theirs; }
			}
		}
		for (size_t I = 0; I + 2 < Lands.size(); ++I) Check(Lands[I + 2].first - Lands[I].first > StrikeBook::Pair, "1: never three blows within one roll");
	}
	Check(Boss > 1000 && Theirs > 2000 && Late > 50, "1: all of them strike, and his tell is longer when two are in the air");
	// it came down sooner than booked: the gap runs from there
	StrikeBook K;
	StrikeBook::Entry X; X.Foe = 1; X.At = 10.f;
	K.Claim(X, 1.05f, 2);
	K.Landed(1, 9.7f);
	Check(K.N == 1 && std::fabs(K.E[0].At - 9.7f) < 1e-4f, "1: where it landed");
	K.Landed(1, 9.9f);
	Check(std::fabs(K.E[0].At - 9.7f) < 1e-4f, "1: landed is landed");
}
// the fights with a pace of their own. Their recorded pairs (108 runs), each begun one second after the other
static void Paced_()
{
	struct FBlow { float Start, Tell; EBlow B; float DistM; };
	const FBlow Bash{ 0.f, 0.85f, EBlow::Bash, 2.6f }, Fire{ 0.f, 0.72f, EBlow::Fire, 10.8f }, Quick{ 1.f, 0.70f, EBlow::Strike, 2.f }, Lunge{ 1.f, 0.70f, EBlow::Lunge, 3.8f }, Slow{ 1.f, 0.85f, EBlow::Bash, 2.6f };
	const auto Lands = [](const FBlow& X) { return X.Start + X.Tell + ContactAfter(X.B, X.DistM); };
	for (const auto& P : { std::make_pair(Bash, Quick), std::make_pair(Bash, Lunge), std::make_pair(Fire, Quick), std::make_pair(Fire, Lunge), std::make_pair(Fire, Slow) })
		for (const bool bSeen : { true, false })
			for (const float Yaw : { 0.f, 60.f, 170.f })
			{
				StrikeBook Air;
				StrikeBook::Entry A, X;
				A.Foe = 1; A.At = Lands(P.first); A.bStarted = true; Air.E[Air.N++] = A;
				X.Foe = 2; X.At = Lands(P.second); X.YawDeg = Yaw; X.bSeen = bSeen; X.bStarted = true;
				const float At = ClearOfRoll(X, Air), Gap = std::fabs(At - A.At);
				const std::string Who = std::string(NameOf(P.first.B)) + " and " + NameOf(P.second.B) + (bSeen ? "" : ", unseen") + ", " + std::to_string(static_cast<int>(Yaw)) + " degrees: " + std::to_string(Gap) + " s";
				Check(Gap >= StrikeBook::Floor - 0.01f || (Gap <= StrikeBook::Pair + 1e-3f && bSeen && Yaw <= StrikeBook::PairArcDeg), "1: in a paced fight too one roll meets both or the next roll the second: " + Who);
				Check(At >= X.At && At <= X.At + 1.2f, "1: never sooner than its own tell, nor long after it: " + Who);
			}
	// clear of the other as it is, or alone: not touched
	StrikeBook Air;
	StrikeBook::Entry A, X;
	X.Foe = 2; X.At = 3.f;
	Check(ClearOfRoll(X, Air) == 3.f, "1: alone it lands when it lands");
	A.Foe = 1; A.At = 2.1f; A.bStarted = true; Air.E[Air.N++] = A;
	Check(ClearOfRoll(X, Air) == 3.f, "1: a roll's length after another too");
	// the arrow for one winding up out of the picture reaches as far as the blow does
	for (EBlow B : { EBlow::Fire, EBlow::WickBolt, EBlow::Thorns, EBlow::Gale, EBlow::Still, EBlow::Bolt, EBlow::Wave }) Check(ArrowReachCm(B) >= 1200.f, std::string("2: the arrow reaches as far as the blow: ") + NameOf(B));
	for (EBlow B : { EBlow::Strike, EBlow::Lunge, EBlow::Heavy, EBlow::Bash, EBlow::Grab, EBlow::Spray, EBlow::Slam, EBlow::Sweep }) Check(ArrowReachCm(B) == 900.f, std::string("2: and no farther for one from beside him: ") + NameOf(B));
}
static void Shelter_()
{
	const Vec2 Arin{ 0.f, 0.f };
	for (EFoe F : { EFoe::Wickeye, EFoe::Warden })
		for (float D = 1.5f; D < 14.f; D += 0.25f) for (float Side : { -3.f, 3.f }) for (float Yaw = 0.f; Yaw < 6.2f; Yaw += 0.4f)
		{
			const float C = std::cos(Yaw), S = std::sin(Yaw);
			const Vec2 Shield{ C * D, S * D }, Me{ C * (D + 4.f) - S * Side, S * (D + 4.f) + C * Side };
			Vec2 At;
			const bool b = ShelterAt(F, Arin, Shield, Me, At);
			const float From = std::hypot(At.X, At.Y);
			if (D < ShelterLeastM(F) - 2.f) Check(!b, "7: no shelter where he could not shoot well");
			if (!b) continue;
			Check(From >= ShelterLeastM(F) - 1e-3f && From <= ShelterMostM + 1e-3f, "7: a shooter's place is in a shooter's range");
			Check(InWay(At, Arin, Shield) == 0, "7: from his place the line to Arin passes the shield (the bolt that ended in the bearer's back)");
			Check((-S * At.X + C * At.Y) * Side > 0.f, "7: on the side he comes from");
			// how near the shield the bolt passes
			const float Off = std::fabs(At.X * Shield.Y - At.Y * Shield.X) / From;
			Check(Off > BoltHalfM + 0.2f && Off < 2.f, "7: past his shoulder, still beside him");
		}
	Vec2 At;
	Check(ShelterAt(EFoe::Wickeye, Arin, { 8.f, 0.f }, { 12.f, 1.f }, At) && !ShelterAt(EFoe::Wickeye, Arin, { 3.f, 0.f }, { 12.f, 1.f }, At) && ShelterAt(EFoe::Warden, Arin, { 5.f, 0.f }, { 9.f, 1.f }, At), "7: not behind a shield that fights at arm's length");
	// 9: who stands in the way, now or by the time the bolt is there
	Check(InWay({ 0, 0 }, { 10, 0 }, { 5, 0.5f }) == 1 && InWay({ 0, 0 }, { 10, 0 }, { 5, -0.5f }) == -1 && InWay({ 0, 0 }, { 10, 0 }, { 5, 1.2f }) == 0 && InWay({ 0, 0 }, { 10, 0 }, { 11, 0 }) == 0 && InWay({ 0, 0 }, { 10, 0 }, { -1, 0 }) == 0, "9: in the line, and which side");
	Check(WillBeInWay({ 0, 0 }, { 10, 0 }, { 5, 2.5f }, { 0, -4.f }) == 1 && WillBeInWay({ 0, 0 }, { 10, 0 }, { 5, 2.5f }, { 0, 4.f }) == 0, "9: a friend who walks into it");
}
static void Seek_()
{
	// Arin waits behind a round rock; the archer behind it finds him, whatever its size, and ends no further than he began
	for (float Rock : { 1.5f, 2.5f, 4.f, 5.5f }) for (int Seed = 1; Seed <= 4; ++Seed) for (float Gap : { 0.8f, 1.5f }) for (float Off : { -0.3f, 0.f, 0.3f })
	{
		const float Rx = Gap + Rock;
		float X = Rx + Rock + 4.f, Y = Off * Rock, Blind = 0.f;
		auto Sees = [&] { const float L = std::hypot(X, Y), Along = (Rx * X) / L; return std::fabs(Rx * Y) / L > Rock || Along < 0.f || Along > L; };
		while (Blind < 60.f && !Sees() && std::hypot(X, Y) > 6.f)
		{
			const float L = std::hypot(X, Y), Ux = -X / L, Uy = -Y / L;
			const Step St = SeekStep(Blind, Seed);
			X += (-Uy * St.Across + Ux * St.In) * SeekMps * 0.05f;
			Y += (Ux * St.Across + Uy * St.In) * SeekMps * 0.05f;
			// (the rock holds him off: he slides along it)
			const float Dx = X - Rx, Dy = Y, R = std::hypot(Dx, Dy);
			if (R < Rock + 0.4f) { X = Rx + Dx / R * (Rock + 0.4f); Y = Dy / R * (Rock + 0.4f); }
			Blind += 0.05f;
		}
		Check(Blind < 20.f, "8: he finds a line, or comes close enough to go round on foot, within 20 s");
	}
	// in the open air of the rule: every second without sight brings him nearer, and no way is kept for ever
	float In = 0.f;
	bool bLeft = false, bRight = false;
	for (float T = 0.f; T < 30.f; T += 0.1f)
	{
		const Step St = SeekStep(T, 3);
		Check(St.In >= 0.4f && std::hypot(St.Across, St.In) <= 1.01f, "8: always inward, at a walk he has");
		In += St.In * SeekMps * 0.1f;
		bLeft = bLeft || St.Across < 0.f;
		bRight = bRight || St.Across > 0.f;
	}
	Check(In > 40.f && bLeft && bRight, "8: both ways, and in");
	Check(SeekStep(0.f, 1).Across * SeekStep(0.f, 2).Across < 0.f, "8: two archers go two ways");
}
static void Marks_()
{
	// a boss's wind-up of 1.2 s at 60 frames: the ground is traced when the ring is laid, not 72 times
	MarkState Mk;
	int Trace = 0, Slide = 0, Glow = 0;
	auto Tick = [&](const MarkPlace& P) { const EMarkWork Wk = Mk.Need(P); (Wk == EMarkWork::Trace ? Trace : Wk == EMarkWork::Slide ? Slide : Glow) += 1; };
	for (int I = 0; I < 72; ++I) Tick({ 3.f, 4.f, 10.f, 4.6f, 180.f, false });
	Check(Trace == 1 && Slide == 0 && Glow == 71, "marks: a ring that holds still is laid once");
	Mk.Down();
	Trace = Slide = Glow = 0;
	Tick({ 3.f, 4.f, 10.f, 4.6f, 180.f, false });
	Check(Trace == 1, "marks: taken up and laid again, it is traced again");
	// it follows a running Arin (5.9 m/s) for half a second: once every half metre, sliding between
	Trace = 0;
	for (int I = 1; I <= 30; ++I) Tick({ 3.f + 5.9f * static_cast<float>(I) / 60.f, 4.f, 10.f, 4.6f, 180.f, false });
	Check(Trace >= 4 && Trace <= 6 && Slide >= 20, "marks: a ring that follows him is traced every half metre");
	// a lane that turns with the boss
	Mk.Down();
	Trace = Slide = Glow = 0;
	for (int I = 0; I < 60; ++I) Tick({ 0.f, 0.f, static_cast<float>(I), 9.f, 0.f, true });
	Check(Trace == 6 || Trace == 5, "marks: a lane is traced every ten degrees");
	Trace = 0;
	Tick({ 0.f, 0.f, 59.f, 6.f, 0.f, true });
	Tick({ 0.f, 0.f, 59.f, 6.f, 180.f, false });
	Check(Trace == 2, "marks: another size or shape is laid anew");
	Trace = Slide = 0;
	for (int I = 0; I < 40; ++I) Tick({ 0.f, 0.f, static_cast<float>(I) * 9.f, 6.f, 180.f, false });
	Check(Trace == 0 && Slide == 0, "marks: a full ring does not mind which way he faces");
}
static void HelpBook_()
{
	// a later boss, beat 12, her checkpoint 'ring' at beat 9: each defeat puts him back there
	HelpBook H;
	for (int D = 1; D <= 5; ++D)
	{
		H.Died(4, 12);
		for (int Beat = 9; Beat <= 12; ++Beat) Check(!H.Reached(4, Beat), "11: the way back to her is not a victory");
		Check(H.Deaths() == D, "11: the deaths add up from a checkpoint before the boss");
	}
	Check(HelpFor(EMode::Story, H.Deaths()).FoeHealth == 0.9f && HelpFor(EMode::Story, H.Deaths()).Tells == 1.25f, "11: and after five the full help is there");
	// he dies on the way as well: both are kept
	H.Died(4, 10);
	Check(H.Deaths() == 5 && !H.Reached(4, 10) && H.Reached(4, 11) && H.Deaths() == 5, "11: the wave before her is passed, she is not");
	Check(H.Reached(4, 13) && H.Deaths() == 0 && H.N == 0, "11: she is beaten: the help ends");
	H.Died(4, 3);
	Check(H.Reached(5, 0) && H.Deaths() == 0, "11: another chapter, and it is gone");
	for (int I = 0; I < 20; ++I) H.Died(6, I);
	Check(H.N == HelpBook::Most && !H.Reached(6, 14), "11: a small book");
}

static void Wiring_(const std::string& Root)
{
	const std::string D = Root + "/LastGod/Source/LastGod/";
	const auto Priv = [&](const char* N) { return ReadFile(D + "Private/" + N + ".cpp"); };
	const std::string Mind = Priv("LGFoeMind"), Enemy = Priv("LGEnemy"), Foes_ = Priv("LGFoes"), Boss = Priv("LGBossMovesRuntime"), Veyr = Priv("LGVeyrFight"), Tok = Priv("LGAttackTokenSubsystem"), Arin = Priv("LGCharacter"), Mode = Priv("LGGameMode"), Touch = Priv("LGTouch"), Hud = Priv("LGHUD"), Orbs = Priv("LGGameplay");
	for (const char* C : { "lg.FoeTurns", "lg.FoeTells", "lg.FoeOpenings", "lg.FoeDistance", "lg.FoeRush", "lg.FoeHabits", "lg.FoeGaits", "lg.FoeAim", "lg.FoeOwnBlows", "lg.FoeHowl", "lg.FoeHelp" }) Check(::Has(Mind, C), std::string("wired: a switch of its own: ") + C);
	Check(::Has(Mind, "TEXT(\"lg.FoeRules\"), 2047") && ::Has(Mind, "return !bDummy && !GuardMount.IsValid() && FB::Has(FoeRules(), R) && (!InPacedFight() || (R != FB::Turns && !bYardFight));"), "wired: the mask; never a staged foe (the drake's rider) nor the drum yard's guards");
	// (the drum yard's pace switches all of it off. A beat of the story that sets a pace, as 1.0.50's ambush is to, keeps everything but the turns)
	Check(::Has(Mind, "if (bPacedFight && !bWas) bYardFight = static_cast<bool>(TActorIterator<ALGDrumback>(GetWorld()));") && ::Has(Mind, "GuardMount.IsValid() || InPacedFight()) return;"), "wired: whose pace it is, the yard's or a beat's; the waiting walk is the pace's in both");
	Check(::Has(Mind, "FindConsoleVariable(TEXT(\"lg.QuietHelp\"), false)") && ::Has(Mind, "if (QuietHelp && QuietHelp->GetInt() != 0) Rules &= ~static_cast<int32>(FB::Help);") && ::Has(Mode, "ALGEnemy::FoeRules() & LGCore::FoeBrain::Help"), "wired: never two helps after a defeat at once");
	// a packaged game gives our names back in the first spelling anybody gave them: "Thorns", "Wave" (12 runs of 12). The rules compare letter by letter
	for (const char* N : { "LGFoeMind", "LGFoeBody" })
	{
		const std::string S = Priv(N);
		for (size_t At = S.find("TCHAR_TO_UTF8("); At != std::string::npos; At = S.find("TCHAR_TO_UTF8(", At + 1))
		{
			const std::string Call = S.substr(At, S.find('\n', At) - At);
			const size_t Text = Call.find(".ToString()");
			Check(Text == std::string::npos || Call.compare(Text + 11, 10, ".ToLower()") == 0, std::string("wired: a name goes to a rule in small letters: ") + N + ": " + Call.substr(0, 90));
		}
	}
	Check(::Has(Mind, "FB::BlowOf(N.IsNone() ? \"\" : TCHAR_TO_UTF8(*N.ToString().ToLower()), bLunge, bHeavy);") && Mind.find("FB::BlowOf(") == Mind.rfind("FB::BlowOf("), "wired: one place turns a name into a blow");
	Check(::Has(Mind, "Unleashed() ? (Cmd"), "wired: none of it under lg.FoeAggro 2");
	// 1
	Check(::Has(Tok, "GetGameTime() >= BreatheUntil && Enemy->AskTurn(bRanged)") && ::Has(Mind, "Tokens->Book.Ask(") && ::Has(Tok, "Book.Breathe(") && ::Has(Mind, "FB::FlankSpot(") && ::Has(Enemy, "MindChase(Dt, Dist, U, Want)"), "1 wired: a blow asks the book; those who wait run to a flank; a parry moves the book");
	Check(::Has(Mind, "else if (InPacedFight() && !IsBoss() && !bDraw)") && ::Has(Mind, "FB::ClearOfRoll(Entry(this, LandAt), Air)") && ::Has(Mind, "X.bSeen = InLens(this);"), "1 wired: in a fight with a pace of its own the landing is held clear, not the turn");
	Check(::Has(Enemy, "FoeBrain::StringBlows(") && ::Has(Enemy, "!MindString(Dist,"), "1 wired: strings by the number alive, and only with a place");
	Check(::Has(Foes_, "bAsks = !Rule(LGCore::FoeBrain::Turns) || (State == ELGFoeState::Chase && Cooldown <= 0.f"), "1 wired: only a foe that means to start takes a place");
	// 2, 3: last of all in SetState, after the mode and the pace
	const size_t ModeAt = Enemy.find("LGCore::Difficulty::UnleashedWindup(M, Duration, Pace)"), MindAt = Enemy.find("Duration = MindWindup(Authored, Duration"), TimerAt = Enemy.find("	Timer = Duration;");
	Check(ModeAt != std::string::npos && ModeAt < MindAt && MindAt < TimerAt && ::Has(Enemy, "Duration = MindRest(Authored, Duration);"), "2, 3 wired: the shortest tell and the opening come after every multiplier");
	Check(::Has(Mind, "FB::FlashAt(Tell, Contact)") && ::Has(Mind, "WindupDuration / C, BlowContact, IsRedBlow());") && ::Has(Mind, "FB::Glow(") && ::Has(Mind, "guardSpark"), "2 wired: the glow and the flash with its spark");
	// (his grab glowed blue, and neither it nor his leap had a flash to press on)
	Check(::Has(Boss, "MindMoveTell(BossMoveT, BMv::GrabTell + BossMoveWait, BMv::GrabLunge);") && ::Has(Boss, "MindMoveTell(BossMoveT, Tell, BMv::LeapAir);") && ::Has(Mind, "MindGlow(ElapsedS / C, TellS / C, ContactS / C, true);"), "2 wired: his grab and his leap are red, with the flash as long before they meet him");
	Check(::Has(Enemy, "LGCore::FoeBrain::CapBlow(Felt, From->IsBoss(), FullHealth)") && ::Has(Hud, "E->ArrowReach()") && ::Has(ReadFile(D + "Public/LGEnemy.h"), "FoeBrain::ArrowReachCm(PresentBlow())") && ::Has(Touch, "#elif PLATFORM_IOS") && ::Has(Touch, "TriggerMobileHaptics"), "2 wired: the caps, the arrow, the iPhone's tap");
	for (const std::string* F : { &Enemy, &Foes_, &Veyr }) Check(::Has(*F, "MindClip("), "2 wired: clips last as long as the real tell");
	Check(::Has(Enemy, "if (InOpening() || (Resting() && PosePlay.Clip)) { NoteReject(TEXT(\"opening\")); return false; }") && ::Has(Foes_, "!ShieldWide()") && ::Has(Arin, "PerfectBreather"), "3 wired: no guard inside the opening, the shield wide, the breather");
	// 4, 5
	Check(::Has(Mind, "Picker.Choose(W, Dist") && ::Has(Mind, "MindMarks(") && ::Has(Foes_, "FoeBrain::LaneHalfDeg"), "4 wired: the choice, the pace, the marks, the lane");
	Check(::Has(Boss, "if (bRushing) return TickRush(Dt);") && Boss.find("if (bRushing) return TickRush(Dt);") < Boss.find("SetActorHiddenInGame(true)"), "5 wired: the rush in place of the vanish");
	// 6-11
	Check(::Has(Mind, "Tokens->Habit.Note(") && ::Has(Tok, "Habit.NoteString(") && ::Has(Mind, "Tokens->HabitNow()") && ::Has(Foes_, "What == TEXT(\"smash\")") && ::Has(Tok, "MindChapter > 1 && !IsHeldBack() && !MindHelp.bNoHabits"), "6 wired: what he does, who answers, and never in Chapter I or the practice");
	Check(::Has(Mind, "FB::GaitMps(K, Dist)") && ::Has(Enemy, "FoeBrain::TurnDegS(BrainKind())") && ::Has(Mind, "MindShelter(Goal)") && ::Has(Foes_, "MindShelter(Goal)"), "7 wired: the walks, the shield's slow turn, the shooters behind it");
	Check(::Has(Foes_, "FoeBrain::LobAt(") && ::Has(Foes_, "MarkLanding(To, T)") && ::Has(Foes_, "HasSight() && Tokens->MayStartRanged(this)") && ::Has(Mind, "FB::SightEvery"), "8 wired: the lead, the ring, the sight");
	Check(::Has(Foes_, "MindFriends(LastBlow)") && ::Has(Mind, "FB::FriendHurt(Health->GetHealth())") && ::Has(Foes_, "Friend->HurtByFriend()"), "9 wired: blows, lobs and bolts among friends");
	Check(::Has(Mind, "Choke.Struck(") && ::Has(Enemy, "if (IsBoss() && !bChoking) NoteBossStruck();") && ::Has(Veyr, "FoeBrain::HowlLine"), "10 wired: the howl is choked, and those blows never drive him off");
	// what does not ask is claimed, nothing of his own cuts his rest, the archer's line, the marks
	Check(::Has(Mind, "Tokens->Book.Claim(X, Tokens->ClearGap(), Tokens->GroupCap()); At > X.At") && Boss.find("BossMoveWait = M == BMv::EMove::Grab ? MindClaim(") != std::string::npos && ::Has(Boss, "M == BMv::EMove::LeapSmash ? MindClaim("), "1 wired: his grab and his leap stand in the book");
	Check(::Has(Boss, "BossMoveT >= BMv::GrabTell + BossMoveWait") && ::Has(Boss, "LGCore::MardunFight::LeapTell : BMv::LeapTell) + BossMoveWait;") && ::Has(Mind, "MindClaim(Rush.Seconds"), "1 wired: his tell is that much longer, and the rush's blow is booked as he sets off");
	Check(::Has(Foes_, "(bMardunString || MindString(Dist, LGCore::FoeStrings::StringWindup") && ::Has(Arin, "if (bSeized && From && !From->InBossMove()"), "1 wired: a string asks; nobody strikes a lifted Arin");
	Check(::Has(Boss, "In.bOpening = InOpening();") && ::Has(Boss, "BossMovesState.OnHit(GetWorld()->GetTimeSeconds()) && !InOpening()") && ::Has(Boss, "LastBlow = M == BMv::EMove::Grab ?"), "3 wired: no move of his cuts the opening, and after his own moves he rests as after a red blow");
	Check(::Has(Mind, "FB::ShelterAt(") && ::Has(Mind, "FB::WillBeInWay(") && ::Has(Foes_, "if (MindInWay() != 0)") && ::Has(Foes_, "AddMovementInput(MindSeek(U), 1.f)") && ::Has(Foes_, "if (!HasSight()) return false;") && ::Has(Mind, "Want = MindSeek(U) * FB::SeekMps;"), "7, 8, 9 wired: beside the shield, never into a back, and in when he sees nobody");
	{
		const size_t A = Foes_.find("void ALGFireOrb::MarkLanding("), Z = Foes_.find("void ALGFireOrb::Tick(float Dt)");
		Check(A != std::string::npos && A < Z && Foes_.substr(A, Foes_.find("void ALGEnemy::MakeLobMark()") - A).find("NewObject") == std::string::npos && ::Has(Foes_, "LobRing.Num() < 10") && ::Has(Boss, "BossMarks.Need(Now)") && ::Has(Mind, "FoeThink: %.3f ms a frame"), "speed wired: a throw makes nothing new, marks are traced once, and the cost is in the log");
	}
	Check(::Has(Mode, "FoeBrain::HelpFor(") && ::Has(Mode, "HelpDied.Died(Chapter, HelpBeatIndex());") && ::Has(Mode, "HelpDied.Reached(Chapter, HelpBeatIndex())") && ::Has(Mode, "TEXT(\"devFoeHelp\")") && ::Has(Orbs, "TakeExtraOrb()"), "11 wired: deaths on one beat");
}

int main(int Argc, char** Argv)
{
	const std::string Ue5 = Argc > 1 ? Argv[1] : ".";
	Turns_(); SlowPhones_(Ue5); Tells_(); Openings_(); Distance_(); Rush_(); Habits_(); Gaits_(); Aim_(); OwnBlows_(); Howl_(); Help_(); Claims_(); Paced_(); Shelter_(); Seek_(); Marks_(); HelpBook_(); Wiring_(Ue5);
	Check(!ReadFile(Ue5 + "/LastGod/Source/LastGod/Public/LGCore/LGFoeBrain.h").empty() && ::Has("ab", "b"), "the header is where the runner looks");
	std::printf("foe brain: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
