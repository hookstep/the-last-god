// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the game's own fire, engine-free: which cards a fire is made of and what each vertex of them holds. LGFlames.cpp (the
// engine's side) makes one mesh of them, one draw for a whole fire; the material M_FX_Fire (Scripts/build_fire.py) turns each card to
// the lens, plays the flame sheet (Tools/flame_sheet.py) on it, colours it by the age of the gas and cuts its edge. Metres, Z up.
//   Bed      a fire that stands in a ring or on wood: coals, two or three walls of tongues one behind the other, licks, embers
//   Smoulder a stump that still burns: licks and embers
//   Body     fire on somebody who still fights: tongues over both shoulders and behind his head, on the arm that holds no weapon and on
//            a thigh, orange light on the ground at his feet; nothing before the face
//   Hero     Arin's Fury: licks at hip and calf, the light at his feet; Blade: torn tongues along a brand, Hands: the cast's flash
//   Wave     FIRE itself: a front that opens like the blow's own cone and runs along the ground away from Arin, one tall surge at the
//            first foe it reaches, black ground with glowing crumbs behind it
//   Ring     the start of Fury: the same tongues in a ring that runs outward
//   Wall     something as tall as a man that burns from top to bottom (a briar wall's tile, a foe who dies)
#pragma once

#include <cstdint>
#include <vector>

namespace LGCore
{
namespace Flames
{
	// (the numbers the material reads: 0 and 1 stand and sway, 2 climbs, 3 to 5 lie on the ground)
	enum class EKind { Fire = 0, Lick = 1, Ember = 2, Coals = 3, Soot = 4, Warm = 5 };

	struct Card
	{
		EKind Kind = EKind::Fire;
		float X = 0.f, Y = 0.f, Z = 0.f; // the foot (a card on the ground: its middle)
		float W = 1.f, H = 1.f;          // width and height; an ember: how far it strays and how high it climbs
		float Phase = 0.f;               // 0..1: where in the loop it begins
		float Delay = 0.f;               // seconds after the fire is lit
		float Life = 0.f;                // its own seconds, 0: as long as the fire (at most MaxLife)
		float Push = 0.f;                // toward the lens (over 0: before what stands in the fire)
		float Heat = 1.f;                // 0 deep red .. 1 bright
		bool bMirror = false;
		float Much = 1.f;                // a card on the ground: how thick
		float SlopeX = 0.f, SlopeY = 0.f; // a card on the ground: how the ground rises along X and Y (metres a metre)
	};

	constexpr float MaxLife = 4.f;
	constexpr int Segments = 3; // a standing card is bent in this many pieces when it leans

	// Radius of the burning bed, Tall the height of its tongues; bLow: a weak phone's (fewer tongues, the same edge)
	std::vector<Card> Bed(float Radius, float Tall, bool bLow, int Seed = 0, bool bInStones = true); // bInStones false: in a bowl, without the black ground
	// the wet black ground round a fire that stands in snow (it lies under the ring: a mesh of its own, lit once and left)
	std::vector<Card> Ground(float Radius, float SlopeX, float SlopeY, int Seed = 0);
	// On: up to four places on the wood (three numbers each, metres), the first the highest; null: one spot
	std::vector<Card> Smoulder(float Radius, bool bLow, int Seed = 0, const float* On = nullptr, int Places = 0);
	// the parts hang on bones: 0 the root of the neck, 1 the hip, 2 the left upper arm, 3 the ground at his feet; X toward where he
	// looks, Y his right (his weapon's side). Flare from 0: struck by FIRE, so many seconds later one tongue as tall as he is stands up behind him
	constexpr int BodyParts = 4;
	constexpr float FlareSeconds = 0.55f;
	std::vector<Card> Body(int Part, float Size, bool bLow, int Seed = 0, float Flare = -1.f);
	// a giant whose own fire never goes out (the Thornwarden): a shoulder's tongue, lick and embers behind the bone,
	// or a small lick off the ember core in his chest (its foot from the core's middle). Size: his scale. It replaces some thirty soft balls of light a place (NS_FireClean)
	std::vector<Card> Own(bool bChest, float Size, bool bLow, int Seed = 0);
	// Arin while Fury burns: 0 the hip, 1 a calf, 2 the ground at his feet
	constexpr int HeroParts = 3;
	std::vector<Card> Hero(int Part, bool bLow, int Seed = 0);
	// along +X from a brand's ring to its tip (metres), and on the chain's first links behind the ring
	std::vector<Card> Blade(float Long, bool bLow, int Seed = 0);
	// a hand's fire in the first moment of the cast
	std::vector<Card> Hands(bool bLow, int Seed = 0);
	// along +X from Arin's feet. Ground: how high the ground is, WaveLanes rows (left, middle, right) of WaveSteps numbers, may be
	// null. SurgeAt: metres to the first foe it reaches (0: nobody, then where the front is widest)
	constexpr int WaveSteps = 7, WaveLanes = 3;
	constexpr float WaveSeconds = 1.15f; // the last tongue is gone
	constexpr float SootSeconds = 3.6f;
	float WaveStepAt(int Step);  // metres before Arin
	float WaveDelay(int Step);   // seconds after the cast
	float WaveWide(float At);    // how wide the front is there
	float WaveLane(int Step, int Lane); // how far to the side a lane is asked for its ground
	std::vector<Card> Wave(float Strength, bool bLow, const float* Ground = nullptr, int Seed = 0, float SurgeAt = 0.f);
	// round Arin's feet out to Radius; +X away from the lens
	constexpr float RingSeconds = 0.75f;
	std::vector<Card> Ring(float Radius, bool bLow, float SlopeX = 0.f, float SlopeY = 0.f, int Seed = 0);
	std::vector<Card> Wall(float Width, float Tall, bool bLow, int Seed = 0);
	// a thrown fire: a head and its tail, which leans away from where it flies
	std::vector<Card> Thrown(float Size, bool bLow, int Seed = 0);

	// what a phone pays, in square metres of whole cards: those that stand, seen from the front; those that lie, seen from above
	float Area(const std::vector<Card>& Cards);
	float Lying(const std::vector<Card>& Cards);
	int Tongues(const std::vector<Card>& Cards); // walls count five, licks one

	struct Vertex { float P[3]; float UV[4][2]; std::uint8_t C[4]; };
	// the last two vertices belong to no triangle: they hold the box everything stays in (the cards all begin as a point)
	void Mesh(const std::vector<Card>& Cards, std::vector<Vertex>& OutVertices, std::vector<int>& OutTriangles);
}
}
