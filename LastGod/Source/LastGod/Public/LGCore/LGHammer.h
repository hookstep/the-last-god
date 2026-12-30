// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the Warden's hammer. Engine-free so Tests/LGHammerTests.cpp checks it; ALGEnemy (the
// finisher, LGHammerRuntime.cpp) and ALGCharacter (the weapon) play it.
//   The finisher  v2, a fight beat rather than a menu. Veyr in his third phase cannot fall under a tenth of his health by
//                 blows; there, with Arin within 7 m, his next overhead slam is CAUGHT (a beat, time falling to a third)
//                 and four prompts follow, each tied to what the bodies do:
//                   RESIST (tap fast: hold the hammer's weight off), TWIST (swipe: turn the haft in his grip), RIP (hold:
//                   tear it away), then Arin SPINS with it (no prompt) and STRIKE (one tap: the killing blow).
//                 Time runs at a third while a prompt is up; each passed step is a short hit-stop, the kill a long one.
//                 A miss costs 6% of Arin's health, Veyr shoves him back and the finisher arms again 2.5 s later from
//                 its first beat (never a fight restart). Each miss widens the windows by a quarter (two at most); after
//                 four misses the sequence is the STRIKE alone. Every state ends by time, so it can never stop for good.
//                 A bot's run passes each prompt by itself (Auto).
//   The hammer    Arin keeps it: a heavy, slow weapon beside the chains. Three blows in a string (the third breaks a
//                 guard and staggers armour), and HEAVY held 0.6 s and let go: the overhead slam, a shockwave ring that
//                 topples everything within 3.5 m. The save keeps it; Weapons.json names its skins (one for now).
//   The shell     Rimeshells wear a shell of ice-stone: blades and fire glance off it (sparks, no damage); hammer blows
//                 crack it (three blows, two with a slam or the third of the string), then any weapon finishes them.
#pragma once

#include "LGCoreTypes.h"
#include <string>
#include <vector>

namespace LGCore
{
namespace Hammer
{
	// ---------------- the finisher ----------------
	enum class EPrompt { Mash, Swipe, Hold, Tap };
	enum class EPhase { Idle, Catch, Beat, Prompt, Spin, Won, Shoved, Cooldown, Done, Pound };
	enum class EEvent { None, Started, Caught, PromptShown, Mashed, StepPassed, Spun, Won, Failed, Rearmed, Finished, BlowSwung, BlowLanded };

	constexpr float TriggerFraction = 0.10f; // his health share the blows stop at (phase 3)
	constexpr float ArmRangeM = 7.f;
	constexpr float CatchSeconds = 1.0f;     // his overhead slam comes down; Arin catches the haft at CatchAt
	constexpr float CatchAt = 0.55f;
	constexpr float BeatSeconds = 0.45f;     // between prompts: the move that answers the last one plays
	constexpr float SpinSeconds = 0.9f;      // RIP passed: Arin spins with the hammer, then STRIKE
	// the windows (seconds of game time, which runs at PromptTimeScale under a prompt: the finisher ticks on real time)
	constexpr float MashWindow = 2.4f, SwipeWindow = 2.0f, HoldWindow = 2.0f, TapWindow = 1.6f, StrikeAloneWindow = 3.f;
	constexpr int MashNeed = 6;              // presses to hold the weight off
	constexpr float HoldNeed = 0.8f;         // seconds held to rip it away
	constexpr float WidenPerMiss = 0.25f;
	constexpr int WidenMaxMisses = 2;
	constexpr int StrikeAloneAfterFails = 4; // the assist: after four misses the sequence is the STRIKE alone
	constexpr float WonSeconds = 1.8f;       // the killing blow and his fall, then Done
	constexpr float KillAt = 0.35f;          // seconds into Won: the blow lands
	constexpr float ShoveSeconds = 0.9f, RearmSeconds = 2.5f;
	constexpr float ShoveHealthShare = 0.06f; // of Arin's health, per miss
	// what the shove takes. Never his last health, because the shove has no death of its own (no fall, no "YOU FELL"
	// page, no respawn)
	constexpr float ShoveLeaves = 1.f;
	inline float ShoveDamage(float Health, float MaxHealth)
	{
		const float Want = MaxHealth * ShoveHealthShare, Room = Health - ShoveLeaves;
		return Room <= 0.f ? 0.f : (Want < Room ? Want : Room);
	}
	constexpr float MissHealShare = 0.03f;    // of Veyr's health, back to him per miss: a miss costs a few more blows
	constexpr float PromptTimeScale = 0.35f, SpinTimeScale = 0.6f;
	constexpr float StepHitStop = 0.14f, CatchHitStop = 0.12f, KillHitStop = 0.3f;
	constexpr float AutoPassAfter = 0.5f;
	// v3: a
	// paired clip for each body in every beat. The beats run on scene time (the clips' clock: slow motion and the hit-stop
	// hold them with the bodies), the windows on real time. While a prompt waits both bodies play a strain loop; slow
	// motion only as 0.3 s accents at 0.6 (the catch, the twist's snap, the swap, the kill); hit-stop only on the catch,
	// the rip and the kill
	constexpr float V3CatchSeconds = 1.6f, V3CatchAt = 0.55f;   // his slam falls, the haft caught at 0.5, Arin's knees give
	constexpr float V3RiseSeconds = 0.4f;                      // RESIST passed: Arin drives the haft up
	constexpr float V3TwistSeconds = 1.0f, V3SnapAt = 0.35f;    // TWIST: the wrench, his left hand torn off at 0.3
	constexpr float V3RipSeconds = 1.6f, V3SwapAt = 0.3f;      // RIP: the yank; the hammer is Arin's at 0.3; Veyr stumbles back
	// STRIKE is asked INSIDE the rip, while Veyr is still stumbling back: the window is the rest of that clip, real time,
	// nothing waits for the thumb. Not tapped by the time he has his feet again: a miss, he comes back at Arin.
	constexpr float V3TapAt = 0.4f, V3TapWindow = V3RipSeconds - V3TapAt;
	// (the clips run 3 s; the scene lets go at 2.6, as Arin straightens: the last 0.4 s held two still bodies)
	constexpr float V3WonSeconds = 2.6f, V3WonClipSeconds = 3.0f, V3KillAt = 0.7f, V3LandAt = 1.85f; // (V3LandAt: his back meets the ground in the thrown clip)
	// the killing blow. From take-off (0.16) to the blow (0.7) the strike's clip holds his body in one plunging pose,
	// so that part must be short. Both bodies stand where the scene's clock is (TickFinisherV3), and that clock gathers
	// at its own pace to V3KillGather, runs up to V3KillPaceTop as
	// the hammer comes round, and falls back to 1 on the blow. T stays the clips' own second: every time above holds.
	// (0.25 s in the air at 1.3, 30 pictures a second and more. ALGEnemy::Tick takes no more than 0.05 s of his clock a
	// picture, so under 26 pictures a second the leap is slower like the rest of the fight: 0.3 s at 20)
	constexpr float V3KillGather = 0.1f, V3KillRunUp = 0.35f, V3KillPaceTop = 1.9f;
	inline float V3KillPace(float T)
	{
		if (T < V3KillGather || T >= V3KillAt) return 1.f;
		const float Up = (T - V3KillGather) / V3KillRunUp;
		return 1.f + (V3KillPaceTop - 1.f) * (Up < 1.f ? Up : 1.f);
	}
	// inside the rip's lift the hammer comes down to what a man can swing (ALGCharacter::SettleHammerGrip), and no further
	constexpr float V3ShrinkAt = 0.55f, V3ShrinkSeconds = 0.4f;     // the spin, the blow at 0.65, Veyr thrown and down
	// he beats the giant with the giant's hammer. It is V3FightSize times his own weapon's (0.49 of the mesh, 1.7 m) to
	// the end of the scene, and
	// the rest goes in V3ShoulderSeconds while he lays it on his shoulder (FightSizeEases). He holds it nearer the head by
	// that much (V3FightGrip of his own hold's 38 cm), so its head meets Veyr where the clips were keyed for: the longer
	// rest stands out behind his fists, 44 cm where it was 11. W: 1 the fight's size, 0 his own.
	// What it costs, measured on the keyed poses: the overhead blow's spike ends 28 to 32 cm under his ground line (15 to 18
	// at his own size), and for a few pictures of a swing up to 17 cm of the rest are inside his chest (3 before). Less of
	// both: 1.3 with 0.82, or 1.2 with 0.88 (the two turned together keep the head where it lands)
	constexpr float V3FightSize = 1.4f, V3FightGrip = 0.76f, V3ShoulderSeconds = 0.3f;
	inline float FightSize(float W) { return 1.f + (V3FightSize - 1.f) * W * W * (3.f - 2.f * W); }
	inline float FightGrip(float W) { return 1.f - (1.f - V3FightGrip) * W * W * (3.f - 2.f * W); }
	// whether it comes down now: never in the scene (bScene), nor in his fist (Slot 1): only on its way to his shoulder or his
	// back. If he swings it at once after the kill it stays the giant's until that string is over (the title card hides
	// nothing: two lines on a strip, the rest of the picture open)
	inline bool FightSizeEases(bool bScene, int Slot) { return !bScene && Slot != 1; }
	// (no slow motion and no hit-stop anywhere in v3: the scene runs live from the catch to his fall. On a phone a stop
	// reads as a game that hangs)

	// the beatdown. With the hammer his, Arin pounds Veyr with it
	// before the killing blow: five blows and the kill (six), or one and the kill (two) when the sequence is the STRIKE
	// alone. The tap that answers STRIKE swings the first; each later blow is asked for by a tap (POUND), and a blow nobody
	// asked for in PoundWindow still falls, weaker: the beatdown never waits for good and never fails. Each blow is one of
	// the hammer's own (HM1, HM2, HM3: its length and the moment it lands), takes a share of what health he has left and
	// never his last: he dies by the killing blow alone. (v3 only: v2 has no bodies to play it)
	// 1.0.48: a tap while a blow is in the air asks for the next (one at most: a
	// mash never stacks a string past the thumb), and an asked blow starts PoundChainAfter after this one lands, cutting
	// its recovery short instead of playing the clip out and standing ready. The last blow before the kill still plays to
	// its end. Nobody asking, the next blow falls by itself PoundWindow after the swing ends (it waited 1.2 s), so an idle
	// thumb sees blows too. Five blows, not three: HM1, HM2, HM1, HM2, then HM3, the overhead blow on his helm (PoundOrder)
	constexpr int PoundBlowsFull = 5, PoundBlowsAssist = 1;
	constexpr float V3PoundFrom = 0.95f;     // into the rip: the hammer is up and at his size (V3ShrinkAt + V3ShrinkSeconds)
	constexpr float PoundWindow = 0.35f;     // real seconds a POUND prompt waits before the blow falls by itself
	constexpr float PoundChainAfter = 0.12f; // scene seconds after a blow lands that the asked next one starts
	static_assert(PoundWindow > 0.15f, "a bot's thumb passes POUND 0.15 s inside its window (Finisher::Tick)");
	// (same ask): the hammer's own blows play faster than they were keyed (Tools/finisher/fin_c.py: HM1 0.85 s, HM2
	// 0.9, HM3 1.15): the two side swings at 1.25, the overhead blow at 1.2, the slam as keyed. Blows() and the contact
	// times below are as played (keyed / rate), and a clip is played over its played length (LGAnim::Play stretches it to
	// the length it is given), so the montage runs at the rate and the core's timing and the body's agree. The same clips
	// are Arin's blows in a fight (lg.HammerSwings), which take the rate with them
	constexpr float SideSwingRate = 1.25f, OverheadRate = 1.2f;
	// the hammer blow (an index into Blows(): 0 HM1, 1 HM2, 2 HM3) each blow of the beatdown plays, by BlowIx. Never the
	// same clip twice running: the scene starts a clip again only when its key changes (LGHammerV3Runtime's Cue)
	constexpr int PoundOrder[PoundBlowsFull] = { 0, 1, 0, 1, 2 };
	inline int PoundClip(int BlowIx) { return PoundOrder[BlowIx < 0 ? 0 : BlowIx >= PoundBlowsFull ? PoundBlowsFull - 1 : BlowIx]; }
	constexpr float PoundWeakShare = 0.5f;   // an unasked blow takes half
	constexpr float PoundTakes = 0.9f;       // of the health he has at the floor, over the whole beatdown
	constexpr float PoundLeaves = 0.005f;    // of his health: what the beatdown can never go under
	// what one pound takes from him (his health now, his whole health, the blows in this beatdown)
	inline float PoundDamage(float Health, float MaxHealth, int Blows, bool bWeak)
	{
		if (Blows <= 0 || MaxHealth <= 0.f) return 0.f;
		const float Want = MaxHealth * TriggerFraction * PoundTakes / static_cast<float>(Blows) * (bWeak ? PoundWeakShare : 1.f);
		const float Room = Health - MaxHealth * PoundLeaves;
		return Room <= 0.01f ? 0.f : (Want < Room ? Want : Room);
	}
	// how hard a landed blow reads (the sparks', the blood's and the lens's kick, LGHammerV3Runtime): each blow harder
	// than the last, from 0.8 + 0.3 / Blows up to 1.1 on the last, whatever the count; an unasked blow at 0.6 of that.
	// (it was 0.8 + 0.1 a blow, tuned on three: five would have run to 1.3, near the kill's own)
	inline float PoundHard(int Landed, int Blows, bool bWeak)
	{
		const float Share = Blows > 0 ? static_cast<float>(Landed < 1 ? 1 : Landed > Blows ? Blows : Landed) / static_cast<float>(Blows) : 1.f;
		return (bWeak ? 0.6f : 1.f) * (0.8f + 0.3f * Share);
	}

	const char* PromptWord(EPrompt P);  // the action: "RESIST", "TWIST", "RIP", "STRIKE"
	const char* PromptInput(EPrompt P); // the hand: "TAP FAST", "SWIPE", "HOLD", "TAP"
	const char* PromptLine(EPrompt P);  // the line under it ("Hold his hammer off", ...)
	// the beatdown's own words (the prompt is a tap)
	constexpr const char* PoundWord = "POUND";
	constexpr const char* PoundLine = "Again";

	struct Blow;
	struct Finisher
	{
		EPhase Phase = EPhase::Idle;
		int Step = 0, Fails = 0, Starts = 0, Mashes = 0;
		float T = 0.f, Held = 0.f, Cool = 0.f, AutoMash = 0.f;
		bool bDown = false, bAuto = false, bWon = false, bCaught = false;
		// v3: the paired clips' timing (see V3*); bRipStrike: the STRIKE alone passed, the rip plays and the blow follows
		// without a second prompt (the hammer must change hands before it can fall)
		bool bV3 = false, bRipStrike = false, bSwapped = false;
		// v3: STRIKE's window is open inside the rip (Phase stays Spin: the clip goes on)
		bool bTapOpen = false;
		// the beatdown: BlowIx (0-based) of PoundBlows; bSwing: the blow is in the air (else its prompt waits);
		// bLanded: it has hit; bWeak: nobody asked for it; Landed/Weak: the count so far; bPoundNext: STRIKE was tapped
		// inside the rip and the first blow follows once the hammer is up; StumbleT: how far into his stumble back he is
		int BlowIx = 0, PoundBlows = 0, Landed = 0, Weak = 0;
		bool bSwing = false, bLanded = false, bWeak = false, bPoundNext = false;
		float StumbleT = 0.f, PoundT = 0.f;
		// bQueued: a tap in the air asked for the next blow (it starts PoundChainAfter after this one lands);
		// KnockT: scene seconds since the last blow landed (-1 before the first). His knock back runs on that, not on the
		// swing's own clock, so a blow that cuts the last one short does not snap him upright where he reeled
		bool bQueued = false;
		float KnockT = -1.f;
		bool PoundWaits() const { return Phase == EPhase::Pound && !bSwing; }
		// the blow in the air holds its clip's last frame (no fade toward Arin's idle before the next blow or the
		// ready loop takes over): every one but the last before the kill, which hands over to the kill as it always did
		bool PoundHoldsSwing() const { return Phase == EPhase::Pound && bSwing && BlowIx + 1 < PoundBlows; }
		// every blow of the finisher, the kill included: 2 (the STRIKE alone) or 6
		int BlowsInAll() const { return (StrikeAlone() ? PoundBlowsAssist : PoundBlowsFull) + 1; }
		// the hammer blow this pound plays (PoundOrder: HM1, HM2, HM1, HM2, HM3), its length and when it lands
		const Blow* PoundBlow() const;
		float SwingLen() const;
		float SwingHitAt() const;
		// v3: how far into the rip STRIKE was tapped (Veyr's stumble back goes on from there under the blow)
		float TapT = V3RipSeconds;
		// QA: the bot lets this prompt (0 RESIST .. 3 STRIKE) run out on its first try, to show the miss; -1 never
		int AutoMissStep = -1;
		bool AutoMisses() const { return bAuto && AutoMissStep >= 0 && Starts == 1 && Step == AutoMissStep; }
		bool PromptUp() const { return Phase == EPhase::Prompt || (Phase == EPhase::Spin && bTapOpen) || PoundWaits(); }
		float AutoAfter = AutoPassAfter; // (a bot's pass; QA recordings hold each prompt longer, lg.QAFinisherAuto)

		std::vector<EPrompt> Steps() const;
		EPrompt Current() const;
		bool StrikeAlone() const { return Fails >= StrikeAloneAfterFails; }
		// the current prompt's window, widened by the misses so far
		float Window() const;
		// 1..0 of the prompt's window left (the ring), 0 outside a prompt
		float Left() const;
		// the prompt's fill 0..1: RESIST's presses, RIP's hold (-1 for TWIST and STRIKE)
		float Fill() const;
		float HoldFill() const { return Held >= HoldNeed ? 1.f : Held / HoldNeed; }
		// global time while it runs: a third under a prompt, slower through the catch and the spin, 1 otherwise
		float TimeScale() const;
		// the lens: 0 the fight's, 1 the close two-shot (catch to strike), 2 the wide low shot of the kill
		int Shot() const;
		bool Active() const { return Phase == EPhase::Catch || Phase == EPhase::Beat || Phase == EPhase::Prompt || Phase == EPhase::Spin || Phase == EPhase::Won || Phase == EPhase::Shoved || Phase == EPhase::Pound; }
		// he may start: phase 3, at the floor, Arin near and free, not cooling down, not won
		bool CanStart(int VeyrPhase, float HealthFraction, float DistM, bool bArinFree) const;
		EEvent Start(bool bAutoPass);
		// Dt in real seconds (the windows must not stretch with the slow motion)
		EEvent Tick(float Dt) { return Tick(Dt, Dt); }
		// v3: Real for the prompt windows, Scene (the bodies' own clock, slowed and held with them) for the beats
		EEvent Tick(float Real, float Scene);
		// the beats' lengths (v2 or v3)
		float CatchLen() const { return bV3 ? V3CatchSeconds : CatchSeconds; }
		float CatchAtT() const { return bV3 ? V3CatchAt : CatchAt; }
		float BeatLen() const { return bV3 ? (Step >= 2 ? V3TwistSeconds : V3RiseSeconds) : BeatSeconds; }
		float SpinLen() const { return bV3 ? V3RipSeconds : SpinSeconds; }
		float WonLen() const { return bV3 ? V3WonSeconds : WonSeconds; }
		float KillAtT() const { return bV3 ? V3KillAt : KillAt; }
		// v3: the hammer is in Arin's hands (the swap frame of the rip passed)
		bool HammerWithArin() const;
		// the inputs: a tap (a finger down, ATTACK), the hold (a finger or ATTACK kept down), a swipe (a finger dragged,
		// DODGE). RESIST counts presses; STRIKE passes on a press (a swipe too when it is the STRIKE alone); in the
		// beatdown either swings the waiting blow, or asks for the next while one is in the air
		EEvent Press();
		EEvent Release();
		EEvent Swipe();
		// Arin fell or the fight ended under it: back to the fight, armed again after the cooldown
		void Abort();
	private:
		EEvent ToPound();
		EEvent Swing(bool bUnasked);
		EEvent PoundTap();
		EEvent Pass();
		EEvent Fail();
	};

	// ---------------- v3: what the two bodies play ----------------
	enum class EShot3 { None, Catch, Struggle, Twist, Tug, Rip, Ready, Kill, Pound };
	struct Cue3
	{
		const char* Arin = "";  // AnimMap key (AnimMapExtra.csv)
		const char* Veyr = "";  // key; the hero body plays "<key>@Hollow" (AnimMapV06.csv)
		bool bLoop = false;     // a strain loop: never a held pose while a prompt waits
		EShot3 Shot = EShot3::None;
	};
	// RESIST's strain: 0 low (the weight on him), 1 mid, 2 high (the haft driven back up), from the taps landed
	int StruggleLevel(const Finisher& F);
	Cue3 CueV3(const Finisher& F);
	// the clip keys v3 needs (to check the maps have them)
	std::vector<std::string> V3Keys();
	// each clip's own length, seconds (a beat's clip is as long as the beat; a loop is one cycle)
	float V3ClipSeconds(const std::string& Key);
	// the rate the scene's montage must run at for the core's times to hold (the hammer's own blows: their Rate);
	// 0 for a clip the core does not time by rate
	float V3ClipRate(const std::string& Key);

	// The pair as keyed (Scripts/blender_hammer_finisher_v3.py): lengths in cm at Veyr's keyed size (his mesh's world scale
	// V3VeyrScale); the runtime scales them by his real size. Along the haft: cm from his grip bone (weapon_r) toward the head
	constexpr float V3VeyrScale = 1.0f;
	constexpr float V3PairCm = 230.5f;      // Arin's actor from Veyr's on the catch (real cm: the clips are keyed at their game sizes)
	// the clips' staging: Veyr's slam falls 29 degrees to the right of his facing, onto Arin's left shoulder (yaw added to
	// the line between them: Veyr's from the line toward Arin, Arin's from the line toward Veyr)
	constexpr float V3VeyrYaw = -28.93f, V3ArinYaw = -2.88f;
	constexpr float V3HeadAt = 120.f;        // the hammer's head
	constexpr float V3ArinGripR = 96.f, V3ArinGripL = 70.f; // Arin's hands on Veyr's haft
	constexpr float V3ArinOwnGripL = 40.f;   // Arin's left hand on the hammer once it is his (the right holds the grip)
	// 1.0.51: where that is at the fight's size (W: FightSize's), on the hammer's own mesh: as far above his right fist as on
	// his own hammer. Hold, Scale: Weapons.json's hold (38 cm) and size (0.35). At 40 the two fists would be 10 cm
	// apart, not 27.
	// (counts only with lg.HammerV3Hands 1, a test's switch: in the game the clips alone hold the fist there)
	inline float OwnGripL(float Hold, float Scale, float W) { return (V3ArinOwnGripL * Scale - Hold * (1.f - FightGrip(W))) / (Scale * FightSize(W)); }
	constexpr float V3PalmCm = 8.f;          // wrist to the middle of the closed fist
	// the clips' travel (moved on the actors, the clips stay in place): how far Veyr is driven back from the catch point,
	// and Arin's step toward him (negative: back), cm at the keyed size
	float V3VeyrBack(const Finisher& F);
	float V3ArinFwd(const Finisher& F);
	// he stands a head and more over Arin, and the hammer's own blows are keyed at a man's height. So he is beaten
	// down: through the beatdown he stands doubled over (his reel's own pose), drawn
	// in along the line (PoundSlide under 0: toward Arin) and sunk a little, so that his head hangs at the mark the
	// hammer's head lands on; he is let up again as the killing blow throws him. V3BowWeight: how far into that he is.
	// (no turn of the whole body with it: every tick stands his body upright again)
	// The slide and the sink were set by eye on his body. His head as it is drawn (the horned helm) is not at
	// his "head" bone: it rides PoundHelmBack behind that bone along the pair's line and PoundHelmUp over it
	// (measured in the scene with lg.HammerV3Log: the bone at 73 cm from Arin and 76 over his middle, the helm at 100, 140)
	constexpr float PoundSlide = -40.f, PoundSink = 45.f;
	constexpr float PoundHelmBack = 27.f, PoundHelmUp = 64.f;
	float V3BowWeight(const Finisher& F);
	inline float V3VeyrSlide(const Finisher& F) { return PoundSlide * V3BowWeight(F); }
	inline float V3VeyrSink(const Finisher& F) { return PoundSink * V3BowWeight(F); }
	// the beatdown's pair distance, wherever it starts. BackKeyed: how far behind the catch point
	// the clips want him; Room: how far the scenery lets him go. What is missing, Arin stands back by (never forward)
	inline float PoundPairFix(float BackKeyed, float Room) { const float Miss = BackKeyed - Room; return Miss > 0.f ? Miss : 0.f; }
	// when a blow of the beatdown meets him, seconds into its swing, and which blows are aimed at his
	// head. Read from the hammer's head, frame by frame, against his body (lg.HammerV3Log): the two side swings cross the
	// pair's line at 0.51 s and 0.63 s, about Arin's waist height, under his bowed chest: they are body blows, and their
	// sparks are at the hammer's head. The overhead blow comes down onto his helm between 0.74 and 0.78 s (0.72: the frame it arrives in): the head blow, its sparks
	// on the helm. (The combat table's HitAt is when the blow counts in a fight, up to 0.2 s before the head arrives.)
	// (the times are the clips' own, so a blow of the beatdown takes its clip's through PoundOrder; and the head
	// blow is whichever plays HM3, the fifth of five, not the third to land. Measured at the keyed pace, so as played they
	// are those over the clip's rate: the same frame of the clip)
	inline float PoundClipHitAt(int Clip) { return (Clip <= 0 ? 0.51f : Clip == 1 ? 0.63f : 0.72f) / (Clip >= 2 ? OverheadRate : SideSwingRate); }
	inline float PoundHitAt(int BlowIx) { return PoundClipHitAt(PoundClip(BlowIx)); }
	inline bool PoundAimsHead(int Landed) { return PoundClip(Landed - 1) == 2; }
	// the scene's lens for a shot, in the pair's frame (O between their feet, X from Arin to Veyr, Y to Arin's right):
	// the eye at O + X*Along + (X cos Yaw + Y sin Yaw)*Dist + Z*Height, aimed at O + X*LookAlong + Z*LookHeight; T: seconds
	// into the shot (the push-in and the orbit move with it); PairCm: their distance now, at the keyed size
	struct Shot3 { float Yaw = 90.f, Dist = 300.f, Along = 0.f, Height = 100.f, LookAlong = 0.f, LookHeight = 150.f, Fov = 50.f; };
	Shot3 V3ShotParams(EShot3 Shot, float T, float PairCm);

	// the damage floor: a blow in phase 3 before the finisher is won leaves him at TriggerFraction
	float ClampToFloor(float Health, float MaxHealth, float Damage, int VeyrPhase, bool bWon);

	// ---------------- the weapon ----------------
	struct Blow
	{
		const char* Id;
		const char* Clip;   // AnimMap.csv key
		float Total, HitAt; // seconds, as played (keyed / Rate)
		float Damage, ReachM, ArcDeg, Push;
		bool bBreakGuard;   // breaks poise and staggers an armoured foe
		bool bArea;         // the slam: everything within ReachM
		float Rate;         // how much faster than keyed it plays (SideSwingRate, OverheadRate; 1 the slam)
	};
	const std::vector<Blow>& Blows(); // HM1, HM2, HM3, HMS
	const Blow* Find(const std::string& Id);
	constexpr float ChargeNeed = 0.6f;
	// a LIGHT pressed while a blow
	// of the string is in the air queues the next (one at most), and the queued blow starts ChainOpen after this one
	// strikes, cutting its recovery, as the chains' strings cut in at their ChainAt. It waited for the whole clip. (Was
	// declared at 0.15 and never read.) Veyr's beatdown chains the same way, on PoundChainAfter
	constexpr float ChainOpen = 0.12f;
	// when a queued blow takes over from B (seconds into B)
	inline float ChainAt(const Blow& B) { return B.HitAt + ChainOpen; }

	enum class EAct { None, Swing1, Swing2, Swing3, Slam, Strike };
	// the
	// string is four blows, HM1 (the side swing), HM2 (the backhand), HM3 (the overhead), then the slam (HMS) as its end. A
	// blow that plays out keeps the string's place ComboGrace s: a LIGHT then goes on with the next blow instead of starting
	// HM1 again (a thumb tapping slower than the swings got HM1, HM1, HM1: hammer49 runs). A pause past it, or the slam,
	// ends the string; HEAVY held still gives the slam at once
	constexpr float ComboGrace = 0.5f;
	constexpr int StringBlows = 4;
	struct Combo
	{
		int Step = 0;         // 0 idle, 1..3 the string, 4 the slam (the string's end, or HEAVY held)
		float T = 0.f, Charge = 0.f;
		bool bQueued = false, bCharging = false, bStruck = false;
		int Next = 0;         // the string's next blow while Grace runs (0: none, a LIGHT starts HM1)
		float Grace = 0.f;
		bool bString4 = true; // (lg.HammerString 0: 1.0.48's string, three blows and no grace, for the before / after)
		int StringLen() const { return bString4 ? StringBlows : 3; }
		bool Busy() const { return Step != 0; }
		const Blow* Current() const;
		// LIGHT: starts the string (or goes on with it inside the grace), or queues the next blow
		EAct Light();
		static EAct ActFor(int StepNow) { return StepNow == 1 ? EAct::Swing1 : StepNow == 2 ? EAct::Swing2 : StepNow == 3 ? EAct::Swing3 : StepNow == 4 ? EAct::Slam : EAct::None; }
		// HEAVY down / up: the charge; let go after ChargeNeed: the slam (before it: a plain first blow)
		void HeavyDown() { if (Step == 0) { bCharging = true; Charge = 0.f; } }
		EAct HeavyUp();
		// Strike when the current blow lands; a SwingN when the queued blow starts (ChainAt the current one); None otherwise
		EAct Tick(float Dt);
		void Cancel() { Step = 0; T = 0.f; bQueued = bCharging = bStruck = false; Charge = 0.f; Next = 0; Grace = 0.f; }
	};

	// (the attack buffer): a LIGHT or HEAVY pressed while Arin cannot act on it (a stagger, a roll, a cast) was
	// thrown away: 65 of 108 presses in the r1048 fight run hammer48d. Now the latest such press is kept BufferLife seconds
	// (lg.AttackBuffer) and acted on at the first tick he is free: a LIGHT continues a string still in the air (queues its
	// next blow) or starts HM1; a HEAVY still held then starts its charge, and one let go before he was free is a TAP, the
	// plain first blow a free HEAVY tap is, served only with no string in the air (mid-string it is nothing, as a free tap
	// is). One older than the buffer when he comes free stays dropped, so a whole 0.43 s stagger still costs a press.
	// (The tap was first thrown away when let go: 14 of 60 buffered presses in hammer49d, the largest loss left.)
	constexpr float BufferLife = 0.30f;
	struct AttackBuffer
	{
		enum class EPress { None, Light, Heavy };
		EPress Press = EPress::None;
		float Age = 0.f;
		bool bTap = false; // a HEAVY let go before he was free: a tap, not a charge
		bool Has() const { return Press != EPress::None; }
		// a press Arin could not act on: the latest wins
		void Push(bool bLight) { Press = bLight ? EPress::Light : EPress::Heavy; Age = 0.f; bTap = false; }
		// HEAVY let go before he was free: kept, as the tap it now is
		void Release(bool bLight) { if (!bLight && Press == EPress::Heavy) bTap = true; }
		void Clear() { Press = EPress::None; Age = 0.f; bTap = false; }
		struct Gate
		{
			bool bFree = false;      // free to attack this tick
			bool bHeavyHeld = false; // the HEAVY button is down now
			bool bVoid = false;      // dead, a finisher, a cinematic, the hammer put away: the press is gone
		};
		// one tick: ages the press and, Arin free, acts on it through C. Returns what C did (Swing1 for a LIGHT or a HEAVY
		// tap that started the string; None for one that queued the next blow, for a charge started, a tap that met a
		// string in the air, and while the press waits)
		EAct Serve(Combo& C, float Dt, float Life, const Gate& G);
	};

	// (the carry): the drawn hammer came down to his shoulder the tick his hands were free and went back to his
	// hand the tick a blow or a hit came, in one frame each (frames 119, 164, 358, 402-406 and 506 of r1048's hammer48c).
	// Now it stays in his hand HoldAfterBlow seconds after the last blow, and a stagger leaves it where it is: in his hand
	// mid-fight, on his shoulder at rest. Between his hand and his shoulder it eases at the grip over GripEase seconds
	constexpr float HoldAfterBlow = 0.5f;
	constexpr float GripEase = 0.10f;
	struct Carry
	{
		float HoldLeft = 0.f;
		bool bWasBusy = false;
		// one tick: whether the hammer rests on his shoulder. bBusy: a blow, the charge or a chain move; bStaggered: a hit's
		// stagger; bFree: his hands free otherwise (free to attack, not guarding); bResting: it rests there now
		bool Rests(float Dt, bool bBusy, bool bStaggered, bool bFree, bool bResting);
	};
	// how far the grip has come between his hand and his shoulder T seconds after the slot changed: 0 that frame, 1 at
	// GripEase, eased at both ends
	float GripEaseAt(float T);
	// Between his hand and his shoulder the HAND leads and the hammer stays in his fist. To his hand (3 to 1) the clip
	// and the IK letting go carry the hand, and the grip eases in its frame over GripEase. To his shoulder (1 to 3) the
	// wrist's IK carries the hand onto the rest over RestRise (LGTetherComponent's CarryRise), aimed at where the haft
	// will lie. The hammer rides his hand (still on its socket) and only turns to the rest's line, about his fist, and
	// is laid there once the hand has arrived (RestRise + RestSettle). Both ways it turns about the fist, never the grip
	// bone 38 cm down the haft. (Aimed at the hammer while it eased, the IK chased it and the hand trailed 26 to 59% of
	// the way off the haft for three frames: the first cut. Held in the hand's frame but on his chest bone, it was a
	// frame behind the hand the IK moved, 19 to 39%: the second.)
	// (r4: 0.12 s was 4 frames for a half turn; the move to his shoulder now lasts at least RestRise, longer for a big turn:
	// ChestRoute::Time)
	constexpr float RestRise = 0.18f;
	constexpr float RestSettle = 0.10f; // (r4: 0.04) turned, the haft slides off his fist onto the rest, then is laid
	struct GripMove
	{
		bool bToRest = false, bStarted = false;
		float T = 0.f;
		float Rise = RestRise; // to his shoulder: the turn's time (ChestRoute::Time), the IK's rise with it
		bool bSlid = false;    // to his shoulder: slid onto the rest (laid on the next frame)
		// this frame's blend from the grip in his fist (0) to its new place Pos where the grip is, Rot its turn;
		// bDone: the move is over and the slot's own placement holds from here
		struct Frame { float Pos = 0.f, Rot = 0.f; bool bDone = false; };
		// to his hand: the frame at T (the switch frame at 0), then T advances by Dt. To his shoulder: T counts the frames
		// AFTER the switch, as the IK's rise does (the anim first sees the rest's want on the next frame), so a long switch
		// frame cannot lay the hammer before the hand is there
		Frame Step(float Dt);
	};
	// The grip's pose on the way (engine-free, so the turn is checked by numbers: x y z w, a unit quaternion; the same
	// convention and slerp as Unreal's FQuat). Both ends are taken in his hand's frame this frame; From is where the
	// hammer WAS at the switch (a move cut off halfway starts from where it was drawn, not from the full grip).
	struct Quat { double X = 0, Y = 0, Z = 0, W = 1; };
	struct Pose { Quat Rot; Vec3 Pos; };
	Vec3 Rotate(const Quat& Q, const Vec3& V);
	Quat Slerp(const Quat& A, const Quat& B, double T);
	// RotT of the turn and PosT of the way from From to To, turned about his FIST: Arm, his fist's place in the grip's
	// frame, goes in a straight line from From's to To's; the grip bone itself swings around it
	Pose TurnAboutFist(const Pose& From, const Pose& To, const Vec3& Arm, double RotT, double PosT);
	Quat Mul(const Quat& A, const Quat& B); // A * B: B's turn, then A's (as FQuat's operator*)
	Quat AxisAngle(const Vec3& Axis, double Radians); // Axis: unit
	double TurnBetween(const Quat& A, const Quat& B); // the smallest turn from one to the other, radians

	// (r4): to his SHOULDER the haft turns in his CHEST's frame, placed after this frame's animation. Turned in his
	// hand's frame it rode the forearm's swing as the IK lifted the hand, and whirled head-down behind his back and up
	// over his shoulder in about four frames (hammer49f, D 749-753, F 969-973, B 645-648). Now the haft (the grip bone's
	// -Y, to the head) swings along one great circle from its line at the switch to the rest's, on the arc that keeps the
	// head highest: the short arc, unless that one dips the head lower than both ends (then the long arc, over the top).
	// So the head never drops below where it started or below the rest. Its roll about the haft eases with the swing. His
	// fist stays on the haft: the IK carries the hand, the haft turns about it. The move lasts RestRise, longer for a big
	// turn, so no 30 fps frame turns the haft more than MaxTurnStep (the ease's steepest is 1.5x the mean). His wrist's
	// roll follows the same route (LGTetherComponent aims the knuckles at the haft's line a frame ahead, HammerMovePommel):
	// on its own 12/s clock toward the rest's line the knuckles led the haft by 20 to 40 degrees.
	constexpr double MaxTurnStep = 27.0; // degrees in a 30 fps frame (the check's bar is 30)
	constexpr double EaseSteepest = 1.5; // smoothstep's steepest slope
	inline Vec3 HaftHead() { return Vec3{ 0.0, -1.0, 0.0 }; } // the head's end, in the grip bone's frame
	struct ChestRoute
	{
		Quat From, To;       // the grip's turn in his chest's frame: at the switch, at rest
		Vec3 Haft;           // the haft's line (to the head) at the switch, unit, chest frame
		Vec3 Axis;           // it swings about this (unit)...
		double Swing = 0;    // ...by this, radians, signed (past pi on the long arc)
		double Twist = 0;    // its roll about the haft, radians in [-pi, pi]
		bool bOver = false;  // the long arc, over the top
		float Time = RestRise;
	};
	// Up: his chest's up (the component's up at the reference pose), in the chest's frame
	ChestRoute PlanChestRoute(const Quat& From, const Quat& To, const Vec3& Up);
	// T (0 to 1, the eased blend): the grip's turn in his chest's frame
	Quat ChestTurnAt(const ChestRoute& R, double T);
	// the head's height over the grip along Up, unit haft (1: straight up)
	double HeadHeight(const Quat& Q, const Vec3& Up);

	// ---------------- the shell (Rimeshells) ----------------
	enum class EShellHit { Open, Glance, Chip, Crack };
	constexpr int ShellPoints = 3;
	constexpr float ChipShare = 0.5f; // a hammer blow on an intact shell still hurts, at half
	// how many shell points a blow takes: 0 for blades, chains and fire; 1 for HM1 and HM2; 2 for HM3 and the slam HMS
	int ShellDamage(const std::string& MoveId);
	struct Shell
	{
		int Left = 0;            // 0: no shell (or broken)
		int Glances = 0;
		bool bWore = false;      // it had one
		void Arm(int Points = ShellPoints) { Left = Points; bWore = Points > 0; Glances = 0; }
		bool Intact() const { return Left > 0; }
		// one blow on it: Glance (no damage, sparks), Chip (damage at ChipShare), Crack (it breaks: full damage from now
		// on, this blow included), Open (no shell: full damage)
		EShellHit Hit(const std::string& MoveId);
	};

	// ---------------- the data ----------------
	struct Skin { std::string Id, Name, Material; bool bPaid = false; };
	struct WeaponData
	{
		std::string Mesh, Slot, Bone, Socket;
		float Scale = 0.5f;
		float Offset[3] = { 0.f, 0.f, 0.f }, Rot[3] = { 0.f, 0.f, 0.f };
		std::vector<Skin> Skins;
		const Skin* FindSkin(const std::string& Id) const;
	};
	// Content/Data/Weapons.json's "hammer" (a tolerant reader: false and Err on a file it cannot use)
	bool ParseWeapons(const std::string& Json, WeaponData& Out, std::string* Err = nullptr);
}
}
