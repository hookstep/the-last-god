// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#pragma once

#include "LGCore/LGRuleWord.h"

#include <string>
#include <vector>

// the frame-time budget's rules, engine-free so the tests run the game's own numbers.
//
// GC scheduling (ULGFrameGuardSubsystem): when the next garbage collection may run. The engine collects every 61 s
// whatever the player is doing and the mark phase is one long game-thread frame; the policy moves it to moments the
// player does not see (a cut into a scene, a menu or pause, the loading card) or to a calm stretch with no foe near,
// and holds it off through a fight, but never past MaxDefer since the last one and never while memory is short.
namespace LGCore
{
namespace FrameBudget
{
	enum class EGC { None, CollectNow, HoldOff };

	// is a foe's cloth simulated? Setting is lg.FoeCloth, LowestLod the first level of detail his body may draw. Below level 0
	// the shield foe's skirt (SKM_Ashmaid) is thrown into sheets of metal metres wide in almost every picture of the first raid, whole on
	// level 0 and whole unsimulated (the packaged Mac app). So a regular foe who never draws level 0 (every low-end phone, and
	// Smooth on any phone) wears it without simulation, as his bones carry it; a boss draws level 0 and keeps his. 2 is for a test
	constexpr bool SimulatesCloth(int Setting, bool bBoss, int LowestLod) { return Setting >= 2 || (Setting == 1 && (bBoss || LowestLod <= 0)); }

	struct FGCInput
	{
		bool bHidden = false;      // a menu, pause, the loading card or a scene is up now
		bool bWasHidden = false;   // ... and was at the last check (a cut is the moment it comes up)
		bool bFight = false;       // a living foe is near Arin
		bool bMemoryShort = false; // free memory below the floor
		bool bPending = false;     // a collection asked for has not run yet
		double SinceLast = 0.0;    // seconds since the last collection
		double CalmFor = 0.0;      // seconds with no foe near and nothing hidden
		double HiddenEvery = 20.0; // a hidden moment collects when the last one is this old
		double CalmEvery = 50.0;   // a calm stretch of CalmNeed seconds collects when the last one is this old
		double CalmNeed = 2.0;
		double MaxDefer = 240.0;   // a fight holds a collection off at most this long after the last one
	};

	EGC DecideGC(const FGCInput& In);
	const char* GCName(EGC A);

	// Foe significance for shadows: on a tier with a cap (lg.FoeShadowMax) only the Max nearest regular foes cast a
	// shadow; a foe casting now keeps its place unless another is HysteresisM nearer (no flicker as two trade places).
	// Max <= 0: every foe casts.
	std::vector<bool> ShadowCasters(const std::vector<double>& DistM, const std::vector<bool>& Casting, int Max, double HysteresisM);

	// (the new faces): what a scene person's own head brings with it, one row each: the head, the body's skin
	// without the old one, the clothes on the body's bones. One list for the code that puts them on (LG::DressPersonHead) and for
	// the chapter that asks for them ahead (CollectBeatAssets): what is only asked for as the scene opens holds its first picture
	struct PersonHead
	{
		const char* Key;    // the folder under Characters/Faces and the files' middle name
		const char* Who;    // his by name; empty: a scene asks for the head ("r7": {"head": Key})
		const char* Body;   // the body it was joined to
		const char* Wear;   // his clothes and the hair at the hood's edge; empty: none
		const char* Arms;   // the material his forearms get in place of the body's ember marks; empty: the body's
		bool bCovers;       // his clothes cover the head too: no raider's hood and cowl are made for him
		float Dye;          // his sleeves are of his coat's cloth: the colour a scene gives the coat ("tint": {"Cloth"}) times this, because
		                    // the body's own cloth is nearly black and the wool is not; 0: the clothes keep their own colours
		// part 12: his wool, in its own colours, stands in place of the raider's hood and cowl, and the scene's skin tone goes onto his
		// face and onto the wool's own Skin slot (his neck's back, the Netman's hands). All of his files or none: with one missing he is dressed as before he had any
		bool bOwnHood = false;
		float CapUp = 0.f, CapFwd = 0.f, CapSize = 1.f; // where a scene's "cap" sits on this head, against lg.CapUp and lg.CapFwd, cm; size 0: his own head wears none (Dharu's hood lies back on his neck)
		// part 13: his face and hands are painted in his own skin's colour. The tone his scenes give the slot Skin was written for the raider body's fair skin
		// (Dharu: 0.74 0.58 0.48, a tan) and is not put onto his own a second time: it would make a dark red man of him and dark copper of his gold ear ring
		bool bOwnTone = false;
	};
	constexpr PersonHead PersonHeads[] = {
		{ "SaskaV1", "Saska", "RaiderC", "SKM_SaskaV1_Sleeves", "", false, 0.1f },
		{ "PimV1", "Pim", "RaiderC", "SKM_PimV1_Wool", "", false, 0.2f },
		{ "ElderV1", "", "RaiderC", "SKM_ElderV1_Wool", "", true, 0.f },
		{ "GirlV1", "", "RaiderC", "SKM_GirlV1_Wool", "", true, 0.f },
		{ "TallowV1", "Tallow", "RaiderC", "", "", false, 0.f },
		{ "JornV1", "Jorn", "RaiderB", "SKM_JornV1_Wool", "", true, 0.f, true, -1.f, 0.f, 1.f },   // (his jumper stands in place of coat and cape; the cap one centimetre lower: its rim a finger over his brows)
		{ "NetmanV1", "Netman", "RaiderA", "SKM_NetmanV1_Wool", "", true, 0.f, true },              // (his coat in place of the body's, and his own brown hands in place of its fair ones)
		// part 13, the first look at the coast ("Dharu has no face: a hood with a pale oblong and an orange beard"): his own head, tunic, hands and hair. He stands BEFORE the
		// raider's row: by his name he gets his own; while one of his files is missing, the head his scenes ask for (RaiderAV1) and the head cloth, as before
		{ "DharuV1", "Dharu", "RaiderA", "SKM_DharuV1_Wool", "", true, 0.f, true, 0.f, 0.f, 0.f, true },
		{ "RaiderAV1", "", "RaiderA", "", "", false, 0.f },
		{ "RaiderBV1", "", "RaiderB", "", "", false, 0.f },
		{ "FatherV1", "Edrun", "Arin", "", "MI_FatherV1_Arm", false, 0.f },   // (put on by DressFatherHead and FatherArm)
	};
	inline std::string FaceFile(const std::string& Key, const std::string& Asset) { return "/Game/Characters/Faces/" + Key + "/" + Asset; }
	inline std::vector<std::string> HeadFiles(const PersonHead& H)
	{
		const std::string K(H.Key);
		std::vector<std::string> Out = { FaceFile(K, "SKM_" + K + "_Face"), FaceFile(K, "MI_" + K + "_SkinNoHead") };
		if (*H.Wear) Out.push_back(FaceFile(K, H.Wear));
		if (*H.Arms) Out.push_back(FaceFile(K, H.Arms));
		return Out;
	}
	// part 12: whose own wool stands in place of the raider's hood and cowl; null: nobody of that name on that body
	inline const PersonHead* OwnHood(const std::string& Name, const std::string& Body)
	{
		for (const PersonHead& H : PersonHeads) if (H.bOwnHood && Name == H.Who && Body == H.Body) return &H;
		return nullptr;
	}
	// ("no eyes behind the helm"): the helms of the stocky and the heavy raider body are open over the eyes and the
	// body has no eyes there: Veyr at the table of part 10 and the Raincaller Captain spoke with two flat bright patches of skin
	// where a man looks out. A scene person who wears such a helm gets the eyes behind it: one small sheet a body, 128 triangles
	// and one material, made to that helm's openings (Scripts/blender_helm_eyes.py; LGUE3::AddHelmEyes hangs it on the head
	// bone). Not one whose helm is taken off ("hide": Metal), not one in a boss's look or in the father's body (another body
	// altogether), not one frozen into ice (the ice covers the helm's openings as it covers the rest).
	struct HelmEyes { const char* Body; const char* Mesh; };
	constexpr HelmEyes HelmEyesOf[] = {
		{ "RaiderB", "/Game/Characters/V02/HelmEyes/SM_HelmEyes_RaiderB" },
		{ "RaiderC", "/Game/Characters/V02/HelmEyes/SM_HelmEyes_RaiderC" },
	};
	// the sheet for this person, or nothing. Body: the body he is drawn with in the end (a look's "mesh" over his own), in any
	// spelling: a foe's is the name of his mesh, and a packaged game spells a name as anybody first did (LGRuleWord.h)
	inline const char* HelmEyesFor(const std::string& Body, bool bHelmOff, bool bOtherBody, bool bIce)
	{
		if (bHelmOff || bOtherBody || bIce) return nullptr;
		for (const HelmEyes& H : HelmEyesOf) if (LGCore::SameWord(Body, H.Body)) return H.Mesh;
		return nullptr;
	}
	// a foe in play. What his look hangs on his head bone: under a cloth wound round the head the helm's openings stay free
	// ("Two eyes are left", blender_coast_things.py face_wrap: part 13's guards); under a helm, a crest or a mane of a boss's
	// own they do not, and he gets no sheet
	inline bool HelmEyesUnder(const std::string& HeadPart) { return LGCore::RuleWord(HeadPart).find("facewrap") != std::string::npos; }
	// ... and from how far his are drawn: at 30 m an opening is under three points of a phone's picture
	constexpr float HelmEyesFoeCullM = 30.f;
	// is he in this beat: Names(word) says whether the beat's text has the word in quotes
	template <class FNames> bool HeadIn(const PersonHead& H, const FNames& Names) { return Names(H.Key) || (*H.Who && Names(H.Who)); }

	// Nothing held the foes' bodies between two fights, so a collection threw them out and the next foe read his from
	// the disk again, inside the frame: four times in the first 160 s of Chapter One. What comes back again and again
	// stays in memory: the three bodies nearly every foe and villager is built on (SKM_<body>, MI_<body>_<slot>), for
	// the session (lg.WarmSet)
	constexpr const char* HeldBodies[] = { "RaiderA", "RaiderB", "RaiderC" };
	constexpr const char* HeldSlots[] = { "Skin", "Ember", "Cloth", "Leather", "Metal" };
	constexpr const char* HeldFoeParts[] = { "/Game/Materials/M_LanternGlow", "/Game/Materials/MI_EnvIron", "/Game/Characters/Anims/Retargeted/UAL1_Standard_Anim_Armature_Death01" };
	// ... and Saska's hood, cowl and the two clips she stands in, while a chapter that has her is open
	constexpr const char* HeldSaska[] = { "/Game/Characters/V02/Saska/SM_SaskaHoodR11", "/Game/Characters/V02/Saska/SM_SaskaCowlR11",
		"/Game/Characters/Anims/Retargeted/UAL1_Standard_Anim_Armature_Idle_Loop", "/Game/Characters/Anims/Retargeted/UAL2_Standard_Armature_Consume" };

	// the chains' links nobody sees. Each hand has room for 200 of them, 374 triangles a link; with the brand
	// in the hand not one is shown (the coil on the forearm is a mesh of its own), but all 200 lay in the hand at a thousandth
	// of their size and went through the picture in every frame of the game: 150,000 triangles for the two hands, a third of
	// what a weak phone draws in the whole village. Now the chain has the links it shows, by sixteens, so that one running out
	// isn't built anew at every link; it gives some back only when more than 32 lie idle, so that one that sways by a link
	// doesn't go to and fro. None shown: the caller doesn't draw it at all
	inline int LinksKept(int Shown, int Have, int Room)
	{
		const int Want = Shown <= 0 ? 0 : Shown >= Room ? Room : (Shown + 15) / 16 * 16 < Room ? (Shown + 15) / 16 * 16 : Room;
		return Want > 0 && Have >= Want && Have <= Want + 32 && Have <= Room ? Have : Want;
	}
}
}
