// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the frame-time budget's rules (LGCore/LGFrameBudget: when garbage collection may run) and the guards on the tier
// settings that carry the performance pass (Config/DefaultDeviceProfiles.ini) and on its wiring.
#include "LGCore/LGFrameBudget.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace
{
	int Checks = 0, Failures = 0;
	void Check(bool bOk, const std::string& What) { ++Checks; if (!bOk) { ++Failures; std::printf("  FAIL [frame budget] %s\n", What.c_str()); } }
	std::string Read(const std::string& P) { std::ifstream F(P); std::stringstream S; S << F.rdbuf(); return S.str(); }
	// the [Section] block of an ini, up to the next section
	std::string Section(const std::string& Ini, const std::string& Name)
	{
		const size_t A = Ini.find("[" + Name + "]");
		if (A == std::string::npos) return "";
		const size_t B = Ini.find("\n[", A + 1);
		return Ini.substr(A, B == std::string::npos ? std::string::npos : B - A);
	}
}

int main(int Argc, char** Argv)
{
	using namespace LGCore::FrameBudget;
	const std::string Root = Argc > 1 ? Argv[1] : ".";

	FGCInput In;
	// a fight holds the collection off...
	In.bFight = true; In.SinceLast = 70.0;
	Check(DecideGC(In) == EGC::HoldOff, "a fight 70 s after the last collection holds it off");
	// ... but not past the longest hold, and never while memory is short
	In.SinceLast = 240.0;
	Check(DecideGC(In) == EGC::None, "a fight lets the engine collect 240 s after the last one");
	In.SinceLast = 70.0; In.bMemoryShort = true;
	Check(DecideGC(In) == EGC::None, "a fight never holds a collection off while memory is short");
	In.bMemoryShort = false;
	// the cut into a menu, a pause, the loading card or a scene collects
	FGCInput H; H.bHidden = true; H.bWasHidden = false; H.SinceLast = 25.0;
	Check(DecideGC(H) == EGC::CollectNow, "the cut into a hidden moment collects when the last one is 20 s+ old");
	H.SinceLast = 5.0;
	Check(DecideGC(H) == EGC::None, "a hidden moment 5 s after a collection does not collect again");
	H.SinceLast = 25.0; H.bWasHidden = true;
	Check(DecideGC(H) == EGC::None, "only the moment it comes up collects, not every check while it stays up");
	H.bWasHidden = false; H.bPending = true;
	Check(DecideGC(H) == EGC::None, "nothing is asked twice while a collection is pending");
	// a calm stretch with no foe near collects when the last one is old enough
	FGCInput C; C.CalmFor = 2.5; C.SinceLast = 55.0;
	Check(DecideGC(C) == EGC::CollectNow, "2.5 s of calm 55 s after the last collection collects");
	C.CalmFor = 1.0;
	Check(DecideGC(C) == EGC::None, "1 s of calm is not yet a calm stretch");
	C.CalmFor = 5.0; C.SinceLast = 30.0;
	Check(DecideGC(C) == EGC::None, "calm 30 s after the last collection waits");
	Check(std::string(GCName(EGC::HoldOff)) == "hold" && std::string(GCName(EGC::CollectNow)) == "collect", "the actions' names");

	// the wiring: the scheduler and the probe exist, the policy is on by default, the probe writes its files
	const std::string Src = Root + "/LastGod/Source/LastGod/";
	const std::string Guard = Read(Src + "Private/LGFrameGuard.cpp");
	Check(Guard.find("TEXT(\"lg.GCPolicy\"), 1,") != std::string::npos, "lg.GCPolicy is on by default");
	Check(Guard.find("DecideGC(") != std::string::npos, "the scheduler decides with LGCore::FrameBudget::DecideGC");
	const std::string Combo = Read(Src + "Private/LGComboComponent.cpp");
	size_t Spawns = 0, Pooled = 0;
	for (size_t At = Combo.find("SpawnSystemAtLocation("); At != std::string::npos; At = Combo.find("SpawnSystemAtLocation(", At + 1))
	{
		++Spawns;
		const size_t End = Combo.find(';', At);
		if (Combo.substr(At, End - At).find("LGImpactPool()") != std::string::npos) ++Pooled;
	}
	Check(Spawns > 0 && Spawns == Pooled, "every impact effect a blow spawns comes from the Niagara pool (" + std::to_string(Pooled) + " of " + std::to_string(Spawns) + ")");
	const std::string Boss = Read(Src + "Private/LGBossLook.cpp");
	Check(Boss.find("static TSharedPtr<FJsonObject> Root;") != std::string::npos, "Bosses.json is parsed once, not per foe spawned");

	// shadow significance: the nearest Max foes cast, a caster keeps its place within the hysteresis
	{
		using LGCore::FrameBudget::ShadowCasters;
		const auto All = ShadowCasters({ 30, 5, 12, 8 }, { true, true, true, true }, 0, 2.0);
		Check(All == std::vector<bool>({ true, true, true, true }), "no cap: every foe casts");
		const auto Two = ShadowCasters({ 30, 5, 12, 8 }, { false, false, false, false }, 2, 2.0);
		Check(Two == std::vector<bool>({ false, true, false, true }), "cap 2: the two nearest cast");
		const auto Keep = ShadowCasters({ 9, 5, 8 }, { true, true, false }, 2, 2.0);
		Check(Keep == std::vector<bool>({ true, true, false }), "a caster 1 m farther than a newcomer keeps its shadow");
		const auto Swap = ShadowCasters({ 12, 5, 8 }, { true, true, false }, 2, 2.0);
		Check(Swap == std::vector<bool>({ false, true, true }), "a newcomer 4 m nearer takes the shadow");
		Check(ShadowCasters({}, {}, 3, 2.0).empty(), "no foes: nothing to do");
	}
	Check(Guard.find("TEXT(\"lg.FoeShadowMax\"), 0,") != std::string::npos && Guard.find("ShadowCasters(") != std::string::npos, "lg.FoeShadowMax is off by default and ranked by ShadowCasters");
	// body significance (lg.FoeNearMax): the same ranking; off without a profile's line; a change makes no render state anew (that is half a
	// frame on a weak phone); no cloth below the first level; both caps are lifted while a scene plays, and a fallen foe gets his own body back
	{
		const size_t At = Guard.find("void ULGFrameGuardSubsystem::FoeRanks("), To = Guard.find("void ULGFrameGuardSubsystem::Tick(float DeltaTime)");
		Check(At != std::string::npos && To != std::string::npos && At < To && Guard.find("	FoeRanks(Dt);") != std::string::npos, "the foes are ranked at every tick's turn");
		const std::string Rank = At != std::string::npos && To != std::string::npos && At < To ? Guard.substr(At, To - At) : std::string();
		const auto Says = [&](const char* S) { return Rank.find(S) != std::string::npos; };
		Check(Guard.find("TEXT(\"lg.FoeNearMax\"), 0,") != std::string::npos && Guard.find("TEXT(\"lg.FoeFarLOD\"), 3,") != std::string::npos, "lg.FoeNearMax is off by default, the lighter body is LOD 3");
		Check(Says("ShadowCasters(BodyM, Full, MaxNear, 2.0)") && Says("ShadowCasters(CasterM, Casting, MaxShadows, 2.0)"), "bodies and shadows are ranked by the one rule, 2 m before two change places");
		Check(Says("MaxShadows = bScene ? 0 :") && Says("MaxNear = bScene ? 0 :") && Says("RankCheck > 0.0 && bScene == bSceneRanks"), "a scene lifts both caps, in its first frame");
		Check(Says("if (It->IsDead()) { FullBody(Body); continue; }") && Says("It->IsBoss()) continue;"), "a fallen foe gets his own body back, a boss is never touched");
		Check(!Says("->OverrideMinLOD(") && !Says("->SetMinLOD(") && !Says("MarkRenderStateDirty") && !Says("MinLodModel") && Says("Body->SetForcedLOD(Lod + 1);") && Says("Body->SetForcedLOD(Was.Forced);"), "the forced level, never the lowest one: a proxy made meanwhile would have nothing finer to draw (the tablet, 23 Dec); no render state is made anew");
		Check(Says("if (Lod > 0) Body->bDisableClothSimulation = true;") && Says("ForceClothNextUpdateTeleportAndReset()"), "no cloth below the first level, and it begins afresh when he is near again");
	}

	// the warm set: what the probe caught loading synchronously mid-fight is loaded from the title screen and held
	Check(Guard.find("TEXT(\"lg.WarmSet\"), 1,") != std::string::npos && Guard.find("RequestAsyncLoad(") != std::string::npos, "lg.WarmSet is on and loads in the background");
	for (const char* P : { "MS_OneShot_", "/Game/Characters/Arin/Montages/AM_%s", "SM_UrnShard_%d", "SM_RaiderAxe", "M_ragdoll_flail_armsFirst", "Data/Audio.json" })
		Check(Guard.find(P) != std::string::npos, std::string("the warm set holds ") + P);
	// the foes' three bodies and the people of the scenes are held, not read from the disk again in the frame they come in
	{
		// every body a foe can start from is one of the held three (LGEnemy.cpp, Variants)
		const std::string En = Read(Src + "Private/LGEnemy.cpp");
		const size_t At = En.find("static const TCHAR* Variants[");
		Check(At != std::string::npos, "the foes' base bodies are listed in LGEnemy.cpp");
		int Held = 0;
		if (At != std::string::npos) for (const char* B : HeldBodies) Held += En.substr(At, 160).find("TEXT(\"" + std::string(B) + "\")") != std::string::npos;
		Check(Held == 3 && En.substr(At, 40).find("[3]") != std::string::npos, "the foes start from exactly the three held bodies");
		Check(Guard.find("FrameBudget::HeldBodies") != std::string::npos && Guard.find("FrameBudget::HeldFoeParts") != std::string::npos, "the warm set asks for them");
		const std::string Ch = Read(Src + "Private/LGChapter.cpp"), An = Read(Src + "Private/LGAnim.cpp");
		Check(Ch.find("FrameBudget::HeldSaska") != std::string::npos, "a chapter asks ahead for Saska's things");
		// every file a scene person's own head can bring is in the one list, and the chapter asks for all of that list. A new
		// head, or a new mesh beside one, that nobody holds turns this red
		{
			const auto Body = [](const std::string& T, const std::string& From) { const size_t A = T.find(From); const size_t E = A == std::string::npos ? A : T.find("\n}\n", A); return A == std::string::npos ? std::string() : T.substr(A, E - A); };
			const auto Count = [](const std::string& T, const std::string& W) { int N = 0; for (size_t P = T.find(W); P != std::string::npos; P = T.find(W, P + 1)) ++N; return N; };
			const std::string Dress = Body(An, "USkeletalMeshComponent* LG::DressPersonHead("), Face = Body(An, "USkeletalMeshComponent* LG::AttachMetaFace("), Ask = Body(Ch, "void ALGChapterDirector::CollectBeatAssets(");
			Check(!Dress.empty() && !Face.empty() && !Ask.empty(), "the three places are where this test looks for them");
			Check(Dress.find("FrameBudget::PersonHeads") != std::string::npos && Dress.find("FaceFile(Own->Key, Own->Wear)") != std::string::npos && Count(Dress, "LoadObject<") == 1 && Dress.find("/Game/") == std::string::npos, "DressPersonHead takes heads and clothes from the list and loads nothing by a name of its own");
			Check(Face.find("TEXT(\"%sSKM_%s_Face.SKM_%s_Face\")") != std::string::npos && Face.find("TEXT(\"%sMI_%s_SkinNoHead.MI_%s_SkinNoHead\")") != std::string::npos && Count(Face, "LoadObject<") == 5, "AttachMetaFace loads the head, the headless skin, and only what is there of a groom, its binding and an ember paint");
			Check(Dress.find("Own->Dye > 0.f") != std::string::npos && Dress.find("Coat.R * Own->Dye, Coat.G * Own->Dye, Coat.B * Own->Dye") != std::string::npos
				&& std::all_of(std::begin(PersonHeads), std::end(PersonHeads), [](const PersonHead& R) { return (R.Dye > 0.f) == (*R.Wear && !R.bCovers && !R.bOwnHood); }), "long sleeves over the body's coat have the colour the scene gives the coat; whoever is dressed from head to foot keeps her own colours");
			Check(Ask.find("if (bHold)\n\t\tfor (const LGCore::FrameBudget::PersonHead& H : LGCore::FrameBudget::PersonHeads)") != std::string::npos && Ask.find("FrameBudget::HeadIn(H, Names)") != std::string::npos && Ask.find("FrameBudget::HeadFiles(H)") != std::string::npos, "a chapter asks ahead for every file of the list its people bring (lg.HoldBodies)");
			for (const PersonHead& Row : PersonHeads)
			{
				const std::string K(Row.Key);
				const std::vector<std::string> Files = HeadFiles(Row);
				Check(Files.size() >= 2 && Files[0] == "/Game/Characters/Faces/" + K + "/SKM_" + K + "_Face" && Files[1] == "/Game/Characters/Faces/" + K + "/MI_" + K + "_SkinNoHead", "the list names the two files AttachMetaFace loads: " + K);
			}
			// part 12: Jorn and the Netman have a head and wool of their own in place of the raider's hood and cowl: all of their files, or
			// they are dressed as before; the files missing here are named above, one line each, and no store build goes out without them
			{
				const PersonHead *Jorn = OwnHood("Jorn", "RaiderB"), *Net = OwnHood("Netman", "RaiderA");
				Check(Jorn && Net && HeadFiles(*Jorn).size() == 3 && HeadFiles(*Net).size() == 3 && *Jorn->Wear && *Net->Wear, "the two of part 12 by their names, a head, a skin without the old one and wool each");
				Check(Jorn && Net && Jorn->bCovers && Net->bCovers, "their clothes replace the raider's coat, iron and skin: no red cape out of the jumper, no second pair of hands");
				Check(Dress.find("OwnWool->GetMaterialIndex(TEXT(\"Skin\"))") != std::string::npos && Dress.find("OwnWool->GetMaterialIndex(TEXT(\"Skin\"))") > Dress.find("Own->bCovers) LG::ShowSlots(Body"), "the scene's skin tone goes onto the neck and hands their clothes bring");
				Check(Dress.find("const bool bTone = Own->bOwnHood && !Own->bOwnTone && Toned && !(Toned->Parent") != std::string::npos && Count(Dress, "if (bTone") == 2 && Dress.find("const bool bTone") < Dress.find("AttachMetaFace("), "and only a tone the scene gave: the raider body's own dark one stays off the Netman's face");
				Check(!OwnHood("Jorn", "RaiderC") && !OwnHood("Saska", "RaiderC") && !OwnHood("Pim", "RaiderC") && !OwnHood("Edrun", "Arin") && !OwnHood("", "RaiderB") && !OwnHood("Raincaller", "RaiderB"), "nobody else, and not on another body");
				const std::string Has2 = Body(An, "bool LG::HasOwnHood("), Spawn = Body(Ch, "void ALGChapterDirector::SpawnPeople(");
				Check(Has2.find("FrameBudget::HeadFiles(*Row)") != std::string::npos && Has2.find("DoesPackageExist(") != std::string::npos && Has2.find("Told.Contains(Name)") != std::string::npos && Dress.find("(Own->bOwnHood && !HasOwnHood(Name, Mesh))) return nullptr;") != std::string::npos,
					"with one file missing: the head and hood of before, and one line in the log");
				Check(Spawn.find("bScarf |= LG::HasOwnHood(") != std::string::npos && Spawn.find("bScarf |= LG::HasOwnHood(") < Spawn.find("LGUE3::AddHeadWrap(C)") && Spawn.find("OwnHead ? LGCore::FrameBudget::OwnHood(") != std::string::npos, "no hood and cowl under their own wool, and Jorn's cap where his row says");
				Check(An.find("CVarHeadJorn(TEXT(\"lg.HeadJorn\"), 1,") != std::string::npos, "their own heads are on");
			}
			// part 13 (the first look at the coast, A3): Dharu has a head, a tunic, hands and hair of his own, by his name on the body he wears. His scenes still ask for the
			// raider's head and the head cloth: he keeps both while one of his own files is missing, and wears neither once they are there
			{
				const PersonHead* Dharu = OwnHood("Dharu", "RaiderA");
				Check(Dharu && std::string(Dharu->Key) == "DharuV1" && HeadFiles(*Dharu).size() == 3 && Dharu->bCovers && Dharu->Dye == 0.f, "Dharu by his name: a head, a skin without the old one, clothes that cover (his own hands, no second pair)");
				Check(Dharu && Dharu->CapSize <= 0.f && Ch.find("if (!Own || Own->CapSize > 0.f) LGUE3::AddCap(") != std::string::npos && Count(Ch, "LGUE3::AddCap(C, Cap,") == 1, "no head cloth on his own head: his hood lies back on his neck");
				Check(Ch.find("TryGetArrayField(TEXT(\"capFit\"), Fit) && Fit->Num() >= 3") != std::string::npos, "a cap's own fit is read from the scene: the Rain-clerk's straw over his hood");
				const auto RowAt = [](const char* HeadKey) { return std::find_if(std::begin(PersonHeads), std::end(PersonHeads), [HeadKey](const PersonHead& Line) { return std::string(Line.Key) == HeadKey; }) - std::begin(PersonHeads); };
				Check(RowAt("DharuV1") < RowAt("RaiderAV1") && RowAt("NetmanV1") < RowAt("RaiderAV1"), "a row by name stands before the raider's own on the same body, or the head a scene asks for would win");
				Check(Dress.find(": Name == Who && !bOff && (!Row.bOwnHood || WantHead.IsEmpty() || HasOwnHood(Name, Mesh))) { Own = &Row; break; }") != std::string::npos, "with one of his files missing the head his scene asks for comes, as before: not a bare raider's");
				Check(Dharu && Dharu->bOwnTone && Dress.find("const bool bTone = Own->bOwnHood && !Own->bOwnTone && Toned && !(") != std::string::npos && !OwnHood("Jorn", "RaiderB")->bOwnTone && !OwnHood("Netman", "RaiderA")->bOwnTone,
					"the tan his scenes give the raider's skin is not put onto his own painted face and hands a second time; Jorn is still blue with cold");
				Check(!OwnHood("Dharu", "RaiderB") && !OwnHood("Netman", "RaiderB") && OwnHood("Netman", "RaiderA") != Dharu, "and nobody else's");
				Check(Dress.find("if (Slot.ToString().StartsWith(TEXT(\"M_Arin_Beard\")) || Slot.ToString() == TEXT(\"Beard\")) BeardShell.Add(Slot.ToString());") != std::string::npos
					&& Dress.find("if (BeardShell.Num() > 0) LG::ShowSlots(Head, BeardShell, false);") != std::string::npos && Dress.find("TArray<FString> BeardShell;") > Dress.find("AttachMetaFace(Body, *Key, true)"),
					"the raider's beard shell is not drawn on a head by its own name: the painted beard alone, one colour, in every light");
			}
			// by a scene's own words: who is named, or whose head is asked for, is held; the others are not
			const auto Whose = [](const std::string& T) { std::string Out; for (const PersonHead& Row : PersonHeads) if (HeadIn(Row, [&](const char* W) { return T.find("\"" + std::string(W) + "\"") != std::string::npos; })) Out += std::string(Row.Key) + " "; return Out; };
			Check(Whose("{\"name\": \"Saska\", \"mesh\": \"RaiderC\"}") == "SaskaV1 " && Whose("{\"name\": \"Old woman\", \"r7\": {\"head\": \"ElderV1\"}}") == "ElderV1 " && Whose("{\"text\": \"Saska, Pim!\"}").empty(), "a head goes by a name or a key in quotes, not by a word in a line");
			// A head asked for by its key is given, the head only; her sleeves, neck cloth and hair stay Saska's (Hedda
			// stands in ice that covers body, head and hood, not a second set of clothes). Not Jorn's, the Netman's or
			// Dharu's, whose wool is the hood
			{
				const std::string LendLine = "if (!Who.IsEmpty() && Name != Who && !Row.bOwnHood && !bOff && WantHead == RowKey) { Own = &Row; break; }";
				const size_t Lend = Dress.find(LendLine), Off = Dress.find("const bool bOff = "), Rule = Dress.find("if (Who.IsEmpty() ? Name != TEXT(\"Saska\")");
				Check(Lend != std::string::npos && Off != std::string::npos && Rule != std::string::npos && Off < Lend && Lend < Rule && Count(Dress, LendLine) == 1,
					"a head with a name is given to who asks for it by its key too, before the rule by name, and not while its switch is off (lg.HeadSaska 0)");
				Check(Dress.find("const bool bLent = *Own->Who && Name != UTF8_TO_TCHAR(Own->Who);") != std::string::npos && Dress.find("*Own->Wear && Wearer && !bLent ? ") != std::string::npos,
					"the head only: its owner's clothes are not put on who borrows it");
				// (the two lines of DressPersonHead said again on the list, for the people of the chapters)
				const auto Given = [](const std::string& Name, const std::string& OnMesh, const std::string& Want, bool bSaskaOff = false) -> std::string
				{
					for (const PersonHead& Row : PersonHeads)
					{
						const std::string Key(Row.Key), Who(Row.Who);
						if (OnMesh != Row.Body) continue;
						const bool bOff = bSaskaOff && Key == "SaskaV1";
						if (!Who.empty() && Name != Who && !Row.bOwnHood && !bOff && Want == Key) return Key;
						if (Who.empty() ? Name != "Saska" && Want == Key : Name == Who && !bOff) return Key;
					}
					return "";
				};
				Check(Given("Hedda", "RaiderC", "SaskaV1") == "SaskaV1" && Given("Ketta", "RaiderC", "SaskaV1") == "SaskaV1", "Hedda and Ketta get the head they ask for");
				Check(Given("Hedda", "RaiderC", "SaskaV1", true).empty() && Given("Saska", "RaiderC", "", true).empty(), "nobody has it while lg.HeadSaska is 0");
				Check(Given("Saska", "RaiderC", "") == "SaskaV1" && Given("Saska", "RaiderC", "ElderV1") == "SaskaV1" && Given("Pim", "RaiderC", "") == "PimV1" && Given("Jorn", "RaiderB", "") == "JornV1"
					&& Given("Dharu", "RaiderA", "RaiderAV1") == "DharuV1" && Given("Netman", "RaiderA", "") == "NetmanV1" && Given("Old woman", "RaiderC", "ElderV1") == "ElderV1", "who had a head keeps the same one");
				Check(Given("Hedda", "RaiderC", "").empty() && Given("Hedda", "RaiderB", "SaskaV1").empty() && Given("Carter", "RaiderB", "JornV1").empty() && Given("Keeper", "RaiderA", "NetmanV1").empty()
					&& Given("Keeper", "RaiderA", "DharuV1").empty(), "nobody gets one unasked, on another body, or one whose wool is its owner's hood");
				Check(Whose("{\"name\": \"Ketta\", \"r7\": {\"head\": \"SaskaV1\"}}") == "SaskaV1 " && Whose("{\"name\": \"Hedda\", \"r7\": {\"head\": \"SaskaV1\"}}") == "SaskaV1 ", "and its files are held before her scene opens");
				Check(Read(Root + "/LastGod/Source/LastGod/Private/LGChapter.cpp").find("TryGetArrayField(TEXT(\"wool\"), WoolTint)") != std::string::npos, "and the scenes' people take \"wool\"");
			}
		}
		Check(An.find("if (!There(FString(TEXT(\"Groom_\")) + Part)) continue;") != std::string::npos, "a groom that is not there is not asked for");
		// one switch puts all of it back as it was, so that its memory and its frames can be measured on one build
		Check(Guard.find("TEXT(\"lg.HoldBodies\"), 1,") != std::string::npos && Guard.find("if (CVarHoldBodies.GetValueOnGameThread() == 0) return Out;") != std::string::npos, "lg.HoldBodies is on and guards the warm set's bodies");
		Check(Ch.find("if (bHold && Text.Contains(TEXT(\"\\\"Saska\\\"\")))") != std::string::npos, "lg.HoldBodies guards Saska's things");
	}
	// a chain draws the links it shows and no more
	{
		Check(LinksKept(0, 200, 200) == 0 && LinksKept(0, 0, 200) == 0, "no link shown, none kept");
		Check(LinksKept(1, 0, 200) == 16 && LinksKept(16, 0, 200) == 16 && LinksKept(17, 0, 200) == 32, "links come by sixteens");
		Check(LinksKept(68, 0, 200) == 80 && LinksKept(68, 200, 200) == 80, "a 5 m chain (68 links) has 80, whatever it had");
		Check(LinksKept(200, 0, 200) == 200 && LinksKept(195, 0, 200) == 200 && LinksKept(500, 0, 200) == 200 && LinksKept(5, 0, 10) == 10, "never more than its room");
		Check(LinksKept(60, 80, 200) == 80 && LinksKept(48, 80, 200) == 80 && LinksKept(47, 80, 200) == 80 && LinksKept(32, 80, 200) == 32, "idle links are given back only when more than 32 lie idle");
		// a throw and its return, 4 cm short of a link's length each frame and swaying by one: it is built anew a few times, not every frame
		int Have = 0, Builds = 0, Frames = 0;
		for (int I = 0; I < 90; ++I, ++Frames)
		{
			const int Out = I < 12 ? I * 7 : I < 70 ? 84 + (I % 2) : (90 - I) * 4;
			const int Now = LinksKept(Out, Have, 200);
			Builds += Now != Have && Now > 0;
			Check(Now >= Out && Now <= Out + 48, "enough for what it shows, never more than 48 idle");
			Have = Now;
		}
		Check(Builds >= 3 && Builds <= 9, "a throw of 3 s changes its room " + std::to_string(Builds) + " times in " + std::to_string(Frames) + " frames");
		const std::string Te = Read(Src + "Private/LGTetherComponent.cpp");
		Check(Te.find("FrameBudget::LinksKept(Shown, Have, Count)") != std::string::npos && Te.find("TEXT(\"lg.ChainRest\"), 1,") != std::string::npos, "the chain asks the rule; lg.ChainRest 0 puts all 200 back");
		Check(Te.find("if (bRest && Keep == 0)") != std::string::npos && Te.find("L->SetVisibility(bShow);") != std::string::npos, "a chain with no link to show isn't drawn");
		Check(Te.find("if (Have > 0) L->ClearInstances();") != std::string::npos, "nor are its last links left lying where the throw was");
		Check(Te.find("GetGameTimeSinceCreation() < 3.f ? FMath::Max(1, Xf.Num()) : Xf.Num();") != std::string::npos, "the first seconds of a level draw it once, before the first throw");
		size_t Clears = 0;
		for (size_t At = Te.find("ClearAllMeshSections()"); At != std::string::npos; At = Te.find("ClearAllMeshSections()", At + 1)) ++Clears;
		Check(Clears == 1 && Te.find("if (P->GetNumSections() > 0 || CVarChainRest.GetValueOnGameThread() == 0) P->ClearAllMeshSections();") != std::string::npos, "an empty trail is emptied once, in one place");
	}
	// a pause press during an automated run (the bench) is ignored before the move list or the pause menu sees it
	{
		const std::string Ch = Read(Src + "Private/LGCharacter.cpp");
		const size_t Gate = Ch.find("if (A == TEXT(\"IA_Pause\"))\n\t\tif (const ALGGameMode* Mode = GetWorld()->GetAuthGameMode<ALGGameMode>(); Mode && Mode->IsAutomated()) return;");
		Check(Gate != std::string::npos && Gate < Ch.find("ToggleMoveList()") && Gate < Ch.find("OnPausePressed()"), "IA_Pause is a no-op while the run is automated");
	}
	// the Thornwarden's helm: its rim is down over his brow, his eyes under it
	{
		const std::string Bo = Read(Root + "/LastGod/Content/Data/Bosses.json");
		const size_t A = Bo.find("\n \"Thornwarden\": {"), E = Bo.find("\n \"Thornwarden_v05\": {");
		const std::string Warden = A == std::string::npos || E == std::string::npos || E < A ? std::string() : Bo.substr(A, E - A);
		const size_t M = Warden.find("\"mesh\": \"/Game/Bosses/SM_ThornHelm\""), K = M == std::string::npos ? M : Warden.find("\"at\": [", M), S = M == std::string::npos ? M : Warden.find("\"scale\": ", M);
		double HelmAt[3] = {}, HelmSize = 0.0;
		const bool bRead = K != std::string::npos && S != std::string::npos && std::sscanf(Warden.c_str() + K + 7, " %lf , %lf , %lf", &HelmAt[0], &HelmAt[1], &HelmAt[2]) == 3 && std::sscanf(Warden.c_str() + S + 9, " %lf", &HelmSize) == 1;
		Check(bRead && Warden.find("\"bone\": \"head\"", M) < K, "the Thornwarden's helm hangs on his head's bone");
		if (bRead)
		{
			Check(HelmAt[0] == 0.0 && HelmAt[1] >= 2.0 && HelmAt[1] <= 6.0 && HelmAt[2] <= -4.0 && HelmAt[2] >= -10.0, "its rim is down over his brow, 4 to 10 cm under the bone, and 2 to 6 cm to the front: his own eyes are not a second pair under it, and his brow does not come through its plate");
			Check(HelmSize == 1.1 && Warden.find("\"scale\": 2.1,") != std::string::npos, "the helm's size and his own are as they were");
		}
	}

	// the tiers: the low-end Vulkan tiers (the Mali-G57 tablet's among them) carry the foe body budget
	const std::string Ini = Read(Root + "/LastGod/Config/DefaultDeviceProfiles.ini");
	const std::string Low = Section(Ini, "Android_LowEnd DeviceProfile");
	Check(Low.find("+CVars=lg.FoeMinLOD=") != std::string::npos, "Android_LowEnd sets the foes' lowest LOD");
	Check(Low.find("+CVars=lg.FoeMinLOD=1") != std::string::npos, "Android_LowEnd draws the foes from LOD 1");
	{
		// the weakest group's own step (who gets it: Tests/LGTierRulesTests.cpp). The clamp to the LODs a body has is what
		// keeps a body with fewer than three on screen
		const std::string Weak = Section(Ini, "Android_LowEnd_MaliG5x DeviceProfile"), En = Read(Src + "Private/LGEnemy.cpp");
		Check(Weak.find("+CVars=lg.FoeMinLOD=2") != std::string::npos && Weak.find("lg.BossMinLOD") == std::string::npos && Weak.find("+CVars=lg.FoeCloth=0") != std::string::npos, "the weakest group draws the regular foes from LOD 2 without simulated cloth (below LOD 0 it tore), the bosses whole");
		Check(En.find("IsBoss() ? CVarBossMinLOD.GetValueOnGameThread() : CVarFoeMinLOD.GetValueOnGameThread()") != std::string::npos && En.find("FMath::Clamp(Want, 0, FMath::Max(0, Lods - 1))") != std::string::npos, "a body with fewer LODs draws its last one, never nothing");
		Check(En.find("CVarFoeMinLOD(TEXT(\"lg.FoeMinLOD\"), 0,") != std::string::npos, "without a profile's line every LOD is drawn");
	}
	Check(Low.find("lg.FoeCloth=0") == std::string::npos, "Android_LowEnd keeps the bosses' cloth (cloth off alone was worse on the tablet)");
	{
		// below LOD 0 the shield foe's skirt tore into sheets metres wide in the first raid, wherever cloth was simulated
		using LGCore::FrameBudget::SimulatesCloth;
		Check(!SimulatesCloth(1, false, 1) && !SimulatesCloth(1, false, 2), "a regular foe held to LOD 1 or 2 (every low-end phone, Smooth on any) wears his cloth unsimulated");
		Check(SimulatesCloth(1, false, 0) && SimulatesCloth(1, true, 0) && SimulatesCloth(1, true, 1), "on LOD 0 it is simulated as before, and a boss keeps his");
		Check(!SimulatesCloth(0, false, 0) && !SimulatesCloth(0, true, 0), "0: nobody's (the weakest group)");
		Check(SimulatesCloth(2, false, 1) && SimulatesCloth(2, false, 2), "2: always, so that a test can still show what 1.0.48 drew");
		const std::string En = Read(Src + "Private/LGEnemy.cpp");
		const size_t Rule = En.find("SimulatesCloth(CVarFoeCloth.GetValueOnGameThread(), IsBoss(), MinLod);"), Smooth = En.find("Want = FMath::Max(Want, 1);");
		Check(En.find("CVarFoeCloth(TEXT(\"lg.FoeCloth\"), 1,") != std::string::npos && Rule != std::string::npos && Smooth != std::string::npos && Smooth < Rule, "the game asks that rule, once the profile and Smooth have said which LOD is the lowest");
	}
	{
		const std::string En = Read(Src + "Private/LGEnemy.cpp");
		Check(En.find("LGCore::Preset::Clamp(ULGSaveSubsystem::SavedPreset()) == LGCore::Preset::Smooth) Want = FMath::Max(Want, 1);") != std::string::npos, "the Smooth preset draws the regular foes from LOD 1");
	}
	Check(Ini.find("lg.FoeMinLOD") != std::string::npos && Section(Ini, "IOS DeviceProfile").find("lg.FoeMinLOD") == std::string::npos, "the iPhones keep every LOD");

	std::printf("frame budget: %d checks, %d failures\n", Checks, Failures);
	return Failures ? 1 : 0;
}
