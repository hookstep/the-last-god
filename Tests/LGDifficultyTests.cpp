// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the three difficulty modes (LGCore/LGDifficulty.h): Story and Warrior exactly as 1.0.31 set them, Godslayer above
// Warrior on every axis; the settings file's number; the attack slots Godslayer opens (LGCore/LGTokenCore.h: the
// default rules pick exactly what 1.0.29 picked); healing drops; the menu's rows and lines; and the Unreal side calling
// all of it. Run by Tests/run-tests.sh: difficulty-tests <ue5>.
#include "LGCore/LGDifficulty.h"
#include "LGCore/LGDamageCurve.h"
#include "LGCore/LGTokenCore.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

using namespace LGCore;

namespace
{
	int Checks = 0, Failures = 0;
	void Check(bool bOk, const std::string& What)
	{
		++Checks;
		if (bOk) return;
		if (++Failures <= 80) std::printf("  FAIL %s\n", What.c_str());
	}
	std::string Read(const std::string& Path)
	{
		std::ifstream F(Path);
		std::stringstream S;
		S << F.rdbuf();
		return S.str();
	}
	bool Has(const std::string& Text, const std::string& What) { return Text.find(What) != std::string::npos; }
	bool Near(double A, double B, double Eps = 1e-4) { return std::fabs(A - B) <= Eps; }
	std::string Num(double X) { char B[32]; std::snprintf(B, sizeof B, "%.2f", X); return B; }

	// "UPROPERTY() int32 Difficulty = 0;" lines of one class in a header: name -> "type = default"
	std::map<std::string, std::string> ClassProps(const std::string& Header, const std::string& ClassName)
	{
		std::map<std::string, std::string> Out;
		const size_t From = Header.find("class LASTGOD_API " + ClassName + " ");
		const size_t To = From == std::string::npos ? From : Header.find("\n};", From);
		if (To == std::string::npos) return Out;
		std::istringstream In(Header.substr(From, To - From));
		std::string Line;
		while (std::getline(In, Line))
		{
			const size_t U = Line.find("UPROPERTY()");
			if (U == std::string::npos) continue;
			std::string Decl = Line.substr(U + 11, Line.find(';', U) - U - 11);
			while (!Decl.empty() && Decl.front() == ' ') Decl.erase(0, 1);
			std::string Default;
			if (const size_t Eq = Decl.find('='); Eq != std::string::npos) { Default = Decl.substr(Eq + 1); Decl = Decl.substr(0, Eq); }
			while (!Decl.empty() && Decl.back() == ' ') Decl.pop_back();
			while (!Default.empty() && Default.front() == ' ') Default.erase(0, 1);
			const size_t Sp = Decl.rfind(' ');
			if (Sp == std::string::npos) continue;
			Out[Decl.substr(Sp + 1)] = Decl.substr(0, Sp) + " = " + Default;
		}
		return Out;
	}

	TokenHolders OldPick(const std::vector<TokenCandidate>& Foes)
	{
		TokenHolders Out;
		int Threats = 0;
		bool bMeleeBusy = false, bRangedBusy = false;
		for (const TokenCandidate& F : Foes)
			if (IsThreat(F)) { ++Threats; (UsesRangedSlot(F) ? bRangedBusy : bMeleeBusy) = true; }
		if (Threats >= ThreatCap) return Out;
		double BestMelee = -1e18, BestRanged = -1e18;
		for (const TokenCandidate& F : Foes)
		{
			if (F.bBoss || F.State != EFoeState::Chase) continue;
			const double Score = TokenScore(F);
			if (F.bRanged)
			{
				if (!bRangedBusy && F.bReady && Score > BestRanged) { BestRanged = Score; Out.Ranged = F.Id; }
			}
			else if (!bMeleeBusy && Score > BestMelee) { BestMelee = Score; Out.Melee = F.Id; }
		}
		if (Out.Melee && Out.Ranged && Threats + 2 > ThreatCap)
		{
			if (BestRanged > BestMelee) Out.Melee = 0;
			else Out.Ranged = 0;
		}
		return Out;
	}
	bool OldMayStart(bool bBoss, bool bRanged, const std::vector<TokenCandidate>& Others)
	{
		const bool bRangedSlot = bRanged && !bBoss;
		int Threats = 0;
		for (const TokenCandidate& O : Others)
		{
			if (!IsThreat(O)) continue;
			if (UsesRangedSlot(O) == bRangedSlot) return false;
			++Threats;
		}
		return Threats < ThreatCap;
	}

	unsigned Seed = 12345u;
	unsigned Rnd() { Seed = Seed * 1664525u + 1013904223u; return Seed >> 8; }
	TokenCandidate Foe(int Id, EFoeState St, double Idle, double Dist, bool bRanged = false, bool bBoss = false, double Pressing = 0)
	{
		TokenCandidate F; F.Id = Id; F.State = St; F.Idle = Idle; F.Distance = Dist; F.bRanged = bRanged; F.bBoss = bBoss; F.Pressing = Pressing;
		return F;
	}
	TokenRules RulesOf(Difficulty::EMode M)
	{
		TokenRules R;
		R.MeleeSlots = Difficulty::MeleeSlots(M);
		R.Cap = Difficulty::ThreatCap(M);
		R.Stagger = Difficulty::SecondBlowAfter;
		return R;
	}
}

int main(int Argc, char** Argv)
{
	using D = Difficulty;
	using M = D::EMode;
	const std::string Ue5 = Argc > 1 ? Argv[1] : ".";
	const M All[] = { M::Story, M::Warrior, M::Godslayer };

	// --- the three modes and their order
	Check(D::Count == 3 && static_cast<int>(M::Story) == 0 && static_cast<int>(M::Warrior) == 1 && static_cast<int>(M::Godslayer) == 2, "three modes: Story 0, Warrior 1, Godslayer 2");
	Check(std::string(D::Name(M::Story)) == "Story" && std::string(D::Name(M::Warrior)) == "Warrior" && std::string(D::Name(M::Godslayer)) == "Godslayer", "names");
	Check(D::Recommended == M::Warrior && D::CardRow(M::Warrior) == "Warrior (recommended)" && D::CardRow(M::Story) == "Story" && D::CardRow(M::Godslayer) == "Godslayer", "1.0.43: the New Game card marks Warrior recommended, the other rows are the plain names");
	Check(D::Next(M::Story) == M::Warrior && D::Next(M::Warrior) == M::Godslayer && D::Next(M::Godslayer) == M::Story, "Settings steps Story, Warrior, Godslayer and round again");
	Check(D::Next(M::Story, -1) == M::Godslayer && D::Next(M::Godslayer, -1) == M::Warrior && D::Next(M::Warrior, -1) == M::Story, "the left half steps back");
	for (const M Mode : All) Check(D::Next(D::Next(D::Next(Mode))) == Mode && D::Next(D::Next(Mode, 1), -1) == Mode, std::string("stepping is a cycle from ") + D::Name(Mode));

	// --- the settings file's number: an older file loads as it always did
	Check(D::FromSave(0) == M::Story && D::FromSave(1) == M::Warrior && D::FromSave(2) == M::Godslayer, "save: 0 Story, 1 Warrior, 2 Godslayer");
	for (const M Mode : All) Check(D::FromSave(D::ToSave(Mode)) == Mode, std::string("save: round trip of ") + D::Name(Mode));
	Check(D::ToSave(M::Story) == 0 && D::ToSave(M::Warrior) == 1, "save: Story and Warrior keep 1.0.31's numbers");
	{
		// .. 1.0.39's first build read the field with: Value == 1 ? Warrior: Story
		auto OldFromSave = [](int V) { return V == 1 ? M::Warrior : M::Story; };
		bool bSame = true;
		for (int V = -1000; V <= 1000; ++V) if (V != 2) bSame = bSame && D::FromSave(V) == OldFromSave(V);
		Check(bSame, "save: every number but 2 loads the mode it loaded before (a missing field is 0: Story)");
		Check(OldFromSave(D::ToSave(M::Godslayer)) == M::Story, "save: a build from before Godslayer reads its number as Story (nothing breaks going back)");
		Check(D::FromSave(-1) == M::Story && D::FromSave(3) == M::Story && D::FromSave(7) == M::Story && D::FromSave(1 << 30) == M::Story, "save: an odd number is Story");
	}
	{
		// the settings class: every field 1.0.39 shipped is still there with the same type and default, and what this adds
		// defaults to "not yet" (a file written before it has no such tag and takes the default)
		const std::map<std::string, std::string> Old = ClassProps(Read(Ue5 + "/Tests/saves/LGSave-1.0.39.h"), "ULGSettingsSave");
		const std::map<std::string, std::string> Now = ClassProps(Read(Ue5 + "/LastGod/Source/LastGod/Public/LGSave.h"), "ULGSettingsSave");
		int Same = 0;
		for (const auto& P : Old) if (Now.count(P.first) && Now.at(P.first) == P.second) ++Same; else std::printf("  settings field changed: %s\n", P.first.c_str());
		Check(Old.size() > 40 && Same == static_cast<int>(Old.size()), "save: all " + std::to_string(Old.size()) + " settings fields of 1.0.39 are kept with their types and defaults (" + std::to_string(Same) + ")");
		Check(Now.count("Difficulty") && Now.at("Difficulty") == "int32 = 0" && Now.count("bDifficultyAsked") && Now.at("bDifficultyAsked") == "bool = false", "save: Difficulty is still an int32 that defaults to 0 (Story)");
		Check(Now.count("bHarderHintSeen") && Now.at("bHarderHintSeen") == "bool = false" && !Old.count("bHarderHintSeen"), "save: the new one-time flag defaults to false");
		int Added = 0;
		for (const auto& P : Now) Added += Old.count(P.first) ? 0 : 1;
		// (the fifth, counted by itself: bDifficultyChosen, false = he never chose, as in every file from before)
		const bool bChosenNew = Now.count("bDifficultyChosen") && Now.at("bDifficultyChosen") == "bool = false" && !Old.count("bDifficultyChosen");
		Check(bChosenNew, "save: 1.0.50 bDifficultyChosen is new and false in every older file");
		Added -= bChosenNew ? 1 : 0;

		// (the two of the Hindi subtitles, counted by themselves: not chosen, and the offer not seen, as in every file from before)
		const bool bHindiNew = Now.count("SubtitleLanguage") && Now.at("SubtitleLanguage") == "int32 = 0" && Now.count("bHindiOfferSeen") && Now.at("bHindiOfferSeen") == "bool = false" && !Old.count("SubtitleLanguage") && !Old.count("bHindiOfferSeen");
		Check(bHindiNew, "save: 1.0.50 SubtitleLanguage and bHindiOfferSeen are new, and not chosen and not seen in every older file");
		Added -= bHindiNew ? 2 : 0;

		// (HudLessons, 0 = not decided yet: an older file is decided on its first 1.0.45 load, LGCore::Wire::HudLessonsAtLoad)
		// (bReminder, Settings > Story reminder; on, as Share anonymous usage is: a file from before it takes the default)
		Check(Added == 3 && Now.count("HudLessons") && Now.at("HudLessons") == "int32 = 0" && Now.count("bReminder") && Now.at("bReminder") == "bool = true", "save: three more fields since 1.0.39 (bHarderHintSeen, HudLessons = 0, bReminder = true), none renamed (" + std::to_string(Added) + ")");
		const std::map<std::string, std::string> OldGame = ClassProps(Read(Ue5 + "/Tests/saves/LGSave-1.0.39.h"), "ULGSaveGame");
		const std::map<std::string, std::string> NowGame = ClassProps(Read(Ue5 + "/LastGod/Source/LastGod/Public/LGSave.h"), "ULGSaveGame");
		// (the Warden's hammer adds two fields to the progress save, both new with empty defaults; every 1.0.39 field
		// is kept as it was, so an old save loads with no hammer)
		int KeptGame = 0, NewGame = 0;
		for (const auto& P : OldGame) KeptGame += NowGame.count(P.first) && NowGame.at(P.first) == P.second ? 1 : 0;
		for (const auto& P : NowGame) NewGame += OldGame.count(P.first) ? 0 : 1;
		Check(OldGame.size() > 15 && KeptGame == static_cast<int>(OldGame.size()), "save: every progress save (Part1) field of 1.0.39 kept with its type and default");
		// (DarshanAttemptVersion, 0 = an attempt at the shrine's film written by an older build: LGCore::Darshan::AttemptedOnLoad)
		// (the mandir: six fields, all zero in an older save: its rules' stage and lamps, the rewards given, the sthan's bow,
		// the second life, the mark that a mandir build wrote them; LGSave.h)
		Check(NowGame.count("MandirStage") && NowGame.at("MandirStage") == "int32 = 0" && NowGame.count("MandirLamps") && NowGame.at("MandirLamps") == "int32 = 0"
			&& NowGame.count("bMandirRewards") && NowGame.at("bMandirRewards") == "bool = false" && NowGame.count("bSthanBowed") && NowGame.at("bSthanBowed") == "bool = false"
			&& NowGame.count("MandirSecondLives") && NowGame.at("MandirSecondLives") == "int32 = 0" && NowGame.count("MandirVersion") && NowGame.at("MandirVersion") == "int32 = 0",
			"save: the mandir's six fields (its mark, MandirVersion, with them), zero or false in every older save");
		// (Drumback, the war-beast's yard he has not won yet: how often he fell there, its gate down. Empty in every older save, and
		// empty is a new fight: LGCore::Drumback::KeptFrom, Tests/LGDrumbackTests.cpp)
		Check(NowGame.count("Drumback") && NowGame.at("Drumback") == "FString = ", "save: 1.0.51 Drumback in the progress save (empty: a new fight in the yard, as before)");
		// (Wreckmaw, the boats still tied to the boss of part 12 he has not beaten yet. 0 in every older save, and 0 is a new fight:
		// LGCore::Wreckmaw::Recall, Tests/LGWreckmawTests.cpp)
		Check(NowGame.count("Wreckmaw") && NowGame.at("Wreckmaw") == "int32 = 0", "save: 1.0.51 Wreckmaw in the progress save (0: a new fight, as every older save has it)");
		Check(NewGame == 13 && NowGame.count("bHammer") && NowGame.at("bHammer") == "bool = false" && NowGame.count("HammerSkin")
			&& NowGame.count("DarshanAttemptVersion") && NowGame.at("DarshanAttemptVersion") == "int32 = 0", "save: 1.0.42 adds only bHammer (false) and HammerSkin; 1.0.48 DarshanAttemptVersion (0: an older build's attempt)");
		// (the shrine's darshan seen, false in every older save: a player mid-Chapter One sees it once)
		Check(NowGame.count("bDarshanSeen") && NowGame.at("bDarshanSeen") == "bool = false", "save: 1.0.45 bDarshanSeen in the progress save (false: an older save has not seen it)");
		// (crash guard: its film attempted, false in every older save: an older save plays it as before)
		// (part 13: the two builds before it, both classes: a save and a settings file of either load whole)
		for (const char* Build : { "1.0.49", "1.0.50" })
			for (const char* Class : { "ULGSaveGame", "ULGSettingsSave" })
			{
				const std::map<std::string, std::string> Was = ClassProps(Read(Ue5 + "/Tests/saves/LGSave-" + Build + ".h"), Class), Is = ClassProps(Read(Ue5 + "/LastGod/Source/LastGod/Public/LGSave.h"), Class);
				std::string Gone;
				for (const auto& P : Was) if (!Is.count(P.first) || Is.at(P.first) != P.second) Gone += " " + P.first;
				Check(Was.size() > 30 && Gone.empty(), std::string("save: every field of ") + Build + "'s " + Class + " is kept with its type and default (" + std::to_string(Was.size()) + ")" + Gone);
			}
		Check(NowGame.count("bDarshanAttempted") && NowGame.at("bDarshanAttempted") == "bool = false", "save: 1.0.45 bDarshanAttempted in the progress save (false: an older save never held the film back)");
	}
	Check(D::FromName("story") == 0 && D::FromName("Warrior") == 1 && D::FromName("GODSLAYER") == 2 && D::FromName("2") == 2 && D::FromName("1") == 1 && D::FromName("0") == 0, "-devDifficulty= takes the three names in any case, or 0 / 1 / 2");
	Check(D::FromName("hard") == -1 && D::FromName("") == -1 && D::FromName(nullptr) == -1, "-devDifficulty= an unknown word is none of them");

	// --- Story: every scale 1 (fights), Warrior: 1.0.31's numbers to the digit
	Check(D::DamageScale(M::Story) == 1.f && D::CapScale(M::Story) == 1.f && D::HealthScale(M::Story, false) == 1.f && D::HealthScale(M::Story, true) == 1.f
		&& D::WindupScale(M::Story) == 1.f && D::RecoverScale(M::Story) == 1.f && D::ParryWindow(M::Story, 0.2f) == 0.2f && D::GapScale(M::Story) == 1.f
		&& D::MeleeSlots(M::Story) == 1 && D::ThreatCap(M::Story) == ThreatCap && D::ComboChance(M::Story) == 0.35f && !D::BossFollowUp(M::Story), "Story: every scale 1, one melee slot, the cap of 2, the 35% combo");
	Check(D::DamageScale(M::Warrior) == 1.25f && D::CapScale(M::Warrior) == 1.25f && D::HealthScale(M::Warrior, false) == 1.2f && D::HealthScale(M::Warrior, true) == 1.3f
		&& D::WindupScale(M::Warrior) == 0.9f && D::RecoverScale(M::Warrior) == 0.8f && Near(D::ParryWindow(M::Warrior, 0.2f), 0.14), "Warrior: x1.25 blows and caps, x1.2 / x1.3 health (1.0.43: bosses were x1.15), 0.9 wind-ups, 0.8 recoveries, the 0.14 s parry (1.0.31)");
	Check(D::GapScale(M::Warrior) == 1.f && D::MeleeSlots(M::Warrior) == 1 && D::ThreatCap(M::Warrior) == ThreatCap && D::ComboChance(M::Warrior) == 0.35f && !D::BossFollowUp(M::Warrior), "Warrior: nothing Godslayer adds reaches it");
	for (const float W : { 0.42f, 0.5f, 0.52f, 0.55f, 0.72f, 0.8f, 0.85f, 0.94f, 0.95f, 1.f, 1.4f, 3.f })
	{
		Check(D::Windup(M::Story, W) == W, "Story: a " + Num(W) + " s wind-up untouched");
		const float Old = W <= 0.5f ? W : std::max(0.5f, W * 0.9f);
		Check(Near(D::Windup(M::Warrior, W), Old), "Warrior: a " + Num(W) + " s wind-up as 1.0.31 (" + Num(Old) + ")");
	}
	{
		int Carry = 0;
		bool bAll = true;
		for (const M Mode : { M::Story, M::Warrior }) for (int N = 0; N <= 6; ++N) bAll = bAll && D::HeartwoodDrop(Mode, N, Carry) == N && Carry == 0;
		Check(bAll, "Story and Warrior: every heartwood orb drops, as before");
	}

	// --- Godslayer: above Warrior on every axis, inside the brief's numbers
	const M G = M::Godslayer, Wr = M::Warrior;
	Check(Near(D::DamageScale(G), 1.6) && D::CapScale(G) == D::DamageScale(G), "Godslayer: foes hit x1.6, the caps grow with the blows");
	Check(Near(D::HealthScale(G, false), 1.5) && D::HealthScale(G, true) >= 1.3f && D::HealthScale(G, true) <= 1.7f, "Godslayer: foes last x1.5 (bosses x" + Num(D::HealthScale(G, true)) + ")");
	Check(D::DamageScale(G) > D::DamageScale(Wr) && D::HealthScale(G, false) > D::HealthScale(Wr, false) && D::HealthScale(G, true) > D::HealthScale(Wr, true), "Godslayer: more damage and health than Warrior");
	Check(D::WindupScale(G) < D::WindupScale(Wr) && D::RecoverScale(G) < D::RecoverScale(Wr) && D::GapScale(G) < D::GapScale(Wr), "Godslayer: quicker wind-ups, shorter recoveries and gaps than Warrior");
	Check(D::ParryWindow(G, 0.2f) < D::ParryWindow(Wr, 0.2f) && D::ParryWindow(G, 0.2f) >= 0.1f, "Godslayer: a tighter parry window than Warrior, never under 0.1 s (" + Num(D::ParryWindow(G, 0.2f)) + ")");
	Check(D::MeleeSlots(G) == 2 && D::ThreatCap(G) == 3 && D::SecondBlowAfter >= 0.3f, "Godslayer: two melee foes at once, three threats with an archer, the second blow at least 0.3 s behind");
	Check(D::ComboChance(G) > D::ComboChance(Wr) && D::ComboChance(G) <= 0.7f && D::BossFollowUp(G) && D::BossFollowUpWindup >= D::MinWindup, "Godslayer: more second blows; a boss's follow-up is readable (0.5 s or more)");
	// the held windows a hook opens on a boss are shorter on Godslayer only (and never under half)
	Check(D::BossOpenScale(M::Story) == 1.f && D::BossOpenScale(M::Warrior) == 1.f && D::BossOpenScale(G) < 1.f && D::BossOpenScale(G) >= 0.5f, "Godslayer: a boss is held for less of the fight");
	Check(D::MinWindup == 0.5f, "the 0.5 s floor is kept");
	for (const float W : { 0.42f, 0.5f, 0.52f, 0.55f, 0.72f, 0.8f, 0.85f, 0.94f, 0.95f, 1.f, 1.4f, 3.f })
	{
		const float Got = D::Windup(G, W);
		Check(Got <= W && (W <= D::MinWindup ? Got == W : Got >= D::MinWindup), "Godslayer: a " + Num(W) + " s wind-up never under the floor, never lengthened (" + Num(Got) + ")");
		Check(Got <= D::Windup(Wr, W), "Godslayer: a " + Num(W) + " s wind-up no slower than Warrior's");
	}
	Check(Near(D::Windup(G, 1.f), 0.8) && D::Windup(G, 0.55f) == 0.5f && D::Windup(G, 0.42f) == 0.42f, "Godslayer: 1 s -> 0.8 s, 0.55 s -> the floor, a raider's 0.42 s second blow left alone");
	{
		// beatable: no single blow takes half of Arin's health, in any chapter, at the health the curve expects of him
		using C = DamageCurve;
		bool bOk = true;
		float Worst = 0.f;
		for (int Ch = 1; Ch <= 13; ++Ch)
		{
			const float Max = C::ExpectedMaxHealth(Ch);
			for (const C::EBlow Kind : { C::EBlow::Regular, C::EBlow::Boss, C::EBlow::BossUnblockable })
			{
				const float Blow = C::Blow(500.f * D::DamageScale(G), Ch, Kind, Max * D::CapScale(G));
				Worst = std::max(Worst, Blow / Max);
				bOk = bOk && Blow < Max * 0.5f;
			}
			// a raider's blow: harder than Warrior's, and five or more to kill
			const float Raider = C::Blow(C::BaseRaiderBlow * D::DamageScale(G), Ch, C::EBlow::Regular, Max * D::CapScale(G));
			const float RaiderW = C::Blow(C::BaseRaiderBlow * D::DamageScale(Wr), Ch, C::EBlow::Regular, Max * D::CapScale(Wr));
			bOk = bOk && Raider > RaiderW && Raider * 5.f <= Max + 1.f;
		}
		Check(bOk, "Godslayer: the hardest capped blow takes under half of Arin's health in every chapter (worst " + Num(Worst * 100.f) + "%), a raider needs five");
	}
	{
		// healing: half the heartwood, the odd orb carried to the next drop
		int Carry = 0, Got = 0;
		std::string Seq;
		for (int I = 0; I < 8; ++I) { const int N = D::HeartwoodDrop(G, 1, Carry); Got += N; Seq += std::to_string(N); }
		Check(Got == 4 && Seq == "01010101", "Godslayer: single orbs drop every second time (" + Seq + ")");
		Carry = 0;
		Check(D::HeartwoodDrop(G, 4, Carry) == 2 && Carry == 0 && D::HeartwoodDrop(G, 2, Carry) == 1 && D::HeartwoodDrop(G, 0, Carry) == 0, "Godslayer: Veyr's four orbs are two, a hunter's two are one");
		Carry = 0;
		int Total = 0, Asked = 0;
		for (int I = 0; I < 200; ++I) { const int N = static_cast<int>(Rnd() % 5); Asked += N; Total += D::HeartwoodDrop(G, N, Carry); }
		Check(Total * 2 <= Asked && Total * 2 >= Asked - 1 && (Carry == 0 || Carry == 1), "Godslayer: over any run of drops exactly half the heartwood falls (" + std::to_string(Total) + " of " + std::to_string(Asked) + ")");
	}

	// --- the attack slots: the default rules are 1.0.29's, on every set
	{
		const EFoeState States[] = { EFoeState::Idle, EFoeState::Chase, EFoeState::Chase, EFoeState::Chase, EFoeState::Windup, EFoeState::Strike, EFoeState::Recover, EFoeState::Stagger, EFoeState::Down, EFoeState::Dead };
		bool bPick = true, bStart = true, bExplicit = true;
		for (int Set = 0; Set < 20000; ++Set)
		{
			std::vector<TokenCandidate> Foes;
			const int N = static_cast<int>(Rnd() % 7);
			for (int I = 0; I < N; ++I)
			{
				TokenCandidate F = Foe(I + 1, States[Rnd() % 10], (Rnd() % 100) / 10.0, (Rnd() % 150) / 10.0, Rnd() % 3 == 0, Rnd() % 9 == 0, (Rnd() % 100) / 100.0);
				F.bReady = Rnd() % 4 != 0;
				Foes.push_back(F);
			}
			const TokenHolders A = PickTokenHolders(Foes, true), B = OldPick(Foes);
			bPick = bPick && A.Melee == B.Melee && A.Ranged == B.Ranged && A.Melee2 == 0;
			for (const M Mode : { M::Story, M::Warrior })
			{
				const TokenHolders C = PickTokenHolders(Foes, true, RulesOf(Mode));
				bExplicit = bExplicit && C.Melee == B.Melee && C.Ranged == B.Ranged && C.Melee2 == 0;
				for (int K = 0; K < 4; ++K) bExplicit = bExplicit && MayStartAttack(K & 1, K & 2, Foes, RulesOf(Mode)) == OldMayStart(K & 1, K & 2, Foes);
			}
			for (int K = 0; K < 4; ++K) bStart = bStart && MayStartAttack(K & 1, K & 2, Foes) == OldMayStart(K & 1, K & 2, Foes);
			// lg.R37Combat 0: 1.0.28's one token, whatever the rules
			const TokenHolders Off = PickTokenHolders(Foes, false, RulesOf(G));
			bPick = bPick && Off.Melee == PickTokenHolder(Foes) && Off.Ranged == 0 && Off.Melee2 == 0;
		}
		Check(bPick, "slots: the default rules pick the holders 1.0.29 picked on 20000 random sets (and never a second melee holder)");
		Check(bStart, "slots: the default rules let a foe start exactly when 1.0.29 did");
		Check(bExplicit, "slots: Story's and Warrior's rules are those defaults");
		Check(Near(StrikeGap(false, true, 0.0), 0.45) && Near(StrikeGap(false, true, 0.5), 0.625) && Near(StrikeGap(true, true, 0.5), 0.6) && Near(StrikeGap(false, false, 0.5), 0.85), "gap: unscaled it is 1.0.29's");
		Check(Near(StrikeGap(false, true, 0.5, D::GapScale(M::Story)), 0.625) && Near(StrikeGap(true, true, 0.5, D::GapScale(M::Warrior)), 0.6), "gap: Story's and Warrior's scale leaves it alone");
		Check(Near(StrikeGap(false, true, 0.0, D::GapScale(G)), 0.45 * D::GapScale(G)) && StrikeGap(true, true, 0.999, D::GapScale(G)) < StrikeGap(true, true, 0.999) && StrikeGap(false, true, 0.0, D::GapScale(G)) >= 0.2, "gap: Godslayer's foes come again sooner, never under 0.2 s");
	}

	// --- Godslayer's slots
	{
		using S = EFoeState;
		const TokenRules R = RulesOf(G);
		std::vector<TokenCandidate> W{ Foe(1, S::Chase, 1.0, 3.0), Foe(2, S::Chase, 2.0, 3.5), Foe(3, S::Chase, 0.5, 3.0), Foe(4, S::Chase, 4.0, 10.0, true) };
		TokenHolders H = PickTokenHolders(W, true, R);
		Check(H.Melee == 2 && H.Melee2 == 1 && H.Ranged == 4, "Godslayer: the two longest-waiting melee chasers and the archer hold (three threats fit)");
		W[1].State = S::Windup;
		H = PickTokenHolders(W, true, R);
		Check(H.Melee == 1 && H.Melee2 == 0 && H.Ranged == 4, "Godslayer: one melee foe winding up leaves one melee slot, the archer's too");
		Check(PickTokenHolders(W, true).Melee == 0, "(Story: nobody else presses in while one winds up)");
		W[1].Pressing = 0.1;
		Check(!MayStartAttack(false, false, { W[1], W[2], W[3] }, R), "Godslayer: the second melee foe waits while the first is 0.1 s into its wind-up");
		W[1].Pressing = 0.45;
		Check(MayStartAttack(false, false, { W[1], W[2], W[3] }, R), "Godslayer: 0.45 s in, the second may start (the blows land apart)");
		Check(!MayStartAttack(false, false, { W[1], W[2], W[3] }), "(Story: it may not)");
		W[1].State = S::Strike; W[1].Pressing = 0.0;
		Check(MayStartAttack(false, false, { W[1], W[2], W[3] }, R), "Godslayer: beside a foe already striking the second may start");
		W[0].State = S::Windup; W[0].Pressing = 0.6;
		H = PickTokenHolders(W, true, R);
		Check(H.Melee == 0 && H.Melee2 == 0 && H.Ranged == 4, "Godslayer: two melee foes pressing fill both melee slots; the archer still holds (third threat)");
		Check(!MayStartAttack(false, false, { W[0], W[1], W[3] }, R), "Godslayer: never a third melee foe");
		Check(MayStartAttack(false, true, { W[0], W[1], W[2] }, R), "Godslayer: the archer may draw beside two melee blows");
		W[3].State = S::Windup;
		H = PickTokenHolders(W, true, R);
		Check(H.Melee == 0 && H.Melee2 == 0 && H.Ranged == 0, "Godslayer: three threats: nobody else holds");
		Check(!MayStartAttack(true, false, { W[0], W[1], W[3] }, R) && !MayStartAttack(false, true, { W[0], W[1], W[3] }, R), "Godslayer: the cap of three holds for a boss and for a second archer");
		// a boss fight with adds: an add may swing while the boss winds up, 0.4 s behind him
		std::vector<TokenCandidate> B{ Foe(9, S::Windup, 0, 3, false, true, 0.5), Foe(1, S::Chase, 5, 3), Foe(2, S::Chase, 4, 3), Foe(3, S::Chase, 5, 9, true) };
		H = PickTokenHolders(B, true, R);
		Check(H.Melee == 1 && H.Melee2 == 0 && H.Ranged == 3, "Godslayer: beside a boss winding up one add presses in, and the archer");
		Check(MayStartAttack(false, false, { B[0], B[2], B[3] }, R) && !MayStartAttack(false, false, { B[0], B[2], B[3] }), "Godslayer: an add may swing beside the boss (Story: it waits on him)");
		B[0].Pressing = 0.2;
		Check(!MayStartAttack(false, false, { B[0], B[2], B[3] }, R), "Godslayer: not in the first 0.4 s of the boss's wind-up");
		B[1].State = S::Windup; B[1].Pressing = 0.5; B[0].State = S::Chase;
		Check(MayStartAttack(true, false, { B[1], B[2], B[3] }, R), "Godslayer: the boss may start beside one add's blow");
		// two wanted, room for one more threat: the longer wait gets it
		std::vector<TokenCandidate> T{ Foe(7, S::Strike, 0, 2), Foe(8, S::Strike, 0, 9, true), Foe(1, S::Chase, 3, 2), Foe(2, S::Chase, 9, 2) };
		H = PickTokenHolders(T, true, R);
		Check(H.Melee == 2 && H.Melee2 == 0 && H.Ranged == 0, "Godslayer: two threats in flight, one melee slot and one place under the cap: the longest wait");
		// the holders never outnumber the room under the cap, on any set
		bool bRoom = true, bOne = true;
		const EFoeState States[] = { S::Chase, S::Chase, S::Chase, S::Windup, S::Strike, S::Recover, S::Stagger };
		for (int Set = 0; Set < 20000; ++Set)
		{
			std::vector<TokenCandidate> Foes;
			const int N = static_cast<int>(Rnd() % 8);
			int Threats = 0, MeleeThreats = 0;
			for (int I = 0; I < N; ++I)
			{
				Foes.push_back(Foe(I + 1, States[Rnd() % 7], (Rnd() % 100) / 10.0, (Rnd() % 150) / 10.0, Rnd() % 3 == 0, Rnd() % 9 == 0, (Rnd() % 100) / 100.0));
				if (IsThreat(Foes.back())) { ++Threats; MeleeThreats += UsesRangedSlot(Foes.back()) ? 0 : 1; }
			}
			const TokenHolders P = PickTokenHolders(Foes, true, R);
			const int Held = (P.Melee ? 1 : 0) + (P.Melee2 ? 1 : 0) + (P.Ranged ? 1 : 0);
			bRoom = bRoom && Held <= std::max(0, R.Cap - Threats) && (P.Melee ? 1 : 0) + (P.Melee2 ? 1 : 0) <= std::max(0, R.MeleeSlots - MeleeThreats) && (!P.Melee2 || (P.Melee && P.Melee2 != P.Melee));
			for (const TokenCandidate& F : Foes)
			{
				if (F.Id != P.Melee && F.Id != P.Melee2 && F.Id != P.Ranged) continue;
				bOne = bOne && !F.bBoss && F.State == S::Chase && (F.Id == P.Ranged) == F.bRanged;
			}
		}
		Check(bRoom, "Godslayer: the holders never outnumber the melee slots left or the room under the cap (20000 random sets)");
		Check(bOne, "Godslayer: a holder is always a chasing foe in its own slot, never the boss");
	}

	// --- where a player finds it
	Check(D::SettingsRow(M::Story) == "Difficulty   < Story 1/3 >" && D::SettingsRow(M::Warrior) == "Difficulty   < Warrior 2/3 >" && D::SettingsRow(G) == "Difficulty   < Godslayer 3/3 >", "Settings: the row names the mode and where it stands among the three");
	Check(D::PauseRow(M::Story) == "Difficulty: Story" && D::PauseRow(G) == "Difficulty: Godslayer", "pause menu: the mode in use");
	for (const M Mode : All)
	{
		Check(D::SettingsRow(Mode).rfind(D::RowLabel, 0) == 0 && Has(D::SettingsRow(Mode), "   <"), std::string("Settings: a setting row the menu can turn (") + D::Name(Mode) + ")");
		Check(D::PauseRow(Mode).rfind(D::RowLabel, 0) == 0 && !Has(D::PauseRow(Mode), "   <") && D::PauseRow(Mode).size() <= 24, std::string("pause menu: a plain, short row (") + D::Name(Mode) + ")");
		Check(Has(D::SettingsLine(Mode), D::Name(Mode)) && std::string(D::Blurb(Mode)).size() > 20 && std::string(D::Blurb(Mode)).size() <= 110, std::string("Settings and the card say what ") + D::Name(Mode) + " does");
		Check(Has(D::CardText(), std::string(D::Name(Mode)) + ": " + D::Blurb(Mode)), std::string("the New Game card lists ") + D::Name(Mode));
	}
	Check(Has(D::CardText(), D::CardBody) && Has(D::SettingsLine(M::Story), "Too easy?") && Has(D::SettingsLine(M::Warrior), "Godslayer") && !Has(D::SettingsLine(G), "Too easy"), "Settings points a Story or Warrior player at the harder modes");
	Check(std::string(D::HarderHint(M::Story)) == "Too easy? Try Warrior or Godslayer in Settings" && std::string(D::HarderHint(M::Warrior)) == "Too easy? Try Godslayer in Settings" && std::string(D::HarderHint(G)).empty(), "the title page's line, by the mode played");
	Check(D::ShowHarderHint(true, M::Story, false) && D::ShowHarderHint(true, M::Warrior, false), "the line shows once Book One is finished on Story or Warrior");
	Check(!D::ShowHarderHint(true, M::Story, true) && !D::ShowHarderHint(true, M::Warrior, true), "the line shows one time only");
	Check(!D::ShowHarderHint(false, M::Story, false) && !D::ShowHarderHint(true, G, false) && !D::ShowHarderHint(false, G, true), "no line mid-Book, none on Godslayer");
	Check(std::string(D::HarderHint(M::Story)).rfind("Continue", 0) != 0 && std::string(D::HarderHint(M::Story)).rfind("New Game", 0) != 0, "the line is never taken for the Continue or New Game row");

	// --- the Unreal side calls it
	{
		const std::string Src = Ue5 + "/LastGod/Source/LastGod/";
		const std::string Menu = Read(Src + "Private/LGMenu.cpp"), Enemy = Read(Src + "Private/LGEnemy.cpp"), Tok = Read(Src + "Private/LGAttackTokenSubsystem.cpp");
		const std::string Play = Read(Src + "Private/LGGameplay.cpp"), Save = Read(Src + "Private/LGSave.cpp"), Bot = Read(Src + "Private/LGChapterBot.cpp"), Chr = Read(Src + "Private/LGCharacter.cpp");
		Check(Has(Menu, "LGCore::Difficulty::SettingsRow(ULGSaveSubsystem::Difficulty(this))") && Has(Menu, "LGCore::Difficulty::SettingsLine("), "menu: Settings draws the labelled row and says what the mode does");
		Check(Has(Menu, "LGCore::Difficulty::PauseRow(ULGSaveSubsystem::Difficulty(this))"), "menu: the pause menu shows the difficulty in use");
		Check(Has(Menu, "LGCore::Difficulty::Next(ULGSaveSubsystem::Difficulty(this), Dir)") && !Has(Menu, "Difficulty::Toggle"), "menu: the row steps through all three");
		Check(Has(Menu, "LGCore::Difficulty::ShowHarderHint(") && Has(Menu, "bHarderHintSeen = true") && Has(Menu, "LGCore::Difficulty::HarderHint("), "menu: the title page's line, shown once and remembered");
		Check(Has(Menu, "LGCore::Difficulty::CardText()") && Has(Menu, "S->SetDifficulty(LGCore::Difficulty::FromSave(Index))") && Has(Menu, "I < LGCore::Difficulty::Count"), "menu: the New Game card offers every mode");
		{
			// the pause menu's last branch quits to the title: the difficulty row must be answered before it
			const size_t At = Menu.find("case ELGMenuPage::Pause:\n\t\tif (Row == TEXT(\"Resume\"))");
			const size_t Quit = At == std::string::npos ? At : Menu.find("else UGameplayStatics::OpenLevel", At);
			const size_t Row = At == std::string::npos ? At : Menu.find("OpenDifficultySetting();", At);
			Check(At != std::string::npos && Row != std::string::npos && Quit != std::string::npos && Row < Quit, "menu: the pause menu's difficulty row opens Settings (it never falls through to Quit)");
		}
		Check(Has(Tok, "LGCore::Difficulty::MeleeSlots(M)") && Has(Tok, "LGCore::Difficulty::ThreatCap(M)") && Has(Tok, "LGCore::Difficulty::GapScale(") && Has(Tok, "PickTokenHolders(Candidates, ALGEnemy::R37Combat(), RulesFor(this))") && Has(Tok, "MayStartAttack(bBoss, bRangedSlot, Others, RulesFor(this))"), "tokens: the slots, the cap and the gap come from the difficulty");
		Check(Has(Tok, "C.Pressing = E->GetWindupElapsed();") && Has(Enemy, "if (NewState == ELGFoeState::Windup) WindupElapsed = 0.f;"), "tokens: the second blow waits on the first foe's wind-up clock");
		Check(Has(Enemy, "LGCore::Difficulty::ComboChance(") && Has(Enemy, "LGCore::Difficulty::BossFollowUp(") && Has(Enemy, "LGCore::Difficulty::HealthScale(") && Has(Enemy, "LGCore::Difficulty::DamageScale(Mode31)") && Has(Enemy, "LGCore::Difficulty::Windup(M, Duration)"), "foes: health, blows, wind-ups, second blows by the difficulty");
		Check(Has(Play, "LGCore::Difficulty::HeartwoodDrop(ULGSaveSubsystem::Difficulty(this), Heartwood, HeartwoodCarry)"), "orbs: heartwood drops by the difficulty");
		Check(Has(Chr, "LGCore::Difficulty::ParryWindow(ULGSaveSubsystem::Difficulty(this), ParryWindow)"), "Arin: the parry window by the difficulty");
		Check(Has(Save, "LGCore::Difficulty::FromName(") && Has(Save, "Settings->Difficulty = LGCore::Difficulty::ToSave(Mode);") && Has(Save, "LGCore::Difficulty::FromSave(S && S->Settings ? S->Settings->Difficulty : 0)"), "save: the mode is read and written through FromSave / ToSave");
		Check(Has(Bot, "TEXT(\"difficulty\")"), "bot: its report names the mode played");
	}

	// (foes attack freely): lg.FoeAggro 2, the unleashed foes
	{
		const std::string Src = Ue5 + "/LastGod/Source/LastGod/";
		const std::string Enemy = Read(Src + "Private/LGEnemy.cpp"), Foes = Read(Src + "Private/LGFoes.cpp"), Tok = Read(Src + "Private/LGAttackTokenSubsystem.cpp"), TokH = Read(Src + "Public/LGAttackTokenSubsystem.h"), Play = Read(Src + "Private/LGGameplay.cpp");
		Check(!D::Unleashed(0) && !D::Unleashed(1) && D::Unleashed(2), "unleashed: lg.FoeAggro 2 (1 and 0 play 1.0.40 and 1.0.39)");
		Check(Has(Enemy, "CVarFoeAggro(TEXT(\"lg.FoeAggro\"), 2,"), "unleashed: on by default in 1.0.41");
		// recoveries shorter on every mode, Godslayer the shortest; wind-ups: Story as before, Godslayer the shortest and its own floor
		Check(D::UnleashedRecover(M::Story) < 1.f && D::UnleashedRecover(M::Warrior) < D::UnleashedRecover(M::Story) && D::UnleashedRecover(M::Godslayer) < D::UnleashedRecover(M::Warrior), "unleashed: recoveries shorter, Godslayer's shortest");
		Check(D::UnleashedRecover(M::Story) < D::RecoverScale(M::Story) && D::UnleashedRecover(M::Godslayer) < D::RecoverScale(M::Godslayer), "unleashed: every recovery shorter than 1.0.40's");
		Check(Near(D::UnleashedWindup(M::Story, 0.85f, 1.f), 0.85f) && D::UnleashedWindup(M::Godslayer, 0.85f, 1.f) < D::UnleashedWindup(M::Warrior, 0.85f, 1.f) && D::UnleashedWindup(M::Warrior, 0.85f, 1.f) < 0.85f, "unleashed: Story's wind-ups as before, Godslayer's the shortest");
		for (M Mo : { M::Story, M::Warrior, M::Godslayer })
			for (float W : { 0.42f, 0.5f, 0.7f, 0.85f, 1.05f, 1.2f })
				for (float P : { 1.f, 0.9f, 0.8f, 0.65f })
				{
					const float Got = D::UnleashedWindup(Mo, W, P);
					Check(Got <= W + 1e-5f && (W <= D::UnleashedMinWindup(Mo) ? Near(Got, W) : Got >= D::UnleashedMinWindup(Mo) - 1e-5f), std::string("unleashed: a wind-up never under its floor (the tell stays readable) ") + D::Name(Mo) + " " + Num(W) + " pace " + Num(P));
				}
		Check(Near(D::UnleashedMinWindup(M::Godslayer), 0.45f) && Near(D::UnleashedMinWindup(M::Story), D::MinWindup), "unleashed: Godslayer's floor 0.45 s, the others 0.5 s");
		// combos
		Check(D::UnleashedComboChance(M::Story) > D::ComboChance(M::Story) && D::UnleashedComboChance(M::Godslayer) > D::UnleashedComboChance(M::Warrior) && D::UnleashedComboChance(M::Warrior) > D::UnleashedComboChance(M::Story), "unleashed: combos more often, most on Godslayer");
		Check(D::UnleashedComboMax(M::Story) == 1 && D::UnleashedComboMax(M::Warrior) == 2 && D::UnleashedComboMax(M::Godslayer) == 3, "unleashed: up to 1 / 2 / 3 follow-up blows");
		{
			bool bRange = true; int Hi = 0;
			for (M Mo : { M::Story, M::Warrior, M::Godslayer })
				for (int K = 0; K < 1000; ++K) { const int N = D::ComboBlows(Mo, K / 1000.0); bRange = bRange && N >= 1 && N <= D::UnleashedComboMax(Mo); if (Mo == M::Godslayer) Hi = std::max(Hi, N); }
			Check(bRange && Hi == 3 && D::ComboBlows(M::Godslayer, 0.999999) == 3 && D::ComboBlows(M::Story, 0.0) == 1 && D::ComboBlows(M::Story, 1.0) == 1, "unleashed: a combo's follow-ups stay in 1..max, every count reached");
		}
		// delayed swings, the group thinning, guards
		Check(D::DelayedSwingChance(M::Story) > 0.f && D::DelayedSwingChance(M::Godslayer) > D::DelayedSwingChance(M::Warrior) && D::DelayedSwingChance(M::Godslayer) < 0.5f && D::DelayedSwingExtra > 0.2f && D::DelayedSwingExtra < 0.5f, "unleashed: some swings held a beat (most on Godslayer, never most of them)");
		Check(Near(D::ThinningPace(6), 1.f) && Near(D::ThinningPace(4), 1.f) && D::ThinningPace(3) < 1.f && D::ThinningPace(2) < D::ThinningPace(3) && D::ThinningPace(1) < D::ThinningPace(2) && D::ThinningPace(0) == D::ThinningPace(1), "unleashed: the last foes come harder");
		Check(D::GuardChance(M::Story) <= 0.2f && D::GuardChance(M::Story) < D::GuardChance(M::Warrior) && D::GuardChance(M::Godslayer) > D::GuardChance(M::Warrior) && D::GuardChance(M::Godslayer) < 0.5f && D::GuardTakes < 0.2f, "unleashed: a guard sometimes (least on Story), never most blows");
		// the wiring
		Check(Has(Tok, "if (Unleashed()) return GetGameTime() >= BreatheUntil && Enemy->AskTurn(bRanged);") && Has(TokH, "return Enemy && (Unleashed() || Holder.Get() == Enemy || Holder2.Get() == Enemy);") && Has(TokH, "return Enemy && (Unleashed() || RangedHolder.Get() == Enemy);"), "unleashed: no slots; the practice's first prompt, a parry's breathing room and, from 1.0.50, its turn in the book (LGFoeBrain.h rule 1, lg.FoeTurns) hold a blow");
		Check(Has(Enemy, "LGCore::Difficulty::UnleashedWindup(M, Duration, Pace)") && Has(Enemy, "Duration * LGCore::Difficulty::UnleashedRecover(M) * Pace"), "unleashed: wind-ups and recoveries by the mode and the group's pace");
		Check(Has(Enemy, "if (bUnleashed && !bBoss && bHolder && !bHeldBack && Dist < 4.5f && Tokens && Hero)") && Has(Enemy, "else if (!bBoss && (!bHolder || bHeldBack) && Dist < 5.5f && Tokens)"), "unleashed: nobody circles; foes near Arin spread round him (they surround, they do not queue)");
		Check(Has(Enemy, "LGCore::Difficulty::ComboBlows(Mode, FMath::FRand())") && Has(Enemy, "LGCore::Difficulty::DelayedSwingChance(Mode)") && Has(Foes, "LGCore::Difficulty::DelayedSwingChance(M)"), "unleashed: combos and delayed swings for plain and kind attacks");
		Check(Has(Enemy, "const bool bLight = (Hit.Source == ELGSource::Sword || Hit.Source == ELGSource::Chain) && !Hit.bBreakPoise"), "unleashed: the guard turns a light sword or chain blow (the chains are Arin's weapon from the gorge on)");
		Check(Has(Enemy, "bDefended = TryDefend(Hit, Since);") && Has(Enemy, "Mode->GetStage() == ELGStage::Attack) return false;") && Has(Enemy, "bCounter = true;"), "defense: a guard or an evasion, never in the opening village fight, and a strike back after it");
		// nobody dies on his guard without his death being told
		{
			bool bLives = true, bMost = true, bWhole = true;
			for (int H = 1; H <= 520; ++H)
				for (int B = 1; B <= 400; ++B)
				{
					const float Health = static_cast<float>(H), Blow = static_cast<float>(B);
					if (Difficulty::GuardHolds(Health, Blow)) bLives = bLives && Health - Difficulty::ThroughGuard(Blow) > 0.f;
					else bWhole = bWhole && Blow >= Health; // (the blow that breaks his last guard ends him when it lands whole)
					if (Health > 40.f) bMost = bMost && Difficulty::GuardHolds(Health, Blow);
				}
			Check(bLives, "a guard that holds always leaves him alive");
			Check(bWhole, "a guard that does not hold: the blow, landing whole, is enough to end him");
			Check(bMost, "a foe with more than 40 health always has his guard");
			Check(!Difficulty::GuardHolds(1.f, 14.f) && !Difficulty::GuardHolds(3.f, 28.f) && Difficulty::GuardHolds(2.f, 14.f) && Difficulty::ThroughGuard(14.f) == 1.f && Difficulty::ThroughGuard(4.f) == 0.f && Difficulty::ThroughGuard(5.f) == 1.f, "the guard's share is rounded as before");
			const size_t Holds = Enemy.find("if (Def == D::EDefense::Guard && !D::GuardHolds(Health->GetHealth(), Hit.Damage)) { NoteReject(TEXT(\"last_guard\")); return false; }");
			const size_t Takes = Enemy.find("Health->ApplyDamage(D::ThroughGuard(Hit.Damage));");
			Check(Holds != std::string::npos && Takes != std::string::npos && Holds < Takes, "wiring: asked before the guard goes up, and the guard takes what the rule says");
			Check(Enemy.find("Hit.Damage * D::GuardTakes") == std::string::npos, "wiring: no other share is taken through the guard");
		}
		// defense (a foe that only stands and takes every hit reads as weak)
		{
			using E = Difficulty::EDefense; using Ro = Difficulty::ERole;
			Check(Difficulty::ComboBreakAfter(M::Story) == 3 && Difficulty::ComboBreakAfter(M::Warrior) == 3 && Difficulty::ComboBreakAfter(M::Godslayer) == 2, "defense: a long string is met after 3 blows (2 on Godslayer)");
			Check(Difficulty::ComboBreakChance(M::Story) >= 0.5f && Difficulty::ComboBreakChance(M::Godslayer) > Difficulty::ComboBreakChance(M::Warrior) && Difficulty::ComboBreakChance(M::Warrior) > Difficulty::ComboBreakChance(M::Story) && Difficulty::ComboBreakChance(M::Godslayer) < 1.f, "defense: met most of the time, most on Godslayer, never always");
			Check(Difficulty::BossBreakAfter(M::Godslayer) < Difficulty::BossBreakAfter(M::Warrior) && Difficulty::BossBreakAfter(M::Warrior) < Difficulty::BossBreakAfter(M::Story) && Difficulty::BossArmour > 1.f, "defense: a boss answers a long string sooner on the harder modes, armoured a while");
			bool bAll = true; std::map<int, int> Seen;
			for (Ro R : { Ro::Fodder, Ro::Skirmisher, Ro::Brute, Ro::Ranged, Ro::Elite })
				for (int K = 0; K < 100; ++K) { const E D = Difficulty::PickDefense(R, K / 100.0); bAll = bAll && D != E::None; ++Seen[static_cast<int>(R) * 10 + static_cast<int>(D)]; }
			Check(bAll, "defense: every role always has an answer");
			Check(Seen[0 * 10 + static_cast<int>(E::Guard)] > 0 && Seen[0 * 10 + static_cast<int>(E::BackStep)] > 0 && Seen[0 * 10 + static_cast<int>(E::SideStep)] > 0, "defense: fodder guards, steps back or steps aside");
			Check(Seen[1 * 10 + static_cast<int>(E::Roll)] > 0 && Seen[1 * 10 + static_cast<int>(E::SideStep)] > 0, "defense: a skirmisher rolls and sidesteps");
			Check(Seen[2 * 10 + static_cast<int>(E::Guard)] >= 70, "defense: a brute mostly guards");
			Check(Seen[3 * 10 + static_cast<int>(E::Guard)] == 0 && Seen[3 * 10 + static_cast<int>(E::BackStep)] > 0, "defense: the ranged never guard, they back off");
			Check(Difficulty::EvadeSpeed(E::Roll) > Difficulty::EvadeSpeed(E::BackStep) && Difficulty::EvadeSpeed(E::Guard) == 0.f && Difficulty::EvadeSeconds > 0.2f && Difficulty::EvadeSeconds < 0.5f, "defense: evasions move the body briefly; a guard stands");
			Check(Difficulty::UnleashedSpeed(M::Story) > 1.f && Difficulty::UnleashedSpeed(M::Godslayer) > Difficulty::UnleashedSpeed(M::Warrior), "speed: foes move faster than in 1.0.40, most on Godslayer");
			// (p95 621 cm/s on the phone): the boosted run never passes MaxChaseMps (the speed gate's 560)
			// and stays under Arin's 5.9 m/s jog; slower runs keep their whole boost
			for (M Mo : { M::Story, M::Warrior, M::Godslayer })
			{
				Check(Difficulty::ChaseMps(5.4f, Mo, true) <= Difficulty::MaxChaseMps && Difficulty::MaxChaseMps * 100.f <= 560.f && Difficulty::MaxChaseMps < 5.9f, "chase: a charge is held under the gate and Arin's jog");
				Check(std::fabs(Difficulty::ChaseMps(3.1f, Mo, true) - 3.1f * Difficulty::UnleashedSpeed(Mo)) < 1e-4f && Difficulty::ChaseMps(2.4f, Mo, false) == 2.4f, "chase: slower runs keep the boost, no boost without Unleashed");
			}
			Check(Has(Read(Ue5 + "/LastGod/Source/LastGod/Private/LGEnemy.cpp"), "LGCore::Difficulty::ChaseMps(bBoss ? 2.4f"), "chase: ALGEnemy runs at ChaseMps");
			Check(Has(Enemy, "if (State != ELGFoeState::Chase && State != ELGFoeState::Idle && State != ELGFoeState::Recover && State != ELGFoeState::Stagger && !bEarlyWindup)") && Has(Enemy, "WindupElapsed < 0.6f * (WindupElapsed + FMath::Max(0.f, Timer))") && Has(Enemy, "if (OpenLeft > 0.f || BrokenLeft > 0.f || PoiseState.IsBroken())"), "defense: never what the player earned (thrown, down, held, open, poise broken) nor a foe in its strike or late wind-up");
			Check(Difficulty::GuardFresh < Difficulty::ComboGap && Difficulty::EliteArmour >= 2.f, "defense: every blow of a string is either fresh enough to guard or close enough to count toward a break; an elite reeled once is armoured a while");
			Check(Has(Enemy, "if (Def == D::EDefense::Guard && (!bLight || Off > 75.f))"), "defense: a heavy blow breaks a guard; a guard faces the blow");
			Check(Has(Enemy, "if (EvadeLeft > 0.f) return true;") && Has(Enemy, "if (EvadeLeft > 0.f) return;"), "defense: blows pass through a roll or a step, which carries the body");
			Check(Has(Read(Src + "Private/LGComboComponent.cpp"), "if (Enemy->WasDefended()) { Record(Move, Hit, 0.f); return; }"), "defense: a met blow has no contact effects");
			Check(Has(Read(Ue5 + "/LastGod/Content/Data/AnimMapExtra.csv"), "Foe_Block,/Game/Characters/Anims/Retargeted/UAL2_Standard_Armature_Sword_Block.") && Has(Read(Ue5 + "/LastGod/Content/Data/AnimMapExtra.csv"), "Foe_Dodge,/Game/Characters/Anims/V10/V10_Clips_Anim_Armature_dodge_roll."), "defense: the guard pose and the roll have clips");
		}
		Check(Has(Enemy, "const bool bFarPunish = bCounter || (Tokens && Tokens->IsOpening());") && Has(Enemy, "(bFarPunish ? Dist <= LGCore::Difficulty::PunishReach : bWhiff && Dist <= 2.15f)") && Has(Play, "Tokens->NoteOpening(LGCore::Difficulty::OpeningAfterHeal)"), "unleashed: a heal or a guarded blow is punished from up to 4.1 m with a lunge, a whiffed swing from striking reach");
		Check(Has(Foes, "A->ReceiveEnemyHit(this, 16.f, Unleashed()); A->ApplySlow(1.4f);") && Has(Foes, "A->ReceiveEnemyHit(this, 16.f, Unleashed());") && Has(Enemy, "KindAttack == TEXT(\"grab\") || KindAttack == TEXT(\"bash\") ||"), "unleashed: the brutes' grab and bash break a guard, with the heavy tell");
		Check(Has(Enemy, "LGAudio::Event(this, bBig ? TEXT(\"foe.tell_heavy\") : TEXT(\"foe.tell\")"), "unleashed: every wind-up still has its tell");
		for (const std::string* F : { &Enemy, &Foes, &Tok })
			Check(!Has(*F, "souls-like"), "no other game named in the source");
	}

	std::printf("difficulty: %d checks, %d failed\n", Checks, Failures);
	return Failures ? 1 : 0;
}
