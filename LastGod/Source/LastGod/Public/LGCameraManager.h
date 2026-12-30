// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// THE LAST GOD: the camera manager and the player controller that uses it
#pragma once

#include "CoreMinimal.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "LGCameraManager.generated.h"

// the last word on the view. After every modifier, shake
// and view-target blend, the view the game draws is held to the play pitch band while it is Arin's, and no view (a
// scene's included) is ever rolled.
UCLASS()
class LASTGOD_API ALGCameraManager : public APlayerCameraManager
{
	GENERATED_BODY()

public:
	int32 GetFinalClamps() const { return FinalClamps; }
	// what the view was before this last word,
	// the largest roll and steepest pitch since the perf log last asked (any view, a scene's included), and taken back
	void TakeRaw(float& OutRollMax, float& OutPitchMin) { OutRollMax = RawRollMax; OutPitchMin = RawPitchMin; RawRollMax = 0.f; RawPitchMin = 999.f; }
	// the same for the frames a scene's camera made
	void TakeRawScene(float& OutRollMax, float& OutPitchMin, int32& OutFrames) { OutRollMax = SceneRollMax; OutPitchMin = ScenePitchMin; OutFrames = SceneFrames; SceneRollMax = 0.f; ScenePitchMin = 999.f; SceneFrames = 0; }

	// part 12 (LGIce::Tremor): a scene's own lens shakes once, 0 to 1
	void ShakeScene(float Weight) { SceneShake = FMath::Clamp(SceneShake + Weight, 0.f, 1.f); }

	// QA: fall deaths the lens has held at the edge for, and where it holds now (the fall tour)
	int32 FallHolds = 0;
	bool IsHoldingFall() const { return bFallHold; }
	FVector GetFallHoldAt() const { return FallHoldAt; }

	// the black of a return (ALGGameMode::HoldOnReturn) while it is still that one: a fade begun since has taken its place
	bool IsHeldBlack() const { return bEnableFading && !bAutoAnimateFade && FadeColor == FLinearColor::Black; }

protected:
	virtual void DoUpdateCamera(float DeltaTime) override;

private:
	int32 FinalClamps = 0;
	int32 GiantViews = 0;
	float SceneShake = 0.f, SceneShakeT = 0.f;
	float RawRollMax = 0.f, RawPitchMin = 999.f, SceneRollMax = 0.f, ScenePitchMin = 999.f;
	int32 SceneFrames = 0;
	float BossLook = 0.f;
	bool bBossNear = false;
	// (LGCore/LGCamSteady.h 17): where Arin stood last frame (a respawn's jump looks for a boss again at once)
	FVector BossLookAt = FVector::ZeroVector;
	bool bBossLookAt = false;
	// the lens held at the edge through a fall death (DoUpdateCamera)
	bool bFallHold = false;
	FVector FallHoldAt = FVector::ZeroVector;
	// lg.CamSteady: the last clamp's share of the way onto the line through his chest (LGCore::CamSteady::ClampHoldS);
	// the clamp count the camera probe last saw
	float ClampHold = 0.f;
	int32 ProbeClamps = 0, ProbeBandClamps = 0;
	// (LGCore/LGSceneLens.h, SK-13; lg.ClimbView): the view on a steep way up: its share, how far down it may look, the
	// last look at the ground ahead
	float ClimbMix = 0.f, ClimbFloor = -8.f, ClimbLook = 0.f, ClimbHold = 0.f;
	bool bClimb = false;
	int32 ClimbFrames = 0;
	bool ClimbAhead(const class ALGCharacter* Arin) const;
	bool HoldClimb(const class ALGCharacter* Arin, bool bMay, float DeltaTime, FMinimalViewInfo& POV);
};

UCLASS()
class LASTGOD_API ALGPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ALGPlayerController();
};
