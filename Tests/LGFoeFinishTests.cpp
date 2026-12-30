// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// how a killed foe leaves the field (LGCore/LGFoeFinish): every foe archetype and boss in Bosses.json has a finish
// of its own kind, every finish is over 1.5 to 3 s after the death clip and inside the perf gate's 3.5 s, the body shapes
// stay sane, the low effects level spawns little, and the Unreal wiring uses it. Run by Tests/run-tests.sh:
// foe-finish-tests <ue5>.
#include "LGCore/LGFoeFinish.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>
#include <string>

static int GChecks = 0, GFailed = 0;
static void Check(bool bOk, const std::string& What)
{
	++GChecks;
	if (!bOk) { ++GFailed; std::printf("FAIL: %s\n", What.c_str()); }
}
static bool Has(const std::string& Hay, const std::string& Needle) { return Hay.find(Needle) != std::string::npos; }
static bool Near(float A, float B) { return std::fabs(A - B) < 1e-3f; }
static std::string ReadFile(const std::string& P) { std::ifstream F(P); std::stringstream S; S << F.rdbuf(); return S.str(); }

int main(int Argc, char** Argv)
{
	namespace F = LGCore::FoeFinish;
	using E = F::EStyle;
	const std::string Ue5 = Argc > 1 ? Argv[1] : ".";

	// --- each kind its own finish
	Check(F::StyleOf("Raider0") == E::Ash && F::StyleOf("Raider2") == E::Ash && F::StyleOf("Raider0_gen") == E::Ash, "Ashbound raiders crumble to ash");
	Check(F::StyleOf("Warden") == E::Ash && F::StyleOf("Shieldbearer") == E::Ash, "the lantern wardens and shieldbearers are Ashbound too");
	Check(F::StyleOf("Drowned") == E::Drown, "the Drowned collapse as water and steam");
	Check(F::StyleOf("Hunter") == E::Snuff, "the Wickeyes are snuffed out");
	Check(F::StyleOf("Thornling") == E::Wither, "Thornlings wither into the ground");
	for (const char* B : { "Veyr", "Mardun", "Thornwarden", "Veyr_v05", "Mardun_v05", "Thornwarden_v05" })
		Check(F::IsBossStyle(F::StyleOf(B)), std::string("a boss's own finish: ") + B);
	Check(F::StyleOf("Mardun") == E::BossFrost && F::StyleOf("Thornwarden") == E::BossThorn && F::StyleOf("Veyr") == E::BossFlame, "the bosses' finishes fit them");
	Check(F::StyleOf("Somebody") == E::None, "an unknown kind has no finish (so the data check below catches a new one)");

	// every entry of Bosses.json (the foe and boss looks) has a finish: a new archetype without one fails here
	const std::string Bosses = ReadFile(Ue5 + "/LastGod/Content/Data/Bosses.json");
	Check(!Bosses.empty(), "Bosses.json read");
	// the top-level keys (depth 1 of the object, strings skipped)
	std::set<std::string> Keys;
	{
		int Depth = 0;
		for (size_t I = 0; I < Bosses.size(); ++I)
		{
			const char C = Bosses[I];
			if (C == '"')
			{
				const size_t E = Bosses.find('"', I + 1);
				const std::string Str = Bosses.substr(I + 1, E - I - 1);
				size_t N = E + 1;
				while (N < Bosses.size() && std::isspace(static_cast<unsigned char>(Bosses[N]))) ++N;
				if (Depth == 1 && N < Bosses.size() && Bosses[N] == ':' && !Str.empty() && Str[0] != '_') Keys.insert(Str);
				I = E;
			}
			else if (C == '{' || C == '[') ++Depth;
			else if (C == '}' || C == ']') --Depth;
		}
	}
	Check(Keys.size() >= 9, "Bosses.json's looks listed (" + std::to_string(Keys.size()) + ")");
	for (const std::string& K : Keys) Check(F::StyleOf(K) != E::None, "a finish for Bosses.json's " + K);
	// and every foe kind of the game (LGTypes.h's ELGFoeKind, by ALGEnemy::LookKey's names)
	const std::string Types = ReadFile(Ue5 + "/LastGod/Source/LastGod/Public/LGTypes.h");
	const size_t KindAt = Types.find("enum class ELGFoeKind");
	const std::string Enum = Types.substr(KindAt, Types.find("};", KindAt) - KindAt);
	int Kinds = 0;
	for (const char* K : { "Raider", "Hunter", "Veyr", "Drowned", "Warden", "Shieldbearer", "Thornling", "Mardun", "Thornwarden" })
		if (Has(Enum, std::string("\t") + K)) { ++Kinds; Check(F::StyleOf(K) != E::None, std::string("a finish for the kind ") + K); }
	Check(Kinds == 9, "every foe kind known (" + std::to_string(Kinds) + " of 9; a new kind needs its finish here)");

	// --- timing: 1.5 to 3 s after the death clip, gone inside the gate's 3.5 s for any foe
	for (float Settle : { 0.1f, 0.45f, 0.55f, 1.15f, 1.6f, 2.5f, 4.f })
	{
		const float After = F::GoneAt(false, Settle) - Settle;
		Check(F::GoneAt(false, Settle) <= F::GateLimit - 0.05f, "a foe is gone inside the gate's 3.5 s (settle " + std::to_string(Settle) + ")");
		if (Settle <= 1.65f) Check(After >= 1.5f && After <= 3.f, "a foe goes 1.5 to 3 s after its clip (settle " + std::to_string(Settle) + ")");
		const float BossAfter = F::GoneAt(true, Settle) - Settle;
		if (Settle <= 2.f) Check(BossAfter >= 1.5f && BossAfter <= 3.f, "a boss goes 1.5 to 3 s after his clip (settle " + std::to_string(Settle) + ")");
		Check(F::Progress(false, Settle, F::StartAt(false, Settle) - 0.01f) == 0.f && F::Progress(false, Settle, F::GoneAt(false, Settle)) == 1.f, "progress runs 0 to 1 over the finish");
	}
	Check(F::GateLimit == 3.5f, "the gate's limit is 3.5 s");

	// --- the body: shrinks to nothing by the end, never inside out, never bigger than half again
	for (int S = 0; S < static_cast<int>(E::None); ++S)
	{
		const E St = static_cast<E>(S);
		const F::Shape A = F::ShapeAt(St, 0.f), Z = F::ShapeAt(St, 1.f);
		const std::string N = F::StyleName(St);
		Check(std::fabs(A.ScaleZ - 1.f) < 1e-4f && std::fabs(A.SinkCm) < 1e-4f, N + ": the body as it was at the start");
		Check(Z.ScaleZ <= 0.2f || Z.ScaleXY <= 0.2f, N + ": the body nearly gone at the end");
		bool bSane = true, bMono = true;
		float PrevVol = 2.f;
		for (float U = 0.f; U <= 1.f; U += 0.02f)
		{
			const F::Shape X = F::ShapeAt(St, U);
			if (X.ScaleXY <= 0.f || X.ScaleZ <= 0.f || X.ScaleXY > 1.5f || X.ScaleZ > 1.f + 1e-4f || std::fabs(X.SinkCm) > 100.f || X.Burn < 0.f || X.Burn > 1.4f + 1e-4f || X.Frost < 0.f || X.Frost > 1.f + 1e-4f || X.Flash < -1e-4f || X.Flash > 1.f + 1e-4f) bSane = false;
			const float Vol = X.ScaleXY * X.ScaleXY * X.ScaleZ;
			if (Vol > PrevVol + 0.02f) bMono = false;
			PrevVol = Vol;
		}
		Check(bSane, N + ": the shape stays in range over the finish");
		Check(bMono, N + ": the body only gets smaller");
		// --- the effects: a few at most, one on the low effects level, all from the effects the fights already draw
		const auto Bs = F::Bursts(St);
		int Low = 0;
		for (const auto& B : Bs)
		{
			Low += B.bLowEnd ? 1 : 0;
			Check(B.At >= 0.f && B.At < 1.f && B.Scale > 0.f && B.Scale <= 3.f, N + ": an effect inside the finish, a sane size");
			Check(Has(B.System, "/Game/VFX/NS_") || Has(B.System, "/Game/NiagaraExamples/FX_Sparks/") || Has(B.System, "/Game/NiagaraExamples/FX_Misc/NS_Fire") || Has(B.System, "/Game/NiagaraExamples/FX_Weapons/Impacts/"),
				N + ": a cooked system (" + B.System + ")");
		}
		Check(!Bs.empty() && static_cast<int>(Bs.size()) <= F::MaxBursts, N + ": one to three effects");
		Check(Low >= 1 && (F::IsBossStyle(St) || Low <= F::LowEndMaxBursts), N + ": a foe draws one effect on the low effects level");
	}

	// --- the wiring
	const std::string Enemy = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGEnemy.cpp");
	Check(Has(Enemy, "LGCore/LGFoeFinish.h") && Has(Enemy, "namespace FF = LGCore::FoeFinish") && Has(Enemy, "FF::Progress(") && Has(Enemy, "FF::ShapeAt(") && Has(Enemy, "FF::Bursts("), "ALGEnemy runs the finish");
	Check(!Has(Enemy, "Settle + Hold + 2.6f"), "the old six-second hold and sink is gone");
	Check(Has(Enemy, "EffectsQuality") && Has(Enemy, "FF::DueBursts("), "the low effects level spawns only its share");
	for (const E St : { E::Ash, E::Drown, E::Snuff, E::Wither })
	{
		int Next = 0, Spawned = 0;
		for (int K = 0; K <= 100; ++K) Spawned += static_cast<int>(F::DueBursts(St, K / 100.f, Next, false, true, false).size());
		Check(Spawned >= 1 && Spawned <= F::LowEndMaxBursts && Next == static_cast<int>(F::Bursts(St).size()), std::string("played through, a foe's finish on the low effects level spawns its share: ") + F::StyleName(St));
	}
	const std::string Bench = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGBenchmark.cpp");
	Check(Has(Bench, "corpse_max_s") && Has(Bench, "corpse_count"), "the benchmark reports how long killed foes stayed");

	// --- 1.0.49: a dead arm still raised falls (Veyr in the finisher's held last frame: right arm up to 2.47 m, core 1.01 m)
	Check(F::ArmFalls(247.f, 101.f) && !F::ArmFalls(110.f, 101.f) && !F::ArmFalls(116.f, 101.f), "only an arm well over the body's core falls");
	Check(F::ArmFall >= 0.2f && F::ArmFall < 0.45f, "the arm falls over 0.2 s at least (no pop) and is down before a lying body settles");
	Check(Near(F::ArmFallShare(0.f), 0.f) && Near(F::ArmFallShare(F::ArmFall), 1.f) && Near(F::ArmFallShare(9.f), 1.f) && Near(F::ArmFallShare(-1.f), 0.f), "the fall starts at rest and ends whole");
	{
		bool bMono = true, bFaster = true;
		float Prev = 0.f, PrevStep = 0.f;
		for (int I = 1; I <= 35; ++I)
		{
			const float S = F::ArmFallShare(I * 0.01f);
			bMono = bMono && S >= Prev;
			bFaster = bFaster && S - Prev >= PrevStep - 1e-6f;
			PrevStep = S - Prev;
			Prev = S;
		}
		Check(bMono && bFaster, "the arm only goes down, faster and faster, like a dropped limb");
	}
	// the rest: Veyr's shoulder about 90 cm over the snow, his arm 150-160 cm long: the hand on the snow, the whole arm low
	{
		const float Sh = 90.f, Len = 157.f;
		const float Below = F::ArmRestBelowDeg(Sh, Len);
		const float Hand = Sh - Len * std::sin(Below * 3.14159265f / 180.f);
		Check(Below > 0.f && Below <= F::ArmMaxBelowDeg && std::fabs(Hand - F::ArmRestOverSnow) < 0.5f, "the hand rests on the snow (" + std::to_string(Hand) + " cm over it)");
		Check(Sh <= 120.f && Hand <= Sh, "nothing of the arm at rest is over its shoulder");
	}
	Check(Near(F::ArmRestBelowDeg(10.f, 150.f), 0.f) && Near(F::ArmRestBelowDeg(90.f, 0.f), 0.f), "a shoulder on the snow (or no arm): it lies level");
	Check(Near(F::ArmRestBelowDeg(500.f, 100.f), F::ArmMaxBelowDeg), "over a drop it slopes no steeper than the cap");
	Check(Has(Enemy, "lg.CorpseArmFall") && Has(Enemy, "FF::ArmFallShare(") && Has(Enemy, "FF::ArmFalls(") && Has(Enemy, "FF::ArmRestBelowDeg("), "ALGEnemy lets a raised dead arm fall");
	{
		const size_t Pose = Enemy.find("if (bFinisherPose && CVarCorpseArmFall.GetValueOnGameThread() != 0");
		Check(Pose != std::string::npos && Enemy.find("bNoSkeletonUpdate = true", Pose) < Pose + 300, "only a body that dies in the finisher's pose is taken off posing");
		Check(Has(Enemy, "LineTraceSingleByObjectType") && Has(Enemy, "FCollisionObjectQueryParams(ECC_WorldStatic)"), "the hand comes down on the snow or rock, never on a body standing there");
		Check(Has(Enemy, "IsRunningParallelEvaluation()"), "the arm is planned on the last pose made, not one still being made");
		Check(Has(Enemy, "Body->ForceMotionVector()") && Has(Enemy, "Body->ClearMotionVector()"), "each written pose reaches the GPU (a new bone revision), and the still arm is not blurred after");
	}

	// --- 1.0.49: a scene starting over a dead foe (the Drumback capture: the drummer died on the frame LS_B2C1_DrumFree
	// cut in and his flame burned beside the old woman). A finish played tick by tick as ALGEnemy::TickFinish plays it
	// (DueBursts with FinishSpawned as Next; quieted from the tick the scene starts on), counting what it spawns
	{
		struct FRun { int Attached = 0, Loose = 0, Next = 0; float PulledUntil = -1.f, BurnShownAfterScene = 0.f, LastU = 0.f; };
		auto Run = [&](E St, bool bBoss, float Settle, float SceneAt, bool bLowFx)
		{
			FRun R;
			bool bQuiet = false;
			const std::vector<F::Burst> All = F::Bursts(St);
			for (int K = 0; K <= 30 * 8; ++K)
			{
				const float T = K / 30.f;
				if (SceneAt >= 0.f && T >= SceneAt && !bQuiet && F::SceneQuiets(bBoss)) bQuiet = true;
				// (TickCorpse: the body is pulled to the ground while FinishSpawned is 0)
				if (R.Next == 0) R.PulledUntil = T;
				const float U = F::Progress(bBoss, Settle, T);
				R.LastU = U;
				if (U <= 0.f) continue;
				for (const int I : F::DueBursts(St, U, R.Next, bBoss, bLowFx, bQuiet)) ++(All[static_cast<size_t>(I)].bAttach ? R.Attached : R.Loose);
				if (SceneAt >= 0.f && T >= SceneAt && F::ShapeAt(St, U).Burn > 0.f && F::BurnShown(bQuiet)) R.BurnShownAfterScene = std::max(R.BurnShownAfterScene, F::ShapeAt(St, U).Burn);
			}
			return R;
		};
		const FRun Plain = Run(E::Ash, false, 1.85f, -1.f, false);
		Check(Plain.Attached == 1 && Plain.Loose == 2 && Plain.Next == 3, "with no scene, a raider's ash finish lights its flame and both ground bursts");
		// the drummer: dead on the frame the scene starts
		const FRun Cut = Run(E::Ash, false, 1.85f, 0.f, false);
		Check(Cut.Attached == 0, "a scene starting over a dead raider: no flame is lit on him after (none burns beside the old woman)");
		Check(Cut.Loose == 2 && Cut.Next == 3 && Near(Cut.LastU, 1.f), "but the rest of his finish runs: both ground bursts, and he is gone on time");
		Check(Near(Cut.PulledUntil, Plain.PulledUntil) && Cut.PulledUntil >= F::StartAt(false, 1.85f) - 0.04f, "and he is held to the ground until his finish starts, as with no scene (FinishSpawned is not spoiled)");
		Check(Cut.BurnShownAfterScene == 0.f && Plain.Attached == 1, "his body's burn is not shown after the scene starts");
		// a scene starting partway: the flame already lit is put out by CutFinishFx (engine), none lit after; later bursts come
		const FRun Mid = Run(E::Ash, false, 1.85f, F::StartAt(false, 1.85f) + 0.1f, false);
		Check(Mid.Attached == 1 && Mid.Loose == 2 && Mid.BurnShownAfterScene == 0.f, "a scene starting partway: what was lit stays counted once, the ground bursts still come, no burn after");
		// a boss's finish is never quieted: Mardun, the Thornwarden, Veyr killed before their last scene
		for (const E B : { E::BossFrost, E::BossThorn, E::BossFlame, E::BossAsh })
		{
			const FRun Boss = Run(B, true, 1.0f, 0.f, false);
			const FRun BossNo = Run(B, true, 1.0f, -1.f, false);
			Check(!F::SceneQuiets(true) && Boss.Attached == BossNo.Attached && Boss.Loose == BossNo.Loose && Boss.Loose + Boss.Attached == static_cast<int>(F::Bursts(B).size()),
				std::string("a boss keeps his whole finish through his own last scene: ") + F::StyleName(B));
		}
		Check(Run(E::BossThorn, true, 1.0f, 0.f, false).BurnShownAfterScene > 0.f, "and his body still burns (the Thornwarden's seal)");
		// the low effects level: a quieted raider's one low-end burst is the flame, so it shows nothing more (cheapest)
		const FRun Low = Run(E::Ash, false, 1.85f, 0.f, true);
		Check(Low.Attached == 0 && Low.Next == 3, "on the low effects level a quieted finish still runs to its end");
		// the engine runs this, and only for regular foes, without poisoning FinishSpawned
		const size_t CfAt = Enemy.find("void ALGEnemy::CutFinishFx()");
		const std::string Cf = CfAt == std::string::npos ? std::string() : Enemy.substr(CfAt, Enemy.find("\n}\n", CfAt) - CfAt);
		Check(Has(Cf, "SceneQuiets(HoldsForScene())") && !Has(Cf, "FinishSpawned") && Has(Enemy, "FF::DueBursts(St, U, Next, bBoss, bLowFx, bFinishQuiet)") && Has(Enemy, "FF::BurnShown(bFinishQuiet)"),
			"ALGEnemy plays the finish through DueBursts and quiets it only for regular foes");
	}

	// --- 1.0.49: a corpse is never rolled into the ground (the phone, at the Drumback's yard gate: a trampled guard on his
	// back, one arm up, his finish under way as he landed, rolled head first; "LGCorpse ... Raider0 ... lowest -2.53 m")
	{
		// his numbers: stood 172 cm, core 39 cm over his feet, an arm at 107 cm; the finish began at +2.03 s, the check +2.2 s
		const float Stand = 172.f, Core = 39.f, Arm = 107.f;
		Check(Arm > Stand * F::TipStandShare && !F::TipStarts(Core, Stand), "a body lying on its core is not tipped for an arm still up (the arm falls on its own)");
		Check(F::TipStarts(150.f, Stand), "a body standing after its clip still goes over (the round-4 guarantee)");
		// the trampled guards landed standing, "head at 245 of 245 cm", after their finish began, and stood until the
		// safety net's FORCED tip at +2.97 s mid-burn: a standing core goes over as it lands, quicker, by the safe roll
		Check(F::TipStarts(245.f, 245.f) && F::TipLateRate > 2.2f, "a body that lands standing with its finish under way is tipped at once, quicker than a settled one");
		Check(F::Progress(false, 1.85f, 2.2f) > 0.f && F::Progress(false, 1.85f, 1.8f) <= 0.f, "his finish (settle 1.85 s) had begun by the check at +2.2 s and not before his settle");
		// a body already on its side: rolled either way, one way buries its head 1.7 m, the other lifts it; it takes the safe one
		Check(F::TipSign(-170.f, -170.f, 60.f, -5.f) == -1, "of the two rolls it takes the one that buries nothing, even though the other leaves its top lower");
		Check(F::TipSign(30.f, -2.f, 25.f, -10.f) == -1 && F::TipSign(25.f, 0.f, 30.f, 0.f) == 1, "both safe: the lower top, as before");
		Check(F::TipSign(-150.f, -150.f, -120.f, -140.f) == 0, "both would bury it: it is not rolled at all");
		Check(F::TipSign(40.f, -F::TipBuryCm, 30.f, -F::TipBuryCm - 1.f) == 1, "a bone at most TipBuryCm under the feet is allowed (a shoulder on the snow), past it not");
		// and the engine runs these rules: the corpse check, both tips, the roll's choice
		Check(Has(Enemy, "LGCore::FoeFinish::TipStarts(CoreTopAboveFeet(), StandTop)") && Has(Enemy, "bCorpseTipsLate ? LGCore::FoeFinish::TipLateRate") && !Has(Enemy, "(bCorpseTipsEarly || BoneTopAboveFeet() > StandTop * 0.55f)")
			&& Has(Enemy, "LGCore::FoeFinish::TipSign(Top[0], Low[0], Top[1], Low[1])") && Has(Enemy, "if (CorpseTip <= 0.f && !ChooseTipSign()) bCorpseTips = false;")
			&& Has(Enemy, "if (CorpseTip <= 0.f && !ChooseTipSign()) bCorpseTipsEarly = false;"), "ALGEnemy tips a corpse by these rules");
		Check(Has(Enemy, "LineTraceSingleByChannel(Hit, FVector(At.X, At.Y, Low + 50.f), FVector(At.X, At.Y, Low - 3000.f), ECC_WorldStatic, Q)"), "a corpse's ground trace is on the static channel the yard's floor blocks");
	}

	std::printf("foe finish: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
