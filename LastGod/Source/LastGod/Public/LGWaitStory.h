// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// (LGCore::Flow, "a first play's wait is the beginning of the story"; lg.WaitStory): the loading card of a new player's
// first start. Where it was black for up to 25 s it is a picture of the village, slowly nearer, with the wind and the bell from
// the first second; when the wait is long enough for it the narrator says the first line of the raid's scene on it, with its
// words, and the scene behind it opens on the father. ALGHUD owns one and asks it while its loading gate stands.
#pragma once

#include "CoreMinimal.h"
#include "UObject/StrongObjectPtr.h"

class ALGHUD;
class UAudioComponent;
class UCanvas;
class UTexture2D;

struct FLGWaitStory
{
	// is this card the story's? Asked once: by the first picture of the gate, which the engine draws before the first tick
	// (the end of UEngine::LoadMap; every actor has begun play by then), or by that tick
	void Ask(ALGHUD* Hud) { if (!bAsked) Begin(Hud); }
	// every frame of the loading gate: its length, how long the gate may still stand, the programs still to build, whether files are still read, a menu page
	// over it. The story runs on a clock of its own (Flow::CardClock), the gate's limit and the ember bar on the gate's
	void Tick(ALGHUD* Hud, float RealDt, float GateLeft, uint32 Left, bool bReads, bool bPage);
	// every frame after it: the picture goes over into the scene's first one, and is gone
	void TickOver(ALGHUD* Hud, float GateClock, float Dt);

	bool IsOn() const { return bOn; }                       // this card is the story's (from the gate's first frame to the picture's last)
	bool IsUp() const { return bOn && Over < 0.f; }         // and the gate still stands
	bool Holds() const;                                     // the narrator is speaking on it
	bool Told() const { return LineAt >= 0.f; }             // he has: the scene opens on the father (LGCore::Flow::RaidOpens)
	// the picture over the whole screen, the ember bar and the game's name; Most: the programs there were to build
	void Draw(ALGHUD* Hud, UCanvas* Canvas, float GateClock, float GateCap, uint32 Most);
	// the whole screen in the HUD canvas's own places. The engine makes that canvas as small as the safe area and moves it in
	// (UCanvas::ApplySafeZoneTransform), so 0 to ClipX leaves out the strip beside a camera hole and the home bar: a loading
	// card that filled only that let the half-built world show there (the emulator's phone with a hole)
	static FBox2D WholeScreen(const UCanvas* Canvas);

#if !UE_BUILD_SHIPPING
	// QA (-devGateSlow=<programs>,<a second>): a phone that builds so many so fast; what it would still have to build now
	static uint32 SlowLeft(float GateClock);
#endif

private:
	void Begin(ALGHUD* Hud);
	void GateDown(ALGHUD* Hud, float GateClock);
	bool bAsked = false, bOn = false, bSpeaks = false;
	float Clock = -1.f;                       // the story's own (Flow::CardClock); -1 before its first frame
	float LineAt = -1.f, LineSeconds = 0.f;   // when the narrator began, and how long the card waits for him
	float VoiceLength = 0.f;
	uint32 LastLeft = 0;
	int32 Built = 0, Tolls = 0;
	float Bar = 0.f;
	float Over = -1.f, Shown = 1.f;           // seconds since the gate went down; the picture's strength then
	int32 SceneFrames = 0;                    // frames of the scene behind it
	TStrongObjectPtr<UTexture2D> Picture;
	TWeakObjectPtr<UAudioComponent> Wind;
	FString Tip;
};
