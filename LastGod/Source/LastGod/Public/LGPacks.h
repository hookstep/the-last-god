// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Play asset packs at run time (Android): ch2 fast-follow (merged Chapter Two), ch3 on-demand (merged
// Chapter Three, asked for once the player reaches Chapter Two), ch2_hd / ch3_hd / lgtier on-demand on capable phones. Rules: LGCore/LGTier.h; packaging: LastGod_UPL.xml.
// At start-up: mounts the packs already on the phone (the HD tier over the base container on a capable phone, then the
// chapter packs), applies the HD texture caps, and asks Play in the background for the chapter packs (and on a capable
// phone the HD tier) still missing, about once a second. Before a chapter map opens, ULGSaveSubsystem::OpenChapter asks
// PrepareMap: false means its pack is still downloading, and the line says how far (or that it needs a connection).
#pragma once

#include "CoreMinimal.h"

namespace LGPacks
{
	void Startup();
	bool HDOn();       // the high texture tier is mounted
	bool HDWanted();   // this phone qualifies for it (6 GB+ and a High/Epic profile, or Saved/TierHD.on)
	// true = open the map now (its chunk is in the OBB or its pack is mounted); false = wait, OutLine for the player
	bool PrepareMap(const FString& MapPath, FString& OutLine);
	// the background download's line for the title screen ("" = nothing to say)
	FString TitleLine();
	// why the map's chapter cannot open (int of LGCore::Tier::EBlock: 0 = still coming), its name ("Chapter Three"),
	// and Retry on the gate (the next poll asks Play again)
	int32 BlockOf(const FString& MapPath);
	FString LabelOf(const FString& MapPath);
	void RetryMap(const FString& MapPath);
	// the HD tier: this phone qualifies whatever the Settings say; the Settings row (Saved/HDTextures.off when Off; it
	// stops the download now and applies at the next start); the pack's size once Play has said it (0 = not yet)
	bool HDCapable();
	bool HDUserOn();
	void SetHDUserOn(bool bOn);
	int64 HDBytesTotal();
	// the furthest part the save has reached (1..10): Chapter Three's pack is asked for from part IV on (Tier::ShouldFetch)
	void NoteReached(int32 ReachedPart);
	// for the bot JSON: "ch3:mounted ch4:downloading ..." and how many chapter packs are mounted
	FString Summary(int32& OutMountedChapters);
}
