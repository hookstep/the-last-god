// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the phone controls. A UMG layer built in code like the HUD (no widget assets), drawn in the HUD's own style
// (dark discs with a thin warm ring, bone-white capitals), shown only on a touch device and never on a Mac with a mouse.
// Round 24 (players:  the thumb hit the wrong button): five buttons, bigger and further apart,
// and the rest by gesture:
//   left side    a floating stick: a finger put down there is the stick's centre, pushed past its ring it runs
//   right side   a drag anywhere off the buttons turns the camera (smoothed); a quick flick up jumps (keep the finger
//                down to keep jump held: the glide); a double tap locks on (again: off); a sideways flick while locked
//                moves the lock to the next foe that way
//   bottom right LIGHT (the big one), HEAVY, DODGE (tap: roll; hold: guard, and with it LIGHT / HEAVY / FIRE the ember
//                powers), PULL (USE when a prompt is up), FIRE (Ember Surge; hold it with Fury full: Ash Fury; before
//                the ember wakes it is FURY)
//   top right    pause
// Settings > Controls: button size, an optional JUMP button, and a layout editor (drag the buttons where the thumbs
// want them). The buttons send the same actions as the keys (ALGCharacter::OnAction), so every rule of the moveset
// holds. In a cutscene only the HUD's skip corner answers; with a menu up the layer is gone and the menu takes the taps.
// QA: -devTouch shows the layer on a desktop (the mouse plays one finger); -devTouchBot=<dir> plays a short fight through
// injected touch events, photographs the layout and writes touch-report.json there, then quits.
// 1.0.31 (cvar lg.R39Controls 1 = Simple, 0 = the 1.0.30 Classic layer above): four
// buttons, ATTACK (hold 0.25 s: heavy), DODGE (tap: roll, hold: BLOCK at touch-down), FIRE, one context button reading
// USE / PULL / JUMP (a swipe up on it always jumps), FURY only when the meter is full; auto-target with tap-to-pick.
// The rules are LGCore/LGControls.h (TouchMachine, Place, Targeting, ContextLabel): the layer feeds it fingers and
// sends what it drains to ALGCharacter::BotPress / BotRelease, so the keyboard's actions and every combo rule hold.
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LGCore/LGControls.h"
#include "LGCore/LGPlayWords.h"
#include "LGCore/LGLessonWords.h"
#include "LGCore/LGAutoplay.h"
#include "LGCore/LGHelp.h"
#include "LGCore/LGLaterRules.h"
#include "LGTouch.generated.h"

class UImage;
class UTextBlock;
class UCanvasPanel;
class ALGCharacter;
class ALGEnemy;

class ULGSettingsSave;

namespace LGTouch
{
	// the on-screen controls are on: a platform that reports touch input (Android, iOS), or -devTouch / -devTouchBot= on a
	// desktop; -devNoTouch turns them off anywhere
	LASTGOD_API bool IsOn();
	// a desktop run with the touch layer (-devTouch, -devTouchBot=): not a phone
	LASTGOD_API bool IsDesktopTest();
	// text that names a keyboard letter (· E, (F), Q+L) names the phone's button instead; unchanged off touch
	LASTGOD_API FString Words(const FString& In);
	// a move's input from the moveset (L, H, E, Q, F, hold, air) in the phone's button names; unchanged off touch
	LASTGOD_API FString MoveInput(const FString& In);
	// a short buzz on a phone (Settings > Controls > Vibration), Strength 0..1; at most one each 60 ms
	LASTGOD_API void Buzz(const UObject* Context, int32 Milliseconds, float Strength);
	// how many buzzes were asked for and let through (QA: a desktop run counts them without a motor)
	LASTGOD_API int32 BuzzCount();
	// the Simple controls are on (a touch layer, lg.R39Controls 1, and Settings > Controls not Classic)
	LASTGOD_API bool IsSimple();
	// the cvar alone (0 plays as 1.0.30 whatever the settings say)
	LASTGOD_API bool SimpleAllowed();
	// the settings' choice, kept by the layer from the settings save (true until a player picks Classic)
	LASTGOD_API void SetSchemeSimple(bool bSimple);
	// the one-time "new controls" card is still to be shown to this player (touch, Simple allowed, not answered, not a bot)
	LASTGOD_API bool NewControlsCardPending(const ULGSettingsSave* Set);
}

UCLASS()
class LASTGOD_API ULGTouchWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	struct FControl
	{
		FName Action;
		FString Label;
		FVector2D Anchor;   // 0..1 of the screen
		FVector2D Offset;   // its centre from the anchor, in UI units
		float Diameter = 100.f;
		FVector2D BaseOffset; // the default place and size at 100%, before the player's size and moves
		float BaseDiameter = 100.f;
		bool bOptional = false; // JUMP: only when Settings > Controls asks for it
		bool bHammer = false;   // HAMMER (Classic): once the Warden's hammer is Arin's
		UImage* Shade = nullptr;
		UImage* Fill = nullptr;
		UImage* Ring = nullptr;
		UTextBlock* Text = nullptr;
		int32 Pointer = -1;
		int32 Presses = 0;
		bool bRingHot = false;
		float RingAlpha = -1.f;
		// Simple: which LGCore::Controls::ETouch this disc is (-1: a Classic button), its small second line, the
		// hold ring (ATTACK, FIRE) and the glyph bars (ATTACK's sword, the chevron above the context button)
		int32 Simple = -1;
		UTextBlock* Sub = nullptr;
		UImage* HoldRing = nullptr;
		TArray<UImage*> Icons;
		TArray<FVector2D> IconAt; // each glyph bar's centre from the disc's centre at 100%
		float HoldAlpha = -1.f;
		bool bHoldHot = false;
	};

	// where a control sits now (widget local units); -1 when there is no such control
	int32 FindControl(FName Action) const;
	FVector2D ControlCentre(int32 Index) const;
	float ControlRadius(int32 Index) const { return Controls.IsValidIndex(Index) ? Controls[Index].Diameter * 0.5f : 0.f; }
	const TArray<FControl>& GetControls() const { return Controls; }
	FVector2D StickRestCentre() const;
	float StickRadius() const { return StickR; }
	const FGeometry& GetLastGeometry() const { return LastGeometry; }
	bool IsShowingControls() const { return bShown; }
	int32 EventsSeen = 0, StoneTaps = 0;
	int32 FingersDown = 0; // fingers put on the glass since the start (a first play's first own touch, ALGGameMode)

	// the touch path itself (Slate's touch events land here; the bot calls them directly only if Slate cannot route)
	FReply HandleTouch(int32 Phase, const FGeometry& Geometry, const FPointerEvent& Event);

	// the size and the player's moves from the settings, applied to every button
	void ApplyLayout();
	// the layout editor (Settings > Controls > Customize controls): the game pauses, the buttons drag, DONE saves
	void BeginEdit();
	void EndEdit();
	// DONE (and Android's back in the editor): the layout is kept and the page the editor was opened from comes back
	void FinishEdit();
	// Android's back opens the pause page, except from under a playing thumb (LGCore::Controls::BackTakes)
	bool BackTakes() const;
	bool IsEditing() const { return bEditing; }
	// the button a lesson is teaching rings and pulses (NAME_None: none); Tint lights its disc in that colour (the
	// Drumback's prompts, as the concept film draws them), a clear tint the usual amber
	void SetHighlight(FName Action, const FLinearColor& Tint = FLinearColor::Transparent) { Highlight = Action; HighlightTint = Tint; }
	FName GetHighlight() const { return Highlight; }
	// "DODGE is wanted now" (lg.DodgeCalls): called every tick as long as it is, over by itself 0.25 real seconds after
	// the last call. Meanwhile DODGE is lit in its own cool colour, unless another light is on (that one is never touched), and
	// a press on it rolls at touch-down with the stick at rest too, on both layouts. Off, it does nothing
	void AskDodge();
	bool IsDodgeAsked() const { return DodgeAsk.On(Now()); }
	// r2: the interact button's word for now ("HOOK" while a boss's link can be hooked; empty: its own)
	void SetPullWord(const FString& Word);
	// gestures seen (QA)
	int32 Flicks = 0, DoubleTaps = 0, Switches = 0, HoldGuards = 0, HoldFuries = 0;
	// Simple
	bool IsSimpleLayout() const { return bSimpleNow; }
	// the auto-target's foe (hollow corners) when no foe is picked; the picked one is Arin's lock target (solid corners)
	ALGEnemy* GetSoftTarget() const;
	// the context button's word now ("USE", "PULL", "JUMP")
	FString GetContextWord() const;
	// this tick's prompt ("" none), read once in NativeTick
	FString PromptNow;
	// the practice's ghost thumb over the highlighted button (a step that timed out once)
	void SetGhost(bool bOn) { bGhost = bOn; }
	// a lesson's words stand over its button now, so the corner says nothing (ALGGameMode::GetObjective)
	bool SaysLesson() const { return LessonDisc() >= 0; }
	// focus lost, a rotation or a resize: every held action is let go and nothing new fires (Controls::TouchMachine::Cancel)
	void CancelFingers();
	// the USE button as it is drawn now: its middle and half width (widget units); false while it is not
	bool UseButton(FVector2D& Centre, float& Radius) const;
	// every button of the layout in use, as it is placed on this screen (pause apart; widget units). The Simple ones
	// whether shown yet or not: PULL comes with the prompt, and the words must not jump as it does
	void PlacedDiscs(std::vector<LGCore::PlayWords::Disc>& Out) const;
	// no other button is drawn within this box (widget units; the USE button itself apart)
	bool ClearBesideUse(const FBox2D& Box) const;
	// QA: the layout as the settings hold it, and saved back
	const LGCore::Controls::Custom& GetLayout() const { return Layout; }
	float SafeWide() const { float Wd = 0.f, Ht = 0.f; SafeArea(Wd, Ht); return Wd; } // the width the buttons are placed on
	void SetLayout(const LGCore::Controls::Custom& C, bool bSave);
	int32 TapPicks = 0, MachineEvents = 0, Pinches = 0; // (Pinches: GAP 17, sizes the editor's pinch applied)

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnTouchStarted(const FGeometry& Geometry, const FPointerEvent& Event) override { return HandleTouch(0, Geometry, Event); }
	virtual FReply NativeOnTouchMoved(const FGeometry& Geometry, const FPointerEvent& Event) override { return HandleTouch(1, Geometry, Event); }
	virtual FReply NativeOnTouchEnded(const FGeometry& Geometry, const FPointerEvent& Event) override { return HandleTouch(2, Geometry, Event); }
	virtual void NativeDestruct() override;

private:
	enum class EFinger : uint8 { Stick, Look, Button, Skip, Stone, Edit, Done, Ignored, Simple, Chip, Pinch, Slider, Reset };
	struct FFinger
	{
		EFinger Kind = EFinger::Ignored;
		int32 Control = -1;
		FVector2D Last = FVector2D::ZeroVector;
		FVector2D Start = FVector2D::ZeroVector;
		double StartT = 0.0;
		float Travel = 0.f;
		// DODGE / FIRE decide tap or hold; a look finger that flicked (jump held, or the lock moved)
		bool bFired = false, bHeld = false, bGesture = false, bJump = false;
		FVector2D Grab = FVector2D::ZeroVector; // the layout editor: the finger's point from the button's centre
		// 1.0.31 Simple: the button it landed on (Controls::ETouch), a swipe up already sent, the hold ring's buzzes
		int32 Btn = -1;
		bool bSwiped = false, bBuzzHold = false, bBuzzGold = false;
	};
	double Now() const;
	void TickHolds();
	bool StickPushed() const;
	bool GuardHeld() const;
	// the stick's side of the screen, the centre a thumb landing there gives it, and the stick given back to a thumb
	// that stayed on the glass through a scene (LGCore::Controls::StickKept)
	bool InStickSpot(const FVector2D& L) const;
	FVector2D StickCentreFor(const FVector2D& L) const;
	void GiveStickBack();
	// a press on DODGE rolls at touch-down: the stick is pushed (a direction), or DODGE is asked for
	bool RollsAtOnce() const { return StickPushed() || IsDodgeAsked(); }
	UImage* MakeDisc(UCanvasPanel* Root, FName Name, float Diameter, bool bRing, const FLinearColor& Color);
	ALGCharacter* Arin() const;
	void Press(int32 Control, bool bDown);
	void ReleaseAll();
	void SetStick(const FVector2D& Local, bool bActive);
	bool InSkipCorner(const FVector2D& Local) const;
	void StoneTap(const FVector2D& Offset);
	void SetRing(UImage* Ring, float Diameter, bool bHot, float& AppliedAlpha, bool& bAppliedHot);
	// Simple
	void ApplySimpleSettings();
	void TickSimple(ALGCharacter* A, bool bStone, float Pulse, bool bPrompt);
	void PumpMachine();
	void BuildFoes(std::vector<LGCore::Controls::Foe>& Out) const;
	bool TapPick(const FVector2D& Local);
	void OnDeactivate();
	FVector2D SafeArea(float& OutW, float& OutH) const;
	int32 SimpleIndex(int32 Btn) const;
	unsigned TaughtNow() const;
	void PositionSimple(FControl& C, const FVector2D& Centre, float D);
	FVector2D HammerSpare(const FControl& Hammer, float Scale, const ULGSettingsSave* Set) const;
	LGCore::Controls::TouchMachine Machine;
	LGCore::Controls::Targeting Targets;
	LGCore::Controls::ContextLabel CtxLabel;
	LGCore::Controls::Custom Layout;
	std::vector<LGCore::Controls::Placed> Placed;
	TMap<int32, TWeakObjectPtr<ALGEnemy>> FoeById;
	bool bLiftingDodge = false;
	bool bFoeSeized = false; // Arin holds a foe up: ATTACK hurls him (LGCore::Controls::HurlWindow)
	bool bSimpleNow = false, bFuryShown = false, bGuardLatched = false, bPicked = false, bGhost = false, bStickWasPushed = false;
	double FuryPopAt = -9.0;
	int32 BlocksSeen = -1, EditSel = -1;
	// the editor's two-finger pinch (the two pointer ids, the spread and the picked button's size at its start)
	int32 PinchFinger = -1, PinchOther = -1;
	float PinchStartDist = 0.f, PinchStartSize = 1.f;
	FVector2D LastSize = FVector2D::ZeroVector;
	FDelegateHandle DeactivateHandle;
	UPROPERTY(Transient) TObjectPtr<UImage> GhostThumb;
	// (LGCore/LGLessonWords.h): a lesson's words, large on a dark plate over the button they name
	UPROPERTY(Transient) TObjectPtr<UImage> LessonPlate;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> LessonText;
	std::vector<float> LessonAsked; // what the place was looked for with: the words' size, the screen and the buttons
	FSlateFontInfo LessonLatin; // its own font, while the words stand in Hindi letters
	LGCore::LessonWords::Spot LessonAt;
	int32 LessonDisc() const;
	void SayLesson(bool bUp);
	// FURY's timer ring: 20 dots round the disc, lit by what is left of the burn (bright) or of the meter (dim, gold when full)
	UPROPERTY(Transient) TArray<TObjectPtr<UImage>> FuryDots;
public:
	// QA (the touch bot): dots lit now, and whether the ring shows the burn (true) or the meter (false)
	int32 FuryDotsLit = 0;
	bool bFuryRingBurn = false;
private:
	void TickFuryRing(ALGCharacter* A, const FControl& C, bool bVis);
	// auto-run and auto-attack (LGCore/LGAutoplay.h)
	LGCore::Auto::AutoRun AutoRunM;
	LGCore::Auto::AutoAttack AutoAtk;
	float StickPushNow = 0.f, StickAngleNow = 180.f;
	double AutoProbeAt = 0.0, AutoNoteAt = -9.0;
	double RunStartAt = -1.0;
	LGCore::Auto::RunProgress RunProg;
	mutable FString LastRunWhy; // what ended the last run (QA ack: the hit actor and distance, or "stuck")
	bool bAutoRunSprint = false, bWasAutoRunning = false;
	FVector2D ToggleAt = FVector2D::ZeroVector;
	UPROPERTY(Transient) TObjectPtr<UImage> RunToggleFill;
	UPROPERTY(Transient) TObjectPtr<UImage> RunToggleRing;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> RunToggleText;
	UPROPERTY(Transient) TArray<TObjectPtr<UImage>> RunLockBars;   // the lock above the stick
	UPROPERTY(Transient) TObjectPtr<UTextBlock> RunLockText;
	UPROPERTY(Transient) TArray<TObjectPtr<UImage>> AtkLockBars;   // the lock on ATTACK
	UPROPERTY(Transient) TObjectPtr<UImage> AtkLockRing;
	void TickAuto(ALGCharacter* A, bool bCine, bool bMenus);
	// YawDeg < -900: along the control rotation (the run); else that yaw, AheadCm further on (QA: the clearest way for the bots)
	bool RunProbe(ALGCharacter* A, LGCore::Auto::ECancel& Why, float YawDeg = -1000.f, float AheadCm = -1.f) const;
	bool AutoOn(bool bRun) const;
	void LockBars(const TArray<TObjectPtr<UImage>>& Bars, const FVector2D& Centre, float Scale, bool bShow, const FLinearColor& Col);
public:
	// QA (the touch bot, the gate): the machines' state
	bool IsAutoRunning() const { return AutoRunM.Running(); }
	bool IsAutoRunLockShown() const { return AutoRunM.LockShown(); }
	bool IsAutoAttackOn() const { return AutoAtk.On(); }
	int32 AutoSwingsSent = 0, AutoLoots = 0, AutoTargets = 0, AutoDodges = 0, AutoInteracts = 0;
	// EYE: presses seen (QA)
	int32 EyePresses = 0;
	// assists: loot, next target, auto-dodge (Story), auto-interact
	double LootAt = 0.0, LastDodgeAssistAt = -9.0;
	TWeakObjectPtr<class ALGEnemy> LastLocked;
	LGCore::Auto::AutoInteract AutoInt;
	const LGCore::Auto::AutoRun& GetAutoRun() const { return AutoRunM; }
	const LGCore::Auto::AutoAttack& GetAutoAttack() const { return AutoAtk; }
	void QAAutoRunToggle() { AutoRunM.Toggle(true); }
	void QAAutoAttackLock() { AutoAtk.Lock(true); bQAKeepAttack = true; }
	bool bQAHideTouch = false; // QA: the touch layer see-through ('ui 0'); always false in a Shipping build
	bool bQAKeepAttack = false; // QA: auto-attack that stays locked with no foe in view (the gate photographs it)
	FVector2D GetToggleAt() const { return ToggleAt; }
private:
#if !UE_BUILD_SHIPPING
	// QA (never in a Shipping build): Saved/TouchUxQA.cmd holds one command, the game runs it and appends the result to
	// Saved/TouchUxQA.ack: ember, fury_full, fury, fire, stone, stone_close, look <dy>, closeburn, state. Tests/e2e/touch_ux_gate.py
	// drives it from a Mac over adb and photographs each result
	void PollQA(ALGCharacter* A);
	double QANextPoll = 0.0, QAPending = -1.0;
	FString QAPendingCmd;
	// EYE watch ('eye_watch')
	double EyeWatchUntil = -1.0, EyeReleasedAt = -1.0, EyeHomeAt = -1.0;
	float EyeMaxOff = 0.f, EyeHeadingErr = 0.f, EyeTurned = 0.f, EyeWay = 0.f, EyeLastYaw = 0.f;
	int32 EyeHeldFrames = 0, EyeMovingFrames = 0;
	bool bEyeWasHeld = false;
	// Arin's head, the fixed shots (feat/arin-v7): a lens on a circle round his head ('head_cam', 'head_orbit'), a run of
	// frames for a clip ('clip'), the UI away ('ui 0'), a material value on the head or the body's skin ('mat')
	TWeakObjectPtr<class ACameraActor> QACam;
	double QAOrbitT0 = -1.0;
	float QAOrbitSecs = 0.f, QAOrbitDist = 70.f, QAOrbitUp = 0.f, QAOrbitYaw0 = 0.f, QAOrbitTurn = 360.f, QAAimZ = 2.f;
	float QAFollowYaw = 0.f;
	bool bQAFollow = false;
	int32 QAClipLeft = 0, QAClipN = 0, QAClipEvery = 1, QAClipTick = 0;
	FString QAClipDir;
	// 'shot_on <speaker> <seconds> <name>': a clean shot that many seconds (world time) into that speaker's next line
	FString QAShotSpeaker, QAShotName;
	float QAShotDelay = 0.f;
	double QAShotSince = -1.0;
	void QAHeadCam(ALGCharacter* A, float Yaw, float Dist, float Up, float Fov);
	bool bQABodyCam = false;
	// 'ref_cam': a lens given in the head asset's own space (metres, front = -Y, as the asset's renders and the approved
	// painting have it), held to the head bone, so a game shot and a painting of the head share one view
	bool bQARefCam = false;
	FVector QARefPos = FVector::ZeroVector, QARefDir = FVector::ForwardVector, QARefUp = FVector::UpVector;
	float QARefFov = 35.f;
	bool QARefOwnPose = true;
	void QARefCam(ALGCharacter* A);
	// 'head_motion <frames> [name]': his head's own movement frame by frame: the head bone against the chest, against the actor and in the world, the head
	// mesh's copy of it against the body's, the beard's last bone in the head's frame, the actor and the camera
	int32 QAMotionLeft = 0;
	FString QAMotionName;
	TArray<FQuat> QAMoHeadChest, QAMoHeadCS, QAMoHeadW, QAMoActor, QAMoCam;
	TArray<FVector> QAMoBeard, QAMoCamLoc, QAMoHeadLoc;
	TArray<float> QAMoApartCm, QAMoApartDeg, QAMoDt;
	TArray<FString> QAMoWhat;
	// ('head_motion <frames> <name> foe': the nearest living foe's head in place of his)
	bool bQAMotionFoe = false;
	TWeakObjectPtr<ACharacter> QAMotionWho;
#endif
	UPROPERTY(Transient) TArray<TObjectPtr<UImage>> ChipDiscs;
	UPROPERTY(Transient) TArray<TObjectPtr<UTextBlock>> ChipTexts;
	// Customize controls: two sliders (0 size 70-160%, 1 opacity 30-100%) for the control picked last, the stick
	// (EditSel SelStick) or every control (EditSel -1: the global size and opacity), and RESET beside DONE
	UPROPERTY(Transient) TArray<TObjectPtr<UImage>> SliderTracks;
	UPROPERTY(Transient) TArray<TObjectPtr<UImage>> SliderKnobs;
	UPROPERTY(Transient) TArray<TObjectPtr<UTextBlock>> SliderTexts;
	UPROPERTY(Transient) TObjectPtr<UImage> ResetFill;
	UPROPERTY(Transient) TObjectPtr<UImage> EditBack;
	void SetPlayHudShown(bool bHudOn);
	UPROPERTY(Transient) TObjectPtr<UTextBlock> ResetText;
	static constexpr float SliderW = 560.f;
	static constexpr int32 SelStick = -2;
	float SliderY(int32 I) const { return 255.f + static_cast<float>(I) * 82.f; }
	float SliderX0() const { return static_cast<float>(Size.X) * 0.5f - SliderW * 0.5f; }
	FVector2D ResetCentre() const { return FVector2D(Size.X * 0.5f + 170.f, 150.f); }
	void SlideTo(int32 Which, float X);
	float SliderValueNow(int32 Which) const;
	FString SliderLabel(int32 Which) const;
	void ResetLayoutToDefault();
	void ApplyStickSize();
	void ApplyControlAlpha(FControl& C, float Alpha);
	float GlobalAlpha() const;
public:
	// the screen's short side in dp (from its physical size; the menus' scale reads it too)
	static float ScreenHeightDp();
	// QA (the touch bot, the gamer pass): the editor's picked control (-1 all, -2 the stick) and a slider set to T (0..1)
	void QASlide(int32 Sel, int32 Which, float T);
	FVector2D QASliderPoint(int32 Which, float T) const { return FVector2D(SliderX0() + T * SliderW, SliderY(Which)); }
	FVector2D QAResetPoint() const { return ResetCentre(); }
	const LGCore::Controls::Custom& QALayout() const { return Layout; }
private:

	TArray<FControl> Controls;
	TMap<int32, FFinger> Fingers;
	UPROPERTY(Transient) TObjectPtr<UCanvasPanel> RootPanel;
	UPROPERTY(Transient) TObjectPtr<UImage> StickBase;
	UPROPERTY(Transient) TObjectPtr<UImage> StickRing;
	UPROPERTY(Transient) TObjectPtr<UImage> StickKnob;
	UPROPERTY(Transient) TObjectPtr<UImage> PauseBarL;
	UPROPERTY(Transient) TObjectPtr<UImage> PauseBarR;
	FGeometry LastGeometry;
	FVector2D Size = FVector2D(1920.f, 1080.f);
	FVector2D StickCentre = FVector2D::ZeroVector, StickKnobAt = FVector2D::ZeroVector;
	int32 StickPointer = -1;
	LGCore::Controls::StickKept Kept;
	double ControlLiftedAt = -9.0; // when a finger last left the stick or a button
	bool bSprinting = false, bMenuFlick = false, bShown = false, bWasCine = false;
	float StickR = 95.f, StickRingAlpha = -1.f; // (95, was 115: the stick covered the scene)
	bool bStickRingHot = false;
	float Opacity = 0.f;
	// round 24
	FName Highlight = NAME_None;
	FString PullWord;
	// part 13: what the one interact button says and does now (FLGCoast::Word; Own in every other part), and under it a bar for each
	// quarter in his hands
	LGCore::Coast::EWord CoastWord = LGCore::Coast::EWord::Own;
	FString CoastBars;
	bool CoastShines() const;
	static FLinearColor CoastFill(float Pulse);
	FString CoastLabel() const;
	FLinearColor HighlightTint = FLinearColor::Transparent;
	LGCore::Help::Ask DodgeAsk;
	// the button lit now: a lesson's or a hint's (Highlight), else DODGE while it is asked for
	bool DodgeLit() const { return Highlight.IsNone() && IsDodgeAsked(); }
	FName LitNow() const { return DodgeLit() ? FName(TEXT("IA_Roll")) : Highlight; }
	FLinearColor LitFill(float Pulse) const;
	// a highlight rings this button: the action itself, or on the Simple discs the one that does it (PULL, DODGE for a
	// roll or a guard, ATTACK for a light blow and its hold for a heavy one, FIRE for the surge)
	bool Rings(const FControl& C) const;
	bool bEditing = false, bLayoutApplied = false;
	float AppliedScale = -1.f;
	FVector2D PendingLook = FVector2D::ZeroVector;
	double LastTapT = -9.0;
	FVector2D LastTapAt = FVector2D::ZeroVector;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> EditBanner;
	UPROPERTY(Transient) TObjectPtr<UImage> DoneFill;
	UPROPERTY(Transient) TObjectPtr<UImage> DoneRing;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> DoneText;
	FVector2D DoneCentre() const { return FVector2D(Size.X * 0.5f, 150.f); }
	// store media: a disc shows pressed whenever its action fires, a finger's or the chapter bot's (OnAction keeps
	// the times); the rising edge of a bot-driven press is where a capture ripple goes
	bool ActionShown(const ALGCharacter* A, FName Action) const;
	bool SimpleShown(const ALGCharacter* A, int32 Simple, bool bHeavyDisc, bool bBlockDisc) const;
	TArray<bool> ShownLast;
	// -devShowTouches (capture only, compiled out of Shipping): a soft white ripple where each real press lands, for 0.25 s,
	// like iOS "show touches": at the finger, or at the disc when the chapter bot pressed it
	struct FRipple { UImage* I = nullptr; double StartT = -9.0; };
	TArray<FRipple> Ripples;
	bool bShowTouches = false;
	void Ripple(const FVector2D& At);
	void TickRipples();
	TSharedPtr<class FLGTouchBot> Bot;
	friend class FLGTouchBot;
};
