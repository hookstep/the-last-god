// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// QA (-devPitScan=<dir>): every pit in the chapter, and Arin walked into each (LGPitScan.cpp). Not in Shipping.
#pragma once

#include "CoreMinimal.h"

class ALGCharacter;

#if !UE_BUILD_SHIPPING
struct FLGPitScan
{
	static bool IsOn();
	void Tick(ALGCharacter* A, float Dt);

private:
	struct FPit
	{
		TSet<int32> Cells;
		FVector Deep = FVector::ZeroVector, Rim = FVector::ZeroVector;
		float Depth = 0.f, Brim = 0.f, OutAt = -1.f;
		int32 Hops = 0, Outs = 0, CamInside = 0, Frames = 0;
		TArray<float> Luma;
		FVector Rgb = FVector(-1.f); // the ground round him (the screen's lower middle), mean 0..1, last reading
		// from the rim, the lens turned down at the deepest cell (what a player sees of the pit): the screen's middle
		float RimLuma = -1.f;
		FVector RimRgb = FVector(-1.f);
	};
	void Flood();
	void Finish(ALGCharacter* A);
	void Write(UWorld* W);
	bool InPitCells(const FPit& P, const FVector& Where) const;

	FString Dir, RimMap;
	TArray<float> Height;
	TArray<int32> Open; // the walk's frontier
	TArray<FPit> Pits;
	FVector Origin = FVector::ZeroVector;
	float T = 0.f, PitT = 0.f, BaseLuma = -1.f;
	FVector BaseRgb = FVector(-1.f);
	int32 Phase = 0, Next = 0, Pit = -1, HopsAt = 0, OutsAt = 0, Yards = 0;
	bool bDone = false;
};
#endif
