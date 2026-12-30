// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Performance benchmark ("perf flythrough"): the fixed list of scenes the release gate measures on a phone, engine-free so
// Tests/run-tests.sh checks it against the chapter data. ULGBenchSubsystem (LGBenchmark.h) plays them; Tools/perfgate.py
// installs the build, starts a run, pulls the captures and judges them against Tools/perf-budgets.json.
//
// A scene is about 20 s of play that needs no touch input:
//   Fly       a camera path through the part's own spots (checkpoints, reach and interact points, places), the map with
//             its look and no beats running (no waves, no scenes)
//   Boss      the scene before the boss is skipped, Arin is set down 7 m from the boss and a bot fights (Arin cannot die,
//             the boss is kept above a quarter of its health so the fight runs the whole capture)
//   Fight     the beat's wave, topped up to Foes with foes of the same kinds around Arin; the same bot
//   Cutscene  the beat's Sequencer scene plays as a player sees it
//   Court     Mahadev's court as it is played: set down before its gate with the hall's scene done; in the capture he walks up to the
//             flags, USE is held, he bows, stands up again in the lit court (all of it is about 40 s: seconds=42)
//   Shrine    the way there while that court's level comes in: six lamps burn; in the capture the level is asked for, he lights the
//             seventh, rings, lays his blades, bows, takes them up again and goes out by the east gate, up the lane (seconds=75)
//
// Start: -devBenchmark=all | <name>[,<name>...] | list  (with -devBenchPreset=Smooth|Balanced|HD|Ultra, -devBenchSeconds=20,
// -devBenchWarmup=4). A Shipping phone build reads no command line, so the same keys in a file Benchmark.txt in the perf
// folder (the external files folder on Android, next to PerfLog.on) start it: "scenes=all preset=Smooth seconds=20".
#pragma once

#include <string>
#include <utility>
#include <vector>

namespace LGCore
{
	namespace Bench
	{
		enum class EKind { Fly, Boss, Fight, Cutscene, Court, Shrine };

		struct FScene
		{
			const char* Name;
			EKind Kind;
			int Chapter;        // the part the game opens (1..13; 11 = Book Two Chapter I)
			const char* Beat;   // the beat it starts at (Chapter I: its stage, "boss" / "attack"; "" = the part's start)
			const char* Path;   // Fly: the part file whose spots make the camera path ("" = this chapter's own)
			int PathFrom, PathTo; // Fly: the spots used, by index (inclusive; -1 = the last)
			int Foes;           // Fight: foes kept on the field (0 = the wave as it is)
			const char* What;   // one line for the report
		};

		const std::vector<FScene>& Scenes();
		const FScene* Find(const std::string& Name);
		const char* KindName(EKind K); // "fly", "boss", "fight", "cutscene", "court", "shrine"
		// the part file a chapter plays at a beat (Chapter II's dawn ruins on the village map, Book Two's own part)
		std::string PartFile(int Chapter, const std::string& Beat);

		// "all", "list", or names separated by commas; unknown names are returned in OutUnknown
		std::vector<const FScene*> Select(const std::string& Spec, std::vector<std::string>& OutUnknown);

		// one scene of a run as it was asked for: "c1_raid", or with console variables of its own for that scene alone,
		// "c1_raid@lg.FoeMinLOD:2+lg.PlayScreenScale:0.86" (they go back when it ends). Out is the name of its files, the
		// scene's own, "c1_raid-2" when it comes a second time: one launch compares a change with the game as it is
		struct FAsk
		{
			const FScene* Scene = nullptr;
			std::string Out;
			std::vector<std::pair<std::string, std::string>> CVars;
		};
		// "all", or a list of the above; one with an unknown name or a variable that cannot be read is left out and named in
		// OutUnknown (never measured without its switch)
		std::vector<FAsk> Ask(const std::string& Spec, std::vector<std::string>& OutUnknown);
		// a frame's length as measured: the bench's own clock still counts a second at most (a freeze must not run a flight on)
		constexpr float MaxFrameS = 60.f;

		// the trigger file's text ("scenes=all preset=Smooth seconds=20 warmup=4") as command-line switches
		// (" -devBenchmark=all -devBenchPreset=Smooth -devBenchSeconds=20 -devBenchWarmup=4"); a key it does not know or a value
		// with anything but letters, digits, '_', ',' and '.' is dropped, so the file cannot add other switches
		std::string TriggerToCommandLine(const std::string& Text);

		constexpr float DefaultSeconds = 20.f, DefaultWarmup = 4.f, MaxSeconds = 120.f;
		// a boss or fight scene waits this long for its foes before it is reported as not staged
		constexpr float StageTimeout = 25.f;
		// the bot keeps a foe above this share of its health (a boss's death scene would end the capture)
		constexpr float KeepAlive = 0.25f;
		// where a boss fight sets Arin down, metres from the boss
		constexpr float BossStandOffM = 7.f;
	}
}
