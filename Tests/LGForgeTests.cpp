// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// G10: the birth of the blades (LGCore/LGForge.h). The whole 5.5 s walked through at several rates of pictures: the light goes sign,
// arms, grip, point, parting, chains, blades, play, in that order and each before the next; he never has nothing in his hands and never
// the sword and the chains together, seen to the end or skipped at any moment; nothing jumps, nothing flickers, nothing is pale; the
// picture's cost stays in its budget; his father stands where the lens is made for and is carried off alive in the awakening. Then the
// Unreal side: that the scene, the chains, the sign and the father ask these rules and nothing else.
// Build and run: Tests/run-tests.sh (forge-tests).
#include "LGCore/LGForge.h"
#include "LGCore/LGFatherRaid.h"
#include "LGCore/LGFlow.h"
#include "LGCore/LGMark.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>

using namespace LGCore;
using namespace LGCore::Forge;

namespace
{
	int Checks = 0, Failures = 0;
	void Check(bool bOk, const std::string& What)
	{
		++Checks;
		if (bOk) return;
		if (++Failures <= 60) std::printf("  FAIL [forge] %s\n", What.c_str());
	}
	std::string Num(double V) { char B[32]; std::snprintf(B, sizeof B, "%.3f", V); return B; }
	std::string ReadFile(const std::string& P) { std::ifstream F(P); std::stringstream S; S << F.rdbuf(); return S.str(); }
	bool Has(const std::string& S, const std::string& What) { return S.find(What) != std::string::npos; }
	std::string Body(const std::string& Src, const std::string& Signature)
	{
		const size_t At = Src.find(Signature);
		if (At == std::string::npos) return {};
		const size_t Open = Src.find('{', At);
		int Deep = 0;
		for (size_t I = Open; I < Src.size(); ++I)
			if (Src[I] == '{') ++Deep;
			else if (Src[I] == '}' && --Deep == 0) return Src.substr(Open, I - Open + 1);
		return {};
	}
	double Far(const V3& A, const V3& B) { return std::sqrt((A.R - B.R) * (A.R - B.R) + (A.U - B.U) * (A.U - B.U) + (A.F - B.F) * (A.F - B.F)); }
	double Len(const V3& A) { return Far(A, { 0.0, 0.0, 0.0 }); }
	// the light an eye sees of a colour
	double Bright(const FShine& S) { return 0.2126 * S.R + 0.7152 * S.G + 0.0722 * S.B; }
	constexpr double Step = 1.0 / 240.0;
	double Over01(double K) { return std::min(1.0, std::max(0.0, K)); }
	template <class F> double First(F Is) { for (double T = Begins; T < Ends; T += Step) if (Is(T)) return T; return 1e9; }
}

static void Order()
{
	const double Sign = First([](double T) { return SignAt(T) > 0.0; }), Arms = First([](double T) { const FLook L = LookAt(EPiece::Veins, T); return L.bShown && L.Front > 0.05; }),
		Fists = First([](double T) { const FLook L = LookAt(EPiece::Fist, T); return L.bShown && L.Front >= 0.95; }),
		Grip = First([](double T) { const FLook L = LookAt(EPiece::Sword, T); return L.bShown && L.Front > 0.0; }),
		Point = First([](double T) { const FLook L = LookAt(EPiece::Sword, T); return L.bShown && L.Front >= 1.0; }),
		Runs = First([](double T) { return LookAt(EPiece::Sword, T).bShown && LookAt(EPiece::Sword, T).Run > 0.1; }),
		Parts = First([](double T) { return HandsAt(T).bHalves; }), Chain = First([](double T) { const FLook L = LookAt(EPiece::Coil, T); return L.bShown && L.KeepTo > 0.1; }),
		Blades = First([](double T) { const FLook L = LookAt(EPiece::Brand, T); return L.bShown && L.KeepTo > 0.1; }), Whole = First([](double T) { return HandsAt(T).bBlades; });
	const double In[] = { Begins, Sign, Arms, Fists, Grip, Point, Parts, Chain, Blades, Whole, Ends };
	const char* const Of[] = { "the scene's cut", "the sign", "the light in his arms", "the light in his fists", "the grip", "the point", "the parting", "the chains", "the blades", "the game's own blades", "play" };
	for (int I = 1; I < 11; ++I) Check(In[I] > In[I - 1] && In[I] < 1e8, std::string(Of[I]) + " comes after " + Of[I - 1] + " (" + Num(In[I]) + " after " + Num(In[I - 1]) + ")");
	Check(Runs > Grip && Runs < Parts, "the steel begins to run before it parts (" + Num(Runs) + ")");
	Check(Grip - Arms > 0.8, "the fire is his: his arms glow for " + Num(Grip - Arms) + " s before the steel shows anything");
	for (double T = Begins; T < CutB; T += Step) Check(!LookAt(EPiece::Sword, T).bShown && HandsAt(T).bSword, "in the first picture his father's sword is steel and dark (" + Num(T) + ")");
	// what rises only rises, what falls only falls
	const auto Climbs = [](const char* What, EPiece P, double FLook::* N, double From, double To, double Sign1)
	{
		double Was = LookAt(P, From).*N;
		for (double T = From; T < To; T += Step) { const double Now = LookAt(P, T).*N; Check((Now - Was) * Sign1 >= -1e-9, std::string(What) + " never goes back (" + Num(T) + ")"); Was = Now; }
	};
	Climbs("the light in him", EPiece::Veins, &FLook::Front, Begins, Ends, 1.0);
	Climbs("the glow on the blade", EPiece::Sword, &FLook::Front, Begins, PartsFrom, 1.0);
	Climbs("the steel round his arm", EPiece::Flow, &FLook::KeepTo, WindsFrom, HardAt, 1.0);
	Climbs("the chain", EPiece::Coil, &FLook::KeepTo, HardensFrom, CoolAt, 1.0);
	Climbs("the blade", EPiece::Brand, &FLook::KeepTo, FallsFrom, CutD, 1.0);
	Climbs("a half", EPiece::Half, &FLook::KeepTo, PartsFrom, CutD, -1.0);
	Check(LookAt(EPiece::Coil, CoolAt - Step).KeepTo > 0.999 && LookAt(EPiece::Brand, CutD - Step).KeepTo > 0.999 && LookAt(EPiece::Flow, WoundAt).KeepTo > 0.999, "each is whole when the game's own takes its place");
	Check(LookAt(EPiece::Coil, CoolAt - Step).Behind < 0.02 && LookAt(EPiece::Coil, CoolAt - Step).Ahead * (1.0 - std::min(1.0, LookAt(EPiece::Coil, CoolAt - Step).Front)) <= 0.0, "and cold: nobody sees the change");
	for (double T = HardensFrom; T < HardAt; T += Step) Check(LookAt(EPiece::Flow, T).KeepFrom <= LookAt(EPiece::Coil, T).KeepTo + 0.02, "no bare arm between the hard chain and the running steel (" + Num(T) + ")");
}

static void HandsNeverEmpty()
{
	bool bWasChains = false;
	for (double T = Begins; T < Ends + 0.5; T += Step)
	{
		const FHands H = HandsAt(T);
		const std::string S = " at " + Num(T);
		Check(H.bSword || H.bSteel || H.bHalves || H.bChains, "his hands are not empty" + S);
		Check(!(H.bSword && (H.bSteel || H.bHalves || H.bChains)) && !(H.bSteel && (H.bHalves || H.bChains)), "one sword, or what it became, never both" + S);
		Check(!(H.bBlades && H.bHalves), "no half of a sword beside a finished blade" + S);
		Check(!H.bBlades || H.bChains, "no blade without its chain" + S);
		Check(!(H.bWound && LookAt(EPiece::Coil, T).bShown) && (H.bWound || T < CoolAt), "one chain round each arm, not two" + S);
		Check(!H.bWound || !LookAt(EPiece::Flow, T).bShown, "nor steel running over the finished chain" + S);
		Check(T < HardAt || T >= Ends || H.bWound || LookAt(EPiece::Coil, T).bShown, "and from the hardening on never none" + S);
		Check(T >= HardensFrom || (!H.bWound && !LookAt(EPiece::Coil, T).bShown), "no chain on his arm before it is made" + S);
		Check(H.bBlades != LookAt(EPiece::Brand, T).bShown || T < FallsFrom, "the made blade or the game's own" + S);
		Check(!bWasChains || H.bChains, "the chains once there stay" + S);
		bWasChains = H.bChains;
	}
	const FHands End = HandsAt(Ends);
	Check(End.bChains && End.bBlades && End.bWound && !End.bHangs && End.In == 1.0 && std::fabs(End.Hang - Held) < 1e-9 && std::fabs(End.BladeHeat - 0.35) < 1e-9 && End.Red == 0.0 && std::fabs(End.Own - 1.0) < 1e-9, "at the end he holds them as play does: in his fists, at the heat they carry there, in their own colour");
	// skipped at any moment, the forge shown or not
	for (double T = 20.0; T < Ends + 0.2; T += Step)
	{
		const EAfter A = AfterAt(T, T >= Begins);
		const std::string S = "skipped at " + Num(T) + ": ";
		Check(A == EAfter::Burns ? T < PartsFrom : T >= PartsFrom, S + (T < PartsFrom ? "the sword is whole and goes up in his fire" : "there is no sword to burn"));
		if (A == EAfter::Burns) { Check(T < Begins || HandsAt(T).bSword || HandsAt(T).bSteel, S + "it is still one sword"); continue; }
		double Was = 9.0;
		for (double K = 0.0; K <= Burn + 0.02; K += 1.0 / 30.0)
		{
			const FHands H = CoolsAt(K, T);
			Check(H.bChains && H.bBlades && H.bWound && !H.bSword && !H.bSteel && !H.bHalves && !H.bHangs, S + "chains and blades in his fists at once, no steel of the sword");
			Check(H.Red <= Was + 1e-9, S + "and they only cool");
			Was = H.Red;
		}
		Check(CoolsAt(Burn, T).Red <= 1e-9 && std::fabs(CoolsAt(Burn, T).Own - 1.0) < 1e-9 && std::fabs(CoolsAt(Burn, T).BladeHeat - 0.35) < 1e-9, S + "cold after 0.42 s");
	}
	for (double T = 0.0; T < 60.0; T += 0.25) Check(AfterAt(T, false) == EAfter::Burns, "without the forge always today's way");
}

static void NothingJumps()
{
	// (a cut hides a jump of the lens, never one of his hands: they are the clip's)
	double Quick = 0.0, Swing = 0.0, Rest = 0.0;
	for (int H = 0; H < 2; ++H)
		for (double T = Begins + Step; T < Ends; T += Step)
		{
			Quick = std::max(Quick, Far(HeldAt(H, T), HeldAt(H, T - Step)) / Step);
			const V3 S = SwingAt(H, T);
			Swing = std::max(Swing, Len(S));
			if (T > TakenUp - 0.02) Rest = std::max(Rest, Len(S));
			if (T > FallsFrom + 0.02 && T < TakenUp) Check(Far(S, SwingAt(H, T - Step)) / Step < 3.0, "a hanging blade swings, it does not jump (" + Num(T) + ")");
			const FHands A = HandsAt(T), B = HandsAt(T - Step);
			if (A.bHangs && B.bHangs && std::fabs(T - CutD) > 2.0 * Step) Check(std::fabs(A.Hang - B.Hang) / Step < 3.0, "nor does its chain (" + Num(T) + ")");
		}
	Check(Quick < 4.0, "his fists move as a man's do (" + Num(Quick) + " m/s at the most)");
	Check(Swing > 0.02 && Swing < 0.17 && Rest < 0.01, "the blades swing a little (" + Num(Swing) + " m) and rest as he takes them up (" + Num(Rest) + ")");
	Check(Far(HeldAt(1, PartsFrom), HeldAt(0, PartsFrom)) < 0.10 && Far(HeldAt(0, PartedAt), HeldAt(1, PartedAt)) > 0.95, "he pulls his fists a metre apart");
	Check(ApartAt(PartsFrom) == 0.0 && ApartAt(PartedAt) == 1.0, "at the seam both halves lie where the sword lay");
	for (int H = 0; H < 2; ++H) Check(Far(BladeWay(H, PartsFrom), BladeWay(2, PartsFrom)) < 1e-9 && Len(BladeWay(H, 35.4)) > 0.999, "and point where it pointed");
	// a half is never without a fist: it is in its own from the first picture on, and at the seam they lie where the sword lay
	for (int H = 0; H < 2; ++H)
	{
		const auto Lies = [H](double T) { const V3 F = HeldAt(H, T), O = HalfOff(H, T); return V3{ F.R + O.R, F.U + O.U, F.F + O.F }; };
		Check(Far(Lies(PartsFrom), HeldAt(1, PartsFrom)) < 1e-9, "the half lies where the sword lay when the seam opens");
		for (double T = PartsFrom; T < CutD; T += Step)
		{
			Check(Len(HalfOff(H, T)) < (T < PartsFrom + SeamGone ? 0.10 : 0.01), "a half is in its own fist (" + Num(T) + ": " + Num(Len(HalfOff(H, T))) + " m off)");
			Check(T == PartsFrom || Len(HalfOff(H, T)) <= Len(HalfOff(H, T - Step)) + 1e-9, "and only comes nearer to it");
		}
		// they open before his face like a curtain, one to each side of his nose: 5 cm of a half stand off its middle, the lens is 0.1 m to his left
		for (double T = PartsFrom + 0.10; T < PartedAt; T += Step)
		{
			const V3 L = Lies(T), W = BladeWay(H, T);
			const double AtNose = L.R + W.R / W.U * (1.76 - L.U), Nose = -0.008;
			Check(H == 0 ? AtNose > Nose + 0.03 : AtNose < Nose - 0.03, "the halves part to both sides of his nose (" + Num(T) + ", " + (H ? "left " : "right ") + Num(AtNose) + ")");
		}
	}
	// the blades are caught, they do not vanish: the chain runs in over nine pictures while he still looks at his fist, they keep their flat to
	// the lens until the last third of it, and are red when the grips are in his fists
	Check(TakesUp > LooksAtHand && TakenUp <= LooksUp && TakenUp - TakesUp > 0.29 && TakenUp + LeftLater < StandsFrom - 0.1, "he looks at his fist while the chain comes in, and up with the blade in it");
	for (int H = 0; H < 2; ++H)
	{
		const double L = H ? LeftLater : 0.0;
		for (double T = TakesUp + L; T < TakenUp + L; T += Step) Check(T > TakesUp + L + 0.66 * (TakenUp - TakesUp) || CatchAt(H, T).Edge == 0.0, "the flat stays to the lens (" + Num(T) + ")");
		for (double T = CutD; T < Ends; T += Step) Check(std::fabs(CatchAt(H, T).Hang - CatchAt(H, T - Step).Hang) / Step < 3.0 || T == CutD, "a chain runs in, it does not jump (" + Num(T) + ")");
		Check(CatchAt(H, TakenUp + L).Edge == 1.0 && CatchAt(H, TakenUp + L).In == 1.0 && std::fabs(CatchAt(H, TakenUp + L).Hang - Held) < 1e-9 && CatchAt(H, TakenUp + L - 0.03).In < 1.0, "each grip lands as the clip's fist gives, the right one first");
	}
	Check(BladeFire(TakenUp + LeftLater) >= 0.5 && Shine(BladeFire(TakenUp)).R > 0.9, "red when they are caught (heat " + Num(BladeFire(TakenUp)) + ")");
	Check(BladeFire(RedOut) == 0.0 && RedOut < Ends - 0.03, "and cold before play");
	Check(BladeWay(0, PartedAt).R > 0.2 && BladeWay(1, PartedAt).R < -0.2, "each leans to its own side");
	Check(TakeWeight(Begins) == 1.0 && TakeWeight(StandsFrom) == 1.0 && TakeWeight(Ends - 1e-6) < 1e-6 && TakeWeight(Ends) == 0.0 && TakeWeight(Begins - 0.01) == 0.0, "the clip has all of him from the cut on and nothing any more as play begins");
	// a picture held or a slow phone: the same second shows the same thing
	for (double T = Begins; T < Ends; T += 0.137) Check(Far(SwingAt(0, T), SwingAt(0, T)) == 0.0 && LookAt(EPiece::Coil, T).Front == LookAt(EPiece::Coil, T).Front, "asked twice, answered once");
	// the drops
	int Seen = 0;
	for (int I = 0; I < Drops; ++I)
	{
		double From = 0.0;
		V3 Was{};
		for (double T = Begins; T < Ends; T += Step)
		{
			const FDrop D = DropAt(I, T);
			if (!D.bSeen) { From = From > 0.0 ? -1.0 : From; continue; }
			Check(From >= 0.0, "a drop falls once");
			if (From > 0.0) Check(D.At.U <= Was.U + 1e-9 && Far(D.At, Was) / Step < 6.5, "down, and not in jumps");
			if (From == 0.0) { From = T; ++Seen; Check(T >= RunsFrom, "none before the steel runs"); }
			Check(D.At.U > 0.0 && D.Size > 0.0 && D.Size <= DropMost && D.Long >= 1.0 && D.Long < 2.0, "over the ground, no bigger than a drop may be, its tail short");
			Was = D.At;
		}
	}
	// three at a time in the picture, from a moment after the steel begins to run to the end of the falling (the picture's lower edge at the
	// steel, on a phone: 0.95 m in B; in C from 0.98 m down as the lens goes back)
	for (double T = DropsFrom + 0.22; T < DropsTo; T += Step)
	{
		int In = 0;
		const double Low = T < CutC ? 0.95 : 0.98 - 1.1 * Over01((T - CutC) / (CutD - CutC));
		for (int I = 0; I < Drops; ++I) { const FDrop D = DropAt(I, T); In += D.bSeen && D.At.U > Low && D.Size > 0.8; }
		Check(In >= 3 && In <= 8, "three drops at a time (" + Num(T) + ": " + std::to_string(In) + ")");
	}
	// (0.68 cm across the belly; the lens of C ends 4.3 m off, 2400 points over 0.792 of that: 700 a metre)
	Check(0.0068 * DropLeast * 700.0 >= 5.0, "and none thinner than five points of a picture 1080 high");
	Check(Seen == Drops, "all of them are seen (" + std::to_string(Seen) + ")");
}

static void Light()
{
	// calm: no light of it goes up again once it has begun to fall, so there is nothing that could flicker, whatever a phone does with it
	const auto OneHill = [](const char* What, double (*F)(double), double Most)
	{
		double Was = 0.0, Top = 0.0;
		bool bFell = false;
		int Turns = 0;
		for (double T = Begins - 1.0; T < Ends + 0.5; T += 1.0 / 60.0)
		{
			const double V = F(T);
			if (V < Was - 1e-9) bFell = true;
			else if (V > Was + 1e-9 && bFell) { ++Turns; bFell = false; }
			Check(std::fabs(V - Was) <= Most, std::string(What) + " does not flash (" + Num(T) + ": " + Num(Was) + " to " + Num(V) + ")");
			Was = V;
			Top = std::max(Top, V);
		}
		Check(Turns == 0 && Top > 0.0 && Was == 0.0, std::string(What) + " rises once, falls once and is gone in play");
	};
	OneHill("the flame", FlameTall, 2.0);
	OneHill("the lamp", GlowAt, 0.10);
	Check(FlickerHz < 3.0 && FlickerPart <= 0.05, "the flames' own breath is under three a second and hardly to be seen");
	Check(GlowAt(Ends - 1e-3) == 0.0 && FlameTall(CoolAt) == 0.0, "out before the last picture");
	Check(FlameTall(LightHome) > 5.9 && FlameTall(LightHome) < 6.1 && FlameTall(CutC) > 13.9 && FlameTall(36.0) > 24.9, "6, 14 and 25 cm high");
	// the whole blade's light: no picture of 30 a second is brighter than the last by more than a fifth of the brightest
	double WasB = 0.0;
	const double Most = Bright(Shine(1.12));
	for (double T = GlowFrom; T < PartsFrom; T += 1.0 / 30.0)
	{
		const FLook L = LookAt(EPiece::Sword, T);
		double Sum = 0.0;
		for (int I = 0; I < 20; ++I) { const double K = std::min(1.0, std::max(0.0, (L.Front - (I + 0.5) / 20.0) / L.Soft)); Sum += Bright(Shine(L.Ahead + (L.Behind - L.Ahead) * K)) / 20.0; }
		Check(std::fabs(Sum - WasB) < 0.2 * Most, "the steel gets hot, it does not flash (" + Num(T) + ")");
		WasB = Sum;
	}
	// its colour
	FShine Was;
	for (double H = 0.0; H <= 1.3; H += 0.01)
	{
		const FShine S = Shine(H);
		Check(S.R >= S.G && S.G >= S.B && S.R >= Was.R - 1e-9, "never blue, never pale, only brighter (heat " + Num(H) + ")");
		Check(S.B <= 0.03 * S.R, "warm at every heat (" + Num(H) + ")");
		Was = S;
	}
	Check(Shine(0.0).R == 0.0 && Shine(0.5).G < 0.15 * Shine(0.5).R && Shine(1.0).G > 0.25 * Shine(1.0).R && Shine(1.0).G < 0.32 * Shine(1.0).R, "nothing, red, warm yellow and no lemon");
	Was = {};
	for (double T = CutD; T < Ends; T += Step) { const double H = BladeFire(T); Check(T == CutD || Shine(H).R <= Was.R + 1e-9, "the blades only cool"); Was = Shine(H); }
	const FLook Last = LookAt(EPiece::Brand, CutD - Step);
	Check(std::fabs(BladeFire(CutD) - 0.5 * (Last.Behind + Last.Ahead)) < 0.25, "the game's own blade is as hot as the made one it takes over from (" + Num(BladeFire(CutD)) + ")");
	// the sign, through the game's own easing
	Mark::State S;
	const Mark::Params P;
	double V = 0.0;
	for (double T = SignFrom - 0.5; T < SignFrom + 0.6; T += 1.0 / 60.0) { Mark::In I; I.bForge = SignAt(T) > 0.0; V = Mark::Step(S, I, P, 1.0 / 60.0); if (T < SignFrom) Check(V == 0.0, "dark before"); }
	Check(V > 0.95, "the mark on his forehead is lit by the time the light leaves his chest (" + Num(V) + ")");
}

static void Cost()
{
	int Draws = 0, Tris = 0;
	double At = 0.0;
	for (double T = Begins; T < Ends; T += Step)
	{
		const FCost C = CostAt(T);
		if (C.Draws > Draws) { Draws = C.Draws; At = T; }
		Tris = std::max(Tris, C.Triangles);
	}
	Check(Draws <= MostDraws && Tris <= MostTriangles, "the picture's budget: " + std::to_string(Draws) + " draws more at the most (at " + Num(At) + " s), " + std::to_string(Tris) + " triangles");
	std::printf("  forge: at the most %d draws (%.2f s) and %d triangles more than today's picture\n", Draws, At, Tris);
}

static void Father()
{
	namespace FR = FatherRaid;
	// his plan through the scene, at three rates of pictures; and the same without the forge
	for (const double Dt : { 1.0 / 60.0, 1.0 / 30.0, 1.0 / 12.0 })
		for (const bool bShown : { true, false })
			for (const double SkipAt : { 99.0, 33.0, 35.6 })
			{
				if (!bShown && SkipAt < 90.0) continue;
				FR::FPlan P;
				const FR::V2 Son{ SonX, SonZ };
				P.Start(FR::EStart::Watch, Son);
				int Gives = 0;
				double Near = 9.0;
				const double Over = std::min(SkipAt, SceneSeconds(Ends, Begins, bShown));
				FR::V2 Was = P.At;
				for (double T = FR::SceneOpens; T < Over + 6.0; T += Dt)
				{
					FR::FWorld W;
					W.Dt = Dt;
					W.Arin = Son;
					W.bCut = T == FR::SceneOpens;
					if (T < Over) { W.SceneTime = T; W.ForgeTime = bShown ? T : -1.0; }
					else W.bRaid = true;
					P.Step(W);
					Gives += P.Now.bGive;
					if (T >= Begins + Dt && T < Over)
					{
						const FSpot S = FatherAt(T);
						Check(P.Act == FR::EAct::Forge && std::hypot(P.At.X - S.X, P.At.Z - S.Z) < 1e-9 && P.Yaw == FatherYaw, "at the forge he stands where the lens is made for (" + Num(T) + ")");
						Check(!P.bSword, "and the sword is his son's");
						if (T > Begins + 2.0 * Dt) Check(!P.Now.bPlaced && std::hypot(P.At.X - Was.X, P.At.Z - Was.Z) < 3.0 * Dt, "he does not jump behind the cut");
					}
					if (T > HeatTo && bShown) Near = std::min(Near, std::hypot(P.At.X - Son.X, P.At.Z - Son.Z));
					Was = P.At;
				}
				Check(Gives == 1, "the sword is given once (" + std::to_string(Gives) + ")");
				Check(!bShown || SkipAt < 90.0 || Near > 0.9, "he has given way: nobody stands in his son as play begins (" + Num(Near) + ")");
				Check(P.At.Z < 17.0 && P.Act >= FR::EAct::Fetch, "and then he runs up the lane to the fire, as today (" + Num(P.At.Z) + ", " + FR::NameOf(P.Act) + ")");
			}
	Check(FR::Goes < Begins, "(\"Go!\" is said before the forge)");
	Check(std::hypot(FatherAsideX - SonX, FatherAsideZ - SonZ) > FR::KeepOff, "where play finds him he keeps his distance");

	// ---- the awakening
	FTaken Was = TakenAt(TakenLift);
	Check(!TakenAt(TakenLift - 0.01).bLifted && Was.ClipAt == 0.0 && std::fabs(Was.X - LiesX) < 1e-9 && std::fabs(Was.Z - LiesZ) < 1e-9 && std::fabs(Was.Up - LiesUp) < 1e-9, "he is lifted from where he lies");
	for (double T = TakenLift; T <= TakenHide + 0.5; T += Step)
	{
		const FTaken N = TakenAt(T);
		Check(N.Up >= Was.Up - 1e-9 && N.Z <= Was.Z + 1e-9 && std::fabs(N.Up - Was.Up) + std::fabs(N.Z - Was.Z) < 5.5 * Step + 1e-9, "up and away, and never in a jump (" + Num(T) + ")");
		Check(N.bHidden == (T >= TakenHide), "he is seen until he is far off");
		Check(N.ClipAt <= TakenClip, "his clip has a picture for every moment");
		Was = N;
	}
	Check(TakenAt(TakenHide).ClipAt < TakenClip + 1e-9 && 20.1 - TakenAt(TakenHide).Z > 17.0, "hidden " + Num(20.1 - TakenAt(TakenHide).Z) + " m from the lens, still moving");
	Check(std::fabs(AshFrom - Flow::FatherAshAt) < 1e-4 && TakenHide < Flow::AwakeningSeconds && TakenShot > Flow::AwakeningKneelSeconds, "the ash comes when the narrator speaks of it; his son is on his feet by then; the scene ends after it");
	for (int I = 0; I < AshCards; ++I)
	{
		FAshNow Before = AshAt(I, AshFrom);
		Check(Before.Thick == 0.0 && AshAt(I, 41.5).Thick <= 1e-9, "the ash is not there before and gone at the end");
		for (double T = AshFrom; T < 41.5; T += Step)
		{
			const FAshNow N = AshAt(I, T);
			if (N.Near > 0.0 && T < AshCloses) Check(N.Up + N.Size * 0.7072 <= AshUnder, "a card before him stays under his chest, whichever way it is turned (" + std::to_string(I) + " at " + Num(T) + ")");
			Check(std::fabs(N.Thick - Before.Thick) < 0.02 && std::fabs(N.Up - Before.Up) < 0.03, "it drifts");
			Before = N;
		}
	}
	double Covers = 0.0;
	for (int I = 0; I < AshCards; ++I) { const FAshNow N = AshAt(I, TakenHide - 0.02); if (N.Near > 0.0) Covers = std::max(Covers, N.Up + 0.5 * N.Size); }
	Check(Covers > 0.8 && AshAt(5, TakenHide).Thick > 0.95, "as he goes out of sight the ash has closed over him (" + Num(Covers) + " m over his middle)");
	Check(SonReaches(TakenShot - 0.2) == 0.0 && SonReaches(TakenShot + 0.8) == 1.0 && SonFrom >= TakenShot && SonHolds - SonFrom > 0.62 && SonHolds - SonFrom < 1.07, "his son's hand is out when it is held still");
}

static void Scene(const std::string& Ue5)
{
	Check(SceneSeconds(37.8, 32.3, true) == 37.8 && SceneSeconds(37.8, 32.3, false) == 32.3 && SceneSeconds(41.5, 0.0, false) == 41.5 && SceneSeconds(41.5, 0.0, true) == 41.5, "the scene is as long as what can be shown; no other scene is touched");
	Check(!SaidOverPlay(32.35, 32.3, true) && SaidOverPlay(32.35, 32.3, false) && !SaidOverPlay(28.24, 32.3, false) && !SaidOverPlay(32.35, 0.0, false), "the line is said over its picture, or over play when there is none");
	Check(Passed(LightFrom, 32.5, 32.6) && !Passed(LightFrom, 32.6, 32.7) && Passed(LightFrom, 32.0, 39.0), "a sound is heard once, also when a picture took long");
	const std::string Src = Ue5 + "/LastGod/Source/LastGod/", Rt = ReadFile(Src + "Private/LGForgeRuntime.cpp"), Fa = ReadFile(Src + "Private/LGFatherRuntime.cpp"), Ch = ReadFile(Src + "Private/LGChapter.cpp"),
		Gm = ReadFile(Src + "Private/LGGameMode.cpp"), Te = ReadFile(Src + "Private/LGTetherComponent.cpp"), Hero = ReadFile(Src + "Private/LGCharacter.cpp");
	// ---- nothing is loaded, made or drawn for the first time in the middle of it
	const std::string Build = Body(Rt, "bool ULGForge::Build("), Step1 = Body(Rt, "void ULGForge::Step("), Place = Body(Rt, "void ULGForge::Place("), Hang = Body(Rt, "void ULGForge::Hang("), Tick = Body(Rt, "void ULGForge::TickComponent("), Fists = Body(Rt, "void ULGForge::Fists(");
	for (const std::string& B : { Step1, Place, Hang, Tick, Fists }) Check(!B.empty() && !Has(B, "LoadObject") && !Has(B, "ForgeAsset") && !Has(B, "NewObject") && !Has(B, "CreateDynamicMaterialInstance"), "nothing is loaded or made while it runs");
	Check(Has(Body(Rt, "void ULGForge::Open("), "Warm();") && Has(Body(Rt, "void ULGForge::Warm("), "Veins->SetVisibility(true);") && Has(Body(Rt, "void ULGForge::Warm("), "All[I]->SetVisibility(true);"), "each new mesh and metal is drawn once as the scene opens, too small to be seen");
	Check(Has(Fa, "if (NewStage != ELGStage::Father && !bRestartingFight) ULGForge::Prepare(GetArin());"), "and read from the disk behind the loading card");
	Check(Has(Build, "if (!Missing.IsEmpty())") && Has(Build, "return false;") && Has(Rt, "TEXT(\"lg.Forge\"), 1,"), "one thing missing, or lg.Forge 0: none of it");
	for (const char* P : { "ClipArin", "ClipFather", "MeshSword", "MeshHalfR", "MeshHalfL", "MeshFlow", "MeshCoil", "MeshBrand", "MeshFist", "MeshDrop", "MeshVeins" }) Check(Has(Build, std::string("Fg::") + P), std::string("asked for: ") + P);
	Check(!Has(Rt, "FApp::GetDeltaTime") && Has(Tick, "Fg::HandsAt(T)") && Has(Place, "Fg::LookAt(Piece, T)") && Has(Hang, "Fg::SwingAt(I, T)") && Has(Hang, "Fg::CatchAt(I, T)") && Has(Rt, "Fg::DropAt(I, T)") && Has(Rt, "Fg::FlameTall(T)"), "everything by the scene's second, by these rules");
	Check(!Has(Rt, "CameraShake") && !Has(Rt, "ClientStartCameraShake") && !Has(Rt, "PostProcess") && !Has(Rt, "StartCameraFade"), "no shake, no flash over the picture");
	Check(!Has(Rt, "SetActorHiddenInGame") && !Has(Rt, "SetHiddenInGame"), "nothing of the scene is hidden for the lens");
	// ---- the ways out
	const std::string Finish = Body(Rt, "void ULGForge::Finish("), Sword = Body(Fa, "void ULGFatherBody::TickSword(");
	Check(Has(Finish, "After = Fg::AfterAt(T, bBegun);") && Has(Finish, "Anim->TakeWeight = 0.f; Anim->Take.Reset();") && Has(Finish, "Veins->SetVisibility(false);") && Has(Finish, "P->SetVisibility(false);"), "over or skipped: the clip lets go of him and nothing of it is left standing");
	Check(Has(Sword, "Forge->SceneOver();") && Has(Sword, "if (Forge->Left() != LGCore::Forge::EAfter::Burns)") && Sword.find("Forge->SceneOver();") < Sword.find("Arin's fire") , "whoever has the chains has no sword that burns behind them");
	Check(Has(Body(Fa, "void ALGGameMode::TickFatherRaid("), "FatherRaid->TickSword(A, bRaidScene, Dt, SceneNow);"), "every frame, by the second the lens shows");
	// ---- the others who ask
	Check(Has(Ch, "return LGCore::Forge::SceneSeconds(Seconds, From, bForgeShown);") && Has(Body(Ch, "float ALGChapterDirector::RunScene("), "SecondsOf(A, 0.0)") && Has(Body(Ch, "void ALGChapterDirector::PlaySequence("), "SecondsOf(A, 8.0)"), "the scene and the stage's clock have one length");
	Check(Has(Body(Ch, "void ALGChapterDirector::PlaySequence("), "LGCore::Forge::SaidOverPlay(") && Has(Body(Ch, "void ALGChapterDirector::PlaySequence("), "Queue.Append(Behind);"), "and one rule for the line");
	Check(Has(Body(Gm, "void ALGGameMode::BeginStage("), "Director->SetForgeShown(FatherRaid && !bRestartingFight && FatherRaid->EmptyHands(A, Director));"), "decided once, before the scene is run; a raid fought again has no scene and no forge");
	Check(Has(Hero, "In.bForge = Dir && Dir->InForge() && LGCore::Forge::SignAt(Dir->GetSceneTime()) > 0.0;"), "the mark lights by the same clock");
	Check(Has(Te, "LGCore::Forge::Shine(Forge.Red)") && Has(Te, "Wr->SetVisibility(bShow && !Forge.bWoundAway);") && Has(Te, "Forge.bCarry || (Hero->IsFreeToAttack()"), "the chains take their heat, their place on his arms and play's own stance from it");
	// (three things: the lamp at his fists, the lens a quarter second before the birth, the line of one who skips)
	Check(Has(Te, "if (Lights[Hand] && Forge.Lamp[Hand] <= 0.f) Lights[Hand]->SetLightColor("), "the light at his fists keeps the fire's colour while the blades are born, never the blade's magenta");
	Check(Has(Body(Ch, "const FLGLine* ALGChapterDirector::FramingLine("), "if (ForgeFrom > 0.f && Cue.At >= ForgeFrom && Now < ForgeFrom) continue;"), "the line said while they are born has the lens from their first picture on, not a quarter second before it");
	Check(Has(Body(Ch, "void ALGChapterDirector::EndSequence("), "if (bWasPlaying && bSkipped && bForgeShown && ForgeFrom > 0.f && CutsceneTime < ForgeFrom)") && Body(Ch, "void ALGChapterDirector::EndSequence(").find("if (L.At >= ForgeFrom) Queue.Add(L);") < Body(Ch, "void ALGChapterDirector::EndSequence(").find("CutLines.Reset();"), "skipped before it: the sentence that says where the chains come from is said over play");
	const std::string Carry = Body(Gm, "void ALGGameMode::CarryFather(");
	Check(Has(Carry, "Fg::TakenAt(T)") && Has(Carry, "if (Now.bHidden) TakeFather(true);") && Has(Carry, "if (!Director || !Director->InCutscene())") && Has(Body(Gm, "void ALGGameMode::TickFatherTaken("), "(!CarriedClip && AshCloud.IsValid()"), "his father is carried by these rules, hidden far off and not inside the cloud, and never left hanging in the air by a skip");
}

int main(int Argc, char** Argv)
{
	std::string Ue5 = Argc > 1 ? Argv[1] : ".";
	Order();
	HandsNeverEmpty();
	NothingJumps();
	Light();
	Cost();
	Father();
	Scene(Ue5);
	std::printf("forge: %d checks, %d failed\n", Checks, Failures);
	return Failures == 0 ? 0 : 1;
}
