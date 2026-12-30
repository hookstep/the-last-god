// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// an empty stand-in for Play Games v1's com.google.android.gms.games.Games. UE 5.8's GameActivity.java.template still
// has "import com.google.android.gms.games.Games;" (an unused import), and play-services-games-v2 21.0.0 and later no
// longer ship that class, so the game's Play Games 22.1.0 (LastGod_UPL.xml) fails the Java compile without it. Nothing
// calls it; LastGod_UPL.xml copies it into the Gradle project (prebuildCopies).
package com.google.android.gms.games;

public final class Games
{
	private Games() {}
}
