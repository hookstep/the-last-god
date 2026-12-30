// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Arin. A Character with the over-the-shoulder rig, the Cinder Tethers and the v0.10 moveset: Enhanced Input for the
// v0.10 keys and a gamepad (built in code when no mapping asset is assigned, so a fresh project plays at once), the
// jump rules (LGCore/LGAirCore.h) mapped onto CharacterMovement (tap 1.6 m / hold 2.16 m, Ember Step, Cinder Drift, coyote
// time, jump buffer, soft and hard landings), Ash Roll, Flicker Step, Shackle Guard and Snap, Ash Fury's roar, the
// Ember Surge, lock-on, the weapon swap, the finisher and interaction with the chapter.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "InputActionValue.h"
#include "EnhancedInputComponent.h"
#include "LGTypes.h"
#include "LGFootsteps.h"
#include "LGArmQA.h"
#include "LGCore/LGFreeLook.h"
#include "LGCore/LGMark.h"
#include "LGCore/LGHammer.h"
#include "LGCore/LGSkipHold.h"
#include "LGCharacter.generated.h"

class USpringArmComponent;
class UCameraComponent;
class UInputAction;
class UInputMappingContext;
class UStaticMeshComponent;
class ULGCameraRig;
class ULGComboComponent;
class ULGTetherComponent;
class ULGHealthComponent;
class ALGEnemy;

UCLASS()
class LASTGOD_API ALGCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	ALGCharacter();

	// ---- what the rig, the combo and the foes read ----
	UFUNCTION(BlueprintPure, Category = "Arin") float GetHeightAboveGround() const;
	UFUNCTION(BlueprintPure, Category = "Arin") bool IsSprinting() const { return bSprintHeld && !bGuard && GetVelocity().Size2D() > 300.f; }
	UFUNCTION(BlueprintPure, Category = "Arin") bool IsInCombat(float RangeCm) const;
	UFUNCTION(BlueprintPure, Category = "Arin") bool IsGrounded() const;
	// free: not rolling, reeling, casting, roaring, taking off, zipping or locked by a hard landing
	bool IsFreeToAttack() const;
	bool IsImmune() const { return Immune > 0.f; }
	bool IsGuarding() const { return bGuard; }
	bool IsGuardHeld() const { return bGuardHeld; }
	UFUNCTION(BlueprintPure, Category = "Arin") float GetStamina() const { return Stamina; }
	void SetStamina(float Value) { Stamina = FMath::Clamp(Value, 0.f, 100.f); }
	FVector2D GetMoveInput() const { return MoveInput; }
	FVector GetWorldMoveInput() const;
	bool HasTethers() const { return bTethersUnlocked; }
	bool HasFire() const { return bFireUnlocked; }
	void UnlockFire();
	// QA: flames FIRE has thrown (the bot reads it; the unit tests read the source)
	int32 GetSurgeFlames() const { return SurgeFlames; }
	void UnlockTethers();
	// Book Two Chapter I: the links lie on the stone until Arin takes them back (PULL greyed) (the hatchet: LIGHT and
	// HEAVY land; PULL, the chain specials and the chains themselves wait for "unlock": "tethers") (and they are put
	// out of sight: every chapter's start draws them, and Arin still wore the chains the story had laid on the stone)
	void LockTethers() { bTethersUnlocked = false; bHatchet = true; UpdateWeaponVisuals(); }
	bool HasHatchet() const { return bHatchet; }
	bool bHatchet = false;
	// the Warden's hammer (LGHammerRuntime.cpp): owned once the finisher wrenched it from Veyr (the save keeps it),
	// out or put away by the swap (X, D-pad left, the phone's HAMMER disc); out, LIGHT strings three heavy blows and HEAVY
	// held 0.6 s slams. The finisher's foe takes ATTACK, DODGE and the touch screen while its prompts are up
	void GrantHammer(bool bAnnounce);
	bool HasHammer() const { return bHammerOwned; }
	bool IsHammerOut() const { return bHammerOut; }
	/** Empty hands for a paired scene (the chains put away), or back to what he carries. */
	void SceneHands(bool bEmpty);
	// (lg.FatherSword, LGFatherRuntime.cpp): his father's sword, shown from the moment he is given it until his own fire
	// has turned it into the chains
	UStaticMeshComponent* GetFatherSword() const { return FatherSword; }
	bool bFatherSwordShown = false;
	// (the darshan, LGDarshanRuntime.h): his blades (and the hammer, if he has it) laid flat on the floor before him, or
	// back in his hands. The hammer is put away as a chain move puts it away, the chains hidden as a paired scene hides them
	// (SceneHands) and the hammer kept out of every slot (CarryHammer); copies of them lie on the floor meanwhile
	void SetWeaponsLaid(bool bLaid);
	bool AreWeaponsLaid() const { return bWeaponsLaid; }
	bool bWeaponsLaid = false;
	// the mandir (LGMandirRuntime.h, LGCore::Mandir::FScene::WeaponsAllowed): his blades sheathed while he carries the fire
	// or they lie on the threshold. No blow, chain, guard, power or hammer; E and USE answer the place only
	// (ALGGameMode::Interact). Implemented in LGMandirRuntime.cpp
	void SetSheathed(bool bOn);
	bool IsSheathed() const { return bSheathed; }
	bool bSheathed = false;
	// (lg.HolyHands, LGCourtRuntime.cpp): his blades put away at Mahadev's sthan and every button still his: the first one
	// that wants them has them back in his hands (OnAction). AtPeace: put away, sheathed or laid down: he stands at his ease
	void SetHolyHands(bool bOn);
	static bool HolyHandsOn();
	bool AtPeace() const { return HolyHandsOn() && (bHolyHands || bSheathed || bWeaponsLaid); }
	bool bHolyHands = false;
	// the play lens's angle (the mandir's own lenses use the same)
	float GetLensFov() const;
	UPROPERTY(Transient) TArray<TObjectPtr<UPrimitiveComponent>> LaidProps;
	void ToggleHammer();
	void SetFinisherFoe(class ALGEnemy* Foe);
	class ALGEnemy* GetFinisherFoe() const { return FinisherFoe.Get(); }
	// the touch screen during the finisher: Phase 0 down, 1 moved, 2 up (screen units)
	void FinisherTouch(int32 Phase, int32 Finger, const FVector2D& At);
	// a chain move (PULL, USE, TETHER, FURY, SURGE) pressed with the hammer out: true once the hammer is put away (the move
	// goes on), false while it cannot be (the move is dropped; under lg.QAHammer a bot's run keeps the hammer and drops it)
	bool HammerYieldsTo(FName Action, bool bPressed);
	// the hammer held at its own world scale in Arin's (scaled-down) right hand: every frame it is out
	void PlaceHammer();
	// the hammer in his hand, or across his back while it is put away (lg.HammerBack); Dt < 0: no carried move
	void CarryHammer(float Dt);
	// drawn and his hands free, the hammer rests on his right shoulder (lg.HammerRest); a blow, a dodge or a
	// scene takes it into his hand again. HammerRestGrip: where his right wrist goes to hold it there, and the haft's line
	bool HammerRests() const;
	bool HammerRestGrip(FVector& Wrist, FVector& Pommel) const;
	// r4: the move to his shoulder, placed after this frame's animation (called by his tether component, which
	// ticks in TG_PostUpdateWork); the IK's rise onto the rest's haft lasts as long as the turn
	void PlaceHammerAfterAnim(float Dt);
	float HammerCarryRise() const;
	// during that move: the haft's pommel line where the turn will have it Dt from now (his knuckles are aimed along it)
	bool HammerMovePommel(float Dt, FVector& Pommel) const;
	int32 HammerSlot = 0; // 0 hidden, 1 in his hand, 2 across his back, 3 on his shoulder
	float HammerMoveT = -1.f;
	FTransform HammerMoveFrom = FTransform::Identity;
	// between his hand and his shoulder the grip eases in his hand's frame (HammerMoveFrom is then relative to the
	// hand's socket), so the hammer never leaves his fist while the hand moves
	bool bHammerMoveHand = false;
	LGCore::Hammer::GripMove HammerGripMove;
	// where the hammer lies at rest, relative to his chest bone (the wrist's IK aims at its grip, not at the hammer)
	FTransform HammerRestRel = FTransform::Identity;
	bool bHammerRestRel = false;
	// r4: the turn to his shoulder in his chest's frame (planned on the switch frame, after the animation), his
	// fist's place on the haft, a cut-off move's fist offset (chest frame, eased away), his chest's up
	LGCore::Hammer::ChestRoute HammerRoute;
	bool bHammerRoute = false;
	FVector HammerArm = FVector::ZeroVector, HammerRouteOff = FVector::ZeroVector, HammerChestUp = FVector::UpVector;
	LGCore::Hammer::Quat HammerPrevTurn;
	FQuat HammerPrevRot = FQuat::Identity;
	FVector HammerPrevGripC = FVector::ZeroVector;
	FTransform HammerRel;
	// v3: the finisher's own scene (its lens, the play HUD and the buttons stepped back, the hands on the haft)
	bool IsFinisherScene() const;
	// v3: the hammer drawn in his right hand where Veyr's was at the swap (World: its world transform then), without owning
	// it yet; off puts it away again (a miss after the swap) and Veyr's comes back
	void ShowFinisherHammer(bool bOn, const FTransform* World = nullptr);
	USkeletalMeshComponent* GetHammerMesh() const { return HammerMesh; }
	// v3: the hammer's mesh made (and left hidden) before the scene needs it: LGHammerRuntime.cpp, the finisher's tick
	void WarmFinisherHammer() { BuildHammerMesh(); }
	// v3: from Veyr's grip and size to the fight's (H::V3FightSize) over Seconds, in the rip; his own size after the scene
	void SettleHammerGrip(float Seconds) { HammerSettle = FMath::Max(0.01f, Seconds); HammerSettleT = 0.f; HammerFight = 1.f; }
	float HammerFight = 0.f; // 1 the fight's size, 0 his own (every use but the end of Veyr's fight)
	float HammerSize() const { return HammerData.Scale * LGCore::Hammer::FightSize(HammerFight); }
	float HammerGripL() const; // his left fist's place on it through the beatdown (H::OwnGripL)
	// (the scene ended before the hammer came down to the fight's size)
	void FinishHammerGrip() { if (bHammerFinGrip && HammerSettleT < 0.f) SettleHammerGrip(0.3f); }
	FTransform HammerFinRel = FTransform::Identity, HammerGripRef = FTransform::Identity;
	float HammerFinScale = 0.f, HammerSettle = 0.f, HammerSettleT = -1.f;
	bool bHammerFinGrip = false, bHammerScene = false; // bHammerScene: taken in a finisher still running (it stays in his hand until the scene ends)
	int32 GetHammerBlows() const { return HammerBlows; }
	// a finisher's blow with Arin's own hammer clip (the Drowned King's beatdown, LGMardunRuntime.cpp)
	void FinisherBlow(const TCHAR* Clip, float Seconds) { HammerSwing(Clip, Seconds); }
	// v2: the title card after the steal ("The Warden's Hammer") and the lesson that follows it: the HAMMER button glows
	// and the hint stays until a slam lands (or 30 s pass)
	float HammerCardAlpha() const;
	bool IsHammerLesson() const { return HammerLessonLeft > 0.f; }
	void StartHammerCard();
	float HammerCardT = -1.f, HammerLessonLeft = 0.f, HammerLessonToast = 0.f;
	bool bHammerHintShown = false, bHammerLessonLit = false;
	void TickHammerCard(float Dt);
	int32 GetHammerSlams() const { return HammerSlams; }
	AActor* GetLockTarget() const;
	// QA: the chapter bot locks straight onto a boss (Tab locks the nearest foe, often an add beside it)
	void BotLockOn(class ALGEnemy* Target);
	ALGEnemy* NearestFoe(float RangeCm) const;

	// ---- what the combo asks of the body ----
	void Leap(float SpeedMs);
	void LiftAtLeast(float SpeedMs);
	void Zip(const FVector& To, bool bIntoAir, float Seconds);
	void SetImmune(float Seconds) { Immune = FMath::Max(Immune, Seconds); }
	void HaltForMove(bool bAirMove);
	void FuryRoar(float Seconds);

	// ---- a blow from a foe: parry, immunity, block, Ash Fury, stagger ----
	// An attack with its own hit montage still uses normal damage, immunity and stagger.
	void ReceiveEnemyHit(ALGEnemy* From, float Amount, bool bUnblockable, bool bDefaultFlinch = true);
	// a boss's power moves (LGBossMovesRuntime.cpp): rolling or untouchable just now; seized by a grab (no control,
	// placed by the boss), and slammed down (the blow, a hard fall, up again after Down seconds)
	bool IsEvading() const { return DodgeLeft > 0.f || Immune > 0.f; }
	// r2: mid-roll (the Drowned King lets a roll through his legs)
	bool IsDodging() const { return DodgeLeft > 0.f; }
	bool IsSeized() const { return bSeized; }
	void BeSeized(ALGEnemy* By);
	// (bHoldAir false: the holder plays his whole body itself, e.g. standing on a beast's back; the air pose is not put over it)
	void PlaceSeized(const FVector& At, const FRotator& Facing, bool bHoldAir = true);
	void SlamDown(ALGEnemy* By, float Amount, float Down);
	// half speed for Seconds (the cold of the Drowned)
	void ApplySlow(float Seconds) { SlowLeft = FMath::Max(SlowLeft, Seconds); }
	float SlowLeft = 0.f;

	// ---- gameplay ----
	// a chest: turn to it and reach in for Seconds (no moves, no steps meanwhile)
	void PlayInteract(AActor* Target, float Seconds);
	// the burned stone's menu is up: W / S, L (or Space) and E / Esc drive it instead of Arin
	void SetMenuOpen(bool bOpen);
	bool IsMenuOpen() const { return bMenuOpen; }
	// a cutscene, a swing or a menu holds the body: no moves, no movement input (Esc / E / Space skip a cutscene)
	void SetCinematic(bool bOn);
	// a scene is skipped by a hold (LGCore/LGSkipHold.h); a finger in the phone's skip corner, each by its own id
	void SkipFinger(int32 Finger, bool bDown);
	const LGCore::SkipHold::FMachine& GetSkipHold() const { return SkipHeld; }
	// the input mapping again, with the saved key rebinds
	void RebindKeys();
	bool IsCinematic() const { return bCinematic; }
	// a scene that frames its own shot on this rig (the shrine's pranam) holds the view: no stick, mouse or thumb
	// turns it. (A scene stops the rig's pitch band and the camera guard, so a look input in it swung the bare boom: seen
	// with a mouse and a gamepad; the phone's thumbs are let go when a scene starts.)
	void SetLookHeld(bool bOn) { bLookHeld = bOn; }
	// he goes at a walk however far the stick is pushed (out of Mahadev's court, LGCore::Shiva::FDarshan::Strolls)
	void SetWalkOnly(bool bOn) { bWalkOnly = bOn; }
	bool IsLookHeld() const { return bLookHeld; }
	// QA: the buttons Arin still counts as held (guard, sprint, jump, walk, Shift), by name; empty when none is
	FString HeldButtons() const;
	bool bCinematic = false;
	bool bLookHeld = false;
	// the camera guard is on this player's camera manager
	bool bGuardInstalled = false;
	// on his feet again at a cairn after a defeat: full health, the carried orbs and upgrades kept
	void Respawn(const FVector& At, float Yaw);
	// QA (the death E2E, LGDeathE2E.h): the fall of a killing blow from the front, as a foe's last hit plays it
	void DefeatForQA();
	void NoteQA(const TCHAR* Id) { Note(Id); }

	ULGCameraRig* GetCameraRig() const { return CameraRig; }
	// the painted v7 head draws a share of itself and of the body's skin self-lit; that share's brightness
	// follows the level (LevelLight on the materials that have it, 1 = the Village's day): set by the level's look
	void SetSkinLevelLight(float V);
	// the painted outfit and the rebuilt mantle when lg.ArinOutfit is 1 (LGCharacter.cpp)
	void ApplyOutfit();
	float GetSkinLevelLight() const { return SkinLevelLight; }
	bool HasV7Head() const { return bV7Head; }
	// (v7x): the mark on his forehead. Dark ink until something lights it (LGCore/LGMark.h): the line that names
	// it and a shrine's ember in full, an ember power or one of the brands' ember moves in a pulse, a slow pulse while
	// he is badly hurt. The value goes to MarkGlow on the head's skin. QA can hold it (MarkGlowForce >= 0)
	float GetMarkGlow() const { return MarkGlowShown; }
	FString MarkGlowWhy() const { return MarkWhy; }
	float MarkGlowForce = -1.f;
	const TArray<FVector>& GetMarkShrines() const { return MarkShrines; }   // (the level's shrine embers, as last looked up)
	USpringArmComponent* GetSpringArm() const { return SpringArm; }
	ULGComboComponent* GetCombo() const { return Combo; }
	// show-1219 r4 (the drake's duel on foot): the dodge there is an evade on his feet, the side hop's clip over the
	// roll's own slide and immunity, turned to the man he fights (the roll's clip lays him on his back for half of it,
	// which read as a fall beside a standing foe). nullptr: the Ash Roll as everywhere else
	void SetFootEvade(const AActor* Face) { FootEvadeFace = Face; }
	ULGTetherComponent* GetTethers() const { return Tethers; }
	ULGHealthComponent* GetHealth() const { return Health; }

	// assign assets to override the mapping built in code (see Content/Data/InputMapping.md)
	UPROPERTY(EditAnywhere, Category = "Input") TObjectPtr<UInputMappingContext> MappingContext;

	// Scripted input for the automated QA bot and screenshots (ALGGameMode -devShots): the same paths as the keys.
	void BotPress(FName Action);
	void BotRelease(FName Action);
	// store media: when each action was last pressed (real seconds) and which are held now, whoever pressed it
	// (a finger through the phone layer, a key, or the chapter bot: all reach OnAction). The phone layer lights its disc
	// from these, so a bot-played fight on video shows the same pressed buttons a finger would.
	const TMap<FName, double>& GetActionPressedAt() const { return ActionPressedAt; }
	const TSet<FName>& GetActionsHeld() const { return ActionsHeld; }
	void BotMove(const FVector2D& Input) { MoveInput = Input; bBotMove = !Input.IsNearlyZero(); }
	void SetSprintForQA(bool bOn) { bSprintHeld = bOn; }
	// a camera drag on the phone's right side, in the mouse's own axis units (the path IA_Look takes)
	void TouchLook(const FVector2D& Delta) { if (bLookHeld) return; AddControllerYawInput(Delta.X); AddControllerPitchInput(Delta.Y); MarkManualLook(Delta); }
	// the lock moves to the next live foe on that side of the screen (Dir < 0 left, > 0 right); false if none
	bool SwitchLock(float Dir);
	// the last time the player turned the camera by hand (game seconds); the lens's auto-framing waits after it
	double GetLastManualLook() const { return LastManualLook; }
	// EYE (free look, LGCore/LGFreeLook.h): held, the camera orbits on its own and Arin keeps the way he had (the
	// stick and the auto-run steer by the yaw latched at the press); let go, the camera eases back behind him in 0.25 s.
	// The phone's EYE button, Left Alt, or the pad's D-pad down. Nothing in a cutscene or a menu (both cancel it)
	void BeginFreeLook();
	void EndFreeLook();
	void CancelFreeLook();
	bool IsFreeLooking() const { return FreeLook.Active(); }
	bool IsFreeLookHeld() const { return FreeLook.Held(); }
	// the yaw the stick steers by (the camera's, or the latched one while free look is on)
	float GetMoveBasisYaw() const;
	const LGCore::FreeLook::Orbit& GetFreeLook() const { return FreeLook; }
	void MarkManualLook(const FVector2D& Delta) { if (!Delta.IsNearlyZero(0.01f)) LastManualLook = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0; }
	// how many Tether Pulls bit a foe (the opening's lessons read it)
	int32 GetPullsLanded() const;
	// Tether Pulls started on a foe (the practice's PULL step counts these)
	int32 GetPullsStarted() const;
	// PULL presses while the opening's PULL practice is on (the practice step counts these)
	int32 GetPracticePullPresses() const { return PracticePullPresses; }
	// the lens may turn itself toward the nearest foe (a phone, unlocked, Settings > Controls > Auto camera)
	bool WantsAutoFrame() const;
	// the ground guard. Arin is held still until there is ground under him (after a spawn, a respawn or a placement);
	// buried in the terrain he is lifted onto it; falling with no ground anywhere under him he goes back to the last
	// ground he stood on. Counts for QA
	void AwaitGround() { bAwaitGround = true; AwaitTime = 0.f; }
	// he was moved, not dropped: a fall counts from where he stands now (LGCore/LGFall.h judges PeakZ)
	void FallFromHere();
	int32 GroundWaits = 0, Unsinks = 0, Rescues = 0, FallBacks = 0;
	// QA: times he was moved out of a rock, a wall or a hut he overlapped (LGSolid::PushOut)
	int32 PushOuts = 0;
	// a move that carries him through the air on its own path (the chain swing, a grab) holds his airborne pose each
	// frame it does (jump_air, its clip time from VzMetres m/s up), where the ground's standing pose played in mid-air;
	// and the frames the upright guard straightened him (an actor pitch or roll some move left; lg.AirUpright 0 leaves
	// it, for a before run)
	void HoldAirPose(float VzMetres);
	bool IsHoldingAirPose() const { return AirHoldLeft > 0.f; }
	// he stands where he is, whatever the stick says (a rooted chain in his hands). Whoever plants him asks again every
	// tick; a tenth of a second after the last asking he walks again, so nothing can leave him stuck
	void Plant() { PlantLeft = 0.1f; }
	int32 Straightened = 0;
	// (Chapter III's ravine: a fall sent the player back to the checkpoint before the fight, again and again):
	// a fall into a pit or past the kill height puts Arin back on the last ground he stood on, 15% of his health the
	// poorer; false (the old defeat) when he has no such ground or the fall would kill him
	bool FallBackToSafeGround();
	// (a pit that costs nothing is no pit): a fall into a chasm, a pit or past the kill height, a lethal landing
	// (LGCore/LGFall.h) or a hole he is trapped in is his death: the lens stops where it is and watches him drop, a
	// cry, a fade, then the game mode's defeat (the death page, the bots' respawn). The respawn puts him on the ground
	// he left, backed off the edge (TakeFallGap). Why: chasm, kill_height, pit, height, trapped. lg.FallDeath 0 is
	// 1.0.48; 1 the bots and QA tours keep that rescue; 2 everyone dies (the fall tour)
	void BeginFallDeath(const TCHAR* Why);
	bool IsFallDying() const { return FallDeathT >= 0.f || bFallDefeatSent; }
	// the fall rescue (FallBackToSafeGround) instead of the death: lg.FallDeath 0, or 1 in an automated run
	bool UsesFallRescue() const;
	// a fall into a chasm, a pit or under the kill height (the chapter director and the play bounds): the death, or the
	// rescue where it still applies; true when handled
	bool FellOutOfPlay(const TCHAR* Why);
	// the spot a fall death brings him back to (once: it is cleared as it is taken); false when he has none
	bool TakeFallGap(FVector& At, float& Yaw);
	void ClearFallGap() { bFallGap = false; }
	int32 GetEdgeWarns() const { return EdgeWarns; }
	bool HasFallGap() const { return bFallGap; }
	FVector GetFallGapAt() const { return FallGapAt; }
	// QA (the fall tour): lifted Metres straight up from where he stands and let fall from rest, the ground he stood on his
	// last safe ground
	void DropForQA(float Metres);
	// QA: set on a new spot by the tour, the falls and holes of the tours before it forgotten (as a respawn forgets them)
	void ForgetFallsForQA();
	FString FallWhy;
	int32 FallDeaths = 0, HardLandings = 0;
	float LastLandDrop = 0.f, LastLandDamage = 0.f;
	// (the Tether Pull practice stalled by a chest, its button read USE): while set, PULL is always the
	// Tether Pull (chests, stones and the chapter's own E wait)
	void SetPreferPull(bool bOn) { bPreferPull = bOn; }
	bool PrefersPull() const { return bPreferPull; }
	bool bPreferPull = false;

	// ---- QA: what Arin actually did (the move bot, ALGGameMode -devBot, reads and resets these) ----
	// jump, coyote, buffer, double, glide, roll, slip, sidestep, guard, block, parry, surge, lock, fury_r, fury_shiftq
	const TMap<FString, int32>& GetActionCounts() const { return ActionCounts; }
	// metres: the last jump's apex over its take-off, the last Ember Step's rise over the point it was pressed
	float GetLastApex() const { return LastApex; }
	float GetLastDoubleGain() const { return LastDoubleGain; }
	float GetGlideSeconds() const { return GlideSeconds; }
	float GetGlideFallSpeed() const { return GlideFallSpeed; }
	// Back to a clean neutral state (keys up, no action, full meters) and clear the counters.
	void ResetForQA();
	void ResetFireCooldown() { FireCooldown = 0.f; }
	void SpendFire() { FireCooldown = 4.5f; } // (part 13: FIRE pressed with a pot in his hands is the same FIRE)
	// 1.0.49 (LGCore/LGThornFight.h): FIRE can be cast now (the chapter bot burns the Thornwarden whenever it is)
	bool FireReady() const { return bFireUnlocked && FireCooldown <= 0.f; }
	// Drop off an invisible ledge: falling without a jump, so the coyote window applies.
	void StepOffLedge(float HeightCm);

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void Landed(const FHitResult& Hit) override;
	virtual void OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode) override;

private:
	// ("Arin a black silhouette" in a later boss's night arena): a rim from beyond him, on the far side of
	// him from the lens, lighting only the fighters' channel (a phone draws one directional light per channel, so the
	// camera rig's three directional lights were not all there)
	UPROPERTY(Transient) TObjectPtr<class UPointLightComponent> ArinRim;
	// (the picture was black inside a pit): a warm shadowless fill over him while he stands in one, so its floor and walls read as earth
	UPROPERTY(Transient) TObjectPtr<class UPointLightComponent> PitFill;
	float PitGlow = 0.f;
public:
	void SetNightRim(bool bOn);
private:

	void BuildInput();
	UInputAction* MakeAction(FName Name, bool bAxis2D);
	void OnMove(const FInputActionValue& V);
	void OnMoveDone(const FInputActionValue& V) { if (!bBotMove) MoveInput = FVector2D::ZeroVector; }
	void OnLook(const FInputActionValue& V);
	void OnActionStarted(const FInputActionInstance& Instance);
	void OnActionCompleted(const FInputActionInstance& Instance);
	void GoBack(); // Android's back
	void OnAction(FName Action, bool bPressed);

	void PressJump();
	void ServeJump();
	void DoJump();
	void Dodge();
	void Sidestep(const FVector& Dir);
	void Guard(bool bOn);
	void Parry(ALGEnemy* Enemy);
	void Block(float Amount, ALGEnemy* Enemy);
	void SurgeFire();
	void ToggleLock();
	void SwapWeapon();
	// Press (the phone's constant buttons): 0 the keyboard's E / the bot (everything, as before), 1 USE (talk,
	// open, light: never a chain), 2 PULL (chains, grabs, puzzle pieces, and a prompt whose E reads PULL; never a USE prompt)
	void InteractOrPull(uint8 Press = 0);
	void PerfectDodgeCheck();
	void TickAir(float Dt);
	void TickGround(float Dt);
	void UpdateWeaponVisuals();

	UPROPERTY(VisibleAnywhere, Category = "Arin") TObjectPtr<USpringArmComponent> SpringArm;
	UPROPERTY(VisibleAnywhere, Category = "Arin") TObjectPtr<UCameraComponent> Camera;
	UPROPERTY(VisibleAnywhere, Category = "Arin") TObjectPtr<ULGCameraRig> CameraRig;
	UPROPERTY(VisibleAnywhere, Category = "Arin") TObjectPtr<ULGComboComponent> Combo;
	UPROPERTY(VisibleAnywhere, Category = "Arin") TObjectPtr<ULGTetherComponent> Tethers;
	UPROPERTY(VisibleAnywhere, Category = "Arin") TObjectPtr<ULGHealthComponent> Health;
	// the hidden Game Animation Sample mannequin whose motion matching the body retargets (LGMotion.h)
	UPROPERTY(VisibleAnywhere, Category = "Arin") TObjectPtr<USkeletalMeshComponent> BodyDriver;
	UPROPERTY(VisibleAnywhere, Category = "Arin") TObjectPtr<UStaticMeshComponent> FatherSword;
	UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> HammerMesh;
	TWeakObjectPtr<class ALGEnemy> FinisherFoe;
	bool bHammerOwned = false, bHammerOut = false;
	FString HammerSkin;
	int32 HammerBlows = 0, HammerSlams = 0, HammerQATaps = 0;
	float HammerProbeAt = 0.f;
	TMap<int32, FVector2D> FinisherFingers;
	LGCore::Hammer::Combo HammerCombo;
	// the press Arin could not act on (LGCore::Hammer::AttackBuffer), the shoulder rest's timing (Carry), and
	// whether the HEAVY button is down now (a buffered HEAVY starts its charge only if it still is)
	LGCore::Hammer::AttackBuffer HammerBuffer;
	LGCore::Hammer::Carry HammerCarry;
	bool bHammerResting = false, bHammerHeavyHeld = false;
	LGCore::Hammer::WeaponData HammerData;
	bool bHammerData = false;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> HammerRing;
	float HammerRingLeft = 0.f;
	FVector HammerRingAt = FVector::ZeroVector;
	bool bHammerHeavyDown = false;
	void HammerInput(bool bLight, bool bPressed);
	void TickHammer(float Dt);
	// the buffered press served (or gone) on this tick; why Arin is not free, for the QA tap log; his hand's socket, unscaled
	void TickHammerBuffer(float Dt);
	FString HammerNotFreeWhy() const;
	FTransform HandFrame() const;
	// the hammer's world transform as it lies on his shoulder this frame (HammerRestRel on his chest bone)
	FTransform HammerRestWorld() const;
	void HammerStrike();
	void HammerSwing(const TCHAR* Clip, float Seconds);
	void PlayHammerAct(LGCore::Hammer::EAct Act, const TCHAR* Why);
	void BuildHammerMesh();

	UPROPERTY(Transient) TMap<FName, TObjectPtr<UInputAction>> Actions;
	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> BuiltMapping;

	FVector2D MoveInput = FVector2D::ZeroVector;
	bool bStroll = false;	// a light push on the stick: he walks (LGCore/LGStride.h)
	bool bWalkOnly = false;	// SetWalkOnly
	bool bBotMove = false;
	TWeakObjectPtr<const AActor> FootEvadeFace;
	bool bSprintHeld = false, bWalkHeld = false, bJumpHeld = false, bGuardHeld = false, bShiftDown = false;
	double ShiftDownAt = 0.0;
	float Stamina = 100.f;
	// air
	int32 Jumps = 0;
	float AirTime = 0.f, HoldLeft = 0.f, SinceGround = 0.f, PeakZ = 0.f, Takeoff = 0.f, JumpPressedAt = -9.f;
	bool bGlideArmed = false, bGliding = false, bJumpBuffered = false, bLeftByJump = false;
	// landing: hard landings lock movement for 0.32 s
	float LandingLeft = 0.f;
	bool bHardLanding = false;
	// defense
	bool bSeized = false; // held by a boss's grab
	float DodgeLeft = 0.f, DodgeTime = 0.f, Immune = 0.f, StaggerLeft = 0.f, SidestepTime = -1.f, CastLeft = 0.f, FireCooldown = 0.f, RoarLeft = 0.f;
	FVector DodgeDir = FVector::ForwardVector, SidestepDir = FVector::RightVector;
	bool bGuard = false;
	float GuardTime = 0.f;
	double ParryUntil = -9.0, LastGuardPress = -9.0;
	double LastTap[4] = { -9.0, -9.0, -9.0, -9.0 };
	// zip (Tether Pull to a foe)
	FVector ZipTo = FVector::ZeroVector;
	float ZipLeft = 0.f;
	bool bZipAir = false;
	FVector KnockVel = FVector::ZeroVector;
	bool bTethersUnlocked = false, bFireUnlocked = false;
	bool bMenuOpen = false;
	// locomotion: a stepping turn from a standstill, a planted stop out of a run
	float TurnLeft = 0.f, TurnYaw = 0.f, StillTime = 0.f;
	bool bWasMovingInput = false;
	// a blow's direction (world, from the foe to Arin) picks the reaction and the fall
	FName ReactionFor(const FVector& Dir, bool bDeath) const;
	void Defeated(const FVector& Dir);
	// a held button's release while the face buttons are taken (a scene, the hammer finisher): the hold ends, nothing else
	void LetGoHeld(const FString& A);
	TWeakObjectPtr<ALGEnemy> LockTarget;
	double LastManualLook = -100.0;
	LGCore::FreeLook::Orbit FreeLook;
	void TickFreeLook();
	void TickGroundGuard(float Dt);
	bool bAwaitGround = true;
	float AwaitTime = 0.f, SunkTime = 0.f, SafeTimer = 0.f, LostTime = 0.f;
	FVector LastSafe = FVector::ZeroVector;
	bool bHasSafe = false;
	// (LGCore/LGPit): in a pit the safe ground stays on the rim; a blocked push hops him out, 3 s stuck puts him back
	bool bInPit = false;
	bool bPitRoofed = false; // (the probes read a pit under a roof, LGCore::Pit::Roofed; said once a stretch)
	// 1.0.41: a drop of over 4 m keeps the ground he fell from as the way back (a chasm's floor above the kill height must
	// not become his "last safe ground"); cleared once he climbs back to it or after 45 s, or at the rescue
	bool bFallTrap = false;
	float FallTopZ = 0.f, FallTrapTime = 0.f;
	FVector FallSafe = FVector::ZeroVector;
	// the fall death (BeginFallDeath): seconds since it began (-1 none, -2 handed to the game mode), the gap spot
	float FallDeathT = -1.f, FallAirControl = 0.f, VoidTime = 0.f, TrappedTime = 0.f;
	bool bFallBodySaid = false; // (the fall judge looked past a body under him, LGCore::Fall::SolidPastBodies; said once a fall)
	bool bFallDefeatSent = false, bFallGap = false;
	FVector FallGapAt = FVector::ZeroVector, FallFrom = FVector::ZeroVector;
	float FallGapYaw = 0.f;
	TArray<FVector> EdgeWarnedAt;
	int32 EdgeWarns = 0;
	void TickFallDeath(float Dt);
	// the void and lethal-landing look-ahead while he falls (LGCore::Fall::Void, ImpactDue)
	void TickFallJudge(float Dt, float Half, const FVector& P);
	float PitTimer = 0.f, PitPushTime = 0.f, PitStuckTime = 0.f;
	FVector PitFrom = FVector::ZeroVector;
	float PitRise[8] = { 0.f };
	void TickPit(float Dt, float Half, const FVector& P);
public:
	// the pit QA (Tools/pit_gate.py): Arin's pit state and how many times each way out was taken
	bool IsInPit() const { return bInPit; }
	int32 PitHops = 0, PitOuts = 0;
private:
	// QA counters
	// (also a cause in the sound QA log)
	void Note(const TCHAR* Id);
	TMap<FString, int32> ActionCounts;
	// Cinder Drift's air while it glides
	UPROPERTY(Transient) TObjectPtr<class UAudioComponent> GlideLoop;
	// footsteps on the foot plant
	LGFootsteps::FState FootState;
	float HeartLeft = 0.f, StaminaWas = 100.f;
	// QA: the arms
	TUniquePtr<FLGArmQA> ArmQA;
	// the visible body's arm length (ULGAnimInstance::ArmScale)
	static constexpr float ArmLength = 1.065f;
	float TakeoffZ = 0.f, DoubleZ = 0.f, PeakSinceDouble = 0.f, LastApex = 0.f, LastDoubleGain = 0.f, GlideSeconds = 0.f, GlideFallSpeed = 0.f;
	bool bJumpPressedInAir = false, bDoubleUsed = false;
	// release: an air attack was used this airtime (no hard landing after an air string, AIR-07); the airborne pose is
	// on (AIR-06); roll / sidestep / guard presses that came outside the move's cancel window, retried for 0.2 s (F9)
	bool bAirAttackUsed = false, bAirPose = false, bServingPending = false;
	float AirHoldLeft = 0.f;
	float PlantLeft = 0.f;
	double PendingDodgeAt = -9.0, PendingSideAt = -9.0, PendingGuardAt = -9.0, GuardDownAt = -9.0;
	FVector PendingSideDir = FVector::ZeroVector;
	float StepAccum = 0.f;
	// QA (-devLightProbe)
	float LightProbeClock = 2.f;
private:
	int32 SurgeFlames = 0;
	TMap<FName, double> ActionPressedAt;
	TSet<FName> ActionsHeld;
	LGCore::SkipHold::FMachine SkipHeld;
	uint64 SkipFrame = 0;
	void TickSkipHold();
	int32 PracticePullPresses = 0;
private:
	bool bV7Head = false;
	void TickMark(float Dt);
	LGCore::Mark::State MarkState;
	float MarkGlowShown = 0.f, MarkGlowSent = -1.f;
	FString MarkWhy;
	double MarkShrinesAt = -1e9, MarkSentAt = -1e9;
	bool bCastIsFire = false;
	TArray<FVector> MarkShrines;
	float SkinLevelLight = 1.f;

};
