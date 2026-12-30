// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The performance benchmark's scene table and its trigger file (LGCore/LGBench). The scenes against the chapter data
// (beats, bosses, cutscenes, camera paths) are checked by Tests/perf/test_perfgate.py, which reads the same table.
#include "LGCore/LGBench.h"
#include "LGCore/LGFlow.h"
#include "LGCore/LGRules.h"

#include <fstream>
#include <sstream>

#include <cstdio>
#include <set>
#include <string>

namespace
{
	int Checks = 0, Failures = 0;
	void Check(bool bOk, const std::string& What) { ++Checks; if (!bOk) { ++Failures; std::printf("  FAIL [bench] %s\n", What.c_str()); } }
}

int main(int Argc, char** Argv)
{
	const std::string Ue5 = Argc > 1 ? Argv[1] : ".";
	auto Read = [](const std::string& P) { std::ifstream F(P); std::stringstream S; S << F.rdbuf(); return S.str(); };
	namespace B = LGCore::Bench;
	const auto& All = B::Scenes();
	std::set<std::string> Names;
	std::set<int> Bosses, Chapters;
	int Fly = 0, Boss = 0, Fight = 0, Cut = 0, Court = 0, Shrine = 0;
	for (const B::FScene& S : All)
	{
		const std::string N = S.Name;
		Check(Names.insert(N).second, "scene names are unique: " + N);
		bool bPlain = !N.empty();
		for (char C : N) bPlain = bPlain && ((C >= 'a' && C <= 'z') || (C >= '0' && C <= '9') || C == '_');
		Check(bPlain, "a scene name is lower case, digits and '_' (a file name and a trigger value): " + N);
		Check(S.Chapter >= 1 && S.Chapter <= LGCore::BookTwoLastChapter && S.Chapter != 10, "a playable part (I-IX, Book Two): " + N);
		Check(S.What && *S.What, "a line for the report: " + N);
		Chapters.insert(S.Chapter);
		switch (S.Kind)
		{
		case B::EKind::Fly: ++Fly; Check(S.PathTo == -1 || S.PathTo > S.PathFrom, "a path of two spots or more: " + N); break;
		case B::EKind::Boss: ++Boss; Check(Bosses.insert(S.Chapter).second, "one boss scene a chapter: " + N); Check(*S.Beat, "a boss starts at a beat: " + N); break;
		case B::EKind::Fight: ++Fight; Check(S.Foes >= (S.Chapter == 13 ? 5 : 6), "a fight keeps six foes or more on the field (part 13 never has more than five up): " + N); break;
		case B::EKind::Cutscene: ++Cut; Check(*S.Beat, "a cutscene starts at its beat: " + N); break;
		case B::EKind::Court: ++Court; Check(S.Chapter == 1 && LGCore::Flow::StageOfCheckpoint(S.Beat) == LGCore::Flow::EStage::Altar, "Mahadev's court is opened at the shrine after Veyr: " + N); break;
		case B::EKind::Shrine: ++Shrine; Check(S.Chapter == 1 && LGCore::Flow::StageOfCheckpoint(S.Beat) == LGCore::Flow::EStage::Altar, "the way there begins at the shrine after Veyr: " + N); break;
		}
		Check(B::Find(N) == &S, "Find returns the scene: " + N);
		if (S.Kind == B::EKind::Boss && S.Chapter == 1)
			Check(LGCore::Flow::StageOfCheckpoint(S.Beat) == LGCore::Flow::EStage::Boss,
				"the Chapter I benchmark checkpoint opens Veyr's boss stage");
	}
	Check(Boss == 9 && *Bosses.begin() == 1 && *Bosses.rbegin() == 9, "all nine bosses, Chapters I to IX (" + std::to_string(Boss) + ")");
	Check(Fly >= 10 && Fight >= 4 && Cut >= 4, "flythroughs of every map, max-foe fights and cutscenes");
	Check(Court == 1 && B::KindName(B::EKind::Court) == std::string("court"), "and Mahadev's court as it is played");
	Check(Shrine == 1 && B::KindName(B::EKind::Shrine) == std::string("shrine"), "and the way there while its level comes in");
	for (int C : { 1, 2, 3, 4, 5, 6, 7, 8, 9, 11, 12, 13 }) Check(Chapters.count(C) == 1, "Chapter " + std::to_string(C) + " has a scene");
	Check(B::PartFile(2, "dawn") == "chapter2_dawn" && B::PartFile(2, "rim") == "chapter2" && B::PartFile(11, "net") == "chapter11" && B::PartFile(12, "wall") == "chapter12" && B::PartFile(13, "forty") == "chapter13" && B::PartFile(1, "boss") == "chapter1", "the part file of a chapter and beat");

	std::vector<std::string> Bad;
	Check(B::Select("all", Bad).size() == All.size() && Bad.empty(), "all = every scene");
	const auto Two = B::Select("veyr,nope,part11_fight", Bad);
	Check(Two.size() == 2 && Two[0]->Name == std::string("veyr") && Two[1]->Name == std::string("part11_fight") && Bad.size() == 1 && Bad[0] == "nope", "a list keeps its order and names what it does not know");
	Check(B::Select("", Bad).empty(), "nothing asked, nothing run");

	// console variables for one scene of a run
	{
		const auto A = B::Ask("village_fly,c1_raid,c1_raid@lg.FoeMinLOD:2,veyr@r.StaticMeshLODDistanceScale:2.0+lg.CullShare:6,c1_raid", Bad);
		Check(A.size() == 5 && Bad.empty(), "a scene can come more than once, with its own variables");
		Check(A.size() == 5 && A[1].Out == "c1_raid" && A[2].Out == "c1_raid-2" && A[4].Out == "c1_raid-3" && A[3].Out == "veyr", "each time writes its own files");
		Check(A.size() == 5 && A[1].CVars.empty() && A[4].CVars.empty() && A[2].CVars.size() == 1 && A[2].CVars[0] == std::make_pair(std::string("lg.FoeMinLOD"), std::string("2")), "the variables belong to that one scene");
		Check(A.size() == 5 && A[3].CVars.size() == 2 && A[3].CVars[0].second == "2.0" && A[3].CVars[1].first == "lg.CullShare", "several are joined with '+'");
		Check(B::Ask("c1_raid@,c1_raid@lg.X,c1_raid@lg.X:,c1_raid@:2,nope@lg.X:1,c1_raid@lg.X:1;rm,veyr", Bad).size() == 1 && Bad.size() == 6, "one that cannot be read is named, never measured without its switch");
		const auto E = B::Ask("all", Bad);
		Check(E.size() == All.size() && E.front().Out == All.front().Name && B::Ask("", Bad).empty(), "all and nothing, as before");
	}

	Check(B::TriggerToCommandLine("scenes=all preset=Smooth seconds=20 warmup=4\n") == " -devBenchmark=all -devBenchPreset=Smooth -devBenchSeconds=20 -devBenchWarmup=4", "the trigger file's keys become the switches");
	Check(B::TriggerToCommandLine("scenes=veyr,part11_fight run=r1.Smooth") == " -devBenchmark=veyr,part11_fight -devBenchRun=r1.Smooth", "a list and a run id pass");
	Check(B::TriggerToCommandLine("scenes=all -devBot=/tmp/x devChapterBot=/tmp evil=1").find("devBot") == std::string::npos, "no other switch gets in");
	Check(B::TriggerToCommandLine("scenes=all;rm preset=Smooth\"x seconds=") .empty(), "a value with anything but letters, digits, '_', ',' and '.' is dropped");
	Check(B::TriggerToCommandLine("cvars=lg.HitBlood:0,lg.PlayLip:0") == " -devCVars=lg.HitBlood:0,lg.PlayLip:0", "1.0.42: the bisect switches pass as name:value pairs");
	Check(B::TriggerToCommandLine("scenes=all:x").empty(), "':' is allowed in cvars only");
	Check(B::TriggerToCommandLine("cvars=lg.Prewarm:0;rm").empty(), "a cvars value with anything else is dropped");
	Check(B::TriggerToCommandLine("").empty() && B::TriggerToCommandLine("=all").empty(), "an empty or keyless file adds nothing");

	// the foe looks each part warms under its loading gate (LGCore::FoeLooksOfPart), against the chapters' data
	{
		const std::string BossData = Read(Ue5 + "/LastGod/Content/Data/Bosses.json");
		Check(!BossData.empty(), "Bosses.json read");
		Check(LGCore::FoeLooksOfPart(1, "", false) == std::vector<std::string>({ "Raider0", "Raider1", "Raider2", "Hunter" }), "Chapter I under its gate: the raiders and the hunter, not Veyr");
		// part 12's strike marks have a "kind" as well, of ice: no body is dressed for one. Parts 1 to 11 are read as they were
		const std::string Ice = "{\"items\": {\"strikes\": [{\"kind\": \"solid\"}, {\"kind\": \"hollow\"}]}, \"beats\": [{\"enter\": [{\"waves\": [[0, [{\"kind\": \"Drowned\"}, {\"kind\": \"Warden\"}]], [20, [{\"kind\": \"Shield\"}]]]}]}]}";
		Check(LGCore::FoeLooksOfPart(12, Ice) == std::vector<std::string>({ "Drowned", "Warden", "Shieldbearer" }), "part 12: the foes of its waves, and no body for a strike mark's ice");
		Check(LGCore::FoeLooksOfPart(11, Ice).size() == 5, "a part before it: every kind, as before");
		const auto Mixed = LGCore::FoeLooksOfPart(2, "{\"spawn\": [{\"kind\": \"Raider\"}, {\"kind\":\"Shield\"}, {\"kind\": \"Raider\"}, {\"kind\": \"Mardun\"}]}");
		Check(Mixed == std::vector<std::string>({ "Raider0", "Raider1", "Raider2", "Shieldbearer", "Mardun" }), "a raider is its three variants, a shield the shieldbearer, each once, in the order met");
	}

	{
		// the iPhone's auto-lock suspended the bench mid-run (152s: the Bench folder made, no bench.json): the game
		// keeps the screen on on iOS as on Android
		const std::string Main = Read(Ue5 + "/LastGod/Source/LastGod/Private/LastGod.cpp");
		const size_t At = Main.find("UKismetSystemLibrary::ControlScreensaver(false);");
		Check(At != std::string::npos && Main.rfind("#if PLATFORM_ANDROID || PLATFORM_IOS", At) != std::string::npos && Main.rfind("#if PLATFORM_ANDROID || PLATFORM_IOS", At) > Main.rfind("#endif", At), "the screen stays on on iOS too (the bench and the cutscenes)");
	}
	{
		const std::string Bm = Read(Ue5 + "/LastGod/Source/LastGod/Private/LGBenchmark.cpp");
		Check(Bm.find("SetNumberField(TEXT(\"foe_attacks\"), ALGEnemy::AttackStarts() - AttacksAtStart)") != std::string::npos && Bm.find("AttacksAtStart = ALGEnemy::AttackStarts();") != std::string::npos, "bench.json counts the foe attacks of each scene (the foes-attack gate on a phone)");
		// what a frame waited for on OpenGL, whose driver works on the RHI thread; and a freeze in its full length
		Check(Bm.find("R.RhiMs = FPlatformTime::ToMilliseconds(GRHIThreadTime);") != std::string::npos && Bm.find("cine,screen_pct,rhi_ms\\n") != std::string::npos, "each frame has the RHI thread's time, in the last column (the readers go by name)");
		Check(Bm.find("Record(W, 1, Real);") != std::string::npos && Bm.find("0.f, B::MaxFrameS)") != std::string::npos && Bm.find("SceneTick(W, Dt);") != std::string::npos, "a frame is written as long as it was, the bench's own clock takes a second at most");
		Check(Bm.find("TEXT(\"before\")") != std::string::npos && Bm.find("DeleteDirectory(*OutDir") == std::string::npos, "a second start keeps the first one's results (Bench/before)");
		Check(Bm.find("#if UE_BUILD_SHIPPING\n\t\tif (!bGame) { Notes.Add(") != std::string::npos, "a store build sets only the game's own variables for a scene");
	}
	std::printf("bench: %d checks, %d failed (%zu scenes: %d fly, %d boss, %d fight, %d cutscene)\n", Checks, Failures, All.size(), Fly, Boss, Fight, Cut);
	return Failures ? 1 : 0;
}
