// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The look of Chapter I as data: Content/Data/Look.json is applied when the chapter starts (ALGGameMode::StartPlay,
// once Arin exists) and again with the console command `lg.Look`, so the grade, light, fog, sky, camera framing and
// render settings can be tuned without rebuilding the level or the code. Every key is a UPROPERTY name, set by
// reflection:
//   "PostProcess": FPostProcessSettings fields of the level's unbound PostProcessVolume (bOverride_ set for you)
//   "Sun", "SkyLight", "Fog", "Atmosphere", "Clouds": the components of the level's DirectionalLight, SkyLight,
//       ExponentialHeightFog, SkyAtmosphere and VolumetricCloud ("Rotation": [pitch, yaw, roll] turns the actor)
//   "Camera": ULGCameraRig on Arin;  "CVars": console variables (set by code, so scalability cannot undo them)
// Values: numbers, booleans, enum names as strings, and arrays for colours/vectors/rotators.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "LGLookSubsystem.generated.h"

UCLASS()
class LASTGOD_API ULGLookSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	// Read Look.json (or Path) and apply it; returns the number of values set.
	int32 Apply(const FString& Path = FString());
	// the level's light as one number for Arin's self-lit skin, from the look applied last (1 = the Village's
	// day by its look file). A chapter's own look is applied before Arin begins play, so he reads it here when he does
	float GetArinLevelLight() const { return ArinLevelLight; }

	// (the weakest phones: r.SkyLight.RealTimeReflectionCapture 0, the sky light captured once): takes it again when a dome
	// of sky has only now come into the picture. ALGHUD calls it every frame, also while the loading screen holds the world; it
	// looks once a second, and returns at once on every other phone. bNow (the loading screen lifts): look and capture now,
	// with the far cliffs that have come in meanwhile, so that the light does not change in play
	void TickSkyOnce(bool bNow = false);

private:
	// which domes of sky are drawn now (0: none), whether any that should be is not yet, and the capture's threshold for them
	uint32 LookAtDomes(const class USkyLightComponent* Sky, bool& bAllDrawn, float& Near) const;
	void CaptureSkyOnce(class USkyLightComponent* Sky, bool bEvenWithout);

	float ArinLevelLight = 1.f;
	TWeakObjectPtr<class USkyLightComponent> SkyOf;
	uint32 SkyDrawn = 0;       // the domes the light was last taken from
	bool bSkyOwed = false;     // it was asked for while a dome was still missing
	double SkyLookAt = 0.0;
	int32 SkyLooks = 0;        // frames to look in at once after a capture: a dome given another material is made anew
};
