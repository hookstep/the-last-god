// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// what a landed blow shows on the body it lands on. Arin bleeds red; each foe by what it is:
//   Ashbound raiders (raiders, lantern wardens, shieldbearers)  Red:       a short red spurt and a small mark
//   the Wickeyes and the Thornlings, the Thornwarden (beasts)   Dark:      darker red
//   the Drowned and the dead (Mardun)                           Ichor:     dark ichor, near black
//   Veyr the Hollow Warden (stone)                              StoneDust: grey stone dust and blue sparks, no mark
//   a body of ice or crystal                                    IceShards: pale ice shards, no mark
// Teen / PEGI 12: small fast spurts (a dozen droplets, gone in half a second) and palm-sized marks that fade in a few
// seconds; no pooling, nothing severed. Cheap: at most MaxLive spurts and MaxMarks marks alive in a world, a body
// spurts at most once every BodyGap seconds, and a blocked or parried blow shows sparks (the "hit" event), never blood.
// Engine-free so Tests/run-tests.sh checks it (Tests/LGBloodTests.cpp); ULGFXSubsystem::SpawnHit runs it.
#pragma once

#include <string>

namespace LGCore::Blood
{
	enum class EBlood { Red, Dark, Ichor, StoneDust, IceShards, None };

	// a foe kind as ELGFoeKind spells it ("Raider", "Drowned", "Veyr") or "Arin" -> what its hits show
	EBlood BloodOf(const std::string& Kind);
	const char* Name(EBlood B);
	// the FX.json event a blood type spawns ("bloodRed" ...); null for None
	const char* EventOf(EBlood B);
	// a ground mark under the body (the fluids only)
	inline bool LeavesMark(EBlood B) { return B == EBlood::Red || B == EBlood::Dark || B == EBlood::Ichor; }
	// the mark's tint (MD_BloodMark's Color, linear)
	struct Tint { float R, G, B; };
	Tint MarkTint(EBlood B);

	// ---- the budget ----
	constexpr int MaxLive = 6;           // spurts alive in a world at once; a seventh is skipped
	constexpr float SpurtLife = 0.6f;    // a spurt's longest particle life (Scripts/vfx_spec.json NS_BloodSpurt ...)
	constexpr int MaxMarks = 6;          // marks alive at once; the oldest is retired for a new one
	constexpr float MarkLife = 4.0f;     // a mark fades out over its life
	constexpr float MarkSizeMaxCm = 34.f; // a mark's widest
	constexpr float BodyGap = 0.12f;     // one spurt per body per this many seconds (a flurry of light blows)
	constexpr float MarkGap = 0.6f;      // and one mark per body per this many seconds
	constexpr int MaxDroplets = 16;      // the most particles one spurt's emitters spawn (checked against the spec)

	// may this body spurt now? Live = spurts alive in the world, Now/Last = this body's clock (Last < 0: never)
	inline bool SpurtAllowed(int Live, double Now, double Last) { return Live < MaxLive && (Last < 0.0 || Now - Last >= BodyGap); }
	inline bool MarkAllowed(EBlood B, double Now, double Last) { return LeavesMark(B) && (Last < 0.0 || Now - Last >= MarkGap); }
	// a blow's weight (damage share of the body's max health, about 0.02-0.4) -> the spurt's scale, 0.7 to 1.15
	float SpurtScale(float Weight);
	// and the mark's size in cm, 16 to MarkSizeMaxCm
	float MarkSize(float Weight);
}
