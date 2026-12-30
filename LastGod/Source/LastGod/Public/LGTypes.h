// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Shared UE-side types for THE LAST GOD: foe kinds and states, a hit, and move-space <-> world conversion.
#pragma once

#include "CoreMinimal.h"
#include "LGCore/LGCoreTypes.h"
#include "LGTypes.generated.h"

UENUM(BlueprintType)
enum class ELGFoeKind : uint8
{
	Raider,  // the Ashbound raiders of the village fight
	Hunter,  // the trial after the awakening
	Veyr,    // Veyr, the Hollow Warden (the boss): cannot be launched or thrown down
	// v0.4 Part 1
	Drowned,       // Chapter II: the drowned of Glasswater; slow lunge-and-grab (blue tell), a freezing spray
	Warden,        // an Ashbound tithe-lantern bearer: lobs lantern-fire, swings the lantern; a heavy breaks the lantern
	Shieldbearer,  // an Ashbound tower shield: blocks light blows from the front, bashes; Undertow tears the shield away
	Thornling,     // Chapter III: a black-iron briar thing; a thorn line erupts toward Arin, claw rakes; regrows unless burned
	Mardun,        // Chapter II boss, the Drowned King
	Thornwarden    // Chapter III boss, the living thorn seal
};

UENUM(BlueprintType)
enum class ELGFoeState : uint8
{
	Idle, Chase, Windup, Strike, Recover, Stagger, Air, Down, Getup, Finished, Dead,
	// seized by a grab (Hearthbreak, Chainfall): no AI, no gravity, placed by Arin's grab every tick
	Held
};

UENUM(BlueprintType)
enum class ELGStagger : uint8
{
	Flinch, Stagger, Heavy, Knockdown, Launch
};

UENUM(BlueprintType)
enum class ELGSource : uint8
{
	Chain, Sword, Heavy, Fire, Wall
};

UENUM(BlueprintType)
enum class ELGStage : uint8
{
	Arrival, Attack, Father, Awakening, Trial, Gate, Ascent, Boss, Altar, Complete,
	Directed   // Chapters II-III, run by ALGChapterDirector
};

// One blow landing on a foe. Distances in metres, speeds in m/s, as in the spec.
USTRUCT(BlueprintType)
struct FLGHit
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite) float Damage = 0.f;
	UPROPERTY(BlueprintReadWrite) ELGStagger Stagger = ELGStagger::Flinch;
	UPROPERTY(BlueprintReadWrite) float Push = 0.f;
	UPROPERTY(BlueprintReadWrite) float Launch = 0.f;
	UPROPERTY(BlueprintReadWrite) float Lift = 0.f;
	UPROPERTY(BlueprintReadWrite) float HitStop = 0.f;
	UPROPERTY(BlueprintReadWrite) ELGSource Source = ELGSource::Chain;
	UPROPERTY(BlueprintReadWrite) bool bAir = false;
	UPROPERTY(BlueprintReadWrite) bool bBreakPoise = false;
	UPROPERTY(BlueprintReadWrite) bool bReact = true; // false: the pre-v0.10 rules (fire, finishers)
	UPROPERTY(BlueprintReadWrite) FName MoveId;
	UPROPERTY(BlueprintReadWrite) FVector From = FVector::ZeroVector;    // origin of the blow (world, cm)
	UPROPERTY(BlueprintReadWrite) FVector Contact = FVector::ZeroVector; // where it landed (world, cm)
	// which way the weapon was travelling across Arin's front at contact: -1 toward his left .. +1 toward his right
	UPROPERTY(BlueprintReadWrite) float Side = 0.f;
};

namespace LG
{
	constexpr float CmPerM = 100.f;

	// Move space (metres; +X left, +Y up, +Z forward) to a world point, for a move that started facing Yaw0Deg at Origin.
	inline FVector MoveToWorld(const LGCore::Vec3& M, const FVector& Origin, float Yaw0Deg)
	{
		const LGCore::Vec3 U = LGCore::ToUnreal(M);
		return Origin + FRotator(0.f, Yaw0Deg, 0.f).RotateVector(FVector(U.X, U.Y, U.Z));
	}

	// JS: the frame of the level data (Content/Data/Chapters, Bounds.json, Gameplay.json), in metres: x right, y up, z
	// towards the camera at the start. The game's first prototype used it, and "JS" in a name or a comment always means
	// this frame. Unreal: centimetres, X forward up the valley. Arin starts at JS (0, 27) facing -z; the shrine is at
	// JS (0, -34). So X = -z, Y = x, Z = y
	inline FVector FromJs(double X, double Y, double Z) { return FVector(-Z, X, Y) * CmPerM; }
	// JS yaw (forward = (sin yaw, cos yaw) in x/z) to UE yaw in degrees.
	inline float YawFromJs(double JsYaw) { return FMath::RadiansToDegrees(PI - JsYaw); }

	// characters: put the body /Game/Characters/V02/<Name>/SKM_<Name> on a mesh component with each slot's
	// MI_<Name>_<Slot> (assigned by slot name here, so the meshes need no baked material list). False if missing.
	LASTGOD_API bool ApplyCharacter(class USkeletalMeshComponent* Mesh, const TCHAR* Name);
	// hide (or show) every section of a body drawn with the named material slots (a helmet, a hood)
	LASTGOD_API int32 ShowSlots(class USkeletalMeshComponent* Mesh, const TArray<FString>& Slots, bool bShow);
	// ("holes in village people's forearms"): the raider B and C bodies have no skin under the iron bracer, and a villager is
	// that body without its iron. The missing strip (LGCore/LGForearm.h) is hung on each forearm as a small mesh in the body's own skin
	// material, as it is at the time of the call (so: after the look, the head and the ice). Nothing for the body A, for one whose skin
	// is not drawn or who wears sleeves of his own, and never twice. Returns how many were made
	// (where that skin cuts by the neck's picture, the strip has the same skin with a picture that keeps everything, or the
	// picture cuts the strip away again: LGCore/LGForearmMask.h, lg.ForearmWhole)
	LASTGOD_API int32 CloseForearms(class USkeletalMeshComponent* Body);
	// a person's own scanned-quality face (/Game/Characters/Faces/<Key>: SKM_<Key>_Face with the 12 LGFace morphs,
	// its grooms, and MI_<Key>_SkinNoHead for the body). The face follows the body's bones (leader pose) and the body's
	// own head and hair sections are hidden. Returns the face, or null (the body keeps its own head) when the assets are
	// missing or lg.MetaFace is 0.
	// (bForce: whatever lg.MetaFace says; 1.0.39 Arin's v6 head, on its own switch lg.ArinHead)
	LASTGOD_API class USkeletalMeshComponent* AttachMetaFace(class USkeletalMeshComponent* Body, const TCHAR* Key, bool bForce = false);
	// which head Arin wears (lg.ArinHead, or -devArinHead=<n>): 7 = the v7 head, 6 = the v6 face, 0 = the body's own
	LASTGOD_API int32 ArinHead();
	// the v7 head's beard (lg.ArinBeard, or -devArinBeard=<n>): 1 = long (Faces/ArinV7L, the default), 0 = short (Faces/ArinV7)
	LASTGOD_API int32 ArinBeard();
	// the painted outfit and the rebuilt mantle (lg.ArinOutfit, or -devArinOutfit=<n>): 1 on (the default), 0 the body's own
	LASTGOD_API int32 ArinOutfit();
	// the father's own head (lg.FatherHead, or -devFatherHead=<n>): 1 = Faces/FatherV1 (Arin's v7 head aged to about
	// sixty), 0 = as before (the body's own head in Chapter I, the raider body in the Book Two scenes)
	LASTGOD_API int32 FatherHead();
	// puts the father's head on one of his bodies (Arin's body, SKM_Arin) once; returns the head, or null when the switch is
	// 0 or the assets are missing (the body keeps its own head)
	LASTGOD_API class USkeletalMeshComponent* DressFatherHead(class USkeletalMeshComponent* Body);
	// the father's forearm and chest patches (the body's Ember slot, no brand): MI_FatherV1_Arm in his head's skin tone
	// when his head is on, else MI_Arin_FatherArm
	LASTGOD_API class UMaterialInterface* FatherArm();
	// a scene person's own head (Faces/<key>, Arin's v7 head made into another person), each behind its own switch so a
	// bad one can be turned off without a build: Saska (lg.HeadSaska, Faces/SaskaV1, on RaiderC), the raider-A people
	// (lg.HeadRaiderA, Faces/RaiderAV1) and the raider-B people (lg.HeadRaiderB, Faces/RaiderBV1); 0 = the body's own head.
	// Returns the head, or null (switch off, a boss's look, no assets): the body keeps its own head
	// part 12: this person on this body has a head and wool of his own (all of his files are there; LGCore/LGFrameBudget.h, bOwnHood):
	// no raider's hood and cowl are made for him
	LASTGOD_API bool HasOwnHood(const FString& Name, const FString& Mesh);
	LASTGOD_API class USkeletalMeshComponent* DressPersonHead(class USkeletalMeshComponent* Body, const FString& Name, const FString& Mesh, const FString& WantHead = FString());
	// part 13: a tone of his own on a person's own head and on the clothes that head brought (null: as they are). A
	// scene's "face" and "clothes" (and a later boss.json, "woman")
	LASTGOD_API void TonePerson(class USkeletalMeshComponent* OwnHead, const FLinearColor* Face, const FLinearColor* Clothes);

	inline ELGStagger ToStagger(LGCore::EStagger S) { return static_cast<ELGStagger>(static_cast<uint8>(S)); }
	inline FName ToName(const std::string& S) { return FName(UTF8_TO_TCHAR(S.c_str())); }
	// (a name on its way to a rule: LG::RuleWord, LGRuleName.h; its raw text is spelled as the packaged game likes)
}
