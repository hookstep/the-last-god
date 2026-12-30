// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Release round 2 QA (-devQA=<dir> -devQAMode=bounds|deaths|scenes):
//   bounds  Arin runs, sprints, jumps, Ember Steps and glides outward from points along the map's way in eight
//           directions; each run logs how far he got, whether he fell, and how far outside the play area he ended
//           (ALGPlayBounds); "QABounds escapes N" at the end
//   deaths  every foe kind and body (the three raider bodies, the hunter, the mannequin kinds, the three bosses) is
//           killed by a plain blow, a launcher and a knockdown; the highest bone above the ground is measured before
//           and 0.6 / 2 / 4.5 s after (a standing corpse stays near its standing height), frames at those times.
//           Round 4 adds the kills a fight makes: on a knocked-down foe (a lash, a heavy, a launcher), partway up, in
//           the air, in a grab (thrown, slammed), inside a hit-stop and as a scene starts; each is watched for 10 s
//           and fails if the body ever rose again after going down (ALGEnemy's corpse watch) or never went down.
//           -devQADeathsOnly=<text> keeps the cases whose label holds it
//   look    the Drowned, the Wickeye and Mardun on the map (Chapter II's Glasswater: his arena): each at
//           fight distance through the game camera and close up, Mardun frozen by his shackle mid-struggle, and the arena
//           from above; PNGs <dir>/look-*.png
//   scenes  each of the map's cutscenes is played; every visible body's head is sampled every frame (frame-to-frame
//           shake and slow sway, while its root stays put), with a burst of frames 3 s in
// It writes <dir>/qa-<mode>.txt and quits.
#pragma once

#include "CoreMinimal.h"

class ALGGameMode;
class ALGEnemy;
class USkeletalMeshComponent;

class FLGQABot
{
public:
	FLGQABot(ALGGameMode* InMode, const FString& InDir, const FString& InWhat);
	bool Tick(float Dt);

private:
	bool TickBounds(float Dt);
	bool TickDeaths(float Dt);
	bool TickScenes(float Dt);
	bool TickLook(float Dt);
	int32 LookStep = -1;
	float LookT = 0.f;
	TWeakObjectPtr<class ALGEnemy> LookFoe;
	TWeakObjectPtr<class ACameraActor> LookCam;
	int32 PerfN = 0;
	double PerfDraws = 0.0, PerfPrims = 0.0, PerfMs = 0.0, PerfCharDraws = 0.0, PerfCharTris = 0.0;
	void Shot(const FString& Name);
	void Line(const FString& S);
	void Finish();
	static float TopAboveGround(const USkeletalMeshComponent* Mesh, const UWorld* World);

	TWeakObjectPtr<ALGGameMode> Mode;
	FString Dir, What;
	TArray<FString> Lines;
	float T = 0.f, Warm = 3.f, WarmCap = 0.f;
	int32 Index = -1;

	// bounds
	TArray<FVector2D> Anchors;
	FVector Start = FVector::ZeroVector;
	float MaxDist = 0.f, MinZ = 0.f;
	bool bFell = false;
	int32 Escapes = 0, Falls = 0, Runs = 0, Pulled = 0;

	// deaths (how the body is when the blow lands: standing, knocked down, partway up, airborne, held, frozen
	// in a hit-stop, or as a scene starts; the corpse watch in ALGEnemy says whether it rose again)
	// (GetupAt kills P s into the get-up; Reel lands a blow 0.08 s before the kill (the body is still reeling from
	// it); DownHaul is a downed foe hooked and hauled 0.1 s before (Brand Lance's haul); a Move case kills with that move
	// through the real hit path (ULGComboComponent::QAStrike), its Reel blow being the move's own first contact)
	enum class ESetup : uint8 { None, Down, Getup, Air, HeldThrow, HeldDrop, HitStop, Cutscene, DownHitStop, GetupAt, Reel, DownHaul };
	struct FCase { int32 Kind; int32 Stagger; FString Label; ESetup Setup = ESetup::None; float Side = 0.f; float P = 0.f; FString Move; float KillAt = 1.4f; float Watch = 10.6f; };
	TArray<FCase> Cases;
	TWeakObjectPtr<ALGEnemy> Victim;
	float Stand = 0.f, StandSpawn = 0.f, AtPre = 0.f, At03 = 0.f, At06 = 0.f, At12 = 0.f, At2 = 0.f, At45 = 0.f, At10 = 0.f;
	int32 Standing = 0, Rose = 0, Forced = 0, Toppled = 0, NotKilled = 0, RoseFromKill = 0, Straightened = 0;
	// the highest the body's top went in the 1.5 s after the kill (a rise from the pose it was killed in)
	float PeakAfter = 0.f;

	// scenes
	TArray<FString> Scenes;
	struct FTrack { FString Name; TArray<FVector> Head, Root; TSet<FString> Clips; };
	TMap<TWeakObjectPtr<USkeletalMeshComponent>, FTrack> Tracks;
	int32 Bursts = 0;
};
