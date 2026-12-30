// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// phone controls, engine-free (reference implementation for the design notes).
// Drop into LastGod/Source/LastGod/Public/LGCore/ (and LGControls.cpp into Private/LGCore/); ULGTouchWidget calls
// these and keeps no copy of the rules, the same way it uses LGPhone.h today. Everything is in UI units: the screen is
// 1080 units tall whatever its pixels, so a 20:9 phone is 2400 x 1080 units and a 16:9 one 1920 x 1080.
//   Layout / Place / Hit       the four buttons + FURY, mirrored or not, with the player's moves and sizes
//   SaveLayout / LoadLayout    Settings > Controls > Customise HUD, kept in the local settings save (per device)
//   TouchMachine               fingers in, IA_* presses and releases out (tap / hold, guard, slide powers, context)
//   ResolveContext / ContextLabel   what the context button does now: USE, PULL or JUMP
//   Targeting                  auto-target with tap-to-pick
//   NextStep / Visible         the opening practice, one button at a time
#pragma once

#include "LGCore/LGRuleWord.h"

#include <map>
#include <string>
#include <vector>

namespace LGCore
{
namespace Controls
{
	// (HEAVY and BLOCK are optional buttons for players who cannot hold, after Pause so the first six keep their
	// numbers; Place leaves them out unless Settings > Controls > Extra HEAVY / Extra BLOCK is on)
	// (the buttons are CONSTANT. JUMP, PULL and USE are buttons of their own, always in the same place,
	// dimmed when there is nothing for them, never hidden; one button no longer reads USE or PULL by scene. CONTEXT is the
	// 1.0.31-1.0.36 shared button: never placed now, kept so its number, its saved moves (they go to PULL, which sits in
	// its place) and the touch machine's swipe stay readable)
	// (LOOK is the EYE button, free look while held (LGCore/LGFreeLook.h): a constant button of its own, never dim;
	// the touch machine sends nothing for it, the phone layer orbits the camera)
	enum class ETouch : int { Attack, Dodge, Fire, Context, Fury, Pause, Heavy, Block, Jump, Pull, Use, Look, Weapon, Count };
	const char* ButtonName(ETouch B); // "ATTACK", "DODGE", "FIRE", "CONTEXT", "FURY", "PAUSE", "HEAVY", "BLOCK", "JUMP", "PULL", "USE", "EYE", "HAMMER"
	inline bool IsExtra(ETouch B) { return B == ETouch::Heavy || B == ETouch::Block; }

	// store media: which Simple disc shows an action as pressed, whoever pressed it (a finger or the chapter bot;
	// both reach ALGCharacter::OnAction). ATTACK shows LIGHT and HEAVY unless the optional HEAVY disc is on, DODGE shows
	// the roll and the guard unless BLOCK is on, FIRE the Surge, the context button PULL / USE / JUMP, FURY the Fury.
	bool DiscShowsAction(ETouch B, const char* Action, bool bHeavyDisc, bool bBlockDisc);
	// a press stays visible this long after its action fired (a tap is one frame: too short to see on video)
	constexpr double PressShowSeconds = 0.18;
	inline bool PressVisible(double Now, double PressedAt, bool bHeld) { return bHeld || (Now >= PressedAt && Now - PressedAt < PressShowSeconds); }

	// a button's default place: its centre measured from the bottom-right corner (pause: from the top-right corner)
	struct ButtonDef { ETouch Id; float OffsetX, OffsetY, Diameter; };
	const std::vector<ButtonDef>& Layout();

	constexpr float BottomClear = 100.f;  // the boss bar, subtitles and prompt live in the bottom 100 units
	constexpr float MinGap = 40.f;        // rims of two buttons never closer than this, at any size or move
	// the global size and each control's own size
	constexpr float ScaleMin = 0.7f, ScaleMax = 1.6f;
	// whatever the sizes, no control is drawn under 48 dp across (Android's minimum touch target), and each
	// control's own opacity (Customize controls) is 30-100%
	constexpr float MinTargetDp = 48.f;
	constexpr float AlphaMin = 0.3f, AlphaMax = 1.f;
	constexpr float SliderStep = 0.05f;
	constexpr float StickShare = 0.45f;   // the floating stick lives in this share of the width, on the stick side

	// the player's customisation (Settings > Controls); empty = the default layout
	struct Custom
	{
		bool bMirror = false;                 // left-handed: buttons on the left, stick on the right
		float Scale = 1.f;                    // every button
		std::map<ETouch, float> Size;        // one button's own size on top of Scale (0.8 .. 1.4)
		std::map<ETouch, std::pair<float, float>> Move; // a button's centre moved from its default, units, right-handed frame
		// 1.0.35 (Customize controls): a control's own opacity (absent = Settings' global Opacity), the floating stick's
		// size (70-160%) and opacity (-1 = the global one)
		std::map<ETouch, float> Alpha;
		float StickScale = 1.f;
		float StickAlpha = -1.f;
		// the smallest diameter this screen allows, in units (MinUnitsFor; 0 = no floor). Not saved: the screen sets it
		float MinUnits = 0.f;
		int Version = 3;                      // 1 = the 1.0.30 five-button offsets (dropped on load); 2 = 1.0.31-1.0.34
		bool bExtraHeavy = false, bExtraBlock = false; // (the settings save's own fields, not in the layout text)
	};
	inline bool ExtraOn(const Custom& C, ETouch B) { return B == ETouch::Heavy ? C.bExtraHeavy : B == ETouch::Block ? C.bExtraBlock : true; }

	// what the HUD shows now
	// (bPrompt = a prompt is up ("Speak to Father"): the context button shows whatever the practice has taught,
	// since USE is the only way past it)
	// (bPullTarget = something PULL takes is in reach: a marked foe, a puzzle piece; USE is lit by bPrompt)
	// 1.0.50: whether the hammer's button is drawn, on either layout: from the day the hammer is his, but not while the dragon's
	// exchange runs (it stows the hammer and swallows the swap: ALGCharacter::OnActionInput)
	inline bool HammerShown(bool bOwned, bool bExchange) { return bOwned && !bExchange; }
	struct HudState { bool bHasFire = false; bool bFuryFull = false; unsigned Taught = ~0u; bool bPrompt = false; bool bPullTarget = false; bool bPromptPull = false; bool bHasHammer = false; unsigned Shown = ~0u; bool bUseInReachOnly = false; };
	// (a new player's screen: Shown = the ETouch bits he has been shown how to use, LGCore::Wire::HudShown; a button
	// outside it is not drawn and not pressed until its one-time card has fired. bUseInReachOnly: the interact button
	// is drawn only at a prompt or with something to pull in reach.) (bHasHammer: the Warden's hammer is Arin's: the
	// HAMMER disc beside ATTACK swaps it with the chains; placed only then) (bPromptPull: the prompt's E reads PULL on
	// a phone, LGCore::PhoneButtonForE: "hook the burned trunk", "Raise the beam") 1.0.37: every core button, always
	// placed and always visible (dimmed when it has nothing to do)
	bool IsCore(ETouch B);
	bool Taught(unsigned Mask, ETouch B);

	// bDim: drawn faded: FIRE before the ember, FURY until its meter is full, USE with no prompt, PULL with nothing
	// in reach, and whatever the opening practice has not reached yet. A dim button is still on screen and still pressed
	struct Placed { ETouch Id; float X, Y, D; bool bVisible; bool bDim = false; };
	// (every centre is kept on the W x H screen with its whole disc inside, whatever the saved moves say)
	std::vector<Placed> Place(float W, float H, const Custom& C, const HudState& S);
	// on a narrow screen EYE stood beside the middle of the picture, on the foe: there it
	// stands up and right above FIRE (-310, -750). Narrow: 16:10, 5:3, 4:3 and unfolded phones; every phone from 16:9 on is wider,
	// its cut-outs taken off, and nothing changes there. The width alone says it: the canvas is 1080 tall, less the gesture bar.
	// At a size where that place does not fit (145% and more; on 4:3 from 140%) EYE stands where it stood; a layout in which the player has
	// moved any button stays as he made it. Left-handed it is mirrored like the rest
	constexpr float NarrowUnder = 1820.f;
	bool EyeAbove(const Custom& C, float W, float H);
	// the closest two rims among the visible buttons (pause left out)
	float Gap(const std::vector<Placed>& P);
	// the button a finger at (X, Y) presses: the nearest by its own size, up to a quarter past its rim; -1 none
	int Hit(const std::vector<Placed>& P, float X, float Y);
	// the floating stick's zone (left StickShare of the width, or right when mirrored) and the lower 62%
	bool InStickZone(float X, float Y, float W, float H, bool bMirror);
	// the physical size of a diameter in dp on a screen ScreenHeightDp tall
	inline float Dp(float Units, float ScreenHeightDp) { return Units * ScreenHeightDp / 1080.f; }

	// the editor: a move or a resize the player tries; false (and C unchanged) when it would leave the screen, enter the
	// bottom 100 units, or bring a rim within MinGap of another button
	bool TryMove(Custom& C, ETouch B, float NewX, float NewY, float W, float H);
	bool TrySize(Custom& C, ETouch B, float Size, float W, float H);
	Custom Reset(bool bKeepMirror);
	// a saved layout whose four buttons do not fit this W x H screen (made on a wider phone, a bad file) goes back
	// to the default places and sizes, keeping the hand, the global size and the extra-button switches; true = C changed
	bool RepairLayout(Custom& C, float W, float H);
	// the extra buttons just turned on (or a layout moved before they were): when they do not fit, each goes to
	// the first of a few spare places that fits (the right-handed frame, mirrored with the rest); false = none fits
	bool FitExtras(Custom& C, float W, float H);
	// a layout saved before the EYE button existed, with a button moved where EYE now sits: EYE goes to the first
	// of its spare places that fits (the rest of the player's layout kept); false = none fits (RepairLayout then resets)
	bool FitLook(Custom& C, float W, float H);
	// two fingers in the editor: the picked button's own size follows the fingers' spread (5% steps, 80-140%)
	float PinchSize(float StartSize, float StartDist, float NowDist);
	// (Customize controls): the 48 dp floor in units for a screen ScreenHeightDp tall (1080 units)
	inline float MinUnitsFor(float ScreenHeightDp) { return ScreenHeightDp > 1.f ? MinTargetDp * 1080.f / ScreenHeightDp : 0.f; }
	// a slider: the value at T (0..1 along the bar) in SliderStep steps, and where a value sits on the bar
	float SliderValue(float T, float Min, float Max);
	float SliderT(float V, float Min, float Max);
	// the size a slider may reach: the asked size, or the nearest size toward the current one that still fits (no
	// overlap, nothing off the screen or in the bottom band); FitScale for the global size
	float FitSize(const Custom& C, ETouch B, float Want, float W, float H);
	float FitScale(const Custom& C, float Want, float W, float H);
	bool TryScale(Custom& C, float Scale, float W, float H);
	// a control's opacity: its own, else the global one; clamped to 30-100%
	float AlphaOf(const Custom& C, ETouch B, float Global);
	float StickAlphaOf(const Custom& C, float Global);
	// the floating stick's base diameter at its size, never under the floor
	float StickDiameter(const Custom& C, float BaseDiameter);
	// whether a layout fits this screen with every control showing (no overlap, on screen, above the bottom band)
	bool LayoutFits(const Custom& C, float W, float H);
	std::string SaveLayout(const Custom& C);
	bool LoadLayout(const std::string& Text, Custom& Out); // false on garbage: Out = defaults

	// ---- the context button ----
	enum class EContext { Jump, Pull, Use };
	const char* ContextWord(EContext C);
	struct ContextIn { bool bPrompt = false; bool bPrefersPull = false; bool bPullTarget = false; };
	// USE at a prompt (unless the game prefers PULL there), else PULL on a marked target, else JUMP
	EContext ResolveContext(const ContextIn& In);
	// the word on the button: never changes while a finger is on it, and at most once each MinShow seconds
	class ContextLabel
	{
	public:
		static constexpr double MinShow = 0.15;
		EContext Update(EContext Want, double T, bool bFingerDown);
		EContext Shown() const { return Current; }
	private:
		EContext Current = EContext::Jump;
		double ChangedAt = -9.0;
	};

	// what the one interact button may send for a press, whatever it reads and on either layout: USE, PULL (Classic, the
	// keyboard) or Simple's chain. A thing that says "PULL" must answer all three: the yard's timber answered the first two, and
	// with a guard near, Simple sends the chain alone
	inline bool IsInteract(const std::string& Action) { return SameWord(Action, "IA_Use") || SameWord(Action, "IA_Pull") || SameWord(Action, "IA_Tether"); } // (in any spelling: the game's own name of it)
	// what PULL would take now besides a puzzle's piece (cm; under 0: none). It lights the button, gives it its word, and is the only
	// thing that brings it onto a new player's screen
	struct PullReach { bool bTethers = false; float FoeCm = -1.f; bool bTimber = false; float LensCm = -1.f; };
	// (LensCm: the nearest Wickeye whose lens glows. The chain flies to it from LensReachCm, further than to a foe
	// (LGCore::PullPick::LensRangeM): between the two a new player was told to PULL the glow with no PULL on his screen)
	constexpr float FoeReachCm = 1200.f, LensReachCm = 1500.f;
	inline bool PullInReach(const PullReach& R)
	{
		return (R.bTethers && ((R.FoeCm >= 0.f && R.FoeCm < FoeReachCm) || (R.LensCm >= 0.f && R.LensCm < LensReachCm))) || R.bTimber;
	}

	// ---- the touch machine ----
	// tap below Hold seconds, hold from it (Settings: 0.20 / 0.25 / 0.30 / 0.40); a DODGE lifted within TapRoll with the
	// stick centred and nothing blocked rolls back (the panic tap); a slide power needs SlideDwell on its button
	struct HoldTuning { double Hold = 0.25, TapRoll = 0.15, SlideDwell = 0.12; };
	struct Event { std::string Action; bool bPressed; double T; };
	class TouchMachine
	{
	public:
		HoldTuning K;
		// what the HUD showed when the finger landed (the context word is frozen on touch-down)
		void Down(int Finger, ETouch B, double T, bool bStickPushed, bool bHasFire, EContext Ctx);
		// a finger that slides onto another button (the slide powers start from a guarding DODGE)
		void Over(int Finger, int ButtonOrMinus1, double T);
		void StickPushed(double T); // the stick left its centre: a held guard turns into a roll
		void Blocked(double T);     // the game blocked or parried a blow: a short DODGE tap stays a block (no roll after)
		void SwipeUp(int Finger, double T); // a quick swipe up that started on CONTEXT: always a jump, whatever the word
		void Up(int Finger, double T);
		// a finger that turned into a gesture (the swipe up on ATTACK that locks auto-attack): its holds let go, no tap, no heavy
		void Abort(int Finger, double T) { Close(Finger, T, true); }
		// whether the USE offered now takes a hold (a murti's bow, by the game's own rule: ALGGameMode::BowHoldOffered), told
		// every tick. While it does, USE is down as long as a thumb is on it, one that landed before the offer too (it goes down with
		// the offer); it comes up with the lift, a slide onto another button (that thumb is done with it), the offer gone, and with
		// everything Cancel lets go of. Any other USE, and PULL, are one tap at the press
		void UseTakesHold(bool bTakes, double T);
		// Arin holds a foe up (HurlWindow), told every tick: ATTACK is the heavy blow at touch-down then, not after K.Hold.
		// The slam comes 0.44 s after the seizure; the thumb that pulled has to reach ATTACK in that time, and 0.25 s of holding on
		// top of it asked for a second thumb to hurl him. A finger that was down before the seizure decides as it did
		void FoeSeized(bool bSeized) { bFoeSeized = bSeized; }
		void Tick(double T);
		// focus lost, rotation, a menu, backgrounding: every held action is released, nothing new fires
		void Cancel(double T);
		std::vector<Event> Drain();
		bool AnyHeld() const;
		bool BlockLatched() const { return bBlockLatched; } // the extra BLOCK button was tapped: guard up until the next tap
		int Fingers() const { return static_cast<int>(Live.size()); }
	private:
		struct Finger { ETouch B; double Down; bool bBlockBtn = false; bool bDecided = false; bool bHeavy = false; bool bCyclone = false; bool bGuard = false; bool bJump = false; bool bPull = false; int Slide = -1; double SlideAt = 0; bool bSlideDecided = false; bool bSlideHeavy = false; bool bSlid = false; bool bBlocked = false; bool bCtxPull = false; bool bUse = false; bool bOffUse = false; };
		void Emit(const std::string& A, bool bP, double T);
		void DecideSlide(Finger& F, double T, bool bLift);
		void Close(int Finger, double T, bool bCancel);
		void HoldUse(Finger& F, double T);
		void LetGoUse(Finger& F, double T);
		std::map<int, Finger> Live;
		std::vector<Event> Out;
		std::map<std::string, int> Held;
		bool bBlockLatched = false;
		bool bUseTakesHold = false;
		bool bFoeSeized = false;
	};
	// the time a HEAVY hurls the foe Arin holds: Hearthbreak ("GB"), from the hand at his throat until just before the slam
	// (ULGComboComponent::Press takes it in the same span)
	constexpr double SeizedAt = 0.18, HurlShut = 0.04;
	inline bool HurlWindow(const std::string& MoveId, double MoveTime, double SlamAt) { return MoveId == "GB" && MoveTime >= SeizedAt && MoveTime < SlamAt - HurlShut; }

	// ---- the hammer drawn for him ----
	// 1.0.50: blades never crack a Rimeshell and the story waits for it to break. A player whose blades have glanced off one
	// DrawAfter times without drawing the hammer has not understood the hint: Arin draws it himself, on either layout, as
	// soon as he is free. The hammer drawn by any hand, or no shell left standing, starts the count again
	struct HammerDraw
	{
		static constexpr int DrawAfter = 3;
		static constexpr double SeenFor = 0.12;  // the last blow is seen to skate off before the hammer comes
		static constexpr double Apart = 0.25;    // two glances nearer than this are one blow on two shells
		int Glances = 0;
		double LastAt = -9.0;
		// a blade met an intact shell at T, in a blow that began at BlowAt: a blow counts once, however often it touches
		void Glanced(double T, double BlowAt);
		// every tick. bFree: he can act (no scene, menu, guard, roll or stagger); true: draw it now
		bool Tick(double T, bool bOwned, bool bOut, bool bShellStands, bool bFree);
	};

	// ---- auto-target ----
	struct Foe { int Id; float AngleDeg; float Dist; bool bThreat; bool bAlive; float ScreenX, ScreenY, ScreenR; };
	constexpr float TargetRange = 12.f, TargetCone = 60.f, TapSlop = 90.f, DropRange = 20.f;
	class Targeting
	{
	public:
		// a tap on the camera side: picks the foe under it (hard target); the hard target tapped again: back to auto
		bool Tap(const std::vector<Foe>& Foes, float X, float Y);
		void Tick(const std::vector<Foe>& Foes, double T, bool bAttacking, float StickDeg = 999.f);
		int Current() const { return Hard >= 0 ? Hard : Soft; }
		bool IsHard() const { return Hard >= 0; }
	private:
		int Hard = -1, Soft = -1;
		double SwitchedAt = -9.0;
	};
	// the soft pick on its own (nearest in the 60 degree cone within 12 m; a foe showing its cue first while Arin is
	// not mid-attack); -1 when none
	// StickDeg: the stick's direction relative to the view (999 = centred); foes within 35 degrees of it score 0.7x
	int PickSoft(const std::vector<Foe>& Foes, bool bAttacking, float StickDeg = 999.f);

	// ---- the practice ----
	enum class EStep { Move, Attack, Heavy, Dodge, Guard, Context, Target, Done };
	struct StepIn { float Moved = 0; int Lights = 0; int Heavies = 0; int Rolls = 0; int Guards = 0; int Pulls = 0; int Picks = 0; int Foes = 1; float Time = 0; bool bRetried = false; bool bShort = true; };
	EStep NextStep(EStep S, const StepIn& In);
	// the step the practice moves to after S (Move, Attack, Dodge, Context, Done)
	EStep AfterStep(EStep S);
	// a step that times out repeats once with a ghost-thumb hint (the caller sets bRetried and restarts Time), then moves
	// on: a step never holds a player longer than twice its timeout
	// 1.0.50 (bShort, lg.LessonPace): ATTACK 10, DODGE 8, PULL 8 s, each twice: 52 s at most and not 110. Half of those who left
	// in the DODGE lesson were gone after 9 s; its second showing came after 15
	float StepTimeout(EStep S, bool bShort = true);
	// (148): whether the practice holds the raiders back StepTime seconds into step S. Held all through the first step
	// (nothing done yet), the PULL step (its raider is set down 8 m out to be pulled) and a step shown again after a
	// timeout (bRetried: nothing done); not held on the walk or while the block is taught
	// 1.0.40  the hold is now only a
	// short grace at the start of each step (PracticeGrace, the prompt read), then the raiders press in and strike; the
	// practice still never lets Arin fall below a quarter of his health. Only the PULL step keeps its raider held (it is
	// set down 8 m out to be pulled); never held on the walk or the block
	constexpr float PracticeEngage = 3.f; // (kept for the old checks' history)
	// 1.0.41 (foes attack freely): the grace is kept only on the first step that teaches a button
	// (ATTACK); every later step the raiders strike from its first second
	constexpr float PracticeGrace = 2.f;
	// (bShort): the PULL step holds them only for its first PullGrace seconds, the prompt read; then they come again
	// (held to its end, the fight stood still for twenty seconds)
	constexpr float PullGrace = 2.f;
	bool PracticeHolds(EStep S, float StepTime, bool bRetried, bool bShort = true);
	// the first raid's turns while a step is taught (LGCore::GroupPace): one raider strikes, the others stalk, until he
	// has had DODGE; from PULL on two may. All three struck within half a second of "Tap DODGE" coming up, and he lost three
	// quarters of his health before he had read it. Godslayer has no turns (Strikers 0). Hold: no blow begins in the step's first seconds
	struct LessonTurns { int Strikers = 0; float Gap = 0.f; float Hold = 0.f; };
	LessonTurns PracticeTurns(EStep S, bool bGodslayer);
	// from his first ATTACK to his third no new blow begins (6 s at most): the third brings "Tap DODGE" up, and a swing
	// begun just before it landed 0.6 s after it, too soon to be answered
	bool SwingsWait(EStep S, int Lights, float StepTime);
	// the last raider is kept on his feet only while DODGE and PULL are shown for the first time (16 s at most): it
	// was the whole practice, and a player who only strikes hit one man for a minute (bShort false: as it was)
	bool LastRaiderStays(EStep S, bool bRetried, bool bShort = true);
	// and his father leaves that raider to him while he is held on his feet, and while a lesson that will hold him is still to
	// come (ATTACK, DODGE's second showing): once he helps or lies struck he cannot be called back for it. From PULL's second
	// showing on he is there
	bool FatherWaits(EStep S, bool bRetried, bool bShort = true);
	// the moment sent when a step has run out, undone, and is not shown again (LGEvents.h); nullptr: none
	const char* LateKey(EStep S);
	constexpr float DodgeStamina = 40.f; // (he is never too tired for the roll he is being taught)
	unsigned TaughtMask(EStep Reached); // the buttons shown once a step is reached (FIRE and FURY come from the story)

	// ---- the thumb that stays on the stick while a scene has the controls ----
	// A swing across a gap and a boss's opening shot take the controls for a few seconds and let go of every finger, and the
	// stick takes a finger only as it comes down: a thumb that had stayed on the glass was dead afterwards, and Arin stood
	// until it was lifted. The finger that was the stick, or the first one put down on the stick's side while the scene runs,
	// is remembered, and is the stick again when the controls come back, pushed as far as it rests then
	struct StickKept
	{
		int Finger = -1;
		float CentreX = 0.f, CentreY = 0.f, X = 0.f, Y = 0.f;
		bool Has() const { return Finger >= 0; }
		void Keep(int Id, float InCentreX, float InCentreY, float InX, float InY) { Finger = Id; CentreX = InCentreX; CentreY = InCentreY; X = InX; Y = InY; }
		void Moved(int Id, float InX, float InY) { if (Has() && Id == Finger) { X = InX; Y = InY; } }
		// lifted, or another touch came down under its number: never given back (he would walk on with no thumb there)
		bool Gone(int Id) { if (!Has() || Id != Finger) return false; Finger = -1; return true; }
		void Drop() { Finger = -1; }
	};

	// the pause button's reach from its centre: a rim's width past it, and never a target under 44 points (dp) across
	inline float PauseReach(float Diameter, float ScreenHeightDp) { const float Rim = Diameter * 0.5f + 16.f, Least = ScreenHeightDp > 0.f ? 22.f * 1080.f / ScreenHeightDp : 0.f; return Rim > Least ? Rim : Least; }

	// ---- Android's back ----
	// It is the pause button's press, and on a page one page back. With gesture steering a thumb on the stick at the screen's
	// edge makes one by accident in the middle of a fight: with a finger on the stick or on a button, and for half a second
	// after it, back does nothing
	constexpr double BackAfterFinger = 0.5;
	inline bool BackTakes(bool bFingerPlays, double SinceLifted) { return !bFingerPlays && SinceLifted >= BackAfterFinger; }

	// ---- back from a call or another app ----
	// In the middle of play the pause page stands there (the fight went on at once, its first moment behind black). A scene goes
	// on, and a page, a defeat, a loading card, the title and a run without a player are left as they are. After that page's
	// Resume no foe begins or lands a blow for ReturnGrace seconds
	constexpr float ReturnGrace = 1.5f;
	struct ReturnIn { bool bAutomated = false, bTitle = false, bDefeat = false, bLoading = false, bPaused = false, bScene = false, bPage = false; };
	inline bool ReturnPauses(const ReturnIn& In) { return !(In.bAutomated || In.bTitle || In.bDefeat || In.bLoading || In.bPaused || In.bScene || In.bPage); }
	// the textures the phone dropped meanwhile come back behind black, ReturnHold seconds at most, and the game goes on
	// behind it. Behind a loading card nothing is held, the card covers it (on Android the start of the app is a return
	// too)
	constexpr double ReturnHold = 1.2;
	inline bool ReturnShows(double Since, int Coming, bool bCard) { return bCard || Coming <= 0 || Since >= ReturnHold; }
}
}
