// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The rules of the game's core, checked without the engine: the tables of moves, the paths of the blades, spin angles,
// combos, jumps and whole combo strings. Many are compared with recorded files (Tests/golden), written once from the
// game's first prototype. Build and run: python3 try.py Core
#include "LGCore/LGAirCore.h"
#include "LGCore/LGAudioPick.h"
#include "LGCore/LGReviewRule.h"
#include "LGCore/LGUpdateRule.h"
#include "LGCore/LGTier.h"
#include "LGCore/LGPoise.h"
#include "LGCore/LGComboCore.h"
#include "LGCore/LGMovePath.h"
#include "LGCore/LGMoveTable.h"
#include "LGCore/LGRules.h"
#include "LGCore/LGPhone.h"
#include "LGCore/LGTokenCore.h"
#include "LGCore/LGPuzzleCore.h"
#include "LGCore/LGDamageCurve.h"
#include "LGCore/LGBook.h"
#include "LGCore/LGGraphics.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <regex>
#include <set>
#include <sstream>

// the father's sword moves were removed from the data (moves-v07-spec.md section 1); golden rows for them are skipped
static bool GoneV07(const std::string& Id)
{
	static const std::set<std::string> Gone = { "a", "b", "c", "heavy", "UDs", "As1", "As2", "SFs" };
	return Gone.count(Id) > 0;
}
#include <string>
#include <vector>

using namespace LGCore;

namespace
{
	int Checks = 0, Failures = 0;
	std::string Group;

	void Check(bool bOk, const std::string& What)
	{
		++Checks;
		if (bOk) return;
		if (++Failures <= 40) std::printf("  FAIL [%s] %s\n", Group.c_str(), What.c_str());
	}

	bool Near(double A, double B, double Tol = 2e-6) { return std::fabs(A - B) <= Tol * (1 + std::fabs(B)); }

	std::string ReadFile(const std::string& Path)
	{
		std::ifstream In(Path, std::ios::binary);
		std::stringstream S;
		S << In.rdbuf();
		return S.str();
	}

	std::vector<std::vector<std::string>> ReadLines(const std::string& Path)
	{
		std::vector<std::vector<std::string>> Out;
		std::ifstream In(Path);
		std::string Line;
		while (std::getline(In, Line))
		{
			std::istringstream S(Line);
			std::vector<std::string> W;
			std::string X;
			while (S >> X) W.push_back(X);
			if (!W.empty()) Out.push_back(W);
		}
		return Out;
	}

	double D(const std::string& S) { return S == "nan" ? NAN : std::strtod(S.c_str(), nullptr); }

	// ---- a save file read without the engine ----
	// What UGameplayStatics::SaveGameToSlot writes after the file header: the save class's path, one byte, then one tag
	// per property that differs from the class default (name, type with its inner types, size, a flags byte, the value),
	// then "None". The engine loads such a file by matching each tag's name and type against the class as it is now:
	// a property the class no longer has, or has with another type, loses its value; one the file lacks keeps its default.
	struct SaveTag
	{
		std::string Type;   // "IntProperty", "ArrayProperty<StrProperty>", "MapProperty<NameProperty,IntProperty>", ...
		std::string Value;  // the raw bytes
		bool bTrue = false; // a bool's value lives in the flags byte
	};
	struct SaveFile
	{
		bool bOk = false;
		std::vector<std::pair<std::string, SaveTag>> Tags; // in file order, names as written
		const SaveTag* Find(std::string Name) const
		{
			// (names are case-insensitive in the engine: a save says "checkpoint")
			std::transform(Name.begin(), Name.end(), Name.begin(), [](unsigned char C) { return static_cast<char>(std::tolower(C)); });
			for (const auto& T : Tags)
			{
				std::string N = T.first;
				std::transform(N.begin(), N.end(), N.begin(), [](unsigned char C) { return static_cast<char>(std::tolower(C)); });
				if (N == Name) return &T.second;
			}
			return nullptr;
		}
	};
	struct SaveReader
	{
		const std::string& D;
		size_t P = 0;
		bool bBad = false;
		int I32()
		{
			if (P + 4 > D.size()) { bBad = true; return 0; }
			int V;
			std::memcpy(&V, D.data() + P, 4);
			P += 4;
			return V;
		}
		std::string Str()
		{
			const int N = I32();
			if (N <= 0 || P + static_cast<size_t>(N) > D.size()) { bBad = bBad || N != 0; return std::string(); }
			std::string S = D.substr(P, static_cast<size_t>(N) - 1);
			P += static_cast<size_t>(N);
			return S;
		}
		std::string TypeName()
		{
			std::string T = Str();
			const int N = I32();
			if (N < 0 || N > 4) { bBad = true; return T; }
			std::string Inner;
			for (int I = 0; I < N && !bBad; ++I)
			{
				const std::string One = TypeName();
				// (a struct's own parameter is the package it comes from)
				if (One.rfind("/Script/", 0) != 0) Inner += (Inner.empty() ? "" : ",") + One;
			}
			return Inner.empty() ? T : T + "<" + Inner + ">";
		}
	};
	SaveFile ReadSave(const std::string& Bytes)
	{
		SaveFile F;
		const std::string Class = std::string("/Script/LastGod.LGSaveGame") + '\0';
		const size_t At = Bytes.find(Class);
		if (Bytes.compare(0, 4, "GVAS") != 0 || At == std::string::npos) return F;
		SaveReader R{ Bytes, At + Class.size() + 1 };
		for (int Guard = 0; Guard < 64 && !R.bBad; ++Guard)
		{
			const std::string Name = R.Str();
			if (Name == "None") { F.bOk = true; break; }
			SaveTag T;
			T.Type = R.TypeName();
			const int Size = R.I32();
			if (R.bBad || Size < 0 || R.P + 1 + static_cast<size_t>(Size) > Bytes.size()) break;
			const unsigned char Flags = static_cast<unsigned char>(Bytes[R.P++]);
			T.bTrue = (Flags & 0x10) != 0;
			T.Value = Bytes.substr(R.P, static_cast<size_t>(Size));
			R.P += static_cast<size_t>(Size);
			F.Tags.push_back({ Name, T });
		}
		return F;
	}
	int IntOf(const SaveTag* T, int Default = 0)
	{
		if (!T || T->Value.size() != 4) return Default;
		int V;
		std::memcpy(&V, T->Value.data(), 4);
		return V;
	}
	std::vector<int> IntsOf(const SaveTag* T)
	{
		std::vector<int> Out;
		if (!T) return Out;
		SaveReader R{ T->Value };
		const int N = R.I32();
		for (int I = 0; I < N && !R.bBad; ++I) Out.push_back(R.I32());
		return Out;
	}
	std::vector<std::string> StrsOf(const SaveTag* T)
	{
		std::vector<std::string> Out;
		if (!T) return Out;
		SaveReader R{ T->Value };
		const int N = R.I32();
		for (int I = 0; I < N && !R.bBad; ++I) Out.push_back(R.Str());
		return Out;
	}
	std::map<std::string, int> MapOf(const SaveTag* T)
	{
		std::map<std::string, int> Out;
		if (!T) return Out;
		SaveReader R{ T->Value };
		R.I32(); // keys to remove: none in a save
		const int N = R.I32();
		for (int I = 0; I < N && !R.bBad; ++I)
		{
			std::string K = R.Str();
			std::transform(K.begin(), K.end(), K.begin(), [](unsigned char C) { return static_cast<char>(std::tolower(C)); });
			Out[K] = R.I32();
		}
		return Out;
	}
	std::string Joined(std::vector<std::string> List)
	{
		std::sort(List.begin(), List.end());
		std::string Out;
		for (const std::string& S : List) Out += (Out.empty() ? "" : ",") + S;
		return Out.empty() ? "-" : Out;
	}
	std::string Three(const std::vector<int>& V)
	{
		return std::to_string(V.size() > 0 ? V[0] : 0) + "," + std::to_string(V.size() > 1 ? V[1] : 0) + "," + std::to_string(V.size() > 2 ? V[2] : 0);
	}
	// "UPROPERTY() int32 Chapter = 1;" lines of one class in a header: name -> the type a save tag carries for it
	std::map<std::string, std::string> SaveClassProps(const std::string& Header, const std::string& ClassName)
	{
		static const std::map<std::string, std::string> TagOf = {
			{ "int32", "IntProperty" }, { "float", "FloatProperty" }, { "bool", "BoolProperty" }, { "FString", "StrProperty" }, { "FDateTime", "StructProperty<DateTime>" },
			{ "TArray<int32>", "ArrayProperty<IntProperty>" }, { "TArray<FString>", "ArrayProperty<StrProperty>" }, { "TMap<FName, int32>", "MapProperty<NameProperty,IntProperty>" } };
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
			const size_t Eq = Decl.find('=');
			if (Eq != std::string::npos) Decl = Decl.substr(0, Eq);
			while (!Decl.empty() && Decl.back() == ' ') Decl.pop_back();
			const size_t Sp = Decl.rfind(' ');
			if (Sp == std::string::npos) continue;
			std::string Type = Decl.substr(0, Sp), Name = Decl.substr(Sp + 1);
			while (!Type.empty() && Type.front() == ' ') Type.erase(0, 1);
			std::transform(Name.begin(), Name.end(), Name.begin(), [](unsigned char C) { return static_cast<char>(std::tolower(C)); });
			const auto It = TagOf.find(Type);
			Out[Name] = It == TagOf.end() ? "?" + Type : It->second;
		}
		return Out;
	}

	std::string PressText(const PressResult& R)
	{
		switch (R.Action)
		{
		case EPressAction::Wait: return "wait";
		case EPressAction::Queue: return "queue:" + R.Id;
		case EPressAction::Chain: return "chain:" + R.Id;
		case EPressAction::Root: return R.Id.empty() ? "root" : "root:" + R.Id;
		}
		return "?";
	}
}

int main(int Argc, char** Argv)
{
	const std::string Root = Argc > 1 ? Argv[1] : ".";
	const std::string Data = Root + "/LastGod/Content/Data/", Golden = Root + "/Tests/golden/";

	// ---- 1. frame-data parsing ----
	Group = "parse";
	MoveTable Table;
	std::string Err;
	Check(Table.LoadMovesetCsv(ReadFile(Data + "Moveset.csv"), &Err), "Moveset.csv loads: " + Err);
	Check(Table.LoadRootsCsv(ReadFile(Data + "Roots.csv"), &Err), "Roots.csv loads: " + Err);
	// the 8 sword moves are gone, 10 new ones (moves-v07-spec.md): 23 v0.10 - 4 sword + Undertow + 10 = 30
	Check(Table.Num() == 30, "30 moves (v0.10 chains, Undertow, the 10 v0.7 moves; no sword), got " + std::to_string(Table.Num()));
	Check(!Table.Find("heavy") && !Table.Find("As1") && Table.Find("AJ") && Table.Find("PB") && Table.Find("EP"), "v0.7 rows: no sword, AJ / PB / EP present");
	if (const MoveSpec* L1 = Table.Find("L1"))
	{
		Check(L1->Name == "Kindling Lash" && L1->Startup == 0.16 && L1->Active == 0.14 && L1->Recovery == 0.3, "L1 frame data");
		Check(L1->NextL == "L2" && L1->NextH == "H1" && L1->HoldL == "CY" && L1->HoldH.empty(), "L1 follow-ups");
		Check(L1->Heads.size() == 1 && L1->Heads[0].Kind == EPathKind::Arc && L1->Heads[0].Reach == 7 && L1->Heads[0].From == -85, "L1 head");
		Check(L1->Line == "The right brand whips wide from Arin's right to his left.", "L1 line text (quotes, apostrophes)");
	}
	else Check(false, "L1 present");
	if (const MoveSpec* H3 = Table.Find("H3"))
		Check(H3->Area.Valid() && H3->Area.At == 0.6 && H3->Area.Radius == 3.5 && H3->Area.Stagger == EStagger::Knockdown, "H3 shockwave");
	if (const MoveSpec* SF = Table.Find("SF"))
		Check(SF->Area.At == AreaSpec::AtLand && SF->Plunge == 24 && SF->bAir && SF->bCrack, "SF plunge and landing shockwave");
	if (const MoveSpec* RP = Table.Find("RP"))
		Check(RP->SpinCurve.size() == 28 && Near(RP->SpinCurve.back().second, 358.65), "RP captured yaw curve (" + std::to_string(RP->SpinCurve.size()) + " keys)");
	if (const MoveSpec* CY = Table.Find("CY"))
		Check(CY->bLoop && CY->Drain == 28 && CY->SpinRate == 2.2 && CY->CancelDodge == 0, "CY loop data");
	if (const MoveSpec* H2 = Table.Find("H2")) Check(H2->NextL == "DR", "v0.7: H H L branches into Searing Drag");
	if (const MoveSpec* A2 = Table.Find("A2")) Check(A2->NextH == "AK", "v0.7: air L L H is Ember Spike");
	Check(Table.RootMove(EButton::Light, EWeapon::Tethers, true) == "A1" && Table.RootMove(EButton::Heavy, EWeapon::Tethers, false) == "H1", "roots");
	for (const MoveSpec& M : Table.All())
	{
		Check(Near(M.Total, M.Startup + M.Active + M.Recovery, 1e-9), M.Id + " total = startup + active + recovery");
		for (const std::string* N : { &M.NextL, &M.NextH, &M.HoldL, &M.HoldH })
			Check(N->empty() || Table.Find(*N), M.Id + " follow-up " + *N + " exists");
	}
	// quoting corner cases of the CSV reader
	const auto Rows = ParseCsv("a,\"b,c\",\"say \"\"hi\"\"\"\r\n\"multi\nline\",x,\n");
	Check(Rows.size() == 2 && Rows[0][1] == "b,c" && Rows[0][2] == "say \"hi\"" && Rows[1][0] == "multi\nline" && Rows[1].size() == 3 && Rows[1][2].empty(), "CSV quoting");
	// a DataTable row read by reflection arrives as text fields with UE's spellings (True/False, 0.160000)
	FieldMap F{ {"Name", "X1"}, {"Startup", "0.160000"}, {"Air", "True"}, {"Loop", "false"}, {"HeadCount", "1"}, {"H0Kind", "Thrust"}, {"H0Reach", "12.000000"}, {"NextL", "None"} };
	const MoveSpec X = MoveSpecFromFields(F, &Err);
	Check(X.Startup == 0.16 && X.bAir && !X.bLoop && X.Heads[0].Reach == 12 && X.NextL.empty(), "fields from a reflected DataTable row");

	Tuning K;
	std::vector<std::string> Changed;
	const int Matched = LoadTuningCsv(ReadFile(Data + "Tuning.csv"), K, &Changed);
	Check(Matched == 79, "every compiled tuning key is in Tuning.csv (matched " + std::to_string(Matched) + " of 79)");
	std::string Drift;
	for (const auto& C : Changed) Drift += C + " ";
	Check(Changed.empty(), "compiled tuning defaults equal Tuning.csv (drifted: " + Drift + ")");

	// ---- 2. blade-head paths, spin and sweep passes vs headAt / spinDeg / passOf ----
	Group = "paths";
	std::map<std::string, MoveState> States;
	int Samples = 0;
	for (const auto& W : ReadLines(Golden + "paths.txt"))
	{
		if (W[0] == "S")
		{
			MoveState S;
			if (!std::isnan(D(W[2]))) { S.bReleased = true; S.ReleasedAt = D(W[2]); S.Turn0 = D(W[3]); S.EndTurn = D(W[4]); }
			if (!std::isnan(D(W[5]))) { S.bLanded = true; S.LandT = D(W[5]); }
			States[W[1]] = S;
			continue;
		}
		const MoveSpec* M = Table.Find(W[1]);
		if (!M && GoneV07(W[1])) continue;
		if (!M) { Check(false, "move " + W[1]); continue; }
		const MoveState& S = States[W[1]];
		const double T = D(W[2]);
		Check(Near(SpinDeg(*M, T, &S), D(W[3]), 1e-5), W[1] + " spin at " + W[2]);
		for (size_t I = 0; I < M->Heads.size(); ++I)
		{
			const size_t B = 4 + I * 4;
			Vec3 H;
			const bool bOut = HeadAt(*M, static_cast<int>(I), T, &S, H);
			const bool bWant = W[B] != "-";
			Check(bOut == bWant, W[1] + " head " + std::to_string(I) + " presence at " + W[2]);
			if (!bOut || !bWant) continue;
			++Samples;
			Check(Near(H.X, D(W[B])) && Near(H.Y, D(W[B + 1])) && Near(H.Z, D(W[B + 2])), W[1] + " head " + std::to_string(I) + " at " + W[2] + ": " + std::to_string(H.X) + "," + std::to_string(H.Y) + "," + std::to_string(H.Z) + " vs " + W[B] + "," + W[B + 1] + "," + W[B + 2]);
			Check(PassOf(*M, static_cast<int>(I), T, &S) == std::atoi(W[B + 3].c_str()), W[1] + " pass at " + W[2]);
		}
	}
	Check(Samples > 1500, "path samples compared (v0.7: no sword rows): " + std::to_string(Samples));
	// the port's one deliberate difference: Starfall's brands stay overhead (finite, at reach) until touchdown
	if (const MoveSpec* SF = Table.Find("SF"))
	{
		MoveState Falling;
		Vec3 H;
		Check(HeadAt(*SF, 0, 0.5, &Falling, H) && std::isfinite(H.X + H.Y + H.Z) && H.Y > 1.0, "Starfall head finite while falling (JS: NaN)");
		Check(std::hypot(H.X, H.Z) < SF->Heads[0].Reach + 0.01, "Starfall head within its reach while falling");
	}

	// ---- 3. combo rules on a time grid vs resolvePress / holdConversion / canCancel ----
	Group = "rules";
	int RuleRows = 0;
	for (const auto& W : ReadLines(Golden + "rules.txt"))
	{
		const MoveSpec* M = Table.Find(W[1]);
		if (!M && GoneV07(W[1])) continue;
		if (!M) { Check(false, "move " + W[1]); continue; }
		const double T = D(W[2]);
		if (W[1] == "H2" || W[1] == "A2") continue; // H2's L and A2's H branch now (DR, AK)
		++RuleRows;
		const EWeapon Wp = M->Weapon;
		Check(PressText(ResolvePress(*M, T, EButton::Light, Table, Wp, M->bAir)) == W[3], W[1] + " L at " + W[2] + " -> " + PressText(ResolvePress(*M, T, EButton::Light, Table, Wp, M->bAir)) + " vs " + W[3]);
		Check(PressText(ResolvePress(*M, T, EButton::Heavy, Table, Wp, M->bAir)) == W[4], W[1] + " H at " + W[2] + " -> " + PressText(ResolvePress(*M, T, EButton::Heavy, Table, Wp, M->bAir)) + " vs " + W[4]);
		// a held H converts only past Combo.holdH (0.32 s) and while the heavy still winds up, so
		// the recorded H column (0.25 s held, any time) is checked against that rule instead
		const std::string H1 = HoldConversion(*M, T, 0.3, -1, K), H2 = HoldConversion(*M, T, -1, K.HoldH + 0.01, K), H3 = HoldConversion(*M, T, 0.1, 0.1, K);
		const std::string WantH2 = W[6] != "-" && T < M->Startup + 0.03 ? W[6] : "-";
		Check((H1.empty() ? "-" : H1) == W[5] && (H2.empty() ? "-" : H2) == WantH2 && (H3.empty() ? "-" : H3) == W[7], W[1] + " holds at " + W[2]);
		Check(CanCancel(*M, T, ECancel::Dodge) == (W[8] == "1") && CanCancel(*M, T, ECancel::Jump) == (W[9] == "1") && CanCancel(*M, T, ECancel::Block) == (W[10] == "1"), W[1] + " cancels at " + W[2]);
	}
	Check(RuleRows > 800, "rule rows compared (v0.7: no sword, H2 and A2 branch): " + std::to_string(RuleRows));

	// ---- 4. jump physics vs stepAir ----
	Group = "air";
	std::map<std::string, std::vector<double>> AirCfg;
	std::map<std::string, std::vector<std::vector<double>>> Trace;
	for (const auto& W : ReadLines(Golden + "air.txt"))
	{
		if (W[0] == "A") AirCfg[W[1]] = { D(W[2]), D(W[3]), D(W[4]), D(W[5]), D(W[6]), D(W[7]), D(W[8]) };
		else Trace[W[1]].push_back({ D(W[3]), D(W[4]), D(W[5]) });
	}
	for (const auto& [Name, C] : AirCfg)
	{
		const double Dt = C[0], HoldFor = C[1], DoubleAt = C[2];
		AirBody B;
		Jump(B, K);
		double T = 0;
		Landing L;
		const auto& Want = Trace[Name];
		for (size_t N = 0; N < Want.size(); ++N)
		{
			if (DoubleAt >= 0 && std::fabs(T - DoubleAt) < Dt / 2 && CanDoubleJump(B, K)) DoubleJump(B, K);
			AirInput In;
			In.bHeld = T < HoldFor;
			L = StepAir(B, Dt, 0, In, K);
			T += Dt;
			Check(Near(B.Y, Want[N][1], 1e-5) && Near(B.Vy, Want[N][2], 1e-5), Name + " step " + std::to_string(N));
		}
		Check(Near(B.PeakY, C[3], 1e-5), Name + " apex " + std::to_string(B.PeakY) + " vs " + std::to_string(C[3]));
		Check(L.bLanded && Near(L.Fall, C[4], 1e-5) && L.bHard == (C[6] == 1), Name + " landing");
	}
	Check(Near(ApexOf(K.JumpSpeed, K.GravityRise), 1.6, 0.01), "tap apex 1.6 m");
	Check(AirCfg.count("held60") && AirCfg["held60"][3] > 2.1 && AirCfg["held60"][3] < 2.2, "held apex ~2.16 m");

	// ---- 5. whole combo strings ----
	Group = "combos";
	struct Scenario { std::string Weapon; double Duration = 4; std::vector<std::tuple<double, std::string, std::string>> Events; std::vector<std::pair<double, bool>> Ground; std::vector<std::pair<double, std::string>> Log; };
	std::map<std::string, Scenario> Scen;
	std::vector<std::string> Order;
	for (const auto& W : ReadLines(Golden + "combos.txt"))
	{
		if (W[0] == "C") { Scen[W[1]].Weapon = W[2]; Scen[W[1]].Duration = D(W[3]); Order.push_back(W[1]); }
		else if (W[0] == "E") Scen[W[1]].Events.emplace_back(D(W[2]), W[3], W[4]);
		else if (W[0] == "G") Scen[W[1]].Ground.emplace_back(D(W[2]), W[3] == "1");
		else if (W[0] == "L") Scen[W[1]].Log.emplace_back(D(W[2]), W[3]);
	}
	const double Dt = 1.0 / 60;
	for (const std::string& Name : Order)
	{
		const Scenario& S = Scen[Name];
		if (S.Weapon == "Sword") continue; // no sword moves
		ComboMachine Mach;
		Mach.Init(&Table, K);
		Mach.Weapon = S.Weapon == "Sword" ? EWeapon::Sword : EWeapon::Tethers;
		std::vector<std::pair<double, std::string>> Log;
		std::string LastKey;
		double LastStart = -1;
		auto Note = [&]()
		{
			const MoveSpec* M = Mach.CurrentMove();
			if (M && (M->Id != LastKey || Mach.GetActive().Started != LastStart)) Log.emplace_back(Mach.Now(), M->Id);
			if (!M && !LastKey.empty()) Log.emplace_back(Mach.Now(), "-");
			LastKey = M ? M->Id : std::string();
			LastStart = M ? Mach.GetActive().Started : -1;
		};
		auto Events = S.Events;
		std::stable_sort(Events.begin(), Events.end(), [](const auto& A, const auto& B) { return std::get<0>(A) < std::get<0>(B); });
		size_t Next = 0;
		for (int N = 0; N * Dt < S.Duration; ++N)
		{
			const double Now = N * Dt;
			while (Next < Events.size() && std::get<0>(Events[Next]) <= Now + 1e-9)
			{
				const auto& [T, Kind, Button] = Events[Next++];
				if (Button == "jump") continue;
				const EButton Bt = Button == "L" ? EButton::Light : EButton::Heavy;
				if (Kind == "press") Mach.Press(Bt); else Mach.Release(Bt);
				Note();
			}
			// leaving the ground happens before the buffer is served (the take-off fires first);
			// touching down happens after the move advanced (verticalStep runs last)
			const double After = Mach.Now() + Dt;
			for (const auto& [T, G] : S.Ground) if (!G && std::fabs(T - After) < 1e-5) Mach.bGrounded = false;
			Mach.Tick(Dt);
			for (const auto& [T, G] : S.Ground) if (G && std::fabs(T - Mach.Now()) < 1e-5) { Mach.bGrounded = true; Mach.NotifyLanded(); }
			Note();
		}
		std::string Got, Want;
		for (const auto& [T, K2] : Log) Got += K2 + "@" + std::to_string(T).substr(0, 5) + " ";
		for (const auto& [T, K2] : S.Log) Want += K2 + "@" + std::to_string(T).substr(0, 5) + " ";
		bool bSame = Log.size() == S.Log.size();
		for (size_t I = 0; bSame && I < Log.size(); ++I) bSame = Log[I].second == S.Log[I].second && std::fabs(Log[I].first - S.Log[I].first) < 1e-5;
		Check(bSame, Name + ":\n      C++ " + Got + "\n      JS  " + Want);
		std::printf("  %-18s %s\n", Name.c_str(), Got.c_str());
	}

	// the blades' LIGHT chain on spam. A thumb
	// tapping 2-60 times a second walks the whole string, L1 to L5, and starts it again; none stalls on one move
	for (const double Every : { 1.0 / 60, 0.125, 0.25, 0.5 })
	{
		ComboMachine Mach;
		Mach.Init(&Table, K);
		Mach.Weapon = EWeapon::Tethers;
		std::vector<std::string> Seq;
		std::string Last;
		double LastStart = -1, NextTap = 0;
		for (int N = 0; N * Dt < 6.0; ++N)
		{
			if (N * Dt >= NextTap - 1e-9) { Mach.Press(EButton::Light); Mach.Release(EButton::Light); NextTap += Every; }
			Mach.Tick(Dt);
			const MoveSpec* M = Mach.CurrentMove();
			if (M && (M->Id != Last || Mach.GetActive().Started != LastStart)) Seq.push_back(M->Id);
			Last = M ? M->Id : std::string();
			LastStart = M ? Mach.GetActive().Started : -1;
		}
		std::string Got;
		for (const std::string& Id : Seq) Got += Id + " ";
		Check(Seq.size() >= 6 && Seq[0] == "L1" && Seq[1] == "L2" && Seq[2] == "L3" && Seq[3] == "L4" && Seq[4] == "L5" && Seq[5] == "L1", "1.0.49: blades, LIGHT every " + std::to_string(Every).substr(0, 5) + " s walks L1-L5 and starts again: " + Got);
	}

	// ---- 6. input helpers and the attack token ----
	Group = "helpers";
	InputBuffer Buf(0.25);
	Buf.Push(EButton::Light, 0);
	Buf.Push(EButton::Jump, 0.1);
	Check(Buf.Find(0.2, true) && Buf.Find(0.2, true)->Button == EButton::Light, "buffer keeps a press 0.25 s");
	Check(!Buf.Find(0.26, true) && Buf.Find(0.3, false, true), "buffer drops it after, jump kept separately");
	DoubleTap Tap(0.25);
	Check(!Tap.Press(1, 0) && Tap.Press(1, 0.2) && !Tap.Press(1, 0.3) && !Tap.Press(2, 0.31), "double tap within 0.25 s");
	ComboCounter Counter(2);
	Counter.Hit(0); Counter.Hit(1); Counter.Hit(2.5);
	Check(Counter.Count == 3 && Counter.Update(4.6) == 0 && Counter.Best == 3, "combo counter window 2 s");
	std::vector<TokenCandidate> Foes{ {1, false, EFoeState::Chase, 1.0, 3.0}, {2, false, EFoeState::Chase, 2.0, 3.5}, {3, true, EFoeState::Chase, 9, 1}, {4, false, EFoeState::Stagger, 9, 1} };
	Check(PickTokenHolder(Foes) == 2, "token to the longest-waiting chaser, bosses and reeling foes skipped");
	Foes[0].State = EFoeState::Windup;
	Check(PickTokenHolder(Foes) == 0, "no token while someone winds up");

	// ---- 7. the save's, the title menu's and the phone build's rules ----
	Group = "save rules";
	// the furthest chapter reached: a 1.0.4 save has none (1), and a replay of Chapter I must not lose Chapters II-III
	Check(ReachedOnLoad(1, 3) == 3 && ReachedOnLoad(1, 1) == 1 && ReachedOnLoad(3, 1) == 3 && ReachedOnLoad(0, 0) == 1 && ReachedOnLoad(9, 2) == 9 && ReachedOnLoad(12, 2) == 10, "reached on load: the save's own chapter at least, 1..10");
	Check(ReachedAfter(1, 3, 1) == 3, "a 1.0.4 Chapter III save replaying Chapter I still has reached 3");
	Check(ReachedAfter(3, 1, 1) == 3 && ReachedAfter(1, 1, 2) == 2 && ReachedAfter(2, 2, 3) == 3 && ReachedAfter(1, 1, 1) == 1, "reached only grows");
	{
		// Chapter Select from the end back to the start, then on again: chapter follows the play, reached does not drop
		int Reached = ReachedOnLoad(1, 3), Chapter = 3;
		for (int Next : { 1, 1, 2, 1, 3 })
		{
			Reached = ReachedAfter(Reached, Chapter, Next);
			Chapter = Next;
			Check(Reached == 3, "reached stays 3 through a replay of chapter " + std::to_string(Next));
		}
	}
	// the lock list: only a save a checkpoint has written carries one
	Check(!CarriesLockList(0, 0, 0), "New Game's empty save carries no lock list (the starting locks stand)");
	Check(CarriesLockList(4, 0, 0) && CarriesLockList(0, 1, 0) && CarriesLockList(0, 0, 5) && CarriesLockList(1, 3, 250), "a written save carries its lock list, an empty one too once an upgrade is owned");
	Check(MaxHealthWith(0) == 100.f && MaxHealthWith(1) == 125.f && MaxHealthWith(3) == 175.f && MaxHealthWith(-2) == 100.f, "max health 100 + 25 per Heartwood segment");
	// the Continue row
	// 1.0.45: with a save the title opens on Continue: it is the first row and the row selected (New Game comes after it)
	{
		const std::string Menu = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGMenu.cpp");
		const size_t RowsAt = Menu.find("TArray<FString> ULGMenuWidget::Rows() const");
		const size_t Main = Menu.find("case ELGMenuPage::Main:", RowsAt);
		const size_t End = Menu.find("case ELGMenuPage::", Main + 10);
		const std::string Body = RowsAt == std::string::npos || Main == std::string::npos ? std::string() : Menu.substr(Main, End - Main);
		const size_t Has = Body.find("if (S && S->HasSave())"), Cont = Body.find("R.Add(UTF8_TO_TCHAR(LGCore::Book::ContinueRowOfSave("), New = Body.find("R.Add(UTF8_TO_TCHAR(NewGame.Row().c_str()));");
		Check(Has != std::string::npos && Cont != std::string::npos && New != std::string::npos && Has < Cont && Cont < New, "title: with a save, Continue is added before New Game");
		Check(Body.find("R.Add(") == Cont, "title: nothing is added before Continue (it is row 0)");
		const size_t Open = Menu.find("void ULGMenuWidget::Open(ELGMenuPage NewPage)");
		const std::string OpenFn = Open == std::string::npos ? std::string() : Menu.substr(Open, Menu.find("\n}\n", Open) - Open);
		Check(OpenFn.find("\tPage = NewPage;\n\tIndex = 0;") != std::string::npos, "title: a page opens with its first row selected (Continue, when there is a save)");
		Check(ReadFile(Root + "/LastGod/Source/LastGod/Private/LGTouch.cpp").find("M->FindRow(TEXT(\"Continue\")) == 0 && M->FindRow(TEXT(\"New Game\")) == 1") != std::string::npos, "title: the touch bot checks the same order on a device");
	}
	Check(ContinueRow(1, "trial") == "Continue  (Chapter 1)" && ContinueRow(3, "snowline") == "Continue  (Chapter 3)", "Continue names the chapter");
	// Part 2: a 1.0.12 save that finished Part 1 continues into Chapter IV; Chapter IV's own ending replays it
	Check(ContinueRow(3, "complete") == "Continue  (Chapter 4)" && !IsPartComplete(3, "complete"), "after Part 1's ending Continue goes on to Chapter IV");
	{
		int To = 0;
		std::string Cp;
		ContinueTarget(3, "complete", To, Cp);
		Check(To == 4 && Cp == "foot", "Continue from Part 1's ending opens Chapter IV at the foot of the Teeth");
		ContinueTarget(4, "roost", To, Cp);
		Check(To == 4 && Cp == "roost", "Continue in Chapter IV opens where the save stands");
		ContinueTarget(2, "complete", To, Cp);
		Check(To == 2 && Cp == "complete", "only Chapter III's ending leads on");
	}
	{
		// Part 2: a 1.0.13 save at Chapter IV's ending goes on into Chapter V; the last chapter's ending replays it
		int To = 0;
		std::string Cp;
		ContinueTarget(4, "complete", To, Cp);
		Check(To == 5 && Cp == "gate" && ContinueRow(4, "complete") == "Continue  (Chapter 5)", "Continue from Chapter IV's ending opens Chapter V at the frozen gate");
	}
	{
		int To = 0;
		std::string Cp;
		ContinueTarget(5, "complete", To, Cp);
		Check(To == 6 && Cp == "adit", "Continue from Chapter V's ending opens Chapter VI at the adit");
	}
	// Part 2: every chapter's map and chapter data by name
	Check(ChapterOfMap("L_Chapter7_LongHall") == 7 && ChapterOfMap("/Game/Maps/L_Chapter9_Starwound") == 9 && ChapterOfMap("UEDPIE_0_L_Chapter1_Village") == 1 && ChapterOfMap("L_Menu") == 0, "chapter of a map");
	Check(PartOf("L_Chapter1_Village", 1) == "chapter1" && PartOf("L_Chapter1_Village", 2) == "chapter2_dawn" && PartOf("L_Chapter1_Village", 10) == "chapter10"
		&& PartOf("L_Chapter2_Rimegorge", 2) == "chapter2" && PartOf("L_Chapter8_Hallowmount", 8) == "chapter8", "chapter data of a map");
	{
		int To = 0;
		std::string Cp;
		ContinueTarget(9, "complete", To, Cp);
		Check(To == 10 && Cp == "summer", "Continue from Chapter IX's ending opens Chapter X");
	}
	Check(ContinueRow(LastChapter, "complete") == "Continue  (Chapter " + std::to_string(LastChapter) + " complete: replay it)" && IsPartComplete(LastChapter, "complete") && !IsPartComplete(4, "complete"), "after the last chapter's ending Continue replays it");
	Check(ReachedAfter(3, 3, 4) == 4 && ReachedOnLoad(1, 4) == 4, "Chapter IV counts as reached");
	Check(!IsPartComplete(1, "complete") && ContinueRow(1, "complete") == "Continue  (Chapter 1)", "Chapter I's own 'complete' stage is not the ending");
	Check(ContinueRow(3, "complete").rfind("Continue", 0) == 0, "the row still starts with Continue (the menu picks it by that)");
	// New Game
	{
		NewGameGate G;
		Check(G.Row() == "New Game" && NewGameGate::IsRow(G.Row()), "New Game row at rest");
		Check(G.Pick(false) && !G.bArmed, "no save: New Game starts at once");
		Check(!G.Pick(true) && G.bArmed, "a save: the first pick only arms it");
		Check(G.Row() == "New Game  (erases your save: choose again)" && NewGameGate::IsRow(G.Row()), "armed row says what the next pick does, and is still the New Game row");
		Check(G.Pick(true) && !G.bArmed, "the second pick starts the new game and disarms");
		Check(!G.Pick(true), "armed again");
		G.Disarm();
		Check(!G.bArmed && G.Row() == "New Game" && !G.Pick(true), "moving away disarms: the next pick arms again, it does not erase");
		Check(!NewGameGate::IsRow("Continue  (Chapter 1)") && !NewGameGate::IsRow("Chapter Select") && !NewGameGate::IsRow("Settings"), "no other title row reads as New Game");
		Check(ContinueRow(2, "rim").find("New Game") == std::string::npos, "Continue never reads as New Game");
	}
	// the phone's frame limit: the device profile and the code ask for the same number
	{
		const std::string Profiles = ReadFile(Root + "/LastGod/Config/DefaultDeviceProfiles.ini");
		const size_t At = Profiles.find("+CVars=t.MaxFPS=");
		Check(At != std::string::npos && std::strtod(Profiles.c_str() + At + 16, nullptr) == PhoneFrameLimit, "DefaultDeviceProfiles.ini t.MaxFPS equals PhoneFrameLimit (30)");
		const std::string SaveCpp = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGSave.cpp");
		// (ApplyFrameRate sets the limit and the display's pace for the player's rate or the device's default)
		const size_t Limit = SaveCpp.find("ApplyFrameRate(S, FrameRateOf(Settings))"), Apply = SaveCpp.find("ApplyNonResolutionSettings()", Limit == std::string::npos ? 0 : Limit);
		Check(Limit != std::string::npos && Apply != std::string::npos && Limit < Apply, "the frame limit is set before the user settings are applied (they replace t.MaxFPS)");
	}
	// perf: the iPhone's display pacer follows the asked rate only with r.VSync on in the Engine ini's [SystemSettings]
	// (UGameUserSettings::ApplyNonResolutionSettings turns it off otherwise, and the 60 fps setting ran at exactly 30.0)
	{
		const std::string Ios = ReadFile(Root + "/LastGod/Config/IOS/IOSEngine.ini");
		const size_t Sys = Ios.find("\n[SystemSettings]\n"), Sync = Ios.find("\nr.VSync=1\n", Sys == std::string::npos ? 0 : Sys);
		Check(Sys != std::string::npos && Sync != std::string::npos && Ios.find("\n[", Sys + 1) >= Sync, "IOSEngine.ini [SystemSettings] turns r.VSync on, so the frame pacer follows the 60 fps setting");
		const std::string SaveCpp = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGSave.cpp");
		Check(SaveCpp.find("FPlatformRHIFramePacer::SetFramePace(Rate)") != std::string::npos, "the game asks the pacer for the player's rate");
	}
	// the player's frame rate and the frame-rate governor
	Group = "frame-rate governor";
	Check(PhoneFrameRate(30) == 30.f && PhoneFrameRate(60) == 60.f && PhoneFrameRate(0) == 30.f && PhoneFrameRate(45) == 30.f, "Settings > Frame rate: 60 when asked, 30 otherwise");
	{
		int Bad = 0, Good = 0, Step = 0;
		Step = GovernorStep(Step, 25.0, 30.0, 0, Bad, Good);
		Check(Step == 0 && Bad == 1, "one sagging window does not step down");
		Step = GovernorStep(Step, 25.0, 30.0, 0, Bad, Good);
		Check(Step == 1 && Bad == 0, "two sagging windows in a row step down one");
		Step = GovernorStep(Step, 29.5, 30.0, 0, Bad, Good);
		Check(Step == 1 && Good == 1, "a steady window counts toward stepping back up");
		Step = GovernorStep(Step, 25.0, 30.0, 0, Bad, Good);
		Check(Good == 0, "a sag resets the steady run");
		Bad = 0;
		Step = GovernorStep(1, 30.0, 30.0, 3, Bad, Good);
		Check(Step == 2, "a severe thermal state steps down at once");
		Step = GovernorStep(GovernorMaxStep, 30.0, 30.0, 4, Bad, Good);
		Check(Step == GovernorMaxStep, "never past the last step");
		Bad = Good = 0;
		int S2 = 2;
		for (int I = 0; I < 7; ++I) S2 = GovernorStep(S2, 30.0, 30.0, 0, Bad, Good);
		Check(S2 == 2, "seven steady windows are not enough to step up");
		S2 = GovernorStep(S2, 30.0, 30.0, 0, Bad, Good);
		Check(S2 == 1, "the eighth steps back up one");
		Bad = Good = 0;
		int S3 = 0;
		S3 = GovernorStep(S3, 30.0, 30.0, 2, Bad, Good);
		S3 = GovernorStep(S3, 30.0, 30.0, 2, Bad, Good);
		Check(S3 == 1, "a moderate thermal state steps down like a sag");
		Bad = Good = 0;
		Check(GovernorStep(0, 30.0, 30.0, -1, Bad, Good) == 0 && Good == 1, "an unknown thermal state (an emulator) counts as cool");
		// warm (light) holds the step: no step back up however steady the frames
		Bad = Good = 0;
		int SWarm = 2;
		for (int I = 0; I < 12; ++I) SWarm = GovernorStep(SWarm, 30.0, 30.0, 1, Bad, Good);
		Check(SWarm == 2 && Good == 0, "a warm phone holds its step (no step up while light)");
		Check(GovernorCutAt(0).ScreenPercent == 100 && GovernorCutAt(0).Shadows == 0 && !GovernorCutAt(0).bForce30, "step 0 costs nothing");
		bool bDown = true;
		for (int I = 1; I <= GovernorMaxStep; ++I) bDown = bDown && GovernorCutAt(I).ScreenPercent < GovernorCutAt(I - 1).ScreenPercent && GovernorCutAt(I).ScreenPercent >= 60;
		Check(bDown && GovernorCutAt(GovernorMaxStep).bForce30, "each step renders fewer pixels (never under 60%), the last holds 30 fps");
		Check(GovernorCutAt(1).Shadows >= 1 && GovernorCutAt(1).View >= 1 && GovernorCutAt(1).ScreenPercent >= 95, "the first step cuts draw calls (shadows, view distance) before pixels");
		Check(GovernorCutAt(0).View == 0, "step 0 keeps the full view distance");
		// "fought the first boss without dying"): Veyr harder, not punishing
		{
			const VeyrTuning O1 = VeyrTuningFor(1, false), O2 = VeyrTuningFor(2, false), N1 = VeyrTuningFor(1, true), N2 = VeyrTuningFor(2, true);
			Check(O1.HealthScale == 1.f && O1.Damage == 24.f && O2.Damage == 28.f && O1.Windup == 1.f && O2.Windup == 0.76f && O1.Recover == 1.25f && !O1.bFireNeedsPoise, "Veyr off plays as 1.0.26");
			Check(N1.HealthScale > 1.f && N1.HealthScale <= 1.35f, "Veyr's health grows by at most a third");
			Check(N1.Damage >= O1.Damage && N2.Damage >= O2.Damage && N2.Damage <= 40.f, "his blows hit as hard or harder, never over 40 (Arin takes three or more)");
			Check(N1.Windup < O1.Windup && N2.Windup < O2.Windup && N2.Windup >= 0.6f, "shorter tells, still at least 0.6 s to read");
			Check(N1.Recover < O1.Recover && N2.Recover >= 0.9f, "shorter recoveries, still a punish window of 0.9 s");
			Check(N1.bFireNeedsPoise && N2.PoiseAfterStagger > N1.PoiseAfterStagger && N1.PoiseAfterStagger > O1.PoiseAfterStagger && N2.PoiseAfterStagger <= 3.f, "fire no longer stun-locks him; poise returns slower in phase 2 (at most 3 s)");
			Check(!N1.bFollowUp && N2.bFollowUp, "the quick follow-up blow only in his second half");
			Check(N1.LungeReach == 0.f && N2.LungeReach == 0.f, "no lunge at a player out of reach (tried at 1.2 m and 1 m: bot runs died two or three times)");
		}
		// soak: the emulator sat at 25 of 30 fps whatever the step (CPU-bound) and ended at 65% resolution
		{
			int B = 0, G = 0, St = 0;
			GovernorMemory M;
			for (int I = 0; I < 2; ++I) St = GovernorStepGuarded(St, 25.0, 30.0, 0, B, G, M);
			Check(St == 1 && M.FpsBefore == 25.0, "a sag steps down once and remembers the frame rate it had");
			for (int I = 0; I < 3; ++I) St = GovernorStepGuarded(St, 25.2, 30.0, 0, B, G, M);
			Check(St == 0 && M.bNoGain, "no gain within three windows: the step is given back");
			for (int I = 0; I < 20; ++I) St = GovernorStepGuarded(St, 25.0, 30.0, 0, B, G, M);
			Check(St == 0, "after that, sags no longer step down");
			St = GovernorStepGuarded(St, 25.0, 30.0, 3, B, G, M);
			Check(St == 1, "heat still steps down");
			int B2 = 0, G2 = 0, S4 = 0;
			GovernorMemory M2;
			for (int I = 0; I < 2; ++I) S4 = GovernorStepGuarded(S4, 24.0, 30.0, 0, B2, G2, M2);
			S4 = GovernorStepGuarded(S4, 27.5, 30.0, 0, B2, G2, M2);
			Check(S4 == 1 && M2.FpsBefore == 0.0 && !M2.bNoGain, "a step that helped (24 -> 27.5 fps) is kept");
		}
	}
	// ---- the phone build's new rules (LGCore/LGPhone.h) ----
	Group = "touch layout";
	{
		int Primary = 0;
		for (const TouchButton& B : TouchButtons()) if (B.Action != "IA_Pause" && !B.bOptional) ++Primary;
		Check(Primary == 5, "five primary buttons (LIGHT, HEAVY, DODGE, PULL, FIRE)");
		const float Sizes[][2] = { { 1920.f, 1080.f }, { 2400.f, 1080.f }, { 1600.f, 720.f * 1.5f }, { 1440.f, 1080.f } };
		for (const auto& Sz : Sizes)
			for (float Sc : { 0.8f, 1.0f, 1.4f })
			{
				Check(TouchMinGap(Sz[0], Sz[1], Sc) >= 40.f * std::min(1.f, Sc), "buttons' rims at least 40 units apart at " + std::to_string(int(Sz[0])) + "x" + std::to_string(int(Sz[1])) + " scale " + std::to_string(Sc));
				bool bOnScreen = true, bClearBottom = true;
				for (const TouchButton& B : TouchButtons())
				{
					float Bx, By;
					TouchCentre(B, Sz[0], Sz[1], Sc, Bx, By);
					const float R = TouchDiameter(B, Sc) * 0.5f;
					bOnScreen = bOnScreen && Bx - R >= 0.f && Bx + R <= Sz[0] && By - R >= 0.f && By + R <= Sz[1];
					if (B.Action != "IA_Pause") bClearBottom = bClearBottom && By + R <= Sz[1] - 30.f;
				}
				Check(bOnScreen && bClearBottom, "every button on screen and clear of the bottom edge at scale " + std::to_string(Sc));
			}
		// a thumb a little off a button presses that button; one far from all presses none (the camera)
		const std::vector<TouchButton>& Bs = TouchButtons();
		float Lx, Ly;
		TouchCentre(Bs[0], 2400.f, 1080.f, 1.f, Lx, Ly);
		Check(TouchHit(Lx + 100.f, Ly, 2400.f, 1080.f, 1.f, false) == 0, "a thumb 10 units past LIGHT's rim presses LIGHT");
		Check(TouchHit(1300.f, 300.f, 2400.f, 1080.f, 1.f, false) == -1, "a finger mid-screen presses no button (the camera)");
		bool bOwnHit = true;
		for (size_t I = 0; I < Bs.size(); ++I) { if (Bs[I].bOptional) continue; float Bx, By; TouchCentre(Bs[I], 2400.f, 1080.f, 1.f, Bx, By); bOwnHit = bOwnHit && TouchHit(Bx, By, 2400.f, 1080.f, 1.f, false) == int(I); }
		Check(bOwnHit, "a tap on each button's centre presses that button");
		Check(TouchHit(Lx, Ly - 200.f, 2400.f, 1080.f, 1.f, false) != 0, "the JUMP spot does nothing when the JUMP button is off");
	}
	Group = "gestures";
	Check(LookGesture(0.12, 5.f, -120.f, false) == ELookGesture::Jump, "a quick flick up jumps");
	Check(LookGesture(0.5, 5.f, -120.f, false) == ELookGesture::Drag, "a slow drag up only turns the camera");
	Check(LookGesture(0.12, 100.f, -120.f, false) == ELookGesture::Drag, "a diagonal flick is a drag");
	Check(LookGesture(0.15, 140.f, 10.f, true) == ELookGesture::Switch, "a sideways flick while locked switches target");
	Check(LookGesture(0.15, 140.f, 10.f, false) == ELookGesture::Drag, "a sideways flick unlocked is a camera turn");
	Check(IsTap(0.1, 5.f) && !IsTap(0.4, 5.f) && !IsTap(0.1, 60.f), "a tap is short and still");
	Check(IsDoubleTap(0.2, 50.f) && !IsDoubleTap(0.5, 50.f) && !IsDoubleTap(0.2, 300.f), "a double tap: two taps within 0.35 s and 140 units");
	Group = "lock-on";
	Check(NextLock({ -40.f, 20.f, 60.f }, 0.f, 1.f) == 1, "a flick right locks the nearest foe to the right");
	Check(NextLock({ -40.f, 20.f, 60.f }, 0.f, -1.f) == 0, "a flick left locks the nearest foe to the left");
	Check(NextLock({ -40.f, -10.f }, 0.f, 1.f) == 0, "nothing to the right: it wraps round to the far left");
	Check(NextLock({}, 0.f, 1.f) == -1 && NextLock({ 30.f }, 0.f, 0.f) == -1, "no other foe, or no direction: no switch");
	Group = "ground guard";
	Check(ShouldLift(100.f, 160.f, 0.2f), "buried 60 cm for 0.2 s: lifted");
	Check(!ShouldLift(100.f, 120.f, 1.f), "20 cm (a slope, a step) is not buried");
	Check(!ShouldLift(100.f, 200.f, 0.05f), "a single frame is not buried (a sweep in progress)");
	Check(LostSeconds >= 2.f && LostSeconds <= 3.f, "a fall with no ground is caught after 2-3 s");
	{
		const std::string Char = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGCharacter.cpp");
		Check(Char.find("LGCore::ShouldLift(") != std::string::npos && Char.find("LGCore::LostSeconds") != std::string::npos, "LGCharacter's ground guard uses the tested rules");
		const std::string Mode = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGGameMode.cpp");
		Check(Mode.find("A->AwaitGround()") != std::string::npos && Mode.find("ECC_Visibility)) At.Z") == std::string::npos, "placements wait for ground and no longer trace the visibility channel (it missed the terrain)");
		const std::string Eng = ReadFile(Root + "/LastGod/Config/DefaultEngine.ini");
		Check(Eng.find("bSubstepping=True") != std::string::npos, "physics substepping on");
		const std::string Chap = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGChapter.cpp");
		// (a pit that costs nothing is no pit:  a pit fall is his death and the
		// respawn by the gap; the lift back to his last ground is the bots' and QA's only, Tests/LGFallTests.cpp)
		Check(Chap.find("Hero->FellOutOfPlay(TEXT(\"pit\"))") != std::string::npos && Chap.find("FallBackToSafeGround()") == std::string::npos, "a pit fall is his death (no lift back to his last ground in play)");
	}
	Group = "device profiles";
	{
		const std::string Dp = ReadFile(Root + "/LastGod/Config/DefaultDeviceProfiles.ini");
		auto BaseOf = [&](const std::string& Profile)
		{
			const size_t At = Dp.find("[" + Profile + " DeviceProfile]");
			if (At == std::string::npos) return std::string();
			const size_t B = Dp.find("BaseProfileName=", At), Next = Dp.find("\n[", At + 1);
			if (B == std::string::npos || (Next != std::string::npos && B > Next)) return std::string();
			return Dp.substr(B + 16, Dp.find('\n', B) - B - 16);
		};
		Check(BaseOf("Android_Unknown_Vulkan") == "Android_High", "1.0.34 r45 (only the known-weak list runs low): an unknown GPU runs High");
		for (const char* P : { "Android_Adreno_Vulkan_SM5", "Android_Mali_Vulkan_SM5", "Android_Xclipse_Vulkan_SM5" })
		{
			const size_t At = Dp.find(std::string("[") + P + " DeviceProfile]");
			const std::string Sec = At == std::string::npos ? std::string() : Dp.substr(At, Dp.find("\n\n", At) - At);
			Check(BaseOf(P) == "Android_High" && Sec.find("r.Android.DisableVulkanSM5Support=1") != std::string::npos && Sec.find("r.Vulkan.SupportsBCTextureFormats=0") != std::string::npos,
				std::string(P) + " (Adreno 7xx/8xx on Android 10+: the vivo V60) takes the mobile High tier, ES 3.1 shaders and ASTC");
		}
		Check(BaseOf("Android_Adreno7xx") == "Android_High" && BaseOf("Android_Adreno8xx") == "Android_High" && BaseOf("Android_Mali_G710") == "Android_High", "Adreno 7xx/8xx and Mali-G710 run High, not Epic");
		Check(Dp.find("Group=TEXTUREGROUP_World,MinLODSize=1,MaxLODSize=512") != std::string::npos && Dp.find("r.Streaming.MipBias") == std::string::npos, "phone world textures capped at 512, no tier reads a mip down");
		const std::string Eng = ReadFile(Root + "/LastGod/Config/DefaultEngine.ini");
		Check(Eng.find("DefaultASTCQualityBySize=2") != std::string::npos, "phone textures in 8x8 ASTC (as 1.0.26)");
		// Vulkan and Android 10+ assumed), and the tier that profile resolves to through the project's and the engine's
		// BaseProfileName chains
		{
			// (both only with an engine folder, Tests/run-tests.sh: the engine's profiles, and its rules joined with ours)
			const char* UeDir = std::getenv("LG_UE_DIR");
			const char* RulesAt = std::getenv("LG_PHONE_RULES");
			const std::string EngDp = UeDir ? ReadFile(std::string(UeDir) + "/Engine/Config/BaseDeviceProfiles.ini") : std::string();
			const std::string Joined = RulesAt ? ReadFile(RulesAt) : std::string();
			const bool bWhole = !Joined.empty();
			const std::string& Rl = bWhole ? Joined : Dp;
			auto SecBase = [](const std::string& F, const std::string& Profile)
			{
				size_t At = F.find("[" + Profile + " DeviceProfile]");
				std::string Base;
				while (At != std::string::npos)
				{
					const size_t B = F.find("\nBaseProfileName=", At), Next = F.find("\n[", At + 1);
					if (B != std::string::npos && (Next == std::string::npos || B < Next)) Base = F.substr(B + 17, F.find('\n', B + 1) - B - 17);
					At = F.find("[" + Profile + " DeviceProfile]", At + 1);
				}
				return Base;
			};
			auto Tier = [&](std::string P)
			{
				for (int I = 0; I < 12; ++I)
				{
					if (P == "Android_LowEnd" || P == "Android_Low" || P == "Android_Mid" || P == "Android_High" || P == "Android_Epic") return P;
					std::string B = SecBase(Dp, P);
					if (B.empty()) B = SecBase(EngDp, P);
					if (B.empty()) return P;
					P = B;
				}
				return P;
			};
			// (without the engine's file a chain that ends on one of its own profiles cannot be followed and is not judged)
			auto TierIs = [&](const std::string& P, const std::string& Want)
			{
				const std::string Got = Tier(P);
				const bool bEnd = Got == "Android_LowEnd" || Got == "Android_Low" || Got == "Android_Mid" || Got == "Android_High" || Got == "Android_Epic";
				return Got == Want || (EngDp.empty() && !bEnd);
			};
			auto Pick = [&](const std::string& Gpu, int Gb = 4)
			{
				const size_t Sec = Rl.find("[/Script/AndroidDeviceProfileSelector.AndroidDeviceProfileMatchingRules]");
				size_t At = Sec;
				while ((At = Rl.find("\n+MatchProfile=(Profile=\"", At + 1)) != std::string::npos)
				{
					const size_t P0 = At + 25, P1 = Rl.find('"', P0);
					const std::string Line = Rl.substr(At + 1, Rl.find('\n', At + 1) - At - 1);
					const size_t G = Line.find("SRC_GpuFamily,CompareType=CMP_Regex,MatchString=\"");
					if (G == std::string::npos || Line.find("SRC_DeviceMake") != std::string::npos) continue;
					std::string Rx = Line.substr(G + 49, Line.find('"', G + 49) - G - 49), Clean;
					for (size_t I = 0; I < Rx.size(); ++I) { if (Rx[I] == '\\' && I + 1 < Rx.size() && Rx[I + 1] == '\\') { Clean += '\\'; ++I; } else Clean += Rx[I]; }
					if (Line.find("SRC_SM5Available") != std::string::npos) continue; // (the phones below do not report SM5)
					// 1.0.33: a rule that asks for RAM (SRC_TotalPhysicalGB, CMP_GreaterEqual) needs the phone to have that much
					if (const std::string K = "SRC_TotalPhysicalGB,CompareType=CMP_GreaterEqual,MatchString=\""; Line.find(K) != std::string::npos && Gb < std::stoi(Line.substr(Line.find(K) + K.size()))) continue;
					// a rule that asks for RAM by the config-rules variable ("memory|N", MB as the OS reports them: about 92% of the GiB)
					if (const std::string K = "SRC_ConfigRuleVar,CompareType=CMP_GreaterEqual,MatchString=\"memory|"; Line.find(K) != std::string::npos && static_cast<int>(Gb * 1024 * 0.92) < std::stoi(Line.substr(Line.find(K) + K.size()))) continue;
					if (const std::string K = "SRC_ConfigRuleVar,CompareType=CMP_Less,MatchString=\"memory|"; Line.find(K) != std::string::npos && static_cast<int>(Gb * 1024 * 0.92) >= std::stoi(Line.substr(Line.find(K) + K.size()))) continue;
					if (std::regex_search(Gpu, std::regex(Clean))) return Rl.substr(P0, P1 - P0);
				}
				return std::string("Android_Default");
			};
			if (bWhole) Check(Rl.find("!MatchProfile=ClearArray") != std::string::npos, "the joined list stands in place of the engine's (in order)");
			Check(TierIs(Pick("Adreno (TM) 613"), "Android_LowEnd"), "a POCO M6 Pro 5G (Snapdragon 4 Gen 2, Adreno 613) runs the low-end tier, not High");
			Check(TierIs(Pick("Adreno (TM) 619"), "Android_LowEnd"), "Adreno 619 (Snapdragon 695) runs the low-end tier");
			Check(TierIs(Pick("Mali-G52 MC2"), "Android_LowEnd"), "a Redmi 12 (Helio G88, Mali-G52 MC2) runs the low-end tier, not Medium");
			Check(Pick("Mali-G57 MC2") == "Android_LowEnd_Vulkan", "1.0.40: a vivo T2x (Dimensity 6020, Mali-G57 MC2, 4 GB) takes the plain low-end tier (0.7 backbuffer; smooth before sharp)");
			Check(Pick("Adreno (TM) 613") == "Android_LowEnd_Vulkan", "the low-end Adreno phones keep Vulkan");
			Check(Pick("Mali-G51 MP4") == "Android_LowEnd_MaliG5x" && Pick("Mali-G52 MC2") == "Android_LowEnd_MaliG5x" && Pick("Mali-G52 MC2", 8) == "Android_LowEnd_MaliG5x" && Pick("Mali-G31 MP2") == "Android_LowEnd_MaliG5x" && TierIs(Pick("Mali-G52 MC2"), "Android_LowEnd"), "1.0.46: Mali-G31/G51/G52 take the low-end tier on OpenGL ES");
			if (bWhole) Check(Pick("Mali-G72 MP3") == "Android_Mali_G72" && Pick("Mali-G76 MC4", 6) == "Android_Mali_G76" && Pick("Mali-G71 MP2") == "Android_Mali_G71" && Pick("Mali-G76 MC4", 3) == "Android_LowEnd_MaliG5x", "1.0.46: Mali-G71/G72/G76 keep the engine's tier on OpenGL ES (under 3.3 GB: the low-end one)");
			// a 10.95" tablet (Mali-G57 MC2, 8 GB): the full backbuffer and HD textures; a 4-6 GB G57 phone is unchanged
			Check(Pick("Mali-G57 MC2", 8) == "Android_LowEnd_HD_Vulkan" && Pick("Mali-G57 MC2", 6) == "Android_LowEnd_HD_Vulkan", "1.0.40: Mali-G57 with 6 GB+ takes the HD low-end profile, full backbuffer and HD textures (4 GB: the plain low-end tier)");
			{
				const size_t At = Dp.find("[Android_LowEnd_HD_Vulkan DeviceProfile]");
				const std::string Sec = At == std::string::npos ? std::string() : Dp.substr(At, Dp.find("\n\n", At) - At);
				Check(Sec.find("+CVars=r.MobileContentScaleFactor=0.75") != std::string::npos, "1.0.42: the HD low-end profile draws a 0.75 backbuffer");
			}
			{
				const size_t At = Dp.find("[Android_LowEnd_Vulkan DeviceProfile]");
				const std::string Sec = At == std::string::npos ? std::string() : Dp.substr(At, Dp.find("\n\n", At) - At);
				// (with the cache off a map's pipelines are compiled again at every start)
				Check(Sec.find("+CVars=r.Vulkan.UseChunkedPSOCache=1") != std::string::npos, "1.0.46: the low-end Vulkan tier keeps its pipelines between starts (the chunked PSO cache)");
			}
			Check(Pick("Mali-G68 MC4") == "Android_Good_Vulkan" && Pick("Mali-G615 MC2") == "Android_Good_Vulkan", "1.0.34 r45: Mali-G68 / G615 take the good tier");
			if (bWhole) Check(TierIs(Pick("Adreno (TM) 650"), "Android_High"), "Adreno 630-660 keep High (as 1.0.26)");
			if (bWhole) Check(TierIs(Pick("Adreno (TM) 740"), "Android_High") && TierIs(Pick("Adreno (TM) 830"), "Android_High"), "Adreno 7xx/8xx (Galaxy S26, OnePlus 15) stay High");
			if (bWhole) Check(TierIs(Pick("Mali-G720 Immortalis MC12"), "Android_High"), "Mali-G7xx / Immortalis stay High");
			Check(Pick("Samsung Xclipse 530") == "Android_Good_Vulkan", "1.0.34 r45: a Galaxy A55 (Exynos 1480, Xclipse 530) takes the good tier");
			Check(Dp.find("[Android_LowEnd DeviceProfile]") != std::string::npos && Dp.find("+DeviceProfileNameAndTypes=Android_LowEnd,Android") != std::string::npos && Dp.find("+DeviceProfileNameAndTypes=Android_LowEnd_Vulkan,Android") != std::string::npos, "the low-end profiles are registered");
		}
	}
	Group = "hit feedback";
	{
		const HitFeel FL = PhoneHit(0.05f, 0.3f, false), FH = PhoneHit(0.05f, 0.6f, false), FK = PhoneHit(0.05f, 0.6f, true), FC = PhoneHit(0.025f, 0.3f, false);
		Check(FL.HitStop >= 2.f / 30.f - 1e-4f && FH.HitStop >= 3.f / 30.f - 1e-4f && FK.HitStop >= 0.13f, "hit-stop holds 2 / 3 / 4 frames at 30 fps for light / heavy / kill");
		Check(FC.HitStop == 0.025f, "a Cyclone tick keeps its single frame");
		Check(FL.BuzzMs < FH.BuzzMs && FH.BuzzMs < FK.BuzzMs && FL.BuzzStrength < FK.BuzzStrength, "the buzz grows from light to heavy to kill");
		Check(FL.Trauma < FH.Trauma && FH.Trauma < FK.Trauma && FK.Trauma <= TraumaCap, "the shake grows with the blow and stays under the cap");
	}
	Group = "camera shake";
	Check(ShakeScale(0.35f) == 0.35f && ShakeScale(-1.f) == 0.f && ShakeScale(3.f) == 1.f, "Settings > Camera shake is 0 .. 100%");
	Check(ShakeDefault <= 0.4f && TraumaCap <= 0.6f, "the default shake is low and trauma is capped");
	Check(AutoFrameTurn(80.f, 0.5, 0.033f) == 0.f, "no auto-framing within 1.5 s of a turn by hand");
	Check(AutoFrameTurn(30.f, 5.0, 0.033f) == 0.f, "no auto-framing for a foe within 35 degrees");
	{
		const float T = AutoFrameTurn(80.f, 5.0, 0.033f);
		Check(T > 0.f && T < 3.f, "auto-framing turns gently toward a foe 80 degrees off (under 3 degrees a frame)");
		Check(AutoFrameTurn(-80.f, 5.0, 0.033f) < 0.f, "and the other way for a foe to the left");
	}
	Group = "mix level";
	{
		// applying the settings at every map's start set the device's primary volume to the Volume slider
		// alone and dropped the +20 dB make-up gain: from the first map load on the whole game played 20 dB quiet
		const std::string SaveCpp = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGSave.cpp");
		Check(SaveCpp.find("SetTransientPrimaryVolume(FMath::Clamp(Settings->Volume, 0.f, 1.f) * LGAudio::MixGain())") != std::string::npos, "the settings keep the mix's make-up gain on the primary volume");
		const std::string AudioCpp = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGAudio.cpp");
		Check(AudioCpp.find("* Slider)") != std::string::npos, "the limiter's gain keeps the Volume slider");
	}
	Group = "camera pitch";
	Check(ClampViewPitch(-89.f) == PitchMin && ClampViewPitch(60.f) == PitchMax && ClampViewPitch(-20.f) == -20.f && ClampViewPitch(10.f) == 10.f, "1.0.38: the play camera looks between 35 down and (1.0.49) 40 up (the thumb's vertical drag)");
	// 40 up now, the lens low behind him (LGCore::FreeLook::LookUp)
	Check(PitchMin == -35.f && PitchMax == 40.f, "the band is -35 .. +40 degrees");
	Check(RestPitchMin == -20.f && RestPitchMax == -5.f, "the resting band is the 1.0.37 one (never top-down at rest)");
	{
		// the auto-recenter: nothing within 2.5 s of a drag or inside the band; then an ease into the band, never past it
		Check(PitchRecenter(20.f, 1.0, 0.016f) == 0.f && PitchRecenter(-12.f, 99.0, 0.016f) == 0.f, "pitch recenter: still while dragging and inside the rest band");
		float P = 25.f;
		for (int I = 0; I < 600; ++I) P += PitchRecenter(P, 10.0, 0.016f);
		Check(P <= RestPitchMax + 0.06f && P >= RestPitchMax - 0.01f, "pitch recenter: a view looking up eases back to the band's upper edge and stops there");
		P = -35.f;
		for (int I = 0; I < 600; ++I) P += PitchRecenter(P, 10.0, 0.016f);
		Check(P >= RestPitchMin - 0.06f && P <= RestPitchMin + 0.01f, "pitch recenter: a view looking down eases back to the band's lower edge");
		Check(PitchRecenter(25.f, 10.0, 0.016f) < 0.f && PitchRecenter(-35.f, 10.0, 0.016f) > 0.f, "pitch recenter: the right direction");
		Check(ClampBossViewPitch(20.f) == BossPitchMax && BossPitchMax == -5.f && BossPitchMin == -15.f, "a boss fight keeps its own band, -15 .. -5");
	}
	{
		const std::string Rig = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGCameraRig.cpp");
		Check(Rig.find("LGCore::ClampViewPitch(") != std::string::npos, "the camera rig clamps with the tested rule");
		Check(Rig.find("LGCore::PitchRecenter(") != std::string::npos, "the camera rig recenters the vertical look with the tested rule");
		// the story's framing still overrides the play camera: in ULGCameraGuard::ModifyCamera every scene shot (the cut-scene
		// Cine, the speaker shot on a talk line, the narration and signature shots) is decided before the play camera's pitch band
		const std::string Guard = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGCameraGuard.cpp");
		const size_t Mod = Guard.find("bool ULGCameraGuard::ModifyCamera(");
		const size_t Cine = Guard.find("Cine(Arin, D, Dt, InOutPOV);", Mod), Talk = Guard.find("R36SpeakerShot(Arin, D, Dt, InOutPOV)", Mod), Narr = Guard.find("R37NarrationShot(Arin", Mod);
		const size_t Band = Guard.find("ULGCameraRig::ClampPlayPitch(Was, Arin->IsFreeLooking())", Mod);
		Check(Mod != std::string::npos && Cine != std::string::npos && Talk != std::string::npos && Narr != std::string::npos && Band != std::string::npos
			&& Talk < Band && Narr < Band && Cine < Band, "ModifyCamera: the scene, talk-line and narration shots come before the play camera's pitch band");
		Check(Guard.find("if (!Arin->IsCinematic() && PCM && PCM->GetViewTarget() == Arin)", Band - 200) != std::string::npos, "the play band applies only while Arin is not in a scene");
		const std::string Char = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGCharacter.cpp");
		Check(Char.find("SpringArm->ProbeChannel = ECC_Visibility") != std::string::npos, "the camera arm stops at whatever blocks sight");
	}
	Group = "camera final word";
	{
		// the camera manager clamps the view the game draws,
		// after every modifier and blend, and no view is rolled
		const std::string Mgr = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGCameraManager.cpp");
		Check(Mgr.find("Super::DoUpdateCamera(DeltaTime);") != std::string::npos && Mgr.find("ULGCameraRig::ClampPlayPitch(Was, bEye)") > Mgr.find("Super::DoUpdateCamera(DeltaTime);"), "the final view is clamped after the engine's own update");
		Check(Mgr.find("POV.Rotation.Roll = 0.f;") != std::string::npos && Mgr.find("SetCameraCachePOV(POV)") != std::string::npos, "no roll, and the clamped view is the one drawn");
		Check(Mgr.find("PlayerCameraManagerClass = ALGCameraManager::StaticClass();") != std::string::npos, "the player controller uses that camera manager");
		const std::string Mode = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGGameMode.cpp");
		Check(Mode.find("PlayerControllerClass = ALGPlayerController::StaticClass();") != std::string::npos, "the game uses that player controller");
		const std::string Perf = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGPerf.cpp");
		Check(Perf.find("play_pitch_min,roll_max,scene,game_ms,render_ms,gpu_ms") != std::string::npos, "the perf log records the final view's pitch and roll and each frame's cost");
	}
	Group = "boss and scene views";
	{
		// (the later bosses read top-down at -25 with the lens pulled back; the father dying
		// in the snow seen from straight above for 12 s)
		Check(ClampBossViewPitch(-25.f) == BossPitchMin && BossPitchMin >= -15.f && ClampBossViewPitch(-10.f) == -10.f, "a boss fight looks at most 15 degrees down");
		Check(BossLensMax <= 700.f, "and the lens stands at most 7 m from Arin");
		Check(ClampScenePitch(-89.f) == ScenePitchMin && ScenePitchMin >= -45.f && ClampScenePitch(80.f) == ScenePitchMax, "a scene never looks straight down or straight up");
		const std::string Mgr = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGCameraManager.cpp");
		Check(Mgr.find("LGCore::ClampBossViewPitch(") != std::string::npos && Mgr.find("LGCore::BossLensMax") != std::string::npos && Mgr.find("LGCore::ClampScenePitch(") != std::string::npos, "the camera manager applies all three");
		Check(Mgr.find("RawRollMax = FMath::Max(") < Mgr.find("POV.Rotation.Roll = 0.f;"), "the roll is measured before it is taken out");
		const std::string Guard = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGCameraGuard.cpp");
		Check(Guard.find("Pitches.Append({ 70.f, 82.f })") == std::string::npos && Guard.find("TArray<float> Pitches = { 8.f, 20.f, -3.f, -15.f, 35.f };") != std::string::npos, "no face orbit from above 35 degrees");
		const std::string Perf = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGPerf.cpp");
		Check(Perf.find("view_pitch_min,raw_roll_max,raw_pitch_min") != std::string::npos, "the perf log records every view's pitch and the roll before the camera manager");
		const std::string Chap = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGChapter.cpp");
		Check(Chap.find("Look->Dress(C, BossKey)") != std::string::npos, "a scene person can wear a boss's look");
		Check(Chap.find("PrewarmScenes(Text);") != std::string::npos, "a chapter's scene bodies and voices are warmed as it loads (the 6.6 s freeze)");
		const std::string CharCpp = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGCharacter.cpp");
		Check(CharCpp.find("ArinRim") != std::string::npos, "Arin has a rim light on the fighters' channel");
		Check(Chap.find("Hero->SetNightRim(false);") != std::string::npos, "the rim point light is off (it halved the night arena's frame rate); the night looks' fill and key are brighter instead");
		Check(Guard.find("if (++NearFrame % 3 != 0) return;") != std::string::npos, "the near-lens fade looks every third frame");
		Check(Guard.find("if (KeyWarmLeft > 0.f)") != std::string::npos && Guard.find("float KeyWarmLeft = 1.5f;") == std::string::npos, "the scenes' key light is made and shown as the map starts (under the loading gate)");
		const std::string Hud = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGHUD.cpp");
		Check(Hud.find("Back(ComboPlate, ComboText);") != std::string::npos && Hud.find("Back(BossNamePlate, BossName);") != std::string::npos && Hud.find("Back(PowerPlate, PowerText);") != std::string::npos && Hud.find("Back(TP, T);") != std::string::npos, "combo, move name, ready line, boss name and toasts each on a plate");
		Check(Hud.find("TEXT(\"Subtitle\"), LGTouch::IsOn() ? LGCore::SubtitleSizePhone : LGCore::SubtitleSizeDesktop") != std::string::npos && LGCore::SubtitleSizePhone >= 28 && LGCore::SubtitleSizeDesktop >= 20, "scene subtitles 30 on a phone, 22 on a monitor (1.0.49: they were 24 and 19)");
		Check(Hud.find("F.OutlineSettings.OutlineSize = LGTouch::IsOn() ? LGCore::SubtitleOutlinePhone : LGCore::SubtitleOutlineDesktop;") != std::string::npos && LGCore::SubtitleOutlinePhone >= 3 && LGCore::SubtitleOutlineDesktop >= 2, "the subtitle's outline 3 on a phone, 2 on a monitor (it had been thinned to 1)");
		Check(Hud.find("SubPlate->SetColorAndOpacity(FLinearColor(0.01f, 0.01f, 0.012f, LGCore::SubtitlePlateAlpha));") != std::string::npos && LGCore::SubtitlePlateAlpha >= 0.75f, "the subtitle's plate darker (0.80, was 0.66) and its words full white");
		// (the stretch): Chapter I's subtitles in Hindi
		Check(LGCore::SubtitlesHindi("hi", 0, "en-US") && !LGCore::SubtitlesHindi("en", 0, "hi-IN") && LGCore::SubtitlesHindi("HI", 0, "") && LGCore::SubtitlesHindi("hi", 1, "en-US") && !LGCore::SubtitlesHindi("en", 2, "hi-IN"), "lg.SubtitleLang hi turns the Hindi lines on, en off, whatever the device");
		Check(LGCore::SubtitlesHindi("auto", 0, "hi-IN") && LGCore::SubtitlesHindi("", 0, "hi_IN") && LGCore::SubtitlesHindi("auto", 0, "hi") && !LGCore::SubtitlesHindi("auto", 0, "en-IN") && !LGCore::SubtitlesHindi("auto", 0, "hil") && !LGCore::SubtitlesHindi("auto", 0, "h"), "auto follows the device: hi, hi-IN, hi_IN on; en-IN, hil off");
		// the player's own choice, Settings' row and the offer to a player in India
		{
			using namespace LGCore;
			Check(SubtitlesHindi("auto", 2, "en-US") && SubtitlesHindi("auto", 2, "") && !SubtitlesHindi("auto", 1, "hi-IN"), "the player's choice stands before the phone's language: Hindi on an English phone, English on a Hindi one");
			Check(SubtitlesRow(true, false) == "Subtitles   < English >" && SubtitlesRow(true, true) == "Subtitles   < Hindi >" && SubtitlesRow(false, false) == "Subtitles   < Off >" && SubtitlesRow(false, true) == "Subtitles   < Off >", "Settings' row says English, Hindi or Off");
			auto Walk = [](bool bOn, int Choice, const char* Device, int Dir, int Steps)
			{
				std::string Out;
				for (int I = 0; I < Steps; ++I)
				{
					const FSubtitles N = SubtitlesNext(bOn, SubtitlesHindi("auto", Choice, Device), Choice, Dir);
					bOn = N.bOn; Choice = N.Choice;
					const std::string Shown = SubtitlesRow(bOn, SubtitlesHindi("auto", Choice, Device));
					Out += (Out.empty() ? "" : " ") + Shown.substr(14, Shown.size() - 16);
				}
				return Out;
			};
			for (const char* Device : { "en-IN", "hi-IN", "" })
			{
				const bool bHi = SubtitlesHindi("auto", 0, Device);
				Check(Walk(true, 0, Device, 1, 4) == (bHi ? "Off English Hindi Off" : "Hindi Off English Hindi"), std::string("the right half steps English, Hindi, Off and round, on a phone in '") + Device + "': " + Walk(true, 0, Device, 1, 4));
				Check(Walk(true, 0, Device, -1, 4) == (bHi ? "English Off Hindi English" : "Off Hindi English Off"), std::string("the left half steps back, on a phone in '") + Device + "': " + Walk(true, 0, Device, -1, 4));
			}
			Check(SubtitlesNext(true, true, 2, 1).Choice == 2 && SubtitlesNext(true, false, 0, -1).Choice == 0, "turned off, the language chosen is kept");
			Check(RegionOf("en-IN") == "IN" && RegionOf("pa_IN") == "IN" && RegionOf("en-Latn-IN") == "IN" && RegionOf("en_IN.UTF-8") == "IN" && RegionOf("EN-in") == "IN" && RegionOf("en-US") == "US" && RegionOf("en_US@calendar=indian") == "US", "the region of a language tag or a locale");
			Check(RegionOf("in").empty() && RegionOf("in-ID") == "ID" && RegionOf("").empty() && RegionOf("en").empty() && RegionOf("en-419").empty() && RegionOf("zh-Hans").empty() && RegionOf("en.IN").empty(), "no region where none is named; \"in\" alone is the old name of Indonesian");
			Check(InIndia("en-IN", "", 0) && InIndia("en", "pa_IN", 0) && InIndia("en-US", "en_US", 330) && !InIndia("en-US", "en_US", -300) && !InIndia("en-GB", "en_GB", 0) && !InIndia("ne-NP", "ne_NP", 345), "in India: the language, the locale or the clock (an English (US) phone in Mumbai)");
			Check(!InIndia("si-LK", "si_LK", 330) && !InIndia("en", "en_LK", 330), "Sri Lanka keeps India's hour and is not in India");
			Check(OffersHindi(1, true, 0, false, true, false, "en-IN", "en_IN", 330), "a player in India who has not chosen is offered Hindi");
			Check(!OffersHindi(1, true, 1, false, true, false, "en-IN", "en_IN", 330) && !OffersHindi(1, true, 2, false, true, true, "en-IN", "en_IN", 330) && !OffersHindi(1, true, 0, false, false, false, "en-IN", "en_IN", 330) && !OffersHindi(1, true, 0, false, true, true, "hi-IN", "hi_IN", 330), "not once he has chosen, nor with the subtitles off, nor when they are in Hindi already");
			Check(!OffersHindi(1, true, 0, false, true, false, "en-US", "en_US", -480) && !OffersHindi(1, false, 0, false, true, false, "en-IN", "en_IN", 330), "nor outside India, nor on a desktop");
			Check(!OffersHindi(0, true, 0, false, true, false, "en-IN", "en_IN", 330) && OffersHindi(2, false, 0, false, true, false, "en-US", "en_US", 0) && !OffersHindi(2, false, 2, false, true, true, "en-US", "en_US", 0), "lg.HindiOffer: 0 never, 2 everywhere, and still only until he has chosen");
			const std::string MenuCpp = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGMenu.cpp"), Row = HindiOfferRow, Plate = HindiPlateOffer;
			Check(Row.find("New Game") == std::string::npos && Row.rfind("Continue", 0) != 0 && Row.rfind("Subtitles", 0) != 0 && Row.rfind("Settings", 0) != 0 && !NewGameGate::IsRow(Row), "the offer's row is never taken for another by a bot that looks for one by its first words");
			Check(Row.substr(0, Row.find("  ")) == Plate.substr(0, Plate.find('\n')) && Row.substr(Row.size() - 15) == Plate.substr(Plate.find('\n') + 1), "the row and the plate say the same words");
			const size_t New = MenuCpp.find("R.Add(UTF8_TO_TCHAR(NewGame.Row().c_str()));"), Offer = MenuCpp.find("if (ShowsHindiRow()) R.Add("), Rest = MenuCpp.find("LGCore::Store::MainMenuRows(");
			Check(New != std::string::npos && New < Offer && Offer < Rest, "it stands under Continue and New Game, over the rest: their places do not change");
			Check(MenuCpp.find("LGCore::SubtitlesRow(") != std::string::npos && MenuCpp.find("LGCore::SubtitlesNext(") != std::string::npos && MenuCpp.find("ULGHudWidget::ChooseHindi(this); bHindiJustOn = true;") != std::string::npos, "the menu asks these rules");
			Check(!OffersHindi(1, true, 0, true, true, false, "en-IN", "en_IN", 330) && !OffersHindi(2, true, 0, true, true, false, "en-IN", "en_IN", 330), "nor once he has gone past it into a game");
			auto Fn = [&MenuCpp](const char* Sig) { const size_t A = MenuCpp.find(Sig); return A == std::string::npos ? std::string() : MenuCpp.substr(A, MenuCpp.find("\n}\n", A) - A); };
			const std::string Shut = Fn("void ULGMenuWidget::Close()"), Draw = Fn("void ULGMenuWidget::Show()"), PickFn = Fn("void ULGMenuWidget::Pick()"), TapFn = Fn("void ULGMenuWidget::TouchTap(");
			Check(Draw.find("if (ShowsHindiRow()) bHindiStood = true;") != std::string::npos && Shut.find("if (bHindiStood)") != std::string::npos && Shut.find("->bHindiOfferSeen = true; HS->SaveSettings();") != std::string::npos, "a game begun past the offer on the title page: seen, and saved");
			int Begins = 0, Shuts = 0;
			for (size_t P = PickFn.find("S->OpenChapter(this"); P != std::string::npos; P = PickFn.find("S->OpenChapter(this", P + 1)) { ++Begins; const size_t C = PickFn.rfind("Close();", P); Shuts += C != std::string::npos && P - C < 40; }
			Check(Begins >= 6 && Shuts == Begins, "every row that begins a game closes the menu first, so none goes round it: " + std::to_string(Shuts) + " of " + std::to_string(Begins));
			Check(MenuCpp.find("bHindiStood = false; // (nobody has read this page)\n\t\t\tClose();") != std::string::npos, "the very first launch, which goes past the title page by itself, does not count");
			Check(!PicksAfterHindi(0.f) && !PicksAfterHindi(0.39f) && PicksAfterHindi(HindiRowGoneCalm) && PicksAfterHindi(1000.f), "no row is picked for 0.4 s after the offer's row went");
			Check(PickFn.find("bHindiStood = false; HindiGoneFor = 0.f;") != std::string::npos && PickFn.find("if (!LGCore::PicksAfterHindi(HindiGoneFor)) return;") != std::string::npos && TapFn.find("|| !LGCore::PicksAfterHindi(HindiGoneFor)) return;") < TapFn.find("Rows()") && MenuCpp.find("HindiGoneFor += FMath::Min(") != std::string::npos, "the second half of a double tap opens nothing, by finger or key");
			const std::string DownFn = Fn("FReply ULGMenuWidget::NativeOnTouchStarted(");
			Check(DownFn.find("if (!LGCore::PicksAfterHindi(HindiGoneFor)) return FReply::Handled();") < DownFn.find("TouchesHere.Add("), "nor a finger that comes down in those 0.4 s and lifts after them");
			{
				FPlateFingers Fingers;
				Fingers.Down(0);
				Check(Fingers.Up(0) && !Fingers.Up(0), "a finger down and up on the plate is one yes");
				Fingers.Down(0); Fingers.Down(1);
				Fingers.Left(0);
				Check(!Fingers.Up(0) && Fingers.Up(1), "one that slid off is forgotten: a later touch of its number, lifted on the plate, is no yes; the other finger's is");
				const std::string PlateCpp = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGHindiPlate.cpp");
				Check(PlateCpp.find("::NativeOnMouseLeave(") != std::string::npos && PlateCpp.find("Fingers.Left(static_cast<int32>(Event.GetPointerIndex()));") != std::string::npos && PlateCpp.find("if (!Fingers.Up(") != std::string::npos, "the plate asks these rules, and hears a finger leave");
			}
			int Asks = 0;
			for (const char* File : { "LGHUD.cpp", "LGMenu.cpp", "LGShivaRuntime.cpp", "LGMandirRuntime.cpp", "LGDarshanRuntime.cpp" })
			{
				const std::string Src = ReadFile(Root + "/LastGod/Source/LastGod/Private/" + File);
				for (size_t P = Src.find("LGCore::SubtitlesHindi(TCHAR"); P != std::string::npos; P = Src.find("LGCore::SubtitlesHindi(TCHAR", P + 1)) ++Asks;
				Check(Src.find("Line::IsHindi(") == std::string::npos, std::string(File) + " does not ask the phone's language past the player's choice");
			}
			Check(Asks == 1, "every line asks in one place (ULGHudWidget::SubtitlesInHindi): " + std::to_string(Asks));
		}
		Check(LGCore::SubtitleLine("Father", "Go!") == "Father:  Go!" && LGCore::SubtitleLine("", "The bell rings.") == "The bell rings.", "a line is drawn \"speaker:  words\", the narrator's words alone");
		Check(Hud.find("LGCore::SubtitlesHindi(") != std::string::npos && Hud.find("LGCore::SubtitlesHindiFile") != std::string::npos && Hud.find("LGCore::SubtitleLine(") != std::string::npos, "the HUD draws them (lg.SubtitleLang, the device's language, the Mukta face)");
	}
	Group = "android libraries";
	{
		// (Play Console: androidx.activity 1.1.0 and androidx.fragment 1.2.0 outdated)
		const std::string Upl = ReadFile(Root + "/LastGod/Source/LastGod/LastGod_UPL.xml");
		for (const char* Dep : { "androidx.activity:activity:1.11.0", "androidx.fragment:fragment:1.8.9", "androidx.appcompat:appcompat:1.7.1", "com.google.android.gms:play-services-auth:21.4.0" })
			Check(Upl.find(std::string("implementation '") + Dep + "'") != std::string::npos && Upl.find(std::string("force '") + Dep + "'") != std::string::npos, std::string("the build adds and forces ") + Dep);
		const std::string Guard = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGCameraGuard.cpp");
		Check(Guard.find("if (Subject->FindComponentByClass<ULGBossLook>()) { bFaceView = false; return false; }") != std::string::npos, "a boss standing in a scene keeps the keyed shot of the two of them");
		Check(Guard.find("Speaker == Arin ? SpeakerBox.IsValid && H.Z - SpeakerBox.Min.Z < 55.f : H.Z - Speaker->GetActorLocation().Z < 80.f") != std::string::npos && Guard.find("if (bSpeakerLying)") != std::string::npos && Guard.find("Across.RotateAngleAxis(Yaw, FVector::UpVector) * 170.f + Axis * 40.f + FVector(0.f, 0.f, 55.f)") != std::string::npos, "a speaker lying down gets a low two-shot from where he and Arin are");
	}
	Group = "round 29";
	{
		const std::string Hud = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGHUD.cpp");
		Check(Hud.find("MarkerDot = MakeImage(") != std::string::npos && Hud.find("TEXT(\"%d m\")") != std::string::npos, "an on-screen waypoint over the goal with its distance");
		Check(Hud.find("const float BarH = LGTouch::IsOn() ? 0.f : FMath::Max(92.f, SubH) * Cine;") != std::string::npos, "the letterbox grows to hold a long spoken line (and is gone on a phone: it cut the demon in half)");
		// (the rows come from LGCore::ToastY: 176 / 150 and 56 / 40 apart as before, lower under a tall line: LGWireTests)
		Check(Hud.find("LGTouch::IsOn() ? 24 : 16, FVector2D(0.5f, 0.f), FVector2D(0.f, LGCore::ToastY(LGTouch::IsOn(), I, 0.f))") != std::string::npos
			&& LGCore::ToastY(true, 0, 0.f) == 176.f && LGCore::ToastY(false, 0, 0.f) == 150.f && LGCore::ToastY(true, 1, 0.f) - LGCore::ToastY(true, 0, 0.f) == 56.f && LGCore::ToastY(false, 1, 0.f) - LGCore::ToastY(false, 0, 0.f) == 40.f,
			"hints 24 on a phone, 56 apart, under a spoken line at the top");
		const std::string Mgr = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGCameraManager.cpp");
		// (LGUE3::SweepLens, the camera's sweep that passes the see-through props, LGCore/LGCamSteady.h 14)
		Check(Mgr.find("SweepLens(GetWorld(), Hit, Focus, POV.Location") != std::string::npos, "a lens the camera manager moved comes in front of walls");
		Check(Mgr.find("++SceneFrames;") < Mgr.find("POV.Rotation.Roll = 0.f;"), "a scene camera's roll is logged before it is taken out");
		const std::string Perf = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGPerf.cpp");
		Check(Perf.find("scene_frames,scene_raw_pitch_min,scene_raw_roll_max") != std::string::npos, "the perf log has the scene camera's own pitch and roll");
		const std::string Chap = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGChapter.cpp");
		Check(Chap.find("PC->SetViewTarget(Cam);") != std::string::npos, "a scene's kind of camera is looked through under the loading gate");
		{
			const size_t Seq = Chap.find("void ALGChapterDirector::PlaySequence(");
			const size_t Drop = Chap.find("Queue.Reset();", Seq);
			Check(Seq != std::string::npos && Drop != std::string::npos && Drop < Chap.find("CutsceneLeft = static_cast<float>(Seconds);", Seq), "1.0.41: in-play lines still waiting are dropped when a scene starts (no knot line over the next fight)");
			{
				const std::string FaceSrc = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGFaceComponent.cpp");
				Check(FaceSrc.find("Face::Talk(State, bVoiced, Now, bVoiced ? LipFor(L->Voice) : nullptr);") != std::string::npos, "1.0.41: the jaw follows the line's own voice track, only while it plays");
				Check(FaceSrc.find("State.TalkStart >= 0.0 && State.TalkTrack && Mesh->WasRecentlyRendered") != std::string::npos, "1.0.41: a voiced line drives Arin's face in play too");
				Check(FaceSrc.find("LipGate,%s") != std::string::npos && FaceSrc.find("TickOtherSpeaker") != std::string::npos, "1.0.41: every speaker's jaw is measured (LipGate) and people and bosses talk");
				Check(ReadFile(Root + "/LastGod/Source/LastGod/Private/LGFoes.cpp").find("ULGFaceComponent::SpeechJaw(GetWorld(), TEXT(\"Mardun\"))") != std::string::npos, "1.0.41: Mardun's jaw follows his voice");
				Check(ReadFile(Root + "/LastGod/Source/LastGod/Private/LGChapter.cpp").find("bAtBoss && bHaveDrownedAt && !bRelToo") != std::string::npos, "1.0.41: a scene speaker with a rel place stands there, in front of Arin and the lens, not where the boss fell (Mardun's face, not the back of his head)");
				{
					const std::string Sv = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGSave.cpp"), Tu = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGTutorial.cpp");
					const size_t A = Sv.find("#if UE_BUILD_SHIPPING"), B = Tu.find("#else\n\t// (a store build's only automated run");
					Check(A != std::string::npos && Sv.find("devBenchmark=", A) < Sv.find("#else", A) && B != std::string::npos && Tu.find("devBenchmark=", B) != std::string::npos,
						"1.0.41: a store build's benchmark (Benchmark.txt appends devBenchmark=) still skips the tutorial and keeps to the bots' save slot");
				}
			}
		}
		const std::string Upl = ReadFile(Root + "/LastGod/Source/LastGod/LastGod_UPL.xml");
		for (const char* Dep : { "androidx.concurrent:concurrent-futures:1.3.0", "androidx.loader:loader:1.2.0", "androidx.vectordrawable:vectordrawable:1.2.0", "androidx.tracing:tracing:1.3.0" })
			Check(Upl.find(std::string("force '") + Dep + "'") != std::string::npos, std::string("the build forces ") + Dep);
	}
	Group = "round 30";
	{
		const std::string Mode = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGGameMode.cpp");
		Check(Mode.find("if (Stage == ELGStage::Father && JsDist(P, Well) < 3.0 && !AnyFoeAlive(3000.f)) { BeginStage(ELGStage::Awakening); return true; }") != std::string::npos, "USE at the well starts the father's scene");
		// (the walk's start is one case of LGCore::Flow::FatherSceneDue, Tests/LGFlowTests.cpp)
		Check(Mode.find("const bool bNear = JsDist(Hero->GetActorLocation(), Well) < 2.0;") != std::string::npos && Mode.find("LGCore::Flow::FatherSceneDue(CVarRaidWonFlow.GetValueOnGameThread() != 0, bNear,") != std::string::npos && Mode.find("bNear ? TEXT(\"by proximity\")") != std::string::npos, "and within 2 m it starts by itself");
		Check(Mode.find("NSLOCTEXT(\"LastGod\", \"Burn\", \"F · Burn the thorn seal\")") != std::string::npos, "the thorn seal has a prompt in FIRE's reach");
		const std::string Tut = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGTutorial.cpp");
		Check(Tut.find("void ULGTutorialSubsystem::Abort()\n{\n\tif (ALGCharacter* A = Arin()) A->SetPreferPull(false);") != std::string::npos && Mode.find("if (Tutorial && NewStage != ELGStage::Attack) Tutorial->Abort();") != std::string::npos, "leaving the raid clears the Pull lesson's hold on the USE button (no soft-lock at the well)");
		const std::string Hud = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGHUD.cpp");
		Check(Hud.find("FMath::Lerp(Toast.Color, FLinearColor::White, 0.35f)") != std::string::npos, "hints are bright enough to read on a dark sky");
		Check(Hud.find("const bool bTop = Cine <= 0.5f && LGTouch::IsOn();") != std::string::npos, "a line spoken in play stands at the top centre on a phone");
		const std::string Guard = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGCameraGuard.cpp");
		Check(Guard.find("Line->Text.Contains(TEXT(\"still my son\"))") != std::string::npos, "a close-up for the father's last line");
	}
	Group = "round 31";
	{
		const std::string Guard = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGCameraGuard.cpp");
		Check(Guard.find("POV.Rotation = FRotationMatrix::MakeFromXZ(View, Up).Rotator();") != std::string::npos && Guard.find("LGUE3::GSceneRollAllowed = true;") != std::string::npos, "a lying face's close-up is turned upright on the screen");
		Check(Guard.find("if (!Speaker && Line && Line->Speaker.IsEmpty() && D->GetCutName() == TEXT(\"LS_C1_Awakening\"))") != std::string::npos && Guard.find("Side3.RotateAngleAxis(Yaw, FVector::UpVector) * 700.f") != std::string::npos && Guard.find("FC = M->GetWellWorld()") != std::string::npos, "the narration over the fallen father is a wide shot of the two of them (the well when his body is not found)");
		Check(Guard.find("Line == NarrLine") != std::string::npos, "held for its line (no flicker)");
		Check(Guard.find("POV.Rotation = (H - Pick).Rotation();\n\t\t\tPOV.Rotation.Roll = 0.f;") != std::string::npos, "the father's first line: a profile of his face, no roll, whatever the clear-line test says");
		const std::string Mgr = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGCameraManager.cpp");
		Check(Mgr.find("const bool bRollOk = LGUE3::GSceneRollAllowed &&") != std::string::npos && Mgr.find("LGUE3::GSceneRollAllowed = false;") != std::string::npos, "that one roll is allowed in a scene only, for one frame at a time");
	}
	Group = "round 33";
	{
		const std::string Mode = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGGameMode.cpp");
		Check(Mode.find("if (Stage == ELGStage::Attack && !AnyFoeAlive(4000.f)) BeginStage(ELGStage::Father);") != std::string::npos, "the raid is over only when no raider is alive within 40 m (the practice's raiders included)");
		Check(Mode.find("bNear, FatherCalm, AnyFoeAlive(3000.f), Hero->IsCinematic(),") != std::string::npos && Mode.find("JsDist(P, Well) < 3.0 && !AnyFoeAlive(3000.f)) { BeginStage(ELGStage::Awakening)") != std::string::npos, "neither the walk nor USE starts the father's scene with a foe alive nearby");
		const std::string Guard = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGCameraGuard.cpp");
		Check(Guard.find("KeyLight(Speaker, Eye, POV, Dt);") != std::string::npos && Guard.find("const FVector Aim = Eye - Crown * 14.f;") != std::string::npos, "the close-up is lit and framed above the bottom bar");
		Check(Guard.find("(!Line && NarrLine && D->GetCutName() == TEXT(\"LS_C1_Awakening\"))") != std::string::npos && Guard.find("if (!bWasCine) NarrLine = nullptr;") != std::string::npos, "the narration's view is held to the scene's end and forgotten by the next scene");
	}
	Group = "scene headroom";
	{
		const float TanV = 0.36f; // ~40 degrees of vertical view
		Check(HeadroomTilt(0.30f, TanV) == 0.f && HeadroomTilt(0.5f, TanV) == 0.f, "eyes already a third down: no tilt");
		const float T = HeadroomTilt(0.f, TanV);
		Check(T > 5.f && T < 7.f, "eyes at the middle: about 6 degrees down to lift them a third up");
		Check(HeadroomTilt(-0.9f, TanV) == HeadroomMaxTilt, "eyes at the bottom: at most 14 degrees");
		Check(HeadroomTilt(0.f, 0.f) == 0.f, "no view, no tilt");
		const std::string Guard = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGCameraGuard.cpp");
		Check(Guard.find("LGCore::HeadroomTilt(") != std::string::npos, "the scene camera uses the tested rule");
	}
	Group = "near-lens occluders";
	Check(IsNearLensOccluder(15.f, 15.f, 120.f, 122.f, 0.f), "a fence post right in front of the lens is hidden");
	Check(IsNearLensOccluder(200.f, 8.f, 40.f, 205.f, 0.f), "a low thin rail is hidden");
	Check(!IsNearLensOccluder(300.f, 30.f, 200.f, 365.f, 0.f), "a wall's logs stay (a hole in a cabin is worse)");
	Check(!IsNearLensOccluder(40.f, 40.f, 40.f, 70.f, 0.95f), "not a floor");
	Check(!IsNearLensOccluder(70.f, 70.f, 500.f, 510.f, 0.f), "nothing over 4.5 m");
	{
		const std::string Guard = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGCameraGuard.cpp");
		Check(Guard.find("LGCore::IsNearLensOccluder(") != std::string::npos, "the camera guard uses the tested rule");
	}
	Group = "hud readability";
	{
		const std::string Hud = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGHUD.cpp");
		const size_t Make = Hud.find("UTextBlock* ULGHudWidget::MakeText(");
		const size_t Outline = Hud.find("Font.OutlineSettings.OutlineSize = LGTouch::IsOn() ? 3 : 1;");
		Check(Make != std::string::npos && Outline != std::string::npos && Outline > Make && Outline < Hud.find("TSharedRef<SWidget> ULGHudWidget::RebuildWidget()"), "every HUD text has a dark outline (made in MakeText)");
		Check(Hud.find("const FVector2D Pos = TS->GetPosition()") != std::string::npos && Hud.find("if (!S->GetPosition().Equals(Pos, 0.5f)) S->SetPosition(Pos);") != std::string::npos, "a text's plate follows its text, touched only when it moved");
		Check(Hud.find("Subtitle->SetWrapTextAt(") != std::string::npos, "subtitles wrap");
		const std::string Touch = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGTouch.cpp");
		Check(Touch.find("hud:%s") != std::string::npos, "the touch bot checks HUD against HUD");
		const std::string Eng = ReadFile(Root + "/LastGod/Config/DefaultEngine.ini");
		Check(Eng.find("bUseDisplayCutout=True") != std::string::npos, "the game draws under a punch-hole (no black strip down one side)");
	}
	Group = "phone draw distance";
	// (things vanish. The rule is what is seen now: nothing goes before it stands under a share of the picture's
	// height, whatever its size and the phone's scale)
	{
		const float HalfTall = std::tan(26.f * 3.14159265f / 180.f);
		auto Stands = [HalfTall](float Radius, float Share, float Scale) { return 100.f * Radius / (PhoneDrawDistance(Radius, Share, Scale) * Scale * HalfTall); };
		for (const float Radius : { 20.f, 40.f, 99.f, 100.f, 299.f, 300.f, 500.f, 799.f })
			for (const float Scale : { 0.4f, 0.55f, 0.8f, 1.f })
				Check(std::abs(Stands(Radius, 2.f, Scale) - 2.f) < 0.01f && std::abs(Stands(Radius, 4.f, Scale) - 4.f) < 0.01f, "a prop goes where it stands at the share of the picture, at every size and view scale (" + std::to_string(Radius) + ")");
		Check(PhoneDrawDistance(100.f, 2.f) > 10000.f && PhoneDrawDistance(300.f, 2.f) > 30000.f, "at 2 per cent a crate of 1 m is drawn past 100 m, a cart of 3 m past 300 m");
		Check(PhoneDrawDistance(299.f, 2.f) < PhoneDrawDistance(300.f, 2.f) && PhoneDrawDistance(300.f, 2.f) < 1.01f * PhoneDrawDistance(299.f, 2.f), "no step from one size to the next");
	}
	Check(PhoneDrawDistance(900.f, 2.f) == 0.f && PhoneDrawDistance(800.f, 4.f) == 0.f && PhoneDrawDistance(0.f, 2.f) == 0.f && PhoneDrawDistance(40.f, 0.f) == 0.f, "the ground, cliffs and big buildings are always drawn (and everything at a share of 0)");
	{
		const std::string Ini = ReadFile(Root + "/LastGod/Config/DefaultDeviceProfiles.ini");
		const size_t At = Ini.find("[Android_LowEnd DeviceProfile]"), End = Ini.find("DeviceProfile]", At + 40);
		const std::string Low = At == std::string::npos ? "" : Ini.substr(At, End - At);
		auto Set = [&Low](const std::string& Name) { const size_t P = Low.find("\n+CVars=" + Name + "="); return P == std::string::npos ? -1.f : std::stof(Low.substr(P + 9 + Name.size())); };
		const float Share = Set("lg.CullShare"), Scale = Set("r.ViewDistanceScale");
		float Sooner = 0.f;
		for (float R = 38.f; R < AlwaysDrawnRadius; R += 0.5f)
			if (PhoneDrawDistance(R, Share, Scale) < (R < 100.f ? 3500.f : R < 300.f ? 7000.f : 14000.f)) Sooner = R;
		Check(Share == 4.f && Scale > 0.f && Sooner == 0.f, "the weak Android tier: 4 per cent, and nothing over 0.38 m of radius goes sooner than in 1.0.48 (share " + std::to_string(Share) + ", sooner at " + std::to_string(Sooner) + ")");
		Check(std::abs(PhoneDrawDistance(100.f, Share, Scale) * Scale - 5126.f) < 10.f && std::abs(PhoneDrawDistance(300.f, Share, Scale) * Scale - 15377.f) < 20.f, "there a crate of 1 m is drawn to 51 m, a cart of 3 m to 154 m");
		// two of its child profiles take the same; the weakest group (Android_LowEnd_MaliG5x: Mali-G52 and the like) 6,
		// and now the small PowerVR phones
		int Lines = 0;
		for (size_t P = Ini.find("\n+CVars=lg.CullShare="); P != std::string::npos; P = Ini.find("\n+CVars=lg.CullShare=", P + 1)) ++Lines;
		const size_t W0 = Ini.find("[Android_LowEnd_MaliG5x DeviceProfile]"), W1 = W0 == std::string::npos ? W0 : Ini.find("\n[", W0 + 1);
		const std::string Weak = W0 == std::string::npos ? "" : Ini.substr(W0, W1 - W0);
		const size_t R0 = Ini.find("[Android_LowEnd_PowerVR DeviceProfile]"), R1 = R0 == std::string::npos ? R0 : Ini.find("\n[", R0 + 1);
		const std::string Rogue = R0 == std::string::npos ? "" : Ini.substr(R0, R1 - R0);
		Check(Lines == 7 && Weak.find("\n+CVars=lg.CullShare=6\n") != std::string::npos && Rogue.find("\n+CVars=lg.CullShare=6\n") != std::string::npos, "the share of the weakest group, of the small PowerVR phones and of the older middle Mali is the only one that is not 4 per cent");
		// the engine's low and middle classes take the low end's 4 as well, not an iPhone's 2, and draw what Arin uses
		// at least as far as 1.0.48 did
		for (const char* Name : { "Android_Low", "Android_Mid" })
		{
			const size_t A0 = Ini.find("[" + std::string(Name) + " DeviceProfile]"), A1 = A0 == std::string::npos ? A0 : Ini.find("\n[", A0 + 1);
			const std::string Own = A0 == std::string::npos ? "" : Ini.substr(A0, A1 - A0);
			Check(Own.find("\n+CVars=lg.CullShare=4\n") != std::string::npos && Own.find("\n+CVars=lg.CullKeepUsed=1\n") != std::string::npos, std::string(Name) + ": 4 per cent, and what Arin uses as far as in 1.0.48");
		}
		for (const float Base : { 0.4f, 0.6f })
		{
			float Gone = 0.f;
			for (float R = 42.f; R < AlwaysDrawnRadius; R += 0.5f)
				if (PhoneDrawDistance(R, 4.f, Base) < (R < 100.f ? 3500.f : R < 300.f ? 7000.f : 14000.f)) Gone = R;
			Check(Gone == 0.f, "the low and the middle class at a view scale of " + std::to_string(Base) + ": nothing of 0.42 m or more goes sooner than in 1.0.48 (" + std::to_string(Gone) + ")");
			Check(PhoneDrawDistance(300.f, 4.f, Base) * Base < 15400.f, "a cart of 3 m to 154 m there, not to 307 m");
		}
		// the smallest props, and a sliver just over 1 m where the old table stepped
		std::string Bad;
		for (float R = 20.f; R < AlwaysDrawnRadius; R += 0.5f)
			if (PhoneDrawDistance(R, 6.f, Scale) < (R < 100.f ? 3500.f : R < 300.f ? 7000.f : 14000.f) && !(R < 57.f || (R >= 100.f && R < 114.f))) Bad += " " + std::to_string(static_cast<int>(R));
		Check(Bad.empty(), "the weakest group: only props under 0.57 m of radius, and of 1.0 to 1.14 m, go sooner than in 1.0.48 (and:" + Bad + ")");
		Check(std::abs(PhoneDrawDistance(100.f, 6.f, Scale) * Scale - 3417.f) < 10.f && std::abs(PhoneDrawDistance(300.f, 6.f, Scale) * Scale - 10251.f) < 20.f && PhoneDrawDistance(800.f, 6.f, Scale) == 0.f, "there a crate of 1 m is drawn to 34 m, a cart of 3 m to 102 m, the cliffs and big buildings always");
	}
	Check(PhoneShadowless(30.f) && !PhoneShadowless(120.f), "only the smallest props lose their shadow");
	Check(!PhoneShadowless(40.f, true) && !PhoneShadowless(55.f, true) && PhoneShadowless(12.f, true) && PhoneShadowless(40.f), "a pot keeps its shadow on a phone (it stands alone on open ground), its shards do not");
	{
		const std::string Perf = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGPerf.cpp"), RigH = ReadFile(Root + "/LastGod/Source/LastGod/Public/LGCameraRig.h");
		Check(RigH.find("float Fov = 52.f;") != std::string::npos && PlayLensTall == 52.f, "the share is measured through the game's own lens");
		Check(Perf.find("D = LGCore::PhoneDrawDistance(R, Share, Scale);") != std::string::npos && Perf.find("const float D = PropDrawDistance(C, Share, Scale);") != std::string::npos && Perf.find("PostLoadMapWithWorld.AddUObject(this, &ULGPerfSubsystem::CullForPhone)") != std::string::npos, "each map on a phone gets the draw distances as it loads");
		Check(Perf.find("Cut.View == 0 && !FMath::IsNearlyEqual(Scale, CullScale)") != std::string::npos && Perf.find("PropDrawDistance(C.Get(), Share, CullScale)") != std::string::npos, "and again when Settings change how far the engine draws, not on the governor's cut");
		Check(Perf.find("PhoneShadowless(R, C->GetOwner()->IsA<ALGBreakable>())") != std::string::npos, "and the phone's pass asks whether it is a pot");
		Check(Perf.find("Ow->IsA<APawn>()") != std::string::npos, "never on Arin's or a foe's own gear");
		Check(Perf.find("L.ViewDistanceQuality = FMath::Max(0, Base - Cut.View);") != std::string::npos, "the governor's view cut is applied");
		// part 8's shade ends softly over its last third. The engine's profile for iPhone and iPad multiplies
		// that share by 2.5: there the shade was thin from 10 m of its 40 on
		Check(std::abs(4000.f * (1.f - 2.5f * ShadeSoftEnd(0.3f, 2.5f)) - 2800.f) < 1.f && ShadeSoftEnd(0.3f, 1.f) == 0.3f, "a look's soft end of the shade begins at the same metre on an iPhone (engine: times 2.5) as on Android (times 1)");
		Check(ShadeSoftEnd(0.3f, 0.f) == 0.3f && ShadeSoftEnd(0.3f, 0.1f) == 1.f, "no factor known: as the look says it; never more than the whole reach");
		const std::string LookCpp = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGLookSubsystem.cpp");
		const size_t Suns = LookCpp.find("ApplyComponent(TEXT(\"Sun\"), Sunlight);"), Soft = LookCpp.find("Sunlight->ShadowDistanceFadeoutFraction = LGCore::ShadeSoftEnd(");
		Check(Suns != std::string::npos && Soft != std::string::npos && Suns < Soft && LookCpp.find("(*SunJ)->HasField(TEXT(\"ShadowDistanceFadeoutFraction\"))") != std::string::npos
			&& LookCpp.find("TEXT(\"r.Shadow.CSMShadowDistanceFadeoutMultiplier\")") != std::string::npos, "and the look asks the engine for its factor, after the sun is set, only where the look states the share itself");
		const std::string Scal = ReadFile(Root + "/LastGod/Config/Android/AndroidScalability.ini");
		Check(Scal.find("r.Shadow.CSM.MaxMobileCascades=1") != std::string::npos, "low and medium shadows draw one cascade on a phone");
	}
	// each prop is measured once, as it stands when the map starts. What play shows, carries or lets grow later stands hidden then, or next to
	// nothing: the flame in his hand went at 2 to 3 m on the weak phones, and the lens is never that near to it; the flame on the gate's chain at 5 m
	{
		Check(!PhoneMeasures(5.93f, false) && !PhoneMeasures(6.87f, false) && !PhoneMeasures(0.09f, true) && !PhoneMeasures(0.f, true), "a small piece that is hidden, or has no size yet, is not measured by how it stands as the map starts");
		Check(PhoneMeasures(5.93f, true) && PhoneMeasures(29.f, true) && PhoneMeasures(30.f, false) && PhoneMeasures(60.f, false), "a small one that is shown is, and a bigger one shown or not");
		const std::string Src = Root + "/LastGod/Source/LastGod/Private/", Perf = ReadFile(Src + "LGPerf.cpp");
		const size_t C0 = Perf.find("void ULGPerfSubsystem::CullForPhone("), C1 = C0 == std::string::npos ? C0 : Perf.find("\n}\n", C0);
		const std::string Cull = C1 == std::string::npos ? "" : Perf.substr(C0, C1 - C0);
		const bool bAsks = Cull.find("if (LGCore::PhoneMeasures(R, bShown)) { C->SetCullDistance(D); Culled.Add(C); }") != std::string::npos && Cull.find("else { C->SetCullDistance(LGCore::UsedDrawDistance(R, D)); ++Later; }") != std::string::npos;
		const bool bKept = Perf.find("TEXT(\"lg.CullKeepUsed\"), 1,") != std::string::npos;
		Check(bAsks, "each map asks it of every prop, and what is not measured is drawn as far as what he uses, and left alone when Settings change");
		Check(Cull.find("bShown = C->Mobility != EComponentMobility::Movable || !(C->GetOwner()->IsHidden() || !C->GetVisibleFlag() || C->bHiddenInGame);") != std::string::npos, "what cannot move is measured though it is hidden: a Continue in the drum yard finds the village put away, 170 small props of it");
		// how far one is drawn, cm from the lens, by the runtime's own steps and its own default (the profiles of 4 and 6 per cent set
		// lg.CullKeepUsed themselves: LGTierRulesTests). bPlain: a plain mesh of the map
		auto Drawn = [bAsks, bKept](float R, bool bPlain, bool bShown, float Share, float Scale)
		{
			float D = PhoneDrawDistance(R, Share, Scale);
			if ((bKept || Share > 2.f) && !bPlain) D = UsedDrawDistance(R, D);
			if (bAsks && !PhoneMeasures(R, bShown)) D = UsedDrawDistance(R, D);
			return D * Scale;
		};
		// (the shares and view scales of the profiles: iPhones and good Androids, the low end, its weakest group, the low and the middle class; and Settings' lowest)
		// (the shares and view scales of the profiles: iPhones and good Androids, the low end, its weakest group, the low and the middle class; and Settings' lowest)
		struct FPhone { float Share, Scale; };
		const FPhone Phones[] = { { 2.f, 1.f }, { 2.f, 0.8f }, { 2.f, 0.6f }, { 2.f, 0.4f }, { 4.f, 0.55f }, { 6.f, 0.55f }, { 4.f, 0.6f }, { 4.f, 0.4f } };
		auto Least = [&](float R, bool bPlain, bool bShown) { float L = 1e9f; for (const FPhone& P : Phones) L = std::min(L, Drawn(R, bPlain, bShown, P.Share, P.Scale)); return L; };
		// what C++ builds hidden, or next to nothing: the lines that do it, its radius, and the lens up to 12 m from it when it is to be seen
		struct FLater { const char* File; const char* Built; float R; bool bShown; const char* What; };
		for (const FLater& Part : { FLater{ "LGPuzzle.cpp", "FVector(0.1f), false);\n\t\tFlame->SetVisibility(false);", 5.f, false, "the flame that climbs the chain at the mountain gate" },
			FLater{ "LGPuzzleBook.cpp", "Lean->SetRelativeScale3D(FVector(0.001f));", 0.09f, true, "the icicle of the riddle's first hint" } })
			Check(ReadFile(Src + Part.File).find(Part.Built) != std::string::npos && Least(Part.R, false, Part.bShown) >= 1200.f, std::string(Part.What) + " is drawn from 12 m on every phone (" + std::to_string(Least(Part.R, false, Part.bShown) / 100.f) + " m)");
		// what he uses, with the default the code has: a tithe lantern's flame is 5.5 cm of radius, its halo 8.7
		std::string Short;
		for (float R = 5.f; R <= 30.f; R += 0.5f) for (const FPhone& P : Phones) if (Short.empty() && Drawn(R, false, true, P.Share, P.Scale) < 3500.f * P.Scale - 0.1f) Short = std::to_string(R) + " cm of radius at " + std::to_string(P.Share) + " per cent: " + std::to_string(Drawn(R, false, true, P.Share, P.Scale) / 100.f) + " m";
		Check(Short.empty(), "a small piece he uses keeps 1.0.48's 35 m on every phone, before its view scale; not: " + Short);
		// and nothing else is drawn farther for it: a plain mesh that is shown, or is bigger, goes where its share says
		bool bSame = true;
		for (float R = 1.f; R < 900.f; R += 0.5f) for (const FPhone& P : Phones) bSame = bSame && Drawn(R, true, true, P.Share, P.Scale) == PhoneDrawDistance(R, P.Share, P.Scale) * P.Scale && (R < SmallPiece || Drawn(R, true, false, P.Share, P.Scale) == PhoneDrawDistance(R, P.Share, P.Scale) * P.Scale);
		Check(bSame, "the scenery goes where it went");
	}
	Group = "button names";
	for (const char* L : { "her eye opens: give the ember into it", "a seam of stolen light glows: tear it out", "her ledger opens: tear a name from it", "his link pulls taut in the dark: tether pull",
		"hook the far post and swing", "a ravine: hook the burned trunk and drag it across", "mardun, the drowned king. when the chain in his chest glows blue, hook it" })
		Check(PhoneButtonForE(L) == "PULL", std::string("a boss window or a hook names PULL: ") + L);
	for (const char* L : { "knock", "enter the kiln", "light the hearth", "put the last coal in the hearth", "approach the shrine and touch the ember", "buy them at a burned stone", "speak to father", "talk to her" })
		Check(PhoneButtonForE(L) == "USE", std::string("a thing in reach names USE: ") + L);
	// (the mandir's and the sthan's lines name USE, the button he holds there)
	for (const char* M : { "bow on the stone \xc2\xb7 hold e", "bow before mahadev \xc2\xb7 hold e", "ring the bell \xc2\xb7 e", "ring the bell at mahadev's sthan \xc2\xb7 e",
		"take the fire from the ember \xc2\xb7 e", "the wind took the flame. take the fire again \xc2\xb7 e", "lay your blades at the threshold \xc2\xb7 e" })
		Check(PhoneButtonForE(M) == "USE", std::string("the mandir names USE: ") + M);
	Group = "tutorial";
	{
		LessonState S;
		Check(NextLesson(ELesson::Wait, S) == ELesson::Wait, "the practice waits for the raid's scene");
		S.Time = 1.f;
		Check(NextLesson(ELesson::Wait, S) == ELesson::Combo, "then the combo");
		S.ComboCount = 2;
		Check(NextLesson(ELesson::Combo, S) == ELesson::Combo, "two hits are not yet a combo");
		S.ComboCount = 3;
		Check(NextLesson(ELesson::Combo, S) == ELesson::Pull, "three hits: on to the Tether Pull");
		S.PullsAt = 1; S.PullsLanded = 1;
		Check(NextLesson(ELesson::Pull, S) == ELesson::Pull, "the pull waits for a new pull to bite");
		S.PullsLanded = 2;
		Check(NextLesson(ELesson::Pull, S) == ELesson::Dodge, "a pull bites: on to the dodge");
		S.Rolls = 1; S.RollsAt = 0; S.bSlowed = false;
		Check(NextLesson(ELesson::Dodge, S) == ELesson::Dodge, "a roll with no blow coming teaches nothing");
		S.bSlowed = true;
		Check(NextLesson(ELesson::Dodge, S) == ELesson::Done, "a roll while the blow comes (time slowed): done");
		LessonState P; P.Slips = 1;
		Check(NextLesson(ELesson::Dodge, P) == ELesson::Done, "a perfect dodge: done");
		LessonState Z; Z.FoesAlive = 0;
		Check(NextLesson(ELesson::Combo, Z) == ELesson::Done && NextLesson(ELesson::Walk, Z) == ELesson::Walk, "the raid won ends the practice; the walk hint does not care");
		Check(LessonTimeout(ELesson::Pull) <= 20.f && LessonTimeout(ELesson::Combo) <= 30.f && LessonTimeout(ELesson::Dodge) <= 40.f, "no practice holds a player more than 20-35 s (45 s on the Tether Pull)");
		const std::string Tut = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGTutorial.cpp");
		Check(Tut.find("SetPreferPull(true)") != std::string::npos && Tut.find("BringRaiderIntoOpen()") != std::string::npos, "the Tether Pull practice: PULL always pulls, and a raider stands in the open");
		const std::string Touch = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGTouch.cpp");
		Check(Touch.find("bPrompt && !A->PrefersPull()") != std::string::npos, "the button reads PULL during that practice, never USE");
	}

	// the phone's words for every move's input
	Group = "phone words";
	Check(PhoneInput("L L H") == "LIGHT LIGHT HEAVY" && PhoneInput("hold Q + F") == "hold DODGE + FIRE" && PhoneInput("air E") == "air PULL" && PhoneInput("E (Undertow woken)") == "PULL (Undertow woken)", "keyboard letters become button names");
	for (const MoveSpec& M : Table.All())
	{
		std::istringstream Words(PhoneInput(M.Input));
		std::string Wd;
		bool bLetter = false;
		while (Words >> Wd) bLetter = bLetter || (Wd.size() == 1 && std::isupper(static_cast<unsigned char>(Wd[0])));
		Check(!bLetter && !PhoneInput(M.Input).empty(), M.Id + " input '" + M.Input + "' has no keyboard letter left on a phone: '" + PhoneInput(M.Input) + "'");
	}
	{
		// the pause menu's Move List and Upgrades pages go through the phone's words (they named keyboard keys)
		const std::string Menu = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGMenu.cpp");
		Check(Menu.find("*LGTouch::MoveInput(UTF8_TO_TCHAR(M.Input.c_str()))") != std::string::npos, "the pause menu's move list prints LGTouch::MoveInput");
		Check(Menu.find("LGTouch::Words(TEXT(\"\\nBuy them at a burned stone (E).\"))") != std::string::npos, "the Upgrades page's (E) goes through LGTouch::Words");
		Check(Menu.find("SetSize(HintText, bSoftHint ? FMath::RoundToInt(L.HintPt * 1.4f) : L.HintPt);") != std::string::npos && Menu.find("return CS > 0.f && CS < 0.99f;") != std::string::npos, "1.0.42: the touch footer is drawn 1.4x and brighter on a scaled-down backbuffer (the tablet's 0.75: OCR read the soft hint as overlapping rows)");
	}

	// ---- 8. the notices that ship with the game ----
	Group = "notices";
	{
		const std::string Notices = ReadFile(Root + "/THIRD_PARTY_NOTICES.md");
		Check(Notices.find("KawaiiPhysics") != std::string::npos && Notices.find("Copyright (c) 2019-2026 pafuhana1213") != std::string::npos, "the plugin and its copyright holder are named");
		Check(ReadFile(Root + "/LastGod/Plugins/KawaiiPhysics/LICENSE-MIT.txt").find("Permission is hereby granted") != std::string::npos, "and its licence lies beside it");
		// the menu's pages
		std::string All, Flat;
		for (const std::string& P : Pages(Notices, 3))
		{
			const size_t Lines = static_cast<size_t>(std::count(P.begin(), P.end(), '\n'));
			Check(Lines >= 1 && Lines <= 3 && P[0] != '\n' && (P.size() < 2 || P.compare(P.size() - 2, 2, "\n\n") != 0), "a page has 1..3 lines and no blank edge (" + std::to_string(Lines) + ")");
			for (char C : P) if (C != '\n') All += C;
		}
		for (char C : Notices) if (C != '\n' && C != '\f') Flat += C;
		Check(!Flat.empty() && All == Flat, "the pages together are the whole text, nothing dropped or repeated");
		Check(Pages("", 30).empty() && Pages("a\n\n\nb\n", 1).size() == 2 && Pages("a\nb\nc\n", 30).size() == 1, "paging corner cases");
		Check(Pages("a\n\f\nb\n", 30) == std::vector<std::string>({ "a\n", "b\n" }) && Pages("\f\na\n\f\n\f\n", 30) == std::vector<std::string>({ "a\n" }), "a form-feed line ends the page and is not shown");
		const std::string Game = ReadFile(Root + "/LastGod/Config/DefaultGame.ini");
		Check(Game.find("+DirectoriesToAlwaysStageAsUFS=(Path=\"Data\")") != std::string::npos, "Content/Data is staged whole (the notices ride in every package)");
	}

	// ---- 9. saves written by earlier builds still load whole ----
	Group = "old saves";
	{
		const std::string Saves = Root + "/Tests/saves/";
		const std::map<std::string, std::string> Props = SaveClassProps(ReadFile(Root + "/LastGod/Source/LastGod/Public/LGSave.h"), "ULGSaveGame");
		Check(Props.size() >= 12, "LGSave.h's save class read: " + std::to_string(Props.size()) + " properties");
		Check(Props.count("reached") && Props.at("reached") == "IntProperty", "the save class has Reached");
		for (const auto& Pr : Props) Check(Pr.second[0] != '?', "save property " + Pr.first + " has a type this test knows (" + Pr.second + ")");
		std::set<std::string> Expected;
		{
			std::istringstream In(ReadFile(Saves + "expected.txt"));
			std::string Line;
			while (std::getline(In, Line)) if (!Line.empty()) Expected.insert(Line);
		}
		Check(Expected.size() > 60, "Tests/saves/expected.txt read");
		int Compared = 0;
		for (const char* Name : { "layout-1.0.49-part11-complete.sav", "layout-1.0.50-part3-after-11.sav", "layout-1.0.51-part12-complete.sav" })
		{
			const std::string File = Name;
			const bool bBookTwo = File.rfind("layout-1.0.49", 0) == 0 || File.rfind("layout-1.0.5", 0) == 0;
			const SaveFile Sv = ReadSave(ReadFile(Saves + File));
			Check(Sv.bOk && Sv.Tags.size() >= 6, File + " reads to its end (" + std::to_string(Sv.Tags.size()) + " properties)");
			for (const auto& T : Sv.Tags)
			{
				std::string N = T.first;
				std::transform(N.begin(), N.end(), N.begin(), [](unsigned char C) { return static_cast<char>(std::tolower(C)); });
				Check(Props.count(N) && Props.at(N) == T.second.Type, File + ": " + T.first + " (" + T.second.Type + ") is still a save property of that type");
			}
			Check((Sv.Find("Reached") != nullptr) == bBookTwo, File + (bBookTwo ? " has its Reached" : " has no Reached, as no save before this round has"));
			const int Chapter = IntOf(Sv.Find("Chapter"), 1), Sap = IntOf(Sv.Find("Sap"));
			const std::string Cp = Sv.Find("Checkpoint") ? SaveReader{ Sv.Find("Checkpoint")->Value }.Str() : std::string();
			const std::vector<int> Frag = IntsOf(Sv.Find("Fragments")), Seg = IntsOf(Sv.Find("Segments"));
			const std::vector<std::string> Locked = StrsOf(Sv.Find("Locked"));
			const std::map<std::string, int> Levels = MapOf(Sv.Find("Levels"));
			std::vector<std::string> LevelList;
			for (const auto& L : Levels) LevelList.push_back(L.first + "=" + std::to_string(L.second));
			float Seconds = 0;
			if (const SaveTag* T = Sv.Find("PlaySeconds"); T && T->Value.size() == 4) std::memcpy(&Seconds, T->Value.data(), 4);
			const int Reached = ReachedOnLoad(IntOf(Sv.Find("Reached"), 1), Chapter);
			const int BookTwo = BookTwoReachedOnLoad(IntOf(Sv.Find("BookTwoReached")), Chapter, Cp, StrsOf(Sv.Find("CheckpointsSeen")));
			int To = 0;
			std::string ToCp;
			ContinueTarget(Chapter, Cp, To, ToCp);
			std::string Row = ContinueRow(Chapter, Cp);
			std::replace(Row.begin(), Row.end(), ' ', '_');
			const std::string Powers = std::string("undertow=") + (Sv.Find("bUndertow") && Sv.Find("bUndertow")->bTrue ? "1" : "0") + ",hearthbrand=" + (Sv.Find("bHearthbrand") && Sv.Find("bHearthbrand")->bTrue ? "1" : "0");
			std::vector<std::string> Lines = {
				"load.chapter " + std::to_string(Chapter), "load.reached " + std::to_string(Reached), "load.booktwo " + std::to_string(BookTwo), "load.checkpoint " + Cp, "load.sap " + std::to_string(Sap), "load.powers " + Powers,
				"load.seconds " + std::to_string(static_cast<int>(std::floor(Seconds))), "load.continue " + Row, "load.opens " + std::to_string(To) + "@" + (ToCp.empty() ? std::string("start") : ToCp),
				"restore.sap " + std::to_string(Sap), "restore.fragments " + Three(Frag), "restore.segments " + Three(Seg), "restore.levels " + Joined(LevelList),
				"restore.maxhealth " + std::to_string(static_cast<int>(MaxHealthWith(Seg.size() > 1 ? Seg[1] : 0))),
				"replay.slot.chapter 1", "replay.slot.reached " + std::to_string(ReachedAfter(Reached, Chapter, 1)), "replay.slot.booktwo " + std::to_string(BookTwoReachedAfter(BookTwo, 1, false)), "replay.slot.sap " + std::to_string(Sap), "replay.slot.powers " + Powers,
				"replay.sap " + std::to_string(Sap), "replay.fragments " + Three(Frag), "replay.segments " + Three(Seg), "replay.levels " + Joined(LevelList) };
			if (CarriesLockList(static_cast<int>(Locked.size()), static_cast<int>(Levels.size()), Sap))
			{
				Lines.push_back("restore.locked " + Joined(Locked));
				Lines.push_back("replay.locked " + Joined(Locked));
			}
			for (const std::string& L : Lines)
			{
				Check(Expected.count(File + " " + L) > 0, "expected.txt has '" + File + " " + L + "'");
				++Compared;
			}
			const int Kept = IsBookTwo(Chapter) ? Reached : Chapter;
			Check(ReachedAfter(Reached, Chapter, 1) >= Kept, File + ": replaying Chapter I keeps chapter " + std::to_string(Kept) + " reached");
			if (!bBookTwo) { Check(BookTwo == 0, File + ": no Book Two in it"); continue; }
			const int Done = File.find("part12") != std::string::npos ? 12 : 11;
			Check(BookTwo == Done + 1, File + ": part " + std::to_string(Done) + " finished, so part " + std::to_string(Done + 1) + " is open (" + std::to_string(BookTwo) + ")");
			Check(Cp != "complete" ? To == Chapter && ToCp == Cp : To == Done + 1 && ToCp == "last", File + ": Continue opens " + std::to_string(To) + " at \"" + ToCp + "\"");
			const std::map<std::string, std::string> Then = SaveClassProps(ReadFile(Done == 12 ? Root + "/LastGod/Source/LastGod/Public/LGSave.h" : Saves + (File.find("1.0.49") != std::string::npos ? "LGSave-1.0.49.h" : "LGSave-1.0.50.h")), "ULGSaveGame");
			Check(Sv.Tags.size() >= 32 && (Done == 12 || Sv.Tags.size() == Then.size()), File + ": every field of that build's save class is in it (" + std::to_string(Sv.Tags.size()) + ")");
		}
		std::printf("  old saves: %d lines of expected.txt recomputed from the files\n", Compared);
	}

	// ---- 10. the sound layer's rules ----
	Group = "audio";
	{
		// a fixed sequence of uniforms (a small LCG): every take used, never twice running, for 1 to 6 takes
		unsigned Seed = 12345u;
		auto U = [&Seed]() { Seed = Seed * 1103515245u + 12345u; return ((Seed >> 8) & 0xFFFF) / 65536.0; };
		for (int Takes = 1; Takes <= 6; ++Takes)
		{
			TakePicker P;
			std::vector<int> Used(Takes, 0);
			int Repeats = 0, Prev = -1, Bad = 0;
			for (int I = 0; I < 600; ++I)
			{
				const int T = P.Pick(Takes, U());
				if (T < 0 || T >= Takes) { ++Bad; continue; }
				++Used[T];
				if (T == Prev) ++Repeats;
				Prev = T;
			}
			const int Least = *std::min_element(Used.begin(), Used.end());
			Check(Bad == 0, "picker: takes in range for " + std::to_string(Takes));
			Check(Takes == 1 || Repeats == 0, "picker: no take twice running with " + std::to_string(Takes) + " takes, got " + std::to_string(Repeats));
			Check(Least >= 600 / Takes / 2, "picker: every take used over 600 picks with " + std::to_string(Takes) + " takes (least " + std::to_string(Least) + ")");
		}
		TakePicker Edge;
		Check(Edge.Pick(3, 0.0) == 0 && Edge.Pick(3, 0.0) == 1 && Edge.Pick(3, 0.9999999) == 2 && Edge.Pick(3, 1.5) == 1, "picker: the ends of U skip the last take");
		Check(TakePicker().Pick(0, 0.5) == -1, "picker: no takes, no pick");
		float Lo = 1e9f, Hi = -1e9f;
		for (int I = 0; I <= 1000; ++I) { const float J = PitchJitter(1.5f, I / 1000.0); Lo = std::min(Lo, J); Hi = std::max(Hi, J); }
		Check(Lo == -1.5f && Hi == 1.5f, "jitter: spans exactly +/- 1.5 semitones");
		Check(PitchJitter(-2.f, 0.75) == 1.f && PitchJitter(0.f, 0.3) == 0.f, "jitter: sign of the range ignored, zero range is zero");
		Check(VoiceCapAllows(5, 6) && !VoiceCapAllows(6, 6) && VoiceCapAllows(50, 0), "voice cap: 6 allows a 6th voice, not a 7th; 0 is no cap");
		Check(LandingTier(0.3f) == ELanding::None && LandingTier(0.6f) == ELanding::Soft && LandingTier(3.99f) == ELanding::Soft && LandingTier(4.f) == ELanding::Hard, "landing tiers at 0.6 m and 4 m");
		FootPlant Foot;
		const float Walk[] = { 0, 2, 8, 12, 7, 2.5f, 0, 1, 2.9f, 0.5f, 7, 10, 4, 1, 0 };
		int Plants = 0;
		for (float H : Walk) Plants += Foot.Update(H, true) ? 1 : 0;
		Check(Plants == 2, "foot plant: two lifts, two plants (jitter under the lift line is no step), got " + std::to_string(Plants));
		FootPlant Air;
		Air.Update(10.f, true);
		Check(!Air.Update(0.f, false) && !Air.Update(0.f, true), "foot plant: leaving the ground disarms (no step on landing from the foot alone)");
		Check(std::fabs(HitStopFloor(0.05f, 30.f) - 2.f / 30.f) < 1e-6f && HitStopFloor(0.09f, 30.f) == 0.09f && HitStopFloor(0.05f, 60.f) == 0.05f && HitStopFloor(0.05f, 0.f) == 0.05f && HitStopFloor(0.f, 30.f) == 0.f,
			"hit-stop floor: 0.05 s at 30 fps is 2 frames, longer ones and 60 fps unchanged");
		Check(IsKnownSurface("snow") && IsKnownSurface("wood") && !IsKnownSurface("grass"), "surfaces: the five of the step set");
	}

	Group = "review";
	{
		// (the shipped game's rule for when it asks a store for its rating card is not in this repository, Private/LGReviewOpen.cpp
		// stands in for it. What stays: the good moments are noted once each, and a one-time card held back comes later)
		const std::string Gm = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGGameMode.cpp"), Tu = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGTutorial.cpp"), Open = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGReviewOpen.cpp");
		const std::string Noted = "LGReview::GoodMoment(GetWorld(), UTF8_TO_TCHAR(LGCore::ReviewRule::RaidWon), false);";
		const size_t Trial = Gm.find("BeginStage(ELGStage::Trial);\n\t\t\t//"), Call = Gm.find(Noted);
		Check(Trial != std::string::npos && Call != std::string::npos && Call > Trial && Call - Trial < 600 && Gm.find("ReviewRule::RaidWon", Call + 90) == std::string::npos, "review: a raid won is noted once, when the father's scene has ended and the trial begins");
		Check(Gm.find("LGReview::GoodMoment(GetWorld(), TEXT(\"Chapter I won\"), true);") != std::string::npos, "review: Chapter I won is a good moment");
		const size_t Wait = Tu.find("if (!LGCore::ReviewRule::CardClearOfAsk(LGReview::SecondsSinceAsk())) return;"), Seen = Tu.find("Set->CardsSeen |= Bit;");
		Check(Wait != std::string::npos && Seen != std::string::npos && Wait < Seen, "review wiring: a card held back is not marked seen (it comes up later)");
		Check(LGCore::ReviewRule::CardClearOfAsk(1e9) && !Open.empty() && Open.find("RequestReview(") == std::string::npos && Open.find("bool IsPending() { return false; }") != std::string::npos, "review: the open stand-in asks no store and holds nothing back");
	}

	Group = "update";
	{
		using LGCore::UpdateRule;
		using F = UpdateRule::EFlow;
		Check(UpdateRule::Choose(UpdateRule::Available, 0, true, true) == F::Flexible, "update: the flexible flow by default");
		Check(UpdateRule::Choose(UpdateRule::Available, 3, true, true) == F::Flexible, "update: priority 3 stays flexible");
		Check(UpdateRule::Choose(UpdateRule::Available, 4, true, true) == F::Immediate && UpdateRule::Choose(UpdateRule::Available, 5, true, true) == F::Immediate, "update: priority 4 and 5 ask for the immediate flow");
		Check(UpdateRule::Choose(UpdateRule::Available, 4, true, false) == F::Flexible, "update: immediate not allowed falls back to flexible");
		Check(UpdateRule::Choose(UpdateRule::Available, 1, false, true) == F::None, "update: a low priority never forces the immediate flow when flexible is refused");
		Check(UpdateRule::Choose(UpdateRule::NotAvailable, 5, true, true) == F::None && UpdateRule::Choose(UpdateRule::Unknown, 5, true, true) == F::None, "update: nothing when no update is available");
		Check(UpdateRule::Choose(UpdateRule::InProgress, 0, true, true) == F::Immediate && UpdateRule::Choose(UpdateRule::InProgress, 0, true, false) == F::None, "update: an immediate update left mid-way resumes");
		Check(!UpdateRule::AskFlexibleAgain(0) && !UpdateRule::AskFlexibleAgain(2) && UpdateRule::AskFlexibleAgain(3) && UpdateRule::AskFlexibleAgain(-1), "update: a declined flexible download waits 3 launches");
	}

	Group = "poise";
	{
		using LGCore::Poise;
		using B = Poise::EBlow;
		Poise P; P.Reset(Poise::MaxFor(Poise::EArch::Raider));
		int Lights = 0; bool bBroke = false;
		while (!bBroke && Lights < 20) { bBroke = P.Apply(B::Light); ++Lights; P.Tick(0.4f); }
		Check(Lights == 6, "poise: a raider breaks on the 6th light blow (report: 5-6), got " + std::to_string(Lights));
		Poise H; H.Reset(Poise::MaxFor(Poise::EArch::Raider));
		Check(!H.Apply(B::Heavy) && H.Apply(B::Heavy) == false && H.Apply(B::Light), "poise: two heavies and a light break a raider (45)");
		Poise W; W.Reset(Poise::MaxFor(Poise::EArch::Wickeye));
		Check(!W.Apply(B::Light) && !W.Apply(B::Light) && W.Apply(B::Light), "poise: the Wickeye (24) breaks on 3 light blows");
		Poise R; R.Reset(45.f); R.Apply(B::Light); R.Tick(2.4f);
		Check(R.Value < 45.f, "poise: no refill before 2.5 s"); R.Tick(0.2f);
		Check(R.Value == 45.f, "poise: full again 2.5 s after the last blow");
		Poise Kb; Kb.Reset(45.f); for (int I = 0; I < 6; ++I) Kb.Apply(B::Light);
		Check(Kb.IsBroken() && !Kb.Apply(B::Light), "poise: blows while broken do not break it again");
		Kb.Tick(1.0f); Check(Kb.IsBroken(), "poise: broken for 1.6 s"); Kb.Tick(0.7f);
		Check(!Kb.IsBroken() && Kb.Value == 45.f, "poise: full again when the break ends (mashing cannot hold it at 0)");
		Check(!Poise::Interrupts(B::Light, false, false, true, false) && !Poise::Interrupts(B::Heavy, false, false, true, false), "poise: a wind-up carries through light and heavy blows while poise holds");
		Check(Poise::Interrupts(B::Light, true, false, true, false) && Poise::Interrupts(B::Parry, false, false, true, false), "poise: the breaking blow and a parry interrupt");
		Check(!Poise::Interrupts(B::Light, false, false, false, false) && Poise::Interrupts(B::Heavy, false, false, false, false), "poise: outside an attack a light blow only flinches, a heavy reacts");
		Check(Poise::Interrupts(B::Light, false, false, true, true), "poise: an airborne foe always reacts (juggles)");
		Check(!Poise::Interrupts(B::Light, false, true, false, false) && Poise::Interrupts(B::Heavy, false, true, false, false), "poise: light blows do not restart a break's stagger");
		Check(Poise::MaxFor(Poise::EArch::Shieldbearer) == 60.f && Poise::MaxFor(Poise::EArch::ShieldbearerBare) == 30.f && Poise::MaxFor(Poise::EArch::Warden) == 30.f && Poise::MaxFor(Poise::EArch::Drowned) == 50.f, "poise: the report's table");
		// a masher's string (light light light heavy, 0.28 s and 0.6 s apart) against a raider: how much of 10 s it can act in
		Poise M; M.Reset(45.f); float T = 0.f, Locked = 0.f; int Step = 0;
		while (T < 10.f) { const B Bl = Step % 4 == 3 ? B::Heavy : B::Light; const bool bNow = M.Apply(Bl); if (bNow || M.IsBroken()) Locked += Step % 4 == 3 ? 0.6f : 0.28f; const float Sd = Step % 4 == 3 ? 0.6f : 0.28f; M.Tick(Sd); T += Sd; ++Step; }
		Check(Locked < 6.5f, "poise: a masher holds a raider staggered under 65% of the time, got " + std::to_string(Locked) + " s of 10");
	}

	Group = "pull";
	{
		using LGCore::PullPick;
		PullPick::Candidate C[4];
		C[0].DistM = 3.f; C[0].OffDeg = 10.f;                        // a raider close in front
		C[1].DistM = 9.f; C[1].OffDeg = 20.f; C[1].bWeakOpen = true;  // a Wickeye drawing
		C[2].DistM = 2.f; C[2].OffDeg = 150.f;                       // a raider behind, nearest
		C[3].DistM = 20.f; C[3].OffDeg = 0.f; C[3].bWeakOpen = true; C[3].bBoss = true; // a boss far off
		Check(PullPick::Choose(C, 4, 25.f) == 1, "pull: an open weak point in front beats the nearer bodies");
		C[3].DistM = 11.f;
		Check(PullPick::Choose(C, 4, 25.f) == 3, "pull: an open boss weak point first");
		C[2].bLocked = true;
		Check(PullPick::Choose(C, 4, 25.f) == 2, "pull: the locked foe always");
		C[2].bLocked = false; C[1].bWeakOpen = false; C[3].bWeakOpen = false;
		Check(PullPick::Choose(C, 4, 25.f) == 2, "pull: no weak point: the nearest foe (today's rule)");
		C[1].bFlyer = true;
		Check(PullPick::Choose(C, 4, 25.f) == 1, "pull: a flyer in front before the nearest");
		C[1].OffDeg = 50.f;
		Check(PullPick::Choose(C, 4, 25.f) == 2, "pull: outside the 35-degree cone it is not preferred");
		Check(PullPick::Choose(C, 4, 1.f) == -1, "pull: nothing inside the move's reach");
		// the glowing lens's target assist
		C[1].bFlyer = false; C[1].bLens = true; C[1].bWeakOpen = true; C[1].DistM = 13.5f; C[1].OffDeg = 80.f;
		Check(PullPick::Choose(C, 4, 12.f) == 1, "pull: a glowing lens at 13.5 m, 80 degrees off, past the move's 12 m reach");
		C[2].bLocked = true;
		Check(PullPick::Choose(C, 4, 12.f) == 1, "pull: a glowing lens before the locked raider");
		C[1].OffDeg = 130.f;
		Check(PullPick::Choose(C, 4, 12.f) == 2, "pull: a lens behind Arin is not assisted");
		C[1].OffDeg = 10.f; C[1].DistM = 16.f;
		Check(PullPick::Choose(C, 4, 12.f) == 2, "pull: a lens past 15 m is not assisted");
		C[1].DistM = 10.f; C[3].bLens = true; C[3].DistM = 7.f; C[3].OffDeg = 5.f;
		Check(PullPick::Choose(C, 4, 12.f) == 3, "pull: of two glowing lenses, the nearer");
	}

	Group = "wickeye";
	{
		using LGCore::Wickeye;
		Check(Wickeye::Phase(-0.1f) == 0 && Wickeye::Phase(0.f) == 1 && Wickeye::Phase(0.79f) == 1 && Wickeye::Phase(0.8f) == 2 && Wickeye::Phase(1.29f) == 2 && Wickeye::Phase(1.3f) == 0, "wickeye: 0.8 s dashed, then 0.5 s solid");
		Check(Wickeye::SegmentShown(0, 1) && !Wickeye::SegmentShown(1, 1) && Wickeye::SegmentShown(1, 2) && !Wickeye::SegmentShown(0, 0), "wickeye: dashes while drawing, a solid line at the end");
		Check(Wickeye::HoldMin == 8.f && Wickeye::HoldMax == 14.f && Wickeye::BlindedTakes == 1.5f, "wickeye: holds 8-14 m, takes 150% blinded");
	}

	Group = "bot skill";
	{
		using LGCore::BotSkill;
		const BotSkill E = BotSkill::For(BotSkill::Parse("expert")), Cs = BotSkill::For(BotSkill::Parse("casual")), Ms = BotSkill::For(BotSkill::Parse("masher")), D = BotSkill::For(BotSkill::Parse("x"));
		Check(E.RollP == 0.9f && E.ParryP == 0.7f && E.bCounters, "bot: expert rolls 90%, parries 70%, counters");
		Check(Cs.RollP == 0.15f && Cs.ParryP == 0.1f && Cs.bWaitForToast, "bot: casual rolls 15%, parries 10%, counters after the toast");
		Check(Ms.RollP == 0.f && Ms.ParryP == 0.f && !Ms.bCounters, "bot: masher never defends or counters");
		Check(D.RollP == 0.35f && std::strcmp(BotSkill::Name(BotSkill::Parse("casual")), "casual") == 0, "bot: the default profile keeps round 35's play");
		{ const BotSkill I = BotSkill::For(BotSkill::Parse("idle")); Check(I.bIdle && !I.bCounters && I.RollP == 0.f && I.ParryP == 0.f && std::strcmp(BotSkill::Name(BotSkill::Parse("idle")), "idle") == 0 && !E.bIdle && !Ms.bIdle, "bot: the idle profile stands still (never attacks, rolls, parries or counters); the others never idle"); }
		// r2: a thumb on glass (late answers, rolls away, taps slower) and a kiter (never strikes)
		{
			const BotSkill Av = BotSkill::For(BotSkill::Parse("average")), Kt = BotSkill::For(BotSkill::Parse("kite"));
			Check(Av.ReactS >= 0.3f && Av.ReactJitterS > 0.f && Av.bRollAway && Av.TapEvery > E.TapEvery && Av.RollP < 1.f && Av.ParryP > 0.f && std::strcmp(BotSkill::Name(BotSkill::Parse("average")), "average") == 0, "bot: the average profile answers late, rolls away, taps slower and sometimes blocks");
			Check(Kt.bKite && !Kt.bCounters && Kt.RollP == 0.f && Kt.KiteNearM < Kt.KiteFarM && Kt.KiteSeconds >= 45.f && std::strcmp(BotSkill::Name(BotSkill::Parse("kite")), "kite") == 0 && !Av.bKite && !E.bKite, "bot: the kite profile keeps its distance and never strikes; the others never kite");
			Check(E.ReactS == 0.f && !E.bRollAway && E.HookP == 1.f && E.HookReactS == 0.f, "bot: the expert keeps its instant answers and pulls every weak point at once");
			Check(Av.HookP < 1.f && Av.HookP >= 0.5f && Av.HookReactS >= 0.5f, "bot: the average thumb misses some weak-point windows and pulls a beat late");
		}
	}

	Group = "damage curve";
	{
		// (COMBAT-DEPTH-REPORT 9.1, P8, 4.3 Plan B)
		using C = LGCore::DamageCurve;
		using B = C::EBlow;
		const float Blows[9] = { 12, 15, 16, 17, 18, 20, 21, 23, 24 }, Maxes[9] = { 100, 125, 150, 150, 150, 175, 175, 200, 200 };
		for (int Ch = 1; Ch <= 9; ++Ch)
		{
			Check(C::RaiderBlow(Ch) == Blows[Ch - 1] && C::ExpectedMaxHealth(Ch) == Maxes[Ch - 1], "curve: chapter " + std::to_string(Ch) + " raider blow and Arin's expected health (9.1)");
			Check(C::Blow(14.f, Ch, B::Regular, C::ExpectedMaxHealth(Ch)) == Blows[Ch - 1], "curve: 1.0.28's raider 14 becomes the 9.1 blow in chapter " + std::to_string(Ch));
			Check(C::Blow(14.f, Ch, B::Regular, C::ExpectedMaxHealth(Ch)) <= 0.12f * C::ExpectedMaxHealth(Ch) + 1e-3f, "curve: the raider blow sits within 12% of the expected health, chapter " + std::to_string(Ch));
		}
		Check(C::ClampChapter(10) == 9 && C::RaiderBlow(10) == 24.f && C::ExpectedMaxHealth(10) == 200.f, "curve: Chapter X plays IX's values");
		Check(C::ClampChapter(11) == 3 && C::RaiderBlow(11) == 16.f && C::ExpectedMaxHealth(11) == 150.f, "curve: Book Two opens (part 11) on Chapter III's blows (1.0.34)");
		Check(C::ClampChapter(12) == 4 && C::RaiderBlow(12) == 17.f && C::ExpectedMaxHealth(12) == 150.f && C::RegularHealthScale(12) == 1.15f, "curve: its second chapter (part 12) plays Chapter IV's, one step up");
		Check(C::ClampChapter(13) == 4 && C::RaiderBlow(13) == 17.f && C::ExpectedMaxHealth(13) == 150.f && C::RegularHealthScale(13) == 1.15f, "curve: its third (part 13) stays there: his hands are full, the blows are part 12's");
		Check(C::BookTwoFirstPart + C::BookTwoEntries - 1 == BookTwoLastChapter, "curve: every Book Two chapter that is in the game has an entry of its own");
		Check(C::ClampChapter(14) == 4 && C::RaiderBlow(14) == 17.f && C::RaiderBlow(99) == 17.f, "curve: a later part plays the last entry until it has its own");
		Check(C::ClampChapter(0) == 1 && C::RaiderBlow(-3) == 12.f, "curve: under Chapter I plays I");
		Check(C::RegularHealthScale(1) == 1.f && C::RegularHealthScale(2) == 1.f && C::RegularHealthScale(3) == 1.15f && C::RegularHealthScale(9) == 1.15f && C::RegularHealthScale(10) == 1.15f, "curve: Plan B, regular foes +15% health from Chapter III");
		Check(C::Blow(10.f, 1, B::Regular, 100.f) == 9.f && C::Blow(9.f, 1, B::Regular, 100.f) == 8.f, "curve: archetypes keep their place under the raider (village 10 -> 9, Drowned spray 9 -> 8)");
		Check(C::Blow(9.f, 9, B::Regular, 200.f) == 15.f && C::Blow(16.f, 9, B::Regular, 200.f) == 24.f, "curve: chapter IX spray 15, a bash capped at 24 (12% of 200)");
		// the caps: 12% regular, 25% boss, 30% boss unblockable, of Arin's CURRENT maximum health
		Check(C::CapShare(B::Regular) == 0.12f && C::CapShare(B::Boss) == 0.25f && C::CapShare(B::BossUnblockable) == 0.30f, "caps: 12 / 25 / 30% (P8)");
		Check(C::Blow(16.f, 2, B::Regular, 125.f) == 15.f, "caps: a chapter II bash (16 x 15/14 = 17) capped at 15, 12% of 125");
		Check(C::Blow(24.f, 9, B::Regular, 100.f) == 12.f, "caps: Arin short of heartwood (100 in IX): a regular blow 12, 12% of his own maximum");
		Check(C::Blow(14.f, 2, B::Regular, 112.f) == 13.f, "caps: rounded down, never past the share (12% of 112 is 13)");
		Check(C::Blow(27.f, 1, B::Boss, 100.f) == 25.f && C::Blow(31.f, 1, B::BossUnblockable, 100.f) == 30.f, "caps: Veyr against 100 health strikes for 25 and his shockwave 30 (P8's example)");
		Check(C::Blow(30.f, 1, B::Boss, 100.f) == 25.f && C::Blow(35.f, 1, B::BossUnblockable, 100.f) == 30.f, "caps: round 35's Veyr (30 / 35) capped at 25 / 30");
		Check(C::Blow(22.f, 2, B::Boss, 125.f) == 22.f && C::Blow(24.f, 4, B::BossUnblockable, 150.f) == 24.f, "caps: a boss's own blow is not scaled by the chapter, only capped (Mardun 22, a later boss's bolt 24)");
		Check(C::Blow(40.f, 9, B::Boss, 200.f) == 40.f && C::Blow(70.f, 9, B::Boss, 200.f) == 50.f && C::Blow(70.f, 9, B::BossUnblockable, 200.f) == 60.f, "caps: boss 25% / 30% of 200 = 50 / 60");
		Check(C::Classify(false, true) == B::Regular && C::Classify(true, false) == B::Boss && C::Classify(true, true) == B::BossUnblockable, "caps: a regular foe's unblockable blow (the thorn line) keeps the 12% cap");
		Check(C::Blow(0.f, 3, B::Regular, 150.f) == 0.f && C::Blow(1.f, 1, B::Regular, 5.f) == 1.f, "caps: no blow stays none; a landed blow is at least 1");
	}

	Group = "attack slots";
	{
		// (COMBAT-DEPTH-REPORT 4.2, P9): a ranged slot beside the melee token, at most 2 active threats
		using S = EFoeState;
		auto Foe = [](int Id, S St, double Idle, double Dist, bool bRanged = false, bool bBoss = false) { TokenCandidate F; F.Id = Id; F.State = St; F.Idle = Idle; F.Distance = Dist; F.bRanged = bRanged; F.bBoss = bBoss; return F; };
		std::vector<TokenCandidate> G{ Foe(1, S::Chase, 1.0, 3.0), Foe(2, S::Chase, 2.0, 3.5), Foe(3, S::Chase, 0.5, 10.0, true) };
		TokenHolders H = PickTokenHolders(G, true);
		Check(H.Melee == 2 && H.Ranged == 3, "slots: the longest-waiting melee chaser and the archer both hold a slot");
		G[1].State = S::Windup;
		H = PickTokenHolders(G, true);
		Check(H.Melee == 0 && H.Ranged == 3, "slots: a melee foe winding up does not block the ranged slot");
		G[1].State = S::Strike;
		Check(MayStartAttack(false, true, { G[0], G[1] }), "slots: the archer may draw while a raider strikes");
		Check(!MayStartAttack(false, false, { G[1], G[2] }), "slots: a second melee foe may not start while one strikes");
		G[1].State = S::Chase; G[2].State = S::Windup;
		H = PickTokenHolders(G, true);
		Check(H.Melee == 2 && H.Ranged == 0, "slots: an archer drawing leaves the melee token free, the ranged slot busy");
		Check(!MayStartAttack(false, true, { G[2] }) && MayStartAttack(false, false, { G[2] }), "slots: a second archer waits, a raider may strike");
		// the threat cap of 2, the boss included
		std::vector<TokenCandidate> T{ Foe(1, S::Windup, 0, 2), Foe(2, S::Strike, 0, 9, true), Foe(3, S::Chase, 9, 2), Foe(4, S::Chase, 9, 9, true) };
		H = PickTokenHolders(T, true);
		Check(H.Melee == 0 && H.Ranged == 0, "cap: two threats active, no holder at all");
		Check(!MayStartAttack(false, false, { T[0], T[1], T[3] }) && !MayStartAttack(false, true, { T[0], T[1], T[2] }), "cap: two threats active, neither slot may start");
		std::vector<TokenCandidate> Boss{ Foe(9, S::Windup, 0, 3, false, true), Foe(1, S::Chase, 5, 3), Foe(2, S::Chase, 5, 9, true) };
		H = PickTokenHolders(Boss, true);
		Check(H.Melee == 0 && H.Ranged == 2, "cap: the boss winding up fills the melee slot; an archer add may still draw");
		Check(!MayStartAttack(false, false, { Boss[0], Boss[2] }) && MayStartAttack(false, true, { Boss[0], Boss[1] }), "cap: a raider add waits on the boss, the archer add does not");
		Boss[2].State = S::Windup;
		Check(MayStartAttack(true, false, { Boss[1], Boss[2] }), "cap: the boss may start while only an archer draws (1 threat)");
		std::vector<TokenCandidate> Three{ Foe(9, S::Strike, 0, 3, false, true), Foe(2, S::Windup, 0, 9, true), Foe(5, S::Windup, 0, 9) };
		Check(!MayStartAttack(false, true, { Three[0], Three[2] }) && !MayStartAttack(false, false, { Three[0], Three[1] }), "cap: two threats already (boss + archer, or boss + a stray wind-up): nobody else starts");
		Check(!MayStartAttack(true, false, { Three[1], Three[2] }), "cap: the boss too waits once two others press");
		// one threat in flight, both slots wanted: only one more fits, the longer wait wins
		std::vector<TokenCandidate> One{ Foe(9, S::Strike, 0, 3, true, true), Foe(1, S::Chase, 1, 3), Foe(2, S::Chase, 4, 9, true) };
		H = PickTokenHolders(One, true);
		Check(H.Melee == 0 && H.Ranged == 2, "cap: a boss pressing (a ranged-flagged boss still fills melee): only the archer");
		std::vector<TokenCandidate> Stray{ Foe(5, S::Strike, 0, 9, true), Foe(6, S::Strike, 0, 2), Foe(1, S::Chase, 9, 2) };
		Check(PickTokenHolders(Stray, true).Melee == 0, "cap: a melee and a ranged strike at once leave no room");
		// a reloading archer does not hold the ranged slot, and never takes the melee token
		std::vector<TokenCandidate> Rel{ Foe(3, S::Chase, 9, 10, true), Foe(1, S::Chase, 1, 3) };
		Rel[0].bReady = false;
		H = PickTokenHolders(Rel, true);
		Check(H.Melee == 1 && H.Ranged == 0, "slots: a reloading archer waits; it never takes the melee token");
		// the gap after a strike
		Check(Near(StrikeGap(false, true, 0.0), 0.45) && Near(StrikeGap(false, true, 0.999999), 0.8, 1e-5), "gap: 0.45-0.8 s after a regular strike (1.0.29)");
		Check(Near(StrikeGap(false, false, 0.0), 0.6) && Near(StrikeGap(false, false, 0.999999), 1.1, 1e-5) && Near(StrikeGap(true, false, 0.5), 0.6) && Near(StrikeGap(true, true, 0.5), 0.6), "gap: 1.0.28's 0.6-1.1 s with the switch off; a boss's 0.35 s + up to 0.5 s either way");
		// lg.R37Combat 0: exactly 1.0.28's one token, whatever the new flags say
		std::vector<std::vector<TokenCandidate>> Sets{ G, T, Boss, Three, One, Stray, Rel,
			{ {1, false, EFoeState::Chase, 1.0, 3.0}, {2, false, EFoeState::Chase, 2.0, 3.5}, {3, true, EFoeState::Chase, 9, 1}, {4, false, EFoeState::Stagger, 9, 1} },
			{ Foe(1, S::Chase, 5, 10, true), Foe(2, S::Chase, 1, 2) }, {} };
		bool bSame = true;
		for (const auto& Set : Sets) { const TokenHolders O = PickTokenHolders(Set, false); bSame = bSame && O.Melee == PickTokenHolder(Set) && O.Ranged == 0; }
		Check(bSame, "off: the picker is 1.0.28's PickTokenHolder, no ranged slot, on every set");
		Check(PickTokenHolders(Sets[8], false).Melee == 1 && PickTokenHolders(Sets[8], true).Melee == 2, "off: an archer may take the one token (1.0.28); on, it waits for the ranged slot");
		Check(PickTokenHolders(G, false).Melee == 0 && PickTokenHolder(G) == 0, "off: nobody holds while anyone winds up (1.0.28)");
	}

	// ---- the puzzle framework and the Bellward Seal ----
	Group = "taut hold";
	{
		TautHold H;
		Check(!H.Hook(16.1f, 0.f) && !H.Hook(9.f, 36.f) && !H.Hook(9.f, -36.f) && !H.Hook(5.f, 101.f) && H.State == TautHold::EState::Free, "taut: no hook past 16 m, outside 35 degrees, or from near with the ring behind him");
		// PULL at the wall itself. The crown's ring hangs 0.75 m before the wall's line and the wall's box is 0.9 m deep
		// each way, so he stands 0.5 m from under it at the nearest; the gate's wall is 9.4 m wide: at its end, looking at the
		// wall, the ring is 4.7 m off and 84 degrees to the side
		{
			int Dead = 0, Spots = 0;
			for (float Aside = -4.7f; Aside <= 4.71f; Aside += 0.1f)
				for (float Back = 0.5f; Back <= 6.f; Back += 0.1f)
				{
					TautHold Spot;
					++Spots;
					if (!Spot.Hook(std::sqrt(Aside * Aside + Back * Back), std::atan2(std::fabs(Aside), Back) * 57.29578f)) ++Dead;
				}
			Check(Spots > 5000 && Dead == 0, "taut: facing the wall, PULL catches the ring from every spot before it, up to 6 m back (" + std::to_string(Dead) + " of " + std::to_string(Spots) + " do not)");
			TautHold U;
			Check(U.Hook(0.6f, 180.f), "taut: right under the ring he need not face the wall");
			bool bWidens = true;
			for (float D = 0.f; D < 16.f; D += 0.25f) bWidens = bWidens && TautHold::Cone(D) >= TautHold::Cone(D + 0.25f);
			Check(bWidens && Near(TautHold::Cone(9.f), 35.0), "taut: the nearer, the wider he may look past it; from afar 35 degrees as before");
		}
		Check(H.Hook(4.f, 0.f) && H.IsTaut() && !H.IsSettled() && Near(H.Shake(), 1.0), "taut: a hook at 4 m goes taut, shaking, not yet settled");
		Check(!H.Hook(8.f, 0.f), "taut: a second hook while held does not re-hook");
		H.Tick(0.99f);
		Check(!H.IsSettled() && H.Shake() > 0.f, "taut: not settled at 0.99 s");
		H.Tick(0.02f);
		Check(H.IsSettled() && Near(H.Shake(), 0.0), "taut: settled after 1 s, the shake gone");
		H.Tick(100.f);
		Check(H.IsTaut() && Near(H.CuffHeat(), 1.0), "taut: no timer: still held after 100 s, the cuffs at full heat");
		Check(H.Heave() && H.Heaves == 1 && H.IsTaut(), "taut: PULL again heaves and keeps the hold");
		Check(H.Fire() && H.IsRunning() && !H.IsTaut(), "taut: FIRE on a settled hold runs the ember");
		TautHold M;
		M.Hook(10.f, 20.f);
		M.Tick(0.5f);
		Check(!M.Fire() && M.State == TautHold::EState::Free, "taut: FIRE 0.5 s after the hook drops the hold (the hidden rings; the mountain gate keeps the press, BellwardSeal::bKeepsFire)");
		TautHold R;
		R.Hook(10.f, -30.f);
		Check(Near(R.CuffHeat(), 0.25), "taut: the cuffs start at a quarter heat");
		Check(R.Release() && !R.Release() && !R.IsTaut(), "taut: DODGE or the stick lets go once");
		// he runs up to the wall and pulls with the thumb still on the stick. The chain bit and came loose in the next
		// frame, and PULL seemed to do nothing
		{
			auto Pushed = [](float X, float Y) { TautHold P; P.Hook(1.2f, 70.f); P.StickAtHook(X, Y); return P; };
			auto Hold = [](TautHold& P, float X, float Y, float Seconds)
			{
				bool bLoose = false;
				for (float T = 0.f; T < Seconds - 1e-4f; T += 1.f / 30.f) { bLoose = bLoose || P.StickLetsGo(X, Y); P.Tick(1.f / 30.f); }
				return bLoose;
			};
			TautHold Run = Pushed(0.f, 1.f);
			Check(!Hold(Run, 0.f, 1.f, 1.2f) && Run.IsSettled() && Run.Fire(), "taut: the push he ran up with does not tear the chain loose, and FIRE runs the ember with the thumb still down");
			TautHold Rest = Pushed(0.f, 1.f);
			Check(!Hold(Rest, 0.f, 1.f, 0.5f) && !Hold(Rest, 0.f, 0.f, 0.1f) && Rest.StickLetsGo(0.f, 1.f), "taut: once the stick has come to rest, a new push the same way lets go");
			TautHold Turn = Pushed(0.f, 1.f);
			Check(!Turn.StickLetsGo(0.5f, 0.8f) && Turn.StickLetsGo(0.95f, 0.3f), "taut: a thumb wandering 32 degrees is still the old push, 72 degrees off is a wish to leave");
			TautHold Back = Pushed(0.f, 0.6f);
			Check(Back.StickLetsGo(0.f, -0.4f), "taut: pulling the stick back lets go at once");
			TautHold Still = Pushed(0.f, 0.f);
			Check(!Still.StickLetsGo(0.f, 0.f) && !Still.StickLetsGo(0.2f, 0.2f) && Still.StickLetsGo(0.f, 0.35f), "taut: hooked with the stick at rest, a thumb laid on it holds, a push lets go (as until 1.0.49)");
			TautHold Long = Pushed(1.f, 0.f);
			Check(!Hold(Long, 1.f, 0.f, 3.9f) && Hold(Long, 1.f, 0.f, 0.3f), "taut: nobody is held against his push for longer than 4 s");
			TautHold Again = Pushed(0.f, 1.f);
			Again.Release();
			Again.Reset();
			Again.Hook(1.2f, 0.f);
			Check(Again.StickLetsGo(0.f, 1.f), "taut: the next hold does not remember the last one's push");
		}
	}

	Group = "chain fire";
	{
		ChainFire Cf;
		Check(Cf.Front() < 0.f && Cf.LitLinks(40) == 0 && !Cf.Tick(1.f), "fire: idle until started");
		Cf.Start();
		Check(Cf.IsRunning() && Near(Cf.Front(), 0.0) && Cf.LitLinks(40) == 0, "fire: starts at the cuff");
		Check(!Cf.Tick(0.3f) && Near(Cf.Front(), 0.5) && Cf.LitLinks(40) == 20, "fire: halfway up at 0.3 s, 20 of 40 links alight");
		Check(Near(Cf.Glow(0.5f), 1.0) && Cf.Glow(0.6f) == 0.f && Cf.Glow(0.4f) > 0.25f && Near(Cf.Glow(0.0f), 0.25), "fire: brightest at the front, nothing ahead, a fading tail");
		Check(!Cf.Tick(0.29f) && Cf.Tick(0.02f) && Cf.HasArrived() && !Cf.IsRunning(), "fire: arrives at the ring after 0.6 s, on that tick only");
		Check(!Cf.Tick(1.f) && Cf.LitLinks(40) == 40 && Near(Cf.Glow(0.f), 1.0), "fire: the whole chain alight after it arrives");
		ChainFire B;
		B.Start(true);
		B.Tick(0.15f);
		Check(Near(B.Front(), 0.75) && Near(B.Glow(0.75f), 1.0) && B.Glow(0.5f) == 0.f && B.Glow(0.9f) > 0.f, "fire: run backward from the far end (fire arriving at the ring)");
	}

	Group = "hint ladder";
	{
		HintLadder L;
		L.Reset(HintLadder::ESetting::Standard);
		Check(L.Tick(500.f, true) == 0 && L.Level == 0, "hints: no automatic level before the first regrowth");
		L.Reset(HintLadder::ESetting::Standard);
		L.OnRegrowth();
		Check(L.Tick(0.1f, true) == 0 && L.Level == 0, "hints: level 0 after the first regrowth");
		L.OnRegrowth();
		Check(L.Tick(0.1f, true) == 1 && L.Level == 1, "hints: level 1 at the second regrowth");
		float T = L.Clock;
		int Raised = 0;
		while (T < 99.8f) { Raised += L.Tick(0.1f, true); T = L.Clock; }
		Check(Raised == 0 && L.Level == 1, "hints: still level 1 at 99.8 s");
		for (int I = 0; I < 5 && L.Level < 2; ++I) L.Tick(0.1f, true);
		Check(L.Level == 2 && L.Clock >= 100.f && L.Clock < 100.4f, "hints: level 2 at 100 s");
		for (int I = 0; I < 2000; ++I) L.Tick(1.f, false);
		Check(L.Level == 2 && L.Clock < 100.5f, "hints: the clock stands still while paused, in a cutscene or the background");
		L.Tick(10.f, true);
		Check(L.Clock < 100.8f, "hints: one long frame counts as 0.25 s at most");
		while (L.Level < 3) L.Tick(0.2f, true);
		Check(L.Clock >= 180.f && L.Clock < 180.3f, "hints: level 3 at 180 s");
		HintLadder E;
		E.Reset(HintLadder::ESetting::Standard);
		E.OnRegrowth();
		E.OnEmptyHold(); E.OnEmptyHold();
		Check(E.Tick(0.1f, true) == 0, "hints: two empty holds do nothing more");
		E.OnEmptyHold();
		Check(E.Tick(0.1f, true) == 3 && E.Level == 3, "hints: the third empty hold brings level 3 at once");
		HintLadder Late;
		Late.Reset(HintLadder::ESetting::Late);
		Late.OnRegrowth();
		while (Late.Clock < 199.f) Late.Tick(0.25f, true);
		Check(Late.Level == 0, "hints (Late): no level 2 before 200 s");
		while (Late.Level < 2) Late.Tick(0.25f, true);
		Check(Late.Clock >= 200.f && Late.Clock < 200.3f, "hints (Late): level 2 at 200 s");
		HintLadder Off;
		Off.Reset(HintLadder::ESetting::Off);
		Off.OnRegrowth(); Off.OnRegrowth(); Off.OnEmptyHold(); Off.OnEmptyHold(); Off.OnEmptyHold();
		Off.Tick(0.25f, true);
		for (int I = 0; I < 2000; ++I) Off.Tick(0.25f, true);
		Check(Off.Level == 0 && !Off.ButtonShown() && Off.Tap() == 0, "hints (Off): no automatic level and no button");
		HintLadder Bt;
		Bt.Reset(HintLadder::ESetting::Standard);
		Check(Bt.ButtonShown() && Bt.ButtonReady() && Bt.Tap() == 1, "hint button: the first step at once");
		Check(Bt.Tap() == 0, "hint button: the second step waits");
		for (int I = 0; I < 79; ++I) Bt.Tick(0.25f, true);
		Check(!Bt.ButtonReady(), "hint button: not ready at 19.75 s");
		Bt.Tick(0.25f, true);
		Check(Bt.Tap() == 2, "hint button: the second step 20 s after the first");
		for (int I = 0; I < 80; ++I) Bt.Tick(0.25f, true);
		Check(Bt.Tap() == 3 && Bt.Tap() == 0 && Bt.Shown() == 3, "hint button: three steps, then none");
		Check(HintLadder::Parse(0) == HintLadder::ESetting::Standard && HintLadder::Parse(1) == HintLadder::ESetting::Late && HintLadder::Parse(2) == HintLadder::ESetting::Off, "hints: the setting's numbers");
		Check(!L.bEarly && !E.bEarly && !Late.bEarly && !Off.bEarly, "hints: Reset alone is the standard ladder (the other puzzles' as before)");
	}

	Group = "hint ladder (early)";
	{
		// lg.GateHintEarly: the clock runs from the puzzle's start; levels at 20, 40 and 60 s of play with no
		// regrowth at all (the player who never fires at the wall)
		auto LevelsAt = [](HintLadder::ESetting Setting, float* At)
		{
			HintLadder L;
			L.Reset(Setting, true);
			At[0] = At[1] = At[2] = At[3] = -1.f;
			for (int I = 0; I < 40000 && L.Level < 3; ++I)
				if (const int R = L.Tick(0.01f, true)) At[R] = L.Clock;
			return L;
		};
		float At[4];
		HintLadder S = LevelsAt(HintLadder::ESetting::Standard, At);
		Check(S.bEarly && S.bClock, "early: the clock runs from the start");
		Check(At[1] >= 20.f && At[1] < 20.02f, "early: level 1 at 20 s (" + std::to_string(At[1]) + ")");
		Check(At[2] >= 40.f && At[2] < 40.02f, "early: level 2 at 40 s (" + std::to_string(At[2]) + ")");
		Check(At[3] >= 60.f && At[3] < 60.02f, "early: level 3 at 60 s (" + std::to_string(At[3]) + ")");
		Check(S.LevelSeconds(1) == HintLadder::EarlyLevel1Seconds && S.LevelSeconds(2) == HintLadder::EarlyLevel2Seconds && S.LevelSeconds(3) == HintLadder::EarlyLevel3Seconds, "early: the levels' seconds");
		Check(HintLadder::EarlyLevel1Seconds == 20.f && HintLadder::EarlyLevel2Seconds == 40.f && HintLadder::EarlyLevel3Seconds == 60.f, "early: about 20, 40 and 60 s, as asked");
		const HintLadder Late = LevelsAt(HintLadder::ESetting::Late, At);
		Check(Late.bEarly && At[1] >= 40.f && At[1] < 40.02f && At[2] >= 80.f && At[2] < 80.02f && At[3] >= 120.f && At[3] < 120.02f, "early (Late): 40, 80 and 120 s");
		HintLadder Off;
		Off.Reset(HintLadder::ESetting::Off, true);
		for (int I = 0; I < 2000; ++I) Off.Tick(0.25f, true);
		Check(Off.Level == 0 && !Off.ButtonShown() && Off.LevelSeconds(1) < 0.f, "early (Off): no automatic level and no button");
		// nothing before 20 s; paused play does not count
		HintLadder P;
		P.Reset(HintLadder::ESetting::Standard, true);
		for (int I = 0; I < 79; ++I) P.Tick(0.25f, true);
		Check(P.Level == 0 && P.Clock < 20.f, "early: nothing before 20 s of play");
		for (int I = 0; I < 400; ++I) P.Tick(0.25f, false);
		Check(P.Level == 0, "early: the pause menu, a cutscene or the background do not count");
		P.Tick(0.25f, true);
		Check(P.Level == 1, "early: level 1 the frame play reaches 20 s");
		// a second regrowth or three empty holds still raise it sooner
		HintLadder R;
		R.Reset(HintLadder::ESetting::Standard, true);
		R.OnRegrowth(); R.OnRegrowth();
		Check(R.Tick(0.1f, true) == 1, "early: the second regrowth still brings level 1 at once");
		HintLadder H;
		H.Reset(HintLadder::ESetting::Standard, true);
		H.OnEmptyHold(); H.OnEmptyHold(); H.OnEmptyHold();
		Check(H.Tick(0.1f, true) == 3, "early: three empty holds still bring level 3 at once");
		// a regrowth does not restart the clock
		HintLadder C;
		C.Reset(HintLadder::ESetting::Standard, true);
		for (int I = 0; I < 60; ++I) C.Tick(0.25f, true);
		C.OnRegrowth();
		for (int I = 0; I < 21; ++I) C.Tick(0.25f, true);
		Check(C.Level == 1 && C.Clock > 20.f, "early: the first regrowth leaves the clock running");
		// and the standard ladder after an early one is reset as before
		C.Reset(HintLadder::ESetting::Standard);
		Check(!C.bEarly && !C.bClock && C.Tick(500.f, true) == 0, "early: a plain Reset is the standard ladder again");
	}

	Group = "bellward seal";
	{
		// the solution: FIRE at the wall (it regrows from the crown), PULL the crown's ring, hold 1 s, FIRE
		BellwardSeal S;
		S.Arm(HintLadder::ESetting::Standard);
		auto Run = [&S](float Seconds, BellwardSeal::Events* Seen)
		{
			for (float T = 0.f; T < Seconds - 1e-4f; T += 0.05f)
			{
				const BellwardSeal::Events E = S.Tick(0.05f, true);
				if (!Seen) continue;
				Seen->bRegrow |= E.bRegrow; Seen->bFirstRegrow |= E.bFirstRegrow; Seen->bClosed |= E.bClosed; Seen->bSolved |= E.bSolved;
				if (E.Level > Seen->Level) Seen->Level = E.Level;
			}
		};
		Check(S.OnFire(true).bBurn && S.Wall == BellwardSeal::EWall::Burnt && S.IsWallBlocking(), "seal: a plain FIRE burns the wall, and it still blocks");
		Check(!S.OnFire(true).Any(), "seal: FIRE at the burnt wall does nothing more");
		BellwardSeal::Events Seen;
		Run(1.4f, &Seen);
		Check(!Seen.bRegrow, "seal: the path looks open for 1.5 s");
		Run(0.15f, &Seen);
		Check(Seen.bRegrow && Seen.bFirstRegrow && S.Hints.bClock, "seal: then it grows back, the first regrowth (the camera tilt) starts the hint clock");
		Seen = BellwardSeal::Events();
		Run(2.05f, &Seen);
		Check(Seen.bClosed && S.Wall == BellwardSeal::EWall::Closed, "seal: whole again 2 s later");
		Check(!S.OnFire(false).Any(), "seal: FIRE out of the wall's reach does nothing");
		Check(!S.OnPull(9.f, 50.f).Any() && !S.OnPull(3.f, 120.f).Any() && !S.OnPull(17.f, 0.f).Any(), "seal: PULL not facing the crown, or from too far, misses");
		{
			BellwardSeal AtWall = S;
			Check(AtWall.OnPull(0.6f, 0.f).bTaut && AtWall.Hold.IsTaut(), "seal: PULL standing at the wall goes taut");
		}
		Check(S.OnPull(9.f, 10.f).bTaut && S.Hold.IsTaut(), "seal: PULL at the crown's ring goes taut");
		Check(S.OnPull(9.f, 10.f).bHeave && S.Hold.IsTaut() && !S.bSolved, "seal: PULL again heaves; the crown stays");
		Run(1.05f, nullptr);
		const BellwardSeal::Events Go = S.OnFire(true);
		Check(Go.bRun && !Go.bBurn && !S.bSolved, "seal: FIRE on the settled hold runs the ember (no plain burn with it)");
		Check(!S.OnFire(true).Any() && !S.OnPull(9.f, 0.f).Any() && !S.OnLetGo().Any(), "seal: nothing interrupts the running ember");
		Seen = BellwardSeal::Events();
		Run(0.55f, &Seen);
		Check(!Seen.bSolved, "seal: the ember is still on the chain at 0.55 s");
		Run(0.1f, &Seen);
		Check(Seen.bSolved && S.bSolved && !S.IsWallBlocking() && S.Hints.Level == 0, "seal: solved when the ember reaches the crown (0.6 s); unaided");
		Check(S.Seconds > 5.f && S.Seconds < 6.f && S.Burns == 1 && S.WrongTries == 2, "seal: the solve's time, burns and wrong tries counted");
		Check(!S.OnFire(true).Any() && !S.Tick(10.f, true).Any(), "seal: nothing more once solved");
	}
	{
		// Godslayer: the naive path stays unsolved: FIRE x10 and PULL x5 without FIRE during a settled hold, over 120 s
		BellwardSeal S;
		S.Arm(HintLadder::ESetting::Standard);
		int Burns = 0, Holds = 0;
		for (int I = 0; I < 2400; ++I)
		{
			if (I % 240 == 0) Burns += S.OnFire(true).bBurn ? 1 : 0;
			if (I % 480 == 100) { Holds += S.OnPull(8.f, 0.f).bTaut ? 1 : 0; S.Tick(0.05f, true); S.OnLetGo(); }
			S.Tick(0.05f, true);
		}
		Check(!S.bSolved && S.IsWallBlocking() && Burns == 10 && Holds == 5, "seal: Surge x10 and PULL x5 in 120 s leave the gate closed where it gives no help");
		Check(S.Hints.Level == 3 && S.Hints.EmptyHolds == 5, "seal: and the ladder reached level 3 (five empty holds)");
	}
	{
		// wrong orders: FIRE before the hold settles, FIRE then PULL, a hold dropped by the stick
		BellwardSeal S;
		S.Arm(HintLadder::ESetting::Standard);
		Check(S.OnPull(6.f, 0.f).bTaut, "seal: the crown can be hooked before the wall was ever burned");
		S.Tick(0.4f, true);
		// that FIRE is kept: no drop, no burn, no wrong try, and the ember runs as soon as the hold has settled
		const BellwardSeal::Events Early = S.OnFire(true);
		Check(Early.bEarly && !Early.bDropped && !Early.bBurn && S.Hold.IsTaut() && S.bFireWaits && S.WrongTries == 0 && S.Hints.EmptyHolds == 0, "seal: FIRE 0.4 s after the hook is kept: the chain holds");
		Check(!S.OnFire(true).Any() && S.Hold.IsTaut(), "seal: FIRE again while it waits changes nothing");
		Check(!S.Tick(0.5f, true).bRun && !S.Fire.IsRunning(), "seal: 0.9 s after the hook it still waits");
		{
			BellwardSeal Go = S;
			const BellwardSeal::Events Run = Go.Tick(0.15f, true);
			Check(Run.bSettled && Run.bRun && !Run.bClimb && !Run.bByFire && !Run.bByChain && !Run.bByPress && !Go.bFireWaits && Go.Hold.IsRunning(), "seal: the hold settles and the ember runs up the chain by itself, his own doing");
			Go.Tick(0.7f, true);
			Check(Go.bSolved && Go.WrongTries == 0, "seal: solved by PULL and a FIRE that came too soon");
		}
		// let go meanwhile (a scene), the waiting FIRE is gone with it: a new hook does not light by itself
		Check(S.OnLetGo().bDropped && !S.bFireWaits, "seal: a hold let go forgets the FIRE that waited");
		S.OnPull(6.f, 0.f);
		Check(!S.Tick(1.2f, true).bRun && S.Hold.IsSettled(), "seal: the next hold waits for a FIRE of its own");
		{
			BellwardSeal Old;
			Old.Arm(HintLadder::ESetting::Standard, false, BellwardSeal::Ways(), false);
			Old.OnPull(6.f, 0.f);
			Old.Tick(0.4f, true);
			const BellwardSeal::Events E = Old.OnFire(true);
			Check(E.bDropped && E.bBurn && !E.bEarly && !Old.Hold.IsTaut(), "seal (lg.GateHelp 0): an early FIRE drops the hold, as 1.0.49");
		}
		S.Tick(1.f, true);
		Check(S.OnLetGo().bDropped && !S.Hold.IsTaut(), "seal: the stick lets the hold go");
		S.Tick(1.f, true);
		Check(!S.OnFire(false).bRun && !S.bSolved, "seal: FIRE after letting go is a plain FIRE");
		S.OnPull(6.f, 0.f);
		S.Tick(1.2f, true);
		Check(S.OnFire(false).bRun, "seal: hooked again and held, FIRE runs the ember");
		S.Tick(0.7f, true);
		Check(S.bSolved, "seal: solved after the wrong tries");
	}
	{
		// the hint ladder inside the seal: an idle player sees level 1 at the second regrowth, 2 at 100 s, 3 at 180 s
		BellwardSeal S;
		S.Arm(HintLadder::ESetting::Standard);
		int Level = 0;
		float At[4] = { -1.f, -1.f, -1.f, -1.f };
		S.OnFire(true);
		for (int I = 0; I < 4000 && Level < 3; ++I)
		{
			if (I == 100) S.OnFire(true); // (5 s in, the wall whole again: a second burn)
			const BellwardSeal::Events E = S.Tick(0.05f, true);
			if (E.Level > Level) { Level = E.Level; At[Level] = S.Hints.Clock; }
		}
		Check(At[1] >= 4.9f && At[1] < 5.2f, "seal hints: level 1 at the second regrowth (" + std::to_string(At[1]) + " s on the clock)");
		Check(At[2] >= 100.f && At[2] < 100.1f && At[3] >= 180.f && At[3] < 180.1f, "seal hints: level 2 at 100 s, level 3 at 180 s of the clock");
		BellwardSeal Fs;
		Fs.Arm(HintLadder::ESetting::Standard);
		Fs.ForceSolve();
		Check(Fs.bSolved && !Fs.IsWallBlocking() && !Fs.OnPull(8.f, 0.f).Any(), "seal: the forced end opens it");
	}
	{
		// lg.GateHintEarly: armed early, an idle player who never fires sees level 1 at 20 s, 2 at 40 s, 3 at 60 s
		BellwardSeal S;
		S.Arm(HintLadder::ESetting::Standard, true);
		Check(S.Hints.bEarly && S.Hints.bClock && S.Hints.Clock == 0.f, "seal (early): the ladder's clock runs from the arm");
		int Level = 0;
		float At[4] = { -1.f, -1.f, -1.f, -1.f };
		for (int I = 0; I < 4000 && Level < 3; ++I)
		{
			const BellwardSeal::Events E = S.Tick(0.05f, true);
			if (E.Level > Level) { Level = E.Level; At[Level] = S.Hints.Clock; }
		}
		Check(At[1] >= 20.f && At[1] < 20.1f && At[2] >= 40.f && At[2] < 40.1f && At[3] >= 60.f && At[3] < 60.1f, "seal (early): levels at 20, 40 and 60 s with no FIRE at all");
		// the rest of the puzzle as before: a re-arm (a defeat, a stage jump) starts the clock again
		S.Arm(HintLadder::ESetting::Standard, true);
		Check(S.Hints.Level == 0 && S.Hints.Clock == 0.f && S.Hints.bClock, "seal (early): a re-arm starts the clock again");
		BellwardSeal Plain;
		Plain.Arm(HintLadder::ESetting::Standard);
		for (int I = 0; I < 2000; ++I) Plain.Tick(0.05f, true);
		Check(!Plain.Hints.bEarly && Plain.Hints.Level == 0, "seal (lg.GateHintEarly 0): no level before the wall grows back, as 1.0.44");
		// the line: the two moves, in order, short enough for a phone's toast; the 1.0.38 regrow line says the same
		const std::string HowTo = BellwardSeal::HowTo, Regrow = BellwardSeal::RegrowHint;
		const size_t Pull = HowTo.find("PULL"), Ring = HowTo.find("crown ring"), Fire = HowTo.find("FIRE");
		Check(Pull != std::string::npos && Ring != std::string::npos && Fire != std::string::npos && Pull < Ring && Ring < Fire && HowTo.size() < 60, "seal (early): the how-to line names PULL, the crown ring, then FIRE (" + std::to_string(HowTo.size()) + " chars)");
		Check(Regrow.size() >= HowTo.size() && Regrow.compare(Regrow.size() - HowTo.size(), HowTo.size(), HowTo) == 0, "seal (early): the regrow line ends with the same words");
		Check(BellwardSeal::HowToSeconds >= 6.f && BellwardSeal::HowToSeconds <= 10.f, "seal (early): the line stays up long enough to read");
	}

	Group = "the gate gives way";
	{
		using EF = Help::EFor;
		using BW = BellwardSeal;
		const BW::Ways Full = BW::WaysFor(EF::Full), Late = BW::WaysFor(EF::Late), None = BW::WaysFor(EF::None);
		Check(Full.Fires == 2 && Full.AnyFireS == 25.f && Full.SelfLightS == 15.f && Full.PressS == 40.f, "ways: Story, or never chose");
		Check(Late.Fires == 3 && Late.AnyFireS == 40.f && Late.SelfLightS == 25.f && Late.PressS == 70.f, "ways: Warrior chosen, each later");
		Check(!None.Any() && None.AnyFireS == 0.f && None.SelfLightS == 0.f && None.PressS == 0.f, "ways: Godslayer, none");
		// he plays at the gate for Seconds; what he does is done by Do every tick (0.05 s); the seconds until it is solved, -1 never
		const auto Play = [](EF Who, float Seconds, auto Do, BW::Events* Seen = nullptr) -> float
		{
			BW S;
			S.Arm(HintLadder::ESetting::Standard, true, BW::WaysFor(Who));
			for (int I = 0; I * 0.05f < Seconds; ++I)
			{
				const BW::Events A = Do(S, I * 0.05f), B = S.Tick(0.05f, true, true);
				if (Seen) for (const BW::Events* E : { &A, &B }) { Seen->bByFire |= E->bByFire; Seen->bByChain |= E->bByChain; Seen->bByPress |= E->bByPress; Seen->bClimb |= E->bClimb; Seen->bRegrow |= E->bRegrow; Seen->bDropped |= E->bDropped; Seen->bBurn |= E->bBurn; }
				if (S.bSolved) return I * 0.05f;
			}
			return -1.f;
		};
		// a tap on the tick that holds At, then every Every seconds
		const auto Due = [](float T, float At, float Every) { const int N = static_cast<int>((T - At) / 0.05f + 0.5f); return T >= At - 0.001f && N % static_cast<int>(Every / 0.05f + 0.5f) == 0; };
		// FIRE only, as often as it is ready again (the thorns are back after 3.5 s)
		const auto Fire = [&](float At) { return [&Due, At](BW& S, float T) { return Due(T, At, 4.f) ? S.OnFire(true) : BW::Events(); }; };
		BW::Events Seen;
		float T = Play(EF::Full, 200.f, Fire(2.f), &Seen);
		Check(T > 6.5f && T < 6.8f && Seen.bByFire && Seen.bClimb && !Seen.bByPress, "FIRE only, never chose: the second one opens it (" + std::to_string(T) + " s)");
		T = Play(EF::Late, 200.f, Fire(2.f));
		Check(T > 10.5f && T < 10.8f, "FIRE only, Warrior chosen: the third one (" + std::to_string(T) + " s)");
		Check(Play(EF::None, 300.f, Fire(2.f)) < 0.f, "FIRE only, Godslayer: never");
		T = Play(EF::Full, 200.f, Fire(27.f));
		Check(T > 27.5f && T < 27.8f, "the first FIRE of all after 25 s opens it at once (" + std::to_string(T) + " s)");
		T = Play(EF::Late, 200.f, Fire(41.f));
		Check(T > 41.5f && T < 41.8f, "Warrior chosen: after 40 s");
		// PULL only: one hook, held
		const auto Pull = [&](float At) { return [&Due, At](BW& S, float Now) { return Due(Now, At, 3.f) ? S.OnPull(6.f, 0.f) : BW::Events(); }; };
		Seen = BW::Events();
		T = Play(EF::Full, 200.f, Pull(3.f), &Seen);
		Check(T > 15.4f && T < 15.8f && Seen.bByChain && !Seen.bClimb, "PULL only, never chose: the held chain lights at 15 s (" + std::to_string(T) + " s)");
		T = Play(EF::Full, 200.f, Pull(20.f));
		Check(T > 22.5f && T < 22.8f, "a chain hooked later than that lights after 2 s (" + std::to_string(T) + " s)");
		T = Play(EF::Late, 200.f, Pull(3.f));
		Check(T > 25.5f && T < 25.8f, "PULL only, Warrior chosen: at 25 s (" + std::to_string(T) + " s)");
		Check(Play(EF::None, 300.f, Pull(3.f)) < 0.f, "PULL only, Godslayer: never");
		// ATTACK only
		const auto Hit = [&](float At) { return [&Due, At](BW& S, float Now) { return Due(Now, At, 1.f) ? S.OnPress() : BW::Events(); }; };
		Seen = BW::Events();
		T = Play(EF::Full, 200.f, Hit(2.f), &Seen);
		Check(T > 40.5f && T < 41.8f && Seen.bByPress && Seen.bClimb && Seen.bBurn && !Seen.bRegrow, "ATTACK only, never chose: the first press after 40 s (" + std::to_string(T) + " s)");
		T = Play(EF::Late, 200.f, Hit(2.f));
		Check(T > 70.5f && T < 71.8f, "ATTACK only, Warrior chosen: after 70 s (" + std::to_string(T) + " s)");
		Check(Play(EF::None, 300.f, Hit(2.f)) < 0.f, "ATTACK only, Godslayer: never");
		// nothing pressed: it never opens by itself, for nobody
		for (const EF Who : { EF::Full, EF::Late, EF::None }) Check(Play(Who, 600.f, [](BW&, float) { return BW::Events(); }) < 0.f, "nothing pressed for ten minutes: closed");
		// the press with a chain hanging there lights that chain
		{
			BW S;
			S.Arm(HintLadder::ESetting::Standard, true, Late);
			for (int I = 0; I < 1402; ++I) S.Tick(0.05f, true, true);
			Check(S.PressDue() && S.OnPull(6.f, 0.f).bTaut, "the hook as ever");
			const BW::Events E = S.OnPress();
			Check(E.bRun && E.bByPress && !E.bClimb && !E.bBurn && S.Hold.IsRunning() && !S.OnPress().Any() && !S.OnFire(true).Any(), "and the press runs up the chain he has just thrown, once");
		}
		// the clock: only play at the gate counts, a long frame is no ten seconds, and a new start begins anew
		{
			BW S;
			S.Arm(HintLadder::ESetting::Standard, true, Full);
			for (int I = 0; I < 2000; ++I) { S.Tick(0.05f, true, false); S.Tick(0.05f, false, true); }
			Check(S.AtGate == 0.f && !S.PressDue() && !S.OnPress().Any(), "in the court, on the path, in a scene or a menu the gate's clock stands");
			Check(S.Hints.Level == 0, "and the spoken hints wait too");
			S.Tick(60.f, true, true);
			Check(S.AtGate <= 0.25f, "an app back from the background does not open it");
			S.OnFire(true);
			S.Arm(HintLadder::ESetting::Standard, true, Full);
			Check(S.WallFires == 0 && S.AtGate == 0.f && !S.bFireWaits && !S.bClimbing, "armed anew: all from the start");
			Check(!S.OnFire(false).bRun && S.WallFires == 0, "a FIRE that does not reach the wall is no try");
		}
		// a fire that climbs: nothing grows back under it, and it ends as every solve
		{
			BW S;
			S.Arm(HintLadder::ESetting::Standard, true, Full);
			S.OnFire(true);
			for (int I = 0; I < 28; ++I) S.Tick(0.05f, true, true);
			const BW::Events E = S.OnFire(true);
			Check(E.bRun && E.bClimb && !E.bBurn && S.Wall == BW::EWall::Burnt, "a second FIRE into the burning thorns climbs too");
			bool bGrew = false;
			for (int I = 0; I < 13; ++I) bGrew |= S.Tick(0.05f, true, true).bRegrow;
			Check(!bGrew && S.bSolved && !S.IsWallBlocking(), "and the thorns do not grow back under it");
		}
		// the words: one order, the button's own word first, short enough to read on the run
		for (const char* W : { BW::PullLine, BW::RegrowPull, BW::NowFire, BW::GoalPull, BW::GoalFire }) Check(std::string(W).size() <= 30, std::string("short: ") + W);
		Check(std::string(BW::PullLine).find("PULL") == 0 && std::string(BW::RegrowPull).find("PULL the ring") != std::string::npos && std::string(BW::RegrowPull).find("FIRE") == std::string::npos && std::string(BW::NowFire).find("FIRE") != std::string::npos, "one order at a time");
		Check(PhoneButtonForE("pull the ring") == "PULL", "the prompt's button is PULL, not USE");
		Check(BW::ClimbLookSeconds < ChainFire::RunSeconds + 0.5f, "the lens is back on him when the bell falls");
		for (const float Frame : { 1.f / 60.f, 1.f / 30.f, 1.f / 24.f, 0.05f, 1.f / 15.f, 1.f / 12.f, 0.1f, 0.125f })
		{
			// PULL and a kept FIRE: the look at the ring cut to ClimbLookSeconds as the fire starts, against the bell at a slow phone's pictures
			ChainFire Run;
			Run.Start();
			int Look = 0, Bell = 0;
			for (float Left = BW::ClimbLookSeconds; Left > 0.f; Left -= Frame) ++Look;
			while (!Run.Tick(Frame)) ++Bell;
			for (float Burn = 0.f; Burn < 0.5f; Burn += Frame) ++Bell;
			Check(Look < Bell, "the bell's own look is not refused at " + std::to_string(static_cast<int>(1.f / Frame + 0.5f)) + " pictures a second");
		}
	}

	Group = "puzzle save";
	{
		PuzzleRecord R{ PuzzleSave::Bellward, 142, 2, 1 };
		const std::string Line = PuzzleSave::Encode(R);
		PuzzleRecord Back;
		Check(Line == "bellward|142|2|1" && PuzzleSave::Decode(Line, Back) && Back.Id == "bellward" && Back.Seconds == 142 && Back.Level == 2 && Back.Taps == 1 && !Back.Unaided(), "save: a record round-trips");
		for (const char* Bad : { "", "bellward", "bellward|1|2", "bellward|1|2|3|4", "|1|2|3", "bellward|-1|0|0", "bellward|x|0|0", "bellward|1||0", "bellward|9999999999|0|0" })
			Check(!PuzzleSave::Decode(Bad, Back), std::string("save: a malformed record is refused: '") + Bad + "'");
		Check(PuzzleSave::ChapterOf("bellward") == 1 && PuzzleSave::ChapterOf("nope") == 0, "save: the Bellward Seal is Chapter I's");
		std::vector<std::string> Solved;
		PuzzleSave::MarkSolved(Solved, PuzzleSave::Bellward);
		PuzzleSave::MarkSolved(Solved, PuzzleSave::Bellward);
		Check(Solved.size() == 1 && PuzzleSave::IsSolved(Solved, "bellward"), "save: solved once, listed once");
		// a 1.0.29 save read back; an old save (version 0, no fields) and a version-0 file that somehow lists ids
		Check(PuzzleSave::SolvedOnLoad(PuzzleSave::Version, Solved) == Solved, "save: a 1.0.29 save keeps its solved puzzles");
		Check(PuzzleSave::SolvedOnLoad(0, {}).empty() && PuzzleSave::SolvedOnLoad(0, { "bellward" }).empty(), "save: a save from before 1.0.29 loads with every puzzle unsolved");
		Check(PuzzleSave::SolvedOnLoad(PuzzleSave::Version + 3, { "bellward", "future_puzzle", "bellward" }) == std::vector<std::string>{ "bellward" }, "save: a later build's unknown puzzles and repeats are dropped");
		// a chapter played again from its first checkpoint closes its puzzles; Continue's checkpoints keep them
		std::vector<std::string> Play = { "bellward" };
		PuzzleSave::OnCheckpoint(Play, 1, "trial");
		PuzzleSave::OnCheckpoint(Play, 1, "boss");
		PuzzleSave::OnCheckpoint(Play, 2, "dawn");
		Check(Play.size() == 1, "save: the trial, boss and later chapters' checkpoints keep the gate open");
		PuzzleSave::OnCheckpoint(Play, 1, "arrival");
		Check(Play.empty(), "save: Chapter I from its arrival (New Game, Chapter Select) closes the gate again");
		std::vector<std::string> Log;
		PuzzleSave::Log(Log, { "bellward", 300, 3, 2 });
		PuzzleSave::Log(Log, { "bellward", 200, 3, 1 });
		Check(Log.size() == 1 && Log[0] == "bellward|200|3|1", "save log: a faster aided solve replaces a slower aided one");
		PuzzleSave::Log(Log, { "bellward", 400, 1, 0 });
		Check(Log[0] == "bellward|400|1|0", "save log: an unaided solve beats any aided one");
		PuzzleSave::Log(Log, { "bellward", 100, 3, 2 });
		Check(Log.size() == 1 && Log[0] == "bellward|400|1|0", "save log: an aided solve never replaces an unaided one");
		const std::map<std::string, std::string> Props = SaveClassProps(ReadFile(Root + "/LastGod/Source/LastGod/Public/LGSave.h"), "ULGSaveGame");
		Check(Props.count("puzzleversion") && Props.at("puzzleversion") == "IntProperty", "save class: PuzzleVersion is an int");
		Check(Props.count("solved") && Props.at("solved") == "ArrayProperty<StrProperty>" && Props.count("puzzlelog") && Props.at("puzzlelog") == "ArrayProperty<StrProperty>", "save class: Solved and PuzzleLog are string lists");
	}

	// ---- the HD texture pack (who asks, download / resume / failure), its wiring, saves from 1.0.30 ----
	{
		Group = "tier";
		using LGCore::Tier;
		using P = Tier::EPack;
		using Er = Tier::EError;
		const long long GB = 1024LL * 1024 * 1024;
		Check(Tier::WantsHD(8 * GB, true, -1), "tier: an 8 GB phone on a High/Epic profile asks for the HD pack");
		Check(Tier::WantsHD(5662LL * 1024 * 1024, true, -1), "tier: a 6 GB phone reporting 5.53 GiB still asks");
		Check(!Tier::WantsHD(8 * GB, false, -1), "tier: an 8 GB phone on a Low/Mid/LowEnd profile (Redmi 12, Helio G88) never asks: its download is 1.0.30's");
		Check(!Tier::WantsHD(4 * GB, true, -1), "tier: a 4 GB phone never asks, whatever its GPU");
		Check(Tier::WantsHD(2 * GB, false, 1) && !Tier::WantsHD(16 * GB, true, 0), "tier: the QA files force it on (emulator) or off");
		int NCaps = 0;
		Tier::HdCaps(NCaps);
		Check(NCaps == 14, "tier: the run-time HD caps cover fourteen texture groups");
		Check(Tier::HdPoolMB(600) == 900 && Tier::HdPoolMB(800) == 1200 && Tier::HdPoolMB(900) == 1400, "tier: HD streaming pools 900 / 1200 / 1400 MB, as the cook's configs");
		// download: first launch on a capable phone
		Tier::PackState S;
		Tier::Step St = Tier::Next(S, P::NotInstalled, Er::None, 0, 0, 0);
		Check(St.Action == Tier::EAction::Request && S.bRequested, "pack: not on the phone -> one download request");
		St = Tier::Next(S, P::NotInstalled, Er::None, 1, 0, 0);
		Check(St.Action == Tier::EAction::None, "pack: no second request while Play has not picked it up yet");
		St = Tier::Next(S, P::Downloading, Er::None, 2, 205LL * 1024 * 1024, 820LL * 1024 * 1024);
		Check(St.Action == Tier::EAction::None && St.Line == "Downloading HD textures: 25% of 820 MB", "pack: progress line (" + St.Line + ")");
		St = Tier::Next(S, P::WaitingForWifi, Er::None, 3, 0, 820LL * 1024 * 1024);
		Check(St.Action == Tier::EAction::None && St.Line == "HD textures will download on Wi-Fi (820 MB)", "pack: on mobile data it waits for Wi-Fi, no prompt");
		St = Tier::Next(S, P::Completed, Er::None, 4, 1, 1);
		Check(St.Action == Tier::EAction::None && St.Line.find("next time you start") != std::string::npos, "pack: downloaded -> applied at the next launch (no mid-game swap)");
		// resume: the next launch finds Play still downloading (it keeps going in the background): no new request
		Tier::PackState R2;
		St = Tier::Next(R2, P::Downloading, Er::None, 0, 600, 1000);
		Check(St.Action == Tier::EAction::None && !R2.bRequested && St.Line.find("60%") != std::string::npos, "pack resume: a download running from the last launch is followed, not restarted");
		// resume: Play dropped a half download (it reports Not installed again): asked once more
		St = Tier::Next(R2, P::NotInstalled, Er::None, 5, 0, 0);
		Check(St.Action == Tier::EAction::Request, "pack resume: a dropped half download is asked for again");
		// mounted at launch: silent
		Tier::PackState M2; M2.bMounted = true;
		St = Tier::Next(M2, P::Completed, Er::None, 0, 1, 1);
		Check(St.Action == Tier::EAction::None && St.Line.empty(), "pack: HD mounted -> no line, no request");
		// failure: network errors retry after 30, 60, 120 s, then stop for the session
		Tier::PackState Fl;
		Tier::Next(Fl, P::NotInstalled, Er::None, 0, 0, 0);
		St = Tier::Next(Fl, P::Failed, Er::Network, 10, 0, 0);
		Check(St.Action == Tier::EAction::None && Fl.NextRetryAt == 40 && St.Line.find("again in 30 s") != std::string::npos, "pack failure: first retry planned 30 s later (" + St.Line + ")");
		St = Tier::Next(Fl, P::Failed, Er::Network, 39, 0, 0);
		Check(St.Action == Tier::EAction::None, "pack failure: no retry before the delay");
		St = Tier::Next(Fl, P::Failed, Er::Network, 40, 0, 0);
		Check(St.Action == Tier::EAction::Request && Fl.Retries == 1, "pack failure: retry 1 at 30 s");
		Tier::Next(Fl, P::Failed, Er::Network, 41, 0, 0);
		Check(Fl.NextRetryAt == 101, "pack failure: retry 2 planned 60 s later");
		St = Tier::Next(Fl, P::Failed, Er::Network, 101, 0, 0);
		Tier::Next(Fl, P::Failed, Er::Network, 102, 0, 0);
		St = Tier::Next(Fl, P::Failed, Er::Network, 222, 0, 0);
		Check(St.Action == Tier::EAction::Request && Fl.Retries == 3, "pack failure: retry 3 at 120 s");
		St = Tier::Next(Fl, P::Failed, Er::Network, 1000, 0, 0);
		Check(St.Action == Tier::EAction::None && St.Line.find("standard textures") != std::string::npos, "pack failure: after 3 retries it stops; the game runs on the base textures (offline fallback)");
		Tier::PackState NoSpace;
		Tier::Next(NoSpace, P::NotInstalled, Er::None, 0, 0, 0);
		St = Tier::Next(NoSpace, P::Failed, Er::Storage, 1, 0, 820LL * 1024 * 1024);
		Tier::Step St2 = Tier::Next(NoSpace, P::Failed, Er::Storage, 500, 0, 820LL * 1024 * 1024);
		Check(St.Action == Tier::EAction::None && St2.Action == Tier::EAction::None && St.Line.find("free space") != std::string::npos, "pack failure: no free space -> told once, never retried");
		Tier::PackState Off;
		Tier::Next(Off, P::NotInstalled, Er::None, 0, 0, 0);
		St = Tier::Next(Off, P::Failed, Er::Unavailable, 1, 0, 0);
		Check(St.Action == Tier::EAction::None && St.Line.empty(), "pack: Play unavailable (sideloaded, no Play Store) -> silent, base textures");

		// packs per merged chapter: Chapter One in the OBB, Chapter Two = chunk 2 (fast-follow), Three = chunk 3 (on-demand)
		Check(Tier::ChunkOfMap("/Game/Maps/L_Chapter1_Village") == 0 && Tier::ChunkOfMap("/Game/Maps/L_Chapter2_Rimegorge") == 0 && Tier::ChunkOfMap("L_Chapter3_Cinderwood") == 0, "packs: merged Chapter One's maps (village, gorge, Cinderwood) are in the OBB");
		Check(Tier::ChunkOfMap("L_Chapter4_Stormteeth") == 2 && Tier::ChunkOfMap("L_Chapter5_Kessa") == 2 && Tier::ChunkOfMap("/Game/Maps/L_Chapter6_Undernight.L_Chapter6_Undernight") == 2, "packs: merged Chapter Two's maps -> chunk 2");
		Check(Tier::ChunkOfMap("L_Chapter7_LongHall") == 3 && Tier::ChunkOfMap("L_Chapter8_Hallowmount") == 3 && Tier::ChunkOfMap("/Game/Maps/L_Chapter9_Starwound.L_Chapter9_Starwound") == 3, "packs: merged Chapter Three's maps -> chunk 3");
		Check(Tier::ChapterPack(3, false) == "ch3" && Tier::ChapterPack(2, true) == "ch2_hd" && Tier::ChapterPack(0, false).empty() && Tier::ChapterPack(4, true).empty(), "packs: ch2 / ch3 (+_hd); chunk 0 has no pack");
		Check(Tier::ChunkLabel(2) == "Chapter Two" && Tier::ChunkLabel(3) == "Chapter Three", "packs: chapter labels in Book chapters");
		Check(Tier::IsFastFollow(2, false) && !Tier::IsFastFollow(2, true) && !Tier::IsFastFollow(3, false) && !Tier::IsFastFollow(3, true), "packs: only ch2 is fast-follow; ch3 and every _hd pack are on-demand");
		Check(Tier::ShouldFetch(2, false, 1) && !Tier::ShouldFetch(2, true, 2) && Tier::ShouldFetch(2, true, 3), "packs: ch2 at once, ch2_hd from part III");
		Check(!Tier::ShouldFetch(3, false, 3) && Tier::ShouldFetch(3, false, 4) && Tier::ShouldFetch(3, true, 9) && !Tier::ShouldFetch(0, false, 10) && !Tier::ShouldFetch(4, false, 10), "packs: ch3 only once part IV (Chapter Two) is reached");
		{
			static const char* Maps[] = { "L_Chapter2_Rimegorge", "L_Chapter3_Cinderwood", "L_Chapter4_Stormteeth", "L_Chapter5_Kessa", "L_Chapter6_Undernight", "L_Chapter7_LongHall", "L_Chapter8_Hallowmount", "L_Chapter9_Starwound" };
			const std::string Game = ReadFile(Root + "/LastGod/Config/DefaultGame.ini");
			for (const char* M : Maps)
			{
				const int Want = Tier::ChunkOfMap(M);
				const std::string Rule = std::string(M) + "\",Rules=(Priority=" + (Want == 0 ? "1" : "0") + ",ChunkId=" + std::to_string(Want) + ",";
				Check(Game.find(Rule) != std::string::npos, std::string("packs: DefaultGame.ini puts ") + M + " in chunk " + std::to_string(Want) + " like Tier::ChunkOfMap");
			}
			Check(Game.find("bGenerateChunks=True") != std::string::npos && Game.find("L_Chapter1_Village\",Rules=(Priority=1,ChunkId=0,") != std::string::npos, "packs: chunking on, the village map in chunk 0 at the higher priority");
			const std::string Eng0 = ReadFile(Root + "/LastGod/Config/DefaultEngine.ini");
			int Filters = 0;
			for (int C = 2; C <= 9; ++C) if (Eng0.find("+ObbFilters=-.../pakchunk" + std::to_string(C) + "-*") != std::string::npos) ++Filters;
			Check(Filters == 2 && Eng0.find("+ObbFilters=-.../pakchunk2-*") != std::string::npos && Eng0.find("+ObbFilters=-.../pakchunk3-*") != std::string::npos, "packs: only chunks 2 and 3 are left out of the OBB (" + std::to_string(Filters) + " filters)");
		}
		Tier::PackState Gate;
		St = Tier::Next(Gate, P::NotInstalled, Er::None, 0, 0, 0, "Chapter III", true);
		Check(St.Action == Tier::EAction::Request && St.Line == "Chapter III: starting the download", "chapter gate: missing pack -> requested, line names the chapter");
		Tier::Next(Gate, P::Failed, Er::Network, 1, 0, 0, "Chapter III", true);
		for (double T : { 31.0, 32.0, 92.0, 93.0, 213.0, 214.0 }) Tier::Next(Gate, P::Failed, Er::Network, T, 0, 0, "Chapter III", true);
		St = Tier::Next(Gate, P::Failed, Er::Network, 900, 0, 0, "Chapter III", true);
		Check(St.Action == Tier::EAction::None && St.Line == "Chapter III needs a one-time download: connect to the internet and try again", "chapter gate offline: " + St.Line);
		Tier::PackState GateNoSpace;
		St = Tier::Next(GateNoSpace, P::Failed, Er::Storage, 0, 0, 120LL * 1024 * 1024, "Chapter IV", true);
		Check(St.Line == "Not enough free space for Chapter IV (120 MB): free some space and try again", "chapter gate storage: " + St.Line);
		// the gate's reason, Retry and Back
		Check(St.Block == Tier::EBlock::NoSpace, "gate: no space blocks the chapter with its reason");
		// a pack on the phone is mounted only while no PSO compiles; a map that opens waits under the gate
		// MountWaitSeconds at most, then mounts anyway; lg.PackMountWaitPSOs 0 mounts at once
		{
			Check(Tier::MountNow(true, false) && Tier::MountNow(true, false, 0.0) && Tier::MountNow(false, true), "pack mount: no compiles (or the switch off): at once");
			Check(!Tier::MountNow(true, true) && !Tier::MountNow(true, true, 0.0) && !Tier::MountNow(true, true, Tier::MountWaitSeconds - 0.01), "pack mount: compiles running: it waits");
			Check(Tier::MountNow(true, true, Tier::MountWaitSeconds) && Tier::MountNow(true, true, 60.0), "pack mount: a map's gate never waits longer than MountWaitSeconds");
			Check(Tier::MountWaitSeconds >= 3.0 && Tier::MountWaitSeconds <= 10.0, "pack mount: the gate's wait is seconds, not minutes");
			// the gate meanwhile: Back only, the chapter named, its own words
			const std::string Line = Tier::PreparingLine(Tier::ChunkLabel(2));
			Check(Line == "Chapter Two downloaded: getting it ready", "pack mount: the gate's line (" + Line + ")");
			const std::string Body = Tier::GateBody(Tier::EBlock::None, Line);
			Check(Body.find(Line) != std::string::npos && Body.find("opens by itself") != std::string::npos && Tier::GateRows(Tier::EBlock::None) == std::vector<std::string>({ "Back" }), "pack mount: the gate says it opens by itself, with Back only");
		}
		{
			Tier::PackState G7;
			St = Tier::Next(G7, P::NotInstalled, Er::None, 0, 0, 0, "Chapter Three", true);
			Check(St.Block == Tier::EBlock::None && Tier::GateRows(St.Block).size() == 1 && Tier::GateRows(St.Block)[0] == "Back", "gate: while the pack is requested only Back shows (no Retry to press)");
			St = Tier::Next(G7, P::Downloading, Er::None, 1, 10, 100, "Chapter Three", true);
			Check(St.Block == Tier::EBlock::None, "gate: downloading is not blocked");
			St = Tier::Next(G7, P::Failed, Er::Network, 2, 0, 0, "Chapter Three", true);
			Check(St.Block == Tier::EBlock::Offline && St.Action == Tier::EAction::None, "gate: a network failure shows No connection at once (Retry / Back), the automatic retry still counts down");
			Check(Tier::GateRows(St.Block) == std::vector<std::string>({ "Retry", "Back" }), "gate: blocked -> Retry and Back");
			for (double T : { 40.0, 41.0, 120.0, 121.0, 300.0, 301.0 }) Tier::Next(G7, P::Failed, Er::Network, T, 0, 0, "Chapter Three", true);
			St = Tier::Next(G7, P::Failed, Er::Network, 1000, 0, 0, "Chapter Three", true);
			Check(St.Block == Tier::EBlock::Offline && G7.Retries == Tier::MaxRetries && St.Action == Tier::EAction::None, "gate: retries used up -> offline, nothing asked any more");
			Tier::Retry(G7);
			Check(G7.Retries == 0 && !G7.bRequested && G7.NextRetryAt < 0, "gate: Retry resets the retries");
			St = Tier::Next(G7, P::Failed, Er::Network, 1001, 0, 0, "Chapter Three", true);
			Check(St.Action == Tier::EAction::None && St.Block == Tier::EBlock::Offline, "gate: after Retry a failed status plans a fresh retry");
			Tier::Retry(G7);
			St = Tier::Next(G7, P::NotInstalled, Er::None, 1002, 0, 0, "Chapter Three", true);
			Check(St.Action == Tier::EAction::Request && St.Block == Tier::EBlock::None, "gate: Retry with the pack not on the phone asks Play again at once");
			Tier::PackState G8;
			Tier::Next(G8, P::NotInstalled, Er::None, 0, 0, 0, "Chapter Two", true);
			St = Tier::Next(G8, P::Failed, Er::Other, 1, 0, 0, "Chapter Two", true);
			Check(St.Block == Tier::EBlock::Failed, "gate: another failure shows The download failed");
			Tier::PackState G9;
			Tier::Next(G9, P::NotInstalled, Er::None, 0, 0, 0, "Chapter Two", true);
			St = Tier::Next(G9, P::Failed, Er::Unavailable, 1, 0, 0, "Chapter Two", true);
			Check(St.Block == Tier::EBlock::Unavailable, "gate: not available (sideloaded) blocks with its reason");
			Tier::PackState G10;
			St = Tier::Next(G10, P::NeedsConfirmation, Er::None, 0, 0, 0, "Chapter Two", true);
			Check(St.Block == Tier::EBlock::Unavailable, "gate: needs the Play install blocks");
			// the HD tier never blocks anything
			Tier::PackState HdGate;
			Tier::Next(HdGate, P::NotInstalled, Er::None, 0, 0, 0);
			for (Er E : { Er::Network, Er::Storage, Er::Unavailable, Er::Other }) Check(Tier::Next(HdGate, P::Failed, E, 5, 0, 0).Block == Tier::EBlock::None, "gate: the HD pack's failures never block a chapter");
			for (Tier::EBlock B : { Tier::EBlock::None, Tier::EBlock::Offline, Tier::EBlock::NoSpace, Tier::EBlock::Unavailable, Tier::EBlock::Failed })
			{
				const std::string Body = Tier::GateBody(B, "Chapter Three: x");
				Check(!Tier::GateReason(B).empty() && Body.find(Tier::GateReason(B)) == 0 && Body.find("Chapter Three: x") != std::string::npos && Body.find("progress is kept") != std::string::npos, "gate body: reason, line, progress kept (" + Tier::GateReason(B) + ")");
				Check(Tier::GateRows(B).back() == "Back", "gate: Back is always the last row");
			}
			Check(Tier::GateReason(Tier::EBlock::Offline) == "No connection" && Tier::GateReason(Tier::EBlock::NoSpace) == "Not enough free space" && Tier::GateReason(Tier::EBlock::Failed) == "The download failed", "gate reasons in plain words");
			Check(Tier::GateBody(Tier::EBlock::None, "").find("Waiting for Google Play") != std::string::npos, "gate: an empty line still says something");
			// HD: Settings Off, the notice, the row
			Check(!Tier::WantsHD(8 * GB, true, -1, true) && Tier::WantsHD(8 * GB, true, -1, false), "HD: Settings > HD textures Off stops a capable phone asking");
			Check(Tier::WantsHD(2 * GB, false, 1, true), "HD: the QA file still forces it (emulator)");
			Check(Tier::ShowHDNotice(true, true, false, false), "HD notice: a capable phone downloading it sees it once");
			Check(!Tier::ShowHDNotice(true, true, false, true) && !Tier::ShowHDNotice(true, true, true, false) && !Tier::ShowHDNotice(false, false, false, false) && !Tier::ShowHDNotice(true, false, false, false), "HD notice: never twice, never once it is on, never on other phones or with HD off");
			const std::string Note = Tier::HDNoticeText(709LL * 1024 * 1024);
			Check(Note.find("709 MB") != std::string::npos && Note.find("next time you start") != std::string::npos && Note.find("Settings > HD textures") != std::string::npos, "HD notice: size, when it applies, how to turn it off: " + Note);
			Check(Tier::HDSettingRow(true) == "HD textures   < On >" && Tier::HDSettingRow(false) == "HD textures   < Off >", "HD Settings row");
			Check(Tier::HDSettingLine(true, false, "Downloading HD textures: 5% of 709 MB") == "Downloading HD textures: 5% of 709 MB" && Tier::HDSettingLine(true, true, "x") == "HD textures are on." && Tier::HDSettingLine(false, true, "").find("next start") != std::string::npos, "HD Settings line");
		}
		const std::string SaveCpp = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGSave.cpp");
		Check(SaveCpp.find("LGPacks::PrepareMap(Map, Line)") != std::string::npos, "chapter gate: OpenChapter asks LGPacks before opening a chapter map");
		{
			// wiring: the gate is a menu page (nothing behind it can be played), Retry asks again, Back cancels
			const std::string MenuCpp = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGMenu.cpp");
			Check(SaveCpp.find("Menu->OpenGate(Map, Line, LGPacks::BlockOf(Map))") != std::string::npos && SaveCpp.find("Menu->UpdateGate(L, Block)") != std::string::npos && SaveCpp.find("!Menu->IsGateFor(Map)") != std::string::npos, "gate: OpenChapter opens the gate page and refreshes it; Back stops the poll");
			Check(MenuCpp.find("LGCore::Tier::GateRows(") != std::string::npos && MenuCpp.find("LGPacks::RetryMap(GateMap)") != std::string::npos && MenuCpp.find("S->CancelOpen()") != std::string::npos, "gate: the page's rows come from Tier::GateRows, Retry calls RetryMap, Back cancels the pending open");
			Check(MenuCpp.find("TEXT(\"devMenu=1\")") != std::string::npos && MenuCpp.find("M->IsMenuBackdrop()) { Page = ELGMenuPage::Main;") != std::string::npos, "gate: Back goes to the title menu (or the title screen from a chapter's end)");
			Check(MenuCpp.find("LGCore::Tier::HDSettingRow(LGPacks::HDUserOn())") != std::string::npos && MenuCpp.find("LGPacks::SetHDUserOn(!LGPacks::HDUserOn())") != std::string::npos, "HD: the Settings row reads and flips the HD setting");
			Check(MenuCpp.find("LGCore::Tier::ShowHDNotice(LGPacks::HDCapable(), LGPacks::HDWanted(), LGPacks::HDOn(), S->GetSettings()->bHDNoticeSeen)") != std::string::npos && MenuCpp.find("bHDNoticeSeen = true") != std::string::npos, "HD: the one-time notice over the title menu, marked seen");
			const std::string PacksCpp = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGPacks.cpp");
			Check(PacksCpp.find("QaForce(), UserOff())") != std::string::npos && PacksCpp.find("R.Block = St.Block;") != std::string::npos, "HD: LGPacks reads Settings > HD textures Off at the start and keeps each pack's block");
			// a phone that has HD packs and draws HD textures no more (the PowerVR B-Series, from now on)
			using Packs = std::vector<bool>; // (true = the HD copy)
			Check(Tier::MountOrder(true, false) == Packs({ true, false }) && Tier::MountOrder(true, true) == Packs({ true, false }), "HD packs: where they are wanted the HD copy first, then the standard one, as before");
			Check(Tier::MountOrder(false, false) == Packs({ false, true }), "HD packs: where they are not, the standard one, and the HD copy if it is the only one: the chapter opens without a download");
			Check(Tier::MountOrder(false, true) == Packs({ false }), "HD packs: never from a copy Play was just told to remove");
			for (const bool bThere : { false, true })
			{
				Check(!Tier::HDLeaves(false, bThere), "HD packs: nothing is removed while offline");
				Check(Tier::HDLeaves(true, bThere) == bThere, "HD packs: online one goes only where the standard one is on the phone too");
			}
			// a player with only ch3_hd on the phone turns HD textures off, or takes "Switch to Balanced" on the lag
			// card. At the next start with a connection his only copy of Chapter Three was removed, and Continue met
			// the download gate. It stays, and the chapter is played from it at the standard sizes
			Check(!Tier::HDLeaves(true, false) && Tier::MountOrder(false, false).back(), "HD packs: HD turned off by the player, only the HD copy of a chapter there: it does not go, and the chapter opens from it");
			Check(Tier::HDLeaves(true, true), "HD packs: lgtier (its standard one is the game itself) goes at the next start with a connection");
			const size_t Go = PacksCpp.find("if (!GHDWanted && QaForce() < 0)"), Lg = PacksCpp.find("Leaves(TEXT(\"lgtier\"), TEXT(\"hd/pakchunk0-Android_ASTC_P.pak\"), true);"), Mounts = PacksCpp.find("C <= Tier::LastChapterChunk; ++C) MountChunk(C);");
			Check(Go != std::string::npos && Lg != std::string::npos && Mounts != std::string::npos && Go < Lg && Lg < Mounts, "HD packs: what has to go is decided before anything is mounted, never by a QA file");
			Check(PacksCpp.find("if (!Tier::HDLeaves(bOnline, bStandardThere) || (!GHDCapable && !PackOnPhone(Pack, File))) return false;") != std::string::npos && PacksCpp.find("Tier::HDLeaves(bOnline, GHDCapable") == std::string::npos && PacksCpp.find("ENetworkConnectionType::AirplaneMode") != std::string::npos && PacksCpp.find("Tier::MountOrder(GHDWanted, GHDLeaving.Contains(Chunk))") != std::string::npos && PacksCpp.find("GHDLeaving.Add(C);") != std::string::npos, "HD packs: LGPacks asks both rules");
			size_t Removals = 0;
			for (size_t At = 0; (At = PacksCpp.find("::RequestRemoval(", At)) != std::string::npos; ++At) ++Removals;
			Check(Removals == 1, "HD packs: and removes a pack nowhere else");
		}

		const std::string Upl = ReadFile(Root + "/LastGod/Source/LastGod/LastGod_UPL.xml");
		Check(Upl.find("lgPack(\"ch2\", \"fast-follow\", lgStaged, \"pakchunk2-Android_ASTC\"") != std::string::npos && Upl.find("lgPack(\"ch3\", \"on-demand\", lgStaged, \"pakchunk3-Android_ASTC\"") != std::string::npos, "UPL: ch2 fast-follow, ch3 on-demand, from the base cook");
		Check(Upl.find("(2..3).each { n -> lgPack(\"ch\" + n + \"_hd\", \"on-demand\", lgHD") != std::string::npos && Upl.find("deliveryType = \"${delivery}\"") != std::string::npos && Upl.find("(2..9)") == std::string::npos, "UPL: ch2_hd / ch3_hd on-demand from the HD cook; no per-part packs left");
		Check(Upl.find("lgPack(\"lgtier\", \"on-demand\", lgHD, \"pakchunk0-Android_ASTC\", \"hd\", \"pakchunk0-Android_ASTC_P\")") != std::string::npos, "UPL: the HD chunk 0 goes in lgtier (on-demand) as hd/pakchunk0-Android_ASTC_P (mount order 202 over the OBB's)");
		const std::string Profiles = ReadFile(Root + "/LastGod/Config/DefaultDeviceProfiles.ini");
		Check(Profiles.find("Group=TEXTUREGROUP_Character,MinLODSize=1,MaxLODSize=512,") != std::string::npos && Profiles.find("android_tier_hd.py for the HIGH") == std::string::npos, "base tier: the committed profiles keep the 1.0.30 caps (the HD rewrite was restored)");
		const std::string Eng = ReadFile(Root + "/LastGod/Config/DefaultEngine.ini");
		Check(Eng.find("DefaultASTCQualityBySize=2\n") != std::string::npos, "base tier: 8x8 ASTC kept");

		// every saved field of 1.0.30 is still there with the same type
		Group = "save-131";
		const std::map<std::string, std::string> Old = SaveClassProps(ReadFile(Root + "/Tests/saves/LGSave-1.0.30.h"), "ULGSaveGame");
		const std::map<std::string, std::string> Now = SaveClassProps(ReadFile(Root + "/LastGod/Source/LastGod/Public/LGSave.h"), "ULGSaveGame");
		int Same = 0;
		for (const auto& P : Old) if (Now.count(P.first) && Now.at(P.first) == P.second) ++Same;
		Check(Old.size() > 10 && Same == int(Old.size()), "save: all " + std::to_string(Old.size()) + " fields of the 1.0.30 save class are in 1.0.31 with the same types (" + std::to_string(Same) + ")");
	}

	// Book One in three chapters and an epilogue (LGCore/LGBook.h); presentation only
	Group = "book";
	{
		using LGCore::Book;
		int Parts = 0;
		for (int C = 1; C <= Book::Chapters; ++C)
		{
			Parts += Book::LastPartOf(C) - Book::FirstPartOf(C) + 1;
			for (int P = Book::FirstPartOf(C); P <= Book::LastPartOf(C); ++P) Check(Book::ChapterOf(P) == C, "book: part " + std::to_string(P) + " is in chapter " + std::to_string(C));
		}
		Check(Parts == 10 && Book::ChapterOf(0) == 0 && Book::ChapterOf(11) == 0, "book: the ten parts fall into exactly four Book chapters");
		Check(Book::ChapterTitle(1) == "Chapter One \xC2\xB7 First Ember" && Book::ChapterTitle(4) == "Epilogue \xC2\xB7 Embers", "book: chapter titles");
		const Book::Card C4 = Book::CardFor(4, "chapter4", "Chapter IV", "The Stormteeth");
		Check(C4.Kind == Book::ECard::Chapter && C4.Title == "Chapter Two" && C4.Sub == "The Veil-Thorns" && C4.Seconds == 5.f, "book: part IV opens Chapter Two with the full card");
		const Book::Card C5 = Book::CardFor(5, "chapter5", "Chapter V", "The Stilled City");
		Check(C5.Kind == Book::ECard::Place && C5.Title == "Kessa, the Stilled City" && C5.Sub.empty() && C5.Seconds == 2.5f, "book: part V shows a place card, not a chapter card");
		Check(Book::CardFor(2, "chapter2_dawn", "Chapter II", "x").Title == "Ashen Pass, at dawn" && Book::CardFor(10, "chapter10", "Chapter X", "Embers").Title == "Epilogue", "book: dawn place card; the Epilogue card");
		const Book::Card Credits = Book::CardFor(10, "chapter10", "THE LAST GOD", "Thank you for playing");
		Check(Credits.Kind == Book::ECard::Keep && Credits.Title == "THE LAST GOD", "book: the credits' cards are left as written");
		int Full = 0;
		for (int P = 1; P <= 10; ++P) Full += Book::StartsChapter(P);
		Check(Full == 4, "book: four full cards in Book One instead of ten");
		Check(Book::PartStamp(1) == "Ashen Pass \xC2\xB7 done" && Book::PartStamp(3).empty() && Book::PartStamp(6).empty() && Book::PartStamp(10).empty(), "book: part stamps, none where a chapter ends");
		const Book::Card Done = Book::CompleteCard(6, 2 * 3600.f + 4 * 60.f);
		Check(Done.Kind == Book::ECard::Chapter && Done.Title == "Chapter Two complete" && Done.Sub == "The Veil-Thorns \xC2\xB7 2 h 04 min played", "book: chapter-complete card: " + Done.Sub);
		Check(Book::CompleteCard(5, 100.f).Kind == Book::ECard::Keep && Book::PlayTime(38 * 60.f) == "38 min", "book: no complete card mid-chapter; play time words");
		Check(Book::ContinueRow(5, "gate", false) == "Continue  (Chapter Two \xC2\xB7 Kessa, the Stilled City)" && Book::ContinueRow(2, "dawn", false) == "Continue  (Chapter One \xC2\xB7 Ashen Pass, at dawn)", "book: Continue rows");
		for (int P = 1; P <= 10; ++P) Check(Book::ContinueRow(P, "x", false).rfind("Continue", 0) == 0, "book: Continue row starts with Continue (bots pick it)");
		Check(Book::SelectRow(1, 2) == "Chapter One \xC2\xB7 First Ember   (2/3 parts)" && Book::SelectRow(3, 6) == "Chapter Three \xC2\xB7 The Seven Thrones   (not reached)" && Book::SelectRowOpen(2, 4) && !Book::SelectRowOpen(4, 9), "book: Chapter Select rows");
		Check(Book::IsComingSoonRow(Book::ComingSoonRow) && std::string(Book::ComingSoonRow).find("locked") != std::string::npos && !Book::SelectRowOpen(5, 10), "book: the Coming soon card is locked and cannot be opened");
		Check(Book::PartRow(4) == "IV \xC2\xB7 The Stormteeth" && Book::PartsReachedIn(2, 5) == 2, "book: part rows");
		Check(Book::ShowProgressKept(true, false, 5, 5) && !Book::ShowProgressKept(true, true, 5, 5) && !Book::ShowProgressKept(true, false, 1, 1) && !Book::ShowProgressKept(false, false, 5, 5), "book: progress-kept toast once, only for a save mid-Book from before 1.0.31");
		{
			const std::string Blurb = Book::TitleBlurb();
			Check(Blurb.find("Part 1") == std::string::npos && Blurb.find("Part 2") == std::string::npos && Blurb.find("Part ") == std::string::npos, "book: the title blurb no longer says Part 1 / Part 2");
			Check(Blurb.find(Book::ChapterTitle(1)) != std::string::npos && Blurb.find(Book::ChapterTitle(2)) != std::string::npos && Blurb.find(Book::ChapterTitle(3)) != std::string::npos && Blurb.find("Epilogue") != std::string::npos, "book: the title blurb names the three chapters and the Epilogue");
			const std::string MenuSrc = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGMenu.cpp");
			Check(MenuSrc.find("LGCore::Book::TitleBlurb()") != std::string::npos && MenuSrc.find("Part 1: Ashen Pass") == std::string::npos, "book: the title menu draws LGCore::Book::TitleBlurb");
		}
		Check(Book::ProgressKeptWhen(true, false) == Book::EToastWhen::Now, "book: progress-kept toast shows at once with no new-controls card pending");
		Check(Book::ProgressKeptWhen(true, true) == Book::EToastWhen::AfterCard, "book: progress-kept toast waits until the new-controls card is answered (never behind it)");
		Check(Book::ProgressKeptWhen(false, true) == Book::EToastWhen::None && Book::ProgressKeptWhen(false, false) == Book::EToastWhen::None, "book: no progress-kept toast when not due, card or not");
		const std::string Menu = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGMenu.cpp");
		Check(Menu.find("BillingClient") == std::string::npos && Menu.find("SKPayment") == std::string::npos && Menu.find("LGShopRuntime::Buy") != std::string::npos && Menu.find("LGCore::Shop::RestoreRow") != std::string::npos && Menu.find("coming soon") != std::string::npos, "book: the menu asks LGShopRuntime for everything a shop does, and keeps unbuilt chapters as coming soon");
		const std::string Hdr = ReadFile(Root + "/LastGod/Source/LastGod/Public/LGSave.h");
		Check(Hdr.find("UPROPERTY() bool bBookChaptersSeen = false;") != std::string::npos, "book: the save's seen flag defaults to false for old saves");
	}

	// Settings > Graphics (LGCore/LGGraphics.h): resolution, visual effects, the 30 / 60 cap by device profile
	Group = "graphics settings";
	{
		using namespace LGCore::Graphics;
		Check(FrameChoices(true) == std::vector<int>{ 30, 60 } && FrameChoices(false) == std::vector<int>{ 30 }, "frame cap: 30 / 60 where the profile allows 60, 30 only elsewhere");
		Check(FrameCap(60, true) == PhoneFrameRate(60) && FrameCap(30, true) == PhoneFrameRate(30) && FrameCap(45, true) == PhoneFrameRate(45), "frame cap: an allowed phone keeps PhoneFrameRate's rule");
		Check(FrameCap(60, false) == PhoneFrameLimit && FrameCap(30, false) == PhoneFrameLimit && FrameCap(0, false) == PhoneFrameLimit, "frame cap: a saved 60 on a phone that does not allow it runs at PhoneFrameLimit (30)");
		Check(NextFrameRate(30, true) == 60 && NextFrameRate(60, true) == 30 && NextFrameRate(30, false) == 30 && NextFrameRate(60, false) == 30, "frame cap: the row toggles 30 / 60 only where allowed");
		Check(FrameRow(60, true) == "Frame rate   < 60 fps >" && FrameRow(30, true) == "Frame rate   < 30 fps >", "frame cap: the row on an allowed phone");
		Check(FrameRow(60, false) == "Frame rate   30 fps" && FrameRow(60, false).find("   <") == std::string::npos, "frame cap: a 30-only phone shows no arrows (60 is not offered)");
		// boss fights on a fill-bound tier draw fewer pixels (lg.BossScreenScale), never under 50 %
		Check(BossScreenPercent(70.f, false, 0.86f) == 70.f && BossScreenPercent(70.f, true, 1.f) == 70.f, "boss resolution: unchanged out of a fight or at scale 1");
		Check(std::fabs(BossScreenPercent(70.f, true, 0.86f) - 60.2f) < 0.01f, "boss resolution: Smooth's 70 % -> 60 % on the LowEnd tiers");
		Check(BossScreenPercent(55.f, true, 0.5f) == 50.f && BossScreenPercent(45.f, true, 0.8f) == 45.f, "boss resolution: never under 50 % (or under what it was)");
		// the weakest phones' size all through play (lg.PlayScreenScale): the default changes nothing at any size, in or out
		// of a fight; theirs is Smooth's 60 % in play and the same in a boss fight, not 52
		{
			bool bSame = true;
			for (float Pc = 30.f; Pc <= 100.f; Pc += 1.f)
				for (const float BossScale : { 1.f, 0.86f })
					for (const bool bFight : { false, true })
					{
						const float Boss = BossScreenPercent(Pc, bFight, BossScale);
						bSame = bSame && PlayScreenPercent(Pc, Boss, 1.f) == Boss && PlayScreenPercent(Pc, Boss, 0.f) == Boss;
						const float Weak = PlayScreenPercent(Pc, Boss, 0.86f);
						bSame = bSame && Weak <= Boss && Weak <= Pc && (Weak >= 50.f || Weak == Pc);
					}
			Check(bSame, "play resolution: the default leaves every phone's size as it was, and the smaller size never goes under 50 % (or under what it was)");
			const float Fight = BossScreenPercent(70.f, true, 0.86f);
			Check(std::fabs(PlayScreenPercent(70.f, 70.f, 0.86f) - 60.2f) < 0.01f && PlayScreenPercent(70.f, Fight, 0.86f) == Fight, "play resolution: Smooth's 70 % -> 60 % in play and in a boss fight alike, never the two multiplied");
			Check(PlayScreenPercent(100.f, BossScreenPercent(100.f, true, 0.5f), 0.86f) == 50.f, "play resolution: a boss fight's smaller size still counts");
		}
		{
			const std::string Dp = ReadFile(Root + "/LastGod/Config/DefaultDeviceProfiles.ini"), Pf = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGPerf.cpp");
			const size_t Le = Dp.find("[Android_LowEnd DeviceProfile]");
			Check(Le != std::string::npos && Dp.find("+CVars=lg.BossScreenScale=0.86", Le) < Dp.find("\n[", Le + 1), "boss resolution: set for Android_LowEnd (and its LowEnd_HD / Mali children)");
			Check(Pf.find("BossScreenPercent(LGCore::Graphics::ScreenPercent(Cut.ScreenPercent, Res), bBossFight") != std::string::npos, "boss resolution: the governor applies it with the player's resolution");
			Check(Pf.find("CVarPlayScreenScale(TEXT(\"lg.PlayScreenScale\"), 1.f,") != std::string::npos && Pf.find("PlayScreenPercent(LGCore::Graphics::ScreenPercent(Cut.ScreenPercent, Res), Boss, CVarPlayScreenScale.GetValueOnGameThread())") != std::string::npos,
				"play resolution: 1 by default, taken after the boss fight's size, on top of the governor and the player's resolution");
			// a hidden boss (a later boss's wind ride, the vanish strike) keeps the fight's resolution; the fight ends 4 s later
			const size_t Bc = Pf.find("BossCheck = 0.5;");
			const std::string Blk = Bc == std::string::npos ? std::string() : Pf.substr(Bc, 1700);
			Check(!Blk.empty() && Blk.find("IsHidden()") == std::string::npos, "boss resolution: a vanished boss still counts as the fight");
			Check(Blk.find("BossGone >= 4.0") != std::string::npos, "boss resolution: the fight ends only after 4 s with no boss near");
		}
		// 30 / 60 / 90 / 120 by what the screen shows, apart from the presets
		Check(FrameChoices(false, { 60, 90, 120 }) == std::vector<int>{ 30 }, "frame rate: a LowEnd tier (no lg.Allow60) stays at 30 whatever its screen");
		Check(FrameChoices(true, { 60 }) == std::vector<int>{ 30, 60 } && FrameChoices(true, {}) == std::vector<int>{ 30, 60 }, "frame rate: a 60 Hz screen (or none known) offers 30 / 60");
		Check(FrameChoices(true, { 60, 90 }) == std::vector<int>{ 30, 60, 90 }, "frame rate: a 90 Hz screen offers 90");
		Check(FrameChoices(true, { 60, 120 }) == std::vector<int>{ 30, 60, 120 }, "frame rate: 120 Hz offers 120 (and no 90: 120 is not a multiple of 90)");
		Check(FrameChoices(true, { 60, 90, 120 }) == std::vector<int>{ 30, 60, 90, 120 }, "frame rate: all four where the screen has all three modes");
		Check(FrameChoices(true, { 90 }) == std::vector<int>{ 30, 90 }, "frame rate: no 60 on a screen with only a 90 Hz mode");
		Check(DefaultFrameRate(true, { 30, 60, 90 }) == 60 && DefaultFrameRate(false, { 30 }) == 30 && DefaultFrameRate(true, { 30, 90 }) == 30, "frame rate: the default is 60 where capable, else 30; never over 60 unasked");
		Check(EffectiveFrameRate(30, false, true, { 30, 60, 120 }) == 60, "frame rate: never picked on a capable phone runs 60");
		Check(EffectiveFrameRate(30, true, true, { 30, 60, 120 }) == 30, "frame rate: a picked 30 stays 30");
		Check(EffectiveFrameRate(120, true, true, { 30, 60, 120 }) == 120 && EffectiveFrameRate(120, true, true, { 30, 60 }) == 60, "frame rate: a picked 120 runs 120, or the best under it");
		Check(EffectiveFrameRate(60, false, false, { 30 }) == 30 && EffectiveFrameRate(90, true, true, { 30, 60 }) == 60, "frame rate: a saved rate the phone cannot show comes down");
		Check(EffectiveFrameRate(60, false, true, { 30, 60 }) == 60, "frame rate: a pre-1.0.38 save that held 60 counts as picked");
		for (int C : { 30, 60, 90, 120 }) Check(NextFrameRate(NextFrameRate(C, { 30, 60, 90, 120 }), { 30, 60, 90, 120 }, -1) == C && NextFrameRate(NextFrameRate(C, { 30, 60, 90, 120 }, -1), { 30, 60, 90, 120 }) == C, "frame rate: one step on and one back is where it was");
		Check(NextFrameRate(30, { 30, 60 }, -1) == 60 && NextFrameRate(30, std::vector<int>{ 30 }, -1) == 30, "frame rate: back from the lowest is the highest");
		Check(NextFrameRate(30, { 30, 60, 90, 120 }) == 60 && NextFrameRate(60, { 30, 60, 90, 120 }) == 90 && NextFrameRate(120, { 30, 60, 90, 120 }) == 30 && NextFrameRate(30, std::vector<int>{ 30 }) == 30, "frame rate: the row steps up and wraps");
		Check(FrameRow(90, { 30, 60, 90 }) == "Frame rate   < 90 fps >" && FrameRow(30, std::vector<int>{ 30 }) == "Frame rate   30 fps", "frame rate: the row");
		Check(FrameNote(30).empty() && FrameNote(60).find("battery") != std::string::npos && FrameNote(120).find("battery") != std::string::npos, "frame rate: over 30 the page says it uses more battery");
		{
			const std::string Menu = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGMenu.cpp"), Perf = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGPerf.cpp"), Sv = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGSave.cpp");
			Check(Menu.find("bFrameRateChosen = true") != std::string::npos && Menu.find("FrameNote(") != std::string::npos, "frame rate: the row records the pick and the page shows the note");
			Check(Perf.find("ULGSaveSubsystem::FrameRateOf(Set)") != std::string::npos && Perf.find("FrameCap(") == std::string::npos, "frame rate: the governor and lag card aim at the player's rate");
			Check(Sv.find("GetSupportedNativeDisplayRefreshRates") != std::string::npos && Sv.find("GetMaxRefreshRate") != std::string::npos && Sv.find("FPlatformRHIFramePacer::SetFramePace") != std::string::npos, "frame rate: the screen's rates are read (Android modes, iOS maximum) and the display paced");
			const size_t Hz = Sv.find("TArray<int32> ULGSaveSubsystem::DisplayHz()"), HzIos = Sv.find("#elif PLATFORM_IOS", Hz);
			const std::string AndroidHz = Hz == std::string::npos || HzIos == std::string::npos ? std::string() : Sv.substr(Hz, HzIos - Hz), IosHz = HzIos == std::string::npos ? std::string() : Sv.substr(HzIos, Sv.find("#else", HzIos) - HzIos);
			Check(IosHz.find("= static_cast<int32>(FPlatformRHIFramePacer::GetMaxRefreshRate());") != std::string::npos && IosHz.find("FPlatformMisc::GetMaxRefreshRate()") == std::string::npos, "frame rate: an iPhone is offered what the engine's pacer reaches, not what its screen could show");
			Check(EffectiveFrameRate(120, true, true, FrameChoices(true, { 60 })) == 60 && EffectiveFrameRate(90, true, true, FrameChoices(true, { 60 })) == 60 && NextFrameRate(60, FrameChoices(true, { 60 })) == 30, "frame rate: a 90 or 120 saved on such an iPhone runs as 60, and the row goes 30 / 60");
			Check(AndroidHz.find("Hz = FAndroidMisc::GetSupportedNativeDisplayRefreshRates();") != std::string::npos, "frame rate: an Android phone's own modes");
			Check(EffectiveFrameRate(120, true, true, FrameChoices(true, { 60, 120 })) == 120 && EffectiveFrameRate(90, true, true, FrameChoices(true, { 60, 90 })) == 90 && EffectiveFrameRate(120, true, true, FrameChoices(true, { 60, 90, 120 })) == 120, "frame rate: a picked 90 or 120 is kept where the screen has the mode");
			Check(Sv.find("Settings->FrameRate = S.Fps") == std::string::npos, "frame rate: a preset leaves it alone");
			const std::string Dp = ReadFile(Root + "/LastGod/Config/DefaultDeviceProfiles.ini");
			for (const char* M : { "iPhone16", "iPhone16Pro", "iPhone17Pro", "iPhone15Pro", "iPhoneAir" })
			{
				const size_t At = Dp.find(std::string("[") + M + " DeviceProfile]");
				Check(At != std::string::npos && Dp.find("+CVars=lg.Allow60=1", At) < Dp.find("[", At + 1), std::string("frame rate: ") + M + " offers more than 30 (60 by default)");
			}
			Check(Dp.find("[IOS DeviceProfile]") != std::string::npos && Dp.find("+CVars=lg.Allow60=0", Dp.find("[IOS DeviceProfile]")) < Dp.find("[", Dp.find("[IOS DeviceProfile]") + 1), "frame rate: other iOS devices stay at 30");
		}
		Check(SnapResolution(0) == 100 && SnapResolution(100) == 100 && SnapResolution(84) == 80 && SnapResolution(86) == 90 && SnapResolution(10) == 70 && SnapResolution(500) == 100, "resolution: snapped to 70 / 80 / 90 / 100 (an old file reads 100)");
		Check(NextResolution(100, -1) == 90 && NextResolution(70, -1) == 70 && NextResolution(90, 1) == 100 && NextResolution(100, 1) == 100, "resolution: one step a press, clamped");
		Check(ScreenPercent(100, 100) == 100.f && ScreenPercent(85, 80) == 68.f && ScreenPercent(GovernorCutAt(0).ScreenPercent, 70) == 70.f, "resolution: multiplies the governor's screen percentage");
		Check(NextEffects(EffectsAuto, 1) == 0 && NextEffects(EffectsAuto, -1) == EffectsAuto && NextEffects(3, 1) == 3 && NextEffects(0, -1) == EffectsAuto, "effects: Auto, Low .. Epic, clamped");
		Check(EffectsQuality(EffectsAuto, 2, 0) == 2 && EffectsQuality(0, 3, 0) == 0 && EffectsQuality(3, 0, 1) == 2 && EffectsQuality(1, 3, 2) == 0, "effects: Auto follows Graphics quality, a pick overrides it, the governor still cuts");
		Check(EffectsRow(EffectsAuto) == "Visual effects   < Auto >" && EffectsRow(3) == "Visual effects   < Epic >" && ResolutionRow(80) == "Resolution   < 80% >", "graphics rows' text");
		Check(std::string(ResolutionRow(100)).rfind("Effects", 0) != 0 && EffectsRow(0).rfind("Effects", 0) != 0, "the Visual effects row is not taken for the Effects volume row (Adjust matches by prefix)");
		// the device profiles: 60 on High / Epic only
		const std::string Profiles = ReadFile(Root + "/LastGod/Config/DefaultDeviceProfiles.ini");
		auto SectionOf = [&](const std::string& Name)
		{
			const size_t A = Profiles.find("[" + Name + " DeviceProfile]");
			if (A == std::string::npos) return std::string();
			const size_t B = Profiles.find("\n[", A + 1);
			return Profiles.substr(A, B == std::string::npos ? std::string::npos : B - A);
		};
		Check(SectionOf("Android").find("+CVars=lg.Allow60=0") != std::string::npos, "profiles: every Android phone starts with lg.Allow60=0");
		Check(SectionOf("Android_High").find("+CVars=lg.Allow60=1") != std::string::npos && SectionOf("Android_Epic").find("+CVars=lg.Allow60=1") != std::string::npos, "profiles: Android_High / Android_Epic allow 60");
		for (const char* P : { "Android_Low", "Android_Mid", "Android_LowEnd", "Android_LowEnd_Vulkan", "Android_Unknown_Vulkan" })
			Check(SectionOf(P).find("lg.Allow60=1") == std::string::npos, std::string("profiles: ") + P + " does not allow 60");
		const std::string Src = Root + "/LastGod/Source/LastGod";
		const std::string Menu = ReadFile(Src + "/Private/LGMenu.cpp"), Perf = ReadFile(Src + "/Private/LGPerf.cpp"), SaveCpp = ReadFile(Src + "/Private/LGSave.cpp"), SaveH = ReadFile(Src + "/Public/LGSave.h"), MenuH = ReadFile(Src + "/Public/LGMenu.h");
		Check(SaveH.find("UPROPERTY() int32 ResolutionScale = 100;") != std::string::npos && SaveH.find("UPROPERTY() int32 EffectsLevel = -1;") != std::string::npos, "save: resolution and effects in the settings save, defaults for old files");
		Check(SaveCpp.find("TEXT(\"lg.Allow60\"), 1,") != std::string::npos, "lg.Allow60 defaults to 1 where no profile sets it (iOS, a desktop)");
		Check(MenuH.find("Difficulty, Graphics, BookTwo, Paywall, Shop") != std::string::npos, "menu: new pages are added at the end (the touch bot's page numbers hold)");
		for (const char* Call : { "LGCore::Graphics::ResolutionRow(", "LGCore::Graphics::EffectsRow(", "LGCore::Graphics::FrameRow(", "LGCore::Graphics::NextFrameRate(ULGSaveSubsystem::FrameRateOf(Set), ULGSaveSubsystem::FrameChoices(), Dir)",
				 "LGCore::Graphics::NextResolution(", "LGCore::Graphics::NextEffects(", "if (Row == TEXT(\"Graphics\")) Open(ELGMenuPage::Graphics);", "Page != ELGMenuPage::Graphics) || !Set) return;" })
			Check(Menu.find(Call) != std::string::npos, std::string("LGMenu.cpp: ") + Call);
		const size_t AdjustAt = Menu.find("void ULGMenuWidget::Adjust");
		const size_t AdjustEnd = Menu.find("\n}\n", AdjustAt == std::string::npos ? 0 : AdjustAt);
		const std::string Adjust = AdjustAt == std::string::npos || AdjustEnd == std::string::npos ? std::string() : Menu.substr(AdjustAt, AdjustEnd - AdjustAt);
		Check(Adjust.find("S->SaveSettings();") != std::string::npos && Adjust.find("S->ApplySettings(GetWorld());") != std::string::npos, "graphics rows are saved and applied at once (live)");
		const size_t VisAt = Adjust.find("TEXT(\"Visual effects\")"), EffAt = Adjust.find("TEXT(\"Effects\")");
		Check(VisAt != std::string::npos && EffAt != std::string::npos, "Adjust handles Visual effects and the Effects volume separately");
		for (const char* Call : { "LGCore::Graphics::ScreenPercent(Cut.ScreenPercent, Res)", "LGCore::Graphics::EffectsQuality(", "ULGSaveSubsystem::FrameRateOf(Set)" })
			Check(Perf.find(Call) != std::string::npos, std::string("LGPerf.cpp: ") + Call);
		Check(Perf.find("Cut.bForce30 ? static_cast<int32>(LGCore::PhoneFrameLimit) :") != std::string::npos, "the governor's last step still holds 30 (PhoneFrameLimit)");
	}

	// the round 39 music: explore and boss loops 20 s, discovery 4 s
	Group = "music info";
	{
		const std::string Music = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGMusic.cpp");
		Check(Music.find("MW_explore.MW_explore\"), 20.f, 2.5f, true, false }") != std::string::npos, "InfoOf: explore 20 s on the 2.5 s bar (was 80)");
		Check(Music.find("MS_MusicBoss.MS_MusicBoss\"), 20.f, 2.5f, true, true }") != std::string::npos, "InfoOf: boss 20 s on the 2.5 s bar (was 60)");
		Check(Music.find("MW_discovery.MW_discovery\"), 4.f, 0.f, false, false }") != std::string::npos, "InfoOf: discovery a 4 s one-shot (unchanged)");
		for (const char* Kept : { "MS_MusicCombat.MS_MusicCombat\"), 40.f, 2.5f", "MW_tension_stalk.MW_tension_stalk\"), 40.f, 2.5f", "MW_victory.MW_victory\"), 6.f" })
			Check(Music.find(Kept) != std::string::npos, std::string("InfoOf: the kept cue is unchanged: ") + Kept);
		Check(std::fmod(40.0, 20.0) == 0.0 && std::fmod(40.0, 2.5) == 0.0 && std::fmod(20.0, 2.5) == 0.0, "the boss's L1 drums (40 s) are whole boss loops and whole bars");
		Check(Music.find("MS_MusicBossVeyr.MS_MusicBossVeyr") != std::string::npos && Music.find("C == ELGCue::Boss && bVeyrTheme") != std::string::npos, "Veyr's boss loop replaces the shared one while he is the boss");
		Check(Music.find("FMath::Max(Now() + 0.02, StingAt + 1.8)") != std::string::npos, "the victory stinger waits for the hammer sting's ring-out");
		const std::string HammerRt = ReadFile(Root + "/LastGod/Source/LastGod/Private/LGHammerRuntime.cpp");
		Check(HammerRt.find("ULGMusicSubsystem::HammerSting(this);") != std::string::npos, "the finisher's win plays the hammer sting");
	}

	// Android Auto Backup of the save slots only (LastGod_UPL.xml + Build/Android/res/xml)
	Group = "save backup";
	{
		const std::string Upl = ReadFile(Root + "/LastGod/Source/LastGod/LastGod_UPL.xml");
		const std::string Full = ReadFile(Root + "/LastGod/Build/Android/res/xml/lg_backup_rules.xml");
		const std::string Extract = ReadFile(Root + "/LastGod/Build/Android/res/xml/lg_data_extraction_rules.xml");
		Check(Upl.find("<androidManifestUpdates>") != std::string::npos && Upl.find("name=\"android:allowBackup\" value=\"true\"") != std::string::npos, "UPL: allowBackup on the application");
		Check(Upl.find("name=\"android:fullBackupContent\" value=\"@xml/lg_backup_rules\"") != std::string::npos, "UPL: fullBackupContent -> lg_backup_rules (Android 6-11)");
		Check(Upl.find("name=\"android:dataExtractionRules\" value=\"@xml/lg_data_extraction_rules\"") != std::string::npos, "UPL: dataExtractionRules -> lg_data_extraction_rules (Android 12+)");
		const std::string SaveDir = "<include domain=\"file\" path=\"UnrealGame/LastGod/LastGod/Saved/SaveGames/\" />";
		Check(Full.find("<full-backup-content>") != std::string::npos && Full.find(SaveDir) != std::string::npos, "backup rules include Saved/SaveGames (Part1.sav, Settings.sav)");
		Check(Extract.find("<cloud-backup>") != std::string::npos && Extract.find("<device-transfer>") != std::string::npos, "extraction rules cover cloud backup and device transfer");
		size_t N = 0;
		for (size_t At = Extract.find(SaveDir); At != std::string::npos; At = Extract.find(SaveDir, At + 1)) ++N;
		Check(N == 2, "extraction rules include Saved/SaveGames in both");
		// include-only: nothing else (caches, logs, packs, the HD cook) is backed up
		for (const std::string* Rules : { &Full, &Extract })
		{
			size_t Includes = 0;
			for (size_t At = Rules->find("<include "); At != std::string::npos; At = Rules->find("<include ", At + 1)) ++Includes;
			Check(Includes == (Rules == &Full ? 1u : 2u), "only the save directory is included");
			bool bOnlySaves = true;
			for (size_t At = Rules->find("path=\""); At != std::string::npos; At = Rules->find("path=\"", At + 1))
				bOnlySaves = bOnlySaves && Rules->compare(At, 50, "path=\"UnrealGame/LastGod/LastGod/Saved/SaveGames/\"") == 0;
			Check(bOnlySaves && Rules->find("domain=\"root\"") == std::string::npos && Rules->find("domain=\"external\"") == std::string::npos && Rules->find("<exclude") == std::string::npos,
				"every rule path is the save directory (no caches, logs, packs or HD cook; no exclude outside an include, which lint rejects)");
		}
		const std::string Manifest = ReadFile(Root + "/LastGod/Build/Android/ManifestRequirementsOverride.txt");
		Check(Manifest.find("<uses-permission android:name=\"android.permission.INTERNET\" />") != std::string::npos, "INTERNET is asked for in the manifest");
		Check(Manifest.find("ACCESS_WIFI_STATE\" tools:node=\"remove\"") != std::string::npos && Manifest.find("CHECK_LICENSE\" tools:node=\"remove\"") != std::string::npos && Manifest.find("AD_ID\" tools:node=\"remove\"") != std::string::npos, "no Wi-Fi state, licence check or advertising id");
	}

	std::printf("\n%d checks, %d failed\n", Checks, Failures);
	return Failures ? 1 : 0;
}
