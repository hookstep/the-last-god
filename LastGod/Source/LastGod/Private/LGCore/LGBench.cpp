// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGBench.h"

#include <cctype>
#include <map>
#include <sstream>

namespace LGCore
{
	namespace Bench
	{
		const std::vector<FScene>& Scenes()
		{
			using K = EKind;
			// Fly paths are about 150-200 m of each map's far half (its arenas), flown in the capture's 20 s; the village is
			// flown along Book Two's part, which walks the whole of it. A boss scene starts at the scene before the
			// fight. The story files are not in this repository: the names and beats of the later parts are stand-ins.
			// Spot 15 is the lane top. The next checkpoint teleports to the
			// separate Drumyard set, which isn't loaded on a village flight.
			static const std::vector<FScene> All = {
				{ "village_fly",      K::Fly, 1,  "",             "chapter11", 0, 15, 0, "Chapter I: Ashen Pass, the village end to end" },
				{ "rimegorge_fly",    K::Fly, 2,  "rim",          "chapter2",  8, -1, 0, "Chapter II: the Rimegorge, the lantern line to Glasswater" },
				{ "cinderwood_fly",   K::Fly, 3,  "",             "",          5, -1, 0, "Chapter III: the Cinderwood, the kiln road to the temple" },
				{ "part4_fly",           K::Fly, 4, "", "",          4, -1, 0, "Part 4: a flight through its map" },
				{ "part5_fly",           K::Fly, 5, "", "",          2, -1, 0, "Part 5: a flight through its map" },
				{ "part6_fly",           K::Fly, 6, "", "",          5, -1, 0, "Part 6: a flight through its map" },
				{ "part7_fly",           K::Fly, 7, "", "",          4, -1, 0, "Part 7: a flight through its map" },
				{ "part8_fly",           K::Fly, 8, "", "",          3, -1, 0, "Part 8: a flight through its map" },
				{ "part9_fly",           K::Fly, 9, "", "",          3, -1, 0, "Part 9: a flight through its map" },
				{ "part11_fly",          K::Fly, 11, "", "",          0, 15, 0, "Part 11: a flight through its map" },

				{ "veyr",             K::Boss, 1, "boss",         "", 0, 0, 0, "Chapter I boss: Veyr, the Hollow Warden" },
				{ "mardun",           K::Boss, 2, "mardun_rise",  "", 0, 0, 0, "Chapter II boss: Mardun at Glasswater" },
				{ "thornwarden",      K::Boss, 3, "briar",        "", 0, 0, 0, "Chapter III boss: the Thornwarden in Seyra's temple" },
				{ "part4_boss",          K::Boss, 4, "boss", "", 0, 0, 0, "Part 4: its boss" },
				{ "part5_boss",          K::Boss, 5, "boss", "", 0, 0, 0, "Part 5: its boss" },
				{ "part6_boss",          K::Boss, 6, "boss", "", 0, 0, 0, "Part 6: its boss" },
				{ "part7_boss",          K::Boss, 7, "boss", "", 0, 0, 0, "Part 7: its boss" },
				{ "part8_boss",          K::Boss, 8, "boss", "", 0, 0, 0, "Part 8: its boss" },
				{ "part9_boss",          K::Boss, 9, "boss", "", 0, 0, 0, "Part 9: its boss" },

				{ "c1_raid",          K::Fight, 1,  "attack",       "", 0, 0, 8, "Chapter I: the raid, raiders among the fires (8 foes)" },
				{ "c2_lantern_line",  K::Fight, 2,  "lantern_line", "", 0, 0, 8, "Chapter II: the lantern line, Drowned and shields (8 foes)" },
				{ "part4_fight",         K::Fight, 4, "fight", "", 0, 0, 8, "Part 4: a fight (8 foes)" },
				{ "part8_fight",         K::Fight, 8, "fight", "", 0, 0, 8, "Part 8: a fight (8 foes)" },
				{ "part9_fight",         K::Fight, 9, "fight", "", 0, 0, 8, "Part 9: a fight (8 foes)" },
				{ "part11_fight",        K::Fight, 11, "fight", "", 0, 0, 8, "Part 11: a fight (8 foes)" },
				{ "part12_fight",        K::Fight, 12, "fight", "", 0, 0, 6, "Part 12: a fight (6 foes, the most this chapter ever has up)" },
				{ "part13_fight",        K::Fight, 13, "fight", "", 0, 0, 5, "Part 13: a fight (5 foes, the most this chapter ever has up)" },

				{ "cs_mardun_rise",   K::Cutscene, 2,  "mardun_rise", "", 0, 0, 0, "Cutscene: Mardun rises from the ice" },
				{ "part4_scene",         K::Cutscene, 4, "scene", "", 0, 0, 0, "Part 4: a scene" },
				{ "part8_scene",         K::Cutscene, 8, "scene", "", 0, 0, 0, "Part 8: a scene" },
				{ "part9_scene",         K::Cutscene, 9, "scene", "", 0, 0, 0, "Part 9: a scene" },
				{ "part11_scene",        K::Cutscene, 11, "scene", "", 0, 0, 0, "Part 11: a scene" },
				// (this part's boss is no foe of the wave kind, so no Boss scene can stage it; this scene has all of it
				// in the picture)
				{ "part12_scene",        K::Cutscene, 12, "scene", "", 0, 0, 0, "Part 12: a scene" },
				// (part 13's ground, sky and sea are put up by its checkpoints' own beats: a scene of it starts at one. A flight
				// holds the story back and would find no coast, so there is none)
				{ "part13_scene",        K::Cutscene, 13, "scene", "", 0, 0, 0, "Part 13: a scene" },

				{ "shiva_court",      K::Court, 1, "altar",        "", 0, 0, 0, "Chapter I: Mahadev's court, its gate, the bow and the lit court" },
				{ "shrine_to_lane",   K::Shrine, 1, "altar",       "", 0, 0, 0, "Chapter I: from the last lamp to the lane, while Mahadev's court comes in" },
			};
			return All;
		}

		const FScene* Find(const std::string& Name)
		{
			for (const FScene& S : Scenes())
				if (Name == S.Name) return &S;
			return nullptr;
		}

		const char* KindName(EKind K)
		{
			switch (K)
			{
			case EKind::Fly: return "fly";
			case EKind::Boss: return "boss";
			case EKind::Fight: return "fight";
			case EKind::Cutscene: return "cutscene";
			case EKind::Court: return "court";
			case EKind::Shrine: return "shrine";
			}
			return "";
		}

		std::string PartFile(int Chapter, const std::string& Beat)
		{
			if (Chapter == 1) return "chapter1";
			if (Chapter == 2) return Beat.rfind("dawn", 0) == 0 ? "chapter2_dawn" : "chapter2";
			return "chapter" + std::to_string(Chapter);
		}

		std::vector<const FScene*> Select(const std::string& Spec, std::vector<std::string>& OutUnknown)
		{
			std::vector<const FScene*> Out;
			OutUnknown.clear();
			if (Spec == "all")
			{
				for (const FScene& S : Scenes()) Out.push_back(&S);
				return Out;
			}
			std::stringstream In(Spec);
			std::string Name;
			while (std::getline(In, Name, ','))
			{
				if (Name.empty()) continue;
				if (const FScene* S = Find(Name)) Out.push_back(S);
				else OutUnknown.push_back(Name);
			}
			return Out;
		}

		std::vector<FAsk> Ask(const std::string& Spec, std::vector<std::string>& OutUnknown)
		{
			std::vector<FAsk> Out;
			OutUnknown.clear();
			std::map<std::string, int> Times;
			auto Add = [&](FAsk A)
			{
				const int N = ++Times[A.Scene->Name];
				A.Out = N == 1 ? std::string(A.Scene->Name) : std::string(A.Scene->Name) + "-" + std::to_string(N);
				Out.push_back(std::move(A));
			};
			if (Spec == "all")
			{
				for (const FScene& S : Scenes()) { FAsk A; A.Scene = &S; Add(std::move(A)); }
				return Out;
			}
			auto Plain = [](const std::string& V, bool bValue)
			{
				for (const char Ch : V) if (!std::isalnum(static_cast<unsigned char>(Ch)) && Ch != '_' && Ch != '.' && !(bValue && Ch == '-')) return false;
				return !V.empty();
			};
			std::stringstream In(Spec);
			std::string Item;
			while (std::getline(In, Item, ','))
			{
				if (Item.empty()) continue;
				const size_t At = Item.find('@');
				FAsk A;
				A.Scene = Find(Item.substr(0, At));
				bool bGood = A.Scene != nullptr && At != Item.size() - 1;
				if (bGood && At != std::string::npos)
				{
					std::stringstream Vars(Item.substr(At + 1));
					std::string Pair;
					while (std::getline(Vars, Pair, '+'))
					{
						const size_t Colon = Pair.find(':');
						const std::string Name = Pair.substr(0, Colon), Value = Colon == std::string::npos ? std::string() : Pair.substr(Colon + 1);
						if (!Plain(Name, false) || !Plain(Value, true)) { bGood = false; break; }
						A.CVars.emplace_back(Name, Value);
					}
				}
				if (bGood) Add(std::move(A));
				else OutUnknown.push_back(Item);
			}
			return Out;
		}

		std::string TriggerToCommandLine(const std::string& Text)
		{
			static const std::map<std::string, std::string> Keys = {
				{ "scenes", "devBenchmark" }, { "preset", "devBenchPreset" }, { "seconds", "devBenchSeconds" },
				{ "warmup", "devBenchWarmup" }, { "governor", "devBenchGovernor" }, { "run", "devBenchRun" }, { "cvars", "devCVars" } };
			std::string Out;
			std::stringstream In(Text);
			std::string Tok;
			while (In >> Tok)
			{
				const size_t Eq = Tok.find('=');
				if (Eq == std::string::npos || Eq == 0 || Eq + 1 >= Tok.size()) continue;
				const auto It = Keys.find(Tok.substr(0, Eq));
				if (It == Keys.end()) continue;
				const std::string Value = Tok.substr(Eq + 1);
				bool bSafe = Value.size() <= 512;
				for (const char C : Value) bSafe = bSafe && (std::isalnum(static_cast<unsigned char>(C)) || C == '_' || C == ',' || C == '.' || (It->first == "cvars" && C == ':'));
				if (bSafe) Out += " -" + It->second + "=" + Value;
			}
			return Out;
		}
	}
}
