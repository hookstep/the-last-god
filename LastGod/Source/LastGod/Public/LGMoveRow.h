// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// One row of Content/Data/Moveset.csv. Field names match the CSV header exactly (bools too, without UE's b prefix, so
// the DataTable CSV importer never has to guess). ULGComboComponent turns a row into an LGCore::MoveSpec through
// LGCore::MoveSpecFromFields, the same parser that the tests use
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "LGMoveRow.generated.h"

USTRUCT(BlueprintType)
struct LASTGOD_API FLGMoveRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") FString DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") FString Input;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") FString StringName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") FString Weapon;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") FString Unlock;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") bool Air = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") bool Legacy = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double Startup = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double Active = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double Recovery = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double Total = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double ChainOpen = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double ChainAt = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double FlyStart = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double FlyEnd = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") FString NextL;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") FString NextH;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") FString HoldL;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") FString HoldH;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double CancelDodge = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double CancelJump = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double CancelBlock = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double Damage = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") FString Stagger;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double Push = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double Launch = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double Lift = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double HitStop = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double Width = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double Cost = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double Drain = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double MoveSpeed = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double Range = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double Lunge = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double Hop = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double Plunge = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") bool Loop = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") bool Follow = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") bool Crack = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") FString Hook;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") bool FuryTrail = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double SpinTurns = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double SpinRate = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double SpinFrom = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double SpinTo = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") FString SpinCurve;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double NudgeSide = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double NudgeUp = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double NudgeIn = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double HeadCount = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") FString H0Hand;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") FString H0Kind;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double H0From = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double H0To = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double H0Inner = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double H0Reach = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double H0Y0 = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double H0Y1 = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double H0Side = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double H0Pivot = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double H0Angle = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double H0Phase = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double H0FlyStart = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double H0FlyEnd = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double H0ActiveStart = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double H0ActiveEnd = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") FString H1Hand;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") FString H1Kind;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double H1From = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double H1To = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double H1Inner = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double H1Reach = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double H1Y0 = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double H1Y1 = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double H1Side = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double H1Pivot = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double H1Angle = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double H1Phase = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double H1FlyStart = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double H1FlyEnd = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double H1ActiveStart = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double H1ActiveEnd = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double AreaAt = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double AreaForward = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double AreaRadius = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double AreaDamage = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") FString AreaStagger;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") double AreaPush = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") FString ContactTimes;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") FString ContactDamage;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") FString Vfx;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") FString Cam;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") FString Line;
};
