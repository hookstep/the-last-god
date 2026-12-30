// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// (art round): the readable parts of a boss fight, engine-free (ALGEnemy, ALGChapterDirector and the camera
// rig read them; Tests/LGBossStageTests.cpp checks them):
//   Freeze   Mardun hooked by his own shackle is frozen 6.5 s. He no longer stands still: he strains against the ice in
//            pulses that grow stronger (each pulse a jerk of the body, cracking ice and steam), a countdown shows the
//            seconds left, and the last 1.5 s warn that he is breaking free
//   Frame    a giant's fight keeps him large: the lens is held close enough that his body fills a share of the frame
//            height, never so close that he crops; Arin's own distance rules still win when they ask for closer
//   Drowned  after Mardun goes down the arena does not sit empty: a short beat (his body sinks to the chest in his own
//            ice, the objective names what comes next) and then the scene where he speaks from the ice
#pragma once

namespace LGCore
{
namespace BossStage
{
	// ---- Mardun's freeze
	constexpr float FreezeSeconds = 6.5f;
	constexpr float FreezeWarnSeconds = 1.5f;
	constexpr int NumPulses = 6;
	// seconds into the freeze at which he strains against the ice (closer together toward the end)
	float PulseAt(int Index);
	// the pulse crossed between two moments of the freeze (Before < At <= Now), or -1
	int PulseCrossed(float Before, float Now);
	// 0..1, how hard a pulse strains (the first is a shiver, the last nearly tears him out)
	float PulseStrength(int Index);
	// the struggle clip a pulse plays: the hit reactions in turn, left, right, front
	const char* PulseClip(int Index);
	// the body's shake (cm) at a moment of the freeze: a low tremor rising, a burst after each pulse
	float ShakeCm(float Elapsed);
	struct FreezeCue
	{
		float Remaining = 0.f;   // seconds
		float Fraction = 0.f;    // 1 at the start, 0 when he breaks free
		int Seconds = 0;         // the whole seconds shown (rounded up), 0 once free
		bool bWarn = false;      // the last FreezeWarnSeconds
	};
	FreezeCue Cue(float Elapsed);
	// the line the countdown shows for a moment of the freeze ("Frozen 5 s: strike now" .. "Breaking free!")
	const char* CueLine(float Elapsed);
	// whether the countdown line changed between two moments (a new whole second, or the warning starting)
	bool CueChanged(float Before, float Now);

	// ---- boss framing (all in cm and degrees)
	// the arm length (camera to Arin) that keeps a boss of BodyCm height at DistCm from Arin filling Fill of the frame
	// height with a vertical field of view of VFovDeg; clamped to [MinArm, MaxArm]
	float FrameArm(float BodyCm, float DistCm, float VFovDeg, float Fill, float MinArm, float MaxArm);
	// the share of the frame height a body of BodyCm fills seen from ViewDistCm away (0 if behind the lens)
	float FrameFill(float BodyCm, float ViewDistCm, float VFovDeg);
	constexpr float MardunFill = 0.55f;      // his body fills about half the frame height in the fight
	constexpr float MardunMinArm = 380.f;    // never inside his reach (the lens would cut through him)
	constexpr float MardunMaxArm = 760.f;    // (backed off to ~950 under him: "small and far")

	// ---- Mardun's face (the morph targets LGFaceMorphs wrote into SKM_Mardun: BrowDown, JawOpen, Snarl)
	struct FaceWeights { float BrowDown = 0.f, JawOpen = 0.f, Snarl = 0.f; };
	// his resting scowl; a roar building through a slam or wave wind-up (WindupFrac 0..1); the link glowing (a gasp);
	// frozen: a snarl that bursts with each strain (FreezeElapsed < 0 when not frozen)
	FaceWeights MardunFace(bool bWinding, float WindupFrac, bool bExposed, float FreezeElapsed);

	// ---- after he drowns
	constexpr float DrownedBeatSeconds = 2.2f;   // the sinking beat before his scene starts
	constexpr float DrownedSinkCm = 140.f;       // his body sinks to the chest in the ice, never out of sight
	// the body's depth in the ice t seconds after the beat starts (eases in, holds at DrownedSinkCm)
	float DrownedSink(float T);

	// ---- a staged boss's retry (on the iPhone 16: every fall in the Raincaller Captain's second or
	// third stage sent the fight back to his first at full health; nine falls made ten minutes of the same exchange)
	// A fight in stages is the checkpoint's beat and the beats after it whose end is a share of the boss's health
	// ("until": {"foeHealth": f}), closed by a kill. Thresholds: those shares in order. Completed: how many of the stage
	// beats were finished before the fall (the index of the beat he fell in, from the checkpoint's). The boss comes back
	// at the share his last finished stage ended on, so the retry plays from the stage he reached; 1 when he fell in the
	// first stage or outside the chain.
	float RetryHealth(const float* Thresholds, int Count, int Completed);
	// ---- the Raincaller Captain's last lantern (his last stage asked the player to "close in, then PULL" a lantern
	// that had broken in the first and was never lit again, so it ended in a long trade of blows). At LastLanternAt of
	// his health the lantern is lit once more; broken (PULL or a heavy blow) it drops him for LastLanternStagger
	// seconds with at most LastLanternLeft of his health, and the next blows end him.
	constexpr float LastLanternAt = 0.3f, LastLanternStagger = 2.f, LastLanternLeft = 0.08f;   // (2 s, not 3: the Captain kept too little pressure, 17 attacks a minute on 2 of 4 runs)
	// his share of health after the last lantern breaks
	inline float AfterLastLantern(float Share) { return Share < LastLanternLeft ? Share : LastLanternLeft; }
	// a fight's headline foe that is not a boss (the Raincaller Captain) lands its blows at this share
	constexpr float HeadlineBlow = 0.65f;
}
}
