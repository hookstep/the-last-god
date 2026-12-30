// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The sandbox: a grey floor, the hero and a few foes, and nothing of the story. It places people and shows what the rules
// are doing. Every rule comes from the game's own files: the combos from LGComboCore, the jump from LGAirCore, the turns
// and the timing of the foes from LGTokenCore and LGFoeBrain, the hammer from LGHammer, the numbers from Content/Data.
// No rule is written here. If you find yourself writing one, it belongs in LGCore, where the tests can reach it.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "LGTypes.h"
#include "LGSandboxGameMode.generated.h"

class ALGCharacter;
class ALGEnemy;
class APlayerStart;
class IConsoleObject;
class UMaterialInstanceDynamic;

struct FSandboxFoe
{
	ELGFoeKind Kind = ELGFoeKind::Raider;
	float Health = 75.f, DistanceM = 8.f, AngleDeg = 0.f;
};

UCLASS()
class ALGSandboxGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ALGSandboxGameMode();

	virtual void InitGame(const FString& MapName, const FString& Options, FString& Error) override;
	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float Dt) override;

	// Reads Moveset.csv, Tuning.csv, Roots.csv and Sandbox.json again and starts the round again. Also the console command
	// lg.Sandbox.Reload. It runs by itself when one of the files is saved.
	void Reload(const FString& Why);
	void StartRound();

	ALGCharacter* Hero() const;
	const TArray<TObjectPtr<ALGEnemy>>& Foes() const { return Spawned; }
	int32 Round() const { return RoundN; }
	const FString& DataLine() const { return Data; }
	bool DataIsBad() const { return bBadData; }

private:
	void BuildArena();
	void Block(const TCHAR* Shape, const FVector& AtM, const FVector& SizeM, const FRotator& Turn, const FLinearColor& Colour, bool bSolid = true);
	void ReadSandboxFile();
	bool FilesChanged();
	void SpawnHero();
	void SpawnFoes();
	void TickCheck(float Dt);

	UPROPERTY(Transient) TObjectPtr<APlayerStart> Start;
	UPROPERTY(Transient) TArray<TObjectPtr<ALGEnemy>> Spawned;
	TArray<FSandboxFoe> Wanted;
	TArray<FDateTime> Stamps;
	float HeroHealth = 100.f;
	bool bFire = true, bHammer = true, bBadData = false;
	FString Data, FileError;
	int32 RoundN = 0;
	float NextRound = -1.f, LookAgain = 0.5f;
	IConsoleObject* Command = nullptr;

	// -SandboxCheck: plays by itself for half a minute, writes what it saw to the log, and closes with 0 or 1
	bool bCheck = false;
	float CheckT = 0.f, HighestM = 0.f;
	int32 CheckStep = 0, HeroHits = 0, FoeHits = 0;
	float LastHero = -1.f, LastFoes = -1.f;
	bool bStood = false, bHammerSeen = false, bBooked = false, bReloaded = false;
	FVector WalkFrom = FVector::ZeroVector;
	float WalkedM = 0.f;
	TSet<FString> MovesSeen, AirMovesSeen, StatesSeen;
	FString Pictures; // -SandboxPictures=<folder>: saves a picture every four seconds (-SandboxPictureEvery=<seconds>)
	int32 PictureN = 0;
	float PictureT = 0.f, PictureEvery = 4.f;
};

UCLASS()
class ALGSandboxHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	void Line(const FString& Text, const FLinearColor& Colour = FLinearColor::White);
	float X = 0.f, Y = 0.f, Size = 1.f;
};
