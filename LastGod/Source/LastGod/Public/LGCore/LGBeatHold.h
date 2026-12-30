// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// what stands between the end of a beat and a next beat that opens on a scene. ALGChapterDirector starts a beat's scene
// in the frame the beat before it ends, and a scene starting drops the lines still waiting. So that nothing is cut off,
// the next beat waits:
//   Holds      whether it waits: only one that opens on a scene, and only while there is something to see or hear out
//   Over       whether the wait is done: the scene and the lines over, the boss down. Never while Arin is falling or dead (the
//              respawn puts him on his feet first, MarkBeat); never longer than LongestS of play, whatever a sound does
//   MarkBeat   a defeat in the wait: the beat was already done, so it is not played again; whose mark Arin stands up on
//   SavesNext  a boss beaten is saved as beaten when his fall begins: the game closed over his last word opens at the scene
//              after him, not at his fight
// Engine-free: Tests/LGBeatHoldTests.cpp plays it frame by frame at 30 and 60 pictures a second.
#pragma once

namespace LGCore::BeatHold
{
	// a boss's death clip is down by here (LGCore::FoeFinish: he settles at 3 s at the latest, BossLatest less BossHold)
	constexpr float BossFallS = 3.f;
	// the longest wait, in seconds of play: the longest talk of the data (Part XI's "down", 12.6 s with the lines before it,
	// by reading time) and as much again. A take that never ends, or a sound the phone never finishes, holds the story no longer than this
	constexpr float LongestS = 26.f;

	inline bool Holds(bool bNextOpensOnScene, bool bSceneOn, bool bLineSaid, bool bBossDown)
	{
		return bNextOpensOnScene && (bSceneOn || bLineSaid || bBossDown);
	}

	// WaitedS: seconds of play waited, no scene running (the caller adds none while one runs). bLinesLeft: a line is being said
	// or waits (or Arin is still in his finisher)
	inline bool Over(float WaitedS, bool bSceneOn, bool bLinesLeft, bool bBossDown, bool bArinDown)
	{
		if (bSceneOn || bArinDown) return false;
		if (WaitedS >= LongestS) return true;
		return !bLinesLeft && (!bBossDown || WaitedS >= BossFallS);
	}

	// the beat whose checkpoint mark he stands up on in the wait: the waiting beat's own, else the last one reached (no retry
	// starts: the waiting beat does, once he stands)
	inline int MarkBeat(int NextBeat, bool bNextHasCheckpoint, int CheckpointBeat) { return bNextHasCheckpoint ? NextBeat : CheckpointBeat; }

	// (a next beat with a checkpoint of its own writes it as it starts)
	inline bool SavesNext(bool bBossDown, bool bNextOpensOnScene, bool bNextHasCheckpoint)
	{
		return bBossDown && bNextOpensOnScene && !bNextHasCheckpoint;
	}

	// ---- a scene person's second clip ("moveAnim": Veyr stands and talks, then walks away; "restAnim": and stands again) ----
	// (scene seconds) A person who sets off After s into the scene and is Seconds on the way (0: the scene's own 60%)
	// plays the clip from After on; with a rest clip, that one from the moment the way is done
	struct FClipTimes { float Move = 0.f, Rest = 0.f; };
	inline FClipTimes ClipTimes(float AfterS, float MoveS, float SceneS)
	{
		FClipTimes T;
		T.Move = AfterS > 0.f ? AfterS : 0.f;
		T.Rest = T.Move + (MoveS > 0.f ? MoveS : SceneS * 0.6f);
		return T;
	}
	inline bool ClipDue(float AtS, float SceneTime) { return SceneTime >= AtS; }

	// ---- a press that breaks things ("until": {"interact", "work", "breaks": [x, z, x, z, ...]}) ----
	// the heavy blow's clip starts so that it lands as the work is done (it takes SwingLandsS, Moveset.csv H1); then the things
	// go down one after the other, BreakEveryS apart
	constexpr float SwingLandsS = 0.42f, BreakEveryS = 0.35f;
	inline bool SwingStarts(float WorkLeftBefore, float WorkLeftNow) { return WorkLeftBefore > SwingLandsS && WorkLeftNow <= SwingLandsS; }
	inline int BreaksDone(float SinceS, int Num) { const int N = SinceS < 0.f ? 0 : 1 + static_cast<int>(SinceS / BreakEveryS); return N < Num ? N : Num; }
}
