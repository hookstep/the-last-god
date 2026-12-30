// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the game's own fire (LGCore/LGFlames): a phone pays less for it than for the fire before, a weak phone gets fewer tongues with
// the same edge, no fire hides a face, Arin or a blow's warning, FIRE runs along the ground away from Arin and is over in time, what the
// mesh holds is what the material reads, and the wiring is behind lg.Fire. Run by Tests/run-tests.sh: flames-tests <tree>.
#include "LGCore/LGFlames.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

static int GChecks = 0, GFailed = 0;
static void Check(bool bOk, const std::string& What)
{
	++GChecks;
	if (!bOk) { ++GFailed; std::printf("FAIL: %s\n", What.c_str()); }
}
static bool Has(const std::string& Hay, const std::string& Needle) { return Hay.find(Needle) != std::string::npos; }
static std::string ReadFile(const std::string& P) { std::ifstream F(P); std::stringstream S; S << F.rdbuf(); return S.str(); }

namespace F = LGCore::Flames;
using K = F::EKind;
static bool Stands(const F::Card& C) { return C.Kind == K::Fire || C.Kind == K::Lick; }
static float Man(int Seed, bool bLow) { float A = 0.f; for (int P = 0; P < F::BodyParts; ++P) A += F::Area(F::Body(P, 1.f, bLow, Seed + P)); return A; }

int main(int Argc, char** Argv)
{
	const std::string Tree = Argc > 1 ? Argv[1] : ".";
	// --- what it costs. Before (counted and computed): one NS_Fire is 19 m2 of flame and 22 m2 of smoke, FIRE four of
	// them and a burning foe one, each beside its glowing balls
	for (int Seed = 0; Seed < 40; ++Seed)
	{
		const std::string N = " (seed " + std::to_string(Seed) + ")";
		Check(F::Area(F::Bed(0.4f, 1.1f, false, Seed)) < 4.f, "a pit's tongues cover under 4 m2" + N);
		Check(Man(Seed, false) < 3.6f, "a burning man under 3.6 m2 where he was 41 (19 of flame, 22 of smoke)" + N);
		Check(F::Area(F::Wave(1.4f, false, nullptr, Seed)) < 55.f && F::Area(F::Wave(1.f, false, nullptr, Seed)) < 33.f, "FIRE's tongues under 33 m2 (under Fury 55) where they were 76" + N);
		// (what lies on the ground costs too; counted apart since the first count forgot it. Before: 88 m2 of smoke)
		Check(F::Lying(F::Wave(1.f, false, nullptr, Seed)) < 50.f && F::Lying(F::Wave(1.f, true, nullptr, Seed)) < 23.f, "and what lies under 50 m2, on a weak phone under 23" + N);
		Check(F::Area(F::Ring(4.f, false, 0.f, 0.f, Seed)) < 52.f && F::Area(F::Ring(4.f, true, 0.f, 0.f, Seed)) < 0.6f * F::Area(F::Ring(4.f, false, 0.f, 0.f, Seed)), "Fury's ring under 52 m2, on a weak phone little over half" + N);
		Check(F::Area(F::Wave(1.f, false, nullptr, Seed)) + 8.f * Man(Seed, false) + 3.f * 1.9f < 68.f, "FIRE on eight foes at once, four of them flaring up: under 68 m2 of flames where it was 230" + N);
		// --- a weak phone: fewer tongues, never none, and never a ball of glow in their place
		const std::vector<F::Card> Full[4] = { F::Bed(0.4f, 1.1f, false, Seed), F::Wave(1.f, false, nullptr, Seed), F::Wall(1.f, 1.5f, false, Seed), F::Smoulder(0.3f, false, Seed) };
		const std::vector<F::Card> Few[4] = { F::Bed(0.4f, 1.1f, true, Seed), F::Wave(1.f, true, nullptr, Seed), F::Wall(1.f, 1.5f, true, Seed), F::Smoulder(0.3f, true, Seed) };
		for (int I = 0; I < 4; ++I)
		{
			Check(F::Tongues(Few[I]) > 0 && F::Tongues(Few[I]) < F::Tongues(Full[I]), "a weak phone draws fewer tongues, not none: fire " + std::to_string(I) + N);
			Check(F::Area(Few[I]) < 0.85f * F::Area(Full[I]) && Few[I].size() <= Full[I].size(), "and pays less: fire " + std::to_string(I) + N);
		}
		Check(Man(Seed, true) > 0.f && Man(Seed, true) < Man(Seed, false) && F::Body(2, 1.f, true, Seed).empty() && F::Body(3, 1.f, true, Seed).empty(), "a weak phone's burning man has two fires, not four" + N);

		// --- on a man: what stands before him is small; the big tongues stand behind his shoulders
		for (int P = 0; P < F::BodyParts; ++P)
			for (const F::Card& C : F::Body(P, 1.f, false, Seed))
			{
				if (C.Kind == K::Fire) Check(P == 0 && C.X < 0.f && C.Push < 0.f, "the big tongues are at his back, behind his head" + N);
				if (C.Kind == K::Lick && P > 0) Check(C.H <= 0.85f && C.W <= 0.55f, "at hip and arm only licks" + N);
				if (C.Kind == K::Lick && C.Push > 0.f && P != 1) Check(C.Y < 0.f && std::fabs(C.Y) + (P == 2 ? 0.24f : 0.f) >= 0.28f, "before him only on the side without a weapon, and beside his face" + N);
				Check(!Stands(C) || C.H <= 1.45f, "no tongue on him taller than 1.45 m" + N);
				Check(C.Kind != K::Soot && C.Kind != K::Coals && (C.Kind != K::Warm || (P == 3 && C.Much < 0.4f)), "no smoke round him, his light only on the ground" + N);
			}
		// struck by FIRE: one tall tongue more, behind him and over within the second; the rest is as it was
		{
			const std::vector<F::Card> A = F::Body(0, 1.f, false, Seed), B = F::Body(0, 1.f, false, Seed, 0.2f);
			Check(B.size() == A.size() + 1 && B[0].Kind == K::Fire && B[0].H > 1.5f && B[0].X < 0.f && B[0].Push < 0.f && B[0].Delay + B[0].Life + 0.35f < 1.2f, "a flare is one tongue, behind him, over soon" + N);
		}
		// --- 1.0.51, the crowned giant's own fire (NS_FireClean: three places, 29 soft balls each, 0.55 to 1.05 m across): his size is 2.1
		{
			const std::vector<F::Card> L = F::Own(false, 2.1f, false, Seed), R = F::Own(false, 2.1f, false, Seed + 1), C = F::Own(true, 1.05f, false, Seed + 2);
			Check(F::Area(L) + F::Area(R) + F::Area(C) < 6.f, "the giant's own fire covers under 6 m2 where it was 55" + N);
			for (const std::vector<F::Card>* V : { &L, &R }) for (const F::Card& Q : *V) Check(!Stands(Q) || (Q.X < 0.f && Q.Push <= 0.f && Q.H <= 1.6f), "on his shoulders it stands behind him, never before his face" + N);
			for (const F::Card& Q : C) Check(C.size() == 1 && Q.Kind == K::Lick && Q.H <= 0.45f && Q.X == 0.f && Q.Y == 0.f && Q.Z >= 0.f && Q.Z < 0.2f && Q.Z + Q.H > 0.4f && Q.Push > 0.f && Q.Push < 0.2f, "in his chest one lick, off the ember core (0.21 across the half): its foot in it, half of it over it" + N);
			Check(F::Own(false, 2.1f, true, Seed)[0].Kind == K::Fire && F::Tongues(F::Own(false, 2.1f, true, Seed)) == 5 && F::Area(F::Own(false, 2.1f, true, Seed)) < 0.85f * F::Area(L), "a weak phone's giant has one tongue a shoulder" + N);
		}
		// --- Arin in Fury: licks, nothing over his belt, and the light at his feet
		for (int P = 0; P < F::HeroParts; ++P)
			for (const F::Card& C : F::Hero(P, false, Seed)) Check((C.Kind == K::Lick && P < 2 && C.H <= 0.55f && C.X <= 0.f) || C.Kind == K::Ember || (C.Kind == K::Warm && P == 2 && C.Much < 0.4f), "Fury burns low on Arin" + N);
		// --- his brands: along the iron, and small
		for (const F::Card& C : F::Blade(0.7f, false, Seed)) Check(C.Kind == K::Lick && C.H <= 0.57f && C.X >= -0.1f && C.X <= 0.75f, "a brand's tongues stand on the brand" + N);
		Check(F::Blade(0.7f, true, Seed).size() < F::Blade(0.7f, false, Seed).size() && F::Hands(true, Seed).size() < F::Hands(false, Seed).size(), "a weak phone has fewer on brand and hand" + N);
		for (const F::Card& C : F::Hands(false, Seed)) Check(C.Life > 0.f && C.Delay + C.Life < 0.4f, "the hands flash, they do not burn on" + N);
		// --- the ring of Fury: from him outwards to where the blow reaches, gone soon, nothing in the lens
		for (const F::Card& C : F::Ring(4.f, false, 0.f, 0.f, Seed))
		{
			const float R = std::sqrt(C.X * C.X + C.Y * C.Y);
			if (Stands(C)) Check(R > 0.9f && R < 4.2f && C.X > -2.6f && C.Delay + C.Life <= F::RingSeconds && C.Delay < 0.2f && C.H < 1.75f, "the ring stands between Arin and the end of the blow, and is over in time" + N);
			Check(C.Kind != K::Soot && C.Life > 0.f, "it leaves no smoke" + N);
		}

		// --- FIRE: from a step before Arin outwards, each step later than the one before, over in time, low except for one surge
		const std::vector<F::Card> W = F::Wave(1.f, false, nullptr, Seed);
		int Surges = 0;
		for (const F::Card& C : W)
		{
			Check(C.Life > 0.f && C.Life <= F::MaxLife, "every card of it ends by itself" + N);
			if (!Stands(C)) { if (C.Kind != K::Soot) Check(C.Delay + C.Life < F::WaveSeconds + 0.3f, "its sparks and light go with it" + N); continue; }
			Check(C.X >= 1.04f || (C.Kind == K::Lick && std::fabs(C.Y) - 0.5f * C.W >= 0.3f && C.X >= 0.4f && C.H < 1.f), "nothing of it burns on Arin: before him, or low beside his feet" + N);
			Check(std::fabs(C.Y) <= 0.75f * C.X + 0.65f, "it opens like the blow (37 degrees to each side), not wider" + N);
			Check(std::fabs(C.Z) < 0.1f, "it stands on the ground" + N);
			Check(C.Delay + C.Life + 0.3f <= F::WaveSeconds + 0.1f, "its last tongue is gone in time" + N);
			Check(C.H <= 2.4f, "nothing much taller than a man" + N);
			if (C.H > 1.9f) ++Surges;
		}
		Check(Surges == 1, "one surge" + N);
		for (const float Foe : { 0.8f, 2.f, 3.5f, 5.f, 9.f })
			for (const F::Card& C : F::Wave(1.f, false, nullptr, Seed, Foe))
				if (Stands(C) && C.H > 1.9f) Check(C.X >= 1.3f && C.X <= 6.f && (Foe < 1.2f || Foe > 5.7f || std::fabs(C.X - Foe - 0.25f) < 0.01f), "the surge stands just behind the first foe it reaches" + N);
		{
			// the two that lie: the warm light is gone when the ground comes up black (on each other they read as blood)
			float LightEnds = 0.f, SootStarts = 9.f, Widest = 0.f, Narrowest = 9.f;
			for (const F::Card& C : W)
			{
				if (C.Kind == K::Warm) LightEnds = std::max(LightEnds, C.Delay + C.Life + 0.3f);
				if (C.Kind == K::Soot) SootStarts = std::min(SootStarts, C.Delay);
				if (C.Kind == K::Fire && C.X > 4.3f && C.X < 6.f) Widest = std::max(Widest, std::fabs(C.Y) + 0.5f * C.W);
				if (C.Kind == K::Fire && C.X < 1.5f) Narrowest = std::min(Narrowest, std::fabs(C.Y) + 0.5f * C.W);
			}
			Check(LightEnds <= 0.61f && SootStarts >= 0.5f, "its light has all but gone when the soot comes" + N);
			Check(Widest > 1.8f && Narrowest < 1.f, "about a metre and a half wide at Arin, four at five metres" + N);
		}
	}
	for (int S = 1; S < F::WaveSteps; ++S) Check(F::WaveStepAt(S) > F::WaveStepAt(S - 1) && F::WaveDelay(S) > F::WaveDelay(S - 1) + 0.03f && F::WaveWide(F::WaveStepAt(S)) >= F::WaveWide(F::WaveStepAt(S - 1)) && F::WaveLane(S, 0) < 0.f && F::WaveLane(S, 0) == -F::WaveLane(S, 2), "the wave runs outwards");
	{
		// the ground under it: every card goes with its step, the soot lies along the slope
		float Ground[F::WaveLanes * F::WaveSteps];
		for (int I = 0; I < F::WaveLanes * F::WaveSteps; ++I) Ground[I] = 0.1f * (F::WaveStepAt(I % F::WaveSteps) - F::WaveStepAt(0));
		const std::vector<F::Card> A = F::Wave(1.f, false, nullptr, 3), B = F::Wave(1.f, false, Ground, 3);
		bool bUp = A.size() == B.size(), bSlope = true;
		for (size_t I = 0; bUp && I < A.size(); ++I)
		{
			// (every card over its own spot of the slope; past the ends of what was asked it goes on level)
			bUp = std::fabs(B[I].Z - A[I].Z - 0.1f * (std::min(F::WaveStepAt(F::WaveSteps - 1), std::max(F::WaveStepAt(0), B[I].X)) - F::WaveStepAt(0))) < 0.02f;
			if (B[I].Kind == K::Soot) bSlope = bSlope && std::fabs(B[I].SlopeX - 0.1f) < 0.02f && std::fabs(B[I].SlopeY) < 0.01f;
		}
		Check(bUp && bSlope, "on a slope it climbs with the ground");
	}
	// --- drawn in this order, so the order is what covers what: the ground first, then back to front
	for (const std::vector<F::Card>& Cards : { F::Bed(0.4f, 1.1f, false, 5), F::Wave(1.f, false, nullptr, 5), F::Smoulder(0.3f, false, 5) })
	{
		bool bStanding = false, bOrder = true;
		float Last = -1e9f;
		for (const F::Card& C : Cards)
		{
			if (Stands(C)) bStanding = true; else if (C.Kind >= K::Coals && bStanding) bOrder = false;
			if (C.Kind == K::Fire && C.X == 0.f) { if (C.Push < Last) bOrder = false; Last = C.Push; }
		}
		Check(bOrder, "the ground is drawn first, the front tongues last");
	}
	// --- the mesh is what the material reads
	{
		const std::vector<F::Card> Cards = F::Wave(1.f, false, nullptr, 2);
		std::vector<F::Vertex> V;
		std::vector<int> T;
		F::Mesh(Cards, V, T);
		size_t Want = 2;
		for (const F::Card& C : Cards) Want += C.Kind == K::Ember || C.Kind >= K::Coals ? 4u : 2u * (F::Segments + 1);
		Check(V.size() == Want && T.size() % 3 == 0, "so many vertices as its cards need, and two for the box");
		Check(*std::max_element(T.begin(), T.end()) == static_cast<int>(V.size()) - 3, "the box's two are in no triangle");
		bool bIn = true, bKind = true;
		const F::Vertex &Lo = V[V.size() - 2], &Hi = V.back();
		for (const F::Card& C : Cards) for (int I = 0; I < 3; ++I) { const float P = I == 0 ? C.X : I == 1 ? C.Y : C.Z + (Stands(C) ? C.H : 0.f); bIn = bIn && P >= Lo.P[I] && P <= Hi.P[I]; }
		for (size_t I = 0; I + 2 < V.size(); ++I) bKind = bKind && V[I].UV[3][0] >= 0.f && V[I].UV[3][0] <= 5.f && std::fabs(V[I].UV[0][0]) == 0.5f && V[I].UV[0][1] >= 0.f && V[I].UV[0][1] <= 1.f;
		Check(bIn && bKind, "the box holds every tongue at its full height; kinds and corners in range");
		std::vector<F::Vertex> None;
		F::Mesh({}, None, T);
		Check(None.empty() && T.empty(), "no cards, no mesh");
	}
	// --- the wiring
	const std::string Src = Tree + "/LastGod/Source/LastGod/Private/";
	const std::string Eng = ReadFile(Src + "LGFlamesRuntime.cpp"), Sur = ReadFile(Src + "LGSurgeFX.cpp"), Fx = ReadFile(Src + "LGFX.cpp"), Foe = ReadFile(Src + "LGEnemy.cpp");
	Check(Has(Eng, "TEXT(\"lg.Fire\"), 1") && Has(Eng, "CVarFire.GetValueOnGameThread() != 0 && Material() != nullptr"), "lg.Fire is on, and without the material the old fires burn");
	Check(Has(Eng, "{ DataLitAt = 0, DataEndsAt = 1, DataDiesIn = 2, DataLeanAt = 3, DataSizeAt = 6, DataBrightAt = 7 }") && Has(Eng, "/Game/VFX/Fire/M_FX_Fire.M_FX_Fire"), "the eight numbers lie where the material looks for them");
	Check(!Has(Eng, "NewObject<UPointLight"), "no light is made for a fire (a moving light in a fight costs a phone its light grid)");
	Check(Has(Sur, "FL::Wave(Strength, LGFlames::Low()") && Has(Sur, "FL::Body(Part, S, bLow") && Has(ReadFile(Src + "LGCharacter.cpp"), "1.f, 1.6f, E->GetMesh(), ") && Has(ReadFile(Src + "LGComboComponent.cpp"), "0.45f, Enemy->GetMesh())"), "FIRE and Fury light the foe himself");
	Check(Has(Sur, "FL::Hero(I, ") && !Has(Sur, "FL::Body(I"), "Fury burns at Arin's hip and calf, never on his back (it hides nothing of him)");
	Check(Has(Fx, "LGFlames::Relight(N)) continue;") && Has(Eng, "Old->Deactivate()") && !Has(Eng, "Old->DestroyComponent"), "the maps' fires are lit anew, the old ones stay in place, dark (the crackle goes by their name)");
	// (FIRE pressed at the gate's wall: the ray for the first step began inside the wall's invisible box and gave back its own start, so the
	// whole wave stood a metre and a half in the air)
	Check(Has(Eng, "if (!H.bStartPenetrating && H.ImpactNormal.Z > 0.3f)") && Has(Sur, "LGFlames::GroundAt(GetWorld(), P, 60.f, 400.f, Z)) return Near;") && Has(Sur, "Last = Stands;"), "a ray that begins inside something has not found the ground; the first step then stands where Arin stands");
	Check(Has(ReadFile(Src + "LGPuzzle.cpp"), "ALGBurnFlame::Spawn(GetWorld(), At, 0.8f, 0.9f, nullptr, -1.f, true)") && Has(Sur, "if (bHere) Z = static_cast<float>(At.Z);"), "the fire that climbs the gate's wall burns where it is told to");
	{
		// the crowned giant (the film: soft patches over his face and chest while the pits beside him burned sharp)
		const std::string Look = ReadFile(Src + "LGBossLook.cpp");
		const size_t Ours = Look.find("if (Key.StartsWith(TEXT(\"Thornwarden\")) && LGFlames::On() && A->GetStringField(TEXT(\"event\")) == TEXT(\"thornFire\"))"), Lit = Look.find("Fires.Add(F); continue;", Ours), Old = Look.find("FX->SpawnAttached(", Ours);
		Check(Ours != std::string::npos && Lit != std::string::npos && Lit < Old, "the giant's own fire is the game's own, and the soft one is not lit beside it");
		// (the scene before the fight dresses him at the size of a man, his actor a quarter turn off the way he faces)
		Check(Has(Look, "Flames::Own(bCore, static_cast<float>(Sc) * ScaleFor(Key), ") && Has(Look, "static_cast<float>(Body->GetRightVector().Rotation().Yaw), Cards)") && Has(Look, "F->SetWorldRotation(FRotator(0.f, F->GetAttachParent()->GetRightVector().Rotation().Yaw, 0.f));"), "his fire has his size and stands behind him in his first scene as in the fight");
		Check(Has(Look, "const bool bCore = B.StartsWith(TEXT(\"spine\")) && WeakPart;") && Has(Look, "bCore ? WeakPart->GetComponentLocation() : FVector::ZeroVector"), "and the lick in his chest hangs on the core itself");
		Check(Has(Look, "if (FiresOut <= 0.f)\n\t\tfor (UProceduralMeshComponent* F : Fires) LGFlames::Burn(F, 0.f, 0.5f);") && Has(Look, "if (F) F->DestroyComponent();"), "it dies with him, once, and costs nothing after");
	}
	const std::string Com = ReadFile(Src + "LGComboComponent.cpp"), Tet = ReadFile(Src + "LGTetherComponent.cpp");
	Check(Has(Com, "LGSurge::FuryRing(A, Center") && Has(Com, "if (ShockwaveSystem && !bRing)") && Has(Com, "if (!LGFlames::On()) FX->Spawn(TEXT(\"fury\")"), "Fury begins with the ring of tongues, without the grey cloud and the yellow balls");
	Check(Has(Com, "T->SetAblaze(FuryTime > 0.f || ") && Has(Tet, "Flames::Blade(") && Has(Tet, "F->SetVisibility(false)"), "the brands burn in Fury and through a heavy blow, and cost nothing after");
	Check(Has(Eng, "NewObject<ULGFireMesh>(Owner)") && Has(Eng, "void ULGFireMesh::CollectPSOPrecacheData("), "the fire's mesh asks for its pipeline before it is drawn (the loading gate's warm-up)");
	Check(Has(Foe, "ALGBurnFlame::EndOn(GetMesh())"), "a dead foe's fire dies before he is gone");
	Check(!Has(ReadFile(Tree + "/LastGod/Content/Data/FX.json"), "\"NS_Fire\": \"/Game/VFX/NS_Fire"), "without lg.Fire the maps' fires are 1.0.49's");
	// (a Continue at Saska's hut puts the arena up before the maps' fires are lit anew: the smoke over its fire is the same system with the
	// flames switched off, and five of its seven stages burned in the air, up to 13 m high, two more on the ground)
	{
		const std::string Dress = ReadFile(Src + "LGArenaDress.cpp");
		auto Body = [](const std::string& Text, const std::string& From, const std::string& To) { const size_t A = Text.find(From), Z = A == std::string::npos ? A : Text.find(To, A); return Z == std::string::npos ? std::string() : Text.substr(A, Z - A); };
		auto Count = [](const std::string& Text, const std::string& What) { int N = 0; for (size_t A = Text.find(What); A != std::string::npos; A = Text.find(What, A + 1)) ++N; return N; };
		const std::string Smoke = Body(Dress, "static void Smoke(", "\n}"), Real = Body(Dress, "void LGArenaDress::FireAndLight(", "\n}"), Swap = Body(Fx, "for (UNiagaraComponent* N : Comps)", "N->Activate(true);");
		const size_t Made = Smoke.find("SpawnSystemAttached("), Tag = Smoke.find("\n\t\t{\n\t\t\tN->ComponentTags.Add(LGArenaDress::SmokeTag());"), Off = Smoke.find("N->SetEmitterEnable(");
		Check(Count(Dress, "SpawnSystem") == 2 && Count(Smoke, "SpawnSystem") == 1 && Count(Real, "SpawnSystem") == 1, "an arena makes the village's fire in two places: a fire, and the smoke over one");
		Check(Made != std::string::npos && Tag != std::string::npos && Off != std::string::npos && Made < Tag && Tag < Off, "every stage of the smoke says what it is as it is made");
		Check(!Has(Real, "SmokeTag") && Has(ReadFile(Tree + "/LastGod/Source/LastGod/Public/LGArenaDress.h"), "inline FName SmokeTag() { return FName(TEXT(\"LGSmoke\")); }"), "a real fire does not: it is lit anew like the map's");
		const size_t Asked = Swap.find("if (N->GetAsset() && !N->ComponentHasTag(LGArenaDress::SmokeTag()) && N->GetAsset()->GetName() == FString(*It.Key))");
		Check(Asked != std::string::npos && Asked < Swap.find("++Swapped;") && Swap.find("++Swapped;") < Swap.find("LGFlames::Relight(N)") && Swap.find("LGFlames::Relight(N)") < Swap.find("N->SetAsset(To);"), "and the smoke is passed over before any fire is lit anew");
	}
	{
		const size_t From = Eng.find("bool LGFlames::Relight(UNiagaraComponent* Old)"), To = Eng.find("\n}", From);
		const std::string Re = From == std::string::npos ? std::string() : Eng.substr(From, To - From);
		const std::string Word = "static const FName Relit(TEXT(\"LGRelit\"));", Asks = "if (Old && Old->ComponentHasTag(Relit)) return true;", Marks = "Old->ComponentTags.Add(Relit);";
		const size_t Asked = Re.find(Asks), Marked = Re.find(Marks), Dark = Re.find("Old->Deactivate();"), Done = Re.rfind("return true;");
		bool bFirst = Asked != std::string::npos;
		for (const char* Lit : { "return false;", "Light(", "InRing(", "LayRing(", "Spawn(" }) bFirst = bFirst && Asked < Re.find(Lit);
		Check(Has(Re, Word) && bFirst, "a fire of the map that ours burns for already is not lit a second time: asked before anything else, and answered like the first time (the old one stays dark)");
		// (no way out of it with "false" after the mark: a fire that found no ground the first time is tried again)
		Check(Marked != std::string::npos && Dark != std::string::npos && Marked < Dark && Re.find(Marks, Marked + 1) == std::string::npos && Re.find("return false;", Marked) == std::string::npos && Done > Dark, "it is marked once, as the old one goes dark, and only when ours burns in its place");
	}
	// (the old fire was read from storage in the middle of the fight, for the one foe in three who burns down, not shown, and thrown out again)
	{
		const size_t From = Foe.find("void ALGEnemy::TickFinish("), Loop = Foe.find("for (const int I : Due)", From), To = Foe.find("\n}", Loop);
		const std::string Fin = Loop == std::string::npos ? std::string() : Foe.substr(Loop, To - Loop);
		const size_t Own = Fin.find("if (B.bAttach && FCStringAnsi::Strstr(B.System, \"NS_Fire\") && LGFlames::On())"), Burn = Fin.find("ALGBurnFlame::Spawn(", Own), Next = Fin.find("continue;", Burn), Load = Fin.find("LoadObject<UNiagaraSystem>(");
		Check(Own != std::string::npos && Burn != std::string::npos && Next != std::string::npos && Load != std::string::npos && Own < Load && Burn < Load && Next < Load, "a foe who burns down in the game's own fire reads no other one from storage");
		Check(Fin.find("LoadObject<", Load + 1) == std::string::npos && Fin.find("NS_Fire", Next) == std::string::npos, "and nothing else in his finish asks for it");
	}
	std::printf("flames: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
