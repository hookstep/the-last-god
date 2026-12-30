// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// QA (-devArmQA=<dir>): Arin's arm proportions at idle, jog and sprint (LGArmQA.cpp)
#pragma once

#include "CoreMinimal.h"

class ALGCharacter;
class ACameraActor;

struct FLGArmQA
{
	static bool IsOn();
	void Tick(ALGCharacter* A, float Dt);

private:
	FString Dir, Lines;
	TSet<FString> Shot;
	ACameraActor* Cam = nullptr;
	float T = 0.f, Heading = 0.f;
	bool bDone = false;
	FVector Start = FVector::ZeroVector;
	int32 LastGait = -1;
};
