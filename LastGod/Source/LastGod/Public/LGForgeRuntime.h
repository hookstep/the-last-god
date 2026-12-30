// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// G10: the birth of the blades, the raid scene's last 5.5 seconds (LGCore/LGForge.h says what stands where at which second and
// is tested with no engine: Tests/LGForgeTests.cpp; this draws it and decides nothing).
// One component on Arin. It is made and its assets are loaded at the level's start; the scene opens it (Open: everything of it is drawn
// once then, too small to be seen, so that no picture waits for the graphics chip later); from the scene's second Forge::Begins on:
//   Step    called before his animation: his clip, his yaw, whether the chains are there already
//   tick    after his animation and before the chains: what the chains and the blades are told
//   Hang    in the middle of the chains' own tick, his fists just placed: the blades' rings under them
//   Place   after the chains: the sword, its halves, the steel round his arms, the drops and the fire at his hands as this frame draws
//           them, so nothing is a picture behind his fists
// The scene over or skipped, it leaves in that very picture and never leaves him with empty hands (Forge::AfterAt).
// lg.Forge 0, or any asset missing: the scene ends before it, as 1.0.50's, with 0.42 s of fire; the log says once what is missing.
#pragma once

#include <vector>
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LGCore/LGForge.h"
#include "LGCore/LGLivingFire.h"
#include "LGForgeRuntime.generated.h"

class ALGChapterDirector;
class ALGCharacter;
class UAnimSequenceBase;
class UInstancedStaticMeshComponent;
class ULGLivingFire;
class ULGTetherComponent;
class UMaterialInstanceDynamic;
class USkeletalMeshComponent;
class UStaticMeshComponent;

UCLASS()
class LASTGOD_API ULGForge : public UActorComponent
{
	GENERATED_BODY()

public:
	ULGForge();
	// on Arin, with everything it needs loaded; nullptr: the switch is off or something is missing (said once in the log)
	static ULGForge* Prepare(ALGCharacter* Arin);
	// his father's part of it (the clip of him behind his son)
	UAnimSequenceBase* FatherClip() const { return ClipFather; }
	// the clip in which the ash carries him off (LS_C1_Awakening); nullptr: not in this build
	static UAnimSequenceBase* TakenClip();

	// the raid's scene begins: Fire is lent to it for as long as it runs
	void Open(const ALGChapterDirector* InDirector, ULGLivingFire* InFire);
	bool IsOpen() const { return bOpen; }
	// the scene's second in this frame's picture, before anybody is posed
	void Step(double InT);
	bool HasBegun() const { return bOpen && T >= LGCore::Forge::Begins; }
	LGCore::Forge::FHands Hands() const { return LGCore::Forge::HandsAt(T); }
	// the scene is over, or skipped: at once, whoever notices it first. Left: how it left him; and whether what it left still cools
	void SceneOver() { if (bOpen) Finish(); }
	LGCore::Forge::EAfter Left() const { return After; }
	bool IsCooling() const { return CoolT >= 0.f; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	bool Build();
	void Hang();
	void Place();
	void Warm();
	void Finish();
	void Close();
	void Fists(double Tall, const FVector (&Grip)[2]);
	void Tell(UMaterialInstanceDynamic* M, const LGCore::Forge::FLook& L) const;
	FVector World(const LGCore::Forge::V3& P) const;
	FVector Way(const LGCore::Forge::V3& P) const;
	void Count();

	UPROPERTY(Transient) TObjectPtr<ALGCharacter> Arin;
	UPROPERTY(Transient) TObjectPtr<ULGTetherComponent> Tethers;
	UPROPERTY(Transient) TObjectPtr<ULGLivingFire> Fire;
	TWeakObjectPtr<const ALGChapterDirector> Director;
	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> ClipArin;
	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> ClipFather;
	// 0 his right, 1 his left (the sword has one, the drops are one mesh drawn many times, the veins lie on his body)
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Sword;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Half[2];
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Flow[2];
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Coil[2];
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Brand[2];
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Fist[2];
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Drops;
	UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> Veins;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Looks; // (in the order of Parts below, the veins last)
	TArray<UStaticMeshComponent*> Parts() const;
	LGCore::Forge::EAfter After = LGCore::Forge::EAfter::Burns;
	bool bOpen = false, bCounted[4] = { false, false, false, false };
	double T = 0.0, WasT = 0.0, LeftAt = 0.0;
	float WarmFor = 0.f, CoolT = -1.f;
};
