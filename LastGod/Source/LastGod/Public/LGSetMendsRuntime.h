// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#pragma once

#include "CoreMinimal.h"
#include "LGCore/LGSetMends.h"
#include "Subsystems/WorldSubsystem.h"
#include "LGSetMendsRuntime.generated.h"

class AStaticMeshActor;

// puts a map's unfinished pieces right as it starts (Content/Data/SetMends.json; the rows and which piece each means:
// LGCore/LGSetMends.h). Everything is done once, before the first picture: a piece is moved before the engine has registered
// it, so it costs no more than one that was saved there, and stays as fixed as the map made it; small pieces of one kind that stop nothing share one instanced body. No tick, no light. A row whose
// piece is not there is left out and named in one line of the log. lg.SetMends 0: the map as it was saved (for comparing)
UCLASS()
class LASTGOD_API ULGSetMends : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldComponentsUpdated(UWorld& World) override;

	// what every new piece carries
	static FName Tag();

private:
	void Read(const FString& Map);
	AStaticMeshActor* Spawn(UWorld& World, const LGCore::SetMends::FRow& Row);
	void Lay(UWorld& World);
	void Dress(class UStaticMeshComponent* C, const LGCore::SetMends::FRow& Row);
	template <typename T> T* Asset(const std::string& Short);

	TMap<FString, FString> Paths;                              // short name -> path, meshes and materials
	UPROPERTY() TMap<FString, TObjectPtr<UObject>> Loaded;     // (each looked up once)
	UPROPERTY() TMap<FString, TObjectPtr<class UMaterialInstanceDynamic>> Painted;
	UPROPERTY() TArray<TObjectPtr<AStaticMeshActor>> Gone;
	std::vector<LGCore::SetMends::FRow> Adds;
	double Tolerance = 2.5;
	double Spent = 0.0, Loading = 0.0;
	int32 Set = 0, Missing = 0, Bodies = 0;
	bool bDone = false;
};
