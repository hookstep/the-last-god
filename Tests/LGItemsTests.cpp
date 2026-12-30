// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the urns, caches, marked chests, burned stones and cairns the data places
// (LGCore/LGItems.h). Chapter I's Gameplay.json was placed in every map (every Book map's log: "19 things placed from
// Gameplay.json", then the part's own: in the Undernight Chapter I's cairn 1.21 m in the air, an urn 1.40 m, its marked
// chest 2.77 m), and every item was set by a trace from 23 m down to 5 m over sea level, at sea level when it met nothing
// (the Undernight's own urns up to 30 m in the air, the Stormteeth's buried up to 56 m). This checks the rules (whose
// items a map places; the trace's window from an item's own height; what a start inside a solid or a miss leaves), the
// old window against the new on the columns the maps have, then the wiring: the game mode places Gameplay.json only once
// the map's chapter is known and only for Chapter I on its own map, every item is set by ItemFloor from its own "y", the
// log names the file. Every part's data against the level file: Tests/item_seat_test.py.
// Run by Tests/run-tests.sh: items-tests <ue5>.
#include "LGCore/LGItems.h"
#include "LGCore/LGRules.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

static int GChecks = 0, GFailed = 0;
static void Check(bool bOk, const std::string& What)
{
	++GChecks;
	if (!bOk) { ++GFailed; std::printf("FAIL: %s\n", What.c_str()); }
}
static std::string ReadFile(const std::string& P) { std::ifstream F(P, std::ios::binary); std::stringstream S; S << F.rdbuf(); return S.str(); }
static bool Has(const std::string& Hay, const std::string& Needle) { return Hay.find(Needle) != std::string::npos; }
static size_t Count(const std::string& Hay, const std::string& Needle)
{
	size_t N = 0;
	for (size_t At = Hay.find(Needle); At != std::string::npos; At = Hay.find(Needle, At + Needle.size())) ++N;
	return N;
}
// the text of one function, from its signature to the next one at column 0
static std::string Body(const std::string& Src, const std::string& Sig)
{
	const size_t A = Src.find(Sig);
	if (A == std::string::npos) return std::string();
	const size_t B = Src.find("\n}\n", A);
	return Src.substr(A, B == std::string::npos ? std::string::npos : B - A);
}
static bool Near(float A, float B, float Tol = 0.01f) { return std::fabs(A - B) <= Tol; }

// a column of the world under an item: the tops of what is solid there, metres over sea level, and where a solid starts
// under its top (a rock or a beam has a bottom; the ground none)
struct FSolid { float TopM; float BottomM; };
// a trace straight down from FromM to ToM: the first top met, or a start inside a solid, or nothing
struct FHit { bool bHit = false; bool bStartInside = false; float AtM = 0.f; };
static FHit TraceDown(const std::vector<FSolid>& Column, float FromM, float ToM)
{
	FHit H;
	for (const FSolid& S : Column)
		if (S.BottomM < FromM && FromM < S.TopM) { H.bHit = H.bStartInside = true; H.AtM = FromM; return H; }
	for (const FSolid& S : Column)
		if (S.TopM <= FromM && S.TopM >= ToM && (!H.bHit || S.TopM > H.AtM)) { H.bHit = true; H.AtM = S.TopM; }
	return H;
}
// GroundUnder(At + 20 m, 0) - 2 cm, GroundUnder's own trace 3 m up and 15 m down: metres
static float OldSeatM(const std::vector<FSolid>& Column)
{
	const FHit H = TraceDown(Column, 23.f, 5.f);
	return (H.bHit ? H.AtM : 0.f) - 0.02f;
}
// ItemFloor (LGGameplay.cpp) on the rules: metres; How says how it was set
static float NewSeatM(const std::vector<FSolid>& Column, bool bOwn, float OwnM, LGCore::Items::ESeat* How = nullptr)
{
	namespace I = LGCore::Items;
	const I::FWindow W = I::Window(bOwn, OwnM);
	const FHit H = TraceDown(Column, W.FromM, W.ToM);
	I::ESeat S = I::Judge(H.bHit, H.bStartInside);
	if (S == I::ESeat::Missed && bOwn)
	{
		const I::FWindow All = I::Window(false, 0.f);
		const FHit Wide = TraceDown(Column, All.FromM, All.ToM);
		if (I::Judge(Wide.bHit, Wide.bStartInside) == I::ESeat::Floor)
		{
			if (How) *How = I::ESeat::Floor;
			return I::SeatCm(I::ESeat::Floor, Wide.AtM * 100.f, bOwn, OwnM) / 100.f;
		}
	}
	if (How) *How = S;
	return I::SeatCm(S, H.AtM * 100.f, bOwn, OwnM) / 100.f;
}

int main(int Argc, char** Argv)
{
	namespace I = LGCore::Items;
	const std::string Ue5 = Argc > 1 ? Argv[1] : "..";

	// ---- whose: Gameplay.json only for Chapter I on its own map
	Check(I::PlacesChapterOneItems(LGCore::ChapterOfMap("L_Chapter1_Village"), 1), "Chapter I on the village places Gameplay.json");
	Check(I::PlacesChapterOneItems(LGCore::ChapterOfMap("UEDPIE_0_L_Chapter1_Village"), 1), "and in the editor's play-in-editor world");
	for (int C : {2, 10, 11})
		Check(!I::PlacesChapterOneItems(LGCore::ChapterOfMap("L_Chapter1_Village"), C), "the village's chapter " + std::to_string(C) + " (its own urns) does not place Chapter I's");
	const char* Books[] = {"L_Chapter2_Rimegorge", "L_Chapter3_Cinderwood", "L_Chapter4_Stormteeth", "L_Chapter5_Kessa", "L_Chapter6_Undernight", "L_Chapter7_LongHall", "L_Chapter8_Hallowmount", "L_Chapter9_Starwound"};
	for (const char* Map : Books)
	{
		const int OnMap = LGCore::ChapterOfMap(Map);
		Check(OnMap >= 2, std::string(Map) + " is a Book map");
		for (int C = 1; C <= 13; ++C) // (the gorge is played three times, by parts 2, 12 and 13)
			Check(!I::PlacesChapterOneItems(OnMap, C), std::string(Map) + " never places Gameplay.json (chapter " + std::to_string(C) + ")");
	}
	Check(!I::PlacesChapterOneItems(0, 1), "a map that is no chapter's places none");

	// ---- where: the window
	{
		const I::FWindow Own = I::Window(true, -29.95f);
		Check(Near(Own.FromM, -27.95f) && Near(Own.ToM, -59.95f), "own height -29.95 m: from 2 m over it down to 30 m under it");
		const I::FWindow None = I::Window(false, 7.f);
		Check(Near(None.FromM, 120.f) && Near(None.ToM, -150.f), "no own height: from 120 m down to 150 m under sea level");
		Check(I::FromUpM < 6.6f, "a beam 6.6 m over the floor (the Undernight's) is over the window");
		Check(I::TopM >= 58.1f + 1.f && -I::BottomM <= -90.f - 1.f, "every play area's floor (-90 m to 58.1 m) is in the window with none");
		Check(I::LookDownM >= 10.f && I::FromUpM >= 1.f, "the window reaches the floor from a height a little off");
	}
	Check(I::Judge(false, false) == I::ESeat::Missed && I::Judge(false, true) == I::ESeat::Missed, "nothing met: missed");
	Check(I::Judge(true, true) == I::ESeat::Inside, "met where it starts: inside a solid");
	Check(I::Judge(true, false) == I::ESeat::Floor, "met under it: its floor");
	Check(Near(I::SeatCm(I::ESeat::Floor, -2995.f, true, -29.9f), -2997.f), "on the floor met, 2 cm in");
	Check(Near(I::SeatCm(I::ESeat::Inside, 0.f, true, -29.9f), -2990.f), "inside a solid: left at its own height");
	Check(Near(I::SeatCm(I::ESeat::Missed, 0.f, true, 55.75f), 5575.f), "nothing met: left at its own height");
	Check(Near(I::SeatCm(I::ESeat::Missed, 0.f, false, 0.f), 0.f), "nothing met and no own height: sea level, as before");

	// ---- the columns the maps have (Tools/item_seat.py's numbers): the old window against the new
	struct FCase { const char* What; std::vector<FSolid> Column; float FloorM; bool bOldWrong; };
	const std::vector<FCase> Cases = {
		{"the Undernight's sunken road (its urn 1, 29.95 m down)", {{-29.95f, -1000.f}}, -29.95f, true},
		{"the Starwound's (49.97 m down)", {{-49.97f, -1000.f}}, -49.97f, true},
		{"the Stormteeth's ridge (55.75 m up)", {{55.75f, -1000.f}}, 55.75f, true},
		{"the village's shrine end (1.94 m of snow)", {{1.94f, -1000.f}}, 1.94f, true},
		{"the Rimegorge under a cliff whose top is 33 m over it", {{-10.11f, -1000.f}, {22.98f, 2.f}}, -10.11f, true},
		{"the Undernight's road under its timber beam (6.6 m over it)", {{-12.f, -1000.f}, {-5.4f, -5.6f}}, -12.f, true},
		{"a road in the old window (the Cinderwood, 0 m)", {{0.f, -1000.f}}, 0.f, false},
	};
	for (const FCase& C : Cases)
	{
		const float Old = OldSeatM(C.Column);
		I::ESeat How = I::ESeat::Missed;
		const float New = NewSeatM(C.Column, true, C.FloorM, &How);
		Check(How == I::ESeat::Floor && Near(New, C.FloorM - 0.02f), std::string(C.What) + ": set on its floor from its own height");
		Check((std::fabs(Old - (C.FloorM - 0.02f)) > 0.1f) == C.bOldWrong, std::string(C.What) + (C.bOldWrong ? ": 1.0.48 set it off its floor" : ": 1.0.48 had it right too"));
	}
	{
		// with no height of its own the wide window still finds the ground, and from the top: a cliff top over it would be met
		// first, which is why every item says its own
		I::ESeat How = I::ESeat::Missed;
		Check(Near(NewSeatM({{-49.97f, -1000.f}}, false, 0.f, &How), -49.99f) && How == I::ESeat::Floor, "no own height: the ground 50 m down is found");
		Check(Near(NewSeatM({{-10.11f, -1000.f}, {22.98f, 2.f}}, false, 0.f), 22.96f), "no own height under a cliff: its top (why the data says one)");
		// an own height a little off still finds the floor (the village's estimate is within 0.41 m of the engine's)
		Check(Near(NewSeatM({{1.94f, -1000.f}}, true, 1.94f + 0.41f), 1.92f) && Near(NewSeatM({{1.94f, -1000.f}}, true, 1.94f - 0.41f), 1.92f), "an own height 0.41 m off: still its floor");
		// a rock standing where the item is: left at its own height, logged
		Check(Near(NewSeatM({{0.f, -1000.f}, {4.f, -1.f}}, true, 0.f, &How), 0.f) && How == I::ESeat::Inside, "inside a rock: its own height");
		// no collision near its own height (a level change): the wide window, logged
		Check(Near(NewSeatM({{-40.f, -1000.f}}, true, 0.f, &How), -40.02f) && How == I::ESeat::Floor, "its floor gone from near its height: the first floor from the top");
		Check(Near(NewSeatM({}, true, 3.f, &How), 3.f) && How == I::ESeat::Missed, "no floor anywhere: its own height");
	}

	// ---- the wiring
	const std::string Src = Ue5 + "/LastGod/Source/LastGod/";
	const std::string Mode = ReadFile(Src + "Private/LGGameMode.cpp");
	const std::string Play = ReadFile(Src + "Private/LGGameplay.cpp");
	const std::string PlayH = ReadFile(Src + "Public/LGGameplay.h");
	const std::string Chap = ReadFile(Src + "Private/LGChapter.cpp");
	Check(!Mode.empty() && !Play.empty() && !PlayH.empty() && !Chap.empty(), "the sources are read");
	const std::string Begin = Body(Mode, "void ALGGameMode::StartPlay()");
	Check(!Begin.empty(), "ALGGameMode::StartPlay is found");
	Check(Count(Begin, "PlaceFromData()") == 1, "StartPlay places Gameplay.json at one place");
	Check(!Has(Begin, "if (!MoveBot || !ShotsDir.IsEmpty()) P->PlaceFromData();"), "not with the locks, before the map's chapter is known (1.0.48)");
	const size_t Place = Begin.find("P->PlaceFromData()");
	const size_t Gate = Begin.find("LGCore::Items::PlacesChapterOneItems(LGCore::ChapterOfMap(TCHAR_TO_UTF8(*Map)), Chapter)) P->PlaceFromData();");
	const size_t Known = Begin.find("Chapter = FMath::Max(1, LGCore::ChapterOfMap(");
	const size_t Held = Begin.find("Chapter = LGCore::Shop::StartPart(");
	const size_t Directed = Begin.find("StartDirected(Cp)");
	Check(Gate != std::string::npos && Place != std::string::npos && Gate < Place, "it is placed only for Chapter I on its own map");
	Check(Known != std::string::npos && Held != std::string::npos && Known < Place && Held < Place, "after the map's chapter is known (and the hold on a part that is not here has set it)");
	Check(Directed != std::string::npos && Place < Directed, "before a directed part places its own (its own Gameplay: line after)");
	Check(Gate != std::string::npos && Has(Begin.substr(Gate > 400 ? Gate - 400 : 0, 600), "(!MoveBot || !ShotsDir.IsEmpty())"), "the move bot still stages its own (the shot tour keeps Chapter I's)");
	Check(Has(Begin, "Gameplay.json is Chapter I's, not placed for chapter %d on %s"), "a map that does not place it says so");
	Check(Has(Mode, "#include \"LGCore/LGItems.h\""), "the game mode reads LGCore/LGItems.h");
	size_t Callers = 0;
	for (const std::string& F : {Mode, Play, Chap}) Callers += Count(F, "PlaceFromData()");
	Check(Callers == 2, "PlaceFromData is defined once and called once (" + std::to_string(Callers) + ")");

	const std::string Json = Body(Play, "void ULGProgressSubsystem::PlaceFromJson(");
	Check(!Json.empty(), "PlaceFromJson is found");
	Check(!Has(Play, "GroundUnder(W, At + FVector(0, 0, 2000.f), 0.f) - 2.f"), "no item is set by the 23 m to 5 m window any more");
	Check(Has(Json, "TryGetNumberField(TEXT(\"y\"), OwnY)") && Has(Json, "ItemFloor(W, X, Z, OwnY, Key, bOnFloor)"), "every item is set by ItemFloor from its own \"y\"");
	Check(Has(Json, "things placed from %s, %d on the floor met") && Has(Json, "From ? From : TEXT(\"?\")"), "the log names the file and how many stand on a floor met");
	// (an anonymous-namespace function: its text runs to the first closing brace at one tab)
	const size_t FloorAt = Play.find("\tfloat ItemFloor(");
	const size_t FloorEnd = FloorAt == std::string::npos ? std::string::npos : Play.find("\n\t}\n", FloorAt);
	const std::string FloorText = FloorEnd == std::string::npos ? std::string() : Play.substr(FloorAt, FloorEnd - FloorAt);
	Check(!FloorText.empty(), "ItemFloor is found");
	Check(Has(FloorText, "I::Window(bOwn, Own)") && Has(FloorText, "I::Window(false, 0.f)"), "it traces from its own height, then the whole map's height");
	Check(Has(FloorText, "I::Judge(Trace(Near, Hit), Hit.bStartPenetrating)") && Has(FloorText, "I::SeatCm("), "it judges the hit by the rules");
	Check(I::PastSolid(true, 0.4f, true, 0.f) && I::PastSolid(true, -0.5f, true, 0.f), "past a hut's box: a floor within 0.6 m of its own height is its floor");
	Check(!I::PastSolid(true, 0.7f, true, 0.f) && !I::PastSolid(false, 0.f, true, 0.f) && !I::PastSolid(true, 0.f, false, 0.f), "past a solid: a floor further off, none, or no height of its own: left at its own height");
	Check(Has(FloorText, "Q.AddIgnoredComponent(Past.GetComponent())") && Has(FloorText, "I::PastSolid(bPastFloor,") && Has(FloorText, "K < 4"), "a trace that starts in a solid is looked past it, 4 at most");
	Check(Has(FloorText, "FCollisionObjectQueryParams(ECC_WorldStatic)") && Has(FloorText, "SCENE_QUERY_STAT(LGItemFloor), false"), "the same query as before: WorldStatic, simple collision");
	Check(Count(FloorText, "UE_LOG(LogLastGod, Warning,") == 3, "a start inside a solid, a miss near its height and a miss everywhere are logged");
	Check(Has(FloorText, "TEXT(\"Gameplay: %s at JS (%.2f, %.2f) on the floor at %.2f m (its own %.2f m, %s)\")"), "every item set on its floor says where (Tools/item_seat.py --log reads it)");
	Check(Has(Play, "#include \"LGCore/LGItems.h\""), "LGGameplay.cpp reads LGCore/LGItems.h");
	Check(Has(PlayH, "void PlaceFromJson(const TSharedPtr<class FJsonObject>& Root, const TCHAR* From = TEXT(\"Gameplay.json\"));"), "PlaceFromJson takes the file's name");
	Check(Has(Body(Chap, "void ALGChapterDirector::PlaceItems("), "P->PlaceFromJson(*Items, *(Part + TEXT(\".json\")))"), "a part's director names its own file");

	// ---- what a cairn says as it catches. Only Chapter I puts a beaten Arin back at one; the 27 cairns of parts 2 to 9
	// said "the ember will remember this place" too, and a defeat there goes to the beat's save point, up to 49 m before it
	Check(std::string(I::CairnWords(true)) == "Cairn lit", "a part the director runs: a cairn promises nothing");
	Check(std::string(I::CairnWords(false)) == "Cairn lit \xC2\xB7 the ember will remember this place", "Chapter I: it keeps its words");
	Check(Has(Body(Play, "void ALGCheckpoint::Light("), "LGCore::Items::CairnWords(M && M->IsDirected())") && !Has(Play, "will remember this place"), "a lit cairn's words come from the rule");
	const std::string Back = Body(Mode, "void ALGGameMode::RespawnArin()");
	const size_t Sent = Back.find("Director->Respawn("), Asked = Back.find("P->bHasCheckpoint");
	Check(Sent != std::string::npos && Asked != std::string::npos && Sent < Asked && Has(Back.substr(Sent, Asked - Sent), "return;"), "a defeat in a part the director runs never asks for a cairn");
	Check(!Has(Chap, "bHasCheckpoint"), "the director asks for no cairn (its CheckpointAt is the beat's own)");

	std::printf("items: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
